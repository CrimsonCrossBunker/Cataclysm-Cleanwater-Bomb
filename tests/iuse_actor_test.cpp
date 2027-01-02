#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "avatar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/iuse/iuse_actor_transform_tools.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/omdata_oter.h"
#include "sim/world/world_runtime.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/map/trap.h"
#include "domains/items/material.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

static const ammotype ammo_battery( "battery" );

static const itype_id itype_acidchitin_harness_dog( "acidchitin_harness_dog" );
static const itype_id itype_backpack_hiking( "backpack_hiking" );
static const itype_id itype_blanket( "blanket" );
static const itype_id itype_bot_manhack( "bot_manhack" );
static const itype_id itype_boxpack( "boxpack" );
static const itype_id itype_bunker_coat( "bunker_coat" );
static const itype_id itype_bunker_pants( "bunker_pants" );
static const itype_id itype_burette( "burette" );
static const itype_id itype_camera( "camera" );
static const itype_id itype_case_violin( "case_violin" );
static const itype_id itype_cell_phone( "cell_phone" );
static const itype_id itype_chitin_harness_dog( "chitin_harness_dog" );
static const itype_id itype_down_mattress( "down_mattress" );
static const itype_id itype_dress_wedding( "dress_wedding" );
static const itype_id itype_eink_tablet_pc( "eink_tablet_pc" );
static const itype_id itype_flashlight( "flashlight" );
static const itype_id itype_kevlar_harness( "kevlar_harness" );
static const itype_id itype_knife_huge( "knife_huge" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_leather_harness_dog( "leather_harness_dog" );
static const itype_id itype_leatherbone_harness_dog( "leatherbone_harness_dog" );
static const itype_id itype_log( "log" );
static const itype_id itype_medium_battery_cell( "medium_battery_cell" );
static const itype_id itype_peacoat( "peacoat" );
static const itype_id itype_plastic_boat_hull( "plastic_boat_hull" );
static const itype_id itype_radio( "radio" );
static const itype_id itype_rubber_harness_dog( "rubber_harness_dog" );
static const itype_id itype_stick( "stick" );
static const itype_id itype_stick_long( "stick_long" );
static const itype_id itype_tazer( "tazer" );
static const itype_id itype_test_transform_baton( "test_transform_baton" );
static const itype_id itype_test_transform_baton_long( "test_transform_baton_long" );
static const itype_id itype_test_transform_long_pack( "test_transform_long_pack" );
static const itype_id itype_test_transform_short_vest( "test_transform_short_vest" );
static const itype_id itype_test_transform_timed_baton( "test_transform_timed_baton" );
static const itype_id itype_touring_suit( "touring_suit" );
static const itype_id itype_under_armor( "under_armor" );
static const itype_id itype_voltmeter( "voltmeter" );
static const itype_id itype_wetsuit( "wetsuit" );
static const itype_id itype_wetsuit_booties( "wetsuit_booties" );
static const itype_id itype_wetsuit_gloves( "wetsuit_gloves" );
static const itype_id itype_wetsuit_hood( "wetsuit_hood" );
static const itype_id itype_wetsuit_spring( "wetsuit_spring" );

static const mtype_id mon_manhack( "mon_manhack" );

static monster *find_adjacent_monster( const tripoint_bub_ms &pos )
{
    tripoint_bub_ms target = pos;
    creature_tracker &creatures = get_creature_tracker();
    for( target.x() = pos.x() - 1; target.x() <= pos.x() + 1; target.x()++ ) {
        for( target.y() = pos.y() - 1; target.y() <= pos.y() + 1; target.y()++ ) {
            if( target == pos ) {
                continue;
            }
            if( monster *const candidate = creatures.creature_at<monster>( target ) ) {
                return candidate;
            }
        }
    }
    return nullptr;
}

TEST_CASE( "manhack", "[iuse_actor][manhack]" )
{
    clear_avatar();
    Character &player_character = get_avatar();
    clear_map_without_vision();

    g->clear_zombies();
    item_location test_item = player_character.i_add( item( itype_bot_manhack, calendar::turn_zero,
                              item::default_charges_tag{} ) );

    REQUIRE( player_character.has_item( *test_item ) );

    monster *new_manhack = find_adjacent_monster( player_character.pos_bub() );
    REQUIRE( new_manhack == nullptr );

    player_character.invoke_item( &*test_item );

    REQUIRE( !player_character.has_item_with( []( const item & it ) {
        return it.typeId() == itype_bot_manhack;
    } ) );

    new_manhack = find_adjacent_monster( player_character.pos_bub() );
    REQUIRE( new_manhack != nullptr );
    REQUIRE( new_manhack->type->id == mon_manhack );
    g->clear_zombies();
}

TEST_CASE( "tool_transform_when_activated", "[iuse][tool][transform]" )
{
    Character *dummy = &get_avatar();
    clear_avatar();

    GIVEN( "flashlight with a charged battery installed" ) {
        item flashlight( itype_flashlight );
        item bat_cell( itype_medium_battery_cell );
        REQUIRE( ccb::domains::items::can_reload_with( flashlight,  item( itype_medium_battery_cell ), true ) );

        // Charge the battery
        const int bat_charges = ccb::domains::items::ammo_capacity( bat_cell,  ammo_battery );
        bat_cell.ammo_set( bat_cell.ammo_default(), bat_charges );
        REQUIRE( bat_cell.ammo_remaining( ) == bat_charges );

        // Put battery in flashlight
        REQUIRE( ccb::domains::items::has_pocket_type( flashlight,  pocket_type::MAGAZINE_WELL ) );
        ret_val<void> result = flashlight.put_in( bat_cell, pocket_type::MAGAZINE_WELL );
        REQUIRE( result.success() );
        REQUIRE( ccb::domains::items::magazine_current( flashlight ) );

        WHEN( "flashlight is turned on" ) {
            // Activation occurs via the iuse_transform actor
            const use_function *use = flashlight.type->get_use( "transform" );
            REQUIRE( use != nullptr );
            const iuse_transform *actor = dynamic_cast<const iuse_transform *>( use->get_actor_ptr() );
            actor->use( dummy, flashlight, &get_map(), dummy->pos_bub() );

            THEN( "it becomes active" ) {
                CHECK( flashlight.active );
            }
            THEN( "the battery remains installed" ) {
                CHECK( ccb::domains::items::magazine_current( flashlight ) );
            }
            THEN( "name indicates (on) status" ) {
                CHECK( flashlight.tname() == "flashlight (on)" );
            }
        }
    }
}

TEST_CASE( "transform_blocked_when_result_too_long_for_parent_pocket",
           "[iuse_actor][transform][pocket]" )
{
    Character &dummy = get_avatar();
    clear_avatar();

    // Vest has a single 30 cm pocket; the test baton extends from 24 cm to 60 cm.
    item baton( itype_test_transform_baton );
    REQUIRE( baton.length() <= 30_cm );
    REQUIRE( item( itype_test_transform_baton_long ).length() > 30_cm );

    GIVEN( "a baton stashed in a pocket too small for the extended form" ) {
        item vest( itype_test_transform_short_vest );
        REQUIRE( vest.put_in( baton, pocket_type::CONTAINER ).success() );
        auto vest_iter = dummy.wear_item( vest, false, false );
        REQUIRE( vest_iter.has_value() );
        item &worn_vest = **vest_iter;
        item &stashed_baton = worn_vest.only_item();
        REQUIRE( dummy.has_item( stashed_baton ) );

        const use_function *use = stashed_baton.type->get_use( "transform" );
        REQUIRE( use != nullptr );
        const iuse_transform *actor = dynamic_cast<const iuse_transform *>
                                      ( use->get_actor_ptr() );
        REQUIRE( actor != nullptr );

        WHEN( "checking if the transform can be invoked" ) {
            ret_val<void> can = actor->can_use( dummy, stashed_baton, &get_map(),
                                                dummy.pos_bub() );
            THEN( "the transform is rejected" ) {
                CHECK_FALSE( can.success() );
            }
        }

        WHEN( "the player tries to invoke the transform" ) {
            dummy.invoke_item( &stashed_baton );
            THEN( "the baton is not transformed" ) {
                CHECK( stashed_baton.typeId() == itype_test_transform_baton );
                CHECK( worn_vest.only_item().typeId() == itype_test_transform_baton );
            }
        }
    }

    GIVEN( "a baton stashed in a pocket large enough for the extended form" ) {
        item bag( itype_test_transform_long_pack );
        REQUIRE( bag.put_in( baton, pocket_type::CONTAINER ).success() );
        auto bag_iter = dummy.wear_item( bag, false, false );
        REQUIRE( bag_iter.has_value() );
        item &worn_bag = **bag_iter;
        item &stashed_baton = worn_bag.only_item();
        REQUIRE( dummy.has_item( stashed_baton ) );

        const use_function *use = stashed_baton.type->get_use( "transform" );
        REQUIRE( use != nullptr );
        const iuse_transform *actor = dynamic_cast<const iuse_transform *>
                                      ( use->get_actor_ptr() );
        REQUIRE( actor != nullptr );

        WHEN( "checking if the transform can be invoked" ) {
            ret_val<void> can = actor->can_use( dummy, stashed_baton, &get_map(),
                                                dummy.pos_bub() );
            THEN( "the transform is allowed" ) {
                CHECK( can.success() );
            }
        }
    }
}

TEST_CASE( "timed_transform_spills_oversize_result_out_of_parent_pocket",
           "[iuse_actor][transform][pocket]" )
{
    clear_map();
    Character &dummy = get_avatar();
    clear_avatar();

    GIVEN( "a timed-transform baton stashed in a pocket too small for the result" ) {
        item vest( itype_test_transform_short_vest );
        REQUIRE( vest.put_in( item( itype_test_transform_timed_baton ),
                              pocket_type::CONTAINER ).success() );
        auto vest_iter = dummy.wear_item( vest, false, false );
        REQUIRE( vest_iter.has_value() );
        item &worn_vest = **vest_iter;
        item &stashed_baton = worn_vest.only_item();
        REQUIRE( dummy.has_item( stashed_baton ) );

        WHEN( "the countdown fires and the inventory is reconciled" ) {
            stashed_baton.active = true;
            stashed_baton.countdown_point = calendar::turn - 1_seconds;
            ccb::domains::items::process( stashed_baton,  get_map(), &dummy, dummy.pos_bub() );
            ccb::domains::character::drop_invalid_inventory( dummy );
            THEN( "the extended baton has spilled out onto the ground" ) {
                CHECK( ccb::domains::items::empty_container( worn_vest ) );
                bool spilled_to_ground = false;
                for( const item &i : get_map().i_at( dummy.pos_bub() ) ) {
                    if( i.typeId() == itype_test_transform_baton_long ) {
                        spilled_to_ground = true;
                        break;
                    }
                }
                CHECK( spilled_to_ground );
            }
        }
    }

    GIVEN( "a timed-transform baton stashed in a pocket large enough for the result" ) {
        item bag( itype_test_transform_long_pack );
        REQUIRE( bag.put_in( item( itype_test_transform_timed_baton ),
                             pocket_type::CONTAINER ).success() );
        auto bag_iter = dummy.wear_item( bag, false, false );
        REQUIRE( bag_iter.has_value() );
        item &worn_bag = **bag_iter;
        item &stashed_baton = worn_bag.only_item();
        REQUIRE( dummy.has_item( stashed_baton ) );

        WHEN( "the countdown fires and the inventory is reconciled" ) {
            stashed_baton.active = true;
            stashed_baton.countdown_point = calendar::turn - 1_seconds;
            ccb::domains::items::process( stashed_baton,  get_map(), &dummy, dummy.pos_bub() );
            ccb::domains::character::drop_invalid_inventory( dummy );
            THEN( "the extended baton stays in the pocket" ) {
                REQUIRE_FALSE( ccb::domains::items::empty_container( worn_bag ) );
                CHECK( worn_bag.only_item().typeId() == itype_test_transform_baton_long );
            }
        }
    }
}

static void cut_up_yields( const itype_id &target )
{
    map &here = get_map();
    Character &guy = get_avatar();
    clear_avatar();
    // Nominal dex to avoid yield penalty.
    guy.set_dex_base( 12 );
    //guy.set_skill_level( skill_id( "fabrication" ), 10 );
    here.i_at( guy.pos_bub() ).clear();

    CAPTURE( target.c_str() );
    salvage_actor test_actor;
    item cut_up_target( target );
    item tool( itype_knife_huge );
    const std::map<material_id, int> &target_materials = cut_up_target.made_of();
    const float mat_total = cut_up_target.type->mat_portion_total == 0 ? 1 :
                            cut_up_target.type->mat_portion_total;
    units::mass smallest_yield_mass = units::mass::max();
    for( const auto &mater : target_materials ) {
        if( const std::optional<itype_id> item_id = mater.first->salvaged_into() ) {
            units::mass portioned_weight = item_id->obj().weight * ( mater.second / mat_total );
            smallest_yield_mass = std::min( smallest_yield_mass, portioned_weight );
        }
    }
    REQUIRE( smallest_yield_mass != units::mass::max() );

    units::mass cut_up_target_mass = cut_up_target.weight();
    item &spawned_item = here.add_item_or_charges( guy.pos_bub(), cut_up_target );
    item_location item_loc( map_cursor( here, guy.pos_abs() ), &spawned_item );

    REQUIRE( smallest_yield_mass <= cut_up_target_mass );

    test_actor.try_to_cut_up( guy, tool, item_loc );

    map_stack salvaged_items = here.i_at( guy.pos_bub() );
    units::mass salvaged_mass = 0_gram;
    for( const item &salvage : salvaged_items ) {
        salvaged_mass += salvage.weight();
    }
    CHECK( salvaged_mass <= cut_up_target_mass );
}

TEST_CASE( "cut_up_yields" )
{
    cut_up_yields( itype_blanket );
    cut_up_yields( itype_backpack_hiking );
    cut_up_yields( itype_boxpack );
    cut_up_yields( itype_case_violin );
    cut_up_yields( itype_down_mattress );
    cut_up_yields( itype_plastic_boat_hull );
    cut_up_yields( itype_bunker_coat );
    cut_up_yields( itype_bunker_pants );
    cut_up_yields( itype_kevlar_harness );
    cut_up_yields( itype_touring_suit );
    cut_up_yields( itype_dress_wedding );
    cut_up_yields( itype_wetsuit );
    cut_up_yields( itype_wetsuit_booties );
    cut_up_yields( itype_wetsuit_hood );
    cut_up_yields( itype_wetsuit_spring );
    cut_up_yields( itype_wetsuit_gloves );
    cut_up_yields( itype_peacoat );
    cut_up_yields( itype_log );
    cut_up_yields( itype_stick );
    cut_up_yields( itype_stick_long );
    cut_up_yields( itype_tazer );
    cut_up_yields( itype_laptop );
    cut_up_yields( itype_voltmeter );
    cut_up_yields( itype_burette );
    cut_up_yields( itype_eink_tablet_pc );
    cut_up_yields( itype_camera );
    cut_up_yields( itype_cell_phone );
    cut_up_yields( itype_laptop );
    cut_up_yields( itype_radio );
    cut_up_yields( itype_under_armor );
    cut_up_yields( itype_acidchitin_harness_dog );
    cut_up_yields( itype_chitin_harness_dog );
    cut_up_yields( itype_leather_harness_dog );
    cut_up_yields( itype_leatherbone_harness_dog );
    cut_up_yields( itype_kevlar_harness );
    cut_up_yields( itype_rubber_harness_dog );
}

TEST_CASE( "reveal_map_actor_marks_used_only_when_target_exists_in_range", "[iuse][overmap]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    REQUIRE( you.world() != nullptr );
    REQUIRE( you.world()->overmaps() != nullptr );
    overmapbuffer &omb = *you.world()->overmaps();

    const tripoint_abs_omt center = you.pos_abs_omt();
    point_abs_om om_pos;
    point_om_omt local_omt;
    std::tie( om_pos, local_omt ) = project_remain<coords::om>( center.xy() );
    city_reference nearest = omb.closest_city( project_to<coords::sm>( center ) );
    bool added_temp_city = false;
    overmap &cur_om = omb.get( om_pos );
    if( nearest.city == nullptr ) {
        cur_om.cities.emplace_back( "Reveal map test", local_omt, 4 );
        added_temp_city = true;
        nearest = omb.closest_city( project_to<coords::sm>( center ) );
    }
    REQUIRE( nearest.city != nullptr );
    const tripoint_abs_omt city_omt = project_to<coords::omt>( nearest.abs_sm_pos );

    item map_item( itype_id( "roadmap" ) );
    map_item.set_var( "spawn_location", project_to<coords::ms>( city_omt ) );

    SECTION( "missing target in range stays unused" ) {
        reveal_map_actor actor;
        actor.radius = 2;
        actor.omt_types = { { "nonexistent_special_terrain_xyz", ot_match_type::contains } };
        CHECK_FALSE( actor.use( &you, map_item, &get_map(), you.pos_bub() ).has_value() );
        CHECK_FALSE( ccb::domains::items::already_used_by_player( map_item, you ) );
    }

    SECTION( "already revealed matching target marks used" ) {
        reveal_map_actor actor;
        actor.radius = 2;
        const std::string target_id = omb.ter_existing( city_omt ).id().str();
        actor.omt_types = { { target_id, ot_match_type::exact } };
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            for( const tripoint_abs_omt &place :
                 omb.find_all( tripoint_abs_omt( city_omt.xy(), z ), target_id, actor.radius, false,
                               ot_match_type::exact ) ) {
                omb.reveal( place, 0 );
            }
        }
        const std::optional<int> result = actor.use( &you, map_item, &get_map(), you.pos_bub() );
        REQUIRE( result.has_value() );
        CHECK( *result == 0 );
        CHECK( you.progression().map_revealed_omts.empty() );
        CHECK( ccb::domains::items::already_used_by_player( map_item, you ) );
    }

    if( added_temp_city ) {
        cur_om.cities.pop_back();
    }
}

