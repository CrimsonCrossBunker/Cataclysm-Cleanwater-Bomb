#pragma once
#ifndef CATA_SRC_NORTH_AMERICA_TRANSPORT_INTERNAL_H
#define CATA_SRC_NORTH_AMERICA_TRANSPORT_INTERNAL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/lru_cache.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_transport.h"
#include "sim/world/opaque_sync.h"
#include "domains/worldgen/overmap_structures.h"

class mapgendata;
class overmapbuffer;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace north_america::transport_detail
{

inline constexpr int bucket_width = 256;
inline constexpr int road_span = 2 * SEEX;
inline constexpr int service_lane_half_width = 3;
inline constexpr int wide_highway_halo = 4;
inline constexpr int highway_shoulder = 2;
inline constexpr double embankment_skirt_width = 16.0;
inline constexpr double urban_viaduct_grade = 0.055;
inline constexpr double urban_viaduct_ramp = 5.0 / urban_viaduct_grade;
inline constexpr double max_urban_viaduct_chunk = 60.0 * road_span;

struct road_segment {
    point begin;
    point end;
    unsigned lanes = 0;

    point min() const {
        return { std::min( begin.x, end.x ), std::min( begin.y, end.y ) };
    }
    point max() const {
        return { std::max( begin.x, end.x ), std::max( begin.y, end.y ) };
    }
};

struct wide_route {
    point begin;
    point end;
    unsigned lanes = 0;
    bool controlled_access = false;
    int half_width = 0;
    bool ramp = false;
    bool local_access = false;
    bool auxiliary = false;
    bool square_begin = false;
    bool square_end = false;
};

struct highway_stroke {
    double east = 0.0;
    double south = 0.0;
    double length = 0.0;
    int half_width = 0;
    bool vertical = false;
};

struct active_corridor {
    wide_route route;
    highway_stroke stroke;
};

struct route_projection {
    double raw_along = 0.0;
    double distance = 0.0;
    double perp = 0.0;
    bool on_segment = false;
};

struct marking_adjustment {
    double stripe_distance = 0.0;
    double step_major = 1.0;
    bool suppress_stripes = false;
    bool clear_median = false;
};

class highway_route_index
{
    public:
        struct crossing_scratch {
            std::vector<std::uint32_t> visited_cell;
            std::vector<std::uint32_t> seen_route;
            std::uint32_t stamp = 0;
            std::vector<std::size_t> candidates;
        };

        static constexpr int cell_size = 64;
        std::vector<highway_stroke> strokes;

        highway_route_index( const std::vector<wide_route> &routes, point low, point high,
                             int radius = 0 );

        void append_routes( const std::vector<wide_route> &routes, std::size_t first_idx );
        const std::vector<std::size_t> &nearby_routes( point position ) const;
        void fill_crossing_candidates( const wide_route &route, const highway_stroke &stroke,
                                       crossing_scratch &scratch, bool sort_output = true ) const;
        std::vector<std::size_t> crossing_candidates( const wide_route &route,
                const highway_stroke &stroke ) const;

    private:
        void insert_route( const wide_route &route, const highway_stroke &stroke, std::size_t idx );

        point low_;
        point high_;
        int radius_ = 0;
        point grid_origin_;
        int cols_ = 0;
        int rows_ = 0;
        std::vector<std::vector<std::size_t>> cells_;
};

struct transport_atlas {
    std::vector<road_segment> segments;
    std::unordered_map<point, std::vector<std::size_t>> buckets;
    std::unordered_map<point, std::vector<std::size_t>> endpoint_segments;

    void add_segment( const road_segment &segment );
    void join_highway_gaps();
    transport_atlas();
    transport_atlas( std::initializer_list<const char *> filenames, bool join_gaps );
};

struct wide_bridge_span {
    bool overpass = false;
    bool follow_terrain = false;
    bool has_low_ramp = true;
    bool has_high_ramp = true;
    double clearance = 5.0;
    std::vector<wide_route> connections;
    std::vector<highway_service_site> service_sites;
    std::vector<highway_ramp_outlet> ramp_outlets;
    double east = 1.0;
    double south = 0.0;
    double low = 0.0;
    double high = 0.0;
    double across_low = 0.0;
    double across_high = 0.0;
    double low_height = 0.0;
    double high_height = 0.0;
    double deck_height = 0.0;
    double low_approach = road_span;
    double high_approach = road_span;

