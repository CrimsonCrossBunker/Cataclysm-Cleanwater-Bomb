#pragma once
#ifndef CATA_SRC_AVATAR_H
#define CATA_SRC_AVATAR_H

#include <array>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "bodypart.h"
#include "character.h"
#include "character_id.h"
#include "coordinates.h"
#include "game_constants.h"
#include "item_location.h"
#include "magic_teleporter_list.h"
#include "mdarray.h"
#include "memory_fast.h"
#include "player_identity.h"
#include "point.h"
#include "safe_reference.h"
#include "type_id.h"
#include "units.h"

class JsonObject;
class JsonOut;
class advanced_inv_area;
class advanced_inv_listitem;
class advanced_inventory_pane;
class cata_path;
class diary;
class map_memory;
class memorized_tile;
class monster;
class npc;
class talker;
class time_duration;
enum class character_type : int;
struct creature_ui;
enum class pool_type;
struct bionic;
struct mtype;

// Monster visible in different directions (safe mode & compass)
// Suppressions due to a bug in clang-tidy 12
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
struct monster_visible_info {
    // New monsters visible from last update
    std::vector<shared_ptr_fast<monster>> new_seen_mon;

    // Unique monsters (and types of monsters) visible in different directions
    // 7 0 1    unique_types uses these indices;
    // 6 8 2    0-7 are provide by direction_from()
    // 5 4 3    8 is used for local monsters (for when we explain them below)
    std::array<std::vector<safe_reference<Creature>>, 9> unique_types;
    std::array<std::vector<std::pair<const mtype *, int>>, 9> unique_mons;

    // If the monster visible in this direction is dangerous
    std::array<bool, 8> dangerous = {};

    // Whether or not there is at last one creature within safemode proximity that
    // is dangerous
    bool has_dangerous_creature_in_proximity = false;

    void remove_npc( npc *n );
};

struct point_of_interest {
    tripoint_abs_omt pos = tripoint_abs_omt::invalid;
    std::string text;
};

enum class avatar_talk_to_result {
    not_started,
    rejected,
    completed
};

class avatar : public Character
{
        friend struct creature_ui;
    public:
        avatar();
        avatar( const avatar & ) = delete;
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        avatar( avatar && );
        ~avatar() override;
        avatar &operator=( const avatar & ) = delete;
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        avatar &operator=( avatar && );

        // Zone sort viewport lock state -- ephemeral, not serialized.
        // Visual lock only; zoom restoration is on the activity actor.
        using zone_sort_viewport_t = ccb::domains::character::zone_sort_viewport_t;
        zone_sort_viewport_t zone_sort_viewport; // NOLINT(cata-serialize)

        void store( JsonOut &json ) const;
        void load( const JsonObject &data, const JsonObject *legacy_kills = nullptr );
        void export_as_npc( const cata_path &path );
        void serialize( JsonOut &json ) const override;
        void deserialize( const JsonObject &data ) override;
        bool save_map_memory();
        void load_map_memory();
        void clear_map_memory();
        void use_guest_map_memory( const cata_path &directory );
        void use_local_map_memory();
        bool has_guest_map_memory() const;

        // newcharacter.cpp
        bool create( character_type type, const std::string &tempname = "" );
        // initialize avatar and avatar mocks
        void initialize( character_type type );
        bool load_template( const std::string &template_name, pool_type & );
        void save_template( const std::string &name, pool_type );
        void character_to_template( const std::string &name );

        ccb::sim::ActorCapabilities capabilities() const override;
        std::unique_ptr<talker> make_talker() override;
        std::unique_ptr<const_talker> make_const_talker() const override;
        void translocate( const std::set<tripoint_bub_ms> &targets ) override;

        mfaction_id get_monster_faction() const override;

        void witness_thievery( item * ) override {}

        std::string get_save_id() const {
            return save_id.empty() ? identity_.name : save_id;
        }
        void set_save_id( const std::string &id ) {
            save_id = id;
        }
        // This world's local save profile; independent of Character swaps and
        // of the endpoint-scoped credentials used to join a remote server.
        const player_id &get_player_id() const {
            return local_player_id;
        }
        void assign_new_player_id();
        void ensure_player_id();
        /**
         * Makes the avatar "take over" the given NPC, while the current avatar character
         * becomes an NPC.
         */
        void control_npc( npc &, bool debug = false );
        /**
         * Open a menu to choose the NPC to take over.
         */
        void control_npc_menu( bool debug = false );

