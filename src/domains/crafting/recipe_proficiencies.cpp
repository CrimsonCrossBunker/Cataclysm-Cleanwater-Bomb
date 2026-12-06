#include "domains/crafting/recipe.h"

#include "domains/crafting/build_reqs.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <unordered_map>

#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cartesian_product.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/crafting/recipe_split_internal.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/output_text.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/string_id_utils.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"


static const morale_type morale_fun_craft( "morale_fun_craft" );
static const morale_type morale_shitty_craft( "morale_shitty_craft" );

static bool helpers_have_proficiencies( const Character &guy, const proficiency_id &prof )
{
    for( Character *helper : ccb::domains::character::get_crafting_group( guy ) ) {
        if( helper->has_proficiency( prof ) ) {
            return true;
        }
    }
    return false;
}

std::string recipe::required_proficiencies_string( const Character *c ) const
{
    std::vector<proficiency_id> required_profs;

    for( const recipe_proficiency &rec : get_proficiencies() ) {
        if( rec.required ) {
            required_profs.push_back( rec.id );
        }
    }
    std::string required = enumerate_as_string( required_profs.begin(),
    required_profs.end(), [&]( const proficiency_id & id ) {
        nc_color color;
        if( c != nullptr && c->has_proficiency( id ) ) {
            color = c_green;
        } else if( c != nullptr && helpers_have_proficiencies( *c, id ) ) {
            color = c_yellow;
        } else {
            color = c_red;
        }
        return colorize( id->name(), color );
    } );

    return required;
}

namespace
{
struct prof_penalty {
    proficiency_id id;
    float time_mult;
    float skill_penalty;
    bool mitigated = false;
};
} // namespace

static std::string profstring( const prof_penalty &prof,
                               std::string &color,
                               const std::string &name_color = "cyan" )
{
    std::string mitigated_str;
    if( prof.mitigated ) {
        mitigated_str = _( " (Mitigated)" );
    }

    if( prof.time_mult == 1.0f ) {
        return string_format( _( "<color_%s>%s</color> (<color_%s>%.2f\u00a0skill bonus</color>%s)" ),
                              name_color, prof.id->name(), color, prof.skill_penalty, mitigated_str );
    } else if( prof.skill_penalty == 0.0f ) {
        return string_format( _( "<color_%s>%s</color> (<color_%s>%.2fx\u00a0time</color>%s)" ),
                              name_color, prof.id->name(), color, prof.time_mult, mitigated_str );
    }

    return string_format(
               _( "<color_%s>%s</color> (<color_%s>%.2fx\u00a0time, %.2f\u00a0skill bonus</color>%s)" ),
               name_color, prof.id->name(), color, prof.time_mult, prof.skill_penalty, mitigated_str );
}

std::string recipe::used_proficiencies_string( const Character *c ) const
{
    if( c == nullptr ) {
        return { };
    }
    std::vector<prof_penalty> used_profs;

    for( const recipe_proficiency &rec : get_proficiencies() ) {
        if( !rec.required ) {
            if( c->has_proficiency( rec.id ) || helpers_have_proficiencies( *c, rec.id ) )  {
                used_profs.push_back( { rec.id, rec.time_multiplier, rec.skill_penalty} );
            }
        }
    }

    std::string color = "light_green";
    std::string used = enumerate_as_string( used_profs.begin(),
    used_profs.end(), [&]( const prof_penalty & prof ) {
        return profstring( prof, color );
    } );

    return used;
}

std::string recipe::recipe_proficiencies_string() const
{
    std::vector<proficiency_id> profs;

    profs.reserve( proficiencies.size() );
    for( const recipe_proficiency &rec : get_proficiencies() ) {
        profs.push_back( rec.id );
    }
    std::string list = enumerate_as_string( profs.begin(),
    profs.end(), [&]( const proficiency_id & id ) {
        return id->name();
    } );

    return list;
}

std::vector<proficiency_id> recipe::required_proficiencies() const
{
    std::vector<proficiency_id> ret;
    for( const recipe_proficiency &rec : get_proficiencies() ) {
        if( rec.required ) {
            ret.emplace_back( rec.id );
        }
    }
    return ret;
}

bool recipe::character_has_required_proficiencies( const Character &c ) const
{
    for( const proficiency_id &id : required_proficiencies() ) {
        if( !c.has_proficiency( id ) && !helpers_have_proficiencies( c, id ) ) {
            return false;
        }
    }
    return true;
}

