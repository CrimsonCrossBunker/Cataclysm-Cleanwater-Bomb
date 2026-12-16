#include <algorithm>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/items/material.h"
#include "domains/systems/memorial_logger.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/game/viewer.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

struct weakpoint;
struct weakpoint_attack;

static const bionic_id bio_ads( "bio_ads" );

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cold( "cold" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_stab( "stab" );

static const json_character_flag json_flag_BIONIC_ARMOR_INTERFACE( "BIONIC_ARMOR_INTERFACE" );
static const json_character_flag json_flag_INTANGIBLE_ARMOR( "INTANGIBLE_ARMOR" );
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );

bool ccb::domains::character::can_interface_armor( const Character &char_self )
{
    bool okay = std::any_of( char_self.body_state().my_bionics->begin(),
                             char_self.body_state().my_bionics->end(),
    []( const bionic & b ) {
        return b.powered && b.info().has_flag( json_flag_BIONIC_ARMOR_INTERFACE );
    } );
    return okay;
}

resistances ccb::domains::character::mutation_armor( const Character &char_self,  bodypart_id bp )
{
    resistances res;
    for( const trait_id &iter : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        res += iter->damage_resistance( bp );
    }

    return res;
}

float ccb::domains::character::mutation_armor( const Character &char_self,  bodypart_id bp,
        const damage_type_id &dt )
{
    return ccb::domains::character::mutation_armor( char_self,  bp ).type_resist( dt );
}

float ccb::domains::character::mutation_armor( const Character &char_self,  bodypart_id bp,
        const damage_unit &du )
{
    return ccb::domains::character::mutation_armor( char_self,  bp ).get_effective_resist( du );
}

int Character::get_armor_type( const damage_type_id &dt, bodypart_id bp ) const
{
    if( dt->no_resist ) {
        return 0;
    }
    int ret = inventory_.worn.damage_resist( dt, bp );
    auto bonus = armor_bonus.find( dt );
    if( bonus != armor_bonus.end() ) {
        ret += bonus->second;
    }
    for( const bionic_id &bid : ccb::domains::character::get_bionics( *this ) ) {
        const auto prot = bid->protec.find( bp.id() );
        if( prot != bid->protec.end() ) {
            ret += prot->second.type_resist( dt );
        }
    }
    return ret + ccb::domains::character::mutation_armor( *this,  bp,
            dt ) + bp->damage_resistance( dt );
}

std::map<bodypart_id, int> ccb::domains::character::get_all_armor_type( const Character &char_self,
        const damage_type_id &dt )
{
    std::map<bodypart_id, int> ret;
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        ret.emplace( bp, char_self.get_armor_type( dt, bp ) );
    }
    return ret;
}

int Character::get_env_resist( bodypart_id bp ) const
{
    float ret = inventory_.worn.get_env_resist( bp );

    for( const bionic_id &bid : ccb::domains::character::get_bionics( *this ) ) {
        const auto EP = bid->env_protec.find( bp.id() );
        if( EP != bid->env_protec.end() ) {
            ret += EP->second;
        }
    }

    if( bp == body_part_eyes && has_flag( json_flag_SEESLEEP ) ) {
        ret += 8;
    }
    return ret;
}

// adjusts damage unit depending on type by enchantments.
// the ITEM_ enchantments only affect the damage resistance for that one item, while the others affect all of them


void destroyed_armor_msg( Character &who, const std::string &pre_damage_name )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->primary_avatar() != nullptr && &who == &wr->u() &&
        wr->memorial() != nullptr ) {
        wr->memorial()->add(
            //~ %s is armor name
            pgettext( "memorial_male", "Worn %s was completely destroyed." ),
            pgettext( "memorial_female", "Worn %s was completely destroyed." ),
            pre_damage_name );
    }
    who.add_msg_player_or_npc( m_bad, _( "Your %s is completely destroyed!" ),
                               _( "<npcname>'s %s is completely destroyed!" ),
                               pre_damage_name );
}

const weakpoint *Character::absorb_hit( const weakpoint_attack &, const bodypart_id &bp,
                                        damage_instance &dam, const weakpoint & )
{
    ccb::domains::character::absorb_damage( *this,  bp, std::nullopt, dam );
    return nullptr;
}

const weakpoint *Character::absorb_hit( const weakpoint_attack &attack, const bodypart_id &bp,
                                        damage_instance &dam, const weakpoint &wp,
                                        bool damage_armor )
{
    ( void )attack;
    ( void )wp;
    ccb::domains::character::absorb_damage( *this,  bp, std::nullopt, dam, damage_armor );
    return nullptr;
}

