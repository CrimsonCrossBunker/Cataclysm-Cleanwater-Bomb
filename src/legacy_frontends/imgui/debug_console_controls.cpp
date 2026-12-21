#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/systems/calendar.h"
#include "domains/systems/debug_actions_table.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

// Discrete play-speed positions in turns-per-second.
struct play_speed {
    float per_sec;
    const char *label;
};

constexpr std::array<play_speed, 5> speeds = { {
        { 0.25f, "0.25/s" },
        { 0.5f,  "0.5/s"  },
        { 1.0f,  "1/s"    },
        { 2.0f,  "2/s"    },
        { 4.0f,  "4/s"    },
    }
};

void draw_action_tooltip( const debug_action_entry &e )
{
    ImGui::BeginTooltip();
    if( e.tooltip != nullptr && e.tooltip[0] != '\0' ) {
        ImGui::TextUnformatted( e.tooltip );
    } else {
        ImGui::TextColored( ImVec4( 1.0f, 0.85f, 0.35f, 1.0f ), "%s",
                            e.label );
        ImGui::TextColored( ImVec4( 0.7f, 0.7f, 1.0f, 1.0f ),
                            "Category: %s", e.category );
    }
    ImGui::EndTooltip();
}

} // namespace

step_controller::outcome step_controller::tick( input_context &ctxt )
{
    if( !playing && pending_steps <= 0 ) {
        return outcome::idle;
    }
    using clock = std::chrono::steady_clock;
    const int sz = static_cast<int>( speeds.size() );
    const float speed = speeds[std::clamp( speed_idx, 0, sz - 1 )].per_sec;
    const clock::duration period = std::chrono::duration_cast<clock::duration>(
                                       std::chrono::duration<float>( 1.0f / speed ) );
    const clock::time_point now = clock::now();
    if( now - last_step_at < period ) {
        ctxt.handle_input( 5 );
        return outcome::busy;
    }
    last_step_at = now;
    if( !playing ) {
        pending_steps--;
    }
    // do_turn() blocks for player input when the avatar has moves and no
    // activity; drain moves to skip that. With an activity queued, let it
    // consume them normally.
    avatar &av = get_avatar();
    if( !av.mind().activity ) {
        av.set_moves( 0 );
    }
    if( g->do_turn() ) {
        return outcome::quit;
    }
    if( ff_stop_on_dbg_msg && debug_capture::is_initialized() ) {
        const std::vector<debug_log_entry> logs = debug_capture::instance().logs_snapshot();
        if( !logs.empty() && logs.back().turn_num
            == to_turns<int>( calendar::turn - calendar::turn_zero ) ) {
            pending_steps = 0;
            playing = false;
        }
    }
    if( ff_stop_on_dmg && get_avatar().get_hp() < ff_hp_baseline ) {
        pending_steps = 0;
        playing = false;
    }
    return outcome::busy;
}

void step_controller::request_step()
{
    ff_hp_baseline = get_avatar().get_hp();
    pending_steps = 1;
    // Sentinel: force the next tick() to fire immediately regardless of
    // the speed throttle.
    last_step_at = {};
}

void step_controller::load( const JsonObject &jo )
{
    jo.read( "speed_idx", speed_idx );
    jo.read( "ff_stop_on_dbg_msg", ff_stop_on_dbg_msg );
    jo.read( "ff_stop_on_dmg", ff_stop_on_dmg );
}

void step_controller::save( JsonOut &jo ) const
{
    jo.member( "speed_idx", speed_idx );
    jo.member( "ff_stop_on_dbg_msg", ff_stop_on_dbg_msg );
    jo.member( "ff_stop_on_dmg", ff_stop_on_dmg );
}

