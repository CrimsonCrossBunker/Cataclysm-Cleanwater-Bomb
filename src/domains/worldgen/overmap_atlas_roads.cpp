#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <unordered_set>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/overmap_location.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridge_road( "bridge_road" );
static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_wilderness( "wilderness" );

static const overmap_special_id overmap_special_Evac_Shelter( "Evac Shelter" );
static const overmap_special_id
overmap_special_atlas_public_university( "atlas_public_university" );

namespace
{

struct atlas_road_context {
    point_abs_omt origin;
    const std::vector<north_america::road_cell> &network;
    const std::vector<north_america::terrain> &coast;
    const overmap_connection &connection;
    bool generate_city_streets = false;
    bool mapped_highways = false;
    bool split_highway_footprint = false;
    std::vector<unsigned char> halo_footprint;
    std::vector<north_america::wide_bridge_cell> halo_bridges;

    bool on_highway( const tripoint_om_omt &p ) const {
        return split_highway_footprint && !halo_footprint.empty() &&
               halo_footprint[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1] >= 8;
    }

    bool has_grade_separation( const tripoint_om_omt &p ) const {
        return !halo_bridges.empty() &&
               halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1].present;
    }

    bool covered_by_wide_span( const tripoint_om_omt &p ) const {
        return !halo_bridges.empty() &&
               halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1].covered_by_span;
    }

    bool road_overpass_for( const tripoint_om_omt &p, om_direction::type dir ) const {
        if( halo_bridges.empty() ) {
            return false;
        }
        const north_america::wide_bridge_cell &c =
            halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1];
        return ( dir == om_direction::type::north || dir == om_direction::type::south ) ?
               c.overpass_ns : c.overpass_ew;
    }

    bool viaduct_underpass( const tripoint_om_omt &p ) const {
        return !halo_bridges.empty() &&
               halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1].elevated_underpass;
    }

    bool bridge_blocks_local( const tripoint_om_omt &p, om_direction::type dir ) const {
        if( halo_bridges.empty() ) {
            return false;
        }
        const north_america::wide_bridge_cell &c =
            halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1];
        return ( dir == om_direction::type::north || dir == om_direction::type::south ) ?
               c.block_local_ns : c.block_local_ew;
    }

    bool atlas_water_at( const tripoint_om_omt &p ) const {
        return coast[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1] != north_america::terrain::land;
    }

    bool shore_wet_at( const ccb::sim::WorldRuntime *world, const tripoint_om_omt &p ) const {
        if( p.x() >= -1 && p.y() >= -1 && p.x() <= OMAPX && p.y() <= OMAPY &&
            atlas_water_at( p ) ) {
            return true;
        }
        return !north_america::dry_road_site( world, origin + p.xy().raw() );
    }
};

om_direction::type best_shelter_rotation_at(
    const overmap &om, const overmap_special &shelter,
    const std::vector<overmap_special_locations> &footprint,
    const tripoint_om_omt &p, bool check_road_overlap, bool mapped_roads,
    bool city_streets, const point_abs_omt &base,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements )
{
    const auto available = [&]( om_direction::type dir ) {
        for( const overmap_special_locations &tile : footprint ) {
            const tripoint_om_omt tp = p + om_direction::rotate( tile.p, dir );
            if( placements.count( tp ) ) {
                return false;
            }
            if( check_road_overlap && tile.p.z() == 0 &&
                om.cached_building_blocked_road(
                    base + tp.xy().raw(), mapped_roads, city_streets ) ) {
                return false;
            }
        }
        return om.can_place_special( shelter, p, dir, true );
    };
    om_direction::type best = om_direction::type::invalid;
    int best_score = -1;
    for( const om_direction::type dir : om_direction::all ) {
        const int score = shelter.score_rotation_at( om, p, dir );
        if( score > best_score && available( dir ) ) {
            best = dir;
            best_score = score;
        }
        if( !shelter.is_rotatable() ) {
            break;
        }
    }
    return best;
}

