#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{

struct slot_type {
    const char *field;
    const char *native_id;
    void ( *write )( native_flex_writer &, const sol::table & );
};

void write_item_engine( native_flex_writer &out, const sol::table &engine )
{
    write_placement_member<int>( out, engine, "displacement", "displacement" );
}

void write_item_brewing( native_flex_writer &out, const sol::table &recipe )
{
    write_item_fermentation( out, recipe, "brew_time", "brew_results" );
}

void write_item_composting( native_flex_writer &out, const sol::table &recipe )
{
    write_item_fermentation( out, recipe, "compost_time", "compost_results" );
}

constexpr slot_type slot_types[] = {
    { "tool", "TOOL", write_item_tool },
    { "armor", "ARMOR", write_item_armor },
    { "pet_armor", "PET_ARMOR", write_item_pet_armor },
    { "pet_equipment", "PET_EQUIPMENT", write_item_pet_equipment },
    { "engine", "ENGINE", write_item_engine },
    { "brewing", "BREWABLE", write_item_brewing },
    { "composting", "COMPOSTABLE", write_item_composting },
    { "seed", "SEED", write_item_seed },
    { "milling", "MILLING", write_item_milling },
    { "comestible", "COMESTIBLE", write_item_comestible },
    { "bionic", "BIONIC_ITEM", write_item_bionic },
    { "wheel", "WHEEL", write_item_wheel },
    { "ammunition", "AMMO", write_item_ammunition },
    { "magazine", "MAGAZINE", write_item_magazine },
    { "gun", "GUN", write_item_gun },
    { "gunmod", "GUNMOD", write_item_gunmod },
    { "toolmod", "TOOLMOD", write_item_mod },
    { "artifact", "ARTIFACT", write_item_artifact },
};

enum item_field_kind : std::uint8_t {
    f_slot = 0, f_str, f_bool, f_int, f_double, f_complex
};

enum complex_bit : std::uint8_t {
    c_subtype_order = 0, c_name, c_description, c_snippet_category,
    c_flags, c_techniques, c_repair_materials, c_emissions,
    c_weapon_categories, c_e_ports_banned, c_materials, c_replace_materials,
    c_melee_damage, c_thrown_damage, c_mounted_charge, c_pockets,
    c_variants, c_conditional_names, c_faults, c_qualities,
    c_charged_qualities, c_properties, c_variables, c_memory_card,
    c_minimum_skills, c_accuracy, c_transform_into, c_blast,
    c_use_actions, c_tick_actions, c_countdown_action, c_drop_action,
    c_inheritance, c_color_grading_mask
};

struct item_opt_desc {
    item_field_kind kind;
    std::uint8_t index;
    const char *lua_key;
    const char *native_key;
};

