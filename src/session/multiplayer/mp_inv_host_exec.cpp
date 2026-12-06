#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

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

#include "activities/activity_host_context.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/crafting/butchery.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_edit.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/disassembly.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_move.h"
#include "domains/items/item_source.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_view.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/crafting/recipe.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/repair_activity.h"
#include "domains/systems/safecracking.h"
#include "domains/systems/spell_casting_choice.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_heating.h"
#include "domains/movement/vertical_movement.h"
#include "domains/map/line.h"
#include "sim/session/session_domain_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_CHOP_LOGS( "ACT_CHOP_LOGS" );
static const activity_id ACT_CHOP_PLANKS( "ACT_CHOP_PLANKS" );
static const activity_id ACT_CHOP_TREE( "ACT_CHOP_TREE" );
static const activity_id ACT_CHURN( "ACT_CHURN" );
static const activity_id ACT_FILL_LIQUID( "ACT_FILL_LIQUID" );
static const activity_id ACT_FURNITURE_MOVE( "ACT_FURNITURE_MOVE" );
static const activity_id ACT_GLIDE( "ACT_GLIDE" );
static const activity_id ACT_HOTWIRE_CAR( "ACT_HOTWIRE_CAR" );
static const activity_id ACT_LONGSALVAGE( "ACT_LONGSALVAGE" );
static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
static const activity_id ACT_WEAR( "ACT_WEAR" );
static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_REMOTE_VEHICLE( "ACT_REMOTE_VEHICLE" );
static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
static const activity_id ACT_START_ENGINES( "ACT_START_ENGINES" );
static const activity_id ACT_START_FIRE( "ACT_START_FIRE" );
static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const activity_id ACT_VEHICLE_FOLD( "ACT_VEHICLE_FOLD" );
static const activity_id ACT_VEHICLE_UNFOLD( "ACT_VEHICLE_UNFOLD" );
static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );

