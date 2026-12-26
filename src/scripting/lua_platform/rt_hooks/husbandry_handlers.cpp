#include "scripting/lua_platform/rt_hooks/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character.h"
#include "item.h"

namespace cata::lua_platform
{
namespace
{

using ccb::sim::scripting::ButcheryHarvestPlan;
using ccb::sim::scripting::DomainPoint3;
using ccb::sim::scripting::MonsterBeforeReproducePlan;
using ccb::sim::scripting::MonsterDropEntry;
using ccb::sim::scripting::MonsterRefillUddersPlan;
using ccb::sim::scripting::MonsterShearPlan;

constexpr std::size_t max_drop_entries = 128;
constexpr int max_drop_amount = 10000;
constexpr int max_reproduce_count = 100;
constexpr int max_reproduce_interval_turns = 315360000;

game_handle make_callback_item_handle( runtime &owner, const item &value )
{
    return game_handle::from_item(
    const_cast<item &>( value ), {
        "platform_callback_item", value.uid().get_value(), 0, 0, 0, {}
    }, owner.handle_runtime(), detail::runtime_world_generation_storage() );
}

sol::table make_point_table( runtime &owner, const DomainPoint3 pos )
{
    sol::table point = owner.lua->create_table();
    point["coordinate_space"] = "abs_ms";
    point["x"] = pos.x;
    point["y"] = pos.y;
    point["z"] = pos.z;
    return point;
}

sol::table drops_to_lua(
    runtime &owner, const std::vector<MonsterDropEntry> &drops,
    const bool include_drop_at_actor )
{
    sol::table out = owner.lua->create_table();
    for( std::size_t i = 0; i < drops.size(); ++i ) {
        sol::table row = owner.lua->create_table();
        row["item"] = script_game_id( "item", drops[i].item_id );
        row["amount"] = drops[i].amount;
        if( include_drop_at_actor ) {
            row["drop_at_actor"] = drops[i].drop_at_actor;
        }
        out[i + 1] = std::move( row );
    }
    return out;
}

std::string parse_item_id_value( const sol::object &obj, const std::string_view label )
{
    if( obj.is<script_game_id>() ) {
        const script_game_id id = obj.as<script_game_id>();
        if( id.kind() != "item" || !id.is_valid() ) {
            throw std::invalid_argument( std::string( label ) + " item must be a valid item GameId" );
        }
        return id.value();
    }
    if( obj.get_type() == sol::type::string ) {
        const std::string raw = obj.as<std::string>();
        if( raw.empty() || !itype_id( raw ).is_valid() ) {
            throw std::invalid_argument( std::string( label ) + " item string is not a valid item id" );
        }
        return raw;
    }
    throw std::invalid_argument( std::string( label ) + " item must be an item GameId or string" );
}

std::vector<MonsterDropEntry> parse_drops_table(
    const sol::table &table, const std::string_view label,
    const bool allow_drop_at_actor )
{
    const std::size_t count = detail::checked_dense_array(
                                  table, std::string( label ), 0, max_drop_entries );
    std::vector<MonsterDropEntry> parsed;
    parsed.reserve( count );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object elem = table.raw_get<sol::object>( i );
        if( elem.get_type() != sol::type::table ) {
            throw std::invalid_argument( std::string( label ) + " entries must be tables" );
        }
        const sol::table row = elem.as<sol::table>();
        MonsterDropEntry entry;
        entry.item_id = parse_item_id_value( row.raw_get<sol::object>( "item" ), label );
        const sol::object amount_obj = row.raw_get<sol::object>( "amount" );
        if( !amount_obj.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( label ) + " amount must be an integer" );
        }
        const lua_Integer amount = amount_obj.as<lua_Integer>();
        if( amount < 1 || amount > max_drop_amount ) {
            throw std::invalid_argument( std::string( label ) + " amount must be within 1..10000" );
        }
        entry.amount = static_cast<int>( amount );
        if( allow_drop_at_actor ) {
            const sol::object at_actor = row.raw_get<sol::object>( "drop_at_actor" );
            if( at_actor.valid() && at_actor.get_type() != sol::type::nil ) {
                if( at_actor.get_type() != sol::type::boolean ) {
                    throw std::invalid_argument(
                        std::string( label ) + " drop_at_actor must be boolean" );
                }
                entry.drop_at_actor = at_actor.as<bool>();
            }
        }
        parsed.push_back( std::move( entry ) );
    }
    return parsed;
}

