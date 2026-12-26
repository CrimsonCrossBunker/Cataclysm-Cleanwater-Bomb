#include "domains/systems/coordinates.h"
extern "C" {
}
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <initializer_list>
#include <map>

#include "scripting/lua_platform/lua_platform_runtime_internal.h"


#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/items/item_category.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
// Sol instantiates the bound member signatures, which need the complete ID type.
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: keep
#include "scripting/lua_platform/lua_platform_canvas.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "domains/map/map.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/rt_dialogue/rt_dialogue_internal.h"

namespace cata::lua_platform
{
using namespace rt_dialogue_detail;

namespace
{
struct canvas_key_name {
    std::string_view name;
    canvas_key key;
};

constexpr canvas_key_name canvas_key_names[] = {
    { "w", canvas_key::w },
    { "a", canvas_key::a },
    { "s", canvas_key::s },
    { "d", canvas_key::d },
    { "up", canvas_key::up },
    { "down", canvas_key::down },
    { "left", canvas_key::left },
    { "right", canvas_key::right },
    { "space", canvas_key::space },
    { "enter", canvas_key::enter },
    { "escape", canvas_key::escape },
    { "tab", canvas_key::tab },
    { "shift", canvas_key::shift },
    { "ctrl", canvas_key::ctrl },
    { "e", canvas_key::e },
    { "r", canvas_key::r },
    { "q", canvas_key::q },
    { "f", canvas_key::f },
    { "1", canvas_key::key_1 },
    { "2", canvas_key::key_2 },
    { "3", canvas_key::key_3 },
    { "4", canvas_key::key_4 },
    { "5", canvas_key::key_5 },
    { "6", canvas_key::key_6 },
    { "7", canvas_key::key_7 },
    { "8", canvas_key::key_8 },
    { "9", canvas_key::key_9 },
};

char ascii_lower( const char ch ) noexcept
{
    if( ch >= 'A' && ch <= 'Z' ) {
        return static_cast<char>( ch - 'A' + 'a' );
    }
    return ch;
}

bool equals_ascii_icase( const std::string_view a, const std::string_view b ) noexcept
{
    if( a.size() != b.size() ) {
        return false;
    }
    for( std::size_t i = 0; i < a.size(); ++i ) {
        if( ascii_lower( a[i] ) != b[i] ) {
            return false;
        }
    }
    return true;
}
} // namespace

std::optional<canvas_key> parse_canvas_key( const std::string_view key ) noexcept
{
    if( key.empty() || key.size() > 16 ) {
        return std::nullopt;
    }
    for( const canvas_key_name &entry : canvas_key_names ) {
        if( equals_ascii_icase( key, entry.name ) ) {
            return entry.key;
        }
    }
    return std::nullopt;
}

platform_canvas_context::platform_canvas_context( const int width, const int height,
        const std::int64_t elapsed_ms, const std::int64_t delta_ms,
        const float origin_x, const float origin_y, const float scale,
        const canvas_input_state &input ) :
    width_( width ), height_( height ), elapsed_ms_( elapsed_ms ), delta_ms_( delta_ms ),
    origin_x_( origin_x ), origin_y_( origin_y ), scale_( scale ), input_( input )
{
    if( width < 1 || width > 2048 || height < 1 || height > 2048 ||
        elapsed_ms < 0 || delta_ms < 0 || delta_ms > 250 ||
        !std::isfinite( origin_x_ ) || !std::isfinite( origin_y_ ) ||
        !std::isfinite( scale_ ) || scale_ <= 0 || scale_ > 1 ) {
        throw std::invalid_argument( "invalid Platform canvas frame" );
    }
    if( !std::isfinite( input_.mouse_x ) || !std::isfinite( input_.mouse_y ) ) {
        input_.mouse_x = 0.0F;
        input_.mouse_y = 0.0F;
        input_.mouse_inside = false;
    }
}

void platform_canvas_context::require_active() const
{
    if( !active_ ) {
        throw std::runtime_error( "stale Platform canvas frame" );
    }
}

void platform_canvas_context::invalidate()
{
    active_ = false;
}

int platform_canvas_context::width() const
{
    require_active();
    return width_;
}

int platform_canvas_context::height() const
{
    require_active();
    return height_;
}

std::int64_t platform_canvas_context::elapsed_ms() const
{
    require_active();
    return elapsed_ms_;
}

std::int64_t platform_canvas_context::delta_ms() const
{
    require_active();
    return delta_ms_;
}

bool platform_canvas_context::is_open() const
{
    require_active();
    return open_;
}

void platform_canvas_context::close()
{
    require_active();
    open_ = false;
}

bool platform_canvas_context::key_down( const std::string_view key ) const
{
    require_active();
    const std::optional<canvas_key> parsed = parse_canvas_key( key );
    if( !parsed ) {
        return false;
    }
    return ( input_.keys_down & canvas_key_bit( *parsed ) ) != 0;
}

bool platform_canvas_context::key_pressed( const std::string_view key ) const
{
    require_active();
    const std::optional<canvas_key> parsed = parse_canvas_key( key );
    if( !parsed ) {
        return false;
    }
    return ( input_.keys_pressed & canvas_key_bit( *parsed ) ) != 0;
}

canvas_mouse_state platform_canvas_context::mouse() const
{
    require_active();
    return canvas_mouse_state{
        input_.mouse_x,
        input_.mouse_y,
        input_.mouse_inside,
        input_.mouse_left_down,
        input_.mouse_left_pressed,
        input_.mouse_right_down,
        input_.mouse_right_pressed
    };
}

void platform_canvas_context::operation( const float x, const float y,
        const float w, const float h )
{
    require_active();
    if( !std::isfinite( x ) || !std::isfinite( y ) || !std::isfinite( w ) ||
        !std::isfinite( h ) || std::abs( x ) > 8192 || std::abs( y ) > 8192 ||
        w < 0 || h < 0 || w > 8192 || h > 8192 ) {
        throw std::invalid_argument( "canvas coordinates exceed native limits" );
    }
    if( ++operations_ > 4096 ) {
        throw std::runtime_error( "canvas frame operation limit exceeded" );
    }
}


void platform_canvas_context::rect( const float x, const float y, const float w,
                                    const float h, const float r, const float g, const float b, const float a )
{
    operation( x, y, w, h );
    require_canvas_color( r, g, b, a );
    ccb::sim::prompts::canvas_draw_rect_ui( origin_x_ + x * scale_, origin_y_ + y * scale_,
                                            w * scale_, h * scale_, r, g, b, a );
}

void platform_canvas_context::text( const float x, const float y, const std::string &value,
                                    const float r, const float g, const float b, const float a )
{
    operation( x, y, 0, 0 );
    require_canvas_string( value, 4096 );
    require_canvas_color( r, g, b, a );
    ccb::sim::prompts::canvas_draw_text_ui( origin_x_ + x * scale_, origin_y_ + y * scale_,
                                            value, r, g, b, a );
}

bool platform_canvas_context::sprite( const std::string &id, const float x, const float y,
                                      const float w, const float h )
{
    operation( x, y, w, h );
    require_canvas_string( id, 256 );
    return ccb::sim::prompts::canvas_draw_sprite_ui( id, origin_x_ + x * scale_, origin_y_ + y * scale_,
            w * scale_, h * scale_ );
}

bool platform_canvas_context::button( const std::string &id, const std::string &label,
                                      const float x, const float y, const float w, const float h,
                                      const bool request_focus )
{
    operation( x, y, w, h );
    require_canvas_string( id, 96 );
    require_canvas_string( label, 512 );
    if( id.empty() || w <= 0 || h <= 0 ) {
        throw std::invalid_argument( "canvas buttons require an id and positive size" );
    }
    return ccb::sim::prompts::canvas_draw_button_ui( id, label,
            origin_x_ + x * scale_, origin_y_ + y * scale_,
            w * scale_, h * scale_, request_focus );
}
} // namespace cata::lua_platform

