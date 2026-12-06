#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_body_split_internal.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_blisters( "blisters" );
static const efftype_id effect_cold( "cold" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_frostbite( "frostbite" );
static const efftype_id effect_frostbite_recovery( "frostbite_recovery" );
static const efftype_id effect_hot( "hot" );
static const efftype_id effect_hot_speed( "hot_speed" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const json_character_flag json_flag_BARKY( "BARKY" );
static const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
static const json_character_flag json_flag_HEATSINK( "HEATSINK" );
static const json_character_flag json_flag_HEAT_IMMUNE( "HEAT_IMMUNE" );
static const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );
static const json_character_flag json_flag_LIMB_LOWER( "LIMB_LOWER" );
static const morale_type morale_comfy( "morale_comfy" );
static const morale_type morale_pyromania_nearfire( "morale_pyromania_nearfire" );
static const morale_type morale_pyromania_nofire( "morale_pyromania_nofire" );
static const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
static const trait_id trait_PYROMANIA( "PYROMANIA" );

/* Here lies the intended effects of body temperature

Assumption 1 : a naked person is comfortable at 19C/66.2F (31C/87.8F at rest).
Assumption 2 : a "lightly clothed" person is comfortable at 13C/55.4F (25C/77F at rest).
Assumption 3 : the player is always running, thus generating more heat.
Assumption 4 : frostbite cannot happen above 0C temperature.*
* In the current model, a naked person can get frostbite at 1C. This isn't true, but it's a compromise with using nice whole numbers.

Here is a list of warmth values and the corresponding temperatures in which the player is comfortable, and in which the player is very cold.

Warmth  Temperature (Comfortable)    Temperature (Very cold)    Notes
  0       19C /  66.2F               -11C /  12.2F               * Naked
 10       13C /  55.4F               -17C /   1.4F               * Lightly clothed
 20        7C /  44.6F               -23C /  -9.4F
 30        1C /  33.8F               -29C / -20.2F
 40       -5C /  23.0F               -35C / -31.0F
 50      -11C /  12.2F               -41C / -41.8F
 60      -17C /   1.4F               -47C / -52.6F
 70      -23C /  -9.4F               -53C / -63.4F
 80      -29C / -20.2F               -59C / -74.2F
 90      -35C / -31.0F               -65C / -85.0F
100      -41C / -41.8F               -71C / -95.8F

WIND POWER
Except for the last entry, pressures are sort of made up...

Breeze : 5mph (1015 hPa)
Strong Breeze : 20 mph (1000 hPa)
Moderate Gale : 30 mph (990 hPa)
Storm : 50 mph (970 hPa)
Hurricane : 100 mph (920 hPa)
HURRICANE : 185 mph (880 hPa) [Ref: Hurricane Wilma]
*/

namespace
{

struct bodytemp_context {
    map *here = nullptr;
    units::temperature player_local_temp = 0_C;
    int windpower = 0;
    bool has_bark = false;
    bool has_sleep_state = false;
    bool heat_immune = false;
    bool has_heatsink = false;
    bool has_common_cold = false;
    int climate_control_heat = 0;
    int climate_control_chill = 0;
    furn_id furn_at_pos;
    std::optional<vpart_reference> boardable;
    units::temperature ambient_norm = 0_C;
    units::temperature_delta hunger_warmth = 0_C_delta;
    units::temperature_delta metabolism_warmth = 0_C_delta;
    units::temperature_delta sleepiness_warmth = 0_C_delta;
    units::temperature_delta sunlight_warmth = 0_C_delta;
    int best_fire = 0;
    units::temperature_delta lying_warmth = 0_C_delta;
    units::temperature water_temperature = 0_C;
    units::temperature_delta mutation_heat_low = 0_C_delta;
    units::temperature_delta mutation_heat_bonus = 0_C_delta;
    units::temperature_delta h_radiation = 0_C_delta;
    int radiation_blister_count = 0;
    units::temperature_delta bmi_heat_bonus = 0_C_delta;
    std::map<bodypart_id, int> warmth_per_bp;
    std::map<bodypart_id, int> bonus_warmth_per_bp;
    std::map<bodypart_id, int> wind_res_per_bp;
    std::map<bodypart_id, int> fire_armor_per_bp;
    int local_humidity = 0;
};

bodytemp_context build_bodytemp_context( Character &char_self )
{
    bodytemp_context ctx;
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr &&
                 wr->active_map_context() != nullptr && wr->overmaps() != nullptr );
    weather_manager &weather_man = *wr->weather();
    ctx.player_local_temp = weather_man.get_temperature( char_self.pos_bub() );
    const w_point weather = *weather_man.weather_precise;
    int vehwindspeed = 0;
    ctx.here = &wr->current_map();
    const optional_vpart_position vp = ccb::domains::maps::veh_at( *ctx.here, char_self.pos_bub() );
    if( vp ) {
        vehwindspeed = std::abs( vp->vehicle().velocity / 100 ); // vehicle velocity in mph
    }
    overmapbuffer &omb = *wr->overmaps();
    const oter_id &cur_om_ter = omb.ter( char_self.pos_abs_omt() );
    const bool sheltered = ccb::domains::game::is_sheltered( *wr, ctx.here, char_self.pos_bub() );
    ctx.windpower = get_local_windpower( ctx.here, weather_man.windspeed + vehwindspeed, cur_om_ter,
                                         char_self.pos_abs(), weather_man.winddirection, sheltered );
    ctx.has_bark = char_self.has_flag( json_flag_BARKY );
    const bool has_sleep = char_self.has_effect( effect_sleep );
    ctx.has_sleep_state = has_sleep || char_self.in_sleep_state();
    ctx.heat_immune = char_self.has_flag( json_flag_HEAT_IMMUNE );
    ctx.has_heatsink = char_self.has_flag( json_flag_HEATSINK ) || ctx.heat_immune;
    ctx.has_common_cold = char_self.has_effect( effect_common_cold );
    const std::pair<int, int> climate_control = char_self.climate_control_strength();
    ctx.climate_control_heat = climate_control.first;
    ctx.climate_control_chill = climate_control.second;
    const bool use_floor_warmth = ccb::domains::character::can_use_floor_warmth( char_self );
    ctx.furn_at_pos = ccb::domains::maps::furn( *ctx.here, char_self.pos_bub() );
    ctx.boardable = vp.part_with_feature( "BOARDABLE", true );
    ctx.ambient_norm = has_sleep ? 31_C : 19_C;

    const float met_rate = ccb::domains::character::metabolic_rate( char_self );
    ctx.hunger_warmth = 4_C_delta * std::min( met_rate, 1.0f ) - 4_C_delta;
    ctx.metabolism_warmth = std::max( 0.0f, met_rate - 1.0f ) * 2_C_delta;
    const float scaled_sleepiness = clamp( char_self.get_sleepiness(), 0,
                                           900 ) / static_cast<float>( sleepiness_levels::EXHAUSTED );
    ctx.sleepiness_warmth = has_sleep ? 0_C_delta : -1.725_C_delta * scaled_sleepiness;

    const time_point now = calendar::now( char_self.world() );
    const float scaled_sun_irradiance = incident_sun_irradiance( char_self.world(),
                                        weather_man.weather_id, now ) / max_sun_irradiance();
    ctx.sunlight_warmth = !sheltered ? 3_C_delta * scaled_sun_irradiance : 0_C_delta;
    ctx.best_fire = char_self.world() != nullptr ?
                    get_best_fire( *char_self.world(), char_self.pos_bub() ) : 0;
    ctx.lying_warmth = use_floor_warmth ?
                       ccb::domains::character::floor_warmth( char_self, char_self.pos_bub() ) : 0_C_delta;
    ctx.water_temperature = weather_man.get_cur_weather_gen().get_water_temperature( char_self.world(),
                            now );

    ctx.mutation_heat_low = ccb::domains::character::bodytemp_modifier_traits( char_self, true );
    const units::temperature_delta mutation_heat_high =
        ccb::domains::character::bodytemp_modifier_traits( char_self, false );
    ctx.mutation_heat_bonus = mutation_heat_high - ctx.mutation_heat_low;

    ctx.h_radiation = char_self.world() != nullptr ?
                      get_heat_radiation( *char_self.world(), char_self.pos_bub() ) : 0_C_delta;
    ctx.radiation_blister_count = ctx.h_radiation > 44_C_delta ? static_cast<int>( std::sqrt(
                                      units::to_fahrenheit_delta( ctx.h_radiation - 44_C_delta ) ) ) : 0;
    ctx.bmi_heat_bonus = 0.1_C_delta * std::sqrt( std::max( 0.0f,
                         ( char_self.get_bmi_fat() - 8.0f ) ) );
    ctx.warmth_per_bp = char_self.inventory_state().worn.warmth( char_self );
    ctx.bonus_warmth_per_bp = ccb::domains::character::bonus_item_warmth( char_self );
    ctx.wind_res_per_bp = ccb::domains::character::get_wind_resistance( char_self );
    ctx.local_humidity = get_local_humidity( weather.humidity, weather_man.weather_id, sheltered );
    return ctx;
}

void apply_part_ambient_and_heat( Character &char_self, const bodypart_id &bp,
                                  bodytemp_context &ctx,
                                  const units::temperature_delta &clothing_warmth_adjustment,
                                  int &bp_windpower, units::temperature_delta &windchill )
{
    bp_windpower = static_cast<int>( static_cast<float>( ctx.windpower ) *
                                     ( 1 - ctx.wind_res_per_bp[bp] / 100.0 ) );
    windchill = get_local_windchill( ctx.player_local_temp, ctx.local_humidity, bp_windpower );

    static const auto is_lower = []( const bodypart_id & part ) {
        return part->has_flag( json_flag_LIMB_LOWER );
    };

    const units::temperature_delta bp_temp_min = bp->temp_min;
    units::temperature_delta adjusted_temp = ctx.player_local_temp - ctx.ambient_norm;
    if( ccb::domains::maps::has_flag_ter( *ctx.here, ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ||
        ( ccb::domains::maps::has_flag_ter( *ctx.here, ter_furn_flag::TFLAG_SHALLOW_WATER, char_self.pos_bub() ) &&
          is_lower( bp ) ) ) {
        adjusted_temp = ctx.water_temperature - ctx.ambient_norm;
        windchill = 0_C_delta;
    }

    adjusted_temp /= 5.0;
    const units::temperature_delta bugged_windchill = units::from_celsius_delta(
            units::to_fahrenheit_delta( windchill ) * 100.0 / 500.0 );

    const units::temperature temp = BODYTEMP_NORM + adjusted_temp + clothing_warmth_adjustment +
                                    bp_temp_min + bugged_windchill;
    char_self.set_part_temp_conv( bp, temp );
    char_self.mod_part_temp_conv( bp, ctx.hunger_warmth );
    char_self.mod_part_temp_conv( bp, ctx.sleepiness_warmth );
    char_self.mod_part_temp_conv( bp, ctx.mutation_heat_low );
    char_self.mod_part_temp_conv( bp, ctx.bmi_heat_bonus );

    int blister_count = ctx.has_bark ? -5 : 0;
    if( char_self.get_part_frostbite_timer( bp ) > 0 ) {
        char_self.mod_part_frostbite_timer( bp, -std::max( 5.0f,
                                            units::to_fahrenheit_delta( ctx.h_radiation ) ) );
    }
    blister_count += ctx.radiation_blister_count;

    const bool pyromania = char_self.has_trait( trait_PYROMANIA );
    if( ctx.has_heatsink ) {
        blister_count -= 20;
    }
    if( ctx.fire_armor_per_bp.empty() && blister_count > 0 ) {
        ctx.fire_armor_per_bp = ccb::domains::character::get_all_armor_type( char_self, damage_heat );
    }
    if( blister_count - ctx.fire_armor_per_bp[bp] > 0 ) {
        char_self.add_effect( effect_blisters, 1_turns, bp );
        if( pyromania ) {
            char_self.add_morale( morale_pyromania_nearfire, 10, 10, 1_hours, 30_minutes );
            char_self.rem_morale( morale_pyromania_nofire );
        }
    } else if( pyromania && ctx.best_fire >= 1 ) {
        char_self.add_morale( morale_pyromania_nearfire, 5, 5, 30_minutes, 15_minutes );
        char_self.rem_morale( morale_pyromania_nofire );
    }

    char_self.mod_part_temp_conv( bp, ctx.sunlight_warmth );
    if( bp == body_part_head && char_self.has_effect( effect_flu ) ) {
        char_self.mod_part_temp_conv( bp, 3_C_delta );
    }
    if( ctx.has_common_cold ) {
        char_self.mod_part_temp_conv( bp, -1.5_C_delta );
    }

    ccb::domains::character::temp_equalizer( char_self, bp, bp->connected_to );
    ccb::domains::character::temp_equalizer( char_self, bp, bp->main_part );

    if( ctx.climate_control_heat || ctx.climate_control_chill ) {
        char_self.set_part_temp_conv( bp,
                                      ccb::domains::character::temp_corrected_by_climate_control( char_self,
                                              char_self.get_part_temp_conv( bp ),
                                              ctx.climate_control_heat, ctx.climate_control_chill ) );
    }
}

void apply_part_bonus_warmth_and_converge( Character &char_self, const bodypart_id &bp,
        const bodytemp_context &ctx,
        const units::temperature_delta &clothing_warmth_adjusted_bonus,
        units::temperature &temp_before )
{
    units::temperature_delta bonus_fire_warmth = 0_C_delta;
    if( !ctx.has_sleep_state && ctx.best_fire > 0 ) {
        if( bp == body_part_foot_l || bp == body_part_foot_r ) {
            if( ctx.furn_at_pos != furn_str_id::NULL_ID() ) {
                bonus_fire_warmth = ctx.best_fire * ctx.furn_at_pos.obj().bonus_fire_warmth_feet;
            } else if( ctx.boardable ) {
                bonus_fire_warmth = ctx.best_fire * ctx.boardable->info().bonus_fire_warmth_feet;
            } else {
                bonus_fire_warmth = ctx.best_fire * bp->fire_warmth_bonus;
            }
        } else {
            bonus_fire_warmth = ctx.best_fire * bp->fire_warmth_bonus;
        }
    }

    // exp(-0.002) : half life of 30 minutes
    const double convergence_multiplier = 1 - std::exp( -0.002 );

    const units::temperature_delta bp_temp_bonus = bp->temp_max - bp->temp_min;
    const units::temperature_delta comfortable_warmth = bonus_fire_warmth + ctx.lying_warmth;
    const units::temperature_delta bonus_warmth = comfortable_warmth + ctx.metabolism_warmth +
            ctx.mutation_heat_bonus + bp_temp_bonus;
    if( bonus_warmth > 0_C_delta ) {
        const units::temperature_delta delta = ( BODYTEMP_NORM - char_self.get_part_temp_conv(
                bp ) ) / convergence_multiplier;
        units::temperature desired = BODYTEMP_NORM + delta;
        if( units::abs( BODYTEMP_NORM - desired ) < 2_C_delta ) {
            desired = BODYTEMP_NORM;
        } else if( desired > BODYTEMP_HOT ) {
            desired = BODYTEMP_HOT;
        }
        if( desired < char_self.get_part_temp_conv( bp ) ) {
            // Too hot, can't help here
        } else if( desired < char_self.get_part_temp_conv( bp ) + bonus_warmth ) {
            char_self.set_part_temp_conv( bp, desired );
        } else {
            char_self.mod_part_temp_conv( bp, bonus_warmth );
        }

        if( comfortable_warmth > 0_C_delta &&
            calendar::once_every( char_self.world(), 1_minutes ) &&
            char_self.get_effect_int( effect_cold ) == 0 &&
            char_self.get_effect_int( effect_hot ) == 0 &&
            char_self.get_part_temp_conv( bp ) > BODYTEMP_COLD &&
            char_self.get_part_temp_conv( bp ) <= BODYTEMP_NORM ) {
            char_self.add_morale( morale_comfy, 1, 10, 2_minutes, 1_minutes, true );
        }
    }

    temp_before = char_self.get_part_temp_cur( bp );
    const units::temperature cur_temp_conv = char_self.get_part_temp_conv( bp );
    units::temperature_delta temp_difference = cur_temp_conv - temp_before;

    if( clothing_warmth_adjusted_bonus > 0_C_delta &&
        ( ( cur_temp_conv + clothing_warmth_adjusted_bonus ) < BODYTEMP_HOT ||
          char_self.get_part_temp_cur( bp ) < BODYTEMP_COLD ) ) {
        char_self.mod_part_temp_conv( bp, clothing_warmth_adjusted_bonus );
        const units::temperature new_temp_conv = char_self.get_part_temp_conv( bp );
        temp_difference = new_temp_conv - char_self.get_part_temp_cur( bp );
    }

    char_self.set_part_temp_cur( bp, temp_before + temp_difference * convergence_multiplier );
}

void apply_part_temp_penalties( Character &char_self, const bodypart_id &bp,
                                const units::temperature &temp_after, const bool heat_immune )
{
    if( temp_after < BODYTEMP_FREEZING ) {
        char_self.add_effect( effect_cold, 1_turns, bp, true, 3 );
    } else if( temp_after < BODYTEMP_VERY_COLD ) {
        char_self.add_effect( effect_cold, 1_turns, bp, true, 2 );
    } else if( temp_after < BODYTEMP_COLD ) {
        char_self.add_effect( effect_cold, 1_turns, bp, true, 1 );
    } else if( temp_after > BODYTEMP_SCORCHING && !heat_immune ) {
        char_self.add_effect( effect_hot, 1_turns, bp, true, 3 );
        if( bp->main_part == bp.id() && temp_after > BODYTEMP_SCORCHING + BODYTEMP_THRESHOLD ) {
            char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 3 );
        } else {
            char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 2 );
        }
    } else if( temp_after > BODYTEMP_VERY_HOT && !heat_immune ) {
        char_self.add_effect( effect_hot, 1_turns, bp, true, 2 );
        if( bp->main_part == bp.id() && temp_after > BODYTEMP_VERY_HOT + BODYTEMP_THRESHOLD ) {
            char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 2 );
        } else {
            char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 1 );
        }
    } else if( temp_after > BODYTEMP_HOT && !heat_immune ) {
        char_self.add_effect( effect_hot, 1_turns, bp, true, 1 );
        if( bp->main_part == bp.id() && temp_after > BODYTEMP_HOT + BODYTEMP_THRESHOLD ) {
            char_self.add_effect( effect_hot_speed, 1_turns, bp, true, 1 );
        } else {
            char_self.remove_effect( effect_hot_speed, bp );
        }
    } else {
        char_self.remove_effect( effect_cold, bp );
        char_self.remove_effect( effect_hot, bp );
        char_self.remove_effect( effect_hot_speed, bp );
    }
}

