#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "sim/world/world_runtime.h"

namespace
{

const vpart_location_id vpart_location_engine_block( "engine_block" );

std::pair<double, double> rotate_mount_exact_m( const int grid_scale, const units::angle &dir,
        const point_rel_ms &pivot, const point_rel_ms &p )
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    const double dx = static_cast<double>( p.x() - pivot.x() ) * inv_scale;
    const double dy = static_cast<double>( p.y() - pivot.y() ) * inv_scale;
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    return { dx *c - dy * s, dx *s + dy * c };
}

int round_tile_coord( const double val )
{
    return val >= 0.0
           ? static_cast<int>( std::floor( val + 0.5 + 1e-7 ) )
           : -static_cast<int>( std::floor( -val + 0.5 + 1e-7 ) );
}

std::string_view strip_variant_base_prefix( const vpart_info &vpi, const std::string &variant,
        bool &had_full_prefix )
{
    had_full_prefix = false;
    std::string_view base( variant );
    for( const auto &[prefix, label] : vpi.variants_bases ) {
        ( void )label;
        if( prefix.empty() || base.size() <= prefix.size() ) {
            continue;
        }
        if( base.compare( 0, prefix.size(), prefix ) == 0 && base[prefix.size()] == '_' ) {
            if( prefix == "full" ) {
                had_full_prefix = true;
            }
            base.remove_prefix( prefix.size() + 1 );
            return base;
        }
    }
    constexpr std::string_view full_prefix = "full_";
    if( base.size() > full_prefix.size() &&
        base.compare( 0, full_prefix.size(), full_prefix ) == 0 ) {
        had_full_prefix = true;
        base.remove_prefix( full_prefix.size() );
    }
    return base;
}

bool sv_starts_with( const std::string_view s, const std::string_view prefix )
{
    return s.size() >= prefix.size() && s.compare( 0, prefix.size(), prefix ) == 0;
}

std::optional<point> find_underlying_structure_size( const vehicle &veh, const point_rel_ms &mount,
        const int mount_level )
{
    const auto it = veh.relative_parts.find( mount );
    if( it == veh.relative_parts.end() ) {
        return std::nullopt;
    }
    for( const int idx : it->second ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.mount_level != mount_level ) {
            continue;
        }
        if( vp.info().location == ccb::internal::vehicle_split::vpart_location_structure ) {
            return veh.effective_sub_size( vp );
        }
    }
    return std::nullopt;
}

void apply_variant_orientation_rules( const vehicle &veh, const point_rel_ms &mount,
                                      const int mount_level, const vpart_info &vpi,
                                      const std::string &variant, point &sz )
{
    // Priority 2: explicit variant metadata (sub_size / swap_axes).
    const auto vit = vpi.variants.find( variant );
    if( vit != vpi.variants.end() ) {
        if( vit->second.sub_size.has_value() ) {
            sz = *vit->second.sub_size;
            return;
        }
        if( vit->second.swap_axes ) {
            std::swap( sz.x, sz.y );
            return;
        }
    }

    // Priority 3: deterministic orientation rules. Never flip wheels.
    if( sz.x == sz.y || vpi.has_flag( VPFLAG_WHEEL ) ) {
        return;
    }

    bool had_full_prefix = false;
    const std::string_view base = strip_variant_base_prefix( vpi, variant, had_full_prefix );

    if( base.empty() ) {
        if( vpi.location == ccb::internal::vehicle_split::vpart_location_structure ) {
            return;
        }
        const std::optional<point> frame_sz =
            find_underlying_structure_size( veh, mount, mount_level );
        if( frame_sz && ( ( frame_sz->x > frame_sz->y && sz.x < sz.y ) ||
                          ( frame_sz->y > frame_sz->x && sz.x > sz.y ) ) ) {
            std::swap( sz.x, sz.y );
        }
        return;
    }

    if( sz.x < sz.y ) {
        const bool is_explicit_vertical =
            sv_starts_with( base, "vertical" ) ||
            base == "left" || base == "right" ||
            base == "nw_edge" || base == "ne_edge" ||
            base == "sw_edge" || base == "se_edge" ||
            ( had_full_prefix && ( base == "wheel_left" || base == "wheel_right" ) );
        if( is_explicit_vertical ) {
            std::swap( sz.x, sz.y );
        }
    } else if( sz.x > sz.y ) {
        const bool is_explicit_horizontal =
            sv_starts_with( base, "horizontal" ) ||
            base == "front" || base == "rear" ||
            sv_starts_with( base, "cover" );
        if( is_explicit_horizontal ) {
            std::swap( sz.x, sz.y );
        }
    }
}

