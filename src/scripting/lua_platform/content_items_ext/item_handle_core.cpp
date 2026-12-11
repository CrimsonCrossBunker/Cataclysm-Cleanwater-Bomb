#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void item_mass( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const std::int64_t grams )
{
    require_building_handle( token, def, "item" );
    if( grams < 0 || grams > std::numeric_limits<std::int64_t>::max() / 1000 ) {
        throw std::runtime_error( "item mass is outside the native range" );
    }
    def.mass_grams = grams;
    def.mass_milligrams.reset();
    def.has_mass = true;
}

void item_mass_milligrams( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           const std::int64_t milligrams )
{
    require_building_handle( token, def, "item" );
    if( milligrams < 0 ) {
        throw std::invalid_argument( "item mass cannot be negative" );
    }
    def.mass_grams = 0;
    def.mass_milligrams = milligrams;
    def.has_mass = true;
}

void item_volume( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                  const std::int64_t milliliters )
{
    require_building_handle( token, def, "item" );
    if( milliliters < 0 ||
        milliliters > std::numeric_limits<units::volume::value_type>::max() ) {
        throw std::runtime_error( "item volume is outside the native range" );
    }
    def.volume_ml = milliliters;
    def.has_volume = true;
}

void item_price( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const std::int64_t cents )
{
    require_building_handle( token, def, "item" );
    if( cents < 0 || cents > std::numeric_limits<units::money::value_type>::max() ) {
        throw std::runtime_error( "item price is outside the native range" );
    }
    def.price_cents = cents;
    def.has_price = true;
}

void item_price_postapoc( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const std::int64_t cents )
{
    require_building_handle( token, def, "item" );
    if( cents < 0 || cents > std::numeric_limits<units::money::value_type>::max() ) {
        throw std::runtime_error( "item post-Cataclysm price is outside the native range" );
    }
    def.price_postapoc_cents = cents;
    def.has_price_postapoc = true;
}

void item_melee( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const std::string &damage_type, const double amount )
{
    require_building_handle( token, def, "item" );
    if( damage_type.empty() || !std::isfinite( amount ) ) {
        throw std::runtime_error( "item melee damage requires a type and finite amount" );
    }
    def.melee_damage[damage_type] = amount;
}

void item_throwing_damage( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           const sol::table &entries )
{
    require_building_handle( token, def, "item" );
    def.throwing_damage = read_item_damage( entries );
}

void item_throw_correction( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "item" );
    def.throw_correction = options ?
                           std::make_optional( read_throw_correction( *options ) ) : std::nullopt;
    def.replace_throw_correction = true;
}

void item_adjust_measurements( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "item" );
    for( const auto &[field, member] : item_measurement_changes::fields ) {
        if( const auto value = options.get<sol::optional<sol::table>>( field ) ) {
            const auto factor = value->get<sol::optional<double>>( "factor" );
            const auto offset = value->get<sol::optional<std::int64_t>>( "offset" );
            if( factor.has_value() == offset.has_value() ||
                ( factor && ( !std::isfinite( *factor ) || *factor <= 0.0 ) ) ) {
                throw std::invalid_argument( "item measurement requires a positive factor or an integer offset" );
            }
            auto &adjustment = ( def.measurements.*member ).emplace();
            adjustment.factor = factor ? std::optional<double>( *factor ) : std::nullopt;
            adjustment.offset = offset.value_or( 0 );
        }
    }
}

void item_adjust_melee_damage( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "item" );
    const auto read_values = [&]( const char *key, float default_value,
    std::optional<item_melee_damage> &target ) {
        if( const auto values = options.get<sol::optional<sol::table>>( key ) ) {
            item_melee_damage &damage = target.emplace();
            damage.default_value = default_value;
            for( const auto &entry : *values ) {
                const std::string id = entry.first.as<std::string>();
                const double value = entry.second.as<double>();
                if( id.empty() || !std::isfinite( value ) ||
                    std::abs( value ) > std::numeric_limits<float>::max() ) {
                    throw std::invalid_argument( "item melee adjustment requires damage ids and finite values" );
                }
                damage.damage_map.emplace( damage_type_id( id ), static_cast<float>( value ) );
            }
        }
    };
    read_values( "factors", 1.0f, def.melee_factors );
    read_values( "bonuses", 0.0f, def.melee_bonuses );
}