std::size_t collect_mapped_tile_links( const atlas_road_context &ctx,
                                       const north_america::road_cell &tile,
                                       const tripoint_om_omt &p, bool mapped )
{
    const bool highway = ctx.on_highway( p );
    const bool controlled_corridor = highway && ( tile.lanes >= 4 ||
                                     tile.mapped_wide_connections != 0 );
    const bool underpass = ctx.viaduct_underpass( p );
    const std::size_t masked_diagonal = ( !ctx.halo_bridges.empty() &&
                                          !ctx.has_grade_separation( p ) ) ?
                                        ctx.halo_bridges[( p.y() + 1 ) * ( OMAPX + 2 ) + p.x() + 1].masked_diagonal_links :
                                        0;
    const std::size_t mapped_links = ( underpass ? tile.mapped_narrow_connections :
                                       tile.mapped_connections ) & ~masked_diagonal;
    std::size_t links = 0;
    for( const om_direction::type direction : om_direction::all ) {
        if( mapped && om_lines::has_segment( mapped_links, direction ) &&
            ( underpass || om_lines::has_segment( tile.mapped_wide_connections, direction ) ||
              ( !controlled_corridor &&
                ( !ctx.on_highway( p + om_direction::displace( direction ) ) ||
                  ctx.viaduct_underpass( p + om_direction::displace( direction ) ) ) ) ) ) {
            links = om_lines::set_segment( links, direction );
        }
    }
    return links;
}

std::size_t collect_atlas_street_links(
    overmap &om, const atlas_road_context &ctx, const north_america::road_cell &tile,
    const tripoint_om_omt &p, std::size_t links,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
    std::vector<bool> &blocked_stub )
{
    const bool highway = ctx.on_highway( p );
    const bool underpass = ctx.viaduct_underpass( p );
    const auto can_build_street = [&]( const tripoint_om_omt & q ) {
        return !ctx.shore_wet_at( om.world(), q ) && !placements.count( q ) &&
               ctx.connection.pick_subtype_for( om.ter( q ) );
    };
    for( const om_direction::type direction : om_direction::all ) {
        const bool arterial_arm = om_lines::has_segment( tile.arterial_connections, direction );
        if( !ctx.generate_city_streets ||
            ( highway && !arterial_arm && !underpass ) ||
            !om_lines::has_segment( tile.street_connections, direction ) ||
            om_lines::has_segment( links, direction ) ||
            ( !underpass && om_lines::has_segment( tile.mapped_connections, direction ) ) ) {
            continue;
        }
        const tripoint_om_omt next = p + om_direction::displace( direction );
        if( !arterial_arm &&
            ( ctx.bridge_blocks_local( p, direction ) ||
              ctx.bridge_blocks_local( next, direction ) ) ) {
            blocked_stub[p.y() * OMAPX + p.x()] = true;
            continue;
        }
        const bool road_overpass_pass = ctx.road_overpass_for( next, direction ) ||
                                        ctx.road_overpass_for( p, direction );
        const bool elevated_pass = road_overpass_pass || ctx.viaduct_underpass( next ) || underpass;
        if( ( ctx.on_highway( next ) && !ctx.viaduct_underpass( next ) &&
              ( !arterial_arm || !elevated_pass ) ) ||
            ( highway && arterial_arm && !road_overpass_pass && !underpass ) ) {
            blocked_stub[p.y() * OMAPX + p.x()] = true;
            continue;
        }
        const bool sep = ctx.has_grade_separation( next ) || ctx.has_grade_separation( p );
        const bool land = overmap::inbounds( next ) ?
                          ( can_build_street( next ) || ctx.viaduct_underpass( next ) ||
                            ( ctx.atlas_water_at( next ) && arterial_arm && sep ) ) :
                          ( !ctx.shore_wet_at( om.world(), next ) || ( arterial_arm && sep ) );
        if( land ) {
            links = om_lines::set_segment( links, direction );
        } else if( ctx.shore_wet_at( om.world(), next ) ) {
            blocked_stub[p.y() * OMAPX + p.x()] = true;
        }
    }
    return links;
}

