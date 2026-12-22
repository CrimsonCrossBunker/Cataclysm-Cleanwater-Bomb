#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/game/init.h"
#include "domains/systems/json.h"
#include "domains/systems/lua_error_log.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "scripting/lua_platform/lua_platform_loader.h"

namespace debug_menu
{

namespace
{

std::string format_short_time( const std::int64_t epoch_ms )
{
    const std::time_t secs = static_cast<std::time_t>( epoch_ms / 1000 );
    std::tm tm_buf{};
#if defined(_WIN32)
    localtime_s( &tm_buf, &secs );
#else
    localtime_r( &secs, &tm_buf );
#endif
    std::ostringstream os;
    os << std::setfill( '0' ) << std::setw( 2 ) << tm_buf.tm_hour << ':'
       << std::setw( 2 ) << tm_buf.tm_min << ':'
       << std::setw( 2 ) << tm_buf.tm_sec;
    return os.str();
}

void apply_notify_mode_selection( const lua_error_notify_mode mode )
{
    lua_error_log &log = lua_error_log::instance();
    options_manager *const opts = DynamicDataLoader::get_instance().options();
    if( opts != nullptr && opts->has_option( "LUA_ERROR_NOTIFY" ) ) {
        opts->get_option( "LUA_ERROR_NOTIFY" ).setValue( lua_error_log::notify_mode_id( mode ) );
        log.clear_notify_mode_override();
    } else {
        log.set_notify_mode( mode );
    }
}

void draw_notify_mode_combo()
{
    const lua_error_notify_mode current = lua_error_log::instance().notify_mode();
    int mode_idx = static_cast<int>( current );
    const std::string mode_popup = _( "Popup alert (deduplicated)" );
    const std::string mode_notice = _( "Notice + console badge" );
    const std::string mode_silent = _( "Record only" );
    const char *items[] = { mode_popup.c_str(), mode_notice.c_str(), mode_silent.c_str() };
    ImGui::SetNextItemWidth( 230.0f );
    if( ImGui::Combo( ( std::string( _( "Notify" ) ) + "###lua_err_notify" ).c_str(),
                      &mode_idx, items, IM_ARRAYSIZE( items ) ) ) {
        apply_notify_mode_selection( static_cast<lua_error_notify_mode>( mode_idx ) );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", _(
                               "Choose how Lua mod errors are surfaced during gameplay.  "
                               "Headless and automated tests never block on popups." ) );
    }
}

void draw_filter_combo( const char *label, const char *id, const std::set<std::string> &values,
                        std::string &selected )
{
    const std::string all_label = _( "All" );
    const std::string preview = selected.empty() ? all_label : selected;
    ImGui::SetNextItemWidth( 160.0f );
    if( ImGui::BeginCombo( ( std::string( label ) + id ).c_str(), preview.c_str() ) ) {
        if( ImGui::Selectable( ( all_label + id + "_all" ).c_str(), selected.empty() ) ) {
            selected.clear();
        }
        for( const std::string &v : values ) {
            if( ImGui::Selectable( v.c_str(), selected == v ) ) {
                selected = v;
            }
        }
        ImGui::EndCombo();
    }
}

bool entry_matches( const lua_error_entry &e, const std::string &mod_filter,
                    const std::string &source_filter, const std::string &text_filter )
{
    if( !mod_filter.empty() && e.mod_id != mod_filter ) {
        return false;
    }
    if( !source_filter.empty() && e.source != source_filter ) {
        return false;
    }
    if( text_filter.empty() ) {
        return true;
    }
    return e.mod_id.find( text_filter ) != std::string::npos ||
           e.handler.find( text_filter ) != std::string::npos ||
           e.source.find( text_filter ) != std::string::npos ||
           e.error.find( text_filter ) != std::string::npos ||
           e.traceback.find( text_filter ) != std::string::npos;
}

