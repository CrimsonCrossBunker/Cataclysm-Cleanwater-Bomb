#include "scripting/lua_platform/loader/static_writers.h"

#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{
void write_static_monster_spell( native_flex_writer &json, const sol::table &options,
                                 const char *field,
                                 const char *native )
{
    if( const auto spell = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_object();
        json.member( "id", spell->get<std::string>( "id" ) );
        write_item_fields<int>( json, *spell, {
            { "once_in", "once_in" }, { "min_level", "min_level" }, { "max_level", "max_level" },
        } );
        write_placement_member<bool>( json, *spell, "hit_self", "hit_self" );
        write_item_text( json, "message", spell->raw_get<sol::object>( "message" ), false );
        write_item_text( json, "npc_message", spell->raw_get<sol::object>( "npc_message" ), false );
        json.end_object();
    }
}

void write_static_monster_effect_list( native_flex_writer &json, const sol::table &options,
                                       const char *field,
                                       const char *native )
{
    if( const auto effects = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_array();
        for( std::size_t i = 1, count = effects->size(); i <= count; ++i ) {
            const sol::table effect = effects->raw_get<sol::table>( i );
            json.start_object();
            json.member( "id", effect.get<std::string>( "id" ) );
            write_item_fields<bool>( json, effect, {
                { "permanent", "permanent" }, { "affect_hit_body_part", "affect_hit_bp" },
            } );
            write_placement_member<double>( json, effect, "chance", "chance" );
            write_placement_member<std::string>( json, effect, "body_part", "bp" );
            write_item_text( json, "message", effect.raw_get<sol::object>( "message" ), false );
            write_mapgen_range( json, "duration", effect.raw_get<sol::object>( "duration" ) );
            write_mapgen_range( json, "intensity", effect.raw_get<sol::object>( "intensity" ) );
            json.end_object();
        }
        json.end_array();
    }
}

void write_monster_gun_attack( native_flex_writer &json, const sol::table &gun )
{
    write_item_fields<std::string>( json, gun, { { "weapon", "gun_type" }, { "ammo", "ammo_type" } } );
    write_item_fields<int>( json, gun, {
        { "strength", "fake_str" }, { "dexterity", "fake_dex" }, { "intelligence", "fake_int" },
        { "perception", "fake_per" }, { "max_ammo", "max_ammo" }, { "targeting_cost", "targeting_cost" },
        { "targeting_timeout", "targeting_timeout" }, { "targeting_extension", "targeting_timeout_extend" },
        { "targeting_volume", "targeting_volume" }
    } );
    write_item_fields<bool>( json, gun, {
        { "lock_player", "require_targeting_player" }, { "lock_npc", "require_targeting_npc" },
        { "lock_monster", "require_targeting_monster" }, { "laser_lock", "laser_lock" },
        { "target_moving_vehicles", "target_moving_vehicles" }, { "require_sunlight", "require_sunlight" }
    } );
    for( const auto &[field, native] : {
    item_field{ "description", "description" },
{ "failure_message", "failure_msg" }, { "empty_sound", "no_ammo_sound" },
{ "targeting_sound", "targeting_sound" }
     } ) {
        write_item_text( json, native, gun.raw_get<sol::object>( field ), false );
    }
    if( const auto skills = gun.get<sol::optional<sol::table>>( "skills" ) ) {
        json.member( "fake_skills" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *skills, "monster gun skills",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table skill = skills->raw_get<sol::table>( index );
            json.start_array();
            json.write( skill.get<std::string>( "id" ) );
            json.write( skill.get<int>( "level" ) );
            json.end_array();
        }
        json.end_array();
    }
    if( const auto ranges = gun.get<sol::optional<sol::table>>( "ranges" ) ) {
        json.member( "ranges" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *ranges, "monster gun ranges",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table range = ranges->raw_get<sol::table>( index );
            json.start_array();
            json.write( range.get<int>( "minimum" ) );
            json.write( range.get<int>( "maximum" ) );
            if( const auto mode = range.get<sol::optional<std::string>>( "mode" ) ) {
                json.write( *mode );
            }
            json.end_array();
        }
        json.end_array();
    }
}

