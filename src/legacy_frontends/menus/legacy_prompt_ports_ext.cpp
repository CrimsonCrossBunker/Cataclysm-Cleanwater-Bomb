#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "basecamp.h"
#include "cached_options.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "game.h"
#include "item_location.h"
#include "legacy_frontends/menus/faction_camp_ui.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "mission_companion.h"
#include "npc.h"
#include "point.h"
#include "sim/prompts/prompt_port_registry.h"
#include "translation.h"
#include "type_id.h"
#include "units.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "legacy_frontends/menus/crafting_category_bridge.h"
#include "legacy_frontends/menus/dialogue_ui_bridge.h"
#include "legacy_frontends/menus/interaction_ui_bridge.h"
#endif

namespace ccb::legacy_frontends::menus
{
namespace
{

using ccb::protocol::world_coord;
namespace sp = ccb::sim::prompts;

tripoint_bub_ms to_bub( const world_coord &wc )
{
    return tripoint_bub_ms( wc.x, wc.y, wc.z );
}

world_coord to_wc( const tripoint_bub_ms &pt )
{
    return world_coord{ pt.x(), pt.y(), pt.z() };
}

world_coord to_wc( const tripoint_abs_omt &pt )
{
    return world_coord{ pt.x(), pt.y(), pt.z() };
}

nc_color to_nc_color( const sp::ColorAttrView &c )
{
    nc_color col = nc_color::from_color_pair_index( c.color_pair_index );
    if( c.is_bold ) {
        col = col.bold();
    }
    if( c.is_blink ) {
        col = col.blink();
    }
    return col;
}

autodrive_overlay_color to_legacy_autodrive_color( const sp::AutodriveOverlayColor c )
{
    switch( c ) {
        case sp::AutodriveOverlayColor::red:
            return autodrive_overlay_color::red;
        case sp::AutodriveOverlayColor::green:
            return autodrive_overlay_color::green;
        case sp::AutodriveOverlayColor::yellow:
            return autodrive_overlay_color::yellow;
        case sp::AutodriveOverlayColor::bright_yellow:
            return autodrive_overlay_color::bright_yellow;
        case sp::AutodriveOverlayColor::cyan:
            return autodrive_overlay_color::cyan;
        case sp::AutodriveOverlayColor::white:
            return autodrive_overlay_color::white;
    }
    return autodrive_overlay_color::white;
}

void emit_drop_locations(
    const drop_locations &drops,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( !emit_selected ) {
        return;
    }
    for( const auto &entry : drops ) {
        emit_selected( entry.first, entry.second );
    }
}

class LegacyMainUiBridgeHandle final : public sp::IScopedUiGuardHandle
{
    private:
        scoped_main_ui_bridge guard_;
};

class LegacyComputerTerminalHandle final : public sp::IScopedUiGuardHandle
{
    public:
        LegacyComputerTerminalHandle(
            computer_terminal_window &win, std::function<void()> on_redraw ) :
            guard_( win, std::move( on_redraw ) ) {}

