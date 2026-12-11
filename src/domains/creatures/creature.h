#pragma once
#ifndef CATA_SRC_CREATURE_H
#define CATA_SRC_CREATURE_H

#include "domains/creatures/creature_hdr_types.h" // IWYU pragma: export
#include "domains/creatures/creature_hdr_hooks.h" // IWYU pragma: export
#include "domains/systems/color_grading_mask.h"

class Creature : public creature_hooks
{
        friend struct creature_ui;
    public:
        ~Creature() override;

        static const std::map<std::string, creature_size> size_map;

        /// Like disp_name, but without any "the"; disp_name formats displayname; skin_name is outer layer.
        virtual std::string get_name() const = 0;
        virtual std::string disp_name( bool possessive = false, bool capitalize_first = false ) const = 0;
        virtual std::string skin_name() const = 0;
        virtual std::vector<std::string> get_grammatical_genders() const;

        virtual ccb::sim::ActorCapabilities capabilities() const;
        virtual bool is_controlled_in( const player_control_registry & ) const;
        virtual std::unique_ptr<talker> make_talker();
        virtual std::unique_ptr<const_talker> make_const_talker() const;
        virtual void translocate( const std::set<tripoint_bub_ms> &targets );

        // Polymorphic actor dispatch (WP5.6d)
        virtual std::string_view script_actor_kind() const;
        virtual std::optional<int> character_stable_id() const;
        virtual std::optional<mtype_id> monster_type_id() const;
        virtual std::optional<uint64_t> ensure_monster_uid();
        virtual std::string_view creature_bodytype() const;
        virtual bool has_multi_part_anatomy() const;
        virtual bool is_limb_broken( const bodypart_id & ) const;
        virtual units::volume get_volume() const;
        virtual bool is_grabbing( bodypart_str_id );
        virtual bool can_converse_with_player() const;
        virtual std::string stack_display_name() const;
        virtual bool is_friendly_monster() const;
        virtual bool is_hostile_monster_to( const Character & ) const;
        virtual bool yields_stairs_passage() const;
        virtual bool matches_gun_targeting_mask( bool, bool, bool ) const;
        virtual bool counts_for_kill_morale() const;
        virtual bool was_hit_by_player() const;
        virtual bool is_monster_of_species( const species_id & ) const;
        virtual bool can_be_recursively_pushed() const;
        virtual bool uses_hostile_monster_target_power_bonus() const;
        virtual bool can_embed_projectile() const;
        virtual bool wields_gun_item() const;
        virtual float limb_block_score( const bodypart_id & ) const;
        virtual bool ignores_projectile_attacker( const Creature &attacker ) const;
        virtual std::optional<bool> monster_ignores_this_attacker( const monster & ) const;
        virtual double ranged_stance_factor() const;
        virtual float threat_difficulty_rating() const;
        virtual int sum_character_part_hp() const;
        virtual bool is_hard_to_hit_character() const;
        virtual double modify_weakpoint_coverage( double base ) const;
        virtual float weakpoint_attack_skill( const weakpoint_attack & ) const;
        virtual float weakpoint_family_proficiency( const Creature & ) const;
        virtual float character_family_modifier( const weakpoint_families & ) const;
        virtual std::string describe_stairs_blocker() const;
        virtual std::string blocking_gate_message() const;
        virtual bool blocks_player_automove_npc() const;
        virtual bool is_swap_character_priority() const;
        virtual std::string display_name_and_activity() const;
        virtual bool is_guaranteed_hostile_npc() const;
        virtual double eye_level_stance_multiplier( const map & ) const;
        virtual bool bypasses_ground_traps() const;
        virtual bool is_controlling_vehicle( const map &, const vehicle & ) const;
        virtual bool is_boarded_in_vehicle() const;
        virtual bool has_dimensional_anchor() const;
        virtual bool avoids_electric_melee_shock() const;
        virtual bool apply_blast_character_if_applicable( Creature *, const tripoint_abs_ms &, float );
        virtual bool check_open_door_schizo_hallucination() const;
        virtual bool allow_vehicle_door_open_theft( vehicle & ) const;
        virtual bool is_blocking_other_player_stairs( const Character & ) const;

        virtual bool is_npc() const;
        virtual bool is_monster() const;
        virtual Character *as_character();
        virtual const Character *as_character() const;
        virtual npc *as_npc();
        virtual const npc *as_npc() const;
        virtual monster *as_monster();
        virtual const monster *as_monster() const;
        virtual mfaction_id get_monster_faction() const = 0;

