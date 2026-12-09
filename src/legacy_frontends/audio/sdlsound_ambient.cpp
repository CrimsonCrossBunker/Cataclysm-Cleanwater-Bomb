#if defined(SDL_SOUND)

#include "legacy_frontends/audio/sdlsound.h"
#include "legacy_frontends/audio/sdlsound_internal.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/game/sim_world.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/profiling.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/units.h"
#include "game.h"
#include "legacy_frontends/audio/music.h"
#include "legacy_frontends/audio/sound_backend.h"
#include "legacy_frontends/audio/sound_effect_queue.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "session/multiplayer/mp_gamestate.h"

namespace audio_internal = ccb::legacy_frontends::audio_internal;

namespace
{
sound_backend::music_source *current_music = nullptr;
int current_music_track_volume = 0;
std::string current_playlist;
std::optional<std::string> temporary_music_playlist;
size_t current_playlist_at = 0;
size_t absolute_playlist_at = 0;
std::vector<std::size_t> playlist_indexes;
sfx::sound_effect_queue sound_queue;

void music_finished_cb();

void play_music_file( const std::string &filename, const int volume, const bool absolute_path )
{
    if( test_mode ) {
        return;
    }

    if( !audio_internal::check_sound( volume ) ) {
        return;
    }

    const std::string path = absolute_path ? filename :
                             ( audio_internal::current_soundpack_path() /
                               filename ).get_unrelative_path().u8string();
    current_music = sound_backend::load_music( path );
    if( current_music == nullptr ) {
        return;
    }
    sound_backend::set_music_volume( volume * get_option<int>( "MUSIC_VOLUME" ) / 100 );

    if( !sound_backend::play_music( current_music, 0, 0 ) ) {
        return;
    }
    sound_backend::set_music_finished_cb( music_finished_cb );
}

void music_finished_cb()
{
    if( test_mode ) {
        return;
    }

    sound_backend::stop_music( 0 );
    sound_backend::free_music( current_music );
    current_music = nullptr;

    const std::string new_playlist = temporary_music_playlist.value_or(
                                         music::get_music_id_string() );

    if( current_playlist != new_playlist ) {
        play_music( new_playlist );
        return;
    }

    const audio_internal::music_playlist_data *const list =
        audio_internal::find_playlist( current_playlist );
    if( list == nullptr || list->entries.empty() ) {
        return;
    }

    // Load the next file to play.
    absolute_playlist_at++;

    // Wrap around if we reached the end of the playlist.
    if( absolute_playlist_at >= list->entries.size() ) {
        absolute_playlist_at = 0;
    }

    current_playlist_at = playlist_indexes.at( absolute_playlist_at );

    const audio_internal::music_playlist_entry &next = list->entries[current_playlist_at];
    play_music_file( next.file, next.volume, next.absolute_path );
}

void play_positional_variant_sound( std::string_view id, std::string_view variant,
                                    std::string_view season, const std::optional<bool> &is_indoors,
                                    const std::optional<bool> &is_night, int volume, units::angle angle,
                                    double pitch_min, double pitch_max, std::minstd_rand0 *presentation_rng )
{
    if( test_mode ) {
        return;
    }

    add_msg_debug( debugmode::DF_SOUND, "sound id: %s, variant: %s, volume: %d ", id, variant, volume );

    if( !audio_internal::check_sound( volume ) ) {
        return;
    }
    int eff_volume = 0;
    int resource_id = 0;
    if( !audio_internal::find_random_effect( std::string( id ), std::string( variant ),
            std::string( season ), is_indoors, is_night, presentation_rng, false,
            eff_volume, resource_id ) ) {
        return;
    }

    sound_backend::sfx_audio *effect_to_play = audio_internal::get_sfx_resource( resource_id );
    const bool is_pitched = ( pitch_min > 0 ) && ( pitch_max > 0 );

    sound_backend::play_opts opts;
    opts.volume = eff_volume *
                  get_option<int>( "SOUND_EFFECT_VOLUME" ) * volume / ( 100 * 100 );
    opts.angle_deg = static_cast<int>( to_degrees( angle ) );
    opts.positional = true;
    opts.pitch = 1.0f;
    if( is_pitched ) {
        opts.pitch = static_cast<float>( presentation_rng ?
                                         std::uniform_real_distribution<double>( pitch_min, pitch_max )( *presentation_rng ) :
                                         rng_float( pitch_min, pitch_max ) );
    }
    sound_backend::play_oneshot( effect_to_play, opts );
    if( cata_mp::is_hosting() ) {
        cata_mp::host_queue_sfx( std::string( id ), std::string( variant ), volume );
    }
}
} // namespace

