#include "domains/worldgen/plant_climate_split_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <optional>
#include <set>
#include <vector>

#include "domains/game/init.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/flag.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace
{

const itype_id itype_seed_red_winter_wheat( "seed_red_winter_wheat" );
const furn_str_id furn_plant_seed( "f_plant_seed" );
const furn_str_id furn_plant_seedling( "f_plant_seedling" );
const furn_str_id furn_plant_mature( "f_plant_mature" );
const furn_str_id furn_plant_harvest( "f_plant_harvest" );
const furn_str_id furn_plant_overgrown( "f_plant_unharvested_overgrown" );

const options_manager *resolve_options( const ccb::sim::WorldRuntime *world )
{
    if( world != nullptr && world->options() != nullptr ) {
        return world->options();
    }
    return DynamicDataLoader::get_instance().options();
}

struct crop_step_state {
    const map &here;
    tripoint_bub_ms p;
    tripoint_abs_ms position;
    const islot_seed &slot;
    const crop_climate_profile &climate;
    const std::vector<time_duration> &thresholds;
    int final_stage = 0;
    double final_growth = 0.0;
    double maturity_turns = 1.0;
    double per_model_day = 1.0;
    double day_fraction = 1.0;
    double sensitivity = 0.0;
    double growth_speed = 1.0;
    double water_use = 1.0;
    bool covered = false;
    bool field_crop = false;
    time_point history_end = calendar::turn_zero;

    const furn_t *stage_furniture = nullptr;
    north_america::crop_soil_properties soil;
    double base_capacity = 0.0;
    double capacity = 0.0;
    double irrigation = 0.0;
    double moisture = 0.0;
    int current_stage = 0;
    double effective = 0.0;
    double thermal_growth = 0.0;
    double growing_time = 0.0;
    double chill = 0.0;
    double sampled_rain = 0.0;
    double degree_days = 0.0;
    double water_demand = 0.0;
    double water_supplied = 0.0;

    time_point sampled_date = calendar::turn_zero;
    bool sampled_history = false;
    double heat_fraction = 0.0;
    double daily_mean = 0.0;
    double daily_chill = 0.0;
    double daily_et = 0.0;
    double photoperiod_factor = 1.0;
    std::array<double, 24> hourly_rain{};
};
} // namespace

namespace ccb::internal::plant_climate_split
{

double crop_rain_for_interval( const ccb::internal::plant_climate_split::crop_day &day,
                               time_duration elapsed, time_duration duration )
{
    if( duration == 1_days ) {
        return std::accumulate( day.rain.begin(), day.rain.end(), 0.0 );
    }
    double rain = 0.0;
    const time_duration end = elapsed + duration;
    while( elapsed < end ) {
        const time_duration step = std::min( end - elapsed, 1_hours - elapsed % 1_hours );
        rain += day.rain[to_hours<int>( elapsed )] * to_hours<double>( step );
        elapsed += step;
    }
    return rain;
}

north_america::crop_soil_properties crop_soil( const map &here, const tripoint_bub_ms &p,
        const furn_t &furniture )
{
    const plant_data *plant = furniture.plant.get();
    std::set<const plant_data *> visited;
    while( plant != nullptr && visited.insert( plant ).second ) {
        if( plant->soil_source == "substrate" ) {
            return {};
        }
        if( plant->soil_source == "terrain" || plant->base.is_null() || !plant->base.is_valid() ) {
            break;
        }
        plant = plant->base->plant.get();
    }
    return north_america::crop_soil_at( here.ter( p ) );
}

double effective_crop_turns( const item &seed )
{
    return iexamine::get_plant_effective_growth_turns( seed ) +
           seed.get_var( "crop_growth_fraction", 0.0 );
}

double crop_water_need( const ccb::sim::WorldRuntime *world, const item &seed,
                        const furn_t &furniture, double stage,
                        double water_use, double reference_et )
{
    const crop_climate_profile &climate = *seed.type->seed->climate;
    return climate.water_mm / climate.growing_days *
           ccb::internal::plant_climate_split::model_days /
           to_days<double>( calendar::year_length( world ) ) * water_use *
           iexamine::get_plant_water_consumption_multiplier( furniture ) * reference_et / 4.0 *
           ( 1.25 - 0.6 * std::abs( std::clamp( stage, 0.0, 1.0 ) - climate.water_peak ) );
}

double crop_base_water_capacity( const crop_climate_profile &climate )
{
    return climate.root_zone_water_mm > 0 ? climate.root_zone_water_mm :
           std::max( 40.0, climate.water_mm / climate.growing_days * 20 );
}

bool winter_crop_dormant( const crop_climate_profile &climate, double mean_c )
{
    return climate.vernalization_days > 0 && mean_c <= std::max( 4.0, climate.base_c );
}

double crop_temperature_offset( const map &here, const tripoint_bub_ms &p, bool sheltered )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    if( sheltered && wr != nullptr && wr->weather() != nullptr &&
        wr->active_map_context() != nullptr && &here == &wr->current_map() ) {
        weather_manager &weather = *wr->weather();
        const units::temperature ambient = weather.forced_temperature.value_or( weather.temperature );
        return units::to_celsius( weather.get_temperature( p ) ) - units::to_celsius( ambient );
    }
    return 0.0;
}

