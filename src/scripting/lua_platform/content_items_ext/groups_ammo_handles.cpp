#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

namespace
{

item_group_reference read_item_group_reference( const sol::table &options )
{
    const std::string item = options.get_or( "item", std::string() );
    const std::string group_id = options.get_or( "group", std::string() );
    if( item.empty() == group_id.empty() ) {
        throw std::invalid_argument( "Item-group reference requires exactly one of item or group" );
    }
    return { item.empty() ? group_id : item, item.empty() };
}

std::vector<std::string> read_item_group_string_list( const sol::table &options,
        const char *field )
{
    std::vector<std::string> result;
    if( const auto values = options.get<sol::optional<sol::table>>( field ) ) {
        const std::size_t count = require_dense_array( *values, field, 0 );
        result.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            result.push_back( values->raw_get<std::string>( i ) );
        }
    }
    return result;
}

std::optional<std::pair<int, int>> read_item_group_modifier_range( const sol::table &options,
        const char *field, const int minimum, const int maximum )
{
    const sol::optional<sol::table> range = options.get<sol::optional<sol::table>>( field );
    if( !range ) {
        return std::nullopt;
    }
    require_dense_array( *range, field, 2, 2 );
    const auto first = range->raw_get<std::int64_t>( 1 );
    const auto last = range->raw_get<std::int64_t>( 2 );
    if( first < minimum || first > last || last > maximum ) {
        throw std::invalid_argument( std::string( "Invalid item-group " ) + field + " range" );
    }
    return std::pair<int, int>( static_cast<int>( first ), static_cast<int>( last ) );
}

item_group_entry_definition_data read_item_group_entry( const sol::table &options,
        std::vector<const void *> &ancestors )
{
    item_group_entry_definition_data value;
    value.probability = options.get_or<std::int64_t>( "probability", 100 );
    if( const auto event = options.get<sol::optional<std::string>>( "event" ) ) {
        value.event = io::string_to_enum<holiday>( *event );
    }
    const std::string item = options.get_or( "item", std::string() );
    const std::string group_id = options.get_or( "group", std::string() );
    const sol::optional<sol::table> collection =
        options.get<sol::optional<sol::table>>( "collection" );
    const sol::optional<sol::table> distribution =
        options.get<sol::optional<sol::table>>( "distribution" );
    if( static_cast<int>( !item.empty() ) + static_cast<int>( !group_id.empty() ) +
        static_cast<int>( static_cast<bool>( collection ) ) +
        static_cast<int>( static_cast<bool>( distribution ) ) != 1 ) {
        throw std::runtime_error(
            "item-group entry requires exactly one of item, group, collection or distribution" );
    }
    if( collection || distribution ) {
        lua_State *const state = options.lua_state();
        const int top = lua_gettop( state );
        options.push();
        const void *identity = lua_topointer( state, -1 );
        lua_settop( state, top );
        if( std::find( ancestors.begin(), ancestors.end(), identity ) != ancestors.end() ) {
            throw std::invalid_argument( "Item-group child entries must not contain table cycles" );
        }
        ancestors.push_back( identity );
        value.subgroup = collection ? Item_group::G_COLLECTION : Item_group::G_DISTRIBUTION;
        const sol::table &entries = collection ? *collection : *distribution;
        const std::size_t count = require_dense_array( entries, "item-group child entries", 0 );
        value.children.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            value.children.push_back( read_item_group_entry( entries.raw_get<sol::table>( i ), ancestors ) );
        }
        ancestors.pop_back();
        return value;
    }
    value.id = item.empty() ? group_id : item;
    value.group = item.empty();
    if( const auto variant = options.get<sol::optional<std::string>>( "variant" ) ) {
        value.variant = *variant;
        value.variant_specified = true;
    }
    if( const auto container = options.get<sol::optional<std::string>>( "container" ) ) {
        value.container = item_group_reference{ *container, false };
    }
    if( const auto container = options.get<sol::optional<std::string>>( "container_group" ) ) {
        if( value.container ) {
            throw std::invalid_argument( "Item-group entry accepts either container or container_group" );
        }
        value.container = item_group_reference{ *container, true };
    }
    if( const auto ammo = options.get<sol::optional<sol::table>>( "ammo" ) ) {
        value.ammo = read_item_group_reference( *ammo );
    }
    if( const auto wrapper = options.get<sol::optional<std::string>>( "wrapper" ) ) {
        value.wrapper = *wrapper;
    }
    if( const auto variant = options.get<sol::optional<std::string>>( "wrapper_variant" ) ) {
        value.wrapper_variant = *variant;
    }
    if( const auto sealed = options.get<sol::optional<bool>>( "sealed" ) ) {
        value.sealed = *sealed;
    }
    if( const auto active = options.get<sol::optional<bool>>( "active" ) ) {
        value.active = *active;
    }
    value.components = read_item_group_string_list( options, "components" );
    value.flags = read_item_group_string_list( options, "flags" );
    if( const auto variables = options.get<sol::optional<sol::table>>( "variables" ) ) {
        value.variables.emplace();
        for( const auto &entry : *variables ) {
            if( entry.first.get_type() != sol::type::string ) {
                throw std::invalid_argument( "Item-group variable keys must be strings" );
            }
            const auto key = entry.first.as<std::string>();
            value.variables->emplace( key, script_diag_value_from_lua(
                                          entry.second, "Item-group variable '" + key + "'",
                                          std::numeric_limits<std::size_t>::max(),
                                          script_diag_value_read_policy::native_range ) );
        }
    }
    if( const auto artifact = options.get<sol::optional<sol::table>>( "artifact" ) ) {
        value.artifact.emplace();
        value.artifact->id = relic_procgen_id( artifact->get<std::string>( "preset" ) );
        value.artifact->rules.power_level = artifact->get<int>( "power_level" );
        value.artifact->rules.max_attributes = artifact->get<int>( "max_attributes" );
        value.artifact->rules.max_negative_power = artifact->get_or( "max_negative_power", 0 );
        value.artifact->rules.resonant = artifact->get_or( "resonant", false );
    }
    if( const sol::optional<sol::table> count =
            options.get<sol::optional<sol::table>>( "count" ) ) {
        require_dense_array( *count, "item-group count", 2, 2 );
        value.count_specified = true;
        value.count_min = count->raw_get<std::int64_t>( 1 );
        value.count_max = count->raw_get<std::int64_t>( 2 );
    }
    if( const sol::optional<sol::table> charges =
            options.get<sol::optional<sol::table>>( "charges" ) ) {
        require_dense_array( *charges, "item-group charges", 2, 2 );
        value.charges_specified = true;
        value.charges_min = charges->raw_get<std::int64_t>( 1 );
        value.charges_max = charges->raw_get<std::int64_t>( 2 );
    }
    value.damage = read_item_group_modifier_range( options, "damage",
        std::numeric_limits<int>::min() / itype::damage_scale,
        std::numeric_limits<int>::max() / itype::damage_scale );
    value.dirt = read_item_group_modifier_range( options, "dirt",
        std::numeric_limits<int>::min(), std::numeric_limits<int>::max() );
    if( const sol::optional<sol::table> contents =
            options.get<sol::optional<sol::table>>( "contents" ) ) {
        const std::size_t count = require_dense_array( *contents, "item-group contents", 0 );
        value.contents.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            value.contents.push_back( read_item_group_reference( contents->raw_get<sol::table>( i ) ) );
        }
    }
    return value;
}

