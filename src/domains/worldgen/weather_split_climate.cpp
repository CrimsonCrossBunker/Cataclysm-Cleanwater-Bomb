#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_split_internal.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/systems/color.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather_type.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/game/init.h"
#include "domains/map/current_map.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_simulation_regions.h"
#include "sim/world/world_session_hooks.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/worldgen/north_america.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const activity_id ACT_WAIT_WEATHER( "ACT_WAIT_WEATHER" );
static const ter_str_id ter_t_greenhouse_tilled( "t_greenhouse_tilled" );

std::optional<double> weather_detail::regional_precipitation_rate( const weather_type_id &type,
        const w_point &sample )
{
    const std::string &id = type.str();
    if( id == "light_drizzle" || id == "drizzle" || id == "rain" || id == "rainstorm" ||
        id == "thunder" || id == "lightning" || id == "flurries" || id == "snowing" || id == "snowstorm" ) {
        return sample.climate_precipitation_mm_per_hour;
    }
    return std::nullopt;
}

static units::temperature highest_temp_on_day( time_point &base_date, const tripoint_abs_omt &pos,
        const weather_generator &weather_gen, const ccb::sim::WorldRuntime *world )
{
    units::temperature highest_temp = 0_C;
    // we search a 24 hour period around the base_date, the base_date is exactly in the center
    const time_duration search_radius = 12_hours;
    // how long between each check. The performance on this shouldn't be a problem, but if we want more/less granularity this is a simple lever.
    const time_duration check_interval = 15_minutes;
    const unsigned int seed = world != nullptr ? ccb::domains::game::get_seed( *world ) : 0U;

    // Iterate through the search window, checking temp each check_interval. Highest found value in the entire range is what ends up being returned.
    time_point check_date = base_date - search_radius;
    while( check_date <= base_date + search_radius ) {
        // A planting forecast needs only temperature. Generating wind also advances
        // gameplay RNG and changes the global wind direction during menu queries.
        const units::temperature checked_temp = weather_gen.get_weather_temperature(
                project_to<coords::ms>( pos ), check_date, seed );
        highest_temp = std::max( highest_temp, checked_temp );
        check_date = check_date + check_interval;
    }

    return highest_temp;
}

static bool has_sunlight_access( const map &here, const tripoint_bub_ms &pos )
{
    tripoint_bub_ms checked_pnt = pos;
    while( checked_pnt.z() < OVERMAP_HEIGHT ) {
        const tripoint_bub_ms pnt_above = {checked_pnt.xy(), checked_pnt.z() + 1 };
        const bool should_check_above = pnt_above.z() < OVERMAP_HEIGHT;
        // If checking above would take us outside of game bounds, just assume that it's all open air up there.
        const bool transparent_roof = should_check_above ?
                                      here.has_flag_ter( "NO_FLOOR", pnt_above ) || here.has_flag_ter( "TRANSPARENT_FLOOR", pnt_above ) :
                                      true;
        if( !here.is_outside( checked_pnt ) && !transparent_roof ) {
            return false;
        }
        checked_pnt = pnt_above;
    }
    return true;
}

bool can_creature_see_sky( const Creature &target )
{
    ccb::sim::WorldRuntime *const wr = target.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = wr->current_map();
    const tripoint_bub_ms pos = target.pos_bub( here );
    if( has_sunlight_access( here, pos ) ) {
        return true;
    }

    std::array<direction, 8> adjacentDir = {
        direction::NORTH, direction::NORTHEAST, direction::EAST,
        direction::SOUTHEAST, direction::SOUTH, direction::SOUTHWEST,
        direction::WEST, direction::NORTHWEST
    };
    for( direction &elem : adjacentDir ) {
        tripoint_rel_ms apos = tripoint_rel_ms( point_rel_ms( displace_XY( elem ) ), 0 );

        // Don't check adjacent sky lights to save CPU cycles.
        if( here.inbounds( pos + apos ) && here.is_outside( pos + apos ) ) {
            return true;
        }
    }

    return false;
}

