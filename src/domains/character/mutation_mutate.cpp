#include "domains/character/mutation.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdlib>

#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/map/pathfinding.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const mutation_category_id mutation_category_ANY( "ANY" );
static const trait_id trait_CHAOTIC( "CHAOTIC" );
static const trait_id trait_CHAOTIC_BAD( "CHAOTIC_BAD" );

bool ccb::domains::character::mutation_ok( const Character &char_self,  const trait_id &mutation,
        bool allow_good, bool allow_bad,
        bool allow_neutral,
        const vitamin_id &mut_vit )
{
    if( mut_vit != vitamin_id::NULL_ID() &&
        char_self.vitamin_get( mut_vit ) < mutation->vitamin_cost ) {
        // We don't have the required mutagen vitamins
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ) failed: not enough vitamins",
                       mutation.c_str() );
        return false;
    }
    return ccb::domains::character::mutation_ok( char_self,  mutation, allow_good, allow_bad,
            allow_neutral );
}

bool ccb::domains::character::mutation_ok( const Character &char_self,  const trait_id &mutation,
        bool allow_good, bool allow_bad,
        bool allow_neutral )
{
    if( !ccb::domains::character::is_category_allowed( char_self,  mutation->category ) ) {
        return false;
    }
    if( mutation_branch::trait_is_blacklisted( mutation ) ) {
        return false;
    }
    if( ccb::domains::character::has_permanent_trait( char_self,  mutation ) ||
        ccb::domains::character::has_child_flag( char_self,  mutation ) ) {
        // We already have this mutation or something that replaces it.
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, trait or child already present",
                       mutation.c_str() );
        return false;
    }

    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( mid == mutation ) {
                add_msg_debug( debugmode::DF_MUTATION,
                               "mutation_ok( %s ): failed, bionic conflict (canceled mutation on %s)", mutation.c_str(),
                               bid.c_str() );
                return false;
            }
        }
    }

    const mutation_branch &mdata = mutation.obj();
    if( !allow_good && mdata.points > 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): good mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    if( !allow_bad && mdata.points < 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, bad mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    if( !allow_neutral && mdata.points == 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, neutral mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    return true;
}

bool ccb::domains::character::roll_bad_mutation( const Character &char_self,
        const mutation_category_id &categ )
{
    // We will never have worse odds than this no matter our instability
    float MAX_BAD_CHANCE = 0.67;
    // or, if we have Robust, cap it lower.

    bool ret = false;

    // The following values are, respectively, the total number of non-bad traits in a category and
    int muts_max = ccb::domains::character::get_total_in_category( char_self,  categ,
                   mut_count_type::POSITIVE );
    // how many good mutations we have in total. Mutations which don't belong to the tree we're mutating towards count double for this value. Starting traits don't count at all.
    int insta_actual = ccb::domains::character::get_instability_per_category( char_self,  categ );

    if( insta_actual == 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "No mutations yet, no bad mutations allowed" );
        return ret;
    } else {
        // When we have a total instability score equal to the number of non-bad mutations in the tree, our odds of good/bad are 50/50.
        float chance = 0.5 * static_cast<float>( insta_actual ) / static_cast<float>( muts_max );
        chance = std::min( chance, MAX_BAD_CHANCE );
        ret = rng_float( char_self.world(),  0, 1 ) < chance;
        add_msg_debug( debugmode::DF_MUTATION,
                       "%s is the instability category chosen, which has %d total good traits.  Adjusted instability score for the category is %d, giving a chance of bad mut of %.3f.",
                       categ.c_str(), muts_max, insta_actual, chance );
        return ret;
    }
}

