#include "sim/session/viewport_presentation_port.h"

#include <utility>

namespace ccb::sim::session
{
namespace
{

class HeadlessNoopAudioPresentationPort final : public IAudioPresentationPort
{
    public:
        bool is_sound_initialized() const override { return false; }
        bool is_sound_enabled() const override { return false; }
        bool is_active_music_id( const SoundMusicId id ) const override { return id == SoundMusicId::title; }
        SoundMusicId active_music_id() const override { return SoundMusicId::title; }
        std::string active_music_id_string() const override { return "title"; }
        void activate_music_id( SoundMusicId ) override {}
        void activate_music_id_by_name( std::string_view ) override {}
        void deactivate_music_id( SoundMusicId ) override {}
        void deactivate_music_id_by_name( std::string_view ) override {}
        void deactivate_music_id_all() override {}
        void update_music_id_is_empty_flag( SoundMusicId, bool ) override {}
        void update_music_id_is_empty_flag_by_name( std::string_view, bool ) override {}
        void play_music( std::string_view ) override {}
        void play_active_music() override {}
        void set_temporary_music( std::string_view ) override {}
        void clear_temporary_music() override {}
        void stop_music() override {}
        void update_music_volume() override {}
        bool has_variant_sound( std::string_view, std::string_view, std::string_view,
                                std::optional<bool>, std::optional<bool> ) const override { return false; }
        bool has_exact_variant_sound( std::string_view, std::string_view, std::string_view,
                                      std::optional<bool>, std::optional<bool> ) const override { return false; }
        void play_variant_sound( std::string_view, std::string_view, std::string_view,
                                 std::optional<bool>, std::optional<bool>, int ) override {}
        void play_positional_variant_sound( std::string_view, std::string_view, std::string_view,
                                            std::optional<bool>, std::optional<bool>, int,
                                            double, double, double ) override {}
        void play_ambient_variant_sound( std::string_view, std::string_view, std::string_view,
                                         std::optional<bool>, std::optional<bool>, int,
                                         int, int, double, int ) override {}
        void play_sound_file( std::string_view, int, bool ) override {}
        void queue_melee_sound( MeleeSoundSequenceSpec ) override {}
        void queue_gunshot( QueuedSoundSpec, std::chrono::steady_clock::time_point, int, int ) override {}
        void process_queued_sounds() override {}
        std::optional<std::uint32_t> queued_sound_wait_ms() const override { return std::nullopt; }
        void clear_queued_sounds() override {}
        void fade_audio_group( int, int ) override {}
        void stop_all_sfx( int ) override {}
        void stop_reserved_channel( int, int ) override {}
        bool is_reserved_channel_playing( int ) const override { return false; }
        bool is_reserved_channel_fading_out( int ) const override { return false; }
        int set_reserved_channel_volume( int, int ) override { return 0; }
        void set_reserved_channel_playback_rate( int, float ) override {}
        int get_reserved_channel_volume( int ) const override { return 0; }
        void set_reserved_channel_position( int, int, int ) override {}
};

IAudioPresentationPort *registered_audio_port = nullptr;
HeadlessNoopAudioPresentationPort noop_audio_port;

} // namespace

void register_audio_presentation_port( IAudioPresentationPort *const port ) noexcept
{
    registered_audio_port = port;
}

IAudioPresentationPort *audio_presentation_port() noexcept
{
    return registered_audio_port;
}

IAudioPresentationPort &active_audio_presentation_port() noexcept
{
    return registered_audio_port != nullptr ? *registered_audio_port : noop_audio_port;
}

bool is_sound_initialized() noexcept { return active_audio_presentation_port().is_sound_initialized(); }
bool is_sound_enabled() noexcept { return active_audio_presentation_port().is_sound_enabled(); }
bool is_active_music_id( const SoundMusicId id ) { return active_audio_presentation_port().is_active_music_id( id ); }
SoundMusicId active_music_id() { return active_audio_presentation_port().active_music_id(); }
std::string active_music_id_string() { return active_audio_presentation_port().active_music_id_string(); }
void activate_music_id( const SoundMusicId id ) { active_audio_presentation_port().activate_music_id( id ); }
void activate_music_id_by_name( const std::string_view name ) { active_audio_presentation_port().activate_music_id_by_name( name ); }
void deactivate_music_id( const SoundMusicId id ) { active_audio_presentation_port().deactivate_music_id( id ); }
void deactivate_music_id_by_name( const std::string_view name ) { active_audio_presentation_port().deactivate_music_id_by_name( name ); }
void deactivate_music_id_all() { active_audio_presentation_port().deactivate_music_id_all(); }
void update_music_id_is_empty_flag( const SoundMusicId id, const bool non_empty )
{
    active_audio_presentation_port().update_music_id_is_empty_flag( id, non_empty );
}
void update_music_id_is_empty_flag_by_name( const std::string_view name, const bool non_empty )
{
    active_audio_presentation_port().update_music_id_is_empty_flag_by_name( name, non_empty );
}
void play_music( const std::string_view playlist ) { active_audio_presentation_port().play_music( playlist ); }
void play_active_music() { active_audio_presentation_port().play_active_music(); }
void set_temporary_music( const std::string_view playlist ) { active_audio_presentation_port().set_temporary_music( playlist ); }
void clear_temporary_music() { active_audio_presentation_port().clear_temporary_music(); }
void stop_music() { active_audio_presentation_port().stop_music(); }
void update_music_volume() { active_audio_presentation_port().update_music_volume(); }
bool has_variant_sound( const std::string_view id, const std::string_view variant,
                        const std::string_view season, const std::optional<bool> is_indoors,
                        const std::optional<bool> is_night )
{
    return active_audio_presentation_port().has_variant_sound( id, variant, season, is_indoors, is_night );
}
bool has_exact_variant_sound( const std::string_view id, const std::string_view variant,
                              const std::string_view season, const std::optional<bool> is_indoors,
                              const std::optional<bool> is_night )
{
    return active_audio_presentation_port().has_exact_variant_sound( id, variant, season, is_indoors, is_night );
}
void play_variant_sound( const std::string_view id, const std::string_view variant,
                         const std::string_view season, const std::optional<bool> is_indoors,
                         const std::optional<bool> is_night, const int volume )
{
    active_audio_presentation_port().play_variant_sound( id, variant, season, is_indoors, is_night, volume );
}
void play_positional_variant_sound( const std::string_view id, const std::string_view variant,
                                    const std::string_view season, const std::optional<bool> is_indoors,
                                    const std::optional<bool> is_night, const int volume,
                                    const double angle_degrees, const double pitch_min,
                                    const double pitch_max )
{
    active_audio_presentation_port().play_positional_variant_sound(
        id, variant, season, is_indoors, is_night, volume, angle_degrees, pitch_min, pitch_max );
}
void play_ambient_variant_sound( const std::string_view id, const std::string_view variant,
                                 const std::string_view season, const std::optional<bool> is_indoors,
                                 const std::optional<bool> is_night, const int volume,
                                 const int channel, const int fade_in_duration_ms,
                                 const double pitch, const int loops )
{
    active_audio_presentation_port().play_ambient_variant_sound(
        id, variant, season, is_indoors, is_night, volume, channel, fade_in_duration_ms, pitch, loops );
}
void play_sound_file( const std::string_view file, const int volume, const bool absolute_path )
{
    active_audio_presentation_port().play_sound_file( file, volume, absolute_path );
}
void queue_melee_sound( MeleeSoundSequenceSpec sequence )
{
    active_audio_presentation_port().queue_melee_sound( std::move( sequence ) );
}
void queue_gunshot( QueuedSoundSpec sound, const std::chrono::steady_clock::time_point burst_start,
                    const int rpm, const int shot_index )
{
    active_audio_presentation_port().queue_gunshot( std::move( sound ), burst_start, rpm, shot_index );
}
void process_queued_sounds() { active_audio_presentation_port().process_queued_sounds(); }
std::optional<std::uint32_t> queued_sound_wait_ms() { return active_audio_presentation_port().queued_sound_wait_ms(); }
void clear_queued_sounds() { active_audio_presentation_port().clear_queued_sounds(); }
void fade_audio_group( const int group, const int duration_ms ) { active_audio_presentation_port().fade_audio_group( group, duration_ms ); }
void stop_all_sfx( const int fade_out_ms ) { active_audio_presentation_port().stop_all_sfx( fade_out_ms ); }
void stop_reserved_channel( const int channel, const int fade_out_ms ) { active_audio_presentation_port().stop_reserved_channel( channel, fade_out_ms ); }
bool is_reserved_channel_playing( const int channel ) { return active_audio_presentation_port().is_reserved_channel_playing( channel ); }
bool is_reserved_channel_fading_out( const int channel )
{
    return active_audio_presentation_port().is_reserved_channel_fading_out( channel );
}
int set_reserved_channel_volume( const int channel, const int volume ) { return active_audio_presentation_port().set_reserved_channel_volume( channel, volume ); }
void set_reserved_channel_playback_rate( const int channel, const float rate )
{
    active_audio_presentation_port().set_reserved_channel_playback_rate( channel, rate );
}
int get_reserved_channel_volume( const int channel ) { return active_audio_presentation_port().get_reserved_channel_volume( channel ); }
void set_reserved_channel_position( const int channel, const int angle_deg, const int distance )
{
    active_audio_presentation_port().set_reserved_channel_position( channel, angle_deg, distance );
}
void load_sound_effects( const JsonObject &jsobj ) { active_audio_presentation_port().load_sound_effects( jsobj ); }
void load_sound_effect_preload( const JsonObject &jsobj ) { active_audio_presentation_port().load_sound_effect_preload( jsobj ); }
void load_playlist( const JsonObject &jsobj ) { active_audio_presentation_port().load_playlist( jsobj ); }

} // namespace ccb::sim::session
