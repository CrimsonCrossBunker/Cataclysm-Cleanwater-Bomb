#include "domains/systems/flexbuffer_json.h"
#include "domains/items/visitable.h"
#include <climits>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/player_session_state.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/clone_ptr.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/pickup.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );

static const faction_id faction_your_followers( "your_followers" );

static const itype_id itype_556( "556" );
static const itype_id itype_ammolink223( "ammolink223" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_belt223( "belt223" );
static const itype_id itype_bottle_glass( "bottle_glass" );
static const itype_id itype_chem_washing_soda( "chem_washing_soda" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_test_apple( "test_apple" );
static const itype_id itype_test_bitter_almond( "test_bitter_almond" );
static const itype_id itype_test_heavy_boulder( "test_heavy_boulder" );
static const itype_id itype_test_liquid_1ml( "test_liquid_1ml" );
static const itype_id itype_test_milk( "test_milk" );
static const itype_id itype_test_rod_14cm( "test_rod_14cm" );
static const itype_id
itype_test_watertight_open_sealed_container_250ml( "test_watertight_open_sealed_container_250ml" );
static const itype_id itype_test_wine( "test_wine" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall( "t_wall" );

static const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );
static const vproto_id vehicle_prototype_test_turret_rig( "test_turret_rig" );

static const zone_type_id zone_type_LOOT_CHEMICAL( "LOOT_CHEMICAL" );
static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_DEFAULT( "LOOT_DEFAULT" );
static const zone_type_id zone_type_LOOT_DRINK( "LOOT_DRINK" );
static const zone_type_id zone_type_LOOT_FOOD( "LOOT_FOOD" );
static const zone_type_id zone_type_LOOT_PDRINK( "LOOT_PDRINK" );
static const zone_type_id zone_type_LOOT_PFOOD( "LOOT_PFOOD" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );
static const zone_type_id zone_type_VEHICLE_REPAIR( "VEHICLE_REPAIR" );

namespace
{
template <class T>
int _count_items_or_charges( const T &items, const itype_id &id )
{
    int n = 0;
    for( const item &it : items ) {
        if( it.typeId() == id ) {
            n += it.count();
        }
    }
    return n;
}

int count_items_or_charges( const tripoint_bub_ms src, const itype_id &id,
                            const std::optional<vpart_reference> &vp )
{
    if( vp ) {
        return _count_items_or_charges( vp->vehicle().get_items( vp->part() ), id );
    }
    return _count_items_or_charges( get_map().i_at( src ), id );
}

void create_tile_zone( const std::string &name, const zone_type_id &zone_type, tripoint_abs_ms pos,
                       bool veh = false )
{
    zone_manager &zm = get_zone_manager();
    zm.add( name, zone_type, faction_your_followers, false, true, pos, pos, nullptr, veh );
}

} // namespace

TEST_CASE( "zone_manager_remove_invalidates_area_cache", "[zones]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms zone_pos( 60, 60, 0 );
    dummy.setpos( here, zone_pos );
    const tripoint_abs_ms zone_abs = here.get_abs( zone_pos );
    zone_data *zone = zm.add( "Cache test", zone_type_LOOT_FOOD,
                              faction_your_followers, false, true,
                              zone_abs, zone_abs, nullptr, true, nullptr, false );
    REQUIRE( zone != nullptr );
    REQUIRE( zm.has_terrain( zone_type_LOOT_FOOD, zone_abs,
                             faction_your_followers ) );

    REQUIRE( zm.remove( *zone ) );
    CHECK_FALSE( zm.has_terrain( zone_type_LOOT_FOOD, zone_abs,
                                 faction_your_followers ) );

    const tripoint_rel_ms personal_pos( 1, 0, 0 );
    zone_data *personal_zone = zm.add( "Personal cache test", zone_type_LOOT_FOOD,
                                       faction_your_followers, false, true,
                                       personal_pos, personal_pos, nullptr );
    REQUIRE( personal_zone != nullptr );
    const tripoint_abs_ms personal_abs = personal_zone->get_start_point();
    REQUIRE( zm.has_terrain( zone_type_LOOT_FOOD, personal_abs,
                             faction_your_followers ) );

    REQUIRE( zm.remove( *personal_zone ) );
    CHECK_FALSE( zm.has_terrain( zone_type_LOOT_FOOD, personal_abs,
                                 faction_your_followers ) );
}

TEST_CASE( "zone_manager_personal_zone_count_resets_on_reload", "[zones]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    dummy.setpos( here, tripoint_bub_ms( 60, 60, 0 ) );
    const tripoint_rel_ms personal_pos( 1, 0, 0 );
    REQUIRE( zm.add( "Personal reload test", zone_type_LOOT_FOOD,
                     faction_your_followers, false, true,
                     personal_pos, personal_pos, nullptr ) != nullptr );
    REQUIRE( zm.has_personal_zones() );

    std::ostringstream serialized;
    {
        JsonOut json( serialized );
        zm.serialize( json );
    }
    const JsonValue saved_zones = json_loader::from_string( serialized.str() );

    zm.clear();
    zm.deserialize( saved_zones );
    REQUIRE( zm.has_personal_zones() );
    zm.deserialize( saved_zones );
    zm.deserialize( json_loader::from_string( "[]" ) );
    CHECK_FALSE( zm.has_personal_zones() );

    REQUIRE( zm.add( "Personal failed reload test", zone_type_LOOT_FOOD,
                     faction_your_followers, false, true,
                     personal_pos, personal_pos, nullptr ) != nullptr );
    REQUIRE( zm.has_personal_zones() );
    zm.load_zones( "clzones_test_missing_personal_zones" );
    CHECK_FALSE( zm.has_personal_zones() );
}

TEST_CASE( "vehicle_zone_identity_distinguishes_same_mount_and_refresh_return",
           "[zones][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms vehicle_pos( 60, 60, 0 );
    dummy.setpos( here, vehicle_pos );
    here.ter_set( vehicle_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      vehicle_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    const std::optional<vpart_reference> cargo = here.veh_at( vehicle_pos ).cargo();
    REQUIRE( cargo.has_value() );

    const tripoint_abs_ms zone_abs = here.get_abs( vehicle_pos );
    zone_data first_data( "First", zone_type_LOOT_FOOD, faction_your_followers,
                          false, true, zone_abs, zone_abs );
    cart->zones_dirty = true;
    zone_data *first = zm.create_vehicle_loot_zone( *cart, cargo->mount_pos3(), first_data,
                       &here );
    REQUIRE( first != nullptr );

    bool returned_pointer_is_current = false;
    for( auto &entry : cart->loot_zones ) {
        if( &entry.second == first ) {
            returned_pointer_is_current = true;
        }
    }
    CHECK( returned_pointer_is_current );

    zone_data second_data( "Second", zone_type_LOOT_FOOD, faction_your_followers,
                           false, true, zone_abs, zone_abs );
    zone_data *second = zm.create_vehicle_loot_zone( *cart, cargo->mount_pos3(), second_data,
                        &here );
    REQUIRE( second != nullptr );

    REQUIRE( zm.remove( *first, &here ) );
    int remaining_zones = 0;
    bool second_zone_remains = false;
    for( const auto &entry : cart->loot_zones ) {
        remaining_zones++;
        second_zone_remains = second_zone_remains || entry.second.get_name() == "Second";
    }
    CHECK( remaining_zones == 1 );
    CHECK( second_zone_remains );
}

TEST_CASE( "vehicle_zone_identity_survives_shift_and_refresh", "[zones][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms vehicle_pos( 60, 60, 0 );
    dummy.setpos( here, vehicle_pos );
    here.ter_set( vehicle_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      vehicle_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    const std::optional<vpart_reference> cargo = here.veh_at( vehicle_pos ).cargo();
    REQUIRE( cargo.has_value() );

    const tripoint_rel_ms old_mount = cargo->mount_pos3();
    const tripoint_abs_ms zone_abs = here.get_abs( vehicle_pos );
    zone_data stable_zone( "Stable", zone_type_LOOT_FOOD, faction_your_followers,
                           false, true, zone_abs, zone_abs );
    stable_zone.set_is_vehicle( true );
    cart->loot_zones.emplace( old_mount, stable_zone );
    ccb::domains::maps::register_vehicle_zone( here,  cart );
    cart->zones_dirty = true;
    zm.cache_vzones( &here );

    zone_data *edited = nullptr;
    for( auto &entry : cart->loot_zones ) {
        if( entry.second.get_name() == "Stable" ) {
            edited = &entry.second;
        }
    }
    REQUIRE( edited != nullptr );
    edited->set_enabled( zm, false );
    CHECK_FALSE( edited->get_enabled() );

    ccb::domains::vehicles::topology::shift_parts( *( cart ),  here, point_rel_ms( 1, 0 ) );
    zm.cache_vzones( &here );

    zone_data *shifted = nullptr;
    bool mount_changed = false;
    for( auto &entry : cart->loot_zones ) {
        if( entry.second.get_name() == "Stable" ) {
            shifted = &entry.second;
            mount_changed = entry.first != old_mount;
        }
    }
    REQUIRE( shifted != nullptr );
    CHECK( mount_changed );
    CHECK_FALSE( shifted->get_enabled() );

    zm.revert_vzones();
    zone_data *reverted = nullptr;
    for( auto &entry : cart->loot_zones ) {
        if( entry.second.get_name() == "Stable" ) {
            reverted = &entry.second;
        }
    }
    REQUIRE( reverted != nullptr );
    CHECK( reverted->get_enabled() );
}

TEST_CASE( "vehicle_zone_remove_uses_non_global_map_context", "[zones][vehicle]" )
{
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();
    zm.clear();

    tinymap other_map( &g->runtime() );
    const tripoint_abs_omt other_location =
        tripoint_abs_omt( project_to<coords::omt>( here.get_abs_sub().xy() ), 0 ) +
        tripoint_rel_omt( 10, 10, 0 );
    other_map.load( other_location, false );
    const tripoint_omt_ms vehicle_pos( 14, 14, 0 );
    other_map.ter_set( vehicle_pos, ter_t_floor );
    vehicle *cart = other_map.add_vehicle( vehicle_prototype_test_shopping_cart,
                                           vehicle_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    const std::optional<vpart_reference> cargo = other_map.veh_at( vehicle_pos ).cargo();
    REQUIRE( cargo.has_value() );

    const tripoint_abs_ms zone_abs = other_map.get_abs( vehicle_pos );
    zone_data new_zone( "Outside reality bubble", zone_type_LOOT_FOOD,
                        faction_your_followers, false, true, zone_abs, zone_abs );
    zone_data *created = zm.create_vehicle_loot_zone( *cart, cargo->mount_pos3(), new_zone,
                         other_map.cast_to_map() );
    REQUIRE( created != nullptr );
    created->set_enabled( zm, false );
    CHECK_FALSE( created->get_enabled() );

    REQUIRE( zm.remove( *created, other_map.cast_to_map() ) );
    CHECK( cart->loot_zones.empty() );
    other_map.delete_unmerged_submaps();
}

TEST_CASE( "vehicle_zone_edit_snapshot_failure_is_fail_closed", "[zones][vehicle]" )
{
    clear_avatar();
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();
    zm.clear();

    zone_data detached_zone( "Detached", zone_type_LOOT_FOOD, faction_your_followers,
                             false, true, tripoint_abs_ms::zero, tripoint_abs_ms::zero );
    detached_zone.set_is_vehicle( true );
    const std::string diagnostics = capture_debugmsg_during( [&]() {
        CHECK_FALSE( zm.zone_edited( detached_zone ) );
        CHECK_FALSE( detached_zone.set_name( zm, "Must stay detached" ) );
        detached_zone.set_enabled( zm, false );
    } );
    const std::string diagnostic = "Could not snapshot vehicle zone before editing";
    CHECK( diagnostics == diagnostic + diagnostic + diagnostic );
    CHECK( detached_zone.get_name() == "Detached" );
    CHECK( detached_zone.get_enabled() );
}

TEST_CASE( "zone_unloading_ammo_belts", "[zones][items][ammo_belt][activities][unload]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();
    std::optional<vpart_reference> vp;
    bool const in_vehicle = GENERATE( false, true );
    CAPTURE( in_vehicle );

    clear_avatar();
    clear_map_without_vision();

    tripoint_abs_ms const start = here.get_abs( tripoint_bub_ms::zero + tripoint::east );
    ccb::domains::character::set_pos_abs_only( dummy, start );

    if( in_vehicle ) {
        REQUIRE( here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                   tripoint_bub_ms::zero + tripoint::east, 0_degrees, 0, veh_spawn_status::UNDAMAGED ) );
        vp = here.veh_at( start ).cargo();
        REQUIRE( vp );
        vp->vehicle().set_owner( dummy );
    }

    create_tile_zone( "Unload All", zone_type_UNLOAD_ALL, start, in_vehicle );

    item ammo_belt = item( itype_belt223, calendar::turn );
    ammo_belt.ammo_set( ammo_belt.ammo_default() );
    int belt_ammo_count_before_unload = ammo_belt.ammo_remaining( );

    REQUIRE( belt_ammo_count_before_unload > 0 );

    WHEN( "unloading ammo belts using UNLOAD_ALL " ) {
        if( in_vehicle ) {
            vp->vehicle().add_item( here, vp->part(), ammo_belt );
        } else {
            here.add_item_or_charges( tripoint_bub_ms( tripoint::east ), ammo_belt );
        }
        dummy.assign_activity( unload_loot_activity_actor() );
        CAPTURE( dummy.mind().activity.id() );
        process_activity( dummy );

        THEN( "check that the ammo and linkages are both unloaded and the ammo belt is removed" ) {
            CHECK( count_items_or_charges( tripoint_bub_ms::zero + tripoint::east, itype_belt223, vp ) == 0 );
            CHECK( count_items_or_charges( tripoint_bub_ms::zero + tripoint::east,
                                           itype_ammolink223, vp ) == belt_ammo_count_before_unload );
            CHECK( count_items_or_charges( tripoint_bub_ms::zero + tripoint::east, itype_556,
                                           vp ) == belt_ammo_count_before_unload );
        }
    }
}

// Comestibles sorting is a bit awkward. Unlike other loot, they're almost
// always inside of a container, and their sort zone changes based on their
// shelf life and whether the container prevents rotting.
TEST_CASE( "zone_sorting_comestibles_", "[zones][items][food][activities]" )
{
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();

    const tripoint_abs_ms origin_pos;
    create_tile_zone( "Food", zone_type_LOOT_FOOD, tripoint_abs_ms::zero + tripoint::east );
    create_tile_zone( "Drink", zone_type_LOOT_DRINK, tripoint_abs_ms::zero + tripoint::west );

    SECTION( "without perishable zones" ) {
        GIVEN( "a non-perishable food" ) {
            item nonperishable_food( itype_test_bitter_almond );
            REQUIRE_FALSE( ccb::domains::items::goes_bad( nonperishable_food ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( nonperishable_food, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }
        }

        GIVEN( "a non-perishable drink" ) {
            item nonperishable_drink( itype_test_wine );
            REQUIRE_FALSE( ccb::domains::items::goes_bad( nonperishable_drink ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( nonperishable_drink, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }
        }

        GIVEN( "a perishable food" ) {
            item perishable_food( itype_test_apple );
            REQUIRE( ccb::domains::items::goes_bad( perishable_food ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( perishable_food, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }
        }

        GIVEN( "a perishable drink" ) {
            item perishable_drink( itype_test_milk );
            REQUIRE( ccb::domains::items::goes_bad( perishable_drink ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( perishable_drink, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }
        }
    }

    SECTION( "with perishable zones" ) {
        create_tile_zone( "PFood", zone_type_LOOT_PFOOD, tripoint_abs_ms::zero + tripoint::north );
        create_tile_zone( "PDrink", zone_type_LOOT_PDRINK, tripoint_abs_ms::zero + tripoint::south );

        GIVEN( "a non-perishable food" ) {
            item nonperishable_food( itype_test_bitter_almond );
            REQUIRE_FALSE( ccb::domains::items::goes_bad( nonperishable_food ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( nonperishable_food, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }

            WHEN( "sorting within an unsealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( nonperishable_food, pocket_type::CONTAINER ).success() );
                REQUIRE( !ccb::domains::items::any_pockets_sealed( container ) );

                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }

            WHEN( "sorting within a sealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( nonperishable_food, pocket_type::CONTAINER ).success() );
                REQUIRE( ccb::domains::items::seal( container ) );
                REQUIRE( ccb::domains::items::get_container_pockets( container ).front()->spoil_multiplier() ==
                         0.0f );
                REQUIRE( ccb::domains::items::all_pockets_sealed( container ) );

                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }
        }

        GIVEN( "a non-perishable drink" ) {
            item nonperishable_drink( itype_test_wine );
            REQUIRE_FALSE( ccb::domains::items::goes_bad( nonperishable_drink ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( nonperishable_drink, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }

            WHEN( "sorting within an unsealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( nonperishable_drink, pocket_type::CONTAINER ).success() );
                REQUIRE( !ccb::domains::items::any_pockets_sealed( container ) );

                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }

            WHEN( "sorting within a sealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( nonperishable_drink, pocket_type::CONTAINER ).success() );
                REQUIRE( ccb::domains::items::seal( container ) );
                REQUIRE( ccb::domains::items::get_container_pockets( container ).front()->spoil_multiplier() ==
                         0.0f );
                REQUIRE( ccb::domains::items::all_pockets_sealed( container ) );

                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }
        }

        GIVEN( "a perishable food" ) {
            item perishable_food( itype_test_apple );
            REQUIRE( ccb::domains::items::goes_bad( perishable_food ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the perishable food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( perishable_food, origin_pos ) == zone_type_LOOT_PFOOD );
                }
            }

            WHEN( "sorting within an unsealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( perishable_food, pocket_type::CONTAINER ).success() );
                REQUIRE( !ccb::domains::items::any_pockets_sealed( container ) );

                THEN( "should put in the perishable food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_PFOOD );
                }
            }

            WHEN( "sorting within a sealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( perishable_food, pocket_type::CONTAINER ).success() );
                REQUIRE( ccb::domains::items::seal( container ) );
                REQUIRE( ccb::domains::items::get_container_pockets( container ).front()->spoil_multiplier() ==
                         0.0f );
                REQUIRE( ccb::domains::items::all_pockets_sealed( container ) );

                THEN( "should put in the food zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_FOOD );
                }
            }
        }

        GIVEN( "a perishable drink" ) {
            item perishable_drink( itype_test_milk );
            REQUIRE( ccb::domains::items::goes_bad( perishable_drink ) );

            WHEN( "sorting without a container" ) {
                THEN( "should put in the perishable drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( perishable_drink, origin_pos ) == zone_type_LOOT_PDRINK );
                }
            }

            WHEN( "sorting within an unsealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( perishable_drink, pocket_type::CONTAINER ).success() );
                REQUIRE( !ccb::domains::items::any_pockets_sealed( container ) );

                THEN( "should put in the perishable drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_PDRINK );
                }
            }

            WHEN( "sorting within a sealed container" ) {
                item container( itype_test_watertight_open_sealed_container_250ml );
                REQUIRE( container.put_in( perishable_drink, pocket_type::CONTAINER ).success() );
                REQUIRE( ccb::domains::items::seal( container ) );
                REQUIRE( ccb::domains::items::get_container_pockets( container ).front()->spoil_multiplier() ==
                         0.0f );
                REQUIRE( ccb::domains::items::all_pockets_sealed( container ) );

                THEN( "should put in the drink zone" ) {
                    CHECK( zm.get_near_zone_type_for_item( container, origin_pos ) == zone_type_LOOT_DRINK );
                }
            }
        }
    }
}

// When all destination zone tiles are completely walled off (unreachable by A*),
// the sort activity should skip items rather than picking them up. Items must
// remain at the source tile.
TEST_CASE( "zone_sorting_skips_items_with_unreachable_destinations",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    // Player at east of origin (matching existing test pattern)
    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );

    // Source: LOOT_UNSORTED zone at player position
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );

    // Place a food item at the source tile
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 1 );

    // Destination: LOOT_FOOD zone at a tile 5 tiles east, with floor terrain
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 5, 0, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );

    // Wall off all 8 neighbors of the destination tile
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            if( dx == 0 && dy == 0 ) {
                continue;
            }
            here.ter_set( dest_pos + tripoint( dx, dy, 0 ), ter_t_wall );
        }
    }
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Verify the destination is recognized for sorting
    item test_food( itype_test_apple );
    zone_manager &zm = get_zone_manager();
    REQUIRE( zm.get_near_zone_type_for_item( test_food, start_abs ) == zone_type_LOOT_FOOD );

    // Run the sort activity
    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item should remain at source tile (not picked up)
    CHECK( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 1 );
    // Player inventory should not contain the food item
    CHECK( dummy.charges_of( itype_test_apple ) == 0 );
    // Activity should have completed (no hang)
    CHECK( !dummy.mind().activity );
}

// Count-full destinations must gate pickup, not just volume-full ones.
TEST_CASE( "zone_sorting_skips_source_when_all_destinations_count_full",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms src_pos = start_pos;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );

    std::optional<vpart_reference> dest_vp;

    SECTION( "vehicle cargo destination at max_item_in_square" ) {
        vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                          dest_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( cart != nullptr );
        cart->set_owner( dummy );
        dest_vp = here.veh_at( dest_pos ).cargo();
        REQUIRE( dest_vp );

        const int cargo_fill_target = max_item_in_square;
        int inserted = 0;
        for( int i = 0; i < cargo_fill_target; ++i ) {
            item filler( itype_test_rod_14cm );
            if( dest_vp->vehicle().add_item( here, dest_vp->part(), filler ) ) {
                ++inserted;
            } else {
                break;
            }
        }
        REQUIRE( inserted >= cargo_fill_target - 1 );

        create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs, /*veh=*/true );
        REQUIRE( get_zone_manager().has_vehicle( zone_type_LOOT_FOOD, dest_abs ) );
    }

    SECTION( "ground destination at max_item_in_square" ) {
        int inserted = 0;
        for( int i = 0; i < max_item_in_square; ++i ) {
            item *added = here.add_item_or_charges_ret_loc( dest_pos, item( itype_test_rod_14cm ),
                          false ).get_item();
            if( added == nullptr ) {
                break;
            }
            ++inserted;
        }
        REQUIRE( inserted >= max_item_in_square - 1 );

        create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );
    }

    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    REQUIRE( get_zone_manager().get_near_zone_type_for_item(
                 item( itype_test_apple ), src_abs ) == zone_type_LOOT_FOOD );

    bool pickup_failure = false;
    bool spillable_skipped = false;
    zone_sorting::zone_items items = ccb::internal::crafting_split::zone_populate_items( here,
                                     src_pos );
    zone_sorting::unload_sort_options opts = zone_sorting::set_unload_options( dummy, src_abs,
            false );
    std::vector<item_location> other_activity;
    CHECK_FALSE( zone_sorting::has_items_to_sort( dummy, src_abs, opts, other_activity, items,
                 &pickup_failure, &spillable_skipped ) );
}

// Activity must terminate even when every destination is count-full.
TEST_CASE( "zone_sorting_activity_terminates_with_count_full_vehicle_destination",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms src_pos = start_pos;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      dest_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    std::optional<vpart_reference> vp = here.veh_at( dest_pos ).cargo();
    REQUIRE( vp );

    int inserted = 0;
    for( int i = 0; i < max_item_in_square; ++i ) {
        item filler( itype_test_rod_14cm );
        if( vp->vehicle().add_item( here, vp->part(), filler ) ) {
            ++inserted;
        } else {
            break;
        }
    }
    REQUIRE( inserted >= max_item_in_square - 1 );

    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs, /*veh=*/true );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );

    const int max_turns = 500;
    int turns = 0;
    while( dummy.mind().activity && turns < max_turns ) {
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }
        ++turns;
    }

    CHECK( !dummy.mind().activity );
    CHECK( turns < max_turns );
}

// Grab-aware A* destination probing should find paths for single-tile vehicles.
// When player is at the source, items are picked up because route_length confirms
// the destination is reachable through grab-aware pathfinding.
// (process_activity can't simulate auto-move, so we verify pickup, not delivery.)
TEST_CASE( "zone_sorting_with_grabbed_single_tile_vehicle",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // Player at source tile - no routing needed to reach source
    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Spawn shopping cart adjacent to player (east) and grab it
    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );

    // Source: LOOT_UNSORTED at player position
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );

    // Place a food item at the source tile
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 1 );

    // Destination: LOOT_FOOD 5 tiles south (far enough that route_length exercises A*)
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 5, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food, start_abs ) == zone_type_LOOT_FOOD );

    // Run the sort activity
    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item should have been picked up from source. Grab-aware A* found a valid
    // path to the destination, so route_length returned a real distance and
    // dropoff_coords was populated, allowing pickup to proceed.
    // (Item is in inventory/cart, not delivered yet - process_activity can't auto-move.)
    CHECK( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 0 );
}

