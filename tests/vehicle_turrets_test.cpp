#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/creatures/monster.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const ammo_effect_str_id ammo_effect_RECYCLED( "RECYCLED" );

static const gun_mode_id gun_mode_BURST( "BURST" );

static const itype_id itype_9mm( "9mm" );
static const itype_id itype_UPS_ON( "UPS_ON" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_glockmag( "glockmag" );

static const vpart_id vpart_aisle( "aisle" );
static const vpart_id vpart_frame( "frame" );
static const vpart_id vpart_tank( "tank" );
static const vpart_id vpart_turret_glock_19( "turret_glock_19" );
static const vpart_id vpart_turret_test_multimag_gun_consume( "turret_test_multimag_gun_consume" );
static const vpart_id vpart_turret_test_multimag_turret_flamethrower(
    "turret_test_multimag_turret_flamethrower" );
static const vpart_id vpart_turret_test_multimag_turret_gun( "turret_test_multimag_turret_gun" );
static const vpart_id vpart_turret_test_multimag_turret_gun_ups(
    "turret_test_multimag_turret_gun_ups" );

static const vproto_id vehicle_prototype_test_turret_rig( "test_turret_rig" );

static std::vector<const vpart_info *> all_turret_types()
{
    std::vector<const vpart_info *> res;

    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( vpi.has_flag( "TURRET" ) ) {
            res.push_back( &vpi );
        }
    }

    return res;
}

static void clear_faults_from_vp( vehicle_part &vp )
{
    // Just some small trickery to manipulate the const reference provided by get_base().
    item base_copy( vp.get_base() );
    base_copy.faults.clear();
    vp.set_base( std::move( base_copy ) );
}

TEST_CASE( "vehicle_mount_supports_naval_rifle_strength", "[vehicle][gun][turret]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    build_test_map( ter_id( "t_pavement" ) );
    set_time_to_day();
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );
    avatar &you = get_avatar();
    const tripoint_bub_ms pos( 65, 65, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, pos, 0_degrees, 0,
                                     veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh );
    const int index = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "turret_ree_33" ) );
    REQUIRE( index >= 0 );
    vehicle_part &part = veh->part( index );
    you.setpos( here, veh->bub_part_pos( here, part ) );
    turret_data turret = ccb::domains::vehicles::interaction::turret_query( *(veh),  part );
    REQUIRE( turret );
    // Installation may remove the handheld tripod: the mount must suffice.
    for( item *mod : ccb::domains::items::gunmods( *(turret.base()) ) ) {
        turret.base()->remove_item( *mod );
    }
    REQUIRE( ccb::domains::items::gunmods( *(turret.base()) ).empty() );
    std::vector<std::string> messages;
    CHECK( ccb::domains::items::get_min_str( *(turret.base()), &g->runtime() ) == 0 );
    CHECK( gunmode_checks_common( you, here, messages, ccb::domains::items::gun_current_mode( *(turret.base()) ) ) );

    REQUIRE( part.ammo_set( itype_id( "33naval_ball" ) ) > 0 );
    veh->set_owner( you );
    part.enabled = true;
    part.reset_target( veh->abs_part_pos( part ) );
    monster &target = spawn_test_monster( "mon_zombie_hulk", pos + tripoint( 3, 0, 0 ), false );
    const int original_hp = target.get_hp();
    // Keep the observer outside the IFF safety zone during automatic fire.
    you.setpos( here, tripoint_bub_ms( 10, 10, 0 ) );
    int shots = 0;
    for( int attempt = 0; attempt < 3 && target.get_hp() == original_hp; ++attempt ) {
        shots += ccb::domains::vehicles::interaction::automatic_fire_turret( *(veh),  part );
    }
    CHECK( shots > 0 );
    CHECK( target.get_hp() < original_hp );

    const item removed = ccb::domains::vehicles::topology::part_to_item( *(veh),  here, part );
    CHECK( ccb::domains::items::get_min_str( removed, &g->runtime() ) == 90 );
    CHECK_FALSE( ccb::domains::character::meets_stat_requirements( you,  removed ) );
    here.destroy_vehicle( veh );
}