void item_magazine_ammo( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const std::string &ammo_type, const std::int64_t capacity )
{
    require_building_handle( token, def, "item" );
    if( ammo_type.empty() || capacity <= 0 ||
        capacity > std::numeric_limits<int>::max() ) {
        throw std::runtime_error(
            "item magazine ammo requires a type and positive native capacity" );
    }
    def.magazine_ammo[ammo_type] = capacity;
}

void item_magazine_capacity( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             const std::int64_t capacity )
{
    require_building_handle( token, def, "item" );
    if( capacity <= 0 || capacity > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "item magazine capacity is outside the native range" );
    }
    def.magazine_capacity = capacity;
    def.has_magazine_capacity = true;
}

void item_material( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                    const std::string &id, const std::int64_t portions )
{
    require_building_handle( token, def, "item" );
    if( id.empty() || portions <= 0 || portions > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "item material requires a non-empty id and positive portions" );
    }
    def.materials.push_back( { id, portions } );
}

void item_replace_material( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &original, const std::string &replacement )
{
    require_building_handle( token, def, "item" );
    if( original.empty() || replacement.empty() || original == replacement ) {
        throw std::invalid_argument( "item material replacement requires two different ids" );
    }
    def.material_replacements.emplace_back( material_id( original ),
                                            material_id( replacement ) );
}

void item_fault( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const std::string &id, const std::int64_t weight )
{
    require_building_handle( token, def, "item" );
    if( id.empty() || weight < 0 || weight > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "item fault requires an id and nonnegative integer weight" );
    }
    def.faults.emplace_back( fault_id( id ), static_cast<int>( weight ) );
}

void item_fault_group( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const std::string &id, const sol::table &options )
{
    require_building_handle( token, def, "item" );
    const auto weight = options.get_or<std::int64_t>( "weight_override", -1 );
    const auto add = options.get_or<std::int64_t>( "weight_add", 0 );
    const auto multiplier = options.get_or( "weight_multiplier", 1.0 );
    if( id.empty() || weight < -1 || weight > std::numeric_limits<int>::max() ||
        add < std::numeric_limits<int>::min() || add > std::numeric_limits<int>::max() ||
        !std::isfinite( multiplier ) || std::abs( multiplier ) > std::numeric_limits<float>::max() ) {
        throw std::invalid_argument( "item fault group has invalid weight options" );
    }
    def.fault_groups.emplace_back( static_cast<int>( weight ), static_cast<int>( add ),
                                   static_cast<float>( multiplier ), id );
}

void item_mounted_charge( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options )
{
    require_building_handle( token, def, "item" );
    const auto steps = options.get<std::int64_t>( "max_steps" );
    const auto per_step = options.get_or( "multiplier_per_step", 0.10 );
    const auto maximum = options.get_or( "max_multiplier", 1.50 );
    if( steps < 1 || steps > std::numeric_limits<int>::max() ||
        !( per_step >= 0.0 && per_step <= 0.5 ) || !( maximum >= 1.0 && maximum <= 2.0 ) ) {
        throw std::invalid_argument( "invalid mounted charge range or multipliers" );
    }
    mounted_charge_profile profile;
    profile.max_steps = static_cast<int>( steps );
    profile.damage_type = options.get_or( "damage_type", std::string( "stab" ) );
    profile.multiplier_per_step = static_cast<float>( per_step );
    profile.max_multiplier = static_cast<float>( maximum );
    if( !profile.valid() ) {
        throw std::invalid_argument( "invalid mounted charge damage type" );
    }
    def.mounted_charge = profile;
    def.clear_mounted_charge = false;
}

