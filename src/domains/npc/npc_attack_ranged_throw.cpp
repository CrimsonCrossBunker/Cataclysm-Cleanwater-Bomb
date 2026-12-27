#include "domains/npc/npc_attack.h"
#include "domains/npc/npc_attack_internal.h"
#include "domains/systems/cata_assert.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/combat/ranged_actions.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );

namespace
{

enum class npc_gun_range : int {
    CLOSE = 1,
    MEDIUM,
    LONG
};

} // namespace

static npc_gun_range npc_gun_distance( const npc &source, const item &weapon, int distance )
{
    const float skill = std::clamp( source.get_skill_level( ccb::domains::items::gun_skill( weapon ) ),
                                    0.0f, static_cast<float>( MAX_SKILL ) );
    // At maximum skill, the close and medium bands end at 4 and 12 tiles.
    const int close = 1 + static_cast<int>( 3 * skill / MAX_SKILL );
    const int medium = 4 + static_cast<int>( 8 * skill / MAX_SKILL );
    if( distance <= close ) {
        return npc_gun_range::CLOSE;
    }
    return distance <= medium ? npc_gun_range::MEDIUM : npc_gun_range::LONG;
}

// Zero selects the existing per-second full-auto allowance.
static int npc_burst_estimate( burst_rule rule, npc_gun_range range )
{
    switch( rule ) {
        case burst_rule::SHORT:
            return short_firearm_burst_rounds;
        case burst_rule::LONG:
            return 7;
        case burst_rule::FULL_AUTO:
            return 0;
        case burst_rule::ADAPTIVE:
            switch( range ) {
                case npc_gun_range::CLOSE:
                    return 0;
                case npc_gun_range::MEDIUM:
                    return 7;
                case npc_gun_range::LONG:
                    return short_firearm_burst_rounds;
            }
    }
    return 0;
}

void npc_attack_gun::use( npc &source, const tripoint_bub_ms &location ) const
{
    if( !source.is_wielding( gun ) ) {
        if( !source.wield( gun ) ) {
            debugmsg( "ERROR: npc tried to equip a weapon it couldn't wield" );
            source.move_pause();
        }
        return;
    }

    if( !ccb::domains::items::gun_set_mode( gun,  mode_id ) ) {
        source.move_pause();
        return;
    }
    const gun_mode mode = ccb::domains::items::gun_current_mode( gun );
    if( !ccb::domains::items::ammo_sufficient( *( mode ),  &source ) ) {
        // todo: make gun an item_location instead of getting wielded item here
        // but since wielding is required before this, it should be fine
        source.do_reload( source.get_wielded_item() );
        add_msg_debug( debugmode::debug_filter::DF_NPC, "%s is reloading %s", source.disp_name(),
                       gun.display_name() );
        return;
    }

    ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    if( npc_attack_detail::has_obstruction( rt->current_map(), *rt->creatures(), source.pos_bub(),
                                            location, false ) ||
        ( source.rules.has_flag( ally_rule::avoid_friendly_fire ) &&
          !source.wont_hit_friend( location, *gunmode, false ) ) ) {
        if( npc_attack_detail::can_move( source ) ) {
            source.avoid_friendly_fire();
        } else {
            source.move_pause();
        }
        return;
    }

    source.autonomous_announce( "attack", _( "I'll cover you with my gun." ) );
    map &here = rt->current_map();
    const auto sweep = mode.full_auto() && !source.is_hallucination() &&
                       ( !source.is_player_ally() || source.rules.allow_sweep ) &&
                       max_aoe_size( ccb::domains::items::ammo_effects( *( mode ) ) ) == 0 &&
                       !ccb::domains::items::ammo_effects( *( mode ) ).count( ammo_effect_BOUNCE )
                       ? find_firearm_sweep( source, here, location, ccb::domains::items::gun_range( *( mode ),  &source ),
                               mode.rpm,
                               ccb::domains::items::shots_remaining( *( mode ),  here, &source ) )
                       : std::nullopt;
    const tripoint_bub_ms aim_location = sweep ? sweep->start : location;
    int burst_rounds = 0;
    if( mode.rpm > 0 ) {
        const npc_gun_range range = npc_gun_distance( source, *mode,
                                    rl_dist( source.pos_bub(), location ) );
        if( mode.full_auto() ) {
            burst_rounds = npc_burst_estimate( source.rules.burst, range );
        }
        if( sweep || mode.fixed_burst() || burst_rounds > 0 ) {
            std::optional<tripoint_bub_ms> previous;
            if( source.mind().last_target_pos ) {
                previous = here.get_bub( *source.mind().last_target_pos );
            }
            source.body_state().recoil = aim_turning_recoil( source, source.pos_bub(), previous, aim_location );
            source.mind().last_target_pos = here.get_abs( aim_location );

            const std::vector<aim_type> aims = ccb::domains::character::get_aim_types( source,  *mode );
            // Some sights have identical thresholds, so the shared list may omit a preset.
            const aim_type &aim = aims[std::min( static_cast<std::size_t>( range ), aims.size() - 1 )];
            if( !aim_gun_until_threshold( source, *mode, aim_location, aim.threshold ) ||
                source.get_moves() <= 0 ) {
                return;
            }
        } else {
            source.mind().last_target_pos = here.get_abs( location );
        }
    } else {
        const Target_attributes target( source.world(), source.pos_bub(), location );
        const aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( source,  gun );
        // Only aim if we aren't in risk of being hit.
        if( target.range > 1 &&
            ccb::domains::character::aim_per_move( source,  gun, source.body_state().recoil, target,
                    aim_cache ) > 0 &&
            source.confident_gun_mode_range( gunmode, source.body_state().recoil ) < target.range ) {
            add_msg_debug( debugmode::debug_filter::DF_NPC, "%s is aiming", source.disp_name() );
            source.aim( target );
            return;
        }
    }

    const int moves = source.get_moves();
    if( source.is_hallucination() ) {
        source.pretend_fire( mode, burst_rounds );
    } else if( sweep ) {
        ccb::domains::character::fire_gun_sweep( source,  here, *sweep, mode,
                ccb::domains::items::shots_remaining( *( mode ),  here, &source ), true );
    } else {
        source.fire_gun( here, location, mode, item_location(), burst_rounds );
    }
    if( source.get_moves() == moves ) {
        source.set_moves( 0 );
    }
    add_msg_debug( debugmode::debug_filter::DF_NPC, "%s fires %s", source.disp_name(),
                   gun.display_name() );
}