TEST_CASE( "direct_turret_fire_honors_reaim_after_firing", "[vehicle][gun][turret]" )
{
    const bool reaim = GENERATE( false, true );
    const override_option aim_after_firing( "AIM_AFTER_FIRING", reaim ? "true" : "false" );
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    avatar &you = get_avatar();
    const tripoint_bub_ms pos( 65, 65, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, pos, 0_degrees, 0,
                                     veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh );
    const int index = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_turret_glock_19 );
    REQUIRE( index >= 0 );
    vehicle_part &part = veh->part( index );
    REQUIRE( part.ammo_set( itype_9mm, 3 ) == 3 );
    turret_data gun = ccb::domains::vehicles::interaction::turret_query( *(veh),  part );
    REQUIRE( gun );
    gun.base()->faults.clear();
    gun.base()->set_flag( flag_id( "NEVER_JAMS" ) );
    you.setpos( here, veh->bub_part_pos( here, part ) );
    you.set_moves( 100 );

    vehicle_control_selection command;
    command.vehicle_id = veh->uid().get_value();
    command.position = you.pos_abs();
    command.action = "turret_direct";
    command.turret.emplace();
    command.turret->operation = "fire_direct";
    command.turret->operator_position = you.pos_abs();
    command.turret->turrets.push_back( capture_vehicle_turret( *veh, part ) );
    command.turret->target = you.pos_abs() + tripoint( 5, 0, 0 );
    REQUIRE( execute_vehicle_control( you, here, command ) );
    CHECK( gun.ammo_remaining() == 2 );
    CHECK( static_cast<bool>( you.mind().activity ) == reaim );
    if( reaim ) {
        CHECK( you.mind().activity.id() == activity_id( "ACT_AIM" ) );
        // A pending continuation cannot open a different turret after the operator moves.
        you.setpos( here, pos + tripoint( 0, 3, 0 ) );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK_FALSE( you.mind().activity );
        CHECK( gun.ammo_remaining() == 2 );
    }
    here.destroy_vehicle( veh );
}

TEST_CASE( "automatic_turret_can_fire_past_an_operator_on_its_mount",
           "[vehicle][gun][turret]" )
{
    const bool on_mount = GENERATE( false, true );
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    build_test_map( ter_id( "t_pavement" ) );
    set_time_to_day();
    avatar &you = get_avatar();
    const tripoint_bub_ms pos( 65, 65, 0 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, pos, 0_degrees, 0,
                                     veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh );
    const int index = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_turret_glock_19 );
    REQUIRE( index >= 0 );
    vehicle_part &part = veh->part( index );
    REQUIRE( part.ammo_set( itype_9mm, 3 ) == 3 );
    turret_data gun = ccb::domains::vehicles::interaction::turret_query( *(veh),  part );
    REQUIRE( gun );
    gun.base()->faults.clear();
    gun.base()->set_flag( flag_id( "NEVER_JAMS" ) );
    veh->set_owner( you );
    part.enabled = true;
    part.reset_target( veh->abs_part_pos( part ) );
    const tripoint_bub_ms turret_pos = veh->bub_part_pos( here, part );
    you.setpos( here, on_mount ? turret_pos : turret_pos + tripoint( 3, 0, 0 ) );
    const optional_vpart_position mount = here.veh_at( turret_pos );
    REQUIRE( mount );
    REQUIRE_FALSE( mount->is_inside() );
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );
    const monster &zombie = spawn_test_monster( "mon_zombie", turret_pos + tripoint( 6, 0, 0 ), false );
    REQUIRE( zombie.attitude_to( you ) == Creature::Attitude::HOSTILE );

    CHECK( ccb::domains::vehicles::interaction::automatic_fire_turret( *(veh),  part ) == ( on_mount ? 1 : 0 ) );
    CHECK( gun.ammo_remaining() == ( on_mount ? 2 : 3 ) );
    here.destroy_vehicle( veh );
}