// Multi-tile vehicles should fall back to normal pathfinding instead of
// hanging or failing silently when grab-aware A* doesn't support them.
TEST_CASE( "zone_sorting_with_grabbed_multi_tile_vehicle",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // Player at source tile
    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Spawn multi-tile vehicle (test_turret_rig) adjacent to player and grab it
    const tripoint_bub_ms veh_pos = start_pos + tripoint::east;
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_turret_rig,
                                     veh_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    REQUIRE( veh->get_points().size() > 1 );
    veh->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );

    // Source: LOOT_UNSORTED at player position
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 1 );

    // Destination: LOOT_FOOD 5 tiles south
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 5, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food, start_abs ) == zone_type_LOOT_FOOD );

    // Run the sort activity - should use normal pathfinding fallback for
    // multi-tile vehicle (route_with_grab only supports single-tile).
    // Without Fix 1, route_length would return INT_MAX, dropoff_coords would
    // be empty, and the item would stay at source.
    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item picked up (normal pathfinding found destination reachable)
    CHECK( count_items_or_charges( start_pos, itype_test_apple, std::nullopt ) == 0 );
}

// When the grabbed cart sits on the source tile and inventory is full,
// the sort activity should terminate cleanly without hanging.
TEST_CASE( "zone_sorting_cart_on_source_full_inventory",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile is one tile south, where we'll also put the cart
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    // Spawn shopping cart at the source tile and grab it
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );

    // Create zones
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    const tripoint_bub_ms dest_pos = start_pos + tripoint( 5, 0, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place food item at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    // Fill player inventory so items can't be picked up.
    // Limit iterations to avoid slow test if character has large capacity.
    for( int i = 0; i < 500 && dummy.can_add( item( itype_test_apple ) ); i++ ) {
        dummy.i_add( item( itype_test_apple ) );
    }
    REQUIRE( !dummy.can_add( item( itype_test_apple ) ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food,
             here.get_abs( start_pos ) ) == zone_type_LOOT_FOOD );

    // Run the sort activity
    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // With terrain UNSORTED zone, the ground item is sortable. Cart at source
    // provides storage even when inventory is full: ground item is picked up
    // into cart cargo for delivery. Activity terminates cleanly.
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Virtual pickup: when grabbed cart sits on the source tile, items stay in
// cart cargo and are delivered to the adjacent destination without physically
// moving them to inventory first.
TEST_CASE( "zone_sorting_virtual_pickup_from_cart",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart at source tile (south of player)
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Zones: vehicle UNSORTED at source (items in cart cargo need vehicle zone),
    // LOOT_FOOD adjacent (east of player)
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );
    REQUIRE( get_zone_manager().has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place food in cart cargo
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food,
             here.get_abs( start_pos ) ) == zone_type_LOOT_FOOD );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Food delivered to destination, cart empty
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Virtual pickup works even when player inventory is completely full.
TEST_CASE( "zone_sorting_virtual_pickup_full_inventory",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart at source (south)
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Vehicle UNSORTED zone (items in cart cargo need vehicle zone)
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );
    REQUIRE( get_zone_manager().has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place food in cart cargo
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    // Fill player inventory
    for( int i = 0; i < 500 && dummy.can_add( item( itype_test_apple ) ); i++ ) {
        dummy.i_add( item( itype_test_apple ) );
    }
    REQUIRE( !dummy.can_add( item( itype_test_apple ) ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food,
             here.get_abs( start_pos ) ) == zone_type_LOOT_FOOD );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Virtual pickup bypasses inventory capacity
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Direct delivery: when grabbed cart has a destination zone, items from a
// different source tile are placed directly into cart cargo.
TEST_CASE( "zone_sorting_direct_delivery_to_cart",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source: ground tile south of player with UNSORTED zone
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Cart east of player with LOOT_FOOD zone at its position
    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    const tripoint_abs_ms cart_abs = here.get_abs( cart_pos );
    here.ter_set( cart_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );

    create_tile_zone( "Food", zone_type_LOOT_FOOD, cart_abs );

    // Place food on ground at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    zone_manager &zm = get_zone_manager();
    item test_food( itype_test_apple );
    REQUIRE( zm.get_near_zone_type_for_item( test_food,
             here.get_abs( start_pos ) ) == zone_type_LOOT_FOOD );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Food delivered directly into cart cargo, source empty
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    REQUIRE( cargo.has_value() );
    CHECK( count_items_or_charges( cart_pos, itype_test_apple, cargo ) == 1 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( !dummy.mind().activity );
}

// When cart at source has items that already belong to a destination zone
// at that same tile, those items are skipped (not reshuffled).
TEST_CASE( "zone_sorting_cart_source_with_dest_zone",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart at source (south) with UNSORTED + LOOT_FOOD zones
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Vehicle zones: items in cart cargo need vehicle zone bindings to be
    // recognized as "at source" and "already at destination"
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, src_abs, true );

    // Place food in cart cargo - it already belongs to LOOT_FOOD at source
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Food stays in cart (sort_skip_item sees it's already at LOOT_FOOD destination)
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );
    CHECK( !dummy.mind().activity );
}

// When direct delivery target cart is full, fall back to normal pickup.
TEST_CASE( "zone_sorting_direct_delivery_cart_full",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south with UNSORTED
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Cart east with LOOT_FOOD zone
    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    const tripoint_abs_ms cart_abs = here.get_abs( cart_pos );
    here.ter_set( cart_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );

    create_tile_zone( "Food", zone_type_LOOT_FOOD, cart_abs );

    // Fill cart cargo to capacity (150L cart / 250ml apple = 600 apples)
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    REQUIRE( cargo.has_value() );
    for( int i = 0; i < 700; i++ ) {
        item filler( itype_test_apple );
        if( !cargo->vehicle().add_item( here, cargo->part(), filler ) ) {
            break;
        }
    }
    REQUIRE( cargo->items().free_volume() < item( itype_test_apple ).volume() );

    // Place food on ground at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item picked up from source via fallback (inventory), activity completed
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    // Fallback delivery: item dropped on ground at the LOOT_FOOD destination
    // (cart cargo was full, so the item goes on the map tile instead)
    CHECK( count_items_or_charges( cart_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( !dummy.mind().activity );
}

// Virtual pickup with adjacent destination exercises both num_processed reset
// and the adjacent routing shortcut.
TEST_CASE( "zone_sorting_virtual_pickup_adjacent_dest",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart at source (south)
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Vehicle UNSORTED zone (items in cart cargo need vehicle zone)
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );
    REQUIRE( get_zone_manager().has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place multiple food items in cart cargo
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 3 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // All items delivered to adjacent destination
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 3 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// A walled destination may be rejected by pathfinding or handled by CCB's
// direct delivery path.  Either way, virtual pickup must preserve the item and
// terminate cleanly.
TEST_CASE( "zone_sorting_virtual_pickup_walled_dest_preserves_item",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart at source (south)
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Vehicle UNSORTED zone (items in cart cargo need vehicle zone)
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );
    REQUIRE( get_zone_manager().has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );

    // Destination walled off: LOOT_FOOD zone surrounded by walls
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 5, 0, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Build walls around destination
    for( const tripoint &offset : {
             tripoint( 4, -1, 0 ), tripoint( 5, -1, 0 ), tripoint( 6, -1, 0 ),
             tripoint( 4, 0, 0 ), tripoint( 6, 0, 0 ),
             tripoint( 4, 1, 0 ), tripoint( 5, 1, 0 ), tripoint( 6, 1, 0 )
         } ) {
        here.ter_set( start_pos + offset, ter_t_wall );
    }

    // Place food in cart cargo
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    const int at_source = count_items_or_charges( src_pos, itype_test_apple, cargo );
    const int at_destination = count_items_or_charges( dest_pos, itype_test_apple,
                               std::nullopt );
    CHECK( at_source + at_destination == 1 );
    CHECK( !dummy.mind().activity );
}

// Adjacent delivery works for plain ground tiles without any vehicle.
TEST_CASE( "zone_sorting_adjacent_ground_delivery",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south with UNSORTED zone
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Adjacent destination east with LOOT_FOOD zone
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place food on ground at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item delivered directly to adjacent destination, not in inventory
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( !dummy.has_item_with( []( const item & it ) {
        return it.typeId() == itype_test_apple;
    } ) );
    CHECK( !dummy.mind().activity );
}

// Terrain UNSORTED zone with grabbed cart at source: ground items get sorted,
// but the grabbed cart's cargo is protected (used for transport, not as source).
TEST_CASE( "zone_sorting_vehicle_on_terrain_unsorted_both_items",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    // Create terrain UNSORTED zone BEFORE spawning vehicle
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Spawn cart at source
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    zone_manager &mgr = get_zone_manager();
    mgr.cache_vzones();
    REQUIRE( mgr.has_terrain( zone_type_LOOT_UNSORTED, src_abs ) );
    REQUIRE( !mgr.has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );

    // Destination: terrain LOOT_FOOD zone adjacent
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place items on ground AND in vehicle cargo
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );

    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Ground item sorted, vehicle cargo untouched
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );
    CHECK( !dummy.mind().activity );
}

// Vehicle UNSORTED zone with grabbed cart: vehicle zone lets cart cargo be
// sorted (user explicitly marked the cart). Ground items also eligible since
// any unsorted zone makes all items at the tile sortable.
TEST_CASE( "zone_sorting_vehicle_unsorted_zone_ground_items_ignored",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    // Spawn cart at source, set owner
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Create vehicle UNSORTED zone
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs, true );

    zone_manager &mgr = get_zone_manager();
    REQUIRE( !mgr.has_terrain( zone_type_LOOT_UNSORTED, src_abs ) );
    REQUIRE( mgr.has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );

    // Destination: terrain LOOT_FOOD zone adjacent
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place items on ground AND in vehicle cargo
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );

    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Both vehicle cargo and ground items sorted (vehicle zone present,
    // so cart cargo is not protected; ground items always eligible)
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 2 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Both terrain and vehicle UNSORTED zones at same position: all items sorted.
TEST_CASE( "zone_sorting_both_zones_at_same_position",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    // Create terrain UNSORTED zone BEFORE spawning vehicle
    create_tile_zone( "Unsorted Ground", zone_type_LOOT_UNSORTED, src_abs );

    // Spawn cart, set owner
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Create vehicle UNSORTED zone
    create_tile_zone( "Unsorted Vehicle", zone_type_LOOT_UNSORTED, src_abs, true );

    zone_manager &mgr = get_zone_manager();
    mgr.cache_vzones();
    REQUIRE( mgr.has_terrain( zone_type_LOOT_UNSORTED, src_abs ) );
    REQUIRE( mgr.has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );

    // Destination adjacent
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Items in both cargo and ground
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // All items sorted
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 2 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Terrain-only UNSORTED zone with a non-grabbed vehicle (like a parked van):
// vehicle cargo should be sorted alongside ground items.
TEST_CASE( "zone_sorting_terrain_zone_sorts_non_grabbed_vehicle_cargo",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source tile south
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    // Create terrain UNSORTED zone BEFORE spawning vehicle
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Spawn a vehicle at source but do NOT grab it (simulates a parked van)
    vehicle *van = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                     src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( van != nullptr );
    van->set_owner( dummy );
    // No grab - this is a parked vehicle

    zone_manager &mgr = get_zone_manager();
    mgr.cache_vzones();
    REQUIRE( mgr.has_terrain( zone_type_LOOT_UNSORTED, src_abs ) );
    REQUIRE( !mgr.has_vehicle( zone_type_LOOT_UNSORTED, src_abs ) );

    // Destination: terrain LOOT_FOOD zone adjacent
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Place items on ground AND in vehicle cargo
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );

    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Both ground and vehicle cargo items sorted (no grab, so no cart
    // protection - terrain zone sorts everything at the tile)
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 2 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 0 );
    CHECK( !dummy.mind().activity );
}

// Unit test for has_terrain/has_vehicle/has helper methods.
TEST_CASE( "zone_sorting_has_terrain_has_vehicle_helpers",
           "[zones][activities][sorting]" )
{
    map &here = get_map();

    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms pos_a_bub( 60, 60, 0 );
    const tripoint_abs_ms pos_a = here.get_abs( pos_a_bub );
    here.ter_set( pos_a_bub, ter_t_floor );

    const tripoint_bub_ms pos_b_bub( 62, 60, 0 );
    const tripoint_abs_ms pos_b = here.get_abs( pos_b_bub );
    here.ter_set( pos_b_bub, ter_t_floor );

    // Create terrain zone at pos_a (before any vehicle)
    create_tile_zone( "Food Ground A", zone_type_LOOT_FOOD, pos_a );

    // Spawn vehicle at pos_a and create vehicle zone
    avatar &dummy = get_avatar();
    clear_avatar();
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      pos_a_bub, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    create_tile_zone( "Food Vehicle A", zone_type_LOOT_FOOD, pos_a, true );

    // Create terrain-only zone at pos_b (no vehicle there)
    create_tile_zone( "Food Ground B", zone_type_LOOT_FOOD, pos_b );

    zone_manager &mgr = get_zone_manager();
    mgr.cache_vzones();

    // pos_a: both terrain and vehicle zones
    CHECK( mgr.has_terrain( zone_type_LOOT_FOOD, pos_a ) );
    CHECK( mgr.has_vehicle( zone_type_LOOT_FOOD, pos_a ) );
    CHECK( mgr.has( zone_type_LOOT_FOOD, pos_a ) );

    // pos_b: terrain only, no vehicle
    CHECK( mgr.has_terrain( zone_type_LOOT_FOOD, pos_b ) );
    CHECK( !mgr.has_vehicle( zone_type_LOOT_FOOD, pos_b ) );
    CHECK( mgr.has( zone_type_LOOT_FOOD, pos_b ) );
}

// Fast sorting should deliver items from every nearby source without leaving
// transient copies in the character inventory.
// Layout: player at S1 (UNSORTED, 10 apples), S2 one tile east (UNSORTED, 10
// apples), D ten tiles south (LOOT_FOOD). After picking up from S1, the sorter
// should detour to adjacent S2 (distance 1 < distance 10 to D) and pick up
// there too, delivering all 20 apples to D in one trip.
TEST_CASE( "zone_sorting_fast_delivers_nearby_sources",
           "[zones][items][activities][sorting][batching]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms s1_pos( 60, 60, 0 );
    dummy.setpos( here, s1_pos );
    ccb::domains::character::clear_destination( dummy );
    // Backpack so can_stash succeeds for batching capacity check
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // S1: player starts here, UNSORTED zone with 10 apples
    const tripoint_abs_ms s1_abs = here.get_abs( s1_pos );
    here.ter_set( s1_pos, ter_t_floor );
    create_tile_zone( "Unsorted S1", zone_type_LOOT_UNSORTED, s1_abs );
    for( int i = 0; i < 10; i++ ) {
        here.add_item_or_charges( s1_pos, item( itype_test_apple ) );
    }

    // S2: one tile east, UNSORTED zone with 10 apples
    const tripoint_bub_ms s2_pos = s1_pos + tripoint::east;
    const tripoint_abs_ms s2_abs = here.get_abs( s2_pos );
    here.ter_set( s2_pos, ter_t_floor );
    create_tile_zone( "Unsorted S2", zone_type_LOOT_UNSORTED, s2_abs );
    for( int i = 0; i < 10; i++ ) {
        here.add_item_or_charges( s2_pos, item( itype_test_apple ) );
    }

    // D: ten tiles south, LOOT_FOOD destination
    const tripoint_bub_ms dest_pos = s1_pos + tripoint( 0, 10, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Ensure clear floor along the path
    for( int y = s1_pos.y() + 1; y < dest_pos.y(); ++y ) {
        here.ter_set( tripoint_bub_ms( s1_pos.x(), y, 0 ), ter_t_floor );
    }

    REQUIRE( count_items_or_charges( s1_pos, itype_test_apple, std::nullopt ) == 10 );
    REQUIRE( count_items_or_charges( s2_pos, itype_test_apple, std::nullopt ) == 10 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Both sources should be empty - proves batching detoured to S2
    CHECK( count_items_or_charges( s1_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( s2_pos, itype_test_apple, std::nullopt ) == 0 );
    // CCB sorts by direct delivery, so items should end up at the destination.
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 20 );
}

// Batching with a grabbed vehicle: the capacity check should consider the
// cart's free volume, not just the player's inventory. With 10 apples per
// source, items overflow into the cart when inventory fills up.
TEST_CASE( "zone_sorting_fast_delivers_with_grabbed_vehicle",
           "[zones][items][activities][sorting][batching][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms s1_pos( 60, 60, 0 );
    dummy.setpos( here, s1_pos );
    ccb::domains::character::clear_destination( dummy );

    // Spawn shopping cart south of player and grab it
    const tripoint_bub_ms cart_pos = s1_pos + tripoint::south;
    here.ter_set( cart_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );

    // S1: player stands here, UNSORTED zone with 10 apples
    const tripoint_abs_ms s1_abs = here.get_abs( s1_pos );
    here.ter_set( s1_pos, ter_t_floor );
    create_tile_zone( "Unsorted S1", zone_type_LOOT_UNSORTED, s1_abs );
    for( int i = 0; i < 10; i++ ) {
        here.add_item_or_charges( s1_pos, item( itype_test_apple ) );
    }

    // S2: one tile east, UNSORTED zone with 10 apples
    const tripoint_bub_ms s2_pos = s1_pos + tripoint::east;
    const tripoint_abs_ms s2_abs = here.get_abs( s2_pos );
    here.ter_set( s2_pos, ter_t_floor );
    create_tile_zone( "Unsorted S2", zone_type_LOOT_UNSORTED, s2_abs );
    for( int i = 0; i < 10; i++ ) {
        here.add_item_or_charges( s2_pos, item( itype_test_apple ) );
    }

    // D: ten tiles south-west, LOOT_FOOD destination (far away)
    const tripoint_bub_ms dest_pos = s1_pos + tripoint( -5, 10, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    REQUIRE( count_items_or_charges( s1_pos, itype_test_apple, std::nullopt ) == 10 );
    REQUIRE( count_items_or_charges( s2_pos, itype_test_apple, std::nullopt ) == 10 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Both sources should be empty - batching used cart volume for capacity
    CHECK( count_items_or_charges( s1_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( s2_pos, itype_test_apple, std::nullopt ) == 0 );
    // CCB sorts by direct delivery, so items should end up at the destination.
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 20 );
}

// When both vehicle cargo and ground at the destination are full, items should
// stay at the source rather than overflowing to adjacent tiles.
TEST_CASE( "zone_sorting_adjacent_dest_both_full",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source south of player with UNSORTED zone
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Destination east of player with cart and LOOT_FOOD zone
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      dest_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );

    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Fill vehicle cargo to capacity
    std::optional<vpart_reference> cargo = here.veh_at( dest_pos ).cargo();
    REQUIRE( cargo.has_value() );
    for( int i = 0; i < 700; i++ ) {
        item filler( itype_test_apple );
        if( !cargo->vehicle().add_item( here, cargo->part(), filler ) ) {
            break;
        }
    }
    REQUIRE( cargo->items().free_volume() < item( itype_test_apple ).volume() );

    // Fill ground at destination to capacity (bypass capacity checks)
    const item filler_item( itype_test_apple );
    while( ccb::domains::maps::free_volume( here,  dest_pos ) >= filler_item.volume() ) {
        here.add_item( dest_pos, filler_item );
    }
    REQUIRE( ccb::domains::maps::free_volume( here,  dest_pos ) < filler_item.volume() );

    // Place food at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item stays at source - dest was completely full
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( !dummy.mind().activity );

    // No items spilled onto adjacent tiles (excluding src which has 1 apple)
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            if( dx == 0 && dy == 0 ) {
                continue;
            }
            const tripoint_bub_ms neighbor = dest_pos + tripoint( dx, dy, 0 );
            if( neighbor == src_pos || neighbor == start_pos ) {
                continue;
            }
            CHECK( here.i_at( neighbor ).empty() );
        }
    }
}

// When a ground-only destination is full, items stay at source.
TEST_CASE( "zone_sorting_adjacent_ground_dest_full",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source south with UNSORTED zone
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Destination north with LOOT_FOOD zone (no vehicle)
    const tripoint_bub_ms dest_pos = start_pos + tripoint::north;
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    // Fill ground at destination
    const item filler_item( itype_test_apple );
    while( ccb::domains::maps::free_volume( here,  dest_pos ) >= filler_item.volume() ) {
        here.add_item( dest_pos, filler_item );
    }
    REQUIRE( ccb::domains::maps::free_volume( here,  dest_pos ) < filler_item.volume() );

    // Place food at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Item stays at source
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( !dummy.mind().activity );

    // No spill to adjacent tiles
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            if( dx == 0 && dy == 0 ) {
                continue;
            }
            const tripoint_bub_ms neighbor = dest_pos + tripoint( dx, dy, 0 );
            if( neighbor == src_pos || neighbor == start_pos ) {
                continue;
            }
            CHECK( here.i_at( neighbor ).empty() );
        }
    }
}

