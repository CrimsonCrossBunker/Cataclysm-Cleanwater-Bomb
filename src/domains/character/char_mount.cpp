#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "game.h"
#include "item_activation.h"
#include "item_consumption.h"
#include "sim/world/world_runtime.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "sim/world/choice_session.h"


static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_leashed( "leashed" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_mech_recon_vision( "mech_recon_vision" );
static const efftype_id effect_monster_saddled( "monster_saddled" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const efftype_id effect_tied( "tied" );
static const limb_score_id limb_score_balance( "balance" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_reaction( "reaction" );
static const move_mode_id move_mode_run( "run" );
static const move_mode_id move_mode_walk( "walk" );
static const skill_id skill_swimming( "swimming" );

void ccb::domains::character::mount_creature( Character &char_self,  monster &z )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();

    tripoint_bub_ms pnt = z.pos_bub();
    shared_ptr_fast<monster> mons = g->shared_from( z );
    if( mons == nullptr ) {
        add_msg_debug( debugmode::DF_CHARACTER, "mount_creature(): monster not found in critter_tracker" );
        return;
    }

    char_self.add_effect( effect_riding, 1_turns, true );
    z.add_effect( effect_ridden, 1_turns, true );
    if( z.has_effect( effect_tied ) ) {
        z.remove_effect( effect_tied );
        z.remove_effect( effect_led_by_leash );
        z.remove_effect( effect_leashed );
        if( z.tied_item ) {
            char_self.i_add( *z.tied_item );
            z.tied_item.reset();
        }
    }
    z.mounted_player_id = char_self.getID();
    if( z.has_effect( effect_harnessed ) ) {
        z.remove_effect( effect_harnessed );
        char_self.add_msg_if_player( m_info, _( "You remove the %s's harness." ), z.get_name() );
    }
    char_self.body_state().mounted_creature = mons;
    mons->mounted_player = (&char_self);
    avatar &player_avatar = char_self.world() != nullptr ? char_self.world()->u() : g->runtime().u();
    if( &char_self == &player_avatar && player_avatar.get_grab_type() != object_type::NONE ) {
        ccb::sim::messages::push( char_self.world(),  m_warning, _( "You let go of the grabbed object." ) );
        player_avatar.grab( object_type::NONE );
    }
    char_self.add_msg_if_player( m_good, _( "You climb on the %s." ), z.get_name() );
    if( z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        if( !z.type->mech_weapon.is_empty() ) {
            item mechwep = item( z.type->mech_weapon );
            char_self.set_wielded_item( mechwep );
        }
        char_self.add_msg_if_player( m_good, _( "You hear your %s whir to life." ), z.get_name() );
    }
    if( &char_self == &player_avatar ) {
        if( player_avatar.is_hauling() ) {
            ccb::domains::character::stop_hauling( player_avatar );
        }
        g->place_player( pnt );
    } else {
        char_self.setpos( here, pnt );
    }
    z.facing = char_self.facing;
    // some rideable mechs have night-vision
    ccb::domains::character::recalc_sight_limits( char_self );
    if( &char_self == &player_avatar && z.has_flag( mon_flag_MECH_RECON_VISION ) ) {
        char_self.add_effect( effect_mech_recon_vision, 1_turns, true );
        // mech night-vision counts as optics for overmap sight range.
        g->update_overmap_seen();
    }

    // Switch from potentially invalid crouch or prone to trot
    // Trot is sustained and doesn't spend stamina, so it's a good default for animal riding
    if( char_self.get_steed_type() == steed_type::ANIMAL ) {
        char_self.set_movement_mode( move_mode_run );
    }

    char_self.mod_moves( -100 );
}

bool ccb::domains::character::try_mount_creature( Character &char_self,  monster &z )
{
    if( z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        ccb::domains::character::mount_creature( char_self,  z );
        return char_self.body_state().mounted_creature.get() == &z;
    }
    if( !char_self.can_mount( z ) ) {
        return false;
    }

    const riding_config &config = get_riding_config();
    const bool saddled = z.has_effect( effect_monster_saddled );
    const double difficulty = std::max( 0.0,
                                        static_cast<double>( saddled ? config.saddled_mount_difficulty :
                                            config.unsaddled_mount_difficulty ) +
                                        z.pet_equipment_mount_threshold_delta() );
    const double ability = char_self.get_skill_level( skill_swimming ) * config.mount_skill_weight +
                           char_self.get_dex() * config.mount_dexterity_weight;
    const int success_chance = std::clamp(
                                   static_cast<int>( std::round( 50.0 + ( ability - difficulty ) * 10.0 ) ), 5, 95 );

    char_self.practice( skill_swimming, 1 );
    if( !ccb::sim::random::ratio( char_self.world(),  success_chance, 100 ) ) {
        char_self.mod_moves( -100 );
        char_self.add_msg_if_player( m_bad, _( "You fail to mount the %s." ), z.get_name() );
        return false;
    }

    ccb::domains::character::mount_creature( char_self,  z );
    return true;
}

bool ccb::domains::character::check_mount_will_move( Character &char_self,  const tripoint_bub_ms &dest_loc )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();

    if( !char_self.is_mounted() ) {
        return true;
    }
    const riding_config &config = get_riding_config();
    if( char_self.get_steed_type() == steed_type::ANIMAL &&
        ccb::sim::random::chance( char_self.world(),  config.move_practice_chance ) ) {
        char_self.practice( skill_swimming, config.move_practice );
    }
    if( char_self.body_state().mounted_creature->has_flag( mon_flag_COMBAT_MOUNT ) ) {
        return true;
    }
    double refusal_chance = 0.0;
    const monster *refusal_source = nullptr;
    if( char_self.body_state().mounted_creature && char_self.body_state().mounted_creature->type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) ) {
        for( const monster &critter : g->all_monsters() ) {
            if( critter.is_hallucination() ) {
                continue;
            }
            Creature::Attitude att = critter.attitude_to( char_self );
            if( att == Creature::Attitude::HOSTILE && char_self.sees( here, critter ) &&
                rl_dist( dest_loc, critter.pos_bub( here ) ) < rl_dist( char_self.pos_abs(), critter.pos_abs() ) ) {
                const double candidate_chance = ccb::domains::character::mount_move_refusal_chance( char_self,  critter );
                if( candidate_chance > refusal_chance ) {
                    refusal_chance = candidate_chance;
                    refusal_source = &critter;
                }
            }
        }
    }
    if( refusal_chance > 0.0 && ccb::sim::random::ratio( char_self.world(),  refusal_chance, 100.0 ) ) {
        if( refusal_source != nullptr ) {
            add_msg_debug( debugmode::DF_CHARACTER,
                           "Mount %s refused approach toward %s at distance %d: %.2f%% chance, athletics %d",
                           char_self.body_state().mounted_creature->get_name(), refusal_source->get_name(),
                           rl_dist( char_self.pos_abs(), refusal_source->pos_abs() ), refusal_chance,
                           char_self.get_skill_level( skill_swimming ) );
        }
        char_self.add_msg_if_player( _( "You fail to budge your %s!" ), char_self.body_state().mounted_creature->get_name() );
        return false;
    }
    return true;
}