    bool carries( const wide_route &route ) const;
    double across( point p ) const;
    double ramp_distance( point p ) const;
    double station( point p ) const;
    point at( double along ) const;
    double deck_at( const ccb::sim::WorldRuntime *world, double along ) const;
    double height_at( const ccb::sim::WorldRuntime *world, point p, double ground ) const;
    bool contains( point p, double margin = 0 ) const;
};

struct shore_entry {
    bool near_water = false;
    std::array<terrain, road_span *road_span> kinds{};
};

struct oriented_mapped_segment {
    std::size_t seg_id = 0;
    wide_route route;
    highway_stroke stroke;
    double dir_east = 1.0;
    double dir_south = 0.0;
    double half_width = 0.0;
    point p_lo;
    point p_hi;
    point omt_lo;
    point omt_hi;
    double st_lo = 0.0;
    double st_hi = 0.0;
};

struct bridge_cross_junction {
    double lo = 0.0;
    double hi = 0.0;
    bool local = false;
};

struct mapped_water_component {
    std::vector<std::size_t> segment_ids;
    std::vector<wide_bridge_span> spans;
};

using mapped_water_component_owner = std::shared_ptr<const mapped_water_component>;
using bridge_spans = std::vector<wide_bridge_span>;
using bridge_span_owner = std::shared_ptr<const bridge_spans>;

struct urban_viaduct_entry {
    wide_bridge_span span;
    wide_route route;
    point center;
};

struct urban_viaduct_registry {
    std::unordered_map<point, std::vector<urban_viaduct_entry>> by_bucket;
    std::map<std::pair<point, point>, std::vector<std::pair<double, double>>> intervals_by_route;
};

struct street_axis {
    int block = 5;
    int arterial_every = 5;
    int variation = 1;
    int sector_shift = 0;
    bool stagger = false;
    std::uint32_t seed = 0;

    int superblock_span() const;
    int arterial_coord( int index ) const;
    int sector_at( int c ) const;
    std::array<int, 8> interior_streets( int sector_index, int cross_sector, int &out_count ) const;
    int collector_coord( int sector_index, int cross_sector ) const;
    urban_road classify_in_sector( int line, int sector_index, int cross_sector,
                                   bool allow_infill ) const;
    int quadrant_at( int c, int cross_sector ) const;
};

struct street_layout {
    street_axis rows;
    street_axis columns;
    int core_radius = 12;
    bool suburban_loops = false;
    bool dense_core_infill = false;
};

street_layout layout_for( const place &city );

struct centerline_bridge_sample {
    bool covered = false;
    double height = 0.0;
    double ramp = std::numeric_limits<double>::max();
};

struct wide_bridge_query {
    const ccb::sim::WorldRuntime *world = nullptr;
    bridge_span_owner owner;
    std::vector<const wide_bridge_span *> candidates;
    std::vector<const wide_bridge_span *> skirt_candidates;

    wide_bridge_query( const ccb::sim::WorldRuntime *w, point_abs_omt tile,
                       bool mapped, bool arterials );

    centerline_bridge_sample centerline_sample( const wide_route &route, point p,
            double ground ) const;
    double ramp_distance( const wide_route &route, point p ) const;
    bool replaces( const wide_route &route, const highway_stroke &stroke, point p ) const;
};

struct embankment_sample {
    double sum = 0.0;
    double weight = 0.0;
    double max_inf = 0.0;
    double lift_sum = 0.0;
    double lift_weight = 0.0;
    double max_lift_inf = 0.0;

