#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_interaction.h"

extern "C" {
#include <lua.h>
}
#include "domains/systems/translation.h"
#include <cstdlib>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/coordinates.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "domains/map/map.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/map/point.h"
#include "domains/systems/sounds.h"
#include "domains/systems/units.h"

#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/interaction/interaction_internal.h"

namespace cata::lua_platform::interaction_detail
{
void require_active_callback(
    const std::function<bool()> &has_active_callback,
    const std::string_view api_name )
{
    if( !has_active_callback() ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " is only available from an active callback" );
    }
}

double finite_number(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field )
{
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" +
            std::string( field ) + "' must be a number" );
    }
    const double result = value.as<double>();
    if( !std::isfinite( result ) ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" +
            std::string( field ) + "' must be finite" );
    }
    return result;
}

int integer_option(
    const sol::object &value, const std::string_view api_name,
    const std::string_view field )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" +
            std::string( field ) + "' must be an integer" );
    }
    const lua_Integer result = value.as<lua_Integer>();
    if( result < std::numeric_limits<int>::min() ||
        result > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " option '" +
            std::string( field ) + "' is outside the integer range" );
    }
    return static_cast<int>( result );
}

namespace
{
void require_sound_id(
    const std::string_view value, const std::string_view field,
    const std::string_view api_name )
{
    if( value.empty() || value.size() > maximum_sound_id_bytes ||
        value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) + " " + std::string( field ) +
            " must contain 1 to 128 bytes" );
    }
}

void require_sound_volume(
    const int volume, const std::string_view api_name )
{
    if( volume < 0 || volume > maximum_sound_volume ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " volume must be within 0..128" );
    }
}

struct variant_sound_options {
    bool has_angle = false;
    double angle_degrees = 0.0;
    double pitch_min = -1.0;
    double pitch_max = -1.0;
    bool has_pitch = false;
};

void validate_pitch_range(
    const double minimum, const double maximum,
    const std::string_view api_name )
{
    const bool engine_default = minimum == -1.0 && maximum == -1.0;
    if( engine_default ) {
        return;
    }
    if( minimum < 0.25 || maximum > 4.0 || minimum > maximum ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " pitch range must be -1/-1 or ordered within 0.25..4" );
    }
}

variant_sound_options read_variant_sound_options(
    const sol::optional<sol::table> &requested )
{
    variant_sound_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.sound.play option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "angle_degrees" ) {
            result.angle_degrees = finite_number(
                                       entry.second, "services.sound.play", key );
            if( result.angle_degrees < -360.0 ||
                result.angle_degrees > 360.0 ) {
                throw std::invalid_argument(
                    "services.sound.play angle_degrees must be within -360..360" );
            }
            result.has_angle = true;
        } else if( key == "pitch_min" ) {
            result.pitch_min = finite_number(
                                   entry.second, "services.sound.play", key );
            result.has_pitch = true;
        } else if( key == "pitch_max" ) {
            result.pitch_max = finite_number(
                                   entry.second, "services.sound.play", key );
            result.has_pitch = true;
        } else {
            throw std::invalid_argument(
                "services.sound.play received unknown option '" + key + "'" );
        }
    }
    if( result.has_pitch && !result.has_angle ) {
        throw std::invalid_argument(
            "services.sound.play pitch options require angle_degrees" );
    }
    validate_pitch_range(
        result.pitch_min, result.pitch_max, "services.sound.play" );
    return result;
}

sfx::channel ambient_channel_from_name( const std::string &name )
{
    const auto *const found = std::find_if(
                                  ambient_channel_names.data(),
                                  ambient_channel_names.data() + ambient_channel_names.size(),
    [&name]( const auto & entry ) {
        return entry.first == name;
    } );
    if( found == ambient_channel_names.data() + ambient_channel_names.size() ) {
        throw std::invalid_argument(
            "services.sound.play_ambient received unknown channel '" +
            name + "'" );
    }
    return found->second;
}

struct ambient_sound_options {
    sfx::channel channel = sfx::channel::any;
    int fade_in_ms = 0;
    double pitch = -1.0;
    int loops = 0;
};

