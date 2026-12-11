#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

namespace
{

void populate_item_pocket_restrictions( const sol::table &options, const pocket_type kind,
                                        pocket_data &pocket, authored_text &description )
{
    description = read_text_option( options, "description", {}, "item pocket description" );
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
}

void read_item_identity_and_display( const sol::table &options, item_definition_data &definition )
{
    definition.id = options.get_or( "id", std::string() );
    definition.copy_from = options.get_or( "copy_from", std::string() );
    definition.is_abstract = options.get_or( "abstract", false );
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
    read_text( "name", definition.name, definition.has_name, definition.translated_name, true );
    read_text( "description", definition.description, definition.has_description,
               definition.translated_description, false );
    read_string( "symbol", definition.symbol, definition.has_symbol );
    read_string( "color", definition.color, definition.has_color );
    definition.color_grading = color_grading_mask_from_lua(
                                   options["color_grading_mask"], "Item color_grading_mask" );
    read_string( "category", definition.category, definition.has_category );
    read_string( "looks_like", definition.looks_like, definition.has_looks_like );
    if( const auto picture = options.get<sol::optional<std::string>>( "ascii_picture" ) ) {
        definition.ascii_picture = *picture;
    }
    if( const auto category = options.get<sol::optional<std::string>>( "snippet_category" ) ) {
        definition.snippet_category = *category;
    }
    if( const auto kind = options.get<sol::optional<std::string>>( "variant_kind" ) ) {
        definition.variant_kind = io::string_to_enum<itype_variant_kind>( *kind );
    }
    if( const auto to_hit = options.get<sol::optional<std::int64_t>>( "melee_to_hit" ) ) {
        definition.melee_to_hit = *to_hit;
    }
    if( const auto profile = options.get<sol::optional<sol::table>>( "melee_accuracy" ) ) {
        if( definition.melee_to_hit ) {
            throw std::invalid_argument( "Item melee_accuracy cannot be combined with melee_to_hit" );
        }
        definition.melee_to_hit = Item_factory::melee_to_hit_from_profile(
                                      profile->get_or( "grip", std::string( "weapon" ) ),
                                      profile->get_or( "length", std::string( "hand" ) ),
                                      profile->get_or( "surface", std::string( "any" ) ),
                                      profile->get_or( "balance", std::string( "neutral" ) ) );
    }
    if( const auto size = options.get<sol::optional<std::int64_t>>( "electronic_size_kb" ) ) {
        if( *size < 0 || *size > std::numeric_limits<units::ememory::value_type>::max() ) {
            throw std::runtime_error( "item electronic storage size is outside the native range" );
        }
        definition.electronic_size_kb = *size;
    }
}

void read_item_optional_properties( const sol::table &options, item_definition_data &definition )
{
    const auto read_optional = [&options]( const char *key, auto & target ) {
        using value_type = typename std::decay_t<decltype( target )>::value_type;
        if( const auto value = options.get<sol::optional<value_type>>( key ) ) {
            target = *value;
        }
    };
    read_optional( "stackable", definition.stackable );
    read_optional( "stack_size", definition.stack_size );
    read_optional( "light", definition.light );
    read_optional( "max_worn", definition.max_worn );
    read_optional( "insulation", definition.insulation );
    read_optional( "expand_snippets", definition.expand_snippets );
    if( const auto phase = options.get<sol::optional<std::string>>( "phase" ) ) {
        definition.phase = io::string_to_enum<phase_id>( *phase );
    }
    if( const auto reduction = options.get<sol::optional<std::int64_t>>( "fall_damage_reduction" ) ) {
        definition.fall_damage_reduction = item_option_int( *reduction, "fall damage reduction" );
    }
    if( const auto base = options.get<sol::optional<std::string>>( "repair_like" ) ) {
        definition.repair_like = itype_id( *base );
    }
    if( const auto monster = options.get<sol::optional<std::string>>( "source_monster" ) ) {
        definition.source_monster = mtype_id( *monster );
    }
    if( const auto size = options.get<sol::optional<std::string>>( "capture_capacity" ) ) {
        if( Creature::size_map.count( *size ) == 0 ) {
            throw std::invalid_argument( "item capture capacity needs a native creature size" );
        }
        definition.capture_size = *size;
    }
    if( const auto duration = options.get<sol::optional<std::int64_t>>( "countdown_turns" ) ) {
        const int count = item_option_int( *duration, "item countdown" );
        if( count < 0 ) {
            throw std::invalid_argument( "item countdown cannot be negative" );
        }
        definition.countdown_interval = time_duration::from_turns( count );
    }
    definition.replace_qualities = options.get_or( "replace_qualities", false );
    if( const auto qualities = options.get<sol::optional<sol::table>>( "charged_qualities" ) ) {
        const std::size_t count = require_dense_array( *qualities, "charged tool qualities", 0 );
        auto &values = definition.charged_qualities.emplace();
        values.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table entry = qualities->raw_get<sol::table>( i );
            values.push_back( read_item_quality( entry.get<std::string>( "id" ),
                                                 entry.get<std::int64_t>( "level" ),
                                                 entry.get_or( "speed", 1.0 ) ) );
        }
    }
    definition.replace_pockets = options.get_or( "replace_pockets", false );
    definition.throwing_recovery_chance = read_nonnegative_item_int( options,
                                          "throwing_recovery_chance" );
    if( definition.throwing_recovery_chance && *definition.throwing_recovery_chance > 100 ) {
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
        definition.minimum_skills = std::move( required );
    }
    if( const auto display = options.get<sol::optional<std::string>>( "display_type" ) ) {
        definition.display_type = io::string_to_enum<item_display_type>( *display );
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
    read_ids( "techniques", definition.techniques );
    read_ids( "weapon_categories", definition.weapon_categories );
    read_ids( "field_emissions", definition.field_emissions );
    read_ids( "repair_materials", definition.repair_materials );
    read_ids( "remove_techniques", definition.removed_techniques );
    read_ids( "remove_qualities", definition.removed_qualities );
    if( const auto container = options.get<sol::optional<std::string>>( "default_container" ) ) {
        definition.default_container = *container;
    }
    definition.consume_handler = options.get_or(
                                     "on_consume",
                                     options.get_or( "consume_handler", std::string() ) );
}

void read_item_physical_fields( const sol::table &options, item_definition_data &definition )
{
    if( !definition.has_name && definition.copy_from.empty() ) {
        definition.name = definition.id;
        definition.has_name = true;
    }
    if( const sol::optional<std::int64_t> mass =
            options.get<sol::optional<std::int64_t>>( "mass_grams" ) ) {
        definition.mass_grams = *mass;
        definition.has_mass = true;
    }
    if( const auto mass = options.get<sol::optional<std::int64_t>>( "mass_milligrams" ) ) {
        if( definition.has_mass || *mass < 0 ) {
            throw std::invalid_argument( "item mass_milligrams must be non-negative and excludes mass_grams" );
        }
        definition.mass_milligrams = *mass;
        definition.has_mass = true;
    }
    if( const sol::optional<std::int64_t> volume =
            options.get<sol::optional<std::int64_t>>( "volume_ml" ) ) {
        definition.volume_ml = *volume;
        definition.has_volume = true;
    }
    if( const auto longest_side = options.get<sol::optional<std::int64_t>>( "longest_side_mm" ) ) {
        if( *longest_side < -1 ||
            *longest_side > std::numeric_limits<units::length::value_type>::max() ) {
            throw std::runtime_error( "item longest side is outside the native range" );
        }
        definition.longest_side = units::from_millimeter(
                                      static_cast<units::length::value_type>( *longest_side ) );
    }
    if( const sol::optional<std::int64_t> price =
            options.get<sol::optional<std::int64_t>>( "price_cents" ) ) {
        definition.price_cents = *price;
        definition.has_price = true;
    }
    if( const sol::optional<std::int64_t> price_postapoc =
            options.get<sol::optional<std::int64_t>>( "price_postapoc_cents" ) ) {
        definition.price_postapoc_cents = *price_postapoc;
        definition.has_price_postapoc = true;
    }
    if( const sol::optional<std::int64_t> magazine_capacity =
            options.get<sol::optional<std::int64_t>>( "magazine_capacity" ) ) {
        if( *magazine_capacity <= 0 ||
            *magazine_capacity > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item magazine capacity is outside the native range" );
        }
        definition.magazine_capacity = *magazine_capacity;
        definition.has_magazine_capacity = true;
    }
}

} // namespace