void item_clear_mounted_charge( const std::shared_ptr<owner_token> &token,
                                item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.mounted_charge.reset();
    def.clear_mounted_charge = true;
}

void item_quality( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &id, const std::int64_t level,
                   const sol::optional<double> &speed )
{
    require_building_handle( token, def, "item" );
    def.qualities.push_back( read_item_quality( id, level, speed.value_or( 1.0 ) ) );
}

void item_adjust_quality( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const std::string &quality, const std::int64_t offset )
{
    require_building_handle( token, def, "item" );
    def.quality_adjustments.emplace_back( quality_id( quality ),
                                          item_option_int( offset, "quality level offset" ) );
}

void item_flag( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const std::string &id )
{
    require_building_handle( token, def, "item" );
    if( id.empty() ) {
        throw std::runtime_error( "item flag id cannot be empty" );
    }
    def.flags.insert( id );
}

void item_clear_flags( const std::shared_ptr<owner_token> &token, item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.clear_flags = true;
    def.flags.clear();
}

void item_clear_melee_damage( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.clear_melee_damage = true;
    def.melee_damage.clear();
}

void item_variants( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                    const sol::table &variants )
{
    require_building_handle( token, def, "item" );
    const std::size_t count = require_dense_array( variants, "item variants", 0 );
    std::vector<item_definition_data::item_variant> values;
    values.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table options = variants.raw_get<sol::table>( index );
        item_definition_data::item_variant variant;
        variant.id = options.get<std::string>( "id" );
        const sol::object name = options.get<sol::object>( "name" );
        if( name.is<localized_text>() ) {
            const localized_text &value = name.as<const localized_text &>();
            variant.name = { value.singular, value };
        } else {
            variant.name = read_singular_text( name, "", "item variant name" );
        }
        variant.description = read_text_option( options, "description", {}, "item variant description" );
        if( const auto symbol = options.get<sol::optional<std::string>>( "symbol" ) ) {
            variant.symbol = *symbol;
        }
        if( const auto color = options.get<sol::optional<std::string>>( "color" ) ) {
            variant.color = *color;
        }
        variant.ascii_picture = options.get_or( "ascii_picture", std::string() );
        variant.weight = options.get_or<std::int64_t>( "weight", 1 );
        variant.append = options.get_or( "append", false );
        variant.expand_snippets = options.get_or( "expand_snippets", false );
        values.push_back( std::move( variant ) );
    }
    def.variants = std::move( values );
}

void item_conditional_names( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             const sol::table &rules )
{
    require_building_handle( token, def, "item" );
    static const std::map<std::string_view, condition_type> kinds = {
        { "flag", condition_type::FLAG },
        { "vitamin", condition_type::VITAMIN },
        { "component", condition_type::COMPONENT_ID },
        { "component_substring", condition_type::COMPONENT_ID_SUBSTRING },
        { "variable", condition_type::VAR },
        { "snippet", condition_type::SNIPPET_ID },
    };
    const std::size_t count = require_dense_array( rules, "item conditional names", 0 );
    std::vector<item_definition_data::name_rule> staged;
    staged.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table options = rules.raw_get<sol::table>( index );
        const std::string kind_name = options.get<std::string>( "kind" );
        const auto kind = kinds.find( kind_name );
        if( kind == kinds.end() ) {
            throw std::invalid_argument( "unknown item conditional name kind: " + kind_name );
        }
        const std::string key = options.get<std::string>( "key" );
        const bool compares_value = kind->second == condition_type::VAR ||
                                    kind->second == condition_type::SNIPPET_ID;
        const std::string value = compares_value ? options.get<std::string>( "value" ) : "";
        const sol::object name = options.get<sol::object>( "name" );
        authored_text label;
        if( name.is<localized_text>() ) {
            const localized_text &translated = name.as<const localized_text &>();
            label = { translated.singular, translated };
        } else if( name.is<std::string>() ) {
            label.raw = name.as<std::string>();
        } else {
            throw std::invalid_argument( "item conditional names require a string or localized name" );
        }
        staged.push_back( { kind->second, key, value, std::move( label ) } );
    }
    def.conditional_names = std::move( staged );
}

