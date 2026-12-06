#include "domains/systems/output_text.h"
#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/dialogue/dialogue.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"

namespace cata::lua_platform::loader_detail
{

void write_static_named_definition( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
}

void write_static_proficiency_category( native_flex_writer &json, const sol::table &options )
{
    write_static_named_definition( json, options );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
}

namespace
{
void write_static_proficiency_bonus( native_flex_writer &json, const sol::table &bonus )
{
    json.start_object();
    json.member( "type", bonus.get<std::string>( "attribute" ) );
    json.member( "value", bonus.get<double>( "value" ) );
    json.end_object();
}
} // namespace

void write_static_proficiency( native_flex_writer &json, const sol::table &options )
{
    write_static_proficiency_category( json, options );
    write_item_fields<std::string>( json, options, {
        { "category", "category" }, { "time_to_learn", "time_to_learn" }
    } );
    write_item_fields<bool>( json, options, {
        { "can_learn", "can_learn" }, { "ignore_focus", "ignore_focus" }, { "teachable", "teachable" }
    } );
    write_item_fields<double>( json, options, {
        { "time_multiplier", "default_time_multiplier" }, { "skill_penalty", "default_skill_penalty" },
        { "weakpoint_bonus", "default_weakpoint_bonus" },
        { "weakpoint_penalty", "default_weakpoint_penalty" }
    } );
    write_item_ids( json, options, { { "requires", "required_proficiencies" } } );
    if( const auto bonuses = options.get<sol::optional<sol::table>>( "bonuses" ) ) {
        json.member( "bonuses" );
        json.start_object();
        for( const auto &[category, values] : *bonuses ) {
            const std::string name = category.as<std::string>();
            json.member( name );
            write_static_values<sol::table>( json, values.as<sol::table>(), name.c_str(),
                                             write_static_proficiency_bonus );
        }
        json.end_object();
    }
}

namespace
{
void write_static_start_location_target( native_flex_writer &json, const sol::object &target )
{
    if( target.get_type() == sol::type::string ) {
        json.write( target.as<std::string>() );
        return;
    }
    const sol::table options = target.as<sol::table>();
    json.start_object();
    json.member( "om_terrain", options.get<std::string>( "overmap_terrain" ) );
    if( const auto match = options.get<sol::optional<std::string>>( "match" ) ) {
        json.member( "om_terrain_match_type", to_upper_case( *match ) );
    }
    if( const auto parameters = options.get<sol::optional<sol::table>>( "parameters" ) ) {
        json.member( "parameters" );
        json.start_object();
        for( const auto &[name, value] : *parameters ) {
            json.member( name.as<std::string>(), value.as<std::string>() );
        }
        json.end_object();
    }
    json.end_object();
}
} // namespace

void write_static_start_location( native_flex_writer &json, const sol::table &options )
{
    write_static_named_definition( json, options );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
    if( const auto targets = options.get<sol::optional<sol::table>>( "targets" ) ) {
        json.member( "terrain" );
        write_static_values<sol::object>( json, *targets, "targets", write_static_start_location_target );
    }
    for( const auto &[field, native] : {
             std::pair{ "city_size", "city_sizes" }, std::pair{ "city_distance", "city_distance" },
             std::pair{ "z_levels", "allowed_z_levels" }
         } ) {
        write_mapgen_range( json, native, options.raw_get<sol::object>( field ) );
    }
    write_item_ids( json, options, { { "flags", "flags" } } );
    const auto extend_flags = options.get<sol::optional<sol::table>>( "extend_flags" );
    const auto extend_targets = options.get<sol::optional<sol::table>>( "extend_targets" );
    if( extend_flags || extend_targets ) {
        json.member( "extend" );
        json.start_object();
        if( extend_flags ) {
            json.member( "flags", bounded_string_array( *extend_flags, "extend_flags",
                    std::numeric_limits<std::size_t>::max(), "start location" ) );
        }
        if( extend_targets ) {
            json.member( "terrain" );
            write_static_values<sol::object>( json, *extend_targets, "extend_targets",
                                              write_static_start_location_target );
        }
        json.end_object();
    }
}

void write_static_pet_slot( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<std::string>( json, options, {
        { "min_creature_volume", "min_creature_volume" },
        { "max_creature_volume", "max_creature_volume" },
        { "min_storage", "min_storage" }
    } );
    write_item_fields<bool>( json, options, {
        { "pet_armor", "pet_armor" }, { "mount_only", "mount_only" }
    } );
    write_item_fields<int>( json, options, {
        { "mount_threshold_delta", "mount_threshold_delta" }
    } );
    write_item_fields<double>( json, options, {
        { "melee_hit_multiplier", "melee_hit_multiplier" },
        { "melee_damage_multiplier", "melee_damage_multiplier" },
        { "fear_multiplier", "fear_multiplier" },
        { "spook_multiplier", "spook_multiplier" },
        { "mounted_move_cost_multiplier", "mounted_move_cost_multiplier" }
    } );
    write_item_ids( json, options, {
        { "required_flags", "required_flags" }, { "forbidden_flags", "forbidden_flags" },
        { "bodytypes", "bodytypes" }, { "passive_effects", "passive_effects" },
        { "sub_slots", "sub_slots" }, { "creature_size_range", "creature_size_range" }
    } );
}

void write_static_riding_config( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<int>( json, options, {
        { "saddled_mount_difficulty", "saddled_mount_difficulty" },
        { "unsaddled_mount_difficulty", "unsaddled_mount_difficulty" },
        { "legacy_survival_conversion_cap", "legacy_survival_conversion_cap" },
        { "move_practice_chance", "move_practice_chance" },
        { "move_practice", "move_practice" },
        { "melee_practice", "melee_practice" },
        { "ranged_practice", "ranged_practice" },
        { "mount_refusal_distance", "mount_refusal_distance" },
        { "mounted_ranged_dispersion_penalty", "mounted_ranged_dispersion_penalty" },
        { "ranged_dispersion_skill_reduction", "ranged_dispersion_skill_reduction" },
        { "mounted_ranged_proficiency_bonus", "mounted_ranged_proficiency_bonus" },
        { "proficiency_practice_seconds", "proficiency_practice_seconds" }
    } );
    write_item_fields<double>( json, options, {
        { "mount_skill_weight", "mount_skill_weight" },
        { "mount_dexterity_weight", "mount_dexterity_weight" },
        { "legacy_survival_conversion_ratio", "legacy_survival_conversion_ratio" },
        { "mount_refusal_base_chance", "mount_refusal_base_chance" },
        { "tamed_mount_fear_multiplier", "tamed_mount_fear_multiplier" },
        { "animal_walk_speed_multiplier", "animal_walk_speed_multiplier" },
        { "animal_trot_speed_multiplier", "animal_trot_speed_multiplier" },
        { "spook_skill_reduction", "spook_skill_reduction" },
        { "balance_skill_reduction", "balance_skill_reduction" },
        { "melee_fall_base_chance", "melee_fall_base_chance" },
        { "melee_fall_damage_scale", "melee_fall_damage_scale" },
        { "mounted_move_cost_penalty", "mounted_move_cost_penalty" },
        { "move_cost_skill_reduction", "move_cost_skill_reduction" },
        { "minimum_move_cost_multiplier", "minimum_move_cost_multiplier" },
        { "mounted_melee_hit_penalty", "mounted_melee_hit_penalty" },
        { "melee_hit_skill_reduction", "melee_hit_skill_reduction" },
        { "mounted_melee_proficiency_hit_bonus", "mounted_melee_proficiency_hit_bonus" },
        { "mounted_melee_proficiency_damage_bonus", "mounted_melee_proficiency_damage_bonus" }
    } );
    write_item_fields<std::string>( json, options, {
        { "mounted_combat_proficiency", "mounted_combat_proficiency" },
        { "mounted_ranged_proficiency", "mounted_ranged_proficiency" },
        { "mounted_bashing_proficiency", "mounted_bashing_proficiency" },
        { "mounted_cutting_proficiency", "mounted_cutting_proficiency" },
        { "mounted_piercing_proficiency", "mounted_piercing_proficiency" }
    } );
}

void write_static_ter_furn_migration( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "from_ter", "from_ter" }, { "from_furn", "from_furn" },
        { "to_ter", "to_ter" }, { "to_furn", "to_furn" }
    } );
}

