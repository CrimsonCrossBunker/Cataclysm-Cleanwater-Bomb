#include "sim/session/viewport_presentation_port.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "legacy_frontends/audio/music.h"

#if defined(SDL_SOUND)
    #include "legacy_frontends/audio/sdlsound.h"
    #include "legacy_frontends/audio/sdlsound_internal.h"
    #include "legacy_frontends/audio/sound_backend.h"
    #include "legacy_frontends/audio/sound_effect_queue.h"
    #include "domains/systems/sounds.h"
    #include "domains/systems/units.h"
#endif

namespace
{

namespace ss = ccb::sim::session;

music::music_id to_music_id( const ss::SoundMusicId id ) noexcept
{
    switch( id ) {
        case ss::SoundMusicId::mp3:
            return music::music_id::mp3;
        case ss::SoundMusicId::instrument:
            return music::music_id::instrument;
        case ss::SoundMusicId::sound:
            return music::music_id::sound;
        case ss::SoundMusicId::title:
            return music::music_id::title;
        case ss::SoundMusicId::last:
            return music::music_id::LAST;
    }
    return music::music_id::title;
}

ss::SoundMusicId from_music_id( const music::music_id id ) noexcept
{
    switch( id ) {
        case music::music_id::mp3:
            return ss::SoundMusicId::mp3;
        case music::music_id::instrument:
            return ss::SoundMusicId::instrument;
        case music::music_id::sound:
            return ss::SoundMusicId::sound;
        case music::music_id::title:
            return ss::SoundMusicId::title;
        case music::music_id::LAST:
            return ss::SoundMusicId::last;
    }
    return ss::SoundMusicId::title;
}

#if defined(SDL_SOUND)

std::optional<sfx::channel> to_sfx_channel( const int channel ) noexcept
{
    if( channel < static_cast<int>( sfx::channel::any ) ||
        channel >= static_cast<int>( sfx::channel::MAX_CHANNEL ) ) {
        return std::nullopt;
    }
    return static_cast<sfx::channel>( channel );
}

std::optional<sfx::group> to_sfx_group( const int group ) noexcept
{
    switch( group ) {
        case static_cast<int>( sfx::group::none ):
            return sfx::group::none;
        case static_cast<int>( sfx::group::weather ):
            return sfx::group::weather;
        case static_cast<int>( sfx::group::time_of_day ):
            return sfx::group::time_of_day;
        case static_cast<int>( sfx::group::context_themes ):
            return sfx::group::context_themes;
        case static_cast<int>( sfx::group::low_stamina ):
            return sfx::group::low_stamina;
        default:
            return std::nullopt;
    }
}

sfx::queued_sound to_native_queued_sound( ss::QueuedSoundSpec spec )
{
    sfx::queued_sound native;
    native.id = std::move( spec.id );
    native.variant = std::move( spec.variant );
    native.season = std::move( spec.season );
    native.indoors = spec.indoors;
    native.night = spec.night;
    native.volume = spec.volume;
    native.angle = units::from_degrees( spec.angle_degrees );
    native.random_seed = spec.random_seed;
    return native;
}

#endif // defined(SDL_SOUND)

class LegacySoundFrontendPort final : public ss::IAudioPresentationPort
{
    public:
        bool is_sound_initialized() const override {
#if defined(SDL_SOUND)
            return ccb::legacy_frontends::audio_internal::is_sound_initialized_atomic();
#else
            return false;
#endif
        }
        bool is_sound_enabled() const override {
#if defined(SDL_SOUND)
            return ccb::legacy_frontends::audio_internal::is_sound_enabled_atomic();
#else
            return false;
#endif
        }

