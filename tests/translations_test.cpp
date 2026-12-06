#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/translation_manager.h"
#include "domains/systems/translations.h"

// wrapping in another macro to prevent collection of the test string for translation
#ifndef TRANSLATE_MACRO
    #define TRANSLATE_MACRO(msg) _( msg )
#endif

// wrapping in another macro to prevent collection of the test string for translation
#ifndef TRANSLATE_TRANSLATION
    #define TRANSLATE_TRANSLATION(msg) to_translation( msg ).translated()
#endif

namespace translation_macro_test
{
// A caller may have its own detail namespace, as the Lua platform does.
namespace detail
{
} // namespace detail

static std::string translate_string( const std::string &text )
{
    return TRANSLATE_MACRO( text );
}

static const char *translate_c_string( const char *text )
{
    return TRANSLATE_MACRO( text );
}
} // namespace translation_macro_test

TEST_CASE( "translations_macro_nested_detail_namespace", "[translations]" )
{
    const std::string text = "__nested_detail_translation__";
    CHECK( translation_macro_test::translate_string( text ) == text );
    CHECK( translation_macro_test::translate_c_string( text.c_str() ) == text.c_str() );
}

TEST_CASE( "translations_sanity_test", "[translations]" )
{
    const std::string test_string = "__untranslated_test_string__";

    CHECK( TRANSLATE_MACRO( test_string ) == test_string );
    CHECK( TRANSLATE_TRANSLATION( test_string ) == test_string );
}

// assuming [en] language is used for this test
// test should succeed both with and without the LOCALIZE
TEST_CASE( "translations_macro_string_stability", "[translations]" )
{
    std::vector<std::string> test_strings;

    SECTION( "untranslated strings" ) {
        test_strings = { "__untranslated_string1__", "__untranslated_string2__" };
    }

    SECTION( "translated strings" ) {
        test_strings = { "thread", "yarn" };
    }

    std::string test_arg;
    //note: this TRANSLATE_MACRO called in different iterations of the `for` loop will have
    // the same static cache
    for( const std::string &test_string : test_strings ) {
        test_arg.assign( test_string );
        // translation result should be assignable to the `const std::string &` local variable
        const std::string &res1 = TRANSLATE_MACRO( test_arg );
        CHECK( res1 == test_string );
    }
}

// assuming [en] language is used for this test
// test should succeed both with and without the LOCALIZE
TEST_CASE( "translations_macro_char_address", "[translations]" )
{
    SECTION( "address should be same when translation is absent" ) {
        const char *test_string = "__untranslated_string1__";
        CHECK( TRANSLATE_MACRO( test_string ) == test_string );
    }

    SECTION( "current address of the arg should be returned when translation is absent" ) {
        // wrapped in lambda to ensure that different calls hit the same internal cache
        const auto translate = []( const char *msg ) {
            return TRANSLATE_MACRO( msg );
        };

        // same content, different address (std::string is used to ensure that)
        const std::string test_string1 = "__untranslated_string1__";
        const std::string test_string2 = "__untranslated_string1__";
        // address should be different!
        REQUIRE( test_string1.c_str() != test_string2.c_str() );
        // note: address comparison is intended
        CHECK( translate( test_string1.c_str() ) == test_string1.c_str() );
        CHECK( translate( test_string2.c_str() ) == test_string2.c_str() );
        CHECK( translate( test_string1.c_str() ) == test_string1.c_str() );
    }
}

#ifdef LOCALIZE
TEST_CASE( "paint_color_names_translate_without_changing_identifiers",
           "[translations][vehicle][paint]" )
{
    TranslationManager &manager = TranslationManager::GetInstance();
    const std::string old_language = manager.GetCurrentLanguage();
    const on_out_of_scope restore_language( [old_language]() {
        set_language( old_language );
    } );
    set_language( "en" );

    const std::optional<RGBColor> color = RGBColor::try_parse( "Azure blue" );
    REQUIRE( color.has_value() );
    CHECK( color->friendly_name() == "Azure blue" );
    RGBColor similar = *color;
    similar.a = 254;
    REQUIRE( similar != *color );
    CHECK( similar.friendly_name() == "Azure blue (Off-Brand)" );

    set_language( "ru" );
    manager.LoadDocuments( {
        "./data/mods/TEST_DATA/lang/mo/ru/LC_MESSAGES/TEST_DATA.mo"
    } );
    CHECK( color->friendly_name() == "Лазурно-синий" );
    CHECK( similar.friendly_name() == "Лазурно-синий (Off-Brand)" );
    CHECK( RGBColor::try_parse( "Azure blue" ) == color );
    CHECK_FALSE( RGBColor::try_parse( "Лазурно-синий" ).has_value() );
    CHECK( RGBColor::get_all_named_colors().at( *color ) == "Azure blue" );

    set_language( "en" );
    CHECK( color->friendly_name() == "Azure blue" );
    CHECK( similar.friendly_name() == "Azure blue (Off-Brand)" );
}

// this test will only succeed when LOCALIZE is enabled
// assuming [en] language is used for this test
// requires .mo file for "en" language
TEST_CASE( "translations_macro_char_address_translated", "[.][translations]" )
{
    set_language_from_options();
    // translated string
    const char *test_string = "thread";

    // should return a stable address of translation that is different from the argument
    CHECK( TRANSLATE_MACRO( test_string ) != test_string );
}
#endif
