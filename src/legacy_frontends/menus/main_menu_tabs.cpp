#include "legacy_frontends/menus/main_menu_internal.h"

#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "domains/map/point.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque> // IWYU pragma: keep
#include <exception>
#include <functional>
#include <initializer_list>
#include <istream>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
#endif

#define MP_ENABLED

#include "core/android_ui_mode.h"
#include "domains/items/auto_pickup.h"
#include "domains/savegame/async_save_writer.h"
#include "avatar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/game/gamemode.h"
#include "domains/systems/get_version.h"
#include "domains/systems/help.h"
#include "legacy_frontends/imgui/imgui_demo.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/messages.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "legacy_frontends/audio/music.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/game/world_ops.h"
#include "domains/systems/json.h"
#include "domains/systems/safemode_ui.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/systems/scenario.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#include "legacy_frontends/menus/ui_style_picker.h"
#include "legacy_frontends/menus/uilist.h"
#include "domains/systems/wcwidth.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/worldfactory_ui.h"
#include "domains/character/char_progression_social_ops.h"


namespace
{

int select_preset_template_index( const std::vector<std::string> &templates )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> template_entries;
        template_entries.reserve( templates.size() );
        for( const std::string &tmpl : templates ) {
            template_entries.push_back( { tmpl, _( "Saved character template" ), true, false } );
        }
        const std::optional<int> template_choice = adaptive_imgui_dialog::select(
                    _( "Choose a preset character template" ), template_entries );
        return template_choice.value_or( -1 );
    }
#endif
    int opt_val = 0;
    uilist mmenu( _( "Choose a preset character template" ), {} );
    mmenu.border_color = c_white;
    for( const std::string &tmpl : templates ) {
        mmenu.entries.emplace_back( opt_val++, true, MENU_AUTOASSIGN, tmpl );
    }
    mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
    mmenu.query();
    return mmenu.ret;
}

std::string query_preset_template_action( const std::string &tmpl )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        const std::vector<adaptive_imgui_dialog::entry> template_actions = {
            { _( "Load" ), _( "Create a character from this template." ), true, false },
            { _( "Delete" ), _( "Permanently delete this template." ), true, true },
            { _( "Cancel" ), _( "Return to the template list." ), true, false }
        };
        const std::optional<int> template_action = adaptive_imgui_dialog::select(
                    _( "Character template" ), template_actions,
                    string_format( _( "What to do with template \"%s\"?" ), tmpl ) );
        return !template_action || *template_action == 2 ? "CANCEL" :
               ( *template_action == 0 ? "LOAD" : "DELETE" );
    }
#endif
    return query_popup()
           .context( "LOAD_DELETE_CANCEL" ).default_color( c_white )
           .message( _( "What to do with template \"%s\"?" ), tmpl )
           .option( "LOAD" ).option( "DELETE" ).option( "CANCEL" ).cursor( 0 )
           .query().action;
}

bool confirm_delete_template( const std::string &tmpl )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return adaptive_imgui_dialog::confirm(
                   _( "Delete template" ),
                   string_format( _( "Are you sure you want to delete %s?" ), tmpl ),
                   _( "Delete" ), _( "Cancel" ), true );
    }
#endif
    return query_yn( _( "Are you sure you want to delete %s?" ), tmpl );
}

void show_no_templates_popup()
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        adaptive_imgui_dialog::message( _( "Preset Character" ), _( "No templates found!" ) );
        return;
    }
#endif
    popup( _( "No templates found!" ) );
}

std::optional<int> select_world_tab_option( const std::string &worldname,
        const std::vector<std::string> &vWorldSubItems )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> world_actions;
        world_actions.reserve( vWorldSubItems.size() );
        for( size_t index = 0; index < vWorldSubItems.size(); ++index ) {
            world_actions.push_back( {
                remove_color_tags( shortcut_text( c_white, vWorldSubItems[index] ) ),
                std::string(), true, index == 5 || index == 6
            } );
        }
        return adaptive_imgui_dialog::select(
                   string_format( _( "Manage world \"%s\"" ), worldname ), world_actions );
    }