ret_val<void> warm_enough_to_plant( const weather_manager &weather, const tripoint_bub_ms &pos,
                                    const itype_id &it )
{
    std::map<time_point, units::temperature> planting_times;
    ccb::sim::WorldRuntime *const wr = weather.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();

    if( !has_sunlight_access( here, pos ) &&
        !here.has_flag( ter_furn_flag::TFLAG_INDOOR_GROWTH, pos ) ) {
        return ret_val<void>::make_failure( _( "Plants need sunlight to grow!  You can't plant there." ) );
    }

    if( here.ter( pos ).id() == ter_t_greenhouse_tilled ) {
        return ret_val<void>::make_success();
    }


    const tripoint_abs_ms abs = here.get_abs( pos );
    const tripoint_abs_omt checked_omt = project_to<coords::omt>( abs );

    const std::vector<std::pair<flag_id, time_duration>> &growth_stages = it->seed->get_growth_stages();
    // we will iterate a copy of the weather into the future to see if they'll be plantable then as well.
    const weather_generator weather_gen = weather.get_cur_weather_gen();
    // initialize the first...
    time_point check_date = calendar::now( weather.world() );
    planting_times[check_date] = highest_temp_on_day( check_date, checked_omt, weather_gen, wr );
    for( const auto &pair : growth_stages ) {
        // TODO: Replace epoch checks with data from a farmer's almanac
        check_date = check_date + pair.second;
        // The [] operator in std::map inserts an entry if it doesn't already exist.
        planting_times[check_date] = highest_temp_on_day( check_date, checked_omt, weather_gen, wr );
    }
    for( const std::pair<const time_point, units::temperature> &pair : planting_times ) {
        // This absolutely needs to be a time point.
        add_msg_debug( debugmode::DF_MAP,
                       "Checking plant time %s, highest temperature %s…",
                       //NOLINTNEXTLINE(cata-translations-in-debug-messages)
                       to_string( wr, pair.first ), print_temperature( pair.second, 2 ) );
        if( pair.second < it->seed->get_growth_temp() ) {
            add_msg_debug( debugmode::DF_MAP, "Planting failure!  %s needs temperature of %s but found only %s",
                           it->nname( 1 ), print_temperature( it->seed->get_growth_temp(), 2 ),
                           print_temperature( pair.second, 2 ) );
            return ret_val<void>::make_failure(
                       _( "If you plant now, the cold will kill this plant before it can be harvested!" ) );
        }
    }
    return ret_val<void>::make_success();
}

weather_manager::weather_manager()
{
    lightning_active = false;
    weather_override = WEATHER_NULL;
    nextweather = calendar::before_time_starts;
    temperature = 0_K;
    weather_id = WEATHER_CLEAR;
}

const weather_generator &weather_manager::get_cur_weather_gen() const
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr );
    const overmap &om = ccb::domains::game::get_cur_om( *wr );
    return om.get_settings().get_settings_weather();
}

void weather_manager::on_game_start()
{
    clear_plant_climate_cache();
    historical_weather.clear();
    historical_weather_dimension.reset();
    last_weather_turn.reset();
    indoor_reference_time.reset();
    regional_climate::set_calendar_location( world(), std::nullopt );
    const options_manager *const opts = world() != nullptr ? world()->options() :
                                        DynamicDataLoader::get_instance().options();
    if( options_manager::get_option<std::string>( opts, "ETERNAL_WEATHER" ) != "normal" ) {
        weather_override = static_cast<weather_type_id>
                           ( options_manager::get_option<std::string>( opts, "ETERNAL_WEATHER" ) );
        set_nextweather( calendar::now( world() ) );
    } else {
        weather_override = WEATHER_NULL;
        set_nextweather( calendar::now( world() ) );
    }
}

