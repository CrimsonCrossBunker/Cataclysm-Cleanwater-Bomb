#pragma once
#ifndef CATA_SRC_MONSTER_H
#define CATA_SRC_MONSTER_H

#include <algorithm>
#include <bitset>
#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster_disposition.h"
#include "domains/creatures/monster_goal_policy.h"
#include "domains/creatures/monster_uid.h"
#include "domains/creatures/pet_slot.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"
#include "domains/systems/value_ptr.h"
#include "domains/combat/weakpoint.h"

class Character;
class JsonObject;
class JsonOut;
class effect_source;
class item;
class map;
class monster_path_batch;
enum class mon_trigger : int;
enum class phase_id : int;
struct color_grading_mask;
struct creature_ui;
struct monster_plan;
struct mtype;

class mon_special_attack
{
    public:
        int cooldown = 0;
        bool enabled = true;

        void serialize( JsonOut &json ) const;
        // deserialize inline in monster::load due to backwards/forwards compatibility concerns
};

enum monster_attitude {
    MATT_NULL = 0,
    MATT_FRIEND,
    MATT_FPASSIVE,
    MATT_FLEE,
    MATT_IGNORE,
    MATT_FOLLOW,
    MATT_ATTACK,
    NUM_MONSTER_ATTITUDES
};

enum monster_effect_cache_fields {
    MOVEMENT_IMPAIRED = 0,
    FLEEING,
    VISION_IMPAIRED,
    NUM_MEFF
};

enum monster_horde_attraction {
    MHA_NULL = 0,
    MHA_ALWAYS,
    MHA_LARGE,
    MHA_OUTDOORS,
    MHA_OUTDOORS_AND_LARGE,
    MHA_NEVER,
    NUM_MONSTER_HORDE_ATTRACTION
};

class monster : public Creature
{
        friend struct creature_ui;
        friend class editmap_ui;
    public:
        monster();
        explicit monster( const mtype_id &id );
        monster( map &here, const mtype_id &id, const tripoint_bub_ms &pos );
        monster( const monster & );
        monster( monster && ) noexcept( map_is_noexcept );
        ~monster() override;
        monster &operator=( const monster & );
        monster &operator=( monster && ) noexcept( string_is_noexcept );

        ccb::sim::ActorCapabilities capabilities() const override;
        std::unique_ptr<talker> make_talker() override;
        std::unique_ptr<const_talker> make_const_talker() const override;
        bool is_monster() const override {
            return true;
        }
        monster *as_monster() override {
            return this;
        }
        const monster *as_monster() const override {
            return this;
        }
        std::string_view script_actor_kind() const override {
            return "monster";
        }
        std::optional<mtype_id> monster_type_id() const override;
        std::optional<uint64_t> ensure_monster_uid() override;
        std::string_view creature_bodytype() const override;
        void on_missed_invisible_target( const Creature &target ) override;
        void bind_monster_as_ally( monster &victim ) const override;
        void make_friendly_to_player( int duration = -1 ) override;
        void process_in_field( map &here ) override;
        void emit_ranged_attack_event( const Character &attacker, const itype_id &weapon_id,
                                       const itype_id &ammo_id, bool is_thrown ) const override;
        void populate_render_view( creature_render_view &view, FacingDirection facing ) const override;
        bool can_converse_with_player() const override;
        std::string stack_display_name() const override;
        bool is_friendly_monster() const override {
            return friendly != 0;
        }
        bool is_hostile_monster_to( const Character &ch ) const override;
        bool yields_stairs_passage() const override {
            return friendly == -1;
        }
        bool matches_gun_targeting_mask( bool, bool, bool monsters ) const override {
            return monsters;
        }
        bool counts_for_kill_morale() const override {
            return true;
        }
        void mark_ranged_hit_by_player() override;
        bool is_monster_of_species( const species_id &spec ) const override;
        bool can_be_recursively_pushed() const override {
            return true;
        }
        bool uses_hostile_monster_target_power_bonus() const override {
            return true;
        }
        bool can_embed_projectile() const override {
            return true;
        }
        bool ignores_projectile_attacker( const Creature &attacker ) const override;
        float threat_difficulty_rating() const override;
        void report_multi_projectile_hit( int count, const std::string &proj_name,
                                          const std::string &dam_desc ) const override;
        std::string describe_stairs_blocker() const override;
        std::string blocking_gate_message() const override;
        Attitude attitude_perceived_by( const Character &observer ) const override;
        float weakpoint_attack_skill( const weakpoint_attack & ) const override;
        float weakpoint_family_proficiency( const Creature &attacker ) const override;
        void suppress_corpse_and_death_message() override;

