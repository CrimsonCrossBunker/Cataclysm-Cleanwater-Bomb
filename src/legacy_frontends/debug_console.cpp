#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"
#include "scripting/lua_platform/lua_platform_loader.h"

// Flag containers instantiate cata::transparent_less_than in this translation unit.
#include "domains/systems/flat_set.h" // IWYU pragma: keep

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <queue>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <imgui/imgui.h>

#include "domains/character/character_id.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/ui_manager.h"

namespace debug_menu
{

namespace
{

// One row in the canonical tab table. Its order defines tab-bar order,
// persistence id, Ctrl+1..0 mapping, NEXT/PREV ring, and category routing.
// id_string is the stable on-disk key for selected_tab and the per-tab
// nested object; changing it invalidates saved console state.
struct tab_descriptor {
    std::string_view id_string;
    std::function<std::unique_ptr<console_tab_view>()> factory;
    std::vector<std::string_view> categories;
};

const std::vector<tab_descriptor> &tab_registry()
{
    static const std::vector<tab_descriptor> reg = [] {
        std::vector<tab_descriptor> r;
        r.push_back( { "trace",     [] { return std::make_unique<tab_trace_view>(); },     {} } );
        r.push_back( { "player",    [] { return std::make_unique<tab_player_view>(); },    { "Player" } } );
        r.push_back( { "spawn",     [] { return std::make_unique<tab_spawn_view>(); },     { "Spawn" } } );
        r.push_back( { "map",       [] { return std::make_unique<tab_map_view>(); },       { "Map", "Overlays" } } );
        r.push_back( { "data",      [] { return std::make_unique<tab_data_view>(); },      { "Data" } } );
        r.push_back( { "vehicle",   [] { return std::make_unique<tab_vehicle_view>(); },   { "Vehicle" } } );
        r.push_back( { "game",      [] { return std::make_unique<tab_game_view>(); },      { "Game" } } );
        r.push_back( { "eoc",       [] { return std::make_unique<tab_eoc_view>(); },       {} } );
        r.push_back( { "creatures", [] { return std::make_unique<tab_creatures_view>(); }, {} } );
        r.push_back( { "items",     [] { return std::make_unique<tab_items_view>(); },     {} } );
        r.push_back( { "tiles",     [] { return std::make_unique<tab_tiles_view>(); },     {} } );
        r.push_back( { "lua",       [] { return std::make_unique<tab_lua_view>(); },       {} } );
        return r;
    }();
    return reg;
}

// Linear lookup by stable id string. Returns nullopt for unknown ids.
std::optional<std::size_t> tab_idx_for_id( std::string_view id )
{
    const std::vector<tab_descriptor> &reg = tab_registry();
    for( std::size_t i = 0; i < reg.size(); i++ ) {
        if( reg[i].id_string == id ) {
            return i;
        }
    }
    return std::nullopt;
}

// Linear lookup by debug_action_entry category. Returns the index of the
// owning tab, or the "game" tab as defensive fallback for null/unknown
// input. Steady-state coverage is enforced by tab_registry_invariants.
std::size_t tab_idx_for_category( const char *cat )
{
    const std::vector<tab_descriptor> &reg = tab_registry();
    if( cat != nullptr ) {
        for( std::size_t i = 0; i < reg.size(); i++ ) {
            for( std::string_view c : reg[i].categories ) {
                if( c == cat ) {
                    return i;
                }
            }
        }
    }
    return tab_idx_for_id( "game" ).value_or( 0 );
}

std::string trim_outer_newlines( std::string what )
{
    const size_t start = what.find_first_not_of( '\n' );
    const size_t end = what.find_last_not_of( '\n' );
    if( start == std::string::npos ) {
        return {};
    }
    return what.substr( start, end - start + 1 );
}

bool evaluate_console_eval_expression( const std::string &expr, std::string &result_out )
{
    try {
        if( !cata::lua_platform::is_enabled() ) {
            result_out = "Lua platform is not enabled";
            return false;
        }
        const std::vector<std::string> mods = cata::lua_platform::loaded_mod_ids();
        if( mods.empty() ) {
            result_out = "No Lua mods are loaded";
            return false;
        }
        std::string output;
        std::string error;
        bool ok = cata::lua_platform::execute_console(
                      mods.front(), "return (" + expr + ")", output, error );
        if( !ok ) {
            std::string stmt_out;
            std::string stmt_err;
            if( cata::lua_platform::execute_console( mods.front(), expr, stmt_out, stmt_err ) ) {
                ok = true;
                output = std::move( stmt_out );
            } else {
                error = std::move( stmt_err );
            }
        }
        result_out = ok ? ( output.empty() ? std::string( "nil" ) : std::move( output ) )
                     : std::move( error );
        return ok;
    } catch( const std::exception &e ) {
        result_out = trim_outer_newlines( e.what() );
        return false;
    }
}

void apply_console_nav_action( const std::string &action, const std::size_t tab_count,
                               const std::size_t selected_tab_idx,
                               std::optional<std::size_t> &switch_tab_idx,
                               const std::function<void()> &request_step, bool &should_break )
{
    if( action == "QUIT" ) {
        should_break = true;
    } else if( action == "WAIT" ) {
        // Route through pending_steps so '.' and the Step button share one path.
        request_step();
    } else if( action == "NEXT_TAB" && tab_count > 0 ) {
        switch_tab_idx = ( selected_tab_idx + 1 ) % tab_count;
    } else if( action == "PREV_TAB" && tab_count > 0 ) {
        switch_tab_idx = ( selected_tab_idx + tab_count - 1 ) % tab_count;
    }
}

void handle_console_shortcuts( std::size_t tab_count,
                               std::optional<std::size_t> &switch_tab_idx,
                               omnibox_state &omni, step_controller &stepper )
{
    // Ctrl+1..9 / Ctrl+0 jump directly to a tab. ImGui input must be queried
    // inside a frame, so check here rather than in execute()'s outer loop.
    if( ImGui::GetIO().KeyCtrl ) {
        static constexpr ImGuiKey hotkeys[] = {
            ImGuiKey_1, ImGuiKey_2, ImGuiKey_3, ImGuiKey_4, ImGuiKey_5,
            ImGuiKey_6, ImGuiKey_7, ImGuiKey_8, ImGuiKey_9, ImGuiKey_0,
        };
        const std::size_t n_keys = sizeof( hotkeys ) / sizeof( hotkeys[0] );
        const std::size_t n = std::min( n_keys, tab_count );
        for( std::size_t i = 0; i < n; i++ ) {
            if( ImGui::IsKeyPressed( hotkeys[i], false ) ) {
                switch_tab_idx = i;
                break;
            }
        }
    }

    // '/' focuses the omnibox; '.' steps one turn. Both via ImGui so
    // they work without user keybinds; guarded against text/slider/
    // popup focus. WAIT input_context path also handled in execute()
    // for users who have it bound; both set pending_steps idempotently.
    const bool ui_busy = ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive();
    if( !ui_busy ) {
        if( ImGui::IsKeyPressed( ImGuiKey_Slash, false ) ) {
            omni.request_focus();
        }
        if( ImGui::IsKeyPressed( ImGuiKey_Period, false ) ) {
            stepper.request_step();
        }
    }
}

void draw_debug_off_banner( int &disclaimer_idx )
{
    // Picked once per off-state visit so it doesn't reroll every frame.
    // Reset to -1 by the Enable button so the next off-visit rerolls.
    static const char *const flavors[] = {
        translate_marker( "Turn back.  This door was sealed for cause." ),
        translate_marker( "Beyond this threshold lies neither help nor "
                          "heroism, only the marks thou leavest on a world "
                          "that was working." ),
        translate_marker( "Here thy save is mortal.  Here thy hours may "
                          "rot.  Here be no kindness." ),
        translate_marker( "Pass only if thou hast no further use for this "
                          "character." ),
        translate_marker( "Open this door and the game shall know thee for "
                          "what thou art." ),
        translate_marker( "Press on if thou must, but no bard shall sing "
                          "of what follows." ),
        translate_marker( "Down this hall lie corrupted saves, halted "
                          "turns, and silences where there should be sound." ),
        translate_marker( "Few who tread here remember why they came.  "
                          "Fewer still remember to back up first." ),
    };
    constexpr int n_flavors = static_cast<int>( sizeof( flavors ) / sizeof( flavors[0] ) );
    if( disclaimer_idx < 0 || disclaimer_idx >= n_flavors ) {
        disclaimer_idx = rng( 0, n_flavors - 1 );
    }

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::Dummy( ImVec2( 0.0f, avail.y * 0.30f ) );
    const char *msg = "Debug mode is off.";
    const ImVec2 sz = ImGui::CalcTextSize( msg );
    ImGui::SetCursorPosX( ( avail.x - sz.x ) * 0.5f );
    ImGui::TextColored( ImVec4( 0.95f, 0.7f, 0.4f, 1.0f ), "%s", msg );

    ImGui::Dummy( ImVec2( 0.0f, ImGui::GetStyle().ItemSpacing.y ) );
    const std::string flavor = flavors[disclaimer_idx];
    const float wrap_w = avail.x * 0.7f;
    // CalcTextSize with the wrap width returns the wrapped block size;
    // using that to position centers the block as a whole.
    const ImVec2 flavor_sz = ImGui::CalcTextSize( flavor.c_str(), nullptr, false, wrap_w );
    ImGui::SetCursorPosX( ( avail.x - flavor_sz.x ) * 0.5f );
    ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + flavor_sz.x );
    ImGui::TextDisabled( "%s", flavor.c_str() );
    ImGui::PopTextWrapPos();