void Character::absorb_hit( const sub_bodypart_id &sbp, damage_instance &dam,
                            bool damage_armor )
{
    ccb::domains::character::absorb_damage( *this,  sbp->parent.id(), sbp, dam, damage_armor );
}

ccb::domains::character::thermal_hit ccb::domains::character::absorb_damage(
    Character &char_self, const bodypart_id &bp, const std::optional<sub_bodypart_id> &sbp,
    damage_instance &dam, bool damage_armor, bool resolve_wound )
{
    const auto is_thermal = []( const damage_unit & du ) {
        return du.type == damage_heat || du.type == damage_cold;
    };
    thermal_hit thermal;
    const auto &body = char_self.get_body();
    if( std::any_of( dam.begin(), dam.end(), is_thermal ) ) {
        thermal.contact = char_self.get_part_id( bp, body_part_filter::next_best, true );
        if( thermal.contact != bodypart_str_id::NULL_ID() ) {
            thermal.contact_identity = body.at( thermal.contact.id() ).identity_generation();
            if( resolve_wound ) {
                const bodypart_id main = thermal_wound_part( char_self, thermal.contact );
                if( main != bodypart_str_id::NULL_ID() ) {
                    thermal.wound_identity = body.at( main.id() ).identity_generation();
                }
            }
        }
    }
    const auto contact_is_live = [&char_self, &thermal]() {
        const auto &cur_body = char_self.get_body();
        const auto contact = cur_body.find( thermal.contact.id() );
        return contact != cur_body.end() &&
               contact->second.identity_generation() == thermal.contact_identity;
    };
    const bodypart_id null_part = bodypart_str_id::NULL_ID().id();

    std::list<item> worn_remains;
    bool armor_destroyed = false;

    bool damage_mitigated = false;

    double forcefield = char_self.enchantment_cache->modify_value( enchant_vals::mod::FORCEFIELD, 0.0 );

    if( ccb::sim::random::range( char_self.world(),  0, 99 ) < forcefield * 100.0 ) {
        char_self.add_msg_if_player( m_good,
                                     _( "The incoming attack was made ineffective." ) );
        damage_mitigated = true;
    }

    const std::optional<sub_bodypart_id> no_subpart;
    for( damage_unit &elem : dam.damage_units ) {
        if( damage_mitigated ) {
            elem.amount = 0;
        }

        if( elem.amount < 0 ) {
            // Prevents 0 damage hits (like from hallucinations) from ripping armor
            elem.amount = 0;
            continue;
        }

        // The bio_ads CBM absorbs damage before hitting armor
        if( ccb::domains::character::has_active_bionic( char_self,  bio_ads ) ) {
            bool absorbed = false;
            if( elem.amount > 0 && char_self.get_power_level() > bio_ads->power_trigger ) {
                if( elem.type == damage_bash ) {
                    elem.amount -= ccb::sim::random::range( char_self.world(),  1, 4 );
                    absorbed = true;
                } else if( elem.type == damage_cut ) {
                    elem.amount -= ccb::sim::random::range( char_self.world(),  2, 8 );
                    absorbed = true;
                } else if( elem.type == damage_stab || elem.type == damage_bullet ) {
                    elem.amount -= ccb::sim::random::range( char_self.world(),  4, 16 );
                    absorbed = true;
                }
                if( absorbed ) {
                    ccb::domains::character::mod_power_level( char_self,  -bio_ads->power_trigger );
                    char_self.add_msg_if_player( m_good,
                                                 _( "The defensive forcefield surrounding you ripples as it reduces the velocity of the incoming attack." ) );
                }
            }
            if( elem.amount < 0 ) {
                elem.amount = 0;
            }
        }

        char_self.adjust_taken_damage_by_enchantments( elem );

        const bool thermal_unit = is_thermal( elem );
        const bodypart_id &mitigation_part = thermal_unit ? thermal.contact : bp;
        bool mitigate_at_contact = !thermal_unit || contact_is_live();
        if( mitigate_at_contact ) {
            char_self.inventory_state().worn.absorb_damage(
                char_self, elem, mitigation_part, worn_remains, armor_destroyed,
                mitigation_part == bp ? sbp : no_subpart, damage_armor,
                thermal_unit ? thermal.contact_identity : 0 );
            mitigate_at_contact = !thermal_unit || contact_is_live();
        }
        ccb::domains::character::passive_absorb_hit(
            char_self, mitigate_at_contact ? mitigation_part : null_part, elem );

        char_self.adjust_taken_damage_by_enchantments_post_absorbed( elem );
        elem.amount = std::max( elem.amount, 0.0f );
    }
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    for( item &remain : worn_remains ) {
        ccb::domains::maps::add_item_or_charges( here, char_self.pos_bub(), remain );
    }
    if( armor_destroyed ) {
        ccb::domains::character::drop_invalid_inventory( char_self );
    }
    return thermal;
}

