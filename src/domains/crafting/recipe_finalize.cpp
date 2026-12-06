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


static cata::value_ptr<parameterized_build_reqs> calculate_all_blueprint_reqs(
    const update_mapgen_id &id,
    const std::map<std::string, std::map<std::string, translation>> &bp_params )
{
    cata::value_ptr<parameterized_build_reqs> result = cata::make_value<parameterized_build_reqs>();
    const std::vector<std::unique_ptr<update_mapgen_function_json>> &funcs = id->funcs();
    if( funcs.size() != 1 ) {
        debugmsg( "update_mapgen %s used for blueprint, but has %zu versions, where it should have exactly one",
                  id.c_str(), funcs.size() );
        return result;
    }

    // We gather the mapgen params from the mapgen function
    const update_mapgen_function_json &json_func = *funcs.front();
    const mapgen_parameters &mapgen_params = json_func.get_parameters();

    std::map<std::string, std::vector<std::string>> mapgen_param_names_and_possible_values;
    for( const std::pair<const std::string, mapgen_parameter> &mapgen_param : mapgen_params.map ) {
        mapgen_param_names_and_possible_values.emplace(
            mapgen_param.first, mapgen_param.second.all_possible_values( mapgen_params ) );
    }

    std::vector<std::string> mapgen_param_names;
    mapgen_param_names.reserve( mapgen_param_names_and_possible_values.size() );
    for( const std::pair<const std::string, std::vector<std::string>> &name_and_values :
         mapgen_param_names_and_possible_values ) {
        mapgen_param_names.push_back( name_and_values.first );
    }
    cata_assert( std::is_sorted( mapgen_param_names.begin(), mapgen_param_names.end() ) );

    // Then we gather the blueprint params from the recipe
    std::vector<std::string> bp_param_names;
    bp_param_names.reserve( bp_params.size() );
    for( const auto &bp_param : bp_params ) {
        bp_param_names.push_back( bp_param.first );
    }
    // NOLINTNEXTLINE(cata-use-localized-sorting)
    cata_assert( std::is_sorted( bp_param_names.begin(), bp_param_names.end() ) );

    // And check they match
    if( mapgen_param_names != bp_param_names ) {
        debugmsg( "parameter names listed in blueprint do not match those from corresponding "
                  "update_mapgen id %s.\nBlueprint had %s.\nupdate_mapgen had %s.",
                  id.str(),
                  enumerate_as_string( bp_param_names ),
                  enumerate_as_string( mapgen_param_names ) );
        return result;
    }

    // Furthermore, we check that, for each parameter, the set of possible
    // values in the mapgen matches the set of translated ids in the blueprint
    for( const auto &bp_param : bp_params ) {
        const std::string &name = bp_param.first;

        std::vector<std::string> &mapgen_values = mapgen_param_names_and_possible_values[name];
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        std::sort( mapgen_values.begin(), mapgen_values.end() );

        std::vector<std::string> bp_values;
        bp_values.reserve( bp_param.second.size() );
        for( const std::pair<const std::string, translation> &p : bp_param.second ) {
            bp_values.push_back( p.first );
        }
        cata_assert( std::is_sorted( bp_values.begin(), bp_values.end() ) );

        if( mapgen_values != bp_values ) {
            debugmsg( "parameter values for parameter %s listed in blueprint do not match those "
                      "from corresponding update_mapgen id %s.\nBlueprint had %s.\n"
                      "update_mapgen had %s.",
                      name,
                      id.str(),
                      enumerate_as_string( bp_values ),
                      enumerate_as_string( mapgen_values ) );
            return result;
        }
    }

    // Each inner vector is a list of (param_name, param_value) pairs where
    // every param_name is the same, and each param_value is the set of
    // possible values for that param_name.  Once these lists are assembled we
    // will need to iterate over their cartesian product to get all the
    // possible options for parameter choices.
    std::vector<std::vector<std::pair<std::string, cata_variant>>> option_lists;

    for( const std::string &param_name : bp_param_names ) {
        option_lists.emplace_back();
        const mapgen_parameter &mapgen_param = mapgen_params.map.at( param_name );
        cata_variant_type param_type = mapgen_param.type();

        for( const std::pair<const std::string, translation> &p : bp_params.at( param_name ) ) {
            cata_variant param_value =
                cata_variant::from_string( param_type, std::string( p.first ) );
            option_lists.back().emplace_back( param_name, param_value );
        }
    }

    for( const std::vector<std::pair<std::string, cata_variant>> &chosen_params :
         cata::cartesian_product( option_lists ) ) {
        result->reqs_by_parameters.emplace(
            chosen_params,
            get_build_reqs_for_furn_ter_ids(
                get_changed_ids_from_update( nullptr, id, mapgen_arguments{ chosen_params } ) ) );
    }

    return result;
}