namespace
{

void collect_category_mutation_candidates( const Character &ch, const mutation_category_id &cat,
        const vitamin_id &mut_vit, const bool allow_good, const bool allow_bad,
        const bool allow_neutral, std::vector<trait_id> &valid, std::vector<trait_id> &dummies,
        std::vector<trait_id> &upgrades )
{
    // For each mutation in category...
    for( const trait_id &traits_iter : mutations_category[cat] ) {
        const trait_id &base_mutation = traits_iter;
        const mutation_branch &base_mdata = traits_iter.obj();

        // ...those we don't have are valid.
        if( base_mdata.valid && ccb::domains::character::is_category_allowed( ch, base_mdata.category ) &&
            !ccb::domains::character::has_permanent_trait( ch,  base_mutation ) && !base_mdata.dummy ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s added to valid trait list",
                           base_mdata.id.c_str() );
            valid.push_back( base_mdata.id );
        }

        // ...dummy traits are cached.
        if( base_mdata.dummy && ccb::domains::character::is_category_allowed( ch, base_mdata.category ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s added to dummy trait list",
                           base_mdata.id.c_str() );
            dummies.push_back( base_mdata.id );
        }

        // ...for those that we have...
        if( ccb::domains::character::has_permanent_trait( ch,  base_mutation ) ) {
            // ...consider the mutations that replace it.
            for( const trait_id &mutation : base_mdata.replacements ) {
                if( mutation->valid &&
                    ccb::domains::character::mutation_ok( ch, mutation, allow_good, allow_bad, allow_neutral,
                            mut_vit ) &&
                    mutation_is_in_category( mutation, cat ) ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate: trait %s found, replacement trait %s pushed to upgrades list", base_mutation.c_str(),
                                   mutation.c_str() );
                    upgrades.push_back( mutation );
                }
            }

            // ...consider the mutations that add to it.
            for( const trait_id &mutation : base_mdata.additions ) {
                if( mutation->valid &&
                    ccb::domains::character::mutation_ok( ch, mutation, allow_good, allow_bad, allow_neutral,
                            mut_vit ) &&
                    mutation_is_in_category( mutation, cat ) ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate: trait %s found, addition trait %s pushed to upgrades list",
                                   base_mutation.c_str(), mutation.c_str() );
                    upgrades.push_back( mutation );
                }
            }
        }
    }

    // Remove anything we already have, that we have a child of, that
    // goes against our intention of a good/bad mutation, or that we lack resources for
    for( size_t i = 0; i < valid.size(); i++ ) {
        if( ( !ccb::domains::character::mutation_ok( ch, valid[i], allow_good, allow_bad, allow_neutral,
                mut_vit ) ) ||
            ( !valid[i]->valid ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s removed from valid trait list",
                           ( valid.begin() + i )->c_str() );
            valid.erase( valid.begin() + i );
            i--;
        }
    }
}

bool try_mutate_upgrades_or_dummies( Character &ch, const mutation_category_id &cat,
                                     const bool use_vitamins, const bool select_mutation,
                                     const std::vector<trait_id> &valid,
                                     const std::vector<trait_id> &upgrades,
                                     std::vector<trait_id> &dummies )
{
    // Mutation selector
    if( select_mutation ) {
        // Aggregate all prospective traits
        std::vector<trait_id> prospective_traits;
        prospective_traits.insert( prospective_traits.end(), upgrades.begin(), upgrades.end() );
        prospective_traits.insert( prospective_traits.end(), valid.begin(), valid.end() );
        for( trait_id dummy_trait : dummies ) {
            // Only dummy traits with conflicts are considered
            if( ccb::domains::character::has_conflicting_trait( ch, dummy_trait ) ) {
                prospective_traits.push_back( dummy_trait );
            }
        }
        if( ccb::domains::character::mutation_selector( ch, prospective_traits, cat, use_vitamins ) ) {
            // Stop if mutation properly handled by mutation selector
            return true;
        }
    }

    // Prioritize upgrading existing mutations
    if( ccb::sim::random::chance( ch.world(),  2 ) ) {
        if( !upgrades.empty() ) {
            // (upgrade count) chances to pick an upgrade, 4 chances to pick something else.
            size_t roll = ccb::sim::random::range( ch.world(),  0, upgrades.size() + 4 );
            if( roll < upgrades.size() ) {
                // We got a valid upgrade index, so use it and return.
                add_msg_debug( debugmode::DF_MUTATION, "mutate: upgrade roll succeeded" );
                ch.mutate_towards( upgrades[roll], cat, nullptr, use_vitamins );
                return true;
            }
        }
    }

    // Attempt to mutate towards any dummy traits
    // We shuffle the list here, and try to find the first dummy trait that would be blocked by existing mutations
    // If we find one, we mutate towards it and stop there
    if( !dummies.empty() ) {
        std::shuffle( dummies.begin(), dummies.end(), ccb::sim::random::engine( ch.world() ) );
        for( trait_id &tid : dummies ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: tried mutating dummy traits" );
            if( ccb::domains::character::has_conflicting_trait( ch, tid ) &&
                ch.mutate_towards( tid, cat, nullptr, use_vitamins ) ) {
                ch.add_msg_if_player( m_mixed, mutation_category_trait::get_category( cat ).mutagen_message() );
                return true;
            }
        }
    }

    return false;
}

