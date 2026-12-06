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

class math_exp::math_exp_impl
{
    public:
        math_exp_impl() = default;
        explicit math_exp_impl( thingie &&t ): tree( t ) {}

        bool parse( std::string_view str, bool handle_errors ) {
            if( str.empty() ) {
                return false;
            }
            try {
                _parse( str );
            } catch( math::syntax_error const &ex ) {
                if( handle_errors ) {
                    debugmsg( error( str, ex.what() ) );
                    ops = {};
                    output = {};
                    arity = {};
                    tree = thingie { 0.0 };
                    return false;
                }

                throw math::exception( error( str, ex.what() ) );
            }
            return true;
        }
        double eval( const_dialogue const &d ) const {
            return tree.eval( d );
        }
        double eval( dialogue &d ) const {
            return tree.eval( d );
        }

        math_type_t get_type() const {
            return type;
        }

    private:
        struct op_ctxt {
            op_t op;
            std::string_view pos;

            op_ctxt( op_t op_, std::string_view pos_ ): op( op_ ), pos( pos_ ) {};
        };
        std::stack<op_ctxt> ops;
        std::stack<thingie> output;
        struct arity_t {
            enum class type_t {
                func = 0,
                parens,
                array,
                ternary,
            };
            arity_t( std::string_view sym_, int expected_, type_t type_, bool stringy_ = false ) : sym( sym_ ),
                expected( expected_ ), type( type_ ), stringy( stringy_ ) {}
            std::string_view sym;
            int current{};
            size_t nkwargs{};
            int expected{};
            type_t type{};
            bool stringy{};

            bool allows_comma() const {
                return type == type_t::func || type == type_t::array;
            }
        };
        std::stack<arity_t> arity;
        thingie tree{ 0.0 };
        std::string_view parse_position;
        ccb::internal::math_parser_split::parse_state state;
        math_type_t type = math_type_t::ret;

        void _parse( std::string_view str );
        void parse_string( std::string_view token );
        void parse_number( std::string_view token );
        void parse_id( std::string_view token );
        void parse_bin_op( pbin_op const &op, std::string_view pos );
        void parse_ass_op( pass_op const &op, std::string_view pos );
        void parse_diag_f( std::string_view symbol, scoped_diag_proto const &token );
        void parse_comma();
        void parse_lparen( std::string_view pos, arity_t::type_t type = arity_t::type_t::parens );
        void parse_rparen( std::string_view pos );
        void parse_lbracket( std::string_view pos );
        void parse_rbracket( std::string_view pos );
        void new_func();
        void new_oper();
        void new_var( std::string_view str );
        void new_kwarg( thingie &lhs, thingie &rhs );
        void new_ternary( thingie &lhs, thingie &rhs );
        void new_array();
        void maybe_first_argument();
        std::string error( std::string_view str, std::string_view what );
        static void validate_string( std::string_view str, std::string_view badlist );
        template<typename C>
        static std::vector<diag_value> _get_diag_args( const_dialogue const &d,
                std::vector<thingie> const &params_ );
};

void math_exp::math_exp_impl::maybe_first_argument()
{
    if( !arity.empty() && arity.top().allows_comma() && arity.top().current == 0 ) {
        arity.top().current++;
    }
}

void math_exp::math_exp_impl::_parse( std::string_view str )
{
    state = {};
    math::lexer lex( str );
    for( math::token const &lexed : lex.tokens() ) {
        std::string_view token = lexed.str;
        parse_position = token;
        if( lexed.type == math::token_t::string ) {
            parse_string( token );

        } else if( lexed.type == math::token_t::id ) {
            parse_id( token );

        } else if( lexed.type == math::token_t::number ) {
            parse_number( token );

        } else if( std::optional<punary_op> op = ccb::internal::math_parser_split::get_unary_op( token ); op && state.allows_prefix_unary ) {
            state.validate( ccb::internal::math_parser_split::parse_state::expect::operand );
            ops.emplace( *op, token );
            state.set( ccb::internal::math_parser_split::parse_state::expect::operand );

        } else if( std::optional<pbin_op> op = ccb::internal::math_parser_split::get_binary_op( token ); op ) {
            parse_bin_op( *op, token );

        } else if( std::optional<pass_op> op = ccb::internal::math_parser_split::get_ass_op( token ); op ) {
            parse_ass_op( *op, token );

        } else if( token == "," ) {
            parse_comma();

        } else if( token == "(" ) {
            parse_lparen( token );

        } else if( token == ")" ) {
            parse_rparen( token );

        } else if( token == "[" ) {
            parse_lbracket( token );

        } else if( token == "]" ) {
            parse_rbracket( token );

        } else {
            throw math::syntax_error( "Unknown operator %s", token );
        }
    }
    state.validate( ccb::internal::math_parser_split::parse_state::expect::eof );
    while( !ops.empty() ) {
        op_t const &op = ops.top().op;
        parse_position = ops.top().pos;
        if( std::holds_alternative<paren>( op ) && std::get<paren>( op ) == paren::left ) {
            throw math::syntax_error( "Unterminated left paranthesis" );
        }
        if( std::holds_alternative<paren>( op ) && std::get<paren>( op ) == paren::left_sq ) {
            throw math::syntax_error( "Unterminated left bracket" );
        }
        new_oper();
    }

    tree = std::move( output.top() );

    if( output.size() != 1 ) {
        throw math::internal_error( "Invalid expression.  That's all we know.  Blame andrei." );
    }
    output.pop();
}

