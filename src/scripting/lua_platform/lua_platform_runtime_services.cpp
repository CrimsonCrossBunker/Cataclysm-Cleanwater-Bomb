#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/items/item_reload.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "domains/character/character.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_achievements.h"
#include "scripting/lua_platform/lua_platform_activities.h"
#include "scripting/lua_platform/lua_platform_addictions.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_bionics.h"
#include "scripting/lua_platform/lua_platform_camps.h"
#include "scripting/lua_platform/lua_platform_crafting.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_effects.h"
#include "scripting/lua_platform/lua_platform_environment_models.h"
#include "scripting/lua_platform/lua_platform_factions.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hordes.h"
#include "scripting/lua_platform/lua_platform_interaction.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "scripting/lua_platform/lua_platform_magic.h"
#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "scripting/lua_platform/lua_platform_martial_arts.h"
#include "scripting/lua_platform/lua_platform_missions.h"
#include "scripting/lua_platform/lua_platform_mutations.h"
#include "scripting/lua_platform/lua_platform_needs.h"
#include "scripting/lua_platform/lua_platform_npcs.h"
#include "scripting/lua_platform/lua_platform_overmap.h"
#include "scripting/lua_platform/lua_platform_proficiencies.h"
#include "scripting/lua_platform/lua_platform_registry.h"
#include "scripting/lua_platform/lua_platform_skills.h"
#include "scripting/lua_platform/lua_platform_snapshots.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "scripting/lua_platform/lua_platform_space_models.h"
#include "scripting/lua_platform/lua_platform_statistics.h"
#include "scripting/lua_platform/lua_platform_time.h"
#include "scripting/lua_platform/lua_platform_trade.h"
#include "scripting/lua_platform/lua_platform_variables.h"
#include "scripting/lua_platform/lua_platform_vehicles.h"
#include "scripting/lua_platform/lua_platform_vitamins.h"
#include "scripting/lua_platform/lua_platform_weather.h"
#include "scripting/lua_platform/lua_platform_world.h"
#include "scripting/lua_platform/lua_platform_world_info.h"
#include "scripting/lua_platform/lua_platform_world_services.h"
#include "scripting/lua_platform/lua_platform_zones.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "domains/systems/safe_reference.h"
#include "scripting/lua_platform/rt_services/impl.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/calendar.h"

namespace cata::lua_platform
{

using detail::active_world_generation;
using detail::callback_scope;
using detail::report_callback_error;
using detail::require_live_runtime;
using detail::runtime_callback_is_active;
using rt_services_detail::current_platform_mapgen_callback_write_depth;
using rt_services_detail::expand_use_context_text;
using rt_services_detail::get_computer_value;
using rt_services_detail::make_use_context_item_handle;
using rt_services_detail::parse_platform_message_type;
using rt_services_detail::remove_computer_value;
using rt_services_detail::set_computer_value;

namespace
{

struct use_context_data {
    use_context_data() = default;
    use_context_data( const use_context_data & ) = delete;
    use_context_data &operator=( const use_context_data & ) = delete;
    use_context_data( use_context_data && ) = delete;
    use_context_data &operator=( use_context_data && ) = delete;

    std::optional<game_handle> character_reference;
    game_handle item_reference;
    item_location used_item_location;
    tripoint_bub_ms position;
    cata::lua_platform::game_handle_runtime handle_runtime;
    std::size_t world_generation = 0;
    bool active = true;

    void require_active() const {
        if( !active || !handle_runtime.has_live_owner() ||
            world_generation != detail::runtime_world_generation_storage() ) {
            throw std::runtime_error( "stale item-use context" );
        }
    }

    Character *require_character() const {
        require_active();
        if( !character_reference ) {
            return nullptr;
        }
        const native_handle_result<Creature> resolved = character_reference->resolve_creature(
                    handle_runtime, detail::runtime_world_generation_storage() );
        Character *character = resolved ? resolved.value->as_character() : nullptr;
        if( character == nullptr ) {
            throw std::runtime_error( "stale item-use character" );
        }
        return character;
    }

    item &require_item() const {
        require_active();
        const native_handle_result<item> resolved = item_reference.resolve_item(
                    handle_runtime, detail::runtime_world_generation_storage() );
        if( !resolved ) {
            throw std::runtime_error( "stale item-use item: " +
                                      ( resolved.error ? resolved.error->code : "unknown" ) );
        }
        return *resolved.value;
    }