void write_monster_attack_cooldown( native_flex_writer &json, const sol::object &cooldown )
{
    if( cooldown.get_type() != sol::type::table ) {
        json.write( cooldown.as<double>() );
        return;
    }
    const sol::table bounds = cooldown.as<sol::table>();
    if( checked_dense_array_size( bounds, "monster attack cooldown", 2 ) != 2 ) {
        throw std::invalid_argument( "monster attack cooldown requires a minimum and a maximum" );
    }
    json.start_array();
    json.write( bounds.raw_get<int>( 1 ) );
    json.write( bounds.raw_get<int>( 2 ) );
    json.end_array();
}
} // namespace

void write_static_monster_attack_fields( native_flex_writer &json, const sol::table &attack,
        const char *kind_field )
{
    const auto kind = attack.get<sol::optional<std::string>>( "kind" );
    if( kind ) {
        if( *kind == "scripted" ) {
            json.member( "//ccb_lua_attack_action", attack.get<std::string>( "action" ) );
        } else if( *kind != "leap" && *kind != "spell" && *kind != "melee" && *kind != "bite" &&
                   *kind != "gun" && *kind != "polymorph_special" ) {
            throw std::invalid_argument( "unknown monster attack kind: " + *kind );
        }
        json.member( kind_field, *kind );
        write_placement_member<std::string>( json, attack, "id", "id" );
    } else {
        json.member( "id", attack.get<std::string>( "id" ) );
    }
    if( const auto gun = attack.get<sol::optional<sol::table>>( "gun" ) ) {
        write_monster_gun_attack( json, *gun );
    }
    write_placement_member<std::string>( json, attack, "form", "mon_id" );
    write_item_fields<bool>( json, attack, {
        { "keep_speed", "poly_keep_speed" }, { "keep_hp", "poly_keep_hp" }, { "keep_anger", "poly_keep_anger" }
    } );
    write_item_fields<int>( json, attack, {
        { "move_cost", "move_cost" }, { "accuracy", "accuracy" }, { "range", "range" },
        { "minimum_hit_size", "hitsize_min" }, { "maximum_hit_size", "hitsize_max" },
        { "throw_strength", "throw_strength" }, { "infection_chance", "infection_chance" },
    } );
    const sol::object cooldown = attack.raw_get<sol::object>( "cooldown" );
    if( cooldown.valid() && cooldown.get_type() != sol::type::nil ) {
        json.member( "cooldown" );
        write_monster_attack_cooldown( json, cooldown );
    }
    write_item_fields<double>( json, attack, {
        { "minimum_damage_multiplier", "min_mul" },
        { "maximum_damage_multiplier", "max_mul" }, { "minimum_range", "min_range" },
        { "maximum_range", "max_range" }, { "minimum_target_distance", "min_consider_range" },
        { "maximum_target_distance", "max_consider_range" },
    } );
    write_item_fields<bool>( json, attack, {
        { "allow_no_target", "allow_no_target" }, { "prefer_leap", "prefer_leap" },
        { "random_leap", "random_leap" }, { "ignore_destination_terrain", "ignore_dest_terrain" },
        { "ignore_destination_danger", "ignore_dest_danger" }, { "no_adjacent", "no_adjacent" },
        { "dodgeable", "dodgeable" }, { "uncanny_dodgeable", "uncanny_dodgeable" },
        { "blockable", "blockable" }, { "effects_require_damage", "effects_require_dmg" },
        { "effects_require_organic", "effects_require_organic" }, { "spread_damage", "spread_damage" },
        { "attack_upper", "attack_upper" }, { "grab", "grab" },
    } );
    write_placement_member<std::string>( json, attack, "when", "//ccb_lua_attack_when" );
    write_placement_member<std::string>( json, attack, "on_hit", "//ccb_lua_attack_hit" );
    if( const auto parts = attack.get<sol::optional<sol::table>>( "body_part_types" ) ) {
        write_mapgen_weighted_choices<int, false>( json, "body_part_types", *parts );
    }
    write_mapgen_range( json, "attack_amount", attack.raw_get<sol::object>( "attack_count" ) );
    write_item_damage( json, attack, "damage", "damage_max_instance" );
    write_static_monster_spell( json, attack, "spell", "spell_data" );
    for( const auto &[field, native] : {
    item_field{ "message", "message" }, { "casting_message", "monster_message" },
{ "avatar_hit", "hit_dmg_u" }, { "avatar_miss", "miss_msg_u" },
{ "avatar_no_damage", "no_dmg_msg_u" }, { "npc_hit", "hit_dmg_npc" },
{ "npc_miss", "miss_msg_npc" }, { "npc_no_damage", "no_dmg_msg_npc" },
{ "avatar_thrown", "throw_msg_u" }, { "npc_thrown", "throw_msg_npc" },
     } ) {
        write_item_text( json, native, attack.raw_get<sol::object>( field ), false );
    }
    for( const auto &[field, native] : {
    item_field{ "effects", "effects" }, { "self_effects", "self_effects" },
{ "self_effects_always", "self_effects_always" }, { "self_effects_on_hit", "self_effects_onhit" },
{ "self_effects_on_damage", "self_effects_ondmg" },
     } ) {
        write_static_monster_effect_list( json, attack, field, native );
    }
    if( const auto grab = attack.get<sol::optional<sol::table>>( "grab_settings" ) ) {
        json.member( "grab_data" );
        json.start_object();
        write_item_fields<int>( json, *grab, {
            { "strength", "grab_strength" }, { "pull_chance", "pull_chance" },
            { "drag_distance", "drag_distance" }, { "drag_deviation", "drag_deviation" },
            { "break_distance", "drag_grab_break_distance" },
        } );
        write_item_fields<double>( json, *grab, {
            { "move_cost_multiplier", "drag_movecost_mod" }, { "pull_weight_ratio", "pull_weight_ratio" },
        } );
        write_item_fields<bool>( json, *grab, {
            { "exclusive", "exclusive_grab" }, { "respect_seatbelts", "respect_seatbelts" },
        } );
        write_placement_member<std::string>( json, *grab, "effect", "grab_effect" );
        json.end_object();
    }
}

