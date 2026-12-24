#include "domains/character/mutation.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/map/pathfinding.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/char_health_ops.h"

static const efftype_id effect_mutation_internal_damage( "mutation_internal_damage" );
static const mutation_category_id mutation_category_ANY( "ANY" );
static const std::string trait_type_eye_color( "eye_color" );
static const std::string trait_type_facial_hair( "facial_hair" );
static const std::string trait_type_hair_style( "hair_style" );
static const std::string trait_type_skin_tone( "skin_tone" );

bool ccb::domains::character::has_conflicting_trait( const Character &char_self,
        const trait_id &flag )
{
    return ccb::domains::character::has_opposite_trait( char_self,  flag ) ||
           ccb::domains::character::has_lower_trait( char_self,  flag ) ||
           ccb::domains::character::has_replacement_trait( char_self,  flag ) ||
           ccb::domains::character::has_same_type_trait( char_self,  flag );
}

std::unordered_set<trait_id> ccb::domains::character::get_conflicting_traits(
    const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    return traits
           << ccb::domains::character::get_opposite_traits( char_self,  flag )
           << ccb::domains::character::get_lower_traits( char_self,  flag )
           << ccb::domains::character::get_replacement_traits( char_self,  flag )
           << ccb::domains::character::get_same_type_traits( char_self,  flag );
}

bool ccb::domains::character::has_lower_trait( const Character &char_self,  const trait_id &flag )
{
    return !ccb::domains::character::get_lower_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_lower_traits( const Character &char_self,
        const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->prereqs ) {
        if( ccb::domains::character::has_permanent_trait( char_self,  i ) ) {
            traits.insert( i );
        }
        traits = traits << ( ccb::domains::character::get_lower_traits( char_self,  i ) );
    }
    for( const trait_id &i : flag->prereqs2 ) {
        if( ccb::domains::character::has_permanent_trait( char_self,  i ) ) {
            traits.insert( i );
        }
        traits = traits << ( ccb::domains::character::get_lower_traits( char_self,  i ) );
    }
    return traits;
}

bool ccb::domains::character::has_replacement_trait( const Character &char_self,
        const trait_id &flag )
{
    return !ccb::domains::character::get_replacement_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_replacement_traits(
    const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->replacements ) {
        if( ccb::domains::character::has_permanent_trait( char_self,  i ) ) {
            traits.insert( i );
        } else {
            traits = traits << ( ccb::domains::character::get_replacement_traits( char_self,  i ) );
        }
    }
    return traits;
}

bool ccb::domains::character::has_addition_trait( const Character &char_self,
        const trait_id &flag )
{
    return !ccb::domains::character::get_addition_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_addition_traits(
    const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->additions ) {
        if( ccb::domains::character::has_permanent_trait( char_self,  i ) ) {
            traits.insert( i );
        } else {
            traits = traits << ( ccb::domains::character::get_addition_traits( char_self,  i ) );
        }
    }
    return traits;
}

