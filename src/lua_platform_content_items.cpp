#include "lua_platform_content_items.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items/impl.h"

namespace cata::lua_platform::items_detail
{

struct item_definition_handle {
    std::shared_ptr<item_definition_data> definition;
    std::shared_ptr<owner_token> token;

    item_definition_handle &mass( std::int64_t grams ) {
        require_building_handle( token, *definition, "item" );
        if( grams < 0 || grams > std::numeric_limits<std::int64_t>::max() / 1000 ) {
            throw std::runtime_error( "item mass is outside the native range" );
        }
        definition->mass_grams = grams;
        definition->mass_milligrams.reset();
        definition->has_mass = true;
        return *this;
    }

    item_definition_handle &mass_milligrams( std::int64_t milligrams ) {
        require_building_handle( token, *definition, "item" );
        if( milligrams < 0 ) {
            throw std::invalid_argument( "item mass cannot be negative" );
        }
        definition->mass_grams = 0;
        definition->mass_milligrams = milligrams;
        definition->has_mass = true;
        return *this;
    }

    item_definition_handle &volume( std::int64_t milliliters ) {
        require_building_handle( token, *definition, "item" );
        if( milliliters < 0 ||
            milliliters > std::numeric_limits<units::volume::value_type>::max() ) {
            throw std::runtime_error( "item volume is outside the native range" );
        }
        definition->volume_ml = milliliters;
        definition->has_volume = true;
        return *this;
    }

    item_definition_handle &price( std::int64_t cents ) {
        require_building_handle( token, *definition, "item" );
        if( cents < 0 || cents > std::numeric_limits<units::money::value_type>::max() ) {
            throw std::runtime_error( "item price is outside the native range" );
        }
        definition->price_cents = cents;
        definition->has_price = true;
        return *this;
    }

    item_definition_handle &price_postapoc( std::int64_t cents ) {
        require_building_handle( token, *definition, "item" );
        if( cents < 0 || cents > std::numeric_limits<units::money::value_type>::max() ) {
            throw std::runtime_error( "item post-Cataclysm price is outside the native range" );
        }
        definition->price_postapoc_cents = cents;
        definition->has_price_postapoc = true;
        return *this;
    }

    item_definition_handle &melee( const std::string &damage_type, double amount ) {
        require_building_handle( token, *definition, "item" );
        if( damage_type.empty() || !std::isfinite( amount ) ) {
            throw std::runtime_error( "item melee damage requires a type and finite amount" );
        }
        definition->melee_damage[damage_type] = amount;
        return *this;
    }

    item_definition_handle &throwing_damage( const sol::table &entries ) {
        require_building_handle( token, *definition, "item" );
        definition->throwing_damage = read_item_damage( entries );
        return *this;
    }

    item_definition_handle &throw_correction( const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "item" );
        definition->throw_correction = options ?
                                       std::make_optional( read_throw_correction( *options ) ) : std::nullopt;
        definition->replace_throw_correction = true;
        return *this;
    }

    item_definition_handle &adjust_measurements( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        for( const auto &[field, member] : item_measurement_changes::fields ) {
            if( const auto value = options.get<sol::optional<sol::table>>( field ) ) {
                const auto factor = value->get<sol::optional<double>>( "factor" );
                const auto offset = value->get<sol::optional<std::int64_t>>( "offset" );
                if( factor.has_value() == offset.has_value() ||
                    ( factor && ( !std::isfinite( *factor ) || *factor <= 0.0 ) ) ) {
                    throw std::invalid_argument( "item measurement requires a positive factor or an integer offset" );
                }
                auto &adjustment = ( definition->measurements.*member ).emplace();
                adjustment.factor = factor ? std::optional<double>( *factor ) : std::nullopt;
                adjustment.offset = offset.value_or( 0 );
            }
        }
        return *this;
    }

    item_definition_handle &adjust_melee_damage( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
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
        read_values( "factors", 1.0f, definition->melee_factors );
        read_values( "bonuses", 0.0f, definition->melee_bonuses );
        return *this;
    }

