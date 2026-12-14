#include "scripting/lua_platform/loader/static_writers.h"

#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

void write_static_achievement( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_ids( json, options, { { "hidden_by", "hidden_by" } } );
    write_placement_member<bool>( json, options, "manual", "manually_given" );
    if( const auto limit = options.get<sol::optional<sol::table>>( "time_limit" ) ) {
        json.member( "time_constraint" );
        json.start_object();
        json.member( "since", limit->get<std::string>( "since" ) );
        json.member( "is", limit->get<std::string>( "comparison" ) );
        json.member( "target", limit->get<std::string>( "duration" ) );
        json.end_object();
    }
    write_static_catalog_array( json, options, "requirements", "requirements",
    []( native_flex_writer & out, const sol::table & requirement ) {
        out.start_object();
        out.member( "event_statistic", requirement.get<std::string>( "statistic" ) );
        out.member( "is", requirement.get<std::string>( "comparison" ) );
        write_placement_member<std::string>( out, requirement, "visibility", "visible" );
        write_item_text( out, "description", requirement.raw_get<sol::object>( "description" ), false );

        const sol::object target = requirement.raw_get<sol::object>( "target" );
        if( target.get_type() == sol::type::table ) {
            const sol::table value = target.as<sol::table>();
            out.member( "target" );
            out.start_array();
            out.write( value.get<std::string>( "type" ) );
            out.write( value.get<std::string>( "value" ) );
            out.end_array();
        } else if( target.get_type() == sol::type::boolean ) {
            out.member( "target", target.as<bool>() );
        } else if( target.get_type() != sol::type::nil ) {
            if( !target.is<int>() ) {
                throw std::invalid_argument( "achievement target requires an integer, boolean, or typed value" );
            }
            out.member( "target", target.as<int>() );
        }
        out.end_object();
    } );
}