double crop_heat_fraction( const map &here, const tripoint_bub_ms &p,
                           const crop_climate_profile &climate,
                           const ccb::internal::plant_climate_split::crop_day &day,
                           bool sheltered )
{
    const double offset = crop_temperature_offset( here, p, sheltered );
    const double mean = ( day.low + day.high ) / 2;
    const double restraint = sheltered ? ( day.high - day.low ) * 0.2 : 0.0;
    const double low = std::min( mean, day.low + restraint ) + offset;
    const double high = std::max( mean, day.high - restraint ) + offset;
    return climate.heat_units( low, high ) *
           ccb::internal::plant_climate_split::model_days /
           to_days<double>( calendar::year_length( here.world() ) ) / climate.degree_days;
}

double vernalization_fraction( double low, double high )
{
    if( high <= low ) {
        return low >= -1 && low <= 10 ? 1.0 : 0.0;
    }
    return std::clamp( ( std::min( high, 10.0 ) - std::max( low, -1.0 ) ) /
                       ( high - low ), 0.0, 1.0 );
}

double crop_photoperiod_factor( double sensitivity, double daylight_hours )
{
    // CERES-style long-day response; sensitivity is the reduction at 10 h versus 20 h.
    const double shortfall = std::max( 0.0, 20.0 - daylight_hours ) / 10.0;
    return std::clamp( 1.0 - sensitivity * shortfall * shortfall, 0.0, 1.0 );
}

} // namespace ccb::internal::plant_climate_split

