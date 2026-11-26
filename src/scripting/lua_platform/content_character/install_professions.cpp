#include "lua_platform_content_character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"
#include "scripting/lua_platform/content_character/handles_a.h"
#include "scripting/lua_platform/content_character/handles_b.h"

namespace cata::lua_platform
{
void character_content_transaction::impl::install_profession( sol::table &content )
{
    content.set_function( "patch_profession", [this]( const std::string & id,
    const sol::table & options ) {
        if( token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        profession_patch patch;
        patch.target = profession_id( id );
        const auto read_name = [&options]( const char *key ) -> std::optional<authored_text> {
            const sol::object name = options.raw_get<sol::object>( key );
            if( !name.valid() || name.get_type() == sol::type::nil )
            {
                return std::nullopt;
            }
            return read_singular_text( name, {}, key );
        };
        patch.name_male = read_name( "name_male" );
        patch.name_female = read_name( "name_female" );
        if( const auto flags = options.get<sol::optional<sol::table>>( "remove_flags" ) ) {
            const std::size_t count = require_dense_array( *flags, "profession remove_flags", 0, 4096 );
            for( std::size_t i = 1; i <= count; ++i ) {
                const sol::object flag = flags->raw_get<sol::object>( i );
                if( !flag.is<std::string>() ) {
                    throw std::runtime_error( "profession remove_flags must contain strings" );
                }
                patch.remove_flags.push_back( flag.as<std::string>() );
            }
        }
        profession_patches.push_back( std::move( patch ) );
    } );
    content.set_function( "Profession", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        const authored_text common_name = read_singular_text(
                                              options.get < sol::object > ( "name" ), definition->id,
                                              "profession name" );
        definition->name_male = detail::read_singular_text_or(
                                    options.get < sol::object > ( "name_male" ), common_name,
                                    "profession male name" );
        definition->name_female = detail::read_singular_text_or(
                                      options.get < sol::object > ( "name_female" ), common_name,
                                      "profession female name" );
        const authored_text common_description = read_singular_text(
                options.get < sol::object > ( "description" ), {}, "profession description" );
        definition->description_male = detail::read_singular_text_or(
                                           options.get < sol::object > ( "description_male" ), common_description,
                                           "profession male description" );
        definition->description_female = detail::read_singular_text_or(
                                             options.get < sol::object > ( "description_female" ), common_description,
                                             "profession female description" );
        definition->points = options.get_or < std::int64_t > ( "points", 0 );
        if( const sol::optional < std::int64_t > starting_cash =
                options.get < sol::optional < std::int64_t>>( "starting_cash" ) ) {
            definition->starting_cash = *starting_cash;
        }
        definition->npc_background = options.get_or(
                                         "npc_background", definition->npc_background );
        definition->chargen_allow_npc = options.get_or( "chargen_allow_npc", true );
        definition->age_lower = options.get_or < std::int64_t > (
                                    "age_lower", profession::DEFAULT_PROF_AGE_LOWER );
        definition->age_upper = options.get_or < std::int64_t > (
                                    "age_upper", profession::DEFAULT_PROF_AGE_UPPER );
        definition->starting_vehicle = options.get_or( "vehicle", std::string() );
        definition->items_both = options.get_or( "items_both", definition->items_both );
        definition->items_male = options.get_or( "items_male", definition->items_male );
        definition->items_female = options.get_or( "items_female", definition->items_female );
        definition->no_bonus = options.get_or( "no_bonus", std::string() );
        definition->hard_requirement = options.get_or( "hard_requirement", false );
        definition->hobbies_whitelist = options.get_or( "whitelist_hobbies", true );
        definition->martial_arts_choice_amount = options.get_or < std::int64_t > (
                "starting_styles_choices_amount", 1 );
        definition->subtype = options.get_or( "subtype", std::string() );
        definition->start_handler = options.get_or(
                                        "on_start", options.get_or(
                                            "start_handler", std::string() ) );

        profession_definition_handle handle{ definition, this->token };
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) +
                                              " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };

        each_string( "requirements", "profession requirements",
        [&handle]( const std::string & value ) {
            handle.requirement( value );
        } );
        each_array_entry( "skills", "profession skills",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession skills must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.skill( item.get_or( "id", item.get_or( "name", std::string() ) ),
                          item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        each_array_entry( "addictions", "profession addictions",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession addictions must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.addiction( item.get_or( "type", std::string() ),
                              item.get_or < std::int64_t > ( "intensity", 1 ) );
        } );
        each_string( "cbms", "profession CBMs", [&handle]( const std::string & value ) {
            handle.cbm( value );
        } );
        each_string( "proficiencies", "profession proficiencies",
        [&handle]( const std::string & value ) {
            handle.proficiency( value );
        } );
        each_string( "recipes", "profession recipes", [&handle]( const std::string & value ) {
            handle.recipe( value );
        } );
        each_array_entry( "traits", "profession traits",
        [&handle]( const sol::object & value ) {
            if( value.is < std::string > () ) {
                handle.trait( value.as < std::string > (), std::string() );
                return;
            }
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession traits must contain strings or tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.trait( item.get_or( "id", item.get_or( "trait", std::string() ) ),
                          item.get_or( "variant", std::string() ) );
        } );
        each_string( "forbidden_traits", "profession forbidden traits",
        [&handle]( const std::string & value ) {
            handle.forbid_trait( value );
        } );
        each_string( "flags", "profession flags", [&handle]( const std::string & value ) {
            handle.flag( value );
        } );
        each_string( "hobbies", "profession hobbies", [&handle]( const std::string & value ) {
            handle.hobby( value );
        } );
        each_string( "starting_styles", "profession starting styles",
        [&handle]( const std::string & value ) {
            handle.martial_art( value );
        } );
        each_string( "starting_styles_choices", "profession starting style choices",
        [&handle]( const std::string & value ) {
            handle.martial_art_choice( value );
        } );
        each_array_entry( "pets", "profession pets", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession pets must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.pet( item.get_or( "id", item.get_or( "name", std::string() ) ),
                        item.get_or < std::int64_t > ( "amount", 1 ) );
        } );
        each_array_entry( "spells", "profession spells", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "profession spells must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.spell( item.get_or( "id", item.get_or( "spell", std::string() ) ),
                          item.get_or < std::int64_t > ( "level", 0 ) );
        } );
        each_string( "missions", "profession missions", [&handle]( const std::string & value ) {
            handle.mission( value );
        } );
        return handle;
    } );
}