ambient_sound_options read_ambient_sound_options(
    const sol::optional<sol::table> &requested )
{
    ambient_sound_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.sound.play_ambient option keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "channel" ) {
            if( entry.second.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.sound.play_ambient option 'channel' "
                    "must be a string" );
            }
            result.channel = ambient_channel_from_name(
                                 entry.second.as<std::string>() );
        } else if( key == "fade_in_ms" ) {
            result.fade_in_ms = integer_option(
                                    entry.second,
                                    "services.sound.play_ambient", key );
        } else if( key == "pitch" ) {
            result.pitch = finite_number(
                               entry.second,
                               "services.sound.play_ambient", key );
        } else if( key == "loops" ) {
            result.loops = integer_option(
                               entry.second,
                               "services.sound.play_ambient", key );
        } else {
            throw std::invalid_argument(
                "services.sound.play_ambient received unknown option '" +
                key + "'" );
        }
    }
    if( result.fade_in_ms < 0 ||
        result.fade_in_ms > maximum_sound_fade_ms ) {
        throw std::invalid_argument(
            "services.sound.play_ambient fade_in_ms must be within 0..60000" );
    }
    if( result.pitch != -1.0 &&
        ( result.pitch < 0.25 || result.pitch > 4.0 ) ) {
        throw std::invalid_argument(
            "services.sound.play_ambient pitch must be -1 or within 0.25..4" );
    }
    if( result.loops < -1 || result.loops > maximum_sound_loops ) {
        throw std::invalid_argument(
            "services.sound.play_ambient loops must be within -1..100" );
    }
    return result;
}

sounds::sound_t gameplay_sound_type(
    const std::string &name )
{
    if( name == "background" ) {
        return sounds::sound_t::background;
    }
    if( name == "weather" ) {
        return sounds::sound_t::weather;
    }
    if( name == "sensory" ) {
        return sounds::sound_t::sensory;
    }
    if( name == "music" ) {
        return sounds::sound_t::music;
    }
    if( name == "movement" ) {
        return sounds::sound_t::movement;
    }
    if( name == "speech" ) {
        return sounds::sound_t::speech;
    }
    if( name == "electronic_speech" ) {
        return sounds::sound_t::electronic_speech;
    }
    if( name == "activity" ) {
        return sounds::sound_t::activity;
    }
    if( name == "destructive_activity" ) {
        return sounds::sound_t::destructive_activity;
    }
    if( name == "alarm" ) {
        return sounds::sound_t::alarm;
    }
    if( name == "combat" ) {
        return sounds::sound_t::combat;
    }
    if( name == "alert" ) {
        return sounds::sound_t::alert;
    }
    if( name == "order" ) {
        return sounds::sound_t::order;
    }
    throw std::invalid_argument(
        "services.sound.emit received unknown category '" + name + "'" );
}

std::string raw_interaction_text( const sol::object &value, const std::string &field )
{
    if( value.get_type() != sol::type::string ) {
        throw std::invalid_argument(
            "services.interaction.input_text option '" + field +
            "' must be a string" );
    }
    return value.as<std::string>();
}

std::string required_choice_text(
    const sol::table &entry, const std::string &field )
{
    const sol::object value = entry[field];
    if( value.get_type() != sol::type::string ) {
        throw std::invalid_argument(
            "services.interaction.choose entries require string '" +
            field + "' fields" );
    }
    return value.as<std::string>();
}

} // namespace

void play_variant_sound(
    ccb::sim::WorldRuntime *const world,
    const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &requested )
{
    require_sound_id( id, "id", "services.sound.play" );
    require_sound_id( variant, "variant", "services.sound.play" );
    require_sound_volume( volume, "services.sound.play" );
    const variant_sound_options options =
        read_variant_sound_options( requested );
    if( options.has_angle ) {
        sfx::play_variant_sound(
            world, id, variant, volume,
            units::from_degrees( options.angle_degrees ),
            options.pitch_min, options.pitch_max );
    } else {
        sfx::play_variant_sound( world, id, variant, volume );
    }
}

