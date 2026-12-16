#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/character/character_id.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/point.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

using var_row = const std::pair<const std::string, diag_value> *;
using var_value_provider = std::function<std::string( const std::string & )>;

struct var_table_writer {
    std::function<void( const std::string &, const diag_value & )> write;
    std::function<void( const std::string & )> erase;
};

struct var_table_actions {
    bool editpopup = false;
    std::string to_erase;
    bool do_erase = false;
};

// Empty diag_value on parse failure, so callers can reject bad input.
diag_value parse_var_value( const std::string &value, dv_types type )
{
    switch( type ) {
        case dv_types::DOUBLE: {
            // Classic locale plus a whole-string check rejects a partial parse
            // ("1,2,3") instead of keeping just the leading number.
            std::istringstream is( value );
            is.imbue( std::locale::classic() );
            double d = 0.0;
            if( ( is >> d ) && ( is >> std::ws ).eof() ) {
                return diag_value{ d };
            }
            break;
        }
        case dv_types::STRING:
            return diag_value{ value };
        case dv_types::TRIPOINT: {
            // operator>>( tripoint ) leaves failbit unset on bad delimiters, so
            // read the punctuation explicitly and require the whole string.
            std::istringstream is( value );
            is.imbue( std::locale::classic() );
            tripoint result;
            char lp = 0;
            char c1 = 0;
            char c2 = 0;
            char rp = 0;
            if( ( is >> lp >> result.x >> c1 >> result.y >> c2 >> result.z >> rp ) &&
                lp == '(' && c1 == ',' && c2 == ',' && rp == ')' &&
                ( is >> std::ws ).eof() ) {
                return diag_value{ tripoint_abs_ms{ result } };
            }
            break;
        }
        case dv_types::last:
            break;
    }
    return {};
}

constexpr std::array<const char *, static_cast<size_t>( dv_types::last )> var_type_names{ {
        "double", "string", "tripoint",
    }
};

void draw_edit_val( std::string &val, dv_types &type )
{
    ImGui::SetNextItemWidth( 100.0f );
    if( ImGui::BeginCombo( "##var_type", var_type_names[static_cast<size_t>( type )] ) ) {
        for( size_t i = 0; i < var_type_names.size(); i++ ) {
            if( ImGui::Selectable( var_type_names[i], static_cast<size_t>( type ) == i ) ) {
                type = static_cast<dv_types>( i );
            }
        }
        ImGui::EndCombo();
    }
    std::string hint;
    switch( type ) {
        case dv_types::DOUBLE:
            hint = "value (number)";
            break;
        case dv_types::STRING:
            hint = "value (text)";
            break;
        case dv_types::TRIPOINT:
            hint = "(x,y,z)";
            break;
        case dv_types::last:
            break;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 200.0f );
    ImGui::InputTextWithHint( "##var_edit_value", hint.c_str(), &val );
}

