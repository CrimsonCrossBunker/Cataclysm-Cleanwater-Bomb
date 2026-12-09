#include "domains/vehicles/radio_car_control.h"
#include "cata_catch.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <limits>
#include <memory>
#include <sstream>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/game/action.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/systems/cached_options.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/martial_style_selection.h"
#include "domains/character/martialarts.h"
#include "domains/map/field_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_attire.h"
#include "domains/systems/memory_fast.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/construction.h"
#include "domains/character/bodypart.h"
#include "domains/character/effect.h"
#include "domains/combat/explosion.h"
#include "domains/systems/magic.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/character/player_session_state.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/game_constants.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_edit.h"
#include "domains/map/zone_work.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fireplace.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/stook.h"
#include "domains/crafting/autoclave.h"
#include "domains/crafting/mill.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/items/furniture_reload.h"
#include "domains/crafting/keg.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/items/item_move.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/debug.h"
#include "domains/items/handle_liquid.h"
#include "item.h"
#include "domains/iexamine/iexamine.h"
#include "options_helpers.h"
#include "domains/items/item_activation.h"
#include "activities/tool_activity_target.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/items/item_components.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_consumption.h"
#include "domains/character/player_control.h"
#include "domains/items/flag.h"
#include "domains/npc/faction.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_selector.h"
#include "session/multiplayer/mp_npc_trade.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/messages.h"
#include "domains/systems/message_routing.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_mutation_log.h"
#include "mp_test_helpers.h"
#include "domains/game/viewer.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_queue.h"
#include "session/multiplayer/mp_unload.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/dialogue/talker.h"
#include "player_helpers.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "sim/world/world_runtime.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/units.h"
#include "legacy_frontends/uistate.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_power_connection.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_heating.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/gun_mode.h"
#include "activities/hacksaw_activity.h"
#include "domains/map/deployed_furniture.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/systems/safecracking.h"
#include "domains/map/map_viewpoint.h"
#include "domains/game/view_action.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "domains/systems/translation.h"
#include "domains/items/itype.h"
#include "domains/movement/grab.h"
#include "domains/items/hauling.h"
#include "domains/movement/walking.h"
#include "domains/movement/vertical_movement.h"
#include "activities/repair_activity.h"
#include "activities/activity_helpers.h"
#include "activities/fill_liquid_activity.h"
#include "activities/repair_item_activity.h"
#include "domains/crafting/disassembly.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/map/level_cache.h"
#include "domains/vehicles/veh_utils.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/submap.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"


namespace
{
struct reload_fixture {
    cata_mp::inventory_activity_host_state reload;
    cata_mp::pickup_host_state inventory;
    int64_t sequence = 0;
    restore_on_out_of_scope<cata_default_random_engine> rng{ rng_get_engine() };

