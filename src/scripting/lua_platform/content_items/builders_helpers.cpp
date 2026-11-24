#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

const void *lua_object_metatable_key( const sol::object &value )
{
    lua_State *L = value.lua_state();
    if( L == nullptr || !value.valid() ) {
        return nullptr;
    }
    value.push( L );
    const void *mt = nullptr;
    if( lua_getmetatable( L, -1 ) != 0 ) {
        mt = lua_topointer( L, -1 );
        lua_pop( L, 1 );
    }
    lua_pop( L, 1 );
    return mt;
}

quality_level read_item_quality( const std::string &id, const std::int64_t level,
                                 const double speed )
{
    if( id.empty() || level < std::numeric_limits<int>::min() ||
        level > std::numeric_limits<int>::max() || !std::isfinite( speed ) ||
        speed <= 0.0 || speed > std::numeric_limits<float>::max() ||
        static_cast<float>( speed ) == 0.0f ) {
        throw std::runtime_error( "item quality requires an id, native level and positive speed" );
    }
    return { id, level, static_cast<float>( speed ) };
}


int item_option_int( const std::int64_t value, const char *field )
{
    if( value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( std::string( field ) + " exceeds the native item integer range" );
    }
    return static_cast<int>( value );
}

float item_option_float( const sol::table &options, const char *field, double fallback )
{
    const double value = options.get_or<double>( field, fallback );
    if( !std::isfinite( value ) || std::abs( value ) > std::numeric_limits<float>::max() ) {
        throw std::invalid_argument( std::string( field ) + " exceeds the native item number range" );
    }
    return static_cast<float>( value );
}

std::optional<int> read_nonnegative_item_int( const sol::table &options, const char *field )
{
    const auto raw = options.get<sol::optional<std::int64_t>>( field );
    if( !raw ) {
        return std::nullopt;
    }
    const int value = item_option_int( *raw, field );
    if( value < 0 ) {
        throw std::invalid_argument( std::string( field ) + " cannot be negative" );
    }
    return value;
}

damage_instance read_item_damage( const sol::table &entries )
{
    const std::size_t count = require_dense_array( entries, "item damage entries", 0 );
    damage_instance result;
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table options = entries.raw_get<sol::table>( index );
        const std::string type = options.get<std::string>( "type" );
        if( type.empty() ) {
            throw std::invalid_argument( "item damage type cannot be empty" );
        }
        result.add_damage( damage_type_id( type ),
                           item_option_float( options, "amount", 0.0 ),
                           item_option_float( options, "armor_penetration", 0.0 ),
                           item_option_float( options, "armor_multiplier", 1.0 ),
                           item_option_float( options, "damage_multiplier", 1.0 ),
                           item_option_float( options, "constant_armor_multiplier", 1.0 ),
                           item_option_float( options, "constant_damage_multiplier", 1.0 ) );
    }
    return result;
}