const std::unordered_map<std::string_view, item_opt_desc> &item_opt_map()
{
    static const std::unordered_map<std::string_view, item_opt_desc> map = {
        { "tool", { f_slot, 0, "tool", "" } },
        { "armor", { f_slot, 1, "armor", "" } },
        { "pet_armor", { f_slot, 2, "pet_armor", "" } },
        { "pet_equipment", { f_slot, 3, "pet_equipment", "" } },
        { "engine", { f_slot, 4, "engine", "" } },
        { "brewing", { f_slot, 5, "brewing", "" } },
        { "composting", { f_slot, 6, "composting", "" } },
        { "seed", { f_slot, 7, "seed", "" } },
        { "milling", { f_slot, 8, "milling", "" } },
        { "comestible", { f_slot, 9, "comestible", "" } },
        { "bionic", { f_slot, 10, "bionic", "" } },
        { "wheel", { f_slot, 11, "wheel", "" } },
        { "ammunition", { f_slot, 12, "ammunition", "" } },
        { "magazine", { f_slot, 13, "magazine", "" } },
        { "gun", { f_slot, 14, "gun", "" } },
        { "gunmod", { f_slot, 15, "gunmod", "" } },
        { "toolmod", { f_slot, 16, "toolmod", "" } },
        { "artifact", { f_slot, 17, "artifact", "" } },
        { "copy_from", { f_str, 0, "copy_from", "copy-from" } },
        { "symbol", { f_str, 0, "symbol", "symbol" } },
        { "color", { f_str, 0, "color", "color" } },
        { "category", { f_str, 0, "category", "category" } },
        { "looks_like", { f_str, 0, "looks_like", "looks_like" } },
        { "ascii_picture", { f_str, 0, "ascii_picture", "ascii_picture" } },
        { "variant_kind", { f_str, 0, "variant_kind", "variant_type" } },
        { "phase", { f_str, 0, "phase", "phase" } },
        { "display_type", { f_str, 0, "display_type", "display_type" } },
        { "default_container", { f_str, 0, "default_container", "container" } },
        { "repair_like", { f_str, 0, "repair_like", "repairs_like" } },
        { "mass", { f_str, 0, "mass", "weight" } },
        { "volume", { f_str, 0, "volume", "volume" } },
        { "length", { f_str, 0, "length", "longest_side" } },
        { "integral_mass", { f_str, 0, "integral_mass", "integral_weight" } },
        { "integral_volume", { f_str, 0, "integral_volume", "integral_volume" } },
        { "integral_length", { f_str, 0, "integral_length", "integral_longest_side" } },
        { "price", { f_str, 0, "price", "price" } },
        { "survival_price", { f_str, 0, "survival_price", "price_postapoc" } },
        { "revert_to", { f_str, 0, "revert_to", "revert_to" } },
        { "e_port", { f_str, 0, "e_port", "e_port" } },
        { "ememory_size", { f_str, 0, "ememory_size", "ememory_size" } },
        { "transfer_rate", { f_str, 0, "transfer_rate", "etransfer_rate" } },
        { "nanofab_template_group", { f_str, 0, "nanofab_template_group", "nanofab_template_group" } },
        { "template_requirements", { f_str, 0, "template_requirements", "template_requirements" } },
        { "trait_group", { f_str, 0, "trait_group", "trait_group" } },
        { "countdown_interval", { f_str, 0, "countdown_interval", "countdown_interval" } },
        { "stackable", { f_bool, 0, "stackable", "stackable" } },
        { "expand_snippets", { f_bool, 0, "expand_snippets", "expand_snippets" } },
        { "sealed_container", { f_bool, 0, "sealed_container", "sealed" } },
        { "explode_in_fire", { f_bool, 0, "explode_in_fire", "explode_in_fire" } },
        { "stack_size", { f_int, 0, "stack_size", "stack_size" } },
        { "light", { f_int, 0, "light", "light" } },
        { "max_worn", { f_int, 0, "max_worn", "max_worn" } },
        { "min_strength", { f_int, 0, "min_strength", "min_strength" } },
        { "throwing_recovery_chance", { f_int, 0, "throwing_recovery_chance", "thrown_recovery_chance" } },
        { "max_energy_shield_hp", { f_int, 0, "max_energy_shield_hp", "max_energy_shield_hp" } },
        { "fertilizer_quality", { f_double, 0, "fertilizer_quality", "fertilizer_quality" } },
        { "solar_efficiency", { f_double, 0, "solar_efficiency", "solar_efficiency" } },
        { "subtype_order", { f_complex, c_subtype_order, "subtype_order", "" } },
        { "name", { f_complex, c_name, "name", "" } },
        { "description", { f_complex, c_description, "description", "" } },
        { "snippet_category", { f_complex, c_snippet_category, "snippet_category", "" } },
        { "flags", { f_complex, c_flags, "flags", "" } },
        { "techniques", { f_complex, c_techniques, "techniques", "" } },
        { "repair_materials", { f_complex, c_repair_materials, "repair_materials", "" } },
        { "emissions", { f_complex, c_emissions, "emissions", "" } },
        { "weapon_categories", { f_complex, c_weapon_categories, "weapon_categories", "" } },
        { "e_ports_banned", { f_complex, c_e_ports_banned, "e_ports_banned", "" } },
        { "materials", { f_complex, c_materials, "materials", "" } },
        { "replace_materials", { f_complex, c_replace_materials, "replace_materials", "" } },
        { "melee_damage", { f_complex, c_melee_damage, "melee_damage", "" } },
        { "thrown_damage", { f_complex, c_thrown_damage, "thrown_damage", "" } },
        { "mounted_charge", { f_complex, c_mounted_charge, "mounted_charge", "" } },
        { "pockets", { f_complex, c_pockets, "pockets", "" } },
        { "variants", { f_complex, c_variants, "variants", "" } },
        { "conditional_names", { f_complex, c_conditional_names, "conditional_names", "" } },
        { "faults", { f_complex, c_faults, "faults", "" } },
        { "qualities", { f_complex, c_qualities, "qualities", "" } },
        { "charged_qualities", { f_complex, c_charged_qualities, "charged_qualities", "" } },
        { "properties", { f_complex, c_properties, "properties", "" } },
        { "variables", { f_complex, c_variables, "variables", "" } },
        { "memory_card", { f_complex, c_memory_card, "memory_card", "" } },
        { "minimum_skills", { f_complex, c_minimum_skills, "minimum_skills", "" } },
        { "accuracy", { f_complex, c_accuracy, "accuracy", "" } },
        { "transform_into", { f_complex, c_transform_into, "transform_into", "" } },
        { "blast", { f_complex, c_blast, "blast", "" } },
        { "use_actions", { f_complex, c_use_actions, "use_actions", "" } },
        { "tick_actions", { f_complex, c_tick_actions, "tick_actions", "" } },
        { "countdown_action", { f_complex, c_countdown_action, "countdown_action", "" } },
        { "drop_action", { f_complex, c_drop_action, "drop_action", "" } },
        { "inheritance", { f_complex, c_inheritance, "inheritance", "" } },
        { "color_grading_mask", { f_complex, c_color_grading_mask, "color_grading_mask", "" } },
    };
    return map;
}