void write_static_technique( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "cooldown", "cooldown" }, { "aoe", "aoe" },
        { "grapple_action", "grapple_action" }, { "grapple_cooldown", "grapple_cooldown" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_placement_member<std::string>( json, options, "when", "//ccb_lua_combat_predicate" );
    write_static_native_text( json, options, "condition_description", "condition_desc" );
    write_placement_member<std::string>( json, options, "on_apply", "//ccb_lua_technique_on_apply" );
    if( const auto messages = options.get<sol::optional<sol::table>>( "messages" ) ) {
        json.member( "messages" );
        write_static_values<sol::object>( json, *messages, "technique messages",
        []( native_flex_writer & out, const sol::object & message ) {
            write_item_text_value( out, "technique message", message, false );
        } );
    }
    write_item_fields<bool>( json, options, {
        { "crit_tec", "crit_tec" }, { "crit_ok", "crit_ok" }, { "wall_adjacent", "wall_adjacent" },
        { "reach_tec", "reach_tec" }, { "reach_ok", "reach_ok" },
        { "manual_activation", "manual_activation" }, { "needs_ammo", "needs_ammo" },
        { "defensive", "defensive" }, { "disarms", "disarms" }, { "take_weapon", "take_weapon" },
        { "side_switch", "side_switch" }, { "dummy", "dummy" },
        { "dodge_counter", "dodge_counter" }, { "block_counter", "block_counter" },
        { "miss_recovery", "miss_recovery" }, { "grab_break", "grab_break" },
        { "knockback_follow", "knockback_follow" }, { "unarmed_allowed", "unarmed_allowed" },
        { "melee_allowed", "melee_allowed" }, { "strictly_unarmed", "strictly_unarmed" }
    } );
    write_item_fields<int>( json, options, {
        { "weighting", "weighting" }, { "repeat_min", "repeat_min" }, { "repeat_max", "repeat_max" },
        { "down_dur", "down_dur" }, { "stun_dur", "stun_dur" }, { "knockback_dist", "knockback_dist" },
        { "grapple_power", "grapple_power" }, { "grapple_stamina", "grapple_stamina" }
    } );
    write_placement_member<double>( json, options, "knockback_spread", "knockback_spread" );
    write_item_ids( json, options, {
        { "attack_vectors", "attack_vectors" }, { "flags", "flags" },
        { "weapon_categories", "weapon_categories_allowed" },
        { "required_buffs_all", "required_buffs_all" }, { "required_buffs_any", "required_buffs_any" },
        { "forbidden_buffs_all", "forbidden_buffs_all" }, { "forbidden_buffs_any", "forbidden_buffs_any" },
        { "required_weapon_flags", "req_flags" }, { "required_char_flags", "required_char_flags" },
        { "required_char_flags_all", "required_char_flags_all" },
        { "forbidden_char_flags", "forbidden_char_flags" }
    } );
    write_static_catalog_array( json, options, "skills", "skill_requirements",
    []( native_flex_writer & out, const sol::table & requirement ) {
        out.start_object();
        out.member( "name", requirement.get<std::string>( "id" ) );
        out.member( "level", requirement.get<int>( "level" ) );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "weapon_damage", "weapon_damage_requirements",
    []( native_flex_writer & out, const sol::table & requirement ) {
        out.start_object();
        out.member( "type", requirement.get<std::string>( "type" ) );
        out.member( "min", requirement.get<int>( "minimum" ) );
        out.end_object();
    } );
    const auto bonus = []( native_flex_writer & out, const sol::table & entry ) {
        out.start_object();
        out.member( "stat", entry.get<std::string>( "stat" ) );
        out.member( "scale", entry.get<double>( "scale" ) );
        write_item_fields<std::string>( out, entry, {
            { "damage_type", "type" }, { "scaling_stat", "scaling-stat" }
        } );
        out.end_object();
    };
    write_static_catalog_array( json, options, "flat_bonuses", "flat_bonuses", bonus );
    write_static_catalog_array( json, options, "mult_bonuses", "mult_bonuses", bonus );
    write_static_catalog_array( json, options, "effects", "tech_effects",
    []( native_flex_writer & out, const sol::table & effect ) {
        out.start_object();
        out.member( "id", effect.get<std::string>( "id" ) );
        write_item_fields<int>( out, effect, { { "duration_turns", "duration" }, { "chance", "chance" } } );
        write_item_fields<bool>( out, effect, { { "permanent", "permanent" }, { "on_damage", "on_damage" } } );
        write_placement_member<std::string>( out, effect, "required_flag", "req_flag" );
        write_placement_member<std::string>( out, effect, "when", "//ccb_lua_combat_predicate" );
        write_static_native_text( out, effect, "message", "message" );
        out.end_object();
    } );
}

namespace
{
void write_static_martial_art_buff( native_flex_writer &json, const sol::table &buff )
{
    json.start_object();
    write_item_fields<std::string>( json, buff, { { "id", "id" } } );
    write_item_text( json, "name", buff.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", buff.raw_get<sol::object>( "description" ), false );
    const sol::object duration = buff.raw_get<sol::object>( "buff_duration" );
    if( duration.get_type() == sol::type::string ) {
        json.member( "buff_duration", duration.as<std::string>() );
    } else if( duration.get_type() == sol::type::number ) {
        json.member( "buff_duration", duration.as<int>() );
    }
    write_item_fields<int>( json, buff, {
        { "max_stacks", "max_stacks" }, { "bonus_dodges", "bonus_dodges" },
        { "free_dodges", "free_dodges" }, { "bonus_blocks", "bonus_blocks" }
    } );
    write_item_fields<bool>( json, buff, {
        { "persists", "persists" }, { "quiet", "quiet" }, { "stealthy", "stealthy" },
        { "melee_bash_damage_cap_bonus", "melee_bash_damage_cap_bonus" },
        { "unarmed_allowed", "unarmed_allowed" }, { "melee_allowed", "melee_allowed" },
        { "strictly_unarmed", "strictly_unarmed" }, { "wall_adjacent", "wall_adjacent" }
    } );
    const sol::object weapon_cats = buff.raw_get<sol::object>( "weapon_categories_allowed" );
    if( weapon_cats.get_type() == sol::type::string ) {
        json.member( "weapon_categories_allowed", weapon_cats.as<std::string>() );
    } else if( weapon_cats.get_type() == sol::type::table ) {
        json.member( "weapon_categories_allowed",
                     bounded_string_array( weapon_cats.as<sol::table>(),
                                           "weapon_categories_allowed",
                                           std::numeric_limits<std::size_t>::max(),
                                           "martial art buff" ) );
    }
    write_item_ids( json, buff, {
        { "flags", "flags" }, { "required_buffs_all", "required_buffs_all" },
        { "required_buffs_any", "required_buffs_any" },
        { "forbidden_buffs_all", "forbidden_buffs_all" },
        { "forbidden_buffs_any", "forbidden_buffs_any" },
        { "req_flags", "req_flags" }, { "required_char_flags", "required_char_flags" },
        { "required_char_flags_all", "required_char_flags_all" },
        { "forbidden_char_flags", "forbidden_char_flags" }
    } );
    write_static_catalog_array( json, buff, "skill_requirements", "skill_requirements",
    []( native_flex_writer & out, const sol::table & req ) {
        out.start_object();
        if( const auto name = req.get<sol::optional<std::string>>( "name" ) ) {
            out.member( "name", *name );
        } else {
            out.member( "name", req.get<std::string>( "id" ) );
        }
        out.member( "level", req.get<int>( "level" ) );
        out.end_object();
    } );
    write_static_catalog_array( json, buff, "weapon_damage_requirements",
                                "weapon_damage_requirements",
    []( native_flex_writer & out, const sol::table & req ) {
        out.start_object();
        out.member( "type", req.get<std::string>( "type" ) );
        if( const auto min_val = req.get<sol::optional<int>>( "min" ) ) {
            out.member( "min", *min_val );
        } else {
            out.member( "min", req.get<int>( "minimum" ) );
        }
        out.end_object();
    } );
    const auto write_bonus = []( native_flex_writer & out, const sol::table & entry ) {
        out.start_object();
        out.member( "stat", entry.get<std::string>( "stat" ) );
        out.member( "scale", entry.get<double>( "scale" ) );
        if( const auto dtype = entry.get<sol::optional<std::string>>( "type" ) ) {
            out.member( "type", *dtype );
        } else {
            write_placement_member<std::string>( out, entry, "damage_type", "type" );
        }
        if( const auto scaling = entry.get<sol::optional<std::string>>( "scaling_stat" ) ) {
            out.member( "scaling-stat", *scaling );
        } else {
            write_placement_member<std::string>( out, entry, "scaling-stat", "scaling-stat" );
        }
        out.end_object();
    };
    write_static_catalog_array( json, buff, "flat_bonuses", "flat_bonuses", write_bonus );
    write_static_catalog_array( json, buff, "mult_bonuses", "mult_bonuses", write_bonus );
    json.end_object();
}
} // namespace

void write_static_martial_art( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "copy_from", "copy-from" }, { "primary_skill", "primary_skill" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    if( const auto initiate = options.get<sol::optional<sol::table>>( "initiate" ) ) {
        json.member( "initiate" );
        write_static_values<sol::object>( json, *initiate, "martial art initiate",
        []( native_flex_writer & out, const sol::object & msg ) {
            write_item_text_value( out, "martial art initiate", msg, false );
        } );
    }
    write_static_catalog_array( json, options, "autolearn", "autolearn",
    []( native_flex_writer & out, const sol::table & entry ) {
        out.start_array();
        if( const auto skill = entry.get<sol::optional<std::string>>( "skill" ) ) {
            out.write( *skill );
            out.write( entry.get<int>( "level" ) );
        } else if( const auto id = entry.get<sol::optional<std::string>>( "id" ) ) {
            out.write( *id );
            out.write( entry.get<int>( "level" ) );
        } else {
            out.write( entry.get<std::string>( 1 ) );
            out.write( entry.get<int>( 2 ) );
        }
        out.end_array();
    } );
    write_item_fields<int>( json, options, {
        { "priority", "priority" }, { "learn_difficulty", "learn_difficulty" },
        { "leg_block", "leg_block" }, { "arm_block", "arm_block" },
        { "nonstandard_block", "nonstandard_block" }
    } );
    write_item_fields<bool>( json, options, {
        { "teachable", "teachable" }, { "strictly_melee", "strictly_melee" },
        { "strictly_unarmed", "strictly_unarmed" }, { "allow_all_weapons", "allow_all_weapons" },
        { "force_unarmed", "force_unarmed" },
        { "prevent_weapon_blocking", "prevent_weapon_blocking" },
        { "arm_block_with_bio_armor_arms", "arm_block_with_bio_armor_arms" },
        { "leg_block_with_bio_armor_legs", "leg_block_with_bio_armor_legs" }
    } );
    write_item_ids( json, options, {
        { "techniques", "techniques" }, { "weapons", "weapons" },
        { "weapon_category", "weapon_category" }
    } );
    for( const char *buff_list : {
             "static_buffs", "onmove_buffs", "onpause_buffs", "onhit_buffs", "onattack_buffs",
             "ondodge_buffs", "onblock_buffs", "ongethit_buffs", "onmiss_buffs",
             "oncrit_buffs", "onkill_buffs"
         } ) {
        write_static_catalog_array( json, options, buff_list, buff_list,
                                    write_static_martial_art_buff );
    }
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto op = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            write_item_ids( json, *op, {
                { "weapons", "weapons" }, { "techniques", "techniques" },
                { "weapon_category", "weapon_category" }
            } );
            json.end_object();
        }
    }
}

