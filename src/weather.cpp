#include "weather.h"
#include "climate_seasons.h"

#include <color.h>
#include <pimpl.h>
#include <type_id.h>
#include <weather_type.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "body_part_set.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "character.h"
#include "character_attire.h"
#include "city.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "game.h"
#include "init.h"
#include "current_map.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "map.h"
#include "map_simulation_regions.h"
#include "mp_world_session.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "math_defines.h"
#include "messages.h"
#include "omdata.h"
#include "options.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "north_america.h"
#include "overmapbuffer.h"
#include "player_control.h"
#include "pocket_type.h"
#include "plant_climate.h"
#include "point.h"
#include "profiling.h"
#include "regional_settings.h"
#include "ret_val.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "string_formatter.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const activity_id ACT_WAIT_WEATHER( "ACT_WAIT_WEATHER" );

static const efftype_id effect_glare( "glare" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_snow_glare( "snow_glare" );

static const flag_id json_flag_RAINPROOF( "RAINPROOF" );
static const flag_id json_flag_RAIN_PROTECT( "RAIN_PROTECT" );
static const flag_id json_flag_SUN_GLASSES( "SUN_GLASSES" );

static const itype_id itype_water( "water" );

static const json_character_flag json_flag_GLARE_RESIST( "GLARE_RESIST" );
static const json_character_flag json_flag_HIGH_GLARE( "HIGH_GLARE" );
static const json_character_flag json_flag_RAIN_IMMUNE( "RAIN_IMMUNE" );

static const oter_type_str_id oter_type_forest( "forest" );
static const oter_type_str_id oter_type_forest_water( "forest_water" );

static const ter_str_id ter_t_greenhouse_tilled( "t_greenhouse_tilled" );

static const trait_id trait_FEATHERS( "FEATHERS" );

/**
 * \defgroup Weather "Weather and its implications."
 * @{
 */

bool is_creature_outside( const Creature &target )
{
    ccb::sim::WorldRuntime *const wr = target.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = wr->current_map();
    const tripoint_bub_ms pos = target.pos_bub( here );

    return here.is_outside( tripoint_bub_ms( pos.xy(), here.get_abs_sub().z() ) ) &&
           here.get_abs_sub().z() >= 0;
}

weather_type_id get_bad_weather( const weather_manager &weather )
{
    weather_type_id bad_weather = WEATHER_NULL;
    for( const weather_type_id &weather_type : weather.get_cur_weather_gen().sorted_weather ) {
        if( weather_type->precip == precip_class::heavy ) {
            bad_weather = weather_type;
        }
    }
    return bad_weather;
}

/**
 * Glare.
 * Causes glare effect to player's eyes if they are not wearing applicable eye protection.
 * @param intensity Level of sun brightness
 */
static void apply_glare( const weather_type_id &w, Character &player_character )
{
    ccb::sim::WorldRuntime *const wr = player_character.world();
    //General prerequisites for glare
    if( ( wr != nullptr && ccb::domains::game::is_sheltered( *wr, player_character.pos_bub() ) ) ||
        player_character.in_sleep_state() ||
        player_character.worn_with_flag( json_flag_SUN_GLASSES ) ||
        player_character.has_flag( json_flag_GLARE_RESIST ) ||
        player_character.is_blind() ) {
        return;
    }

    time_duration dur = 0_turns;
    const efftype_id *effect = nullptr;
    const time_point now = calendar::now( player_character.world() );
    season_type season = season_of_year( now );
    if( season == WINTER &&
        incident_sun_irradiance( w, now ) > irradiance::moderate ) {
        // Winter snow glare happens at lower irradiance
        effect = &effect_snow_glare;
        dur = player_character.has_effect( *effect ) ? 10_turns : 20_turns;
    } else if( incident_sun_irradiance( w, now ) > irradiance::high ) {
        effect = &effect_glare;
        dur = player_character.has_effect( *effect ) ? 10_turns : 20_turns;
    }

    //apply final glare effect
    if( dur > 0_turns && effect != nullptr ) {
        //enhance/reduce by some traits
        if( player_character.has_flag( json_flag_HIGH_GLARE ) ) {
            dur = dur * 2;
        }
        // Glare in all your eyes
        for( bodypart_id &bp : player_character.get_all_body_parts_of_type(
                 bp_type::sensor ) ) {
            player_character.add_effect( *effect, dur, bp );
        }
    }
}

// STEP3-LEGACY-WRAPPER
void glare( const weather_type_id &w )
{
    apply_glare( w, g->runtime().player() );
}

////// food vs weather

float incident_sunlight( const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f, sun_light_at( t ) * wtype->light_multiplier + wtype->light_modifier );
}

float incident_moonlight( const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f, moon_light_at( t ) * wtype->light_multiplier +
                            wtype->light_modifier );
}

float incident_sun_irradiance( const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f, sun_irradiance( t ) * wtype->sun_multiplier );
}