        //! @copydoc map_memory::is_valid() const
        bool is_map_memory_valid() const override;
        bool should_show_map_memory() const;
        void prepare_map_memory_region( const tripoint_abs_ms &p1, const tripoint_abs_ms &p2 );
        const memorized_tile &get_memorized_tile( const tripoint_abs_ms &p ) const;
        bool has_memory_at( const tripoint_abs_ms &p ) const override;
        bool is_tile_memorized( const tripoint_abs_ms &p ) const override;
        bool has_map_memory_in_region( const tripoint_abs_ms &p1,
                                       const tripoint_abs_ms &p2 ) const;
        void memorize_terrain( const tripoint_abs_ms &p, std::string_view id,
                               int subtile, int rotation );
        void memorize_decoration( const tripoint_abs_ms &p, std::string_view id,
                                  int subtile, int rotation );
        void memorize_symbol( const tripoint_abs_ms &p, char32_t symbol );
        void memorize_clear_decoration( const tripoint_abs_ms &p, std::string_view prefix = "" );

        nc_color basic_symbol_color() const override;
        std::string display_name( bool possessive = false, bool capitalize_first = false ) const override;

        std::vector<point_of_interest> get_points_of_interest() const;
        /**
         * Returns the point of interest that is currently active. Returns null if no mission is active.
         */
        point_of_interest get_active_point_of_interest() const;
        /**
         * Returns the target of the active mission/point of interest or @ref tripoint_abs_omt::invalid if there is
         * no active mission or point of interest.
         */
        tripoint_abs_omt get_active_mission_target() const;
        /**
         * Set which mission is active. The mission must be listed in @ref active_missions.
         */
        void set_active_mission( mission &cur_mission ) override;
        /**
         * Set which point of interest is active. The point of interest must be listed in @ref points_of_interest.
         */
        void set_active_point_of_interest( const point_of_interest &active_point_of_interest );
        /**
        * Despite the name, this operation also makes an existing point of interest active.
        */
        void add_point_of_interest( const point_of_interest &new_point_of_interest );
        void delete_point_of_interest( tripoint_abs_omt pos );

        //return avatar diary
        diary *get_avatar_diary();

        // Dialogue and bartering--see npctalk.cpp.  A completed result is
        // returned only after the synchronous native dialogue session ends.
        avatar_talk_to_result talk_to( std::unique_ptr<talker> talk_with,
                                       bool radio_contact = false,
                                       bool is_computer = false,
                                       bool is_not_conversation = false,
                                       const std::string &debug_topic = "",
                                       const std::string &remote_name = "",
                                       bool force_debug_topic = true );

        void set_pos_abs_only( const tripoint_abs_ms &loc );
        // clears nutrition related values e.g. calorie_diary, consumption_history...
        void clear_nutrition() override;

        void add_snippet( snippet_id snippet );
        void record_seen_snippet( const snippet_id &snippet ) override {
            add_snippet( snippet );
        }
        bool has_seen_snippet( const snippet_id &snippet ) const;
        const std::set<snippet_id> &get_snippets();

        void register_follower( const character_id &id ) override {
            follower_ids.insert( id );
        }
        zone_sort_viewport_t *zone_sort_viewport_ptr() override {
            return &zone_sort_viewport;
        }
        const zone_sort_viewport_t *zone_sort_viewport_ptr() const override {
            return &zone_sort_viewport;
        }
        const std::string &get_preferred_aiming_mode() const override {
            return preferred_aiming_mode;
        }
        void set_preferred_aiming_mode( const std::string &mode ) override {
            preferred_aiming_mode = mode;
        }
        void reset_for_chargen() override {
            *this = avatar();
        }

        // Grab furniture / vehicle
        void grab( object_type grab_type,
                   const tripoint_rel_ms &grab_point = tripoint_rel_ms::zero ) override;
        void refresh_grab_memory( bool erase = true );

        teleporter_list translocators;

        void power_bionics() override;
        void power_mutations() override;

        faction *get_faction() const override;
        bool is_ally( const Character &p ) const override;
        bool is_obeying( const Character &p ) const override;
        std::string_view script_actor_kind() const override { return "avatar"; }
        bool matches_gun_targeting_mask( bool players, bool, bool ) const override { return players; }
        void report_multi_projectile_hit( int count, const std::string &proj_name, const std::string &dam_desc ) const override;
        void on_gate_hit_message( const std::string &door_name ) const override;
        bool triggers_grab_theft_prompt() const override { return true; }
        bool allows_local_disassembly_prep() const override;
        bool can_manage_basecamp() const override { return true; }

        // Set in npc::talk_to_you for use in further NPC interactions
        bool dialogue_by_radio = false;
        // When set, overrides the NPC display name in dialogue and trade
        // windows (e.g. "the intercom" for remote intercom conversations).
        std::string dialogue_remote_name;
        // Preferred aim mode - ranged.cpp aim mode defaults to this if possible
        std::string preferred_aiming_mode;

        // checks if the point is blocked based on characters current aiming state
        bool cant_see( const tripoint_bub_ms &p ) const override;

        // rebuilds the full aim cache for the character if it is dirty
        void rebuild_aim_cache() const;

        bool wield( item &it );
        bool wield( item_location loc, bool remove_old = true );


