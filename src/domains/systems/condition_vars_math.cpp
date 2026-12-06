#include "domains/dialogue/condition.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/widget.h"
#include "domains/game/worldfactory.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"


namespace
{
struct deferred_math {
    JsonObject jo;
    std::string str;
    math_type_t type;
    std::shared_ptr<math_exp> exp;

    deferred_math( JsonObject const &jo_, std::string_view str_, math_type_t type_ )
        : jo( jo_ ), str( str_ ), type( type_ ), exp( std::make_shared<math_exp>() ) {

        jo.allow_omitted_members();
    }

    void _validate_type() const;
};


std::queue<deferred_math> &get_deferred_math()
{
    static std::queue<deferred_math> dfr_math;
    return dfr_math;
}

void clear_deferred_math()
{
    std::queue<deferred_math> empty;
    get_deferred_math().swap( empty );
}

std::shared_ptr<math_exp> &defer_math( JsonObject const &jo, std::string_view str,
                                       math_type_t type )
{
    get_deferred_math().emplace( jo, str, type );
    return get_deferred_math().back().exp;
}

}  // namespace

std::string get_talk_varname( const JsonObject &jo, std::string_view member )
{
    const std::string &var_basename = jo.get_string( std::string( member ) );
    return var_basename;
}

std::string get_talk_var_basename( const JsonObject &jo, std::string_view member,
                                   bool check_value )
{
    if( check_value && !( jo.has_string( "value" ) ||
                          jo.has_array( "possible_values" ) ) ) {
        jo.throw_error( "invalid " + std::string( member ) + " condition in " + jo.str() );
    }
    const std::string &var_basename = jo.get_string( std::string( member ) );
    return var_basename;
}

namespace
{

template<typename valueT, typename... funcT>
value_or_var_pair<valueT, funcT...> get_value_or_var_pair( const JsonValue &jv )
{
    value_or_var_pair<valueT, funcT...> ret_val;
    ret_val.deserialize( jv );
    return ret_val;
}

template<typename retT, typename... funcT>
value_or_var_pair<retT, funcT...> get_value_or_var_pair( const JsonObject &jo,
        std::string_view member, bool required, retT default_val )
{
    value_or_var_pair<retT, funcT...> ret_val;
    if( required ) {
        mandatory( jo, false, member, ret_val );
    } else {
        optional( jo, false, member, ret_val, default_val );
    }
    return ret_val;
}

} // namespace

dbl_or_var get_dbl_or_var( const JsonObject &jo, std::string_view member, bool required,
                           double default_val )
{
    return get_value_or_var_pair<double, eoc_math, runtime_dbl_provider>(
               jo, member, required, default_val );
}

duration_or_var get_duration_or_var( const JsonObject &jo, std::string_view member,
                                     bool required,
                                     time_duration default_val )
{
    return get_value_or_var_pair<time_duration, eoc_math, runtime_duration_provider>(
               jo, member, required, default_val );
}

str_or_var get_str_or_var( const JsonValue &jv, std::string_view /* member */, bool /* required */,
                           std::string_view /* default_val */ )
{

    str_or_var ret;
    ret.deserialize( jv );
    return ret;

}

translation_or_var get_translation_or_var( const JsonValue &jv, std::string_view /* member */,
        bool /* required */, const translation &/* default_val */ )
{
    translation_or_var ret;
    ret.deserialize( jv );
    return ret;
}

void var_info::deserialize( JsonValue const &jsin )
{
    _deserialize( jsin.get_object() );
}

void var_info::_deserialize( JsonObject const &jo )
{
    if( jo.has_member( "u_val" ) ) {
        type = var_type::u;
        name = get_talk_varname( jo, "u_val" );
    } else if( jo.has_member( "npc_val" ) ) {
        type = var_type::npc;
        name = get_talk_varname( jo, "npc_val" );
    } else if( jo.has_member( "global_val" ) ) {
        type = var_type::global;
        name = get_talk_varname( jo, "global_val" );
    } else if( jo.has_member( "var_val" ) ) {
        type = var_type::var;
        name = get_talk_varname( jo, "var_val" );
    } else if( jo.has_member( "context_val" ) ) {
        type = var_type::context;
        name = get_talk_varname( jo, "context_val" );
    } else {
        jo.allow_omitted_members();
        jo.throw_error( "invalid variable type: expected u/npc/global/var/context_val" );
    }

    if( jo.has_member( "default" ) ) {
        // loaded in value_or_var
        static_cast<void>( jo.get_member( "default" ) );
    }
}

