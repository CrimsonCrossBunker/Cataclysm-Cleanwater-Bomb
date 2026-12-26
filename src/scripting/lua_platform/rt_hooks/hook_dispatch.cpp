#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/math_parser_diag_value.h"
#include "scripting/lua_platform/lua_error_reporter.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include <unordered_map>

namespace cata::lua_platform::detail
{

static std::optional<bool> platform_hook_bool( const sol::table &table, const char *name )
{
    const sol::object value = table.raw_get<sol::object>( name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( value.get_type() != sol::type::boolean ) {
        throw std::invalid_argument( std::string( "Platform hook result '" ) + name +
                                     "' must be boolean" );
    }
    return value.as<bool>();
}

static std::optional<std::string> platform_hook_string( const sol::table &table,
        const char *name, const std::size_t maximum )
{
    const sol::object value = table.raw_get<sol::object>( name );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( value.get_type() != sol::type::string ) {
        throw std::invalid_argument( std::string( "Platform hook result '" ) + name +
                                     "' must be a string" );
    }
    std::string result = value.as<std::string>();
    if( result.size() > maximum ) {
        throw std::invalid_argument( std::string( "Platform hook result '" ) + name +
                                     "' is too large" );
    }
    return result;
}

namespace
{
void parse_hook_results_array( const sol::table &table,
                               cata::lua_platform::native_hook_result &aggregate,
                               const bool shared_results )
{
    const sol::object raw = table.raw_get<sol::object>( "results" );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument( "Platform hook result 'results' must be a table" );
    }
    const sol::table values = raw.as<sol::table>();
    const std::size_t value_count = checked_dense_array(
                                        values, "Platform hook result strings", 0,
                                        shared_results ? 256 : 64 );
    std::vector<std::string> parsed;
    parsed.reserve( value_count );
    for( std::size_t index = 1; index <= value_count; ++index ) {
        const sol::object entry = values.raw_get<sol::object>( index );
        if( entry.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "Platform hook result string lists may only contain strings" );
        }
        const std::string text = entry.as<std::string>();
        if( text.empty() || text.size() > 512 ) {
            throw std::invalid_argument( "Platform hook result string is invalid" );
        }
        if( std::find( parsed.begin(), parsed.end(), text ) == parsed.end() ) {
            parsed.push_back( text );
        }
    }
    if( shared_results ) {
        aggregate.results = std::move( parsed );
    } else {
        for( std::string &text : parsed ) {
            if( std::find( aggregate.results.begin(), aggregate.results.end(), text ) ==
                aggregate.results.end() ) {
                aggregate.results.push_back( std::move( text ) );
            }
        }
    }
    if( aggregate.results.size() > 256 ) {
        throw std::invalid_argument( "Platform hook aggregate has too many strings" );
    }
}

void parse_hook_menu_entries( const sol::table &table,
                              cata::lua_platform::native_hook_result &aggregate )
{
    const sol::object raw = table.raw_get<sol::object>( "entries" );
    if( !raw.valid() || raw.get_type() == sol::type::nil ) {
        return;
    }
    if( raw.get_type() != sol::type::table ) {
        throw std::invalid_argument( "Platform hook result 'entries' must be a table" );
    }
    const sol::table entries = raw.as<sol::table>();
    const std::size_t entry_count = checked_dense_array(
                                        entries, "Platform hook menu entries", 0, 64 );
    if( aggregate.menu_entries.size() + entry_count > 128 ) {
        throw std::invalid_argument( "Platform hook result has too many menu entries" );
    }
    std::set<std::string> known_ids;
    for( const cata::lua_platform::native_menu_entry &entry : aggregate.menu_entries ) {
        known_ids.insert( entry.id );
    }
    for( std::size_t index = 1; index <= entry_count; ++index ) {
        const sol::object raw_entry = entries.raw_get<sol::object>( index );
        if( raw_entry.get_type() != sol::type::table ) {
            throw std::invalid_argument( "Platform hook menu entries must be tables" );
        }
        const sol::table entry = raw_entry.as<sol::table>();
        cata::lua_platform::native_menu_entry native;
        native.id = entry.get_or( "id", std::string() );
        native.label = entry.get_or( "label", std::string() );
        native.enabled = entry.get_or( "enabled", true );
        if( native.id.empty() || native.label.empty() ||
            native.id.size() > 96 || native.label.size() > 512 ) {
            throw std::invalid_argument( "Platform hook menu entry is invalid" );
        }
        if( known_ids.insert( native.id ).second ) {
            aggregate.menu_entries.push_back( std::move( native ) );
        }
    }
}
} // namespace