    reload_fixture() {
        clear_avatar();
        clear_map();
        g->multiplayer_session().reset();
    }
    ~reload_fixture() {
        g->multiplayer_session().reset();
        cata_mp::get_mp_queue().clear();
        clear_npcs();
        clear_avatar();
        clear_map();
    }
    npc &remote() {
        tripoint_bub_ms spawn( 60, 60, 0 );
        for( const tripoint_bub_ms &candidate : get_map().points_in_radius( spawn, 5 ) ) {
            if( !get_map().veh_at( candidate ) ) {
                spawn = candidate;
                break;
            }
        }
        npc &who = spawn_npc( spawn.xy(), "test_talker" );
        clear_character( who, true );
        who.set_value( "mp_proxy", std::string( "1" ) );
        who.setpos( get_map(), tripoint_bub_ms( 60, 60, 0 ) );
        who.set_moves( 100 );
        return who;
    }
    std::string request( Character &who, const std::string &operation,
                         const std::function<void( JsonOut & )> &extra = {},
                         std::optional<std::string> activity = std::nullopt ) {
        std::ostringstream stream;
        JsonOut out( stream );
        out.start_object();
        out.member( "request", ++sequence );
        out.member( "operation", operation );
        out.member( "activity", activity.value_or( std::to_string( who.mind().activity.identity_generation() ) ) );
        out.member( "inventory_revision", inventory.revision );
        if( extra ) {
            extra( out );
        }
        out.end_object();
        return stream.str();
    }
    std::string run( Character &who, const std::string &wire, bool authorized = true ) {
        JsonValue value = json_loader::from_string( wire );
        JsonObject input = value.get_object();
        input.allow_omitted_members();
        return cata_mp::execute_inventory_activity_request( who, get_map(), input, reload, inventory,
                authorized );
    }
    std::string start( Character &who, const item_location &target, const item_location &ammo,
                       int quantity ) {
        std::vector<item::reload_option> options;
        who.list_ammo( target, options, true, true );
        const auto selected = std::find_if( options.begin(),
        options.end(), [&]( const item::reload_option & opt ) {
            return opt.ammo == ammo;
        } );
        REQUIRE( selected != options.end() );
        return run( who, request( who, "start", [&]( JsonOut & out ) {
            out.member( "selected", cata_mp::capture_item_source( who, target ) );
            out.member( "target", cata_mp::capture_item_source( who, selected->target ) );
            out.member( "ammo", cata_mp::capture_item_source( who, ammo ) );
            out.member( "quantity", quantity );
            out.member( "pocket", selected->pocket_index );
        } ) );
    }
};

class reload_events : public event_subscriber
{
    public:
        using event_subscriber::notify;

        int starts = 0;
        int finishes = 0;
        std::optional<cata_default_random_engine> rng_at_finish;
        reload_events() {
            get_event_bus().subscribe( this );
        }
        void notify( const cata::event &event ) override {
            if( event.type() == event_type::character_starts_activity ) {
                ++starts;
            }
            if( event.type() == event_type::character_finished_activity ) {
                ++finishes;
                rng_at_finish = rng_get_engine();
            }
        }
};

void save_activity( Character &who )
{
    REQUIRE( who.mind().activity );
    const auto type = who.mind().activity.id();
    const auto execution = who.mind().activity.execution();
    const bool owned = cata_mp::owns_inventory_activity( who );
    const int moves_left = who.mind().activity.moves_left;
    const int moves_total = who.mind().activity.moves_total;
    std::ostringstream encoded;
    JsonOut out( encoded );
    who.mind().activity.serialize( out );
    JsonValue value = json_loader::from_string( encoded.str() );
    value.bind_world( &g->runtime() );
    player_activity restored;
    restored.deserialize( value.get_object() );
    who.mind().activity = std::move( restored );
    REQUIRE( who.mind().activity.id() == type );
    REQUIRE( who.mind().activity.execution() == execution );
    REQUIRE( cata_mp::owns_inventory_activity( who ) == owned );
    REQUIRE( who.mind().activity.moves_left == moves_left );
    REQUIRE( who.mind().activity.moves_total == moves_total );
}

void save_reload_activity( Character &who )
{
    save_activity( who );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
}

item_location loose_ammo( Character &who, int quantity )
{
    return get_map().add_item_or_charges_ret_loc( who.pos_bub(),
            item( itype_id( "556" ), calendar::turn, quantity ) );
}
} // namespace