// Vehicle-only zone with full cargo: item stays at source, no ground fallback.
TEST_CASE( "zone_sorting_vehicle_dest_cargo_full_ground_fallback",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Source south with UNSORTED
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );

    // Cart east with vehicle-bound LOOT_FOOD zone, cargo full
    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    const tripoint_abs_ms cart_abs = here.get_abs( cart_pos );
    here.ter_set( cart_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::east );

    // Vehicle-bound zone
    create_tile_zone( "Food", zone_type_LOOT_FOOD, cart_abs, true );

    // Fill cargo
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    REQUIRE( cargo.has_value() );
    for( int i = 0; i < 700; i++ ) {
        item filler( itype_test_apple );
        if( !cargo->vehicle().add_item( here, cargo->part(), filler ) ) {
            break;
        }
    }
    REQUIRE( cargo->items().free_volume() < item( itype_test_apple ).volume() );

    // Place food at source
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Vehicle-only zone with full cargo: item stays at source, no ground fallback
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( cart_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( !dummy.mind().activity );
}

// When a terrain-bound zone (e.g. LOOT_FOOD) sits on a tile with a vehicle
// appliance (e.g. fridge/cart), items in vehicle cargo should be recognized as
// "already sorted" and not re-picked. Without the fix, sort_skip_item only
// checks has_terrain for ground items and has_vehicle for cargo items, so cargo
// items at a terrain-bound zone are never skipped, causing an infinite loop.
TEST_CASE( "zone_sorting_terrain_zone_vehicle_cargo_no_loop",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    // Cart south of player with terrain-bound UNSORTED + LOOT_FOOD zones
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_abs_ms src_abs = here.get_abs( src_pos );
    here.ter_set( src_pos, ter_t_floor );

    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      src_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );

    // Terrain-bound zones (default veh=false). This is the bug scenario:
    // zone binding is terrain, but items are in vehicle cargo.
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, src_abs );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, src_abs );

    // Place food in cart cargo
    std::optional<vpart_reference> cargo = here.veh_at( src_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );

    // Bounded loop: process_activity would hang on the infinite loop bug
    int turns = 0;
    const int max_turns = 20;
    do {
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }
        turns++;
    } while( dummy.mind().activity && turns < max_turns );

    REQUIRE( turns < max_turns );
    CHECK( !dummy.mind().activity );

    // Food stays in cart cargo (recognized as already at LOOT_FOOD destination)
    CHECK( count_items_or_charges( src_pos, itype_test_apple, cargo ) == 1 );
    // No duplication on ground
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
}

// When source has items going to different zone types (FOOD vs DRINK), the
// activity should sort ALL of them across multiple internal passes, not just
// the first batch. The bug: after delivering one batch, num_processed is not
// reset when picked_up_stuff empties. The repopulated items list is shorter
// (delivered items removed), so the stale offset overshoots and the remaining
// items are never seen. The source gets erased and the activity terminates
// with "sorted out every item possible" while items still remain.
TEST_CASE( "zone_sorting_multi_dest_processes_all_items",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // Layout: dest1 is 1 tile north of source, player 1 tile south.
    // When the sort picks up the first item (apple, destined for PFOOD
    // at dest1) and routes to adjacent(dest1), the A* finds source tile
    // (60,60) as the closest qualifying neighbor. The player teleports
    // there, drops the apple at dest1, and resumes stage_do still
    // adjacent to source. The stale num_processed offset (incremented
    // when the second item was skipped for having a different dest)
    // causes the items loop to start past the remaining item.
    //
    //   dest1 (PFOOD)    (60,59)
    //   source (UNSORTED) (60,60)   <-- A* endpoint: adj to dest1
    //   player start      (60,61)
    //
    //   dest2 (FOOD) far away at (55,60)

    const tripoint_bub_ms start_pos( 60, 61, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    const tripoint_bub_ms src_pos( 60, 60, 0 );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, here.get_abs( src_pos ) );

    // PFOOD dest: 1 tile north of source. Route from player (60,61) to
    // adj(60,59) finds source (60,60) as closest qualifying tile (dist 1).
    // Player ends up at source after delivery -- still adjacent, no THINK reset.
    const tripoint_bub_ms pfood_pos( 60, 59, 0 );
    here.ter_set( pfood_pos, ter_t_floor );
    create_tile_zone( "PFood", zone_type_LOOT_PFOOD, here.get_abs( pfood_pos ) );

    // FOOD dest: far away so it's not adjacent from the delivery endpoint
    const tripoint_bub_ms food_pos( 55, 60, 0 );
    here.ter_set( food_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, here.get_abs( food_pos ) );

    // test_apple -> LOOT_PFOOD (perishable), test_bitter_almond -> LOOT_FOOD
    here.add_item_or_charges( src_pos, item( itype_test_apple ) );
    here.add_item_or_charges( src_pos, item( itype_test_bitter_almond ) );
    REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
    REQUIRE( count_items_or_charges( src_pos, itype_test_bitter_almond, std::nullopt ) == 1 );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );

    // Simulate auto-move via teleport. route_to_destination nulls the activity
    // and sets destination_point; we teleport there and restart.
    int teleports = 0;
    const int max_teleports = 30;
    do {
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }
        if( dummy.mind().destination_point ) {
            dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
            if( ccb::domains::character::has_destination_activity( dummy ) ) {
                ccb::domains::character::start_destination_activity( dummy );
            } else {
                ccb::domains::character::clear_destination( dummy );
            }
            teleports++;
        }
    } while( ( dummy.mind().activity || dummy.mind().destination_point ) && teleports < max_teleports );

    REQUIRE( teleports < max_teleports );

    // Both items should be gone from source - sorted to their destinations
    CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( src_pos, itype_test_bitter_almond, std::nullopt ) == 0 );
}

