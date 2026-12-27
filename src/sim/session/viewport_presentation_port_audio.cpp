#include "sim/session/viewport_presentation_port.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>

#include "sim/session/sim_ui_marshal_port.h"

namespace ccb::sim::session
{
namespace
{

class HeadlessNoopAudioPresentationPort final : public IAudioPresentationPort
{
    public:
        bool is_sound_initialized() const override {
            return false;
        }
        bool is_sound_enabled() const override {
            return false;
        }
        bool is_active_music_id( const SoundMusicId id ) const override {
            return id == SoundMusicId::title;
        }
        SoundMusicId active_music_id() const override {
            return SoundMusicId::title;
        }
        std::string active_music_id_string() const override {
            return "title";
        }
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
                                std::optional<bool>, std::optional<bool> ) const override {
            return false;
        }
        bool has_exact_variant_sound( std::string_view, std::string_view, std::string_view,
                                      std::optional<bool>, std::optional<bool> ) const override {
            return false;
        }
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
        std::optional<std::uint32_t> queued_sound_wait_ms() const override {
            return std::nullopt;
        }
        void clear_queued_sounds() override {}
        void fade_audio_group( int, int ) override {}
        void stop_all_sfx( int ) override {}
        void stop_reserved_channel( int, int ) override {}
        bool is_reserved_channel_playing( int ) const override {
            return false;
        }
        bool is_reserved_channel_fading_out( int ) const override {
            return false;
        }
        bool is_audio_group_playing_cached( int, bool ) const override {
            return false;
        }
        bool is_active_music_synced_cached() const override {
            return true;
        }
        int set_reserved_channel_volume( int, int ) override {
            return 0;
        }
        void set_reserved_channel_playback_rate( int, float ) override {}
        int get_reserved_channel_volume( int ) const override {
            return 0;
        }
        void set_reserved_channel_position( int, int, int ) override {}
};

constexpr std::size_t kSimAudioChannelSlots = 64;

struct SimAudioAsyncState {
    std::array<std::atomic<std::uint32_t>, kSimAudioChannelSlots> pending_ambient_play{};
    std::array<std::atomic<std::uint32_t>, kSimAudioChannelSlots> pending_channel_fade{};
    std::array<std::atomic<std::uint32_t>, 32> pending_group_fade{};
    std::atomic<std::uint64_t> channel_stop_needed_mask{ 0 };
    std::atomic<std::uint32_t> group_fade_needed_mask{ 0 };
    std::atomic<std::uint8_t> music_id_pending_activate_mask{ 0 };
    std::atomic<std::uint8_t> music_id_deactivate_queued_mask{ 0 };
    std::atomic<std::uint64_t> music_mutation_seq{ 0 };
    std::atomic<std::uint64_t> last_queued_play_music_seq{ ~std::uint64_t{ 0 } };
    std::atomic<std::uint64_t> last_applied_play_music_seq{ ~std::uint64_t{ 0 } };
    std::atomic<std::uint32_t> pending_play_active_music{ 0 };

    void reset() noexcept {
        for( std::atomic<std::uint32_t> &slot : pending_ambient_play ) {
            slot.store( 0, std::memory_order_release );
        }
        for( std::atomic<std::uint32_t> &slot : pending_channel_fade ) {
            slot.store( 0, std::memory_order_release );
        }
        for( std::atomic<std::uint32_t> &slot : pending_group_fade ) {
            slot.store( 0, std::memory_order_release );
        }
        channel_stop_needed_mask.store( 0, std::memory_order_release );
        group_fade_needed_mask.store( 0, std::memory_order_release );
        music_id_pending_activate_mask.store( 0, std::memory_order_release );
        music_id_deactivate_queued_mask.store( 0, std::memory_order_release );
        music_mutation_seq.store( 0, std::memory_order_release );
        last_queued_play_music_seq.store( ~std::uint64_t{ 0 }, std::memory_order_release );
        last_applied_play_music_seq.store( ~std::uint64_t{ 0 }, std::memory_order_release );
        pending_play_active_music.store( 0, std::memory_order_release );
    }
};

void decrement_pending_saturating( std::atomic<std::uint32_t> &slot ) noexcept
{
    std::uint32_t cur = slot.load( std::memory_order_acquire );
    while( cur > 0 &&
           !slot.compare_exchange_weak(
               cur, cur - 1, std::memory_order_acq_rel, std::memory_order_acquire ) ) {
    }
}

std::uint8_t music_id_bit( const SoundMusicId id ) noexcept
{
    const int idx = static_cast<int>( id );
    return ( idx >= 0 && idx < 8 ) ? static_cast<std::uint8_t>( 1u << idx ) : std::uint8_t{ 0 };
}

IAudioPresentationPort *registered_audio_port = nullptr;
HeadlessNoopAudioPresentationPort noop_audio_port;
SimAudioAsyncState sim_audio_state;

} // namespace