void weather_manager::update_solar_location()
{
    ccb::sim::WorldRuntime *const wr = world();
    if( north_america::active( wr ) ) {
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            const auto solar_location = north_america::location( wr->player().pos_abs().xy() );
            calendar::set_location( wr, solar_location.latitude, solar_location.longitude );
        }
    } else if( wr != nullptr && wr->sim_world() != nullptr && wr->sim_world()->north_america_world ) {
        const options_manager *const opts = wr->options() != nullptr ? wr->options() :
                                            DynamicDataLoader::get_instance().options();
        calendar::set_location( wr, options_manager::get_option<float>( opts, "LATITUDE" ),
                                options_manager::get_option<float>( opts, "LONGITUDE" ) );
    }
}

void weather_manager::update_weather()
{
    CATA_PROFILE_SCOPE();
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_character() != nullptr &&
                 wr->active_map_context() != nullptr );
    Character &player_character = wr->player();
    if( last_weather_turn && ( calendar::now( wr ) < *last_weather_turn ||
                               calendar::now( wr ) - *last_weather_turn > 1_hours ) ) {
        if( calendar::now( wr ) < *last_weather_turn ) {
            snow_depth_map.clear();
            historical_weather.clear();
        }
        clear_plant_climate_cache();
        clear_temp_cache();
        indoor_reference_time.reset();
        nextweather = calendar::now( wr );
    }
    last_weather_turn = calendar::now( wr );
    update_solar_location();
    weather_changed = false;
    if( weather_id == WEATHER_NULL || calendar::now( wr ) >= nextweather ) {
        w_point &w = *weather_precise;
        const weather_generator &weather_gen = get_cur_weather_gen();
        regional_climate::set_calendar_location( wr, weather_gen.climate_location(
                    wr, player_character.pos_abs() ) );
        w = weather_gen.sample_weather( player_character.pos_abs(), calendar::now( wr ),
                                        ccb::domains::game::get_seed( *wr ), true, nullptr, wr );
        weather_type_id old_weather = weather_id;
        climate_precipitation_mm_per_hour.reset();
        const options_manager *const opts = wr->options() != nullptr ? wr->options() :
                                            DynamicDataLoader::get_instance().options();
        std::string eternal_weather_option = options_manager::get_option<std::string>( opts,
                                             "ETERNAL_WEATHER" );
        if( eternal_weather_option != "normal" ) {
            weather_id = static_cast<weather_type_id>( eternal_weather_option );
        } else if( weather_override == WEATHER_NULL ) {
            weather_id = weather_gen.get_weather_conditions( wr, w );
            const auto rate = weather_detail::regional_precipitation_rate( weather_id, w );
            if( rate && *rate > 0 ) {
                climate_precipitation_mm_per_hour = rate;
            }
        } else {
            weather_id = weather_override;
        }
        weather_changed = weather_id != old_weather;

        sfx::do_ambient( wr );
        temperature = w.temperature;
        winddirection = wind_direction_override ? *wind_direction_override : w.winddirection;
        windspeed = windspeed_override ? *windspeed_override : w.windpower;
        lightning_active = false;
        nextweather = calendar::now( wr ) + ccb::sim::random::range( player_character.world(),
                      weather_id->duration_min, weather_id->duration_max );
        if( w.climate_precipitation_mm_per_hour && eternal_weather_option == "normal" &&
            weather_override == WEATHER_NULL ) {
            // Climate events start and end on hourly boundaries.
            const time_duration into_hour = ( time_past_midnight( calendar::now( wr ) ) % 1_hours +
                                              1_hours ) % 1_hours;
            const time_duration until_hour = 1_hours - into_hour;
            nextweather = std::min( nextweather, calendar::now( wr ) + until_hour );
        }
        map &here = wr->current_map();
        if( wr->distractions().distraction_weather_change &&
            weather_changed && weather_id->dangerous &&
            here.get_abs_sub().z() >= 0 && here.is_outside( player_character.pos_bub() )
            && !player_character.has_activity( ACT_WAIT_WEATHER ) ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *wr, distraction_type::weather_change,
                    string_format( _( "The weather changed to %s!" ), weather_id->name ) );
        }

        if( weather_id->sight_penalty != old_weather->sight_penalty ) {
            const auto dirty_caches = []( map &terrain ) {
                for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                    terrain.set_transparency_cache_dirty( z );
                    terrain.set_seen_cache_dirty( z );
                }
            };
            if( wr->mp_hooks() != nullptr && wr->mp_hooks()->has_regions( *wr ) ) {
                wr->mp_hooks()->visit_resident_maps( *wr, here, dirty_caches );
            } else {
                dirty_caches( here );
            }
        }
        if( old_weather != WEATHER_NULL ) {
            ccb::sim::scripting::IDomainScriptPort &script_port =
                ccb::sim::scripting::active_domain_script_port( wr );
            if( weather_changed ) {
                script_port.dispatch_native_hook(
                "on_weather_changed", {
                    { "before", old_weather.str() },
                    { "after", weather_id.str() }
                } );
            }
            script_port.dispatch_native_hook(
            "on_weather_updated", {
                { "weather", weather_id.str() },
                {
                    "temperature",
                    units::to_celsius( temperature )
                },
                {
                    "windpower",
                    static_cast<std::int64_t>( windspeed )
                }
            } );
        }
    }
    update_snow_depth();
}