bool has_complex( const std::uint64_t complex_mask, const complex_bit b )
{
    return ( complex_mask & ( std::uint64_t{ 1 } << b ) ) != 0;
}

bool scan_static_item_options(
    native_flex_writer &json, const sol::table &options,
    std::uint32_t &slot_mask, std::uint64_t &complex_mask )
{
    const auto &opt_map = item_opt_map();
    lua_State *L = options.lua_state();
    const lua_stack_guard guard( L );
    options.push( L );
    const int tbl_idx = lua_gettop( L );
    const bool has_mt = lua_getmetatable( L, tbl_idx ) != 0;
    if( has_mt ) {
        lua_pop( L, 1 );
        return false;
    }
    lua_pushnil( L );
    while( lua_next( L, tbl_idx ) != 0 ) {
        if( lua_type( L, -2 ) == LUA_TSTRING ) {
            std::size_t klen = 0;
            const char *kptr = lua_tolstring( L, -2, &klen );
            const auto it = opt_map.find( std::string_view( kptr, klen ) );
            if( it != opt_map.end() ) {
                const item_opt_desc &d = it->second;
                switch( d.kind ) {
                    case f_slot:
                        slot_mask |= ( std::uint32_t{ 1 } << d.index );
                        break;
                    case f_str:
                        write_lua_field_value<std::string>( json, options, d.lua_key, d.native_key, L, -1 );
                        break;
                    case f_bool:
                        write_lua_field_value<bool>( json, options, d.lua_key, d.native_key, L, -1 );
                        break;
                    case f_int:
                        write_lua_field_value<int>( json, options, d.lua_key, d.native_key, L, -1 );
                        break;
                    case f_double:
                        write_lua_field_value<double>( json, options, d.lua_key, d.native_key, L, -1 );
                        break;
                    case f_complex:
                        complex_mask |= ( std::uint64_t{ 1 } << d.index );
                        break;
                }
            }
        }
        lua_pop( L, 1 );
    }
    return true;
}