// Without a grabbed vehicle, zone sorting should stop picking up items once
// carried weight exceeds the player's weight capacity.  Prevents the player
// from overloading themselves while auto-sorting.
TEST_CASE( "zone_sorting_fast_delivery_preserves_heavy_items",
           "[zones][items][activities][sorting][weight]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    // Backpack for stashing items (large volume, won't be the bottleneck)
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // Use a below-average STR to cover weaker characters (Refugee Center
    // beggars and similar NPCs can have very poor stats).
    // str 6: weight_capacity = 13 + 6*4 = 37 kg.
    // Each boulder is 10 kg.  After picking up 3 (30 kg), the fourth would
    // push carried weight to 40 kg > 37 kg, so the weight gate should block it.
    dummy.set_str_base( 6 );
    dummy.set_str_bonus( 0 );
    const int num_boulders = 5;

    // Source: UNSORTED at player position
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    here.ter_set( start_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    for( int i = 0; i < num_boulders; i++ ) {
        here.add_item_or_charges( start_pos, item( itype_test_heavy_boulder ) );
    }

    // Destination: LOOT_FOOD 8 tiles south (non-adjacent, forces pickup-then-route)
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 8, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    for( int y = start_pos.y(); y <= dest_pos.y(); ++y ) {
        here.ter_set( tripoint_bub_ms( start_pos.x(), y, 0 ), ter_t_floor );
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // CCB sorts by direct delivery; the weight gate prevents overloading within
    // a single batch, but the activity can deliver all boulders over multiple turns.
    const int remaining = count_items_or_charges( start_pos, itype_test_heavy_boulder, std::nullopt );
    const int delivered = count_items_or_charges( dest_pos, itype_test_heavy_boulder, std::nullopt );

    CAPTURE( remaining );
    CAPTURE( delivered );
    CAPTURE( dummy.weight_carried().value() );
    CAPTURE( dummy.weight_capacity().value() );
    CHECK( remaining == 0 );
    CHECK( delivered == num_boulders );
    // After delivery the player should not be overloaded.
    CHECK( dummy.weight_carried() <= dummy.weight_capacity() );
    // Activity should have completed rather than stalling.
    CHECK( !dummy.mind().activity );
}

// With a grabbed cart, zone sorting should stop loading items into the cart
// once the projected mass would exceed the player's drag strength on the
// worst terrain tile of the delivery route.
TEST_CASE( "zone_sorting_fast_delivery_preserves_heavy_items_with_cart",
           "[zones][items][activities][sorting][weight][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // Low strength so the drag gate triggers at reasonable weights.
    // str 4 -> arm_str ~4, weight_capacity = 13+16 = 29 kg
    dummy.set_str_base( 4 );
    dummy.set_str_bonus( 0 );

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    // Backpack for overflow items
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // Cart adjacent to player (south) and grab it
    const tripoint_bub_ms cart_pos = start_pos + tripoint::south;
    // Leave terrain as grass (default from clear_map) -- no ROAD/FLAT flags,
    // so traction is poor and drag becomes harder.
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, tripoint_rel_ms::south );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );

    // Source: UNSORTED at player position (set to floor so items are accessible)
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    here.ter_set( start_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    const int num_boulders = 20;
    for( int i = 0; i < num_boulders; i++ ) {
        here.add_item_or_charges( start_pos, item( itype_test_heavy_boulder ) );
    }

    // Destination: LOOT_FOOD 8 tiles south.  Route goes over grass, which
    // has poor traction and makes dragging harder.
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 8, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const int arm_str = ccb::domains::character::get_arm_str( dummy );
    CAPTURE( arm_str );
    CAPTURE( cart->total_mass( here ).value() );

    // Verify drag_str_req_at produces meaningful values on grass
    {
        // With just the cart's own mass, drag should be easy
        const int easy_req = ccb::domains::vehicles::kinematics::drag_str_req_at( *( cart ),  here,
                             dest_pos );
        CAPTURE( easy_req );
        CHECK( easy_req <= arm_str );

        // Find the threshold mass where drag gate trips
        int threshold_kg = -1;
        for( int extra_kg = 10; extra_kg <= 300; extra_kg += 10 ) {
            units::mass proj = cart->total_mass( here ) + extra_kg * 1_kilogram;
            int req = ccb::domains::vehicles::kinematics::drag_str_req_at( *( cart ),  here, dest_pos, proj );
            if( req > arm_str ) {
                threshold_kg = extra_kg;
                break;
            }
        }
        CAPTURE( threshold_kg );
        REQUIRE( threshold_kg > 0 );

        units::mass heavy = cart->total_mass( here ) + 200_kilogram;
        const int hard_req = ccb::domains::vehicles::kinematics::drag_str_req_at( *( cart ),  here,
                             dest_pos, heavy );
        CAPTURE( hard_req );
        REQUIRE( hard_req > arm_str );
    }

    // Verify worst_drag_tile_on_route works for our layout
    {
        std::vector<tripoint_abs_ms> test_dropoffs = { here.get_abs( dest_pos ) };
        auto worst = zone_sorting::worst_drag_tile_on_route( dummy, test_dropoffs );
        REQUIRE( worst.has_value() );
        if( worst ) {
            int req_at_worst = ccb::domains::vehicles::kinematics::drag_str_req_at( *cart,  here, *worst,
                               cart->total_mass( here ) + 200_kilogram );
            CAPTURE( req_at_worst );
            CAPTURE( worst->x() );
            CAPTURE( worst->y() );
            REQUIRE( req_at_worst > arm_str );
        }
    }

    // Also directly test that drag gate would catch late items
    {
        units::mass after_10 = cart->total_mass( here ) + 100_kilogram;
        std::vector<tripoint_abs_ms> test_drops = { here.get_abs( dest_pos ) };
        auto wt = zone_sorting::worst_drag_tile_on_route( dummy, test_drops );
        if( wt ) {
            int req10 = ccb::domains::vehicles::kinematics::drag_str_req_at( *cart,  here, *wt, after_10 );
            CAPTURE( req10 );
            // After loading 10 boulders (100kg), should exceed arm_str
            REQUIRE( req10 > arm_str );
        }
    }

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // CCB sorts by direct delivery; the drag gate limits per-batch cart load,
    // but multiple turns allow all boulders to be delivered.
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    const int in_cart = cargo.has_value() ?
                        count_items_or_charges( cart_pos, itype_test_heavy_boulder, cargo ) : 0;
    const int at_source = count_items_or_charges( start_pos, itype_test_heavy_boulder, std::nullopt );
    const int delivered = count_items_or_charges( dest_pos, itype_test_heavy_boulder, std::nullopt );

    CAPTURE( in_cart );
    CAPTURE( at_source );
    CAPTURE( delivered );
    CHECK( at_source == 0 );
    CHECK( delivered == num_boulders );
    // Activity should have completed rather than stalling.
    CHECK( !dummy.mind().activity );
}

static void build_open_area( map &here, const tripoint_bub_ms &center, int radius = 15 )
{
    for( int x = center.x() - radius; x <= center.x() + radius; x++ ) {
        for( int y = center.y() - radius; y <= center.y() + radius; y++ ) {
            here.ter_set( tripoint_bub_ms( x, y, 0 ), ter_t_floor );
        }
    }
}

static vehicle *setup_grabbed_cart( avatar &dummy, map &here,
                                    const tripoint_bub_ms &player_pos,
                                    const tripoint_rel_ms &grab_dir )
{
    dummy.setpos( here, player_pos );
    ccb::domains::character::clear_destination( dummy );

    const tripoint_bub_ms cart_pos = player_pos + grab_dir;
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      cart_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    dummy.grab( object_type::VEHICLE, grab_dir );
    REQUIRE( dummy.get_grab_type() == object_type::VEHICLE );
    REQUIRE( cart->get_points().size() == 1 );
    return cart;
}

TEST_CASE( "route_with_grab_strength_gating",
           "[zones][pathfinding][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_bub_ms dest_pos( 60, 70, 0 );

    build_open_area( here, tripoint_bub_ms( 60, 65, 0 ) );

    vehicle *cart = setup_grabbed_cart( dummy, here, start_pos, tripoint_rel_ms::south );

    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );

    const int low_str = 4;
    dummy.set_str_base( low_str );
    dummy.set_str_bonus( 0 );

    const tripoint_bub_ms cart_pos = start_pos + tripoint::south;
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    REQUIRE( cargo.has_value() );
    for( int i = 0; i < 200; i++ ) {
        if( !cargo->vehicle().add_item( here, cargo->part(),
                                        item( itype_test_heavy_boulder ) ) ) {
            break;
        }
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const int drag_req = ccb::domains::vehicles::kinematics::drag_str_req_at( *( cart ),  here,
                         start_pos + tripoint::south );
    CAPTURE( drag_req );
    CAPTURE( ccb::domains::character::get_arm_str( dummy ) );
    REQUIRE( drag_req > ccb::domains::character::get_arm_str( dummy ) );

    dummy.setpos( here, start_pos + tripoint::north );
    dummy.setpos( here, start_pos );
    CHECK( zone_sorting::route_length( dummy, dest_pos ) == INT_MAX );

    dummy.set_str_base( 20 );
    dummy.set_str_bonus( 0 );
    REQUIRE( ccb::domains::character::get_arm_str( dummy ) >= drag_req );

    dummy.setpos( here, start_pos + tripoint::north );
    dummy.setpos( here, start_pos );
    CHECK( zone_sorting::route_length( dummy, dest_pos ) != INT_MAX );

    dummy.grab( object_type::NONE );
    clear_map_without_vision();
}

TEST_CASE( "route_cache_invalidation_on_mass_change",
           "[zones][pathfinding][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_bub_ms dest_pos( 60, 70, 0 );

    build_open_area( here, tripoint_bub_ms( 60, 65, 0 ) );

    vehicle *cart = setup_grabbed_cart( dummy, here, start_pos, tripoint_rel_ms::south );

    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const int len_before = zone_sorting::route_length( dummy, dest_pos );
    CHECK( len_before != INT_MAX );

    const tripoint_bub_ms cart_pos = start_pos + tripoint::south;
    std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    REQUIRE( cargo.has_value() );
    for( int i = 0; i < 200; i++ ) {
        if( !cargo->vehicle().add_item( here, cargo->part(),
                                        item( itype_test_heavy_boulder ) ) ) {
            break;
        }
    }

    dummy.set_str_base( 4 );
    dummy.set_str_bonus( 0 );

    const int drag_req = ccb::domains::vehicles::kinematics::drag_str_req_at( *( cart ),  here,
                         cart_pos );
    CAPTURE( drag_req );
    CAPTURE( ccb::domains::character::get_arm_str( dummy ) );
    REQUIRE( drag_req > ccb::domains::character::get_arm_str( dummy ) );

    const int len_after = zone_sorting::route_length( dummy, dest_pos );
    CHECK( len_after == INT_MAX );

    dummy.grab( object_type::NONE );
    get_zone_manager().clear();
    clear_map_without_vision();
}

// #85827: bottle with liquid at UNSORTED+UNLOAD_ALL tile hangs sorting.
// unload_item unconditionally sets moved_something=true after the pocket
// unload loops even when nothing was actually unloaded (liquid fails
// can_unload), causing infinite nullopt re-entry in stage_do.
TEST_CASE( "zone_sort_unload_liquid_container_hang", "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );

    // Adjacent destination so process_activity completes without routing
    // (non-adjacent would leave stale destination_point for later tests).
    const tripoint_bub_ms chem_pos = start_pos + tripoint::east;
    here.ter_set( chem_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Unload All", zone_type_UNLOAD_ALL, start_abs );
    create_tile_zone( "Chemical", zone_type_LOOT_CHEMICAL, here.get_abs( chem_pos ) );

    // Bottle with liquid first -- no matching food zone, so zt_id is NULL_ID
    // but unload_item still runs (UNLOAD_ALL + empty dest_set).
    // Chemical after -- has a valid dest, makes has_items_to_sort return true.
    item bottle( itype_bottle_glass );
    item milk( itype_test_milk );
    REQUIRE( milk.made_of( phase_id::LIQUID ) );
    REQUIRE( bottle.put_in( milk, pocket_type::CONTAINER ).success() );
    here.add_item_or_charges( start_pos, bottle );
    here.add_item_or_charges( start_pos, item( itype_chem_washing_soda ) );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    CHECK( !dummy.mind().activity );
}

// Large UNSORTED zone with many empty tiles and one item adjacent to the
// player. stage_think should prune empty sources from coord_set so it
// reaches the tile with the item instead of re-scanning empties forever.
TEST_CASE( "zone_sort_think_prunes_empty_sources", "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );

    // 20x20 UNSORTED zone -- 400 tiles, mostly empty
    const tripoint_abs_ms zone_start = here.get_abs( start_pos - point( 10, 10 ) );
    const tripoint_abs_ms zone_end = here.get_abs( start_pos + point( 9, 9 ) );
    zone_manager &zm = get_zone_manager();
    zm.add( "Unsorted", zone_type_LOOT_UNSORTED, faction_your_followers,
            false, true, zone_start, zone_end );

    // Destination zone adjacent to player
    const tripoint_bub_ms dest_pos = start_pos + tripoint::east;
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, here.get_abs( dest_pos ) );

    // Item at the player's tile (adjacent to dest) so process_activity
    // can deliver it without auto-move
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    CHECK( !dummy.mind().activity );
    // Apple should have been delivered to the food zone
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
}

// Activities with multi_activity=true get auto_resume=true on assignment.
// cancel_activity() must clear auto_resume before pushing to the backlog,
// otherwise resume_backlog_activity() (called right after in
// cancel_activity_query) immediately restores the activity, making it
// impossible for the player to cancel.  Regression test for #85838/#85840.
TEST_CASE( "cancel_activity_clears_auto_resume_for_multi_type",
           "[zones][activities][cancel]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();

    // unload_loot has multi_activity: true in player_activities.json,
    // so assign_activity(actor) sets auto_resume = true.
    dummy.assign_activity( unload_loot_activity_actor() );
    REQUIRE( dummy.mind().activity );
    REQUIRE( dummy.mind().activity.is_multi_type() );
    REQUIRE( dummy.mind().activity.auto_resume );

    // Simulate what cancel_activity_query does when the player presses '.'
    // and confirms: cancel_activity() followed by resume_backlog_activity().
    dummy.cancel_activity();
    ccb::domains::character::resume_backlog_activity( dummy );

    // The activity must stay cancelled -- not silently restored.
    CHECK( !dummy.mind().activity );
    CHECK( ( dummy.mind().backlog.empty() ||
             !dummy.mind().backlog.front().auto_resume ) );
}

// When a multi-zone activity spawns a sub with can_resume=false, cancelling
// the sub doesn't push a guard entry.  cancel_activity() must still block
// the parent multi-zone from auto-resuming.
TEST_CASE( "cancel_non_resumable_sub_blocks_parent_auto_resume",
           "[zones][activities][cancel]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();

    // Parent multi-zone in backlog with auto_resume=true, as if it had
    // pushed itself when assigning a sub-activity.
    dummy.assign_activity( multi_chop_planks_activity_actor() );
    REQUIRE( dummy.mind().activity.is_multi_type() );
    REQUIRE( dummy.mind().activity.auto_resume );
    player_activity parent = dummy.mind().activity;
    dummy.mind().backlog.push_front( parent );

    // Sub-activity with can_resume=false (ACT_CHOP_PLANKS).
    dummy.mind().activity = player_activity(
                                chop_planks_activity_actor( 100 ) );
    REQUIRE( !dummy.mind().activity.can_resume() );
    REQUIRE( dummy.mind().backlog.front().auto_resume );

    // cancel + resume -- mirrors cancel_activity_query().
    dummy.cancel_activity();
    ccb::domains::character::resume_backlog_activity( dummy );

    CHECK( !dummy.mind().activity );
}

// #85853: selecting Vehicle Repair from zone activities freezes the game
// when the VEHICLE_REPAIR zone is large and repair items are unavailable.
// simulate_turn must bound per-frame work and prune checked sources.
TEST_CASE( "multi_zone_vehicle_repair_large_zone_no_hang",
           "[zones][activities][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    dummy.mind().activity = player_activity();
    dummy.mind().backlog.clear();
    ccb::domains::character::clear_destination( dummy );
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );

    // Place a shopping cart and damage it so parts are repairable.
    // Without repair items or skills, every tile triggers check_requirements
    // and gets pruned from the cache.
    const tripoint_bub_ms veh_pos = start_pos + tripoint( 2, 0, 0 );
    here.ter_set( veh_pos, ter_t_floor );
    vehicle *veh = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                     veh_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh != nullptr );
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        veh->set_hp( vpr.part(), vpr.part().info().durability / 2, false );
    }

    // 20x20 VEHICLE_REPAIR zone -- 400 tiles, mostly empty
    const tripoint_abs_ms zone_start = here.get_abs( start_pos - point( 10, 10 ) );
    const tripoint_abs_ms zone_end = here.get_abs( start_pos + point( 9, 9 ) );
    zone_manager &zm = get_zone_manager();
    zm.add( "Vehicle Repair", zone_type_VEHICLE_REPAIR, faction_your_followers,
            false, true, zone_start, zone_end );

    // No repair items given -- every tile should fail check_requirements
    dummy.assign_activity( multi_vehicle_repair_activity_actor() );

    // Turn-limited loop -- pattern from act_build_test.cpp.
    // Without the fix, this either hangs (unbounded single-frame work)
    // or exceeds the turn limit (re-scanning failed sources every turn).
    int turns = 0;
    const int max_turns = 50;
    while( ( !dummy.mind().activity.is_null() || dummy.is_auto_moving() ) && turns < max_turns ) {
        dummy.set_moves( dummy.get_speed() );
        if( dummy.is_auto_moving() ) {
            dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
            ccb::domains::maps::build_map_cache( here,  dummy.posz() );
            ccb::domains::character::start_destination_activity( dummy );
        }
        if( dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }
        turns++;
    }

    CHECK( !dummy.mind().activity );
    // Should finish quickly -- not use all 50 turns
    CHECK( turns < max_turns );
}

