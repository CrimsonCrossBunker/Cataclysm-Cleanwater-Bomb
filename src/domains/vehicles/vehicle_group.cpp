#include "domains/vehicles/vehicle_group.h"

#include "domains/worldgen/mapgen_primitives.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/rng.h"

using vplacement_id = string_id<VehiclePlacement>;

static const vgroup_id VehicleGroup_parkinglot( "parkinglot" );

std::unordered_map<vgroup_id, VehicleGroup> vgroups;
namespace
{
std::unordered_map<vplacement_id, VehiclePlacement> vplacements;
std::unordered_map<vspawn_id, VehicleSpawn> vspawns;
} // namespace

const VehicleGroup *ccb::domains::registries::vehicle_group_registry_find(
    const std::string &id )
{
    const auto found = vgroups.find( vgroup_id( id ) );
    return found == vgroups.end() ? nullptr : &found->second;
}

void ccb::domains::registries::vehicle_group_registry_set(
    const std::string &id, const VehicleGroup &value )
{
    vgroups[vgroup_id( id )] = value;
}

void ccb::domains::registries::vehicle_group_registry_erase( const std::string &id )
{
    vgroups.erase( vgroup_id( id ) );
}

const VehiclePlacement *ccb::domains::registries::vehicle_placement_registry_find(
    const std::string &id )
{
    const auto found = vplacements.find( vplacement_id( id ) );
    return found == vplacements.end() ? nullptr : &found->second;
}

void ccb::domains::registries::vehicle_placement_registry_set(
    const std::string &id, const VehiclePlacement &value )
{
    vplacements[vplacement_id( id )] = value;
}

void ccb::domains::registries::vehicle_placement_registry_erase( const std::string &id )
{
    vplacements.erase( vplacement_id( id ) );
}

const VehicleSpawn *ccb::domains::registries::vehicle_spawn_registry_find(
    const std::string &id )
{
    const auto found = vspawns.find( vspawn_id( id ) );
    return found == vspawns.end() ? nullptr : &found->second;
}

void ccb::domains::registries::vehicle_spawn_registry_set(
    const std::string &id, const VehicleSpawn &value )
{
    vspawns[vspawn_id( id )] = value;
}

void ccb::domains::registries::vehicle_spawn_registry_erase( const std::string &id )
{
    vspawns.erase( vspawn_id( id ) );
}

std::vector<std::pair<std::string, int>>
                                      ccb::domains::registries::vehicle_group_weighted_entries( const vgroup_id &id )
{
    std::vector<std::pair<std::string, int>> result;
    const auto found = vgroups.find( id );
    if( found == vgroups.end() ) {
        return result;
    }
    result.reserve( found->second.vehicles.size() );
    for( const std::pair<vproto_id, int> &entry : found->second.vehicles ) {
        result.emplace_back( entry.first.str(), entry.second );
    }
    return result;
}

/** @relates string_id */
template<>
const VehicleGroup &string_id<VehicleGroup>::obj() const
{
    const auto iter = vgroups.find( *this );
    if( iter == vgroups.end() ) {
        debugmsg( "invalid vehicle group id %s", c_str() );
        static const VehicleGroup dummy{};
        return dummy;
    }
    return iter->second;
}

point_bub_ms VehicleLocation::pick_point( const ccb::sim::WorldRuntime *world ) const
{
    return point_bub_ms( x.get( world ), y.get( world ) );
}

/** @relates string_id */
template<>
bool string_id<VehicleGroup>::is_valid() const
{
    return vgroups.count( *this ) > 0;
}

template<>
const VehiclePlacement &string_id<VehiclePlacement>::obj() const
{
    const auto iter = vplacements.find( *this );
    if( iter == vplacements.end() ) {
        debugmsg( "invalid vehicle placement id %s", c_str() );
        static const VehiclePlacement dummy{};
        return dummy;
    }
    return iter->second;
}

template<>
bool string_id<VehiclePlacement>::is_valid() const
{
    return vplacements.count( *this ) > 0;
}

