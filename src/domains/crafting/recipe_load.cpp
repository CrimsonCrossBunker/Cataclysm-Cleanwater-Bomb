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


namespace
{

constexpr std::array<std::pair<std::string_view, scaling_stat>, 4> character_requirement_members
= { {
        { "str", STAT_STR },
        { "dex", STAT_DEX },
        { "int", STAT_INT },
        { "per", STAT_PER }
    }
};

} // namespace

namespace
{

struct recipe_steps_load_state {
    bool child_has_steps = false;
    bool effectively_step_recipe = false;
};

struct recipe_inherited_reqs {
    bool tools = false;
    bool qualities = false;
    bool components = false;
};

void load_recipe_identity( const JsonObject &jo, const std::string &type, bool was_loaded,
                           bool &abstract, recipe_id &id, itype_id &result_, translation &name_,
                           std::vector<effect_on_condition_id> &result_eocs, bool &never_learn,
                           std::string &variant_, bool &obsolete )
{
    abstract = jo.has_string( "abstract" );
    if( jo.has_member( "result_eocs" ) ) {
        result_eocs.clear();
        static_cast<void>( jo.get_member( "result_eocs" ) );
    }
    if( abstract ) {
        id = recipe_id( jo.get_string( "abstract" ) );
    } else if( type == "practice" ) {
        id = recipe_id( jo.get_string( "id" ) );
        if( jo.has_member( "result" ) ) {
            jo.throw_error_at( "result", "Practice recipes should not have result (use byproducts)" );
        }
        if( jo.has_member( "difficulty" ) ) {
            jo.throw_error_at( "difficulty",
                               "Practice recipes should not have difficulty (use practice_data)" );
        }
    } else if( type == "nested_category" ) {
        id = recipe_id( jo.get_string( "id" ) );
        if( jo.has_member( "result" ) ) {
            jo.throw_error_at( "result", "nested category should not have result" );
        }
        if( jo.has_member( "autolearn" ) ) {
            jo.throw_error_at( "autolearn",
                               "nested category should not have an autolearn, they are only displayed if one of their recipes should be." );
        }
        // nested recipes are never learned directly
        never_learn = true;
    } else {
        if( !jo.read( "result", result_, true ) && !result_ ) {
            if( result_eocs.empty() ) {
                jo.throw_error( "Recipe missing result" );
            } else {
                mandatory( jo, false, "name", name_ );
                id = recipe_id( jo.get_string( "id" ) );
            }
        } else {
            optional( jo, false, "name", name_ );
            id = recipe_id( result_.str() );
        }
    }

    if( type == "recipe" ) {
        optional( jo, was_loaded, "variant", variant_ );
        if( !variant_.empty() && !abstract ) {
            id = recipe_id( id.str() + "_" + variant_ );
        }
        if( jo.has_string( "id_suffix" ) ) {
            if( abstract ) {
                jo.throw_error_at( "id_suffix", "abstract recipe cannot specify id_suffix" );
            }
            id = recipe_id( id.str() + "_" + jo.get_string( "id_suffix" ) );
        }
    }

    if( jo.has_bool( "obsolete" ) ) {
        mandatory( jo, was_loaded, "obsolete", obsolete );
    }
}

recipe_steps_load_state prepare_recipe_steps_state(
    const JsonObject &jo, std::vector<recipe_step> &steps_,
    std::vector<recipe_proficiency> &aggregate_proficiencies_, requirement_data &requirements_,
    deduped_requirement_data &deduped_requirements_,
    std::vector<std::pair<requirement_id, int>> &reqs_internal,
    std::vector<recipe_proficiency> &proficiencies, int64_t &time, batch_savings &batch_info,
    float &exertion )
{
    const bool child_has_steps = jo.has_array( "steps" );
    const bool had_inherited_steps = !steps_.empty();

    if( child_has_steps ) {
        // Child provides own steps -- discard any inherited ones
        steps_.clear();
    }
    aggregate_proficiencies_.clear();

    const bool effectively_step_recipe = child_has_steps || had_inherited_steps;

    // Step recipes must not have stepless-only root fields
    if( effectively_step_recipe ) {
        for( const char *field : {
                 "tools", "qualities", "proficiencies",
                 "batch_time_factors", "time",
                 "activity_level"
             } ) {
            if( jo.has_member( field ) ) {
                jo.throw_error( string_format(
                                    "step recipes must not have root-level '%s'", field ) );
            }
        }
    }

    // Clear state for finalize rebuild.
    // reqs_external NOT cleared: root "using" survives copy-from.
    if( child_has_steps ) {
        // Fresh step recipe or step override: full rebuild in finalize
        requirements_ = requirement_data();
        deduped_requirements_ = deduped_requirement_data();
        reqs_internal.clear();
        proficiencies.clear();
        time = 0;
        batch_info = batch_savings();
        exertion = 0.0f;
    } else if( had_inherited_steps ) {
        // Inheriting steps from unfinalized copy-from base; just reset dedup.
        deduped_requirements_ = deduped_requirement_data();
    }

    return { child_has_steps, effectively_step_recipe };
}

void load_recipe_output_and_timing( const JsonObject &jo, bool was_loaded,
                                    bool effectively_step_recipe, int64_t &time, int &difficulty,
                                    std::set<std::string> &flags, rot_inherit_mode &rot_inherit_,
                                    character_resource_costs &character_resources, bool &contained,
                                    itype_id &container, std::string &container_variant,
                                    bool &sealed, batch_savings &batch_info,
                                    std::optional<int> &charges, int &result_mult )
{
    // --- Fields that only apply to stepless recipes ---
    if( !effectively_step_recipe ) {
        optional( jo, was_loaded, "time", time, time_duration_as_moves_reader{}, 0 );
    }

    optional( jo, was_loaded, "difficulty", difficulty, numeric_bound_reader<int> {0, MAX_SKILL} );
    optional( jo, was_loaded, "flags", flags );

    if( jo.has_string( "rot_inherit" ) ) {
        const std::string mode = jo.get_string( "rot_inherit" );
        if( mode == "default" ) {
            rot_inherit_ = rot_inherit_mode::DEFAULT;
        } else if( mode == "max" ) {
            rot_inherit_ = rot_inherit_mode::MAX;
        } else if( mode == "weighted" ) {
            rot_inherit_ = rot_inherit_mode::WEIGHTED;
        } else if( mode == "shortest" ) {
            rot_inherit_ = rot_inherit_mode::SHORTEST;
        } else if( mode == "preserve_blend" ) {
            rot_inherit_ = rot_inherit_mode::PRESERVE_BLEND;
        } else if( mode == "fresh" ) {
            rot_inherit_ = rot_inherit_mode::FRESH;
        } else {
            jo.throw_error_at( "rot_inherit", "invalid rot_inherit mode" );
        }
    }

    optional( jo, was_loaded, "character_resources", character_resources );

    // automatically set contained if we specify as container
    optional( jo, was_loaded, "contained", contained, false );
    if( jo.has_member( "container" ) ) {
        contained = true;
        optional( jo, was_loaded, "container", container, itype_id::NULL_ID() );
    }
    optional( jo, false, "container_variant", container_variant );
    optional( jo, was_loaded, "sealed", sealed, true );

    if( !effectively_step_recipe ) {
        optional( jo, was_loaded, "batch_time_factors", batch_info );
        if( batch_savings::linear *lin = std::get_if<batch_savings::linear>( &batch_info.data ) ) {
            if( lin->offset > time ) {
                jo.throw_error( "batch scaling time greater than recipe time" );
            }
        }
    }

    optional( jo, was_loaded, "charges", charges );
    optional( jo, was_loaded, "result_mult", result_mult, 1 );
}

void load_recipe_skills_and_learning(
    const JsonObject &jo, bool was_loaded, bool effectively_step_recipe, skill_id &skill_used,
    std::map<skill_id, int> &required_skills, std::map<scaling_stat, int> &character_requirements_,
    std::vector<recipe_proficiency> &proficiencies, bool &autolearn,
    std::map<skill_id, int> &autolearn_requirements,
    std::pair<int, time_duration> &morale_modifier, float &exertion, bool &never_learn,
    std::map<skill_id, int> &learn_by_disassembly, std::map<itype_id, book_recipe_data> &booksets,
    std::set<flag_id> &flags_to_delete )
{
    optional( jo, was_loaded, "skill_used", skill_used, skill_id::NULL_ID() );

    if( jo.has_member( "skills_required" ) ) {
        JsonArray sk = jo.get_array( "skills_required" );
        required_skills.clear();

        if( sk.empty() ) {
            // clear all requirements

        } else if( sk.has_array( 0 ) ) {
            // multiple requirements
            for( JsonArray arr : sk ) {
                required_skills[skill_id( arr.get_string( 0 ) )] = arr.get_int( 1 );
            }

        } else {
            // single requirement
            required_skills[skill_id( sk.get_string( 0 ) )] = sk.get_int( 1 );
        }
    }

    if( jo.has_member( "character_requirements" ) ) {
        character_requirements_.clear();
        const JsonObject requirements = jo.get_object( "character_requirements" );
        for( const auto &[member, stat] : character_requirement_members ) {
            if( !requirements.has_member( member ) ) {
                continue;
            }
            int requirement = 0;
            mandatory( requirements, false, member, requirement, numeric_bound_reader<int> { 0 } );
            if( requirement > 0 ) {
                character_requirements_.emplace( stat, requirement );
            }
        }
    }

    if( !effectively_step_recipe ) {
        jo.read( "proficiencies", proficiencies );
    }

    // simplified autolearn sets requirements equal to required skills at finalization
    if( jo.has_bool( "autolearn" ) ) {
        optional( jo, was_loaded, "autolearn", autolearn, false );

    } else if( jo.has_array( "autolearn" ) ) {
        autolearn = true;
        for( JsonArray arr : jo.get_array( "autolearn" ) ) {
            autolearn_requirements[skill_id( arr.get_string( 0 ) )] = arr.get_int( 1 );
        }
    }

    optional( jo, was_loaded, "morale_modifier", morale_modifier, {0, 0_seconds} );

    // Mandatory for stepless recipes; step recipes compute exertion during finalize
    if( !effectively_step_recipe ) {
        mandatory( jo, was_loaded, "activity_level", exertion, activity_level_reader{} );
    }

    // Never let the player have a debug or NPC recipe
    optional( jo, was_loaded, "never_learn", never_learn, false );

    if( jo.has_member( "decomp_learn" ) ) {
        learn_by_disassembly.clear();

        if( jo.has_int( "decomp_learn" ) ) {
            if( !skill_used ) {
                jo.throw_error( "decomp_learn specified with no skill_used" );
            }
            optional( jo, false, "decomp_learn", learn_by_disassembly[skill_used] );

        } else if( jo.has_array( "decomp_learn" ) ) {
            for( JsonArray arr : jo.get_array( "decomp_learn" ) ) {
                learn_by_disassembly[skill_id( arr.get_string( 0 ) )] = arr.get_int( 1 );
            }
        }
    }

    if( jo.has_member( "book_learn" ) ) {
        booksets.clear();
        if( jo.has_array( "book_learn" ) ) {
            for( JsonArray arr : jo.get_array( "book_learn" ) ) {
                booksets.emplace( itype_id( arr.get_string( 0 ) ), book_recipe_data{ arr.size() > 1 ? arr.get_int( 1 ) : -1 } );
            }
        } else {
            mandatory( jo, false, "book_learn", booksets );
        }
    }

    if( jo.has_member( "delete_flags" ) ) {
        flags_to_delete = jo.get_tags<flag_id>( "delete_flags" );
    }
}

void load_recipe_byproducts( const JsonObject &jo, const recipe_id &id, bool reversible,
                             bool check_reversible_for_byproducts,
                             std::map<itype_id, int> &byproducts,
                             std::optional<item_group_id> &byproduct_group )
{
    if( jo.has_member( "byproducts" ) ) {
        if( check_reversible_for_byproducts && reversible ) {
            jo.throw_error( "Recipe cannot be reversible and have byproducts" );
        }
        byproducts.clear();
        for( JsonArray arr : jo.get_array( "byproducts" ) ) {
            itype_id byproduct( arr.get_string( 0 ) );
            byproducts[ byproduct ] += arr.size() == 2 ? arr.get_int( 1 ) : 1;
        }
    }
    if( jo.has_member( "byproduct_group" ) ) {
        if( reversible ) {
            jo.throw_error( "Recipe cannot be reversible and have byproducts" );
        }
        byproduct_group = item_group::load_item_group( jo.get_member( "byproduct_group" ),
                          "collection", "byproducts of recipe " + id.str() );
    }
}

void load_recipe_blueprint(
    const JsonObject &jo, const std::string &type, const recipe_id &id, const itype_id &result_,
    bool was_loaded, update_mapgen_id &blueprint, translation &bp_name,
    std::map<std::string, std::map<std::string, translation>> &bp_parameter_names,
    std::vector<itype_id> &bp_resources, std::vector<std::pair<std::string, int>> &bp_provides,
    std::vector<std::pair<std::string, int>> &bp_requires,
    std::vector<std::pair<std::string, int>> &bp_excludes, bool &check_blueprint_needs,
    cata::value_ptr<parameterized_build_reqs> &bp_build_reqs, bool &bp_autocalc )
{
    optional( jo, was_loaded, "construction_blueprint", blueprint );
    if( blueprint.is_empty() ) {
        return;
    }
    optional( jo, was_loaded, "blueprint_name", bp_name );
    optional( jo, was_loaded, "blueprint_parameter_names", bp_parameter_names );
    bp_resources.clear();
    for( const std::string resource : jo.get_array( "blueprint_resources" ) ) {
        bp_resources.emplace_back( resource );
    }
    for( JsonObject provide : jo.get_array( "blueprint_provides" ) ) {
        bp_provides.emplace_back( provide.get_string( "id" ),
                                  provide.get_int( "amount", 1 ) );
    }
    // all blueprints provide themselves with needing it written in JSON
    bp_provides.emplace_back( result_.str(), 1 );
    for( JsonObject require : jo.get_array( "blueprint_requires" ) ) {
        bp_requires.emplace_back( require.get_string( "id" ),
                                  require.get_int( "amount", 1 ) );
    }
    // all blueprints exclude themselves with needing it written in JSON
    bp_excludes.emplace_back( result_.str(), 1 );
    for( JsonObject exclude : jo.get_array( "blueprint_excludes" ) ) {
        bp_excludes.emplace_back( exclude.get_string( "id" ),
                                  exclude.get_int( "amount", 1 ) );
    }
    check_blueprint_needs = jo.get_bool( "check_blueprint_needs", true );
    bool has_needs = jo.has_member( "blueprint_needs" );
    if( has_needs && !bp_parameter_names.empty() ) {
        debugmsg( "blueprint %s has parameters but also provides explicit needs; "
                  "these are incompatible", result_.str() );
    }
    if( bp_parameter_names.empty() ) {
        bp_build_reqs = cata::make_value<parameterized_build_reqs>();
        build_reqs &default_reqs =
            bp_build_reqs->reqs_by_parameters.emplace().first->second;
        const JsonObject jneeds = jo.get_object( "blueprint_needs" );
        if( jneeds.has_member( "time" ) ) {
            default_reqs.time =
                to_moves<int>( read_from_json_string<time_duration>(
                                   jneeds.get_member( "time" ), time_duration::units ) );
        }
        if( jneeds.has_member( "skills" ) ) {
            std::vector<std::pair<skill_id, int>> blueprint_skills;
            jneeds.read( "skills", blueprint_skills );
            default_reqs.skills = { blueprint_skills.begin(), blueprint_skills.end() };
        }
        if( jneeds.has_member( "inline" ) ) {
            const requirement_id req_id( "inline_blueprint_" + type + "_" + id.str() );
            requirement_data::load_requirement( jneeds.get_object( "inline" ), req_id );
            default_reqs.raw_reqs.emplace( req_id, 1 );
        }
    }

    if( check_blueprint_needs && !has_needs ) {
        bp_autocalc = true;
    }
}

void load_recipe_inline_reqs_and_steps(
    const JsonObject &jo, const std::string &type, const recipe_id &id, bool abstract,
    const recipe_steps_load_state &steps_state, const recipe_inherited_reqs &inherited,
    std::vector<std::pair<requirement_id, int>> &reqs_internal, std::vector<recipe_step> &steps_ )
{
    const requirement_id req_id( "inline_" + type + "_" + id.str() );
    // Step recipes legitimately have root-level components; suppress abstract
    // debugmsg for them (tools/qualities are already caught by field validation).
    requirement_data::load_requirement( jo, req_id, false,
                                        abstract && !steps_state.effectively_step_recipe );
    reqs_internal.emplace_back( req_id, 1 );

    // Parse recipe steps
    if( steps_state.child_has_steps ) {
        int step_index = 0;
        for( JsonObject step_jo : jo.get_array( "steps" ) ) {
            recipe_step step;
            step.load( step_jo, id.str(), step_index++ );
            steps_.emplace_back( std::move( step ) );
        }
        if( steps_.empty() ) {
            jo.throw_error( "steps array must not be empty" );
        }
    }

    if( !steps_state.effectively_step_recipe ) {
        if( inherited.tools && !jo.has_member( "tools" ) ) {
            debugmsg( "Recipe %s inherits from recipe that has tools, but does not have any of its own.  "
                      "This is probably an error.", id.str() );
        }

        if( inherited.qualities && !jo.has_member( "qualities" ) ) {
            debugmsg( "Recipe %s inherits from recipe that has qualities, but does not have any of its own.  "
                      "This is probably an error.", id.str() );
        }
    }
    if( inherited.components && !jo.has_member( "components" ) ) {
        debugmsg( "Recipe %s inherits from recipe that has components, but does not have any of its own.  "
                  "This is probably an error.", id.str() );
    }
}

} // namespace