        const monster_uid &uid() const {
            return uid_;
        }
        void ensure_uid();
        void initialize_weather_exposure();
        bool is_weather_frozen() const;
        bool is_weather_dormant() const;
        bool is_deep_frozen() const;
        double frozen_temperature_c() const;
        void warm_frozen_body( int adjusted_damage );
        void init_frozen_temperature( double celsius );
        void refresh_weather_exposure_if_initialized();
        void inherit_weather_exposure( const monster &source );
        bool seek_weather_shelter_in_move( map &here, bool can_seek_idle, bool &moved_below );
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept override;
        // Transfer between active and overmap storage without creating a new entity.
        monster copy_for_persistence() const;

        mfaction_id get_monster_faction() const override {
            return faction.id();
        }
        void gravity_check() override;
        void gravity_check( map *here ) override;
        void poly( const mtype_id &id );
        void restore_replica_type( const mtype_id &id );
        bool can_upgrade() const;
        void hasten_upgrade();
        int get_upgrade_time() const;
        void allow_upgrade();
        void try_upgrade( bool pin_time );
        void set_baby_timer( const time_point &time );
        const std::optional<time_point> &get_baby_timer() const;
        void try_reproduce();
        void try_biosignature();
        void refill_udders();
        void spawn( const tripoint_bub_ms &p );
        void spawn( const tripoint_abs_ms &loc );
        std::vector<material_id> get_absorb_material() const;
        std::vector<material_id> get_no_absorb_material() const;
        creature_size get_size() const override;
        units::mass get_weight() const override;
        units::mass weight_capacity() const override;
        units::volume get_volume() const override;
        int get_hp( const bodypart_id & ) const override;
        int get_hp() const override;
        int get_hp_max( const bodypart_id & ) const override;
        int get_hp_max() const override;
        int hp_percentage() const override;
        int get_eff_per() const override;
        void witness_thievery( item *it ) override;

        float get_mountable_weight_ratio() const;

        static std::string speed_description( const Character &ply,
                                              float mon_speed_rating,
                                              bool immobile = false,
                                              const speed_description_id &speed_desc = speed_description_id::NULL_ID() );

        // Access
        std::string get_name() const override;
        std::string name( unsigned int quantity = 1 ) const; // Returns the monster's formal name
        std::string name_with_armor() const; // Name, with whatever our armor is called
        // the creature-class versions of the above
        std::string disp_name( bool possessive = false, bool capitalize_first = false ) const override;
        std::string skin_name() const override;
        void get_HP_Bar( nc_color &color, std::string &text ) const;
        std::pair<std::string, nc_color> get_attitude() const;
        void print_info_imgui() const;

        // Information on how our symbol should appear
        nc_color basic_symbol_color() const override;
        nc_color symbol_color() const override;
        const std::string &symbol() const override;
        bool is_symbol_highlighted() const override;

        nc_color color_with_effects() const; // Color with fire, beartrapped, etc.

        std::vector<std::string> extended_description() const override;
        // Inverts color if inv==true
        // // Returns true if f is set (see mtype.h)
        bool has_flag( const mon_flag_id &f ) const final;
        // Evaluates monster for both JSON and monster flags (converted to mon_flag_id)
        using Creature::has_flag;
        bool has_flag( const flag_id &f ) const override;
        bool can_see() const;      // MF_SEES and no MF_BLIND
        bool can_hear() const;     // MF_HEARS and no MF_DEAF
        bool can_submerge() const; // MF_AQUATIC or swims() or MF_NO_BREATH, and not MF_ELECTRONIC
        bool can_drown() const;    // MF_AQUATIC or swims() or MF_NO_BREATHE or flies()
        bool can_climb() const;         // climbs() or flies()
        bool can_climb_vehicle_window( const map &here, const tripoint_bub_ms &p ) const;
        bool digging() const override;  // digs() or can_dig() and diggable terrain
        bool can_dig() const;
        bool digs() const;
        bool flies() const;
        bool climbs() const;
        bool swims() const;

        /** @returns dig skill. -1 if unable */
        int dig_skill() const;
        /** @returns dig modifier. -1 if unable */
        int get_dig_mod() const;

        /** @returns climb skill. -1 if unable */
        int climb_skill() const;
        /** @returns climb modifier. -1 if unable */
        int get_climb_mod() const;

        /** @returns swim skill. -1 if unable */
        int swim_skill() const;
        /** @returns swim modifier. -1 if unable */
        int get_swim_mod() const;