    private:
        scoped_computer_terminal_ui guard_;
};

class LegacyGameplayBridgePort final : public sp::IGameplayBridgePort
{
    public:
        void show_gameplay_progress_popup( const std::string &wait_message ) override {
            if( g != nullptr ) {
                menus::show_gameplay_progress_popup( *g, wait_message );
            }
        }
        void reset_gameplay_wait_popup() override {
            if( g != nullptr ) {
                menus::reset_gameplay_wait_popup( *g );
            }
        }
        void show_gameplay_wait_overlay( const std::string &wait_message ) override {
            if( g != nullptr ) {
                menus::show_gameplay_wait_overlay( *g, wait_message );
            }
        }
        bool is_imgui_clear_pending() override {
            return menus::is_imgui_clear_pending();
        }
        sp::ScreenDims2D gameplay_terrain_window_dims() override {
            const point dims = menus::gameplay_terrain_window_dims();
            return sp::ScreenDims2D{ dims.x, dims.y };
        }
        bool has_gameplay_pixel_minimap() override {
            return menus::has_gameplay_pixel_minimap();
        }
        void refresh_gameplay_pixel_minimap( const bool clear_before_refresh ) override {
            menus::refresh_gameplay_pixel_minimap( clear_before_refresh );
        }
        void init_curses_interface_bridge() override {
            menus::init_curses_interface_bridge();
        }
        void shutdown_curses_interface_bridge() override {
            menus::shutdown_curses_interface_bridge();
        }
        void set_curses_cursor_visibility_bridge( const int visibility ) override {
            menus::set_curses_cursor_visibility_bridge( visibility );
        }
        void refresh_frontend_invalidated_bridge() override {
            menus::refresh_frontend_invalidated_bridge();
        }
        void initialize_imgui_frontend_bridge() override {
            menus::initialize_imgui_frontend_bridge();
        }
        bool has_curses_screen_bridge() override {
            return menus::has_curses_screen_bridge();
        }
        bool supports_256_colors_bridge() override {
            return menus::supports_256_colors_bridge();
        }
        void init_curses_color_pairs_bridge() override {
            menus::init_curses_color_pairs_bridge();
        }
        void set_imgui_alloced_pair_count_bridge( const int count ) override {
            menus::set_imgui_alloced_pair_count_bridge( count );
        }
        void reset_imgui_client_bridge() override {
            menus::reset_imgui_client_bridge();
        }
        void prime_imgui_frame_bridge() override {
            menus::prime_imgui_frame_bridge();
        }
        bool show_debug_error_prompt_ui(
            const std::string &formatted_report,
            const std::string &error_message,
            const std::string &instructions ) override {
            return menus::show_debug_error_prompt_ui(
                       formatted_report, error_message, instructions );
        }
        int autodrive_overlay_color_code( const sp::AutodriveOverlayColor c ) override {
            return menus::autodrive_overlay_color_code( to_legacy_autodrive_color( c ) );
        }
        void show_blood_test_results(
            const std::vector<std::string> &effect_descriptions,
            const std::vector<sp::ColorAttrView> &colors ) override {
            std::vector<nc_color> nc_colors;
            nc_colors.reserve( colors.size() );
            for( const sp::ColorAttrView &c : colors ) {
                nc_colors.push_back( to_nc_color( c ) );
            }
            menus::show_blood_test_results( effect_descriptions, nc_colors );
        }
        void show_auto_pickup_rule_matches_ui(
            const std::string &rule_str,
            const std::vector<std::string> &matching_items ) override {
            menus::show_auto_pickup_rule_matches_ui( rule_str, matching_items );
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_main_ui_bridge() override {
            return std::make_unique<LegacyMainUiBridgeHandle>();
        }
        std::unique_ptr<sp::IScopedUiGuardHandle> make_computer_terminal_ui(
            const sp::ComputerTerminalSessionId session_id,
            std::function<void()> on_redraw ) override {
            computer_terminal_window *const win = lookup_legacy_terminal_window( session_id );
            if( win == nullptr ) {
                return nullptr;
            }
            return std::make_unique<LegacyComputerTerminalHandle>(
                       *win, std::move( on_redraw ) );
        }
        void draw_scent_map_on_terrain(
            const scent_map &scent, const int div,
            const world_coord &center ) override {
            if( g != nullptr ) {
                menus::draw_scent_map_on_terrain( *g, scent, div, to_bub( center ) );
            }
        }
        void draw_terrain_printz(
            const sp::ScreenPos2D &p, const sp::ColorAttrView &fg,
            const std::string &text ) override {
            if( g != nullptr ) {
                menus::draw_terrain_printz(
                    *g, point( p.col, p.row ), to_nc_color( fg ), text );
            }
        }
        void draw_terrain_putch(
            const sp::ScreenPos2D &p, const sp::ColorAttrView &fg,
            const int ch ) override {
            if( g != nullptr ) {
                menus::draw_terrain_putch( *g, point( p.col, p.row ), to_nc_color( fg ), ch );
            }
        }
        void draw_terrain_putch(
            const sp::ScreenPos2D &p, const sp::ColorAttrView &fg,
            const std::string &ch ) override {
            if( g != nullptr ) {
                menus::draw_terrain_putch( *g, point( p.col, p.row ), to_nc_color( fg ), ch );
            }
        }
        void draw_terrain_creature_2d(
            const Creature &critter, const sp::ScreenPos2D &origin,
            const bool inverted ) override {
            if( g != nullptr ) {
                menus::draw_terrain_creature(
                    *g, critter, point_bub_ms( origin.col, origin.row ), inverted );
            }
        }
        void draw_terrain_creature_3d(
            const Creature &critter, const world_coord &origin,
            const bool inverted ) override {
            if( g != nullptr ) {
                menus::draw_terrain_creature( *g, critter, to_bub( origin ), inverted );
            }
        }
        void draw_terrain_highlight_tile(
            const map &here, const world_coord &p,
            const std::optional<world_coord> &center ) override {
            if( g == nullptr ) {
                return;
            }
            std::optional<tripoint_bub_ms> legacy_center;
            if( center.has_value() ) {
                legacy_center = to_bub( *center );
            }
            menus::draw_terrain_highlight_tile( *g, here, to_bub( p ), legacy_center );
        }
};

class LegacyCampMissionPromptPort final : public sp::ICampMissionPromptPort
{
    public:
        std::string select_camp_option_by_id(
            const std::vector<std::pair<std::string, std::string>> &id_and_labels,
            const std::string &option ) override {
            std::map<recipe_id, translation> pos_options;
            for( const auto &entry : id_and_labels ) {
                pos_options.emplace( recipe_id( entry.first ), no_translation( entry.second ) );
            }
            const recipe_id sel = base_camps::select_camp_option( pos_options, option );
            return sel.is_null() ? std::string() : sel.str();
        }
        int choose_camp_crafter(
            const std::vector<const npc *> &assigned_npcs,
            const recipe &making ) override {
            return menus::choose_camp_crafter_ui( assigned_npcs, making );
        }
        bool negotiate_camp_recruit_offer(
            const basecamp &camp,
            const npc &recruit,
            int &appeal,
            int &food_desire ) override {
            return menus::negotiate_recruit_offer_ui( camp, recruit, appeal, food_desire );
        }
        void select_basecamp_equipment_into(
            const basecamp &camp,
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            const std::string &column_title,
            const std::string &msg_empty,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            emit_drop_locations(
                menus::select_basecamp_equipment( camp, filter, title, column_title, msg_empty ),
                emit_selected );
        }
        void select_give_basecamp_equipment_into(
            basecamp &camp,
            Character *const pc,
            const std::function<bool( const item_location & )> &filter,
            const std::string &msg,
            const std::string &title,
            std::int64_t &total_volume_ml,
            std::int64_t &total_mass_gram,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            units::volume vol;
            units::mass mass;
            const drop_locations chosen = menus::select_give_basecamp_equipment(
                                              camp, pc, filter, msg, title, vol, mass );
            total_volume_ml = static_cast<std::int64_t>( units::to_milliliter( vol ) );
            total_mass_gram = static_cast<std::int64_t>( units::to_gram( mass ) );
            emit_drop_locations( chosen, emit_selected );
        }
        void select_get_basecamp_equipment_into(
            basecamp &camp,
            tinymap *const target_bay,
            const world_coord &target_omt_ms,
            Character *const pc,
            const std::function<bool( const item_location & )> &filter,
            const std::string &msg,
            const std::string &title,
            std::int64_t &total_volume_ml,
            std::int64_t &total_mass_gram,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
            units::volume vol;
            units::mass mass;
            const drop_locations chosen = menus::select_get_basecamp_equipment(
                                              camp, target_bay,
                                              tripoint_omt_ms(
                                                  target_omt_ms.x, target_omt_ms.y,
                                                  target_omt_ms.z ),
                                              pc, filter, msg, title, vol, mass );
            total_volume_ml = static_cast<std::int64_t>( units::to_milliliter( vol ) );
            total_mass_gram = static_cast<std::int64_t>( units::to_gram( mass ) );
            emit_drop_locations( chosen, emit_selected );
        }
        void run_basecamp_player_eats_meal( basecamp &camp ) override {
            camp.player_eats_meal();
        }
        void run_basecamp_worker_assignment_ui( basecamp &camp ) override {
            camp.worker_assignment_ui();
        }
        void run_basecamp_job_assignment_ui( basecamp &camp ) override {
            camp.job_assignment_ui();
        }
        bool display_and_choose_mission_opts(
            mission_data &mission_key,
            const world_coord &omt_pos,
            const std::string &role_id,
            const std::string &title ) override {
            return talk_function::display_and_choose_opts(
                       mission_key, tripoint_abs_omt( omt_pos.x, omt_pos.y, omt_pos.z ),
                       role_id, title );
        }
        std::optional<int> companion_choose_by_skills(
            const std::vector<std::pair<std::string, int>> &required_skill_ids,
            const bool silent_failure ) override {
            std::map<skill_id, int> req;
            for( const auto &entry : required_skill_ids ) {
                req.emplace( skill_id( entry.first ), entry.second );
            }
            const npc_ptr chosen = talk_function::companion_choose( req, silent_failure );
            if( !chosen ) {
                return std::nullopt;
            }
            return chosen->getID().get_value();
        }
};

class LegacyScriptingPromptPort final : public sp::IScriptingPromptPort
{
    public:
        std::optional<world_coord> choose_scripting_map_square(
            const world_coord &center,
            const std::string &message,
            const bool allow_vertical ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return std::nullopt;
            }
            const std::optional<tripoint_bub_ms> picked =
                cata::lua_platform::choose_map_square_ui(
                    to_bub( center ), message, allow_vertical );
            return picked ? std::optional<world_coord>( to_wc( *picked ) ) : std::nullopt;
#else
            ( void )center;
            ( void )message;
            ( void )allow_vertical;
            return std::nullopt;
#endif
        }
        std::optional<world_coord> choose_scripting_visible_map_square(
            const std::string &message, const int range ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return std::nullopt;
            }
            const std::optional<tripoint_bub_ms> picked =
                cata::lua_platform::choose_visible_map_square_ui( message, range );
            return picked ? std::optional<world_coord>( to_wc( *picked ) ) : std::nullopt;
#else
            ( void )message;
            ( void )range;
            return std::nullopt;
#endif
        }
        std::optional<std::pair<world_coord, world_coord>> choose_scripting_area(
                    const world_coord &center,
                    const std::string &message,
                    const bool allow_vertical ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return std::nullopt;
            }
            const std::optional<std::pair<tripoint_bub_ms, tripoint_bub_ms>> area =
                cata::lua_platform::choose_area_ui( to_bub( center ), message, allow_vertical );
            if( !area ) {
                return std::nullopt;
            }
            return std::make_pair( to_wc( area->first ), to_wc( area->second ) );
#else
            ( void )center;
            ( void )message;
            ( void )allow_vertical;
            return std::nullopt;
#endif
        }
        std::optional<world_coord> choose_scripting_overmap_point(
            const std::string &message,
            const world_coord &center,
            const std::optional<int> &distance ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return std::nullopt;
            }
            const std::optional<tripoint_abs_omt> picked =
                cata::lua_platform::choose_overmap_point_ui(
                    message, tripoint_abs_omt( center.x, center.y, center.z ), distance );
            return picked ? std::optional<world_coord>( to_wc( *picked ) ) : std::nullopt;
#else
            ( void )message;
            ( void )center;
            ( void )distance;
            return std::nullopt;
#endif
        }
        bool confirm_scripting_interaction(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::confirm_interaction_ui( message );
#else
            ( void )source;
            ( void )message;
            return false;
#endif
        }
        std::optional<std::string> prompt_scripting_text_input(
            const char *const source, const sp::PromptTextInputConfig &spec ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            const std::string &title = spec.label.empty() ? spec.title : spec.label;
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return cata::lua_platform::prompt_interaction_text_headless_ui(
                           title, spec.default_value );
            }
            cata::lua_platform::prepared_text_input_spec legacy_spec;
            legacy_spec.width = spec.width;
            legacy_spec.default_text = spec.default_value;
            legacy_spec.label = title;
            legacy_spec.description = spec.description;
            legacy_spec.identifier = spec.identifier;
            const auto [entered, accepted] =
                cata::lua_platform::run_text_input_popup_ui( legacy_spec );
            return accepted ? std::optional<std::string>( entered ) : std::nullopt;