void recipe::load( const JsonObject &jo, const std::string_view )
{
    const std::string type = jo.get_string( "type" );
    load_recipe_identity( jo, type, was_loaded, abstract, id, result_, name_, result_eocs,
                          never_learn, variant_, obsolete );

    // If it's an obsolete recipe, we don't need any more data, skip loading
    if( obsolete ) {
        return;
    }

    // --- Recipe steps detection and schema validation ---
    const recipe_steps_load_state steps_state = prepare_recipe_steps_state(
                jo, steps_, aggregate_proficiencies_, requirements_, deduped_requirements_,
                reqs_internal, proficiencies, time, batch_info, exertion );

    load_recipe_output_and_timing( jo, was_loaded, steps_state.effectively_step_recipe, time,
                                   difficulty, flags, rot_inherit_, character_resources, contained,
                                   container, container_variant, sealed, batch_info, charges,
                                   result_mult );

    load_recipe_skills_and_learning( jo, was_loaded, steps_state.effectively_step_recipe,
                                     skill_used, required_skills, character_requirements_,
                                     proficiencies, autolearn, autolearn_requirements,
                                     morale_modifier, exertion, never_learn, learn_by_disassembly,
                                     booksets, flags_to_delete );

    optional( jo, was_loaded, "using", reqs_external,
              weighted_string_id_reader<requirement_id, int> { 1 } );

    recipe_inherited_reqs inherited;
    if( !reqs_internal.empty() ) {
        requirement_data r_data = reqs_internal.front().first.obj();
        inherited.tools = !r_data.get_tools().empty();
        inherited.qualities = !r_data.get_qualities().empty();
        inherited.components = !r_data.get_components().empty();
    }

    // inline requirements are always replaced (cannot be inherited)
    reqs_internal.clear();

    // These cannot be inherited
    bp_autocalc = false;
    check_blueprint_needs = false;
    bp_build_reqs.reset();

    if( type == "recipe" ) {
        mandatory( jo, was_loaded, "category", category );
        mandatory( jo, was_loaded, "subcategory", subcategory );
        optional( jo, was_loaded, "description", description );

        if( jo.has_bool( "reversible" ) ) {
            mandatory( jo, was_loaded, "reversible", reversible );
        } else if( jo.has_object( "reversible" ) ) {
            reversible = true;
            // Convert duration to time in moves
            uncraft_time = to_moves<int>( read_from_json_string<time_duration>
                                          ( jo.get_object( "reversible" ).get_member( "time" ), time_duration::units ) );
        }

        load_recipe_byproducts( jo, id, this->reversible, true, byproducts, byproduct_group );
        load_recipe_blueprint( jo, type, id, result_, was_loaded, blueprint, bp_name,
                               bp_parameter_names, bp_resources, bp_provides, bp_requires,
                               bp_excludes, check_blueprint_needs, bp_build_reqs, bp_autocalc );
    } else if( type == "practice" ) {
        mandatory( jo, false, "name", name_ );
        mandatory( jo, was_loaded, "category", category );
        mandatory( jo, was_loaded, "subcategory", subcategory );
        optional( jo, was_loaded, "description", description );
        mandatory( jo, was_loaded, "practice_data", practice_data );

        load_recipe_byproducts( jo, id, this->reversible, false, byproducts, byproduct_group );
    } else if( type == "uncraft" ) {
        reversible = true;
    } else if( type == "nested_category" ) {
        mandatory( jo, false, "name", name_ );
        mandatory( jo, was_loaded, "category", category );
        mandatory( jo, was_loaded, "subcategory", subcategory );
        optional( jo, was_loaded, "description", description );
        mandatory( jo, was_loaded, "nested_category_data", nested_category_data );
    } else {
        jo.throw_error_at( "type", "unknown recipe type" );
    }

    load_recipe_inline_reqs_and_steps( jo, type, id, abstract, steps_state, inherited,
                                       reqs_internal, steps_ );
}

