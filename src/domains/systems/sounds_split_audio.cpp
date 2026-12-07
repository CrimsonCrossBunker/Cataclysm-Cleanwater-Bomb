#include "domains/systems/sounds.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "activities/activity_type.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/items/itype.h" // IWYU pragma: keep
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
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h" // IWYU pragma: keep
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/systems/sounds_split_internal.h"

#if defined(SDL_SOUND)
    static const itype_id fuel_type_battery( "battery" );
    static const itype_id fuel_type_muscle( "muscle" );
    static const itype_id fuel_type_wind( "wind" );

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

std::pair<std::string, std::string> find_active_engine_sound_variant(
    vehicle &veh, const char *sound_id, const std::string &seas_str,
    const bool indoors, const bool night )
{
    std::pair<std::string, std::string> id_and_variant;
    for( const int p : veh.engines ) {
        const vehicle_part &vp = veh.part( p );
        if( !ccb::domains::vehicles::fuel::is_engine_on( veh, vp ) ) {
            continue;
        }
        std::string variant = vp.info().id.str();
        if( ccb::sim::session::has_variant_sound( sound_id, variant, seas_str, indoors, night ) ) {
            // has special sound variant for this vpart id
        } else if( ccb::domains::vehicles::fuel::is_engine_type( veh, vp, fuel_type_muscle ) ) {
            variant = "muscle";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( veh, vp, fuel_type_wind ) ) {
            variant = "wind";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( veh, vp, fuel_type_battery ) ) {
            variant = "electric";
        } else {
            variant = "combustion";
        }
        id_and_variant = std::make_pair( sound_id, variant );
    }
    return id_and_variant;
}

template<typename SafeSpeedFn>
int compute_vehicle_engine_gear( vehicle &veh, const int current_speed, const bool in_reverse,
                                 const int prev_gear, SafeSpeedFn &&safe_speed )
{
    int current_gear;
    if( in_reverse ) {
        current_gear = -1;
    } else if( current_speed == 0 ) {
        current_gear = 0;
    } else if( current_speed > 0 && current_speed <= safe_speed() / 12 ) {
        current_gear = 1;
    } else if( current_speed > safe_speed() / 12 && current_speed <= safe_speed() / 5 ) {
        current_gear = 2;
    } else if( current_speed > safe_speed() / 5 && current_speed <= safe_speed() / 4 ) {
        current_gear = 3;
    } else if( current_speed > safe_speed() / 4 && current_speed <= safe_speed() / 3 ) {
        current_gear = 4;
    } else if( current_speed > safe_speed() / 3 && current_speed <= safe_speed() / 2 ) {
        current_gear = 5;
    } else {
        current_gear = 6;
    }
    if( ccb::domains::vehicles::fuel::has_engine_type( veh, fuel_type_muscle, true ) ||
        ccb::domains::vehicles::fuel::has_engine_type( veh, fuel_type_wind, true ) ) {
        current_gear = prev_gear;
    }
    return current_gear;
}

} // namespace

