#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_vehicle_leisure.h"
#include "activities/player_activity.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/sleep.h"
#include "domains/combat/melee.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/crafting/keg.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/items/furniture_reload.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/item_move.h"
#include "domains/items/item_source.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/map/zone_edit.h"
#include "domains/map/zone_work.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "protocol/handles.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace ccb::internal::mp_split
{
using namespace cata_mp;

namespace
{

void handle_farming_start( Character &who, map &here, const JsonObject &request,
                           inventory_activity_host_state &state )
{
    farming_command command;
    request.read( "farm", command, true );
    state.refresh_observers = true;
    if( here.inbounds( command.target.position ) ) {
        state.changed_tiles.push_back( command.target.position );
    }
    state.changed_tiles.push_back( who.pos_abs() );
    // Selected supplies and sap destinations may be on another
    // nearby tile. Resolve their real positions before moving them.
    for( const auto *source : {
             &command.tap, &command.container
         } ) {
        if( *source ) {
            const item_location value = ::resolve_item_source( who, here, **source, pickup_range );
            if( value ) {
                state.changed_tiles.push_back( value.pos_abs() );
            }
        }
    }
    if( command.sap_destination && command.container ) {
        const item_location source = ::resolve_item_source( who, here, *command.container, pickup_range );
        liquid_dest_opt destination;
        std::optional<int> tank;
        if( source && resolve_liquid_destination( who, *command.sap_destination, *source,
                destination, tank ) ) {
            const tripoint_abs_ms target = destination.dest_opt == LD_ITEM ?
                                           destination.item_loc.pos_abs() :
                                           here.get_abs( destination.dest_opt == LD_VEH ?
                                                   destination.veh->bub_part_pos( here, *tank ) : destination.pos );
            if( here.inbounds( target ) ) {
                state.changed_tiles.push_back( target );
            }
        }
    }
    execute_farming_command( who, command );
}

void handle_smash_start( Character &who, map &here, const JsonObject &request,
                         inventory_activity_host_state &state,
                         const character_action_guard &lifetime )
{
    tripoint_abs_ms origin;
    tripoint_abs_ms target;
    ter_str_id terrain;
    furn_str_id furniture;
    request.read( "origin", origin, true );
    request.read( "target", target, true );
    request.read( "terrain", terrain, true );
    request.read( "furniture", furniture, true );
    const bool theft = request.get_bool( "allow_vehicle_theft", false );
    bash_activity_actor continuation( who, target, terrain, furniture,
                                      request.get_int64( "vehicle" ), theft );
    if( !who.mind().activity && who.get_moves() > 0 && origin == who.pos_abs() &&
        continuation.can_smash_at( who, here ) ) {
        tripoint_bub_ms position = here.get_bub( target );
        ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        const auto *ops = world != nullptr ? world->session_domain_ops() : nullptr;
        if( melee::has_revivable_corpse( here, position ) ||
            ( ops != nullptr &&
              ops->warn_character_maybe_anger_local_faction(
                  *world, who, true, false,
                  request.get_bool( "allow_faction_consequences", false ) ) ) ) {
            state.changed_tiles.push_back( target );
            state.refresh_observers = true;
            const auto context = here.get_context_reference();
            const auto activity = who.mind().activity.identity_generation();
            const std::string name = here.has_furn( position ) ? here.furnname( position ) :
                                     here.tername( position );
            const ccb::sim::session::SmashSummary result =
                ops != nullptr
                ? ops->smash_tile( who, here,
                                   ccb::protocol::world_coord{ position.x(), position.y(), position.z() },
                                   theft )
                : ccb::sim::session::SmashSummary{};
            if( lifetime && result.did_smash ) {
                if( result.success ) {
                    who.add_msg_player_or_npc( m_good, _( "You smash the %s to pieces!" ),
                                               _( "<npcname> smashes the %s to pieces!" ), name );
                } else if( !result.can_smash ) {
                    who.add_msg_player_or_npc( m_info, _( "You can't damage the %s." ),
                                               _( "<npcname> can't damage the %s." ), name );
                }
            }
            if( lifetime && context && who.mind().activity.identity_generation() == activity &&
                result.did_smash && result.can_smash && !result.success &&
                continuation.can_smash_at( who, here ) ) {
                player_activity work{ continuation };
                work.set_execution( activity_execution::authoritative );
                who.assign_activity( work );
            }
        }
    }
}

bool try_handle_zone_and_vehicle_start(
    Character &who, map &here, const JsonObject &request, const std::string &kind,
    inventory_activity_host_state &state, bool &zone_editor_requested, bool &zone_action_menu,
    const character_action_guard &lifetime )
{
    if( kind == "zone_query" ) {
        zone_editor_requested = !who.mind().activity;
        zone_action_menu = request.get_bool( "zone_actions", false );
    } else if( kind == "item_move" ) {
        item_move_selection selection;
        request.read( "move", selection, true );
        start_owned_item_move( who, here, std::move( selection ) );
    } else if( kind == "wear" ) {
        if( request.get_array( "equipment" ).size() <= max_wear_selection ) {
            std::vector<equipment_intent> selection;
            request.read( "equipment", selection, true );
            start_owned_wear( who, here, std::move( selection ) );
        }
    } else if( kind == "vehicle_work" ) {
        vehicle_work_selection selection;
        request.read( "work", selection, true );
        if( vehicle_activity_actor::start_owned_work( who, here, selection ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( selection.position );
            if( selection.allow_theft || selection.allow_flight_loss || selection.owner.is_null() ) {
                state.refresh_vehicle_snapshots.push_back( selection.vehicle_uid );
            }
        } else if( lifetime ) {
            who.add_msg_if_player( m_info,
                                   _( "The vehicle work is no longer available or its requirements are unmet." ) );
        }
    } else if( kind == "smash" ) {
        handle_smash_start( who, here, request, state, lifetime );
    } else if( kind == "zone_work" ) {
        state.tracks_body = state.tracks_needs = state.refresh_observers = true;
        start_owned_zone_work( who, request.get_string( "zone_action" ) );
    } else if( kind == "zone_edit" ) {
        zone_edit_batch batch;
        request.read( "zones", batch, true );
        ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        state.refresh_observers = ( world != nullptr && world->zones() != nullptr ) ?
                                  zone_edit_session::apply( who, *world->zones(), batch ) : false;
        if( !state.refresh_observers ) {
            who.add_msg_if_player( m_warning,
                                   _( "The zones could not be changed.  "
                                      "Reopen the zone manager to refresh them." ) );
        }
    } else if( kind == "zone_sort" ) {
        const int scope = request.get_int( "scope", -1 );
        state.tracks_needs = true;
        state.refresh_observers = true;
        if( scope >= 0 && scope <= static_cast<int>( zone_scope::personal_only ) ) {
            start_owned_zone_sort( who, static_cast<zone_scope>( scope ) );
        }
    } else {
        return false;
    }
    return true;
}
} // namespace

bool try_handle_world_interact_start(
    Character &who, map &here, const JsonObject &request, const std::string &kind,
    inventory_activity_host_state &state, bool &zone_editor_requested, bool &zone_action_menu,
    const character_action_guard &lifetime )
{
    if( kind == "sleep" ) {
        sleep_selection choice;
        request.read( "sleep", choice, true );
        state.refresh_observers = start_sleep( who, here, choice, activity_execution::authoritative );
    } else if( kind == "wait" ) {
        wait_selection choice;
        request.read( "wait", choice, true );
        state.refresh_observers = start_wait( who, here, choice, activity_execution::authoritative );
    } else if( kind == "farming" ) {
        handle_farming_start( who, here, request, state );
    } else if( kind == "kiln" ) {
        charcoal_kiln::command command;
        request.read( "kiln", command, true );
        if( charcoal_kiln::execute( who, here, command ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( command.target.position );
        }
    } else if( kind == "smoking_rack" ) {
        smoking_rack::command command;
        request.read( "rack", command, true );
        if( smoking_rack::execute( who, here, command, &state.changed_tiles ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( command.target.position );
        }
    } else if( kind == "fermentation" ) {
        fermentation_vessel::command command;
        request.read( "vessel", command, true );
        if( fermentation_vessel::execute( who, here, command ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( command.target.position );
            state.changed_tiles.push_back( command.origin );
        }
    } else if( kind == "keg" ) {
        keg::command command;
        request.read( "keg", command, true );
        if( keg::execute( who, here, command, true, &state.changed_tiles ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( command.target.position );
        }
    } else if( kind == "furniture_reload" ) {
        furniture_reload::command command;
        request.read( "reload", command, true );
        if( furniture_reload::execute( who, here, command, &state.changed_tiles ) ) {
            state.refresh_observers = true;
            state.changed_tiles.push_back( command.target.position );
            refresh_vehicles_at_changed_tiles( here, state );
        }
    } else {
        return try_handle_zone_and_vehicle_start(
                   who, here, request, kind, state, zone_editor_requested, zone_action_menu, lifetime );
    }
    return true;
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
