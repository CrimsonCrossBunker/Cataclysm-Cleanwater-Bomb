#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/character/player_control.h"
#include "domains/character/wound.h"
#include "domains/combat/damage.h"
#include "domains/game/sim_world.h"
#include "domains/map/current_map.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "session/multiplayer/mp_world_session.h"

static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hot_speed( "hot_speed" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_onfire( "onfire" );
static const ter_str_id ter_t_floor( "t_floor" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );

static void on_load_test( npc &who, const time_duration &from, const time_duration &to )
{
    calendar::turn = calendar::turn_zero + from;
    who.on_unload();
    calendar::turn = calendar::turn_zero + to;
    who.on_load( &get_map() );
}

TEST_CASE( "live_temperature_does_not_reuse_a_sample_from_before_a_weather_update",
           "[weather][npc][thermal_burn][regression]" )
{
    // Isolate the ambient component of the tile sample used at NPC activation.
    const restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
    g->sim_world().new_game = true;
    weather_manager weather;
    weather.bind_world( &g->runtime() );
    weather.weather_override = weather.weather_id;
    weather.temperature = 150_C;
    const tripoint_bub_ms tile( 8, 8, 0 );
    REQUIRE( weather.get_temperature( tile ) == 150_C );
    weather.set_nextweather( calendar::turn );
    REQUIRE( weather.temperature != 150_C );
    CHECK( weather.get_temperature( tile ) == weather.temperature );
}

TEST_CASE( "npc_temperature_cache_distinguishes_maps_at_the_same_absolute_tile",
           "[npc][needs][thermal_burn][regression]" )
{
    clear_map_without_vision();
    map &primary = get_map();
    const tripoint_bub_ms tile( 8, 8, 0 );

    // Separate storage for the same absolute tile forces a cache-key collision.
    struct heated_test_map : map {
        std::array<submap, 4> tiles;
        explicit heated_test_map( const tripoint_abs_sm &origin ) : map( 2, false ) {
            bind_world( &g->runtime() );
            set_abs_sub( origin );
            for( int y = 0; y < 2; ++y ) {
                for( int x = 0; x < 2; ++x ) {
                    submap &sm = tiles[y * 2 + x];
                    sm.set_all_ter( ter_str_id( "t_dirt" ).id(), true );
                    setsubmap( get_nonant( tripoint_rel_sm( x, y, 0 ) ), &sm );
                }
            }
        }
    } secondary( primary.get_abs_sub() );
    REQUIRE( primary.get_abs( tile ) == secondary.get_abs( tile ) );
    ccb::domains::maps::set_temperature_mod( secondary, tile, 150_C_delta );

    weather_manager &weather = get_weather();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
    const restore_on_out_of_scope restore_swapping( g->sim_world().swapping_dimensions );
    const restore_on_out_of_scope restore_forced( weather.forced_temperature );
    const restore_on_out_of_scope restore_ambient( weather.temperature );
    Character &player = get_player_character();
    const tripoint_abs_ms player_pos = player.pos_abs();
    const units::temperature_delta original_mod =
        ccb::domains::maps::get_temperature_mod( primary, tile );
    const on_out_of_scope cleanup( [&]() {
        player.setpos( player_pos, false );
        ccb::domains::maps::set_temperature_mod( primary, tile, original_mod );
        weather.clear_local_temp_cache();
    } );
    player.setpos( primary, tripoint_bub_ms( 0, 0, -2 ), false );
    g->sim_world().new_game = false;
    g->sim_world().swapping_dimensions = false;
    weather.forced_temperature.reset();
    weather.temperature = 19_C;
    ccb::domains::maps::set_temperature_mod( primary, tile, 0_C_delta );
    calendar::turn = calendar::turn_zero + 1_turns;
    weather.clear_local_temp_cache();

    standard_npc guy( &g->runtime(), "Resident heat NPC", tile );
    clear_character( guy, true );
    guy.setpos( primary, tile, false );
    guy.npc_update_body();
    const units::temperature cool_target = guy.get_part_temp_conv( body_part_hand_l );
    REQUIRE( cool_target < BODYTEMP_SCORCHING );
    const units::temperature cool_sample = weather.get_temperature( tile );

    calendar::turn += 1_turns;
    weather.clear_local_temp_cache();
    {
        const swap_map use_secondary( secondary );
        CHECK( weather.get_temperature( tile ) > cool_sample + 100_C_delta );
    }
    // Both maps are simulated in the same turn, without a cache clear between them.
    guy.npc_update_body();
    CHECK( guy.get_part_temp_conv( body_part_hand_l ) == cool_target );
    CHECK( weather.get_temperature( tile ) == cool_sample );
    const swap_map use_secondary( secondary );
    CHECK( weather.get_temperature( tile ) > cool_sample + 100_C_delta );
    calendar::turn += 1_turns;
    guy.setpos( secondary, tile, false );
    guy.npc_update_body();
    CHECK( guy.get_part_temp_conv( body_part_hand_l ) > cool_target );
}

TEST_CASE( "npc_live_temperature_drops_when_activation_heat_is_removed",
           "[npc][needs][thermal_burn][regression]" )
{
    clear_avatar();
    clear_map_without_vision();
    const bool use_resident = GENERATE( false, true );
    CAPTURE( use_resident );

    weather_manager &weather = get_weather();
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_new_game( g->sim_world().new_game );
    const restore_on_out_of_scope restore_swapping( g->sim_world().swapping_dimensions );
    const restore_on_out_of_scope restore_forced( weather.forced_temperature );
    const restore_on_out_of_scope restore_ambient( weather.temperature );
    const restore_on_out_of_scope restore_weather( weather.weather_id );
    const restore_on_out_of_scope restore_wind( weather.windspeed );
    calendar::turn = calendar::turn_zero + 1_turns;
    g->sim_world().new_game = false;
    g->sim_world().swapping_dimensions = false;
    weather.forced_temperature.reset();
    weather.temperature = 19_C;
    weather.weather_id = weather_type_id( "clear" );
    weather.windspeed = 0;

    map &primary = get_map();
    cata_mp::world_session &session = g->multiplayer_session();
    REQUIRE_FALSE( session.has_regions() );
    // The test world need not have a local controller until it simulates a turn.
    player_control &local_control = g->local_player_controller();
    const bool needs_control = !local_control.get();
    const on_out_of_scope cleanup_control( [&local_control, needs_control]() {
        if( needs_control ) {
            local_control.reset();
        }
    } );
    if( needs_control ) {
        local_control = g->player_controls().claim( player_id( std::string( 32, '6' ) ),
                        get_avatar() );
    }

    const player_id region_player( std::string( 32, '7' ) );
    map *terrain = &primary;
    const on_out_of_scope cleanup_region( [&session, &primary, &region_player, &weather]() {
        session.retire_region( primary, region_player );
        weather.clear_local_temp_cache();
    } );
    if( use_resident ) {
        const tripoint_abs_sm origin = primary.get_abs_sub() +
                                       point_rel_sm( primary.getmapsize() + 2, 0 );
        const tripoint_abs_sm center = origin + point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
        terrain = session.load_region( g->runtime(), primary, region_player, center ).terrain.get();
        REQUIRE( terrain->get_abs_sub().x() >= primary.get_abs_sub().x() + primary.getmapsize() );
    }

    const tripoint_bub_ms tile( HALF_MAPSIZE_X, HALF_MAPSIZE_Y - 2 * SEEY, 0 );
    const tripoint_abs_ms position = terrain->get_abs( tile );
    REQUIRE( primary.inbounds( position ) == !use_resident );
    REQUIRE( terrain->has_loaded_submap( tile ) );

    const field_type_id hot_air = fd_hot_air4.id();
    const units::temperature_delta previous_mod =
        ccb::domains::maps::get_temperature_mod( *terrain, tile );
    const on_out_of_scope cleanup_tile( [terrain, tile, hot_air, previous_mod]() {
        terrain->delete_field( tile, hot_air );
        ccb::domains::maps::set_temperature_mod( *terrain, tile, previous_mod );
    } );
    const auto guy = make_shared_fast<standard_npc>( &g->runtime(), "Activation heat NPC", tile );
    clear_character( *guy, true );
    guy->spawn_at_precise( position );
    guy->set_part_temp_cur( body_part_hand_l, BODYTEMP_SCORCHING );
    const character_id id = guy->getID();
    overmap_buffer.insert_npc( guy );
    const on_out_of_scope cleanup_npc( [id]() {
        g->remove_npc( id );
        overmap_buffer.remove_npc( id );
    } );

    {
        const swap_map context( *terrain );
        terrain->ter_set( tile, ter_t_floor );
        terrain->furn_set( tile, furn_str_id::NULL_ID() );
        ccb::domains::maps::set_temperature_mod( *terrain, tile, 0_C_delta );
        terrain->clear_fields( tile );
        REQUIRE( terrain->add_field( tile, hot_air, 3, 0_turns, false ) );
        weather.clear_local_temp_cache();
        g->load_npcs( terrain );
        REQUIRE( g->shared_from<npc>( *guy ).get() == guy.get() );
        REQUIRE( guy->pos_abs() == position );
        REQUIRE( session.loaded_map_at( primary, guy->pos_abs_sm() ) == terrain );
        REQUIRE( guy->get_part_temp_conv( body_part_hand_l ) > BODYTEMP_SCORCHING );
        REQUIRE( guy->get_part_temp_cur( body_part_hand_l ) == BODYTEMP_SCORCHING );
        // Mark it for removal; the field phase erases it without relying on decay RNG.
        terrain->remove_field( tile, hot_air );
        REQUIRE( terrain->field_at( tile ).find_field( hot_air, /*alive_only=*/false ) );
    }

    guy->add_effect( effect_npc_suspend, 1_minutes );
    guy->set_moves( 0 );
    g->simulate_turn_suffix();

    CHECK( calendar::turn == calendar::turn_zero + 1_turns );
    CHECK( guy->pos_abs() == position );
    CHECK_FALSE( terrain->field_at( tile ).find_field( hot_air, /*alive_only=*/false ) );
    CHECK( guy->get_part_temp_conv( body_part_hand_l ) < BODYTEMP_SCORCHING );
    CHECK( guy->get_part_temp_cur( body_part_hand_l ) < BODYTEMP_SCORCHING );
    CHECK_FALSE( guy->get_part( body_part_hand_l )->has_heat_exposure() );
}

TEST_CASE( "npc_thermal_penalties_stop_after_their_part_is_replaced",
           "[npc][needs][thermal_burn][regression]" )
{
    clear_map_without_vision();
    const bool fast_update = GENERATE( false, true );
    const bool recreate = GENERATE( false, true );
    const bool remove_cold = GENERATE( false, true );
    CAPTURE( fast_update, recreate, remove_cold );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = 19_C;
    calendar::turn = calendar::turn_zero + 1_turns;

    struct changing_npc : standard_npc {
        using standard_npc::standard_npc;
        efftype_id trigger;
        bool armed = false;
        bool changed = false;
        bool recreate = false;

        void on_effect_int_change( const efftype_id &id, int intensity,
                                   const bodypart_id &bp ) override {
            standard_npc::on_effect_int_change( id, intensity, bp );
            if( armed && bp == body_part_hand_l && id == trigger ) {
                armed = false;
                changed = true;
                body.erase( bp.id() );
                if( recreate ) {
                    body.emplace( bp.id(), bodypart( bp.id() ) );
                }
            }
        }
    } guy( &g->runtime(), "Anatomy callback NPC", tripoint_bub_ms( 50, 50, 0 ) );
    clear_character( guy, true );
    if( fast_update ) {
        guy.npc_update_body();
        calendar::turn += 1_turns;
    }
    if( remove_cold ) {
        guy.add_effect( effect_cold, 1_turns, body_part_hand_l, true, 1 );
        REQUIRE( guy.has_effect( effect_cold, body_part_hand_l ) );
    }
    const std::uint64_t identity = guy.get_part( body_part_hand_l )->identity_generation();
    guy.trigger = remove_cold ? effect_cold : effect_hot;
    guy.recreate = recreate;
    guy.armed = true;
    // A hand gets a speed penalty at tier two, below the refresh band.
    guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_VERY_HOT + 0.5_C_delta );
    guy.npc_update_body();

    REQUIRE( guy.changed );
    REQUIRE( guy.has_part( body_part_hand_l ) == recreate );
    if( recreate ) {
        CHECK( guy.get_part( body_part_hand_l )->identity_generation() != identity );
        CHECK( guy.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM );
    }
    if( remove_cold ) {
        CHECK_FALSE( guy.has_effect( effect_hot, body_part_hand_l ) );
    }
    CHECK_FALSE( guy.has_effect( effect_hot_speed, body_part_hand_l ) );
}

