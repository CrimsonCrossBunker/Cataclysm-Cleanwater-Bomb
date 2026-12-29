#include "activities/activity_actor.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>
#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "sim/world/choice_session.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );
static const itype_id itype_paper( "paper" );
static const skill_id skill_mechanics( "mechanics" );

void autodrive_activity_actor::update_player_vehicle( Character &who )
{
    const bool in_vehicle = who.body_state().in_vehicle && who.body_state().controlling_vehicle;
    const optional_vpart_position vp = target_map( who ).veh_at( who.pos_bub() );
    if( !( vp && in_vehicle ) ) {
        player_vehicle = nullptr;
    } else {
        player_vehicle = &vp->vehicle();
    }
}

void autodrive_activity_actor::start( player_activity &, Character &who )
{
    update_player_vehicle( who );
    if( player_vehicle == nullptr ) {
        who.cancel_activity();
    } else {
        player_vehicle->is_autodriving = true;
    }
}

void autodrive_activity_actor::do_turn( player_activity &act, Character &who )
{
    map &here = target_map( who );

    if( who.body_state().in_vehicle && who.body_state().controlling_vehicle && player_vehicle ) {
        if( who.get_moves() <= 0 ) {
            // out of moves? the driver's not doing anything this turn
            // (but the vehicle will continue moving)
            return;
        }
        switch( ccb::domains::vehicles::autopilot::do_autodrive( *( player_vehicle ),  here, who ) ) {
            case autodrive_result::ok:
                if( who.get_moves() > 0 ) {
                    // if do_autodrive() didn't eat up all our moves, end the turn
                    // equivalent to player pressing the "pause" button
                    who.set_moves( 0 );
                }
                if( who.world() != nullptr ) {
                    sounds::reset_markers( *who.world() );
                }
                break;
            case autodrive_result::abort:
                who.cancel_activity();
                break;
            case autodrive_result::finished:
                act.moves_left = 0;
                break;
        }
    } else {
        who.cancel_activity();
    }
}

void autodrive_activity_actor::canceled( player_activity &act, Character &who )
{
    // The activity might be canceled because the driver got unboarded, in which case we may not have a valid pointer anymore (e.g. summoned vehicle).
    update_player_vehicle( who );

    who.add_msg_if_player( m_info, _( "Auto drive canceled." ) );
    if( player_vehicle ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( *( player_vehicle ),  false );
    }
    ccb::sim::prompts::omap_force_quit();
    act.set_to_null();
}

void autodrive_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( m_info, _( "You have reached your destination." ) );
    ccb::domains::vehicles::autopilot::stop_autodriving( *( player_vehicle ),  false );
    ccb::sim::prompts::omap_force_quit();
    act.set_to_null();
}

void autodrive_activity_actor::serialize( JsonOut &jsout ) const
{
    // Activity is not being saved but still provide some valid json if called.
    jsout.write_null();
}

std::unique_ptr<activity_actor> autodrive_activity_actor::deserialize( JsonValue & )
{
    return autodrive_activity_actor().clone();
}

bash_activity_actor::bash_activity_actor( const Character &who, const tripoint_abs_ms &where,
        const ter_str_id &terrain, const furn_str_id &furniture, int64_t vehicle,
        bool allow_vehicle_theft ) :
    owned_target( where ), origin( who.pos_abs() ), operator_id( who.getID() ),
    terrain( terrain ), furniture( furniture ), vehicle( vehicle ),
    allow_vehicle_theft( allow_vehicle_theft ), awaiting_confirmation( true )
{
}

bool bash_activity_actor::can_smash_at( const Character &who, map &here ) const
{
    if( !owned_target || who.getID() != operator_id || who.pos_abs() != origin ||
        who.is_dead_state() || who.body_state().controlling_vehicle ||
        who.has_effect( effect_incorporeal ) ||
        who.has_flag( json_flag_CANNOT_ATTACK ) ||
        who.has_active_mutation( trait_SHELL2 ) ||
        who.has_active_mutation( trait_SHELL3 ) ||
        !here.inbounds( origin ) || !here.inbounds( *owned_target ) ||
        owned_target->z() != origin.z() || square_dist( owned_target->xy(), origin.xy() ) > 1 ) {
        return false;
    }
    const tripoint_bub_ms position = here.get_bub( *owned_target );
    const auto at = here.veh_at( position );
    return here.ter( position ).id() == terrain && here.furn( position ).id() == furniture &&
           vehicle == ( at ? at->vehicle().uid().get_value() : 0 );
}