var_info read_var_info( const JsonObject &jo )
{
    var_info temp;
    temp._deserialize( jo );
    return temp;
}

namespace
{

template<typename T>
void _write_var_value( var_type type, const std::string &name, dialogue *d,
                       T const &value )
{
    global_variables *const globvars = ( d != nullptr && d->world() != nullptr ) ?
                                       d->world()->global_vars() : nullptr;
    std::string ret;
    var_info vinfo( var_type::global, "" );
    switch( type ) {
        case var_type::global:
            if( globvars != nullptr ) {
                globvars->set_global_value( name, value );
            }
            break;
        case var_type::var:
            ret = d->get_value( name ).str();
            vinfo = process_variable( ret );
            _write_var_value( vinfo.type, vinfo.name, d, value );
            break;
        case var_type::u:
            if( d->has_alpha ) {
                d->actor( false )->set_value( name, value );
            } else {
                debugmsg( "Tried to use an invalid alpha talker.  %s", d->get_callstack() );
            }
            break;
        case var_type::npc:
            if( d->has_beta ) {
                d->actor( true )->set_value( name, value );
            } else {
                debugmsg( "Tried to use an invalid beta talker.  %s", d->get_callstack() );
            }
            break;
        case var_type::context:
            d->set_value( name, value );
            break;
        default:
            debugmsg( "Invalid type." );
            break;
    }
}

} // namespace

void write_var_value( var_type type, const std::string &name, dialogue *d,
                      std::string const &value )
{
    _write_var_value( type, name, d, value );
}

void write_var_value( var_type type, const std::string &name, dialogue *d,
                      double value )
{
    _write_var_value( type, name, d, value );
}

void write_var_value( var_type type, const std::string &name, dialogue *d,
                      tripoint_abs_ms const &value )
{
    _write_var_value( type, name, d, value );
}

void write_var_value( var_type type, const std::string &name, dialogue *d,
                      diag_value const &value )
{
    _write_var_value( type, name, d, value );
}

namespace ccb::internal::condition_split
{
bodypart_id get_bp_from_str( const std::string &ctxt )
{
    bodypart_id bid = bodypart_str_id::NULL_ID();
    if( !ctxt.empty() ) {
        bid = bodypart_id( ctxt );
        if( !bid.is_valid() ) {
            bid = bodypart_str_id::NULL_ID();
        }
    }
    return bid;
}
} // namespace ccb::internal::condition_split

void finalize_conditions()
{
    std::queue<deferred_math> &dfr = get_deferred_math();
    while( !dfr.empty() ) {
        deferred_math &math = dfr.front();
        try {
            math.exp->parse( math.str, false );
            math._validate_type();
        } catch( math::exception const &ex ) {
            JsonObject jo{ std::move( math.jo ) };
            clear_deferred_math();
            jo.throw_error_at( "math", ex.what() );
        }
        dfr.pop();
    }
}

template<class T>
static std::function<T( const_dialogue const & )> get_get_str_( const JsonObject &jo,
        const std::function<T( const std::string & )> &ret_func )
{
    if( !jo.has_string( "mutator" ) ) {
        return nullptr;
    }
    const std::string &mutator = jo.get_string( "mutator" );
    if( mutator == "mon_faction" ) {
        str_or_var mtypeid = get_str_or_var( jo.get_member( "mtype_id" ), "mtype_id" );
        return [mtypeid, ret_func]( const_dialogue const & d ) {
            return ret_func( ( static_cast<mtype_id>( mtypeid.evaluate( d ) ) )->default_faction.str() );
        };
    } else if( mutator == "game_option" ) {
        str_or_var option = get_str_or_var( jo.get_member( "option" ), "option" );
        return [option, ret_func]( const_dialogue const & d ) {
            return ret_func( options_manager::get_option<std::string>(
                                 d.world() != nullptr ? d.world()->options() : nullptr,
                                 option.evaluate( d ) ) );
        };
    } else if( mutator == "valid_technique" ) {
        std::vector<str_or_var> blacklist;
        if( jo.has_array( "blacklist" ) ) {
            for( const JsonValue &jv : jo.get_array( "blacklist" ) ) {
                blacklist.push_back( get_str_or_var( jv, "blacklist" ) );
            }
        }

        bool crit = jo.get_bool( "crit", false );
        bool dodge_counter = jo.get_bool( "dodge_counter", false );
        bool block_counter = jo.get_bool( "block_counter", false );

        return [blacklist, crit, dodge_counter, block_counter, ret_func]( const_dialogue const & d ) {
            std::vector<matec_id> bl;
            bl.reserve( blacklist.size() );
            for( const str_or_var &sv : blacklist ) {
                bl.emplace_back( sv.evaluate( d ) );
            }
            return ret_func( d.const_actor( false )->get_random_technique( *d.const_actor(
                        true )->get_const_creature(),
                    crit, dodge_counter, block_counter, bl ).str() );
        };
    } else if( mutator == "topic_item" ) {
        return [ret_func]( const_dialogue const & d ) {
            return ret_func( d.cur_item.str() );
        };
    }

    return nullptr;
}

