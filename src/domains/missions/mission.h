#pragma once
#ifndef CATA_SRC_MISSION_H
#define CATA_SRC_MISSION_H

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "core/world_services_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/npc/npc_favor.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class Character;
class Creature;
class JsonArray;
class JsonObject;
class JsonOut;
class item;
class mission;
class npc;
class overmapbuffer;
struct const_dialogue;
struct dialogue;
struct oter_type_t;
template<typename T> struct enum_traits;

namespace debug_menu
{
class mission_debug;
} // namespace debug_menu

enum mission_origin {
    ORIGIN_NULL = 0,
    ORIGIN_GAME_START, // Given when the game starts
    ORIGIN_OPENER_NPC, // NPC comes up to you when the game starts
    ORIGIN_ANY_NPC,    // Any NPC
    ORIGIN_SECONDARY,  // Given at the end of another mission
    ORIGIN_COMPUTER,   // Taken after reading investigation provoking entries in computer terminal
    NUM_ORIGIN
};

template<>
struct enum_traits<mission_origin> {
    static constexpr mission_origin last = mission_origin::NUM_ORIGIN;
};

enum mission_goal {
    MGOAL_NULL = 0,
    MGOAL_GO_TO,             // Reach a certain overmap tile
    MGOAL_GO_TO_TYPE,        // Instead of a point, go to an oter_type_id map tile like "hospital_entrance"
    MGOAL_FIND_ITEM,         // Find an item of a given type
    MGOAL_FIND_ANY_ITEM,     // Find an item tagged with this mission
    MGOAL_FIND_ITEM_GROUP,   // Find items that belong to a specific item group
    MGOAL_FIND_MONSTER,      // Find and retrieve a friendly monster
    MGOAL_FIND_NPC,          // Find a given NPC
    MGOAL_ASSASSINATE,       // Kill a given NPC
    MGOAL_KILL_MONSTER,      // Kill a particular hostile monster
    MGOAL_KILL_MONSTERS,     // Kill a number of particular hostile monsters
    MGOAL_KILL_MONSTER_TYPE, // Kill a number of a given monster type
    MGOAL_KILL_NEMESIS,      // Kill the nemesis monster from the "hunted" trait
    MGOAL_RECRUIT_NPC,       // Recruit a given NPC
    MGOAL_RECRUIT_NPC_CLASS, // Recruit an NPC class
    MGOAL_COMPUTER_TOGGLE,   // Activating the correct terminal will complete the mission
    MGOAL_KILL_MONSTER_SPEC, // Kill a number of monsters from a given species
    MGOAL_TALK_TO_NPC,       // Talk to a given NPC
    MGOAL_CONDITION,         // Satisfy the dynamically created condition and talk to the mission giver
    NUM_MGOAL
};

template<>
struct enum_traits<mission_goal> {
    static constexpr mission_goal last = mission_goal::NUM_MGOAL;
};

struct mission_place {
    // Return true if the place (global overmap terrain coordinate) is valid for starting a mission
    static bool never( const tripoint_abs_omt &, const ccb::sim::WorldRuntime * = nullptr ) {
        return false;
    }
    static bool always( const tripoint_abs_omt &, const ccb::sim::WorldRuntime * = nullptr ) {
        return true;
    }
    static bool near_town( const tripoint_abs_omt &, const ccb::sim::WorldRuntime *world = nullptr );
};

/* mission_start functions are first run when a mission is accepted; this
 * initializes the mission's key values, like the target and description.
 */
struct mission_start {
    static void standard( mission *, Character & );           // Standard for its goal type
    static void kill_nemesis( mission *,
                              Character & );       // Kill the nemesis spawned with the "hunted" trait
    static void place_npc_software( mission *, Character & ); // Put NPC-type-dependent software
    static void place_deposit_box( mission *,
                                   Character & );  // Place a safe deposit box in a nearby bank
    static void find_safety( mission *, Character & );        // Goal is set to non-spawn area
    static void place_book( mission *, Character & );         // Place a book to retrieve
    static void reveal_refugee_center( mission *, Character & ); // Find refugee center
};

// These functions are run when a mission ends
struct mission_end {
    // Nothing special happens
    static void standard( mission *, Character & ) {}
    // random valuable reward
};

struct mission_fail {
    // Nothing special happens
    static void standard( mission *, Character & ) {}
};

