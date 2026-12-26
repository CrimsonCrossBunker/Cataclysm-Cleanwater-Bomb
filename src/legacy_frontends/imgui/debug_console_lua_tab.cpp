#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/character/character_components.h"
#include "domains/game/sim_world.h"
#include "domains/systems/calendar.h"
#include "domains/systems/json.h"
#include "domains/systems/lua_error_log.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_loader.h"

namespace debug_menu
{

namespace
{

constexpr std::size_t max_lua_history = 50;

struct lua_snippet {
    const char *label;
    const char *code;
};

constexpr lua_snippet snippets[] = {
    {
        translate_marker( "Turn" ),
        "local ccb = require(\"ccb\")\nreturn ccb.services.turn()"
    },
    {
        translate_marker( "Avatar" ),
        "local ccb = require(\"ccb\")\nlocal a = ccb.services.handles.avatar()\n"
        "return a and a:position() or nil"
    },
    {
        translate_marker( "GC Info" ),
        "return collectgarbage(\"count\")"
    },
    {
        translate_marker( "Print Demo" ),
        "print(\"hello\", 42, true)\nreturn { ok = true, nested = { x = 1, y = 2 } }"
    },
};

std::string format_memory_size( const std::size_t bytes )
{
    if( bytes >= 1024U * 1024U ) {
        return string_format( "%.2f MiB", static_cast<double>( bytes ) / ( 1024.0 * 1024.0 ) );
    }
    return string_format( "%.1f KiB", static_cast<double>( bytes ) / 1024.0 );
}

void draw_turn_task_rows( const char *scope_label, const std::vector<lua_turn_task> &tasks )
{
    for( const lua_turn_task &task : tasks ) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted( scope_label );
        ImGui::TableNextColumn();
        ImGui::Text( "%lld", static_cast<long long>( to_turn<std::int64_t>( task.due ) ) );
        ImGui::TableNextColumn();
        ImGui::TextUnformatted( task.mod.c_str() );
        ImGui::TableNextColumn();
        ImGui::TextUnformatted( task.handler.c_str() );
        ImGui::TableNextColumn();
        ImGui::Text( "%zu", task.data.size() );
    }
}

void draw_queued_turn_tasks_table()
{
    const auto &avatar_queue = g->sim_world().lua_avatar_turn_tasks;
    const auto &char_queue = get_avatar().identity().lua_turn_tasks;
    const std::size_t total = avatar_queue.size() + char_queue.size();
    ImGui::TextDisabled( "%s", string_format(
                             _( "Queued turn tasks: %zu (world/avatar=%zu, character=%zu)" ),
                             total, avatar_queue.size(), char_queue.size() ).c_str() );
    if( total == 0 ) {
        return;
    }
    if( !ImGui::BeginTable( "lua_turn_tasks_table", 5,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                            ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_ScrollY,
                            ImVec2( 0.0f, fit_table_height( static_cast<int>( total ), 180.0f ) ) ) ) {
        return;
    }
    ImGui::TableSetupColumn( _( "Scope" ), ImGuiTableColumnFlags_WidthFixed, 90.0f );
    ImGui::TableSetupColumn( _( "Due Turn" ), ImGuiTableColumnFlags_WidthFixed, 90.0f );
    ImGui::TableSetupColumn( _( "Mod" ), ImGuiTableColumnFlags_WidthStretch, 1.0f );
    ImGui::TableSetupColumn( _( "Handler" ), ImGuiTableColumnFlags_WidthStretch, 1.8f );
    ImGui::TableSetupColumn( _( "Data Keys" ), ImGuiTableColumnFlags_WidthFixed, 80.0f );
    ImGui::TableHeadersRow();
    draw_turn_task_rows( _( "avatar" ), avatar_queue );
    draw_turn_task_rows( _( "character" ), char_queue );
    ImGui::EndTable();
}

} // namespace

const char *tab_lua_view::label() const
{
    return translate_marker( "Lua" );
}

void tab_lua_view::load_state( const JsonObject &nested )
{
    nested.read( "selected_mod", selected_mod );
    nested.read( "source", source );
    if( nested.has_array( "history" ) ) {
        history.clear();
        for( const JsonValue &entry : nested.get_array( "history" ) ) {
            const std::string cmd = entry.get_string();
            if( !cmd.empty() && history.size() < max_lua_history ) {
                history.push_back( cmd );
            }
        }
    }
}

