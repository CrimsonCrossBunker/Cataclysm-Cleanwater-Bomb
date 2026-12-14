#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_content_detail
{

void hash_part( std::uint64_t &state, const std::string_view value )
{
    for( const unsigned char byte : value ) {
        state ^= byte;
        state *= 1099511628211ULL;
    }
    state ^= 0xff;
    state *= 1099511628211ULL;
}

void hash_part( std::uint64_t &state, const authored_text &value )
{
    hash_part( state, value.raw );
    hash_part( state, value.translated ? "localized" : "literal" );
    if( value.translated ) {
        hash_part( state, value.translated->context ? "context" : "no_context" );
        if( value.translated->context ) {
            hash_part( state, *value.translated->context );
        }
        hash_part( state, value.translated->plural ? "plural" : "singular" );
        if( value.translated->plural ) {
            hash_part( state, *value.translated->plural );
        }
    }
}

void hash_bool( std::uint64_t &state, const bool value )
{
    hash_part( state, value ? "true" : "false" );
}


void hash_optional_string( std::uint64_t &state, const std::optional<std::string> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_part( state, *value );
    }
}

void hash_optional_authored_text( std::uint64_t &state,
                                  const std::optional<authored_text> &value )
{
    hash_part( state, value ? "present" : "absent" );
    if( value ) {
        hash_part( state, *value );
    }
}


void hash_distribution( std::uint64_t &state, const distribution_data &value )
{
    hash_number( state, static_cast<int>( value.type ) );
    hash_number( state, value.first );
    hash_number( state, value.second );
    hash_number( state, value.add );
    hash_number( state, value.terms.size() );
    for( const distribution_data &term : value.terms ) {
        hash_distribution( state, term );
    }
}

void hash_integer_distribution( std::uint64_t &state,
                                const integer_distribution_data &value )
{
    hash_number( state, static_cast<int>( value.type ) );
    hash_number( state, value.fixed );
    hash_number( state, value.bounds.minimum );
    hash_number( state, value.bounds.maximum );
    hash_number( state, value.parameter );
    hash_number( state, value.trials );
}

void hash_interval( std::uint64_t &state, const interval_data &value )
{
    hash_number( state, value.minimum );
    hash_number( state, value.maximum );
}

void hash_definition( std::uint64_t &state, const faction_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.description );
    hash_number( state, value.likes );
    hash_number( state, value.respects );
    hash_number( state, value.trusts );
    hash_bool( state, value.known );
    hash_number( state, value.size );
    hash_number( state, value.power );
    hash_number( state, value.wealth );
    hash_part( state, value.steal_persist ?
               ( *value.steal_persist ? "always" : "never" ) : "ask" );
    hash_number( state, value.food_calories );
    for( const auto &[vitamin, amount] : value.food_vitamins ) {
        hash_part( state, vitamin );
        hash_number( state, amount );
    }
    hash_bool( state, value.consumes_food );
    hash_bool( state, value.lone_wolf );
    hash_bool( state, value.limited_area );
    hash_part( state, value.currency );
    hash_part( state, value.monster_faction );
    for( const price_rule_data &rule : value.price_rules ) {
        hash_part( state, rule.item );
        hash_part( state, rule.group );
        hash_part( state, rule.category );
        hash_part( state, rule.message );
        hash_number( state, rule.markup );
        hash_number( state, rule.premium );
        hash_optional_number( state, rule.fixed_adjustment );
        hash_optional_number( state, rule.price );
        hash_part( state, rule.condition_handler );
    }
    for( const auto &[faction, flags] : value.relations ) {
        hash_part( state, faction );
        hash_strings( state, flags );
    }
    for( const faction_epilogue_data_definition &epilogue : value.epilogues ) {
        hash_part( state, epilogue.id );
        hash_optional_number( state, epilogue.power_min );
        hash_optional_number( state, epilogue.power_max );
        for( const faction_epilogue_condition_data &condition : epilogue.dynamic ) {
            hash_part( state, condition.faction );
            hash_optional_number( state, condition.power_min );
            hash_optional_number( state, condition.power_max );
        }
    }
}

