#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/imgui/debug_monitor_targets.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

using trace_row_sink = std::function<void( int, int, std::string, std::string, int )>;

void draw_trace_debug_filters_combo()
{
    const std::string filt_preview = string_format(
                                         "filters: %d / %d",
                                         static_cast<int>( debugmode::enabled_filters.size() ),
                                         static_cast<int>( debugmode::DF_LAST ) );
    ImGui::SetNextItemWidth( 180.0f );
    if( ImGui::BeginCombo( "##dbgf_combo", filt_preview.c_str() ) ) {
        if( ImGui::SmallButton( "All##dbgf" ) ) {
            for( int i = 0; i < static_cast<int>( debugmode::DF_LAST ); i++ ) {
                debugmode::enabled_filters.insert(
                    static_cast<debugmode::debug_filter>( i ) );
            }
        }
        ImGui::SameLine();
        if( ImGui::SmallButton( "None##dbgf" ) ) {
            debugmode::enabled_filters.clear();
        }
        ImGui::Separator();
        for( int i = 0; i < static_cast<int>( debugmode::DF_LAST ); i++ ) {
            const debugmode::debug_filter cat =
                static_cast<debugmode::debug_filter>( i );
            bool on = debugmode::enabled_filters.count( cat ) > 0;
            if( ImGui::Checkbox( debugmode::filter_name( cat ).c_str(), &on ) ) {
                if( on ) {
                    debugmode::enabled_filters.insert( cat );
                } else {
                    debugmode::enabled_filters.erase( cat );
                }
            }
        }
        ImGui::EndCombo();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Per-category gate for add_msg_debug emission" );
    }
}

void draw_trace_disk_controls( debug_capture &cap, capture_settings &s )
{
    ImGui::Checkbox( "Store on disk", &s.trace_file.enabled );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Mirror every captured line to a file on disk" );
    }
    ImGui::SameLine();
    const char *const fmt_items[] = { "JSONL", "CSV" };
    int fmt_idx = static_cast<int>( s.trace_file.format );
    ImGui::SetNextItemWidth( 80.0f );
    if( ImGui::Combo( "##disk_fmt", &fmt_idx, fmt_items, IM_ARRAYSIZE( fmt_items ) ) ) {
        const capture_format new_fmt = fmt_idx == 1
                                       ? capture_format::csv
                                       : capture_format::jsonl;
        if( new_fmt != s.trace_file.format ) {
            s.trace_file.format = new_fmt;
            const std::string desired = new_fmt == capture_format::csv ? ".csv" : ".jsonl";
            const std::string &p = s.trace_file.path;
            const size_t dot = p.find_last_of( '.' );
            const size_t slash = p.find_last_of( '/' );
            if( dot != std::string::npos
                && ( slash == std::string::npos || dot > slash ) ) {
                s.trace_file.path = p.substr( 0, dot ) + desired;
            } else if( !p.empty() ) {
                s.trace_file.path = p + desired;
            }
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "On-disk format (auto-renames extension)" );
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 240.0f );
    ImGui::InputTextWithHint( "##jsonl_path", "path", &s.trace_file.path );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Output path (relative to game working directory)" );
    }
    ImGui::SameLine();
    ImGui::Checkbox( "auto-flush", &s.trace_file.auto_flush );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Auto-flush each batch (off keeps buffered)" );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Flush" ) ) {
        cap.flush_trace_file();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Flush pending lines to disk now" );
    }
}