void apply_platform_hook_table( const std::string_view name, const sol::table &table,
                                cata::lua_platform::native_hook_result &aggregate,
                                bool &stop, const bool shared_results )
{
    using cata::lua_platform::native_hook_supports_result_field;
    if( native_hook_supports_result_field( name, "allow" ) ) {
        std::optional<bool> allow = platform_hook_bool( table, "allow" );
        if( !allow ) {
            allow = platform_hook_bool( table, "allowed" );
        }
        if( allow ) {
            aggregate.allowed = aggregate.allowed && *allow;
            stop = stop || !*allow;
        }
    }
    if( native_hook_supports_result_field( name, "handled" ) ) {
        if( const std::optional<bool> handled = platform_hook_bool( table, "handled" ) ) {
            aggregate.handled = aggregate.handled || *handled;
        }
    }
    if( native_hook_supports_result_field( name, "text" ) ) {
        if( const std::optional<std::string> text =
                platform_hook_string( table, "text", 32768 ) ) {
            if( shared_results ) {
                aggregate.text = *text;
            } else if( !text->empty() ) {
                if( aggregate.text.size() + ( aggregate.text.empty() ? 0 : 1 ) +
                    text->size() > 32768 ) {
                    throw std::invalid_argument(
                        "Platform hook aggregate text exceeds 32768 bytes" );
                }
                if( !aggregate.text.empty() ) {
                    aggregate.text.push_back( '\n' );
                }
                aggregate.text += *text;
            }
        }
    }
    if( native_hook_supports_result_field( name, "result" ) ) {
        if( std::optional<std::string> result =
                platform_hook_string( table, "result", 512 ) ) {
            aggregate.result = std::move( result );
        }
    }
    if( native_hook_supports_result_field( name, "results" ) ) {
        parse_hook_results_array( table, aggregate, shared_results );
    }
    if( native_hook_supports_result_field( name, "entries" ) ) {
        parse_hook_menu_entries( table, aggregate );
    }
    stop = stop || platform_hook_bool( table, "stop" ).value_or( false );
}