    void message( const std::string &value,
                  const sol::optional<std::string> &type ) const {
        Character *character = require_character();
        if( character == nullptr ) {
            return;
        }
        const game_message_params params( parse_platform_message_type(
                                              type.value_or( "neutral" ), "ItemUseContext:message" ) );
        character->add_msg_if_player( params, value );
    }

    bool require_wielded() const {
        Character *character = require_character();
        if( character == nullptr ) {
            return false;
        }
        const item &used_item = require_item();
        if( character->is_wielding( used_item ) ) {
            return true;
        }
        character->add_msg_if_player( m_info,
                                      to_translation( "You need to wield the %1$s before activating it." ).translated(),
                                      used_item.tname() );
        return false;
    }

    std::string expand_text( std::string text ) const {
        return expand_use_context_text(
                   std::move( text ), require_item(), require_character(),
                   used_item_location, handle_runtime.world_runtime() );
    }

    sol::optional<std::string> player_name() const {
        Character *character = require_character();
        if( character == nullptr ) {
            return {};
        }
        return character->get_name();
    }

    std::string item_id() const {
        return require_item().typeId().str();
    }

    int charges() const {
        return require_item().charges;
    }

    int damage_level() const {
        return require_item().damage_level();
    }

    void transform( const cata::lua_platform::script_game_id &target,
                    const sol::optional<bool> &active_state ) const {
        item &used_item = require_item();
        if( target.kind() != "item" || !target.is_valid() ) {
            throw std::invalid_argument( "ItemUseContext:transform requires a valid GameId<item>" );
        }
        cata::lua_platform::retire_item_handle_identity( used_item );
        used_item.convert( itype_id( target.value() ), used_item_location.carrier() );
        used_item.active = active_state.value_or( false ) ||
                           ccb::domains::items::has_temperature( used_item );
    }

    void set_charges( std::int64_t value ) const {
        item &used_item = require_item();
        if( value < 0 || value > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "item charges are outside the native range" );
        }
        used_item.charges = static_cast<int>( value );
    }

    sol::optional<cata::lua_platform::game_handle> character_handle() const {
        Character *character = require_character();
        if( character == nullptr ) {
            return {};
        }
        const tripoint_abs_ms absolute = character->pos_abs();
        const std::string scope( character->script_actor_kind() == "avatar" ? "avatar" :
                                 character->trade_party_kind() );
        return cata::lua_platform::game_handle::from_creature( *character, {
            scope, character->getID().get_value(),
            absolute.x(), absolute.y(), absolute.z(), {}
        }, handle_runtime, world_generation );
    }

    cata::lua_platform::game_handle item_handle() const {
        return make_use_context_item_handle(
                   require_item(), used_item_location, handle_runtime,
                   world_generation );
    }

    cata::lua_platform::script_tripoint_coord use_position() const {
        require_active();
        return cata::lua_platform::script_tripoint_coord::from_native(
                   coords::origin::reality_bubble, coords::scale::map_square,
                   position.raw() );
    }

    cata::lua_platform::script_tripoint_coord item_position() const {
        require_item();
        return cata::lua_platform::script_tripoint_coord::from_native(
                   coords::origin::abs, coords::scale::map_square,
                   used_item_location.pos_abs().raw() );
    }
};

struct computer_access_context {
    computer_access_context() = default;
    computer_access_context( const computer_access_context & ) = delete;
    computer_access_context &operator=( const computer_access_context & ) = delete;
    computer_access_context( computer_access_context && ) = delete;
    computer_access_context &operator=( computer_access_context && ) = delete;

    safe_reference<computer> terminal_reference;
    cata::lua_platform::game_handle character_reference;
    cata::lua_platform::game_handle_runtime handle_runtime;
    std::size_t world_generation = 0;
    bool active = true;

    void require_active() const {
        if( !active || !terminal_reference || !handle_runtime.has_live_owner() ||
            world_generation != detail::runtime_world_generation_storage() ) {
            throw std::runtime_error( "stale computer access context" );
        }
    }

    computer &require_terminal() const {
        require_active();
        computer *const terminal = terminal_reference.get();
        if( terminal == nullptr ) {
            throw std::runtime_error( "stale computer access terminal" );
        }
        return *terminal;
    }