bool npc_attack_gun::can_use( const npc &source ) const
{
    return ( source.is_wielding( gun ) || source.can_wield( gun ).success() ) &&
           ccb::domains::items::ammo_sufficient( *( gunmode ),  &source ) &&
           ( gunmode.rpm > 0 || gunmode.shots_available( calendar::now( source.world() ) ) > 0 );
}

int npc_attack_gun::base_time_penalty( const npc &source ) const
{
    const item &weapon = *gunmode;
    int time_penalty = 0;
    if( !source.is_wielding( gun ) ) {
        time_penalty += npc_attack_constants::base_time_penalty;
    }
    // we want the need to reload a gun cumulative with needing to wield the gun
    if( !ccb::domains::items::ammo_sufficient( weapon,  &source ) ) {
        time_penalty += npc_attack_constants::base_time_penalty;
    }
    return time_penalty;
}

tripoint_range<tripoint_bub_ms> npc_attack_gun::targetable_points( const npc &source ) const
{
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    return here.points_in_radius( source.pos_bub(), ccb::domains::items::gun_range( *( gunmode ),
                                  &source ) );
}

std::vector<tripoint_bub_ms> npc_attack_gun::targetable_creatures( const npc &source ) const
{
    const auto bounds = targetable_points( source );
    const tripoint_bub_ms minimum = bounds.min();
    const tripoint_bub_ms maximum = bounds.max();
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &tracker = *rt->creatures();
    std::vector<tripoint_bub_ms> positions;
    const auto &monsters = tracker.get_monsters_list();
    if( bounds.size() <= monsters.size() + 1 ) {
        // Tiny ranges in dense crowds are cheaper to scan than the whole creature list.
        for( const tripoint_bub_ms &p : bounds ) {
            if( tracker.creature_at( p ) ) {
                positions.push_back( p );
            }
        }
        return positions;
    }
    const auto consider = [&]( const Creature & critter ) {
        const tripoint_bub_ms p = critter.pos_bub();
        if( p.x() < minimum.x() || p.x() > maximum.x() ||
            p.y() < minimum.y() || p.y() > maximum.y() ||
            p.z() < minimum.z() || p.z() > maximum.z() || critter.is_dead_state() ) {
            return;
        }
        // Preserve the original tracker lookup, including riders and hallucination filtering.
        if( tracker.creature_at( p ) ) {
            positions.push_back( p );
        }
    };
    for( const auto &mon : monsters ) {
        if( mon ) {
            consider( *mon );
        }
    }
    for( const npc &person : tracker.all_npcs() ) {
        consider( person );
    }
    cata_assert( rt->primary_character() != nullptr );
    consider( rt->player() );
    // Equal attack scores retain the original x-then-y-then-z tile traversal order.
    std::sort( positions.begin(), positions.end(), []( const tripoint_bub_ms & a,
    const tripoint_bub_ms & b ) {
        if( a.z() != b.z() ) {
            return a.z() < b.z();
        }
        return a.y() != b.y() ? a.y() < b.y() : a.x() < b.x();
    } );
    positions.erase( std::unique( positions.begin(), positions.end() ), positions.end() );
    return positions;
}

