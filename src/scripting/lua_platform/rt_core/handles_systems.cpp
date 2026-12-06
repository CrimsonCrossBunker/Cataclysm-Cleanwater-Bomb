#include "scripting/lua_platform/rt_core/rt_core_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/output_text.h"

namespace cata::lua_platform::rt_core_detail
{

void speed_description_value( const std::shared_ptr<owner_token> &token,
                              speed_description_definition_data &def,
                              const double threshold, const sol::table &descriptions )
{
    require_building_handle( token, def, "speed description" );
    if( !std::isfinite( threshold ) || threshold < 0.0 ) {
        throw std::runtime_error(
            "speed-description threshold must be finite and non-negative" );
    }
    speed_description_value_data entry;
    entry.threshold = threshold;
    const std::size_t count = require_dense_array(
                                  descriptions, "speed descriptions", 1, 128 );
    entry.descriptions.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const std::string description = descriptions.raw_get<std::string>( index );
        if( description.empty() ) {
            throw std::runtime_error( "speed description text cannot be empty" );
        }
        entry.descriptions.push_back( description );
    }
    def.values.push_back( std::move( entry ) );
}

void harvest_drop_type_skill( const std::shared_ptr<owner_token> &token,
                              harvest_drop_type_definition_data &def,
                              const std::string &id )
{
    require_building_handle( token, def, "harvest drop type" );
    if( id.empty() ) {
        throw std::runtime_error( "harvest-drop skill id cannot be empty" );
    }
    def.skills.push_back( id );
}

static harvest_entry_definition_data &require_harvest_drop(
    harvest_definition_data &def, const std::string &output )
{
    const auto found = std::find_if(
                           def.entries.rbegin(), def.entries.rend(),
    [&output]( const harvest_entry_definition_data & entry ) {
        return entry.output == output;
    } );
    if( found == def.entries.rend() ) {
        throw std::runtime_error(
            "harvest item metadata requires an output staged earlier on this definition" );
    }
    return *found;
}

void harvest_drop( const std::shared_ptr<owner_token> &token,
                   harvest_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "harvest" );
    harvest_entry_definition_data entry;
    entry.output = options.get_or( "output", std::string() );
    entry.category = options.get_or( "category", std::string() );
    entry.base_minimum = options.get_or( "base_minimum", 1.0 );
    entry.base_maximum = options.get_or( "base_maximum", entry.base_minimum );
    entry.skill_minimum = options.get_or( "skill_minimum", 0.0 );
    entry.skill_maximum = options.get_or( "skill_maximum", entry.skill_minimum );
    entry.maximum = options.get_or<std::int64_t>( "maximum", 1000 );
    entry.mass_ratio = options.get_or( "mass_ratio", 0.0 );
    if( entry.output.empty() || std::any_of(
            def.entries.begin(), def.entries.end(),
    [&entry]( const harvest_entry_definition_data & existing ) {
    return existing.output == entry.output;
} ) ) {
        throw std::runtime_error( "harvest drop needs a unique non-empty output id" );
    }
    def.entries.push_back( std::move( entry ) );
}

void harvest_item_flag( const std::shared_ptr<owner_token> &token,
                        harvest_definition_data &def,
                        const std::string &output, const std::string &flag )
{
    require_building_handle( token, def, "harvest" );
    harvest_entry_definition_data &entry = require_harvest_drop( def, output );
    if( flag.empty() ) {
        throw std::runtime_error( "harvest item flag cannot be empty" );
    }
    entry.flags.insert( flag );
}

void harvest_item_fault( const std::shared_ptr<owner_token> &token,
                         harvest_definition_data &def,
                         const std::string &output, const std::string &fault )
{
    require_building_handle( token, def, "harvest" );
    harvest_entry_definition_data &entry = require_harvest_drop( def, output );
    if( fault.empty() ) {
        throw std::runtime_error( "harvest item fault cannot be empty" );
    }
    entry.faults.insert( fault );
}

