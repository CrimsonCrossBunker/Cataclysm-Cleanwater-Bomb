#include "character_action_guard.h"
#include "item_consumption.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include <player_activity.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "addiction.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "color.h"
#include "contents_change_handler.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h"
#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flag.h"
#include "flat_set.h"
#include "domains/game/sim_world.h"
#include "sim/world/world_runtime.h"
#include "game_constants.h"
#include "item.h"
#include "item_category.h"
#include "item_components.h"
#include "item_location.h"
#include "item_tname.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "pickup.h"
#include "pimpl.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "stomach.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "visitable.h"
#include "vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "player_control.h"

static const std::string comesttype_DRINK( "DRINK" );
static const std::string comesttype_FOOD( "FOOD" );

static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );

static const addiction_id addiction_amphetamine( "amphetamine" );
static const addiction_id addiction_caffeine( "caffeine" );
static const addiction_id addiction_cocaine( "cocaine" );
static const addiction_id addiction_crack( "crack" );

static const bionic_id bio_faulty_grossfood( "bio_faulty_grossfood" );
static const bionic_id bio_syringe( "bio_syringe" );
static const bionic_id bio_taste_blocker( "bio_taste_blocker" );

static const character_modifier_id character_modifier_liquid_consume_mod( "liquid_consume_mod" );
static const character_modifier_id character_modifier_solid_consume_mod( "solid_consume_mod" );