npc_attack_rating npc_attack_gun::evaluate(
    const npc &source, const Creature *target ) const
{
    npc_attack_rating effectiveness( std::nullopt, source.pos_bub() );
    if( !can_use( source ) ) {
        return effectiveness;
    }
    const int time_penalty = base_time_penalty( source );
    for( const tripoint_bub_ms &point : targetable_creatures( source ) ) {
        npc_attack_rating evaluated = evaluate_tripoint( source, target, point );
        evaluated -= time_penalty;
        if( evaluated > effectiveness ) {
            effectiveness = evaluated;
        }
    }
    return effectiveness;
}

std::vector<npc_attack_rating> npc_attack_gun::all_evaluations( const npc &source,
        const Creature *target ) const
{
    std::vector<npc_attack_rating> effectiveness;
    if( !can_use( source ) ) {
        return effectiveness;
    }
    const int time_penalty = base_time_penalty( source );
    const auto positions = targetable_creatures( source );
    effectiveness.reserve( positions.size() );
    for( const tripoint_bub_ms &point : positions ) {
        npc_attack_rating evaluated = evaluate_tripoint( source, target, point );
        evaluated -= time_penalty;
        effectiveness.push_back( evaluated );
    }
    return effectiveness;
}

npc_attack_rating npc_attack_gun::evaluate_tripoint(
    const npc &source, const Creature *target, const tripoint_bub_ms &location ) const
{
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    const creature_tracker &creatures = *rt->creatures();
    const Creature *critter = creatures.creature_at( location );
    if( !critter || !source.sees( here, *critter ) ||
        source.attitude_to( *critter ) != Creature::Attitude::HOSTILE ) {
        return npc_attack_rating( std::nullopt, location );
    }
    const item *weapon = gunmode.target;
    const int distance = rl_dist( source.pos_bub(), location );
    if( distance > ccb::domains::items::gun_range( *( weapon ),  &source ) ) {
        return npc_attack_rating( std::nullopt, location );
    }
    const bool avoids_friendly_fire = source.rules.has_flag( ally_rule::avoid_friendly_fire );
    const bool obstructed = npc_attack_detail::has_obstruction( here, creatures, source.pos_bub(),
                            location,
                            avoids_friendly_fire ) ||
                            ( avoids_friendly_fire && !source.wont_hit_friend( location, *weapon, false ) );
    // An immobile shooter cannot resolve a blocked firing lane by sidestepping.
    if( obstructed && !npc_attack_detail::can_move( source ) ) {
        return npc_attack_rating( std::nullopt, location );
    }
    const int burst = gunmode.full_auto()
                      ? npc_burst_estimate( source.rules.burst, npc_gun_distance( source, *weapon, distance ) )
                      : 0;
    const int rounds = burst > 0 ? burst : gunmode.shots_available( calendar::now( source.world() ) );
    const int shots = std::min( rounds, ccb::domains::items::shots_remaining( *( weapon ), here,
                                &source ) );
    if( shots <= 0 ) {
        return npc_attack_rating( std::nullopt, location );
    }
    const double damage = npc_attack_detail::damage_after_armor( ccb::domains::items::gun_damage( *
                          ( weapon ) ), *critter ) * shots;
    const int aim_recoil = ccb::domains::character::most_accurate_aiming_method_limit( source,
                           *weapon );
    const double hit = npc_autonomy::hit_estimate( distance,
                       source.confident_gun_mode_range( gunmode, aim_recoil ), critter->ranged_target_size() );
    // One native aim calculation, rather than simulating every aiming move per candidate.
    const Target_attributes attributes( source.world(), source.pos_bub(), location );
    const aim_mods_cache cache = ccb::domains::character::gen_aim_mods_cache( source,  *weapon );
    const int starting_recoil = source.is_wielding( gun ) ? source.body_state().recoil : MAX_RECOIL;
    const double gain = ccb::domains::character::aim_per_move( source,  *weapon, starting_recoil,
                        attributes, cache );
    const bool needs_aim = distance > 1 &&
                           source.confident_gun_mode_range( gunmode, starting_recoil ) < distance;
    const int aim_moves = needs_aim && gain > MIN_RECOIL_IMPROVEMENT ?
                          std::clamp( static_cast<int>( std::ceil( std::max( 0, starting_recoil - aim_recoil ) /
                                      gain ) ), 0, 300 ) : 0;
    const int preparation = aim_moves + ( source.is_wielding( gun ) ? 0 : 100 );
    const int approach_moves = std::max( 0, distance - 2 ) * 100 * std::max( 1, source.get_speed() ) /
                               std::max( 1, critter->get_speed() );
    const int firing_moves = 100 + std::max( 0, shots - 1 ) * 10;
    const int exposure = std::max( 0, preparation + firing_moves - approach_moves );
    double potential = npc_autonomy::attack_utility( damage, hit, preparation + firing_moves,
                       critter->get_hp(), source.autonomous_reserved_damage( *critter ), exposure );
    if( obstructed ) {
        potential *= 0.25;
    }
    if( damage * hit >= critter->get_hp() ) {
        potential *= npc_attack_constants::kill_modifier;
    }
    if( target == critter ) {
        potential *= npc_attack_constants::target_modifier;
    }
    return npc_attack_rating( static_cast<int>( std::round( potential ) ), location,
                              static_cast<int>( std::round( damage * hit ) ) );
}