        /// Witness and respond to theft of faction items
        virtual void witness_thievery( item *it ) = 0;
        /// Direction the creature is facing, for SDL horizontal flip
        FacingDirection facing = FacingDirection::RIGHT;
        /// True for non-real Creatures used temporarily (e.g. fake NPCs for turret fire)
        virtual bool is_fake() const;
        virtual void set_fake( bool fake_value );
        tripoint_bub_ms pos_bub() const;
        tripoint_bub_ms pos_bub( const map &here ) const;
        int posx( const map &here ) const;
        int posy( const map &here ) const;
        int posz() const;
        virtual void gravity_check();
        virtual void gravity_check( map *here );
        void setpos( map &here, const tripoint_bub_ms &p, bool check_gravity = true );
        void setpos( const tripoint_abs_ms &p, bool check_gravity = true );
        /// Checks if the creature fits comfortably into a given tile.
        bool will_be_cramped_in_vehicle_tile( map &here, const tripoint_abs_ms &loc ) const;
        /// Moves the creature to loc and calls on_move().
        void move_to( const tripoint_abs_ms &loc );
        /// Recreates the Creature from scratch.
        virtual void normalize();
    protected:
        /// Processes effects and bonuses.
        void process_turn_no_moves();
    public:
        /// Processes effects and bonuses and allocates move points based on speed.
        virtual void process_turn();
        virtual void reset_bonuses();
        /// Resets stats and applies effects idempotently.
        virtual void reset_stats() = 0;
        virtual void reset();
        virtual void bleed( map &here ) const;
        virtual void die( map *here, Creature *killer ) = 0;

        virtual float hit_roll() const = 0;
        virtual float dodge_roll() const = 0;
        virtual float stability_roll() const = 0;
        virtual bool can_attack_high() const = 0;

        /// Simplified attitude towards any creature (ANY is used in safemode_ui).
        enum class Attitude : int { HOSTILE, NEUTRAL, FRIENDLY, ANY };
        virtual Attitude attitude_perceived_by( const Character & ) const;
        static std::string attitude_raw_string( Attitude att );
        static const std::pair<translation, nc_color> &get_attitude_ui_data( Attitude att );
        /// Attitude towards another creature (may be asymmetric).
        virtual Attitude attitude_to( const Creature &other ) const = 0;

        /// Called when triggering a trap at pos; returns true if avoided.
        virtual bool avoid_trap( const tripoint_bub_ms &pos, const trap &tr ) const = 0;

        /// Checks whether this creature can see critter or point t on the map.
        bool sees( const map &here, const Creature &critter ) const override;
        bool sees( const map &here, const tripoint_bub_ms &t, bool is_avatar = false,
                   int range_mod = 0 ) const override;

        /// Sight range under given light level (@see game::light_level).
        virtual int sight_range( float light_level ) const = 0;
        virtual float power_rating() const = 0;
        virtual float speed_rating() const = 0;
        /// Picks a hostile target in @p range for fake friendly turrets; @p boo_hoo counts skipped player blocks.
        Creature *auto_find_hostile_target( int range, int &boo_hoo, int area = 0 );
        /// Size presented to ranged weapons (0.0 unhittable .. 1.0 full tile).
        double ranged_target_size() const;

        /// Handles blocking of damage instance; mutates @p dam.
        virtual bool block_hit( Creature *source, bodypart_id &bp_hit, damage_instance &dam ) = 0;
        /// Handles armor absorption on @p bp; mutates @p dam and returns weakpoint hit if any.
        virtual const weakpoint *absorb_hit( const weakpoint_attack &attack, const bodypart_id &bp,
                                             damage_instance &dam, const weakpoint &wp = weakpoint() ) = 0;

        // TODO: this is just a shim so knockbacks work
        void knock_back_from( const tripoint_bub_ms &p );
        double calculate_by_enchantment( double modify, enchant_vals::mod value,
                                         bool round_output = false ) const;
        void adjust_taken_damage_by_enchantments( damage_unit &du ) const;
        void adjust_taken_damage_by_enchantments_post_absorbed( damage_unit &du ) const;
        virtual void knock_back_to( const tripoint_bub_ms &to ) = 0;

        /// Converts "cover_vitals" protection on bp into incoming crit multiplier [0..1].
        virtual float get_crit_factor( const bodypart_id &bp ) const;