namespace ccb::legacy_frontends::audio_internal
{

void tag_reserved_groups()
{
    std::array<sfx::group, static_cast<size_t>( sfx::channel::MAX_CHANNEL )> groups{};
    groups[static_cast<size_t>( sfx::channel::daytime_outdoors_env )] = sfx::group::time_of_day;
    groups[static_cast<size_t>( sfx::channel::nighttime_outdoors_env )] = sfx::group::time_of_day;
    for( int i = static_cast<int>( sfx::channel::underground_env );
         i <= static_cast<int>( sfx::channel::outdoor_blizzard ); ++i ) {
        groups[i] = sfx::group::weather;
    }
    for( const sfx::channel ch : {
             sfx::channel::outdoors_portal_storm_env, sfx::channel::outdoors_clear_env,
             sfx::channel::outdoors_cloudy_env, sfx::channel::outdoors_sunny_env
         } ) {
        groups[static_cast<size_t>( ch )] = sfx::group::weather;
    }
    for( int i = static_cast<int>( sfx::channel::danger_extreme_theme );
         i <= static_cast<int>( sfx::channel::danger_low_theme ); ++i ) {
        groups[i] = sfx::group::context_themes;
    }
    for( int i = static_cast<int>( sfx::channel::stamina_75 );
         i <= static_cast<int>( sfx::channel::stamina_35 ); ++i ) {
        groups[i] = sfx::group::low_stamina;
    }
    sound_backend::tag_reserved_groups( groups );
}

void clear_ambient_and_music_on_shutdown()
{
    sfx::clear_queued_sounds();
    temporary_music_playlist.reset();
}

bool is_time_slowed()
{
    if( g == nullptr || g->sim_world().uquit != QUIT_NO ) {
        return false;
    }
    // if the player have significantly more moves than their speed, they probably used an artifact/CBM to slow time.
    // I checked; the only things that increase a player's # of moves is spells/cbms that slow down time (and also unit tests) so this should work.
    // Would get_speed_base() be better?
    return std::max( get_avatar().get_speed(), 100 ) * 2 < get_avatar().get_moves();
}

} // namespace ccb::legacy_frontends::audio_internal

void play_music( std::string_view playlist )
{
    // Don't interrupt playlist that's already playing.
    if( playlist == current_playlist ) {
        return;
    }
    stop_music();

    const audio_internal::music_playlist_data *const list =
        audio_internal::find_playlist( std::string( playlist ) );
    if( list == nullptr || list->entries.empty() ) {
        return;
    }

    for( size_t i = 0; i < list->entries.size(); i++ ) {
        playlist_indexes.push_back( i );
    }
    if( list->shuffle ) {
        // Don't need to worry about the determinism check here because it only
        // affects audio, not game logic.
        // NOLINTNEXTLINE(cata-determinism)
        static cata_default_random_engine eng = cata_default_random_engine(
                std::chrono::steady_clock::now().time_since_epoch().count() );
        std::shuffle( playlist_indexes.begin(), playlist_indexes.end(), eng );
    }

    current_playlist = playlist;
    current_playlist_at = playlist_indexes.at( absolute_playlist_at );

    const audio_internal::music_playlist_entry &next = list->entries[current_playlist_at];
    current_music_track_volume = next.volume;
    play_music_file( next.file, next.volume, next.absolute_path );
}

