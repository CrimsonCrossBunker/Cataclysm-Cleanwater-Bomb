#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/systems/calendar.h"
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_loader.h"

namespace debug_menu
{

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
namespace
{

std::string format_hook_key( const cata::lua_platform::HookKey &key )
{
    if( const auto *s = std::get_if<std::string>( &key ) ) {
        return "\"" + *s + "\"";
    }
    if( const auto *i = std::get_if<std::int64_t>( &key ) ) {
        return std::to_string( *i );
    }
    return "?";
}

std::string format_hook_value( const cata::lua_platform::HookValue &value, const int depth )
{
    using namespace cata::lua_platform;
    return std::visit( [depth]( const auto & v ) -> std::string {
        using T = std::decay_t<decltype( v )>;
        if constexpr( std::is_same_v<T, std::monostate> )
        {
            return "nil";
        } else if constexpr( std::is_same_v<T, bool> )
        {
            return v ? "true" : "false";
        } else if constexpr( std::is_same_v<T, std::int64_t> )
        {
            return std::to_string( v );
        } else if constexpr( std::is_same_v<T, double> )
        {
            std::ostringstream os;
            os << v;
            return os.str();
        } else if constexpr( std::is_same_v<T, std::string> )
        {
            return "\"" + v + "\"";
        } else if constexpr( std::is_same_v<T, script_null_value> )
        {
            return "null";
        } else if constexpr( std::is_same_v<T, script_game_id> )
        {
            return v.kind() + ":" + v.value();
        } else if constexpr( std::is_same_v<T, std::shared_ptr<const HookTable>> )
        {
            if( !v || v->entries.empty() ) {
                return "{}";
            }
            if( depth >= 2 ) {
                return "<table>";
            }
            std::string out = "{";
            const std::size_t shown = std::min<std::size_t>( v->entries.size(), 16 );
            for( std::size_t i = 0; i < shown; ++i ) {
                if( i != 0 ) {
                    out += ", ";
                }
                out += format_hook_key( v->entries[i].first ) + "=" +
                       format_hook_value( v->entries[i].second, depth + 1 );
            }
            if( v->entries.size() > shown ) {
                out += ", ...";
            }
            return out + "}";
        } else
        {
            return "<value>";
        }
    }, value );
}

void draw_hook_detail_panel( debug_console &host, const cata::lua_platform::ResolvedHook &hook )
{
    ImGui::SeparatorText( _( "Hook Details" ) );
    if( ImGui::SmallButton(
            ( std::string( _( "Filter in Trace" ) ) + "###hook_filter_trace" ).c_str() ) ) {
        host.show_hook_in_trace( hook.id );
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "slot=%zu", hook.slot_id );

    kv_panel( "hook_meta", [&]() {
        kv_row( _( "Hook ID" ), hook.id );
        const std::string_view kind_sv = cata::lua_platform::HookRegistry::hook_kind_name( hook.kind );
        kv_row( _( "Kind" ), std::string( kind_sv ) );
        kv_row( _( "owner_mod_id" ), hook.owner_mod_id.empty() ? "-" : hook.owner_mod_id );
        kv_row( _( "when_owner_mod_id" ),
                hook.when_owner_mod_id.empty() ? "-" : hook.when_owner_mod_id );
        kv_row( _( "run_owner_mod_id" ),
                hook.run_owner_mod_id.empty() ? "-" : hook.run_owner_mod_id );
    } );

    if( !hook.sibling_conflicts.empty() ) {
        ImGui::SeparatorText( _( "Sibling Conflicts" ) );
        for( const auto &c : hook.sibling_conflicts ) {
            ImGui::TextColored( ImVec4( 1.0f, 0.8f, 0.35f, 1.0f ),
                                "%s vs %s -> %s",
                                c.mod_a.c_str(), c.mod_b.c_str(), c.winner_mod_id.c_str() );
        }
    }

    ImGui::SeparatorText( _( "Provider Chain" ) );
    if( hook.provider_chain.empty() ) {
        ImGui::TextDisabled( "%s", _( "(empty)" ) );
    } else if( ImGui::BeginTable( "hook_provider_chain", 4,
                                  ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                                  ImGuiTableFlags_SizingStretchProp ) ) {
        ImGui::TableSetupColumn( _( "Step" ), ImGuiTableColumnFlags_WidthFixed, 90.0f );
        ImGui::TableSetupColumn( _( "Mod" ), ImGuiTableColumnFlags_WidthStretch );
        ImGui::TableSetupColumn( "when", ImGuiTableColumnFlags_WidthFixed, 52.0f );
        ImGui::TableSetupColumn( "run", ImGuiTableColumnFlags_WidthFixed, 52.0f );
        ImGui::TableHeadersRow();
        for( const auto &step : hook.provider_chain ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( step.kind.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( step.mod_id.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( step.has_when ? "yes" : "-" );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( step.has_run ? "yes" : "-" );
        }
        ImGui::EndTable();
    }

    ImGui::SeparatorText( _( "Wrappers" ) );
    if( hook.wrappers.empty() ) {
        ImGui::TextDisabled( "%s", _( "(none)" ) );
    } else {
        for( std::size_t i = 0; i < hook.wrappers.size(); ++i ) {
            ImGui::BulletText( "#%zu %s", i + 1, hook.wrappers[i].provider_mod_id.c_str() );
        }
    }

    ImGui::SeparatorText( _( "Listeners" ) );
    if( hook.listeners.empty() ) {
        ImGui::TextDisabled( "%s", _( "(none)" ) );
    } else {
        for( std::size_t i = 0; i < hook.listeners.size(); ++i ) {
            ImGui::BulletText( "#%zu %s", i + 1, hook.listeners[i].provider_mod_id.c_str() );
        }
    }

    ImGui::SeparatorText( _( "Params" ) );
    if( hook.params.empty() ) {
        ImGui::TextDisabled( "%s", _( "(none)" ) );
    } else {
        kv_panel( "hook_params", [&]() {
            for( const auto &[k, v] : hook.params ) {
                kv_row( k.c_str(), format_hook_value( v, 0 ) );
            }
        } );
    }
}

} // namespace
#endif // CATA_ENABLE_LUA_PLATFORM

const char *tab_hooks_view::label() const
{
    return translate_marker( "Hooks" );
}

void tab_hooks_view::load_state( const JsonObject &nested )
{
    nested.read( "filter", hook_filter );
    nested.read( "type_filter", hook_type_filter );
    nested.read( "selected_id", hook_selected_id );
    nested.read( "eval_mod", eval_mod );
    nested.read( "eval_expr", eval_expr );
    nested.read( "eval_auto", eval_auto );
}

void tab_hooks_view::save_state( JsonOut &jo ) const
{
    jo.member( "filter", hook_filter );
    jo.member( "type_filter", hook_type_filter );
    jo.member( "selected_id", hook_selected_id );
    jo.member( "eval_mod", eval_mod );
    jo.member( "eval_expr", eval_expr );
    jo.member( "eval_auto", eval_auto );
}

void tab_hooks_view::draw_body( debug_console &host )
{
    draw_eval_panel( host );
    draw_hook_browser( host );
}

void tab_hooks_view::draw_eval_panel( debug_console &host )
{
    if( std::optional<debug_console::eval_result_view> rv = host.consume_eval_result() ) {
        eval_result = std::move( rv->result );
        eval_ok = rv->ok;
    }

    ImGui::SeparatorText( _( "Eval" ) );

    const std::vector<std::string> mods = cata::lua_platform::loaded_mod_ids();
    if( eval_mod.empty() && !mods.empty() ) {
        eval_mod = mods.front();
    }
    const bool mod_loaded = !mods.empty() &&
                            std::find( mods.begin(), mods.end(), eval_mod ) != mods.end();
    ImGui::SetNextItemWidth( 180.0f );
    const std::string preview = eval_mod.empty() ? std::string( _( "(no mods)" ) ) : eval_mod;
    if( ImGui::BeginCombo( "###hooks_eval_mod", preview.c_str() ) ) {
        for( const std::string &mod : mods ) {
            if( ImGui::Selectable( mod.c_str(), mod == eval_mod ) ) {
                eval_mod = mod;
            }
        }
        ImGui::EndCombo();
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", _( "Target Mod lua_State for Eval expressions" ) );
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( -210.0f );
    const bool entered = ImGui::InputTextWithHint(
                             "###eval_expr",
                             _( "Lua expression, e.g. 1 + 2" ),
                             &eval_expr,
                             ImGuiInputTextFlags_EnterReturnsTrue );
    ImGui::SameLine();
    ImGui::BeginDisabled( !mod_loaded );
    const bool clicked = ImGui::Button( ( std::string( _( "Eval" ) ) + "###hooks_eval" ).c_str() );
    ImGui::EndDisabled();
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", _( "Evaluate Lua expression in the selected Mod state" ) );
    }
    ImGui::SameLine();
    ImGui::Checkbox( ( std::string( _( "auto/turn" ) ) + "###hooks_eval_auto" ).c_str(),
                     &eval_auto );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", _( "Re-evaluate the expression every game turn" ) );
    }

    const int now_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool auto_fire = eval_auto && mod_loaded && !eval_expr.empty() &&
                           now_turn != eval_last_turn;
    if( mod_loaded && ( entered || clicked || auto_fire ) && !eval_expr.empty() ) {
        host.request_eval( eval_mod, eval_expr );
        eval_last_turn = now_turn;
    }
    if( !eval_result.empty() ) {
        const ImVec4 col = eval_ok ? ImVec4( 0.6f, 0.9f, 0.6f, 1.0f )
                           : ImVec4( 1.0f, 0.5f, 0.5f, 1.0f );
        const char *prefix = eval_ok ? "= " : "Error: ";
        ImGui::TextColored( col, "%s%s", prefix, eval_result.c_str() );
    }
}

void tab_hooks_view::draw_hook_browser( debug_console &host )
{
    ImGui::SeparatorText( _( "Hooks" ) );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const std::shared_ptr<cata::lua_platform::HookRegistry> registry =
        cata::lua_platform::active_hook_registry();
    if( !registry || !registry->is_frozen() || registry->resolved_hooks().empty() ) {
        ImGui::TextDisabled( "%s", _(
                                 "No active Lua hooks registered; load a world or use the Lua tab." ) );
        return;
    }
    ImGui::SetNextItemWidth( 260.0f );
    ImGui::InputTextWithHint( "###hook_filter", _( "Filter hook ID or mod..." ), &hook_filter );
    const auto &hooks = registry->resolved_hooks();
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", string_format( _( "%zu registered" ), hooks.size() ).c_str() );

    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float avail_h = ImGui::GetContentRegionAvail().y;
    const float left_w = std::max( 280.0f, avail_w * 0.52f );
    const cata::lua_platform::ResolvedHook *selected = nullptr;

    ImGui::BeginChild( "###hook_list_pane", ImVec2( left_w, avail_h ), false );
    if( ImGui::BeginTable( "hook_browser", 4,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                           ImVec2( 0.0f, 0.0f ) ) ) {
        ImGui::TableSetupColumn( _( "Hook ID" ), ImGuiTableColumnFlags_WidthStretch, 2.8f );
        ImGui::TableSetupColumn( _( "Kind" ), ImGuiTableColumnFlags_WidthFixed, 56.0f );
        ImGui::TableSetupColumn( _( "Winner" ), ImGuiTableColumnFlags_WidthStretch, 1.3f );
        ImGui::TableSetupColumn( _( "!" ), ImGuiTableColumnFlags_WidthFixed, 28.0f );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        for( const cata::lua_platform::ResolvedHook &hook : hooks ) {
            const std::string &winner = !hook.run_owner_mod_id.empty()
                                        ? hook.run_owner_mod_id : hook.owner_mod_id;
            if( !hook_filter.empty() &&
                hook.id.find( hook_filter ) == std::string::npos &&
                winner.find( hook_filter ) == std::string::npos &&
                hook.owner_mod_id.find( hook_filter ) == std::string::npos ) {
                continue;
            }
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const bool is_sel = hook_selected_id == hook.id;
            if( ImGui::Selectable( hook.id.c_str(), is_sel,
                                   ImGuiSelectableFlags_SpanAllColumns ) ) {
                hook_selected_id = hook.id;
            }
            if( hook_selected_id == hook.id ) {
                selected = &hook;
            }
            ImGui::TableNextColumn();
            const std::string_view kind_sv =
                cata::lua_platform::HookRegistry::hook_kind_name( hook.kind );
            ImGui::TextUnformatted( kind_sv.data(), kind_sv.data() + kind_sv.size() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( winner.c_str() );
            ImGui::TableNextColumn();
            if( !hook.sibling_conflicts.empty() ) {
                ImGui::TextColored( ImVec4( 1.0f, 0.8f, 0.35f, 1.0f ), "%zu",
                                    hook.sibling_conflicts.size() );
            }
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild( "###hook_detail_pane", ImVec2( 0.0f, avail_h ), true );
    if( selected != nullptr ) {
        draw_hook_detail_panel( host, *selected );
    } else {
        ImGui::TextDisabled( "%s",
                             _( "Select a hook to inspect ownership, chain, wrappers, listeners, conflicts, and params." ) );
    }
    ImGui::EndChild();
#else
    ImGui::TextDisabled( "%s", _( "Lua Platform is disabled in this build." ) );
#endif
}

} // namespace debug_menu