void math_exp::math_exp_impl::parse_string( std::string_view token )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::operand );
    maybe_first_argument();
    if( arity.empty() || !arity.top().stringy ) {
        throw math::syntax_error( "String arguments can only be used in dialogue functions" );
    }

    std::string str( token );
    str.erase( std::remove( str.begin(), str.end(), '\\' ), str.end() );

    output.emplace( std::in_place_type_t<std::string>(), str );

    state.set( ccb::internal::math_parser_split::parse_state::expect::oper, false );
}

void math_exp::math_exp_impl::parse_number( std::string_view token )
{
    if( std::optional<double> val = ccb::internal::math_parser_split::get_number( token ); val ) {
        state.validate( ccb::internal::math_parser_split::parse_state::expect::operand );
        maybe_first_argument();
        output.emplace( *val );
        state.set( ccb::internal::math_parser_split::parse_state::expect::oper );
    } else {
        throw math::syntax_error( R"(Malformed number "%s")", token );
    }
}

void math_exp::math_exp_impl::parse_id( std::string_view token )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::operand );
    maybe_first_argument();

    if( std::optional<pmath_func> ftoken = ccb::internal::math_parser_split::get_function( token ); ftoken ) {
        ops.emplace( *ftoken, token );
        arity.emplace( ( *ftoken )->symbol, ( *ftoken )->num_params, arity_t::type_t::func );
        state.set( ccb::internal::math_parser_split::parse_state::expect::lparen );

    } else if( jmath_func_id jmfid( token ); jmfid.is_valid() ) {
        ops.emplace( jmfid, token );
        arity.emplace( token, jmfid->num_params, arity_t::type_t::func );
        state.set( ccb::internal::math_parser_split::parse_state::expect::lparen );

    } else if( std::optional<scoped_diag_proto> fproto = ccb::internal::math_parser_split::get_dialogue_func( token ); fproto ) {
        parse_diag_f( token, *fproto );

    } else {
        if( std::optional<double> val = ccb::internal::math_parser_split::get_constant( token ); val ) {
            output.emplace( *val );
        } else {
            new_var( token );
        }
        state.set( ccb::internal::math_parser_split::parse_state::expect::oper );
    }
}

void math_exp::math_exp_impl::parse_bin_op( pbin_op const &op, std::string_view pos )
{
    if( op->symbol == ":" && !arity.empty() && arity.top().type == arity_t::type_t::ternary ) {
        // insert a pair of parens to help resolve nested ternaries like 0?0?-1:-2:1
        parse_rparen( pos );
    }
    state.validate( ccb::internal::math_parser_split::parse_state::expect::oper );
    while( !ops.empty() && ops.top().op > *op ) {
        new_oper();
    }
    ops.emplace( op, pos );
    if( op->symbol == "." ) {
        state.set( ccb::internal::math_parser_split::parse_state::expect::identifier, false );
    } else {
        state.set( ccb::internal::math_parser_split::parse_state::expect::operand, true );
    }
    if( op->symbol == "?" ) {
        parse_lparen( pos, arity_t::type_t::ternary );
    }
}

void math_exp::math_exp_impl::parse_ass_op( pass_op const &op, std::string_view pos )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::oper );
    while( !ops.empty() && ops.top().op > assignment_op ) {
        new_oper();
    }
    ops.emplace( op, pos );
    if( op->unaryone ) {
        state.set( ccb::internal::math_parser_split::parse_state::expect::eof, true );
    } else {
        state.set( ccb::internal::math_parser_split::parse_state::expect::operand, true );
    }
}