void apply_threshold_substitute_chaos( Character &ch )
{
    int sub_count = ccb::domains::character::count_threshold_substitute_traits( ch );
    if( sub_count > 2 ) {
        int chance = sub_count - 2;
        if( !ch.has_trait( trait_CHAOTIC ) && !ch.has_trait( trait_CHAOTIC_BAD ) ) {
            if( ccb::sim::random::range( ch.world(),  1, 100 ) <= chance ) {
                ch.mutate_towards( trait_CHAOTIC );
                ch.add_msg_if_player( m_bad, _( "You will mutate uncontrollably from now on!" ) );
            } else if( ch.has_trait( trait_CHAOTIC ) && !ch.has_trait( trait_CHAOTIC_BAD ) ) {
                if( ccb::sim::random::range( ch.world(),  1, 100 ) <= chance ) {
                    ch.mutate_towards( trait_CHAOTIC_BAD );
                    ch.add_msg_if_player( m_bad, _( "Your genetics have become irreparably damaged!" ) );
                }
            }
        }
    }
}

bool pick_fallback_mutation_category( Character &ch,
                                      weighted_int_list<mutation_category_id> &cat_list,
                                      bool &try_opposite, bool &allow_good, bool &allow_bad,
                                      mutation_category_id &cat )
{
    if( try_opposite && cat_list.get_weight() == 0 ) {
        // Rebuild cat_list to try opposite in case good or bad mutation candidates are exhausted.
        try_opposite = false;
        allow_good = !allow_good;
        allow_bad = !allow_bad;
        cat_list = ccb::domains::character::get_vitamin_weighted_categories( ch );
    }
    if( cat_list.get_weight() > 0 ) {
        // try to pick again
        cat = *cat_list.pick( ccb::sim::random::bits( ch.world() ) );
        add_msg_debug( debugmode::DF_MUTATION, "No valid traits in category found, new category %s",
                       cat.c_str() );
        cat_list.remove( cat );
        return true;
    }
    // every option we have vitamins for is invalid
    ch.add_msg_if_player( m_bad,
                          _( "Your body tries to mutate, but it lacks a primer to do so and only contorts for a moment." ) );
    return false;
}

} // namespace