throw_correction_data read_throw_correction( const sol::table &options )
{
    throw_correction_data correction;
    if( const auto flags = options.get<sol::optional<sol::table>>( "required_flags" ) ) {
        const std::size_t count = require_dense_array( *flags, "throw correction flag alternatives", 0 );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table required = flags->raw_get<sol::table>( i );
            const std::size_t clause_size = require_dense_array( required, "throw correction flag clause", 1 );
            std::vector<flag_id> clause;
            for( std::size_t j = 1; j <= clause_size; ++j ) {
                clause.emplace_back( required.raw_get<std::string>( j ) );
            }
            correction.required_flags.push_back( std::move( clause ) );
        }
    }
    if( const auto ammo = options.get<sol::optional<sol::table>>( "allowed_ammo" ) ) {
        const std::size_t count = require_dense_array( *ammo, "throw correction ammunition types", 0 );
        for( std::size_t index = 1; index <= count; ++index ) {
            correction.allowed_ammo.emplace( ammo->raw_get<std::string>( index ) );
        }
    }
    const auto mass = [&options]( const char *field ) -> std::optional<units::mass> {
        const auto value = options.get<sol::optional<std::int64_t>>( field );
        if( !value )
        {
            return std::nullopt;
        }
        if( *value < 0 )
        {
            throw std::invalid_argument( std::string( field ) + " cannot be negative" );
        }
        return units::from_milligram( *value );
    };
    correction.min_weight = mass( "min_mass_milligrams" );
    correction.max_weight = mass( "max_mass_milligrams" );
    if( correction.min_weight && correction.max_weight &&
        *correction.min_weight > *correction.max_weight ) {
        throw std::invalid_argument( "throw correction minimum mass exceeds its maximum" );
    }
    if( const auto volume = read_nonnegative_item_int( options, "max_volume_ml" ) ) {
        correction.max_volume = units::from_milliliter( *volume );
    }
    if( const auto length = read_nonnegative_item_int( options, "max_length_mm" ) ) {
        correction.max_length = units::from_millimeter( *length );
    }
    correction.full_bonus_skill = read_nonnegative_item_int( options, "full_bonus_skill" );
    correction.damage_multiplier = item_option_float( options, "damage_multiplier", 1.0 );
    correction.range_multiplier = item_option_float( options, "range_multiplier", 1.0 );
    correction.stamina_multiplier = item_option_float( options, "stamina_multiplier", 1.0 );
    correction.dispersion_multiplier = item_option_float( options, "dispersion_multiplier", 1.0 );
    correction.speed_multiplier = item_option_float( options, "speed_multiplier", 1.0 );
    correction.weight_multiplier = item_option_float( options, "weight_multiplier", 1.0 );
    correction.was_loaded = true;
    return correction;
}

item_transformation read_item_transformation( const sol::table &options )
{
    item_transformation result;
    result.target = itype_id( options.get_or( "target", std::string() ) );
    result.target_group = item_group_id( options.get_or( "target_group", std::string() ) );
    result.container = itype_id( options.get_or( "container", std::string() ) );
    result.ammo_type = itype_id( options.get_or( "ammo_type", std::string() ) );
    result.variant_type = options.get_or( "variant", std::string( "<any>" ) );
    result.sealed = options.get_or( "sealed", true );
    const auto charges = options.get<sol::optional<std::int64_t>>( "charges" );
    if( charges ) {
        result.ammo_qty = item_option_int( *charges, "transformation charges" );
    }
    if( const auto range = options.get<sol::optional<sol::table>>( "random_charges" ) ) {
        if( charges ) {
            throw std::invalid_argument( "item transformation cannot specify fixed and random charges" );
        }
        const std::size_t count = require_dense_array( *range, "transformation random charges", 2 );
        result.random_ammo_qty.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            result.random_ammo_qty.push_back( item_option_int( range->raw_get<std::int64_t>( i ),
                "transformation random charges" ) );
        }
    }
    const int timer = item_option_int( options.get_or<std::int64_t>( "timer_turns", 0 ),
                                       "transformation timer" );
    if( result.target.is_empty() == result.target_group.is_empty() ||
        ( !result.container.is_empty() && ( !result.ammo_type.is_empty() || result.target.is_empty() ) ) ||
        timer < 0 ) {
        throw std::invalid_argument( "invalid item transformation target, packaging, ammunition or timer" );
    }
    result.target_timer = time_duration::from_turns( timer );
    return result;
}


