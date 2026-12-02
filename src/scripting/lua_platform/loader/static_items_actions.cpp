#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

void write_item_transformation( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "target", "target" }, { "target_group", "target_group" }, { "variant_kind", "variant_type" },
        { "container", "container" }, { "target_ammo", "target_ammo" }
    } );
    write_placement_member<int>( json, options, "target_charges", "target_charges" );
    write_placement_member<bool>( json, options, "sealed", "sealed" );
    const sol::object timer = options.raw_get<sol::object>( "target_timer" );
    if( timer.get_type() == sol::type::number ) {
        json.member( "target_timer", timer.as<int>() );
    } else {
        write_placement_member<std::string>( json, options, "target_timer", "target_timer" );
    }
    if( const auto charges = options.get<sol::optional<sol::table>>( "random_charges" ) ) {
        const std::size_t count = checked_dense_array_size( *charges, "random_charges",
            std::numeric_limits<std::size_t>::max() );
        json.member( "rand_target_charges" );
        json.start_array();
        for( std::size_t i = 1; i <= count; ++i ) {
            json.write( charges->raw_get<int>( i ) );
        }
        json.end_array();
    }
}

namespace
{
void write_item_transform_action( native_flex_writer &json, const sol::table &options )
{
    write_item_transformation( json, options );
    write_item_fields<int>( json, options, {
        { "sound_volume", "sound_volume" },
        { "moves", "moves" }, { "chance", "chance" }, { "need_fire", "need_fire" },
        { "need_charges", "need_charges" }
    } );
    write_item_fields<bool>( json, options, {
        { "set_timer", "set_timer" }, { "need_worn", "need_worn" },
        { "need_wielding", "need_wielding" }, { "need_empty", "need_empty" }
    } );
    if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities" ) ) {
        write_item_keyed_values<int>( json, "qualities_needed", *qualities );
    }
    write_item_text( json, "msg", options.raw_get<sol::object>( "message" ), false );
    write_item_text( json, "menu_text", options.raw_get<sol::object>( "menu_text" ), false );
    write_item_text( json, "damage_failure_msg", options.raw_get<sol::object>( "damage_failure" ),
                     false );
    write_item_text( json, "need_charges_msg", options.raw_get<sol::object>( "need_charges_message" ),
                     false );
    write_item_text( json, "need_fire_msg", options.raw_get<sol::object>( "need_fire_message" ),
                     false );
}

void write_item_action_effects( native_flex_writer &json, const sol::table &options )
{
    if( const auto effects = options.get<sol::optional<sol::table>>( "effects" ) ) {
        json.member( "effects" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *effects, "effects",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table effect = effects->raw_get<sol::table>( index );
            json.start_object();
            json.member( "id", effect.get<std::string>( "id" ) );
            const sol::object duration = effect.raw_get<sol::object>( "duration" );
            if( duration.get_type() == sol::type::string ) {
                json.member( "duration", duration.as<std::string>() );
            } else {
                write_placement_member<int>( json, effect, "duration", "duration" );
            }
            write_placement_member<std::string>( json, effect, "bodypart", "bp" );
            write_placement_member<bool>( json, effect, "permanent", "permanent" );
            write_placement_member<int>( json, effect, "intensity", "intensity" );
            json.end_object();
        }
        json.end_array();
    }
}

void write_item_drug_action( native_flex_writer &json, const sol::table &options )
{
    write_item_text( json, "activation_message", options.raw_get<sol::object>( "message" ), false );
    write_placement_member<int>( json, options, "moves", "moves" );
    write_placement_member<std::string>( json, options, "used_up_item", "used_up_item" );
    for( const char *field : {
             "charges_needed", "tools_needed", "fields_produced"
         } ) {
        if( const auto values = options.get<sol::optional<sol::table>>( field ) ) {
            write_item_keyed_values<int>( json, field, *values );
        }
    }
    if( const auto values = options.get<sol::optional<sol::table>>( "stat_adjustments" ) ) {
        write_item_keyed_values<int>( json, "stat_adjustments", *values );
    }
    if( const auto vitamins = options.get<sol::optional<sol::table>>( "vitamins" ) ) {
        json.member( "vitamins" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *vitamins, "vitamins",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table vitamin = vitamins->raw_get<sol::table>( index );
            json.start_array();
            json.write( vitamin.get<std::string>( "id" ) );
            json.write( vitamin.get<int>( "minimum" ) );
            if( const auto maximum = vitamin.get<sol::optional<int>>( "maximum" ) ) {
                json.write( *maximum );
            }
            json.end_array();
        }
        json.end_array();
    }
    write_item_action_effects( json, options );
}
} // namespace