namespace cata::lua_platform::rt_dialogue_detail
{
void require_canvas_color( const float r, const float g, const float b, const float a )
{
    for( const float value : {
             r, g, b, a
         } ) {
        if( !std::isfinite( value ) || value < 0 || value > 1 ) {
            throw std::invalid_argument( "canvas color components must be within 0..1" );
        }
    }
}

void require_canvas_string( const std::string_view value, const std::size_t maximum )
{
    if( value.size() > maximum || value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "canvas string exceeds native limits" );
    }
}

void require_presentation_text( const std::string_view value,
                                const std::string_view field,
                                const std::size_t maximum )
{
    if( value.empty() || value.size() > maximum ||
        value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "presentation " + std::string( field ) +
                                     " is empty or exceeds its native limit" );
    }
}

int canvas_dimension( const sol::table &options, const char *key, const int fallback )
{
    const sol::object raw = options.raw_get<sol::object>( key );
    if( raw == sol::lua_nil ) {
        return fallback;
    }
    if( raw.get_type() != sol::type::number ) {
        throw std::invalid_argument( "canvas dimensions must be integers within 1..2048" );
    }
    const double value = raw.as<double>();
    if( !std::isfinite( value ) || std::floor( value ) != value || value < 1 || value > 2048 ) {
        throw std::invalid_argument( "canvas dimensions must be integers within 1..2048" );
    }
    return static_cast<int>( value );
}