namespace
{
void write_static_spell_energy( native_flex_writer &json, const sol::table &options )
{
    const sol::object energy = options.raw_get<sol::object>( "energy_source" );
    if( energy.is<std::string>() ) {
        json.member( "energy_source", energy.as<std::string>() );
    } else if( energy.get_type() != sol::type::nil ) {
        json.member( "energy_source" );
        json.start_object();
        const sol::table source = energy.as<sol::table>();
        json.member( "type", source.get<std::string>( "source" ) );
        write_item_fields<std::string>( json, source, { { "vitamin", "vitamin" }, { "color", "color" } } );
        json.end_object();
    }
}
} // namespace

void write_static_magic_type( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "on_failure", "//ccb_lua_magic_type_failure" }
    } );
    const auto level = options.get<sol::optional<std::string>>( "get_level_formula" );
    const auto exp = options.get<sol::optional<std::string>>( "exp_for_level_formula" );
    const auto casting_xp = options.get<sol::optional<std::string>>( "casting_xp_formula" );
    const auto failure_chance = options.get<sol::optional<std::string>>( "failure_chance_formula" );
    if( level || exp || casting_xp || failure_chance ) {
        json.member( "//ccb_lua_magic_type_formulas" );
        json.start_object();
        if( level ) {
            json.member( "level_for_experience", *level );
        }
        if( exp ) {
            json.member( "experience_for_level", *exp );
        }
        if( casting_xp ) {
            json.member( "casting_experience", *casting_xp );
        }
        if( failure_chance ) {
            json.member( "failure_chance", *failure_chance );
        }
        json.end_object();
    }
    write_static_spell_energy( json, options );
    write_static_string_or_ids( json, options, "cannot_cast_flags", "cannot_cast_flags" );
    write_static_native_text( json, options, "cannot_cast_message", "cannot_cast_message" );
    write_placement_member<int>( json, options, "max_book_level", "max_book_level" );
    write_item_fields<double>( json, options, {
        { "failure_cost_fraction", "failure_cost_percent" }, { "failure_experience_fraction", "failure_exp_percent" }
    } );
}

