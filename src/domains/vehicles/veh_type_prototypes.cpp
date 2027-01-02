#include "domains/vehicles/veh_type.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <atomic>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/items/ammo.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/vehicles/veh_type_internal.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "core/map_fwd.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/opaque_sync.h"

class emit;
class proficiency;

namespace
{
generic_factory<vehicle_prototype> vehicle_prototype_factory( "vehicle", "id" );
} // namespace

generic_factory<vehicle_prototype> &ccb::domains::registries::vehicle_prototype_registry()
{
    return vehicle_prototype_factory;
}

/** @relates string_id */
template<>
const vehicle_prototype &string_id<vehicle_prototype>::obj() const
{
    return vehicle_prototype_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<vehicle_prototype>::is_valid() const
{
    return vehicle_prototype_factory.is_valid( *this );
}

void vehicles::load_prototype( const JsonObject &jo, const std::string &src )
{
    vehicle_prototype_factory.load( jo, src );
}

const std::vector<vehicle_prototype> &vehicles::get_all_prototypes()
{
    return vehicle_prototype_factory.get_all();
}

void vehicles::reset_prototypes()
{
    vehicle_prototype_factory.reset();
}

static std::pair<std::string, std::string> get_vpart_str_variant( const std::string &vpid )
{
    const size_t loc = vpid.rfind( vehicles::variant_separator );
    return loc == std::string::npos
           ? std::make_pair( vpid, "" )
           : std::make_pair( vpid.substr( 0, loc ), vpid.substr( loc + 1 ) );
}

namespace
{
struct veh_proto_part_def_reader : generic_typed_reader<veh_proto_part_def_reader> {
    point_rel_ms pos;

    explicit veh_proto_part_def_reader( const point_rel_ms &p ) : pos( p ) {}

    vehicle_prototype::part_def get_next( const JsonValue &jv ) const {
        vehicle_prototype::part_def ret;
        if( jv.test_string() ) {
            const auto [id, variant] = get_vpart_str_variant( jv.get_string() );
            ret.part = vpart_id( id );
            ret.variant = variant;
            ret.pos = pos;
            return ret;
        }
        JsonObject jo = jv.get_object();
        const auto [id, variant] = get_vpart_str_variant( jo.get_string( "part" ) );
        ret.part = vpart_id( id );
        ret.variant = variant;
        ret.pos = pos;

        ret.direction = jo.get_float( "direction", 0 );
        if( !std::isfinite( ret.direction ) || ret.direction < 0 || ret.direction >= 360 ) {
            jo.throw_error_at( "direction", "Part direction must be finite and in [0, 360)." );
        }
        optional( jo, false, "ammo", ret.with_ammo, numeric_bound_reader{0, 100}, 0 );
        optional( jo, false, "ammo_types", ret.ammo_types, string_id_reader<itype> {} );
        optional( jo, false, "ammo_qty", ret.ammo_qty, { -1, -1 } );
        optional( jo, false, "fuel", ret.fuel, itype_id::NULL_ID() );
        optional( jo, false, "tools", ret.tools, string_id_reader<itype> {} );
        return ret;
    }

};

struct veh_spawn_item_reader : generic_typed_reader<veh_spawn_item_reader> {
    std::pair<itype_id, std::string> get_next( const JsonValue &jv ) const {
        if( jv.test_string() ) {
            return std::make_pair( itype_id( jv.get_string() ), "" );
        }
        JsonObject jo = jv.get_object();
        std::pair<itype_id, std::string> ret;
        mandatory( jo, false, "id", ret.first );
        optional( jo, false, "variant", ret.second );
        return ret;
    }
};
} // namespace

void vehicle_item_spawn::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "x", pos.x() );
    mandatory( jo, false, "y", pos.y() );
    optional( jo, false, "z", mount_level, numeric_bound_reader{ 0, vehicle::max_deck_level }, 0 );

    mandatory( jo, false, "chance", chance, numeric_bound_reader{ 0, 100 } );

    // constrain both with_magazine and with_ammo to [0-100]
    optional( jo, false, "magazine", with_magazine, numeric_bound_reader{ 0, 100 }, 0 );
    optional( jo, false, "ammo", with_ammo, numeric_bound_reader{ 0, 100 }, 0 );

    optional( jo, false, "items", item_ids, veh_spawn_item_reader{} );
    optional( jo, false, "item_groups", item_groups, string_id_reader<Item_spawn_data> {} );
}

