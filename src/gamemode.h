#pragma once
#ifndef CATA_SRC_GAMEMODE_H
#define CATA_SRC_GAMEMODE_H

#include <string>
#include <memory>

#include "core/world_services_fwd.h"
#include "enums.h"

enum action_id : int;
struct special_game;

std::string special_game_name( special_game_type id );
std::unique_ptr<special_game> get_special_game( special_game_type id,
        ccb::sim::WorldRuntime *world );
std::unique_ptr<special_game> get_special_game( special_game_type id );

struct special_game {
    special_game() = default;
    explicit special_game( ccb::sim::WorldRuntime *world ) noexcept : world_( world ) {}
    virtual ~special_game() = default;
    void bind_world( ccb::sim::WorldRuntime *world ) noexcept {
        world_.bind( world );
    }
    ccb::sim::WorldRuntime *world() const noexcept {
        return world_.get();
    }
    virtual special_game_type id() {
        return special_game_type::NONE;
    }
    // Run when the game begins
    virtual bool init( ccb::sim::WorldRuntime *rt ) {
        bind_world( rt );
        return true;
    }
    virtual bool init() {
        return true;
    }
    // Run every turn--before any player actions
    virtual void per_turn( ccb::sim::WorldRuntime *rt ) {
        bind_world( rt );
    }
    virtual void per_turn() { }
    // Run after a keypress, but before the game handles the action
    // It may modify the action, e.g. to cancel it
    virtual void pre_action( action_id &act, ccb::sim::WorldRuntime *rt ) {
        bind_world( rt );
        pre_action( act );
    }
    virtual void pre_action( action_id & ) { }
    // Run after the game handles the action
    virtual void post_action( action_id act, ccb::sim::WorldRuntime *rt ) {
        bind_world( rt );
        post_action( act );
    }
    virtual void post_action( action_id ) { }
    // Run when the player dies (or the game otherwise ends)
    virtual void game_over( ccb::sim::WorldRuntime *rt ) {
        bind_world( rt );
        game_over();
    }
    virtual void game_over() { }

  private:
    ccb::sim::WorldBinding world_;
};

#endif // CATA_SRC_GAMEMODE_H