    bool accumulate( const ccb::sim::WorldRuntime *world, point absolute, const wide_route &route,
                     const highway_stroke &stroke, double distance, int corridor,
                     const wide_bridge_query &query );
    double blended_elevation( const ccb::sim::WorldRuntime *world, point absolute ) const;
    double lift_offset() const;
};

enum class crosswalk_tile : unsigned char { none, junction, asphalt, yellow_line, stop_line, zebra, stop_sign, signal };

using junction_markings = std::array<crosswalk_tile, road_span *road_span>;

struct crossing_arm {
    std::vector<point> path;
    int half_width = 0;
};

struct crossing_frame {
    double x = 0.0;
    double y = 0.0;
    double east = 0.0;
    double south = 0.0;
    double left = 0.0;
    double right = 0.0;
};

struct planned_crosswalk {
    crossing_frame frame;
    double distance = 0.0;
};

using crossing_plans = std::vector<std::optional<planned_crosswalk>>;

struct PrefetchState;

struct TransportWorldCache {
    ccb::sim::OpaqueMutex mutex;
    lru_cache<tripoint, std::shared_ptr<const std::vector<unsigned char>>> highway_footprint;
    lru_cache<tripoint, std::shared_ptr<const std::vector<unsigned char>>> grounded_controlled_highway;
    lru_cache<point, std::shared_ptr<const std::vector<terrain>>> atlas_terrain;
    lru_cache<tripoint, std::shared_ptr<const std::vector<road_cell>>> road_network_chunks;
    lru_cache<tripoint, std::shared_ptr<const shore_entry>> atlas_shore;
    lru_cache<std::uint64_t, mapped_water_component_owner> water_components;
    lru_cache<tripoint, bridge_span_owner> highway_plans;
    lru_cache<tripoint, bridge_span_owner> wide_bridge_spans;
    lru_cache<tripoint, std::shared_ptr<const std::vector<unsigned char>>> building_blocked;
    lru_cache<std::string, std::shared_ptr<const crossing_plans>> crosswalk_layouts;
    lru_cache<tripoint, double> crossing_heights;
    std::shared_ptr<PrefetchState> prefetch_state;

    template<typename Cache, typename Key, typename Val>
    Val get_locked( Cache &cache, const Key &key, const Val &fallback ) {
        ccb::sim::OpaqueLock lock( mutex );
        return cache.get( key, fallback );
    }

    template<typename Cache, typename Key, typename Val>
    void insert_locked( Cache &cache, std::size_t capacity, const Key &key, const Val &value ) {
        ccb::sim::OpaqueLock lock( mutex );
        cache.insert( capacity, key, value );
    }
};

TransportWorldCache *get_transport_cache( const ccb::sim::WorldRuntime *world );
std::uint32_t street_hash( std::uint32_t value );
const transport_atlas &get_transport_atlas();
const transport_atlas &get_rail_atlas();
bool has_any_road( point from, point to, unsigned minimum_lanes = 0 );
bool load_transport_segments_fast( const cata_path &path, transport_atlas &atlas );
int highway_half_width( unsigned lanes );
highway_stroke make_highway_stroke( const wide_route &segment );
point highway_alignment( const road_segment &route );
double highway_distance( const highway_stroke &stroke, double east, double south );
route_projection project_to_corridor( const highway_stroke &stroke, double east, double south,
                                      bool square_begin = false, bool square_end = false );
bool corridor_preferred( bool paved, const wide_route &cand, double cand_dist, double cand_perp,
                         bool has_chosen, bool chosen_paved, const wide_route &chosen,
                         double chosen_dist, double chosen_perp );
std::optional<std::pair<point, point>> clip_highway_stroke( const wide_route &route,
                                    const highway_stroke &stroke, point low, point high );
void visit_road_raster( point begin, point end, point low, point high,
                        const std::function<void( point, point )> &visit );
void visit_roads( point from, point to,
                  const std::function<void( const road_segment & )> &visit,
                  unsigned minimum_lanes = 0 );
void visit_all_roads( const std::function<void( const road_segment & )> &visit );
void visit_rails( point from, point to,
                  const std::function<void( const road_segment & )> &visit );
wide_route mapped_route_from_segment( const road_segment &road );
double highway_tile_distance( const wide_route &route, const highway_stroke &stroke, point tile );
const oter_id &road_neighbor( const mapgendata &dat, om_direction::type direction );
bool is_service_lane_link( const oter_id &lane, om_direction::type direction );
std::size_t without_service_lane_links( overmapbuffer &omb, const tripoint_abs_omt &omt,
                                        std::size_t links );
std::size_t service_lane_links( const mapgendata &dat );
bool is_junction_road( const oter_id &terrain );
std::size_t road_links_at( const oter_id &terrain );
bool is_urban_junction( overmapbuffer &omb, const tripoint_abs_omt &omt );
bool is_underpass_crossroads( overmapbuffer &omb, const tripoint_abs_omt &omt );
junction_markings junction_markings_at( const ccb::sim::WorldRuntime *world,
                                        overmapbuffer &omb, const tripoint_abs_omt &omt,
                                        bool mapped, bool arterials, bool underpasses_only );
void filter_local_road_controls( mapgendata &dat, std::size_t lane_links );
void paint_junction_controls( mapgendata &dat,
                              const std::array<bool, road_span *road_span> *protected_freeway = nullptr );
void paint_service_lane_mouths( mapgendata &dat, std::size_t lane_links );
void paint_service_lane_edges( mapgendata &dat );
point boundary_local( point outward, int across, int depth );
bool is_paved_surface( ter_id ground );
void connect_service_lane_walkways( mapgendata &dat );
bool is_rural_driveway_lot( const oter_id &omt );
bool is_pure_lot_fallback( const oter_id &omt );
int driveway_road_probe_depth( const oter_id &terrain );
bool driveway_matches_lot_frontage( const oter_id &road, const oter_id &lot,
                                    om_direction::type toward_road );
void visit_mapped_narrow_routes( point_abs_omt origin, int width, int height,
                                 const std::function<void( const wide_route & )> &visit );
void visit_wide_routes( const ccb::sim::WorldRuntime *world, point_abs_omt origin, int width,
                        int height, bool mapped, bool arterials, bool use_placed_streets,
                        const std::function<void( const wide_route & )> &visit,
                        bool connections = true );
void emit_arterial_routes_from_network( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                                        int width, int height,
                                        const std::vector<road_cell> &network,
                                        bool use_placed_streets,
                                        const std::function<void( const wide_route & )> &visit );
void visit_local_road_routes( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                              int width, int height, bool mapped, bool arterials,
                              bool use_placed_streets,
                              const std::function<void( const wide_route & )> &visit );
std::vector<road_cell> road_network_impl( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
        int width, int height, bool include_local_streets, unsigned minimum_mapped_lanes );
std::vector<wide_route> highway_connection_routes( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool city_streets );
unsigned char highway_footprint_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                                    bool mapped, bool city_streets, bool controlled_only );
std::vector<unsigned char> highway_footprint_rect_raw( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, bool mapped, bool city_streets );
terrain atlas_terrain_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile );
std::vector<terrain> atlas_terrain_rect( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
        int width, int height );