namespace
{
constexpr int snow_cell_width = 32;
constexpr time_duration snow_history = 28_days;
constexpr double max_snow_depth_mm = 800.0;
constexpr double legacy_snow_ratio = 12.0;

void catch_up_snow( omt_snow_state &pack, const tripoint_abs_omt &cell,
                    const weather_manager &weather, time_point now )
{
    ccb::sim::WorldRuntime *const wr = weather.world();
    const weather_generator &generator = weather.get_cur_weather_gen();
    const auto position = project_to<coords::ms>( cell + point( snow_cell_width / 2,
        snow_cell_width / 2 ) );
    const auto climate = generator.climate_at( wr, position );
    const options_manager *const opts = wr != nullptr ? wr->options() :
                                        DynamicDataLoader::get_instance().options();
    const std::string eternal = options_manager::get_option<std::string>( opts, "ETERNAL_WEATHER" );
    const weather_type_id forced = eternal == "normal" ? weather.weather_override :
                                   weather_type_id( eternal );
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
    time_point start = std::max( pack.last_update, now - snow_history );
    while( start < now ) {
        const time_duration step = std::min( now - start, now - start > 7_days ? 3_hours : 1_hours );
        const w_point sample = generator.sample_weather( position, start + step / 2, seed,
            false, &climate, wr );
        const weather_type_id type = forced != WEATHER_NULL ? forced :
                                     generator.get_weather_conditions( wr, sample );
        const auto climate_rate = forced == WEATHER_NULL ? weather_detail::regional_precipitation_rate( type, sample ) :
                                  std::nullopt;
        const double rate = climate_rate.value_or( precip_mm_per_hour( type->precip ) );
        advance_snowpack( pack, rate,
                          units::to_celsius( weather.forced_temperature.value_or( sample.temperature ) ),
                          sample.humidity, sample.windpower, to_hours<double>( step ) );
        start += step;
    }
    pack.last_update = now;
}
} // namespace

tripoint_abs_omt snow_climate_cell( const tripoint_abs_omt &location )
{
    const point cell = divide_xy_round_to_minus_infinity( location.xy().raw(), snow_cell_width );
    return tripoint_abs_omt( cell.x * snow_cell_width, cell.y * snow_cell_width, 0 );
}

snow_cover classify_snow( double depth_mm )
{
    if( depth_mm >= 500 ) {
        return snow_cover::deep;
    }
    if( depth_mm >= 250 ) {
        return snow_cover::medium;
    }
    return depth_mm >= 1 ? snow_cover::light : snow_cover::none;
}

int snow_move_penalty( snow_cover cover )
{
    return cover == snow_cover::deep ? 100 : cover == snow_cover::medium ? 50 : 0;
}

