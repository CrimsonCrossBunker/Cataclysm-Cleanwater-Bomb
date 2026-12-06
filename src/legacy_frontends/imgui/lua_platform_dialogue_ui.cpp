#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "legacy_frontends/menus/dialogue_ui_bridge.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "scripting/lua_platform/lua_platform_canvas.h"
#include "legacy_frontends/audio/music.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "domains/systems/sounds.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/uilist.h"

#if defined(TILES)
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "imgui/imgui.h"
    #include "legacy_frontends/input/input_context.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/menus/ui_manager.h"
#endif

namespace cata::lua_platform
{

void canvas_draw_rect_ui( const float screen_x, const float screen_y,
                          const float screen_w, const float screen_h,
                          const float r, const float g, const float b, const float a )
{
#if defined(TILES)
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2( screen_x, screen_y ),
        ImVec2( screen_x + screen_w, screen_y + screen_h ),
        ImGui::ColorConvertFloat4ToU32( ImVec4( r, g, b, a ) ) );
#else
    ( void )screen_x;
    ( void )screen_y;
    ( void )screen_w;
    ( void )screen_h;
    ( void )r;
    ( void )g;
    ( void )b;
    ( void )a;
#endif
}

void canvas_draw_text_ui( const float screen_x, const float screen_y,
                          const std::string &value,
                          const float r, const float g, const float b, const float a )
{
#if defined(TILES)
    ImGui::GetWindowDrawList()->AddText(
        ImVec2( screen_x, screen_y ),
        ImGui::ColorConvertFloat4ToU32( ImVec4( r, g, b, a ) ), value.c_str() );
#else
    ( void )screen_x;
    ( void )screen_y;
    ( void )value;
    ( void )r;
    ( void )g;
    ( void )b;
    ( void )a;
#endif
}

bool canvas_draw_sprite_ui( const std::string &id,
                            const float screen_x, const float screen_y,
                            const float screen_w, const float screen_h )
{
#if defined(TILES)
    const texture *sprite = tilecontext ? tilecontext->ui_sprite( id ) : nullptr;
    if( !sprite || !sprite->get_texture_ptr() ) {
        return false;
    }
    SDL_Texture *tex = sprite->get_texture_ptr().get();
    float atlas_width = 0;
    float atlas_height = 0;
    SDL_GetTextureSize( tex, &atlas_width, &atlas_height );
    if( atlas_width <= 0 || atlas_height <= 0 ) {
        return false;
    }
    const SDL_Rect &source = sprite->get_source_rect();
    ImGui::GetWindowDrawList()->AddImage( reinterpret_cast<ImTextureID>( tex ),
                                          ImVec2( screen_x, screen_y ),
                                          ImVec2( screen_x + screen_w, screen_y + screen_h ),
                                          ImVec2( static_cast<float>( source.x ) / atlas_width,
                                                  static_cast<float>( source.y ) / atlas_height ),
                                          ImVec2( static_cast<float>( source.x + source.w ) / atlas_width,
                                                  static_cast<float>( source.y + source.h ) / atlas_height ) );
    return true;
#else
    ( void )id;
    ( void )screen_x;
    ( void )screen_y;
    ( void )screen_w;
    ( void )screen_h;
    return false;
#endif
}

bool canvas_draw_button_ui( const std::string &id, const std::string &label,
                            const float screen_x, const float screen_y,
                            const float screen_w, const float screen_h,
                            const bool request_focus )
{
#if defined(TILES)
    ImGui::SetCursorScreenPos( ImVec2( screen_x, screen_y ) );
    if( request_focus ) {
        ImGui::SetKeyboardFocusHere();
    }
    const bool clicked = ImGui::Button( ( label + "###" + id ).c_str(),
                                        ImVec2( screen_w, screen_h ) );
    return clicked && !cataimgui::interaction_suppressed();
#else
    ( void )id;
    ( void )label;
    ( void )screen_x;
    ( void )screen_y;
    ( void )screen_w;
    ( void )screen_h;
    ( void )request_focus;
    return false;
#endif
}

bool canvas_ui_available()
{
#if defined(TILES)
    return tilecontext && ImGui::GetCurrentContext();
#else
    return false;
#endif
}