item_transform_action read_item_transform_action( const sol::table &options )
{
    item_transform_action action;
    action.result = read_item_transformation( options.get<sol::table>( "result" ) );
    action.message = read_text_option( options, "message", {}, "item transform message" );
    action.menu_text = read_text_option( options, "menu_text", {}, "item transform menu text" );
    action.moves = item_option_int( options.get_or<std::int64_t>( "moves", 0 ),
                                    "item transform move cost" );
    if( action.moves < 0 ) {
        throw std::invalid_argument( "item transform move cost cannot be negative" );
    }
    action.need_empty = options.get_or( "need_empty", false );
    action.need_wielding = options.get_or( "need_wielding", false );
    action.need_worn = options.get_or( "need_worn", false );
    action.chance = read_nonnegative_item_int( options, "chance" ).value_or( 100 );
    action.sound_volume = item_option_int( options.get_or<std::int64_t>( "sound_volume", 0 ),
                                           "item transform sound volume" );
    action.need_charges = read_nonnegative_item_int( options, "need_charges" ).value_or( 0 );
    action.need_fire = read_nonnegative_item_int( options, "need_fire" ).value_or( 0 );
    action.ammo_scale = read_nonnegative_item_int( options, "ammo_scale" );
    action.set_timer = options.get_or( "set_timer", false );
    if( action.chance > 100 || ( action.set_timer && action.result.target_timer != 0_seconds ) ) {
        throw std::invalid_argument( "item transform chance or timer is invalid" );
    }
    const auto read_message = [&options]( const char *field ) -> std::optional<authored_text> {
        const sol::object value = options[field];
        if( value.valid() && value.get_type() != sol::type::nil )
        {
            return read_singular_text( value, {}, field );
        }
        return std::nullopt;
    };
    action.damage_failure_message = read_message( "damage_failure_message" );
    action.need_charges_message = read_message( "need_charges_message" );
    action.need_fire_message = read_message( "need_fire_message" );
    if( const auto minimum_age = options.get<sol::optional<std::int64_t>>( "minimum_age_turns" ) ) {
        action.minimum_age = item_option_int( *minimum_age, "item transform minimum age" );
        action.not_ready = read_text_option( options, "not_ready_message", {},
                                             "delayed transform message" );
        if( *action.minimum_age < 0 || action.not_ready.empty() ) {
            throw std::invalid_argument( "delayed item transform requires a nonnegative age and a message" );
        }
    }
    return action;
}

std::unique_ptr<iuse_transform> make_item_transform_actor( const item_transform_action &action )
{
    std::unique_ptr<iuse_transform> actor;
    if( action.minimum_age ) {
        auto delayed = std::make_unique<delayed_transform_iuse>();
        delayed->transform_age = *action.minimum_age;
        delayed->not_ready_msg = action.not_ready.native();
        actor = std::move( delayed );
    } else {
        actor = std::make_unique<iuse_transform>();
    }
    actor->transform = action.result;
    actor->msg_transform = action.message.native();
    actor->menu_text = action.menu_text.native();
    actor->moves = action.moves;
    actor->need_empty = action.need_empty;
    actor->need_wielding = action.need_wielding;
    actor->need_worn = action.need_worn;
    actor->chance = action.chance;
    actor->sound_volume = action.sound_volume;
    actor->need_charges = action.need_charges;
    actor->need_fire = action.need_fire;
    actor->set_timer = action.set_timer;
    actor->damage_failure_msg = action.damage_failure_message ?
                                action.damage_failure_message->native() :
                                to_translation( "Activation of your damaged %s fails." );
    actor->need_charges_msg = action.need_charges_message ? action.need_charges_message->native() :
                              to_translation( "The %s is empty!" );
    actor->need_fire_msg = action.need_fire_message ? action.need_fire_message->native() :
                           to_translation( "You need a source of fire!" );
    return actor;
}


std::vector<quality_requirement_definition> read_quality_alternatives( const sol::table &choices,
        const std::string_view description )
{
    const std::size_t count = require_dense_array(
                                  choices, description, 1 );
    std::vector<quality_requirement_definition> group;
    group.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table choice = choices.raw_get<sol::table>( index );
        quality_requirement_definition entry;
        entry.id = choice.get_or( "id", std::string() );
        entry.level = choice.get_or<std::int64_t>( "level", 1 );
        entry.count = choice.get_or<std::int64_t>( "count", 1 );
        if( entry.id.empty() || entry.level <= 0 || entry.count <= 0 ||
            entry.level > std::numeric_limits<int>::max() ||
            entry.count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                std::string( description ) + " contain invalid values" );
        }
        group.push_back( std::move( entry ) );
    }
    return group;
}


std::optional<time_duration> read_recipe_turns( const sol::table &options, const char *key )
{
    const auto turns = options.get<sol::optional<std::int64_t>>( key );
    if( !turns ) {
        return std::nullopt;
    }
    if( *turns < 0 || *turns > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( std::string( key ) + " is outside the native duration range" );
    }
    return time_duration::from_turns( static_cast<int>( *turns ) );
}

