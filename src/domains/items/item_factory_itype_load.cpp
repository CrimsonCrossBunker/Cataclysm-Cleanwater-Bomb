#include <item_source.h>
#include <iuse.h>
#include <mounted_charge.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <variant>

#include "ammo.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "color.h"
#include "coords_fwd.h"
#include "damage.h"
#include "debug.h"
#include "dialogue_helpers.h"
#include "effect_on_condition.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "fault.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "input.h"
#include "item.h"
#include "item_activation.h"
#include "item_contents.h"
#include "init.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse_actor.h"
#include "lua_platform_content.h"
#include "mapdata.h"
#include "material.h"
#include "math_parser_diag_value.h"
#include "options.h"
#include "output.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "remote_vehicle_activity.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vitamin.h"
#include "weighted_list.h"
#include "item_core_internal.h"

template <typename T> struct enum_traits;

namespace
{
class item_quality_reader : public generic_typed_reader<item_quality_reader>
{
    public:
        static constexpr bool read_objects = true;

        std::pair<quality_id, itype::item_quality> get_next( const JsonValue &val ) const {
            if( val.test_array() ) {
                // Legacy: ["CUT", 1]
                JsonArray arr = val.get_array();
                if( arr.size() != 2 ) {
                    arr.throw_error( "quality array must have exactly 2 entries [id, level]" );
                }
                return { quality_id( arr[0].get_string() ),
                         itype::item_quality{ arr[1].get_int(), 1.0f } };
            } else if( val.test_object() ) {
                // New: {"id": "CUT", "level": 1, "speed": 0.5}
                JsonObject obj = val.get_object();
                quality_id qid( obj.get_string( "id" ) );
                int level = obj.get_int( "level" );
                float speed = obj.get_float( "speed", 1.0f );
                if( speed <= 0.0f ) {
                    obj.throw_error_at( "speed", "quality speed must be > 0" );
                }
                return { qid, itype::item_quality{ level, speed } };
            } else if( val.test_string() ) {
                // Bare string: "COOK" (used in "delete" context)
                return { quality_id( val.get_string() ), itype::item_quality{ 0, 1.0f } };
            } else if( val.is_member() ) {
                // Map format: { "CUT": 1 }
                const JsonMember &jm = dynamic_cast<const JsonMember &>( val );
                return { quality_id( jm.name() ),
                         itype::item_quality{ static_cast<int>( val.get_float() ), 1.0f } };
            }
            val.throw_error( "quality entry must be an array, object, or string" );
        }

        // Override relative_next to bypass the supports_relative<item_quality> trait
        // which the PCH may evaluate before item_quality has operator+=.
        // "relative" on qualities means add to level, leave speed unchanged.
        template<typename C>
        void relative_next( JsonValue &jv, C &container ) const {
            auto parsed = get_next( jv );
            auto iter = container.find( parsed.first );
            if( iter == container.end() ) {
                jv.throw_error( "relative: no existing quality to modify" );
                return;
            }
            iter->second.level += parsed.second.level;
        }
};
} // namespace

//reads a single use_function from the provided JsonValue
static std::pair<std::string, use_function> use_function_reader_helper(
    std::map<std::string, int> &ammo_scale,
    std::string_view src, const JsonValue &val )
{
    if( val.test_object() ) {
        JsonObject use_obj = val.get_object();
        std::string type = use_obj.get_string( "type" );
        use_function method = Item_factory::read_use_function( use_obj, ammo_scale, type );

        if( !method.get_actor_ptr() ) {
            return std::make_pair( type, use_function() );
        }
        method.get_actor_ptr()->load( use_obj, std::string( src ) );
        return std::make_pair( type, method );
    } else if( val.test_array() ) {
        JsonArray use_arr = val.get_array();
        std::string type = use_arr.get_string( 0 );
        if( use_arr.has_int( 1 ) ) {
            ammo_scale.emplace( type, static_cast<int>( use_arr.get_float( 1 ) ) );
        }
        return std::make_pair( type, Item_factory::usage_from_string( type ) );
    } else if( val.test_string() ) {
        std::string type = val.get_string();
        return std::make_pair( type, Item_factory::usage_from_string( type ) );
    }
    val.throw_error( "use_function_reader element must be string, array, or object" );
    return std::make_pair( "", use_function() );
}