void apply_thin_frame_narrowing( const vehicle &veh, const point_rel_ms &mount,
                                 const int mount_level, const vpart_info &vpi,
                                 point &sz )
{
    if( vpi.location == ccb::internal::vehicle_split::vpart_location_structure ||
        !vpi.has_flag( VPFLAG_OBSTACLE ) ||
        std::min( sz.x, sz.y ) <= 2 ) {
        return;
    }
    if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) || vpi.has_flag( VPFLAG_AISLE ) ||
        vpi.has_flag( "ENGINE_HOOD" ) || vpi.has_flag( "WINDSHIELD" ) ) {
        return;
    }
    const std::optional<point> frame_sz = find_underlying_structure_size( veh, mount, mount_level );
    if( !frame_sz ) {
        return;
    }
    if( frame_sz->x <= 2 && ( frame_sz->y <= 2 || sz.y >= sz.x ) ) {
        sz.x = std::min( sz.x, std::max( 1, frame_sz->x ) );
    }
    if( frame_sz->y <= 2 && ( frame_sz->x <= 2 || sz.x >= sz.y ) ) {
        sz.y = std::min( sz.y, std::max( 1, frame_sz->y ) );
    }
}

int cargo_priority_tier( const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    if( vpi.has_flag( "DOOR" ) || vpi.has_flag( "BOARD_INTERNAL" ) ) {
        return 1;
    }
    if( ( vpi.has_flag( VPFLAG_AISLE ) && !vpi.has_flag( "LOCKABLE_CARGO" ) ) ||
        vpi.has_flag( "PROTRUSION" ) ) {
        return 2;
    }
    if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ) {
        return 3;
    }
    return 4;
}

void collect_cargo_indices( const vehicle &veh, const std::vector<int> &candidates,
                            const int min_tier, const bool include_cleaner,
                            const bool skip_locked, std::vector<int> &result )
{
    for( const int idx : candidates ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &vp = veh.parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() || !vp.info().has_flag( VPFLAG_CARGO ) ) {
            continue;
        }
        if( !include_cleaner && vp.is_cleaner_on() ) {
            continue;
        }
        if( cargo_priority_tier( vp ) < min_tier ) {
            continue;
        }
        if( skip_locked && veh.is_part_locked_or_covered( idx, nullptr, true ) ) {
            continue;
        }
        if( std::find( result.begin(), result.end(), idx ) == result.end() ) {
            result.push_back( idx );
        }
    }
}

bool target_tile_has_locked_door( const vehicle &veh, const tripoint_rel_ms &tile_pos,
                                  const int mount_level )
{
    for( const int idx : veh.parts_at_world_tile( tile_pos ) ) {
        if( idx < 0 || idx >= static_cast<int>( veh.parts.size() ) ) {
            continue;
        }
        const vehicle_part &tp = veh.parts[idx];
        if( tp.removed || tp.is_fake || !tp.is_available() || tp.mount_level != mount_level ) {
            continue;
        }
        if( tp.locked && !tp.open && tp.info().has_flag( "LOCKABLE_DOOR" ) &&
            !veh.has_broken_window_for_part( idx ) ) {
            return true;
        }
    }
    return false;
}

point inward_door_normal_step( const vehicle &veh, const vehicle_part &door_vp,
                               const double center_x, const double center_y,
                               const double half_len, const double half_wid )
{
    const double rel_x = static_cast<double>( door_vp.mount.x() ) - center_x;
    const double rel_y = static_cast<double>( door_vp.mount.y() ) - center_y;
    const point esz = veh.effective_sub_size( door_vp );
    bool is_side_door = false;
    if( esz.x > esz.y ) {
        is_side_door = true;
    } else if( esz.y > esz.x ) {
        is_side_door = false;
    } else {
        is_side_door = ( std::abs( rel_y ) / half_wid ) > ( std::abs( rel_x ) / half_len );
    }
    if( is_side_door ) {
        if( std::abs( rel_y ) <= 0.5 ) {
            return point::zero;
        }
        return point( 0, rel_y > 0.0 ? -veh.grid_scale : veh.grid_scale );
    }
    if( std::abs( rel_x ) <= 0.5 ) {
        return point::zero;
    }
    return point( rel_x <= 0.0 ? veh.grid_scale : -veh.grid_scale, 0 );
}