std::vector<proficiency_id> recipe::used_proficiencies() const
{
    std::vector<proficiency_id> ret;
    for( const recipe_proficiency &rec : get_proficiencies() ) {
        if( !rec.required ) {
            ret.emplace_back( rec.id );
        }
    }
    return ret;
}

static float get_aided_proficiency_level( const Character &crafter, const proficiency_id &prof )
{
    float max_prof = crafter.get_proficiency_practice( prof );
    for( const Character *helper : ccb::domains::character::get_crafting_group( crafter ) ) {
        max_prof = std::max( max_prof, helper->get_proficiency_practice( prof ) );
    }
    return max_prof;
}

static float proficiency_time_malus( const Character &crafter, const recipe_proficiency &prof,
                                     const book_proficiency_bonuses &books )
{
    if( !crafter.has_proficiency( prof.id )
        && !helpers_have_proficiencies( crafter, prof.id )
        && prof.time_multiplier > 1.0f
      ) {
        double malus = prof.time_multiplier - 1.0;
        malus *= 1.0 - books.time_factor( prof.id );
        double pl = get_aided_proficiency_level( crafter, prof.id );
        // Sigmoid function that mitigates 100% of the time malus as pl approaches 1.0
        // but has little effect at pl < 0.5. See #49198
        malus *= 1.0 - std::pow( 0.5 - 0.5 * std::cos( pl * M_PI ), 2 );
        return static_cast<float>( 1.0 + malus );
    }
    return 1.0f;
}

float recipe::proficiency_time_maluses( const Character &crafter,
                                        const book_proficiency_bonuses &books ) const
{
    if( has_steps() && time > 0 ) {
        // For step recipes, compute as effective ratio from per-step aggregation
        crafting_cost_context ctx{ books, {} };
        return static_cast<float>( time_to_craft_moves( crafter, ctx ) ) /
               static_cast<float>( time );
    }
    float total_malus = 1.0f;
    for( const recipe_proficiency &prof : get_proficiencies() ) {
        total_malus *= proficiency_time_malus( crafter, prof, books );
    }
    return total_malus;
}

float recipe::proficiency_time_maluses_for_step(
    const Character &crafter, const recipe_step &step,
    const book_proficiency_bonuses &books )
{
    float total_malus = 1.0f;
    for( const recipe_proficiency &prof : step.proficiencies ) {
        total_malus *= proficiency_time_malus( crafter, prof, books );
    }
    return total_malus;
}

double recipe::step_budget_moves( const Character &guy, size_t step_idx, int batch,
                                  const crafting_cost_context &ctx,
                                  recipe_time_flag flags ) const
{
    cata_assert( step_idx < steps_.size() );
    const recipe_step &s = steps_[step_idx];
    double t = s.time;
    if( ( flags & recipe_time_flag::ignore_proficiencies ) != recipe_time_flag::ignore_proficiencies ) {
        t *= proficiency_time_maluses_for_step( guy, s, ctx.books );
    }
    if( step_idx < ctx.tool_speeds.size() ) {
        t *= ctx.tool_speeds[step_idx];
    }
    return s.batch_info.apply( t, batch );
}

float best_quality_speed_modifier( const temp_crafting_inventory &inv,
                                   const Character &crafter,
                                   const quality_id &qual, int level )
{
    bool found = false;
    float best = 1.0f;
    inv.visit_items( [&]( item * e, item * ) {
        // Crafter-aware: a charged quality otherwise resolves through the avatar.
        if( provider_quality_level( *e, qual, &crafter, false ) >= level ) {
            float s = ccb::domains::items::get_quality_speed( *(e),  qual, level, &crafter );
            if( !found || s < best ) {
                best = s;
                found = true;
            }
        }
        return VisitResponse::NEXT;
    } );
    // Character-provided qualities (bionics, mutations) have no speed modifier.  Items
    // reach this through the inventory alone, so a reserved one stays hidden.
    if( !found && ccb::domains::character::has_intrinsic_quality( crafter,  qual, level ) ) {
        return 1.0f;
    }
    return best;
}

