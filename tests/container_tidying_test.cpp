#include <algorithm>
#include <filesystem>
#include <fstream>

#include "avatar.h"
#include "calendar.h"
#include "cata_catch.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_components.h"
#include "domains/character/character.h"
#include "domains/items/inventory.h"
#include "domains/items/container_tidying.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

using ccb::domains::items::tidy_scope;
using ccb::domains::items::tidy_settings;
using ccb::domains::items::tidy_preferences;

namespace
{
const itype_id itype_water_clean( "water_clean" );
const itype_id itype_water_unclean( "water" );
const itype_id itype_bottle_plastic( "bottle_plastic" );
const itype_id itype_bottle_small( "bottle_plastic_small" );
const itype_id itype_jug_plastic( "jug_plastic" );
const itype_id itype_canteen( "canteen" );
const itype_id itype_test_can_drink( "test_can_drink" );
const itype_id itype_bag_plastic( "bag_plastic" );
const itype_id itype_aspirin( "aspirin" );
const itype_id itype_ibuprofen( "ibuprofen" );
const itype_id itype_pill_bottle( "bottle_plastic_pill_painkiller" );

int liquid_capacity( const itype_id &container )
{
    item probe( container, calendar::turn_zero );
    constexpr int sample = 100000;
    return ccb::domains::items::fill_with( probe,
                                           item( itype_water_clean, calendar::turn_zero, sample ), sample );
}

item filled( const itype_id &container, const itype_id &liquid, int charges )
{
    item result( container, calendar::turn_zero );
    REQUIRE( ccb::domains::items::fill_with( result,
             item( liquid, calendar::turn_zero, charges ), charges ) == charges );
    return result;
}

int carried_charges( Character &who, const itype_id &type )
{
    int total = 0;
    who.visit_items( [&]( item * it, item * ) {
        if( it->typeId() == type && it->count_by_charges() ) {
            total += it->charges;
        }
        return VisitResponse::NEXT;
    } );
    return total;
}

void prepare_avatar()
{
    clear_avatar();
    get_avatar().inventory_state().inv->clear();
    get_avatar().inventory_state().worn.worn_items().clear();
}

void give_to_inventory( Character &who, item it )
{
    who.inventory_state().inv->add_item( std::move( it ) );
}

int mixed_containers( Character &who, const itype_id &container,
                      const itype_id &first, const itype_id &second )
{
    int mixed = 0;
    who.visit_items( [&]( item * it, item * ) {
        if( it->typeId() != container ) {
            return VisitResponse::NEXT;
        }
        bool has_first = false;
        bool has_second = false;
        for( item_pocket *pocket : it->get_contents().get_container_pockets() ) {
            for( const item &stack : pocket->edit_contents() ) {
                has_first = has_first || stack.typeId() == first;
                has_second = has_second || stack.typeId() == second;
            }
        }
        mixed += has_first && has_second ? 1 : 0;
        return VisitResponse::NEXT;
    } );
    return mixed;
}

} // namespace

TEST_CASE( "container_tidying_merges_identical_filled_bottles", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int capacity = liquid_capacity( itype_jug_plastic );
    REQUIRE( capacity > 8 );
    const int quarter = capacity / 4;
    const int half = capacity - 2 * quarter;
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, quarter ) );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, quarter ) );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, half ) );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, {} );
    CHECK( report.transferred == 2 * quarter );
    CHECK( report.emptied_containers == 2 );
    CHECK( report.moves_spent > 0 );
    CHECK( carried_charges( who, itype_water_clean ) == capacity );
}

TEST_CASE( "container_tidying_does_not_mix_different_contents", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int capacity = liquid_capacity( itype_jug_plastic );
    REQUIRE( capacity > 10 );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, capacity / 2 ) );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_unclean, capacity / 2 ) );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, {} );
    CHECK( report.transferred == 0 );
    CHECK( carried_charges( who, itype_water_clean ) == capacity / 2 );
    CHECK( carried_charges( who, itype_water_unclean ) == capacity / 2 );
}