void math_exp::math_exp_impl::parse_diag_f(
    std::string_view symbol, scoped_diag_proto const &token )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::operand );
    ops.emplace( token, symbol );
    arity.emplace( symbol, token.df->num_params, arity_t::type_t::func, true );
    state.set( ccb::internal::math_parser_split::parse_state::expect::lparen, false );
}

void math_exp::math_exp_impl::parse_comma()
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::oper );
    if( arity.empty() || !arity.top().allows_comma() ) {
        throw math::syntax_error( "Misplaced comma" );
    }
    while( ops.top().op > paren::left ) {
        new_oper();
    }
    arity.top().current++;
    state.set( ccb::internal::math_parser_split::parse_state::expect::operand, true );
}

void math_exp::math_exp_impl::parse_lparen( std::string_view pos, arity_t::type_t type )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::lparen );
    if( ops.empty() || !ccb::internal::math_parser_split::is_function( ops.top().op ) ) {
        arity.emplace( std::string_view{}, 0, type, !arity.empty() && arity.top().stringy );
    }
    ops.emplace( paren::left, pos );
    state.set( ccb::internal::math_parser_split::parse_state::expect::operand, true );
}

void math_exp::math_exp_impl::parse_rparen( std::string_view pos )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::rparen );
    while( !ops.empty() && ops.top().op > paren::left ) {
        new_oper();
    }
    if( ops.empty() || !std::holds_alternative<paren>( ops.top().op ) ||
        std::get<paren>( ops.top().op ) != paren::left ) {
        parse_position = pos;
        throw math::syntax_error( "Misplaced right parenthesis" );
    }
    ops.pop();
    new_func();
    arity.pop();
    maybe_first_argument();
    state.set( ccb::internal::math_parser_split::parse_state::expect::oper, false );
}

void math_exp::math_exp_impl::parse_lbracket( std::string_view pos )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::lbracket );
    if( arity.empty() || !arity.top().stringy ) {
        throw math::syntax_error( "Arrays can only be used as arguments for dialogue functions" );
    }
    arity.emplace( std::string_view{}, 0, arity_t::type_t::array,
                   !arity.empty() && arity.top().stringy );
    ops.emplace( paren::left_sq, pos );
    state.set( ccb::internal::math_parser_split::parse_state::expect::operand, true );
}

void math_exp::math_exp_impl::parse_rbracket( std::string_view pos )
{
    state.validate( ccb::internal::math_parser_split::parse_state::expect::rbracket );
    if( arity.empty() || arity.top().type != arity_t::type_t::array ) {
        parse_position = pos;
        throw math::syntax_error( "Misplaced right bracket" );
    }
    while( !ops.empty() && ops.top().op > paren::left_sq ) {
        new_oper();
    }
    ops.pop();
    new_array();
    arity.pop();
    maybe_first_argument();
    state.set( ccb::internal::math_parser_split::parse_state::expect::oper );
}

void math_exp::math_exp_impl::new_func()
{
    if( !ops.empty() && ccb::internal::math_parser_split::is_function( ops.top().op ) ) {
        std::vector<thingie>::size_type const nparams = arity.top().current;
        if( arity.top().expected >= 0 ) {
            if( arity.top().current < arity.top().expected ) {
                throw math::syntax_error( "Not enough arguments for function %s()", arity.top().sym );
            }
            if( arity.top().current > arity.top().expected ) {
                throw math::syntax_error( "Too many arguments for function %s()", arity.top().sym );
            }
        }

        std::vector<thingie> params( nparams );
        std::map<std::string, thingie> kwargs;
        for( std::vector<kwarg>::size_type i = 0; i < arity.top().nkwargs; i++ ) {
            if( !std::holds_alternative<kwarg>( output.top().data ) ) {
                throw math::syntax_error( "All positional arguments must precede keyword-value pairs" );
            }
            kwarg &kw = std::get<kwarg>( output.top().data );
            kwargs.emplace( kw.key, *kw.val );
            output.pop();
        }
        for( std::vector<thingie>::size_type i = 0; i < nparams; i++ ) {
            params[nparams - i - 1] = std::move( output.top() );
            output.pop();
        }
        std::visit( overloaded{
            [&params, &kwargs, this]( scoped_diag_proto const & v )
            {
                ccb::internal::math_parser_split::validate_unused_kwargs( v.df, kwargs );
                output.emplace( std::in_place_type_t<func_diag>(), v.df->fe, v.df->fa, v.scope,
                                params, kwargs );
            },
            [&params, this]( pmath_func v )
            {
                output.emplace( std::in_place_type_t<func>(), std::move( params ), v->f );
            },
            [&params, this]( jmath_func_id const & v )
            {
                output.emplace( std::in_place_type_t<func_jmath>(), std::move( params ), v );
            },
            // TODO: LAMBDA_NORETURN_CLANG21x1 can be replaced with [[noreturn]] once we switch to C++23 on all compilers
            []( auto /* v */ ) LAMBDA_NORETURN_CLANG21x1
            {
                throw math::internal_error( "Internal func error.  That's all we know." );
            },
        },
        ops.top().op );
        ops.pop();
    }
}

