#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void recipe_duration( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                      const std::int64_t moves )
{
    require_building_handle( token, def, "recipe" );
    if( moves < 0 ) {
        throw std::runtime_error( "recipe duration must be nonnegative" );
    }
    def.time_moves = moves;
}

void recipe_result_charges( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            const std::int64_t charges )
{
    require_building_handle( token, def, "recipe" );
    if( charges <= 0 || charges > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe result charges are outside the native range" );
    }
    def.result_charges = charges;
}

void recipe_component( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                       const std::string &id, const std::int64_t count,
                       const sol::optional<bool> &requirement,
                       const sol::optional<bool> &recoverable )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe component requires a non-empty id and positive count" );
    }
    def.components.push_back( {
        { id, count, requirement.value_or( false ), recoverable.value_or( true ) }
    } );
}

void recipe_component_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                           const sol::table &choices )
{
    require_building_handle( token, def, "recipe" );
    def.components.push_back( read_recipe_component_alternatives( choices ) );
}

void recipe_tool( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const std::string &id, const std::int64_t count,
                  const sol::optional<bool> &requirement )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "recipe tool requires a non-empty id and positive instance count" );
    }
    def.tools.push_back( { { id, -count, requirement.value_or( false ) } } );
}

void recipe_tool_charges( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                          const std::string &id, const std::int64_t charges,
                          const sol::optional<bool> &requirement )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || charges <= 0 || charges > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "recipe tool charges require a non-empty id and positive charge count" );
    }
    def.tools.push_back( { { id, charges, requirement.value_or( false ) } } );
}

void recipe_tool_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                      const sol::table &choices )
{
    require_building_handle( token, def, "recipe" );
    def.tools.push_back( read_recipe_tool_alternatives( choices ) );
}

void recipe_quality( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                     const std::string &id, const std::int64_t level, const std::int64_t count )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || level <= 0 || count <= 0 ||
        level > std::numeric_limits<int>::max() ||
        count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe quality needs an id, positive level, and positive count" );
    }
    def.qualities.push_back( { { id, level, count } } );
}

void recipe_quality_any( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const sol::table &choices )
{
    require_building_handle( token, def, "recipe" );
    def.qualities.push_back( read_quality_alternatives( choices,
            "recipe quality alternatives" ) );
}

void recipe_learn_by_disassembly( const std::shared_ptr<owner_token> &token,
                                  recipe_definition_data &def,
                                  const std::string &id, const std::int64_t level )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || level < 0 || level > MAX_SKILL ) {
        throw std::runtime_error( "disassembly learning needs a skill id and a valid skill level" );
    }
    def.disassembly_learning[id] = level;
}

void recipe_requires_skill( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            const std::string &id, const std::int64_t level )
{
    require_building_handle( token, def, "recipe" );
    def.add_required_skill( id, level );
}

void recipe_requires_stat( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                           const std::string &name, const std::int64_t minimum )
{
    require_building_handle( token, def, "recipe" );
    static const std::map<std::string_view, scaling_stat> stats = {
        { "strength", STAT_STR }, { "dexterity", STAT_DEX },
        { "intelligence", STAT_INT }, { "perception", STAT_PER }
    };
    const auto stat = stats.find( name );
    if( stat == stats.end() || minimum < 0 || minimum > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "recipe stat requirement needs a primary stat and a native non-negative minimum" );
    }
    if( minimum == 0 ) {
        def.required_stats.erase( stat->second );
    } else {
        def.required_stats[stat->second] = static_cast<int>( minimum );
    }
}

void recipe_requirement( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &id, const std::int64_t multiplier )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || multiplier == 0 ||
        multiplier < std::numeric_limits<int>::min() ||
        multiplier > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "recipe external requirement needs a non-empty id and non-zero native multiplier" );
    }
    auto &requirements = def.external_requirements;
    const auto existing = std::find_if( requirements.begin(), requirements.end(),
    [&]( const auto & entry ) {
        return entry.first == id;
    } );
    if( existing == requirements.end() ) {
        requirements.emplace_back( id, multiplier );
    } else {
        existing->second = multiplier;
    }
}

void recipe_proficiency( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &id, const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "recipe" );
    def.proficiencies.push_back( read_recipe_proficiency( id, options ) );
}

