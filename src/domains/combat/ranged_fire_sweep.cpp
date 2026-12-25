#include "domains/combat/ranged.h"

#include "combat_internal.h"

#include "domains/map/map_viewpoint.h"
#include "domains/combat/ranged_actions.h"
#include "domains/combat/sling.h"
#include "domains/items/fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include "domains/systems/coordinates.h"
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/character/character.h"

static const ammo_effect_str_id ammo_effect_SHOT( "SHOT" );
static const ammotype ammo_120mm( "120mm" );
static const ammotype ammo_66mm( "66mm" );
static const ammotype ammo_84x246mm( "84x246mm" );
static const ammotype ammo_RPG_7( "RPG-7" );
static const ammotype ammo_atgm( "atgm" );
static const ammotype ammo_flammable( "flammable" );
static const ammotype ammo_homebrew_rocket( "homebrew_rocket" );
static const ammotype ammo_m235( "m235" );
static const efftype_id effect_on_roof( "on_roof" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_launcher( "launcher" );
static const skill_id skill_swimming( "swimming" );
static const species_id species_ZOMBIE( "ZOMBIE" );

using ccb::internal::combat_split::sweep_move_cost;
using ccb::internal::combat_split::time_to_attack;
using ccb::internal::combat_split::action_time;
using ccb::internal::combat_split::make_gun_sound_effect;
using ccb::internal::combat_split::make_gun_flash_effect;
using ccb::internal::combat_split::make_gun_projectile;
using ccb::internal::combat_split::cycle_action;
using ccb::internal::combat_split::get_action_penalty;
using ccb::internal::combat_split::roll_firearm_burst_rounds;

static double sweep_bearing( const tripoint_bub_ms &origin, const tripoint_bub_ms &pos )
{
    return std::atan2( pos.y() - origin.y(), pos.x() - origin.x() );
}

static double sweep_angle( const tripoint_bub_ms &origin, const tripoint_bub_ms &start,
                           const tripoint_bub_ms &end )
{
    return std::remainder( sweep_bearing( origin, end ) - sweep_bearing( origin, start ),
                           2.0 * M_PI );
}

double firearm_sweep::duration( const tripoint_bub_ms &origin ) const
{
    if( speed < 1 || speed > 3 || start == origin || end == origin ||
        start.z() != origin.z() || end.z() != origin.z() ) {
        return 0.0;
    }
    static constexpr std::array<double, 3> degrees_per_second = { 100.0, 60.0, 30.0 };
    const double angle = std::abs( sweep_angle( origin, start, end ) );
    if( angle < 1e-9 ) {
        return 0.0;
    }
    return angle * 180.0 /
           ( M_PI * degrees_per_second[speed - 1] );
}

bool firearm_sweep::contains( const tripoint_bub_ms &origin, const tripoint_bub_ms &pos,
                              double padding ) const
{
    if( pos == origin || pos.z() != origin.z() || duration( origin ) == 0.0 ) {
        return false;
    }
    const double arc = sweep_angle( origin, start, end );
    const double offset = sweep_angle( origin, arc > 0.0 ? start : end, pos );
    const double wrapped = offset < -padding ? offset + 2.0 * M_PI : offset;
    return wrapped <= std::abs( arc ) + padding;
}

int firearm_sweep::rounds( const tripoint_bub_ms &origin, int rpm ) const
{
    const double seconds = duration( origin );
    if( rpm <= 0 || seconds <= 0.0 ) {
        return 0;
    }
    // The first round leaves as the sweep starts. Bound the work for very high modded rates.
    return static_cast<int>( std::clamp( std::ceil( seconds * rpm / 60.0 - 1e-9 ), 1.0, 120.0 ) );
}

namespace ccb::internal::combat_split
{
int sweep_move_cost( double seconds, int moves_per_second )
{
    return std::max( 1, static_cast<int>( std::ceil( seconds * moves_per_second - 1e-9 ) ) );
}
} // namespace ccb::internal::combat_split

std::vector<tripoint_bub_ms> firearm_sweep::shot_targets( const tripoint_bub_ms &origin,
        int rpm ) const
{
    const int count = rounds( origin, rpm );
    if( count == 0 ) {
        return {};
    }
    std::vector<tripoint_bub_ms> targets;
    targets.reserve( count );
    const double bearing = sweep_bearing( origin, start );
    const double arc = sweep_angle( origin, start, end );
    const double start_range = std::hypot( start.x() - origin.x(), start.y() - origin.y() );
    const double end_range = std::hypot( end.x() - origin.x(), end.y() - origin.y() );
    const int range = std::max( rl_dist( origin, start ), rl_dist( origin, end ) );
    for( int i = 0; i < count; ++i ) {
        const double fraction = i / static_cast<double>( std::max( 1, count - 1 ) );
        const double angle = bearing + arc * fraction;
        const double radius = start_range + ( end_range - start_range ) * fraction;
        tripoint_bub_ms aim = origin + point( std::lround( radius * std::cos( angle ) ),
                                              std::lround( radius * std::sin( angle ) ) );
        if( rl_dist( origin, aim ) > range ) {
            const auto ray = line_to( origin, aim );
            const auto inside = std::find_if( ray.rbegin(), ray.rend(), [&]( const tripoint_bub_ms & p ) {
                return p != origin && rl_dist( origin, p ) <= range;
            } );
            if( inside != ray.rend() ) {
                aim = *inside;
            }
        }
        targets.push_back( aim );
    }
    return targets;
}

std::optional<firearm_sweep> find_firearm_sweep( const Character &shooter, map &here,
        const tripoint_bub_ms &primary, int range, int rpm, int max_rounds )
{
    constexpr int close_range = 8;
    const tripoint_bub_ms origin = shooter.pos_bub( here );
    const int limit = std::min( close_range, range );
    if( rpm <= 0 || max_rounds < 3 || primary == origin || primary.z() != origin.z() ||
        rl_dist( origin, primary ) > limit ) {
        return std::nullopt;
    }
    std::vector<tripoint_bub_ms> zombies;
    std::vector<tripoint_bub_ms> protected_positions;
    if( here.world() != nullptr && here.world()->creatures() != nullptr ) {
        for( const Creature &critter : here.world()->creatures()->all_creatures() ) {
            const tripoint_bub_ms pos = critter.pos_bub( here );
            if( pos == origin || pos.z() != origin.z() || critter.is_dead_state() ||
                rl_dist( origin, pos ) > range ) {
                continue;
            }
            if( shooter.attitude_to( critter ) != Creature::Attitude::HOSTILE ||
                critter.attitude_to( shooter ) == Creature::Attitude::FRIENDLY ) {
                protected_positions.push_back( pos );
            } else if( rl_dist( origin, pos ) <= limit && critter.in_species( species_ZOMBIE ) &&
                       shooter.sees( here, critter ) && here.clear_path( origin, pos, limit, 1, 100 ) ) {
                zombies.push_back( pos );
            }
        }
    }
    if( zombies.size() < 3 || std::find( zombies.begin(), zombies.end(), primary ) == zombies.end() ) {
        return std::nullopt;
    }

    std::optional<firearm_sweep> best;
    int best_count = 2;
    double best_angle = 2.0 * M_PI / 3.0;
    for( const tripoint_bub_ms &start : zombies ) {
        for( const tripoint_bub_ms &end : zombies ) {
            firearm_sweep sweep{ start, end, 2 };
            const double angle = std::abs( sweep_angle( origin, start, end ) );
            if( angle < M_PI / 12.0 || angle > 2.0 * M_PI / 3.0 ||
                !sweep.contains( origin, primary, 1e-9 ) ||
                std::any_of( protected_positions.begin(), protected_positions.end(),
            [&]( const tripoint_bub_ms & pos ) {
            // Include misses and a margin for grid rounding at close range.
            return sweep.contains( origin, pos, M_PI / 4.0 );
            } ) ) {
                continue;
            }
            const int depth = std::min( rl_dist( origin, start ), rl_dist( origin, end ) );
            const int count = std::count_if( zombies.begin(), zombies.end(),
            [&]( const tripoint_bub_ms & pos ) {
                return rl_dist( origin, pos ) <= depth && sweep.contains( origin, pos, 1e-9 );
            } );
            if( rl_dist( origin, primary ) <= depth &&
                ( count > best_count || ( count == best_count && best && angle < best_angle ) ) ) {
                sweep.speed = count >= 5 ? 3 : count == 4 ? 2 : 1;
                const int min_rounds = std::min( count, max_rounds );
                while( sweep.speed < 3 && sweep.rounds( origin, rpm ) < min_rounds ) {
                    ++sweep.speed;
                }
                while( sweep.speed > 1 && sweep.rounds( origin, rpm ) > max_rounds ) {
                    --sweep.speed;
                }
                if( sweep.rounds( origin, rpm ) >= min_rounds &&
                    sweep.rounds( origin, rpm ) <= max_rounds ) {
                    best_count = count;
                    best_angle = angle;
                    best = sweep;
                }
            }
        }
    }
    return best;
}

firearm_burst_recoil::firearm_burst_recoil( int arm_strength, float skill, int rpm )
{
    const double level = std::clamp<double>( skill, 0.0, MAX_SKILL );
    // An 8-strength shooter at weapon skill 7 is the reference for an intermediate rifle.
    const double control = ( 8.0 + std::max( 1, arm_strength ) ) / 16.0 * ( 0.5 + level / 14.0 );
    const double old_kick_scale = 5.0 * ( 1.0 - level / ( 2 * MAX_SKILL ) );
    // Faster follow-up rounds leave less time for the opening kick to displace the aim.
    const double interval_scale = std::clamp( 750.0 / std::max( 1, rpm ), 0.65, 1.20 );
    opening_scale = old_kick_scale * std::min( 0.8, 0.7 / control ) * interval_scale;
    steady_scale = 0.65 / ( control * std::sqrt( control ) );
    settling_rounds = std::clamp( 5.0 / control, 2.5, 10.0 );
}

double firearm_burst_recoil::after_shot( int gun_recoil )
{
    const double kick = std::max( 0, gun_recoil );
    const double progress = std::min( ++shots_fired / settling_rounds, 1.0 );
    const double steady_recoil = kick * steady_scale;
    if( progress >= 1.0 ) {
        return steady_recoil;
    }
    opening_recoil += kick * opening_scale;
    // Blend out the accumulated climb as the shooter settles into the burst.
    const double settled = progress * progress * ( 3.0 - 2.0 * progress );
    return opening_recoil * ( 1.0 - settled ) + steady_recoil * settled;
}

int Character::fire_gun( const tripoint_bub_ms &target, int shots )
{
    map &here = active_map();

    item_location gun = get_wielded_item();
    if( !gun ) {
        debugmsg( "%s doesn't have a gun to fire", get_name() );
        return 0;
    }
    return fire_gun( here, target, shots, *gun, item_location() );
}

int Character::fire_gun( map &here, const tripoint_bub_ms &target, const gun_mode &mode,
                         const item_location &ammo, int burst_rounds )
{
    if( !mode || mode.melee() ) {
        return 0;
    }
    if( burst_rounds != 0 && ( !mode.full_auto() || !valid_firearm_burst_rounds( burst_rounds ) ) ) {
        return 0;
    }
    if( mode.fixed_burst() || burst_rounds != 0 ) {
        const int planned = mode.fixed_burst() ? mode.qty : roll_firearm_burst_rounds( *this, *mode,
                            burst_rounds );
        const int fired = ccb::domains::character::fire_gun_impl( *this,  here, target, planned,
                          *mode.target, ammo, false, mode.rpm,
                          true );
        if( fired > 0 ) {
            add_msg_if_player( n_gettext( "You fire %d round.", "You fire %d rounds.", fired ), fired );
        }
        return fired;
    }
    const int shots = mode.start_firing( calendar::now( world() ) );
    const bool uses_game_second = mode.full_auto() && !mode->has_flag( flag_VEHICLE );
    if( uses_game_second ) {
        // Holding the trigger for this second ends the turn regardless of character speed.
        set_moves( std::min( get_moves(), 0 ) );
    }
    if( shots <= 0 ) {
        if( mode.full_auto() ) {
            add_msg_if_player( _( "Your %s is not ready to fire this second." ), mode->tname() );
        }
        return 0;
    }
    return ccb::domains::character::fire_gun_impl( *this,  here, target, shots, *mode.target, ammo,
            !uses_game_second, mode.rpm );
}

int Character::fire_gun( map &here, const tripoint_bub_ms &target, int shots, item &gun,
                         item_location ammo )
{
    return ccb::domains::character::fire_gun_impl( *this,  here, target, shots, gun, std::move( ammo ),
            true );
}

int ccb::domains::character::fire_gun_sweep( Character &char_self,  map &here,
        const firearm_sweep &sweep, const gun_mode &mode,
        int round_limit, bool protect_friendlies )
{
    if( !mode || !mode.full_auto() || mode.melee() || round_limit <= 0 ||
        !here.inbounds( sweep.start ) || !here.inbounds( sweep.end ) ) {
        return 0;
    }
    const tripoint_bub_ms origin = char_self.pos_bub( here );
    const int range = ccb::domains::items::gun_range( *( mode ), ( &char_self ) );
    if( rl_dist( origin, sweep.start ) > range || rl_dist( origin, sweep.end ) > range ) {
        return 0;
    }
    const auto targets = sweep.shot_targets( origin, mode.rpm );
    const int shots = std::min( round_limit, static_cast<int>( targets.size() ) );
    if( shots == 0 ) {
        return 0;
    }
    const int fired = ccb::domains::character::fire_gun_impl( char_self,  here, sweep.start, shots,
                      *mode.target, item_location(), false,
                      mode.rpm, false, &targets, protect_friendlies );
    if( !char_self.is_fake() && fired > 0 ) {
        const double duration = sweep.duration( origin );
        const double seconds = fired == static_cast<int>( targets.size() ) ? duration :
                               std::min( duration, fired * 60.0 / mode.rpm );
        char_self.mod_moves( -sweep_move_cost( seconds, char_self.get_speed() ) );
        char_self.mind().last_target_pos = here.get_abs( targets[fired - 1] );
        char_self.mind().last_target.reset();
        char_self.mark_aim_cache_dirty();
        char_self.add_msg_if_player( n_gettext( "You sweep with %d round.", "You sweep with %d rounds.",
                                                fired ),
                                     fired );
    }
    return fired;
}

namespace
{

int cap_fire_gun_shots( Character &char_self, map &here, item &gun, const item_location &ammo,
                        int shots )
{
    if( !ammo && ( ccb::domains::items::has_spent_chamber_casing( gun ) ||
                   ( ccb::domains::items::supports_chamber( gun ) &&
                     !ccb::domains::items::is_open_bolt_in_current_mode( gun ) &&
                     !ccb::domains::items::has_chamber_round( gun ) &&
                     gun.ammo_remaining() > 0 ) ) ) {
        return 1;
    }
    if( !gun.has_flag( flag_VEHICLE ) && !ammo ) {
        shots = std::min( shots, ccb::domains::items::shots_remaining( gun, here, &char_self ) );
    } else if( ccb::domains::items::ammo_required( gun ) ) {
        const int ammo_left = ammo ? ammo.get_item()->count() : gun.ammo_remaining();
        shots = std::min( shots, ammo_left / ccb::domains::items::ammo_required( gun ) );
    }
    if( gun.has_flag( flag_VEHICLE ) && ccb::domains::items::uses_firing_requirements( gun ) ) {
        shots = std::min( shots, ccb::domains::items::shots_remaining( gun, here, nullptr ) );
    }
    return shots;
}

bool consume_gun_shot_resources( Character &char_self, map &here, item &gun )
{
    if( ccb::domains::items::uses_firing_requirements( gun ) ) {
        Character *drain_carrier = gun.has_flag( flag_VEHICLE ) ? nullptr : &char_self;
        if( ccb::domains::items::consume_one_shot( gun, here, char_self.pos_bub( here ),
                drain_carrier ) != 1 ) {
            debugmsg( "Unexpected shortage of ammo whilst firing %s", gun.tname() );
            return false;
        }
        return true;
    }
    const int required = ccb::domains::items::ammo_required( gun );
    if( ccb::domains::items::ammo_consume( gun, required, here, char_self.pos_bub( here ),
                                           &char_self ) != required ) {
        debugmsg( "Unexpected shortage of ammo whilst firing %s", gun.tname() );
        return false;
    }
    if( !gun.has_flag( flag_VEHICLE ) ) {
        const units::energy energ_req = ccb::domains::items::get_gun_energy_drain( gun );
        const units::energy drained = ccb::domains::items::energy_consume(
                                          gun, energ_req, &here, char_self.pos_bub( here ), &char_self );
        if( drained < energ_req ) {
            debugmsg( "Unexpected shortage of energy whilst firing %s. Required: %i J, drained: %i J",
                      gun.tname(), units::to_joule( energ_req ), units::to_joule( drained ) );
            return false;
        }
    }
    return true;
}

void apply_gun_shot_recoil_and_pyromania( Character &char_self, item &gun, const bool bipod,
        const double absorb, const int curshot, std::optional<firearm_burst_recoil> &recoil_control,
        double &burst_recoil, int &delay )
{
    const int qty = ccb::domains::items::gun_recoil( gun, char_self, bipod );
    const double recoil_scale = char_self.enchantment_cache->modify_value(
                                    enchant_vals::mod::RECOIL_MODIFIER, 5.0 );
    if( recoil_control ) {
        burst_recoil = recoil_control->after_shot( qty ) * std::max( 0.0, recoil_scale / 5.0 );
        add_msg_debug( debugmode::DF_RANGED, "recoil after shot %d: %.1f", curshot, burst_recoil );
    } else {
        add_msg_debug( debugmode::DF_RANGED, "total recoil: %d; absorbed: %.0f%%", qty, absorb * 100 );
        delay += qty * absorb;
        const int added_recoil = recoil_scale * ( qty * ( 1.0 - absorb ) );
        add_msg_debug( debugmode::DF_RANGED, "final recoil of this shot: %d", added_recoil );
        if( ccb::domains::items::gun_current_mode( gun ).flags.count( "VOLLEY" ) ) {
            delay += added_recoil;
        } else {
            char_self.body_state().recoil += added_recoil;
        }
    }

    if( ccb::domains::character::has_unfulfilled_pyromania( char_self ) ) {
        const std::set<ammotype> &at = gun.ammo_types();
        if( at.count( ammo_flammable ) ) {
            ccb::domains::character::fulfill_pyromania_msg( char_self, string_format(
                        _( "You feel a surge of euphoria as flames roar out of the %s!" ), gun.tname() ) );
        } else if( at.count( ammo_66mm ) || at.count( ammo_120mm ) || at.count( ammo_84x246mm ) ||
                   at.count( ammo_m235 ) || at.count( ammo_atgm ) || at.count( ammo_RPG_7 ) ||
                   at.count( ammo_homebrew_rocket ) ) {
            ccb::domains::character::fulfill_pyromania_msg_std( char_self );
        }
    }
}

bool execute_single_gun_shot( Character &char_self, map &here, item &gun, item_location &ammo,
                              const itype_id &gun_id, const tripoint_bub_ms &aim, const int shots,
                              const int firing_rpm, const bool bipod, const double absorb,
                              const bool sweeping, const bool protect_friendlies,
                              std::optional<firearm_burst_recoil> &recoil_control,
                              std::chrono::steady_clock::time_point &sound_burst_start,
                              int &curshot, int &hits, double &burst_recoil, int &delay,
                              bool &cycled_bolt )
{
    if( curshot > 0 && ccb::domains::items::is_manual_bolt_action( gun ) ) {
        return false;
    }
    if( curshot == 0 && !ammo &&
        ccb::internal::combat_split::prepare_manual_action_before_shot( char_self, here, gun ) ) {
        cycled_bolt = true;
        return false;
    }
    if( !!ammo && !gun.ammo_remaining() ) {
        if( !ccb::domains::items::reload( gun, char_self, ammo, 1 ) ) {
            return false;
        }
        ccb::domains::character::burn_energy_arms( char_self, -ccb::domains::items::get_min_str( gun,
                char_self ) *
                static_cast<int>( 0.006f * options_manager::get_option<int>( ( char_self.world() != nullptr ?
                                  char_self.world()->options() : nullptr ),
                                  "PLAYER_MAX_STAMINA_BASE" ) ) );
    }
    if( !ccb::domains::character::handle_gun_damage( char_self, gun ) ||
        !ccb::domains::character::handle_gun_overheat( char_self, gun ) ) {
        return false;
    }

    const vehicle *in_veh = char_self.has_effect( effect_on_roof ) ?
                            veh_pointer_or_null( here.veh_at( char_self.pos_bub( here ) ) ) : nullptr;
    make_gun_sound_effect( char_self, shots > 1, &gun );
    if( firing_rpm > 0 && curshot == 0 ) {
        sound_burst_start = std::chrono::steady_clock::now();
    }
    sfx::generate_gun_sound( here.world(), char_self, gun, firing_rpm, curshot, sound_burst_start );
    make_gun_flash_effect( char_self, aim, gun );

    weakpoint_attack wp_attack;
    wp_attack.weapon = &gun;
    wp_attack.sweeping = sweeping;
    wp_attack.protect_friendlies = protect_friendlies;
    const itype_id projectile_use_ammo_id = ccb::domains::items::has_ammo_data( gun ) ?
                                            ccb::domains::items::ammo_data( gun )->get_id() : itype_id::NULL_ID();
    projectile proj = make_gun_projectile( gun, char_self );
    for( damage_unit &elem : proj.impact.damage_units ) {
        elem.amount = char_self.enchantment_cache->modify_value( enchant_vals::mod::RANGED_DAMAGE,
                      elem.amount );
        elem.res_pen = char_self.enchantment_cache->modify_value(
                           enchant_vals::mod::RANGED_ARMOR_PENETRATION,
                           elem.res_pen );
    }

    dispersion_sources dispersion = ccb::domains::character::total_gun_dispersion(
                                        char_self, gun, ccb::domains::character::recoil_total( char_self ) + burst_recoil,
                                        proj.shot_spread );
    dispersion.add_range( ccb::domains::character::dispersion_variance( char_self ) );

    dealt_projectile_attack shot;
    projectile_attack( shot, proj, &here, char_self.pos_bub( here ), aim, dispersion, &char_self,
                       in_veh, wp_attack );
    if( !shot.targets_hit.empty() ) {
        hits++;
    }
    for( std::pair<Creature *const, std::pair<int, int>> &hit_entry : shot.targets_hit ) {
        if( hit_entry.second.first == 0 ) {
            continue;
        }
        send_ranged_attack_event( char_self, *hit_entry.first, gun_id, projectile_use_ammo_id, false );
        if( shot.proj.multishot ) {
            multi_projectile_hit_message( here.world(), hit_entry.first, hit_entry.second.first,
                                          hit_entry.second.second,
                                          n_gettext( "projectile", "projectiles", hit_entry.second.first ) );
        }
    }
    if( shot.headshot ) {
        if( here.world() != nullptr && here.world()->events() != nullptr ) {
            here.world()->events()->send<event_type::character_gets_headshot>( char_self.getID() );
        }
    }
    curshot++;
    if( !gun.is_gun() ) {
        return false;
    }

    apply_gun_shot_recoil_and_pyromania( char_self, gun, bipod, absorb, curshot, recoil_control,
                                         burst_recoil, delay );
    const itype_id current_ammo = gun.ammo_current();
    if( !consume_gun_shot_resources( char_self, here, gun ) ) {
        ccb::internal::combat_split::update_hammer_after_shot( gun );
        return false;
    }
    if( !current_ammo.is_null() && !ccb::domains::items::is_manual_bolt_action( gun ) ) {
        cycle_action( gun, current_ammo, &here, char_self.pos_bub( here ) );
    }
    ccb::internal::combat_split::update_hammer_after_shot( gun );
    return true;
}

void finalize_fire_gun_burst( Character &char_self, map &here, item &gun,
                              const islot_gun *original_gun, const skill_id &gun_skill,
                              const tripoint_bub_ms &target, const int curshot, const int hits,
                              const int attack_moves, const int reload_moves,
                              const bool spend_burst_moves, const int firing_rpm,
                              const int burst_speed, const bool is_mech_weapon,
                              const bool has_recoil_control, const double burst_recoil,
                              const int delay )
{
    char_self.body_state().recoil += burst_recoil;
    const int burst_moves = spend_burst_moves
                            ? firearm_burst_move_cost( std::max( 1, curshot ), firing_rpm, burst_speed )
                            : 0;
    const int64_t total_moves = static_cast<int64_t>( attack_moves ) + reload_moves + burst_moves;
    char_self.mod_moves( -static_cast<int>( std::min<int64_t>( total_moves,
                                            std::numeric_limits<int>::max() ) ) );

    const islot_gun *firing = original_gun;
    if( !firing && gun.is_gun() ) {
        firing = gun.type->gun.get();
    }
    if( firing != nullptr ) {
        for( const std::pair<const bodypart_str_id, int> &hurt_part : firing->hurt_part_when_fired ) {
            char_self.apply_damage( nullptr, bodypart_id( hurt_part.first ), hurt_part.second );
            char_self.add_msg_player_or_npc( _( "Your %s is hurt by the recoil!" ),
                                             _( "<npcname>'s %s is hurt by the recoil!" ),
                                             body_part_name_accusative( bodypart_id( hurt_part.first ) ) );
        }
    }

    if( firing != nullptr && !gun.has_flag( flag_WONT_TRAIN_MARKSMANSHIP ) ) {
        char_self.practice( skill_gun, ( hits + 1 ) * 5 );
    }
    const int practice_units = gun_skill == skill_launcher ? curshot : hits;
    char_self.practice( gun_skill, ( practice_units + 1 ) * 5 );

    if( curshot > 0 ) {
        ccb::sim::scripting::domain_script_port( char_self.world() ).dispatch_native_hook(
        "on_shoot", {
            { "character", static_cast<const Character *>( &char_self ) },
            { "weapon", static_cast<const item *>( &gun ) },
            {
                "target", ccb::sim::scripting::DomainCallbackPoint {
                    "bub_ms", tripoint_rel_ms( target.x(), target.y(), target.z() )
                }
            },
            { "shots", std::int64_t { curshot } }
        } );
    }
    if( !gun.is_gun() ) {
        return;
    }

    gun.set_var( "shot_counter", gun.get_var( "shot_counter", 0 ) + curshot );
    for( item *mod : ccb::domains::items::gunmods( gun ) ) {
        mod->set_var( "shot_counter", mod->get_var( "shot_counter", 0 ) + curshot );
    }
    add_msg_debug( debugmode::DF_RANGED, "off it, a delayed recoil: %d", delay );

    if( gun.has_flag( flag_RELOAD_AND_SHOOT ) ) {
        char_self.body_state().recoil = MAX_RECOIL;
    } else {
        if( !has_recoil_control ) {
            char_self.body_state().recoil += char_self.enchantment_cache->modify_value(
                                                 enchant_vals::mod::RECOIL_MODIFIER, delay );
        }
        if( is_mech_weapon ) {
            char_self.body_state().recoil = char_self.body_state().recoil / 2;
        }
        char_self.body_state().recoil += get_action_penalty( here, char_self, gun );
        char_self.body_state().recoil = std::min( MAX_RECOIL, char_self.body_state().recoil );
    }
    char_self.mark_aim_cache_dirty();
}

} // namespace

int ccb::domains::character::fire_gun_impl( Character &char_self, map &here,
        const tripoint_bub_ms &target, int shots, item &gun, item_location ammo,
        bool spend_attack_moves, int firing_rpm, bool spend_burst_moves,
        const std::vector<tripoint_bub_ms> *sweep_targets, bool protect_friendlies )
{
    if( !gun.is_gun() ) {
        debugmsg( "%s tried to fire non-gun (%s).", char_self.get_name(), gun.tname() );
        return 0;
    }
    if( gun.has_flag( flag_CHOKE ) &&
        !ccb::domains::items::ammo_effects( gun ).count( ammo_effect_SHOT ) ) {
        char_self.add_msg_if_player( _( "A shotgun equipped with choke cannot fire slugs." ) );
        return 0;
    }
    if( ccb::domains::items::ammo_required( gun ) > 0 && !gun.ammo_remaining() &&
        !ccb::domains::items::has_spent_chamber_casing( gun ) && !ammo ) {
        debugmsg( "%s is empty and has no ammo for reloading.", gun.tname() );
        return 0;
    }
    const bool is_mech_weapon = char_self.is_mounted() &&
                                char_self.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH );
    shots = cap_fire_gun_shots( char_self, here, gun, ammo, shots );
    if( shots <= 0 ) {
        debugmsg( "Attempted to fire zero or negative shots using %s", gun.tname() );
        return 0;
    }

    if( char_self.is_mounted() &&
        ccb::domains::character::get_steed_type( char_self ) == steed_type::ANIMAL ) {
        const riding_config &config = get_riding_config();
        char_self.practice( skill_swimming, config.ranged_practice );
        const time_duration practice_time = time_duration::from_seconds(
                                                config.proficiency_practice_seconds );
        char_self.practice_proficiency( config.mounted_combat_proficiency, practice_time );
        if( char_self.has_proficiency( config.mounted_combat_proficiency ) ) {
            char_self.practice_proficiency( config.mounted_ranged_proficiency, practice_time );
        }
    }

    bool bipod = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_MOUNTABLE,
                                            char_self.pos_bub( here ) ) ||
                 char_self.is_prone();
    if( !bipod ) {
        if( const optional_vpart_position vp = here.veh_at( char_self.pos_abs() ) ) {
            bipod = vp->vehicle().has_part( char_self.pos_abs(), "MOUNTABLE" );
        }
    }

    const skill_id gun_skill = ccb::domains::items::gun_skill( gun );
    const float gun_skill_level = char_self.get_skill_level( gun_skill );
    const double absorb = std::min( gun_skill_level, static_cast<float>( MAX_SKILL ) ) /
                          static_cast<double>( MAX_SKILL * 2 );
    std::optional<firearm_burst_recoil> recoil_control;
    if( firing_rpm > 0 && shots > 1 &&
        ( sweep_targets || ( !gun.has_flag( flag_VEHICLE ) && !char_self.is_fake() &&
                             !is_mech_weapon ) ) ) {
        recoil_control.emplace( ccb::domains::character::get_arm_str( char_self ), gun_skill_level,
                                firing_rpm );
    }
    double burst_recoil = 0.0;
    const itype_id gun_id = gun.typeId();
    const int attack_moves = spend_attack_moves
                             ? time_to_attack( char_self, *gun_id ) + action_time( char_self, gun ) : 0;
    const int reload_moves = reload_and_shoot_time( char_self, ammo );
    const int burst_speed = spend_burst_moves ? char_self.get_speed() : 0;
    add_msg_debug( debugmode::DF_RANGED, "Gun skill (%s) %g", gun_skill.c_str(),
                   char_self.get_skill_level( gun_skill ) );

    tripoint_bub_ms aim = target;
    int curshot = 0;
    std::chrono::steady_clock::time_point sound_burst_start;
    int hits = 0;
    int delay = 0;
    bool cycled_bolt = false;
    const islot_gun *const original_gun = gun.is_gun() ? gun.type->gun.get() : nullptr;
    const tripoint_bub_ms sweep_origin = char_self.pos_bub( here );
    while( curshot != shots ) {
        if( sweep_targets ) {
            aim = ( *sweep_targets )[curshot];
            if( !here.inbounds( aim ) || aim == sweep_origin || char_self.pos_bub( here ) != sweep_origin ) {
                break;
            }
        }
        if( !execute_single_gun_shot( char_self, here, gun, ammo, gun_id, aim, shots, firing_rpm,
                                      bipod, absorb, sweep_targets != nullptr, protect_friendlies,
                                      recoil_control, sound_burst_start, curshot, hits,
                                      burst_recoil, delay, cycled_bolt ) ) {
            break;
        }
    }
    if( curshot <= 0 ) {
        return 0;
    }

    finalize_fire_gun_burst( char_self, here, gun, original_gun, gun_skill, target, curshot, hits,
                             attack_moves, reload_moves, spend_burst_moves, firing_rpm, burst_speed,
                             is_mech_weapon, recoil_control.has_value(), burst_recoil, delay );
    return curshot;
}

void monster::emit_ranged_attack_event( const Character &attacker, const itype_id &weapon_id,
                                        const itype_id &ammo_id, const bool is_thrown ) const
{
    const cata::event e = cata::event::make<event_type::character_ranged_attacks_monster>(
                              attacker.getID(), weapon_id, ammo_id, is_thrown, type->id );
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send_with_talker(
            const_cast<Character *>( &attacker ),
            const_cast<monster *>( this ), e );
    }
}

void Character::emit_ranged_attack_event( const Character &attacker, const itype_id &weapon_id,
        const itype_id &ammo_id, const bool is_thrown ) const
{
    const cata::event e = cata::event::make<event_type::character_ranged_attacks_character>(
                              attacker.getID(), weapon_id, ammo_id, is_thrown, getID(), get_name() );
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send_with_talker(
            const_cast<Character *>( &attacker ),
            const_cast<Character *>( this ), e );
    }
}

void send_ranged_attack_event( Character &attacker, Creature &target,
                               const itype_id &weapon_id, const itype_id &ammo_id,
                               const bool is_thrown )
{
    target.emit_ranged_attack_event( attacker, weapon_id, ammo_id, is_thrown );
}