TEST_CASE( "npc_temperature_update_stops_when_a_penalty_callback_unloads_its_owner",
           "[npc][needs][thermal_burn][regression]" )
{
    clear_map_without_vision();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temperature( get_weather().forced_temperature );
    get_weather().forced_temperature = 19_C;
    calendar::turn = calendar::turn_zero + 1_turns;
    const bool fast_update = GENERATE( false, true );
    const bool remove_cold = GENERATE( false, true );
    CAPTURE( fast_update, remove_cold );
    npc &guy = spawn_npc( point_bub_ms( 50, 50 ), "test_talker" );
    clear_character( guy, true );
    if( fast_update ) {
        REQUIRE( guy.npc_update_body() );
        calendar::turn += 1_turns;
    }
    if( remove_cold ) {
        guy.add_effect( effect_cold, 1_turns, body_part_hand_l, true, 1 );
    }
    struct retire_on_penalty : event_subscriber {
        using event_subscriber::notify;
        retire_on_penalty( npc &who, bool loss ) : who( who ), loss( loss ) {}
        npc &who;
        bool loss;
        bool fired = false;

        void notify( const cata::event &e ) override {
            if( !fired && e.type() == ( loss ? event_type::character_loses_effect :
                                        event_type::character_gains_effect ) &&
                e.get<character_id>( "character" ) == who.getID() &&
                e.get<bodypart_id>( "bodypart" ) == body_part_hand_l.id() &&
                e.get<efftype_id>( "effect" ) == ( loss ? effect_cold : effect_hot ) ) {
                fired = true;
                who.on_unload();
            }
        }
    } listener( guy, remove_cold );
    get_event_bus().subscribe( &listener );
    guy.set_part_temp_cur( body_part_hand_l, BODYTEMP_VERY_HOT + 0.5_C_delta );
    const bool completed = fast_update ? guy.npc_update_body() :
                           ccb::domains::character::update_bodytemp( guy, true );
    CHECK_FALSE( completed );
    REQUIRE( listener.fired );
    CHECK_FALSE( guy.has_effect( effect_hot_speed, body_part_hand_l ) );
    if( remove_cold ) {
        CHECK_FALSE( guy.has_effect( effect_hot, body_part_hand_l ) );
    }
}