int canvas_fps( const sol::table &options, const char *key, const int fallback )
{
    const sol::object raw = options.raw_get<sol::object>( key );
    if( raw == sol::lua_nil ) {
        return fallback;
    }
    if( raw.get_type() != sol::type::number ) {
        throw std::invalid_argument( "canvas fps must be an integer within 15..120" );
    }
    const double value = raw.as<double>();
    if( !std::isfinite( value ) || std::floor( value ) != value || value < 15 || value > 120 ) {
        throw std::invalid_argument( "canvas fps must be an integer within 15..120" );
    }
    return static_cast<int>( value );
}

std::string presentation_asset_path( const runtime &owner, const std::string &file )
{
    require_presentation_text( file, "asset path", 1024 );
    const std::filesystem::path relative = std::filesystem::u8path( file );
    if( relative.is_absolute() || relative.has_root_name() || relative.has_root_directory() ) {
        throw std::invalid_argument( "presentation assets must be relative to the owning Mod" );
    }
    const std::filesystem::path root = std::filesystem::canonical( owner.mod_root );
    const std::filesystem::path asset = std::filesystem::canonical( root / relative );
    const std::filesystem::path within = asset.lexically_relative( root );
    if( within.empty() || within.is_absolute() ||
        std::find( within.begin(), within.end(), ".." ) != within.end() ||
        !std::filesystem::is_regular_file( asset ) ) {
        throw std::invalid_argument( "presentation asset is outside the owning Mod or not a file" );
    }
    return asset.u8string();
}