static double mounted_fear_multiplier( const Character &rider, const monster &mount )
{
    const riding_config &config = get_riding_config();
    double result = std::clamp( 1.0 - rider.get_skill_level( skill_swimming ) *
                                config.spook_skill_reduction, 0.0, 1.0 );
    if( mount.friendly == -1 ) {
        result *= config.tamed_mount_fear_multiplier;
    }
    result *= rider.get_limb_score( limb_score_grip );
    if( mount.has_effect( effect_monster_saddled ) ) {
        result *= 0.5;
    }
    if( mount.has_flag( mon_flag_COMBAT_MOUNT ) ) {
        result *= 0.5;
    }
    return result * mount.pet_equipment_spook_multiplier();
}

double ccb::domains::character::mount_move_refusal_chance( const Character &char_self,  const monster &critter )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();
    if( !char_self.is_mounted() || !char_self.body_state().mounted_creature || critter.is_hallucination() ||
        !char_self.body_state().mounted_creature->type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) ||
        char_self.body_state().mounted_creature->has_flag( mon_flag_COMBAT_MOUNT ) ||
        critter.attitude_to( char_self ) != Creature::Attitude::HOSTILE || !char_self.sees( here, critter ) ) {
        return 0.0;
    }

    const riding_config &config = get_riding_config();
    const int distance = rl_dist( char_self.pos_abs(), critter.pos_abs() );
    if( distance > config.mount_refusal_distance ) {
        return 0.0;
    }

    const double proximity = static_cast<double>( config.mount_refusal_distance + 1 - distance ) /
                             config.mount_refusal_distance;
    double chance = config.mount_refusal_base_chance * proximity;
    if( critter.get_size() >= char_self.body_state().mounted_creature->get_size() ) {
        chance *= 2.0;
    }
    chance -= 0.25 * char_self.get_dex();
    chance -= 0.1 * char_self.get_str();
    chance *= mounted_fear_multiplier( char_self, *char_self.body_state().mounted_creature );
    return std::clamp( chance, 0.1, 100.0 );
}