#if defined(TILES)
namespace
{

class canvas_music_scope
{
    public:
        explicit canvas_music_scope( const std::string &file ) {
            if( file.empty() ) {
                return;
            }
            static std::uint64_t sequence = 0;
            id_ = "ccb_platform_canvas_music_" + std::to_string( ++sequence );
            previous_ = sfx::playlist_registry_get( id_ );
            resume_ = music::get_music_id_string();
            sfx::playlist_definition playlist;
            playlist.id = id_;
            playlist.entries.push_back( { file, 100, true } );
            sfx::playlist_registry_set( playlist );
            ::set_temporary_music( id_ );
        }
        ~canvas_music_scope() {
            if( id_.empty() ) {
                return;
            }
            ::clear_temporary_music();
            if( previous_ ) {
                sfx::playlist_registry_set( *previous_ );
            } else {
                sfx::playlist_registry_erase( id_ );
            }
            ::play_music( resume_ );
        }
        canvas_music_scope( const canvas_music_scope & ) = delete;
        canvas_music_scope &operator=( const canvas_music_scope & ) = delete;
    private:
        std::string id_;
        std::string resume_;
        std::optional<sfx::playlist_definition> previous_;
};

class platform_canvas_window : public cataimgui::window
{
    public:
        platform_canvas_window( const std::string &title,
                                const int width, const int height, const bool allow_quit,
                                const canvas_frame_callback &on_frame ) :
            cataimgui::window( title + "###ccb_platform_canvas",
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
                               ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                               ( allow_quit ? 0 : ImGuiWindowFlags_NoTitleBar ) ),
            on_frame_( on_frame ), width_( width ), height_( height ), allow_quit_( allow_quit ) {
            set_redraw_underlay( false );
        }

        void run() {
            input_context input( "CCB_PLATFORM_CANVAS" );
            input.register_action( "ANY_INPUT" );
            input.register_action( "QUIT" );
            started_ = previous_ = std::chrono::steady_clock::now();
            while( get_is_open() ) {
                ui_manager::redraw();
                if( !get_is_open() ) {
                    break;
                }
                const std::string action = input.handle_input( 33 );
                if( allow_quit_ && action == "QUIT" ) {
                    is_open = false;
                }
            }
            if( !error_.empty() ) {
                throw std::runtime_error( "Platform canvas callback failed: " + error_ );
            }
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const ImVec2 screen = ImGui::GetIO().DisplaySize;
            const float scale = std::min( { 1.0F,
                                            std::max( 1.0F, screen.x - 48 ) / width_,
                                            std::max( 1.0F, screen.y - 72 ) / height_ } );
            return { -1.0F, -1.0F, width_ *scale + 32, height_ *scale + 56 };
        }

        void draw_controls() override {
            if( !is_open ) {
                return;
            }
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const ImVec2 available = ImGui::GetContentRegionAvail();
            const float scale = std::min( { 1.0F, std::max( 1.0F, available.x ) / width_,
                                            std::max( 1.0F, available.y ) / height_ } );
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            const std::chrono::milliseconds::rep elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - started_ ).count();
            const std::chrono::milliseconds::rep delta =
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - previous_ ).count();
            previous_ = now;
            const canvas_frame_params params{
                width_, height_, elapsed, std::min<std::int64_t>( delta, 250 ),
                origin.x, origin.y, scale
            };
            cataimgui::PushGuiFontScaled( scale );
            ImGui::PushClipRect( origin, ImVec2( origin.x + width_ * scale,
                                                 origin.y + height_ * scale ), true );
            const on_out_of_scope cleanup( [&]() {
                ImGui::PopClipRect();
                cataimgui::PopGuiFontScaled();
            } );
            bool keep_open = true;
            std::string error;
            on_frame_( params, keep_open, error );
            if( !error.empty() ) {
                error_ = std::move( error );
                is_open = false;
            } else if( !keep_open ) {
                is_open = false;
            }
            // Establish a real layout item after absolute-positioned controls.
            ImGui::SetCursorScreenPos( origin );
            ImGui::Dummy( ImVec2( width_ * scale, height_ * scale ) );
        }

    private:
        const canvas_frame_callback &on_frame_;
        int width_;
        int height_;
        bool allow_quit_;
        std::chrono::steady_clock::time_point started_;
        std::chrono::steady_clock::time_point previous_;
        std::string error_;
};

} // namespace
#endif