std::vector<ccb::sim::prompts::ScriptingPresentationChoice> presentation_choices_from_lua(
    const sol::table &entries,
    const ccb::sim::WorldRuntime *const world )
{
    const std::size_t count = detail::checked_dense_array(
                                  entries, "presentation choices", 0,
                                  maximum_presentation_choices );

    std::vector<ccb::sim::prompts::ScriptingPresentationChoice> result;
    result.reserve( count );
    std::set<std::string> ids;
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw = entries.raw_get<sol::object>( index );
        if( raw.get_type() != sol::type::table ) {
            throw std::invalid_argument( "presentation choices must be tables" );
        }
        const sol::table entry = raw.as<sol::table>();
        ccb::sim::prompts::ScriptingPresentationChoice choice;
        choice.id = entry.get_or( "id", std::string() );
        choice.label = entry.get_or( "label", std::string() );
        choice.description = entry.get_or( "description", std::string() );
        choice.enabled = entry.get_or( "enabled", true );
        const sol::object raw_position = entry["position"];
        if( raw_position.valid() && raw_position.get_type() != sol::type::nil ) {
            if( !raw_position.is<script_tripoint_coord>() ) {
                throw std::invalid_argument( "choice position must be a typed abs_ms Tripoint" );
            }
            const script_tripoint_coord position = raw_position.as<script_tripoint_coord>();
            if( position.native_origin() != coords::origin::abs ||
                position.native_scale() != coords::scale::map_square ) {
                throw std::invalid_argument( "choice position must use abs_ms coordinates" );
            }
            if( world == nullptr ) {
                throw std::runtime_error( "choice position requires an active map" );
            }
            const map &here = world->current_map();
            const tripoint_bub_ms local = here.get_bub(
                                              tripoint_abs_ms( position.to_native() ) );
            if( !here.inbounds( local ) ) {
                throw std::invalid_argument( "choice position must be inside the loaded map" );
            }
            choice.position = ccb::protocol::world_coord{ local.x(), local.y(), local.z() };
        }
        if( !result.empty() && result.front().position.has_value() != choice.position.has_value() ) {
            throw std::invalid_argument( "choice positions must be supplied for every entry or none" );
        }
        require_presentation_text( choice.id, "choice id", 96 );
        require_presentation_text( choice.label, "choice label", 512 );
        if( choice.description.size() > 4096 ||
            choice.description.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "presentation choice description exceeds its native limit" );
        }
        if( !ids.insert( choice.id ).second ) {
            throw std::invalid_argument(
                "presentation choice ids must be unique" );
        }
        result.push_back( std::move( choice ) );
    }
    return result;
}

bool fits_native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

bool valid_platform_dialogue_id( const std::string_view value )
{
    return cata::lua_platform::dialogue::valid_topic_id( value );
}

void require_platform_dialogue_text( const std::string_view value,
                                     const std::string_view field )
{
    cata::lua_platform::dialogue::require_text( value, "ccb.dialogue", field );
}

std::shared_ptr<platform_dialogue_context> make_platform_dialogue_context(
    runtime &owner, ::dialogue &d, const std::string &topic_id,
    const bool allow_write,
    const bool response_action_phase )
{
    if( owner.lua == nullptr ) {
        throw std::runtime_error( "Platform dialogue runtime has no Lua state" );
    }
    const cata::lua_platform::game_handle_runtime runtime_identity =
        owner.handle_runtime();
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::session_for(
            d, topic_id, runtime_identity, detail::runtime_world_generation_storage() );
    return std::make_shared<platform_dialogue_context>(
               owner.lua->lua_state(), d, topic_id, allow_write,
               "Platform dialogue context is no longer valid",
    [&owner]( const cata::lua_platform::native_callback_talker & actor ) {
        return platform_callback_talker_to_lua( owner, actor );
    }, session, runtime_identity, detail::runtime_world_generation_storage(),
    response_action_phase );
}

scoped_npc_service_dialogue npc_services_for_callback( runtime &owner, ::dialogue &d,
        const std::string &topic_id )
{
    return scoped_npc_service_dialogue( d, cata::lua_platform::dialogue::session_for(
                                            d, topic_id, owner.handle_runtime(), detail::runtime_world_generation_storage() ) );
}

void validate_platform_dialogue_descriptor_keys( const sol::table &descriptor,
        const std::set<std::string> &allowed, const std::string_view operation )
{
    for( const auto &entry : descriptor ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( "ccb.dialogue " + std::string( operation ) +
                                         " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( allowed.count( key ) == 0 ) {
            throw std::invalid_argument( "ccb.dialogue " + std::string( operation ) +
                                         " received unknown option '" + key + "'" );
        }
    }
}

std::uint64_t next_platform_dialogue_registration_id( runtime &owner )
{
    if( owner.next_dialogue_registration_id == 0 ) {
        throw std::runtime_error( "ccb.dialogue registration id space is exhausted" );
    }
    return owner.next_dialogue_registration_id++;
}