#endif
    int opt_val = 0;
    uilist mmenu( string_format( _( "Manage world \"%s\"" ), worldname ), {} );
    mmenu.border_color = c_white;
    std::array<char, 9> hotkeys = { 'm', 's', 't', 'c', 'n', 'd', 'r', 'y', 'e' };
    for( const std::string &it : vWorldSubItems ) {
        mmenu.entries.emplace_back( opt_val, true, hotkeys[opt_val],
                                    remove_color_tags( shortcut_text( c_white, it ) ) );
        ++opt_val;
    }
    mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
    mmenu.query();
    return mmenu.ret;
}

bool confirm_world_action( const std::string_view title, const std::string &message,
                           const std::string &confirm_label, const bool danger )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return adaptive_imgui_dialog::confirm(
                   std::string( title ), message, confirm_label, _( "Cancel" ), danger );
    }
#endif
    ( void )title;
    ( void )confirm_label;
    ( void )danger;
    return query_yn( message );
}

std::optional<int> select_world_character( const std::string &title,
        const std::vector<save_t> &saves )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> character_entries;
        character_entries.reserve( saves.size() );
        for( const save_t &s : saves ) {
            character_entries.push_back( { s.decoded_name(), std::string(), true, false } );
        }
        return adaptive_imgui_dialog::select( title, character_entries );
    }
#endif
    uilist character_menu;
    character_menu.title = title;
    character_menu.border_color = c_white;
    int index = 0;
    for( const save_t &s : saves ) {
        character_menu.entries.emplace_back( index++, true, MENU_AUTOASSIGN, s.decoded_name() );
    }
    character_menu.entries.emplace_back( index, true, 'q', _( "<- Back" ), c_yellow, c_yellow );
    character_menu.query();
    if( character_menu.ret < 0 || static_cast<size_t>( character_menu.ret ) >= saves.size() ) {
        return std::nullopt;
    }
    return character_menu.ret;
}

void copy_world_personal_zones( const std::string &worldname,
                                std::string &clipboard_personal_zones )
{
    WORLD *cur_world = world_generator->get_world( worldname );
    const std::vector<save_t> &saves = cur_world->world_saves;
    if( saves.empty() ) {
        popup( _( "No characters in this world!" ) );
        return;
    }
    const std::optional<int> selected = select_world_character(
                                            _( "Copy personal zones from which character?" ), saves );
    if( !selected ) {
        return;
    }
    const cata_path zones_file = cur_world->folder_path() /
                                 ( saves[*selected].base_path() + ".zones.json" );
    int zone_count = 0;
    clipboard_personal_zones = zone_manager::copy_personal_zones( zones_file, zone_count );
    if( zone_count > 0 ) {
        popup( n_gettext( "Copied %d personal zone.", "Copied %d personal zones.", zone_count ),
               zone_count );
    } else {
        popup( _( "No personal zones found for this character." ) );
    }
}

void paste_world_personal_zones( const std::string &worldname,
                                 const std::string &clipboard_personal_zones )
{
    if( clipboard_personal_zones.empty() ) {
        popup( _( "No personal zones in clipboard.  Copy personal zones first." ) );
        return;
    }
    WORLD *cur_world = world_generator->get_world( worldname );
    const std::vector<save_t> &saves = cur_world->world_saves;
    if( saves.empty() ) {
        popup( _( "No characters in this world!" ) );
        return;
    }
    const std::optional<int> selected = select_world_character(
                                            _( "Paste personal zones to which character?" ), saves );
    if( !selected ) {
        return;
    }
    const cata_path zones_file = cur_world->folder_path() /
                                 ( saves[*selected].base_path() + ".zones.json" );
    if( zone_manager::paste_personal_zones( zones_file, clipboard_personal_zones ) ) {
        popup( _( "Personal zones pasted successfully." ) );
    } else {
        popup( _( "Failed to write zones data." ) );
    }
}