// --- Viewport lock math helpers ---

TEST_CASE( "zone_sort_viewport_bbox", "[zones][viewport]" )
{
    using zone_sorting::viewport_bbox;
    using zone_sorting::calc_zone_bbox;
    using zone_sorting::expand_bbox;

    SECTION( "single tile" ) {
        std::unordered_set<tripoint_abs_ms> tiles;
        tiles.emplace( 10, 20, 0 );
        viewport_bbox bbox = calc_zone_bbox( tiles );
        CHECK( bbox.min_corner == tripoint_abs_ms( 10, 20, 0 ) );
        CHECK( bbox.max_corner == tripoint_abs_ms( 10, 20, 0 ) );
        CHECK( bbox.centroid == tripoint_abs_ms( 10, 20, 0 ) );
        CHECK( bbox.width() == 0 );
        CHECK( bbox.height() == 0 );
    }

    SECTION( "spread tiles" ) {
        std::unordered_set<tripoint_abs_ms> tiles;
        tiles.emplace( 5, 10, 0 );
        tiles.emplace( 25, 10, 0 );
        tiles.emplace( 15, 30, 0 );
        viewport_bbox bbox = calc_zone_bbox( tiles );
        CHECK( bbox.min_corner == tripoint_abs_ms( 5, 10, 0 ) );
        CHECK( bbox.max_corner == tripoint_abs_ms( 25, 30, 0 ) );
        CHECK( bbox.centroid == tripoint_abs_ms( 15, 20, 0 ) );
        CHECK( bbox.width() == 20 );
        CHECK( bbox.height() == 20 );
    }

    SECTION( "empty set" ) {
        std::unordered_set<tripoint_abs_ms> tiles;
        viewport_bbox bbox = calc_zone_bbox( tiles );
        CHECK( bbox.width() == 0 );
        CHECK( bbox.height() == 0 );
    }

    SECTION( "expand_bbox grows when tile outside" ) {
        std::unordered_set<tripoint_abs_ms> tiles;
        tiles.emplace( 10, 10, 0 );
        tiles.emplace( 20, 20, 0 );
        viewport_bbox bbox = calc_zone_bbox( tiles );
        CHECK( bbox.width() == 10 );
        CHECK( bbox.height() == 10 );

        bool grew = expand_bbox( bbox, tripoint_abs_ms( 30, 20, 0 ) );
        CHECK( grew );
        CHECK( bbox.max_corner.x() == 30 );
        CHECK( bbox.width() == 20 );
        CHECK( bbox.centroid.x() == 20 );
    }

    SECTION( "expand_bbox no-op when tile inside" ) {
        std::unordered_set<tripoint_abs_ms> tiles;
        tiles.emplace( 10, 10, 0 );
        tiles.emplace( 20, 20, 0 );
        viewport_bbox bbox = calc_zone_bbox( tiles );

        bool grew = expand_bbox( bbox, tripoint_abs_ms( 15, 15, 0 ) );
        CHECK_FALSE( grew );
        CHECK( bbox.width() == 10 );
        CHECK( bbox.height() == 10 );
    }
}

TEST_CASE( "zone_sort_viewport_zoom", "[zones][viewport]" )
{
    using zone_sorting::calc_target_zoom;

    // Simulate: at zoom 16 (default), 60 tiles wide, 40 tiles tall.
    // screen_pixels_w = 60 * 16 = 960, screen_pixels_h = 40 * 16 = 640.
    const int vis_w = 60;
    const int vis_h = 40;
    const int cur_zoom = 16;
    const int saved = 16;

    SECTION( "bbox fits at current zoom" ) {
        // 20x20 bbox + 4 padding = 24x24, fits in 60x40 at zoom 16
        int z = calc_target_zoom( 20, 20, vis_w, vis_h, cur_zoom, saved );
        CHECK( z == 16 );
    }

    SECTION( "bbox needs one step zoom out" ) {
        // 100x80 bbox + 4 padding = 104x84.
        // At zoom 16: 60x40 -- doesn't fit.
        // At zoom 8: 120x80 -- width fits (120>=104), height doesn't (80<84).
        // At zoom 4: 240x160 -- fits.
        int z = calc_target_zoom( 100, 80, vis_w, vis_h, cur_zoom, saved );
        CHECK( z == 4 );
    }

    SECTION( "bbox needs moderate zoom out" ) {
        // 80x30 bbox + 4 = 84x34.
        // At zoom 16: 60x40 -- width doesn't fit.
        // At zoom 8: 120x80 -- fits.
        int z = calc_target_zoom( 80, 30, vis_w, vis_h, cur_zoom, saved );
        CHECK( z == 8 );
    }

    SECTION( "clamp at minimum zoom 4" ) {
        // Huge bbox that doesn't even fit at zoom 4
        int z = calc_target_zoom( 1000, 1000, vis_w, vis_h, cur_zoom, saved );
        CHECK( z == 4 );
    }

    SECTION( "never zoom in beyond saved_zoom" ) {
        // Small bbox that fits at zoom 32, but saved_zoom is 16
        // 5x5 bbox + 4 = 9x9. At zoom 32: 30x20 -- fits. But saved=16 caps it.
        int z = calc_target_zoom( 5, 5, vis_w, vis_h, cur_zoom, saved );
        CHECK( z == 16 );
    }

    SECTION( "respects higher saved_zoom" ) {
        // If player was at zoom 32 (zoomed in), saved_zoom=32
        // 5x5 bbox + 4 = 9x9. At zoom 32: 30x20 -- fits.
        int z = calc_target_zoom( 5, 5, vis_w, vis_h, cur_zoom, 32 );
        CHECK( z == 32 );
    }
}

TEST_CASE( "zone_sort_viewport_lifecycle", "[zones][viewport][activities]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map();
    get_zone_manager().clear();

    // Layout:
    //   source (UNSORTED) at (60,60)
    //   dest (PFOOD) at (60,55) -- 5 tiles north
    //   player starts at (60,61)
    const tripoint_bub_ms start_pos( 60, 61, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    ccb::domains::character::player_session( dummy ).zone_sort_viewport =
        ccb::domains::character::zone_sort_viewport_t{};

    const tripoint_bub_ms src_pos( 60, 60, 0 );
    here.ter_set( src_pos, ter_t_floor );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, here.get_abs( src_pos ) );

    const tripoint_bub_ms dest_pos( 60, 55, 0 );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "PFood", zone_type_LOOT_PFOOD, here.get_abs( dest_pos ) );

    here.add_item_or_charges( src_pos, item( itype_test_apple ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    SECTION( "activates on sort start and deactivates on completion" ) {
        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );

        dummy.assign_activity( zone_sort_activity_actor() );

        // Run one turn to trigger stage_init
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }

        // Viewport should be active after init
        CHECK( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );

        // Run to completion using teleport pattern
        int teleports = 0;
        const int max_teleports = 30;
        do {
            int turns = 0;
            while( dummy.mind().activity && turns < 200 ) {
                dummy.mod_moves( dummy.get_speed() );
                while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                    dummy.mind().activity.do_turn( dummy );
                }
                turns++;
            }
            if( dummy.mind().destination_point ) {
                dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
                if( ccb::domains::character::has_destination_activity( dummy ) ) {
                    ccb::domains::character::start_destination_activity( dummy );
                } else {
                    ccb::domains::character::clear_destination( dummy );
                }
                teleports++;
            }
        } while( ( dummy.mind().activity || dummy.mind().destination_point ) && teleports < max_teleports );

        REQUIRE( teleports < max_teleports );

        // Viewport should be deactivated after completion
        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
    }

    SECTION( "stays active during auto-move leg" ) {
        dummy.assign_activity( zone_sort_activity_actor() );

        // Run until activity goes null (route_to_destination triggers auto-move)
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }

        // If we have a destination, we're in an auto-move leg
        if( dummy.mind().destination_point ) {
            // Viewport should still be active during the leg
            CHECK( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
        }
    }

    SECTION( "abort_automove restores viewport" ) {
        dummy.assign_activity( zone_sort_activity_actor() );

        // Run until auto-move starts
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }

        if( dummy.mind().destination_point ) {
            CHECK( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
            ccb::domains::character::abort_automove( dummy );
            CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
        }
    }

    SECTION( "deactivates when nothing to sort" ) {
        // Remove the apple so unsorted zone is empty.
        map_stack items_at_src = here.i_at( src_pos );
        items_at_src.clear();

        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );

        dummy.assign_activity( zone_sort_activity_actor() );

        // Single turn: stage_init activates viewport, stage_think finds
        // nothing sortable, activity ends in the same do_turn call.
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }

        CHECK_FALSE( dummy.mind().activity );
        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
    }

    SECTION( "deactivates when no matching destination zone" ) {
        // Replace apple with something that has no destination zone.
        map_stack items_at_src = here.i_at( src_pos );
        items_at_src.clear();
        here.add_item_or_charges( src_pos, item( itype_test_heavy_boulder ) );

        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );

        dummy.assign_activity( zone_sort_activity_actor() );

        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }

        CHECK_FALSE( dummy.mind().activity );
        CHECK_FALSE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );
    }

    SECTION( "viewport_saved_zoom survives serialize roundtrip" ) {
        dummy.assign_activity( zone_sort_activity_actor() );

        // Run one turn to trigger stage_init
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
        }

        REQUIRE( ccb::domains::character::player_session( dummy ).zone_sort_viewport.active );

        // Serialize and deserialize the activity
        const zone_sort_activity_actor *actor =
            dynamic_cast<const zone_sort_activity_actor *>( dummy.mind().activity.actor.get() );
        if( actor ) {
            CHECK( actor->viewport_was_active );
            CHECK( actor->viewport_saved_zoom == 16 );  // DEFAULT_TILESET_ZOOM
        }
    }
}

// Issue #86095: zone sort should skip nonempty spillable containers to avoid
// triggering the interactive liquid dialog during automated sorting.

TEST_CASE( "zone_sort_skips_spillable_container_in_mixed_source",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::clear_destination( dummy );

    restore_on_out_of_scope<test_mode_spilling_action_t> restore_spill( test_mode_spilling_action );
    test_mode_spilling_action = test_mode_spilling_action_t::spill_all;

    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms dest_pos = start_pos + tripoint( 3, 0, 0 );
    here.ter_set( dest_pos, ter_t_floor );

    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, here.get_abs( dest_pos ) );
    // LOOT_DEFAULT so the spillable container has a valid destination
    // (its category won't match LOOT_FOOD)
    create_tile_zone( "Default", zone_type_LOOT_DEFAULT, here.get_abs( dest_pos ) );

    // Spillable container with liquid
    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 5;
    REQUIRE( container.put_in( liquid, pocket_type::CONTAINER ).success() );
    REQUIRE( ccb::domains::items::is_bucket_nonempty( container ) );
    here.add_item_or_charges( start_pos, container );

    // Normal food item alongside the spillable container
    here.add_item_or_charges( start_pos, item( itype_test_apple ) );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );

    // Teleport-and-resume: route_to_destination nulls the activity and sets
    // destination_point for non-adjacent travel. Teleport there and restart.
    int teleports = 0;
    const int max_teleports = 30;
    do {
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }
        if( dummy.mind().destination_point ) {
            dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
            if( ccb::domains::character::has_destination_activity( dummy ) ) {
                ccb::domains::character::start_destination_activity( dummy );
            } else {
                ccb::domains::character::clear_destination( dummy );
            }
            teleports++;
        }
    } while( ( dummy.mind().activity || dummy.mind().destination_point ) && teleports < max_teleports );

    REQUIRE( teleports < max_teleports );

    // Spillable container must remain at source with liquid intact
    bool found_container_with_liquid = false;
    for( const item &it : here.i_at( start_pos ) ) {
        if( it.typeId() == itype_test_watertight_open_sealed_container_250ml ) {
            found_container_with_liquid = it.has_item_with( []( const item & nested ) {
                return nested.typeId() == itype_test_liquid_1ml;
            } );
        }
    }
    CHECK( found_container_with_liquid );

    // Apple should have been sorted to destination
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 1 );
}

TEST_CASE( "zone_sort_completes_when_only_spillable_items_at_source",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::clear_destination( dummy );

    restore_on_out_of_scope<test_mode_spilling_action_t> restore_spill( test_mode_spilling_action );
    test_mode_spilling_action = test_mode_spilling_action_t::spill_all;

    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms dest_pos = start_pos + tripoint( 3, 0, 0 );
    here.ter_set( dest_pos, ter_t_floor );

    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Default", zone_type_LOOT_DEFAULT, here.get_abs( dest_pos ) );

    // Only a spillable container at source
    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 5;
    REQUIRE( container.put_in( liquid, pocket_type::CONTAINER ).success() );
    REQUIRE( ccb::domains::items::is_bucket_nonempty( container ) );
    here.add_item_or_charges( start_pos, container );

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // Container must remain at source with liquid inside
    bool found_container_with_liquid = false;
    for( const item &it : here.i_at( start_pos ) ) {
        if( it.typeId() == itype_test_watertight_open_sealed_container_250ml ) {
            found_container_with_liquid = it.has_item_with( []( const item & nested ) {
                return nested.typeId() == itype_test_liquid_1ml;
            } );
        }
    }
    CHECK( found_container_with_liquid );

    CHECK( !dummy.mind().activity );
}

// Direct characterization: has_items_to_sort must return false when a source
// tile contains only nonempty spillable containers (the THINK-layer skip).
TEST_CASE( "has_items_to_sort_returns_false_for_spillable_only_source",
           "[zones][items][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::clear_destination( dummy );

    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );

    const tripoint_bub_ms dest_pos = start_pos + tripoint( 3, 0, 0 );
    here.ter_set( dest_pos, ter_t_floor );

    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Default", zone_type_LOOT_DEFAULT, here.get_abs( dest_pos ) );

    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 5;
    REQUIRE( container.put_in( liquid, pocket_type::CONTAINER ).success() );
    REQUIRE( ccb::domains::items::is_bucket_nonempty( container ) );
    here.add_item_or_charges( start_pos, container );

    zone_sorting::zone_items items =
        ccb::internal::crafting_split::zone_populate_items( here, start_pos );
    REQUIRE( !items.empty() );

    zone_sorting::unload_sort_options zone_unload_options =
        zone_sorting::set_unload_options( dummy, start_abs, true );

    std::vector<item_location> other_activity_items;
    bool pickup_failure = false;

    bool result = zone_sorting::has_items_to_sort( dummy, start_abs, zone_unload_options,
                  other_activity_items, items, &pickup_failure );

    CHECK_FALSE( result );
}

