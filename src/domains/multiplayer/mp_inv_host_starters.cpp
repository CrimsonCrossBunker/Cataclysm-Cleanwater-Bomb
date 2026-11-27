#include "domains/multiplayer/mp_internal.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "item_location.h"
#include "json.h"
#include "messages.h"
#include "domains/game/legacy_command_bridge.h"
#include "domains/movement/movement_system.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "activities/activity_helpers.h"
#include "avatar_action.h"
#include "construction.h"
#include "craft_command.h"
#include "crafting.h"
#include "creature_tracker.h"
#include "creature.h"
#include "event_bus.h"
#include "event.h"
#include "help.h"
#include "item_consumption.h"
#include "item_disposition.h"
#include "item_healing.h"
#include "item_source.h"
#include "itype.h"
#include "magic.h"
#include "martialarts.h"
#include "mp_item_source.h"
#include "recipe.h"
#include "vertical_movement.h"
#include "walking.h"
#include "line.h"
#include "cata_scope_helpers.h"
#include "input_enums.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const itype_id itype_guidebook( "guidebook" );

namespace ccb::internal::mp_split
{
using namespace cata_mp;

reload_activity_actor *native_reload( Character &who )
{
    auto *actor = dynamic_cast<reload_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

unload_activity_actor *native_unload( Character &who )
{
    auto *actor = dynamic_cast<unload_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

insert_item_activity_actor *native_insert( Character &who )
{
    auto *actor = dynamic_cast<insert_item_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

consume_activity_actor *native_consume( Character &who )
{
    auto *actor = dynamic_cast<consume_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

firstaid_activity_actor *native_firstaid( Character &who )
{
    auto *actor = dynamic_cast<firstaid_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

craft_activity_actor *native_craft( Character &who )
{
    auto *actor = dynamic_cast<craft_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

build_construction_activity_actor *native_construction( Character &who )
{
    auto *actor = dynamic_cast<build_construction_activity_actor *>( who.activity.actor.get() );
    return actor && actor->is_server_owned() && !actor->is_client_view() ? actor : nullptr;
}

bool start_construction( Character &who, map &here, const JsonObject &request,
                         const std::string &kind )
{
    if( who.activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    if( kind == "construction" ) {
        const auto selected = construction_selection::from_selection( who,
            request.get_object( "selection" ) );
        return selected && selected->start( who, true );
    }
    tripoint_abs_ms position;
    request.read( "position", position, true );
    if( kind == "construction_auto" ) {
        const construction_str_id id( request.get_string( "construction" ) );
        if( !id.is_valid() || !who.is_npc() ) {
            return false;
        }
        // The client chooses a blueprint, never its costs or resulting terrain.
        // Native NPC selection is automatic and uses this player's resources.
        const auto selected = construction_selection::prepare( who, id.obj(), position );
        return selected && selected->start( who, true );
    }
    if( !here.inbounds( position ) ) {
        return false;
    }
    const tripoint_bub_ms at = here.get_bub( position );
    partial_con *site = here.partial_con_at( at );
    if( !site || site->uid <= 0 || site->uid != request.get_int64( "site" ) ||
        !construction_accessible( who, site->id.obj(), position ) ) {
        return false;
    }
    if( kind == "construction_cancel" ) {
        for( const item &component : site->components ) {
            here.add_item_or_charges( who.pos_bub(), component );
        }
        here.partial_con_remove( at );
    } else {
        who.assign_activity( build_construction_activity_actor( position, &who ) );
    }
    return true;
}

bool start_craft( Character &who, const JsonObject &request, bool repeat )
{
    if( who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    const JsonObject selection = request.get_object( "selection" );
    if( repeat ) {
        const auto *previous = native_craft( who );
        if( !previous || previous->waiting_for() != "repeat" ||
            selection.get_string( "recipe" ) != previous->repeat_recipe().str() ||
            selection.get_int( "batch" ) != previous->repeat_batch() || !selection.get_bool( "long" ) ) {
            return false;
        }
    } else if( who.activity ) {
        return false;
    }
    auto command = craft_command::from_selection( who, selection );
    if( !command || !command->is_owned_start() ) {
        return false;
    }
    const safe_reference<Creature> lifetime = who.get_safe_reference();
    if( repeat ) {
        who.cancel_activity();
        if( !lifetime || who.activity ) {
            return false;
        }
    }
    *who.last_craft = std::move( *command );
    who.last_craft->execute_prepared();
    return true;
}

bool resume_craft( Character &who, map &here, const JsonObject &request )
{
    if( who.activity || who.is_dead_state() || who.get_moves() <= 0 || who.cant_do_mounted() ) {
        return false;
    }
    item_source identity;
    request.read( "source", identity, true );
    item_location workpiece = resolve_item_source( who, here, identity );
    if( !workpiece || !workpiece->is_craft() ||
        square_dist( workpiece.pos_abs(), who.pos_abs() ) > 1 ||
        !craft_available_to( who, workpiece ) || !who.has_recipe( &workpiece->get_making() ) ||
        ( !workpiece->is_owned_by( who, true ) && !request.get_bool( "allow_theft", false ) ) ) {
        return false;
    }
    const safe_reference<Creature> lifetime = who.get_safe_reference();
    if( !who.is_wielding( *workpiece ) ) {
        if( !who.can_wield( *workpiece ).success() ) {
            return false;
        }
        if( who.has_wield_conflicts( *workpiece ) ) {
            item_source weapon;
            request.read( "weapon", weapon, true );
            const item_location wielded = resolve_item_source( who, here, weapon );
            if( !wielded || wielded != who.get_wielded_item() || wielded.eventually_contains( workpiece ) ||
                !request.has_object( "disposition" ) ) {
                return false;
            }
            const JsonObject selected = request.get_object( "disposition" );
            const item_disposition choice{ selected.get_string( "action" ),
                                           selected.get_int64( "container" ), selected.get_int64( "pocket" ) };
            if( !execute_item_disposition( who, wielded, choice ) ) {
                return false;
            }
        }
        if( !lifetime || !workpiece || !who.wield( workpiece ) ) {
            return false;
        }
        if( !lifetime ) {
            return false;
        }
        workpiece = who.get_wielded_item();
    }
    if( !workpiece || !workpiece->is_craft() || who.activity ) {
        return false;
    }
    workpiece->set_crafter_id( who.getID() );
    workpiece->get_craft_results().owner_selects_destination = true;
    craft_resolve_overdue_passive( *workpiece, calendar::turn, workpiece );
    if( !lifetime || !workpiece ) {
        return false;
    }
    who.assign_activity( craft_activity_actor( workpiece, false, &who, true ) );
    return true;
}

bool start_read( Character &who, map &here, const JsonObject &request )
{
    if( who.activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    item_source identity;
    request.read( "book", identity, true );
    item_location book = resolve_item_source( who, here, identity );
    if( !book || !book->is_book() || book->get_use( "learn_spell" ) ||
        activity_helpers::activity_item_reserved_for_other( *book, who ) ) {
        return false;
    }
    item_location ereader;
    if( request.has_member( "ereader" ) ) {
        request.read( "ereader", identity, true );
        ereader = resolve_item_source( who, here, identity );
        if( !ereader || !ereader->ammo_sufficient( &who ) ||
            activity_helpers::activity_item_reserved_for_other( *ereader, who ) ||
            !ereader->has_item( *book ) ) {
            return false;
        }
    }
    if( book.is_efile() && !ereader ) {
        return false;
    }
    std::vector<std::string> reasons;
    const Character *reader = who.get_book_reader( *book, reasons );
    if( !reader ) {
        for( const std::string &reason : reasons ) {
            who.add_msg_if_player( m_bad, reason );
        }
        return false;
    }
    const character_action_guard lifetime( who );
    const bool identified = who.has_identified( book->typeId() );
    if( identified && book->typeId() == itype_guidebook ) {
        who.add_msg_if_player( m_info, get_hint() );
        get_event_bus().send<event_type::reads_book>( who.getID(), book->typeId() );
        if( lifetime ) {
            who.mod_moves( -100 );
        }
        return true;
    }
    const bool martial = book->type->use_methods.count( "MA_MANUAL" ) != 0;
    if( identified && martial && ( who.get_stamina() < who.get_stamina_max() / 10 ||
                                   who.has_martialart( martial_art_learned_from( *book->type ) ) ) ) {
        return false;
    }
    const bool continuous = identified && request.get_bool( "continuous", false );
    int learner_id = -1;
    if( continuous && !martial ) {
        const int selected = request.get_bool( "self", false ) ? who.getID().get_value() :
                             request.get_int( "learner", -1 );
        const Character *learner = selected == who.getID().get_value() ? &who : nullptr;
        for( Character *helper : who.get_crafting_helpers() ) {
            if( helper->getID().get_value() == selected ) {
                learner = helper;
                break;
            }
        }
        if( !learner || learner->get_book_mastery( *book ) != book_mastery::LEARNING ||
            ( learner != reader && learner->is_deaf() ) ||
            ( !learner->fun_to_read( *book ) && !learner->has_morale_to_read() ) ) {
            return false;
        }
        learner_id = selected;
    }
    player_activity activity( read_activity_actor( who.time_to_read( *book, *reader ), book,
            ereader, continuous, learner_id ) );
    activity.set_execution( activity_execution::authoritative );
    who.assign_activity( activity );
    return lifetime && owns_inventory_activity( who );
}

bool start_firstaid( Character &who, map &here, const JsonObject &request )
{
    item_source identity;
    request.read( "source", identity, true );
    item_location source = resolve_item_source( who, here, identity );
    Character *patient = &who;
    if( !request.get_bool( "self", false ) ) {
        tripoint_abs_ms position;
        request.read( "target", position, true );
        patient = here.inbounds( position ) ?
                  get_creature_tracker().creature_at<Character>( here.get_bub( position ) ) : nullptr;
        const std::string player = request.get_string( "target_player", "" );
        if( !patient || ( !player.empty() ? partner_identity( patient->getID() ).str() != player :
                          partner_identity( patient->getID() ).valid() || !patient->is_npc() ||
                          patient->getID().get_value() != request.get_int( "target_npc", -1 ) ) ) {
            return false;
        }
    }
    const bodypart_str_id part( request.get_string( "bodypart" ) );
    return part.is_valid() && start_owned_healing( who, *patient, source, part.id(),
            request.get_bool( "allow_theft", false ) );
}

bool start_consume( Character &who, map &here, const JsonObject &request )
{
    if( who.activity || who.is_dead_state() || who.get_moves() <= 0 ) {
        return false;
    }
    item_source identity;
    request.read( "source", identity, true );
    item_location source = resolve_item_source( who, here, identity );
    const bool consequences = request.get_bool( "allow_consequences", false );
    const bool theft = request.get_bool( "allow_theft", false );
    if( !owned_consumption_allowed( who, source, consequences, theft ) ) {
        return false;
    }
    who.last_item = source->typeId();
    who.assign_activity( consume_activity_actor( source, false, true, consequences, theft ) );
    return owns_inventory_activity( who );
}

void start_movement( Character &who, map &here, const JsonObject &request, bool vertical )
{
    if( who.activity || who.get_moves() <= 0 ) {
        return;
    }
    tripoint_abs_ms origin;
    tripoint_rel_ms direction;
    walk_move_choices choices;
    vertical_move_selection vertical_choice;
    if( vertical ) {
        request.read( "vertical", vertical_choice, true );
        origin = vertical_choice.origin;
        if( ( vertical_choice.direction != -1 && vertical_choice.direction != 1 ) ||
            ( vertical_choice.action != "stairs" && vertical_choice.action != "ladder" &&
              vertical_choice.action != "climb" && vertical_choice.action != "ledge_jump" &&
              vertical_choice.action != "ledge_fall" && vertical_choice.action != "ledge_glide" ) ) {
            return;
        }
    } else {
        request.read( "origin", origin, true );
        request.read( "direction", direction, true );
        request.read( "choices", choices, true );
        if( direction.z() != 0 || std::abs( direction.x() ) > 1 || std::abs( direction.y() ) > 1 ||
            direction == tripoint_rel_ms::zero || !choices.destination ) {
            return;
        }
    }
    const move_mode_id mode( request.get_string( "mode" ) );
    if( origin != who.pos_abs() || !mode.is_valid() ) {
        return;
    }
    const character_action_guard lifetime( who );
    if( mode != who.current_movement_mode() && who.can_switch_to( mode ) ) {
        const int cost = who.move_mode_switch_cost( who.current_movement_mode(), mode );
        who.set_movement_mode( mode );
        if( lifetime && who.current_movement_mode() == mode ) {
            who.mod_moves( -cost );
        }
    }
    if( !lifetime || who.pos_abs() != origin ) {
        return;
    }
    const activity_execution previous = who.activity.execution();
    who.activity.set_execution( activity_execution::authoritative );
    const on_out_of_scope restore_execution( [&]() {
        if( lifetime && !who.activity ) {
            who.activity.set_execution( previous );
        }
    } );
    if( vertical ) {
        execute_vertical_move( who, here, vertical_choice );
    } else {
        const ccb::protocol::WalkMoveCmd cmd =
            ccb::domains::game::to_walk_move_cmd( choices, direction.x(), direction.y(), direction.z() );
        ccb::protocol::WorldCommand world_cmd;
        world_cmd.payload = cmd;
        ccb::domains::movement::default_movement_system().execute( world_cmd, who, here );
    }
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void craft_notice::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "message", message );
    out.member( "alarm", alarm );
    out.end_object();
}

void craft_notice::deserialize( const JsonObject &data )
{
    data.read( "message", message, true );
    data.read( "alarm", alarm, true );
}

void notify_craft_owner( character_id owner, const std::string &message, bool alarm )
{
    if( auto *recipient = g->multiplayer_session().find_remote( owner ) ) {
        recipient->inventory_activity.notices.push_back( { message, alarm } );
    }
}

std::string take_craft_notifications( inventory_activity_host_state &state )
{
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.write( state.notices );
    state.notices.clear();
    return encoded.str();
}

void apply_craft_notifications( const JsonObject &state )
{
    std::vector<craft_notice> notices;
    state.read( "craft_notices", notices );
    auto &pending = g->multiplayer_session().client_inventory_activity.notices;
    pending.insert( pending.end(), notices.begin(), notices.end() );
}

bool owns_inventory_activity( const Character &who )
{
    if( who.activity && who.activity.execution() == activity_execution::authoritative ) {
        return true;
    }
    const auto *build = dynamic_cast<const build_construction_activity_actor *>
                        ( who.activity.actor.get() );
    const auto *craft = dynamic_cast<const craft_activity_actor *>( who.activity.actor.get() );
    const auto *actor = dynamic_cast<const reload_activity_actor *>( who.activity.actor.get() );
    const auto *unload = dynamic_cast<const unload_activity_actor *>( who.activity.actor.get() );
    const auto *insert = dynamic_cast<const insert_item_activity_actor *>( who.activity.actor.get() );
    const auto *consume = dynamic_cast<const consume_activity_actor *>( who.activity.actor.get() );
    const auto *firstaid = dynamic_cast<const firstaid_activity_actor *>( who.activity.actor.get() );
    return ( build && build->is_server_owned() && !build->is_client_view() ) ||
           ( craft && craft->is_server_owned() && !craft->is_client_view() ) ||
           ( firstaid && firstaid->is_server_owned() && !firstaid->is_client_view() ) ||
           ( actor && actor->is_server_owned() && !actor->is_client_view() ) ||
           ( unload && unload->is_server_owned() && !unload->is_client_view() ) ||
           ( insert && insert->is_server_owned() && !insert->is_client_view() ) ||
           ( consume && consume->is_server_owned() && !consume->is_client_view() );
}

bool inventory_activity_view( const player_activity &activity )
{
    if( activity.execution() == activity_execution::presentation ) {
        return true;
    }
    const auto *build = dynamic_cast<const build_construction_activity_actor *>( activity.actor.get() );
    const auto *craft = dynamic_cast<const craft_activity_actor *>( activity.actor.get() );
    const auto *actor = dynamic_cast<const reload_activity_actor *>( activity.actor.get() );
    const auto *unload = dynamic_cast<const unload_activity_actor *>( activity.actor.get() );
    const auto *insert = dynamic_cast<const insert_item_activity_actor *>( activity.actor.get() );
    const auto *consume = dynamic_cast<const consume_activity_actor *>( activity.actor.get() );
    const auto *firstaid = dynamic_cast<const firstaid_activity_actor *>( activity.actor.get() );
    return ( build && build->is_client_view() ) || ( craft && craft->is_client_view() ) ||
           ( firstaid && firstaid->is_client_view() ) || ( actor && actor->is_client_view() ) ||
           ( unload && unload->is_client_view() ) ||
           ( insert && insert->is_client_view() ) || ( consume && consume->is_client_view() );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
