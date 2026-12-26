#include "domains/character/char_thermal_wounds_ops.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/effect.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

namespace
{

const damage_type_id damage_heat( "heat" );
const efftype_id effect_cold( "cold" );
const efftype_id effect_hot( "hot" );
const efftype_id effect_hot_speed( "hot_speed" );
const efftype_id effect_incorporeal( "incorporeal" );
const json_character_flag json_flag_BARKY( "BARKY" );
const json_character_flag json_flag_CANNOT_CHANGE_TEMPERATURE( "CANNOT_CHANGE_TEMPERATURE" );
const json_character_flag json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
const json_character_flag json_flag_HEATSINK( "HEATSINK" );
const json_character_flag json_flag_IGNORE_TEMP( "IGNORE_TEMP" );
const json_character_flag json_flag_THERMAL_BURN_PROTECTION( "THERMAL_BURN_PROTECTION" );
const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );

double bodytemp_convergence_factor()
{
    // exp(-0.002): half-life of ~30 minutes; live step takes one second of convergence.
    return 1.0 - std::exp( -0.002 );
}

void sample_part_heat_exposure(
    Character &who, const bodypart_str_id &id, bodypart &part, time_point now,
    units::temperature &burn_start, std::optional<bool> &temperature_paused,
    std::optional<bool> &burn_protected,
    std::map<bodypart_id, std::pair<bodypart_id, bool>> &burn_requests,
    bool &reset_applied )
{
    constexpr units::temperature_delta burn_protection_per_point = 0.25_C_delta;
    const bool sample = part.try_sample_heat_exposure( now );
    const units::temperature temp = part.get_temp_cur();
    const bool has_dose = part.has_heat_exposure();
    const bool scorching = temp > BODYTEMP_SCORCHING;
    if( !has_dose && ( !sample || !scorching ) ) {
        return;
    }
    const bodypart_id contact = id.id();
    const bodypart_id main = ccb::domains::character::thermal_wound_part( who, contact );
    if( main != bodypart_str_id::NULL_ID() ) {
        const bodypart *const main_part = who.get_part( main );
        if( main_part != nullptr && main_part->needs_heat_exposure_reset() ) {
            part.reset_heat_exposure();
            reset_applied = true;
        }
    }
    if( id->has_flag( json_flag_IGNORE_TEMP ) ) {
        return;
    }
    if( !temperature_paused.has_value() ) {
        temperature_paused = who.has_trait( trait_DEBUG_NOTEMP ) ||
                             who.has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE );
    }
    if( *temperature_paused || !sample ) {
        return;
    }
    int exposure_rate = -1;
    if( scorching && main != bodypart_str_id::NULL_ID() ) {
        if( !burn_protected.has_value() ) {
            burn_protected = who.is_dead_state() || who.has_effect( effect_incorporeal ) ||
                             who.has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ||
                             who.is_immune_damage( damage_heat ) ||
                             who.has_flag( json_flag_THERMAL_BURN_PROTECTION );
            if( !*burn_protected ) {
                const int innate_protection = ( who.has_flag( json_flag_BARKY ) ? 5 : 0 ) +
                                              ( who.has_flag( json_flag_HEATSINK ) ? 20 : 0 );
                burn_start += innate_protection * burn_protection_per_point;
            }
        }
        if( !*burn_protected && temp > burn_start ) {
            const int heat_armor = who.get_armor_type( damage_heat, contact );
            const units::temperature protected_burn_start =
                burn_start + std::max( 0, heat_armor ) * burn_protection_per_point;
            if( temp > protected_burn_start ) {
                exposure_rate = temp > protected_burn_start + 4_C_delta ? 2 : 1;
            }
        }
    }
    const bodypart::thermal_burn_tier tier = part.update_heat_exposure( exposure_rate );
    if( tier != bodypart::thermal_burn_tier::none ) {
        const bool severe = tier == bodypart::thermal_burn_tier::severe;
        const auto [request, inserted] = burn_requests.try_emplace( main, contact, severe );
        if( !inserted && severe ) {
            request->second = { contact, true };
        }
    }
}

} // namespace

