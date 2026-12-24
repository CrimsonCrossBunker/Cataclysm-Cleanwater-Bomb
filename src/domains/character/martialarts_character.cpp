#include "domains/character/martialarts.h"

#include "domains/combat/bonuses.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/character/martialarts_internal.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/messages.h"
#include "domains/character/skill.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/systems/rng.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"

static const bionic_id bio_armor_arms( "bio_armor_arms" );
static const bionic_id bio_armor_legs( "bio_armor_legs" );
static const bionic_id bio_cqb( "bio_cqb" );
static const flag_id json_flag_PROVIDES_TECHNIQUES( "PROVIDES_TECHNIQUES" );
static const json_character_flag json_flag_ALWAYS_BLOCK( "ALWAYS_BLOCK" );
static const json_character_flag json_flag_NONSTANDARD_BLOCK( "NONSTANDARD_BLOCK" );
static const limb_score_id limb_score_block( "block" );
static const skill_id skill_unarmed( "unarmed" );

std::vector<matec_id> character_martial_arts::get_all_techniques( const item_location &weap,
        const Character &u ) const
{
    std::vector<matec_id> tecs;
    const martialart &style = style_selected.obj();

    // Grab individual item techniques if the style allows them
    if( weap && !style.force_unarmed ) {
        const auto &weapon_techs = ccb::domains::items::get_techniques( *( weap ) );
        tecs.insert( tecs.end(), weapon_techs.begin(), weapon_techs.end() );
    }
    // If we have any items that also provide techniques
    const std::vector<item_location> tech_providing_items =
        ccb::domains::character::cache_get_items_with( u,
                json_flag_PROVIDES_TECHNIQUES );
    for( const item_location &it : tech_providing_items ) {
        const std::set<matec_id> &item_techs = ccb::domains::items::get_techniques( *( it ) );
        tecs.insert( tecs.end(), item_techs.begin(), item_techs.end() );
    }
    // and martial art techniques
    tecs.insert( tecs.end(), style.techniques.begin(), style.techniques.end() );
    // And limb techniques
    const auto &limb_techs = ccb::domains::character::get_limb_techs( u );
    tecs.insert( tecs.end(), limb_techs.begin(), limb_techs.end() );

    return tecs;
}

// defensive technique-related

static ma_technique get_valid_technique( const Character &owner, bool ma_technique::*  purpose )
{
    const auto &ma_data = owner.progression().martial_arts_data;

    for( const matec_id &candidate_id : ma_data->get_all_techniques( owner.get_wielded_item(),
            owner ) ) {
        ma_technique candidate = candidate_id.obj();

        if( candidate.*purpose && candidate.is_valid_character( owner ) ) {
            return candidate;
        }
    }

    return tec_none.obj();
}

ma_technique character_martial_arts::get_grab_break( const Character &owner ) const
{
    return get_valid_technique( owner, &ma_technique::grab_break );
}

ma_technique character_martial_arts::get_miss_recovery( const Character &owner ) const
{
    return get_valid_technique( owner, &ma_technique::miss_recovery );
}

namespace
{
bool has_required_vector_limbs( const Character &user, const attack_vector_id &vec )
{
    for( const std::pair<bp_type, int> &req : vec->limb_req ) {
        int count = 0;
        for( const bodypart_id &bp : user.get_all_body_parts_of_type( req.first ) ) {
            if( user.get_part_hp_cur( bp ) > bp->health_limit ) {
                count++;
            }
        }
        if( count < req.second ) {
            add_msg_debug( debugmode::DF_MELEE,
                           "Limb type requirements: %d matching limbs found from %d req, vector discarded", count,
                           req.second );
            return false;
        }
    }
    return true;
}

bool limb_matches_vector_flags( const bodypart_str_id &bp, const attack_vector_id &vec )
{
    for( const json_character_flag &req : vec->required_limb_flags ) {
        if( !bp->has_flag( req ) ) {
            add_msg_debug( debugmode::DF_MELEE, "Required limb flag %s not found on limb %s, limb discarded",
                           req.c_str(), bp->name );
            return false;
        }
    }
    for( const json_character_flag &forb : vec->forbidden_limb_flags ) {
        if( bp->has_flag( forb ) ) {
            add_msg_debug( debugmode::DF_MELEE, "Forbidden limb flag %s found on limb %s, limb discarded",
                           forb.c_str(), bp->name );
            return false;
        }
    }
    return true;
}

sub_bodypart_str_id find_contact_sublimb( const bodypart_str_id &bp, const attack_vector_id &vec )
{
    for( const sub_bodypart_str_id &sbp : bp->sub_parts ) {
        if( std::find( vec->contact_area.begin(), vec->contact_area.end(),
                       sbp ) != vec->contact_area.end() ) {
            return sbp;
        }
    }
    return sub_bodypart_str_id();
}
} // namespace

