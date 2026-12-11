#pragma once
#ifndef CATA_SRC_MONSTER_ORACLE_H
#define CATA_SRC_MONSTER_ORACLE_H

#include <string_view>

#include "domains/creatures/behavior_oracle.h"

class monster;

namespace behavior
{
enum class status_t : char;

class monster_oracle_t : public oracle_t
{
    public:
        explicit monster_oracle_t( const monster *subject ) {
            this->subject = subject;
        }
        const Creature *get_subject() const override;
        status_t apply_monster_predicate(
            const std::function<status_t( const monster_oracle_t &, std::string_view )> &fn,
            std::string_view argument ) const override;
        /**
         * Predicates used by AI to determine goals.
         */
        status_t not_hallucination( std::string_view ) const;
        status_t items_available( std::string_view ) const;
        status_t adjacent_plants( std::string_view ) const;
        status_t special_available( std::string_view special_name ) const;
        status_t split_possible( std::string_view ) const;
    private:
        const monster *subject;
};

} // namespace behavior
#endif // CATA_SRC_MONSTER_ORACLE_H
