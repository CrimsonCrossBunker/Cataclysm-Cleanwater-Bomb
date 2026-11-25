#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "lua_platform_mapgen.h"

namespace cata::lua_platform::rt_services_detail
{

// Coordinates mirror the authored mapgen callback arguments.
// NOLINTNEXTLINE(cata-xy)
void apply_platform_mapgen_symbol(
    runtime &owner,
    const std::shared_ptr<cata::lua_platform::script_mapgen_context> &context,
    const sol::object &source, const int x, const int y,
    const std::string &glyph, const std::size_t depth = 0 )
{
    if( depth >= 16 ) {
        throw std::runtime_error( "mapgen symbol descriptor nesting limit reached" );
    }
    if( source.get_type() == sol::type::string ) {
        context->set_terrain_id( x, y, source.as<std::string>() );
        return;
    }
    if( source.get_type() == sol::type::function ) {
        invoke_platform_mapgen_callback(
            owner, source.as<sol::protected_function>(), context, x, y, glyph );
        return;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "mapgen symbol descriptor must be a string, function, or table" );
    }
    const sol::table descriptor = source.as<sol::table>();
    const sol::object first = descriptor.raw_get<sol::object>( 1 );
    if( first.valid() && first.get_type() != sol::type::nil ) {
        const std::size_t count = require_dense_array(
                                      descriptor, "mapgen symbol sequence", 1, 256 );
        for( std::size_t index = 1; index <= count; ++index ) {
            apply_platform_mapgen_symbol(
                owner, context, descriptor.raw_get<sol::object>( index ),
                x, y, glyph, depth + 1 );
        }
        return;
    }
    validate_platform_mapgen_descriptor_keys( descriptor, {
        "chance", "repeat", "one_of", "sequence", "terrain", "furniture",
        "trap", "field", "field_intensity", "field_age_turns", "field_remove",
        "item", "item_quantity", "item_charges", "item_group",
        "item_group_chance", "item_faction", "liquid", "liquid_charges",
        "toilet", "sign", "sign_furniture", "graffiti", "vending",
        "vending_reinforced", "vending_lootable", "vending_powered",
        "vending_networked", "gas_pump", "gas_pump_charges",
        "monster_group", "monster_group_chance", "monster_density",
        "monster_individual", "monster_friendly", "monster_name",
        "monster_mission_target", "monster", "monster_count", "monster_chance",
        "corpse", "corpse_group", "corpse_age_days", "rubble", "rubble_floor",
        "rubble_items", "rubble_overwrite", "computer", "sealed_item",
        "queue_point", "callback"
    }, "symbol" );
    const std::int64_t chance = platform_mapgen_integer(
                                    descriptor, "chance", 100, 0, 100 );
    const std::int64_t repeat = platform_mapgen_integer(
                                    descriptor, "repeat", 1, 1, 64 );
    if( !context->random_chance( static_cast<std::uint64_t>( chance ), 100 ) ) {
        return;
    }
    const sol::object one_of = descriptor.raw_get<sol::object>( "one_of" );
    if( one_of.valid() && one_of.get_type() != sol::type::nil ) {
        if( one_of.get_type() != sol::type::table ) {
            throw std::invalid_argument( "mapgen symbol one_of must be an array table" );
        }
        const sol::table choices = one_of.as<sol::table>();
        const std::size_t count = require_dense_array(
                                      choices, "mapgen symbol one_of", 1, 256 );
        const int selected = context->random_int( 1, static_cast<int>( count ) );
        apply_platform_mapgen_symbol(
            owner, context, choices.raw_get<sol::object>( selected ),
            x, y, glyph, depth + 1 );
    }
    const sol::object sequence = descriptor.raw_get<sol::object>( "sequence" );
    if( sequence.valid() && sequence.get_type() != sol::type::nil ) {
        if( sequence.get_type() != sol::type::table ) {
            throw std::invalid_argument( "mapgen symbol sequence must be an array table" );
        }
        const sol::table values = sequence.as<sol::table>();
        const std::size_t count = require_dense_array(
                                      values, "mapgen symbol sequence", 0, 256 );
        for( std::size_t index = 1; index <= count; ++index ) {
            apply_platform_mapgen_symbol(
                owner, context, values.raw_get<sol::object>( index ),
                x, y, glyph, depth + 1 );
        }
    }
    for( std::int64_t iteration = 0; iteration < repeat; ++iteration ) {
        const sol::object remove_all = platform_mapgen_field( descriptor, "remove_all" );
        if( remove_all.valid() && remove_all.get_type() != sol::type::nil ) {
            if( remove_all.get_type() != sol::type::boolean ) {
                throw std::invalid_argument( "mapgen symbol remove_all must be a boolean" );
            }
            if( remove_all.as<bool>() ) {
                context->remove_all( x, y, x, y );
            }
        }
        const sol::object remove_vehicles =
            platform_mapgen_field( descriptor, "remove_vehicles" );
        if( remove_vehicles.valid() && remove_vehicles.get_type() != sol::type::nil ) {
            std::vector<std::string> prototypes;
            if( remove_vehicles.get_type() == sol::type::boolean ) {
                if( !remove_vehicles.as<bool>() ) {
                    prototypes.clear();
                } else {
                    context->remove_vehicles( x, y, x, y, prototypes );
                }
            } else {
                prototypes = platform_mapgen_string_array(
                                 remove_vehicles, "mapgen remove_vehicles", 1024, true );
                context->remove_vehicles( x, y, x, y, prototypes );
            }
        }
        const sol::object remove_npcs =
            platform_mapgen_field( descriptor, "remove_npcs" );
        if( remove_npcs.valid() && remove_npcs.get_type() != sol::type::nil ) {
            if( remove_npcs.get_type() == sol::type::boolean ) {
                if( remove_npcs.as<bool>() ) {
                    context->remove_npcs( "", "" );
                }
            } else {
                const sol::table removal = platform_mapgen_table(
                                               remove_npcs, "mapgen remove_npcs" );
                validate_platform_mapgen_descriptor_keys(
                    removal, { "template", "unique_id" }, "symbol remove_npcs" );
                context->remove_npcs(
                    platform_mapgen_string( removal, "template" ),
                    platform_mapgen_string( removal, "unique_id" ) );
            }
        }
        const sol::object terrain = descriptor.raw_get<sol::object>( "terrain" );
        if( terrain.valid() && terrain.get_type() != sol::type::nil ) {
            context->set_terrain_id( x, y,
                                     select_platform_mapgen_value(
                                         context, terrain, "mapgen terrain choices" ).as<std::string>() );
        }
        const sol::object furniture = descriptor.raw_get<sol::object>( "furniture" );
        if( furniture.valid() && furniture.get_type() != sol::type::nil ) {
            context->set_furniture_id( x, y,
                                       select_platform_mapgen_value(
                                           context, furniture,
                                           "mapgen furniture choices" ).as<std::string>() );
        }
        const sol::object trap = descriptor.raw_get<sol::object>( "trap" );
        if( trap.valid() && trap.get_type() != sol::type::nil ) {
            context->set_trap_id( x, y,
                                  select_platform_mapgen_value(
                                      context, trap, "mapgen trap choices" ).as<std::string>() );
        }
        const sol::object field = platform_mapgen_field( descriptor, "field" );
        if( field.valid() && field.get_type() != sol::type::nil ) {
            const std::string id = select_platform_mapgen_value(
                                       context, field, "mapgen field choices" ).as<std::string>();
            if( platform_mapgen_boolean( descriptor, "field_remove", false ) ) {
                context->remove_field( x, y, id );
            } else {
                context->add_field(
                    x, y, id,
                    static_cast<int>( platform_mapgen_integer(
                                          descriptor, "field_intensity", 1, 1, 100 ) ),
                    platform_mapgen_integer(
                        descriptor, "field_age_turns", 0, 0,
                        INT64_C( 1000000000000 ) ) );
            }
        }
        const std::string item_faction =
            platform_mapgen_string( descriptor, "item_faction" );
        const sol::object item = platform_mapgen_field( descriptor, "item" );
        if( item.valid() && item.get_type() != sol::type::nil ) {
            context->place_item(
                x, y, select_platform_mapgen_value(
                    context, item, "mapgen item choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "item_quantity", 1, 1, 10000 ) ),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "item_charges", 0, 0, 1000000000 ) ),
                item_faction );
        }
        const sol::object item_group =
            platform_mapgen_field( descriptor, "item_group" );
        if( item_group.valid() && item_group.get_type() != sol::type::nil ) {
            context->place_item_group(
                x, y, x, y, select_platform_mapgen_value(
                    context, item_group, "mapgen item group choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "item_group_chance", 100, 1, 100 ) ),
                item_faction );
        }
        const sol::object liquid = platform_mapgen_field( descriptor, "liquid" );
        if( liquid.valid() && liquid.get_type() != sol::type::nil ) {
            context->place_liquid(
                x, y, select_platform_mapgen_value(
                    context, liquid, "mapgen liquid choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "liquid_charges", 1, 1, 1000000000 ) ) );
        }
        const sol::object toilet = platform_mapgen_field( descriptor, "toilet" );
        if( toilet.valid() && toilet.get_type() != sol::type::nil ) {
            int charges = 0;
            if( toilet.get_type() == sol::type::boolean ) {
                if( !toilet.as<bool>() ) {
                    charges = -1;
                }
            } else if( toilet.is<lua_Integer>() ) {
                const std::int64_t raw_charges = toilet.as<std::int64_t>();
                if( raw_charges < 0 || raw_charges > 1000000000 ) {
                    throw std::invalid_argument( "mapgen toilet charges are invalid" );
                }
                charges = static_cast<int>( raw_charges );
            } else {
                throw std::invalid_argument(
                    "mapgen symbol toilet must be a boolean or integer" );
            }
            if( charges >= 0 ) {
                context->place_toilet( x, y, charges );
            }
        }
        const sol::object sign = platform_mapgen_field( descriptor, "sign" );
        if( sign.valid() && sign.get_type() != sol::type::nil ) {
            if( sign.get_type() != sol::type::string ) {
                throw std::invalid_argument( "mapgen symbol sign must be a string" );
            }
            context->place_sign(
                x, y, sign.as<std::string>(),
                platform_mapgen_string( descriptor, "sign_furniture" ) );
        }
        const sol::object graffiti = platform_mapgen_field( descriptor, "graffiti" );
        if( graffiti.valid() && graffiti.get_type() != sol::type::nil ) {
            if( graffiti.get_type() != sol::type::string ) {
                throw std::invalid_argument( "mapgen symbol graffiti must be a string" );
            }
            context->set_graffiti( x, y, graffiti.as<std::string>() );
        }
        const sol::object vending = platform_mapgen_field( descriptor, "vending" );
        if( vending.valid() && vending.get_type() != sol::type::nil ) {
            context->place_vending_machine(
                x, y, select_platform_mapgen_value(
                    context, vending, "mapgen vending choices" ).as<std::string>(),
                platform_mapgen_boolean( descriptor, "vending_reinforced", false ),
                platform_mapgen_boolean( descriptor, "vending_lootable", false ),
                platform_mapgen_boolean( descriptor, "vending_powered", false ),
                platform_mapgen_boolean( descriptor, "vending_networked", false ) );
        }
        const sol::object gas_pump = platform_mapgen_field( descriptor, "gas_pump" );
        if( gas_pump.valid() && gas_pump.get_type() != sol::type::nil ) {
            std::string fuel;
            bool place = true;
            if( gas_pump.get_type() == sol::type::boolean ) {
                place = gas_pump.as<bool>();
            } else if( gas_pump.get_type() == sol::type::string ) {
                fuel = gas_pump.as<std::string>();
            } else {
                throw std::invalid_argument(
                    "mapgen symbol gas_pump must be a boolean or fuel id string" );
            }
            if( place ) {
                context->place_gas_pump(
                    x, y, static_cast<int>( platform_mapgen_integer(
                                                descriptor, "gas_pump_charges", 10000,
                                                1, 1000000000 ) ), fuel );
            }
        }
        const sol::object monster_group =
            platform_mapgen_field( descriptor, "monster_group" );
        if( monster_group.valid() && monster_group.get_type() != sol::type::nil ) {
            context->place_monster_group(
                x, y, x, y, select_platform_mapgen_value(
                    context, monster_group,
                    "mapgen monster group choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "monster_group_chance", 1,
                                      1, 1000000 ) ),
                platform_mapgen_number(
                    descriptor, "monster_density", -1.0, -1.0, 1000000.0 ),
                platform_mapgen_boolean( descriptor, "monster_individual", false ),
                platform_mapgen_boolean( descriptor, "monster_friendly", false ),
                platform_mapgen_string( descriptor, "monster_name" ),
                platform_mapgen_boolean(
                    descriptor, "monster_mission_target", false ) );
        }
        const sol::object monster = platform_mapgen_field( descriptor, "monster" );
        if( monster.valid() && monster.get_type() != sol::type::nil &&
            context->random_chance(
                static_cast<std::uint64_t>( platform_mapgen_integer(
                                                descriptor, "monster_chance", 100, 0, 100 ) ),
                100 ) ) {
            context->place_monster(
                x, y, select_platform_mapgen_value(
                    context, monster, "mapgen monster choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "monster_count", 1, 1, 10000 ) ),
                platform_mapgen_boolean( descriptor, "monster_friendly", false ),
                platform_mapgen_string( descriptor, "monster_name" ),
                platform_mapgen_boolean(
                    descriptor, "monster_mission_target", false ) );
        }
        const int corpse_age_days = static_cast<int>( platform_mapgen_integer(
                descriptor, "corpse_age_days", 0, 0, 1000000 ) );
        const sol::object corpse = platform_mapgen_field( descriptor, "corpse" );
        if( corpse.valid() && corpse.get_type() != sol::type::nil ) {
            context->place_corpse(
                x, y, select_platform_mapgen_value(
                    context, corpse, "mapgen corpse choices" ).as<std::string>(),
                corpse_age_days );
        }
        const sol::object corpse_group =
            platform_mapgen_field( descriptor, "corpse_group" );
        if( corpse_group.valid() && corpse_group.get_type() != sol::type::nil ) {
            context->place_corpse_from_group(
                x, y, select_platform_mapgen_value(
                    context, corpse_group,
                    "mapgen corpse group choices" ).as<std::string>(),
                corpse_age_days );
        }
        const sol::object rubble = platform_mapgen_field( descriptor, "rubble" );
        if( rubble.valid() && rubble.get_type() != sol::type::nil ) {
            std::string rubble_id;
            bool place = true;
            if( rubble.get_type() == sol::type::boolean ) {
                place = rubble.as<bool>();
            } else if( rubble.get_type() == sol::type::string ) {
                rubble_id = rubble.as<std::string>();
            } else {
                throw std::invalid_argument(
                    "mapgen symbol rubble must be a boolean or furniture id string" );
            }
            if( place ) {
                context->make_rubble(
                    x, y, rubble_id,
                    platform_mapgen_boolean( descriptor, "rubble_items", false ),
                    platform_mapgen_string( descriptor, "rubble_floor" ),
                    platform_mapgen_boolean( descriptor, "rubble_overwrite", false ) );
            }
        }
        const sol::object computer = platform_mapgen_field( descriptor, "computer" );
        if( computer.valid() && computer.get_type() != sol::type::nil ) {
            apply_platform_mapgen_computer( owner, context, computer, x, y );
        }
        const sol::object sealed_item =
            platform_mapgen_field( descriptor, "sealed_item" );
        if( sealed_item.valid() && sealed_item.get_type() != sol::type::nil ) {
            apply_platform_mapgen_sealed_item( context, sealed_item, x, y );
        }
        const sol::object npc = platform_mapgen_field( descriptor, "npc" );
        if( npc.valid() && npc.get_type() != sol::type::nil ) {
            context->place_npc_configured(
                x, y, select_platform_mapgen_value(
                    context, npc, "mapgen npc choices" ).as<std::string>(),
                platform_mapgen_string( descriptor, "npc_unique_id" ),
                platform_mapgen_string_array(
                    platform_mapgen_field( descriptor, "npc_traits" ),
                    "mapgen npc traits", 256, true, false ),
                platform_mapgen_boolean(
                    descriptor, "npc_mission_target", false ) );
        }
        const sol::object vehicle = platform_mapgen_field( descriptor, "vehicle" );
        if( vehicle.valid() && vehicle.get_type() != sol::type::nil ) {
            context->place_vehicle(
                x, y, select_platform_mapgen_value(
                    context, vehicle, "mapgen vehicle choices" ).as<std::string>(),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "vehicle_rotation", 0,
                                      -1000000, 1000000 ) ),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "vehicle_fuel", -1, -1, 100 ) ),
                static_cast<int>( platform_mapgen_integer(
                                      descriptor, "vehicle_status", -1, -1, 2 ) ),
                platform_mapgen_string( descriptor, "vehicle_faction" ) );
        }
        const sol::object faction = platform_mapgen_field( descriptor, "faction" );
        if( faction.valid() && faction.get_type() != sol::type::nil ) {
            context->apply_faction_ownership(
                x, y, x, y, select_platform_mapgen_value(
                    context, faction, "mapgen faction choices" ).as<std::string>() );
        }
        const sol::object zone = platform_mapgen_field( descriptor, "zone" );
        if( zone.valid() && zone.get_type() != sol::type::nil ) {
            apply_platform_mapgen_zone( context, zone, x, y );
        }
        const sol::object transform = platform_mapgen_field( descriptor, "transform" );
        if( transform.valid() && transform.get_type() != sol::type::nil ) {
            context->transform(
                x, y, x, y, select_platform_mapgen_value(
                    context, transform, "mapgen transform choices" ).as<std::string>() );
        }
        const sol::object queue_point =
            platform_mapgen_field( descriptor, "queue_point" );
        if( queue_point.valid() && queue_point.get_type() != sol::type::nil ) {
            if( queue_point.get_type() != sol::type::string ) {
                throw std::invalid_argument( "mapgen symbol queue_point must be a string" );
            }
            context->queue_point( queue_point.as<std::string>(), x, y );
        }
        const sol::object nested = platform_mapgen_field( descriptor, "nested" );
        if( nested.valid() && nested.get_type() != sol::type::nil ) {
            context->nest(
                select_platform_mapgen_value(
                    context, nested, "mapgen nested choices" ).as<std::string>(),
                x, y );
        }
        const sol::object generator = platform_mapgen_field( descriptor, "generator" );
        if( generator.valid() && generator.get_type() != sol::type::nil ) {
            context->generate(
                select_platform_mapgen_value(
                    context, generator, "mapgen generator choices" ).as<std::string>() );
        }
        const sol::object callback = descriptor.raw_get<sol::object>( "callback" );
        if( callback.valid() && callback.get_type() != sol::type::nil ) {
            if( callback.get_type() != sol::type::function ) {
                throw std::invalid_argument( "mapgen symbol callback must be a function" );
            }
            invoke_platform_mapgen_callback(
                owner, callback.as<sol::protected_function>(), context, x, y, glyph );
        }
    }
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