void vehicle_prototype::zone_def::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "type", zone_type );
    mandatory( jo, false, "x", pt.x() );
    mandatory( jo, false, "y", pt.y() );
    optional( jo, false, "z", mount_level, 0 );
    optional( jo, false, "name", name );
    optional( jo, false, "filter", filter );
}

void vehicle_prototype::load( const JsonObject &jo, std::string_view )
{
    vgroups[vgroup_id( id.str() )].add_vehicle( id, 100 );
    optional( jo, was_loaded, "name", name );
    ccb::internal::veh_type_split::load_prototype_powertrain_fields( jo, *this, was_loaded );

    if( jo.has_member( "blueprint" ) ) {
        // currently unused, read to suppress unvisited members warning
        jo.get_array( "blueprint" );
    }

    std::vector<part_def> tmp;
    for( JsonObject part : jo.get_array( "parts" ) ) {
        point_rel_ms pos;
        mandatory( part, false, "x", pos.x() );
        mandatory( part, false, "y", pos.y() );
        mandatory( part, false, "parts", tmp, veh_proto_part_def_reader{ pos } );
        const int level = part.get_int( "z", 0 );
        if( level < 0 || level > 10 ) {
            part.throw_error_at( "z", "vehicle deck out of range" );
        }
        for( part_def &definition : tmp ) {
            definition.mount_level = level;
        }
        // gross
        parts.insert( parts.end(), tmp.begin(), tmp.end() );
    }

    ccb::internal::veh_type_split::apply_prototype_part_replacements( jo, *this );

    optional( jo, was_loaded, "items", item_spawns );
    optional( jo, was_loaded, "zones", zone_defs, json_read_reader<zone_def> {} );

    if( jo.has_member( "color_palette" ) ) {
        color_palette = vpalette_id( jo.get_string( "color_palette" ) );
    }
}