void draw_trace_ring_controls( debug_capture &cap, capture_settings &s )
{
    const float ring_w = 130.0f;
    int log_n = static_cast<int>( s.log_ring_size );
    ImGui::SetNextItemWidth( ring_w );
    if( ImGui::SliderInt( "##ring_log", &log_n, 100, 50000, "Log %d" ) ) {
        cap.resize_log_ring( static_cast<size_t>( log_n ) );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Clr##log" ) ) {
        cap.clear_logs();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Drop every entry from the captured-log ring" );
    }
    ImGui::SameLine();
    int ev_n = static_cast<int>( s.event_ring_size );
    ImGui::SetNextItemWidth( ring_w );
    if( ImGui::SliderInt( "##ring_ev", &ev_n, 100, 50000, "Event %d" ) ) {
        cap.resize_event_ring( static_cast<size_t>( ev_n ) );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Clr##ev" ) ) {
        cap.clear_events();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Drop every entry from the captured-event ring" );
    }
    ImGui::SameLine();
    int hook_n = static_cast<int>( s.hook_trace_ring_size );
    ImGui::SetNextItemWidth( ring_w );
    if( ImGui::SliderInt( "##ring_hook", &hook_n, 100, 50000, "Hook %d" ) ) {
        cap.resize_hook_trace_ring( static_cast<size_t>( hook_n ) );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Clr##hook" ) ) {
        cap.clear_hook_traces();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Drop every entry from the captured-hook-trace ring" );
    }
}

void draw_trace_capture_flags( capture_settings &s )
{
    ImGui::Checkbox( "Capture", &s.main_enabled );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Main capture gate (off freezes everything)" );
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "|" );
    ImGui::SameLine();
    ImGui::BeginDisabled( !s.main_enabled );
    ImGui::Checkbox( "add_msg_debug", &s.add_msg_debug_capture );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Capture add_msg_debug lines (needs debug_mode + filters)" );
    }
    ImGui::SameLine();
    draw_trace_debug_filters_combo();
    ImGui::SameLine();
    ImGui::Checkbox( "event_bus", &s.event_bus_capture );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Capture every event_bus emission (no per-category gate)" );
    }
    ImGui::SameLine();
    ImGui::Checkbox( "Hook fire trace", &s.hook_trace_capture );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Capture Lua hook dispatches with success, depth and timing" );
    }
    if( !debug_mode ) {
        ImGui::TextColored( ImVec4( 0.95f, 0.7f, 0.4f, 1.0f ), "%s",
                            "Debug mode off; add_msg_debug capture inert" );
    }
}

void draw_trace_category_combo( std::bitset<debugmode::DF_LAST> &log_category_mask )
{
    int active_cats = 0;
    for( int i = 0; i < static_cast<int>( debugmode::DF_LAST ); i++ ) {
        if( log_category_mask.test( i ) ) {
            active_cats++;
        }
    }
    const std::string cat_preview = string_format(
                                        "cats: %d / %d", active_cats,
                                        static_cast<int>( debugmode::DF_LAST ) );
    ImGui::SetNextItemWidth( 160.0f );
    if( ImGui::BeginCombo( "##trace_cats_combo", cat_preview.c_str() ) ) {
        if( ImGui::SmallButton( "All##trace_cat_all" ) ) {
            log_category_mask.set();
        }
        ImGui::SameLine();
        if( ImGui::SmallButton( "None##trace_cat_none" ) ) {
            log_category_mask.reset();
        }
        ImGui::Separator();
        for( int i = 0; i < static_cast<int>( debugmode::DF_LAST ); i++ ) {
            const debugmode::debug_filter cat =
                static_cast<debugmode::debug_filter>( i );
            bool on = log_category_mask.test( i );
            if( ImGui::Checkbox( debugmode::filter_name( cat ).c_str(), &on ) ) {
                log_category_mask.set( i, on );
            }
        }
        ImGui::EndCombo();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Display-side category gate (capture is not affected)" );
    }
}