void recipe_book( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const std::string &id, const sol::optional<std::int64_t> &skill_level,
                  const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "recipe" );
    const std::int64_t level = skill_level.value_or( -1 );
    if( id.empty() || level < -1 || level > MAX_SKILL ) {
        throw std::runtime_error( "recipe book needs an id and valid skill level" );
    }
    recipe_definition_data::book_data book;
    book.level = static_cast<int>( level );
    if( options ) {
        book.name = read_text_option( *options, "name", {}, "recipe book name" );
        book.hidden = options->get_or( "hidden", false );
    }
    def.books[id] = std::move( book );
}

void recipe_learn_automatically( const std::shared_ptr<owner_token> &token,
                                 recipe_definition_data &def,
                                 const std::string &id, const std::int64_t level )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || level < 0 || level > MAX_SKILL ) {
        throw std::runtime_error( "recipe autolearn needs a skill id and a valid level" );
    }
    def.autolearn = true;
    def.autolearn_skills[id] = static_cast<int>( level );
}

void recipe_batch_discount_set( const std::shared_ptr<owner_token> &token,
                                recipe_definition_data &def,
                                const double max_percent, const std::int64_t at_batch )
{
    require_building_handle( token, def, "recipe" );
    def.batching.data = recipe_batch_discount( max_percent, at_batch );
}

void recipe_batch_setup_set( const std::shared_ptr<owner_token> &token,
                             recipe_definition_data &def, const std::int64_t moves,
                             const sol::optional<std::int64_t> &max_batch )
{
    require_building_handle( token, def, "recipe" );
    def.batching.data = recipe_batch_setup( moves, max_batch );
}

void recipe_step( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                  const sol::table &options )
{
    require_building_handle( token, def, "recipe" );
    recipe_step_definition_data step;
    step.name = read_text_option( options, "name", {}, "crafting step name" );
    step.moves = options.get<std::int64_t>( "duration_moves" );
    step.activity = options.get<double>( "activity_level" );
    step.unattended_message = read_text_option( options, "unattended_message", {},
        "crafting step unattended message" );
    const std::string attention = options.get_or( "attention", std::string( "none" ) );
    if( attention == "unattended" ) {
        step.attention = step_attention::unattended;
    } else if( attention != "none" ) {
        throw std::runtime_error( "unsupported crafting step attention '" + attention + "'" );
    }
    step.max_time = read_recipe_turns( options, "max_time_turns" );
    step.grace_period = read_recipe_turns( options, "grace_period_turns" );
    if( const auto batch = options.get<sol::optional<sol::table>>( "batch" ) ) {
        if( const auto setup = batch->get<sol::optional<std::int64_t>>( "setup_moves" ) ) {
            step.batching.data = recipe_batch_setup( *setup,
                batch->get<sol::optional<std::int64_t>>( "max_batch" ) );
        } else {
            step.batching.data = recipe_batch_discount( batch->get<double>( "discount_percent" ),
                batch->get<std::int64_t>( "at_batch" ) );
        }
    }
    if( const auto tools = options.get<sol::optional<sol::table>>( "tools" ) ) {
        const auto size = require_dense_array( *tools, "crafting step tool groups", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            step.tools.push_back( read_recipe_tool_alternatives( tools->raw_get<sol::table>( i ) ) );
        }
    }
    if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities" ) ) {
        const auto size = require_dense_array( *qualities, "crafting step quality groups", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            step.qualities.push_back( read_quality_alternatives( qualities->raw_get<sol::table>( i ),
                "crafting step quality alternatives" ) );
        }
    }
    if( const auto requirements = options.get<sol::optional<sol::table>>( "requirements" ) ) {
        const auto size = require_dense_array( *requirements, "crafting step requirements", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            const sol::table entry = requirements->raw_get<sol::table>( i );
            step.requirements.emplace_back( entry.get<std::string>( "id" ),
                                            entry.get_or<std::int64_t>( "multiplier", 1 ) );
        }
    }
    if( const auto proficiencies = options.get<sol::optional<sol::table>>( "proficiencies" ) ) {
        const auto size = require_dense_array( *proficiencies, "crafting step proficiencies", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            const sol::table entry = proficiencies->raw_get<sol::table>( i );
            step.proficiencies.push_back( read_recipe_proficiency( entry.get<std::string>( "id" ),
                    sol::optional<sol::table>( entry ) ) );
        }
    }
    def.steps.push_back( std::move( step ) );
}

