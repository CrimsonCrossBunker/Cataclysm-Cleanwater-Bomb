#pragma once
#ifndef CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_SYSTEM_H
#define CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_SYSTEM_H

#include <string>

#include "domains/systems/coordinates.h"
#include "domains/creatures/monster_movement_plan.h"
#include "protocol/command.h"

class Character;
class Creature;
class creature_tracker;
class map;
class monster;
class npc;
struct vertical_move_choices;
struct walk_move_choices;

namespace ccb::sim
{
class WorldMutationLog;
} // namespace ccb::sim

namespace ccb::domains::vehicles::subtile
{
struct subtile_step_plan;
} // namespace ccb::domains::vehicles::subtile

namespace ccb::domains::movement
{

enum class monster_door_probe {
    none,
    opened,
    unlocked
};

class MovementSystem
{
    public:
        protocol::CommandResult execute( const protocol::WorldCommand &cmd, Character &actor,
                                         map &here,
                                         ccb::sim::WorldMutationLog *log = nullptr ) const;

        bool execute_walk(
            Character &who, const tripoint_bub_ms &dest_loc, bool via_ramp,
            bool furniture_move, const walk_move_choices *choices,
            ccb::sim::WorldMutationLog *log = nullptr, bool climb_slope = false,
            const ccb::domains::vehicles::subtile::subtile_step_plan *subtile_plan =
                nullptr ) const;

        void execute_vertical( Character &who, int movez, bool force, bool peeking,
                               const vertical_move_choices *choices,
                               ccb::sim::WorldMutationLog *log = nullptr ) const;

        bool execute_avatar_step( Character &you, map &m, const tripoint_rel_ms &d,
                                  const walk_move_choices *choices,
                                  ccb::sim::WorldMutationLog *log = nullptr ) const;

        monster_door_probe probe_monster_door( monster &mon, map &here,
                                               const tripoint_bub_ms &candidate ) const;

        monster_movement_result execute_monster_step( monster &mon, map &here,
                const tripoint_abs_ms &next_step, const tripoint_bub_ms &destination,
                bool pacified, bool can_open_doors, const tripoint_abs_ms &drag_to,
                Character *dragged_foe = nullptr,
                ccb::sim::WorldMutationLog *log = nullptr ) const;

        bool execute_npc_step( npc &who, map &here, const tripoint_bub_ms &p,
                               const tripoint_bub_ms &dest_pos, bool no_bashing,
                               bool &out_aborted,
                               ccb::sim::WorldMutationLog *log = nullptr ) const;

        bool try_displace_friendly_npc( Character &who, creature_tracker &creatures,
                                        map &here, const tripoint_bub_ms &stairs,
                                        std::string &out_crit_name,
                                        bool &out_player_displace ) const;
};

const MovementSystem &default_movement_system();

bool confirm_water_affect_items_for( Character &you );

namespace detail
{
void record_move_mutation( ccb::sim::WorldMutationLog *log, const Character &actor,
                           const tripoint_abs_ms &old_abs, const tripoint_abs_ms &new_abs );
} // namespace detail

} // namespace ccb::domains::movement

#endif // CATA_SRC_DOMAINS_MOVEMENT_MOVEMENT_SYSTEM_H