namespace
{
void write_static_monster_attacks( native_flex_writer &json, const sol::table &options )
{
    if( const auto attacks = options.get<sol::optional<sol::table>>( "attacks" ) ) {
        json.member( "special_attacks" );
        json.start_array();
        for( std::size_t i = 1, count = attacks->size(); i <= count; ++i ) {
            const sol::table attack = attacks->raw_get<sol::table>( i );
            if( const auto base = attack.get<sol::optional<std::string>>( "reference" ) ) {
                json.start_array();
                json.write( *base );
                write_monster_attack_cooldown( json, attack.raw_get<sol::object>( "cooldown" ) );
                json.end_array();
            } else {
                json.start_object();
                write_static_monster_attack_fields( json, attack, "type" );
                json.end_object();
            }
        }
        json.end_array();
    }
}

void write_static_monster_drop_entries( native_flex_writer &json, const sol::table &entries )
{
    json.start_array();
    for( std::size_t i = 1, count = entries.size(); i <= count; ++i ) {
        const sol::table entry = entries.raw_get<sol::table>( i );
        json.start_object();
        write_item_fields<std::string>( json, entry, { { "item", "item" }, { "group", "group" } } );
        write_placement_member<int>( json, entry, "probability", "prob" );
        for( const char *field : {
                 "count", "charges", "damage"
             } ) {
            write_mapgen_range( json, field, entry.raw_get<sol::object>( field ) );
        }
        json.end_object();
    }
    json.end_array();
}

void write_static_monster_death( native_flex_writer &json, const sol::table &death )
{
    const sol::object drops = death.raw_get<sol::object>( "drops" );
    if( drops.get_type() == sol::type::string ) {
        json.member( "death_drops", drops.as<std::string>() );
    } else if( drops.get_type() == sol::type::table ) {
        const sol::table drop_group = drops.as<sol::table>();
        if( const auto entries = drop_group.get<sol::optional<sol::table>>( "entries" ) ) {
            json.member( "death_drops" );
            write_static_monster_drop_entries( json, *entries );
        } else {
            json.member( "death_drops" );
            json.start_object();
            write_placement_member<std::string>( json, drop_group, "kind", "subtype" );
            if( const auto items = drop_group.get<sol::optional<sol::table>>( "items" ) ) {
                json.member( "items" );
                write_static_monster_drop_entries( json, *items );
            }
            if( const auto groups = drop_group.get<sol::optional<sol::table>>( "groups" ) ) {
                write_mapgen_weighted_choices<int, false>( json, "groups", *groups );
            }
            json.end_object();
        }
    }
    const auto outcome = death.get<sol::optional<sol::table>>( "outcome" );
    if( !outcome ) {
        return;
    }
    json.member( "death_function" );
    json.start_object();
    write_placement_member<std::string>( json, *outcome, "corpse", "corpse_type" );
    write_item_text( json, "message", outcome->raw_get<sol::object>( "message" ), false );
    write_static_monster_spell( json, *outcome, "spell", "effect" );
    json.end_object();
    if( const auto handler = outcome->get<sol::optional<std::string>>( "on_death" ) ) {
        if( handler->empty() ) {
            throw std::invalid_argument( "monster on_death requires a named runtime handler" );
        }
        json.member( "//ccb_lua_monster_death_handler", *handler );
    }
}

void write_static_monster_lifecycle( native_flex_writer &json, const sol::table &options )
{
    const sol::object upgrades = options.raw_get<sol::object>( "upgrade" );
    if( upgrades.get_type() == sol::type::boolean && !upgrades.as<bool>() ) {
        json.member( "upgrades", false );
    } else if( upgrades.get_type() == sol::type::table ) {
        const sol::table upgrade = upgrades.as<sol::table>();
        json.member( "upgrades" );
        json.start_object();
        write_item_fields<int>( json, upgrade, {
            { "half_life", "half_life" }, { "grow_at_age", "age_grow" }, { "spawn_range", "spawn_range" },
        } );
        write_item_fields<std::string>( json, upgrade, {
            { "monster", "into" }, { "monster_group", "into_group" },
        } );
        write_item_fields<bool>( json, upgrade, {
            { "multiple_spawns", "multiple_spawns" }, { "despawn_when_null", "despawn_when_null" },
        } );
        json.end_object();
    }
    if( const auto reproduction = options.get<sol::optional<sol::table>>( "reproduction" ) ) {
        json.member( "reproduction" );
        json.start_object();
        write_placement_member<int>( json, *reproduction, "count", "baby_count" );
        const sol::object interval = reproduction->raw_get<sol::object>( "interval" );
        if( interval.get_type() == sol::type::string ) {
            json.member( "baby_timer", interval.as<std::string>() );
        } else if( interval.get_type() == sol::type::number ) {
            json.member( "baby_timer", interval.as<int>() );
        }
        if( const auto offspring = reproduction->get<sol::optional<sol::table>>( "offspring" ) ) {
            json.member( "baby_type" );
            json.start_object();
            write_item_fields<std::string>( json, *offspring, {
                { "monster", "baby_monster" }, { "monster_group", "baby_monster_group" },
                { "egg", "baby_egg" }, { "egg_group", "baby_egg_group" },
            } );
            json.end_object();
        }
        json.end_object();
    }
    if( const auto biosignature = options.get<sol::optional<sol::table>>( "biosignature" ) ) {
        json.member( "biosignature" );
        json.start_object();
        write_placement_member<std::string>( json, *biosignature, "item", "biosig_item" );
        const sol::object interval = biosignature->raw_get<sol::object>( "interval" );
        if( interval.get_type() == sol::type::string ) {
            json.member( "biosig_timer", interval.as<std::string>() );
        } else if( interval.get_type() == sol::type::number ) {
            json.member( "biosig_timer", interval.as<int>() );
        }
        json.end_object();
    }
}

void write_static_monster_traits( native_flex_writer &json, const sol::table &options )
{
    write_item_ids( json, options, {
        { "flags", "flags" }, { "species", "species" }, { "categories", "categories" },
        { "weakpoint_sets", "weakpoint_sets" },
        { "anger_triggers", "anger_triggers" }, { "fear_triggers", "fear_triggers" },
        { "placate_triggers", "placate_triggers" },
    } );
    if( const auto families = options.get<sol::optional<sol::table>>( "families" ) ) {
        json.member( "families" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *families, "weakpoint families",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::object value = families->raw_get<sol::object>( i );
            if( value.get_type() == sol::type::string ) {
                json.write( value.as<std::string>() );
            } else {
                const sol::table family = value.as<sol::table>();
                json.start_object();
                json.member( "proficiency", family.get<std::string>( "proficiency" ) );
                write_placement_member<std::string>( json, family, "id", "id" );
                write_item_fields<double>( json, family, { { "bonus", "bonus" }, { "penalty", "penalty" } } );
                json.end_object();
            }
        }
        json.end_array();
    }
    if( const auto skills = options.get<sol::optional<sol::table>>( "move_skills" ) ) {
        json.member( "move_skills" );
        json.start_object();
        write_item_fields<int>( json, *skills, {
            { "climb", "climb" }, { "swim", "swim" }, { "dig", "dig" },
        } );
        json.end_object();
    }
}

void write_static_monster_effects( native_flex_writer &json, const sol::table &options )
{
    write_static_monster_effect_list( json, options, "attack_effects", "attack_effs" );
    if( const auto emissions = options.get<sol::optional<sol::table>>( "emissions" ) ) {
        json.member( "emit_fields" );
        json.start_array();
        for( std::size_t i = 1, count = emissions->size(); i <= count; ++i ) {
            const sol::table emission = emissions->raw_get<sol::table>( i );
            json.start_object();
            json.member( "emit_id", emission.get<std::string>( "id" ) );
            json.member( "delay", emission.get<std::string>( "delay" ) );
            json.end_object();
        }
        json.end_array();
    }
    if( const auto regen = options.get<sol::optional<sol::table>>( "regeneration_modifiers" ) ) {
        write_item_keyed_values<int>( json, "regeneration_modifiers", *regen );
    }
}

template<typename T>
void write_static_monster_stat_changes( native_flex_writer &json, const sol::table &change )
{
    write_item_fields<T>( json, change, {
        { "speed", "speed" }, { "hp", "hp" }, { "morale", "morale" },
        { "melee_dice", "melee_dice" }, { "melee_sides", "melee_dice_sides" },
        { "melee_skill", "melee_skill" }, { "dodge", "dodge" }, { "attack_cost", "attack_cost" },
        { "vision_day", "vision_day" }, { "vision_night", "vision_night" },
        { "aggression", "aggression" }, { "regenerates", "regenerates" },
    } );
    if( const auto armor = change.get<sol::optional<sol::table>>( "armor" ) ) {
        write_item_keyed_values<double>( json, "armor", *armor );
    }
    write_item_damage( json, change, "melee_damage", "melee_damage" );
}

void write_static_monster_inheritance( native_flex_writer &json, const sol::table &inheritance )
{
    if( const auto add = inheritance.get<sol::optional<sol::table>>( "add" ) ) {
        json.member( "extend" );
        json.start_object();
        write_static_monster_traits( json, *add );
        write_inline_monster_weakpoints( json, *add );
        write_static_monster_attacks( json, *add );
        if( const auto armor = add->get<sol::optional<sol::table>>( "armor" ) ) {
            write_item_keyed_values<double>( json, "armor", *armor );
        }
        json.end_object();
    }
    if( const auto remove = inheritance.get<sol::optional<sol::table>>( "remove" ) ) {
        json.member( "delete" );
        json.start_object();
        write_static_monster_traits( json, *remove );
        write_item_ids( json, *remove, { { "attacks", "special_attacks" } } );
        if( const auto ids = remove->get<sol::optional<sol::table>>( "weakpoints" ) ) {
            json.member( "weakpoints" );
            json.start_array();
            for( const std::string &id : bounded_string_array( *ids, "weakpoints",
                    std::numeric_limits<std::size_t>::max(), "monster inheritance" ) ) {
                json.start_object();
                json.member( "id", id );
                json.end_object();
            }
            json.end_array();
        }
        json.end_object();
    }
    if( const auto scale = inheritance.get<sol::optional<sol::table>>( "scale" ) ) {
        json.member( "proportional" );
        json.start_object();
        write_static_monster_stat_changes<double>( json, *scale );
        write_item_fields<double>( json, *scale, { { "mass", "weight" }, { "volume", "volume" } } );
        json.end_object();
    }
    if( const auto offset = inheritance.get<sol::optional<sol::table>>( "offset" ) ) {
        json.member( "relative" );
        json.start_object();
        write_static_monster_stat_changes<int>( json, *offset );
        json.end_object();
    }
}
void write_static_monster_combat_and_behavior( native_flex_writer &json,
        const sol::table &options )
{
    if( const auto materials = options.get<sol::optional<sol::table>>( "materials" ) ) {
        write_item_materials( json, *materials, false );
    }
    if( const auto armor = options.get<sol::optional<sol::table>>( "armor" ) ) {
        write_item_keyed_values<double>( json, "armor", *armor );
    }
    if( const auto ammo = options.get<sol::optional<sol::table>>( "starting_ammo" ) ) {
        write_item_keyed_values<int>( json, "starting_ammo", *ammo );
    }
    write_item_damage( json, options, "melee_damage", "melee_damage" );
    if( const auto defense = options.get<sol::optional<sol::table>>( "defense" ) ) {
        json.member( "special_when_hit" );
        json.start_array();
        json.write( defense->get<std::string>( "id" ) );
        json.write( defense->get<int>( "chance" ) );
        json.end_array();
    }
    if( const auto block = options.get<sol::optional<sol::table>>( "block" ) ) {
        json.member( "block" );
        json.start_object();
        write_item_fields<int>( json, *block, {
            { "chance", "chance" }, { "effectiveness", "effectiveness" }, { "count", "count" },
        } );
        write_placement_member<bool>( json, *block, "ranged", "ranged" );
        json.end_object();
    }
    if( const auto pathing = options.get<sol::optional<sol::table>>( "pathing" ) ) {
        json.member( "path_settings" );
        json.start_object();
        write_item_fields<int>( json, *pathing, {
            { "max_distance", "max_dist" }, { "max_length", "max_length" }, { "bash_strength", "bash_strength" },
        } );
        write_item_fields<bool>( json, *pathing, {
            { "open_doors", "allow_open_doors" }, { "climb_stairs", "allow_climb_stairs" },
            { "avoid_traps", "avoid_traps" }, { "avoid_sharp", "avoid_sharp" },
            { "avoid_dangerous_fields", "avoid_dangerous_fields" },
        } );
        json.end_object();
    }
    if( const auto pet = options.get<sol::optional<sol::table>>( "pet" ) ) {
        json.member( "petfood" );
        json.start_object();
        write_item_ids( json, *pet, { { "food", "food" } } );
        write_item_plain_text( json, "feed", pet->raw_get<sol::object>( "feed_message" ) );
        write_item_plain_text( json, "pet", pet->raw_get<sol::object>( "pet_message" ) );
        json.end_object();
    }
    if( const auto mount = options.get<sol::optional<sol::table>>( "mount_items" ) ) {
        json.member( "mount_items" );
        json.start_object();
        write_item_fields<std::string>( json, *mount, {
            { "tied", "tied" }, { "tack", "tack" }, { "armor", "armor" },
        } );
        json.end_object();
    }
    if( const auto shearing = options.get<sol::optional<sol::table>>( "shearing" ) ) {
        json.member( "shearing" );
        json.start_array();
        for( std::size_t i = 1, count = shearing->size(); i <= count; ++i ) {
            const sol::table yield = shearing->raw_get<sol::table>( i );
            json.start_object();
            json.member( "result", yield.get<std::string>( "item" ) );
            write_placement_member<int>( json, yield, "amount", "amount" );
            write_placement_member<double>( json, yield, "volume_ratio", "ratio_volume" );
            json.end_object();
        }
        json.end_array();
    }
}

void write_static_monster_revive_forms( native_flex_writer &json, const sol::table &revive_forms,
                                        const std::string &source )
{
    json.member( "revive_forms" );
    json.start_array();
    const std::string revive_owner = source.empty() ? active_ordered_mod_id() : source;
    for( std::size_t i = 1, count = revive_forms.size(); i <= count; ++i ) {
        const sol::table form = revive_forms.raw_get<sol::table>( i );
        json.start_object();
        if( const auto when = form.get<sol::optional<std::string>>( "when" ) ) {
            if( when->empty() || when->find( '\0' ) != std::string::npos ) {
                throw std::invalid_argument( "monster revive_forms.when requires a registered handler name" );
            }
            if( revive_owner.empty() ) {
                throw std::runtime_error( "monster revive_forms.when requires an active ordered mod context" );
            }
            json.member( "//ccb_lua_revive_handler", *when );
            json.member( "//ccb_lua_revive_mod", revive_owner );
        }
        const auto monster = form.get<sol::optional<std::string>>( "monster" );
        const auto monster_group = form.get<sol::optional<std::string>>( "monster_group" );
        if( static_cast<bool>( monster ) == static_cast<bool>( monster_group ) ) {
            throw std::invalid_argument( "monster revive_forms entry requires exactly one of monster or monster_group" );
        }
        if( monster ) {
            if( monster->empty() ) {
                throw std::invalid_argument( "monster revive_forms.monster requires a non-empty monster id" );
            }
            json.member( "monster", *monster );
        } else {
            if( monster_group->empty() ) {
                throw std::invalid_argument( "monster revive_forms.monster_group requires a non-empty monster group id" );
            }
            json.member( "monster_group", *monster_group );
        }
        json.end_object();
    }
    json.end_array();
}
} // namespace