std::vector<const slot_type *> resolve_static_item_slots(
    const sol::table &options, const bool used_fast_scan,
    std::uint32_t &slot_mask, std::uint64_t &complex_mask )
{
    std::vector<const slot_type *> slots;
    if( used_fast_scan ) {
        for( std::size_t idx = 0; idx < std::size( slot_types ); ++idx ) {
            if( ( slot_mask & ( std::uint32_t{ 1 } << idx ) ) != 0 ) {
                slots.push_back( &slot_types[idx] );
            }
        }
    } else {
        for( std::size_t idx = 0; idx < std::size( slot_types ); ++idx ) {
            if( options.raw_get<sol::object>( slot_types[idx].field ).get_type() != sol::type::nil ) {
                slot_mask |= ( std::uint32_t{ 1 } << idx );
                slots.push_back( &slot_types[idx] );
            }
        }
        complex_mask = ~std::uint64_t{ 0 };
    }
    if( has_complex( complex_mask, c_subtype_order ) ) {
        if( const auto order = options.get<sol::optional<sol::table>>( "subtype_order" ) ) {
            const auto names = bounded_string_array( *order, "subtype_order", std::size( slot_types ),
                               "static item" );
            if( names.size() != slots.size() ) {
                throw std::invalid_argument( "subtype_order must list every configured subtype once" );
            }
            auto next = slots.begin();
            for( const std::string &field : names ) {
                const auto match = std::find_if( next, slots.end(), [&field]( const slot_type * slot ) {
                    return slot->field == field;
                } );
                if( match == slots.end() ) {
                    throw std::invalid_argument( "unknown or repeated item subtype: " + field );
                }
                std::iter_swap( next, match );
                ++next;
            }
        } else if( slots.size() > 1 ) {
            throw std::invalid_argument( "ordered items with multiple subtypes require subtype_order" );
        }
    } else if( slots.size() > 1 ) {
        throw std::invalid_argument( "ordered items with multiple subtypes require subtype_order" );
    }
    constexpr std::uint32_t gun_and_mod_mask = ( std::uint32_t{ 1 } << 14 ) | ( std::uint32_t{ 1 } <<
            15 );
    if( ( slot_mask & gun_and_mod_mask ) == gun_and_mod_mask ) {
        if( const auto gun = options.get<sol::optional<sol::table>>( "gun" ) ) {
            if( const auto mod = options.get<sol::optional<sol::table>>( "gunmod" ) ) {
                for( const char *field : {
                         "barrel_length", "effects"
                     } ) {
                    if( gun->raw_get<sol::object>( field ).get_type() != sol::type::nil &&
                        mod->raw_get<sol::object>( field ).get_type() != sol::type::nil ) {
                        throw std::invalid_argument( std::string( "gun and gunmod share the item field " ) + field );
                    }
                }
            }
        }
    }
    return slots;
}

void write_static_item_snippet_category( native_flex_writer &json, const sol::table &options )
{
    const sol::object snippet_cat = options.raw_get<sol::object>( "snippet_category" );
    if( snippet_cat.get_type() == sol::type::string ) {
        json.member( "snippet_category", snippet_cat.as<std::string>() );
    } else if( snippet_cat.get_type() == sol::type::table ) {
        const sol::table entries = snippet_cat.as<sol::table>();
        json.member( "snippet_category" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( entries, "snippet_category",
                                  std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table entry = entries.raw_get<sol::table>( i );
            json.start_object();
            json.member( "id", entry.get<std::string>( "id" ) );
            write_item_text( json, "text", entry.raw_get<sol::object>( "text" ), false );
            json.end_object();
        }
        json.end_array();
    }
}

void write_static_item_fallback_strings( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "symbol", "symbol" }, { "color", "color" },
        { "category", "category" }, { "looks_like", "looks_like" }, { "ascii_picture", "ascii_picture" },
        { "variant_kind", "variant_type" }, { "phase", "phase" }, { "display_type", "display_type" },
        { "default_container", "container" }, { "repair_like", "repairs_like" },
        { "mass", "weight" }, { "volume", "volume" }, { "length", "longest_side" },
        { "integral_mass", "integral_weight" }, { "integral_volume", "integral_volume" },
        { "integral_length", "integral_longest_side" },
        { "price", "price" }, { "survival_price", "price_postapoc" },
        { "revert_to", "revert_to" },
        { "e_port", "e_port" }, { "ememory_size", "ememory_size" },
        { "transfer_rate", "etransfer_rate" },
        { "nanofab_template_group", "nanofab_template_group" },
        { "template_requirements", "template_requirements" }, { "trait_group", "trait_group" },
    } );
}