std::vector<float> compute_tool_speeds( const recipe &rec, const Character &crafter )
{
    if( !rec.has_steps() ) {
        return {};
    }
    const temp_crafting_inventory &inv = crafter.crafting_inventory();
    std::vector<float> result;
    result.reserve( rec.steps().size() );
    for( const recipe_step &step : rec.steps() ) {
        float step_speed = 1.0f;
        for( const auto &group : step.requirements.get_qualities() ) {
            bool found = false;
            float best_in_group = 1.0f;
            for( const quality_requirement &alt : group ) {
                // The inventory is the whole item pool; the crafter contributes only
                // what no item can supply.
                if( !inv.has_quality( alt.type, alt.level, alt.count ) &&
                    !ccb::domains::character::has_intrinsic_quality( crafter,  alt.type, alt.level, alt.count ) ) {
                    continue;
                }
                float s = best_quality_speed_modifier( inv, crafter, alt.type, alt.level );
                if( !found || s < best_in_group ) {
                    best_in_group = s;
                    found = true;
                }
            }
            step_speed *= best_in_group;
        }
        result.push_back( std::clamp( step_speed, 0.01f, 100.0f ) );
    }
    return result;
}

float recipe::max_proficiency_time_maluses( const Character & ) const
{
    if( has_steps() && time > 0 ) {
        // For step recipes, compute max malus from per-step data.
        // Required profs (time_multiplier=0) contribute 1.0 (no penalty),
        // not 0.0 which would drag the weighted average down.
        double total = 0.0;
        for( const recipe_step &s : steps_ ) {
            float step_malus = 1.0f;
            for( const recipe_proficiency &prof : s.proficiencies ) {
                step_malus *= prof.time_multiplier > 0.0f ? prof.time_multiplier : 1.0f;
            }
            total += s.time * step_malus;
        }
        return static_cast<float>( total / time );
    }
    float total_malus = 1.0f;
    for( const recipe_proficiency &prof : get_proficiencies() ) {
        total_malus *= prof.time_multiplier;
    }
    return total_malus;
}

static float proficiency_skill_malus( const Character &crafter, const recipe_proficiency &prof,
                                      const book_proficiency_bonuses &books )
{
    if( !crafter.has_proficiency( prof.id )
        && !helpers_have_proficiencies( crafter, prof.id )
        && prof.skill_penalty > 0.f
      ) {
        double malus =  prof.skill_penalty;
        malus *= 1.0 - books.fail_factor( prof.id );
        double pl = get_aided_proficiency_level( crafter, prof.id );
        // The failure malus is not completely eliminated until the proficiency is mastered.
        // Most of the mitigation happens at higher pl. See #49198
        malus *= 1.0 - ( 0.75 * std::pow( pl, 3 ) );
        return static_cast<float>( malus );
    }
    return 0.0f;
}

float recipe::proficiency_skill_maluses( const Character &crafter,
        const book_proficiency_bonuses &books ) const
{
    float total_malus = 0.f;
    for( const recipe_proficiency &prof : get_proficiencies() ) {
        total_malus += proficiency_skill_malus( crafter, prof, books );
    }
    return total_malus;
}

float recipe::max_proficiency_skill_maluses( const Character & ) const
{
    float total_malus = 0.f;
    for( const recipe_proficiency &prof : get_proficiencies() ) {
        total_malus += prof.skill_penalty;
    }
    return total_malus;
}

std::string recipe::missing_proficiencies_string( const Character *crafter ) const
{
    if( crafter == nullptr ) {
        return { };
    }
    std::vector<prof_penalty> missing_profs;

    const book_proficiency_bonuses book_bonuses = ccb::domains::character::book_bonuses_nearby( *(crafter) );
    for( const recipe_proficiency &prof : get_proficiencies() ) {
        if( !prof.required ) {
            if( !( crafter->has_proficiency( prof.id ) || helpers_have_proficiencies( *crafter, prof.id ) ) ) {
                prof_penalty pen = { prof.id,
                                     proficiency_time_malus( *crafter, prof, book_bonuses ),
                                     proficiency_skill_malus( *crafter, prof, book_bonuses )
                                   };
                pen.mitigated = book_bonuses.time_factor( pen.id ) != 0.0f ||
                                book_bonuses.fail_factor( pen.id ) != 0.0f;
                missing_profs.push_back( pen );
            }
        }
    }

    std::string color = "dark_gray";
    std::string missing = enumerate_as_string( missing_profs.begin(),
    missing_profs.end(), [&]( const prof_penalty & prof ) {
        return profstring( prof, color, crafter->has_prof_prereqs( prof.id ) ? "cyan" : "red" );
    } );

    return missing;
}

float recipe::exertion_level() const
{
    return exertion;
}

