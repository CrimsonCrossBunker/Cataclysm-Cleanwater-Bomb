#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/craft_command.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character_action_guard.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"


#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
static const efftype_id effect_masked_scent( "masked_scent" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_NON_THRESH( "NON_THRESH" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_lift( "lift" );
static const limb_score_id limb_score_manip( "manip" );
static const scenttype_id scent_sc_human( "sc_human" );

bool ccb::domains::character::has_min_manipulators( const Character &char_self )
{
    return char_self.get_limb_score( limb_score_manip ) > MIN_MANIPULATOR_SCORE;
}

/** Returns true if the character has two functioning arms and two human-like hands */
bool ccb::domains::character::has_two_arms_lifting( const Character &char_self )
{
    // Encumbrance slows handling, but does not remove an otherwise functional limb.
    // Keep wound penalties and the separate RESTRICT_HANDS check in can_wield.
    return char_self.get_limb_score( limb_score_lift, bp_type::arm, 0 ) > 0.5f &&
           char_self.get_limb_score( limb_score_grip, bp_type::hand, 0 ) > 0.5f;
}

std::set<matec_id> ccb::domains::character::get_limb_techs( const Character &char_self )
{
    std::set<matec_id> result;
    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        const bodypart *bp = char_self.get_part( part );
        if( !bp->is_limb_overencumbered( char_self ) && bp->get_hp_cur() > part->health_limit ) {
            std::set<matec_id> part_tech = char_self.get_part( part )->get_limb_techs( char_self );
            result.insert( part_tech.begin(), part_tech.end() );
        }
    }
    return result;
}

int ccb::domains::character::get_working_arm_count( const Character &char_self )
{
    int limb_count = 0;
    bp_type arm_type = bp_type::arm;
    for( const bodypart_id &part : char_self.get_all_body_parts_of_type( arm_type ) ) {
        // Almost broken or overencumbered arms don't count
        if( char_self.get_part( part )->get_limb_score( char_self,
                                              limb_score_lift ) * part->limbtypes.at( arm_type ) >= 0.1 &&
            !char_self.get_part( part )->is_limb_overencumbered( char_self ) ) {
            limb_count++;
        }
    }
    return limb_count;
}

// working is defined here as not broken
bool ccb::domains::character::enough_working_legs( const Character &char_self )
{
    int limb_count = 0;
    int working_limb_count = 0;
    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        if( part->primary_limb_type() == bp_type::leg ) {
            limb_count++;
            if( !char_self.is_limb_broken( part ) ) {
                working_limb_count++;
            }
        }
    }

    return working_limb_count == limb_count;
}

// working is defined here as not broken
int ccb::domains::character::get_working_leg_count( const Character &char_self )
{
    int working_limb_count = 0;
    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        if( part->primary_limb_type() == bp_type::leg ) {
            if( !char_self.is_limb_broken( part ) ) {
                working_limb_count++;
            }
        }
    }

    return working_limb_count;
}

// this is the source of truth on if a limb is broken so all code to determine
// if a limb is broken should point here to make any future changes to breaking easier
bool Character::is_limb_broken( const bodypart_id &limb ) const
{
    return get_part_hp_cur( limb ) == 0;
}

int ccb::domains::character::mutation_height( const Character &char_self,  const trait_id &mut )
{
    const mutation_branch &mdata = mut.obj();
    int height_prereqs = 0;
    int height_prereqs2 = 0;
    for( const trait_id &prereq : mdata.prereqs ) {
        height_prereqs = std::max( ccb::domains::character::mutation_height( char_self,  prereq ),
                                   height_prereqs );
    }
    for( const trait_id &prereq : mdata.prereqs2 ) {
        height_prereqs2 = std::max( ccb::domains::character::mutation_height( char_self,  prereq ),
                                    height_prereqs2 );
    }
    return std::max( height_prereqs, height_prereqs2 ) + 1;
}

