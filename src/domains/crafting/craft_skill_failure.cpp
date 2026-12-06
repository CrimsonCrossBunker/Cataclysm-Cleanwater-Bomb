#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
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
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const morale_type morale_failure( "morale_failure" );
static const skill_id skill_electronics( "electronics" );
static const skill_id skill_tailor( "tailor" );
static const trait_id trait_DEBUG_CNF( "DEBUG_CNF" );
static const trait_id trait_INT_ALPHA( "INT_ALPHA" );
static const std::string flag_NO_RESIZE( "NO_RESIZE" );

bool ccb::domains::character::craft_skill_gain( Character &char_self,  const item &craft, const int &num_practice_ticks )
{
    if( !craft.is_craft() ) {
        debugmsg( "craft_skill_check() called on non-craft '%s.' Aborting.", craft.tname() );
        return false;
    }

    const recipe &making = ccb::domains::items::get_making( craft );
    if( !making.skill_used ) {
        return false;
    }

    const int skill_cap = making.get_skill_cap();
    const int batch_size = ccb::domains::items::get_making_batch_size( craft );
    // Characters assisting or watching should gain experience...
    for( Character *helper : ccb::domains::character::get_crafting_helpers( char_self ) ) {
        // If the Character can understand what you are doing, they gain more exp
        if( helper->get_skill_level( making.skill_used ) >= making.difficulty ) {
            helper->practice( making.skill_used, roll_remainder( char_self.world(),  num_practice_ticks / 2.0 ),
                              skill_cap );
            if( batch_size > 1 && ccb::sim::random::chance( char_self.world(),  300 ) ) {
                if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
                    ccb::sim::messages::push( char_self.world(),  m_info, _( "%s assists with crafting…" ),
                                              helper->get_name() );
                } else {
                    add_msg_if_player_sees( char_self.world(), char_self.pos_bub(), m_info,
                                            _( "%s assists with crafting…" ), helper->get_name() );
                }
            }
            if( batch_size == 1 && ccb::sim::random::chance( char_self.world(),  300 ) ) {
                if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
                    ccb::sim::messages::push( char_self.world(),  m_info, _( "%s could assist you with a batch…" ),
                                              helper->get_name() );
                } else {
                    add_msg_if_player_sees( char_self.world(), char_self.pos_bub(), m_info,
                                            _( "%1s could assist %2s with a batch…" ),
                                            helper->get_name(), char_self.get_name() );
                }
            }
        } else {
            helper->practice( making.skill_used, roll_remainder( char_self.world(),
                              num_practice_ticks / 10.0 ),
                              skill_cap );
            if( ccb::sim::random::chance( char_self.world(),  300 ) ) {
                if( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) {
                    ccb::sim::messages::push( char_self.world(),  m_info, _( "%s watches you craft…" ),
                                              helper->get_name() );
                } else {
                    add_msg_if_player_sees( char_self.world(), char_self.pos_bub(), m_info,
                                            _( "%1s watches %2s crafts…" ), helper->get_name(),
                                            char_self.get_name() );
                }
            }
        }
    }

    SkillLevel &level = char_self.get_skill_level_object( making.skill_used );
    const int old_level = level.level();  // Real level, not XP-based theoretical
    char_self.practice( making.skill_used, num_practice_ticks, skill_cap, true );
    return level.level() > old_level;
}

bool ccb::domains::character::craft_proficiency_gain( Character &char_self,  const item &craft, const time_duration &time )
{
    if( !craft.is_craft() ) {
        debugmsg( "craft_proficiency_gain() called on non-craft %s", craft.tname() );
        return false;
    }

    const recipe &making = ccb::domains::items::get_making( craft );

    struct learn_subject {
        proficiency_id proficiency;
        float time_multiplier;
        std::optional < time_duration > max_experience;
    };

    std::vector < Character * > all_crafters = ccb::domains::character::get_crafting_helpers( char_self );
    all_crafters.push_back( (&char_self) );

    bool this_character_gained = false;

    // For step recipes, use the current step's proficiency list so learning
    // is targeted to the step being worked on. For stepless recipes, use the
    // recipe-wide aggregate.
    const std::vector < recipe_proficiency > &active_profs =
        making.has_steps()
        ? making.steps()[ccb::domains::items::get_current_step( craft )].proficiencies
        : making.get_proficiencies();

    for( Character *p : all_crafters ) {
        std::vector < learn_subject > subjects;
        for( const recipe_proficiency &prof : active_profs ) {
            // Required profs (time_multiplier == 0) gate access, not learning
            if( prof.time_multiplier == 0.0f ) {
                continue;
            }
            if( !p->progression()._proficiencies->has_learned( prof.id ) &&
                prof.id->can_learn() &&
                p->progression()._proficiencies->has_prereqs( prof.id ) ) {
                learn_subject subject{
                    prof.id,
                    prof.learning_time_mult / prof.time_multiplier,
                    prof.max_experience
                };
                subjects.push_back( subject );
            }
        }

        if( subjects.empty() ) {
            continue;
        }

        const time_duration learn_time = time / subjects.size();

        for( const learn_subject &subject : subjects ) {
            int helper_bonus = 1;
            for( const Character *other : all_crafters ) {
                if( p != other && other->has_proficiency( subject.proficiency ) ) {
                    helper_bonus = 2;
                }
            }

            bool gained = p->practice_proficiency(
                              subject.proficiency,
                              subject.time_multiplier * learn_time * helper_bonus,
                              subject.max_experience
                          );

            if( p == (&char_self) ) {
                this_character_gained |= gained;
            }
        }
    }

    return this_character_gained;
}