void hash_definition( std::uint64_t &state, const npc_class_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.job_description );
    hash_bool( state, value.common );
    hash_number( state, value.common_spawn_weight );
    hash_bool( state, value.sells_belongings );
    hash_part( state, value.worn );
    hash_part( state, value.carry );
    hash_part( state, value.weapon );
    hash_optional_string( state, value.bye_message );
    hash_part( state, value.traits );
    hash_part( state, value.consumption_rates );
    hash_part( state, value.blacklist );
    hash_part( state, value.whitelist );
    hash_number( state, value.restock_minutes );
    hash_number( state, value.work_hours.first );
    hash_number( state, value.work_hours.second );
    hash_distribution( state, value.strength );
    hash_distribution( state, value.dexterity );
    hash_distribution( state, value.intelligence );
    hash_distribution( state, value.perception );
    hash_distribution( state, value.aggression );
    hash_distribution( state, value.bravery );
    hash_distribution( state, value.collector );
    hash_distribution( state, value.altruism );
    for( const auto &[category, rounds] : value.mutation_rounds ) {
        hash_part( state, category );
        hash_distribution( state, rounds );
    }
    for( const auto &[skill, distribution] : value.skills ) {
        hash_part( state, skill );
        hash_distribution( state, distribution );
    }
    for( const auto &[skill, distribution] : value.bonus_skills ) {
        hash_part( state, skill );
        hash_distribution( state, distribution );
    }
    for( const auto &[spell, level] : value.spells ) {
        hash_part( state, spell );
        hash_number( state, level );
    }
    for( const auto &[bionic, chance] : value.bionics ) {
        hash_part( state, bionic );
        hash_number( state, chance );
    }
    hash_strings( state, value.proficiencies );
    for( const shop_group_data &group : value.shop_groups ) {
        hash_part( state, group.id );
        hash_number( state, group.trust );
        hash_bool( state, group.strict );
        hash_bool( state, group.rigid );
        hash_part( state, group.refusal );
        hash_part( state, group.condition_handler );
    }
    for( const price_rule_data &rule : value.price_rules ) {
        hash_part( state, rule.item );
        hash_part( state, rule.group );
        hash_part( state, rule.category );
        hash_part( state, rule.message );
        hash_number( state, rule.markup );
        hash_number( state, rule.premium );
        hash_optional_number( state, rule.fixed_adjustment );
        hash_optional_number( state, rule.price );
        hash_part( state, rule.condition_handler );
    }
}

void hash_definition( std::uint64_t &state, const npc_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.unique_name );
    hash_part( state, value.suffix );
    hash_part( state, value.temporary_suffix );
    hash_part( state, value.gender );
    hash_part( state, value.npc_class );
    hash_part( state, value.faction );
    hash_number( state, value.attitude );
    hash_part( state, value.mission );
    hash_part( state, value.chat );
    hash_part( state, value.stole_item_chat );
    hash_strings( state, value.missions_offered );
    for( const auto &[topic, id] : value.dialogue_topics ) {
        hash_part( state, topic );
        hash_part( state, id );
    }
    for( const auto &[name, text] : value.snippets ) {
        hash_part( state, name );
        hash_part( state, text );
    }
    hash_optional_number( state, value.age );
    hash_optional_number( state, value.height );
    hash_optional_number( state, value.strength );
    hash_optional_number( state, value.dexterity );
    hash_optional_number( state, value.intelligence );
    hash_optional_number( state, value.perception );
    hash_part( state, value.personality ? "present" : "absent" );
    if( value.personality ) {
        for( const int component : *value.personality ) {
            hash_number( state, component );
        }
    }
    hash_part( state, value.death_handler );
}

