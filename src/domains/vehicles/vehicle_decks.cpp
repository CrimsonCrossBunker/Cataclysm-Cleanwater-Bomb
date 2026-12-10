#include "domains/vehicles/vehicle.h"

#include <utility>

#include "domains/map/map.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

ret_val<void> ccb::domains::vehicles::topology::can_mount( const vehicle &veh_self,  const point_rel_ms &dp, const vpart_info &vpi )
{
    return ccb::domains::vehicles::topology::can_mount( veh_self,  tripoint_rel_ms( dp, 0 ), vpi );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const point_rel_ms &dp, const vpart_id &type )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, tripoint_rel_ms( dp, 0 ), type );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const point_rel_ms &dp, const vpart_id &type, item &&base )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, tripoint_rel_ms( dp, 0 ), type, std::move( base ) );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const point_rel_ms &dp, const vpart_id &type, item &&base,
                           std::vector<item> &installed_with )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, tripoint_rel_ms( dp, 0 ), type, std::move( base ), installed_with );
}

int ccb::domains::vehicles::topology::install_part( vehicle &veh_self,  map &here, const point_rel_ms &dp, vehicle_part &&vp )
{
    return ccb::domains::vehicles::topology::install_part( veh_self,  here, tripoint_rel_ms( dp, vp.mount_level ), std::move( vp ) );
}

std::vector<int> vehicle::parts_at_relative( const point_rel_ms &dp, const bool use_cache,
        bool include_fake ) const
{
    return parts_at_relative( tripoint_rel_ms( dp, 0 ), use_cache, include_fake );
}

int vehicle::part_with_feature( const point_rel_ms &pt, vpart_bitflags f, bool unbroken,
                                bool include_fake ) const
{
    return part_with_feature( tripoint_rel_ms( pt, 0 ), f, unbroken, include_fake );
}

int vehicle::part_with_feature( const point_rel_ms &pt, const std::string &flag, bool unbroken,
                                bool include_fake ) const
{
    return part_with_feature( tripoint_rel_ms( pt, 0 ), flag, unbroken, include_fake );
}

int vehicle::avail_part_with_feature( const point_rel_ms &pt, const std::string &flag ) const
{
    return avail_part_with_feature( tripoint_rel_ms( pt, 0 ), flag );
}

int vehicle::avail_linkable_part( const point_rel_ms &pt, bool to_ports ) const
{
    return avail_linkable_part( tripoint_rel_ms( pt, 0 ), to_ports );
}

int vehicle::part_displayed_at( const point_rel_ms &dp, bool include_fake, bool below_roof,
                                bool roof ) const
{
    return part_displayed_at( tripoint_rel_ms( dp, 0 ), include_fake, below_roof, roof );
}

bool ccb::domains::vehicles::topology::has_structural_part( const vehicle &veh_self,  const point_rel_ms &dp )
{
    return ccb::domains::vehicles::topology::has_structural_part( veh_self,  tripoint_rel_ms( dp, 0 ) );
}

vpart_edge_info ccb::domains::vehicles::topology::get_edge_info( const vehicle &veh_self,  const point_rel_ms &mount )
{
    return ccb::domains::vehicles::topology::get_edge_info( veh_self,  tripoint_rel_ms( mount, 0 ) );
}

tripoint_rel_ms vpart_position::mount_pos3() const
{
    return vehicle().part( part_index() ).mount_pos3();
}

tripoint_abs_ms ccb::domains::vehicles::topology::mount_to_tripoint_abs( const vehicle &veh_self,  const tripoint_rel_ms &mount )
{
    const std::vector<int> at_mount = veh_self.parts_at_relative( mount, true );
    if( !at_mount.empty() ) {
        return veh_self.abs_part_pos( at_mount.front() );
    }
    tripoint_rel_ms translated( 0, 0, mount.z() );
    ccb::domains::vehicles::topology::coord_translate( veh_self,  veh_self.pivot_rotation[0], veh_self.pivot_anchor[0], mount.xy(), translated );
    // A new upper deck follows the ramp displacement of the column below it.
    for( int level = mount.z() - 1; level >= 0; --level ) {
        const auto below = veh_self.parts_at_relative( tripoint_rel_ms( mount.xy(), level ), true );
        if( !below.empty() ) {
            translated.z() = veh_self.parts[below.front()].precalc[0].z() + mount.z() - level;
            break;
        }
    }
    return veh_self.pos_abs() + translated;
}