std::optional<bool> read_opt_bool( const sol::table &table, const char *key )
{
    const sol::object obj = table.raw_get<sol::object>( key );
    if( !obj.valid() || obj.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( obj.get_type() != sol::type::boolean ) {
        throw std::invalid_argument( std::string( "Hook field '" ) + key + "' must be boolean" );
    }
    return obj.as<bool>();
}

std::optional<int> read_opt_int(
    const sol::table &table, const char *key, const int min_v, const int max_v )
{
    const sol::object obj = table.raw_get<sol::object>( key );
    if( !obj.valid() || obj.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( !obj.is<lua_Integer>() ) {
        throw std::invalid_argument( std::string( "Hook field '" ) + key + "' must be an integer" );
    }
    const lua_Integer value = obj.as<lua_Integer>();
    if( value < min_v || value > max_v ) {
        throw std::invalid_argument( std::string( "Hook field '" ) + key + "' is out of range" );
    }
    return static_cast<int>( value );
}

sol::object get_returned_object( runtime &owner, const sol::protected_function_result &res )
{
    return res.return_count() > 0 ? res.get<sol::object>()
           : sol::make_object( *owner.lua, sol::lua_nil );
}

sol::table init_payload( runtime &owner, const std::string_view name,
                         const bool cancellable, const sol::object &prev )
{
    sol::table payload = owner.lua->create_table();
    payload["hook"] = std::string( name );
    payload["cancellable"] = cancellable;
    payload["prev"] = prev;
    return payload;
}

bool apply_shear_returned( const sol::object &returned, MonsterShearPlan &plan )
{
    if( returned.get_type() == sol::type::boolean ) {
        plan.allowed = plan.allowed && returned.as<bool>();
        return !plan.allowed;
    }
    if( returned.get_type() != sol::type::table ) {
        return false;
    }
    const sol::table tbl = returned.as<sol::table>();
    bool stop = false;
    if( const auto allow = read_opt_bool( tbl, "allow" ) ) {
        plan.allowed = plan.allowed && *allow;
        stop = stop || !*allow;
    }
    const sol::object drops_obj = tbl.raw_get<sol::object>( "drops" );
    if( drops_obj.valid() && drops_obj.get_type() != sol::type::nil ) {
        if( drops_obj.get_type() != sol::type::table ) {
            throw std::invalid_argument( "Hook field 'drops' must be a table" );
        }
        plan.drops = parse_drops_table( drops_obj.as<sol::table>(), "on_monster_shear drops", false );
        plan.drops_replaced = true;
    }
    if( const auto cd = read_opt_int( tbl, "cooldown_turns", 0, max_reproduce_interval_turns ) ) {
        plan.cooldown_turns = *cd;
    }
    return stop || read_opt_bool( tbl, "stop" ).value_or( false );
}

bool apply_butchery_returned( const sol::object &returned, ButcheryHarvestPlan &plan )
{
    if( returned.get_type() == sol::type::boolean ) {
        plan.allowed = plan.allowed && returned.as<bool>();
        return !plan.allowed;
    }
    if( returned.get_type() != sol::type::table ) {
        return false;
    }
    const sol::table tbl = returned.as<sol::table>();
    bool stop = false;
    if( const auto allow = read_opt_bool( tbl, "allow" ) ) {
        plan.allowed = plan.allowed && *allow;
        stop = stop || !*allow;
    }
    const sol::object prod_obj = tbl.raw_get<sol::object>( "products" );
    if( prod_obj.valid() && prod_obj.get_type() != sol::type::nil ) {
        if( prod_obj.get_type() != sol::type::table ) {
            throw std::invalid_argument( "Hook field 'products' must be a table" );
        }
        plan.products = parse_drops_table( prod_obj.as<sol::table>(), "on_butchery_harvest products",
                                           true );
        plan.products_replaced = true;
    }
    return stop || read_opt_bool( tbl, "stop" ).value_or( false );
}

} // namespace

MonsterRefillUddersPlan dispatch_monster_refill_udders(
    const Creature &mon, const std::string_view item_id,
    const int current_amount, const int default_amount, const int cooldown_turns )
{
    MonsterRefillUddersPlan plan{ true, default_amount, cooldown_turns, false };
    constexpr std::string_view name = "on_monster_refill_udders";
    std::map<runtime *, sol::object> previous;
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        auto &prev = previous.try_emplace(
                         owner.get(), sol::make_object( *owner->lua, sol::lua_nil ) ).first->second;
        sol::table payload = init_payload( *owner, name, true, prev );
        payload["monster"] = detail::platform_creature_handle( *owner, mon );
        payload["item"] = script_game_id( "item", std::string( item_id ) );
        payload["current_amount"] = current_amount;
        payload["default_amount"] = default_amount;
        payload["amount"] = plan.amount;
        payload["cooldown_turns"] = plan.cooldown_turns;

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
            continue;
        }
        sol::object returned = get_returned_object( *owner, res );
        bool stop = false;
        try {
            if( returned.get_type() == sol::type::boolean ) {
                plan.allowed = plan.allowed && returned.as<bool>();
                stop = !plan.allowed;
            } else if( returned.get_type() == sol::type::table ) {
                const sol::table tbl = returned.as<sol::table>();
                if( const auto allow = read_opt_bool( tbl, "allow" ) ) {
                    plan.allowed = plan.allowed && *allow;
                    stop = stop || !*allow;
                }
                if( const auto amount = read_opt_int( tbl, "amount", 0, max_drop_amount ) ) {
                    plan.amount = *amount;
                }
                if( const auto cd = read_opt_int( tbl, "cooldown_turns", 0, max_reproduce_interval_turns ) ) {
                    plan.cooldown_turns = *cd;
                    plan.cooldown_overridden = true;
                }
                stop = stop || read_opt_bool( tbl, "stop" ).value_or( false );
            }
        } catch( const std::exception &ex ) {
            detail::report_lua_error( *owner, entry.handler_id, "hook " + std::string( name ), ex.what() );
            continue;
        }
        prev = std::move( returned );
        if( stop ) {
            break;
        }
    }
    return plan;
}

