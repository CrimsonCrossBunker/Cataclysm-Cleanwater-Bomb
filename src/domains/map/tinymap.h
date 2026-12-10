#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_TINYMAP_H
#define CATA_SRC_DOMAINS_MAP_TINYMAP_H

#include <climits>
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/map/coords_fwd.h"
#include "domains/map/map_types.h"
#include "domains/systems/enums.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/maptile_fwd.h"
#include "sim/map/submap_grid_view.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class computer;
class field;
class item;
class map;
class map_simulation_regions;
class map_stack;
class optional_vpart_position;
class submap;
class vehicle;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
enum class ter_furn_flag : int;
struct editmap_ui;
struct map_draw_ui;
struct trap;
template<typename Tripoint>
class tripoint_range;

/**
 * Tinymap is a small version of the map which covers a single overmap terrain (OMT) tile,
 * which corresponds to 2 * 2 submaps, or 24 * 24 map tiles. In addition to being smaller
 * than the map, it's also limited to a single Z level (defined by the tripoint_abs_omt
 * parameter to the 'load' operation, so it's not tied to the Z = 0 level).
 * The tinymap's natural relative reference system is the tripoint_omt_ms one.
 */
class tinymap
{
        friend class ::editmap_ui;
        friend struct ::map_draw_ui;
    protected:
        tinymap( int mapsize, bool zlev );
        void cut_down_tree( tripoint_omt_ms p, point_rel_ms dir );

    public:
        tinymap();
        explicit tinymap( ccb::sim::WorldRuntime *w );
        virtual ~tinymap();
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept;
        ccb::sim::WorldRuntime *world() const noexcept;
        tinymap( const tinymap & ) = delete;
        tinymap &operator=( const tinymap & ) = delete;
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        tinymap( tinymap && );
        // NOLINTNEXTLINE(performance-noexcept-move-constructor)
        tinymap &operator=( tinymap && );

        bool inbounds( const tripoint_omt_ms &p ) const;

        map *cast_to_map();
        const map *cast_to_map() const;

        ccb::sim::SubmapGridView<submap> &grid_view();
        const ccb::sim::SubmapGridView<submap> &grid_view() const;

        void save( const map_simulation_regions *regions = nullptr );
        void load( const tripoint_abs_omt &w, bool update_vehicles,
                   bool pump_events = false );