void ccb::domains::character::armor_use_power_when_hit( Character &char_self,  damage_unit &du,
        item &armor )
{
    const auto amount = units::from_kilojoule( du.amount );
    if( amount > ccb::domains::items::energy_remaining( armor, ( &char_self ) ) ) {
        armor.deactivate( ( &char_self ), false );
        char_self.add_msg_if_player(
            _( "Your %s doesn't have enough power to absorb the blow and shuts down!" ),
            armor.tname() );
    } else {
        map *const here = ( char_self.world() != nullptr &&
                            char_self.world()->active_map_context() != nullptr )
                          ? &char_self.world()->current_map()
                          : nullptr;
        ccb::domains::items::energy_consume( armor, amount, here,
                                             here != nullptr ? char_self.pos_bub( *here ) : char_self.pos_bub(),
                                             &char_self );
    }
}

bool ccb::domains::character::armor_absorb( Character &char_self,  damage_unit &du, item &armor,
        const bodypart_id &bp,
        const sub_bodypart_id &sbp, int roll, bool damage_armor )
{
    item::cover_type ctype = ccb::domains::items::get_cover_type( du.type );

    // If you're shapeshifted and your gear is part of your form, it can't protect you
    if( armor.has_flag( json_flag_INTANGIBLE_ARMOR ) ) {
        return false;
    }

    // if the core armor is missed then exit
    if( roll > ccb::domains::items::get_coverage( armor,  sbp, ctype ) ) {
        return false;
    }

    if( armor.has_flag( flag_USE_POWER_WHEN_HIT ) ) {
        ccb::domains::character::armor_use_power_when_hit( char_self,  du, armor );
    }

    // We copy the damage unit here since it will be mutated by mitigate_damage()
    damage_unit pre_mitigation = du;

    // reduce the damage
    // -1 is passed as roll so that each material is rolled individually
    ccb::domains::items::mitigate_damage( armor,  du, sbp, -1 );

    // check if the armor was damaged - damage_armor=false still mitigates but does not degrade durability
    const double dmg_mult = damage_armor ? char_self.calculate_by_enchantment( 1,
                            enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE ) : 0.0;
    item::armor_status damaged = ccb::domains::items::damage_armor_durability( armor,  du,
                                 pre_mitigation, bp, dmg_mult,
                                 ( &char_self ) );

    // describe what happened if the armor took damage
    if( damaged == item::armor_status::DAMAGED || damaged == item::armor_status::DESTROYED ) {
        ccb::domains::character::describe_damage( char_self,  du, armor );
    }

    return damaged == item::armor_status::DESTROYED;
}

bool ccb::domains::character::armor_absorb( Character &char_self,  damage_unit &du, item &armor,
        const bodypart_id &bp, int roll,
        bool damage_armor )
{
    item::cover_type ctype = ccb::domains::items::get_cover_type( du.type );

    // If you're shapeshifted and your gear is part of your form, it can't protect you
    if( armor.has_flag( json_flag_INTANGIBLE_ARMOR ) ) {
        return false;
    }

    if( roll > ccb::domains::items::get_coverage( armor,  bp, ctype ) ) {
        return false;
    }

    if( armor.has_flag( flag_USE_POWER_WHEN_HIT ) ) {
        ccb::domains::character::armor_use_power_when_hit( char_self,  du, armor );
    }

    // We copy the damage unit here since it will be mutated by mitigate_damage()
    damage_unit pre_mitigation = du;

    // reduce the damage
    // -1 is passed as roll so that each material is rolled individually
    ccb::domains::items::mitigate_damage( armor,  du, bp, -1 );

    // check if the armor was damaged - damage_armor=false still mitigates but does not degrade durability
    const double dmg_mult = damage_armor ? char_self.calculate_by_enchantment( 1,
                            enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE ) : 0.0;
    item::armor_status damaged = ccb::domains::items::damage_armor_durability( armor,  du,
                                 pre_mitigation, bp, dmg_mult,
                                 ( &char_self ) );

    // describe what happened if the armor took damage
    if( damaged == item::armor_status::DAMAGED || damaged == item::armor_status::DESTROYED ) {
        ccb::domains::character::describe_damage( char_self,  du, armor );
    }

    return damaged == item::armor_status::DESTROYED;
}