template<class T>
static std::function<T( const_dialogue const & )> get_get_translation_( const JsonObject &jo,
        const std::function<T( const translation & )> &ret_func )
{
    // straight translation - used by diag_value_or_var
    if( jo.get_bool( "i18n", false ) && jo.has_string( "str" ) ) {
        translation tr;
        tr.deserialize( jo.get_member( "str" ) );
        return [tr, ret_func]( const_dialogue const &/* d */ ) {
            return ret_func( tr );
        };
    }

    if( !jo.has_string( "mutator" ) ) {
        return nullptr;
    }
    std::string const &mutator = jo.get_string( "mutator" );
    if( mutator == "ma_technique_description" ) {
        str_or_var ma = get_str_or_var( jo.get_member( "matec_id" ), "matec_id" );

        return [ma, ret_func]( const_dialogue const & d ) {
            return ret_func( matec_id( ma.evaluate( d ) )->description );
        };
    } else if( mutator == "ma_technique_name" ) {
        str_or_var ma = get_str_or_var( jo.get_member( "matec_id" ), "matec_id" );

        return [ma, ret_func]( const_dialogue const & d ) {
            return ret_func( matec_id( ma.evaluate( d ) )->name );
        };
    }

    return nullptr;
}

template struct string_mutator<std::string>;
template struct string_mutator<translation>;

template<>
void string_mutator<translation>::deserialize( JsonValue const &jsin )
{
    JsonObject const &jo = jsin.get_object();
    ret_func = get_get_str_<translation>( jo, []( const std::string & s ) {
        return no_translation( s );
    } );

    if( !ret_func ) {
        ret_func = get_get_translation_<translation>( jo, []( const translation & t ) {
            return t;
        } );
        if( !ret_func ) {
            jo.allow_omitted_members();
            throw JsonError( "invalid string mutator" );
        }
    }
}

template<>
void string_mutator<std::string>::deserialize( JsonValue const &jsin )
{
    JsonObject const &jo = jsin.get_object();
    ret_func = get_get_str_<std::string>( jo, []( const std::string & s ) {
        return s;
    } );

    if( !ret_func ) {
        ret_func = get_get_translation_<std::string>( jo, []( const translation & t ) {
            return t.translated();
        } );
        if( !ret_func ) {
            jo.allow_omitted_members();
            throw JsonError( "invalid string mutator" );
        }
    }
}

namespace
{
// *******
// Stop adding garbage to this list and write specific math functions instead
// *******
std::unordered_map<std::string_view, int ( const_talker::* )() const> const f_get_vals = {
    { "activity_level", &const_talker::get_activity_level },
    { "age", &const_talker::get_age },
    { "anger", &const_talker::get_anger },
    { "bmi_permil", &const_talker::get_bmi_permil },
    { "cash", &const_talker::cash },
    { "difficulty", &const_talker::get_difficulty },
    { "dexterity_base", &const_talker::get_dex_max },
    { "dexterity_bonus", &const_talker::get_dex_bonus },
    { "dexterity", &const_talker::dex_cur },
    { "exp", &const_talker::get_kill_xp },
    { "sleepiness", &const_talker::get_sleepiness },
    { "fine_detail_vision_mod", &const_talker::get_fine_detail_vision_mod },
    { "focus", &const_talker::focus_cur },
    { "focus_effective", &const_talker::focus_effective_cur },
    { "friendly", &const_talker::get_friendly },
    { "grab_strength", &const_talker::get_grab_strength },
    { "height", &const_talker::get_height },
    { "hunger", &const_talker::get_hunger },
    { "instant_thirst", &const_talker::get_instant_thirst },
    { "intelligence_base", &const_talker::get_int_max },
    { "intelligence_bonus", &const_talker::get_int_bonus },
    { "intelligence", &const_talker::int_cur },
    { "mana_max", &const_talker::mana_max },
    { "mana", &const_talker::mana_cur },
    { "morale", &const_talker::morale_cur },
    { "owed", &const_talker::debt },
    { "oxygen", &const_talker::get_oxygen },
    { "perception_base", &const_talker::get_per_max },
    { "perception_bonus", &const_talker::get_per_bonus },
    { "perception", &const_talker::per_cur },
    { "pkill", &const_talker::get_pkill },
    { "pos_z", &const_talker::posz },
    { "rad", &const_talker::get_rad },
    { "size", &const_talker::get_size },
    { "sleep_deprivation", &const_talker::get_sleep_deprivation },
    { "sold", &const_talker::sold },
    { "stamina", &const_talker::get_stamina },
    { "stamina_max", &const_talker::get_stamina_max },
    { "stim", &const_talker::get_stim },
    { "sensitive", &const_talker::get_sensitive },
    { "sensitive_mod", &const_talker::get_sensitive_mod },
    { "strength_base", &const_talker::get_str_max },
    { "strength_bonus", &const_talker::get_str_bonus },
    { "strength", &const_talker::str_cur },
    { "thirst", &const_talker::get_thirst },
    { "count", &const_talker::get_count },
    { "vehicle_facing", &const_talker::get_vehicle_facing },
    { "current_speed", &const_talker::get_current_speed },
    { "unloaded_weight", &const_talker::get_unloaded_weight },
    { "friendly_passenger_count", &const_talker::get_friendly_passenger_count },
    { "hostile_passenger_count", &const_talker::get_hostile_passenger_count }
};
} // namespace

