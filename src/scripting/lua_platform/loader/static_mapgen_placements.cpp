#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_content_text.h"

namespace cata::lua_platform::loader_detail
{

void write_mapgen_value( native_flex_writer &json, const sol::object &value )
{
    if( value.get_type() == sol::type::string ) {
        lua_State *L = value.lua_state();
        const lua_stack_guard guard( L );
        value.push( L );
        std::size_t len = 0;
        const char *s = lua_tolstring( L, -1, &len );
        json.write( std::string_view( s, len ) );
        return;
    }
    const sol::table definition = value.as<sol::table>();
    const auto parameter = definition.get<sol::optional<std::string>>( "parameter" );
    const auto weighted = definition.get<sol::optional<sol::table>>( "weighted" );
    const sol::object select = definition.raw_get<sol::object>( "select" );
    const bool has_select = select.get_type() == sol::type::table;
    if( parameter.has_value() + weighted.has_value() + has_select != 1 ) {
        throw std::invalid_argument( "mapgen value requires one of parameter, weighted or select" );
    }
    json.start_object();
    if( parameter ) {
        json.member( "param", *parameter );
        write_placement_member<std::string>( json, definition, "fallback", "fallback" );
    } else if( weighted ) {
        if( weighted->size() == 0 ) {
            throw std::invalid_argument( "mapgen value requires at least one weighted choice" );
        }
        write_mapgen_weighted_choices<int, false>( json, "distribution", *weighted );
    } else {
        json.member( "switch" );
        write_mapgen_value( json, select );
        json.member( "cases" );
        json.start_object();
        const sol::table cases = definition.get<sol::table>( "cases" );
        for( const auto &[key, result] : cases ) {
            json.member( key.as<std::string>(), result.as<std::string>() );
        }
        json.end_object();
    }
    json.end_object();
}

void write_mapgen_value_member( native_flex_writer &json, std::string_view field,
                                const sol::object &value )
{
    json.member( field );
    write_mapgen_value( json, value );
}

namespace
{
void write_mapgen_integer_choices( native_flex_writer &json, const sol::table &options,
                                   const char *field )
{
    const sol::object value = options.raw_get<sol::object>( field );
    if( value.get_type() != sol::type::table ) {
        write_placement_member<int>( json, options, field, field );
        return;
    }
    const sol::table choices = value.as<sol::table>();
    const std::size_t count = choices.size();
    if( count == 0 ) {
        throw std::invalid_argument( std::string( field ) + " requires at least one choice" );
    }
    json.member( field );
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        json.write( choices.raw_get<int>( i ) );
    }
    json.end_array();
}
} // namespace

void write_placement_item( native_flex_writer &json, const sol::table &options )
{
    write_mapgen_value_member( json, "item", options.raw_get<sol::object>( "id" ) );
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "chance" ) );
    write_mapgen_range( json, "amount", options.raw_get<sol::object>( "amount" ) );
    write_placement_member<std::string>( json, options, "variant", "variant" );
    write_placement_member<std::string>( json, options, "faction", "faction" );
    if( const auto flags = options.get<sol::optional<sol::table>>( "flags" ) ) {
        write_bounded_string_array( json, "custom-flags", *flags, "flags",
                                    std::numeric_limits<std::size_t>::max(), "mapgen item placement" );
    }
}

namespace
{
void write_placement_item_group_entries( native_flex_writer &json, const sol::table &entries )
{
    json.start_array();
    for( std::size_t i = 1, count = entries.size(); i <= count; ++i ) {
        const sol::table entry = entries.raw_get<sol::table>( i );
        const auto item_id = entry.get<sol::optional<std::string>>( "item" );
        const auto group_id = entry.get<sol::optional<std::string>>( "group" );
        const auto collection = entry.get<sol::optional<sol::table>>( "collection" );
        const auto distribution = entry.get<sol::optional<sol::table>>( "distribution" );
        if( item_id.has_value() + group_id.has_value() +
            collection.has_value() + distribution.has_value() != 1 ) {
            throw std::invalid_argument(
                "mapgen item group entry requires one of item, group, collection or distribution" );
        }
        json.start_object();
        if( item_id ) {
            json.member( "item", *item_id );
        } else if( group_id ) {
            json.member( "group", *group_id );
        } else if( collection ) {
            json.member( "collection" );
            write_placement_item_group_entries( json, *collection );
        } else {
            json.member( "distribution" );
            write_placement_item_group_entries( json, *distribution );
        }
        write_placement_member<std::string>( json, entry, "variant", "variant" );
        write_placement_member<int>( json, entry, "probability", "prob" );
        for( const char *field : {
                 "count", "charges", "damage"
             } ) {
            write_mapgen_range( json, field, entry.raw_get<sol::object>( field ) );
        }
        json.end_object();
    }
    json.end_array();
}
} // namespace

