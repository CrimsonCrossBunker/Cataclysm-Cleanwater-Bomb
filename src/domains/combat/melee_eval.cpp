#include "domains/combat/melee.h"
#include "sim/world/choice_session.h"

#include "combat_internal.h"

#include "domains/creatures/mounted_charge.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_actions.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

static const bionic_id bio_cqb( "bio_cqb" );
static const character_modifier_id
character_modifier_melee_thrown_move_balance_mod( "melee_thrown_move_balance_mod" );
static const character_modifier_id
character_modifier_melee_thrown_move_lift_mod( "melee_thrown_move_lift_mod" );
static const efftype_id effect_natural_stance( "natural_stance" );
static const json_character_flag json_flag_PSEUDOPOD_GRASP( "PSEUDOPOD_GRASP" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_reaction( "reaction" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_CLUMSY( "CLUMSY" );
static const trait_id trait_DEFT( "DEFT" );

using ccb::internal::combat_split::stumble;

int Character::attack_speed( const item &weap ) const
{
    const int base_move_cost = ccb::domains::items::attack_time( weap,  *this ) / 2;
    const float melee_skill = ccb::domains::character::has_active_bionic( *this,  bionic_id( bio_cqb ) ) ? BIO_CQB_LEVEL :
                              get_skill_level( skill_melee );
    /** @EFFECT_MELEE increases melee attack speed */
    const int skill_cost = static_cast<int>( ( base_move_cost * ( 15 - melee_skill ) / 15 ) );
    /** @EFFECT_DEX increases attack speed */
    const int dexbonus = get_dex() / 2;
    const int ma_move_cost = mabuff_attack_cost_penalty();
    const float stamina_ratio = static_cast<float>( get_stamina() ) / static_cast<float>
                                ( get_stamina_max() );
    // Increase cost multiplier linearly from 1.0 to 2.0 as stamina goes from 25% to 0%.
    const float stamina_penalty = 1.0 + std::max( ( 0.25f - stamina_ratio ) * 4.0f, 0.0f );
    const float ma_mult = mabuff_attack_cost_mult();

    double move_cost = base_move_cost;
    move_cost *= ccb::domains::character::get_modifier( *this,  character_modifier_melee_thrown_move_lift_mod );
    move_cost *= ccb::domains::character::get_modifier( *this,  character_modifier_melee_thrown_move_balance_mod );
    move_cost *= stamina_penalty;
    move_cost += skill_cost;
    move_cost -= dexbonus;

    move_cost = calculate_by_enchantment( move_cost, enchant_vals::mod::ATTACK_SPEED, true );
    // Martial arts last. Flat has to be after mult, because comments say so.
    move_cost *= ma_mult;
    move_cost += ma_move_cost;

    if( is_on_ground() ) {
        if( has_flag( json_flag_PSEUDOPOD_GRASP ) ) {
            move_cost *= 1.5;
        } else {
            move_cost *= 4.0;
        }
    } else if( is_crouching() && ( !has_flag( json_flag_PSEUDOPOD_GRASP ) &&
                                   ( !has_effect( effect_natural_stance ) && !unarmed_attack() ) ) ) {
        move_cost *= 1.5;
    }

    if( move_cost < 25.0 ) {
        return 25;
    }

    return std::round( move_cost );
}

double ccb::domains::character::evaluate_weapon( const Character &char_self,  const item &maybe_weapon, const bool pretend_have_ammo )
{
    bool can_use_gun = true;
    bool use_silent = false;
    const npc *me_as_npc = dynamic_cast<const npc *>( (&char_self) );
    if( me_as_npc ) {
        if( me_as_npc->is_player_ally() && !me_as_npc->rules.has_flag( ally_rule::use_guns ) ) {
            can_use_gun = false;
        }
        if( me_as_npc->is_player_ally() && me_as_npc->rules.has_flag( ally_rule::use_silent ) ) {
            use_silent = true;
        }
    }
    // ABSOLUTELY disgusting fake gun assembly for character creation
    int pretend_ammo = 0;
    if( pretend_have_ammo && maybe_weapon.is_gun() ) {
        const itype_id ammo_id = maybe_weapon.ammo_default().is_null()
                                 ? item( ccb::domains::items::magazine_default( maybe_weapon ) ).ammo_default()
                                 : maybe_weapon.ammo_default();
        if( const std::optional<ammotype> type_of_ammo = ccb::domains::items::ammotype_of( ammo_id ) ) {
            if( ccb::domains::items::magazine_integral( maybe_weapon ) ) {
                pretend_ammo = ccb::domains::items::ammo_capacity( maybe_weapon, *type_of_ammo, false,
                               char_self.world() );
            } else {
                pretend_ammo = ccb::domains::items::ammo_capacity(
                                   item( ccb::domains::items::magazine_default( maybe_weapon ) ),
                                   *type_of_ammo, false, char_self.world() );
            }
        }
    }
    return ccb::domains::character::evaluate_weapon_internal( char_self,  maybe_weapon, can_use_gun, use_silent, pretend_ammo );
}

double ccb::domains::character::evaluate_weapon_internal( const Character &char_self,  const item &maybe_weapon, bool can_use_gun,
        bool use_silent, const int pretend_ammo )
{
    if( char_self.is_wielding( maybe_weapon ) || ( !char_self.get_wielded_item() && maybe_weapon.is_null() ) ) {
        auto cached_value = char_self.mind().cached_info.find( "weapon_value" );
        if( cached_value != char_self.mind().cached_info.end() ) {
            return cached_value->second;
        }
    }
    // Needed because evaluation includes electricity via linked cables.
    const map &here = target_map( char_self );

    bool allowed = can_use_gun && maybe_weapon.is_gun() && ( !use_silent || ccb::domains::items::is_silent( maybe_weapon ) );
    // According to unmodified evaluation score, NPCs almost always prioritize wielding guns if they have one.
    // This is relatively reasonable, as players can issue commands to NPCs when we do not want them to use ranged weapons.
    // Conversely, we cannot directly issue commands when we want NPCs to prioritize ranged weapons.
    // Note that the scoring method here is different from the 'weapon_value' used elsewhere.
    double val_gun = allowed ? ccb::domains::character::gun_value( char_self,  maybe_weapon,
                                          std::max( ccb::domains::items::shots_remaining( maybe_weapon,  here, (&char_self) ), pretend_ammo )
                                        ) : 0;
    add_msg_debug( debugmode::DF_NPC_ITEMAI,
                   "%s %s valued at <color_light_cyan>%1.2f as a ranged weapon to wield</color>.",
                   char_self.disp_name( true ), maybe_weapon.type->get_id().str(), val_gun );
    double val_melee = ccb::domains::character::melee_value( char_self,  maybe_weapon );
    add_msg_debug( debugmode::DF_NPC_ITEMAI,
                   "%s %s valued at <color_light_cyan>%1.2f as a melee weapon to wield</color>.", char_self.disp_name( true ),
                   maybe_weapon.type->get_id().str(), val_melee );
    double val = std::max( val_gun, val_melee );


    if( char_self.is_wielding( maybe_weapon ) || ( !char_self.get_wielded_item() && maybe_weapon.is_null() ) ) {
        char_self.mind().cached_info.emplace( "weapon_value", val );
    }
    return val;
}

double ccb::domains::character::melee_value( const Character &char_self,  const item &weap )
{
    // start with average effective dps against a range of enemies
    double my_value = ccb::domains::items::average_dps( weap,  char_self );

    float reach = ccb::domains::items::reach_range( weap,  char_self ).first;
    // value reach weapons more
    if( reach > 1.0f ) {
        my_value *= 1.0f + 0.5f * ( std::sqrt( reach ) - 1.0f );
    }
    // value polearms less to account for the trickiness of keeping the right range
    if( char_self.inventory_state().weapon.has_flag( flag_POLEARM ) ) {
        my_value *= 0.8;
    }

    // value style weapons more
    if( !char_self.progression().martial_arts_data->enumerate_known_styles( weap.type->get_id() ).empty() ) {
        my_value *= 1.5;
    }

    add_msg_debug( debugmode::DF_MELEE, "%s as melee: %.1f", weap.type->get_id().str(), my_value );

    return std::max( 0.0, my_value );
}

double ccb::domains::character::unarmed_value( const Character &char_self )
{
    // TODO: Martial arts
    return ccb::domains::character::melee_value( char_self,  item() );
}

namespace ccb::domains::character
{

void disarm_npc( Character &actor, npc &target )
{
    if( !target.is_armed() ) {
        return;
    }

    if( target.is_hallucination() ) {
        target.on_attacked( actor );
        return;
    }

    /** @ARM_STR increases chance to disarm, primary stat */
    /** @EFFECT_DEX increases chance to disarm, secondary stat */
    /** Grip strength modifies all disarm rolls */
    int my_roll = dice( actor.world(),  3,
                        actor.get_limb_score( limb_score_grip ) * ccb::domains::character::get_arm_str( actor ) +
                        actor.get_dex() );

    /** @EFFECT_MELEE increases chance to disarm */
    my_roll += dice( actor.world(),  3, round( actor.get_skill_level( skill_melee ) ) );

    int their_roll = dice( actor.world(),  3,
                           target.get_limb_score( limb_score_grip ) * ccb::domains::character::get_arm_str( target ) +
                           target.get_dex() );
    their_roll *= target.get_limb_score( limb_score_reaction );
    their_roll += dice( actor.world(),  3, round( target.get_skill_level( skill_melee ) ) );

    item_location it = target.get_wielded_item();
    const item_location weapon = actor.get_wielded_item();

    if( it->has_flag( flag_INTEGRATED ) ) {
        return;
    }

    // roll your melee and target's dodge skills to check if grab/smash attack succeeds
    int hitspread = target.deal_melee_attack( &actor, actor.hit_roll() );
    if( hitspread < 0 ) {
        actor.add_msg_if_player( _( "You lunge for the %s, but miss!" ), it->tname() );
        item weap = actor.get_wielded_item() ? *actor.get_wielded_item() : null_item_reference();
        actor.mod_moves( -100 - stumble( actor, weapon ) - actor.attack_speed( weap ) );
        target.on_attacked( actor );
        return;
    }

    map &here = target_map( actor );
    // hitspread >= 0, which means we are going to disarm by grabbing target by their weapon
    if( !actor.is_armed() ) {
        /** @EFFECT_UNARMED increases chance to disarm, bonus when nothing wielded */
        my_roll += dice( actor.world(),  3, round( actor.get_skill_level( skill_unarmed ) ) );

        if( my_roll >= their_roll ) {
            //~ %s: weapon name
            actor.add_msg_if_player( _( "You grab at %s and pull with all your force!" ), it->tname() );
            //~ %1$s: weapon name, %2$s: NPC name
            actor.add_msg_if_player( _( "You forcefully take %1$s from %2$s!" ), it->tname(), target.get_name() );
            // wield() will deduce our moves, consider to deduce more/less moves for balance
            actor.wield( it );
        } else if( my_roll >= their_roll / 2 ) {
            actor.add_msg_if_player( _( "You grab at %s and pull with all your force, but it drops nearby!" ),
                                     it->tname() );
            const tripoint_bub_ms tp = target.pos_bub() + tripoint( ccb::sim::random::range( actor.world(),  -1,
                                       1 ), ccb::sim::random::range( actor.world(),  -1, 1 ), 0 );
            here.add_item_or_charges( tp, target.i_rem( &*it ) );
            actor.mod_moves( -100 );
        } else {
            actor.add_msg_if_player( _( "You grab at %s and pull with all your force, but in vain!" ),
                                     it->tname() );
            actor.mod_moves( -100 );
        }

        target.on_attacked( actor );
    } else {
        // Make their weapon fall on floor if we've rolled enough.
        actor.mod_moves( -100 - actor.attack_speed( *actor.get_wielded_item() ) );
        if( my_roll >= their_roll ) {
            actor.add_msg_if_player(
                _( "You smash %s with all your might forcing their %s to drop down nearby!" ),
                target.get_name(), it->tname() );
            const tripoint_bub_ms tp = target.pos_bub() + tripoint( ccb::sim::random::range( actor.world(),  -1,
                                       1 ), ccb::sim::random::range( actor.world(),  -1, 1 ), 0 );
            here.add_item_or_charges( tp, target.i_rem( &*it ) );
        } else {
            actor.add_msg_if_player( _( "You smash %s with all your might but %s remains in their hands!" ),
                                     target.get_name(), it->tname() );
        }

        target.on_attacked( actor );
    }
}

void steal_from_npc( Character &actor, npc &target )
{
    if( target.is_enemy() ) {
        actor.add_msg_if_player( _( "%s is hostile!" ), target.get_name() );
        return;
    }

    std::vector<item_location> candidates = target.all_items_loc();
    if( candidates.empty() ) {
        actor.add_msg_if_player( _( "%s has nothing to steal." ), target.get_name() );
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        opts.push_back( {
            std::to_string( i ), candidates[i]->display_name(), true
        } );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            actor.world(), ccb::protocol::ChoiceSpec::select_one(
            "melee::steal_item", _( "Steal what?" ), std::move( opts ) ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
        return;
    }
    item_location loc = candidates[*ans->selected_index];
    if( !loc ) {
        return;
    }

    /** @EFFECT_DEX defines the chance to steal */
    int my_roll = dice( actor.world(),  3, actor.get_dex() );

    /** @EFFECT_UNARMED adds bonus to stealing when wielding nothing */
    if( !actor.is_armed() ) {
        my_roll += dice( actor.world(),  4, 3 );
    }
    if( actor.has_trait( trait_DEFT ) ) {
        my_roll += dice( actor.world(),  2, 6 );
    }
    if( actor.has_trait( trait_CLUMSY ) ) {
        my_roll -= dice( actor.world(),  4, 6 );
    }

    int their_roll = dice( actor.world(),  5, target.get_per() );

    const item *it = loc.get_item();
    if( my_roll >= their_roll && !target.is_hallucination() ) {
        actor.add_msg_if_player( _( "You sneakily steal %1$s from %2$s!" ),
                                 it->tname(), target.get_name() );
        actor.i_add( target.i_rem( it ) );
    } else if( my_roll >= their_roll / 2 ) {
        actor.add_msg_if_player( _( "You failed to steal %1$s from %2$s, but did not attract attention." ),
                                 it->tname(), target.get_name() );
    } else {
        actor.add_msg_if_player( _( "You failed to steal %1$s from %2$s." ),
                                 it->tname(), target.get_name() );
        target.on_attacked( actor );
    }

    // consider to deduce less/more moves for balance
    actor.mod_moves( -200 );
}

} // namespace ccb::domains::character