// *******
// Stop adding garbage to this function and write specific math functions instead
// *******
double  conditional_t::get_legacy_dbl( const_dialogue const &d, std::string_view checked_value,
                                       char scope )
{
    const bool is_npc = scope == 'n';

    if( auto iter = f_get_vals.find( checked_value ); iter != f_get_vals.end() ) {
        return ( d.const_actor( is_npc )->*( iter->second ) )();

    } else if( checked_value == "allies" ) {
        if( is_npc ) {
            throw math::runtime_error( "Can't get allies count for NPCs" );
        }
        return d.world() != nullptr ? static_cast<double>( ccb::domains::game::allies( *d.world() ).size() )
               : 0.0;
    } else if( checked_value == "dodge" ) {
        return d.const_actor( is_npc )->get_const_character()->get_dodge();
    } else if( checked_value == "power_percentage" ) {
        // Energy in milijoule
        units::energy::value_type power_max = d.const_actor( is_npc )->power_max().value();
        if( power_max == 0 ) {
            return 0.0; //Default value if character does not have power, avoids division with 0.
        }
        return static_cast<double>( d.const_actor( is_npc )->power_cur().value() * 100.0L / power_max );
    } else if( checked_value == "mana_percentage" ) {
        int mana_max = d.const_actor( is_npc )->mana_max();
        if( mana_max == 0 ) {
            return 0.0; //Default value if character does not have mana, avoids division with 0.
        }
        return d.const_actor( is_npc )->mana_cur() * 100.0 / mana_max;
    } else if( checked_value == "body_temp" ) {
        return units::to_legacy_bodypart_temp( d.const_actor( is_npc )->get_body_temp() );
    } else if( checked_value == "body_temp_delta" ) {
        return units::to_legacy_bodypart_temp_delta( d.const_actor( is_npc )->get_body_temp_delta() );
    } else if( checked_value == "power" ) {
        // Energy in milijoule
        return static_cast<double>( d.const_actor( is_npc )->power_cur().value() );
    } else if( checked_value == "power_max" ) {
        // Energy in milijoule
        return static_cast<double>( d.const_actor( is_npc )->power_max().value() );
    } else if( checked_value == "pos_x" ) {
        return static_cast<double>( d.const_actor( is_npc )->pos_abs().x() );
    } else if( checked_value == "pos_y" ) {
        return static_cast<double>( d.const_actor( is_npc )->pos_abs( ).y() );
    }
    throw math::runtime_error( string_format( R"(Invalid aspect "%s" for val())", checked_value ) );
}