bool start_world_for_new_character( WORLD *world )
{
    if( !world->world_saves.empty() ) {
        popup( _( "This world already has a character.  Create a new world "
                  "for a new character." ) );
        return false;
    }
    world_generator->set_active_world( world );
    try {
        if( !g->setup() || !ccb::domains::game::load_new_character_world( g->runtime() ) ) {
            return false;
        }
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
        return false;
    }
    return true;
}

} // namespace

bool main_menu_detail::new_template_character_tab( main_menu &m )
{
    if( m.templates.empty() ) {
        m.on_error();
        show_no_templates_popup();
        return false;
    }
    avatar &pc = get_avatar();
    while( !m.templates.empty() ) {
        const int opt_val = select_preset_template_index( m.templates );
        if( opt_val < 0 || static_cast<size_t>( opt_val ) >= m.templates.size() ) {
            return false;
        }
        const std::string res = query_preset_template_action( m.templates[opt_val] );
        if( res == "DELETE" && confirm_delete_template( m.templates[opt_val] ) ) {
            const auto path = PATH_INFO::templatedir() + m.templates[opt_val] + ".template";
            if( !remove_file( path ) ) {
                popup( _( "Sorry, something went wrong." ) );
            } else {
                m.templates.erase( m.templates.begin() + opt_val );
            }
            continue;
        }
        if( res != "LOAD" ) {
            continue;
        }
        const cata_path template_path = PATH_INFO::templatedir_path() /
                                        ( m.templates[opt_val] + ".template" );
        if( !file_exist( template_path ) ) {
            show_no_templates_popup();
            m.load_char_templates();
            continue;
        }
        on_out_of_scope cleanup( [&pc]() {
            pc = avatar();
            world_generator->set_active_world( nullptr );
        } );
        g->sim_world().gamemode = nullptr;
        WORLD *world = world_generator->pick_world();
        if( world == nullptr ) {
            continue;
        }
        if( !world->world_saves.empty() ) {
            popup( _( "This world already has a character.  Create a new world "
                      "for a new character." ) );
            return false;
        }
        world_generator->set_active_world( world );
        try {
            if( !g->setup() || !ccb::domains::game::load_new_character_world( g->runtime() ) ) {
                continue;
            }
        } catch( const std::exception &err ) {
            debugmsg( "Error: %s", err.what() );
            continue;
        }
        if( !ccb::legacy_frontends::create_avatar( pc, character_type::TEMPLATE, m.templates[opt_val] ) ) {
            m.load_char_templates();
            MAPBUFFER.clear();
            overmap_buffer.clear();
            return false;
        }
        if( !g->start_game() ) {
            return false;
        }
        cleanup.cancel();
        return true;
    }
    return false;
}

bool main_menu_detail::new_standard_character_tab( main_menu &m )
{
    avatar &pc = get_avatar();
    on_out_of_scope cleanup( [&pc]() {
        pc = avatar();
        world_generator->set_active_world( nullptr );
    } );
    g->sim_world().gamemode = nullptr;
    const bool is_play_now = m.sel2 == 3 || m.sel2 == 4;
    WORLD *world = world_generator->pick_world( !is_play_now, is_play_now );
    if( world == nullptr || !start_world_for_new_character( world ) ) {
        return false;
    }
    character_type play_type = character_type::CUSTOM;
    switch( m.sel2 ) {
        case 0:
            play_type = character_type::CUSTOM;
            break;
        case 2:
            play_type = character_type::RANDOM;
            break;
        case 3:
            play_type = character_type::NOW;
            break;
        case 4:
            play_type = character_type::FULL_RANDOM;
            break;
        default:
            break;
    }
    if( !ccb::legacy_frontends::create_avatar( pc, play_type ) ) {
        m.load_char_templates();
        MAPBUFFER.clear();
        overmap_buffer.clear();
        return false;
    }
    if( !g->start_game() ) {
        return false;
    }
    cleanup.cancel();
    return true;
}

