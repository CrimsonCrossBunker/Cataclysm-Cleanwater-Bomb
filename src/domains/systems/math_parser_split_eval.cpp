#include "domains/systems/math_parser.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stack>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_compiler_support.h"
#include "domains/systems/cata_utility.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/math_parser_diag.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_func.h"
#include "domains/systems/math_parser_impl.h"
#include "domains/systems/math_parser_jmath.h"
#include "domains/systems/math_parser_lex.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/map/point.h"
#include "domains/systems/math_parser_split_internal.h"

namespace
{
template<typename T, class C>
constexpr std::optional<T> _get_common( C const &cnt, std::string_view token )
{
    auto const it =
    std::find_if( cnt.cbegin(), cnt.cend(), [&token]( typename C::value_type const & c ) {
        return c.symbol == token;
    } );
    if( it != cnt.end() ) {
        return { & *it };
    }

    return std::nullopt;
}

std::vector<double> _eval_params( std::vector<thingie> const &params, const_dialogue const &d )
{
    std::vector<double> elems( params.size() );
    std::transform( params.begin(), params.end(), elems.begin(),
    [&d]( thingie const & e ) {
        return e.eval( d );
    } );
    return elems;
}

diag_value _get_diag_value( const_dialogue const &d, thingie const &param )
{
    diag_value val;
    std::visit( overloaded{
        [&val, &d]( array const & v )
        {
            diag_array arr;
            arr.reserve( v.params.size() );
            for( thingie const &t : v.params ) {
                arr.emplace_back( _get_diag_value( d, t ) );
            }
            val = diag_value{ arr };
        },
        [&val, &d]( var const & v )
        {
            val = read_var_value( v.varinfo, d );
        },
        [&val, &d]( auto const & v )
        {
            if constexpr( std::is_constructible_v<diag_value, decltype( v )> ) {
                val = diag_value{ v };
            } else if constexpr( v_has_eval<decltype( v )> ) {
                val = diag_value{ v.eval( d ) };
            } else {
                throw math::internal_error( "Unexpected argument type for dialogue function" );
            }
        },
    },
    param.data );
    return val;
}

template<typename T>
constexpr bool v_is_static = std::is_same_v<double, std::decay_t<T>> ||
                             std::is_same_v<std::string, std::decay_t<T>>;

} // namespace

namespace ccb::internal::math_parser_split
{
std::optional<double> get_constant( std::string_view token )
{
    if( std::optional<math_const const *> ret = _get_common<pmath_const>( constants, token ); ret ) {
        return ( *ret )->val;
    }
    return std::nullopt;
}

std::optional<double> get_number( std::string_view token )
{
    // FIXME: port to std::from_chars once double conversion is supported
    std::istringstream conv( std::string{ token } );
    conv.imbue( std::locale::classic() );
    std::optional<double> ret;
    double val = 0;
    conv >> val;
    if( conv && conv.eof() ) {
        ret.emplace( val );
    }

    return ret;
}

std::optional<pmath_func> get_function( std::string_view token )
{
    return _get_common<pmath_func>( functions, token );
}

std::optional<scoped_diag_proto> get_dialogue_func( std::string_view token )
{
    char scope = 'g';
    std::string_view scoped = token;
    if( token.size() > 2 && token[1] == '_' ) {
        scope = token[0];
        scoped = token.substr( 2, token.size() - 2 );
    }
    auto const &cnt_eval = get_all_diag_funcs();
    auto dfe = cnt_eval.find( scoped );
    if( dfe != cnt_eval.end() ) {
        if( dfe->second.scopes.find( scope ) == std::string_view::npos ) {
            throw math::syntax_error( "Scope %c is not valid for dialogue function %s() (valid scopes: %s)",
                                      scope, scoped, dfe->second.scopes );
        }

        return { { scoped, &dfe->second, scope } };
    }

    return std::nullopt;
}

std::optional<pbin_op> get_binary_op( std::string_view token )
{
    return _get_common<pbin_op>( binary_ops, token );
}

std::optional<punary_op> get_unary_op( std::string_view token )
{
    return _get_common<punary_op>( prefix_unary_ops, token );
}

std::optional<pass_op> get_ass_op( std::string_view token )
{
    return _get_common<pass_op>( ass_ops, token );
}

