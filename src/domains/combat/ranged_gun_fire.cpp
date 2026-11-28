#include "ranged.h"

#include "combat_internal.h"

#include "map_viewpoint.h"
#include "ranged_actions.h"
#include "sling.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <coordinates.h>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "ballistics.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h" // IWYU pragma: keep
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dispersion.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "explosion_light.h"
#include "flag.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_tname.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "math_defines.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/menus/panels.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vfx_emit.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"

static const ammo_effect_str_id ammo_effect_BLACKPOWDER( "BLACKPOWDER" );
static const ammo_effect_str_id ammo_effect_EMP( "EMP" );
static const ammo_effect_str_id ammo_effect_LASER( "LASER" );
static const ammo_effect_str_id ammo_effect_MATCHHEAD( "MATCHHEAD" );
static const ammo_effect_str_id ammo_effect_NON_FOULING( "NON_FOULING" );
static const ammo_effect_str_id ammo_effect_PLASMA( "PLASMA" );
static const fault_id fault_fail_to_feed( "fault_fail_to_feed" );
static const fault_id fault_gun_blackpowder( "fault_gun_blackpowder" );
static const fault_id fault_gun_chamber_spent( "fault_gun_chamber_spent" );
static const fault_id fault_gun_dirt( "fault_gun_dirt" );
static const fault_id fault_overheat_explosion( "fault_overheat_explosion" );
static const fault_id fault_overheat_forced_safety( "fault_overheat_forced_safety" );
static const fault_id fault_overheat_melting( "fault_overheat_melting" );
static const fault_id fault_overheat_safety( "fault_overheat_safety" );
static const fault_id fault_overheat_venting( "fault_overheat_venting" );
static const flag_id json_flag_BOLT_ACTION( "BOLT_ACTION" );
static const flag_id json_flag_LEVER_ACTION( "LEVER_ACTION" );
static const flag_id json_flag_PUMP_ACTION( "PUMP_ACTION" );
static const flag_id json_flag_SINGLE_ACTION( "SINGLE_ACTION" );
static const skill_id skill_gun( "gun" );
static const std::string gun_mechanical_simple( "gun_mechanical_simple" );

dispersion_sources ccb::domains::character::total_gun_dispersion( const Character &char_self,  const item &gun, double recoil,
        int spread )
{
    dispersion_sources dispersion = ccb::domains::character::get_weapon_dispersion( char_self,  gun );
    dispersion.add_range( recoil );
    dispersion.add_spread( spread );
    return dispersion;
}

int ccb::domains::character::gun_engagement_moves( const Character &char_self,  const item &gun, int target, int start,
                                     const Target_attributes &attributes )
{
    int mv = 0;
    double penalty = start;
    const aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( char_self,  gun );
    while( penalty > target ) {
        const double adj = ccb::domains::character::aim_per_move( char_self,  gun, penalty, attributes, aim_cache );
        if( adj <= MIN_RECOIL_IMPROVEMENT ) {
            break;
        }
        penalty -= adj;
        mv++;
    }

    return mv;
}


namespace ccb::internal::combat_split
{
int action_time( const Character &p, const itype &firing )
{
    float operation_time = 0.f;
    if( firing.has_flag( json_flag_LEVER_ACTION ) ) {
        // in moves, 0.8 seconds
        operation_time += 80.f;
    } else if( firing.has_flag( json_flag_SINGLE_ACTION ) ) {
        operation_time += 100.f;
    } else if( firing.has_flag( json_flag_PUMP_ACTION ) ) {
        operation_time += 120.f;
    } else if( firing.has_flag( json_flag_BOLT_ACTION ) ) {
        operation_time += 160.f;
    }

    // either 10 in gun skill, or 10 in marksmanship, or something in between would mitigate 50% of penalty
    const float operation_skill =
        std::min( p.get_skill_level( skill_gun ) + p.get_skill_level( firing.gun->skill_used ), 10.f );

    const float factor = 1.f - ( 0.05f * operation_skill );
    operation_time *= factor;

    add_msg_debug( debugmode::DF_RANGED, "operation time: %.0f", operation_time );

    return static_cast<int>( operation_time );
}
} // namespace ccb::internal::combat_split