static void proc_weather_sum( const weather_type_id &wtype, weather_sum &data,
                              const time_point &t, const time_duration &tick_size,
                              std::optional<double> climate_rate )
{
    double amount = 0;
    if( wtype->rains && climate_rate && *climate_rate > 0 ) {
        amount = *climate_rate * to_turns<int>( tick_size );
    } else if( wtype->rains ) {
        switch( wtype->precip ) {
            case precip_class::very_light:
                amount = 1 * to_turns<int>( tick_size );
                break;
            case precip_class::light:
                amount = 4 * to_turns<int>( tick_size );
                break;
            case precip_class::heavy:
                amount = 8 * to_turns<int>( tick_size );
                break;
            default:
                break;
        }
    }
    data.rain_amount += amount;

    // TODO: Change this sunlight "sampling" here into a proper interpolation
    const float tick_sunlight = incident_sunlight( wtype, t );
    data.sunlight += tick_sunlight * to_turns<int>( tick_size );
    const float tick_irradiance = incident_sun_irradiance( wtype, t );
    data.radiant_exposure += tick_irradiance * to_seconds<int>( tick_size );
}

static std::optional<double> regional_precipitation_rate( const weather_type_id &type,
        const w_point &sample )
{
    const std::string &id = type.str();
    if( id == "light_drizzle" || id == "drizzle" || id == "rain" || id == "rainstorm" ||
        id == "thunder" || id == "lightning" || id == "flurries" || id == "snowing" || id == "snowstorm" ) {
        return sample.climate_precipitation_mm_per_hour;
    }
    return std::nullopt;
}

weather_type_id current_weather( const weather_manager &weather, const tripoint_abs_ms &location )
{
    return current_weather( weather, location, calendar::now( weather.world() ) );
}

static int local_windpower_on_map( const map *here, int windpower, const oter_id &omter,
                                   const tripoint_abs_ms &location, const int &winddirection,
                                   bool sheltered )
{
    if( sheltered ) {
        return 0;
    }
    if( ( omter->get_type_id() == oter_type_forest ) ||
        ( omter->get_type_id() == oter_type_forest_water ) ) {
        windpower = windpower / 2;
    }
    if( location.z() > 0 ) {
        windpower = windpower + ( location.z() * std::min( 5, windpower ) );
    }
    if( here != nullptr ) {
        rl_vec2d windvec = convert_wind_to_coord( winddirection );
        const tripoint_bub_ms triblocker( here->get_bub( location ) +
                                          point( windvec.x, windvec.y ) );
        if( here->has_flag( ter_furn_flag::TFLAG_BLOCK_WIND, triblocker ) ) {
            windpower = windpower / 10;
        }
    }
    return windpower;
}

weather_type_id current_weather( const weather_manager &weather, const tripoint_abs_ms &location,
                                 const time_point &t )
{
    const weather_generator &wgen = weather.get_cur_weather_gen();
    if( weather.weather_override != WEATHER_NULL ) {
        return weather.weather_override;
    }
    ccb::sim::WorldRuntime *const wr = weather.world();
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
    return wgen.get_weather_conditions( location, t, seed );
}

////// Funnels.
weather_sum sum_conditions( const weather_manager &weather, const time_point &start,
                            const time_point &end, const tripoint_abs_ms &location )
{
    time_duration tick_size = 0_turns;
    weather_sum data;

    ccb::sim::WorldRuntime *const wr = weather.world();
    const options_manager *const opts = wr != nullptr ? wr->options() :
                                        DynamicDataLoader::get_instance().options();
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
    const map *const here = ( wr != nullptr && wr->active_map_context() != nullptr ) ?
                            &wr->current_map() : nullptr;
    const oter_id omter = ( wr != nullptr && wr->overmaps() != nullptr ) ?
                          wr->overmaps()->ter( project_to<coords::omt>( location ) ) :
                          oter_id();

    const weather_generator &generator = weather.get_cur_weather_gen();
    const std::string eternal = options_manager::get_option<std::string>( opts, "ETERNAL_WEATHER" );
    const weather_type_id forced = eternal == "normal" ? weather.weather_override :
                                   weather_type_id( eternal );
    for( time_point t = start; t < end; t += tick_size ) {
        const time_duration diff = end - t;
        if( diff < 10_turns ) {
            tick_size = 1_turns;
        } else if( diff > 7_days ) {
            tick_size = 1_hours;
        } else {
            tick_size = 1_minutes;
        }

        tick_size = std::min( tick_size, diff );
        weather_type_id wtype = forced;
        std::optional<double> climate_rate;
        if( wtype == WEATHER_NULL ) {
            const w_point sample = generator.sample_weather( location, t, seed );
            wtype = generator.get_weather_conditions( sample );
            climate_rate = regional_precipitation_rate( wtype, sample );
        }
        proc_weather_sum( wtype, data, t, tick_size, climate_rate );
        data.wind_amount += local_windpower_on_map( here, weather.windspeed, omter, location,
                            weather.winddirection, false ) * to_turns<int>( tick_size );
    }
    return data;
}

/**
 * Determine what a funnel has filled out of game, using funnelcontainer.bday as a starting point.
 */
void retroactively_fill_from_funnel( const weather_manager &weather, item &it, const trap &tr,
                                     const time_point &start, const time_point &end,
                                     const tripoint_abs_ms &pos )
{
    if( start > end || !tr.is_funnel() ) {
        return;
    }

    // bday == last fill check
    ccb::domains::items::set_birthday( it,  end );
    weather_sum data = sum_conditions( weather, start, end, pos );

    // Technically 0.0 division is OK, but it will be cleaner without it
    if( data.rain_amount > 0 ) {
        const int rain = roll_remainder( weather.world(),
                                         1.0 / tr.funnel_turns_per_charge( data.rain_amount ) );
        ccb::domains::items::add_rain_to_container( it,  rain, end );
        // add_msg_debug( "Retroactively adding %d water from turn %d to %d", rain, startturn, endturn);
    }
}