namespace ccb::domains::character
{

units::temperature converged_bodytemp( units::temperature current, units::temperature target )
{
    return current + ( target - current ) * bodytemp_convergence_factor();
}

int bodytemp_tier( units::temperature temp )
{
    if( temp < BODYTEMP_COLD ) {
        return temp < BODYTEMP_FREEZING ? -3 : temp < BODYTEMP_VERY_COLD ? -2 : -1;
    }
    if( temp > BODYTEMP_HOT ) {
        return temp > BODYTEMP_SCORCHING ? 3 : temp > BODYTEMP_VERY_HOT ? 2 : 1;
    }
    return 0;
}

std::optional<std::uint64_t> bodytemp_part_identity( const Character &who, const bodypart_id &bp )
{
    const auto &body = who.get_body();
    const auto found = body.find( bp.id() );
    return found == body.end() ? std::nullopt :
           std::optional<std::uint64_t>( found->second.identity_generation() );
}

bodytemp_effect_result update_bodytemp_effects( Character &who, const bodypart_id &bp,
        units::temperature temp, int tier, std::optional<bool> &heat_immune )
{
    int hot = 0;
    int hot_speed = 0;
    if( tier > 0 ) {
        if( !heat_immune ) {
            heat_immune = who.is_immune_damage( damage_heat );
        }
        if( !*heat_immune ) {
            constexpr units::temperature heat_thresholds[] = {
                BODYTEMP_HOT, BODYTEMP_VERY_HOT, BODYTEMP_SCORCHING
            };
            hot = tier;
            hot_speed = hot - ( bp->main_part != bp.id() ||
                                temp <= heat_thresholds[hot - 1] + BODYTEMP_THRESHOLD );
        }
    }

    const std::pair<const efftype_id *, int> penalties[] = {
        { &effect_cold, std::max( 0, -tier ) }, { &effect_hot, hot }, { &effect_hot_speed, hot_speed }
    };
    std::optional<character_action_guard> actor;
    std::optional<std::uint64_t> identity;
    for( const auto &[id, intensity] : penalties ) {
        const effect &current = who.get_effect( *id, bp );
        if( intensity == 0 ? current.is_null() :
            ( !current.is_null() && current.get_intensity() == intensity &&
              current.is_permanent() && current.get_duration() > 0_turns ) ) {
            continue;
        }
        if( !actor ) {
            actor.emplace( who );
            identity = bodytemp_part_identity( who, bp );
            if( !identity ) {
                return bodytemp_effect_result::part_replaced;
            }
        }
        if( intensity == 0 ) {
            who.remove_effect( *id, bp );
        } else {
            who.add_effect( *id, 1_turns, bp, true, intensity );
        }
        if( !actor->get() ) {
            return bodytemp_effect_result::actor_invalidated;
        }
        if( bodytemp_part_identity( who, bp ) != identity ) {
            return bodytemp_effect_result::part_replaced;
        }
    }
    return bodytemp_effect_result::stable;
}

void refresh_bodytemp( Character &who )
{
    update_bodytemp_impl( who, bodytemp_update::equilibrium_only, false );
}

bool update_thermal_exposure( Character &who )
{
    const time_point now = calendar::now( who.world() );
    units::temperature burn_start = BODYTEMP_SCORCHING;
    std::optional<bool> temperature_paused;
    std::optional<bool> burn_protected;
    std::map<bodypart_id, std::pair<bodypart_id, bool>> burn_requests;
    bool reset_applied = false;
    for( auto &[bp_id, part] : who.get_body_mutable() ) {
        sample_part_heat_exposure( who, bp_id, part, now, burn_start,
                                   temperature_paused, burn_protected,
                                   burn_requests, reset_applied );
    }
    if( reset_applied ) {
        for( auto &[bp_id, part] : who.get_body_mutable() ) {
            static_cast<void>( bp_id );
            part.acknowledge_heat_exposure_reset();
        }
    }
    if( burn_requests.empty() ) {
        return true;
    }
    pain_reaction_scope pain_reaction( who );
    for( const auto &request : burn_requests ) {
        const auto &[bp, severe] = request.second;
        apply_thermal_burn( who, bp, severe, /*from_exposure=*/true );
    }
    pain_reaction.finish();
    return pain_reaction.lifetime().get_alive() != nullptr;
}

} // namespace ccb::domains::character

bool npc::update_live_bodytemp( bool body_tick, bool consecutive_turn )
{
    const ccb::domains::character::bodytemp_update mode =
        body_tick ? ccb::domains::character::bodytemp_update::live :
        ccb::domains::character::bodytemp_update::live_without_frostbite;
    if( has_trait( trait_DEBUG_NOTEMP ) || has_flag( json_flag_CANNOT_CHANGE_TEMPERATURE ) ) {
        bodytemp_target_environment.reset();
        return ccb::domains::character::update_bodytemp_impl( *this, mode, true );
    }

    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const tripoint_abs_ms pos = pos_abs();
    const units::temperature local_temperature = wr->weather()->get_temperature( pos_bub() );
    bool refresh = body_tick || !consecutive_turn || !bodytemp_target_environment ||
                   bodytemp_target_environment->pos != pos ||
                   bodytemp_target_environment->temperature != local_temperature;
    if( !refresh ) {
        const units::temperature refresh_band_start = BODYTEMP_SCORCHING - 1_C_delta;
        for( const auto &[id, part] : body ) {
            const units::temperature current = part.get_temp_cur();
            const units::temperature target = part.get_temp_conv();
            if( ( current >= refresh_band_start ||
                  ( target > BODYTEMP_SCORCHING &&
                    ccb::domains::character::converged_bodytemp( current, target ) >
                    BODYTEMP_SCORCHING ) ) &&
                !id->has_flag( json_flag_IGNORE_TEMP ) ) {
                refresh = true;
                break;
            }
        }
    }
    if( refresh ) {
        bodytemp_target_environment = bodytemp_environment_sample{ pos, local_temperature };
        return ccb::domains::character::update_bodytemp_impl( *this, mode, true, local_temperature );
    }

    std::optional<bool> heat_immune;
    bool has_temp_effects = has_any_effects() &&
                            ( has_effect( effect_cold ) || has_effect( effect_hot ) ||
                              has_effect( effect_hot_speed ) );
    auto it = body.begin();
    while( it != body.end() ) {
        if( it->first.obj().has_flag( json_flag_IGNORE_TEMP ) ) {
            ++it;
            continue;
        }
        bodypart &part = it->second;
        const units::temperature temp = ccb::domains::character::converged_bodytemp(
                                            part.get_temp_cur(), part.get_temp_conv() );
        part.set_temp_cur( temp );
        const int tier = ccb::domains::character::bodytemp_tier( temp );
        if( tier == 0 && !has_temp_effects ) {
            ++it;
            continue;
        }
        const bodypart_id bp = it->first.id();
        const ccb::domains::character::bodytemp_effect_result res =
            ccb::domains::character::update_bodytemp_effects(
                *this, bp, temp, tier, heat_immune );
        if( res == ccb::domains::character::bodytemp_effect_result::actor_invalidated ) {
            return false;
        }
        if( tier != 0 ) {
            has_temp_effects = true;
        }
        if( res == ccb::domains::character::bodytemp_effect_result::part_replaced ) {
            it = body.upper_bound( bp.id() );
        } else {
            ++it;
        }
    }
    return ccb::domains::character::update_thermal_exposure( *this );
}