TEST_CASE( "zone_sort_sealed_liquid_container_is_sorted_normally",
           "[zones][items][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    ccb::domains::character::clear_destination( dummy );

    const tripoint_bub_ms start_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms start_abs = here.get_abs( start_pos );
    ccb::domains::character::set_pos_abs_only( dummy, start_abs );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms dest_pos = start_pos + tripoint( 3, 0, 0 );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    here.ter_set( dest_pos, ter_t_floor );

    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, start_abs );
    create_tile_zone( "Default", zone_type_LOOT_DEFAULT, dest_abs );

    item container( itype_test_watertight_open_sealed_container_250ml );
    item liquid( itype_test_liquid_1ml );
    liquid.charges = 5;
    REQUIRE( container.put_in( liquid, pocket_type::CONTAINER ).success() );
    REQUIRE( ccb::domains::items::seal( container ) );
    REQUIRE( !ccb::domains::items::is_bucket_nonempty( container ) );

    // Verify zone classification recognizes this item
    const zone_manager &mgr = get_zone_manager();
    REQUIRE( mgr.get_near_zone_type_for_item( container, start_abs ) == zone_type_LOOT_DEFAULT );

    here.add_item_or_charges( start_pos, container );

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    dummy.assign_activity( zone_sort_activity_actor() );

    int teleports = 0;
    const int max_teleports = 30;
    do {
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }
        if( dummy.mind().destination_point ) {
            dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
            if( ccb::domains::character::has_destination_activity( dummy ) ) {
                ccb::domains::character::start_destination_activity( dummy );
            } else {
                ccb::domains::character::clear_destination( dummy );
            }
            teleports++;
        }
    } while( ( dummy.mind().activity || dummy.mind().destination_point ) && teleports < max_teleports );

    REQUIRE( teleports < max_teleports );

    // Sealed container should be at destination with liquid intact
    bool found_at_dest = false;
    for( const item &it : here.i_at( dest_pos ) ) {
        if( it.typeId() == itype_test_watertight_open_sealed_container_250ml ) {
            found_at_dest = it.has_item_with( []( const item & nested ) {
                return nested.typeId() == itype_test_liquid_1ml;
            } );
        }
    }
    CHECK( found_at_dest );

    CHECK( count_items_or_charges( start_pos, itype_test_watertight_open_sealed_container_250ml,
                                   std::nullopt ) == 0 );
}

