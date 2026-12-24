#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/systems/calendar.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/imgui/debug_monitor_targets.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

void draw_add_monitor_controls( std::string &monitor_target_input,
                                int &monitor_target_type,
                                int &monitor_mode_idx,
                                std::string &monitor_label,
                                const char *const *mode_labels,
                                int n_mode_labels )
{
    const std::vector<monitor_target_entry> &targets = all_monitor_targets();
    const int n_targets = static_cast<int>( targets.size() );
    monitor_target_type = std::clamp( monitor_target_type, 0, n_targets - 1 );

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
    ImGui::InputTextWithHint( "##mon_label", "label...", &monitor_label );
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