static void finalize_nested_recipes( recipe &r )
{
    int min_diff = MAX_SKILL;
    recipe_id easiest_recipe;
    for( const recipe_id &res : r.nested_category_data ) {
        if( !res.is_valid() ) {
            debugmsg( "%s nested recipe %s is an invalid recipe id", r.ident().str(), res.str() );
            continue;
        }
        if( res->is_nested() ) {
            finalize_nested_recipes( const_cast<recipe &>( res.obj() ) );
        }
        if( res.obj().difficulty < min_diff ) {
            min_diff = res.obj().difficulty;
            easiest_recipe = res;
        }
    }
    if( easiest_recipe.is_valid() ) {
        if( easiest_recipe->skill_used.is_valid() ) {
            r.skill_used = easiest_recipe->skill_used;
        }
        if( !easiest_recipe->required_skills.empty() ) {
            r.required_skills = easiest_recipe->required_skills;
        }
    }
    r.difficulty = min_diff;
}

void recipe::finalize()
{
    if( bp_autocalc ) {
        bp_build_reqs = calculate_all_blueprint_reqs( blueprint, bp_parameter_names );
    } else if( test_mode && check_blueprint_needs ) {
        check_blueprint_requirements();
    }

    if( !blueprint.is_empty() ) {
        incorporate_build_reqs();
    } else if( has_steps() ) {
        // Step recipes: merge root using + root components + per-step tools/qualities
        add_requirements( reqs_external );  // root using
        add_requirements( reqs_internal );  // root components
        reqs_external.clear();
        reqs_internal.clear();

        // Snapshot the root-only requirements so root tools stay attributable
        // after per-step requirements merge into requirements_ below.
        root_requirements_ = requirements_;

        for( recipe_step &step : steps_ ) {
            // Resolve each step's external (using) + inline requirements
            for( const auto &req : step.reqs_external ) {
                step.requirements += req;
            }
            for( const auto &req : step.reqs_internal ) {
                step.requirements += req;
            }
            // Merge step requirements into recipe-level for whole-recipe gating
            requirements_ += step.requirements;
            step.reqs_external.clear();
            step.reqs_internal.clear();
        }

        deduped_requirements_ = deduped_requirement_data( requirements_, ident() );

        // Compute aggregate time
        time = 0;
        for( const recipe_step &step : steps_ ) {
            time += step.time;
        }

        // Compute time-weighted average exertion
        double weighted_exertion = 0.0;
        for( const recipe_step &step : steps_ ) {
            weighted_exertion += step.exertion * step.time;
        }
        exertion = static_cast<float>( weighted_exertion / time );

        // Step recipes use per-step batch logic, not recipe-level
        batch_info = batch_savings();

        // Build aggregate proficiency view and validate
        finalize_step_proficiencies();
    } else {
        // concatenate both external and inline requirements
        add_requirements( reqs_external );
        add_requirements( reqs_internal );

        reqs_external.clear();
        reqs_internal.clear();

        deduped_requirements_ = deduped_requirement_data( requirements_, ident() );
    }

    if( contained && container.is_null() ) {
        container = item::find_type( result_ )->default_container.value_or( itype_id::NULL_ID() );
        if( item::find_type( result_ )->default_container_variant.has_value() ) {
            container_variant = item::find_type( result_ )->default_container_variant.value();
        }
    }

    // Uncrafts always specify charges, so skip.
    const bool is_uncraft = is_reversible();
    // The item is blacklisted (e.g. ammo in generic guns)
    const bool item_exists = result().is_valid();
    if( !is_uncraft && item_exists && result()->count_by_charges() &&
        !charges && result()->charges_default() > 1 && !obsolete ) {
        debugmsg( "Recipe %s creates an item with charges but does not specify quantity.  Default charges is %i.",
                  id.str(), result()->charges_default() );
    }

    std::set<proficiency_id> required;
    std::set<proficiency_id> used;
    // For step recipes, proficiencies is empty; validation done in finalize_step_proficiencies
    for( recipe_proficiency &rpof : proficiencies ) {
        if( !rpof.id.is_valid() ) {
            debugmsg( "proficiency %s does not exist in recipe %s", rpof.id.str(), id.str() );
        }

        if( rpof.required && rpof.time_multiplier != 0.0f ) {
            debugmsg( "proficiencies in recipes cannot be both required and provide a malus in %s",
                      rpof.id.str(), id.str() );
        }
        if( required.count( rpof.id ) || used.count( rpof.id ) ) {
            debugmsg( "proficiency %s listed twice recipe %s", rpof.id.str(),
                      id.str() );
        }

        if( rpof.time_multiplier < 1.0f && rpof.id->default_time_multiplier() < 1.0f ) {
            debugmsg( "proficiency %s provides a time bonus for not being known in recipe %s.  Time multiplier: %s Default multiplier: %s",
                      rpof.id.str(), id.str(), rpof.time_multiplier, rpof.id->default_time_multiplier() );
        }

        if( rpof.time_multiplier == 0.0f ) {
            rpof.time_multiplier = rpof.id->default_time_multiplier();
        }

        if( !rpof._skill_penalty_assigned ) {
            rpof.skill_penalty = rpof.id->default_skill_penalty();
        }

        if( rpof.skill_penalty < 0.f && rpof.id->default_skill_penalty() < 0.f ) {
            debugmsg( "proficiency %s provides a skill bonus for not being known in recipe %s skill penalty: %g default multiplier: %g",
                      rpof.id.str(), id.str(), rpof.skill_penalty, rpof.id->default_skill_penalty() );
        }

        // Now that we've done the error checking, log that a proficiency with this id is used
        if( rpof.required ) {
            required.insert( rpof.id );
        } else {
            used.insert( rpof.id );
        }
    }

    if( autolearn && autolearn_requirements.empty() ) {
        autolearn_requirements = required_skills;
        if( skill_used ) {
            autolearn_requirements[ skill_used ] = difficulty;
        }
    }

    // ensure result name is always in front of the name for searching in crafting menu
    if( !name_.empty() && !is_practice() && !is_nested() && result_ ) {
        name_ = translation::to_translation( string_format( name_.translated(),
            result_->nname( makes_amount() ) ) );
    }

    if( is_nested() ) {
        finalize_nested_recipes( *this );
    }

}