void recipe_camp_blueprint( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                            const sol::table &options )
{
    require_building_handle( token, def, "recipe" );
    recipe_blueprint_data blueprint;
    blueprint.update = options.get<std::string>( "update" );
    if( blueprint.update.empty() ) {
        throw std::runtime_error( "camp blueprint needs an update mapgen ID" );
    }
    blueprint.name = read_text_option( options, "name", {}, "camp blueprint name" );
    blueprint.provides = read_blueprint_tokens( options, "provides" );
    blueprint.requires_tokens = read_blueprint_tokens( options, "requires" );
    blueprint.excludes = read_blueprint_tokens( options, "excludes" );
    blueprint.check_needs = options.get_or( "check_needs", true );
    if( const auto resources = options.get<sol::optional<sol::table>>( "resources" ) ) {
        const auto size = require_dense_array( *resources, "camp blueprint resources", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            const std::string id = resources->raw_get<std::string>( i );
            if( id.empty() ) {
                throw std::runtime_error( "camp blueprint resource needs an item ID" );
            }
            blueprint.resources.push_back( id );
        }
    }
    if( const auto parameters = options.get<sol::optional<sol::table>>( "parameter_labels" ) ) {
        for( const auto &[parameter, labels] : *parameters ) {
            if( !parameter.is<std::string>() || !labels.is<sol::table>() ) {
                throw std::runtime_error( "camp blueprint parameters must map names to value labels" );
            }
            auto &choices = blueprint.parameter_labels[parameter.as<std::string>()];
            for( const auto &[id, label] : labels.as<sol::table>() ) {
                if( !id.is<std::string>() ) {
                    throw std::runtime_error( "camp blueprint parameter values must have string IDs" );
                }
                choices.emplace( id.as<std::string>(),
                                 detail::read_singular_text( label, {}, "camp blueprint parameter label" ) );
            }
        }
    }
    if( const auto needs = options.get<sol::optional<sol::table>>( "needs" ) ) {
        blueprint.needs = read_blueprint_needs( *needs );
    }
    if( !blueprint.parameter_labels.empty() && ( blueprint.needs || !blueprint.check_needs ) ) {
        throw std::runtime_error( "parameterized camp blueprints need automatic requirements" );
    }
    def.blueprint = std::move( blueprint );
}

void recipe_byproduct( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                       const std::string &id, const std::int64_t count )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() || count <= 0 ) {
        throw std::runtime_error( "recipe byproduct needs an item id and positive count" );
    }
    int &total = def.byproducts[id];
    if( count > std::numeric_limits<int>::max() - total ) {
        throw std::runtime_error( "recipe byproduct count is outside the native range" );
    }
    total += static_cast<int>( count );
}

void recipe_byproducts_from_group( const std::shared_ptr<owner_token> &token,
                                   recipe_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() ) {
        throw std::runtime_error( "recipe byproduct group needs an id" );
    }
    def.byproduct_group = id;
}

void recipe_remove_result_flag( const std::shared_ptr<owner_token> &token,
                                recipe_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "recipe" );
    if( id.empty() ) {
        throw std::runtime_error( "recipe result flag needs an id" );
    }
    def.removed_result_flags.insert( id );
}

void recipe_on_complete( const std::shared_ptr<owner_token> &token, recipe_definition_data &def,
                         const std::string &handler_id )
{
    require_building_handle( token, def, "recipe" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "recipe completion handler id cannot be empty" );
    }
    def.result_handler = handler_id;
}

void plant_lifecycle_on( const std::shared_ptr<owner_token> &token,
                         plant_lifecycle_definition_data &def,
                         const std::string &phase, const std::string &handler_id )
{
    require_building_handle( token, def, "plant lifecycle" );
    static const std::set<std::string> phases = {
        "plant", "grow", "mature", "overgrow", "harvest", "fertilize", "water"
    };
    if( phases.count( phase ) == 0 ) {
        throw std::runtime_error( "unknown plant lifecycle phase '" + phase + "'" );
    }
    if( handler_id.empty() ) {
        throw std::runtime_error( "plant lifecycle handler id cannot be empty" );
    }
    def.handlers[phase] = handler_id;
}