MonsterShearPlan dispatch_monster_shear(
    const Character &actor, const Creature &mon,
    const std::vector<MonsterDropEntry> &default_drops,
    const int default_cooldown_turns )
{
    MonsterShearPlan plan{ true, false, default_drops, default_cooldown_turns };
    constexpr std::string_view name = "on_monster_shear";
    std::map<runtime *, sol::object> previous;
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        auto &prev = previous.try_emplace(
                         owner.get(), sol::make_object( *owner->lua, sol::lua_nil ) ).first->second;
        sol::table payload = init_payload( *owner, name, true, prev );
        payload["character"] = detail::platform_creature_handle( *owner, actor );
        payload["monster"] = detail::platform_creature_handle( *owner, mon );
        payload["drops"] = drops_to_lua( *owner, plan.drops, false );
        payload["cooldown_turns"] = plan.cooldown_turns;

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
            continue;
        }
        sol::object returned = get_returned_object( *owner, res );
        bool stop = false;
        try {
            stop = apply_shear_returned( returned, plan );
        } catch( const std::exception &ex ) {
            detail::report_lua_error( *owner, entry.handler_id, "hook " + std::string( name ), ex.what() );
            continue;
        }
        prev = std::move( returned );
        if( stop ) {
            break;
        }
    }
    return plan;
}

ButcheryHarvestPlan dispatch_butchery_harvest(
    const Character &actor, const item &corpse,
    const std::string_view monster_type_id, const std::string_view action,
    const std::vector<MonsterDropEntry> &default_products )
{
    ButcheryHarvestPlan plan{ true, false, default_products };
    constexpr std::string_view name = "on_butchery_harvest";
    std::map<runtime *, sol::object> previous;
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        auto &prev = previous.try_emplace(
                         owner.get(), sol::make_object( *owner->lua, sol::lua_nil ) ).first->second;
        sol::table payload = init_payload( *owner, name, true, prev );
        payload["character"] = detail::platform_creature_handle( *owner, actor );
        payload["corpse"] = make_callback_item_handle( *owner, corpse );
        payload["monster_type"] = script_game_id( "monster", std::string( monster_type_id ) );
        payload["action"] = std::string( action );
        payload["products"] = drops_to_lua( *owner, plan.products, true );

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
            continue;
        }
        sol::object returned = get_returned_object( *owner, res );
        bool stop = false;
        try {
            stop = apply_butchery_returned( returned, plan );
        } catch( const std::exception &ex ) {
            detail::report_lua_error( *owner, entry.handler_id, "hook " + std::string( name ), ex.what() );
            continue;
        }
        prev = std::move( returned );
        if( stop ) {
            break;
        }
    }
    return plan;
}

