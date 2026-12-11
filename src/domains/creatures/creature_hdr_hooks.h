#pragma once
#ifndef CATA_SRC_CREATURE_HDR_HOOKS_H
#define CATA_SRC_CREATURE_HDR_HOOKS_H

#include "domains/creatures/creature_hdr_types.h" // IWYU pragma: export

/**
 * Default no-op virtual hooks implemented selectively by Creature subclasses.
 * Separated into a thin base to keep creature.h concise while preserving all
 * virtual overrides and viewer inheritance.
 */
class creature_hooks : public viewer
{
    public:
        ~creature_hooks() override = default;

        virtual void on_attacked( const Creature &, bool = true ) {}
        virtual void make_angry() {}
        virtual void on_missed_invisible_target( const Creature & ) {}
        virtual void bind_monster_as_ally( monster & ) const {}
        virtual void make_friendly_to_player( int = -1 ) {}
        virtual void hurt_all_parts( int, Creature * ) {}
        virtual void claim_vehicle_ownership( vehicle & ) const {}
        virtual void process_in_field( map & ) {}
        virtual void emit_ranged_attack_event( const Character &, const itype_id &, const itype_id &,
                                               bool ) const {}
        virtual void populate_render_view( creature_render_view &, FacingDirection ) const {}
        virtual void mark_ranged_hit_by_player() {}
        virtual void report_multi_projectile_hit( int, const std::string &, const std::string & ) const {}
        virtual void on_triggered_trap( const trap &, const tripoint_bub_ms & ) {}
        virtual void on_gate_hit_message( const std::string & ) const {}
        virtual void mark_hit_by_player_if_not_hostile() {}
        virtual void suppress_corpse_and_death_message() {}
        virtual void notify_spotted_trap( const tripoint_bub_ms &, const trap & ) {}
        virtual void apply_weather_turn( map &, const weather_type_id & ) {}
        virtual void emit_spell_cast_event( const spell & ) const {}

        // Polymorphic domain hooks (combat, effects, traps)
        virtual void on_knockdown_dismount() {}
        virtual void on_effect_added_events( const efftype_id &, const bodypart_id &, int, bool ) const {}
        virtual void on_effect_removed_events( const efftype_id &, const bodypart_id &,
                                               const effect_type & ) const {}
        virtual void dispatch_effect_removed_lua_hook( const efftype_id &, const std::string & ) const {}
        virtual void send_effect_death_event( event_type ) const {}
        virtual void on_melee_hit_balance_check( int ) {}
        virtual void on_tangle_projectile_hit( Creature *, const item & ) {}
        virtual void on_missed_technique_attack( Character & ) {}
        virtual void on_after_character_melee( map &, Character & ) {}
        virtual void practice_hit_proficiencies( const weakpoint_families & ) {}
        virtual void play_hurt_sfx( bool ) {}
        virtual void on_grab_throw_pocket_spill( const monster & ) {}
        virtual void on_thin_ice_collapse( const ter_t & ) {}
        virtual void try_apply_tetanus_cut( int, int, int ) {}

    protected:
        virtual void on_stat_change( const std::string &, int ) {}
        virtual void on_damage_of_type( const effect_source &, int, const damage_type_id &,
                                        const bodypart_id & ) {}
};

#endif // CATA_SRC_CREATURE_HDR_HOOKS_H