// Format a vector of std::pair<skill_id, int> for the crafting menu.
// skill colored green, yellow or red according to character skill
// with the skill level (player / difficulty)
static std::string required_skills_as_string( const std::vector<std::pair<skill_id, int>> &skills,
        const Character &c )
{
    if( skills.empty() ) {
        return _( "<color_cyan>none</color>" );
    }
    return enumerate_as_string( skills,
    [&]( const std::pair<skill_id, int> &skill ) {
        const int player_skill = c.get_skill_level( skill.first );
        std::string difficulty_color;
        if( skill.second <= player_skill ) {
            difficulty_color = "green";
        } else if( static_cast<int>( skill.second * 0.8 ) <= player_skill ) {
            difficulty_color = "yellow";
        } else {
            difficulty_color = "red";
        }
        return string_format( "<color_cyan>%s</color> <color_%s>(%d/%d)</color>", skill.first->name(),
                              difficulty_color, player_skill, skill.second );
    } );
}

// Format a vector of std::pair<skill_id, int> for the basecamp bulletin board.
// skill colored white with difficulty in parenthesis.
static std::string required_skills_as_string( const std::vector<std::pair<skill_id, int>> &skills )
{
    if( skills.empty() ) {
        return _( "<color_cyan>none</color>" );
    }
    return enumerate_as_string( skills,
    [&]( const std::pair<skill_id, int> &skill ) {
        return string_format( "<color_white>%s (%d)</color>", skill.first->name(), skill.second );
    } );
}

bool recipe::character_meets_requirements( const Character &character ) const
{
    for( const auto &[stat, requirement] : character_requirements_ ) {
        if( ccb::domains::character::get_primary_stat_value( character,  stat ) < requirement ) {
            return false;
        }
    }
    return true;
}

bool recipe::has_character_requirements() const
{
    return !character_requirements_.empty();
}

const std::map<scaling_stat, int> &recipe::get_character_requirements() const
{
    return character_requirements_;
}

std::string recipe::primary_skill_string( const Character &c ) const
{
    std::vector<std::pair<skill_id, int>> skillList;

    if( skill_used ) {
        skillList.emplace_back( skill_used, get_difficulty( c ) );
    }

    return required_skills_as_string( skillList, c );
}

std::string recipe::required_skills_string( const Character &c ) const
{
    return required_skills_as_string( sorted_lex( required_skills ), c );
}

std::string recipe::required_all_skills_string( const std::map<skill_id, int> &skills ) const
{
    std::vector<std::pair<skill_id, int>> skillList = sorted_lex( skills );
    // There is primary skill used, add it to the front
    if( skill_used ) {
        skillList.insert( skillList.begin(), std::pair<skill_id, int>( skill_used, difficulty ) );
    }
    return required_skills_as_string( skillList );
}

std::string batch_savings::savings_string() const
{
    if( const linear *lin = std::get_if<linear>( &data ) ) {
        std::string time_saved = to_string( nullptr, time_duration::from_moves<int>( lin->offset ) );
        if( lin->max_batch.has_value() ) {
            return string_format( _( "%s per unit to %d units" ), time_saved, lin->max_batch.value() );
        } else {
            return string_format( _( "%s per unit" ), time_saved );
        }
    }
    if( const logistic *log = std::get_if<logistic>( &data ) ) {
        return string_format( _( "%d%% at >%d units" ), static_cast<int>( log->rscale * 100 ), log->rsize );
    }
    return _( "none" );
}

std::string recipe::batch_savings_string() const
{
    if( has_steps() ) {
        return _( "varies by step" );
    }
    return batch_info.savings_string();
}

std::string recipe::result_name( const bool decorated,
                                 const ccb::sim::WorldRuntime *const wr ) const
{
    std::string name;
    if( !name_.empty() ) {
        // if the recipe has an explicit name (such as for proficiency training) - use that
        name = name_.translated();
    } else {
        // Names are tricky, so we have to create a temporary fake result item to get one.
        // As of 2025-01-01 there's no better way around this.
        item temp_item( result_ );
        // Use generic item name by default.
        tname::segment_bitset segs = tname::base_item_name;
        if( !variant().empty() ) {
            // ..but if the recipe calls for a specific varaint - then use that variant.
            // Note that `temp_item` is likely to already have a random variant set at the time of creation.
            ccb::domains::items::set_itype_variant( temp_item,  variant() );
            segs = tname::item_identity_name;
        }
        name = temp_item.tname( 1, segs );
    }
    const ccb::domains::character::WorldUiSessionState *const ui =
        ccb::domains::character::world_ui_session_opt( wr );
    if( decorated && ui != nullptr &&
        ui->favorite_recipes.find( this->ident() ) != ui->favorite_recipes.end() ) {
        name = "* " + name;
    }
    return name;
}