bool ccb::domains::character::has_same_type_trait( const Character &char_self,
        const trait_id &flag )
{
    return !ccb::domains::character::get_same_type_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_same_type_traits(
    const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( auto &i : get_mutations_in_types( flag->types ) ) {
        if( ccb::domains::character::has_permanent_trait( char_self,  i ) && flag != i ) {
            traits.insert( i );
        }
    }
    return traits;
}

bool Character::purifiable( const trait_id &flag ) const
{
    if( body_state_.my_intrinsic_mutations.count( flag ) > 0 ) {
        return false;
    }
    // If we haven't set the trait unpurifiable in gametime check its definition
    return flag->purifiable;
}

/// Returns a randomly selected dream
std::string ccb::domains::character::get_category_dream( const Character &char_self,
        const mutation_category_id &cat,
        int strength )
{
    std::vector<dream> valid_dreams;
    //Pull the list of dreams
    for( dream &i : dreams ) {
        //Pick only the ones matching our desired category and strength
        if( ( i.category == cat ) && ( i.strength == strength ) ) {
            // Put the valid ones into our list
            valid_dreams.push_back( i );
        }
    }
    if( valid_dreams.empty() ) {
        return "";
    }
    const dream &selected_dream = random_entry( char_self.world(),  valid_dreams );
    return random_entry( char_self.world(),  selected_dream.messages() );
}

namespace
{

trait_id find_shrink_prereq( const trait_id &mut, const std::vector<trait_id> &originals )
{
    trait_id replacing = trait_id::NULL_ID();
    for( size_t i = 0; !replacing && i < originals.size(); i++ ) {
        trait_id pre = originals[i];
        const mutation_branch &p = pre.obj();
        for( size_t j = 0; !replacing && j < p.replacements.size(); j++ ) {
            if( p.replacements[j] == mut ) {
                replacing = pre;
            }
        }
    }
    return replacing;
}

trait_id find_revert_base_trait( const Character &char_self, const trait_id &mut,
                                 const trait_id &exclude )
{
    trait_id replacing = trait_id::NULL_ID();
    //Check each mutation until we reach the end or find a trait to revert to
    for( const mutation_branch &iter : mutation_branch::get_all() ) {
        //See if it's in our list of base traits but not active
        if( char_self.has_base_trait( iter.id ) &&
            !ccb::domains::character::has_permanent_trait( char_self,  iter.id ) ) {
            //See if that base trait cancels the mutation we are using
            std::vector<trait_id> traitcheck = iter.cancels;
            for( size_t j = 0; !replacing && j < traitcheck.size(); j++ ) {
                if( traitcheck[j] == mut && ( exclude.is_null() || iter.id != exclude ) ) {
                    replacing = ( iter.id );
                }
            }
        }
        if( replacing ) {
            break;
        }
    }
    return replacing;
}

void apply_removed_mutation_replacement(
    Character &char_self, const mutation_branch &mdata, const trait_id &replacing,
    const std::string &lost_name, bool &silent, bool &mutation_replaced )
{
    const mutation_variant *chosen_var = replacing->pick_variant();
    const std::string &variant_id = chosen_var != nullptr ? chosen_var->id : "";

    const mutation_branch &replace_mdata = replacing.obj();
    const std::string replace_name = replace_mdata.name( variant_id );
    // Don't print a message if both are invisible
    if( !mdata.player_display && !replace_mdata.player_display ) {
        silent = true;
    }
    game_message_type rating;
    if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
        rating = m_mixed;
    } else if( replace_mdata.points - mdata.points > 0 ) {
        rating = m_good;
    } else if( mdata.points - replace_mdata.points > 0 ) {
        rating = m_bad;
    } else {
        rating = m_neutral;
    }
    if( !silent ) {
        // Both visible
        if( mdata.player_display && replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                             _( "Your %1$s mutation turns into %2$s!" ),
                                             _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                             lost_name, replace_name );
        }
        // Old trait invisible, new visible
        if( !mdata.player_display && replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                             _( "You gain a mutation called %s!" ),
                                             _( "<npcname> gains a mutation called %s!" ),
                                             replace_name );
        }
        // Old trait visible, new invisible
        if( mdata.player_display && !replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                             _( "You lose your %s mutation." ),
                                             _( "<npcname> loses their %s mutation." ),
                                             lost_name );
        }
    }
    char_self.set_mutation( replacing, chosen_var );
    mutation_replaced = true;
}

} // namespace