void sfx::do_vehicle_engine_sfx( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }

    const ccb::sim::WorldRuntime &rt = *world;
    map &here = rt.current_map();

    static const channel ch = channel::interior_engine_sound;
    const Character &player_character = rt.player();
    ccb::internal::sounds_split::SoundWorldState &state =
        ccb::internal::sounds_split::ensure_sound_state( rt );
    if( !player_character.body_state().in_vehicle ) {
        fade_audio_channel( ch, 300 );
        add_msg_debug( debugmode::DF_SOUND, "STOP interior_engine_sound, OUT OF CAR" );
        return;
    }
    if( player_character.in_sleep_state() && !state.audio_muted ) {
        fade_audio_channel( channel::any, 300 );
        state.audio_muted = true;
        return;
    } else if( player_character.in_sleep_state() && state.audio_muted ) {
        return;
    }
    optional_vpart_position vpart_opt = here.veh_at( player_character.pos_bub( here ) );
    vehicle *veh;
    if( vpart_opt.has_value() ) {
        veh = &vpart_opt->vehicle();
    } else {
        return;
    }
    if( !veh->engine_on ) {
        fade_audio_channel( ch, 100 );
        add_msg_debug( debugmode::DF_SOUND, "STOP interior_engine_sound" );
        return;
    }

    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );
    const std::pair<std::string, std::string> id_and_variant =
        find_active_engine_sound_variant( *veh, "engine_working_internal", seas_str, indoors, night );

    if( !is_channel_playing( ch ) ) {
        ccb::sim::session::play_ambient_variant_sound(
            id_and_variant.first, id_and_variant.second,
            seas_str, indoors, night,
            sfx::get_heard_volume( &rt, player_character.pos_bub() ),
            static_cast<int>( ch ), 1000 );
        add_msg_debug( debugmode::DF_SOUND, "START %s %s", id_and_variant.first, id_and_variant.second );
    } else {
        add_msg_debug( debugmode::DF_SOUND, "PLAYING" );
    }
    int current_speed = veh->velocity;
    bool in_reverse = false;
    if( current_speed <= -1 ) {
        current_speed = current_speed * -1;
        in_reverse = true;
    }
    // Getting the safe speed for a stationary vehicle is expensive and unnecessary, so the calculation
    // is delayed until it is needed.
    std::optional<int> safe_speed_cached;
    auto safe_speed = [veh, &safe_speed_cached, &here]() {
        if( !safe_speed_cached ) {
            safe_speed_cached = veh->safe_velocity( here );
        }
        return *safe_speed_cached;
    };
    const int current_gear =
        compute_vehicle_engine_gear( *veh, current_speed, in_reverse, state.previous_gear, safe_speed );

    if( !veh->is_autodriving ) {
        if( current_gear > state.previous_gear ) {
            ccb::sim::session::play_positional_variant_sound(
                "vehicle", "gear_shift", seas_str, indoors, night,
                get_heard_volume( &rt, player_character.pos_bub() ), 0.0, 0.8, 0.8 );
            add_msg_debug( debugmode::DF_SOUND, "GEAR UP" );
        } else if( current_gear < state.previous_gear ) {
            ccb::sim::session::play_positional_variant_sound(
                "vehicle", "gear_shift", seas_str, indoors, night,
                get_heard_volume( &rt, player_character.pos_bub() ), 0.0, 1.2, 1.2 );
            add_msg_debug( debugmode::DF_SOUND, "GEAR DOWN" );
        }
    }
    double pitch = 1.0;
    if( current_gear != 0 ) {
        if( current_gear == -1 ) {
            pitch = 1.2;
        } else if( safe_speed() != 0 ) {
            pitch = 1.0 - static_cast<double>( current_speed ) / static_cast<double>( safe_speed() );
            pitch = std::max( pitch, 0.5 );
        }
    }

    if( !veh->is_autodriving && current_speed != state.previous_speed ) {
        ccb::sim::session::stop_reserved_channel( static_cast<int>( ch ), 0 );
        add_msg_debug( debugmode::DF_SOUND, "STOP speed %d =/= %d", current_speed,
                       state.previous_speed );
        ccb::sim::session::play_ambient_variant_sound(
            id_and_variant.first, id_and_variant.second,
            seas_str, indoors, night,
            sfx::get_heard_volume( &rt, player_character.pos_bub() ),
            static_cast<int>( ch ), 1000, pitch );
        add_msg_debug( debugmode::DF_SOUND, "PITCH %f", pitch );
    }
    state.previous_speed = current_speed;
    state.previous_gear = current_gear;
}