void npc_attack_throw::use( npc &source, const tripoint_bub_ms &location ) const
{
    const item_location wielded_item = source.get_wielded_item();
    const bool keep_wielded = wielded_item && !source.is_wielding( thrown_item ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );

    if( !source.is_wielding( thrown_item ) && !keep_wielded ) {
        if( !source.wield( thrown_item ) ) {
            debugmsg( "ERROR: npc tried to equip a weapon it couldn't wield" );
            source.move_pause();
        }
        return;
    }

    ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    if( npc_attack_detail::has_obstruction( rt->current_map(), *rt->creatures(), source.pos_bub(),
                                            location, false ) ||
        ( source.rules.has_flag( ally_rule::avoid_friendly_fire ) &&
          !source.wont_hit_friend( location, thrown_item, true ) ) ) {
        if( npc_attack_detail::can_move( source ) && source.current_target() != nullptr ) {
            source.avoid_friendly_fire();
        } else {
            source.move_pause();
        }
        return;
    }

    const character_action_guard lifetime( source );
    map &here = rt->current_map();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = source.pos_abs();
    const tripoint_abs_ms destination = here.get_abs( location );
    if( keep_wielded ) {
        add_msg_debug( debugmode::debug_filter::DF_NPC, "%s throws the %s with the %s",
                       source.disp_name(), thrown_item.display_name(),
                       wielded_item->display_name() );
    } else {
        add_msg_debug( debugmode::debug_filter::DF_NPC, "%s throws the %s", source.disp_name(),
                       thrown_item.display_name() );
    }

    item thrown;
    if( thrown_item.count_by_charges() && thrown_item.charges > 1 ) {
        thrown = thrown_item;
        ccb::domains::items::mod_charges( thrown_item,  -1 );
        thrown.charges = 1;
    } else {
        thrown = keep_wielded ? source.i_rem( &thrown_item ) : source.remove_weapon();
    }
    if( !context || thrown.is_null() ) {
        source.move_pause();
        return;
    }
    // Removing a wielded item emits an event that may retire or move the NPC.
    if( lifetime && rt->active_map_context() != nullptr &&
        context.get() == &rt->current_map() && source.pos_abs() == origin &&
        context->inbounds( destination ) ) {
        source.throw_item( context->get_bub( destination ), thrown );
    } else if( context->inbounds( origin ) ) {
        context->add_item_or_charges( context->get_bub( origin ), std::move( thrown ) );
    }
}