void ccb::domains::character::remove_mutation( Character &char_self,  const trait_id &mut,
        bool silent )
{
    add_msg_debug( debugmode::DF_MUTATION, "remove_mutation: removing trait %s", mut.c_str() );
    const mutation_branch &mdata = mut.obj();
    // Check if there's a prerequisite we should shrink back into
    trait_id replacing = find_shrink_prereq( mut, mdata.prereqs );
    trait_id replacing2 = find_shrink_prereq( mut, mdata.prereqs2 );

    // See if this mutation is canceled by a base trait
    //Only if there's no prerequisite to shrink to, thus we're at the bottom of the trait line
    if( !replacing ) {
        replacing = find_revert_base_trait( char_self, mut, trait_id::NULL_ID() );
    }

    // Duplicated for prereq2
    if( !replacing2 ) {
        replacing2 = find_revert_base_trait( char_self, mut, replacing );
    }

    // make sure we don't toggle a mutation or trait twice, or it will cancel itself out.
    if( replacing == replacing2 ) {
        replacing2 = trait_id::NULL_ID();
    }

    // This should revert back to a removed base trait rather than simply removing the mutation
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), mut );
    }
    char_self.unset_mutation( mut );

    bool mutation_replaced = false;
    const std::string lost_name = char_self.mutation_name( mut );

    if( replacing ) {
        apply_removed_mutation_replacement( char_self, mdata, replacing, lost_name, silent,
                                            mutation_replaced );
    }
    if( replacing2 ) {
        apply_removed_mutation_replacement( char_self, mdata, replacing2, lost_name, silent,
                                            mutation_replaced );
    }
    if( !mutation_replaced ) {
        if( !mdata.player_display ) {
            silent = true;
        }
        game_message_type rating;
        if( mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points > 0 ) {
            rating = m_bad;
        } else if( mdata.points < 0 ) {
            rating = m_good;
        } else {
            rating = m_neutral;
        }
        if( !silent ) {
            char_self.add_msg_player_or_npc( rating,
                                             _( "You lose your %s mutation." ),
                                             _( "<npcname> loses their %s mutation." ),
                                             lost_name );
        }
    }
    if( !silent && char_self.world() != nullptr &&
        char_self.world()->distractions().distraction_mutation &&
        &char_self == &char_self.world()->player() ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *char_self.world(),
                distraction_type::mutation, _( "You mutate!" ) );
    }

    ccb::domains::character::calc_mutation_levels( char_self );
    ccb::domains::character::drench_mut_calc( char_self );
}

bool ccb::domains::character::has_child_flag( const Character &char_self,  const trait_id &flag )
{
    for( const trait_id &elem : flag->replacements ) {
        const trait_id &tmp = elem;
        if( ccb::domains::character::has_permanent_trait( char_self,  tmp ) ||
            ccb::domains::character::has_child_flag( char_self,  tmp ) ) {
            return true;
        }
    }
    return false;
}

void ccb::domains::character::remove_child_flag( Character &char_self,  const trait_id &flag )
{
    for( const auto &elem : flag->replacements ) {
        const trait_id &tmp = elem;
        if( ccb::domains::character::has_permanent_trait( char_self,  tmp ) ) {
            ccb::domains::character::remove_mutation( char_self,  tmp );
            return;
        } else if( ccb::domains::character::has_child_flag( char_self,  tmp ) ) {
            ccb::domains::character::remove_child_flag( char_self,  tmp );
            return;
        }
    }
}

void ccb::domains::character::try_crossing_threshold( Character &char_self,
        const mutation_category_id &mutation_category )
{
    if( ccb::domains::character::can_cross_threshold( char_self,  mutation_category ) ) {
        int breach_power = char_self.body_state().mutation_category_level[mutation_category];
        if( breach_power >= 100 || ccb::sim::random::ratio( char_self.world(),  breach_power, 100 ) ) {
            ccb::domains::character::cross_threshold( char_self,  mutation_category );
        }
    }
}