bool atlas_shore_wet_at( const ccb::sim::WorldRuntime *world, point sample );
bool is_highway_omt( const oter_id &omt );

// Viaducts
std::optional<std::size_t> dominant_urban_city( point_abs_omt tile );
bool urban_viaduct_for_city( std::size_t city_index, bool vertical );
int city_interchange_cap( std::size_t city_index );
std::pair<point, point> canonical_route_endpoints( const wide_route &route );
const urban_viaduct_registry &get_urban_viaduct_registry();
bool is_viaduct_underpass( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                           const oter_id &ground );
bool grounded_controlled_highway_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile );
void fill_grounded_controlled_highway_rect( const ccb::sim::WorldRuntime *world,
        point_abs_omt origin, int width, int height, std::vector<unsigned char> &out );
bool spans_obb_overlap( const wide_bridge_span &a, const wide_bridge_span &b, double pad = 0.0 );
bool span_conflicts_viaducts( const urban_viaduct_registry &viaduct_reg,
                              const wide_bridge_span &span, double pad = 0.0 );

// Water crossings & spans
bool span_cross_section_wet( point p, double east, double south, double half_width,
                             bool check_shore,
                             const std::function<bool( point, bool )> &wet_tile );
void append_procedural_junction_roads( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                                       int width, int height, const std::vector<road_cell> &roads,
                                       std::vector<wide_route> &junction_roads,
                                       std::vector<bool> &junction_is_local );
mapped_water_component_owner resolve_mapped_water_component( const ccb::sim::WorldRuntime *world,
        std::size_t seed_seg, bool arterials );
std::vector<wide_bridge_span> collect_wide_bridge_spans( const ccb::sim::WorldRuntime *world,
        point_abs_omt bucket, bool mapped, bool arterials );
void append_highway_overpasses( const ccb::sim::WorldRuntime *world,
                                std::vector<wide_bridge_span> &spans,
                                point_abs_omt bucket, bool city_streets );

struct exit_candidate {
    point center;
    std::size_t highway_idx;
    std::size_t city_idx;
    double dist_to_city;
    bool synthetic = true;
};

struct synthetic_exit_plan {
    int city_side;
    point target_road;
};

bool covered_by_viaduct_registry( const urban_viaduct_registry &viaduct_reg,
                                  const wide_route &route, point p, double extra_margin = 0.0 );