void mood_face_value( const std::shared_ptr<owner_token> &token,
                      mood_face_definition_data &def,
                      const std::int64_t score, const std::string &face )
{
    require_building_handle( token, def, "mood face" );
    if( score < std::numeric_limits<int>::min() ||
        score > std::numeric_limits<int>::max() || face.empty() ) {
        throw std::runtime_error( "mood-face value is outside the native range" );
    }
    def.values.push_back( { score, face } );
}

void damage_info_order_section( const std::shared_ptr<owner_token> &token,
                                damage_info_order_definition_data &def,
                                const std::string &section, const std::int64_t order,
                                const bool show_type )
{
    require_building_handle( token, def, "damage info order" );
    static const std::set<std::string> supported = {
        "bionic", "protection", "pet_protection", "melee", "ablative"
    };
    if( supported.count( section ) == 0 ||
        order < std::numeric_limits<int>::min() ||
        order > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "damage-info section is unknown or outside the native range" );
    }
    const auto duplicate = std::find_if(
                               def.sections.begin(), def.sections.end(),
    [&section]( const damage_info_order_section_definition_data & value ) {
        return value.section == section;
    } );
    if( duplicate != def.sections.end() ) {
        throw std::runtime_error( "damage-info section is already defined" );
    }
    def.sections.push_back( { section, order, show_type } );
}

void ascii_art_line( const std::shared_ptr<owner_token> &token,
                     ascii_art_definition_data &def, const std::string &text )
{
    require_building_handle( token, def, "ASCII art" );
    if( utf8_width( remove_color_tags( text ) ) > 41 ) {
        throw std::runtime_error( "ASCII-art line exceeds the native display width" );
    }
    def.lines.push_back( text );
}

void bash_damage_profile_factor( const std::shared_ptr<owner_token> &token,
                                 bash_damage_profile_definition_data &def,
                                 const std::string &damage_type, const double multiplier )
{
    require_building_handle( token, def, "bash damage profile" );
    if( damage_type.empty() || !std::isfinite( multiplier ) || multiplier < 0.0 ) {
        throw std::runtime_error( "bash damage factor requires a damage type and non-negative multiplier" );
    }
    def.factors[damage_type] = multiplier;
}

void clothing_mod_modifier( const std::shared_ptr<owner_token> &token,
                            clothing_mod_definition_data &def,
                            const sol::table &options )
{
    require_building_handle( token, def, "clothing modification" );
    clothing_modifier_definition_data value;
    value.stat = options.get_or( "stat", std::string() );
    value.amount = options.get_or( "amount", 0.0 );
    value.round_up = options.get_or( "round_up", false );
    if( value.stat.empty() || !std::isfinite( value.amount ) ) {
        throw std::runtime_error( "clothing modifier requires a stat and finite amount" );
    }
    const sol::optional<sol::table> scaling =
        options.get<sol::optional<sol::table>>( "scale" );
    if( scaling ) {
        const std::size_t count = require_dense_array(
                                      *scaling, "clothing modifier scale", 0, 2 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string dimension = scaling->raw_get<std::string>( index );
            if( dimension == "thickness" ) {
                value.per_thickness = true;
            } else if( dimension == "coverage" ) {
                value.per_coverage = true;
            } else {
                throw std::runtime_error( "clothing modifier scale must use thickness or coverage" );
            }
        }
    }
    def.modifiers.push_back( std::move( value ) );
}

void explosion_light_stop( const std::shared_ptr<owner_token> &token,
                           explosion_light_definition_data &def,
                           const std::int64_t red, const std::int64_t green,
                           const std::int64_t blue, const std::int64_t alpha )
{
    require_building_handle( token, def, "explosion light" );
    const auto component = []( const std::int64_t value, const char *name ) {
        if( value < 0 || value > 255 ) {
            throw std::runtime_error( std::string( "explosion-light " ) + name +
                                      " must be from zero through 255" );
        }
        return static_cast<std::uint8_t>( value );
    };
    light_stop value;
    value.color = { {
            component( red, "red" ), component( green, "green" ),
            component( blue, "blue" )
        }
    };
    value.alpha = component( alpha, "alpha" );
    def.stops.push_back( value );
}

