#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void world_content_transaction::impl::install_faction_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "Faction", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<faction_data>();
        value->id = options.get_or( "id", std::string() );
        const authored_text name = read_authored_text( options, "name", { value->id, std::nullopt } );
        if( name.translated && name.translated->context ) {
            throw std::invalid_argument( "faction names use the native context-free translation" );
        }
        value->name = name.raw;
        value->description = read_authored_text( options, "description" );
        value->likes = options.get_or( "likes", 0 );
        value->respects = options.get_or( "respects", 0 );
        value->trusts = options.get_or( "trusts", 0 );
        value->known = options.get_or( "known", true );
        value->size = options.get_or( "size", 0 );
        value->power = options.get_or( "power", 0 );
        value->wealth = options.get_or( "wealth", 0 );
        value->steal_persist = read_optional<bool>( options, "steal_persist" );
        value->food_calories = options.get_or<std::int64_t>( "food_calories", 0 );
        if( const sol::optional<sol::table> vitamins =
                options.get<sol::optional<sol::table>>( "food_vitamins" ) ) {
            for( const auto &entry : *vitamins ) {
                value->food_vitamins[entry.first.as<std::string>()] =
                    entry.second.as<int>();
            }
        }
        value->consumes_food = options.get_or( "consumes_food", false );
        value->lone_wolf = options.get_or( "lone_wolf", false );
        value->limited_area = options.get_or( "limited_area", false );
        value->currency = options.get_or( "currency", std::string() );
        value->monster_faction = options.get_or( "monster_faction", std::string( "human" ) );
        if( const sol::optional<sol::table> rules =
                options.get<sol::optional<sol::table>>( "price_rules" ) ) {
            for( const sol::table &rule : read_dense_array<sol::table>(
                     *rules, "faction price rules" ) ) {
                value->price_rules.push_back( read_price_rule( rule ) );
            }
        }
        if( const sol::optional<sol::table> relations =
                options.get<sol::optional<sol::table>>( "relations" ) ) {
            for( const auto &entry : *relations ) {
                const std::string target = entry.first.as<std::string>();
                value->relations[target] = read_string_set(
                                               entry.second.as<sol::table>(), "faction relations" );
            }
        }
        if( const sol::optional<sol::table> epilogues =
                options.get<sol::optional<sol::table>>( "epilogues" ) ) {
            for( const sol::table &epilogue : read_dense_array<sol::table>(
                     *epilogues, "faction epilogues" ) ) {
                faction_epilogue_data_definition parsed;
                parsed.id = epilogue.get_or( "id", std::string() );
                parsed.power_min = read_optional<int>( epilogue, "power_min" );
                parsed.power_max = read_optional<int>( epilogue, "power_max" );
                if( const sol::optional<sol::table> dynamic =
                        epilogue.get<sol::optional<sol::table>>( "dynamic" ) ) {
                    for( const sol::table &condition : read_dense_array<sol::table>(
                             *dynamic, "faction epilogue dynamic conditions" ) ) {
                        faction_epilogue_condition_data native_condition;
                        native_condition.faction = condition.get_or(
                                                       "faction", std::string() );
                        native_condition.power_min = read_optional<int>(
                                                         condition, "power_min" );
                        native_condition.power_max = read_optional<int>(
                                                         condition, "power_max" );
                        parsed.dynamic.push_back( native_condition );
                    }
                }
                value->epilogues.push_back( std::move( parsed ) );
            }
        }
        return faction_handle{ std::move( value ), owner };
    } );
}