bool ccb::domains::character::ablative_armor_absorb( Character &char_self,  damage_unit &du,
        item &armor, const sub_bodypart_id &bp,
        int roll, bool damage_armor )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();

    item::cover_type ctype = ccb::domains::items::get_cover_type( du.type );
    const double dmg_mult = damage_armor ? char_self.calculate_by_enchantment( 1,
                            enchant_vals::mod::EQUIPMENT_DAMAGE_CHANCE ) : 0.0;

    for( item_pocket *const pocket : ccb::domains::items::get_ablative_pockets( armor ) ) {
        if( pocket->empty() ) {
            continue;
        }
        item &ablative_armor = pocket->front();
        const float coverage = ccb::domains::items::get_coverage( ablative_armor, bp, ctype );
        if( roll > coverage ) {
            roll = roll - coverage;
            continue;
        }
        damage_unit pre_mitigation = du;
        ccb::domains::items::mitigate_damage( ablative_armor, du );

        item::armor_status damaged = item::armor_status::UNDAMAGED;
        if( ccb::domains::items::find_armor_data( ablative_armor )->non_functional != itype_id() ) {
            damaged = ccb::domains::items::damage_armor_transforms( ablative_armor, pre_mitigation, dmg_mult );
        } else {
            damaged = ccb::domains::items::damage_armor_durability( ablative_armor, du, pre_mitigation,
                      bp->parent,
                      dmg_mult,
                      ( &char_self ) );
        }

        if( damaged == item::armor_status::TRANSFORMED ) {
            const std::string pre_damage_name = ablative_armor.tname();
            std::string format_string = _( "Your %1$s %2$s!" );
            std::string damage_verb = "is shattered";
            if( !ccb::domains::items::find_armor_data( ablative_armor )->damage_verb.empty() ) {
                damage_verb = ccb::domains::items::find_armor_data( ablative_armor )->damage_verb.translated();
            }
            char_self.add_msg_if_player( m_bad, format_string, pre_damage_name, damage_verb );

            if( wr->primary_avatar() != nullptr && &char_self == &wr->u() ) {
                SCT.add( char_self.pos_bub( here ).xy().raw(), direction::NORTH,
                         remove_color_tags( pre_damage_name ),
                         m_neutral,
                         damage_verb,
                         m_info );
            }

            itype_id replacement = ccb::domains::items::find_armor_data( ablative_armor )->non_functional;
            char_self.remove_item( ablative_armor );
            pocket->add( item( replacement ) );
            return true;
        }

        if( damaged == item::armor_status::DAMAGED ) {
            ccb::domains::character::describe_damage( char_self, du, ablative_armor );
            return false;
        }

        if( damaged == item::armor_status::DESTROYED ) {
            ccb::domains::character::describe_damage( char_self, du, ablative_armor );
            if( wr->player_view() != nullptr && wr->player_view()->sees( here, char_self ) ) {
                SCT.add( char_self.pos_bub( here ).xy().raw(), direction::NORTH,
                         remove_color_tags( ablative_armor.tname() ),
                         m_neutral, _( "destroyed" ), m_info );
            }
            destroyed_armor_msg( char_self, ablative_armor.tname() );
            char_self.remove_item( ablative_armor );
            return true;
        }

        return false;
    }
    return false;

}

void ccb::domains::character::describe_damage( const Character &char_self,  damage_unit &du,
        item &armor )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();

    const material_type &material = ccb::domains::items::get_random_material( armor );
    // FIXME: Hardcoded damage types
    std::string damage_verb = du.type == damage_bash ?
                              material.bash_dmg_verb() : material.cut_dmg_verb();

    const std::string pre_damage_name = armor.tname();
    const std::string pre_damage_adj = ccb::domains::items::get_base_material( armor ).dmg_adj(
                                           armor.damage_level() );

    // add "further" if the damage adjective and verb are the same
    std::string format_string = ( pre_damage_adj == damage_verb ) ?
                                //~ %1$s is your armor name, %2$s is a damage verb
                                _( "Your %1$s is %2$s further!" ) : _( "Your %1$s is %2$s!" );
    char_self.add_msg_if_player( m_bad, format_string, pre_damage_name, damage_verb );
    //item is damaged
    if( wr->primary_avatar() != nullptr && &char_self == &wr->u() ) {
        SCT.add( char_self.pos_bub( here ).xy().raw(), direction::NORTH,
                 remove_color_tags( pre_damage_name ),
                 m_neutral,
                 damage_verb,
                 m_info );
    }
}

