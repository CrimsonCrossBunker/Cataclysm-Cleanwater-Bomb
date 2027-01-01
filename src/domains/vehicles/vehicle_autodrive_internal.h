#pragma once
#ifndef CATA_SRC_VEHICLE_AUTODRIVE_INTERNAL_H
#define CATA_SRC_VEHICLE_AUTODRIVE_INTERNAL_H

#include <array> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <queue> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/map/cuboid_rectangle.h" // IWYU pragma: export
#include "domains/systems/hash_utils.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/systems/mdarray.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/map/tileray.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/vehicles/vehicle_kinematics.h" // IWYU pragma: export

namespace vehicle_autodrive_detail
{

inline constexpr int OMT_SIZE = coords::map_squares_per( coords::omt );
inline constexpr int NAV_MAP_NUM_OMT = 2;
inline constexpr int NAV_MAP_SIZE_X = NAV_MAP_NUM_OMT * OMT_SIZE;
inline constexpr int NAV_MAP_SIZE_Y = OMT_SIZE + OMT_SIZE / 2;
inline constexpr int NAV_BACK_MARGIN = 8;
inline constexpr int NAV_VIEW_PADDING = OMT_SIZE;
inline constexpr int NAV_VIEW_SIZE_X = NAV_MAP_SIZE_X + 2 * NAV_VIEW_PADDING;
inline constexpr int NAV_VIEW_SIZE_Y = NAV_MAP_SIZE_Y + 2 * NAV_VIEW_PADDING;
inline constexpr int TURNING_INCREMENT = 15;
inline constexpr int NUM_ORIENTATIONS = 360 / TURNING_INCREMENT;
// min and max speed in tiles/s (1 tile/s = 4 mph ~= 6.44 km/h)
inline constexpr int MIN_SPEED_TPS = 1;
inline constexpr int BASE_CAUTIOUS_SPEED_TPS = 3;
inline constexpr int MAX_MANEUVER_SPEED_TPS = 8;
inline constexpr int MAX_CRUISE_SPEED_TPS = 18;
// 16 tiles/s is roughly 55 knots, helicopter efficiency is greatest around 50-70 knots.
inline constexpr int MAX_AIR_SPEED_TPS = 16;
inline constexpr int VMIPH_PER_TPS = static_cast<int>( vehicles::vmiph_per_tile );

/**
 * Data type representing a vehicle orientation, which corresponds to an angle that is
 * a multiple of TURNING_INCREMENT degrees, measured from the x axis.
 * Range: [0, NUM_ORIENTATIONS)
 */
enum class orientation : int8_t {
    d0 = 0,
};

/*
 * Rotation amount which is a multiple of 90 degrees.
 */
enum class quad_rotation : int {
    d0 = 0, d90, d180, d270,
};

/**
 * Data type representing the convex hull of a vehicle under a particular rotation.
 */
struct vehicle_profile {
    tileray tdir;
    // Points occupied by the convex hull of the vehicle. Coordinates relative to pivot.
    std::vector<point_rel_ms> occupied_zone;
    // Points to check for collision when moving one step in this direction.
    // Coordinates relative to pivot.
    std::vector<point_rel_ms> collision_points;
};

/**
 * Data type describing how what driving actions to perform at a given location
 * in order to follow the current path to destination.
 */
struct navigation_step {
    tripoint_abs_ms pos;
    orientation steering_dir;
    int target_speed_tps;
};

/**
 * The address of a navigation node, i.e. a position and orientation on the nav map.
 */
// NOLINTNEXTLINE(cata-xy)
struct node_address {
    int16_t x;
    int16_t y;
    orientation facing_dir;
    bool operator== ( const node_address &other ) const {
        return x == other.x && y == other.y && facing_dir == other.facing_dir;
    }
    point get_point() const {
        return {x, y};
    }
};

struct node_address_hasher {
    std::size_t operator()( const node_address &addr ) const {
        std::uint64_t val = addr.x;
        val = ( val << 16 ) + addr.y;
        val = ( val << 16 ) + static_cast<int>( addr.facing_dir );
        return cata::hash64( val );
    }
};

/*
 * A node address annotated with its heuristic score, an approximation of how
 * much it would cost to reach the goal from this node.
 */
struct scored_address {
    struct node_address addr;
    int32_t score;
    int32_t g_cost = 0;
    bool operator> ( const scored_address &other ) const {
        return score > other.score;
    }
};

/*
 * Data structure representing a navigation node that is known to be reachable. Contains
 * information about the path to get there and enough information about the state of
 * the vehicle and driver to predict which nodes can be reached on the next turn.
 */
struct navigation_node {
    node_address prev;
    int16_t cost;
    int16_t tileray_steps;
    int16_t speed;
    int8_t target_speed_tps;
    int8_t last_steer;
    bool is_goal;
};

/*
 * Data type describing a point transformation via translation and rotation.
 */
struct coord_transformation {
    point pre_offset;
    quad_rotation rotation;
    point post_offset;

