#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TYPES_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TYPES_H

// Extracted auxiliary types, constants, enums, and helpers from vehicle.h.

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/item_stack.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class item;
class map;
class npc;
class vehicle;
struct vehicle_part;
class vpart_variant;

void handbrake( map &here );

void practice_athletic_proficiency( Character &p );
void practice_pilot_proficiencies( Character &p, bool &boating );

struct vehicle_ui;

namespace vehicles
{
// ratio of constant rolling resistance to the part that varies with velocity
constexpr double rolling_constant_to_variable = 33.33;
constexpr float vmiph_per_tile = 400.0f;
// steering/turning increment
constexpr units::angle steer_increment = 15_degrees;
} // namespace vehicles

struct rider_data {
    Creature *psg = nullptr;
    int prt = -1;
    bool moved = false;
};
//collision factor for vehicle-vehicle collision; delta_v in mph
float get_collision_factor( float delta_v );

//How far to scatter parts from a vehicle when the part is destroyed (+/-)
constexpr int SCATTER_DISTANCE = 3;
//adjust this to balance collision damage
constexpr int k_mvel = 200;

enum class part_status_flag : int {
    any = 0,
    working = 1 << 0,
    available = 1 << 1,
    enabled = 1 << 2
};

template<>
struct enum_traits<part_status_flag> {
    static constexpr bool is_flag_enum = true;
};

enum veh_coll_type : int {
    veh_coll_nothing,  // 0 - nothing,
    veh_coll_body,     // 1 - monster/player/npc
    veh_coll_veh,      // 2 - vehicle
    veh_coll_bashable, // 3 - bashable
    veh_coll_other,    // 4 - other
    num_veh_coll_types
};

struct smart_controller_cache {
    time_point created = calendar::turn_zero;
    time_point gas_engine_last_turned_on = calendar::before_time_starts;
    bool gas_engine_shutdown_forbidden = false;
    int velocity = 0;
    int battery_percent = 0;
    units::power battery_net_charge_rate = 0_W;
    float load = 0.0f;
};

struct smart_controller_config {
    int battery_lo = 25;
    int battery_hi = 90;

    void deserialize( const JsonObject &data );
    void serialize( JsonOut &json ) const;
};

struct veh_collision {
    //int veh?
    int part  = 0;
    veh_coll_type type = veh_coll_nothing;
    // impulse
    int  imp = 0;
    //vehicle
    void *target  = nullptr;
    //vehicle partnum
    int target_part = 0;
    std::string target_name;

    veh_collision() = default;
};

struct vpart_edge_info {
    int forward;
    int back;
    int left;
    int right;
    bool left_edge = false;
    bool right_edge = false;
    vpart_edge_info() : forward( -1 ), back( -1 ), left( -1 ), right( -1 ) {}
    vpart_edge_info( int forward, int back, int left, int right, bool left_edge, bool right_edge ) :
        forward( forward ), back( back ), left( left ), right( right ), left_edge( left_edge ),
        right_edge( right_edge ) {}

    bool is_edge_mount() const {
        return left_edge || right_edge || left == -1 || right == -1;
    }
    bool is_left_edge() const {
        return left_edge || left == -1;
    }
};

class vehicle_stack : public item_stack
{
    private:
        vehicle &veh;
        vehicle_part &vp;
    public:
        vehicle_stack( vehicle &veh, vehicle_part &vp );
        item_stack::iterator erase( item_stack::const_iterator it ) override;
        void insert( map &here, const item &newitem ) override;
        int count_limit() const override;
        units::volume max_volume() const override;
        units::volume stored_volume() const override;
};

enum towing_point_side : int {
    TOW_FRONT,
    TOW_SIDE,
    TOW_BACK,
    NUM_TOW_TYPES
};

class towing_data
{
    private:
        vehicle *towing;
        vehicle *towed_by;
    public:
        explicit towing_data( vehicle *towed_veh = nullptr, vehicle *tower_veh = nullptr ) :
            towing( towed_veh ), towed_by( tower_veh ) {}
        vehicle *get_towed_by() const {
            return towed_by;
        }
        bool set_towing( vehicle *tower_veh, vehicle *towed_veh );
        vehicle *get_towed() const {
            return towing;
        }
        void clear_towing() {
            towing = nullptr;
            towed_by = nullptr;
        }
        towing_point_side tow_direction = NUM_TOW_TYPES;
        // temp variable used for saving/loading
        tripoint_bub_ms other_towing_point;
};

