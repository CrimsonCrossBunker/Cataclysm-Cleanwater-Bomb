#include <cstddef>
#include <map>
#include <memory>
#include <utility>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "player_helpers.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"

static const itype_id itype_fat( "fat" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_tallow( "tallow" );
static const vpart_id vpart_frame( "frame" );
static const vproto_id vehicle_prototype_none( "none" );

TEST_CASE( "rendered_tallow_does_not_inherit_raw_fat_parasites", "[upstream_tallow]" )
{
    const item raw( itype_fat );
    const item rendered( itype_tallow );
    REQUIRE( raw.get_comestible() );
    REQUIRE( rendered.get_comestible() );
    CHECK( raw.get_comestible()->parasites > 0 );
    CHECK( rendered.get_comestible()->parasites == 0 );
}

TEST_CASE( "upstream_nullable_weight_query_preserves_dropped_weight", "[upstream_compat]" )
{
    clear_avatar();
    clear_map_without_vision();
    Character &you = get_player_character();
    item rock( itype_rock );
    REQUIRE( you.wield( rock ) );
    const item_location target = you.get_wielded_item();
    REQUIRE( target );
    const units::mass full = ccb::domains::character::weight_carried_with_tweaks( you,  Character::item_tweaks() );
    const std::map<const item *, int> dropped{ { target.get_item(), 1 } };
    const units::mass after = ccb::domains::character::weight_carried_with_tweaks( you,  Character::item_tweaks( dropped ) );
    CHECK( full - after == target->weight() );
    CHECK( ccb::domains::character::weight_carried_with_tweaks( you,  Character::item_tweaks() ) == full );
}

TEST_CASE( "upstream_vehicle_iterators_keep_independent_copy_positions", "[upstream_compat]" )
{
    clear_avatar();
    clear_map_without_vision();
    map &here = get_map();
    vehicle *veh = here.add_vehicle( vehicle_prototype_none, tripoint_bub_ms( 60, 60, 0 ),
                                     0_degrees, 0, veh_spawn_status::UNDAMAGED );
    REQUIRE( veh );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms::zero, vpart_frame ) >= 0 );
    REQUIRE( ccb::domains::vehicles::topology::install_part( *(veh),  here, point_rel_ms( 1, 0 ), vpart_frame ) >= 0 );
    const vehicle_part_range range = veh->get_all_parts();
    vehicle_part_range::iterator first = range.begin();
    vehicle_part_range::iterator copy( first );
    REQUIRE( first != range.end() );
    const size_t initial = first->part_index();
    ++first;
    REQUIRE( first != range.end() );
    CHECK( copy->part_index() == initial );
    CHECK( first->part_index() != initial );
    copy = first;
    CHECK( copy->part_index() == first->part_index() );
    CHECK( &copy->vehicle() == veh );
    copy = range.end();
    CHECK( copy == range.end() );
    CHECK( first != range.end() );
}
