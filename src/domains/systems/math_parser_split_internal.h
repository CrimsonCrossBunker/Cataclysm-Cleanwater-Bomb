#pragma once

#include <map> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export

#include "domains/systems/math_parser_diag.h" // IWYU pragma: export
#include "domains/systems/math_parser_func.h" // IWYU pragma: export
#include "domains/systems/math_parser_impl.h" // IWYU pragma: export
#include "domains/systems/math_parser_lex.h" // IWYU pragma: export

namespace ccb::internal::math_parser_split
{
struct parse_state {
    enum class expect : int {
        oper = 0,
        operand,
        identifier,
        lparen,
        rparen,
        lbracket,
        rbracket,
        string,
        eof,
    };
    static std::string_view expect_to_string( expect e );
    void validate( expect next ) const;
    void set( expect current, bool unary_ok = false ) {
        previous = expected;
        expected = current;
        allows_prefix_unary = unary_ok;
    }

    expect expected = expect::operand;
    expect previous = expect::eof;
    bool allows_prefix_unary = true;
};

std::optional<double> get_constant( std::string_view token );
std::optional<double> get_number( std::string_view token );
std::optional<pmath_func> get_function( std::string_view token );
std::optional<scoped_diag_proto> get_dialogue_func( std::string_view token );
std::optional<pbin_op> get_binary_op( std::string_view token );
std::optional<punary_op> get_unary_op( std::string_view token );
std::optional<pass_op> get_ass_op( std::string_view token );
bool is_function( op_t const &op );
bool is_identifier( thingie const &thing );
bool is_assign_target( thingie const &thing );
void validate_operand( thingie const &thing, std::string_view symbol );
void validate_unused_kwargs( pdiag_func df, std::map<std::string, thingie> const &kwargs );
} // namespace ccb::internal::math_parser_split