void Character::mutate( const int &true_random_chance, bool use_vitamins )
{
    // Determine the highest mutation category
    mutation_category_id cat;
    weighted_int_list<mutation_category_id> cat_list =
        ccb::domains::character::get_vitamin_weighted_categories( *this );

    bool select_mutation = world() != nullptr && this == &world()->player() &&
                           ( options_manager::get_option<bool>( world()->options(), "SHOW_MUTATION_SELECTOR" ) ||
                             calculate_by_enchantment( 0, enchant_vals::mod::MUT_ADDITIONAL_OPTIONS ) >= 1 );
    const bool has_choice_session = ccb::sim::active_choice_session( world() ) != nullptr;
    const auto saved_rng = ccb::sim::random::engine( world() );

    bool allow_good = false;
    bool allow_bad = false;
    bool allow_neutral = true;
    bool try_opposite = true;

    if( select_mutation ) {
        // Mutation selector overrides good / bad mutation rolls
        allow_good = true;
        allow_bad = true;
        try_opposite = false;
    }

    add_msg_debug( debugmode::DF_MUTATION, "mutate: true_random_chance %d",
                   true_random_chance );

    if( true_random_chance > 0 && ccb::sim::random::chance( world(),  true_random_chance ) ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate: true_random roll succeeded",
                       true_random_chance );
        cat = mutation_category_ANY;
        allow_good = true; // because i'm WILD YEAH
        allow_bad = true;
        allow_neutral = true;
        try_opposite = false;
    } else if( cat_list.get_weight() > 0 ) {
        cat = *cat_list.pick( ccb::sim::random::bits( world() ) );
        cat_list.remove( cat );
        add_msg_debug( debugmode::DF_MUTATION, "Picked category %s", cat.c_str() );
        // Only decide if it's good or bad after we pick the category.
        if( ccb::domains::character::roll_bad_mutation( *this,  cat ) ) {
            // If we picked bad, mutation can be bad or neutral.
            allow_bad = true;
        } else {
            // Otherwise, can be good or neutral.
            allow_good = true;
        }
    } else {
        // This is fairly direct in explaining why it fails - hopefully it'll help folks to learn the system without needing to read docs
        add_msg_if_player( m_bad,
                           _( "Your body tries to mutate, but it lacks a primer to do so and only contorts for a moment." ) );
        return;
    }
    // Genetic Downwards Spiral has special logic that makes every possible mutation negative
    // Positive mutations can still be gained as prerequisites to a negative, but every targeted mutation will be a negative one
    if( has_trait( trait_CHAOTIC_BAD ) ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate: Genetic Downward Spiral found, all bad traits" );
        allow_good = false;
        allow_bad = true;
        allow_neutral = false;
        try_opposite = false;
    }

    std::vector<trait_id> valid; // Valid mutations
    std::vector<trait_id> dummies; // Dummy mutations

    do {
        // See if we should upgrade/extend an existing mutation...
        std::vector<trait_id> upgrades;

        // ... or remove one that is not in our highest category
        std::vector<trait_id> downgrades;

        const vitamin_id mut_vit = use_vitamins ? mutation_category_trait::get_category(
                                       cat ).vitamin : vitamin_id::NULL_ID();

        collect_category_mutation_candidates( *this, cat, mut_vit, allow_good, allow_bad, allow_neutral,
                                              valid, dummies, upgrades );

        if( try_mutate_upgrades_or_dummies( *this, cat, use_vitamins, select_mutation, valid, upgrades,
                                            dummies ) ) {
            if( select_mutation && has_choice_session &&
                ccb::sim::active_choice_session( world() )->has_pending_choice() ) {
                ccb::sim::random::engine( world() ) = saved_rng;
            }
            return;
        }

        if( valid.empty() ) {
            if( !pick_fallback_mutation_category( *this, cat_list, try_opposite, allow_good, allow_bad,
                                                  cat ) ) {
                return;
            }
        } else {
            if( mut_vit != vitamin_id::NULL_ID() &&
                vitamin_get( mut_vit ) >= mutation_category_trait::get_category( cat ).threshold_min ) {
                ccb::domains::character::try_crossing_threshold( *this,  cat );
            }
            if( mutate_towards( valid, cat, 2, use_vitamins ) ) {
                add_msg_if_player( m_mixed, mutation_category_trait::get_category( cat ).mutagen_message() );
                apply_threshold_substitute_chaos( *this );
                return;
            }
        }
    } while( valid.empty() );
}

void Character::mutate( )
{
    mutate( 1, false );
}

void ccb::domains::character::mutate_category( Character &char_self,
        const mutation_category_id &cat, const bool use_vitamins,
        const bool true_random )
{
    // Hacky ID comparison is better than separate hardcoded branch used before
    // TODO: Turn it into the null id
    if( cat == mutation_category_ANY ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate_category: random category" );
        char_self.mutate( 0, use_vitamins );
        return;
    }

    bool select_mutation = char_self.world() != nullptr &&
                           ( &char_self ) == &char_self.world()->player() &&
                           ( options_manager::get_option<bool>( char_self.world()->options(), "SHOW_MUTATION_SELECTOR" ) ||
                             char_self.calculate_by_enchantment( 0, enchant_vals::mod::MUT_ADDITIONAL_OPTIONS ) >= 1 );
    const bool has_choice_session = ccb::sim::active_choice_session( char_self.world() ) != nullptr;
    const auto saved_rng = ccb::sim::random::engine( char_self.world() );

    bool allow_good = false;
    bool allow_bad = false;
    bool allow_neutral = true;

    if( select_mutation || true_random ) {
        // Mutation selector and true_random overrides good / bad mutation rolls
        allow_good = true;
        allow_bad = true;
    } else if( ccb::domains::character::roll_bad_mutation( char_self,  cat ) ) {
        // If we picked bad, mutation can be bad or neutral
        allow_bad = true;
    } else {
        // Otherwise, can be good or neutral
        allow_good = true;
    }

    // Pull the category's list for valid mutations
    std::vector<trait_id> valid = mutations_category[cat];

    const vitamin_id mut_vit = use_vitamins ? mutation_category_trait::get_category(
                                   cat ).vitamin : vitamin_id::NULL_ID();

    // Remove anything we already have, that we have a child of, or that
    // goes against our intention of a good/bad mutation
    for( size_t i = 0; i < valid.size(); i++ ) {
        if( !ccb::domains::character::mutation_ok( char_self,  valid[i], allow_good, allow_bad,
                allow_neutral, mut_vit ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_category: trait %s excluded from valid trait list",
                           ( valid.begin() + i )->c_str() );
            valid.erase( valid.begin() + i );
            i--;
        }
    }

    add_msg_debug( debugmode::DF_MUTATION, "mutate_category: mutate_towards category %s", cat.c_str() );
    if( select_mutation &&
        ccb::domains::character::mutation_selector( char_self,  valid, cat, use_vitamins ) ) {
        if( has_choice_session &&
            ccb::sim::active_choice_session( char_self.world() )->has_pending_choice() ) {
            ccb::sim::random::engine( char_self.world() ) = saved_rng;
        }
        // Stop if mutation properly handled by mutation selector
        return;
    }
    char_self.mutate_towards( valid, cat, 2, use_vitamins );
}