const std::array<std::pair<std::string_view, sfx::channel>, 31>
ambient_channel_names = {{
        { "any", sfx::channel::any },
        { "daytime_outdoors_env", sfx::channel::daytime_outdoors_env },
        { "nighttime_outdoors_env", sfx::channel::nighttime_outdoors_env },
        { "underground_env", sfx::channel::underground_env },
        { "indoors_env", sfx::channel::indoors_env },
        { "indoors_rain_env", sfx::channel::indoors_rain_env },
        { "outdoors_snow_env", sfx::channel::outdoors_snow_env },
        { "outdoors_flurry_env", sfx::channel::outdoors_flurry_env },
        { "outdoors_thunderstorm_env", sfx::channel::outdoors_thunderstorm_env },
        { "outdoors_rainstorm_env", sfx::channel::outdoors_rainstorm_env },
        { "outdoors_rain_env", sfx::channel::outdoors_rain_env },
        { "outdoors_drizzle_env", sfx::channel::outdoors_drizzle_env },
        { "outdoor_blizzard", sfx::channel::outdoor_blizzard },
        { "deafness_tone", sfx::channel::deafness_tone },
        { "danger_extreme_theme", sfx::channel::danger_extreme_theme },
        { "danger_high_theme", sfx::channel::danger_high_theme },
        { "danger_medium_theme", sfx::channel::danger_medium_theme },
        { "danger_low_theme", sfx::channel::danger_low_theme },
        { "stamina_75", sfx::channel::stamina_75 },
        { "stamina_50", sfx::channel::stamina_50 },
        { "stamina_35", sfx::channel::stamina_35 },
        { "idle_chainsaw", sfx::channel::idle_chainsaw },
        { "chainsaw_theme", sfx::channel::chainsaw_theme },
        { "player_activities", sfx::channel::player_activities },
        { "exterior_engine_sound", sfx::channel::exterior_engine_sound },
        { "interior_engine_sound", sfx::channel::interior_engine_sound },
        { "radio", sfx::channel::radio },
        { "outdoors_portal_storm_env", sfx::channel::outdoors_portal_storm_env },
        { "outdoors_clear_env", sfx::channel::outdoors_clear_env },
        { "outdoors_cloudy_env", sfx::channel::outdoors_cloudy_env },
        { "outdoors_sunny_env", sfx::channel::outdoors_sunny_env }
    }
};

void play_ambient_sound(
    ccb::sim::WorldRuntime *const world,
    const std::string_view id, const std::string_view variant,
    const int volume, const sol::optional<sol::table> &requested )
{
    require_sound_id( id, "id", "services.sound.play_ambient" );
    require_sound_id(
        variant, "variant", "services.sound.play_ambient" );
    require_sound_volume( volume, "services.sound.play_ambient" );
    const ambient_sound_options options =
        read_ambient_sound_options( requested );
    sfx::play_ambient_variant_sound(
        world, id, variant, volume, options.channel,
        options.fade_in_ms, options.pitch, options.loops );
}

void require_target_prompt(
    const std::string_view value, const std::string_view field,
    const std::string_view api_name )
{
    if( value.size() > maximum_target_prompt_bytes ||
        value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) + " " + std::string( field ) +
            " exceeds the 1024-byte limit" );
    }
}

map &require_active_map(
    ccb::sim::WorldRuntime *world,
    const std::string_view api_name )
{
    if( world == nullptr ) {
        throw std::runtime_error(
            std::string( api_name ) +
            " requires an active game" );
    }
    return world->current_map();
}

tripoint_bub_ms require_loaded_position(
    map &here, const script_tripoint_coord &position,
    const std::string_view api_name )
{
    if( position.native_origin() != coords::origin::abs ||
        position.native_scale() != coords::scale::map_square ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires an absolute map-square Tripoint" );
    }
    const tripoint_abs_ms absolute( position.to_native() );
    if( !here.inbounds( absolute ) ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " position is outside the active map" );
    }
    return here.get_bub( absolute );
}

void emit_gameplay_sound(
    ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &position, const int volume,
    const std::string &category, const std::string &description,
    const sol::optional<bool> &ambient,
    const sol::optional<std::string> &id,
    const sol::optional<std::string> &variant )
{
    constexpr std::string_view api_name = "services.sound.emit";
    if( volume < 0 || volume > maximum_gameplay_sound_volume ) {
        throw std::invalid_argument(
            "services.sound.emit volume must be within 0..1000" );
    }
    if( description.size() > maximum_sound_description_bytes ||
        description.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.sound.emit description exceeds its bounded string limit" );
    }
    if( id && !id->empty() ) {
        require_sound_id( *id, "id", api_name );
    }
    if( variant && !variant->empty() ) {
        require_sound_id( *variant, "variant", api_name );
    }
    map &here = require_active_map( world, api_name );
    const tripoint_bub_ms local =
        require_loaded_position( here, position, api_name );
    sounds::sound(
        world, local, volume, gameplay_sound_type( category ),
        description, ambient.value_or( false ),
        id.value_or( std::string() ),
        variant.value_or( "default" ) );
}