recipe_proficiency_data read_recipe_proficiency( const std::string &id,
        const sol::optional<sol::table> &options )
{
    if( id.empty() ) {
        throw std::runtime_error( "recipe proficiency id cannot be empty" );
    }
    recipe_proficiency_data value;
    value.id = id;
    if( options ) {
        value.required = options->get_or( "required", false );
        value.time_multiplier = options->get_or( "time_multiplier", 0.0 );
        if( const auto penalty = options->get<sol::optional<double>>( "skill_penalty" ) ) {
            value.skill_penalty = *penalty;
            value.skill_penalty_assigned = true;
        }
        value.learning_time_multiplier = options->get_or( "learning_time_multiplier", 1.0 );
        value.max_experience = read_recipe_turns( *options, "max_experience_turns" );
    }
    return value;
}

recipe_proficiency make_recipe_proficiency( const recipe_proficiency_data &source )
{
    recipe_proficiency native;
    native.id = proficiency_id( source.id );
    native.required = source.required;
    native.time_multiplier = static_cast<float>( source.time_multiplier );
    native.skill_penalty = static_cast<float>( source.skill_penalty );
    native._skill_penalty_assigned = source.skill_penalty_assigned;
    native.learning_time_mult = static_cast<float>( source.learning_time_multiplier );
    native.max_experience = source.max_experience;
    return native;
}


requirement_id recipe_root_requirement_id( const recipe_id &id,
        const recipe_definition_data &definition )
{
    const char *prefix = definition.uncraft ? "inline_uncraft_" :
                         definition.practice ? "inline_practice_" : "inline_recipe_";
    return requirement_id( prefix + id.str() );
}


requirement_data native_requirement_groups( const requirement_definition_data &source )
{
    requirement_data::alter_item_comp_vector components;
    for( const auto &source_group : source.components ) {
        std::vector<item_comp> group;
        group.reserve( source_group.size() );
        for( const component_requirement &component : source_group ) {
            item_comp native( itype_id( component.id ), static_cast<int>( component.count ) );
            native.requirement = component.requirement;
            group.push_back( std::move( native ) );
        }
        components.push_back( std::move( group ) );
    }
    requirement_data::alter_tool_comp_vector tools;
    for( const auto &source_group : source.tools ) {
        std::vector<tool_comp> group;
        group.reserve( source_group.size() );
        for( const component_requirement &tool : source_group ) {
            tool_comp native( itype_id( tool.id ), static_cast<int>( tool.count ) );
            native.requirement = tool.requirement;
            group.push_back( std::move( native ) );
        }
        tools.push_back( std::move( group ) );
    }
    requirement_data::alter_quali_req_vector qualities;
    for( const auto &source_group : source.qualities ) {
        std::vector<quality_requirement> group;
        group.reserve( source_group.size() );
        for( const quality_requirement_definition &quality : source_group ) {
            group.emplace_back( quality_id( quality.id ), static_cast<int>( quality.count ),
                                static_cast<int>( quality.level ) );
        }
        qualities.push_back( std::move( group ) );
    }
    return requirement_data( tools, qualities, components );
}

requirement_source_layer native_requirement_layer( const requirement_definition_data &source,
        const std::string &owner )
{
    return {
        native_requirement_groups( source ),
        source.alternatives ? std::make_optional( native_requirement_groups( *source.alternatives ) ) :
        std::nullopt,
        owner, !source.merge
    };
}


std::vector<component_requirement> read_recipe_component_alternatives( const sol::table &choices )
{
    const std::size_t count = require_dense_array(
                                  choices, "recipe component alternatives", 1, 128 );
    std::vector<component_requirement> group;
    group.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = choices.raw_get<sol::object>( index );
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "recipe component alternatives must be tables" );
        }
        const sol::table choice = value.as<sol::table>();
        const std::string id = choice.get_or( "id", std::string() );
        const std::int64_t count = choice.get_or<std::int64_t>( "count", 1 );
        if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe component alternative requires an id and positive count" );
        }
        group.push_back( { id, count, choice.get_or( "requirement", false ),
                           choice.get_or( "recoverable", true ) } );
    }
    return group;
}

