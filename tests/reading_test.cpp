#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/npc/npc.h"
#include "legacy_frontends/output.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

class SkillLevel;

static const activity_id ACT_READ( "ACT_READ" );

static const efftype_id effect_blind( "blind" );
static const efftype_id effect_boomered( "boomered" );
static const efftype_id effect_darkness( "darkness" );

static const flag_id json_flag_INSPIRATIONAL( "INSPIRATIONAL" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_child_book( "child_book" );
static const itype_id itype_holybook_pastafarian( "holybook_pastafarian" );
static const itype_id itype_mag_throwing( "mag_throwing" );
static const itype_id itype_novel_western( "novel_western" );
static const itype_id itype_recipe_alpha( "recipe_alpha" );
static const itype_id itype_sheet_cotton( "sheet_cotton" );
static const itype_id itype_test_battery_disposable( "test_battery_disposable" );
static const itype_id itype_test_ebook_reader( "test_ebook_reader" );
static const itype_id itype_test_lamp( "test_lamp" );
static const itype_id itype_test_textbook_fabrication( "test_textbook_fabrication" );

static const limb_score_id limb_score_vision( "vision" );

static const morale_type morale_feeling_bad( "morale_feeling_bad" );

static const skill_id skill_chemistry( "chemistry" );

static const trait_id trait_HATES_BOOKS( "HATES_BOOKS" );
static const trait_id trait_HYPEROPIC( "HYPEROPIC" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_LOVES_BOOKS( "LOVES_BOOKS" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );



TEST_CASE( "clearing_identified_books", "[reading][book][identify][clear]" )
{
    item book( itype_child_book );
    SECTION( "using local avatar" ) {
        avatar dummy;
        dummy.identify( book );
        ccb::domains::character::clear_identified( dummy );
        REQUIRE_FALSE( dummy.has_identified( book.typeId() ) );
    }
    SECTION( "test helper clear_avatar() also clears items identified" ) {
        avatar &dummy = get_avatar();
        dummy.identify( book );
        clear_avatar();
        REQUIRE_FALSE( dummy.has_identified( book.typeId() ) );
    }
}

TEST_CASE( "identifying_unread_books", "[reading][book][identify]" )
{
    clear_avatar();
    Character &dummy = get_avatar();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    GIVEN( "character has some unidentified books" ) {
        item_location book1 = dummy.i_add( item( itype_novel_western ) );
        item_location book2 = dummy.i_add( item( itype_mag_throwing ) );

        REQUIRE_FALSE( dummy.has_identified( book1->typeId() ) );
        REQUIRE_FALSE( dummy.has_identified( book2->typeId() ) );

        WHEN( "they read the books for the first time" ) {
            dummy.identify( *book1 );
            dummy.identify( *book2 );

            THEN( "the books should be identified" ) {
                CHECK( dummy.has_identified( book1->typeId() ) );
                CHECK( dummy.has_identified( book2->typeId() ) );
            }
        }
    }
}

TEST_CASE( "reading_a_book_for_fun", "[reading][book][fun]" )
{
    clear_avatar();
    Character &dummy = get_avatar();
    dummy.set_body();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    GIVEN( "a fun book" ) {
        item_location book = dummy.i_add( item( itype_novel_western ) );
        REQUIRE( book->type->book );
        REQUIRE( book->type->book->fun > 0 );
        int book_fun = book->type->book->fun;

        WHEN( "character neither loves nor hates books" ) {
            REQUIRE_FALSE( dummy.has_trait( trait_LOVES_BOOKS ) );
            REQUIRE_FALSE( dummy.has_trait( trait_HATES_BOOKS ) );

            THEN( "the book is a normal amount of fun" ) {
                CHECK( ccb::domains::character::fun_to_read( dummy,  *book ) );
                CHECK( ccb::domains::character::book_fun_for( dummy,  *book, dummy ) == book_fun );
            }
        }

        WHEN( "character loves books" ) {
            dummy.toggle_trait( trait_LOVES_BOOKS );
            REQUIRE( dummy.has_trait( trait_LOVES_BOOKS ) );

            THEN( "the book is extra fun" ) {
                CHECK( ccb::domains::character::fun_to_read( dummy,  *book ) );
                CHECK( ccb::domains::character::book_fun_for( dummy,  *book, dummy ) == book_fun + 1 );
            }
        }

        WHEN( "character hates books" ) {
            dummy.toggle_trait( trait_HATES_BOOKS );
            REQUIRE( dummy.has_trait( trait_HATES_BOOKS ) );

            THEN( "the book is no fun at all" ) {
                CHECK_FALSE( ccb::domains::character::fun_to_read( dummy,  *book ) );
                CHECK( ccb::domains::character::book_fun_for( dummy,  *book, dummy ) == 0 );
            }
        }
    }

    GIVEN( "a fun book that is also inspirational" ) {
        item_location book = dummy.i_add( item( itype_holybook_pastafarian ) );
        REQUIRE( book->has_flag( json_flag_INSPIRATIONAL ) );
        REQUIRE( book->type->book );
        REQUIRE( book->type->book->fun > 0 );
        int book_fun = book->type->book->fun;

        WHEN( "character is not spiritual" ) {
            REQUIRE_FALSE( dummy.has_trait( trait_SPIRITUAL ) );

            THEN( "the book is a normal amount of fun" ) {
                CHECK( ccb::domains::character::fun_to_read( dummy,  *book ) );
                CHECK( ccb::domains::character::book_fun_for( dummy,  *book, dummy ) == book_fun );
            }
        }

        WHEN( "character is spiritual" ) {
            dummy.toggle_trait( trait_SPIRITUAL );
            REQUIRE( dummy.has_trait( trait_SPIRITUAL ) );

            THEN( "the book is thrice the fun" ) {
                CHECK( ccb::domains::character::fun_to_read( dummy,  *book ) );
                CHECK( ccb::domains::character::book_fun_for( dummy,  *book, dummy ) == book_fun * 3 );
            }
        }
    }
}

TEST_CASE( "character_reading_speed", "[reading][character][speed]" )
{
    clear_avatar();
    Character &dummy = get_avatar();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // Note: read_speed() returns number of moves;
    // 6000 == 60 seconds

    WHEN( "character has average intelligence" ) {
        REQUIRE( dummy.get_int() == 8 );

        THEN( "reading speed is normal" ) {
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 6000 );
        }
    }

    WHEN( "character has below-average intelligence" ) {

        THEN( "reading speed gets slower as intelligence decreases" ) {
            dummy.set_int_base( 7 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 6180 );
            dummy.set_int_base( 6 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 6480 );
            dummy.set_int_base( 5 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 6780 );
            dummy.set_int_base( 4 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 7200 );
        }
    }

    WHEN( "character has above-average intelligence" ) {

        THEN( "reading speed gets faster as intelligence increases" ) {
            dummy.set_int_base( 9 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 5700 );
            dummy.set_int_base( 10 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 5460 );
            dummy.set_int_base( 12 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 5100 );
            dummy.set_int_base( 14 );
            CHECK( ccb::domains::character::read_speed( dummy ) * 60 == 4800 );
        }
    }
}

TEST_CASE( "estimated_reading_time_for_a_book", "[reading][book][time]" )
{
    avatar dummy;
    //Give eyes to our dummy
    dummy.set_body();
    REQUIRE( dummy.has_part( bodypart_id( "eyes" ) ) );
    REQUIRE( dummy.get_limb_score( limb_score_vision ) != 0 );

    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    // Easy, medium, and hard books
    item_location child = dummy.i_add( item( itype_child_book ) );
    item_location western = dummy.i_add( item( itype_novel_western ) );
    item_location alpha = dummy.i_add( item( itype_recipe_alpha ) );

    // Ensure the books are actually books
    REQUIRE( child->type->book );
    REQUIRE( western->type->book );
    REQUIRE( alpha->type->book );

    // Convert time to read from minutes to moves, for easier comparison later
    time_duration moves_child = child->type->book->time;
    time_duration moves_western = western->type->book->time;
    time_duration moves_alpha = alpha->type->book->time;

    GIVEN( "some unidentified books and plenty of light" ) {
        REQUIRE_FALSE( dummy.has_identified( child->typeId() ) );
        REQUIRE_FALSE( dummy.has_identified( western->typeId() ) );

        // Get some light
        dummy.i_add( item( itype_test_lamp ) );
        REQUIRE( dummy.fine_detail_vision_mod() == 1 );

        THEN( "identifying books takes 1/10th of the normal reading time" ) {
            CHECK( ccb::domains::character::time_to_read( dummy,  *western, dummy ) == moves_western / 10 );
            CHECK( ccb::domains::character::time_to_read( dummy,  *child, dummy ) == moves_child / 10 );
        }
    }

    GIVEN( "some identified books and plenty of light" ) {
        // Identify the books
        dummy.identify( *child );
        dummy.identify( *western );
        dummy.identify( *alpha );
        REQUIRE( dummy.has_identified( child->typeId() ) );
        REQUIRE( dummy.has_identified( western->typeId() ) );
        REQUIRE( dummy.has_identified( alpha->typeId() ) );

        // Get some light
        dummy.i_add( item( itype_test_lamp ) );
        REQUIRE( dummy.fine_detail_vision_mod() == 1 );

        WHEN( "player has average intelligence" ) {
            dummy.set_int_base( 8 );
            REQUIRE( dummy.get_int() == 8 );
            REQUIRE( ccb::domains::character::read_speed( dummy ) * 60 == 6000 ); // 60s, "normal"

            THEN( "they can read books at their reading level in the normal amount time" ) {
                CHECK( ccb::domains::character::time_to_read( dummy,  *child, dummy ) == moves_child );
                CHECK( ccb::domains::character::time_to_read( dummy,  *western, dummy ) == moves_western );
            }
            AND_THEN( "they can read books above their reading level, but it takes longer" ) {
                CHECK( ccb::domains::character::time_to_read( dummy,  *alpha, dummy ) > moves_alpha );
            }
        }

        WHEN( "player has below average intelligence" ) {
            dummy.set_int_base( 6 );
            REQUIRE( dummy.get_int() == 6 );
            REQUIRE( ccb::domains::character::read_speed( dummy ) * 60 == 6480 ); // 65s

            THEN( "they take longer than average to read any book" ) {
                CHECK( ccb::domains::character::time_to_read( dummy,  *child, dummy ) > moves_child );
                CHECK( ccb::domains::character::time_to_read( dummy,  *western, dummy ) > moves_western );
                CHECK( ccb::domains::character::time_to_read( dummy,  *alpha, dummy ) > moves_alpha );
            }
        }

        WHEN( "player has above average intelligence" ) {
            dummy.set_int_base( 10 );
            REQUIRE( dummy.get_int() == 10 );
            REQUIRE( ccb::domains::character::read_speed( dummy ) * 60 == 5460 ); // 55s

            THEN( "they take less time than average to read any book" ) {
                CHECK( ccb::domains::character::time_to_read( dummy,  *child, dummy ) < moves_child );
                CHECK( ccb::domains::character::time_to_read( dummy,  *western, dummy ) < moves_western );
                CHECK( ccb::domains::character::time_to_read( dummy,  *alpha, dummy ) < moves_alpha );
            }
        }
    }
}

TEST_CASE( "reasons_for_not_being_able_to_read", "[reading][reasons]" )
{
    clear_avatar();
    clear_map_without_vision();
    Character &dummy = get_avatar();
    dummy.set_body();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
    set_time_to_day();
    std::vector<std::string> reasons;
    std::vector<std::string> expect_reasons;

    item_location child = dummy.i_add( item( itype_child_book ) );
    item_location western = dummy.i_add( item( itype_novel_western ) );
    item_location alpha = dummy.i_add( item( itype_recipe_alpha ) );

    SECTION( "you cannot read what is not readable" ) {
        item_location sheet_cotton = dummy.i_add( item( itype_sheet_cotton ) );
        REQUIRE_FALSE( sheet_cotton->is_book() );

        CHECK( ccb::domains::character::get_book_reader( dummy,  *sheet_cotton, reasons ) == nullptr );
        expect_reasons = { "Your cotton sheet is not good reading material." };
        CHECK( reasons == expect_reasons );
    }

    SECTION( "you cannot read in darkness" ) {
        if( GENERATE( true, false ) ) {
            dummy.add_env_effect( effect_darkness, bodypart_id( "eyes" ), 3, 1_hours );
            CAPTURE( "darkness effect" );
        } else {
            set_time( calendar::turn - time_past_midnight( calendar::turn ) );
            CAPTURE( "actual darkness" );
        }
        REQUIRE( dummy.fine_detail_vision_mod() > 4 );

        CHECK( ccb::domains::character::get_book_reader( dummy,  *child, reasons ) == nullptr );
        expect_reasons = { "It's too dark to read!" };
        CHECK( reasons == expect_reasons );
        set_time_to_day();
    }

    GIVEN( "some identified books and plenty of light" ) {
        // Identify the books
        dummy.identify( *child );
        dummy.identify( *western );
        dummy.identify( *alpha );

        // Get some light
        dummy.i_add( item( itype_test_lamp ) );
        REQUIRE( dummy.fine_detail_vision_mod() == 1 );

        THEN( "you cannot read while illiterate" ) {
            dummy.toggle_trait( trait_ILLITERATE );
            REQUIRE( dummy.has_trait( trait_ILLITERATE ) );

            CHECK( ccb::domains::character::get_book_reader( dummy,  *western, reasons ) == nullptr );
            expect_reasons = { "You can't make sense of the text." };
            CHECK( reasons == expect_reasons );
        }

        THEN( "you cannot read while farsighted without reading glasses" ) {
            dummy.toggle_trait( trait_HYPEROPIC );
            REQUIRE( dummy.has_trait( trait_HYPEROPIC ) );

            CHECK( ccb::domains::character::get_book_reader( dummy,  *western, reasons ) == nullptr );
            expect_reasons = { "Your eyes won't focus without reading glasses." };
            CHECK( reasons == expect_reasons );
        }

        THEN( "you cannot read without enough skill to understand the book" ) {
            dummy.set_knowledge_level( skill_chemistry, 5 );

            CHECK( ccb::domains::character::get_book_reader( dummy,  *alpha, reasons ) == nullptr );
            expect_reasons = { "applied science 6 needed to understand.  You have 5" };
            CHECK( reasons == expect_reasons );
        }

        THEN( "you cannot read boring books when your morale is too low" ) {
            dummy.add_morale( morale_feeling_bad, -50, -100 );
            REQUIRE_FALSE( ccb::domains::character::has_morale_to_read( dummy ) );

            CHECK( ccb::domains::character::get_book_reader( dummy,  *alpha, reasons ) == nullptr );
            expect_reasons = { "What's the point of studying?  (Your morale is too low!)" };
            CHECK( reasons == expect_reasons );
        }

        WHEN( "there is nothing preventing you from reading" ) {
            REQUIRE_FALSE( dummy.has_trait( trait_ILLITERATE ) );
            REQUIRE_FALSE( dummy.has_trait( trait_HYPEROPIC ) );
            REQUIRE_FALSE( dummy.body_state().in_vehicle );
            REQUIRE( ccb::domains::character::has_morale_to_read( dummy ) );

            THEN( "you can read!" ) {
                CHECK( ccb::domains::character::get_book_reader( dummy,  *western, reasons ) != nullptr );
                expect_reasons = {};
                CHECK( reasons == expect_reasons );
            }
        }
    }
}

TEST_CASE( "determining_book_mastery", "[reading][book][mastery]" )
{
    static const auto book_has_skill = []( const item & book ) -> bool {
        REQUIRE( book.is_book() );
        return bool( book.type->book->skill );
    };

    avatar dummy;
    dummy.set_body();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    item_location child = dummy.i_add( item( itype_child_book ) );
    item_location alpha = dummy.i_add( item( itype_recipe_alpha ) );

    SECTION( "you cannot determine mastery for non-book items" ) {
        item_location sheet_cotton = dummy.i_add( item( itype_sheet_cotton ) );
        REQUIRE_FALSE( sheet_cotton->is_book() );
        CHECK( ccb::domains::character::get_book_mastery( dummy,
                *sheet_cotton ) == book_mastery::CANT_DETERMINE );
    }
    SECTION( "you cannot determine mastery for unidentified books" ) {
        REQUIRE( alpha->is_book() );
        REQUIRE_FALSE( dummy.has_identified( alpha->typeId() ) );
        CHECK( ccb::domains::character::get_book_mastery( dummy,
                *child ) == book_mastery::CANT_DETERMINE );
    }
    GIVEN( "some identified books" ) {
        dummy.identify( *child );
        dummy.identify( *alpha );
        REQUIRE( dummy.has_identified( child->typeId() ) );
        REQUIRE( dummy.has_identified( alpha->typeId() ) );

        WHEN( "it gives/requires no skill" ) {
            REQUIRE_FALSE( book_has_skill( *child ) );
            THEN( "you've already mastered it" ) {
                CHECK( ccb::domains::character::get_book_mastery( dummy,  *child ) == book_mastery::MASTERED );
            }
        }
        WHEN( "it gives/requires skills" ) {
            REQUIRE( book_has_skill( *alpha ) );

            THEN( "you won't understand it if your skills are too low" ) {
                dummy.set_knowledge_level( skill_chemistry, 5 );
                CHECK( ccb::domains::character::get_book_mastery( dummy,
                        *alpha ) == book_mastery::CANT_UNDERSTAND );
            }
            THEN( "you can learn from it with enough skill" ) {
                dummy.set_knowledge_level( skill_chemistry, 6 );
                CHECK( ccb::domains::character::get_book_mastery( dummy,  *alpha ) == book_mastery::LEARNING );
            }
            THEN( "you already mastered it if you have too much skill" ) {
                dummy.set_knowledge_level( skill_chemistry, 7 );
                CHECK( ccb::domains::character::get_book_mastery( dummy,  *alpha ) == book_mastery::MASTERED );
            }
        }
    }
}

TEST_CASE( "reading_a_book_for_skill", "[reading][book][skill]" )
{
    clear_avatar();
    Character &dummy = get_avatar();
    dummy.set_body();
    dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );

    item_location alpha = dummy.i_add( item( itype_recipe_alpha ) );
    REQUIRE( alpha->is_book() );

    dummy.identify( *alpha );
    REQUIRE( dummy.has_identified( alpha->typeId() ) );

    GIVEN( "a book you can learn from" ) {
        dummy.set_knowledge_level( skill_chemistry, 6 );
        REQUIRE( ccb::domains::character::get_book_mastery( dummy,  *alpha ) == book_mastery::LEARNING );

        ccb::domains::character::set_focus( dummy,  100 );
        WHEN( "reading the book 100 times" ) {
            const cata::value_ptr<islot_book> bkalpha_islot = alpha->type->book;
            SkillLevel &avatarskill = dummy.get_skill_level_object( bkalpha_islot->skill );

            for( int i = 0; i < 100; ++i ) {
                read_activity_actor::read_book( *dummy.as_character(), bkalpha_islot, avatarskill, 1.0 );
            }

            THEN( "gained a skill level" ) {
                CHECK( dummy.get_knowledge_level( skill_chemistry ) > 6 );
                CHECK( static_cast<int>( dummy.get_skill_level( skill_chemistry ) ) < 6 );
                CHECK( ccb::domains::character::get_book_mastery( dummy,  *alpha ) == book_mastery::MASTERED );
            }
        }
    }
}

