#include "domains/character/mutation.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/mutation_split_internal.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const mutation_category_id mutation_category_ANY( "ANY" );

static std::vector<trait_id> get_all_mutation_prereqs( const trait_id &id )
{
    std::vector<trait_id> ret;
    ret.reserve( id->prereqs.size() + id->prereqs2.size() ); // Lower bound on size.
    for( const trait_id &it : id->prereqs ) {
        ret.push_back( it );
        std::vector<trait_id> these_prereqs = get_all_mutation_prereqs( it );
        ret.insert( ret.end(), these_prereqs.begin(), these_prereqs.end() );
    }
    for( const trait_id &it : id->prereqs2 ) {
        ret.push_back( it );
        std::vector<trait_id> these_prereqs = get_all_mutation_prereqs( it );
        ret.insert( ret.end(), these_prereqs.begin(), these_prereqs.end() );
    }
    return ret;
}

bool Character::mutate_towards( std::vector<trait_id> muts, const mutation_category_id &mut_cat,
                                int num_tries, bool use_vitamins, bool removed_base_trait )
{
    while( !muts.empty() && num_tries > 0 ) {
        int i = ccb::sim::random::range( world(),  0, muts.size() - 1 );
        add_msg_debug( debugmode::DF_MUTATION,
                       "mutate_towards: %d tries left, attempting to mutate towards valid trait %s, removed base trait %s",
                       num_tries,
                       muts[i].c_str(), removed_base_trait ? "true" : "false" );

        if( mutate_towards( muts[i], mut_cat, nullptr, use_vitamins, removed_base_trait ) ) {
            return true;
        }

        muts.erase( muts.begin() + i );
        --num_tries;
    }

    return false;
}

namespace {

enum class mutate_step_result {
    proceed,
    stop_true,
    stop_false
};

mutate_step_result prune_canceled_mutations_for_target(
    Character &ch, const trait_id &mut, const mutation_branch &mdata,
    const mutation_category_trait &category, std::vector<trait_id> &canceltrait,
    bool &removed_base_trait )
{
    std::vector<trait_id> cancel = mdata.cancels;
    std::vector<trait_id> same_type = get_mutations_in_types( mdata.types );
    std::vector<trait_id> all_prereqs = get_all_mutation_prereqs( mut );

    // Check mutations of the same type - except for the ones we might need for pre-reqs
    for( const auto &consider : same_type ) {
        if( std::find( all_prereqs.begin(), all_prereqs.end(), consider ) == all_prereqs.end() ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: same-typed trait %s added to cancel list",
                           consider.c_str() );
            cancel.push_back( consider );
        }
    }

    std::vector<trait_id> cancel_recheck = cancel;

    for( size_t i = 0; i < cancel.size(); i++ ) {
        if( !ch.has_permanent_trait( cancel[i] ) ) {
            cancel.erase( cancel.begin() + i );
            i--;
        } else if( !ch.purifiable( cancel[i] ) ) {
            //If we have the trait, but it's a base trait, don't allow it to be removed normally
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: cancelled trait %s is not purifiable, moving to canceltrait", cancel[i].c_str() );
            canceltrait.push_back( cancel[i] );
            cancel.erase( cancel.begin() + i );
            i--;
        } else if( ch.has_base_trait( cancel [i] ) &&
                   !ccb::sim::random::ratio( ch.world(),  category.base_removal_chance, 100 ) ) {
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: cancelled trait %s is a starting trait and category %s failed its %d%% removal roll, moving to canceltrait",
                           cancel[i].c_str(), category.id.c_str(), category.base_removal_chance );
            canceltrait.push_back( cancel[i] );
            cancel.erase( cancel.begin() + i );
            i--;
        }
    }

    for( size_t i = 0; i < cancel.size(); i++ ) {
        if( !cancel.empty() ) {
            trait_id removed = cancel[i];
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: attempting to remove canceled trait %s",
                           removed.c_str() );
            if( ch.has_base_trait( removed ) ) {
                add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: canceled trait %s is a base trait",
                               cancel[i].c_str() );
                // Need to pass this on, since we might end up gaining prerequisites that would not know about the removal otherwise
                removed_base_trait = true;
                ch.body_state().my_traits.erase( removed );
                ch.add_msg_if_player( _( "Something integral to you has changed.  Good riddance." ) );
            }
            ccb::domains::character::remove_mutation( ch, removed );
            cancel.erase( cancel.begin() + i );
            i--;
            //We intentionally don't cancel entire trees, we prune the current top
        }
    }

    //If we still have anything to cancel, we aren't done pruning, but should stop for now
    for( const trait_id &trait : cancel_recheck ) {
        if( ch.has_permanent_trait( trait ) ) {
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: bailed out on cancel_recheck because of trait %s still existing", trait.c_str() );
            return mutate_step_result::stop_true;
        }
    }

    for( auto &m : canceltrait ) {
        if( !ch.purifiable( m ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: canceltrait %s is not purifiable",
                           m.c_str() );
            // We can't cancel unpurifiable mutations
            return mutate_step_result::stop_false;
        }
    }

    return mutate_step_result::proceed;
}