double ccb::domains::character::mount_spook_chance( const Character &char_self,  const monster &critter )
{
    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();
    if( !char_self.is_mounted() || !char_self.body_state().mounted_creature || critter.is_hallucination() ||
        !char_self.body_state().mounted_creature->type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) ||
        critter.attitude_to( char_self ) != Creature::Attitude::HOSTILE || !char_self.sees( here, critter ) ) {
        return 0.0;
    }
    const int distance = rl_dist( char_self.pos_abs(), critter.pos_abs() );
    if( distance > 10 ) {
        return 0.0;
    }

    double chance = 1.0 + 10 - distance;
    if( critter.get_size() >= char_self.body_state().mounted_creature->get_size() ) {
        chance *= 2;
    }
    chance -= 0.25 * char_self.get_dex();
    chance -= 0.1 * char_self.get_str();
    chance *= mounted_fear_multiplier( char_self, *char_self.body_state().mounted_creature );
    return std::max( 0.1, chance );
}

bool ccb::domains::character::check_mount_is_spooked( Character &char_self )
{
    if( !char_self.is_mounted() ) {
        return false;
    }
    for( const monster &critter : g->all_monsters() ) {
        const double chance = ccb::domains::character::mount_spook_chance( char_self,  critter );
        if( chance > 0.0 && ccb::sim::random::ratio( char_self.world(),  chance, 100.0 ) ) {
            ccb::domains::character::forced_dismount( char_self );
            return true;
        }
    }
    return false;
}

void ccb::domains::character::check_mounted_balance( Character &char_self,  int damage )
{
    if( damage <= 0 || !char_self.is_mounted() || char_self.get_steed_type() != steed_type::ANIMAL ) {
        return;
    }

    const riding_config &config = get_riding_config();
    const double skill_factor = std::max( 0.2,
                                          1.0 - char_self.get_skill_level( skill_swimming ) * config.balance_skill_reduction );
    const double equipment_factor = char_self.body_state().mounted_creature->pet_equipment_fear_multiplier();
    const double fall_chance = std::clamp(
                                   ( config.melee_fall_base_chance + damage * config.melee_fall_damage_scale ) *
                                   skill_factor * equipment_factor, 0.0, 95.0 );
    char_self.practice( skill_swimming, 1 );
    if( ccb::sim::random::ratio( char_self.world(),  fall_chance, 100.0 ) ) {
        ccb::domains::character::forced_dismount( char_self );
    }
}

bool ccb::domains::character::cant_do_mounted( const Character &char_self,  bool msg )
{
    if( char_self.is_mounted() ) {
        if( msg ) {
            char_self.add_msg_player_or_npc( m_info, _( "You can't do that while mounted." ),
                                   _( "<npcname> can't do that while mounted." ) );
        }
        return true;
    }
    return false;
}