    ImGui::Dummy( ImVec2( 0.0f, ImGui::GetStyle().ItemSpacing.y * 2.0f ) );
    const char *btn = "Enable debug mode";
    const ImVec2 btn_sz = ImGui::CalcTextSize( btn );
    const float btn_w = btn_sz.x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SetCursorPosX( ( avail.x - btn_w ) * 0.5f );
    if( ImGui::Button( btn, ImVec2( btn_w, 0.0f ) ) ) {
        debug_mode = true;
        disclaimer_idx = -1;
    }
}

void draw_debug_mode_off_button()
{
    ImGui::SameLine();
    const char *off_btn = "Debug: ON";
    const float bw = ImGui::CalcTextSize( off_btn ).x
                     + ImGui::GetStyle().FramePadding.x * 4.0f;
    ImGui::SameLine( ImGui::GetContentRegionAvail().x
                     + ImGui::GetCursorPosX() - bw );
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.25f, 0.55f, 0.25f, 1.0f ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.30f, 0.65f, 0.30f, 1.0f ) );
    if( ImGui::SmallButton( off_btn ) ) {
        debug_mode = false;
    }
    ImGui::PopStyleColor( 2 );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Turn debug mode off" );
    }
}

void capture_console_bounds( float &persisted_x, float &persisted_y,
                             float &persisted_w, float &persisted_h )
{
    // Capture pos/size each frame for save_persisted_state. cata_imgui's
    // Cond_Always SetNextWindowPos defeats ImGui's own .ini round-trip,
    // so track here. Size normalized to viewport fraction.
    const ImVec2 wpos = ImGui::GetWindowPos();
    const ImVec2 wsz = ImGui::GetWindowSize();
    const ImVec2 vp = ImGui::GetMainViewport()->Size;
    persisted_x = wpos.x;
    persisted_y = wpos.y;
    if( vp.x > 0 && vp.y > 0 ) {
        persisted_w = wsz.x / vp.x;
        persisted_h = wsz.y / vp.y;
    }
}