        int size_melee_penalty() const;
        /// Begins a melee attack; returns hit - dodge (>=0 hit, <0 miss).
        virtual int deal_melee_attack( Creature *source, int hitroll );
        /// Distance == 1 on same z-level, or adjacent z-level without floor/ceiling if allow_z_levels.
        bool is_adjacent( const Creature *target, bool allow_z_levels ) const;

        virtual damage_instance modify_damage_dealt_with_enchantments( const damage_instance &dam ) const;
        virtual void deal_melee_hit( Creature *source, int hit_spread, bool critical_hit,
                                     damage_instance dam, dealt_damage_instance &dealt_dam,
                                     const weakpoint_attack &attack = weakpoint_attack(),
                                     const bodypart_id *bp = nullptr, Creature *damage_source = nullptr,
                                     safe_reference<Creature> *hit_target = nullptr );
        virtual void deal_projectile_attack( map *here, Creature *source, dealt_projectile_attack &attack,
                                             const double &missed_by = 0, bool print_messages = true,
                                             const weakpoint_attack &wp_attack = weakpoint_attack() );
        /// Deals post-mitigation attack damage to bp; does nothing if already dead and skips check_dead_state.
        virtual dealt_damage_instance deal_damage( Creature *source, bodypart_id bp,
                const damage_instance &dam, const weakpoint_attack &attack = weakpoint_attack(),
                const weakpoint &wp = weakpoint() );
        virtual void deal_damage_handle_type( const effect_source &source, const damage_unit &du,
                                              bodypart_id bp, int &damage, int &pain );
        /// Directly decrements damage without pain/effects.
        virtual void apply_damage( Creature *source, bodypart_id bp, int amount,
                                   bool bypass_med = false ) = 0;
        virtual void heal_bp( bodypart_id bp, int dam );

        /// Attempts to pull target at p towards this creature.
        void longpull( const std::string &name, const tripoint_bub_ms &p );
        /// If training_level != 0, caps skill training to that level.
        bool dodge_check( float hit_roll, bool force_try = false, float training_level = 0.0f );
        bool dodge_check( monster *z, float training_level = 0.0f );
        bool dodge_check( monster *z, bodypart_id bp, const damage_instance &dam_inst,
                          float training_level = 0.0f );
        bool stumble_invis( const Creature &player, bool stumblemsg = true );
        bool attack_air( const tripoint_bub_ms &p );

        virtual void on_dodge( Creature *source, float difficulty, float training_level = 0.0f ) = 0;
        virtual void on_try_dodge() = 0;
        virtual void on_hit( map *here, Creature *source, bodypart_id bp_hit, float difficulty = INT_MIN,
                             dealt_projectile_attack const *proj = nullptr ) = 0;

        virtual bool is_ranged_attacker() const;
        virtual bool digging() const;
        virtual bool is_on_ground() const = 0;
        bool cant_do_underwater( bool msg = true ) const;
        virtual bool is_underwater() const;
        bool is_likely_underwater( const map &here ) const;
        virtual bool is_warm() const;
        virtual bool in_species( const species_id & ) const;

        virtual bool has_weapon() const = 0;
        virtual bool is_hallucination() const = 0;
        bool hallucination_die( map *here, Creature *killer );

        virtual bool is_electrical() const = 0;
        virtual bool is_fae() const = 0;
        virtual bool is_nether() const = 0;
        virtual bool has_mind() const = 0;
        virtual bool is_dead_state() const = 0;

        // Resistances
        virtual bool is_elec_immune() const = 0;
        virtual bool is_immune_effect( const efftype_id &type ) const = 0;
        virtual bool is_immune_damage( const damage_type_id &type ) const = 0;

        // Field dangers
        bool is_dangerous_fields( const field &fld ) const;
        bool is_dangerous_field( const field_entry &entry ) const;
        virtual bool is_immune_field( const field_type_id & ) const;
        bool is_immune_fields( const std::vector<field_type_id> &fields ) const;
        virtual bool check_immunity_data( const field_immunity_data & ) const;

        virtual float fall_damage_mod() const = 0;
        virtual int impact( int force, const tripoint_bub_ms &pos ) = 0;
        /// Checks @ref is_dead_state and calls @ref die if true (prints death messages, so emit hit msgs first).
        void check_dead_state( map *here );
        /// Processes move-stopping effects; returns false if movement is stopped.
        virtual bool move_effects( bool attacking ) = 0;