    std::string_view parse_state::expect_to_string( expect e ) {
        switch( e ) {
            // *INDENT-OFF*
            case expect::oper: return "operator";
            case expect::operand: return "operand";
            case expect::identifier: return "identifier";
            case expect::lparen: return "left parenthesis";
            case expect::rparen: return "right parenthesis";
            case expect::lbracket: return "left bracket";
            case expect::rbracket: return "right bracket";
            case expect::string: return "string delimiter";
            case expect::eof: return "EOF";
            // *INDENT-ON*
        }
        return "cookies";
    }

void parse_state::validate( expect next ) const {
        if( ( previous == expect::lparen && next == expect::rparen ) ||
            ( previous == expect::operand && next == expect::rbracket && allows_prefix_unary ) ) {
            return;
        }
        if( expected == expect::identifier && next == expect::operand ) {
            return;
        }
        expect const alias =
            next == expect::rparen || next == expect::rbracket ? expect::oper : next;
        if( expected != alias &&
            ( expected != expect::operand ||
              ( alias != expect::lparen && alias != expect::lbracket ) ) &&
            ( expected != expect::oper || alias != expect::eof ) ) {
            throw math::syntax_error( "Expected %s, got %s",
                                      expect_to_string( expected ),
                                      expect_to_string( next ) );
        }
    }

bool is_function( op_t const &op )
{
    return std::holds_alternative<pmath_func>( op ) ||
           std::holds_alternative<jmath_func_id>( op ) ||
           std::holds_alternative<scoped_diag_proto>( op );
}

bool is_identifier( thingie const &thing )
{
    return std::holds_alternative<var>( thing.data );
}

bool is_assign_target( thingie const &thing )
{
    return std::holds_alternative<var>( thing.data ) ||
           std::holds_alternative<dot_oper>( thing.data ) ||
           ( std::holds_alternative<func_diag>( thing.data ) &&
             std::get<func_diag>( thing.data ).fa != nullptr );
}

void validate_operand( thingie const &thing, std::string_view symbol )
{
    if( std::holds_alternative<std::string>( thing.data ) ) {
        throw math::syntax_error( R"(Operator "%s" does not support string operands)", symbol );
    }
    if( std::holds_alternative<array>( thing.data ) ) {
        throw math::syntax_error( R"(Operator "%s" does not support array operands)", symbol );
    }
}

void validate_unused_kwargs( pdiag_func df, std::map<std::string, thingie> const &kwargs )
{
    for( auto const &v : kwargs ) {
        if( std::find( df->kwargs.begin(), df->kwargs.end(), v.first ) == df->kwargs.end() ) {
            throw math::syntax_error( R"(Unused kwarg "%s")", v.first );
        }
    }
}
} // namespace ccb::internal::math_parser_split

func::func( std::vector<thingie> &&params_, math_func::f_t f_ ) : params( params_ ),
    f( f_ ) {}
func_jmath::func_jmath( std::vector<thingie> &&params_,
                        jmath_func_id const &id_ ) : params( params_ ),
    id( id_ ) {}

double func::eval( const_dialogue const &d ) const
{
    return f( d.world(), _eval_params( params, d ) );
}

double func_jmath::eval( const_dialogue const &d ) const
{
    return id->eval( d, _eval_params( params, d ) );
}

double var::eval( const_dialogue const &d ) const
{
    if( diag_value const *ret = maybe_read_var_value( varinfo, d ); ret ) {
        try {
            return ret->dbl( d );
        } catch( math::exception &ex ) {
            throw math::runtime_error(
                R"(Type mismatch in variable "%s" with value "%s": %s)", varinfo.name,
                ret->to_string(), ex.what() );
        }
    }
    return 0;
}

void var::assign( dialogue &d, double val ) const
{
    write_var_value( varinfo.type, varinfo.name, &d, val );
}

oper::oper( thingie l_, thingie r_, binary_op::f_t op_ ):
    l( std::make_shared<thingie>( std::move( l_ ) ) ),
    r( std::make_shared<thingie>( std::move( r_ ) ) ),
    op( op_ ) {}

double oper::eval( const_dialogue const &d ) const
{
    return ( *op )( l->eval( d ), r->eval( d ) );
}

dot_oper::dot_oper( var_info v_, std::string_view m_ ) : v( std::move( v_ ) )
{
    if( m_ != "x" && m_ != "y" && m_ != "z" ) {
        throw math::syntax_error( R"(Unknown tripoint member "%s" - valid options: x, y, z)", m_ );
    }

    member = m_.front();
}

