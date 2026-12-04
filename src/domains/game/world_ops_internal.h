#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_WORLD_OPS_INTERNAL_H
#define CATA_SRC_DOMAINS_GAME_WORLD_OPS_INTERNAL_H

#include "domains/game/world_ops.h"
#include "game.h"

namespace ccb::domains::game
{

struct host_access {
    static bool load( ::game &h, const save_t &name ) {
        return h.load( name );
    }
    static bool save_factions_missions_npcs( ::game &h ) {
        return h.save_factions_missions_npcs();
    }
    static bool save_maps( ::game &h ) {
        return h.save_maps();
    }
    static bool save_achievements( ::game &h ) {
        return h.save_achievements();
    }
    static void move_save_to_graveyard( ::game &h ) {
        h.move_save_to_graveyard();
    }
    static void unload_npcs( ::game &h ) {
        h.unload_npcs();
    }
    static void reset_npc_dispositions( ::game &h ) {
        h.reset_npc_dispositions();
    }
    static void pickup( ::game &h ) {
        h.pickup();
    }
    static void death_screen( ::game &h ) {
        h.death_screen();
    }
    static void set_first_redraw_since_waiting_started( ::game &h, const bool val ) {
        h.first_redraw_since_waiting_started = val;
    }
};

namespace detail
{
::game &require_host( ccb::sim::WorldRuntime &wr );
const ::game &require_const_host( const ccb::sim::WorldRuntime &wr );
} // namespace detail

} // namespace ccb::domains::game

#endif // CATA_SRC_DOMAINS_GAME_WORLD_OPS_INTERNAL_H