#include <algorithm>
#include "sim/prompts/inventory_prompt_port.h"
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/combat/kill_tracker.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/magic_spell_effect_helpers.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/player_control.h"
#include "domains/systems/magic_spell_effect_split_internal.h"

static const json_character_flag
json_flag_BLOCK_SUPERNATURAL_HEALING( "BLOCK_SUPERNATURAL_HEALING" );
static const mtype_id mon_generator( "mon_generator" );
static const species_id species_HALLUCINATION( "HALLUCINATION" );

namespace ccb::internal::magic_spell_effect_split
{

::map &target_map( const Creature *who )
{
    cata_assert( who != nullptr && who->world() != nullptr &&
                 who->world()->active_map_context() != nullptr );
    return who->world()->current_map();
}

} // namespace ccb::internal::magic_spell_effect_split


void spell_effect::short_range_teleport( const spell &sp, Creature &caster,
        const tripoint_bub_ms &target )
{
    const bool safe = !sp.has_flag( spell_flag::UNSAFE_TELEPORT );
    const bool target_teleport = sp.has_flag( spell_flag::TARGET_TELEPORT );
    if( target_teleport ) {
        if( sp.aoe( caster ) == 0 ) {
            teleport::teleport_to_point( caster, target, safe, false );
            return;
        }

        std::set<tripoint_bub_ms> potential_targets = calculate_spell_effect_area( sp, target, caster );
        tripoint_bub_ms where = random_entry( caster.world(),  potential_targets );
        teleport::teleport_to_point( caster, where, safe, false );
        return;
    }
    const int min_distance = sp.range( caster );
    const int max_distance = sp.range( caster ) + sp.aoe( caster );
    if( min_distance > max_distance || min_distance < 0 || max_distance < 0 ) {
        debugmsg( "ERROR: Teleport argument(s) invalid" );
        return;
    }
    teleport::teleport_creature( caster, min_distance, max_distance, safe, false );
}

static void swap_pos( Creature &caster, const tripoint_bub_ms &target )
{
    map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    ccb::sim::WorldRuntime *const wr = caster.world() != nullptr ? caster.world() : here.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }

    Creature *const critter = wr->creatures()->creature_at<Creature>( target );
    if( critter == nullptr ) {
        return;
    }
    critter->setpos( caster.pos_abs() );
    caster.setpos( here, target );

    //update map in case a monster swapped positions with the player
    Character &you = wr->player();
    ccb::domains::maps::vertical_shift( here,  you.posz() );
    ccb::domains::game::update_map( *wr, you );
}

static bool spell_target_has_limbs( const Creature &cr )
{
    return cr.has_multi_part_anatomy();
}

void spell_effect::pain_split( const spell &sp, Creature &caster, const tripoint_bub_ms & )
{
    if( !spell_target_has_limbs( caster ) ) {
        return;
    }
    sp.make_sound( caster.pos_bub(), caster );
    ccb::sim::messages::push( caster.world(),  m_info, _( "Your injuries even out." ) );
    int num_limbs = 0; // number of limbs effected (broken don't count)
    int total_hp = 0; // total hp among limbs

    for( const std::pair<const bodypart_str_id, bodypart> &elem : caster.get_body() ) {
        if( elem.first == bodypart_str_id::NULL_ID() ) {
            continue;
        }
        num_limbs++;
        total_hp += elem.second.get_hp_cur();
    }
    const int hp_each = total_hp / num_limbs;
    caster.set_all_parts_hp_cur( hp_each );
}

static void add_effect_to_target( const tripoint_bub_ms &target, const spell &sp, Creature &caster )
{
    if( caster.world() == nullptr || caster.world()->creatures() == nullptr ) {
        return;
    }
    const int dur_moves = sp.duration( caster );
    const time_duration dur_td = time_duration::from_moves( dur_moves );

    creature_tracker &creatures = *caster.world()->creatures();
    Creature *const critter = creatures.creature_at<Creature>( target );
    Character *const guy = creatures.creature_at<Character>( target );
    efftype_id spell_effect( sp.effect_data() );
    bool bodypart_effected = false;
    if( guy ) {
        for( const bodypart_id &bp : guy->get_all_body_parts() ) {
            if( sp.bp_is_affected( bp ) ) {
                guy->add_effect( spell_effect, dur_td, bp, sp.has_flag( spell_flag::PERMANENT ) );
                bodypart_effected = true;
            }
        }
    }
    if( !bodypart_effected ) {
        critter->add_effect( spell_effect, dur_td );
    }
}