        // Forwarding shims with empty source until all effect sources are assigned
        void add_effect( const effect &eff, bool force = false, bool deferred = false );
        void add_effect( const efftype_id &eff_id, const time_duration &dur, bodypart_id bp,
                         bool permanent = false, int intensity = 0, bool force = false, bool deferred = false );
        void add_effect( const efftype_id &eff_id, const time_duration &dur, bool permanent = false,
                         int intensity = 0, bool force = false, bool deferred = false );

        void add_effect( const effect_source &source, const effect &eff, bool force = false,
                         bool deferred = false );
        void add_effect( const effect_source &source, const efftype_id &eff_id, const time_duration &dur,
                         bodypart_id bp, bool permanent = false, int intensity = 0, bool force = false,
                         bool deferred = false );
        void add_effect( const effect_source &source, const efftype_id &eff_id, const time_duration &dur,
                         bool permanent = false, int intensity = 0, bool force = false, bool deferred = false );
        void schedule_effect( const effect &eff, bool force = false, bool deferred = false );
        void schedule_effect( const efftype_id &eff_id, const time_duration &dur, bodypart_id bp,
                              bool permanent = false, int intensity = 0, bool force = false, bool deferred = false );
        void schedule_effect( const efftype_id &eff_id, const time_duration &dur, bool permanent = false,
                              int intensity = 0, bool force = false, bool deferred = false );
        /// Gives chance to save via environmental resist; returns false if resisted.
        bool add_env_effect( const efftype_id &eff_id, const bodypart_id &vector, int strength,
                             const time_duration &dur, const bodypart_id &bp, bool permanent = false, int intensity = 1,
                             bool force = false );
        bool add_env_effect( const efftype_id &eff_id, const bodypart_id &vector, int strength,
                             const time_duration &dur, bool permanent = false, int intensity = 1, bool force = false );
        bool remove_effect( const efftype_id &eff_id, const bodypart_id &bp );
        bool remove_effect( const efftype_id &eff_id );
        void schedule_effect_removal( const efftype_id &eff_id, const bodypart_id &bp );
        void schedule_effect_removal( const efftype_id &eff_id );
        void clear_effects();
        void restore_effects_snapshot( const std::vector<effect> &snapshot );
        bool has_effect( const efftype_id &eff_id, const bodypart_id &bp ) const;
        bool has_effect( const efftype_id &eff_id ) const;
        bool has_effect_with_flag( const flag_id &flag, const bodypart_id &bp ) const;
        bool has_effect_with_flag( const flag_id &flag ) const;
        std::vector<std::reference_wrapper<const effect>> get_effects_with_flag(
            const flag_id &flag ) const;
        std::vector<std::reference_wrapper<const effect>> get_effects_from_bp(
            const bodypart_id &bp ) const;
        std::vector<std::reference_wrapper<const effect>> get_effects() const;

        const effect &get_effect( const efftype_id &eff_id,
                                  const bodypart_id &bp = bodypart_str_id::NULL_ID() ) const;
        effect &get_effect( const efftype_id &eff_id, const bodypart_id &bp = bodypart_str_id::NULL_ID() );
        time_duration get_effect_dur( const efftype_id &eff_id,
                                      const bodypart_id &bp = bodypart_str_id::NULL_ID() ) const;
        int get_effect_int( const efftype_id &eff_id,
                            const bodypart_id &bp = bodypart_str_id::NULL_ID() ) const;
        void notify_effect_int_change( const efftype_id &eff_id, int intensity, const bodypart_id &bp );
        bool resists_effect( const effect &e ) const;

        // Key/value pairs
        void set_value( const std::string &key, diag_value value );
        template <typename... Args>
        void set_value( const std::string &key, Args... args );
        void remove_value( const std::string &key );
        diag_value const &get_value( const std::string &key ) const;
        diag_value const *maybe_get_value( const std::string &key ) const;
        void clear_values();

        virtual units::mass get_weight() const = 0;
        virtual void process_effects();
        virtual bool has_trait( const trait_id &flag ) const;

        virtual int mod_pain( int npain, bodypart_id bp = bodypart_id() );
        virtual void mod_pain_noresist( int npain );
        virtual void set_pain( int npain );
        virtual int get_pain() const;
        virtual int get_perceived_pain() const;

        int get_moves() const;
        void mod_moves( int nmoves );
        void set_moves( int nmoves );

        virtual bool in_sleep_state() const;
        virtual Creature *get_killer() const;

