#include "domains/worldgen/plant_climate_internal.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <numeric>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/game/world_ops.h"
#include "domains/items/itype.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/regional_climate.h"

namespace
{
struct weighted_crop {
    field_crop crop;
    unsigned weight;
};

const itype_id itype_seed_wheat( "seed_wheat" );
const itype_id itype_seed_red_winter_wheat( "seed_red_winter_wheat" );

int model_month_days( int month )
{
    constexpr int months_per_year = 12;
    constexpr int quarters = 4;
    constexpr int months_per_quarter = months_per_year / quarters;
    constexpr int quarter_days = ccb::internal::plant_climate_split::model_days / quarters;
    constexpr int base_days = quarter_days / months_per_quarter;
    constexpr int extra_days = quarter_days % months_per_quarter;
    const int within_quarter = ( month - 1 ) % months_per_quarter;
    return base_days + ( within_quarter < extra_days ? 1 : 0 );
}

int mmdd_to_model_day( int encoded )
{
    constexpr int quarters = 4;
    constexpr int months_per_quarter = 12 / quarters;
    constexpr int quarter_days = ccb::internal::plant_climate_split::model_days / quarters;
    const int month = encoded / 100;
    const int day = encoded % 100;
    const int quarter = ( month - 1 ) / months_per_quarter;
    const int within_quarter = ( month - 1 ) % months_per_quarter;
    int offset = quarter * quarter_days;
    for( int i = 0; i < within_quarter; ++i ) {
        offset += model_month_days( quarter * months_per_quarter + 1 + i );
    }
    const int clamped_day = std::min( day, model_month_days( month ) );
    return std::clamp( offset + clamped_day - 1, 0,
                       ccb::internal::plant_climate_split::model_days - 1 );
}

int crop_calendar_day( const JsonValue &value )
{
    const int encoded = value.get_int();
    const int month = encoded / 100;
    const int day = encoded % 100;
    if( month < 1 || month > 12 || day < 1 || day > 31 ) {
        value.throw_error( "Expected a planting or harvest date in MMDD form" );
    }
    return mmdd_to_model_day( encoded );
}

struct crop_subregion {
    std::vector<std::string> jurisdictions;
    std::array<double, 4> bounds = { -180.0, -90.0, 180.0, 90.0 };
    std::vector<weighted_crop> crops;
};

struct regional_crop_catalog {
    std::vector<crop_subregion> subregions;
    std::unordered_map<std::string, std::vector<weighted_crop>> regions;
};

weighted_crop parse_weighted_crop( const JsonValue &row )
{
    const JsonArray values = row.get_array();
    const int weight = values.get_int( 1 );
    if( weight <= 0 || weight > 100 ) {
        row.throw_error( "Field crop weights must be between 1 and 100" );
    }
    const int planting = crop_calendar_day( values[2] );
    const int harvest = crop_calendar_day( values[3] );
    const int default_offset = planting > harvest ? -1 : 0;
    int year_offset = default_offset;
    std::optional<double> photoperiod;
    if( values.size() > 4 ) {
        const JsonObject cultivar = values.get_object( 4 );
        year_offset = cultivar.get_int( "planting_year_offset", default_offset );
        if( cultivar.has_member( "photoperiod_sensitivity" ) ) {
            photoperiod = cultivar.get_float( "photoperiod_sensitivity" );
            if( *photoperiod < 0 || *photoperiod > 1 ) {
                row.throw_error( "Photoperiod sensitivity must be between 0 and 1" );
            }
        }
    }
    if( year_offset != default_offset ) {
        row.throw_error( "Field planting year must match the planting and harvest dates" );
    }
    return {
        { itype_id( values.get_string( 0 ) ), planting, harvest, year_offset, photoperiod },
        static_cast<unsigned>( weight )
    };
}

const std::vector<weighted_crop> &regional_field_options( point_abs_omt field )
{
    static const regional_crop_catalog catalog = [] {
        regional_crop_catalog result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_field_crops.json",
                             [&]( const JsonValue & data )
        {
            const JsonObject root = data.get_object();
            root.allow_omitted_members();
            if( root.has_member( "subregions" ) ) {
                for( const JsonObject entry : root.get_array( "subregions" ) ) {
                    entry.allow_omitted_members();
                    crop_subregion sub;
                    entry.read( "jurisdictions", sub.jurisdictions );
                    if( entry.has_member( "bounds" ) ) {
                        const JsonArray box = entry.get_array( "bounds" );
                        if( box.size() == 4 ) {
                            sub.bounds = { box.get_float( 0 ), box.get_float( 1 ),
                                           box.get_float( 2 ), box.get_float( 3 )
                                         };
                        }
                    }
                    for( const JsonValue row : entry.get_array( "crops" ) ) {
                        sub.crops.push_back( parse_weighted_crop( row ) );
                    }
                    result.subregions.push_back( std::move( sub ) );
                }
            }
            for( const JsonMember entry : root.get_object( "regions" ) ) {
                std::vector<weighted_crop> &options = result.regions[entry.name()];
                for( const JsonValue row : entry.get_array() ) {
                    options.push_back( parse_weighted_crop( row ) );
                }
            }
        } );
        return result;
    }();
    static const std::vector<weighted_crop> empty;
    const point_abs_ms center = project_to<coords::ms>( field ) + point( SEEX, SEEY );
    const std::string_view jurisdiction = north_america::jurisdiction_at( center );
    const regional_climate::coordinates geo = north_america::location( center );
    for( const crop_subregion &sub : catalog.subregions ) {
        const bool in_bounds = geo.longitude >= sub.bounds[0] && geo.longitude <= sub.bounds[2] &&
                               geo.latitude >= sub.bounds[1] && geo.latitude <= sub.bounds[3];
        if( !in_bounds ) {
            continue;
        }
        const bool matches_jurisdiction =
            sub.jurisdictions.empty() ||
            std::any_of( sub.jurisdictions.begin(), sub.jurisdictions.end(),
        [jurisdiction]( const std::string & code ) {
            return code == jurisdiction ||
                   ( code.size() == 2 && jurisdiction.substr( 0, 2 ) == code );
        } );
        if( matches_jurisdiction ) {
            return sub.crops;
        }
    }
    const auto options = catalog.regions.find( std::string( jurisdiction ) );
    return options == catalog.regions.end() ? empty : options->second;
}