void ccb::domains::character::calc_mutation_levels( Character &char_self )
{
    char_self.body_state().mutation_category_level.clear();
    // This intentionally counts multiple leads_to mutations
    // from the same root mutation as having full height

    // For each of our mutations...
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        const mutation_branch &mdata = mut.obj();
        if( mdata.threshold ) {
            // Thresholds are worth 10, and technically support multiple categories
            for( const mutation_category_id &cat : mdata.category ) {
                char_self.body_state().mutation_category_level[cat] += 10;
            }
            continue;
        }
        // ... if we don't have a valid addititive version...
        bool have_upgrade = false;
        for( const trait_id &upgrade : mdata.additions ) {
            const mutation_branch &upgradedata = upgrade.obj();
            if( char_self.has_trait( upgrade ) && !upgradedata.flags.count( json_flag_NON_THRESH ) ) {
                have_upgrade = true;
                break;
            }
        }
        if( !have_upgrade && !mdata.flags.count( json_flag_NON_THRESH ) ) {
            // ... find the mutations distance from normalcy...
            int mut_height = ccb::domains::character::mutation_height( char_self,  mut );
            // ... and for each category it falls in...
            for( const mutation_category_id &cat : mdata.category ) {
                // ... add the height and a constant value
                char_self.body_state().mutation_category_level[cat] += mut_height + 2;
            }
        }
    }
}

void ccb::domains::character::drench_mut_calc( Character &char_self )
{
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        int ignored = 0;
        int neutral = 0;
        int good = 0;

        for( const trait_id &iter : ccb::domains::character::get_functioning_mutations( char_self ) ) {
            const mutation_branch &mdata = iter.obj();
            const auto wp_iter = mdata.protection.find( bp.id() );
            if( wp_iter != mdata.protection.end() ) {
                ignored += wp_iter->second.x;
                neutral += wp_iter->second.y;
                good += wp_iter->second.z;
            }
        }
        char_self.set_part_mut_drench( bp, { WT_GOOD, good } );
        char_self.set_part_mut_drench( bp, { WT_NEUTRAL, neutral } );
        char_self.set_part_mut_drench( bp, { WT_IGNORED, ignored } );
    }
}

void Character::recalculate_bodyparts()
{
    body_part_set body_set;
    for( const bodypart_id &bp : creature_anatomy->get_bodyparts() ) {
        body_set.set( bp.id() );
    }
    body_set = enchantment_cache->modify_bodyparts( body_set );
    const bool anatomy_changed = body.size() != body_set.count() ||
    std::any_of( body.begin(), body.end(), [&body_set]( const auto & entry ) {
        return !body_set.test( entry.first );
    } );
    std::vector<std::pair<bodypart *, bodypart_id>> previous_heat_targets;
    if( anatomy_changed ) {
        for( auto &[id, part] : body ) {
            if( !part.has_heat_exposure() || !body_set.test( id ) ) {
                continue;
            }
            previous_heat_targets.emplace_back(
                &part, ccb::domains::character::thermal_wound_part( *this, id.id() ) );
        }
    }
    // first come up with the bodyparts that need to be removed from body
    for( auto bp_iter = body.begin(); bp_iter != body.end(); ) {
        if( !body_set.test( bp_iter->first ) ) {
            bp_iter = body.erase( bp_iter );
        } else {
            ++bp_iter;
        }
    }
    // then add the parts in bodyset that are missing from body
    for( const bodypart_str_id &bp : body_set ) {
        if( body.find( bp ) == body.end() ) {
            body[bp] = bodypart( bp );
        }
    }
    for( const auto &[contact, previous_main] : previous_heat_targets ) {
        if( previous_main != ccb::domains::character::thermal_wound_part( *this, contact->get_id() ) ) {
            contact->reset_heat_exposure();
        }
    }
    normalize_onfire_effects();
    ccb::domains::character::drench_mut_calc( *this );
    ccb::domains::character::tally_organic_size( *this );
    ccb::domains::character::recalc_limb_energy_usage( *this );

    add_msg_debug( debugmode::DF_ANATOMY_BP, "New healthy kcal %d",
                   get_healthy_kcal() );
    calc_encumbrance();
    add_msg_debug( debugmode::DF_ANATOMY_BP, "New stored kcal %d",
                   get_stored_kcal() );
    add_msg_debug( debugmode::DF_ANATOMY_BP, "New organic size %.1f",
                   ccb::domains::character::get_cached_organic_size( *this ) );
}

