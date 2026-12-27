#include "legacy_frontends/menus/main_menu_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif

#include "avatar.h"
#include "core/android_ui_mode.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_id.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/map/clzones.h"
#include "domains/map/mapbuffer.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/color.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/worldfactory_ui.h"

namespace
{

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

} // namespace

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

        if( !query_yn( _( "Restore snapshot \"%s\"?  This overwrites the world's "
                          "current save." ), sel.chosen.name ) ) {
            continue;
        }
        if( save_snapshot::restore_snapshot( world_dir, sel.chosen.dir_name ) ) {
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