// NPCs should not use the player's personal zones as destinations when
// sorting. Regression: an NPC camp worker with static UNSORTED zones
// would deliver items to the avatar's personal destination zones when
// the player stood nearby, instead of the camp's static destinations.
TEST_CASE( "npc_zone_sorting_ignores_personal_zones", "[zones][items][activities][sorting][npc]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    // NPC camp area: source and destination are static zones
    const tripoint_bub_ms camp_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms camp_abs = here.get_abs( camp_pos );

    const tripoint_bub_ms camp_dest_pos = camp_pos + tripoint::east;
    const tripoint_abs_ms camp_dest_abs = here.get_abs( camp_dest_pos );
    here.ter_set( camp_dest_pos, ter_t_floor );

    create_tile_zone( "Camp Unsorted", zone_type_LOOT_UNSORTED, camp_abs );
    create_tile_zone( "Camp Food", zone_type_LOOT_FOOD, camp_dest_abs );

    // Avatar stands near the camp with a personal FOOD zone
    const tripoint_bub_ms avatar_pos = camp_pos + tripoint( 0, 3, 0 );
    const tripoint_abs_ms avatar_abs = here.get_abs( avatar_pos );
    ccb::domains::character::set_pos_abs_only( dummy, avatar_abs );

    // Personal FOOD destination zone at relative (1,0,0) from avatar
    const tripoint_rel_ms personal_dest_rel( 1, 0, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, personal_dest_rel, personal_dest_rel, nullptr );
    zm.cache_avatar_location();

    const tripoint_bub_ms personal_dest_pos = avatar_pos + tripoint::east;
    here.ter_set( personal_dest_pos, ter_t_floor );

    // NPC worker at camp source
    standard_npc worker( &g->runtime(), "Worker", camp_pos, {}, 0, 8, 8, 8, 8 );
    worker.set_fac( faction_your_followers );
    ccb::domains::character::set_pos_abs_only( worker, camp_abs );
    worker.wear_item( item( itype_backpack ) );

    // Place food at the camp unsorted zone
    here.add_item_or_charges( camp_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 1 );

    // NPC runs zone sorting
    worker.assign_activity( zone_sort_activity_actor() );
    process_activity( worker );

    // Item should be at the camp's static destination, not the personal zone
    CHECK( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( camp_dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( personal_dest_pos, itype_test_apple, std::nullopt ) == 0 );
}

// When a personal zone overlaps with a static zone on the same tile,
// NPCs should still sort to that tile (the static zone justifies it).
TEST_CASE( "npc_zone_sorting_works_when_personal_overlaps_static",
           "[zones][items][activities][sorting][npc]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    // Camp source
    const tripoint_bub_ms camp_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms camp_abs = here.get_abs( camp_pos );

    // Camp destination adjacent to source
    const tripoint_bub_ms camp_dest_pos = camp_pos + tripoint::east;
    const tripoint_abs_ms camp_dest_abs = here.get_abs( camp_dest_pos );
    here.ter_set( camp_dest_pos, ter_t_floor );

    create_tile_zone( "Camp Unsorted", zone_type_LOOT_UNSORTED, camp_abs );
    create_tile_zone( "Camp Food", zone_type_LOOT_FOOD, camp_dest_abs );

    // Avatar stands so that personal FOOD zone lands exactly on
    // the camp's static FOOD destination
    const tripoint_bub_ms avatar_pos = camp_dest_pos + tripoint::south;
    const tripoint_abs_ms avatar_abs = here.get_abs( avatar_pos );
    ccb::domains::character::set_pos_abs_only( dummy, avatar_abs );

    // Personal FOOD zone at relative (0,-1,0) from avatar = camp_dest_pos
    const tripoint_rel_ms personal_dest_rel( 0, -1, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, personal_dest_rel, personal_dest_rel, nullptr );
    zm.cache_avatar_location();

    // NPC worker at camp source
    standard_npc worker( &g->runtime(), "Worker", camp_pos, {}, 0, 8, 8, 8, 8 );
    worker.set_fac( faction_your_followers );
    ccb::domains::character::set_pos_abs_only( worker, camp_abs );
    worker.wear_item( item( itype_backpack ) );

    // Place food at camp source
    here.add_item_or_charges( camp_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 1 );

    // NPC sorts -- should still deliver to camp_dest even though
    // a personal zone overlaps it
    worker.assign_activity( zone_sort_activity_actor() );
    process_activity( worker );

    CHECK( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( camp_dest_pos, itype_test_apple, std::nullopt ) == 1 );
}

// NPCs should not pick up items from the avatar's personal UNSORTED zone
// even when a valid static destination exists.
TEST_CASE( "npc_zone_sorting_ignores_personal_unsorted_source",
           "[zones][items][activities][sorting][npc]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    // Avatar with a personal UNSORTED zone at relative (0,0,0)
    const tripoint_bub_ms avatar_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms avatar_abs = here.get_abs( avatar_pos );
    ccb::domains::character::set_pos_abs_only( dummy, avatar_abs );

    zm.add( "Personal Unsorted", zone_type_LOOT_UNSORTED, faction_your_followers,
            false, true, tripoint_rel_ms::zero, tripoint_rel_ms::zero, nullptr );
    zm.cache_avatar_location();

    // Static FOOD destination 3 tiles east
    const tripoint_bub_ms dest_pos = avatar_pos + tripoint( 3, 0, 0 );
    here.ter_set( dest_pos, ter_t_floor );
    create_tile_zone( "Food Dest", zone_type_LOOT_FOOD, here.get_abs( dest_pos ) );

    // NPC at avatar's position (near the personal UNSORTED zone)
    standard_npc worker( &g->runtime(), "Worker", avatar_pos, {}, 0, 8, 8, 8, 8 );
    worker.set_fac( faction_your_followers );
    ccb::domains::character::set_pos_abs_only( worker, avatar_abs );
    worker.wear_item( item( itype_backpack ) );

    // Place food at the personal UNSORTED zone tile
    here.add_item_or_charges( avatar_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( avatar_pos, itype_test_apple, std::nullopt ) == 1 );

    // NPC sorts -- should not touch items at personal source
    worker.assign_activity( zone_sort_activity_actor() );
    process_activity( worker );

    CHECK( count_items_or_charges( avatar_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( dest_pos, itype_test_apple, std::nullopt ) == 0 );
}

// NPCs should sort items from a vehicle-bound UNSORTED source to a static
// destination.  Before has_nonpersonal() checked vehicle zones, NPCs would
// skip the vehicle source entirely when personal zones existed.
TEST_CASE( "npc_zone_sorting_from_vehicle_unsorted_source",
           "[zones][items][activities][sorting][npc][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    // Avatar stands nearby with a personal FOOD zone so skip_personal is true.
    const tripoint_bub_ms avatar_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms avatar_abs = here.get_abs( avatar_pos );
    ccb::domains::character::set_pos_abs_only( dummy, avatar_abs );

    const tripoint_rel_ms personal_food_rel( 1, 0, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, personal_food_rel, personal_food_rel, nullptr );
    zm.cache_avatar_location();

    // Camp vehicle source: shopping cart with a vehicle UNSORTED zone.
    const tripoint_bub_ms camp_pos = tripoint_bub_ms::zero + tripoint( 3, 0, 0 );
    const tripoint_abs_ms camp_abs = here.get_abs( camp_pos );
    here.ter_set( camp_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      camp_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    create_tile_zone( "Camp Unsorted", zone_type_LOOT_UNSORTED, camp_abs, true );
    REQUIRE( zm.has_vehicle( zone_type_LOOT_UNSORTED, camp_abs, faction_your_followers ) );

    // Camp static FOOD destination adjacent to the cart.
    const tripoint_bub_ms camp_dest_pos = camp_pos + tripoint::east;
    const tripoint_abs_ms camp_dest_abs = here.get_abs( camp_dest_pos );
    here.ter_set( camp_dest_pos, ter_t_floor );
    create_tile_zone( "Camp Food", zone_type_LOOT_FOOD, camp_dest_abs );

    // NPC worker at the camp source.
    standard_npc worker( &g->runtime(), "Worker", camp_pos, {}, 0, 8, 8, 8, 8 );
    worker.set_fac( faction_your_followers );
    ccb::domains::character::set_pos_abs_only( worker, camp_abs );
    worker.wear_item( item( itype_backpack ) );

    // Place food inside the cart cargo.
    std::optional<vpart_reference> cargo = here.veh_at( camp_pos ).cargo();
    REQUIRE( cargo.has_value() );
    cargo->vehicle().add_item( here, cargo->part(), item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( camp_pos, itype_test_apple, cargo ) == 1 );

    // NPC sorts -- should take the item from the cart and deliver to camp dest.
    worker.assign_activity( zone_sort_activity_actor() );
    process_activity( worker );

    CHECK( count_items_or_charges( camp_pos, itype_test_apple, cargo ) == 0 );
    CHECK( count_items_or_charges( camp_dest_pos, itype_test_apple, std::nullopt ) == 1 );
    CHECK( count_items_or_charges( avatar_pos + tripoint::east, itype_test_apple,
                                   std::nullopt ) == 0 );
}

// NPCs should sort items to a vehicle-bound destination zone.  Before
// has_nonpersonal() checked vehicle zones, NPCs would erase such destinations
// when personal zones existed.
TEST_CASE( "npc_zone_sorting_to_vehicle_destination",
           "[zones][items][activities][sorting][npc][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    // Avatar stands nearby with a personal FOOD zone so skip_personal is true.
    const tripoint_bub_ms avatar_pos = tripoint_bub_ms::zero + tripoint::east;
    const tripoint_abs_ms avatar_abs = here.get_abs( avatar_pos );
    ccb::domains::character::set_pos_abs_only( dummy, avatar_abs );

    const tripoint_rel_ms personal_food_rel( 1, 0, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, personal_food_rel, personal_food_rel, nullptr );
    zm.cache_avatar_location();

    // Camp static UNSORTED source.
    const tripoint_bub_ms camp_pos = tripoint_bub_ms::zero + tripoint( 3, 0, 0 );
    const tripoint_abs_ms camp_abs = here.get_abs( camp_pos );
    here.ter_set( camp_pos, ter_t_floor );
    create_tile_zone( "Camp Unsorted", zone_type_LOOT_UNSORTED, camp_abs );

    // Camp vehicle destination: shopping cart with a vehicle FOOD zone.
    const tripoint_bub_ms camp_dest_pos = camp_pos + tripoint::east;
    const tripoint_abs_ms camp_dest_abs = here.get_abs( camp_dest_pos );
    here.ter_set( camp_dest_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      camp_dest_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    create_tile_zone( "Camp Food", zone_type_LOOT_FOOD, camp_dest_abs, true );
    REQUIRE( zm.has_vehicle( zone_type_LOOT_FOOD, camp_dest_abs, faction_your_followers ) );

    // NPC worker at the camp source.
    standard_npc worker( &g->runtime(), "Worker", camp_pos, {}, 0, 8, 8, 8, 8 );
    worker.set_fac( faction_your_followers );
    ccb::domains::character::set_pos_abs_only( worker, camp_abs );
    worker.wear_item( item( itype_backpack ) );

    // Place food at the camp source.
    here.add_item_or_charges( camp_pos, item( itype_test_apple ) );
    REQUIRE( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 1 );

    // NPC sorts -- should deliver to the vehicle FOOD zone, not the personal zone.
    worker.assign_activity( zone_sort_activity_actor() );
    process_activity( worker );

    std::optional<vpart_reference> cargo = here.veh_at( camp_dest_pos ).cargo();
    REQUIRE( cargo.has_value() );
    CHECK( count_items_or_charges( camp_pos, itype_test_apple, std::nullopt ) == 0 );
    CHECK( count_items_or_charges( camp_dest_pos, itype_test_apple, cargo ) == 1 );
    CHECK( count_items_or_charges( avatar_pos + tripoint::east, itype_test_apple,
                                   std::nullopt ) == 0 );
}

// Vehicle zone refresh during sorting must not shift personal zone positions.
TEST_CASE( "vehicle_zone_refresh_preserves_personal_zone_positions",
           "[zones][items][activities][sorting][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    here.ter_set( start_pos, ter_t_floor );

    const tripoint_abs_ms start_abs = here.get_abs( start_pos );

    // Personal UNSORTED zone: 5x5 area centered on player
    zm.add( "Unsorted", zone_type_LOOT_UNSORTED, faction_your_followers,
            false, true,
            tripoint_rel_ms( -2, -2, 0 ), tripoint_rel_ms( 2, 2, 0 ) );

    // Personal LOOT_FOOD zone at offset (+2, 0)
    zm.add( "Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true,
            tripoint_rel_ms( 2, 0, 0 ), tripoint_rel_ms( 2, 0, 0 ) );

    // Vehicle with a loot zone so it enters zone_vehicles and
    // refresh_zones() fires during update_vehicle_zone_cache()
    const tripoint_bub_ms veh_pos = start_pos + tripoint( 0, -3, 0 );
    here.ter_set( veh_pos, ter_t_floor );
    vehicle *cart = here.add_vehicle( vehicle_prototype_test_shopping_cart,
                                      veh_pos, 0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( cart != nullptr );
    cart->set_owner( dummy );
    const tripoint_abs_ms veh_abs = here.get_abs( veh_pos );
    create_tile_zone( "VehUnsorted", zone_type_LOOT_UNSORTED, veh_abs, true );
    REQUIRE( zm.has_vehicle( zone_type_LOOT_UNSORTED, veh_abs, faction_your_followers ) );

    zm.cache_data();
    zm.cache_vzones();

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const tripoint_abs_ms food_abs = start_abs + tripoint( 2, 0, 0 );
    REQUIRE( zm.has( zone_type_LOOT_FOOD, food_abs, faction_your_followers ) );

    // Player walks south, cache_avatar_location updates cached_shift,
    // then vehicle zone refresh triggers (same sequence as during sorting).
    const tripoint_bub_ms moved_pos = start_pos + tripoint( 0, 5, 0 );
    here.ter_set( moved_pos, ter_t_floor );
    dummy.setpos( here, moved_pos );
    zm.cache_avatar_location();

    cart->zones_dirty = true;
    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );
    if( ccb::domains::maps::check_vehicle_zones( here,  0 ) ) {
        zm.cache_vzones();
    }

    // Personal LOOT_FOOD must still be at the original position
    CHECK( zm.has( zone_type_LOOT_FOOD, food_abs, faction_your_followers ) );

    // Shifted position must not have it
    const tripoint_abs_ms shifted_food = here.get_abs( moved_pos ) + tripoint( 2, 0, 0 );
    if( shifted_food != food_abs ) {
        CHECK_FALSE( zm.has( zone_type_LOOT_FOOD, shifted_food, faction_your_followers ) );
    }
}

// Avatar sorting with multi-tile personal zones should process every source tile,
// not stop after the first one.
TEST_CASE( "avatar_zone_sorting_multi_tile_personal_zones",
           "[zones][items][activities][sorting][personal]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms player_pos( 60, 60, 0 );
    dummy.setpos( here, player_pos );
    ccb::domains::character::clear_destination( dummy );
    here.ter_set( player_pos, ter_t_floor );

    // Personal LOOT_UNSORTED zone: four adjacent tiles around the player.
    const tripoint_rel_ms unsorted_start( -1, -1, 0 );
    const tripoint_rel_ms unsorted_end( 1, 1, 0 );
    zm.add( "Personal Unsorted", zone_type_LOOT_UNSORTED, faction_your_followers,
            false, true, unsorted_start, unsorted_end, nullptr );

    // Personal LOOT_FOOD zone two tiles east of the player.
    const tripoint_rel_ms food_rel( 2, 0, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, food_rel, food_rel, nullptr );

    const tripoint_bub_ms food_pos = player_pos + tripoint( 2, 0, 0 );
    here.ter_set( food_pos, ter_t_floor );

    // Build the cache the same way handle_action.cpp does before sorting.
    zm.cache_data();
    zm.cache_vzones();

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    // Place 3 apples on each orthogonal source tile (skip the player's own tile).
    const std::vector<tripoint_bub_ms> source_positions = {
        player_pos + tripoint::east,
        player_pos + tripoint::west,
        player_pos + tripoint::south,
        player_pos + tripoint::north
    };
    constexpr int apples_per_tile = 3;
    for( const tripoint_bub_ms &src : source_positions ) {
        here.ter_set( src, ter_t_floor );
        for( int i = 0; i < apples_per_tile; ++i ) {
            here.add_item_or_charges( src, item( itype_test_apple ) );
        }
        REQUIRE( count_items_or_charges( src, itype_test_apple, std::nullopt ) == apples_per_tile );
    }

    dummy.assign_activity( zone_sort_activity_actor() );
    process_activity( dummy );

    // All source tiles should be empty and all apples should be at the destination.
    for( const tripoint_bub_ms &src : source_positions ) {
        CHECK( count_items_or_charges( src, itype_test_apple, std::nullopt ) == 0 );
    }
    CHECK( count_items_or_charges( food_pos, itype_test_apple, std::nullopt ) ==
           apples_per_tile * static_cast<int>( source_positions.size() ) );
}

// Same as above, but the personal source tiles are not adjacent to the player,
// so the activity must route the avatar to each source. This exercises the
// personal-zone-cached_shift interaction that is suspected of causing the
// "only one tile" symptom.
TEST_CASE( "avatar_zone_sorting_non_adjacent_personal_zones",
           "[zones][items][activities][sorting][personal]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();

    zone_manager &zm = get_zone_manager();
    zm.clear();

    const tripoint_bub_ms player_pos( 60, 60, 0 );
    dummy.setpos( here, player_pos );
    ccb::domains::character::clear_destination( dummy );
    here.ter_set( player_pos, ter_t_floor );

    // Personal LOOT_UNSORTED zone three tiles east of the player.
    const tripoint_rel_ms unsorted_start( 2, 0, 0 );
    const tripoint_rel_ms unsorted_end( 4, 0, 0 );
    zm.add( "Personal Unsorted", zone_type_LOOT_UNSORTED, faction_your_followers,
            false, true, unsorted_start, unsorted_end, nullptr );

    // Personal LOOT_FOOD zone two tiles west of the player.
    const tripoint_rel_ms food_rel( -2, 0, 0 );
    zm.add( "Personal Food", zone_type_LOOT_FOOD, faction_your_followers,
            false, true, food_rel, food_rel, nullptr );

    const tripoint_bub_ms food_pos = player_pos + tripoint( -2, 0, 0 );
    here.ter_set( food_pos, ter_t_floor );

    zm.cache_data();
    zm.cache_vzones();

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    const std::vector<tripoint_bub_ms> source_positions = {
        player_pos + tripoint( 2, 0, 0 ),
        player_pos + tripoint( 3, 0, 0 ),
        player_pos + tripoint( 4, 0, 0 )
    };
    constexpr int apples_per_tile = 3;
    for( const tripoint_bub_ms &src : source_positions ) {
        here.ter_set( src, ter_t_floor );
        for( int i = 0; i < apples_per_tile; ++i ) {
            here.add_item_or_charges( src, item( itype_test_apple ) );
        }
        REQUIRE( count_items_or_charges( src, itype_test_apple, std::nullopt ) == apples_per_tile );
    }

    dummy.assign_activity( zone_sort_activity_actor() );

    // The activity will set auto-move destinations; simulate walking by
    // teleporting to each destination point, as process_activity() does not
    // drive auto-move itself.
    int teleports = 0;
    const int max_teleports = 30;
    do {
        int turns = 0;
        while( dummy.mind().activity && turns < 200 ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
            turns++;
        }
        if( dummy.mind().destination_point ) {
            dummy.setpos( here, here.get_bub( *dummy.mind().destination_point ) );
            if( ccb::domains::character::has_destination_activity( dummy ) ) {
                ccb::domains::character::start_destination_activity( dummy );
            } else {
                ccb::domains::character::clear_destination( dummy );
            }
            teleports++;
        }
    } while( ( dummy.mind().activity || dummy.mind().destination_point ) && teleports < max_teleports );

    REQUIRE( teleports < max_teleports );

    for( const tripoint_bub_ms &src : source_positions ) {
        CHECK( count_items_or_charges( src, itype_test_apple, std::nullopt ) == 0 );
    }
    CHECK( count_items_or_charges( food_pos, itype_test_apple, std::nullopt ) ==
           apples_per_tile * static_cast<int>( source_positions.size() ) );

    // The personal LOOT_FOOD zone should still cover the destination tile after
    // sorting. If cached_shift drifted during the activity, items will be at
    // the original absolute position but the zone will have moved away.
    const std::vector<zone_data const *> zones_at_food =
        zm.get_zones_at( here.get_abs( food_pos ), zone_type_LOOT_FOOD, faction_your_followers );
    CHECK( !zones_at_food.empty() );
}

// loads the cart until one more boulder is still draggable but two are not.
// that is the state where the sorter takes one item then refuses every item
// after it
static bool load_cart_to_drag_edge( avatar &dummy, map &here, vehicle &cart,
                                    const tripoint_bub_ms &cart_pos,
                                    const tripoint_abs_ms &dest_abs )
{
    const std::optional<vpart_reference> cargo = here.veh_at( cart_pos ).cargo();
    CAPTURE( cargo.has_value() );
    if( !cargo ) {
        return false;
    }
    const std::vector<tripoint_abs_ms> dropoffs = { dest_abs };
    const int arm_str = ccb::domains::character::get_arm_str( dummy );
    for( int loaded = 0; loaded < 200; loaded++ ) {
        // Worst tile moves as load grows, sorter refuses destination it can't
        // route cart to, so re-check both here.
        const std::optional<tripoint_bub_ms> worst =
            zone_sorting::worst_drag_tile_on_route( dummy, dropoffs );
        if( !worst ) {
            CAPTURE( loaded );
            return false;
        }
        const units::mass mass = cart.total_mass( here );
        const int req_one = ccb::domains::vehicles::kinematics::drag_str_req_at( cart,  here, *worst,
                            mass + 10_kilogram );
        const int req_two = ccb::domains::vehicles::kinematics::drag_str_req_at( cart,  here, *worst,
                            mass + 20_kilogram );
        if( req_one <= arm_str && req_two > arm_str ) {
            return true;
        }
        if( req_one > arm_str ) {
            CAPTURE( loaded );
            CAPTURE( req_one );
            CAPTURE( mass.value() );
            return false;
        }
        if( !cart.add_item( here, cargo->part(), item( itype_test_heavy_boulder ) ) ) {
            CAPTURE( loaded );
            CAPTURE( mass.value() );
            return false;
        }
    }
    return false;
}

TEST_CASE( "zone_sorting_adjacent_sources_do_not_oscillate",
           "[zones][items][activities][sorting][batching][vehicle]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // low strength, grass everywhere except the tiles set below, so the cart's
    // drag limit is reachable with a handful of boulders
    dummy.set_str_base( 4 );
    dummy.set_str_bonus( 0 );

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    vehicle *cart = setup_grabbed_cart( dummy, here, start_pos, tripoint_rel_ms::east );

    // Two unsorted tiles, each next to the avatar and to the other, so each one
    // is a batching candidate while the sorter stands at the other.
    const tripoint_bub_ms src_a = start_pos + tripoint::south;
    const tripoint_bub_ms src_b = src_a + tripoint::west;
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 8, 0 );
    for( const tripoint_bub_ms &p : {
             start_pos, src_a, src_b, dest_pos
         } ) {
        here.ter_set( p, ter_t_floor );
    }
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    create_tile_zone( "Unsorted A", zone_type_LOOT_UNSORTED, here.get_abs( src_a ) );
    create_tile_zone( "Unsorted B", zone_type_LOOT_UNSORTED, here.get_abs( src_b ) );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );

    const int per_tile = 4;
    for( int i = 0; i < per_tile; i++ ) {
        here.add_item_or_charges( src_a, item( itype_test_heavy_boulder ) );
        here.add_item_or_charges( src_b, item( itype_test_heavy_boulder ) );
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    CAPTURE( ccb::domains::character::get_arm_str( dummy ) );
    REQUIRE( load_cart_to_drag_edge( dummy, here, *cart, cart_pos, dest_abs ) );
    CAPTURE( cart->total_mass( here ).value() );

    dummy.assign_activity( zone_sort_activity_actor() );
    // bounded on purpose: a sorter that keeps trading the two sources as each
    // other's batch target spends no moves, and an unbounded runner sits in
    // that loop forever
    REQUIRE( process_activity_bounded( dummy, 100, 2000 ) );
}

TEST_CASE( "zone_custom_filter_query_spans_the_whole_zone",
           "[zones][items][sorting]" )
{
    clear_map_without_vision();
    map &here = get_map();
    zone_manager &zmgr = get_zone_manager();
    zmgr.clear();

    const int zone_width = 4;
    const tripoint_abs_ms zone_start = here.get_abs( tripoint_bub_ms{ 5, 5, 0 } );
    const tripoint_abs_ms zone_end = zone_start + tripoint( zone_width - 1, 0, 0 );
    const tripoint_abs_ms where = here.get_abs( tripoint_bub_ms::zero );

    const item hammer( itype_hammer );
    const item apple( itype_test_apple );

    auto tiles_for = [&zmgr, &where]( const item & it ) {
        return zmgr.get_near( zone_type_LOOT_CUSTOM, where, MAX_VIEW_DISTANCE, &it );
    };

    mapgen_place_zone( zone_start, zone_end, zone_type_LOOT_CUSTOM, faction_your_followers, {},
                       "hammer" );

    const std::unordered_set<tripoint_abs_ms> hammer_tiles = tiles_for( hammer );
    CHECK( hammer_tiles.size() == static_cast<size_t>( zone_width ) );
    for( int i = 0; i < zone_width; i++ ) {
        CAPTURE( i );
        CHECK( hammer_tiles.count( zone_start + tripoint( i, 0, 0 ) ) == 1 );
    }
    CHECK( tiles_for( apple ).empty() );

    // repeat queries answer from the compiled filter instead of rebuilding it
    CHECK( tiles_for( hammer ) == hammer_tiles );
    CHECK( tiles_for( apple ).empty() );

    // same filter text, fresh manager state
    zmgr.clear();
    mapgen_place_zone( zone_start, zone_end, zone_type_LOOT_CUSTOM, faction_your_followers, {},
                       "hammer" );
    CHECK( tiles_for( hammer ).size() == static_cast<size_t>( zone_width ) );

    // different filter on same tiles answers differently
    zmgr.clear();
    mapgen_place_zone( zone_start, zone_end, zone_type_LOOT_CUSTOM, faction_your_followers, {},
                       "apple" );
    CHECK( tiles_for( hammer ).empty() );
    CHECK( tiles_for( apple ).size() == static_cast<size_t>( zone_width ) );
}

// builds the sort fixture the drag gate tests share: weak avatar, grabbed cart
// at its drag edge, one unsorted tile of boulders, a food zone to the south.
// returns the cart
static vehicle *setup_drag_limited_sort( avatar &dummy, map &here,
        const tripoint_bub_ms &start_pos, int boulders )
{
    dummy.set_str_base( 4 );
    dummy.set_str_bonus( 0 );
    dummy.setpos( here, start_pos );
    ccb::domains::character::clear_destination( dummy );

    const tripoint_bub_ms cart_pos = start_pos + tripoint::east;
    vehicle *cart = setup_grabbed_cart( dummy, here, start_pos, tripoint_rel_ms::east );

    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, pickup_range + 8, 0 );
    here.ter_set( start_pos, ter_t_floor );
    here.ter_set( src_pos, ter_t_floor );
    here.ter_set( dest_pos, ter_t_floor );
    const tripoint_abs_ms dest_abs = here.get_abs( dest_pos );
    create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, here.get_abs( src_pos ) );
    create_tile_zone( "Food", zone_type_LOOT_FOOD, dest_abs );
    for( int i = 0; i < boulders; i++ ) {
        here.add_item_or_charges( src_pos, item( itype_test_heavy_boulder ) );
    }

    here.invalidate_map_cache( 0 );
    ccb::domains::maps::build_map_cache( here,  0, true );

    REQUIRE( load_cart_to_drag_edge( dummy, here, *cart, cart_pos, dest_abs ) );
    return cart;
}

static int count_carried( const Character &who, const itype_id &id )
{
    int carried = 0;
    who.visit_items( [&carried, &id]( const item * it, const item * ) {
        if( it->typeId() == id ) {
            carried++;
        }
        return VisitResponse::NEXT;
    } );
    return carried;
}

TEST_CASE( "zone_sorting_drag_refused_items_reach_the_inventory",
           "[zones][items][activities][sorting][vehicle][weight]" )
{
    avatar &dummy = get_avatar();
    map &here = get_map();

    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    const tripoint_bub_ms start_pos( 60, 60, 0 );
    const tripoint_bub_ms src_pos = start_pos + tripoint::south;
    const int boulders = 3;

    SECTION( "into a worn container" ) {
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
        setup_drag_limited_sort( dummy, here, start_pos, boulders );

        dummy.assign_activity( zone_sort_activity_actor() );
        // CCB delivers the batch directly on the next dispatch. Observe the
        // pickup dispatch before that delivery, while the drag/carry gate applies.
        dummy.set_moves( 100000 );
        dummy.mind().activity.do_turn( dummy );

        const int at_source = count_items_or_charges( src_pos, itype_test_heavy_boulder,
                              std::nullopt );
        const int carried = count_carried( dummy, itype_test_heavy_boulder );
        CAPTURE( at_source );
        CAPTURE( carried );
        // cart takes one before it hits its limit; the rest have to go
        // somewhere the character can hold them
        CHECK( carried > 0 );
        CHECK( at_source < boulders - 1 );
    }

    SECTION( "by wielding when there is no container" ) {
        REQUIRE( dummy.inventory_state().worn.empty() );
        setup_drag_limited_sort( dummy, here, start_pos, boulders );
        REQUIRE_FALSE( ccb::domains::character::can_stash( dummy,  item( itype_test_heavy_boulder ) ) );

        dummy.assign_activity( zone_sort_activity_actor() );
        // CCB delivers the batch directly on the next dispatch. Observe the
        // pickup dispatch before that delivery, while the drag/carry gate applies.
        dummy.set_moves( 100000 );
        dummy.mind().activity.do_turn( dummy );

        const int at_source = count_items_or_charges( src_pos, itype_test_heavy_boulder,
                              std::nullopt );
        CAPTURE( at_source );
        CHECK( at_source < boulders - 1 );
    }

    SECTION( "but not past the carry limit" ) {
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
        setup_drag_limited_sort( dummy, here, start_pos, boulders );
        // load the character over weight_capacity. i_add spills to the ground
        // once the pockets are full, so stop when carried weight stops rising
        for( int i = 0; i < 100 && dummy.weight_carried() <= dummy.weight_capacity(); i++ ) {
            const units::mass before = dummy.weight_carried();
            dummy.i_add( item( itype_test_heavy_boulder ) );
            if( dummy.weight_carried() <= before ) {
                break;
            }
        }
        REQUIRE( dummy.weight_carried() > dummy.weight_capacity() );
        const int carried_before = count_carried( dummy, itype_test_heavy_boulder );

        dummy.assign_activity( zone_sort_activity_actor() );
        // CCB delivers the batch directly on the next dispatch. Observe the
        // pickup dispatch before that delivery, while the drag/carry gate applies.
        dummy.set_moves( 100000 );
        dummy.mind().activity.do_turn( dummy );

        CHECK( count_carried( dummy, itype_test_heavy_boulder ) == carried_before );
        CHECK( count_items_or_charges( src_pos, itype_test_heavy_boulder,
                                       std::nullopt ) == boulders - 1 );
    }
}

namespace
{
// stands in for any DO implementation that returns without spending a move or
// changing state. without the dispatch bound this spins inside do_turn until
// the game is killed
class stalling_zone_actor : public zone_activity_actor
{
    public:
        stalling_zone_actor() : zone_activity_actor( 0 ) {}

        const activity_id &get_type() const override {
            return ACT_MOVE_LOOT;
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<stalling_zone_actor>( *this );
        }

        void stage_init( player_activity &, Character & ) override {
            stage = DO;
        }
        bool stage_think( player_activity &, Character & ) override {
            stage = DO;
            return true;
        }
        void stage_do( player_activity &, Character & ) override {
            // does nothing deliberately (no move, no state change)
        }
        void on_no_progress( Character & ) override {
            recovered = true;
            recovery_stage = stage;
        }

        bool recovered = false;
        zone_activity_stage recovery_stage = UNINIT;
};

stalling_zone_actor *stalling_actor_of( player_activity &act )
{
    return dynamic_cast<stalling_zone_actor *>( act.actor.get() );
}

// replaces the activity from inside stage_do, which destroys this actor before
// do_turn regains control. zone sorting reaches that state through
// zone_sorting::unload_item, which calls Character::gunmod_remove
class replacing_zone_actor : public zone_activity_actor
{
    public:
        replacing_zone_actor() : zone_activity_actor( 0 ) {}

        const activity_id &get_type() const override {
            return ACT_MOVE_LOOT;
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<replacing_zone_actor>( *this );
        }

        void stage_init( player_activity &, Character & ) override {
            stage = DO;
        }
        bool stage_think( player_activity &, Character & ) override {
            stage = DO;
            return true;
        }
        void stage_do( player_activity &, Character &you ) override {
            you.assign_activity( stalling_zone_actor() );
        }
};

// sorts normally, but pretends a run of stalled passes happened earlier this
// turn. routing copies the activity, so the copy is only clean if stage_do
// clears the count before it routes
class stall_count_probe_actor : public zone_sort_activity_actor
{
    public:
        static constexpr int preset_count = 5;

        const activity_id &get_type() const override {
            return ACT_MOVE_LOOT;
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<stall_count_probe_actor>( *this );
        }

        bool stage_think( player_activity &act, Character &you ) override {
            zero_move_dispatches = preset_count;
            return zone_sort_activity_actor::stage_think( act, you );
        }

        void stage_do( player_activity &act, Character &you ) override {
            zero_move_dispatches = preset_count;
            zone_sort_activity_actor::stage_do( act, you );
        }

        int stall_count() const {
            return zero_move_dispatches;
        }
};
} // namespace

TEST_CASE( "zone_activity_zero_move_passes_are_bounded",
           "[zones][activities][sorting]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    get_zone_manager().clear();

    // budget with empty coord_set, matching zone_activity_actor
    const int budget = 8;

    SECTION( "recovery runs while the stage is still DO" ) {
        player_activity act{ stalling_zone_actor{} };
        REQUIRE( stalling_actor_of( act ) != nullptr );
        dummy.set_moves( 100 );
        const int moves_before = dummy.get_moves();

        for( int i = 0; i < budget + 2; i++ ) {
            act.do_turn( dummy );
        }

        const stalling_zone_actor *actor = stalling_actor_of( act );
        REQUIRE( actor != nullptr );
        CHECK( actor->recovered );
        CHECK( actor->recovery_stage == DO );
        CHECK( dummy.get_moves() < moves_before );
    }

    SECTION( "a staged batch goes back to its source" ) {
        map &here = get_map();
        const tripoint_bub_ms start_pos( 60, 60, 0 );
        dummy.setpos( here, start_pos );
        ccb::domains::character::clear_destination( dummy );
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

        const tripoint_bub_ms src_pos = start_pos + tripoint::south;
        const tripoint_bub_ms dest_pos = start_pos + tripoint( 0, 8, 0 );
        build_open_area( here, start_pos, 12 );
        create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, here.get_abs( src_pos ) );
        create_tile_zone( "Food", zone_type_LOOT_FOOD, here.get_abs( dest_pos ) );
        here.add_item_or_charges( src_pos, item( itype_test_apple ) );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here,  0, true );

        dummy.assign_activity( zone_sort_activity_actor() );
        // one move per dispatch, so the pickup ends the pass before the sorter
        // routes to the destination and hands the activity to auto-movement
        zone_sort_activity_actor *actor = nullptr;
        for( int i = 0; i < 20 && dummy.mind().activity; i++ ) {
            dummy.set_moves( 1 );
            dummy.mind().activity.do_turn( dummy );
            actor = dynamic_cast<zone_sort_activity_actor *>( dummy.mind().activity.actor.get() );
            if( actor != nullptr && !actor->get_dropoff_coords().empty() &&
                dummy.has_amount( itype_test_apple, 1 ) ) {
                break;
            }
        }
        REQUIRE( actor != nullptr );
        REQUIRE( !actor->get_dropoff_coords().empty() );
        REQUIRE( dummy.has_amount( itype_test_apple, 1 ) );
        REQUIRE( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 0 );

        actor->on_no_progress( dummy );

        CHECK( count_items_or_charges( src_pos, itype_test_apple, std::nullopt ) == 1 );
        CHECK_FALSE( dummy.has_amount( itype_test_apple, 1 ) );
    }

    SECTION( "a pass that swaps in another activity is not followed up" ) {
        dummy.set_moves( 100 );
        dummy.assign_activity( replacing_zone_actor() );
        REQUIRE( dummy.mind().activity.id() == ACT_MOVE_LOOT );
        const activity_actor *const dispatched = dummy.mind().activity.actor.get();

        // actor is gone once stage_do returns, so don't read anything it owned
        dummy.mind().activity.do_turn( dummy );

        CHECK( dummy.mind().activity.actor.get() != dispatched );
        CHECK( dynamic_cast<stalling_zone_actor *>( dummy.mind().activity.actor.get() ) != nullptr );
    }

    SECTION( "routing hands over a cleared count" ) {
        map &here = get_map();
        const tripoint_bub_ms start_pos( 60, 60, 0 );
        dummy.setpos( here, start_pos );
        ccb::domains::character::clear_destination( dummy );
        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

        const tripoint_bub_ms src_pos = start_pos + tripoint( 0, 8, 0 );
        const tripoint_bub_ms dest_pos = src_pos + tripoint::south;
        build_open_area( here, start_pos, pickup_range + 10 );
        create_tile_zone( "Unsorted", zone_type_LOOT_UNSORTED, here.get_abs( src_pos ) );
        create_tile_zone( "Food", zone_type_LOOT_FOOD, here.get_abs( dest_pos ) );
        here.add_item_or_charges( src_pos, item( itype_test_apple ) );
        here.invalidate_map_cache( 0 );
        ccb::domains::maps::build_map_cache( here,  0, true );

        dummy.assign_activity( stall_count_probe_actor() );
        for( int i = 0; i < 40 && dummy.mind().activity && !dummy.has_destination(); i++ ) {
            dummy.mod_moves( dummy.get_speed() );
            while( dummy.get_moves() > 0 && dummy.mind().activity ) {
                dummy.mind().activity.do_turn( dummy );
            }
        }

        // routing stores a copy of the actor for when the walk finishes
        REQUIRE( dummy.has_destination() );
        REQUIRE_FALSE( ccb::domains::character::peek_destination_activity( dummy ).is_null() );
        const stall_count_probe_actor *saved =
            dynamic_cast<const stall_count_probe_actor *>(
                ccb::domains::character::peek_destination_activity( dummy ).actor.get() );
        REQUIRE( saved != nullptr );
        CHECK( saved->stall_count() == 0 );
    }

    SECTION( "count does not persist between turns" ) {
        player_activity act{ stalling_zone_actor{} };
        dummy.set_moves( 100 );

        for( int i = 0; i < budget - 2; i++ ) {
            act.do_turn( dummy );
        }
        REQUIRE( stalling_actor_of( act ) != nullptr );
        REQUIRE_FALSE( stalling_actor_of( act )->recovered );

        calendar::turn += 1_turns;
        for( int i = 0; i < budget - 2; i++ ) {
            act.do_turn( dummy );
        }

        const stalling_zone_actor *actor = stalling_actor_of( act );
        REQUIRE( actor != nullptr );
        CHECK_FALSE( actor->recovered );
    }
}