        // Combat-related stats held within Creature and recalculated during normalize()
        virtual int get_num_blocks() const;
        virtual int get_num_dodges() const;
        virtual int get_num_free_dodges() const;
        virtual int get_num_blocks_bonus() const;
        virtual int get_num_dodges_bonus() const;
        virtual int get_num_dodges_base() const;
        virtual int get_num_blocks_base() const;
        virtual int get_env_resist( bodypart_id bp ) const;
        virtual int get_armor_res( const damage_type_id &dt, bodypart_id bp ) const;
        virtual int get_armor_res_base( const damage_type_id &dt, bodypart_id bp ) const;
        virtual int get_armor_res_bonus( const damage_type_id &dt ) const;
        virtual int get_spell_resist() const;
        virtual int get_armor_type( const damage_type_id &dt, bodypart_id bp ) const = 0;
        virtual float get_dodge() const;
        virtual float get_melee() const = 0;
        virtual float get_hit() const;
        virtual int get_speed() const;
        virtual int get_eff_per() const;
        virtual creature_size get_size() const = 0;
        virtual int get_hp( const bodypart_id &bp ) const;
        virtual int get_hp() const;
        virtual int get_hp_max( const bodypart_id &bp ) const;
        virtual int get_hp_max() const;
        virtual int hp_percentage() const = 0;
        virtual bool made_of( const material_id &m ) const = 0;
        virtual bool made_of_any( const std::set<material_id> &ms ) const = 0;
        static const std::set<material_id> cmat_flesh;
        static const std::set<material_id> cmat_fleshnveg;
        static const std::set<material_id> cmat_flammable;
        static const std::set<material_id> cmat_flameres;
        virtual field_type_id bloodType() const = 0;
        virtual field_type_id gibType() const = 0;
        // TODO: replumb this to use a std::string along with monster flags.
        virtual bool has_flag( const mon_flag_id & ) const;
        virtual bool has_flag( const flag_id & ) const;
        virtual bool uncanny_dodge();
        virtual bool check_avoid_friendly_fire() const;
        void set_reachable_zone( int zone );
        int get_reachable_zone() const;

    private:
        /// Partition of zones on the map with shared reachability/visibility.
        int reachable_zone = 0;
        tripoint_abs_ms location;
        lazy<safe_reference_anchor> anchor;
    protected:
        void set_pos_bub_only( const map &here, const tripoint_bub_ms &p );

    public:
        void set_pos_abs_only( const tripoint_abs_ms &loc );
        safe_reference<Creature> get_safe_reference();
    protected:
        virtual void on_move( const tripoint_abs_ms &old_pos );
        anatomy_id creature_anatomy = anatomy_id( "default_anatomy" );
        std::map<bodypart_str_id, bodypart> body;
    public:
        anatomy_id get_anatomy() const;
        void set_anatomy( const anatomy_id &anat );

        bodypart_id get_random_body_part( bool main = false ) const;
        std::vector<bodypart_id> get_all_body_parts( get_body_part_flags = get_body_part_flags::none )
        const;
        std::vector<bodypart_id> get_all_body_parts_of_type( bp_type part_type,
                get_body_part_flags flags = get_body_part_flags::none ) const;
        bodypart_id get_random_body_part_of_type( bp_type part_type ) const;
        bodypart_id get_root_body_part() const;
        std::vector<bodypart_id> get_all_body_parts_with_flag( const json_character_flag &flag ) const;
        body_part_set get_drenching_body_parts( bool upper = true, bool mid = true,
                                                bool lower = true ) const;
        std::vector<bodypart_id> get_ground_contact_bodyparts( bool arms_legs = false ) const;
        std::string string_for_ground_contact_bodyparts( const std::vector<bodypart_id> &bps ) const;
        int get_num_body_parts_of_type( bp_type part_type ) const;
        int get_num_broken_body_parts_of_type( bp_type part_type ) const;

        const std::map<bodypart_str_id, bodypart> &get_body() const;
        void set_body();
        /// Does not fire debugmsg if part does not exist; get_part fires debugmsg unless checked first.
        bool has_part( const bodypart_id &id, body_part_filter filter = body_part_filter::strict ) const;
        bodypart *get_part( const bodypart_id &id );
        const bodypart *get_part( const bodypart_id &id ) const;
        bodypart_id get_part_id( const bodypart_id &id,
                                 body_part_filter filter = body_part_filter::next_best, bool suppress_debugmsg = false ) const;