        bool is_main_cleanup_queued() const;
        void main_cleanup_override( bool over );
        void generate( const tripoint_abs_omt &p, const time_point &when, bool save_results,
                       bool run_post_process = true );
        void delete_unmerged_submaps();
        void place_spawns( const mongroup_id &group, int chance,
                           const point_omt_ms &p1, const point_omt_ms &p2, int z_level, float density,
                           bool individual = false, bool friendly = false,
                           const std::optional<std::string> &name = std::nullopt,
                           int mission_id = -1 );
        void translate( const ter_id &from, const ter_id &to );
        ter_id ter( const tripoint_omt_ms &p ) const;
        bool ter_set( const tripoint_omt_ms &p, const ter_id &new_terrain, bool avoid_creatures = false );
        bool has_flag_ter( ter_furn_flag flag, const tripoint_omt_ms &p ) const;
        void draw_line_ter( const ter_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                            bool avoid_creature = false );
        bool is_last_ter_wall( bool no_furn, const point_omt_ms &p,
                               const point_omt_ms &max, direction dir ) const;
        furn_id furn( const point_omt_ms &p ) const;
        furn_id furn( const tripoint_omt_ms &p ) const;
        bool has_furn( const tripoint_omt_ms &p ) const;
        bool has_furn( const point_omt_ms &p ) const;
        void set( const tripoint_omt_ms &p, const ter_id &new_terrain, const furn_id &new_furniture );
        bool furn_set( const tripoint_omt_ms &p, const furn_id &new_furniture, bool furn_reset = false,
                       bool avoid_creatures = false );
        void draw_line_furn( const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                             bool avoid_creatures = false );
        void draw_square_furn( const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2,
                               bool avoid_creatures = false );
        bool has_flag_furn( ter_furn_flag flag, const tripoint_omt_ms &p ) const;
        void grow_plant( const tripoint_omt_ms &p );
        computer *add_computer( const tripoint_omt_ms &p, const std::string &name, int security );
        std::string name( const tripoint_omt_ms &p );
        bool impassable( const tripoint_omt_ms &p ) const;
        tripoint_range<tripoint_omt_ms> points_on_zlevel() const;
        tripoint_range<tripoint_omt_ms> points_on_zlevel( int z ) const;
        tripoint_range<tripoint_omt_ms> points_in_rectangle(
            const tripoint_omt_ms &from, const tripoint_omt_ms &to ) const;
        tripoint_range<tripoint_omt_ms> points_in_radius(
            const tripoint_omt_ms &center, size_t radius, size_t radiusz = 0 ) const;
        map_stack i_at( const tripoint_omt_ms &p );
        void spawn_item( const tripoint_omt_ms &p, const itype_id &type_id,
                         unsigned quantity = 1, int charges = 0,
                         const time_point &birthday = calendar::before_time_starts, int damlevel = 0,
                         const std::set<flag_id> &flags = {}, const std::string &variant = "",
                         const std::string &faction = "" );
        std::vector<item *> spawn_items( const tripoint_omt_ms &p,
                                         const std::vector<item> &new_items );
        item &add_item( const tripoint_omt_ms &p, item new_item );
        item &add_item_or_charges( const point_omt_ms &p, const item &obj,
                                   bool overflow = true );
        std::vector<item *> put_items_from_loc(
            const item_group_id &group_id, const tripoint_omt_ms &p,
            const time_point &turn = calendar::before_time_starts );
        item &add_item_or_charges( const tripoint_omt_ms &pos, item obj, bool overflow = true );
        std::vector<item *> place_items(
            const item_group_id &group_id, int chance, const tripoint_omt_ms &p1, const tripoint_omt_ms &p2,
            bool ongrass, const time_point &turn, int magazine = 0, int ammo = 0,
            const std::string &faction = "" );
        void add_corpse( const tripoint_omt_ms &p );
        void i_rem( const tripoint_omt_ms &p, item *it );
        void i_clear( const tripoint_omt_ms &p );
        bool add_field( const tripoint_omt_ms &p, const field_type_id &type_id, int intensity = INT_MAX,
                        const time_duration &age = 0_turns, bool hit_player = true );
        void delete_field( const tripoint_omt_ms &p, const field_type_id &field_to_remove );
        bool has_flag( ter_furn_flag flag, const tripoint_omt_ms &p ) const;
        void destroy( const tripoint_omt_ms &p, bool silent = false );
        const trap &tr_at( const tripoint_omt_ms &p ) const;
        void trap_set( const tripoint_omt_ms &p, const trap_id &type );
        void set_signage( const tripoint_omt_ms &p, const std::string &message );
        void delete_signage( const tripoint_omt_ms &p );
        VehicleList get_vehicles();
        optional_vpart_position veh_at( const tripoint_omt_ms &p ) const;
        vehicle *add_vehicle( const vproto_id &type, const tripoint_omt_ms &p, const units::angle &dir,
                              int init_veh_fuel = -1,
                              veh_spawn_status init_veh_status = veh_spawn_status::DEFAULT_LIGHT_DMG,
                              bool merge_wrecks = true,
                              bool force_status = false );
        void add_splatter_trail( const field_type_id &type, const tripoint_omt_ms &from,
                                 const tripoint_omt_ms &to );
        void collapse_at( const tripoint_omt_ms &p, bool silent,
                          bool was_supporting = false,
                          bool destroy_pos = true );
        tripoint_abs_sm get_abs_sub() const;
        tripoint_abs_ms get_abs( const tripoint_omt_ms &p ) const;
        tripoint_omt_ms get_omt( const tripoint_abs_ms &p ) const;
        bool is_outside( const tripoint_omt_ms &p ) const;
        bool is_roofed( const tripoint_omt_ms &p, bool include_vehicles = true ) const;
        int get_radiation( const tripoint_omt_ms &p ) const;
        bool has_graffiti_at( const tripoint_omt_ms &p ) const;
        field &field_at( const tripoint_omt_ms &p );
        maptile maptile_at( const tripoint_omt_ms &p );
        bool sees_some_items( const tripoint_omt_ms &p, const tripoint_omt_ms &from ) const;

        void rotate( int turns );
        void mirror( bool mirror_horizontal, bool mirror_vertical );
        void build_outside_cache( int zlev );

    protected:
        void set_abs_sub( const tripoint_abs_sm &p );
        void setsubmap( size_t grididx, submap *smap );
        size_t get_nonant( const tripoint_rel_sm &gridp ) const;
        size_t get_nonant( const point_rel_sm &gridp ) const;
        int get_my_MAPSIZE() const;

    private:
        map backing_map_;
};

class fake_map : public tinymap
{
    private:
        std::vector<std::unique_ptr<submap>> temp_submaps_;
    public:
        fake_map();
        explicit fake_map( const ter_id &ter_type );
        ~fake_map() override;
        static constexpr int fake_map_z = -OVERMAP_DEPTH;
};

/**
 * Smallmap is similar to tinymap in that it covers a single overmap terrain (OMT) tile, but differs
 * from it in that it covers all Z levels, not just a single one. Its intended usage is for cases
 * where you need to operate on an OMT, but cannot guarantee you needs are restricted to a single
 * Z level.
 * The smallmap's natural relative reference system is the tripoint_omt_ms one.
 */
class smallmap : public tinymap
{
    public:
        smallmap();
        explicit smallmap( ccb::sim::WorldRuntime *w );
        ~smallmap() override;

        void cut_down_tree( tripoint_omt_ms p, point_rel_ms dir );
};

class small_fake_map : public smallmap
{
    private:
        std::vector<std::unique_ptr<submap>> temp_submaps_;
    public:
        small_fake_map();
        explicit small_fake_map( const ter_id &ter_type );
        ~small_fake_map() override;
};

#endif // CATA_SRC_DOMAINS_MAP_TINYMAP_H
