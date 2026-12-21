

#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/debug.h"
#include "domains/items/itype.h" // IWYU pragma: keep
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h" // IWYU pragma: keep
#include "domains/npc/npc.h"
#include "domains/map/map.h"

#if defined(SDL_SOUND)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "activities/activity_type.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/systems/sounds_internal.h"

namespace ccb::internal::sounds_split
{
bool &audio_muted_flag( const ccb::sim::WorldRuntime &world )
{
    return ensure_sound_state( world ).audio_muted;
}

std::chrono::high_resolution_clock::duration sample_sfx_elapsed(
    const ccb::sim::WorldRuntime &world )
{
    const SoundWorldState &state = ensure_sound_state( world );
    return std::chrono::high_resolution_clock::now() - state.start_sfx_timestamp;
}

void mark_sfx_timestamp( const ccb::sim::WorldRuntime &world )
{
    ensure_sound_state( world ).start_sfx_timestamp = std::chrono::high_resolution_clock::now();
}
} // namespace ccb::internal::sounds_split

using ccb::internal::sounds_split::season_str;
using ccb::internal::sounds_split::sound_distance;

void sfx::fade_audio_group( group group, int duration )
{
    if( test_mode ) {
        return;
    }
    ccb::sim::session::fade_audio_group( static_cast<int>( group ), duration );
}

void sfx::fade_audio_channel( channel channel, int duration )
{
    if( test_mode ) {
        return;
    }
    if( channel == channel::any ) {
        ccb::sim::session::stop_all_sfx( duration );
    } else {
        ccb::sim::session::stop_reserved_channel( static_cast<int>( channel ), duration );
    }
}

bool sfx::is_channel_playing( channel channel )
{
    if( test_mode ) {
        return false;
    }
    return ccb::sim::session::is_reserved_channel_playing( static_cast<int>( channel ) );
}

void sfx::stop_sound_effect_fade( channel channel, int duration )
{
    if( test_mode ) {
        return;
    }
    ccb::sim::session::stop_reserved_channel( static_cast<int>( channel ), duration );
}

void sfx::stop_sound_effect_timed( channel /*channel*/, int /*time*/ )
{
    // Mix_ExpireChannel has no callers in the codebase; retained as a
    // no-op for ABI stability of sfx::. The backend intentionally does
    // not expose a timed-expiry verb.
}

int sfx::set_channel_volume( channel channel, int volume )
{
    if( test_mode ) {
        return 0;
    }
    return ccb::sim::session::set_reserved_channel_volume( static_cast<int>( channel ), volume );
}

