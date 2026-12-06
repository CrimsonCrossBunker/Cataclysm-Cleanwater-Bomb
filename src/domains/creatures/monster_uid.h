#pragma once
#ifndef CATA_SRC_MONSTER_UID_H
#define CATA_SRC_MONSTER_UID_H

#include <cstdint>
#include <iosfwd>

class JsonOut;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

// Generate a fresh UID from the given world runtime counter.
// Returns 0 if world is null or the UID space is exhausted.
int64_t generate_next_monster_uid( const ccb::sim::WorldRuntime *world );

class monster_uid
{
    public:
        monster_uid() : value( 0 ) {}

        explicit monster_uid( int64_t i ) : value( i ) {}

        // Copy: leave 0; enclosing monster assigns a fresh UID when bound.
        monster_uid( const monster_uid & ) : value( 0 ) {}

        // Move: transfer value, zero source
        monster_uid( monster_uid &&other ) noexcept : value( other.value ) {
            other.value = 0;
        }

        // Copy assignment: leave 0; enclosing monster assigns a fresh UID when bound.
        monster_uid &operator=( const monster_uid & ) {
            value = 0;
            return *this;
        }

        // Move assignment: transfer value, zero source
        monster_uid &operator=( monster_uid &&other ) noexcept {
            value = other.value;
            other.value = 0;
            return *this;
        }

        bool is_valid() const {
            return value > 0;
        }

        int64_t get_value() const {
            return value;
        }

        void serialize( JsonOut & ) const;
        void deserialize( int64_t );

    private:
        int64_t value;
};

inline bool operator==( const monster_uid &l, const monster_uid &r )
{
    return l.get_value() == r.get_value();
}

inline bool operator!=( const monster_uid &l, const monster_uid &r )
{
    return l.get_value() != r.get_value();
}

std::ostream &operator<<( std::ostream &o, const monster_uid &id );

#endif // CATA_SRC_MONSTER_UID_H