bool ccb::domains::character::handle_gun_damage( Character &char_self,  item &it )
{
    // Below item (maximum dirt possible) should be greater than or equal to dirt range in item_group.cpp. Also keep in mind that monster drops can have specific ranges and these should be below the max!
    const double dirt_max_dbl = 10000;
    if( !it.is_gun() ) {
        debugmsg( "Tried to handle_gun_damage of a non-gun %s", it.tname() );
        return false;
    }

    // This causes subsequent rounds in a burst to fail if any of the shots apply a failure to feed error.
    if( ccb::domains::items::has_fault_of_type( it,  gun_mechanical_simple ) ) {
        return false;
    }

    int dirt = it.get_var( "dirt", 0 );
    int dirtadder = 0;
    double dirt_dbl = static_cast<double>( dirt );

    const auto &curammo_effects = ccb::domains::items::ammo_effects( it );
    const islot_gun &firing = *it.type->gun;
    // misfire chance based on dirt accumulation. Formula is designed to make chance of jam highly unlikely at low dirt levels, but levels increase geometrically as the dirt level reaches max (10,000). The number used is just a figure I found reasonable after plugging the number into excel and changing it until the probability made sense at high, medium, and low levels of dirt.
    if( !it.has_flag( flag_NEVER_JAMS ) &&
        x_in_y( dirt_dbl * dirt_dbl * dirt_dbl,
                1000000000000.0 ) ) {
        char_self.add_msg_player_or_npc(
            _( "Your %s misfires with a muffled click!" ),
            _( "<npcname>'s %s misfires with a muffled click!" ),
            it.tname() );
        // at high dirt levels the chance to misfire gets to significant levels. 10,000 is max and 7800 is quite high so above that the player gets some relief in the form of exchanging time for some dirt reduction. Basically jiggling the parts loose to remove some dirt and get a few more shots out.
        if( dirt_dbl >
            7800 ) {
            char_self.add_msg_player_or_npc(
                _( "Perhaps taking the ammo out of your %s and reloading will help." ),
                _( "Perhaps taking the ammo out of <npcname>'s %s and reloading will help." ),
                it.tname() );
        }
        return false;
    }

    // i am bad at math, so we will use vibes instead
    double gun_jam_chance = 0;
    int gun_damage = it.damage() / 1000.0;
    switch( gun_damage ) {
        case 0:
            gun_jam_chance = 0.0005 * firing.gun_jam_mult;
            break;
        case 1:
            gun_jam_chance = 0.03 * firing.gun_jam_mult;
            break;
        case 2:
            gun_jam_chance = 0.15 * firing.gun_jam_mult;
            break;
        case 3:
            gun_jam_chance = 0.45 * firing.gun_jam_mult;
            break;
        case 4:
            gun_jam_chance = 0.8 * firing.gun_jam_mult;
            break;
    }

    int mag_damage = 0;
    double mag_jam_chance = 0;
    if( ccb::domains::items::magazine_current( it ) ) {
        mag_damage = ccb::domains::items::magazine_current( it )->damage() / 1000.0;
        switch( mag_damage ) {
            case 0:
                mag_jam_chance = 0.00027 * ccb::domains::items::magazine_current( it )->type->magazine->mag_jam_mult;
                break;
            case 1:
                mag_jam_chance = 0.05 * ccb::domains::items::magazine_current( it )->type->magazine->mag_jam_mult;
                break;
            case 2:
                mag_jam_chance = 0.24 * ccb::domains::items::magazine_current( it )->type->magazine->mag_jam_mult;
                break;
            case 3:
                mag_jam_chance = 0.96 * ccb::domains::items::magazine_current( it )->type->magazine->mag_jam_mult;
                break;
            case 4:
                mag_jam_chance = 2.5 * ccb::domains::items::magazine_current( it )->type->magazine->mag_jam_mult;
                break;
        }
    }

    const double jam_chance = gun_jam_chance + mag_jam_chance;

    add_msg_debug( debugmode::DF_RANGED,
                   "Gun jam chance: %f\nMagazine jam chance: %f\nGun damage level: %d\nMagazine damage level: %d\nFail to feed chance: %f",
                   gun_jam_chance, mag_jam_chance, gun_damage, mag_damage, jam_chance );

    // Here we check if we're underwater and whether we should misfire.
    // As a result this causes no damage to the firearm, note that some guns are waterproof
    // and so are immune to this effect, note also that WATERPROOF_GUN status does not
    // mean the gun will actually be accurate underwater.
    int effective_durability = firing.durability;
    if( char_self.is_underwater() && !it.has_flag( flag_WATERPROOF_GUN ) && one_in( effective_durability ) ) {
        char_self.add_msg_player_or_npc( _( "Your %s misfires with a wet click!" ),
                               _( "<npcname>'s %s misfires with a wet click!" ),
                               it.tname() );
        return false;
        // Here we check for a chance for the weapon to suffer a mechanical malfunction.
        // Note that some weapons never jam up 'NEVER_JAMS' and thus are immune to this
        // effect as current guns have a durability between 5 and 9 this results in
        // a chance of mechanical failure between 1/(64*3) and 1/(1024*3) on any given shot.
        // the malfunction can't cause damage
    } else if( one_in( ( 2 << effective_durability ) * 3 ) && !it.has_flag( flag_NEVER_JAMS ) ) {
        char_self.add_msg_player_or_npc( _( "Your %s malfunctions!" ),
                               _( "<npcname>'s %s malfunctions!" ),
                               it.tname() );
        return false;

        // Chance for the weapon to suffer a failure, caused by the magazine size, quality, or condition
    } else if( x_in_y( jam_chance, 1 ) && !it.has_flag( flag_NEVER_JAMS ) &&
               !it.has_var( "u_know_round_in_chamber" ) ) {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s malfunctions!" ),
                               _( "<npcname>'s %s malfunctions!" ),
                               it.tname() );
        ccb::domains::items::set_random_fault_of_type( it,  gun_mechanical_simple );
        return false;

        // Here we check for a chance for attached mods to get damaged if they are flagged as 'CONSUMABLE'.
        // This is mostly for crappy handmade expedient stuff  or things that rarely receive damage during normal usage.
        // Default chance is 1/10000 unless set via json, damage is proportional to caliber(see below).
        // Can be toned down with 'consume_divisor.'

    } else if( it.has_flag( flag_CONSUMABLE ) && ccb::domains::items::ammo_data( it ) != nullptr &&
               !curammo_effects.count( ammo_effect_LASER ) &&
               !curammo_effects.count( ammo_effect_PLASMA ) && !curammo_effects.count( ammo_effect_EMP ) ) {
        int uncork = ( ( 10 * ccb::domains::items::ammo_data( it )->ammo->loudness )
                       + ( ccb::domains::items::ammo_data( it )->ammo->recoil / 2 ) ) / 100;
        uncork = std::pow( uncork, 3 ) * 6.5;
        for( item *mod : ccb::domains::items::gunmods( it ) ) {
            if( mod->has_flag( flag_CONSUMABLE ) ) {
                int dmgamt = uncork / mod->type->gunmod->consume_divisor;
                int modconsume = mod->type->gunmod->consume_chance;
                int initstate = it.damage();
                // fuzz damage if it's small
                if( dmgamt < 1000 ) {
                    dmgamt = rng( dmgamt, dmgamt + 200 );
                    // ignore damage if inconsequential.
                }
                if( dmgamt < 800 ) {
                    dmgamt = 0;
                }
                if( one_in( modconsume ) ) {
                    if( ccb::domains::items::mod_damage( *(mod),  dmgamt ) ) {
                        char_self.add_msg_player_or_npc( m_bad, _( "Your attached %s is destroyed by your shot!" ),
                                               _( "<npcname>'s attached %s is destroyed by their shot!" ),
                                               mod->tname() );
                        char_self.i_rem( mod );
                    } else if( it.damage() > initstate ) {
                        char_self.add_msg_player_or_npc( m_bad, _( "Your attached %s is damaged by your shot!" ),
                                               _( "<npcname>'s %s is damaged by their shot!" ),
                                               mod->tname() );
                    }
                }
            }
        }
    }
    if( ccb::domains::items::has_fault_flag( it,  "UNLUBRICATED" ) &&
        x_in_y( dirt_dbl, dirt_max_dbl ) ) {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s emits a grimace-inducing screech!" ),
                               _( "<npcname>'s %s emits a grimace-inducing screech!" ),
                               it.tname() );
        ccb::domains::items::inc_damage( it );
    }
    if( !it.has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ) {
        if( ccb::domains::items::has_ammo( it ) && ( ( ccb::domains::items::ammo_data( it )->ammo->recoil < ccb::domains::items::min_cycle_recoil( it ) ) ||
                               ( ccb::domains::items::has_fault_flag( it,  "BAD_CYCLING" ) && one_in( 16 ) ) ) &&
            ccb::domains::items::faults_potential( it ).count( fault_gun_chamber_spent ) ) {
            char_self.add_msg_player_or_npc( m_bad, _( "Your %s fails to cycle!" ),
                                   _( "<npcname>'s %s fails to cycle!" ),
                                   it.tname() );
            ccb::domains::items::ammo_data( it )->has_flag( flag_CASELESS_ROUNDS ) ? ccb::domains::items::set_fault( it,  fault_fail_to_feed ) :
              ccb::domains::items::set_fault( it,  fault_gun_chamber_spent );

            // Don't return false in this case; this shot happens, follow-up ones won't.
        }
        // These are the dirtying/fouling mechanics
        if( !curammo_effects.count( ammo_effect_NON_FOULING ) && !it.has_flag( flag_NON_FOULING ) ) {
            if( dirt < static_cast<int>( dirt_max_dbl ) ) {
                dirtadder = curammo_effects.count( ammo_effect_BLACKPOWDER ) * ( 200 -
                    firing.blackpowder_tolerance *
                    2 );
                // dirtadder is the dirt-increasing number for shots fired with gunpowder-based ammo. Usually dirt level increases by 1, unless it's blackpowder, in which case it increases by a higher number, but there is a reduction for blackpowder resistance of a weapon.
                if( dirtadder < 0 ) {
                    dirtadder = 0;
                }
                // in addition to increasing dirt level faster, regular gunpowder fouling is also capped at 7,150, not 10,000. So firing with regular gunpowder can never make the gun quite as bad as firing it with black gunpowder. At 7,150 the chance to jam is significantly lower (though still significant) than it is at 10,000, the absolute cap.
                if( curammo_effects.count( ammo_effect_BLACKPOWDER ) ||
                    dirt < 7150 ) {
                    it.set_var( "dirt", std::min( static_cast<int>( dirt_max_dbl ), dirt + dirtadder + 1 ) );
                }
            }
            dirt = it.get_var( "dirt", 0 );
            dirt_dbl = static_cast<double>( dirt );
            if( dirt > 0 && !ccb::domains::items::has_fault_flag( it,  "NO_DIRTYING" ) ) {
                ccb::domains::items::set_fault( it,  fault_gun_dirt );
            }
            if( dirt > 0 && curammo_effects.count( ammo_effect_BLACKPOWDER ) ) {
                ccb::domains::items::remove_fault( it,  fault_gun_dirt );
                ccb::domains::items::set_fault( it,  fault_gun_blackpowder );
            }
            // end fouling mechanics
        }
    }
    // chance to damage gun due to high levels of dirt. Very unlikely, especially at lower levels and impossible below 5,000. Lower than the chance of a jam at the same levels. 555555... is an arbitrary number that I came up with after playing with the formula in excel. It makes sense at low, medium, and high levels of dirt.
    // if you have a bullet loaded with match head powder this can happen randomly at any time. The chances are about the same as a recycled ammo jamming the gun
    if( ( dirt_dbl > 5000 && x_in_y( dirt_dbl * dirt_dbl * dirt_dbl, 5555555555555 ) ) ||
        ( curammo_effects.count( ammo_effect_MATCHHEAD ) && one_in( 256 ) ) ) {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s is damaged by the high pressure!" ),
                               _( "<npcname>'s %s is damaged by the high pressure!" ),
                               it.tname() );
        // Don't increment until after the message
        ccb::domains::items::inc_damage( it );
    }

    if( it.has_var( "u_know_round_in_chamber" ) ) {
        it.erase_var( "u_know_round_in_chamber" );
    }

    return true;
}

