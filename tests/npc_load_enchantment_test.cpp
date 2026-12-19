#include <cstdint>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/relic.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

static const itype_id itype_hammer( "hammer" );

static const trait_id trait_TEST_ENCH_MUTATION( "TEST_ENCH_MUTATION" );

TEST_CASE( "npc_save_preserves_unresolved_activity_item_locations",
           "[npc][item_location][save][regression]" )
{
    clear_map_without_vision();
    map &here = get_map();
    const tripoint_bub_ms position( 60, 60, 0 );
    here.i_clear( position );
    item &target = here.add_item( position, item( itype_hammer ) );
    const int64_t target_uid = target.uid().get_value();
    std::ostringstream saved_item;
    JsonOut item_out( saved_item );
    target.serialize( item_out );
    std::ostringstream saved_location;
    JsonOut location_out( saved_location );
    item_location( map_cursor( here, position ), &target ).serialize( location_out );
    here.i_clear( position );

    npc original;
    original.bind_world( &g->runtime() );
    original.randomize();
    original.set_pos_abs_only( here.get_abs( position ) );
    item_location pending;
    pending.deserialize( json_loader::from_string( saved_location.str() ).get_object(),
                         &g->runtime() );
    original.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( pending );
    std::ostringstream saved_npc;
    const std::string errors = capture_debugmsg_during( [&]() {
        JsonOut npc_out( saved_npc );
        original.serialize( npc_out );
    } );
    INFO( errors );
    CHECK( errors.empty() );

    npc restored;
    restored.bind_world( &g->runtime() );
    restored.deserialize( json_loader::from_string( saved_npc.str() ).get_object() );
    item restored_item;
    restored_item.deserialize( json_loader::from_string( saved_item.str() ).get_object() );
    here.add_item( position, std::move( restored_item ) );
    REQUIRE( restored.inventory_state().may_activity_occupancy_after_end_items_loc.size() == 1 );
    REQUIRE( restored.inventory_state().may_activity_occupancy_after_end_items_loc.front() );
    CHECK( restored.inventory_state().may_activity_occupancy_after_end_items_loc.front()->uid().get_value() ==
           target_uid );
    REQUIRE( pending );
    CHECK( pending->uid().get_value() == target_uid );
}

TEST_CASE( "enchant_cache_loads_serialized_dialog_condition_with_lua_behavior_recovery",
           "[enchantment][save][regression]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    const trait_id trait_paws_little( "PAWS_LITTLE" );
    const enchantment_id ench_dextrous_paws( "ench_dextrous_paws_need_practice" );
    REQUIRE( ench_dextrous_paws.is_valid() );

    SECTION( "content definitions and retired json conditions remain rejected" ) {
        const JsonValue content_dialog_enum =
            json_loader::from_string( R"({"id":"test_bad_enum","condition":"DIALOG_CONDITION"})" );
        enchantment def_enum;
        CHECK_THROWS_AS( def_enum.load( content_dialog_enum.get_object(), "", std::nullopt, false ),
                         JsonError );

        const JsonValue content_retired_obj =
            json_loader::from_string(
                R"({"id":"test_bad_obj","condition":{"u_has_effect":"sleep"}})" );
        enchantment def_obj;
        CHECK_THROWS_AS( def_obj.load( content_retired_obj.get_object(), "", std::nullopt, false ),
                         JsonError );

        const JsonValue cache_retired_obj =
            json_loader::from_string(
                R"({"has":"WORN","condition":{"u_has_effect":"sleep"}})" );
        enchant_cache bad_cache_obj;
        CHECK_THROWS_AS( bad_cache_obj.load( cache_retired_obj.get_object(), "",
                                             std::string( "inline_bad_obj" ) ),
                         JsonError );

        const JsonValue cache_retired_str =
            json_loader::from_string( R"({"has":"WORN","condition":"u_has_effect"})" );
        enchant_cache bad_cache_str;
        CHECK_THROWS_AS( bad_cache_str.load( cache_retired_str.get_object(), "",
                                             std::string( "inline_bad_str" ) ),
                         JsonError );
    }

    SECTION( "legacy dialog condition snapshot without behavior_source fails closed until restored" ) {
        const JsonValue legacy_snapshot =
            json_loader::from_string( R"({"has":"HELD","condition":"DIALOG_CONDITION"})" );
        enchant_cache legacy_cache;
        legacy_cache.load( legacy_snapshot.get_object(), "", std::string( "inline_legacy" ) );

        you.set_mutation( trait_paws_little );
        CHECK_FALSE( legacy_cache.is_active( you, false ) );

        const enchant_cache prototype =
            enchant_cache::from_item_definition( ench_dextrous_paws.obj() );
        legacy_cache.restore_template_behavior( prototype );
        CHECK( legacy_cache.is_active( you, false ) );

        you.unset_mutation( trait_paws_little );
        CHECK_FALSE( legacy_cache.is_active( you, false ) );
    }

    SECTION( "enchant_cache and relic item round-trip restores Lua condition_handler" ) {
        item holder( itype_hammer );
        holder.relic_data = cata::make_value<relic>();
        holder.relic_data->add_passive_effect(
            enchant_cache::from_item_definition( ench_dextrous_paws.obj() ) );

        std::ostringstream saved_json;
        {
            JsonOut jsout( saved_json );
            holder.serialize( jsout );
        }
        const std::string serialized = saved_json.str();
        CHECK( serialized.find( "\"condition\":\"DIALOG_CONDITION\"" ) != std::string::npos );
        CHECK( serialized.find( "\"behavior_source\":\"ench_dextrous_paws_need_practice\"" ) !=
               std::string::npos );

        item reloaded;
        const std::string errors = capture_debugmsg_during( [&]() {
            reloaded.deserialize( json_loader::from_string( serialized ).get_object() );
        } );
        INFO( errors );
        REQUIRE( errors.empty() );
        REQUIRE( reloaded.is_relic() );

        const std::vector<enchant_cache> procs = ccb::domains::items::get_proc_enchantments( reloaded );
        REQUIRE( procs.size() == 1 );

        const item_location owned = you.i_add( std::move( reloaded ) );
        REQUIRE( owned );
        const std::vector<enchant_cache> owned_procs =
            ccb::domains::items::get_proc_enchantments( *owned );
        REQUIRE( owned_procs.size() == 1 );

        CHECK_FALSE( owned_procs.front().is_active( you, *owned ) );
        you.set_mutation( trait_paws_little );
        CHECK( owned_procs.front().is_active( you, *owned ) );
        you.set_value( "progress_dextrous_paws_usage", 10 );
        CHECK_FALSE( owned_procs.front().is_active( you, *owned ) );
        you.unset_mutation( trait_paws_little );
    }
}