void draw_trace_view_section( debug_console &host, bool &show_log, bool &show_event,
                              bool &show_monitor, bool &autoscroll,
                              std::bitset<debugmode::DF_LAST> &log_category_mask,
                              std::string &trace_filter )
{
    framed_section( "trace_view", "View", [&]() {
        ImGui::Checkbox( "Log", &show_log );
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s", "Show captured debug log lines in the feed" );
        }
        ImGui::SameLine();
        ImGui::Checkbox( "Event", &show_event );
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s", "Show captured event_bus events in the feed" );
        }
        ImGui::SameLine();
        bool hook_visible = host.hook_trace_visible();
        if( ImGui::Checkbox( "Hook", &hook_visible ) ) {
            host.set_hook_trace_visible( hook_visible );
        }
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s", "Show captured Lua hook fire traces in the feed" );
        }
        ImGui::SameLine();
        ImGui::Checkbox( "Monitor", &show_monitor );
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s",
                               "Show monitor snapshots in the feed (independent from the Log toggle)" );
        }
        ImGui::SameLine();
        ImGui::Checkbox( "Auto-scroll", &autoscroll );
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s",
                               "Snap to bottom on new rows (disable to read history)" );
        }
        ImGui::SameLine();
        draw_trace_category_combo( log_category_mask );
        ImGui::SameLine();
        ImGui::SetNextItemWidth( -1.0f );
        ImGui::InputTextWithHint( "##trace_filter", "filter (label or body)",
                                  &trace_filter );
    } );
}

bool trace_matches_filter( const std::string &trace_filter,
                           std::string_view label, std::string_view body )
{
    if( trace_filter.empty() ) {
        return true;
    }
    return label.find( trace_filter ) != std::string_view::npos
           || body.find( trace_filter ) != std::string_view::npos;
}

void collect_trace_rows( debug_capture &cap, bool show_log, bool show_event,
                         bool show_monitor, bool hook_visible,
                         const std::bitset<debugmode::DF_LAST> &log_category_mask,
                         const std::string &trace_filter, const trace_row_sink &sink )
{
    if( show_log || show_monitor ) {
        for( const debug_log_entry &e : cap.logs() ) {
            const bool is_monitor = e.category == debugmode::DF_MONITOR;
            if( is_monitor ? !show_monitor : !show_log ) {
                continue;
            }
            if( !is_monitor && !log_category_mask.test( e.category ) ) {
                continue;
            }
            const std::string lbl = debugmode::filter_name( e.category );
            if( trace_matches_filter( trace_filter, lbl, e.text ) ) {
                sink( e.turn_num, 0, lbl, e.text, e.category );
            }
        }
    }
    if( show_event ) {
        for( const event_log_entry &e : cap.events() ) {
            const std::string lbl = std::to_string( e.event_type_idx );
            if( trace_matches_filter( trace_filter, lbl, e.fields_oneline ) ) {
                sink( e.turn_num, 1, lbl, e.fields_oneline, -1 );
            }
        }
    }
    if( hook_visible ) {
        for( const hook_trace_entry &t : cap.hook_traces() ) {
            const std::string body = string_format( "%s us=%ld depth=%d",
                                                    t.success ? "ok" : "fail", t.us, t.depth );
            if( trace_matches_filter( trace_filter, t.hook_id, body ) ) {
                sink( t.turn_num, 2, t.hook_id, body, -1 );
            }
        }
    }
}

void draw_trace_feed_cell_row( int turn, int source, const std::string &label,
                               const std::string &body, int log_cat,
                               const char *source_name, const ImVec4 &source_color )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Text( "%d", turn );
    ImGui::TableNextColumn();
    ImGui::TextColored( source_color, "%s", source_name );
    ImGui::TableNextColumn();
    const float label_cw = ImGui::GetContentRegionAvail().x;
    if( source == 0 && log_cat >= 0 ) {
        ImGui::TextColored( category_color( log_cat ), "%s", label.c_str() );
    } else {
        ImGui::TextUnformatted( label.c_str() );
    }
    clip_tooltip( label, label_cw );
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( body, c_white );
}