TEST_CASE( "container_tidying_prefers_configured_target_container", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int target_capacity = liquid_capacity( itype_bottle_plastic );
    REQUIRE( target_capacity > 0 );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, 3 ) );
    give_to_inventory( who, item( itype_bottle_plastic, calendar::turn_zero ) );
    ccb::domains::items::tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.preferred_transferred == std::min( 3, target_capacity ) );
    CHECK( report.emptied_containers == 0 );
    CHECK( carried_charges( who, itype_water_clean ) == 3 );
}

TEST_CASE( "container_tidying_keeps_leftover_when_target_is_nearly_full", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int target_capacity = liquid_capacity( itype_bottle_plastic );
    const int jug_capacity = liquid_capacity( itype_jug_plastic );
    REQUIRE( target_capacity > 1 );
    REQUIRE( jug_capacity > 2 );
    const int room = target_capacity - 1;
    const int jug_charges = std::min( jug_capacity, room + 3 );
    give_to_inventory( who, filled( itype_bottle_plastic, itype_water_clean, target_capacity - room ) );
    give_to_inventory( who, filled( itype_jug_plastic, itype_water_clean, jug_charges ) );
    ccb::domains::items::tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.preferred_transferred == room );
    CHECK( report.emptied_containers == 0 );
    CHECK( carried_charges( who, itype_water_clean ) == target_capacity + jug_charges - room );
}

TEST_CASE( "container_tidying_protects_held_source_but_allows_held_target", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int room = liquid_capacity( itype_bottle_plastic );
    give_to_inventory( who, item( itype_bottle_plastic, calendar::turn_zero ) );
    who.set_wielded_item( filled( itype_jug_plastic, itype_water_clean, 3 ) );
    ccb::domains::items::tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    CHECK( ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried,
            preferences ).transferred == 0 );
    prepare_avatar();
    Character &target_holder = get_avatar();
    target_holder.set_wielded_item( item( itype_bottle_plastic, calendar::turn_zero ) );
    give_to_inventory( target_holder, filled( itype_jug_plastic, itype_water_clean, 3 ) );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( target_holder, get_map(), tidy_scope::carried,
                preferences );
    CHECK( report.preferred_transferred == std::min( 3, room ) );
    CHECK( carried_charges( target_holder, itype_water_clean ) == 3 );
}

TEST_CASE( "container_tidying_scope_around_visits_neighbouring_map_squares",
           "[tidy][inventory][map]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms neighbor = who.pos_bub() + tripoint_rel_ms( 1, 0, 0 );
    here.add_item( neighbor, filled( itype_bottle_plastic, itype_water_clean, 1 ) );
    here.add_item( neighbor, filled( itype_bottle_plastic, itype_water_clean, 1 ) );
    CHECK( ccb::domains::items::tidy_reachable_containers( who, here, tidy_scope::carried, {} ).transfers
           == 0 );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, here, tidy_scope::around, {} );
    CHECK( report.transfers > 0 );
    CHECK( report.emptied_containers == 1 );
    here.i_clear( neighbor );
}

TEST_CASE( "container_tidying_settings_round_trip", "[tidy][savegame]" )
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() /
                                       "ccb_container_tidy_test.txt";
    tidy_settings settings;
    settings.scope = tidy_scope::carried_and_around;
    settings.preferences.assign( itype_water_clean, itype_bottle_plastic );
    REQUIRE( ccb::domains::items::save_tidy_settings( path, settings ) );
    tidy_settings loaded;
    REQUIRE( ccb::domains::items::load_tidy_settings( path, loaded ) );
    CHECK( loaded.scope == tidy_scope::carried_and_around );
    CHECK( loaded.preferences.target_for( itype_water_clean ) == itype_bottle_plastic );
    loaded.preferences.erase( itype_water_clean );
    CHECK( loaded.preferences.target_for( itype_water_clean ).is_null() );
    std::filesystem::remove( path );
}