        bool is_active_music_id( const ss::SoundMusicId id ) const override {
            if( id == ss::SoundMusicId::last ) {
                return false;
            }
            return music::is_active_music_id( to_music_id( id ) );
        }
        ss::SoundMusicId active_music_id() const override {
            return from_music_id( music::get_music_id() );
        }
        std::string active_music_id_string() const override {
            return music::get_music_id_string();
        }
        void activate_music_id( const ss::SoundMusicId id ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            if( id != ss::SoundMusicId::last ) {
                music::activate_music_id( to_music_id( id ) );
            }
        }
        void activate_music_id_by_name( const std::string_view name ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            music::activate_music_id( std::string( name ) );
        }
        void deactivate_music_id( const ss::SoundMusicId id ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            if( id != ss::SoundMusicId::last ) {
                music::deactivate_music_id( to_music_id( id ) );
            }
        }
        void deactivate_music_id_by_name( const std::string_view name ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            music::deactivate_music_id( std::string( name ) );
        }
        void deactivate_music_id_all() override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            music::deactivate_music_id_all();
        }
        void update_music_id_is_empty_flag(
            const ss::SoundMusicId id, const bool non_empty ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            if( id != ss::SoundMusicId::last ) {
                music::update_music_id_is_empty_flag( to_music_id( id ), non_empty );
            }
        }
        void update_music_id_is_empty_flag_by_name(
            const std::string_view name, const bool non_empty ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
            music::update_music_id_is_empty_flag( std::string( name ), non_empty );
        }
        void play_music( const std::string_view playlist ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            ::play_music( playlist );
#else
            ( void )playlist;
#endif
        }
        void play_active_music() override {
            const ss::SoundMusicId id = active_music_id();
#if defined(SDL_SOUND)
            ::play_music( music::get_music_id_string() );
#endif
            synced_active_music_id_.store( static_cast<int>( id ), std::memory_order_release );
        }
        bool is_active_music_synced_cached() const override {
            return synced_active_music_id_.load( std::memory_order_acquire ) ==
                   static_cast<int>( active_music_id() );
        }
        void set_temporary_music( const std::string_view playlist ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            ::set_temporary_music( playlist );
#else
            ( void )playlist;
#endif
        }
        void clear_temporary_music() override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            ::clear_temporary_music();
#endif
        }
        void stop_music() override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            ::stop_music();
#endif
        }
        void update_music_volume() override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            ::update_music_volume();
#endif
        }

        bool has_variant_sound(
            const std::string_view id, const std::string_view variant,
            const std::string_view season, const std::optional<bool> is_indoors,
            const std::optional<bool> is_night ) const override {
#if defined(SDL_SOUND)
            return sfx::has_variant_sound( id, variant, season, is_indoors, is_night );
#else
            ( void )id;
            ( void )variant;
            ( void )season;
            ( void )is_indoors;
            ( void )is_night;
            return false;
#endif
        }
        bool has_exact_variant_sound(
            const std::string_view id, const std::string_view variant,
            const std::string_view season, const std::optional<bool> is_indoors,
            const std::optional<bool> is_night ) const override {
#if defined(SDL_SOUND)
            return sfx::has_exact_variant_sound( id, variant, season, is_indoors, is_night );
#else
            ( void )id;
            ( void )variant;
            ( void )season;
            ( void )is_indoors;
            ( void )is_night;
            return false;
#endif
        }
        void play_variant_sound(
            const std::string_view id, const std::string_view variant,
            const std::string_view season, const std::optional<bool> is_indoors,
            const std::optional<bool> is_night, const int volume ) override {
#if defined(SDL_SOUND)
            sfx::play_variant_sound( id, variant, season, is_indoors, is_night, volume );
#else
            ( void )id;
            ( void )variant;
            ( void )season;
            ( void )is_indoors;
            ( void )is_night;
            ( void )volume;
#endif
        }
        void play_positional_variant_sound(
            const std::string_view id, const std::string_view variant,
            const std::string_view season, const std::optional<bool> is_indoors,
            const std::optional<bool> is_night, const int volume,
            const double angle_degrees, const double pitch_min,
            const double pitch_max ) override {
#if defined(SDL_SOUND)
            sfx::play_variant_sound(
                id, variant, season, is_indoors, is_night, volume,
                units::from_degrees( angle_degrees ), pitch_min, pitch_max );
#else
            ( void )id;
            ( void )variant;
            ( void )season;
            ( void )is_indoors;
            ( void )is_night;
            ( void )volume;
            ( void )angle_degrees;
            ( void )pitch_min;
            ( void )pitch_max;
#endif
        }
        void play_ambient_variant_sound(
            const std::string_view id, const std::string_view variant,
            const std::string_view season, const std::optional<bool> is_indoors,
            const std::optional<bool> is_night, const int volume,
            const int channel, const int fade_in_duration_ms,
            const double pitch, const int loops ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                sfx::play_ambient_variant_sound(
                    id, variant, season, is_indoors, is_night, volume,
                    *ch, fade_in_duration_ms, pitch, loops );
            }