void set_temporary_music( const std::string_view playlist )
{
    temporary_music_playlist = std::string( playlist );
    play_music( playlist );
}

void clear_temporary_music()
{
    temporary_music_playlist.reset();
}

void stop_music()
{
    if( test_mode ) {
        return;
    }

    sound_backend::free_music( current_music );
    sound_backend::stop_music( 0 );
    current_music = nullptr;

    playlist_indexes.clear();
    current_playlist.clear();
    current_playlist_at = 0;
    absolute_playlist_at = 0;
}

void update_music_volume()
{
    if( test_mode ) {
        return;
    }

    sound_backend::set_music_volume( current_music_track_volume * get_option<int>( "MUSIC_VOLUME" ) /
                                     100 );

    bool sound_enabled_old = sounds::sound_enabled;
    sounds::sound_enabled = ::get_option<bool>( "SOUND_ENABLED" );

    if( !sounds::sound_enabled ) {
        stop_music();
        music::deactivate_music_id_all();
        return;
    } else if( !sound_enabled_old ) {
        play_music( music::get_music_id_string() );
    }
}

bool sfx::has_variant_sound( std::string_view id, std::string_view variant,
                             std::string_view season, const std::optional<bool> &is_indoors,
                             const std::optional<bool> &is_night )
{
    int unused_vol = 0;
    int unused_id = 0;
    return audio_internal::find_random_effect( std::string( id ), std::string( variant ),
            std::string( season ), is_indoors, is_night, nullptr, false,
            unused_vol, unused_id );
}

// Returns a sound effect matching given id and variant.
// Unlike has_variant_sound(), this doesn't fallback to "default" variants.
bool sfx::has_exact_variant_sound( std::string_view id, std::string_view variant,
                                   std::string_view season, const std::optional<bool> &is_indoors,
                                   const std::optional<bool> &is_night )
{
    int unused_vol = 0;
    int unused_id = 0;
    return audio_internal::find_random_effect( std::string( id ), std::string( variant ),
            std::string( season ), is_indoors, is_night, nullptr, true,
            unused_vol, unused_id );
}

void sfx::play_variant_sound( std::string_view id, std::string_view variant,
                              std::string_view season, const std::optional<bool> &is_indoors,
                              const std::optional<bool> &is_night, int volume )
{
    if( test_mode ) {
        return;
    }

    add_msg_debug( debugmode::DF_SOUND, "sound id: %s, variant: %s, volume: %d ", id, variant, volume );

    if( !audio_internal::check_sound( volume ) ) {
        return;
    }
    const std::string id_s( id );
    int eff_volume = 0;
    int resource_id = 0;
    if( !audio_internal::find_random_effect( id_s, std::string( variant ), std::string( season ),
            is_indoors, is_night, nullptr, false, eff_volume, resource_id ) &&
        !audio_internal::find_random_effect( id_s, "default", "", std::optional<bool>(),
                std::optional<bool>(), nullptr, false, eff_volume, resource_id ) ) {
        return;
    }

    sound_backend::sfx_audio *effect_to_play = audio_internal::get_sfx_resource( resource_id );

    sound_backend::play_opts opts;
    opts.volume = eff_volume *
                  get_option<int>( "SOUND_EFFECT_VOLUME" ) * volume / ( 100 * 100 );
    sound_backend::play_oneshot( effect_to_play, opts );
    if( cata_mp::is_hosting() ) {
        cata_mp::host_queue_sfx( std::string( id ), std::string( variant ), volume );
    }
}