void draw_add_monitor_controls( std::string &monitor_target_input,
                                int &monitor_target_type,
                                int &monitor_mode_idx,
                                std::string &monitor_label,
                                const char *const *mode_labels,
                                int n_mode_labels )
{
    // Table-driven dispatch: each entry carries the combo label, input
    // hint, optional validator, and snap-closure factory.
    const std::vector<monitor_target_entry> &targets = all_monitor_targets();
    const int n_targets = static_cast<int>( targets.size() );
    monitor_target_type = std::clamp( monitor_target_type, 0, n_targets - 1 );

    // ImGui::Combo wants a raw const char ** of options. Build a per-frame
    // label vector from the table; the table itself is rebuilt only once.
    std::vector<const char *> combo_labels;
    combo_labels.reserve( targets.size() );
    for( const monitor_target_entry &e : targets ) {
        combo_labels.push_back( e.label );
    }
    ImGui::SetNextItemWidth( 320 );
    ImGui::Combo( "Target##mon_target", &monitor_target_type,
                  combo_labels.data(), n_targets );

    const monitor_target_entry &target = targets[monitor_target_type];
    const bool needs_input = target.hint[0] != '\0';

    ImGui::SetNextItemWidth( 240 );
    ImGui::InputTextWithHint( "##mon_input",
                              needs_input ? target.hint : "(no input)",
                              &monitor_target_input,
                              needs_input ? 0 : ImGuiInputTextFlags_ReadOnly );
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 200 );
    ImGui::InputTextWithHint( "##mon_label", "label…", &monitor_label );
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 100 );
    ImGui::Combo( "##mon_mode", &monitor_mode_idx, mode_labels, n_mode_labels );
    ImGui::SameLine();
    const bool input_present = !needs_input || !monitor_target_input.empty();
    const bool input_valid = target.validate == nullptr ||
                             target.validate( monitor_target_input );
    ImGui::BeginDisabled( monitor_label.empty() || !input_present || !input_valid );
    const bool add_clicked = ImGui::Button( "Add" );
    ImGui::EndDisabled();
    if( add_clicked ) {
        const monitor_mode mode = static_cast<monitor_mode>( monitor_mode_idx );
        std::function<std::string()> snap = target.make_snap( monitor_target_input );
        if( snap ) {
            debug_capture::instance().add_monitor(
                monitor_label, std::move( snap ), mode );
            monitor_label.clear();
            monitor_target_input.clear();
        }
    }
}

void draw_active_monitor_row( monitor_entry &m, const char *const *mode_labels,
                              int now_turn, int &snap_id, int &remove_id )
{
    ImGui::PushID( m.id );
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Checkbox( "##en", &m.enabled );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( m.label.c_str() );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( mode_labels[static_cast<int>( m.mode )] );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( m.last_snapshot.c_str() );
    if( m.mode != monitor_mode::manual && m.last_snapshot_turn >= 0 ) {
        const int stale = now_turn - m.last_snapshot_turn;
        if( stale > 10 ) {
            ImGui::SameLine();
            ImGui::TextColored( ImVec4( 0.95f, 0.7f, 0.4f, 1.0f ),
                                " (stale %d)", stale );
        }
    }
    ImGui::TableNextColumn();
    if( ImGui::SmallButton( "Snap" ) ) {
        snap_id = m.id;
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Take a snapshot of this monitor right now and log it" );
    }
    ImGui::TableNextColumn();
    if( ImGui::SmallButton( "Remove" ) ) {
        remove_id = m.id;
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Delete this monitor permanently from the registry" );
    }
    ImGui::PopID();
}

void draw_active_monitors_table( const char *const *mode_labels )
{
    std::vector<monitor_entry> &mons = debug_capture::instance().monitors();
    if( mons.empty() ) {
        ImGui::TextDisabled( "%s", "(none)" );
        return;
    }
    if( !ImGui::BeginTable( "monitors_table", 6,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                            ImGuiTableFlags_Resizable |
                            ImGuiTableFlags_SizingStretchProp ) ) {
        return;
    }
    fit_col( "On" );
    ImGui::TableSetupColumn( "Label" );
    fit_col( "Mode" );
    ImGui::TableSetupColumn( "Last snapshot" );
    fit_col( "Snap" );
    fit_col( "Remove" );
    ImGui::TableHeadersRow();
    int remove_id = -1;
    int snap_id = -1;
    const int now_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    for( monitor_entry &m : mons ) {
        draw_active_monitor_row( m, mode_labels, now_turn, snap_id, remove_id );
    }
    ImGui::EndTable();
    if( snap_id >= 0 ) {
        debug_capture::instance().snapshot_monitor( snap_id );
    }
    if( remove_id >= 0 ) {
        debug_capture::instance().remove_monitor( remove_id );
    }
}

} // namespace

