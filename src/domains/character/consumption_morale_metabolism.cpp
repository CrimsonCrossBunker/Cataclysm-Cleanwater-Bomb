#include "domains/items/item_consumption.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/items/flag.h"
#include "domains/character/consumption_internal.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const std::string comesttype_DRINK( "DRINK" );
static const std::string comesttype_FOOD( "FOOD" );
static const addiction_id addiction_amphetamine( "amphetamine" );
static const addiction_id addiction_caffeine( "caffeine" );
static const addiction_id addiction_cocaine( "cocaine" );
static const addiction_id addiction_crack( "crack" );
static const efftype_id effect_visuals( "visuals" );
static const json_character_flag json_flag_BLOODFEEDER( "BLOODFEEDER" );
static const json_character_flag json_flag_CANNIBAL( "CANNIBAL" );
static const json_character_flag json_flag_CARNIVORE_DIET( "CARNIVORE_DIET" );
static const json_character_flag json_flag_HEMOVORE( "HEMOVORE" );
static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_NUMB( "NUMB" );
static const json_character_flag json_flag_PRED1( "PRED1" );
static const json_character_flag json_flag_PRED2( "PRED2" );
static const json_character_flag json_flag_PRED3( "PRED3" );
static const json_character_flag json_flag_PRED4( "PRED4" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const json_character_flag json_flag_SPIRITUAL( "SPIRITUAL" );
static const json_character_flag json_flag_STRICT_HUMANITARIAN( "STRICT_HUMANITARIAN" );
static const morale_type morale_antifruit( "morale_antifruit" );
static const morale_type morale_antijunk( "morale_antijunk" );
static const morale_type morale_antimeat( "morale_antimeat" );
static const morale_type morale_antiveggy( "morale_antiveggy" );
static const morale_type morale_antiwheat( "morale_antiwheat" );
static const morale_type morale_ate_with_table( "morale_ate_with_table" );
static const morale_type morale_ate_without_table( "morale_ate_without_table" );
static const morale_type morale_cannibal( "morale_cannibal" );
static const morale_type morale_food_bad( "morale_food_bad" );
static const morale_type morale_food_good( "morale_food_good" );
static const morale_type morale_food_hot( "morale_food_hot" );
static const morale_type morale_honey( "morale_honey" );
static const morale_type morale_lactose( "morale_lactose" );
static const morale_type morale_meatarian( "morale_meatarian" );
static const morale_type morale_no_digest( "morale_no_digest" );
static const morale_type morale_sweettooth( "morale_sweettooth" );
static const mutation_category_id mutation_category_URSINE( "URSINE" );
static const trait_id trait_ANTIFRUIT( "ANTIFRUIT" );
static const trait_id trait_ANTIJUNK( "ANTIJUNK" );
static const trait_id trait_ANTIWHEAT( "ANTIWHEAT" );
static const trait_id trait_BLOOD_DRINKER( "BLOOD_DRINKER" );
static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_MEATARIAN( "MEATARIAN" );
static const trait_id trait_PROJUNK( "PROJUNK" );
static const trait_id trait_PROJUNK2( "PROJUNK2" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );
static const trait_id trait_STIMBOOST( "STIMBOOST" );
static const trait_id trait_TABLEMANNERS( "TABLEMANNERS" );
static const trait_id trait_THRESH_URSINE( "THRESH_URSINE" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );
static const vitamin_id vitamin_fruit_allergen( "fruit_allergen" );
static const vitamin_id vitamin_human_flesh_vitamin( "human_flesh_vitamin" );
static const vitamin_id vitamin_junk_allergen( "junk_allergen" );
static const vitamin_id vitamin_meat_allergen( "meat_allergen" );
static const vitamin_id vitamin_milk_allergen( "milk_allergen" );
static const vitamin_id vitamin_veggy_allergen( "veggy_allergen" );
static const vitamin_id vitamin_wheat_allergen( "wheat_allergen" );

float ccb::domains::character::metabolic_rate_base( const Character &char_self )
{
    static const std::string hunger_rate_string( "PLAYER_HUNGER_RATE" );
    float hunger_rate = options_manager::get_option<float>(
                            char_self.world() != nullptr ? char_self.world()->options() : nullptr,
                            hunger_rate_string );
    const float final_hunger_rate = char_self.enchantment_cache->modify_value(
                                        enchant_vals::mod::METABOLISM,
                                        hunger_rate );
    return std::clamp( final_hunger_rate, 0.0f, std::numeric_limits<float>::max() );
}

// TODO: Make this less chaotic to let NPC retroactive catch up work here
// TODO: Involve body heat (cold -> higher metabolism, unless cold-blooded)
// TODO: Involve stamina (maybe not here?)
float ccb::domains::character::metabolic_rate( const Character &char_self )
{
    // First value is effective hunger, second is nutrition multiplier
    // Note: Values do not match hungry/v.hungry/famished/starving,
    // because effective hunger is affected by speed (which drops when hungry)
    static const std::vector<std::pair<float, float>> thresholds = {{
            { 300.0f, 1.0f },
            { 2000.0f, 0.8f },
            { 5000.0f, 0.6f },
            { 8000.0f, 0.5f }
        }
    };

    // Penalize fast survivors
    // TODO: Have cold temperature increase, not decrease, metabolism
    const float effective_hunger = ( char_self.get_hunger() + char_self.get_starvation() ) * 100.0f /
                                   std::max( 50,
                                           char_self.get_speed() );
    const float modifier = multi_lerp( thresholds, effective_hunger );

    return modifier * ccb::domains::character::metabolic_rate_base( char_self );
}

morale_type ccb::domains::character::allergy_type( const Character &char_self,  const item &food )
{
    using allergy_tuple = std::tuple<trait_id, vitamin_id, morale_type>;
    static const std::array<allergy_tuple, 8> allergy_tuples = {{
            std::make_tuple( trait_VEGETARIAN, vitamin_meat_allergen, morale_antimeat ),
            std::make_tuple( trait_MEATARIAN, vitamin_veggy_allergen, morale_antiveggy ),
            std::make_tuple( trait_LACTOSE, vitamin_milk_allergen, morale_lactose ),
            std::make_tuple( trait_ANTIFRUIT, vitamin_fruit_allergen, morale_antifruit ),
            std::make_tuple( trait_ANTIJUNK, vitamin_junk_allergen, morale_antijunk ),
            std::make_tuple( trait_ANTIWHEAT, vitamin_wheat_allergen, morale_antiwheat )
        }
    };

    for( const auto &tp : allergy_tuples ) {
        if( char_self.has_trait( std::get<0>( tp ) ) &&
            ccb::domains::items::has_vitamin( food,  std::get<1>( tp ) ) ) {
            return std::get<2>( tp );
        }
    }

    return morale_type::NULL_ID();
}

void ccb::domains::character::modify_health( Character &char_self,  const islot_comestible &comest )
{
    const int effective_health = comest.healthy;
    // Effectively no cap on health modifiers from food and meds
    const int health_cap = 200;
    char_self.mod_daily_health( effective_health, effective_health >= 0 ? health_cap : -health_cap );
}

void ccb::domains::character::modify_sensitive( Character &char_self,
        const islot_comestible &comest )
{
    if( comest.sensitive == 0 ) {
        return;
    }

    // Diminishing returns only push further away from the equilibrium once the
    // effect thresholds of high or low sensitivity are crossed.
    int amount = comest.sensitive;
    const int equilibrium = ccb::domains::character::get_sensitive_mod_total( char_self );
    const int current = ccb::domains::character::get_sensitive( char_self );

    if( amount > 0 && current >= equilibrium ) {
        if( current >= 500 ) {
            amount /= 4;
        } else if( current >= 200 ) {
            amount /= 2;
        }
    } else if( amount < 0 && current <= equilibrium ) {
        if( current <= 50 ) {
            amount /= 4;
        } else if( current <= 75 ) {
            amount /= 2;
        }
    }

    ccb::domains::character::mod_sensitive( char_self,  amount );
}

void ccb::domains::character::modify_stimulation( Character &char_self,
        const islot_comestible &comest )
{
    if( comest.stim == 0 ) {
        return;
    }
    const int current_stim = char_self.get_stim();
    if( ( std::abs( comest.stim ) * 3 ) > std::abs( current_stim ) ) {
        char_self.mod_stim( comest.stim );
    } else {
        comest.stim > 0 ? char_self.mod_stim( std::max( comest.stim / 2,
                                              1 ) ) : char_self.mod_stim( std::min( comest.stim / 2,
                                                      -1 ) );
    }
    if( char_self.has_trait( trait_STIMBOOST ) && ( current_stim > 30 ) &&
        ( comest.addictions.count( addiction_caffeine ) ||
          comest.addictions.count( addiction_amphetamine ) ||
          comest.addictions.count( addiction_cocaine ) ||
          comest.addictions.count( addiction_crack ) ) ) {
        int hallu_duration = ( current_stim - comest.stim < 30 ) ? current_stim - 30 : comest.stim;
        char_self.add_effect( effect_visuals, hallu_duration * 30_minutes );
        char_self.add_msg_if_player( m_bad, SNIPPET.random_from_category( "comest_stimulant",
                                     char_self.world() ).value_or(
                                         translation() ).translated() );
    }
}

void ccb::domains::character::modify_sleepiness( Character &char_self,
        const islot_comestible &comest )
{
    char_self.mod_sleepiness( -comest.sleepiness_mod );
}

void ccb::domains::character::modify_addiction( Character &char_self,
        const islot_comestible &comest )
{
    for( const std::pair<const addiction_id, int> &add : comest.addictions ) {
        ccb::domains::character::add_addiction( char_self,  add.first, add.second );
        if( !add.first.is_null() && add.first->get_craving_morale() != morale_type::NULL_ID() ) {
            ccb::domains::character::rem_morale( char_self,  add.first->get_craving_morale() );
        }
    }
}

namespace
{
void modify_morale_human_flesh( Character &char_self, const item &food )
{
    // Sapiovores don't recognize humans as the same species.
    // But let them possibly feel cool about eating sapient stuff - treat like psycho
    // However, spiritual sapiovores should still recognize humans as having a soul or special for religious reasons
    const bool cannibal = char_self.has_flag( json_flag_CANNIBAL );
    const bool psycho = char_self.has_flag( json_flag_PSYCHOPATH );
    const bool sapiovore = char_self.has_flag( json_flag_SAPIOVORE );
    const bool spiritual = char_self.has_flag( json_flag_SPIRITUAL );
    const bool numb = char_self.has_flag( json_flag_NUMB );
    const bool insensitivity = char_self.has_flag( json_flag_INSENSITIVITY );
    if( ( cannibal || sapiovore ) && psycho && spiritual ) {
        char_self.add_msg_if_player( m_good,
                                     _( "You feast upon the human flesh, and in doing so, devour their spirit." ) );
        // You're not really consuming anything special; you just think you are.
        char_self.add_morale( morale_cannibal, 25, 300 );
    } else if( ( cannibal || sapiovore ) && psycho ) {
        char_self.add_msg_if_player( m_good, _( "You feast upon the human flesh." ) );
        char_self.add_morale( morale_cannibal, 15, 200 );
    } else if( ( cannibal || sapiovore ) && spiritual ) {
        char_self.add_msg_if_player( m_good, _( "You consume the sacred human flesh." ) );
        // Boosted because you understand the philosophical implications of your actions, and YOU LIKE THEM.
        char_self.add_morale( morale_cannibal, 15, 200 );
    } else if( sapiovore && spiritual ) {
        char_self.add_msg_if_player( m_good,
                                     _( "You eat the human flesh, and in doing so, devour their spirit." ) );
        char_self.add_morale( morale_cannibal, 10, 50 );
    } else if( sapiovore ) {
        char_self.add_msg_if_player( _( "Mmh.  Tastes like venison." ) );
    } else if( cannibal ) {
        char_self.add_msg_if_player( m_good, _( "You indulge your shameful hunger." ) );
        char_self.add_morale( morale_cannibal, 10, 50 );
    } else if( psycho && spiritual ) {
        char_self.add_msg_if_player( _( "You greedily devour the taboo meat." ) );
        // Small bonus for violating a taboo.
        char_self.add_morale( morale_cannibal, 5, 50 );
    } else if( char_self.has_trait( trait_BLOOD_DRINKER ) ) {
        char_self.add_msg_if_player( m_good, _( "Blood.  Just what you need.  You want more." ) );
    } else if( char_self.has_flag( json_flag_BLOODFEEDER ) && food.has_flag( flag_HEMOVORE_FUN ) ) {
        char_self.add_msg_if_player( _( "The human blood tastes as good as any other." ) );
    } else if( char_self.has_flag( json_flag_HEMOVORE ) && food.has_flag( flag_HEMOVORE_FUN ) ) {
        if( psycho ) {
            char_self.add_msg_if_player(
                _( "You feel no wrong in drinking the blood of others to quench your thirst." ) );
        } else {
            char_self.add_msg_if_player(
                _( "Despite your cravings, you still can't help feeling weird about drinking somebody's blood." ) );
            char_self.add_morale( morale_cannibal, -10, -30, 30_minutes, 15_minutes );
        }
    } else if( psycho ) {
        char_self.add_msg_if_player( _( "Meh.  You've eaten worse." ) );
    } else if( spiritual && !insensitivity ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "This is probably going to count against you if there's still an afterlife." ) );
        char_self.add_morale( morale_cannibal, -60, -400, 60_minutes, 30_minutes );
    } else if( numb || insensitivity ) {
        char_self.add_msg_if_player( m_bad, _( "You find this meal distasteful, but necessary." ) );
        if( insensitivity ) {
            char_self.add_morale( morale_cannibal, -30, -400, 60_minutes, 30_minutes );
        } else {
            char_self.add_morale( morale_cannibal, -60, -400, 60_minutes, 30_minutes );
        }
    } else {
        char_self.add_msg_if_player( m_bad, _( "You feel horrible for eating a person." ) );
        char_self.add_morale( morale_cannibal, -60, -400, 60_minutes, 30_minutes );
    }
    ccb::domains::character::record_mental_metric_cannibalism( char_self );
}