void sfx::play_variant_sound( std::string_view id, std::string_view variant,
                              std::string_view season, const std::optional<bool> &is_indoors,
                              const std::optional<bool> &is_night, int volume, units::angle angle,
                              double pitch_min, double pitch_max )
{
    play_positional_variant_sound( id, variant, season, is_indoors, is_night, volume, angle,
                                   pitch_min, pitch_max, nullptr );
}

void sfx::queue_melee_sound( melee_sound_sequence sequence )
{
    if( !test_mode && sound_init_success && sounds::sound_enabled ) {
        CATA_PROFILE_SCOPE_NAMED( "enqueue_melee_sound" );
        sound_queue.enqueue( std::move( sequence ), sound_effect_queue::clock::now() );
    }
}

void sfx::queue_gunshot( queued_sound sound, sound_effect_queue::clock::time_point burst_start,
                         int rpm, int shot_index )
{
    if( !test_mode && audio_internal::check_sound( sound.volume ) ) {
        sound_queue.enqueue_gunshot( std::move( sound ), burst_start, rpm, shot_index );
        if( shot_index == 0 ) {
            process_queued_sounds();
        }
    }
}

void sfx::process_queued_sounds()
{
    if( sound_queue.empty() || test_mode ) {
        return;
    }
    CATA_PROFILE_SCOPE_NAMED( "process_queued_sounds" );
    const sound_effect_queue::clock::time_point now = sound_effect_queue::clock::now();
    while( std::optional<queued_sound> sound = sound_queue.pop_due( now ) ) {
        std::minstd_rand0 presentation_rng( sound->random_seed );
        play_positional_variant_sound( sound->id, sound->variant, sound->season, sound->indoors,
                                       sound->night, sound->volume, sound->angle, 0.8, 1.2, &presentation_rng );
    }
}

std::optional<uint32_t> sfx::queued_sound_wait_ms()
{
    return sound_queue.wait_ms( sound_effect_queue::clock::now() );
}

void sfx::clear_queued_sounds()
{
    sound_queue.clear();
}

void sfx::play_ambient_variant_sound( std::string_view id, std::string_view variant,
                                      std::string_view season, const std::optional<bool> &is_indoors,
                                      const std::optional<bool> &is_night, int volume,
                                      channel channel, int fade_in_duration, double pitch, int loops )
{
    if( test_mode ) {
        return;
    }
    if( !audio_internal::check_sound( volume ) ) {
        return;
    }
    const bool fading_out = sound_backend::is_reserved_fading_out( channel );
    if( is_channel_playing( channel ) && !fading_out ) {
        return;
    }
    int eff_volume = 0;
    int resource_id = 0;
    if( !audio_internal::find_random_effect( std::string( id ), std::string( variant ),
            std::string( season ), is_indoors, is_night, nullptr, false,
            eff_volume, resource_id ) ) {
        return;
    }

    sound_backend::sfx_audio *effect_to_play = audio_internal::get_sfx_resource( resource_id );
    const bool is_pitched = pitch > 0;

    // Ambient sounds use a two-stage volume scale: the AMBIENT_SOUND_VOLUME
    // pre-multiply followed by the standard effect-level multiply.
    // Composed formula:
    //   effect.volume^2 * AMBIENT_SOUND_VOLUME * SOUND_EFFECT_VOLUME * volume / 1e8
    volume = eff_volume * get_option<int>( "AMBIENT_SOUND_VOLUME" ) * volume /
             ( 100 * 100 );

    sound_backend::play_opts opts;
    opts.loops = loops;
    opts.fade_in_ms = fade_in_duration;
    opts.volume = eff_volume *
                  get_option<int>( "SOUND_EFFECT_VOLUME" ) * volume / ( 100 * 100 );
    opts.pitch = is_pitched ? static_cast<float>( pitch ) : 1.0f;
    if( fading_out ) {
        sound_backend::stop_reserved( channel, 0 );
    }
    sound_backend::play_reserved( effect_to_play, channel, opts );
}

#endif // SDL_SOUND