float ccb::domains::character::get_recipe_weighted_skill_average( const Character &char_self,  const recipe &making )
{
    float secondary_skill_total = 0;
    int secondary_difficulty = 0;
    for( const std::pair < const skill_id, int > &count_secondaries : making.required_skills ) {
        // the difficulty of each secondary skill, count_secondaries.second, adds weight:
        // skills required at a higher level count more.
        secondary_skill_total += char_self.get_skill_level( count_secondaries.first ) * count_secondaries.second;
        secondary_difficulty += count_secondaries.second;
    }
    add_msg_debug( debugmode::DF_CRAFTING,
                   "For craft %s, has %g secondary skills with difficulty sum %d", making.ident().str(),
                   secondary_skill_total, secondary_difficulty );
    // The primary required skill counts extra compared to the secondary skills, before factoring in the
    // weight added by the required level.
    float primary_skill_level = char_self.get_skill_level( making.skill_used );
    if( making.skill_used.is_null() ) {
        primary_skill_level = static_cast < float >( MAX_SKILL );
    }
    const float weighted_skill_average =
        ( ( 2.0f * std::max( making.difficulty,
                             1 ) * primary_skill_level ) + secondary_skill_total ) /
        // No DBZ
        std::max( 1.f, ( 2.0f * std::max( making.difficulty, 1 ) + secondary_difficulty ) );
    add_msg_debug( debugmode::DF_CRAFTING, "Weighted skill average: %g", weighted_skill_average );

    float total_skill_modifiers = 0.0f;

    // farsightedness can impose a penalty on electronics and tailoring success
    // This should be changed to a json-defined penalty by skill (vision_penalty) in skills.json
    if( char_self.has_flag( json_flag_HYPEROPIC ) && !char_self.worn_with_flag( flag_FIX_FARSIGHT ) &&
        !char_self.has_effect( effect_contacts ) &&
        !char_self.has_effect( effect_transition_contacts ) ) {
        float vision_penalty = 0.0f;
        if( making.skill_used == skill_electronics ) {
            vision_penalty = 2.0f;
        } else if( making.skill_used == skill_tailor ) {
            vision_penalty = 1.0f;
        }
        total_skill_modifiers -= vision_penalty;
    }

    // Mutations can define specific skill bonuses and penalties.  Gotta include those.
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        for( const std::pair < const skill_id, int > &skill_bonuses : mut->craft_skill_bonus ) {
            if( making.skill_used == skill_bonuses.first ) {
                total_skill_modifiers += skill_bonuses.second * 1.0f;
            }
        }
    }

    // TO DO: Attribute role should also be data-driven either in skills.json or in the recipe itself.
    // For now let's just use Intelligence.  For the average intelligence of 8, give +2.  Inc/dec by 0.25 per stat point.
    // This ensures that at parity, where skill = difficulty, you have a roughly 85% chance of success at average intelligence.
    total_skill_modifiers += char_self.get_int() / 4.0f;
    add_msg_debug( debugmode::DF_CRAFTING, "Total skill modifiers: %g (+%g from int)",
                   total_skill_modifiers, char_self.get_int() / 4.f );

    // Missing proficiencies penalize skill level
    for( const recipe_proficiency &recip : making.get_proficiencies() ) {
        if( !recip.required && !char_self.has_proficiency( recip.id ) ) {
            total_skill_modifiers -= recip.skill_penalty;
        }
    }

    add_msg_debug( debugmode::DF_CHARACTER, "Total skill modifiers after proficiencies: %g",
                   total_skill_modifiers );
    return weighted_skill_average + total_skill_modifiers;
}