void ccb::domains::character::mutate_category( Character &char_self,
        const mutation_category_id &cat )
{
    ccb::domains::character::mutate_category( char_self, cat,
            !mutation_category_trait::get_category( cat ).vitamin.is_null() );
}

namespace
{

std::vector<trait_id> filter_selectable_mutations(
    const Character &char_self, const std::vector<trait_id> &prospective_traits )
{
    // Only allow traits with fulfilled prerequisites
    std::vector<trait_id> traits;
    for( trait_id trait : prospective_traits ) {
        const mutation_branch &mdata = trait.obj();

        // Check prereq 1
        std::vector<trait_id> prereqs1 = mdata.prereqs;
        bool c_has_prereq1 = prereqs1.empty() ? true : false;
        for( size_t i = 0; !c_has_prereq1 && i < prereqs1.size(); i++ ) {
            if( ccb::domains::character::has_permanent_trait( char_self,  prereqs1[i] ) ) {
                c_has_prereq1 = true;
            }
        }
        if( !c_has_prereq1 ) {
            continue;
        }

        // Check prereq 2
        std::vector<trait_id> prereqs2 = mdata.prereqs2;
        bool c_has_prereq2 = prereqs2.empty() ? true : false;
        for( size_t i = 0; !c_has_prereq2 && i < prereqs2.size(); i++ ) {
            if( ccb::domains::character::has_permanent_trait( char_self,  prereqs2[i] ) ) {
                c_has_prereq2 = true;
            }
        }
        if( !c_has_prereq2 ) {
            continue;
        }

        // Check threshold requirement
        std::vector<trait_id> threshreq = mdata.threshreq;
        bool c_has_threshreq = threshreq.empty() ? true : false;
        for( size_t i = 0; !c_has_threshreq && i < threshreq.size(); i++ ) {
            if( ccb::domains::character::has_permanent_trait( char_self,  threshreq[i] ) ) {
                c_has_threshreq = true;
            }
            if( !mdata.strict_threshreq ) {
                for( const trait_id &subst : threshreq[i]->threshold_substitutes ) {
                    if( ccb::domains::character::has_permanent_trait( char_self,  subst ) ) {
                        c_has_threshreq = true;
                    }
                }
            }
        }
        if( !c_has_threshreq ) {
            continue;
        }

        // Check bionic conflicts
        for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
            if( bid->mutation_conflicts.count( trait ) != 0 ) {
                continue;
            }
        }

        // std::find function returns false on duplicate entry
        if( std::find( traits.begin(), traits.end(), trait ) == traits.end() ) {
            traits.push_back( trait );
        }
    }
    return traits;
}

