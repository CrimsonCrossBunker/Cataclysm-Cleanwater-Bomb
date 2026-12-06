#include "domains/systems/math_parser_jmath.h"

#include "domains/systems/string_id.h"
#include <map>
#include <string>
#include <string_view>

#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/math_parser.h"
#include "domains/systems/math_parser_diag.h"
#include "domains/systems/string_formatter.h"

namespace ccb::domains::registries
{
generic_factory<jmath_func> &jmath_func_registry()
{
    static generic_factory<jmath_func> jmath_func_factory( "jmath_function" );
    return jmath_func_factory;
}
} // namespace ccb::domains::registries

/** @relates string_id */
template <>
jmath_func const &string_id<jmath_func>::obj() const
{
    return ccb::domains::registries::jmath_func_registry().obj( *this );
}

/** @relates string_id */
template <>
bool string_id<jmath_func>::is_valid() const
{
    return ccb::domains::registries::jmath_func_registry().is_valid( *this );
}

void jmath_func::reset()
{
    ccb::domains::registries::jmath_func_registry().reset();
}

std::vector<jmath_func> const &jmath_func::get_all()
{
    return ccb::domains::registries::jmath_func_registry().get_all();
}

void jmath_func::load_func( const JsonObject &jo, std::string const &src )
{
    ccb::domains::registries::jmath_func_registry().load( jo, src );
}

void jmath_func::load( JsonObject const &jo, std::string_view /*src*/ )
{
    _finalized = false;
    optional( jo, was_loaded, "num_args", num_params );
    optional( jo, was_loaded, "return", _str );

    for( auto const &iter : get_all_diag_funcs() ) {
        if( std::string const idstr = id.str(); iter.first == idstr ) {
            jo.throw_error( string_format(
                                R"(jmath function "%s" shadows a built-in function with the same name.  You must rename it.)",
                                idstr ) );
        }
    }
}

void jmath_func::finalize_all()
{
    ccb::domains::registries::jmath_func_registry().finalize();
}

void jmath_func::finalize()
{
    if( _finalized ) {
        return;
    }
    _exp.parse( _str );
    _str.clear();
    _finalized = true;
}

double jmath_func::eval( const_dialogue const &d ) const
{
    return _exp.eval( d );
}

double jmath_func::eval( const_dialogue const &d, std::vector<double> const &params ) const
{
    const_dialogue d_next( d );
    for( std::vector<double>::size_type i = 0; i < params.size(); i++ ) {
        d_next.set_value( std::to_string( i ), params[i] );
    }

    return eval( d_next );
}