    Character *resolve_character() const {
        const cata::lua_platform::native_handle_result<Creature> resolved =
            character_reference.resolve_creature(
                handle_runtime, detail::runtime_world_generation_storage() );
        return resolved ? resolved.value->as_character() : nullptr;
    }

    Character &require_character() const {
        require_active();
        Character *const character = resolve_character();
        if( character == nullptr ) {
            throw std::runtime_error( "stale computer access character" );
        }
        return *character;
    }

    bool is_live() const {
        return active && terminal_reference.get() != nullptr &&
               handle_runtime.has_live_owner() &&
               world_generation == detail::runtime_world_generation_storage() &&
               resolve_character() != nullptr;
    }

    void message( const std::string &value ) const {
        require_character().add_msg_if_player( value );
    }

    std::string name() const {
        return require_terminal().name;
    }

    void set_name( const std::string &value ) const {
        computer &terminal = require_terminal();
        if( value.empty() || value.size() > 4096 ||
            value.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "computer name must contain 1 to 4096 non-NUL bytes" );
        }
        terminal.name = value;
    }

    std::string access_denied() const {
        return require_terminal().access_denied;
    }

    void set_access_denied( const std::string &value ) const {
        computer &terminal = require_terminal();
        if( value.size() > 4096 || value.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "computer access-denied text exceeds its native limit" );
        }
        terminal.set_access_denied_msg( value );
    }

    int security() const {
        return require_terminal().security;
    }

    void set_security( const std::int64_t value ) const {
        computer &terminal = require_terminal();
        if( value < -1000000 || value > 1000000 ) {
            throw std::invalid_argument(
                "computer security must be between -1000000 and 1000000" );
        }
        terminal.set_security( static_cast<int>( value ) );
    }

    int alerts() const {
        return require_terminal().alerts;
    }

    void set_alerts( const std::int64_t value ) const {
        computer &terminal = require_terminal();
        if( value < 0 || value > 1000000 ) {
            throw std::invalid_argument(
                "computer alerts must be between 0 and 1000000" );
        }
        terminal.alerts = static_cast<int>( value );
    }

    int mission_id() const {
        return require_terminal().mission_id;
    }

    void set_mission_id( const std::int64_t value ) const {
        computer &terminal = require_terminal();
        if( value < -1 || value > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "computer mission id is outside the native range" );
        }
        terminal.set_mission( static_cast<int>( value ) );
    }

    cata::lua_platform::game_handle character_handle() const {
        Character &character = require_character();
        const tripoint_abs_ms absolute = character.pos_abs();
        const std::string subtype( character.script_actor_kind() == "avatar" ? "avatar" :
                                   character.trade_party_kind() );
        return cata::lua_platform::game_handle::from_creature( character, {
            subtype, character.getID().get_value(),
            absolute.x(), absolute.y(), absolute.z(), {}
        }, handle_runtime, world_generation );
    }

    cata::lua_platform::script_tripoint_coord position() const {
        computer &terminal = require_terminal();
        return cata::lua_platform::script_tripoint_coord::from_native(
                   coords::origin::abs, coords::scale::map_square,
                   terminal.loc.raw() );
    }

    sol::object get_value( sol::this_state state, const std::string &key ) const {
        return get_computer_value( require_terminal(), state, key );
    }

    void set_value( const std::string &key, const sol::object &value ) const {
        require_active();
        set_computer_value( require_terminal(), key, value );
    }

    bool remove_value( const std::string &key ) const {
        return remove_computer_value( require_terminal(), key );
    }
};

class computer_access_context_lease
{
    public:
        explicit computer_access_context_lease( computer_access_context &context ) :
            context_( context ) {}

        computer_access_context_lease( const computer_access_context_lease & ) = delete;
        computer_access_context_lease &operator=( const computer_access_context_lease & ) = delete;

        ~computer_access_context_lease() noexcept {
            context_.active = false;
            context_.terminal_reference = {};
            context_.character_reference = {};
            context_.handle_runtime = {};
            context_.world_generation = 0;
        }

    private:
        computer_access_context &context_;
};

class use_context_lease
{
    public:
        explicit use_context_lease( use_context_data &context ) : context_( context ) {}

        use_context_lease( const use_context_lease & ) = delete;
        use_context_lease &operator=( const use_context_lease & ) = delete;

        ~use_context_lease() noexcept {
            context_.active = false;
            context_.character_reference.reset();
            context_.item_reference = game_handle();
            context_.used_item_location = item_location::nowhere;
        }

