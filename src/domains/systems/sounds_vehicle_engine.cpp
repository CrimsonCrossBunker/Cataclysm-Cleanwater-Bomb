#include "domains/systems/sounds.h"

#if defined(SDL_SOUND)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "domains/character/character.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/sounds_internal.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"

namespace
{

using ccb::internal::sounds_split::engine_loop_voice;
using ccb::internal::sounds_split::ensure_sound_state;
using ccb::internal::sounds_split::season_str;
using ccb::internal::sounds_split::sound_distance;
using ccb::internal::sounds_split::SoundWorldState;

const itype_id fuel_type_battery( "battery" );
const itype_id fuel_type_muscle( "muscle" );
const itype_id fuel_type_wind( "wind" );

struct EngineLoopContext {
    const ccb::sim::WorldRuntime &rt;
    SoundWorldState &state;
    const std::string &season;
    bool indoors = false;
    bool night = false;
    bool internal = false;
    int volume = 0;
    units::angle angle = 0_degrees;
};

const vehicle_part *find_loudest_active_engine( const vehicle &veh )
{
    const vehicle_part *engine = nullptr;
    for( const int p : veh.engines ) {
        const vehicle_part &candidate = veh.part( p );
        if( !ccb::domains::vehicles::fuel::is_engine_on( veh, candidate ) ) {
            continue;
        }
        if( !engine || candidate.info().power > engine->info().power ) {
            engine = &candidate;
        }
    }
    return engine;
}

std::string engine_family_name( const vehicle &veh, const vehicle_part &engine )
{
    if( ccb::domains::vehicles::fuel::is_engine_type( veh, engine, fuel_type_muscle ) ) {
        return "muscle";
    }
    if( ccb::domains::vehicles::fuel::is_engine_type( veh, engine, fuel_type_wind ) ) {
        return "wind";
    }
    if( ccb::domains::vehicles::fuel::is_engine_type( veh, engine, fuel_type_battery ) ) {
        return "electric";
    }
    return "combustion";
}

void update_engine_voice( const sfx::channel ch, engine_loop_voice &voice,
                          const vehicle &veh, const std::string &id, const std::string &variant,
                          const EngineLoopContext &ctx, const int volume,
                          const double playback_rate )
{
    const std::string key = id + ":" + variant;
    const std::int64_t veh_uid = veh.uid().get_value();
    if( voice.key != key || voice.vehicle_id != veh_uid || !sfx::is_channel_playing( ch ) ) {
        ccb::sim::session::stop_reserved_channel( static_cast<int>( ch ), 0 );
        ccb::sim::session::play_ambient_variant_sound(
            id, variant, ctx.season, ctx.indoors, ctx.night,
            volume, static_cast<int>( ch ), 120, 1.0 / playback_rate );
        voice.key = key;
        voice.vehicle_id = veh_uid;
    }
    ccb::sim::session::set_reserved_channel_playback_rate(
        static_cast<int>( ch ), static_cast<float>( playback_rate ) );
    sfx::set_channel_volume( ch, volume );
    ccb::sim::session::set_reserved_channel_position(
        static_cast<int>( ch ), static_cast<int>( units::to_degrees( ctx.angle ) ), 0 );
}

void maybe_play_shift_transient( const vehicle &veh, const std::string &id,
                                 const std::string &engine_id, const EngineLoopContext &ctx )
{
    if( !ctx.internal ) {
        return;
    }
    const std::int64_t veh_uid = veh.uid().get_value();
    const time_point current_turn =
        time_point::from_turn( static_cast<int>( ctx.rt.clock().current_turn() ) );
    if( ctx.state.previous_engine_vehicle == veh_uid &&
        ctx.state.previous_transmission_shift != veh.last_transmission_shift &&
        veh.last_transmission_shift == current_turn ) {
        const std::string transient = engine_id + "/shift";
        if( ccb::sim::session::has_exact_variant_sound(
                id, transient, ctx.season, ctx.indoors, ctx.night ) ) {
            ccb::sim::session::play_positional_variant_sound(
                id, transient, ctx.season, ctx.indoors, ctx.night,
                ctx.volume, units::to_degrees( ctx.angle ) );
        } else {
            ccb::sim::session::play_positional_variant_sound(
                "vehicle", "gear_shift", ctx.season, ctx.indoors, ctx.night,
                ctx.volume, units::to_degrees( ctx.angle ) );
        }
    }
    ctx.state.previous_engine_vehicle = veh_uid;
    ctx.state.previous_transmission_shift = veh.last_transmission_shift;
}

bool try_modern_engine_loops( const vehicle &veh, const vpslot_engine &spec,
                              const std::string &id, const std::string &engine_id,
                              const std::string &family, const std::string &state_name,
                              const double rpm, const double redline, const double normalized,
                              const EngineLoopContext &ctx )
{
    const sfx::channel low_channel = ctx.internal ? sfx::channel::interior_engine_sound :
                                     sfx::channel::exterior_engine_sound;
    const sfx::channel high_channel = ctx.internal ? sfx::channel::interior_engine_blend :
                                      sfx::channel::exterior_engine_blend;
    const auto present = [&]( const std::string & variant ) {
        return ccb::sim::session::has_exact_variant_sound(
                   id, variant, ctx.season, ctx.indoors, ctx.night );
    };
    const std::array<std::string, 3> bands = { "low", "mid", "high" };
    const int band = std::min( 1, static_cast<int>( normalized * 2 ) );
    const double blend = normalized * 2 - band;
    const int voice_base = ctx.internal ? 0 : 2;
    for( const std::string &identity : {
             engine_id, family
         } ) {
        const std::string prefix = identity + "/" + state_name;
        if( present( prefix + "/" + bands[band] ) && present( prefix + "/" + bands[band + 1] ) ) {
            for( int side = 0; side < 2; ++side ) {
                const int sample = band + side;
                const double sample_rpm = std::max(
                                              1.0, spec.idle_rpm + ( redline - spec.idle_rpm ) * sample / 2.0 );
                const double rate = std::clamp( rpm / sample_rpm, 0.5, 2.0 );
                const int gain = static_cast<int>(
                                     ctx.volume * std::sqrt( side ? blend : 1.0 - blend ) );
                update_engine_voice( side ? high_channel : low_channel,
                                     ctx.state.engine_voices[voice_base + side], veh, id,
                                     prefix + "/" + bands[sample], ctx, gain, rate );
            }
            return true;
        }
        if( present( prefix ) ) {
            sfx::fade_audio_channel( high_channel, 120 );
            update_engine_voice( low_channel, ctx.state.engine_voices[voice_base], veh, id,
                                 prefix, ctx, ctx.volume, 1.0 );
            return true;
        }
    }
    return false;
}

void play_legacy_engine_loop( const vehicle &veh, const vehicle_part &engine,
                              const vpslot_engine &spec, const std::string &family,
                              const double normalized, const EngineLoopContext &ctx )
{
    const sfx::channel low_channel = ctx.internal ? sfx::channel::interior_engine_sound :
                                     sfx::channel::exterior_engine_sound;
    const sfx::channel high_channel = ctx.internal ? sfx::channel::interior_engine_blend :
                                      sfx::channel::exterior_engine_blend;
    sfx::fade_audio_channel( high_channel, 120 );
    const std::string legacy_id =
        ctx.internal ? "engine_working_internal" : "engine_working_external";
    std::string variant = family;
    for( const std::string &identity : {
             engine.info().id.str(), engine.info().looks_like, family
         } ) {
        if( !identity.empty() &&
            ccb::sim::session::has_exact_variant_sound(
                legacy_id, identity, ctx.season, ctx.indoors, ctx.night ) ) {
            variant = identity;
            break;
        }
    }
    double playback_rate = 1.0;
    if( family == "combustion" || family == "electric" ) {
        if( spec.rated_rpm > 0 ) {
            // Legacy loops have no sample RPM metadata; map idle through redline to 1x through 2x.
            playback_rate += normalized;
        } else if( veh.velocity != 0 ) {
            const int safe_speed = std::abs( veh.safe_velocity( ctx.rt.current_map() ) );
            if( safe_speed > 0 ) {
                const double speed_ratio =
                    std::abs( veh.velocity ) / static_cast<double>( safe_speed );
                playback_rate = 1.0 / std::max( 0.5, 1.0 - speed_ratio );
            }
        }
    }
    update_engine_voice( low_channel, ctx.state.engine_voices[ctx.internal ? 0 : 2], veh,
                         legacy_id, variant, ctx, ctx.volume, playback_rate );
}

void vehicle_engine_loops( const ccb::sim::WorldRuntime &rt, vehicle &veh,
                           const bool internal, const int volume, const units::angle angle )
{
    const sfx::channel low_channel = internal ? sfx::channel::interior_engine_sound :
                                     sfx::channel::exterior_engine_sound;
    const sfx::channel high_channel = internal ? sfx::channel::interior_engine_blend :
                                      sfx::channel::exterior_engine_blend;
    const Character &listener = rt.player();
    const time_point now = time_point::from_turn( static_cast<int>( rt.clock().current_turn() ) );
    const std::string season = season_str( season_of_year( rt, now ) );
    const bool indoors = !is_creature_outside( listener );
    const bool night = is_night( rt, now );
    const vehicle_part *const engine = find_loudest_active_engine( veh );
    if( !engine || !engine->info().engine_info ) {
        sfx::fade_audio_channel( low_channel, 200 );
        sfx::fade_audio_channel( high_channel, 200 );
        return;
    }
    SoundWorldState &state = ensure_sound_state( rt );
    const EngineLoopContext ctx{ rt, state, season, indoors, night, internal, volume, angle };
    const std::string family = engine_family_name( veh, *engine );
    const std::string engine_id = engine->info().id.str();
    const std::string id = internal ? "vehicle_engine_internal" : "vehicle_engine_external";
    maybe_play_shift_transient( veh, id, engine_id, ctx );
    std::string engine_state = veh.engine_sound_state( *engine );
    if( engine_state == "shift" ) {
        engine_state = veh.engine_load > 0.6 ? "acceleration" : "cruise";
    }
    const vpslot_engine &spec = *engine->info().engine_info;
    const double rpm = std::max( 1.0, veh.engine_rpm( *engine ) );
    const double redline = std::max( spec.idle_rpm + 1, veh.engine_redline( *engine ) );
    const double normalized =
        std::clamp( ( rpm - spec.idle_rpm ) / ( redline - spec.idle_rpm ), 0.0, 1.0 );
    if( try_modern_engine_loops( veh, spec, id, engine_id, family, engine_state,
                                 rpm, redline, normalized, ctx ) ) {
        return;
    }
    play_legacy_engine_loop( veh, *engine, spec, family, normalized, ctx );
}

} // namespace

