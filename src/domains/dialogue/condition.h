#pragma once
#ifndef CATA_SRC_CONDITION_H
#define CATA_SRC_CONDITION_H

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/map/coords_fwd.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/translation.h"

class JsonObject;
class JsonValue;
template <typename T> struct enum_traits;
struct diag_value;

namespace dialogue_data
{
const std::unordered_set<std::string> &simple_string_conds();
const std::unordered_set<std::string> &complex_conds();

talk_predicate has_any_trait( std::vector<str_or_var> traits_to_check, bool is_npc );
talk_predicate has_trait( str_or_var trait_to_check, bool is_npc );
talk_predicate has_flag( str_or_var trait_flag_to_check, bool is_npc );
talk_predicate has_mission( str_or_var u_mission );
talk_predicate wears( str_or_var item_id, bool is_npc );
talk_predicate has_item( str_or_var item_id, bool is_npc );
talk_predicate has_effect( str_or_var effect_id, dbl_or_var intensity, str_or_var bp, bool is_npc );
talk_predicate any_equal( std::vector<str_or_var> values );
talk_predicate has_items( str_or_var item_id, dbl_or_var count, dbl_or_var charges, bool is_npc );
talk_predicate actor_state( std::string_view state, bool is_npc );
talk_predicate conversation_state( std::string_view state );
talk_predicate minimum_attribute( std::string_view attribute, double minimum, bool is_npc );
talk_predicate assigned_missions( std::size_t minimum, std::optional<std::size_t> maximum );
talk_predicate available_missions( bool is_npc, std::size_t minimum,
                                   std::optional<std::size_t> maximum );
} // namespace dialogue_data

enum class jarg {
    member = 1,
    object = 1 << 1,
    string = 1 << 2,
    array = 1 << 3
};

template<>
struct enum_traits<jarg> {
    static constexpr bool is_flag_enum = true;
};

// DEPRECATED. use mandatory/optional, deserialize, or JsonValue::read
str_or_var get_str_or_var( const JsonValue &jv, std::string_view member, bool required = true,
                           std::string_view default_val = "" );
// DEPRECATED. use mandatory/optional, deserialize, or JsonValue::read
translation_or_var get_translation_or_var( const JsonValue &jv, std::string_view member,
        bool required = true, const translation &default_val = {} );
// DEPRECATED. use mandatory/optional, deserialize, or JsonValue::read
dbl_or_var get_dbl_or_var( const JsonObject &jo, std::string_view member, bool required = true,
                           double default_val = 0.0 );
// DEPRECATED. use mandatory/optional, deserialize, or JsonValue::read
duration_or_var get_duration_or_var( const JsonObject &jo, std::string_view member,
                                     bool required = true,
                                     time_duration default_val = 0_seconds );
// DEPRECATED. use mandatory/optional, deserialize, or JsonValue::read
var_info read_var_info( const JsonObject &jo );
void write_var_value( var_type type, const std::string &name, dialogue *d,
                      const std::string &value );
void write_var_value( var_type type, const std::string &name, dialogue *d,
                      double value );
void write_var_value( var_type type, const std::string &name, dialogue *d,
                      const tripoint_abs_ms &value );
void write_var_value( var_type type, const std::string &name, dialogue *d,
                      const diag_value &value );
std::string get_talk_varname( const JsonObject &jo, std::string_view member );
std::string get_talk_var_basename( const JsonObject &jo, std::string_view member,
                                   bool check_value );
// the truly awful declaration for the conditional_t loading helper_function
void read_condition( const JsonObject &jo, const std::string &member_name,
                     std::function<bool( const_dialogue const & )> &condition, bool default_val );

void finalize_conditions();

/**
 * A condition for a response spoken by the player.
 * This struct only adds the constructors which will load the data from json
 * into a lambda, stored in the std::function object.
 * Invoking the function operator with a dialog reference (so the function can access the NPC)
 * returns whether the response is allowed.
 */
struct conditional_t {
    public:
        using func = std::function<bool( const_dialogue const & )>;

        conditional_t() = default;
        explicit conditional_t( std::string_view type );
        explicit conditional_t( const JsonObject &jo );

        static double get_legacy_dbl( const_dialogue const &d, std::string_view checked_value, char scope );
        static void set_legacy_dbl( dialogue &d, double input, std::string_view checked_value, char scope );
        bool operator()( const_dialogue const &d ) const {
            if( !condition ) {
                return false;
            }
            return condition( d );
        }

    private:
        func condition;
};

#endif // CATA_SRC_CONDITION_H