TEST_CASE( "mounted_flamethrowers_keep_detachable_fuel_tanks", "[vehicle][gun][turret]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    const std::string gun = GENERATE( std::string( "flamethrower" ),
                                      std::string( "rm451_flamethrower" ) );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig,
                                     tripoint_bub_ms( 65, 65, 0 ), 0_degrees, 0,
                                     veh_spawn_status::PRISTINE, false, true );
    REQUIRE( veh );
    const int index = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_id( "turret_" + gun ) );
    REQUIRE( index >= 0 );
    turret_data turret = ccb::domains::vehicles::interaction::turret_query( *(veh),  veh->part( index ) );
    REQUIRE( turret );
    CHECK_FALSE( turret.uses_vehicle_tanks_or_batteries() );
    CHECK( turret.can_reload() );
    CHECK_FALSE( turret.can_unload() );
    item fuel_tank( itype_id( "pressurized_tank" ) );
    fuel_tank.ammo_set( turret.base()->ammo_default(), 1000 );
    REQUIRE( fuel_tank.ammo_remaining() == 1000 );
    REQUIRE( turret.base()->put_in( fuel_tank, pocket_type::MAGAZINE_WELL ).success() );
    CHECK( turret.can_unload() );
    CHECK( turret.query() == turret_data::status::ready );
    avatar &you = get_avatar();
    you.setpos( here, veh->bub_part_pos( here, veh->part( index ) ) );
    CHECK( turret.fire( you, &here, you.pos_bub() + point( 5, 0 ) ) > 0 );
    CHECK( turret.base()->ammo_remaining() < 1000 );
    REQUIRE( ccb::domains::items::magazine_current( *(turret.base()) ) );
    turret.base()->remove_item( *ccb::domains::items::magazine_current( *(turret.base()) ) );
    CHECK_FALSE( turret.can_unload() );
    CHECK( turret.can_reload() );
    here.destroy_vehicle( veh );
    explosion_handler::process_explosions();
}

// Install, reload and fire every possible vehicle turret.
TEST_CASE( "vehicle_turret", "[vehicle][gun][magazine]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    Character &player_character = get_player_character();
    const tripoint_bub_ms veh_pos( 65, 65, 0 );

    for( const vpart_info *turret_vpi : all_turret_types() ) {
        // Multimag guns are turret-installable but covered by
        // vehicle_turret_multimag; the legacy ammo_set path here cannot
        // populate per-pocket firing_requirements wells.
        if( !turret_vpi->base_item->firing_requirements.empty() ) {
            continue;
        }
        SECTION( turret_vpi->name() ) {
            vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos, 270_degrees, 0,
                                             veh_spawn_status::PRISTINE,
                                             false, true );
            REQUIRE( veh );

            const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, turret_vpi->id );
            REQUIRE( turr_idx >= 0 );
            vehicle_part &vp = veh->part( turr_idx );
            CHECK( vp.is_turret() );

            const itype *base_itype = vp.get_base().type;
            REQUIRE( base_itype );
            REQUIRE( base_itype->gun );
            if( base_itype->gun->energy_drain > 0_kJ || turret_vpi->has_flag( "USE_BATTERIES" ) ) {
                const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh)  );
                CHECK( bat_capacity > 0 );
                ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );
                REQUIRE( ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false ) == bat_capacity );
            }

            const itype_id ammo_itype = vp.get_base().ammo_default();
            if( ammo_itype.is_null() ) {
                // probably a pure energy weapon
                CHECK( base_itype->gun->energy_drain > 0_kJ );
            } else if( turret_vpi->has_flag( "USE_TANKS" ) ) {
                CAPTURE( ammo_itype.str() );
                CAPTURE( veh->type.str() );
                bool filled_tank = false;
                for( const vpart_reference &vpr : veh->get_all_parts() ) {
                    vehicle_part &vp = vpr.part();
                    if( vp.is_tank() && ccb::domains::items::can_contain( vp.get_base(),  item( ammo_itype ) ).success() ) {
                        CHECK( vp.ammo_set( ammo_itype ) > 0 );
                        filled_tank = true;
                        break;
                    }
                }
                REQUIRE( filled_tank );
            } else {
                CHECK( vp.ammo_set( ammo_itype ) > 0 );
            }
            const bool default_ammo_is_RECYCLED = ccb::domains::items::ammo_effects( vp.get_base() ).count(
                    ammo_effect_RECYCLED ) > 0;
            if( default_ammo_is_RECYCLED ) {
                CAPTURE( default_ammo_is_RECYCLED );
                INFO( "RECYCLED ammo can sometimes misfire and very rarely fail this test" );
            }

            turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
            REQUIRE( qry );
            REQUIRE( qry.query() == turret_data::status::ready );
            REQUIRE( qry.range() > 0 );

            player_character.setpos( here, veh->bub_part_pos( here, vp ) );
            int shots_fired = 0;
            // 3 attempts to fire, to account for possible misfires
            for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
                shots_fired += qry.fire( player_character, &here, player_character.pos_bub() + point( qry.range(),
                    0 ) );
                clear_faults_from_vp( vp );
            }
            CHECK( shots_fired > 0 );

            here.destroy_vehicle( veh );

            // clear pending explosions so not to interfere with subsequent tests
            explosion_handler::process_explosions();
            // heal the avatar from explosion damages
            clear_avatar();
        }
    }
}