bool ccb::domains::character::handle_gun_overheat( Character &char_self,  item &it )
{
    double overheat_modifier = 0;
    float overheat_multiplier = 1.0f;
    double heat_modifier = 0;
    float heat_multiplier = 1.0f;
    for( const item *mod : ccb::domains::items::gunmods( it ) ) {
        overheat_modifier += mod->type->gunmod->overheat_threshold_modifier;
        overheat_multiplier *= mod->type->gunmod->overheat_threshold_multiplier;
        heat_modifier += mod->type->gunmod->heat_per_shot_modifier;
        heat_multiplier *= mod->type->gunmod->heat_per_shot_multiplier;
    }
    double heat = it.get_var( "gun_heat", 0.0 );
    double heat_for_shot = std::max( ( it.type->gun->heat_per_shot * heat_multiplier ) +
                                     heat_modifier, 0.0 );
    double threshold = std::max( ( it.type->gun->overheat_threshold * overheat_multiplier ) +
                                 overheat_modifier, 5.0 );
    const islot_gun &gun_type = *it.type->gun;

    if( threshold < 0.0 ) {
        return true;
    }

    // Forced safety completely prevents other failures.  The gun still fires the shot that triggers the safety.
    if( ( ccb::domains::items::faults_potential( it ).count( fault_overheat_forced_safety ) &&
          heat + heat_for_shot > threshold ) ) {
        ccb::domains::items::set_fault( it,  fault_overheat_safety );
        it.set_var( "gun_heat", heat + heat_for_shot );
        return true;
    }

    if( heat > threshold ) {
        if( ccb::domains::items::faults_potential( it ).count( fault_overheat_safety ) && !one_in( gun_type.durability ) ) {
            char_self.add_msg_if_player( m_bad,
                               _( "Your %s displays a warning sequence as its active cooling cycle engages." ),
                               it.tname() );
            ccb::domains::items::set_fault( it,  fault_overheat_safety );
            return false;
        }

        //Overall the durability of the gun greatly conditions what sort of failures are possible.
        //A durability above 8 prevents the most serious failures
        int fault_roll = rng( 5, 15 ) - gun_type.durability;
        if( ccb::domains::items::faults_potential( it ).count( fault_overheat_explosion ) && fault_roll > 9 ) {
            char_self.add_msg_if_player( m_bad,
                               _( "Your %s revs and chokes violently as its internal containment fields detune!" ),
                               it.tname() );
            char_self.add_msg_if_player( m_bad, _( "Your %s detonates!" ),
                               it.tname() );
            ccb::domains::items::set_fault( it,  fault_overheat_melting );
            explosion_handler::explosion( (&char_self), char_self.pos_bub(), 1200, 0.4 );
            return false;
        } else if( ccb::domains::items::faults_potential( it ).count( fault_overheat_melting ) && fault_roll > 6 ) {
            char_self.add_msg_if_player( m_bad, _( "Acrid smoke pours from your %s as its internals fuse together." ),
                               it.tname() );
            ccb::domains::items::set_fault( it,  fault_overheat_melting );
            return false;
        } else if( ccb::domains::items::faults_potential( it ).count( fault_overheat_venting ) && fault_roll > 2 ) {
            map &here = get_map();
            char_self.add_msg_if_player( m_bad,
                               _( "The cooling system of your %s chokes and vents a dense cloud of superheated coolant." ),
                               it.tname() );
            for( int i = 0; i < 3; i++ ) {
                here.add_field( char_self.pos_bub() + point( rng( -1, 1 ), rng( -1, 1 ) ), field_type_id( "fd_nuke_gas" ),
                                3 );
            }
            it.set_var( "gun_heat", heat - gun_type.cooling_value * 4.0 );
            return false;
        }
    }
    it.set_var( "gun_heat", heat + heat_for_shot );
    return true;
}

