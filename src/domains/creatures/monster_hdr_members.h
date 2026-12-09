#pragma once
#ifndef CATA_SRC_MONSTER_HDR_MEMBERS_H
#define CATA_SRC_MONSTER_HDR_MEMBERS_H

        void process_turn() override;
        /** Resets the value of all bonus fields to 0, clears special effect flags. */
        void reset_bonuses() override;
        /** Resets stats, and applies effects in an idempotent manner */
        void reset_stats() override;

        void die( map *here, Creature *killer ) override; //this is the die from Creature, it calls kill_mo
        void drop_items_on_death( map *here, item *corpse ) const;
        void spawn_dissectables_on_death( item *corpse ) const; //spawn dissectable CBMs into CORPSE pocket
        //spawn monster's inventory without killing it
        void generate_inventory( bool disableDrops = true );

        // Other
        /**
         * Makes this monster into a fungus version
         * Returns false if no such monster exists
         * Returns true if monster is immune or if it got fungalized
         */
        bool make_fungus();
        void make_friendly();
        /** Makes this monster an ally of the given monster. */
        void make_ally( const monster &z );
        /** Makes this monster a permanent pet without a taming actor. */
        void make_pet();
        /** Makes this monster a pet and notifies taming callbacks and hooks. */
        void make_pet( Character &actor );
        // Add an item to inventory
        void add_item( const item &it );

        /**
        * Consume UPS from mech battery.
        * @param amt amount of energy to consume. Is rounded down to kJ precision. Do not use negative values.
        * @return Actual amount of energy consumed
        */
        units::energy use_mech_power( units::energy amt );
        bool check_mech_powered() const;
        int mech_str_addition() const;

        /**
         * Makes monster react to heard sound
         *
         * @param source Location of the sound source
         * @param vol Volume at the center of the sound source
         * @param distance Distance to sound source (currently just rl_dist)
         */
        void hear_sound( const tripoint_bub_ms &source, int vol, int distance, bool provocative );

        bool is_hallucination() const override;    // true if the monster isn't actually real

        bool is_electrical() const override;    // true if the monster produces electric radiation

        bool is_fae() const override;    // true if the monster is a faerie creature

        bool is_nether() const override;    // true if the monster is from the nether

        bool has_mind() const override;    // true if the monster is sapient and capable of reason

        field_type_id bloodType() const override;
        field_type_id gibType() const override;

        using Creature::add_msg_if_npc;
        void add_msg_if_npc( const std::string &msg ) const override;
        void add_msg_if_npc( const game_message_params &params, const std::string &msg ) const override;
        using Creature::add_msg_player_or_npc;
        void add_msg_player_or_npc( const std::string &player_msg,
                                    const std::string &npc_msg ) const override;
        void add_msg_player_or_npc( const game_message_params &params, const std::string &player_msg,
                                    const std::string &npc_msg ) const override;

        // currently grabbed limbs
        std::unordered_set<bodypart_str_id> grabbed_limbs;

        tripoint_abs_ms wander_pos; // Wander destination - Just try to move in that direction
        bool provocative_sound = false; // Are we wandering toward something we think is alive?
        int wandf = 0;       // Urge to is_wandering - Increased by sound, decrements each move
        std::vector<item> inv; // Inventory
        std::vector<item> dissectable_inv; // spawned at death, tracked for respawn/dissection
        Character *mounted_player = nullptr; // player that is mounting this creature
        character_id mounted_player_id; // id of player that is mounting this creature ( for save/load )
        character_id dragged_foe_id; // id of character being dragged by the monster
        cata::value_ptr<item> tied_item; // item used to tie the monster
        cata::value_ptr<item> tack_item; // item representing saddle and reins and such
        cata::value_ptr<item> armor_item; // item of armor the monster may be wearing
        cata::value_ptr<item> storage_item; // storage item for monster carrying items
        cata::value_ptr<item> battery_item; // item to power mechs

        /**
         * Equipment in mod-defined slots.  The three legacy slots continue to
         * use tack_item, armor_item, and storage_item so existing native code
         * and old save fields remain valid.
         */
        std::map<pet_slot_id, cata::value_ptr<item>> custom_pet_equipment;

        const item *get_pet_equipment( const pet_slot_id &slot ) const;
        item *get_pet_equipment( const pet_slot_id &slot );
        const item *get_pet_storage() const;
        item *get_pet_storage();
        std::vector<const item *> get_pet_storages() const;
        std::vector<item *> get_pet_storages();
        const item *find_pet_storage( const item &cargo ) const;
        item *find_pet_storage( const item &cargo );
        std::optional<pet_slot_id> get_pet_storage_slot() const;
        int pet_storage_count() const;
        bool has_pet_equipment( const pet_slot_id &slot ) const;
        bool pet_slot_available( const pet_slot_id &slot ) const;
        bool equip_pet_equipment( const pet_slot_id &slot, const item &equipment );
        cata::value_ptr<item> remove_pet_equipment( const pet_slot_id &slot );
        int pet_equipment_mount_threshold_delta() const;
        double pet_equipment_melee_hit_multiplier() const;
        double pet_equipment_melee_damage_multiplier() const;
        double pet_equipment_fear_multiplier() const;
        double pet_equipment_spook_multiplier() const;
        double pet_equipment_mounted_move_cost_multiplier() const;

        units::mass get_carried_weight() const;
        units::mass get_load_weight( const Character *rider = nullptr ) const;
        units::volume get_carried_volume() const;
        void move_special_item_to_inv( cata::value_ptr<item> &it );

        // DEFINING VALUES
        int friendly = 0;
        int anger = 0;
        int morale = 2;
    private:
        float rate_target_impl( Creature &c, float best, bool smart, bool already_visible ) const;
        monster_uid uid_;
        double weather_body_temperature_c = 20.0;
        bool weather_exposure_initialized = false;
        time_point last_weather_update = calendar::before_time_starts;
        time_point last_shelter_search = calendar::before_time_starts; // NOLINT(cata-serialize)
        std::optional<tripoint_abs_ms> weather_shelter; // NOLINT(cata-serialize)
        bool wants_winter_shelter() const;
        bool wants_weather_shelter() const;
        bool is_weather_shelter( const tripoint_bub_ms &p ) const;
        void disturb_hibernation();
        void update_weather_exposure( bool force = false );
        int amount_eaten = 0;
        void recheck_fed_status();
    public:
        // Our faction (species, for most monsters)
        mfaction_id faction;
        // If we're related to a mission
        std::set<int> mission_ids;
        // Names of mission monsters fused with this monster
        std::vector<std::string> mission_fused;
        const mtype *type;
        // If true, don't spawn loot items as part of death.
        bool no_extra_death_drops = false;
        // If true, monster dies quietly and leaves no corpse.
        bool no_corpse_quiet = false;
        // Turned to false for simulating monsters during distant missions so they don't drop in sight.
        bool death_drops = true;
        // If true, sound and message is suppressed for monster death.
        bool quiet_death = false;
        bool is_dead() const;
        bool made_footstep = false;
        //if we are a nemesis monster from the 'hunted' trait
        bool is_nemesis() const;
        // If we're unique
        std::string unique_name;
        // Player given nickname
        std::string nickname;
        bool hallucination = false;
        // abstract for a fish monster representing a hidden stock of population in that area.
        int fish_population = 1;

        short ignoring = 0;
        bool aggro_character = true;

        std::optional<time_point> lastseen_turn;

        // Stair data.
        int staircount = 0;

        // Ammunition if we use a gun.
        std::map<itype_id, int> ammo;

        /**
         * Convert this monster into an item (see @ref mtype::revert_to_itype).
         * Only useful for robots and the like, the monster must have at least
         * a non-empty item id as revert_to_itype.
         */
        item to_item() const;
        /**
         * Initialize values like speed / hp from data of an item.
         * This applies to robotic monsters that are spawned by invoking an item (e.g. turret),
         * and to reviving monsters that spawn from a corpse.
         */
        void init_from_item( item &itm );
        /**
         * Do some cleanup and caching as monster is being unloaded from map.
         */
        void on_unload();
        /**
         * Retroactively update monster.
         * Call this after a preexisting monster has been placed on map.
         * Don't call for monsters that have been freshly created, it may cause
         * the monster to upgrade itself into another monster type.
         */
        void on_load();

        const pathfinding_settings &get_pathfinding_settings() const override;
        std::function<bool( const tripoint_bub_ms & )> get_path_avoid() const override;
        std::vector<std::pair<std::string, std::string>> get_overlay_ids(
                    std::vector<std::optional<color_grading_mask>> *masks = nullptr ) const;
        void on_knockdown_dismount() override;
        bool has_effect_removed_lua_hook() const override;
        void dispatch_effect_removed_lua_hook( const efftype_id &eff_id, const std::string &body_part ) const override;
        bool effect_kill_roll( const effect &e, bool reduced ) const override;
        double electric_status_chance_multiplier() const override;
        int get_longpull_strength() const override;
        int attack_air_move_cost() override;
        void on_tangle_projectile_hit( Creature *source, const item &drop_item ) override;
        void select_projectile_hit_target( const weakpoint_attack &attack, bool magic, double missed_by, float crit_multiplier, projectile_attack_results &ret, bool &crit_roll, float &crit_mod, bool &fatal_hit ) const override;
        std::string reflected_hit_surface_name( const bodypart_id &bp ) const override;
        bool is_ranged_attacker() const override;
        int all_seeing_vision_range() const override;
        bool is_turret_hostile_target( const Character &owner ) const override;
        int emit_character_melee_attack_event( Character &attacker, const itype_id &weapon, bool hits ) override;
        void apply_character_venom( bool strong ) override;
        void emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const override;
        void on_monster_melee_outcome( const monster &attacker, const Character &observer, bool u_see_me, bool u_see_spot, bool u_see_target, bool missed, bool monster_missed, bool dealt_any, int total_dealt, const bodypart_id &bp_hit ) override;
        bool is_alive_in_range() const override;
        bool grab_effect_matches_grabber( const monster &mon, const effect &eff ) const override;
        bool rejects_additional_grab() const override;
        bool on_cot_stumble() override;
        void on_mounted_trap_step( const tripoint_bub_ms &p ) override;
        void on_tripwire_trap( map &here, const tripoint_bub_ms &p ) override;
        int heavy_snare_bash_damage() const override;
        void on_goo_trap_effect( map &here ) override;
        bool on_dissector_trap_precheck( map &here, const tripoint_bub_ms &p, bool player_sees ) override;
        void on_lava_trap_burn() override;
        sinkhole_outcome on_sinkhole_trap_escape( map &here, const tripoint_bub_ms &p ) override;
    private:
        void process_trigger( mon_trigger trig, int amount );
        void process_trigger( mon_trigger trig, const std::function<int()> &amount_func );

        int hp = 60;
        std::map<std::string, mon_special_attack, std::less<>> special_attacks;
        std::optional<tripoint_abs_ms> goal;
        bool dead = false;
        /** Normal upgrades **/
        int next_upgrade_time();
        bool upgrades = false;
        int upgrade_time = -1;
        bool reproduces = false;
        std::optional<time_point> baby_timer;
        bool biosignatures = false;
        std::optional<time_point> biosig_timer;
        time_point udder_timer;
        monster_horde_attraction horde_attraction = MHA_NULL;
        /** Found path. Note: Not used by monsters that don't pathfind! **/
        std::vector<tripoint_bub_ms> path;

        // Exponential backoff for stuck monsters. Massively reduces pathfinding CPU.
        time_point pathfinding_cd = calendar::before_time_starts;
        time_duration pathfinding_backoff = 2_seconds;

        bool can_pathfind() const {
            return pathfinding_cd <= calendar::now( world() );
        }
        void reset_pathfinding_cd() {
            pathfinding_cd = calendar::now( world() );
            pathfinding_backoff = 2_seconds;
        }
        void increment_pathfinding_cd() {
            pathfinding_cd = calendar::now( world() ) + pathfinding_backoff;
            pathfinding_backoff = std::min( pathfinding_backoff * 2, 10_seconds );
        }

        /** patrol points for monsters that can pathfind and have a patrol route! **/
        std::vector<tripoint_abs_ms> patrol_route;
        int next_patrol_point = -1;

        std::bitset<NUM_MEFF> effect_cache;
        int turns_since_target = 0;

        Character *find_dragged_foe();
        void nursebot_operate( Character *dragged_foe );

    protected:
        void store( JsonOut &json ) const;
        void load( const JsonObject &data );
        void load( const JsonObject &data, const tripoint_abs_sm &submap_loc );

        void on_move( const tripoint_abs_ms &old_pos ) override;
        void on_effect_int_change( const efftype_id &eid, int intensity,
                                   const bodypart_id &bp ) override;
        /** Processes monster-specific effects of an effect. */
        void process_one_effect( effect &it, bool is_new ) override;

#endif // CATA_SRC_MONSTER_HDR_MEMBERS_H