void dispatch_platform_event( ccb::sim::WorldRuntime *world,
                              const cata::event &event, const item *event_item,
                              const talker *alpha_actor,
                              const talker *beta_actor,
                              const damage_event_participants *damage )
{
    if( world == nullptr || event.type() == event_type::num_event_types ) {
        return;
    }
    const std::string event_name = "game:" + io::enum_to_string( event.type() );
    const bool has_subscriber = std::any_of(
                                    active_runtime_values().begin(), active_runtime_values().end(),
    [&event_name]( const std::shared_ptr<runtime> &owner ) {
        return owner && owner->world_is_ready &&
               owner->subscriptions.find( event_name ) != owner->subscriptions.end();
    } );
    if( !has_subscriber ) {
        return;
    }
    if( current_platform_event_dispatch_depth( world ) >= 16 ) {
        DebugLog( D_WARNING, D_MAIN ) << "Lua-first global event recursion limit reached for '"
                                      << event_name << "'";
        return;
    }
    platform_event_dispatch_scope event_scope( world );
    const std::map<std::string, Character *> characters = damage ?
            std::map<std::string, Character *>() : platform_event_characters( world, event );
    struct pending_callback {
        std::shared_ptr<runtime> owner;
        std::string handler_id;
        sol::object payload;
    };
    std::vector<pending_callback> pending;
    for( const std::shared_ptr<runtime> &owner : active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        const auto subscription = owner->subscriptions.find( event_name );
        if( subscription == owner->subscriptions.end() ) {
            continue;
        }
        if( owner->callback_depth >= 16 ) {
            report_lua_error( *owner, event_name, "event", "event recursion limit reached" );
            continue;
        }
        const std::vector<std::string> handler_ids = subscription->second;
        for( const std::string &handler_id : handler_ids ) {
            if( damage ) {
                pending.push_back( { owner, handler_id, {} } );
            } else {
                try {
                    pending.push_back( {
                        owner,
                        handler_id,
                        sol::make_object(
                            *owner->lua, event_to_lua( *owner, event, characters,
                                                       event_item, alpha_actor,
                                                       beta_actor ) )
                    } );
                } catch( const std::exception &exception ) {
                    report_lua_error( *owner, handler_id, "event_payload " + event_name,
                                      exception.what() );
                }
            }
        }
    }
    for( const pending_callback &callback : pending ) {
        runtime &owner = *callback.owner;
        if( !damage ) {
            dispatch_event_handler( owner, event_name, callback.handler_id, callback.payload );
            continue;
        }
        // An earlier subscriber or Lua handler can invalidate either actor.
        // Keep the data, but never resolve the old character ID a second time.
        const std::shared_ptr<const game_handle_runtime_owner> handle_owner =
            owner.game_handle_owner;
        Character *const dmg_target = damage->target();
        const bool fatal_damage_target = dmg_target != nullptr && dmg_target->is_dead_state();
        const Creature *const previous_fatal =
            ( fatal_damage_target && handle_owner )
            ? handle_owner->active_fatal_creature() : nullptr;
        if( fatal_damage_target && handle_owner ) {
            handle_owner->set_active_fatal_creature( dmg_target );
        }
        const on_out_of_scope restore_fatal( [fatal_damage_target, &handle_owner, previous_fatal]() {
            if( fatal_damage_target && handle_owner ) {
                handle_owner->set_active_fatal_creature( previous_fatal );
            }
        } );
        sol::object payload;
        try {
            payload = sol::make_object( *owner.lua, event_to_lua( owner, event, characters,
                                        nullptr, nullptr, nullptr, damage ) );
        } catch( const std::exception &exception ) {
            report_lua_error( owner, callback.handler_id, "event_payload " + event_name,
                              exception.what() );
            continue;
        }
        dispatch_event_handler( owner, event_name, callback.handler_id, payload,
                                /*cancellable=*/false, /*explicit_character=*/true );
    }
}

namespace
{
class platform_event_bridge : public event_subscriber
{
    public:
        explicit platform_event_bridge( ccb::sim::WorldRuntime *world )
            : world_( world ) {}

        void notify( const cata::event &event ) override {
            dispatch_platform_event( world_, event, nullptr, nullptr, nullptr );
        }

        void notify( const cata::event &event, std::unique_ptr<talker> alpha_actor,
                     std::unique_ptr<talker> beta_actor ) override {
            dispatch_platform_event(
                world_, event, platform_event_item( event, beta_actor.get() ),
                alpha_actor.get(), beta_actor.get() );
        }

        void notify_character_damage( const cata::event &event,
                                      const damage_event_participants &participants ) override {
            dispatch_platform_event( world_, event, nullptr, nullptr, nullptr, &participants );
        }

    private:
        ccb::sim::WorldRuntime *world_ = nullptr;
};

struct event_bridge_slot {
    ccb::sim::OpaqueMutex mutex;
    std::unique_ptr<platform_event_bridge> subscriber;

    void reset() {
        std::unique_ptr<platform_event_bridge> retired;
        {
            ccb::sim::OpaqueLock lock( mutex );
            retired = std::move( subscriber );
        }
        // Destroy event_subscriber outside the slot mutex so bus
        // unsubscription cannot trigger lock inversion.
        retired.reset();
    }

    ~event_bridge_slot() {
        reset();
    }
};

struct active_event_bridge_registry {
    ccb::sim::OpaqueMutex mutex;
    // Keyed by monotonic WorldRuntime::instance_id() so allocator reuse never
    // aliases a destroyed world's event bridge entry.
    std::unordered_map<std::uint64_t, std::weak_ptr<event_bridge_slot>> by_instance_id;
};

active_event_bridge_registry &event_bridges()
{
    static active_event_bridge_registry instance;
    return instance;
}
} // namespace