bool Character::is_mounted() const
{
    return has_effect( effect_riding ) && body_state_.mounted_creature;
}

void ccb::domains::character::forced_dismount( Character &char_self )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();

    char_self.remove_effect( effect_riding );
    char_self.remove_effect( effect_mech_recon_vision );
    bool mech = false;
    if( char_self.body_state().mounted_creature ) {
        auto *mon = char_self.body_state().mounted_creature.get();
        if( mon->has_flag( mon_flag_RIDEABLE_MECH ) && !mon->type->mech_weapon.is_empty() ) {
            mech = true;
            char_self.remove_item( char_self.inventory_state().weapon );
        }
        mon->mounted_player_id = character_id();
        mon->remove_effect( effect_ridden );
        mon->add_effect( effect_controlled, 5_turns );
        char_self.body_state().mounted_creature = nullptr;
        mon->mounted_player = nullptr;
    }
    std::vector<tripoint_bub_ms> valid;
    valid.reserve( 8 );
    for( const tripoint_bub_ms &jk : here.points_in_radius( char_self.pos_bub( here ), 1 ) ) {
        if( g->is_empty( jk ) ) {
            valid.push_back( jk );
        }
    }
    if( !valid.empty() ) {
        char_self.setpos( here, random_entry( char_self.world(),  valid ) );
        if( mech ) {
            char_self.add_msg_player_or_npc( m_bad, _( "You are ejected from your mech!" ),
                                   _( "<npcname> is ejected from their mech!" ) );
        } else {
            char_self.add_msg_player_or_npc( m_bad, _( "You fall off your mount!" ),
                                   _( "<npcname> falls off their mount!" ) );
        }
        const int dodge = char_self.get_dodge();
        const int damage = std::max( 0, ccb::sim::random::range( char_self.world(),  1,
                                     20 ) - ccb::sim::random::range( char_self.world(),  dodge, dodge * 2 ) );
        bodypart_id hit = bodypart_str_id::NULL_ID();
        switch( ccb::sim::random::range( char_self.world(),  1, 10 ) ) {
            case  1:
                if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                    hit = body_part_foot_l;
                } else {
                    hit = body_part_foot_r;
                }
                break;
            case  2:
            case  3:
            case  4:
                if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                    hit = body_part_leg_l;
                } else {
                    hit = body_part_leg_r;
                }
                break;
            case  5:
            case  6:
            case  7:
                if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                    hit = body_part_arm_l;
                } else {
                    hit = body_part_arm_r;
                }
                break;
            case  8:
            case  9:
                hit = body_part_torso;
                break;
            case 10:
                hit = body_part_head;
                break;
        }
        if( damage > 0 ) {
            char_self.add_msg_if_player( m_bad, _( "You hurt yourself!" ) );
            // FIXME: Hardcoded damage type
            char_self.deal_damage( nullptr, hit, damage_instance( damage_bash, damage ) );
            if( &char_self == &( char_self.world() != nullptr ? char_self.world()->u() : g->runtime().u() ) ) {
                ( *( char_self.world() != nullptr ? *char_self.world() : g->runtime() ).memorial() ).add(
                    pgettext( "memorial_male", "Fell off a mount." ),
                    pgettext( "memorial_female", "Fell off a mount." ) );
            }
            char_self.check_dead_state( &here );
        }
        char_self.add_effect( effect_downed, 5_turns, true );
    } else {
        add_msg_debug( debugmode::DF_CHARACTER,
                       "Forced_dismount could not find a square to deposit player" );
    }
    if( &char_self == &( char_self.world() != nullptr ? char_self.world()->u() : g->runtime().u() ) ) {
        avatar &player_character = char_self.world() != nullptr ? char_self.world()->u() :
                                   g->runtime().u();
        if( player_character.get_grab_type() != object_type::NONE ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "You let go of the grabbed object." ) );
            player_character.grab( object_type::NONE );
        }
        char_self.set_movement_mode( move_mode_walk );
        if( player_character.is_auto_moving() || player_character.has_destination() ||
            player_character.has_destination_activity() ) {
            ccb::domains::character::abort_automove( player_character );
        }
        g->update_map( player_character );
    }
    if( char_self.mind().activity ) {
        char_self.cancel_activity();
    }
    char_self.mod_moves( -char_self.get_speed() * 1.5 );
}