void try_collect_door_step_cargo( const vehicle &veh, const vehicle_part &door_vp,
                                  const tripoint_rel_ms &precalc_pos, const point &step,
                                  const bool include_cleaner, std::vector<int> &result )
{
    const tripoint_rel_ms inward_precalc(
        vehicle::rotate_mount_to_tile( veh.grid_scale, veh.face.dir(), veh.pivot_anchor[0],
                                       door_vp.mount + step ),
        door_vp.mount_level );
    if( inward_precalc == precalc_pos || rl_dist( precalc_pos, inward_precalc ) > 1 ) {
        return;
    }
    if( target_tile_has_locked_door( veh, inward_precalc, door_vp.mount_level ) ) {
        return;
    }
    collect_cargo_indices( veh, veh.parts_at_world_tile( inward_precalc ), 4,
                           include_cleaner, true, result );
}

void collect_open_door_forwarded_cargo( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
                                        const point_rel_ms &mount_min,
                                        const point_rel_ms &mount_max,
                                        const bool include_cleaner, std::vector<int> &result )
{
    const bool valid_bounds = mount_min.x() <= mount_max.x() && mount_min.y() <= mount_max.y();
    const double center_x = valid_bounds ? 0.5 * ( mount_min.x() + mount_max.x() ) : 0.0;
    const double center_y = valid_bounds ? 0.5 * ( mount_min.y() + mount_max.y() ) : 0.0;
    const double half_len = valid_bounds ? std::max( 1.0, 0.5 * ( mount_max.x() - mount_min.x() ) )
                            : 1.0;
    const double half_wid = valid_bounds ? std::max( 1.0, 0.5 * ( mount_max.y() - mount_min.y() ) )
                            : 1.0;
    for( const int idx : veh.parts_at_world_tile( precalc_pos ) ) {
        const vehicle_part &door_vp = veh.parts[idx];
        if( door_vp.removed || door_vp.is_fake ||
            ( !door_vp.is_broken() && door_vp.open == 0 ) ) {
            continue;
        }
        const vpart_info &dvpi = door_vp.info();
        if( !dvpi.has_flag( "DOOR" ) || dvpi.has_flag( "CABIN_WINDOW" ) ) {
            continue;
        }
        const point step = inward_door_normal_step( veh, door_vp, center_x, center_y,
                           half_len, half_wid );
        if( step != point::zero ) {
            try_collect_door_step_cargo( veh, door_vp, precalc_pos, step,
                                         include_cleaner, result );
        }
    }
}


int score_world_tile_part( const vehicle &veh, const int test_index,
                           const tripoint_rel_ms &precalc_pos )
{
    const vehicle_part &vp = veh.parts[test_index];
    const vpart_info &vpi = vp.info();
    int score = vpi.location->z_order * 1000;
    if( !vp.is_broken() ) {
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) ) {
            score += vp.open ? 650 : 350;
        } else if( vpi.has_flag( VPFLAG_CONTROLS ) ) {
            score += 450;
        } else if( vpi.has_flag( VPFLAG_WINDOW ) ) {
            score += 320;
        } else if( vpi.has_flag( VPFLAG_WHEEL ) ) {
            score += 240;
        } else if( vpi.has_flag( VPFLAG_SHELL ) ) {
            score += 280;
        } else if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ) {
            score += 200;
        }
    }
    const double dist = std::hypot( vp.world_offset[0].x - precalc_pos.x(),
                                    vp.world_offset[0].y - precalc_pos.y() );
    return score - static_cast<int>( std::lround( dist * 100.0 ) );
}

void apply_world_tile_contour( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
                               const vpart_info &vpi, vpart_display &ret )
{
    if( !veh.is_subtile() || ret.is_open || ret.is_broken ||
        ( !vpi.has_flag( VPFLAG_SHELL ) && !vpi.has_flag( VPFLAG_ROOF ) ) ) {
        return;
    }
    const bool has_n = !veh.parts_at_world_tile( precalc_pos + point::north ).empty();
    const bool has_s = !veh.parts_at_world_tile( precalc_pos + point::south ).empty();
    const bool has_w = !veh.parts_at_world_tile( precalc_pos + point::west ).empty();
    const bool has_e = !veh.parts_at_world_tile( precalc_pos + point::east ).empty();
    const int deg = static_cast<int>( std::lround( units::to_degrees( veh.face.dir() ) ) ) % 180;
    const bool diagonal = ( deg >= 25 && deg <= 65 ) || ( deg >= 115 && deg <= 155 );
    if( !has_n && has_s && !has_w && has_e ) {
        ret.symbol_curses = LINE_OXXO;
    } else if( !has_n && has_s && has_w && !has_e ) {
        ret.symbol_curses = LINE_OOXX;
    } else if( has_n && !has_s && !has_w && has_e ) {
        ret.symbol_curses = LINE_XXOO;
    } else if( has_n && !has_s && has_w && !has_e ) {
        ret.symbol_curses = LINE_XOOX;
    } else if( ( !has_n || !has_s ) && has_w && has_e ) {
        ret.symbol_curses = LINE_OXOX;
    } else if( ( !has_w || !has_e ) && has_n && has_s ) {
        ret.symbol_curses = LINE_XOXO;
    } else if( diagonal && !( has_n && has_s && has_w && has_e ) ) {
        ret.symbol_curses = static_cast<unsigned char>( deg < 90 ? '\\' : '/' );
    }
}