TEST_CASE( "vehicle_turret_multimag", "[vehicle][turret][multimag]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    Character &player_character = get_player_character();
    const tripoint_bub_ms veh_pos( 65, 65, 0 );

    SECTION( "multimag gun without NO_TURRET has an auto-generated turret vpart" ) {
        // NO_TURRET on the gun suppresses turret vpart generation.
        REQUIRE( vpart_turret_test_multimag_turret_gun.is_valid() );
        REQUIRE_FALSE( vpart_turret_test_multimag_gun_consume.is_valid() );
    }

    SECTION( "flamethrower-shape gun gets USE_TANKS flag from gun_uses_liquid_ammo" ) {
        // Direct MAGAZINE liquid pocket on the gun must trigger USE_TANKS in
        // the auto-generated turret vpart so install heuristics treat it as
        // a fluid-fed turret.
        REQUIRE( vpart_turret_test_multimag_turret_flamethrower.is_valid() );
        REQUIRE( vpart_turret_test_multimag_turret_flamethrower.obj().has_flag( "USE_TANKS" ) );
    }

    SECTION( "install + query + fire happy path" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );

        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_gun );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );
        CHECK( vp.is_turret() );

        REQUIRE( ccb::domains::vehicles::interaction::turret_query( *(veh),  vp ).query() == turret_data::status::no_ammo );

        // Charge battery (vehicle source for power well) but leave 9mm well empty.
        const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
        CHECK( bat_capacity > 0 );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );
        REQUIRE( ccb::domains::vehicles::interaction::turret_query( *(veh),  vp ).query() == turret_data::status::no_ammo );

        item mag( itype_glockmag );
        mag.put_in( item( itype_9mm, calendar::turn, 15 ), pocket_type::MAGAZINE );
        item base_copy( vp.get_base() );
        REQUIRE( base_copy.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        vp.set_base( std::move( base_copy ) );

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );
        REQUIRE( qry.range() > 0 );

        const int batt_before = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );

        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        int shots_fired = 0;
        for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
            shots_fired += qry.fire( player_character, &here,
                                     player_character.pos_bub() + point( qry.range(), 0 ) );
            clear_faults_from_vp( vp );
        }
        CHECK( shots_fired > 0 );

        // Vehicle battery drained per power-pocket per_use (5 kJ DEFAULT).
        const int batt_after = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );
        CHECK( batt_before - batt_after == 5 * shots_fired );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }

    SECTION( "post_fire clears bound power well, leaves player ammo well intact" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );
        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_gun );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );

        const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );

        item mag( itype_glockmag );
        const int mag_initial = 15;
        mag.put_in( item( itype_9mm, calendar::turn, mag_initial ), pocket_type::MAGAZINE );
        item base_copy( vp.get_base() );
        REQUIRE( base_copy.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        vp.set_base( std::move( base_copy ) );

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );
        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        int shots_fired = 0;
        for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
            shots_fired += qry.fire( player_character, &here,
                                     player_character.pos_bub() + point( qry.range(), 0 ) );
            clear_faults_from_vp( vp );
        }
        REQUIRE( shots_fired > 0 );

        // Player-loaded mag survives post_fire with rounds drawn down by per_use.
        const int ammo_after = ccb::domains::items::ammo_remaining_in_pocket( vp.get_base(),  "ammo" );
        CHECK( ammo_after == mag_initial - shots_fired );

        // Vehicle-bound power well cleared back to empty so next prep starts fresh.
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( vp.get_base(),  "power" ) == 0 );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }

    SECTION( "USE_UPS multimag turret leaves player UPS untouched" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );
        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_gun_ups );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );

        const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );

        item mag( itype_glockmag );
        mag.put_in( item( itype_9mm, calendar::turn, 15 ), pocket_type::MAGAZINE );
        item base_copy( vp.get_base() );
        REQUIRE( base_copy.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        vp.set_base( std::move( base_copy ) );

        // Give the player a charged UPS so available_ups returns nonzero.
        player_character.inventory_state().worn.wear_item( player_character, item( itype_backpack ),
                                         false, false );
        item ups( itype_UPS_ON );
        item ups_mag( ccb::domains::items::magazine_default( ups ) );
        ups_mag.ammo_set( ups_mag.ammo_default(), 100 );
        REQUIRE( ups.put_in( ups_mag, pocket_type::MAGAZINE_WELL ).success() );
        player_character.i_add( ups );
        REQUIRE( units::to_kilojoule( ccb::domains::character::available_ups( player_character ) ) == 100 );

        const int batt_before = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );
        const int ups_before = units::to_kilojoule( ccb::domains::character::available_ups( player_character ) );

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );
        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        int shots_fired = 0;
        for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
            shots_fired += qry.fire( player_character, &here,
                                     player_character.pos_bub() + point( qry.range(), 0 ) );
            clear_faults_from_vp( vp );
        }
        REQUIRE( shots_fired > 0 );

        // Vehicle pays the full per_use; player UPS is left alone.
        const int batt_after = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );
        const int ups_after = units::to_kilojoule( ccb::domains::character::available_ups( player_character ) );
        CHECK( batt_before - batt_after == 5 * shots_fired );
        CHECK( ups_after == ups_before );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }

    SECTION( "tank picker skips insufficient tank in favour of sufficient sibling" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );
        // test_turret_rig already has a tank at (1,0); install a second frame
        // + tank at (1,1) so the picker has to choose between two siblings.
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms( 1, 1 ), vpart_frame ) != -1 );
        const int tank2_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms( 1, 1 ), vpart_tank );
        REQUIRE( tank2_idx >= 0 );
        veh->refresh();

        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_flamethrower );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );

        const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );

        // Find both tanks; one gets the meager fill, the other the sufficient.
        int tank_meager = -1;
        int tank_full = -1;
        for( const vpart_reference &tvp :
             veh->get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
            const int idx = static_cast<int>( tvp.part_index() );
            if( tank_meager == -1 ) {
                tank_meager = idx;
            } else if( tank_full == -1 ) {
                tank_full = idx;
            }
        }
        REQUIRE( tank_meager >= 0 );
        REQUIRE( tank_full >= 0 );
        REQUIRE( tank_meager != tank_full );
        veh->part( tank_meager ).ammo_set( itype_gasoline, 1 );
        veh->part( tank_full ).ammo_set( itype_gasoline, 50 );

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );

        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        int shots_fired = 0;
        for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
            shots_fired += qry.fire( player_character, &here,
                                     player_character.pos_bub() + point( qry.range(), 0 ) );
            clear_faults_from_vp( vp );
        }
        REQUIRE( shots_fired > 0 );

        // Picker must skip the meager tank; only the sufficient one drains.
        CHECK( veh->part( tank_meager ).ammo_remaining() == 1 );
        CHECK( veh->part( tank_full ).ammo_remaining() == 50 - 5 * shots_fired );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }

    SECTION( "BURST mode drains per_use_battery * mode.qty per shot" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );
        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_gun );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );
        const auto& [bat_current, bat_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, bat_capacity, /* apply_loss = */ false );

        item mag( itype_glockmag );
        mag.put_in( item( itype_9mm, calendar::turn, 15 ), pocket_type::MAGAZINE );
        item base_copy( vp.get_base() );
        REQUIRE( base_copy.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        vp.set_base( std::move( base_copy ) );

        {
            item gun_with_mode( vp.get_base() );
            while( ccb::domains::items::gun_get_mode_id( gun_with_mode ) != gun_mode_BURST ) {
                ccb::domains::items::gun_cycle_mode( gun_with_mode );
            }
            vp.set_base( std::move( gun_with_mode ) );
        }
        REQUIRE( ccb::domains::items::gun_get_mode_id( vp.get_base() ) == gun_mode_BURST );

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );
        const int batt_before = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );

        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        int shots_fired = 0;
        for( int attempt = 0; shots_fired == 0 && attempt < 3; attempt++ ) {
            shots_fired += qry.fire( player_character, &here,
                                     player_character.pos_bub() + point( qry.range(), 0 ) );
            clear_faults_from_vp( vp );
        }
        REQUIRE( shots_fired > 0 );

        const int batt_after = ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, /* apply_loss = */ false );
        CHECK( batt_before - batt_after == 15 * shots_fired );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }

    SECTION( "BURST stops mid-sequence when vehicle battery cannot cover next burst" ) {
        vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                         270_degrees, 0, veh_spawn_status::PRISTINE, false, true );
        REQUIRE( veh );
        const int turr_idx = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
                                                vpart_turret_test_multimag_turret_gun );
        REQUIRE( turr_idx >= 0 );
        vehicle_part &vp = veh->part( turr_idx );

        // Charge vehicle to exactly one BURST worth (15 kJ); next burst must fail.
        ccb::domains::vehicles::power_grid::discharge_battery( *(veh),  here, 100000 );
        ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, 15, /* apply_loss = */ false );
        REQUIRE( static_cast<int>( ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, false ) ) == 15 );

        item mag( itype_glockmag );
        mag.put_in( item( itype_9mm, calendar::turn, 15 ), pocket_type::MAGAZINE );
        item base_copy( vp.get_base() );
        // This test should stop firing because the battery is empty, not because the gun jams.
        base_copy.set_flag( flag_NEVER_JAMS );
        REQUIRE( base_copy.put_in( mag, pocket_type::MAGAZINE_WELL ).success() );
        vp.set_base( std::move( base_copy ) );

        {
            item gun_with_mode( vp.get_base() );
            while( ccb::domains::items::gun_get_mode_id( gun_with_mode ) != gun_mode_BURST ) {
                ccb::domains::items::gun_cycle_mode( gun_with_mode );
            }
            vp.set_base( std::move( gun_with_mode ) );
        }

        turret_data qry = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        REQUIRE( qry.query() == turret_data::status::ready );

        player_character.setpos( here, veh->bub_part_pos( here, vp ) );
        const int first = qry.fire( player_character, &here,
                                    player_character.pos_bub() + point( qry.range(), 0 ) );
        clear_faults_from_vp( vp );
        CHECK( first > 0 );
        CHECK( ccb::domains::vehicles::power_grid::battery_left( *(veh),  here, false ) == 0 );

        // Vehicle empty; subsequent burst must report no_ammo before firing.
        turret_data qry2 = ccb::domains::vehicles::interaction::turret_query( *(veh),  vp );
        CHECK( qry2.query() == turret_data::status::no_ammo );

        here.destroy_vehicle( veh );
        explosion_handler::process_explosions();
        clear_avatar();
    }
}