    item_definition_handle &magazine_ammo( const std::string &ammo_type,
                                           std::int64_t capacity ) {
        require_building_handle( token, *definition, "item" );
        if( ammo_type.empty() || capacity <= 0 ||
            capacity > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "item magazine ammo requires a type and positive native capacity" );
        }
        definition->magazine_ammo[ammo_type] = capacity;
        return *this;
    }

    item_definition_handle &magazine_capacity( std::int64_t capacity ) {
        require_building_handle( token, *definition, "item" );
        if( capacity <= 0 || capacity > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item magazine capacity is outside the native range" );
        }
        definition->magazine_capacity = capacity;
        definition->has_magazine_capacity = true;
        return *this;
    }

    item_definition_handle &material( const std::string &id, std::int64_t portions ) {
        require_building_handle( token, *definition, "item" );
        if( id.empty() || portions <= 0 || portions > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item material requires a non-empty id and positive portions" );
        }
        definition->materials.push_back( { id, portions } );
        return *this;
    }

    item_definition_handle &replace_material( const std::string &original,
            const std::string &replacement ) {
        require_building_handle( token, *definition, "item" );
        if( original.empty() || replacement.empty() || original == replacement ) {
            throw std::invalid_argument( "item material replacement requires two different ids" );
        }
        definition->material_replacements.emplace_back( material_id( original ),
                material_id( replacement ) );
        return *this;
    }

    item_definition_handle &fault( const std::string &id, std::int64_t weight ) {
        require_building_handle( token, *definition, "item" );
        if( id.empty() || weight < 0 || weight > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "item fault requires an id and nonnegative integer weight" );
        }
        definition->faults.emplace_back( fault_id( id ), static_cast<int>( weight ) );
        return *this;
    }

    item_definition_handle &fault_group( const std::string &id, const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        const auto weight = options.get_or<std::int64_t>( "weight_override", -1 );
        const auto add = options.get_or<std::int64_t>( "weight_add", 0 );
        const auto multiplier = options.get_or( "weight_multiplier", 1.0 );
        if( id.empty() || weight < -1 || weight > std::numeric_limits<int>::max() ||
            add < std::numeric_limits<int>::min() || add > std::numeric_limits<int>::max() ||
            !std::isfinite( multiplier ) || std::abs( multiplier ) > std::numeric_limits<float>::max() ) {
            throw std::invalid_argument( "item fault group has invalid weight options" );
        }
        definition->fault_groups.emplace_back( static_cast<int>( weight ), static_cast<int>( add ),
                                               static_cast<float>( multiplier ), id );
        return *this;
    }

    item_definition_handle &mounted_charge( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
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
        definition->mounted_charge = profile;
        definition->clear_mounted_charge = false;
        return *this;
    }

    item_definition_handle &clear_mounted_charge() {
        require_building_handle( token, *definition, "item" );
        definition->mounted_charge.reset();
        definition->clear_mounted_charge = true;
        return *this;
    }

    item_definition_handle &quality( const std::string &id, std::int64_t level,
                                     const sol::optional<double> &speed ) {
        require_building_handle( token, *definition, "item" );
        definition->qualities.push_back( read_item_quality( id, level, speed.value_or( 1.0 ) ) );
        return *this;
    }

    item_definition_handle &adjust_quality( const std::string &quality, std::int64_t offset ) {
        require_building_handle( token, *definition, "item" );
        definition->quality_adjustments.emplace_back( quality_id( quality ),
                item_option_int( offset, "quality level offset" ) );
        return *this;
    }

    item_definition_handle &flag( const std::string &id ) {
        require_building_handle( token, *definition, "item" );
        if( id.empty() ) {
            throw std::runtime_error( "item flag id cannot be empty" );
        }
        definition->flags.insert( id );
        return *this;
    }

    item_definition_handle &clear_flags() {
        require_building_handle( token, *definition, "item" );
        definition->clear_flags = true;
        definition->flags.clear();
        return *this;
    }

    item_definition_handle &clear_melee_damage() {
        require_building_handle( token, *definition, "item" );
        definition->clear_melee_damage = true;
        definition->melee_damage.clear();
        return *this;
    }

    item_definition_handle &variants( const sol::table &variants ) {
        require_building_handle( token, *definition, "item" );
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
        definition->variants = std::move( values );
        return *this;
    }

    item_definition_handle &conditional_names( const sol::table &rules ) {
        require_building_handle( token, *definition, "item" );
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
        definition->conditional_names = std::move( staged );
        return *this;
    }

    item_definition_handle &ammunition( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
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
        definition->ammunition = std::move( value );
        return *this;
    }

    item_definition_handle &comestible( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        if( definition->book ) {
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
        definition->comestible = std::move( value );
        return *this;
    }

    item_definition_handle &vitamin( const std::string &id, std::int64_t amount ) {
        require_building_handle( token, *definition, "item" );
        if( !definition->comestible ) {
            throw std::runtime_error( "item vitamins require a comestible definition" );
        }
        if( id.empty() || amount < std::numeric_limits<int>::min() ||
            amount > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item vitamin requires a valid id and native amount" );
        }
        definition->comestible->vitamins[id] = amount;
        return *this;
    }

    item_definition_handle &book( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        if( definition->comestible ) {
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
        definition->book = std::move( value );
        return *this;
    }

    item_definition_handle &tool( const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "item" );
        if( options ) {
            auto value = definition->tool.value_or( item_definition_data::tool_data{} );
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
            definition->tool = std::move( value );
        }
        definition->has_tool = true;
        return *this;
    }

    item_definition_handle &magazine_well( const sol::table &options ) {
        return stage_pocket( options, pocket_type::MAGAZINE_WELL );
    }

    item_definition_handle &armor( const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "item" );
        if( options ) {
            auto value = definition->armor.value_or( item_definition_data::armor_data{} );
            if( const auto warmth = options->get<sol::optional<std::int64_t>>( "warmth" ) ) {
                value.warmth = *warmth;
            }
            if( const auto worn = options->get<sol::optional<std::int64_t>>( "max_worn" ) ) {
                value.max_worn = *worn;
            }
            definition->armor = std::move( value );
        }
        definition->has_armor = true;
        return *this;
    }

    item_definition_handle &armor_portion( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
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
        definition->armor_portions.push_back( std::move( value ) );
        definition->has_armor = true;
        return *this;
    }

    item_definition_handle &container_pocket( const sol::table &options ) {
        return stage_pocket( options, pocket_type::CONTAINER );
    }

    item_definition_handle &magazine_pocket( const sol::table &options ) {
        return stage_pocket( options, pocket_type::MAGAZINE );
    }

    item_definition_handle &file_storage_pocket( const sol::table &options ) {
        return stage_pocket( options, pocket_type::E_FILE_STORAGE );
    }

    item_definition_handle &stage_pocket( const sol::table &options, pocket_type kind ) {
        require_building_handle( token, *definition, "item" );
        pocket_data pocket;
        pocket.type = kind;
        pocket.was_loaded = true;
        const std::int64_t volume = kind == pocket_type::CONTAINER ?
                                    options.get<std::int64_t>( "max_volume_ml" ) :
                                    options.get_or<std::int64_t>( "max_volume_ml",
                                        units::to_milliliter( pocket.raw_volume_capacity ) );
        const std::int64_t mass = kind == pocket_type::CONTAINER ?
                                  options.get<std::int64_t>( "max_weight_milligrams" ) :
                                  options.get_or( "max_weight_milligrams",
                                      static_cast<std::int64_t>( units::to_milligram( pocket.max_contains_weight ) ) );
        const auto length = options.get<std::optional<std::int64_t>>( "max_item_length_mm" );
        const std::int64_t moves = options.get_or<std::int64_t>( "moves", 100 );
        const double weight_multiplier = options.get_or( "weight_multiplier", 1.0 );
        const double encumbrance_multiplier = options.get_or( "volume_encumber_modifier", 1.0 );
        const double spoil_multiplier = options.get_or( "spoil_multiplier", 1.0 );
        const double volume_multiplier = options.get_or( "volume_multiplier", 1.0 );
        const double insulation = options.get_or( "insulation", 1.0 );
        const auto sealed_spoil = options.get<sol::optional<double>>( "sealed_spoil_multiplier" );
        const auto nonnegative_int = []( const std::int64_t value ) {
            return value >= 0 && value <= std::numeric_limits<int>::max();
        };
        const auto nonnegative_float = []( const double value ) {
            return std::isfinite( value ) && value >= 0.0 && value <= std::numeric_limits<float>::max();
        };
        if( !nonnegative_int( volume ) || mass < 0 || ( length && !nonnegative_int( *length ) ) ||
            !nonnegative_int( moves ) || !nonnegative_float( weight_multiplier ) ||
            !nonnegative_float( encumbrance_multiplier ) || !nonnegative_float( spoil_multiplier ) ||
            !nonnegative_float( volume_multiplier ) || !nonnegative_float( insulation ) ||
            ( sealed_spoil && !nonnegative_float( *sealed_spoil ) ) ) {
            throw std::invalid_argument( "item pocket has an invalid capacity, cost or multiplier" );
        }
        const auto size_option = [&options, &nonnegative_int]( const char *field ) -> std::optional<int> {
            if( const auto size = options.get<sol::optional<std::int64_t>>( field ) ) {
                if( !nonnegative_int( *size ) ) {
                    throw std::invalid_argument( std::string( "invalid item pocket " ) + field );
                }
                return static_cast<int>( *size );
            }
            return std::nullopt;
        };
        if( kind == pocket_type::MAGAZINE ) {
            const sol::table capacities = options.get<sol::table>( "ammo_capacities" );
            for( const auto &entry : capacities ) {
                if( entry.first.get_type() != sol::type::string || !entry.second.is<lua_Integer>() ) {
                    throw std::invalid_argument( "magazine pocket needs ammunition IDs and integer capacities" );
                }
                const int capacity = item_option_int( entry.second.as<std::int64_t>(),
                                                      "magazine pocket capacity" );
                if( capacity <= 0 ) {
                    throw std::invalid_argument( "magazine pocket capacity must be positive" );
                }
                pocket.ammo_restriction.emplace( ammotype( entry.first.as<std::string>() ), capacity );
            }
            if( pocket.ammo_restriction.empty() ) {
                throw std::invalid_argument( "magazine pocket needs at least one ammunition type" );
            }
        } else {
            pocket.raw_volume_capacity = units::from_milliliter( static_cast<int>( volume ) );
            pocket.max_contains_weight = units::from_milligram( mass );
            if( length ) {
                pocket.max_item_length = units::from_millimeter( static_cast<int>( *length ) );
            } else {
                pocket.max_item_length = units::default_length_from_volume( pocket.raw_volume_capacity ) * M_SQRT2;
            }
            if( const auto item_volume = size_option( "max_item_volume_ml" ) ) {
                pocket.max_item_volume = units::from_milliliter( *item_volume );
            }
            pocket.min_item_volume = units::from_milliliter( size_option( "min_item_volume_ml" ).value_or(
                    0 ) );
            pocket.min_item_length = units::from_millimeter( size_option( "min_item_length_mm" ).value_or(
                    0 ) );
            pocket.volume_encumber_modifier = static_cast<float>( encumbrance_multiplier );
        }
        if( kind == pocket_type::E_FILE_STORAGE ) {
            const std::int64_t memory = options.get<std::int64_t>( "memory_kb" );
            if( memory < 0 ) {
                throw std::invalid_argument( "file storage capacity must be nonnegative" );
            }
            pocket.ememory_max = units::from_kilobytes( memory );
        }
        pocket.magazine_well = units::from_milliliter( size_option( "magazine_well_ml" ).value_or( 0 ) );
        pocket.moves = static_cast<int>( moves );
        pocket.weight_multiplier = static_cast<float>( weight_multiplier );
        pocket.spoil_multiplier = static_cast<float>( spoil_multiplier );
        pocket.volume_multiplier = static_cast<float>( volume_multiplier );
        pocket.insulation = static_cast<float>( insulation );
        if( sealed_spoil ) {
            pocket.sealed_data = cata::make_value<sealable_data>();
            pocket.sealed_data->spoil_multiplier = static_cast<float>( *sealed_spoil );
            pocket.sealed_data->was_loaded = true;
        }
        pocket.watertight = options.get_or( "watertight", false );
        pocket.airtight = options.get_or( "airtight", false );
        pocket.open_container = options.get_or( "open_container", false );
        pocket.transparent = options.get_or( "transparent", false );
        pocket.fire_protection = options.get_or( "fire_protection", false );
        pocket.rigid = options.get_or( "rigid", false );
        pocket.holster = options.get_or( "holster", false );
        pocket.forbidden = options.get_or( "forbidden", false );
        const authored_text description = read_text_option( options, "description", {},
            "item pocket description" );
        pocket.description = description.native();
        if( const auto materials = options.get<sol::optional<sol::table>>( "allowed_materials" ) ) {
            const std::size_t count = require_dense_array( *materials, "item pocket allowed materials", 0 );
            for( std::size_t index = 1; index <= count; ++index ) {
                pocket.material_restriction.insert( material_id( materials->raw_get<std::string>( index ) ) );
            }
        }
        auto flags = options.get<sol::optional<sol::table>>( "allowed_flags" );
        if( !flags && kind == pocket_type::MAGAZINE_WELL ) {
            flags = options.get<sol::optional<sol::table>>( "flags" );
        }
        if( flags ) {
            const std::size_t count = require_dense_array( *flags, "item pocket allowed flags", 0 );
            for( std::size_t index = 1; index <= count; ++index ) {
                pocket.add_flag_restriction( flag_id( flags->raw_get<std::string>( index ) ) );
            }
        }
        if( const auto magazine = options.get<sol::optional<std::string>>( "default_magazine" ) ) {
            if( magazine->empty() ) {
                throw std::invalid_argument( "item pocket default magazine ID is empty" );
            }
            pocket.default_magazine = itype_id( *magazine );
        }
        if( const auto restriction = options.get<sol::optional<sol::table>>( "allowed_items" ) ) {
            const std::size_t count = require_dense_array( *restriction, "item pocket allowed items", 1 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const itype_id id( restriction->get<std::string>( index ) );
                pocket.item_id_restriction.insert( id );
                if( index == 1 ) {
                    pocket.default_magazine = id;
                }
            }
        }
        definition->pockets.push_back( { std::move( pocket ), description } );
        return *this;
    }

    item_definition_handle &deploy_furniture( const std::string &id ) {
        require_building_handle( token, *definition, "item" );
        if( id.empty() ) {
            throw std::invalid_argument( "item deployment requires a furniture id" );
        }
        definition->deploy_furniture = id;
        return *this;
    }

    item_definition_handle &deploy_appliance( const std::string &base_id ) {
        require_building_handle( token, *definition, "item" );
        if( base_id.empty() ) {
            throw std::invalid_argument( "item deployment requires an appliance base item id" );
        }
        definition->deploy_appliance = base_id;
        return *this;
    }

    item_definition_handle &reveal_map( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::map_reveal reveal;
        reveal.radius = options.get<std::int64_t>( "radius" );
        reveal.atlas_jurisdiction = options.get_or( "atlas_jurisdiction", std::string() );
        reveal.message = read_text_option( options, "message", {}, "map reveal message" );
        if( const auto targets = options.get<sol::optional<sol::table>>( "terrains" ) ) {
            const std::size_t count = require_dense_array( *targets, "map reveal terrains", 0 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table target = targets->raw_get<sol::table>( index );
                reveal.terrains.emplace_back( target.get<std::string>( "id" ),
                                              io::string_to_enum<ot_match_type>( target.get_or( "match", std::string( "CONTAINS" ) ) ) );
            }
        }
        definition->reveal_map = std::move( reveal );
        return *this;
    }

    item_definition_handle &native_use( const std::string &action ) {
        require_building_handle( token, *definition, "item" );
        if( !Item_factory::has_parameterless_iuse( action ) ) {
            throw std::invalid_argument( "Unknown or unavailable native item action '" + action + "'" );
        }
        definition->native_use_actions.insert( action );
        return *this;
    }

    item_definition_handle &capture_creature( const std::string &size ) {
        require_building_handle( token, *definition, "item" );
        if( Creature::size_map.count( size ) == 0 ) {
            throw std::invalid_argument( "item capture requires a native creature size" );
        }
        definition->capture_size = size;
        definition->capture_on_use = true;
        return *this;
    }

    item_definition_handle &link_cable( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::cable_link_data data;
        link_up_actor &actor = data.actor;
        actor.cable_length = item_option_int( options.get_or<std::int64_t>( "cable_length", -1 ),
                                              "cable length" );
        actor.charge_rate = units::from_milliwatt( options.get_or<std::int64_t>( "charge_milliwatts", 0 ) );
        actor.efficiency = item_option_float( options, "efficiency", 0.85 );
        actor.move_cost = item_option_int( options.get_or<std::int64_t>( "move_cost", 5 ),
                                           "cable link move cost" );
        actor.targets = { link_state::no_link, link_state::vehicle_port };
        if( const auto targets = options.get<sol::optional<sol::table>>( "targets" ) ) {
            actor.targets.clear();
            const std::size_t count = require_dense_array( *targets, "cable link targets", 0 );
            for( std::size_t i = 1; i <= count; ++i ) {
                actor.targets.insert( io::string_to_enum<link_state>( targets->raw_get<std::string>( i ) ) );
            }
        }
        if( const auto extend = options.get<sol::optional<sol::table>>( "can_extend" ) ) {
            const std::size_t count = require_dense_array( *extend, "cable extension IDs", 0 );
            for( std::size_t i = 1; i <= count; ++i ) {
                actor.can_extend.insert( extend->raw_get<std::string>( i ) );
            }
        }
        data.ammo_scale = read_nonnegative_item_int( options, "ammo_scale" );
        data.menu_text = read_text_option( options, "menu_text", {}, "cable link menu text" );
        actor.menu_text = data.menu_text.native();
        definition->cable_link.emplace( std::move( data ) );
        return *this;
    }

    item_definition_handle &deploy_monster( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::monster_deployment_data data;
        place_monster_iuse &actor = data.actor;
        actor.mtypeid = mtype_id( options.get<std::string>( "monster" ) );
        if( actor.mtypeid.is_empty() || actor.mtypeid.is_null() ) {
            throw std::invalid_argument( "item monster deployment needs a monster type ID" );
        }
        actor.place_randomly = options.get_or( "place_randomly", false );
        actor.is_pet = options.get_or( "is_pet", false );
        actor.moves = item_option_int( options.get_or<std::int64_t>( "moves", 100 ),
                                       "monster deployment moves" );
        actor.difficulty = item_option_int( options.get_or<std::int64_t>( "difficulty", 0 ),
                                            "monster programming difficulty" );
        actor.need_charges = read_nonnegative_item_int( options, "need_charges" ).value_or( 0 );
        if( const auto skills = options.get<sol::optional<sol::table>>( "skills" ) ) {
            const std::size_t count = require_dense_array( *skills, "monster deployment skills", 0 );
            for( std::size_t i = 1; i <= count; ++i ) {
                actor.skills.emplace( skills->raw_get<std::string>( i ) );
            }
        }
        data.friendly_message = read_text_option( options, "friendly_message", {},
            "friendly deployment message" );
        data.hostile_message = read_text_option( options, "hostile_message", {},
            "hostile deployment message" );
        actor.friendly_msg = data.friendly_message.native();
        actor.hostile_msg = data.hostile_message.native();
        definition->monster_deployment.emplace( std::move( data ) );
        return *this;
    }

    item_definition_handle &firestarter( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        firestarter_actor actor;
        actor.moves_cost_fast = item_option_int( options.get_or<std::int64_t>( "moves", 100 ),
            "firestarter moves" );
        actor.moves_cost_slow = item_option_int( options.get_or<std::int64_t>( "moves_slow", 1000 ),
            "firestarter slow moves" );
        actor.need_sunlight = options.get_or( "need_sunlight", false );
        if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities_needed" ) ) {
            for( const auto &entry : *qualities ) {
                if( entry.first.get_type() != sol::type::string || !entry.second.is<lua_Integer>() ) {
                    throw std::invalid_argument( "firestarter qualities need IDs and integer levels" );
                }
                actor.qualities_needed.emplace( quality_id( entry.first.as<std::string>() ),
                                                item_option_int( entry.second.as<std::int64_t>(),
                                                        "firestarter quality level" ) );
            }
        }
        definition->fire_starting.emplace( std::move( actor ) );
        return *this;
    }

    item_definition_handle &place_trap( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        const auto read_placement = []( const sol::table & source, place_trap_actor::data & placement ) {
            placement.trap = trap_str_id( source.get<std::string>( "trap" ) );
            if( placement.trap.is_empty() || placement.trap.is_null() ) {
                throw std::invalid_argument( "item trap placement needs a trap ID" );
            }
            placement.moves = item_option_int( source.get_or<std::int64_t>( "moves", 100 ),
                                               "trap placement moves" );
            placement.practice = item_option_int( source.get_or<std::int64_t>( "practice", 0 ),
                                                  "trap placement practice" );
            authored_text message = read_text_option( source, "message", {}, "trap placement message" );
            placement.done_message = message.native();
            return message;
        };
        item_definition_data::trap_placement_data data;
        place_trap_actor &actor = data.actor;
        data.message = read_placement( options, actor.unburied_data );
        actor.allow_underwater = options.get_or( "allow_underwater", false );
        actor.allow_under_player = options.get_or( "allow_under_player", false );
        actor.needs_solid_neighbor = options.get_or( "needs_solid_neighbor", false );
        if( const auto terrain = options.get<sol::optional<std::string>>( "needs_neighbor_terrain" ) ) {
            actor.needs_neighbor_terrain = ter_str_id( *terrain );
        }
        if( const auto outer = options.get<sol::optional<std::string>>( "outer_layer_trap" ) ) {
            actor.outer_layer_trap = trap_str_id( *outer );
        }
        const auto buried = options.get<sol::optional<sol::table>>( "buried" );
        data.bury_question = read_text_option( options, "bury_question", {}, "trap burial question" );
        if( static_cast<bool>( buried ) != !data.bury_question.empty() ) {
            throw std::invalid_argument( "buried trap placement needs both a prompt and a buried trap" );
        }
        if( buried ) {
            actor.bury_question = data.bury_question.native();
            data.buried_message = read_placement( *buried, actor.buried_data );
        }
        definition->trap_placement.emplace( std::move( data ) );
        return *this;
    }

    item_definition_handle &message_on_use( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        definition->use_message = item_definition_data::use_message_data{
            read_text_option( options, "message", {}, "item use message" ),
            read_text_option( options, "menu_text", {}, "item use message menu text" )
        };
        return *this;
    }

    item_definition_handle &heal( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        heal_actor treatment;
        treatment.move_cost = item_option_int( options.get<std::int64_t>( "move_cost" ),
                                               "healing move cost" );
        treatment.limb_power = item_option_float( options, "limb_power", 0.0 );
        treatment.head_power = item_option_float( options, "head_power", 0.8f * treatment.limb_power );
        treatment.torso_power = item_option_float( options, "torso_power", 1.5f * treatment.limb_power );
        treatment.limb_scaling = item_option_float( options, "limb_scaling", 0.25f * treatment.limb_power );
        const double ratio = treatment.limb_power < 0.0001f ? 0.0 :
                             static_cast<double>( treatment.limb_scaling / treatment.limb_power );
        treatment.head_scaling = item_option_float( options, "head_scaling", ratio * treatment.head_power );
        treatment.torso_scaling = item_option_float( options, "torso_scaling",
            ratio * treatment.torso_power );
        treatment.bandages_power = item_option_float( options, "bandages_power", 0.0 );
        treatment.bandages_scaling = item_option_float( options, "bandages_scaling",
            0.25f * treatment.bandages_power );
        treatment.disinfectant_power = item_option_float( options, "disinfectant_power", 0.0 );
        treatment.disinfectant_scaling = item_option_float( options, "disinfectant_scaling",
            0.25f * treatment.disinfectant_power );
        treatment.bleed = item_option_int( options.get_or<std::int64_t>( "bleed", 0 ),
                                           "healing bleeding reduction" );
        treatment.bite = item_option_float( options, "bite", 0.0 );
        treatment.infect = item_option_float( options, "infect", 0.0 );
        if( treatment.move_cost < 0 ||
            !( treatment.limb_power || treatment.head_power || treatment.torso_power ||
               treatment.bandages_power || treatment.bleed || treatment.disinfectant_power ||
               treatment.bite || treatment.infect ) ) {
            throw std::invalid_argument( "item healing requires a nonnegative move cost and a treatment effect" );
        }
        if( const auto used = options.get<sol::optional<sol::table>>( "used_up_item" ) ) {
            const std::string id = used->get<std::string>( "id" );
            if( id.empty() ) {
                throw std::invalid_argument( "healing used-up item requires an id" );
            }
            treatment.used_up_item_id = itype_id( id );
            treatment.used_up_item_quantity = item_option_int( used->get_or<std::int64_t>( "quantity", 1 ),
                "healing used-up item quantity" );
            treatment.used_up_item_charges = item_option_int( used->get_or<std::int64_t>( "charges", 1 ),
                "healing used-up item charges" );
            if( const auto flags = used->get<sol::optional<sol::table>>( "flags" ) ) {
                const std::size_t count = require_dense_array( *flags, "healing used-up item flags", 0 );
                for( std::size_t i = 1; i <= count; ++i ) {
                    treatment.used_up_item_flags.emplace( flags->raw_get<std::string>( i ) );
                }
            }
        }
        definition->healing.emplace( std::move( treatment ) );
        return *this;
    }

    static cast_spell_actor read_spell_action( const sol::table &options ) {
        cast_spell_actor action;
        action.item_spell = spell_id( options.get<std::string>( "spell" ) );
        action.spell_level = item_option_int( options.get<std::int64_t>( "level" ), "item spell level" );
        if( action.item_spell.is_empty() ) {
            throw std::invalid_argument( "item spell action requires a spell id" );
        }
        action.no_fail = options.get_or( "no_fail", false );
        action.need_worn = options.get_or( "need_worn", false );
        action.need_wielding = options.get_or( "need_wielding", false );
        action.mundane = options.get_or( "mundane", false );
        return action;
    }

    item_definition_handle &cast_spell( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        definition->spell_use.emplace( read_spell_action( options ) );
        return *this;
    }

    item_definition_handle &cast_spell_on_expiry( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        definition->expiry_action.emplace<cast_spell_actor>( read_spell_action( options ) );
        return *this;
    }

    item_definition_handle &play_instrument() {
        require_building_handle( token, *definition, "item" );
        definition->play_instrument = true;
        return *this;
    }

    item_definition_handle &assemble_ammo_belt( const std::string &belt ) {
        require_building_handle( token, *definition, "item" );
        if( belt.empty() ) {
            throw std::invalid_argument( "ammo belt assembly requires the resulting item id" );
        }
        definition->assembled_belt = itype_id( belt );
        return *this;
    }

    item_definition_handle &transform_on_use( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_transform_action action = read_item_transform_action( options );
        if( action.minimum_age ) {
            definition->delayed_transform_use = std::move( action );
        } else {
            definition->transform_use = std::move( action );
        }
        return *this;
    }

    item_definition_handle &transform_into( const sol::table &result ) {
        require_building_handle( token, *definition, "item" );
        item_transformation transformation = read_item_transformation( result );
        if( transformation.target.is_empty() ) {
            throw std::invalid_argument( "an automatic item transformation requires a specific target" );
        }
        definition->transform_result = std::move( transformation );
        return *this;
    }

    item_definition_handle &activate_effects( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::activation_data value;
        value.message = read_singular_text( options["message"], {}, "item activation message" );
        value.move_cost = options.get_or<std::int64_t>( "move_cost", 100 );
        const sol::table effects = options.get<sol::table>( "effects" );
        const std::size_t count = require_dense_array( effects, "item activation effects", 1 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table effect = effects.get<sol::table>( index );
            value.effects.push_back( {
                effect.get<std::string>( "id" ),
                effect.get_or<std::int64_t>( "duration_turns", 0 ),
                effect.get_or<std::int64_t>( "intensity", 0 ),
                effect.get_or( "permanent", false )
            } );
        }
        const sol::object dots_object = options.raw_get<sol::object>( "damage_over_time" );
        if( dots_object.valid() && dots_object.get_type() != sol::type::nil ) {
            if( dots_object.get_type() != sol::type::table ) {
                throw std::invalid_argument( "item activation damage_over_time must be an array table" );
            }
            const sol::table dots = dots_object.as<sol::table>();
            const std::size_t dot_count = require_dense_array( dots, "item activation damage_over_time", 1 );
            for( std::size_t index = 1; index <= dot_count; ++index ) {
                const sol::object entry_object = dots.raw_get<sol::object>( index );
                if( entry_object.get_type() != sol::type::table ) {
                    throw std::invalid_argument( "item activation damage_over_time entry must be a table" );
                }
                const sol::table dot = entry_object.as<sol::table>();
                item_definition_data::activation_damage_over_time_data dot_data;
                dot_data.damage_type = dot.get_or( "damage_type", std::string() );
                dot_data.duration_turns = dot.get_or<std::int64_t>( "duration_turns", 0 );
                dot_data.amount = dot.get_or( "amount", 0.0 );
                const sol::object bps_object = dot.raw_get<sol::object>( "bodyparts" );
                if( !bps_object.valid() || bps_object.get_type() != sol::type::table ) {
                    throw std::invalid_argument( "item activation damage_over_time bodyparts must be an array table" );
                }
                const sol::table bodyparts = bps_object.as<sol::table>();
                const std::size_t bp_count = require_dense_array(
                                                 bodyparts, "item activation damage_over_time bodyparts", 1 );
                dot_data.bodyparts.reserve( bp_count );
                for( std::size_t bp_index = 1; bp_index <= bp_count; ++bp_index ) {
                    dot_data.bodyparts.push_back( bodyparts.get<std::string>( bp_index ) );
                }
                value.damage_over_time.push_back( std::move( dot_data ) );
            }
        }
        definition->activation = std::move( value );
        return *this;
    }

    item_definition_handle &ammo_pocket( const std::string &ammo, std::int64_t capacity ) {
        require_building_handle( token, *definition, "item" );
        if( ammo.empty() || capacity <= 0 || capacity > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "ammo pocket requires an ammunition type and positive native capacity" );
        }
        definition->ammo_pocket[ammo] = capacity;
        return *this;
    }

    item_definition_handle &passive_enchantment( const std::string &id ) {
        require_building_handle( token, *definition, "item" );
        if( id.empty() ) {
            throw std::invalid_argument( "item passive enchantment id cannot be empty" );
        }
        definition->passive_enchantments.push_back( id );
        return *this;
    }

    item_definition_handle &teach_spells( const sol::table &spells ) {
        require_building_handle( token, *definition, "item" );
        const std::size_t count = require_dense_array( spells, "learnable spells", 1 );
        std::vector<std::string> ids;
        ids.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            ids.push_back( spells.raw_get<std::string>( index ) );
        }
        definition->learned_spells = std::move( ids );
        return *this;
    }

    item_definition_handle &martial_arts_manual() {
        require_building_handle( token, *definition, "item" );
        definition->martial_arts_manual = true;
        return *this;
    }

    item_definition_handle &clear_use_actions() {
        require_building_handle( token, *definition, "item" );
        definition->clear_use_actions = true;
        definition->deploy_appliance.clear();
        definition->reveal_map.reset();
        definition->healing.reset();
        definition->use_message.reset();
        definition->cable_link.reset();
        definition->monster_deployment.reset();
        definition->trap_placement.reset();
        definition->fire_starting.reset();
        definition->capture_on_use = false;
        definition->play_instrument = false;
        definition->spell_use.reset();
        definition->assembled_belt = itype_id();
        definition->transform_use.reset();
        definition->delayed_transform_use.reset();
        definition->native_use_actions.clear();
        definition->learned_spells.clear();
        definition->martial_arts_manual = false;
        definition->use_handler.clear();
        definition->use_action_id.clear();
        definition->use_ammo_scale.reset();
        definition->use_label = {};
        definition->use_description.reset();
        return *this;
    }

    item_definition_handle &on_use( const std::string &handler,
                                    const sol::optional<sol::object> &label,
                                    const sol::optional<sol::object> &description,
                                    const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "item" );
        if( handler.empty() ) {
            throw std::runtime_error( "item use handler id cannot be empty" );
        }
        authored_text parsed_label = label ?
                                     read_singular_text( *label, handler, "item use label" ) :
                                     authored_text{ handler, std::nullopt };
        std::optional<authored_text> parsed_description;
        if( description ) {
            parsed_description = read_singular_text( *description, "", "item use description" );
        }
        std::string action_id;
        std::optional<int> ammo_scale;
        if( options ) {
            if( const auto id = options->get<sol::optional<std::string>>( "id" ) ) {
                if( id->empty() || id->size() > 128 ||
                    id->find_first_not_of( "abcdefghijklmnopqrstuvwxyz0123456789_:" ) != std::string::npos ) {
                    throw std::invalid_argument( "invalid Lua item use action id" );
                }
                action_id = *id;
            }
            ammo_scale = read_nonnegative_item_int( *options, "ammo_scale" );
        }
        definition->use_handler = handler;
        definition->use_action_id = std::move( action_id );
        definition->use_ammo_scale = ammo_scale;
        definition->use_label = std::move( parsed_label );
        definition->use_description = std::move( parsed_description );
        return *this;
    }

    item_definition_handle &on_consume( const std::string &handler_id ) {
        require_building_handle( token, *definition, "item" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "item consumption handler id cannot be empty" );
        }
        definition->consume_handler = handler_id;
        return *this;
    }

    item_definition_handle &clear_tick_actions() {
        require_building_handle( token, *definition, "item" );
        definition->clear_tick_actions = true;
        definition->tick_handler.clear();
        definition->native_tick_actions.clear();
        definition->tick_transform.reset();
        definition->tick_sound.reset();
        definition->tick_music.reset();
        return *this;
    }

    item_definition_handle &native_on_tick( const std::string &action ) {
        require_building_handle( token, *definition, "item" );
        if( !Item_factory::has_parameterless_iuse( action ) ) {
            throw std::invalid_argument( "unknown native item tick action '" + action + "'" );
        }
        definition->native_tick_actions.insert( action );
        return *this;
    }

    item_definition_handle &native_on_expiry( const std::string &action ) {
        require_building_handle( token, *definition, "item" );
        if( !Item_factory::has_parameterless_iuse( action ) ) {
            throw std::invalid_argument( "unknown native item expiry action '" + action + "'" );
        }
        definition->expiry_action.emplace<std::string>( action );
        return *this;
    }

    item_definition_handle &transform_on_tick( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_transform_action action = read_item_transform_action( options );
        if( action.set_timer || action.minimum_age ) {
            throw std::invalid_argument( "item tick transformations do not offer interactive choices or delays" );
        }
        definition->tick_transform = std::move( action );
        return *this;
    }

    item_definition_handle &sound_on_tick( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::tick_sound_data data;
        sound_iuse &actor = data.actor;
        actor.sound_volume = item_option_int( options.get_or<std::int64_t>( "volume", 0 ),
                                              "tick sound volume" );
        actor.sound_type = io::string_to_enum<sounds::sound_t>(
                               options.get_or( "kind", std::string( "alarm" ) ) );
        actor.sound_id = options.get_or( "sound_id", std::string( "misc" ) );
        actor.sound_variant = options.get_or( "sound_variant", std::string( "default" ) );
        data.message = read_text_option( options, "message", {}, "item tick sound" );
        actor.sound_message = data.message.native();
        definition->tick_sound.emplace( std::move( data ) );
        return *this;
    }

    item_definition_handle &music_on_tick( const sol::table &options ) {
        require_building_handle( token, *definition, "item" );
        item_definition_data::tick_music_data data;
        musical_instrument_actor &actor = data.actor;
        actor.volume = item_option_int( options.get<std::int64_t>( "volume" ), "instrument volume" );
        actor.fun = item_option_int( options.get<std::int64_t>( "fun" ), "instrument fun" );
        actor.fun_bonus = item_option_int( options.get_or<std::int64_t>( "fun_bonus", 0 ),
                                           "instrument fun bonus" );
        actor.speed_penalty = item_option_int( options.get_or<std::int64_t>( "speed_penalty", 10 ),
                                               "instrument speed penalty" );
        const int interval = item_option_int( options.get<std::int64_t>( "description_interval_turns" ),
                                              "instrument description interval" );
        if( interval <= 0 ) {
            throw std::invalid_argument( "instrument description interval must be positive" );
        }
        actor.description_frequency = time_duration::from_turns( interval );
        const auto read_descriptions = [&options]( const char *key, auto & authored, auto & messages ) {
            if( const auto list = options.get<sol::optional<sol::table>>( key ) ) {
                const std::size_t count = require_dense_array( *list, key, 0 );
                for( std::size_t i = 1; i <= count; ++i ) {
                    authored.push_back( read_singular_text( list->raw_get<sol::object>( i ), {}, key ) );
                    messages.push_back( authored.back().native() );
                }
            }
        };
        read_descriptions( "player_descriptions", data.player_text, actor.player_descriptions );
        read_descriptions( "npc_descriptions", data.npc_text, actor.npc_descriptions );
        definition->tick_music.emplace( std::move( data ) );
        return *this;
    }

    item_definition_handle &on_tick( const std::string &handler_id ) {
        require_building_handle( token, *definition, "item" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "item tick handler id cannot be empty" );
        }
        definition->tick_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "item" );
        return definition->id;
    }
};