        int get_part_hp_cur( const bodypart_id &id ) const;
        int get_part_hp_max( const bodypart_id &id ) const;
        int get_part_healed_total( const bodypart_id &id ) const;
        int get_part_damage_disinfected( const bodypart_id &id ) const;
        int get_part_damage_bandaged( const bodypart_id &id ) const;
        int get_part_drench_capacity( const bodypart_id &id ) const;
        int get_part_wetness( const bodypart_id &id ) const;
        units::temperature get_part_temp_cur( const bodypart_id &id ) const;
        units::temperature get_part_temp_conv( const bodypart_id &id ) const;
        int get_part_frostbite_timer( const bodypart_id &id ) const;
        std::array<int, NUM_WATER_TOLERANCE> get_part_mut_drench( const bodypart_id &id ) const;
        float get_part_wetness_percentage( const bodypart_id &id ) const;
        bool compare_encumbrance_data( const bodypart_id &id_a, const bodypart_id &id_b ) const;
        int get_part_encumbrance( const bodypart_id &id ) const;
        int get_part_layer_penalty( const bodypart_id &id ) const;

        virtual void set_part_hp_cur( const bodypart_id &id, int set );
        void set_part_hp_max( const bodypart_id &id, int set );
        void set_part_healed_total( const bodypart_id &id, int set );
        void set_part_damage_disinfected( const bodypart_id &id, int set );
        void set_part_damage_bandaged( const bodypart_id &id, int set );
        void set_part_encumbrance_data( const bodypart_id &id, const encumbrance_data &set );
        void set_part_wetness( const bodypart_id &id, int set );
        void set_part_temp_cur( const bodypart_id &id, units::temperature set );
        void set_part_temp_conv( const bodypart_id &id, units::temperature set );
        void set_part_frostbite_timer( const bodypart_id &id, int set );
        void set_part_mut_drench( const bodypart_id &id, std::pair<water_tolerance, int> set );

        virtual void mod_part_hp_cur( const bodypart_id &id, int mod );
        void mod_part_hp_max( const bodypart_id &id, int mod );
        void mod_part_healed_total( const bodypart_id &id, int mod );
        void mod_part_damage_disinfected( const bodypart_id &id, int mod );
        void mod_part_damage_bandaged( const bodypart_id &id, int mod );
        void mod_part_wetness( const bodypart_id &id, int mod );
        void mod_part_temp_cur( const bodypart_id &id, units::temperature_delta mod );
        void mod_part_temp_conv( const bodypart_id &id, units::temperature_delta mod );
        void mod_part_frostbite_timer( const bodypart_id &id, int mod );

        void set_all_parts_temp_cur( units::temperature set );
        void set_all_parts_temp_conv( units::temperature set );
        void set_all_parts_wetness( int set );
        void set_all_parts_hp_cur( int set );
        void set_all_parts_hp_to_max();
        bool has_atleast_one_wet_part() const;
        bool is_part_at_max_hp( const bodypart_id &id ) const;

        virtual int get_speed_base() const;
        virtual int get_speed_bonus() const;
        virtual int get_block_bonus() const;
        virtual int get_bash_bonus() const;
        virtual int get_cut_bonus() const;
        virtual float get_dodge_base() const = 0;
        virtual float get_hit_base() const = 0;
        virtual float get_dodge_bonus() const;
        virtual float get_hit_bonus() const;
        virtual float get_bash_mult() const;
        virtual float get_cut_mult() const;
        virtual bool get_melee_quiet() const;
        virtual bool has_grab_break_tec() const = 0;
        virtual int get_throw_resist() const;

        pimpl<enchant_cache> enchantment_cache;
        virtual void mod_stat( const std::string &stat, float modifier );
        virtual void set_num_blocks_bonus( int nblocks );
        virtual void mod_num_blocks_bonus( int nblocks );
        virtual void mod_num_dodges_bonus( int ndodges );
        virtual void set_armor_res_bonus( int narm, const damage_type_id &dt );
        virtual void set_speed_base( int nspeed );
        virtual void set_speed_bonus( int nspeed );
        virtual void set_block_bonus( int nblock );
        virtual void set_bash_bonus( int nbash );
        virtual void set_cut_bonus( int ncut );
        virtual void mod_speed_bonus( int nspeed );
        virtual void mod_block_bonus( int nblock );
        virtual void mod_bash_bonus( int nbash );
        virtual void mod_cut_bonus( int ncut );
        virtual void mod_size_bonus( int nsize );
        virtual void set_dodge_bonus( float ndodge );
        virtual void set_hit_bonus( float nhit );
        virtual void mod_dodge_bonus( float ndodge );
        virtual void mod_hit_bonus( float nhit );
        virtual void set_bash_mult( float nbashmult );
        virtual void set_cut_mult( float ncutmult );
        virtual void set_melee_quiet( bool nquiet );
        virtual void set_throw_resist( int nthrowres );
        virtual units::mass weight_capacity() const;

