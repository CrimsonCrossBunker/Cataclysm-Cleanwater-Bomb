#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_split_internal.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/systems/color.h"
#include "domains/character/pimpl.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather_type.h"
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
#include "domains/character/body_part_set.h"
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
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map_simulation_regions.h"
#include "sim/world/world_session_hooks.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/worldgen/north_america.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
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
#include "domains/systems/value_ptr.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const efftype_id effect_glare( "glare" );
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
    season_type season = season_of_year( player_character.world(), now );
    if( season == WINTER &&
        incident_sun_irradiance( player_character.world(), w, now ) > irradiance::moderate ) {
        // Winter snow glare happens at lower irradiance
        effect = &effect_snow_glare;
        dur = player_character.has_effect( *effect ) ? 10_turns : 20_turns;
    } else if( incident_sun_irradiance( player_character.world(), w, now ) > irradiance::high ) {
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


////// food vs weather

float incident_sunlight( const ccb::sim::WorldRuntime *const world,
                         const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f,
                            sun_light_at( world, t ) * wtype->light_multiplier + wtype->light_modifier );
}

float incident_sunlight( const ccb::sim::WorldRuntime &world,
                         const weather_type_id &wtype, const time_point &t )
{
    return incident_sunlight( &world, wtype, t );
}

float incident_moonlight( const ccb::sim::WorldRuntime *const world,
                          const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f, moon_light_at( world, t ) * wtype->light_multiplier +
                            wtype->light_modifier );
}

float incident_moonlight( const ccb::sim::WorldRuntime &world,
                          const weather_type_id &wtype, const time_point &t )
{
    return incident_moonlight( &world, wtype, t );
}

float incident_sun_irradiance( const ccb::sim::WorldRuntime *const world,
                               const weather_type_id &wtype, const time_point &t )
{
    return std::max<float>( 0.0f, sun_irradiance( world, t ) * wtype->sun_multiplier );
}

float incident_sun_irradiance( const ccb::sim::WorldRuntime &world,
                               const weather_type_id &wtype, const time_point &t )
{
    return incident_sun_irradiance( &world, wtype, t );
}

static void proc_weather_sum( const ccb::sim::WorldRuntime *const world,
                              const weather_type_id &wtype, weather_sum &data,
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
    const float tick_sunlight = incident_sunlight( world, wtype, t );
    data.sunlight += tick_sunlight * to_turns<int>( tick_size );
    const float tick_irradiance = incident_sun_irradiance( world, wtype, t );
    data.radiant_exposure += tick_irradiance * to_seconds<int>( tick_size );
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
    return wgen.get_weather_conditions( wr, location, t, seed );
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
            const w_point sample = generator.sample_weather( location, t, seed, true, nullptr, wr );
            wtype = generator.get_weather_conditions( wr, sample );
            climate_rate = weather_detail::regional_precipitation_rate( wtype, sample );
        }
        proc_weather_sum( wr, wtype, data, t, tick_size, climate_rate );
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
    const ccb::sim::session::IMpSessionHooks *const hooks = wr->mp_hooks();
    if( hooks != nullptr && hooks->has_regions( *wr ) ) {
        hooks->with_simulation_regions( *wr, here, [&]( const map_simulation_regions *const regions ) {
            hooks->visit_resident_maps( *wr, here, [&]( map &terrain ) {
                if( terrain.get_abs_sub().z() >= 0 ) {
                    const swap_map context( terrain );
                    apply_rain_to_map( terrain, w, regions );
                }
            } );
            if( wr->creatures() != nullptr ) {
                for( Creature &actor : wr->creatures()->all_creatures() ) {
                    const tripoint_abs_sm actor_sm = actor.pos_abs_sm();
                    map *const terrain = hooks->loaded_map_at_sm(
                                             *wr, here,
                                             ccb::protocol::world_coord{ actor_sm.x(), actor_sm.y(), actor_sm.z() } );
                    if( !terrain || actor.posz() < 0 || actor.is_underwater() ) {
                        continue;
                    }
                    const swap_map context( *terrain );
                    actor.apply_weather_turn( *terrain, w );
                    ccb::domains::maps::maybe_apply_field_effect( *( terrain ),  w->passive_effect, actor );
                }
            }
        } );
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

int get_local_windpower( const map *here, int windpower, const oter_id &omter,
                         const tripoint_abs_ms &location, const int &winddirection,
                         bool sheltered )
{
    return local_windpower_on_map( here, windpower, omter, location, winddirection, sheltered );
}