    private:
        use_context_data &context_;
};

rt_services_detail::service_install_context make_service_install_context(
    const std::weak_ptr<runtime> &weak )
{
    auto runtime_generation = [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        return owner ? owner->handle_runtime() :
               cata::lua_platform::game_handle_runtime();
    };
    auto world_generation = []() {
        return active_world_generation;
    };
    auto require_read = [weak]() {
        require_live_runtime( weak, "Platform domain services" );
    };
    auto require_write = [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        require_live_runtime( weak, "Platform domain mutations" );
        require_hook_purity( owner.get(), "Platform domain mutation" );
        if( !runtime_callback_is_active( weak ) ) {
            throw std::runtime_error(
                "Platform domain mutations are only available inside a runtime callback" );
        }
        if( current_platform_mapgen_callback_write_depth() > 0 ) {
            throw std::runtime_error(
                "Mapgen callbacks may mutate only through ScriptMapgenContext" );
        }
        cata::lua_platform::bump_item_query_mutation_epoch();
    };
    auto has_callback = [weak]() {
        return runtime_callback_is_active( weak );
    };
    auto random_index = [weak]( const std::size_t count ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( owner ) {
            require_hook_purity( owner.get(), "services.random" );
        }
        if( !owner || !owner->world_is_ready || owner->callback_depth <= 0 ) {
            throw std::runtime_error(
                "Platform gameplay randomness is only available inside a runtime callback" );
        }
        if( count == 0 ) {
            throw std::invalid_argument( "Platform random selection requires a non-empty range" );
        }
        std::uniform_int_distribution<std::size_t> distribution( 0, count - 1 );
        return distribution( owner->random_engine );
    };
    return rt_services_detail::service_install_context{
        weak, std::move( runtime_generation ), std::move( world_generation ),
        std::move( require_read ), std::move( require_write ),
        std::move( has_callback ), std::move( random_index )
    };
}

std::function<void()> make_require_values_guard( const std::weak_ptr<runtime> &weak )
{
    return [weak]() {
        if( weak.expired() ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
    };
}

std::function<bool()> make_has_avatar_death_callback( const std::weak_ptr<runtime> &weak )
{
    return [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        return owner && owner->avatar_death_callback;
    };
}

} // namespace

std::optional<int> invoke_use_handler( std::string_view mod_id,
                                       std::string_view handler_id,
                                       Character *character, item &used_item,
                                       map *here, const tripoint_bub_ms &position )
{
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        if( character != nullptr ) {
            character->add_msg_if_player(
                to_translation( "Lua-first Mod runtime is not ready." ).translated() );
        } else {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first item handler '" << mod_id << ':'
                                        << handler_id << "' runtime is not ready";
        }
        return std::nullopt;
    }
    if( owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first item handler recursion limit reached for '"
                                    << mod_id << ':' << handler_id << "'";
        return std::nullopt;
    }
    const auto handler = owner->handlers.find( std::string( handler_id ) );
    if( handler == owner->handlers.end() ) {
        if( character != nullptr ) {
            character->add_msg_if_player(
                to_translation( "Lua-first item handler is no longer registered." ).translated() );
        } else {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first item handler '" << mod_id << ':'
                                        << handler_id << "' is no longer registered";
        }
        return std::nullopt;
    }
    if( character == nullptr && here == nullptr ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first item handler '" << mod_id << ':'
                                    << handler_id << "' has no native map context";
        return std::nullopt;
    }
    auto context = std::make_shared<use_context_data>();
    context->used_item_location = character != nullptr ?
                                  item_location( *character, &used_item ) :
                                  item_location( map_cursor( here, position ), &used_item );
    if( character == nullptr && !context->used_item_location ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first item handler '" << mod_id << ':'
                                    << handler_id << "' has no native item location";
        return std::nullopt;
    }
    context->position = position;
    context->handle_runtime = owner->handle_runtime();
    context->world_generation = detail::runtime_world_generation_storage();
    game_handle_locator item_locator;
    item_locator.scope = "platform_item_use_item";
    context->item_reference = game_handle::from_item(
                                  used_item, std::move( item_locator ),
                                  context->handle_runtime, context->world_generation );
    if( character != nullptr ) {
        context->character_reference = detail::platform_creature_handle( *owner, *character );
    }
    use_context_lease context_lease( *context );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner, character );
    const sol::protected_function_result result = callback( context );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return std::nullopt;
    }
    if( result.return_count() == 0 ) {
        return 0;
    }
    const sol::object returned = result.get<sol::object>();
    if( returned.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    if( returned.get_type() != sol::type::number || !returned.is<lua_Integer>() ) {
        ccb::sim::messages::push(
            owner->world_runtime, m_bad,
            to_translation( "Lua-first item handler must return an integer or nil." ).translated() );
        return std::nullopt;
    }
    const lua_Integer native_result = returned.as<lua_Integer>();
    if( native_result < std::numeric_limits<int>::min() ||
        native_result > std::numeric_limits<int>::max() ) {
        ccb::sim::messages::push(
            owner->world_runtime, m_bad,
            to_translation( "Lua-first item handler result is outside the native range." ).translated() );
        return std::nullopt;
    }
    if( native_result != 0 ) {
        if( !context->item_reference.resolve_item(
                context->handle_runtime, detail::runtime_world_generation_storage() ) ) {
            // The callback consumed, moved or replaced the Item itself. The native
            // caller must not apply a returned charge count to its old pointer.
            return 0;
        }
        if( context->character_reference && !context->character_reference->resolve_creature(
                context->handle_runtime, detail::runtime_world_generation_storage() ) ) {
            return 0;
        }
    }
    return static_cast<int>( native_result );
}