bool main_menu::new_character_tab()
{
    if( sel2 == 1 ) {
        return main_menu_detail::new_template_character_tab( *this );
    }
    return main_menu_detail::new_standard_character_tab( *this );
}

void main_menu_detail::clear_world_saves( main_menu &m, const std::string &worldname,
        const bool do_delete )
{
    const std::vector<std::string> world_names = world_generator->all_worldnames();
    const auto removed_world = std::find( world_names.begin(), world_names.end(), worldname );
    const bool shift_last_world_pos = m.last_world_pos > 0 && removed_world != world_names.end() &&
                                      static_cast<size_t>( std::distance( world_names.begin(), removed_world ) ) <= m.last_world_pos;

    if( g && !ccb::domains::savegame::flush_async_saves( &g->runtime() ) && do_delete ) {
        popup( _( "Unable to flush pending saves for world \"%s\" before deleting it.  "
                  "Try again after resolving disk errors." ), worldname );
        return;
    }
    m.savegames.clear();
    MAPBUFFER.clear();
    overmap_buffer.clear();
    if( !world_generator->delete_world( worldname, do_delete ) ) {
        if( do_delete ) {
            popup( _( "Unable to delete world \"%s\".  Some files or its folder could not be "
                      "removed.  Close programs using the save directory, check its permissions, "
                      "and try again." ), worldname );
        }
        return;
    }
    if( shift_last_world_pos ) {
        m.last_world_pos--;
    }
    if( do_delete ) {
        m.sel2 = 0;
    }
}

void main_menu_detail::handle_world_tab_action( main_menu &m, const std::string &worldname,
        const int opt_val )
{
    switch( opt_val ) {
        case 0:
            worldfactory_ui::show_active_world_mods(
                *world_generator, world_generator->get_world( worldname )->active_mod_order );
            break;
        case 1:
            world_generator->make_new_world( true, worldname );
            break;
        case 2:
            if( m.load_character_tab( worldname ) ) {
                avatar &pc = get_avatar();
                ccb::domains::character::setID( pc, character_id(), true );
                ccb::domains::character::reset_all_missions( pc );
                ccb::legacy_frontends::character_to_template( pc, pc.identity().name );
                pc = avatar();
                MAPBUFFER.clear();
                overmap_buffer.clear();
                m.load_char_templates();
            }
            break;
        case 3:
            if( world_generator->get_world( worldname )->has_compression_enabled() ) {
                if( confirm_world_action( _( "Save compression" ), _( "Disable save compression?" ),
                                          _( "Disable" ), false ) ) {
                    world_generator->get_world( worldname )->set_compression_enabled( false );
                }
            } else if( confirm_world_action( _( "Save compression" ), _( "Enable save compression?" ),
                                             _( "Enable" ), false ) ) {
                world_generator->get_world( worldname )->set_compression_enabled( true );
            }
            break;
        case 4:
            m.snapshots_tab( worldname );
            break;
        case 5:
            if( confirm_world_action( _( "Delete world" ),
                                      _( "Delete the world and all saves within?" ),
                                      _( "Delete" ), true ) ) {
                clear_world_saves( m, worldname, true );
            }
            break;
        case 6:
            if( confirm_world_action( _( "Reset world" ),
                                      _( "Remove all saves and regenerate world?" ),
                                      _( "Reset" ), true ) ) {
                clear_world_saves( m, worldname, false );
            }
            break;
        case 7:
            copy_world_personal_zones( worldname, main_menu::clipboard_personal_zones );
            break;
        case 8:
            paste_world_personal_zones( worldname, main_menu::clipboard_personal_zones );
            break;
        default:
            break;
    }
}

void main_menu::world_tab( const std::string &worldname )
{
    if( sel2 == 0 ) {
        WORLD *world = world_generator->make_new_world();
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        if( world != nullptr && world->world_name < world_generator->all_worldnames()[last_world_pos] ) {
            last_world_pos++;
        }
        return;
    }
    const std::optional<int> opt_val = select_world_tab_option( worldname, vWorldSubItems );
    if( !opt_val || *opt_val < 0 || static_cast<size_t>( *opt_val ) >= vWorldSubItems.size() ) {
        return;
    }
    main_menu_detail::handle_world_tab_action( *this, worldname, *opt_val );
}