bool place_atlas_bridge_or_head(
    overmap &om, const atlas_road_context &ctx, const north_america::road_cell &tile,
    const tripoint_om_omt &p, bool mapped, std::size_t &links,
    std::vector<bool> &blocked_stub )
{
    if( ctx.atlas_water_at( p ) && links ) {
        if( !ctx.has_grade_separation( p ) && ctx.covered_by_wide_span( p ) &&
            ( links & ~tile.mapped_wide_connections ) == 0 ) {
            return true;
        }
        if( tile.mapped_narrow_connections != 0 && tile.mapped_wide_connections == 0 &&
            !ctx.has_grade_separation( p ) && !ctx.covered_by_wide_span( p ) ) {
            om.ter_set( p, oter_type_atlas_road_bridge->get_linear( links ) );
        } else {
            const bool ns = links == om_lines::set_segment(
                                om_lines::set_segment( 0, om_direction::type::north ), om_direction::type::south );
            const bool ew = links == om_lines::set_segment(
                                om_lines::set_segment( 0, om_direction::type::east ), om_direction::type::west );
            const om_direction::type axis = om_lines::has_segment( links, om_direction::type::north ) ||
                                            om_lines::has_segment( links, om_direction::type::south ) ?
                                            om_direction::type::north : om_direction::type::east;
            const oter_id support = oter_type_bridge->get_rotated( axis );
            om.ter_set( p, support );
            for( tripoint_om_omt below = p + tripoint::below;
                 overmap::inbounds( below ) && om.ter( below )->is_water(); below += tripoint::below ) {
                om.ter_set( below, support );
            }
            om.ter_set( p + tripoint::above, ns || ew ? oter_type_bridge_road->get_rotated( axis ) :
                        oter_type_atlas_raised_bridge_deck->get_linear( links ) );
        }
        return true;
    }
    std::optional<om_direction::type> bridge_direction;
    for( const om_direction::type direction : om_direction::all ) {
        const tripoint_om_omt water_nbr = p + om_direction::displace( direction );
        if( !om_lines::has_segment( links, direction ) || !ctx.atlas_water_at( water_nbr ) ) {
            continue;
        }
        const bool span_nbr = ctx.has_grade_separation( water_nbr );
        const bool wide_link = om_lines::has_segment( tile.mapped_wide_connections, direction );
        const bool has_bridge = !overmap::inbounds( water_nbr ) ||
                                ( span_nbr ? ctx.has_grade_separation( p ) :
                                  ( !( wide_link && ctx.covered_by_wide_span( water_nbr ) ) &&
                                    mapped && om_lines::has_segment(
                                        ctx.network[water_nbr.y() * OMAPX + water_nbr.x()].mapped_connections,
                                        om_direction::opposite( direction ) ) ) );
        if( has_bridge ) {
            // Narrow mapped crossings keep every arm, including bends on the bank.
            if( !wide_link && !span_nbr && tile.mapped_narrow_connections != 0 ) {
                continue;
            }
            bridge_direction = direction;
            break;
        }
        links &= ~om_lines::set_segment( 0, direction );
        blocked_stub[p.y() * OMAPX + p.x()] = true;
    }
    if( bridge_direction ) {
        const om_direction::type facing = om_direction::opposite( *bridge_direction );
        if( !ctx.atlas_water_at( p + om_direction::displace( facing ) ) ) {
            om.ter_set( p, oter_type_bridgehead_ground->get_rotated( facing ) );
            om.ter_set( p + tripoint::above, oter_type_bridgehead_ramp->get_rotated( facing ) );
            return true;
        }
    }
    return false;
}

void prune_dangling_road_arms( const overmap &om,
                               const std::vector<north_america::road_cell> &network,
                               const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                               std::vector<std::size_t> &placed_links,
                               std::vector<bool> &blocked_stub )
{
    for( int pass = 0; pass < 8; ++pass ) {
        bool changed = false;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const std::size_t idx = y * OMAPX + x;
                std::size_t links = placed_links[idx];
                if( !links ) {
                    continue;
                }
                const tripoint_om_omt p( x, y, 0 );
                for( const om_direction::type dir : om_direction::all ) {
                    if( !om_lines::has_segment( links, dir ) ) {
                        continue;
                    }
                    const tripoint_om_omt next = p + om_direction::displace( dir );
                    if( !overmap::inbounds( next ) ) {
                        continue;
                    }
                    const std::size_t nidx = next.y() * OMAPX + next.x();
                    const std::size_t opp = om_lines::set_segment( 0, om_direction::opposite( dir ) );
                    const oter_id next_ter = om.ter( next );
                    const bool bridge_entry = next_ter->get_type_id() == oter_type_bridgehead_ground &&
                                              om_direction::are_parallel( dir, next_ter->get_dir() );
                    const bool target_has_road = ( placed_links[nidx] & opp ) != 0 ||
                                                 ( placed_links[nidx] == 0 &&
                                                   ( next_ter->is_road() || bridge_entry ||
                                                     placements.count( next ) > 0 ) );
                    if( !target_has_road ) {
                        if( om_lines::has_segment( network[idx].mapped_connections, dir ) ) {
                            continue;
                        }
                        links &= ~om_lines::set_segment( 0, dir );
                        blocked_stub[idx] = true;
                        changed = true;
                    }
                }
                placed_links[idx] = links;
            }
        }
        if( !changed ) {
            break;
        }
    }
}

