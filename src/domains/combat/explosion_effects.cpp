#include "domains/combat/explosion.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated
#include "sim/world/world_runtime.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: associated

#include "domains/systems/safe_reference.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/combat/explosion_split_internal.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/screen_shake.h"
#include "domains/map/shadowcasting.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_collision.h"

static const efftype_id effect_blind( "blind" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_emp( "emp" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_teleglow( "teleglow" );
static const fault_id fault_emp_reboot( "fault_emp_reboot" );
static const flag_id json_flag_BLIND( "BLIND" );
static const flag_id json_flag_FLASH_PROTECTION( "FLASH_PROTECTION" );
static const flag_id json_flag_NO_UNWIELD( "NO_UNWIELD" );
static const furn_str_id furn_f_machinery_electronic( "f_machinery_electronic" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const json_character_flag json_flag_EMP_ENERGYDRAIN_IMMUNE( "EMP_ENERGYDRAIN_IMMUNE" );
static const json_character_flag json_flag_EMP_IMMUNE( "EMP_IMMUNE" );
static const json_character_flag json_flag_GLARE_RESIST( "GLARE_RESIST" );
static const json_character_flag json_flag_HIGH_GLARE( "HIGH_GLARE" );
static const json_character_flag json_flag_IMMUNE_HEARING_DAMAGE( "IMMUNE_HEARING_DAMAGE" );
static const mongroup_id GROUP_NETHER( "GROUP_NETHER" );
static const species_id species_ROBOT( "ROBOT" );
static const ter_str_id ter_t_card_industrial( "t_card_industrial" );
static const ter_str_id ter_t_card_military( "t_card_military" );
static const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
static const ter_str_id ter_t_card_science( "t_card_science" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_floor( "t_floor" );
static const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );
static const trait_id trait_PER_SLIME( "PER_SLIME" );
static const trait_id trait_PER_SLIME_OK( "PER_SLIME_OK" );
static const trap_str_id tr_goo( "tr_goo" );
static const trap_str_id tr_portal( "tr_portal" );

namespace explosion_handler
{
void flashbang( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p, const Creature *immune,
                const int radius )
{

    auto penalize_char = []( map & here, Character & guy, const tripoint_bub_ms & p,
    const int radius )->void {

        int dist = rl_dist( guy.pos_bub(), p );
        if( dist <= radius )
        {
            if( !guy.has_flag( json_flag_IMMUNE_HEARING_DAMAGE ) &&
                !guy.worn_with_flag( flag_PARTIAL_DEAF ) &&
                !guy.worn_with_flag( flag_DEAF ) ) {
                guy.add_effect( effect_deaf, time_duration::from_turns( radius * 5 - dist * 4 ) );
            }
            if( here.sees( guy.pos_bub(), p, radius ) ) {
                int flash_mod = 0;
                int dur_mod = 1;
                if( guy.has_trait( trait_PER_SLIME ) ) {
                    if( ccb::sim::random::chance( guy.world(),  2 ) ) {
                        flash_mod = radius / 2.6f; // Yay, you weren't looking!
                    }
                } else if( guy.has_trait( trait_PER_SLIME_OK ) ) {
                    flash_mod = radius; // Just retract those and extrude fresh eyes
                } else if( guy.has_flag( json_flag_GLARE_RESIST ) ) {
                    flash_mod = radius / 1.3f;
                } else if( guy.has_flag( json_flag_HIGH_GLARE ) ) {
                    flash_mod /= 2;
                    dur_mod = 2;
                } else if( guy.worn_with_flag( json_flag_BLIND ) ||
                           guy.worn_with_flag( json_flag_FLASH_PROTECTION ) ) {
                    flash_mod = radius / 2.6f; // Not really proper flash protection, but better than nothing
                }
                guy.add_env_effect( effect_blind, bodypart_id( "eyes" ),
                                    ( radius * 1.5f - flash_mod - dist ) / 2,
                                    time_duration::from_turns( 10 - dist ) * dur_mod );
            }
        }
    };

    map &here = rt.current_map();
    // Blinding white light overlay (flashbang_blast: single near-opaque white stop,
    // long hold, strong screen shake, no shockwave). Replaces the legacy expanding
    // white circle — play_vfx routes through the modern overlay on tiles and the
    // legacy shell animation on curses, so a single call covers both and we no
    // longer draw the old animation and the overlay back to back.
    if( options_manager::get_option<bool>( rt.options(), "ANIMATIONS" ) ) {
        vfx_emit e;
        e.shape = vfx_shape::disc;
        e.origin = p;
        e.target = p;
        e.radius = std::max( 1, radius );
        e.light = explosion_lights::flashbang_blast;
        play_vfx( e, here );
    }

    Character &you = rt.player();
    if( &you != immune && rl_dist( you.pos_bub(), p ) <= radius ) {
        penalize_char( here, you, p, radius );
    }

    if( rt.creatures() != nullptr ) {
        for( npc &guy : rt.creatures()->all_npcs() ) {
            if( &guy != immune ) {
                penalize_char( here, guy, p, radius );
            }
        }

        for( monster &critter : rt.creatures()->all_monsters() ) {
            if( &critter == immune || critter.type->in_species( species_ROBOT ) ||
                critter.has_flag( mon_flag_FLASHBANGPROOF ) ) {
                continue;
            }
            // TODO: can the following code be called for all types of creatures
            int dist = rl_dist( critter.pos_bub(), p );
            if( dist <= radius ) {
                if( dist <= radius / 2 ) {
                    critter.add_effect( effect_stunned, time_duration::from_turns( radius / 0.8f - dist ) );
                }
                if( critter.has_flag( mon_flag_SEES ) && here.sees( critter.pos_bub(), p, radius ) ) {
                    critter.add_effect( effect_blind, time_duration::from_turns( radius * 2.5f - dist ) );
                }
                if( critter.has_flag( mon_flag_HEARS ) ) {
                    critter.add_effect( effect_deaf, time_duration::from_turns( radius * 7.5f - dist * 4 ) );
                }
            }
        }
    }
    sounds::sound( &rt, p, 120, sounds::sound_t::combat, _( "a huge boom!" ), false,
                   "misc", "flashbang" );
}

void shockwave( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p, int radius, int force,
                int stun, int dam_mult, const Creature *immune )
{
    draw_explosion( p, radius, c_blue );

    sounds::sound( &rt, p, force * force * dam_mult / 2, sounds::sound_t::combat,
                   _( "Crack!" ), false, "misc", "shockwave" );

    if( rt.creatures() != nullptr ) {
        for( monster &critter : rt.creatures()->all_monsters() ) {
            if( &critter == immune || critter.posz() != p.z() ) {
                continue;
            }
            if( rl_dist( critter.pos_bub(), p ) <= radius ) {
                ccb::sim::messages::push( &rt, _( "%s is caught in the shockwave!" ), critter.name() );
                ccb::domains::game::knockback( rt, p, critter.pos_bub(), force, stun, dam_mult );
            }
        }
        // TODO: combine the two loops and the case for avatar using all_creatures()
        for( npc &guy : rt.creatures()->all_npcs() ) {
            if( &guy == immune || guy.posz() != p.z() ||
                ( ( guy.world() != nullptr && guy.world()->controls() != nullptr ?
                    guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() ) &&
                  guy.has_trait( trait_LEG_TENT_BRACE ) &&
                  ccb::domains::character::is_barefoot( guy ) ) ) {
                continue;
            }
            if( rl_dist( guy.pos_bub(), p ) <= radius ) {
                ccb::sim::messages::push( &rt, _( "%s is caught in the shockwave!" ), guy.get_name() );
                ccb::domains::game::knockback( rt, p, guy.pos_bub(), force, stun, dam_mult );
            }
        }
    }
    Character &player_character = rt.player();
    if( rl_dist( player_character.pos_bub(), p ) <= radius && &player_character != immune &&
        ( !player_character.has_trait( trait_LEG_TENT_BRACE ) ||
          !ccb::domains::character::is_barefoot( player_character ) ) ) {
        ccb::sim::messages::push( &rt, m_bad, _( "You're caught in the shockwave!" ) );
        ccb::domains::game::knockback( rt, p, player_character.pos_bub(), force, stun, dam_mult );
    }
}

void scrambler_blast( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    if( monster *const mon_ptr = rt.creatures()->creature_at<monster>( p ) ) {
        monster &critter = *mon_ptr;
        if( critter.has_flag( mon_flag_ELECTRONIC ) ) {
            critter.make_friendly();
        }
        ccb::sim::messages::push( &rt,  m_warning, _( "The %s sparks and begins searching for a target!" ),
                 critter.name() );
    }
}

static void emp_affect_monster( map &here, const tripoint_bub_ms &p, monster &critter,
                                const bool sight )
{
    if( critter.has_flag( mon_flag_ELECTRONIC ) ) {
        const int size_bucket = critter.get_size() == creature_size::tiny ? 0 :
                                ( critter.get_size() == creature_size::small ? 1 : 2 );
        const int deact_chance = ccb::sim::combat::DamagePlan::emp_deactivation_chance( size_bucket );
        const itype_id mon_item_id = critter.type->revert_to_itype;
        if( !mon_item_id.is_empty() && deact_chance != 0 &&
            ccb::sim::random::chance( here.world(),  deact_chance ) ) {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  _( "The %s beeps erratically and deactivates!" ),
                                          critter.name() );
            }
            here.add_item_or_charges( p, critter.to_item() );
            for( auto &ammodef : critter.ammo ) {
                if( ammodef.second > 0 ) {
                    here.spawn_item( p, ammodef.first, 1, ammodef.second, calendar::now( here.world() ) );
                }
            }
            if( here.world() != nullptr && here.world()->creatures() != nullptr ) {
                here.world()->creatures()->remove( critter );
            }
        } else {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  _( "The EMP blast fries the %s!" ), critter.name() );
            }
            const int dam = dice( here.world(),  10, 10 );
            critter.apply_damage( nullptr, bodypart_id( "torso" ), dam );
            critter.check_dead_state( &here );
            if( !critter.is_dead() && ccb::sim::random::chance( here.world(),  6 ) ) {
                critter.make_friendly();
            }
        }
    } else if( critter.has_flag( mon_flag_ELECTRIC_FIELD ) ) {
        if( !critter.has_effect( effect_emp ) ) {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  m_good,
                                          _( "The %s's electrical field momentarily goes out!" ), critter.name() );
            }
            critter.add_effect( effect_emp, 3_minutes );
        } else {
            const int dam = dice( here.world(),  3, 5 );
            if( sight ) {
                ccb::sim::messages::push( here.world(),  m_good,
                                          _( "The %s's disabled electrical field reverses polarity!" ),
                                          critter.name() );
                ccb::sim::messages::push( here.world(),  m_good, _( "It takes %d damage." ), dam );
            }
            critter.add_effect( effect_emp, 1_minutes );
            critter.apply_damage( nullptr, bodypart_id( "torso" ), dam );
            critter.check_dead_state( &here );
        }
    } else if( sight ) {
        ccb::sim::messages::push( here.world(),  _( "The %s is unaffected by the EMP blast." ),
                                  critter.name() );
    }
}