struct mission_target_params {
    str_or_var overmap_terrain;
    ot_match_type overmap_terrain_match_type = ot_match_type::type;
    mission *mission_pointer = nullptr;

    bool origin_u = true;
    std::optional<tripoint_rel_omt> offset;
    std::optional<str_or_var> replaceable_overmap_terrain;
    std::optional<str_or_var> overmap_special;
    std::optional<dbl_or_var> reveal_radius;
    std::optional<var_info> target_var;
    dbl_or_var min_distance;

    bool must_see = false;
    bool cant_see = false;
    bool random = false;
    bool create_if_necessary = true;
    dbl_or_var search_range;
    std::optional<dbl_or_var> z;
    npc *guy = nullptr;
};

namespace mission_util
{
tripoint_abs_omt random_house_in_closest_city();
tripoint_abs_omt random_house_in_closest_city( const Character &who );
bool reveal_road( const tripoint_abs_omt &source, const tripoint_abs_omt &dest,
                  overmapbuffer &omb );
tripoint_abs_omt reveal_om_ter( tripoint_abs_omt origin, const std::string &omter, int reveal_rad,
                                bool must_see,
                                int target_z = 0 );
tripoint_abs_omt target_om_ter( tripoint_abs_omt origin, const std::string &omter, int reveal_rad,
                                mission *miss,
                                bool must_see, int target_z = 0 );
tripoint_abs_omt target_om_ter_random(
    const std::string &omter, int reveal_rad, mission *miss, bool must_see, int range,
    tripoint_abs_omt loc = tripoint_abs_omt::invalid );
void set_reveal( const std::string &terrain,
                 std::vector<std::function<void( mission *, Character & )>> &funcs );
void set_reveal_any( const JsonArray &ja,
                     std::vector<std::function<void( mission *, Character & )>> &funcs );
mission_target_params parse_mission_om_target( const JsonObject &jo );
std::optional<tripoint_abs_omt> assign_mission_target( const mission_target_params
        &params, dialogue &d );
tripoint_abs_omt get_om_terrain_pos( const mission_target_params &params, dialogue &d );
void set_assign_om_target( const JsonObject &jo,
                           std::vector<std::function<void( mission *, Character & )>> &funcs );
bool set_update_mapgen( const JsonObject &jo,
                        std::vector<std::function<void( mission *, Character & )>> &funcs );
bool load_funcs( const JsonObject &jo,
                 std::vector<std::function<void( mission *, Character & )>> &funcs );
} // namespace mission_util

struct mission_type {
    public:
        // Matches it to a mission_type_id above
        mission_type_id id = mission_type_id( "MISSION_NULL" );
        std::vector<std::pair<mission_type_id, mod_id>> src;
    private:
        // The untranslated name of the mission
        translation name = to_translation( "Bugged mission type" );
    public:
        translation description;
        // The basic goal type
        mission_goal goal = mission_goal::MGOAL_NULL;
        // Difficulty; TODO: come up with a scale
        int difficulty = 0;
        // Value; determines rewards and such
        int value = 0;
        // When this mission will auto-fail, if ever. Can be pair of values or just one
        // If loaded as a pair, automatically calls rng(min, max) when evaluated, standard stuff
        duration_or_var deadline;
        // If true, the NPC will press this mission!
        bool urgent = false;
        // If the mission has generic rewards, so that the completion dialogue knows whether to offer them.
        bool has_generic_rewards = true;

        bool was_loaded = false;

        // A limited subset of the talk_effects on the mission
        talk_effect_fun_t::likely_rewards_t likely_rewards;

        // Points of origin
        std::vector<mission_origin> origins;
        itype_id item_id = itype_id::NULL_ID();
        item_group_id group_id = item_group_id::NULL_ID();
        itype_id container_id = itype_id::NULL_ID();
        bool remove_container = false;
        bool invisible_on_complete = false;
        itype_id empty_container = itype_id::NULL_ID();
        int item_count = 1;
        npc_class_id recruit_class = npc_class_id::NULL_ID();  // The type of NPC you are to recruit
        character_id target_npc_id;
        mtype_id monster_type = mtype_id::NULL_ID();
        species_id monster_species;
        int monster_kill_goal = -1;
        string_id<oter_type_t> target_id;
        mission_type_id follow_up = mission_type_id( "MISSION_NULL" );

