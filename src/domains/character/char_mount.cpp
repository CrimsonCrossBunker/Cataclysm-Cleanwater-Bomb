#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/systems/weighted_list.h"

#include "domains/character/character_action_guard.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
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

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/combat/combat_training.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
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
    map &here = char_self.active_map();

    tripoint_bub_ms pnt = z.pos_bub();
    shared_ptr_fast<monster> mons = ( char_self.world() != nullptr &&
                                      char_self.world()->creatures() != nullptr ) ?
                                    char_self.world()->creatures()->shared_from( z ) : nullptr;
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
    Character *const player_avatar = char_self.world() != nullptr ? char_self.world()->primary_avatar() : nullptr;
    if( player_avatar != nullptr && &char_self == player_avatar &&
        player_avatar->get_grab_type() != object_type::NONE ) {
        ccb::sim::messages::push( char_self.world(), m_warning, _( "You let go of the grabbed object." ) );
        player_avatar->grab( object_type::NONE );
    }
    char_self.add_msg_if_player( m_good, _( "You climb on the %s." ), z.get_name() );
    if( z.has_flag( mon_flag_RIDEABLE_MECH ) ) {
        if( !z.type->mech_weapon.is_empty() ) {
            item mechwep = item( z.type->mech_weapon );
            char_self.set_wielded_item( mechwep );
        }
        char_self.add_msg_if_player( m_good, _( "You hear your %s whir to life." ), z.get_name() );
    }
    if( &char_self == player_avatar ) {
        if( player_avatar->is_hauling() ) {
            ccb::domains::character::stop_hauling( *player_avatar );
        }
        if( char_self.world() != nullptr ) {
            ccb::domains::game::place_player( *char_self.world(), pnt );
        } else {
            char_self.setpos( here, pnt );
        }
    } else {
        char_self.setpos( here, pnt );
    }
    z.facing = char_self.facing;
    // some rideable mechs have night-vision
    ccb::domains::character::recalc_sight_limits( char_self );
    if( &char_self == player_avatar && z.has_flag( mon_flag_MECH_RECON_VISION ) ) {
        char_self.add_effect( effect_mech_recon_vision, 1_turns, true );
        // mech night-vision counts as optics for overmap sight range.
        if( char_self.world() != nullptr ) {
            ccb::domains::game::update_overmap_seen( *char_self.world() );
        }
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
    const map &here = char_self.active_map();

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
    if( char_self.body_state().mounted_creature &&
        char_self.body_state().mounted_creature->type->has_fear_trigger( mon_trigger::HOSTILE_CLOSE ) &&
        char_self.world() != nullptr && char_self.world()->creatures() != nullptr ) {
        for( const monster &critter : char_self.world()->creatures()->all_monsters() ) {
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
    const map &here = char_self.active_map();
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
    const map &here = char_self.active_map();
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
    if( !char_self.is_mounted() || char_self.world() == nullptr || char_self.world()->creatures() == nullptr ) {
        return false;
    }
    for( const monster &critter : char_self.world()->creatures()->all_monsters() ) {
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
    map &here = char_self.active_map();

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
        if( here.world() != nullptr && ccb::domains::game::is_empty( *here.world(), jk ) ) {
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
            if( char_self.world() != nullptr && char_self.world()->primary_avatar() == &char_self &&
                char_self.world()->memorial() != nullptr ) {
                char_self.world()->memorial()->add(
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
    if( char_self.world() != nullptr && char_self.world()->primary_avatar() == &char_self ) {
        Character &player_character = *char_self.world()->primary_avatar();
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
        ccb::domains::game::update_map( *char_self.world(), player_character );
    }
    if( char_self.mind().activity ) {
        char_self.cancel_activity();
    }
    char_self.mod_moves( -char_self.get_speed() * 1.5 );
}

void ccb::domains::character::dismount( Character &char_self )
{
    map &here = char_self.active_map();

    if( !char_self.is_mounted() ) {
        add_msg_debug( debugmode::DF_CHARACTER, "dismount called when not riding" );
        return;
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            char_self.world(),
            ccb::protocol::ChoiceSpec::target_coord( "character::dismount", _( "Dismount where?" ) ) );
    if( ans != nullptr && !ans->cancelled && ans->target_coord ) {
        const tripoint_abs_ms abs_pt(
            ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
        if( !here.inbounds( abs_pt ) ) {
            return;
        }
        const std::optional<tripoint_bub_ms> pnt( here.get_bub( abs_pt ) );
        if( here.world() == nullptr || !ccb::domains::game::is_empty( *here.world(), *pnt ) ) {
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
        Character *const player_character = char_self.world() != nullptr ? char_self.world()->primary_avatar() : nullptr;
        if( player_character != nullptr && &char_self == player_character &&
            player_character->get_grab_type() != object_type::NONE ) {
            ccb::sim::messages::push( player_character->world(),  m_warning,
                                      _( "You let go of the grabbed object." ) );
            player_character->grab( object_type::NONE );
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
    map &here = active_map();
    const optional_vpart_position vp = here.veh_at( pos_bub() );
    return vp && vp->vehicle().is_moving() && vp->vehicle().player_in_control( here, *this );
}