    point transform( const point &p ) const;
    tripoint transform( const point &p, int z ) const;
    orientation transform( orientation dir ) const;
    node_address transform( const point &p, orientation dir ) const;
    coord_transformation inverse() const;
};

/*
 * Collection of points for which there is still some check left to do, and a list of points
 * that have already been visited. Used for remembering which points are up/down ramps when
 * evaluating obstacles. Ramps will lead to obstacle-detection on another z-level
 */
struct point_queue {
    std::queue<tripoint_bub_ms> to_check;
    std::unordered_set<tripoint_bub_ms> visited;
    void enqueue( const tripoint_bub_ms &p ) {
        if( visited.find( p ) == visited.end() ) {
            to_check.push( p );
        }
    }
};

/**
 * Data structure that caches all the data needed in order to navigate from one
 * OMT to the next OMT along the path to destination. Main components:
 * - the view map (precomputed obstacle positions)
 * - the nav map (valid positions and orientations where the vehicle pivot may be placed)
 * - the navigation path found by A* search
 */
struct auto_navigation_data {
    tripoint_abs_omt current_omt;
    tripoint_abs_omt next_omt;
    tripoint_abs_omt next_next_omt;

    // boundaries of the view map
    half_open_rectangle<point> view_bounds;
    // boundaries of the nav map
    half_open_rectangle<point> nav_bounds;
    // boundaries of the next omt in nav map coords
    half_open_rectangle<point> next_omt_bounds;
    // transformation from nav map to game map coords
    coord_transformation nav_to_map;
    // transformation from view map to game map coords
    coord_transformation view_to_map;
    // transformation from nav map to view map coords
    coord_transformation nav_to_view;

    bool land_ok;
    bool water_ok;
    bool air_ok;
    bool is_flying;
    // dynamic maneuvering speed cap and open-road cruise speed cap, in tiles/s
    int base_cautious_speed_tps = BASE_CAUTIOUS_SPEED_TPS;
    int max_cautious_speed_tps;
    // the maximum speed to consider driving at on open/gentle roads, in tiles/s
    int max_greedy_speed_tps;
    float effective_driver_skill = 0.0f;
    float vehicle_agility = 0.5f;
    int recovery_clear_turns = 0;
    bool need_dynamic_replan = false;
    bool right_lane_bias = false;
    bool corridor_anchored = false;
    bool has_turn_goal = false;
    quad_rotation goal_rot = quad_rotation::d0;
    // max acceleration
    std::vector<int> acceleration;
    // max amount of steering actions per turn (1..3)
    int max_steer;