#else
            ( void )source;
            ( void )spec;
            return std::nullopt;
#endif
        }
        std::optional<int> prompt_scripting_number_input(
            const char *const source, const std::string &description,
            const int default_value ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return cata::lua_platform::prompt_interaction_number_headless_ui(
                           description, default_value );
            }
            const auto [entered, accepted] =
                cata::lua_platform::run_number_input_popup_ui( description, default_value );
            return accepted ? std::optional<int>( entered ) : std::nullopt;
#else
            ( void )source;
            ( void )description;
            ( void )default_value;
            return std::nullopt;
#endif
        }
        int choose_scripting_menu(
            const char *const source,
            const sp::PromptMenuConfig &config,
            const std::vector<sp::PromptMenuOption> &options ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            if( test_mode ) {
                return sp::detail::non_interactive_menu_fallback( config, options );
            }
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                std::vector<cata::lua_platform::prepared_interaction_choice> choices;
                choices.reserve( options.size() );
                for( const sp::PromptMenuOption &opt : options ) {
                    choices.push_back( cata::lua_platform::prepared_interaction_choice{
                        opt.id, opt.label, opt.desc, opt.enabled,
                        opt.hotkey >= 0 ? std::optional<int>( opt.hotkey ) : std::nullopt
                    } );
                }
                const std::string &title = config.title.empty() ? config.text : config.title;
                const std::optional<int> chosen =
                    cata::lua_platform::prompt_interaction_choose_headless_ui(
                        title, choices, config.allow_cancel );
                if( chosen.has_value() && *chosen >= 0 &&
                    static_cast<std::size_t>( *chosen ) < options.size() &&
                    options[static_cast<std::size_t>( *chosen )].enabled ) {
                    return options[static_cast<std::size_t>( *chosen )].retval;
                }
                return sp::PROMPT_CANCEL;
            }
            cata::lua_platform::prepared_interaction_menu_spec spec;
            spec.title = config.title.empty() ? config.text : config.title;
            spec.allow_cancel = config.allow_cancel;
            spec.highlight_disabled = config.hilight_disabled;
            spec.desc_enabled = config.desc_enabled;
            spec.choices.reserve( options.size() );
            for( const sp::PromptMenuOption &opt : options ) {
                spec.choices.push_back( cata::lua_platform::prepared_interaction_choice{
                    opt.id, opt.label, opt.desc, opt.enabled,
                    opt.hotkey >= 0 ? std::optional<int>( opt.hotkey ) : std::nullopt
                } );
            }
            const int chosen = cata::lua_platform::run_interaction_menu_ui( spec );
            if( chosen >= 0 && static_cast<std::size_t>( chosen ) < options.size() ) {
                return options[static_cast<std::size_t>( chosen )].retval;
            }
            return sp::PROMPT_CANCEL;