void write_item_blast( native_flex_writer &json, const sol::table &options )
{
    if( const auto blast = options.get<sol::optional<sol::table>>( "blast" ) ) {
        json.member( "explosion" );
        json.start_object();
        json.member( "power", blast->get<double>( "power" ) );
        write_placement_member<double>( json, *blast, "distance_factor", "distance_factor" );
        write_placement_member<int>( json, *blast, "max_noise", "max_noise" );
        write_placement_member<bool>( json, *blast, "fire", "fire" );
        write_placement_member<std::string>( json, *blast, "light_effect", "light_effect" );
        const sol::object shrapnel = blast->raw_get<sol::object>( "shrapnel" );
        if( shrapnel.get_type() == sol::type::number ) {
            json.member( "shrapnel", shrapnel.as<int>() );
        } else if( shrapnel.get_type() != sol::type::nil ) {
            const sol::table fragments = shrapnel.as<sol::table>();
            json.member( "shrapnel" );
            json.start_object();
            json.member( "casing_mass", fragments.get<int>( "casing_mass" ) );
            write_placement_member<double>( json, fragments, "fragment_mass", "fragment_mass" );
            write_placement_member<int>( json, fragments, "recovery", "recovery" );
            write_placement_member<std::string>( json, fragments, "drop", "drop" );
            json.end_object();
        }
        json.end_object();
    }
}