void write_placement_item_group( native_flex_writer &json, const sol::table &options )
{
    const sol::object group = options.raw_get<sol::object>( "group" );
    if( group.get_type() == sol::type::table ) {
        const sol::table definition = group.as<sol::table>();
        json.member( "item" );
        json.start_object();
        write_placement_member<std::string>( json, definition, "kind", "subtype" );
        const sol::table entries = definition.get<sol::table>( "entries" );
        json.member( "entries" );
        write_placement_item_group_entries( json, entries );
        json.end_object();
    } else {
        json.member( "item", group.as<std::string>() );
    }
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "chance" ) );
    write_placement_member<std::string>( json, options, "faction", "faction" );
}

namespace
{
void write_placement_loot( native_flex_writer &json, const sol::table &options )
{
    write_placement_member<std::string>( json, options, "id", "item" );
    write_placement_member<std::string>( json, options, "group", "group" );
    write_placement_member<std::string>( json, options, "variant", "variant" );
    for( const char *field : {
             "chance", "ammo", "magazine"
         } ) {
        write_placement_member<int>( json, options, field, field );
    }
}

void write_placement_monster_group( native_flex_writer &json, const sol::table &options )
{
    write_mapgen_value_member( json, "monster", options.raw_get<sol::object>( "group" ) );
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "chance" ) );
    write_placement_member<double>( json, options, "density", "density" );
}
void write_placement_monster( native_flex_writer &json, const sol::table &options )
{
    const sol::object id = options.raw_get<sol::object>( "id" );
    const sol::object group = options.raw_get<sol::object>( "group" );
    const bool has_id = id.get_type() != sol::type::nil;
    const bool has_group = group.get_type() != sol::type::nil;
    const auto choices = options.get<sol::optional<sol::table>>( "choices" );
    const int sources = has_id + has_group + choices.has_value();
    if( sources != 1 ) {
        throw std::invalid_argument( "mapgen monster placement requires one of id, group or choices" );
    }
    if( has_id ) {
        write_mapgen_value_member( json, "monster", id );
    } else if( has_group ) {
        write_mapgen_value_member( json, "group", group );
    } else {
        write_mapgen_weighted_choices<int>( json, "monster", *choices );
    }
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "chance" ) );
    write_mapgen_range( json, "pack_size", options.raw_get<sol::object>( "pack_size" ) );
    for( const char *field : {
             "one_or_none", "friendly", "target", "use_pack_size"
         } ) {
        write_placement_member<bool>( json, options, field, field );
    }
    write_placement_member<std::string>( json, options, "random_name", "random_name" );
    write_static_singular_text( json, "name", options.raw_get<sol::object>( "name" ),
                                "monster name" );
    const auto ammunition = options.get<sol::optional<sol::table>>( "ammunition" );
    const auto patrol = options.get<sol::optional<sol::table>>( "patrol" );
    if( ammunition || patrol ) {
        json.member( "spawn_data" );
        json.start_object();
        if( ammunition ) {
            json.member( "ammo" );
            json.start_array();
            const std::size_t count = ammunition->size();
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table entry = ammunition->raw_get<sol::table>( index );
                json.start_object();
                json.member( "ammo_id", entry.get<std::string>( "id" ) );
                write_mapgen_range( json, "qty", entry.raw_get<sol::object>( "quantity" ) );
                json.end_object();
            }
            json.end_array();
        }
        if( patrol ) {
            json.member( "patrol" );
            json.start_array();
            const std::size_t count = patrol->size();
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table point = patrol->raw_get<sol::table>( index );
                json.start_object();
                write_mapgen_range( json, "x", point.raw_get<sol::object>( "x" ) );
                write_mapgen_range( json, "y", point.raw_get<sol::object>( "y" ) );
                json.end_object();
            }
            json.end_array();
        }
        json.end_object();
    }
}

void write_placement_vehicle( native_flex_writer &json, const sol::table &options )
{
    json.member( "vehicle", options.get<std::string>( "id" ) );
    for( const char *field : {
             "chance", "fuel", "status"
         } ) {
        write_placement_member<int>( json, options, field, field );
    }
    write_placement_member<std::string>( json, options, "faction", "faction" );
    write_mapgen_integer_choices( json, options, "rotation" );
}
} // namespace

