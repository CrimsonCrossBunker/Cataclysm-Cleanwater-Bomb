#pragma once
#ifndef CATA_SRC_VITAMIN_H
#define CATA_SRC_VITAMIN_H

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class JsonObject;
template <typename T> struct enum_traits;
template <typename T> class generic_factory;

namespace cata::lua_platform
{
class content_transaction;
class items_content_transaction;
} // namespace cata::lua_platform

enum class vitamin_type : int {
    VITAMIN,
    TOXIN,
    DRUG,
    COUNTER,
    num_vitamin_types
};

template<>
struct enum_traits<vitamin_type> {
    static constexpr vitamin_type last = vitamin_type::num_vitamin_types;
};

class vitamin
{
        friend class generic_factory<vitamin>;
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::items_content_transaction;

    public:
        vitamin_id id;
        bool was_loaded = false;

        vitamin() : id( vitamin_id( "null" ) ), rate_( 1_hours ) {}

        const vitamin_id &get_id() const {
            return id;
        }

        const vitamin_type &type() const {
            return type_;
        }

        bool is_null() const {
            return id == vitamin_id( "null" );
        }

        std::string name() const {
            return name_.translated();
        }

        bool has_flag( const std::string &flag ) const {
            return flags_.count( flag ) > 0;
        }

        /** Disease effect with increasing intensity proportional to vitamin deficiency */
        const efftype_id &deficiency() const {
            return deficiency_;
        }

        /** Disease effect with increasing intensity proportional to vitamin excess */
        const efftype_id &excess() const {
            return excess_;
        }

        /** Lower bound for deficiency of this vitamin */
        int min() const {
            return min_;
        }

        /** Upper bound for any accumulation of this vitamin */
        int max() const {
            return max_;
        }

        /**
         * Usage rate of vitamin (time to consume unit)
         * Lower bound is zero whereby vitamin is not required (but may still accumulate)
         */
        time_duration rate() const {
            return rate_;
        }

        /** An array of the other vitamins that this vitamin decays into, and their proportions */
        std::vector<std::pair<vitamin_id, int>> decays_into() const {
            return decays_into_;
        }

        /** Get intensity of deficiency or zero if not deficient for specified qty */
        int severity( int qty ) const;

        /** Load vitamin from JSON definition */
        void load( const JsonObject &jo, std::string_view src );

        /** Get all currently loaded vitamins */
        static const std::vector<vitamin> &all();

        /** Check consistency of all loaded vitamins */
        static void check_consistency();

        /** Clear all loaded vitamins (invalidating any pointers) */
        static void reset();

        /**
         * Convert standard RDA to units a character can ingest
         * This is the default RDA for an average human, before any modifiers
         */
        float RDA_to_default( int percent ) const;

        /** Returns how many of this vitamin (in units) can be absorbed in one day */
        int units_absorption_per_day() const;

        int units_from_mass( vitamin_units::mass val ) const;
        // First is value, second is units (g, mg, etc)
        std::pair<std::string, std::string> mass_str_from_units( int units ) const;

    private:
        vitamin_type type_ = vitamin_type::num_vitamin_types;
        translation name_;
        std::optional<vitamin_units::mass> weight_per_unit;
        efftype_id deficiency_;
        efftype_id excess_;
        int min_ = 0;
        int max_ = 0;
        time_duration rate_ = 0_turns;
        std::vector<std::pair<int, int>> disease_;
        std::vector<std::pair<int, int>> disease_excess_;
        std::vector<std::pair<vitamin_id, int>> decays_into_;
        std::set<std::string> flags_;
};

namespace vitamins
{
void load( const JsonObject &jo, const std::string &src );
void check();
void reset();
} // namespace vitamins

#endif // CATA_SRC_VITAMIN_H
