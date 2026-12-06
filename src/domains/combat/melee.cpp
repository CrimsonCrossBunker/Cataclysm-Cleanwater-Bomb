#include "domains/combat/melee.h"

#include "domains/combat/combat_internal.h"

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
#include "domains/character/character.h"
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
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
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
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const bionic_id bio_cqb( "bio_cqb" );
static const character_modifier_id
character_modifier_melee_attack_roll_mod( "melee_attack_roll_mod" );
static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_natural_stance( "natural_stance" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const itype_id itype_fur( "fur" );
static const itype_id itype_leather( "leather" );
static const itype_id itype_sheet_cotton( "sheet_cotton" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const json_character_flag json_flag_PSEUDOPOD_GRASP( "PSEUDOPOD_GRASP" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_swimming( "swimming" );

using ccb::internal::combat_split::learned_mounted_damage_fraction;

/* Melee Functions!
 * These all belong to class player.
 *
 * STATE QUERIES
 * bool is_armed() - True if we are armed with any item.
 * bool unarmed_attack() - True if we are attacking with a "fist" weapon
 * (cestus, bionic claws etc.) or no weapon.
 *
 * HIT DETERMINATION
 * int hit_roll() - The player's hit roll, to be compared to a monster's or
 *   player's dodge_roll().  This handles weapon bonuses, weapon-specific
 *   skills.
 */

item_location Character::used_weapon() const
{
    return progression_.martial_arts_data->selected_force_unarmed() ? item_location() : get_wielded_item();
}

item_location Character::used_weapon()
{
    return const_cast<const Character *>( this )->used_weapon();
}

bool Character::is_armed() const
{
    return !inventory_.weapon.is_null();
}

bool Character::unarmed_attack() const
{
    const item_location weap = used_weapon();
    return !weap;
}

bool ccb::domains::character::handle_melee_wear( Character &char_self,  item_location shield, float wear_multiplier )
{
    if( wear_multiplier <= 0.0f ) {
        return false;
    }
    // Here is where we handle wear and tear on things we use as melee weapons or shields.
    if( !shield ) {
        return false;
    }

    // Percentage chance that item takes damage divided by 100.
    double enchant_multiplier = char_self.calculate_by_enchantment( 1,
        enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE );
    if( enchant_multiplier <= 0.0f ) {
        return false;
    }

    // UNBREAKABLE_MELEE and UNBREAKABLE items can't be damaged through melee combat usage.
    if( shield->has_flag( flag_UNBREAKABLE_MELEE ) || shield->has_flag( flag_UNBREAKABLE ) ) {
        return false;
    }

    /** @EFFECT_DEX reduces chance of damaging your melee weapon */

    /** @ARM_STR increases chance of damaging your melee weapon (NEGATIVE) */

    /** @EFFECT_MELEE reduces chance of damaging your melee weapon */
    const float stat_factor = char_self.get_dex() / 2.0f
                              + char_self.get_skill_level( skill_melee )
                              + ( 64.0f / std::max( ccb::domains::character::get_arm_str( char_self ), 4 ) );

    float material_factor;

    itype_id weak_comp;
    itype_id big_comp = itype_id::NULL_ID();
    // Fragile items that fall apart easily when used as a weapon due to poor construction quality
    if( shield->has_flag( flag_FRAGILE_MELEE ) ) {
        const float fragile_factor = 6.0f;
        int weak_chip = INT_MAX;
        units::volume big_vol = 0_ml;

        // Items that should have no bearing on durability
        const std::set<itype_id> blacklist = { itype_sheet_cotton, itype_leather, itype_fur };

        for( item_components::type_vector_pair &tvp : shield->components ) {
            if( blacklist.count( tvp.first ) > 0 ) {
                continue;
            }
            for( item &comp : tvp.second ) {
                if( weak_chip > ccb::domains::items::chip_resistance( comp ) ) {
                    weak_chip = ccb::domains::items::chip_resistance( comp );
                    weak_comp = comp.typeId();
                }
                if( comp.volume() > big_vol ) {
                    big_vol = comp.volume();
                    big_comp = comp.typeId();
                }
            }
        }
        material_factor = ( weak_chip < INT_MAX ? weak_chip : ccb::domains::items::chip_resistance( *(shield) ) ) / fragile_factor;
    } else {
        material_factor = ccb::domains::items::chip_resistance( *(shield) );
    }
    int damage_chance = static_cast<int>( ( stat_factor * material_factor /
                                            ( wear_multiplier * enchant_multiplier ) ) );
    // DURABLE_MELEE items are made to hit stuff and they do it well, so they're considered to be a lot tougher
    // than other weapons made of the same materials.
    // Sturdy armor (such as a pair of steel gauntlets) are considered durable too.
    if( shield->has_flag( flag_DURABLE_MELEE ) || shield->has_flag( flag_STURDY ) ) {
        damage_chance *= 4;
    }

    if( damage_chance > 0 && !ccb::sim::random::chance( char_self.world(),  damage_chance ) ) {
        return false;
    }

    std::string str = shield->tname(); // save name before we apply damage

    // Pass nullptr (default): the bespoke "Your %s is damaged" message below already
    // notifies the player; threading holder would double-report alongside the
    // per-fault "%s was dented!" message.
    if( !ccb::domains::items::inc_damage( *(shield) ) ) {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s is damaged by the force of the blow!" ),
                               _( "<npcname>'s %s is damaged by the force of the blow!" ),
                               str );
        return false;
    }

    // Dump its contents on the ground
    // Destroy irremovable mods, if any

    for( item *mod : ccb::domains::items::gunmods( *(shield) ) ) {
        if( ccb::domains::items::is_irremovable( *(mod) ) ) {
            char_self.remove_item( *mod );
        }
    }

    // Preserve item temporarily for component breakdown
    item temp = *shield;

    map *const here = ( char_self.world() != nullptr && char_self.world()->active_map_context() != nullptr )
                      ? &char_self.world()->current_map()
                      : nullptr;
    shield->get_contents().spill_contents( here, here != nullptr ? char_self.pos_bub( *here ) : char_self.pos_bub() );

    shield.remove_item();

    // Breakdown fragile weapons into components
    if( temp.has_flag( flag_FRAGILE_MELEE ) && !temp.components.empty() ) {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s breaks apart!" ),
                               _( "<npcname>'s %s breaks apart!" ),
                               str );

        for( item_components::type_vector_pair &tvp : temp.components ) {
            for( item &comp : tvp.second ) {
                int break_chance = comp.typeId() == weak_comp ? 2 : 8;

                if( ccb::sim::random::chance( char_self.world(),  break_chance ) ) {
                    char_self.add_msg_if_player( m_bad, _( "The %s is destroyed!" ), comp.tname() );
                    continue;
                }

                if( comp.typeId() == big_comp && !char_self.has_wield_conflicts( comp ) ) {
                    char_self.wield( comp );
                } else {
                    map &here = char_self.active_map();
                    ccb::domains::maps::add_item_or_charges( here, char_self.pos_bub(), comp );
                }
            }
        }
    } else {
        char_self.add_msg_player_or_npc( m_bad, _( "Your %s is destroyed by the blow!" ),
                               _( "<npcname>'s %s is destroyed by the blow!" ),
                               str );
    }

    if( ccb::domains::character::is_using_bionic_weapon( char_self ) && temp.has_flag( flag_NO_UNWIELD ) ) {
        if( std::optional<bionic *> bio_opt = char_self.find_bionic_by_uid( char_self.get_weapon_bionic_uid() ) ) {
            bionic &bio = **bio_opt;
            if( bio.get_weapon().typeId() == temp.typeId() ) {
                char_self.body_state().weapon_bionic_uid = 0;
                bio.set_weapon( item() );
                ccb::domains::character::force_bionic_deactivation( char_self,  bio );
            }
        }
    }

    return true;
}

float ccb::domains::character::get_hit_weapon( const Character &char_self,  const item &weap )
{
    /** @EFFECT_UNARMED improves hit chance for unarmed weapons */
    /** @EFFECT_BASHING improves hit chance for bashing weapons */
    /** @EFFECT_CUTTING improves hit chance for cutting weapons */
    /** @EFFECT_STABBING improves hit chance for piercing weapons */
    float skill = char_self.get_skill_level( ccb::domains::items::melee_skill( weap ) );

    // CQB bionic acts as a lower bound providing item uses a weapon skill
    if( skill < BIO_CQB_LEVEL && ccb::domains::character::has_active_bionic( char_self,  bio_cqb ) ) {
        skill = BIO_CQB_LEVEL;
    }

    /** @EFFECT_MELEE improves hit chance for all items (including non-weapons) */
    return ( skill / 3.0f ) + ( char_self.get_skill_level( skill_melee ) / 2.0f ) + ccb::domains::items::get_to_hit( weap );
}

float ccb::domains::character::get_melee_hit_base( const Character &char_self )
{
    float hit_weapon = 0.0f;

    item_location cur_weapon = char_self.used_weapon();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();

    hit_weapon = ccb::domains::character::get_hit_weapon( char_self,  cur_weap );

    // Character::get_hit_base includes stat calculations already
    return char_self.Character::get_hit_base() + hit_weapon + char_self.mabuff_tohit_bonus() +
           char_self.enchantment_cache->modify_value( enchant_vals::mod::MELEE_TO_HIT, 0.0f );
}


float Character::hit_roll() const
{
    // Dexterity, skills, weapon and martial arts
    float hit = ccb::domains::character::get_melee_hit_base( *this );

    // Farsightedness makes us hit worse
    if( has_flag( json_flag_HYPEROPIC ) && !worn_with_flag( flag_FIX_FARSIGHT ) &&
        !has_effect( effect_contacts ) &&
        !has_effect( effect_transition_contacts ) ) {
        hit -= 2.0f;
    }

    // Difficult to land a hit while prone
    // Quadrupeds don't mind crouching as long as they're unarmed
    // Tentacles and goo-limbs care even less
    item_location cur_weapon = used_weapon();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();
    if( is_on_ground() ) {
        if( has_flag( json_flag_PSEUDOPOD_GRASP ) ) {
            hit -= 2.0f;
        } else {
            hit -= 8.0f;
        }
    } else if( is_crouching() && ( !has_flag( json_flag_PSEUDOPOD_GRASP ) &&
                                   ( !has_effect( effect_natural_stance ) ) ) ) {
        hit -= 2.0f;
    }

    if( is_mounted() && get_steed_type() == steed_type::ANIMAL ) {
        const riding_config &config = get_riding_config();
        const double penalty = std::max( 0.0,
                                         config.mounted_melee_hit_penalty -
                                         get_skill_level( skill_swimming ) * config.melee_hit_skill_reduction );
        const double proficiency_bonus = learned_mounted_damage_fraction( *this, cur_weap ) *
                                         config.mounted_melee_proficiency_hit_bonus;
        hit = static_cast<float>( ( hit - penalty + proficiency_bonus ) *
                                  body_state_.mounted_creature->pet_equipment_melee_hit_multiplier() );
    }

    hit *= ccb::domains::character::get_modifier( *this,  character_modifier_melee_attack_roll_mod );

    return melee::melee_hit_range( hit, world() );
}

bool Character::can_attack_high() const
{
    return !is_on_ground();
}

void ccb::domains::character::add_miss_reason( Character &char_self,  const std::string &reason, const unsigned int weight )
{
    char_self.body_state().melee_miss_reasons.add( reason, weight );

}

void ccb::domains::character::clear_miss_reasons( Character &char_self )
{
    char_self.body_state().melee_miss_reasons.clear();
}

std::string ccb::domains::character::get_miss_reason( Character &char_self )
{
    // everything that lowers accuracy in player::hit_roll()
    // adding it in hit_roll() might not be safe if it's called multiple times
    // in one turn
    ccb::domains::character::add_miss_reason( char_self,
            _( "Your torso encumbrance throws you off-balance." ),
            roll_remainder( char_self.world(),  ccb::domains::character::avg_encumb_of_limb_type( char_self,
                            bp_type::torso ) / 10.0 ) );
    const int farsightedness = 2 * ( char_self.has_flag( json_flag_HYPEROPIC ) &&
                                     !char_self.worn_with_flag( flag_FIX_FARSIGHT ) &&
                                     !char_self.has_effect( effect_contacts ) &&
                                     !char_self.has_effect( effect_transition_contacts ) );
    ccb::domains::character::add_miss_reason( char_self, 
        _( "You can't hit reliably due to your farsightedness." ),
        farsightedness );
    ccb::domains::character::add_miss_reason( char_self, 
        _( "You struggle to hit reliably while on the ground." ),
        3 * char_self.is_on_ground() );

    const std::string *const reason = char_self.body_state().melee_miss_reasons.pick(
                                          ccb::sim::random::bits( char_self.world() ) );
    if( reason == nullptr ) {
        return std::string();
    }
    return *reason;
}


/**
 * Once the accuracy (sum of modifiers) of an attack has been determined,
 * this is used to actually roll the "hit value" of the attack to be compared to dodge.
 */
float melee::melee_hit_range( float accuracy, const ccb::sim::WorldRuntime *world )
{
    return normal_roll( world,  accuracy * 5, 25.0f );
}

melee_statistic_data melee::combat_stats()
{
    return melee_stats;
}

void melee::clear_stats()
{
    melee_stats = melee_statistic_data{};
}

namespace melee
{
melee_statistic_data melee_stats;
} // namespace melee
