#include "domains/worldgen/omdata.h" // IWYU pragma: associated
#include "sim/scripting/domain_content_registries.h"
#include "domains/worldgen/overmap.h" // IWYU pragma: associated

#include "domains/worldgen/city.h"
#include "domains/systems/common_types.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/memory_fast.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/mod_tracker.h"
#include "domains/systems/string_formatter.h"

static const overmap_location_id overmap_location_land( "land" );
static const overmap_location_id overmap_location_swamp( "swamp" );

bool overmap::is_amongst_locations( const oter_id &oter,
                                    const cata::flat_set<string_id<overmap_location>> &locations )
{
    return std::any_of( locations.begin(), locations.end(),
    [&oter]( const string_id<overmap_location> &loc ) {
        return loc->test( oter );
    } );
}

bool overmap::is_amongst_locations_at( const tripoint_om_omt &p,
                                       const cata::flat_set<string_id<overmap_location>> &locations ) const
{
    const oter_id &tid = ter( p );
    if( is_amongst_locations( tid, locations ) ) {
        return true;
    }
    if( p.z() == 0 && north_america::active( world() ) && !overmap_special_placements.count( p ) ) {
        const oter_id base = north_america::canonical_wilderness_terrain( tid );
        return base != tid && base.is_valid() && is_amongst_locations( base, locations );
    }
    return false;
}

namespace
{

generic_factory<overmap_special> specials( "overmap special" );
generic_factory<overmap_special_migration> migrations( "overmap special migration" );

} // namespace

generic_factory<overmap_special> &ccb::domains::registries::overmap_special_registry()
{
    return specials;
}

generic_factory<overmap_special_migration> &
ccb::domains::registries::overmap_special_migration_registry()
{
    return migrations;
}