bool stub_shoreline_blocked( const overmap &om, const atlas_road_context &ctx,
                             const std::vector<std::size_t> &placed_links,
                             const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                             const tripoint_om_omt &p_cur, om_direction::type arm )
{
    const om_direction::type forward_dir = om_direction::opposite( arm );
    const point_rel_omt fwd = om_direction::displace( forward_dir );
    const tripoint_om_omt ahead = p_cur + fwd;
    if( ctx.shore_wet_at( om.world(), ahead ) ) {
        return true;
    }
    if( overmap::inbounds( ahead ) &&
        ( ( ctx.on_highway( ahead ) && !ctx.viaduct_underpass( ahead ) ) ||
          ctx.bridge_blocks_local( p_cur, forward_dir ) ||
          ctx.bridge_blocks_local( ahead, forward_dir ) ) ) {
        return true;
    }
    const auto has_street_ahead = [&]( const tripoint_om_omt & q ) {
        if( !overmap::inbounds( q ) ) {
            return false;
        }
        return placed_links[q.y() * OMAPX + q.x()] != 0 || om.ter( q )->is_road() ||
               om.ter( q )->get_type_id() == oter_type_bridgehead_ground;
    };
    if( overmap::inbounds( ahead ) && !has_street_ahead( ahead ) && !placements.count( ahead ) ) {
        const point_rel_omt lateral = om_direction::displace( om_direction::turn_right( forward_dir ) );
        const tripoint_om_omt ahead2 = ahead + fwd;
        if( ctx.shore_wet_at( om.world(), ahead2 ) ||
            ctx.shore_wet_at( om.world(), ahead + lateral ) ||
            ctx.shore_wet_at( om.world(), ahead - lateral ) ) {
            return true;
        }
        if( north_america::elevation_active( om.world() ) &&
            om.cached_cardinal_edge_grade( p_cur.xy(), ahead.xy() ) > 0.12 ) {
            return true;
        }
    }
    return false;
}

void prune_blocked_street_stubs( const overmap &om, const atlas_road_context &ctx,
                                 const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                                 std::vector<std::size_t> &placed_links,
                                 std::vector<bool> &blocked_stub )
{
    for( int pass = 0; pass < 24; ++pass ) {
        bool trimmed = false;
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const std::size_t idx = y * OMAPX + x;
                const std::size_t links = placed_links[idx];
                if( links == 0 || ( links & ( links - 1 ) ) != 0 ) {
                    continue;
                }
                const auto &tile = ctx.network[idx];
                const tripoint_om_omt p_cur( x, y, 0 );
                if( tile.mapped_connections != 0 || placements.count( p_cur ) ) {
                    continue;
                }
                om_direction::type arm = om_direction::type::north;
                for( const om_direction::type direction : om_direction::all ) {
                    if( om_lines::has_segment( links, direction ) ) {
                        arm = direction;
                        break;
                    }
                }
                const tripoint_om_omt next = p_cur + om_direction::displace( arm );
                if( !overmap::inbounds( next ) ) {
                    continue;
                }
                const std::size_t nidx = next.y() * OMAPX + next.x();
                const std::size_t opp_bit = om_lines::set_segment( 0, om_direction::opposite( arm ) );
                const bool reciprocal = ( placed_links[nidx] & opp_bit ) != 0;
                const oter_id next_ter = om.ter( next );
                const bool external_link = placed_links[nidx] == 0 &&
                                           ( next_ter->is_road() ||
                                             ( next_ter->get_type_id() == oter_type_bridgehead_ground &&
                                               om_direction::are_parallel( arm, next_ter->get_dir() ) ) ||
                                             placements.count( next ) > 0 );
                const bool orphaned_island = !reciprocal && !external_link;
                const bool wet_bank = !ctx.has_grade_separation( p_cur ) && !ctx.viaduct_underpass( p_cur ) &&
                                      ctx.shore_wet_at( om.world(), p_cur );
                const bool blocked = orphaned_island || blocked_stub[idx] || wet_bank ||
                                     stub_shoreline_blocked( om, ctx, placed_links, placements, p_cur, arm );
                if( !blocked ) {
                    continue;
                }
                if( tile.mapped_connections != 0 && !orphaned_island &&
                    !north_america::in_urban_footprint( ctx.origin + p_cur.xy().raw() ) && !blocked_stub[idx] ) {
                    continue;
                }
                placed_links[idx] = 0;
                if( reciprocal ) {
                    placed_links[nidx] &= ~opp_bit;
                    blocked_stub[nidx] = true;
                }
                trimmed = true;
            }
        }
        if( !trimmed ) {
            break;
        }
    }
}