namespace
{

bool ambient_channel_active( const sfx::channel ch )
{
    return sfx::is_channel_playing( ch ) &&
           !ccb::sim::session::is_reserved_channel_fading_out( static_cast<int>( ch ) );
}

std::set<sfx::channel> active_outdoor_weather_channels( const bool first_only )
{
    static const std::set<sfx::channel> outdoor_channels {
        sfx::channel::outdoors_snow_env,
        sfx::channel::outdoors_flurry_env,
        sfx::channel::outdoors_thunderstorm_env,
        sfx::channel::outdoors_rainstorm_env,
        sfx::channel::outdoors_rain_env,
        sfx::channel::outdoors_drizzle_env,
        sfx::channel::outdoor_blizzard,
        sfx::channel::outdoors_clear_env,
        sfx::channel::outdoors_sunny_env,
        sfx::channel::outdoors_cloudy_env,
        sfx::channel::outdoors_portal_storm_env
    };
    std::set<sfx::channel> active_channels;
    for( const sfx::channel &ch : outdoor_channels ) {
        if( ambient_channel_active( ch ) ) {
            active_channels.emplace( ch );
            if( first_only ) {
                return active_channels;
            }
        }
    }
    return active_channels;
}

void play_outdoor_weather_ambient( const weather_sound_category category,
                                   const std::string &seas_str, const bool indoors,
                                   const bool night, const int heard_volume )
{
    // We are outside and there is audible weather
    switch( category ) {
        case weather_sound_category::drizzle:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_DRIZZLE", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_drizzle_env ), 1000 );
            break;
        case weather_sound_category::rainy:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_RAINY", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_rain_env ), 1000 );
            break;
        case weather_sound_category::rainstorm:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_RAINSTORM", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_rainstorm_env ), 1000 );
            break;
        case weather_sound_category::thunder:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_THUNDER", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_thunderstorm_env ), 1000 );
            break;
        case weather_sound_category::flurries:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_FLURRIES", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_flurry_env ), 1000 );
            break;
        case weather_sound_category::snowstorm:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_SNOWSTORM", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoor_blizzard ), 1000 );
            break;
        case weather_sound_category::snow:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_SNOW", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_snow_env ), 1000 );
            break;
        case weather_sound_category::silent:
            break;
        case weather_sound_category::portal_storm:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_PORTAL_STORM", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_portal_storm_env ), 1000 );
            break;
        case weather_sound_category::clear:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_CLEAR", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_clear_env ), 1000 );
            break;
        case weather_sound_category::sunny:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_SUNNY", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_sunny_env ), 1000 );
            break;
        case weather_sound_category::cloudy:
            ccb::sim::session::play_ambient_variant_sound(
                "environment", "WEATHER_CLOUDY", seas_str,
                indoors, night, heard_volume,
                static_cast<int>( sfx::channel::outdoors_cloudy_env ), 1000 );
            break;
        case weather_sound_category::last:
            debugmsg( "Invalid weather sound category." );
            break;
    }
}

void update_ambient_shelter_and_tod( const bool is_underground, const bool is_sheltered,
                                     const bool is_deaf, const bool weather_changed,
                                     const std::string &seas_str, const bool indoors,
                                     const bool night, const int heard_volume,
                                     const weather_type_id &cur_weather )
{
    if( night && !is_sheltered &&
        !ambient_channel_active( sfx::channel::nighttime_outdoors_env ) && !is_deaf ) {
        sfx::fade_audio_group( sfx::group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "nighttime", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( sfx::channel::nighttime_outdoors_env ), 1000 );
    } else if( !night && !ambient_channel_active( sfx::channel::daytime_outdoors_env ) &&
               !is_sheltered && !is_deaf ) {
        sfx::fade_audio_group( sfx::group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "daytime", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( sfx::channel::daytime_outdoors_env ), 1000 );
    }
    if( ( is_underground && !ambient_channel_active( sfx::channel::underground_env ) &&
          !is_deaf ) || ( is_underground && weather_changed && !is_deaf ) ) {
        sfx::fade_audio_group( sfx::group::weather, 1000 );
        sfx::fade_audio_group( sfx::group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "underground", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( sfx::channel::underground_env ), 1000 );
    } else if( ( is_sheltered && !is_underground &&
                 !ambient_channel_active( sfx::channel::indoors_env ) && !is_deaf ) ||
               ( is_sheltered && !is_underground && weather_changed && !is_deaf ) ) {
        sfx::fade_audio_group( sfx::group::weather, 1000 );
        sfx::fade_audio_group( sfx::group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "indoors", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( sfx::channel::indoors_env ), 1000 );
    }
    if( cur_weather->rains && cur_weather->precip != precip_class::very_light &&
        !is_underground && is_sheltered &&
        !ambient_channel_active( sfx::channel::indoors_rain_env ) ) {
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "indoors_rain", seas_str, indoors,
            night, heard_volume, static_cast<int>( sfx::channel::indoors_rain_env ), 1000 );
    }
}

} // namespace

void sfx::do_ambient( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *world;
    const Character &player_character = rt.player();
    ccb::internal::sounds_split::SoundWorldState &state =
        ccb::internal::sounds_split::ensure_sound_state( rt );
    if( player_character.in_sleep_state() && !state.audio_muted ) {
        fade_audio_channel( channel::any, 300 );
        state.audio_muted = true;
        return;
    } else if( player_character.in_sleep_state() && state.audio_muted ) {
        return;
    }
    state.audio_muted = false;
    const bool is_deaf = player_character.is_deaf();
    const map &here = rt.current_map();
    const tripoint_bub_ms player_pos = player_character.pos_bub( here );
    const int heard_volume = get_heard_volume( &rt, player_pos );
    const bool is_underground = player_character.posz() < 0;
    const optional_vpart_position vp = here.veh_at( player_pos );
    const bool is_sheltered = !here.is_outside( player_pos ) || player_pos.z() < 0 ||
                              ( vp && vp->is_inside() );
    const time_point now = calendar::now( rt );
    const bool night = is_night( rt, now );
    const weather_type_id &cur_weather = ( *rt.weather() ).weather_id;
    const bool weather_changed =
        cur_weather != state.previous_weather ||
        !state.previous_is_night.has_value() || state.previous_is_night.value() != night ||
        !state.previous_sheltered.has_value() || state.previous_sheltered.value() != is_sheltered;
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( player_character );

    update_ambient_shelter_and_tod(
        is_underground, is_sheltered, is_deaf, weather_changed,
        seas_str, indoors, night, heard_volume, cur_weather );

    if( !is_sheltered && !is_deaf &&
        cur_weather->sound_category != weather_sound_category::silent ) {
        if( weather_changed || active_outdoor_weather_channels( true ).empty() ) {
            fade_audio_group( group::weather, 1000 );
            for( const channel &ch : active_outdoor_weather_channels( false ) ) {
                fade_audio_channel( ch, 1000 );
            }
            play_outdoor_weather_ambient( cur_weather->sound_category, seas_str,
                                          indoors, night, heard_volume );
        }
    } else {
        // Sheltered, deaf, or silent weather.
        // Don't play outdoor weather, fade out active audio channels
        std::set<channel> outdoor_active = active_outdoor_weather_channels( false );
        for( const channel &ch : outdoor_active ) {
            fade_audio_channel( ch, 1000 );
        }
    }
    // Keep track of weather to compare for next iteration
    state.previous_weather = cur_weather;
    state.previous_is_night = night;
    state.previous_sheltered = is_sheltered;
}