void write_placement_field( native_flex_writer &json, const sol::table &options )
{
    json.member( "field", options.get<std::string>( "id" ) );
    write_mapgen_integer_choices( json, options, "intensity" );
    write_placement_member<int>( json, options, "age_turns", "age" );
    write_placement_member<int>( json, options, "chance", "chance" );
    write_placement_member<bool>( json, options, "remove", "remove" );
}

void write_placement_npc( native_flex_writer &json, const sol::table &options )
{
    json.member( "class", options.get<std::string>( "id" ) );
    write_placement_member<bool>( json, options, "target", "target" );
    write_placement_member<std::string>( json, options, "unique_id", "unique_id" );
    const sol::object traits = options.raw_get<sol::object>( "traits" );
    if( traits.get_type() == sol::type::table ) {
        json.member( "add_trait", bounded_string_array( traits.as<sol::table>(), "traits",
                std::numeric_limits<std::size_t>::max(), "mapgen NPC placement" ) );
    } else {
        write_placement_member<std::string>( json, options, "traits", "add_trait" );
    }
}

namespace
{
void write_placement_sign( native_flex_writer &json, const sol::table &options )
{
    write_static_singular_text( json, "signage", options.raw_get<sol::object>( "text" ),
                                "mapgen sign text" );
    write_placement_member<std::string>( json, options, "snippet", "snippet" );
    write_placement_member<std::string>( json, options, "furniture", "furniture" );
}

void write_placement_graffiti( native_flex_writer &json, const sol::table &options )
{
    write_static_singular_text( json, "text", options.raw_get<sol::object>( "text" ),
                                "mapgen graffiti text" );
    write_placement_member<std::string>( json, options, "snippet", "snippet" );
}

void write_placement_zone( native_flex_writer &json, const sol::table &options )
{
    json.member( "type", options.get<std::string>( "id" ) );
    json.member( "faction", options.get<std::string>( "faction" ) );
    write_placement_member<std::string>( json, options, "name", "name" );
    write_placement_member<std::string>( json, options, "filter", "filter" );
}
} // namespace

void write_placement_toilet( native_flex_writer &json, const sol::table &options )
{
    write_mapgen_range( json, "amount", options.raw_get<sol::object>( "water_charges" ) );
}

void write_mapgen_string_array( native_flex_writer &json, const sol::table &options,
                                const char *field,
                                const char *native_field )
{
    if( const auto values = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native_field, bounded_string_array( *values, field,
            std::numeric_limits<std::size_t>::max(), "mapgen placement" ) );
    }
}

namespace
{
void write_placement_computer( native_flex_writer &json, const sol::table &options )
{
    write_static_singular_text( json, "name", options.raw_get<sol::object>( "name" ),
                                "mapgen computer name" );
    write_static_singular_text( json, "access_denied", options.raw_get<sol::object>( "access_denied" ),
                                "mapgen computer denial text" );
    write_placement_member<int>( json, options, "security", "security" );
    write_placement_member<bool>( json, options, "mission_target", "target" );
    write_placement_member<bool>( json, options, "dialogue_on_access", "//ccb_lua_computer_dialogue" );
    if( const auto handler = options.get<sol::optional<std::string>>( "access_handler" ) ) {
        if( handler->empty() || handler->find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "mapgen computer access_handler requires a registered handler name" );
        }
        const std::string active_mod_id = active_ordered_mod_id();
        if( active_mod_id.empty() ) {
            throw std::runtime_error( "mapgen computer access_handler requires an active ordered mod context" );
        }
        json.member( "//ccb_lua_computer_access_handler", *handler );
        json.member( "//ccb_lua_computer_mod", active_mod_id );
    }
    write_mapgen_string_array( json, options, "chat_topics", "chat_topics" );
    if( const auto menu = options.get<sol::optional<sol::table>>( "menu" ) ) {
        json.member( "options" );
        json.start_array();
        const std::size_t count = menu->size();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table choice = menu->raw_get<sol::table>( i );
            json.start_object();
            write_static_singular_text( json, "name", choice.raw_get<sol::object>( "label" ),
                                        "mapgen computer option label" );
            json.member( "action", choice.get<std::string>( "action" ) );
            write_placement_member<int>( json, choice, "security", "security" );
            json.end_object();
        }
        json.end_array();
    }
    if( const auto failures = options.get<sol::optional<sol::table>>( "failures" ) ) {
        json.member( "failures" );
        json.start_array();
        for( const std::string &action : bounded_string_array( *failures, "failures",
                std::numeric_limits<std::size_t>::max(), "mapgen computer placement" ) ) {
            json.start_object();
            json.member( "action", action );
            json.end_object();
        }
        json.end_array();
    }
}