/**
 * Add charge(s) of rain to given container, possibly contaminating it.
 */
void ccb::domains::items::add_rain_to_container( item &item_self,  int charges, time_point turn )
{
    if( charges <= 0 ) {
        return;
    }
    item ret( itype_water, turn );
    const int capa = ccb::domains::items::get_remaining_capacity_for_liquid( item_self,  ret, true );
    ret.charges = std::min( charges, capa );
    if( item_self.get_contents().can_contain( ret ).success() ) {
        // This is easy. Just add 1 charge of the rain liquid to the container.
        item_self.put_in( ret, pocket_type::CONTAINER );
    } else {
        item *found_liq = item_self.get_contents().get_item_with( [&]( const item & liquid ) {
            return liquid.typeId() == itype_water;
        } );
        if( found_liq == nullptr ) {
            debugmsg( "Rainwater failed to add to container" );
            return;
        }
        // The container already has a liquid.
        item &liq = *found_liq;
        int added = std::min( charges, capa );
        if( capa > 0 ) {
            liq.charges += added;
        }
    }
}

double funnel_charges_per_turn( const double surface_area_mm2, const double rain_depth_mm_per_hour )
{
    // 1mm rain on 1m^2 == 1 liter water == 1000ml
    // 1 liter == 4 volume
    // 1 volume == 250ml: containers
    // 1 volume == 200ml: water
    // How many charges of water can we collect in a turn (usually <1.0)?
    if( rain_depth_mm_per_hour == 0.0 ) {
        return 0.0;
    }

    // Calculate once, because that part is expensive
    static const item water( itype_water, calendar::turn_zero );
    // 250ml
    static const double charge_ml = static_cast<double>( to_gram( water.weight() ) ) /
                                    water.charges;

    const double vol_mm3_per_hour = surface_area_mm2 * rain_depth_mm_per_hour;
    const double vol_mm3_per_turn = vol_mm3_per_hour / to_turns<int>( 1_hours );

    const double ml_to_mm3 = 1000;
    const double charges_per_turn = vol_mm3_per_turn / ( charge_ml * ml_to_mm3 );

    return charges_per_turn;
}

double trap::funnel_turns_per_charge( double rain_depth_mm_per_hour ) const
{
    // 1mm rain on 1m^2 == 1 liter water == 1000ml
    // 1 liter == 4 volume
    // 1 volume == 250ml: containers
    // 1 volume == 200ml: water
    // How many turns should it take for us to collect 1 charge of rainwater?
    // "..."
    if( rain_depth_mm_per_hour == 0.0 ) {
        return 0.0;
    }

    const double surface_area_mm2 = M_PI * ( funnel_radius_mm * funnel_radius_mm );
    const double charges_per_turn = funnel_charges_per_turn( surface_area_mm2, rain_depth_mm_per_hour );

    if( charges_per_turn > 0.0 ) {
        return 1.0 / charges_per_turn;
    }

    return 0.0;
}

/**
 * Main routine for filling funnels from weather effects.
 */
static void fill_funnels( map &here, double rain_depth_mm_per_hour, const trap &tr,
                          const map_simulation_regions *regions )
{
    const double turns_per_charge = tr.funnel_turns_per_charge( rain_depth_mm_per_hour );
    // Give each funnel on the map a chance to collect the rain.
    const std::vector<tripoint_bub_ms> &funnel_locs = ccb::domains::maps::trap_locations( here,  tr.loadid );
    for( const tripoint_bub_ms &loc : funnel_locs ) {
        if( regions && !regions->owns( here, project_to<coords::sm>( here.get_abs( loc ) ) ) ) {
            continue;
        }
        units::volume maxcontains = 0_ml;
        if( turns_per_charge > 0.0 && ccb::sim::random::ratio( here.world(),  1.0, turns_per_charge ) ) {
            // FIXME:
            //add_msg("%d mm/h %d tps %.4f: fill",int(calendar::turn),rain_depth_mm_per_hour,turns_per_charge);
            // This funnel has collected some rain! Put the rain in the largest
            // container here which is either empty or contains some water
            map_stack items = here.i_at( loc );
            auto container = items.end();
            for( auto candidate_container = items.begin(); candidate_container != items.end();
                 ++candidate_container ) {
                if( ccb::domains::items::is_funnel_container( *( candidate_container ),  maxcontains ) ) {
                    container = candidate_container;
                }
            }

            if( container != items.end() ) {
                ccb::domains::items::add_rain_to_container( *( container ),  1, calendar::now( here.world() ) );
                ccb::domains::items::set_age( *( container ),  0_turns, calendar::now( here.world() ) );
            }
        }
    }
}

/**
 * Fill funnels and makeshift funnels from weather effects.
 * @see fill_funnels
 */
static void fill_water_collectors( map &here, double mmPerHour,
                                   const map_simulation_regions *regions )
{
    for( const trap * const &e : trap::get_funnels() ) {
        fill_funnels( here, mmPerHour, *e, regions );
    }
}