void bash_activity_actor::do_turn( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const bool owned = owned_target.has_value();
    if( ( owned && !can_smash_at( who, here ) ) ||
        ( !owned && ( who.world() == nullptr || &who != who.world()->primary_character() ) ) ) {
        who.cancel_activity();
        return;
    }
    if( awaiting_confirmation ) {
        return;
    }

    const character_action_guard actor( who );
    const auto context = here.get_context_reference();
    const auto generation = act.identity_generation();
    const auto theft = owned ? std::optional<bool>( allow_vehicle_theft ) : std::nullopt;
    while( who.get_moves() > 0 ) {
        tripoint_bub_ms position = owned ? here.get_bub( *owned_target ) : target;
        const int moves = who.get_moves();
        const Character::smash_result result = ccb::domains::character::smash( who,  here, position,
                                               theft );
        if( !actor || !context || who.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( !owned ) {
            target = position;
        }
        if( !result.did_smash ) {
            who.add_msg_player_or_npc( m_info, _( "Something got in the way of smashing." ),
                                       _( "Something got in the way of <npcname>'s smashing." ) );
        } else if( !result.success && !result.can_smash ) {
            who.add_msg_player_or_npc( m_info, _( "You're no longer able to make progress smashing here." ),
                                       _( "<npcname> can no longer make progress smashing here." ) );
        }
        if( result.success || !result.did_smash || !result.can_smash ||
            who.get_moves() >= moves || ( owned && !can_smash_at( who, here ) ) ) {
            who.cancel_activity();
            return;
        }
    }
}

void bash_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    if( owned_target ) {
        jsout.member( "owned_target", *owned_target );
        jsout.member( "origin", origin );
        jsout.member( "operator_id", operator_id );
        jsout.member( "terrain", terrain );
        jsout.member( "furniture", furniture );
        jsout.member( "vehicle", vehicle );
        jsout.member( "allow_vehicle_theft", allow_vehicle_theft );
        jsout.member( "awaiting_confirmation", awaiting_confirmation );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> bash_activity_actor::deserialize( JsonValue &jsin )
{
    bash_activity_actor actor( tripoint_bub_ms::zero );

    JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    if( data.has_member( "owned_target" ) ) {
        actor.owned_target.emplace();
        data.read( "owned_target", *actor.owned_target, true );
        data.read( "origin", actor.origin, true );
        data.read( "operator_id", actor.operator_id, true );
        data.read( "terrain", actor.terrain, true );
        data.read( "furniture", actor.furniture, true );
        data.read( "vehicle", actor.vehicle, true );
        data.read( "allow_vehicle_theft", actor.allow_vehicle_theft, true );
        data.read( "awaiting_confirmation", actor.awaiting_confirmation, true );
    }
    return actor.clone();
}

void contextual_action_activity_actor::do_turn( player_activity &act, Character &you )
{
    if( next_action >= actions.size() || you.world() == nullptr ) {
        act.set_to_null();
        return;
    }
    if( !ccb::domains::game::check_safe_mode_allowed( *you.world() ) ) {
        you.add_msg_if_player( m_warning,
                               _( "Queued actions paused because a hostile creature is nearby." ) );
        act.set_to_null();
        return;
    }

    if( next_action + 1 < actions.size() ) {
        player_activity continuation( contextual_action_activity_actor( target, actions,
                                      next_action + 1 ) );
        continuation.auto_resume = true;
        you.mind().backlog.push_front( continuation );
    }

    const action_id action = actions[next_action];
    const tripoint_bub_ms local_target = target_map( you ).get_bub( target );
    ccb::sim::WorldRuntime *const world = you.world();
    act.set_to_null();
    if( world != nullptr ) {
        ccb::domains::game::execute_contextual_action( *world, action, local_target );
    }
}

void contextual_action_activity_actor::serialize( JsonOut &jsout ) const
{
    std::vector<int> serialized_actions;
    serialized_actions.reserve( actions.size() );
    for( const action_id action : actions ) {
        serialized_actions.push_back( static_cast<int>( action ) );
    }

    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "actions", serialized_actions );
    jsout.member( "next_action", static_cast<std::uint64_t>( next_action ) );
    jsout.end_object();
}

std::unique_ptr<activity_actor> contextual_action_activity_actor::deserialize( JsonValue &jsin )
{
    tripoint_abs_ms target = tripoint_abs_ms::zero;
    std::vector<int> serialized_actions;
    std::uint64_t serialized_next_action = 0;

    JsonObject data = jsin.get_object();
    data.read( "target", target );
    data.read( "actions", serialized_actions );
    data.read( "next_action", serialized_next_action );

    std::vector<action_id> actions;
    actions.reserve( serialized_actions.size() );
    for( const int action : serialized_actions ) {
        actions.push_back( static_cast<action_id>( action ) );
    }
    const std::size_t next_action =
        serialized_next_action < actions.size() ?
        static_cast<std::size_t>( serialized_next_action ) : actions.size();

    return std::make_unique<contextual_action_activity_actor>( target, std::move( actions ),
            next_action );
}

void bookbinder_copy_activity_actor::start( player_activity &act, Character & )
{
    pages = bookbinder_copy_activity_actor::pages_for_recipe( *rec_id );
    act.moves_total = to_moves<int>( pages * 10_minutes );
    act.moves_left = to_moves<int>( pages * 10_minutes );
}

void bookbinder_copy_activity_actor::do_turn( player_activity &, Character &p )
{
    if( p.fine_detail_vision_mod() > 4.0f ) {
        p.cancel_activity();
        p.add_msg_if_player( m_info, _( "It's too dark to write!" ) );
        return;
    }
}

void bookbinder_copy_activity_actor::finish( player_activity &act, Character &p )
{
    if( !ccb::domains::items::can_contain( *( book_binder ),  item( itype_paper,
                                           calendar::now( p.world() ), pages ) ).success() ) {
        debugmsg( "Book binder can not contain '%s' recipe when it should.", rec_id.str() );
        act.set_to_null();
        return;
    }

    std::set<recipe_id> recipes = ccb::domains::items::get_saved_recipes( *( book_binder ) );

    if( recipes.emplace( rec_id ).second ) { // if .second is true then recipe was inserted
        const std::vector<const item *> writing_tools_filter =
        p.crafting_inventory().items_with( [&]( const item & it ) {
            // Match the local-only crafting drain so the filter doesn't pick
            // a multimag tool that ammo_sufficient counts via UPS/bionic.
            const bool enough = ccb::domains::items::uses_firing_requirements( it )
                                ? ( !ccb::domains::items::needs_charges_to_use( it ) ||
                                    ccb::domains::items::tool_uses_remaining_local( it ) > 0 )
                                : ccb::domains::items::ammo_sufficient( it,  &p );
            return it.has_flag( flag_WRITE_MESSAGE ) && enough;
        } );

        std::vector<tool_comp> writing_tools;
        writing_tools.reserve( writing_tools_filter.size() );
        for( const item *tool : writing_tools_filter ) {
            writing_tools.emplace_back( tool->typeId(), 1 );
        }

        temp_crafting_inventory map_inv;
        map_inv.form_from_map( p.pos_bub(), pickup_range, &p );
        const comp_selection<tool_comp> selected_tool =
            ccb::domains::character::select_tool_component( p, writing_tools, pages, map_inv );
        if( selected_tool.use_from == usage_from::cancel ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( p.world() );
            if( cs == nullptr || !cs->has_pending_choice() ) {
                act.set_to_null();
            }
            return;
        }

        ccb::domains::items::set_saved_recipes( *( book_binder ),  recipes );
        p.add_msg_if_player( m_good, _( "You copy the recipe for %1$s into your recipe book." ),
                             rec_id->result_name() );

        p.use_charges( itype_paper, pages );
        ccb::domains::character::consume_tools( p, selected_tool, pages );
        book_binder->put_in( item( itype_paper, calendar::now( p.world() ), pages ),
                             pocket_type::MAGAZINE );
    } else {
        debugmsg( "Recipe book already has '%s' recipe when it should not.", rec_id.str() );
    }

    act.set_to_null();
}

void bookbinder_copy_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "book_binder", book_binder );
    jsout.member( "rec_id", rec_id );
    jsout.member( "pages", pages );
    jsout.end_object();
}

