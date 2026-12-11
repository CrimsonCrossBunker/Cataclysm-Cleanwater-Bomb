#include "domains/map/map_query_ops.h"

#include <utility>

#include "item.h"
#include "domains/map/map.h"

namespace ccb::domains::maps
{

tripoint_abs_sm get_abs_sub( const map &m )
{
    return m.get_abs_sub();
}

tripoint_abs_ms get_abs( const map &m, const tripoint_bub_ms &p )
{
    return m.get_abs( p );
}

tripoint_bub_ms get_bub( const map &m, const tripoint_abs_ms &p )
{
    return m.get_bub( p );
}

point_bub_ms get_bub( const map &m, const point_abs_ms &p )
{
    return m.get_bub( p );
}

bool inbounds( const map &m, const tripoint_bub_ms &p )
{
    return m.inbounds( p );
}

bool inbounds( const map &m, const tripoint_abs_ms &p )
{
    return m.inbounds( p );
}

bool inbounds( const map &m, const tripoint_abs_sm &p )
{
    return m.inbounds( p );
}

bool inbounds( const map &m, const tripoint_abs_omt &p )
{
    return m.inbounds( p );
}

bool inbounds( const map &m, const point_bub_ms &p )
{
    return m.inbounds( p );
}

tripoint_range<tripoint_bub_ms> points_in_radius( const map &m, const tripoint_bub_ms &center,
        std::size_t radius, std::size_t radiusz )
{
    return m.points_in_radius( center, radius, radiusz );
}

ter_id ter( const map &m, const tripoint_bub_ms &p )
{
    return m.ter( p );
}

ter_id ter( const map &m, const point_bub_ms &p )
{
    return m.ter( p );
}

bool ter_set( map &m, const tripoint_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    return m.ter_set( p, new_terrain, avoid_creatures );
}

bool ter_set( map &m, const point_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    return m.ter_set( p, new_terrain, avoid_creatures );
}

bool has_furn( const map &m, const tripoint_bub_ms &p )
{
    return m.has_furn( p );
}

bool has_furn( const map &m, const point_bub_ms &p )
{
    return m.has_furn( p );
}

furn_id furn( const map &m, const tripoint_bub_ms &p )
{
    return m.furn( p );
}

furn_id furn( const map &m, const point_bub_ms &p )
{
    return m.furn( p );
}

bool furn_set( map &m, const tripoint_bub_ms &p, const furn_id &new_furniture,
               bool furn_reset, bool avoid_creatures, bool allow_on_open_air )
{
    return m.furn_set( p, new_furniture, furn_reset, avoid_creatures, allow_on_open_air );
}

bool furn_set( map &m, const point_bub_ms &p, const furn_id &new_furniture,
               bool avoid_creatures, bool allow_on_open_air )
{
    return m.furn_set( p, new_furniture, avoid_creatures, allow_on_open_air );
}

void furn_clear( map &m, const tripoint_bub_ms &p )
{
    m.furn_clear( p );
}

void furn_clear( map &m, const point_bub_ms &p )
{
    m.furn_clear( p );
}

bool has_flag( const map &m, const std::string &flag, const tripoint_bub_ms &p )
{
    return m.has_flag( flag, p );
}

bool has_flag( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p )
{
    return m.has_flag( flag, p );
}

bool has_flag( const map &m, ter_furn_flag flag, const point_bub_ms &p )
{
    return m.has_flag( flag, p );
}

bool has_flag_ter( const map &m, const std::string &flag, const tripoint_bub_ms &p )
{
    return m.has_flag_ter( flag, p );
}

bool has_flag_ter( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p )
{
    return m.has_flag_ter( flag, p );
}

bool has_flag_ter( const map &m, ter_furn_flag flag, const point_bub_ms &p )
{
    return m.has_flag_ter( flag, p );
}

bool has_flag_furn( const map &m, const std::string &flag, const tripoint_bub_ms &p )
{
    return m.has_flag_furn( flag, p );
}

bool has_flag_furn( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p )
{
    return m.has_flag_furn( flag, p );
}

bool has_flag_ter_or_furn( const map &m, const std::string &flag, const tripoint_bub_ms &p )
{
    return m.has_flag_ter_or_furn( flag, p );
}

bool has_flag_ter_or_furn( const map &m, ter_furn_flag flag, const tripoint_bub_ms &p )
{
    return m.has_flag_ter_or_furn( flag, p );
}

bool impassable( const map &m, const tripoint_bub_ms &p )
{
    return m.impassable( p );
}

bool impassable( const map &m, const point_bub_ms &p )
{
    return m.impassable( p );
}

bool passable( const map &m, const tripoint_bub_ms &p )
{
    return m.passable( p );
}

bool is_outside( const map &m, const tripoint_bub_ms &p )
{
    return m.is_outside( p );
}

bool clear_path( const map &m, const tripoint_bub_ms &f, const tripoint_bub_ms &t, int range,
                 int cost_min, int cost_max )
{
    return m.clear_path( f, t, range, cost_min, cost_max );
}

bool sees( const map &m, const tripoint_bub_ms &f, const tripoint_bub_ms &t, int range,
           bool with_fields )
{
    return m.sees( f, t, range, with_fields );
}

bool pl_sees( const map &m, const tripoint_bub_ms &t, int max_range )
{
    return m.pl_sees( t, max_range );
}

const trap &tr_at( const map &m, const tripoint_bub_ms &p )
{
    return m.tr_at( p );
}

const trap &tr_at( const map &m, const tripoint_abs_ms &p )
{
    return m.tr_at( p );
}

bool has_items( const map &m, const tripoint_bub_ms &p )
{
    return m.has_items( p );
}

safe_reference<map> get_context_reference( map &m )
{
    return m.get_context_reference();
}

void invalidate_map_cache( map &m, int zlev )
{
    m.invalidate_map_cache( zlev );
}

void set_seen_cache_dirty( map &m, const tripoint_bub_ms &change_location )
{
    m.set_seen_cache_dirty( change_location );
}

void set_seen_cache_dirty( map &m, int zlevel )
{
    m.set_seen_cache_dirty( zlevel );
}

void emit_field( map &m, const tripoint_bub_ms &pos, const emit_id &src, float mul )
{
    m.emit_field( pos, src, mul );
}

bool add_field( map &m, const tripoint_bub_ms &p, const field_type_id &type_id,
                int intensity, const time_duration &age, bool hit_player, effect_source source )
{
    return m.add_field( p, type_id, intensity, age, hit_player, source );
}

optional_vpart_position veh_at( const map &m, const tripoint_bub_ms &p )
{
    return m.veh_at( p );
}

optional_vpart_position veh_at( const map &m, const tripoint_abs_ms &p )
{
    return m.veh_at( p );
}

std::vector<item *> items_at( map &m, const tripoint_bub_ms &p )
{
    std::vector<item *> out;
    for( item &it : m.i_at( p ) ) {
        out.push_back( &it );
    }
    return out;
}

void i_rem( map &m, const tripoint_bub_ms &p, item *it )
{
    m.i_rem( p, it );
}

item &add_item_or_charges( map &m, const tripoint_bub_ms &pos, item obj, bool overflow,
                           Character *dropper )
{
    return m.add_item_or_charges( pos, std::move( obj ), overflow, dropper );
}

item &add_item( map &m, const tripoint_bub_ms &p, item new_item )
{
    return m.add_item( p, std::move( new_item ) );
}

void spawn_item( map &m, const tripoint_bub_ms &p, const itype_id &type_id,
                 unsigned quantity, int charges, const time_point &birthday, int damlevel,
                 const std::set<flag_id> &flags, const std::string &variant,
                 const std::string &faction )
{
    m.spawn_item( p, type_id, quantity, charges, birthday, damlevel, flags, variant, faction );
}

} // namespace ccb::domains::maps