std::optional<field_crop> weighted_field_crop( const ccb::sim::WorldRuntime *world,
        const std::vector<weighted_crop> &options, point_abs_omt field )
{
    const unsigned total = std::accumulate( options.begin(), options.end(), 0u,
    []( unsigned sum, const weighted_crop &choice ) {
        return sum + choice.weight;
    } );
    if( total == 0 ) {
        return std::nullopt;
    }
    unsigned roll = static_cast<unsigned>(
                        ccb::internal::plant_climate_split::field_hash( world, field ) % total );
    for( const weighted_crop &choice : options ) {
        if( roll < choice.weight ) {
            return choice.crop;
        }
        roll -= choice.weight;
    }
    return std::nullopt;
}

std::optional<field_crop> match_existing_field_crop( const ccb::sim::WorldRuntime *world,
        const std::vector<weighted_crop> &options, point_abs_omt origin,
        const itype_id &existing_seed )
{
    const weighted_crop *matching = nullptr;
    const weighted_crop *winter_wheat = nullptr;
    for( const weighted_crop &choice : options ) {
        if( choice.crop.seed == existing_seed ) {
            matching = &choice;
        }
        if( choice.crop.seed == itype_seed_red_winter_wheat ) {
            winter_wheat = &choice;
        }
    }
    if( existing_seed == itype_seed_wheat && winter_wheat != nullptr ) {
        const std::size_t h = ccb::internal::plant_climate_split::field_hash( world, origin );
        if( !matching || h % ( matching->weight + winter_wheat->weight ) < winter_wheat->weight ) {
            return winter_wheat->crop;
        }
    }
    if( matching != nullptr ) {
        return matching->crop;
    }
    if( existing_seed.is_valid() && existing_seed->seed && existing_seed->seed->climate ) {
        const crop_climate_profile &climate = *existing_seed->seed->climate;
        if( climate.vernalization_days > 0 ) {
            return field_crop{ existing_seed, mmdd_to_model_day( 930 ),
                               mmdd_to_model_day( 731 ), -1 };
        }
        return field_crop{ existing_seed,
                           climate.base_c >= 8 ? mmdd_to_model_day( 505 ) :
                           mmdd_to_model_day( 415 ),
                           mmdd_to_model_day( 1030 ), 0 };
    }
    return std::nullopt;
}

} // namespace

std::optional<field_crop> regional_field_crop( const ccb::sim::WorldRuntime *world,
        point_abs_omt field, const itype_id &existing_seed )
{
    const point_abs_omt origin = existing_seed.is_null() ?
                                 ccb::internal::plant_climate_split::field_origin( world, field ) : field;
    const auto &options = regional_field_options( origin );
    if( !existing_seed.is_null() ) {
        return match_existing_field_crop( world, options, origin, existing_seed );
    }
    auto *const state = ccb::internal::plant_climate_split::try_slot_state( world );
    if( state == nullptr ) {
        return std::nullopt;
    }
    if( const auto known = state->field_crops.find( origin ); known != state->field_crops.end() ) {
        return known->second;
    }
    const time_point cataclysm_start = calendar::start_of_cataclysm_for( world );
    std::vector<weighted_crop> in_season;
    std::copy_if( options.begin(), options.end(), std::back_inserter( in_season ),
    [&]( const weighted_crop &choice ) {
        return choice.crop.seed.is_valid() && choice.crop.seed->seed &&
               regional_field_sowing( world, choice.crop, origin, cataclysm_start );
    } );
    if( options.empty() && ccb::internal::plant_climate_split::is_crop_field( world, field ) ) {
        const auto wheat = regional_field_crop( world, origin, itype_seed_wheat );
        if( wheat && regional_field_sowing( world, *wheat, origin, cataclysm_start ) ) {
            in_season.push_back( { *wheat, 1 } );
        }
    }
    return state->field_crops.emplace( origin,
                                       weighted_field_crop( world, in_season, origin ) ).first->second;
}

std::optional<time_point> regional_field_sowing( const ccb::sim::WorldRuntime *world,
        const field_crop &crop, point_abs_omt field, time_point when )
{
    return ccb::internal::plant_climate_split::field_sowing_at(
               world, crop, ccb::internal::plant_climate_split::field_origin( world, field ), when );
}