void add_item_group_entry( const std::shared_ptr<owner_token> &token,
                           item_group_definition_data &def,
                           const std::string &id, const bool group,
                           const std::int64_t probability, const std::string &variant )
{
    require_building_handle( token, def, "item group" );
    if( id.empty() ) {
        throw std::runtime_error( "item-group entry id cannot be empty" );
    }
    def.entries.push_back( { id, group, probability, variant } );
}

} // namespace

void recipe_group_recipe( const std::shared_ptr<owner_token> &token,
                          recipe_group_definition_data &def,
                          const std::string &id, const sol::object &description_value )
{
    require_building_handle( token, def, "recipe group" );
    authored_text description = read_singular_text( description_value, "",
        "recipe-group entry description" );
    if( id.empty() || description.empty() ) {
        throw std::runtime_error( "recipe-group entry needs an id and description" );
    }
    def.recipes.push_back( { id, std::move( description ), {} } );
}

void recipe_group_terrain( const std::shared_ptr<owner_token> &token,
                           recipe_group_definition_data &def, const std::string &recipe_id,
                           const std::string &overmap_terrain, const std::string &match_type )
{
    require_building_handle( token, def, "recipe group" );
    const auto found = std::find_if(
                           def.recipes.rbegin(), def.recipes.rend(),
    [&recipe_id]( const recipe_group_recipe_data & entry ) {
        return entry.id == recipe_id;
    } );
    if( found == def.recipes.rend() || overmap_terrain.empty() ||
        match_type.empty() ) {
        throw std::runtime_error(
            "recipe-group terrain needs an existing recipe, terrain id, and match type" );
    }
    found->terrains.push_back( { overmap_terrain, match_type, {} } );
}