/**
 * Main routine for wet effects caused by weather.
 * Drenching the player is applied after checks against worn and held items.
 *
 * The warmth of armor is considered when determining how much drench happens per tick.
 *
 * Note that this is not the only place where drenching can happen.
 * For example, moving or swimming into water tiles will also cause drenching.
 * @see fill_water_collectors
 * @see map::decay_fields_and_scent
 * @see player::drench
 */
void wet_character( Character &target, int amount )
{
    if( target.has_flag( json_flag_RAIN_IMMUNE ) ) {
        return;
    }

    item_location weapon = target.get_wielded_item();
    if( amount <= 0 || target.has_trait( trait_FEATHERS ) ||
        ( weapon && weapon->has_flag( json_flag_RAIN_PROTECT ) ) ||
        ( !ccb::sim::random::chance( target.world(),  50 ) &&
          target.worn_with_flag( json_flag_RAINPROOF ) ) ) {
        return;
    }
    // Coarse correction to get us back to previously intended soaking rate.
    if( !calendar::once_every( target.world(), 6_seconds ) ) {
        return;
    }
    std::map<bodypart_id, int> warmth_bp = target.inventory_state().worn.warmth( target );
    const int warmth_delay = warmth_bp[body_part_torso] * 0.8 +
                             warmth_bp[body_part_head] * 0.2;
    if( ccb::sim::random::range( target.world(),  0, 100 - amount + warmth_delay ) > 10 ) {
        // Thick clothing slows down (but doesn't cap) soaking
        return;
    }

    // Start drenching the upper half of the body
    body_part_set drenched_parts = target.get_drenching_body_parts( true, true, false );
    // When the head is 50% saturated begin drenching the legs as well
    if( target.get_part_wetness_percentage( target.get_root_body_part() ) >= 0.5f ) {
        drenched_parts = target.get_drenching_body_parts();
    }

    ccb::domains::character::drench( target,  amount, drenched_parts, false );
}

// STEP3-LEGACY-WRAPPER
void weather_sound( const translation &sound_message, std::string_view sound_effect )
{
    Character &player_character = g->runtime().player();
    const map &here = ( player_character.world() != nullptr &&
                        player_character.world()->active_map_context() != nullptr ) ?
                      player_character.world()->current_map() : g->runtime().current_map();
    if( !player_character.has_effect( effect_sleep ) && !player_character.is_deaf() ) {
        if( here.get_abs_sub().z() >= 0 ) {
            ccb::sim::messages::push( player_character.world(),  sound_message );
            if( !sound_effect.empty() ) {
                sfx::play_variant_sound( player_character.world(), "environment", sound_effect, 80,
                                         random_direction( player_character.world() ) );
            }
        } else if( ccb::sim::random::chance( player_character.world(),
                                             std::max( roll_remainder( player_character.world(),  2.0f * here.get_abs_sub().z() /
                                                     player_character.hearing_ability() ), 1 ) ) ) {
            ccb::sim::messages::push( player_character.world(),  sound_message );
            if( !sound_effect.empty() ) {
                sfx::play_variant_sound(
                    player_character.world(), "environment", sound_effect,
                    ( 80 * player_character.hearing_ability() ),
                    random_direction( player_character.world() ) );
            }
        }
    }
}

double precip_mm_per_hour( precip_class const p )
// Precipitation rate expressed as the rainfall equivalent if all
// the precipitation were rain (rather than snow).
{
    return
        p == precip_class::very_light ? 0.5 :
        p == precip_class::light ? 1.5 :
        p == precip_class::heavy ? 3   :
        0;
}