cata_path persist_state_path()
{
    return PATH_INFO::config_dir_path() / "debug_console.json";
}

cata_path persist_imgui_path()
{
    return PATH_INFO::config_dir_path() / "debug_console.imgui.ini";
}

} // namespace

std::string_view tab_id_for_category( const char *cat )
{
    return tab_registry()[tab_idx_for_category( cat )].id_string;
}

debug_console::debug_console() : cataimgui::window( "Debug console" )
{
    // cataimgui::window::draw() calls BringWindowToDisplayFront each frame
    // when is_on_top, which sorts combo popups behind the console and
    // makes dropdowns unclickable. force_to_back lets popups render above.
    force_to_back = true;
    ctxt = input_context( "DEBUG_CONSOLE", keyboard_mode::keychar );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "WAIT" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    // Consume mouse so clicks/moves don't fall through to the game viewport.
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );

    // Tab views are instantiated from tab_registry() so the vector stays
    // index-aligned with the registry. Default to the registry's first
    // entry as the active tab.
    const std::vector<tab_descriptor> &reg = tab_registry();
    tab_views.reserve( reg.size() );
    for( const tab_descriptor &d : reg ) {
        tab_views.emplace_back( d.factory() );
    }
    // Cache the items_view pointer so cross-tab show_items_for_* verbs can
    // write through without walking the tab_views vector.
    if( auto idx = tab_idx_for_id( "items" ); idx.has_value() ) {
        items_view_ = dynamic_cast<tab_items_view *>( tab_views[*idx].get() );
    }
    selected_tab_idx_ = 0;
}