namespace
{

std::map<std::string, std::string> write_static_spell_stats( native_flex_writer &json,
        const sol::table &options )
{
    std::map<std::string, std::string> stat_handlers;
    for( const char *stat : {
             "field_chance", "min_field_intensity", "field_intensity_increment", "max_field_intensity",
             "field_intensity_variance", "min_accuracy", "accuracy_increment", "max_accuracy",
             "min_damage", "damage_increment", "max_damage", "min_range", "range_increment", "max_range",
             "min_aoe", "aoe_increment", "max_aoe", "min_dot", "dot_increment", "max_dot", "min_duration",
             "duration_increment", "max_duration", "min_pierce", "pierce_increment", "max_pierce",
             "min_bash_scaling", "bash_scaling_increment", "max_bash_scaling", "base_energy_cost",
             "final_energy_cost", "energy_increment", "difficulty", "multiple_projectiles", "max_level",
             "base_casting_time", "final_casting_time", "casting_time_increment"
         } ) {
        const sol::object value = options.raw_get<sol::object>( stat );
        if( value.get_type() == sol::type::nil ) {
            continue;
        }
        double fallback;
        if( value.get_type() == sol::type::table ) {
            const sol::table provider = value.as<sol::table>();
            stat_handlers.emplace( stat, provider.get<std::string>( "handler" ) );
            fallback = provider.get<double>( "fallback" );
        } else if( value.get_type() == sol::type::number ) {
            fallback = value.as<double>();
        } else {
            throw std::invalid_argument( std::string( "expected a spell stat number or handler: " ) + stat );
        }
        if( !std::isfinite( fallback ) ) {
            throw std::invalid_argument( std::string( "ordered spell stat must be a finite number: " ) + stat );
        }
        json.member( stat, fallback );
    }
    return stat_handlers;
}

void write_static_spell_lua_metadata( native_flex_writer &json, const sol::table &options,
                                      const std::string &source,
                                      const std::map<std::string, std::string> &stat_handlers )
{
    const auto impact = options.get<sol::optional<std::string>>( "impact_handler" );
    const auto caster = options.get<sol::optional<std::string>>( "caster_when" );
    const auto target = options.get<sol::optional<std::string>>( "target_when" );
    const auto get_level = options.get<sol::optional<std::string>>( "get_level_formula" );
    const auto exp_for_level = options.get<sol::optional<std::string>>( "exp_for_level_formula" );
    if( !impact && !caster && !target && !get_level && !exp_for_level && stat_handlers.empty() ) {
        return;
    }
    json.member( "//ccb_lua_spell" );
    json.start_object();
    if( impact ) {
        json.member( "impact", *impact );
    }
    if( caster ) {
        json.member( "caster", *caster );
    }
    if( target ) {
        json.member( "target", *target );
    }
    if( get_level || exp_for_level ) {
        json.member( "formula_mod", source );
    }
    if( get_level ) {
        json.member( "level_for_experience", *get_level );
    }
    if( exp_for_level ) {
        json.member( "experience_for_level", *exp_for_level );
    }
    if( !stat_handlers.empty() ) {
        json.member( "stats", stat_handlers );
    }
    json.end_object();
}

} // namespace

