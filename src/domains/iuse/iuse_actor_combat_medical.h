#pragma once
#ifndef CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_COMBAT_MEDICAL_H
#define CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_COMBAT_MEDICAL_H

#include "domains/iuse/iuse_actor_transform_tools.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim


/**
 * Starts a fire instantly
 */
class firestarter_actor : public iuse_actor
{
    public:
        /**
         * Moves used at start of the action when starting fires with good fuel.
         */
        int moves_cost_fast = 100;

        /**
         * Total moves when starting fires with mediocre fuel.
         */
        int moves_cost_slow = 1000;

        /**
         * Does it need sunlight to be used.
         */
        bool need_sunlight = false;

        /** Tool qualities needed, e.g. "fine bolt turning 1". **/
        std::map<quality_id, int> qualities_needed;
        const firestarter_actor *get_firestarter_actor() const override { return this; }

        enum class start_type : int {
            NONE,
            FIRE,
            SMOKER,
            KILN,
        };

        static start_type prep_firestarter_use( Character &p, map *here, tripoint_bub_ms &pos,
                                                bool preview = false, bool confirmed = false );
        /** Player here isn't const because pyromaniacs gain a mood boost from it */
        static bool resolve_firestarter_use( Character *p, map *here, const tripoint_bub_ms &pos,
                                             start_type st );

        static bool resolve_start( Character *p, map *here, const tripoint_bub_ms &pos, start_type type );

        /** Modifier on speed - higher is better, 0 means it won't work. */
        float light_mod( map *here, const tripoint_bub_ms &pos ) const override;
        /** Checks quality of fuel on the tile and interpolates move cost based on that. */
        int moves_cost_by_fuel( map &here, const tripoint_bub_ms &pos ) const;

        explicit firestarter_actor( const std::string &type = "firestarter" ) : iuse_actor( type ) {}

        bool is_firestarter() const override {
            return true;
        }
        int firestarter_fast_moves() const override {
            return moves_cost_fast;
        }
        bool supports_owned_activation() const override {
            return true;
        }
        bool valid_activation_choices( const item_activation_choices &choices,
                                       const time_point &now = calendar::turn_zero ) const override;
        bool query_fire_choices( Character &who, const item &tool, map &here,
                                 tripoint_bub_ms &position, item_activation_choices &choices ) const override;
        std::optional<int> use_with_choices( Character *who, item &tool, map *here,
                                             const tripoint_bub_ms &position,
                                             const item_activation_choices &choices ) const override;
        std::optional<int> use_with_tool( Character &who, const item_location &tool, map &here,
                                          const tripoint_bub_ms &position,
                                          const item_activation_choices &choices ) const;

        ~firestarter_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &spos ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &p, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;

        // NPC-safe fire starting. Bypasses UI (choose_adjacent, query_yn,
        // tinder picker). Uses real can_use(), moves, and skill formulas.
        // Warmth-specific: plain FIRE type only (not SMOKER/KILN).
        // Returns true if fire was started (instant) or activity assigned.
        bool npc_start_fire( npc &who, item &tool,
                             const tripoint_bub_ms &fire_pos ) const override;

    private:
        std::optional<int> use_firestarter( Character *who, item &tool, map *here,
                                            const tripoint_bub_ms &position,
                                            const item_activation_choices &choices,
                                            const item_location &exact_tool ) const;
};

/**
 * Cuts stuff up into components
 */
class salvage_actor : public iuse_actor
{
    public:
        /** Moves used per unit of volume of cut item */
        int moves_per_part = 25;

        std::optional<int> try_to_cut_up( Character &p, item &cutter, item_location &cut,
                                          bool confirmed = false ) const;
        int time_to_cut_up( const item &it ) const override;
        bool valid_to_cut_up( const Character *p, const item &it ) const override;

        /*
        * params:
        * cut - thing to cut up, obviously.
        * efficiency - percent of basic components (by mass) to return, normalized at 1.0. 1.0 == 100% returns.
        */
        static std::map<itype_id, int> salvage_results( item_location cut, double efficiency,
                const time_point &now );

        explicit salvage_actor( const std::string &type = "salvage" ) : iuse_actor( type ) {}

        bool supports_owned_activation() const override {
            return true;
        }
        const salvage_actor *get_salvage_actor() const override {
            return this;
        }
        bool valid_activation_choices( const item_activation_choices &choices,
                                       const time_point &now = calendar::turn_zero ) const override;
        bool query_salvage_choices( Character &who, const item &tool,
                                    item_activation_choices &choices ) const override;
        bool confirm_salvage_choices( Character &who, const item &tool,
                                      const std::vector<item_location> &targets, bool bulk,
                                      item_activation_choices &choices ) const;
        std::optional<int> use_with_choices( Character *who, item &tool, map *here,
                                             const tripoint_bub_ms &position,
                                             const item_activation_choices &choices ) const override;

        ~salvage_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
    private:
        bool cut_up( Character &p, item &cutter, item_location &cut ) const;
};

/**
 * Writes on stuff (ground or items)
 */
class inscribe_actor : public iuse_actor
{
    public:
        // Can it write on items/terrain
        bool on_items = true;
        bool on_terrain = false;