void draw_error_detail_pane( const lua_error_entry &entry )
{
    ImGui::SeparatorText( _( "Error Details" ) );
    if( ImGui::SmallButton( ( std::string( _( "Copy This Error" ) ) +
                              "###lua_err_copy_one" ).c_str() ) ) {
        const std::string report = lua_error_log::format_entry_text( entry );
        ImGui::SetClipboardText( report.c_str() );
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", string_format(
                             _( "Mod: %s | Stage: %s | Handler: %s | Turns: %lld -> %lld | Count: x%llu" ),
                             entry.mod_id.empty() ? "?" : entry.mod_id.c_str(),
                             entry.source.empty() ? "-" : entry.source.c_str(),
                             entry.handler.empty() ? "-" : entry.handler.c_str(),
                             static_cast<long long>( entry.first_turn ),
                             static_cast<long long>( entry.last_turn ),
                             static_cast<unsigned long long>( entry.repeat_count ) ).c_str() );

    ImGui::TextColored( ImVec4( 1.0f, 0.45f, 0.45f, 1.0f ), "%s", entry.error.c_str() );
    std::string trace_text = entry.traceback.empty()
                             ? std::string( _( "(No Lua traceback captured)" ) )
                             : entry.traceback;
    cataimgui::PushMonoFont();
    ImGui::InputTextMultiline( "###lua_err_trace", &trace_text,
                               ImVec2( -1.0f, -1.0f ),
                               ImGuiInputTextFlags_ReadOnly );
    ImGui::PopFont();
}

bool draw_errors_header( lua_error_log &log, const std::vector<lua_error_entry> &all_entries,
                         const std::vector<const lua_error_entry *> &filtered,
                         std::uint64_t &selected_error_id )
{
    draw_notify_mode_combo();
    ImGui::SameLine();
    if( ImGui::Button( ( std::string( _( "Copy Report" ) ) + "###lua_err_copy_md" ).c_str() ) ) {
        std::vector<lua_error_entry> snap;
        snap.reserve( filtered.size() );
        for( const lua_error_entry *e : filtered ) {
            snap.push_back( *e );
        }
        const std::string md = lua_error_log::format_markdown_report( snap );
        ImGui::SetClipboardText( md.c_str() );
    }
    ImGui::SameLine();
    if( ImGui::Button( ( std::string( _( "Copy JSON" ) ) + "###lua_err_copy_json" ).c_str() ) ) {
        std::vector<lua_error_entry> snap;
        snap.reserve( filtered.size() );
        for( const lua_error_entry *e : filtered ) {
            snap.push_back( *e );
        }
        const std::string js = lua_error_log::format_json_report( snap );
        ImGui::SetClipboardText( js.c_str() );
    }
    ImGui::SameLine();
    if( ImGui::Button( ( std::string( _( "Clear" ) ) + "###lua_err_clear" ).c_str() ) ) {
        log.clear();
        selected_error_id = 0;
        return false;
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", string_format(
                             _( "%zu unique / %llu total" ),
                             all_entries.size(),
                             static_cast<unsigned long long>( log.total_occurrences() ) ).c_str() );
    return true;
}