const char *tab_trace_view::label() const
{
    return "Trace";
}

void tab_trace_view::load_state( const JsonObject &nested )
{
    nested.read( "filter", trace_filter );
    nested.read( "show_log", trace_show_log );
    nested.read( "show_event", trace_show_event );
    nested.read( "show_monitor", trace_show_monitor );
    nested.read( "autoscroll", trace_autoscroll );
    nested.read( "monitor_target_input", monitor_target_input );
    nested.read( "monitor_target_type", monitor_target_type );
    nested.read( "monitor_mode_idx", monitor_mode_idx );
    uint64_t mask_bits = 0;
    if( nested.read( "log_category_mask", mask_bits ) ) {
        for( size_t i = 0; i < log_category_mask.size() && i < 64; ++i ) {
            log_category_mask.set( i, ( mask_bits >> i ) & 1ULL );
        }
    }
}

void tab_trace_view::save_state( JsonOut &jo ) const
{
    jo.member( "filter", trace_filter );
    jo.member( "show_log", trace_show_log );
    jo.member( "show_event", trace_show_event );
    jo.member( "show_monitor", trace_show_monitor );
    jo.member( "autoscroll", trace_autoscroll );
    jo.member( "monitor_target_input", monitor_target_input );
    jo.member( "monitor_target_type", monitor_target_type );
    jo.member( "monitor_mode_idx", monitor_mode_idx );
    uint64_t mask_bits = 0;
    for( size_t i = 0; i < log_category_mask.size() && i < 64; ++i ) {
        if( log_category_mask.test( i ) ) {
            mask_bits |= ( 1ULL << i );
        }
    }
    jo.member( "log_category_mask", mask_bits );
}