void math_exp::math_exp_impl::new_kwarg( thingie &lhs, thingie &rhs )
{
    if( arity.top().type != arity_t::type_t::func || !arity.top().stringy ) {
        throw math::syntax_error( "kwargs are not supported in this scope" );
    }
    if( !std::holds_alternative<std::string>( lhs.data ) ) {
        throw math::syntax_error( "kwarg key must be a string" );
    }
    output.emplace( std::in_place_type_t<kwarg>(), std::get<std::string>( lhs.data ), rhs );
    arity.top().current--;
    arity.top().nkwargs++;
}

void math_exp::math_exp_impl::new_ternary( thingie &lhs, thingie &rhs )
{
    ccb::internal::math_parser_split::validate_operand( lhs, "?:" );
    ccb::internal::math_parser_split::validate_operand( rhs, "?:" );
    ops.pop();
    thingie cond = std::move( output.top() );
    ccb::internal::math_parser_split::validate_operand( cond, "?:" );
    output.pop();
    output.emplace( std::in_place_type_t<ternary>(), cond, lhs, rhs );
}

void math_exp::math_exp_impl::new_array()
{
    std::vector<thingie>::size_type const nparams = arity.top().current;
    std::vector<thingie> params( nparams );
    for( std::vector<thingie>::size_type i = 0; i < nparams; i++ ) {
        params[nparams - i - 1] = std::move( output.top() );
        output.pop();
    }
    output.emplace( std::in_place_type_t<array>(), std::move( params ) );
}

void math_exp::math_exp_impl::new_oper()
{
    op_ctxt op( ops.top() );
    ops.pop();
    std::visit( overloaded{
        [this, &op]( pbin_op v )
        {
            cata_assert( output.size() >= 2 );
            thingie rhs = std::move( output.top() );
            output.pop();
            thingie lhs = std::move( output.top() );
            output.pop();
            parse_position = op.pos;
            if( v->symbol == "?" ) {
                throw math::syntax_error( "Unterminated ternary" );
            }
            if( v->symbol == ":" ) {
                std::string_view top_sym =
                    !ops.empty() && std::holds_alternative<pbin_op>( ops.top().op )
                    ? std::get<pbin_op>( ops.top().op )->symbol
                    : std::string_view{};

                if( !output.empty() && top_sym == "?" ) {
                    new_ternary( lhs, rhs );

                } else if( !arity.empty() && arity.top().current > 0 ) {
                    new_kwarg( lhs, rhs );

                } else {
                    throw math::syntax_error( "Misplaced colon" );
                }
            } else if( v->symbol == "." ) {
                if( !ccb::internal::math_parser_split::is_identifier( lhs ) ) {
                    throw math::syntax_error( "lhs of dot operator must be a variable" );
                }
                var_info const &l = std::get<var>( lhs.data ).varinfo;

                if( !ccb::internal::math_parser_split::is_identifier( rhs ) ) {
                    throw math::syntax_error( "rhs of dot operator must be an identifier" );
                }
                var_info const &v = std::get<var>( rhs.data ).varinfo;
                std::string_view n = v.name;

                output.emplace( std::in_place_type_t<dot_oper>(), l, n );

            } else {
                parse_position = op.pos;
                ccb::internal::math_parser_split::validate_operand( lhs, v->symbol );
                ccb::internal::math_parser_split::validate_operand( rhs, v->symbol );
                if( output.empty() && arity.empty() ) {
                    type = v->type;
                }
                output.emplace( std::in_place_type_t<oper>(), lhs, rhs, v->f );
            }
        },
        [this, &op]( punary_op v )
        {
            cata_assert( !output.empty() );
            thingie rhs = std::move( output.top() );
            output.pop();
            parse_position = op.pos;
            ccb::internal::math_parser_split::validate_operand( rhs, v->symbol );
            output.emplace( std::in_place_type_t<oper>(), thingie { 0.0 }, rhs, v->f );
        },
        [this, &op]( pass_op v )
        {
            thingie rhs{ 1.0 };
            if( !v->unaryone ) {
                cata_assert( output.size() >= 2 );
                rhs = std::move( output.top() );
                output.pop();
            }

            thingie temp = std::move( output.top() );
            output.pop();
            thingie lhs = temp;

            thingie mhs{ 0.0 };
            if( v->needs_mhs ) {
                mhs = std::move( temp );
            }

            parse_position = op.pos;
            if( !ccb::internal::math_parser_split::is_assign_target( lhs ) ) {
                throw math::syntax_error( "lhs of assignment operator must be an assign target" );
            }
            if( !output.empty() || !arity.empty() ) {
                throw math::syntax_error( "misplaced assignment operator" );
            }
            type = math_type_t::assign;
            output.emplace( std::in_place_type_t<ass_oper>(), lhs, mhs, rhs, v->f );
        },
        // TODO: LAMBDA_NORETURN_CLANG21x1 can be replaced with [[noreturn]] once we switch to C++23 on all compilers
        []( auto /* v */ ) LAMBDA_NORETURN_CLANG21x1
        {
            // we should never get here due to paren validation
            throw math::internal_error( "Internal oper error.  That's all we know." );
        }
    },
    op.op );
}