const lua_error_entry *draw_errors_table( const std::vector<const lua_error_entry *> &filtered,
        std::uint64_t &selected_error_id, const float table_h )
{
    const lua_error_entry *selected = nullptr;
    if( ImGui::BeginTable( "lua_errors_table", 7,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                           ImGuiTableFlags_SizingStretchProp,
                           ImVec2( 0.0f, table_h ) ) ) {
        ImGui::TableSetupColumn( _( "Turn" ), ImGuiTableColumnFlags_WidthFixed, 64.0f );
        ImGui::TableSetupColumn( _( "Time" ), ImGuiTableColumnFlags_WidthFixed, 76.0f );
        ImGui::TableSetupColumn( _( "Count" ), ImGuiTableColumnFlags_WidthFixed, 54.0f );
        ImGui::TableSetupColumn( _( "Mod" ), ImGuiTableColumnFlags_WidthFixed, 120.0f );
        ImGui::TableSetupColumn( _( "Stage" ), ImGuiTableColumnFlags_WidthFixed, 120.0f );
        ImGui::TableSetupColumn( _( "Handler" ), ImGuiTableColumnFlags_WidthStretch, 1.2f );
        ImGui::TableSetupColumn( _( "Error" ), ImGuiTableColumnFlags_WidthStretch, 2.5f );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        for( const lua_error_entry *e : filtered ) {
            ImGui::PushID( static_cast<int>( e->id ) );
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const bool is_sel = selected_error_id == e->id;
            const std::string turn_lbl = std::to_string( e->last_turn );
            if( ImGui::Selectable( turn_lbl.c_str(), is_sel,
                                   ImGuiSelectableFlags_SpanAllColumns ) ) {
                selected_error_id = e->id;
            }
            if( is_sel ) {
                selected = e;
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( format_short_time( e->last_seen_ms ).c_str() );
            ImGui::TableNextColumn();
            if( e->repeat_count > 1 ) {
                ImGui::TextColored( ImVec4( 1.0f, 0.8f, 0.3f, 1.0f ),
                                    "x%llu", static_cast<unsigned long long>( e->repeat_count ) );
            } else {
                ImGui::TextUnformatted( "1" );
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( e->mod_id.empty() ? "?" : e->mod_id.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( e->source.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( e->handler.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextColored( ImVec4( 1.0f, 0.45f, 0.45f, 1.0f ), "%s", e->error.c_str() );
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    return selected;
}

} // namespace

const char *tab_lua_errors_view::label() const
{
    return translate_marker( "Lua Errors" );
}

void tab_lua_errors_view::load_state( const JsonObject &nested )
{
    nested.read( "mod_filter", mod_filter );
    nested.read( "source_filter", source_filter );
    nested.read( "text_filter", text_filter );
}

void tab_lua_errors_view::save_state( JsonOut &jo ) const
{
    jo.member( "mod_filter", mod_filter );
    jo.member( "source_filter", source_filter );
    jo.member( "text_filter", text_filter );
}

void tab_lua_errors_view::draw_body( debug_console & )
{
    lua_error_log &log = lua_error_log::instance();
    log.mark_all_read();
    const std::vector<lua_error_entry> all_entries = log.entries_snapshot();

    std::set<std::string> mods;
    std::set<std::string> sources;
    for( const std::string &m : cata::lua_platform::loaded_mod_ids() ) {
        mods.insert( m );
    }
    for( const lua_error_entry &e : all_entries ) {
        if( !e.mod_id.empty() ) {
            mods.insert( e.mod_id );
        }
        if( !e.source.empty() ) {
            sources.insert( e.source );
        }
    }

    std::vector<const lua_error_entry *> filtered;
    filtered.reserve( all_entries.size() );
    for( auto it = all_entries.rbegin(); it != all_entries.rend(); ++it ) {
        if( entry_matches( *it, mod_filter, source_filter, text_filter ) ) {
            filtered.push_back( &*it );
        }
    }

    if( !draw_errors_header( log, all_entries, filtered, selected_error_id ) ) {
        return;
    }

    draw_filter_combo( _( "Mod" ), "###lua_err_mod_filter", mods, mod_filter );
    ImGui::SameLine();
    draw_filter_combo( _( "Stage" ), "###lua_err_src_filter", sources, source_filter );
    ImGui::SameLine();
    ImGui::SetNextItemWidth( -1.0f );
    ImGui::InputTextWithHint( "###lua_err_text_filter",
                              _( "Search mod, handler, error, or traceback..." ),
                              &text_filter );

    if( filtered.empty() ) {
        ImGui::Separator();
        ImGui::TextDisabled( "%s", all_entries.empty()
                             ? _( "No Lua errors recorded in this session." )
                             : _( "No Lua errors match the current filter." ) );
        return;
    }

    const float avail_h = ImGui::GetContentRegionAvail().y;
    const float table_h = std::max( 120.0f, avail_h * 0.52f );
    const lua_error_entry *selected = draw_errors_table( filtered, selected_error_id, table_h );
    if( selected == nullptr && !filtered.empty() ) {
        selected = filtered.front();
        selected_error_id = selected->id;
    }
    if( selected != nullptr ) {
        draw_error_detail_pane( *selected );
    }
}

} // namespace debug_menu