static void test_ebook_is_reading( avatar &dummy, item_location ereader, item_location booklc )
{
    THEN( "player can read the book" ) {
        dummy.identify( *booklc );
        REQUIRE( dummy.get_int() >= booklc->type->book->intel );
        const time_duration chapter_time = booklc->type->book->time * ccb::domains::character::read_speed(
                                               dummy ) / 100;
        CHECK( ccb::domains::character::time_to_read( dummy,  *booklc, dummy ) == chapter_time );
        read_activity_actor actor( ccb::domains::character::time_to_read( dummy,  *booklc, dummy ), booklc,
                                   ereader, true,
                                   dummy.getID().get_value() );
        dummy.mind().activity = player_activity( actor );

        REQUIRE( ereader->ammo_remaining( ) == 100 );

        dummy.mind().activity.start_or_resume( dummy, false );
        REQUIRE( dummy.mind().activity.id() == ACT_READ );
        CHECK( dummy.mind().activity.moves_total == to_moves<int>( chapter_time ) );
        CHECK( dummy.mind().activity.moves_left == to_moves<int>( chapter_time ) );

        CHECK( ereader->ammo_remaining( ) == 99 );

        dummy.mind().activity.do_turn( dummy );

        CHECK( dummy.mind().activity.id() == ACT_READ );

        AND_THEN( "the displayed chapter time matches a complete reading activity" ) {
            const int speed = GENERATE( 80, 100, 125, 150 );
            dummy.set_int_base( speed < 125 ? 8 : 12 );
            const time_duration work = ccb::domains::character::time_to_read( dummy,  *booklc, dummy );
            dummy.set_speed_base( speed );
            dummy.set_speed_bonus( 0 );
            dummy.set_moves( 0 );
            dummy.set_thirst( 0 );
            REQUIRE( dummy.get_speed() == speed );
            REQUIRE( dummy.get_kcal_percent() >= 0.95f );
            CAPTURE( speed, dummy.get_int(), ccb::domains::character::read_speed( dummy ) );
            CHECK( ccb::domains::character::time_to_read( dummy,  *booklc, dummy ) == work );

            const std::string displayed = game_menus::inv::read_chapter_time( dummy, *booklc, dummy );
            CHECK( displayed.find( "<color_light_red>" ) == std::string::npos );
            dummy.mind().activity = player_activity( read_activity_actor( work, booklc, ereader, false ) );
            dummy.mind().activity.start_or_resume( dummy, false );
            REQUIRE( dummy.mind().activity.moves_total == to_moves<int>( work ) );
            REQUIRE( dummy.mind().activity.moves_left == to_moves<int>( work ) );

            const time_point start = calendar::turn;
            process_activity( dummy, true );
            const time_duration elapsed = calendar::turn - start;
            REQUIRE_FALSE( dummy.mind().activity );
            CHECK( displayed == to_string_approx( elapsed, false ) );
        }

        AND_THEN( "the next chapter takes the same amount of time" ) {
            dummy.mind().activity.moves_left = 0;
            dummy.mind().activity.actor->finish( dummy.mind().activity, dummy );
            REQUIRE( dummy.mind().activity.id() == ACT_READ );
            CHECK( dummy.mind().activity.moves_total == to_moves<int>( chapter_time ) );
            CHECK( dummy.mind().activity.moves_left == to_moves<int>( chapter_time ) );
        }

        AND_THEN( "ereader has spent a charge while reading" ) {
            CHECK( ereader->ammo_remaining( ) == 98 );

            AND_THEN( "ereader runs out of battery" ) {
                ccb::domains::items::ammo_consume( *( ereader ),  ereader->ammo_remaining( ), get_map(),
                                                   dummy.pos_bub(), &dummy );
                dummy.mind().activity.do_turn( dummy );

                THEN( "reading stops" ) {
                    CHECK( dummy.mind().activity.id() != ACT_READ );
                }
            }
        }
    }
}