void explosion_light_waves( const std::shared_ptr<owner_token> &token,
                            explosion_light_definition_data &def,
                            const sol::table &options )
{
    require_building_handle( token, def, "explosion light" );
    def.wave_travel = options.get_or( "travel", def.wave_travel );
    def.wave_gap = options.get_or( "gap", def.wave_gap );
    def.rise = options.get_or( "rise", def.rise );
    def.fade = options.get_or( "fade", def.fade );
    def.blend = options.get_or( "blend", def.blend );
    def.spread_jitter = options.get_or(
                            "spread_jitter", def.spread_jitter );
    def.color_jitter = options.get_or(
                           "color_jitter", def.color_jitter );
    def.flicker = options.get_or( "flicker", def.flicker );
    def.easing = options.get_or( "easing", def.easing );
}

void explosion_light_duration( const std::shared_ptr<owner_token> &token,
                               explosion_light_definition_data &def,
                               const sol::table &options )
{
    require_building_handle( token, def, "explosion light" );
    def.duration_base_ms = options.get_or(
                               "base_ms", def.duration_base_ms );
    def.duration_per_tile_ms = options.get_or(
                                   "per_tile_ms", def.duration_per_tile_ms );
    def.duration_min_ms = options.get_or(
                              "minimum_ms", def.duration_min_ms );
    def.duration_max_ms = options.get_or(
                              "maximum_ms", def.duration_max_ms );
}

void explosion_light_screen_shake( const std::shared_ptr<owner_token> &token,
                                   explosion_light_definition_data &def,
                                   const double magnitude, const double duration_ms )
{
    require_building_handle( token, def, "explosion light" );
    def.screen_shake_magnitude = magnitude;
    def.screen_shake_duration_ms = duration_ms;
}

void explosion_light_shockwave( const std::shared_ptr<owner_token> &token,
                                explosion_light_definition_data &def,
                                const sol::table &options )
{
    require_building_handle( token, def, "explosion light" );
    def.shockwave = options.get_or( "enabled", true );
    def.shockwave_strength = options.get_or(
                                 "strength", def.shockwave_strength );
    def.shockwave_speed = options.get_or(
                              "speed", def.shockwave_speed );
    def.shockwave_thickness = options.get_or(
                                  "thickness", def.shockwave_thickness );
}

detail::event_source_native_definition event_source_from_options(
    const sol::table &options )
{
    const std::string event = options.get_or( "event_type", std::string() );
    const std::string transformation = options.get_or(
                                           "event_transformation", std::string() );
    if( event.empty() == transformation.empty() ) {
        throw std::runtime_error(
            "event content requires exactly one event_type or event_transformation source" );
    }
    return event.empty() ?
           detail::event_source_native_definition{ "event_transformation", transformation } :
           detail::event_source_native_definition{ "event_type", event };
}

static std::string event_scalar_string( const sol::object &value )
{
    if( value.is<std::string>() ) {
        return value.as<std::string>();
    }
    if( value.is<std::int64_t>() ) {
        return std::to_string( value.as<std::int64_t>() );
    }
    if( value.is<bool>() ) {
        return value.as<bool>() ? "1" : "0";
    }
    throw std::runtime_error( "event constraint values must be strings, integers, or booleans" );
}

static void append_event_constraint( const std::shared_ptr<owner_token> &token,
                                     event_transformation_definition_data &def,
                                     detail::event_value_constraint_native_definition value )
{
    require_building_handle( token, def, "event transformation" );
    if( def.constraints.size() >= 256 ) {
        throw std::runtime_error( "event transformation exceeds the constraint limit" );
    }
    def.constraints.push_back( std::move( value ) );
}

void event_transformation_derive( const std::shared_ptr<owner_token> &token,
                                  event_transformation_definition_data &def,
                                  const std::string &field,
                                  const std::string &transformation,
                                  const std::string &input_field )
{
    require_building_handle( token, def, "event transformation" );
    if( def.new_fields.size() >= 128 ) {
        throw std::runtime_error( "event transformation exceeds the derived-field limit" );
    }
    def.new_fields.push_back( { field, transformation, input_field } );
}