static void apply_rain_to_map( map &terrain, const weather_type_id &w,
                               const map_simulation_regions *regions )
{
    if( !w->rains || w->precip == precip_class::none ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = terrain.world();
    const weather_manager *const weather = wr != nullptr ? wr->weather() : nullptr;
    const double rain_depth = ( weather != nullptr &&
                                weather->climate_precipitation_mm_per_hour.has_value() ) ?
                              *weather->climate_precipitation_mm_per_hour :
                              precip_mm_per_hour( w->precip );
    fill_water_collectors( terrain, rain_depth, regions );
    const time_duration decay_time = w->precip == precip_class::very_light ? 5_turns :
                                     w->precip == precip_class::light ? 15_turns :
                                     w->precip == precip_class::heavy ? 45_turns : 60_turns;
    ccb::domains::maps::decay_fields_and_scent( terrain,  decay_time, regions );
}

static void apply_weather_to_player( map &terrain, const weather_type_id &w, Character &target )
{
    // Vertical precipitation is blocked by roofs, not walls.
    if( w->rains && w->precip != precip_class::none &&
        calendar::once_every( terrain.world(), 6_seconds ) &&
        !ccb::domains::maps::is_roofed( terrain,  target.pos_bub( terrain ) ) ) {
        const int wetness = w->precip == precip_class::very_light ? 5 :
                            w->precip == precip_class::light ? 30 :
                            w->precip == precip_class::heavy ? 60 : 0;
        wet_character( target, wetness );
    }
    apply_glare( w, target );
}

void Character::apply_weather_turn( map &here, const weather_type_id &w )
{
    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    if( rt != nullptr && rt->controls() != nullptr ?
        rt->controls()->controlled( *this ) : has_native_player_control() ) {
        apply_weather_to_player( here, w, *this );
    }
}

void handle_weather_effects( weather_manager &weather, const weather_type_id &w )
{
    ccb::sim::WorldRuntime *const wr = weather.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto &session = wr->multiplayer_session();
    if( session != nullptr && session->has_regions() ) {
        const map_simulation_regions regions = session->simulation_regions( here );
        session->visit_resident_maps( here, [&]( map & terrain ) {
            if( terrain.get_abs_sub().z() >= 0 ) {
                const swap_map context( terrain );
                apply_rain_to_map( terrain, w, &regions );
            }
        } );
        if( wr->creatures() != nullptr ) {
            for( Creature &actor : wr->creatures()->all_creatures() ) {
                map *const terrain = session->loaded_map_at( here, actor.pos_abs_sm() );
                if( !terrain || actor.posz() < 0 || actor.is_underwater() ) {
                    continue;
                }
                const swap_map context( *terrain );
                actor.apply_weather_turn( *terrain, w );
                ccb::domains::maps::maybe_apply_field_effect( *( terrain ),  w->passive_effect, actor );
            }
        }
        weather.lightning_active = false;
        return;
    }
    apply_rain_to_map( here, w, nullptr );
    if( wr->primary_character() != nullptr ) {
        apply_weather_to_player( here, w, wr->player() );
    }
    if( wr->creatures() != nullptr ) {
        for( Creature &c : wr->creatures()->all_creatures() ) {
            ccb::domains::maps::maybe_apply_field_effect( here,  w->passive_effect, c );
        }
    }

    weather.lightning_active = false;
}

std::string to_string( const weekdays &d )
{
    static const std::array<std::string, 7> weekday_names = {{
            translate_marker( "Sunday" ), translate_marker( "Monday" ),
            translate_marker( "Tuesday" ), translate_marker( "Wednesday" ),
            translate_marker( "Thursday" ), translate_marker( "Friday" ),
            translate_marker( "Saturday" )
        }
    };
    static_assert( static_cast<int>( weekdays::SUNDAY ) == 0,
                   "weekday_names array is out of sync with weekdays enumeration values" );
    return _( weekday_names[ static_cast<int>( d ) ] );
}

static std::string print_time_just_hour( const time_point &p )
{
    const int hour = to_hours<int>( time_past_midnight( p ) );
    int hour_param = hour % 12;
    if( hour_param == 0 ) {
        hour_param = 12;
    }
    return string_format( hour < 12 ? _( "%d AM" ) : _( "%d PM" ), hour_param );
}

// Script from Wikipedia:
// Current time
// The current time is hour/minute Eastern Standard Time
// Local conditions
// At 8 AM in Falls City, it was sunny. The temperature was 60 degrees, the dewpoint 59,
// and the relative humidity 97%. The wind was west at 6 miles (9.7 km) an hour.
// The pressure was 30.00 inches (762 mm) and steady.
// Regional conditions
// Across eastern Nebraska, southwest Iowa, and northwest Missouri, skies ranged from
// sunny to mostly sunny. It was 60 at Beatrice, 59 at Lincoln, 59 at Nebraska City, 57 at Omaha,
// 59 at Red Oak, and 62 at St. Joseph."
// Forecast
// TODAY...MOSTLY SUNNY. HIGHS IN THE LOWER 60S. NORTHEAST WINDS 5 TO 10 MPH WITH GUSTS UP TO 25 MPH.
// TONIGHT...MOSTLY CLEAR. LOWS IN THE UPPER 30S. NORTHEAST WINDS 5 TO 10 MPH.
// MONDAY...MOSTLY SUNNY. HIGHS IN THE LOWER 60S. NORTHEAST WINDS 10 TO 15 MPH.
// MONDAY NIGHT...PARTLY CLOUDY. LOWS AROUND 40. NORTHEAST WINDS 5 TO 10 MPH.

// 0% - No mention of precipitation
// 10% - No mention of precipitation, or isolated/slight chance
// 20% - Isolated/slight chance
// 30% - (Widely) scattered/chance
// 40% or 50% - Scattered/chance
// 60% or 70% - Numerous/likely
// 80%, 90% or 100% - No additional modifiers (i.e. "showers and thunderstorms")
/**
 * Generate textual weather forecast for the specified radio tower.
 */
std::string weather_forecast( weather_manager &weather, const point_abs_sm &abs_sm_pos )
{
    std::string weather_report;
    // Local conditions
    ccb::sim::WorldRuntime *const wr = weather.world();
    const city_reference cref = ( wr != nullptr && wr->overmaps() != nullptr ) ?
                                wr->overmaps()->closest_city( tripoint_abs_sm( abs_sm_pos, 0 ) ) :
                                city_reference();
    const std::string city_name = cref ? cref.city->name : std::string( _( "middle of nowhere" ) );
    // Current time
    weather_report += string_format(
                          //~ %1$s: time of day, %2$s: hour of day, %3$s: city name, %4$s: weather name, %5$s: temperature value
                          _( "The current time is %1$s Eastern Standard Time.  At %2$s in %3$s, it was %4$s.  The temperature was %5$s. " ),
                          to_string_time_of_day( calendar::now( weather.world() ) ),
                          print_time_just_hour( calendar::now( weather.world() ) ),
                          city_name,
                          weather.weather_id->name, print_temperature( weather.temperature )
                      );

    //weather_report += ", the dewpoint ???, and the relative humidity ???.  ";
    //weather_report += "The wind was <direction> at ? mi/km an hour.  ";
    //weather_report += "The pressure was ??? in/mm and steady/rising/falling.";

    // Regional conditions (simulated by choosing a random range containing the current conditions).
    // Adjusted for weather volatility based on how many weather changes are coming up.
    //weather_report += "Across <region>, skies ranged from <cloudiest> to <clearest>.  ";
    // TODO: Add fake reports for nearby cities

    // TODO: weather forecast
    // forecasting periods are divided into 12-hour periods, day (6-18) and night (19-5)
    // Accumulate percentages for each period of various weather statistics, and report that
    // (with fuzz) as the weather chances.
    // int weather_proportions[NUM_WEATHER_TYPES] = {0};
    units::temperature high = 0_K;
    units::temperature low = 1000_K;
    const tripoint_abs_ms abs_ms_pos( project_to<coords::ms>( abs_sm_pos ), 0 );
    w_point weatherPoint = *weather.weather_precise;
    // TODO: wind direction and speed
    const time_point last_hour = calendar::now( weather.world() ) - ( calendar::now(
                                     weather.world() ) - calendar::turn_zero ) %
                                 1_hours;
    const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
    for( int d = 0; d < 6; d++ ) {
        weather_type_id forecast = WEATHER_NULL;
        const weather_generator wgen = weather.get_cur_weather_gen();
        for( time_point i = last_hour + d * 12_hours; i < last_hour + ( d + 1 ) * 12_hours; i += 1_hours ) {
            w_point w = wgen.sample_weather( abs_ms_pos, i, seed );
            *weather.weather_precise = w;
            forecast = std::max( forecast, wgen.get_weather_conditions( w ) );
            high = std::max( high, w.temperature );
            low = std::min( low, w.temperature );
        }
        std::string day;
        bool started_at_night;
        const time_point c = last_hour + 12_hours * d;
        if( d == 0 && is_night( c ) ) {
            day = _( "Tonight" );
            started_at_night = true;
        } else {
            day = _( "Today" );
            started_at_night = false;
        }
        if( d > 0 && static_cast<int>( started_at_night ) != d % 2 ) {
            day = string_format( pgettext( "Mon Night", "%s Night" ), to_string( day_of_week( c ) ) );
        } else {
            day = to_string( day_of_week( c ) );
        }
        weather_report += string_format(
                              _( "%s… %s. Highs of %s. Lows of %s. " ),
                              day, forecast->name,
                              print_temperature( high ),
                              print_temperature( low )
                          );
    }
    *weather.weather_precise = weatherPoint;
    return weather_report;
}

/**
 * Print temperature (and convert to Celsius if Celsius display is enabled.)
 */
std::string print_temperature( units::temperature temperature, int decimals )
{
    const auto text = [&]( const double value ) {
        return string_format( "%.*f", decimals, value );
    };

    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    if( options_manager::get_option<std::string>( opts, "USE_CELSIUS" ) == "celsius" ) {
        return string_format( pgettext( "temperature in Celsius", "%sC" ),
                              text( units::to_celsius( temperature ) ) );
    } else if( options_manager::get_option<std::string>( opts, "USE_CELSIUS" ) == "kelvin" ) {
        return string_format( pgettext( "temperature in Kelvin", "%sK" ),
                              text( units::to_kelvin( temperature ) ) );
    } else {
        return string_format( pgettext( "temperature in Fahrenheit", "%sF" ),
                              text( units::to_fahrenheit( temperature ) ) );
    }
}

/**
 * Print relative humidity (no conversions.)
 */
std::string print_humidity( double humidity, int decimals )
{
    const std::string ret = string_format( "%.*f", decimals, humidity );
    return string_format( pgettext( "humidity in percent", "%s%%" ), ret );
}

/**
 * Print pressure (no conversions.)
 */
std::string print_pressure( double pressure, int decimals )
{
    const std::string ret = string_format( "%.*f", decimals, pressure / 10 );
    return string_format( pgettext( "air pressure in kPa", "%s kPa" ), ret );
}

units::temperature_delta get_local_windchill( units::temperature temperature, double humidity,
        double wind_mph )
{
    double windchill_k = 0;

    const double temperature_c = units::to_celsius( temperature );

    if( temperature_c < 10 ) {
        /// Model 1, cold wind chill (only valid for temps below 50F/10C)
        /// Is also used as a standard in North America.

        if( wind_mph < 3 ) {
            // This model fails when wind is less than 3 mph
            return units::from_kelvin_delta( 0 );
        }

        // Temperature is removed at the end, because get_local_windchill is meant to calculate the difference.
        // Source : http://en.wikipedia.org/wiki/Wind_chill#North_American_and_United_Kingdom_wind_chill_index
        double wind_km_per_h = wind_mph * 0.44704 * 3.6;
        windchill_k = 13.12 + 0.6215 * temperature_c - 11.37 * std::pow( wind_km_per_h,
            0.16 ) + 0.3965 * temperature_c * std::pow( wind_km_per_h, 0.16 ) - temperature_c;
    } else {
        /// Model 2, warm wind chill

        // Source : http://en.wikipedia.org/wiki/Wind_chill#Australian_Apparent_Temperature
        // Convert to meters per second.

        // Cap the vapor pressure term to 50C of extra heat, as this term
        // otherwise grows logistically to an asymptotic value of about 2e7
        // for large values of temperature. This is presumably due to the
        // model being designed for reasonable ambient temperature values,
        // rather than extremely high ones.
        double wind_meters_per_sec = wind_mph * 0.44704;
        windchill_k = 0.33 * std::min<float>( 150.00, humidity / 100.00 * 6.105 *
                                              std::exp( 17.27 * temperature_c / ( 237.70 + temperature_c ) ) ) - 0.70 *
                      wind_meters_per_sec - 4.00;
    }

    return units::from_kelvin_delta( windchill_k );
}

nc_color get_wind_color( double windpower )
{
    nc_color windcolor;
    if( windpower < 3 ) {
        windcolor = c_dark_gray;
    } else if( windpower < 12 ) {
        windcolor = c_light_gray;
    } else if( windpower < 24 ) {
        windcolor = c_blue;
    } else if( windpower < 38 ) {
        windcolor = c_light_blue;
    } else if( windpower < 54 ) {
        windcolor = c_cyan;
    } else if( windpower < 72 ) {
        windcolor = c_light_cyan;
    } else {
        windcolor = c_white;
    }
    return windcolor;
}

std::string get_shortdirstring( int angle )
{
    std::string dirstring;
    int dirangle = angle;
    if( dirangle <= 23 || dirangle > 338 ) {
        dirstring = _( "N" );
    } else if( dirangle <= 68 ) {
        dirstring = _( "NE" );
    } else if( dirangle <= 113 ) {
        dirstring = _( "E" );
    } else if( dirangle <= 158 ) {
        dirstring = _( "SE" );
    } else if( dirangle <= 203 ) {
        dirstring = _( "S" );
    } else if( dirangle <= 248 ) {
        dirstring = _( "SW" );
    } else if( dirangle <= 293 ) {
        dirstring = _( "W" );
    } else {
        dirstring = _( "NW" );
    }
    return dirstring;
}

std::string get_dirstring( int angle )
{
    // Convert angle to cardinal directions
    std::string dirstring;
    int dirangle = angle;
    if( dirangle <= 23 || dirangle > 338 ) {
        dirstring = _( "North" );
    } else if( dirangle <= 68 ) {
        dirstring = _( "North-East" );
    } else if( dirangle <= 113 ) {
        dirstring = _( "East" );
    } else if( dirangle <= 158 ) {
        dirstring = _( "South-East" );
    } else if( dirangle <= 203 ) {
        dirstring = _( "South" );
    } else if( dirangle <= 248 ) {
        dirstring = _( "South-West" );
    } else if( dirangle <= 293 ) {
        dirstring = _( "West" );
    } else {
        dirstring = _( "North-West" );
    }
    return dirstring;
}

std::string get_wind_arrow( int dirangle )
{
    std::string wind_arrow;
    if( dirangle < 0 || dirangle >= 360 ) {
        wind_arrow.clear();
    } else if( dirangle <= 23 || dirangle > 338 ) {
        wind_arrow = "\u21D3";
    } else if( dirangle <= 68 ) {
        wind_arrow = "\u21D9";
    } else if( dirangle <= 113 ) {
        wind_arrow = "\u21D0";
    } else if( dirangle <= 158 ) {
        wind_arrow = "\u21D6";
    } else if( dirangle <= 203 ) {
        wind_arrow = "\u21D1";
    } else if( dirangle <= 248 ) {
        wind_arrow = "\u21D7";
    } else if( dirangle <= 293 ) {
        wind_arrow = "\u21D2";
    } else {
        wind_arrow = "\u21D8";
    }
    return wind_arrow;
}

int get_local_humidity( double humidity, const weather_type_id &weather, bool sheltered )
{
    int tmphumidity = humidity;
    if( sheltered ) {
        // Norm for a house?
        tmphumidity = humidity * ( 100 - humidity ) / 100 + humidity;
    } else if( weather->rains &&
               weather->precip >= precip_class::light ) {
        tmphumidity = 100;
    }

    return tmphumidity;
}

// WAVE2-CROSS-SHARD
int get_local_windpower( int windpower, const oter_id &omter, const tripoint_abs_ms &location,
                         const int &winddirection, bool sheltered )
{
    return local_windpower_on_map( &g->runtime().current_map(), windpower, omter, location,
                                   winddirection, sheltered );
}

// WAVE2-CROSS-SHARD
bool is_wind_blocker( const tripoint_bub_ms &location )
{
    return g->runtime().current_map().has_flag( ter_furn_flag::TFLAG_BLOCK_WIND, location );
}

// Description of Wind Speed - https://en.wikipedia.org/wiki/Beaufort_scale
std::string get_wind_desc( double windpower )
{
    std::string winddesc;
    if( windpower < 1 ) {
        winddesc = _( "Calm" );
    } else if( windpower <= 3 ) {
        winddesc = _( "Light Air" );
    } else if( windpower <= 7 ) {
        winddesc = _( "Light Breeze" );
    } else if( windpower <= 12 ) {
        winddesc = _( "Gentle Breeze" );
    } else if( windpower <= 18 ) {
        winddesc = _( "Moderate Breeze" );
    } else if( windpower <= 24 ) {
        winddesc = _( "Fresh Breeze" );
    } else if( windpower <= 31 ) {
        winddesc = _( "Strong Breeze" );
    } else if( windpower <= 38 ) {
        winddesc = _( "Moderate Gale" );
    } else if( windpower <= 46 ) {
        winddesc = _( "Gale" );
    } else if( windpower <= 54 ) {
        winddesc = _( "Strong Gale" );
    } else if( windpower <= 63 ) {
        winddesc = _( "Whole Gale" );
    } else if( windpower <= 72 ) {
        winddesc = _( "Violent Storm" );
    } else if( windpower > 72 ) {
        // Anything above Whole Gale is very unlikely to happen and has no additional effects.
        winddesc = _( "Hurricane" );
    }
    return winddesc;
}

rl_vec2d convert_wind_to_coord( const int angle )
{
    static const std::array<std::pair<int, rl_vec2d>, 9> outputs = {{
            { 330, rl_vec2d( 0, -1 ) },
            { 301, rl_vec2d( -1, -1 ) },
            { 240, rl_vec2d( -1, 0 ) },
            { 211, rl_vec2d( -1, 1 ) },
            { 150, rl_vec2d( 0, 1 ) },
            { 121, rl_vec2d( 1, 1 ) },
            { 60, rl_vec2d( 1, 0 ) },
            { 31, rl_vec2d( 1, -1 ) },
            { 0, rl_vec2d( 0, -1 ) }
        }
    };
    for( const std::pair<int, rl_vec2d> &val : outputs ) {
        if( angle >= val.first ) {
            return val.second;
        }
    }
    return rl_vec2d( 0, 0 );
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
                       to_string( pair.first ), print_temperature( pair.second, 2 ) );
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
    last_weather_turn.reset();
    indoor_reference_time.reset();
    regional_climate::set_calendar_location( std::nullopt );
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
    if( north_america::active() ) {
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            const auto solar_location = north_america::location( wr->player().pos_abs().xy() );
            calendar::set_location( solar_location.latitude, solar_location.longitude );
        }
    } else if( wr != nullptr && wr->sim_world() != nullptr && wr->sim_world()->north_america_world ) {
        const options_manager *const opts = wr->options() != nullptr ? wr->options() :
                                            DynamicDataLoader::get_instance().options();
        calendar::set_location( options_manager::get_option<float>( opts, "LATITUDE" ),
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
        regional_climate::set_calendar_location( weather_gen.climate_location(
                    player_character.pos_abs() ) );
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
            weather_id = weather_gen.get_weather_conditions( w );
            const auto rate = regional_precipitation_rate( weather_id, w );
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
        if( uistate.distraction_weather_change &&
            weather_changed && weather_id->dangerous &&
            here.get_abs_sub().z() >= 0 && here.is_outside( player_character.pos_bub() )
            && !player_character.has_activity( ACT_WAIT_WEATHER ) ) {
            ccb::domains::game::cancel_activity_or_ignore_query( *wr, distraction_type::weather_change,
                    string_format( _( "The weather changed to %s!" ), weather_id->name ) );
        }

        if( weather_id->sight_penalty != old_weather->sight_penalty &&
            wr->multiplayer_session() != nullptr ) {
            wr->multiplayer_session()->visit_resident_maps( here, []( map & terrain ) {
                for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                    terrain.set_transparency_cache_dirty( z );
                    terrain.set_seen_cache_dirty( z );
                }
            } );
        }
        if( old_weather != WEATHER_NULL ) {
            if( weather_changed ) {
                cata::lua_platform::dispatch_native_hook(
                "on_weather_changed", {
                    { "before", old_weather.str() },
                    { "after", weather_id.str() }
                } );
            }
            cata::lua_platform::dispatch_native_hook(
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
    const auto climate = generator.climate_at( position );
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
            false, &climate );
        const weather_type_id type = forced != WEATHER_NULL ? forced :
                                     generator.get_weather_conditions( sample );
        const auto climate_rate = forced == WEATHER_NULL ? regional_precipitation_rate( type, sample ) :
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
        temp_mod = get_heat_radiation( location );
        temp_mod += get_convection_temperature( location );
        temp_mod += ccb::domains::maps::get_temperature_mod( here,  location );
        if( location.z() >= 0 || !north_america::active() ) {
            temp_mod += weather_id->temperature_modifier;
        }

        temp += temp_mod;
    }

    temperature_cache.emplace( location, temp );
    return temp;
}

units::temperature weather_manager::get_area_temperature( const tripoint_abs_omt &location ) const
{
    if( location.z() >= 0 ) {
        return temperature;
    }
    const weather_generator &generator = get_cur_weather_gen();
    if( !north_america::active() ) {
        return units::from_celsius( generator.base_temperature );
    }
    auto entry = ground_temperature_cache.find( location );
    if( entry == ground_temperature_cache.end() ) {
        ccb::sim::WorldRuntime *const wr = world();
        const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
        entry = ground_temperature_cache.emplace( location, generator.get_ground_temperature(
                    project_to<coords::ms>( location ), calendar::now( wr ), seed ) ).first;
    }
    return entry->second;
}

void weather_manager::clear_temp_cache()
{
    temperature_cache.clear();
    ground_temperature_cache.clear();
}

///@}
