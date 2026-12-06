#include "domains/iuse/iuse_actor.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_recover( "recover" );
static const json_character_flag json_flag_NO_LIMB_FIRST_AID( "NO_LIMB_FIRST_AID" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const skill_id skill_firstaid( "firstaid" );


void heal_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "move_cost", move_cost );

    optional( obj, false, "limb_power", limb_power, 0 );
    optional( obj, false, "bandages_power", bandages_power, 0 );
    optional( obj, false, "bandages_scaling", bandages_scaling, 0.25f * bandages_power );
    optional( obj, false, "disinfectant_power", disinfectant_power, 0 );
    optional( obj, false, "disinfectant_scaling", disinfectant_scaling, 0.25f * disinfectant_power );

    optional( obj, false, "head_power", head_power, 0.8f * limb_power );
    optional( obj, false, "torso_power", torso_power, 1.5f * limb_power );

    optional( obj, false, "limb_scaling", limb_scaling, 0.25f * limb_power );
    double scaling_ratio = limb_power < 0.0001f ? 0.0 :
                           static_cast<double>( limb_scaling / limb_power );
    optional( obj, false, "head_scaling", head_scaling, scaling_ratio * head_power );
    optional( obj, false, "torso_scaling", torso_scaling, scaling_ratio * torso_power );

    optional( obj, false, "bleed", bleed, 0 );
    optional( obj, false, "bite", bite, 0.0f );
    optional( obj, false, "infect", infect, 0.0f );

    optional( obj, false, "effects", effects );

    const bool does_instant_healing = limb_power || head_power || torso_power;
    const bool heal_over_time = bandages_power;
    const bool stops_bleed = bleed;
    const bool has_any_disinfect = disinfectant_power || bite || infect;
    const bool has_scripted_effect = obj.has_array( "effects" );
    if( !does_instant_healing && !heal_over_time && !stops_bleed
        && !has_any_disinfect && !has_scripted_effect ) {
        obj.throw_error( _( "Heal actor is missing any valid healing effect" ) );
    }

    if( obj.has_string( "used_up_item" ) ) {
        mandatory( obj, false, "used_up_item", used_up_item_id );
    } else if( obj.has_object( "used_up_item" ) ) {
        JsonObject u = obj.get_object( "used_up_item" );
        mandatory( u, false, "id", used_up_item_id );
        optional( u, false, "quantity", used_up_item_quantity, 1 );
        optional( u, false, "charges", used_up_item_charges, 1 );
        optional( u, false, "flags", used_up_item_flags );
    }
}

static Character &get_patient( Character &healer, map *here, const tripoint_bub_ms &pos )
{
    if( healer.pos_bub( *here ) == pos ) {
        return healer;
    }
    const ccb::sim::WorldRuntime *const world =
        healer.world() != nullptr ? healer.world()
        : ( here != nullptr ? here->world() : nullptr );
    if( world == nullptr || world->creatures() == nullptr ) {
        throw std::logic_error( "get_patient requires bound WorldRuntime creatures" );
    }

    Character *const person = world->creatures()->creature_at<Character>( here->get_abs( pos ) );
    if( !person ) {
        // Default to heal self on failure not to break old functionality
        add_msg_debug( debugmode::DF_IUSE, "No heal target at position %d,%d,%d", pos.x(), pos.y(),
                       pos.z() );
        return healer;
    }

    return *person;
}

std::optional<int> heal_actor::use( Character *p, item &it, map *here,
                                    const tripoint_bub_ms &pos ) const
{
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( it.is_filthy() ) {
        p->add_msg_if_player( m_info, _( "You can't use filthy items for healing." ) );
        return std::nullopt;
    }

    Character &patient = get_patient( *p, here, pos );
    if( p != nullptr && p->world() != nullptr && p == &p->world()->player() &&
        p->world()->mp_hooks() != nullptr &&
        p->world()->mp_hooks()->is_client_mode( *p->world() ) ) {
        for( const item_location &source : p->all_items_loc() ) {
            if( source.get_item() == &it ) {
                select_client_healing( *p, source, &patient );
                break;
            }
        }
        return 0;
    }
    const bodypart_str_id hpp = use_healing_item( *p, patient, it, false ).id();
    if( hpp == bodypart_str_id::NULL_ID() ) {
        return std::nullopt;
    }

    p->assign_activity( firstaid_activity_actor( healing_cost( *p ), it.tname(), patient.getID() ) );

    // Player: Only time this item_location gets used in firstaid::finish() is when activating the item's
    // container from the inventory window, so an item_on_person impl is all that is needed.
    // Otherwise the proper item_location provided by menu selection supercedes it in consume::finish().
    // NPC: Will only use its inventory for first aid items.
    p->mind().activity.targets.emplace_back( *p, &it );
    p->mind().activity.str_values.emplace_back( hpp.c_str() );
    p->set_moves( 0 );
    return 0;
}