void debug_console::show_items_for_npc( character_id who )
{
    if( items_view_ != nullptr ) {
        item_source_ref r;
        r.k = item_source_ref::kind::npc;
        r.npc_id = who.get_value();
        items_view_->set_source( r.to_string() );
        request_tab_switch( "items" );
    }
}

void debug_console::show_items_for_monster( const std::string &type_id,
        const tripoint_bub_ms &pos )
{
    if( items_view_ != nullptr ) {
        item_source_ref r;
        r.k = item_source_ref::kind::monster;
        r.mon_type = type_id;
        r.mon_pos_str = pos.to_string();
        items_view_->set_source( r.to_string() );
        request_tab_switch( "items" );
    }
}

cataimgui::bounds debug_console::get_bounds()
{
    return { persisted_x, persisted_y, persisted_w, persisted_h };
}

void debug_console::execute()
{
    if( !persisted_state_loaded ) {
        load_persisted_state();
        persisted_state_loaded = true;
    }

    on_out_of_scope flush_guard{ [this]()
    {
        if( debug_capture::is_initialized() ) {
            debug_capture::instance().flush_trace_file();
        }
        save_persisted_state();
    } };

    // Suspend ImGui keyboard nav while the console is open so TAB drives only
    // the input_context tab switch instead of also cycling widget focus.
    ImGuiIO &io = ImGui::GetIO();
    const bool had_kbd_nav = io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    on_out_of_scope restore_kbd_nav{ [&io, had_kbd_nav]()
    {
        if( had_kbd_nav ) {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        }
    } };

    while( is_open ) {
        // Force a full viewport repaint each frame: otherwise ImGui tooltips
        // smear the tiles layer and play/step state never updates live.
        g->invalidate_main_ui_adaptor();
        ui_manager::redraw();

        // Drain one deferred op per frame (must run outside ImGui frame).
        // FIFO interleaves actions and EOC fires by enqueue order.
        if( !pending.empty() ) {
            deferred_op op = pending.front();
            pending.pop();
            // Action/EOC may open a blocking sub-UI; hide the console behind it.
            suspend_draw_ = true;
            on_out_of_scope restore_draw{ [this]()
            {
                suspend_draw_ = false;
            } };
            std::visit( [&]( auto &&payload ) {
                using T = std::decay_t<decltype( payload )>;
                if constexpr( std::is_same_v<T, deferred_action> ) {
                    execute_action( payload.id );
                }
            }, op );
            continue;
        }

        if( pending_lua ) {
            const auto request = std::move( *pending_lua );
            pending_lua.reset();
            // Lua services can open popups. Execute only between ImGui frames.
            suspend_draw_ = true;
            const on_out_of_scope restore_draw( [this]() {
                suspend_draw_ = false;
            } );
            std::string output;
            std::string error;
            const bool ok = cata::lua_platform::execute_console(
                                request.first, request.second, output, error );
            lua_result = eval_result_view{ ok ? "[" + request.first + "]\n" + output : error, ok };
            continue;
        }

        if( eval_pending ) {
            eval_pending = false;
            // eval can raise a debugmsg popup; hide the console behind it.
            suspend_draw_ = true;
            on_out_of_scope restore_draw{ [this]()
            {
                suspend_draw_ = false;
            } };
            pending_eval_ok = evaluate_console_eval_expression( pending_eval_expr, pending_eval_result );
            pending_eval_result_ready = true;
            continue;
        }

        switch( stepper_->tick( ctxt ) ) {
            case step_controller::outcome::quit:
                return;
            case step_controller::outcome::busy:
                continue;
            case step_controller::outcome::idle:
                break;
        }

        const std::string action = has_button_action() ? get_button_action() : ctxt.handle_input( 5 );

        // Only swallow keybinds while typing / dragging / in a popup, so plain
        // TAB still reaches the input_context tab switch.
        const bool imgui_owns_keys = io.WantTextInput || ImGui::IsAnyItemActive() ||
                                     ImGui::IsPopupOpen( nullptr,
                                         ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel );
        if( imgui_owns_keys ) {
            continue;
        }

        bool should_break = false;
        apply_console_nav_action( action, tab_views.size(), selected_tab_idx_, switch_tab_idx_,
                                  [this]() {
            stepper_->request_step();
        }, should_break );
        if( should_break ) {
            break;
        }
    }
}