void collect_service_plazas( std::size_t mapped_count, point_abs_omt origin, int side,
                             const std::vector<wide_route> &routes,
                             const std::function<bool( point )> &dry,
                             std::map<point, wide_route> &service_routes );
void collect_perimeter_candidates( std::size_t mapped_count, const std::vector<wide_route> &routes,
                                   const highway_route_index &route_index,
                                   const std::vector<std::vector<std::size_t>> &cands_per_route,
                                   const urban_viaduct_registry &viaduct_reg,
                                   const std::function<bool( point )> &dry,
                                   std::map<std::size_t, std::vector<exit_candidate>> &city_exits );
void select_perimeter_exits( const ccb::sim::WorldRuntime *world, bool city_streets,
                             std::map<std::size_t, std::vector<exit_candidate>> &city_exits,
                             std::vector<wide_route> &routes,
                             const highway_route_index &initial_highways,
                             const urban_viaduct_registry &viaduct_reg,
                             const std::function<bool( point )> &dry,
                             std::set<point> &approved_perimeter_ramps,
                             std::map<point, synthetic_exit_plan> &synthetic_exits );

struct overpass_span_meta {
    point center;
    wide_route a{};
    wide_route b{};
    int local_sides = 0;
    bool is_viaduct = false;
    bool connections_only = false;
    bool permit_ramps = false;
    bool is_perimeter_exit = false;
};

std::vector<point> rural_ramp_road( const ccb::sim::WorldRuntime *world, point terminal,
                                    const wide_route &highway, point_abs_omt origin, int width,
                                    const std::vector<road_cell> &network,
                                    const std::vector<terrain> &water );
void build_overpass_ramps_and_services( const ccb::sim::WorldRuntime *world,
                                        point_abs_omt bucket, point_abs_omt origin, int side,
                                        const std::vector<road_cell> &network,
                                        const std::vector<terrain> &water,
                                        const std::map<point, wide_route> &service_routes,
                                        std::vector<wide_bridge_span> &spans,
                                        const std::vector<overpass_span_meta> &meta );

// Bridges, queries, surfaces, and crosswalks
bridge_span_owner highway_plans_at( const ccb::sim::WorldRuntime *world, point_abs_omt bucket,
                                    bool city_streets );
bridge_span_owner wide_bridge_spans_at( const ccb::sim::WorldRuntime *world, point_abs_omt tile,
                                        bool mapped, bool arterials );
std::size_t masked_diagonal_bridge_links( point_abs_omt tile, std::size_t links,
        const road_cell &cell, const std::vector<const wide_bridge_span *> &spans,
        std::size_t *elbow_only = nullptr );
double wide_road_height( const ccb::sim::WorldRuntime *world, point_abs_ms center,
                         point_abs_ms position, bool mapped, bool arterials,
                         const wide_route *route = nullptr,
                         const wide_bridge_query *query = nullptr );
int count_open_rail_sides( point p, const wide_route &chosen_route,
                           const highway_stroke &chosen_stroke,
                           const std::function<bool( point )> &inside );
bool draw_wide_bridge( mapgendata &dat );
void draw_bridge_water( mapgendata &dat );
void draw_curve_support( mapgendata &dat, const oter_id &deck );
void draw_raised_deck( mapgendata &dat );
void sample_local_road_sources( mapgendata &dat, bool mapped, bool arterials,
                                const road_cell &road, std::size_t local_links,
                                bool had_mapped_narrow, bool had_ramp_outlet,
                                const point *mapped_junction,
                                const std::vector<wide_route> &narrow_routes,
                                const std::function<void( const wide_route & )> &sample_route );
marking_adjustment resolve_corridor_markings( const std::vector<active_corridor> &corridors,
        std::size_t chosen_idx, point absolute, const route_projection &chosen_proj,
        const wide_bridge_query *bridges, int zlevel );
ter_id highway_lane_surface( unsigned lanes, int stripe, bool dashed, bool controlled,
                             bool elevated = false, int half_width = 0, bool ramp = false,
                             bool auxiliary = false, double exact_distance = -1.0,
                             double step_major = 1.0, bool suppress_stripes = false,
                             bool clear_median = false );

} // namespace north_america::transport_detail

#endif // CATA_SRC_NORTH_AMERICA_TRANSPORT_INTERNAL_H