TEST_CASE( "grenade_countdown_uses_active_world_turn", "[iuse_actor][grenade][transform]" )
{
    clear_map();
    Character &you = get_avatar();
    clear_avatar();
    map &here = get_map();
    ccb::sim::WorldRuntime *const world = you.world();
    REQUIRE( world != nullptr );

    const time_point saved_turn = calendar::now( world );
    const time_point active_turn = std::max( saved_turn, calendar::turn_zero + 1_hours );
    calendar::set_now( *world, active_turn );
    const on_out_of_scope restore_turn( [&]() {
        calendar::set_now( *world, saved_turn );
    } );

    SECTION( "pulling pin on wielded grenade starts 5s countdown from current turn" ) {
        item grenade( itype_id( "grenade" ), active_turn, -1, world );
        REQUIRE( you.wield( grenade ) );
        item_location held = you.get_wielded_item();
        REQUIRE( held );

        const use_function *use = held->type->get_use( "transform" );
        REQUIRE( use != nullptr );
        REQUIRE( use->call( &you, *held, &here, you.pos_bub() ).has_value() );
        REQUIRE( held->typeId() == itype_id( "grenade_act" ) );
        CHECK( held->active );
        CHECK( held->countdown_point == active_turn + 5_seconds );

        CHECK_FALSE( ccb::domains::items::process( *held, here, &you, you.pos_bub() ) );
        calendar::set_now( *world, active_turn + 4_seconds );
        CHECK_FALSE( ccb::domains::items::process( *held, here, &you, you.pos_bub() ) );
        CHECK( held->typeId() == itype_id( "grenade_act" ) );
    }

    SECTION( "incendiary grenade added into fire starts 5s countdown from current turn" ) {
        const tripoint_bub_ms fire_pos = you.pos_bub() + tripoint::east;
        here.add_field( fire_pos, field_type_id( "fd_fire" ), 1 );
        item &placed = here.add_item( fire_pos, item( itype_id( "grenade_inc" ), active_turn, -1,
                                      world ) );
        REQUIRE( placed.typeId() == itype_id( "grenade_inc_act" ) );
        CHECK( placed.active );
        CHECK( placed.countdown_point == active_turn + 5_seconds );
    }

    SECTION( "boobytrap spawns active grenade with 5s countdown from current turn" ) {
        const tripoint_bub_ms trap_pos = you.pos_bub() + tripoint::west;
        REQUIRE( trapfunc::boobytrap( here, trap_pos, &you, nullptr ) );
        REQUIRE_FALSE( here.i_at( trap_pos ).empty() );
        const item &spawned = here.i_at( trap_pos ).only_item();
        REQUIRE( spawned.typeId() == itype_id( "grenade_act" ) );
        CHECK( spawned.active );
        CHECK( spawned.countdown_point == active_turn + 5_seconds );
    }
}