// Used for TOUCH_REQUIRED spells to check if the caster hits
static bool touch_required_hit( Creature &caster,
                                Creature &target )
{
    return caster.hit_roll() > target.dodge_roll();
}

static void apply_spell_dots_to_target( const spell &sp, Creature &caster, Creature *cr )
{
    if( !spell_target_has_limbs( *cr ) ) {
        cr->add_damage_over_time( sp.damage_over_time( { bodypart_str_id::NULL_ID().id() }, caster ) );
        return;
    }
    std::vector<bodypart_id> target_bdpts = cr->get_all_body_parts( get_body_part_flags::only_main );
    if( sp.bps_affected() > 0 ) {
        for( auto it = target_bdpts.begin(); it != target_bdpts.end(); ) {
            if( !sp.bp_is_affected( it->id() ) ) {
                it = target_bdpts.erase( it );
            } else {
                ++it;
            }
        }
    }
    if( sp.has_flag( spell_flag::PERCENTAGE_DAMAGE ) ) {
        for( bodypart_id bpid : target_bdpts ) {
            damage_over_time_data foo = sp.damage_over_time( { bpid }, caster );
            foo.amount = cr->get_hp( bpid ) * foo.amount / 100.0;
            cr->add_damage_over_time( foo );
        }
    } else if( sp.has_flag( spell_flag::SPLIT_DAMAGE ) ) {
        damage_over_time_data dot_data = sp.damage_over_time( target_bdpts, caster );
        dot_data.amount /= target_bdpts.size();
        cr->add_damage_over_time( dot_data );
    } else if( sp.bps_affected() > 0 ) {
        cr->add_damage_over_time( sp.damage_over_time( target_bdpts, caster ) );
    } else {
        cr->add_damage_over_time( sp.damage_over_time( { cr->get_random_body_part() }, caster ) );
    }
}