void tab_lua_view::save_state( JsonOut &jo ) const
{
    jo.member( "selected_mod", selected_mod );
    jo.member( "source", source );
    jo.member( "history" );
    jo.start_array();
    for( const std::string &cmd : history ) {
        jo.write( cmd );
    }
    jo.end_array();
}

void tab_lua_view::push_history( const std::string &cmd )
{
    if( cmd.empty() ) {
        return;
    }
    if( !history.empty() && history.back() == cmd ) {
        history_cursor = -1;
        history_draft.clear();
        return;
    }
    history.push_back( cmd );
    if( history.size() > max_lua_history ) {
        history.erase( history.begin(),
                       history.begin() + static_cast<std::ptrdiff_t>( history.size() - max_lua_history ) );
    }
    history_cursor = -1;
    history_draft.clear();
}

void tab_lua_view::draw_history_and_snippets( debug_console &host, const bool selected_loaded )
{
    const auto step_history = [&]( const int delta ) {
        if( history.empty() ) {
            return;
        }
        if( delta < 0 ) {
            if( history_cursor == -1 ) {
                history_draft = source;
                history_cursor = static_cast<int>( history.size() ) - 1;
            } else if( history_cursor > 0 ) {
                --history_cursor;
            }
            source = history[history_cursor];
        } else if( history_cursor != -1 ) {
            ++history_cursor;
            if( history_cursor >= static_cast<int>( history.size() ) ) {
                history_cursor = -1;
                source = history_draft;
            } else {
                source = history[history_cursor];
            }
        }
    };

    ImGui::BeginDisabled( history.empty() );
    if( ImGui::SmallButton( ( std::string( _( "Prev" ) ) + "###lua_hist_prev" ).c_str() ) ) {
        step_history( -1 );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( ( std::string( _( "Next" ) ) + "###lua_hist_next" ).c_str() ) ) {
        step_history( 1 );
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 160.0f );
    const std::string hist_preview = string_format( _( "History (%zu)" ), history.size() );
    if( ImGui::BeginCombo( "###lua_hist_combo", hist_preview.c_str() ) ) {
        for( int i = static_cast<int>( history.size() ) - 1; i >= 0; --i ) {
            std::string line = history[i];
            const std::size_t nl = line.find( '\n' );
            if( nl != std::string::npos ) {
                line = line.substr( 0, nl ) + "...";
            }
            if( line.size() > 60 ) {
                line.resize( 57 );
                line += "...";
            }
            ImGui::PushID( i );
            if( ImGui::Selectable( line.c_str(), history_cursor == i ) ) {
                history_cursor = i;
                source = history[i];
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if( ImGui::SmallButton( ( std::string( _( "Clear" ) ) + "###lua_clear" ).c_str() ) ) {
        source.clear();
        history_cursor = -1;
    }
    for( const lua_snippet &sn : snippets ) {
        ImGui::SameLine();
        if( ImGui::SmallButton( _( sn.label ) ) ) {
            source = sn.code;
            history_cursor = -1;
        }
    }

    cataimgui::PushMonoFont();
    ImGui::InputTextMultiline( "###lua_source", &source, ImVec2( -1.0f, 165.0f ) );
    const bool editor_active = ImGui::IsItemActive();
    ImGui::PopFont();

    if( editor_active ) {
        const ImGuiIO &io = ImGui::GetIO();
        const bool single_line = source.find( '\n' ) == std::string::npos;
        if( ( io.KeyCtrl || single_line ) && ImGui::IsKeyPressed( ImGuiKey_UpArrow, false ) ) {
            step_history( -1 );
        } else if( ( io.KeyCtrl || single_line ) && ImGui::IsKeyPressed( ImGuiKey_DownArrow, false ) ) {
            step_history( 1 );
        }
        if( selected_loaded && io.KeyCtrl &&
            ( ImGui::IsKeyPressed( ImGuiKey_Enter, false ) ||
              ImGui::IsKeyPressed( ImGuiKey_KeypadEnter, false ) ) ) {
            push_history( source );
            host.request_lua( selected_mod, source );
        }
    }
}

void tab_lua_view::draw_runtime_health_section()
{
    if( !ImGui::CollapsingHeader(
            ( std::string( _( "Runtime Health & Tasks" ) ) + "###lua_runtime_health" ).c_str() ) ) {
        return;
    }
    const std::vector<cata::lua_platform::mod_runtime_stats> stats =
        cata::lua_platform::collect_runtime_stats();
    if( ImGui::SmallButton(
            ( std::string( _( "GC Full (All Mods)" ) ) + "###lua_gc_all" ).c_str() ) ) {
        std::size_t before = 0;
        std::size_t after = 0;
        std::string err;
        gc_ok = cata::lua_platform::run_lua_gc( "*", true, before, after, err );
        gc_status = gc_ok
                    ? string_format( _( "GC full (all): %s -> %s" ),
                                     format_memory_size( before ).c_str(),
                                     format_memory_size( after ).c_str() )
                    : err;
    }
    if( !gc_status.empty() ) {
        ImGui::SameLine();
        ImGui::TextColored( gc_ok ? ImVec4( 0.6f, 0.9f, 0.6f, 1.0f )
                            : ImVec4( 1.0f, 0.45f, 0.45f, 1.0f ),
                            "%s", gc_status.c_str() );
    }
    if( ImGui::BeginTable( "lua_mod_stats", 6,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                           ImGuiTableFlags_SizingStretchProp,
                           ImVec2( 0.0f, fit_table_height( static_cast<int>( stats.size() ), 200.0f ) ) ) ) {
        ImGui::TableSetupColumn( _( "Mod" ), ImGuiTableColumnFlags_WidthStretch, 1.6f );
        ImGui::TableSetupColumn( _( "Memory" ), ImGuiTableColumnFlags_WidthFixed, 95.0f );
        ImGui::TableSetupColumn( _( "Handlers" ), ImGuiTableColumnFlags_WidthFixed, 76.0f );
        ImGui::TableSetupColumn( _( "Hooks" ), ImGuiTableColumnFlags_WidthFixed, 68.0f );
        ImGui::TableSetupColumn( _( "Tasks" ), ImGuiTableColumnFlags_WidthFixed, 68.0f );
        ImGui::TableSetupColumn( _( "GC" ), ImGuiTableColumnFlags_WidthFixed, 130.0f );
        ImGui::TableHeadersRow();
        for( const auto &st : stats ) {
            ImGui::PushID( st.mod_id.c_str() );
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( st.mod_id.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( format_memory_size( st.lua_memory_bytes ).c_str() );
            ImGui::TableNextColumn();
            ImGui::Text( "%zu", st.registered_handlers );
            ImGui::TableNextColumn();
            ImGui::Text( "%zu", st.registered_hooks );
            ImGui::TableNextColumn();
            ImGui::Text( "%zu", st.pending_persistent_tasks );
            ImGui::TableNextColumn();
            const auto trigger_gc = [&]( const bool full ) {
                std::size_t before = 0;
                std::size_t after = 0;
                std::string err;
                gc_ok = cata::lua_platform::run_lua_gc( st.mod_id, full, before, after, err );
                gc_status = gc_ok
                            ? string_format( _( "GC %s [%s]: %s -> %s" ),
                                             full ? _( "full" ) : _( "step" ),
                                             st.mod_id.c_str(),
                                             format_memory_size( before ).c_str(),
                                             format_memory_size( after ).c_str() )
                            : err;
            };
            if( ImGui::SmallButton( _( "Step" ) ) ) {
                trigger_gc( false );
            }
            ImGui::SameLine();
            if( ImGui::SmallButton( _( "Full" ) ) ) {
                trigger_gc( true );
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    draw_queued_turn_tasks_table();
}

void tab_lua_view::draw_body( debug_console &host )
{
    if( auto completed = host.consume_lua_result() ) {
        result_ok = completed->ok;
        result = completed->ok ? completed->result : ( std::string( "Error: " ) + completed->result );
    }
    if( auto reloaded = host.consume_lua_reload_result() ) {
        reload_ok = reloaded->ok;
        reload_requires_full = !reloaded->ok &&
                               reloaded->result.find( "requires_full_data_reload" ) != std::string::npos;
        reload_status = reloaded->ok
                        ? std::string( _( "Lua Mod scripts reloaded successfully." ) )
                        : reloaded->result;
    }

    const std::size_t err_count = lua_error_log::instance().entry_count();
    if( err_count > 0 ) {
        ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.72f, 0.18f, 0.18f, 1.0f ) );
        ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.85f, 0.25f, 0.25f, 1.0f ) );
        const std::string badge = string_format( _( "View Lua Errors (%zu)" ),
                                  err_count ) + "###lua_goto_err";
        if( ImGui::SmallButton( badge.c_str() ) ) {
            host.request_tab_switch( "lua_errors" );
        }
        ImGui::PopStyleColor( 2 );
        ImGui::Separator();
    }

    if( !cata::lua_platform::is_enabled() ) {
        ImGui::TextUnformatted( _( "Lua Platform is not enabled in this build." ) );
        return;
    }
    const std::vector<std::string> mods = cata::lua_platform::loaded_mod_ids();
    if( mods.empty() ) {
        ImGui::TextUnformatted( _( "No Lua Mods are loaded in this world." ) );
        return;
    }
    if( selected_mod.empty() ) {
        selected_mod = mods.front();
    }
    ImGui::SetNextItemWidth( 240.0f );
    if( ImGui::BeginCombo( ( std::string( _( "Mod" ) ) + "###lua_mod_combo" ).c_str(),
                           selected_mod.c_str() ) ) {
        for( const std::string &mod : mods ) {
            if( ImGui::Selectable( mod.c_str(), mod == selected_mod ) ) {
                selected_mod = mod;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if( ImGui::Button( ( std::string( _( "Reload Lua Mod scripts" ) ) +
                         "###lua_reload_btn" ).c_str() ) ) {
        host.request_lua_reload();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", _(
                               "Re-execute active Lua entry scripts when static definitions are unchanged." ) );
    }
    if( !reload_status.empty() ) {
        const ImVec4 col = reload_ok ? ImVec4( 0.6f, 0.9f, 0.6f, 1.0f )
                           : reload_requires_full ? ImVec4( 1.0f, 0.8f, 0.35f, 1.0f )
                           : ImVec4( 1.0f, 0.45f, 0.45f, 1.0f );
        ImGui::TextColored( col, "%s", reload_status.c_str() );
        if( reload_requires_full ) {
            ImGui::TextColored( ImVec4( 1.0f, 0.8f, 0.35f, 1.0f ), "%s",
                                _( "Static .data.lua definitions changed; a full data/world reload is required." ) );
        }
    }

    ImGui::TextWrapped( "%s", _(
                            "Runs in the selected Mod's existing Lua state.  Changes are not rolled back on error.  "
                            "Press Ctrl+Enter to run, Ctrl+Up/Down for history.  print(...) output and return values appear below." ) );

    const bool selected_loaded = std::find( mods.begin(), mods.end(), selected_mod ) != mods.end();
    draw_history_and_snippets( host, selected_loaded );
    if( !selected_loaded ) {
        ImGui::TextUnformatted(
            _( "The selected Mod is no longer loaded.  Choose another Mod explicitly." ) );
    }
    ImGui::BeginDisabled( !selected_loaded );
    if( ImGui::Button( ( std::string( _( "Run Lua" ) ) + "###lua_run_btn" ).c_str() ) ) {
        push_history( source );
        host.request_lua( selected_mod, source );
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled( result.empty() );
    if( ImGui::Button( ( std::string( _( "Copy Output" ) ) + "###lua_copy_out" ).c_str() ) ) {
        ImGui::SetClipboardText( result.c_str() );
    }
    ImGui::EndDisabled();

    if( !result.empty() ) {
        ImGui::Separator();
        ImGui::PushStyleColor( ImGuiCol_Text,
                               result_ok ? ImVec4( 0.88f, 0.94f, 0.88f, 1.0f )
                               : ImVec4( 1.0f, 0.45f, 0.45f, 1.0f ) );
        cataimgui::PushMonoFont();
        ImGui::InputTextMultiline( "###lua_output", &result,
                                   ImVec2( -1.0f, 150.0f ),
                                   ImGuiInputTextFlags_ReadOnly );
        ImGui::PopFont();
        ImGui::PopStyleColor();
    }

    ImGui::Separator();
    draw_runtime_health_section();
}

} // namespace debug_menu