int heal_actor::healing_cost( const Character &healer ) const
{
    int cost = move_cost;
    cost = healer.has_proficiency( proficiency_prof_wound_care_expert ) ? cost / 2 : cost;
    return healer.has_proficiency( proficiency_prof_wound_care ) ? cost / 2 : cost;
}

std::unique_ptr<iuse_actor> heal_actor::clone() const
{
    return std::make_unique<heal_actor>( *this );
}

int heal_actor::get_heal_value( const Character &healer, bodypart_id healed ) const
{
    int heal_base;
    float bonus_mult;
    if( healed == bodypart_id( "head" ) ) {
        heal_base = head_power;
        bonus_mult = head_scaling;
    } else if( healed == bodypart_id( "torso" ) ) {
        heal_base = torso_power;
        bonus_mult = torso_scaling;
    } else {
        heal_base = limb_power;
        bonus_mult = limb_scaling;
    }

    if( heal_base > 0 ) {
        /** @EFFECT_FIRSTAID increases healing item effects */
        return round( heal_base + bonus_mult * healer.get_skill_level( skill_firstaid ) );
    }

    return heal_base;
}

int heal_actor::get_bandaged_level( const Character &healer ) const
{
    if( bandages_power > 0 ) {
        float prof_bonus = healer.get_skill_level( skill_firstaid );
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care ) ?
                     prof_bonus + 1 : prof_bonus;
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care_expert ) ?
                     prof_bonus + 2 : prof_bonus;
        /** @EFFECT_FIRSTAID increases healing item effects */
        float total_bonus = bandages_power + bandages_scaling * prof_bonus;
        total_bonus = healer.enchantment_cache->modify_value( enchant_vals::mod::BANDAGE_BONUS,
            total_bonus );
        return round( total_bonus );
    }

    return bandages_power;
}

int heal_actor::get_disinfected_level( const Character &healer ) const
{
    if( disinfectant_power > 0 ) {
        /** @EFFECT_FIRSTAID increases healing item effects */
        float prof_bonus = healer.get_skill_level( skill_firstaid );
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care ) ?
                     prof_bonus + 1 : prof_bonus;
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care_expert ) ?
                     prof_bonus + 2 : prof_bonus;
        float total_bonus = disinfectant_power + disinfectant_scaling * prof_bonus;
        total_bonus = healer.enchantment_cache->modify_value( enchant_vals::mod::DISINFECTANT_BONUS,
            total_bonus );
        return round( total_bonus );
    }

    return disinfectant_power;
}

int heal_actor::get_stopbleed_level( const Character &healer ) const
{
    if( bleed > 0 ) {
        /** @EFFECT_FIRSTAID increases healing item effects */
        float prof_bonus = healer.get_skill_level( skill_firstaid ) / 2;
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care ) ?
                     prof_bonus + 1 : prof_bonus;
        prof_bonus = healer.has_proficiency( proficiency_prof_wound_care_expert ) ?
                     prof_bonus + 2 : prof_bonus;
        float total_bonus = bleed * prof_bonus;
        total_bonus = healer.enchantment_cache->modify_value( enchant_vals::mod::BLEED_STOP_BONUS,
            total_bonus );
        return round( total_bonus );
    }

    return bleed;
}