// Shared transport row: Step / Play-Pause / speed slider, plus
// safety stops on a second row.
void step_controller::draw_footer()
{
    avatar &you = get_avatar();
    speed_idx = std::clamp( speed_idx, 0, static_cast<int>( speeds.size() ) - 1 );

    if( ImGui::Button( "Step" ) ) {
        ff_hp_baseline = you.get_hp();
        pending_steps = 1;
        // Force immediate tick on next loop iteration regardless of slider.
        last_step_at = {};
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Advance one turn at current speed" );
    }
    ImGui::SameLine();
    const char *play_label = playing ? "Pause" : "Play";
    if( ImGui::Button( play_label ) ) {
        playing = !playing;
        if( playing ) {
            ff_hp_baseline = you.get_hp();
            last_step_at = {};
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Run turns continuously at current speed" );
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 220.0f );
    ImGui::SliderInt( "##speed", &speed_idx, 0,
                      static_cast<int>( speeds.size() ) - 1,
                      speeds[speed_idx].label );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Turns per real second for Play and Step" );
    }

    ImGui::SameLine();
    if( playing ) {
        ImGui::TextColored( ImVec4( 1.0f, 0.7f, 0.4f, 1.0f ), "%s", "PLAYING" );
    } else if( pending_steps > 0 ) {
        ImGui::TextDisabled( "%d", pending_steps );
    } else {
        ImGui::TextColored( ImVec4( 0.6f, 0.9f, 0.6f, 1.0f ), "%s", "PAUSED" );
    }

    ImGui::Checkbox( "Stop on new log entry", &ff_stop_on_dbg_msg );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Halts Play/Step whenever a captured trace line lands this turn" );
    }
    ImGui::SameLine();
    ImGui::Checkbox( "Stop on player damage", &ff_stop_on_dmg );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Stop Play/Step when player HP drops" );
    }
}

void omnibox_state::request_focus()
{
    focus_request = true;
}

bool omnibox_state::is_highlight( debug_menu_index action ) const
{
    return action == highlight_action
           && ImGui::GetFrameCount() < highlight_until_frame;
}

bool omnibox_state::take_focus( debug_menu_index action )
{
    if( action != focus_action ) {
        return false;
    }
    focus_action = debug_menu_index::last;
    return true;
}

void omnibox_state::load( const JsonObject &jo )
{
    jo.read( "omnibox_activate_on_select", activate_on_select );
}

void omnibox_state::save( JsonOut &jo ) const
{
    jo.member( "omnibox_activate_on_select", activate_on_select );
}

void omnibox_state::select_hit( debug_console &host, const debug_action_entry &e )
{
    if( activate_on_select ) {
        host.defer_action( e.id );
    } else {
        host.request_tab_switch( tab_id_for_category( e.category ) );
        highlight_action = e.id;
        focus_action = e.id;
        highlight_until_frame = ImGui::GetFrameCount() + 180;
        // jump_only actions immediately open a uilist and have no
        // inline control to pulse. Surface that explicitly so the
        // user isn't waiting for a highlight that will never appear.
        if( e.jump_only ) {
            jump_only_label = e.label;
        } else {
            jump_only_label.clear();
        }
    }
    query.clear();
    cached_query.clear();
    cached_hits.clear();
}