std::optional<std::pair<attack_vector_id, sub_bodypart_str_id>>
        character_martial_arts::choose_attack_vector( const Character &user,
                const matec_id &tech ) const
{
    // Use the simple weighted list to handle picking semi-randomly
    weighted_float_list<attack_vector_id> list;
    std::vector<std::pair<attack_vector_id, sub_bodypart_str_id>> storage;
    const std::vector<bodypart_id> anat = user.get_all_body_parts();
    const bool armed = user.is_armed();
    const bool valid_weapon = style_selected.obj().weapon_valid( user.get_wielded_item() );
    for( const attack_vector_id &vec : tech.obj().attack_vectors ) {
        add_msg_debug( debugmode::DF_MELEE, "Evaluating vector %s for tech %s", vec.c_str(), tech.c_str() );
        // Early break for armed vectors
        if( vec->weapon && armed && valid_weapon ) {
            item *weapon = user.get_wielded_item().get_item();
            const float weight = ccb::domains::items::base_damage_melee( *weapon ).total_damage();
            list.add_or_replace( vec, weight );
            storage.emplace_back( vec, sub_bodypart_str_id::NULL_ID() );
            add_msg_debug( debugmode::DF_MELEE, "Weapon %s eligable for attack vector %s with weight %.1f",
                           weapon->display_name(), vec.c_str(), weight );
            continue;
        }
        if( !has_required_vector_limbs( user, vec ) ) {
            continue;
        }
        // Similar bodyparts get appended to the vector limb list in the finalization step
        // So we just need to check if we have a limb, a contact area sublimb and tally up the damages
        std::vector<std::pair<sub_bodypart_str_id, float>> calc_vector;
        for( const bodypart_str_id &bp : vec->limbs ) {
            if( std::find( anat.begin(), anat.end(), bp.id() ) == anat.end() ) {
                continue;
            }
            add_msg_debug( debugmode::DF_MELEE, "Evaluating limb %s for vector %s", bp->name, vec.c_str() );
            if( !limb_matches_vector_flags( bp, vec ) ) {
                continue;
            }
            const int bp_hp_cur = bp->main_part == bp ? user.get_part_hp_cur( bp )
                                  : user.get_part_hp_cur( bp->main_part );
            const int bp_hp_max = bp->main_part == bp ? user.get_part_hp_max( bp )
                                  : user.get_part_hp_max( bp->main_part );
            if( ( 100 * bp_hp_cur / bp_hp_max ) > vec->bp_hp_limit &&
                user.get_part_encumbrance( bp ) < vec->encumbrance_limit ) {
                const sub_bodypart_str_id current_contact = find_contact_sublimb( bp, vec );
                float unarmed_damage = calculate_vector_damage( user, vec, current_contact ).total_damage();
                if( unarmed_damage <= 0.0f ) {
                    // Give extra/damage-less vectors a base chance to be chosen
                    unarmed_damage = 1.0f;
                }
                calc_vector.emplace_back( current_contact, unarmed_damage );
                add_msg_debug( debugmode::DF_MELEE,
                               "Bodypart %s eligable for attack vector %s weight %.1f (contact area %s)",
                               bp.c_str(), vec.c_str(), unarmed_damage, current_contact->name );
            }
        }
        if( calc_vector.empty() ) {
            add_msg_debug( debugmode::DF_MELEE, "Vector %s found no eligable bodyparts, discarding",
                           vec.c_str() );
            continue;
        }
        std::sort( calc_vector.begin(),
                   calc_vector.end(), []( const std::pair<sub_bodypart_str_id, float> &a,
        const std::pair<sub_bodypart_str_id, float> &b ) {
            return a.second < b.second;
        } );
        list.add( vec, calc_vector.rbegin()->second );
        storage.emplace_back( vec, calc_vector.rbegin()->first );
        add_msg_debug( debugmode::DF_MELEE,
                       "Chose contact sublimb %s for vector %s with weight %.1f; %d stored vectors",
                       calc_vector.rbegin()->first->name, vec.c_str(), calc_vector.rbegin()->second, storage.size() );
    }
    if( list.empty() ) {
        return std::nullopt;
    }
    const attack_vector_id ret = *list.pick( ccb::sim::random::bits( user.world() ) );
    add_msg_debug( debugmode::DF_MELEE, "Picked vector %s for technique %s", ret.c_str(),
                   tech.c_str() );
    for( const auto &iterate : storage ) {
        if( iterate.first == ret ) {
            return iterate;
        }
    }
    return std::nullopt;
}