void recipe::add_requirements( const std::vector<std::pair<requirement_id, int>> &reqs )
{
    for( const auto &req : reqs ) {
        requirements_ += req;
    }
}

void recipe::finalize_step_proficiencies()
{
    // Validate per-step proficiencies and build aggregate view.
    // Ordering: first-seen across steps, merged into existing slot if duplicate.
    aggregate_proficiencies_.clear();

    // Track required vs non-required state per proficiency ID
    std::map<proficiency_id, bool> seen_required;

    for( recipe_step &step : steps_ ) {
        for( recipe_proficiency &rpof : step.proficiencies ) {
            if( !rpof.id.is_valid() ) {
                debugmsg( "proficiency %s does not exist in step recipe %s",
                          rpof.id.str(), id.str() );
                continue;
            }

            if( rpof.required && rpof.time_multiplier != 0.0f ) {
                debugmsg( "proficiency %s in step recipe %s cannot be both "
                          "required and provide a malus", rpof.id.str(), id.str() );
            }

            // Apply defaults, then normalize required profs
            if( rpof.time_multiplier == 0.0f ) {
                rpof.time_multiplier = rpof.id->default_time_multiplier();
            }
            if( !rpof._skill_penalty_assigned ) {
                rpof.skill_penalty = rpof.id->default_skill_penalty();
            }
            if( rpof.required ) {
                rpof.time_multiplier = 0.0f;
                rpof.skill_penalty = 0.0f;
            }

            // Check for required/optional conflict across steps
            auto it = seen_required.find( rpof.id );
            if( it != seen_required.end() && it->second != rpof.required ) {
                debugmsg( "proficiency %s is required in one step but optional "
                          "in another in recipe %s; treating as required",
                          rpof.id.str(), id.str() );
                // Fallback: required wins, zero multipliers
                rpof.required = true;
                rpof.time_multiplier = 0.0f;
                rpof.skill_penalty = 0.0f;
            }
            seen_required[rpof.id] = rpof.required;

            // Merge into aggregate: first-seen order
            bool found = false;
            for( recipe_proficiency &existing : aggregate_proficiencies_ ) {
                if( existing.id == rpof.id ) {
                    // Duplicate: merge using conservative rules
                    if( rpof.required ) {
                        existing.required = true;
                        existing.time_multiplier = 0.0f;
                        existing.skill_penalty = 0.0f;
                    } else {
                        existing.time_multiplier = std::max( existing.time_multiplier,
                                                             rpof.time_multiplier );
                        existing.skill_penalty = std::max( existing.skill_penalty,
                                                           rpof.skill_penalty );
                        existing.learning_time_mult = std::max( existing.learning_time_mult,
                                                                rpof.learning_time_mult );
                        // nullopt wins (no artificial cap)
                        if( !rpof.max_experience.has_value() ) {
                            existing.max_experience = std::nullopt;
                        }
                    }
                    found = true;
                    break;
                }
            }
            if( !found ) {
                recipe_proficiency entry = rpof;
                // Required profs in aggregate must have zero multipliers
                if( entry.required ) {
                    entry.time_multiplier = 0.0f;
                    entry.skill_penalty = 0.0f;
                }
                aggregate_proficiencies_.push_back( entry );
            }
        }
    }
}