mutate_step_result check_mutation_bionic_and_threshold_gates(
    Character &ch, const trait_id &mut, const mutation_branch &mdata,
    const mutation_category_id &mut_cat, const mutation_category_trait &category,
    const bool use_vitamins, const bool removed_base_trait )
{
    // Check for threshold mutation, if needed
    bool mut_is_threshold = mdata.threshold;
    bool c_has_threshreq = false;
    bool mut_is_profession = mdata.profession;
    std::vector<trait_id> threshreq = mdata.threshreq;

    // It shouldn't pick a Threshold anyway--they're supposed to be non-Valid
    // and aren't categorized. This can happen if someone makes a threshold mutation into a prerequisite.
    if( mut_is_threshold ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: failed, rolled threshold trait %s",
                       mdata.id.c_str() );
        ch.add_msg_if_player( _( "You feel something straining deep inside you, yearning to be free…" ) );
        return mutate_step_result::stop_false;
    }
    if( mut_is_profession ) {
        // Profession picks fail silently
        return mutate_step_result::stop_false;
    }

    for( const bionic_id &bid : ccb::domains::character::get_bionics( ch ) ) {
        if( bid->mutation_conflicts.count( mut ) != 0 ) {
            return ccb::domains::character::handle_bio_mut_conflict( ch, bid, mut )
                   ? mutate_step_result::stop_true : mutate_step_result::stop_false;
        }
        // We shouldn't ever get here, because of mutation_ok
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( mid == mut ) {
                add_msg_debug( debugmode::DF_MUTATION,
                               "mutate_towards: failed, bionic %s prevents mutation (canceled mutation)", bid.c_str() );
                ch.add_msg_if_player(
                    _( "Your churning flesh strains painfully against your %1$s for a moment, then the feeling fades." ),
                    bid->name );
                return mutate_step_result::stop_false;
            }
        }
    }

    for( size_t i = 0; !c_has_threshreq && i < threshreq.size(); i++ ) {
        if( ch.has_permanent_trait( threshreq[i] ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: necessary threshold %s found",
                           threshreq[i].c_str() );
            c_has_threshreq = true;
        }
        for( const trait_id &subst : threshreq[i]->threshold_substitutes ) {
            if( ch.has_permanent_trait( subst ) ) {
                add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: substitute threshold %s found",
                               subst.c_str() );
                if( mdata.strict_threshreq ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate_towards: …but no threshold substitutions allowed for trait %s",
                                   subst.c_str(), mdata.name() );
                    continue;
                }
                c_has_threshreq = true;
            }
        }
    }

    // No crossing The Threshold by simply not having it
    if( !c_has_threshreq && !threshreq.empty() ) {
        ch.add_msg_if_player( _( "You feel something straining deep inside you, yearning to be free…" ) );
        return mutate_step_result::stop_false;
    }

    const vitamin_id mut_vit = mut_cat == mutation_category_ANY ||
                               !use_vitamins ? vitamin_id::NULL_ID() :
                               category.vitamin;

    if( mut_vit != vitamin_id::NULL_ID() ) {
        float vitamin_cost = mdata.vitamin_cost;
        if( removed_base_trait ) {
            vitamin_cost *= category.base_removal_cost_mul;
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: removed starting trait, vitamin cost multiplier of category %s %.1f",
                           mut_cat.c_str(), category.base_removal_cost_mul );
        }
        if( ch.vitamin_get( mut_vit ) >= vitamin_cost ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin %s level %d, vitamin cost %.1f",
                           mut_vit.c_str(), ch.vitamin_get( mut_vit ), vitamin_cost );
            ch.vitamin_mod( mut_vit, -vitamin_cost );
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin level %d", ch.vitamin_get( mut_vit ) );
        } else {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin %s level %d below vitamin cost %d",
                           mut_vit.c_str(), ch.vitamin_get( mut_vit ), vitamin_cost );
            return mutate_step_result::stop_false;
        }
    }

    return mutate_step_result::proceed;
}

trait_id find_replaced_prereq_mutation( const Character &ch, const trait_id &mut,
                                        const std::vector<trait_id> &prereqs )
{
    trait_id replacing = trait_id::NULL_ID();
    for( const trait_id &elem : prereqs ) {
        if( ch.has_permanent_trait( elem ) ) {
            const mutation_branch &p = elem.obj();
            for( size_t j = 0; !replacing && j < p.replacements.size(); j++ ) {
                if( p.replacements[j] == mut ) {
                    replacing = elem;
                }
            }
        }
    }
    return replacing;
}