void start_runtime_event_bridge( ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->events() == nullptr ) {
        return;
    }
    const std::uint64_t world_id = world->instance_id();
    std::shared_ptr<event_bridge_slot> slot = std::static_pointer_cast<event_bridge_slot>(
                world->domain_slot( ccb::sim::WorldDomainSlot::lua_event_bridge ) );
    if( !slot ) {
        slot = std::make_shared<event_bridge_slot>();
        world->set_domain_slot( ccb::sim::WorldDomainSlot::lua_event_bridge, slot );
        world->register_destroy_hook( []( const std::uint64_t destroyed_id ) {
            ccb::sim::OpaqueLock lock( event_bridges().mutex );
            event_bridges().by_instance_id.erase( destroyed_id );
        } );
    }
    {
        ccb::sim::OpaqueLock slot_lock( slot->mutex );
        if( !slot->subscriber ) {
            std::unique_ptr<platform_event_bridge> created =
                std::make_unique<platform_event_bridge>( world );
            world->events()->subscribe( created.get() );
            slot->subscriber = std::move( created );
        }
    }
    ccb::sim::OpaqueLock reg_lock( event_bridges().mutex );
    event_bridges().by_instance_id[world_id] = slot;
}

void stop_runtime_event_bridge( ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr ) {
        const std::uint64_t world_id = world->instance_id();
        std::shared_ptr<event_bridge_slot> slot = std::static_pointer_cast<event_bridge_slot>(
                    world->domain_slot( ccb::sim::WorldDomainSlot::lua_event_bridge ) );
        {
            ccb::sim::OpaqueLock lock( event_bridges().mutex );
            event_bridges().by_instance_id.erase( world_id );
        }
        if( slot ) {
            slot->reset();
            world->set_domain_slot( ccb::sim::WorldDomainSlot::lua_event_bridge, nullptr );
        }
        return;
    }
    std::vector<std::shared_ptr<event_bridge_slot>> retired;
    {
        ccb::sim::OpaqueLock lock( event_bridges().mutex );
        retired.reserve( event_bridges().by_instance_id.size() );
        for( auto &[instance_id, weak_slot] : event_bridges().by_instance_id ) {
            static_cast<void>( instance_id );
            if( std::shared_ptr<event_bridge_slot> slot = weak_slot.lock() ) {
                retired.push_back( std::move( slot ) );
            }
        }
        event_bridges().by_instance_id.clear();
    }
    for( const std::shared_ptr<event_bridge_slot> &slot : retired ) {
        if( slot ) {
            slot->reset();
        }
    }
}

} // namespace cata::lua_platform::detail

namespace cata::lua_platform
{

using detail::apply_platform_hook_table;
using detail::callback_scope;
using detail::persistent_item_hint;
using detail::persistent_task_item_hint;
using detail::platform_callback_payload;
using detail::platform_callback_talker_to_lua;
using detail::platform_creature_handle;
using detail::platform_event_character;
using detail::platform_item_handle;
using detail::platform_talker_to_lua;
using detail::platform_vehicle_handle;
using detail::report_callback_error;

bool has_runtime_hook( const std::string_view name )
{
    return std::any_of( detail::active_runtime_values().begin(), detail::active_runtime_values().end(),
    [name]( const std::shared_ptr<runtime> &owner ) {
        if( !owner || !owner->world_is_ready ) {
            return false;
        }
        const auto found = owner->hooks.find( std::string( name ) );
        return found != owner->hooks.end() && !found->second.empty();
    } );
}

namespace detail
{
std::vector<hook_callback_entry> collect_hook_callbacks( const std::string_view name )
{
    std::vector<hook_callback_entry> callbacks;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready ) {
            continue;
        }
        const auto subscription = owner->hooks.find( std::string( name ) );
        if( subscription == owner->hooks.end() ) {
            continue;
        }
        for( const runtime::hook_subscription &entry : subscription->second ) {
            callbacks.push_back( { owner, entry.handler_id, entry.priority } );
        }
    }
    std::stable_sort( callbacks.begin(), callbacks.end(),
    []( const hook_callback_entry & lhs, const hook_callback_entry & rhs ) {
        return lhs.priority > rhs.priority;
    } );
    return callbacks;
}
} // namespace detail

