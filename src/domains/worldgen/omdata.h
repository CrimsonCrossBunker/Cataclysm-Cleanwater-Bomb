#pragma once
#ifndef CATA_SRC_OMDATA_H
#define CATA_SRC_OMDATA_H

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory> // IWYU pragma: keep
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_views.h"
#include "domains/systems/color.h"
#include "domains/systems/common_types.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/debug.h"
#include "domains/systems/distribution.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/systems/memory_fast.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class mapgendata;
class overmap_land_use_code;
class overmapbuffer;
struct MonsterGroup;
struct city;
struct mutable_overmap_terrain_join;
struct mutable_overmap_placement_rule_remainder;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
template <typename E> struct enum_traits;
template <typename T> class generic_factory;

namespace cata::lua_platform
{
class content_transaction;
class world_content_transaction;
} // namespace cata::lua_platform

using join_map = std::unordered_map<cube_direction, mutable_overmap_terrain_join>;
using overmap_land_use_code_id = string_id<overmap_land_use_code>;
class overmap;
class overmap_connection;
class overmap_special_batch;
enum class om_vision_level : int8_t;
struct map_data_summary;
struct mapgen_arguments;
struct oter_t;

inline const overmap_land_use_code_id land_use_code_forest( "forest" );
inline const overmap_land_use_code_id land_use_code_wetland( "wetland" );
inline const overmap_land_use_code_id land_use_code_wetland_forest( "wetland_forest" );
inline const overmap_land_use_code_id land_use_code_wetland_saltwater( "wetland_saltwater" );

template<typename Tripoint>
struct pos_dir {
    Tripoint p;
    cube_direction dir;

    pos_dir opposite() const;

    void serialize( JsonOut &jsout ) const;
    void deserialize( const JsonArray &ja );

    bool operator==( const pos_dir &r ) const;
    bool operator<( const pos_dir &r ) const;
};

template<typename Tripoint>
pos_dir<Tripoint> pos_dir<Tripoint>::opposite() const
{
    switch( dir ) {
        case cube_direction::north:
            return { p + tripoint::north, cube_direction::south };
        case cube_direction::east:
            return { p + tripoint::east, cube_direction::west };
        case cube_direction::south:
            return { p + tripoint::south, cube_direction::north };
        case cube_direction::west:
            return { p + tripoint::west, cube_direction::east };
        case cube_direction::above:
            return { p + tripoint::above, cube_direction::below };
        case cube_direction::below:
            return { p + tripoint::below, cube_direction::above };
        case cube_direction::last:
            break;
    }
    cata_fatal( "Invalid cube_direction" );
}

template<typename Tripoint>
void pos_dir<Tripoint>::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    jsout.write( p );
    jsout.write( dir );
    jsout.end_array();
}

template<typename Tripoint>
void pos_dir<Tripoint>::deserialize( const JsonArray &ja )
{
    if( ja.size() != 2 ) {
        ja.throw_error( "Expected array of size 2" );
    }
    ja.read( 0, p );
    ja.read( 1, dir );
}

template<typename Tripoint>
bool pos_dir<Tripoint>::operator==( const pos_dir<Tripoint> &r ) const
{
    return p == r.p && dir == r.dir;
}

template<typename Tripoint>
bool pos_dir<Tripoint>::operator<( const pos_dir<Tripoint> &r ) const
{
    return std::tie( p, dir ) < std::tie( r.p, r.dir );
}

extern template struct pos_dir<tripoint_om_omt>;
extern template struct pos_dir<tripoint_rel_omt>;

using om_pos_dir = pos_dir<tripoint_om_omt>;
using rel_pos_dir = pos_dir<tripoint_rel_omt>;

enum class join_type {
    mandatory,
    available,
    last
};