        // Does it require target material to be from the whitelist?
        bool material_restricted = true;

        // Materials it can write on
        std::set<material_id> material_whitelist;

        // How will the inscription be described
        translation verb;
        translation gerund;

        bool item_inscription( item &tool, item &cut,
                               const ccb::sim::WorldRuntime *world = nullptr ) const;

        explicit inscribe_actor( const std::string &type = "inscribe" ) : iuse_actor( type ) {}
        std::optional<std::string> inscription_gerund() const override {
            return verb.empty() && gerund.empty() ? std::optional<std::string>( gerund.translated() ) :
                   std::optional<std::string>( gerund.translated() );
        }

        ~inscribe_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Try to turn on a burning melee weapon
 * Not iuse_transform, because they don't have that much in common
 */
class fireweapon_off_actor : public iuse_actor
{
    public:
        itype_id target_id;
        translation success_message;
        translation failure_message; // Due to bad roll
        int noise = 0; // If > 0 success message is a success sound instead
        int moves = 0;
        // Lower is better: rng(0, 10) - item.damage_level() > this variable
        int success_chance = INT_MIN;

        fireweapon_off_actor() : iuse_actor( "fireweapon_off" ) {}

        ~fireweapon_off_actor() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &p, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Active burning melee weapon
 */
class fireweapon_on_actor : public iuse_actor
{
    public:
        translation noise_message; // If noise is 0, message content instead
        translation charges_extinguish_message;
        translation water_extinguish_message;
        translation auto_extinguish_message;
        int noise_chance = 1; // one_in(this variable)

        explicit fireweapon_on_actor( const std::string &type = "fireweapon_on" ) : iuse_actor( type ) {}

        ~fireweapon_on_actor() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *, item &, map *here, const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Makes noise of a given volume
 */
class manualnoise_actor : public iuse_actor
{
    public:
        translation use_message;
        translation noise_message;
        std::string noise_id;
        std::string noise_variant;
        int noise = 0; // Should work even with no volume, even if it seems impossible
        int moves = 0;

        explicit manualnoise_actor( const std::string &type = "manualnoise" ) : iuse_actor( type ) {}

        ~manualnoise_actor() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *here, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &p, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

class play_instrument_iuse : public iuse_actor
{
    public:
        explicit play_instrument_iuse( const std::string &type = "play_instrument" ) : iuse_actor( type ) {}

        ~play_instrument_iuse() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &p, const item &it, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Plays music
 */
class musical_instrument_actor : public iuse_actor
{
    public:
        /**
         * Speed penalty when playing the instrument
         */
        int speed_penalty = 0;
        /**
         * Volume of the music played
         */
        int volume = 0;
        /**
         * Base morale bonus/penalty
         */
        int fun = 0;
        /**
         * Morale bonus scaling (off current perception)
         */
        int fun_bonus = 0;
        /**
        * List of sound descriptions for players
        */
        std::vector<translation> player_descriptions;
        /**
        * List of sound descriptions for NPCs
        */
        std::vector<translation> npc_descriptions;
        /**
         * Display description once per this duration (@ref calendar::once_every).
         */
        time_duration description_frequency = 0_turns;

        explicit musical_instrument_actor( const std::string &type = "musical_instrument" ) : iuse_actor(
                type ) {}

        ~musical_instrument_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here, const tripoint_bub_ms & ) const override;
        using iuse_actor::can_use;
        ret_val<void> can_use( const Character &p, const item &, map *,
                               const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
};

/**
 * Learn a spell
 */
class learn_spell_actor : public iuse_actor
{
    public:
        // list of spell ids that can be learned from this item
        std::vector<std::string> spells;

        explicit learn_spell_actor( const std::string &type = "learn_spell" ) : iuse_actor( type ) {}

        ~learn_spell_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        void info_for_character( const item &, std::vector<iteminfo> &,
                                 const Character *who ) const override;
};

/**
 * Cast a spell. The item's spell level is fixed, and the casting action uses up a charge from the item.
 */
class cast_spell_actor : public iuse_actor
{
    public:
        // this item's spell fail % is 0
        bool no_fail = false;
        // the spell this item casts when used.
        spell_id item_spell;
        int spell_level = 0;
        /**does the item requires to be worn to be activable*/
        bool need_worn = false;
        /**does the item requires to be wielded to be activable*/
        bool need_wielding = false;
        /**is the item mundane in nature*/
        bool mundane = false;

        explicit cast_spell_actor( const std::string &type = "cast_spell" ) : iuse_actor( type ) {}

        ~cast_spell_actor() override = default;
        bool supports_owned_activation() const override {
            return true;
        }
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map * /*here*/,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
        std::string get_name() const override;
};

/**
 * Holster a weapon
 */
class holster_actor : public iuse_actor
{
    public:
        /** Prompt to use when selecting an item */
        translation holster_prompt;
        /** Message to show when holstering an item */
        translation holster_msg;

        /** Check if obj could be stored in the holster */
        bool can_holster( const item &holster, const item &obj ) const override;

        /** Store an object in the holster */
        bool store( Character &you, item &holster, item &obj ) const override;