std::unique_ptr<activity_actor> bookbinder_copy_activity_actor::deserialize( JsonValue &jsin )
{
    bookbinder_copy_activity_actor actor;

    JsonObject jsobj = jsin.get_object();
    jsobj.read( "book_binder", actor.book_binder );
    jsobj.read( "rec_id", actor.rec_id );
    jsobj.read( "pages", actor.pages );

    return actor.clone();
}

vehicle *hotwire_car_activity_actor::target_vehicle( Character &who )
{
    map &here = target_map( who );
    if( vehicle_id == 0 ) {
        // Legacy saves identified the first part by position. Bind it once, then
        // use the current operator's control position for access checks.
        const optional_vpart_position old = here.veh_at( target );
        if( !old ) {
            return nullptr;
        }
        vehicle_id = old->vehicle().uid().get_value();
        target = who.pos_abs();
        for( const vpart_reference &control : old->vehicle().get_avail_parts( "CONTROLS" ) ) {
            if( rl_dist( control.pos_abs(), who.pos_abs() ) <= 1 ) {
                target = control.pos_abs();
                break;
            }
        }
    }
    vehicle *found = vehicle::find_vehicle_by_uid( here, vehicle_id );
    return found &&
           vehicle_control_accessible( who, here, *found, target, "hotwire" ) ? found : nullptr;
}