void apply_mutation_prereq_replacements(
    Character &ch, const mutation_branch &mdata, const trait_id &replacing,
    const trait_id &replacing2, const std::string &gained_name, bool &do_interrupt,
    bool &mutation_replaced )
{
    game_message_type rating;
    if( replacing ) {
        const mutation_branch &replace_mdata = replacing.obj();
        const std::string lost_name = ch.mutation_name( replacing );
        if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( replace_mdata.points - mdata.points < 0 ) {
            rating = m_good;
        } else if( mdata.points - replace_mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Both new and old mutation visible
        if( mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your %1$s mutation turns into %2$s!" ),
                                      _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                      lost_name, gained_name );
        }
        // New mutation visible, precursor invisible
        if( mdata.player_display && !replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
        }
        // Precursor visible, new mutation invisible
        if( !mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating, _( "You lose your %s mutation." ),
                                      _( "<npcname> loses their %s mutation." ), lost_name );
        }
        // Both new and old mutation invisible
        else {
            do_interrupt = false;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), replace_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), replace_mdata.id );
        }
        ch.unset_mutation( replacing );
        mutation_replaced = true;
    }
    if( replacing2 ) {
        const mutation_branch &replace_mdata = replacing2.obj();
        const std::string lost_name = ch.mutation_name( replacing2 );
        if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( replace_mdata.points - mdata.points < 0 ) {
            rating = m_good;
        } else if( mdata.points - replace_mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Both new and old mutation visible
        if( mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your %1$s mutation turns into %2$s!" ),
                                      _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                      lost_name, gained_name );
        }
        // New mutation visible, precursor invisible
        else if( mdata.player_display && !replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
        }
        // Precursor visible, new mutation invisible
        else if( !mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You lose your %s mutation." ),
                                      _( "<npcname> loses their %s mutation." ), lost_name );
        }
        // Both new and old mutation invisible
        else {
            do_interrupt = false;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), replace_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), replace_mdata.id );
        }
        ch.unset_mutation( replacing2 );
        mutation_replaced = true;
    }
}

void apply_mutation_cancel_and_gain_messages(
    Character &ch, const mutation_branch &mdata, const std::vector<trait_id> &canceltrait,
    const std::string &gained_name, bool &do_interrupt, bool &mutation_replaced )
{
    game_message_type rating;
    for( const auto &i : canceltrait ) {
        const mutation_branch &cancel_mdata = i.obj();
        const std::string lost_name = ch.mutation_name( i );
        if( mdata.mixed_effect || cancel_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points < cancel_mdata.points ) {
            rating = m_bad;
        } else if( mdata.points > cancel_mdata.points ) {
            rating = m_good;
        } else {
            rating = m_neutral;
        }
        // If this new mutation cancels a base trait, remove it and add the mutation at the same time
        if( mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your innate %1$s trait turns into %2$s!" ),
                                      _( "<npcname>'s innate %1$s trait turns into %2$s!" ),
                                      lost_name, gained_name );
        } else {
            ch.add_msg_player_or_npc( rating,
                                      _( "You lose your innate %1$s trait!" ),
                                      _( "<npcname> loses their innate %1$s trait!" ),
                                      lost_name );
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), cancel_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), cancel_mdata.id );
        }
        ch.unset_mutation( i );
        mutation_replaced = true;
    }
    if( !mutation_replaced ) {
        if( mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points > 0 ) {
            rating = m_good;
        } else if( mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Only print a message on visible mutations
        if( mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
            do_interrupt = true;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::gains_mutation>( ch.getID(), mdata.id );
        }
    }
}

} // namespace