        std::function<bool( const tripoint_abs_omt &, const ccb::sim::WorldRuntime * )> place =
            mission_place::always;
        std::function<void( mission *, Character & )> start = mission_start::standard;
        std::function<void( mission *, Character & )> end = mission_end::standard;
        std::function<void( mission *, Character & )> fail = mission_fail::standard;

        std::map<std::string, translation> dialogue;

        // A dynamic goal condition invoked by MGOAL_CONDITION.
        std::function<bool( const_dialogue const & )> goal_condition;

        mission_type() = default;

        mission create( ccb::sim::WorldRuntime &rt, const character_id &npc_id ) const;

        /**
         * Get the mission_type object of the given id. Returns null if the input is invalid!
         */
        static const mission_type *get( const mission_type_id &id );
        /**
         * Returns a random id of a mission type that can be started at the defined origin
         * around tripoint p, see @ref mission_start.
         * Returns @ref MISSION_NULL if no suitable type could be found.
         */
        static mission_type_id get_random_id( mission_origin origin, const tripoint_abs_omt &p,
                                              const ccb::sim::WorldRuntime *world = nullptr );
        /**
         * Get all mission types at once.
         */
        static const std::vector<mission_type> &get_all();

        bool test_goal_condition( struct dialogue &d ) const;

        static void reset();
        static void load_mission_type( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        static void check_consistency();

        bool parse_funcs( const JsonObject &jo, std::string_view src, std::string_view phase,
                          std::function<void( mission *, Character & )> &phase_func );
        bool load( const JsonObject &jo, std::string_view src );

        /**
         * Returns the translated name
         */
        std::string tname() const;
        void set_platform_name( const std::string &value );
        void set_platform_name( translation value );
};

class mission
{
    public:
        enum class mission_status : int {
            yet_to_start,
            in_progress,
            success,
            failure,
            num_mission_status
        };
    private:
        // So mission_type::create is simpler
        friend struct mission_type;
        // So it can initialize some properties
        friend struct mission_start;
        friend class debug_menu::mission_debug;
        friend class mission_store;

        const mission_type *type;
        mission_status status;
        bool failure_effects_pending = false;
        bool nemesis_respawn_pending = false;
        Character *assigned_character() const;
        void finish_failure( Character &who );
        // Cash/Favor value of completing this
        unsigned int value;
        // If there's a special reward for completing it
        npc_favor reward;
        // Unique ID number, used for referencing elsewhere
        int uid;
        // Marked on the player's map. (INT_MIN, INT_MIN) for none,
        // global overmap terrain coordinates.
        tripoint_abs_omt target;
        // Dimension the mission is specific to
        dimension_id dimension;
        // Item that needs to be found (or whatever)
        itype_id item_id;
        // The number of above items needed
        int item_count = 0;
        // Destination type to be reached
        string_id < oter_type_t > target_id;
        // The type of NPC you are to recruit
        npc_class_id recruit_class;
        // The ID of a specific NPC to interact with
        character_id target_npc_id;
        // Monster ID that are to be killed
        mtype_id monster_type;
        // Monster species that are to be killed
        species_id monster_species;
        // The number of monsters you need to kill
        int monster_kill_goal = 0;
        // The kill count you need to reach to complete mission
        int kill_count_to_reach = 0;
        // When this mission will auto-fail if not already completed/failed
        // Also overloaded to track when the mission was completed/loaded
        time_point deadline;
        // ID of a related npc
        character_id npc_id;
        // IDs of the protagonist/antagonist factions
        int good_fac_id = 0;
        int bad_fac_id = 0;
        // How much have we completed?
        int step = 0;
        // What mission do we get after this succeeds?
        mission_type_id follow_up;
        // The id of the player that has accepted this mission.
        character_id player_id;
        // Persistent Platform generic-reward claim state.  Core dialogue
        // reward UI retains its existing sequencing and does not use this.
        bool generic_reward_claimed_ = false;
        // Platform tokens bind to this instance generation in addition to uid.
        // This process-local token generation must be reissued, not deserialized.
        // NOLINTNEXTLINE(cata-serialize)
        std::size_t identity_generation_ = 0;
        ccb::sim::WorldBinding world_;
    public:

        std::string name() const;
        mission_type_id mission_id() const;
        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &jo );