std::vector<vproto_id> VehicleGroup::all_possible_results() const
{
    std::vector<vproto_id> result;
    result.reserve( vehicles.size() );
    for( const std::pair<vproto_id, int> &wo : vehicles ) {
        result.push_back( wo.first );
    }
    return result;
}

void VehicleGroup::load( const JsonObject &jo )
{
    VehicleGroup &group = vgroups[vgroup_id( jo.get_string( "id" ) )];

    for( JsonArray pair : jo.get_array( "vehicles" ) ) {
        group.add_vehicle( vproto_id( pair.get_string( 0 ) ), pair.get_int( 1 ) );
    }
}

void VehicleGroup::reset()
{
    vgroups.clear();
}

VehicleFacings::VehicleFacings( const JsonObject &jo, std::string_view key )
{
    if( jo.has_array( key ) ) {
        for( const int i : jo.get_array( key ) ) {
            values.push_back( units::from_degrees( i ) );
        }
    } else {
        values.push_back( units::from_degrees( jo.get_int( key ) ) );
    }
}

void VehiclePlacement::load( const JsonObject &jo )
{
    VehiclePlacement &placement = vplacements[vplacement_id( jo.get_string( "id" ) )];

    for( JsonObject jloc : jo.get_array( "locations" ) ) {
        placement.add( jmapgen_int( jloc, "x" ), jmapgen_int( jloc, "y" ),
                       VehicleFacings( jloc, "facing" ) );
    }
}

void VehiclePlacement::reset()
{
    vplacements.clear();
}

const VehicleLocation *VehiclePlacement::pick( const ccb::sim::WorldRuntime *world ) const
{
    if( const auto chosen = random_entry_opt( world,  locations ) ) {
        return &chosen->get();
    }
    debugmsg( "vehicleplacement has no locations" );
    return nullptr;
}

VehicleFunction_json::VehicleFunction_json( const JsonObject &jo )
    : vehicle( jo.get_string( "vehicle" ) ),
      number( jo, "number" ),
      fuel( jo.get_int( "fuel" ) ),
      status( jo.get_int( "status" ) )
{
    if( jo.has_string( "placement" ) ) {
        placement = jo.get_string( "placement" );
    } else {
        VehicleFacings facings( jo, "facing" );
        location.emplace( jmapgen_int( jo, "x" ), jmapgen_int( jo, "y" ), facings );
    }
}

VehicleFunction_json::VehicleFunction_json(
    const vgroup_id &vehicle, const jmapgen_int &number, const int fuel,
    const int status, std::string placement,
    std::optional<VehicleLocation> location )
    : vehicle( vehicle ), number( number ), fuel( fuel ), status( status ),
      placement( std::move( placement ) ), location( std::move( location ) )
{}

void VehicleFunction_json::apply( map &m, const std::string &terrain_name ) const
{
    for( int i = number.get( m.world() ); i > 0; i-- ) {
        if( !location ) {
            const size_t replace = placement.find( "%t" );
            const VehicleLocation *loc = vplacement_id( replace != std::string::npos ?
                                         placement.substr( 0, replace ) + terrain_name +
                                         placement.substr( replace + 2 ) :
                                         placement ).obj().pick( m.world() );

            if( !loc ) {
                debugmsg( "vehiclefunction_json: unable to get location to place vehicle." );
                return;
            }
            const tripoint_bub_ms pos{ loc->pick_point( m.world() ), m.get_abs_sub().z() };
            m.add_vehicle( vehicle->pick( m.world() ), pos, loc->pick_facing( m.world() ), fuel,
                           static_cast<veh_spawn_status>( status ) );
        } else {
            const tripoint_bub_ms pos{ location->pick_point( m.world() ), m.get_abs_sub().z()};
            m.add_vehicle( vehicle->pick( m.world() ), pos, location->pick_facing( m.world() ), fuel,
                           static_cast<veh_spawn_status>( status ) );
        }
    }
}

template<>
const VehicleSpawn &string_id<VehicleSpawn>::obj() const
{
    const auto iter = vspawns.find( *this );
    if( iter == vspawns.end() ) {
        debugmsg( "invalid vehicle spawn id %s", c_str() );
        static const VehicleSpawn dummy{};
        return dummy;
    }
    return iter->second;
}