void stamp_atlas_highway_cell( overmap &om, const atlas_road_context &ctx,
                               const std::vector<north_america::wide_bridge_cell> &bridges,
                               const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements,
                               const tripoint_om_omt &position, unsigned char cell,
                               const north_america::wide_bridge_cell &bridge )
{
    const bool vertical = cell ? ( cell % 2 != 0 ) : bridge.vertical;
    const om_direction::type axis = vertical ? om_direction::type::north : om_direction::type::east;
    if( bridge.present && !placements.count( position ) ) {
        const om_direction::type forward = bridge.vertical ? om_direction::type::south :
                                           om_direction::type::east;
        if( bridge.approach ) {
            const om_direction::type facing = bridge.lower_end ? om_direction::opposite( forward ) :
                                              forward;
            om.ter_set( position, oter_type_bridgehead_ground->get_rotated( facing ) );
            om.ter_set( position + tripoint::above, oter_type_bridgehead_ramp->get_rotated( facing ) );
        } else {
            const std::size_t links = om_lines::set_segment(
                                          om_lines::set_segment( 0, forward ), om_direction::opposite( forward ) );
            if( !bridge.elevated_underpass || om.ter( position )->get_type_id() != oter_type_road ) {
                const oter_id support = oter_type_bridge->get_rotated( forward );
                om.ter_set( position, support );
                for( tripoint_om_omt below = position + tripoint::below;
                     overmap::inbounds( below ) && om.ter( below )->is_water();
                     below += tripoint::below ) {
                    om.ter_set( below, support );
                }
            }
            om.ter_set( position + tripoint::above, oter_type_atlas_raised_bridge_deck->get_linear( links ) );
        }
        return;
    }
    if( ctx.atlas_water_at( position ) ) {
        if( bridge.covered_by_span ) {
            return;
        }
        const oter_type_str_id existing_deck = om.ter( position + tripoint::above )->get_type_id();
        if( existing_deck == oter_type_atlas_raised_bridge_deck ||
            existing_deck == oter_type_bridge_road ||
            !ctx.mapped_highways ||
            ctx.network[position.y() * OMAPX + position.x()].mapped_wide_connections == 0 ) {
            return;
        }
        const oter_id support = oter_type_bridge->get_rotated( axis );
        om.ter_set( position, support );
        for( tripoint_om_omt below = position + tripoint::below;
             overmap::inbounds( below ) && om.ter( below )->is_water();
             below += tripoint::below ) {
            om.ter_set( below, support );
        }
        const std::size_t links = om_lines::set_segment(
                                      om_lines::set_segment( 0, axis ), om_direction::opposite( axis ) );
        om.ter_set( position + tripoint::above, oter_type_atlas_raised_bridge_deck->get_linear( links ) );
        return;
    }
    for( const om_direction::type direction : {
             axis, om_direction::opposite( axis )
         } ) {
        const tripoint_om_omt next = position + om_direction::displace( direction );
        const tripoint_om_omt behind = position - om_direction::displace( direction );
        const bool next_wide_span = overmap::inbounds( next ) &&
                                    ( bridges[next.y() * OMAPX + next.x()].present ||
                                      bridges[next.y() * OMAPX + next.x()].covered_by_span );
        const bool next_has_bridge = !next_wide_span && overmap::inbounds( next ) &&
                                     ( om.ter( next )->get_type_id() == oter_type_bridge ||
                                       om.ter( next + tripoint::above )->get_type_id() ==
                                       oter_type_atlas_raised_bridge_deck );
        if( next_has_bridge && !ctx.atlas_water_at( behind ) && !placements.count( position ) ) {
            const om_direction::type facing = om_direction::opposite( direction );
            om.ter_set( position, oter_type_bridgehead_ground->get_rotated( facing ) );
            om.ter_set( position + tripoint::above, oter_type_bridgehead_ramp->get_rotated( facing ) );
            return;
        }
    }
    if( !om.ter( position )->is_road() && !ctx.shore_wet_at( om.world(), position ) &&
        !placements.count( position ) && ctx.connection.pick_subtype_for( om.ter( position ) ) ) {
        om.ter_set( position, north_america::wide_highway_flank( vertical ) );
    }
}