std::uint64_t register_platform_dialogue_topic( runtime &owner,
        const sol::table &descriptor )
{
    if( owner.world_is_ready ) {
        throw std::runtime_error(
            "ccb.dialogue register_topic is only available during Platform bootstrap" );
    }
    validate_platform_dialogue_descriptor_keys( descriptor, {
        "id", "dynamic_line", "dynamic_line_translation", "responses",
        "speaker_effects", "on_enter",
        "repeat_responses", "replace_built_in_responses",
        "insert_before_standard_exits"
    },
    "register_topic" );
    const std::string id = descriptor.get_or( "id", std::string() );
    if( !valid_platform_dialogue_id( id ) ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic id must contain 1 to 256 non-NUL bytes" );
    }
    if( owner.dialogue_topics.count( id ) != 0 ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic conflicts with ccb.runtime.dialogue_topic '" +
            id + "'" );
    }
    const sol::object dynamic_line = descriptor.raw_get<sol::object>( "dynamic_line" );
    if( !dynamic_line.valid() || dynamic_line.get_type() == sol::type::nil ) {
        throw std::invalid_argument( "ccb.dialogue register_topic requires dynamic_line" );
    }
    if( dynamic_line.get_type() == sol::type::string ) {
        require_platform_dialogue_text( dynamic_line.as<std::string>(), "dynamic_line" );
    } else if( dynamic_line.get_type() != sol::type::function ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic dynamic_line must be a string or function" );
    }
    std::optional<translation> dynamic_line_translation;
    const sol::object raw_dynamic_line_translation =
        descriptor.raw_get<sol::object>( "dynamic_line_translation" );
    if( raw_dynamic_line_translation.valid() &&
        raw_dynamic_line_translation.get_type() != sol::type::nil ) {
        if( dynamic_line.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "ccb.dialogue register_topic dynamic_line_translation requires a static string dynamic_line" );
        }
        dynamic_line_translation =
            cata::lua_platform::dialogue::deferred_translation_from_descriptor(
                descriptor, "dynamic_line_translation", dynamic_line.as<std::string>(),
                "ccb.dialogue register_topic" );
    }
    const sol::object responses = descriptor.raw_get<sol::object>( "responses" );
    if( !responses.valid() ||
        ( responses.get_type() != sol::type::table &&
          responses.get_type() != sol::type::function ) ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic requires table or function responses" );
    }
    sol::object speaker_effects = descriptor.raw_get<sol::object>( "speaker_effects" );
    if( ( !speaker_effects.valid() || speaker_effects.get_type() == sol::type::nil ) &&
        descriptor.raw_get<sol::object>( "on_enter" ).valid() ) {
        speaker_effects = descriptor.raw_get<sol::object>( "on_enter" );
    }
    if( speaker_effects.valid() && speaker_effects.get_type() != sol::type::nil &&
        speaker_effects.get_type() != sol::type::function &&
        speaker_effects.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic speaker_effects must be a function or array table" );
    }
    const sol::object repeat_responses =
        descriptor.raw_get<sol::object>( "repeat_responses" );
    if( repeat_responses.valid() && repeat_responses.get_type() != sol::type::nil &&
        repeat_responses.get_type() != sol::type::function &&
        repeat_responses.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "ccb.dialogue register_topic repeat_responses must be a function or array table" );
    }

    runtime::declarative_dialogue_topic replacement;
    replacement.dynamic_line = dynamic_line;
    replacement.dynamic_line_translation = std::move( dynamic_line_translation );
    replacement.responses = responses;
    replacement.speaker_effects = speaker_effects;
    replacement.repeat_responses = repeat_responses;
    replacement.replace_built_in_responses = descriptor.get_or(
                "replace_built_in_responses", true );
    replacement.insert_before_standard_exits = descriptor.get_or(
                "insert_before_standard_exits", false );
    const auto existing = owner.declarative_dialogue_topics.find( id );
    if( existing != owner.declarative_dialogue_topics.end() ) {
        replacement.registration_id = existing->second.registration_id;
        existing->second = std::move( replacement );
        return existing->second.registration_id;
    }
    if( owner.declarative_dialogue_topics.size() >= maximum_platform_dialogue_topics ) {
        throw std::runtime_error( "ccb.dialogue topic registration limit reached" );
    }
    replacement.registration_id = next_platform_dialogue_registration_id( owner );
    const std::uint64_t registration_id = replacement.registration_id;
    owner.declarative_dialogue_topics.emplace( id, std::move( replacement ) );
    return registration_id;
}