    std::array<vehicle_profile, NUM_ORIENTATIONS> profiles;
    // known obstacles on the view map (static + dynamic combined)
    cata::mdarray<bool, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> is_obstacle;
    // static terrain/wreck obstacles (for separating dynamic creatures)
    cata::mdarray<bool, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> is_static_obstacle;
    // visible living creatures requiring wider berth and dynamic replanning
    cata::mdarray<bool, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> is_dynamic_hazard;
    // soft clearance cost around wrecks, walls, and living creatures
    cata::mdarray<uint8_t, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> clearance_penalty;
    // true where terrain is paved/hard road surface (kept on slanted/curved roads)
    cata::mdarray<bool, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> is_paved_surface;
    bool has_paved_road_corridor = false;
    int road_center_y = OMT_SIZE / 2;
    // z-level of where the ground is per point on the view map
    // Almost always same as the OMT's z, but might differ per mapsquare if we are driving up or down ramps
    cata::mdarray<int, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y> ground_z;
    // where on the nav map the vehicle pivot may be placed
    std::array<cata::mdarray<bool, point, NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y>, NUM_ORIENTATIONS>
    valid_positions;
    // node addresses that are valid end positions
    std::unordered_set<node_address, node_address_hasher> goal_zone;
    // the middle of the goal zone, in nav map coords
    std::array<point, NAV_MAP_NUM_OMT> goal_points;

    // computed path to next OMT
    std::vector<navigation_step> path;

    void clear() {
        current_omt = { 0, 0, -100 };
        path.clear();
    }
    vehicle_profile &profile( orientation dir ) {
        return profiles.at( static_cast<int>( dir ) );
    }
    const vehicle_profile &profile( orientation dir ) const {
        return profiles.at( static_cast<int>( dir ) );
    }
    bool &valid_position( orientation dir, point p ) {
        return valid_positions[static_cast<int>( dir )][p.x][p.y];
    }
    bool valid_position( orientation dir, point p ) const {
        return valid_positions[static_cast<int>( dir )][p.x][p.y];
    }
    bool valid_position( const node_address &addr ) const {
        return valid_position( addr.facing_dir, point( addr.x, addr.y ) );
    }
    // transforms a point from map coords into view map coords
    point to_view( const tripoint_abs_ms &p ) const {
        return view_to_map.inverse().transform( p.raw().xy() );
    }
    // transforms a point from map bub coords into view map coords
    point to_view( const map &here, const tripoint_bub_ms &p ) const {
        return to_view( here.get_abs( p ) );
    }
    // returns `p` adjusted so that the z-level is placed on the ground
    tripoint_bub_ms adjust_z( map &here, const tripoint_bub_ms &p ) const;
    tripoint_abs_ms adjust_z( const tripoint_abs_ms &p ) const;
};

enum class collision_check_result : int {
    ok,
    no_visibility,
    close_obstacle,
    slow_down
};

bool air_autodrive_allows( map &here, const tripoint_bub_ms &pt );
const std::array<orientation, NUM_ORIENTATIONS> &all_orientations();
orientation normalize_orientation( int steering_turns );
orientation to_orientation( units::angle angle );
std::string to_string( orientation dir );
orientation operator-( const orientation &dir );
orientation operator+( const orientation &dir1, const orientation &dir2 );
orientation operator-( const orientation &dir1, const orientation &dir2 );
orientation operator+( const orientation &dir, int steering_turns );
quad_rotation operator-( const quad_rotation &rot );
quad_rotation operator+( const quad_rotation &rot1, const quad_rotation &rot2 );
quad_rotation operator-( const quad_rotation &rot1, const quad_rotation &rot2 );
orientation operator+( const orientation &dir, const quad_rotation &rot );
orientation &operator+=( orientation &dir, const quad_rotation &rot );
units::angle to_angle( const orientation &dir );
int orientation_diff( const orientation &dir1, const orientation &dir2 );
quad_rotation to_quad_rotation( const point &pt );
node_address make_node_address( point pos, orientation dir );
orientation approx_orientation( int dx, int dy );
point rotate( point p, quad_rotation rotation );
int signum( int val );
navigation_node make_start_node( const node_address &start, const vehicle &driven_veh );
std::vector<point_rel_ms> collect_subtile_hull_tiles( const vehicle &veh,
        const point_rel_ms &pivot, const units::angle &dir );
point_rel_ms compute_subtile_turn_shift( const vehicle &veh, map &here,
        orientation turn_dir, point_rel_ms &out_next_pivot );
int choose_safe_lane_target_y( const std::vector<int> &ys, int mid_y, bool right_lane_bias );
struct nav_frame_decision {
    point fwd;
    quad_rotation goal_rot = quad_rotation::d0;
    bool has_turn_goal = false;
};

nav_frame_decision resolve_nav_corridor_direction(
    map &here, const tripoint_abs_ms &veh_pos, const tripoint_abs_omt &current_omt,
    const std::vector<tripoint_abs_omt> &omt_path, const units::angle &veh_face,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved );
int compute_corridor_lateral_shift(
    map &here, const tripoint_abs_ms &veh_pos, const point &fwd,
    const std::function<bool( map &, const tripoint_bub_ms & )> &is_paved );
void mark_other_vehicle_hulls( map &here, const vehicle &driven_veh,
                               auto_navigation_data &data );
bool collides_other_subtile_vehicle( map &here, const vehicle &driven_veh,
                                     const point_rel_ms &next_pivot,
                                     const units::angle &next_dir,
                                     const point_rel_ms &step_offset );

} // namespace vehicle_autodrive_detail