void apply_world_tile_colors( const vehicle &veh, const std::vector<int> &tile_parts,
                              const vehicle_part &vp, const bool in_vehicle,
                              const bool include_fake, vpart_display &ret )
{
    int max_blood = vp.blood;
    for( const int idx : tile_parts ) {
        const vehicle_part &tp = veh.parts[idx];
        if( tp.removed || ( !include_fake && tp.is_fake ) || veh.part_hidden_by_hood( idx ) ) {
            continue;
        }
        const vpart_info &tvpi = tp.info();
        max_blood = std::max( max_blood, tp.blood );
        if( !in_vehicle && !tp.open && tvpi.has_flag( VPFLAG_SHELL ) && !tp.is_broken() ) {
            ret.color = tvpi.color;
        }
        if( tvpi.has_flag( VPFLAG_CARGO ) && !tp.is_broken() && !veh.get_items( tp ).empty() ) {
            ret.has_cargo = true;
        }
    }
    if( options_manager::get_option<bool>(
            veh.world() != nullptr ? veh.world()->options() : nullptr, "VEHICLE_ARMOR_COLOR" ) ) {
        for( const int idx : tile_parts ) {
            const vehicle_part &tp = veh.parts[idx];
            if( !tp.removed && !tp.is_broken() && tp.info().has_flag( VPFLAG_ARMOR ) ) {
                ret.color = tp.info().color;
                break;
            }
        }
    }
    if( max_blood > 200 ) {
        ret.color = c_red;
    } else if( max_blood > 0 ) {
        ret.color = c_light_red;
    }
    if( ret.has_cargo ) {
        ret.color = invert_color( ret.color );
    }
}

vehicle_part_sprite build_sprite_entry( const vehicle &veh, const int index,
                                        const bool roof, const bool use_tint,
                                        const std::uint8_t roof_neighbor_mask )
{
    namespace rp = ccb::domains::vehicles::render_plan;

    const vehicle_part &vp = veh.part( index );
    const vpart_info &info = vp.info();
    const rp::render_layer layer = rp::classify_part_layer( info );
    const int sub_priority = rp::compute_part_sub_priority( info, layer );

    vehicle_part_sprite entry;
    entry.id = info.id;
    entry.subtile = vp.open && info.has_flag( VPFLAG_OPENABLE ) ? open_ :
                    vp.is_broken() ? broken : 0;

    const units::angle orientation = vp.direction;
    entry.rotation = angle_to_dir4( veh.face.dir() - 270_degrees + orientation );
    entry.exact_angle_deg = units::to_degrees( veh.face.dir() - 270_degrees + orientation );

    if( layer == rp::render_layer::on_roof ) {
        entry.z_order = std::max( info.location->z_order, 9 );
    } else if( layer == rp::render_layer::roof_deck || info.is_illumination_part() ) {
        entry.z_order = std::max( info.location->z_order, 8 );
    } else if( layer == rp::render_layer::interior_high ) {
        entry.z_order = std::max( info.location->z_order, 7 );
    } else {
        entry.z_order = info.location->z_order;
    }
    entry.render_layer_z = static_cast<int>( layer ) * 10 + sub_priority;

    entry.offset_x = vp.world_offset[0].x - vp.precalc[0].x();
    entry.offset_y = vp.world_offset[0].y - vp.precalc[0].y();
    entry.local_mount_x = vp.mount.x();
    entry.local_mount_y = vp.mount.y();
    entry.is_point_accessory = rp::is_point_accessory_part( info );
    entry.is_emissive =
        info.is_illumination_part() && vp.enabled && !vp.is_broken() && !vp.power_disabled;
    entry.roof_neighbor_mask = roof_neighbor_mask;

    // Linear physical scaling: eff_size / grid_scale.
    // When vp.direction rotates the sprite by 90/270 deg, use unrotated info.sub_size so rotation
    // and scale axes are not swapped twice.
    const bool rotated_90 = std::abs( units::sin( orientation ) ) > 0.5;
    const point size = rotated_90 ? info.sub_size : veh.effective_sub_size( vp );
    const float grid_f = static_cast<float>( veh.is_subtile() ? std::max( 1, veh.grid_scale ) : 8 );
    float sx = static_cast<float>( size.y ) / grid_f;
    float sy = static_cast<float>( size.x ) / grid_f;
    if( entry.is_point_accessory ) {
        const float min_dim = std::min( sx, sy );
        if( min_dim > 0.0f && min_dim < 0.375f ) {
            const float factor = 0.375f / min_dim;
            sx *= factor;
            sy *= factor;
        }
    }
    entry.scale_x = sx;
    entry.scale_y = sy;

    entry.is_roof = roof;
    entry.has_cargo = info.has_flag( VPFLAG_CARGO ) && !veh.get_items( vp ).empty() &&
                      ( !info.has_flag( "ENGINE_HOOD" ) || vp.open || vp.is_broken() );
    entry.variant = vp.variant;
    entry.carried_furn = vp.get_base().get_var( "tied_down_furniture" );
    if( use_tint && !info.suppresses_body_paint_tint() ) {
        entry.tint = info.default_tint_color;
        if( vp.has_custom_color() ) {
            entry.tint = vp.get_color( true ).fg;
        }
    }
    return entry;
}

} // namespace