void modify_morale_predator_and_allergies( Character &char_self, const item &food )
{
    // While raw flesh usually means negative morale, carnivores and cullers get a small bonus.
    // Hunters, predators, and apex predators don't mind raw flesh at all, maybe even like it.
    // Cooked flesh is unaffected, because people with these traits *prefer* it raw. Fat is unaffected.
    // Organs are still usually negative due to fun values as low as -35.
    // The PREDATOR_FUN flag shouldn't be on human flesh, to not interfere with sapiovores/cannibalism.
    if( food.has_flag( flag_PREDATOR_FUN ) ) {
        const bool carnivore = char_self.has_flag( json_flag_CARNIVORE_DIET );
        const bool culler = char_self.has_flag( json_flag_PRED1 );
        const bool hunter = char_self.has_flag( json_flag_PRED2 );
        const bool predator = char_self.has_flag( json_flag_PRED3 );
        const bool apex_predator = char_self.has_flag( json_flag_PRED4 );
        if( apex_predator ) {
            // Largest bonus, balances out to around +5 or +10. Some organs may still be negative.
            char_self.add_morale( morale_meatarian, 20, 10 );
            char_self.add_msg_if_player( m_good,
                                         _( "As you tear into the raw flesh, you feel satisfied with your meal." ) );
        } else if( predator || hunter ) {
            // Should approximately balance the fun to 0 for normal meat.
            char_self.add_morale( morale_meatarian, 15, 5 );
            char_self.add_msg_if_player( m_good,
                                         _( "Raw flesh doesn't taste all that bad, actually." ) );
        } else if( carnivore || culler ) {
            // Only a small bonus (+5), still negative fun.
            char_self.add_morale( morale_meatarian, 5, 0 );
            char_self.add_msg_if_player( m_bad,
                                         _( "This doesn't taste very good, but meat is meat." ) );
        }
    }

    // Allergy check for food that is ingested (not gum)
    if( !food.has_flag( flag_NO_INGEST ) ) {
        const morale_type allergy = ccb::domains::character::allergy_type( char_self, food );
        if( allergy != morale_type::NULL_ID() ) {
            char_self.add_msg_if_player( m_bad,
                                         _( "Your stomach begins gurgling and you feel bloated and ill." ) );
            char_self.add_morale( allergy, -75, -400, 30_minutes, 24_minutes );
        }
        if( food.has_flag( flag_ALLERGEN_JUNK ) ) {
            if( char_self.has_trait( trait_PROJUNK ) ) {
                char_self.add_msg_if_player( m_good, _( "Mmm, junk food." ) );
                char_self.add_morale( morale_sweettooth, 5, 30, 30_minutes, 24_minutes );
            }
            if( char_self.has_trait( trait_PROJUNK2 ) ) {
                if( !ccb::sim::random::chance( char_self.world(),  100 ) ) {
                    char_self.add_msg_if_player( m_good, _( "When life's got you down, there's always sugar." ) );
                } else {
                    char_self.add_msg_if_player( m_good, _( "They may do what they must… you've already won." ) );
                }
                char_self.add_morale( morale_sweettooth, 10, 50, 1_hours, 50_minutes );
            }
            // Carnivores CAN eat junk food, but they won't like it much.
            // Pizza-scraping happens in consume_effects.
            if( char_self.has_flag( json_flag_CARNIVORE_DIET ) && !food.has_flag( flag_CARNIVORE_OK ) ) {
                char_self.add_msg_if_player( m_bad,
                                             _( "Your stomach begins gurgling and you feel bloated and ill." ) );
                char_self.add_morale( morale_no_digest, -25, -125, 30_minutes, 24_minutes );
            }
        }
    }
    const bool chew = food.get_comestible()->comesttype == comesttype_FOOD ||
                      food.has_flag( flag_USE_EAT_VERB );
    if( !ccb::domains::items::rotten( food ) && chew && char_self.has_trait( trait_SAPROPHAGE ) ) {
        // It's OK to *drink* things that haven't rotted.  Alternative is to ban water.  D:
        char_self.add_msg_if_player( m_bad,
                                     _( "Your stomach begins gurgling and you feel bloated and ill." ) );
        char_self.add_morale( morale_no_digest, -75, -400, 30_minutes, 24_minutes );
    }
    if( food.has_flag( flag_URSINE_HONEY ) && ( !char_self.crossed_threshold() ||
            char_self.has_trait( trait_THRESH_URSINE ) ) &&
        char_self.body_state().mutation_category_level[mutation_category_URSINE] > 20 ) {
        int honey_fun = std::min( char_self.body_state().mutation_category_level[mutation_category_URSINE] /
                                  5, 20 );
        if( honey_fun < 10 ) {
            char_self.add_msg_if_player( m_good,
                                         _( "You find the sweet taste of honey surprisingly palatable." ) );
        } else {
            char_self.add_msg_if_player( m_good, _( "You feast upon the sweet honey." ) );
        }
        char_self.add_morale( morale_honey, honey_fun, 100 );
    }
}
} // namespace