class vehicle::autodrive_controller
{
    public:
        explicit autodrive_controller( const vehicle &driven_veh, const Character &driver );
        const Character &get_driver() {
            return driver;
        }
        const vehicle_autodrive_detail::auto_navigation_data &get_data() {
            return data;
        }
        void check_safe_speed( map &here );
        std::optional<vehicle_autodrive_detail::navigation_step> compute_next_step( map &here );
        vehicle_autodrive_detail::collision_check_result check_collision_zone( map &here,
                vehicle_autodrive_detail::orientation turn_dir,
                bool check_adjacent_creatures = true );
        void reduce_speed( bool trigger_replan = false );
        void record_clear_turn();
        bool record_progress_or_check_stall( const vehicle &veh );

    private:
        const vehicle &driven_veh;
        const Character &driver;
        vehicle_autodrive_detail::auto_navigation_data data;
        bool in_greedy_mode;
        int greedy_target_speed_tps = vehicle_autodrive_detail::MIN_SPEED_TPS;
        int last_target_speed_tps = 0;
        int zero_speed_turns = 0;
        tripoint_abs_ms last_stall_pos = tripoint_abs_ms::zero;

        void compute_coordinates( map &here );
        bool check_drivable( map &here, const tripoint_bub_ms &pt,
                             bool *out_dynamic_hazard = nullptr ) const;
        bool has_creature_hazard_near( map &here, const tripoint_bub_ms &center, int radius ) const;
        bool has_untracked_creature_ahead( map &here ) const;
        bool is_lookahead_hazard( map &here, const tripoint_bub_ms &veh_pos,
                                  const point_rel_ms &p, bool check_adjacent_creatures ) const;
        void compute_driver_and_vehicle_caps( map &here );
        void compute_obstacles( map &here );
        void refresh_dynamic_obstacles( map &here );
        void compute_clearance_field();
        bool is_paved_road_at( map &here, const tripoint_bub_ms &pt ) const;
        void enqueue_if_ramp( vehicle_autodrive_detail::point_queue &ramp_points, const map &here,
                              const tripoint_bub_ms &p ) const;
        void compute_obstacles_from_enqueued_ramp_points( vehicle_autodrive_detail::point_queue
                &ramp_points, map &here );
        vehicle_autodrive_detail::vehicle_profile compute_profile( map &here,
                vehicle_autodrive_detail::orientation facing ) const;
        void compute_valid_positions();
        void compute_goal_zone();
        void precompute_data( map &here );
        int compute_cruise_speed_for_path();
        bool check_greedy_mode();
        vehicle_autodrive_detail::scored_address compute_node_score( const
                vehicle_autodrive_detail::node_address &addr,
                const vehicle_autodrive_detail::navigation_node &node ) const;
        void compute_next_nodes( const vehicle_autodrive_detail::node_address &addr,
                                 const vehicle_autodrive_detail::navigation_node &node,
                                 int target_speed_tps,
                                 std::vector<std::pair<vehicle_autodrive_detail::node_address, vehicle_autodrive_detail::navigation_node>>
                                 &next_nodes ) const;
        std::optional<std::vector<vehicle_autodrive_detail::navigation_step>> compute_path(
                    int speed_tps ) const;
};

#endif // CATA_SRC_VEHICLE_AUTODRIVE_INTERNAL_H