namespace ccb::internal::magic_spell_effect_split
{

void damage_targets( const spell &sp, Creature &caster,
                            const std::set<tripoint_bub_ms> &targets )
{
    map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &target : targets ) {

        if( !sp.is_valid_target( caster, target ) ) {
            continue;
        }
        Creature *const cr = creatures.creature_at<Creature>( target );

        if( sp.has_flag( spell_flag::TOUCH_REQUIRED ) && cr && !touch_required_hit( caster, *cr ) ) {
            caster.add_msg_if_player( m_bad, _( "Your target avoids your attempt to touch them!" ) );
            continue;
        }
        sp.make_sound( target, caster );
        sp.create_field( target, caster );
        if( sp.has_flag( spell_flag::IGNITE_FLAMMABLE ) && ccb::domains::maps::is_flammable( here,  target ) ) {
            here.add_field( target, fd_fire, 1, 10_minutes );

            Character &player_character = wr->player();
            if( ccb::domains::character::has_unfulfilled_pyromania( player_character ) ) {
                ccb::domains::character::fulfill_pyromania_sees( player_character,  here, target );
            }
        }

        if( !cr ) {
            continue;
        }

        dealt_projectile_attack atk = sp.get_projectile_attack( target, *cr, caster );
        const int spell_accuracy = sp.accuracy( caster );

        if( !sp.effect_data().empty() ) {
            add_effect_to_target( target, sp, caster );
        }
        if( sp.damage( caster ) > 0 ) {
            // calculate damage mitigation from various sources
            // 5% per point (linear) ranging from 0-33%, capped at block score
            double damage_mitigation_multiplier = 1.0;
            if( const int spell_block = cr->get_block_bonus() - spell_accuracy > 0 ) {
                const int roll = std::round( ccb::sim::random::range( caster.world(),  1, 20 ) );
                damage_mitigation_multiplier -= ( 1 - 0.05 * std::max( roll, spell_block ) ) / 3.0;
            }

            if( cr->dodge_check( spell_accuracy ) ) {
                const int spell_dodge = cr->get_dodge() - spell_accuracy;
                const int roll = std::round( ccb::sim::random::range( caster.world(),  1, 20 ) );
                damage_mitigation_multiplier -= ( 1 - 0.05 * std::max( roll, spell_dodge ) ) / 3.0;
            }

            if( const int spell_resist = cr->get_spell_resist() - spell_accuracy > 0 &&
                                         !sp.has_flag( spell_flag::NON_MAGICAL ) ) {
                const int roll = std::round( ccb::sim::random::range( caster.world(),  1, 20 ) );
                damage_mitigation_multiplier -= ( 1 - 0.05 * std::max( roll, spell_resist ) ) / 3.0;
            }

            for( damage_unit &val : atk.proj.impact.damage_units ) {
                val.amount *= damage_mitigation_multiplier;
            }
            if( spell_target_has_limbs( *cr ) ) {
                int multishot = sp.get_amount_of_projectiles( caster );
                std::vector<bodypart_id> target_bdpts = cr->get_all_body_parts( get_body_part_flags::only_main );

                if( sp.bps_affected() > 0 ) {
                    for( auto it = target_bdpts.begin(); it != target_bdpts.end(); ) {
                        if( !sp.bp_is_affected( it->id() ) ) {
                            it = target_bdpts.erase( it );
                        } else {
                            ++it;
                        }
                    }
                }

                if( multishot > 1 ) {
                    for( damage_unit &val : atk.proj.impact.damage_units ) {
                        val.amount = roll_remainder( caster.world(),  val.amount / multishot );
                    }
                    for( int i = 0; i < multishot; ++i ) {
                        cr->deal_projectile_attack( &here, cr, atk, atk.missed_by, true );
                    }
                } else if( sp.has_flag( spell_flag::SPLIT_DAMAGE ) ) {
                    int amount_of_bp = target_bdpts.size();
                    for( damage_unit &val : atk.proj.impact.damage_units ) {
                        val.amount = roll_remainder( caster.world(),  val.amount / amount_of_bp );
                    }
                    for( bodypart_id bp_id : target_bdpts ) {
                        cr->deal_damage( cr, bp_id, atk.proj.impact );
                    }
                } else if( sp.has_flag( spell_flag::PERCENTAGE_DAMAGE ) ) {
                    for( bodypart_id bp_id : target_bdpts ) {
                        for( damage_unit &val : atk.proj.impact.damage_units ) {
                            val.amount = roll_remainder( caster.world(),  cr->get_hp( bp_id ) * sp.damage( caster ) / 100.0 );
                            cr->deal_damage( cr, bp_id, atk.proj.impact );
                        }
                    }
                } else {
                    cr->deal_projectile_attack( &here, &caster, atk, atk.missed_by, true );
                }
            }

            if( !spell_target_has_limbs( *cr ) ) {
                for( damage_unit &val : atk.proj.impact.damage_units ) {
                    if( sp.has_flag( spell_flag::PERCENTAGE_DAMAGE ) ) {
                        val.amount = cr->get_hp() * sp.damage( caster ) / 100.0;
                    }
                }
                cr->deal_projectile_attack( &here, &caster, atk, atk.missed_by, true );
            }
        } else if( sp.damage( caster ) < 0 ) {
            if( !cr->has_flag( json_flag_BLOCK_SUPERNATURAL_HEALING ) ) {
                sp.heal( target, caster );
                add_msg_if_player_sees( here.world() != nullptr ? here.world() : cr->world(),
                                        cr->pos_bub(), m_good, _( "%s wounds are closing up!" ),
                                        cr->disp_name( true ) );
            } else {
                caster.add_msg_if_player( m_bad, _( "Your healing spell has no effect!" ) );
            }
        }

        // handling DOTs here
        apply_spell_dots_to_target( sp, caster, cr );
    }
}

} // namespace ccb::internal::magic_spell_effect_split


void spell_effect::attack( const spell &sp, Creature &caster, const tripoint_bub_ms &epicenter )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, epicenter, caster );
    ccb::internal::magic_spell_effect_split::damage_targets( sp, caster, area );
    if( sp.has_flag( spell_flag::SWAP_POS ) ) {
        swap_pos( caster, epicenter );
    }
    const double bash_scaling = sp.bash_scaling( caster );
    if( bash_scaling > 0 ) {
        ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
        for( const tripoint_bub_ms &potential_target : area ) {
            if( !sp.is_valid_target( caster, potential_target ) ) {
                continue;
            }
            // the bash already makes noise, so no need for spell::make_sound()
            ccb::domains::maps::bash( here,  potential_target, sp.damage( caster ) * bash_scaling,
                       sp.has_flag( spell_flag::SILENT ) );
        }
    }
}