void character_content_transaction::impl::install_profession_group( sol::table &content )
{
    content.set_function( "ProfessionGroup", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_group_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        return profession_group_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_widget( sol::table &content )
{
    content.set_function( "extend_sidebar", [this]( const std::string & id,
    const sol::table & children ) {
        if( token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        sidebar_extension extension;
        extension.target = widget_id( id );
        const std::size_t count = require_dense_array( children, "sidebar children", 1, 4096 );
        extension.children.reserve( count );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::object child = children.raw_get<sol::object>( i );
            if( !child.is<std::string>() ) {
                throw std::runtime_error( "sidebar children must contain widget IDs" );
            }
            extension.children.emplace_back( child.as<std::string>() );
        }
        sidebar_extensions.push_back( std::move( extension ) );
    } );
    content.set_function( "Widget", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < widget_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->width = options.get_or < std::int64_t > ( "width", 0 );
        definition->height = options.get_or < std::int64_t > ( "height", 1 );
        definition->symbols = options.get_or( "symbols", definition->symbols );
        definition->fill = options.get_or( "fill", definition->fill );
        definition->label = detail::read_singular_text(
                                options.get < sol::object > ( "label" ), "", "widget label" );
        definition->description = options.get_or( "description", std::string() );
        definition->style = options.get_or( "style", definition->style );
        definition->arrange = options.get_or( "arrange", definition->arrange );
        definition->body_graph = options.get_or( "body_graph", definition->body_graph );
        definition->direction = options.get_or( "direction", std::string() );
        definition->text_align = options.get_or( "text_align", definition->text_align );
        definition->label_align = options.get_or( "label_align", definition->label_align );
        if( const sol::optional < bool > pad_labels =
                options.get < sol::optional < bool>>( "pad_labels" ) ) {
            definition->pad_labels = *pad_labels;

        }
        if( const sol::optional < std::string > separator =
                options.get < sol::optional < std::string>>( "separator" ) ) {
            definition->separator = *separator;
        }
        if( const sol::optional < std::int64_t > padding =
                options.get < sol::optional < std::int64_t>>( "padding" ) ) {
            definition->padding = *padding;
        }
        definition->variable = options.get_or( "var", std::string() );
        definition->custom_handler = options.get_or(
                                         "custom_handler", std::string() );
        definition->text = options.get_or( "string", std::string() );
        widget_definition_handle handle{ definition, this->token };

        if( !options.get < sol::optional < sol::table>>( "bodyparts" ) ) {
            if( const sol::optional < std::string > bodypart =
                    options.get < sol::optional < std::string>>( "bodypart" ) ) {
                handle.bodypart( *bodypart );
            }
        }
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto each_string = [&each_array_entry]( const char *key, const char *label,
        const auto & visitor ) {
            each_array_entry( key, label, [label, &visitor]( const sol::object & value ) {
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain strings" );
                }
                visitor( value.as < std::string > () );
            } );
        };
        each_string( "bodyparts", "widget bodyparts", [&handle]( const std::string & value ) {
            handle.bodypart( value );
        } );
        each_string( "colors", "widget colors", [&handle]( const std::string & value ) {
            handle.color( value );
        } );
        each_array_entry( "breaks", "widget breaks", [&handle]( const sol::object & value ) {
            if( !value.is < lua_Integer > () ) {
                throw std::runtime_error( "widget breaks must contain integers" );
            }
            handle.break_at( value.as < std::int64_t > () );
        } );
        each_string( "widgets", "widget children", [&handle]( const std::string & value ) {
            handle.child( value );
        } );
        each_string( "flags", "widget flags", [&handle]( const std::string & value ) {
            handle.flag( value );
        } );
        each_array_entry( "clauses", "widget clauses", [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "widget clauses must contain tables" );
            }
            handle.clause( value.as < sol::table > () );
        } );
        if( const sol::optional < sol::table > default_clause =
                options.get < sol::optional < sol::table>>( "default_clause" ) ) {
            handle.default_clause( *default_clause );
        }
        if( !definition->custom_handler.empty() ) {
            handle.custom_value( definition->custom_handler );
        }
        return handle;
    } );
}

