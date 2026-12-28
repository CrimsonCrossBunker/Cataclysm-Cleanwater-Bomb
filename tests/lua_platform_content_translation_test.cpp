#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "lua_platform_test_support.h"
#include "domains/combat/damage.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/character/skill.h"
#include "domains/systems/scenario.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/generic_factory.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/systems/translation.h"

static const itype_id itype_lua_text_default_use_label( "lua_text_default_use_label" );
static const itype_id itype_lua_text_literal_child( "lua_text_literal_child" );
static const itype_id itype_lua_text_literal_use_label( "lua_text_literal_use_label" );
static const itype_id itype_lua_text_same_plural( "lua_text_same_plural" );
static const itype_id itype_lua_text_translated_child( "lua_text_translated_child" );
static const itype_id itype_lua_text_translated_parent( "lua_text_translated_parent" );
static const itype_id itype_lua_text_translated_use_label( "lua_text_translated_use_label" );

static const skill_displayType_id
SkillDisplayType_lua_translated_skill_display( "lua_translated_skill_display" );

static const skill_id skill_lua_translated_skill( "lua_translated_skill" );

TEST_CASE( "lua_platform_item_text_preserves_deferred_native_translations",
           "[lua][platform][content][translations]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
assert(not pcall(ccb.content.text, ""))
assert(not pcall(ccb.content.text, "a\0b"))
assert(not pcall(ccb.content.text, "source", "a\0b"))
assert(not pcall(ccb.content.plural_text, "source", ""))
assert(not pcall(ccb.content.plural_text, "source", "a\0b"))
assert(not pcall(ccb.content.Item, {
    id = "lua_text_invalid_description",
    description = ccb.content.plural_text("one", "many")
}))
ccb.content.add(ccb.content.Item {
    id = "lua_text_translated_parent", mass_grams = 1, volume_ml = 1,
    name = ccb.content.plural_text("ccb text pebble", "ccb text pebbles", "item name"),
    description = ccb.content.text("ccb text description", "item description")
})
ccb.content.add(ccb.content.Item {
    id = "lua_text_translated_child", copy_from = "lua_text_translated_parent"
})
ccb.content.add(ccb.content.Item {
    id = "lua_text_literal_child", copy_from = "lua_text_translated_parent", name = "literal name"
})
ccb.content.add(ccb.content.Item {
    id = "lua_text_same_plural", copy_from = "lua_text_translated_parent",
    name = ccb.content.text("ccb text water")
})
)lua" );
    const platform::mod_source source { "item-text", files.root, files.root / std::filesystem::u8path( "main.lua" ) };
    std::string error;
    const bool prepared = platform::prepare_mods( { source }, error );
    INFO( error );
    REQUIRE( prepared );
    REQUIRE( platform::apply_prepared_content( error ) );
    const translation expected_name = translation::pl_translation(
                                          "item name", "ccb text pebble", "ccb text pebbles" );
    const translation expected_description = translation::to_translation(
            "item description", "ccb text description" );
    const itype &parent = itype_lua_text_translated_parent.obj();
    CHECK( parent.nname( 1 ) == expected_name.translated( 1 ) );
    CHECK( parent.nname( 2 ) == expected_name.translated( 2 ) );
    CHECK( parent.description == expected_description );
    const itype &child = itype_lua_text_translated_child.obj();
    CHECK( child.nname( 1 ) == expected_name.translated( 1 ) );
    CHECK( child.nname( 2 ) == expected_name.translated( 2 ) );
    CHECK( child.description == expected_description );
    const itype &literal = itype_lua_text_literal_child.obj();
    CHECK( literal.nname( 1 ) == "literal name" );
    CHECK( literal.nname( 2 ) == "literal name" );
    CHECK( literal.description == expected_description );
    translation uncounted = translation::to_translation( "ccb text water" );
    uncounted.make_plural();
    CHECK( itype_lua_text_same_plural.obj().nname( 1 ) == uncounted.translated( 1 ) );
    CHECK( itype_lua_text_same_plural.obj().nname( 2 ) == uncounted.translated( 2 ) );
    // Candidate application remains reversible, including translation objects.
    platform::discard_prepared_mods();
    CHECK_FALSE( itype_lua_text_translated_parent.is_valid() );
    CHECK_FALSE( itype_lua_text_translated_child.is_valid() );
}