double dot_oper::eval( const_dialogue const &d ) const
{
    tripoint_abs_ms const &tri = read_var_value( v, d ).tripoint( d );
    switch( member ) {
        case 'x':
            return tri.x();
        case 'y':
            return tri.y();
        case 'z':
            return tri.z();
        default:
            throw math::runtime_error( "invalid dot oper" );
    }
}

void dot_oper::assign( dialogue &d, double val ) const
{
    tripoint_abs_ms tri = read_var_value( v, d ).tripoint( d );
    switch( member ) {
        case 'x':
            tri.x() = val;
            break;
        case 'y':
            tri.y() = val;
            break;
        case 'z':
            tri.z() = val;
            break;
        default:
            throw math::runtime_error( "invalid dot oper" );
    }

    write_var_value( v.type, v.name, &d, tri );
}

kwarg::kwarg( std::string_view key_, thingie val_ )
    : key( key_ ),
      val( std::make_shared<thingie>( std::move( val_ ) ) ) {}

ternary::ternary( thingie cond_, thingie mhs_, thingie rhs_ )
    : cond( std::make_shared<thingie>( std::move( cond_ ) ) ),
      mhs( std::make_shared<thingie>( std::move( mhs_ ) ) ),
      rhs( std::make_shared<thingie>( std::move( rhs_ ) ) ) {}

double ternary::eval( const_dialogue const &d ) const
{
    return cond->eval( d ) > 0 ? mhs->eval( d ) : rhs->eval( d );
}

ass_oper::ass_oper( thingie lhs_, thingie mhs_, thingie rhs_, binary_op::f_t op_ )
    : lhs( std::make_shared<thingie>( std::move( lhs_ ) ) ),
      mhs( std::make_shared<thingie>( std::move( mhs_ ) ) ),
      rhs( std::make_shared<thingie>( std::move( rhs_ ) ) ),
      op( op_ ) {}

double ass_oper::eval( dialogue &d ) const
{
    std::visit( overloaded{
        [&d, this]( auto const & v ) -> void
        {
            if constexpr( v_has_assign<decltype( v )> )
            {
                double const val = op( mhs->eval( d ), rhs->eval( d ) ) ;
                v.assign( d, val );
            } else
            {
                throw math::internal_error( "math called assign() on unexpected node without assign()" );
            }
        },
    },
    lhs->data );

    return 0;
}

func_diag::func_diag( eval_f const &fe_, ass_f const &fa_, char s, std::vector<thingie> p,
                      std::map<std::string, thingie> k )
    : fe( fe_ ), fa( fa_ ), scope( s ), params( p.size() ), params_dyn( std::move( p ) ),
      kwargs_dyn( std::move( k ) )
{
    _update_diag_args<false>();
    _update_diag_kwargs<false>();
}

template<bool at_runtime>
void func_diag::_update_diag_args( const_dialogue const *d ) const
{
    for( std::size_t i = 0; i < params_dyn.size(); i++ ) {
        thingie const &thing = params_dyn[i];
        std::visit( overloaded{
            [thing, this, i, d]( auto const & v )
            {
                if constexpr( at_runtime ^ v_is_static<decltype( v )> ) {
                    params[i] = _get_diag_value( *d, thing );
                }
            },
        },
        thing.data );

    }
}

template<bool at_runtime>
void func_diag::_update_diag_kwargs( const_dialogue const *d ) const
{
    for( std::map<std::string, thingie>::value_type const &blorg : kwargs_dyn ) {
        std::visit( overloaded{
            [this, blorg, d]( auto const & v )
            {
                if constexpr( at_runtime ^ v_is_static<decltype( v )> ) {
                    kwargs.kwargs[ blorg.first ] = _get_diag_value( *d, blorg.second );
                }
            },
        },
        blorg.second.data );
    }
}


double func_diag::eval( const_dialogue const &d ) const
{
    if( fe != nullptr ) {
        _update_diag_args<true>( &d );
        _update_diag_kwargs<true>( &d );
        return fe( d, scope, params, kwargs );
    }
    throw math::internal_error( "math called eval() on unexpected function that cannot evaluate" );
}

void func_diag::assign( dialogue &d, double val ) const
{
    if( fa != nullptr ) {
        _update_diag_args<true>( &d );
        _update_diag_kwargs<true>( &d );
        fa( val, d, scope, params, kwargs );
        return;
    }
    throw math::internal_error( "math called assign() on unexpected function that cannot assign" );
}