std::optional<bool> invoke_computer_access_handler(
    computer &terminal, Character &character )
{
    if( !terminal.has_platform_access_handler() ) {
        return std::nullopt;
    }
    const std::string mod_id = terminal.platform_access_mod();
    const std::string handler_id = terminal.platform_access_handler();
    const std::shared_ptr<runtime> owner = detail::find_active_runtime( mod_id );
    if( !owner || !owner->world_is_ready ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first computer runtime unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return false;
    }
    const auto handler = owner->handlers.find( handler_id );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first computer handler unavailable for '"
                                    << mod_id << ':' << handler_id << "'";
        return false;
    }

    auto context = std::make_shared<computer_access_context>();
    context->handle_runtime = owner->handle_runtime();
    context->world_generation = detail::runtime_world_generation_storage();
    context->terminal_reference = terminal.get_safe_reference();
    context->character_reference = detail::platform_creature_handle( *owner, character );
    computer_access_context_lease lease( *context );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( *owner );
    const sol::protected_function_result result = callback( context );
    if( !result.valid() ) {
        report_callback_error( *owner, handler_id, result );
        return false;
    }
    if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
        return false;
    }
    if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first computer handler '"
                                    << mod_id << ':' << handler_id
                                    << "' must return nil or exactly one boolean";
        return false;
    }
    const bool allowed = result.get<bool>();
    if( !allowed ) {
        return false;
    }
    if( !owner->world_is_ready || !context->is_live() ) {
        return false;
    }
    return true;
}