namespace ccb::domains::vehicles::subtile
{

point_rel_ms rotate_mount_to_tile( int grid_scale, const units::angle &dir,
                                   const point_rel_ms &pivot, const point_rel_ms &p )
{
    const auto [wx, wy] = rotate_mount_exact_m( grid_scale, dir, pivot, p );
    return point_rel_ms( round_tile_coord( wx ), round_tile_coord( wy ) );
}

rl_vec2d coord_translate_exact( const vehicle &veh, const units::angle &dir,
                                const point_rel_ms &pivot, const point_rel_ms &p )
{
    const auto [wx, wy] = rotate_mount_exact_m( veh.grid_scale, dir, pivot, p );
    return rl_vec2d( static_cast<float>( wx ), static_cast<float>( wy ) );
}

point effective_sub_size( const vehicle &veh, const point_rel_ms &mount,
                          const vpart_info &vpi, const std::string &variant,
                          int mount_level )
{
    point sz = vpi.sub_size;
    if( !veh.is_subtile() || vpi.has_flag( "PROTRUSION" ) ) {
        return sz;
    }
    apply_variant_orientation_rules( veh, mount, mount_level, vpi, variant, sz );
    apply_thin_frame_narrowing( veh, mount, mount_level, vpi, sz );
    return sz;
}

void rebuild_world_tile_parts( vehicle &veh )
{
    veh.world_tile_parts.clear();
    for( int i = 0; i < static_cast<int>( veh.parts.size() ); ++i ) {
        const vehicle_part &vp = veh.parts[i];
        if( vp.removed || ( vp.is_fake && !vp.is_active_fake ) ) {
            continue;
        }
        veh.world_tile_parts[vp.precalc[0]].push_back( i );
    }
    for( auto &[tile, indices] : veh.world_tile_parts ) {
        ( void )tile;
        std::sort( indices.begin(), indices.end(), [&veh]( int a, int b ) {
            return veh.parts[a].info().location->list_order < veh.parts[b].info().location->list_order;
        } );
    }
    refresh_subtile_tile_cells( veh );
}

int part_displayed_at_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
                                  bool include_fake, bool below_roof, bool roof )
{
    const std::vector<int> &parts_in_tile = veh.parts_at_world_tile( precalc_pos );
    if( parts_in_tile.empty() ) {
        return -1;
    }
    bool in_vehicle = !roof;
    if( roof && veh.world() != nullptr && veh.world()->primary_character() != nullptr ) {
        in_vehicle = veh.is_passenger( *veh.world()->primary_character() );
    }
    int best_idx = -1;
    int best_score = INT_MIN;
    for( const int test_index : parts_in_tile ) {
        const vehicle_part &vp = veh.parts[test_index];
        if( vp.removed || ( !include_fake && vp.is_fake ) || veh.part_hidden_by_hood( test_index ) ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const bool is_roof_part =
            ccb::domains::vehicles::render_plan::is_roof_layer(
                ccb::domains::vehicles::render_plan::classify_part_layer( vpi ) );
        if( in_vehicle && is_roof_part ) {
            continue;
        }
        if( !below_roof && !is_roof_part ) {
            continue;
        }
        const int z_order = vpi.location->z_order;
        if( z_order < 0 ) {
            continue;
        }
        const int score = score_world_tile_part( veh, test_index, precalc_pos );
        if( score > best_score ) {
            best_score = score;
            best_idx = test_index;
        }
    }
    return best_idx;
}

vpart_display get_display_of_world_tile( const vehicle &veh, const tripoint_rel_ms &precalc_pos,
        bool rotate, bool include_fake, bool below_roof, bool roof )
{
    const int part_idx = part_displayed_at_world_tile( veh, precalc_pos, include_fake,
                         below_roof, roof );
    if( part_idx < 0 ) {
        return {};
    }
    const vehicle_part &vp = veh.part( part_idx );
    if( vp.hidden ) {
        return {};
    }
    const vpart_info &vpi = vp.info();
    auto variant_it = vpi.variants.find( vp.variant );
    if( variant_it == vpi.variants.end() ) {
        variant_it = vpi.variants.find( vpi.variant_default );
    }
    if( variant_it == vpi.variants.end() ) {
        variant_it = vpi.variants.begin();
    }
    const vpart_variant &vv = variant_it->second;

    vpart_display ret( vp );
    ret.is_broken = vp.is_broken();
    ret.is_open = vp.open && vpi.has_flag( VPFLAG_OPENABLE );
    ret.color = ret.is_broken ? vpi.color_broken : vpi.color;
    if( ret.is_open ) {
        ret.symbol = '\'';
        ret.symbol_curses = '\'';
    } else {
        const units::angle direction = rotate ? 270_degrees - veh.face.dir() : 0_degrees;
        ret.symbol = vv.get_symbol( direction, ret.is_broken );
        ret.symbol_curses = vpart_variant::get_symbol_curses( ret.symbol );
    }

    apply_world_tile_contour( veh, precalc_pos, vpi, ret );
    bool in_vehicle = !roof;
    if( roof && veh.world() != nullptr && veh.world()->primary_character() != nullptr ) {
        in_vehicle = veh.is_passenger( *veh.world()->primary_character() );
    }
    apply_world_tile_colors( veh, veh.parts_at_world_tile( precalc_pos ), vp, in_vehicle,
                             include_fake, ret );
    return ret;
}

std::vector<vehicle_part_sprite> build_subtile_sprites( const vehicle &veh,
        const tripoint_rel_ms &world_rel, bool include_roof )
{
    namespace rp = ccb::domains::vehicles::render_plan;

    const std::vector<int> &tile_parts = veh.parts_at_world_tile( world_rel );
    const auto covered_by_board = [&veh, &tile_parts]( const point_rel_ms & mount ) {
        return std::any_of( tile_parts.begin(), tile_parts.end(), [&veh, mount]( int index ) {
            const vehicle_part &cover = veh.part( index );
            const vpart_info &info = cover.info();
            return !cover.removed && !cover.is_fake && !cover.is_broken() && cover.mount == mount &&
                   !info.has_flag( VPFLAG_OPENABLE ) &&
                   ( info.has_flag( "HALF_BOARD" ) || info.has_flag( "FULL_BOARD" ) );
        } );
    };
    const bool use_tint = options_manager::get_option<bool>(
                              veh.world() != nullptr ? veh.world()->options() : nullptr, "VEHICLE_PART_COLOR" );

    std::shared_ptr<const rp::vehicle_render_plan> plan;
    const auto lookup_roof_mask = [&]( const int part_index ) -> std::uint8_t {
        if( !plan )
        {
            plan = veh.get_render_plan();
        }
        if( !plan )
        {
            return 0;
        }
        for( const rp::render_part_item &item : plan->items )
        {
            if( item.part_index == part_index ) {
                return item.roof_neighbor_mask;
            }
        }
        return 0;
    };

    std::vector<vehicle_part_sprite> result;
    result.reserve( tile_parts.size() );
    for( const int index : tile_parts ) {
        const vehicle_part &vp = veh.part( index );
        const vpart_info &info = vp.info();
        const rp::render_layer layer = rp::classify_part_layer( info );
        const bool roof = rp::is_roof_layer( layer );
        if( vp.removed || vp.is_fake || vp.hidden || !rp::should_include_part_in_visuals( info ) ||
            veh.part_hidden_by_hood( index ) || ( roof && !include_roof ) ||
            ( ( info.location == vpart_location_engine_block ||
                info.has_flag( VPFLAG_ALTERNATOR ) ) &&
              covered_by_board( vp.mount ) ) ) {
            continue;
        }
        const std::uint8_t mask =
            ( layer == rp::render_layer::roof_deck && !info.has_flag( VPFLAG_SHELL ) )
            ? lookup_roof_mask( index ) : 0;
        result.emplace_back( build_sprite_entry( veh, index, roof, use_tint, mask ) );
    }
    std::stable_sort( result.begin(), result.end(), []( const vehicle_part_sprite & a,
    const vehicle_part_sprite & b ) {
        if( a.render_layer_z != b.render_layer_z ) {
            return a.render_layer_z < b.render_layer_z;
        }
        const float area_a = a.scale_x * a.scale_y;
        const float area_b = b.scale_x * b.scale_y;
        if( std::abs( area_a - area_b ) > 1e-4f ) {
            return area_a > area_b;
        }
        const int abs_ya = std::abs( a.local_mount_y );
        const int abs_yb = std::abs( b.local_mount_y );
        if( abs_ya != abs_yb ) {
            return abs_ya < abs_yb;
        }
        if( a.local_mount_x != b.local_mount_x ) {
            return a.local_mount_x > b.local_mount_x;
        }
        return a.offset_y < b.offset_y;
    } );
    return result;
}

part_subtile_box local_part_box( const vehicle &veh, const vehicle_part &vp )
{
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    const point sz = veh.effective_sub_size( vp );
    const double cx = static_cast<double>( vp.mount.x() ) * inv_scale;
    const double cy = static_cast<double>( vp.mount.y() ) * inv_scale;
    const double hx = veh.is_subtile() ? std::max( 0.0625, sz.x / 16.0 ) : 0.5;
    const double hy = veh.is_subtile() ? std::max( 0.0625, sz.y / 16.0 ) : 0.5;
    return part_subtile_box{ cx - hx, cx + hx, cy - hy, cy + hy };
}

obb_2d part_world_obb( const vehicle &veh, const map &/*here*/, const vehicle_part &vp,
                       const tripoint_rel_ms &dp_veh )
{
    const double cos_a = units::cos( veh.pivot_rotation[1] );
    const double sin_a = units::sin( veh.pivot_rotation[1] );
    const point eff_sz = veh.effective_sub_size( vp );
    return obb_2d{
        static_cast<double>( veh.pos_abs().x() + dp_veh.x() ) + vp.world_offset[1].x,
        static_cast<double>( veh.pos_abs().y() + dp_veh.y() ) + vp.world_offset[1].y,
        cos_a, sin_a, -sin_a, cos_a,
        std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 ),
        std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 )
    };
}