bool ccb::domains::character::can_cross_threshold( Character &char_self,
        const mutation_category_id &mutation_category )
{
    // Threshold-check.  You only get to cross once!
    if( char_self.crossed_threshold() ) {
        add_msg_debug( debugmode::DF_MUTATION, "can_cross_threshold failed: already post-threshold" );
        return false;
    }

    if( mutation_category == mutation_category_ANY ) {
        add_msg_debug( debugmode::DF_MUTATION,
                       "can_cross_threshold failed: cannot cross threshold of the ANY category" );
        return false;
    }

    const mutation_category_trait &m_category = mutation_category_trait::get_category(
                mutation_category );

    // If there is no threshold for this category, don't check it
    const trait_id &mutation_thresh = m_category.threshold_mut;
    if( mutation_thresh.is_empty() ) {
        add_msg_debug( debugmode::DF_MUTATION,
                       "can_cross_threshold failed: category %s has no threshold defined", m_category.id.c_str() );
        return false;
    }

    // Threshold-breaching
    int breach_power = char_self.body_state().mutation_category_level[mutation_category];
    add_msg_debug( debugmode::DF_MUTATION, "test_crossing_treshold: breach power %d", breach_power );
    // You're required to have hit third-stage dreams first.
    if( breach_power >= 30 &&
        char_self.vitamin_get( m_category.vitamin ) >= mutation_thresh.obj().vitamin_cost ) {
        return true;
    }
    return false;
}

void ccb::domains::character::cross_threshold( Character &char_self,
        const mutation_category_id &mutation_category )
{
    if( !ccb::domains::character::can_cross_threshold( char_self,  mutation_category ) ) {
        return;
    }
    const mutation_category_trait &m_category = mutation_category_trait::get_category(
                mutation_category );
    const trait_id &mutation_thresh = m_category.threshold_mut;

    const mutation_branch &thrdata = mutation_thresh.obj();
    char_self.vitamin_mod( m_category.vitamin, -thrdata.vitamin_cost );
    char_self.add_msg_if_player( m_good,
                                 _( "Something strains mightily for a moment… and then… you're… FREE!" ) );
    // Thresholds can cancel unpurifiable traits
    for( const trait_id &canceled : thrdata.cancels ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), canceled );
        }
        char_self.unset_mutation( canceled );
    }
    char_self.set_mutation( mutation_thresh );
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send<event_type::crosses_mutation_threshold>( char_self.getID(),
                m_category.id );
    }
}

static void fail_mutation_wounds( Character &guy, const bionic_id &bio, bool catastrophic )
{
    std::map<bodypart_str_id, int> main_bps;
    for( const std::pair<const bodypart_str_id, size_t> &bp : bio->occupied_bodyparts ) {
        main_bps.emplace( bp.first->main_part, 1 ).first->second += 1;
    }
    for( const std::pair<const bodypart_str_id, int> bp : main_bps ) {
        int intensity = catastrophic ? 3 : bp.second > 1 ? 2 : 1;
        guy.add_effect( effect_mutation_internal_damage, intensity * 7 * 1_hours, bp.first.id(), false,
                        intensity );
        if( catastrophic ) {
            guy.apply_damage( nullptr, bp.first.id(), ccb::sim::random::range( guy.world(),  12, 36 ) );
        }
    }
}

