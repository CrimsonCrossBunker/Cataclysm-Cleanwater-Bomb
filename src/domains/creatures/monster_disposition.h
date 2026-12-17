#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MONSTER_DISPOSITION_H
#define CATA_SRC_DOMAINS_CREATURES_MONSTER_DISPOSITION_H

#include <cstdint>

#include "domains/systems/type_id.h"

// Main-thread writes invalidate per-world candidate membership, including spells,
// Lua, deserialization and whole-monster assignment. Workers only read snapshots.
class monster_friendliness
{
    public:
        monster_friendliness() = default;
        explicit monster_friendliness( std::uint64_t *revision_sink ) noexcept
            : revision_sink_( revision_sink ) {}
        monster_friendliness( const monster_friendliness &other ) noexcept
            : value_( other.value_ ) {}
        monster_friendliness( monster_friendliness &&other ) noexcept
            : value_( other.value_ ) {}
        // NOLINTNEXTLINE(google-explicit-constructor)
        operator int() const noexcept {
            return value_;
        }
        void bind_revision_sink( std::uint64_t *revision_sink ) noexcept {
            revision_sink_ = revision_sink;
        }
        monster_friendliness &operator=( int value ) noexcept {
            if( ( value_ == 0 ) != ( value == 0 ) && revision_sink_ != nullptr ) {
                ++( *revision_sink_ );
            }
            value_ = value;
            return *this;
        }
        monster_friendliness &operator=( const monster_friendliness &other ) noexcept {
            return *this = other.value_;
        }
        monster_friendliness &operator=( monster_friendliness &&other ) noexcept {
            return *this = other.value_;
        }
        monster_friendliness &operator+=( int value ) noexcept {
            return *this = value_ + value;
        }
        monster_friendliness &operator--() noexcept {
            return *this = value_ - 1;
        }
        int operator--( int ) noexcept {
            const int previous = value_;
            --*this;
            return previous;
        }
    private:
        int value_ = 0;
        std::uint64_t *revision_sink_ = nullptr; // NOLINT(cata-serialize)
};

class monster_faction : public mfaction_id
{
    public:
        monster_faction() = default;
        explicit monster_faction( std::uint64_t *revision_sink ) noexcept
            : revision_sink_( revision_sink ) {}
        monster_faction( const monster_faction &other ) noexcept
            : mfaction_id( static_cast<const mfaction_id &>( other ) ) {}
        monster_faction( monster_faction &&other ) noexcept
            : mfaction_id( static_cast<const mfaction_id &>( other ) ) {}
        void bind_revision_sink( std::uint64_t *revision_sink ) noexcept {
            revision_sink_ = revision_sink;
        }
        monster_faction &operator=( const mfaction_id &value ) noexcept {
            if( static_cast<const mfaction_id &>( *this ) != value && revision_sink_ != nullptr ) {
                ++( *revision_sink_ );
            }
            mfaction_id::operator=( value );
            return *this;
        }
        monster_faction &operator=( const monster_faction &other ) noexcept {
            return *this = static_cast<const mfaction_id &>( other );
        }
        monster_faction &operator=( monster_faction &&other ) noexcept {
            return *this = static_cast<const mfaction_id &>( other );
        }
    private:
        std::uint64_t *revision_sink_ = nullptr; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_DOMAINS_CREATURES_MONSTER_DISPOSITION_H