        explicit holster_actor( const std::string &type = "holster" ) : iuse_actor( type ) {}

        ~holster_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *you, item &it, map *here,
                                const tripoint_bub_ms &p ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

class ammobelt_actor : public iuse_actor
{
    public:
        itype_id belt; /** what type of belt is created with this linkage? */

        ammobelt_actor() : iuse_actor( "ammobelt" ) {}

        ~ammobelt_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &, map *, const tripoint_bub_ms & ) const override;
        std::unique_ptr<iuse_actor> clone() const override;
        void info( const item &, std::vector<iteminfo> & ) const override;
};

/**
 * Repair an item
 */
class repair_item_actor : public iuse_actor
{
    public:
        /** Materials we are allowed to repair */
        std::set<material_id> materials;
        /** Skill used */
        skill_id used_skill;
        /** Maximum skill level that can be gained by using this actor. */
        int trains_skill_to = 0;
        /**
          * Volume of materials required (and used up) as percentage of repaired item's volume.
          * Set to 0 to always use just 1 component.
          */
        float cost_scaling = 1.0f;
        /** Extra value added to skill roll */
        int tool_quality = 0;
        /** Move cost for every attempt */
        int move_cost = 0;
        const repair_item_actor *get_repair_item_actor() const override { return this; }

        enum attempt_hint : int {
            AS_SUCCESS = 0,     // Success, but can retry
            AS_RETRY,           // Failed, but can retry
            AS_FAILURE,         // Failed hard, don't retry
            AS_DESTROYED,       // Failed and destroyed item
            AS_CANT,            // Couldn't attempt
            AS_CANT_USE_TOOL,   // Cannot use tool
            AS_CANT_YET         // Skill too low
        };

        enum repair_type : int {
            RT_NOTHING = 0,
            RT_REPAIR = 1,          // Just repairing damage
            RT_REFIT = 2,           // Refitting
            RT_DOWNSIZING = 3,      // When small, reduce clothing to small size
            RT_UPSIZING = 4,        // When normal, increase clothing to normal size
            // value of 5 obsoleted, previously used for reinforcing
            RT_PRACTICE = 6,        // Wanted to reinforce, but can't
            NUM_REPAIR_TYPES = 7
        };

        /** Attempts to repair target item with selected tool */
        attempt_hint repair( Character &pl, item &tool, item_location &fix, bool refit_only = false,
                             const comp_selection<item_comp> *material = nullptr ) const;
        /// Checks if repairs on target item are possible. Excludes checks on tool.
        /// Doesn't just estimate - should not return true if repairs are not possible or false if they are.
        /// @param pl character performing the fix
        /// @param fix item to repair
        /// @param print_msg prints message to player if check fails
        /// @param check_consumed_available if true check materials consumed by repair are available for `pl`
        /// @return true if check succeeds
        bool can_repair_target( Character &pl, const item &fix, bool print_msg,
                                bool check_consumed_available ) const;
        /** Checks if we are allowed to use the tool. */
        bool can_use_tool( const Character &p, const item &tool, bool print_msg ) const;

        /** Returns a list of items that can be used to repair this item. */
        std::set<itype_id> get_valid_repair_materials( const item &fix ) const;
        /// Returns if components are available. Consumes them if `just_check` is false.
        /// @param pl character performing the fix
        /// @param fix item to repair
        /// @param print_msg prints message to player if check fails
        /// @param just_check only checks, doesn't consume
        /// @param check_consumed_available if false skips checking if materials consumed by repair are available for `pl`
        /// @return true if check succeeds
        bool handle_components( Character &pl, const item &fix, bool print_msg, bool just_check,
                                bool check_consumed_available,
                                const comp_selection<item_comp> *material = nullptr ) const;
        /** Returns the chance to repair and to damage an item. */
        std::pair<float, float> repair_chance(
            const Character &pl, const item &fix, repair_type action_type ) const;
        /** What are we most likely trying to do with this item? */
        repair_type default_action( const Character &who, const item &fix, int current_skill_level ) const;
        /**
         * Calculates the difficulty to repair an item based on its materials.
         * Normally the difficulty to repair is that of the most difficult material.
         * If the item has a repairs_like, use the materials of that item instead.
         */
        int repair_recipe_difficulty( const item &fix ) const;
        /** Describes members of `repair_type` enum */
        static std::string action_description( repair_type );

        bool supports_owned_activation() const override {
            return true;
        }
        bool is_repair_actor() const override {
            return true;
        }
        const std::set<material_id> *repairable_materials() const override {
            return &materials;
        }

        explicit repair_item_actor( const std::string &type = "repair_item" ) : iuse_actor( type ) {}

        ~repair_item_actor() override = default;
        void load( const JsonObject &obj, const std::string & ) override;
        void finalize( const itype_id &my_item_type ) override;
        using iuse_actor::use;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override;
        std::unique_ptr<iuse_actor> clone() const override;

        std::string get_name() const override;
        std::string get_description() const override;
};

#endif // CATA_SRC_DOMAINS_IUSE_IUSE_ACTOR_COMBAT_MEDICAL_H