namespace
{
sol::table snapshot_dead_monster_vars(
    runtime &owner, const cata::lua_platform::native_callback_arguments &arguments )
{
    sol::state_view lua( owner.lua->lua_state() );
    sol::table vars = owner.lua->create_table();
    for( const cata::lua_platform::native_callback_argument &arg : arguments ) {
        if( arg.name != "monster" ) {
            continue;
        }
        const auto *entity = std::get_if<cata::lua_platform::native_callback_entity>(
                                 &arg.value.storage() );
        const Creature *dead = entity != nullptr ? entity->creature_reference().get() : nullptr;
        if( dead == nullptr ) {
            break;
        }
        std::size_t copied = 0;
        for( const auto &[k, v] : const_cast<Creature *>( dead )->get_values() ) {
            if( copied >= 256 ) {
                break;
            }
            try {
                vars[k] = script_diag_value_to_lua( lua, v, "on_mon_death monster_vars" );
                ++copied;
            } catch( const std::exception & ) {
                // Skip values that cannot be represented within Lua snapshot limits.
            }
        }
        break;
    }
    return vars;
}

sol::table build_shared_hook_table( runtime &owner,
                                    const cata::lua_platform::native_hook_result &aggregate )
{
    sol::table shared = owner.lua->create_table();
    shared["allowed"] = aggregate.allowed;
    shared["handled"] = aggregate.handled;
    shared["text"] = aggregate.text;
    if( aggregate.result ) {
        shared["result"] = *aggregate.result;
    }
    sol::table strings = owner.lua->create_table();
    for( std::size_t index = 0; index < aggregate.results.size(); ++index ) {
        strings[index + 1] = aggregate.results[index];
    }
    shared["results"] = std::move( strings );
    return shared;
}

bool apply_hook_returned_object( const std::string_view name, const runtime &owner,
                                 const std::string &handler_id, const sol::object &returned,
                                 cata::lua_platform::native_hook_result &candidate, bool &stop )
{
    if( returned.get_type() == sol::type::boolean ) {
        if( !cata::lua_platform::native_hook_supports_result_field( name, "allow" ) ) {
            detail::report_lua_error( owner, handler_id, "hook " + std::string( name ),
                                      "signal hook ignored a boolean result" );
        } else {
            const bool allowed = returned.as<bool>();
            candidate.allowed = candidate.allowed && allowed;
            stop = stop || !allowed;
        }
        return true;
    }
    if( returned.get_type() == sol::type::string &&
        cata::lua_platform::native_hook_supports_result_field( name, "result" ) ) {
        const std::string replacement = returned.as<std::string>();
        if( replacement.size() > 512 ) {
            detail::report_lua_error( owner, handler_id, "hook " + std::string( name ),
                                      "native hook result exceeds 512 bytes" );
            return false;
        }
        candidate.result = replacement;
        return true;
    }
    if( returned.get_type() == sol::type::table ) {
        try {
            apply_platform_hook_table( name, returned.as<sol::table>(), candidate, stop, false );
            return true;
        } catch( const std::exception &exception ) {
            detail::report_lua_error( owner, handler_id, "hook " + std::string( name ),
                                      std::string( "returned invalid data: " ) + exception.what() );
            return false;
        }
    }
    if( returned.get_type() != sol::type::nil ) {
        detail::report_lua_error( owner, handler_id, "hook " + std::string( name ),
                                  "must return nil, boolean, string, or table" );
        return false;
    }
    return true;
}
} // namespace

