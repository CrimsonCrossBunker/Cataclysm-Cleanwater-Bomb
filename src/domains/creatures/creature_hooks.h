#pragma once
#ifndef CATA_SRC_CREATURE_HOOKS_H
#define CATA_SRC_CREATURE_HOOKS_H

#include "domains/creatures/creature_types.h" // IWYU pragma: export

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

        // Polymorphic actor dispatch defaults
        virtual bool is_controlled_in( const player_control_registry & ) const { return false; }
        virtual std::string_view script_actor_kind() const { return "creature"; }
        virtual std::optional<int> character_stable_id() const { return std::nullopt; }
        virtual std::optional<mtype_id> monster_type_id() const { return std::nullopt; }
        virtual std::optional<uint64_t> ensure_monster_uid() { return std::nullopt; }
        virtual std::string_view creature_bodytype() const { return "human"; }
        virtual bool has_multi_part_anatomy() const { return false; }
        virtual bool is_limb_broken( const bodypart_id & ) const { return false; }
        virtual bool is_grabbing( bodypart_str_id ) { return false; }
        virtual bool can_converse_with_player() const { return false; }
        virtual bool is_friendly_monster() const { return false; }
        virtual bool is_hostile_monster_to( const Character & ) const { return false; }
        virtual bool yields_stairs_passage() const { return false; }
        virtual bool matches_gun_targeting_mask( bool, bool, bool ) const { return false; }
        virtual bool counts_for_kill_morale() const { return false; }
        virtual bool was_hit_by_player() const { return false; }
        virtual bool is_monster_of_species( const species_id & ) const { return false; }
        virtual bool can_be_recursively_pushed() const { return false; }
        virtual bool uses_hostile_monster_target_power_bonus() const { return false; }
        virtual bool can_embed_projectile() const { return false; }
        virtual bool wields_gun_item() const { return false; }
        virtual float limb_block_score( const bodypart_id & ) const { return 0.0f; }
        virtual std::optional<bool> monster_ignores_this_attacker( const monster & ) const { return std::nullopt; }
        virtual double ranged_stance_factor() const { return 1.0; }
        virtual float threat_difficulty_rating() const { return 0.0f; }
        virtual int sum_character_part_hp() const { return 0; }
        virtual bool is_hard_to_hit_character() const { return false; }
        virtual double modify_weakpoint_coverage( double base ) const { return base; }
        virtual float weakpoint_attack_skill( const weakpoint_attack & ) const { return 0.0f; }
        virtual float weakpoint_family_proficiency( const Creature & ) const { return 0.0f; }
        virtual float character_family_modifier( const weakpoint_families & ) const { return 0.0f; }
        virtual bool blocks_player_automove_npc() const { return false; }
        virtual bool is_swap_character_priority() const { return false; }
        virtual bool is_guaranteed_hostile_npc() const { return false; }
        virtual double eye_level_stance_multiplier( const map & ) const { return 1.0; }
        virtual bool bypasses_ground_traps() const { return false; }
        virtual bool is_controlling_vehicle( const map &, const vehicle & ) const { return false; }
        virtual bool is_boarded_in_vehicle() const { return false; }
        virtual bool has_dimensional_anchor() const { return false; }
        virtual bool avoids_electric_melee_shock() const { return false; }
        virtual bool apply_blast_character_if_applicable( Creature *, const tripoint_abs_ms &, float ) { return false; }
        virtual bool check_open_door_schizo_hallucination() const { return false; }
        virtual bool allow_vehicle_door_open_theft( vehicle & ) const { return true; }
        virtual bool is_blocking_other_player_stairs( const Character & ) const { return false; }

        virtual bool is_npc() const { return false; }
        virtual bool is_monster() const { return false; }
        virtual Character *as_character() { return nullptr; }
        virtual const Character *as_character() const { return nullptr; }
        virtual npc *as_npc() { return nullptr; }
        virtual const npc *as_npc() const { return nullptr; }
        virtual monster *as_monster() { return nullptr; }
        virtual const monster *as_monster() const { return nullptr; }

        virtual bool is_immune_field( const field_type_id & ) const { return false; }
        virtual bool check_immunity_data( const field_immunity_data & ) const { return false; }
        virtual bool has_flag( const mon_flag_id & ) const { return false; }
        virtual bool has_flag( const flag_id & ) const { return false; }
        virtual bool uncanny_dodge() { return false; }
        virtual bool check_avoid_friendly_fire() const { return false; }

        // Polymorphic domain and trap default hooks
        virtual bool has_effect_removed_lua_hook() const { return false; }
        virtual double electric_status_chance_multiplier() const { return 1.0; }
        virtual double apply_electric_pain_multiplier() { return 1.0; }
        virtual int get_longpull_strength() const { return 10; }
        virtual int attack_air_move_cost() { return 100; }
        virtual bool can_dodge_slow_projectile() const { return true; }
        virtual int all_seeing_vision_range() const { return -1; }
        virtual bool is_turret_hostile_target( const Character & ) const { return false; }
        virtual std::optional<character_id> summoner_character_id() const { return std::nullopt; }
        virtual int modify_overkill_damage( int current_hp ) const { return current_hp; }
        virtual bool triggers_monster_character_aggro() const { return false; }
        virtual bool marks_monster_hit_by_player( const Character & ) const { return false; }
        virtual int cut_bleed_bonus_percent() const { return 0; }
        virtual bool is_alive_in_range() const { return true; }
        virtual bool rejects_additional_grab() const { return false; }
        virtual bool on_cot_stumble() { return false; }
        virtual void on_tripwire_trap( map &, const tripoint_bub_ms & ) {}
        virtual int heavy_snare_bash_damage() const { return 10; }
        virtual bool on_dissector_trap_precheck( map &, const tripoint_bub_ms &, bool ) { return true; }
        enum class sinkhole_outcome { fell, escaped, ignored };
        virtual sinkhole_outcome on_sinkhole_trap_escape( map &, const tripoint_bub_ms & ) {
            return sinkhole_outcome::ignored;
        }
        virtual bool on_map_regen_trap( map &, const tripoint_bub_ms & ) { return false; }

        /// Conditional sidebar message helpers (avatar-only, NPC-only, player/NPC, or player/speech).
        virtual void add_msg_if_player( const std::string &/*msg*/ ) const {}
        virtual void add_msg_if_player( const game_message_params &/*params*/,
                                        const std::string &/*msg*/ ) const {}
        void add_msg_if_player( const translation &/*msg*/ ) const;
        void add_msg_if_player( const game_message_params &/*params*/, const translation &/*msg*/ ) const;
        template<typename ...Args> void add_msg_if_player( const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const translation &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_player( const game_message_params &params,
                const translation &msg, Args &&... args ) const;

        virtual void add_msg_if_npc( const std::string &/*msg*/ ) const {}
        virtual void add_msg_if_npc( const game_message_params &/*params*/,
                                     const std::string &/*msg*/ ) const {}
        void add_msg_if_npc( const translation &/*msg*/ ) const;
        void add_msg_if_npc( const game_message_params &/*params*/, const translation &/*msg*/ ) const;
        template<typename ...Args> void add_msg_if_npc( const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const translation &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const char *const msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const std::string &msg, Args &&... args ) const;
        template<typename ...Args> void add_msg_if_npc( const game_message_params &params,
                const translation &msg, Args &&... args ) const;

        virtual void add_msg_player_or_npc( const std::string &/*player_msg*/,
                                            const std::string &/*npc_msg*/ ) const {}
        virtual void add_msg_player_or_npc( const game_message_params &/*params*/,
                                            const std::string &/*player_msg*/, const std::string &/*npc_msg*/ ) const {}
        void add_msg_player_or_npc( const translation &/*player_msg*/,
                                    const translation &/*npc_msg*/ ) const;
        void add_msg_player_or_npc( const game_message_params &/*params*/,
                                    const translation &/*player_msg*/, const translation &/*npc_msg*/ ) const;
        template<typename ...Args> void add_msg_player_or_npc( const char *const player_msg,
                const char *const npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const std::string &player_msg,
                const std::string &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const translation &player_msg,
                const translation &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const char *const player_msg, const char *const npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const std::string &player_msg, const std::string &npc_msg, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_npc( const game_message_params &params,
                const translation &player_msg, const translation &npc_msg, const Args &... args ) const;

        virtual void add_msg_player_or_say( const std::string &/*player_msg*/,
                                            const std::string &/*npc_speech*/ ) const {}
        virtual void add_msg_player_or_say( const game_message_params &/*params*/,
                                            const std::string &/*player_msg*/, const std::string &/*npc_speech*/ ) const {}
        void add_msg_player_or_say( const translation &/*player_msg*/,
                                    const translation &/*npc_speech*/ ) const;
        void add_msg_player_or_say( const game_message_params &/*params*/,
                                    const translation &/*player_msg*/, const translation &/*npc_speech*/ ) const;
        template<typename ...Args> void add_msg_player_or_say( const char *const player_msg,
                const char *const npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const std::string &player_msg,
                const std::string &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const translation &player_msg,
                const translation &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const char *const player_msg, const char *const npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const std::string &player_msg, const std::string &npc_speech, const Args &... args ) const;
        template<typename ...Args> void add_msg_player_or_say( const game_message_params &params,
                const translation &player_msg, const translation &npc_speech, const Args &... args ) const;

    protected:
        virtual void on_stat_change( const std::string &, int ) {}
        virtual void on_damage_of_type( const effect_source &, int, const damage_type_id &,
                                        const bodypart_id & ) {}
};

#endif // CATA_SRC_CREATURE_HOOKS_H