//reads use_function as either an object, array, or string into a map
namespace
{
class use_function_reader_map : public generic_typed_reader<use_function_reader_map>
{
    public:
        std::map<std::string, int> &ammo_scale;
        std::string_view src;
        use_function_reader_map( std::map<std::string, int> &ammo_scale, std::string_view src ) :
            ammo_scale( ammo_scale ), src( src ) {};
        std::pair<std::string, use_function> get_next( const JsonValue &val ) const {
            return use_function_reader_helper( ammo_scale, src, val );
        }
};
} // namespace

//reads use_function as either an object, array, or string
namespace
{
class use_function_reader_single : public generic_typed_reader<use_function_reader_single>
{
    public:
        std::map<std::string, int> &ammo_scale;
        std::string_view src;
        use_function_reader_single( std::map<std::string, int> &ammo_scale, std::string_view src ) :
            ammo_scale( ammo_scale ), src( src ) {
        };
        use_function get_next( const JsonValue &val ) const {
            return use_function_reader_helper( ammo_scale, src, val ).second;
        }
};
} // namespace

//reads snippet as array or string
namespace
{
class snippet_reader : public generic_typed_reader<snippet_reader>
{
    public:
        const itype &def;
        std::string_view src;
        explicit snippet_reader( const itype &def, std::string_view src ) : def( def ),
            src( src ) {};
        std::string get_next( const JsonValue &val ) const {
            if( val.test_array() ) {
                // auto-create a category that is unlikely to already be used and put the
                // snippets in it.
                std::string snippet_category = "auto:" + def.get_id().str();
                SNIPPET.add_snippets_from_json( snippet_category, val.get_array(), std::string( src ) );
                return snippet_category;
            } else {
                return val.get_string();
            }
            val.throw_error( "snippet category must be string or array of strings" );
            return "";
        }
};
} // namespace

namespace
{
enum class grip_val : int {
    BAD = 0,
    NONE = 1,
    SOLID = 2,
    WEAPON = 3,
    LAST = 4
};
} // namespace
template < >
struct enum_traits < grip_val > {
    static constexpr grip_val last = grip_val::LAST;
};
namespace
{
enum class length_val : int {
    HAND = 0,
    SHORT = 1,
    LONG = 2,
    LAST = 3
};
} // namespace
template < >
struct enum_traits < length_val > {
    static constexpr length_val last = length_val::LAST;
};
namespace
{
enum class surface_val : int {
    POINT = 0,
    LINE = 1,
    ANY = 2,
    EVERY = 3,
    LAST = 4
};
} // namespace
template < >
struct enum_traits < surface_val > {
    static constexpr surface_val last = surface_val::LAST;
};
namespace
{
enum class balance_val : int {
    CLUMSY = 0,
    UNEVEN = 1,
    NEUTRAL = 2,
    GOOD = 3,
    LAST = 4
};
} // namespace
template < >
struct enum_traits < balance_val > {
    static constexpr balance_val last = balance_val::LAST;
};

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<grip_val>( grip_val val )
{
    switch( val ) {
        case grip_val::BAD: return "bad";
        case grip_val::NONE: return "none";
        case grip_val::SOLID: return "solid";
        case grip_val::WEAPON: return "weapon";
        default: break;
    }
    cata_fatal( "Invalid grip val" );
}

template<>
std::string enum_to_string<length_val>( length_val val )
{
    switch( val ) {
        case length_val::HAND: return "hand";
        case length_val::SHORT: return "short";
        case length_val::LONG: return "long";
        default: break;
    }
    cata_fatal( "Invalid length val" );
}