std::vector<component_requirement> read_recipe_tool_alternatives( const sol::table &choices )
{
    const std::size_t count = require_dense_array(
                                  choices, "recipe tool alternatives", 1, 128 );
    std::vector<component_requirement> group;
    group.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = choices.raw_get<sol::object>( index );
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "recipe tool alternatives must be tables" );
        }
        const sol::table choice = value.as<sol::table>();
        const std::string id = choice.get_or( "id", std::string() );
        const sol::object raw_count = choice.raw_get<sol::object>( "count" );
        const sol::object raw_charges = choice.raw_get<sol::object>( "charges" );
        if( raw_count.valid() && raw_count.get_type() != sol::type::nil &&
            raw_charges.valid() && raw_charges.get_type() != sol::type::nil ) {
            throw std::runtime_error(
                "recipe tool alternative cannot specify both count and charges" );
        }
        const bool consumes_charges = raw_charges.valid() &&
                                      raw_charges.get_type() != sol::type::nil;
        const std::int64_t amount = consumes_charges ?
                                    raw_charges.as<std::int64_t>() :
                                    choice.get_or<std::int64_t>( "count", 1 );
        if( id.empty() || amount <= 0 || amount > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "recipe tool alternative requires an id and positive amount" );
        }
        group.push_back( { id, consumes_charges ? amount : -amount,
                           choice.get_or( "requirement", false ) } );
    }
    return group;
}

batch_savings::linear recipe_batch_setup( std::int64_t moves,
        const sol::optional<std::int64_t> &max_batch )
{
    if( moves < 0 || max_batch.value_or( 1 ) < 1 ||
        max_batch.value_or( 1 ) > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe batch setup needs a non-negative duration and a positive maximum" );
    }
    return { moves, max_batch ? std::make_optional( static_cast<int>( *max_batch ) ) : std::nullopt };
}

batch_savings::logistic recipe_batch_discount( double max_percent, std::int64_t at_batch )
{
    if( !std::isfinite( max_percent ) || max_percent < 0.0 || max_percent > 100.0 ||
        at_batch < 1 || at_batch > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe batch discount needs a percentage and a positive batch size" );
    }
    return { max_percent / 100.0, static_cast<int>( at_batch ) };
}

requirement_data make_recipe_requirements(
    const std::vector<std::vector<component_requirement>> &tool_groups,
    const std::vector<std::vector<quality_requirement_definition>> &quality_groups,
    const std::vector<std::vector<component_requirement>> &component_groups = {} )
{
    requirement_data::alter_item_comp_vector components;
    for( const std::vector<component_requirement> &group : component_groups ) {
        std::vector<item_comp> alternatives;
        for( const component_requirement &component : group ) {
            item_comp native_component( itype_id( component.id ),
                                        static_cast<int>( component.count ) );
            native_component.requirement = component.requirement;
            native_component.recoverable = component.recoverable;
            alternatives.push_back( native_component );
        }
        components.push_back( std::move( alternatives ) );
    }
    requirement_data::alter_tool_comp_vector tools;
    for( const std::vector<component_requirement> &group : tool_groups ) {
        std::vector<tool_comp> alternatives;
        for( const component_requirement &tool : group ) {
            tool_comp native_tool( itype_id( tool.id ), static_cast<int>( tool.count ) );
            native_tool.requirement = tool.requirement;
            alternatives.push_back( native_tool );
        }
        tools.push_back( std::move( alternatives ) );
    }
    requirement_data::alter_quali_req_vector qualities;
    for( const auto &group : quality_groups ) {
        auto &alternatives = qualities.emplace_back();
        for( const quality_requirement_definition &quality : group ) {
            alternatives.emplace_back( quality_id( quality.id ), static_cast<int>( quality.count ),
                                       static_cast<int>( quality.level ) );
        }
    }
    return requirement_data( tools, qualities, components );
}

blueprint_tokens read_blueprint_tokens( const sol::table &options, const char *field )
{
    blueprint_tokens result;
    if( const auto entries = options.get<sol::optional<sol::table>>( field ) ) {
        const auto size = require_dense_array( *entries, field, 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            const sol::table token = entries->raw_get<sol::table>( i );
            const std::string id = token.get<std::string>( "id" );
            const auto amount = token.get_or<std::int64_t>( "amount", 1 );
            if( id.empty() || amount <= 0 || amount > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "blueprint token needs an ID and a positive amount" );
            }
            result.emplace_back( id, static_cast<int>( amount ) );
        }
    }
    return result;
}

