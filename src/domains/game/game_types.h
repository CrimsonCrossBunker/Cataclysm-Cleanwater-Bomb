#pragma once
#ifndef CATA_SRC_DOMAINS_GAME_GAME_TYPES_H
#define CATA_SRC_DOMAINS_GAME_GAME_TYPES_H

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"
#include "domains/game/view_action.h"

class Character;
class Creature;
class JsonObject;
class JsonValue;
class achievements_tracker;
class cata_path;
class event_bus;
class field_entry;
class input_context;
class inventory_selector_preset;
class item;
class item_location;
class kill_statistics;
class map;
class memorial_logger;
class monster;
class npc;
class npc_lifetime_registry;
class npc_template;
class overmap;
class player_control;
class player_control_registry;
class power_network_manager;
class render_backend;
class save_t;
class spell_events;
class stats_tracker;
class ui_adaptor;
class vehicle;
enum action_id : int;
struct game_frontend_windows;
struct game_tile_info_ui;
struct mtype;
struct vertical_move_choices;
struct visibility_variables;
struct walk_move_choices;
struct weather_printable;
template <typename Tripoint> class tripoint_range;

namespace cata_mp
{
struct world_session;
} // namespace cata_mp

namespace ccb::sim
{
class WorldRuntime;
struct SimWorld;
} // namespace ccb::sim

enum quit_status {
    QUIT_NO = 0,    // Still playing
    QUIT_SUICIDE,   // Quit with 'Q'
    QUIT_SAVED,     // Saved and quit
    QUIT_NOSAVED,   // Quit without saving
    QUIT_DIED,      // Actual death
    QUIT_WATCH,     // Died, and watching aftermath
};

enum safe_mode_type {
    SAFE_MODE_OFF = 0, // Moving always allowed
    SAFE_MODE_ON = 1, // Moving allowed, but if a new monsters spawns, go to SAFE_MODE_STOP
    SAFE_MODE_STOP = 2, // New monsters spotted, no movement allowed
};

using item_filter = std::function<bool ( const item & )>;
using item_location_filter = std::function<bool ( const item_location & )>;

enum peek_act : int {
    PA_BLIND_THROW,
    PA_BLIND_THROW_WIELDED,
    PA_MOVE,
    // obvious future additional value is PA_BLIND_FIRE
};

struct look_around_result {
    std::optional<tripoint_bub_ms> position;
    std::optional<point> subtile;
    std::optional<peek_act> peek_action;
    std::optional<view_action> selection;
};

struct look_around_params {
    const bool show_window;
    tripoint_bub_ms &center;
    const tripoint_bub_ms &start_point;
    bool has_first_point;
    bool select_zone;
    bool peeking;
    bool change_lv;
};

struct pulp_data {
    int mess_radius = 1;
    float nominal_pulp_power = 0.0f;
    float pulp_power = 0.0f;
    float pulp_effort = 0.0f;
    int time_to_pulp = 0;
    std::optional<proficiency_id> unknown_prof;
    bool can_pry_armor = false;
    bool can_cut_precisely = false;
    bool stomps_only = false;
    bool weapon_only = false;
    bool used_pry = false;
    bool couldnt_use_pry = false;
    std::string bash_tool;
    std::string cut_tool;
    std::string pry_tool;
};

class game_draw_callback_t
{
    public:
        explicit game_draw_callback_t( const std::function<void()> &cb );
        ~game_draw_callback_t();
        void operator()();
        void set_added( bool v ) noexcept {
            added = v;
        }
    private:
        std::function<void()> cb;
        bool added = false;
};

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class game_debug_hour_timer
{
    public:
        using IRLTimeMs = std::chrono::time_point<std::chrono::steady_clock, std::chrono::milliseconds>;
        void toggle( const ccb::sim::WorldRuntime *rt = nullptr );
        void print_time( const ccb::sim::WorldRuntime *rt );
    private:
        bool enabled = false;
        std::optional<IRLTimeMs> start_time = std::nullopt;
};

enum class game_climb_maneuver {
    down,
    up,
    over_obstacle,
};

template<typename T>
class game_non_dead_range
{
    public:
        std::vector<weak_ptr_fast<T>> items;

        class iterator
        {
            private:
                bool valid();
            public:
                std::vector<weak_ptr_fast<T>> &items;
                typename std::vector<weak_ptr_fast<T>>::iterator iter;
                shared_ptr_fast<T> current;

                iterator( std::vector<weak_ptr_fast<T>> &i,
                          const typename std::vector<weak_ptr_fast<T>>::iterator t ) : items( i ), iter( t ) {
                    while( iter != items.end() && !valid() ) {
                        ++iter;
                    }
                }
                iterator( const iterator & ) = default;
                iterator &operator=( const iterator & ) = default;

                bool operator==( const iterator &rhs ) const {
                    return iter == rhs.iter;
                }
                bool operator!=( const iterator &rhs ) const {
                    return !operator==( rhs );
                }
                iterator &operator++() {
                    do {
                        ++iter;
                    } while( iter != items.end() && !valid() );
                    return *this;
                }
                T &operator*() const {
                    return *current;
                }
        };
        iterator begin() {
            return iterator( items, items.begin() );
        }
        iterator end() {
            return iterator( items, items.end() );
        }
        void push_back( T &new_item ) {
            items.push_back( new_item );
        }
};

class game_monster_range : public game_non_dead_range<monster>
{
    public:
        explicit game_monster_range( ccb::sim::WorldRuntime &wr );
};

class game_npc_range : public game_non_dead_range<npc>
{
    public:
        explicit game_npc_range( ccb::sim::WorldRuntime &wr );
};

class game_creature_range : public game_non_dead_range<Creature>
{
    private:
        shared_ptr_fast<Character> u;

    public:
        explicit game_creature_range( ccb::sim::WorldRuntime &wr );
};

#endif // CATA_SRC_DOMAINS_GAME_GAME_TYPES_H