namespace
{
// *******
// Stop adding garbage to this list and write specific math functions instead
// *******
std::unordered_map<std::string_view, void ( talker::* )( int )> const f_set_vals = {
    { "age", &talker::set_age },
    { "anger", &talker::set_anger },
    { "cash", &talker::set_cash },
    { "dexterity_base", &talker::set_dex_max },
    { "dexterity_bonus", &talker::set_dex_bonus },
    { "exp", &talker::set_kill_xp },
    { "sleepiness", &talker::set_sleepiness },
    { "friendly", &talker::set_friendly },
    { "height", &talker::set_height },
    { "intelligence_base", &talker::set_int_max },
    { "intelligence_bonus", &talker::set_int_bonus },
    { "mana", &talker::set_mana_cur },
    { "morale", &talker::set_morale },
    { "oxygen", &talker::set_oxygen },
    { "perception_base", &talker::set_per_max },
    { "perception_bonus", &talker::set_per_bonus },
    { "pkill", &talker::set_pkill },
    { "rad", &talker::set_rad },
    { "sleep_deprivation", &talker::set_sleep_deprivation },
    { "stamina", &talker::set_stamina },
    { "stim", &talker::set_stim },
    { "sensitive", &talker::set_sensitive },
    { "sensitive_mod", &talker::set_sensitive_mod },
    { "strength_base", &talker::set_str_max },
    { "strength_bonus", &talker::set_str_bonus },
    { "thirst", &talker::set_thirst },
};
} // namespace

// *******
// Stop adding garbage to this function and write specific math functions instead
// *******
void conditional_t::set_legacy_dbl( dialogue &d, double input, std::string_view checked_value,
                                    char scope )
{
    const bool is_npc = scope == 'n';

    if( auto iter = f_set_vals.find( checked_value ); iter != f_set_vals.end() ) {
        ( d.actor( is_npc )->*( iter->second ) )( input );

    } else if( checked_value == "owed" ) {
        d.actor( is_npc )->add_debt( input - d.actor( is_npc )->debt() );
    } else if( checked_value == "sold" ) {
        d.actor( is_npc )->add_sold( input - d.actor( is_npc )->sold() );
    } else if( checked_value == "pos_x" ) {
        tripoint_abs_ms const tr = d.actor( is_npc )->pos_abs();
        d.actor( is_npc )->set_pos( tripoint_abs_ms( static_cast<int>( input ), tr.y(), tr.z() ) );
    } else if( checked_value == "pos_y" ) {
        tripoint_abs_ms const tr = d.actor( is_npc )->pos_abs();
        d.actor( is_npc )->set_pos( tripoint_abs_ms( tr.x(), static_cast<int>( input ), tr.z() ) );
    } else if( checked_value == "pos_z" ) {
        tripoint_abs_ms const tr = d.actor( is_npc )->pos_abs();
        d.actor( is_npc )->set_pos( tripoint_abs_ms( tr.xy(), static_cast<int>( input ) ) );
    } else if( checked_value == "power" ) {
        // Energy in milijoule
        d.actor( is_npc )->set_power_cur( 1_mJ * input );
    } else if( checked_value == "power_percentage" ) {
        // Energy in milijoule
        d.actor( is_npc )->set_power_cur( ( d.actor( is_npc )->power_max() * input ) / 100 );
    } else if( checked_value == "focus" ) {
        d.actor( is_npc )->mod_focus( input - d.actor( is_npc )->focus_cur() );
    } else if( checked_value == "mana_percentage" ) {
        d.actor( is_npc )->set_mana_cur( ( d.actor( is_npc )->mana_max() * input ) / 100 );
    } else {
        throw math::runtime_error( string_format( R"(Invalid aspect "%s" for val())", checked_value ) );
    }
}

void deferred_math::_validate_type() const
{
    math_type_t exp_type = exp->get_type();
    if( exp_type == math_type_t::assign && type != math_type_t::assign ) {
        throw math::syntax_error(
            R"(Assignment operators can't be used in this context.  Did you mean to use "=="? )" );
    } else if( exp_type != math_type_t::assign && type == math_type_t::assign ) {
        throw math::syntax_error( R"(Eval statement in assignment context has no effect)" );
    }
}

void eoc_math::from_json( const JsonObject &jo, std::string_view member, math_type_t type_ )
{
    if( !jo.has_array( member ) ) {
        throw JsonError( "invalid math object" );
    }
    JsonArray const objects = jo.get_array( member );
    std::string combined;
    for( size_t i = 0; i < objects.size(); i++ ) {
        combined.append( objects.get_string( i ) );
    }
    exp = defer_math( jo, combined, type_ );
}

void eoc_math::deserialize( JsonValue const &jsin )
{
    from_json( jsin.get_object(), "math", math_type_t::ret );
}

template<typename D>
double eoc_math::act( D &d ) const
{
    try {
        return exp->eval( d );
    } catch( math::exception const &re ) {
        debugmsg( "%s\n\n%s", re.what(), d.get_callstack() );
    }

    return 0;
}

template double eoc_math::act( dialogue &d ) const;
template double eoc_math::act( const_dialogue const &d ) const;