bool Character::mutate_towards( const trait_id &mut, const mutation_category_id &mut_cat,
                                const mutation_variant *chosen_var, const bool use_vitamins, bool removed_base_trait )
{
    if( ccb::domains::character::has_child_flag( *this,  mut ) ) {
        ccb::domains::character::remove_child_flag( *this,  mut );
        return true;
    }
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: %s attempting to mutate %s, removed_base_trait %s", identity_.name,
                   mut.c_str(), removed_base_trait ? "true" : "false" );
    const mutation_branch &mdata = mut.obj();
    // character has...
    bool c_has_both_prereqs = false;
    bool c_has_prereq1 = false;
    bool c_has_prereq2 = false;
    std::vector<trait_id> canceltrait;
    std::vector<trait_id> prereqs1 = mdata.prereqs;
    std::vector<trait_id> prereqs2 = mdata.prereqs2;
    // mutation has...
    bool mut_has_prereq1 = !mdata.prereqs.empty();
    bool mut_has_prereq2 = !mdata.prereqs2.empty();

    const mutation_category_trait category = mutation_category_trait::get_category( mut_cat );

    const mutate_step_result prune_res = prune_canceled_mutations_for_target(
            *this, mut, mdata, category, canceltrait, removed_base_trait );
    if( prune_res != mutate_step_result::proceed ) {
        return prune_res == mutate_step_result::stop_true;
    }

    for( size_t i = 0; ( !c_has_prereq1 ) && i < prereqs1.size(); i++ ) {
        if( has_permanent_trait( prereqs1[i] ) ) {
            c_has_prereq1 = true;
        }
    }

    for( size_t i = 0; ( !c_has_prereq2 ) && i < prereqs2.size(); i++ ) {
        if( has_permanent_trait( prereqs2[i] ) ) {
            c_has_prereq2 = true;
        }
    }

    if( c_has_prereq1 && c_has_prereq2 ) {
        c_has_both_prereqs = true;
    }

    // Only mutate in-category prerequisites
    if( mut_cat != mutation_category_ANY ) {
        auto is_not_in_mut_cat = [&mut_cat]( const trait_id & p ) {
            return !mutation_is_in_category( p, mut_cat );
        };
        prereqs1.erase( std::remove_if( prereqs1.begin(), prereqs1.end(), is_not_in_mut_cat ),
                        prereqs1.end() );
        prereqs2.erase( std::remove_if( prereqs2.begin(), prereqs2.end(), is_not_in_mut_cat ),
                        prereqs2.end() );
    }

    // Mutation consistency check should prevent this from ever happening, but raise an error
    // if it somehow does, because otherwise nobody will ever notice
    if( ( mut_has_prereq1 && !c_has_prereq1 && prereqs1.empty() ) ||
        ( mut_has_prereq2 && !c_has_prereq2 && prereqs2.empty() ) ) {
        debugmsg( "Failed to mutate towards %s because a prerequisite is needed but none are available in category %s",
                  mdata.id.c_str(), mut_cat.c_str() );
        return false;
    }

    if( !c_has_both_prereqs && ( !prereqs1.empty() || !prereqs2.empty() ) ) {
        if( !c_has_prereq1 && !prereqs1.empty() ) {
            return mutate_towards( prereqs1, mut_cat, 2, use_vitamins, removed_base_trait );
        } else if( !c_has_prereq2 && !prereqs2.empty() ) {
            return mutate_towards( prereqs2, mut_cat, 2, use_vitamins, removed_base_trait );
        }
    }

    const mutate_step_result gate_res = check_mutation_bionic_and_threshold_gates(
                                            *this, mut, mdata, mut_cat, category, use_vitamins, removed_base_trait );
    if( gate_res != mutate_step_result::proceed ) {
        return gate_res == mutate_step_result::stop_true;
    }

    // Check if one of the prerequisites that we have TURNS INTO this one
    const trait_id replacing = find_replaced_prereq_mutation( *this, mut, mdata.prereqs );
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: trait %s of prereqs_1 chosen as a replacement candidate", replacing.c_str() );

    // Loop through again for prereqs2
    const trait_id replacing2 = find_replaced_prereq_mutation( *this, mut, mdata.prereqs2 );
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: trait %s of prereqs_2 chosen as a replacement candidate", replacing2.c_str() );

    bool mutation_replaced = false;
    bool do_interrupt = true;

    if( chosen_var == nullptr ) {
        chosen_var = mut->pick_variant();
    }
    const std::string &variant_id = chosen_var != nullptr ? chosen_var->id : "";
    const std::string gained_name = mdata.name( variant_id );

    apply_mutation_prereq_replacements( *this, mdata, replacing, replacing2, gained_name,
                                        do_interrupt, mutation_replaced );
    apply_mutation_cancel_and_gain_messages( *this, mdata, canceltrait, gained_name,
            do_interrupt, mutation_replaced );

    // If the mutation is a dummy mutation, back out at the last minute
    if( !mdata.dummy ) {
        set_mutation( mut, chosen_var );
    }
    if( do_interrupt && world() != nullptr && world()->distractions().distraction_mutation &&
        this == &world()->player() ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *world(), distraction_type::mutation,
                _( "You mutate!" ) );
    }

    ccb::domains::character::calc_mutation_levels( *this );
    ccb::domains::character::drench_mut_calc( *this );
    return true;
}

bool Character::mutate_towards( const trait_id &mut, const mutation_variant *chosen_var )
{
    return mutate_towards( mut, mutation_category_ANY, chosen_var );
}