bool obbs_overlap( const obb_2d &a, const obb_2d &b )
{
    const double dx = b.cx - a.cx;
    const double dy = b.cy - a.cy;
    const std::array<std::pair<double, double>, 4> axes = { {
            { a.ux, a.uy }, { a.vx, a.vy }, { b.ux, b.uy }, { b.vx, b.vy }
        }
    };
    for( const auto &[ax, ay] : axes ) {
        const double dist = std::abs( dx * ax + dy * ay );
        const double ra = a.hx * std::abs( a.ux * ax + a.uy * ay ) +
                          a.hy * std::abs( a.vx * ax + a.vy * ay );
        const double rb = b.hx * std::abs( b.ux * ax + b.uy * ay ) +
                          b.hy * std::abs( b.vx * ax + b.vy * ay );
        if( dist > ra + rb ) {
            return false;
        }
    }
    return true;
}

bool obb_overlaps_tile( const obb_2d &box, const tripoint_abs_ms &tile )
{
    const obb_2d tile_box {
        static_cast<double>( tile.x() ), static_cast<double>( tile.y() ),
        1.0, 0.0, 0.0, 1.0, 0.48, 0.48
    };
    return obbs_overlap( box, tile_box );
}

} // namespace ccb::domains::vehicles::subtile

point_rel_ms vehicle::rotate_mount_to_tile( const int grid_scale, const units::angle &dir,
        const point_rel_ms &pivot, const point_rel_ms &p )
{
    return ccb::domains::vehicles::subtile::rotate_mount_to_tile( grid_scale, dir, pivot, p );
}