void draw_var_add_bar( const char *table_id, const var_table_writer &writer,
                       var_browser_state &state )
{
    ImGui::PushID( table_id );
    ImGui::SetNextItemWidth( 160.0f );
    ImGui::InputTextWithHint( "##new_var_key", "new key", &state.new_key );
    ImGui::SameLine();
    draw_edit_val( state.new_val, state.new_var_type );
    ImGui::SameLine();
    ImGui::BeginDisabled( state.new_key.empty() );
    if( ImGui::SmallButton( "Add##var" ) ) {
        diag_value parsed = parse_var_value( state.new_val, state.new_var_type );
        if( !parsed.is_empty() ) {
            writer.write( state.new_key, parsed );
            state.new_key.clear();
            state.new_val.clear();
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Create variable from key + value" );
    }
    ImGui::EndDisabled();
    ImGui::PopID();
}

int compare_var_column( var_row a, var_row b, int col_idx )
{
    auto rank = []( const diag_value & v ) {
        return v.is_dbl() ? 0 : v.is_str() ? 1
               : v.is_tripoint() ? 2 : v.is_array() ? 3 : 4;
    };
    switch( col_idx ) {
        case 0:
            return a->first.compare( b->first );
        case 1:
            return rank( a->second ) - rank( b->second );
        case 2:
            return a->second.to_string( true ).compare( b->second.to_string( true ) );
        default:
            return 0;
    }
}

void sort_var_rows( std::vector<var_row> &rows )
{
    ImGuiTableSortSpecs *sort_specs = ImGui::TableGetSortSpecs();
    if( sort_specs == nullptr || sort_specs->SpecsCount <= 0 ) {
        return;
    }
    std::sort( rows.begin(), rows.end(), [&]( var_row a, var_row b ) {
        for( int i = 0; i < sort_specs->SpecsCount; i++ ) {
            const ImGuiTableColumnSortSpecs &s = sort_specs->Specs[i];
            const int cmp = compare_var_column( a, b, s.ColumnIndex );
            if( cmp != 0 ) {
                return s.SortDirection == ImGuiSortDirection_Ascending ? cmp < 0 : cmp > 0;
            }
        }
        return a->first.compare( b->first ) < 0;
    } );
}

void draw_var_row_context_menu( const char *table_id, const std::string &key,
                                const diag_value &val, const var_table_writer &writer,
                                var_browser_state &state, var_table_actions &actions )
{
    if( !ImGui::BeginPopupContextItem( "var_ctx" ) ) {
        return;
    }
    if( ImGui::MenuItem( "Copy key" ) ) {
        ImGui::SetClipboardText( key.c_str() );
    }
    if( ImGui::MenuItem( "Copy value" ) ) {
        ImGui::SetClipboardText( val.to_string( true ).c_str() );
    }
    if( ImGui::MenuItem( "Copy key=value" ) ) {
        ImGui::SetClipboardText( ( key + "=" + val.to_string( true ) ).c_str() );
    }
    if( writer.write && ImGui::MenuItem( "Edit value" ) ) {
        state.edit_table = table_id;
        state.edit_key = key;
        state.edit_buf = val.to_string( true );
        state.edit_type = val.is_dbl() ? dv_types::DOUBLE
                          : val.is_tripoint() ? dv_types::TRIPOINT
                          : dv_types::STRING;
        // OpenPopup must run from this function's ID stack,
        // not the context menu popup's, or BeginPopupModal
        // never matches it.
        actions.editpopup = true;
    }
    if( writer.erase ) {
        ImGui::Separator();
        if( ImGui::MenuItem( "Delete" ) ) {
            // Defer erase: key and val alias the map node that
            // erase would free while this row still renders.
            actions.to_erase = key;
            actions.do_erase = true;
        }
    }
    ImGui::EndPopup();
}

void draw_var_row( const char *table_id, int row_id, const std::string &key,
                   const diag_value &val, const std::string &scope_prefix,
                   const var_value_provider &value_provider,
                   const var_table_writer &writer, var_browser_state &state,
                   var_table_actions &actions )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID( row_id );
    if( ImGui::Selectable( key.c_str(), false,
                           ImGuiSelectableFlags_SpanAllColumns |
                           ImGuiSelectableFlags_AllowOverlap ) ) {
        ImGui::SetClipboardText( ( key + "=" + val.to_string( true ) ).c_str() );
    }
    draw_var_row_context_menu( table_id, key, val, writer, state, actions );
    ImGui::PopID();

    ImGui::TableNextColumn();
    const char *type_str = val.is_dbl() ? "dbl" :
                           val.is_str() ? "str" :
                           val.is_array() ? "arr" :
                           val.is_tripoint() ? "pos" : "?";
    ImGui::TextUnformatted( type_str );

    ImGui::TableNextColumn();
    ImGui::TextUnformatted( val.to_string( true ).c_str() );

    ImGui::TableNextColumn();
    if( val.is_dbl() ) {
        ImGui::TextUnformatted(
            to_string( time_duration::from_turns( val.dbl() ) ).c_str() );
    }

    ImGui::TableNextColumn();
    if( val.is_dbl() ) {
        ImGui::TextUnformatted(
            to_string( calendar::turn_zero +
                       time_duration::from_turns( val.dbl() ) ).c_str() );
    }

    if( !value_provider ) {
        return;
    }
    ImGui::TableNextColumn();
    ImGui::PushID( row_id );
    const bool var_mon_clicked = ImGui::SmallButton( "+M" );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Monitor this variable (Trace > Monitors)" );
    }
    if( var_mon_clicked ) {
        std::string key_copy = key;
        auto provider_copy = value_provider;
        auto snap = [provider_copy, key_copy]() {
            return provider_copy( key_copy );
        };
        std::string label = scope_prefix + ":" + key_copy;
        debug_capture::instance().add_monitor(
            label, std::move( snap ), monitor_mode::on_change );
        debug_capture::instance().push_debug_log(
            debugmode::DF_MONITOR, "added monitor " + label );
    }
    ImGui::PopID();
}