void event_transformation_drop( const std::shared_ptr<owner_token> &token,
                                event_transformation_definition_data &def,
                                const std::string &field )
{
    require_building_handle( token, def, "event transformation" );
    if( def.drop_fields.size() >= 128 ) {
        throw std::runtime_error( "event transformation exceeds the dropped-field limit" );
    }
    def.drop_fields.push_back( field );
}

void event_transformation_where_equals( const std::shared_ptr<owner_token> &token,
                                        event_transformation_definition_data &def,
                                        const std::string &field,
                                        const std::string &value_type,
                                        const sol::object &value )
{
    append_event_constraint( token, def, {
        field, "equals", value_type, { event_scalar_string( value ) }, {}
    } );
}

void event_transformation_where_any( const std::shared_ptr<owner_token> &token,
                                     event_transformation_definition_data &def,
                                     const std::string &field,
                                     const std::string &value_type,
                                     const sol::table &values )
{
    require_building_handle( token, def, "event transformation" );
    const std::size_t count = require_dense_array(
                                  values, "event transformation constraint values", 1, 256 );
    detail::event_value_constraint_native_definition constraint;
    constraint.field = field;
    constraint.kind = "equals_any";
    constraint.value_type = value_type;
    constraint.values.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        constraint.values.push_back( event_scalar_string(
                                         values.raw_get<sol::object>( index ) ) );
    }
    append_event_constraint( token, def, std::move( constraint ) );
}

void event_transformation_where_statistic( const std::shared_ptr<owner_token> &token,
        event_transformation_definition_data &def,
        const std::string &field,
        const std::string &statistic )
{
    append_event_constraint( token, def, {
        field, "equals_statistic", {}, {}, statistic
    } );
}

void event_transformation_where_ordered( const std::shared_ptr<owner_token> &token,
        event_transformation_definition_data &def,
        const std::string &kind,
        const std::string &field, const std::int64_t value )
{
    append_event_constraint( token, def, {
        field, kind, "int", { std::to_string( value ) }, {}
    } );
}

static std::pair<std::int64_t, std::int64_t> relic_integer_range(
    const sol::object &value, const std::string &kind )
{
    if( value.is<std::int64_t>() ) {
        const std::int64_t number = value.as<std::int64_t>();
        return { number, number };
    }
    if( value.is<sol::table>() ) {
        const sol::table range = value.as<sol::table>();
        require_dense_array( range, "relic procgen " + kind + " range", 2, 2 );
        return { range.raw_get<std::int64_t>( 1 ),
                 range.raw_get<std::int64_t>( 2 ) };
    }
    throw std::runtime_error( "relic procgen " + kind +
                              " requires an integer or two-value range" );
}

void relic_procgen_passive( const std::shared_ptr<owner_token> &token,
                            relic_procgen_definition_data &def,
                            const std::string &kind, const sol::table &options )
{
    require_building_handle( token, def, "relic procgen" );
    if( def.passive_values.size() >= 2048 ) {
        throw std::runtime_error( "relic procgen exceeds the passive-value limit" );
    }
    relic_procgen_passive_definition_data value;
    value.kind = kind;
    value.type = options.get_or( "type", std::string() );
    value.weight = options.get_or<std::int64_t>( "weight", 0 );
    value.power_per_increment = options.get_or<std::int64_t>(
                                    "power_per_increment", 1 );
    value.increment = options.get_or( "increment", 1.0 );
    value.minimum = options.get_or( "min_value", 0.0 );
    value.maximum = options.get_or( "max_value", 0.0 );
    value.has = options.get_or( "has", options.get_or(
                                    "ench_has", std::string( "HELD" ) ) );
    def.passive_values.push_back( std::move( value ) );
}

