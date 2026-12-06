#pragma once
#ifndef CATA_SRC_SIM_SESSION_SOUND_FRONTEND_PORT_H
#define CATA_SRC_SIM_SESSION_SOUND_FRONTEND_PORT_H

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

class JsonObject;

namespace ccb::sim::session
{

enum class SoundMusicId : int {
    mp3 = 0,
    instrument = 1,
    sound = 2,
    title = 3,
    last = 4
};

struct QueuedSoundSpec {
    std::string id;
    std::string variant;
    std::string season;
    bool indoors = false;
    bool night = false;
    int volume = 0;
    double angle_degrees = 0.0;
    unsigned int random_seed = 0;
};

struct MeleeSoundSequenceSpec {
    QueuedSoundSpec swing;
    std::optional<QueuedSoundSpec> hit;
    int weapon_volume = 0;
    bool target_monster = false;
};

/**
 * Pure-L1 non-blocking audio, SFX queue, and music frontend port.
 * Registered by interactive audio frontends when active; unregistered callers
 * receive a safe headless no-op default implementation.
 */
class ISoundFrontendPort
{
    public:
        virtual ~ISoundFrontendPort() = default;

        // Global sound state
        virtual bool is_sound_initialized() const = 0;
        virtual bool is_sound_enabled() const = 0;

        // Music playlist and active music_id state
        virtual bool is_active_music_id( SoundMusicId id ) const = 0;
        virtual SoundMusicId active_music_id() const = 0;
        virtual std::string active_music_id_string() const = 0;
        virtual void activate_music_id( SoundMusicId id ) = 0;
        virtual void activate_music_id_by_name( std::string_view name ) = 0;
        virtual void deactivate_music_id( SoundMusicId id ) = 0;
        virtual void deactivate_music_id_by_name( std::string_view name ) = 0;
        virtual void deactivate_music_id_all() = 0;
        virtual void update_music_id_is_empty_flag( SoundMusicId id, bool non_empty ) = 0;
        virtual void update_music_id_is_empty_flag_by_name(
            std::string_view name, bool non_empty ) = 0;
        virtual void play_music( std::string_view playlist ) = 0;
        virtual void play_active_music() = 0;
        virtual void set_temporary_music( std::string_view playlist ) = 0;
        virtual void clear_temporary_music() = 0;
        virtual void stop_music() = 0;
        virtual void update_music_volume() = 0;

        // Variant / ambient / direct SFX playback and queries
        virtual bool has_variant_sound(
            std::string_view id, std::string_view variant, std::string_view season,
            std::optional<bool> is_indoors, std::optional<bool> is_night ) const = 0;
        virtual bool has_exact_variant_sound(
            std::string_view id, std::string_view variant, std::string_view season,
            std::optional<bool> is_indoors, std::optional<bool> is_night ) const = 0;
        virtual void play_variant_sound(
            std::string_view id, std::string_view variant, std::string_view season,
            std::optional<bool> is_indoors, std::optional<bool> is_night, int volume ) = 0;
        virtual void play_positional_variant_sound(
            std::string_view id, std::string_view variant, std::string_view season,
            std::optional<bool> is_indoors, std::optional<bool> is_night, int volume,
            double angle_degrees, double pitch_min, double pitch_max ) = 0;
        virtual void play_ambient_variant_sound(
            std::string_view id, std::string_view variant, std::string_view season,
            std::optional<bool> is_indoors, std::optional<bool> is_night, int volume,
            int channel, int fade_in_duration_ms, double pitch, int loops ) = 0;
        virtual void play_sound_file(
            std::string_view file, int volume, bool absolute_path ) = 0;

        // Queued sound effects
        virtual void queue_melee_sound( MeleeSoundSequenceSpec sequence ) = 0;
        virtual void queue_gunshot(
            QueuedSoundSpec sound, std::chrono::steady_clock::time_point burst_start,
            int rpm, int shot_index ) = 0;
        virtual void process_queued_sounds() = 0;
        virtual std::optional<std::uint32_t> queued_sound_wait_ms() const = 0;
        virtual void clear_queued_sounds() = 0;