void tab_trace_view::draw_body( debug_console &host )
{
    debug_capture &cap = debug_capture::instance();
    capture_settings &s = cap.settings();

    // Collapsed by default so the entries feed below gets most of the height.
    if( ImGui::CollapsingHeader( "Capture##trace" ) ) {
        ImGui::PushID( "trace_capture" );
        ImGui::Indent();
        draw_trace_capture_flags( s );
        ImGui::Spacing();
        draw_trace_disk_controls( cap, s );
        ImGui::Spacing();
        draw_trace_ring_controls( cap, s );
        ImGui::EndDisabled();

        const size_t mon_count = cap.monitors().size();
        const std::string mon_header = string_format(
                                           "Monitors (%d)##cap_mon_header",
                                           static_cast<int>( mon_count ) );
        ImGui::SetNextItemOpen( mon_count > 0, ImGuiCond_Once );
        if( ImGui::CollapsingHeader( mon_header.c_str() ) ) {
            draw_monitors_body();
        }
        ImGui::Unindent();
        ImGui::PopID();
    }

    draw_trace_view_section( host, trace_show_log, trace_show_event,
                             trace_show_monitor, trace_autoscroll,
                             log_category_mask, trace_filter );

    const bool hook_visible = host.hook_trace_visible();
    const uint8_t now_mask = ( trace_show_log ? 1 : 0 ) |
                             ( trace_show_event ? 2 : 0 ) |
                             ( trace_show_monitor ? 4 : 0 );
    const uint64_t now_gen = cap.feed_generation();
    const bool need_rebuild = now_gen != cached_feed_gen
                              || now_mask != cached_toggle_mask
                              || hook_visible != cached_hook_visible
                              || trace_filter != cached_filter
                              || log_category_mask != cached_log_mask;
    if( need_rebuild ) {
        cached_rows.clear();
        collect_trace_rows( cap, trace_show_log, trace_show_event,
                            trace_show_monitor, hook_visible,
                            log_category_mask, trace_filter,
                            [&]( int turn, int source, std::string lbl, std::string body, int log_cat ) {
            cached_rows.push_back( { turn, source, std::move( lbl ), std::move( body ), log_cat } );
        } );
        std::stable_sort( cached_rows.begin(), cached_rows.end(),
                          []( const trace_row & a, const trace_row & b ) {
            return a.turn < b.turn;
        } );
        cached_feed_gen = now_gen;
        cached_toggle_mask = now_mask;
        cached_hook_visible = hook_visible;
        cached_filter = trace_filter;
        cached_log_mask = log_category_mask;
    }
    const std::vector<trace_row> &rows = cached_rows;

    static const char *const source_names[] = { "Log", "Event", "Hook" };
    static const ImVec4 source_colors[] = {
        ImVec4( 0.6f, 0.9f, 1.0f, 1.0f ),
        ImVec4( 0.7f, 1.0f, 0.7f, 1.0f ),
        ImVec4( 1.0f, 0.8f, 0.5f, 1.0f ),
    };
    const std::vector<export_column<trace_row>> export_cols = {
        { "Turn", "turn", []( const trace_row & r ) { return std::to_string( r.turn ); }, []( const trace_row & r ) { return std::to_string( r.turn ); } },
        { "Source", "src", []( const trace_row & r ) { return std::string( source_names[r.source] ); }, []( const trace_row & r ) { return "\"" + std::string( source_names[r.source] ) + "\""; } },
        { "Label", "label", []( const trace_row & r ) { return r.label; }, []( const trace_row & r ) { return "\"" + capture_json_escape( r.label ) + "\""; } },
        { "Detail", "body", []( const trace_row & r ) { return r.body; }, []( const trace_row & r ) { return "\"" + capture_json_escape( r.body ) + "\""; } },
    };
    export_rows( host, "trace", "trace", rows, export_cols );

    label_value( "Entries", "%d", static_cast<int>( rows.size() ) );
    if( !ImGui::BeginTable( "trace_feed", 4,
                            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                            ImGuiTableFlags_NoSavedSettings,
                            ImVec2( 0.0f, ImGui::GetContentRegionAvail().y ) ) ) {
        return;
    }
    uint64_t key = lk_mix( now_gen, rows.size() );
    key = lk_mix( key, now_mask );
    key = lk_mix( key, hook_visible ? 1u : 0u );
    key = lk_mix( key, log_category_mask.to_ullong() );
    key = lk_str( key, trace_filter );
    const std::vector<colspec<trace_row>> specs = {
        { "Turn", colw::fit, []( const trace_row & r ) { return std::to_string( r.turn ); } },
        { "Src", colw::fit, []( const trace_row & r ) { return std::string( source_names[r.source] ); } },
        { "Label", colw::fit, []( const trace_row & r ) { return r.label; }, 0.0f, 1.0f, 0.25f },
        { "Detail", colw::stretch },
    };
    setup_columns<trace_row>( "trace_feed", key, specs, rows );
    ImGui::TableSetupScrollFreeze( 0, 1 );
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin( static_cast<int>( rows.size() ) );
    while( clipper.Step() ) {
        grow_columns<trace_row>( "trace_feed", specs, rows, clipper.DisplayStart, clipper.DisplayEnd );
        for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
            const trace_row &r = rows[i];
            draw_trace_feed_cell_row( r.turn, r.source, r.label, r.body, r.log_cat,
                                      source_names[r.source], source_colors[r.source] );
        }
    }
    if( trace_autoscroll && rows.size() > trace_prev_row_count ) {
        ImGui::SetScrollHereY( 1.0f );
    }
    trace_prev_row_count = rows.size();
    ImGui::EndTable();
}

void tab_trace_view::draw_monitors_body()
{
    ImGui::TextWrapped( "%s", _(
                            "Snapshots fire every turn / on change / manually and are written to the "
                            "Trace tab under the DF_MONITOR category (and JSONL when enabled)." ) );

    ImGui::SeparatorText( "Add monitor" );
    static const char *const mode_labels[] = { "every_turn", "on_change", "manual" };
    draw_add_monitor_controls( monitor_target_input, monitor_target_type,
                               monitor_mode_idx, monitor_label,
                               mode_labels, IM_ARRAYSIZE( mode_labels ) );

    ImGui::SeparatorText( "Active monitors" );
    draw_active_monitors_table( mode_labels );
}

} // namespace debug_menu