        item::reload_option select_ammo( const item_location &base, bool prompt = false,
                                         bool empty = true ) override;

        /** gets the inventory from the avatar that is interactible via advanced inventory management */
        std::vector<advanced_inv_listitem> get_AIM_inventory( const advanced_inventory_pane &pane,
                advanced_inv_area &square );

        using Character::invoke_item;
        bool invoke_item( item *, const tripoint_bub_ms &pt, int pre_obtain_moves ) override;
        bool invoke_item( item * ) override;
        bool invoke_item( item *, const std::string &, const tripoint_bub_ms &pt,
                          int pre_obtain_moves = -1 ) override;
        bool invoke_item( item *, const std::string & ) override;

        monster_visible_info &get_mon_visible() {
            return mon_visible;
        }

        const monster_visible_info &get_mon_visible() const {
            return mon_visible;
        }
        monster_visible_info *get_mon_visible_ptr() override {
            return &mon_visible;
        }
        const monster_visible_info *get_mon_visible_ptr() const override {
            return &mon_visible;
        }

        struct daily_calories {
            int spent = 0;
            int gained = 0;
            int ingested = 0;
            int total() const noexcept {
                return gained - spent;
            }
            std::map<float, int> activity_levels; // NOLINT(cata-serialize)

            daily_calories();

            void serialize( JsonOut &json ) const;
            void deserialize( const JsonObject &data );

            void save_activity( JsonOut &json ) const;
            void read_activity( const JsonObject &data );
        };

        // called once a day; adds a new daily_calories to the
        // front of the list and pops off the back if there are more than 30
        void advance_daily_calories() override;
        int get_daily_spent_kcal( bool yesterday ) const override;
        int get_daily_ingested_kcal( bool yesterday ) const override;
        void add_ingested_kcal( int kcal );
        void update_cardio_acc() override;
        void add_spent_calories( int cal ) override;
        void add_gained_calories( int cal ) override;
        int get_daily_calories( unsigned days_ago, std::string const &type ) const override;
        bool has_calorie_diary() const override {
            return true;
        }
        void log_activity_level( float level ) override;
        std::string total_daily_calories_string() const;
        //set 0-3 random hobbies, with 1 and 2 being twice as likely as 0 and 3
        std::set<character_id> get_followers() const;
        std::set<character_id> get_known_faction_representatives() const;

        int movecounter = 0;

        // bionic power in the last turn
        units::energy power_prev_turn = 0_kJ;
        // balance/net power generation/loss during the last turn
        units::energy power_balance = 0_kJ;

        vproto_id starting_vehicle = vproto_id::NULL_ID();
        std::vector<mtype_id> starting_pets;
        std::set<character_id> follower_ids;

        mutable bool aim_cache_dirty = true;
        // dirty the aim cache and record that the aim cone may have changed
        void mark_aim_cache_dirty() override;
        // changes each time mark_aim_cache_dirty runs
        uint64_t aim_generation() const {
            return aim_cache_generation;
        }

        const mood_face_id &character_mood_face( bool clear_cache = false ) const;
        void invalidate_mood_face_cache() const override {
            character_mood_face( true );
        }
        bool marks_monster_hit_by_player( const Character &observer ) const override;
        void on_monster_melee_outcome( const monster &attacker, const Character &observer, bool u_see_me, bool u_see_spot, bool u_see_target, bool missed, bool monster_missed, bool dealt_any, int total_dealt, const bodypart_id &bp_hit ) override;
        void on_grab_throw_pocket_spill( const monster &z ) override;

    private:
        uint64_t aim_cache_generation = 0;
        npc &get_shadow_npc();

        // The name used to generate save filenames for this avatar. Not serialized in json.
        std::string save_id;
        player_id local_player_id;

        std::unique_ptr<map_memory> player_map_memory;

        /**
        * Points of interest added by the player.
        */
        std::vector<point_of_interest> points_of_interest;

        point_of_interest active_point_of_interest;

        /**
        * diary to track player progression and to write the players story
        */
        std::unique_ptr <diary> a_diary;
        /**
         * The amount of calories spent and gained per day for the last 30 days.
         * the back is popped off and a new one added to the front at midnight each day
         */
        std::list<daily_calories> calorie_diary;

        // Snippets the player has seen
        std::set<snippet_id> snippets_read;


        monster_visible_info mon_visible;

        /**
         * The NPC that would control the avatar's character in the avatar's absence.
         * The Character data in this object is not relevant/used.
         */
        std::unique_ptr<npc> shadow_npc;

        // true when the space is still visible when aiming
        mutable cata::mdarray<bool, point_bub_ms> aim_cache;
};

avatar &get_avatar();
std::unique_ptr<talker> get_talker_for( avatar &me );
std::unique_ptr<talker> get_talker_for( avatar *me );

#endif // CATA_SRC_AVATAR_H
