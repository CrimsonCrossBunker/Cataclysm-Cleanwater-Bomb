#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/field.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/json.h"
#include "domains/systems/output_text.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_loader.h"

namespace debug_menu
{

namespace
{

struct tile_snapshot {
    tripoint_bub_ms target;
    bool inbounds = false;
    std::string ter_id_str;
    std::string furn_id_str;
    int move_cost = 0;
    int light_at = 0;
    std::string trap_str;
    std::string creature_name;
    std::vector<std::string> ter_flags;
    std::vector<std::string> furn_flags;
    std::vector<std::pair<std::string, int>> field_rows;
    int item_count = 0;
    std::vector<std::pair<std::string, int>> item_summary;
};

tripoint_bub_ms resolve_tile_target( const std::string &coord_input,
                                     const tripoint_bub_ms &fallback, bool &parse_error )
{
    parse_error = false;
    if( coord_input.empty() ) {
        return fallback;
    }
    // Parse "x,y,z" comma-separated triplet. Tolerate spaces around commas.
    std::string_view sv( coord_input );
    std::array<int, 3> parts = { 0, 0, 0 };
    int parsed = 0;
    size_t pos = 0;
    for( int field = 0; field < 3 && pos <= sv.size(); field++ ) {
        const size_t comma = sv.find( ',', pos );
        const size_t end = comma == std::string_view::npos ? sv.size() : comma;
        std::string_view chunk = sv.substr( pos, end - pos );
        while( !chunk.empty() && chunk.front() == ' ' ) {
            chunk.remove_prefix( 1 );
        }
        while( !chunk.empty() && chunk.back() == ' ' ) {
            chunk.remove_suffix( 1 );
        }
        ret_val<int> v = try_parse_integer<int>( chunk, false );
        if( !v.success() ) {
            break;
        }
        parts[field] = v.value();
        parsed++;
        if( comma == std::string_view::npos ) {
            break;
        }
        pos = comma + 1;
    }
    if( parsed == 3 ) {
        return tripoint_bub_ms( parts[0], parts[1], parts[2] );
    }
    parse_error = true;
    return fallback;
}

tile_snapshot capture_tile_snapshot( map &here, const tripoint_bub_ms &target )
{
    tile_snapshot snap;
    snap.target = target;
    const ter_id &ter = here.ter( target );
    const furn_id &furn = here.furn( target );
    const trap &tr = here.tr_at( target );
    const field &fld = here.field_at( target );
    map_stack tile_items = here.i_at( target );
    Creature *creature_here = get_creature_tracker().creature_at( target );

    snap.inbounds = here.inbounds( target );
    snap.ter_id_str = ter.id().str();
    snap.furn_id_str = furn.id().str();
    snap.move_cost = here.move_cost( target );
    snap.light_at = static_cast<int>( here.light_at( target ) );
    if( tr.id != trap_str_id::NULL_ID() ) {
        snap.trap_str = tr.id.str();
    }
    if( creature_here ) {
        snap.creature_name = creature_here->get_name();
    }
    snap.item_count = static_cast<int>( tile_items.size() );
    // Per-item summary (name x count) -- small, no clipper needed.
    for( const item &it : tile_items ) {
        const std::string nm = remove_color_tags( it.tname() );
        auto it_entry = std::find_if( snap.item_summary.begin(), snap.item_summary.end(),
                                      [&]( const auto & p ) {
            return p.first == nm;
        } );
        if( it_entry != snap.item_summary.end() ) {
            it_entry->second++;
        } else {
            snap.item_summary.emplace_back( nm, 1 );
        }
    }
    for( const std::string &f : ter->get_flags() ) {
        snap.ter_flags.push_back( f );
    }
    if( furn ) {
        for( const std::string &f : furn->get_flags() ) {
            snap.furn_flags.push_back( f );
        }
    }
    for( const auto &fe : fld ) {
        snap.field_rows.emplace_back( fe.second.get_field_type().id().str(),
                                      fe.second.get_field_intensity() );
    }
    return snap;
}

std::string join_tile_strings( const std::vector<std::string> &v, const char *sep )
{
    std::string out;
    for( size_t i = 0; i < v.size(); i++ ) {
        if( i ) {
            out += sep;
        }
        out += v[i];
    }
    return out;
}

std::string format_tile_json_array( const std::vector<std::string> &v )
{
    std::string s = "[";
    for( size_t i = 0; i < v.size(); i++ ) {
        if( i ) {
            s += ",";
        }
        s += "\"" + capture_json_escape( v[i] ) + "\"";
    }
    s += "]";
    return s;
}

std::string format_tile_markdown( const tile_snapshot &snap )
{
    std::string md = "# Tile " + snap.target.to_string() + "\n\n";
    md += string_format( "- In bounds: %s\n", snap.inbounds ? "yes" : "no" );
    md += "- Terrain: `" + snap.ter_id_str + "`\n";
    if( !snap.ter_flags.empty() ) {
        md += "  - Flags: " + join_tile_strings( snap.ter_flags, ", " ) + "\n";
    }
    md += "- Furniture: `" + snap.furn_id_str + "`\n";
    if( !snap.furn_flags.empty() ) {
        md += "  - Flags: " + join_tile_strings( snap.furn_flags, ", " ) + "\n";
    }
    md += string_format( "- Move cost: %d\n", snap.move_cost );
    md += string_format( "- Light: %d\n", snap.light_at );
    md += string_format( "- Trap: %s\n", snap.trap_str.empty() ? "none" : snap.trap_str.c_str() );
    md += "- Fields:";
    if( snap.field_rows.empty() ) {
        md += " none\n";
    } else {
        md += "\n";
        for( const auto &fp : snap.field_rows ) {
            md += string_format( "  - %s (intensity %d)\n", fp.first, fp.second );
        }
    }
    md += string_format( "- Creature: %s\n",
                         snap.creature_name.empty() ? std::string( "none" ) : snap.creature_name );
    md += string_format( "- Items: %d\n", snap.item_count );
    for( const auto &is : snap.item_summary ) {
        md += string_format( "  - %d x %s\n", is.second, is.first );
    }
    return md;
}

std::string format_tile_json( const tile_snapshot &snap )
{
    std::string js = "{";
    js += string_format( R"("pos":"%s","inbounds":%s)",
                         snap.target.to_string(), snap.inbounds ? "true" : "false" );
    js += string_format( R"(,"ter":"%s","furn":"%s","move_cost":%d,"light":%d)",
                         capture_json_escape( snap.ter_id_str ),
                         capture_json_escape( snap.furn_id_str ),
                         snap.move_cost, snap.light_at );
    js += string_format( R"(,"trap":"%s")", capture_json_escape( snap.trap_str ) );
    js += string_format( R"(,"creature":"%s")", capture_json_escape( snap.creature_name ) );
    js += ",\"ter_flags\":" + format_tile_json_array( snap.ter_flags );
    js += ",\"furn_flags\":" + format_tile_json_array( snap.furn_flags );
    js += ",\"fields\":[";
    for( size_t i = 0; i < snap.field_rows.size(); i++ ) {
        if( i ) {
            js += ",";
        }
        js += string_format( R"({"id":"%s","intensity":%d})",
                             capture_json_escape( snap.field_rows[i].first ),
                             snap.field_rows[i].second );
    }
    js += "],\"items\":[";
    for( size_t i = 0; i < snap.item_summary.size(); i++ ) {
        if( i ) {
            js += ",";
        }
        js += string_format( R"({"name":"%s","count":%d})",
                             capture_json_escape( snap.item_summary[i].first ),
                             snap.item_summary[i].second );
    }
    js += "]}";
    return js;
}

void draw_tile_sections( const tile_snapshot &snap )
{
    framed_section( "tile_basic", "Basics", [&]() {
        label_value( "Position", "%s", snap.target.to_string().c_str() );
        ImGui::SameLine( 0, 20.0f );
        label_value( "Move cost", "%d", snap.move_cost );
        ImGui::SameLine( 0, 20.0f );
        label_value( "Light", "%d", snap.light_at );
        label_value( "Terrain", "%s", snap.ter_id_str.c_str() );
        if( !snap.ter_flags.empty() ) {
            ImGui::TextDisabled( "  flags: %s", join_tile_strings( snap.ter_flags, ", " ).c_str() );
        }
        label_value( "Furniture", "%s", snap.furn_id_str.c_str() );
        if( !snap.furn_flags.empty() ) {
            ImGui::TextDisabled( "  flags: %s", join_tile_strings( snap.furn_flags, ", " ).c_str() );
        }
        label_value( "Trap", "%s", snap.trap_str.empty() ? "none" : snap.trap_str.c_str() );
        label_value( "Creature", "%s",
                     snap.creature_name.empty() ? "none" : snap.creature_name.c_str() );
    } );

    framed_section( "tile_fields", "Fields", [&]() {
        if( snap.field_rows.empty() ) {
            ImGui::TextDisabled( "%s", "(none)" );
            return;
        }
        for( const auto &fp : snap.field_rows ) {
            ImGui::BulletText( "%s  (intensity %d)", fp.first.c_str(), fp.second );
        }
    } );

    framed_section( "tile_items", "Items on tile", [&]() {
        if( snap.item_summary.empty() ) {
            ImGui::TextDisabled( "%s", "(none)" );
            return;
        }
        for( const auto &is : snap.item_summary ) {
            ImGui::BulletText( "%d x %s", is.second, is.first.c_str() );
        }
    } );
}

} // namespace

const char *tab_tiles_view::label() const
{
    return "Tiles";
}

void tab_tiles_view::load_state( const JsonObject &nested )
{
    nested.read( "tile_coord_input", tile_coord_input );
}

void tab_tiles_view::save_state( JsonOut &jo ) const
{
    jo.member( "tile_coord_input", tile_coord_input );
}

void tab_tiles_view::draw_body( debug_console &host )
{
    avatar &you = get_avatar();
    map &here = get_map();

    ImGui::TextUnformatted( "Tile coords (x,y,z -- empty = avatar position)" );
    ImGui::SetNextItemWidth( 200 );
    ImGui::InputText( "##tile_coord", &tile_coord_input );

    bool parse_error = false;
    const tripoint_bub_ms target = resolve_tile_target(
                                       tile_coord_input, you.pos_bub( here ), parse_error );

    if( parse_error ) {
        ImGui::TextColored( ImVec4( 1.0f, 0.4f, 0.4f, 1.0f ),
                            "%s", "Invalid coords: expected x,y,z" );
    }
    ImGui::Text( "Target: %s", target.to_string().c_str() );
    ImGui::SameLine();
    add_monitor_button( "tile_mon_abs", "tile@" + target.to_string(),
                        snap::tile_at_abs( target ) );
    ImGui::SameLine();
    add_monitor_button( "field_mon_abs", "field@" + target.to_string(),
                        snap::field_at_abs( target ) );
    ImGui::SameLine();
    add_monitor_button( "light_mon_abs", "light@" + target.to_string(),
                        snap::light_at_abs( target ) );
    ImGui::Separator();

    const tile_snapshot snap = capture_tile_snapshot( here, target );
    host.export_bar( "tile",
                     [&]() {
        return format_tile_markdown( snap );
    },
                     [&]() {
        return format_tile_json( snap );
    } );
    draw_tile_sections( snap );
}

const char *tab_player_view::label() const
{
    return "Player";
}

void tab_player_view::draw_body( debug_console &host )
{
    avatar &you = get_avatar();

    render_char_stats( you );
    render_char_vitals( you );
    render_char_metabolism( you );

    framed_section( "p_char", "Character", [&]() {
        host.debug_button( debug_menu_index::EDIT_PLAYER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::MUTATE );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SIX_MILLION_DOLLAR_SURVIVOR );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::CHANGE_SPELLS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::LEARN_MA );
    } );

    render_char_skills( you, char_edit );
    render_char_proficiencies( you, char_edit );

    framed_section( "p_recipes", "Recipes / items", [&]() {
        host.debug_button( debug_menu_index::UNLOCK_RECIPES );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::FORGET_ALL_RECIPES );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::FORGET_ALL_ITEMS );
    } );

    framed_section( "p_health", "Health", [&]() {
        host.debug_button( debug_menu_index::DAMAGE_SELF );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::BLEED_SELF );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SET_AUTOMOVE );
    } );

    framed_section( "p_npcs", "NPCs", [&]() {
        host.debug_button( debug_menu_index::CONTROL_NPC );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::IMPORT_FOLLOWER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::EXPORT_FOLLOWER );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::EXPORT_SELF );
    } );
}