void world_content_transaction::impl::install_npc_class_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "NpcClass", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<npc_class_data>();
        value->id = options.get_or( "id", std::string() );
        value->name = read_authored_text(
                          options, "name", authored_text{ value->id, std::nullopt } );
        value->job_description = read_authored_text( options, "job_description" );
        value->common = options.get_or( "common", true );
        value->common_spawn_weight = options.get_or( "common_spawn_weight", 1.0 );
        value->sells_belongings = options.get_or( "sells_belongings", true );
        value->worn = options.get_or( "worn", std::string() );
        value->carry = options.get_or( "carry", std::string() );
        value->weapon = options.get_or( "weapon", std::string() );
        value->bye_message = read_optional<std::string>( options, "bye_message" );
        value->traits = options.get_or( "traits", std::string( "EMPTY_GROUP" ) );
        value->consumption_rates = options.get_or( "consumption_rates", std::string() );
        value->blacklist = options.get_or( "blacklist", std::string() );
        value->whitelist = options.get_or( "whitelist", std::string() );
        value->restock_minutes = options.get_or<std::int64_t>(
                                     "restock_minutes", 6 * 24 * 60 );
        if( const sol::optional<sol::table> work_hours =
                options.get<sol::optional<sol::table>>( "work_hours" ) ) {
            const std::vector<int> hours = read_dense_array<int>(
                                               *work_hours, "NPC class work hours" );
            if( hours.size() != 2 ) {
                throw std::invalid_argument(
                    "NPC class work_hours must contain start and end hours" );
            }
            value->work_hours = { hours[0], hours[1] };
        }
        value->strength = read_distribution_member( options, "strength" );
        value->dexterity = read_distribution_member( options, "dexterity" );
        value->intelligence = read_distribution_member( options, "intelligence" );
        value->perception = read_distribution_member( options, "perception" );
        value->aggression = read_distribution_member( options, "aggression" );
        value->bravery = read_distribution_member( options, "bravery" );
        value->collector = read_distribution_member( options, "collector" );
        value->altruism = read_distribution_member( options, "altruism" );
        const auto read_skills = []( const sol::optional<sol::table> &source,
        std::map<std::string, distribution_data> &target ) {
            if( !source ) {
                return;
            }
            for( const auto &entry : *source ) {
                target[entry.first.as<std::string>()] =
                    read_distribution_object( entry.second, 0 );
            }
        };
        read_skills( options.get<sol::optional<sol::table>>( "skills" ), value->skills );
        read_skills( options.get<sol::optional<sol::table>>( "bonus_skills" ),
                     value->bonus_skills );
        read_skills( options.get<sol::optional<sol::table>>( "mutation_rounds" ),
                     value->mutation_rounds );
        const auto read_integer_map = []( const sol::optional<sol::table> &source,
        std::map<std::string, int> &target, const char *description ) {
            if( !source ) {
                return;
            }
            if( source->size() > 8192 ) {
                throw std::invalid_argument( std::string( description ) + " is too large" );
            }
            for( const auto &entry : *source ) {
                if( entry.first.get_type() != sol::type::string ||
                    !entry.second.is<lua_Integer>() ) {
                    throw std::invalid_argument( std::string( description ) +
                                                 " must map string ids to integers" );
                }
                target[entry.first.as<std::string>()] = entry.second.as<int>();
            }
        };
        read_integer_map( options.get<sol::optional<sol::table>>( "spells" ),
                          value->spells, "NPC class spells" );
        read_integer_map( options.get<sol::optional<sol::table>>( "bionics" ),
                          value->bionics, "NPC class bionics" );
        value->proficiencies = read_string_vector(
                                   options.get<sol::optional<sol::table>>( "proficiencies" ),
                                   "NPC class proficiencies" );
        if( const sol::optional<sol::table> groups =
                options.get<sol::optional<sol::table>>( "shop_groups" ) ) {
            for( const sol::table &group : read_dense_array<sol::table>( *groups,
                "NPC class shop groups" ) ) {
                value->shop_groups.push_back( {
                    group.get_or( "id", std::string() ), group.get_or( "trust", 0 ),
                    group.get_or( "strict", false ), group.get_or( "rigid", false ),
                    read_authored_text( group, "refusal" ),
                    group.get_or( "condition_handler", std::string() )
                } );
            }
        }
        if( const sol::optional<sol::table> rules =
                options.get<sol::optional<sol::table>>( "price_rules" ) ) {
            for( const sol::table &rule : read_dense_array<sol::table>( *rules,
                "NPC class price rules" ) ) {
                value->price_rules.push_back( read_price_rule( rule ) );
            }
        }
        return npc_class_handle{ std::move( value ), owner };
    } );
}