void debug_console::defer_action( debug_menu_index action )
{
    // Bound the queue: an unbounded depth lets rapid clicks pile up arbitrary
    // work that the user can't see or cancel. 256 leaves room for legitimate
    // batches (e.g. "click 50 spawn buttons") without runaway growth.
    if( pending.size() >= 256 ) {
        return;
    }
    pending.emplace( deferred_action{ action } );
}

void debug_console::request_tab_switch( std::string_view tab_id )
{
    if( auto idx = tab_idx_for_id( tab_id ); idx.has_value() ) {
        switch_tab_idx_ = idx;
    }
}

void debug_console::request_eval( const std::string &expr )
{
    pending_eval_expr = expr;
    eval_pending = true;
}

std::optional<debug_console::eval_result_view> debug_console::consume_eval_result()
{
    if( !pending_eval_result_ready ) {
        return std::nullopt;
    }
    eval_result_view rv{ std::move( pending_eval_result ), pending_eval_ok };
    pending_eval_result.clear();
    pending_eval_result_ready = false;
    return rv;
}

void debug_console::request_lua( const std::string &mod_id, const std::string &source )
{
    pending_lua = std::make_pair( mod_id, source );
}

std::optional<debug_console::eval_result_view> debug_console::consume_lua_result()
{
    std::optional<eval_result_view> result = std::move( lua_result );
    lua_result.reset();
    return result;
}

void debug_console::set_hook_trace_visible( bool v )
{
    trace_show_hook = v;
}

bool debug_console::hook_trace_visible() const
{
    return trace_show_hook;
}

void debug_console::draw_tab_views()
{
    // tab_views is built index-aligned with tab_registry() so iteration here
    // gives the canonical order without a second lookup pass.
    for( std::size_t i = 0; i < tab_views.size(); i++ ) {
        console_tab_view &view = *tab_views[i];
        const bool sel = switch_tab_idx_.has_value() && *switch_tab_idx_ == i;
        if( sel ) {
            switch_tab_idx_.reset();
        }
        if( cataimgui::BeginTabItem( view.label(), sel ) ) {
            selected_tab_idx_ = i;
            view.draw_body( *this );
            ImGui::EndTabItem();
        }
    }
}

void debug_console::draw()
{
    // Skip the whole base draw() (not just draw_controls) so ImGui::Begin is
    // never called and the window isn't drawn over a blocking sub-UI.
    if( suspend_draw_ ) {
        button_action.clear();
        return;
    }
    cataimgui::window::draw();
}

void debug_console::draw_controls()
{
    handle_console_shortcuts( tab_views.size(), switch_tab_idx_, *omni_, *stepper_ );

    // Reserve vertical space for shared footer (two rows + separator).
    // Zero when debug_mode is off (footer hidden).
    const float footer_h = debug_mode
                           ? ImGui::GetFrameHeightWithSpacing() * 2.0f
                           + ImGui::GetStyle().ItemSpacing.y
                           + ImGui::GetStyle().FramePadding.y * 2.0f
                           : 0.0f;

    ImGui::BeginChild( "console_body", ImVec2( 0, -footer_h ), 0 );
    if( !debug_mode ) {
        draw_debug_off_banner( disclaimer_idx );
    } else {
        // Right-aligned debug-mode toggle, kept away from the omnibox.
        omni_->draw( *this );
        draw_debug_mode_off_button();
        if( ImGui::BeginTabBar( "debug_console_tabs" ) ) {
            draw_tab_views();
            ImGui::EndTabBar();
        }
    }
    ImGui::EndChild();

    // Shared footer: step / fast-forward / pause indicator. Anchored at
    // window bottom; hidden when debug_mode is off.
    if( debug_mode ) {
        ImGui::Separator();
        stepper_->draw_footer();
    }

    capture_console_bounds( persisted_x, persisted_y, persisted_w, persisted_h );
}