static void apply_used_up_heal_item( Character &healer, item &it, const itype_id &used_up_item_id,
                                     const std::set<flag_id> &used_up_item_flags,
                                     const int used_up_item_charges, const int used_up_item_quantity )
{
    if( used_up_item_id.is_empty() ) {
        return;
    }
    if( it.is_tool() ) {
        if( it.count_by_charges() && it.charges > 1 ) {
            item used_up( it );
            used_up.charges = 1;
            used_up.convert( used_up_item_id, &healer );
            for( const auto &flag : used_up_item_flags ) {
                used_up.set_flag( flag );
            }
            it.charges -= 1;
            healer.i_add_or_drop( used_up );
        } else {
            it.convert( used_up_item_id, &healer );
            for( const auto &flag : used_up_item_flags ) {
                it.set_flag( flag );
            }
        }
        return;
    }
    item used_up( used_up_item_id, ccb::domains::items::birthday( it ) );
    used_up.charges = used_up_item_charges;
    for( const auto &flag : used_up_item_flags ) {
        used_up.set_flag( flag );
    }
    healer.i_add_or_drop( used_up, used_up_item_quantity );
}

int heal_actor::finish_using( Character &healer, Character &patient, item &it,
                              bodypart_id healed ) const
{
    if( healer.world() == nullptr || healer.world()->active_map_context() == nullptr ) {
        throw std::logic_error( "heal_actor::finish_using requires WorldRuntime map context" );
    }
    const map &here = healer.world()->current_map();

    float practice_amount = limb_power * 3.0f;
    const int dam = get_heal_value( healer, healed );
    const int cur_hp = patient.get_part_hp_cur( healed );

    if( ( cur_hp >= 1 ) && ( dam > 0 ) ) {
        patient.heal( healed, dam );
    } else if( ( cur_hp >= 1 ) && ( dam < 0 ) ) {
        patient.apply_damage( nullptr, healed, -dam );
    }

    Character &player_character = healer.world()->player();
    const bool u_see = &healer == &player_character ||
                       &patient == &player_character ||
                       player_character.sees( here, healer ) || player_character.sees( here, patient );
    const bool player_healing_player = &healer == &player_character &&
                                       &patient == &player_character;
    const auto heal_msg = [&]( game_message_type msg_type,
    const char *player_player_msg, const char *other_msg ) {
        if( !u_see ) {
            return;
        }
        ccb::sim::messages::push( player_character.world(),  msg_type,
                                  player_healing_player ? player_player_msg : other_msg );
    };

    if( patient.has_effect( effect_bleed, healed ) ) {
        int pwr = 3 * get_stopbleed_level( healer );
        if( patient.worn_with_flag( flag_TOURNIQUET, healed ) ) {
            pwr *= 2;
        }
        if( pwr > patient.get_effect_int( effect_bleed, healed ) ) {
            effect &wound = patient.get_effect( effect_bleed, healed );
            time_duration dur = wound.get_duration() - ( get_stopbleed_level( healer ) *
                                wound.get_int_dur_factor() );
            wound.set_duration( std::max( 0_turns, dur ) );
            if( wound.get_duration() == 0_turns ) {
                heal_msg( m_good, _( "You stop the bleeding." ), _( "The bleeding is stopped." ) );
                patient.remove_effect( effect_bleed, healed );
            } else {
                heal_msg( m_good, _( "You reduce the bleeding, but it's not stopped yet." ),
                          _( "The bleeding is reduced, but not stopped." ) );
            }
        } else {
            heal_msg( m_warning,
                      _( "Your dressing is too ineffective for a bleeding of this extent, and you fail to stop it." ),
                      _( "The wound still bleeds." ) );
        }
        practice_amount += bleed / 3.0f;
    }
    if( patient.has_effect( effect_bite, healed ) ) {
        if( ccb::sim::random::ratio( player_character.world(),  bite, 1.0f ) ) {
            patient.remove_effect( effect_bite, healed );
            heal_msg( m_good, _( "You clean the wound." ), _( "The wound is cleaned." ) );
        } else {
            heal_msg( m_warning, _( "Your wound still aches." ), _( "The wound still looks bad." ) );
        }
        practice_amount += bite * 3.0f;
    }
    if( patient.has_effect( effect_infected, healed ) ) {
        if( ccb::sim::random::ratio( player_character.world(),  infect, 1.0f ) ) {
            const time_duration infected_dur = patient.get_effect_dur( effect_infected, healed );
            patient.remove_effect( effect_infected, healed );
            patient.add_effect( effect_recover, infected_dur );
            heal_msg( m_good, _( "You disinfect the wound." ), _( "The wound is disinfected." ) );
        } else {
            heal_msg( m_warning, _( "Your wound still hurts." ), _( "The wound still looks nasty." ) );
        }
        practice_amount += infect * 10.0f;
    }

    healer.add_msg_if_player( _( "You finish using the %s." ), it.tname() );
    if( u_see && &healer != &player_character ) {
        ccb::sim::messages::push( player_character.world(),  _( "%1$s finishes using the %2$s." ),
                                  healer.disp_name(), it.tname() );
    }
    for( const iuse::effect_data &eff : effects ) {
        patient.add_effect( eff.id, eff.duration, eff.bp, eff.permanent, eff.intensity );
    }

    apply_used_up_heal_item( healer, it, used_up_item_id, used_up_item_flags,
                             used_up_item_charges, used_up_item_quantity );

    if( bandages_power > 0 ) {
        int bandages_intensity = std::max( 1, get_bandaged_level( healer ) );
        patient.add_effect( effect_bandaged, 1_turns, healed );
        effect &e = patient.get_effect( effect_bandaged, healed );
        e.set_duration( e.get_int_dur_factor() * bandages_intensity );
        patient.set_part_damage_bandaged( healed,
                                          patient.get_part_hp_max( healed ) - patient.get_part_hp_cur( healed ) );
        practice_amount += 2 * bandages_intensity;
    }
    if( disinfectant_power > 0 ) {
        int disinfectant_intensity = std::max( 1, get_disinfected_level( healer ) );
        patient.add_effect( effect_disinfected, 1_turns, healed );
        effect &e = patient.get_effect( effect_disinfected, healed );
        e.set_duration( e.get_int_dur_factor() * disinfectant_intensity );
        patient.set_part_damage_disinfected( healed,
                                             patient.get_part_hp_max( healed ) - patient.get_part_hp_cur( healed ) );
        practice_amount += 2 * disinfectant_intensity;
    }
    practice_amount = std::max( 9.0f, practice_amount );
    healer.practice( skill_firstaid, static_cast<int>( practice_amount ) );
    healer.practice_proficiency( proficiency_prof_wound_care,
                                 time_duration::from_turns( practice_amount ) );
    healer.practice_proficiency( proficiency_prof_wound_care_expert,
                                 time_duration::from_turns( practice_amount ) );
    return 1;
}