namespace ccb::internal::combat_split
{

int get_action_penalty( const map &here, const Character &guy, const item &gun )
{
    // skip action penalty if we do not have any more rounds to load
    if( ccb::domains::items::shots_remaining( gun,  here, &guy ) == 0 ) {
        return 0;
    }

    float action_penalty = 0;

    if( gun.has_flag( json_flag_LEVER_ACTION ) ) {
        action_penalty += 800.f;
    } else if( gun.has_flag( json_flag_SINGLE_ACTION ) ) {
        action_penalty += 1000.f;
    } else if( gun.has_flag( json_flag_PUMP_ACTION ) ) {
        action_penalty += 1200.f;
    } else if( gun.has_flag( json_flag_BOLT_ACTION ) ) {
        action_penalty += 1600.f;
    }

    // for higher calibers, the penalty doesn't matter that much,
    // their recoil is already hard enough they have to effectively re-aim from scratch every time
    action_penalty = std::max( action_penalty - ccb::domains::items::gun_recoil( gun,  guy ), 0.f );

    if( action_penalty == 0.f ) {
        return 0;
    }

    // either 12 in marksmanship, or 12 in skill the gun uses, or something in between, would mitigate 80% of penalty
    const float action_skill =
        std::min( guy.get_skill_level( skill_gun ) + guy.get_skill_level( ccb::domains::items::gun_skill( gun ) ), 12.f );

    const float factor = 1.f - ( 0.067f * action_skill );
    action_penalty *= factor;

    add_msg_debug( debugmode::DF_RANGED, "action_penalty: %.0f", action_penalty );

    return action_penalty;
}

int roll_firearm_burst_rounds( const Character &shooter, const item &gun, int estimate )
{
    const auto [minimum, maximum] = firearm_burst_round_range( estimate,
        shooter.get_skill_level( ccb::domains::items::gun_skill( gun ) ) );
    return minimum == maximum ? minimum : rng( minimum, maximum );
}

} // namespace ccb::internal::combat_split