TEST_CASE( "magiclysm_condition_handler_items_round_trip_save_load",
           "[magiclysm][enchantment][save][regression]" )
{
    static const itype_id itype_mbracer_archery( "mbracer_archery" );
    if( !itype_mbracer_archery.is_valid() ) {
        SUCCEED( "Magiclysm mod not loaded; skipping Magiclysm item round-trip" );
        return;
    }

    const std::vector<itype_id> conditioned_items = {
        itype_mbracer_archery,
        itype_id( "mring_sustenance" ),
        itype_id( "cloak_of_elvenkind" ),
        itype_id( "boots_of_elvenkind" ),
        itype_id( "rune_druid_nature_staff" ),
        itype_id( "item_biomancer_scalpel_fingers" ),
    };

    std::optional<item> reloaded_bracers;
    for( const itype_id &item_id : conditioned_items ) {
        CAPTURE( item_id.str() );
        REQUIRE( item_id.is_valid() );
        item original( item_id );
        REQUIRE( original.is_relic() );

        std::ostringstream saved_json;
        {
            JsonOut jsout( saved_json );
            original.serialize( jsout );
        }
        const std::string serialized = saved_json.str();
        CHECK( serialized.find( "\"DIALOG_CONDITION\"" ) != std::string::npos );
        CHECK( serialized.find( "ITEM_ENCH_Magiclysm_" ) != std::string::npos );

        item reloaded;
        const std::string errors = capture_debugmsg_during( [&]() {
            reloaded.deserialize( json_loader::from_string( serialized ).get_object() );
        } );
        INFO( errors );
        REQUIRE( errors.empty() );
        REQUIRE( reloaded.is_relic() );
        CHECK_FALSE( ccb::domains::items::get_proc_enchantments( reloaded ).empty() );
        if( item_id == itype_mbracer_archery ) {
            reloaded_bracers = std::move( reloaded );
        }
    }

    clear_avatar();
    avatar &you = get_avatar();
    REQUIRE( reloaded_bracers.has_value() );
    REQUIRE( you.wear_item( *reloaded_bracers, false ).has_value() );
    you.recalculate_enchantment_cache();
    you.enchantment_cache->activate_passive( you );

    const efftype_id effect_archerybracers( "archerybracers" );
    CHECK_FALSE( you.has_effect( effect_archerybracers ) );
    CHECK( you.enchantment_cache->modify_value( enchant_vals::mod::RANGE, 10.0 ) ==
           Approx( 10.0 ) );

    static const itype_id itype_ichaival( "ichaival" );
    REQUIRE( itype_ichaival.is_valid() );
    item bow( itype_ichaival );
    REQUIRE( you.wield( bow ) );
    you.recalculate_enchantment_cache();
    you.enchantment_cache->activate_passive( you );
    CHECK( you.has_effect( effect_archerybracers ) );
    CHECK( you.enchantment_cache->modify_value( enchant_vals::mod::RANGE, 10.0 ) ==
           Approx( 12.0 ) );
}