void write_static_item_fallback_scalars( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<bool>( json, options, {
        { "stackable", "stackable" }, { "expand_snippets", "expand_snippets" },
        { "sealed_container", "sealed" }, { "explode_in_fire", "explode_in_fire" },
    } );
    write_item_fields<int>( json, options, {
        { "stack_size", "stack_size" }, { "light", "light" }, { "max_worn", "max_worn" },
        { "min_strength", "min_strength" }, { "throwing_recovery_chance", "thrown_recovery_chance" },
        { "max_energy_shield_hp", "max_energy_shield_hp" },
    } );
    write_item_fields<double>( json, options, {
        { "fertilizer_quality", "fertilizer_quality" }, { "solar_efficiency", "solar_efficiency" },
    } );
}

void write_static_item_id_arrays(
    native_flex_writer &json, const sol::table &options, const std::uint64_t complex_mask )
{
    constexpr std::uint64_t id_arrays_mask =
        ( std::uint64_t{ 1 } << c_flags ) |
        ( std::uint64_t{ 1 } << c_techniques ) |
        ( std::uint64_t{ 1 } << c_repair_materials ) |
        ( std::uint64_t{ 1 } << c_emissions ) |
        ( std::uint64_t{ 1 } << c_weapon_categories ) |
        ( std::uint64_t{ 1 } << c_e_ports_banned );
    if( ( complex_mask & id_arrays_mask ) == 0 ) {
        return;
    }
    if( has_complex( complex_mask, c_flags ) ) {
        write_item_ids( json, options, { { "flags", "flags" } } );
    }
    if( has_complex( complex_mask, c_techniques ) ) {
        write_item_ids( json, options, { { "techniques", "techniques" } } );
    }
    if( has_complex( complex_mask, c_repair_materials ) ) {
        write_item_ids( json, options, { { "repair_materials", "repairs_with" } } );
    }
    if( has_complex( complex_mask, c_emissions ) ) {
        write_item_ids( json, options, { { "emissions", "emits" } } );
    }
    if( has_complex( complex_mask, c_weapon_categories ) ) {
        write_item_ids( json, options, { { "weapon_categories", "weapon_category" } } );
    }
    if( has_complex( complex_mask, c_e_ports_banned ) ) {
        write_item_ids( json, options, { { "e_ports_banned", "e_ports_banned" } } );
    }
}