void sfx::do_vehicle_exterior_engine_sfx( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    map &here = rt.current_map();

    static const channel ch = channel::exterior_engine_sound;
    const Character &player_character = rt.player();
    ccb::internal::sounds_split::SoundWorldState &state =
        ccb::internal::sounds_split::ensure_sound_state( rt );
    // early bail-outs for efficiency
    if( player_character.body_state().in_vehicle ) {
        fade_audio_channel( ch, 300 );
        add_msg_debug( debugmode::DF_SOUND, "STOP exterior_engine_sound, IN CAR" );
        return;
    }
    if( player_character.in_sleep_state() && !state.audio_muted ) {
        fade_audio_channel( channel::any, 300 );
        state.audio_muted = true;
        return;
    } else if( player_character.in_sleep_state() && state.audio_muted ) {
        return;
    }

    VehicleList vehs = here.get_vehicles();
    unsigned char noise_factor = 0;
    unsigned char vol = 0;
    vehicle *veh = nullptr;

    for( wrapped_vehicle vehicle : vehs ) {
        if( vehicle.v->vehicle_noise > 0 &&
            vehicle.v->vehicle_noise -
            sound_distance( player_character.pos_bub( here ), vehicle.v->pos_bub( here ) ) > noise_factor ) {

            noise_factor = vehicle.v->vehicle_noise - sound_distance( player_character.pos_bub( here ),
                           vehicle.v->pos_bub( here ) );
            veh = vehicle.v;
        }
    }
    if( !noise_factor || !veh ) {
        fade_audio_channel( ch, 300 );
        add_msg_debug( debugmode::DF_SOUND, "STOP exterior_engine_sound, NO NOISE" );
        return;
    }

    vol = 128 * noise_factor / veh->vehicle_noise; // 128 = MIX_MAX_VOLUME equivalent
    std::pair<std::string, std::string> id_and_variant;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( player_character );
    const bool night = is_night( rt, now );

    for( const int p : veh->engines ) {
        const vehicle_part &vp = veh->part( p );
        if( !ccb::domains::vehicles::fuel::is_engine_on( *(veh),  vp ) ) {
            continue;
        }
        std::string variant = vp.info().id.str();
        if( ccb::sim::session::has_variant_sound( "engine_working_external", variant, seas_str, indoors,
                night ) ) {
            // has special sound variant for this vpart id
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *(veh),  vp, fuel_type_muscle ) ) {
            variant = "muscle";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *(veh),  vp, fuel_type_wind ) ) {
            variant = "wind";
        } else if( ccb::domains::vehicles::fuel::is_engine_type( *(veh),  vp, fuel_type_battery ) ) {
            variant = "electric";
        } else {
            variant = "combustion";
        }
        id_and_variant = std::make_pair( "engine_working_external", variant );
    }

    if( is_channel_playing( ch ) ) {
        if( state.engine_external_id_and_variant == id_and_variant ) {
            ccb::sim::session::set_reserved_channel_position(
                static_cast<int>( ch ),
                static_cast<int>( to_degrees( get_heard_angle( &rt, veh->pos_bub( here ) ) ) ), 0 );
            set_channel_volume( ch, vol );
            add_msg_debug( debugmode::DF_SOUND, "PLAYING exterior_engine_sound, vol: ex:%d true:%d", vol,
                           ccb::sim::session::get_reserved_channel_volume( static_cast<int>( ch ) ) );
        } else {
            state.engine_external_id_and_variant = id_and_variant;
            ccb::sim::session::stop_reserved_channel( static_cast<int>( ch ), 0 );
            add_msg_debug( debugmode::DF_SOUND, "STOP exterior_engine_sound, change id/var" );
            ccb::sim::session::play_ambient_variant_sound(
                id_and_variant.first, id_and_variant.second,
                seas_str, indoors, night, 128, static_cast<int>( ch ), 0 );
            ccb::sim::session::set_reserved_channel_position(
                static_cast<int>( ch ),
                static_cast<int>( to_degrees( get_heard_angle( &rt, veh->pos_bub( here ) ) ) ), 0 );
            set_channel_volume( ch, vol );
            add_msg_debug( debugmode::DF_SOUND, "START exterior_engine_sound %s %s vol: %d",
                           id_and_variant.first,
                           id_and_variant.second,
                           ccb::sim::session::get_reserved_channel_volume( static_cast<int>( ch ) ) );
        }
    } else {
        ccb::sim::session::play_ambient_variant_sound(
            id_and_variant.first, id_and_variant.second,
            seas_str, indoors, night, 128, static_cast<int>( ch ), 0 );
        add_msg_debug( debugmode::DF_SOUND, "Vol: %d %d", vol,
                       ccb::sim::session::get_reserved_channel_volume( static_cast<int>( ch ) ) );
        ccb::sim::session::set_reserved_channel_position(
            static_cast<int>( ch ),
            static_cast<int>( to_degrees( get_heard_angle( &rt, veh->pos_bub( here ) ) ) ), 0 );
        add_msg_debug( debugmode::DF_SOUND, "Vol: %d %d", vol,
                       ccb::sim::session::get_reserved_channel_volume( static_cast<int>( ch ) ) );
        set_channel_volume( ch, vol );
        add_msg_debug( debugmode::DF_SOUND, "START exterior_engine_sound NEW %s %s vol: ex:%d true:%d",
                       id_and_variant.first,
                       id_and_variant.second, vol,
                       ccb::sim::session::get_reserved_channel_volume( static_cast<int>( ch ) ) );
    }
}