#else
            ( void )id;
            ( void )variant;
            ( void )season;
            ( void )is_indoors;
            ( void )is_night;
            ( void )volume;
            ( void )channel;
            ( void )fade_in_duration_ms;
            ( void )pitch;
            ( void )loops;
#endif
        }
        void play_sound_file(
            const std::string_view file, const int volume, const bool absolute_path ) override {
#if defined(SDL_SOUND)
            sfx::play_sound_file( file, volume, absolute_path );
#else
            ( void )file;
            ( void )volume;
            ( void )absolute_path;
#endif
        }

        void queue_melee_sound( ss::MeleeSoundSequenceSpec sequence ) override {
#if defined(SDL_SOUND)
            sfx::melee_sound_sequence native;
            native.swing = to_native_queued_sound( std::move( sequence.swing ) );
            if( sequence.hit.has_value() ) {
                native.hit = to_native_queued_sound( std::move( *sequence.hit ) );
            }
            native.weapon_volume = sequence.weapon_volume;
            native.target_monster = sequence.target_monster;
            sfx::queue_melee_sound( std::move( native ) );
#else
            ( void )sequence;
#endif
        }
        void queue_gunshot(
            ss::QueuedSoundSpec sound, const std::chrono::steady_clock::time_point burst_start,
            const int rpm, const int shot_index ) override {
#if defined(SDL_SOUND)
            sfx::queue_gunshot(
                to_native_queued_sound( std::move( sound ) ),
                burst_start, rpm, shot_index );
#else
            ( void )sound;
            ( void )burst_start;
            ( void )rpm;
            ( void )shot_index;
#endif
        }
        void process_queued_sounds() override {
#if defined(SDL_SOUND)
            sfx::process_queued_sounds();
#endif
        }
        std::optional<std::uint32_t> queued_sound_wait_ms() const override {
#if defined(SDL_SOUND)
            return sfx::queued_sound_wait_ms();
#else
            return std::nullopt;
#endif
        }
        void clear_queued_sounds() override {
#if defined(SDL_SOUND)
            sfx::clear_queued_sounds();
#endif
        }

        void fade_audio_group( const int group, const int duration_ms ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::group> grp = to_sfx_group( group ) ) {
                sound_backend::fade_group( *grp, duration_ms );
            }
#else
            ( void )group;
            ( void )duration_ms;
#endif
        }
        void stop_all_sfx( const int fade_out_ms ) override {
#if defined(SDL_SOUND)
            sound_backend::stop_all_sfx( fade_out_ms );
#else
            ( void )fade_out_ms;
#endif
        }
        void stop_reserved_channel( const int channel, const int fade_out_ms ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                sound_backend::stop_reserved( *ch, fade_out_ms );
            }
#else
            ( void )channel;
            ( void )fade_out_ms;
#endif
        }
        bool is_reserved_channel_playing( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::is_reserved_playing( *ch );
            }
#else
            ( void )channel;
