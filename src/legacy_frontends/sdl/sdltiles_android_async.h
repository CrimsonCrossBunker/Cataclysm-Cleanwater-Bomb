#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_ANDROID_ASYNC_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_ANDROID_ASYNC_H

#if defined(TILES)

#include <algorithm>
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
inline SDL_ScaleMode resolve_display_buffer_scale_mode(
    const std::string_view scaling_mode_opt, const int /*buf_w*/, const int /*buf_h*/,
    const int /*dst_w*/, const int /*dst_h*/, const bool /*is_android*/ ) noexcept
{
    if( scaling_mode_opt == "linear" ) {
        return SDL_SCALEMODE_LINEAR;
    }
    return SDL_SCALEMODE_NEAREST;
}

/**
 * Pure policy: an async published gameplay frame satisfies a pending recovery
 * redraw only when no modal/overlay UI adaptor sits above the main viewport.
 */
inline bool should_complete_recovery_redraw_after_published_frame(
    const bool recovery_redraw_pending, const std::size_t ui_stack_size ) noexcept
{
    return recovery_redraw_pending && ui_stack_size <= 1;
}

/**
 * Pure policy: only schedule a deferred font/shader prewarm when GPU texture
 * resources were actually rebuilt, avoiding stalls on resize-only events.
 */
inline bool should_schedule_recovery_prewarm(
    const std::uint64_t before_textures_gen, const std::uint64_t after_textures_gen ) noexcept
{
    return after_textures_gen != before_textures_gen;
}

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
        add_to_front,
    };
    kind op = kind::move_to_front;
    std::string list_key;
    input_event event;
    int action_counter = 0;
};

struct android_top_level_key_shortcut_decision {
    bool stop_text_input = false;
    bool add_shortcut = false;
    input_event shortcut_event;
};

inline android_top_level_key_shortcut_decision resolve_android_top_level_key_shortcut(
    const Uint32 sdl_ev_type, const input_event &key_evt,
    const bool hardware_keyboard_available, const bool auto_keyboard,
    const bool legacy_shortcuts_enabled, const bool has_keyname )
{
    android_top_level_key_shortcut_decision out;
    if( hardware_keyboard_available ||
        ( sdl_ev_type != CATA_KEYDOWN && sdl_ev_type != CATA_TEXTINPUT ) ) {
        return out;
    }
    out.stop_text_input = auto_keyboard;
    if( !legacy_shortcuts_enabled || key_evt.type != input_event_t::keyboard_char ) {
        return out;
    }
    const int lc = key_evt.get_first_input();
    if( lc <= 0 || ( key_evt.text.empty() && !has_keyname ) ) {
        return out;
    }
    out.add_shortcut = true;
    out.shortcut_event = input_event( lc, input_event_t::keyboard_char );
    out.shortcut_event.modifiers = key_evt.modifiers;
    if( !has_keyname ) {
        out.shortcut_event.text = key_evt.text;
    }
    return out;
}

struct android_shortcut_snapshot {
    std::string list_key = "DEFAULTMODE";
    std::vector<input_event> shortcuts;
    int user_action_counter = 0;
};

inline void apply_shortcut_mutation_to_snapshot(
    android_shortcut_snapshot &snapshot, const android_shortcut_mutation &mutation )
{
    if( mutation.list_key != snapshot.list_key ) {
        return;
    }
    auto &items = snapshot.shortcuts;
    if( mutation.op == android_shortcut_mutation::kind::remove_event ) {
        items.erase( std::remove( items.begin(), items.end(), mutation.event ), items.end() );
    } else if( mutation.op == android_shortcut_mutation::kind::add_to_front ) {
        items.erase( std::remove( items.begin(), items.end(), mutation.event ), items.end() );
        items.insert( items.begin(), mutation.event );
    }
}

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
void flush_android_pending_shortcut_mutations_on_sim();

/**
 * Drain one pending New UI HUD named action from cata::input_context_actions
 * into the sim_thread gameplay input queue. Returns true if forwarding was
 * paused because a non-hot action requires UI sync.
 */
bool pump_android_hud_queued_actions_from_ui( bool driving_mode );

#if defined(__ANDROID__)
void on_android_top_level_key_event( Uint32 sdl_ev_type, const input_event &key_evt );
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
