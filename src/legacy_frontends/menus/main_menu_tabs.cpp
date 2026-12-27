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

#include "core/android_ui_mode.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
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
#include "legacy_frontends/audio/music.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/safemode_ui.h"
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
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"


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

WORLD *pick_world_or_queued( const bool show_prompt, const bool empty_only )
{
    const std::string &queued = main_menu_detail::queued_new_char_world();
    if( !queued.empty() ) {
        if( WORLD *const requested = world_generator->get_world( queued ) ) {
            return requested;
        }
    }
    return world_generator->pick_world( show_prompt, empty_only );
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
        if( !g->setup() ) {
            return false;
        }
        ccb::legacy_frontends::menus::bind_local_interactive_choices();
        if( !ccb::domains::game::load_new_character_world( g->runtime() ) ) {
            return false;
        }
    } catch( const std::exception &err ) {
        debugmsg( "Error: %s", err.what() );
        return false;
    }
    return true;
}

} // namespace

std::string &main_menu_detail::queued_new_char_world()
{
    static std::string world_name;
    return world_name;
}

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
        WORLD *world = pick_world_or_queued( true, false );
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
            if( !g->setup() ) {
                continue;
            }
            ccb::legacy_frontends::menus::bind_local_interactive_choices();
            if( !ccb::domains::game::load_new_character_world( g->runtime() ) ) {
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
    WORLD *world = pick_world_or_queued( !is_play_now, is_play_now );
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
    on_out_of_scope clear_queued_world( []() {
        main_menu_detail::queued_new_char_world().clear();
    } );
    if( sel2 == 1 ) {
        return main_menu_detail::new_template_character_tab( *this );
    }
    return main_menu_detail::new_standard_character_tab( *this );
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
        ccb::legacy_frontends::menus::bind_local_interactive_choices();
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