TEST_CASE( "reading_chapter_time_uses_the_activity_owner_speed", "[reading][book][ereader]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &dummy = get_avatar();
    dummy.i_add( item( itype_test_lamp ) );
    REQUIRE( dummy.fine_detail_vision_mod() == 1 );

    SECTION( "the reader's movement speed does not change the estimate" ) {
        item book( itype_test_textbook_fabrication );
        dummy.identify( book );
        dummy.set_speed_base( 80 );
        npc reader;
        reader.set_fake( true );
        reader.set_body();
        reader.set_int_base( 8 );
        reader.setpos( get_map(), dummy.pos_bub() );
        reader.set_speed_base( 150 );

        const time_duration work = ccb::domains::character::time_to_read( dummy,  book, reader );
        REQUIRE( work == 30_minutes );
        const std::string displayed = game_menus::inv::read_chapter_time( dummy, book, reader );
        CHECK( displayed == to_string_approx( 37_minutes + 30_seconds, false ) );
        reader.set_speed_base( 40 );
        CHECK( game_menus::inv::read_chapter_time( dummy, book, reader ) == displayed );
        dummy.set_speed_base( 150 );
        CHECK( ccb::domains::character::time_to_read( dummy,  book, reader ) == work );
        CHECK( game_menus::inv::read_chapter_time( dummy, book, reader ) ==
               to_string_approx( 20_minutes, false ) );
    }

    SECTION( "a complex book remains red even when movement speed is high" ) {
        item book( itype_recipe_alpha );
        dummy.identify( book );
        dummy.set_knowledge_level( skill_chemistry, 6 );
        dummy.set_speed_base( 150 );
        const time_duration work = ccb::domains::character::time_to_read( dummy,  book, dummy );
        REQUIRE( work > book.type->book->time * ccb::domains::character::read_speed( dummy ) / 100 );

        const std::string displayed = game_menus::inv::read_chapter_time( dummy, book, dummy );
        CHECK( displayed.find( "<color_light_red>" ) != std::string::npos );
        CHECK( remove_color_tags( displayed ) == to_string_approx( work * 2 / 3, false ) );
    }
}

