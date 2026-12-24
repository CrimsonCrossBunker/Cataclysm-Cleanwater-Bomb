#include "domains/items/item_consumption.h"
#include "domains/character/consumption_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/items/item_components.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

static const bionic_id bio_faulty_grossfood( "bio_faulty_grossfood" );
static const bionic_id bio_taste_blocker( "bio_taste_blocker" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_flu( "flu" );
static const json_character_flag json_flag_BLOODFEEDER( "BLOODFEEDER" );
static const json_character_flag json_flag_CARNIVORE_DIET( "CARNIVORE_DIET" );
static const json_character_flag json_flag_HEMOVORE( "HEMOVORE" );
static const material_id material_all( "all" );
static const trait_id trait_GOURMAND( "GOURMAND" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );
static const trait_id trait_THRESH_BIRD( "THRESH_BIRD" );
static const trait_id trait_THRESH_CATTLE( "THRESH_CATTLE" );
static const trait_id trait_THRESH_FELINE( "THRESH_FELINE" );
static const trait_id trait_THRESH_LUPINE( "THRESH_LUPINE" );
static const trait_id trait_THRESH_MOUSE( "THRESH_MOUSE" );
static const trait_id trait_THRESH_RABBIT( "THRESH_RABBIT" );
static const trait_id trait_THRESH_RAT( "THRESH_RAT" );
static const vitamin_id vitamin_bac( "BAC" );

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
        ccb::domains::items::has_any_vitamin( comest,  consumption_detail::carnivore_blacklist() ) ) {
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
            if( mat.first != material_all && !it.made_of( mat.first ) ) {
                continue;
            }
            const std::map<vitamin_id, double> &mat_vit_map = mat.second;
            for( auto &vit : res ) {
                auto vit_factor = mat_vit_map.find( vit.first );
                if( vit_factor != mat_vit_map.end() ) {
                    vit.second *= vit_factor->second;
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
    const npc dummy;
    return ccb::domains::character::compute_effective_nutrients( dummy,  comest );
}

// Calculate the nutrients that the given character would receive from consuming
// the given item, taking into account the item components and the character's
// traits.
// This is used by item display, making actual nutrition available to character.
nutrients ccb::domains::character::compute_effective_nutrients( const Character &char_self,
        const item &comest )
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
                nutrients component_value = ccb::domains::character::compute_effective_nutrients( char_self,
                                            component );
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
std::pair<nutrients, nutrients> ccb::domains::character::compute_nutrient_range(
    const Character &char_self,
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
                ccb::domains::character::compute_nutrient_range( char_self,  component_option.type, rec_cache,
                        our_extra_flags );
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
std::pair<nutrients, nutrients> ccb::domains::character::compute_nutrient_range(
    const Character &char_self,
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
        std::tie( this_min, this_max ) = ccb::domains::character::compute_nutrient_range( char_self,
                                         result_it, rec, rec_cache, extra_flags );
        min_nutr.min_in_place( this_min );
        max_nutr.max_in_place( this_max );
    }

    return { min_nutr, max_nutr };

}

int ccb::domains::character::nutrition_for( const Character &char_self,  const item &comest )
{
    // Note: This will round down to zero for super-low-calorie foods
    return ccb::domains::character::compute_effective_nutrients( char_self,
            comest ).kcal() / islot_comestible::kcal_per_nutr;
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

std::pair<int, int> ccb::domains::character::fun_for( const Character &char_self,
        const item &comest, bool ignore_already_ate )
{
    if( !comest.is_comestible() ) {
        return std::pair<int, int>( 0, 0 );
    }

    // As float to avoid rounding too many times
    float fun = ccb::domains::items::get_comestible_fun( comest );
    // Food doesn't taste as good when you're sick
    if( ( char_self.has_effect( effect_common_cold ) || char_self.has_effect( effect_flu ) ) &&
        fun > 0 ) {
        fun /= 3;
    }
    // Rotten food should be pretty disgusting
    const float relative_rot = ccb::domains::items::get_relative_rot( comest );
    if( relative_rot > 1.0f && !char_self.has_trait( trait_SAPROPHAGE ) &&
        !char_self.has_trait( trait_SAPROVORE ) ) {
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
    if( char_self.has_flag( json_flag_BLOODFEEDER ) && !comest.has_flag( flag_HEMOVORE_FUN ) &&
        fun > 0 ) {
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

time_duration ccb::domains::character::vitamin_rate( const Character &char_self,
        const vitamin_id &vit )
{
    time_duration res = vit.obj().rate();

    for( const auto &m : ccb::domains::character::get_functioning_mutations( char_self ) ) {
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
        const float strength_factor = 1.0f + ( char_self.get_str_base() - 8 ) * 0.07f;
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

std::map<vitamin_id, int> ccb::domains::character::effect_vitamin_mod( const Character &char_self,
        const std::map<vitamin_id, int> &vits )
{
    std::vector<std::pair<vitamin_id, float>> mods;
    // Yuck!
    // Construct mods, for easy iteration over to modify vitamins
    for( const std::pair<const efftype_id, std::map<bodypart_id, effect>> &elem :
         char_self.get_effects_map() ) {
        for( const std::pair<const bodypart_id, effect> &veffect : elem.second ) {
            const bool reduced = char_self.resists_effect( veffect.second );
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
    const int initial_qty = it->second;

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

    const int final_qty = it->second;
    if( final_qty != initial_qty ) {
        ccb::domains::character::notify_conditions_changed( *this );
    }
    return final_qty;
}

void ccb::domains::character::vitamins_mod( Character &char_self,
        const std::map<vitamin_id, int> &vitamins )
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

int ccb::domains::character::get_daily_vitamin( const Character &char_self,  const vitamin_id &vit,
        bool actual )
{
    if( options_manager::get_option<bool>( char_self.world() != nullptr ? char_self.world()->options() :
                                           nullptr,
                                           "NO_VITAMINS" ) &&
        vit->type() == vitamin_type::VITAMIN ) {
        return 0;
    }

    const auto &v = char_self.metabolism().daily_vitamins.find( vit );
    // we didn't find it
    if( v == char_self.metabolism().daily_vitamins.end() ) {
        return 0;
    }
    // if we should get the guess or the real value
    return actual ? v->second.second : v->second.first;
}

void ccb::domains::character::reset_daily_vitamin( Character &char_self,  const vitamin_id &vit )
{
    if( options_manager::get_option<bool>( char_self.world() != nullptr ? char_self.world()->options() :
                                           nullptr,
                                           "NO_VITAMINS" ) &&
        vit->type() == vitamin_type::VITAMIN ) {
        return;
    }

    char_self.metabolism().daily_vitamins[vit] = { 0, 0 };
}

void ccb::domains::character::vitamin_set( Character &char_self,  const vitamin_id &vit, int qty )
{
    auto v = char_self.metabolism().vitamin_levels.find( vit );
    if( v == char_self.metabolism().vitamin_levels.end() ) {
        v = char_self.metabolism().vitamin_levels.emplace( vit, 0 ).first;
    }
    char_self.vitamin_mod( vit, qty - v->second );
}