TEST_CASE( "container_tidying_settings_accept_crlf", "[tidy][savegame]" )
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() /
                                       "ccb_container_tidy_crlf_test.txt";
    {
        std::ofstream output( path, std::ios::binary | std::ios::trunc );
        REQUIRE( output );
        output << "ccb-container-tidy 1\r\n"
               << "scope carried_and_around\r\n"
               << "rule water_clean bottle_plastic\r\n"
               << "rule ccb_missing_tidy_item bottle_plastic\r\n"
               << "rule ccb_missing_tidy_item2 ccb_missing_tidy_container\r\n";
    }
    tidy_settings loaded;
    REQUIRE( ccb::domains::items::load_tidy_settings( path, loaded ) );
    CHECK( loaded.scope == tidy_scope::carried_and_around );
    CHECK( loaded.preferences.target_for( itype_water_clean ) == itype_bottle_plastic );
    CHECK( loaded.preferences.preferred_container.size() == 3 );
    loaded.preferences.discard_invalid();
    CHECK( loaded.preferences.preferred_container.size() == 1 );
    CHECK( loaded.preferences.target_for( itype_water_clean ) == itype_bottle_plastic );
    std::filesystem::remove( path );
}

TEST_CASE( "container_tidying_keeps_sealed_sources_closed", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    item sealed = filled( itype_test_can_drink, itype_water_clean, 1 );
    std::vector<item_pocket *> pockets = ccb::domains::items::get_container_pockets( sealed );
    REQUIRE( pockets.size() == 1 );
    REQUIRE( pockets.front()->seal() );
    give_to_inventory( who, std::move( sealed ) );
    give_to_inventory( who, filled( itype_bottle_small, itype_water_clean, 1 ) );
    give_to_inventory( who, item( itype_bottle_plastic, calendar::turn_zero ) );
    tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.transferred == 1 );
    CHECK( report.emptied_containers == 1 );
    CHECK( carried_charges( who, itype_water_clean ) == 2 );
}

TEST_CASE( "container_tidying_protects_worn_source", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    REQUIRE( who.wear_item( filled( itype_canteen, itype_water_clean, 3 ), false ).has_value() );
    give_to_inventory( who, item( itype_bottle_plastic, calendar::turn_zero ) );
    tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.transferred == 0 );
    CHECK( report.emptied_containers == 0 );
    CHECK( carried_charges( who, itype_water_clean ) == 3 );
}

TEST_CASE( "container_tidying_preferences_keep_liquids_separate", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    for( int i = 0; i < 3; ++i ) {
        give_to_inventory( who, filled( itype_bottle_small, itype_water_clean, 1 ) );
    }
    for( int i = 0; i < 2; ++i ) {
        give_to_inventory( who, filled( itype_bottle_small, itype_water_unclean, 1 ) );
    }
    for( int i = 0; i < 5; ++i ) {
        give_to_inventory( who, item( itype_bottle_plastic, calendar::turn_zero ) );
    }
    tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bottle_plastic );
    preferences.assign( itype_water_unclean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.transferred == 5 );
    CHECK( report.emptied_containers == 5 );
    CHECK( carried_charges( who, itype_water_clean ) == 3 );
    CHECK( carried_charges( who, itype_water_unclean ) == 2 );
    CHECK( mixed_containers( who, itype_bottle_plastic, itype_water_clean, itype_water_unclean ) == 0 );
    const ccb::domains::items::tidy_report again =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( again.transferred == 0 );
    CHECK( again.moves_spent == 0 );
    CHECK( again.emptied_containers == 0 );
}