void item_ammunition( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::ammunition_data value;
    value.type = options.get_or( "type", std::string() );
    if( const auto count = options.get<sol::optional<std::int64_t>>( "count" ) ) {
        value.count = *count;
    }
    if( const auto stack_size = options.get<sol::optional<std::int64_t>>( "stack_size" ) ) {
        value.stack_size = *stack_size;
    }
    if( const auto damage = options.get<sol::optional<sol::table>>( "damage" ) ) {
        value.damage = read_item_damage( *damage );
    }
    value.dispersion = read_nonnegative_item_int( options, "dispersion" );
    value.loudness = read_nonnegative_item_int( options, "loudness" );
    value.recovery_chance = read_nonnegative_item_int( options, "recovery_chance" );
    def.ammunition = std::move( value );
}

void item_comestible( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    if( def.book ) {
        throw std::runtime_error( "an item cannot be both comestible and a book" );
    }
    item_definition_data::comestible_data value;
    value.type = options.get_or( "type", std::string() );
    value.calories = options.get_or<std::int64_t>( "calories", value.type == "MED" ? 0 : -1 );
    value.fun = options.get_or<std::int64_t>( "fun", 0 );
    value.healthy = options.get_or<std::int64_t>( "healthy", 0 );
    value.quench = options.get_or<std::int64_t>( "quench", 0 );
    value.spoils_in_turns = options.get_or<std::int64_t>( "spoils_in_turns", 0 );
    value.freezing_point_celsius = options.get_or( "freezing_point_celsius", 0.0 );
    value.charges = options.get_or<std::int64_t>( "charges", value.type == "MED" ? 0 : 1 );
    value.stack_size = options.get_or<std::int64_t>( "stack_size", value.charges );
    def.comestible = std::move( value );
}

void item_vitamin( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &id, const std::int64_t amount )
{
    require_building_handle( token, def, "item" );
    if( !def.comestible ) {
        throw std::runtime_error( "item vitamins require a comestible definition" );
    }
    if( id.empty() || amount < std::numeric_limits<int>::min() ||
        amount > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "item vitamin requires a valid id and native amount" );
    }
    def.comestible->vitamins[id] = amount;
}

void item_book( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::table &options )
{
    require_building_handle( token, def, "item" );
    if( def.comestible ) {
        throw std::runtime_error( "an item cannot be both a book and comestible" );
    }
    item_definition_data::book_data value;
    value.skill = options.get_or( "skill", std::string() );
    value.martial_art = options.get_or( "martial_art", std::string() );
    value.required_level = options.get_or<std::int64_t>( "required_level", 0 );
    value.maximum_level = options.get_or<std::int64_t>( "maximum_level", 0 );
    value.intelligence = options.get_or<std::int64_t>( "intelligence", 0 );
    value.read_time_turns = options.get_or<std::int64_t>( "read_time_turns", 0 );
    value.fun = options.get_or<std::int64_t>( "fun", 0 );
    value.chapters = options.get_or<std::int64_t>( "chapters", 0 );
    value.scannable = options.get_or( "scannable", false );
    value.generic = options.get_or( "generic", false );
    if( const auto proficiencies = options.get<sol::optional<sol::table>>( "proficiencies" ) ) {
        const std::size_t count = require_dense_array( *proficiencies, "book proficiencies", 0 );
        value.proficiencies.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table choice = proficiencies->raw_get<sol::table>( index );
            book_proficiency_bonus bonus;
            bonus.id = proficiency_id( choice.get<std::string>( "id" ) );
            bonus.time_factor = choice.get_or( "time_factor", bonus.time_factor );
            bonus.fail_factor = choice.get_or( "fail_factor", bonus.fail_factor );
            bonus.include_prereqs = choice.get_or( "include_prereqs", bonus.include_prereqs );
            bonus.cap = choice.get_or( "cap", bonus.cap );
            value.proficiencies.push_back( std::move( bonus ) );
        }
    }
    def.book = std::move( value );
}