void register_audio_presentation_port( IAudioPresentationPort *const port ) noexcept
{
    sim_audio_state.reset();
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

bool is_sound_initialized() noexcept
{
    return active_audio_presentation_port().is_sound_initialized();
}
bool is_sound_enabled() noexcept
{
    return active_audio_presentation_port().is_sound_enabled();
}
bool is_active_music_id( const SoundMusicId id )
{
    if( !is_sound_initialized() ) {
        return id == SoundMusicId::title;
    }
    return active_audio_presentation_port().is_active_music_id( id );
}
SoundMusicId active_music_id()
{
    if( !is_sound_initialized() ) {
        return SoundMusicId::title;
    }
    return active_audio_presentation_port().active_music_id();
}
std::string active_music_id_string()
{
    if( !is_sound_initialized() ) {
        return "title";
    }
    return active_audio_presentation_port().active_music_id_string();
}
void activate_music_id( const SoundMusicId id )
{
    if( on_sim_thread() ) {
        const std::uint8_t bit = music_id_bit( id );
        sim_audio_state.music_id_pending_activate_mask.fetch_or( bit, std::memory_order_acq_rel );
        sim_audio_state.music_id_deactivate_queued_mask.fetch_and(
            static_cast<std::uint8_t>( ~bit ), std::memory_order_acq_rel );
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( [id]() {
        active_audio_presentation_port().activate_music_id( id );
    } );
}
void activate_music_id_by_name( const std::string_view name )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_id_pending_activate_mask.store( 0xFFu, std::memory_order_release );
        sim_audio_state.music_id_deactivate_queued_mask.store( 0, std::memory_order_release );
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [s = std::string( name )]() {
            active_audio_presentation_port().activate_music_id_by_name( s );
        } );
        return;
    }
    active_audio_presentation_port().activate_music_id_by_name( name );
}
void deactivate_music_id( const SoundMusicId id )
{
    if( on_sim_thread() ) {
        const std::uint8_t bit = music_id_bit( id );
        const bool had_pending = ( sim_audio_state.music_id_pending_activate_mask.fetch_and(
                                       static_cast<std::uint8_t>( ~bit ), std::memory_order_acq_rel ) &
                                   bit ) != 0;
        const bool deactivate_queued =
            ( sim_audio_state.music_id_deactivate_queued_mask.load( std::memory_order_acquire ) &
              bit ) != 0;
        if( !had_pending && ( deactivate_queued || !is_active_music_id( id ) ) ) {
            return;
        }
        sim_audio_state.music_id_deactivate_queued_mask.fetch_or( bit, std::memory_order_acq_rel );
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( [id]() {
        active_audio_presentation_port().deactivate_music_id( id );
    } );
}
void deactivate_music_id_by_name( const std::string_view name )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [s = std::string( name )]() {
            active_audio_presentation_port().deactivate_music_id_by_name( s );
        } );
        return;
    }
    active_audio_presentation_port().deactivate_music_id_by_name( name );
}
void deactivate_music_id_all()
{
    if( on_sim_thread() ) {
        sim_audio_state.music_id_pending_activate_mask.store( 0, std::memory_order_release );
        sim_audio_state.music_id_deactivate_queued_mask.store(
            static_cast<std::uint8_t>( 0xFFu & ~music_id_bit( SoundMusicId::title ) ),
            std::memory_order_release );
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( []() {
        active_audio_presentation_port().deactivate_music_id_all();
    } );
}
void update_music_id_is_empty_flag( const SoundMusicId id, const bool non_empty )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( [id, non_empty]() {
        active_audio_presentation_port().update_music_id_is_empty_flag( id, non_empty );
    } );
}
void update_music_id_is_empty_flag_by_name( const std::string_view name, const bool non_empty )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [s = std::string( name ), non_empty]() {
            active_audio_presentation_port().update_music_id_is_empty_flag_by_name( s, non_empty );
        } );
        return;
    }
    active_audio_presentation_port().update_music_id_is_empty_flag_by_name( name, non_empty );
}
void play_music( const std::string_view playlist )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [s = std::string( playlist )]() {
            active_audio_presentation_port().play_music( s );
        } );
        return;
    }
    active_audio_presentation_port().play_music( playlist );
}
void play_active_music()
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        const std::uint64_t cur_seq =
            sim_audio_state.music_mutation_seq.load( std::memory_order_acquire );
        if( sim_audio_state.pending_play_active_music.load( std::memory_order_acquire ) > 0 &&
            sim_audio_state.last_queued_play_music_seq.load( std::memory_order_acquire ) == cur_seq ) {
            return;
        }
        if( sim_audio_state.last_applied_play_music_seq.load( std::memory_order_acquire ) == cur_seq &&
            active_audio_presentation_port().is_active_music_synced_cached() ) {
            return;
        }
        sim_audio_state.last_queued_play_music_seq.store( cur_seq, std::memory_order_release );
        sim_audio_state.pending_play_active_music.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [cur_seq]() {
            struct PendingGuard {
                ~PendingGuard() noexcept {
                    sim_audio_state.pending_play_active_music.fetch_sub(
                        1, std::memory_order_acq_rel );
                }
            } guard;
            active_audio_presentation_port().play_active_music();
            sim_audio_state.last_applied_play_music_seq.store( cur_seq, std::memory_order_release );
        } );
        return;
    }
    active_audio_presentation_port().play_active_music();
}
void set_temporary_music( const std::string_view playlist )
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
        post_async_to_ui_thread( [s = std::string( playlist )]() {
            active_audio_presentation_port().set_temporary_music( s );
        } );
        return;
    }
    active_audio_presentation_port().set_temporary_music( playlist );
}
void clear_temporary_music()
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( []() {
        active_audio_presentation_port().clear_temporary_music();
    } );
}
void stop_music()
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( []() {
        active_audio_presentation_port().stop_music();
    } );
}
void update_music_volume()
{
    if( on_sim_thread() ) {
        sim_audio_state.music_mutation_seq.fetch_add( 1, std::memory_order_acq_rel );
    }
    post_async_to_ui_thread( []() {
        active_audio_presentation_port().update_music_volume();
    } );
}
bool has_variant_sound( const std::string_view id, const std::string_view variant,
                        const std::string_view season, const std::optional<bool> is_indoors,
                        const std::optional<bool> is_night )
{
    if( !is_sound_initialized() ) {
        return false;
    }
    return active_audio_presentation_port().has_variant_sound(
               id, variant, season, is_indoors, is_night );
}
bool has_exact_variant_sound( const std::string_view id, const std::string_view variant,
                              const std::string_view season, const std::optional<bool> is_indoors,
                              const std::optional<bool> is_night )
{
    if( !is_sound_initialized() ) {
        return false;
    }
    return active_audio_presentation_port().has_exact_variant_sound(
               id, variant, season, is_indoors, is_night );
}
void play_variant_sound( const std::string_view id, const std::string_view variant,
                         const std::string_view season, const std::optional<bool> is_indoors,
                         const std::optional<bool> is_night, const int volume )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        post_async_to_ui_thread( [sid = std::string( id ), svar = std::string( variant ),
            ssea = std::string( season ), is_indoors, is_night, volume]() {
            active_audio_presentation_port().play_variant_sound(
                sid, svar, ssea, is_indoors, is_night, volume );
        } );
        return;
    }
    active_audio_presentation_port().play_variant_sound( id, variant, season, is_indoors, is_night,
            volume );
}
void play_positional_variant_sound( const std::string_view id, const std::string_view variant,
                                    const std::string_view season, const std::optional<bool> is_indoors,
                                    const std::optional<bool> is_night, const int volume,
                                    const double angle_degrees, const double pitch_min,
                                    const double pitch_max )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        post_async_to_ui_thread( [sid = std::string( id ), svar = std::string( variant ),
                                      ssea = std::string( season ), is_indoors, is_night, volume,
            angle_degrees, pitch_min, pitch_max]() {
            active_audio_presentation_port().play_positional_variant_sound(
                sid, svar, ssea, is_indoors, is_night, volume, angle_degrees, pitch_min, pitch_max );
        } );
        return;
    }
    active_audio_presentation_port().play_positional_variant_sound(
        id, variant, season, is_indoors, is_night, volume, angle_degrees, pitch_min, pitch_max );
}
void play_ambient_variant_sound( const std::string_view id, const std::string_view variant,
                                 const std::string_view season, const std::optional<bool> is_indoors,
                                 const std::optional<bool> is_night, const int volume,
                                 const int channel, const int fade_in_duration_ms,
                                 const double pitch, const int loops )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() || volume <= 0 ||
            !active_audio_presentation_port().has_variant_sound(
                id, variant, season, is_indoors, is_night ) ) {
            return;
        }
        const bool track_channel =
            channel >= 0 && static_cast<std::size_t>( channel ) < kSimAudioChannelSlots;
        if( track_channel ) {
            const std::uint64_t ch_bit = std::uint64_t{ 1 } << channel;
            sim_audio_state.channel_stop_needed_mask.fetch_or(
                ch_bit, std::memory_order_acq_rel );
            sim_audio_state.group_fade_needed_mask.store(
                ~std::uint32_t{ 0 }, std::memory_order_release );
            sim_audio_state.pending_ambient_play[static_cast<std::size_t>( channel )].fetch_add(
                1, std::memory_order_acq_rel );
        }
        post_async_to_ui_thread( [sid = std::string( id ), svar = std::string( variant ),
                                      ssea = std::string( season ), is_indoors, is_night, volume,
            channel, fade_in_duration_ms, pitch, loops, track_channel]() {
            struct PendingGuard {
                int ch;
                bool active;
                ~PendingGuard() noexcept {
                    if( active ) {
                        sim_audio_state.pending_ambient_play[static_cast<std::size_t>( ch )].fetch_sub(
                            1, std::memory_order_acq_rel );
                    }
                }
            } guard{ channel, track_channel };
            active_audio_presentation_port().play_ambient_variant_sound(
                sid, svar, ssea, is_indoors, is_night, volume, channel, fade_in_duration_ms, pitch, loops );
        } );
        return;
    }
    active_audio_presentation_port().play_ambient_variant_sound(
        id, variant, season, is_indoors, is_night, volume, channel, fade_in_duration_ms, pitch, loops );
}
void play_sound_file( const std::string_view file, const int volume, const bool absolute_path )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        post_async_to_ui_thread( [sf = std::string( file ), volume, absolute_path]() {
            active_audio_presentation_port().play_sound_file( sf, volume, absolute_path );
        } );
        return;
    }
    active_audio_presentation_port().play_sound_file( file, volume, absolute_path );
}
void queue_melee_sound( MeleeSoundSequenceSpec sequence )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        post_async_to_ui_thread( [seq = std::move( sequence )]() mutable {
            active_audio_presentation_port().queue_melee_sound( std::move( seq ) );
        } );
        return;
    }
    active_audio_presentation_port().queue_melee_sound( std::move( sequence ) );
}
void queue_gunshot( QueuedSoundSpec sound, const std::chrono::steady_clock::time_point burst_start,
                    const int rpm, const int shot_index )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        post_async_to_ui_thread( [snd = std::move( sound ), burst_start, rpm, shot_index]() mutable {
            active_audio_presentation_port().queue_gunshot(
                std::move( snd ), burst_start, rpm, shot_index );
        } );
        return;
    }
    active_audio_presentation_port().queue_gunshot( std::move( sound ), burst_start, rpm, shot_index );
}
void process_queued_sounds()
{
    if( on_sim_thread() ) {
        return;
    }
    active_audio_presentation_port().process_queued_sounds();
}
std::optional<std::uint32_t> queued_sound_wait_ms()
{
    if( !is_sound_initialized() ) {
        return std::nullopt;
    }
    return marshal_to_ui_if_on_sim( []() {
        return active_audio_presentation_port().queued_sound_wait_ms();
    } );
}
void clear_queued_sounds()
{
    post_async_to_ui_thread( []() {
        active_audio_presentation_port().clear_queued_sounds();
    } );
}
void fade_audio_group( const int group, const int duration_ms )
{
    bool track_fade = false;
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        const bool in_range = group >= 0 && group < 32;
        const std::uint32_t bit = in_range ? ( std::uint32_t{ 1 } << group ) : 0u;
        const bool pending_group =
            !in_range ||
            ( sim_audio_state.group_fade_needed_mask.load( std::memory_order_acquire ) & bit ) != 0;
        const bool cached_active =
            active_audio_presentation_port().is_audio_group_playing_cached(
                group, duration_ms > 0 );
        const bool fade_in_flight =
            in_range && duration_ms > 0 &&
            sim_audio_state.pending_group_fade[static_cast<std::size_t>( group )].load(
                std::memory_order_acquire ) > 0;
        if( !pending_group && ( !cached_active || fade_in_flight ) ) {
            return;
        }
        if( in_range ) {
            sim_audio_state.group_fade_needed_mask.fetch_and( ~bit, std::memory_order_acq_rel );
            if( duration_ms > 0 ) {
                sim_audio_state.pending_group_fade[static_cast<std::size_t>( group )].fetch_add(
                    1, std::memory_order_acq_rel );
                track_fade = true;
            }
        }
    }
    post_async_to_ui_thread( [group, duration_ms, track_fade]() {
        struct PendingGuard {
            int grp;
            bool active;
            ~PendingGuard() noexcept {
                if( active ) {
                    decrement_pending_saturating(
                        sim_audio_state.pending_group_fade[static_cast<std::size_t>( grp )] );
                }
            }
        } guard{ group, track_fade };
        active_audio_presentation_port().fade_audio_group( group, duration_ms );
    } );
}
void stop_all_sfx( const int fade_out_ms )
{
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        sim_audio_state.channel_stop_needed_mask.store( 0, std::memory_order_release );
        sim_audio_state.group_fade_needed_mask.store( 0, std::memory_order_release );
    }
    post_async_to_ui_thread( [fade_out_ms]() {
        active_audio_presentation_port().stop_all_sfx( fade_out_ms );
    } );
}
void stop_reserved_channel( const int channel, const int fade_out_ms )
{
    bool track_fade = false;
    if( on_sim_thread() ) {
        if( !is_sound_enabled() ) {
            return;
        }
        const bool in_range =
            channel >= 0 && static_cast<std::size_t>( channel ) < kSimAudioChannelSlots;
        const std::uint64_t bit = in_range ? ( std::uint64_t{ 1 } << channel ) : 0ULL;
        const bool pending_play =
            !in_range ||
            ( ( sim_audio_state.channel_stop_needed_mask.load( std::memory_order_acquire ) & bit ) !=
              0 );
        const bool cached_playing =
            active_audio_presentation_port().is_reserved_channel_playing_cached( channel );
        const bool cached_fading_out =
            active_audio_presentation_port().is_reserved_channel_fading_out_cached( channel );
        const bool fade_in_flight =
            in_range && fade_out_ms > 0 &&
            sim_audio_state.pending_channel_fade[static_cast<std::size_t>( channel )].load(
                std::memory_order_acquire ) > 0;
        if( !pending_play &&
            ( !cached_playing || ( fade_out_ms > 0 && ( cached_fading_out || fade_in_flight ) ) ) ) {
            return;
        }
        if( in_range ) {
            sim_audio_state.channel_stop_needed_mask.fetch_and( ~bit, std::memory_order_acq_rel );
            if( fade_out_ms > 0 ) {
                sim_audio_state.pending_channel_fade[static_cast<std::size_t>( channel )].fetch_add(
                    1, std::memory_order_acq_rel );
                track_fade = true;
            }
        }
    }
    post_async_to_ui_thread( [channel, fade_out_ms, track_fade]() {
        struct PendingGuard {
            int ch;
            bool active;
            ~PendingGuard() noexcept {
                if( active ) {
                    decrement_pending_saturating(
                        sim_audio_state.pending_channel_fade[static_cast<std::size_t>( ch )] );
                }
            }
        } guard{ channel, track_fade };
        active_audio_presentation_port().stop_reserved_channel( channel, fade_out_ms );
    } );
}
bool is_reserved_channel_playing( const int channel )
{
    if( !is_sound_enabled() ) {
        return false;
    }
    if( on_sim_thread() ) {
        if( channel >= 0 && static_cast<std::size_t>( channel ) < kSimAudioChannelSlots &&
            sim_audio_state.pending_ambient_play[static_cast<std::size_t>( channel )].load(
                std::memory_order_acquire ) > 0 ) {
            return true;
        }
        return active_audio_presentation_port().is_reserved_channel_playing_cached( channel );
    }
    return active_audio_presentation_port().is_reserved_channel_playing( channel );
}
bool is_reserved_channel_fading_out( const int channel )
{
    if( !is_sound_enabled() ) {
        return false;
    }
    if( on_sim_thread() ) {
        return active_audio_presentation_port().is_reserved_channel_fading_out_cached( channel );
    }
    return active_audio_presentation_port().is_reserved_channel_fading_out( channel );
}
int set_reserved_channel_volume( const int channel, const int volume )
{
    if( !is_sound_enabled() ) {
        return 0;
    }
    if( on_sim_thread() ) {
        const int prev = active_audio_presentation_port().get_reserved_channel_volume_cached( channel );
        post_async_to_ui_thread( [channel, volume]() {
            active_audio_presentation_port().set_reserved_channel_volume( channel, volume );
        } );
        return prev;
    }
    return active_audio_presentation_port().set_reserved_channel_volume( channel, volume );
}
void set_reserved_channel_playback_rate( const int channel, const float rate )
{
    if( on_sim_thread() && !is_sound_enabled() ) {
        return;
    }
    post_async_to_ui_thread( [channel, rate]() {
        active_audio_presentation_port().set_reserved_channel_playback_rate( channel, rate );
    } );
}
int get_reserved_channel_volume( const int channel )
{
    if( !is_sound_enabled() ) {
        return 0;
    }
    if( on_sim_thread() ) {
        return active_audio_presentation_port().get_reserved_channel_volume_cached( channel );
    }
    return active_audio_presentation_port().get_reserved_channel_volume( channel );
}
void set_reserved_channel_position( const int channel, const int angle_deg, const int distance )
{
    if( on_sim_thread() && !is_sound_enabled() ) {
        return;
    }
    post_async_to_ui_thread( [channel, angle_deg, distance]() {
        active_audio_presentation_port().set_reserved_channel_position( channel, angle_deg, distance );
    } );
}
void set_time_slowed_hint( const bool slowed ) noexcept
{
    active_audio_presentation_port().set_time_slowed_hint( slowed );
}
void load_sound_effects( const JsonObject &jsobj )
{
    active_audio_presentation_port().load_sound_effects( jsobj );
}
void load_sound_effect_preload( const JsonObject &jsobj )
{
    active_audio_presentation_port().load_sound_effect_preload( jsobj );
}
void load_playlist( const JsonObject &jsobj )
{
    active_audio_presentation_port().load_playlist( jsobj );
}

} // namespace ccb::sim::session