recipe_blueprint_needs_data read_blueprint_needs( const sol::table &options )
{
    recipe_blueprint_needs_data needs;
    const auto moves = options.get_or<std::int64_t>( "duration_moves", 0 );
    if( moves < 0 || moves > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "blueprint needs duration is outside the native range" );
    }
    needs.time = static_cast<int>( moves );
    if( const auto skills = options.get<sol::optional<sol::table>>( "skills" ) ) {
        for( const auto &[id, level] : *skills ) {
            if( !id.is<std::string>() || !level.is<std::int64_t>() ) {
                throw std::runtime_error( "blueprint needs skills must map skill IDs to levels" );
            }
            const std::string skill = id.as<std::string>();
            const auto required_level = level.as<std::int64_t>();
            if( skill.empty() || required_level < 0 || required_level > MAX_SKILL ) {
                throw std::runtime_error( "blueprint needs contains an invalid skill or level" );
            }
            needs.skills.emplace( skill, static_cast<int>( required_level ) );
        }
    }
    if( const auto components = options.get<sol::optional<sol::table>>( "components" ) ) {
        const auto size = require_dense_array( *components, "blueprint component groups", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            needs.components.push_back( read_recipe_component_alternatives( components->raw_get<sol::table>
                ( i ) ) );
        }
    }
    if( const auto tools = options.get<sol::optional<sol::table>>( "tools" ) ) {
        const auto size = require_dense_array( *tools, "blueprint tool groups", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            needs.tools.push_back( read_recipe_tool_alternatives( tools->raw_get<sol::table>( i ) ) );
        }
    }
    if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities" ) ) {
        const auto size = require_dense_array( *qualities, "blueprint quality groups", 0 );
        for( std::size_t i = 1; i <= size; ++i ) {
            needs.qualities.push_back( read_quality_alternatives( qualities->raw_get<sol::table>( i ),
                "blueprint quality alternatives" ) );
        }
    }
    return needs;
}

practice_recipe_data read_practice_recipe( const sol::table &options )
{
    const auto min = options.get<std::int64_t>( "min_difficulty" );
    const auto max = options.get_or<std::int64_t>( "max_difficulty", MAX_SKILL - 1 );
    const auto limit = options.get_or<std::int64_t>( "skill_limit", MAX_SKILL );
    if( min < 0 || max < min || max > MAX_SKILL || limit < 0 || limit > MAX_SKILL ) {
        throw std::runtime_error( "practice recipe has an invalid difficulty or skill limit" );
    }
    return { static_cast<int>( min ), static_cast<int>( max ), static_cast<int>( limit ) };
}


std::optional<creature_size> platform_creature_size( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::toupper( ch ) );
    } );
    if( value == "TINY" ) {
        return creature_size::tiny;
    }
    if( value == "SMALL" ) {
        return creature_size::small;
    }
    if( value == "MEDIUM" ) {
        return creature_size::medium;
    }
    if( value == "LARGE" ) {
        return creature_size::large;
    }
    if( value == "HUGE" ) {
        return creature_size::huge;
    }
    return std::nullopt;
}

std::optional<butcher_type> platform_butcher_type( std::string value )
{
    std::transform( value.begin(), value.end(), value.begin(), []( const unsigned char ch ) {
        return static_cast<char>( std::toupper( ch ) );
    } );
    if( value == "BLEED" ) {
        return butcher_type::BLEED;
    }
    if( value == "QUICK" ) {
        return butcher_type::QUICK;
    }
    if( value == "FULL" ) {
        return butcher_type::FULL;
    }
    if( value == "FIELD_DRESS" ) {
        return butcher_type::FIELD_DRESS;
    }
    if( value == "SKIN" ) {
        return butcher_type::SKIN;
    }
    if( value == "QUARTER" ) {
        return butcher_type::QUARTER;
    }
    if( value == "DISMEMBER" ) {
        return butcher_type::DISMEMBER;
    }
    if( value == "DISSECT" ) {
        return butcher_type::DISSECT;
    }
    return std::nullopt;
}

void hash_item_damage( std::uint64_t &state, const damage_instance &damage )
{
    hash_part( state, std::to_string( damage.damage_units.size() ) );
    for( const damage_unit &unit : damage ) {
        hash_part( state, unit.type.str() );
        std::ostringstream values;
        values << std::hexfloat << unit.amount << ' ' << unit.res_pen << ' ' << unit.res_mult << ' '
               << unit.damage_multiplier << ' ' << unit.unconditional_res_mult << ' '
               << unit.unconditional_damage_mult;
        hash_part( state, values.str() );
    }
}

