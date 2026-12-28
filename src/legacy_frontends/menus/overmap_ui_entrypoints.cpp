#include "domains/worldgen/overmap_ui.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/overmap_travel_path.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/overmap_sidebar_ui.h"
#include "legacy_frontends/menus/overmap_ui_helpers.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/uistate.h"

namespace
{
void refresh_player_overmap_route_on_open()
{
    avatar &player_character = get_avatar();
    ccb::domains::worldgen::refresh_overmap_travel_preview_path(
        player_character,
        ccb::domains::worldgen::is_controlling_vehicle_for_overmap_travel( player_character ) );
}

class teleporter_callback : public uilist_callback
{
    private:
        std::map<int, tripoint_abs_omt> index_pairs;
    public:
        explicit teleporter_callback( std::map<int, tripoint_abs_omt> &ip ) : index_pairs( ip ) {}
        float desired_extra_space_right() override {
            return 33 * ImGui::CalcTextSize( "X" ).x;
        }
        void refresh( uilist *menu ) override {
            ImGui::TableSetColumnIndex( 2 );
            const int entnum = menu->previewing;
            if( entnum >= 0 && static_cast<size_t>( entnum ) < index_pairs.size() ) {
                avatar &player_character = get_avatar();
                const int dist = rl_dist( player_character.pos_abs_omt(), index_pairs[entnum] );
                ImGui::Text( _( "Distance: %d %s" ), dist, index_pairs[entnum].to_string().c_str() );
                overmap_ui::draw_overmap_chunk_imgui( player_character, index_pairs[entnum], 29, 21 );
            }
        }
};
} // namespace

void ui::omap::display()
{
    refresh_player_overmap_route_on_open();
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = debug_mode;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::look_around_map( tripoint_abs_ms starting_pos )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    std::tie( g->overmap_data.origin_pos,
              g->overmap_data.origin_remainder ) = project_remain<coords::omt>( starting_pos );
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_npc_path( tripoint_abs_omt starting_pos,
                                 const std::vector<tripoint_abs_omt> &display_path )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = starting_pos;
    g->overmap_data.display_path = display_path;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_hordes()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_debug_mongroup = true;
    sync_overmap_ui_to_world_runtime( g->runtime() );
    overmap_ui::display();
    uistate.overmap_debug_mongroup = false;
    sync_overmap_ui_to_world_runtime( g->runtime() );
}

void ui::omap::display_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_debug_weather = true;
    sync_overmap_ui_to_world_runtime( g->runtime() );
    overmap_ui::display();
    uistate.overmap_debug_weather = false;
    sync_overmap_ui_to_world_runtime( g->runtime() );
}

void ui::omap::display_visible_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_visible_weather = true;
    overmap_ui::display();
    uistate.overmap_visible_weather = false;
}

void ui::omap::display_scents()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_scent = true;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_editor()
{
    refresh_player_overmap_route_on_open();
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = true;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_zones( const tripoint_abs_omt &center, const tripoint_abs_omt &select,
                              const std::string &zone_name )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = center;
    g->overmap_data.select = select;
    g->overmap_data.zone_position = select;
    g->overmap_data.zone_name = zone_name;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, bool show_debug_info,
        const int distance )
{
    return choose_point( message, get_player_character().pos_abs_omt(), show_debug_info, distance );
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, const tripoint_abs_omt &origin,
        bool show_debug_info, const int distance )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.message = message;
    g->overmap_data.origin_pos = origin;
    g->overmap_data.debug_info = show_debug_info;
    g->overmap_data.distance = distance;
    overmap_ui::sync_sim_overmap_nav();
    return overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, int z, bool show_debug_info,
        const int distance )
{
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = z;
    return choose_point( message, pos, show_debug_info, distance );
}

void ui::omap::setup_cities_menu( uilist &cities_menu, std::vector<city> &cities_container )
{
    if( !get_option<bool>( "SELECT_STARTING_CITY" ) ) {
        return;
    }
    uilist_entry entry_random_city( RANDOM_CITY_ENTRY, true, '*',
                                    _( "<color_red>* Random city *</color>" ),
                                    _( "Location: <color_white>(?,?)</color>:<color_white>(?,?)</color>" ),
                                    //~ "pop" refers to population count
                                    _( "(pop <color_white>?</color>)" ) );
    cities_menu.entries.emplace_back( entry_random_city );
    cities_menu.desc_enabled = true;
    cities_menu.title = _( "Select a starting city" );
    for( const city &c : cities_container ) {
        uilist_entry entry( c.database_id, true, -1,
                            string_format( _( "%s (size: %d)" ), c.name, c.size ),
                            string_format( _( "Location: <color_white>%s</color>:<color_white>%s</color>" ),
                                           c.pos_om.to_string(), c.pos.to_string() ),
                            //~ "pop" refers to population count
                            string_format( _( "(pop <color_white>%d</color>)" ), c.population ) );
        cities_menu.entries.emplace_back( entry );
    }
}

std::optional<city> ui::omap::select_city( uilist &cities_menu,
        std::vector<city> &cities_container, bool random )
{
    if( random ) {
        return random_entry( cities_container );
    }
    cities_menu.query();
    if( cities_menu.ret == RANDOM_CITY_ENTRY ) {
        return random_entry( cities_container );
    }
    if( cities_menu.ret == UILIST_CANCEL || cities_menu.entries.size() <= 1 ) {
        return std::nullopt;
    }
    return cities_container[cities_menu.selected - 1];
}

void ui::omap::force_quit()
{
    overmap_ui::clear_generated_omts();
    g->overmap_data.ui = nullptr;
    g->overmap_data.overmap_only_auto_travel = false;
    overmap_ui::sync_sim_overmap_nav();
}

std::optional<tripoint_abs_omt> ccb::legacy_frontends::menus::choose_teleport_location_from_map(
    const std::map<tripoint_abs_omt, std::string> &known_teleporters )
{
    uilist teleport_selector;
    teleport_selector.desired_bounds = {
        -1.0,
            -1.0,
            std::max( 80, TERMX * 3 / 8 ) *ImGui::CalcTextSize( "X" ).x,
            clamp( static_cast<int>( known_teleporters.size() ), 24, TERMY * 9 / 10 ) *ImGui::GetTextLineHeightWithSpacing(),
        };

    int index = 0;
    std::map<int, tripoint_abs_omt> index_pairs;
    for( const std::pair<const tripoint_abs_omt, std::string> &gate : known_teleporters ) {
        teleport_selector.addentry( index, true, 0, gate.second );
        index_pairs.emplace( index, gate.first );
        index++;
    }
    teleporter_callback cb( index_pairs );
    teleport_selector.callback = &cb;
    teleport_selector.text = _( "Choose Translocation Location" );
    teleport_selector.query();

    if( teleport_selector.ret >= 0 ) {
        return index_pairs[teleport_selector.ret];
    }
    return std::nullopt;
}

std::optional<tripoint_abs_omt> teleporter_list::choose_teleport_location()
{
    return ccb::legacy_frontends::menus::choose_teleport_location_from_map( known_teleporters );
}