MonsterBeforeReproducePlan dispatch_monster_before_reproduce(
    const Creature &mon, const std::int64_t due_turn,
    const std::string_view season, const bool season_match,
    const bool native_will_spawn, const int default_count,
    const int default_next_interval_turns )
{
    MonsterBeforeReproducePlan plan{ native_will_spawn, default_count, default_next_interval_turns };
    constexpr std::string_view name = "on_monster_before_reproduce";
    std::map<runtime *, sol::object> previous;
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        auto &prev = previous.try_emplace(
                         owner.get(), sol::make_object( *owner->lua, sol::lua_nil ) ).first->second;
        sol::table payload = init_payload( *owner, name, true, prev );
        payload["monster"] = detail::platform_creature_handle( *owner, mon );
        payload["due_time"] = script_time_point::from_turn( due_turn, owner.get()->world_runtime );
        payload["season"] = std::string( season );
        payload["season_match"] = season_match;
        payload["native_will_spawn"] = native_will_spawn;
        payload["count"] = plan.count;
        payload["next_interval_turns"] = plan.next_interval_turns;

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
            continue;
        }
        sol::object returned = get_returned_object( *owner, res );
        bool stop = false;
        try {
            if( returned.get_type() == sol::type::boolean ) {
                plan.will_spawn = returned.as<bool>();
                stop = !plan.will_spawn;
            } else if( returned.get_type() == sol::type::table ) {
                const sol::table tbl = returned.as<sol::table>();
                if( const auto allow = read_opt_bool( tbl, "allow" ) ) {
                    plan.will_spawn = *allow;
                }
                if( const auto count = read_opt_int( tbl, "count", 0, max_reproduce_count ) ) {
                    plan.count = *count;
                }
                if( const auto interval = read_opt_int(
                                              tbl, "next_interval_turns", 1, max_reproduce_interval_turns ) ) {
                    plan.next_interval_turns = *interval;
                }
                stop = read_opt_bool( tbl, "stop" ).value_or( false );
            }
        } catch( const std::exception &ex ) {
            detail::report_lua_error( *owner, entry.handler_id, "hook " + std::string( name ), ex.what() );
            continue;
        }
        prev = std::move( returned );
        if( stop ) {
            break;
        }
    }
    return plan;
}

void dispatch_monster_reproduce(
    const Creature &parent,
    const std::vector<const Creature *> &offspring,
    const std::vector<const item *> &eggs,
    const DomainPoint3 position, const std::int64_t due_turn )
{
    constexpr std::string_view name = "on_monster_reproduce";
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        sol::table payload = init_payload(
                                 *owner, name, false, sol::make_object( *owner->lua, sol::lua_nil ) );
        payload["monster"] = detail::platform_creature_handle( *owner, parent );
        sol::table off_tbl = owner->lua->create_table();
        std::size_t idx = 1;
        for( const Creature *child : offspring ) {
            if( child != nullptr ) {
                off_tbl[idx++] = detail::platform_creature_handle( *owner, *child );
            }
        }
        payload["offspring"] = std::move( off_tbl );
        sol::table egg_tbl = owner->lua->create_table();
        idx = 1;
        for( const item *egg : eggs ) {
            if( egg != nullptr && !egg->is_null() ) {
                egg_tbl[idx++] = make_callback_item_handle( *owner, *egg );
            }
        }
        payload["eggs"] = std::move( egg_tbl );
        payload["position"] = make_point_table( *owner, position );
        payload["due_time"] = script_time_point::from_turn( due_turn, owner.get()->world_runtime );

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
        }
    }
}

void dispatch_egg_hatch(
    const item &egg,
    const std::vector<const Creature *> &offspring,
    const DomainPoint3 position )
{
    constexpr std::string_view name = "on_egg_hatch";
    for( const detail::hook_callback_entry &entry : detail::collect_hook_callbacks( name ) ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready || owner->callback_depth >= 16 ) {
            continue;
        }
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        sol::table payload = init_payload(
                                 *owner, name, false, sol::make_object( *owner->lua, sol::lua_nil ) );
        payload["egg"] = make_callback_item_handle( *owner, egg );
        sol::table off_tbl = owner->lua->create_table();
        std::size_t idx = 1;
        for( const Creature *child : offspring ) {
            if( child != nullptr ) {
                off_tbl[idx++] = detail::platform_creature_handle( *owner, *child );
            }
        }
        payload["offspring"] = std::move( off_tbl );
        payload["position"] = make_point_table( *owner, position );

        sol::protected_function callback = handler->second.callback;
        detail::callback_scope scope( *owner );
        const sol::protected_function_result res =
            detail::call_protected_with_traceback( callback, payload );
        if( !res.valid() ) {
            detail::report_callback_error( *owner, entry.handler_id, res, "hook " + std::string( name ) );
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