struct bounding_box {
    point_rel_ms p1;
    point_rel_ms p2;
};

int mps_to_vmiph( double mps );
double vmiph_to_mps( int vmiph );
int cmps_to_vmiph( int cmps );
int vmiph_to_cmps( int vmiph );
constexpr float accel_g = 9.81f;

enum class vp_flag : uint32_t {
    none = 0,
    passenger_flag = 1,
    animal_flag = 2,
    carried_flag = 4,
    carrying_flag = 8,
    tracked_flag = 16, //carried vehicle part with tracking enabled
    linked_flag = 32, //a cable is attached to this
    unsalvageable_flag = 64 //install components are unsalvageable
};

class turret_cpu
{
        friend vehicle_part;
    private:
        std::unique_ptr<npc> brain;
    public:
        turret_cpu() = default;
        turret_cpu( const turret_cpu & );
        turret_cpu( turret_cpu && ) noexcept;
        turret_cpu &operator=( const turret_cpu & );
        turret_cpu &operator=( turret_cpu && ) noexcept;
        ~turret_cpu();
};

// Per-pocket source binding from prepare_multimag_pockets, consumed by
// drain_back_multimag to bill the same vehicle store for one fire cycle.
struct multimag_pocket_state {
    enum class source_kind { BATTERY, TANK };
    int initial_qty = 0;
    source_kind kind = source_kind::BATTERY;
    int vpart_index = -1;
};

// Per-pocket readiness summary for aim UI display of a multimag turret.
// `effective_qty` is the count after prep would load vehicle-backed pockets;
// `local_qty` is what the gun already holds without any vehicle help.
struct multimag_display_pocket {
    std::string pocket_id;
    itype_id ammo_itype;
    int local_qty = 0;
    int effective_qty = 0;
    int per_use_qty = 0;
    bool vehicle_bound = false;
};

struct rackable_vehicle {
    std::string name;
    vehicle *veh;
    std::vector<int> racks;
};

struct unrackable_vehicle {
    std::string name;
    std::vector<int> racks;
    std::vector<int> parts;
};

/**
 * Struct used for storing labels
 * (easier to json opposed to a std::map<point_rel_ms, std::string>)
 */
struct label : public point_rel_ms {
    label() = default;
    explicit label( const point_rel_ms &p ) : point_rel_ms( p ) {}
    label( const point_rel_ms &p, std::string text ) : point_rel_ms( p ), text( std::move( text ) ) {}

    explicit label( const tripoint_rel_ms &p ) : point_rel_ms( p.xy() ), mount_level( p.z() ) {}
    label( const tripoint_rel_ms &p, std::string text ) :
        point_rel_ms( p.xy() ), text( std::move( text ) ), mount_level( p.z() ) {}

    std::string text;
    int mount_level = 0;

    bool operator<( const label &other ) const {
        return std::make_tuple( x(), y(), mount_level ) <
               std::make_tuple( other.x(), other.y(), other.mount_level );
    }

    void deserialize( const JsonObject &data );
    void serialize( JsonOut &json ) const;
};

enum class autodrive_result : int {
    // the driver successfully performed course correction or simply did nothing
    // in order to keep going forward
    ok,
    // something bad happened (navigation error, crash, loss of visibility, or just
    // couldn't find a way around obstacles) and autodrive cannot continue
    abort,
    // arrived at the destination
    finished
};

class vpart_display
{
    public:
        vpart_display();
        explicit vpart_display( const vehicle_part &vp );

        const vpart_id &id;
        const vpart_variant &variant;
        nc_color color = c_black;
        std::string carried_furn;
        char32_t symbol = ' '; // symbol in unicode
        int symbol_curses = ' '; // symbol converted to curses ACS encoding if needed
        bool is_broken = false;
        bool is_open = false;
        bool has_cargo = false;
        // @returns string for tileset: "vp_{id}_{variant}" or "vp_{id}" if variant is empty
        std::string get_tileset_id() const;
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_TYPES_H