TEST_CASE( "container_tidying_refills_all_matching_targets_after_rule_change", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    const int medium_capacity = liquid_capacity( itype_bottle_plastic );
    const int small_capacity = liquid_capacity( itype_bottle_small );
    REQUIRE( medium_capacity == 2 );
    REQUIRE( small_capacity == 1 );
    constexpr int water_units = 20;
    for( int i = 0; i < water_units / medium_capacity; ++i ) {
        give_to_inventory( who, filled( itype_bottle_plastic, itype_water_clean, medium_capacity ) );
    }
    for( int i = 0; i < water_units / small_capacity; ++i ) {
        give_to_inventory( who, item( itype_bottle_small, calendar::turn_zero ) );
    }

    tidy_preferences small_target;
    small_target.assign( itype_water_clean, itype_bottle_small );
    const ccb::domains::items::tidy_report first =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, small_target );
    REQUIRE( first.preferred_transferred == water_units );
    REQUIRE( carried_charges( who, itype_water_clean ) == water_units );

    tidy_preferences medium_target;
    medium_target.assign( itype_water_clean, itype_bottle_plastic );
    const ccb::domains::items::tidy_report second =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried,
                medium_target );
    CHECK( second.preferred_transferred == water_units );
    CHECK( second.emptied_containers == water_units / small_capacity );
    CHECK( carried_charges( who, itype_water_clean ) == water_units );

    const ccb::domains::items::tidy_report third =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried,
                medium_target );
    CHECK( third.transfers == 0 );
}

TEST_CASE( "container_tidying_merges_non_liquid_charged_items_in_plastic_bags",
           "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    give_to_inventory( who, filled( itype_bag_plastic, itype_aspirin, 3 ) );
    give_to_inventory( who, filled( itype_bag_plastic, itype_aspirin, 2 ) );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, {} );
    CHECK( report.transferred == 2 );
    CHECK( report.emptied_containers == 1 );
    CHECK( carried_charges( who, itype_aspirin ) == 5 );
    const ccb::domains::items::tidy_report again =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, {} );
    CHECK( again.transferred == 0 );
    CHECK( again.moves_spent == 0 );
}

TEST_CASE( "container_tidying_preferred_non_watertight_bag_does_not_accept_liquid",
           "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    give_to_inventory( who, filled( itype_bottle_plastic, itype_water_clean, 2 ) );
    give_to_inventory( who, item( itype_bag_plastic, calendar::turn_zero ) );
    tidy_preferences preferences;
    preferences.assign( itype_water_clean, itype_bag_plastic );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.transferred == 0 );
    CHECK( report.emptied_containers == 0 );
    CHECK( carried_charges( who, itype_water_clean ) == 2 );
}

TEST_CASE( "container_tidying_preferences_do_not_mix_drug_types", "[tidy][inventory]" )
{
    prepare_avatar();
    Character &who = get_avatar();
    give_to_inventory( who, filled( itype_pill_bottle, itype_aspirin, 3 ) );
    give_to_inventory( who, item( itype_pill_bottle, calendar::turn_zero ) );
    give_to_inventory( who, filled( itype_bag_plastic, itype_ibuprofen, 2 ) );
    const ccb::domains::items::tidy_report defaults =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, {} );
    CHECK( defaults.transferred == 0 );
    CHECK( defaults.emptied_containers == 0 );
    CHECK( mixed_containers( who, itype_pill_bottle, itype_aspirin, itype_ibuprofen ) == 0 );
    tidy_preferences preferences;
    preferences.assign( itype_ibuprofen, itype_pill_bottle );
    const ccb::domains::items::tidy_report report =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( report.transferred == 2 );
    CHECK( report.emptied_containers == 1 );
    CHECK( carried_charges( who, itype_aspirin ) == 3 );
    CHECK( carried_charges( who, itype_ibuprofen ) == 2 );
    CHECK( mixed_containers( who, itype_pill_bottle, itype_aspirin, itype_ibuprofen ) == 0 );
    const ccb::domains::items::tidy_report again =
        ccb::domains::items::tidy_reachable_containers( who, get_map(), tidy_scope::carried, preferences );
    CHECK( again.transferred == 0 );
    CHECK( again.moves_spent == 0 );
}