static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_foodpoison( "foodpoison" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_hunger_engorged( "hunger_engorged" );
static const efftype_id effect_hunger_famished( "hunger_famished" );
static const efftype_id effect_hunger_full( "hunger_full" );
static const efftype_id effect_hunger_near_starving( "hunger_near_starving" );
static const efftype_id effect_hunger_starving( "hunger_starving" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const efftype_id effect_visuals( "visuals" );

static const flag_id json_flag_ALLERGEN_CHEESE( "ALLERGEN_CHEESE" );
static const flag_id json_flag_ALLERGEN_EGG( "ALLERGEN_EGG" );
static const flag_id json_flag_ALLERGEN_MEAT( "ALLERGEN_MEAT" );
static const flag_id json_flag_ALLERGEN_MILK( "ALLERGEN_MILK" );
static const flag_id json_flag_ANIMAL_PRODUCT( "ANIMAL_PRODUCT" );
static const flag_id json_flag_MARLOSS( "MARLOSS" );

static const item_category_id item_category_chems( "chems" );

static const itype_id itype_apparatus( "apparatus" );
static const itype_id itype_dab_pen_on( "dab_pen_on" );
static const itype_id itype_syringe( "syringe" );

static const json_character_flag json_flag_BLOODFEEDER( "BLOODFEEDER" );
static const json_character_flag json_flag_CANNIBAL( "CANNIBAL" );
static const json_character_flag json_flag_CANNOT_CONSUME_DRUGS( "CANNOT_CONSUME_DRUGS" );
static const json_character_flag json_flag_CARNIVORE_DIET( "CARNIVORE_DIET" );
static const json_character_flag json_flag_HEMOVORE( "HEMOVORE" );
static const json_character_flag json_flag_HERBIVORE_DIET( "HERBIVORE_DIET" );
static const json_character_flag json_flag_IMMUNE_SPOIL( "IMMUNE_SPOIL" );
static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_NUMB( "NUMB" );
static const json_character_flag json_flag_PARAIMMUNE( "PARAIMMUNE" );
static const json_character_flag json_flag_PRED1( "PRED1" );
static const json_character_flag json_flag_PRED2( "PRED2" );
static const json_character_flag json_flag_PRED3( "PRED3" );
static const json_character_flag json_flag_PRED4( "PRED4" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const json_character_flag json_flag_SKIP_HEALTH( "SKIP_HEALTH" );
static const json_character_flag json_flag_SPIRITUAL( "SPIRITUAL" );
static const json_character_flag json_flag_STRICT_HUMANITARIAN( "STRICT_HUMANITARIAN" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );

static const material_id material_all( "all" );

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

static const mtype_id mon_player_blob( "mon_player_blob" );

static const mutation_category_id mutation_category_URSINE( "URSINE" );

static const skill_id skill_cooking( "cooking" );
static const skill_id skill_survival( "survival" );

static const species_id species_HUMAN( "HUMAN" );

static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_ALCMET( "ALCMET" );
static const trait_id trait_AMORPHOUS( "AMORPHOUS" );
static const trait_id trait_ANTIFRUIT( "ANTIFRUIT" );
static const trait_id trait_ANTIJUNK( "ANTIJUNK" );
static const trait_id trait_ANTIWHEAT( "ANTIWHEAT" );
static const trait_id trait_BLOOD_DRINKER( "BLOOD_DRINKER" );
static const trait_id trait_EATDEAD( "EATDEAD" );
static const trait_id trait_EATHEALTH( "EATHEALTH" );
static const trait_id trait_GOURMAND( "GOURMAND" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_LIGHTWEIGHT( "LIGHTWEIGHT" );
static const trait_id trait_MARLOSS_AVOID( "MARLOSS_AVOID" );
static const trait_id trait_MEATARIAN( "MEATARIAN" );
static const trait_id trait_M_DEPENDENT( "M_DEPENDENT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_PICKYEATER( "PICKYEATER" );
static const trait_id trait_PROBOSCIS( "PROBOSCIS" );
static const trait_id trait_PROJUNK( "PROJUNK" );
static const trait_id trait_PROJUNK2( "PROJUNK2" );
static const trait_id trait_RUMINANT( "RUMINANT" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );
static const trait_id trait_STIMBOOST( "STIMBOOST" );
static const trait_id trait_TABLEMANNERS( "TABLEMANNERS" );
static const trait_id trait_THRESH_BIRD( "THRESH_BIRD" );
static const trait_id trait_THRESH_CATTLE( "THRESH_CATTLE" );
static const trait_id trait_THRESH_FELINE( "THRESH_FELINE" );
static const trait_id trait_THRESH_LUPINE( "THRESH_LUPINE" );
static const trait_id trait_THRESH_MOUSE( "THRESH_MOUSE" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_THRESH_PLANT( "THRESH_PLANT" );
static const trait_id trait_THRESH_RABBIT( "THRESH_RABBIT" );
static const trait_id trait_THRESH_RAT( "THRESH_RAT" );
static const trait_id trait_THRESH_URSINE( "THRESH_URSINE" );
static const trait_id trait_TOLERANCE( "TOLERANCE" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_VEGAN( "VEGAN" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );

static const vitamin_id vitamin_bread_allergen( "bread_allergen" );
static const vitamin_id vitamin_egg_allergen( "egg_allergen" );
static const vitamin_id vitamin_fruit_allergen( "fruit_allergen" );
static const vitamin_id vitamin_human_flesh_vitamin( "human_flesh_vitamin" );
static const vitamin_id vitamin_junk_allergen( "junk_allergen" );
static const vitamin_id vitamin_meat_allergen( "meat_allergen" );
static const vitamin_id vitamin_milk_allergen( "milk_allergen" );
static const vitamin_id vitamin_nut_allergen( "nut_allergen" );
static const vitamin_id vitamin_veggy_allergen( "veggy_allergen" );
static const vitamin_id vitamin_wheat_allergen( "wheat_allergen" );
static const vitamin_id vitamin_ethanol( "ethanol" );
static const vitamin_id vitamin_bac( "BAC" );

// note: cannot use constants from flag.h (e.g. flag_ALLERGEN_VEGGY) here, as they
// might be uninitialized at the time these const arrays are created
static const std::array<vitamin_id, 5> carnivore_blacklist {{
        vitamin_veggy_allergen, vitamin_fruit_allergen,
        vitamin_wheat_allergen, vitamin_nut_allergen,
        vitamin_bread_allergen
    }};

static const std::array<vitamin_id, 2> herbivore_blacklist{ {
        vitamin_meat_allergen, vitamin_egg_allergen
    }};

// TODO: Move pizza scraping here.
static int compute_default_effective_kcal( const item &comest, const Character &you,
        const cata::flat_set<flag_id> &extra_flags = {} )
{
    if( !comest.get_comestible() ) {
        return 0;
    }

    // As float to avoid rounding too many times
    float kcal = comest.get_comestible()->default_nutrition_read_only().kcal();

    // Many raw foods give less calories, as your body has expends more energy digesting them.
    bool cooked = comest.has_flag( flag_COOKED ) || extra_flags.count( flag_COOKED );
    if( comest.has_flag( flag_RAW ) && !cooked ) {
        kcal *= 0.75f;
    }

    if( you.has_flag( json_flag_CARNIVORE_DIET ) && comest.has_flag( flag_CARNIVORE_OK ) &&
        ccb::domains::items::has_any_vitamin( comest,  carnivore_blacklist ) ) {
        // TODO: Comment pizza scrapping
        kcal *= 0.5f;
    }

    const float relative_rot = ccb::domains::items::get_relative_rot( comest );
    // Saprophages get full nutrition from rotting food
    if( relative_rot > 1.0f && !you.has_trait( trait_SAPROPHAGE ) ) {
        // everyone else only gets a portion of the nutrition
        // Scaling linearly from 100% at just-rotten to 0 at halfway-rotten-away
        const float rottedness = clamp( 2 * relative_rot - 2.0f, 0.1f, 1.0f );
        kcal *= ( 1.0f - rottedness );
    }

    kcal = you.enchantment_cache->modify_value( enchant_vals::mod::KCAL, kcal );
    kcal = std::max( 0.0f, kcal );

    return static_cast<int>( kcal );
}

// Compute default effective vitamins for an item, taking into account player
// traits, but not components of the item.
static std::map<vitamin_id, int> compute_default_effective_vitamins(
    const item &it, const Character &you )
{
    if( !it.get_comestible() ) {
        return {};
    }

    std::map<vitamin_id, int> res = it.get_comestible()->default_nutrition_read_only().vitamins();

    // for actual vitamins convert RDA to a internal value
    for( std::pair<const vitamin_id, int> &vit : res ) {
        if( vit.first->type() != vitamin_type::VITAMIN ) {
            continue;
        }
        vit.second = vit.first->RDA_to_default( vit.second );
    }

    for( const trait_id &trait : ccb::domains::character::get_functioning_mutations( you ) ) {
        const mutation_branch &mut = trait.obj();
        // make sure to iterate over every material defined for vitamin absorption
        // TODO: put this loop into a function and utilize it again for bionics
        for( const auto &mat : mut.vitamin_absorb_multi ) {
            // this is where we are able to check if the food actually is changed by the trait
            if( mat.first == material_all || it.made_of( mat.first ) ) {
                const std::map<vitamin_id, double> &mat_vit_map = mat.second;
                for( auto &vit : res ) {
                    auto vit_factor = mat_vit_map.find( vit.first );
                    if( vit_factor != mat_vit_map.end() ) {
                        vit.second *= vit_factor->second;
                    }
                }
            }
        }
    }
    for( std::pair<const vitamin_id, int> &vit : res ) {
        vit.second = you.enchantment_cache->modify_value( enchant_vals::mod::VITAMIN_ABSORB_MOD,
            vit.second );
        vit.second = std::max( 0, vit.second );
    }
    return res;
}

// Calculate the effective nutrients for a given item, taking
// into account character traits but not item components.
static nutrients compute_default_effective_nutrients( const item &comest,
        const Character &you, const cata::flat_set<flag_id> &extra_flags = {} )
{
    nutrients ret;
    // Multiply by 1000 to get it in calories
    ret.calories = compute_default_effective_kcal( comest, you, extra_flags ) * 1000;
    for( const std::pair<const vitamin_id, int> &vit :  compute_default_effective_vitamins( comest,
            you ) ) {
        ret.set_vitamin( vit.first, vit.second );
    }
    return ret;
}

extern nutrients default_character_compute_effective_nutrients( const item &comest )
{
    static npc dummy;
    return ccb::domains::character::compute_effective_nutrients( dummy,  comest );
}

// Calculate the nutrients that the given character would receive from consuming
// the given item, taking into account the item components and the character's
// traits.
// This is used by item display, making actual nutrition available to character.
nutrients ccb::domains::character::compute_effective_nutrients( const Character &char_self,  const item &comest )
{
    if( !comest.is_comestible() ) {
        return {};
    }

    // if item has food components, will derive calories from that instead.
    if( !comest.components.empty() && !comest.has_flag( flag_NUTRIENT_OVERRIDE ) &&
        ccb::domains::items::made_of_any_food_components( comest,  true ) ) {
        nutrients tally{};
        if( comest.recipe_charges == 0 ) {
            // Avoid division by zero
            return tally;
        }
        for( const item_components::type_vector_pair &tvp : comest.components ) {
            for( const item &component : tvp.second ) {
                nutrients component_value = ccb::domains::character::compute_effective_nutrients( char_self,  component );
                if( component.count_by_charges() ) {
                    component_value *= component.charges;
                }
                if( component.has_flag( flag_BYPRODUCT ) ) {
                    tally -= component_value;
                } else {
                    tally += component_value;
                }
            }
        }
        return tally / comest.recipe_charges;
    } else {
        return compute_default_effective_nutrients( comest, char_self );
    }
}

// Calculate range of nutrients obtainable for a given item when crafted via
// the given recipe
std::pair<nutrients, nutrients> ccb::domains::character::compute_nutrient_range( const Character &char_self, 
    const item &comest, const recipe_id &recipe_i,
    std::map<recipe_id, std::pair<nutrients, nutrients>> &rec_cache,
    const cata::flat_set<flag_id> &extra_flags )
{
    if( !comest.is_comestible() ) {
        return {};
    }

    // if item has components, will derive calories from that instead.
    if( comest.has_flag( flag_NUTRIENT_OVERRIDE ) ) {
        nutrients result = compute_default_effective_nutrients( comest, char_self );
        return { result, result };
    }

    auto cache_it = rec_cache.find( recipe_i );
    if( cache_it != rec_cache.end() ) {
        return cache_it->second;
    }

    nutrients tally_min;
    nutrients tally_max;

    const recipe &rec = *recipe_i;

    cata::flat_set<flag_id> our_extra_flags = extra_flags;

    if( rec.hot_result() ) {
        our_extra_flags.insert( flag_COOKED );
    }

    const requirement_data &requirements = rec.simple_requirements();
    const requirement_data::alter_item_comp_vector &component_requirements =
        requirements.get_components();

    for( const std::vector<item_comp> &component_options : component_requirements ) {
        nutrients this_min;
        nutrients this_max;
        bool first = true;
        for( const item_comp &component_option : component_options ) {
            std::pair<nutrients, nutrients> component_option_range =
                ccb::domains::character::compute_nutrient_range( char_self,  component_option.type, rec_cache, our_extra_flags );
            component_option_range.first *= component_option.count;
            component_option_range.second *= component_option.count;

            if( first ) {
                std::tie( this_min, this_max ) = component_option_range;
                first = false;
            } else {
                this_min.min_in_place( component_option_range.first );
                this_max.max_in_place( component_option_range.second );
            }
        }
        tally_min += this_min;
        tally_max += this_max;
    }

    std::vector<item> byproducts = rec.create_byproducts( 1, calendar::now( char_self.world() ) );
    for( const item &byproduct : byproducts ) {
        nutrients byproduct_nutr = compute_default_effective_nutrients( byproduct, char_self );
        tally_min -= byproduct_nutr;
        tally_max -= byproduct_nutr;
    }

    int count = rec.makes_amount();
    rec_cache[recipe_i] = { tally_min / count, tally_max / count };
    return rec_cache[recipe_i];
}

// Calculate the range of nutrients possible for a given item across all
// possible recipes
std::pair<nutrients, nutrients> ccb::domains::character::compute_nutrient_range( const Character &char_self, 
    const itype_id &comest_id,
    std::map<recipe_id, std::pair<nutrients, nutrients>> &rec_cache,
    const cata::flat_set<flag_id> &extra_flags )
{
    const itype *comest = item::find_type( comest_id );
    if( !comest->comestible ) {
        return {};
    }

    item comest_it( comest, calendar::now( char_self.world() ) );
    if( comest->count_by_charges() ) {
        comest_it.charges = 1;
    }
    // The default nutrients are always a possibility
    nutrients min_nutr = compute_default_effective_nutrients( comest_it, char_self, extra_flags );

    if( comest->has_flag( flag_NUTRIENT_OVERRIDE ) ||
        recipe_dict.is_item_on_loop( comest->get_id() ) ) {
        return { min_nutr, min_nutr };
    }

    nutrients max_nutr = min_nutr;

    for( const recipe_id &rec : comest->recipes ) {
        nutrients this_min;
        nutrients this_max;

        item result_it( rec->result() );
        if( result_it.typeId() != comest_it.typeId() ) {
            debugmsg( "When creating recipe result expected %s, got %s\n",
                      comest_it.typeId().str(), result_it.typeId().str() );
        }
        std::tie( this_min, this_max ) = ccb::domains::character::compute_nutrient_range( char_self,  result_it, rec, rec_cache, extra_flags );
        min_nutr.min_in_place( this_min );
        max_nutr.max_in_place( this_max );
    }

    return { min_nutr, max_nutr };

}

int ccb::domains::character::nutrition_for( const Character &char_self,  const item &comest )
{
    // Note: This will round down to zero for super-low-calorie foods
    return ccb::domains::character::compute_effective_nutrients( char_self,  comest ).kcal() / islot_comestible::kcal_per_nutr;
}

namespace
{
float apply_food_monotony_penalty( const Character &char_self, const item &comest, float fun )
{
    const itype_id food_canonical = comest.get_comestible()->eats_like.is_empty()
                                    ? comest.typeId()
                                    : comest.get_comestible()->eats_like;
    for( const consumption_event &event : char_self.metabolism().consumption_history ) {
        if( event.time <= calendar::now( char_self.world() ) - 2_days ) {
            continue;
        }
        // Exact same type and recipe variant
        bool dominated = event.type_id == comest.typeId() &&
                         event.component_hash == ccb::domains::items::make_component_hash( comest );
        // Same eats_like group (different type, skip component_hash)
        if( !dominated ) {
            const itype_id ev_canonical = event.type_id->comestible &&
                                          !event.type_id->comestible->eats_like.is_empty()
                                          ? event.type_id->comestible->eats_like
                                          : event.type_id;
            dominated = ev_canonical == food_canonical;
        }
        if( dominated ) {
            fun -= comest.get_comestible()->monotony_penalty;
            // This effect can't drop fun below 0, unless the food has the right flag.
            // 0 is the lowest we'll go, no need to keep looping.
            if( fun <= 0 && !comest.has_flag( flag_NEGATIVE_MONOTONY_OK ) ) {
                return 0;
            }
        }
    }
    return fun;
}
} // namespace

std::pair<int, int> ccb::domains::character::fun_for( const Character &char_self,  const item &comest, bool ignore_already_ate )
{
    if( !comest.is_comestible() ) {
        return std::pair<int, int>( 0, 0 );
    }

    // As float to avoid rounding too many times
    float fun = ccb::domains::items::get_comestible_fun( comest );
    // Food doesn't taste as good when you're sick
    if( ( char_self.has_effect( effect_common_cold ) || char_self.has_effect( effect_flu ) ) && fun > 0 ) {
        fun /= 3;
    }
    // Rotten food should be pretty disgusting
    const float relative_rot = ccb::domains::items::get_relative_rot( comest );
    if( relative_rot > 1.0f && !char_self.has_trait( trait_SAPROPHAGE ) && !char_self.has_trait( trait_SAPROVORE ) ) {
        const float rottedness = clamp( 2 * relative_rot - 2.0f, 0.1f, 1.0f );
        // Three effects:
        // penalty for rot goes from -2 to -20
        // bonus for tasty food drops from 90% to 0%
        // disgusting food unfun increases from 110% to 200%
        fun -= rottedness * 10;
        if( fun > 0 ) {
            fun *= ( 1.0f - rottedness );
        } else {
            fun *= ( 1.0f + rottedness );
        }
    }

    // Food is less enjoyable when eaten too often.
    if( !ignore_already_ate && ( fun > 0 || comest.has_flag( flag_NEGATIVE_MONOTONY_OK ) ) ) {
        fun = apply_food_monotony_penalty( char_self, comest, fun );
    }

    float fun_max = fun < 0 ? fun * 6.0f : fun * 3.0f;
    if( comest.has_flag( flag_EATEN_COLD ) && comest.has_flag( flag_COLD ) ) {
        if( fun > 0 ) {
            fun *= 2;
        } else {
            fun = 1;
            fun_max = 5;
        }
    }

    if( comest.has_flag( flag_MELTS ) && !comest.has_flag( flag_FROZEN ) ) {
        if( fun > 0 ) {
            fun *= 0.5;
        } else {
            // Melted freezable food tastes 25% worse than frozen freezable food.
            // Frozen freezable food... say that 5 times fast
            fun *= 1.25;
        }
    }

    if( ( comest.has_flag( flag_LUPINE ) && char_self.has_trait( trait_THRESH_LUPINE ) ) ||
        ( comest.has_flag( flag_CATTLE ) && char_self.has_trait( trait_THRESH_CATTLE ) ) ||
        ( comest.has_flag( flag_RABBIT ) && char_self.has_trait( trait_THRESH_RABBIT ) ) ||
        ( comest.has_flag( flag_MOUSE ) && char_self.has_trait( trait_THRESH_MOUSE ) ) ||
        ( comest.has_flag( flag_RAT ) && char_self.has_trait( trait_THRESH_RAT ) ) ||
        ( comest.has_flag( flag_BIRD ) && char_self.has_trait( trait_THRESH_BIRD ) ) ||
        ( comest.has_flag( flag_FELINE ) && char_self.has_trait( trait_THRESH_FELINE ) ) ) {
        if( fun < 0 ) {
            fun = -fun;
            fun /= 2;
        }
        if( fun == 0 ) {
            fun = 2;
        }
    }

    // Cooked blood is OK, but it's really better raw
    // This is automatically handled by raw blood having negative fun
    if( comest.has_flag( flag_HEMOVORE_FUN ) ) {
        if( char_self.has_flag( json_flag_BLOODFEEDER ) ) {
            if( fun <= 0 ) {
                fun += 25;
            } else {
                fun *= 1.2;
            }
        } else if( char_self.has_flag( json_flag_HEMOVORE ) ) {
            if( fun <= 0 ) {
                fun += 13;
            } else {
                fun *= 1.1;
            }
        }
    }

    // This cherry soda's just not the same...
    if( char_self.has_flag( json_flag_BLOODFEEDER ) && !comest.has_flag( flag_HEMOVORE_FUN ) && fun > 0 ) {
        fun *= 0.5;
    }

    if( char_self.has_trait( trait_GOURMAND ) ) {
        if( fun < -1 ) {
            fun_max = fun;
            fun /= 2;
        } else if( fun > 0 ) {
            fun_max *= 3;
            fun = fun * 3 / 2;
        }
    }

    if( char_self.has_bionic( bio_faulty_grossfood ) && comest.is_food() ) {
        fun -= 13;
    }

    if( fun < 0 && ccb::domains::character::has_active_bionic( char_self,  bio_taste_blocker ) &&
        char_self.get_power_level() > units::from_kilojoule( static_cast<std::int64_t>( std::abs(
                    ccb::domains::items::get_comestible_fun( comest ) ) ) ) ) {
        fun = 0;
    }

    return { static_cast< int >( fun ), static_cast< int >( fun_max ) };
}

time_duration Character::vitamin_rate( const vitamin_id &vit ) const
{
    time_duration res = vit.obj().rate();

    for( const auto &m : ccb::domains::character::get_functioning_mutations( *this ) ) {
        const mutation_branch &mut = m.obj();
        auto iter = mut.vitamin_rates.find( vit );
        if( iter != mut.vitamin_rates.end() && iter->second != 0_turns ) {
            if( res != 0_turns ) {
                const float recip_vit = 1 / to_turns<float>( res ) + 1 / to_turns<float>( iter->second );
                res = recip_vit == 0 ? 0_turns : time_duration::from_turns( 1 / recip_vit );
            } else {
                res = iter->second;
            }
        }
    }

    // Stronger characters metabolize blood alcohol faster, mirroring the
    // strength-based shortening of the legacy drunk duration.
    if( vit == vitamin_bac ) {
        const float strength_factor = 1.0f + ( get_str_base() - 8 ) * 0.07f;
        if( strength_factor > 0.0f && res > 0_turns ) {
            res = time_duration::from_turns( to_turns<int>( res ) / strength_factor );
        }
    }

    return res;
}

void ccb::domains::character::clear_vitamins( Character &char_self )
{
    char_self.metabolism().vitamin_levels.clear();
    char_self.metabolism().daily_vitamins.clear();
    for( const vitamin &vit : vitamin::all() ) {
        char_self.metabolism().vitamin_levels[vit.id] = 0;
        char_self.metabolism().daily_vitamins[vit.id] = { 0, 0 };
    }
}

std::map<vitamin_id, int> Character::effect_vitamin_mod( const std::map<vitamin_id, int> &vits )
{
    std::vector<std::pair<vitamin_id, float>> mods;
    // Yuck!
    // Construct mods, for easy iteration over to modify vitamins
    for( const std::pair<const efftype_id, std::map<bodypart_id, effect>> &elem : *effects ) {
        for( const std::pair<const bodypart_id, effect> &veffect : elem.second ) {
            const bool reduced = resists_effect( veffect.second );
            for( const vitamin_applied_effect &rate_mod : veffect.second.vit_effects( reduced ) ) {
                if( !rate_mod.absorb_mult ) {
                    continue;
                }
                mods.emplace_back( rate_mod.vitamin, *rate_mod.absorb_mult );
            }
        }
    }

    std::map<vitamin_id, int> ret = vits;
    for( std::pair<const vitamin_id, int> &value : ret ) {
        for( const std::pair<vitamin_id, float> &mod : mods ) {
            if( value.first == mod.first ) {
                value.second *= mod.second;
            }
        }
    }

    return ret;
}

int Character::vitamin_mod( const vitamin_id &vit, int qty )
{
    if( !vit.is_valid() ) {
        debugmsg( "Vitamin with id %s does not exist, and cannot be modified", vit.str() );
        return 0;
    }
    // What's going on here? Emplace returns either an iterator to the inserted
    // item or, if it already exists, an iterator to the (unchanged) extant item
    // (Okay, technically it returns a pair<iterator, bool>, the iterator is what we want)
    auto it = metabolism_.vitamin_levels.emplace( vit, 0 ).first;
    const vitamin &v = *it->first;

    if( qty > 0 ) {
        it->second = std::min( it->second + qty, v.max() );
        ccb::domains::character::update_vitamins( *this,  vit );

        // update the daily trackers too while here
        // prevent overflow
        constexpr int daily_vitamins_max = std::numeric_limits<int>::max();
        if( daily_vitamins_max - metabolism_.daily_vitamins[vit].second >= qty ) {
            metabolism_.daily_vitamins[vit].second += qty;
        } else {
            metabolism_.daily_vitamins[vit].second = daily_vitamins_max;
        }

    } else if( qty < 0 ) {
        const int old_qty = it->second;
        it->second = std::max( it->second + qty, v.min() );
        ccb::domains::character::update_vitamins( *this,  vit );
        // Only material that actually existed can decay into another vitamin.
        // Deficiency values below zero are bookkeeping, not stored substance,
        // and the last unit at zero must still produce its decay products.
        const int decayed_qty = std::max( old_qty, 0 ) - std::max( it->second, 0 );
        if( decayed_qty > 0 ) {
            for( const std::pair<vitamin_id, int> &dcy : v.decays_into() ) {
                vitamin_mod( dcy.first, dcy.second * decayed_qty );
            }
        }
    }

    return it->second;
}

void ccb::domains::character::vitamins_mod( Character &char_self,  const std::map<vitamin_id, int> &vitamins )
{
    if( ccb::domains::character::needs_food( char_self ) ) {
        for( const std::pair<const vitamin_id, int> &vit : vitamins ) {
            char_self.vitamin_mod( vit.first, vit.second );
        }
    }
}

int Character::vitamin_get( const vitamin_id &vit ) const
{
    if( options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "NO_VITAMINS" ) &&
        vit->type() == vitamin_type::VITAMIN ) {
        return 0;
    }

    const auto &v = metabolism_.vitamin_levels.find( vit );
    return v != metabolism_.vitamin_levels.end() ? v->second : 0;
}

int Character::get_daily_vitamin( const vitamin_id &vit, bool actual ) const
{
    if( options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "NO_VITAMINS" ) &&
        vit->type() == vitamin_type::VITAMIN ) {
        return 0;
    }

    const auto &v = metabolism_.daily_vitamins.find( vit );
    // we didn't find it
    if( v == metabolism_.daily_vitamins.end() ) {
        return 0;
    }
    // if we should get the guess or the real value
    return actual ? v->second.second : v->second.first;
}

void Character::reset_daily_vitamin( const vitamin_id &vit )
{
    if( options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "NO_VITAMINS" ) &&
        vit->type() == vitamin_type::VITAMIN ) {
        return;
    }

    metabolism_.daily_vitamins[vit] = { 0, 0 };
}

void Character::vitamin_set( const vitamin_id &vit, int qty )
{
    auto v = metabolism_.vitamin_levels.find( vit );
    if( v == metabolism_.vitamin_levels.end() ) {
        v = metabolism_.vitamin_levels.emplace( vit, 0 ).first;
    }
    vitamin_mod( vit, qty - v->second );
}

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
    const float effective_hunger = ( char_self.get_hunger() + char_self.get_starvation() ) * 100.0f / std::max( 50,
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

namespace
{
std::optional<ret_val<edible_rating>> check_can_eat_tools_and_drugs(
    const Character &char_self, const item &food, const islot_comestible &comest )
{
    const use_function *consume_drug = food.type->get_use( "consume_drug" );

    if( consume_drug != nullptr ) { //its a drug)
        if( char_self.has_flag( json_flag_CANNOT_CONSUME_DRUGS ) ) {
            return ret_val<edible_rating>::make_failure( _( "That would have no effect on you." ) );
        }
        if( char_self.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
            return ret_val<edible_rating>::make_failure( _( "You cannot use that while shapeshifted." ) );
        }
        const std::map<itype_id, int> *tools_needed = consume_drug->get_actor_ptr()->drug_tools_needed();
        if( tools_needed != nullptr ) {
            for( const auto &tool : *tools_needed ) {
                const bool has = item::count_by_charges( tool.first )
                                 ? char_self.has_charges( tool.first, ( tool.second == -1 ) ? 1 : tool.second )
                                 : char_self.has_amount( tool.first, 1 );
                if( !has ) {
                    return ret_val<edible_rating>::make_failure( NO_TOOL,
                            string_format( _( "You need a %s to consume that!" ),
                                           item::nname( tool.first ) ) );
                }
            }
        }
    }

    const use_function *smoking = food.type->get_use( "SMOKING" );
    if( smoking != nullptr ) {
        std::optional<std::string> litcig = iuse::can_smoke( char_self );
        if( litcig.has_value() ) {
            return ret_val<edible_rating>::make_failure( NO_TOOL, _( litcig.value_or( "" ) ) );
        }
    }

    if( !comest.tool.is_null() ) {
        const bool has = item::count_by_charges( comest.tool )
                         ? char_self.has_charges( comest.tool, 1 )
                         : char_self.has_amount( comest.tool, 1 );
        if( !has ) {
            return ret_val<edible_rating>::make_failure( NO_TOOL,
                    string_format( _( "You need a %s to consume that!" ),
                                   item::nname( comest.tool ) ) );
        }
    }
    return std::nullopt;
}

ret_val<edible_rating> check_can_eat_diet_traits(
    const Character &char_self, const item &food, bool drinkable )
{
    // Here's why PROBOSCIS is such a negative trait.
    if( char_self.has_trait( trait_PROBOSCIS ) && !( drinkable || food.is_medication() ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION, _( "Ugh, you can't drink that!" ) );
    }

    if( char_self.has_flag( json_flag_CARNIVORE_DIET ) &&
        ccb::domains::character::compute_effective_nutrients( char_self, food ).kcal() > 0 &&
        ccb::domains::items::has_any_vitamin( food, carnivore_blacklist ) &&
        !food.has_flag( flag_CARNIVORE_OK ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "Eww.  Inedible plant stuff!" ) );
    }

    if( ( char_self.has_flag( json_flag_HERBIVORE_DIET ) || char_self.has_trait( trait_RUMINANT ) ) &&
        ccb::domains::items::has_any_vitamin( food, herbivore_blacklist ) ) {
        // Like non-cannibal, but more strict!
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "The thought of eating that makes you feel sick." ) );
    }
    const std::array<flag_id, 6> vegan_blacklist {{
            json_flag_ALLERGEN_MEAT, json_flag_ALLERGEN_EGG,
            json_flag_ALLERGEN_MILK, json_flag_ANIMAL_PRODUCT,
            json_flag_ALLERGEN_CHEESE, flag_URSINE_HONEY
        }};
    if( char_self.has_trait( trait_VEGAN ) &&
        food.has_any_flag( vegan_blacklist ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You're still not going to eat animal products." ) );
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( !ccb::domains::items::made_of_any( food, mut.obj().can_only_eat ) &&
            !mut.obj().can_only_eat.empty() ) {
            return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION, _( "You can't eat this." ) );
        }
    }

    if( char_self.has_trait( trait_PICKYEATER ) && !( drinkable || food.is_medication() ) &&
        ccb::domains::character::fun_for( char_self, food ).first < 0 &&
        !char_self.has_effect( effect_hunger_near_starving ) &&
        !char_self.has_effect( effect_hunger_starving ) &&
        !char_self.has_effect( effect_hunger_famished ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You deserve better food than this." ) );
    }

    if( char_self.has_trait( trait_PICKYEATER ) && drinkable && !food.is_medication() &&
        ccb::domains::character::fun_for( char_self, food ).first < 0 && char_self.get_thirst() < 240 ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You are not going to drink this." ) );
    }

    return ret_val<edible_rating>::make_success();
}
} // namespace

ret_val<edible_rating> ccb::domains::character::can_eat( const Character &char_self,  const item &food )
{
    if( !food.is_comestible() ) {
        return ret_val<edible_rating>::make_failure( _( "That doesn't look edible." ) );
    }

    const auto &comest = food.get_comestible();

    if( food.has_flag( flag_INEDIBLE ) ) {
        bool has_compatible_mutation =
            ( food.has_flag( flag_CATTLE ) && char_self.has_trait( trait_THRESH_CATTLE ) ) ||
            ( food.has_flag( flag_FELINE ) && char_self.has_trait( trait_THRESH_FELINE ) ) ||
            ( food.has_flag( flag_LUPINE ) && char_self.has_trait( trait_THRESH_LUPINE ) ) ||
            ( food.has_flag( flag_RABBIT ) && char_self.has_trait( trait_THRESH_RABBIT ) ) ||
            ( food.has_flag( flag_MOUSE ) && char_self.has_trait( trait_THRESH_MOUSE ) ) ||
            ( food.has_flag( flag_RAT ) && char_self.has_trait( trait_THRESH_RAT ) ) ||
            ( food.has_flag( flag_BIRD ) && char_self.has_trait( trait_THRESH_BIRD ) );
        if( !has_compatible_mutation ) {
            return ret_val<edible_rating>::make_failure( _( "That doesn't look edible to you." ) );
        }
        if( !food.has_flag( flag_CATTLE ) && !food.has_flag( flag_FELINE ) &&
            !food.has_flag( flag_LUPINE ) && !food.has_flag( flag_BIRD ) ) {
            return ret_val<edible_rating>::make_failure( _( "That doesn't look edible." ) );
        }
    }

    if( food.is_craft() ) {
        return ret_val<edible_rating>::make_failure( _( "That doesn't look edible in its current form." ) );
    }

    if( food.has_own_flag( flag_DIRTY ) ) {
        return ret_val<edible_rating>::make_failure(
                   _( "This is full of dirt after being on the ground." ) );
    }

    const bool eat_verb  = food.has_flag( flag_USE_EAT_VERB );
    const bool edible    = eat_verb ||  comest->comesttype == comesttype_FOOD;
    const bool drinkable = !eat_verb && comest->comesttype == comesttype_DRINK;

    // TODO: This condition occurs way too often. Unify it.
    // update Sep. 26 2018: this apparently still occurs way too often. yay!
    if( char_self.is_underwater() &&
        ( ( !char_self.has_trait( trait_WATERSLEEP ) && !char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) ||
          ( ( char_self.has_trait( trait_WATERSLEEP ) || char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) && drinkable ) ) ) {
        return ret_val<edible_rating>::make_failure( _( "You can't do that while underwater." ) );
    }

    if( edible || drinkable ) {
        // Consumption EOCs run too late to refuse the food without ingesting it.
        if( food.has_flag( json_flag_MARLOSS ) ) {
            if( char_self.rejects_marloss_food() ) {
                return ret_val<edible_rating>::make_failure( _( "That doesn't look edible to you." ) );
            }
            if( char_self.has_trait( trait_MARLOSS_AVOID ) ) {
                return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                        _( "After what happened that last time?  Nuh-uh.  You're not eating that alien poison." ) );
            }
            if( char_self.has_trait( trait_THRESH_MYCUS ) ) {
                return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                        _( "we no longer require this scaffolding.  we reserve it for other uses." ) );
            }
        }
        // For all those folks who loved eating Marloss berries.  D:< mwuhahaha
        if( char_self.has_trait( trait_M_DEPENDENT ) && !food.has_flag( flag_MYCUS_OK ) ) {
            return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                    _( "We can't eat that.  It's not right for us." ) );
        }
    }
    if( food.has_own_flag( flag_FROZEN ) && !food.has_flag( flag_EDIBLE_FROZEN ) &&
        !food.has_flag( flag_MELTS ) ) {
        if( edible ) {
            return ret_val<edible_rating>::make_failure(
                       _( "It's frozen solid.  You must defrost it before you can eat it." ) );
        }
        if( drinkable ) {
            return ret_val<edible_rating>::make_failure( _( "You can't drink it while it's frozen." ) );
        }
    }

    if( const std::optional<ret_val<edible_rating>> tool_res =
            check_can_eat_tools_and_drugs( char_self, food, *comest ) ) {
        return *tool_res;
    }

    return check_can_eat_diet_traits( char_self, food, drinkable );
}