void Character::recalculate_enchantment_cache( bool update_body )
{
    enchantment_cache->clear();
    std::optional<const_dialogue> context;
    const auto add_enchantment = [this, &context]( const enchantment & ench ) {
        if( !context.has_value() ) {
            context.emplace( get_const_talker_for( *this ), nullptr );
        }
        enchantment_cache->force_add_with_dialogue( ench, *context );
    };

    ccb::domains::character::cache_visit_items_with( *this,  "is_relic", &item::is_relic, [this,
    &add_enchantment]( const item_location & it ) {
        if( !has_item( *it ) ) {
            return;
        }
        for( const enchant_cache &ench : ccb::domains::items::get_proc_enchantments( *( it ) ) ) {
            if( ench.is_active_for_owned_item( *this, *it ) ) {
                enchantment_cache->force_add( ench );
            }
        }
        for( const enchantment &ench : ccb::domains::items::get_defined_enchantments( *( it ) ) ) {
            if( ench.is_active_for_owned_item( *this, *it ) ) {
                add_enchantment( ench );
            }
        }
    } );


    for( const bionic &bio : *body_state_.my_bionics ) {
        const bionic_id &bid = bio.id;

        for( const enchantment_id &ench_id : bid->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, bio.powered &&
                                bid->has_flag( json_flag_BIONIC_TOGGLED ) ) ) {
                add_enchantment( ench );
            }
        }
    }

    for( const auto &elem : *effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, true ) ) {
                add_enchantment( ench );
            }
        }
    }

    for( const std::pair < const trait_id, trait_data > &mut_map : body_state_.my_mutations ) {
        if( mut_map.second.corrupted == 0 ) {
            const mutation_branch &mut = mut_map.first.obj();
            for( const enchantment_id &ench_id : mut.enchantments ) {
                const enchantment &ench = ench_id.obj();
                if( ench.is_active( *this, mut.activated && mut_map.second.powered ) ) {
                    enchantment_cache->force_add_mutation( ench );
                }
            }
        }
    }
    if( update_body ) {
        body_state_.new_mutation_cache->mutations = enchantment_cache->mutations;
        ccb::domains::character::update_cached_mutations( *this );
    }
    for( const std::pair < const trait_id, trait_data > &mut_map : body_state_.cached_mutations ) {
        if( mut_map.second.corrupted == 0 ) {
            const mutation_branch &mut = mut_map.first.obj();
            for( const enchantment_id &ench_id : mut.enchantments ) {
                const enchantment &ench = ench_id.obj();
                if( ench.is_active( *this, mut.activated && mut_map.second.powered ) ) {
                    add_enchantment( ench );
                }
            }
        }
    }

    if( !update_body ) {
        return;
    }
    if( enchantment_cache->modifies_bodyparts() ) {
        recalculate_bodyparts();
    }

    // do final statistic recalculations
    if( get_stamina() > get_stamina_max() ) {
        set_stamina( get_stamina_max() );
    }
    ccb::domains::character::recalc_hp( *this );
}

namespace
{

void mark_conflicting_dirty_mutations( Character &char_self, const trait_id &kept )
{
    for( auto &iter : char_self.body_state().my_mutations_dirty ) {
        if( are_opposite_traits( kept, iter.first ) ||
            b_is_lower_trait_of_a( kept, iter.first ) ||
            are_same_type_traits( kept, iter.first ) ) {
            ++iter.second.corrupted;
            if( char_self.body_state().my_mutations.count( kept ) ) {
                ++char_self.body_state().my_mutations[kept].corrupted;
            }
        }
    }
}

void update_corrupted_on_loss( Character &char_self, const trait_id &mut )
{
    for( auto &iter : char_self.body_state().cached_mutations ) {
        if( !( are_opposite_traits( iter.first, mut ) ||
               b_is_higher_trait_of_a( iter.first, mut ) ||
               are_same_type_traits( iter.first, mut ) ) ||
            iter.second.corrupted <= 0 ) {
            continue;
        }
        --iter.second.corrupted;
        if( char_self.body_state().my_mutations.count( iter.first ) ) {
            --char_self.body_state().my_mutations[iter.first].corrupted;
        }
        if( iter.second.corrupted == 0 ) {
            ccb::domains::character::mutation_effect( char_self, iter.first, false );
            ccb::domains::character::do_mutation_updates( char_self );
        }
    }
}

void update_corrupted_on_add( Character &char_self, const trait_id &mut )
{
    for( auto &iter : char_self.body_state().cached_mutations ) {
        if( !( are_opposite_traits( iter.first, mut ) ||
               b_is_higher_trait_of_a( iter.first, mut ) ||
               are_same_type_traits( iter.first, mut ) ) ) {
            continue;
        }
        ++iter.second.corrupted;
        if( char_self.body_state().my_mutations.count( iter.first ) ) {
            ++char_self.body_state().my_mutations[iter.first].corrupted;
        }
        if( iter.second.corrupted == 1 ) {
            ccb::domains::character::mutation_loss_effect( char_self, iter.first );
            ccb::domains::character::do_mutation_updates( char_self );
        }
    }
}

} // namespace