void omnibox_state::draw( debug_console &host )
{
    ImGui::SetNextItemWidth( 360.0f );
    if( focus_request ) {
        ImGui::SetKeyboardFocusHere();
        focus_request = false;
    }
    ImGui::InputTextWithHint( "##omnibox", "Search actions", &query );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Clear##omnibox_clear" ) ) {
        query.clear();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Clear the search query" );
    }
    ImGui::SameLine();
    ImGui::Checkbox( "Activate", &activate_on_select );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "On: click runs action.  Off: jumps to its tab" );
    }
    if( query.empty() ) {
        cached_query.clear();
        cached_hits.clear();
        return;
    }
    // Recompute fuzzy scores only when the query string changes.
    if( query != cached_query ) {
        cached_hits.clear();
        for( const debug_action_entry &e : all_actions() ) {
            std::string hay = std::string( e.label ) + " " + e.search_keys + " " + e.category;
            int s = fuzzy_score( hay, query );
            if( s > 0 ) {
                cached_hits.emplace_back( s, &e );
            }
        }
        std::sort( cached_hits.begin(), cached_hits.end(),
                   []( const auto & a, const auto & b ) {
            return a.first > b.first;
        } );
        cached_query = query;
    }
    const int total_hits = static_cast<int>( cached_hits.size() );
    int limit = total_hits < 10 ? total_hits : 10;
    for( int i = 0; i < limit; i++ ) {
        const int score = cached_hits[i].first;
        const debug_action_entry &e = *cached_hits[i].second;
        std::string label = std::string( e.label ) + "##om" + std::to_string( i );
        if( ImGui::Selectable( label.c_str() ) ) {
            select_hit( host, e );
        }
        ImGui::SameLine();
        ImGui::TextDisabled( "[%s] %d", e.category, score );
    }
    if( total_hits > limit ) {
        ImGui::TextDisabled( "(%d more matches)", total_hits - limit );
    }
    // jump_only follow-up message stays visible for the same window as the
    // highlight pulse. After the window expires, clear it.
    if( !jump_only_label.empty() ) {
        if( ImGui::GetFrameCount() < highlight_until_frame ) {
            ImGui::TextColored( ImVec4( 0.95f, 0.85f, 0.45f, 1.0f ), "%s",
                                string_format(
                                    "Jumped to tab; \"%s\" opens a dialog and has no inline control to highlight.",
                                    jump_only_label ).c_str() );
        } else {
            jump_only_label.clear();
        }
    }
    ImGui::Separator();
}

bool debug_console::is_omnibox_highlight( debug_menu_index action ) const
{
    return omni_->is_highlight( action );
}

bool debug_console::take_omnibox_focus( debug_menu_index action )
{
    return omni_->take_focus( action );
}

bool debug_console::debug_button( debug_menu_index action )
{
    const debug_action_entry *e = find_action( action );
    const char *label = e != nullptr ? e->label : "?";
    return debug_button_with_label( label, action );
}

bool debug_console::debug_button_with_label( const char *label,
        debug_menu_index action )
{
    if( take_omnibox_focus( action ) ) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool clicked = ImGui::Button( label );
    const debug_action_entry *e = find_action( action );
    if( e && ( ImGui::IsItemHovered() || ImGui::IsItemFocused() ) ) {
        draw_action_tooltip( *e );
    }
    if( clicked ) {
        defer_action( action );
        return true;
    }
    return false;
}

void debug_console::confirm_button( const char *label, const char *popup_id,
                                    const char *prompt, debug_menu_index action )
{
    if( take_omnibox_focus( action ) ) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool open = ImGui::Button( label );
    if( const debug_action_entry *e = find_action( action ) ) {
        if( ImGui::IsItemHovered() || ImGui::IsItemFocused() ) {
            draw_action_tooltip( *e );
        }
    }
    if( open ) {
        ImGui::OpenPopup( popup_id );
    }
    if( ImGui::BeginPopupModal( popup_id, nullptr, ImGuiWindowFlags_AlwaysAutoResize ) ) {
        ImGui::TextUnformatted( prompt );
        if( ImGui::Button( "Confirm" ) ) {
            defer_action( action );
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if( ImGui::Button( "Cancel" ) ) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

bool debug_console::highlight_checkbox( const char *label, bool *value,
                                        debug_menu_index pulse_target )
{
    if( pulse_target != debug_menu_index::last
        && take_omnibox_focus( pulse_target ) ) {
        ImGui::SetKeyboardFocusHere();
    }
    return ImGui::Checkbox( label, value );
}

void debug_console::export_bar( const std::string &name,
                                const std::function<std::string()> &build_md,
                                const std::function<std::string()> &build_json )
{
    ImGui::PushID( name.c_str() );
    if( ImGui::SmallButton( "Copy MD" ) ) {
        const std::string md = build_md();
        ImGui::SetClipboardText( md.c_str() );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Copy table as Markdown" );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Copy JSON" ) ) {
        const std::string js = build_json();
        ImGui::SetClipboardText( js.c_str() );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Copy table as JSON" );
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", name.c_str() );
    ImGui::PopID();
}

} // namespace debug_menu