static void magical_polymorph( monster &victim, Creature &caster, const spell &sp )
{
    mtype_id new_id = mtype_id( sp.effect_data() );

    if( sp.has_flag( spell_flag::POLYMORPH_GROUP ) ) {
        const mongroup_id group_id( sp.effect_data() );
        new_id = MonsterGroupManager::GetRandomMonsterFromGroup( group_id, caster.world() );
    }

    // if effect_str is empty, we become a random monster of close difficulty
    if( new_id.is_empty() ) {
        int victim_diff = victim.type->get_total_difficulty();
        const std::vector<mtype> &mtypes = MonsterGenerator::generator().get_all_mtypes();
        for( int difficulty_variance = 1; difficulty_variance < 2048; difficulty_variance *= 2 ) {
            unsigned int random_entry = ccb::sim::random::range( caster.world(),  0, mtypes.size() );
            unsigned int iter = random_entry + 1;
            while( iter != random_entry && new_id.is_empty() ) {
                if( iter >= mtypes.size() ) {
                    iter = 0;
                }
                if( ( mtypes[iter].id != victim.type->id ) &&
                    ( std::abs( mtypes[iter].get_total_difficulty() - victim_diff ) <= difficulty_variance ) ) {
                    if( !mtypes[iter].in_species( species_HALLUCINATION ) &&
                        mtypes[iter].id != mon_generator ) {
                        new_id = mtypes[iter].id;
                        break;
                    }
                }
                iter++;
            }
        }
    }

    if( !new_id.is_valid() ) {
        debugmsg( "magical_polymorph called with an invalid monster id" );
        return;
    }

    if( !sp.message().empty() ) {
        add_msg_if_player_sees( victim, sp.message(),
                                victim.type->nname(), new_id->nname() );
    }
    victim.poly( new_id );

    if( sp.has_flag( spell_flag::FRIENDLY_POLY ) ) {
        caster.bind_monster_as_ally( victim );
    }
}

void spell_effect::targeted_polymorph( const spell &sp, Creature &caster,
                                       const tripoint_bub_ms &target )
{
    //we only target monsters for now.
    if( caster.world() != nullptr && caster.world()->creatures() != nullptr ) {
        if( monster *const victim = caster.world()->creatures()->creature_at<monster>( target ) ) {
            if( victim->get_hp() < sp.damage( caster ) ) {
                magical_polymorph( *victim, caster, sp );
                return;
            }
        }
    }
    //victim had high hp, or isn't a monster.
    caster.add_msg_if_player( m_bad, _( "Your target resists transformation." ) );
}

void spell_effect::translocate( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    caster.translocate( ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster ) );
}

void spell_effect::none( const spell &sp, Creature &, const tripoint_bub_ms & )
{
    debugmsg( "ERROR: %s has invalid spell effect.", sp.name() );
}

void spell_effect::transform_blast( const spell &sp, Creature &caster,
                                    const tripoint_bub_ms &target )
{
    ter_furn_transform_id transform( sp.effect_data() );
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    for( const tripoint_bub_ms &location : area ) {
        if( ccb::sim::random::chance( caster.world(),  sp.damage( caster ) ) ) {
            transform->transform( ccb::internal::magic_spell_effect_split::target_map( &caster ), location );
        }
    }
}

void spell_effect::noise( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    sp.make_sound( caster.world(), target, sp.damage( caster ) );
}

void spell_effect::vomit( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        Character *const ch = creatures.creature_at<Character>( potential_target );
        if( !ch ) {
            continue;
        }
        sp.make_sound( target, caster );
        ch->vomit();
    }
}

void spell_effect::pull_to_caster( const spell &sp, Creature &caster,
                                   const tripoint_bub_ms &target )
{
    caster.longpull( sp.name(), target );
}

void spell_effect::explosion( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    explosion_data data;
    data.power = sp.damage( caster );
    data.distance_factor = sp.aoe( caster ) / 10.0;
    data.fire = true;
    // Carry the spell's modern explosion-light recipe into the blast, if it named
    // one; empty leaves the built-in default_blast visual (unchanged behaviour).
    data.light_effect = sp.explosion_light_id();
    explosion_handler::explosion( &caster, &ccb::internal::magic_spell_effect_split::target_map( &caster ), target, data );
}

void spell_effect::flashbang( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const Creature *const immune = ( caster.world() != nullptr &&
                                     caster.world()->controls() != nullptr &&
                                     caster.world()->controls()->controlled( caster ) ) &&
                                   !sp.is_valid_target( spell_target::self ) ? &caster : nullptr;
    if( ccb::sim::WorldRuntime *const wr =
            caster.world() != nullptr ? caster.world() : ccb::internal::magic_spell_effect_split::target_map( &caster ).world() ) {
        explosion_handler::flashbang( *wr, target, immune, sp.aoe( caster ) );
    }
}