// firing is the item that is fired. It may be the wielded gun, but it can also be an attached
// gunmod. p is the character that is firing, this may be a pseudo-character (used by monattack/
// vehicle turrets) or an NPC.
void sfx::generate_gun_sound( const ccb::sim::WorldRuntime *const world,
                              const Character &source_arg, const item &firing, int rpm,
                              int shot_index, std::chrono::steady_clock::time_point burst_start )
{
    if( test_mode || world == nullptr ) {
        return;
    }

    if( rpm <= 0 ) {
        const auto sfx_time = ccb::internal::sounds_split::sample_sfx_elapsed( *world );
        if( sfx_time < std::chrono::milliseconds( 80 ) ) {
            return;
        }
    }
    const tripoint_bub_ms source = source_arg.pos_bub();
    int heard_volume = get_heard_volume( world, source );
    if( heard_volume <= 30 ) {
        heard_volume = 30;
    }

    const itype *adata = ccb::domains::items::ammo_data( firing );
    ammotype ammo_type = ( adata && adata->ammo ) ? adata->ammo->type : ammotype::NULL_ID();
    itype_id weapon_id = firing.typeId();
    units::angle angle = 0_degrees;
    int distance = 0;
    std::string selected_sound;
    const ccb::sim::WorldRuntime &rt = *world;
    const Character &player_character = rt.player();
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    // this does not mean p == avatar (it could be a vehicle turret)
    if( player_character.pos_bub() == source ) {
        selected_sound = "";

        const auto mods = ccb::domains::items::gunmods( firing );
        if( std::any_of( mods.begin(), mods.end(),
        []( const item * e ) {
        return e->type->gunmod->loudness_multiplier < 1.0f;
    } ) && ccb::domains::items::gun_skill( firing ).str() != "archery" ) {
            selected_sound = "_suppressed";
        }
    } else {
        angle = get_heard_angle( world, source );
        distance = sound_distance( player_character.pos_bub(), source );
        if( distance <= 17 ) {
            selected_sound = "";
        } else {
            selected_sound = "_distant";
        }
    }

    std::string id = "fire_gun" + selected_sound;
    std::string variant = "default";
    if( ccb::sim::session::has_exact_variant_sound( id, weapon_id.str(), seas_str, indoors, night ) ) {
        variant = weapon_id.str();
    } else if( !ammo_type.is_null() &&
               ccb::sim::session::has_exact_variant_sound(
                   "fire_ammo" + selected_sound, ammo_type.str(), seas_str, indoors, night ) ) {
        id = "fire_ammo" + selected_sound;
        variant = ammo_type.str();
    } else if( !ccb::sim::session::has_exact_variant_sound( id, variant, seas_str, indoors,
               night ) ) {
        id = "fire_gun";
    }

    if( rpm > 0 ) {
        ccb::sim::session::queue_gunshot(
            ccb::sim::session::QueuedSoundSpec{
                std::move( id ), std::move( variant ), seas_str, indoors, night,
                heard_volume, to_degrees( angle ), 0
            }, burst_start, rpm, shot_index );
    } else {
        ccb::sim::session::play_positional_variant_sound(
            id, variant, seas_str, indoors, night, heard_volume, to_degrees( angle ), 0.8, 1.2 );
        ccb::internal::sounds_split::mark_sfx_timestamp( *world );
    }
}

#endif // defined(SDL_SOUND)