void ccb::domains::character::modify_morale( Character &char_self,  item &food, const int nutr )
{
    time_duration morale_time = 2_hours;
    if( food.has_flag( flag_HOT ) && food.has_flag( flag_EATEN_HOT ) ) {
        morale_time = 3_hours;
        int clamped_nutr = std::max( 5, std::min( 20, nutr / 10 ) );
        char_self.add_morale( morale_food_hot, clamped_nutr, 20, morale_time, morale_time / 2 );
    }

    std::pair<int, int> fun = ccb::domains::character::fun_for( char_self,  food );
    if( fun.first < 0 ) {
        char_self.add_morale( morale_food_bad, fun.first, fun.second, morale_time, morale_time / 2, false,
                              food.type );
    } else if( fun.first > 0 ) {
        char_self.add_morale( morale_food_good, fun.first, fun.second, morale_time, morale_time / 2, false,
                              food.type );
    }

    // Morale bonus for eating unspoiled food with chair/table nearby
    // Does not apply to non-ingested consumables like bandages or drugs,
    // nor to drinks.
    if( !food.has_flag( flag_NO_INGEST ) &&
        food.get_comestible()->comesttype != "MED" &&
        food.get_comestible()->comesttype != comesttype_DRINK ) {
        ccb::sim::WorldRuntime *const wr = char_self.world();
        const bool ate_at_table =
            wr != nullptr && wr->active_map_context() != nullptr &&
            ccb::domains::maps::has_nearby_chair( wr->current_map(), char_self.pos_bub( wr->current_map() ),
                    1 ) &&
            ccb::domains::maps::has_nearby_table( wr->current_map(), char_self.pos_bub( wr->current_map() ),
                    1 );
        if( ate_at_table ) {
            if( char_self.has_trait( trait_TABLEMANNERS ) ) {
                ccb::domains::character::rem_morale( char_self,  morale_ate_without_table );
                if( !ccb::domains::items::rotten( food ) ) {
                    char_self.add_morale( morale_ate_with_table, 3, 3, 3_hours, 2_hours, true );
                }
            } else if( !ccb::domains::items::rotten( food ) ) {
                char_self.add_morale( morale_ate_with_table, 1, 1, 3_hours, 2_hours, true );
            }
        } else {
            if( char_self.has_trait( trait_TABLEMANNERS ) ) {
                ccb::domains::character::rem_morale( char_self,  morale_ate_with_table );
                char_self.add_morale( morale_ate_without_table, -2, -4, 3_hours, 2_hours, true );
            }
        }
    }

    if( food.has_flag( flag_HIDDEN_HALLU ) ) {
        if( char_self.has_trait( trait_SPIRITUAL ) ) {
            char_self.add_morale( morale_food_good, 36, 72, 2_hours, 1_hours, false );
        } else {
            char_self.add_morale( morale_food_good, 18, 36, 1_hours, 30_minutes, false );
        }
    }

    const bool food_is_human_flesh = ccb::domains::items::has_vitamin( food,
                                     vitamin_human_flesh_vitamin ) ||
                                     ( food.has_flag( flag_STRICT_HUMANITARIANISM ) &&
                                       !char_self.has_flag( json_flag_STRICT_HUMANITARIAN ) );
    if( food_is_human_flesh ) {
        modify_morale_human_flesh( char_self, food );
    }

    modify_morale_predator_and_allergies( char_self, food );
}