void hash_definition( std::uint64_t &state, const overmap_terrain_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.name );
    hash_part( state, value.symbol );
    hash_part( state, value.color );
    hash_part( state, value.see_cost );
    hash_part( state, value.travel_cost );
    hash_part( state, value.default_map_data );
    hash_part( state, value.vision_levels );
    hash_part( state, value.land_use_code );
    hash_part( state, value.extras );
    hash_part( state, value.connect_group );
    hash_part( state, value.entry_handler );
    hash_part( state, value.exit_handler );
    hash_optional_string( state, value.uniform_terrain );
    hash_strings( state, value.looks_like );
    hash_strings( state, value.post_process_generators );
    hash_number( state, value.monster_density );
    hash_part( state, value.static_spawns ? "present" : "absent" );
    if( value.static_spawns ) {
        hash_part( state, value.static_spawns->group );
        hash_interval( state, value.static_spawns->population );
        hash_number( state, value.static_spawns->chance );
    }
    hash_strings( state, value.flags );
}

void hash_definition( std::uint64_t &state, const overmap_special_data &value )
{
    hash_part( state, value.id );
    hash_part( state, value.subtype );
    hash_part( state, value.condition_handler );
    hash_part( state, value.placement_handler );
    hash_part( state, value.spawns ? "present" : "absent" );
    if( value.spawns ) {
        hash_part( state, value.spawns->group );
        hash_interval( state, value.spawns->population );
        hash_interval( state, value.spawns->radius );
    }
    for( const special_terrain_data &terrain : value.terrains ) {
        hash_number( state, terrain.position.x );
        hash_number( state, terrain.position.y );
        hash_number( state, terrain.position.z );
        hash_part( state, terrain.terrain );
        hash_strings( state, terrain.locations );
        hash_strings( state, terrain.flags );
        hash_optional_string( state, terrain.camp_owner );
        hash_part( state, terrain.camp_name );
    }
    for( const special_connection_data &connection : value.connections ) {
        hash_number( state, connection.position.x );
        hash_number( state, connection.position.y );
        hash_number( state, connection.position.z );
        hash_part( state, connection.from ? "present" : "absent" );
        if( connection.from ) {
            for( const int coordinate : *connection.from ) {
                hash_number( state, coordinate );
            }
        }
        hash_part( state, connection.terrain );
        hash_part( state, connection.connection );
        hash_bool( state, connection.existing );
    }
    for( const special_location_data &location : value.check_for_locations ) {
        hash_number( state, location.position.x );
        hash_number( state, location.position.y );
        hash_number( state, location.position.z );
        hash_strings( state, location.locations );
    }
    for( const special_join_data &join : value.joins ) {
        hash_part( state, join.id );
        hash_part( state, join.opposite );
        hash_strings( state, join.into_locations );
    }
    for( const auto &[id, terrain] : value.mutable_terrains ) {
        hash_part( state, id );
        hash_part( state, terrain.terrain );
        hash_strings( state, terrain.locations );
        for( const auto &[direction, join] : terrain.joins ) {
            hash_part( state, direction );
            hash_part( state, join.id );
            hash_part( state, join.type );
            hash_strings( state, join.alternatives );
        }
        for( const auto &[direction, connection] : terrain.connections ) {
            hash_part( state, direction );
            hash_part( state, connection );
        }
        hash_optional_string( state, terrain.camp_owner );
        hash_part( state, terrain.camp_name );
    }
    hash_part( state, value.root );
    for( const std::vector<mutable_special_rule_data> &phase : value.phases ) {
        hash_number( state, phase.size() );
        for( const mutable_special_rule_data &rule : phase ) {
            hash_part( state, rule.name );
            hash_part( state, rule.maximum ? "present" : "absent" );
            if( rule.maximum ) {
                hash_integer_distribution( state, *rule.maximum );
            }
            hash_optional_number( state, rule.weight );
            for( const mutable_special_piece_data &piece : rule.pieces ) {
                hash_part( state, piece.overmap );
                hash_number( state, piece.position.x );
                hash_number( state, piece.position.y );
                hash_number( state, piece.position.z );
                hash_part( state, piece.rotation );
            }
        }
    }
    hash_strings( state, value.default_locations );
    hash_strings( state, value.flags );
    hash_interval( state, value.city_size );
    hash_interval( state, value.city_distance );
    hash_interval( state, value.occurrences );
    hash_number( state, value.priority );
    hash_bool( state, value.rotate );
}

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM
