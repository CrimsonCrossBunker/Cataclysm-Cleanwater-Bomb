#pragma once
#ifndef CATA_SRC_BEHAVIOR_ORACLE_H
#define CATA_SRC_BEHAVIOR_ORACLE_H

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

class Creature;

namespace behavior
{
class character_oracle_t;
class monster_oracle_t;
enum class status_t : char;

/**
 * An oracle is a class in charge of introspecting into a game entity in a particular way.
 * The base class has trivial functionality, but provides a mechanism for aggregating oracle
 * instances regardless of type.
 * Specialized oracles, such as a character_oracle_t, provide some number of predicates to retrieve
 * information about the referenced entity.
 */
class oracle_t
{
    public:
        virtual ~oracle_t() = default;
        virtual const Creature *get_subject() const = 0;
        virtual status_t apply_character_predicate(
            const std::function<status_t( const character_oracle_t &, std::string_view )> &,
            std::string_view ) const;
        virtual status_t apply_monster_predicate(
            const std::function<status_t( const monster_oracle_t &, std::string_view )> &,
            std::string_view ) const;
        virtual float apply_character_score(
            const std::function<float( const character_oracle_t &, std::string_view )> &,
            std::string_view ) const;
};

status_t return_running( const oracle_t *, std::string_view );

extern std::unordered_map<std::string, std::function<status_t( const oracle_t *, std::string_view )>>
        predicate_map;

extern std::unordered_map<std::string, std::function<float( const oracle_t *, std::string_view )>>
        score_predicate_map;

} // namespace behavior
#endif // CATA_SRC_BEHAVIOR_ORACLE_H