template<>
std::string enum_to_string<surface_val>( surface_val val )
{
    switch( val ) {
        case surface_val::POINT: return "point";
        case surface_val::LINE: return "line";
        case surface_val::ANY: return "any";
        case surface_val::EVERY: return "every";
        default: break;
    }
    cata_fatal( "Invalid surface val" );
}

template<>
std::string enum_to_string<balance_val>( balance_val val )
{
    switch( val ) {
        case balance_val::CLUMSY: return "clumsy";
        case balance_val::UNEVEN: return "uneven";
        case balance_val::NEUTRAL: return "neutral";
        case balance_val::GOOD: return "good";
        default: break;
    }
    cata_fatal( "Invalid balance val" );
}
// *INDENT-ON*
} // namespace io

//a collection of int values that are summed to determine melee to_hit
namespace
{
struct melee_accuracy {
    grip_val grip = grip_val::WEAPON;
    length_val length = length_val::HAND;
    surface_val surface = surface_val::ANY;
    balance_val balance = balance_val::NEUTRAL;

    // all items have a basic accuracy of -2, per GAME_BALANCE.md
    static constexpr int base_acc = -2;
    // grip val should go from -1 to 2 but enum_to_string wants to start at 0
    static constexpr int grip_offset = -1;
    // surface val should from from -2 to 1 but enum_to_string wants to start at 0
    static constexpr int surface_offset = -2;
    // balance val should from from -2 to 1 but enum_to_string wants to start at 0
    static constexpr int balance_offset = -2;
    // all the constant offsets and the base accuracy together
    static constexpr int acc_offset = base_acc + grip_offset + surface_offset + balance_offset;
    int sum_values() const {
        return acc_offset + static_cast < int >( grip ) + static_cast < int >( length ) +
               static_cast < int >( surface ) + static_cast < int >( balance );
    }
    void deserialize( const JsonObject &jo );
};

void melee_accuracy::deserialize( const JsonObject &jo )
{
    bool was_loaded = false;
    optional( jo, was_loaded, "grip", grip, grip_val::WEAPON );
    optional( jo, was_loaded, "length", length, length_val::HAND );
    optional( jo, was_loaded, "surface", surface, surface_val::ANY );
    optional( jo, was_loaded, "balance", balance, balance_val::NEUTRAL );
}


//TO-DO: remove when legacy int-only JSON is removed
class melee_accuracy_reader : public generic_typed_reader < melee_accuracy_reader >
{
    public:
        itype &used_itype;
        explicit melee_accuracy_reader( itype &used_itype ) : used_itype( used_itype ) {};
        int get_next( const JsonValue &val ) const {
            // Reset to false so inherited legacy to_hit s aren't flagged
            used_itype.using_legacy_to_hit = false;
            if( val.test_int() ) {
                used_itype.using_legacy_to_hit = true;
                return val.get_int();
            } else if( val.test_object() ) {
                melee_accuracy temp;
                temp.deserialize( val.get_object() );
                return temp.sum_values();
            }
            val.throw_error( "melee_accuracy_reader element must be object or int" );
            return 0;
        }
        bool do_relative( const JsonObject &jo, std::string_view name, int &member ) const {
            if( jo.has_object( "relative" ) ) {
                JsonObject relative = jo.get_object( "relative" );
                relative.allow_omitted_members();
                // This needs to happen here, otherwise we get unvisited members
                if( !relative.has_member( name ) ) {
                    return false;
                }
                used_itype.using_legacy_to_hit = false; //inherited to-hit is false
                member += relative.get_int( name );
                return true;
            }
            return false;
        }
};
} // namespace