void sfx::do_vehicle_engine_sfx( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const Character &listener = rt.player();
    map &here = rt.current_map();
    vehicle *const veh = listener.body_state().in_vehicle ?
                         veh_pointer_or_null( here.veh_at( listener.pos_bub( here ) ) ) : nullptr;
    if( listener.in_sleep_state() || !veh || !veh->engine_on ) {
        fade_audio_channel( channel::interior_engine_sound, 200 );
        fade_audio_channel( channel::interior_engine_blend, 200 );
        return;
    }
    vehicle_engine_loops( rt, *veh, true, get_heard_volume( &rt, listener.pos_bub() ),
                          0_degrees );
}

void sfx::do_vehicle_exterior_engine_sfx( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode || world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    map &here = rt.current_map();
    const Character &player_character = rt.player();
    SoundWorldState &state = ensure_sound_state( rt );
    if( player_character.body_state().in_vehicle ) {
        fade_audio_channel( channel::exterior_engine_sound, 300 );
        fade_audio_channel( channel::exterior_engine_blend, 300 );
        add_msg_debug( debugmode::DF_SOUND, "STOP exterior_engine_sound, IN CAR" );
        return;
    }
    if( player_character.in_sleep_state() ) {
        if( !state.audio_muted ) {
            fade_audio_channel( channel::any, 300 );
            state.audio_muted = true;
        }
        return;
    }
    unsigned char noise_factor = 0;
    vehicle *veh = nullptr;
    const tripoint_bub_ms listener_pos = player_character.pos_bub( here );
    const int minz = here.supports_zlevels() ? here.min_z() : here.abs_sub.z();
    const int maxz = here.supports_zlevels() ? here.max_z() : here.abs_sub.z();
    for( int zlev = minz; zlev <= maxz; ++zlev ) {
        const level_cache *const lc = here.get_cache_lazy( zlev );
        if( lc == nullptr || lc->active_vehicle_list.empty() ) {
            continue;
        }
        for( vehicle *const entry : lc->active_vehicle_list ) {
            if( entry == nullptr || entry->vehicle_noise <= 0 ) {
                continue;
            }
            const int dist = sound_distance( listener_pos, entry->pos_bub( here ) );
            if( entry->vehicle_noise - dist > noise_factor ) {
                noise_factor = entry->vehicle_noise - dist;
                veh = entry;
            }
        }
    }
    if( !noise_factor || !veh ) {
        fade_audio_channel( channel::exterior_engine_sound, 300 );
        fade_audio_channel( channel::exterior_engine_blend, 300 );
        add_msg_debug( debugmode::DF_SOUND, "STOP exterior_engine_sound, NO NOISE" );
        return;
    }
    const int vol = 128 * noise_factor / veh->vehicle_noise; // 128 = MIX_MAX_VOLUME equivalent
    vehicle_engine_loops( rt, *veh, false, vol, get_heard_angle( &rt, veh->pos_bub( here ) ) );
}

#endif // defined(SDL_SOUND)