void write_placement_vending_machine( native_flex_writer &json, const sol::table &options )
{
    write_placement_member<std::string>( json, options, "group", "item_group" );
    for( const char *field : {
             "reinforced", "lootable", "powered", "networked"
         } ) {
        write_placement_member<bool>( json, options, field, field );
    }
}
} // namespace

void write_placement_liquid( native_flex_writer &json, const sol::table &options )
{
    json.member( "liquid", options.get<std::string>( "id" ) );
    write_mapgen_range( json, "amount", options.raw_get<sol::object>( "amount" ) );
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "one_in" ) );
}

namespace
{
void write_placement_fuel_pump( native_flex_writer &json, const sol::table &options )
{
    write_mapgen_range( json, "amount", options.raw_get<sol::object>( "amount" ) );
    write_placement_member<std::string>( json, options, "fuel", "fuel" );
}

void write_placement_corpse( native_flex_writer &json, const sol::table &options )
{
    json.member( "group", options.get<std::string>( "group" ) );
    write_placement_member<int>( json, options, "age_days", "age" );
}

void write_placement_rubble( native_flex_writer &json, const sol::table &options )
{
    write_placement_member<std::string>( json, options, "furniture", "rubble_type" );
    write_placement_member<std::string>( json, options, "floor", "floor_type" );
    write_placement_member<bool>( json, options, "with_debris", "items" );
    write_placement_member<bool>( json, options, "overwrite", "overwrite" );
}
void write_static_mapgen_placement( native_flex_writer &json, const sol::table &options,
                                    placement_writer writer, bool positioned )
{
    json.start_object();
    if( positioned ) {
        for( const char *axis : {
                 "x", "y", "z"
             } ) {
            write_mapgen_range( json, axis, options.raw_get<sol::object>( axis ) );
        }
    }
    write_mapgen_range( json, "repeat", options.raw_get<sol::object>( "repetitions" ) );
    writer( json, options );
    json.end_object();
}

void write_placement_sealed_item( native_flex_writer &json, const sol::table &options )
{
    json.member( "furniture", options.get<std::string>( "furniture" ) );
    write_placement_member<bool>( json, options, "regional_crop", "regional_crop" );
    write_mapgen_range( json, "chance", options.raw_get<sol::object>( "chance" ) );
    if( const auto item = options.get<sol::optional<sol::table>>( "item" ) ) {
        json.member( "item" );
        write_static_mapgen_placement( json, *item, write_placement_item, false );
    }
    if( const auto group = options.get<sol::optional<sol::table>>( "item_group" ) ) {
        json.member( "items" );
        write_static_mapgen_placement( json, *group, write_placement_item_group, false );
    }
}
} // namespace

void write_mapgen_glyph_placement( native_flex_writer &json, const sol::table &placements,
                                   placement_writer writer )
{
    const std::size_t count = placements.size();
    if( count == 0 ) {
        write_static_mapgen_placement( json, placements, writer, false );
        return;
    }
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        write_static_mapgen_placement( json, placements.raw_get<sol::table>( i ), writer, false );
    }
    json.end_array();
}

std::vector<std::string> sorted_mapgen_glyphs( const sol::table &glyphs )
{
    // Some native placements consume RNG or allocate an anonymous item group during loading.
    std::vector<std::string> keys;
    for( const auto &entry : glyphs ) {
        keys.push_back( entry.first.as<std::string>() );
    }
    std::sort( keys.begin(), keys.end() );
    return keys;
}

void write_mapgen_glyph_placements( native_flex_writer &json, const char *field,
                                    const sol::table &glyphs,
                                    placement_writer writer )
{
    json.member( field );
    json.start_object();
    for( const std::string &glyph : sorted_mapgen_glyphs( glyphs ) ) {
        json.member( glyph );
        write_mapgen_glyph_placement( json, glyphs.raw_get<sol::table>( glyph ), writer );
    }
    json.end_object();
}