template<>
bool string_id<VehicleSpawn>::is_valid() const
{
    return vspawns.count( *this ) > 0;
}

void VehicleSpawn::load( const JsonObject &jo )
{
    VehicleSpawn &spawn = vspawns[vspawn_id( jo.get_string( "id" ) )];
    for( JsonObject type : jo.get_array( "spawn_types" ) ) {
        if( type.has_object( "vehicle_json" ) ) {
            JsonObject vjo = type.get_object( "vehicle_json" );
            const std::shared_ptr<VehicleFunction> func =
                std::make_shared<VehicleFunction_json>( vjo );
            spawn.add( type.get_float( "weight" ), func );
        } else if( type.has_string( "vehicle_function" ) ) {
            if( builtin_functions.count( type.get_string( "vehicle_function" ) ) == 0 ) {
                type.throw_error_at( "vehicle_function", "load_vehicle_spawn: unable to find builtin function" );
            }

            const std::shared_ptr<VehicleFunction> func =
                std::make_shared<VehicleFunction_builtin>(
                    builtin_functions[type.get_string( "vehicle_function" )] );
            spawn.add( type.get_float( "weight" ), func );
        } else {
            type.throw_error( "load_vehicle_spawn: missing required vehicle_json (object) or vehicle_function (string)." );
        }
    }
}

void VehicleSpawn::reset()
{
    vspawns.clear();
}

bool VehicleSpawn::has_builtin( const std::string &id )
{
    return builtin_functions.count( id ) != 0;
}

std::shared_ptr<VehicleFunction> VehicleSpawn::make_builtin( const std::string &id )
{
    const auto found = builtin_functions.find( id );
    if( found == builtin_functions.end() ) {
        return nullptr;
    }
    return std::make_shared<VehicleFunction_builtin>( found->second );
}

void VehicleSpawn::apply( map &m, const std::string &terrain_name ) const
{
    const std::shared_ptr<VehicleFunction> *func = types.pick( ccb::sim::random::bits( m.world() ) );
    if( func == nullptr ) {
        debugmsg( "unable to find valid function for vehicle spawn" );
    } else {
        ( *func )->apply( m, terrain_name );
    }
}

void VehicleSpawn::apply( const vspawn_id &id, map &m, const std::string &terrain_name )
{
    id.obj().apply( m, terrain_name );
}

namespace VehicleSpawnFunction
{

static void builtin_no_vehicles( map &, std::string_view )
{}

static void builtin_parkinglot( map &m, std::string_view )
{
    // Match realistic 3m-pitch parking bays on east/west edges (x=1..4, 19..22; y%3 != 2).
    for( int v = 0; v < ccb::sim::random::range( m.world(), 1, 5 ); v++ ) {
        tripoint_bub_ms pos_p;
        pos_p.x() = ccb::sim::random::range( m.world(), 0, 1 ) * 18 + ccb::sim::random::range( m.world(),
                    2, 3 );
        pos_p.y() = ccb::sim::random::range( m.world(), 0, 6 ) * 3 + ccb::sim::random::range( m.world(),
                    0, 1 );
        pos_p.z() = m.get_abs_sub().z();

        if( !m.veh_at( pos_p ) ) {
            units::angle facing;
            if( ccb::sim::random::chance( m.world(),  10 ) ) {
                facing = random_direction( m.world() );
            } else {
                facing = ccb::sim::random::chance( m.world(),  2 ) ? 0_degrees : 180_degrees;
            }
            m.add_vehicle( VehicleGroup_parkinglot->pick( m.world() ), pos_p, facing, -1,
                           veh_spawn_status::DEFAULT_LIGHT_DMG );
        }
    }
}

} // namespace VehicleSpawnFunction

VehicleSpawn::FunctionMap VehicleSpawn::builtin_functions = {
    { "no_vehicles", VehicleSpawnFunction::builtin_no_vehicles },
    { "parkinglot", VehicleSpawnFunction::builtin_parkinglot }
};