void write_static_recipe_category( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, { { "copy_from", "copy-from" } } );
    write_item_fields<bool>( json, options, {
        { "is_hidden", "is_hidden" }, { "is_practice", "is_practice" },
        { "is_building", "is_building" }, { "is_wildcard", "is_wildcard" }
    } );
    write_item_ids( json, options, { { "subcategories", "recipe_subcategories" } } );
    if( const auto extend = options.get<sol::optional<sol::table>>( "extend_subcategories" ) ) {
        json.member( "extend" );
        json.start_object();
        json.member( "recipe_subcategories", bounded_string_array( *extend, "extend_subcategories",
                std::numeric_limits<std::size_t>::max(), "recipe category" ) );
        json.end_object();
    }
    if( const auto del = options.get<sol::optional<sol::table>>( "delete_subcategories" ) ) {
        json.member( "delete" );
        json.start_object();
        json.member( "recipe_subcategories", bounded_string_array( *del, "delete_subcategories",
                std::numeric_limits<std::size_t>::max(), "recipe category" ) );
        json.end_object();
    }
}

void write_static_addiction_type( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "craving_morale", "craving_morale" },
        { "builtin", "builtin" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "type_name", options.raw_get<sol::object>( "type_name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    const sol::object sated = options.raw_get<sol::object>( "sated" );
    if( sated.get_type() == sol::type::string ) {
        json.member( "sated", sated.as<std::string>() );
    } else if( sated.get_type() == sol::type::number ) {
        json.member( "sated", sated.as<int>() );
    }
    write_item_ids( json, options, { { "satisfying_effects", "satisfying_effects" } } );
}

namespace
{
void write_static_profession_text( native_flex_writer &json, const sol::table &options,
                                   const char *field )
{
    const sol::object text = options.raw_get<sol::object>( field );
    if( text.get_type() == sol::type::nil ) {
        return;
    }
    if( text.get_type() == sol::type::string ) {
        json.member( field, text.as<std::string>() );
        return;
    }
    const sol::table gendered = text.as<sol::table>();
    json.member( field );
    json.start_object();
    for( const char *gender : {
             "male", "female"
         } ) {
        json.member( gender, gendered.get<std::string>( gender ) );
    }
    json.end_object();
}
} // namespace

void write_static_spawn_entry( native_flex_writer &json, const sol::object &value )
{
    if( value.get_type() == sol::type::string ) {
        json.write( value.as<std::string>() );
        return;
    }
    const sol::table entry = value.as<sol::table>();
    json.start_object();
    write_item_fields<std::string>( json, entry, {
        { "item", "item" }, { "group", "group" }, { "variant", "variant" },
        { "ammo_item", "ammo-item" }, { "container_item", "container-item" },
        { "entry_wrapper", "entry-wrapper" }
    } );
    write_placement_member<int>( json, entry, "probability", "prob" );
    write_item_ids( json, entry, { { "custom_flags", "custom-flags" } } );
    write_static_string_or_ids( json, entry, "contents_items", "contents-item" );
    write_static_string_or_ids( json, entry, "contents_groups", "contents-group" );
    for( const char *field : {
             "count", "charges", "damage"
         } ) {
        write_mapgen_range( json, field, entry.raw_get<sol::object>( field ) );
    }
    json.end_object();
}

namespace
{
void write_static_profession_legacy_item( native_flex_writer &json, const sol::object &value )
{
    if( value.get_type() == sol::type::string ) {
        json.write( value.as<std::string>() );
        return;
    }
    const sol::table entry = value.as<sol::table>();
    json.start_array();
    json.write( entry.get<std::string>( "item" ) );
    json.write( entry.get<std::string>( "snippet" ) );
    json.end_array();
}

void write_static_profession_loadout( native_flex_writer &json, const sol::table &loadout )
{
    if( const auto legacy = loadout.get<sol::optional<sol::table>>( "legacy" ) ) {
        write_static_values<sol::object>( json, *legacy, "legacy", write_static_profession_legacy_item );
        return;
    }
    json.start_object();
    write_item_fields<int>( json, loadout, { { "ammo_chance", "ammo" }, { "magazine_chance", "magazine" } } );
    for( const char *field : {
             "entries", "items"
         } ) {
        if( const auto entries = loadout.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            write_static_values<sol::object>( json, *entries, field, write_static_spawn_entry );
        }
    }
    json.end_object();
}

void write_static_profession_skill( native_flex_writer &json, const sol::table &skill )
{
    json.start_object();
    json.member( "name", skill.get<std::string>( "id" ) );
    json.member( "level", skill.get<int>( "level" ) );
    json.end_object();
}

void write_static_mission_phase( native_flex_writer &json, const sol::table &options,
                                 const char *field,
                                 const char *native, const std::string &source )
{
    const sol::object phase = options.raw_get<sol::object>( field );
    if( phase.get_type() == sol::type::nil ) {
        return;
    }
    if( phase.get_type() == sol::type::string ) {
        json.member( native, phase.as<std::string>() );
        return;
    }
    const sol::table rules = phase.as<sol::table>();
    json.member( native );
    json.start_object();
    detail::mission_phase_handlers handlers;
    auto actions = read_static_dialogue_actions( rules, source, &handlers );
    if( !actions ) {
        write_static_dialogue_native_actions( json, rules, "mission phase" );
    }
    if( const auto rewards = rules.get<sol::optional<sol::table>>( "item_rewards" ) ) {
        if( !actions ) {
            actions.emplace();
        }
        const std::size_t count = checked_dense_array_size( *rewards, "mission item rewards",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            actions->set_effect( read_static_mission_reward( rewards->raw_get<sol::table>( i ) ) );
        }
    }
    if( actions ) {
        json.member( "//ccb_lua_mission_actions", detail::stage_mission_actions( std::move( *actions ),
                std::move( handlers ) ) );
    }
    write_static_string_or_ids( json, rules, "before_rewards", "//ccb_lua_mission_before_rewards" );
    write_static_string_or_ids( json, rules, "handler", "//ccb_lua_mission_handler" );
    write_static_string_or_ids( json, rules, "reveal_terrain", "reveal_om_ter" );
    if( const auto target = rules.get<sol::optional<sol::table>>( "target" ) ) {
        if( rules.raw_get<sol::object>( "reveal_terrain" ).get_type() != sol::type::nil ) {
            throw std::invalid_argument( "mission phase cannot both reveal terrain and assign a target" );
        }
        json.member( "assign_mission_target" );
        json.start_object();
        write_item_fields<std::string>( json, *target, {
            { "terrain", "om_terrain" }, { "match", "om_terrain_match_type" },
            { "special", "om_special" }, { "replace_terrain", "om_terrain_replace" }
        } );
        write_item_fields<int>( json, *target, {
            { "reveal_radius", "reveal_radius" }, { "min_distance", "min_distance" },
            { "search_range", "search_range" }, { "z", "z" }
        } );
        write_item_fields<bool>( json, *target, {
            { "random", "random" }, { "must_see", "must_see" }, { "cant_see", "cant_see" }
        } );
        if( const auto position = target->get<sol::optional<std::string>>( "global_position" ) ) {
            json.member( "var" );
            json.start_object();
            json.member( "global_val", *position );
            json.end_object();
        }
        json.end_object();
    }
    write_static_catalog_array( json, rules, "map_updates", "update_mapgen",
    []( native_flex_writer & out, const sol::table & update ) {
        const auto layout = update.get<sol::optional<sol::table>>( "layout" );
        const auto id = update.get<sol::optional<std::string>>( "id" );
        if( layout.has_value() == id.has_value() ) {
            throw std::invalid_argument( "mission map update requires exactly one of layout or id" );
        }
        out.start_object();
        write_placement_member<std::string>( out, update, "terrain", "om_terrain" );
        if( layout ) {
            write_static_mapgen_layout_fields( out, *layout, std::numeric_limits<std::size_t>::max() );
        } else {
            out.member( "mapgen_update_id", *id );
        }
        out.end_object();
    } );
    json.end_object();
}
} // namespace

void write_static_mission( native_flex_writer &json, const sol::table &options,
                           const std::string &source )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" }, { "goal", "goal" },
        { "item", "item" }, { "item_group", "item_group" }, { "required_container", "required_container" },
        { "empty_container", "empty_container" }, { "monster_type", "monster_type" },
        { "monster_species", "monster_species" }, { "destination", "destination" },
        { "followup", "followup" }, { "place", "place" }, { "complete_when", "//ccb_lua_mission_goal" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<int>( json, options, {
        { "difficulty", "difficulty" }, { "value", "value" }, { "item_count", "count" },
        { "monster_kill_goal", "monster_kill_goal" }
    } );
    write_item_fields<bool>( json, options, {
        { "urgent", "urgent" }, { "generic_rewards", "has_generic_rewards" },
        { "invisible_on_complete", "invisible_on_complete" }, { "remove_container", "remove_container" }
    } );
    write_item_ids( json, options, { { "origins", "origins" } } );
    if( const auto lines = options.get<sol::optional<sol::table>>( "dialogue" ) ) {
        json.member( "dialogue" );
        json.start_object();
        for( const char *line : {
                 "describe", "offer", "accepted", "rejected", "advice", "inquire",
                 "success", "success_lie", "failure"
             } ) {
            write_item_text( json, line, lines->raw_get<sol::object>( line ), false );
        }
        json.end_object();
    }
    write_static_string_or_ids( json, options, "deadline", "deadline" );
    write_static_mission_phase( json, options, "start", "start", source );
    write_static_mission_phase( json, options, "finish", "end", source );
    write_static_mission_phase( json, options, "failure", "fail", source );
}

namespace
{
void write_static_scenario_lists( native_flex_writer &json, const sol::table &options )
{
    write_item_ids( json, options, {
        { "professions", "professions" }, { "hobbies", "hobbies" }, { "traits", "traits" },
        { "forced_traits", "forced_traits" }, { "forbidden_traits", "forbidden_traits" },
        { "locations", "allowed_locs" }, { "flags", "flags" }, { "missions", "missions" }
    } );
}
} // namespace

void write_static_scenario( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "name", "name" }, { "description", "description" }, { "start_name", "start_name" },
        { "map_extra", "map_extra" }, { "vehicle", "vehicle" }, { "requirement", "requirement" }
    } );
    write_item_fields<bool>( json, options, {
        { "blacklist_professions", "blacklist_professions" }, { "add_professions", "add_professions" },
        { "whitelist_hobbies", "whitelist_hobbies" }, { "hard_requirement", "hard_requirement" },
        { "reveal_locale", "reveal_locale" }
    } );
    write_item_fields<int>( json, options, {
        { "points", "points" }, { "initial_visibility", "distance_initial_visibility" }
    } );
    write_static_scenario_lists( json, options );
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto lists = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            write_static_scenario_lists( json, *lists );
            json.end_object();
        }
    }
    for( const char *field : {
             "start_of_cataclysm", "start_of_game"
         } ) {
        if( const auto date = options.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            json.start_object();
            write_item_fields<int>( json, *date, { { "hour", "hour" }, { "day", "day" }, { "year", "year" } } );
            write_placement_member<std::string>( json, *date, "season", "season" );
            json.end_object();
        }
    }
    if( const auto offset = options.get<sol::optional<sol::table>>( "origin_offset" ) ) {
        json.member( "origin_offset" );
        json.start_array();
        json.write( offset->get<int>( "x" ) );
        json.write( offset->get<int>( "y" ) );
        json.end_array();
    }
    write_static_catalog_array( json, options, "surround_groups", "surround_groups",
    []( native_flex_writer & out, const sol::table & group ) {
        out.start_array();
        out.write( group.get<std::string>( "group" ) );
        out.write( group.get<double>( "expected_points" ) );
        out.end_array();
    } );
}