void item_stage_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                        const sol::table &options, const pocket_type kind )
{
    require_building_handle( token, def, "item" );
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
        if( const auto size = options.get<sol::optional<std::int64_t>>( field ) )
        {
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
    authored_text description;
    populate_item_pocket_restrictions( options, kind, pocket, description );
    def.pockets.push_back( { std::move( pocket ), description } );
}

void item_magazine_well( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options )
{
    item_stage_pocket( token, def, options, pocket_type::MAGAZINE_WELL );
}

void item_container_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options )
{
    item_stage_pocket( token, def, options, pocket_type::CONTAINER );
}

void item_magazine_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                           const sol::table &options )
{
    item_stage_pocket( token, def, options, pocket_type::MAGAZINE );
}

void item_file_storage_pocket( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const sol::table &options )
{
    item_stage_pocket( token, def, options, pocket_type::E_FILE_STORAGE );
}

std::shared_ptr<item_definition_data> build_item_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
    auto definition = std::make_shared<item_definition_data>();
    read_item_identity_and_display( options, *definition );
    read_item_optional_properties( options, *definition );
    read_item_physical_fields( options, *definition );
    return definition;
}

std::shared_ptr<item_migration_definition_data> build_item_migration_definition(
    const std::shared_ptr<owner_token> &token, const sol::table &options )
{
    require_building_tx( token );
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
    return definition;
}

void stage_item_migration(
    const std::shared_ptr<owner_token> &tx_token,
    std::vector<std::shared_ptr<item_migration_definition_data>> &migrations,
    const std::shared_ptr<item_migration_definition_data> &def,
    const std::shared_ptr<owner_token> &def_token, const definition_operation op )
{
    if( def_token != tx_token || op != definition_operation::add ) {
        throw std::runtime_error( "item migrations must be added by their owning Mod" );
    }
    require_building_handle( def_token, *def, "item migration" );
    def->registered = true;
    migrations.push_back( def );
}

std::shared_ptr<item_definition_data> clone_item_for_edit(
    const std::shared_ptr<owner_token> &token,
    const std::vector<item_registration> &items, const std::string &id )
{
    require_building_tx( token );
    const auto found = std::find_if( items.rbegin(), items.rend(),
    [&id]( const item_registration & entry ) {
        return entry.definition->id == id;
    } );
    if( found == items.rend() ) {
        throw std::runtime_error( "edit_item requires an item staged earlier by this Mod" );
    }
    auto definition = std::make_shared<item_definition_data>( *found->definition );
    definition->registered = false;
    return definition;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