static bool treatable_part( const Character &patient, const bodypart_id &part,
                            bool bleed, bool bite, bool infect, bool force )
{
    if( !part.is_valid() || !patient.has_part( part ) ||
        part->has_flag( json_flag_NO_LIMB_FIRST_AID ) ) {
        return false;
    }
    return ( infect && patient.has_effect( effect_infected, part ) ) ||
           ( bite && patient.has_effect( effect_bite, part ) ) ||
           ( bleed && patient.has_effect( effect_bleed, part ) ) ||
           ( !patient.is_limb_broken( part ) &&
             ( force || patient.get_part_hp_cur( part ) < patient.get_part_hp_max( part ) ) );
}

bool heal_actor::can_treat_part( const Character &patient, const bodypart_id &part ) const
{
    return treatable_part( patient, part, bleed > 0, bite > 0.0f, infect > 0.0f, false );
}

static bodypart_id pick_part_to_heal(
    const Character &healer, const Character &patient,
    const std::string &menu_header,
    int limb_power, int head_bonus, int torso_bonus,
    int bleed_stop, float bite_chance, float infect_chance,
    bool force, float bandage_power, float disinfectant_power )
{
    const bool bleed = bleed_stop > 0;
    const bool bite = bite_chance > 0.0f;
    const bool infect = infect_chance > 0.0f;
    const bool precise = &healer == &patient ? false :
                         /** @EFFECT_PER slightly increases precision when using first aid on someone else */
                         /** @EFFECT_FIRSTAID increases precision when using first aid on someone else */
                         ( ( healer.get_skill_level( skill_firstaid ) +
                             ( healer.has_proficiency( proficiency_prof_wound_care ) ? 0 : 1 ) +
                             ( healer.has_proficiency( proficiency_prof_wound_care ) ? 0 : 2 ) ) * 4 +
                           healer.get_per() >= 20 );
    while( true ) {
        bodypart_id healed_part = ccb::domains::character::body_window( patient,  menu_header, force, precise,
            limb_power, head_bonus, torso_bonus,
            bleed_stop, bite_chance, infect_chance, bandage_power, disinfectant_power );
        if( healed_part == bodypart_str_id::NULL_ID() ) {
            return healed_part;
        }

        if( healed_part->has_flag( json_flag_NO_LIMB_FIRST_AID ) ) {
            ccb::sim::messages::push( patient.world(),  m_info, _( "You can't use first aid on that limb." ) );
            continue;
        }

        if( treatable_part( patient, healed_part, bleed, bite, infect, force ) ) {
            return healed_part;
        }

        if( patient.is_limb_broken( healed_part ) ) {
            if( healed_part == bodypart_id( "arm_l" ) || healed_part == bodypart_id( "arm_r" ) ) {
                ccb::sim::messages::push( patient.world(),  m_info,
                                          _( "That arm is broken.  It needs surgical attention or a splint." ) );
            } else if( healed_part == bodypart_id( "leg_l" ) || healed_part == bodypart_id( "leg_r" ) ) {
                ccb::sim::messages::push( patient.world(),  m_info,
                                          _( "That leg is broken.  It needs surgical attention or a splint." ) );
            } else {
                debugmsg( "That body part is bugged.  It needs developer's attention." );
            }

            continue;
        }

    }
}

