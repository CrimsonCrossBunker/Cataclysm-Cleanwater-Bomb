#include <algorithm>
#include <cstdint>

#include "cata_catch.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/submap.h"
#include "domains/map/submap_actualize_flags.h"
#include "domains/map/trap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

void setup_clean_test_world()
{
    sounds::reset_sounds( g->runtime() );
    sounds::reset_markers( g->runtime() );
    g->clear_zombies();
    clear_vehicles();
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 12_hours );
    get_weather().forced_temperature = 20_C;
    get_weather().windspeed = 0;
    g->sim_world().safe_mode = SAFE_MODE_OFF;
    g->sim_world().new_game = false;
    if( !g->sim_world().gamemode ) {
        g->sim_world().gamemode = std::make_unique<special_game>();
    }
}

} // namespace

TEST_CASE( "town_phase_t2_submap_actualize_feature_mask_and_vehicle_check",
           "[town][t2][actualize]" )
{
    using ccb::domains::maps::SMF_ACTUALIZE_TILE_SCAN_MASK;
    using ccb::domains::maps::SMF_FURN_PLANT;
    using ccb::domains::maps::SMF_FURN_SMOKING_RACK;
    using ccb::domains::maps::SMF_RADIATION;
    using ccb::domains::maps::SMF_TER_PHASE_CHANGE;
    using ccb::domains::maps::SMF_TILE_TRAP;

    const restore_on_out_of_scope restore_turn( calendar::turn );
    const restore_on_out_of_scope restore_temp( get_weather().forced_temperature );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    map &here = get_map();

    // Ordinary non-uniform town floor + wall + chair submap has zero actualize scan bits.
    const tripoint_bub_ms town_origin( 24, 24, 0 );
    for( int dx = 0; dx < SEEX; ++dx ) {
        for( int dy = 0; dy < SEEY; ++dy ) {
            const tripoint_bub_ms p = town_origin + point( dx, dy );
            here.ter_set( p, ( dx == 0 || dy == 0 ) ? ter_id( "t_wall" ) : ter_id( "t_floor" ) );
            here.furn_set( p, ( dx == 5 && dy == 5 ) ? furn_id( "f_chair" ) : furn_id( "f_null" ) );
        }
    }
    submap *const town_sm = here.get_submap_at( town_origin );
    REQUIRE( town_sm != nullptr );
    REQUIRE( !town_sm->is_uniform() );
    CHECK( ( town_sm->get_actualize_feature_mask() & SMF_ACTUALIZE_TILE_SCAN_MASK ) == 0 );
    CHECK( ( town_sm->get_actualize_feature_mask() & SMF_TER_PHASE_CHANGE ) == 0 );

    // Adding trap sets trap bit; clearing it drops the bit back to zero after lazy recompute.
    const tripoint_bub_ms feat_pos( 36, 36, 0 );
    here.ter_set( feat_pos, ter_id( "t_grass" ) );
    here.trap_set( feat_pos, trap_id( "tr_funnel" ) );
    submap *const feat_sm = here.get_submap_at( feat_pos );
    REQUIRE( feat_sm != nullptr );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_TILE_TRAP ) != 0 );
    here.trap_set( feat_pos, tr_null );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_TILE_TRAP ) == 0 );

    // Adding plant furniture, active smoking rack, and radiation toggles the exact bits.
    here.furn_set( feat_pos, furn_id( "f_plant_unharvested_overgrown" ) );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_FURN_PLANT ) != 0 );
    here.furn_set( feat_pos, furn_id( "f_smoking_rack_active" ) );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_FURN_PLANT ) == 0 );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_FURN_SMOKING_RACK ) != 0 );
    ccb::domains::maps::set_radiation( here, feat_pos, 15 );
    CHECK( ( feat_sm->get_actualize_feature_mask() & SMF_RADIATION ) != 0 );

    // Shallow water sets SMF_TER_PHASE_CHANGE so loaded phase-change sweep runs when needed.
    const tripoint_bub_ms water_pos( 48, 48, 0 );
    here.ter_set( water_pos, ter_id( "t_water_sh" ) );
    submap *const water_sm = here.get_submap_at( water_pos );
    REQUIRE( water_sm != nullptr );
    CHECK( ( water_sm->get_actualize_feature_mask() & SMF_TER_PHASE_CHANGE ) != 0 );

    // Fresh vehicle sets actualize_overflow_checked == false, flips true after first actualize.
    const tripoint_bub_ms car_pos( 65, 65, 0 );
    vehicle *const car = here.add_vehicle( vproto_id( "car" ), car_pos, 0_degrees, 0,
                                           veh_spawn_status::UNDAMAGED );
    REQUIRE( car != nullptr );
    CHECK( !car->actualize_overflow_checked );
    const tripoint_rel_sm car_sm_grid( car_pos.x() / SEEX, car_pos.y() / SEEY, 0 );
    here.actualize( car_sm_grid );
    CHECK( car->actualize_overflow_checked );
    // Subsequent actualize passes preserve geometry & overflow-checked flag cleanly.
    const auto points_before = car->get_points();
    here.actualize( car_sm_grid );
    CHECK( car->actualize_overflow_checked );
    CHECK( car->get_points() == points_before );
}

TEST_CASE( "town_phase_t3_vehicle_item_processor_index_and_skip", "[town][t3][actualize]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_autosave( "AUTOSAVE", "false" );
    const on_out_of_scope cleanup( []() {
        setup_clean_test_world();
    } );

    setup_clean_test_world();
    map &here = get_map();
    const tripoint_bub_ms cart_pos( 65, 65, 0 );
    vehicle *const cart = here.add_vehicle( vproto_id( "shopping_cart" ), cart_pos, 0_degrees, 0,
                                            veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    CHECK( cart->fuel_containers.empty() );
    CHECK_FALSE( cart->has_fluid_tanks );
    CHECK( cart->item_processor_parts.empty() );
    CHECK( cart->active_items.empty() );

    submap *const sm = here.get_submap_at( cart_pos );
    REQUIRE( sm != nullptr );
    cart->cargo_light_cache_dirty = false;
    ccb::domains::maps::process_items_in_vehicle( here, *cart, *sm, false );
    // Empty idle vehicle takes fast-skip without dirtying light cache.
    CHECK_FALSE( cart->cargo_light_cache_dirty );

    // Adding an active item must bypass the fast-skip and mark cargo_light_cache_dirty.
    REQUIRE_FALSE( cart->uncovered_cargo_parts.empty() );
    vehicle_part &cargo_vp = cart->part( cart->uncovered_cargo_parts.front() );
    item lamp( itype_id( "flashlight_on" ) );
    item battery( itype_id( "medium_battery_cell" ) );
    battery.ammo_set( battery.ammo_default(), 50 );
    REQUIRE( lamp.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( cart->add_item( here, cargo_vp, lamp ).has_value() );
    cart->cargo_light_cache_dirty = false;
    ccb::domains::maps::process_items_in_vehicle( here, *cart, *sm, true );
    CHECK( cart->cargo_light_cache_dirty );
}