using ccb::internal::combat_split::roll_firearm_burst_rounds;

void npc::pretend_fire( const gun_mode &mode, int burst_rounds )
{
    if( !mode || mode.melee() ) {
        return;
    }
    item &gun = *mode.target;
    map &here = get_map();
    const bool selected_burst = mode.full_auto() && burst_rounds > 0;
    const bool timed_burst = mode.fixed_burst() || selected_burst;
    const int planned = selected_burst ? roll_firearm_burst_rounds( *this, gun, burst_rounds )
                        : mode.start_firing( calendar::turn );
    const int shots = timed_burst ? std::min( planned, ccb::domains::items::shots_remaining( gun,  here, this ) ) : planned;
    if( mode.full_auto() && !selected_burst ) {
        set_moves( std::min( get_moves(), 0 ) );
    }
    if( shots <= 0 ) {
        return;
    }
    int curshot = 0;
    if( one_in( 50 ) ) {
        add_msg_if_player_sees( *this, m_info, _( "%s shoots something." ), disp_name() );
    }
    while( curshot != shots ) {
        if( ccb::domains::items::uses_firing_requirements( gun ) ) {
            if( ccb::domains::items::consume_one_shot( gun,  here, pos_bub( here ), this ) != 1 ) {
                debugmsg( "Unexpected shortage of ammo whilst firing %s", gun.tname().c_str() );
                break;
            }
        } else {
            const int required = ccb::domains::items::ammo_required( gun );
            if( ccb::domains::items::ammo_consume( gun,  required, pos_bub(), this ) != required ) {
                debugmsg( "Unexpected shortage of ammo whilst firing %s", gun.tname().c_str() );
                break;
            }
        }

        item *weapon = &gun;
        const item::sound_data data = ccb::domains::items::gun_noise( *(weapon),  shots > 1 );

        add_msg_if_player_sees( *this, m_warning, _( "You hear %s." ), data.sound );
        curshot++;
        if( mode.rpm == 0 ) {
            mod_moves( -get_speed() );
        }
    }
    if( timed_burst ) {
        mod_moves( -firearm_burst_move_cost( std::max( 1, curshot ), mode.rpm, get_speed() ) );
        body_state_.recoil = MAX_RECOIL;
    }
}