namespace
{
void write_item_explosion_action( native_flex_writer &json, const sol::table &options )
{
    write_item_blast( json, options );
    write_item_ids( json, options, { { "ammo_effects", "effects" } } );
    write_item_fields<int>( json, options, {
        { "draw_radius", "draw_explosion_radius" }, { "field_radius", "fields_radius" },
        { "field_minimum", "fields_min_intensity" }, { "field_maximum", "fields_max_intensity" },
        { "emp_radius", "emp_blast_radius" }, { "scrambler_radius", "scrambler_blast_radius" }
    } );
    write_item_fields<std::string>( json, options, {
        { "draw_color", "draw_explosion_color" }, { "field", "fields_type" }
    } );
    write_item_fields<bool>( json, options, {
        { "flash", "do_flashbang" }, { "flash_immune", "flashbang_player_immune" }
    } );
}

void write_item_heal_action( native_flex_writer &json, const sol::table &options )
{
    json.member( "move_cost", options.get<int>( "moves" ) );
    write_placement_member<int>( json, options, "bleed", "bleed" );
    for( const char *field : {
             "limb_power", "head_power", "torso_power", "limb_scaling", "head_scaling",
             "torso_scaling", "bandages_power", "bandages_scaling", "disinfectant_power",
             "disinfectant_scaling", "bite", "infect"
         } ) {
        write_placement_member<double>( json, options, field, field );
    }
    write_item_action_effects( json, options );
    const sol::object byproduct = options.raw_get<sol::object>( "byproduct" );
    if( byproduct.get_type() == sol::type::string ) {
        json.member( "used_up_item", byproduct.as<std::string>() );
    } else if( byproduct.get_type() != sol::type::nil ) {
        const sol::table replacement = byproduct.as<sol::table>();
        json.member( "used_up_item" );
        json.start_object();
        json.member( "id", replacement.get<std::string>( "id" ) );
        write_item_fields<int>( json, replacement, {
            { "quantity", "quantity" }, { "charges", "charges" }
        } );
        write_item_ids( json, replacement, { { "flags", "flags" } } );
        json.end_object();
    }
}

void write_item_instrument_action( native_flex_writer &json, const sol::table &options )
{
    json.member( "volume", options.get<int>( "volume" ) );
    json.member( "fun", options.get<int>( "fun" ) );
    write_item_fields<int>( json, options, {
        { "fun_bonus", "fun_bonus" }, { "speed_penalty", "speed_penalty" }
    } );
    const sol::object interval = options.raw_get<sol::object>( "description_interval" );
    if( interval.get_type() == sol::type::number ) {
        json.member( "description_frequency", interval.as<int>() );
    } else {
        json.member( "description_frequency", interval.as<std::string>() );
    }
    for( const auto &[field, native] : {
             item_field{ "player_messages", "player_descriptions" },
             item_field{ "npc_messages", "npc_descriptions" }
         } ) {
        if( const auto messages = options.get<sol::optional<sol::table>>( field ) ) {
            json.member( native );
            json.start_array();
            const std::size_t count = checked_dense_array_size( *messages, field,
                std::numeric_limits<std::size_t>::max() );
            for( std::size_t index = 1; index <= count; ++index ) {
                write_item_text_value( json, field, messages->raw_get<sol::object>( index ), false );
            }
            json.end_array();
        }
    }
}

bool write_item_utility_and_sound_action( native_flex_writer &json, const sol::table &options,
        const std::string &kind )
{
    if( kind == "manualnoise" ) {
        write_item_fields<int>( json, options, { { "volume", "noise" }, { "moves", "moves" } } );
        write_item_fields<std::string>( json, options, {
            { "sound_id", "noise_id" }, { "sound_variant", "noise_variant" }
        } );
        write_item_text( json, "use_message", options.raw_get<sol::object>( "message" ), false );
        write_item_text( json, "noise_message",
                         options.raw_get<sol::object>( "sound_message" ), false );
    } else if( kind == "repair_item" ) {
        write_item_fields<std::string>( json, options, {
            { "id", "item_action_type" }, { "skill", "skill" }
        } );
        write_item_fields<int>( json, options, {
            { "tool_quality", "tool_quality" }, { "move_cost", "move_cost" },
            { "trains_skill_to", "trains_skill_to" }
        } );
        write_placement_member<double>( json, options, "cost_scaling", "cost_scaling" );
        write_item_ids( json, options, { { "materials", "materials" } } );
    } else if( kind == "place_monster" ) {
        write_placement_member<std::string>( json, options, "monster", "monster_id" );
        write_item_fields<int>( json, options, {
            { "difficulty", "difficulty" }, { "moves", "moves" },
            { "need_charges", "need_charges" }
        } );
        write_item_fields<bool>( json, options, {
            { "place_randomly", "place_randomly" }, { "is_pet", "is_pet" }
        } );
        write_item_ids( json, options, { { "skills", "skills" } } );
        write_item_text( json, "friendly_msg",
                         options.raw_get<sol::object>( "friendly_message" ), false );
        write_item_text( json, "hostile_msg",
                         options.raw_get<sol::object>( "hostile_message" ), false );
    } else if( kind == "firestarter" ) {
        write_item_fields<int>( json, options, {
            { "moves", "moves" }, { "slow_moves", "moves_slow" }
        } );
        write_placement_member<bool>( json, options, "need_sunlight", "need_sunlight" );
        if( const auto values = options.get<sol::optional<sol::table>>( "qualities" ) ) {
            write_item_keyed_values<int>( json, "qualities_needed", *values );
        }
    } else if( kind == "mp3" ) {
        write_placement_member<std::string>( json, options, "target", "transform" );
        write_placement_member<bool>( json, options, "activate", "activate" );
        write_item_text( json, "message", options.raw_get<sol::object>( "message" ), false );
    } else if( kind == "sound" ) {
        write_item_fields<std::string>( json, options, {
            { "sound_id", "sound_id" }, { "sound_variant", "sound_variant" },
            { "sound_type", "sound_type" }
        } );
        write_placement_member<int>( json, options, "volume", "sound_volume" );
        write_item_text( json, "name", options.raw_get<sol::object>( "menu_text" ), false );
        write_item_text( json, "sound_message", options.raw_get<sol::object>( "message" ), false );
    } else if( kind == "inscribe" ) {
        write_placement_member<int>( json, options, "cost", "cost" );
        write_item_fields<bool>( json, options, {
            { "on_items", "on_items" }, { "on_terrain", "on_terrain" },
            { "material_restricted", "material_restricted" }
        } );
        write_item_ids( json, options, { { "materials", "material_whitelist" } } );
        write_item_text( json, "verb", options.raw_get<sol::object>( "verb" ), false );
        write_item_text( json, "gerund", options.raw_get<sol::object>( "gerund" ), false );
    } else if( kind == "link_up" ) {
        write_placement_member<std::string>( json, options, "charge_rate", "charge_rate" );
        write_item_fields<int>( json, options, {
            { "cable_length", "cable_length" }, { "move_cost", "move_cost" }
        } );
        write_placement_member<double>( json, options, "efficiency", "efficiency" );
        write_item_ids( json, options, {
            { "targets", "targets" }, { "can_extend", "can_extend" }
        } );
        write_item_text( json, "menu_text", options.raw_get<sol::object>( "menu_text" ), false );
    } else if( kind == "emit_actor" ) {
        write_placement_member<bool>( json, options, "scale_quantity", "scale_qty" );
        write_item_ids( json, options, { { "emissions", "emits" } } );
    } else if( kind == "holster" ) {
        write_item_text( json, "holster_prompt", options.raw_get<sol::object>( "prompt" ), false );
        write_item_text( json, "holster_msg", options.raw_get<sol::object>( "message" ), false );
    } else if( kind == "message" ) {
        write_item_text( json, "name", options.raw_get<sol::object>( "menu_text" ), false );
        write_item_text( json, "message", options.raw_get<sol::object>( "message" ), false );
    } else {
        return false;
    }
    return true;
}

bool write_item_deploy_and_misc_action( native_flex_writer &json, const sol::table &options,
                                        const std::string &kind )
{
    if( kind == "attach_molle" || kind == "detach_molle" ) {
        if( kind == "attach_molle" ) {
            json.member( "size", options.get<int>( "size" ) );
        }
        write_placement_member<int>( json, options, "moves", "moves" );
    } else if( kind == "cast_spell" ) {
        json.member( "spell_id", options.get<std::string>( "spell" ) );
        json.member( "level", options.get<int>( "level" ) );
        json.member( "no_fail", options.get<bool>( "no_fail" ) );
        write_item_fields<bool>( json, options, {
            { "need_worn", "need_worn" }, { "need_wielding", "need_wielding" },
            { "mundane", "mundane" }
        } );
    } else if( kind == "deploy_tent" ) {
        write_placement_member<int>( json, options, "radius", "radius" );
        write_item_fields<std::string>( json, options, {
            { "broken_type", "broken_type" }, { "wall", "wall" }, { "floor", "floor" },
            { "floor_center", "floor_center" }, { "door_opened", "door_opened" },
            { "door_closed", "door_closed" },
        } );
    } else if( kind == "deploy_appliance" ) {
        write_placement_member<std::string>( json, options, "base", "base" );
    } else if( kind == "deploy_furn" ) {
        write_placement_member<std::string>( json, options, "furn_type", "furn_type" );
    } else if( kind == "place_trap" ) {
        write_placement_member<std::string>( json, options, "trap", "trap" );
        write_item_fields<int>( json, options, { { "moves", "moves" }, { "practice", "practice" } } );
        write_item_text( json, "done_message",
                         options.raw_get<sol::object>( "done_message" ), false );
    } else if( kind == "weigh_self" ) {
        write_placement_member<std::string>( json, options, "max_weight", "max_weight" );
    } else if( kind == "change_scent" ) {
        write_placement_member<std::string>( json, options, "scent_typeid", "scent_typeid" );
        const sol::object duration = options.raw_get<sol::object>( "duration" );
        if( duration.get_type() == sol::type::string ) {
            json.member( "duration", duration.as<std::string>() );
        } else if( duration.get_type() == sol::type::number ) {
            json.member( "duration", duration.as<int>() );
        }
        write_item_fields<int>( json, options, {
            { "moves", "moves" }, { "charges_to_use", "charges_to_use" }
        } );
        write_item_action_effects( json, options );
    } else if( kind == "fireweapon_off" ) {
        write_placement_member<std::string>( json, options, "target_id", "target_id" );
        write_item_fields<int>( json, options, { { "moves", "moves" }, { "noise", "noise" } } );
        write_item_text( json, "success_message",
                         options.raw_get<sol::object>( "success_message" ), false );
    } else if( kind == "fireweapon_on" ) {
        write_placement_member<int>( json, options, "noise_chance", "noise_chance" );
        write_item_text( json, "noise_message",
                         options.raw_get<sol::object>( "noise_message" ), false );
        write_item_text( json, "charges_extinguish_message",
                         options.raw_get<sol::object>( "charges_extinguish_message" ), false );
        write_item_text( json, "water_extinguish_message",
                         options.raw_get<sol::object>( "water_extinguish_message" ), false );
    } else if( kind == "learn_spell" ) {
        write_item_ids( json, options, { { "spells", "spells" } } );
    } else if( kind == "place_npc" ) {
        write_placement_member<std::string>( json, options, "npc_class_id", "npc_class_id" );
        write_placement_member<int>( json, options, "moves", "moves" );
        write_placement_member<bool>( json, options, "place_randomly", "place_randomly" );
        write_item_text( json, "summon_msg", options.raw_get<sol::object>( "summon_msg" ), false );
    } else if( kind == "sew_advanced" ) {
        write_placement_member<std::string>( json, options, "skill", "skill" );
        write_item_ids( json, options, {
            { "materials", "materials" }, { "clothing_mods", "clothing_mods" }
        } );
    } else if( kind != "paint_vehicle" && kind != "play_instrument" ) {
        return false;
    }
    return true;
}

} // namespace