namespace
{

void write_vehicle_prototype_parts(
    const vehicle &veh,
    const std::map<tripoint_rel_ms, std::list<const vehicle_part *>> &vp_map,
    JsonOut &json )
{
    json.member( "parts" );
    json.start_array();
    // Used to flexibly print vehicle parts with possible non-default variants
    auto print_vp_with_variant = [&json]( const vehicle_part & vp ) {
        const vpart_info &vpi = vp.info();
        if( vp.variant == vpi.variant_default ) {
            json.write( vpi.id.str() );
            return;
        }
        std::string name_with_variant = vpi.id.str() + "#" + vp.variant;
        json.write( name_with_variant );
    };
    auto write_selectable_direction = [&json]( const vehicle_part & vp ) {
        if( vp.info().has_flag( "SELECTABLE_ORIENTATION" ) && vp.direction != 0_degrees ) {
            json.member( "direction", units::to_degrees( vp.direction ) );
        }
    };
    for( const auto &vp_pos : vp_map ) {
        json.start_object();
        json.member( "x", vp_pos.first.x() );
        json.member( "y", vp_pos.first.y() );
        if( vp_pos.first.z() != 0 ) {
            json.member( "z", vp_pos.first.z() );
        }

        json.member( "parts" );
        json.start_array();
        for( const vehicle_part *vp : vp_pos.second ) {
            if( vp->is_tank() && vp->ammo_remaining() ) {
                json.start_object();
                json.member( "part" );
                print_vp_with_variant( *vp );
                write_selectable_direction( *vp );
                json.member( "fuel", vp->ammo_current().str() );
                json.end_object();
                continue;
            } else if( vp->is_turret() && vp->ammo_remaining() ) {
                json.start_object();
                json.member( "part" );
                print_vp_with_variant( *vp );
                write_selectable_direction( *vp );
                json.member( "ammo", 100 );
                json.member( "ammo_types", vp->ammo_current().str() );
                json.member( "ammo_qty" );
                json.start_array();
                int ammo_qty = vp->ammo_remaining();
                json.write( ammo_qty );
                json.write( ammo_qty );
                json.end_array();
                json.end_object();
                continue;
            } else if( !veh.get_tools( *vp ).empty() ) {
                json.start_object();
                json.member( "part" );
                print_vp_with_variant( *vp );
                write_selectable_direction( *vp );
                json.member( "tools" );
                json.start_array();
                for( const item &it : veh.get_tools( *vp ) ) {
                    json.write_as_string( it.typeId().str() );
                }
                json.end_array();
                json.end_object();
            } else if( vp->info().has_flag( "SELECTABLE_ORIENTATION" ) && vp->direction != 0_degrees ) {
                json.start_object();
                json.member( "part" );
                print_vp_with_variant( *vp );
                write_selectable_direction( *vp );
                json.end_object();
            } else {
                print_vp_with_variant( *vp );
            }
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
}

void write_vehicle_prototype_items_and_zones( const vehicle &veh, JsonOut &json )
{
    // print top-level items ( contents are ignored )
    // For more complicated spawning of items, use itemgroup instead.
    json.member( "items" );
    json.start_array();
    for( const vpart_reference &vp : veh.get_any_parts( "CARGO" ) ) {
        if( vp.part().is_fake ) {
            continue;
        }
        const vehicle_stack &stack = veh.get_items( vp.part() );
        if( !stack.empty() ) {
            json.start_object();
            json.member( "x", vp.mount_pos().x() );
            json.member( "y", vp.mount_pos().y() );
            if( vp.part().mount_level != 0 ) {
                json.member( "z", vp.part().mount_level );
            }
            json.member( "chance", 100 );
            json.member( "items" );
            json.start_array();
            for( const item &it : stack ) {
                json.write( it.typeId().str() );
            }
            json.end_array();
            json.end_object();
        }
    }
    json.end_array();

    json.member( "zones" );
    json.start_array();
    for( auto const &z : veh.loot_zones ) {
        json.start_object();
        json.member( "x", z.first.x() );
        json.member( "y", z.first.y() );
        if( z.first.z() != 0 ) {
            json.member( "z", z.first.z() );
        }
        json.member( "type", z.second.get_type().str() );
        json.end_object();
    }
    json.end_array();
}

} // namespace

void vehicle_prototype::save_vehicle_as_prototype( const vehicle &veh,
        JsonOut &json )
{
    json.start_object();
    // Add some notes to the exported file.
    json.member( "//1",
                 "Although this vehicle can be readily spawned in game without further tweaking," );
    json.member( "//2",
                 "this is auto-generated by program, so please check against it before proceeding." );
    json.member( "//3",
                 "Only simple top-level items can be exported by this function.  Do not rely on this for exporting comestibles, containers, etc." );
    // Begin of the vehicle.
    json.member( "id", "/TO_BE_REPLACED/" );
    json.member( "type", "vehicle" );
    json.member( "name", "/TO_BE_REPLACED/" );
    if( veh.grid_scale != 1 ) {
        json.member( "grid_scale", veh.grid_scale );
    }
    if( veh.chassis_ballast_mass > 0_gram ) {
        json.member( "curb_mass", string_format( "%d kg",
                     static_cast<int>( std::lround( units::to_kilogram( veh.unloaded_mass() ) ) ) ) );
    }
    std::map<tripoint_rel_ms, std::list<const vehicle_part *>> vp_map;
    int mount_min_y = std::numeric_limits<int>::max();
    int mount_max_y = std::numeric_limits<int>::min();
    // Form a map of existing real parts
    // get_all_parts() gets all non-fake parts
    // The parts are already in installation order
    for( const vpart_reference &vpr : veh.get_all_parts() ) {
        const vehicle_part &p = vpr.part();
        mount_max_y = mount_max_y < p.mount.y() ? p.mount.y() : mount_max_y;
        mount_min_y = mount_min_y > p.mount.y() ? p.mount.y() : mount_min_y;
        vp_map[p.mount_pos3()].push_back( &p );
    }
    int mount_min_x = vp_map.begin()->first.x();
    int mount_max_x = vp_map.rbegin()->first.x();

    // print the vehicle's blueprint.
    json.member( "blueprint" );
    json.start_array();
    // let's start from the front of the vehicle, scanning by row.
    for( int x = mount_max_x; x >= mount_min_x; x-- ) {
        std::string row;
        for( int y = mount_min_y; y <= mount_max_y; y++ ) {
            if( veh.part_displayed_at( point_rel_ms( x, y ), false, true, true ) == -1 ) {
                row += " ";
                continue;
            }
            const vpart_display &c = ccb::domains::vehicles::interaction::get_display_of_tile( veh,
                                     point_rel_ms( x, y ), false, false, true, true );
            row += utf32_to_utf8( c.symbol );
        }
        json.write( row );
    }
    json.end_array();

    write_vehicle_prototype_parts( veh, vp_map, json );
    write_vehicle_prototype_items_and_zones( veh, json );
    json.end_object();
}

namespace
{

bool install_prototype_part_on_blueprint( map &here, vehicle_prototype &proto, vehicle &blueprint,
        vehicle_prototype::part_def &pt )
{
    if( const vpart_migration *migration = vpart_migration::find_migration( pt.part ) ) {
        debugmsg( "veh prototype '%s' needs fixing, part '%s' is migrated to '%s'",
                  proto.name, pt.part.str(), migration->part_id_new.str() );
        pt.part = migration->part_id_new;
    }

    if( !pt.part.is_valid() ) {
        debugmsg( "unknown vehicle part %s in %s", pt.part.c_str(), proto.id.str() );
        return false;
    }

    // Map each part id to its palette color group, so spawning can color it.
    if( proto.color_palette.is_valid() && proto.color_match.count( pt.part.str() ) == 0 ) {
        const int index = proto.color_palette->fuzzy_to_index( pt.part );
        if( index != -1 ) {
            proto.color_match[pt.part.str()] = index;
        }
    }

    const int part_idx = ccb::domains::vehicles::topology::install_part( blueprint, here,
                         tripoint_rel_ms( pt.pos, pt.mount_level ), pt.part );
    if( part_idx < 0 ) {
        debugmsg( "init_vehicles: '%s' part '%s'(%d) can't be installed to %d,%d",
                  blueprint.name, pt.part.c_str(),
                  blueprint.part_count(), pt.pos.x(), pt.pos.y() );
    } else {
        vehicle_part &vp = blueprint.part( part_idx );
        const vpart_info &vpi = vp.info();
        vp.direction = units::from_degrees( pt.direction );

        // try variant, if variant invalid fall back to variant_default (never lexicographical map::begin)
        cata_assert( !vpi.variants.empty() );
        const auto variant_it = vpi.variants.find( pt.variant );
        if( variant_it == vpi.variants.end() ) {
            if( vpi.variants.count( vpi.variant_default ) > 0 ) {
                vp.variant = vpi.variant_default;
            } else if( vpi.first_loaded_variant &&
                       vpi.variants.count( *vpi.first_loaded_variant ) > 0 ) {
                vp.variant = *vpi.first_loaded_variant;
            } else if( vpi.variants.count( "" ) > 0 ) {
                vp.variant = "";
            } else {
                vp.variant = vpi.variants.begin()->first;
            }
            if( !pt.variant.empty() ) { // only debugmsg if trying to select non-default variant
                debugmsg( "veh prototype '%s' uses invalid variant '%s' for "
                          "part '%s' defaulting to '%s'",
                          proto.name, pt.variant, vp.info().id.str(), vp.variant );
            }
        } else {
            vp.variant = pt.variant;
        }

        for( const itype_id &it : pt.tools ) {
            blueprint.get_tools( vp ).emplace_back( it, calendar::now( here.world() ), -1, here.world() );
        }
        if( pt.fuel ) {
            if( vp.is_engine() ) {
                vp.fuel_set( pt.fuel );
            } else {
                vp.ammo_set( pt.fuel,
                             pt.fuel->ammo ? vp.ammo_capacity( pt.fuel->ammo->type ) : vp.item_capacity( pt.fuel ) );
            }
        }
    }
    return true;
}

using fuel_containment_cache = std::map<std::pair<const itype *, itype_id>, bool>;

void validate_prototype_part_ammo_and_fuel(
    const vehicle_prototype &proto, vehicle_prototype::part_def &pt,
    const fuel_containment_cache &shared_fuel_cache,
    fuel_containment_cache &fallback_fuel_cache,
    ccb::sim::OpaqueMutex &fallback_fuel_mutex )
{
    std::vector<itype_id> migrated;
    for( auto it = pt.ammo_types.begin(); it != pt.ammo_types.end(); ) {
        if( item_controller->migrate_id( *it ) != *it ) {
            migrated.push_back( item_controller->migrate_id( *it ) );
            it = pt.ammo_types.erase( it );
        } else {
            ++it;
        }
    }

    for( const itype_id &migrant : migrated ) {
        pt.ammo_types.insert( migrant );
    }

    const itype *base = item::find_type( pt.part->base_item );
    if( !base->gun ) {
        if( pt.with_ammo ) {
            debugmsg( "init_vehicles: non-turret %s with ammo in %s", pt.part.c_str(),
                      proto.id.str() );
        }
        if( !pt.ammo_types.empty() ) {
            debugmsg( "init_vehicles: non-turret %s with ammo_types in %s",
                      pt.part.c_str(), proto.id.str() );
        }
        if( pt.ammo_qty.first > 0 || pt.ammo_qty.second > 0 ) {
            debugmsg( "init_vehicles: non-turret %s with ammo_qty in %s",
                      pt.part.c_str(), proto.id.str() );
        }
    } else {
        for( const auto &e : pt.ammo_types ) {
            const itype *ammo = item::find_type( e );
            if( !ammo->ammo || !base->gun->ammo.count( ammo->ammo->type ) ) {
                debugmsg( "init_vehicles: turret %s has invalid ammo_type %s in %s",
                          pt.part.c_str(), e.c_str(), proto.id.str() );
            }
        }
        if( pt.ammo_types.empty() && !base->gun->ammo.empty() ) {
            pt.ammo_types.insert( ammotype( *base->gun->ammo.begin() )->default_ammotype() );
        }
    }

    if( pt.part->engine_info && !pt.fuel.is_null() ) {
        const auto &opts = pt.part->engine_info->fuel_opts;
        if( !item::type_is_defined( pt.fuel ) ||
            std::find( opts.begin(), opts.end(), pt.fuel ) == opts.end() ) {
            debugmsg( "init_vehicles: engine %s specified invalid fuel %s in %s",
                      pt.part.c_str(), pt.fuel.c_str(), proto.id.str() );
        }
    } else if( !pt.fuel.is_null() ) {
        bool can_store_fuel = static_cast<bool>( base->magazine );
        if( !can_store_fuel ) {
            const auto cache_key = std::make_pair( base, pt.fuel );
            const auto shared_it = shared_fuel_cache.find( cache_key );
            if( shared_it != shared_fuel_cache.end() ) {
                can_store_fuel = shared_it->second;
            } else {
                ccb::sim::OpaqueLock lock( fallback_fuel_mutex );
                const auto [it, inserted] = fallback_fuel_cache.emplace( cache_key, false );
                if( inserted ) {
                    it->second = ccb::domains::items::can_contain(
                                     item( &*base ), item( pt.fuel ) ).success();
                }
                can_store_fuel = it->second;
            }
        }
        if( can_store_fuel ) {
            if( !item::type_is_defined( pt.fuel ) ) {
                debugmsg( "init_vehicles: tank %s specified invalid fuel in %s",
                          pt.part.c_str(), proto.id.str() );
            }
        } else {
            debugmsg( "init_vehicles: non-fuel store part %s with fuel in %s",
                      pt.part.c_str(), proto.id.str() );
        }
    }
}

void finalize_single_vehicle_prototype(
    vehicle_prototype &proto, map &here,
    const fuel_containment_cache &shared_fuel_cache,
    fuel_containment_cache &fallback_fuel_cache,
    ccb::sim::OpaqueMutex &fallback_fuel_mutex )
{
    // Saved vehicles bypass prototype fitting and retain their original parts and mounts.
    ccb::internal::veh_type_split::fit_prototype_perimeter_panels( proto );
    std::unordered_set<tripoint_rel_ms> cargo_spots;

    // Calling the constructor with empty vproto_id as parameter
    // makes constructor bypass copying the (non-existing) blueprint.
    proto.blueprint = make_shared_fast<vehicle>( vproto_id() );
    vehicle &blueprint = *proto.blueprint;
    blueprint.type = proto.id;
    blueprint.name = proto.name.translated();
    blueprint.grid_scale = proto.grid_scale;

    const ccb::internal::veh_type_split::prototype_axle_metrics axles =
        ccb::internal::veh_type_split::collect_prototype_axle_metrics( proto );
    blueprint.suspend_refresh();
    for( vehicle_prototype::part_def &authored : proto.parts ) {
        std::optional<vehicle_prototype::part_def> fitted =
            ccb::internal::veh_type_split::resolve_fitted_prototype_part( proto, axles, authored );
        vehicle_prototype::part_def &pt = fitted ? *fitted : authored;
        if( !install_prototype_part_on_blueprint( here, proto, blueprint, pt ) ) {
            continue;
        }
        validate_prototype_part_ammo_and_fuel(
            proto, pt, shared_fuel_cache, fallback_fuel_cache, fallback_fuel_mutex );

        if( pt.part.obj().has_flag( VPFLAG_CARGO ) ) {
            cargo_spots.insert( tripoint_rel_ms( pt.pos, pt.mount_level ) );
        }
    }
    blueprint.enable_refresh();
    if( !proto.drive_layout.empty() ) {
        blueprint.configure_driveline( here, proto.drive_layout, proto.engine_orientation,
                                       proto.gear_selector );
    } else if( blueprint.uses_road_transmission() && !blueprint.has_gear_selector() ) {
        for( const vpart_reference &vp : blueprint.get_avail_parts( "CONTROLS" ) ) {
            const tripoint_rel_ms selector_pos = vp.part().mount_pos3();
            if( ccb::domains::vehicles::topology::install_part(
                    blueprint, here, selector_pos,
                    vpart_id( proto.gear_selector == "column" ? "gear_shifter_column" : "gear_shifter" ) ) < 0 ) {
                debugmsg( "Cannot install gear selector in prototype %s", blueprint.name );
            } else {
                blueprint.refresh();
            }
            break;
        }
    }
    blueprint.configure_exhaust( here );
    blueprint.init_chassis_ballast( proto.target_curb_mass );

    for( vehicle_item_spawn &i : proto.item_spawns ) {
        if( cargo_spots.count( tripoint_rel_ms( i.pos, i.mount_level ) ) == 0 ) {
            debugmsg( "Invalid spawn location (no CARGO vpart) in %s (%d, %d): %d%%",
                      proto.name, i.pos.x(), i.pos.y(), i.chance );
        }
        for( auto &j : i.item_ids ) {
            if( !item::type_is_defined( j.first ) ) {
                debugmsg( "unknown item %s in spawn list of %s", j.first.c_str(), proto.id.str() );
            }
        }
        for( auto &j : i.item_groups ) {
            if( !item_group::group_is_defined( j ) ) {
                debugmsg( "unknown item group %s in spawn list of %s", j.c_str(), proto.id.str() );
            }
        }
    }
}

} // namespace

/**
 *Works through cached vehicle definitions and creates vehicle objects from them.
 */
void vehicles::finalize_prototypes()
{
    vehicle_prototype_factory.finalize();
    const std::vector<vehicle_prototype> &all_protos = vehicles::get_all_prototypes();
    if( all_protos.empty() ) {
        return;
    }
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        ( void )vpi.name();
        if( !vpi.location.is_empty() && vpi.location.is_valid() ) {
            ( void )vpi.location->name.translated();
        }
    }
    fuel_containment_cache shared_fuel_cache;
    for( const vehicle_prototype &proto : all_protos ) {
        ( void )proto.name.translated();
        for( const vehicle_prototype::part_def &pt : proto.parts ) {
            if( pt.fuel.is_null() ) {
                continue;
            }
            const vpart_migration *const migration = vpart_migration::find_migration( pt.part );
            const vpart_id effective_part = migration != nullptr ? migration->part_id_new : pt.part;
            if( !effective_part.is_valid() || effective_part->engine_info ) {
                continue;
            }
            const itype *const base = item::find_type( effective_part->base_item );
            if( base == nullptr || base->magazine ) {
                continue;
            }
            const auto cache_key = std::make_pair( base, pt.fuel );
            const auto [it, inserted] = shared_fuel_cache.emplace( cache_key, false );
            if( inserted ) {
                it->second = ccb::domains::items::can_contain(
                                 item( &*base ), item( pt.fuel ) ).success();
            }
        }
    }
    fuel_containment_cache fallback_fuel_cache;
    ccb::sim::OpaqueMutex fallback_fuel_mutex;
    const int total_protos = static_cast<int>( all_protos.size() );
    const int worker_tasks = std::min( total_protos, 32 );
    std::atomic<int> next_proto_idx{ 0 };
    ccb::sim::parallel_for_compute_indices( worker_tasks, [&]( int ) {
        map worker_here;
        for( ;; ) {
            const int idx = next_proto_idx.fetch_add( 1, std::memory_order_relaxed );
            if( idx >= total_protos ) {
                break;
            }
            vehicle_prototype &proto =
                const_cast<vehicle_prototype &>( all_protos[static_cast<std::size_t>( idx )] );
            finalize_single_vehicle_prototype(
                proto, worker_here, shared_fuel_cache, fallback_fuel_cache, fallback_fuel_mutex );
        }
    } );
    flush_worker_debugmsgs();
}