tripoint_bub_ms ccb::domains::vehicles::topology::mount_to_tripoint( const vehicle &veh_self,  map *here, const tripoint_rel_ms &mount )
{
    return here->get_bub( ccb::domains::vehicles::topology::mount_to_tripoint_abs( veh_self,  mount ) );
}

std::optional<tripoint_bub_ms> ccb::domains::vehicles::topology::deck_transition( const vehicle &veh_self,  const map &here,
        const tripoint_bub_ms &from, int dz )
{
    if( dz != 1 && dz != -1 ) {
        return std::nullopt;
    }
    const auto source = here.veh_at( from );
    if( !source || &source->vehicle() != (&veh_self) ||
        !source.part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        return std::nullopt;
    }
    const tripoint_rel_ms mount = source->mount_pos3();
    const tripoint_rel_ms lower( mount.xy(), mount.z() + ( dz < 0 ? -1 : 0 ) );
    int ladder = veh_self.avail_part_with_feature( lower, "DECK_STAIRS" );
    std::vector<int> destination_parts = veh_self.parts_at_relative( mount + tripoint( 0, 0, dz ), true );
    if( veh_self.is_subtile() ) {
        const tripoint_rel_ms tile_precalc = veh_self.part( source->part_index() ).precalc[0];
        if( ladder < 0 ) {
            const tripoint_rel_ms lower_tile( tile_precalc.xy(), tile_precalc.z() + ( dz < 0 ? -1 : 0 ) );
            for( const int idx : veh_self.parts_at_world_tile( lower_tile ) ) {
                const vehicle_part &candidate = veh_self.part( idx );
                if( !candidate.removed && !candidate.is_broken() &&
                    candidate.info().has_flag( "DECK_STAIRS" ) ) {
                    ladder = idx;
                    break;
                }
            }
        }
        if( destination_parts.empty() ) {
            destination_parts = veh_self.parts_at_world_tile( tile_precalc + tripoint_rel_ms( 0, 0, dz ) );
        }
    }
    if( ladder < 0 || destination_parts.empty() ) {
        return std::nullopt;
    }
    int dest_idx = destination_parts.front();
    for( const int idx : destination_parts ) {
        const vehicle_part &candidate = veh_self.part( idx );
        if( !candidate.removed && !candidate.is_broken() &&
            candidate.info().has_flag( VPFLAG_BOARDABLE ) ) {
            dest_idx = idx;
            break;
        }
    }
    const tripoint_bub_ms dest = veh_self.bub_part_pos( here, dest_idx );
    if( !here.inbounds( dest ) || dest.z() != from.z() + dz || !here.passable( dest ) ) {
        return std::nullopt;
    }
    const auto landing = here.veh_at( dest );
    if( !landing || &landing->vehicle() != (&veh_self) ||
        !landing.part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        return std::nullopt;
    }
    return dest;
}

vpart_display ccb::domains::vehicles::interaction::get_display_of_tile( const vehicle &veh_self,  const point_rel_ms &dp, bool rotate, bool include_fake,
        bool below_roof, bool roof )
{
    return ccb::domains::vehicles::interaction::get_display_of_tile( veh_self,  tripoint_rel_ms( dp, 0 ), rotate, include_fake, below_roof, roof );
}

void ccb::domains::vehicles::topology::unlink_cables( vehicle &veh_self,  map &here, const point_rel_ms &mount, Character &remover,
                             bool unlink_items, bool unlink_tow_cables, bool unlink_power_cords )
{
    ccb::domains::vehicles::topology::unlink_cables( veh_self,  here, tripoint_rel_ms( mount, 0 ), remover, unlink_items,
                   unlink_tow_cables, unlink_power_cords );
}