void debug_console::load_persisted_state()
{
    // ImGui ini blob applied first: must precede any window creation, else
    // cata_imgui's first SetNextWindowPos fights the restored entries.
    const cata_path ini_path = persist_imgui_path();
    if( file_exist( ini_path ) ) {
        const std::string blob = read_entire_file( ini_path.get_unrelative_path() );
        if( !blob.empty() ) {
            ImGui::LoadIniSettingsFromMemory( blob.c_str(), blob.size() );
        }
    }

    read_from_file_optional_json( persist_state_path(), [&]( const JsonValue & jv ) {
        const JsonObject jo = jv.get_object();
        jo.allow_omitted_members();

        // Window bounds
        jo.read( "win_x", persisted_x );
        jo.read( "win_y", persisted_y );
        jo.read( "win_w", persisted_w );
        jo.read( "win_h", persisted_h );

        // Selected tab. Persisted as the registry's id_string so saved state
        // survives reordering or removal of unrelated tabs. Unknown ids fall
        // through to the default (index 0).
        std::string tab_str;
        if( jo.read( "selected_tab", tab_str ) ) {
            std::optional<std::size_t> idx = tab_idx_for_id( tab_str );
            if( idx.has_value() ) {
                selected_tab_idx_ = *idx;
                switch_tab_idx_ = idx;
            }
        }

        // Cross-tab toggle for hook trace visibility in the trace feed.
        if( !jo.read( "trace_show_hook", trace_show_hook ) ) {
            jo.read( "trace_show_eoc", trace_show_hook );
        }
        omni_->load( jo );

        // Per-tab nested state.
        JsonObject tabs_obj = jo.has_object( "tabs" )
                              ? jo.get_object( "tabs" )
                              : JsonObject();
        tabs_obj.allow_omitted_members();
        const std::vector<tab_descriptor> &reg = tab_registry();
        for( std::size_t i = 0; i < tab_views.size(); i++ ) {
            const std::string key( reg[i].id_string );
            JsonObject per_tab = tabs_obj.has_object( key )
                                 ? tabs_obj.get_object( key )
                                 : JsonObject();
            per_tab.allow_omitted_members();
            tab_views[i]->load_state( per_tab );
        }

        stepper_->load( jo );

        if( debug_capture::is_initialized() && jo.has_object( "capture" ) ) {
            JsonObject co = jo.get_object( "capture" );
            co.allow_omitted_members();
            debug_capture::instance().load_settings( co );
        }
    } );
}

void debug_console::save_persisted_state() const
{
    assure_dir_exist( PATH_INFO::config_dir() );

    write_to_file( persist_state_path(), [&]( std::ostream & fout ) {
        JsonOut jo( fout, true );
        jo.start_object();

        jo.member( "win_x", persisted_x );
        jo.member( "win_y", persisted_y );
        jo.member( "win_w", persisted_w );
        jo.member( "win_h", persisted_h );

        jo.member( "selected_tab",
                   std::string( tab_registry()[selected_tab_idx_].id_string ) );

        // Cross-tab visibility flag. Trace/eval state is written under
        // "tabs":{...} by per-tab save_state.
        jo.member( "trace_show_hook", trace_show_hook );
        omni_->save( jo );

        jo.member( "tabs" );
        jo.start_object();
        const std::vector<tab_descriptor> &reg = tab_registry();
        for( std::size_t i = 0; i < tab_views.size(); i++ ) {
            jo.member( std::string( reg[i].id_string ) );
            jo.start_object();
            tab_views[i]->save_state( jo );
            jo.end_object();
        }
        jo.end_object();

        stepper_->save( jo );

        if( debug_capture::is_initialized() ) {
            jo.member( "capture" );
            jo.start_object();
            debug_capture::instance().save_settings( jo );
            jo.end_object();
        }

        jo.end_object();
    }, "debug console state" );

    // ImGui ini blob: column widths/sort, splitter sizes, popup positions,
    // per-window pos/size for non-console surfaces. Plain text.
    size_t ini_size = 0;
    const char *ini_data = ImGui::SaveIniSettingsToMemory( &ini_size );
    if( ini_data != nullptr && ini_size > 0 ) {
        write_to_file( persist_imgui_path(), [&]( std::ostream & fout ) {
            fout.write( ini_data, ini_size );
        }, "debug console imgui state" );
    }
}

void open_console()
{
    debug_console console;
    console.execute();
}

std::vector<tab_registry_view_entry> tab_registry_snapshot()
{
    const std::vector<tab_descriptor> &reg = tab_registry();
    std::vector<tab_registry_view_entry> out;
    out.reserve( reg.size() );
    for( const tab_descriptor &d : reg ) {
        out.push_back( { d.id_string, d.categories } );
    }
    return out;
}

} // namespace debug_menu