bool run_platform_canvas_window_ui(
    const std::string &title, const int width, const int height, const bool allow_quit,
    const std::string &music_asset, const canvas_frame_callback &on_frame )
{
#if defined(TILES)
    if( !tilecontext || !ImGui::GetCurrentContext() ) {
        return false;
    }
    const canvas_music_scope music_scope( music_asset );
    platform_canvas_window window( title, width, height, allow_quit, on_frame );
    window.run();
    return true;
#else
    ( void )title;
    ( void )width;
    ( void )height;
    ( void )allow_quit;
    ( void )music_asset;
    ( void )on_frame;
    return false;
#endif
}

bool is_presentation_headless()
{
    return ccb::core::has_active_ui_prompt_hook();
}

void notify_dialogue_popup_ui( const char *source, const std::string &message )
{
    if( ccb::core::try_headless_notify_popup( source, message ) ) {
        return;
    }
    ::popup( "%s", message );
}

void presentation_notice_ui( const std::string &message )
{
    if( ccb::core::try_headless_notify_popup(
            "lua_platform_runtime_dialogue::notice", message ) ) {
        return;
    }
    ::popup( message );
}

int presentation_notice_any_key_ui( const std::string &message )
{
    if( ccb::core::try_headless_notify_popup(
            "lua_platform_runtime_dialogue::notice_any_key", message ) ) {
        return UNKNOWN_UNICODE;
    }
    return ::popup( message, PF_GET_KEY );
}

int presentation_notice_top_ui( const std::string &message )
{
    if( ccb::core::try_headless_notify_popup(
            "lua_platform_runtime_dialogue::notice_top", message ) ) {
        return UNKNOWN_UNICODE;
    }
    return ::popup( message, PF_ON_TOP );
}

int presentation_notice_large_ui( const std::string &message )
{
    if( ccb::core::try_headless_notify_popup(
            "lua_platform_runtime_dialogue::notice_large", message ) ) {
        return UNKNOWN_UNICODE;
    }
    return ::popup( message, PF_FULLSCREEN );
}

bool presentation_confirm_ui( const std::string &question )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "lua_platform_runtime_dialogue::confirm", question ) ) {
        return *ans;
    }
    return query_yn( question );
}

int presentation_choose_ui(
    const std::string &prompt, const std::vector<presentation_choice_ui_entry> &choices )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( choices.size() );
        for( std::size_t index = 0; index < choices.size(); ++index ) {
            options.push_back( {
                static_cast<int>( index ),
                choices[index].id,
                choices[index].label,
                choices[index].enabled
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "lua_platform_runtime_dialogue::choose", prompt, options, true ) ) {
            if( *chosen >= 0 && static_cast<std::size_t>( *chosen ) < choices.size() &&
                choices[static_cast<std::size_t>( *chosen )].enabled ) {
                return *chosen;
            }
        }
        return -1;
    }
    std::vector<tripoint_bub_ms> locations;
    for( const presentation_choice_ui_entry &choice : choices ) {
        if( choice.position ) {
            locations.push_back( *choice.position );
        }
    }
    // Callback owns the highlighted scene point for the entire modal query.
    std::unique_ptr<pointmenu_cb> map_callback;
    if( !locations.empty() ) {
        map_callback = std::make_unique<pointmenu_cb>( locations );
    }
    uilist menu;
    menu.callback = map_callback.get();
    menu.text = prompt;
    menu.desc_enabled = std::any_of( choices.begin(), choices.end(),
    []( const presentation_choice_ui_entry & choice ) {
        return !choice.description.empty();
    } );
    for( std::size_t index = 0; index < choices.size(); ++index ) {
        menu.addentry_desc( static_cast<int>( index ), choices[index].enabled,
                            MENU_AUTOASSIGN, choices[index].label,
                            choices[index].description );
    }
    menu.query();
    if( menu.ret < 0 || static_cast<std::size_t>( menu.ret ) >= choices.size() ) {
        return -1;
    }
    return menu.ret;
}

std::optional<std::string> presentation_input_text_ui(
    const std::string &prompt, const std::string &initial,
    const std::string &description, const int width, const int maximum, const bool only_digits )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input(
                   "lua_platform_runtime_dialogue::input_text", prompt, initial );
    }
    string_input_popup popup;
    popup.title( prompt ).text( initial ).description( description )
         .width( width ).max_length( maximum )
         .only_digits( only_digits );
    popup.query();
    if( popup.canceled() ) {
        return std::nullopt;
    }
    return popup.text();
}

} // namespace cata::lua_platform

#endif