namespace cata_mp
{
using namespace ccb::internal::mp_split;

namespace
{

bool is_observer_refresh_activity( const activity_id &id )
{
    return id == ACT_START_ENGINES ||
           id == ACT_START_FIRE ||
           id == ACT_CHOP_TREE ||
           id == ACT_CHOP_LOGS ||
           id == ACT_CHOP_PLANKS ||
           id == ACT_CHURN ||
           id == ACT_LONGSALVAGE ||
           id == ACT_VEHICLE_FOLD ||
           id == ACT_VEHICLE_UNFOLD ||
           id == ACT_HOTWIRE_CAR ||
           id == ACT_REMOTE_VEHICLE ||
           id == ACT_FILL_LIQUID ||
           id == ACT_SPELLCASTING ||
           id == ACT_MOVE_LOOT ||
           id == ACT_FURNITURE_MOVE ||
           id == ACT_MOVE_ITEMS ||
           id == ACT_WEAR ||
           id == ACT_GLIDE ||
           id == ACT_TRAIN ||
           id == ACT_WAIT_NPC ||
           id == ACT_SOCIALIZE;
}

void collect_activity_replication_hints( Character &who, map &here,
        inventory_activity_host_state &state )
{
    if( state.dialogue_session ) {
        state.tracks_dialogue = state.tracks_body = state.tracks_needs = true;
        if( !dialogue_session_participants_alive( *state.dialogue_session ) ) {
            dialogue_session_finish( *state.dialogue_session, who );
            state.dialogue_session.reset();
        }
    }
    const bool authoritative = who.mind().activity &&
                               who.mind().activity.execution() == activity_execution::authoritative;
    activity_host_tracking tracking;
    tracking.authoritative = authoritative;
    if( who.mind().activity && who.mind().activity.actor ) {
        who.mind().activity.actor->collect_host_replication_hints( who, here, tracking );
    }
    state.tracks_body = state.tracks_body || tracking.tracks_body;
    state.tracks_needs = state.tracks_needs || tracking.tracks_needs;
    state.tracks_crafting = state.tracks_crafting || tracking.tracks_crafting;
    if( tracking.healing_patient.is_valid() ) {
        state.healing_patient = tracking.healing_patient;
    }
    if( authoritative ) {
        state.tracks_item_use = state.tracks_body = state.tracks_needs = true;
        state.refresh_observers = state.refresh_observers ||
                                  is_observer_refresh_activity( who.mind().activity.id() );
        if( who.mind().activity.id() == ACT_START_FIRE || who.mind().activity.id() == ACT_FILL_LIQUID ) {
            for( const tripoint_bub_ms &p : here.points_in_radius( who.pos_bub( here ), 1 ) ) {
                state.changed_tiles.push_back( here.get_abs( p ) );
            }
        }
    }
    state.refresh_observers = state.refresh_observers || tracking.refresh_observers;
    state.changed_tiles.insert( state.changed_tiles.end(), tracking.changed_tiles.begin(),
                                tracking.changed_tiles.end() );
    state.refresh_vehicle_snapshots.insert( state.refresh_vehicle_snapshots.end(),
                                            tracking.refresh_vehicle_snapshots.begin(),
                                            tracking.refresh_vehicle_snapshots.end() );
    if( authoritative && tracking.refresh_vehicles_at_tiles ) {
        refresh_vehicles_at_changed_tiles( here, state );
    }
    if( authoritative && who.mind().activity.id() == ACT_FILL_LIQUID ) {
        append_owned_liquid_transfer_changes( who.mind().activity, state.changed_tiles,
                                              state.refresh_vehicle_snapshots );
        refresh_vehicles_at_changed_tiles( here, state );
    }
}

bool dispatch_inventory_activity_operation( Character &who, map &here, const JsonObject &request,
        const std::string &operation, int64_t sequence, inventory_activity_host_state &state,
        const character_action_guard &lifetime, bool &zone_editor_requested,
        bool &zone_action_menu, std::optional<vertical_move_prompt> &vertical_prompt )
{
    state.last_request = sequence;
    state.peek.reset();
    state.spellbook_ready = false;
    if( operation == "start" && !state.dialogue_session ) {
        execute_inventory_activity_start( who, here, request, state, zone_editor_requested,
                                          zone_action_menu, vertical_prompt, lifetime, sequence );
        return static_cast<bool>( lifetime );
    }
    if( state.dialogue_session &&
        request.get_string( "activity" ) == dialogue_session_activity_id( *state.dialogue_session ) ) {
        const auto conversation = state.dialogue_session;
        if( operation == "cancel" ) {
            dialogue_session_cancel( *conversation );
            if( lifetime && state.dialogue_session == conversation ) {
                state.dialogue_session.reset();
            }
        } else if( operation == "choose" && who.get_moves() > 0 ) {
            state.refresh_observers = true;
            if( !dialogue_session_choose( *conversation, who, here, request, state ) && lifetime &&
                state.dialogue_session == conversation ) {
                state.dialogue_session.reset();
            }
        }
        return true;
    }
    if( owns_inventory_activity( who ) && request.get_string( "activity" ) ==
        std::to_string( who.mind().activity.identity_generation() ) ) {
        // Cancellation covers every actor; reload accessibility is checked only later.
        // NOLINTNEXTLINE(bugprone-branch-clone)
        if( operation == "cancel" ) {
            who.cancel_activity();
            state.needs_placement = false;
        } else {
            ccb::sim::WorldMutationLog action_log;
            activity_host_op_context op_ctx{
                lifetime,
                state.needs_placement,
                state.refresh_observers,
                state.changed_tiles,
                state.refresh_vehicle_snapshots,
                &action_log
            };
            if( who.mind().activity.actor ) {
                who.mind().activity.actor->handle_host_operation( who, here, operation, request, op_ctx );
            } else if( who.mind().activity.execution() == activity_execution::authoritative &&
                       operation == "step" && who.get_moves() > 0 ) {
                who.mind().activity.do_turn( who );
            }
            for( const ccb::protocol::world_coord &coord : action_log.dirty_tiles() ) {
                state.changed_tiles.emplace_back( coord.x, coord.y, coord.z );
            }
            if( ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world() ) {
                publish_mutation_log( *world, action_log );
            }
        }
    }
    return true;
}

std::string serialize_inventory_activity_result( Character &who, map &here,
        const std::string &operation, int64_t sequence, bool authorized,
        inventory_activity_host_state &state, pickup_host_state &inventory,
        bool zone_editor_requested, bool zone_action_menu,
        const std::optional<vertical_move_prompt> &vertical_prompt )
{
    const std::string combat = make_combat_result( who, inventory );
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    out.member( "type", "inventory_activity_result" );
    out.member( "request", sequence );
    if( zone_editor_requested ) {
        ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        if( world != nullptr && world->zones() != nullptr ) {
            out.member( "zone_actions", zone_action_menu );
            out.member( "zone_editor" );
            zone_edit_session( who, *world->zones() ).write_view( out );
        }
    }
    if( vertical_prompt ) {
        out.member( "vertical_prompt", *vertical_prompt );
    }
    if( state.peek && state.peek->request == sequence ) {
        out.member( "peek", *state.peek );
    }
    out.member( "spellbook_ready", state.spellbook_ready );
    out.member( "spellbook_recast", state.spellbook_recast );
    const bool active = owns_inventory_activity( who );
    if( !active && state.automatic_mining_target ) {
        const tripoint_abs_ms destination = *state.automatic_mining_target;
        if( authorized && sequence == state.last_request && operation == "step" &&
            here.inbounds( destination ) && who.pos_abs().z() == destination.z() &&
            rl_dist( who.pos_abs(), destination ) == 1 && here.passable( here.get_bub( destination ) ) &&
            ( here.ter( here.get_bub( destination ) ).id() != state.automatic_mining_terrain ||
              here.furn( here.get_bub( destination ) ).id() != state.automatic_mining_furniture ) ) {
            out.member( "automatic_mining_destination", destination );
        }
        state.automatic_mining_target.reset();
    }
    const std::optional<int> explicit_progress =
        who.mind().activity && who.mind().activity.actor ?
        who.mind().activity.actor->explicit_progress_counter( here ) : std::nullopt;
    out.member( "activity", state.dialogue_session ? dialogue_session_activity_id(
                    *state.dialogue_session ) :
                active ? std::to_string( who.mind().activity.identity_generation() ) : "" );
    out.member( "moves_total", explicit_progress ? 10000000 : active ? who.mind().activity.moves_total : 0 );
    out.member( "moves_left", explicit_progress ?
                10000000 - std::clamp( *explicit_progress, 0, 10000000 ) :
                active ? who.mind().activity.moves_left : 0 );
    if( state.dialogue_session ) {
        out.member( "dialogue_prompt", dialogue_session_prompt( *state.dialogue_session ) );
    }
    if( who.mind().activity && who.mind().activity.actor ) {
        who.mind().activity.actor->write_host_status( who, who.mind().activity, active, state.needs_placement, out );
    }
    if( active && state.tracks_item_use ) {
        out.member( "item_use_progress", who.mind().activity.get_verb().translated() );
    }
    out.member( "radio_car" );
    write_radio_car_binding( who, here, out );
    out.member( "remote_vehicle" );
    write_remote_vehicle_binding( who, here, out );
    out.member( "controlling_vehicle", who.body_state().controlling_vehicle );
    out.member( "in_vehicle", who.body_state().in_vehicle );
    out.member( "needs_placement", state.needs_placement );
    const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    const auto *ops = world != nullptr ? world->session_domain_ops() : nullptr;
    if( state.tracks_needs ) {
        out.member( "needs" );
        if( ops != nullptr ) {
            ops->store_needs_state( who, out );
        } else {
            out.start_object();
            out.end_object();
        }
    }
    if( state.tracks_body ) {
        out.member( "body" );
        who.store_turn_state( out );
        out.member( "practice" );
        const bool suppress_practice = who.mind().activity && who.mind().activity.actor &&
                                       who.mind().activity.actor->suppresses_practice_sync();
        const bool learned = state.tracks_dialogue || state.tracks_item_use || state.tracks_walking ||
                             ( state.tracks_crafting && !suppress_practice );
        if( ops != nullptr ) {
            ops->store_practice_state( who, out, learned );
        } else {
            out.start_object();
            out.end_object();
        }
        out.member( "missions" );
        write_mission_view( out, who );
    }
    if( state.tracks_dialogue || state.tracks_item_use || state.tracks_walking ) {
        out.member( "lua_character_state", who.identity().lua_character_state );
    }
    if( state.tracks_dialogue ) {
        out.member( "radio_contacts" );
        write_radio_contacts( out, who );
    }
    if( state.tracks_dialogue || state.tracks_item_use ) {
        out.member( "casting_state" );
        who.progression().magic->store_casting_state( out );
    }
    out.member( "combat" );
    *out.get_stream() << combat;
    out.set_need_separator();
    out.end_object();
    return stream.str();
}

} // namespace

std::string execute_inventory_activity_request( Character &who, map &here,
        const JsonObject &request,
        inventory_activity_host_state &state, pickup_host_state &inventory, bool authorized )
{
    const int64_t sequence = request.get_int64( "request" );
    const std::string operation = request.get_string( "operation" );
    state.refresh_observers = false;
    state.changed_tiles.clear();
    state.refresh_vehicle_snapshots.clear();
    bool zone_editor_requested = false;
    std::optional<vertical_move_prompt> vertical_prompt;
    bool zone_action_menu = false;
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return {};
    }

    collect_activity_replication_hints( who, here, state );

    if( authorized && sequence > state.last_request && sequence < std::numeric_limits<int64_t>::max() &&
        ( operation == "cancel" || pickup_inventory_revision_matches( request, inventory ) ) ) {
        if( !dispatch_inventory_activity_operation( who, here, request, operation, sequence, state,
                lifetime, zone_editor_requested, zone_action_menu, vertical_prompt ) ) {
            return {};
        }
    }
    if( !lifetime ) {
        return {};
    }
    if( !who.mind().activity || !who.mind().activity.actor ||
        !who.mind().activity.actor->uses_host_placement() ) {
        state.needs_placement = false;
    }
    if( who.mind().activity && who.mind().activity.execution() == activity_execution::authoritative ) {
        state.tracks_item_use = state.tracks_body = state.tracks_needs = true;
    }

    return serialize_inventory_activity_result( who, here, operation, sequence, authorized, state,
            inventory, zone_editor_requested, zone_action_menu, vertical_prompt );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