std::string recipe::get_consistency_error() const
{
    if( category.is_valid() && category->is_building ) {
        if( is_blueprint() || oter_str_id( result_.c_str() ).is_valid() ) {
            return std::string();
        }
        return "defines invalid result";
    }

    if( !item::type_is_defined( result_ ) ) {
        return "defines invalid result";
    }

    const auto is_invalid_bp = []( const std::pair<itype_id, int> &elem ) {
        return !item::type_is_defined( elem.first );
    };

    if( std::any_of( byproducts.begin(), byproducts.end(), is_invalid_bp ) ) {
        return "defines invalid byproducts";
    }

    if( !contained && !container.is_null() ) {
        return "defines container but not contained";
    }

    if( !item::type_is_defined( container ) ) {
        return "specifies unknown container";
    }

    const auto is_invalid_skill = []( const std::pair<skill_id, int> &elem ) {
        return !elem.first.is_valid();
    };

    if( ( skill_used && !skill_used.is_valid() ) ||
        std::any_of( required_skills.begin(), required_skills.end(), is_invalid_skill ) ) {
        return "uses invalid skill";
    }

    const auto is_invalid_book = []( const std::pair<itype_id, book_recipe_data> &elem ) {
        return !item::find_type( elem.first )->book;
    };

    if( std::any_of( booksets.begin(), booksets.end(), is_invalid_book ) ) {
        return "defines invalid book";
    }

    return std::string();
}

void recipe::check_blueprint_requirements()
{
    build_reqs total_reqs =
        get_build_reqs_for_furn_ter_ids( get_changed_ids_from_update( nullptr, blueprint, {} ) );
    if( bp_build_reqs->reqs_by_parameters.size() != 1 ) {
        debugmsg( "Cannot check blueprint reqs for blueprints with parameters" );
        return;
    }
    const std::pair<const mapgen_arguments, build_reqs> &no_param_reqs =
        *bp_build_reqs->reqs_by_parameters.begin();
    if( !no_param_reqs.first.map.empty() ) {
        debugmsg( "Cannot check blueprint reqs for blueprints with parameters" );
        return;
    }
    const build_reqs &reqs = no_param_reqs.second;
    requirement_data req_data_blueprint( reqs.raw_reqs );
    requirement_data req_data_calc( total_reqs.raw_reqs );
    // do not consolidate req_data_blueprint: it actually changes the meaning of the requirement.
    // instead we enforce specifying the exact consolidated requirement.
    req_data_calc.consolidate();
    if( reqs.time != total_reqs.time || reqs.skills != total_reqs.skills
        || !req_data_blueprint.has_same_requirements_as( req_data_calc ) ) {
        std::ostringstream os;
        JsonOut jsout( os, /*pretty_print=*/true );

        jsout.start_object();

        jsout.member( "time" );
        if( total_reqs.time % 100 == 0 ) {
            dump_to_json_string( time_duration::from_turns( total_reqs.time / 100 ),
                                 jsout, time_duration::units );
        } else {
            // cannot precisely represent the value using time_duration format,
            // write integer instead.
            jsout.write( total_reqs.time );
        }

        jsout.member( "skills" );
        jsout.start_array( /*wrap=*/!total_reqs.skills.empty() );
        for( const std::pair<const skill_id, int> &p : total_reqs.skills ) {
            jsout.start_array();
            jsout.write( p.first );
            jsout.write( p.second );
            jsout.end_array();
        }
        jsout.end_array();

        jsout.member( "inline" );
        req_data_calc.dump( jsout );

        jsout.end_object();

        debugmsg( "Specified blueprint requirements of %1$s does not match calculated requirements.\n"
                  "Make one of the following changes to resolve this issue:\n"
                  "- Specify \"check_blueprint_needs\": false to disable the check.\n"
                  "- Remove \"blueprint_needs\" from the recipe json to have the requirements be autocalculated.\n"
                  "- Update \"blueprint_needs\" to the following value (you can use tools/update_blueprint_needs.py):\n"
                  // mark it for the auto-update python script
                  "~~~ auto-update-blueprint: %1$s\n"
                  "%2$s\n"
                  "~~~ end-auto-update",
                  id.str(), os.str() );
    }
}