void advance_snowpack( omt_snow_state &pack, double water_rate, double temperature_c,
                       double humidity, double wind_mph, double hours )
{
    if( pack.water_mm < 0 ) {
        pack.water_mm = pack.depth_mm / legacy_snow_ratio;
    }
    const double snow_fraction = std::clamp( ( 2.0 - temperature_c ) / 3.0, 0.0, 1.0 );
    const double snowfall = water_rate * snow_fraction * hours;
    const double fresh_ratio = std::clamp( 12.0 - temperature_c * 0.7, 6.0, 22.0 );
    pack.water_mm += snowfall;
    pack.depth_mm += snowfall * fresh_ratio;
    if( pack.water_mm <= 0 ) {
        pack.depth_mm = 0;
        return;
    }

    // Estimate melt in water equivalents with a degree-day factor. Rain
    // adds a small melt contribution when it falls on an above-freezing pack.
    const double thaw = std::max( 0.0, temperature_c );
    const double melt_rate = 4.0 / 24 * thaw + 0.025 * water_rate * ( 1 - snow_fraction ) * thaw;
    const double dryness = 1 - std::clamp( humidity / 100, 0.0, 1.0 );
    const double sublimation = dryness * ( 0.025 + 0.004 * std::min( wind_mph, 40.0 ) );
    const double remaining = std::max( 0.0, pack.water_mm - ( melt_rate + sublimation ) * hours );
    pack.depth_mm *= remaining / pack.water_mm;
    pack.water_mm = remaining;

    const double settled_depth = std::min( pack.depth_mm, remaining * 5.0 );
    pack.depth_mm = settled_depth + ( pack.depth_mm - settled_depth ) *
                    std::exp( -hours * ( 0.004 + thaw * 0.001 ) );
    if( pack.depth_mm > max_snow_depth_mm ) {
        pack.water_mm *= max_snow_depth_mm / pack.depth_mm;
        pack.depth_mm = max_snow_depth_mm;
    }
}

void weather_manager::update_snow_depth()
{
    if( !calendar::once_every( world(), 1_minutes ) || weather_id == WEATHER_NULL ) {
        return;
    }
    if( calendar::once_every( world(), 1_days ) ) {
        for( auto it = snow_depth_map.begin(); it != snow_depth_map.end(); ) {
            if( calendar::now( world() ) - it->second.last_update > snow_history ) {
                it = snow_depth_map.erase( it );
            } else {
                ++it;
            }
        }
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_character() == nullptr ) {
        return;
    }
    const tripoint_abs_omt cell = snow_climate_cell( wr->player().pos_abs_omt() );
    auto existing = snow_depth_map.find( cell );
    if( existing == snow_depth_map.end() ) {
        get_snow_depth_mm( cell );
        return;
    }
    omt_snow_state &pack = existing->second;
    const time_duration elapsed = calendar::now( world() ) - pack.last_update;
    if( elapsed <= 0_turns ) {
        return;
    }
    if( elapsed > 1_hours ) {
        catch_up_snow( pack, cell, *this, calendar::now( world() ) );
        return;
    }
    const double precipitation = climate_precipitation_mm_per_hour.value_or(
                                     precip_mm_per_hour( weather_id->precip ) );
    advance_snowpack( pack, precipitation,
                      units::to_celsius( forced_temperature.value_or( temperature ) ),
                      weather_precise->humidity, windspeed, to_hours<double>( elapsed ) );
    pack.last_update = calendar::now( world() );
}

double weather_manager::get_snow_depth_mm( const tripoint_abs_omt &location ) const
{
    if( location.z() < 0 || world() == nullptr || weather_id == WEATHER_NULL ) {
        return 0;
    }
    const tripoint_abs_omt cell = snow_climate_cell( location );
    auto [it, inserted] = snow_depth_map.try_emplace( cell );
    if( inserted ) {
        it->second.last_update = calendar::now( world() ) - snow_history;
    }
    if( calendar::now( world() ) - it->second.last_update >= 1_hours ) {
        catch_up_snow( it->second, cell, *this, calendar::now( world() ) );
    }
    return it->second.depth_mm;
}