void nested_recipe_category_recipe( const std::shared_ptr<owner_token> &token,
                                    recipe_definition_data &def,
                                    const std::string &id, const sol::optional<bool> &optional )
{
    require_building_handle( token, def, "nested recipe category" );
    if( id.empty() || !def.nested_recipes.emplace( id, optional.value_or( false ) ).second ) {
        throw std::runtime_error(
            "nested recipe category requires unique non-empty recipe ids" );
    }
}

void nested_recipe_category_requires_skill( const std::shared_ptr<owner_token> &token,
        recipe_definition_data &def, const std::string &id, const std::int64_t level )
{
    require_building_handle( token, def, "nested recipe category" );
    def.add_required_skill( id, level );
}

void requirement_component( const std::shared_ptr<owner_token> &token,
                            requirement_definition_data &def, const std::string &id,
                            const std::int64_t count, const sol::optional<bool> &requirement )
{
    require_building_handle( token, def, "requirement" );
    if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "requirement component needs an id and positive count" );
    }
    def.components.push_back( { { id, count, requirement.value_or( false ) } } );
}

void requirement_component_any( const std::shared_ptr<owner_token> &token,
                                requirement_definition_data &def, const sol::table &choices )
{
    require_building_handle( token, def, "requirement" );
    const std::size_t count = require_dense_array(
                                  choices, "requirement component alternatives", 1 );
    std::vector<component_requirement> group;
    group.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table choice = choices.raw_get<sol::table>( index );
        const std::string id = choice.get_or( "id", std::string() );
        const std::int64_t amount = choice.get_or<std::int64_t>( "count", 1 );
        if( id.empty() || amount <= 0 || amount > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "requirement component alternative needs an id and positive count" );
        }
        group.push_back( { id, amount, choice.get_or( "requirement", false ) } );
    }
    def.components.push_back( std::move( group ) );
}

void requirement_tool( const std::shared_ptr<owner_token> &token,
                       requirement_definition_data &def, const std::string &id,
                       const std::int64_t count, const sol::optional<bool> &requirement )
{
    require_building_handle( token, def, "requirement" );
    if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "requirement tool needs an id and positive count" );
    }
    def.tools.push_back( { { id, -count, requirement.value_or( false ) } } );
}

void requirement_tool_charges( const std::shared_ptr<owner_token> &token,
                               requirement_definition_data &def, const std::string &id,
                               const std::int64_t charges, const sol::optional<bool> &requirement )
{
    require_building_handle( token, def, "requirement" );
    if( id.empty() || charges <= 0 || charges > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "requirement tool charges need an id and positive amount" );
    }
    def.tools.push_back( { { id, charges, requirement.value_or( false ) } } );
}

void requirement_tool_any( const std::shared_ptr<owner_token> &token,
                           requirement_definition_data &def, const sol::table &choices )
{
    require_building_handle( token, def, "requirement" );
    const std::size_t count = require_dense_array(
                                  choices, "requirement tool alternatives", 1 );
    std::vector<component_requirement> group;
    group.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table choice = choices.raw_get<sol::table>( index );
        const std::string id = choice.get_or( "id", std::string() );
        const sol::object raw_count = choice.raw_get<sol::object>( "count" );
        const sol::object raw_charges = choice.raw_get<sol::object>( "charges" );
        if( raw_count.valid() && raw_count.get_type() != sol::type::nil &&
            raw_charges.valid() && raw_charges.get_type() != sol::type::nil ) {
            throw std::runtime_error(
                "requirement tool alternative cannot specify count and charges" );
        }
        const bool charges = raw_charges.valid() &&
                             raw_charges.get_type() != sol::type::nil;
        const std::int64_t amount = charges ? raw_charges.as<std::int64_t>() :
                                    choice.get_or<std::int64_t>( "count", 1 );
        if( id.empty() || amount <= 0 || amount > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "requirement tool alternative needs an id and positive amount" );
        }
        group.push_back( { id, charges ? amount : -amount,
                           choice.get_or( "requirement", false ) } );
    }
    def.tools.push_back( std::move( group ) );
}

void requirement_quality( const std::shared_ptr<owner_token> &token,
                          requirement_definition_data &def, const std::string &id,
                          const std::int64_t level, const std::int64_t count )
{
    require_building_handle( token, def, "requirement" );
    if( id.empty() || level <= 0 || count <= 0 ||
        level > std::numeric_limits<int>::max() ||
        count > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "requirement quality needs an id, positive level, and positive count" );
    }
    def.qualities.push_back( { { id, level, count } } );
}