void hash_throw_correction( std::uint64_t &state, const throw_correction_data &correction )
{
    hash_part( state, std::to_string( correction.required_flags.size() ) );
    for( const auto &clause : correction.required_flags ) {
        hash_part( state, std::to_string( clause.size() ) );
        for( const flag_id &flag : clause ) {
            hash_part( state, flag.str() );
        }
    }
    hash_part( state, std::to_string( correction.allowed_ammo.size() ) );
    for( const ammotype &ammo : correction.allowed_ammo ) {
        hash_part( state, ammo.str() );
    }
    for( const auto &bound : {
             correction.min_weight, correction.max_weight
         } ) {
        hash_part( state, bound ? std::to_string( units::to_milligram( *bound ) ) : "unbounded" );
    }
    hash_part( state, correction.max_volume ?
               std::to_string( units::to_milliliter( *correction.max_volume ) ) : "unbounded" );
    hash_part( state, correction.max_length ?
               std::to_string( units::to_millimeter( *correction.max_length ) ) : "unbounded" );
    hash_part( state, correction.full_bonus_skill ? std::to_string( *correction.full_bonus_skill ) :
               "none" );
    std::ostringstream values;
    values << std::hexfloat << correction.damage_multiplier << ' ' << correction.range_multiplier << ' '
           << correction.stamina_multiplier << ' ' << correction.dispersion_multiplier << ' '
           << correction.speed_multiplier << ' ' << correction.weight_multiplier;
    hash_part( state, values.str() );
}

void hash_item_transformation( std::uint64_t &state, const item_transformation &result )
{
    hash_part( state, result.target.str() );
    hash_part( state, result.target_group.str() );
    hash_part( state, result.container.str() );
    hash_part( state, result.variant_type );
    hash_part( state, result.sealed ? "sealed" : "unsealed" );
    hash_part( state, std::to_string( result.ammo_qty ) );
    hash_part( state, std::to_string( result.random_ammo_qty.size() ) );
    for( const int charges : result.random_ammo_qty ) {
        hash_part( state, std::to_string( charges ) );
    }
    hash_part( state, result.ammo_type.str() );
    hash_part( state, std::to_string( to_turns<int>( result.target_timer ) ) );
}

void hash_item_transform_action( std::uint64_t &state, const item_transform_action &action )
{
    hash_part( state, action.minimum_age ? "delayed_transform" : "transform" );
    hash_item_transformation( state, action.result );
    hash_part( state, action.message );
    hash_part( state, action.menu_text );
    hash_part( state, std::to_string( action.moves ) );
    hash_part( state, std::to_string( action.chance ) );
    hash_part( state, std::to_string( action.sound_volume ) );
    hash_part( state, std::to_string( action.need_charges ) );
    hash_part( state, std::to_string( action.need_fire ) );
    hash_part( state, action.ammo_scale ? std::to_string( *action.ammo_scale ) : "inherit_ammo_scale" );
    for( const bool required : {
             action.need_empty, action.need_wielding, action.need_worn,
             action.set_timer
         } ) {
        hash_part( state, required ? "required" : "optional" );
    }
    for( const auto *message : {
             &action.damage_failure_message, &action.need_charges_message,
             &action.need_fire_message
         } ) {
        hash_part( state, *message ? "specified" : "default" );
        if( *message ) {
            hash_part( state, **message );
        }
    }
    if( action.minimum_age ) {
        hash_part( state, std::to_string( *action.minimum_age ) );
        hash_part( state, action.not_ready );
    }
}

void hash_item_spell_action( std::uint64_t &state, const cast_spell_actor &spell )
{
    hash_part( state, "cast_spell" );
    hash_part( state, spell.item_spell.str() );
    hash_part( state, std::to_string( spell.spell_level ) );
    for( const bool option : {
             spell.no_fail, spell.need_worn, spell.need_wielding, spell.mundane
         } ) {
        hash_part( state, option ? "enabled" : "disabled" );
    }
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
