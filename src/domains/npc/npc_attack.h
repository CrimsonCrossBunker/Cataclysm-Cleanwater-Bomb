#pragma once
#ifndef CATA_SRC_NPC_ATTACK_H
#define CATA_SRC_NPC_ATTACK_H

#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/items/gun_mode.h"
#include "domains/map/map_iterator.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class Creature;
class item;
class npc;

class npc_attack_rating
{
        // the total calculated effectiveness of this attack. no value means this attack is not possible.
        std::optional<int> _value = std::nullopt;
        // the target tile of the attack
        tripoint_bub_ms _target;
        int _expected_damage = 0;
    public:
        npc_attack_rating() = default;
        npc_attack_rating( const std::optional<int> &_value,
                           const tripoint_bub_ms &_target, int expected_damage = 0 ) :
            _value( _value ), _target( _target ), _expected_damage( expected_damage ) {}
        int expected_damage() const {
            return _expected_damage;
        }
        std::optional<int> value() const {
            return _value;
        }
        tripoint_bub_ms target() const {
            return _target;
        }
        bool operator>( const npc_attack_rating &rhs ) const;
        bool operator>( int rhs ) const;
        bool operator<( int rhs ) const;
        npc_attack_rating operator-=( int rhs );
};

class npc_attack
{
    public:
        /**
         *  Parameters:
         *  source - the npc making the attack
         *  target - the desired target of the npc. valued at 100%
         */
        virtual npc_attack_rating evaluate( const npc &source, const Creature *target ) const = 0;
        virtual void use( npc &source, const tripoint_bub_ms &location ) const = 0;
        /**
         *  For debug information. returns all evaluated effectivenesses.
         *  This is abstracted out in evaluate() as it's faster to not use a container
         */
        virtual std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const = 0;
        virtual bool is_spell_attack() const {
            return false;
        }
        virtual bool is_firearm_attack() const {
            return false;
        }

        virtual ~npc_attack() = default;
};

/**
 *  The type of npc_attack that is a spell.
 *  Assumption: if we made it this far, the npc is able to cast the spell.
 */
class npc_attack_spell : public npc_attack
{
        const spell_id attack_spell_id;
    public:
        explicit npc_attack_spell( const spell_id &attack_spell_id ) : attack_spell_id( attack_spell_id ) {}
        npc_attack_rating evaluate( const npc &source, const Creature *target ) const override;
        std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const override;
        bool is_spell_attack() const override {
            return true;
        }
        void use( npc &source, const tripoint_bub_ms &location ) const override;
    private:
        bool can_use( const npc &source ) const;
        int base_time_penalty( const npc &source ) const;
        npc_attack_rating evaluate_tripoint(
            const npc &source, const Creature *target, const tripoint_bub_ms &location ) const;
};

class npc_attack_melee : public npc_attack
{
        item &weapon;
    public:
        explicit npc_attack_melee( item &weapon ) : weapon( weapon ) {}
        npc_attack_rating evaluate( const npc &source, const Creature *target ) const override;
        std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const override;
        bool is_firearm_attack() const override {
            return true;
        }
        void use( npc &source, const tripoint_bub_ms &location ) const override;
    private:
        tripoint_range<tripoint_bub_ms> targetable_points( const npc &source ) const;
        bool can_use( const npc &source ) const;
        int base_time_penalty( const npc &source ) const;
        npc_attack_rating evaluate_critter( const npc &source, const Creature *target,
                                            Creature *critter ) const;
};

class npc_attack_gun : public npc_attack
{
        const gun_mode gunmode;
        const gun_mode_id mode_id;
        item &gun;
    public:
        npc_attack_gun( item &gun, const gun_mode_id &mode_id, const gun_mode &gunmode ) :
            gunmode( gunmode ), mode_id( mode_id ), gun( gun ) {}
        npc_attack_rating evaluate( const npc &source, const Creature *target ) const override;
        std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const override;
        bool is_firearm_attack() const override {
            return true;
        }
        void use( npc &source, const tripoint_bub_ms &location ) const override;
    private:
        std::vector<tripoint_bub_ms> targetable_creatures( const npc &source ) const;
        tripoint_range<tripoint_bub_ms> targetable_points( const npc &source ) const;
        bool can_use( const npc &source ) const;
        int base_time_penalty( const npc &source ) const;
        npc_attack_rating evaluate_tripoint(
            const npc &source, const Creature *target, const tripoint_bub_ms &location ) const;
};

class npc_attack_throw : public npc_attack
{
        item &thrown_item;
        // source npc's evaluate_best_weapon() and speed_rating() results
        const item *best_weapon;
        float source_speed_rating;
    public:
        npc_attack_throw( item &thrown_item, const item *best_weapon, float source_speed_rating ) :
            thrown_item( thrown_item ), best_weapon( best_weapon ),
            source_speed_rating( source_speed_rating ) {}
        npc_attack_rating evaluate( const npc &source, const Creature *target ) const override;
        std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const override;
        bool is_firearm_attack() const override {
            return true;
        }
        void use( npc &source, const tripoint_bub_ms &location ) const override;
    private:
        tripoint_range<tripoint_bub_ms> targetable_points( const npc &source ) const;
        bool can_use( const npc &source ) const;
        int base_penalty( const npc &source ) const;
        npc_attack_rating evaluate_tripoint(
            const npc &source, const Creature *target, const tripoint_bub_ms &location ) const;
};

class npc_attack_activate_item : public npc_attack
{
        item &activatable_item;
    public:
        explicit npc_attack_activate_item( item &activatable_item ) :
            activatable_item( activatable_item ) {}
        npc_attack_rating evaluate( const npc &source, const Creature *target ) const override;
        std::vector<npc_attack_rating> all_evaluations( const npc &source,
                const Creature *target ) const override;
        bool is_firearm_attack() const override {
            return true;
        }
        void use( npc &source, const tripoint_bub_ms &location ) const override;
    private:
        bool can_use( const npc &source ) const;
};

#endif // CATA_SRC_NPC_ATTACK_H