snow_cover weather_manager::get_snow_cover( const map &here,
        const tripoint_bub_ms &position ) const
{
    return here.is_outside( position ) ? get_surface_snow_cover( here, position ) : snow_cover::none;
}

snow_cover weather_manager::get_surface_snow_cover( const map &here,
        const tripoint_bub_ms &position ) const
{
    if( position.z() < 0 || !here.inbounds( position ) ) {
        return snow_cover::none;
    }
    const snow_cover cover = classify_snow( get_snow_depth_mm(
            project_to<coords::omt>( here.get_abs( position ) ) ) );
    if( cover == snow_cover::none || ccb::domains::maps::is_open_air( here,  position ) || ccb::domains::maps::is_roofed( here,  position ) ||
        here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, position ) ||
        here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, position ) ) {
        return snow_cover::none;
    }
    return cover;
}

void weather_manager::set_nextweather( time_point t )
{
    nextweather = t;
    update_weather();
}

double indoor_heat_retention( double wall_loss, int openings, double wind_mph )
{
    // Approximate conduction and wind-driven infiltration as parallel losses.
    return 1.0 / ( 1.0 + wall_loss + openings * ( 1.2 + 0.06 * wind_mph ) );
}

namespace
{
double room_heat_retention( const map &here, const tripoint_bub_ms &location, double wind )
{
    constexpr int sample_radius = 6;
    static constexpr std::array<point, 4> directions{ point::north, point::east,
            point::south, point::west };
    int openings = 0;
    double wall_loss = 0;
    for( const point &direction : directions ) {
        double side_loss = 0.20;
        for( int distance = 1; distance <= sample_radius; ++distance ) {
            const tripoint_bub_ms boundary = location + direction * distance;
            if( !here.inbounds( boundary ) ) {
                break;
            }
            const ter_t &surface = here.ter( boundary ).obj();
            if( surface.movecost == 0 ) {
                if( surface.has_flag( "WINDOW" ) ) {
                    side_loss = 0.32;
                } else if( surface.has_flag( "DOOR" ) ) {
                    side_loss = 0.20;
                } else if( surface.has_flag( "WALL" ) ) {
                    side_loss = 0.07;
                }
                break;
            }
            if( here.is_outside( boundary ) ||
                ( ( surface.has_flag( "WINDOW" ) || surface.has_flag( "DOOR" ) ) &&
                  here.is_outside( boundary + direction ) ) ) {
                side_loss = 0;
                ++openings;
                break;
            }
        }
        wall_loss += side_loss;
    }
    return indoor_heat_retention( wall_loss, openings, wind );
}
} // namespace