void write_static_mapgen_placements( native_flex_writer &json, const sol::table &layout,
                                     bool include_positions )
{
    struct placement_fields {
        const char *positions;
        const char *native_positions;
        const char *glyphs;
        const char *native_glyphs;
        placement_writer writer;
    };
    static constexpr placement_fields fields[] = {
        { "item_placements", "place_item", "item_spawns", "item", write_placement_item },
        { "item_group_placements", "place_items", "item_groups", "items", write_placement_item_group },
        { "loot_placements", "place_loot", nullptr, nullptr, write_placement_loot },
        { "monster_placements", "place_monster", "monster_glyphs", "monster", write_placement_monster },
        {
            "monster_group_placements", "place_monsters", "monster_group_glyphs", "monsters",
            write_placement_monster_group
        },
        { "vehicle_placements", "place_vehicles", "vehicle_glyphs", "vehicles", write_placement_vehicle },
        { "field_placements", "place_fields", "field_glyphs", "fields", write_placement_field },
        { "npc_placements", "place_npcs", "npc_glyphs", "npcs", write_placement_npc },
        { "sign_placements", "place_signs", "sign_glyphs", "signs", write_placement_sign },
        { "graffiti_placements", "place_graffiti", "graffiti_glyphs", "graffiti", write_placement_graffiti },
        { "zone_placements", "place_zones", "zone_glyphs", "zones", write_placement_zone },
        { "toilet_placements", "place_toilets", nullptr, nullptr, write_placement_toilet },
        { "computer_placements", "place_computers", "computer_glyphs", "computers", write_placement_computer },
        {
            "vending_placements", "place_vendingmachines", "vending_glyphs", "vendingmachines",
            write_placement_vending_machine
        },
        { "liquid_placements", "place_liquids", "liquid_glyphs", "liquids", write_placement_liquid },
        { "fuel_pump_placements", "place_gaspumps", "fuel_pump_glyphs", "gaspumps", write_placement_fuel_pump },
        { nullptr, nullptr, "sealed_item_glyphs", "sealed_item", write_placement_sealed_item },
        { "corpse_placements", "place_corpses", "corpse_glyphs", "corpses", write_placement_corpse },
        { "rubble_placements", "place_rubble", "rubble_glyphs", "rubble", write_placement_rubble },
        {
            "transform_placements", "place_ter_furn_transforms", "transform_glyphs", "ter_furn_transforms",
            []( native_flex_writer & out, const sol::table & options )
            {
                write_mapgen_value_member( out, "transform", options.raw_get<sol::object>( "id" ) );
            }
        },
        {
            "vehicle_removals", "remove_vehicles", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                write_mapgen_string_array( out, options, "prototypes", "vehicles" );
            }
        },
        {
            "npc_removals", "remove_npcs", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                write_placement_member<std::string>( out, options, "id", "class" );
                write_placement_member<std::string>( out, options, "unique_id", "unique_id" );
            }
        },
        {
            "clear_areas", "place_remove_all", "clear_glyphs", "remove_all",
            []( native_flex_writer &, const sol::table & ) {}
        },
        {
            "position_markers", "place_variables", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                out.member( "name", options.get<std::string>( "name" ) );
            }
        },
        {
            "faction_areas", "faction_owner", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                out.member( "id", options.get<std::string>( "id" ) );
            }
        },
        {
            "terrain_placements", "place_terrain", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                out.member( "ter", options.get<std::string>( "id" ) );
            }
        },
        {
            "furniture_placements", "place_furniture", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                out.member( "furn", options.get<std::string>( "id" ) );
            }
        },
        {
            "trap_placements", "place_traps", nullptr, nullptr,
            []( native_flex_writer & out, const sol::table & options )
            {
                out.member( "trap", options.get<std::string>( "id" ) );
            }
        },
    };
    for( const placement_fields &field : fields ) {
        if( include_positions && field.positions ) {
            if( const auto positions = layout.get<sol::optional<sol::table>>( field.positions ) ) {
                json.member( field.native_positions );
                json.start_array();
                const std::size_t count = positions->size();
                for( std::size_t index = 1; index <= count; ++index ) {
                    write_static_mapgen_placement( json, positions->raw_get<sol::table>( index ),
                                                   field.writer, true );
                }
                json.end_array();
            }
        }
        if( !field.glyphs ) {
            continue;
        }
        if( const auto glyphs = layout.get<sol::optional<sol::table>>( field.glyphs ) ) {
            write_mapgen_glyph_placements( json, field.native_glyphs, *glyphs, field.writer );
        }
    }
}


} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