int bodytemp_tier( const units::temperature &t )
{
    if( t < BODYTEMP_FREEZING ) {
        return -3;
    } else if( t < BODYTEMP_VERY_COLD ) {
        return -2;
    } else if( t < BODYTEMP_COLD ) {
        return -1;
    } else if( t > BODYTEMP_SCORCHING ) {
        return 3;
    } else if( t > BODYTEMP_VERY_HOT ) {
        return 2;
    } else if( t > BODYTEMP_HOT ) {
        return 1;
    }
    return 0;
}

void warn_part_temp_changes( Character &char_self, const bodypart_id &bp,
                             const units::temperature &temp_before,
                             const units::temperature &temp_after,
                             const units::temperature_delta &windchill )
{
    const int tier_before = bodytemp_tier( temp_before );
    const int tier_after = bodytemp_tier( temp_after );
    const bool worsening = ( tier_after > 0 && tier_after > tier_before ) ||
                           ( tier_after < 0 && tier_after < tier_before );
    if( worsening ) {
        constexpr time_duration temp_message_cooldown = 5_minutes;
        const auto rec = char_self.body_state().temp_message_record.find( bp );
        const bool is_danger = tier_after <= -3 || tier_after >= 3;
        const bool new_tier = rec == char_self.body_state().temp_message_record.end() ||
                              rec->second.first != tier_after;
        const bool cooled_down = rec == char_self.body_state().temp_message_record.end() ||
                                 calendar::now( char_self.world() ) - rec->second.second >= temp_message_cooldown;
        if( is_danger || new_tier || cooled_down ) {
            switch( tier_after ) {
                case -3:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_warning, _( "You feel your %s beginning to go numb from the cold!" ),
                                                 body_part_name( bp ) );
                    break;
                case -2:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_warning, _( "You feel your %s getting very cold." ),
                                                 body_part_name( bp ) );
                    break;
                case -1:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_warning, _( "You feel your %s getting chilly." ),
                                                 body_part_name( bp ) );
                    break;
                case 3:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_bad, _( "You feel your %s getting red hot from the heat!" ),
                                                 body_part_name( bp ) );
                    break;
                case 2:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_warning, _( "You feel your %s getting very hot." ),
                                                 body_part_name( bp ) );
                    break;
                case 1:
                    //~ %s is bodypart
                    char_self.add_msg_if_player( m_warning, _( "You feel your %s getting warm." ),
                                                 body_part_name( bp ) );
                    break;
                default:
                    break;
            }
            char_self.body_state().temp_message_record[bp] = std::make_pair( tier_after,
                    calendar::now( char_self.world() ) );
        }
    }

    if( char_self.in_sleep_state() && !char_self.has_effect( effect_narcosis ) ) {
        if( bp == body_part_torso && temp_after <= BODYTEMP_COLD &&
            calendar::once_every( char_self.world(), 1_hours ) ) {
            char_self.add_msg_if_player( m_warning, _( "You feel cold and shiver." ) );
        }
        if( temp_after <= BODYTEMP_VERY_COLD &&
            char_self.get_sleepiness() <= sleepiness_levels::DEAD_TIRED &&
            !char_self.has_bionic( bio_sleep_shutdown ) ) {
            if( bp == body_part_torso ) {
                char_self.add_msg_if_player( m_warning, _( "Your shivering prevents you from sleeping." ) );
                char_self.wake_up();
            } else if( char_self.has_effect( effect_frostbite ) ) {
                char_self.add_msg_if_player( m_warning,
                                             _( "You are too cold.  Your frostbite prevents you from sleeping." ) );
                char_self.wake_up();
            }
        }
    }

    const units::temperature conv_temp = char_self.get_part_temp_conv( bp );
    if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -10 ) &&
        ccb::sim::random::chance( char_self.world(),  200 ) ) {
        char_self.add_msg_if_player( m_bad, _( "The wind is making your %s feel quite cold." ),
                                     body_part_name( bp ) );
    } else if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -20 ) &&
               ccb::sim::random::chance( char_self.world(),  100 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "The wind is very strong; you should find some more wind-resistant clothing for your %s." ),
                                     body_part_name( bp ) );
    } else if( conv_temp <= BODYTEMP_COLD && windchill < units::from_fahrenheit_delta( -30 ) &&
               ccb::sim::random::chance( char_self.world(),  50 ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "Your clothing is not providing enough protection from the wind for your %s!" ),
                                     body_part_name( bp ) );
    }
}

} // namespace

