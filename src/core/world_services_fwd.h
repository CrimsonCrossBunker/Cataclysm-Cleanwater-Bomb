#pragma once
#ifndef CATA_SRC_CORE_WORLD_SERVICES_FWD_H
#define CATA_SRC_CORE_WORLD_SERVICES_FWD_H

class achievements_tracker;
class avatar;
class Character;
class creature_tracker;
class current_map;
class event_bus;
class faction_manager;
class game;
class global_variables;
class Item_factory;
class item_wakeup_manager;
class kill_tracker;
class map;
class map_simulation_regions;
class mapbuffer;
class memorial_logger;
class mission_store;
class MonsterGenerator;
class npc_lifetime_registry;
class options_manager;
class overmapbuffer;
class player_control_registry;
class power_network_manager;
class recipe_dictionary;
class scenario;
class scent_map;
class spell_events;
class stats_tracker;
class timed_event_manager;
class viewer;
class weather_manager;
class worldfactory;
class zone_manager;
struct WORLD;

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim::scripting
{
class IDomainScriptPort;
} // namespace ccb::sim::scripting

namespace ccb::sim
{

class IWorldSimOps;
class WorldRuntime;

/**
 * Non-owning binding to an owning WorldRuntime instance.
 * Preserves an existing binding when assigned from a fresh unbound temporary
 * (e.g. `get_map() = map();` or `get_avatar() = avatar();`), while explicit
 * `bind(w)` always replaces the stored pointer.
 */
class WorldBinding
{
    public:
        constexpr WorldBinding() noexcept = default;
        constexpr explicit WorldBinding( WorldRuntime *world ) noexcept : world_( world ) {}
        constexpr WorldBinding( const WorldBinding & ) noexcept = default;
        constexpr WorldBinding( WorldBinding && ) noexcept = default;

        constexpr WorldBinding &operator=( const WorldBinding &rhs ) noexcept {
            if( rhs.world_ != nullptr ) {
                world_ = rhs.world_;
            }
            return *this;
        }
        constexpr WorldBinding &operator=( WorldBinding &&rhs ) noexcept {
            if( rhs.world_ != nullptr ) {
                world_ = rhs.world_;
            }
            return *this;
        }

        constexpr void bind( WorldRuntime *world ) noexcept {
            world_ = world;
        }
        constexpr WorldRuntime *get() const noexcept {
            return world_;
        }
        constexpr WorldRuntime *operator->() const noexcept {
            return world_;
        }
        constexpr explicit operator bool() const noexcept {
            return world_ != nullptr;
        }

    private:
        WorldRuntime *world_ = nullptr;
};

} // namespace ccb::sim

#endif // CATA_SRC_CORE_WORLD_SERVICES_FWD_H