bool ccb::domains::character::handle_bio_mut_conflict( Character &char_self,  const bionic_id &bio,
        const trait_id &mut )
{
    int bio_slots = 0;
    std::set<bodypart_str_id> bio_parts;
    for( const std::pair<const bodypart_str_id, size_t> &bp : bio->occupied_bodyparts ) {
        bio_slots += bp.second;
        bio_parts.emplace( bp.first->main_part );
    }
    // Occupying more body parts decreases chance of destruction (less invasive overall)
    // Occupying more slots increases chance of desctruction (more invasive)
    // More mutation points increase chance of destruction (more invasive mutation)
    // because there must be more slots than parts, decrease slots with sqrt
    int deviation = bio_parts.size() + std::abs( mut->points ) - std::sqrt( bio_slots );
    if( deviation < 2 ) {
        deviation = 2;
    }
    add_msg_debug( debugmode::DF_MUTATION,
                   "Chance of %s to destroy %s: (dev: %d = %d - %g + %d) %.1f%%",
                   mut->name(), bio->name, deviation, bio_parts.size(), std::sqrt( bio_slots ),
                   std::abs( mut->points ), normal_roll_chance( 0, deviation, 2 ) * 100.0 );
    if( normal_roll( char_self.world(),  0, deviation ) > 2 ) {
        std::optional<bionic *> ret = char_self.find_bionic_by_type( bio );
        if( !ret ) {
            debugmsg( "Mutation conflicts with bionic (%s) that is not installed?", bio.str() );
            return false;
        }
        char_self.remove_bionic( *( *ret ) );
        // massive wounds
        fail_mutation_wounds( char_self, bio, true );
        ccb::sim::messages::push( char_self.world(),  m_bad,
                                  _( "The changes in your body destroy your %s." ), bio->name );
        return true;
    }
    ccb::sim::messages::push( char_self.world(),  m_bad,
                              _( "Your body strains against your %s and it hurts!" ), bio->name );
    add_msg_debug( debugmode::DF_MUTATION, "Tried to mutate %s but blocked by %s.",
                   mut->name(), bio->name );
    fail_mutation_wounds( char_self, bio, false );
    return false;
}

bool are_conflicting_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return are_opposite_traits( trait_a, trait_b ) || b_is_lower_trait_of_a( trait_a, trait_b )
           || b_is_higher_trait_of_a( trait_a, trait_b ) || are_same_type_traits( trait_a, trait_b );
}

bool are_opposite_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->cancels, trait_b );
}

bool b_is_lower_trait_of_a( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->prereqs, trait_b );
}

bool b_is_higher_trait_of_a( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->replacements, trait_b );
}

bool are_same_type_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( get_mutations_in_types( trait_a->types ), trait_b );
}

bool contains_trait( std::vector<string_id<mutation_branch>> traits, const trait_id &trait )
{
    return std::find( traits.begin(), traits.end(), trait ) != traits.end();
}

void ccb::domains::character::give_all_mutations( Character &char_self,
        const mutation_category_trait &category,
        const bool include_postthresh )
{
    const std::vector<trait_id> category_mutations = mutations_category[category.id];

    // Add the threshold mutation first
    if( include_postthresh && !category.threshold_mut.is_empty() ) {
        char_self.set_mutation( category.threshold_mut );
    }

    // Store current vitamin level, we fake it high to make sure we have enough, restore later
    int v_store = char_self.vitamin_get( category.vitamin );

    for( const trait_id &mut : category_mutations ) {
        const mutation_branch &mut_data = *mut;
        if( !mut_data.threshold ) {
            ccb::domains::character::vitamin_set( char_self,  category.vitamin, INT_MAX );

            // Try up to 10 times to mutate towards this trait
            int mutation_attempts = 10;
            while( mutation_attempts > 0 &&
                   ccb::domains::character::mutation_ok( char_self,  mut, true, true, true ) ) {
                char_self.mutate_towards( mut, category.id );
                --mutation_attempts;
            }
        }
    }
    ccb::domains::character::vitamin_set( char_self,  category.vitamin, v_store );
}

void ccb::domains::character::unset_all_mutations( Character &char_self )
{
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), mut );
        }
        char_self.unset_mutation( mut );
    }
}

std::string Character::mutation_name( const trait_id &mut ) const
{
    auto it = body_state_.cached_mutations.find( mut );
    if( it != body_state_.cached_mutations.end() && it->second.variant != nullptr ) {
        return mut->name( it->second.variant->id );
    }

    return mut->name();
}

std::string Character::mutation_desc( const trait_id &mut ) const
{
    std::string description;
    auto it = body_state_.cached_mutations.find( mut );
    if( it != body_state_.cached_mutations.end() && it->second.variant != nullptr ) {
        description = mut->desc( it->second.variant->id );
    } else {
        description = mut->desc();
    }

    parse_tags( description, *this, *this );

    return description;
}