void ccb::domains::character::update_bodytemp( Character &char_self )
{
    if( char_self.has_trait( trait_DEBUG_NOTEMP ) ) {
        char_self.set_all_parts_temp_conv( BODYTEMP_NORM );
        char_self.set_all_parts_temp_cur( BODYTEMP_NORM );
        return;
    }
    if( char_self.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE ) ) {
        return;
    }

    bodytemp_context ctx = build_bodytemp_context( char_self );
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        if( bp->has_flag( json_flag_IGNORE_TEMP ) ) {
            continue;
        }
        const double scaled_temperature = logarithmic_range( units::to_celsius( BODYTEMP_VERY_COLD ),
                                          units::to_celsius( BODYTEMP_VERY_HOT ),
                                          units::to_celsius( char_self.get_part_temp_cur( bp ) ) );
        const units::temperature_delta homeostasis_adjustment =
            0.06_C_delta * ( 1.0 + scaled_temperature );
        const units::temperature_delta clothing_warmth_adjustment = homeostasis_adjustment *
                ctx.warmth_per_bp[bp];
        const units::temperature_delta clothing_warmth_adjusted_bonus = homeostasis_adjustment *
                ctx.bonus_warmth_per_bp[bp];

        int bp_windpower = 0;
        units::temperature_delta windchill = 0_C_delta;
        apply_part_ambient_and_heat( char_self, bp, ctx, clothing_warmth_adjustment, bp_windpower,
                                     windchill );

        units::temperature temp_before = 0_C;
        apply_part_bonus_warmth_and_converge( char_self, bp, ctx, clothing_warmth_adjusted_bonus,
                                              temp_before );

        const units::temperature temp_after = char_self.get_part_temp_cur( bp );
        apply_part_temp_penalties( char_self, bp, temp_after, ctx.heat_immune );
        ccb::domains::character::update_frostbite( char_self, bp, bp_windpower, ctx.warmth_per_bp );
        warn_part_temp_changes( char_self, bp, temp_before, temp_after, windchill );
    }
}