struct recipe_definition_handle {
    std::shared_ptr<recipe_definition_data> definition;
    std::shared_ptr<owner_token> token;

    recipe_definition_handle &duration( std::int64_t moves ) {
        require_building_handle( token, *definition, "recipe" );
        if( moves < 0 ) {
            throw std::runtime_error( "recipe duration must be nonnegative" );
        }
        definition->time_moves = moves;
        return *this;
    }

    recipe_definition_handle &result_charges( std::int64_t charges ) {
        require_building_handle( token, *definition, "recipe" );
        if( charges <= 0 || charges > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe result charges are outside the native range" );
        }
        definition->result_charges = charges;
        return *this;
    }

    recipe_definition_handle &component( const std::string &id, std::int64_t count,
                                         const sol::optional<bool> &requirement,
                                         const sol::optional<bool> &recoverable ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe component requires a non-empty id and positive count" );
        }
        definition->components.push_back( {
            { id, count, requirement.value_or( false ), recoverable.value_or( true ) }
        } );
        return *this;
    }

    recipe_definition_handle &component_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "recipe" );
        definition->components.push_back( read_recipe_component_alternatives( choices ) );
        return *this;
    }

    recipe_definition_handle &tool( const std::string &id, std::int64_t count,
                                    const sol::optional<bool> &requirement ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "recipe tool requires a non-empty id and positive instance count" );
        }
        definition->tools.push_back( { { id, -count, requirement.value_or( false ) } } );
        return *this;
    }

    recipe_definition_handle &tool_charges( const std::string &id, std::int64_t charges,
                                            const sol::optional<bool> &requirement ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || charges <= 0 || charges > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "recipe tool charges require a non-empty id and positive charge count" );
        }
        definition->tools.push_back( { { id, charges, requirement.value_or( false ) } } );
        return *this;
    }

    recipe_definition_handle &tool_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "recipe" );
        definition->tools.push_back( read_recipe_tool_alternatives( choices ) );
        return *this;
    }

    recipe_definition_handle &quality( const std::string &id, std::int64_t level,
                                       std::int64_t count ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || level <= 0 || count <= 0 ||
            level > std::numeric_limits<int>::max() ||
            count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe quality needs an id, positive level, and positive count" );
        }
        definition->qualities.push_back( { { id, level, count } } );
        return *this;
    }

    recipe_definition_handle &quality_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "recipe" );
        definition->qualities.push_back( read_quality_alternatives( choices,
                "recipe quality alternatives" ) );
        return *this;
    }

    recipe_definition_handle &learn_by_disassembly( const std::string &id, std::int64_t level ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || level < 0 || level > MAX_SKILL ) {
            throw std::runtime_error( "disassembly learning needs a skill id and a valid skill level" );
        }
        definition->disassembly_learning[id] = level;
        return *this;
    }

    recipe_definition_handle &requires_skill( const std::string &id, std::int64_t level ) {
        require_building_handle( token, *definition, "recipe" );
        definition->add_required_skill( id, level );
        return *this;
    }

    recipe_definition_handle &requires_stat( const std::string &name, std::int64_t minimum ) {
        require_building_handle( token, *definition, "recipe" );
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
            definition->required_stats.erase( stat->second );
        } else {
            definition->required_stats[stat->second] = static_cast<int>( minimum );
        }
        return *this;
    }

    recipe_definition_handle &requirement( const std::string &id,
                                           std::int64_t multiplier ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || multiplier == 0 ||
            multiplier < std::numeric_limits<int>::min() ||
            multiplier > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "recipe external requirement needs a non-empty id and non-zero native multiplier" );
        }
        auto &requirements = definition->external_requirements;
        const auto existing = std::find_if( requirements.begin(), requirements.end(),
        [&]( const auto & entry ) {
            return entry.first == id;
        } );
        if( existing == requirements.end() ) {
            requirements.emplace_back( id, multiplier );
        } else {
            existing->second = multiplier;
        }
        return *this;
    }

    recipe_definition_handle &proficiency( const std::string &id,
                                           const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "recipe" );
        definition->proficiencies.push_back( read_recipe_proficiency( id, options ) );
        return *this;
    }

    recipe_definition_handle &book( const std::string &id,
                                    const sol::optional<std::int64_t> &skill_level,
                                    const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "recipe" );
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
        definition->books[id] = std::move( book );
        return *this;
    }

    recipe_definition_handle &learn_automatically( const std::string &id, std::int64_t level ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || level < 0 || level > MAX_SKILL ) {
            throw std::runtime_error( "recipe autolearn needs a skill id and a valid level" );
        }
        definition->autolearn = true;
        definition->autolearn_skills[id] = static_cast<int>( level );
        return *this;
    }

    recipe_definition_handle &batch_discount( double max_percent, std::int64_t at_batch ) {
        require_building_handle( token, *definition, "recipe" );
        definition->batching.data = recipe_batch_discount( max_percent, at_batch );
        return *this;
    }

    recipe_definition_handle &batch_setup( std::int64_t moves,
                                           const sol::optional<std::int64_t> &max_batch ) {
        require_building_handle( token, *definition, "recipe" );
        definition->batching.data = recipe_batch_setup( moves, max_batch );
        return *this;
    }

    recipe_definition_handle &step( const sol::table &options ) {
        require_building_handle( token, *definition, "recipe" );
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
        definition->steps.push_back( std::move( step ) );
        return *this;
    }

    recipe_definition_handle &camp_blueprint( const sol::table &options ) {
        require_building_handle( token, *definition, "recipe" );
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
        definition->blueprint = std::move( blueprint );
        return *this;
    }

    recipe_definition_handle &byproduct( const std::string &id, std::int64_t count ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() || count <= 0 ) {
            throw std::runtime_error( "recipe byproduct needs an item id and positive count" );
        }
        int &total = definition->byproducts[id];
        if( count > std::numeric_limits<int>::max() - total ) {
            throw std::runtime_error( "recipe byproduct count is outside the native range" );
        }
        total += static_cast<int>( count );
        return *this;
    }

    recipe_definition_handle &byproducts_from_group( const std::string &id ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() ) {
            throw std::runtime_error( "recipe byproduct group needs an id" );
        }
        definition->byproduct_group = id;
        return *this;
    }

    recipe_definition_handle &remove_result_flag( const std::string &id ) {
        require_building_handle( token, *definition, "recipe" );
        if( id.empty() ) {
            throw std::runtime_error( "recipe result flag needs an id" );
        }
        definition->removed_result_flags.insert( id );
        return *this;
    }

    recipe_definition_handle &on_complete( const std::string &handler_id ) {
        require_building_handle( token, *definition, "recipe" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "recipe completion handler id cannot be empty" );
        }
        definition->result_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "recipe" );
        return definition->id;
    }
};

