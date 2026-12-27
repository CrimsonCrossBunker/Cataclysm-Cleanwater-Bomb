#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_session_state_api.h"
#include "domains/systems/math_parser_diag_value.h"

#include <map>
#include <sstream>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_attire.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/npc/faction.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/systems/memory_fast.h"
#include "domains/missions/mission.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npc_radio.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/character/char_mutations_ops.h"

namespace cata_mp
{
void write_player_view( JsonOut &out, const player_id &id, const npc &actor,
                        const peer_observation &observation, std::string &appearance_baseline,
                        const mp_roster_entry *roster_meta )
{
    std::ostringstream appearance_text;
    JsonOut appearance( appearance_text );
    appearance.start_object();
    appearance.member( "male", actor.get_gender() );
    appearance.member( "carried" );
    ccb::domains::character::store_carried_items( actor,  appearance );
    appearance.member( "mutations" );
    appearance.start_array();
    for( const trait_and_var &mutation : ccb::domains::character::get_mutations_variants( actor ) ) {
        appearance.start_object();
        appearance.member( "id", mutation.trait.str() );
        appearance.member( "variant", mutation.variant );
        appearance.end_object();
    }
    appearance.end_array();
    appearance.end_object();

    out.start_object();
    out.member( "player", id.str() );
    if( roster_meta != nullptr ) {
        out.member( "peer_id", roster_meta->peer_id );
        out.member( "character_id", roster_meta->character_id );
        out.member( "hp_cur", roster_meta->hp_cur );
        out.member( "hp_max", roster_meta->hp_max );
        out.member( "morale", roster_meta->morale );
        out.member( "ping_ms", roster_meta->ping_ms );
        out.member( "ready", roster_meta->ready );
        out.member( "waiting_choice", roster_meta->waiting_choice );
    }
    out.member( "name", actor.identity().name );
    out.member( "position", actor.pos_abs() );
    out.member( "in_vehicle", actor.body_state().in_vehicle );
    out.member( "controlling_vehicle", actor.body_state().controlling_vehicle );
    out.member( "facing_left", actor.facing == FacingDirection::LEFT );
    out.member( "move_mode", actor.current_movement_mode().str() );
    out.member( "activity", observation.partner_activity );
    out.member( "help_target", observation.partner_help_target );
    out.member( "activity_pct", observation.partner_activity_pct );
    out.member( "activity_moves", observation.partner_activity_moves_total );
    out.member( "luminance", ccb::domains::character::active_light( actor ) );
    out.member( "hp" );
    out.start_array();
    for( const bodypart_id &part : actor.get_all_body_parts() ) {
        out.start_object();
        out.member( "part", part.id().str() );
        out.member( "current", actor.get_hp( part ) );
        out.member( "maximum", actor.get_hp_max( part ) );
        out.end_object();
    }
    out.end_array();
    const std::string encoded = appearance_text.str();
    if( appearance_baseline != encoded ) {
        out.member( "appearance" );
        out.write_raw_value( encoded );
        appearance_baseline = encoded;
    }
    out.end_object();
}

void remove_player_view( ccb::sim::WorldRuntime &rt, player_view &view )
{
    const character_id id = view.actor.id();
    npc *actor = view.actor.retained( *rt.npc_lifetimes() );
    if( actor && rt.creatures() != nullptr && rt.creatures()->shared_from( *actor ) ) {
        ccb::domains::game::remove_npc( rt, id );
    }
    if( overmapbuffer *const omb = rt.overmaps() ) {
        const auto retained = omb->find_npc( id );
        if( view.actor.owns_instance( retained.get(), *rt.npc_lifetimes() ) ) {
            omb->remove_npc( id );
        }
    }
    view.actor.reset();
}

namespace
{

npc *ensure_player_view_actor( ccb::sim::WorldRuntime &rt, const JsonObject &message,
                               player_view &view, const tripoint_abs_ms &position,
                               bool &created )
{
    npc *actor = view.actor.retained( *rt.npc_lifetimes() );
    if( actor ) {
        return actor;
    }
    auto fresh = make_shared_fast<npc>();
    fresh->bind_world( &rt );
    fresh->normalize();
    ccb::domains::character::setID( *( fresh ), ccb::domains::game::assign_npc_id( rt ) );
    fresh->set_value( "mp_proxy", std::string( "1" ) );
    fresh->set_value( "mp_player_id", message.get_string( "player" ) );
    fresh->spawn_at_precise( position );
    view.actor.bind_view( *fresh, *rt.npc_lifetimes() );
    created = true;
    rt.overmaps()->insert_npc( fresh );
    ccb::domains::game::load_npcs( rt );
    return fresh.get();
}

void position_player_view_actor( ccb::sim::WorldRuntime &rt, map &here, npc &actor,
                                 const tripoint_abs_ms &position, bool in_vehicle )
{
    if( here.inbounds( position ) &&
        ( rt.creatures() == nullptr || !rt.creatures()->shared_from( actor ) ) ) {
        actor.spawn_at_precise( position );
        ccb::domains::game::load_npcs( rt );
    }
    if( rt.creatures() != nullptr && rt.creatures()->shared_from( actor ) &&
        here.inbounds( position ) ) {
        if( actor.body_state().in_vehicle &&
            here.veh_at( actor.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::unboard_vehicle( here, actor.pos_bub() );
        }
        actor.setpos( here, here.get_bub( position ) );
        if( in_vehicle &&
            here.veh_at( actor.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::board_vehicle( here, actor.pos_bub(), &actor );
        }
    } else {
        actor.spawn_at_precise( position );
    }
}

void apply_player_view_appearance( npc &actor, const JsonObject &appearance )
{
    appearance.allow_omitted_members();
    actor.set_gender( appearance.get_bool( "male" ), false );
    const std::vector<trait_id> previous = actor.get_mutations();
    for( const trait_id &trait : previous ) {
        actor.unset_mutation( trait );
    }
    for( const JsonObject mutation : appearance.get_array( "mutations" ) ) {
        mutation.allow_omitted_members();
        const trait_id id( mutation.get_string( "id" ) );
        const std::string variant = mutation.get_string( "variant" );
        if( id.is_valid() ) {
            actor.set_mutation( id, variant.empty() ? nullptr : id.obj().variant( variant ) );
        }
    }
    ccb::domains::character::load_carried_items( actor, appearance.get_object( "carried" ) );
}

void apply_player_view_stats( const JsonObject &message, npc &actor, player_view &view )
{
    auto &observation = view.observation;
    observation.partner_name_cached = actor.identity().name;
    observation.partner_activity = message.get_string( "activity" );
    observation.partner_help_target = message.get_string( "help_target", "" );
    observation.partner_activity_pct = message.get_int( "activity_pct" );
    observation.partner_activity_moves_total = message.get_int( "activity_moves" );
    observation.mp_remote_player_luminance = message.get_float( "luminance" );
    observation.partner_hp_cur = 0;
    observation.partner_hp_max = 0;
    for( const JsonObject hp : message.get_array( "hp" ) ) {
        hp.allow_omitted_members();
        const bodypart_str_id part( hp.get_string( "part" ) );
        if( part.is_valid() && actor.has_part( part.id() ) ) {
            actor.set_part_hp_max( part.id(), hp.get_int( "maximum" ) );
            actor.set_part_hp_cur( part.id(), hp.get_int( "current" ) );
        }
        observation.partner_hp_cur += hp.get_int( "current" );
        observation.partner_hp_max += hp.get_int( "maximum" );
    }
}

} // namespace

void apply_player_view( ccb::sim::WorldRuntime &rt, const JsonObject &message, player_view &view )
{
    message.bind_world( &rt );
    message.allow_omitted_members();
    tripoint_abs_ms position;
    if( !message.read( "position", position ) ) {
        message.throw_error_at( "position", "Missing player position" );
    }
    cata_assert( rt.active_map_context() != nullptr );
    map &here = rt.current_map();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( here.world() ) );
    bool created = false;
    bool applied = false;
    const on_out_of_scope rollback( [&]() {
        if( created && !applied ) {
            remove_player_view( rt, view );
        }
    } );
    npc *actor = ensure_player_view_actor( rt, message, view, position, created );
    actor->identity().name = message.get_string( "name" );
    position_player_view_actor( rt, here, *actor, position, message.get_bool( "in_vehicle" ) );
    actor->body_state().controlling_vehicle = message.get_bool( "controlling_vehicle" );
    actor->facing = message.get_bool( "facing_left" ) ? FacingDirection::LEFT : FacingDirection::RIGHT;
    const move_mode_id mode( message.get_string( "move_mode" ) );
    if( mode.is_valid() ) {
        actor->set_movement_mode( mode );
    }
    actor->set_attitude( NPCATT_FOLLOW );
    actor->set_fac( faction_id( "your_followers" ) );
    actor->chatbin.first_topic = "TALK_FRIEND";
    actor->op_of_u.trust = 10;
    actor->op_of_u.value = 10;
    ccb::domains::game::add_npc_follower( rt, actor->getID() );

    const bool previous_gender = actor->get_gender();
    if( message.has_object( "appearance" ) ) {
        apply_player_view_appearance( *actor, message.get_object( "appearance" ) );
    }
    apply_player_view_stats( message, *actor, view );
    applied = true;
    if( !created ) {
        ccb::domains::character::notify_gender_change( *actor, previous_gender );
    }
}

character_id host_npc_identity( const npc &actor )
{
    if( const diag_value *raw = actor.maybe_get_value( "mp_host_npc_id" ); raw && raw->is_str() ) {
        try {
            const int parsed = std::stoi( raw->str() );
            if( parsed > 0 ) {
                return character_id( parsed );
            }
        } catch( const std::exception & ) {
        }
    }
    return actor.getID();
}

void write_npc_view( JsonOut &out, const npc &actor, const Character &viewer,
                     std::string &appearance_baseline )
{
    std::ostringstream appearance_text;
    JsonOut appearance( appearance_text );
    appearance.start_object();
    appearance.member( "male", actor.get_gender() );
    appearance.member( "carried" );
    ccb::domains::character::store_carried_items( actor,  appearance );
    appearance.member( "mutations" );
    appearance.start_array();
    for( const trait_and_var &mutation : ccb::domains::character::get_mutations_variants( actor ) ) {
        appearance.start_object();
        appearance.member( "id", mutation.trait.str() );
        appearance.member( "variant", mutation.variant );
        appearance.end_object();
    }
    appearance.end_array();
    appearance.member( "personality" );
    actor.personality.serialize( appearance );
    appearance.member( "rules" );
    actor.rules.serialize( appearance );
    appearance.member( "chatbin" );
    actor.chatbin.serialize( appearance, actor.world() );
    appearance.end_object();

    out.start_object();
    out.member( "npc_id", actor.getID().get_value() );
    out.member( "name", actor.identity().name );
    out.member( "position", actor.pos_abs() );
    out.member( "in_vehicle", actor.body_state().in_vehicle );
    out.member( "controlling_vehicle", actor.body_state().controlling_vehicle );
    out.member( "facing_left", actor.facing == FacingDirection::LEFT );
    out.member( "move_mode", actor.current_movement_mode().str() );
    out.member( "activity", actor.current_activity_id.str() );
    out.member( "attitude", static_cast<int>( actor.get_attitude() ) );
    out.member( "mission", static_cast<int>( actor.mission ) );
    out.member( "companion_mission_role_id", actor.companion_mission_role_id );
    out.member( "myclass", actor.myclass.str() );
    out.member( "faction", actor.get_fac_id().str() );
    out.member( "op_of_u" );
    actor.opinion_of( viewer.getID() ).serialize( out );
    out.member( "hp" );
    out.start_array();
    for( const bodypart_id &part : actor.get_all_body_parts() ) {
        out.start_object();
        out.member( "part", part.id().str() );
        out.member( "current", actor.get_hp( part ) );
        out.member( "maximum", actor.get_hp_max( part ) );
        out.end_object();
    }
    out.end_array();
    const std::string encoded = appearance_text.str();
    if( appearance_baseline != encoded ) {
        out.member( "appearance" );
        out.write_raw_value( encoded );
        appearance_baseline = encoded;
    }
    out.end_object();
}

void remove_npc_view( ccb::sim::WorldRuntime &rt, npc_view &view )
{
    const character_id id = view.actor.id();
    ccb::domains::game::remove_npc_follower( rt, id );
    npc *actor = view.actor.retained( *rt.npc_lifetimes() );
    if( actor && rt.creatures() != nullptr && rt.creatures()->shared_from( *actor ) ) {
        ccb::domains::game::remove_npc( rt, id );
    }
    if( overmapbuffer *const omb = rt.overmaps() ) {
        const auto retained = omb->find_npc( id );
        if( view.actor.owns_instance( retained.get(), *rt.npc_lifetimes() ) ) {
            omb->remove_npc( id );
        }
    }
    view.actor.reset();
    view.host_id = character_id();
}

namespace
{

npc *ensure_npc_view_actor(
    ccb::sim::WorldRuntime &rt, map &here, npc_view &view, const character_id &host_id,
    const tripoint_abs_ms &position, const bool in_vehicle, bool &created )
{
    npc *actor = view.actor.retained( *rt.npc_lifetimes() );
    if( !actor ) {
        auto fresh = make_shared_fast<npc>();
        fresh->bind_world( &rt );
        fresh->normalize();
        character_id local_id = host_id;
        if( !local_id.is_valid() ||
            ( rt.primary_avatar() != nullptr && local_id == rt.u().getID() ) ||
            ( rt.creatures() != nullptr && rt.creatures()->find_npc( local_id ) != nullptr ) ||
            ( rt.overmaps() != nullptr && rt.overmaps()->find_npc( local_id ) != nullptr ) ) {
            local_id = ccb::domains::game::assign_npc_id( rt );
        } else {
            ccb::domains::game::observe_npc_id( rt, local_id );
        }
        ccb::domains::character::setID( *fresh, local_id );
        fresh->set_value( "mp_npc_replica", std::string( "1" ) );
        fresh->set_value( "mp_host_npc_id", std::to_string( host_id.get_value() ) );
        fresh->spawn_at_precise( position );
        view.actor.bind_view( *fresh, *rt.npc_lifetimes() );
        view.host_id = host_id;
        created = true;
        rt.overmaps()->insert_npc( fresh );
        ccb::domains::game::load_npcs( rt );
        actor = fresh.get();
    } else if( here.inbounds( position ) &&
               ( rt.creatures() == nullptr || !rt.creatures()->shared_from( *actor ) ) ) {
        actor->spawn_at_precise( position );
        ccb::domains::game::load_npcs( rt );
    }
    if( rt.creatures() != nullptr && rt.creatures()->shared_from( *actor ) &&
        here.inbounds( position ) ) {
        if( actor->body_state().in_vehicle &&
            here.veh_at( actor->pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::unboard_vehicle( here, actor->pos_bub() );
        }
        actor->setpos( here, here.get_bub( position ) );
        if( in_vehicle &&
            here.veh_at( actor->pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::board_vehicle( here, actor->pos_bub(), actor );
        }
    } else {
        actor->spawn_at_precise( position );
    }
    return actor;
}

void apply_npc_view_appearance( npc &actor, const JsonObject &appearance )
{
    appearance.allow_omitted_members();
    actor.set_gender( appearance.get_bool( "male" ), false );
    const std::vector<trait_id> previous = actor.get_mutations();
    for( const trait_id &trait : previous ) {
        actor.unset_mutation( trait );
    }
    for( const JsonObject mutation : appearance.get_array( "mutations" ) ) {
        mutation.allow_omitted_members();
        const trait_id id( mutation.get_string( "id" ) );
        const std::string variant = mutation.get_string( "variant" );
        if( id.is_valid() ) {
            actor.set_mutation( id, variant.empty() ? nullptr : id.obj().variant( variant ) );
        }
    }
    ccb::domains::character::load_carried_items( actor, appearance.get_object( "carried" ) );
    if( appearance.has_object( "personality" ) ) {
        actor.personality.deserialize( appearance.get_object( "personality" ) );
    }
    if( appearance.has_object( "rules" ) ) {
        actor.rules.deserialize( appearance.get_object( "rules" ) );
    }
    if( appearance.has_object( "chatbin" ) ) {
        actor.chatbin.deserialize( appearance.get_object( "chatbin" ) );
    }
}

} // namespace

void apply_npc_view( ccb::sim::WorldRuntime &rt, const JsonObject &message, npc_view &view )
{
    message.bind_world( &rt );
    message.allow_omitted_members();
    const int raw_id = message.get_int( "npc_id", -1 );
    if( raw_id <= 0 ) {
        message.throw_error_at( "npc_id", "Invalid NPC id" );
    }
    const character_id host_id( raw_id );
    tripoint_abs_ms position;
    if( !message.read( "position", position ) ) {
        message.throw_error_at( "position", "Missing NPC position" );
    }
    cata_assert( rt.active_map_context() != nullptr );
    map &here = rt.current_map();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( here.world() ) );
    bool created = false;
    bool applied = false;
    const on_out_of_scope rollback( [&]() {
        if( created && !applied ) {
            remove_npc_view( rt, view );
        }
    } );
    npc *const actor = ensure_npc_view_actor(
                           rt, here, view, host_id, position, message.get_bool( "in_vehicle" ), created );
    actor->set_value( "mp_npc_replica", std::string( "1" ) );
    actor->set_value( "mp_host_npc_id", std::to_string( host_id.get_value() ) );
    view.host_id = host_id;
    actor->identity().name = message.get_string( "name" );
    actor->body_state().controlling_vehicle = message.get_bool( "controlling_vehicle" );
    actor->facing = message.get_bool( "facing_left" ) ? FacingDirection::LEFT : FacingDirection::RIGHT;
    const move_mode_id mode( message.get_string( "move_mode" ) );
    if( mode.is_valid() ) {
        actor->set_movement_mode( mode );
    }
    const std::string act_str = message.get_string( "activity", "" );
    actor->current_activity_id = act_str.empty() ? activity_id::NULL_ID() : activity_id( act_str );
    actor->set_attitude( static_cast<npc_attitude>( message.get_int( "attitude",
                         static_cast<int>( actor->get_attitude() ) ) ) );
    actor->set_mission( static_cast<npc_mission>( message.get_int( "mission",
                        static_cast<int>( actor->mission ) ) ) );
    actor->companion_mission_role_id = message.get_string( "companion_mission_role_id", "" );
    const npc_class_id cls_id( message.get_string( "myclass", "" ) );
    if( !cls_id.is_empty() && cls_id.is_valid() ) {
        actor->myclass = cls_id;
    }
    const faction_id fac_id( message.get_string( "faction", "" ) );
    if( !fac_id.is_empty() && rt.factions() != nullptr &&
        rt.factions()->get( fac_id, false ) != nullptr ) {
        actor->set_fac( fac_id );
    }
    if( message.has_object( "op_of_u" ) ) {
        actor->op_of_u.deserialize( message.get_object( "op_of_u" ) );
        if( rt.primary_avatar() != nullptr ) {
            actor->opinion_of( rt.u().getID() ) = actor->op_of_u;
        }
    }
    const bool previous_gender = actor->get_gender();
    if( message.has_object( "appearance" ) ) {
        apply_npc_view_appearance( *actor, message.get_object( "appearance" ) );
    }
    if( actor->is_following() || actor->get_attitude() == NPCATT_FOLLOW ||
        actor->get_attitude() == NPCATT_LEAD || actor->get_attitude() == NPCATT_WAIT ||
        actor->is_player_ally() ) {
        ccb::domains::game::add_npc_follower( rt, actor->getID() );
    } else {
        ccb::domains::game::remove_npc_follower( rt, actor->getID() );
    }
    for( const JsonObject hp : message.get_array( "hp" ) ) {
        hp.allow_omitted_members();
        const bodypart_str_id part( hp.get_string( "part" ) );
        if( part.is_valid() && actor->has_part( part.id() ) ) {
            actor->set_part_hp_max( part.id(), hp.get_int( "maximum" ) );
            actor->set_part_hp_cur( part.id(), hp.get_int( "current" ) );
        }
    }
    applied = true;
    if( !created ) {
        ccb::domains::character::notify_gender_change( *actor,  previous_gender );
    }
}

void write_mission_view( JsonOut &out, const Character &who )
{
    ccb::sim::WorldRuntime *const world = who.world();
    std::map<int, const mission *> records;
    const auto collect = [&]( const std::vector<mission *> &list ) {
        if( world == nullptr || world->missions() == nullptr ) {
            return;
        }
        for( mission *candidate : list ) {
            if( const mission *live = world->missions()->find_by_address( candidate ) ) {
                records.emplace( live->get_id(), live );
            }
        }
    };
    collect( who.get_active_missions() );
    collect( ccb::domains::character::get_completed_missions( who ) );
    collect( ccb::domains::character::get_failed_missions( who ) );
    if( world != nullptr && world->missions() != nullptr ) {
        for( const mission *live : world->missions()->get_all_active() ) {
            if( live != nullptr && live->get_assigned_player_id() == who.getID() ) {
                records.emplace( live->get_id(), live );
            }
        }
    }
    if( world != nullptr && world->creatures() != nullptr && world->missions() != nullptr ) {
        for( const npc &guy : world->creatures()->all_npcs() ) {
            collect( guy.chatbin.missions );
            collect( guy.chatbin.missions_assigned );
            if( const mission *selected = world->missions()->find_by_address( guy.chatbin.mission_selected ) ) {
                records.emplace( selected->get_id(), selected );
            }
        }
    }

    out.start_object();
    out.member( "records" );
    out.start_array();
    for( const auto &entry : records ) {
        entry.second->serialize( out );
    }
    out.end_array();
    ccb::domains::character::store_mission_state( who,  out );
    out.end_object();
}

void apply_mission_view( const JsonObject &message, Character &who )
{
    ccb::sim::WorldRuntime *const world = who.world();
    if( world != nullptr ) {
        message.bind_world( world );
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world ) );
    message.allow_omitted_members();
    if( message.has_array( "records" ) ) {
        for( const JsonObject record : message.get_array( "records" ) ) {
            mission synced;
            synced.deserialize( record );
            if( synced.get_id() > 0 && world != nullptr && world->missions() != nullptr ) {
                world->missions()->sync_replica( synced );
            }
        }
    }
    ccb::domains::character::load_mission_state( who,  message );
}

void write_radio_contacts( JsonOut &out, const Character &who )
{
    ccb::sim::WorldRuntime *const world = who.world();
    out.start_array();
    for( const character_id &id : who.identity().faction_representatives ) {
        const npc *contact = ( world != nullptr && world->creatures() != nullptr ) ?
                             world->creatures()->find_npc( id ) : nullptr;
        if( contact == nullptr || contact->is_dead() || contact->is_hallucination() ||
            is_player_proxy( *contact ) || !npc_radio::knows_representative( who, *contact ) ) {
            continue;
        }
        out.start_object();
        out.member( "id", id.get_value() );
        out.member( "faction", contact->get_fac_id().str() );
        out.member( "name", contact->get_name() );
        out.end_object();
    }
    out.end_array();
}

void apply_radio_contacts( const JsonArray &message, std::vector<radio_contact_view> &contacts )
{
    std::vector<radio_contact_view> snapshot;
    for( const JsonObject entry : message ) {
        const character_id id( entry.get_int( "id" ) );
        if( id.is_valid() ) {
            snapshot.push_back( { id, faction_id( entry.get_string( "faction" ) ),
                                  entry.get_string( "name" ) } );
        }
    }
    contacts = std::move( snapshot );
}
} // namespace cata_mp
