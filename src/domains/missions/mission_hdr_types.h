#pragma once
#ifndef CATA_SRC_DOMAINS_MISSIONS_MISSION_HDR_TYPES_H
#define CATA_SRC_DOMAINS_MISSIONS_MISSION_HDR_TYPES_H

#include <optional>

#include "core/world_services_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"

class Character;
class mission;
class npc;
template<typename T> struct enum_traits;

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

#endif // CATA_SRC_DOMAINS_MISSIONS_MISSION_HDR_TYPES_H