void character_content_transaction::impl::install_enchantment( sol::table &content )
{
    content.set_function( "upsert_enchantment", [this]( const enchantment_definition_handle & handle ) {
        if( handle.token != token ) {
            throw std::runtime_error( "cannot register an enchantment definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "enchantment" );
        handle.definition->registered = true;
        enchantments.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "Enchantment", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < enchantment_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_singular_text(
                               options.get < sol::object > ( "name" ), {}, "enchantment name" );
        definition->description = read_singular_text(
                                      options.get < sol::object > ( "description" ), {}, "enchantment description" );
        definition->has = options.get_or( "has", definition->has );
        definition->condition = options.get_or( "condition", definition->condition );
        definition->condition_handler = options.get_or(
                                            "condition_handler", std::string() );
        if( const sol::optional<sol::table> activation = options.get<sol::optional<sol::table>>(
                "load_character_inputs" ) ) {
            const auto &ids = read_enchantment_ids;
            definition->load_character_inputs = enchantment_character_inputs{
                ids( *activation, "effects" ), ids( *activation, "traits" ),
                ids( *activation, "worn_items" ), ids( *activation, "worn_flags" ),
                ids( *activation, "wielded_flags" ), ids( *activation, "effect_intensities" ),
                ids( *activation, "character_variables" ), ids( *activation, "global_variables" ),
                ids( *activation, "character_flags" ), ids( *activation, "proficiency_percentages" ),
                ids( *activation, "spell_levels" ), ids( *activation, "spell_school_levels" ),
                ids( *activation, "spell_school_level_sums" ),
                activation->get_or( "move_mode", false ),
                activation->get_or( "armed", false ), activation->get_or( "pain", false ),
                activation->get_or( "morale", false ), activation->get_or( "max_mana", false ),
                activation->get_or( "radiation", false ), activation->get_or( "kill_xp", false ),
                std::nullopt, {}, ids( *activation, "spell_school_counts" ), {},
                activation->get_or( "stats", false ), ids( *activation, "vitamins" ),
                activation->get_or( "physiology", false ), activation->get_or( "fine_detail_vision", false ),
                ids( *activation, "skills" ), activation->get_or( "base_stats", false ),
                activation->get_or( "climate_heat", false ), ids( *activation, "category_counts" ),
                {}, ids( *activation, "hit_points" ), ids( *activation, "max_hit_points" ),
                ids( *activation, "known_proficiencies" ), activation->get_or( "calorie_reserves", false ),
                ids( *activation, "species" ), ids( *activation, "wielded_skills" ),
                ids( *activation, "wielded_categories" ), ids( *activation, "wielded_ammunition" ),
                ids( *activation, "encumbrance" ), activation->get_or( "identity", false ),
                activation->get_or( "stat_bonuses", false ), activation->get_or( "artifact_resonance", false ), {}, {}, {},
                ids( *activation, "active_traits" ), ids( *activation, "wielded_damage" ), {},
                activation->get_or( "attack_speed", false ), ids( *activation, "character_strings" ),
                activation->get_or( "mana", false )
            };
            if( const auto defaults =
                    activation->get<sol::optional<sol::table>>( "global_variable_defaults" ) ) {
                auto &inputs = *definition->load_character_inputs;
                for( const auto &[key, raw] : *defaults ) {
                    if( key.get_type() != sol::type::string || !raw.is<double>() ||
                        !std::isfinite( raw.as<double>() ) ) {
                        throw std::runtime_error( "global_variable_defaults requires variable names and finite numbers" );
                    }
                    const std::string name = key.as<std::string>();
                    inputs.global_variable_defaults.emplace( name, raw.as<double>() );
                    if( std::find( inputs.global_variables.begin(), inputs.global_variables.end(),
                                   name ) == inputs.global_variables.end() ) {
                        inputs.global_variables.push_back( name );
                    }
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "calorie_history" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "calorie_history requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t day = query.get_or<std::int64_t>( "day", 0 );
                    const std::string kind = query.get_or( "kind", std::string( "total" ) );
                    if( day < 0 || !fits_native_int( day ) || ( kind != "total" && kind != "spent" &&
                            kind != "gained" && kind != "ingested" ) ) {
                        throw std::runtime_error( "calorie_history has an invalid day or kind" );
                    }
                    definition->load_character_inputs->calorie_history.emplace( key.as<std::string>(),
                            detail::enchantment_calorie_query{ static_cast<int>( day ), kind } );
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "nearby_characters" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "nearby_characters requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t radius = query.get_or<std::int64_t>( "radius", 1000 );
                    const std::string attitude = query.get_or( "attitude", std::string( "any" ) );
                    if( !fits_native_int( radius ) || ( attitude != "any" && attitude != "allies" &&
                                                        attitude != "not_allies" && attitude != "hostile" ) ) {
                        throw std::runtime_error( "nearby_characters has an invalid radius or attitude" );
                    }
                    definition->load_character_inputs->nearby_characters.emplace( key.as<std::string>(),
                            detail::enchantment_character_count_query{ static_cast<int>( radius ), attitude,
                                    query.get_or( "allow_hallucinations", false ) } );
                }
            }
            if( const auto queries = activation->get<sol::optional<sol::table>>( "nearby_monsters" ) ) {
                for( const auto &[key, raw] : *queries ) {
                    if( key.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                        throw std::runtime_error( "nearby_monsters requires names and query tables" );
                    }
                    const sol::table query = raw.as<sol::table>();
                    const std::int64_t radius = query.get_or<std::int64_t>( "radius", 1000 );
                    const std::string attitude = query.get_or( "attitude", std::string( "hostile" ) );
                    if( radius < 0 || !fits_native_int( radius ) ||
                        ( attitude != "hostile" && attitude != "friendly" && attitude != "both" ) ) {
                        throw std::runtime_error( "nearby_monsters has an invalid radius or attitude" );
                    }
                    definition->load_character_inputs->nearby_monsters.emplace( key.as<std::string>(),
                    detail::enchantment_monster_count_query{
                        static_cast<int>( radius ), attitude, ids( query, "species" ), ids( query, "types" )
                    } );
                }
            }
            for( const char *field : {
                     "body_part_effects", "body_part_effect_intensities", "body_part_armor"
                 } ) {
                if( const auto parts = activation->get<sol::optional<sol::table>>( field ) ) {
                    auto &requests = std::string_view( field ) == "body_part_effects" ?
                                     definition->load_character_inputs->body_part_effects :
                                     std::string_view( field ) == "body_part_effect_intensities" ?
                                     definition->load_character_inputs->body_part_effect_intensities :
                                     definition->load_character_inputs->body_part_armor;
                    for( const auto &[part, raw] : *parts ) {
                        if( part.get_type() != sol::type::string || !raw.is<sol::table>() ) {
                            throw std::runtime_error( std::string( field ) + " requires body part IDs and ID arrays" );
                        }
                        requests.emplace( part.as<std::string>(),
                                          read_enchantment_id_array( raw.as<sol::table>(), field ) );
                    }
                }
            }
            if( const auto environment = activation->get<sol::optional<sol::table>>( "environment" ) ) {
                auto &inputs = definition->load_character_inputs->environment.emplace();
                inputs.terrain_flags = ids( *environment, "terrain_flags" );
                inputs.fields = ids( *environment, "fields" );
                inputs.position_z = environment->get_or( "position_z", false );
                inputs.daylight = environment->get_or( "daylight", false );
                inputs.outside = environment->get_or( "outside", false );
                inputs.terrain = environment->get_or( "terrain", false );
                inputs.divable = environment->get_or( "divable", false );
                inputs.overmap_terrain = environment->get_or( "overmap_terrain", false );
                inputs.temperature_kelvin = environment->get_or( "temperature_kelvin", false );
                inputs.season = environment->get_or( "season", false );
                inputs.weather = environment->get_or( "weather", false );
                inputs.dimension = environment->get_or( "dimension", false );
                inputs.moon_phase = environment->get_or( "moon_phase", false );
                inputs.turns_since_midnight = environment->get_or( "turns_since_midnight", false );
                inputs.temperature_fahrenheit = environment->get_or( "temperature_fahrenheit", false );
                inputs.furniture = environment->get_or( "furniture", false );
                inputs.faction_camp = environment->get_or( "faction_camp", false );
                if( const auto nearby = environment->get<sol::optional<sol::table>>( "nearby_overmap_terrain" ) ) {
                    for( const auto &[key, value] : *nearby ) {
                        if( key.get_type() != sol::type::string || !value.is<lua_Integer>() ) {
                            throw std::runtime_error( "nearby_overmap_terrain requires terrain IDs and integer radii" );
                        }
                        const lua_Integer radius = value.as<lua_Integer>();
                        if( radius < 0 || !fits_native_int( radius ) ) {
                            throw std::runtime_error( "nearby_overmap_terrain radius is out of range" );
                        }
                        inputs.nearby_overmap_terrain.emplace( key.as<std::string>(), static_cast<int>( radius ) );
                    }
                }
            }
        }
        definition->emitter = options.get_or( "emitter", std::string() );
        definition->native_modifier_order = options.get_or( "native_modifier_order", false );
        definition->item_instance = options.get_or( "item_instance", false );
        enchantment_definition_handle handle{ definition, this->token };
        if( !definition->condition_handler.empty() ) {
            handle.active_when( definition->condition_handler );
        }
        const auto each_array_entry = [&options]( const char *key, const char *label,
        const auto & visitor ) {
            const sol::optional < sol::table > values =
                options.get < sol::optional < sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values, label, 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                visitor( values->raw_get < sol::object > ( index ) );
            }
        };
        const auto modifier_array = [&each_array_entry, &handle](
        const char *key, const char *label, const char *kind, const char *target_key ) {
            each_array_entry( key, label, [&handle, kind, target_key, label](
            const sol::object & value ) {
                if( !value.is < sol::table > () ) {
                    throw std::runtime_error( std::string( label ) + " must contain tables" );
                }
                const sol::table item = value.as < sol::table > ();
                handle.modifier( kind, item.get_or( target_key, std::string() ), item );
            } );
        };
        modifier_array( "values", "enchantment values", "value", "value" );
        modifier_array( "skills", "enchantment skills", "skill", "value" );
        modifier_array( "custom", "enchantment custom values", "custom", "value" );
        modifier_array( "encumbrance_modifier", "enchantment encumbrance modifiers",
                        "encumbrance", "part" );
        modifier_array( "max_hp_modifier", "enchantment maximum-HP modifiers",
                        "max_hp", "part" );
        modifier_array( "limb_score_modifier", "enchantment limb-score modifiers",
                        "limb_score", "score" );
        modifier_array( "melee_damage_bonus", "enchantment melee-damage modifiers",
                        "melee_damage", "type" );
        modifier_array( "incoming_damage_mod", "enchantment incoming-damage modifiers",
                        "incoming_damage", "type" );
        modifier_array( "incoming_damage_mod_post_absorbed",
                        "enchantment post-armor damage modifiers",
                        "post_armor_damage", "type" );
        each_array_entry( "ench_effects", "enchantment effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment effects must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.effect( item.get_or( "effect", std::string() ),
                           item.get_or < std::int64_t > ( "intensity", 1 ) );
        } );
        each_array_entry( "modified_bodyparts", "enchantment body-part changes",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment body-part changes must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            handle.bodypart_change( item.get_or( "gain", std::string() ),
                                    item.get_or( "lose", std::string() ) );
        } );
        each_array_entry( "mutations", "enchantment mutations",
        [&handle]( const sol::object & value ) {
            if( !value.is < std::string > () ) {
                throw std::runtime_error( "enchantment mutations must contain strings" );
            }
            handle.mutation( value.as < std::string > () );
        } );
        each_array_entry( "hit_you_effect", "enchantment hit-you effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment hit-you effects must contain tables" );
            }
            handle.hit_you( value.as < sol::table > () );
        } );
        each_array_entry( "hit_me_effect", "enchantment hit-me effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment hit-me effects must contain tables" );
            }
            handle.hit_me( value.as < sol::table > () );
        } );
        each_array_entry( "intermittent_effects", "enchantment intermittent effects",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment intermittent effects must contain tables" );
            }
            const sol::table item = value.as < sol::table > ();
            const sol::optional < sol::table > spell =
                item.get < sol::optional < sol::table>>( "spell" );
            if( !spell ) {
                throw std::runtime_error( "enchantment intermittent effect requires a spell table" );

            }
            handle.every( item.get_or < std::int64_t > ( "frequency_turns", 0 ), *spell );
        } );
        each_array_entry( "special_vision", "enchantment special vision",
        [&handle]( const sol::object & value ) {
            if( !value.is < sol::table > () ) {
                throw std::runtime_error( "enchantment special vision must contain tables" );
            }
            handle.vision( value.as < sol::table > () );
        } );
        return handle;
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