void recipe_group_terrain_parameter( const std::shared_ptr<owner_token> &token,
                                     recipe_group_definition_data &def,
                                     const std::string &recipe_id, const std::string &parameter,
                                     const sol::table &values )
{
    require_building_handle( token, def, "recipe group" );
    const auto found = std::find_if(
                           def.recipes.rbegin(), def.recipes.rend(),
    [&recipe_id]( const recipe_group_recipe_data & entry ) {
        return entry.id == recipe_id;
    } );
    if( found == def.recipes.rend() || found->terrains.empty() || parameter.empty() ) {
        throw std::runtime_error(
            "recipe-group terrain parameter needs an existing terrain and parameter name" );
    }
    const std::size_t count = require_dense_array(
                                  values, "recipe-group terrain parameter values", 1, 128 );
    std::set<std::string> &target = found->terrains.back().parameters[parameter];
    for( std::size_t index = 1; index <= count; ++index ) {
        const std::string value = values.raw_get<std::string>( index );
        if( value.empty() ) {
            throw std::runtime_error(
                "recipe-group terrain parameter value cannot be empty" );
        }
        target.insert( value );
    }
}

void scent_type_receptive_species( const std::shared_ptr<owner_token> &token,
                                   scent_type_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "scent type" );
    if( id.empty() ) {
        throw std::runtime_error( "scent receptive species id cannot be empty" );
    }
    def.receptive_species.insert( id );
}

void butchery_requirement_add( const std::shared_ptr<owner_token> &token,
                               butchery_requirement_definition_data &def,
                               const double speed, const std::string &size,
                               const std::string &butcher, const std::string &requirement_id )
{
    require_building_handle( token, def, "butchery requirement" );
    if( !std::isfinite( speed ) || speed < 0.0 ) {
        throw std::runtime_error(
            "butchery requirement speed must be a finite non-negative number" );
    }
    if( size.empty() || butcher.empty() || requirement_id.empty() ) {
        throw std::runtime_error(
            "butchery requirement size, butcher, and requirement cannot be empty" );
    }
    def.entries.push_back(
    butchery_requirement_definition_data::requirement_entry{
        speed, size, butcher, requirement_id
    } );
}

void item_group_item( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                      const std::string &id, const sol::optional<std::int64_t> &probability,
                      const sol::optional<std::string> &variant )
{
    add_item_group_entry( token, def, id, false, probability.value_or( 100 ),
                          variant.value_or( std::string() ) );
}

void item_group_group( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                       const std::string &id, const sol::optional<std::int64_t> &probability )
{
    add_item_group_entry( token, def, id, true, probability.value_or( 100 ), std::string() );
}

void item_group_entry( const std::shared_ptr<owner_token> &token, item_group_definition_data &def,
                       const sol::table &options )
{
    require_building_handle( token, def, "item group" );
    std::vector<const void *> ancestors;
    def.entries.push_back( read_item_group_entry( options, ancestors ) );
}

void ammo_effect_field_burst( const std::shared_ptr<owner_token> &token,
                              ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    ammo_field_definition_data value;
    value.field = options.get_or( "field", std::string() );
    value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
    value.intensity_max = options.get_or<std::int64_t>(
                              "intensity_max", value.intensity_min );
    value.radius = options.get_or<std::int64_t>( "radius", 1 );
    value.height = options.get_or<std::int64_t>( "height", 0 );
    value.chance = options.get_or<std::int64_t>( "chance", 100 );
    value.footprint = options.get_or<std::int64_t>( "footprint", 0 );
    value.passable_only = options.get_or( "passable_only", false );
    def.field_bursts.push_back( std::move( value ) );
}

void ammo_effect_trail( const std::shared_ptr<owner_token> &token,
                        ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    ammo_field_definition_data value;
    value.field = options.get_or( "field", std::string() );
    value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
    value.intensity_max = options.get_or<std::int64_t>(
                              "intensity_max", value.intensity_min );
    value.chance = options.get_or<std::int64_t>( "chance", 100 );
    def.trails.push_back( std::move( value ) );
}

void ammo_effect_on_hit( const std::shared_ptr<owner_token> &token,
                         ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    ammo_character_effect_definition_data value;
    value.effect = options.get_or( "effect", std::string() );
    value.duration_turns = options.get_or<std::int64_t>( "duration_turns", 1 );
    value.intensity_min = options.get_or<std::int64_t>( "intensity", 1 );
    value.intensity_max = value.intensity_min;
    value.touch_skin = options.get_or( "touch_skin", false );
    def.on_hit_effects.push_back( std::move( value ) );
}