/** Direction on the overmap. */
namespace om_direction
{
/** Basic enum for directions. */
enum class type : int {
    invalid = -1,
    none,
    north = none,
    east,
    south,
    west,
    last
};

inline auto format_as( type t )
{
    return static_cast<std::underlying_type_t<type>>( t );
}

/** For the purposes of iteration. */
const std::array<type, 4> all = {{ type::north, type::east, type::south, type::west }};
const size_t size = all.size();

/** Number of bits needed to store directions. */
constexpr size_t bits = static_cast<size_t>( -1 ) >> ( CHAR_BIT *sizeof( size_t ) - size );

/** Get Human readable name of a direction */
std::string name( type dir );

/** Various rotations. */
point rotate( const point &p, type dir );
tripoint rotate( const tripoint &p, type dir );
template<typename Point, coords::scale Scale>
auto rotate( const coords::coord_point_ob<Point, coords::origin::relative, Scale> &p, type dir )
-> coords::coord_point<Point, coords::origin::relative, Scale>
{
    return coords::coord_point<Point, coords::origin::relative, Scale> { rotate( p.raw(), dir ) };
}
uint32_t rotate_symbol( uint32_t sym, type dir );

/** Returns point(0, 0) displaced in specified direction by a specified distance
 * @param dir Direction of displacement
 * @param dist Distance of displacement
 */
point_rel_omt displace( type dir, int dist = 1 );

/** Returns a sum of two numbers
 *  @param dir1 first number
 *  @param dir2 second number */
type add( type dir1, type dir2 );

/** Turn by 90 degrees to the left, to the right, or randomly (either left or right). */
type turn_left( type dir );
type turn_right( type dir );
type turn_random( type dir, const ccb::sim::WorldRuntime *world = nullptr );

/** Returns an opposite direction. */
type opposite( type dir );

/** Returns a random direction. */
type random( const ccb::sim::WorldRuntime *world = nullptr );

/** Whether these directions are parallel. */
bool are_parallel( type dir1, type dir2 );

type from_cube( cube_direction, const std::string &error_msg );

} // namespace om_direction

namespace io
{
template<>
std::string enum_to_string<om_vision_level>( om_vision_level );
} // namespace io

template<>
struct enum_traits<om_direction::type> {
    static constexpr om_direction::type last = om_direction::type::last;
};

class overmap_land_use_code
{
    public:
        overmap_land_use_code_id id = overmap_land_use_code_id::NULL_ID();
        std::vector<std::pair<overmap_land_use_code_id, mod_id>> src;

        int land_use_code = 0;
        translation name;
        translation detailed_definition;
        uint32_t symbol = 0;
        nc_color color = c_black;

        std::string get_symbol() const;

        // Used by generic_factory
        bool was_loaded = false;
        void load( const JsonObject &jo, std::string_view src );
        void finalize();
        void check() const;
};

struct overmap_spawns {
        friend class cata::lua_platform::world_content_transaction;
        overmap_spawns() : group( mongroup_id::NULL_ID() ) {}

        string_id<MonsterGroup> group;
        numeric_interval<int> population;

        bool operator==( const overmap_spawns &rhs ) const {
            return group == rhs.group && population == rhs.population;
        }

    protected:
        void load( const JsonObject &jo ) {
            jo.read( "group", group );
            jo.read( "population", population );
        }
};

struct overmap_static_spawns : public overmap_spawns {
    int chance = 0;

    bool operator==( const overmap_static_spawns &rhs ) const {
        return overmap_spawns::operator==( rhs ) && chance == rhs.chance;
    }

    void deserialize( const JsonValue &jsin ) {
        JsonObject jo = jsin.get_object();
        overmap_spawns::load( jo );
        jo.read( "chance", chance );
    }
};

#include "domains/worldgen/omdata_hdr_oter.h" // IWYU pragma: export
#include "domains/worldgen/omdata_hdr_specials.h" // IWYU pragma: export
#include "domains/worldgen/omdata_hdr_mutable.h" // IWYU pragma: export

#endif // CATA_SRC_OMDATA_H