#endif
            return false;
        }
        bool is_reserved_channel_fading_out( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::is_reserved_fading_out( *ch );
            }
#else
            ( void )channel;
#endif
            return false;
        }
        bool is_reserved_channel_playing_cached( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::is_reserved_playing_cached( *ch );
            }
#else
            ( void )channel;
#endif
            return false;
        }
        bool is_reserved_channel_fading_out_cached( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::is_reserved_fading_out_cached( *ch );
            }
#else
            ( void )channel;
#endif
            return false;
        }
        bool is_audio_group_playing_cached(
            const int group, const bool exclude_fading_out ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::group> grp = to_sfx_group( group ) ) {
                return sound_backend::is_group_playing_cached( *grp, exclude_fading_out );
            }
#else
            ( void )group;
            ( void )exclude_fading_out;
#endif
            return false;
        }
        int set_reserved_channel_volume( const int channel, const int volume ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::set_reserved_volume( *ch, volume );
            }
#else
            ( void )channel;
            ( void )volume;
#endif
            return 0;
        }
        void set_reserved_channel_playback_rate( const int channel, const float rate ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                sound_backend::set_reserved_playback_rate( *ch, rate );
            }
#else
            ( void )channel;
            ( void )rate;
#endif
        }
        int get_reserved_channel_volume( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::get_reserved_volume( *ch );
            }
#else
            ( void )channel;
#endif
            return 0;
        }
        int get_reserved_channel_volume_cached( const int channel ) const override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                return sound_backend::get_reserved_volume_cached( *ch );
            }
#else
            ( void )channel;
#endif
            return 0;
        }
        void set_reserved_channel_position(
            const int channel, const int angle_deg, const int distance ) override {
#if defined(SDL_SOUND)
            if( const std::optional<sfx::channel> ch = to_sfx_channel( channel ) ) {
                sound_backend::set_reserved_position( *ch, angle_deg, distance );
            }
#else
            ( void )channel;
            ( void )angle_deg;
            ( void )distance;
#endif
        }
        void set_time_slowed_hint( const bool slowed ) noexcept override {
#if defined(SDL_SOUND)
            ccb::legacy_frontends::audio_internal::set_time_slowed_hint( slowed );
#else
            ( void )slowed;
#endif
        }
        void load_sound_effects( const JsonObject &jsobj ) override {
#if defined(SDL_SOUND)
            sfx::load_sound_effects( jsobj );
#else
            ( void )jsobj;
#endif
        }
        void load_sound_effect_preload( const JsonObject &jsobj ) override {
#if defined(SDL_SOUND)
            sfx::load_sound_effect_preload( jsobj );
#else
            ( void )jsobj;
#endif
        }
        void load_playlist( const JsonObject &jsobj ) override {
            synced_active_music_id_.store( -1, std::memory_order_release );
#if defined(SDL_SOUND)
            sfx::load_playlist( jsobj );
#else
            ( void )jsobj;
#endif
        }

    private:
        std::atomic<int> synced_active_music_id_{ -1 };
};

LegacySoundFrontendPort legacy_sound_frontend_port;

struct SoundFrontendPortAutoRegistrar {
    SoundFrontendPortAutoRegistrar() noexcept {
        ss::register_audio_presentation_port( &legacy_sound_frontend_port );
    }
    ~SoundFrontendPortAutoRegistrar() noexcept {
        if( ss::audio_presentation_port() == &legacy_sound_frontend_port ) {
            ss::register_audio_presentation_port( nullptr );
        }
    }
};

SoundFrontendPortAutoRegistrar sound_frontend_port_auto_registrar;

} // namespace

namespace ccb::legacy_frontends::audio
{

void register_legacy_sound_frontend_port() noexcept;

void register_legacy_sound_frontend_port() noexcept
{
    ss::register_audio_presentation_port( &legacy_sound_frontend_port );
}

} // namespace ccb::legacy_frontends::audio