TEST_CASE( "automatic_vehicle_turret_targets_across_z_levels",
           "[vehicle][turret][zlevel]" )
{
    clear_map_without_vision();
    clear_avatar();
    map &here = get_map();
    build_test_map( ter_id( "t_pavement" ) );
    set_time_to_day();

    for( const tripoint_bub_ms &p : here.points_on_zlevel( 1 ) ) {
        here.ter_set( p, ter_id( "t_open_air" ) );
    }
    here.invalidate_map_cache( 1 );
    ccb::domains::maps::build_map_cache( here,  1, true );

    Character &player_character = get_player_character();
    player_character.setpos( here, tripoint_bub_ms( 10, 10, 0 ) );

    const tripoint_bub_ms veh_pos( 65, 65, 1 );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig, veh_pos,
                                     0_degrees, 0, veh_spawn_status::PRISTINE,
                                     false, true );
    REQUIRE( veh != nullptr );

    // Model a turret near the middle of a wide airship deck.  A 3D line from
    // the turret to the ground drops below the deck before reaching its edge,
    // which is the case that the old same-Z boundary workaround missed.
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_aisle ) >= 0 );
    for( int x = 1; x <= 8; ++x ) {
        const point_rel_ms mount( -x, 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, mount, vpart_frame ) >= 0 );
        REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, mount, vpart_aisle ) >= 0 );
    }
    veh->refresh();

    const int turret_index = ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero,
        vpart_turret_test_multimag_turret_gun );
    REQUIRE( turret_index >= 0 );
    vehicle_part &turret = veh->part( turret_index );

    const auto &[battery_current, battery_capacity] = ccb::domains::vehicles::power_grid::battery_power_level( *(veh) );
    REQUIRE( battery_capacity > 0 );
    ccb::domains::vehicles::power_grid::charge_battery( *(veh),  here, battery_capacity, /* apply_loss = */ false );

    item magazine( itype_glockmag );
    magazine.put_in( item( itype_9mm, calendar::turn, 15 ), pocket_type::MAGAZINE );
    item gun( turret.get_base() );
    REQUIRE( gun.put_in( magazine, pocket_type::MAGAZINE_WELL ).success() );
    turret.set_base( std::move( gun ) );
    turret.enabled = true;
    turret.reset_target( veh->abs_part_pos( turret ) );

    const tripoint_bub_ms target_pos( veh_pos.x() - 12, veh_pos.y(), 0 );
    monster &target = spawn_test_monster( "mon_zombie", target_pos, false );
    REQUIRE( target.attitude_to( player_character ) == Creature::Attitude::HOSTILE );

    CHECK( ccb::domains::vehicles::interaction::automatic_fire_turret( *(veh),  turret ) > 0 );

    here.destroy_vehicle( veh );
    explosion_handler::process_explosions();
    clear_avatar();
}