TEST_CASE( "ebook_reading_ignores_only_ambient_darkness", "[reading][book][ereader]" )
{
    clear_avatar();
    clear_map_without_vision();
    avatar &dummy = get_avatar();
    dummy.set_int_base( 8 );
    item book( itype_test_textbook_fabrication );
    dummy.identify( book );

    item_location lamp = dummy.i_add( item( itype_test_lamp ) );
    REQUIRE( dummy.fine_detail_vision_mod() == 1 );
    const time_duration bright_time = ccb::domains::character::time_to_read( dummy,  book, dummy );
    lamp.remove_item();
    set_time( calendar::turn - time_past_midnight( calendar::turn ) + 1_days );
    REQUIRE( dummy.fine_detail_vision_mod() > 4 );

    npc npc_reader;
    npc_reader.set_fake( true );
    npc_reader.set_body();
    npc_reader.set_int_base( 8 );
    npc_reader.setpos( get_map(), dummy.pos_bub() );
    REQUIRE( ccb::domains::character::read_speed( npc_reader ) == ccb::domains::character::read_speed(
                 dummy ) );
    REQUIRE( npc_reader.fine_detail_vision_mod() > 4 );

    REQUIRE_FALSE( book.has_flag( flag_CAN_USE_IN_DARK ) );
    CHECK( ccb::domains::character::time_to_read( dummy,  book, dummy ) > bright_time );
    CHECK( npc_reader.time_to_read( book, npc_reader ) > bright_time );
    book.set_flag( flag_CAN_USE_IN_DARK );
    CHECK( ccb::domains::character::time_to_read( dummy,  book, dummy ) == bright_time );
    CHECK( npc_reader.time_to_read( book, npc_reader ) == bright_time );

    const efftype_id impairment = GENERATE( effect_blind, effect_boomered, effect_darkness );
    CAPTURE( impairment.str() );
    dummy.add_effect( impairment, 1_hours );
    npc_reader.add_effect( impairment, 1_hours );
    REQUIRE( dummy.fine_detail_vision_mod() == 11 );
    REQUIRE( npc_reader.fine_detail_vision_mod() == 11 );
    CHECK( ccb::domains::character::time_to_read( dummy,  book, dummy ) == bright_time * 11 );
    CHECK( npc_reader.time_to_read( book, npc_reader ) == bright_time * 11 );
}