void ccb::domains::character::customize_appearance( Character &char_self,
        customize_appearance_choice choice )
{
    std::string prompt_text;
    trait_id current_trait;
    std::vector<ccb::protocol::ChoiceOption> menu_opts;

    auto make_entries = [&char_self, &menu_opts,
                &current_trait]( const std::vector<trait_id> &traits ) {
        menu_opts.reserve( traits.size() );
        for( const trait_id &trait : traits ) {
            bool char_has_trait = false;
            if( char_self.has_trait( trait ) ) {
                current_trait = trait;
                char_has_trait = true;
            }

            const std::string has_it = char_has_trait ? " *" : "";

            menu_opts.push_back( {
                trait.str(),
                trait->variants.empty() ? char_self.mutation_name( trait ) + has_it : trait->name() + has_it,
                true
            } );
        }
    };

    std::vector<trait_id> traits;
    std::string end_message;
    switch( choice ) {
        case customize_appearance_choice::EYES:
            prompt_text = _( "Choose a new eye color" );
            traits = get_mutations_in_type( trait_type_eye_color );
            end_message = _( "Maybe things will be better by seeing it with new eyes." );
            break;
        case customize_appearance_choice::HAIR:
            prompt_text = _( "Choose a new hairstyle" );
            traits = get_mutations_in_type( trait_type_hair_style );
            end_message = _( "A change in hairstyle will freshen up the mood." );
            break;
        case customize_appearance_choice::HAIR_F:
            prompt_text = _( "Choose a new facial hair style" );
            traits = get_mutations_in_type( trait_type_facial_hair );
            end_message = _( "Surviving the end with style." );
            break;
        case customize_appearance_choice::SKIN:
            prompt_text = _( "Choose a new skin color" );
            traits = get_mutations_in_type( trait_type_skin_tone );
            end_message = _( "Life in the Cataclysm seems to have changed you." );
            break;
    }

    traits.erase(
    std::remove_if( traits.begin(), traits.end(), []( const trait_id & traitid ) {
        return !traitid->vanity;
    } ), traits.end() );

    if( traits.empty() ) {
        ccb::sim::messages::push( char_self.world(), m_info, "%s", _( "No traits found." ) );
        return;
    }

    make_entries( traits );

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "mutation::customize_appearance_pick", prompt_text,
                    std::move( menu_opts ), true ) );
    if( ans != nullptr && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < traits.size() ) {
        const trait_id &trait_selected = traits[*ans->selected_index];
        const mutation_variant *variant = nullptr;
        if( !trait_selected->variants.empty() ) {
            variant = trait_selected->pick_variant_menu( char_self.world() );
            if( variant == nullptr ) {
                return;
            }
        }
        if( ccb::domains::character::has_permanent_trait( char_self,  current_trait ) ) {
            ccb::domains::character::remove_mutation( char_self,  current_trait );
        }
        char_self.set_mutation( trait_selected, variant );
        if( ccb::sim::random::chance( char_self.world(),  3 ) ) {
            ccb::sim::messages::push( char_self.world(),  m_neutral, "%s", end_message );
        }
    }
}

std::string ccb::domains::character::visible_mutations( const Character &char_self,
        const int visibility_cap )
{
    const std::vector<trait_id> &my_muts = ccb::domains::character::get_functioning_mutations(
            char_self );
    return enumerate_as_string( my_muts.begin(), my_muts.end(),
    [&char_self, visibility_cap ]( const trait_id & pr ) -> std::string {
        const mutation_branch &mut_branch = pr.obj();
        // Finally some use for visibility trait of mutations
        if( mut_branch.visibility > 0 && mut_branch.visibility >= visibility_cap )
        {
            return colorize( char_self.mutation_name( pr ), mut_branch.get_display_color() );
        }

        return std::string();
    } );
}