sol::object absolute_selection(
    const sol::state_view &state, map &here,
    const std::optional<tripoint_bub_ms> &selected )
{
    if( !selected ) {
        return sol::make_object( state, sol::nil );
    }
    return sol::make_object(
               state,
               script_tripoint_coord::from_native(
                   coords::origin::abs, coords::scale::map_square,
                   here.get_abs( *selected ).raw() ) );
}

sol::object relative_selection(
    const sol::state_view &state,
    const std::optional<tripoint_rel_ms> &selected )
{
    if( !selected ) {
        return sol::make_object( state, sol::nil );
    }
    return sol::make_object(
               state,
               script_tripoint_coord::from_native(
                   coords::origin::relative,
                   coords::scale::map_square,
                   selected->raw() ) );
}

std::vector<tripoint_bub_ms> read_adjacent_candidates(
    map &here, const sol::table &requested,
    const tripoint_bub_ms &origin,
    const std::string &api_name )
{
    if( requested.size() > maximum_adjacent_candidates ) {
        throw std::invalid_argument(
            api_name + " accepts "
            "at most 27 candidates" );
    }
    std::vector<tripoint_bub_ms> result;
    result.reserve( requested.size() );
    for( std::size_t index = 1; index <= requested.size(); ++index ) {
        const sol::object value = requested[index];
        if( !value.is<script_tripoint_coord>() ) {
            throw std::invalid_argument(
                api_name + " candidates "
                "must be Tripoint values" );
        }
        const tripoint_bub_ms candidate = require_loaded_position(
                                              here, value.as<script_tripoint_coord>(),
                                              api_name );
        const tripoint delta = ( candidate - origin ).raw();
        if( std::abs( delta.x ) > 1 ||
            std::abs( delta.y ) > 1 ||
            std::abs( delta.z ) > 1 ) {
            throw std::invalid_argument(
                api_name + " candidate "
                "is not adjacent to the requested center" );
        }
        result.push_back( candidate );
    }
    std::sort( result.begin(), result.end() );
    result.erase(
        std::unique( result.begin(), result.end() ),
        result.end() );
    return result;
}

sol::object read_interaction_text_provider( const sol::object &value, const std::string &field )
{
    if( value.get_type() != sol::type::string && value.get_type() != sol::type::function ) {
        throw std::invalid_argument(
            "services.interaction.input_text option '" + field +
            "' must be a string or function" );
    }
    return value;
}

std::string evaluate_interaction_text( const sol::object &value, const std::string &field )
{
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return {};
    }
    if( value.get_type() == sol::type::string ) {
        return value.as<std::string>();
    }
    const sol::protected_function function = value.as<sol::protected_function>();
    const sol::protected_function_result result = function();
    if( !result.valid() ) {
        const sol::error error = result;
        throw std::runtime_error( error.what() );
    }
    return raw_interaction_text( result.get<sol::object>(), field );
}