int Item_factory::melee_to_hit_from_profile( const std::string &grip, const std::string &length,
        const std::string &surface, const std::string &balance )
{
    const melee_accuracy profile{
        io::string_to_enum<grip_val>( grip ),
        io::string_to_enum<length_val>( length ),
        io::string_to_enum<surface_val>( surface ),
        io::string_to_enum<balance_val>( balance )
    };
    return profile.sum_values();
}

void itype::load( const JsonObject &jo, std::string_view src )
{
    units_bound_reader < units::mass > not_negative_mass{ 0_milligram };
    units_bound_reader < units::money > not_negative_money{ 0_cent };
    units_bound_reader < units::volume > not_negative_volume{ 0_ml };
    units_bound_reader < units::length > not_negative_length{ 0_mm };

    restore_on_out_of_scope restore_check_plural( check_plural );
    if( jo.has_string( "abstract" ) ) {
        check_plural = check_plural_t::none;
    }

    optional( jo, was_loaded, "category", category_force );
    optional( jo, was_loaded, "weight", weight, not_negative_mass );
    optional( jo, was_loaded, "integral_weight", integral_weight, not_negative_mass, -1_gram );
    optional( jo, was_loaded, "volume", volume );
    optional( jo, was_loaded, "longest_side", longest_side, -1_mm );
    optional( jo, was_loaded, "price", price, not_negative_money, 0_cent );
    optional( jo, was_loaded, "price_postapoc", price_post, not_negative_money, -1_cent );
    optional( jo, was_loaded, "stackable", stackable_ );
    // Allow stackable (non-ammo, non-comestible) items to define how many units
    // occupy one "volume" worth of stack, mirroring ammo/comestible stack_size.
    // Without this a stackable item is hard-pinned to stack_size=1 (see
    // item_factory finalize), which inflates volume for bulk powders/fuels that
    // used to be AMMO with a large count (e.g. chem_black_powder count:1000).
    optional( jo, was_loaded, "stack_size", stack_size, numeric_bound_reader < int > { 1 } );
    optional( jo, was_loaded, "integral_volume", integral_volume, not_negative_volume, -1_ml );
    optional( jo, was_loaded, "light", light_emission, 0 );
    optional( jo, was_loaded, "integral_longest_side", integral_longest_side, not_negative_length,
              -1_mm );
    optional( jo, was_loaded, "variant_type", variant_kind, itype_variant_kind::generic );
    optional( jo, was_loaded, "variants", variants, json_read_reader < itype_variant_data > {} );
    optional( jo, was_loaded, "container", default_container );
    optional( jo, was_loaded, "container_variant", default_container_variant );
    optional( jo, was_loaded, "sealed", default_container_sealed, true );

    optional( jo, was_loaded, "min_strength", min_str );
    optional( jo, was_loaded, "min_dexterity", min_dex );
    optional( jo, was_loaded, "min_intelligence", min_int );
    optional( jo, was_loaded, "min_perception", min_per );
    optional( jo, was_loaded, "emits", emits, auto_flags_reader < emit_id > {} );
    optional( jo, was_loaded, "explode_in_fire", explode_in_fire );
    optional( jo, was_loaded, "insulation", insulation_factor, 1.0f );
    optional( jo, was_loaded, "solar_efficiency", solar_efficiency );

    optional( jo, was_loaded, "fall_damage_reduction", fall_damage_reduction );
    optional( jo, was_loaded, "ascii_picture", picture_id );
    optional( jo, was_loaded, "repairs_with", repairs_with, auto_flags_reader < material_id > {} );
    optional( jo, was_loaded, "ememory_size", ememory_size );

    optional( jo, was_loaded, "color", color, nc_color_reader{}, c_white );

    optional( jo, was_loaded, "repairs_like", repairs_like );

    optional( jo, true, "weapon_category", weapon_category, auto_flags_reader < weapon_category_id > {} );

    optional( jo, was_loaded, "melee_damage", melee );
    if( jo.has_object( "mounted_charge" ) ) {
        if( !mounted_charge ) {
            mounted_charge.emplace();
        }
        mounted_charge->deserialize( jo.get_object( "mounted_charge" ) );
    } else if( jo.has_member( "mounted_charge" ) && jo.has_null( "mounted_charge" ) ) {
        jo.get_member( "mounted_charge" );
        mounted_charge.reset();
    }
    optional( jo, was_loaded, "thrown_damage", thrown_damage );
    optional( jo, was_loaded, "thrown_recovery_chance", thrown_recovery_chance,
              numeric_bound_reader{ 0, 100 }, 100 );
    ccb::internal::item_core_split::load_throw_correction( jo, throw_correction );
    optional( jo, was_loaded, "explosion", explosion );
    using_legacy_to_hit = false; //required for inherited but undefined "to_hit" field
    optional( jo, was_loaded, "to_hit", m_to_hit, melee_accuracy_reader{ *this }, -2 );
    float degrade_mult = 1.0f;
    optional( jo, false, "degradation_multiplier", degrade_mult, 1.0f );
    set_degradation_multiplier( degrade_mult );

    name.make_plural();
    mandatory( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "conditional_names", conditional_names );
    optional( jo, was_loaded, "description", description );
    //ACTION (use_function)
    optional( jo, was_loaded, "use_action", use_methods, use_function_reader_map{ ammo_scale, src } );
    optional( jo, was_loaded, "tick_action", tick_action, use_function_reader_map{ ammo_scale, src } );
    optional( jo, was_loaded, "countdown_action", countdown_action, use_function_reader_single{ ammo_scale, src } );
    optional( jo, was_loaded, "drop_action", drop_action, use_function_reader_single{ ammo_scale, src } );

    optional( jo, was_loaded, "symbol", sym );

    optional( jo, was_loaded, "material", materials,
              weighted_string_id_reader < material_id, int > {1} );
    bool first_pair = true;
    mat_portion_total = 0;
    for( const std::pair < const string_id < material_type>, int > &pair : materials ) {
        if( first_pair ) {
            default_mat = pair.first;
            first_pair = false;
        }
        mat_portion_total += pair.second;
    }

    optional( jo, was_loaded, "chat_topics", chat_topics );
    optional( jo, was_loaded, "phase", phase, phase_id::SOLID );
    item_display_type default_display_type = item_display_type::DEFAULT;
    if( get_option < bool > ( "SMART_DEFAULT_DISPLAY_TYPE" ) ) {
        if( phase == phase_id::LIQUID && volume > 0_ml ) {
            default_display_type = item_display_type::BY_VOLUME;
        }
    }
    optional( jo, was_loaded, "display_type", display_type, default_display_type );

    optional( jo, was_loaded, "nanofab_template_group", nanofab_template_group );

    optional( jo, was_loaded, "trait_group", trait_group );

    optional( jo, was_loaded, "template_requirements", template_requirements );

    optional( jo, was_loaded, "min_skills", min_skills, weighted_string_id_reader < skill_id, int > {1} );

    optional( jo, was_loaded, "memory_card", memory_card_data );

    optional( jo, was_loaded, "variables", item_variables );
    optional( jo, was_loaded, "flags", item_tags, auto_flags_reader < flag_id > {} );
    optional( jo, was_loaded, "source_monster", source_monster, mtype_id::NULL_ID() );

    if( jo.has_array( "faults" ) ) {
        for( JsonObject jo_f : jo.get_array( "faults" ) ) {
            if( jo_f.has_string( "fault" ) ) {
                const int fault_weight = jo_f.has_float( "weight" ) ? jo_f.get_float( "weight" ) : 100;
                faults.add( fault_id( jo_f.get_string( "fault" ) ), fault_weight );
            } else if( jo_f.has_string( "fault_group" ) ) {
                fault_groups.emplace_back(
                    jo_f.get_int( "weight_override", -1 ),
                    jo_f.get_int( "weight_add", 0 ),
                    static_cast < float >( jo_f.get_float( "weight_mult", 1.0f ) ),
                    jo_f.get_string( "fault_group" ) );
            } else {
                jo_f.throw_error( R"("faults" should specify either a "fault" or a "fault_group")" );
            }
        }
    }

    optional( jo, was_loaded, "qualities", qualities, item_quality_reader {} );
    optional( jo, was_loaded, "charged_qualities", charged_qualities, item_quality_reader {} );

    optional( jo, was_loaded, "properties", properties );
    optional( jo, was_loaded, "fertilizer_quality", fertilizer_quality );

    optional( jo, was_loaded, "max_worn", max_worn, MAX_WORN_PER_TYPE );

    optional( jo, was_loaded, "techniques", techniques, auto_flags_reader < matec_id > {} );

    optional( jo, was_loaded, "countdown_interval", countdown_interval );

    optional( jo, was_loaded, "transform_into", transform_into );

    if( jo.has_member( "revert_to" ) ) {
        item_transformation default_transformation;
        transform_into = default_transformation;
        mandatory( jo, was_loaded, "revert_to", transform_into.value().target );
    }

    if( jo.has_member( "revert_to" ) && jo.has_member( "transform_into" ) ) {
        jo.throw_error_at( "transform_into",
                           "Item specified both transform_into and revert_to: they're mutually exclusive" );
    }

    //First, check for copy-from
    if( jo.has_member( "copy-from" ) ) {
        itype_id copy_from_looks_like = itype_id( jo.get_string( "copy-from" ) );
        if( item_controller->has_template( copy_from_looks_like ) ) {
            looks_like = copy_from_looks_like;
        }
    }
    //then check for an overriding looks_like field
    jo.read( "looks_like", looks_like );

    if( jo.has_string( "abstract" ) ) {
        mandatory( jo, was_loaded, "abstract", id );
    } else {
        mandatory( jo, was_loaded, "id", id );
    }

    if( jo.has_member( "copy-from" ) ) {
        if( jo.has_member( "weight" ) ) {
            ccb::internal::item_core_split::pending_material_weight_adjustments().erase( id );
        } else {
            const itype_id parent_id( jo.get_string( "copy-from" ) );
            if( parent_id != id ) {
                const auto parent_it = ccb::internal::item_core_split::pending_material_weight_adjustments().find(
                                           parent_id );
                if( parent_it != ccb::internal::item_core_split::pending_material_weight_adjustments().end() ) {
                    ccb::internal::item_core_split::pending_material_weight_adjustments()[id] = parent_it->second;
                } else {
                    ccb::internal::item_core_split::pending_material_weight_adjustments().erase( id );
                }
            }
        }
    } else {
        ccb::internal::item_core_split::pending_material_weight_adjustments().erase( id );
    }

    // snippet_category should be loaded after def.id is determined
    optional( jo, was_loaded, "snippet_category", snippet_category, snippet_reader{ *this, src } );

    optional( jo, was_loaded, "pocket_data", pockets );

    if( jo.has_member( "firing_requirements" ) ) {
        firing_requirements.deserialize_firing_requirements( jo, "firing_requirements" );
    }
    if( jo.has_member( "consumption_per_use" ) ) {
        firing_requirements.deserialize_consumption_per_use( jo, "consumption_per_use" );
    }
    optional( jo, was_loaded, "legacy_charges_per_use_factor", legacy_charges_per_use_factor, 1 );

    load_slots( jo, was_loaded, src );

    optional( jo, was_loaded, "expand_snippets", expand_snippets );

    // potentially replace materials and update their values
    JsonObject replace_val = jo.get_object( "replace_materials" );
    replace_val.allow_omitted_members();
    for( JsonMember material : replace_val ) {
        replace_material( material_id( material.name() ), material_id( material.get_string() ) );
    }
}