void write_static_item_combat_and_structure(
    native_flex_writer &json, const sol::table &options, const std::uint64_t complex_mask )
{
    if( has_complex( complex_mask, c_materials ) ) {
        if( const auto materials = options.get<sol::optional<sol::table>>( "materials" ) ) {
            write_item_materials( json, *materials, false );
        }
    }
    if( has_complex( complex_mask, c_replace_materials ) ) {
        if( const auto replace = options.get<sol::optional<sol::table>>( "replace_materials" ) ) {
            write_item_keyed_values<std::string>( json, "replace_materials", *replace );
        }
    }
    if( has_complex( complex_mask, c_melee_damage ) ) {
        if( const auto damage = options.get<sol::optional<sol::table>>( "melee_damage" ) ) {
            write_item_keyed_values<double>( json, "melee_damage", *damage );
        }
    }
    if( has_complex( complex_mask, c_thrown_damage ) ) {
        write_item_damage( json, options, "thrown_damage", "thrown_damage" );
    }
    if( has_complex( complex_mask, c_mounted_charge ) ) {
        const sol::object mounted = options.raw_get<sol::object>( "mounted_charge" );
        if( mounted.get_type() == sol::type::table ) {
            const sol::table charge = mounted.as<sol::table>();
            json.member( "mounted_charge" );
            json.start_object();
            json.member( "max_steps", charge.get<int>( "max_steps" ) );
            json.member( "damage_type", charge.get<std::string>( "damage_type" ) );
            json.member( "multiplier_per_step", charge.get<double>( "multiplier_per_step" ) );
            json.member( "max_multiplier", charge.get<double>( "max_multiplier" ) );
            json.end_object();
        } else if( mounted.get_type() == sol::type::boolean && !mounted.as<bool>() ) {
            json.member( "mounted_charge" );
            json.write_null();
        } else if( mounted.get_type() != sol::type::nil ) {
            throw std::invalid_argument( "mounted_charge requires a profile or false" );
        }
    }
    if( has_complex( complex_mask, c_pockets ) ) {
        if( const auto pockets = options.get<sol::optional<sol::table>>( "pockets" ) ) {
            write_item_pockets( json, *pockets );
        }
    }
    if( has_complex( complex_mask, c_variants ) ) {
        write_item_variants( json, options );
    }
    if( has_complex( complex_mask, c_conditional_names ) ) {
        if( const auto names = options.get<sol::optional<sol::table>>( "conditional_names" ) ) {
            write_item_conditional_names( json, *names );
        }
    }
    if( has_complex( complex_mask, c_faults ) ) {
        if( const auto faults = options.get<sol::optional<sol::table>>( "faults" ) ) {
            write_item_faults( json, *faults );
        }
    }
    if( has_complex( complex_mask, c_qualities ) ) {
        if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities" ) ) {
            write_item_qualities( json, *qualities );
        }
    }
    if( has_complex( complex_mask, c_charged_qualities ) ) {
        if( const auto qualities = options.get<sol::optional<sol::table>>( "charged_qualities" ) ) {
            write_item_qualities( json, *qualities, "charged_qualities" );
        }
    }
    if( has_complex( complex_mask, c_properties ) ) {
        if( const auto properties = options.get<sol::optional<sol::table>>( "properties" ) ) {
            write_item_keyed_values<std::string>( json, "properties", *properties );
        }
    }
}

void write_static_item_variables( native_flex_writer &json, const sol::table &variables )
{
    json.member( "variables" );
    json.start_object();
    for( const auto &[key, value] : variables ) {
        const std::string name = key.as<std::string>();
        if( value.get_type() == sol::type::string ) {
            json.member( name, value.as<std::string>() );
        } else if( value.get_type() == sol::type::boolean ) {
            json.member( name, value.as<bool>() );
        } else if( value.get_type() == sol::type::number ) {
            if( value.is<lua_Integer>() ) {
                json.member( name, static_cast<std::int64_t>( value.as<lua_Integer>() ) );
            } else {
                json.member( name, value.as<double>() );
            }
        } else {
            throw std::invalid_argument( "item variable requires a string, number or boolean" );
        }
    }
    json.end_object();
}

void write_static_item_variables_and_metadata(
    native_flex_writer &json, const sol::table &options, const std::uint64_t complex_mask )
{
    if( has_complex( complex_mask, c_variables ) ) {
        if( const auto variables = options.get<sol::optional<sol::table>>( "variables" ) ) {
            write_static_item_variables( json, *variables );
        }
    }
    if( has_complex( complex_mask, c_memory_card ) ) {
        if( const auto memory_card = options.get<sol::optional<sol::table>>( "memory_card" ) ) {
            json.member( "memory_card" );
            json.start_object();
            write_item_fields<int>( json, *memory_card, {
                { "data_chance", "data_chance" }, { "recipes_chance", "recipes_chance" },
                { "recipes_amount", "recipes_amount" }, { "recipes_level_min", "recipes_level_min" },
                { "recipes_level_max", "recipes_level_max" },
            } );
            write_item_ids( json, *memory_card, { { "recipes_categories", "recipes_categories" } } );
            json.end_object();
        }
    }
    if( has_complex( complex_mask, c_minimum_skills ) ) {
        write_item_counted_ids( json, options, "minimum_skills", "min_skills" );
    }
    if( has_complex( complex_mask, c_accuracy ) ) {
        const sol::object to_hit = options.raw_get<sol::object>( "accuracy" );
        if( to_hit.get_type() == sol::type::number ) {
            json.member( "to_hit", to_hit.as<int>() );
        } else if( to_hit.get_type() == sol::type::table ) {
            json.member( "to_hit" );
            json.start_object();
            write_item_fields<std::string>( json, to_hit.as<sol::table>(), {
                { "grip", "grip" }, { "length", "length" }, { "surface", "surface" }, { "balance", "balance" },
            } );
            json.end_object();
        }
    }
}