TEST_CASE( "lua_platform_item_use_menu_labels_preserve_deferred_translations",
           "[lua][platform][items][content][translations]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
ccb.runtime.handler("translated_label", function(context) return 0 end)
ccb.runtime.handler("literal_label", function(context) return 0 end)
ccb.runtime.handler("default_label", function(context) return 0 end)
local translated = ccb.content.Item {
    id = "lua_text_translated_use_label", name = "translated label test",
    description = "use menu label translation", mass_grams = 1, volume_ml = 1
}
translated:on_use("translated_label", ccb.content.text("battery"))
assert(not pcall(function()
    translated:on_use("translated_label", ccb.content.plural_text("battery", "batteries"))
end))
local literal = ccb.content.Item {
    id = "lua_text_literal_use_label", name = "literal label test",
    description = "literal use menu label", mass_grams = 1, volume_ml = 1
}
literal:on_use("literal_label", "battery")
local default = ccb.content.Item {
    id = "lua_text_default_use_label", name = "default label test",
    description = "default use menu label", mass_grams = 1, volume_ml = 1
}
default:on_use("default_label")
ccb.content.add(translated)
ccb.content.add(literal)
ccb.content.add(default)
)lua" );
    const platform::mod_source source { "item-use-label-text", files.root,
                                        files.root / std::filesystem::u8path( "main.lua" ) };
    std::string error;
    const bool prepared = platform::prepare_mods( { source }, error );
    INFO( error );
    REQUIRE( prepared );
    REQUIRE( platform::apply_prepared_content( error ) );

    const use_function *translated = itype_lua_text_translated_use_label.obj().get_use(
                                         "lua_platform:item-use-label-text:translated_label" );
    const use_function *literal = itype_lua_text_literal_use_label.obj().get_use(
                                      "lua_platform:item-use-label-text:literal_label" );
    const use_function *default_label = itype_lua_text_default_use_label.obj().get_use(
                                            "lua_platform:item-use-label-text:default_label" );
    REQUIRE( translated != nullptr );
    REQUIRE( literal != nullptr );
    REQUIRE( default_label != nullptr );
    CHECK( translated->get_name() == translation::to_translation( "battery" ).translated() );
    CHECK( literal->get_name() == "battery" );
    CHECK( default_label->get_name() == "default_label" );

#if defined( LOCALIZE )
    TranslationManager &translation_manager = TranslationManager::GetInstance();
    const std::string old_language = translation_manager.GetCurrentLanguage();
    const on_out_of_scope restore_language( [old_language]() {
        set_language( old_language );
    } );
    set_language( "ru" );
    translation_manager.LoadDocuments( {
        "./data/mods/TEST_DATA/lang/mo/ru/LC_MESSAGES/TEST_DATA.mo"
    } );
    CHECK( translated->get_name() == "батарейка" );
    CHECK( literal->get_name() == "battery" );
    CHECK( default_label->get_name() == "default_label" );

    set_language( "en" );
    CHECK( translated->get_name() == "battery" );
    CHECK( literal->get_name() == "battery" );
    CHECK( default_label->get_name() == "default_label" );
#endif

    platform::discard_prepared_mods();
    CHECK_FALSE( itype_lua_text_translated_use_label.is_valid() );
    CHECK_FALSE( itype_lua_text_literal_use_label.is_valid() );
    CHECK_FALSE( itype_lua_text_default_use_label.is_valid() );
}