rl_vec2d vehicle::coord_translate_exact( const units::angle &dir, const point_rel_ms &pivot,
        const point_rel_ms &p ) const
{
    return ccb::domains::vehicles::subtile::coord_translate_exact( *this, dir, pivot, p );
}

point vehicle::effective_sub_size( const point_rel_ms &mount, const vpart_info &vpi,
                                   const std::string &variant, int mount_level ) const
{
    return ccb::domains::vehicles::subtile::effective_sub_size( *this, mount, vpi, variant,
            mount_level );
}

point vehicle::effective_sub_size( const vehicle_part &vp ) const
{
    // Priority 1: explicit per-part direction at 90/270 deg swaps sub_size axes for non-square
    // parts while preserving PROTRUSION/WHEEL protection and thin-frame narrowing.
    if( std::abs( units::sin( vp.direction ) ) > 0.5 ) {
        const vpart_info &vpi = vp.info();
        point sz = vpi.sub_size;
        if( !is_subtile() || vpi.has_flag( "PROTRUSION" ) ) {
            return sz;
        }
        if( !vpi.has_flag( VPFLAG_WHEEL ) ) {
            std::swap( sz.x, sz.y );
        }
        apply_thin_frame_narrowing( *this, vp.mount, vp.mount_level, vpi, sz );
        return sz;
    }
    return effective_sub_size( vp.mount, vp.info(), vp.variant, vp.mount_level );
}

