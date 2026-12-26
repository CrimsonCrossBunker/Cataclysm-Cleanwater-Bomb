#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <cstddef>
#include <ostream>
#include <string>
#include <vector>

#include <imgui/imgui.h>

#include "domains/systems/cata_path.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/path_info.h"

namespace debug_menu
{

namespace
{

cata_path persist_state_path()
{
    return PATH_INFO::config_dir_path() / "debug_console.json";
}

cata_path persist_imgui_path()
{
    return PATH_INFO::config_dir_path() / "debug_console.imgui.ini";
}

} // namespace

void debug_console::load_persisted_state()
{
    const cata_path ini_path = persist_imgui_path();
    if( file_exist( ini_path ) ) {
        const std::string blob = read_entire_file( ini_path.get_unrelative_path() );
        if( !blob.empty() ) {
            ImGui::LoadIniSettingsFromMemory( blob.c_str(), blob.size() );
        }
    }

    const std::vector<tab_registry_view_entry> reg = tab_registry_snapshot();
    read_from_file_optional_json( persist_state_path(), [&]( const JsonValue & jv ) {
        const JsonObject jo = jv.get_object();
        jo.allow_omitted_members();

        jo.read( "win_x", persisted_x );
        jo.read( "win_y", persisted_y );
        jo.read( "win_w", persisted_w );
        jo.read( "win_h", persisted_h );

        std::string tab_str;
        if( jo.read( "selected_tab", tab_str ) ) {
            // Backward compatibility with legacy persisted "eoc" tab id.
            if( tab_str == "eoc" ) {
                tab_str = "hooks";
            }
            for( std::size_t i = 0; i < reg.size(); ++i ) {
                if( reg[i].id == tab_str ) {
                    selected_tab_idx_ = i;
                    switch_tab_idx_ = i;
                    break;
                }
            }
        }

        if( !jo.read( "trace_show_hook", trace_show_hook ) ) {
            jo.read( "trace_show_eoc", trace_show_hook );
        }
        omni_->load( jo );

        JsonObject tabs_obj = jo.has_object( "tabs" )
                              ? jo.get_object( "tabs" )
                              : JsonObject();
        tabs_obj.allow_omitted_members();
        for( std::size_t i = 0; i < tab_views.size() && i < reg.size(); ++i ) {
            const std::string key( reg[i].id );
            JsonObject per_tab;
            if( tabs_obj.has_object( key ) ) {
                per_tab = tabs_obj.get_object( key );
            } else if( key == "hooks" && tabs_obj.has_object( "eoc" ) ) {
                // Backward compatibility with legacy persisted "eoc" tab state.
                per_tab = tabs_obj.get_object( "eoc" );
            }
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
    const std::vector<tab_registry_view_entry> reg = tab_registry_snapshot();

    write_to_file( persist_state_path(), [&]( std::ostream & fout ) {
        JsonOut jo( fout, true );
        jo.start_object();

        jo.member( "win_x", persisted_x );
        jo.member( "win_y", persisted_y );
        jo.member( "win_w", persisted_w );
        jo.member( "win_h", persisted_h );

        if( selected_tab_idx_ < reg.size() ) {
            jo.member( "selected_tab", std::string( reg[selected_tab_idx_].id ) );
        }

        jo.member( "trace_show_hook", trace_show_hook );
        omni_->save( jo );

        jo.member( "tabs" );
        jo.start_object();
        for( std::size_t i = 0; i < tab_views.size() && i < reg.size(); ++i ) {
            jo.member( std::string( reg[i].id ) );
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

    size_t ini_size = 0;
    const char *ini_data = ImGui::SaveIniSettingsToMemory( &ini_size );
    if( ini_data != nullptr && ini_size > 0 ) {
        write_to_file( persist_imgui_path(), [&]( std::ostream & fout ) {
            fout.write( ini_data, ini_size );
        }, "debug console imgui state" );
    }
}

} // namespace debug_menu