TEST_CASE( "lua_platform_item_text_fingerprints_translation_semantics",
           "[lua][platform][content][translations][reload]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    const platform::mod_source source { "item-text-hash", files.root, files.root / std::filesystem::u8path( "main.lua" ) };
    const auto fingerprint = [&]( const std::string & name ) {
        files.write( std::filesystem::u8path( "main.lua" ), "local ccb = require('ccb')\n"
                     "ccb.content.add(ccb.content.Item { id = 'lua_text_hash', "
                     "copy_from = 'rock', name = " + name + " })\n" );
        std::string error;
        const bool prepared = platform::prepare_mods( { source }, error );
        INFO( error );
        REQUIRE( prepared );
        const std::string value = platform::prepared_content_fingerprint();
        platform::discard_prepared_mods();
        return value;
    };
    const std::string literal = fingerprint( "'stone'" );
    const std::string marked = fingerprint( "ccb.content.text('stone')" );
    CHECK( marked != literal );
    CHECK( fingerprint( "ccb.content.text('stone')" ) == marked );
    CHECK( fingerprint( "ccb.content.text('stone', '')" ) != marked );
    CHECK( fingerprint( "ccb.content.text('stone', 'name')" ) !=
           fingerprint( "ccb.content.text('stone', 'material')" ) );
    CHECK( fingerprint( "ccb.content.plural_text('stone', 'stones')" ) !=
           fingerprint( "ccb.content.plural_text('stone', 'stone pieces')" ) );
}

TEST_CASE( "lua_platform_skill_text_accepts_deferred_markers_and_rolls_back",
           "[lua][platform][content][translations]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
local plural = ccb.content.plural_text("one", "many")
assert(not pcall(ccb.content.SkillDisplay, {id="bad_label", label=plural}))
assert(not pcall(ccb.content.Skill, {id="bad_name", name=plural, description="text"}))
assert(not pcall(ccb.content.Skill, {id="bad_description", description=plural}))
ccb.content.add(ccb.content.SkillDisplay {
    id = "lua_translated_skill_display", label = ccb.content.text("ccb skill category", "skill category")
})
local skill = ccb.content.Skill {
    id = "lua_translated_skill", name = ccb.content.text("ccb skill name", "skill name"),
    description = ccb.content.text("ccb skill description", "skill description"),
    display_category = "lua_translated_skill_display"
}
skill:level_description(1, ccb.content.text("ccb skill theory", "skill theory"),
                          ccb.content.text("ccb skill practice", "skill practice"))
assert(not pcall(function() skill:level_description(1, "must not replace", plural) end))
assert(not pcall(function() skill:level_description_practice(2, plural) end))
skill:level_description_practice(2, ccb.content.text("ccb advanced practice", "skill practice"))
skill:level_description(3, ccb.content.text("marked then replaced"))
skill:level_description(3, "literal theory")
ccb.content.add(skill)
)lua" );
    std::string error;
    const bool prepared = platform::prepare_mods( {
        { "skill-text", files.root, files.root / std::filesystem::u8path( "main.lua" ) }
    }, error );
    INFO( error );
    REQUIRE( prepared );
    REQUIRE( platform::apply_prepared_content( error ) );
    REQUIRE( skill_lua_translated_skill.is_valid() );
    CHECK( skill_lua_translated_skill.obj().name() == "ccb skill name" );
    CHECK( skill_lua_translated_skill.obj().description() == "ccb skill description" );
    CHECK( SkillDisplayType_lua_translated_skill_display.obj().display_string() ==
           "ccb skill category" );
    CHECK( skill_lua_translated_skill.obj().get_level_description( 1, false ) == "ccb skill theory" );
    CHECK( skill_lua_translated_skill.obj().get_level_description( 1, true ) == "ccb skill practice" );
    CHECK( skill_lua_translated_skill.obj().get_level_description( 2,
            true ) == "ccb advanced practice" );
    CHECK( skill_lua_translated_skill.obj().get_level_description( 3, false ) == "literal theory" );
    platform::discard_prepared_mods();
    CHECK_FALSE( skill_lua_translated_skill.is_valid() );
    CHECK_FALSE( SkillDisplayType_lua_translated_skill_display.is_valid() );
}