namespace
{
using namespace ccb::internal::plant_climate_split;

double ensure_seed_photoperiod( const map &here, const tripoint_bub_ms &p, item &seed,
                                const crop_climate_profile &climate )
{
    if( climate.photoperiod_sensitivity > 0 && !seed.has_var( "crop_photoperiod_sensitivity" ) ) {
        double sensitivity = climate.photoperiod_sensitivity;
        const ccb::sim::WorldRuntime *const wr = here.world();
        if( north_america::active( wr ) && p.z() == 0 ) {
            const auto crop = regional_field_crop( wr, project_to<coords::omt>( here.get_abs( p ) ).xy(),
                                                   seed.typeId() );
            if( crop && crop->photoperiod_sensitivity ) {
                sensitivity = *crop->photoperiod_sensitivity;
            } else {
                sensitivity = ccb::internal::plant_climate_split::estimated_photoperiod_sensitivity(
                                  wr, seed.typeId(), here.get_abs( p ), sensitivity );
            }
        }
        seed.set_var( "crop_photoperiod_sensitivity", sensitivity );
    }
    return seed.get_var( "crop_photoperiod_sensitivity", climate.photoperiod_sensitivity );
}

void backfill_field_history_pass( crop_step_state &st, item &seed, time_point sown,
                                  time_point start )
{
    const bool missing_rain = st.sampled_rain <= 0;
    const bool missing_heat = st.degree_days <= 0;
    const time_point recorded_until = std::min( start, st.history_end );
    const bool missing_chill = st.climate.vernalization_days > 0 &&
                               !seed.has_var( "crop_vernalization_days" ) &&
                               st.thermal_growth >= 0.025;
    if( !missing_rain && !missing_heat && !missing_chill ) {
        seed.set_var( "crop_field_history_v3", true );
        return;
    }
    const ccb::sim::WorldRuntime *const wr = st.here.world();
    for( time_point cursor = sown; cursor < recorded_until; ) {
        const time_duration elapsed = time_past_midnight( cursor );
        const time_duration step = std::min( recorded_until - cursor, 1_days - elapsed );
        const auto *const day = ccb::internal::plant_climate_split::sample_day(
                                    wr, st.position, cursor - elapsed, true );
        if( day != nullptr ) {
            if( missing_rain ) {
                const double mm = crop_rain_for_interval( *day, elapsed, step );
                st.sampled_rain += mm;
                st.moisture = std::min( st.capacity, st.moisture +
                                        mm * st.soil.infiltration *
                                        std::exp( -to_days<double>( start - cursor ) / 6.0 ) );
            }
            if( missing_heat ) {
                st.degree_days += crop_heat_fraction( st.here, st.p, st.climate, *day, false ) *
                                  to_days<double>( step ) * st.climate.degree_days;
            }
            if( missing_chill ) {
                st.chill = std::min( static_cast<double>( st.climate.vernalization_days ),
                                     st.chill + to_days<double>( step ) * st.per_model_day *
                                     vernalization_fraction( day->low, day->high ) );
            }
        }
        cursor += step;
    }
    seed.set_var( "crop_field_history_v3", true );
}

void advance_crop_stage_furniture( crop_step_state &st )
{
    while( st.current_stage >= 0 && st.current_stage < st.final_stage &&
           st.effective >= to_turns<double>( st.thresholds[st.current_stage] ) &&
           st.stage_furniture->plant && !st.stage_furniture->plant->transform.is_null() ) {
        st.stage_furniture = &st.stage_furniture->plant->transform.obj();
        ++st.current_stage;
        st.soil = crop_soil( st.here, st.p, *st.stage_furniture );
        st.capacity = st.base_capacity * st.soil.water_capacity;
        st.moisture = std::min( st.moisture, st.capacity );
        st.irrigation = std::min( st.irrigation,
                                  iexamine::get_plant_max_water( *st.stage_furniture ) *
                                  ccb::internal::plant_climate_split::charge_mm );
    }
}

void refresh_crop_day_cache( crop_step_state &st, time_point date, bool historical )
{
    if( date == st.sampled_date && historical == st.sampled_history ) {
        return;
    }
    const auto *const day = ccb::internal::plant_climate_split::sample_day(
                                st.here.world(), st.position, date, historical );
    st.sampled_date = date;
    st.sampled_history = historical;
    if( day == nullptr ) {
        return;
    }
    const bool use_shelter = st.covered && !historical;
    st.heat_fraction = crop_heat_fraction( st.here, st.p, st.climate, *day, use_shelter );
    const double offset = crop_temperature_offset( st.here, st.p, use_shelter );
    st.daily_mean = ( day->low + day->high ) / 2 + offset;
    st.daily_chill = vernalization_fraction( day->low + offset, day->high + offset );
    st.hourly_rain = day->rain;
    st.daily_et = day->reference_et_mm;
    st.photoperiod_factor = crop_photoperiod_factor( st.sensitivity, day->daylight_hours );
}

void step_crop_hour( crop_step_state &st, const item &seed, time_point start,
                     time_duration step, bool historical )
{
    const time_duration elapsed = time_past_midnight( start );
    refresh_crop_day_cache( st, start - elapsed, historical );
    const double days = to_days<double>( step );
    const int hour = to_hours<int>( elapsed );
    const bool dormant = winter_crop_dormant( st.climate, st.daily_mean );
    if( st.climate.vernalization_days > 0 && st.thermal_growth >= 0.025 ) {
        st.chill = std::min( static_cast<double>( st.climate.vernalization_days ),
                             st.chill + days * st.per_model_day * st.daily_chill );
    }
    const double activity = dormant ? 0.05 :
                            std::clamp( st.heat_fraction / st.day_fraction, 0.15, 1.0 );
    const double need = std::max( 0.000001,
                                  crop_water_need( st.here.world(), seed, *st.stage_furniture,
                                          st.effective / st.maturity_turns,
                                          std::max( 0.01, st.water_use ), st.daily_et ) * days * activity );
    const double rain = st.covered && !historical ? 0.0 :
                        st.hourly_rain[hour] * to_hours<double>( step );
    st.sampled_rain += rain;
    st.degree_days += st.heat_fraction * days * st.climate.degree_days;
    st.moisture = std::min( st.capacity, st.moisture + rain * st.soil.infiltration );
    const double consumed = std::min( st.irrigation, std::max( 0.0, need - st.moisture ) );
    st.irrigation -= consumed;
    const double available = st.moisture + consumed;
    const double water_ratio = std::clamp( available / need, 0.0, 1.0 );
    if( st.effective < st.maturity_turns && !dormant ) {
        st.water_demand += need;
        st.water_supplied += std::min( available, need );
    }
    // Capacity is plant-available water at field capacity, not saturation.
    // Rain above it has already drained at the storage clamp.
    st.moisture = std::clamp( available - need, 0.0, st.capacity );

    const double rate = st.stage_furniture->plant ?
                        st.growth_speed * st.stage_furniture->plant->growth_multiplier : st.growth_speed;
    if( st.effective >= st.maturity_turns ) {
        st.effective += to_turns<double>( step ) * rate * st.per_model_day;
        return;
    }
    if( dormant ) {
        return;
    }
    const bool establishing = st.effective < to_turns<double>( st.thresholds.front() );
    const double establishment = establishing ? std::sqrt( water_ratio ) * st.soil.root_growth : 1.0;
    const bool vegetative = !establishing && st.current_stage < st.slot.get_mature_stage_idx();
    const double development = vegetative ? st.photoperiod_factor : 1.0;
    const double growth_days = days * rate * establishment * development;
    // Neither heat nor elapsed growing days can prepay a later developmental phase.
    const double phase_turns = to_turns<double>( st.thresholds[std::max( 0, st.current_stage )] );
    const double phase_limit = phase_turns / st.maturity_turns;
    const double stage_limit = std::max( st.effective / st.maturity_turns,
                                         std::min( phase_limit,
                                                 st.chill < st.climate.vernalization_days ? 0.33 : 1.0 ) );
    st.thermal_growth = std::min( stage_limit, st.thermal_growth + st.heat_fraction * growth_days );
    if( st.heat_fraction > 0 ) {
        st.growing_time = std::min( stage_limit,
                                    st.growing_time + st.day_fraction * days * rate * development );
    }
    const double progress = st.thermal_growth >= phase_limit && st.growing_time >= phase_limit ?
                            phase_turns :
                            st.maturity_turns * std::min( { stage_limit, st.thermal_growth, st.growing_time } );
    st.effective = std::max( st.effective, progress );
}

time_point record_post_growth_weather( crop_step_state &st, time_point start, time_point end )
{
    const ccb::sim::WorldRuntime *const wr = st.here.world();
    while( st.field_crop && start < end ) {
        const bool historical = start < st.history_end;
        const time_duration elapsed = time_past_midnight( start );
        const time_point limit = st.field_crop && start < st.history_end ?
                                 std::min( end, st.history_end ) : end;
        const time_duration step = std::min( limit - start, 1_days - elapsed );
        const auto *const day = ccb::internal::plant_climate_split::sample_day(
                                    wr, st.position, start - elapsed, historical );
        if( day != nullptr ) {
            st.degree_days += crop_heat_fraction( st.here, st.p, st.climate, *day,
                                                  st.covered && !historical ) *
                              to_days<double>( step ) * st.climate.degree_days;
            if( historical || !st.covered ) {
                st.sampled_rain += crop_rain_for_interval( *day, elapsed, step );
            }
        }
        start += step;
    }
    return std::max( start, end );
}

void save_crop_climate_state( crop_step_state &st, item &seed, time_point start )
{
    if( iexamine::get_plant_max_water( *st.stage_furniture ) > 0 ) {
        const double charges = st.irrigation / ccb::internal::plant_climate_split::charge_mm;
        iexamine::set_plant_water( seed, static_cast<int>( charges ) );
        seed.set_var( "crop_irrigation_fraction", charges - static_cast<int>( charges ) );
    }
    seed.set_var( "crop_soil_moisture_mm", st.moisture );
    seed.set_var( "crop_thermal_growth", st.thermal_growth );
    seed.set_var( "crop_growing_time", st.growing_time );
    if( st.climate.vernalization_days > 0 ) {
        seed.set_var( "crop_vernalization_days", st.chill );
    }
    seed.set_var( "crop_sampled_rain_mm", st.sampled_rain );
    seed.set_var( "crop_degree_days", st.degree_days );
    seed.set_var( "crop_water_demand_mm", st.water_demand );
    seed.set_var( "crop_water_supplied_mm", st.water_supplied );
    iexamine::set_plant_last_water_check( seed, start );
    iexamine::set_plant_effective_growth_turns( seed, static_cast<int>( st.effective ) );
    seed.set_var( "crop_growth_fraction", st.effective - static_cast<int>( st.effective ) );
}

bool is_repairable_field_furniture( const furn_id &furniture )
{
    return furniture->plant && ( furniture == furn_plant_seed.id() ||
                                 furniture == furn_plant_seedling.id() ||
                                 furniture == furn_plant_mature.id() ||
                                 furniture == furn_plant_harvest.id() ||
                                 furniture == furn_plant_overgrown.id() );
}

void reset_repaired_crop_vars( map &here, const tripoint_bub_ms &p, item &seed,
                               const field_crop &crop, time_point sown )
{
    if( crop.seed != seed.typeId() ) {
        seed.convert( crop.seed );
    }
    if( crop.seed == itype_seed_red_winter_wheat ) {
        seed.set_var( "crop_winter_wheat_v2", true );
    }
    ccb::domains::items::set_birthday( seed, std::max( sown, calendar::turn_zero ) );
    seed.set_var( "crop_field_sown", to_turn<int>( sown ) );
    seed.set_var( "crop_field_history_v3", true );
    iexamine::set_plant_last_water_check( seed, sown );
    iexamine::set_plant_effective_growth_turns( seed, 0 );
    seed.erase_var( "crop_soil_moisture_mm" );
    seed.erase_var( "crop_thermal_growth" );
    seed.erase_var( "crop_growing_time" );
    seed.erase_var( "crop_vernalization_days" );
    seed.erase_var( "crop_sampled_rain_mm" );
    seed.erase_var( "crop_degree_days" );
    seed.erase_var( "crop_water_demand_mm" );
    seed.erase_var( "crop_water_supplied_mm" );
    seed.erase_var( "crop_growth_fraction" );
    here.furn_set( p, furn_plant_seed );
}

} // namespace

