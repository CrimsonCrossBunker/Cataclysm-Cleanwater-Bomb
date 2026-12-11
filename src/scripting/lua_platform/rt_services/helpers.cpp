#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "domains/character/character.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/items/item_location.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/output_text.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::rt_services_detail
{

void require_translation_text( const std::string_view text )
{
    if( text.find( '\0' ) != std::string::npos ) {
        throw std::runtime_error( "translation text and context must not contain NUL" );
    }
}

game_message_type parse_platform_message_type( const std::string_view name,
        const std::string_view api_name )
{
    if( name == "good" ) {
        return m_good;
    }
    if( name == "bad" ) {
        return m_bad;
    }
    if( name == "mixed" ) {
        return m_mixed;
    }
    if( name == "warning" ) {
        return m_warning;
    }
    if( name == "info" ) {
        return m_info;
    }
    if( name == "neutral" ) {
        return m_neutral;
    }
    if( name == "debug" ) {
        return m_debug;
    }
    if( name == "headshot" ) {
        return m_headshot;
    }
    if( name == "critical" ) {
        return m_critical;
    }
    if( name == "grazing" ) {
        return m_grazing;
    }
    throw std::invalid_argument(
        std::string( api_name ) + " received unknown message type '" +
        std::string( name ) + "'" );
}

std::size_t require_dense_array( const sol::table &values,
                                 const std::string_view description,
                                 const std::size_t minimum,
                                 const std::size_t maximum )
{
    return detail::checked_dense_array(
               values, description, minimum, maximum );
}

std::uint64_t fnv1a( const std::string_view value,
                     std::uint64_t state )
{
    for( const unsigned char byte : value ) {
        state ^= byte;
        state *= 1099511628211ULL;
    }
    return state;
}

void hash_part( std::uint64_t &state, const std::string_view value )
{
    state = fnv1a( std::to_string( value.size() ), state );
    state = fnv1a( ":", state );
    state = fnv1a( value, state );
    state = fnv1a( ";", state );
}

constexpr std::size_t maximum_computer_value_entries = 256;

std::string expand_use_context_text( std::string text, const item &used_item,
                                     const Character *character,
                                     const item_location &used_item_location,
                                     const ccb::sim::WorldRuntime *world )
{
    const_dialogue context( character != nullptr ? get_const_talker_for( *character ) : nullptr,
                            get_const_talker_for( used_item_location ) );
    context.set_value( "id", used_item.typeId().str() );
    const ccb::sim::WorldRuntime *const rt =
        ( character != nullptr && character->world() != nullptr ) ? character->world() : world;
    const std::unique_ptr<const_talker> fallback =
        ( rt != nullptr && rt->primary_avatar() != nullptr )
        ? get_const_talker_for( rt->u() )
        : std::make_unique<const_talker>();
    parse_tags( text, context.has_alpha ? *context.const_actor( false ) : *fallback,
                context.has_beta ? *context.const_actor( true ) : *fallback, context );
    return text;
}

game_handle make_use_context_item_handle( item &used_item,
        const item_location &used_item_location,
        const game_handle_runtime &handle_runtime,
        const std::size_t world_generation )
{
    game_handle_locator locator;
    locator.scope = "platform_item_use_item";
    locator.stable_id = used_item.uid().get_value();
    if( used_item_location ) {
        const tripoint_abs_ms absolute = used_item_location.pos_abs();
        switch( used_item_location.where_recursive() ) {
            case item_location::type::character: {
                Character *carrier = used_item_location.carrier();
                locator.scope = carrier != nullptr && carrier->script_actor_kind() == "avatar" ?
                                "avatar_item" : "character_item";
                break;
            }
            case item_location::type::map:
                locator.scope = "map_item";
                break;
            case item_location::type::vehicle:
                locator.scope = "vehicle_item";
                break;
            case item_location::type::container:
            case item_location::type::invalid:
                locator.scope = "item";
                break;
        }
        locator.x = absolute.x();
        locator.y = absolute.y();
        locator.z = absolute.z();
    }
    return game_handle::from_item( used_item, std::move( locator ),
                                   handle_runtime, world_generation );
}

void require_computer_value_key( std::string_view key )
{
    if( key.empty() || key.size() > 128 ||
    std::any_of( key.begin(), key.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "computer value keys must contain 1 to 128 printable bytes" );
    }
}

sol::object get_computer_value( const computer &terminal, sol::this_state state,
                                const std::string &key )
{
    require_computer_value_key( key );
    const diag_value *stored = terminal.maybe_get_value( key );
    if( stored == nullptr ) {
        return sol::make_object( state, sol::lua_nil );
    }
    const diag_value snapshot = *stored;
    return script_diag_value_to_lua(
               sol::state_view( state ), snapshot, "computer value",
               maximum_computer_value_entries );
}

void set_computer_value( computer &terminal, const std::string &key,
                         const sol::object &value )
{
    require_computer_value_key( key );
    if( value.get_type() == sol::type::nil ) {
        terminal.remove_value( key );
        return;
    }
    diag_value stored = script_diag_value_from_lua(
                            value, "computer value '" + key + "'",
                            maximum_computer_value_entries );
    if( terminal.maybe_get_value( key ) == nullptr &&
        terminal.values.size() >= maximum_computer_value_entries ) {
        throw std::runtime_error(
            "computer value store exceeds 256 entries" );
    }
    terminal.set_value( key, std::move( stored ) );
}

bool remove_computer_value( computer &terminal, const std::string &key )
{
    require_computer_value_key( key );
    const bool existed = terminal.maybe_get_value( key ) != nullptr;
    terminal.remove_value( key );
    return existed;
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
