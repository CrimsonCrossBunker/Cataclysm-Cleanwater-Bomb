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
#include <lua_platform_state.h>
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
#include "item_activation.h"
#include "item_consumption.h"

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
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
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


static const efftype_id effect_masked_scent( "masked_scent" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_NON_THRESH( "NON_THRESH" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_lift( "lift" );
static const limb_score_id limb_score_manip( "manip" );
static const scenttype_id scent_sc_human( "sc_human" );

bool Character::has_min_manipulators() const
{
    return get_limb_score( limb_score_manip ) > MIN_MANIPULATOR_SCORE;
}

/** Returns true if the character has two functioning arms and two human-like hands */
bool Character::has_two_arms_lifting() const
{
    // Encumbrance slows handling, but does not remove an otherwise functional limb.
    // Keep wound penalties and the separate RESTRICT_HANDS check in can_wield.
    return get_limb_score( limb_score_lift, bp_type::arm, 0 ) > 0.5f &&
           get_limb_score( limb_score_grip, bp_type::hand, 0 ) > 0.5f;
}

std::set<matec_id> Character::get_limb_techs() const
{
    std::set<matec_id> result;
    for( const bodypart_id &part : get_all_body_parts() ) {
        const bodypart *bp = get_part( part );
        if( !bp->is_limb_overencumbered( *this ) && bp->get_hp_cur() > part->health_limit ) {
            std::set<matec_id> part_tech = get_part( part )->get_limb_techs( *this );
            result.insert( part_tech.begin(), part_tech.end() );
        }
    }
    return result;
}

int Character::get_working_arm_count() const
{
    int limb_count = 0;
    bp_type arm_type = bp_type::arm;
    for( const bodypart_id &part : get_all_body_parts_of_type( arm_type ) ) {
        // Almost broken or overencumbered arms don't count
        if( get_part( part )->get_limb_score( *this,
                                              limb_score_lift ) * part->limbtypes.at( arm_type ) >= 0.1 &&
            !get_part( part )->is_limb_overencumbered( *this ) ) {
            limb_count++;
        }
    }
    return limb_count;
}

// working is defined here as not broken
bool Character::enough_working_legs() const
{
    int limb_count = 0;
    int working_limb_count = 0;
    for( const bodypart_id &part : get_all_body_parts() ) {
        if( part->primary_limb_type() == bp_type::leg ) {
            limb_count++;
            if( !is_limb_broken( part ) ) {
                working_limb_count++;
            }
        }
    }

    return working_limb_count == limb_count;
}

// working is defined here as not broken
int Character::get_working_leg_count() const
{
    int working_limb_count = 0;
    for( const bodypart_id &part : get_all_body_parts() ) {
        if( part->primary_limb_type() == bp_type::leg ) {
            if( !is_limb_broken( part ) ) {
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

int Character::mutation_height( const trait_id &mut ) const
{
    const mutation_branch &mdata = mut.obj();
    int height_prereqs = 0;
    int height_prereqs2 = 0;
    for( const trait_id &prereq : mdata.prereqs ) {
        height_prereqs = std::max( mutation_height( prereq ), height_prereqs );
    }
    for( const trait_id &prereq : mdata.prereqs2 ) {
        height_prereqs2 = std::max( mutation_height( prereq ), height_prereqs2 );
    }
    return std::max( height_prereqs, height_prereqs2 ) + 1;
}

void Character::calc_mutation_levels()
{
    body_state_.mutation_category_level.clear();
    // This intentionally counts multiple leads_to mutations
    // from the same root mutation as having full height

    // For each of our mutations...
    for( const trait_id &mut : get_mutations( true, true ) ) {
        const mutation_branch &mdata = mut.obj();
        if( mdata.threshold ) {
            // Thresholds are worth 10, and technically support multiple categories
            for( const mutation_category_id &cat : mdata.category ) {
                body_state_.mutation_category_level[cat] += 10;
            }
            continue;
        }
        // ... if we don't have a valid addititive version...
        bool have_upgrade = false;
        for( const trait_id &upgrade : mdata.additions ) {
            const mutation_branch &upgradedata = upgrade.obj();
            if( has_trait( upgrade ) && !upgradedata.flags.count( json_flag_NON_THRESH ) ) {
                have_upgrade = true;
                break;
            }
        }
        if( !have_upgrade && !mdata.flags.count( json_flag_NON_THRESH ) ) {
            // ... find the mutations distance from normalcy...
            int mut_height = mutation_height( mut );
            // ... and for each category it falls in...
            for( const mutation_category_id &cat : mdata.category ) {
                // ... add the height and a constant value
                body_state_.mutation_category_level[cat] += mut_height + 2;
            }
        }
    }
}

void Character::drench_mut_calc()
{
    for( const bodypart_id &bp : get_all_body_parts() ) {
        int ignored = 0;
        int neutral = 0;
        int good = 0;

        for( const trait_id &iter : get_functioning_mutations() ) {
            const mutation_branch &mdata = iter.obj();
            const auto wp_iter = mdata.protection.find( bp.id() );
            if( wp_iter != mdata.protection.end() ) {
                ignored += wp_iter->second.x;
                neutral += wp_iter->second.y;
                good += wp_iter->second.z;
            }
        }
        set_part_mut_drench( bp, { WT_GOOD, good } );
        set_part_mut_drench( bp, { WT_NEUTRAL, neutral } );
        set_part_mut_drench( bp, { WT_IGNORED, ignored } );
    }
}

void Character::recalculate_bodyparts()
{
    body_part_set body_set;
    for( const bodypart_id &bp : creature_anatomy->get_bodyparts() ) {
        body_set.set( bp.id() );
    }
    body_set = enchantment_cache->modify_bodyparts( body_set );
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
    tally_organic_size();
    recalc_limb_energy_usage();

    add_msg_debug( debugmode::DF_ANATOMY_BP, "New healthy kcal %d",
                   get_healthy_kcal() );
    calc_encumbrance();
    add_msg_debug( debugmode::DF_ANATOMY_BP, "New stored kcal %d",
                   get_stored_kcal() );
    add_msg_debug( debugmode::DF_ANATOMY_BP, "New organic size %.1f",
                   get_cached_organic_size() );
}

void Character::recalculate_enchantment_cache( bool update_body )
{
    enchantment_cache->clear();

    cache_visit_items_with( "is_relic", &item::is_relic, [this]( const item_location & it ) {
        for( const enchant_cache &ench : it->get_proc_enchantments() ) {
            if( ench.is_active( *this, *it ) ) {
                enchantment_cache->force_add( ench );
            }
        }
        for( const enchantment &ench : it->get_defined_enchantments() ) {
            if( ench.is_active( *this, *it ) ) {
                enchantment_cache->force_add( ench, *this );
            }
        }
    } );


    for( const bionic &bio : *body_state_.my_bionics ) {
        const bionic_id &bid = bio.id;

        for( const enchantment_id &ench_id : bid->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, bio.powered &&
                                bid->has_flag( json_flag_BIONIC_TOGGLED ) ) ) {
                enchantment_cache->force_add( ench, *this );
            }
        }
    }

    for( const auto &elem : *effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, true ) ) {
                enchantment_cache->force_add( ench, *this );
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
        update_cached_mutations();
    }
    for( const std::pair < const trait_id, trait_data > &mut_map : body_state_.cached_mutations ) {
        if( mut_map.second.corrupted == 0 ) {
            const mutation_branch &mut = mut_map.first.obj();
            for( const enchantment_id &ench_id : mut.enchantments ) {
                const enchantment &ench = ench_id.obj();
                if( ench.is_active( *this, mut.activated && mut_map.second.powered ) ) {
                    enchantment_cache->force_add( ench, *this );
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
    recalc_hp();
}

void Character::update_cached_mutations()
{
    const std::vector < trait_id > &new_muts = body_state_.new_mutation_cache->get_mutations();
    const std::vector < trait_id > &old_muts = body_state_.old_mutation_cache->get_mutations();
    if( body_state_.my_mutations_dirty.empty() ) {
        if( body_state_.cached_mutations.empty() ) {
            // migration from old save
            body_state_.cached_mutations = body_state_.my_mutations;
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
                body_state_.mutations_to_remove.insert( it );
            } else {
                for( auto &iter : body_state_.my_mutations_dirty ) {
                    if( are_opposite_traits( it, iter.first ) || b_is_lower_trait_of_a( it, iter.first )
                        || are_same_type_traits( it, iter.first ) ) {
                        ++iter.second.corrupted;
                        if( body_state_.my_mutations.count( it ) ) {
                            ++body_state_.my_mutations[it].corrupted;
                        }
                    }
                }
            }
        }
        for( auto &iter : body_state_.my_mutations_dirty ) {
            body_state_.cached_mutations.emplace( iter );
            if( iter.second.corrupted == 0 ) {
                mutation_effect( iter.first, false );
                do_mutation_updates();
            }
        }
        for( const trait_id &it : new_muts ) {
            auto exists = find( old_muts.begin(), old_muts.end(), it );
            if( exists == old_muts.end() && !body_state_.cached_mutations.count( it ) ) {
                body_state_.mutations_to_add.insert( it );
            }
        }
    } else {
        for( auto &it : body_state_.my_mutations_dirty ) {
            body_state_.cached_mutations.emplace( it );
            mutation_effect( it.first, false );
            do_mutation_updates();
        }
        for( const trait_id &it : new_muts ) {
            if( !body_state_.cached_mutations.count( it ) ) {
                body_state_.mutations_to_add.insert( it );
            }
        }
    }
    body_state_.my_mutations_dirty.clear();
    body_state_.old_mutation_cache = body_state_.new_mutation_cache;
    body_state_.new_mutation_cache->clear();
    if( body_state_.mutations_to_add.empty() && body_state_.mutations_to_remove.empty() ) {
        // Quick bail out as no changes happened.
        return;
    }

    const std::vector < trait_id > &current_traits = get_mutations();
    for( const trait_id &mut : body_state_.mutations_to_remove ) {
        // check if the player still has a mutation
        // since a trait from an item might be provided by another item as well
        auto it = std::find( current_traits.begin(), current_traits.end(), mut );
        if( it == current_traits.end() ) {
            for( auto &iter : body_state_.cached_mutations ) {
                if( ( are_opposite_traits( iter.first, mut ) || b_is_higher_trait_of_a( iter.first, mut )
                      || are_same_type_traits( iter.first, mut ) ) && iter.second.corrupted > 0 ) {
                    --iter.second.corrupted;
                    if( body_state_.my_mutations.count( iter.first ) ) {
                        --body_state_.my_mutations[iter.first].corrupted;
                    }
                    if( iter.second.corrupted == 0 ) {
                        mutation_effect( iter.first, false );
                        do_mutation_updates();
                    }
                }
            }
            body_state_.cached_mutations.erase( mut );
            mutation_loss_effect( mut );
            do_mutation_updates();
        }
    }
    for( const trait_id &mut : body_state_.mutations_to_add ) {
        for( auto &iter : body_state_.cached_mutations ) {
            if( are_opposite_traits( iter.first, mut ) || b_is_higher_trait_of_a( iter.first, mut )
                || are_same_type_traits( iter.first, mut ) ) {
                ++iter.second.corrupted;
                if( body_state_.my_mutations.count( iter.first ) ) {
                    ++body_state_.my_mutations[iter.first].corrupted;
                }
                if( iter.second.corrupted == 1 ) {
                    mutation_loss_effect( iter.first );
                    do_mutation_updates();
                }
            }
        }
        body_state_.cached_mutations.emplace( mut, trait_data() );
        mutation_effect( mut, true );
        do_mutation_updates();
    }
    body_state_.mutations_to_add.clear();
    body_state_.mutations_to_remove.clear();
    body_state_.trait_flag_cache.clear();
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

mutation_category_id Character::get_threshold_category() const
{
    for( const trait_id &mut : get_functioning_mutations() ) {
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

void Character::update_type_of_scent( bool init )
{
    scenttype_id new_scent = scent_sc_human;
    for( const trait_id &mut : get_functioning_mutations() ) {
        if( mut.obj().scent_typeid ) {
            new_scent = mut.obj().scent_typeid.value();
        }
    }

    if( !init && new_scent != get_type_of_scent() ) {
        get_scent().reset();
    }
    set_type_of_scent( new_scent );
}

void Character::update_type_of_scent( const trait_id &mut, bool gain )
{
    const std::optional < scenttype_id > &mut_scent = mut->scent_typeid;
    if( mut_scent ) {
        if( gain && mut_scent.value() != get_type_of_scent() ) {
            set_type_of_scent( mut_scent.value() );
            get_scent().reset();
        } else {
            update_type_of_scent();
        }
    }
}

void Character::set_type_of_scent( const scenttype_id &id )
{
    body_state_.type_of_scent = id;
}

scenttype_id Character::get_type_of_scent() const
{
    return body_state_.type_of_scent;
}

void Character::restore_scent()
{
    const std::string prev_scent = get_value( "prev_scent" ).str();
    if( !prev_scent.empty() ) {
        remove_effect( effect_masked_scent );
        set_type_of_scent( scenttype_id( prev_scent ) );
        remove_value( "prev_scent" );
        remove_value( "waterproof_scent" );
        add_msg_if_player( m_info, _( "You smell like yourself again." ) );
    }
}

void Character::on_mutation_gain( const trait_id &mid )
{
    mind_.morale->on_mutation_gain( mid );
    progression_.magic->on_mutation_gain( mid, *this );
    update_type_of_scent( mid );
    notify_conditions_changed();
    if( is_avatar() ) {
        as_avatar()->character_mood_face( true );
    }
}

void Character::on_mutation_loss( const trait_id &mid )
{
    mind_.morale->on_mutation_loss( mid );
    progression_.magic->on_mutation_loss( mid, *this );
    update_type_of_scent( mid, false );
    notify_conditions_changed();
    if( is_avatar() ) {
        as_avatar()->character_mood_face( true );
    }
}

void Character::on_stat_change( const std::string &stat, int value )
{
    mind_.morale->on_stat_change( stat, value );
}

bool Character::has_opposite_trait( const trait_id &flag ) const
{
    return !get_opposite_traits( flag ).empty();
}

std::unordered_set < trait_id > Character::get_opposite_traits( const trait_id &flag ) const
{
    std::unordered_set < trait_id > traits;
    for( const trait_id &i : flag->cancels ) {
        if( has_trait( i ) ) {
            traits.insert( i );
        }
    }
    for( const std::pair < const trait_id, trait_data > &mut : body_state_.cached_mutations ) {
        for( const trait_id &canceled_trait : mut.first->cancels ) {
            if( canceled_trait == flag ) {
                traits.insert( mut.first );
            }
        }
    }
    return traits;
}