void repair_regional_field_crop( map &here, const tripoint_bub_ms &p, item &seed )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    const bool update_winter_wheat = seed.typeId() == itype_seed_red_winter_wheat &&
                                     !seed.has_var( "crop_winter_wheat_v2" );
    const time_point game_start = calendar::start_of_game_for( wr );
    // Only replace untouched pregame history, never progress earned after the game began.
    const bool update_photoperiod = seed.type->seed->climate &&
                                    seed.type->seed->climate->photoperiod_sensitivity > 0 &&
                                    seed.has_var( "crop_field_sown" ) &&
                                    !seed.has_var( "crop_photoperiod_v1" ) &&
                                    iexamine::get_plant_last_water_check( seed ) <= game_start;
    if( ( seed.has_var( "crop_field_history_v4" ) && !update_winter_wheat && !update_photoperiod ) ||
        p.z() != 0 || !north_america::active( wr ) ||
        seed.has_flag( json_flag_HIDDEN_ITEM ) || !seed.type->seed->climate ) {
        return;
    }
    if( !is_repairable_field_furniture( here.furn( p ) ) ) {
        return;
    }
    const tripoint_abs_omt omt = project_to<coords::omt>( here.get_abs( p ) );
    overmapbuffer *const omb = wr != nullptr ? wr->overmaps() : nullptr;
    if( !seed.has_var( "crop_field_sown" ) &&
        ( ccb::domains::items::birthday( seed ) > calendar::start_of_cataclysm_for( wr ) || omb == nullptr ||
          omb->ter_existing( omt )->get_travel_cost_type() != oter_travel_cost_type::crop_field ) ) {
        return;
    }
    seed.set_var( "crop_field_history_v4", true );
    seed.set_var( "crop_photoperiod_v1", true );
    if( update_winter_wheat ) {
        seed.set_var( "crop_winter_wheat_v2", true );
    }
    if( iexamine::is_plant_fertilized( seed ) || iexamine::get_plant_water( seed ) > 0 ) {
        return;
    }
    const auto crop = regional_field_crop( wr, omt.xy(), seed.typeId() );
    if( !crop ) {
        return;
    }
    if( crop->photoperiod_sensitivity ) {
        seed.set_var( "crop_photoperiod_sensitivity", *crop->photoperiod_sensitivity );
    }
    const std::optional<time_point> sown =
        ( update_winter_wheat || update_photoperiod ) && seed.has_var( "crop_field_sown" ) ?
        std::optional<time_point>( time_point::from_turn(
                                       static_cast<int>( seed.get_var( "crop_field_sown", 0.0 ) ) ) ) :
        regional_field_sowing( wr, *crop, omt.xy(), calendar::start_of_cataclysm_for( wr ) );
    if( !sown ) {
        return;
    }
    if( !update_winter_wheat && !update_photoperiod && crop->seed == seed.typeId() &&
        seed.has_var( "crop_field_sown" ) &&
        seed.get_var( "crop_field_sown", 0.0 ) == to_turn<int>( *sown ) ) {
        return;
    }
    // Reconstruct growth from the corrected date so the old season's heat and rain aren't reused.
    reset_repaired_crop_vars( here, p, seed, *crop, *sown );
}