void stamp_wide_highways_and_services( overmap &om, const atlas_road_context &ctx,
                                       const std::unordered_map<tripoint_om_omt, overmap_special_id> &placements )
{
    std::vector<unsigned char> owned_footprint;
    std::vector<north_america::wide_bridge_cell> owned_bridges;
    if( ctx.split_highway_footprint ) {
        owned_footprint = north_america::wide_highway_footprint(
                              om.world(), ctx.origin, OMAPX, OMAPY, ctx.mapped_highways, ctx.generate_city_streets );
        owned_bridges = north_america::wide_bridge_footprint(
                            om.world(), ctx.origin, OMAPX, OMAPY, ctx.mapped_highways,
                            ctx.generate_city_streets, owned_footprint );
    } else {
        owned_footprint.resize( OMAPX * OMAPY );
        owned_bridges.resize( OMAPX * OMAPY );
        for( int row = 0; row < OMAPY; ++row ) {
            const std::size_t src_row = ( row + 1 ) * ( OMAPX + 2 ) + 1;
            const std::size_t dst_row = row * OMAPX;
            std::copy_n( ctx.halo_footprint.data() + src_row, OMAPX,
                         owned_footprint.data() + dst_row );
            std::copy_n( ctx.halo_bridges.data() + src_row, OMAPX,
                         owned_bridges.data() + dst_row );
        }
    }
    const auto highway_sites = ctx.mapped_highways ?
                               north_america::highway_services(
                                   om.world(), ctx.origin, OMAPX, OMAPY, ctx.generate_city_streets ) :
                               std::vector<north_america::highway_service_site> {};
    std::unordered_set<tripoint_om_omt> service_lots;
    for( const north_america::highway_service_site &site : highway_sites ) {
        for( const point_abs_omt &lot : site.lots ) {
            const point local = lot.raw() - ctx.origin.raw();
            service_lots.insert( tripoint_om_omt( local.x, local.y, 0 ) );
        }
    }
    for( int row = 0; row < OMAPY; ++row ) {
        for( int column = 0; column < OMAPX; ++column ) {
            const unsigned char cell = owned_footprint[row * OMAPX + column];
            const tripoint_om_omt position( column, row, 0 );
            const north_america::wide_bridge_cell &bridge = owned_bridges[row * OMAPX + column];
            if( !service_lots.count( position ) && ( cell || bridge.present ) ) {
                stamp_atlas_highway_cell( om, ctx, owned_bridges, placements, position, cell, bridge );
            }
        }
    }
    if( !ctx.mapped_highways ) {
        return;
    }
    for( const north_america::highway_service_site &site : highway_sites ) {
        const overmap_special_id &service = site.building;
        if( !service.is_valid() ) {
            continue;
        }
        const point offset = site.position.raw() - ctx.origin.raw();
        const tripoint_om_omt position( offset.x, offset.y, 0 );
        const om_direction::type facing = site.facing.x > 0 ? om_direction::type::east :
                                          site.facing.x < 0 ? om_direction::type::west :
                                          site.facing.y > 0 ? om_direction::type::south : om_direction::type::north;
        if( om.can_place_special( *service, position, facing, false ) ) {
            om.place_special( *service, position, facing, om.get_nearest_city( position ), false, false );
        }
    }
}

} // namespace

bool overmap::is_far_from_city( const tripoint_om_omt &p ) const
{
    constexpr int clearance = 12;
    const point_abs_omt absolute = project_combine( pos(), p.xy() );
    if( north_america::active( world() ) &&
        north_america::in_urban_footprint( absolute, clearance - 1 ) ) {
        return false;
    }
    return !is_in_city( p ) && std::none_of( cities.begin(), cities.end(), [&]( const city & c ) {
        return square_dist( c.pos.raw(), p.xy().raw() ) < c.size + clearance;
    } );
}

std::vector<tripoint_om_omt> overmap::place_atlas_start_special( const overmap_special &special,
        const tripoint_om_omt &site, om_direction::type rotation )
{
    const std::vector<overmap_special_locations> footprint = special.required_locations();
    const auto blocks_placement = [&]( const overmap_special_locations & tile ) {
        const tripoint_om_omt p = site + om_direction::rotate( tile.p, rotation );
        if( !inbounds( p, 2 ) || overmap_special_placements.count( p ) ) {
            return true;
        }
        const oter_id &terrain = ter( p );
        return terrain->is_road() || terrain->is_highway_reserved() ||
               ( !tile.can_be_placed_on( terrain ) &&
                 !ccb::internal::overmap_split::can_place_on_atlas_wilderness_lot(
                     *this, tile, p, terrain ) &&
                 ( !tile.allow_default_terrain || p.z() == 0 ||
                   terrain != get_default_terrain( p.z() ) ) );
    };
    if( !inbounds( site, 2 ) || std::any_of( footprint.begin(), footprint.end(), blocks_placement ) ||
        special.score_rotation_at( *this, site, rotation ) < 0 ||
        !can_place_special( special, site, rotation, true ) ) {
        return {};
    }
    return place_special( special, site, rotation, get_nearest_city( site ), true, false );
}

