#pragma once
#ifndef CATA_SRC_MAGIC_TYPE_H
#define CATA_SRC_MAGIC_TYPE_H\


#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;
template <typename T> struct enum_traits;

enum class magic_energy_type : int {
    hp,
    mana,
    stamina,
    bionic,
    vitamin,
    none,
    last
};

template<>
struct enum_traits<magic_energy_type> {
    static constexpr magic_energy_type last = magic_energy_type::last;
};

class magic_type
{
    public:

        magic_type() = default;

        bool was_loaded = false;

        magic_type_id id;

        mod_id src_mod;

        static void load_magic_type( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        void load( const JsonObject &jo, std::string_view src );
        void serialize( JsonOut &json ) const;

        std::optional<magic_energy_type> energy_source;
        std::optional<vitamin_id> vitamin_energy_source_; // NOLINT(cata-serialize)
        std::optional<nc_color> energy_color_; // NOLINT(cata-serialize)
        std::set<std::string> cannot_cast_flags; // string flags
        std::optional<std::string> cannot_cast_message;
        std::optional<int> max_book_level;
        double failure_cost_percent = 0.0;
        double failure_exp_percent = 0.2;
        std::string lua_formula_mod; // NOLINT(cata-serialize)
        std::string lua_level_for_experience_handler; // NOLINT(cata-serialize)
        std::string lua_experience_for_level_handler; // NOLINT(cata-serialize)
        std::string lua_casting_experience_handler; // NOLINT(cata-serialize)
        std::string lua_failure_chance_handler; // NOLINT(cata-serialize)
        std::string lua_failure_cost_handler; // NOLINT(cata-serialize)
        std::string lua_failure_experience_handler; // NOLINT(cata-serialize)
        std::string lua_failure_mod; // NOLINT(cata-serialize)
        std::string lua_failure_handler; // NOLINT(cata-serialize)

        static const std::vector<magic_type> &get_all();
        static void check_consistency();
        static void reset_all();
    private:

};

#endif // CATA_SRC_MAGIC_TYPE_H