void world_content_transaction::impl::install_npc_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "Npc", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<npc_data>();
        value->id = options.get_or( "id", std::string() );
        value->unique_name = read_authored_text( options, "unique_name" );
        value->suffix = read_authored_text( options, "suffix" );
        value->temporary_suffix = read_authored_text( options, "temporary_suffix" );
        value->gender = options.get_or( "gender", std::string( "random" ) );
        value->npc_class = options.get_or( "class", std::string() );
        value->faction = options.get_or( "faction", std::string() );
        value->attitude = options.get_or( "attitude", 0 );
        value->mission = options.get_or( "mission", std::string( "NULL" ) );
        value->chat = options.get_or( "chat", std::string( "TALK_NONE" ) );
        value->stole_item_chat = options.get_or( "stole_item_chat", std::string() );
        value->missions_offered = read_string_vector(
                                      options.get<sol::optional<sol::table>>( "missions_offered" ),
                                      "NPC offered missions" );
        if( const sol::optional<sol::table> topics =
                options.get<sol::optional<sol::table>>( "dialogue_topics" ) ) {
            for( const auto &entry : *topics ) {
                if( entry.first.get_type() != sol::type::string ||
                    entry.second.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "NPC dialogue_topics must map names to topic ids" );
                }
                value->dialogue_topics[entry.first.as<std::string>()] =
                    entry.second.as<std::string>();
            }
        }
        if( const sol::optional<sol::table> snippets =
                options.get<sol::optional<sol::table>>( "snippets" ) ) {
            for( const auto &entry : *snippets ) {
                if( entry.first.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "NPC snippets must map names to text" );
                }
                value->snippets[entry.first.as<std::string>()] =
                    detail::read_singular_text( entry.second, {}, "NPC snippet text" );
            }
        }
        value->age = read_optional<int>( options, "age" );
        value->height = read_optional<int>( options, "height" );
        value->strength = read_optional<int>( options, "strength" );
        value->dexterity = read_optional<int>( options, "dexterity" );
        value->intelligence = read_optional<int>( options, "intelligence" );
        value->perception = read_optional<int>( options, "perception" );
        if( const sol::optional<sol::table> personality =
                options.get<sol::optional<sol::table>>( "personality" ) ) {
            value->personality = std::array<int, 4> {
                personality->get_or( "aggression", 0 ),
                personality->get_or( "bravery", 0 ),
                personality->get_or( "collector", 0 ),
                personality->get_or( "altruism", 0 )
            };
        }
        value->death_eocs = read_string_vector(
                                options.get<sol::optional<sol::table>>( "death_eocs" ),
                                "NPC death EOCs" );
        value->death_handler = options.get_or( "on_death", std::string() );
        return npc_handle{ std::move( value ), owner };
    } );
}

void world_content_transaction::impl::install_overmap_terrain_api( sol::table &content ) const
{
    const std::shared_ptr<token> owner = handle_token;
    content.set_function( "OvermapTerrain", [owner]( const sol::table & options ) {
        if( owner->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto value = std::make_shared<overmap_terrain_data>();
        value->id = options.get_or( "id", std::string() );
        value->name = read_authored_text(
                          options, "name", authored_text{ value->id, std::nullopt } );
        value->symbol = options.get_or( "symbol", std::string( "?" ) );
        value->color = options.get_or( "color", std::string( "white" ) );
        value->see_cost = options.get_or( "see_cost", std::string( "none" ) );
        value->travel_cost = options.get_or( "travel_cost", std::string( "other" ) );
        value->default_map_data = options.get_or( "default_map_data", std::string( "full_omt" ) );
        value->vision_levels = options.get_or( "vision_levels", std::string( "default" ) );
        value->land_use_code = options.get_or( "land_use_code", std::string() );
        value->extras = options.get_or( "extras", std::string( "none" ) );
        value->connect_group = options.get_or( "connect_group", std::string() );
        value->entry_eoc = options.get_or( "entry_eoc", std::string() );
        value->exit_eoc = options.get_or( "exit_eoc", std::string() );
        value->entry_handler = options.get_or( "on_entry", std::string() );
        value->exit_handler = options.get_or( "on_exit", std::string() );
        value->uniform_terrain = read_optional<std::string>( options, "uniform_terrain" );
        value->looks_like = read_string_vector(
                                options.get<sol::optional<sol::table>>( "looks_like" ),
                                "overmap terrain looks_like" );
        value->post_process_generators = read_string_vector(
                                             options.get<sol::optional<sol::table>>(
                                                     "post_process_generators" ),
                                             "overmap terrain post-process generators" );
        value->monster_density = options.get_or( "monster_density", 0 );
        if( const sol::optional<sol::table> spawns =
                options.get<sol::optional<sol::table>>( "spawns" ) ) {
            overmap_terrain_data::static_spawn_data parsed;
            parsed.group = spawns->get_or( "group", std::string() );
            parsed.population = read_interval(
                                    spawns->get<sol::optional<sol::table>>( "population" ),
                                    {}, "overmap terrain spawn population" );
            parsed.chance = spawns->get_or( "chance", 0 );
            value->static_spawns = std::move( parsed );
        }
        value->flags = read_string_set(
                           options.get<sol::optional<sol::table>>( "flags" ), "overmap terrain flags" );
        return omt_handle{ std::move( value ), owner };
    } );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