TEST_CASE( "lua_platform_skill_text_context_changes_static_fingerprints",
           "[lua][platform][content][translations][reload]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    const auto fingerprint = [&]( const std::string_view text, const std::string_view configure = "" ) {
        std::string script = "local ccb = require('ccb')\n"
                             "ccb.content.add(ccb.content.SkillDisplay {id='lua_skill_text_hash_display', "
                             "label='Hash test skills'})\n"
                             "local skill = ccb.content.Skill {id='lua_skill_text_hash', "
                             "display_category='lua_skill_text_hash_display', name=";
        script.append( text );
        script.append( ", description='description'}\n" );
        script.append( configure );
        script.append( "\nccb.content.add(skill)\n" );
        files.write( std::filesystem::u8path( "main.lua" ), script );
        std::string error;
        const bool prepared = platform::prepare_mods( {
            { "skill-text-hash", files.root, files.root / std::filesystem::u8path( "main.lua" ) }
        }, error );
        INFO( error );
        REQUIRE( prepared );
        const std::string result = platform::prepared_content_fingerprint();
        platform::discard_prepared_mods();
        return result;
    };
    CHECK( fingerprint( "'same source'", "skill:level_description(1, 'same text')" ) !=
           fingerprint( "'same source'", "skill:level_description_practice(1, 'same text')" ) );
    const std::string marked = fingerprint( "ccb.content.text('same source')" );
    CHECK( fingerprint( "ccb.content.text('same source')" ) == marked );
    CHECK( fingerprint( "'same source'" ) != marked );
    CHECK( fingerprint( "ccb.content.text('same source', '')" ) != marked );
    CHECK( fingerprint( "ccb.content.text('same source', 'skill name')" ) !=
           fingerprint( "ccb.content.text('same source', 'other context')" ) );
}

TEST_CASE( "lua_platform_scenario_text_preserves_translation_markers",
           "[lua][platform][content][translations]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
for _, field in ipairs { "name", "description", "start_name" } do
    local options = { id = "scenario_bad_plural", name = "literal" }
    options[field] = ccb.content.plural_text("one", "many")
    assert(not pcall(ccb.content.Scenario, options))
end
local scenario = ccb.content.Scenario {
    id = "lua_text_scenario",
    name = ccb.content.text("Infected"),
    description = ccb.content.text("scenario description", "scenario"),
    start_name = ccb.content.text("In Town"),
}
scenario:location("sloc_house")
ccb.content.add(scenario)
)lua" );
    const platform::mod_source source { "scenario-text", files.root,
                                        files.root / std::filesystem::u8path( "main.lua" ) };
    std::string error;
    REQUIRE( platform::prepare_mods( { source }, error ) );
    INFO( error );
    REQUIRE( platform::apply_prepared_content( error ) );
    const string_id<scenario> id( "lua_text_scenario" );
    REQUIRE( id.is_valid() );
    CHECK( id->gender_appropriate_name( true ) ==
           translation::to_translation( "Infected" ).translated() );
    CHECK( id->description( true ) ==
           translation::to_translation( "scenario", "scenario description" ).translated() );
    CHECK( id->start_name() == translation::to_translation( "In Town" ).translated() );
    platform::discard_prepared_mods();
    CHECK_FALSE( id.is_valid() );
}


TEST_CASE( "lua_platform_scenario_accepts_deferred_json_start_locations",
           "[lua][platform][content][scenario]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const start_location_id child( "lua_scenario_pending_location" );
    const start_location_id parent( "lua_scenario_location_parent" );
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( [&child, &parent]() {
        platform::shutdown();
        platform::detail::start_location_registry().erase( child );
        platform::detail::start_location_registry().erase( parent );
    } );
    const JsonValue child_json = json_loader::from_string( R"json({
        "type": "start_location", "id": "lua_scenario_pending_location", "copy-from": "lua_scenario_location_parent"
    })json" );
    const JsonObject child_object = child_json.get_object();
    child_object.get_string( "type" );
    platform::detail::start_location_registry().load( child_object, "test" );
    const JsonValue parent_json = json_loader::from_string( R"json({
        "type": "start_location", "id": "lua_scenario_location_parent", "copy-from": "sloc_house"
    })json" );
    const JsonObject parent_object = parent_json.get_object();
    parent_object.get_string( "type" );
    platform::detail::start_location_registry().load( parent_object, "test" );
    REQUIRE_FALSE( child.is_valid() );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