struct plant_lifecycle_definition_handle {
    std::shared_ptr<plant_lifecycle_definition_data> definition;
    std::shared_ptr<owner_token> token;

    plant_lifecycle_definition_handle &on( const std::string &phase,
                                           const std::string &handler_id ) {
        require_building_handle( token, *definition, "plant lifecycle" );
        static const std::set<std::string> phases = {
            "plant", "grow", "mature", "overgrow", "harvest", "fertilize", "water"
        };
        if( phases.count( phase ) == 0 ) {
            throw std::runtime_error( "unknown plant lifecycle phase '" + phase + "'" );
        }
        if( handler_id.empty() ) {
            throw std::runtime_error( "plant lifecycle handler id cannot be empty" );
        }
        definition->handlers[phase] = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "plant lifecycle" );
        return definition->id;
    }
};

struct nested_recipe_category_definition_handle {
    std::shared_ptr<recipe_definition_data> definition;
    std::shared_ptr<owner_token> token;

    nested_recipe_category_definition_handle &recipe( const std::string &id,
            const sol::optional<bool> &optional ) {
        require_building_handle( token, *definition, "nested recipe category" );
        if( id.empty() || !definition->nested_recipes.emplace( id, optional.value_or( false ) ).second ) {
            throw std::runtime_error(
                "nested recipe category requires unique non-empty recipe ids" );
        }
        return *this;
    }

    nested_recipe_category_definition_handle &requires_skill( const std::string &id,
            std::int64_t level ) {
        require_building_handle( token, *definition, "nested recipe category" );
        definition->add_required_skill( id, level );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "nested recipe category" );
        return definition->id;
    }
};

struct requirement_definition_handle {
    std::shared_ptr<requirement_definition_data> definition;
    std::shared_ptr<owner_token> token;

    requirement_definition_handle &component( const std::string &id, std::int64_t count,
            const sol::optional<bool> &requirement ) {
        require_building_handle( token, *definition, "requirement" );
        if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "requirement component needs an id and positive count" );
        }
        definition->components.push_back( { { id, count, requirement.value_or( false ) } } );
        return *this;
    }

    requirement_definition_handle &component_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "requirement" );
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
        definition->components.push_back( std::move( group ) );
        return *this;
    }

    requirement_definition_handle &tool( const std::string &id, std::int64_t count,
                                         const sol::optional<bool> &requirement ) {
        require_building_handle( token, *definition, "requirement" );
        if( id.empty() || count <= 0 || count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "requirement tool needs an id and positive count" );
        }
        definition->tools.push_back( { { id, -count, requirement.value_or( false ) } } );
        return *this;
    }

    requirement_definition_handle &tool_charges( const std::string &id,
            std::int64_t charges, const sol::optional<bool> &requirement ) {
        require_building_handle( token, *definition, "requirement" );
        if( id.empty() || charges <= 0 || charges > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "requirement tool charges need an id and positive amount" );
        }
        definition->tools.push_back( { { id, charges, requirement.value_or( false ) } } );
        return *this;
    }

    requirement_definition_handle &tool_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "requirement" );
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
        definition->tools.push_back( std::move( group ) );
        return *this;
    }

    requirement_definition_handle &quality( const std::string &id,
                                            std::int64_t level, std::int64_t count ) {
        require_building_handle( token, *definition, "requirement" );
        if( id.empty() || level <= 0 || count <= 0 ||
            level > std::numeric_limits<int>::max() ||
            count > std::numeric_limits<int>::max() ) {
            throw std::runtime_error(
                "requirement quality needs an id, positive level, and positive count" );
        }
        definition->qualities.push_back( { { id, level, count } } );
        return *this;
    }

    requirement_definition_handle &quality_any( const sol::table &choices ) {
        require_building_handle( token, *definition, "requirement" );
        definition->qualities.push_back( read_quality_alternatives( choices,
                "requirement quality alternatives" ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "requirement" );
        return definition->id;
    }
};

struct tool_quality_definition_handle {
    std::shared_ptr<tool_quality_definition_data> definition;
    std::shared_ptr<owner_token> token;

    tool_quality_definition_handle &usage( std::int64_t level, const std::string &text ) {
        require_building_handle( token, *definition, "tool quality" );
        if( level < 0 || level > std::numeric_limits<int>::max() || text.empty() ) {
            throw std::runtime_error(
                "tool quality usage requires a non-negative native level and text" );
        }
        definition->usages.emplace_back( level, text );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "tool quality" );
        return definition->id;
    }
};

struct skill_display_definition_handle {
    std::shared_ptr<skill_display_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "skill display category" );
        return definition->id;
    }
};

struct skill_definition_handle {
    std::shared_ptr<skill_definition_data> definition;
    std::shared_ptr<owner_token> token;

    skill_definition_handle &tag( const std::string &value ) {
        require_building_handle( token, *definition, "skill" );
        if( value.empty() ) {
            throw std::runtime_error( "skill tag cannot be empty" );
        }
        definition->tags.insert( value );
        return *this;
    }

    skill_definition_handle &companion_practice( const std::string &id,
            std::int64_t weight ) {
        require_building_handle( token, *definition, "skill" );
        // An empty practice id is a deliberate legacy value: the skill
        // practices itself when no companion skill is specified.
        if( weight < std::numeric_limits<int>::min() ||
            weight > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "skill companion practice entry is outside the native range" );
        }
        definition->companion_practice[id] = weight;
        return *this;
    }

    skill_definition_handle &level_description( std::int64_t level,
            const sol::object &theory_value, const sol::optional<sol::object> &practice_value ) {
        require_building_handle( token, *definition, "skill" );
        authored_text theory = read_singular_text( theory_value, "", "skill theory description" );
        std::optional<authored_text> practice;
        if( practice_value ) {
            practice = read_singular_text( *practice_value, "", "skill practice description" );
        }
        if( level < 0 || level > MAX_SKILL || theory.empty() ) {
            throw std::runtime_error( "skill level description is invalid" );
        }
        // Parse both texts before changing either independent description map.
        definition->theory_descriptions[level] = std::move( theory );
        if( practice ) {
            definition->practice_descriptions[level] = std::move( *practice );
        }
        return *this;
    }

    skill_definition_handle &level_description_practice( std::int64_t level,
            const sol::object &practice_value ) {
        require_building_handle( token, *definition, "skill" );
        authored_text practice = read_singular_text( practice_value, "", "skill practice description" );
        if( level < 0 || level > MAX_SKILL || practice.empty() ) {
            throw std::runtime_error( "skill level description is invalid" );
        }
        definition->practice_descriptions[level] = std::move( practice );
        return *this;
    }

    skill_definition_handle &requires_all_trait( const std::string &id ) {
        require_building_handle( token, *definition, "skill" );
        if( id.empty() ) {
            throw std::runtime_error( "skill required trait id cannot be empty" );
        }
        definition->requires_all_traits.insert( id );
        return *this;
    }

    skill_definition_handle &requires_any_trait( const std::string &id ) {
        require_building_handle( token, *definition, "skill" );
        if( id.empty() ) {
            throw std::runtime_error( "skill required trait id cannot be empty" );
        }
        definition->requires_any_traits.insert( id );
        return *this;
    }

    skill_definition_handle &attack_time( std::int64_t minimum,
                                          std::int64_t base,
                                          std::int64_t reduction_per_level ) {
        require_building_handle( token, *definition, "skill" );
        if( minimum < 0 || base < minimum ||
            base > std::numeric_limits<int>::max() ||
            reduction_per_level < 0 || reduction_per_level > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "skill attack timing is outside the native range" );
        }
        definition->attack_min_time = minimum;
        definition->attack_base_time = base;
        definition->attack_reduction_per_level = reduction_per_level;
        return *this;
    }

    skill_definition_handle &companion_rank_factors( std::int64_t combat,
            std::int64_t survival, std::int64_t industry ) {
        require_building_handle( token, *definition, "skill" );
        const auto in_range = []( const std::int64_t value ) {
            return value >= std::numeric_limits<int>::min() &&
                   value <= std::numeric_limits<int>::max();
        };
        if( !in_range( combat ) || !in_range( survival ) || !in_range( industry ) ) {
            throw std::runtime_error( "skill companion rank factor is outside the native range" );
        }
        definition->companion_combat_rank_factor = combat;
        definition->companion_survival_rank_factor = survival;
        definition->companion_industry_rank_factor = industry;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "skill" );
        return definition->id;
    }
};

struct vitamin_definition_handle {
    std::shared_ptr<vitamin_definition_data> definition;
    std::shared_ptr<owner_token> token;

    vitamin_definition_handle &weight_micrograms( std::int64_t value ) {
        require_building_handle( token, *definition, "vitamin" );
        if( value <= 0 || value > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "vitamin unit weight is outside the native range" );
        }
        definition->weight_micrograms = value;
        return *this;
    }

    vitamin_definition_handle &deficiency_range( std::int64_t start,
            std::int64_t end ) {
        require_building_handle( token, *definition, "vitamin" );
        if( start < std::numeric_limits<int>::min() || start > std::numeric_limits<int>::max() ||
            end < std::numeric_limits<int>::min() || end > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "vitamin deficiency range is outside the native range" );
        }
        definition->disease.emplace_back( start, end );
        return *this;
    }

    vitamin_definition_handle &excess_range( std::int64_t start, std::int64_t end ) {
        require_building_handle( token, *definition, "vitamin" );
        if( start < std::numeric_limits<int>::min() || start > std::numeric_limits<int>::max() ||
            end < std::numeric_limits<int>::min() || end > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "vitamin excess range is outside the native range" );
        }
        definition->disease_excess.emplace_back( start, end );
        return *this;
    }

    vitamin_definition_handle &decays_into( const std::string &id, std::int64_t rate ) {
        require_building_handle( token, *definition, "vitamin" );
        if( id.empty() || rate < std::numeric_limits<int>::min() ||
            rate > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "vitamin decay requires an id and a signed native proportion" );
        }
        definition->decays_into.emplace_back( id, rate );
        return *this;
    }

    vitamin_definition_handle &flag( const std::string &id ) {
        require_building_handle( token, *definition, "vitamin" );
        if( id.empty() ) {
            throw std::runtime_error( "vitamin flag cannot be empty" );
        }
        definition->flags.insert( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "vitamin" );
        return definition->id;
    }
};

struct json_flag_definition_handle {
    std::shared_ptr<json_flag_definition_data> definition;
    std::shared_ptr<owner_token> token;

    json_flag_definition_handle &conflicts_with( const std::string &id ) {
        require_building_handle( token, *definition, "JSON flag" );
        if( id.empty() ) {
            throw std::runtime_error( "JSON flag conflict id cannot be empty" );
        }
        definition->conflicts.insert( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "JSON flag" );
        return definition->id;
    }
};

struct math_function_definition_handle {
    std::shared_ptr<math_function_definition_data> definition;
    std::shared_ptr<owner_token> token;

    math_function_definition_handle &arguments( const std::int64_t count ) {
        require_building_handle( token, *definition, "math function" );
        definition->num_args = count;
        return *this;
    }

    math_function_definition_handle &returns( const std::string &expression ) {
        require_building_handle( token, *definition, "math function" );
        definition->expression = expression;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "math function" );
        return definition->id;
    }
};

struct material_definition_handle {
    std::shared_ptr<material_definition_data> definition;
    std::shared_ptr<owner_token> token;

    material_definition_handle &resistance( const std::string &damage_id, double value ) {
        require_building_handle( token, *definition, "material" );
        if( damage_id.empty() || !std::isfinite( value ) ) {
            throw std::runtime_error( "material resistance requires a damage id and finite value" );
        }
        definition->resistances[damage_id] = value;
        return *this;
    }

    material_definition_handle &vitamin( const std::string &vitamin_id, double value ) {
        require_building_handle( token, *definition, "material" );
        if( vitamin_id.empty() || !std::isfinite( value ) ) {
            throw std::runtime_error( "material vitamin requires an id and finite value" );
        }
        definition->vitamins[vitamin_id] = value;
        return *this;
    }

    material_definition_handle &damage_adjective( const std::int64_t level,
            const sol::object &value ) {
        require_building_handle( token, *definition, "material" );
        authored_text parsed = read_singular_text( value, "", "material damage adjective" );
        if( level < 1 || level > 64 || parsed.empty() ) {
            throw std::runtime_error( "material damage adjective level is invalid" );
        }
        if( definition->damage_adjectives.size() < static_cast<std::size_t>( level ) ) {
            definition->damage_adjectives.resize( static_cast<std::size_t>( level ) );
        }
        definition->damage_adjectives[static_cast<std::size_t>( level - 1 )] = std::move( parsed );
        return *this;
    }

    material_definition_handle &burn( const std::int64_t intensity,
                                      const bool immune,
                                      const std::int64_t volume_ml_per_turn,
                                      const double fuel, const double smoke,
                                      const double burned ) {
        require_building_handle( token, *definition, "material" );
        if( intensity < 1 || intensity > 64 || volume_ml_per_turn < 0 ||
            volume_ml_per_turn > std::numeric_limits<units::volume::value_type>::max() ||
            !std::isfinite( fuel ) || !std::isfinite( smoke ) || !std::isfinite( burned ) ) {
            throw std::runtime_error( "material burn data is outside the native range" );
        }
        if( definition->burn_data.size() < static_cast<std::size_t>( intensity ) ) {
            definition->burn_data.resize( static_cast<std::size_t>( intensity ) );
        }
        definition->burn_data[static_cast<std::size_t>( intensity - 1 )] = {
            immune, volume_ml_per_turn, fuel, smoke, burned
        };
        return *this;
    }

    material_definition_handle &burn_product( const std::string &item_id,
            const double efficiency ) {
        require_building_handle( token, *definition, "material" );
        if( item_id.empty() || !std::isfinite( efficiency ) ) {
            throw std::runtime_error( "material burn product is invalid" );
        }
        definition->burn_products.emplace_back( item_id, efficiency );
        return *this;
    }

    material_definition_handle &fuel( const std::int64_t energy_kilojoules,
                                      const sol::optional<std::string> &pump_terrain,
                                      const sol::optional<bool> &perpetual ) {
        require_building_handle( token, *definition, "material" );
        if( energy_kilojoules < 0 ||
            energy_kilojoules > std::numeric_limits<std::int64_t>::max() / 1000000 ) {
            throw std::runtime_error( "material fuel energy is outside the native range" );
        }
        definition->has_fuel = true;
        definition->fuel_energy_kilojoules = energy_kilojoules;
        definition->fuel_pump_terrain = pump_terrain.value_or( "t_null" );
        definition->perpetual_fuel = perpetual.value_or( false );
        return *this;
    }

    material_definition_handle &fuel_explosion( const std::int64_t chance_hot,
            const std::int64_t chance_cold, const double factor, const bool fiery,
            const double size_factor ) {
        require_building_handle( token, *definition, "material" );
        if( chance_hot < 0 || chance_hot > std::numeric_limits<int>::max() ||
            chance_cold < 0 || chance_cold > std::numeric_limits<int>::max() ||
            !std::isfinite( factor ) || !std::isfinite( size_factor ) ) {
            throw std::runtime_error( "material fuel explosion data is outside the native range" );
        }
        definition->explosion_chance_hot = chance_hot;
        definition->explosion_chance_cold = chance_cold;
        definition->explosion_factor = factor;
        definition->fiery_explosion = fiery;
        definition->fuel_size_factor = size_factor;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "material" );
        return definition->id;
    }
};