void write_static_item_actions_and_tail(
    native_flex_writer &json, const sol::table &options,
    const std::uint64_t complex_mask, const bool used_fast_scan )
{
    if( has_complex( complex_mask, c_transform_into ) ) {
        if( const auto transformation = options.get<sol::optional<sol::table>>( "transform_into" ) ) {
            json.member( "transform_into" );
            json.start_object();
            write_item_transformation( json, *transformation );
            json.end_object();
        }
    }
    if( has_complex( complex_mask, c_blast ) ) {
        write_item_blast( json, options );
    }
    if( has_complex( complex_mask, c_use_actions ) ) {
        write_item_action_list( json, options, "use_actions", "use_action" );
    }
    if( has_complex( complex_mask, c_tick_actions ) ) {
        write_item_action_list( json, options, "tick_actions", "tick_action" );
    }
    if( has_complex( complex_mask, c_countdown_action ) ) {
        const sol::object action = options.raw_get<sol::object>( "countdown_action" );
        if( action.get_type() != sol::type::nil ) {
            json.member( "countdown_action" );
            write_item_native_action( json, action );
        }
    }
    if( has_complex( complex_mask, c_drop_action ) ) {
        const sol::object action = options.raw_get<sol::object>( "drop_action" );
        if( action.get_type() != sol::type::nil ) {
            json.member( "drop_action" );
            write_item_native_action( json, action );
        }
    }
    if( !used_fast_scan ) {
        write_placement_member<std::string>( json, options, "countdown_interval", "countdown_interval" );
    }
    if( has_complex( complex_mask, c_inheritance ) ) {
        if( const auto inheritance = options.get<sol::optional<sol::table>>( "inheritance" ) ) {
            write_item_inheritance( json, *inheritance );
        }
    }
}

} // namespace

void load_static_item( const sol::table &options, const std::string &source )
{
    native_flex_writer json;
    json.start_object();
    json.member( "type", "ITEM" );

    std::uint32_t slot_mask = 0;
    std::uint64_t complex_mask = 0;
    const bool used_fast_scan = scan_static_item_options( json, options, slot_mask, complex_mask );
    const std::vector<const slot_type *> slots =
        resolve_static_item_slots( options, used_fast_scan, slot_mask, complex_mask );

    // The native factory can queue a definition whose parent is loaded later.
    json.member( options.get_or( "abstract", false ) ? "abstract" : "id",
                 options.get<std::string>( "id" ) );
    if( !slots.empty() ) {
        json.member( "subtypes" );
        json.start_array();
        for( const slot_type *slot : slots ) {
            json.write( slot->native_id );
        }
        json.end_array();
    }
    if( has_complex( complex_mask, c_name ) ) {
        write_item_text( json, "name", options.raw_get<sol::object>( "name" ), true, true );
    }
    if( has_complex( complex_mask, c_description ) ) {
        write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    }
    if( !used_fast_scan ) {
        write_static_item_fallback_strings( json, options );
    }
    if( has_complex( complex_mask, c_color_grading_mask ) ) {
        write_static_color_grading_mask( json, options, "Item color_grading_mask", true );
    }
    if( has_complex( complex_mask, c_snippet_category ) ) {
        write_static_item_snippet_category( json, options );
    }
    if( !used_fast_scan ) {
        write_static_item_fallback_scalars( json, options );
    }
    write_static_item_id_arrays( json, options, complex_mask );
    write_static_item_combat_and_structure( json, options, complex_mask );
    write_static_item_variables_and_metadata( json, options, complex_mask );
    for( const slot_type *slot : slots ) {
        slot->write( json, options.get<sol::table>( slot->field ) );
    }
    write_static_item_actions_and_tail( json, options, complex_mask, used_fast_scan );
    json.end_object();
    emit_static_fb_record( static_fb_loader::item, json.finish_bytes(), source );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