std::vector<std::pair<std::string, std::string>>
        ccb::domains::registries::overmap_special_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( migrations.size() );
    for( const overmap_special_migration &migration : migrations.get_all() ) {
        result.emplace_back( migration.id.str(), migration.new_id.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}

template<>
const overmap_special &overmap_special_id::obj() const
{
    return specials.obj( *this );
}

template<>
bool overmap_special_id::is_valid() const
{
    return specials.is_valid( *this );
}

void overmap_specials::load( const JsonObject &jo, const std::string &src )
{
    specials.load( jo, src );
}

void overmap_specials::finalize()
{
    specials.finalize();
}

void overmap_specials::finalize_mapgen_parameters()
{
    for( const overmap_special &elem : specials.get_all() ) {
        // This cast is ugly, but safe.
        const_cast<overmap_special &>( elem ).finalize_mapgen_parameters();
    }
    finalize_placement_caches();
}

void overmap_specials::finalize_placement_caches()
{
    for( const overmap_special &elem : specials.get_all() ) {
        const_cast<overmap_special &>( elem ).finalize_placement_cache();
    }
}

void overmap_specials::check_consistency()
{
    const size_t max_count = ( OMAPX / OMSPEC_FREQ ) * ( OMAPY / OMSPEC_FREQ );
    const size_t actual_count = std::accumulate( specials.get_all().begin(), specials.get_all().end(),
                                static_cast< size_t >( 0 ),
    []( size_t sum, const overmap_special & elem ) {
        size_t min_occur = static_cast<size_t>( std::max( elem.get_constraints().occurrences.min, 0 ) );
        const bool unique = elem.has_flag( "OVERMAP_UNIQUE" ) || elem.has_flag( "GLOBALLY_UNIQUE" );
        //: Don't check EXTRADIMENSIONAL specials, which by definition don't spawn in the main dimension
        const bool extradimensional = elem.has_flag( "EXTRADIMENSIONAL" );
        return sum + ( unique || extradimensional ? 0 : min_occur );
    } );

    if( actual_count > max_count ) {
        debugmsg( "There are too many mandatory overmap specials (%d > %d). Some of them may not be placed.",
                  actual_count, max_count );
    }

    overmap_special_migration::check();
    specials.check();

    for( const overmap_special &os : specials.get_all() ) {
        overmap_special_id new_id = overmap_special_migration::migrate( os.id );
        if( new_id.is_null() ) {
            debugmsg( "Overmap special id %s has been removed or migrated to a different type.",
                      os.id.str() );
        } else if( new_id != os.id ) {
            debugmsg( "Overmap special id %s has been migrated.  Use %s instead.", os.id.str(),
                      new_id.str() );
        }
        if( static_cast<int>( os.has_flag( "GLOBALLY_UNIQUE" ) ) +
            static_cast<int>( os.has_flag( "OVERMAP_UNIQUE" ) ) +
            static_cast<int>( os.has_flag( "CITY_UNIQUE" ) ) > 1 ) {
            debugmsg( "In special %s, the mutually exclusive flags GLOBALLY_UNIQUE, "
                      "OVERMAP_UNIQUE and CITY_UNIQUE cannot be used together.", os.id.str() );
        }
    }
}

void overmap_specials::reset()
{
    specials.reset();
}

const std::vector<overmap_special> &overmap_specials::get_all()
{
    return specials.get_all();
}

overmap_special_batch overmap_specials::get_default_batch( const point_abs_om &origin,
        int city_size )
{
    std::vector<const overmap_special *> res;

    res.reserve( specials.size() );
    for( const overmap_special &elem : specials.get_all() ) {
        if( elem.can_spawn( city_size ) ) {
            res.push_back( &elem );
        }
    }

    return overmap_special_batch( origin, res );
}

bool overmap_special_locations::can_be_placed_on( const oter_id &oter ) const
{
    return overmap::is_amongst_locations( oter, locations );
}

void overmap_special_locations::deserialize( const JsonArray &ja )
{
    if( ja.size() != 2 ) {
        ja.throw_error( "expected array of size 2" );
    }

    ja.read( 0, p, true );
    ja.read( 1, locations, true );
}

void overmap_special_terrain::deserialize( const JsonObject &om )
{
    om.read( "point", p );
    om.read( "overmap", terrain );
    om.read( "camp", camp_owner );
    om.read( "camp_name", camp_name );
    om.read( "flags", flags );
    om.read( "locations", locations );
}

overmap_special_terrain::overmap_special_terrain(
    const tripoint_rel_omt &p, const oter_str_id &t,
    const cata::flat_set<string_id<overmap_location>> &l,
    const std::set<std::string> &fs )
    : overmap_special_locations{ p, l }
    , terrain( t )
    , flags( fs )
{}


void overmap_special_connection::deserialize( const JsonObject &jo )
{
    optional( jo, false, "point", p );
    optional( jo, false, "terrain", terrain );
    optional( jo, false, "existing", existing, false );
    optional( jo, false, "connection", connection );
    optional( jo, false, "from", from );
}

overmap_special::overmap_special( const overmap_special_id &i, const overmap_special_terrain &ter )
    : id( i )
    , subtype_( overmap_special_subtype::fixed )
    , data_{ make_shared_fast<fixed_overmap_special_data>( ter ) }
{}

bool overmap_special::can_spawn( int city_size ) const
{
    if( get_constraints().occurrences.empty() ) {
        return false;
    }

    return city_size != 0 || get_constraints().city_size.min <= city_size;
}

bool overmap_special::requires_city() const
{
    return constraints_.city_size.min > 0 ||
           constraints_.city_distance.max < std::max( OMAPX, OMAPY );
}

bool overmap_special::can_belong_to_city( const tripoint_om_omt &p, const city &cit,
        const overmap &omap ) const
{
    if( !requires_city() ) {
        return constraints_.city_distance.min <= 0 ||
               !omap.approx_distance_to_city( p, constraints_.city_distance.min ).has_value();
    }
    if( !cit || !constraints_.city_size.contains( cit.size ) ) {
        return false;
    }
    if( constraints_.city_distance.max > std::max( OMAPX, OMAPY ) ) {
        // Only care that we're more than min away from a city
        return !omap.approx_distance_to_city( p, constraints_.city_distance.min ).has_value();
    }
    const std::optional<int> dist = omap.approx_distance_to_city( p, constraints_.city_distance.max );
    // Found a city within max and it's greater than min away
    return dist.has_value() && constraints_.city_distance.min < *dist;
}

bool overmap_special::has_flag( const std::string &flag ) const
{
    return flags_.count( flag );
}

int overmap_special::longest_side() const
{
    if( placement_cache_.valid ) {
        return placement_cache_.longest_side;
    }
    // Figure out the longest side of the special for purposes of determining our sector size
    // when attempting placements.
    std::vector<overmap_special_locations> req_locations = required_locations();
    auto min_max_x = std::minmax_element( req_locations.begin(), req_locations.end(),
    []( const overmap_special_locations & lhs, const overmap_special_locations & rhs ) {
        return lhs.p.x() < rhs.p.x();
    } );

    auto min_max_y = std::minmax_element( req_locations.begin(), req_locations.end(),
    []( const overmap_special_locations & lhs, const overmap_special_locations & rhs ) {
        return lhs.p.y() < rhs.p.y();
    } );

    const int width = min_max_x.second->p.x() - min_max_x.first->p.x();
    const int height = min_max_y.second->p.y() - min_max_y.first->p.y();
    return std::max( width, height ) + 1;
}

std::vector<overmap_special_terrain> overmap_special::get_terrains() const
{
    return data_->get_terrains();
}

std::vector<overmap_special_terrain> overmap_special::preview_terrains() const
{
    return data_->preview_terrains();
}

std::vector<oter_type_id> overmap_special::get_terrain_type_ids() const
{
    return data_->get_terrain_type_ids();
}

std::vector<overmap_special_locations> overmap_special::required_locations() const
{
    if( placement_cache_.valid ) {
        return placement_cache_.req_locations;
    }
    return data_->required_locations();
}

int overmap_special::score_rotation_at( const overmap &om, const tripoint_om_omt &p,
                                        om_direction::type r ) const
{
    return data_->score_rotation_at( om, p, r );
}

special_placement_result overmap_special::place(
    overmap &om, const tripoint_om_omt &origin, om_direction::type dir,
    const city &cit, bool must_be_unexplored ) const
{
    if( om.speculative_ctx() == nullptr ) {
        const tripoint_abs_omt absolute_position =
            tripoint_abs_omt{ om.global_base_point(), origin.z() } +
            point_rel_omt{ origin.x(), origin.y() };
        ccb::sim::scripting::domain_script_port( om.world() ).invoke_overmap_special_placement_handler(
            id.str(), ccb::sim::scripting::to_domain_point3( absolute_position ),
            static_cast<int>( dir ), cit.name, cit.size, cit.population );
    }
    const bool blob = has_flag( "BLOB" );
    return data_->place( om, origin, dir, blob, cit, must_be_unexplored );
}

void overmap_special::force_one_occurrence()
{
    constraints_.occurrences.min = 1;
    constraints_.occurrences.max = 1;
}

mapgen_arguments overmap_special::get_args( const mapgendata &md ) const
{
    return mapgen_params_.get_args( md, mapgen_parameter_scope::overmap_special );
}

void overmap_special::load( const JsonObject &jo, const std::string_view )
{
    // city_building is just an alias of overmap_special
    // TODO: This comparison is a hack. Separate them properly.
    const bool is_special = jo.get_string( "type", "" ) == "overmap_special";

    optional( jo, was_loaded, "subtype", subtype_, overmap_special_subtype::fixed );
    optional( jo, was_loaded, "locations", default_locations_ );
    switch( subtype_ ) {
        case overmap_special_subtype::fixed: {
            // take existing data (from copy-from) if it exists
            const fixed_overmap_special_data *existing =
                std::dynamic_pointer_cast<const fixed_overmap_special_data>( data_ ).get();
            // then initialize loaded data correctly
            shared_ptr_fast<fixed_overmap_special_data> fixed_data = !!existing ?
                    make_shared_fast<fixed_overmap_special_data>( *existing ) :
                    make_shared_fast<fixed_overmap_special_data>();
            optional( jo, was_loaded, "overmaps", fixed_data->terrains );
            optional( jo, was_loaded, "connections", fixed_data->connections );
            data_ = std::move( fixed_data );
            break;
        }
        case overmap_special_subtype::mutable_: {
            // take existing data (from copy-from) if it exists
            const mutable_overmap_special_data *existing =
                std::dynamic_pointer_cast<const mutable_overmap_special_data>( data_ ).get();
            // then initialize loaded data correctly
            shared_ptr_fast<mutable_overmap_special_data> mutable_data = !!existing ?
                    make_shared_fast<mutable_overmap_special_data>( *existing ) :
                    make_shared_fast<mutable_overmap_special_data>( id );
            // If existing, then id may have changed on this load
            mutable_data->parent_id = id;
            mutable_data->load( jo, was_loaded );
            data_ = std::move( mutable_data );
            break;
        }
        default:
            jo.throw_error( string_format( "subtype %s not implemented",
                                           io::enum_to_string( subtype_ ) ) );
    }

    optional( jo, was_loaded, "city_sizes", constraints_.city_size, { 0, INT_MAX } );

    if( is_special ) {
        mandatory( jo, was_loaded, "occurrences", constraints_.occurrences );
        optional( jo, was_loaded, "city_distance", constraints_.city_distance, { 0, INT_MAX } );
        optional( jo, was_loaded, "priority", priority_, 0 );
    }

    optional( jo, was_loaded, "spawns", monster_spawns_ );

    optional( jo, was_loaded, "rotate", rotatable_, true );
    optional( jo, was_loaded, "flags", flags_, string_reader{} );
}

void overmap_special::finalize()
{
    const_cast<overmap_special_data &>( *data_ ).finalize(
        "overmap special " + id.str(), default_locations_ );
}

void overmap_special::finalize_mapgen_parameters()
{
    // Extract all the map_special-scoped params from the constituent terrains
    // and put them here
    std::string context = string_format( "overmap_special %s", id.str() );
    data_->finalize_mapgen_parameters( mapgen_params_, context );
}

namespace
{
special_rural_tier classify_special_rural_tier( const overmap_special &special )
{
    if( special.has_flag( "GLOBALLY_UNIQUE" ) || special.has_flag( "EXODII" ) ||
        special.has_flag( "URBAN" ) ) {
        return special_rural_tier::none;
    }
    const std::string &sid = special.id.str();
    if( sid == "tree farm" || sid == "Sugar House" || sid == "Isherwood Farm Mutable" ||
        sid == "quiet_farm" || sid == "farm_abandoned" || sid == "ranch_camp" ) {
        return special_rural_tier::none;
    }
    if( special.has_flag( "FARM" ) || sid == "Farm Supply Store" ||
        sid == "Farm Supply Store Looted" ) {
        return special_rural_tier::agricultural_estate;
    }
    if( sid == "desolate barn" || sid == "rural_house" || sid == "rural_house_turn" ||
        sid == "rural_house_yard" || sid == "church_rural" || sid == "Rural Gas Station" ) {
        return special_rural_tier::rural_homestead;
    }
    return special_rural_tier::none;
}
} // namespace

bool overmap_special::requires_rail_connection() const
{
    return data_ && data_->requires_rail_connection();
}

void overmap_special::finalize_placement_cache()
{
    overmap_special_placement_cache cache;
    cache.globally_unique = has_flag( "GLOBALLY_UNIQUE" );
    cache.overmap_unique = has_flag( "OVERMAP_UNIQUE" );
    cache.wilderness = has_flag( "WILDERNESS" );
    cache.safe_at_worldgen = has_flag( "SAFE_AT_WORLDGEN" );
    cache.is_mil_base = id.str() == "mil_base";
    cache.is_farm_mutable = id.str() == "Farm Mutable" || id.str() == "Horse Farm Mutable";
    cache.requires_rail_connection = data_ && data_->requires_rail_connection();
    cache.exclude_urban = cache.wilderness ||
                          ( constraints_.city_distance.min >= 5 &&
                            constraints_.city_distance.max > std::max( OMAPX, OMAPY ) );
    cache.urban_clearance = cache.wilderness ?
                            std::clamp( constraints_.city_distance.min, 2, 6 ) : 4;
    cache.rural_tier = classify_special_rural_tier( *this );
    cache.req_locations = data_->required_locations();
    if( !cache.req_locations.empty() ) {
        auto min_max_x = std::minmax_element( cache.req_locations.begin(), cache.req_locations.end(),
        []( const overmap_special_locations & lhs, const overmap_special_locations & rhs ) {
            return lhs.p.x() < rhs.p.x();
        } );
        auto min_max_y = std::minmax_element( cache.req_locations.begin(), cache.req_locations.end(),
        []( const overmap_special_locations & lhs, const overmap_special_locations & rhs ) {
            return lhs.p.y() < rhs.p.y();
        } );
        const int w = min_max_x.second->p.x() - min_max_x.first->p.x();
        const int h = min_max_y.second->p.y() - min_max_y.first->p.y();
        cache.longest_side = std::max( w, h ) + 1;
    }
    const oter_str_id id_river( "river_center" );
    const oter_str_id id_lake_shore( "lake_shore" );
    const oter_str_id id_lake_surface( "lake_surface" );
    const oter_str_id id_ocean_shore( "ocean_shore" );
    const oter_str_id id_ocean_surface( "ocean_surface" );
    const oter_str_id id_road( "road_nesw" );
    const bool ids_ready = id_river.is_valid() && id_lake_shore.is_valid() &&
                           id_lake_surface.is_valid() && id_ocean_shore.is_valid() &&
                           id_ocean_surface.is_valid() && id_road.is_valid();
    cache.loc_allows_road.resize( cache.req_locations.size(), 0 );
    cache.loc_is_z0.resize( cache.req_locations.size(), 0 );
    for( std::size_t i = 0; i < cache.req_locations.size(); ++i ) {
        const overmap_special_locations &elem = cache.req_locations[i];
        const bool is_z0 = elem.p.z() == 0;
        cache.loc_is_z0[i] = is_z0 ? 1U : 0U;
        if( !ids_ready ) {
            continue;
        }
        cache.loc_allows_road[i] = elem.can_be_placed_on( id_road.id() ) ? 1U : 0U;
        if( is_z0 && ( elem.can_be_placed_on( id_river.id() ) ||
                       elem.can_be_placed_on( id_lake_shore.id() ) ||
                       elem.can_be_placed_on( id_lake_surface.id() ) ||
                       elem.can_be_placed_on( id_ocean_shore.id() ) ||
                       elem.can_be_placed_on( id_ocean_surface.id() ) ) ) {
            cache.dry_footprint = false;
        }
    }
    cache.valid = ids_ready;
    placement_cache_ = std::move( cache );
}

void overmap_special::check() const
{
    data_->check( string_format( "overmap special %s", id.str() ) );
}

overmap_special_id overmap_specials::create_building_from( const string_id<oter_type_t> &base )
{
    // TODO: Get rid of the hard-coded ids.
    overmap_special_terrain ter;
    ter.terrain = base.obj().get_first().id();
    ter.locations.insert( overmap_location_land );
    ter.locations.insert( overmap_location_swamp );

    overmap_special_id new_id( "FakeSpecial_" + base.str() );
    overmap_special new_special( new_id, ter );
    mod_tracker::assign_src( new_special, base->src.back().second.str() );
    new_special.finalize_placement_cache();

    return specials.insert( new_special ).id;
}

void overmap_special_migration::load_migrations( const JsonObject &jo, const std::string &src )
{
    migrations.load( jo, src );
}

void overmap_special_migration::finalize_all()
{
    migrations.finalize();
}

void overmap_special_migration::reset()
{
    migrations.reset();
}

void overmap_special_migration::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );
    optional( jo, was_loaded, "new_id", new_id, overmap_special_id() );
}

void overmap_special_migration::check()
{
    for( const overmap_special_migration &mig : migrations.get_all() ) {
        if( !mig.new_id.is_null() && !mig.new_id.is_valid() ) {
            debugmsg( "Invalid new_id \"%s\" for overmap special migration \"%s\"", mig.new_id.c_str(),
                      mig.id.c_str() );
        }
    }
}

bool overmap_special_migration::migrated( const overmap_special_id &os_id )
{
    std::vector<overmap_special_migration> migs = migrations.get_all();
    return std::find_if( migs.begin(), migs.end(), [&os_id]( overmap_special_migration & m ) {
        return os_id == overmap_special_id( m.id.str() );
    } ) != migs.end();
}

overmap_special_id overmap_special_migration::migrate( const overmap_special_id &old_id )
{
    for( const overmap_special_migration &mig : migrations.get_all() ) {
        if( overmap_special_id( mig.id.str() ) == old_id ) {
            return mig.new_id;
        }
    }
    return old_id;
}