        // Returns false if the monster is stunned, has 0 moves or otherwise wouldn't act this turn
        bool can_act() const;
        int sight_range( float light_level ) const override;
        bool made_of( const material_id &m ) const override; // Returns true if it's made of m
        bool made_of_any( const std::set<material_id> &ms ) const override;
        bool made_of( phase_id p ) const; // Returns true if its phase is p

        bool shearable() const;
        bool is_pet() const;
        bool is_pet_follow() const;
        bool has_intelligence() const;

        bool avoid_trap( const tripoint_bub_ms &pos, const trap &tr ) const override;

        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );
        void deserialize( const JsonObject &data, const tripoint_abs_sm &submap_loc );

        // Performs any necessary coordinate updates due to map shift.
        void shift( const point_rel_sm &sm_shift );
        void set_patrol_route( const std::vector<point_rel_ms> &patrol_pts_rel_ms );
        // Owner query returns values; route storage remains private.
        monster_patrol_view patrol_view() const;

        /**
         * Checks whether we can move to/through p. This does not account for bashing.
         *
         * This is used in pathfinding and ONLY checks the terrain. It ignores players
         * and monsters, which might only block this tile temporarily.
         * will_move_to() checks for impassable terrain etc
         * can_reach_to() checks for z-level difference.
         * can_move_to() is a wrapper for both of them.
         * know_danger_at() checks for fire, trap etc. (flag PATH_AVOID_)
         */
        bool can_move_to( const tripoint_bub_ms &p ) const;
        bool can_reach_to( const tripoint_bub_ms &p ) const;
        bool will_move_to( const tripoint_bub_ms &p ) const;
        bool will_move_to( map *here, const tripoint_bub_ms &p ) const;
        bool know_danger_at( const tripoint_bub_ms &p ) const;
        bool know_danger_at( map *here, const tripoint_bub_ms &p ) const;

        bool will_reach( const point_bub_ms &p ); // Do we have plans to get to (x, y)?
        int  turns_to_reach( const point_bub_ms &p ); // How long will it take?

        // Returns true if the monster has a current goal
        bool has_dest() const;
        // Returns point at the end of the monster's current plans
        tripoint_abs_ms get_dest() const;
        // Returns the creature at the end of plans (if hostile)
        Creature *attack_target();
        // Go towards p using the monster's pathfinding settings.
        void set_dest( const tripoint_abs_ms &p );
        // Reset our plans, we've become aimless.
        void unset_dest();

        // Returns true if the monster has no plans.
        bool is_wandering() const;
        /**
         * Set p as wander destination.
         *
         * This will cause the monster to slowly move towards the destination,
         * unless there is an overriding smell or plan.
         *
         * @param p Destination of monster's wanderings
         * @param f The priority of the destination, as well as how long we should
         *          wander towards there.
         */
        void wander_to( const tripoint_abs_ms &p, int f );

        // How good of a target is given creature (checks for visibility)
        float rate_target( Creature &c, float best, bool smart = false ) const;
        // is it mating season?
        bool mating_angry() const;
        void prepare_path_search( monster_path_batch &batch, const map &here ) const;
        void plan();
        void anger_hostile_seen( const monster_plan &mon_plan );
        void anger_mating_season( const monster_plan &mon_plan );
        // will change mon_plan::dist
        void anger_cub_threatened( monster_plan &mon_plan );
        void move(); // Actual movement
        void footsteps( const tripoint_bub_ms &p ); // noise made by movement
        void shove_vehicle( const tripoint_bub_ms &remote_destination,
                            const tripoint_bub_ms &nearby_destination ); // shove vehicles out of the way

        // check if the given square could drown a drownable monster
        bool is_aquatic_danger( const tripoint_bub_ms &at_pos ) const;

        // check if a monster at a position will drown and kill it if necessary
        // returns true if the monster dies
        // chance is the one_in( chance ) that the monster will drown
        bool die_if_drowning( const tripoint_bub_ms &at_pos, int chance = 1 );

        tripoint_bub_ms scent_move();
        int calc_movecost( const map &here, const tripoint_bub_ms &f,
                           const tripoint_bub_ms &t, bool force  = false ) const;

        bool is_immune_field( const field_type_id &fid ) const override;
        bool check_immunity_data( const field_immunity_data &ft ) const override;

        /**
         * Attempt to move to p.
         *
         * If there's something blocking the movement, such as infinite move
         * costs at the target, an existing NPC or monster, this function simply
         * aborts and does nothing.
         *
         * @param p Destination of movement
         * @param force If this is set to true, the movement will happen even if
         *              there's currently something, else than a creature, blocking the destination.
         * @param step_on_critter If this is set to true, the movement will happen even if
         *              there's currently a creature blocking the destination.
         *
         * @param stagger_adjustment is a multiplier for move cost to compensate for staggering.
         *
         * @return true if movement successful, false otherwise
         */
        bool move_to( const tripoint_bub_ms &p, bool force = false, bool step_on_critter = false,
                      float stagger_adjustment = 1.0 );

        /**
         * Attack any enemies at the given location.
         *
         * Attacks only if there is a creature at the given location towards
         * we are hostile.
         *
         * @return true if something was attacked, false otherwise
         */
        bool attack_at( const tripoint_bub_ms &p );

        /**
         * Try to smash/bash/destroy your way through the terrain at p.
         *
         * @return true if we destroyed something, false otherwise.
         */
        bool bash_at( const tripoint_bub_ms &p );

        /**
         * Try to push away whatever occupies p, then step in.
         * May recurse and try to make the creature at p push further.
         *
         * @param p Location of pushed object
         * @param boost A bonus on the roll to represent a horde pushing from behind
         * @param depth Number of recursions so far
         *
         * @return True if we managed to push something and took its place, false otherwise.
         */
        bool push_to( const tripoint_bub_ms &p, int boost, size_t depth );

        /** Returns innate monster bash skill, without calculating additional from helpers */
        std::map<damage_type_id, int> bash_skill() const;
        std::map<damage_type_id, int> bash_estimate() const;
        /** Returns ability of monster and any cooperative helpers to
         * bash the designated target.  **/
        std::map<damage_type_id, int> group_bash_skill( const tripoint_bub_ms &target );

        void stumble_base( bool is_voluntary );
        void stumble_voluntary();
        void stumble_involuntary();
        void knock_back_to( const tripoint_bub_ms &to ) override;

        // Combat
        bool is_fleeing( Character &u ) const;
        monster_attitude attitude( const Character *u = nullptr ) const; // See the enum above
        Attitude attitude_to( const Creature &other ) const override;
        void process_triggers(); // Process things that anger/scare us

        bool is_underwater() const override;
        bool is_on_ground() const override;
        bool is_warm() const override;
        bool in_species( const species_id &spec ) const override;
        void respond_to_light( float light_level );

        bool has_weapon() const override;
        bool is_dead_state() const override; // check if we should be dead or not
        bool is_elec_immune() const override;
        bool is_immune_effect( const efftype_id & ) const override;
        bool is_immune_damage( const damage_type_id & ) const override;

        void make_bleed( const effect_source &source, time_duration duration,
                         int intensity = 1, bool permanent = false, bool force = false, bool defferred = false );

        const weakpoint *absorb_hit( const weakpoint_attack &attack, const bodypart_id &bp,
                                     damage_instance &dam, const weakpoint &wp = weakpoint() ) override;
        // The monster's skill in hitting a weakpoint
        float weakpoint_skill() const;

        bool block_hit( Creature *source, bodypart_id &bp_hit, damage_instance &d ) override;
        bool melee_attack( Creature &target );
        bool melee_attack( Creature &target, float accuracy );
        void melee_attack( Creature &p, bool ) = delete;
        void deal_projectile_attack( map *here, Creature *source, dealt_projectile_attack &attack,
                                     const double &missed_by = 0, bool print_messages = true,
                                     const weakpoint_attack &wp_attack = weakpoint_attack() ) override;
        void deal_damage_handle_type( const effect_source &source, const damage_unit &du, bodypart_id bp,
                                      int &damage, int &pain,
                                      std::optional<bodypart_id> ignition_part = std::nullopt ) override;
        void apply_damage( Creature *source, bodypart_id bp, int dam,
                           bool bypass_med = false ) override;
        // create gibs/meat chunks/blood etc all over the place, does not kill, can be called on a dead monster.
        void explode();
        // Let the monster die and let its body explode into gibs
        void die_in_explosion( Creature *source );

        void heal_bp( bodypart_id bp, int dam ) override;
        /**
         * Flat addition to the monsters @ref hp. If `overheal` is true, this is not capped by max hp.
         * Returns actually healed hp.
         */
        int heal( int delta_hp, bool overheal = false );
        /**
         * Directly set the current @ref hp of the monster (not capped at the maximal hp).
         * You might want to use @ref heal / @ref apply_damage or @ref deal_damage instead.
         */
        void set_hp( int hp );

        /** Processes monster-specific effects before calling Creature::process_effects(). */
        bool process_effects() override;

        /** Returns true if the monster has its movement impaired */
        bool movement_impaired();
        /** Processes effects which may prevent the monster from moving (bear traps, crushed, etc.).
         *  Returns false if movement is stopped. */
        bool move_effects( bool attacking ) override;

        /** Returns a std::string containing effects for descriptions */
        std::string get_effect_status() const;

        float power_rating() const override;
        float speed_rating() const override;

        int get_worn_armor_val( const damage_type_id &dt ) const;
        int  get_armor_type( const damage_type_id &dt, bodypart_id bp ) const override;

        float get_hit_base() const override;
        float get_dodge_base() const override;

        float  get_dodge() const override;       // Natural dodge, or 0 if we're occupied
        int blocks_left = 0; // Remaining blocks
        float  get_melee() const override; // For determining attack skill when awarding dodge practice.
        float  hit_roll() const override;  // For the purposes of comparing to player::dodge_roll()
        float  dodge_roll() const override;  // For the purposes of comparing to player::hit_roll()

        bool can_attack_high() const override; // Can we attack upper limbs?
        int get_grab_strength() const; // intensity of grabbed effect

        void add_grab( bodypart_str_id bp );
        void remove_grab( bodypart_str_id bp );
        bool is_grabbing( bodypart_str_id bp ) override;

        monster_horde_attraction get_horde_attraction();
        void set_horde_attraction( monster_horde_attraction mha );
        bool will_join_horde( int size );

        /** Returns multiplier on fall damage at low velocity (knockback/pit/1 z-level, not 5 z-levels) */
        float fall_damage_mod() const override;
        /** Deals falling/collision damage with terrain/creature at pos */
        int impact( int force, const tripoint_bub_ms &pos ) override;

        bool has_grab_break_tec() const override;

        float stability_roll() const override;
        // We just dodged an attack from something
        void on_dodge( Creature *source, float difficulty, float training_level = 0.0 ) override;
        void on_try_dodge() override {}
        // Something hit us (possibly null source)
        void on_hit( map *here, Creature *source, bodypart_id bp_hit,
                     float difficulty = INT_MIN, dealt_projectile_attack const *proj = nullptr ) override;

        /** Resets a given special to its monster type cooldown value */
        void reset_special( const std::string &special_name );
        /** Resets a given special to a value between 0 and its monster type cooldown value. */
        void reset_special_rng( const std::string &special_name );
        /** Sets a given special to the given value */
        void set_special( const std::string &special_name, int time );
        /** Sets the enabled flag for the given special to false */
        void disable_special( const std::string &special_name );
        /** Test whether the monster has the specified special regardless of readiness. */
        bool has_special( const std::string &special_name ) const;
        /** Test whether the specified special is ready. */
        bool special_available( std::string_view special_name ) const;
        bool process_turn() override;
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
        monster_friendliness friendly;
        int anger = 0;
        int morale = 2;
    private:
        void change_type( const mtype_id &id, bool simulate );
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
        monster_faction faction;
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
        void dispatch_effect_removed_lua_hook( const efftype_id &eff_id,
                                               const std::string &body_part ) const override;
        bool effect_kill_roll( const effect &e, bool reduced ) const override;
        double electric_status_chance_multiplier() const override;
        int get_longpull_strength() const override;
        int attack_air_move_cost() override;
        void on_tangle_projectile_hit( Creature *source, const item &drop_item ) override;
        void select_projectile_hit_target( const weakpoint_attack &attack, bool magic, double missed_by,
                                           float crit_multiplier, projectile_attack_results &ret, bool &crit_roll, float &crit_mod,
                                           bool &fatal_hit ) const override;
        std::string reflected_hit_surface_name( const bodypart_id &bp ) const override;
        bool is_ranged_attacker() const override;
        int all_seeing_vision_range() const override;
        bool is_turret_hostile_target( const Character &owner ) const override;
        int emit_character_melee_attack_event( Character &attacker, const itype_id &weapon,
                                               bool hits ) override;
        void apply_character_venom( bool strong ) override;
        void emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const override;
        void on_monster_melee_outcome( const monster &attacker, const Character &observer, bool u_see_me,
                                       bool u_see_spot, bool u_see_target, bool missed, bool monster_missed, bool dealt_any,
                                       int total_dealt, const bodypart_id &bp_hit ) override;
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
};

#endif // CATA_SRC_MONSTER_H