bool npc_attack_throw::can_use( const npc &source ) const
{
    // Don't throw anything if we're hallucination
    // TODO: make an analogue of pretend_fire function
    if( source.is_hallucination() ) {
        return false;
    }

    const item_location wielded_item = source.get_wielded_item();
    const bool keep_wielded = wielded_item && !source.is_wielding( thrown_item ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );
    if( !source.is_wielding( thrown_item ) && !keep_wielded &&
        !source.can_wield( thrown_item ).success() ) {
        return false;
    }

    item single_item( thrown_item );
    if( single_item.count_by_charges() ) {
        single_item.charges = 1;
    }

    // Always allow throwing items that are flagged as throw now to
    // get rid of dangerous items ASAP, even if ranged attacks aren't allowed
    if( thrown_item.has_flag( flag_NPC_THROW_NOW ) ) {
        return true;
    }

    if( source.is_player_ally() && !source.rules.has_flag( ally_rule::use_guns ) ) {
        return false;
    }

    // Items flagged as NPC_THROWN are always allowed
    if( thrown_item.has_flag( flag_NPC_THROWN ) ) {
        return true;
    }

    bool throwable = ccb::domains::character::throw_range( source,  single_item ) > 0 &&
                     !source.is_worn( thrown_item ) &&
                     !thrown_item.has_flag( flag_NPC_ACTIVATE );
    throwable = throwable && !thrown_item.is_gun() && !thrown_item.is_armor() &&
                !thrown_item.is_comestible() && !thrown_item.is_magazine() && !thrown_item.is_tool();
    // TODO: Better choose what should be thrown
    return throwable;
}

int npc_attack_throw::base_penalty( const npc &source ) const
{
    item single_item( thrown_item );
    if( single_item.count_by_charges() ) {
        single_item.charges = 1;
    }
    const item_location wielded_item = source.get_wielded_item();
    const bool keep_wielded = wielded_item && !source.is_wielding( thrown_item ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );
    const int time_penalty = ( source.is_wielding( single_item ) || keep_wielded ) ? 0 :
                             npc_attack_constants::base_time_penalty;

    return time_penalty;
}

tripoint_range<tripoint_bub_ms> npc_attack_throw::targetable_points( const npc &source ) const
{
    item single_item( thrown_item );
    if( single_item.count_by_charges() ) {
        single_item.charges = 1;
    }
    const int range = ccb::domains::character::throw_range( source,  single_item );
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    return here.points_in_radius( source.pos_bub(), range );
}

npc_attack_rating npc_attack_throw::evaluate(
    const npc &source, const Creature *target ) const
{
    npc_attack_rating effectiveness( std::nullopt, source.pos_bub() );
    if( !can_use( source ) ) {
        // please don't throw your pants...
        return effectiveness;
    }
    const bool throw_now = thrown_item.has_flag( flag_NPC_THROW_NOW );
    if( !throw_now ) {
        const temp_crafting_inventory &available_weapons = source.crafting_inventory( tripoint_bub_ms::zero,
                -1 );
        if( &thrown_item == best_weapon &&
            available_weapons.amount_of( thrown_item.typeId() ) <= 1 &&
            available_weapons.charges_of( thrown_item.typeId() ) <= 1 ) {
            // Don't throw if it's the best individual killy-thing we've got.
            // A live explosive must still leave our hands immediately.
            return effectiveness;
        }
    }
    const int penalty = base_penalty( source );
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &potential : targetable_points( source ) ) {

        // hot potato! HOT POTATO!
        // Calculated for all targetable points, not just those with targets
        if( throw_now ) {
            const npc_attack_rating candidate = evaluate_tripoint( source, target, potential );
            if( candidate > effectiveness ) {
                effectiveness = candidate;
            }
            continue;
        }

        if( Creature *critter = creatures.creature_at( potential ) ) {
            if( source.attitude_to( *critter ) != Creature::Attitude::HOSTILE ) {
                // no point in friendly fire!
                continue;
            }
            npc_attack_rating effectiveness_at_point = evaluate_tripoint( source, target,
                    potential );
            effectiveness_at_point -= penalty;
            if( effectiveness_at_point > effectiveness ) {
                effectiveness = effectiveness_at_point;
            }
        }
    }
    return effectiveness;
}

std::vector<npc_attack_rating> npc_attack_throw::all_evaluations( const npc &source,
        const Creature *target ) const
{
    std::vector<npc_attack_rating> effectiveness;
    if( !can_use( source ) ) {
        // please don't throw your pants...
        return effectiveness;
    }
    const int penalty = base_penalty( source );
    const bool throw_now = thrown_item.has_flag( flag_NPC_THROW_NOW );
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &potential : targetable_points( source ) ) {
        if( throw_now ) {
            const npc_attack_rating candidate = evaluate_tripoint( source, target, potential );
            if( candidate.value() ) {
                effectiveness.push_back( candidate );
            }
            continue;
        }
        if( Creature *critter = creatures.creature_at( potential ) ) {
            if( source.attitude_to( *critter ) != Creature::Attitude::HOSTILE ) {
                // no point in friendly fire!
                continue;
            }
            npc_attack_rating effectiveness_at_point = evaluate_tripoint( source, target,
                    potential );
            effectiveness_at_point -= penalty;
            effectiveness.push_back( effectiveness_at_point );
        }
    }
    return effectiveness;
}