void vehicle::rebuild_world_tile_parts()
{
    ccb::domains::vehicles::subtile::rebuild_world_tile_parts( *this );
}

const std::vector<int> &vehicle::parts_at_world_tile( const tripoint_rel_ms &precalc_pos ) const
{
    static const std::vector<int> empty;
    const auto it = world_tile_parts.find( precalc_pos );
    return it != world_tile_parts.end() ? it->second : empty;
}

std::vector<int> vehicle::cargo_parts_at_world_tile( const tripoint_rel_ms &precalc_pos,
        const bool include_cleaner, const bool allow_open_door_forward ) const
{
    std::vector<int> result;
    collect_cargo_indices( *this, parts_at_world_tile( precalc_pos ), 0,
                           include_cleaner, false, result );
    // On sub-tile vehicles, an open or smashed tailgate or side luggage hatch accesses cargo
    // one grid step inward toward the vehicle center.
    if( result.empty() && allow_open_door_forward && is_subtile() ) {
        collect_open_door_forwarded_cargo( *this, precalc_pos, mount_min, mount_max,
                                           include_cleaner, result );
    }
    std::stable_sort( result.begin(), result.end(), [this]( const int a, const int b ) {
        const vehicle_part &pa = parts[a];
        const vehicle_part &pb = parts[b];
        if( pa.is_cleaner_on() != pb.is_cleaner_on() ) {
            return !pa.is_cleaner_on();
        }
        const int tier_a = cargo_priority_tier( pa );
        const int tier_b = cargo_priority_tier( pb );
        if( tier_a != tier_b ) {
            return tier_a > tier_b;
        }
        return pa.info().size > pb.info().size;
    } );
    return result;
}

int vehicle::part_displayed_at_world_tile( const tripoint_rel_ms &precalc_pos,
        bool include_fake, bool below_roof, bool roof ) const
{
    return ccb::domains::vehicles::subtile::part_displayed_at_world_tile(
               *this, precalc_pos, include_fake, below_roof, roof );
}

vpart_display vehicle::get_display_of_world_tile( const tripoint_rel_ms &precalc_pos,
        bool rotate, bool include_fake, bool below_roof, bool roof ) const
{
    return ccb::domains::vehicles::subtile::get_display_of_world_tile(
               *this, precalc_pos, rotate, include_fake, below_roof, roof );
}

vpart_display ccb::domains::vehicles::interaction::get_display_of_world_tile(
    const vehicle &veh_self, const tripoint_rel_ms &precalc_pos, bool rotate, bool include_fake,
    bool below_roof, bool roof )
{
    return veh_self.get_display_of_world_tile( precalc_pos, rotate, include_fake, below_roof, roof );
}

std::vector<vehicle_part_sprite> vehicle::get_subtile_sprites( const tripoint_rel_ms &world_rel,
        bool include_roof ) const
{
    return ccb::domains::vehicles::subtile::build_subtile_sprites( *this, world_rel, include_roof );
}