TEST_CASE( "reading_a_book_with_an_ebook_reader", "[reading][book][ereader]" )
{
    avatar &dummy = get_avatar();
    clear_avatar();
    clear_map_without_vision();
    set_time( calendar::turn_zero + 1_days );
    item book( itype_test_textbook_fabrication );

    WHEN( "having a book in the inventory" ) {

        dummy.inventory_state().worn.wear_item( dummy, item( itype_backpack ), false, false );
        item_location ereader = dummy.i_add( item( itype_test_ebook_reader ) );

        ereader->put_in( book, pocket_type::E_FILE_STORAGE );
        REQUIRE( ereader->has_flag( flag_CAN_USE_IN_DARK ) );

        item *ebook = ccb::domains::items::get_item_with( *( ereader ),  [&]( const item & it ) {
            return it.typeId() == book.typeId();
        } );
        REQUIRE_FALSE( ebook->is_null() );

        // CAN_USE_IN_DARK should get inherited from the ereader.
        REQUIRE( ebook->has_flag( flag_CAN_USE_IN_DARK ) );

        item battery( itype_test_battery_disposable );
        battery.ammo_set( battery.ammo_default(), 100 );
        ereader->put_in( battery, pocket_type::MAGAZINE_WELL );
        item_location booklc{dummy, ebook};
        REQUIRE( booklc );

        WHEN( "it is bright outside" ) {
            dummy.i_add( item( itype_test_lamp ) );
            REQUIRE( dummy.fine_detail_vision_mod() == 1 );
            test_ebook_is_reading( dummy, ereader, booklc );
        }

        WHEN( "it is dark outside" ) {
            time_point midnight = calendar::turn - time_past_midnight( calendar::turn ) + 1_days;
            set_time( midnight );
            REQUIRE( dummy.fine_detail_vision_mod() > 4 );
            test_ebook_is_reading( dummy, ereader, booklc );
        }
    }

    GIVEN( "a book nearby" ) {
        map &here = get_map();
        tripoint_bub_ms pos = dummy.pos_bub();
        dummy.i_add( item( itype_test_lamp ) );
        REQUIRE( dummy.fine_detail_vision_mod() == 1 );

        item_location ereader = here.add_item_or_charges_ret_loc( pos, item( itype_test_ebook_reader ) );

        ereader->put_in( book, pocket_type::E_FILE_STORAGE );

        item battery( itype_test_battery_disposable );
        battery.ammo_set( battery.ammo_default(), 100 );
        ereader->put_in( battery, pocket_type::MAGAZINE_WELL );

        item_location booklc{ereader, &book};
        test_ebook_is_reading( dummy, ereader, booklc );
    }
}

