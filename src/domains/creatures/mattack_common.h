#pragma once
#ifndef CATA_SRC_MATTACK_COMMON_H
#define CATA_SRC_MATTACK_COMMON_H

#include <functional>
#include <memory>
#include <optional>
#include <string> // IWYU pragma: keep
#include <utility>

#include "domains/systems/clone_ptr.h"
#include "domains/map/coords_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/type_id.h"

class JsonObject;
class monster;
struct const_dialogue;
struct mtype_special_attack;

using mattack_id = std::string;
using mon_action_attack = bool ( * )( monster * );

class mattack_actor
{
    protected:
        mattack_actor() = default;
    public:
        explicit mattack_actor( const mattack_id &new_id ) : id( new_id ) { }

        mattack_id id;
        bool was_loaded = false;

        dbl_or_var cooldown;

        // Dialogue conditions of the attack
        std::function<bool( const_dialogue const & )> condition;
        bool has_condition = false;

        void load( const JsonObject &jo, const std::string &src );

        virtual ~mattack_actor() = default;
        virtual bool call( monster & ) const = 0;
        virtual std::unique_ptr<mattack_actor> clone() const = 0;
        virtual void load_internal( const JsonObject &jo, const std::string &src ) = 0;
        virtual bool is_valid_attack() const {
            return true;
        }
        virtual bool is_melee_attack() const {
            return false;
        }
        virtual void validate_damage_types( const mtype_id &/*mon_id*/ ) const {}
        virtual std::optional<itype_id> dropped_gun_type() const {
            return std::nullopt;
        }
        virtual bool try_return_fire( monster &/*z*/, const tripoint_bub_ms &/*fire_point*/,
                                      int /*distance_to_source*/, int /*dispersion*/ ) const {
            return false;
        }
        virtual bool resolve_deferred_attack(
            const std::function<const mtype_special_attack *( const mattack_id & )> &/*find_prototype*/,
            const std::function<mtype_special_attack( const JsonObject &, const std::string & )> &/*create_fn*/,
            mtype_special_attack &/*out*/ ) const {
            return false;
        }
};

struct mtype_special_attack {
    protected:
        // TODO: Remove friend
        friend struct special_attacks_reader;
        cata::clone_ptr<mattack_actor> actor;

    public:
        mtype_special_attack( const mattack_id &id, mon_action_attack f );
        explicit mtype_special_attack( std::unique_ptr<mattack_actor> f ) : actor( std::move( f ) ) { }

        const mattack_actor &operator*() const {
            return *actor;
        }

        const mattack_actor *operator->() const {
            return actor.get();
        }

        const mattack_actor *get() const {
            return actor.get();
        }
};

#endif // CATA_SRC_MATTACK_COMMON_H