void requirement_quality_any( const std::shared_ptr<owner_token> &token,
                              requirement_definition_data &def, const sol::table &choices )
{
    require_building_handle( token, def, "requirement" );
    def.qualities.push_back( read_quality_alternatives( choices,
            "requirement quality alternatives" ) );
}

std::shared_ptr<recipe_definition_data> build_recipe_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<recipe_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->result = options.get_or( "result", std::string() );
    definition->name = read_text_option( options, "name", {}, "recipe name" );
    definition->description = read_text_option( options, "description", {}, "recipe description" );
    if( const sol::optional<sol::table> flags = options.get<sol::optional<sol::table>>( "flags" ) ) {
        const std::size_t count = require_dense_array( *flags, "recipe flags", 0, 256 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string flag = flags->raw_get<std::string>( index );
            if( flag.empty() ) {
                throw std::runtime_error( "recipe flag cannot be empty" );
            }
            definition->flags.insert( flag );
        }
    }
    definition->uncraft = options.get_or( "uncraft", false );
    definition->obsolete = options.get_or( "obsolete", false );
    definition->category = options.get_or(
                               "category", std::string( definition->uncraft ? "" : "CC_OTHER" ) );
    definition->subcategory = options.get_or(
                                  "subcategory", std::string( definition->uncraft ? "" : "CSC_OTHER_OTHER" ) );
    definition->skill = options.get_or( "skill", std::string() );
    definition->difficulty = options.get_or<std::int64_t>( "difficulty", 0 );
    definition->time_moves = options.get_or<std::int64_t>( "duration_moves", 100 );
    definition->result_multiplier = options.get_or<std::int64_t>( "result_multiplier", 1 );
    definition->autolearn = options.get_or( "autolearn", true );
    definition->never_learn = options.get_or( "never_learn", false );
    definition->disassembly_moves = options.get_or<std::int64_t>( "disassembly_moves", 0 );
    definition->reversible = options.get_or( "reversible", false ) || definition->disassembly_moves > 0;
    definition->variant = options.get_or( "variant", std::string() );
    definition->container = options.get_or( "container", std::string() );
    definition->contained = !definition->container.empty() || options.get_or( "contained", false );
    definition->sealed = options.get_or( "sealed", true );
    definition->container_variant = options.get_or( "container_variant", std::string() );
    const sol::object practice = options["practice"];
    if( practice.is<sol::table>() ) {
        definition->practice = read_practice_recipe( practice.as<sol::table>() );
    } else if( practice.valid() && practice.get_type() != sol::type::nil && !practice.is<bool>() ) {
        throw std::runtime_error( "practice recipe needs a practice definition" );
    }
    if( const auto resources = options.get<sol::optional<sol::table>>( "character_resources" ) ) {
        const auto mana = resources->get_or<std::int64_t>( "mana", 0 );
        const auto stamina = resources->get_or<std::int64_t>( "stamina", 0 );
        if( mana < 0 || mana > std::numeric_limits<int>::max() ||
            stamina < 0 || stamina > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe character resource cost is outside the native range" );
        }
        definition->character_resources.mana = static_cast<int>( mana );
        definition->character_resources.stamina = static_cast<int>( stamina );
    }
    definition->activity_level = options.get_or( "activity_level", 1.0 );
    const std::int64_t morale_bonus = options.get_or<std::int64_t>( "morale_bonus", 0 );
    const std::int64_t morale_turns = options.get_or<std::int64_t>( "morale_duration_turns", 0 );
    if( morale_bonus < std::numeric_limits<int>::min() ||
        morale_bonus > std::numeric_limits<int>::max() ||
        morale_turns < 0 || morale_turns > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe morale bonus or duration is outside the native range" );
    }
    definition->morale_bonus = static_cast<int>( morale_bonus );
    definition->morale_duration = time_duration::from_turns( static_cast<int>( morale_turns ) );
    definition->result_handler = options.get_or(
                                     "on_complete",
                                     options.get_or( "result_handler", std::string() ) );
    definition->scripted_output = options.get_or( "scripted_output", false );
    return definition;
}