void spell_effect::mod_moves( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        if( !sp.is_valid_target( caster, potential_target ) ) {
            continue;
        }
        Creature *critter = creatures.creature_at<Creature>( potential_target );
        if( !critter ) {
            continue;
        }
        sp.make_sound( potential_target, caster );
        critter->mod_moves( sp.damage( caster ) );
    }
}

void spell_effect::map( const spell &sp, Creature &caster, const tripoint_bub_ms & )
{
    if( !( caster.world() != nullptr && caster.world()->controls() != nullptr &&
           caster.world()->controls()->controlled( caster ) ) ) {
        // revealing the map only makes sense for the avatar
        return;
    }
    const tripoint_abs_omt center = caster.pos_abs_omt();
    if( caster.world()->overmaps() != nullptr ) {
        caster.world()->overmaps()->reveal( center.xy(), sp.aoe( caster ), center.z() );
    }
}

void spell_effect::morale( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    if( sp.effect_data().empty() ) {
        debugmsg( "ERROR: %s must have a valid morale_type as effect_str.  None specified.",
                  sp.id().c_str() );
        return;
    }
    if( !morale_type( sp.effect_data() ).is_valid() ) {
        debugmsg( "ERROR: %s must have a valid morale_type as effect_str.  %s is invalid.", sp.id().c_str(),
                  sp.effect_data() );
        return;
    }
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &potential_target : area ) {
        Character *player_target;
        if( !( sp.is_valid_target( caster, potential_target ) &&
               ( player_target = creatures.creature_at<Character>( potential_target ) ) ) ) {
            continue;
        }
        player_target->add_morale( morale_type( sp.effect_data() ), sp.damage( caster ), 0,
                                   sp.duration_turns( caster ),
                                   sp.duration_turns( caster ) / 10, false );
        sp.make_sound( potential_target, caster );
    }
}

void spell_effect::revive( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const species_id spec( sp.effect_data() );
    for( const tripoint_bub_ms &aoe : area ) {
        for( item &corpse : here.i_at( aoe ) ) {
            const mtype *mt = ccb::domains::items::get_mtype( corpse );
            if( !( corpse.is_corpse() && ccb::domains::items::can_revive( corpse ) && corpse.active &&
                   mt->has_flag( mon_flag_REVIVES ) && !mt->has_flag( mon_flag_DORMANT ) && mt->in_species( spec ) &&
                   !mt->has_flag( mon_flag_NO_NECRO ) ) ) {
                continue;
            }
            if( here.world() != nullptr &&
                ccb::domains::game::revive_corpse( *here.world(), aoe, corpse ) ) {
                here.i_rem( aoe, &corpse );
                break;
            }
        }
    }
}

// identical to above, but checks for REVIVES && DORMANT flag. Ignores NO_NECRO.
void spell_effect::revive_dormant( const spell &sp, Creature &caster,
                                   const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ::map &here = ccb::internal::magic_spell_effect_split::target_map( &caster );
    const species_id spec( sp.effect_data() );
    for( const tripoint_bub_ms &aoe : area ) {
        for( item &corpse : here.i_at( aoe ) ) {
            const mtype *mt = ccb::domains::items::get_mtype( corpse );
            if( !( corpse.is_corpse() && ccb::domains::items::can_revive( corpse ) && corpse.active &&
                   mt->has_flag( mon_flag_REVIVES ) && mt->has_flag( mon_flag_DORMANT ) && mt->in_species( spec ) ) ) {
                continue;
            }
            // relaxed revive with radius.
            if( here.world() != nullptr &&
                ccb::domains::game::revive_corpse( *here.world(), aoe, corpse, 3 ) ) {
                here.i_rem( aoe, &corpse );
                break;
            }
        }
    }
}

void spell_effect::remove_effect( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    ccb::sim::WorldRuntime *const wr = caster.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( const tripoint_bub_ms &aoe : area ) {
        if( Creature *critter = creatures.creature_at( aoe ) ) {
            critter->remove_effect( efftype_id( sp.effect_data() ) );
        }
    }
}

void spell_effect::emit( const spell &sp, Creature &caster, const tripoint_bub_ms &target )
{
    const std::set<tripoint_bub_ms> area = ccb::internal::magic_spell_effect_split::spell_effect_area( sp, target, caster );
    for( const tripoint_bub_ms &aoe : area ) {
        ccb::internal::magic_spell_effect_split::target_map( &caster ).emit_field( aoe, emit_id( sp.effect_data() ) );
    }
}

void spell_effect::effect_on_condition( const spell &, Creature &, const tripoint_bub_ms & )
{
}