void relic_procgen_active( const std::shared_ptr<owner_token> &token,
                           relic_procgen_definition_data &def,
                           const std::string &kind, const sol::table &options )
{
    require_building_handle( token, def, "relic procgen" );
    if( def.active_values.size() >= 2048 ) {
        throw std::runtime_error( "relic procgen exceeds the active-value limit" );
    }
    relic_procgen_active_definition_data value;
    value.kind = kind;
    value.spell = options.get_or( "spell", options.get_or(
                                      "spell_id", std::string() ) );
    value.weight = options.get_or<std::int64_t>( "weight", 0 );
    value.base_power = options.get_or<std::int64_t>( "base_power", 0 );
    value.power_per_increment = options.get_or<std::int64_t>(
                                    "power_per_increment", 1 );
    value.increment = options.get_or<std::int64_t>( "increment", 1 );
    value.minimum_level = options.get_or<std::int64_t>( "min_level", 0 );
    value.maximum_level = options.get_or<std::int64_t>( "max_level", 0 );
    value.has = options.get_or( "has", options.get_or(
                                    "ench_has", std::string( "HELD" ) ) );
    def.active_values.push_back( std::move( value ) );
}

void relic_procgen_type( const std::shared_ptr<owner_token> &token,
                         relic_procgen_definition_data &def,
                         const std::string &kind, const std::int64_t weight )
{
    require_building_handle( token, def, "relic procgen" );
    if( def.type_weights.size() >= 64 ) {
        throw std::runtime_error( "relic procgen exceeds the type-weight limit" );
    }
    def.type_weights.emplace_back( kind, weight );
}

void relic_procgen_item( const std::shared_ptr<owner_token> &token,
                         relic_procgen_definition_data &def,
                         const std::string &item_id, const std::int64_t weight )
{
    require_building_handle( token, def, "relic procgen" );
    if( def.item_weights.size() >= 2048 ) {
        throw std::runtime_error( "relic procgen exceeds the item-weight limit" );
    }
    def.item_weights.emplace_back( item_id, weight );
}

void relic_procgen_charge( const std::shared_ptr<owner_token> &token,
                           relic_procgen_definition_data &def,
                           const sol::table &options )
{
    require_building_handle( token, def, "relic procgen" );
    if( def.charges.size() >= 128 ) {
        throw std::runtime_error( "relic procgen exceeds the charge-template limit" );
    }
    relic_procgen_charge_definition_data value;
    value.weight = options.get_or<std::int64_t>( "weight", 0 );
    const auto [initial_minimum, initial_maximum] = relic_integer_range(
            options.raw_get<sol::object>( "charges" ), "initial charges" );
    value.initial_minimum = initial_minimum;
    value.initial_maximum = initial_maximum;
    const auto [use_minimum, use_maximum] = relic_integer_range(
            options.raw_get<sol::object>( "charges_per_use" ), "charges per use" );
    value.use_minimum = use_minimum;
    value.use_maximum = use_maximum;
    const auto [maximum_minimum, maximum_maximum] = relic_integer_range(
            options.raw_get<sol::object>( "max_charges" ), "maximum charges" );
    value.maximum_minimum = maximum_minimum;
    value.maximum_maximum = maximum_maximum;
    const sol::object recharge_time = options.raw_get<sol::object>( "time_turns" );
    if( recharge_time.valid() && recharge_time.get_type() != sol::type::lua_nil &&
        recharge_time.get_type() != sol::type::none ) {
        const auto [time_minimum, time_maximum] = relic_integer_range(
                recharge_time, "recharge time" );
        value.time_minimum_turns = time_minimum;
        value.time_maximum_turns = time_maximum;
    }
    value.power = options.get_or<std::int64_t>( "power", 0 );
    value.recharge_type = options.get_or(
                              "recharge_type", std::string( "none" ) );
    def.charges.push_back( std::move( value ) );
}

void dream_message( const std::shared_ptr<owner_token> &token,
                    dream_definition_data &def, const std::string &text )
{
    require_building_handle( token, def, "dream" );
    if( text.empty() ) {
        throw std::runtime_error( "dream message cannot be empty" );
    }
    def.messages.push_back( text );
}

void blacklist_entry( const std::shared_ptr<owner_token> &token,
                      detail::platform_blacklist_data &def, const std::string &value )
{
    require_building_handle( token, def, "blacklist" );
    if( value.empty() ) {
        throw std::runtime_error( "blacklist entry id cannot be empty" );
    }
    def.entries.push_back( value );
}