bool is_primary_crop_seed( const item &value )
{
    return value.is_seed() && !value.has_var( "crop_relay_waiting" );
}

item *relay_crop_at( map &here, const tripoint_bub_ms &p )
{
    for( item &value : here.i_at( p ) ) {
        if( value.has_var( "crop_relay_waiting" ) && value.is_seed() ) {
            return &value;
        }
    }
    return nullptr;
}

bool relay_corn_has_planting_weather( const map &here, const tripoint_bub_ms &p )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    const tripoint_abs_ms pos = here.get_abs( p );
    const time_point now = calendar::now( wr );
    const auto *const today = ccb::internal::plant_climate_split::sample_day( wr, pos, now );
    const auto *const tomorrow = ccb::internal::plant_climate_split::sample_day(
                                     wr, pos, now + 1_days );
    if( today == nullptr || tomorrow == nullptr ) {
        return false;
    }
    if( ( today->low + today->high ) / 2 < 10 || today->low < 4 ) {
        return false;
    }
    return ( tomorrow->low + tomorrow->high ) / 2 >= 10 && tomorrow->low >= 4;
}

void release_relay_crop( const map &here, const tripoint_bub_ms &p, item &seed,
                         double soil_water_mm )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    const time_point now = calendar::now( wr );
    seed.erase_var( "crop_relay_waiting" );
    iexamine::set_plant_last_water_check( seed, now );
    const islot_seed &slot = *seed.type->seed;
    if( !slot.climate || slot.get_harvest_stage_idx() <= 0 ) {
        return;
    }
    const crop_climate_profile &climate = *slot.climate;
    const auto &stages = slot.get_cumulative_stage_thresholds();
    const double emergence = to_turns<double>( stages.front() );
    const double maturity = to_turns<double>( stages[slot.get_harvest_stage_idx() - 1] );
    const double limit = emergence / maturity;
    const double per_model_day = ccb::internal::plant_climate_split::model_days /
                                 to_days<double>( calendar::year_length( wr ) );
    const auto soil = north_america::crop_soil_at( here.ter( p ) );
    const double capacity = crop_base_water_capacity( climate ) * soil.water_capacity;
    double moisture = std::clamp( seed.get_var( "crop_relay_start_water_mm", soil_water_mm ),
                                  0.0, capacity );
    seed.erase_var( "crop_relay_start_water_mm" );
    const options_manager *const opts = resolve_options( wr );
    const double water_use = std::max( 0.01f,
                                       options_manager::get_option<float>( opts, "CROP_WATER_CONSUMPTION" ) );
    const double growth_speed = options_manager::get_option<float>( opts, "CROP_GROWTH_SPEED" );
    double development = 0.0;
    const tripoint_abs_ms pos = here.get_abs( p );
    // A shaded understory can establish a seedling while the wheat finishes grain fill.
    const time_point start = ccb::domains::maps::crop_is_sheltered( here, p ) ? now :
                             std::max( ccb::domains::items::birthday( seed ), now - 60_days );
    for( time_point cursor = start; cursor < now && development < limit; ) {
        const time_duration elapsed = time_past_midnight( cursor );
        const time_duration step = std::min( 1_days - elapsed, now - cursor );
        const auto *const day = ccb::internal::plant_climate_split::sample_day( wr, pos, cursor );
        if( day != nullptr ) {
            const double days = to_days<double>( step ) * per_model_day;
            moisture = std::min( capacity, moisture +
                                 crop_rain_for_interval( *day, elapsed, step ) * soil.infiltration );
            const double demand = std::max( 0.0001, days * climate.water_mm / climate.growing_days *
                                            0.35 * water_use * day->reference_et_mm / 4.0 );
            const double water = std::min( moisture, demand );
            moisture -= water;
            development += 0.5 * days * ( water / demand ) * growth_speed * soil.root_growth *
                           std::min( climate.heat_units( day->low, day->high ) / climate.degree_days,
                                     1.0 / climate.growing_days );
        }
        cursor += step;
    }
    development = std::min( limit, development );
    seed.set_var( "crop_thermal_growth", development );
    seed.set_var( "crop_growing_time", development );
    seed.set_var( "crop_soil_moisture_mm", std::clamp( soil_water_mm, 0.0, capacity ) );
    iexamine::set_plant_effective_growth_turns( seed, static_cast<int>( maturity * development ) );
}