bodypart_id heal_actor::use_healing_item( Character &healer, Character &patient, item &it,
        bool force ) const
{
    bodypart_id healed = bodypart_str_id::NULL_ID();
    const int head_bonus = get_heal_value( healer, bodypart_id( "head" ) );
    const int limb_power = get_heal_value( healer, bodypart_id( "arm_l" ) );
    const int torso_bonus = get_heal_value( healer, bodypart_id( "torso" ) );

    if( !ccb::domains::character::can_use_heal_item( patient,  it ) ) {
        patient.add_msg_player_or_npc( m_bad,
                                       _( "Your biology is not compatible with that item." ),
                                       _( "<npcname>'s biology is not compatible with that item." ) );
        return bodypart_str_id::NULL_ID().id(); // canceled
    }

    if( !( healer.world() != nullptr &&
           healer.world()->controls() != nullptr ? healer.world()->controls()->controlled(
               healer ) : healer.has_native_player_control() ) ) {
        // NPCs heal whatever has sustained the most damage that they can heal but don't
        // rebandage parts unless they are bleeding significantly
        int highest_damage = 0;
        for( bodypart_id part_id : patient.get_all_body_parts( get_body_part_flags::only_main ) ) {
            int damage = 0;
            if( ( !patient.has_effect( effect_bandaged, part_id ) && bandages_power > 0 ) ||
                ( !patient.has_effect( effect_disinfected, part_id ) && disinfectant_power > 0 ) ) {
                damage += patient.get_part_hp_max( part_id ) - patient.get_part_hp_cur( part_id );
                damage += infect * patient.get_effect_dur( effect_infected, part_id ) / 10_minutes;
            }
            if( patient.get_effect_int( effect_bleed, part_id ) > 5 && bleed > 0 ) {
                damage += bleed * patient.get_effect_dur( effect_bleed, part_id ) / 5_minutes;
            }
            if( patient.has_effect( effect_bite, part_id ) && disinfectant_power > 0 ) {
                damage += bite * patient.get_effect_dur( effect_bite, part_id ) / 1_minutes;
            }
            if( damage > highest_damage ) {
                highest_damage = damage;
                healed = part_id;
            }
        }
    } else if( ( patient.world() != nullptr &&
                 patient.world()->controls() != nullptr ? patient.world()->controls()->controlled(
                     patient ) : patient.has_native_player_control() ) ) {
        // Player healing self - let player select
        if( healer.mind().activity.id() != ACT_FIRSTAID ) {
            if( !( healer.world() != nullptr && &healer == &healer.world()->player() ) ) {
                return bodypart_str_id::NULL_ID().id();
            }
            const std::string menu_header = _( "Select a body part for: " ) + it.tname();
            healed = pick_part_to_heal( healer, patient, menu_header, limb_power, head_bonus, torso_bonus,
                                        get_stopbleed_level( healer ), bite, infect, force, get_bandaged_level( healer ),
                                        get_disinfected_level( healer ) );
            if( healed == bodypart_str_id::NULL_ID() ) {
                ccb::sim::messages::push( patient.world(),  m_info, _( "Never mind." ) );
                return bodypart_str_id::NULL_ID().id(); // canceled
            }
            return healed;
        } else {
            // Completed activity, extract body part from it.
            healed =  bodypart_id( healer.mind().activity.str_values[0] );
        }
    } else if( healer.world() != nullptr && &healer == &healer.world()->player() ) {
        // Player healing NPC
        // TODO: Remove this hack, allow using activities on NPCs
        const std::string menu_header = string_format( pgettext( "healing",
            //~ %1$s: patient name, %2$s: healing item name
            "Select a body part of %1$s for %2$s:" ),
            patient.disp_name(), it.tname() );
        healed = pick_part_to_heal( healer, patient, menu_header, limb_power, head_bonus, torso_bonus,
                                    get_stopbleed_level( healer ), bite, infect, force, get_bandaged_level( healer ),
                                    get_disinfected_level( healer ) );
    }

    return healed;
}