void write_item_native_action( native_flex_writer &json, const sol::object &action )
{
    if( action.get_type() == sol::type::string ) {
        const std::string name = action.as<std::string>();
        if( name == "effect_on_conditions" ) {
            throw std::invalid_argument( "ordered item definitions require a native item action" );
        }
        json.write( name );
        return;
    }
    const sol::table options = action.as<sol::table>();
    const std::string kind = options.get<std::string>( "kind" );
    if( kind == "native" ) {
        const std::string id = options.get<std::string>( "id" );
        if( id == "effect_on_conditions" ) {
            throw std::invalid_argument( "ordered item definitions require a native item action" );
        }
        json.start_array();
        json.write( id );
        json.write( options.get<int>( "ammo_scale" ) );
        json.end_array();
        return;
    }
    json.start_object();
    json.member( "type", kind );
    write_placement_member<int>( json, options, "ammo_scale", "ammo_scale" );
    if( kind == "transform" || kind == "delayed_transform" ) {
        write_item_transform_action( json, options );
        if( kind == "delayed_transform" ) {
            write_placement_member<int>( json, options, "age", "transform_age" );
            write_item_text( json, "not_ready_msg",
                             options.raw_get<sol::object>( "not_ready_message" ), false );
        }
    } else if( kind == "consume_drug" ) {
        write_item_drug_action( json, options );
    } else if( kind == "heal" ) {
        write_item_heal_action( json, options );
    } else if( kind == "explosion" ) {
        write_item_explosion_action( json, options );
    } else if( kind == "musical_instrument" ) {
        write_item_instrument_action( json, options );
    } else if( !write_item_utility_and_sound_action( json, options, kind ) &&
               !write_item_deploy_and_misc_action( json, options, kind ) ) {
        throw std::invalid_argument( "unsupported ordered item action: " + kind );
    }
    json.end_object();
}

void write_item_action_list( native_flex_writer &json, const sol::table &options, const char *field,
                             const char *native )
{
    if( const auto actions = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *actions, field,
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            write_item_native_action( json, actions->raw_get<sol::object>( index ) );
        }
        json.end_array();
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