bool main_menu::load_game( std::string const &worldname, save_t const &savegame )
{
    avatar &pc = get_avatar();
    on_out_of_scope cleanup( [&pc]() {
        pc = avatar();
        world_generator->set_active_world( nullptr );
    } );

    g->sim_world().gamemode = nullptr;
    WORLD *world = world_generator->get_world( worldname );
    world_generator->last_world_name = world->world_name;
    world_generator->last_character_name = savegame.decoded_name();
    world_generator->save_last_world_info();
    world_generator->set_active_world( world );

    try {
        if( !g->setup() ) {
            return false;
        }
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
        return false;
    }

    if( g->load( savegame ) ) {
        cleanup.cancel();
        return true;
    }

    return false;
}

static std::optional<std::chrono::seconds> get_playtime_from_save( const WORLD *world,
        const save_t &save )
{
    cata_path playtime_file = world->folder_path() / ( save.base_path() + ".pt" );
    std::optional<std::chrono::seconds> pt_seconds;
    if( file_exist( playtime_file ) ) {
        read_from_file( playtime_file, [&pt_seconds]( std::istream & fin ) {
            if( fin.eof() ) {
                return;
            }
            std::chrono::seconds::rep dur_seconds = 0;
            fin.imbue( std::locale::classic() );
            fin >> dur_seconds;
            pt_seconds = std::chrono::seconds( dur_seconds );
        } );
    }
    return pt_seconds;
}

bool main_menu::load_character_tab( const std::string &worldname )
{
    WORLD *cur_world = world_generator->get_world( worldname );
    savegames = cur_world->world_saves;
    if( MAP_SHARING::isSharing() ) {
        auto new_end = std::remove_if( savegames.begin(), savegames.end(), []( const save_t &str ) {
            return str.decoded_name() != MAP_SHARING::getUsername();
        } );
        savegames.erase( new_end, savegames.end() );
    }

    if( savegames.empty() ) {
        on_error();
        //~ %s = world name
        popup( _( "%s has no characters to load!" ), worldname );
        return false;
    }

    int opt_val = 0;
    uilist mmenu;
    const bool use_adaptive_dialogs = android_ui_mode::is_new_ui_build();
#if defined(__ANDROID__)
    std::vector<adaptive_imgui_dialog::entry> save_entries;
    save_entries.reserve( savegames.size() );
#endif
    if( !use_adaptive_dialogs ) {
        mmenu.title = string_format( _( "Load character from \"%s\"" ), worldname );
        mmenu.border_color = c_white;
    }
    for( const save_t &s : savegames ) {
        std::optional<std::chrono::seconds> playtime = get_playtime_from_save( cur_world, s );
        std::string save_str = s.decoded_name();
        std::string playtime_str;
        if( playtime ) {
            std::chrono::seconds::rep tmp_sec = playtime->count();
            int pt_sec = static_cast<int>( tmp_sec % 60 );
            int pt_min = static_cast<int>( tmp_sec % 3600 ) / 60;
            int pt_hrs = static_cast<int>( tmp_sec / 3600 );
            playtime_str = string_format( "<color_c_light_blue>[%02d:%02d:%02d]</color>",
                                          pt_hrs, pt_min, static_cast<int>( pt_sec ) );
        }
#if defined(__ANDROID__)
        if( use_adaptive_dialogs ) {
            save_entries.push_back( { save_str, remove_color_tags( playtime_str ), true, false } );
        } else
#endif
        {
            // TODO: Replace this API to allow adding context without an empty description.
            mmenu.entries.emplace_back( opt_val++, true, MENU_AUTOASSIGN, save_str, "", playtime_str );
        }
    }
#if defined(__ANDROID__)
    if( use_adaptive_dialogs ) {
        const std::optional<int> selected_save = adaptive_imgui_dialog::select(
                    string_format( _( "Load character from \"%s\"" ), worldname ), save_entries );
        if( !selected_save ) {
            return false;
        }
        opt_val = *selected_save;
    } else
#endif
    {
        mmenu.entries.emplace_back( opt_val, true, 'q', _( "<- Back to Main Menu" ), c_yellow, c_yellow );
        mmenu.query();
        opt_val = mmenu.ret;
    }
    if( opt_val < 0 || static_cast<size_t>( opt_val ) >= savegames.size() ) {
        return false;
    }

    return main_menu::load_game( worldname, savegames[opt_val] );
}