        mission();
        /** Getters, they mostly return the member directly, mostly. */
        /*@{*/
        bool has_deadline() const;
        time_point get_deadline() const;
        std::string get_description() const;
        dimension_id get_dimension() const;
        bool has_target() const;
        const tripoint_abs_omt &get_target() const;
        const mission_type &get_type() const;
        bool has_follow_up() const;
        mission_type_id get_follow_up() const;
        int get_value() const;
        int get_id() const;
        const itype_id &get_item_id() const;
        character_id get_npc_id() const;
        const talk_effect_fun_t::likely_rewards_t &get_likely_rewards() const;
        bool has_generic_rewards() const;
        bool generic_reward_claimed() const noexcept;
        void commit_generic_reward_claim() noexcept;
        void register_kill_needed() {
            monster_kill_goal++;
        };
        /**
         * Whether the mission is assigned to a player character. If not, the mission is free and
         * can be assigned.
         */
        bool is_assigned() const;
        /**
         * To which player the mission is assigned. It returns the id (@ref player::getID) of the
         * player.
         */
        character_id get_assigned_player_id() const;
        /*@}*/

        /**
         * Simple setters, no checking if the values is performed. */
        /*@{*/
        void set_deadline( time_point new_deadline );
        void set_dimension( dimension_id dimension_prefix );
        void set_target( const tripoint_abs_omt &p );
        void set_target_npc_id( const character_id &npc_id );
        void set_assigned_player_id( const character_id &char_id );
        /*@}*/

        /** Assigns the mission to the player. */
        void assign( Character &u );

        /** Called when the mission has failed, calls the mission fail callback. */
        void fail();
        /** Explicit-player variant used by generation-safe Platform services. */
        void fail( Character &player_character );
        /** Handles mission completion tasks (remove given item, etc.). */
        void wrap_up();
        /** Explicit-player variant used by generation-safe Platform services. */
        void wrap_up( Character &player_character );
        /** Handles partial mission completion (kill complete, now report back!). */
        void step_complete( int step );
        /** Checks if the player has completed the matching mission and returns true if they have. */
        bool is_complete( const character_id &npc_id ) const;
        /** Explicit-player variant used by generation-safe Platform services. */
        bool is_complete( const character_id &npc_id, Character &player_character ) const;
        /** Checks if the player has failed the matching mission and returns true if they have. */
        bool has_failed() const;
        /** Whether completion effects have already committed. */
        bool has_succeeded() const;
        /** Checks if the mission is started, but not failed and not succeeded. */
        bool in_progress() const;
        /** Generation incremented whenever a native mission instance is inserted. */
        std::size_t identity_generation() const noexcept;
        /** Processes this mission. */
        void process();
        /** Called when the player talks with an NPC. May resolve mission goals, e.g. MGOAL_TALK_TO_NPC. */
        void on_talk_with_npc( const character_id &npc_id );

        // TODO: Give topics a string_id
        std::string dialogue_for_topic( const std::string &topic ) const;

        void bind_world( ccb::sim::WorldRuntime *world ) noexcept {
            world_.bind( world );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }

        static mission_status status_from_string( const std::string &s );
        static std::string status_to_string( mission_status st );
        static std::vector < int > to_uid_vector( const ccb::sim::WorldRuntime *world,
                const std::vector < mission * > &vec );

    private:

        void set_target_to_mission_giver();

        static void get_all_item_group_matches(
            std::vector < item * > &items,
            item_group_id &grp_type,
            std::map < itype_id, int > &matches,
            const itype_id &required_container,
            const itype_id &actual_container,
            bool &specific_container_required );

};

class mission_store
{
    public:
        void bind_world( ccb::sim::WorldRuntime *world ) noexcept {
            world_.bind( world );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }

        /**
         * Create a new mission of the given type and assign it to the given npc.
         * Returns the new mission.
         */
        mission *reserve_new( const mission_type_id &type, const character_id &npc_id );
        mission *reserve_random( mission_origin origin, const tripoint_abs_omt &p,
                                 const character_id &npc_id );
        /**
         * Returns the mission with the matching id (@ref uid). Returns NULL if no mission with that
         * id exists.
         */
        mission *find( int id, bool ok_missing = false );
        // Validate a legacy borrowed address before reading its uid/generation.
        mission *find_by_address( const mission *candidate ) {
            const auto address = mission_addresses.find( candidate );
            if( address == mission_addresses.end() ) {
                return nullptr;
            }
            mission *live = find( address->second, true );
            return live == candidate ? live : nullptr;
        }
        /**
         * Remove a reserved mission that has not been assigned.
         * Returns false when the mission is missing or already assigned.
         */
        bool remove_unassigned( int id ) {
            const auto iter = world_missions.find( id );
            if( iter == world_missions.end() ||
                iter->second.is_assigned() ) {
                return false;
            }
            mission_addresses.erase( &iter->second );
            world_missions.erase( iter );
            return true;
        }
        /**
         * Remove all active missions, used to cleanup on exit and before reloading a new game.
         */
        void clear_all() {
            mission_addresses.clear();
            world_missions.clear();
        }
        /**
         * Handles mission deadline processing.
         */
        void process_all();

        /**
         * various callbacks from events that may affect all missions
         */
        /*@{*/
        void on_creature_death( Creature &poor_dead_dude );
        // returns: whether any mission is transferred to fuser
        bool on_creature_fusion( Creature &fuser, Creature &fused );
        /*@}*/

        // Serializes and unserializes all missions
        void serialize_all( JsonOut &json ) const;
        void unserialize_all( const JsonArray &ja );
        /** Converts a vector mission ids to a vector of mission pointers. Invalid ids are skipped! */
        std::vector < mission * > to_ptr_vector( const std::vector < int > &vec,
                bool ok_missing = false ) {
            std::vector<mission *> result;
            for( const int &id : vec ) {
                mission *miss = find( id, ok_missing );
                if( miss != nullptr ) {
                    result.push_back( miss );
                }
            }
            return result;
        }
        std::vector < int > to_uid_vector( const std::vector < mission * > &vec ) {
            std::vector<int> result;
            result.reserve( vec.size() );
            for( const mission *miss : vec ) {
                if( const mission *live = find_by_address( miss ) ) {
                    result.push_back( live->uid );
                }
            }
            return result;
        }

        // For save/load
        std::vector < mission * > get_all_active() {
            std::vector<mission *> ret;
            ret.reserve( world_missions.size() );
            for( auto &pr : world_missions ) {
                ret.push_back( &pr.second );
            }
            return ret;
        }
        void remove_active_world_mission( mission &cur_mission ) {
            for( auto iter = world_missions.begin(); iter != world_missions.end(); iter++ ) {
                if( iter->second.get_id() == cur_mission.get_id() && iter->second.in_progress() ) {
                    mission_addresses.erase( &iter->second );
                    world_missions.erase( iter );
                    break;
                }
            }
        }
        void add_existing( const mission &m ) {
            mission &stored = world_missions[m.uid] = m;
            stored.bind_world( world() );
            stored.identity_generation_ = issue_mission_identity_generation();
            mission_addresses[&stored] = stored.uid;
        }
        void sync_replica( const mission &m ) {
            auto iter = world_missions.find( m.uid );
            if( iter == world_missions.end() ) {
                add_existing( m );
                return;
            }
            const std::size_t preserved_generation = iter->second.identity_generation_;
            iter->second = m;
            iter->second.bind_world( world() );
            iter->second.identity_generation_ = preserved_generation;
            mission_addresses[&iter->second] = iter->second.uid;
        }

    private:
        std::vector<std::pair<int, std::size_t>> snapshot_missions() const {
            std::vector<std::pair<int, std::size_t>> result;
            result.reserve( world_missions.size() );
            for( const auto &entry : world_missions ) {
                result.emplace_back( entry.first, entry.second.identity_generation() );
            }
            return result;
        }
        std::size_t issue_mission_identity_generation() {
            const std::size_t result = next_mission_identity_generation;
            ++next_mission_identity_generation;
            if( next_mission_identity_generation == 0 ) {
                next_mission_identity_generation = 1;
            }
            return result;
        }

        std::unordered_map<int, mission> world_missions;
        // Reverse index of the same registry, used to validate legacy borrowed pointers
        // without dereferencing freed storage or scanning every mission on each query.
        std::unordered_map<const mission *, int> mission_addresses;
        std::size_t next_mission_identity_generation = 1;
        ccb::sim::WorldBinding world_;
};

template < >
struct enum_traits < mission::mission_status > {
    static constexpr mission::mission_status last = mission::mission_status::num_mission_status;
};

#endif // CATA_SRC_MISSION_H