damage_instance character_martial_arts::calculate_vector_damage( const Character &user,
        const attack_vector_id &vec, const sub_bodypart_str_id &contact_area ) const
{
    // Calculate unarmed damage for the given sublimb(s)
    damage_instance ret;
    // If we got this far the limb is not overencumbered
    // But do filter on the flag to bring it in line with the actual damage calc
    if( !ccb::domains::character::natural_attack_restricted_on( user,  contact_area->parent ) ) {
        ret.add( contact_area->parent->unarmed_damage_instance() );
        add_msg_debug( debugmode::DF_MELEE,
                       "Unarmed damage of bodypart %s %.1f", contact_area->parent->name,
                       ret.total_damage() );
    }
    if( !ccb::domains::character::natural_attack_restricted_on( user,  contact_area ) ) {
        ret.add( contact_area->unarmed_damage );
        add_msg_debug( debugmode::DF_MELEE,
                       "Unarmed damage of subpart %s %.1f, total damage %.1f", contact_area->parent->name,
                       contact_area->unarmed_damage.total_damage(),
                       ret.total_damage() );
    }
    // Add any bonus from worn armor if the vector allows it
    if( vec->armor_bonus ) {
        outfit current_worn = user.inventory_state().worn;
        item *unarmed_weapon = current_worn.current_unarmed_weapon( contact_area );
        if( unarmed_weapon != nullptr ) {
            ret.add( ccb::domains::items::base_damage_melee( *( unarmed_weapon ) ) );
            add_msg_debug( debugmode::DF_MELEE,
                           "Unarmed weapon %s found, melee damage %.1f, new total damage %.1f",
                           unarmed_weapon->display_name(),
                           ccb::domains::items::base_damage_melee( *( unarmed_weapon ) ).total_damage(),
                           ret.total_damage() );
        }
    }
    return ret;
}

bool character_martial_arts::can_leg_block( const Character &owner ) const
{
    const martialart &ma = style_selected.obj();
    ///\EFFECT_UNARMED increases ability to perform leg block
    const int unarmed_skill = ccb::domains::character::has_active_bionic( owner,
                              bio_cqb ) ? 5 : owner.get_skill_level(
                                  skill_unarmed );

    // Before we check our legs, can you block at all?
    const bool block_with_skill = unarmed_skill >= ma.leg_block;
    const bool block_with_bio_armor = ma.leg_block_with_bio_armor_legs &&
                                      owner.has_bionic( bio_armor_legs );
    if( !( block_with_skill || block_with_bio_armor ) ) {
        return false;
    }

    // Success conditions.
    // Do we have boring human anatomy? Use the basic calculation
    // Legs are harder to block with, so the score thresholds stay the same
    if( !owner.has_flag( json_flag_NONSTANDARD_BLOCK ) ) {
        return owner.get_limb_score( limb_score_block, bp_type::leg ) >= 0.5f;
    } else {
        // Check all standard legs for the score threshold
        for( const bodypart_id &bp : owner.get_all_body_parts_of_type( bp_type::leg ) ) {
            if( !bp->has_flag( json_flag_NONSTANDARD_BLOCK ) &&
                owner.get_part( bp )->get_limb_score( owner, limb_score_block ) * bp->limbtypes.at(
                    bp_type::leg ) >= 0.25f ) {
                return true;
            }
        }
    }

    // if not above, can't block.
    return false;
}