npc_attack_rating npc_attack_throw::evaluate_tripoint(
    const npc &source, const Creature *target, const tripoint_bub_ms &location ) const
{
    const ccb::sim::WorldRuntime *const rt = source.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    const map &here = rt->current_map();
    const creature_tracker &creatures = *rt->creatures();
    if( location == source.pos_bub() ||
        npc_attack_detail::has_obstruction( here, creatures, source.pos_bub(), location ) ) {
        return npc_attack_rating( std::nullopt, location );
    }
    if( thrown_item.has_flag( flag_NPC_THROW_NOW ) ) {
        if( here.impassable( location ) ||
            ( source.rules.has_flag( ally_rule::avoid_friendly_fire ) &&
              !source.wont_hit_friend( location, thrown_item, true ) ) ) {
            return npc_attack_rating( std::nullopt, location );
        }
        const int distance_to_me = rl_dist( location, source.pos_bub() );
        int separation = distance_to_me;
        for( const auto &entry : source.get_cached_friends() ) {
            if( const shared_ptr_fast<Creature> ally = entry.lock() ) {
                if( ally->posz() == location.z() ) {
                    separation = std::min( separation, rl_dist( location, ally->pos_bub() ) );
                }
            }
        }
        cata_assert( rt->primary_character() != nullptr );
        const Character &player = rt->player();
        if( player.posz() == location.z() &&
            source.attitude_to( player ) != Creature::Attitude::HOSTILE && source.sees( here, player ) ) {
            separation = std::min( separation, rl_dist( location, player.pos_bub() ) );
        }
        // Prefer distance from everyone at risk before distance from ourselves.
        const int safety_weight = 2 * here.getmapsize() * SEEX + 1;
        return npc_attack_rating( npc_attack_constants::base_throw_now +
                                  separation * safety_weight + distance_to_me, location );
    }
    item single_item( thrown_item );
    if( single_item.count_by_charges() ) {
        single_item.charges = 1;
    }

    Creature::Attitude att = Creature::Attitude::NEUTRAL;
    const Creature *critter = creatures.creature_at( location );
    if( critter ) {
        att = source.attitude_to( *critter );
    }

    if( att != Creature::Attitude::HOSTILE ) {
        // No point in throwing stuff at neutral/friendly targets
        return npc_attack_rating( std::nullopt, location );
    }

    if( source.rules.has_flag( ally_rule::avoid_friendly_fire ) &&
        !source.wont_hit_friend( location, thrown_item, true ) ) {
        // Avoid friendy fire
        return npc_attack_rating( std::nullopt, location );
    }

    const float throw_mult = throw_cost( source, single_item ) * source_speed_rating / 100.0f;
    const int damage = ccb::domains::character::thrown_item_total_damage_raw( source,  single_item );
    float dps = damage / throw_mult;
    const int distance_to_me = rl_dist( location, source.pos_bub() );
    float suitable_item_mult = -0.15f;
    if( distance_to_me > 1 ) {
        if( thrown_item.has_flag( flag_NPC_THROWN ) ) {
            suitable_item_mult = 0.08f * std::min( distance_to_me - 1, 5 );
        }
        const item_location wielded_item = source.get_wielded_item();
        if( wielded_item && !source.is_wielding( thrown_item ) &&
            wielded_item->has_flag( flag_THROW_KEEP_WIELDED ) ) {
            suitable_item_mult += 0.10f;
        }
    } else {
        suitable_item_mult = -0.35f;
    }

    double potential = dps * ( 1.0 + suitable_item_mult );
    if( potential > 0.0f && critter && damage >= critter->get_hp() ) {
        potential *= npc_attack_constants::kill_modifier;
    }
    if( potential > 0.0f && target && critter && target->pos_bub() == critter->pos_bub() ) {
        potential *= npc_attack_constants::target_modifier;
    }
    return npc_attack_rating( static_cast<int>( std::round( potential ) ), location );
}
