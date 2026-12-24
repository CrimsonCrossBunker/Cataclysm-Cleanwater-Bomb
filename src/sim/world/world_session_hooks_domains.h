#pragma once
#ifndef CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_DOMAINS_H
#define CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_DOMAINS_H

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/vehicle_fwd.h"
#include "protocol/command.h"

class Character;
class craft_command;
class item_location;
class map;
class map_simulation_regions;
class npc;
class player_activity;
class scent_map;

struct appliance_conversion_selection;
struct ground_food_target;
struct grab_selection;
struct insert_selection;
struct item_move_selection;
struct martial_style_choice;
struct vehicle_control_selection;
struct vehicle_management_selection;

namespace Pickup
{
struct selection;
} // namespace Pickup

namespace item_repair
{
struct mending_selection;
struct repair_target;
} // namespace item_repair

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::sim::session
{

struct PlayerLight {
    protocol::world_coord position;
    float luminance = 0.0f;
};

struct PeekAuthorizationView {
    std::int64_t request = 0;
    protocol::world_coord origin;
    protocol::world_coord target;
    protocol::world_coord viewpoint;
    int z_range = 0;
    bool over_ledge = true;
    int direction = 0;
    bool standing = false;
};

struct ResidentRegionView {
    std::string player_id;
    map *terrain = nullptr;
    scent_map *scent = nullptr;
};

/**
 * L1 extension interface for domain/activity multiplayer session hooks.
 * Inherited by IMpSessionHooks; every method provides a safe headless
 * single-player default so test stubs of IMpSessionHooks stay compatible.
 */
class IMpDomainActionHooks
{
    public:
        virtual ~IMpDomainActionHooks() = default;

        // Domain/session mode, turn lifecycle, sync & query hooks
        virtual bool is_server_mode( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return false;
        }
        virtual bool is_mp_mode( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return false;
        }
        virtual bool is_session_active( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return false;
        }
        virtual bool is_client_waiting_for_ack( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return false;
        }
        virtual bool should_advance_calendar( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return true;
        }
        virtual void wait_for_client_action( WorldRuntime &rt ) const {
            static_cast<void>( rt );
        }
        virtual void notify_client_host_died( WorldRuntime &rt ) const {
            static_cast<void>( rt );
        }
        virtual std::string client_exit_reason( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return {};
        }
        virtual std::optional<std::string> client_item_use_progress(
            const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return std::nullopt;
        }
        virtual bool prepare_remote_character_turn( npc &actor ) const {
            static_cast<void>( actor );
            return false;
        }
        virtual void mp_tick_proxy_activity( npc &guy ) const {
            static_cast<void>( guy );
        }
        virtual void finish_remote_character_turn( npc &actor ) const {
            static_cast<void>( actor );
        }
        virtual bool is_player_proxy( const npc &actor ) const {
            static_cast<void>( actor );
            return false;
        }
        virtual void mp_cleanup_stale_npcs_after_load( WorldRuntime &rt ) const {
            static_cast<void>( rt );
        }
        virtual bool mp_save_remote_player( WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return true;
        }
        virtual std::string mp_game_report_section( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return {};
        }
        virtual std::string partner_identity_str(
            const WorldRuntime &rt, int actor_id ) const {
            static_cast<void>( rt );
            static_cast<void>( actor_id );
            return {};
        }
        virtual std::vector<PlayerLight> player_lights( const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return {};
        }
        virtual std::vector<std::reference_wrapper<map>> active_maps(
        const WorldRuntime &rt, map &primary ) const {
            static_cast<void>( rt );
            return { std::ref( primary ) };
        }
        virtual void with_simulation_regions(
            const WorldRuntime &rt, map &primary,
            const std::function<void( const map_simulation_regions * )> &visitor ) const {
            static_cast<void>( rt );
            static_cast<void>( primary );
            visitor( nullptr );
        }
        virtual void for_each_active_region(
            const WorldRuntime &rt,
            const std::function<void( const ResidentRegionView & )> &visitor ) const {
            static_cast<void>( rt );
            static_cast<void>( visitor );
        }

        virtual bool client_creature_throw( WorldRuntime &, const grab_selection & ) const {
            return false;
        }

        // Domain action, throw, activity-view, inventory & vehicle hooks
        virtual bool can_prepare_throw(
            Character &who, const item_location &source ) const {
            static_cast<void>( who );
            static_cast<void>( source );
            return false;
        }
        virtual bool throw_keeps_wielded(
            Character &who, const item_location &source ) const {
            static_cast<void>( who );
            static_cast<void>( source );
            return false;
        }
        virtual protocol::ThrowCmd make_throw_cmd(
            const Character &who, const item_location &source ) const {
            static_cast<void>( who );
            static_cast<void>( source );
            return {};
        }
        virtual std::optional<PeekAuthorizationView> client_peek_authorization(
            const WorldRuntime &rt ) const {
            static_cast<void>( rt );
            return std::nullopt;
        }
        virtual void client_request_throw(
            WorldRuntime &rt, const protocol::ThrowCmd &cmd ) const {
            static_cast<void>( rt );
            static_cast<void>( cmd );
        }
        virtual bool owns_inventory_activity( const Character &who ) const {
            static_cast<void>( who );
            return false;
        }
        virtual bool inventory_activity_view( const player_activity &activity ) const {
            static_cast<void>( activity );
            return false;
        }
        virtual void client_request_pickup(
            WorldRuntime &rt, const Pickup::selection &selection ) const {
            static_cast<void>( rt );
            static_cast<void>( selection );
        }
        virtual bool client_appliance_conversion(
            WorldRuntime &rt, const appliance_conversion_selection &choice ) const {
            static_cast<void>( rt );
            static_cast<void>( choice );
            return false;
        }
        virtual bool client_select_martial_style(
            WorldRuntime &rt, const martial_style_choice &choice ) const {
            static_cast<void>( rt );
            static_cast<void>( choice );
            return false;
        }
        virtual void client_start_consume(
            WorldRuntime &rt, const item_location &source,
            bool allow_consequences, bool allow_theft, bool reprompt ) const {
            static_cast<void>( rt );
            static_cast<void>( source );
            static_cast<void>( allow_consequences );
            static_cast<void>( allow_theft );
            static_cast<void>( reprompt );
        }
        virtual void client_start_consume_ground(
            WorldRuntime &rt, const ground_food_target &target,
            bool allow_consequences ) const {
            static_cast<void>( rt );
            static_cast<void>( target );
            static_cast<void>( allow_consequences );
        }
        virtual void client_start_craft(
            WorldRuntime &rt, const craft_command &command ) const {
            static_cast<void>( rt );
            static_cast<void>( command );
        }
        virtual void client_start_firstaid(
            WorldRuntime &rt, const item_location &source, Character &patient,
            const std::string &bodypart_id_str, bool allow_theft, bool reprompt ) const {
            static_cast<void>( rt );
            static_cast<void>( source );
            static_cast<void>( patient );
            static_cast<void>( bodypart_id_str );
            static_cast<void>( allow_theft );
            static_cast<void>( reprompt );
        }
        virtual void client_start_insert(
            WorldRuntime &rt, const insert_selection &selection ) const {
            static_cast<void>( rt );
            static_cast<void>( selection );
        }
        virtual void client_start_item_move(
            WorldRuntime &rt, const item_move_selection &selection ) const {
            static_cast<void>( rt );
            static_cast<void>( selection );
        }
        virtual void client_start_mending(
            WorldRuntime &rt, const item_location &target,
            const item_repair::mending_selection &selection ) const {
            static_cast<void>( rt );
            static_cast<void>( target );
            static_cast<void>( selection );
        }
        virtual bool client_start_selected_repair(
            WorldRuntime &rt, const item_location &tool, const std::string &method,
            const item_repair::repair_target &target ) const {
            static_cast<void>( rt );
            static_cast<void>( tool );
            static_cast<void>( method );
            static_cast<void>( target );
            return false;
        }
        virtual bool client_vehicle_control(
            WorldRuntime &rt, const vehicle_control_selection &choice ) const {
            static_cast<void>( rt );
            static_cast<void>( choice );
            return false;
        }
        virtual bool client_manage_vehicle(
            Character &who, map &here, vehicle &target,
            const vehicle_management_selection &choice,
            const vehicle_part *part ) const {
            static_cast<void>( who );
            static_cast<void>( here );
            static_cast<void>( target );
            static_cast<void>( choice );
            static_cast<void>( part );
            return false;
        }
};

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_WORLD_WORLD_SESSION_HOOKS_DOMAINS_H