cata::lua_platform::native_hook_result dispatch_runtime_hook(
    const std::string_view name,
    const cata::lua_platform::native_callback_arguments &arguments,
    const cata::lua_platform::native_hook_result &initial )
{
    cata::lua_platform::native_hook_result aggregate = initial;
    if( cata::lua_platform::native_hook_supports_result_field( name, "allow" ) &&
        !aggregate.allowed ) {
        return aggregate;
    }
    const Creature *fatal_creature = nullptr;
    if( name == "on_avatar_fatal" || name == "on_npc_fatal" ) {
        for( const cata::lua_platform::native_callback_argument &arg : arguments ) {
            if( arg.name == "character" ) {
                if( const auto *entity = std::get_if<cata::lua_platform::native_callback_entity>(
                                             &arg.value.storage() ) ) {
                    fatal_creature = entity->creature_reference().get();
                }
                break;
            }
        }
    }
    const std::vector<detail::hook_callback_entry> callbacks = detail::collect_hook_callbacks( name );
    std::map<runtime *, sol::object> previous_values;
    for( const detail::hook_callback_entry &entry : callbacks ) {
        const std::shared_ptr<runtime> &owner = entry.owner;
        if( !owner->world_is_ready ) {
            continue;
        }
        auto previous_entry = previous_values.try_emplace(
                                  owner.get(), sol::make_object( *owner->lua, sol::lua_nil ) );
        sol::object &previous = previous_entry.first->second;
        const auto handler = owner->handlers.find( entry.handler_id );
        if( handler == owner->handlers.end() ) {
            continue;
        }
        if( owner->callback_depth >= 16 ) {
            detail::report_lua_error( *owner, name, "hook", "native hook recursion limit reached" );
            continue;
        }
        sol::table payload = platform_callback_payload( *owner, arguments );
        payload["hook"] = std::string( name );
        payload["cancellable"] =
            cata::lua_platform::native_hook_supports_result_field( name, "allow" );
        if( name == "on_mon_death" ) {
            payload["monster_vars"] = snapshot_dead_monster_vars( *owner, arguments );
        }
        sol::table shared = build_shared_hook_table( *owner, aggregate );
        payload["results"] = shared;
        payload["prev"] = previous;

        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        const Creature *const previous_fatal =
            ( fatal_creature != nullptr && owner->game_handle_owner )
            ? owner->game_handle_owner->active_fatal_creature() : nullptr;
        if( fatal_creature != nullptr && owner->game_handle_owner ) {
            owner->game_handle_owner->set_active_fatal_creature( fatal_creature );
        }
        const on_out_of_scope restore_fatal( [fatal_creature, &owner, previous_fatal]() {
            if( fatal_creature != nullptr && owner->game_handle_owner ) {
                owner->game_handle_owner->set_active_fatal_creature( previous_fatal );
            }
        } );
        const char *actor_field = name == "on_player_try_move" ? "player" :
                                  name == "on_npc_try_move" ? "npc" : "character";
        if( const sol::optional<game_handle> character = payload[actor_field] ) {
            owner->callback_character = *character;
        }
        const sol::protected_function_result result =
            detail::call_protected_with_traceback( callback, payload );
        if( !result.valid() ) {
            report_callback_error( *owner, entry.handler_id, result, "hook " + std::string( name ) );
            continue;
        }
        bool stop = false;
        cata::lua_platform::native_hook_result candidate = aggregate;
        try {
            apply_platform_hook_table( name, shared, candidate, stop, true );
        } catch( const std::exception &exception ) {
            detail::report_lua_error( *owner, entry.handler_id, "hook " + std::string( name ),
                                      std::string( "mutated invalid shared results: " ) + exception.what() );
            continue;
        }
        sol::object returned = result.return_count() > 0
                               ? result.get<sol::object>()
                               : sol::make_object( *owner->lua, sol::lua_nil );
        if( !apply_hook_returned_object( name, *owner, entry.handler_id, returned, candidate, stop ) ) {
            continue;
        }
        aggregate = std::move( candidate );
        previous = std::move( returned );
        if( stop ) {
            return aggregate;
        }
    }
    return aggregate;
}

void on_restored_avatar_event( const cata::event &event )
{
    ccb::sim::WorldRuntime *world = nullptr;
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( owner && owner->world_runtime != nullptr ) {
            world = owner->world_runtime;
            break;
        }
    }
    detail::dispatch_platform_event( world, event, nullptr, nullptr, nullptr );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