struct damage_type_definition_handle {
    std::shared_ptr<damage_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    damage_type_definition_handle &derived( const std::string &id, const double factor ) {
        require_building_handle( token, *definition, "damage type" );
        if( id.empty() || !std::isfinite( factor ) ) {
            throw std::runtime_error( "derived damage requires an id and finite factor" );
        }
        definition->derived_from = id;
        definition->derived_factor = factor;
        return *this;
    }

    damage_type_definition_handle &immune_character_flag( const std::string &id ) {
        require_building_handle( token, *definition, "damage type" );
        if( id.empty() ) {
            throw std::runtime_error( "damage immunity flag cannot be empty" );
        }
        definition->character_immune_flags.insert( id );
        return *this;
    }

    damage_type_definition_handle &immune_monster_flag( const std::string &id ) {
        require_building_handle( token, *definition, "damage type" );
        if( id.empty() ) {
            throw std::runtime_error( "damage immunity flag cannot be empty" );
        }
        definition->monster_immune_flags.insert( id );
        return *this;
    }

    damage_type_definition_handle &on_hit( const std::string &handler_id ) {
        require_building_handle( token, *definition, "damage type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "damage on-hit handler id cannot be empty" );
        }
        definition->on_hit_handler = handler_id;
        return *this;
    }

    damage_type_definition_handle &on_damage( const std::string &handler_id ) {
        require_building_handle( token, *definition, "damage type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "damage on-damage handler id cannot be empty" );
        }
        definition->on_damage_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "damage type" );
        return definition->id;
    }
};

struct recipe_group_definition_handle {
    std::shared_ptr<recipe_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    recipe_group_definition_handle &recipe( const std::string &id,
                                            const sol::object &description_value ) {
        require_building_handle( token, *definition, "recipe group" );
        authored_text description = read_singular_text( description_value, "",
            "recipe-group entry description" );
        if( id.empty() || description.empty() ) {
            throw std::runtime_error( "recipe-group entry needs an id and description" );
        }
        definition->recipes.push_back( { id, std::move( description ), {} } );
        return *this;
    }

    recipe_group_definition_handle &terrain( const std::string &recipe_id,
            const std::string &overmap_terrain, const std::string &match_type ) {
        require_building_handle( token, *definition, "recipe group" );
        const auto found = std::find_if(
                               definition->recipes.rbegin(), definition->recipes.rend(),
        [&recipe_id]( const recipe_group_recipe_data & entry ) {
            return entry.id == recipe_id;
        } );
        if( found == definition->recipes.rend() || overmap_terrain.empty() ||
            match_type.empty() ) {
            throw std::runtime_error(
                "recipe-group terrain needs an existing recipe, terrain id, and match type" );
        }
        found->terrains.push_back( { overmap_terrain, match_type, {} } );
        return *this;
    }

    recipe_group_definition_handle &terrain_parameter( const std::string &recipe_id,
            const std::string &parameter, const sol::table &values ) {
        require_building_handle( token, *definition, "recipe group" );
        const auto found = std::find_if(
                               definition->recipes.rbegin(), definition->recipes.rend(),
        [&recipe_id]( const recipe_group_recipe_data & entry ) {
            return entry.id == recipe_id;
        } );
        if( found == definition->recipes.rend() || found->terrains.empty() || parameter.empty() ) {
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
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "recipe group" );
        return definition->id;
    }
};

struct scent_type_definition_handle {
    std::shared_ptr<scent_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    scent_type_definition_handle &receptive_species( const std::string &id ) {
        require_building_handle( token, *definition, "scent type" );
        if( id.empty() ) {
            throw std::runtime_error( "scent receptive species id cannot be empty" );
        }
        definition->receptive_species.insert( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "scent type" );
        return definition->id;
    }
};

struct butchery_requirement_definition_handle {
    std::shared_ptr<butchery_requirement_definition_data> definition;
    std::shared_ptr<owner_token> token;

    butchery_requirement_definition_handle &requirement( double speed,
            const std::string &size, const std::string &butcher,
            const std::string &requirement_id ) {
        require_building_handle( token, *definition, "butchery requirement" );
        if( !std::isfinite( speed ) || speed < 0.0 ) {
            throw std::runtime_error(
                "butchery requirement speed must be a finite non-negative number" );
        }
        if( size.empty() || butcher.empty() || requirement_id.empty() ) {
            throw std::runtime_error(
                "butchery requirement size, butcher, and requirement cannot be empty" );
        }
        definition->entries.push_back(
        butchery_requirement_definition_data::requirement_entry{
            speed, size, butcher, requirement_id
        } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "butchery requirement" );
        return definition->id;
    }
};


struct item_migration_definition_handle {
    std::shared_ptr<item_migration_definition_data> definition;
    std::shared_ptr<owner_token> token;
};

struct item_action_definition_handle {
    std::shared_ptr<item_action_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "item action" );
        return definition->id;
    }
};

struct item_group_definition_handle {
        std::shared_ptr<item_group_definition_data> definition;
        std::shared_ptr<owner_token> token;

        item_group_definition_handle &item( const std::string &id,
                                            const sol::optional<std::int64_t> &probability,
                                            const sol::optional<std::string> &variant ) {
            return add_entry( id, false, probability.value_or( 100 ),
                              variant.value_or( std::string() ) );
        }

        item_group_definition_handle &group( const std::string &id,
                                             const sol::optional<std::int64_t> &probability ) {
            return add_entry( id, true, probability.value_or( 100 ), std::string() );
        }

        item_group_definition_handle &entry( const sol::table &options ) {
            require_building_handle( token, *definition, "item group" );
            std::vector<const void *> ancestors;
            definition->entries.push_back( read_entry( options, ancestors ) );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "item group" );
            return definition->id;
        }

    private:
        static item_group_reference read_reference( const sol::table &options ) {
            const std::string item = options.get_or( "item", std::string() );
            const std::string group_id = options.get_or( "group", std::string() );
            if( item.empty() == group_id.empty() ) {
                throw std::invalid_argument( "Item-group reference requires exactly one of item or group" );
            }
            return { item.empty() ? group_id : item, item.empty() };
        }

        static std::vector<std::string> read_string_list( const sol::table &options, const char *field ) {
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

        static std::optional<std::pair<int, int>> read_modifier_range( const sol::table &options,
                const char *field, int minimum, int maximum ) {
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

        static item_group_entry_definition_data read_entry( const sol::table &options,
                std::vector<const void *> &ancestors ) {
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
                    value.children.push_back( read_entry( entries.raw_get<sol::table>( i ), ancestors ) );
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
                value.ammo = read_reference( *ammo );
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
            value.components = read_string_list( options, "components" );
            value.flags = read_string_list( options, "flags" );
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
            value.damage = read_modifier_range( options, "damage",
                                                std::numeric_limits<int>::min() / itype::damage_scale,
                                                std::numeric_limits<int>::max() / itype::damage_scale );
            value.dirt = read_modifier_range( options, "dirt",
                                              std::numeric_limits<int>::min(), std::numeric_limits<int>::max() );
            if( const sol::optional<sol::table> contents =
                    options.get<sol::optional<sol::table>>( "contents" ) ) {
                const std::size_t count = require_dense_array( *contents, "item-group contents", 0 );
                value.contents.reserve( count );
                for( std::size_t i = 1; i <= count; ++i ) {
                    value.contents.push_back( read_reference( contents->raw_get<sol::table>( i ) ) );
                }
            }
            return value;
        }

        item_group_definition_handle &add_entry( const std::string &id, const bool group,
                const std::int64_t probability, const std::string &variant ) {
            require_building_handle( token, *definition, "item group" );
            if( id.empty() ) {
                throw std::runtime_error( "item-group entry id cannot be empty" );
            }
            definition->entries.push_back( { id, group, probability, variant } );
            return *this;
        }
};

struct ammo_effect_definition_handle {
    std::shared_ptr<ammo_effect_definition_data> definition;
    std::shared_ptr<owner_token> token;

    ammo_effect_definition_handle &field_burst( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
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
        definition->field_bursts.push_back( std::move( value ) );
        return *this;
    }

    ammo_effect_definition_handle &trail( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
        ammo_field_definition_data value;
        value.field = options.get_or( "field", std::string() );
        value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
        value.intensity_max = options.get_or<std::int64_t>(
                                  "intensity_max", value.intensity_min );
        value.chance = options.get_or<std::int64_t>( "chance", 100 );
        definition->trails.push_back( std::move( value ) );
        return *this;
    }

    ammo_effect_definition_handle &on_hit( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
        ammo_character_effect_definition_data value;
        value.effect = options.get_or( "effect", std::string() );
        value.duration_turns = options.get_or<std::int64_t>( "duration_turns", 1 );
        value.intensity_min = options.get_or<std::int64_t>( "intensity", 1 );
        value.intensity_max = value.intensity_min;
        value.touch_skin = options.get_or( "touch_skin", false );
        definition->on_hit_effects.push_back( std::move( value ) );
        return *this;
    }

    ammo_effect_definition_handle &area_effect( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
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
        definition->area_effects.push_back( std::move( value ) );
        return *this;
    }

    ammo_effect_definition_handle &explosion( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
        definition->has_explosion = true;
        definition->explosion_power = options.get_or( "power", 0.0 );
        definition->explosion_distance_factor = options.get_or( "distance_factor", 0.8 );
        definition->explosion_max_noise = options.get_or<std::int64_t>(
                                              "max_noise", 90000000 );
        definition->explosion_fire = options.get_or( "fire", false );
        definition->explosion_light = options.get_or( "light", std::string() );
        return *this;
    }

    ammo_effect_definition_handle &shrapnel( const sol::table &options ) {
        require_building_handle( token, *definition, "ammo effect" );
        definition->has_shrapnel = true;
        definition->casing_mass = options.get_or<std::int64_t>( "casing_mass", 0 );
        definition->fragment_mass = options.get_or( "fragment_mass", 0.005 );
        definition->fragment_recovery = options.get_or<std::int64_t>( "recovery", 0 );
        definition->fragment_drop = options.get_or( "drop", std::string( "null" ) );
        return *this;
    }

    ammo_effect_definition_handle &flashbang() {
        require_building_handle( token, *definition, "ammo effect" );
        definition->flashbang = true;
        return *this;
    }

    ammo_effect_definition_handle &emp() {
        require_building_handle( token, *definition, "ammo effect" );
        definition->emp = true;
        return *this;
    }

    ammo_effect_definition_handle &foamcrete() {
        require_building_handle( token, *definition, "ammo effect" );
        definition->foamcrete = true;
        return *this;
    }

    ammo_effect_definition_handle &spell( const std::string &spell_id,
                                          const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "ammo effect" );
        ammo_spell_definition_data value;
        value.spell = spell_id;
        if( options ) {
            value.level = options->get_or<std::int64_t>( "level", 0 );
            value.self = options->get_or( "self", false );
        }
        definition->spells.push_back( std::move( value ) );
        return *this;
    }

    ammo_effect_definition_handle &cast_spells_on_miss( const bool enabled = true ) {
        require_building_handle( token, *definition, "ammo effect" );
        definition->cast_spells_on_miss = enabled;
        return *this;
    }

    ammo_effect_definition_handle &impact_policy( const std::string &handler_id ) {
        require_building_handle( token, *definition, "ammo effect" );
        definition->impact_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "ammo effect" );
        return definition->id;
    }
};

struct ammunition_type_definition_handle {
    std::shared_ptr<ammunition_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "ammunition type" );
        return definition->id;
    }
};

struct item_category_definition_handle {
    std::shared_ptr<item_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    item_category_definition_handle &priority_zone( const std::string &zone,
            const sol::table &flags, bool filthy ) {
        require_building_handle( token, *definition, "item category" );
        if( zone.empty() ) {
            throw std::runtime_error( "item category priority zone id cannot be empty" );
        }
        item_category_priority_definition priority;
        priority.zone = zone;
        priority.filthy = filthy;
        const std::size_t count = require_dense_array(
                                      flags, "item category priority flags", 0, 128 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string flag = flags.raw_get<std::string>( index );
            if( flag.empty() ) {
                throw std::runtime_error( "item category priority flag cannot be empty" );
            }
            priority.flags.insert( flag );
        }
        definition->priority_zones.push_back( std::move( priority ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "item category" );
        return definition->id;
    }
};

struct crafting_category_definition_handle {
    std::shared_ptr<crafting_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    crafting_category_definition_handle &subcategory( const std::string &id ) {
        require_building_handle( token, *definition, "recipe category" );
        if( id.empty() ) {
            throw std::runtime_error( "recipe subcategory id cannot be empty" );
        }
        definition->subcategories.push_back( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "recipe category" );
        return definition->id;
    }
};

struct proficiency_category_definition_handle {
    std::shared_ptr<proficiency_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "proficiency category" );
        return definition->id;
    }
};

struct proficiency_definition_handle {
    std::shared_ptr<proficiency_definition_data> definition;
    std::shared_ptr<owner_token> token;

    proficiency_definition_handle &requires( const std::string &id ) {
        require_building_handle( token, *definition, "proficiency" );
        if( id.empty() || id == definition->id ) {
            throw std::runtime_error( "proficiency prerequisite must be another non-empty id" );
        }
        definition->required.insert( id );
        return *this;
    }

    proficiency_definition_handle &bonus( const std::string &category,
                                          const std::string &attribute, double value ) {
        require_building_handle( token, *definition, "proficiency" );
        if( category.empty() || attribute.empty() || !std::isfinite( value ) ) {
            throw std::runtime_error( "proficiency bonus requires a category, attribute, and finite value" );
        }
        definition->bonuses.push_back( { category, attribute, value } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "proficiency" );
        return definition->id;
    }
};

struct weapon_category_definition_handle {
    std::shared_ptr<weapon_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    weapon_category_definition_handle &proficiency( const std::string &id ) {
        require_building_handle( token, *definition, "weapon category" );
        if( id.empty() ) {
            throw std::runtime_error( "weapon category proficiency id cannot be empty" );
        }
        definition->proficiencies.push_back( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "weapon category" );
        return definition->id;
    }
};


} // namespace cata::lua_platform::items_detail