Character::craft_roll_data ccb::domains::character::recipe_success_roll_data( const Character &char_self,  const recipe &making )
{
    // We're going to use a sqrt( sum of squares ) method here to give diminishing returns for more low level helpers.
    float player_weighted_skill_average = ccb::domains::character::get_recipe_weighted_skill_average( char_self,  making );
    bool negative = player_weighted_skill_average < 0;
    player_weighted_skill_average = std::pow( player_weighted_skill_average, 2 );
    if( negative ) {
        player_weighted_skill_average *= -1;
    }

    float helpers_weighted_average = 0.0f;
    for( const Character *guy : ccb::domains::character::get_crafting_helpers( char_self ) ) {
        // can they actually craft this recipe?
        bool has_all_skills = guy->get_skill_level( making.skill_used ) >= making.difficulty;
        if( has_all_skills ) {
            for( const std::pair < const skill_id, int > &secondary_skills : making.required_skills ) {
                if( guy->get_skill_level( secondary_skills.first ) < secondary_skills.second ) {
                    has_all_skills = false;
                }
            }
        }
        if( has_all_skills && !making.character_has_required_proficiencies( *guy ) ) {
            has_all_skills = false;
        }
        if( has_all_skills ) {
            const float helper_skill_average = std::max( ccb::domains::character::get_recipe_weighted_skill_average( *(guy),  making ),
                0.0f );
            helpers_weighted_average += std::pow( helper_skill_average, 2 );
            char_self.add_msg_if_player( m_info, _( "%s helps with crafting…" ), guy->get_name() );
        }
    }

    // Use a sum of squares to determine the final weighted average.
    negative = false;
    float summed_skills = player_weighted_skill_average + helpers_weighted_average;
    if( summed_skills < 0 ) {
        negative = true;
        // Store that it was negative to reapply later, then make it positive because we need a sqrt.
        summed_skills *= -1;
    }
    float weighted_skill_average = sqrt( summed_skills );
    if( negative ) {
        weighted_skill_average *= -1;
    }
    add_msg_debug( debugmode::DF_CHARACTER, "Skill combined with followers: %f",
                   weighted_skill_average );

    int secondary_difficulty = 0;
    int secondary_level_count = 0;
    for( const std::pair < const skill_id, int > &count_secondaries : making.required_skills ) {
        secondary_level_count += count_secondaries.second;
        secondary_difficulty += std::pow( count_secondaries.second, 2 );
    }

    // The actual difficulty of the skill check is equal to:
    // (2*(primary skill difficulty)^2 + (sum of secondary difficulties)) / (2*(primary skill difficulty) + number of secondary skills)
    // This is basically just a hard to read weighted average formula: the fact that the primary difficulty gets squared
    // and then divided out again makes it a bit messy. Sorry, less mathy friends.
    const float final_difficulty =
        ( 2.0f * making.difficulty * making.difficulty + 1.0f * secondary_difficulty ) /
        // NO DBZ
        std::max( 1.f, ( 2.0f * making.difficulty + 1.0f * secondary_level_count ) );
    add_msg_debug( debugmode::DF_CHARACTER, "Final craft difficulty: %f", final_difficulty );

    // in the future we might want to make the standard deviation vary depending on some feature of the recipe.
    // For now, it varies only depending on your skill relative to the recipe's difficulty.
    float crafting_stddev = 2.0f;
    if( final_difficulty > weighted_skill_average ) {
        // Increase the standard deviation by 0.33 for every point below the difficulty your skill level is.
        // This makes the rolls more random and "swingy" at low levels, based more on luck.
        crafting_stddev += ( final_difficulty - weighted_skill_average ) / 3;
    }
    if( final_difficulty < weighted_skill_average ) {
        // decrease the standard deviation by 0.25 for every point above the difficulty your skill level is, to a cap of 1.
        // This means that luck plays less of a role the more overqualified you are.
        crafting_stddev -= std::min( ( weighted_skill_average - final_difficulty ) / 4, 1.0f );
    }

    // Let's just be careful, I don't want to touch a negative stddev
    crafting_stddev = std::max( crafting_stddev, 1.f );

    Character::craft_roll_data ret;
    ret.center = weighted_skill_average;
    ret.stddev = crafting_stddev;
    ret.final_difficulty = final_difficulty + 1;
    if( char_self.has_trait( trait_DEBUG_CNF ) ) {
        ret.center = 2.f;
        ret.stddev = std::numeric_limits < decltype( ret.stddev ) >::epsilon();
        ret.final_difficulty = 0.f;
    }
    return ret;
}