ret_val<edible_rating> ccb::domains::character::will_eat( const Character &char_self,  const item &food, bool interactive )
{
    ret_val<edible_rating> ret = ccb::domains::character::can_eat( char_self,  food );
    if( !ret.success() ) {
        if( interactive ) {
            char_self.add_msg_if_player( m_info, "%s", ret.c_str() );
        }
        return ret;
    }

    // exit early as we've already tested everything in can_eat
    if( !food.is_comestible() ) {
        return ret_val<edible_rating>::make_success();
    }

    std::vector<ret_val<edible_rating>> consequences;
    const auto add_consequence = [&consequences]( const std::string & msg, edible_rating code ) {
        consequences.emplace_back( ret_val<edible_rating>::make_failure( code, msg ) );
    };

    const bool saprophage = char_self.has_trait( trait_SAPROPHAGE );
    const auto &comest = food.get_comestible();

    // To avoid hardcoding a check for mutant_toxin we instead iterate all vitamin types.
    // Break this out into its own function?
    ccb::sim::WorldRuntime *const wr = char_self.world();
    for( const vitamin &v : vitamin::all() ) {
        if( v.type() == vitamin_type::TOXIN ) {
            if( ccb::domains::items::has_vitamin( food,  v.id ) &&
                ( !( wr != nullptr && wr->controls() != nullptr ?
                     wr->controls()->controlled( char_self ) : char_self.has_native_player_control() ) ||
                  ( wr != nullptr && wr->primary_character() != nullptr &&
                    &char_self == &wr->player() &&
                    wr->distractions().distraction_toxin_food ) ) ) {
                // NOTE: Purely visual information. Nausea is not actually a symptom of consuming mutant toxin.
                add_consequence( _( "This is disgusting!" ), NAUSEA );
            }
        }
    }

    if( ccb::domains::items::rotten( food ) ) {
        const bool saprovore = char_self.has_trait( trait_SAPROVORE );
        if( !saprophage && !saprovore ) {
            add_consequence( _( "This is rotten and smells awful!" ), ROTTEN );
        }
    }

    const bool carnivore = char_self.has_flag( json_flag_CARNIVORE_DIET );
    const bool food_is_human_flesh = ccb::domains::items::has_vitamin( food,  vitamin_human_flesh_vitamin ) ||
                                     ( food.has_flag( flag_STRICT_HUMANITARIANISM ) &&
                                       !char_self.has_flag( json_flag_STRICT_HUMANITARIAN ) );
    if( ( food_is_human_flesh && ccb::domains::character::empathizes_with_species( char_self,  species_HUMAN ) ) &&
        ( !food.has_flag( flag_HEMOVORE_FUN ) || ( !char_self.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
        add_consequence( _( "The thought of eating human flesh makes you feel sick." ), CANNIBALISM );
    }

    if( food.get_comestible()->parasites > 0 && !food.has_flag( flag_NO_PARASITES ) &&
        !char_self.has_flag( json_flag_PARAIMMUNE ) && !saprophage && !char_self.has_trait( trait_SAPROVORE ) &&
        ( !food.has_flag( flag_HEMOVORE_FUN ) ||
          ( !char_self.has_flag( json_flag_HEMOVORE ) && !char_self.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
        add_consequence( string_format( _( "Consuming this %s probably isn't very healthy." ),
                                        food.tname() ),
                         PARASITES );
    }

    const bool edible = comest->comesttype == comesttype_FOOD || food.has_flag( flag_USE_EAT_VERB );

    if( edible && char_self.has_effect( effect_nausea ) ) {
        add_consequence( _( "You still feel nauseous and will probably puke it all up again." ), NAUSEA );
    }

    if( ( ccb::domains::character::allergy_type( char_self,  food ) != morale_type::NULL_ID() ) || ( carnivore &&
            food.has_flag( flag_ALLERGEN_JUNK ) &&
            !food.has_flag( flag_CARNIVORE_OK ) ) ) {
        add_consequence( _( "Your stomach won't be happy (allergy)." ), ALLERGY );
    }

    if( saprophage && edible && !ccb::domains::items::rotten( food ) && !food.has_flag( flag_FERTILIZER ) ) {
        // Note: We're allowing all non-solid "food". This includes drugs
        // Hard-coding fertilizer for now - should be a separate flag later
        //~ No, we don't eat "rotten" food. We eat properly aged food, like a normal person.
        //~ Semantic difference, but greatly facilitates people being proud of their character.
        add_consequence( _( "Your stomach won't be happy (not rotten enough)." ), ALLERGY_WEAK );
    }

    units::volume in_stomach_volume =
        food.volume( false, false, 1 ) * ccb::domains::character::compute_effective_food_volume_ratio( char_self,  food );
    if( food.is_food() &&
        ( char_self.metabolism().stomach.would_be_engorged_with( char_self, in_stomach_volume, ccb::domains::character::has_calorie_deficit( char_self ) ) ||
          char_self.has_effect( effect_hunger_full ) || char_self.has_effect( effect_hunger_engorged ) ) ) {
        if( edible ) {
            add_consequence( _( "You're full already and will be forcing yourself to eat." ), TOO_FULL );
        } else {
            add_consequence( _( "You're full already and will be forcing yourself to drink." ), TOO_FULL );
        }
    }

    if( !consequences.empty() ) {
        if( !interactive ) {
            return consequences.front();
        }
        std::string req;
        for( const auto &elem : consequences ) {
            req += elem.str() + "\n";
        }

        const bool eat_verb  = food.has_flag( flag_USE_EAT_VERB );
        std::string food_tame = food.tname();
        const nc_color food_color = ccb::domains::items::color_in_inventory( food, &char_self );
        if( eat_verb || comest->comesttype == comesttype_FOOD ) {
            req += string_format( _( "Eat your %s anyway?" ), colorize( food_tame, food_color ) );
        } else if( !eat_verb && comest->comesttype == comesttype_DRINK ) {
            req += string_format( _( "Drink your %s anyway?" ), colorize( food_tame, food_color ) );
        } else {
            req += string_format( _( "Consume your %s anyway?" ), colorize( food_tame, food_color ) );
        }

        if( !ccb::sim::prompts::confirm_gameplay_yn( "consumption::will_eat", req ) ) {
            return consequences.front();
        }
    }
    // All checks ended, it's edible (or we're pretending it is)
    return ret_val<edible_rating>::make_success();
}

namespace
{
void emit_eat_consumption_message( Character &you, const item &food, bool amorphous,
                                   bool drinkable, bool chew, bool spoiled )
{
    if( amorphous ) {
        you.add_msg_player_or_npc( _( "You assimilate your %s." ), _( "<npcname> assimilates a %s." ),
                                   food.tname() );
    } else if( drinkable ) {
        if( ( you.world() != nullptr && you.world()->controls() != nullptr ?
              you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
            ccb::domains::character::schizo_symptoms( you, 50 ) &&
            !spoiled && ccb::domains::items::goes_bad( food ) && !you.has_trait( trait_SAPROVORE ) ) {
            const std::string tname = food.tname( 1,
                                                  tname::segment_bitset( tname::default_tname_bits & ~( 1ULL << static_cast<size_t>
                                                      ( tname::segments::FOOD_STATUS ) ) ) );

            you.add_msg_if_player( m_bad, _( "Ick, this %s (rotten) doesn't taste so good…" ), tname );
            you.add_msg_if_player( _( "You drink your %s (rotten)." ), tname );
        } else {
            you.add_msg_player_or_npc( _( "You drink your %s." ), _( "<npcname> drinks a %s." ),
                                       food.tname() );
        }
    } else if( chew ) {
        if( ( you.world() != nullptr && you.world()->controls() != nullptr ?
              you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
            ccb::domains::character::schizo_symptoms( you, 50 ) &&
            !spoiled && ccb::domains::items::goes_bad( food ) && !you.has_trait( trait_SAPROVORE ) ) {
            const std::string tname = food.tname( 1,
                                                  tname::segment_bitset( tname::default_tname_bits & ~( 1ULL << static_cast<size_t>
                                                      ( tname::segments::FOOD_STATUS ) ) ) );
            you.add_msg_if_player( m_bad, _( "Ick, this %s (rotten) doesn't taste so good…" ), tname );
            you.add_msg_if_player( _( "You eat your %s (rotten)." ), tname );
        } else {
            you.add_msg_player_or_npc( _( "You eat your %s." ), _( "<npcname> eats a %s." ),
                                       food.tname() );
        }
    }
}

void apply_eat_post_effects( Character &you, const item &food, bool will_vomit )
{
    if( item::find_type( food.get_comestible()->tool )->tool ) {
        // Tools like lighters get used
        you.use_charges( food.get_comestible()->tool, 1 );
    }

    if( ccb::domains::character::has_active_bionic( you, bio_taste_blocker ) &&
        ccb::domains::items::get_comestible_fun( food ) < 0 &&
        you.get_power_level() > units::from_kilojoule( static_cast<std::int64_t>( std::abs(
                    ccb::domains::items::get_comestible_fun( food ) ) ) ) ) {
        ccb::domains::character::mod_power_level( you, units::from_kilojoule( static_cast<std::int64_t>
                ( ccb::domains::items::get_comestible_fun( food ) ) ) );
    }

    if( food.has_flag( flag_FUNGAL_VECTOR ) && !you.has_trait( trait_M_IMMUNE ) ) {
        you.add_effect( effect_fungus, 1_turns, true );
    }

    // The fun changes for these effects are applied in fun_for().
    if( food.has_flag( flag_MUSHY ) ) {
        you.add_msg_if_player( m_bad,
                               _( "You try to ignore its mushy texture, but it leaves you with an awful aftertaste." ) );
    }
    if( ccb::domains::items::get_comestible_fun( food ) > 0 ) {
        if( you.has_effect( effect_common_cold ) ) {
            you.add_msg_if_player( m_bad, _( "You can't taste much of anything with this cold." ) );
        }
        if( you.has_effect( effect_flu ) ) {
            you.add_msg_if_player( m_bad, _( "You can't taste much of anything with this flu." ) );
        }
    }

    // Chance to become parasitised
    if( !will_vomit && !you.has_flag( json_flag_PARAIMMUNE ) ) {
        if( food.get_comestible()->parasites > 0 && !food.has_flag( flag_NO_PARASITES ) &&
            ccb::sim::random::chance( you.world(),  food.get_comestible()->parasites ) &&
            ( !food.has_flag( flag_HEMOVORE_FUN ) ||
              ( !you.has_flag( json_flag_HEMOVORE ) && !you.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
            switch( ccb::sim::random::range( you.world(),  0, 3 ) ) {
                case 0:
                    if( !you.has_trait( trait_EATHEALTH ) ) {
                        you.add_effect( effect_tapeworm, 1_turns, true );
                    }
                    break;
                case 1:
                    if( !you.has_trait( trait_ACIDBLOOD ) ) {
                        you.add_effect( effect_bloodworms, 1_turns, true );
                    }
                    break;
                case 2:
                    you.add_effect( effect_brainworms, 1_turns, true );
                    break;
                case 3:
                    you.add_effect( effect_paincysts, 1_turns, true );
            }
        }
    }

    for( const std::pair<const diseasetype_id, float> &elem : food.get_comestible()->contamination ) {
        if( rng_float( you.world(),  0, 100 ) < elem.second ) {
            ccb::domains::character::expose_to_disease( you, elem.first );
        }
    }

    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::character_eats_item>( you.getID(), food.typeId() );
    }

    if( will_vomit ) {
        you.vomit();
    }
}
} // namespace

/** Eat a comestible.
*   @return true if item consumed.
*/
static bool eat( item &food, Character &you, bool force )
{
    if( !food.is_food() ) {
        return false;
    }

    const auto ret = force ? ccb::domains::character::can_eat( you,
        food ) : ccb::domains::character::will_eat( you,
            food, ( you.world() != nullptr &&
                    you.world()->controls() != nullptr ? you.world()->controls()->controlled(
                        you ) : you.has_native_player_control() ) );
    if( !ret.success() ) {
        return false;
    }

    // Note: the block below assumes we decided to eat it
    // No coming back from here

    if( food.is_container() ) {
        ccb::domains::items::spill_contents( food,  you );
    }

    const bool hibernate = you.has_active_mutation( trait_HIBERNATE );
    const int nutr = ccb::domains::character::nutrition_for( you,  food );
    const int quench = food.get_comestible()->quench;
    const bool spoiled = ccb::domains::items::rotten( food );

    // The item is solid food
    const bool chew = food.get_comestible()->comesttype == comesttype_FOOD ||
                      food.has_flag( flag_USE_EAT_VERB );
    // This item is a drink and not a solid food (and not a thick soup)
    const bool drinkable = !chew && food.get_comestible()->comesttype == comesttype_DRINK;
    // If neither of the above is true then it's a drug and shouldn't get mealtime penalty/bonus

    if( hibernate &&
        ( you.get_hunger() > -60 && you.get_thirst() > -60 ) &&
        ( you.get_hunger() - nutr < -60 || you.get_thirst() - quench < -60 ) ) {
        you.add_msg_if_player(
            _( "You've begun stockpiling calories and liquid for hibernation.  You get the feeling that you should prepare for bed, just in case, but… you're hungry again, and you could eat a whole week's worth of food RIGHT NOW." ) );
    }

    const bool will_vomit = you.metabolism().stomach.stomach_remaining( you ) < food.volume() &&
                            ccb::sim::random::range( you.world(),
                                    units::to_milliliter( you.metabolism().stomach.capacity( you ) ) / 2,
                                    units::to_milliliter( you.metabolism().stomach.contains() ) ) > units::to_milliliter(
                                you.metabolism().stomach.capacity( you ) );
    const bool saprophage = you.has_trait( trait_SAPROPHAGE );
    if( spoiled && !saprophage ) {
        you.add_msg_if_player( m_bad, _( "Ick, this %s doesn't taste so good…" ), food.tname() );
        if( !you.has_flag( json_flag_IMMUNE_SPOIL ) ) {
            you.add_effect( effect_foodpoison, ccb::sim::random::range( you.world(),  6_minutes,
                            ( nutr + 1 ) * 6_minutes ) );
        }
    } else if( spoiled && saprophage ) {
        you.add_msg_if_player( m_good, _( "Mmm, this %s tastes delicious…" ), food.tname() );
    }
    if( !ccb::domains::character::consume_effects( you,  food ) ) {
        return false;
    }
    if( food.count_by_charges() ) {
        ccb::domains::items::mod_charges( food,  -1 );
    }

    const bool amorphous = you.has_trait( trait_AMORPHOUS );

    // If it's poisonous... poison us.
    // TODO: Move this to a flag
    if( food.poison > 0 &&
        !you.has_trait( trait_EATDEAD ) ) {
        if( food.poison >= ccb::sim::random::range( you.world(),  2, 4 ) ) {
            you.add_effect( effect_poison, food.poison * 10_minutes );
        }

        you.add_effect( effect_foodpoison, food.poison * 30_minutes );
    }

    if( food.has_flag( flag_HIDDEN_HALLU ) ) {
        if( !you.has_effect( effect_hallu ) ) {
            you.add_effect( effect_hallu, 6_hours );
        }
    }

    emit_eat_consumption_message( you, food, amorphous, drinkable, chew, spoiled );
    apply_eat_post_effects( you, food, will_vomit );

    you.metabolism().consumption_history.emplace_back( food, calendar::now( you.world() ) );
    // Clean out consumption_history so it doesn't get bigger than needed.
    while( you.metabolism().consumption_history.front().time < calendar::now( you.world() ) - 2_days ) {
        you.metabolism().consumption_history.pop_front();
    }

    you.body_state().recoil = MAX_RECOIL;

    return true;
}

void ccb::domains::character::modify_health( Character &char_self,  const islot_comestible &comest )
{
    const int effective_health = comest.healthy;
    // Effectively no cap on health modifiers from food and meds
    const int health_cap = 200;
    char_self.mod_daily_health( effective_health, effective_health >= 0 ? health_cap : -health_cap );
}

void ccb::domains::character::modify_sensitive( Character &char_self,  const islot_comestible &comest )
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

void ccb::domains::character::modify_stimulation( Character &char_self,  const islot_comestible &comest )
{
    if( comest.stim == 0 ) {
        return;
    }
    const int current_stim = char_self.get_stim();
    if( ( std::abs( comest.stim ) * 3 ) > std::abs( current_stim ) ) {
        char_self.mod_stim( comest.stim );
    } else {
        comest.stim > 0 ? char_self.mod_stim( std::max( comest.stim / 2, 1 ) ) : char_self.mod_stim( std::min( comest.stim / 2,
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

void ccb::domains::character::modify_sleepiness( Character &char_self,  const islot_comestible &comest )
{
    char_self.mod_sleepiness( -comest.sleepiness_mod );
}

void ccb::domains::character::modify_addiction( Character &char_self,  const islot_comestible &comest )
{
    for( const std::pair<const addiction_id, int> &add : comest.addictions ) {
        char_self.add_addiction( add.first, add.second );
        if( !add.first.is_null() && add.first->get_craving_morale() != morale_type::NULL_ID() ) {
            char_self.rem_morale( add.first->get_craving_morale() );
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
            char_self.add_msg_if_player( m_bad, _( "Your stomach begins gurgling and you feel bloated and ill." ) );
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
                char_self.add_msg_if_player( m_bad, _( "Your stomach begins gurgling and you feel bloated and ill." ) );
                char_self.add_morale( morale_no_digest, -25, -125, 30_minutes, 24_minutes );
            }
        }
    }
    const bool chew = food.get_comestible()->comesttype == comesttype_FOOD ||
                      food.has_flag( flag_USE_EAT_VERB );
    if( !ccb::domains::items::rotten( food ) && chew && char_self.has_trait( trait_SAPROPHAGE ) ) {
        // It's OK to *drink* things that haven't rotted.  Alternative is to ban water.  D:
        char_self.add_msg_if_player( m_bad, _( "Your stomach begins gurgling and you feel bloated and ill." ) );
        char_self.add_morale( morale_no_digest, -75, -400, 30_minutes, 24_minutes );
    }
    if( food.has_flag( flag_URSINE_HONEY ) && ( !char_self.crossed_threshold() ||
            char_self.has_trait( trait_THRESH_URSINE ) ) &&
        char_self.body_state().mutation_category_level[mutation_category_URSINE] > 20 ) {
        int honey_fun = std::min( char_self.body_state().mutation_category_level[mutation_category_URSINE] /
                                  5, 20 );
        if( honey_fun < 10 ) {
            char_self.add_msg_if_player( m_good, _( "You find the sweet taste of honey surprisingly palatable." ) );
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
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &here = wr->current_map();
        if( ccb::domains::maps::has_nearby_chair( here,  char_self.pos_bub(), 1 ) && ccb::domains::maps::has_nearby_table( here,  char_self.pos_bub(), 1 ) ) {
            if( char_self.has_trait( trait_TABLEMANNERS ) ) {
                char_self.rem_morale( morale_ate_without_table );
                if( !ccb::domains::items::rotten( food ) ) {
                    char_self.add_morale( morale_ate_with_table, 3, 3, 3_hours, 2_hours, true );
                }
            } else if( !ccb::domains::items::rotten( food ) ) {
                char_self.add_morale( morale_ate_with_table, 1, 1, 3_hours, 2_hours, true );
            }
        } else {
            if( char_self.has_trait( trait_TABLEMANNERS ) ) {
                char_self.rem_morale( morale_ate_with_table );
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

    const bool food_is_human_flesh = ccb::domains::items::has_vitamin( food,  vitamin_human_flesh_vitamin ) ||
                                     ( food.has_flag( flag_STRICT_HUMANITARIANISM ) &&
                                       !char_self.has_flag( json_flag_STRICT_HUMANITARIAN ) );
    if( food_is_human_flesh ) {
        modify_morale_human_flesh( char_self, food );
    }

    modify_morale_predator_and_allergies( char_self, food );
}

// Used when determining stomach fullness from eating.
double ccb::domains::character::compute_effective_food_volume_ratio( const Character &char_self,  const item &food )
{
    const nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( char_self,  food );
    units::mass food_weight = ( food.weight() / std::max( 1, food.count() ) );
    double ratio = 1.0f;
    if( units::to_gram( food_weight ) != 0 ) {
        ratio = std::max( static_cast<double>( food_nutrients.kcal() ) / units::to_gram( food_weight ),
                          1.0 );
        if( ratio > 3.0f ) {
            ratio = std::sqrt( 3 * ratio );
        }
    }
    return ratio;
}

// Separate the water volume from the food, as that gets absorbed and used as water.
// If the remaining dry volume of the food is less dense than water, crunch it down to a density equal to water.
// These maths are made easier by the fact that 1 g = 1 mL. Thanks, metric system.
std::pair<units::volume, units::volume> ccb::domains::character::masticated_volume( const Character & /*char_self*/, const item &food )
{
    units::volume water_vol = food.get_comestible()->quench * 5_ml;
    units::mass water_weight = units::from_gram( units::to_milliliter( water_vol ) );
    // handle the division by zero exception when the food count is 0 with std::max()
    units::mass food_dry_weight = food.weight() / std::max( 1, food.count() ) - water_weight;
    units::volume food_dry_volume = food.volume() / std::max( 1, food.count() ) - water_vol;

    // Should not return minus volume.
    if( units::to_milliliter( food_dry_volume ) <= 0 ) {
        return { water_vol, 0_ml };
    }

    if( units::to_gram( food_dry_weight ) > 0 &&
        units::to_gram( food_dry_weight ) < units::to_milliliter( food_dry_volume ) ) {
        food_dry_volume = units::from_milliliter( units::to_gram( food_dry_weight ) );
    }

    return { water_vol, food_dry_volume };
}

// Used when displaying effective food satiation values.
int ccb::domains::character::compute_calories_per_effective_volume( const Character &char_self,  const item &food,
        const nutrients *nutrient /* = nullptr */ )
{
    /* Understanding how Calories Per Effective Volume are calculated requires a dive into the
    stomach fullness source code. Look at issue #44365*/
    int kcalories;
    if( nutrient ) {
        // if given the optional nutrient argument, we will compute kcal based on that. ( Crafting menu ).
        kcalories = nutrient->kcal();
    } else {
        kcalories = ccb::domains::character::compute_effective_nutrients( char_self,  food ).kcal();
    }
    if( kcalories == 0 ) {
        // Quick bail out if it does not cotain any energy.
        return 0;
    }
    units::volume water_volume = ccb::domains::character::masticated_volume( char_self,  food ).first;
    units::volume dry_volume = ccb::domains::character::masticated_volume( char_self,  food ).second;
    // Water is digested more quickly than solid mass, see get_digest_rates().
    // stomach_ratio is 0.278 for a default character, will be higher for mutants.
    const double stomach_ratio = char_self.metabolism().stomach.capacity( char_self ) / ( 36.000 * 250_ml );
    water_volume *= stomach_ratio;
    const double energy_density_ratio = ccb::domains::character::compute_effective_food_volume_ratio( char_self,  food );
    dry_volume *= energy_density_ratio;
    const int effective_volume = dry_volume.value() + water_volume.value();
    if( effective_volume == 0 ) {
        return 2000;
    }
    return std::round( kcalories * 1000 / effective_volume );
}

static void activate_consume_eocs( Character &you, item &target )
{
    const islot_comestible &comest = *target.get_comestible();
    cata::lua_platform::invoke_item_consumption_handler(
        target.typeId().str(), comest.lua_platform_mod,
        comest.lua_platform_consume_handler, you, target );
}

namespace
{
void apply_hibernation_and_slimespawner_effects( Character &char_self,
        const islot_comestible &comest, int nutr )
{
    const bool hibernate = char_self.has_active_mutation( trait_HIBERNATE );
    if( hibernate ) {
        if( ( nutr > 0 && char_self.get_hunger() < -60 ) || ( comest.quench > 0 && char_self.get_thirst() < -60 ) ) {
            // Tell the player what's going on
            char_self.add_msg_if_player( _( "You gorge yourself, preparing to hibernate." ) );
            if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                // 50% chance of the food tiring you
                char_self.mod_sleepiness( nutr );
            }
        }
        if( ( nutr > 0 && char_self.get_hunger() < -200 ) || ( comest.quench > 0 && char_self.get_thirst() < -200 ) ) {
            // Hibernation should cut burn to 60/day
            char_self.add_msg_if_player( _( "You feel stocked for a day or two.  Got your bed all ready and secured?" ) );
            if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                // And another 50%, intended cumulative
                char_self.mod_sleepiness( nutr );
            }
        }

        if( ( nutr > 0 && char_self.get_hunger() < -400 ) || ( comest.quench > 0 && char_self.get_thirst() < -400 ) ) {
            char_self.add_msg_if_player(
                _( "Mmm.  You can still fit some more in… but maybe you should get comfortable and sleep." ) );
            if( !ccb::sim::random::chance( char_self.world(),  3 ) ) {
                // Third check, this one at 66%
                char_self.mod_sleepiness( nutr );
            }
        }
        if( ( nutr > 0 && char_self.get_hunger() < -600 ) || ( comest.quench > 0 && char_self.get_thirst() < -600 ) ) {
            char_self.add_msg_if_player( _( "That filled a hole!  Time for bed…" ) );
            // At this point, you're done.  Schlaf gut.
            char_self.mod_sleepiness( nutr );
        }
    }
    // Moved here and changed a bit - it was too complex
    // Incredibly minor stuff like this shouldn't require complexity
    if( char_self.has_trait( trait_SLIMESPAWNER ) &&
        ( char_self.get_healthy_kcal() < char_self.get_stored_kcal() + 4000 &&
          char_self.get_thirst() - char_self.metabolism().stomach.get_water() / 5_ml < -20 ) &&
        char_self.get_thirst() < 40 ) {
        char_self.add_msg_if_player( m_mixed,
                                     _( "You feel as though you're going to split open!  In a good way?" ) );
        char_self.mod_pain( 5 );
        int numslime = 1;
        ccb::sim::WorldRuntime *const wr = char_self.world();
        for( int i = 0; i < numslime; i++ ) {
            if( wr != nullptr ) {
                if( monster *const slime = ccb::domains::game::place_critter_around(
                                               *wr, mon_player_blob, char_self.pos_bub(), 1 ) ) {
                    slime->friendly = -1;
                }
            }
        }
        char_self.mod_hunger( 40 );
        char_self.mod_thirst( 40 );
        //~ slimespawns have *small voices* which may be the Nice equivalent
        //~ of the Rat King's ALL CAPS invective.  Probably shared-brain telepathy.
        char_self.add_msg_if_player( m_good, _( "hey, you look like me!  let's work together!" ) );
    }
}
} // namespace

bool ccb::domains::character::consume_effects( Character &char_self,  item &food )
{
    if( !food.is_comestible() ) {
        debugmsg( "called Character::consume_effects with non-comestible" );
        return false;
    }

    if( char_self.has_trait( trait_THRESH_PLANT ) && food.type->can_use( "PLANTBLECH" ) ) {
        // Was used to cap nutrition and thirst, but no longer does this
        return false;
    }
    if( ( char_self.has_flag( json_flag_HERBIVORE_DIET ) || char_self.has_trait( trait_RUMINANT ) ) &&
        ccb::domains::items::has_any_vitamin( food,  herbivore_blacklist ) ) {
        // No good can come of this.
        return false;
    }

    const islot_comestible &comest = *food.get_comestible();

    // Rotten food causes health loss
    const float relative_rot = ccb::domains::items::get_relative_rot( food );
    if( relative_rot > 1.0f && !char_self.has_flag( json_flag_IMMUNE_SPOIL ) ) {
        const float rottedness = clamp( 2 * relative_rot - 2.0f, 0.1f, 1.0f );
        // ~-1 health per 1 nutrition at halfway-rotten-away, ~0 at "just got rotten"
        // But always round down
        int h_loss = -rottedness * comest.get_default_nutr();
        char_self.mod_daily_health( h_loss, -200 );
        add_msg_debug( debugmode::DF_FOOD, "%d health from %0.2f%% rotten food", h_loss, rottedness );
    }

    // Used in hibernation messages.
    const int nutr = ccb::domains::character::nutrition_for( char_self,  food );
    const bool skip_health = char_self.has_flag( json_flag_SKIP_HEALTH ) && comest.healthy < 0;
    // We can handle junk just fine
    if( !skip_health ) {
        ccb::domains::character::modify_health( char_self,  comest );
    }
    ccb::domains::character::modify_stimulation( char_self,  comest );
    ccb::domains::character::modify_sensitive( char_self,  comest );
    ccb::domains::character::modify_sleepiness( char_self,  comest );
    ccb::domains::character::modify_addiction( char_self,  comest );
    ccb::domains::character::modify_morale( char_self,  food, nutr );

    apply_hibernation_and_slimespawner_effects( char_self, comest, nutr );

    nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( char_self,  food );
    const units::volume water_vol = ccb::domains::character::masticated_volume( char_self,  food ).first;
    units::volume food_vol = ccb::domains::character::masticated_volume( char_self,  food ).second;
    if( food.count() == 0 ) {
        debugmsg( "Tried to eat food with count of zero." );
        return false;
    }
    units::mass food_weight = ( food.weight() / food.count() );
    const double ratio = ccb::domains::character::compute_effective_food_volume_ratio( char_self,  food );
    food_summary ingested{
        water_vol,
        food_vol * ratio,
        food_nutrients
    };
    add_msg_debug( debugmode::DF_FOOD,
                   "Effective volume: %d (solid) %d (liquid)\n multiplier: %g calories: %d, weight: %d",
                   units::to_milliliter( ingested.solids ), units::to_milliliter( ingested.water ), ratio,
                   food_nutrients.kcal(), units::to_gram( food_weight ) );
    // Maybe move tapeworm to digestion
    if( char_self.has_effect( effect_tapeworm ) ) {
        ingested.nutr /= 2;
    }
    // to do: reduce nutrition by a factor of the amount of muscle to be rebuilt?
    activate_consume_eocs( char_self, food );

    if( char_self.has_trait( trait_ALCMET ) ) {
        // Metabolizing the booze improves the nutritional value; might not be
        // healthy, and still causes thirst problems, though.  Legacy path used
        // the drink's depressant strength; ~8.7 kcal per ml of ethanol matches
        // the old gain for a typical drink.
        const int ethanol_units = food_nutrients.get_vitamin( vitamin_ethanol );
        if( ethanol_units > 0 ) {
            char_self.metabolism().stomach.mod_nutr( -ethanol_units );
        }
    }

    // GET IN MAH BELLY!
    char_self.metabolism().stomach.ingest( ingested, calendar::now( char_self.world() ) );

    if( ingested.water < 0_ml ) {
        char_self.mod_thirst( -units::to_milliliter( ingested.water ) / 5 );
        if( comest.quench < -15 ) {
            char_self.add_msg_if_player( m_bad, _( "You feel thirstier than before you consumed that!" ) );
        }
    }

    // update speculative values
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->primary_character() != nullptr && &char_self == &wr->player() &&
        wr->primary_avatar() != nullptr ) {
        ccb::domains::character::add_ingested_kcal( wr->u(), ingested.nutr.calories / 1000 );
    }
    for( const auto &v : ingested.nutr.vitamins() ) {
        // update the estimated values for daily vitamins
        // actual vitamins happen during digestion
        char_self.metabolism().daily_vitamins[v.first].first += v.second;
    }

    return true;
}

bool ccb::domains::character::can_estimate_rot( const Character &char_self )
{
    return ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,  skill_cooking ) >= 3 ||
           ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,  skill_survival ) >= 4;
}

bool ccb::domains::character::can_consume_as_is( const Character & /*char_self*/, const item &it )
{
    if( it.is_comestible() ) {
        return !it.has_flag( flag_FROZEN ) || it.has_flag( flag_EDIBLE_FROZEN ) ||
               it.has_flag( flag_MELTS );
    }
    return false;
}

item &ccb::domains::character::get_consumable_from( const Character &char_self,  item &it )
{
    item *ret = nullptr;
    it.visit_items( [&]( item * it, item * ) {
        if( ccb::domains::character::can_consume_as_is( char_self,  *it ) ) {
            ret = it;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );

    if( ret != nullptr ) {
        return *ret;
    }

    static item null_comestible;
    // Since it's not const.
    null_comestible = item();
    return null_comestible;
}

time_duration ccb::domains::character::get_consume_time( const Character &char_self,  const item &it )
{
    const int charges = std::max( it.charges, 1 );
    int volume = units::to_milliliter( it.volume() ) / charges;
    if( 0 == volume && it.type ) {
        volume = units::to_milliliter( it.type->volume );
    }
    time_duration time = time_duration::from_seconds( std::max( ( volume /
        5 ), 1 ) );  //Default 5 mL (1 tablespoon) per second
    float consume_time_modifier = 1.0f;//only for food and drinks
    const bool eat_verb = it.has_flag( flag_USE_EAT_VERB );
    const std::string comest_type = it.get_comestible() ? it.get_comestible()->comesttype : "";
    if( eat_verb || comest_type == "FOOD" ) {
        time = time_duration::from_seconds( volume / 5 ); //Eat 5 mL (1 teaspoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value( enchant_vals::mod::CONSUME_TIME_MOD,
            consume_time_modifier );
        consume_time_modifier *= ccb::domains::character::get_modifier( char_self,  character_modifier_solid_consume_mod );
    } else if( !eat_verb && comest_type == "DRINK" ) {
        time = time_duration::from_seconds( volume / 15 ); //Drink 15 mL (1 tablespoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value( enchant_vals::mod::CONSUME_TIME_MOD,
            consume_time_modifier );
        consume_time_modifier *= ccb::domains::character::get_modifier( char_self,  character_modifier_liquid_consume_mod );
    } else if( use_function const *fun = it.type->get_use( "heal" ) ) {
        time = time_duration::from_moves( fun->get_actor_ptr()->healing_move_cost() );
    } else if( it.is_medication() ) {
        const use_function *consume_drug = it.type->get_use( "consume_drug" );
        const use_function *smoking = it.type->get_use( "SMOKING" );
        const use_function *adrenaline_injector = it.type->get_use( "ADRENALINE_INJECTOR" );
        if( consume_drug != nullptr ) { //its a drug
            const std::map<itype_id, int> *tools_needed = consume_drug->get_actor_ptr()->drug_tools_needed();
            if( tools_needed != nullptr &&
                tools_needed->find( itype_syringe ) != tools_needed->end() &&
                char_self.has_bionic( bio_syringe ) ) {
                time = time_duration::from_seconds(
                           15 );//injections with the intradermal needle CBM are much quicker than with a normal syringe
            } else if( tools_needed != nullptr &&
                       tools_needed->find( itype_syringe ) != tools_needed->end() ) {
                time = time_duration::from_minutes( 5 );//sterile injections take 5 minutes
            } else if( tools_needed != nullptr &&
                       ( tools_needed->find( itype_apparatus ) != tools_needed->end() ||
                         tools_needed->find( itype_dab_pen_on ) != tools_needed->end() ) ) {
                time = time_duration::from_seconds( 30 );//smoke a bowl
            } else {
                time = time_duration::from_seconds( 5 );//popping a pill is quick
            }
        } else if( smoking != nullptr ) {
            time = time_duration::from_minutes( 1 );//about five minutes for a cig or joint so 1 minute a charge
        } else if( adrenaline_injector != nullptr ) {
            //epi-pens, and disinfectant are fairly quick
            time = time_duration::from_seconds( 15 );
        } else {
            time = time_duration::from_seconds( 5 ); //probably pills so quick
        }
    } else if( ccb::domains::items::get_category_shallow( it ).get_id() == item_category_chems ) {
        time = time_duration::from_seconds( std::max( ( volume / 15 ),
            1 ) ); //Consume 15 mL (1 tablespoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value( enchant_vals::mod::CONSUME_TIME_MOD,
            consume_time_modifier );
        consume_time_modifier *=  it.made_of_from_type( phase_id::LIQUID ) ?
                                  ccb::domains::character::get_modifier( char_self,  character_modifier_liquid_consume_mod ) :
                                  ccb::domains::character::get_modifier( char_self,  character_modifier_solid_consume_mod );
    }

    // Minimum consumption time, without mutations, is always 1 second.
    time = std::max( 1_seconds, time );

    return time * consume_time_modifier;
}

bool query_consumption_ownership( const item &target, Character &p )
{
    if( !target.is_owned_by( p, true ) ) {
        const std::string thief_mode = p.get_value( "THIEF_MODE" ).str();
        if( thief_mode == "THIEF_HONEST" ) {
            return false;
        } else if( thief_mode != "THIEF_STEAL" ) {
            // Default (THIEF_ASK) - check faction steal_persist
            ccb::sim::WorldRuntime *const wr = p.world();
            faction *owner_fac = ( wr != nullptr && wr->factions() != nullptr ) ?
                                 wr->factions()->get( target.get_owner(), false ) : nullptr;
            if( owner_fac && owner_fac->steal_persist.has_value() ) {
                if( !*owner_fac->steal_persist ) {
                    return false; // NEVER
                }
                // ALWAYS
            } else if( !Pickup::query_thief( wr, target ) ) {
                return false;
            }
        }
    }
    return true;
}

/** Consume medication.
*   @return true if item consumed.
*/
static bool consume_med( item &target, Character &you )
{
    if( !target.is_medication() ) {
        return false;
    }

    const itype_id tool_type = target.get_comestible()->tool;
    const itype *req_tool = item::find_type( tool_type );

    if( req_tool->tool ) {
        if( !( you.has_amount( tool_type, 1 ) &&
               you.has_charges( tool_type, req_tool->tool->charges_per_use ) ) ) {
            you.add_msg_if_player( m_info, _( "You need a %s to consume that!" ), req_tool->nname( 1 ) );
            return false;
        }
        you.use_charges( tool_type, req_tool->tool->charges_per_use );
    }

    int amount_used = 1;
    if( target.type->has_use() ) {
        map *const here = ( you.world() != nullptr && you.world()->active_map_context() != nullptr ) ?
                          &you.world()->current_map() : nullptr;
        amount_used = ( here != nullptr ?
                        target.type->invoke( &you, target, here, you.pos_bub() ) :
                        target.type->invoke( &you, target, you.pos_bub() ) ).value_or( 0 );
        if( amount_used <= 0 ) {
            // Casting use actions register ACT_SPELLCASTING and return 0 to defer
            // consumption.  Returning false here would leave the medication
            // unremoved, and therefore reusable, when it is on the ground or in a
            // vehicle rather than in the character's inventory.  The consume flow
            // removes it from its actual location; the activity's item_location is
            // invalid by then, so it cannot be removed twice.
            if( you.mind().activity.id() != ACT_SPELLCASTING ) {
                return false;
            }
        }
    }

    // TODO: Get the target it was used on
    // Otherwise injecting someone will give us addictions etc.
    if( target.has_flag( flag_NO_INGEST ) ) {
        const islot_comestible &comest = *target.get_comestible();
        // Assume that parenteral meds don't spoil, so don't apply rot
        ccb::domains::character::modify_health( you,  comest );
        ccb::domains::character::modify_stimulation( you,  comest );
        ccb::domains::character::modify_sensitive( you,  comest );
        ccb::domains::character::modify_sleepiness( you,  comest );
        ccb::domains::character::modify_addiction( you,  comest );
        ccb::domains::character::modify_morale( you,  target );
        nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( you,  target );
        for( const auto &vitamin : food_nutrients.vitamins() ) {
            std::map<vitamin_id, int> vitamins;
            vitamins[vitamin.first] = vitamin.second;
            ccb::domains::character::vitamins_mod( you,  you.effect_vitamin_mod( vitamins ) );
        }
        activate_consume_eocs( you, target );
    } else {
        // Take by mouth
        if( !ccb::domains::character::consume_effects( you,  target ) ) {
            activate_consume_eocs( you, target );
        }
    }

    if( target.count_by_charges() ) {
        ccb::domains::items::mod_charges( target,  -amount_used );
    }
    return true;
}

trinary ccb::domains::character::consume( Character &char_self,  item &target, bool force, bool ownership_confirmed )
{
    const character_action_guard lifetime( char_self );
    const auto target_lifetime = target.get_safe_reference();
    if( target.is_null() ) {
        char_self.add_msg_if_player( m_info, _( "You don't have that item." ) );
        return trinary::NONE;
    }
    if( ( !char_self.has_trait( trait_WATERSLEEP ) && !char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) &&
        char_self.cant_do_underwater() ) {
        return trinary::NONE;
    }

    if( target.is_craft() ) {
        char_self.add_msg_if_player( m_info, _( "You can't eat your %s." ), target.tname() );
        if( !( char_self.world() != nullptr &&
               char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                   char_self ) : char_self.has_native_player_control() ) ) {
            debugmsg( "%s tried to eat a %s", char_self.get_name(), target.tname() );
        }
        return trinary::NONE;
    }
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->primary_character() != nullptr && &char_self == &wr->player() &&
        !ownership_confirmed &&
        !query_consumption_ownership( target, char_self ) ) {
        return trinary::NONE;
    }
    if( !lifetime || !target_lifetime ) {
        return trinary::NONE;
    }
    if( ( ( wr != nullptr &&
            wr->controls() != nullptr ? wr->controls()->controlled(
                char_self ) : char_self.has_native_player_control() ) || ownership_confirmed ) &&
        !target.is_owned_by( char_self, true ) ) {
        if( wr != nullptr ) {
            ccb::domains::game::on_witness_theft( *wr, target, char_self );
        }
    }
    if( !lifetime || !target_lifetime ) {
        return trinary::NONE;
    }

    bool consumed = consume_med( target, char_self );
    if( !consumed && lifetime && target_lifetime ) {
        consumed = eat( target, char_self, force );
    }
    if( consumed ) {
        trinary result = !target_lifetime || !target.count_by_charges() || target.charges <= 0 ?
                         trinary::ALL : trinary::SOME;
        if( lifetime && target_lifetime ) {
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::character_consumes_item>( char_self.getID(),
                        target.typeId() );
            }
        }
        if( lifetime && target_lifetime ) {
            char_self.invalidate_weight_carried_cache();
            target.on_contents_changed();
        }
        if( target_lifetime ) {
            result = !target.count_by_charges() || target.charges <= 0 ? trinary::ALL : trinary::SOME;
        }
        return result;
    }

    return trinary::NONE;
}

trinary ccb::domains::character::consume( Character &char_self,  item_location loc, bool force, bool ownership_confirmed )
{
    const character_action_guard lifetime( char_self );
    if( !loc ) {
        debugmsg( "Null loc to consume." );
        return trinary::NONE;
    }
    contents_change_handler handler;
    item &target = *loc;
    trinary result = ccb::domains::character::consume( char_self,  target, force, ownership_confirmed );
    if( !lifetime || !loc ) {
        return result;
    }
    if( result != trinary::NONE ) {
        handler.unseal_pocket_containing( loc );
    }
    if( result == trinary::ALL ) {
        if( loc.where() == item_location::type::character ) {
            char_self.i_rem( loc.get_item() );
        } else {
            loc.remove_item();
        }
    }
    if( lifetime ) {
        handler.handle_by( char_self );
    }
    return result;
}
