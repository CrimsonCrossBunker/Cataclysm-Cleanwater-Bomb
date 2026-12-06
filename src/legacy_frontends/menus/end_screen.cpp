#include <imgui/imgui.h>
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <memory>
#include <optional>

#include "domains/worldgen/ascii_art.h"
#include "avatar.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/dialogue/condition.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/end_screen.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/systems/generic_factory.h"
#include "imgui/imgui_stdlib.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/dialogue/talker.h"
#include "legacy_frontends/menus/ui_manager.h"

class end_screen_ui_impl : public cataimgui::window
{
    public:
        std::string text;
        explicit end_screen_ui_impl() : cataimgui::window( _( "The End" ) ) {
        }
    protected:
        void draw_controls() override;
};

static const ascii_art_id ascii_art_ascii_tombstone( "ascii_tombstone" );

std::string end_screen_data::draw_end_screen_ui( bool actually_dead )
{
    ( void )actually_dead;
    input_context ctxt;
    ctxt.register_action( "TEXT.CONFIRM" );
    ctxt.set_timeout( 50 );
    end_screen_ui_impl p_impl;

    while( true ) {
        ui_manager::redraw_invalidated();
        std::string action = ctxt.handle_input();
        if( action == "TEXT.CONFIRM" || !p_impl.get_is_open() ) {
            break;
        }
    }
    return p_impl.text;
}

void end_screen_ui_impl::draw_controls()
{
    avatar &u = get_avatar();
    ascii_art_id art = ascii_art_ascii_tombstone;
    dialogue d( get_talker_for( u ), nullptr );
    std::string input_label;
    std::vector<std::pair<std::pair<int, int>, std::string>> added_info;

    //Sort end_screens in order of decreasing priority
    std::vector<end_screen> sorted_screens = end_screen::get_all();
    std::sort( sorted_screens.begin(), sorted_screens.end(), []( end_screen const & a,
    end_screen const & b ) {
        return a.priority > b.priority;
    } );

    for( const end_screen &e_screen : sorted_screens ) {
        const std::optional<bool> platform_condition =
            cata::lua_platform::invoke_end_screen_handler( e_screen.id.str(), u );
        const bool matches = platform_condition ? *platform_condition :
                             e_screen.condition( d );
        if( matches ) {
            art = e_screen.picture_id;
            if( !e_screen.added_info.empty() ) {
                added_info = e_screen.added_info;
            }
            if( !e_screen.last_words_label.empty() ) {
                input_label = e_screen.last_words_label;
            }
            break;
        }
    }

    if( art.is_valid() ) {
        cataimgui::PushMonoFont();
        int row = 1;
        for( const std::string &line : art->picture ) {
            cataimgui::draw_colored_text( line );

            for( const std::pair<std::pair<int, int>, std::string> &info : added_info ) {
                if( row == info.first.second ) {
                    std::string translated_info = _( info.second );
                    parse_tags( translated_info, u, u );
                    ImGui::SameLine( str_width_to_pixels( info.first.first ), 0 );
                    cataimgui::draw_colored_text( translated_info );
                }
            }
            row++;
        }
        ImGui::PopFont();
    }

    if( !input_label.empty() ) {
        ImGui::NewLine();
        ImGui::AlignTextToFramePadding();
        cataimgui::draw_colored_text( _( input_label ) );
        ImGui::SameLine( str_width_to_pixels( input_label.size() + 2 ), 0 );
        ImGui::InputText( "##LAST_WORD_BOX", &text );
        ImGui::SetKeyboardFocusHere( -1 );
    }

}