void recipe_step::load( const JsonObject &jo, const std::string &recipe_name, int step_index )
{
    jo.allow_omitted_members();

    mandatory( jo, false, "name", name );
    mandatory( jo, false, "time", time, time_duration_as_moves_reader{} );
    if( time <= 0 ) {
        jo.throw_error( "step time must be positive" );
    }
    mandatory( jo, false, "activity_level", exertion, activity_level_reader{} );

    optional( jo, false, "batch_time_factors", batch_info );
    if( batch_savings::linear *lin = std::get_if<batch_savings::linear>( &batch_info.data ) ) {
        if( lin->offset > time ) {
            jo.throw_error( "batch scaling time greater than step time" );
        }
    }
    jo.read( "proficiencies", proficiencies );

    if( jo.has_member( "components" ) ) {
        jo.throw_error( "step recipes must not have per-step components; "
                        "use root-level components" );
    }

    // Load external requirements via "using" syntax
    optional( jo, false, "using", reqs_external,
              weighted_string_id_reader<requirement_id, int> { 1 } );

    // Load inline tools/qualities for this step
    const requirement_id step_req_id( "inline_recipe_" + recipe_name + "_step_"
                                      + std::to_string( step_index ) );
    requirement_data::load_requirement( jo, step_req_id, false, false );
    reqs_internal.emplace_back( step_req_id, 1 );

    if( jo.has_member( "attention" ) ) {
        const std::string s = jo.get_string( "attention" );
        if( s == "none" ) {
            attention = step_attention::none;
        } else if( s == "unattended" ) {
            attention = step_attention::unattended;
        } else if( s == "supervised" ) {
            jo.throw_error( "supervised attention not yet supported" );
        } else {
            jo.throw_error( "invalid value for \"attention\": " + s );
        }
    }

    if( jo.has_member( "max_time" ) ) {
        time_duration d;
        mandatory( jo, false, "max_time", d );
        if( d <= time_duration::from_moves( time ) ) {
            jo.throw_error( "max_time must exceed step time" );
        }
        max_time = d;
    }
    if( jo.has_member( "grace_period" ) ) {
        if( !max_time.has_value() ) {
            jo.throw_error( "grace_period requires max_time" );
        }
        time_duration d;
        mandatory( jo, false, "grace_period", d );
        grace_period = d;
    }
    optional( jo, false, "unattend_message", unattend_message );
}