bool character_martial_arts::can_arm_block( const Character &owner ) const
{
    const martialart &ma = style_selected.obj();
    ///\EFFECT_UNARMED increases ability to perform arm block
    const int unarmed_skill = ccb::domains::character::has_active_bionic( owner,
                              bio_cqb ) ? 5 : owner.get_skill_level(
                                  skill_unarmed );

    // before we check our arms, can you block at all?
    const bool block_with_skill = unarmed_skill >= ma.arm_block;
    const bool block_with_bio_armor = ma.arm_block_with_bio_armor_arms &&
                                      owner.has_bionic( bio_armor_arms );
    if( !( block_with_skill || block_with_bio_armor ) ) {
        return false;
    }

    // Success conditions.
    // Do we have boring human anatomy? Use the basic calculation
    if( !owner.has_flag( json_flag_NONSTANDARD_BLOCK ) ) {
        return owner.get_limb_score( limb_score_block, bp_type::arm ) >= 0.5f;
    } else {
        // Check all standard arms for the score threshold
        for( const bodypart_id &bp : owner.get_all_body_parts_of_type( bp_type::arm ) ) {
            if( !bp->has_flag( json_flag_NONSTANDARD_BLOCK ) &&
                owner.get_part( bp )->get_limb_score( owner, limb_score_block ) * bp->limbtypes.at(
                    bp_type::arm ) >= 0.25f ) {
                return true;
            }
        }
    }
    // if not above, can't block.
    return false;
}

bool character_martial_arts::can_nonstandard_block( const Character &owner ) const
{
    // No nonstandard limb that blocks
    if( !owner.has_flag( json_flag_NONSTANDARD_BLOCK ) && !owner.has_flag( json_flag_ALWAYS_BLOCK ) ) {
        return false;
    }

    const martialart &ma = style_selected.obj();
    // Bionic combatives won't help with nonstandard anatomy
    const int unarmed_skill = owner.get_skill_level(
                                  skill_unarmed );
    const bool block_with_skill = unarmed_skill >= ma.nonstandard_block;

    // Filter out the case where the flagged BP is overencumbered/broken but blocking score is contributed by arms/legs

    // Success conditions
    // Return true if the limbs which would always block can block
    if( owner.has_flag( json_flag_ALWAYS_BLOCK ) ) {
        for( const bodypart_id &bp : owner.get_all_body_parts_with_flag( json_flag_ALWAYS_BLOCK ) ) {
            if( owner.get_part( bp )->get_limb_score( owner, limb_score_block ) >= 0.25f ) {
                return true;
            }
        }
    }
    // Return true if we're skilled enough to block and we have at least one limb ready to block
    if( block_with_skill ) {
        for( const bodypart_id &bp : owner.get_all_body_parts_with_flag( json_flag_NONSTANDARD_BLOCK ) ) {
            if( owner.get_part( bp )->get_limb_score( owner, limb_score_block ) >= 0.25f ) {
                return true;
            }
        }
    }

    return false;
}

bool character_martial_arts::is_force_unarmed() const
{
    return style_selected->force_unarmed;
}

bool character_martial_arts::can_weapon_block() const
{
    return !style_selected->prevent_weapon_blocking;
}

void character_martial_arts::clear_all_effects( Character &owner )
{
    style_selected->remove_all_buffs( owner );
}


template<typename C, typename F>
static void accumulate_ma_buff_effects( const C &container, F f )
{
    for( auto &elem : container ) {
        for( auto &eff : elem.second ) {
            if( auto buff = ma_buff::from_effect( eff.second ) ) {
                f( *buff, eff.second );
            }
        }
    }
}

template<typename C, typename F>
static bool search_ma_buff_effect( const C &container, F f )
{
    for( auto &elem : container ) {
        for( auto &eff : elem.second ) {
            if( auto buff = ma_buff::from_effect( eff.second ) ) {
                if( f( *buff, eff.second ) ) {
                    return true;
                }
            }
        }
    }
    return false;
}