#else
            ( void )source;
            ( void )config;
            ( void )options;
            return sp::PROMPT_CANCEL;
#endif
        }
        int choose_scripting_simple_menu(
            const char *const source, const std::string &title,
            const std::vector<std::string> &labels, const bool allow_cancel ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::choose_simple_menu_ui( title, labels, allow_cancel );
#else
            ( void )source;
            ( void )title;
            ( void )labels;
            ( void )allow_cancel;
            return sp::PROMPT_CANCEL;
#endif
        }
        void notify_scripting_popup(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            cata::lua_platform::notify_interaction_popup_ui( source, message );
#else
            ( void )source;
            ( void )message;
#endif
        }
        void choose_scripting_inventory_item_into(
            Character &who,
            const std::string &title,
            const std::function<bool( const item_location & )> &filter,
            item_location &out_selected ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return;
            }
            out_selected = cata::lua_platform::choose_inventory_item_ui( who, title, filter );
#else
            ( void )who;
            ( void )title;
            ( void )filter;
            ( void )out_selected;
#endif
        }
        void choose_scripting_inventory_items_into(
            Character &who,
            const std::string &title,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return;
            }
            emit_drop_locations(
                cata::lua_platform::choose_inventory_items_ui( who, title, filter ),
                emit_selected );
#else
            ( void )who;
            ( void )title;
            ( void )filter;
            ( void )emit_selected;
