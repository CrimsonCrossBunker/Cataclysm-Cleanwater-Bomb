#include "domains/vehicles/vehicle_selector.h"

#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/map/map.h"
#include "domains/vehicles/vpart_position.h"

namespace
{

void append_vehicle_cursors_at( const optional_vpart_position &vp, const bool ignore_vpart,
                                std::set<std::pair<const vehicle *, int>> &seen_parts,
                                std::vector<vehicle_cursor> &data )
{
    if( !vp ) {
        return;
    }
    const std::vector<vpart_reference> cargo = vp.cargo_parts( true, true );
    if( cargo.empty() ) {
        data.emplace_back( vp->vehicle(), vp->part_index(), ignore_vpart );
        return;
    }
    bool first_on_tile = true;
    for( const vpart_reference &ovp : cargo ) {
        if( !seen_parts.emplace( &ovp.vehicle(), static_cast<int>( ovp.part_index() ) ).second ) {
            continue;
        }
        data.emplace_back( ovp.vehicle(), ovp.part_index(), ignore_vpart || !first_on_tile );
        first_on_tile = false;
    }
}

} // namespace

vehicle_selector::vehicle_selector( map &here, const tripoint_bub_ms &pos, int radius,
                                    bool accessible,
                                    bool visibility_only )
{
    std::set<std::pair<const vehicle *, int>> seen_parts;
    for( const tripoint_bub_ms &e : closest_points_first( pos, radius ) ) {
        if( !accessible ||
            ( visibility_only ? here.sees( pos, e, radius ) : here.clear_path( pos, e, radius, 1, 100 ) ) ) {
            append_vehicle_cursors_at( here.veh_at( e ), false, seen_parts, data );
        }
    }
}

vehicle_selector::vehicle_selector( map &here, const tripoint_bub_ms &pos, int radius,
                                    bool accessible,
                                    const vehicle &ignore )
{
    std::set<std::pair<const vehicle *, int>> seen_parts;
    for( const tripoint_bub_ms &e : closest_points_first( pos, radius ) ) {
        if( !accessible || here.clear_path( pos, e, radius, 1, 100 ) ) {
            const optional_vpart_position vp = here.veh_at( e );
            const bool ignore_vpart = vp && &vp->vehicle() == &ignore;
            append_vehicle_cursors_at( vp, ignore_vpart, seen_parts, data );
        }
    }
}