tripoint_om_omt overmap::place_outskirts_shelter()
{
    if( !overmap_special_Evac_Shelter.is_valid() ) {
        return tripoint_om_omt::invalid;
    }
    const overmap_special &shelter = overmap_special_Evac_Shelter.obj();
    const std::vector<overmap_special_locations> footprint = shelter.required_locations();
    const tripoint_om_omt midpoint( OMAPX / 2, OMAPY / 2, 0 );
    const city &nearest = get_nearest_city( midpoint );
    const point_om_omt center = nearest ? nearest.pos : midpoint.xy();
    const bool check_road_overlap = north_america::active( world() ) &&
                                    ( settings->place_roads || settings->overmap_highway.has_value() ||
                                      ( settings->city_spec && settings->get_settings_city().city_size > 0 ) );
    const bool mapped_roads = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt base = coords::project_to<coords::omt>( pos() );
    for( int radius = 0; radius < std::max( OMAPX, OMAPY ); ++radius ) {
        for( const point_om_omt &site : closest_points_first( center, radius, radius ) ) {
            const tripoint_om_omt p( site, 0 );
            if( !inbounds( p, 2 ) || !overmap_location_wilderness->test( ter( p ) ) ||
                !is_far_from_city( p ) ) {
                continue;
            }
            const om_direction::type best = best_shelter_rotation_at(
                                                *this, shelter, footprint, p, check_road_overlap,
                                                mapped_roads, city_streets, base, overmap_special_placements );
            if( best != om_direction::type::invalid &&
                !place_special( shelter, p, best, get_nearest_city( p ), true, false ).empty() ) {
                return p;
            }
        }
    }
    return tripoint_om_omt::invalid;
}

void overmap::place_atlas_campuses( const std::vector<north_america::road_cell> &network,
                                    const std::vector<north_america::terrain> &coast )
{
    const std::vector<point_abs_omt> &sites = north_america::public_campuses_in( pos() );
    if( sites.empty() || !overmap_special_atlas_public_university.is_valid() ) {
        return;
    }
    const overmap_special &campus = *overmap_special_atlas_public_university;
    const point_abs_omt origin = global_base_point();
    const bool mapped = settings->place_roads || settings->overmap_highway.has_value();
    const bool arterials = settings->city_spec && settings->get_settings_city().city_size > 0;
    const std::vector<unsigned char> main_roads =
        north_america::wide_highway_footprint( world(), origin, OMAPX, OMAPY, mapped, arterials );
    const std::vector<overmap_special_locations> footprint = campus.required_locations();
    for( const point_abs_omt &site : sites ) {
        const point_om_omt center( ( site - origin ).raw() - point( 7, 4 ) );
        for( const point_om_omt &corner : closest_points_first( center, 45 ) ) {
            const tripoint_om_omt start( corner, 0 );
            if( !inbounds( start, 2 ) || !inbounds( start + point( 16, 9 ), 2 ) ) {
                continue;
            }
            const bool occupied = std::any_of( footprint.begin(), footprint.end(),
            [&]( const overmap_special_locations & place ) {
                const tripoint_om_omt tile = start + place.p;
                if( overmap_special_placements.count( tile ) ) {
                    return true;
                }
                if( tile.z() != 0 ) {
                    return false;
                }
                const int index = tile.y() * OMAPX + tile.x();
                return coast[( tile.y() + 1 ) * ( OMAPX + 2 ) + tile.x() + 1] != north_america::terrain::land ||
                       ( mapped && ( network[index].mapped_connections ||
                                     network[index].arterial_connections ||
                                     network[index].street_connections ||
                                     main_roads[index] ) );
            } );
            if( !occupied && can_place_special( campus, start, om_direction::type::north, false ) ) {
                place_special( campus, start, om_direction::type::north, get_nearest_city( start ),
                               false, false );
                break;
            }
        }
    }
}