#endif
        }
        void choose_scripting_map_inventory_items_into(
            Character &who,
            const std::string &title,
            const std::vector<world_coord> &positions,
            const bool accessible,
            const bool multiple,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            if( cata::lua_platform::is_interaction_prompt_headless() ) {
                return;
            }
            std::vector<tripoint_bub_ms> pts;
            pts.reserve( positions.size() );
            for( const world_coord &wc : positions ) {
                pts.push_back( to_bub( wc ) );
            }
            emit_drop_locations(
                cata::lua_platform::choose_map_inventory_items_ui(
                    who, title, pts, accessible, multiple, filter ),
                emit_selected );
#else
            ( void )who;
            ( void )title;
            ( void )positions;
            ( void )accessible;
            ( void )multiple;
            ( void )filter;
            ( void )emit_selected;
#endif
        }
        void canvas_draw_rect_ui(
            const float x, const float y, const float w, const float h,
            const float r, const float g, const float b, const float a ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            cata::lua_platform::canvas_draw_rect_ui( x, y, w, h, r, g, b, a );
#else
            ( void )x;
            ( void )y;
            ( void )w;
            ( void )h;
            ( void )r;
            ( void )g;
            ( void )b;
            ( void )a;
#endif
        }
        void canvas_draw_text_ui(
            const float x, const float y, const std::string &value,
            const float r, const float g, const float b, const float a ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            cata::lua_platform::canvas_draw_text_ui( x, y, value, r, g, b, a );
#else
            ( void )x;
            ( void )y;
            ( void )value;
            ( void )r;
            ( void )g;
            ( void )b;
            ( void )a;
#endif
        }
        bool canvas_draw_sprite_ui(
            const std::string &id, const float x, const float y,
            const float w, const float h ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            return cata::lua_platform::canvas_draw_sprite_ui( id, x, y, w, h );
#else
            ( void )id;
            ( void )x;
            ( void )y;
            ( void )w;
            ( void )h;
            return false;
#endif
        }
        bool canvas_draw_button_ui(
            const std::string &id, const std::string &label,
            const float x, const float y, const float w, const float h,
            const bool request_focus ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            return cata::lua_platform::canvas_draw_button_ui(
                       id, label, x, y, w, h, request_focus );
#else
            ( void )id;
            ( void )label;
            ( void )x;
            ( void )y;
            ( void )w;
            ( void )h;
            ( void )request_focus;
            return false;
#endif
        }
        bool canvas_ui_available() override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            return cata::lua_platform::canvas_ui_available();
