#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_ANDROID_ASYNC_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_ANDROID_ASYNC_H

#if defined(TILES)

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "sim/session/sim_ui_marshal_port.h"

class Character;
class game;
class map;

namespace sdltiles_shared
{

/**
 * Pure scale-mode policy for presenting display_buffer onto the output surface.
 *
 * When SCALING_MODE is "none" (the default) or "nearest":
 * - Both desktop and Android keep SDL_SCALEMODE_NEAREST to preserve crisp pixel
 *   art and text.
 * - "linear" explicitly opts into SDL_SCALEMODE_LINEAR filtering.
 */
SDL_ScaleMode resolve_display_buffer_scale_mode(
    std::string_view scaling_mode_opt, int buf_w, int buf_h,
    int dst_w, int dst_h, bool is_android ) noexcept;

/**
 * Pure policy: an async published gameplay frame satisfies a pending recovery
 * redraw only when no modal/overlay UI adaptor sits above the main viewport.
 */
bool should_complete_recovery_redraw_after_published_frame(
    bool recovery_redraw_pending, std::size_t ui_stack_size ) noexcept;

/**
 * Pure policy: only schedule a deferred font/shader prewarm when GPU texture
 * resources were actually rebuilt, avoiding stalls on resize-only events.
 */
bool should_schedule_recovery_prewarm(
    std::uint64_t before_textures_gen, std::uint64_t after_textures_gen ) noexcept;

/**
 * Build a named gameplay action payload for the sim_thread input queue and
 * classify whether it can run hot on the sim thread without a UI sync barrier.
 */
ccb::sim::session::QueuedGameplayInput build_queued_named_gameplay_action(
    std::string_view act_id, bool &out_is_hot );

/**
 * Thread-safe snapshot of Android gameplay state published by the sim thread
 * so the UI/render thread never reads live game state during async frames.
 */
struct android_shortcut_mutation {
    enum class kind {
        move_to_front,
        remove_event,
    };
    kind op = kind::move_to_front;
    std::string list_key;
    input_event event;
    int action_counter = 0;
};

struct android_shortcut_snapshot {
    std::string list_key = "DEFAULTMODE";
    std::vector<input_event> shortcuts;
    int user_action_counter = 0;
};

class android_top_level_state_store
{
    public:
        void publish_shortcuts( std::string list_key, std::vector<input_event> shortcuts,
                                int user_action_counter );
        android_shortcut_snapshot snapshot_shortcuts() const;

        void queue_shortcut_mutation( android_shortcut_mutation mutation );
        std::vector<android_shortcut_mutation> take_shortcut_mutations();

        void set_avatar_busy_for_tap_interrupt( bool busy ) noexcept {
            avatar_busy_.store( busy, std::memory_order_release );
        }
        bool avatar_busy_for_tap_interrupt() const noexcept {
            return avatar_busy_.load( std::memory_order_acquire );
        }

        void set_zoom_level( int zoom ) noexcept {
            zoom_level_.store( zoom, std::memory_order_release );
        }
        int zoom_level() const noexcept {
            return zoom_level_.load( std::memory_order_acquire );
        }

        void set_pause_interrupt_key( int key ) noexcept {
            pause_interrupt_key_.store( key, std::memory_order_release );
        }
        int pause_interrupt_key() const noexcept {
            return pause_interrupt_key_.load( std::memory_order_acquire );
        }

        void reset();

    private:
        mutable std::mutex mutex_;
        android_shortcut_snapshot shortcuts_;
        std::vector<android_shortcut_mutation> pending_mutations_;
        std::atomic<bool> avatar_busy_{ false };
        std::atomic<int> zoom_level_{ 16 };
        std::atomic<int> pause_interrupt_key_{ -1 };
};

android_top_level_state_store &android_top_level_state();

/**
 * Publish Android top-level UI snapshot state from the sim thread.
 * Safe to call on non-Android platforms (updates only atomic flags).
 */
void publish_android_top_level_sim_state( game &g_inst, const Character &u, map &here );

/**
 * Drain one pending New UI HUD named action from cata::input_context_actions
 * into the sim_thread gameplay input queue. Returns true if forwarding was
 * paused because a non-hot action requires UI sync.
 */
bool pump_android_hud_queued_actions_from_ui( bool driving_mode );

#if defined(__ANDROID__)
bool pump_android_top_level_pre_sdl_events( bool driving_mode, uint32_t ticks );
bool dispatch_android_top_level_sdl_event( const SDL_Event &ev, uint32_t ticks,
        bool &out_keep_draining );
void pump_android_top_level_post_sdl_events( uint32_t ticks );
bool android_is_shortcut_touch_active() noexcept;
void android_refresh_surrounding_shortcuts( const std::string &category );
int find_android_shortcut_index_at(
    const android_shortcut_snapshot &snap, float x, float y, float width, float height,
    float max_w, bool shortcut_right );
#endif

} // namespace sdltiles_shared

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_ANDROID_ASYNC_H