Character::craft_roll_data ccb::domains::character::recipe_failure_roll_data( const Character &char_self,  const recipe &making )
{
    Character::craft_roll_data data = ccb::domains::character::recipe_success_roll_data( char_self,  making );
    // Fund the numbers for the outcomes we want
    data.final_difficulty -= 1;
    data.final_difficulty *= 0.25;
    data.stddev *= 0.5;
    return data;
}

float ccb::domains::character::crafting_success_roll( const Character &char_self,  const recipe &making )
{
    Character::craft_roll_data data = ccb::domains::character::recipe_success_roll_data( char_self,  making );
    float craft_roll = std::max( normal_roll( char_self.world(),  data.center, data.stddev ), 0.0 );

    add_msg_debug( debugmode::DF_CHARACTER, "Crafting skill roll: %f, final difficulty %g", craft_roll,
                   data.final_difficulty );

    return std::max( craft_roll - data.final_difficulty, 0.0f );
}

float ccb::domains::character::crafting_failure_roll( const Character &char_self,  const recipe &making )
{
    Character::craft_roll_data data = ccb::domains::character::recipe_failure_roll_data( char_self,  making );
    float craft_roll = std::max( normal_roll( char_self.world(),  data.center, data.stddev ), 0.0 );

    add_msg_debug( debugmode::DF_CHARACTER, "Crafting skill roll: %f, final difficulty %g", craft_roll,
                   data.final_difficulty );

    return std::max( craft_roll, 0.0f );
}

float ccb::domains::character::recipe_success_chance( const Character &char_self,  const recipe &making )
{
    // We calculate the failure chance of a recipe by performing a normal roll with a given
    // standard deviation and center, then subtracting a "final difficulty" score from that.
    // If that result is above 1, there is no chance of failure.
    Character::craft_roll_data data = ccb::domains::character::recipe_success_roll_data( char_self,  making );

    return normal_roll_chance( data.center, data.stddev, 1.f + data.final_difficulty );
}

float ccb::domains::character::item_destruction_chance( const Character &char_self,  const recipe &making )
{
    // If a normal roll with these parameters rolls over 1, we will not have a catastrophic failure
    // If we roll under one, we will
    Character::craft_roll_data data = ccb::domains::character::recipe_failure_roll_data( char_self,  making );

    // normal_roll_chance returns the chance that we roll over, we want the chance we roll under
    return 1.f - normal_roll_chance( data.center, data.stddev, 1.f + data.final_difficulty );
}

int ccb::domains::items::get_next_failure_point( const item &item_self )
{
    if( !item_self.is_craft() ) {
        debugmsg( "get_next_failure_point() called on non-craft '%s.'  Aborting.", item_self.tname() );
        return INT_MAX;
    }
    return item_self.runtime_state().craft_data_->next_failure_point >= 0 ? item_self.runtime_state().craft_data_->next_failure_point : INT_MAX;
}

void ccb::domains::items::set_next_failure_point( item &item_self,  const Character &crafter )
{
    if( !item_self.is_craft() ) {
        debugmsg( "set_next_failure_point() called on non-craft '%s.'  Aborting.", item_self.tname() );
        return;
    }

    const int percent = 10000000;
    const float roll = ccb::domains::character::crafting_success_roll( crafter,  ccb::domains::items::get_making( item_self ) );
    const int failure_point_delta = roll * percent;

    item_self.runtime_state().craft_data_->next_failure_point = item_self.item_counter + failure_point_delta;
    // Accurately prints if we multiply by 100
    const float percent_fp = static_cast < float >( percent ) * 100;
    add_msg_debug( debugmode::DF_CRAFTING,
                   "Set failure point: chose +%g%% for %s, will occur when progress hits %g%% (roll %g)",
                   failure_point_delta / percent_fp, ccb::domains::items::get_making( item_self ).ident().str(),
                   item_self.runtime_state().craft_data_->next_failure_point / percent_fp, roll );
}

static void destroy_random_component( item &craft, const Character &crafter )
{
    if( craft.components.empty() ) {
        debugmsg( "destroy_random_component() called on craft with no components!  Aborting" );
        return;
    }

    item destroyed = craft.components.get_and_remove_random_entry();

    crafter.add_msg_player_or_npc( game_message_params( game_message_type::m_bad ),
                                   _( "You mess up and destroy the %s." ),
                                   _( "<npcname> messes up and destroys the %s" ), destroyed.tname() );
}