void write_static_profession( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_static_profession_text( json, options, "name" );
    write_static_profession_text( json, options, "description" );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "subtype", "subtype" },
        { "npc_background", "npc_background" }, { "vehicle", "vehicle" }, { "no_bonus", "no_bonus" }
    } );
    write_item_fields<int>( json, options, {
        { "points", "points" }, { "age_lower", "age_lower" }, { "age_upper", "age_upper" },
        { "starting_cash", "starting_cash" }, { "martial_art_choice_count", "starting_styles_choices_amount" }
    } );
    write_item_fields<bool>( json, options, {
        { "allow_npc", "chargen_allow_npc" }, { "hobbies_whitelist", "whitelist_hobbies" },
        { "hard_requirement", "hard_requirement" }
    } );
    write_item_ids( json, options, {
        { "flags", "flags" }, { "bionics", "CBMs" }, { "proficiencies", "proficiencies" },
        { "recipes", "recipes" }, { "traits", "traits" }, { "forbidden_traits", "forbidden_traits" },
        { "hobbies", "hobbies" }, { "martial_arts", "starting_styles" },
        { "martial_art_choices", "starting_styles_choices" }, { "missions", "missions" }
    } );
    write_static_string_or_ids( json, options, "requirements", "requirement" );
    write_static_catalog_array( json, options, "skills", "skills", write_static_profession_skill );
    write_static_catalog_array( json, options, "addictions", "addictions",
    []( native_flex_writer & out, const sol::table & addiction ) {
        out.start_object();
        out.member( "type", addiction.get<std::string>( "id" ) );
        out.member( "intensity", addiction.get<int>( "intensity" ) );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "pets", "pets",
    []( native_flex_writer & out, const sol::table & pet ) {
        out.start_object();
        out.member( "name", pet.get<std::string>( "monster" ) );
        out.member( "amount", pet.get<int>( "count" ) );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "spells", "spells",
    []( native_flex_writer & out, const sol::table & spell ) {
        out.start_object();
        out.member( "id", spell.get<std::string>( "id" ) );
        out.member( "level", spell.get<int>( "level" ) );
        out.end_object();
    } );
    if( const auto items = options.get<sol::optional<sol::table>>( "items" ) ) {
        json.member( "items" );
        json.start_object();
        for( const char *gender : {
                 "both", "male", "female"
             } ) {
            if( const auto loadout = items->get<sol::optional<sol::table>>( gender ) ) {
                json.member( gender );
                write_static_profession_loadout( json, *loadout );
            }
        }
        json.end_object();
    }
    if( const auto skills = options.get<sol::optional<sol::table>>( "extend_skills" ) ) {
        json.member( "extend" );
        json.start_object();
        json.member( "skills" );
        write_static_values<sol::table>( json, *skills, "extend_skills", write_static_profession_skill );
        json.end_object();
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