namespace cata::lua_platform
{

items_content_transaction::items_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{}

items_content_transaction::~items_content_transaction() = default;

void items_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    detail::install_content_text( content );
    ccb.new_usertype<tool_quality_definition_handle>(
        "ToolQualityDefinition", sol::no_constructor,
        "id", sol::property( &tool_quality_definition_handle::id ),
        "usage", &tool_quality_definition_handle::usage );
    ccb.new_usertype<skill_display_definition_handle>(
        "SkillDisplayDefinition", sol::no_constructor,
        "id", sol::property( &skill_display_definition_handle::id ) );
    ccb.new_usertype<skill_definition_handle>(
        "SkillDefinition", sol::no_constructor,
        "id", sol::property( &skill_definition_handle::id ),
        "tag", &skill_definition_handle::tag,
        "companion_practice", &skill_definition_handle::companion_practice,
        "level_description", &skill_definition_handle::level_description,
        "level_description_practice", &skill_definition_handle::level_description_practice,
        "requires_all_trait", &skill_definition_handle::requires_all_trait,
        "requires_any_trait", &skill_definition_handle::requires_any_trait,
        "attack_time", &skill_definition_handle::attack_time,
        "companion_rank_factors", &skill_definition_handle::companion_rank_factors );
    ccb.new_usertype<vitamin_definition_handle>(
        "VitaminDefinition", sol::no_constructor,
        "id", sol::property( &vitamin_definition_handle::id ),
        "weight_micrograms", &vitamin_definition_handle::weight_micrograms,
        "deficiency_range", &vitamin_definition_handle::deficiency_range,
        "excess_range", &vitamin_definition_handle::excess_range,
        "decays_into", &vitamin_definition_handle::decays_into,
        "flag", &vitamin_definition_handle::flag );
    ccb.new_usertype<json_flag_definition_handle>(
        "JsonFlagDefinition", sol::no_constructor,
        "id", sol::property( &json_flag_definition_handle::id ),
        "conflicts_with", &json_flag_definition_handle::conflicts_with );
    ccb.new_usertype<math_function_definition_handle>(
        "MathFunctionDefinition", sol::no_constructor,
        "id", sol::property( &math_function_definition_handle::id ),
        "arguments", &math_function_definition_handle::arguments,
        "returns", &math_function_definition_handle::returns );
    ccb.new_usertype<damage_type_definition_handle>(
        "DamageTypeDefinition", sol::no_constructor,
        "id", sol::property( &damage_type_definition_handle::id ),
        "derived", &damage_type_definition_handle::derived,
        "immune_character_flag", &damage_type_definition_handle::immune_character_flag,
        "immune_monster_flag", &damage_type_definition_handle::immune_monster_flag,
        "on_hit", &damage_type_definition_handle::on_hit,
        "on_damage", &damage_type_definition_handle::on_damage );
    ccb.new_usertype<material_definition_handle>(
        "MaterialDefinition", sol::no_constructor,
        "id", sol::property( &material_definition_handle::id ),
        "resistance", &material_definition_handle::resistance,
        "vitamin", &material_definition_handle::vitamin,
        "damage_adjective", &material_definition_handle::damage_adjective,
        "burn", &material_definition_handle::burn,
        "burn_product", &material_definition_handle::burn_product,
        "fuel", &material_definition_handle::fuel,
        "fuel_explosion", &material_definition_handle::fuel_explosion );
    ccb.new_usertype<ammunition_type_definition_handle>(
        "AmmunitionTypeDefinition", sol::no_constructor,
        "id", sol::property( &ammunition_type_definition_handle::id ) );
    ccb.new_usertype<item_category_definition_handle>(
        "ItemCategoryDefinition", sol::no_constructor,
        "id", sol::property( &item_category_definition_handle::id ),
        "priority_zone", &item_category_definition_handle::priority_zone );
    ccb.new_usertype<crafting_category_definition_handle>(
        "RecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &crafting_category_definition_handle::id ),
        "subcategory", &crafting_category_definition_handle::subcategory );
    ccb.new_usertype<proficiency_category_definition_handle>(
        "ProficiencyCategoryDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_category_definition_handle::id ) );
    ccb.new_usertype<proficiency_definition_handle>(
        "ProficiencyDefinition", sol::no_constructor,
        "id", sol::property( &proficiency_definition_handle::id ),
        "requires", &proficiency_definition_handle::requires,
        "bonus", &proficiency_definition_handle::bonus );
    ccb.new_usertype<weapon_category_definition_handle>(
        "WeaponCategoryDefinition", sol::no_constructor,
        "id", sol::property( &weapon_category_definition_handle::id ),
        "proficiency", &weapon_category_definition_handle::proficiency );
    ccb.new_usertype<item_definition_handle>(
        "ItemDefinition", sol::no_constructor,
        "id", sol::property( &item_definition_handle::id ),
        "mass_grams", &item_definition_handle::mass,
        "mass_milligrams", &item_definition_handle::mass_milligrams,
        "volume_ml", &item_definition_handle::volume,
        "price_cents", &item_definition_handle::price,
        "price_postapoc_cents", &item_definition_handle::price_postapoc,
        "melee_damage", &item_definition_handle::melee,
        "clear_melee_damage", &item_definition_handle::clear_melee_damage,
        "throwing_damage", &item_definition_handle::throwing_damage,
        "throw_correction", &item_definition_handle::throw_correction,
        "adjust_measurements", &item_definition_handle::adjust_measurements,
        "adjust_melee_damage", &item_definition_handle::adjust_melee_damage,
        "magazine_ammo", &item_definition_handle::magazine_ammo,
        "magazine_capacity", &item_definition_handle::magazine_capacity,
        "material", &item_definition_handle::material,
        "replace_material", &item_definition_handle::replace_material,
        "fault", &item_definition_handle::fault,
        "fault_group", &item_definition_handle::fault_group,
        "mounted_charge", &item_definition_handle::mounted_charge,
        "clear_mounted_charge", &item_definition_handle::clear_mounted_charge,
        "quality", &item_definition_handle::quality,
        "adjust_quality", &item_definition_handle::adjust_quality,
        "flag", &item_definition_handle::flag,
        "clear_flags", &item_definition_handle::clear_flags,
        "variants", &item_definition_handle::variants,
        "conditional_names", &item_definition_handle::conditional_names,
        "ammunition", &item_definition_handle::ammunition,
        "comestible", &item_definition_handle::comestible,
        "vitamin", &item_definition_handle::vitamin,
        "book", &item_definition_handle::book,
        "tool", &item_definition_handle::tool,
        "magazine_well", &item_definition_handle::magazine_well,
        "armor", &item_definition_handle::armor,
        "armor_portion", &item_definition_handle::armor_portion,
        "container_pocket", &item_definition_handle::container_pocket,
        "magazine_pocket", &item_definition_handle::magazine_pocket,
        "file_storage_pocket", &item_definition_handle::file_storage_pocket,
        "deploy_furniture", &item_definition_handle::deploy_furniture,
        "deploy_appliance", &item_definition_handle::deploy_appliance,
        "reveal_map", &item_definition_handle::reveal_map,
        "native_use", &item_definition_handle::native_use,
        "link_cable", &item_definition_handle::link_cable,
        "deploy_monster", &item_definition_handle::deploy_monster,
        "firestarter", &item_definition_handle::firestarter,
        "place_trap", &item_definition_handle::place_trap,
        "message_on_use", &item_definition_handle::message_on_use,
        "capture_creature", &item_definition_handle::capture_creature,
        "heal", &item_definition_handle::heal,
        "cast_spell", &item_definition_handle::cast_spell,
        "cast_spell_on_expiry", &item_definition_handle::cast_spell_on_expiry,
        "play_instrument", &item_definition_handle::play_instrument,
        "assemble_ammo_belt", &item_definition_handle::assemble_ammo_belt,
        "transform_on_use", &item_definition_handle::transform_on_use,
        "transform_into", &item_definition_handle::transform_into,
        "activate_effects", &item_definition_handle::activate_effects,
        "ammo_pocket", &item_definition_handle::ammo_pocket,
        "passive_enchantment", &item_definition_handle::passive_enchantment,
        "teach_spells", &item_definition_handle::teach_spells,
        "martial_arts_manual", &item_definition_handle::martial_arts_manual,
        "clear_use_actions", &item_definition_handle::clear_use_actions,
        "on_use", &item_definition_handle::on_use,
        "clear_tick_actions", &item_definition_handle::clear_tick_actions,
        "native_on_tick", &item_definition_handle::native_on_tick,
        "native_on_expiry", &item_definition_handle::native_on_expiry,
        "transform_on_tick", &item_definition_handle::transform_on_tick,
        "sound_on_tick", &item_definition_handle::sound_on_tick,
        "music_on_tick", &item_definition_handle::music_on_tick,
        "on_tick", &item_definition_handle::on_tick,
        "on_consume", &item_definition_handle::on_consume );
    ccb.new_usertype<recipe_definition_handle>(
        "RecipeDefinition", sol::no_constructor,
        "id", sol::property( &recipe_definition_handle::id ),
        "duration_moves", &recipe_definition_handle::duration,
        "result_charges", &recipe_definition_handle::result_charges,
        "component", &recipe_definition_handle::component,
        "component_any", &recipe_definition_handle::component_any,
        "tool", &recipe_definition_handle::tool,
        "tool_charges", &recipe_definition_handle::tool_charges,
        "tool_any", &recipe_definition_handle::tool_any,
        "quality", &recipe_definition_handle::quality,
        "quality_any", &recipe_definition_handle::quality_any,
        "learn_by_disassembly", &recipe_definition_handle::learn_by_disassembly,
        "requires_skill", &recipe_definition_handle::requires_skill,
        "requires_stat", &recipe_definition_handle::requires_stat,
        "requirement", &recipe_definition_handle::requirement,
        "proficiency", &recipe_definition_handle::proficiency,
        "book", &recipe_definition_handle::book,
        "learn_automatically", &recipe_definition_handle::learn_automatically,
        "batch_discount", &recipe_definition_handle::batch_discount,
        "batch_setup", &recipe_definition_handle::batch_setup,
        "step", &recipe_definition_handle::step,
        "camp_blueprint", &recipe_definition_handle::camp_blueprint,
        "byproduct", &recipe_definition_handle::byproduct,
        "byproducts_from_group", &recipe_definition_handle::byproducts_from_group,
        "remove_result_flag", &recipe_definition_handle::remove_result_flag,
        "on_complete", &recipe_definition_handle::on_complete );
    ccb.new_usertype<plant_lifecycle_definition_handle>(
        "PlantLifecycleDefinition", sol::no_constructor,
        "id", sol::property( &plant_lifecycle_definition_handle::id ),
        "on", &plant_lifecycle_definition_handle::on );
    ccb.new_usertype<nested_recipe_category_definition_handle>(
        "NestedRecipeCategoryDefinition", sol::no_constructor,
        "id", sol::property( &nested_recipe_category_definition_handle::id ),
        "requires_skill", &nested_recipe_category_definition_handle::requires_skill,
        "recipe", &nested_recipe_category_definition_handle::recipe );
    ccb.new_usertype<requirement_definition_handle>(
        "RequirementDefinition", sol::no_constructor,
        "id", sol::property( &requirement_definition_handle::id ),
        "component", &requirement_definition_handle::component,
        "component_any", &requirement_definition_handle::component_any,
        "tool", &requirement_definition_handle::tool,
        "tool_charges", &requirement_definition_handle::tool_charges,
        "tool_any", &requirement_definition_handle::tool_any,
        "quality", &requirement_definition_handle::quality,
        "quality_any", &requirement_definition_handle::quality_any );
    ccb.new_usertype<recipe_group_definition_handle>(
        "RecipeGroupDefinition", sol::no_constructor,
        "id", sol::property( &recipe_group_definition_handle::id ),
        "recipe", &recipe_group_definition_handle::recipe,
        "terrain", &recipe_group_definition_handle::terrain,
        "terrain_parameter", &recipe_group_definition_handle::terrain_parameter );
    ccb.new_usertype<scent_type_definition_handle>(
        "ScentTypeDefinition", sol::no_constructor,
        "id", sol::property( &scent_type_definition_handle::id ),
        "receptive_species", &scent_type_definition_handle::receptive_species );
    ccb.new_usertype<butchery_requirement_definition_handle>(
        "ButcheryRequirementDefinition", sol::no_constructor,
        "id", sol::property( &butchery_requirement_definition_handle::id ),
        "requirement", &butchery_requirement_definition_handle::requirement );
    ccb.new_usertype<item_migration_definition_handle>( "ItemMigrationDefinition",
            sol::no_constructor );
    ccb.new_usertype<item_action_definition_handle>(
        "ItemActionDefinition", sol::no_constructor,
        "id", sol::property( &item_action_definition_handle::id ) );
    ccb.new_usertype<item_group_definition_handle>(
        "ItemGroupDefinition", sol::no_constructor,
        "id", sol::property( &item_group_definition_handle::id ),
        "item", &item_group_definition_handle::item,
        "group", &item_group_definition_handle::group,
        "entry", &item_group_definition_handle::entry );
    ccb.new_usertype<ammo_effect_definition_handle>(
        "AmmoEffectDefinition", sol::no_constructor,
        "id", sol::property( &ammo_effect_definition_handle::id ),
        "field_burst", &ammo_effect_definition_handle::field_burst,
        "trail", &ammo_effect_definition_handle::trail,
        "on_hit", &ammo_effect_definition_handle::on_hit,
        "area_effect", &ammo_effect_definition_handle::area_effect,
        "explosion", &ammo_effect_definition_handle::explosion,
        "shrapnel", &ammo_effect_definition_handle::shrapnel,
        "flashbang", &ammo_effect_definition_handle::flashbang,
        "emp", &ammo_effect_definition_handle::emp,
        "foamcrete", &ammo_effect_definition_handle::foamcrete,
        "spell", &ammo_effect_definition_handle::spell,
        "cast_spells_on_miss", &ammo_effect_definition_handle::cast_spells_on_miss,
        "impact_policy", &ammo_effect_definition_handle::impact_policy );
    impl *const transaction = pimpl_.get();
    content.set_function( "ToolQuality", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<tool_quality_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "tool quality name" );
        return tool_quality_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "SkillDisplay", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<skill_display_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->label = read_singular_text( options.get<sol::object>( "label" ),
                                                definition->id, "skill display label" );
        return skill_display_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Skill", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<skill_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text( options.get<sol::object>( "name" ),
                                               definition->id, "skill name" );
        definition->description = read_singular_text( options.get<sol::object>( "description" ),
            "", "skill description" );
        definition->display_category = options.get_or( "display_category", std::string( "none" ) );
        definition->sort_rank = options.get_or<std::int64_t>( "sort_rank", 1000000 );
        definition->teachable = options.get_or( "teachable", true );
        definition->obsolete = options.get_or( "obsolete", false );
        definition->consumes_focus = options.get_or( "consumes_focus", true );
        return skill_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Vitamin", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vitamin_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "vitamin name" );
        definition->type = options.get_or( "kind", std::string( "vitamin" ) );
        definition->deficiency = options.get_or( "deficiency", std::string() );
        definition->excess = options.get_or( "excess", std::string() );
        definition->minimum = options.get_or<std::int64_t>( "minimum", 0 );
        definition->maximum = options.get_or<std::int64_t>( "maximum", 0 );
        definition->rate_turns = options.get_or<std::int64_t>( "rate_turns", 1 );
        return vitamin_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "JsonFlag", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<json_flag_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->info = read_text_option( options, "info", {}, "JSON flag info" );
        definition->restriction = read_text_option( options, "restriction", {},
            "JSON flag restriction" );
        definition->name = read_text_option( options, "name", {}, "JSON flag name" );
        definition->item_prefix = read_text_option( options, "item_prefix", {},
            "JSON flag item prefix" );
        definition->item_suffix = read_text_option( options, "item_suffix", {},
            "JSON flag item suffix" );
        definition->requires_flag = options.get_or( "requires_flag", std::string() );
        definition->taste_modifier = options.get_or<std::int64_t>( "taste_modifier", 0 );
        definition->inherit = options.get_or( "inherit", true );
        definition->craft_inherit = options.get_or( "craft_inherit", false );
        return json_flag_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "MathFunction", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<math_function_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->num_args = options.get_or<std::int64_t>( "arguments", 0 );
        definition->expression = options.get_or( "expression", std::string() );
        return math_function_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "DamageType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<damage_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "damage type name" );
        definition->skill = options.get_or( "skill", std::string() );
        definition->magic_color = options.get_or( "magic_color", std::string( "black" ) );
        definition->melee_only = options.get_or( "melee_only", false );
        definition->physical = options.get_or( "physical", false );
        definition->monster_difficulty = options.get_or( "monster_difficulty", false );
        definition->no_resist = options.get_or( "no_resist", false );
        definition->edged = options.get_or( "edged", false );
        definition->environmental = options.get_or( "environmental", false );
        definition->material_required = options.get_or( "material_required", false );
        definition->bash_conversion_factor = options.get_or(
                "bash_conversion_factor", definition->physical ? 0.5 : 0.1 );
        definition->melee_crit_dmg_mult = options.get_or( "melee_crit_dmg_mult", 0.0 );
        definition->melee_crit_dmg_mult_per_skill = options.get_or(
                "melee_crit_dmg_mult_per_skill", 0.0 );
        definition->melee_crit_armor_mult = options.get_or( "melee_crit_armor_mult", 1.0 );
        definition->melee_crit_armor_penetration = options.get_or(
                "melee_crit_armor_penetration", 0.0 );
        return damage_type_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Material", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<material_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->copy_from = options.get_or( "copy_from", std::string() );
        if( !definition->copy_from.empty() ) {
            definition->damage_adjectives.clear();
        }
        const authored_text default_name{ definition->copy_from.empty() ? definition->id : "",
                                          std::nullopt };
        definition->name = read_text_option( options, "name", default_name, "material name" );
        definition->salvaged_into = options.get_or( "salvaged_into", std::string() );
        if( const sol::object rw = options["repaired_with"] ) {
            if( rw.is<sol::table>() ) {
                const std::size_t count = require_dense_array( rw.as<sol::table>(), "repaired_with", 1, 128 );
                for( std::size_t index = 1; index <= count; ++index ) {
                    definition->repaired_with.push_back( rw.as<sol::table>().raw_get<std::string>( index ) );
                }
            } else {
                definition->repaired_with.push_back( rw.as<std::string>() );
            }
        }
        definition->repaired_with_name = read_text_option( options, "repaired_with_name", {},
            "material repair display name" );
        definition->bash_damage_verb = read_text_option( options, "bash_damage_verb", {},
            "material bash damage verb" );
        definition->cut_damage_verb = read_text_option( options, "cut_damage_verb", {},
            "material cut damage verb" );
        if( ( options.get<sol::object>( "bash_damage_verb" ).get_type() != sol::type::nil &&
              definition->bash_damage_verb.empty() ) ||
            ( options.get<sol::object>( "cut_damage_verb" ).get_type() != sol::type::nil &&
              definition->cut_damage_verb.empty() ) ) {
            throw std::runtime_error( "material damage verbs cannot be empty" );
        }
        definition->chip_resistance = options.get<std::optional<std::int64_t>>( "chip_resistance" );
        definition->breathability = options.get<std::optional<std::int64_t>>( "breathability" );
        definition->repair_difficulty = options.get<std::optional<std::int64_t>>( "repair_difficulty" );
        definition->density = options.get<std::optional<double>>( "density" );
        definition->sheet_thickness = options.get<std::optional<double>>( "sheet_thickness" );
        definition->specific_heat_liquid = options.get<std::optional<double>>( "specific_heat_liquid" );
        definition->specific_heat_solid = options.get<std::optional<double>>( "specific_heat_solid" );
        definition->latent_heat = options.get<std::optional<double>>( "latent_heat" );
        definition->freezing_point = options.get<std::optional<double>>( "freezing_point" );
        definition->rotting = options.get<std::optional<bool>>( "rotting" );
        definition->soft = options.get<std::optional<bool>>( "soft" );
        definition->uncomfortable = options.get<std::optional<bool>>( "uncomfortable" );
        definition->conductive = options.get<std::optional<bool>>( "conductive" );
        if( const sol::optional<std::int64_t> wind =
                options.get<sol::optional<std::int64_t>>( "wind_resistance" ) ) {
            definition->wind_resistance = *wind;
        }
        return material_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "AmmunitionType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<ammunition_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "ammunition type name" );
        definition->default_item = options.get_or( "default_item", std::string() );
        return ammunition_type_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ItemCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<item_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->header = read_text_option( options, "header",
        { definition->id, std::nullopt }, "item category header" );
        definition->noun = read_text_option( options, "noun", definition->header,
                                             "item category noun" );
        definition->sort_rank = options.get_or<std::int64_t>( "sort_rank", 0 );
        definition->spawn_rate = options.get_or( "spawn_rate", 1.0 );
        definition->zone = options.get_or( "zone", std::string() );
        return item_category_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "RecipeCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<crafting_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->hidden = options.get_or( "hidden", false );
        definition->practice = options.get_or( "practice", false );
        definition->building = options.get_or( "building", false );
        definition->wildcard = options.get_or( "wildcard", false );
        return crafting_category_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ProficiencyCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<proficiency_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "proficiency category name" );
        definition->description = read_text_option( options, "description", {},
            "proficiency category description" );
        return proficiency_category_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Proficiency", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<proficiency_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "proficiency name" );
        definition->description = read_text_option( options, "description", {},
            "proficiency description" );
        definition->category = options.get_or( "category", std::string() );
        definition->time_to_learn_turns = options.get_or<std::int64_t>(
                                              "time_to_learn_turns", 35996400 );
        definition->time_multiplier = options.get_or( "time_multiplier", 2.0 );
        definition->skill_penalty = options.get_or( "skill_penalty", 1.0 );
        definition->weakpoint_bonus = options.get_or( "weakpoint_bonus", 0.0 );
        definition->weakpoint_penalty = options.get_or( "weakpoint_penalty", 0.0 );
        definition->can_learn = options.get_or( "can_learn", false );
        definition->ignore_focus = options.get_or( "ignore_focus", false );
        definition->teachable = options.get_or( "teachable", true );
        return proficiency_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "WeaponCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<weapon_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "weapon category name" );
        return weapon_category_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Item", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<item_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->copy_from = options.get_or( "copy_from", std::string() );
        definition->is_abstract = options.get_or( "abstract", false );
        const auto read_string = [&options]( const char *key, std::string & target,
        bool & present ) {
            if( const sol::optional<std::string> value =
                    options.get<sol::optional<std::string>>( key ) ) {
                target = *value;
                present = true;
            }
        };
        const auto read_text = [&options, &read_string]( const char *key, std::string & raw,
        bool & present, std::optional<localized_text> &translated, const bool allow_plural ) {
            const sol::object value = options[key];
            if( value.is<localized_text>() ) {
                translated = value.as<localized_text>();
                if( translated->plural && !allow_plural ) {
                    throw std::runtime_error( "item description does not accept plural text" );
                }
                raw = translated->singular;
                present = true;
            } else {
                read_string( key, raw, present );
            }
        };
        read_text( "name", definition->name, definition->has_name, definition->translated_name, true );
        read_text( "description", definition->description, definition->has_description,
                   definition->translated_description, false );
        read_string( "symbol", definition->symbol, definition->has_symbol );
        read_string( "color", definition->color, definition->has_color );
        read_string( "category", definition->category, definition->has_category );
        read_string( "looks_like", definition->looks_like, definition->has_looks_like );
        if( const auto picture = options.get<sol::optional<std::string>>( "ascii_picture" ) ) {
            definition->ascii_picture = *picture;
        }
        if( const auto category = options.get<sol::optional<std::string>>( "snippet_category" ) ) {
            definition->snippet_category = *category;
        }
        if( const auto kind = options.get<sol::optional<std::string>>( "variant_kind" ) ) {
            definition->variant_kind = io::string_to_enum<itype_variant_kind>( *kind );
        }
        if( const auto to_hit = options.get<sol::optional<std::int64_t>>( "melee_to_hit" ) ) {
            definition->melee_to_hit = *to_hit;
        }
        if( const auto profile = options.get<sol::optional<sol::table>>( "melee_accuracy" ) ) {
            if( definition->melee_to_hit ) {
                throw std::invalid_argument( "Item melee_accuracy cannot be combined with melee_to_hit" );
            }
            definition->melee_to_hit = Item_factory::melee_to_hit_from_profile(
                                           profile->get_or( "grip", std::string( "weapon" ) ),
                                           profile->get_or( "length", std::string( "hand" ) ),
                                           profile->get_or( "surface", std::string( "any" ) ),
                                           profile->get_or( "balance", std::string( "neutral" ) ) );
        }
        if( const auto size = options.get<sol::optional<std::int64_t>>( "electronic_size_kb" ) ) {
            if( *size < 0 || *size > std::numeric_limits<units::ememory::value_type>::max() ) {
                throw std::runtime_error( "item electronic storage size is outside the native range" );
            }
            definition->electronic_size_kb = *size;
        }
        const auto read_optional = [&options]( const char *key, auto & target ) {
            using value_type = typename std::decay_t<decltype( target )>::value_type;
            if( const auto value = options.get<sol::optional<value_type>>( key ) ) {
                target = *value;
            }
        };
        read_optional( "stackable", definition->stackable );
        read_optional( "stack_size", definition->stack_size );
        read_optional( "light", definition->light );
        read_optional( "max_worn", definition->max_worn );
        read_optional( "insulation", definition->insulation );
        read_optional( "expand_snippets", definition->expand_snippets );
        if( const auto phase = options.get<sol::optional<std::string>>( "phase" ) ) {
            definition->phase = io::string_to_enum<phase_id>( *phase );
        }
        if( const auto reduction = options.get<sol::optional<std::int64_t>>( "fall_damage_reduction" ) ) {
            definition->fall_damage_reduction = item_option_int( *reduction, "fall damage reduction" );
        }
        if( const auto base = options.get<sol::optional<std::string>>( "repair_like" ) ) {
            definition->repair_like = itype_id( *base );
        }
        if( const auto monster = options.get<sol::optional<std::string>>( "source_monster" ) ) {
            definition->source_monster = mtype_id( *monster );
        }
        if( const auto size = options.get<sol::optional<std::string>>( "capture_capacity" ) ) {
            if( Creature::size_map.count( *size ) == 0 ) {
                throw std::invalid_argument( "item capture capacity needs a native creature size" );
            }
            definition->capture_size = *size;
        }
        if( const auto duration = options.get<sol::optional<std::int64_t>>( "countdown_turns" ) ) {
            const int count = item_option_int( *duration, "item countdown" );
            if( count < 0 ) {
                throw std::invalid_argument( "item countdown cannot be negative" );
            }
            definition->countdown_interval = time_duration::from_turns( count );
        }
        definition->replace_qualities = options.get_or( "replace_qualities", false );
        if( const auto qualities = options.get<sol::optional<sol::table>>( "charged_qualities" ) ) {
            const std::size_t count = require_dense_array( *qualities, "charged tool qualities", 0 );
            auto &values = definition->charged_qualities.emplace();
            values.reserve( count );
            for( std::size_t i = 1; i <= count; ++i ) {
                const sol::table entry = qualities->raw_get<sol::table>( i );
                values.push_back( read_item_quality( entry.get<std::string>( "id" ),
                                                     entry.get<std::int64_t>( "level" ),
                                                     entry.get_or( "speed", 1.0 ) ) );
            }
        }
        definition->replace_pockets = options.get_or( "replace_pockets", false );
        definition->throwing_recovery_chance = read_nonnegative_item_int( options,
            "throwing_recovery_chance" );
        if( definition->throwing_recovery_chance && *definition->throwing_recovery_chance > 100 ) {
            throw std::invalid_argument( "throwing_recovery_chance must be within 0..100" );
        }
        if( const auto skills = options.get<sol::optional<sol::table>>( "minimum_skills" ) ) {
            std::map<skill_id, int> required;
            for( const auto &entry : *skills ) {
                if( entry.first.get_type() != sol::type::string || !entry.second.is<lua_Integer>() ) {
                    throw std::invalid_argument( "minimum_skills requires skill IDs and integer levels" );
                }
                required.emplace( skill_id( entry.first.as<std::string>() ),
                                  item_option_int( entry.second.as<std::int64_t>(), "minimum skill level" ) );
            }
            definition->minimum_skills = std::move( required );
        }
        if( const auto display = options.get<sol::optional<std::string>>( "display_type" ) ) {
            definition->display_type = io::string_to_enum<item_display_type>( *display );
        }
        const auto read_ids = [&options]( const char *key, auto & target ) {
            if( const auto ids = options.get<sol::optional<sol::table>>( key ) ) {
                const std::size_t count = require_dense_array( *ids, key, 0 );
                auto &values = target.emplace();
                values.reserve( count );
                for( std::size_t index = 1; index <= count; ++index ) {
                    values.push_back( ids->raw_get<std::string>( index ) );
                }
            }
        };
        read_ids( "techniques", definition->techniques );
        read_ids( "weapon_categories", definition->weapon_categories );
        read_ids( "field_emissions", definition->field_emissions );
        read_ids( "repair_materials", definition->repair_materials );
        read_ids( "remove_techniques", definition->removed_techniques );
        read_ids( "remove_qualities", definition->removed_qualities );
        if( const auto container = options.get<sol::optional<std::string>>( "default_container" ) ) {
            definition->default_container = *container;
        }
        definition->consume_handler = options.get_or(
                                          "on_consume",
                                          options.get_or( "consume_handler", std::string() ) );
        if( !definition->has_name && definition->copy_from.empty() ) {
            definition->name = definition->id;
            definition->has_name = true;
        }
        if( const sol::optional<std::int64_t> mass =
                options.get<sol::optional<std::int64_t>>( "mass_grams" ) ) {
            definition->mass_grams = *mass;
            definition->has_mass = true;
        }
        if( const auto mass = options.get<sol::optional<std::int64_t>>( "mass_milligrams" ) ) {
            if( definition->has_mass || *mass < 0 ) {
                throw std::invalid_argument( "item mass_milligrams must be non-negative and excludes mass_grams" );
            }
            definition->mass_milligrams = *mass;
            definition->has_mass = true;
        }
        if( const sol::optional<std::int64_t> volume =
                options.get<sol::optional<std::int64_t>>( "volume_ml" ) ) {
            definition->volume_ml = *volume;
            definition->has_volume = true;
        }
        if( const auto longest_side = options.get<sol::optional<std::int64_t>>( "longest_side_mm" ) ) {
            if( *longest_side < -1 ||
                *longest_side > std::numeric_limits<units::length::value_type>::max() ) {
                throw std::runtime_error( "item longest side is outside the native range" );
            }
            definition->longest_side = units::from_millimeter(
                                           static_cast<units::length::value_type>( *longest_side ) );
        }
        if( const sol::optional<std::int64_t> price =
                options.get<sol::optional<std::int64_t>>( "price_cents" ) ) {
            definition->price_cents = *price;
            definition->has_price = true;
        }
        if( const sol::optional<std::int64_t> price_postapoc =
                options.get<sol::optional<std::int64_t>>( "price_postapoc_cents" ) ) {
            definition->price_postapoc_cents = *price_postapoc;
            definition->has_price_postapoc = true;
        }
        if( const sol::optional<std::int64_t> magazine_capacity =
                options.get<sol::optional<std::int64_t>>( "magazine_capacity" ) ) {
            if( *magazine_capacity <= 0 ||
                *magazine_capacity > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "item magazine capacity is outside the native range" );
            }
            definition->magazine_capacity = *magazine_capacity;
            definition->has_magazine_capacity = true;
        }
        return item_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ItemMigration", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<item_migration_definition_data>();
        const sol::object from = options["from"];
        if( from.is<sol::table>() ) {
            const sol::table ids = from.as<sol::table>();
            const std::size_t count = require_dense_array( ids, "item migration source ids", 1, 4096 );
            definition->from.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                definition->from.emplace_back( ids.raw_get<std::string>( index ) );
            }
        } else {
            definition->from.emplace_back( from.as<std::string>() );
        }
        migration &native = definition->specification;
        native.replace = itype_id( options.get<std::string>( "to" ) );
        native.variant = options.get_or( "variant", std::string() );
        native.from_variant = options.get<std::optional<std::string>>( "from_variant" );
        const auto charges = options.get_or<std::int64_t>( "charges", 0 );
        if( charges < 0 || charges > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item migration charges must be a nonnegative native integer" );
        }
        native.charges = static_cast<int>( charges );
        native.sealed = options.get_or( "sealed", true );
        native.reset_item_vars = options.get_or( "reset_item_vars", false );
        if( const auto flags = options.get<std::optional<sol::table>>( "flags" ) ) {
            const std::size_t count = require_dense_array( *flags, "item migration flags", 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                native.flags.insert( flags->raw_get<std::string>( index ) );
            }
        }
        if( const auto contents = options.get<std::optional<sol::table>>( "contents" ) ) {
            const std::size_t count = require_dense_array( *contents, "item migration contents", 0, 4096 );
            native.contents.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table entry = contents->raw_get<sol::table>( index );
                const auto quantity = entry.get<std::int64_t>( "count" );
                if( quantity < 0 || quantity > std::numeric_limits<int>::max() ) {
                    throw std::runtime_error( "item migration content count must be a nonnegative native integer" );
                }
                native.contents.push_back( { itype_id( entry.get<std::string>( "id" ) ),
                                             static_cast<int>( quantity ) } );
            }
        }
        return item_migration_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "Recipe", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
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
        return recipe_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "retire_recipe", [transaction]( const std::string & id,
    const std::string & result ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<recipe_definition_data>();
        definition->id = id;
        definition->result = result;
        definition->obsolete = true;
        definition->registered = true;
        transaction->recipes.push_back( { definition_operation::upsert, std::move( definition ) } );
    } );
    content.set_function( "upsert_uncraft", [transaction]( const recipe_definition_handle & handle ) {
        if( handle.token != transaction->token || !handle.definition->uncraft ) {
            throw std::runtime_error( "upsert_uncraft requires a disassembly definition owned by this Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "recipe" );
        handle.definition->registered = true;
        transaction->recipes.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "PlantLifecycle", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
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
        return plant_lifecycle_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "NestedRecipeCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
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
        return nested_recipe_category_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Requirement", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<requirement_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", {}, "requirement name" );
        return requirement_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "merge_requirement", [transaction]( const requirement_definition_handle &
            handle,
    const sol::optional<requirement_definition_handle> &alternatives ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot merge a requirement owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "requirement" );
        if( alternatives ) {
            if( alternatives->token != transaction->token || alternatives->definition == handle.definition ) {
                throw std::runtime_error( "requirement alternatives need a separate builder from this Mod" );
            }
            require_building_handle( alternatives->token, *alternatives->definition,
                                     "requirement alternatives" );
            if( !alternatives->definition->id.empty() || !alternatives->definition->name.empty() ) {
                throw std::runtime_error( "requirement alternatives cannot have an id or a name" );
            }
            alternatives->definition->registered = true;
            handle.definition->alternatives = alternatives->definition;
        }
        handle.definition->merge = true;
        handle.definition->registered = true;
        transaction->requirements.push_back( { definition_operation::add, handle.definition } );
    } );
    content.set_function( "RecipeGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<recipe_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->building_type = options.get_or( "building_type", std::string( "NONE" ) );
        return recipe_group_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ScentType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<scent_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return scent_type_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ButcheryRequirement",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<butchery_requirement_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return butchery_requirement_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "ItemAction", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<item_action_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name",
        { definition->id, std::nullopt }, "item action name" );
        return item_action_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "ItemGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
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
        return item_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    const auto register_item_group = [transaction]( const item_group_definition_handle & handle,
    const definition_operation operation ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot register an item group definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "item group" );
        handle.definition->registered = true;
        transaction->item_groups.push_back( { operation, handle.definition } );
    };
    content.set_function( "extend_item_group",
    [register_item_group]( const item_group_definition_handle & handle ) {
        register_item_group( handle, definition_operation::extend );
    } );
    content.set_function( "upsert_item_group",
    [register_item_group]( const item_group_definition_handle & handle ) {
        register_item_group( handle, definition_operation::upsert );
    } );
    content.set_function( "AmmoEffect", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<ammo_effect_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->trigger_chance = options.get_or<std::int64_t>( "trigger_chance", 100 );
        return ammo_effect_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    auto edit_catalog = [transaction]( const std::string & id, auto & registrations,
    const char *kind ) {
        return content_detail::clone_staged_for_edit( id, registrations, transaction->token, kind );
    };
    content.set_function( "edit_tool_quality", [transaction, edit_catalog]( const std::string & id ) {
        return tool_quality_definition_handle{
            edit_catalog( id, transaction->tool_qualities, "tool_quality" ), transaction->token
        };
    } );
    content.set_function( "edit_skill_display", [transaction, edit_catalog]( const std::string & id ) {
        return skill_display_definition_handle{
            edit_catalog( id, transaction->skill_displays, "skill_display" ), transaction->token
        };
    } );
    content.set_function( "edit_skill", [transaction, edit_catalog]( const std::string & id ) {
        return skill_definition_handle{
            edit_catalog( id, transaction->skills, "skill" ), transaction->token
        };
    } );
    content.set_function( "edit_vitamin", [transaction, edit_catalog]( const std::string & id ) {
        return vitamin_definition_handle{
            edit_catalog( id, transaction->vitamins, "vitamin" ), transaction->token
        };
    } );
    content.set_function( "edit_json_flag", [transaction, edit_catalog]( const std::string & id ) {
        return json_flag_definition_handle{
            edit_catalog( id, transaction->json_flags, "json_flag" ), transaction->token
        };
    } );
    content.set_function( "upsert_json_flag", [transaction]( const json_flag_definition_handle &
    handle ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot register a JSON flag definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "JSON flag" );
        handle.definition->registered = true;
        transaction->json_flags.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "edit_math_function", [transaction, edit_catalog](
    const std::string & id ) {
        return math_function_definition_handle{
            edit_catalog( id, transaction->math_functions, "math_function" ), transaction->token
        };
    } );
    content.set_function( "edit_damage_type", [transaction, edit_catalog]( const std::string & id ) {
        return damage_type_definition_handle{
            edit_catalog( id, transaction->damage_types, "damage_type" ), transaction->token
        };
    } );
    content.set_function( "edit_material", [transaction, edit_catalog]( const std::string & id ) {
        return material_definition_handle{
            edit_catalog( id, transaction->materials, "material" ), transaction->token
        };
    } );
    content.set_function( "edit_ammunition_type", [transaction, edit_catalog](
    const std::string & id ) {
        return ammunition_type_definition_handle{
            edit_catalog( id, transaction->ammunition_types, "ammunition_type" ),
            transaction->token
        };
    } );
    content.set_function( "upsert_ammunition_type", [transaction](
    const ammunition_type_definition_handle & handle ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot register an ammunition type definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "ammunition type" );
        handle.definition->registered = true;
        transaction->ammunition_types.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "edit_item_category", [transaction, edit_catalog](
    const std::string & id ) {
        return item_category_definition_handle{
            edit_catalog( id, transaction->item_categories, "item_category" ), transaction->token
        };
    } );
    content.set_function( "edit_recipe_category", [transaction, edit_catalog](
    const std::string & id ) {
        return crafting_category_definition_handle{
            edit_catalog( id, transaction->crafting_categories, "recipe_category" ),
            transaction->token
        };
    } );
    content.set_function( "edit_proficiency_category", [transaction, edit_catalog](
    const std::string & id ) {
        return proficiency_category_definition_handle{
            edit_catalog( id, transaction->proficiency_categories, "proficiency_category" ),
            transaction->token
        };
    } );
    content.set_function( "edit_proficiency", [transaction, edit_catalog](
    const std::string & id ) {
        return proficiency_definition_handle{
            edit_catalog( id, transaction->proficiencies, "proficiency" ), transaction->token
        };
    } );
    content.set_function( "edit_weapon_category", [transaction, edit_catalog](
    const std::string & id ) {
        return weapon_category_definition_handle{
            edit_catalog( id, transaction->weapon_categories, "weapon_category" ),
            transaction->token
        };
    } );
    content.set_function( "edit_requirement", [transaction, edit_catalog](
    const std::string & id ) {
        return requirement_definition_handle{
            edit_catalog( id, transaction->requirements, "requirement" ), transaction->token
        };
    } );
    content.set_function( "edit_recipe_group", [transaction, edit_catalog](
    const std::string & id ) {
        return recipe_group_definition_handle{
            edit_catalog( id, transaction->recipe_groups, "recipe_group" ), transaction->token
        };
    } );
    content.set_function( "edit_scent_type", [transaction, edit_catalog](
    const std::string & id ) {
        return scent_type_definition_handle{
            edit_catalog( id, transaction->scent_types, "scent_type" ), transaction->token
        };
    } );
    content.set_function( "edit_item_group", [transaction, edit_catalog](
    const std::string & id ) {
        return item_group_definition_handle{
            edit_catalog( id, transaction->item_groups, "item_group" ),
            transaction->token
        };
    } );
    content.set_function( "edit_ammo_effect", [transaction, edit_catalog](
    const std::string & id ) {
        return ammo_effect_definition_handle{
            edit_catalog( id, transaction->ammo_effects, "ammo_effect" ),
            transaction->token
        };
    } );
    content.set_function( "edit_item", [transaction]( const std::string & id ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const auto found = std::find_if(
                               transaction->items.rbegin(), transaction->items.rend(),
        [&id]( const item_registration & entry ) {
            return entry.definition->id == id;
        } );
        if( found == transaction->items.rend() ) {
            throw std::runtime_error(
                "edit_item requires an item staged earlier by this Mod" );
        }
        auto definition = std::make_shared<item_definition_data>( *found->definition );
        definition->registered = false;
        return item_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "upsert_item", [transaction]( const item_definition_handle & handle ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( "cannot register an item definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "item" );
        handle.definition->registered = true;
        transaction->items.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "edit_recipe", [transaction]( const std::string & id ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const auto found = std::find_if(
                               transaction->recipes.rbegin(), transaction->recipes.rend(),
        [&id]( const recipe_registration & entry ) {
            return entry.definition->id == id;
        } );
        if( found == transaction->recipes.rend() ) {
            throw std::runtime_error(
                "edit_recipe requires a recipe staged earlier by this Mod" );
        }
        auto definition = std::make_shared<recipe_definition_data>( *found->definition );
        if( definition->nested_category ) {
            throw std::runtime_error(
                "edit_recipe cannot edit a nested category; use edit_nested_recipe_category" );
        }
        definition->registered = false;
        return recipe_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "edit_nested_recipe_category", [transaction](
    const std::string & id ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const auto found = std::find_if(
                               transaction->recipes.rbegin(), transaction->recipes.rend(),
        [&id]( const recipe_registration & entry ) {
            return entry.definition->id == id;
        } );
        if( found == transaction->recipes.rend() || !found->definition->nested_category ) {
            throw std::runtime_error(
                "edit_nested_recipe_category requires a nested category staged earlier by this Mod" );
        }
        auto definition = std::make_shared<recipe_definition_data>( *found->definition );
        definition->registered = false;
        return nested_recipe_category_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    static_cast<void>( lua );
}

requirement_data items_content_transaction::read_inline_requirement( const sol::object &value )
const
{
    if( !value.is<requirement_definition_handle>() ) {
        throw std::runtime_error( "inline requirements must use a Requirement builder" );
    }
    const auto handle = value.as<requirement_definition_handle>();
    if( handle.token != pimpl_->token ) {
        throw std::runtime_error( "inline requirements must come from the same Mod" );
    }
    require_building_handle( handle.token, *handle.definition, "inline requirement" );
    if( !handle.definition->id.empty() || !handle.definition->name.empty() ) {
        throw std::runtime_error( "inline requirements cannot have an id or a name" );
    }
    return native_requirement_groups( *handle.definition );
}

bool items_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    const definition_operation operation = static_cast<definition_operation>( raw_operation );
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const void *const mt = lua_object_metatable_key( value );
    if( mt != nullptr ) {
        const auto cached = pimpl_->mt_dispatch.find( mt );
        if( cached != pimpl_->mt_dispatch.end() && cached->second( value, operation ) ) {
            return true;
        }
    }
    const auto apply_catalog = []( impl * self, const auto & handle, auto & registrations,
    const definition_operation op, const char *kind ) {
        content_detail::register_catalog_handle( handle, registrations, self->token, op, kind );
    };
    const auto try_catalog = [&]( const auto & tag, auto & registrations,
    const char *kind, const bool add_only = false ) -> bool {
        using handle_type = std::decay_t<decltype( tag )>;
        if( !value.is<handle_type>() )
        {
            return false;
        }
        impl *const self = pimpl_.get();
        auto dispatch = [self, apply_catalog, &registrations, kind, add_only](
            const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<handle_type>() )
        {
            return false;
        }
        if( add_only && op != definition_operation::add )
        {
            throw std::runtime_error( "plant lifecycle definitions can only be added" );
            }
            apply_catalog( self, v.as<handle_type>(), registrations, op, kind );
            return true;
        };
        if( mt != nullptr )
        {
            self->mt_dispatch[mt] = dispatch;
        }
        dispatch( value, operation );
        return true;
    };
    if( try_catalog( item_group_definition_handle{}, pimpl_->item_groups, "item group" ) ||
        try_catalog( recipe_definition_handle{}, pimpl_->recipes, "recipe" ) ||
        try_catalog( item_definition_handle{}, pimpl_->items, "item" ) ||
        try_catalog( json_flag_definition_handle{}, pimpl_->json_flags, "JSON flag" ) ) {
        return true;
    }
    if( value.is<item_migration_definition_handle>() ) {
        impl *const self = pimpl_.get();
        auto dispatch = [self]( const sol::object & v, const definition_operation op ) -> bool {
            if( !v.is<item_migration_definition_handle>() )
        {
            return false;
        }
        const auto handle = v.as<item_migration_definition_handle>();
        if( handle.token != self->token || op != definition_operation::add )
        {
            throw std::runtime_error( "item migrations must be added by their owning Mod" );
            }
            require_building_handle( handle.token, *handle.definition, "item migration" );
            handle.definition->registered = true;
            self->item_migrations.push_back( handle.definition );
            return true;
        };
        if( mt != nullptr ) {
            self->mt_dispatch[mt] = dispatch;
        }
        dispatch( value, operation );
        return true;
    }
    return try_catalog( requirement_definition_handle{}, pimpl_->requirements, "requirement" ) ||
           try_catalog( nested_recipe_category_definition_handle{}, pimpl_->recipes,
                        "nested recipe category" ) ||
           try_catalog( tool_quality_definition_handle{}, pimpl_->tool_qualities, "tool quality" ) ||
           try_catalog( skill_display_definition_handle{}, pimpl_->skill_displays,
                        "skill display category" ) ||
           try_catalog( skill_definition_handle{}, pimpl_->skills, "skill" ) ||
           try_catalog( vitamin_definition_handle{}, pimpl_->vitamins, "vitamin" ) ||
           try_catalog( math_function_definition_handle{}, pimpl_->math_functions,
                        "math function" ) ||
           try_catalog( damage_type_definition_handle{}, pimpl_->damage_types, "damage type" ) ||
           try_catalog( material_definition_handle{}, pimpl_->materials, "material" ) ||
           try_catalog( ammunition_type_definition_handle{}, pimpl_->ammunition_types,
                        "ammunition type" ) ||
           try_catalog( item_category_definition_handle{}, pimpl_->item_categories,
                        "item category" ) ||
           try_catalog( crafting_category_definition_handle{}, pimpl_->crafting_categories,
                        "recipe category" ) ||
           try_catalog( proficiency_category_definition_handle{}, pimpl_->proficiency_categories,
                        "proficiency category" ) ||
           try_catalog( proficiency_definition_handle{}, pimpl_->proficiencies, "proficiency" ) ||
           try_catalog( weapon_category_definition_handle{}, pimpl_->weapon_categories,
                        "weapon category" ) ||
           try_catalog( recipe_group_definition_handle{}, pimpl_->recipe_groups, "recipe group" ) ||
           try_catalog( scent_type_definition_handle{}, pimpl_->scent_types, "scent type" ) ||
           try_catalog( butchery_requirement_definition_handle{},
                        pimpl_->butchery_requirement_entries, "butchery requirement" ) ||
           try_catalog( item_action_definition_handle{}, pimpl_->item_actions, "item action" ) ||
           try_catalog( ammo_effect_definition_handle{}, pimpl_->ammo_effects, "ammo effect" ) ||
           try_catalog( plant_lifecycle_definition_handle{}, pimpl_->plant_lifecycles,
                        "plant lifecycle", true );
}

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct items_content_transaction::impl {};

items_content_transaction::items_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

items_content_transaction::~items_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
