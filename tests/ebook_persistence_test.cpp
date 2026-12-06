#include <map>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

class recipe;

static const activity_id ACT_READ( "ACT_READ" );
static const bionic_id bio_ar( "bio_ar" );
static const bionic_id bio_power_storage( "bio_power_storage" );
static const itype_id itype_integrated_ar( "integrated_ar" );
static const itype_id itype_manual_electronics( "manual_electronics" );
static const itype_id itype_test_ebook_reader( "test_ebook_reader" );
static const itype_id itype_test_lamp( "test_lamp" );
static const skill_id skill_electronics( "electronics" );

TEST_CASE( "ebook_storage_survives_item_save_reload", "[reading][ereader][save]" )
{
    const itype_id device_type = GENERATE( itype_integrated_ar, itype_test_ebook_reader );
    CAPTURE( device_type.str() );
    item device( device_type );
    REQUIRE( device.put_in( item( itype_manual_electronics ), pocket_type::E_FILE_STORAGE ).success() );
    ccb::domains::items::set_browsed( device,  true );

    for( int cycle = 0; cycle < 3; ++cycle ) {
        CAPTURE( cycle );
        const std::string saved = serialize( device );
        item loaded;
        deserialize_from_string( loaded, saved );
        REQUIRE( loaded.get_contents().ebooks().size() == 1 );
        CHECK( loaded.get_contents().ebooks().front()->typeId() == itype_manual_electronics );
        CHECK( ccb::domains::items::is_browsed( loaded ) );
        device = std::move( loaded );
    }
}

TEST_CASE( "integrated_ar_books_remain_readable_and_supply_recipes_after_reload",
           "[reading][ereader][bionics][save][crafting]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    you.add_bionic( bio_power_storage );
    you.add_bionic( bio_ar );
    you.set_power_level( you.get_max_power_level() );
    you.set_knowledge_level( skill_electronics, 2 );
    you.i_add( item( itype_test_lamp ) );

    const auto find_ar = [&you]() {
        for( const item_location &loc : ccb::domains::character::top_items_loc( you ) ) {
            if( loc->typeId() == itype_integrated_ar ) {
                return loc;
            }
        }
        return item_location();
    };
    item_location device = find_ar();
    REQUIRE( device );
    REQUIRE( device->put_in( item( itype_manual_electronics ),
                             pocket_type::E_FILE_STORAGE ).success() );
    you.identify( *device->get_contents().ebooks().front() );
    const auto recipes = ccb::domains::items::get_available_recipes( *(device->get_contents().ebooks().front()),  you );
    REQUIRE_FALSE( recipes.empty() );
    const recipe *expected_recipe = recipes.front().first;

    for( int cycle = 0; cycle < 3; ++cycle ) {
        CAPTURE( cycle );
        device = find_ar();
        REQUIRE( device );
        REQUIRE( device->get_contents().ebooks().size() == 1 );
        REQUIRE( ccb::domains::items::is_estorage_usable( *(device),  you ) );
        item_location book( device, device->get_contents().ebooks().front() );
        CHECK( you.has_identified( book->typeId() ) );
        you.invalidate_crafting_inventory();
        CHECK( ccb::domains::character::get_recipes_from_ebooks( you,  you.crafting_inventory() ).contains( expected_recipe ) );
        REQUIRE( you.fine_detail_vision_mod() == 1 );
        you.mind().activity = player_activity( read_activity_actor( 1_minutes, book, device, false ) );
        you.mind().activity.start_or_resume( you, false );
        you.mind().activity.do_turn( you );
        CHECK( you.mind().activity.id() == ACT_READ );
        you.cancel_activity();

        const std::string saved = serialize( you );
        clear_avatar();
        ccb::domains::character::setID( you,  character_id(), true );
        deserialize_from_string( you, saved );
    }
}

TEST_CASE( "scanning_via_integrated_ar_item_action_persists_the_actual_books",
           "[reading][ereader][bionics][save][crafting]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &you = get_avatar();
    you.add_bionic( bio_power_storage );
    you.add_bionic( bio_ar );
    you.set_power_level( you.get_max_power_level() );
    you.set_knowledge_level( skill_electronics, 2 );
    you.i_add( item( itype_test_lamp ) );

    std::vector<item *> pseudos;
    for( const item *pseudo : ccb::domains::character::get_pseudo_items( you ) ) {
        pseudos.push_back( const_cast<item *>( pseudo ) );
    }
    const item_action_map actions = item_action_generator::generator().map_actions_to_items(
                                        you, pseudos, true );
    const auto scan = actions.find( "EBOOKSAVE" );
    REQUIRE( scan != actions.end() );
    item_location reader( you, scan->second );
    REQUIRE( reader );
    item_location paper = get_map().add_item_or_charges_ret_loc( you.pos_bub(),
                          item( itype_manual_electronics ) );
    you.mind().activity = player_activity( ebooksave_activity_actor( { paper }, reader ) );
    you.mind().activity.start_or_resume( you, false );
    process_activity( you, true );
    REQUIRE( reader->get_contents().ebooks().size() == 1 );
    const auto recipes = ccb::domains::items::get_available_recipes( *(reader->get_contents().ebooks().front()),  you );
    REQUIRE_FALSE( recipes.empty() );
    const recipe *expected_recipe = recipes.front().first;
    you.invalidate_crafting_inventory();
    CHECK( ccb::domains::character::get_recipes_from_ebooks( you,  you.crafting_inventory() ).contains( expected_recipe ) );

    const std::string saved = serialize( you );
    clear_avatar();
    ccb::domains::character::setID( you,  character_id(), true );
    deserialize_from_string( you, saved );

    int readers = 0;
    for( const item_location &loc : ccb::domains::character::top_items_loc( you ) ) {
        if( loc->typeId() == itype_integrated_ar ) {
            ++readers;
            reader = loc;
        }
    }
    REQUIRE( readers == 1 );
    REQUIRE( reader->get_contents().ebooks().size() == 1 );
    item_location book( reader, reader->get_contents().ebooks().front() );
    CHECK( book->typeId() == itype_manual_electronics );
    CHECK( you.has_identified( book->typeId() ) );
    you.invalidate_crafting_inventory();
    CHECK( ccb::domains::character::get_recipes_from_ebooks( you,  you.crafting_inventory() ).contains( expected_recipe ) );
    you.mind().activity = player_activity( read_activity_actor( 1_minutes, book, reader, false ) );
    you.mind().activity.start_or_resume( you, false );
    you.mind().activity.do_turn( you );
    CHECK( you.mind().activity.id() == ACT_READ );
    you.cancel_activity();
}