void overmap::place_atlas_roads( const std::vector<north_america::road_cell> &network,
                                 const std::vector<north_america::terrain> &coast )
{
    if( atlas_road_reservations.empty() ) {
        atlas_road_reservations = settings->place_roads || settings->overmap_highway ?
                                  north_america::mapped_road_footprint( global_base_point(), OMAPX, OMAPY,
                                          settings->place_roads ? 0 : 4 ) :
                                  std::vector<bool>( OMAPX * OMAPY, false );
    }
    const overmap_connection_id &connection_id =
        settings->overmap_connection.inter_city_road_connection;
    std::vector<tripoint_om_omt> &out = connections_out[connection_id];
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const bool mapped_highways = settings->place_roads || settings->overmap_highway.has_value();
    const bool split_fp = mapped_highways && city_streets;
    const point_abs_omt origin = project_to<coords::omt>( pos() );
    std::vector<unsigned char> halo_fp;
    std::vector<north_america::wide_bridge_cell> halo_br;
    if( mapped_highways || city_streets ) {
        halo_fp = north_america::wide_highway_footprint(
                      world(), origin - point::south_east, OMAPX + 2, OMAPY + 2,
                      split_fp ? true : mapped_highways, split_fp ? false : city_streets );
        halo_br = north_america::wide_bridge_footprint(
                      world(), origin - point::south_east, OMAPX + 2, OMAPY + 2,
                      mapped_highways, city_streets, halo_fp );
    }
    const atlas_road_context ctx{
        origin, network, coast, *connection_id, city_streets, mapped_highways,
        split_fp, std::move( halo_fp ), std::move( halo_br )
    };
    const auto can_build_street = [&]( const tripoint_om_omt & p ) {
        return !ctx.shore_wet_at( world(), p ) && !overmap_special_placements.count( p ) &&
               ctx.connection.pick_subtype_for( ter( p ) );
    };
    std::vector<std::size_t> placed_links( OMAPX * OMAPY, 0 );
    std::vector<bool> blocked_stub( OMAPX * OMAPY, false );
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const auto &tile = network[y * OMAPX + x];
            if( !tile.connections ) {
                continue;
            }
            const tripoint_om_omt p( x, y, 0 );
            const bool mapped = settings->place_roads ||
                                ( settings->overmap_highway && tile.lanes >= 4 );
            atlas_road_reservations[y * OMAPX + x] = atlas_road_reservations[y * OMAPX + x] ||
                    ( mapped && tile.mapped_connections != 0 ) || ctx.on_highway( p );
            std::size_t links = collect_mapped_tile_links( ctx, tile, p, mapped );
            if( place_atlas_bridge_or_head( *this, ctx, tile, p, mapped, links, blocked_stub ) ) {
                for( const om_direction::type direction : om_direction::all ) {
                    if( om_lines::has_segment( links, direction ) &&
                        !inbounds( p + om_direction::displace( direction ) ) &&
                        std::find( out.begin(), out.end(), p ) == out.end() ) {
                        out.push_back( p );
                    }
                }
                continue;
            }
            if( !links && !can_build_street( p ) && !ctx.viaduct_underpass( p ) ) {
                continue;
            }
            const bool urban_tile = city_streets &&
                                    north_america::in_urban_footprint( origin + p.xy().raw() );
            if( links && tile.mapped_connections == 0 && !ctx.has_grade_separation( p ) &&
                !ctx.viaduct_underpass( p ) && !overmap_special_placements.count( p ) &&
                ( urban_tile || ( links & ( links - 1 ) ) == 0 ) &&
                ctx.shore_wet_at( world(), p ) ) {
                continue;
            }
            links = collect_atlas_street_links( *this, ctx, tile, p, links,
                                                overmap_special_placements, blocked_stub );
            if( links ) {
                placed_links[y * OMAPX + x] = links;
            }
        }
    }
    prune_dangling_road_arms( *this, network, overmap_special_placements, placed_links, blocked_stub );
    prune_blocked_street_stubs( *this, ctx, overmap_special_placements, placed_links, blocked_stub );
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const std::size_t links = placed_links[y * OMAPX + x];
            if( !links ) {
                continue;
            }
            const tripoint_om_omt p( x, y, 0 );
            ter_set( p, oter_type_road->get_linear( links ) );
            for( const om_direction::type direction : om_direction::all ) {
                if( om_lines::has_segment( links, direction ) &&
                    !inbounds( p + om_direction::displace( direction ) ) &&
                    std::find( out.begin(), out.end(), p ) == out.end() ) {
                    out.push_back( p );
                }
            }
        }
    }
    if( mapped_highways || city_streets ) {
        stamp_wide_highways_and_services( *this, ctx, overmap_special_placements );
    }
}