void blacklist_category( const std::shared_ptr<owner_token> &token,
                         detail::platform_blacklist_data &def, const std::string &value )
{
    require_building_handle( token, def, "blacklist" );
    if( def.kind != "monster" || value.empty() ) {
        throw std::runtime_error( "category requires a monster list and a non-empty id" );
    }
    def.categories.push_back( value );
}

void blacklist_species( const std::shared_ptr<owner_token> &token,
                        detail::platform_blacklist_data &def, const std::string &value )
{
    require_building_handle( token, def, "blacklist" );
    if( def.kind != "monster" || value.empty() ) {
        throw std::runtime_error( "species requires a monster list and a non-empty id" );
    }
    def.species.push_back( value );
}

void achievement_hidden_by( const std::shared_ptr<owner_token> &token,
                            achievement_definition_data &def, const std::string &value )
{
    require_building_handle( token, def, "achievement" );
    if( value.empty() ) {
        throw std::runtime_error( "achievement hidden-by id cannot be empty" );
    }
    def.hidden_by.push_back( value );
}

void stage_dream_entry( const std::shared_ptr<owner_token> &tx_token,
                        std::vector<dream_registration> &regs,
                        const std::shared_ptr<dream_definition_data> &def,
                        const std::shared_ptr<owner_token> &handle_token,
                        const definition_operation op )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( "cannot register a dream definition owned by another Mod" );
    }
    require_building_handle( handle_token, *def, "dream" );
    def->registered = true;
    if( op == definition_operation::edit ) {
        throw std::runtime_error( "dreams cannot be edited" );
    }
    regs.push_back( { op, def } );
}

void stage_achievement_entry( const std::shared_ptr<owner_token> &tx_token,
                              std::vector<achievement_registration> &regs,
                              const std::shared_ptr<achievement_definition_data> &def,
                              const std::shared_ptr<owner_token> &handle_token,
                              const definition_operation op )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( "cannot register an achievement definition owned by another Mod" );
    }
    require_building_handle( handle_token, *def, "achievement" );
    if( op != definition_operation::add ) {
        throw std::runtime_error( "achievements cannot be edited or replaced" );
    }
    def->registered = true;
    regs.push_back( { op, def } );
}

void stage_blacklist_entry( const std::shared_ptr<owner_token> &tx_token,
                            std::vector<blacklist_registration> &regs,
                            const std::shared_ptr<detail::platform_blacklist_data> &def,
                            const std::shared_ptr<owner_token> &handle_token,
                            const definition_operation op )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( "cannot register a blacklist definition owned by another Mod" );
    }
    require_building_handle( handle_token, *def, "blacklist" );
    if( op != definition_operation::add &&
        ( op != definition_operation::replace || def->kind != "scenario" ) ) {
        throw std::runtime_error( "only scenario blacklists support replacement" );
    }
    def->registered = true;
    regs.push_back( { op, def } );
}

void stage_monster_adjustment_entry( const std::shared_ptr<owner_token> &tx_token,
                                     std::vector<monster_adjustment_registration> &regs,
                                     const std::shared_ptr<monster_adjustment_definition_data> &def,
                                     const std::shared_ptr<owner_token> &handle_token,
                                     const definition_operation op )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( "cannot register a monster adjustment owned by another Mod" );
    }
    require_building_handle( handle_token, *def, "monster adjustment" );
    if( op != definition_operation::add ) {
        throw std::runtime_error( "monster adjustments cannot be edited or replaced" );
    }
    def->registered = true;
    regs.push_back( { op, def } );
}

void stage_migration_entry( const std::shared_ptr<owner_token> &tx_token,
                            std::vector<migration_registration> &regs,
                            const std::shared_ptr<detail::platform_migration_data> &def,
                            const std::shared_ptr<owner_token> &handle_token,
                            const definition_operation op )
{
    if( handle_token != tx_token ) {
        throw std::runtime_error( "cannot register a migration definition owned by another Mod" );
    }
    require_building_handle( handle_token, *def, "migration" );
    if( op != definition_operation::add ) {
        throw std::runtime_error( "migrations cannot be edited or replaced" );
    }
    def->registered = true;
    regs.push_back( { op, def } );
}

} // namespace cata::lua_platform::rt_core_detail

#endif // CATA_ENABLE_LUA_PLATFORM