void write_static_spell( native_flex_writer &json, const sol::table &options,
                         const std::string &source )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "skill", "skill" }, { "components", "components" }, { "sound_type", "sound_type" },
        { "sound_id", "sound_id" }, { "sound_variant", "sound_variant" }, { "shape", "shape" },
        { "effect_data", "effect_str" }, { "explosion_light", "explosion_light" },
        { "field", "field_id" }, { "spell_class", "spell_class" }, { "damage_type", "damage_type" },
        { "magic_type", "magic_type" }
    } );
    const auto impact = options.get<sol::optional<std::string>>( "impact_handler" );
    if( const auto effect = options.get<sol::optional<std::string>>( "effect" ) ) {
        if( impact ) {
            throw std::invalid_argument( "an ordered spell may specify either effect or impact_handler" );
        }
        if( *effect == "effect_on_condition" ) {
            throw std::invalid_argument( "ordered spell definitions require a native spell effect" );
        }
        json.member( "effect", *effect );
    }
    for( const char *field : {
             "name", "description", "message", "sound_description",
             "caster_condition_fail_message", "target_condition_fail_message"
         } ) {
        write_item_text( json, field, options.raw_get<sol::object>( field ), false );
    }
    write_item_fields<bool>( json, options, {
        { "teachable", "teachable" }, { "sound_ambient", "sound_ambient" }
    } );
    write_placement_member<int>( json, options, "max_book_level", "max_book_level" );
    const std::map<std::string, std::string> stat_handlers =
        write_static_spell_stats( json, options );
    write_static_spell_lua_metadata( json, options, source, stat_handlers );
    write_item_ids( json, options, {
        { "valid_targets", "valid_targets" }, { "targeted_monsters", "targeted_monster_ids" },
        { "targeted_species", "targeted_monster_species" }, { "ignored_species", "ignored_monster_species" },
        { "affected_bodyparts", "affected_body_parts" }
    } );
    write_static_string_or_ids( json, options, "flags", "flags" );
    if( const auto flags = options.get<sol::optional<sol::table>>( "extend_flags" ) ) {
        json.member( "extend" );
        json.start_object();
        json.member( "flags", bounded_string_array( *flags, "extend_flags",
                std::numeric_limits<std::size_t>::max(), "static spell" ) );
        json.end_object();
    }
    write_static_spell_energy( json, options );
    if( const auto channel = options.get<sol::optional<sol::table>>( "channel" ) ) {
        json.member( "channel_data" );
        json.start_object();
        write_placement_member<int>( json, *channel, "turns", "max_channel_turns" );
        write_item_fields<std::string>( json, *channel, {
            { "spell", "channel_spell" }, { "end_spell", "channel_end_spell" },
            { "interrupt_spell", "channel_interrupt_spell" }
        } );
        write_placement_member<bool>( json, *channel, "uses_energy", "channel_uses_energy" );
        json.end_object();
    }
    write_static_catalog_array( json, options, "extra_spells", "extra_effects",
    []( native_flex_writer & out, const sol::table & spell ) {
        out.start_object();
        out.member( "id", spell.get<std::string>( "spell" ) );
        write_placement_member<bool>( out, spell, "self", "hit_self" );
        write_item_fields<int>( out, spell, {
            { "min_level", "min_level" }, { "max_level", "max_level" }, { "once_in", "once_in" }
        } );
        write_item_text( out, "message", spell.raw_get<sol::object>( "message" ), false );
        write_item_text( out, "npc_message", spell.raw_get<sol::object>( "npc_message" ), false );
        out.end_object();
    } );
    if( const auto learned = options.get<sol::optional<sol::table>>( "learned_spells" ) ) {
        json.member( "learn_spells" );
        json.start_object();
        const std::size_t count = checked_dense_array_size( *learned, "learned_spells",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table spell = learned->raw_get<sol::table>( index );
            json.member( spell.get<std::string>( "spell" ), spell.get<int>( "level" ) );
        }
        json.end_object();
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