bool ccb::domains::items::handle_craft_failure( item &item_self,  Character &crafter, bool prompt_continue )
{
    if( !item_self.is_craft() ) {
        debugmsg( "handle_craft_failure() called on non-craft '%s.'  Aborting.", item_self.tname() );
        return false;
    }

    // The completed result will have a crafting defect (if any are defined).
    // TODO: Change this into either-fault-or-damage-and-progress-loss, instead of both. Once crafting defects have wider adoption.
    if( !item_self.has_flag( flag_FAULT_ON_COMPLETION ) ) {
        item_self.set_flag( flag_FAULT_ON_COMPLETION );
    }

    const double success_roll = ccb::domains::character::crafting_failure_roll( crafter,  ccb::domains::items::get_making( item_self ) );
    const int starting_components = item_self.components.size();
    // Destroy at most 75% of the components, always a chance of losing 1 though
    const size_t max_destroyed = std::max < size_t > ( 1, item_self.components.size() * 3 / 4 );
    for( size_t i = 0; i < max_destroyed; i++ ) {
        // This shouldn't happen
        if( item_self.components.empty() ) {
            break;
        }
        // If we roll success, skip destroying a component
        if( ccb::sim::random::ratio( crafter.world(),  success_roll, 1.0 ) ) {
            continue;
        }
        destroy_random_component( item_self, crafter );
        if( crafter.has_trait( trait_INT_ALPHA ) ) {
            crafter.add_morale( morale_failure, -10, -50, 10_hours, 5_hours );
        }
    }
    if( starting_components > 0 && item_self.components.empty() ) {
        // The craft had components and all of them were destroyed.
        return true;
    }

    // If a loss happens, minimum 25% progress lost, average 35%.  Falls off exponentially
    // Loss is scaled by the success roll
    const double percent_progress_loss = rng_exponential( crafter.world(),  0.25,
                                         0.35 ) * ( 1.0 - success_roll );
    // Ensure only positive losses have an effect on progress
    if( percent_progress_loss > 0.0 ) {
        const int progress_loss = item_self.item_counter * percent_progress_loss;
        crafter.add_msg_player_or_npc( _( "You mess up and lose %d%% progress." ),
                                       _( "<npcname> messes up and loses %d%% progress." ), progress_loss / 100000 );
        item_self.item_counter = clamp( item_self.item_counter - progress_loss, 0, 10000000 );
        if( crafter.has_trait( trait_INT_ALPHA ) ) {
            crafter.add_msg_player_or_npc( game_message_params( game_message_type::m_bad ),
                                           _( "Ugh, this should be EASY with how smart you are!" ),
                                           _( "<npcname> seems to get really upset over this." ) );
            crafter.add_morale( morale_failure, -10, -50, 10_hours, 5_hours );
        }
    }

    ccb::domains::items::set_next_failure_point( item_self,  crafter );

    // Check if we can consume a new component and continue
    if( prompt_continue && !ccb::domains::character::can_continue_craft( crafter,  item_self ) ) {
        crafter.cancel_activity();
    }
    return false;
}

requirement_data ccb::domains::items::get_continue_reqs( const item &item_self )
{
    if( !item_self.is_craft() ) {
        debugmsg( "get_continue_reqs() called on non-craft '%s.'  Aborting.", item_self.tname() );
        return requirement_data();
    }
    return requirement_data::continue_requirements( item_self.runtime_state().craft_data_->comps_used, item_self.components );
}

void ccb::domains::items::inherit_flags( item &item_self,  const item &parent, const recipe &making )
{
    // default behavior is to resize the clothing, which happens elsewhere
    if( making.has_flag( flag_NO_RESIZE ) ) {
        //If item is crafted from poor-fit components, the result is poorly fitted too
        if( parent.has_flag( flag_VARSIZE ) ) {
            item_self.unset_flag( flag_FIT );
        }
        //If item is crafted from perfect-fit components, the result is perfectly fitted too
        if( parent.has_flag( flag_FIT ) ) {
            item_self.set_flag( flag_FIT );
        }
    }
    for( const flag_id &f : parent.get_flags() ) {
        if( f->craft_inherit() ) {
            item_self.set_flag( f );
        }
    }
    for( const flag_id &f : parent.type->get_flags() ) {
        if( f->craft_inherit() ) {
            item_self.set_flag( f );
        }
    }
    if( parent.has_flag( flag_HIDDEN_POISON ) ) {
        item_self.poison = parent.poison;
    }
}

void ccb::domains::items::inherit_flags( item &item_self,  const item_components &parents, const recipe &making )
{
    for( const item_components::type_vector_pair &tvp : parents ) {
        for( const item &parent : tvp.second ) {
            ccb::domains::items::inherit_flags( item_self,  parent, making );
        }
    }
}