bool prepare_gun_to_fire( Character &who, item &it )
{

    if( ccb::domains::items::has_fault_flag( it,  "RUINED_GUN" ) ) {
        who.add_msg_if_player( m_bad, _( "Your %s is little more than an awkward club now." ), it.tname() );
        return false;
    }

    // if it's a simple fault, character can try to fix it on the fly
    if( faults::random_of_type_item_has( it, gun_mechanical_simple ) != fault_id::NULL_ID() ) {
        // fixing fault should cost more than 1 second
        // but until game running the next activity actor without ever verifying
        // was the previous one successful or not will be resolved,
        // it would be safer to limit it somewhat
        who.mod_moves( -who.get_speed() );
        who.body_state().recoil = MAX_RECOIL;
        if( ccb::domains::items::has_fault( it,  fault_fail_to_feed ) ) {
            who.add_msg_if_player( m_good,
                                   _( "You manually cycle your %s, and load a new round." ),
                                   it.tname() );
            ccb::domains::items::remove_fault( it,  fault_fail_to_feed );
            it.set_var( "u_know_round_in_chamber", true );
        } else if( one_in( std::max( 7.0f,
                                     ( 15.0f - ( 4.0f * who.get_skill_level( skill_gun ) ) ) ) ) ) {
            who.add_msg_if_player( m_good,
                                   _( "Your %s has some mechanical malfunction.  You tried to quickly fix it, and it works now!" ),
                                   it.tname() );
            ccb::domains::items::remove_single_fault_of_type( it,  gun_mechanical_simple );
            it.set_var( "u_know_round_in_chamber", true );
        } else {
            who.add_msg_if_player( m_bad,
                                   _( "Your %s has some mechanical malfunction.  You tried to quickly fix it, but failed!" ),
                                   it.tname() );
            return false;
        }
    }

    if( ccb::domains::items::has_fault_flag( it,  "OVERHEATED_GUN" ) ) {
        who.add_msg_if_player( m_warning,
                               _( "Your %s status screen indicates the gun is venting." ), it.tname() );
        return false;
    }

    return true;
}