std::vector<trait_id> select_additional_mutation_window(
    Character &char_self, const mutation_category_id &cat,
    const std::vector<trait_id> &traits, const int additional_options )
{
    size_t primary_index = 0;
    // Logic REQUIRES that traits are sorted by points
    size_t end_index = traits.size() - 1;
    size_t negative_edge = end_index;
    size_t positive_edge = 0;
    for( size_t index = end_index + 1; index -- > 0 ; ) {
        if( traits[index].obj().points >= 0 ) {
            break;
        } else {
            negative_edge = index;
        }
    }
    for( size_t index = 0; index <= end_index; index++ ) {
        if( traits[index].obj().points <= 0 ) {
            break;
        } else {
            positive_edge = index;
        }
    }

    if( ccb::domains::character::roll_bad_mutation( char_self,  cat ) ) {
        if( positive_edge == end_index ) {
            primary_index = end_index;
        } else {
            // choose trait that is either neutral or negative
            primary_index = ccb::sim::random::range( char_self.world(),  positive_edge + 1, end_index );
        }
    } else {
        if( negative_edge == 0 ) {
            primary_index = 0;
        } else {
            // choose trait that is either positive or neutral
            primary_index = ccb::sim::random::range( char_self.world(),  0, negative_edge - 1 );
        }
    }
    size_t below_index = primary_index;
    size_t above_index = primary_index + 1;
    int added_traits = 0;
    std::vector<trait_id> selectable_traits = { traits[primary_index] };
    while( added_traits < additional_options ) {
        // Cannot check < 0 since size_t is unsigned.  Resolve by adding 1 to the stored value and making check off of that, and subtracting 1 when using it.
        if( below_index >= 1 && added_traits < additional_options ) {
            selectable_traits.insert( selectable_traits.begin(), traits[below_index - 1] );
            below_index--;
            added_traits++;
        }
        if( above_index <= end_index && added_traits < additional_options ) {
            selectable_traits.insert( selectable_traits.end(), traits[above_index] );
            above_index++;
            added_traits++;
        }
        if( below_index < 1 && above_index > end_index ) {
            break;
        }
    }
    return selectable_traits;
}

} // namespace

bool ccb::domains::character::mutation_selector( Character &char_self,
        const std::vector<trait_id> &prospective_traits,
        const mutation_category_id &cat, const bool &use_vitamins )
{
    if( char_self.has_trait( trait_CHAOTIC ) || char_self.has_trait( trait_CHAOTIC_BAD ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "Your genetic degeneration prevents you from selecting a mutation directly!" ) );
        return false;
    }

    // Setup menu
    const std::string prompt_text =
        _( "As your body transforms, you realize that by asserting your willpower, you can guide these changes to an extent." );
    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    auto make_entries = [&char_self, &menu_opts]( const std::vector<trait_id> &traits ) {
        menu_opts.reserve( traits.size() );
        for( const trait_id &trait : traits ) {
            menu_opts.push_back( { trait.str(), char_self.mutation_name( trait ), true } );
        }
    };

    std::vector<trait_id> traits = filter_selectable_mutations( char_self, prospective_traits );

    if( ccb::domains::character::can_cross_threshold( char_self,  cat ) ) {
        const mutation_category_trait &m_category = mutation_category_trait::get_category(
                    cat );
        const trait_id &mutation_thresh = m_category.threshold_mut;
        traits.push_back( mutation_thresh );

    }

    if( traits.empty() ) {
        return false;
    }

    // positive traits at start of list, negative traits at end.  Required for additional options if block.
    std::sort( traits.begin(), traits.end(), []( const trait_id a, const trait_id b ) {
        return a.obj().points > b.obj().points;
    } );

    const auto saved_rng = ccb::sim::random::engine( char_self.world() );
    int additional_options = char_self.calculate_by_enchantment( 0,
                             enchant_vals::mod::MUT_ADDITIONAL_OPTIONS );
    int traits_size = traits.size();

    if( !options_manager::get_option<bool>( char_self.world() != nullptr ?
                                            char_self.world()->options() : nullptr,
                                            "SHOW_MUTATION_SELECTOR" ) && additional_options >= 1 &&
        additional_options < traits_size ) {
        traits = select_additional_mutation_window( char_self, cat, traits, additional_options );
    }

    make_entries( traits );

    // Display menu and handle selection
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "mutation::mutate", prompt_text, std::move( menu_opts ), true ) );
    if( ans == nullptr ) {
        if( ccb::sim::active_choice_session( char_self.world() ) != nullptr &&
            ccb::sim::active_choice_session( char_self.world() )->has_pending_choice() ) {
            ccb::sim::random::engine( char_self.world() ) = saved_rng;
            return true;
        }
        return false;
    }
    if( !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < traits.size() ) {
        const trait_id &chosen = traits[*ans->selected_index];
        if( chosen->threshold ) {
            ccb::domains::character::cross_threshold( char_self,  cat );
        } else {
            if( char_self.mutate_towards( chosen, cat, nullptr, use_vitamins ) ) {
                char_self.add_msg_if_player( m_mixed,
                                             mutation_category_trait::get_category( cat ).mutagen_message() );
            }
        }
        return true;
    }
    return false;
}