static void emp_affect_character( Character &affected )
{
    const character_action_guard lifetime( affected );
    if( affected.get_power_level() > 0_kJ &&
        !affected.has_flag( json_flag_EMP_IMMUNE ) &&
        !affected.has_flag( json_flag_EMP_ENERGYDRAIN_IMMUNE ) ) {
        affected.add_msg_player_or_npc( m_bad, _( "The EMP blast drains your power." ),
                                        _( "The EMP blast drains <npcname>'s power." ) );
        const int max_drain = affected.get_power_level() > 1000_kJ ? 1000 :
                              units::to_kilojoule( affected.get_power_level() );
        ccb::domains::character::mod_power_level( affected,
                units::from_kilojoule( static_cast<std::int64_t>( -ccb::sim::random::range( affected.world(),
                                       1 + max_drain / 3, max_drain ) ) ) );
    }
    item_location weapon = affected.get_wielded_item();
    if( weapon && weapon->typeId() == itype_e_handcuffs && weapon->charges > 0 ) {
        weapon->unset_flag( json_flag_NO_UNWIELD );
        weapon->charges = 0;
        weapon->active = false;
        affected.add_msg_player_or_npc( m_good,
                                        _( "The %s on your wrists spark briefly, then release your hands!" ),
                                        _( "The %s on <npcname>'s wrists spark briefly, then release their hands!" ),
                                        weapon->tname() );
    }
    for( item_location &it : affected.all_items_loc() ) {
        if( !lifetime ) {
            break;
        }
        if( !it ) {
            continue;
        }
        if( it->has_flag( flag_ELECTRONIC ) && !it->is_broken() &&
            !affected.has_flag( json_flag_EMP_IMMUNE ) ) {
            affected.add_msg_player_or_npc( m_bad, _( "The EMP blast fries your %s!" ),
                                            _( "The EMP blast fries <npcname>'s %s!" ), it->tname() );
            it->deactivate();
            if( !lifetime ) {
                break;
            }
            if( !it ) {
                continue;
            }
            item &electronic_item = *it.get_item();
            if( options_manager::get_option<bool>( affected.world() != nullptr ? affected.world()->options()
                    : nullptr, "GAME_EMP" ) ) {
                ccb::domains::items::set_fault( electronic_item, fault_emp_reboot );
            } else {
                ccb::domains::items::set_random_fault_of_type( electronic_item, "shorted" );
            }
        }
    }
}