units::temperature weather_manager::get_temperature( const tripoint_bub_ms &location )
{
    if( forced_temperature ) {
        return *forced_temperature;
    }

    const auto &cached = temperature_cache.find( location );
    if( cached != temperature_cache.end() ) {
        return cached->second;
    }

    ccb::sim::WorldRuntime *const wr = world();
    const bool has_map = wr != nullptr && wr->active_map_context() != nullptr;
    units::temperature temp = ( location.z() < 0 && has_map ) ?
                              get_area_temperature( project_to<coords::omt>( wr->current_map().get_abs( location ) ) ) :
                              temperature;

    if( has_map && wr->sim_world() != nullptr && !wr->sim_world()->new_game &&
        !wr->sim_world()->swapping_dimensions ) {
        const map &here = wr->current_map();
        const tripoint_bub_ms player = wr->primary_character() != nullptr ?
                                       wr->player().pos_bub() : location;
        const unsigned int seed = ccb::domains::game::get_seed( *wr );
        if( location.z() >= 0 && here.inbounds( location ) &&
            std::abs( location.z() - player.z() ) <= 1 &&
            square_dist( location.xy().raw(), player.xy().raw() ) <= 18 &&
            ( !here.is_outside( location ) || ccb::domains::maps::is_roofed( here,  location ) ) ) {
            if( !indoor_reference_time || calendar::now( wr ) < *indoor_reference_time ||
                calendar::now( wr ) - *indoor_reference_time >= 30_minutes ) {
                const auto &generator = get_cur_weather_gen();
                const tripoint_abs_ms origin = here.get_abs( player );
                double mean_c = 0;
                for( int hours = 2; hours < 24; hours += 4 ) {
                    mean_c += units::to_celsius( generator.get_weather_temperature(
                                                     origin, calendar::now( wr ) - hours * 1_hours, seed ) ) / 6;
                }
                indoor_reference_temperature = units::from_celsius( mean_c );
                indoor_reference_time = calendar::now( wr );
            }
            const double retention = room_heat_retention( here, location, windspeed );
            temp = units::from_celsius( units::to_celsius( temp ) * ( 1 - retention ) +
                                        units::to_celsius( indoor_reference_temperature ) * retention );
        }

        units::temperature_delta temp_mod;
        temp_mod = get_heat_radiation( *wr, location );
        temp_mod += get_convection_temperature( *wr, location );
        temp_mod += ccb::domains::maps::get_temperature_mod( here,  location );
        if( location.z() >= 0 || !north_america::active( wr ) ) {
            temp_mod += weather_id->temperature_modifier;
        }

        temp += temp_mod;
    }

    temperature_cache.emplace( location, temp );
    return temp;
}

units::temperature weather_manager::get_historical_temperature( const tripoint_abs_ms &location,
        time_point when )
{
    ccb::sim::WorldRuntime *const wr = world();
    const dimension_id dimension = wr != nullptr ?
                                   ccb::domains::game::get_dimension_prefix( *wr ) :
                                   dimension_id::NULL_ID();
    if( historical_weather_dimension != dimension ) {
        historical_weather.clear();
        historical_weather_dimension = dimension;
    }
    const tripoint_abs_omt cell = snow_climate_cell( project_to<coords::omt>( location ) );
    const tripoint_abs_ms center = project_to<coords::ms>( cell + point( snow_cell_width / 2,
                                   snow_cell_width / 2 ) );
    const weather_generator &generator = get_cur_weather_gen();
    auto found = historical_weather.find( cell );
    if( found == historical_weather.end() ) {
        if( historical_weather.size() >= 16 ) {
            historical_weather.clear();
        }
        found = historical_weather.try_emplace( cell ).first;
        found->second.normals = generator.climate_at( wr, center );
    }
    historical_weather_cell &history = found->second;
    const int sample_time = to_turn<int>( when );
    const auto existing = history.samples.find( sample_time );
    if( existing != history.samples.end() ) {
        return existing->second;
    }
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
    const units::temperature sample = generator.get_weather_temperature( center, when, seed,
                                      &history.normals, wr );
    if( history.samples.size() >= 4096 ) {
        history.samples.clear();
    }
    history.samples.emplace( sample_time, sample );
    return sample;
}

units::temperature weather_manager::get_area_temperature( const tripoint_abs_omt &location ) const
{
    if( location.z() >= 0 ) {
        return temperature;
    }
    const weather_generator &generator = get_cur_weather_gen();
    if( !north_america::active( world() ) ) {
        return units::from_celsius( generator.base_temperature );
    }
    auto entry = ground_temperature_cache.find( location );
    if( entry == ground_temperature_cache.end() ) {
        ccb::sim::WorldRuntime *const wr = world();
        const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
        entry = ground_temperature_cache.emplace( location, generator.get_ground_temperature(
                    project_to<coords::ms>( location ), calendar::now( wr ), seed, wr ) ).first;
    }
    return entry->second;
}

void weather_manager::clear_temp_cache()
{
    temperature_cache.clear();
    ground_temperature_cache.clear();
}