void hotwire_car_activity_actor::start( player_activity &act, Character &who )
{
    if( !target_vehicle( who ) ) {
        act.set_to_null();
        return;
    }
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void hotwire_car_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !target_vehicle( who ) ) {
        act.set_to_null();
        return;
    }
    if( calendar::once_every( who.world(), 5_minutes ) ) {
        who.practice( skill_mechanics, 1, 2, true );
    }
}

void hotwire_car_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    vehicle *found = target_vehicle( who );
    if( !found ) {
        return;
    }
    map &here = target_map( who );
    vehicle &veh = *found;

    int skill = round( ccb::domains::character::get_average_skill_level( who,  skill_mechanics ) );
    if( skill > ccb::sim::random::range( who.world(),  1, 6 ) ) {
        // Success
        who.add_msg_if_player( _( "You found the wire that starts the engine." ) );
        veh.is_locked = false;
        ccb::domains::vehicles::interaction::clear_immobilizer( veh );
    } else if( skill > ccb::sim::random::range( who.world(),  0, 4 ) ) {
        // Soft fail
        who.add_msg_if_player( _( "You found a wire that looks like the right one." ) );
        veh.is_alarm_on = ccb::domains::vehicles::interaction::has_security_working( veh,  here );
        veh.is_locked = false;
        ccb::domains::vehicles::interaction::clear_immobilizer( veh );
    } else if( !veh.is_alarm_on ) {
        // Hard fail
        who.add_msg_if_player( _( "The red wire always starts the engine, doesn't it?" ) );
        veh.is_alarm_on = ccb::domains::vehicles::interaction::has_security_working( veh,  here );
    } else {
        // Already failed
        who.add_msg_if_player(
            _( "By process of elimination, you found the wire that starts the engine." ) );
        veh.is_locked = false;
        ccb::domains::vehicles::interaction::clear_immobilizer( veh );
    }
}

void hotwire_car_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "target", target );
    jsout.member( "moves_total", moves_total );
    jsout.member( "vehicle_id", vehicle_id );

    jsout.end_object();
}

std::unique_ptr<activity_actor> hotwire_car_activity_actor::deserialize( JsonValue &jsin )
{
    hotwire_car_activity_actor actor( 0, tripoint_abs_ms::zero );

    JsonObject data = jsin.get_object();

    data.read( "target", actor.target );
    data.read( "moves_total", actor.moves_total );
    data.read( "vehicle_id", actor.vehicle_id );

    return actor.clone();
}