void heal_actor::info( const item &it, std::vector<iteminfo> &dump ) const
{
    const Character *const who = ( it.runtime_state().world != nullptr &&
                                   it.runtime_state().world->primary_avatar() != nullptr )
                                 ? &it.runtime_state().world->u() : nullptr;
    info_for_character( it, dump, who );
}

void heal_actor::info_for_character( const item &, std::vector<iteminfo> &dump,
                                     const Character *who ) const
{
    if( head_power > 0 || torso_power > 0 || limb_power > 0 || bandages_power > 0 ||
        disinfectant_power > 0 || bleed > 0 || bite > 0.0f || infect > 0.0f ) {
        dump.emplace_back( "HEAL", _( "<bold>Healing effects</bold> " ) );
    }

    if( head_power > 0 || torso_power > 0 || limb_power > 0 ) {
        dump.emplace_back( "HEAL", _( "Base healing: " ) );
        dump.emplace_back( "HEAL_BASE", _( "Head: " ), "", iteminfo::no_newline, head_power );
        dump.emplace_back( "HEAL_BASE", _( "  Torso: " ), "", iteminfo::no_newline, torso_power );
        dump.emplace_back( "HEAL_BASE", _( "  Limbs: " ), limb_power );
        if( who != nullptr ) {
            dump.emplace_back( "HEAL", _( "Actual healing: " ) );
            dump.emplace_back( "HEAL_ACT", _( "Head: " ), "", iteminfo::no_newline,
                               get_heal_value( *who, bodypart_id( "head" ) ) );
            dump.emplace_back( "HEAL_ACT", _( "  Torso: " ), "", iteminfo::no_newline,
                               get_heal_value( *who, bodypart_id( "torso" ) ) );
            dump.emplace_back( "HEAL_ACT", _( "  Limbs: " ), get_heal_value( *who,
                    bodypart_id( "arm_l" ) ) );
        }
    }

    if( bandages_power > 0 ) {
        dump.emplace_back( "HEAL", _( "Base bandaging quality: " ),
                           texitify_base_healing_power( bandages_power ) );
        if( who != nullptr ) {
            dump.emplace_back( "HEAL", _( "Actual bandaging quality: " ),
                               texitify_healing_power( get_bandaged_level( *who ) ) );
        }
    }

    if( disinfectant_power > 0 ) {
        dump.emplace_back( "HEAL", _( "Base disinfecting quality: " ),
                           texitify_base_healing_power( disinfectant_power ) );
        if( who != nullptr ) {
            dump.emplace_back( "HEAL", _( "Actual disinfecting quality: " ),
                               texitify_healing_power( get_disinfected_level( *who ) ) );
        }
    }
    if( bleed > 0 ) {
        dump.emplace_back( "HEAL", _( "Effect on bleeding: " ), texitify_bandage_power( bleed ) );
        if( who != nullptr ) {
            dump.emplace_back( "HEAL", _( "Actual effect on bleeding: " ),
                               texitify_healing_power( get_stopbleed_level( *who ) ) );
        }
    }
    if( bite > 0.0f || infect > 0.0f ) {
        dump.emplace_back( "HEAL", _( "Chance to heal (percent): " ) );
        if( bite > 0.0f ) {
            dump.emplace_back( "HEAL", _( "* Bite: " ),
                               static_cast<int>( bite * 100 ) );
        }
        if( infect > 0.0f ) {
            dump.emplace_back( "HEAL", _( "* Infection: " ),
                               static_cast<int>( infect * 100 ) );
        }
    }
    dump.emplace_back( "HEAL", _( "Moves to use: " ), move_cost );
}