TEST_CASE( "owned_sleep_validates_the_site_and_alarm_and_restores_the_attempt",
           "[multiplayer][sleep_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    const auto control = g->player_controls().claim( cata_mp::player_id( std::string( 32, 'a' ) ),
        who );
    REQUIRE( control.get() == &who );
    avatar &host = get_avatar();
    map &here = get_map();
    const efftype_id alarm( "alarm_clock" );
    const efftype_id sleep( "sleep" );
    sleep_selection choice;
    choice.origin = who.pos_abs();
    choice.alarm_hours = 3;
    const auto start = [&]() {
        fixture.run( who, fixture.request( who, "start", [&]( JsonOut & out ) {
            out.member( "kind", "sleep" );
            out.member( "sleep", choice );
        } ) );
    };
    start();
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( who.has_effect( alarm ) );
    who.set_wielded_item( item( itype_id( "wristwatch" ) ) );
    REQUIRE( who.has_alarm_clock() );
    const auto origin = choice.origin;
    choice.origin += tripoint::east;
    start();
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == 100 );
    choice.origin = origin;
    const auto tile = who.pos_bub( here );
    const ter_id terrain = here.ter( tile );
    here.ter_set( tile, ter_id( "t_water_dp" ) );
    start();
    CHECK_FALSE( who.mind().activity );
    CHECK_FALSE( who.has_effect( alarm ) );
    here.ter_set( tile, terrain );

    start();
    REQUIRE( who.mind().activity.id() == activity_id( "ACT_TRY_SLEEP" ) );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    CHECK( who.get_moves() == 0 );
    CHECK( who.get_effect( alarm ).get_duration() == 3_hours );
    CHECK_FALSE( host.has_effect( alarm ) );
    save_reload_activity( who );

    SECTION( "the restored attempt falls asleep on the host" ) {
        who.set_sleepiness( 3000 );
        who.metabolism().last_sleep_check = calendar::turn - 1_hours;
        who.set_moves( 100 );
        fixture.run( who, fixture.request( who, "step" ) );
        CHECK( who.has_effect( sleep ) );
        CHECK_FALSE( who.mind().activity );
        CHECK_FALSE( host.has_effect( sleep ) );
    }
    SECTION( "cancelling keeps the alarm on the operator" ) {
        fixture.run( who, fixture.request( who, "cancel" ) );
        CHECK_FALSE( who.mind().activity );
        CHECK( who.current_movement_mode() == move_mode_id( "walk" ) );
        REQUIRE( who.has_effect( alarm ) );
        who.get_effect( alarm ).set_duration( 2_turns );
        sounds::reset_sounds();
        const on_out_of_scope clear_sounds( []() {
            sounds::reset_sounds();
        } );
        who.process_effects();
        const auto sounds_at = sounds::get_monster_sounds().first;
        REQUIRE( sounds_at.size() == 1 );
        CHECK( sounds_at.front() == tile );
    }
    SECTION( "a reconnect reconstructs only the authoritative activity view" ) {
        std::ostringstream message;
        JsonOut out( message );
        out.start_object();
        out.member( "rest_activity" );
        out.start_object();
        out.member( "kind", "ACT_TRY_SLEEP" );
        out.member( "activity", std::to_string( who.mind().activity.identity_generation() ) );
        out.member( "moves_total", who.mind().activity.moves_total );
        out.member( "moves_left", who.mind().activity.moves_left );
        out.end_object();
        out.end_object();
        const auto state = json_loader::from_string( message.str() );
        cata_mp::set_client_mode( true );
        const auto rng_before = rng_get_engine();
        cata_mp::client_sync_rest_activity( state.get_object() );
        REQUIRE( host.mind().activity.id() == activity_id( "ACT_TRY_SLEEP" ) );
        CHECK( host.mind().activity.execution() == activity_execution::presentation );
        CHECK( host.mind().activity.moves_left == who.mind().activity.moves_left );
        CHECK_FALSE( host.has_effect( alarm ) );
        CHECK( rng_get_engine() == rng_before );
        host.set_moves( 100 );
        cata_mp::client_update_inventory_activity_view();
        CHECK( g->multiplayer_session().client_inventory_activity.pending_request > 0 );
        CHECK( host.get_moves() == 0 );
    }
}