        virtual const pathfinding_settings &get_pathfinding_settings() const = 0;
        virtual std::function<bool( const tripoint_bub_ms & )> get_path_avoid() const = 0;

        bool underwater;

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
        virtual std::vector<std::string> extended_description() const = 0;

        virtual nc_color symbol_color() const = 0;
        virtual nc_color basic_symbol_color() const = 0;
        virtual const std::string &symbol() const = 0;
        virtual bool is_symbol_highlighted() const;

        global_variables::impl_t &get_values();
        void clear_killer();
        void set_summon_time( const time_duration &length );
        time_point get_summon_time();
        void decrement_summon_timer();
        void set_summoner( Creature *summoner );
        void set_summoner( character_id summoner );
        Creature *get_summoner() const;
        void migrate_effects();
    protected:
        int moves;
        Creature *killer; // whoever killed us; NULL unless dead
        void set_killer( Creature *killer );
        std::optional<time_point> lifespan_end = std::nullopt;
        std::optional<character_id> summoner = std::nullopt;
        virtual void process_one_effect( effect &e, bool is_new ) = 0;

        pimpl<effects_map> effects;
        std::queue<scheduled_effect, std::list<scheduled_effect>> scheduled_effects;
        std::queue<terminating_effect, std::list<terminating_effect>> terminating_effects;
        std::vector<damage_over_time_data> damage_over_time_map;
        global_variables::impl_t values;

        int num_blocks = 0;
        int num_dodges = 0;
        int num_free_dodges = 0;
        int num_blocks_bonus = 0;
        int num_dodges_bonus = 0;
        std::map<damage_type_id, float> armor_bonus;
        int speed_base = 0;
        int speed_bonus = 0;
        float dodge_bonus = 0.0f;
        int block_bonus = 0;
        float hit_bonus = 0.0f;
        int bash_bonus = 0;
        int cut_bonus = 0;
        int size_bonus = 0;
        float bash_mult = 0.0f;
        float cut_mult = 0.0f;
        bool melee_quiet = false;
        int throw_resist = 0;
        time_point last_updated;
        bool fake = false;

        Creature();
        Creature( const Creature & );
        Creature( Creature && ) noexcept( map_is_noexcept );
        Creature &operator=( const Creature & );
        Creature &operator=( Creature && ) noexcept;

        virtual void on_effect_int_change( const efftype_id &, int, const bodypart_id & ) {}

    public:
        /// Moves passed (resets every 100 turns) for archery proficiency without hurting focus.
        int archery_aim_counter = 0;
        short times_combatted_player = 0;

        bodypart_id get_max_hitsize_bodypart() const;
        bodypart_id select_body_part( int min_hit, int max_hit, bool can_attack_high, int hit_roll ) const;
        bodypart_id select_blocking_part( bool arm, bool leg, bool nonstandard ) const;
        bodypart_id random_body_part( bool main_parts_only = false ) const;
        std::vector<bodypart_id> get_all_eligable_parts( int min_hit, int max_hit,
                bool can_attack_high ) const;
        void add_damage_over_time( const damage_over_time_data &DoT );
        void process_damage_over_time();