void emp_blast( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    map &here = rt.current_map();
    Character &player_character = rt.player();
    const bool sight = player_character.sees( here, p );
    if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) {
        if( sight ) {
            ccb::sim::messages::push( &rt,  _( "The %s is rendered non-functional!" ), here.tername( p ) );
        }
        here.furn_set( p, furn_f_machinery_electronic );
        return;
    }
    const ter_id &t = here.ter( p );
    if( t == ter_t_card_science || t == ter_t_card_military || t == ter_t_card_industrial ) {
        const int rn = ccb::sim::random::range( &rt,  1, 100 );
        if( rn > 92 || rn < 40 ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The card reader is rendered non-functional." ) );
            }
            here.ter_set( p, ter_t_card_reader_broken );
        }
        if( rn > 80 ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The nearby doors slide open!" ) );
            }
            for( const tripoint_bub_ms &pos : here.points_in_radius( p, 3 ) ) {
                if( here.ter( pos ) == ter_t_door_metal_locked ) {
                    here.ter_set( pos, ter_t_floor );
                }
            }
        }
        if( rn >= 40 && rn <= 80 && sight ) {
            ccb::sim::messages::push( &rt,  _( "Nothing happens." ) );
        }
    }
    if( monster *const mon_ptr = rt.creatures()->creature_at<monster>( p ) ) {
        emp_affect_monster( here, p, *mon_ptr, sight );
    }
    if( Character *affected = rt.creatures()->creature_at<Character>( p ) ) {
        emp_affect_character( *affected );
    }
    for( item &it : here.i_at( p ) ) {
        if( it.has_flag( flag_ELECTRONIC ) && !it.is_broken() ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The EMP blast fries the %s!" ), it.tname() );
            }
            it.deactivate();
            item_location loc = item_location( map_cursor( here, p ), &it );
            if( options_manager::get_option<bool>( rt.options(),  "GAME_EMP" ) ) {
                ccb::domains::items::set_fault( it, fault_emp_reboot, true, nullptr );
            } else {
                ccb::domains::items::set_random_fault_of_type( it, "shorted", true, nullptr );
            }
            ccb::domains::maps::make_active( here, loc );
        }
    }
    if( ccb::sim::combat::default_combat_event_bus().subscriber_count() > 0 ) {
        ccb::sim::combat::CombatEvent ev;
        ev.kind = ccb::sim::combat::CombatEventKind::emp_pulse;
        ev.commit.kind = ccb::sim::combat::CombatKind::emp;
        const tripoint_abs_ms abs_p = here.get_abs( p );
        ev.commit.origin = { abs_p.x(), abs_p.y(), abs_p.z() };
        ev.commit.impact_pos = ev.commit.origin;
        ccb::sim::combat::default_combat_event_bus().publish( ev );
    }
}
void resonance_cascade( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    Character &player_character = rt.player();
    const time_duration maxglow = time_duration::from_turns( 100 - 5 * trig_dist( p,
                                  player_character.pos_bub() ) );
    if( maxglow > 0_turns ) {
        const time_duration minglow = std::max( 0_turns, time_duration::from_turns( 60 - 5 * trig_dist( p,
                                                player_character.pos_bub() ) ) );
        player_character.add_effect( effect_teleglow, ccb::sim::random::range( &rt,
                                     minglow, maxglow ) * 100 );
    }
    int startx = p.x() < 8 ? 0 : p.x() - 8;
    int endx = p.x() + 8 >= SEEX * 3 ? SEEX * 3 - 1 : p.x() + 8;
    int starty = p.y() < 8 ? 0 : p.y() - 8;
    int endy = p.y() + 8 >= SEEY * 3 ? SEEY * 3 - 1 : p.y() + 8;
    tripoint_bub_ms dest( startx, starty, p.z() );
    map &here = rt.current_map();
    for( int &i = dest.x(); i <= endx; i++ ) {
        for( int &j = dest.y(); j <= endy; j++ ) {
            switch( ccb::sim::random::range( &rt, 1, 80 ) ) {
                case 1:
                case 2:
                    emp_blast( rt, dest );
                    break;
                case 3:
                case 4:
                case 5:
                    for( int k = i - 1; k <= i + 1; k++ ) {
                        for( int l = j - 1; l <= j + 1; l++ ) {
                            field_type_id type = fd_null;
                            switch( ccb::sim::random::range( &rt, 1, 7 ) ) {
                                case 1:
                                    type = fd_blood;
                                    break;
                                case 2:
                                    type = fd_bile;
                                    break;
                                case 3:
                                case 4:
                                    type = fd_slime;
                                    break;
                                case 5:
                                    type = fd_fire;
                                    break;
                                case 6:
                                case 7:
                                    type = fd_nuke_gas;
                                    break;
                            }
                            if( !ccb::sim::random::chance( &rt, 3 ) ) {
                                here.add_field( { k, l, p.z()}, type, 3 );
                            }
                        }
                    }
                    break;
                case  6:
                case  7:
                case  8:
                case  9:
                case 10:
                    here.trap_set( dest, tr_portal );
                    break;
                case 11:
                case 12:
                    here.trap_set( dest, tr_goo );
                    break;
                case 13:
                case 14:
                case 15: {
                    std::vector<MonsterGroupResult> spawn_details =
                        MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr, nullptr, false, nullptr, false,
                                &rt );
                    for( const MonsterGroupResult &mgr : spawn_details ) {
                        ccb::domains::game::place_critter_at( rt, mgr.id, dest );
                    }
                }
                break;
                case 16:
                case 17:
                case 18:
                    ccb::domains::maps::destroy( here,  dest );
                    break;
                case 19:
                    explosion( &player_character, &here, dest, ccb::sim::random::range( &rt, 1, 10 ),
                               ccb::sim::random::range( &rt, 0,
                                                        1 ) * ccb::sim::random::range( &rt, 0, 6 ),
                               ccb::sim::random::chance( &rt, 4 ) );
                    break;
                default:
                    break;
            }
        }
    }
}


} // namespace explosion_handler
