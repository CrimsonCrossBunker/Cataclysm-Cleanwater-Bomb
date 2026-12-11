#include <set>
#include <string>

#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/items/flag.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const itype_id itype_bookplate( "bookplate" );
static const itype_id itype_bootsheath( "bootsheath" );
static const itype_id itype_butter_test( "butter_test" );
static const itype_id itype_test_arrow_wood( "test_arrow_wood" );
static const itype_id itype_test_quiver( "test_quiver" );
static const itype_id itype_tunic( "tunic" );
static const itype_id itype_wrapper( "wrapper" );

static const trait_id trait_HUGE_OK( "HUGE_OK" );
static const trait_id trait_SMALL_OK( "SMALL_OK" );

TEST_CASE( "item_sizing_display", "[item][iteminfo][display_name][sizing]" )
{
    Character &player_character = get_player_character();
    GIVEN( "player is a normal size" ) {
        ccb::domains::character::clear_mutations( player_character );

        WHEN( "the item is a normal size" ) {
            std::string name = item( itype_bookplate, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name has no qualifier" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0bookplate" );
            }
        }

        WHEN( "the item is oversized" ) {
            std::string name = item( itype_bootsheath, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name has no qualifier" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0ankle sheath" );
            }
        }

        WHEN( "the item is undersized" ) {
            item i = item( itype_tunic, calendar::turn, item::default_charges_tag{},
                           &g->runtime() );
            i.set_flag( flag_UNDERSIZE );
            i.set_flag( flag_FIT );
            std::string name = i.display_name();

            THEN( "we have the correct sizing" ) {
                const item::sizing sizing_level = ccb::domains::items::get_sizing( i,  player_character );
                CHECK( sizing_level == item::sizing::small_sized_human_char );
            }

            THEN( "the item name says its too small" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0tunic (too small)" );
            }
        }

    }

    GIVEN( "player is a huge size" ) {
        ccb::domains::character::clear_mutations( player_character );
        player_character.toggle_trait( trait_HUGE_OK );

        WHEN( "the item is a normal size" ) {
            std::string name = item( itype_bookplate, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name says its too small" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0bookplate (too small)" );
            }
        }

        WHEN( "the item is oversized" ) {
            std::string name = item( itype_bootsheath, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name has no qualifier" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0ankle sheath" );
            }
        }

        WHEN( "the item is undersized" ) {
            item i = item( itype_tunic, calendar::turn, item::default_charges_tag{},
                           &g->runtime() );
            i.set_flag( flag_UNDERSIZE );
            i.set_flag( flag_FIT );
            std::string name = i.display_name();

            THEN( "we have the correct sizing" ) {
                const item::sizing sizing_level = ccb::domains::items::get_sizing( i,  player_character );
                CHECK( sizing_level == item::sizing::small_sized_big_char );
            }

            THEN( "the item name says its tiny" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0tunic (tiny!)" );
            }
        }

    }

    GIVEN( "player is a small size" ) {
        ccb::domains::character::clear_mutations( player_character );
        player_character.toggle_trait( trait_SMALL_OK );

        WHEN( "the item is a normal size" ) {
            std::string name = item( itype_bookplate, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name says its too big" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0bookplate (too big)" );
            }
        }

        WHEN( "the item is oversized" ) {
            std::string name = item( itype_bootsheath, calendar::turn, item::default_charges_tag{},
                                     &g->runtime() ).display_name();
            THEN( "the item name has no qualifier" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0ankle sheath (huge!)" );
            }
        }

        WHEN( "the item is undersized" ) {
            item i = item( itype_tunic, calendar::turn, item::default_charges_tag{},
                           &g->runtime() );
            i.set_flag( flag_UNDERSIZE );
            i.set_flag( flag_FIT );
            std::string name = i.display_name();

            THEN( "we have the correct sizing" ) {
                const item::sizing sizing_level = ccb::domains::items::get_sizing( i,  player_character );
                CHECK( sizing_level == item::sizing::small_sized_small_char );
            }

            THEN( "the item name has no qualifier" ) {
                CHECK( name == "<color_c_green>++</color>\u00A0tunic" );
            }
        }
    }
}

TEST_CASE( "display_name_includes_item_contents", "[item][display_name][contents]" )
{
    clear_avatar();

    item arrow( itype_test_arrow_wood, calendar::turn_zero, item::default_charges_tag{} );
    // Arrows are ammo with a default count of 10
    REQUIRE( arrow.is_ammo() );
    REQUIRE( arrow.count() == 10 );

    item quiver( itype_test_quiver );
    // Quivers are not magazines, nor do they have magazines
    REQUIRE_FALSE( quiver.is_magazine() );
    REQUIRE_FALSE( ccb::domains::items::magazine_current( quiver ) );
    // But they do have ammo types and can contain ammo
    REQUIRE_FALSE( quiver.ammo_types().empty() );
    REQUIRE( ccb::domains::items::can_contain( quiver,  arrow ).success() );

    // Check empty quiver display
    CHECK( quiver.display_name() ==
           "<color_c_green>++</color>\u00A0"
           "test quiver (0)" );

    // Insert one arrow
    quiver.put_in( arrow, pocket_type::CONTAINER );
    // Expect 1 arrow remaining and displayed
    CHECK( quiver.ammo_remaining( ) == 10 );
    std::string const arrow_color = get_tag_from_color( ccb::domains::items::color_in_inventory( arrow ) );
    std::string const color_end_tag = "</color>";
    CHECK( quiver.display_name() ==
           "<color_c_green>++</color>\u00A0"
           "test quiver > " + arrow_color + "test wooden broadhead arrows" + color_end_tag + " (10)" );
}

TEST_CASE( "display_name_rotten_food", "[item][display_name][contents]" )
{
    clear_avatar();

    item wrapper( itype_wrapper );
    item butter_std( itype_butter_test );
    item butter_rot1( itype_butter_test );
    item butter_rot2( itype_butter_test );
    ccb::domains::items::set_relative_rot( butter_std,  0.5, calendar::turn );
    ccb::domains::items::set_relative_rot( butter_rot1,  1.01, calendar::turn );
    ccb::domains::items::set_relative_rot( butter_rot2,  1.02, calendar::turn );

    const std::string butter_std_tname =
        colorize( butter_std.tname(), ccb::domains::items::color_in_inventory( butter_std ) );
    const std::string butter_rot_tname =
        colorize( butter_rot1.tname(), ccb::domains::items::color_in_inventory( butter_rot1 ) );
    REQUIRE( butter_std_tname == "<color_c_light_cyan>butter</color>" );
    REQUIRE( butter_rot_tname == "<color_c_brown>butter (rotten)</color>" );
    REQUIRE_FALSE( butter_std.stacks_with( butter_rot1 ) );
    REQUIRE( butter_rot1.stacks_with( butter_rot2 ) );

    REQUIRE( wrapper.put_in( butter_rot1, pocket_type::CONTAINER ).success() );
    CHECK( wrapper.display_name() ==
           "paper wrapper > " + butter_rot_tname );

    REQUIRE( wrapper.put_in( butter_rot2, pocket_type::CONTAINER ).success() );
    CHECK( wrapper.display_name() ==
           "paper wrapper > 2 " + butter_rot_tname );

    REQUIRE( wrapper.put_in( butter_std, pocket_type::CONTAINER ).success() );
    CHECK( wrapper.display_name() ==
           "paper wrapper > 3 " + butter_std_tname );
}