std::pair<int, int> firearm_burst_round_range( int rounds, float skill )
{
    const float level = std::clamp( skill, 0.0f, static_cast<float>( MAX_SKILL ) );
    // A beginner can miss their estimate by about 30%. A master releases exactly on time.
    const int spread = static_cast<int>( std::lround( rounds * 0.3f *
        ( static_cast<float>( MAX_SKILL ) - level ) / ( MAX_SKILL - 1 ) ) );
    return { std::max( min_firearm_burst_rounds, rounds - spread ),
             std::min( max_firearm_burst_rounds, rounds + spread ) };
}

int firearm_burst_move_cost( int rounds, int rpm, int moves_per_second )
{
    if( rounds <= 0 || rpm <= 0 ) {
        return 0;
    }
    const int64_t scaled_rounds = static_cast<int64_t>( rounds ) * to_seconds<int>( 1_minutes ) *
                                  std::max( 1, moves_per_second );
    return static_cast<int>( std::min<int64_t>( ( scaled_rounds + rpm - 1 ) / rpm,
            std::numeric_limits<int>::max() ) );
}

bool select_full_auto_mode( item &gun )
{
    if( const gun_mode current = ccb::domains::items::gun_current_mode( gun ); current && current.full_auto() ) {
        return true;
    }
    for( const auto &[id, mode] : ccb::domains::items::gun_all_modes( gun ) ) {
        if( mode.full_auto() && !mode.melee() && ccb::domains::items::gun_set_mode( gun,  id ) ) {
            return true;
        }
    }
    return false;
}

