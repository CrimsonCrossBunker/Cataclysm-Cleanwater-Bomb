#include "domains/worldgen/weather.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/type_id.h"

void serialize_room_heat( const weather_manager &weather, JsonOut &json )
{
    if( !weather.heat_dimension || weather.heated_rooms.empty() ) {
        return;
    }
    json.member( "room_heat" );
    json.start_object();
    json.member( "dimension", *weather.heat_dimension );
    json.member( "layers" );
    json.start_array();
    for( const std::pair<const int, weather_manager::room_heat_layer> &entry : weather.heated_rooms ) {
        const weather_manager::room_heat_layer &layer = entry.second;
        json.start_object();
        json.member( "z", entry.first );
        json.member( "origin", layer.origin );
        json.member( "sampled_at", layer.sampled_at );
        json.member( "assignments", layer.assignments );
        json.member( "rooms" );
        json.start_array();
        for( const weather_manager::room_heat &room : layer.rooms ) {
            json.start_object();
            json.member( "excess", room.excess );
            json.member( "equilibrium", room.equilibrium );
            json.member( "time_constant", room.time_constant );
            json.end_object();
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
    json.end_object();
}

void unserialize_room_heat( weather_manager &weather, const JsonObject &w )
{
    weather.reset_room_heat();
    if( !w.has_object( "room_heat" ) ) {
        return;
    }
    const JsonObject heat = w.get_object( "room_heat" );
    weather.heat_dimension = dimension_id( heat.get_string( "dimension" ) );
    for( JsonObject layer_data : heat.get_array( "layers" ) ) {
        weather_manager::room_heat_layer layer;
        layer_data.read( "origin", layer.origin );
        layer_data.read( "sampled_at", layer.sampled_at );
        std::unordered_map<tripoint_abs_ms, std::uint64_t> assignments;
        layer_data.read( "assignments", assignments );
        for( JsonObject room_data : layer_data.get_array( "rooms" ) ) {
            weather_manager::room_heat room;
            room.excess = room_data.get_float( "excess" );
            room.equilibrium = room_data.get_float( "equilibrium" );
            room.time_constant = room_data.get_float( "time_constant" );
            if( !std::isfinite( room.excess ) || !std::isfinite( room.equilibrium ) ||
                !std::isfinite( room.time_constant ) || room.excess < 0 ||
                room.equilibrium < 0 || room.time_constant <= 0 ) {
                room_data.throw_error( "Invalid room heat state" );
            }
            layer.rooms.push_back( room );
        }
        for( const std::pair<const tripoint_abs_ms, std::uint64_t> &assignment : assignments ) {
            if( assignment.second >= layer.rooms.size() ) {
                layer_data.throw_error( "Invalid room heat assignment" );
            }
            layer.assignments.emplace( assignment.first,
                                       static_cast<std::size_t>( assignment.second ) );
        }
        weather.heated_rooms.emplace( layer_data.get_int( "z" ), std::move( layer ) );
    }
}
