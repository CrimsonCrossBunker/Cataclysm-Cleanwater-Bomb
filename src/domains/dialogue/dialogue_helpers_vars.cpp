#include "domains/dialogue/dialogue_helpers.h"

#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <string>
#include <type_traits>
#include <variant>

#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"

#include "sim/world/world_runtime.h"
diag_value const &read_var_value( const var_info &info, const_dialogue const &d )
{
    static diag_value const null_val;
    diag_value const *ret = maybe_read_var_value( info, d );
    return ret ? *ret : null_val;
}

diag_value const *maybe_read_var_value( const var_info &info, const_dialogue const &d )
{
    const ccb::sim::WorldRuntime *const wr = d.world();
    switch( info.type ) {
        case var_type::global: {
            global_variables *const globvars = wr != nullptr ? wr->global_vars() : nullptr;
            return globvars != nullptr ? globvars->maybe_get_global_value( info.name ) : nullptr;
        }
        case var_type::context:
            return d.maybe_get_value( info.name );
        case var_type::u: {
            const_talker const *alpha = d.const_actor( false );
            return alpha ? alpha->maybe_get_value( info.name ) : nullptr;
        }
        case var_type::npc: {
            const_talker const *beta = d.const_actor( true );
            return beta ? beta->maybe_get_value( info.name ) : nullptr;
        }
        case var_type::var: {
            diag_value const *const var_val = d.maybe_get_value( info.name );
            return var_val ? maybe_read_var_value( process_variable( var_val->str() ), d ) : nullptr;
        }
        case var_type::last:
            return nullptr;
    }
    return nullptr;
}

void var_info::deserialize( JsonValue const &jsin )
{
    _deserialize( jsin.get_object() );
}

void var_info::_deserialize( JsonObject const &jo )
{
    if( jo.has_member( "u_val" ) ) {
        type = var_type::u;
        name = jo.get_string( "u_val" );
    } else if( jo.has_member( "npc_val" ) ) {
        type = var_type::npc;
        name = jo.get_string( "npc_val" );
    } else if( jo.has_member( "global_val" ) ) {
        type = var_type::global;
        name = jo.get_string( "global_val" );
    } else if( jo.has_member( "var_val" ) ) {
        type = var_type::var;
        name = jo.get_string( "var_val" );
    } else if( jo.has_member( "context_val" ) ) {
        type = var_type::context;
        name = jo.get_string( "context_val" );
    } else {
        jo.allow_omitted_members();
        jo.throw_error( "invalid variable type: expected u/npc/global/var/context_val" );
    }

    if( jo.has_member( "default" ) ) {
        static_cast<void>( jo.get_member( "default" ) );
    }
}