void draw_var_edit_popup( const char *table_id, const var_table_writer &writer,
                          var_browser_state &state, bool editpopup )
{
    if( !writer.write || state.edit_table != table_id ) {
        return;
    }
    if( editpopup ) {
        ImGui::OpenPopup( "var_edit_popup" );
    }
    ImGui::SetNextWindowSize( ImVec2( 360.0f, 0.0f ) );
    if( !ImGui::BeginPopupModal( "var_edit_popup", nullptr,
                                 ImGuiWindowFlags_AlwaysAutoResize ) ) {
        return;
    }
    ImGui::TextDisabled( "%s", state.edit_key.c_str() );
    draw_edit_val( state.edit_buf, state.edit_type );
    if( ImGui::Button( "Save##var_edit" ) ) {
        diag_value parsed = parse_var_value( state.edit_buf, state.edit_type );
        if( !parsed.is_empty() ) {
            writer.write( state.edit_key, parsed );
            state.edit_table.clear();
            state.edit_key.clear();
            state.edit_buf.clear();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if( ImGui::Button( "Cancel##var_edit" ) ) {
        state.edit_table.clear();
        state.edit_key.clear();
        state.edit_buf.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

std::vector<colspec<var_row>> build_var_table_specs( bool can_monitor )
{
    std::vector<colspec<var_row>> specs = {
        { "Key", colw::stretch, {}, 0.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_DefaultSort },
        {
            "Type", colw::fit, []( const var_row & r )
            {
                const diag_value &v = r->second;
                return std::string( v.is_dbl() ? "dbl" : v.is_str() ? "str" :
                                    v.is_array() ? "arr" : v.is_tripoint() ? "pos" : "?" );
            }
        },
        { "Value", colw::fit, []( const var_row & r ) { return r->second.to_string( true ); }, 0.0f, 1.0f, 0.25f },
        {
            "As Duration", colw::fit, []( const var_row & r )
            {
                return r->second.is_dbl() ? to_string( time_duration::from_turns( r->second.dbl() ) ) :
                       std::string();
            }, 0.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_NoSort
        },
        {
            "As Timepoint", colw::fit, []( const var_row & r )
            {
                return r->second.is_dbl() ? to_string( calendar::turn_zero + time_duration::from_turns(
                        r->second.dbl() ) ) : std::string();
            }, 0.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_NoSort
        },
    };
    if( can_monitor ) {
        specs.push_back( { "Mon", colw::widget, {}, 40.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_NoSort } );
    }
    return specs;
}

// Reusable var-key/value table. table_id discriminates the trailing
// var_edit_popup so multiple var_tables in one frame don't fight over a
// single popup.
void draw_var_table( const char *table_id, const global_variables::impl_t &vars,
                     float height, const std::string &scope_prefix,
                     const var_value_provider &value_provider,
                     const var_table_writer &writer, var_browser_state &state )
{
    const bool can_monitor = static_cast<bool>( value_provider );
    // Drawn before the empty-list check so a var can be added to an empty
    // scope. PushID keeps widget IDs distinct between tables in one frame.
    if( writer.write ) {
        draw_var_add_bar( table_id, writer, state );
    }
    if( vars.empty() ) {
        ImGui::TextUnformatted( "No variables." );
        return;
    }

    std::vector<var_row> rows;
    rows.reserve( vars.size() );
    for( const auto &kv : vars ) {
        if( state.filter.empty() || kv.first.find( state.filter ) != std::string::npos ) {
            rows.push_back( &kv );
        }
    }

    var_table_actions actions;
    const int n_cols = can_monitor ? 6 : 5;
    if( ImGui::BeginTable( table_id, n_cols,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                           ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_Sortable,
                           ImVec2( 0.0f, fit_table_height( static_cast<int>( rows.size() ), height ) ) ) ) {
        const std::vector<colspec<var_row>> specs = build_var_table_specs( can_monitor );
        const uint64_t key = lk_mix( lk_str( lk_mix( 0u, rows.size() ), state.filter ),
                                     can_monitor ? 1u : 0u );
        setup_columns<var_row>( table_id, key, specs, rows, true );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        sort_var_rows( rows );
        grow_columns<var_row>( table_id, specs, rows, 0, static_cast<int>( rows.size() ), true );
        int row_id = 0;
        for( const auto *row : rows ) {
            draw_var_row( table_id, row_id++, row->first, row->second, scope_prefix,
                          value_provider, writer, state, actions );
        }
        ImGui::EndTable();
    }
    if( actions.do_erase ) {
        writer.erase( actions.to_erase );
    }
    draw_var_edit_popup( table_id, writer, state, actions.editpopup );
}

void draw_npc_var_trees( var_browser_state &var_browser )
{
    int npc_idx = 0;
    for( npc &guy : g->all_npcs() ) {
        const std::string nm = guy.get_name();
        const int nvars = static_cast<int>( guy.get_values().size() );
        const character_id npc_cid = guy.getID();
        std::string label = string_format( "%s (%d vars)##npc%d", nm, nvars, npc_idx );
        if( ImGui::TreeNode( label.c_str() ) ) {
            auto npc_provider = [npc_cid]( const std::string & k ) -> std::string {
                npc *p = g->find_npc( npc_cid );
                if( !p )
                {
                    return "<gone>";
                }
                const global_variables::impl_t &m = p->get_values();
                auto it = m.find( k );
                return it == m.end() ? std::string( "<gone>" )
                       : it->second.to_string( true );
            };
            var_table_writer npc_writer{
                [npc_cid]( const std::string & k, const diag_value & v )
                {
                    if( npc *p = g->find_npc( npc_cid ) ) {
                        p->set_value( k, v );
                    }
                },
                [npc_cid]( const std::string & k )
                {
                    if( npc *p = g->find_npc( npc_cid ) ) {
                        p->remove_value( k );
                    }
                }
            };
            draw_var_table( string_format( "npc_vars_%d", npc_idx ).c_str(),
                            guy.get_values(), 120.0f,
                            string_format( "npc#%d", npc_cid.get_value() ),
                            npc_provider, npc_writer, var_browser );
            ImGui::TreePop();
        }
        npc_idx++;
    }
}

void draw_monster_var_trees( var_browser_state &var_browser )
{
    int mon_idx = 0;
    for( monster &mon : g->all_monsters() ) {
        if( mon.get_values().empty() ) {
            continue;
        }
        const std::string nm = mon.get_name();
        const int nvars = static_cast<int>( mon.get_values().size() );
        std::string label = string_format( "%s (%d vars)##mon%d", nm, nvars, mon_idx );
        if( ImGui::TreeNode( label.c_str() ) ) {
            draw_var_table( string_format( "mon_vars_%d", mon_idx ).c_str(),
                            mon.get_values(), 120.0f,
                            std::string(), {}, {}, var_browser );
            ImGui::TreePop();
        }
        mon_idx++;
    }
}

} // namespace

void tab_data_view::draw_var_browser( debug_console &/*host*/ )
{
    if( !ImGui::CollapsingHeader( "Variables" ) ) {
        return;
    }

    ImGui::SetNextItemWidth( 200 );
    ImGui::InputText( "Filter##vars", &var_browser.filter );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Copy all##vars" ) ) {
        std::string clipboard;
        for( const auto &[key, val] : get_globals().get_global_values() ) {
            clipboard += key + ";" + val.to_string( true ) + "\n";
        }
        ImGui::SetClipboardText( clipboard.c_str() );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Copy all global variables to clipboard" );
    }

    auto global_provider = []( const std::string & k ) -> std::string {
        const global_variables::impl_t &m = get_globals().get_global_values();
        const auto it = m.find( k );
        return it == m.end() ? std::string( "<gone>" ) : it->second.to_string( true );
    };
    auto avatar_provider = []( const std::string & k ) -> std::string {
        const global_variables::impl_t &m = get_avatar().get_values();
        const auto it = m.find( k );
        return it == m.end() ? std::string( "<gone>" ) : it->second.to_string( true );
    };
    var_table_writer global_writer{
        []( const std::string & k, const diag_value & v )
        {
            get_globals().set_global_value( k, v );
        },
        []( const std::string & k )
        {
            get_globals().remove_global_value( k );
        }
    };
    var_table_writer avatar_writer{
        []( const std::string & k, const diag_value & v )
        {
            get_avatar().set_value( k, v );
        },
        []( const std::string & k )
        {
            get_avatar().remove_value( k );
        }
    };

    if( ImGui::TreeNodeEx( "Global", ImGuiTreeNodeFlags_DefaultOpen ) ) {
        draw_var_table( "global_vars", get_globals().get_global_values(),
                        150.0f, "global", global_provider, global_writer, var_browser );
        ImGui::TreePop();
    }

    avatar &player_character = get_avatar();
    const std::string av_label = string_format( "Avatar (%s)", player_character.get_name() );
    if( ImGui::TreeNode( av_label.c_str() ) ) {
        draw_var_table( "avatar_vars", player_character.get_values(),
                        120.0f, "avatar", avatar_provider, avatar_writer, var_browser );
        ImGui::TreePop();
    }

    draw_npc_var_trees( var_browser );
    draw_monster_var_trees( var_browser );
}

} // namespace debug_menu