void ccb::domains::character::update_frostbite( Character &char_self,  const bodypart_id &bp, const int FBwindPower,
                                  const std::map<bodypart_id, int> &warmth_per_bp )
{
    // FROSTBITE - only occurs to hands, feet, face
    /**

    Source : http://www.atc.army.mil/weather/windchill.pdf

    Temperature and wind chill are main factors, mitigated by clothing warmth. Each 10 warmth protects against 2C of cold.

    1200 turns in low risk, + 3 tics
    450 turns in moderate risk, + 8 tics
    50 turns in high risk, +72 tics

    Let's say frostnip @ 1800 tics, frostbite @ 3600 tics

    >> Chunked into 8 parts (http://imgur.com/xlTPmJF)
    -- 2 hour risk --
    Between 30F and 10F
    Between 10F and -5F, less than 20mph, -4x + 3y - 20 > 0, x : F, y : mph
    -- 45 minute risk --
    Between 10F and -5F, less than 20mph, -4x + 3y - 20 < 0, x : F, y : mph
    Between 10F and -5F, greater than 20mph
    Less than -5F, less than 10 mph
    Less than -5F, more than 10 mph, -4x + 3y - 170 > 0, x : F, y : mph
    -- 5 minute risk --
    Less than -5F, more than 10 mph, -4x + 3y - 170 < 0, x : F, y : mph
    Less than -35F, more than 10 mp
    **/

    const ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const float player_local_temp = units::to_fahrenheit( wr->weather()->get_temperature(
            char_self.pos_bub() ) );
    const units::temperature temp_after = char_self.get_part_temp_cur( bp );

    if( bp == body_part_mouth || bp == body_part_foot_r ||
        bp == body_part_foot_l || bp == body_part_hand_r || bp == body_part_hand_l ) {
        // Handle the frostbite timer
        // Need temps in F, windPower already in mph
        int wetness_percentage = 100 * char_self.get_part_wetness_percentage( bp ); // 0 - 100
        // Warmth gives a slight buff to temperature resistance
        // Wetness gives a heavy nerf to temperature resistance
        double adjusted_warmth = warmth_per_bp.at( bp ) - wetness_percentage;
        int Ftemperature = static_cast<int>( player_local_temp + 0.2 * adjusted_warmth );

        int intense = char_self.get_effect_int( effect_frostbite, bp );

        // This has been broken down into 8 zones
        // Low risk zones (stops at frostnip)
        if( temp_after < BODYTEMP_COLD && ( ( Ftemperature < 30 && Ftemperature >= 10 ) ||
                                            ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower < 20 &&
                                              -4 * Ftemperature + 3 * FBwindPower - 20 >= 0 ) ) ) {
            if( char_self.get_part_frostbite_timer( bp ) < 2000 ) {
                char_self.mod_part_frostbite_timer( bp, 3 );
            }
            if( ccb::sim::random::chance( char_self.world(),  100 ) &&
                !char_self.has_effect( effect_frostbite, bp.id() ) ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostnipped in the next few hours." ),
                                   body_part_name( bp ) );
            }
            // Medium risk zones
        } else if( temp_after < BODYTEMP_COLD &&
                   ( ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower < 20 &&
                       -4 * Ftemperature + 3 * FBwindPower - 20 < 0 ) ||
                     ( Ftemperature < 10 && Ftemperature >= -5 && FBwindPower >= 20 ) ||
                     ( Ftemperature < -5 && FBwindPower < 10 ) ||
                     ( Ftemperature < -5 && FBwindPower >= 10 &&
                       -4 * Ftemperature + 3 * FBwindPower - 170 >= 0 ) ) ) {
            char_self.mod_part_frostbite_timer( bp, 8 );
            if( ccb::sim::random::chance( char_self.world(),  100 ) && intense < 2 ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostbitten within the hour!" ),
                                   body_part_name( bp ) );
            }
            // High risk zones
        } else if( temp_after < BODYTEMP_COLD &&
                   ( ( Ftemperature < -5 && FBwindPower >= 10 &&
                       -4 * Ftemperature + 3 * FBwindPower - 170 < 0 ) ||
                     ( Ftemperature < -35 && FBwindPower >= 10 ) ) ) {
            char_self.mod_part_frostbite_timer( bp, 72 );
            if( ccb::sim::random::chance( char_self.world(),  100 ) && intense < 2 ) {
                char_self.add_msg_if_player( m_warning, _( "Your %s will be frostbitten any minute now!" ),
                                   body_part_name( bp ) );
            }
            // Risk free, so reduce frostbite timer
        } else {
            char_self.mod_part_frostbite_timer( bp, -3 );
        }

        int frostbite_timer = char_self.get_part_frostbite_timer( bp );
        // Handle the bestowing of frostbite
        if( frostbite_timer < 0 ) {
            char_self.set_part_frostbite_timer( bp, 0 );
        } else if( frostbite_timer > 4200 ) {
            // This ensures that the player will recover in at most 3 hours.
            char_self.set_part_frostbite_timer( bp, 4200 );
        }
        frostbite_timer = char_self.get_part_frostbite_timer( bp );
        // Frostbite, no recovery possible
        if( frostbite_timer >= 3600 ) {
            char_self.add_effect( effect_frostbite, 1_turns, bp, true, 2 );
            char_self.remove_effect( effect_frostbite_recovery, bp );
            // Else frostnip, add recovery if we were frostbitten
        } else if( frostbite_timer >= 1800 ) {
            if( intense == 2 ) {
                char_self.add_effect( effect_frostbite_recovery, 1_turns, bp, true );
            }
            char_self.add_effect( effect_frostbite, 1_turns, bp, true, 1 );
            // Else fully recovered
        } else if( frostbite_timer == 0 ) {
            char_self.remove_effect( effect_frostbite, bp );
            char_self.remove_effect( effect_frostbite_recovery, bp );
        }
    }
}