        // Reserved channel and audio group controls
        virtual void fade_audio_group( int group, int duration_ms ) = 0;
        virtual void stop_all_sfx( int fade_out_ms ) = 0;
        virtual void stop_reserved_channel( int channel, int fade_out_ms ) = 0;
        virtual bool is_reserved_channel_playing( int channel ) const = 0;
        virtual int set_reserved_channel_volume( int channel, int volume ) = 0;
        virtual int get_reserved_channel_volume( int channel ) const = 0;
        virtual void set_reserved_channel_position(
            int channel, int angle_deg, int distance ) = 0;

        // Sound data definitions loaded during world JSON initialization
        virtual void load_sound_effects( const JsonObject &jsobj ) {
            ( void )jsobj;
        }
        virtual void load_sound_effect_preload( const JsonObject &jsobj ) {
            ( void )jsobj;
        }
        virtual void load_playlist( const JsonObject &jsobj ) {
            ( void )jsobj;
        }
};

void register_sound_frontend_port( ISoundFrontendPort *port ) noexcept;
ISoundFrontendPort *sound_frontend_port() noexcept;
ISoundFrontendPort &active_sound_frontend_port() noexcept;

bool is_sound_initialized() noexcept;
bool is_sound_enabled() noexcept;

bool is_active_music_id( SoundMusicId id );
SoundMusicId active_music_id();
std::string active_music_id_string();
void activate_music_id( SoundMusicId id );
void activate_music_id_by_name( std::string_view name );
void deactivate_music_id( SoundMusicId id );
void deactivate_music_id_by_name( std::string_view name );
void deactivate_music_id_all();
void update_music_id_is_empty_flag( SoundMusicId id, bool non_empty );
void update_music_id_is_empty_flag_by_name( std::string_view name, bool non_empty );
void play_music( std::string_view playlist );
void play_active_music();
void set_temporary_music( std::string_view playlist );
void clear_temporary_music();
void stop_music();
void update_music_volume();

bool has_variant_sound(
    std::string_view id, std::string_view variant, std::string_view season,
    std::optional<bool> is_indoors, std::optional<bool> is_night );
bool has_exact_variant_sound(
    std::string_view id, std::string_view variant, std::string_view season,
    std::optional<bool> is_indoors, std::optional<bool> is_night );
void play_variant_sound(
    std::string_view id, std::string_view variant, std::string_view season,
    std::optional<bool> is_indoors, std::optional<bool> is_night, int volume );
void play_positional_variant_sound(
    std::string_view id, std::string_view variant, std::string_view season,
    std::optional<bool> is_indoors, std::optional<bool> is_night, int volume,
    double angle_degrees, double pitch_min = -1.0, double pitch_max = -1.0 );
void play_ambient_variant_sound(
    std::string_view id, std::string_view variant, std::string_view season,
    std::optional<bool> is_indoors, std::optional<bool> is_night, int volume,
    int channel, int fade_in_duration_ms, double pitch = -1.0, int loops = -1 );
void play_sound_file( std::string_view file, int volume, bool absolute_path = false );

void queue_melee_sound( MeleeSoundSequenceSpec sequence );
void queue_gunshot(
    QueuedSoundSpec sound, std::chrono::steady_clock::time_point burst_start,
    int rpm, int shot_index );
void process_queued_sounds();
std::optional<std::uint32_t> queued_sound_wait_ms();
void clear_queued_sounds();

void fade_audio_group( int group, int duration_ms );
void stop_all_sfx( int fade_out_ms );
void stop_reserved_channel( int channel, int fade_out_ms );
bool is_reserved_channel_playing( int channel );
int set_reserved_channel_volume( int channel, int volume );
int get_reserved_channel_volume( int channel );
void set_reserved_channel_position( int channel, int angle_deg, int distance );

void load_sound_effects( const JsonObject &jsobj );
void load_sound_effect_preload( const JsonObject &jsobj );
void load_playlist( const JsonObject &jsobj );

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_SOUND_FRONTEND_PORT_H