std::shared_ptr<plant_lifecycle_definition_data> build_plant_lifecycle_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<plant_lifecycle_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->target = options.get_or( "target", std::string( "seed" ) );
    for( const char *phase : {
             "plant", "grow", "mature", "overgrow", "harvest", "fertilize", "water"
         } ) {
        const std::string handler = options.get_or(
                                        std::string( "on_" ) + phase, std::string() );
        if( !handler.empty() ) {
            definition->handlers.emplace( phase, handler );
        }
    }
    return definition;
}

std::shared_ptr<recipe_definition_data> build_nested_recipe_category_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<recipe_definition_data>();
    definition->nested_category = true;
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name", {},
                                         "nested recipe category name" );
    definition->description = read_text_option( options, "description", {},
        "nested recipe category description" );
    definition->category = options.get_or( "category", std::string() );
    definition->subcategory = options.get_or( "subcategory", std::string() );
    definition->activity_level = options.get_or( "activity_level", 1.0 );
    definition->skill = options.get_or( "skill", std::string() );
    definition->difficulty = options.get_or<std::int64_t>( "difficulty", 0 );
    return definition;
}

std::shared_ptr<requirement_definition_data> build_requirement_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<requirement_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name", {}, "requirement name" );
    return definition;
}

void retire_recipe_definition(
    const std::shared_ptr<owner_token> &token, std::vector<recipe_registration> &recipes,
    const std::string &id, const std::string &result )
{
    require_building_tx( token );
    auto definition = std::make_shared<recipe_definition_data>();
    definition->id = id;
    definition->result = result;
    definition->obsolete = true;
    definition->registered = true;
    recipes.push_back( { definition_operation::upsert, std::move( definition ) } );
}

void stage_uncraft_recipe(
    const std::shared_ptr<owner_token> &tx_token, std::vector<recipe_registration> &recipes,
    const std::shared_ptr<recipe_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token )
{
    if( def_token != tx_token || !def->uncraft ) {
        throw std::runtime_error(
            "upsert_uncraft requires a disassembly definition owned by this Mod" );
    }
    require_building_handle( def_token, *def, "recipe" );
    def->registered = true;
    recipes.push_back( { definition_operation::upsert, def } );
}

void stage_merged_requirement(
    const std::shared_ptr<owner_token> &tx_token,
    std::vector<requirement_registration> &requirements,
    const std::shared_ptr<requirement_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token,
    const std::shared_ptr<requirement_definition_data> &alt_def,
    const std::shared_ptr<owner_token> &alt_token )
{
    if( def_token != tx_token ) {
        throw std::runtime_error( "cannot merge a requirement owned by another Mod" );
    }
    require_building_handle( def_token, *def, "requirement" );
    if( alt_def ) {
        if( alt_token != tx_token || alt_def == def ) {
            throw std::runtime_error( "requirement alternatives need a separate builder from this Mod" );
        }
        require_building_handle( alt_token, *alt_def, "requirement alternatives" );
        if( !alt_def->id.empty() || !alt_def->name.empty() ) {
            throw std::runtime_error( "requirement alternatives cannot have an id or a name" );
        }
        alt_def->registered = true;
        def->alternatives = alt_def;
    }
    def->merge = true;
    def->registered = true;
    requirements.push_back( { definition_operation::add, def } );
}

std::shared_ptr<recipe_definition_data> clone_recipe_for_edit(
    const std::shared_ptr<owner_token> &token,
    const std::vector<recipe_registration> &recipes, const std::string &id, const bool nested_only )
{
    require_building_tx( token );
    const auto found = std::find_if( recipes.rbegin(), recipes.rend(),
    [&id]( const recipe_registration & entry ) {
        return entry.definition->id == id;
    } );
    if( nested_only ) {
        if( found == recipes.rend() || !found->definition->nested_category ) {
            throw std::runtime_error(
                "edit_nested_recipe_category requires a nested category staged earlier by this Mod" );
        }
    } else {
        if( found == recipes.rend() ) {
            throw std::runtime_error( "edit_recipe requires a recipe staged earlier by this Mod" );
        }
    }
    auto definition = std::make_shared<recipe_definition_data>( *found->definition );
    if( !nested_only && definition->nested_category ) {
        throw std::runtime_error(
            "edit_recipe cannot edit a nested category; use edit_nested_recipe_category" );
    }
    definition->registered = false;
    return definition;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