// bonuses
float ccb::domains::character::mabuff_tohit_bonus( const Character &char_self )
{
    float ret = 0.0f;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & ) {
        ret += b.hit_bonus( char_self );
    } );
    return ret;
}
float ccb::domains::character::mabuff_critical_hit_chance_bonus( const Character &char_self )
{
    float ret = 0.0f;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.critical_hit_chance_bonus( char_self );
    } );
    return ret;
}
float ccb::domains::character::mabuff_dodge_bonus( const Character &char_self )
{
    float ret = 0.0f;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.dodge_bonus( char_self );
    } );
    return ret;
}
int ccb::domains::character::mabuff_block_bonus( const Character &char_self )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.block_bonus( char_self );
    } );
    return ret;
}
int ccb::domains::character::mabuff_block_effectiveness_bonus( const Character &char_self )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.block_effectiveness_bonus( char_self );
    } );
    return ret;
}
int ccb::domains::character::mabuff_speed_bonus( const Character &char_self )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.speed_bonus( char_self );
    } );
    return ret;
}
int ccb::domains::character::mabuff_arpen_bonus( const Character &char_self,
        const damage_type_id &type )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, type,
          &char_self]( const ma_buff & b, const effect & d ) {
        ret += d.get_intensity() * b.arpen_bonus( char_self, type );
    } );
    return ret;
}
int ccb::domains::character::mabuff_armor_bonus( const Character &char_self,
        const damage_type_id &type )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, type,
          &char_self]( const ma_buff & b, const effect & d ) {
        ret += d.get_intensity() * b.armor_bonus( char_self, type );
    } );
    return ret;
}
float ccb::domains::character::mabuff_damage_mult( const Character &char_self,
        const damage_type_id &type )
{
    float ret = 1.f;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, type,
          &char_self]( const ma_buff & b, const effect & d ) {
        // This is correct, so that a 20% buff (1.2) plus a 20% buff (1.2)
        // becomes 1.4 instead of 2.4 (which would be a 240% buff)
        ret *= d.get_intensity() * ( b.damage_mult( char_self, type ) - 1 ) + 1;
    } );
    return ret;
}
int ccb::domains::character::mabuff_damage_bonus( const Character &char_self,
        const damage_type_id &type )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, type,
          &char_self]( const ma_buff & b, const effect & d ) {
        ret += d.get_intensity() * b.damage_bonus( char_self, type );
    } );
    return ret;
}
int ccb::domains::character::mabuff_attack_cost_penalty( const Character &char_self )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        ret += d.get_intensity() * b.bonuses.get_flat( char_self, affected_stat::MOVE_COST );
    } );
    return ret;
}
float ccb::domains::character::mabuff_attack_cost_mult( const Character &char_self )
{
    float ret = 1.0f;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, &char_self]( const ma_buff & b,
    const effect & d ) {
        // This is correct, so that a 20% buff (1.2) plus a 20% buff (1.2)
        // becomes 1.4 instead of 2.4 (which would be a 240% buff)
        ret *= d.get_intensity() * ( b.bonuses.get_mult( char_self,
                                     affected_stat::MOVE_COST ) - 1 ) + 1;
    } );
    return ret;
}

bool ccb::domains::character::has_mabuff_flag( const Character &char_self,
        const json_character_flag &flag )
{
    return search_ma_buff_effect( char_self.get_effects_map(), [flag]( const ma_buff & b,
    const effect & ) {
        return b.has_flag( flag );
    } );
}

int ccb::domains::character::count_mabuff_flag( const Character &char_self,
        const json_character_flag &flag )
{
    int ret = 0;
    accumulate_ma_buff_effects( char_self.get_effects_map(), [&ret, flag]( const ma_buff & b,
    const effect & ) {
        ret += b.has_flag( flag );
    } );
    return ret;
}

bool ccb::domains::character::is_melee_bash_damage_cap_bonus( const Character &char_self )
{
    return search_ma_buff_effect( char_self.get_effects_map(), []( const ma_buff & b, const effect & ) {
        return b.is_melee_bash_damage_cap_bonus();
    } );
}
bool ccb::domains::character::is_quiet( const Character &char_self )
{
    return search_ma_buff_effect( char_self.get_effects_map(), []( const ma_buff & b, const effect & ) {
        return b.is_quiet();
    } );
}
bool ccb::domains::character::is_stealthy( const Character &char_self )
{
    return search_ma_buff_effect( char_self.get_effects_map(), []( const ma_buff & b, const effect & ) {
        return b.is_stealthy();
    } );
}

bool ccb::domains::character::can_melee( const Character &char_self )
{
    return search_ma_buff_effect( char_self.get_effects_map(), []( const ma_buff & b, const effect & ) {
        return b.can_melee();
    } );
}

bool ccb::domains::character::has_mabuff( const Character &char_self,  const mabuff_id &id )
{
    return search_ma_buff_effect( char_self.get_effects_map(), [&id]( const ma_buff & b,
    const effect & ) {
        return b.id == id;
    } );
}

bool Character::has_grab_break_tec() const
{
    return progression_.martial_arts_data->get_grab_break( *this ).id != tec_none;
}