#else
            return false;
#endif
        }
        bool run_platform_canvas_window_ui(
            const std::string &title,
            const int width,
            const int height,
            const bool allow_quit,
            const std::string &music_asset,
            const sp::ScriptingCanvasFrameCallback &on_frame ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            const cata::lua_platform::canvas_frame_callback adapter =
                [&on_frame]( const cata::lua_platform::canvas_frame_params & p,
            bool & keep_open, std::string & err ) {
                if( on_frame ) {
                    const sp::ScriptingCanvasFrameParams sp_params{
                        p.width, p.height, p.elapsed_ms, p.delta_ms,
                        p.origin_x, p.origin_y, p.scale
                    };
                    on_frame( sp_params, keep_open, err );
                }
            };
            return cata::lua_platform::run_platform_canvas_window_ui(
                       title, width, height, allow_quit, music_asset, adapter );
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
        void presentation_notice_ui(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            cata::lua_platform::presentation_notice_ui( message );
#else
            ( void )source;
            ( void )message;
#endif
        }
        int presentation_notice_any_key_ui(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::presentation_notice_any_key_ui( message );
#else
            ( void )source;
            ( void )message;
            return 0;
#endif
        }
        int presentation_notice_top_ui(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::presentation_notice_top_ui( message );
#else
            ( void )source;
            ( void )message;
            return 0;
#endif
        }
        int presentation_notice_large_ui(
            const char *const source, const std::string &message ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::presentation_notice_large_ui( message );
#else
            ( void )source;
            ( void )message;
            return 0;
#endif
        }
        bool presentation_confirm_ui(
            const char *const source, const std::string &question ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::presentation_confirm_ui( question );
#else
            ( void )source;
            ( void )question;
            return false;
#endif
        }
        int presentation_choose_ui(
            const char *const source,
            const std::string &prompt,
            const std::vector<sp::ScriptingPresentationChoice> &choices ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            std::vector<cata::lua_platform::presentation_choice_ui_entry> legacy_choices;
            legacy_choices.reserve( choices.size() );
            for( const sp::ScriptingPresentationChoice &c : choices ) {
                cata::lua_platform::presentation_choice_ui_entry dst;
                dst.id = c.id;
                dst.label = c.label;
                dst.description = c.description;
                dst.enabled = c.enabled;
                if( c.position.has_value() ) {
                    dst.position = to_bub( *c.position );
                }
                legacy_choices.push_back( std::move( dst ) );
            }
            return cata::lua_platform::presentation_choose_ui( prompt, legacy_choices );
#else
            ( void )source;
            ( void )prompt;
            ( void )choices;
            return -1;
#endif
        }
        std::optional<std::string> presentation_input_text_ui(
            const char *const source,
            const std::string &prompt,
            const std::string &initial,
            const std::string &description,
            const int width,
            const int maximum,
            const bool only_digits ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            ( void )source;
            return cata::lua_platform::presentation_input_text_ui(
                       prompt, initial, description, width, maximum, only_digits );
#else
            ( void )source;
            ( void )prompt;
            ( void )initial;
            ( void )description;
            ( void )width;
            ( void )maximum;
            ( void )only_digits;
            return std::nullopt;
#endif
        }
        std::vector<const recipe *> recipes_from_category_by_id(
            const recipe_subset &available_recipes,
            const std::string &cat_id,
            const std::string &subcat ) override {
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
            return cata::lua_platform::recipes_from_category_bridge(
                       available_recipes, crafting_category_id( cat_id ), subcat );
#else
            ( void )available_recipes;
            ( void )cat_id;
            ( void )subcat;
            return {};
#endif
        }
};

LegacyGameplayBridgePort gameplay_bridge_port_instance;
LegacyCampMissionPromptPort camp_mission_port_instance;
LegacyScriptingPromptPort scripting_port_instance;

} // namespace

void register_legacy_prompt_ports_ext() noexcept
{
    sp::register_gameplay_bridge_port( &gameplay_bridge_port_instance );
    sp::register_camp_mission_prompt_port( &camp_mission_port_instance );
    sp::register_scripting_prompt_port( &scripting_port_instance );
}

} // namespace ccb::legacy_frontends::menus