bool recipe::will_be_blacklisted() const
{
    if( requirements_.is_blacklisted() ) {
        return true;
    }

    auto any_is_blacklisted = []( const std::vector<std::pair<requirement_id, int>> &reqs ) {
        auto req_is_blacklisted = []( const std::pair<requirement_id, int> &req ) {
            return req.first->is_blacklisted();
        };

        return std::any_of( reqs.begin(), reqs.end(), req_is_blacklisted );
    };

    if( any_is_blacklisted( reqs_internal ) || any_is_blacklisted( reqs_external ) ) {
        return true;
    }
    for( const recipe_step &step : steps_ ) {
        if( any_is_blacklisted( step.reqs_internal ) ||
            any_is_blacklisted( step.reqs_external ) ) {
            return true;
        }
    }
    return false;
}

std::function<bool( const item & )> recipe::get_component_filter(
    const recipe_filter_flags flags ) const
{
    const item result( result_ );

    // Disallow crafting of non-perishables with rotten components
    // Make an exception for items with the ALLOW_ROTTEN flag such as seeds
    const bool recipe_forbids_rotten =
        result.is_food() && !ccb::domains::items::goes_bad( result ) && !has_flag( "ALLOW_ROTTEN" );
    const bool flags_forbid_rotten =
        static_cast<bool>( flags & recipe_filter_flags::no_rotten );
    const bool flags_forbid_favorites =
        static_cast<bool>( flags & recipe_filter_flags::no_favorite );
    std::function<bool( const item & )> rotten_filter = return_true<item>;
    if( recipe_forbids_rotten || flags_forbid_rotten ) {
        rotten_filter = []( const item & component ) {
            return !ccb::domains::items::rotten( component );
        };
    }

    // Disallow crafting using favorited items as components
    std::function<bool( const item & )> favorite_filter = return_true<item>;
    if( flags_forbid_favorites ) {
        favorite_filter = []( const item & component ) {
            return !component.is_favorite;
        };
    }

    // If the result is made hot, we can allow frozen components.
    // EDIBLE_FROZEN components ( e.g. flour, chocolate ) are allowed as well
    // Otherwise forbid them
    std::function<bool( const item & )> frozen_filter = return_true<item>;
    if( ccb::domains::items::has_temperature( result ) && !hot_result() ) {
        frozen_filter = []( const item & component ) {
            return !component.has_flag( flag_FROZEN ) || component.has_flag( flag_EDIBLE_FROZEN );
        };
    }

    // Disallow usage of non-full magazines as components
    // This is primarily used to require a fully charged battery, but works for any magazine.
    std::function<bool( const item & )> magazine_filter = return_true<item>;
    if( has_flag( "NEED_FULL_MAGAZINE" ) ) {
        magazine_filter = []( const item & component ) {
            if( !component.is_magazine() ) {
                return true;
            }
            if( component.ammo_remaining( ) == 0 ) {
                return false;
            }
            return component.ammo_remaining() >= ccb::domains::items::ammo_capacity( component,
                    ccb::domains::items::ammo_data( component )->ammo->type, false,
                    component.runtime_state().world );
        };
    }

    return [ rotten_filter, favorite_filter, frozen_filter,
    magazine_filter ]( const item & component ) {
        return is_crafting_component( component ) &&
               rotten_filter( component ) &&
               favorite_filter( component ) &&
               frozen_filter( component ) &&
               magazine_filter( component );
    };
}

void recipe::apply_all_morale_mods( Character &guy ) const
{
    apply_positive_morale_mods( guy );
    apply_negative_morale_mods( guy );
}

void recipe::apply_negative_morale_mods( Character &guy ) const
{
    const int &morale_bonus = morale_modifier.first;
    if( morale_bonus < 0 ) {
        const time_duration &morale_timer = morale_modifier.second;
        guy.add_morale( morale_shitty_craft, morale_bonus, morale_bonus * 100, morale_timer / 2,
                        morale_timer );
    }
}

void recipe::apply_positive_morale_mods( Character &guy ) const
{
    const int &morale_bonus = morale_modifier.first;
    if( morale_bonus > 0 ) {
        const time_duration &morale_timer = morale_modifier.second;
        guy.add_morale( morale_fun_craft, morale_bonus, morale_bonus * 10, morale_timer / 2,
                        morale_timer );
    }
}