void ccb::domains::character::update_cached_mutations( Character &char_self )
{
    const std::vector < trait_id > &new_muts =
        char_self.body_state().new_mutation_cache->get_mutations();
    const std::vector < trait_id > &old_muts =
        char_self.body_state().old_mutation_cache->get_mutations();
    if( char_self.body_state().my_mutations_dirty.empty() ) {
        if( char_self.body_state().cached_mutations.empty() ) {
            // migration from old save
            char_self.body_state().cached_mutations = char_self.body_state().my_mutations;
        }
        if( new_muts.empty() && old_muts.empty() ) {
            // Quick bail out as no changes happened.
            return;
        }
    }

    if( !old_muts.empty() ) {
        for( const trait_id &it : old_muts ) {
            auto remains = find( new_muts.begin(), new_muts.end(), it );
            if( remains == new_muts.end() ) {
                char_self.body_state().mutations_to_remove.insert( it );
            } else {
                mark_conflicting_dirty_mutations( char_self, it );
            }
        }
        for( auto &iter : char_self.body_state().my_mutations_dirty ) {
            char_self.body_state().cached_mutations.emplace( iter );
            if( iter.second.corrupted == 0 ) {
                ccb::domains::character::mutation_effect( char_self,  iter.first, false );
                ccb::domains::character::do_mutation_updates( char_self );
            }
        }
        for( const trait_id &it : new_muts ) {
            auto exists = find( old_muts.begin(), old_muts.end(), it );
            if( exists == old_muts.end() && !char_self.body_state().cached_mutations.count( it ) ) {
                char_self.body_state().mutations_to_add.insert( it );
            }
        }
    } else {
        for( auto &it : char_self.body_state().my_mutations_dirty ) {
            char_self.body_state().cached_mutations.emplace( it );
            ccb::domains::character::mutation_effect( char_self,  it.first, false );
            ccb::domains::character::do_mutation_updates( char_self );
        }
        for( const trait_id &it : new_muts ) {
            if( !char_self.body_state().cached_mutations.count( it ) ) {
                char_self.body_state().mutations_to_add.insert( it );
            }
        }
    }
    char_self.body_state().my_mutations_dirty.clear();
    char_self.body_state().old_mutation_cache = char_self.body_state().new_mutation_cache;
    char_self.body_state().new_mutation_cache->clear();
    if( char_self.body_state().mutations_to_add.empty() &&
        char_self.body_state().mutations_to_remove.empty() ) {
        // Quick bail out as no changes happened.
        return;
    }

    const std::vector < trait_id > &current_traits = char_self.get_mutations();
    for( const trait_id &mut : char_self.body_state().mutations_to_remove ) {
        // check if the player still has a mutation
        // since a trait from an item might be provided by another item as well
        auto it = std::find( current_traits.begin(), current_traits.end(), mut );
        if( it == current_traits.end() ) {
            update_corrupted_on_loss( char_self, mut );
            char_self.body_state().cached_mutations.erase( mut );
            ccb::domains::character::mutation_loss_effect( char_self,  mut );
            ccb::domains::character::do_mutation_updates( char_self );
        }
    }
    for( const trait_id &mut : char_self.body_state().mutations_to_add ) {
        update_corrupted_on_add( char_self, mut );
        char_self.body_state().cached_mutations.emplace( mut, Character::trait_data() );
        ccb::domains::character::mutation_effect( char_self,  mut, true );
        ccb::domains::character::do_mutation_updates( char_self );
    }
    char_self.body_state().mutations_to_add.clear();
    char_self.body_state().mutations_to_remove.clear();
    char_self.body_state().trait_flag_cache.clear();
}

bool Character::crossed_threshold() const
{
    for( const trait_id &mut : get_mutations() ) {
        if( mut->threshold ) {
            return true;
        }
    }
    return false;
}