// Keep the Platform service registration table together for contract extraction.
// NOLINTNEXTLINE(readability-function-size)
void install_runtime_api( const std::shared_ptr<runtime> &value,
                          sol::state &lua, sol::table &ccb )
{
    value->content.install_lua_api( lua, ccb, value );
    cata::lua_platform::install_script_mapgen_context_api( lua );

    ccb.new_usertype<use_context_data>(
        "ItemUseContext", sol::no_constructor,
        "message", &use_context_data::message,
        "require_wielded", &use_context_data::require_wielded,
        "expand_text", &use_context_data::expand_text,
        "transform", &use_context_data::transform,
        "player_name", sol::property( &use_context_data::player_name ),
        "item_id", sol::property( &use_context_data::item_id ),
        "character", sol::property( &use_context_data::character_handle ),
        "item", sol::property( &use_context_data::item_handle ),
        "position", sol::property( &use_context_data::use_position ),
        "item_position", sol::property( &use_context_data::item_position ),
        "damage_level", sol::property( &use_context_data::damage_level ),
        "charges", sol::property( &use_context_data::charges,
                                  &use_context_data::set_charges ) );
    ccb.new_usertype<computer_access_context>(
        "ComputerAccessContext", sol::no_constructor,
        "message", &computer_access_context::message,
        "name", sol::property( &computer_access_context::name,
                               &computer_access_context::set_name ),
        "access_denied", sol::property( &computer_access_context::access_denied,
                                        &computer_access_context::set_access_denied ),
        "security", sol::property( &computer_access_context::security,
                                   &computer_access_context::set_security ),
        "alerts", sol::property( &computer_access_context::alerts,
                                 &computer_access_context::set_alerts ),
        "mission_id", sol::property( &computer_access_context::mission_id,
                                     &computer_access_context::set_mission_id ),
        "character", sol::property( &computer_access_context::character_handle ),
        "position", sol::property( &computer_access_context::position ),
        "get_value", &computer_access_context::get_value,
        "set_value", &computer_access_context::set_value,
        "remove_value", &computer_access_context::remove_value );
    detail::install_runtime_dialogue_presentation_api( value, lua, ccb );
    detail::install_runtime_callback_api( value, lua, ccb );
    detail::install_runtime_state_task_api( value, lua, ccb );

    // Platform installs the domain-shaped services directly into its one
    // authoring contract. No legacy global table or compatibility namespace is
    // created.
    const std::weak_ptr<runtime> weak = value;
    sol::table services = lua.create_table();
    const rt_services_detail::service_install_context ctx =
        make_service_install_context( weak );
    const auto &rt = ctx.runtime_generation;
    const auto &wg = ctx.world_generation;
    const auto &rd = ctx.require_read;
    const auto &wr = ctx.require_write;

    rt_services_detail::install_services_core( lua, services, ctx );
    cata::lua_platform::install_mapgen_service_api( services, rt, wg, rd, wr );
    const auto current_time = [weak]() {
        const std::shared_ptr<runtime> owner = weak.lock();
        return calendar::now( owner ? owner->world_runtime : nullptr );
    };
    const auto world_runtime = [weak]() -> ccb::sim::WorldRuntime * {
        const std::shared_ptr<runtime> owner = weak.lock();
        return owner ? owner->world_runtime : nullptr;
    };
    cata::lua_platform::install_value_type_api(
        lua, services, make_require_values_guard( weak ), current_time, world_runtime );
    cata::lua_platform::install_registry_api( lua, services, rd, rd );
    cata::lua_platform::install_time_api( services, rd, wr, world_runtime );
    cata::lua_platform::install_game_handle_api( lua, services, rt, wg, rd );
    cata::lua_platform::install_creature_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_effect_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_bionic_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_mutation_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_skill_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_proficiency_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_vitamin_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_addiction_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_need_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_activity_api( services, rt, wg, rd, wr, ctx.has_callback );
    cata::lua_platform::install_martial_art_api( services, rt, wg, rd, wr );
    rt_services_detail::install_services_character_extras( lua, services, ctx );
    cata::lua_platform::install_vehicle_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_npc_api( services, rt, wg, rd, wr, runtime_npc_identity_changed );
    cata::lua_platform::install_trade_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_magic_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_mission_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_horde_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_world_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_map_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_item_api( services, rt, wg, rd, wr, current_time );
    cata::lua_platform::install_zone_api( lua, services, rt, wg, rd, wr );
    cata::lua_platform::install_achievement_api(
        services, rd, wr, current_time, world_runtime );
    cata::lua_platform::install_statistics_api( services, rd, world_runtime );
    cata::lua_platform::install_faction_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_camp_api( services, rt, wg, rd, wr );
    cata::lua_platform::install_weather_api( services, rd, wr, world_runtime );
    cata::lua_platform::install_environment_models_api( services, rd );
    cata::lua_platform::install_space_models_api( services, rd );
    cata::lua_platform::install_crafting_api( services, rt, wg, rd, wr );
    rt_services_detail::install_services_world_extras( services, ctx );
    cata::lua_platform::install_overmap_api( services, rt, wg, rd, wr, ctx.random_index );
    cata::lua_platform::install_snapshot_api( services, rt, wg, rd, current_time );
    cata::lua_platform::install_world_info_api(
        services, rd, wr, ctx.has_callback, world_runtime );
    rt_services_detail::install_services_text_random( lua, services, ctx );
    rt_services_detail::install_services_gameplay_events( lua, services, ctx );
    cata::lua_platform::install_game_interaction_api(
        services, wr, ctx.has_callback, world_runtime );
    rt_services_detail::install_services_sound_extras( services, ctx );
    cata::lua_platform::install_game_world_service_api(
        services, rt, wg, rd, wr, wr, ctx.has_callback,
        make_has_avatar_death_callback( weak ) );
    cata::lua_platform::install_variable_api( services, rt, wg, rd, wr, ctx.has_callback );
    ccb["services"] = std::move( services );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
