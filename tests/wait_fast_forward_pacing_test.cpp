#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/game/sim_world.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "session/sim_thread_runner.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"

namespace
{

namespace sp = ccb::sim::prompts;
namespace ss = ccb::sim::session;

const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
const activity_id ACT_WAIT( "ACT_WAIT" );
const efftype_id effect_sleep( "sleep" );

class MockWaitAudioPort final : public ss::IAudioPresentationPort
{
    public:
        std::atomic<bool> sound_enabled{ false };
        std::atomic<bool> has_variant{ false };
        std::atomic<int> synced_music_id{ -1 };
        std::atomic<std::uint8_t> active_music_mask{
            1u << static_cast<int>( ss::SoundMusicId::title ) };
        std::array<std::atomic<bool>, 64> channel_playing{};
        std::array<std::atomic<bool>, 64> channel_fading_out{};
        std::atomic<bool> group1_playing{ false };
        std::atomic<bool> group1_fading_out{ false };
        std::mutex log_mtx;
        std::vector<std::string> events;

        void record( std::string ev ) {
            std::lock_guard<std::mutex> lock( log_mtx );
            events.push_back( std::move( ev ) );
        }
        bool has_event_in_order( const std::vector<std::string> &expected ) {
            std::lock_guard<std::mutex> lock( log_mtx );
            std::size_t idx = 0;
            for( const std::string &ev : events ) {
                if( idx < expected.size() && ev == expected[idx] ) {
                    ++idx;
                }
            }
            return idx == expected.size();
        }
        bool is_sound_initialized() const override {
            return true;
        }
        bool is_sound_enabled() const override {
            return sound_enabled.load( std::memory_order_acquire );
        }
        bool is_active_music_id( const ss::SoundMusicId id ) const override {
            const int idx = static_cast<int>( id );
            return idx >= 0 && idx < 8 &&
                   ( active_music_mask.load( std::memory_order_acquire ) & ( 1u << idx ) ) != 0;
        }
        ss::SoundMusicId active_music_id() const override {
            const std::uint8_t mask = active_music_mask.load( std::memory_order_acquire );
            for( int i = 0; i < 4; ++i ) {
                if( ( mask & ( 1u << i ) ) != 0 ) {
                    return static_cast<ss::SoundMusicId>( i );
                }
            }
            return ss::SoundMusicId::title;
        }
        std::string active_music_id_string() const override {
            return "title";
        }
        void activate_music_id( const ss::SoundMusicId id ) override {
            synced_music_id.store( -1, std::memory_order_release );
            const int idx = static_cast<int>( id );
            if( idx >= 0 && idx < 8 ) {
                active_music_mask.fetch_or( static_cast<std::uint8_t>( 1u << idx ),
                                            std::memory_order_acq_rel );
            }
            record( id == ss::SoundMusicId::sound ? "activate:sound" : "activate:other" );
        }
        void activate_music_id_by_name( std::string_view ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void deactivate_music_id( const ss::SoundMusicId id ) override {
            synced_music_id.store( -1, std::memory_order_release );
            const int idx = static_cast<int>( id );
            if( idx >= 0 && idx < 8 ) {
                active_music_mask.fetch_and( static_cast<std::uint8_t>( ~( 1u << idx ) ),
                                             std::memory_order_acq_rel );
            }
            record( id == ss::SoundMusicId::sound ? "deactivate:sound" : "deactivate:other" );
        }
        void deactivate_music_id_by_name( std::string_view ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void deactivate_music_id_all() override {
            synced_music_id.store( -1, std::memory_order_release );
            active_music_mask.store( 1u << static_cast<int>( ss::SoundMusicId::title ),
                                     std::memory_order_release );
        }
        void update_music_id_is_empty_flag( ss::SoundMusicId, bool ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void update_music_id_is_empty_flag_by_name( std::string_view, bool ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void play_music( std::string_view ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void play_active_music() override {
            synced_music_id.store(
                static_cast<int>( active_music_id() ), std::memory_order_release );
            record( "play_active_music" );
        }
        bool is_active_music_synced_cached() const override {
            return synced_music_id.load( std::memory_order_acquire ) ==
                   static_cast<int>( active_music_id() );
        }
        void set_temporary_music( std::string_view ) override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void clear_temporary_music() override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        void stop_music() override {
            synced_music_id.store( -1, std::memory_order_release );
            record( "stop_music" );
        }
        void update_music_volume() override {
            synced_music_id.store( -1, std::memory_order_release );
        }
        bool has_variant_sound( std::string_view, std::string_view, std::string_view,
                                std::optional<bool>, std::optional<bool> ) const override {
            return has_variant.load( std::memory_order_acquire );
        }
        bool has_exact_variant_sound( std::string_view, std::string_view, std::string_view,
                                      std::optional<bool>, std::optional<bool> ) const override {
            return has_variant.load( std::memory_order_acquire );
        }
        void play_variant_sound( std::string_view, std::string_view, std::string_view,
                                 std::optional<bool>, std::optional<bool>, int ) override {}
        void play_positional_variant_sound( std::string_view, std::string_view, std::string_view,
                                            std::optional<bool>, std::optional<bool>, int,
                                            double, double, double ) override {}
        void play_ambient_variant_sound( std::string_view, std::string_view, std::string_view,
                                         std::optional<bool>, std::optional<bool>, int,
                                         const int channel, int, double, int ) override {
            if( channel >= 0 && channel < static_cast<int>( channel_playing.size() ) ) {
                channel_playing[static_cast<std::size_t>( channel )].store(
                    true, std::memory_order_release );
                channel_fading_out[static_cast<std::size_t>( channel )].store(
                    false, std::memory_order_release );
            }
            if( channel == 3 ) {
                group1_playing.store( true, std::memory_order_release );
                group1_fading_out.store( false, std::memory_order_release );
            }
            record( "play_ambient:" + std::to_string( channel ) );
        }
        void play_sound_file( std::string_view, int, bool ) override {}
        void queue_melee_sound( ss::MeleeSoundSequenceSpec ) override {}
        void queue_gunshot( ss::QueuedSoundSpec, std::chrono::steady_clock::time_point, int,
                            int ) override {}
        void process_queued_sounds() override {}
        std::optional<std::uint32_t> queued_sound_wait_ms() const override {
            return std::nullopt;
        }
        void clear_queued_sounds() override {}
        void fade_audio_group( const int group, const int duration_ms ) override {
            if( group == 1 ) {
                if( duration_ms > 0 ) {
                    group1_fading_out.store( true, std::memory_order_release );
                } else {
                    group1_playing.store( false, std::memory_order_release );
                    group1_fading_out.store( false, std::memory_order_release );
                }
            }
            record( "fade_group:" + std::to_string( group ) );
        }
        bool is_audio_group_playing_cached( const int group,
                                            const bool exclude_fading_out ) const override {
            if( group != 1 ) {
                return false;
            }
            return group1_playing.load( std::memory_order_acquire ) &&
                   !( exclude_fading_out && group1_fading_out.load( std::memory_order_acquire ) );
        }
        void stop_all_sfx( int ) override {
            for( std::size_t i = 0; i < channel_playing.size(); ++i ) {
                channel_playing[i].store( false, std::memory_order_release );
                channel_fading_out[i].store( false, std::memory_order_release );
            }
            group1_playing.store( false, std::memory_order_release );
            group1_fading_out.store( false, std::memory_order_release );
        }
        void stop_reserved_channel( const int channel, const int fade_out_ms ) override {
            if( channel >= 0 && channel < static_cast<int>( channel_playing.size() ) ) {
                if( fade_out_ms > 0 ) {
                    channel_fading_out[static_cast<std::size_t>( channel )].store(
                        true, std::memory_order_release );
                } else {
                    channel_playing[static_cast<std::size_t>( channel )].store(
                        false, std::memory_order_release );
                    channel_fading_out[static_cast<std::size_t>( channel )].store(
                        false, std::memory_order_release );
                }
            }
            record( "stop_ch:" + std::to_string( channel ) );
        }
        bool is_reserved_channel_playing( const int channel ) const override {
            return channel >= 0 && channel < static_cast<int>( channel_playing.size() ) &&
                   channel_playing[static_cast<std::size_t>( channel )].load(
                       std::memory_order_acquire );
        }
        bool is_reserved_channel_fading_out( const int channel ) const override {
            return channel >= 0 && channel < static_cast<int>( channel_fading_out.size() ) &&
                   channel_fading_out[static_cast<std::size_t>( channel )].load(
                       std::memory_order_acquire );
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

class CountingBridgePort final : public sp::IGameplayBridgePort
{
    public:
        std::atomic<int> show_popup_calls{ 0 };
        std::atomic<int> show_overlay_calls{ 0 };
        std::atomic<int> reset_calls{ 0 };

        void show_gameplay_progress_popup( const std::string & ) override {
            show_popup_calls.fetch_add( 1, std::memory_order_relaxed );
        }
        void reset_gameplay_wait_popup() override {
            reset_calls.fetch_add( 1, std::memory_order_relaxed );
        }
        void show_gameplay_wait_overlay( const std::string & ) override {
            show_overlay_calls.fetch_add( 1, std::memory_order_relaxed );
        }
        sp::ScreenDims2D gameplay_terrain_window_dims() override {
            return { 80, 24 };
        }
        bool has_gameplay_pixel_minimap() override {
            return false;
        }
        void refresh_gameplay_pixel_minimap( bool ) override {}
        bool show_debug_error_prompt_ui(
            const std::string &, const std::string &, const std::string & ) override {
            return false;
        }
        void show_blood_test_results(
            const std::vector<std::string> &, const std::vector<sp::ColorAttrView> & ) override {}
        void show_auto_pickup_rule_matches_ui(
            const std::string &, const std::vector<std::string> & ) override {}
};

class CountingGameplayPromptPort final : public sp::IGameplayPromptPort
{
    public:
        std::atomic<int> redraw_calls{ 0 };

        bool confirm_gameplay_yn( const char *, const std::string & ) override {
            return false;
        }
        int confirm_gameplay_ynq( const char *, const std::string & ) override {
            return 0;
        }
        bool notify_gameplay_popup( const char *, const std::string &, int ) override {
            return false;
        }
        bool notify_gameplay_popup_getkey( const char *, const std::string & ) override {
            return false;
        }
        bool notify_gameplay_popup_ontop( const char *, const std::string & ) override {
            return false;
        }
        int choose_gameplay_menu(
            const char *, const sp::PromptMenuConfig &,
            const std::vector<sp::PromptMenuOption> &, int *, std::string * ) override {
            return -1;
        }
        int choose_gameplay_label(
            const char *, const std::string &, const std::vector<std::string> &,
            const std::vector<std::string> &, bool ) override {
            return -1;
        }
        int choose_gameplay_point_menu(
            const char *, const std::string &, const std::vector<std::string> &,
            const std::vector<ccb::protocol::world_coord> & ) override {
            return -1;
        }
        int choose_gameplay_point_menu(
            const char *, const sp::PromptMenuConfig &,
            const std::vector<sp::PromptMenuOption> &,
            const std::vector<ccb::protocol::world_coord> & ) override {
            return -1;
        }
        std::optional<int> prompt_gameplay_int(
            const char *, const std::string &, int, int, const std::string & ) override {
            return std::nullopt;
        }
        std::optional<int> prompt_gameplay_int_labeled(
            const char *, int, int, const std::string &, const std::string & ) override {
            return std::nullopt;
        }
        std::optional<int> prompt_gameplay_query_int(
            const char *, const std::string &, bool, int ) override {
            return std::nullopt;
        }
        std::optional<std::string> prompt_gameplay_text(
            const char *, const sp::PromptTextInputConfig & ) override {
            return std::nullopt;
        }
        int prompt_gameplay_getkey( const char *, const std::string & ) override {
            return 0;
        }
        int prompt_terminal_ynq(
            const char *, const std::string &,
            const std::function<void( const std::string & )> &,
            const std::function<void()> & ) override {
            return 0;
        }
        bool wait_terminal_any_key(
            const char *, const std::string &, const std::function<void()> & ) override {
            return false;
        }
        std::optional<ccb::protocol::world_coord> prompt_gameplay_omt_point(
            const std::string &, int ) override {
            return std::nullopt;
        }
        void wait_gameplay_any_key() override {}
        std::string prompt_cancel_activity_or_ignore(
            const std::string &, const std::string & ) override {
            return {};
        }
        void prompt_portal_storm_ack( const std::string & ) override {}
        void with_gameplay_static_popup(
            const std::string &, const std::function<void()> &fn, bool, bool ) override {
            if( fn ) {
                fn();
            }
        }
        void show_gameplay_wait_spinner( const std::string & ) override {}
        void show_gameplay_scrollable_text( const std::string &, const std::string & ) override {}
        void copy_text_to_clipboard( const std::string & ) override {}
        void redraw_gameplay_ui() override {
            redraw_calls.fetch_add( 1, std::memory_order_relaxed );
        }
        void redraw_invalidated_gameplay_ui() override {}
        int gameplay_ui_stack_depth() override {
            return 1;
        }
        void show_messages_dialog_view(
            const std::vector<sp::GameplayMessageView> &,
            const std::vector<std::pair<int, const char *>> &, bool ) override {}
        std::unique_ptr<sp::IScopedStatusPopupHandle> make_status_popup() override {
            return nullptr;
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_deathcam_popup(
            const std::string & ) override {
            return nullptr;
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_world_gen_wait(
            const std::string & ) override {
            return nullptr;
        }
};

void simulate_steady_wait_audio_turn()
{
    ss::play_active_music();
    ss::deactivate_music_id( ss::SoundMusicId::sound );
    for( const int ch : {
             12, 23, 24, 25, 26
         } ) {
        ss::stop_reserved_channel( ch, 200 );
    }
    for( const int grp : {
             1, 2, 4
         } ) {
        ss::fade_audio_group( grp, 1000 );
    }
    ss::play_ambient_variant_sound(
        "environment", "daytime", "spring", false, false, 100, 3, 1000 );
}

} // namespace

TEST_CASE( "sim_thread_audio_port_elides_steady_state_wait_flood", "[wait_pacing]" )
{
    MockWaitAudioPort mock;
    ss::IAudioPresentationPort *const prev_port = ss::audio_presentation_port();
    ss::register_audio_presentation_port( &mock );
    on_out_of_scope restore_port( [&]() {
        ss::register_audio_presentation_port( prev_port );
    } );

    constexpr int kWaitTurns = 2000;

    SECTION( "sound_disabled_emits_zero_tasks" ) {
        mock.sound_enabled.store( false, std::memory_order_release );
        mock.has_variant.store( false, std::memory_order_release );
        const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
        []() {
            for( int i = 0; i < kWaitTurns; ++i ) {
                simulate_steady_wait_audio_turn();
            }
        },
        []( bool & rendered ) {
            rendered = false;
        },
        std::chrono::microseconds( 2000 ) );
        CHECK( stats.sync_ui_calls == 0 );
        CHECK( stats.async_ui_tasks == 0 );
    }

    SECTION( "missing_ambient_variant_emits_no_flood" ) {
        mock.sound_enabled.store( true, std::memory_order_release );
        mock.has_variant.store( false, std::memory_order_release );
        const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
        []() {
            for( int i = 0; i < kWaitTurns; ++i ) {
                simulate_steady_wait_audio_turn();
            }
        },
        []( bool & rendered ) {
            rendered = false;
        },
        std::chrono::microseconds( 2000 ) );
        CHECK( stats.sync_ui_calls == 0 );
        CHECK( stats.async_ui_tasks <= 4 );
    }

    SECTION( "active_transitions_execute_then_steady_state_elides" ) {
        mock.sound_enabled.store( true, std::memory_order_release );
        mock.has_variant.store( true, std::memory_order_release );
        const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
        []() {
            ss::activate_music_id( ss::SoundMusicId::sound );
            ss::play_active_music();
            ss::play_ambient_variant_sound(
                "environment", "daytime", "spring", false, false, 100, 3, 1000 );
            ss::stop_reserved_channel( 3, 200 );
            ss::fade_audio_group( 1, 1000 );
            ss::deactivate_music_id( ss::SoundMusicId::sound );
            ss::stop_music();
            ss::play_active_music();
            for( int i = 0; i < kWaitTurns; ++i ) {
                ss::play_active_music();
                ss::deactivate_music_id( ss::SoundMusicId::sound );
                ss::stop_reserved_channel( 3, 200 );
                ss::stop_reserved_channel( 12, 300 );
                ss::fade_audio_group( 1, 1000 );
            }
        },
        []( bool & rendered ) {
            rendered = false;
        },
        std::chrono::microseconds( 2000 ) );
        CHECK( stats.sync_ui_calls == 0 );
        CHECK( stats.async_ui_tasks <= 16 );
        CHECK( mock.has_event_in_order( {
            "activate:sound",
            "play_ambient:3",
            "stop_ch:3",
            "fade_group:1",
            "deactivate:sound",
            "stop_music",
            "play_active_music",
        } ) );
    }
}

TEST_CASE( "wait_popup_active_flag_tracks_lifecycle_across_sim_thread", "[wait_pacing]" )
{
    CountingBridgePort bridge;
    sp::IGameplayBridgePort *const prev_bridge = sp::gameplay_bridge_port();
    sp::register_gameplay_bridge_port( &bridge );
    on_out_of_scope restore_bridge( [&]() {
        sp::reset_gameplay_wait_popup();
        sp::register_gameplay_bridge_port( prev_bridge );
    } );

    sp::reset_gameplay_wait_popup();
    CHECK_FALSE( sp::is_gameplay_wait_popup_active() );

    sp::show_gameplay_wait_overlay( "Waiting..." );
    CHECK( sp::is_gameplay_wait_popup_active() );
    sp::reset_gameplay_wait_popup();
    CHECK_FALSE( sp::is_gameplay_wait_popup_active() );

    bool saw_active = false;
    bool saw_cleared = true;
    const ccb::session::SimThreadStats stats = ccb::session::run_with_sim_thread(
    [&]() {
        sp::show_gameplay_wait_overlay( "Sleeping..." );
        saw_active = sp::is_gameplay_wait_popup_active();
        sp::reset_gameplay_wait_popup();
        saw_cleared = sp::is_gameplay_wait_popup_active();
    },
    []( bool & rendered ) {
        rendered = false;
    },
    std::chrono::microseconds( 2000 ) );
    CHECK( saw_active );
    CHECK_FALSE( saw_cleared );
    CHECK( bridge.show_overlay_calls.load() == 2 );
    CHECK( bridge.reset_calls.load() >= 2 );
    CHECK( stats.sync_ui_calls == 1 );
}

TEST_CASE( "handle_progress_ui_throttles_long_wait_overlay_and_preserves_autodrive",
           "[wait_pacing]" )
{
    CountingBridgePort bridge;
    CountingGameplayPromptPort gameplay_prompt;
    sp::IGameplayBridgePort *const prev_bridge = sp::gameplay_bridge_port();
    sp::IGameplayPromptPort *const prev_gameplay = sp::gameplay_prompt_port();
    sp::register_gameplay_bridge_port( &bridge );
    sp::register_gameplay_prompt_port( &gameplay_prompt );

    avatar &u = get_avatar();
    restore_on_out_of_scope restore_test_mode( test_mode );
    restore_on_out_of_scope restore_turn( calendar::turn );
    restore_on_out_of_scope restore_activity( u.mind().activity );
    restore_on_out_of_scope restore_backlog( u.mind().backlog );
    restore_on_out_of_scope restore_overlay_tp( g->sim_world().last_wait_overlay_redraw );
    restore_on_out_of_scope restore_terrain_tp( g->sim_world().last_wait_terrain_redraw );
    on_out_of_scope cleanup( [&]() {
        u.remove_effect( effect_sleep );
        u.mind().activity = player_activity();
        g->handle_progress_ui();
        sp::register_gameplay_bridge_port( prev_bridge );
        sp::register_gameplay_prompt_port( prev_gameplay );
    } );

    u.remove_effect( effect_sleep );
    u.mind().activity = player_activity();
    g->handle_progress_ui();
    bridge.show_overlay_calls.store( 0 );
    gameplay_prompt.redraw_calls.store( 0 );
    g->sim_world().last_wait_overlay_redraw = {};
    g->sim_world().last_wait_terrain_redraw = {};
    calendar::turn = calendar::turn_zero;
    test_mode = false;

    SECTION( "act_wait_wall_clock_throttles_overlay_and_terrain" ) {
        u.mind().activity = player_activity( ACT_WAIT, to_moves<int>( 5_hours ) );
        g->handle_progress_ui();
        REQUIRE( bridge.show_overlay_calls.load() == 1 );
        REQUIRE( gameplay_prompt.redraw_calls.load() == 1 );

        for( int minute = 1; minute <= 300; ++minute ) {
            calendar::turn = calendar::turn_zero + time_duration::from_minutes( minute );
            g->handle_progress_ui();
        }
        CHECK( bridge.show_overlay_calls.load() == 1 );
        CHECK( gameplay_prompt.redraw_calls.load() == 1 );

        g->sim_world().last_wait_overlay_redraw =
            std::chrono::steady_clock::now() - std::chrono::milliseconds( 150 );
        calendar::turn = calendar::turn_zero + 305_minutes;
        g->handle_progress_ui();
        CHECK( bridge.show_overlay_calls.load() == 2 );
        CHECK( gameplay_prompt.redraw_calls.load() == 1 );

        g->sim_world().last_wait_overlay_redraw =
            std::chrono::steady_clock::now() - std::chrono::milliseconds( 150 );
        g->sim_world().last_wait_terrain_redraw =
            std::chrono::steady_clock::now() - std::chrono::milliseconds( 300 );
        calendar::turn = calendar::turn_zero + 310_minutes;
        g->handle_progress_ui();
        CHECK( bridge.show_overlay_calls.load() == 3 );
        CHECK( gameplay_prompt.redraw_calls.load() == 2 );
    }

    SECTION( "act_autodrive_keeps_per_turn_redraw" ) {
        u.mind().activity = player_activity( ACT_AUTODRIVE, to_moves<int>( 1_hours ) );
        for( int t = 0; t < 4; ++t ) {
            calendar::turn = calendar::turn_zero + time_duration::from_turns( t );
            g->handle_progress_ui();
        }
        CHECK( bridge.show_overlay_calls.load() == 4 );
        CHECK( gameplay_prompt.redraw_calls.load() == 4 );
    }
}

TEST_CASE( "activity_fast_forward_hud_snapshot_is_lockfree_and_clears_on_reset",
           "[wait_pacing]" )
{
    CountingBridgePort bridge;
    sp::IGameplayBridgePort *const prev_bridge = sp::gameplay_bridge_port();
    sp::register_gameplay_bridge_port( &bridge );
    on_out_of_scope restore_bridge( [&]() {
        sp::reset_gameplay_wait_popup();
        sp::register_gameplay_bridge_port( prev_bridge );
    } );

    bool saw_active = false;
    bool saw_cleared_by_reset = false;
    bool saw_cleared_by_legacy_overlay = false;
    ss::ActivityProgressSnapshot captured;

    const auto sim_fn = [&]() {
        ss::ActivityProgressSnapshot snap;
        snap.active = true;
        snap.sleeping = false;
        snap.has_progress_ratio = true;
        snap.progress_ratio = 0.42f;
        snap.speed_multiplier = 180.0f;
        snap.caption = "Waiting...";
        snap.clock_text = "14:30:00";
        snap.hint_text = ". to interrupt";
        ss::set_activity_progress( snap );
        saw_active = ss::is_activity_progress_active();
        captured = ss::read_activity_progress();

        sp::reset_gameplay_wait_popup();
        saw_cleared_by_reset = !ss::is_activity_progress_active();

        ss::set_activity_progress( snap );
        sp::show_gameplay_wait_overlay( "Legacy fallback" );
        saw_cleared_by_legacy_overlay = !ss::is_activity_progress_active();
        sp::reset_gameplay_wait_popup();
    };
    const auto render_fn = []( bool & ) {};
    const std::chrono::microseconds period( 2000 );
    const ccb::session::SimThreadStats stats =
        ccb::session::run_with_sim_thread( sim_fn, render_fn, period );

    CHECK( saw_active );
    CHECK( captured.active );
    CHECK_FALSE( captured.sleeping );
    CHECK( captured.has_progress_ratio );
    CHECK( captured.progress_ratio == Approx( 0.42f ) );
    CHECK( captured.speed_multiplier == Approx( 180.0f ) );
    CHECK( captured.caption == "Waiting..." );
    CHECK( captured.clock_text == "14:30:00" );
    CHECK( captured.hint_text == ". to interrupt" );
    CHECK( saw_cleared_by_reset );
    CHECK( saw_cleared_by_legacy_overlay );
    // Only the explicit legacy show_gameplay_wait_overlay triggered a sync UI call;
    // set_activity_progress and reset_gameplay_wait_popup stayed completely non-blocking.
    CHECK( stats.sync_ui_calls == 1 );
}