TEST_CASE( "npc_on_load_replays_fire_damage_without_live_thermal_contact",
           "[npc][needs][thermal_burn]" )
{
    clear_map_without_vision();
    const override_option always_wound( "WOUND_CHANCE", "1" );
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    constexpr unsigned int seed = 462172;
    rng_set_engine_seed( seed );
    CAPTURE( seed );
    calendar::turn = calendar::turn_zero;

    standard_npc replaying( &g->runtime(), "Off-map NPC", tripoint_bub_ms( 50, 50, 0 ) );
    standard_npc active( &g->runtime(), "Active NPC", tripoint_bub_ms( 51, 50, 0 ) );
    replaying.set_all_parts_temp_cur( BODYTEMP_NORM );
    active.set_all_parts_temp_cur( BODYTEMP_NORM );
    replaying.add_effect( effect_onfire, 50_turns, body_part_hand_l, false, 3, false, true );
    active.add_effect( effect_onfire, 1_turns, body_part_hand_l, false, 1, false, true );
    const on_out_of_scope unload( [&replaying]() {
        replaying.on_unload();
    } );
    const int hp = replaying.get_part_hp_cur( body_part_arm_l );

    class replay_damage_observer : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            replay_damage_observer( npc &replaying, npc &active )
                : replaying( replaying ), active( active ) {}

            void notify( const cata::event &event ) override {
                if( event.type() != event_type::character_takes_damage ||
                    event.get<character_id>( "character" ) != replaying.getID() ) {
                    return;
                }
                const int damage = event.get<int>( "damage" );
                if( damage <= 0 ) {
                    return;
                }
                // Later ticks must not see impulses from earlier ticks, before the load refresh.
                CHECK( replaying.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM );
                if( total_damage == 0 ) {
                    active.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 8 ) );
                }
                total_damage += damage;
                max_damage = std::max( max_damage, damage );
            }

            int total_damage = 0;
            int max_damage = 0;

        private:
            npc &replaying;
            npc &active;
    };

    {
        replay_damage_observer observer( replaying, active );
        get_event_bus().subscribe( &observer );
        on_load_test( replaying, 0_turns, 10_turns );
        REQUIRE( observer.max_damage >= 4 ); // Enough damage to blister on a live turn.
        CHECK( replaying.get_part_hp_cur( body_part_arm_l ) == hp - observer.total_damage );
    }
    CHECK_FALSE( replaying.get_part( body_part_arm_l )->has_wounds() );
    CHECK( active.get_part_temp_cur( body_part_hand_l ) == BODYTEMP_NORM + 2_C_delta );
    CHECK( active.get_part( body_part_arm_l )->has_wound( wound_thermal_blister ) );

    calendar::turn += 1_turns;
    const units::temperature before = replaying.get_part_temp_cur( body_part_hand_l );
    REQUIRE( replaying.has_effect( effect_onfire, body_part_hand_l ) );
    replaying.deal_damage( nullptr, body_part_hand_l, damage_instance( damage_heat, 8 ) );
    CHECK( replaying.get_part_temp_cur( body_part_hand_l ) == before + 2_C_delta );
    CHECK( replaying.get_part( body_part_arm_l )->has_wound( wound_thermal_blister ) );
}