crop_water_status get_crop_water_status( const map &here, const tripoint_bub_ms &p,
        const item &seed )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    const furn_t &furniture = here.furn( p ).obj();
    const islot_seed &slot = *seed.type->seed;
    const crop_climate_profile &climate = *slot.climate;
    const auto &thresholds = slot.get_cumulative_stage_thresholds();
    const double maturity = to_turns<double>( thresholds[slot.get_harvest_stage_idx() - 1] );
    const double capacity = crop_base_water_capacity( climate ) *
                            crop_soil( here, p, furniture ).water_capacity;
    const double moisture = std::clamp( seed.get_var( "crop_soil_moisture_mm", capacity * 0.65 ),
                                        0.0, capacity );
    const double irrigation = iexamine::get_plant_max_water( furniture ) > 0 ?
                              ( iexamine::get_plant_water( seed ) +
                                seed.get_var( "crop_irrigation_fraction", 0.0 ) ) *
                              ccb::internal::plant_climate_split::charge_mm : 0.0;
    const double year_days = to_days<double>( calendar::year_length( wr ) );
    const double day_fraction = ccb::internal::plant_climate_split::model_days / year_days /
                                climate.growing_days;
    const auto *const day = ccb::internal::plant_climate_split::sample_day(
                                wr, here.get_abs( p ), calendar::now( wr ) );
    if( day == nullptr ) {
        return { moisture, capacity, irrigation, 0.0, false, false };
    }
    const bool sheltered = p.z() < 0 || ccb::domains::maps::is_roofed( here, p );
    const bool dormant = winter_crop_dormant( climate, ( day->low + day->high ) / 2 +
                         crop_temperature_offset( here, p, sheltered ) );
    const float water_use = options_manager::get_option<float>(
                                resolve_options( wr ), "CROP_WATER_CONSUMPTION" );
    return {
        moisture, capacity, irrigation,
        crop_water_need( wr, seed, furniture, effective_crop_turns( seed ) / maturity,
                         water_use, day->reference_et_mm ) * ( dormant ? 0.05 : 1.0 ),
        crop_heat_fraction( here, p, climate, *day, sheltered ) < day_fraction,
        dormant
    };
}