void ammo_effect_area_effect( const std::shared_ptr<owner_token> &token,
                              ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    ammo_character_effect_definition_data value;
    value.effect = options.get_or( "effect", std::string() );
    value.duration_turns = options.get_or<std::int64_t>( "duration_turns", 1 );
    value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
    value.intensity_max = options.get_or<std::int64_t>(
                              "intensity_max", value.intensity_min );
    value.chance = options.get_or<std::int64_t>( "chance", 100 );
    value.radius = options.get_or<std::int64_t>( "radius", 1 );
    value.hits_min = options.get_or<std::int64_t>( "hits_min", 1 );
    value.hits_max = options.get_or<std::int64_t>( "hits_max", value.hits_min );
    value.all_body_parts = options.get_or( "all_body_parts", false );
    def.area_effects.push_back( std::move( value ) );
}

void ammo_effect_explosion( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    def.has_explosion = true;
    def.explosion_power = options.get_or( "power", 0.0 );
    def.explosion_distance_factor = options.get_or( "distance_factor", 0.8 );
    def.explosion_max_noise = options.get_or<std::int64_t>(
                                  "max_noise", 90000000 );
    def.explosion_fire = options.get_or( "fire", false );
    def.explosion_light = options.get_or( "light", std::string() );
}

void ammo_effect_shrapnel( const std::shared_ptr<owner_token> &token,
                           ammo_effect_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "ammo effect" );
    def.has_shrapnel = true;
    def.casing_mass = options.get_or<std::int64_t>( "casing_mass", 0 );
    def.fragment_mass = options.get_or( "fragment_mass", 0.005 );
    def.fragment_recovery = options.get_or<std::int64_t>( "recovery", 0 );
    def.fragment_drop = options.get_or( "drop", std::string( "null" ) );
}

void ammo_effect_flashbang( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def )
{
    require_building_handle( token, def, "ammo effect" );
    def.flashbang = true;
}

void ammo_effect_emp( const std::shared_ptr<owner_token> &token,
                      ammo_effect_definition_data &def )
{
    require_building_handle( token, def, "ammo effect" );
    def.emp = true;
}

void ammo_effect_foamcrete( const std::shared_ptr<owner_token> &token,
                            ammo_effect_definition_data &def )
{
    require_building_handle( token, def, "ammo effect" );
    def.foamcrete = true;
}

void ammo_effect_spell( const std::shared_ptr<owner_token> &token,
                        ammo_effect_definition_data &def, const std::string &spell_id,
                        const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "ammo effect" );
    ammo_spell_definition_data value;
    value.spell = spell_id;
    if( options ) {
        value.level = options->get_or<std::int64_t>( "level", 0 );
        value.self = options->get_or( "self", false );
    }
    def.spells.push_back( std::move( value ) );
}

void ammo_effect_cast_spells_on_miss( const std::shared_ptr<owner_token> &token,
                                      ammo_effect_definition_data &def, const bool enabled )
{
    require_building_handle( token, def, "ammo effect" );
    def.cast_spells_on_miss = enabled;
}

void ammo_effect_impact_policy( const std::shared_ptr<owner_token> &token,
                                ammo_effect_definition_data &def, const std::string &handler_id )
{
    require_building_handle( token, def, "ammo effect" );
    def.impact_handler = handler_id;
}

std::shared_ptr<recipe_group_definition_data> build_recipe_group_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<recipe_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->building_type = options.get_or( "building_type", std::string( "NONE" ) );
    return definition;
}

std::shared_ptr<scent_type_definition_data> build_scent_type_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<scent_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<butchery_requirement_definition_data> build_butchery_requirement_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<butchery_requirement_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    return definition;
}

std::shared_ptr<item_action_definition_data> build_item_action_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<item_action_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name",
    { definition->id, std::nullopt }, "item action name" );
    return definition;
}

std::shared_ptr<item_group_definition_data> build_item_group_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<item_group_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->kind = options.get_or( "kind", std::string( "distribution" ) );
    definition->with_ammo = options.get_or<std::int64_t>( "with_ammo", 0 );
    definition->with_magazine = options.get_or<std::int64_t>( "with_magazine", 0 );
    if( const auto container = options.get<sol::optional<std::string>>( "container" ) ) {
        definition->container = *container;
    }
    if( const auto variant = options.get<sol::optional<std::string>>( "container_variant" ) ) {
        definition->container_variant = *variant;
    }
    const std::string overflow = options.get_or( "overflow", std::string( "none" ) );
    definition->overflow = io::string_to_enum<Item_spawn_data::overflow_behaviour>( overflow );
    definition->sealed = options.get_or( "sealed", true );
    return definition;
}

std::shared_ptr<ammo_effect_definition_data> build_ammo_effect_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<ammo_effect_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->trigger_chance = options.get_or<std::int64_t>( "trigger_chance", 100 );
    return definition;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