void load_static_monster( const sol::table &options, const std::string &source )
{
    native_flex_writer json;
    json.start_object();
    json.member( "type", "MONSTER" );
    json.member( options.get_or( "abstract", false ) ? "abstract" : "id",
                 options.get<std::string>( "id" ) );
    const sol::object name = options.raw_get<sol::object>( "name" );
    if( name.get_type() != sol::type::nil ) {
        json.member( "name" );
        write_item_text_value( json, "name", name, true, true );
    }
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "ascii_picture", "ascii_picture" },
        { "default_faction", "default_faction" }, { "symbol", "symbol" },
        { "looks_like", "looks_like" }, { "body_type", "bodytype" }, { "color", "color" },
        { "volume", "volume" }, { "mass", "weight" }, { "phase", "phase" },
        { "harvest", "harvest" }, { "dissect", "dissect" }, { "decay", "decay" },
        { "speed_description", "speed_description" }, { "revert_item", "revert_to_itype" },
        { "broken_item", "broken_itype" }, { "mech_weapon", "mech_weapon" },
        { "mech_battery", "mech_battery" }, { "zombify_into", "zombify_into" },
        { "fungalize_into", "fungalize_into" }, { "burn_into", "burn_into" },
    } );
    write_static_color_grading_mask( json, options, "Monster color_grading_mask", true );
    write_item_fields<int>( json, options, {
        { "difficulty_adjustment", "diff" }, { "hp", "hp" }, { "speed", "speed" },
        { "aggression", "aggression" }, { "morale", "morale" },
        { "tracking_distance", "tracking_distance" }, { "attack_cost", "attack_cost" },
        { "melee_skill", "melee_skill" }, { "melee_dice", "melee_dice" }, { "melee_sides", "melee_dice_sides" },
        { "melee_armor_penetration", "melee_dice_ap" }, { "grab_strength", "grab_strength" },
        { "dodge", "dodge" }, { "bleed_rate", "bleed_rate" },
        { "vision_day", "vision_day" }, { "vision_night", "vision_night" },
        { "regenerates", "regenerates" }, { "mech_strength_bonus", "mech_str_bonus" },
        { "melee_training_cap", "melee_training_cap" }, { "absorb_ml_per_hp", "absorb_ml_per_hp" },
        { "split_move_cost", "split_move_cost" }, { "absorb_move_cost_min", "absorb_move_cost_min" },
        { "absorb_move_cost_max", "absorb_move_cost_max" },
    } );
    write_item_fields<double>( json, options, {
        { "mountable_weight_ratio", "mountable_weight_ratio" },
        { "status_chance_multiplier", "status_chance_multiplier" }, { "luminance", "luminance" },
        { "absorb_move_cost_per_ml", "absorb_move_cost_per_ml" },
    } );
    write_item_fields<bool>( json, options, {
        { "regenerates_in_dark", "regenerates_in_dark" }, { "regenerates_morale", "regen_morale" },
        { "aggressive_to_characters", "aggro_character" },
    } );
    write_static_monster_traits( json, options );
    write_inline_monster_weakpoints( json, options );
    write_item_ids( json, options, {
        { "trap_avoids", "trap_avoids" }, { "absorb_materials", "absorb_material" },
        { "ignored_absorb_materials", "no_absorb_material" },
        { "scents_tracked", "scents_tracked" }, { "scents_ignored", "scents_ignored" },
        { "chat_topics", "chat_topics" }, { "mating_seasons", "baby_flags" },
    } );
    write_static_monster_combat_and_behavior( json, options );
    write_static_monster_effects( json, options );
    write_static_monster_lifecycle( json, options );
    write_static_monster_attacks( json, options );
    if( const auto revive_forms = options.get<sol::optional<sol::table>>( "revive_forms" ) ) {
        write_static_monster_revive_forms( json, *revive_forms, source );
    }
    if( const auto death = options.get<sol::optional<sol::table>>( "death" ) ) {
        write_static_monster_death( json, *death );
    }
    if( const auto inheritance = options.get<sol::optional<sol::table>>( "inheritance" ) ) {
        write_static_monster_inheritance( json, *inheritance );
    }
    json.end_object();
    emit_static_fb_record( static_fb_loader::monster, json.finish_bytes(), source );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
