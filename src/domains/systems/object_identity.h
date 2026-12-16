#pragma once
#ifndef CATA_SRC_DOMAINS_SYSTEMS_OBJECT_IDENTITY_H
#define CATA_SRC_DOMAINS_SYSTEMS_OBJECT_IDENTITY_H

#include <cstdint>

namespace ccb::domains::systems
{

std::uint64_t next_object_identity_generation() noexcept;

// Process-local monotonic identity that cannot be reused after address reuse.
// Copying creates a distinct logical object; moving preserves identity.
class object_identity
{
    public:
        object_identity() noexcept
            : value_( next_object_identity_generation() ) {}

        object_identity( const object_identity & ) noexcept
            : object_identity() {}

        object_identity &operator=( const object_identity &other ) noexcept {
            if( this != &other ) {
                value_ = next_object_identity_generation();
            }
            return *this;
        }

        object_identity( object_identity &&other ) noexcept
            : value_( other.value_ ) {
            other.value_ = next_object_identity_generation();
        }

        object_identity &operator=( object_identity &&other ) noexcept {
            if( this != &other ) {
                value_ = other.value_;
                other.value_ = next_object_identity_generation();
            }
            return *this;
        }

        std::uint64_t value() const noexcept {
            return value_;
        }

    private:
        std::uint64_t value_;
};

} // namespace ccb::domains::systems

#endif // CATA_SRC_DOMAINS_SYSTEMS_OBJECT_IDENTITY_H