void main_menu::snapshots_tab( const std::string &worldname )
{
    WORLD *world = world_generator->get_world( worldname );
    if( world == nullptr ) {
        return;
    }
    const cata_path world_dir = world->folder_path();

    while( true ) {
        const save_snapshot::menu_selection sel =
            save_snapshot::query_snapshot_menu(
                world_dir, string_format( _( "Snapshots of \"%s\"" ), worldname ),
                _( "Restore this snapshot" ) );

        if( sel.action == save_snapshot::menu_action::none ) {
            return;
        }

        if( sel.action == save_snapshot::menu_action::create ) {
            // No live game here: the on-disk world files already are the saved
            // state, so snapshot the directory directly. Character name / turn
            // are unknown from the menu, so leave them blank/0.
            if( save_snapshot::make_snapshot( world_dir, sel.new_name, std::string(), 0 ) ) {
                popup_getkey( _( "Snapshot \"%s\" saved." ), sel.new_name );
            } else {
                popup_getkey( _( "Failed to create the snapshot." ) );
            }
            continue;
        }

        if( sel.action == save_snapshot::menu_action::remove ) {
            if( query_yn( _( "Permanently delete snapshot \"%s\"?" ), sel.chosen.name ) ) {
                save_snapshot::delete_snapshot( world_dir, sel.chosen.dir_name );
            }
            continue;
        }

        // menu_action::load (restore)
        if( !query_yn( _( "Restore snapshot \"%s\"?  This overwrites the world's "
                          "current save." ), sel.chosen.name ) ) {
            continue;
        }
        if( save_snapshot::restore_snapshot( world_dir, sel.chosen.dir_name ) ) {
            // Drop any cached map/overmap so a later load reads the restored
            // files rather than stale buffers, and re-probe compression state.
            MAPBUFFER.clear();
            overmap_buffer.clear();
            world->invalidate_compression_cache();
            savegames.clear();
            popup_getkey( _( "Snapshot \"%s\" restored." ), sel.chosen.name );
        } else {
            popup_getkey( _( "Failed to restore the snapshot." ) );
        }
    }
}

std::string main_menu::halloween_spider()
{
    static const std::string spider =
        "\\ \\ \\/ / / / / / / /\n"
        " \\ \\/\\/ / / / / / /\n"
        "\\ \\/__\\/ / / / / /\n"
        " \\/____\\/ / / / /\n"
        "\\/______\\/ / / /\n"
        "/________\\/ / /\n"
        "__________\\/ /\n"
        "___________\\/\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "        |\n"
        "  , .   |  . ,\n" // NOLINT(cata-text-style)
        "  { | ,--, | }\n" // NOLINT(cata-text-style)
        "   \\\\{~~~~}//\n"
        "  /_/ {<color_c_red>..</color>} \\_\\\n"
        "  { {      } }\n"
        "  , ,      , ."; // NOLINT(cata-text-style)

    return spider;
}

std::string main_menu::halloween_graves()
{
    static const std::string graves =
        "                    _\n"
        "        -q       __(\")_\n"
        "         (\\      \\_  _/\n"
        " .-.   .-''\"'.     |/\n" // NOLINT(cata-text-style)
        "|RIP|  | RIP |   .-.\n"
        "|   |  |     |  |RIP|\n"
        ";   ;  |     | ,'---',"; // NOLINT(cata-text-style)

    return graves;
}