std::uint64_t extend_platform_dialogue_topic( runtime &owner,
        const sol::table &descriptor )
{
    if( owner.world_is_ready ) {
        throw std::runtime_error(
            "ccb.dialogue extend_topic is only available during Platform bootstrap" );
    }
    validate_platform_dialogue_descriptor_keys( descriptor, {
        "id", "key", "insert_before_standard_exits", "responses",
        "speaker_effects", "on_enter", "repeat_responses"
    }, "extend_topic" );
    const std::string id = descriptor.get_or( "id", std::string() );
    if( !valid_platform_dialogue_id( id ) ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic id must contain 1 to 256 non-NUL bytes" );
    }
    const sol::object responses = descriptor.raw_get<sol::object>( "responses" );
    if( responses.valid() && responses.get_type() != sol::type::nil &&
        responses.get_type() != sol::type::table &&
        responses.get_type() != sol::type::function ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic responses must be a function or array table" );
    }
    sol::object speaker_effects = descriptor.raw_get<sol::object>( "speaker_effects" );
    if( ( !speaker_effects.valid() || speaker_effects.get_type() == sol::type::nil ) &&
        descriptor.raw_get<sol::object>( "on_enter" ).valid() ) {
        speaker_effects = descriptor.raw_get<sol::object>( "on_enter" );
    }
    if( speaker_effects.valid() && speaker_effects.get_type() != sol::type::nil &&
        speaker_effects.get_type() != sol::type::function &&
        speaker_effects.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic speaker_effects must be a function or array table" );
    }
    const sol::object repeat_responses =
        descriptor.raw_get<sol::object>( "repeat_responses" );
    if( repeat_responses.valid() && repeat_responses.get_type() != sol::type::nil &&
        repeat_responses.get_type() != sol::type::function &&
        repeat_responses.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic repeat_responses must be a function or array table" );
    }
    if( ( !responses.valid() || responses.get_type() == sol::type::nil ) &&
        ( !speaker_effects.valid() || speaker_effects.get_type() == sol::type::nil ) &&
        ( !repeat_responses.valid() || repeat_responses.get_type() == sol::type::nil ) ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic requires responses, repeat_responses, or speaker_effects" );
    }

    runtime::declarative_dialogue_extension replacement;
    replacement.id = id;
    replacement.key = descriptor.get_or( "key", std::string() );
    if( replacement.key.size() > 256 ||
        replacement.key.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "ccb.dialogue extend_topic key must contain at most 256 non-NUL bytes" );
    }
    replacement.insert_before_standard_exits =
        descriptor.get_or( "insert_before_standard_exits", false );
    replacement.responses = responses;
    replacement.speaker_effects = speaker_effects;
    replacement.repeat_responses = repeat_responses;
    const auto existing = std::find_if(
                              owner.declarative_dialogue_extensions.begin(),
                              owner.declarative_dialogue_extensions.end(),
    [&replacement]( const runtime::declarative_dialogue_extension & entry ) {
        return entry.id == replacement.id && entry.key == replacement.key;
    } );
    if( existing != owner.declarative_dialogue_extensions.end() ) {
        replacement.registration_id = existing->registration_id;
        *existing = std::move( replacement );
        return existing->registration_id;
    }
    if( owner.declarative_dialogue_extensions.size() >=
        maximum_platform_dialogue_extensions ) {
        throw std::runtime_error( "ccb.dialogue extension registration limit reached" );
    }
    replacement.registration_id = next_platform_dialogue_registration_id( owner );
    const std::uint64_t registration_id = replacement.registration_id;
    owner.declarative_dialogue_extensions.emplace_back( std::move( replacement ) );
    return registration_id;
}

} // namespace cata::lua_platform::rt_dialogue_detail

#endif // CATA_ENABLE_LUA_PLATFORM