local scenario = ccb.content.Scenario { id = "lua_scenario_pending", name = "pending" }
scenario:location("lua_scenario_pending_location")
ccb.content.add(scenario)
)lua" );
    const platform::mod_source source { "scenario-pending", files.root,
                                        files.root / std::filesystem::u8path( "main.lua" ) };
    std::string error;
    REQUIRE( platform::prepare_mods( { source }, error ) );
    INFO( error );
    REQUIRE( platform::apply_prepared_content( error ) );
    CHECK( child.is_valid() );
    platform::discard_prepared_mods();

    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
local scenario = ccb.content.Scenario { id = "lua_scenario_unknown", name = "unknown" }
scenario:location("lua_scenario_missing_location")
ccb.content.add(scenario)
)lua" );
    CHECK_FALSE( platform::prepare_mods( { source }, error ) );
    CHECK( error.find( "unknown start location" ) != std::string::npos );
}

TEST_CASE( "lua_platform_content_text_accepts_table_context_for_damage_types",
           "[lua][platform][content][translations]" )
{
    namespace platform = cata::lua_platform;
    platform::shutdown();
    const platform_lua_test_directory files;
    const on_out_of_scope cleanup( []() {
        platform::shutdown();
    } );
    files.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
assert(not pcall(ccb.content.text, "bash", 123))
assert(not pcall(ccb.content.text, "bash", { invalid = "damage_type" }))
assert(not pcall(ccb.content.text, "bash", { context = 123 }))
assert(not pcall(ccb.content.plural_text, "one", "many", { invalid = "ctx" }))

ccb.content.add(ccb.content.DamageType {
    id = "lua_ctx_bash",
    name = ccb.content.text("bash", { context = "damage_type" }),
    physical = true,
})
ccb.content.add(ccb.content.DamageType {
    id = "lua_ctx_cut",
    name = ccb.content.text("cut", { context = "damage_type" }),
    physical = true,
})
ccb.content.add(ccb.content.Item {
    id = "lua_ctx_table_item",
    mass_grams = 1,
    volume_ml = 1,
    name = ccb.content.plural_text("pike", "pikes", { context = "weapon" }),
    description = ccb.content.text_without_extraction("unextracted desc", nil, { context = "desc_ctx" }),
})
)lua" );
    const platform::mod_source source {
        "table-context-text", files.root, files.root / std::filesystem::u8path( "main.lua" )
    };
    std::string error;
    const bool prepared = platform::prepare_mods( { source }, error );
    INFO( error );
    REQUIRE( prepared );
    REQUIRE( platform::apply_prepared_content( error ) );

    const damage_type_id dt_bash( "lua_ctx_bash" );
    const damage_type_id dt_cut( "lua_ctx_cut" );
    const itype_id item_id( "lua_ctx_table_item" );
    REQUIRE( dt_bash.is_valid() );
    REQUIRE( dt_cut.is_valid() );
    REQUIRE( item_id.is_valid() );

    CHECK( dt_bash.obj().name == translation::to_translation( "damage_type", "bash" ) );
    CHECK( dt_cut.obj().name == translation::to_translation( "damage_type", "cut" ) );
    CHECK( item_id.obj().description ==
           translation::to_translation( "desc_ctx", "unextracted desc" ) );

    platform::discard_prepared_mods();
    CHECK_FALSE( dt_bash.is_valid() );
    CHECK_FALSE( dt_cut.is_valid() );
    CHECK_FALSE( item_id.is_valid() );
}

#endif