TEST_CASE( "owned_reload_preserves_native_progress_partial_ammo_and_cancel",
           "[multiplayer][reload_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_id( "stanag30" ) ) );
    const item_location target = who.get_wielded_item();
    const item_location ammo = loose_ammo( who, 30 );
    reload_events events;
    const std::string start_result = fixture.start( who, target, ammo, 30 );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    REQUIRE( who.mind().activity.moves_left > 100 );
    CHECK( target->ammo_remaining() == 0 );
    CHECK( ammo->charges == 30 );
    CHECK( events.starts == 1 );
    const int total = who.mind().activity.moves_left;
    // Legacy proxy ticking must neither inject AP nor reload a round.
    cata_mp::mp_tick_proxy_activity( who );
    CHECK( who.mind().activity.moves_left == total );
    CHECK( who.get_moves() == 100 );
    const std::string step = fixture.request( who, "step" );
    fixture.run( who, step );
    CHECK( who.get_moves() == 0 );
    CHECK( who.mind().activity.moves_left < total );
    CHECK( target->ammo_remaining() == 1 );
    CHECK( ammo->charges == 29 );
    const int remaining = who.mind().activity.moves_left;
    save_reload_activity( who );
    CHECK( who.mind().activity.moves_left == remaining );
    who.set_moves( 100 );
    fixture.run( who, step );
    CHECK( who.mind().activity.moves_left == remaining );
    CHECK( target->ammo_remaining() == 1 );
    CHECK( who.get_moves() == 100 );
    who.set_moves( -80 );
    const std::string cancel = fixture.request( who, "cancel" );
    fixture.run( who, cancel );
    CHECK_FALSE( who.mind().activity );
    CHECK( who.get_moves() == -80 );
    CHECK( target->ammo_remaining() + ammo->charges == 30 );
    CHECK( events.finishes == 1 );
    fixture.run( who, cancel );
    CHECK( events.finishes == 1 );
}

TEST_CASE( "owned_reload_obtains_external_target_and_finishes_once", "[multiplayer][reload_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    item_location target = get_map().add_item_or_charges_ret_loc( who.pos_bub(),
        item( itype_id( "stanag30" ) ) );
    const item_location ammo = loose_ammo( who, 3 );
    reload_events events;
    fixture.start( who, target, ammo, 3 );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    auto *actor = dynamic_cast<reload_activity_actor *>( who.mind().activity.actor.get() );
    REQUIRE( actor );
    target = actor->target();
    CHECK( target.held_by( who ) );
    who.set_moves( 100000 );
    const std::string response = fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( target->ammo_remaining() == 3 );
    CHECK_FALSE( ammo );
    CHECK( events.starts == 1 );
    CHECK( events.finishes == 1 );
    REQUIRE_FALSE( response.empty() );
}

TEST_CASE( "owned_reload_rejects_ungranted_step_and_stale_activity", "[multiplayer][reload_owned]" )
{
    reload_fixture fixture;
    npc &who = fixture.remote();
    who.set_wielded_item( item( itype_id( "stanag30" ) ) );
    const item_location target = who.get_wielded_item();
    const item_location ammo = loose_ammo( who, 10 );
    fixture.start( who, target, ammo, 10 );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    const int before = who.mind().activity.moves_left;
    fixture.run( who, fixture.request( who, "step" ), false );
    CHECK( who.mind().activity.moves_left == before );
    CHECK( ammo->charges == 10 );
    const std::string old_activity = std::to_string( who.mind().activity.identity_generation() );
    who.cancel_activity();
    fixture.start( who, target, ammo, 10 );
    REQUIRE( cata_mp::owns_inventory_activity( who ) );
    fixture.run( who, fixture.request( who, "cancel", {}, old_activity ) );
    CHECK( cata_mp::owns_inventory_activity( who ) );
    // Moving away from the map source cannot keep remotely loading it.
    who.setpos( get_map(), who.pos_bub() + tripoint_rel_ms( 5, 0, 0 ) );
    fixture.run( who, fixture.request( who, "step" ) );
    CHECK_FALSE( who.mind().activity );
    CHECK( ammo->charges == 10 );
}