void ccb::domains::character::dismount( Character &char_self )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();

    if( !char_self.is_mounted() ) {
        add_msg_debug( debugmode::DF_CHARACTER, "dismount called when not riding" );
        return;
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            char_self.world() != nullptr ? char_self.world() : ( g != nullptr ? &g->runtime() : nullptr ),
            ccb::protocol::ChoiceSpec::target_coord( "character::dismount", _( "Dismount where?" ) ) );
    if( ans != nullptr && !ans->cancelled && ans->target_coord ) {
        const tripoint_abs_ms abs_pt(
            ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
        if( !here.inbounds( abs_pt ) ) {
            return;
        }
        const std::optional<tripoint_bub_ms> pnt( here.get_bub( abs_pt ) );
        if( !g->is_empty( *pnt ) ) {
            ccb::sim::messages::push( char_self.world(),  m_warning, _( "You cannot dismount there!" ) );
            return;
        }

        char_self.remove_effect( effect_riding );
        char_self.remove_effect( effect_mech_recon_vision );
        monster *critter = char_self.body_state().mounted_creature.get();
        critter->mounted_player_id = character_id();
        if( critter->has_flag( mon_flag_RIDEABLE_MECH ) && !critter->type->mech_weapon.is_empty() &&
            char_self.inventory_state().weapon.typeId() == critter->type->mech_weapon ) {
            char_self.remove_item( char_self.inventory_state().weapon );
        }
        avatar &player_character = char_self.world() != nullptr ? char_self.world()->u() :
                                   g->runtime().u();
        if( &char_self == &player_character && player_character.get_grab_type() != object_type::NONE ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "You let go of the grabbed object." ) );
            player_character.grab( object_type::NONE );
        }
        critter->remove_effect( effect_ridden );
        critter->add_effect( effect_controlled, 5_turns );
        char_self.body_state().mounted_creature = nullptr;
        critter->mounted_player = nullptr;
        char_self.setpos( here, *pnt );
        char_self.mod_moves( -100 );
        char_self.set_movement_mode( move_mode_walk );
    }
}

float Character::stability_roll() const
{
    /** @EFFECT_STR improves player stability roll */

    /** Balance and reaction scores influence stability rolls */

    /** @EFFECT_MELEE improves player stability roll */
    return ( get_melee() + get_str() ) * ( ( get_limb_score( limb_score_balance ) * 3 + get_limb_score(
                limb_score_reaction ) ) / 4.0f );
}


steed_type Character::get_steed_type() const
{
    steed_type steed;
    if( is_mounted() ) {
        if( body_state_.mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            steed = steed_type::MECH;
        } else {
            steed = steed_type::ANIMAL;
        }
    } else {
        steed = steed_type::NONE;
    }
    return steed;
}

double ccb::domains::character::mount_speed( const Character &char_self )
{
    if( !char_self.is_mounted() ) {
        return 0.0;
    }
    if( char_self.get_steed_type() == steed_type::MECH ) {
        return char_self.body_state().mounted_creature->get_speed();
    }
    const riding_config &config = get_riding_config();
    return char_self.body_state().mounted_creature->get_speed() * ( char_self.is_running() ? config.animal_trot_speed_multiplier :
            config.animal_walk_speed_multiplier );
}


bool Character::is_driving() const
{
    map &here = ( world() != nullptr &&
                  world()->active_map_context() != nullptr ) ? world()->current_map() :
                g->runtime().current_map();
    const optional_vpart_position vp = here.veh_at( pos_bub() );
    return vp && vp->vehicle().is_moving() && vp->vehicle().player_in_control( here, *this );
}