text_input_options read_text_input_options(
    const sol::optional<sol::table> &requested )
{
    text_input_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.interaction.input_text option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "description" ) {
            result.description = read_interaction_text_provider( entry.second, key );
        } else if( key == "default" ) {
            result.default_text = raw_interaction_text( entry.second, key );
        } else if( key == "identifier" ) {
            result.identifier = read_interaction_text_provider( entry.second, key );
        } else if( key == "width_text" ) {
            result.width_text = raw_interaction_text( entry.second, key );
        } else if( key == "width" ) {
            result.width = integer_option(
                               entry.second,
                               "services.interaction.input_text", key );
        } else {
            throw std::invalid_argument(
                "services.interaction.input_text received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

std::vector<prepared_interaction_choice> read_interaction_choices(
    const sol::table &requested )
{
    const std::size_t entry_count = requested.size();
    if( entry_count == 0 ||
        entry_count > static_cast<std::size_t>( std::numeric_limits<int>::max() ) ) {
        throw std::invalid_argument(
            "services.interaction.choose requires a nonempty native-int-indexed entry array" );
    }
    std::vector<prepared_interaction_choice> result;
    std::unordered_set<std::string> ids;
    result.reserve( entry_count );
    ids.reserve( entry_count );
    for( std::size_t index = 1;
         index <= entry_count; ++index ) {
        const sol::object raw_entry = requested.raw_get<sol::object>( index );
        if( !raw_entry.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.interaction.choose entries must be a dense table array" );
        }
        const sol::table entry = raw_entry.as<sol::table>();
        prepared_interaction_choice choice;
        choice.id = required_choice_text( entry, "id" );
        if( !ids.insert( choice.id ).second ) {
            throw std::invalid_argument(
                "services.interaction.choose entry ids must be unique" );
        }
        choice.label = required_choice_text( entry, "label" );
        const sol::object description = entry["description"];
        if( description.valid() &&
            description.get_type() != sol::type::nil ) {
            choice.description = required_choice_text( entry, "description" );
        }
        const sol::object enabled = entry["enabled"];
        if( enabled.valid() && enabled.get_type() != sol::type::nil ) {
            if( !enabled.is<bool>() ) {
                throw std::invalid_argument(
                    "services.interaction.choose entry enabled must be boolean" );
            }
            choice.enabled = enabled.as<bool>();
        }
        const sol::object hotkey = entry["hotkey"];
        if( hotkey.valid() && hotkey.get_type() != sol::type::nil ) {
            const std::string text = required_choice_text( entry, "hotkey" );
            if( text.size() != 1 ) {
                throw std::invalid_argument(
                    "services.interaction.choose entry hotkey must contain exactly one byte" );
            }
            // Preserve the native menu's char promotion for single-byte keys.
            choice.hotkey = static_cast<int>
                            ( text.front() ); // NOLINT(bugprone-signed-char-misuse,cert-str34-c)
        }
        result.push_back( std::move( choice ) );
    }
    return result;
}

interaction_choice_options read_interaction_choice_options(
    const sol::optional<sol::table> &requested )
{
    interaction_choice_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.interaction.choose option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "title" ) {
            if( entry.second.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "services.interaction.choose title must be a string" );
            }
            result.title = entry.second.as<std::string>();
        } else if( key == "allow_cancel" ||
                   key == "highlight_disabled" || key == "show_descriptions" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.interaction.choose boolean option '" +
                    key + "' must be boolean" );
            }
            if( key == "allow_cancel" ) {
                result.allow_cancel = entry.second.as<bool>();
            } else if( key == "highlight_disabled" ) {
                result.highlight_disabled = entry.second.as<bool>();
            } else {
                result.show_descriptions = entry.second.as<bool>();
            }
        } else {
            throw std::invalid_argument(
                "services.interaction.choose received unknown option '" +
                key + "'" );
        }
    }
    return result;
}


} // namespace cata::lua_platform::interaction_detail

namespace cata::lua_platform
{
using namespace interaction_detail;
prepared_text_input_spec parse_interaction_text_input_spec(
    const sol::object &title, const sol::optional<sol::table> &requested_options )
{
    const sol::object label = read_interaction_text_provider( title, "title" );
    const text_input_options options = read_text_input_options( requested_options );
    prepared_text_input_spec spec;
    // Match the native popup's integer conversion after adding a label's
    // byte length, including widths outside the former 10..240 range.
    spec.width = static_cast<int>( static_cast<std::size_t>( options.width ) +
                                   options.width_text.size() );
    spec.default_text = options.default_text;
    spec.label = evaluate_interaction_text( label, "title" );
    spec.description = evaluate_interaction_text( options.description, "description" );
    spec.identifier = evaluate_interaction_text( options.identifier, "identifier" );
    return spec;
}

prepared_interaction_menu_spec parse_interaction_menu_spec(
    const sol::table &entries, const sol::optional<sol::table> &requested_options )
{
    prepared_interaction_menu_spec spec;
    spec.choices = read_interaction_choices( entries );
    const interaction_choice_options options =
        read_interaction_choice_options( requested_options );
    spec.title = options.title;
    spec.allow_cancel = options.allow_cancel;
    spec.highlight_disabled = options.highlight_disabled;
    spec.desc_enabled = options.show_descriptions ? *options.show_descriptions : std::any_of(
    spec.choices.begin(), spec.choices.end(), []( const prepared_interaction_choice & choice ) {
        return !choice.description.empty();
    } );
    return spec;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