double crop_harvest_multiplier( const item &seed )
{
    const double demand = seed.get_var( "crop_water_demand_mm", 0.0 );
    if( demand <= 0 ) {
        return 1.0;
    }
    const double supplied = seed.get_var( "crop_water_supplied_mm", demand );
    return std::clamp( 1.0 - 1.1 * ( 1.0 - supplied / demand ), 0.0, 1.0 );
}

int crop_harvest_count( const ccb::sim::WorldRuntime *world, const item &seed, int count )
{
    if( count <= 0 ) {
        return 0;
    }
    const islot_seed &slot = *seed.type->seed;
    if( slot.climate && slot.climate->harvest_yield_g_per_m2 > 0 ) {
        const item fruit( slot.fruit_id, calendar::now( world ) );
        const double grams = static_cast<double>( units::to_gram( fruit.weight() ) );
        if( grams > 0 ) {
            const float harvest_mult = options_manager::get_option<float>(
                                           resolve_options( world ), "CROP_HARVEST_MULTIPLIER" );
            count = std::max( 1, static_cast<int>( std::round(
                    slot.climate->harvest_yield_g_per_m2 / grams * harvest_mult ) ) );
        }
    }
    // A harvestable standing crop retains a minimum primary yield; dead crops pass zero.
    return std::max( 1, static_cast<int>( std::round(
            count * crop_harvest_multiplier( seed ) ) ) );
}