mutation_category_id ccb::domains::character::get_threshold_category( const Character &char_self )
{
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( mut->threshold ) {
            const std::map < mutation_category_id, mutation_category_trait > &mutation_categories =
                mutation_category_trait::get_all();
            for( const auto &cat : mutation_categories ) {
                if( cat.second.threshold_mut == mut ) {
                    return cat.first;
                }
            }
        }
    }
    return mutation_category_id::NULL_ID();
}

void ccb::domains::character::update_type_of_scent( Character &char_self,  bool init )
{
    scenttype_id new_scent = scent_sc_human;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( mut.obj().scent_typeid ) {
            new_scent = mut.obj().scent_typeid.value();
        }
    }

    if( !init && new_scent != ccb::domains::character::get_type_of_scent( char_self ) &&
        char_self.world() != nullptr && char_self.world()->scent() != nullptr ) {
        char_self.world()->scent()->reset();
    }
    ccb::domains::character::set_type_of_scent( char_self,  new_scent );
}

void ccb::domains::character::update_type_of_scent( Character &char_self,  const trait_id &mut,
        bool gain )
{
    const std::optional < scenttype_id > &mut_scent = mut->scent_typeid;
    if( mut_scent ) {
        if( gain && mut_scent.value() != ccb::domains::character::get_type_of_scent( char_self ) ) {
            ccb::domains::character::set_type_of_scent( char_self,  mut_scent.value() );
            if( char_self.world() != nullptr && char_self.world()->scent() != nullptr ) {
                char_self.world()->scent()->reset();
            }
        } else {
            ccb::domains::character::update_type_of_scent( char_self );
        }
    }
}

void ccb::domains::character::set_type_of_scent( Character &char_self,  const scenttype_id &id )
{
    char_self.body_state().type_of_scent = id;
}

scenttype_id ccb::domains::character::get_type_of_scent( const Character &char_self )
{
    return char_self.body_state().type_of_scent;
}

void ccb::domains::character::restore_scent( Character &char_self )
{
    const std::string prev_scent = char_self.get_value( "prev_scent" ).str();
    if( !prev_scent.empty() ) {
        char_self.remove_effect( effect_masked_scent );
        ccb::domains::character::set_type_of_scent( char_self,  scenttype_id( prev_scent ) );
        char_self.remove_value( "prev_scent" );
        char_self.remove_value( "waterproof_scent" );
        char_self.add_msg_if_player( m_info, _( "You smell like yourself again." ) );
    }
}

void ccb::domains::character::on_mutation_gain( Character &char_self,  const trait_id &mid )
{
    char_self.mind().morale->on_mutation_gain( mid );
    char_self.progression().magic->on_mutation_gain( mid, char_self );
    ccb::domains::character::update_type_of_scent( char_self,  mid );
    ccb::domains::character::notify_conditions_changed( char_self );
    char_self.invalidate_mood_face_cache();
}

void ccb::domains::character::on_mutation_loss( Character &char_self,  const trait_id &mid )
{
    char_self.mind().morale->on_mutation_loss( mid );
    char_self.progression().magic->on_mutation_loss( mid, char_self );
    ccb::domains::character::update_type_of_scent( char_self,  mid, false );
    ccb::domains::character::notify_conditions_changed( char_self );
    char_self.invalidate_mood_face_cache();
}

void Character::on_stat_change( const std::string &stat, int value )
{
    mind_.morale->on_stat_change( stat, value );
}

bool ccb::domains::character::has_opposite_trait( const Character &char_self,
        const trait_id &flag )
{
    return !ccb::domains::character::get_opposite_traits( char_self,  flag ).empty();
}

std::unordered_set < trait_id > ccb::domains::character::get_opposite_traits(
    const Character &char_self,  const trait_id &flag )
{
    std::unordered_set < trait_id > traits;
    for( const trait_id &i : flag->cancels ) {
        if( char_self.has_trait( i ) ) {
            traits.insert( i );
        }
    }
    for( const std::pair < const trait_id, Character::trait_data > &mut :
         char_self.body_state().cached_mutations ) {
        for( const trait_id &canceled_trait : mut.first->cancels ) {
            if( canceled_trait == flag ) {
                traits.insert( mut.first );
            }
        }
    }
    return traits;
}