namespace
{

template<typename T>
void _write_var_value( var_type type, const std::string &name, dialogue *d,
                       T const &value )
{
    global_variables *const globvars = ( d != nullptr && d->world() != nullptr ) ?
                                       d->world()->global_vars() : nullptr;
    switch( type ) {
        case var_type::global:
            if( globvars != nullptr ) {
                globvars->set_global_value( name, value );
            }
            break;
        case var_type::var: {
            const std::string ret = d->get_value( name ).str();
            const var_info vinfo = process_variable( ret );
            _write_var_value( vinfo.type, vinfo.name, d, value );
            break;
        }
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

var_info process_variable( const std::string &type )
{
    var_type vt = var_type::global;
    std::string ret_str = type;

    if( type.compare( 0, 2, "u_" ) == 0 ) {
        vt = var_type::u;
        ret_str = type.substr( 2, type.size() - 2 );
    } else if( type.compare( 0, 2, "n_" ) == 0 ) {
        vt = var_type::npc;
        ret_str = type.substr( 2, type.size() - 2 );
    } else if( type.compare( 0, 1, "_" ) == 0 ) {
        vt = var_type::context;
        ret_str = type.substr( 1, type.size() - 1 );
    }

    return { vt, ret_str };
}

namespace
{

template<typename valueT, typename funcT>
valueT _evaluate_func( const_dialogue const &d, funcT const &arg )
{
    return arg( d );
}

template<typename valueT>
valueT dv_to_T( diag_value const &dv )
{
    if constexpr( std::is_same_v<valueT, diag_value> ) {
        return dv;
    } else if constexpr( std::is_same_v<valueT, std::string> ) {
        return dv.str();
    } else if constexpr( std::is_same_v<valueT, double> ) {
        return dv.dbl();
    } else if constexpr( std::is_same_v<valueT, time_duration> ) {
        return time_duration::from_turns( dv.dbl() );
    } else if constexpr( std::is_same_v<valueT, translation> ) {
        // translated when set
        return translation::no_translation( dv.str() );
    }
}

template<typename V, typename T>
bool try_deserialize_type( V &v, JsonValue const &jsin )
{
    if constexpr( std::is_same_v<T, diag_value> ) {
        // ~copy of JsonValue::read() since we need to pass an extra arg to deserialize
        diag_value dv;
        try {
            dv._deserialize( jsin, false );
        } catch( JsonError const &/* je */ ) {
            return false;
        }
        v = dv;
        return true;
    } else if constexpr( std::is_same_v<T, runtime_dbl_provider> ||
                         std::is_same_v<T, runtime_duration_provider> ) {
        static_cast<void>( v );
        static_cast<void>( jsin );
        return false;
    } else if( T t; jsin.read( t, false ) ) {
        v = t;
        return true;
    }

    return false;
}

template<typename V, typename... T>
bool deserialize_variant( V &v, JsonValue const &jsin )
{
    // NOLINTNEXTLINE(cata-avoid-alternative-tokens) broken check
    return ( try_deserialize_type<V, T>( v, jsin ) || ... );
}

} // namespace

template<typename valueT, typename... funcT>
void value_or_var<valueT, funcT...>::deserialize( JsonValue const &jsin )
{
    if( deserialize_variant<decltype( val ), valueT, var_info, funcT...>( val, jsin ) ) {

        if( std::holds_alternative<var_info>( val ) ) {
            JsonObject const &jo_vi = jsin.get_object();
            optional( jo_vi, false, "default", default_val );
            jo_vi.allow_omitted_members();
        }
    } else {
        jsin.throw_error( "No valid value for value_or_var" );
    }
}

template<typename valueT, typename... funcT>
valueT value_or_var<valueT, funcT...>::constant() const
{
    return std::visit( overloaded{
        []( valueT const & tv ) -> valueT
        {
            return tv;
        },
        []( auto const & /* v */ ) -> valueT
        {
            debugmsg( "this value_or_var is not a constant" );

            static const valueT nulltv{};
            return nulltv;
        },
    },
    val );
}
template<typename valueT, typename... funcT>
valueT value_or_var<valueT, funcT...>::evaluate( const_dialogue const &d ) const
{
    return std::visit( overloaded{
        []( valueT const & tv ) -> valueT
        {
            return tv;
        },
        [&d, this]( var_info const & v ) -> valueT
        {
            if( diag_value const *dv = maybe_read_var_value( v, d ); dv != nullptr )
            {
                return dv_to_T<valueT>( *dv );
            }
            if( default_val )
            {
                return *default_val;
            }

            static const valueT nulltv{};
            return nulltv;
        },
        [&d]( auto const & v ) -> valueT
        {
            return _evaluate_func<valueT>( d, v );
        }
    },
    val );
}

template<typename valueT, typename... funcT>
void value_or_var_pair<valueT, funcT...>::deserialize( JsonValue const &jsin )
{
    if( jsin.test_array() ) {
        JsonArray ja = jsin.get_array();
        if( size_t size = ja.size(); size > 2 ) {
            ja.throw_error( string_format( "Too many values in array - expected 2, got %i", size ) );
        }

        ja.next_value().read( min, true );
        ja.next_value().read( max, true );
    } else {
        jsin.read( min, true );
    }
}

template<typename valueT, typename... funcT>
valueT value_or_var_pair<valueT, funcT...>::evaluate( const_dialogue const &d ) const
{
    if( max ) {
        return ccb::sim::random::range( d.world(),  min.evaluate( d ), max->evaluate( d ) );
    }
    return min.evaluate( d );
}

template struct value_or_var<double, runtime_dbl_provider>;
template struct value_or_var_pair<double, runtime_dbl_provider>;
template struct value_or_var<time_duration, runtime_duration_provider>;
template struct value_or_var_pair<time_duration, runtime_duration_provider>;
template struct value_or_var<std::string>;
template struct value_or_var<translation>;