        // Polymorphic domain hooks (combat, effects, vision, traps)
        virtual bool has_effect_removed_lua_hook() const;
        virtual bool effect_kill_roll( const effect &e, bool reduced ) const;
        virtual double electric_status_chance_multiplier() const;
        virtual double apply_electric_pain_multiplier();
        virtual int get_longpull_strength() const;
        virtual int attack_air_move_cost();
        virtual bool evaluate_damage_dodge( monster *z, bodypart_id bp, const damage_instance &dam_inst,
                                            float training_level );
        virtual void select_projectile_hit_target( const weakpoint_attack &attack, bool magic,
                double missed_by, float crit_multiplier, projectile_attack_results &ret, bool &crit_roll,
                float &crit_mod, bool &fatal_hit ) const;
        virtual std::string reflected_hit_surface_name( const bodypart_id &bp ) const;
        virtual bool can_dodge_slow_projectile() const;
        virtual int all_seeing_vision_range() const;
        virtual bool is_turret_hostile_target( const Character & ) const;
        virtual std::optional<character_id> summoner_character_id() const;
        virtual int emit_character_melee_attack_event( Character &attacker, const itype_id &weapon,
                bool hits );
        virtual void apply_character_venom( bool strong );
        virtual void emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const;
        virtual void credit_monster_kill_event( monster &victim, int kill_xp );
        virtual int modify_overkill_damage( int current_hp ) const;
        virtual bool triggers_monster_character_aggro() const;
        virtual bool marks_monster_hit_by_player( const Character & ) const;
        virtual void on_monster_melee_outcome( const monster &attacker, const Character &observer,
                                               bool u_see_me, bool u_see_spot, bool u_see_target, bool missed, bool monster_missed, bool dealt_any,
                                               int total_dealt, const bodypart_id &bp_hit );
        virtual int cut_bleed_bonus_percent() const;
        virtual bool is_alive_in_range() const;
        virtual bool grab_effect_matches_grabber( const monster &mon, const effect &eff ) const;
        virtual bool rejects_additional_grab() const;

        // Trap response hooks
        virtual bool on_cot_stumble();
        virtual void on_mounted_trap_step( const tripoint_bub_ms &p );
        virtual void on_tripwire_trap( map &here, const tripoint_bub_ms &p );
        virtual void on_crossbow_trap_hit( map &here, bool &add_bolt );
        virtual void on_shotgun_trap_hit( map &here, const tripoint_bub_ms &p, int &shots );
        virtual int heavy_snare_bash_damage() const;
        virtual void on_goo_trap_effect( map &here );
        virtual bool on_dissector_trap_precheck( map &, const tripoint_bub_ms &, bool );
        virtual void on_pit_fall_trap( const tripoint_bub_ms &p, float eff );
        virtual void on_spiked_pit_fall_trap( const tripoint_bub_ms &p, float eff );
        virtual void on_glass_pit_fall_trap( const tripoint_bub_ms &p, float eff );
        virtual void on_lava_trap_burn();
        enum class sinkhole_outcome { fell, escaped, ignored };
        virtual sinkhole_outcome on_sinkhole_trap_escape( map &, const tripoint_bub_ms & );
        virtual void on_glow_trap_effect( const tripoint_bub_ms &p );
        virtual bool on_map_regen_trap( map &, const tripoint_bub_ms & );
        virtual void apply_life_drain_trap();

        static void load_hit_range( const JsonObject & );
        // Empirically determined by "synthetic_range_test" in tests/ranged_balance_test.cpp.
        static std::vector<int> &even_good_hit_dispersion();
        std::string replace_with_npc_name( std::string input ) const;

        std::optional<color_grading_mask> get_color_grading_mask() const;
        void set_color_grading_mask( const std::optional<color_grading_mask> &mask );
        tripoint_abs_ms pos_abs() const;
        tripoint_abs_sm pos_abs_sm() const;
        tripoint_abs_omt pos_abs_omt() const;

        virtual void bind_world( ccb::sim::WorldRuntime *w ) noexcept;
        ccb::sim::WorldRuntime *world() const noexcept;
        map &active_map() const;
        map &bubble_map() const;
        overmapbuffer &overmaps() const;
        creature_tracker &creatures() const;
        weather_manager &weather() const;
        event_bus &events() const;
        zone_manager &zones() const;
    protected:
        /// Store/load Creature's own fields into caller's active JSON object (non-virtual; subclasses chain).
        void store( JsonOut &jsout ) const;
        void load( const JsonObject &jsin );

    private:
        int pain;
        std::optional<color_grading_mask> color_grading_override;
        double accuracy_projectile_attack( const int &speed, const double &missed_by ) const;
        projectile_attack_results select_body_part_projectile_attack( const projectile &proj,
                double goodhit, bool magic, double missed_by, const weakpoint_attack &attack ) const;
        void messaging_projectile_attack( const Creature *source,
                                          const projectile_attack_results &hit_selection, int total_damage ) const;
        void print_proj_avoid_msg( Creature *source, viewer &player_view ) const;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};
std::unique_ptr<const_talker> get_const_talker_for( const Creature &me );

#include "domains/creatures/creature_hdr_inl.h" // IWYU pragma: export

#endif // CATA_SRC_CREATURE_H