void math_exp::math_exp_impl::new_var( std::string_view str )
{
    std::string_view scoped = str;
    var_type type = var_type::global;
    if( str.size() > 2 && str[1] == '_' ) {
        scoped = scoped.substr( 2 );
        switch( str[0] ) {
            case 'u':
                type = var_type::u;
                break;
            case 'n':
                type = var_type::npc;
                break;
            case 'v':
                type = var_type::var;
                break;
            default:
                throw math::syntax_error( "Unknown scope %c in variable %s", str[0], str );
        }
    } else if( str.size() > 1 && str[0] == '_' ) {
        type = var_type::context;
        scoped = scoped.substr( 1 );
    }
    output.emplace( std::in_place_type_t<var>(), type, std::string{ scoped } );
}

std::string math_exp::math_exp_impl::error( std::string_view str, std::string_view what )
{
    std::ptrdiff_t offset =
        std::max<std::ptrdiff_t>( 0, parse_position.data() - str.data() );
    // center the problematic token on screen if the expression is too long
    if( offset > 80 ) {
        str.remove_prefix( offset - 40 );
        offset = 40;
    }
    // NOLINTNEXTLINE(cata-translate-string-literal): debug message
    std::string mess = string_format( "Expression parsing failed: %s", what );
    if( parse_position == "(" && state.expected == ccb::internal::math_parser_split::parse_state::expect::oper &&
        std::holds_alternative<var>( output.top().data ) ) {
        // NOLINTNEXTLINE(cata-translate-string-literal): debug message
        mess = string_format( "%s (or unknown function %s)", mess,
                              std::get<var>( output.top().data ).varinfo.name );
    }

    offset = std::max<std::ptrdiff_t>( 0, offset - 1 );
    // NOLINTNEXTLINE(cata-translate-string-literal): debug message
    return string_format( "\n%s\n\n%.80s\n%*s▲▲▲\n", mess, str, offset, " " );
}

math_exp::math_exp( math_exp_impl impl_ )
    : impl( std::make_unique<math_exp_impl>( std::move( impl_ ) ) )
{
}

bool math_exp::parse( std::string_view str, bool handle_errors )
{
    impl = std::make_unique<math_exp_impl>();
    return impl->parse( str, handle_errors );
}

math_exp::math_exp( math_exp const &other ) :
    impl( other.impl ? std::make_unique<math_exp_impl>( *other.impl ) :
          std::make_unique<math_exp_impl>() ) {}
math_exp &math_exp::operator=( math_exp const &other )
{
    if( this == &other ) {
        return *this;
    }
    impl = other.impl ? std::make_unique<math_exp_impl>( *other.impl ) :
           std::make_unique<math_exp_impl>();
    return *this;
}
math_exp::math_exp() = default;
math_exp::~math_exp() = default;
math_exp::math_exp( math_exp &&/* other */ ) noexcept = default;
math_exp &math_exp::operator=( math_exp &&/* other */ )  noexcept = default;

double math_exp::eval( const_dialogue const &d ) const
{
    return impl->eval( d );
}

double math_exp::eval( dialogue &d ) const
{
    return impl->eval( d );
}

math_type_t math_exp::get_type() const
{
    return impl->get_type();
}
