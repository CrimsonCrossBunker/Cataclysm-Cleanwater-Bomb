#pragma once
#ifndef CATA_SRC_PLAYER_CONTROL_H
#define CATA_SRC_PLAYER_CONTROL_H

#include <cstdint>
#include <memory>

#include "core/world_services_fwd.h"
#include "domains/character/player_identity.h"
#include "sim/control/player_control_modes.h"

class Character;
class Creature;
class player_control_registry;
struct player_control_state;

enum class player_control_kind {
    native,
    // Existing network proxies keep their current activity/clock path until
    // authoritative command dispatch replaces that compatibility boundary.
    legacy_proxy
};

// Observes one assignment without retaining the actor or controller. A
// reference cannot be resolved against another world or a later assignment.
class player_control_reference
{
    public:
        Character *resolve( const player_control_registry &world ) const;
    private:
        friend class player_control_registry;
        std::weak_ptr<player_control_state> state_;
};

// Simulation-thread owner of one player/actor assignment. Moving transfers
// ownership; destruction/reset releases it. Never a network credential.
class player_control
{
    public:
        player_control() = default;
        ~player_control();
        player_control( const player_control & ) = delete;
        player_control &operator=( const player_control & ) = delete;
        player_control( player_control && ) noexcept;
        player_control &operator=( player_control && ) noexcept;
        // Exact retained actor, including death while a final save is pending.
        Character *get() const;
        player_id player() const;
        // Native body/effect phases, driven by this assignment. Does not run
        // input or NPC AI, and rejects revoked world/actor assignments.
        void update_body();
        void process_turn();
        void reset();
    private:
        friend class player_control_registry;
        std::shared_ptr<player_control_state> state_;
};

// One table per world, shared by local and remote controllers. Claiming is an
// explicit owner-thread operation after admission, not authorization by ID.
// At most one live assignment may own a player or a native character ID.
// NPC load/unload validity remains the native lifetime registry's concern.
class player_control_registry
{
    public:
        player_control_registry();
        ~player_control_registry();
        player_control_registry( const player_control_registry & ) = delete;
        player_control_registry &operator=( const player_control_registry & ) = delete;
        player_control claim( const player_id &player, Character &actor,
                              player_control_kind kind = player_control_kind::native );
        player_control_reference find( const player_id &player ) const;
        bool is_claimed( const Character &actor ) const;
        bool controlled( const Character &actor ) const;
        bool controlled( const Creature &actor ) const;
        bool is_reserved( const player_id &player ) const;
        // Native simulation phases for an exact, living assigned actor. False
        // means no phase ran; a copied character ID never authorizes dispatch.
        // The simulation owns phase order and calls each phase once per step.
        bool update_body( Character &actor );
        bool process_turn( Character &actor );
        void reset();

        ccb::sim::player_control_modes &modes() noexcept;
        const ccb::sim::player_control_modes &modes() const noexcept;

        void bind_primary_actor( ccb::protocol::actor_handle primary );
        ccb::protocol::actor_handle primary_actor() const noexcept;
        ccb::protocol::controller_mode mode() const noexcept;
        ccb::protocol::actor_handle attached_actor() const noexcept;
        ccb::protocol::world_coord observer_position() const noexcept;
        int effective_view_radius() const noexcept;
        std::uint64_t last_sequence() const noexcept;
        static constexpr bool has_zeus_privilege(
            const ccb::protocol::command_authority auth ) noexcept {
            return ccb::sim::player_control_modes::has_zeus_privilege( auth );
        }
        ccb::core::status apply_control( const ccb::protocol::control_command_envelope &cmd );
        ccb::core::status apply_control( const ccb::protocol::control_command_envelope &cmd,
                                         const ccb::sim::sim_world_iface &world );
        ccb::core::status restore_primary( std::uint64_t seq, ccb::protocol::command_authority auth,
                                           const ccb::sim::sim_world_iface &world );
        ccb::protocol::world_coord effective_view_center( const ccb::sim::sim_world_iface &world ) const;
        ccb::sim::prompt_queue &prompts() noexcept;
        const ccb::sim::prompt_queue &prompts() const noexcept;

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
    private:
        friend class player_control_reference;
        friend struct player_control_state;
        static bool observes_assignment( const Character &actor, const player_control_state *state );
        struct impl;
        std::unique_ptr<impl> impl_;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_PLAYER_CONTROL_H