const char *tab_lua_view::label() const
{
    return "Lua";
}

void tab_lua_view::draw_body( debug_console &host )
{
    if( auto completed = host.consume_lua_result() ) {
        result = ( completed->ok ? "" : "Error: " ) + completed->result;
    }
    if( !cata::lua_platform::is_enabled() ) {
        ImGui::TextUnformatted( "Lua Platform is not enabled in this build." );
        return;
    }
    const std::vector<std::string> mods = cata::lua_platform::loaded_mod_ids();
    if( mods.empty() ) {
        ImGui::TextUnformatted( "No Lua Mods are loaded in this world." );
        return;
    }
    if( selected_mod.empty() ) {
        selected_mod = mods.front();
    }
    if( ImGui::BeginCombo( "Mod", selected_mod.c_str() ) ) {
        for( const std::string &mod : mods ) {
            if( ImGui::Selectable( mod.c_str(), mod == selected_mod ) ) {
                selected_mod = mod;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextWrapped( "Runs in the selected Mod's existing Lua state.  Changes are not "
                        "rolled back on error.  Use return to display values; return a nested "
                        "field explicitly to inspect it." );
    ImGui::InputTextMultiline( "##lua_source", &source, ImVec2( -1.0f, 180.0f ) );
    const bool selected_loaded = std::find( mods.begin(), mods.end(), selected_mod ) != mods.end();
    if( !selected_loaded ) {
        ImGui::TextUnformatted( "The selected Mod is no longer loaded.  Choose another Mod explicitly." );
    }
    ImGui::BeginDisabled( !selected_loaded );
    if( ImGui::Button( "Run Lua" ) ) {
        host.request_lua( selected_mod, source );
    }
    ImGui::EndDisabled();
    if( !result.empty() ) {
        ImGui::Separator();
        ImGui::TextWrapped( "%s", result.c_str() );
    }
}

const char *tab_eoc_view::label() const
{
    return "Hooks";
}

void tab_eoc_view::load_state( const JsonObject &nested )
{
    nested.read( "filter", eoc_filter );
    nested.read( "type_filter", eoc_type_filter );
    nested.read( "selected_id", eoc_selected_id );
    nested.read( "eval_expr", eval_expr );
    nested.read( "eval_auto", eval_auto );
}

void tab_eoc_view::save_state( JsonOut &jo ) const
{
    jo.member( "filter", eoc_filter );
    jo.member( "type_filter", eoc_type_filter );
    jo.member( "selected_id", eoc_selected_id );
    jo.member( "eval_expr", eval_expr );
    jo.member( "eval_auto", eval_auto );
}

void tab_eoc_view::draw_body( debug_console &host )
{
    draw_eval_panel( host );
    draw_eoc_browser( host );
}

void tab_eoc_view::draw_eval_panel( debug_console &host )
{
    if( std::optional<debug_console::eval_result_view> rv =
            host.consume_eval_result() ) {
        eval_result = std::move( rv->result );
        eval_ok = rv->ok;
    }

    ImGui::SeparatorText( "Eval" );

    ImGui::SetNextItemWidth( -200.0f );
    const bool entered = ImGui::InputTextWithHint(
                             "##eval_expr",
                             "Lua expression, e.g. 1 + 2",
                             &eval_expr,
                             ImGuiInputTextFlags_EnterReturnsTrue );
    ImGui::SameLine();
    const bool clicked = ImGui::Button( "Eval##eoc_eval" );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Evaluate Lua expression via debug console" );
    }
    ImGui::SameLine();
    ImGui::Checkbox( "auto/turn", &eval_auto );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Re-evaluate the expression every game turn" );
    }

    const int now_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool auto_fire = eval_auto && !eval_expr.empty() &&
                           now_turn != eval_last_turn;
    if( ( entered || clicked || auto_fire ) && !eval_expr.empty() ) {
        // eval() can call debugmsg from the dialogue layer (e.g. when
        // const_actor is null), which opens a popup mid-ImGui-frame and
        // corrupts state. Defer the actual eval to the outer execute() loop.
        host.request_eval( eval_expr );
        eval_last_turn = now_turn;
    }
    if( !eval_result.empty() ) {
        const ImVec4 col = eval_ok ? ImVec4( 0.6f, 0.9f, 0.6f, 1.0f )
                           : ImVec4( 1.0f, 0.5f, 0.5f, 1.0f );
        const char *prefix = eval_ok ? "= " : "Error: ";
        ImGui::TextColored( col, "%s%s", prefix, eval_result.c_str() );
    }
}

void tab_eoc_view::draw_eoc_browser( debug_console & )
{
    ImGui::SeparatorText( "Hooks" );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const std::shared_ptr<cata::lua_platform::HookRegistry> registry =
        cata::lua_platform::active_hook_registry();
    if( !registry || !registry->is_frozen() || registry->resolved_hooks().empty() ) {
        ImGui::TextDisabled( "%s",
                             "No active Lua hooks registered; load a world or use the Lua tab." );
        return;
    }
    ImGui::SetNextItemWidth( 260.0f );
    ImGui::InputTextWithHint( "##hook_filter", "Filter hook ID or mod...", &eoc_filter );
    const auto &hooks = registry->resolved_hooks();
    ImGui::SameLine();
    ImGui::TextDisabled( "%zu registered", hooks.size() );
    if( !ImGui::BeginTable( "hook_browser", 3,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                            ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                            ImVec2( 0.0f, ImGui::GetContentRegionAvail().y ) ) ) {
        return;
    }
    ImGui::TableSetupColumn( "Hook ID", ImGuiTableColumnFlags_WidthStretch, 3.0f );
    ImGui::TableSetupColumn( "Kind", ImGuiTableColumnFlags_WidthFixed, 60.0f );
    ImGui::TableSetupColumn( "Winner", ImGuiTableColumnFlags_WidthStretch, 1.5f );
    ImGui::TableHeadersRow();
    for( const cata::lua_platform::ResolvedHook &hook : hooks ) {
        const std::string &winner = !hook.run_owner_mod_id.empty()
                                    ? hook.run_owner_mod_id : hook.owner_mod_id;
        if( !eoc_filter.empty() &&
            hook.id.find( eoc_filter ) == std::string::npos &&
            winner.find( eoc_filter ) == std::string::npos ) {
            continue;
        }
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if( ImGui::Selectable( hook.id.c_str(), eoc_selected_id == hook.id,
                               ImGuiSelectableFlags_SpanAllColumns ) ) {
            eoc_selected_id = hook.id;
        }
        ImGui::TableNextColumn();
        const std::string_view kind_sv = cata::lua_platform::HookRegistry::hook_kind_name( hook.kind );
        ImGui::TextUnformatted( kind_sv.data(), kind_sv.data() + kind_sv.size() );
        ImGui::TableNextColumn();
        ImGui::TextUnformatted( winner.c_str() );
    }
    ImGui::EndTable();
#else
    ImGui::TextDisabled( "%s", "Lua Platform is disabled in this build." );
#endif
}

} // namespace debug_menu
