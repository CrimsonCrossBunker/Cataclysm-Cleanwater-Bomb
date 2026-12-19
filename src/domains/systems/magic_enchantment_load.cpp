#include "domains/systems/magic_enchantment.h"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/dialogue/dialogue.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/systems/mod_tracker.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "sim/scripting/domain_content_registries.h"

namespace
{

void load_intermittent_activation( enchantment &ench, const JsonObject &jo )
{
    if( !jo.has_object( "intermittent_activation" ) ) {
        return;
    }
    JsonObject jobj = jo.get_object( "intermittent_activation" );
    for( const JsonObject effect_obj : jobj.get_array( "effects" ) ) {
        time_duration dur = read_from_json_string<time_duration>(
                                effect_obj.get_member( "frequency" ), time_duration::units );
        if( effect_obj.has_array( "spell_effects" ) ) {
            for( const JsonObject fake_spell_obj : effect_obj.get_array( "spell_effects" ) ) {
                fake_spell fake;
                fake.load( fake_spell_obj );
                ench.add_activation( dur, fake );
            }
        } else if( effect_obj.has_object( "spell_effects" ) ) {
            fake_spell fake;
            JsonObject fake_spell_obj = effect_obj.get_object( "spell_effects" );
            fake.load( fake_spell_obj );
            ench.add_activation( dur, fake );
        }
    }
}

void load_limb_score_modifiers( enchantment &ench, const JsonObject &jo )
{
    if( !jo.has_array( "limb_score_modifier" ) ) {
        return;
    }
    for( const JsonObject value_obj : jo.get_array( "limb_score_modifier" ) ) {
        enchantment::limb_score_mod_bp mod;
        mandatory( value_obj, false, "score", mod.score );
        optional( value_obj, false, "part", mod.part, bodypart_str_id::NULL_ID() );
        if( value_obj.has_member( "add" ) ) {
            mandatory( value_obj, false, "add", mod.add );
        }
        if( value_obj.has_member( "multiply" ) ) {
            mandatory( value_obj, false, "multiply", mod.mult );
        }
        ench.limb_score_mods.emplace_back( mod );
    }
}

void load_special_visions( enchantment &ench, const JsonObject &jo, bool was_loaded )
{
    if( !jo.has_array( "special_vision" ) ) {
        return;
    }
    for( const JsonObject vision_obj : jo.get_array( "special_vision" ) ) {
        enchantment::special_vision vision;
        enchantment::special_vision_descriptions desc;
        if( vision_obj.has_array( "descriptions" ) ) {
            for( const JsonObject descriptions_obj : vision_obj.get_array( "descriptions" ) ) {
                mandatory( descriptions_obj, was_loaded, "id", desc.id );
                if( descriptions_obj.has_string( "color" ) ) {
                    desc.color = color_from_string( descriptions_obj.get_string( "color" ) );
                }
                optional( descriptions_obj, was_loaded, "symbol", desc.symbol );
                mandatory( descriptions_obj, was_loaded, "text", desc.description );
                if( descriptions_obj.has_member( "text_condition" ) ) {
                    descriptions_obj.throw_error_at( "text_condition",
                                                     "JSON enchantment vision conditions are retired; use Lua handlers" );
                }
                desc.condition = []( const const_dialogue & ) {
                    return true;
                };
                vision.special_vision_descriptions_vector.emplace_back( desc );
            }
        }
        mandatory( vision_obj, was_loaded, "distance", vision.range );
        if( vision_obj.has_member( "condition" ) ) {
            vision_obj.throw_error_at( "condition",
                                       "JSON enchantment vision conditions are retired; use Lua handlers" );
        }
        vision.condition = []( const const_dialogue & ) {
            return true;
        };
        optional( vision_obj, was_loaded, "precise", vision.precise );
        optional( vision_obj, was_loaded, "ignores_aiming_cone", vision.ignores_aiming_cone );
        ench.special_vision_vector.emplace_back( vision );
    }
}

template<typename TKey>
void load_add_and_multiply_dbl_or_var( const JsonObject &jo, std::string_view array_key,
                                       const std::string &type_key,
                                       std::map<TKey, dbl_or_var> &add_map,
                                       std::map<TKey, dbl_or_var> &mult_map )
{
    if( !jo.has_array( array_key ) ) {
        return;
    }
    for( const JsonObject value_obj : jo.get_array( array_key ) ) {
        TKey value;
        mandatory( value_obj, false, type_key, value );

        if( value_obj.has_member( "add" ) ) {
            dbl_or_var add;
            mandatory( value_obj, false, "add", add );
            add_map.emplace( value, add );
        }

        if( value_obj.has_member( "multiply" ) ) {
            dbl_or_var mult;
            mandatory( value_obj, false, "multiply", mult );
            mult_map.emplace( value, mult );
        }
    }
}

void load_activation_condition( enchantment &ench, const JsonObject &jo, bool is_child )
{
    ench.active_conditions.first = io::string_to_enum<enchantment::has>( jo.get_string( "has",
        "HELD" ) );
    bool has_retired_dialog_condition = false;
    if( jo.has_string( "condition" ) ) {
        std::string condit;
        optional( jo, ench.was_loaded, "condition", condit );
        std::optional<enchantment::condition> con =
            io::string_to_enum_optional<enchantment::condition>( condit );
        if( con.has_value() ) {
            ench.active_conditions.second = con.value();
            // Serialized enchant_cache snapshots (is_child) emit "DIALOG_CONDITION" and
            // rebind the Lua condition_handler via behavior_source or prototype restore.
            has_retired_dialog_condition =
                !is_child && con.value() == enchantment::condition::DIALOG_CONDITION;
        } else {
            ench.active_conditions.second = enchantment::condition::DIALOG_CONDITION;
            has_retired_dialog_condition = true;
        }
    } else if( jo.has_member( "condition" ) ) {
        ench.active_conditions.second = enchantment::condition::DIALOG_CONDITION;
        has_retired_dialog_condition = true;
    } else {
        ench.active_conditions.second = enchantment::condition::ALWAYS;
    }
    if( has_retired_dialog_condition ) {
        jo.throw_error_at( "condition",
                           "JSON enchantment dialogue conditions are retired; use Lua enchantment handlers" );
    }
    if( ench.active_conditions.second == enchantment::condition::DIALOG_CONDITION &&
        !ench.dialog_condition ) {
        ench.dialog_condition = []( const const_dialogue & ) {
            return false;
        };
    }
}

} // namespace