namespace
{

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
        if( sfx::is_channel_playing( ch ) ) {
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
        !state.previous_is_night.has_value() || state.previous_is_night.value() != night;
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( player_character );
    // Step in at night time / we are not indoors
    if( night && !is_sheltered &&
        !is_channel_playing( channel::nighttime_outdoors_env ) && !is_deaf ) {
        fade_audio_group( group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "nighttime", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( channel::nighttime_outdoors_env ), 1000 );
        // Step in at day time / we are not indoors
    } else if( !night && !is_channel_playing( channel::daytime_outdoors_env ) &&
               !is_sheltered && !is_deaf ) {
        fade_audio_group( group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "daytime", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( channel::daytime_outdoors_env ), 1000 );
    }
    // We are underground
    if( ( is_underground && !is_channel_playing( channel::underground_env ) &&
          !is_deaf ) || ( is_underground &&
                          weather_changed && !is_deaf ) ) {
        fade_audio_group( group::weather, 1000 );
        fade_audio_group( group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "underground", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( channel::underground_env ), 1000 );
        // We are indoors
    } else if( ( is_sheltered && !is_underground &&
                 !is_channel_playing( channel::indoors_env ) && !is_deaf ) ||
               ( is_sheltered && !is_underground &&
                 weather_changed && !is_deaf ) ) {
        fade_audio_group( group::weather, 1000 );
        fade_audio_group( group::time_of_day, 1000 );
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "indoors", seas_str,
            indoors, night, heard_volume,
            static_cast<int>( channel::indoors_env ), 1000 );
    }

    // We are indoors and it is also raining
    if( cur_weather->rains &&
        cur_weather->precip != precip_class::very_light &&
        !is_underground && is_sheltered && !is_channel_playing( channel::indoors_rain_env ) ) {
        ccb::sim::session::play_ambient_variant_sound(
            "environment", "indoors_rain", seas_str, indoors,
            night, heard_volume, static_cast<int>( channel::indoors_rain_env ), 1000 );
    }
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
        end_sfx_timestamp = std::chrono::high_resolution_clock::now();
        sfx_time = end_sfx_timestamp - start_sfx_timestamp;
        if( sfx_time < std::chrono::milliseconds( 80 ) ) {
            return;
        }
    }
    const tripoint_bub_ms source = source_arg.pos_bub();
    int heard_volume = get_heard_volume( world, source );
    if( heard_volume <= 30 ) {
        heard_volume = 30;
    }

    ammotype ammo_type = ccb::domains::items::loaded_ammo( firing ).ammo_type();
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
        start_sfx_timestamp = std::chrono::high_resolution_clock::now();
    }
}

#endif // defined(SDL_SOUND)