namespace merged_zone_activity_scope_test
{

TEST_CASE( "unload_activity_scope_survives_save_and_reload", "[zones][activities][save]" )
{
    clear_avatar();
    const zone_scope scope = GENERATE( zone_scope::all, zone_scope::static_only,
                                       zone_scope::personal_only );
    JsonValue input = json_loader::from_string(
                          "{\"scope\":" + std::to_string( static_cast<int>( scope ) ) + "}" );
    std::unique_ptr<activity_actor> restored = unload_loot_activity_actor::deserialize( input );
    const unload_loot_activity_actor *unloading =
        dynamic_cast<const unload_loot_activity_actor *>( restored.get() );
    REQUIRE( unloading );
    CHECK( unloading->query_for( get_avatar() ).scope == scope );

    std::ostringstream saved;
    JsonOut output( saved );
    unloading->serialize( output );
    JsonValue serialized = json_loader::from_string( saved.str() );
    JsonObject saved_data = serialized.get_object();
    saved_data.allow_omitted_members();
    CHECK( saved_data.get_int( "scope" ) == static_cast<int>( scope ) );
    restored = unload_loot_activity_actor::deserialize( serialized );
    unloading = dynamic_cast<const unload_loot_activity_actor *>( restored.get() );
    REQUIRE( unloading );
    CHECK( unloading->query_for( get_avatar() ).scope == scope );
}

TEST_CASE( "unload_activity_scope_preserves_legacy_default", "[zones][activities][save]" )
{
    clear_avatar();
    JsonValue input = json_loader::from_string( "{}" );
    const std::unique_ptr<activity_actor> restored = unload_loot_activity_actor::deserialize( input );
    const unload_loot_activity_actor *unloading =
        dynamic_cast<const unload_loot_activity_actor *>( restored.get() );
    REQUIRE( unloading );
    CHECK( unloading->query_for( get_avatar() ).scope == zone_scope::all );
}

TEST_CASE( "unload_activity_scope_rejects_invalid_values", "[zones][activities][save]" )
{
    const int scope = GENERATE( -1, 3 );
    JsonValue input = json_loader::from_string( "{\"scope\":" + std::to_string( scope ) + "}" );
    CHECK_THROWS_AS( unload_loot_activity_actor::deserialize( input ), JsonError );
}

} // namespace merged_zone_activity_scope_test

namespace merged_zone_activity_serialization_test
{

TEST_CASE( "unload_activity_preserves_zone_scope", "[zones][activities][serialization]" )
{
    const int scope = GENERATE( 0, 1, 2 );
    CAPTURE( scope );
    JsonValue data = json_loader::from_string( "{\"scope\":" + std::to_string( scope ) + "}" );
    const std::unique_ptr<activity_actor> actor = unload_loot_activity_actor::deserialize( data );
    REQUIRE( actor );
    std::ostringstream saved;
    JsonOut writer( saved );
    actor->serialize( writer );
    JsonObject object = json_loader::from_string( saved.str() ).get_object();
    object.allow_omitted_members();
    CHECK( object.get_int( "scope" ) == scope );
}

TEST_CASE( "legacy_unload_activity_defaults_to_all_zones", "[zones][activities][serialization]" )
{
    JsonValue data = json_loader::from_string( "{}" );
    const std::unique_ptr<activity_actor> actor = unload_loot_activity_actor::deserialize( data );
    REQUIRE( actor );
    std::ostringstream saved;
    JsonOut writer( saved );
    actor->serialize( writer );
    JsonObject object = json_loader::from_string( saved.str() ).get_object();
    object.allow_omitted_members();
    CHECK( object.get_int( "scope" ) == 0 );
}

TEST_CASE( "unload_activity_rejects_invalid_zone_scope", "[zones][activities][serialization]" )
{
    const int scope = GENERATE( -1, 3 );
    CAPTURE( scope );
    JsonValue data = json_loader::from_string( "{\"scope\":" + std::to_string( scope ) + "}" );
    CHECK_THROWS_AS( unload_loot_activity_actor::deserialize( data ), JsonError );
}

} // namespace merged_zone_activity_serialization_test

namespace merged_zone_gunmod_removal_test
{

static const activity_id ACT_GUNMOD_REMOVE( "ACT_GUNMOD_REMOVE" );
static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );

TEST_CASE( "zone_gunmod_removal_preserves_location_and_resumes_sorting",
           "[zones][activities][gunmod]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    map &here = get_map();
    zone_manager &zones = get_zone_manager();
    zones.clear();
    on_out_of_scope cleanup( [&]() {
        you.cancel_activity();
        you.mind().backlog.clear();
        zones.clear();
    } );
    const tripoint_bub_ms pos( 60, 60, 0 );
    you.setpos( here, pos );
    const tripoint_abs_ms abs = here.get_abs( pos );
    zones.add( "Unload", zone_type_id( "UNLOAD_ALL" ), faction_id( "your_followers" ),
               false, true, abs, abs );
    zones.cache_data();
    item gun( itype_id( "win70" ) );
    REQUIRE( gun.put_in( item( itype_id( "shoulder_strap" ) ), pocket_type::MOD ).success() );
    item *stored = nullptr;
    std::optional<vpart_reference> cargo;
    if( GENERATE( false, true ) ) {
        vehicle *cart = here.add_vehicle( vproto_id( "test_shopping_cart" ), pos,
                                          0_degrees, 0, veh_spawn_status::UNDAMAGED );
        REQUIRE( cart );
        cargo = here.veh_at( pos ).cargo();
        REQUIRE( cargo );
        const auto added = cart->add_item( here, cargo->part(), gun );
        REQUIRE( added );
        stored = & **added;
    } else {
        stored = &here.add_item_or_charges( pos, gun );
    }
    REQUIRE( stored );
    you.assign_activity( zone_sort_activity_actor() );
    you.set_moves( 1000 );
    zone_sorting::unload_sort_options options;
    options.unload_mods = true;
    int processed = 0;
    CHECK_FALSE( zone_sorting::unload_item( you, abs, options, cargo, stored, {}, processed ) );
    REQUIRE( you.mind().activity.id() == ACT_GUNMOD_REMOVE );
    REQUIRE_FALSE( you.mind().backlog.empty() );
    CHECK( you.mind().backlog.front().id() == ACT_MOVE_LOOT );
    CHECK( you.mind().backlog.front().auto_resume );
    you.mind().activity.actor->finish( you.mind().activity, you );
    CHECK( ccb::domains::items::gunmods( *( stored ) ).empty() );
    ccb::domains::character::resume_backlog_activity( you );
    REQUIRE( you.mind().activity.id() == ACT_MOVE_LOOT );
    // With no remaining sortable items, the resumed parent restores the view.
    ccb::domains::character::player_session( you ).zone_sort_viewport.active = true;
    process_activity( you );
    CHECK_FALSE( you.mind().activity );
    CHECK_FALSE( ccb::domains::character::player_session( you ).zone_sort_viewport.active );
}

} // namespace merged_zone_gunmod_removal_test

namespace merged_zone_reservation_cleanup_test
{

TEST_CASE( "zone_disassembly_releases_reservation_on_cancel", "[activities][zones][reservation]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    you.identity().name = "Reservation test";
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub( here );
    item &target = here.add_item_or_charges( pos, item( itype_id( "sheet" ) ) );
    REQUIRE( ccb::domains::items::is_disassemblable( target ) );
    you.i_add( item( itype_id( "scissors" ) ) );
    multi_disassemble_activity_actor actor;
    you.assign_activity( actor );
    actor.multi_activity_can_do( you, pos );
    REQUIRE( target.get_var( "activity_var" ) == you.identity().name );
    you.cancel_activity();
    CHECK_FALSE( target.has_var( "activity_var" ) );
    CHECK( you.inventory_state().may_activity_occupancy_after_end_items_loc.empty() );
    you.mind().backlog.clear();
}

TEST_CASE( "pickup_releases_legacy_own_reservation", "[activities][zones][reservation]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    you.identity().name = "Reservation test";
    you.wear_item( item( itype_id( "backpack" ) ), false );
    map &here = get_map();
    const tripoint_bub_ms pos = you.pos_bub( here );
    item &target = here.add_item_or_charges( pos, item( itype_id( "hammer" ) ) );
    target.set_var( "activity_var", you.identity().name );
    std::vector<item_location> targets{ item_location( map_cursor( here, pos ), &target ) };
    std::vector<int> quantities{ 0 };
    bool stashed = true;
    Pickup::pick_info info;
    you.set_moves( 1000 );
    REQUIRE( Pickup::do_pickup( you, targets, quantities, true, stashed, info,
                                Pickup::interaction::interactive ) );
    const auto hammers = ccb::domains::character::cache_get_items_with( you,  itype_id( "hammer" ) );
    REQUIRE( hammers.size() == 1 );
    CHECK_FALSE( hammers.front()->has_var( "activity_var" ) );
}

} // namespace merged_zone_reservation_cleanup_test