void enchantment::load_enchantment( const JsonObject &jo, const std::string &src )
{
    ccb::domains::registries::enchantment_registry().load( jo, src );
}

void enchantment::finalize_all()
{
    ccb::domains::registries::enchantment_registry().finalize();
}

void enchantment::reset()
{
    ccb::domains::registries::enchantment_registry().reset();
}

enchantment_id enchantment::load_inline_enchantment( const JsonValue &jv,
        std::string_view src,
        std::string &inline_id )
{
    if( jv.test_string() ) {
        return enchantment_id( jv.get_string() );
    } else if( jv.test_object() ) {
        if( inline_id.empty() ) {
            jv.throw_error( "Inline enchantment cannot be created without an id." );
        }

        enchantment inline_enchant;
        inline_enchant.load( jv.get_object(), src, inline_id );
        mod_tracker::assign_src( inline_enchant, src );
        ccb::domains::registries::enchantment_registry().insert( inline_enchant );
        return enchantment_id( inline_id );
    } else {
        jv.throw_error( "Enchantment needs to be either string or enchantment object." );
    }
}

void enchantment::bodypart_changes::load( const JsonObject &jo )
{
    optional( jo, was_loaded, "gain", gain );
    optional( jo, was_loaded, "lose", lose );
}

void enchantment::bodypart_changes::deserialize( const JsonObject &jo )
{
    load( jo );
}

void enchantment::bodypart_changes::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "gain", gain );
    jsout.member( "lose", lose );
    jsout.end_object();
}

void enchantment::load( const JsonObject &jo, std::string_view,
                        const std::optional<std::string> &inline_id, bool is_child )
{
    optional( jo, was_loaded, "id", id, enchantment_id( inline_id.value_or( "" ) ) );

    jo.read( "hit_you_effect", hit_you_effect );
    jo.read( "hit_me_effect", hit_me_effect );
    jo.read( "emitter", emitter );

    load_intermittent_activation( *this, jo );
    load_activation_condition( *this, jo, is_child );

    for( JsonObject jsobj : jo.get_array( "ench_effects" ) ) {
        ench_effects.emplace( efftype_id( jsobj.get_string( "effect" ) ), jsobj.get_int( "intensity" ) );
    }

    optional( jo, was_loaded, "modified_bodyparts", modified_bodyparts );
    optional( jo, was_loaded, "mutations", mutations );

    optional( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "description", description );

    if( is_child ) {
        return;
    }

    load_add_and_multiply_dbl_or_var<enchant_vals::mod>( jo, "values", "value", values_add,
            values_multiply );

    load_add_and_multiply_dbl_or_var<skill_id>( jo, "skills", "value", skill_values_add,
            skill_values_multiply );

    load_add_and_multiply_dbl_or_var<std::string>( jo, "custom", "value", custom_values_add,
            custom_values_multiply );

    load_add_and_multiply_dbl_or_var<bodypart_str_id>( jo, "encumbrance_modifier", "part",
            encumbrance_values_add, encumbrance_values_multiply );

    load_add_and_multiply_dbl_or_var<bodypart_str_id>( jo, "max_hp_modifier", "part",
            max_hp_values_add, max_hp_values_multiply );

    load_limb_score_modifiers( *this, jo );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "melee_damage_bonus", "type",
            damage_values_add, damage_values_multiply );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "incoming_damage_mod", "type",
            armor_values_add, armor_values_multiply );

    load_add_and_multiply_dbl_or_var<damage_type_id>( jo, "incoming_damage_mod_post_absorbed", "type",
            extra_damage_add, extra_damage_multiply );

    load_special_visions( *this, jo, was_loaded );
}