time_duration update_crop_climate( const map &here, const tripoint_bub_ms &p, item &seed,
                                   const furn_t &furniture, float growth_speed, float water_use,
                                   bool finish_interval )
{
    const ccb::sim::WorldRuntime *const wr = here.world();
    const islot_seed &slot = *seed.type->seed;
    const crop_climate_profile &climate = *slot.climate;
    const auto &thresholds = slot.get_cumulative_stage_thresholds();
    const int harvest = slot.get_harvest_stage_idx();
    const time_duration maturity = thresholds[std::max( 0, harvest - 1 )];
    const options_manager *const opts = resolve_options( wr );
    const int overgrown = iexamine::get_plant_overgrown_stage_idx( slot );
    const bool allow_overgrowth = options_manager::get_option<bool>( opts, "CROP_OVERGROWN_ENABLED" ) &&
                                  !furniture.has_flag( "NO_CROP_OVERGROWTH" );
    const int final_stage = !allow_overgrowth && overgrown > 0 ?
                            overgrown - 1 : static_cast<int>( thresholds.size() ) - 1;
    const double per_model_day = ccb::internal::plant_climate_split::model_days /
                                 to_days<double>( calendar::year_length( wr ) );
    const north_america::crop_soil_properties initial_soil = crop_soil( here, p, furniture );
    const double base_capacity = crop_base_water_capacity( climate );
    const double capacity = base_capacity * initial_soil.water_capacity;
    const time_point now = calendar::now( wr );
    const time_point sown = time_point::from_turn( static_cast<int>(
                                seed.get_var( "crop_field_sown", to_turn<int>( ccb::domains::items::birthday( seed ) ) ) ) );
    time_point start = iexamine::get_plant_last_water_check( seed );
    if( !seed.has_var( "seed_last_water_check" ) || start < sown ) {
        start = sown;
    }

    double effective = effective_crop_turns( seed );
    const int current_stage = iexamine::get_plant_current_stage_idx( here, p,
                              slot.get_growth_stages() );
    if( current_stage > 0 && current_stage <= static_cast<int>( thresholds.size() ) ) {
        effective = std::max( effective, to_turns<double>( thresholds[current_stage - 1] ) );
    }
    if( start > now ) {
        return time_duration::from_turns( effective );
    }

    crop_step_state st{
        here, p, here.get_abs( p ), slot, climate, thresholds, final_stage,
        to_turns<double>( thresholds[std::max( 0, final_stage - 1 )] ),
        to_turns<double>( maturity ), per_model_day, per_model_day / climate.growing_days,
        ensure_seed_photoperiod( here, p, seed, climate ), growth_speed, water_use,
        ccb::domains::maps::is_roofed( here, p ) || p.z() < 0, seed.has_var( "crop_field_sown" ),
        calendar::start_of_game_for( wr ), &furniture, initial_soil, base_capacity, capacity,
        iexamine::get_plant_max_water( furniture ) > 0 ?
        ( iexamine::get_plant_water( seed ) + seed.get_var( "crop_irrigation_fraction", 0.0 ) ) *
        ccb::internal::plant_climate_split::charge_mm : 0.0,
        std::clamp( seed.get_var( "crop_soil_moisture_mm", capacity * 0.65 ), 0.0, capacity ),
        current_stage, effective,
        seed.get_var( "crop_thermal_growth", effective / to_turns<double>( maturity ) ),
        seed.get_var( "crop_growing_time", effective / to_turns<double>( maturity ) ),
        seed.get_var( "crop_vernalization_days", 0.0 ),
        seed.get_var( "crop_sampled_rain_mm", 0.0 ), seed.get_var( "crop_degree_days", 0.0 ),
        seed.get_var( "crop_water_demand_mm", 0.0 ), seed.get_var( "crop_water_supplied_mm", 0.0 ),
        start - 1_days
    };
    if( st.field_crop && !seed.has_var( "crop_field_history_v3" ) ) {
        backfill_field_history_pass( st, seed, sown, start );
    }
    const time_point end = finish_interval ? now : now - time_past_midnight( now ) % 1_hours;
    while( start < end && st.effective < st.final_growth ) {
        advance_crop_stage_furniture( st );
        const bool historical = st.field_crop && start < st.history_end;
        const time_point limit = historical ? std::min( end, st.history_end ) : end;
        const time_duration elapsed = time_past_midnight( start );
        const time_duration step = std::min( limit - start, 1_hours - elapsed % 1_hours );
        step_crop_hour( st, seed, start, step, historical );
        start += step;
        if( st.effective >= st.final_growth ) {
            st.effective = st.final_growth;
            break;
        }
    }
    if( st.effective >= st.final_growth ) {
        // A standing field crop still records its local weather after growth stops.
        start = record_post_growth_weather( st, start, end );
    }
    save_crop_climate_state( st, seed, start );
    return time_duration::from_turns( st.effective );
}