void item_tool( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "item" );
    if( options ) {
        auto value = def.tool.value_or( item_definition_data::tool_data{} );
        if( const auto ammo = options->get<sol::optional<sol::table>>( "ammo_types" ) ) {
            const std::size_t count = require_dense_array( *ammo, "tool ammo types", 0 );
            value.ammo_types = std::set<std::string> {};
            for( std::size_t index = 1; index <= count; ++index ) {
                value.ammo_types->insert( ammo->get<std::string>( index ) );
            }
        }
        for( const auto &setting : item_definition_data::tool_data::charge_settings ) {
            if( const auto charge = read_nonnegative_item_int( *options, setting.name ) ) {
                value.*setting.authored = *charge;
            }
        }
        if( value.charge_factor && *value.charge_factor == 0 ) {
            throw std::invalid_argument( "tool charge_factor must be positive" );
        }
        if( const auto power = options->get<sol::optional<std::int64_t>>( "power_milliwatts" ) ) {
            if( *power < 0 ) {
                throw std::invalid_argument( "tool power draw must be nonnegative" );
            }
            value.power_draw = units::from_milliwatt( *power );
        }
        if( const auto subtype = options->get<sol::optional<std::string>>( "crafting_subtype" ) ) {
            value.subtype = itype_id( *subtype );
        }
        const sol::object revert_message = ( *options )["revert_message"];
        if( revert_message.valid() && revert_message.get_type() != sol::type::nil ) {
            value.revert_message = read_singular_text( revert_message, {}, "tool revert message" );
        }
        def.tool = std::move( value );
    }
    def.has_tool = true;
}

void item_armor( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                 const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "item" );
    if( options ) {
        auto value = def.armor.value_or( item_definition_data::armor_data{} );
        if( const auto warmth = options->get<sol::optional<std::int64_t>>( "warmth" ) ) {
            value.warmth = *warmth;
        }
        if( const auto worn = options->get<sol::optional<std::int64_t>>( "max_worn" ) ) {
            value.max_worn = *worn;
        }
        def.armor = std::move( value );
    }
    def.has_armor = true;
}

void item_armor_portion( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::armor_portion_definition value;
    const sol::table covers = options.get<sol::table>( "covers" );
    const std::size_t count = require_dense_array( covers, "armor covered parts", 0 );
    for( std::size_t index = 1; index <= count; ++index ) {
        value.covers.insert( covers.get<std::string>( index ) );
    }
    if( const auto sub_parts = options.get<sol::optional<sol::table>>( "sub_parts" ) ) {
        const std::size_t sub_count = require_dense_array( *sub_parts, "armor covered subparts", 0 );
        for( std::size_t index = 1; index <= sub_count; ++index ) {
            value.sub_parts.insert( sub_parts->get<std::string>( index ) );
        }
    }
    value.encumbrance = options.get_or<std::int64_t>( "encumbrance", 0 );
    value.coverage = options.get_or<std::int64_t>( "coverage", 0 );
    value.material_thickness = options.get_or( "material_thickness", 0.0 );
    value.environmental_protection = options.get_or<std::int64_t>( "environmental_protection", 0 );
    if( const auto materials = options.get<sol::optional<sol::table>>( "materials" ) ) {
        const std::size_t material_count = require_dense_array( *materials, "armor materials", 0 );
        for( std::size_t index = 1; index <= material_count; ++index ) {
            value.materials.insert( materials->get<std::string>( index ) );
        }
    }
    def.armor_portions.push_back( std::move( value ) );
    def.has_armor = true;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
