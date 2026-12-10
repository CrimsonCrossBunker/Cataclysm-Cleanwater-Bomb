#include "domains/systems/widget.h"

#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/widget_draw.h"
#include "legacy_frontends/menus/widget_internal.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/character/pimpl.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/systems/enum_conversions.h"
#include "domains/worldgen/north_america_elevation.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

using ccb::internal::widget_split::json_flag_W_DISABLED_BY_DEFAULT;
using ccb::internal::widget_split::json_flag_W_DISABLED_WHEN_EMPTY;
using ccb::internal::widget_split::json_flag_W_DYNAMIC_HEIGHT;
using ccb::internal::widget_split::json_flag_W_NO_PADDING;
using ccb::internal::widget_split::set_height_for_widget;

int widget_custom_draw_multiline( const std::string &widget_string, const catacurses::window &w,
                                  const int margin, const int width, int row_num )
{
    std::string wgt_str = widget_string;
    size_t strpos = 0;
    while( ( strpos = wgt_str.find( '\n' ) ) != std::string::npos ) {
        trim_and_print( w, point( margin, row_num ), width, c_light_gray, wgt_str.substr( 0, strpos ) );
        wgt_str.erase( 0, strpos + 1 );
        row_num++;
    }
    trim_and_print( w, point( margin, row_num ), width, c_light_gray, wgt_str );
    row_num++;
    return row_num;
}

namespace
{

int custom_draw_func( const draw_args &args )
{
    const avatar &u = args._ava;
    const catacurses::window &w = args._win;
    widget *wgt = args.get_widget();

    const int width = catacurses::getmaxx( w );
    const int margin = 1;
    const int widt = width - 2 * margin;
    const bool disable_empty = wgt->has_flag( json_flag_W_DISABLED_WHEN_EMPTY );

    if( wgt == nullptr || width <= 0 ) {
        return 0;
    }

    int height_diff = 0;
    const bool skip_pad = wgt->has_flag( json_flag_W_NO_PADDING );

    werase( w );
    if( wgt->_style == "sidebar" ) {
        // noop
    } else if( wgt->_style == "layout" && wgt->_arrange == "rows" ) {
        std::vector<string_id<widget>> widgets = wgt->widgets( !wgt->_clauses.empty() );
        int row_num = 0;
        for( const widget_id &row_wid : widgets ) {
            widget row_widget = row_wid.obj();
            const std::string txt = row_widget.layout( u, widt, wgt->_label_width,
                                    skip_pad || row_wid->has_flag( json_flag_W_NO_PADDING ) );
            if( row_wid->has_flag( json_flag_W_DISABLED_WHEN_EMPTY ) && txt.empty() ) {
                height_diff -= row_widget._height;
            } else {
                row_num = widget_custom_draw_multiline( txt, w, margin, widt, row_num );
            }
        }
        if( wgt->has_flag( json_flag_W_DYNAMIC_HEIGHT ) ) {
            wgt->_height = row_num;
        }
        if( disable_empty && widgets.empty() ) {
            height_diff -= wgt->_height;
        }
    } else {
        const int lbl_width = wgt->_style == "layout" ? wgt->_label_width : 0;
        const std::string txt = wgt->layout( u, widt, lbl_width, skip_pad );
        if( disable_empty && txt.empty() ) {
            height_diff -= wgt->_height;
        } else {
            widget_custom_draw_multiline( txt, w, margin, widt, 0 );
        }
    }
    wnoutrefresh( w );
    return height_diff;
}

bool resolve_body_or_graphic_text( widget &w, const avatar &ava, unsigned int max_width,
                                   std::pair<std::string, nc_color> &desc,
                                   bool &apply_color, bool &update_height )
{
    const unsigned int width = w._width == 0 ? max_width : w._width;
    switch( w._var ) {
        case widget_var::body_graph:
            desc.first = display::colorized_bodygraph_text( ava, w._body_graph,
                         bodygraph_var::hp, width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        case widget_var::body_graph_temp:
            desc.first = display::colorized_bodygraph_text( ava, w._body_graph,
                         bodygraph_var::temp, width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        case widget_var::body_graph_encumb:
            desc.first = display::colorized_bodygraph_text( ava, w._body_graph,
                         bodygraph_var::encumb, width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        case widget_var::body_graph_status:
            desc.first = display::colorized_bodygraph_text( ava, w._body_graph,
                         bodygraph_var::status, width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        case widget_var::body_graph_wet:
            desc.first = display::colorized_bodygraph_text( ava, w._body_graph,
                         bodygraph_var::wet, width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        case widget_var::overmap_text:
            desc.first = display::colorized_overmap_text( ava, width, w._height );
            apply_color = false;
            return true;
        case widget_var::sundial_text:
            desc.first = display::sundial_text_color( ava, width );
            apply_color = false;
            return true;
        case widget_var::sundial_time_text:
            desc.first = display::sundial_time_text_color( ava, width );
            apply_color = false;
            return true;
        case widget_var::compass_text:
            desc.first = display::colorized_compass_text( w._direction, w._width );
            apply_color = false;
            return true;
        case widget_var::compass_legend_text:
            desc.first = display::colorized_compass_legend_text( width, w._height_max, w._height );
            update_height = true;
            apply_color = false;
            return true;
        default:
            return false;
    }
}

bool resolve_character_or_world_text( const widget &w, const avatar &ava,
                                      std::pair<std::string, nc_color> &desc,
                                      bool &apply_color )
{
    switch( w._var ) {
        case widget_var::activity_text:
            desc = display::activity_text_color( ava );
            return true;
        case widget_var::bp_armor_outer_text:
            desc.first = ava.inventory_state().worn.get_armor_display( w.only_bp() );
            apply_color = false;
            return true;
        case widget_var::carry_weight_text:
            desc = display::carry_weight_text_color( ava );
            return true;
        case widget_var::carry_weight_value:
            desc = display::carry_weight_value_color( ava );
            return true;
        case widget_var::date_text:
            desc.first = display::date_string( calendar::turn );
            return true;
        case widget_var::env_temp_text:
            desc.first = display::get_temp( ava );
            return true;
        case widget_var::faction_territory:
            desc = display::faction_text( ava );
            return true;
        case widget_var::mood_text:
            desc = display::morale_face_color( ava );
            return true;
        case widget_var::move_count_mode_text:
            desc = display::move_count_and_mode_text_color( ava );
            return true;
        case widget_var::pain_text:
            desc = display::pain_text_color( ava );
            return true;
        case widget_var::overmap_loc_text: {
            const ccb::sim::WorldRuntime *const wr =
                ava.world() != nullptr ? ava.world() : ( g != nullptr ? &g->runtime() : nullptr );
            desc.first = display::overmap_position_text( ava.pos_abs_omt(),
                         north_america::elevation_active( wr ) ?
                         std::optional<double>( north_america::occupant_altitude( get_map(), ava.pos_bub() ) ) :
                         std::nullopt );
            return true;
        }
        case widget_var::place_text:
            desc.first = display::current_position_text(
                             ava.pos_abs_omt(), ava.world() != nullptr ? *ava.world() : g->runtime() );
            return true;
        case widget_var::power_text:
            desc = display::power_text_color( ava );
            return true;
        case widget_var::power_balance_text:
            desc = display::power_balance_text_color( ava );
            return true;
        case widget_var::safe_mode_text:
            desc = display::safe_mode_text_color( false );
            return true;
        case widget_var::safe_mode_classic_text:
            desc = display::safe_mode_text_color( true );
            return true;
        case widget_var::style_text:
            desc.first = ava.progression().martial_arts_data->selected_style_name( ava );
            return true;
        case widget_var::technique_cooldowns_text:
            desc.first = ccb::domains::character::active_technique_cooldowns_text( ava );
            desc.second = c_yellow;
            return true;
        case widget_var::time_text:
            desc.first = display::time_string( ava );
            return true;
        case widget_var::veh_azimuth_text:
            desc.first = display::vehicle_azimuth_text( ava );
            return true;
        case widget_var::veh_battery_text:
            desc = display::vehicle_battery_percent_text_color( ava );
            return true;
        case widget_var::veh_cruise_text:
            desc = display::vehicle_cruise_text_color( ava );
            return true;
        case widget_var::veh_fuel_text:
            desc = display::vehicle_fuel_percent_text_color( ava );
            return true;
        case widget_var::weariness_text:
            desc = display::weariness_text_color( ava );
            return true;
        case widget_var::weary_malus_text:
            desc = display::weary_malus_text_color( ava );
            return true;
        case widget_var::snow_depth_text:
            desc = display::snow_depth_text_color( ava );
            return true;
        case widget_var::weather_text:
            desc = display::weather_text_color( ava );
            return true;
        case widget_var::wielding_text:
            desc.first = ccb::domains::character::weapname( ava, true );
            return true;
        case widget_var::wielding_simple_text:
            desc.first = ccb::domains::character::weapname_simple( ava, true );
            return true;
        case widget_var::wielding_mode_text:
            desc.first = ccb::domains::character::weapname_mode( ava );
            return true;
        case widget_var::wielding_ammo_text:
            desc.first = ccb::domains::character::weapname_ammo( ava );
            return true;
        case widget_var::wind_text:
            desc = display::wind_text_color( ava );
            return true;
        default:
            return false;
    }
}

} // namespace

std::string widget::show( const avatar &ava, const unsigned int max_width )
{
    set_default_var_range( ava );
    if( _var == widget_var::sound && ava.is_deaf() ) {
        return colorize( _( "Deaf!" ), c_red );
    }
    if( uses_text_function() ) {
        return color_text_function_string( ava, max_width );
    }
    const int value = get_var_value( ava );
    return color_value_string( value, max_width );
}

window_panel widget::get_window_panel( const int width, const int req_height )
{
    int height = req_height;

    if( _style == "layout" && _arrange == "rows" ) {
        height = 0;
        for( const widget_id &wid : _widgets ) {
            height += wid->_height > 0 ? wid->_height : 1;
        }
        for( const widget_clause &clause : _clauses ) {
            int clause_height = 0;
            for( const widget_id &wid : clause.widgets ) {
                clause_height += wid->_height > 0 ? wid->_height : 1;
            }
            if( clause_height > height ) {
                height = clause_height;
            }
        }
    } else if( _style == "widget" || _style == "text" ) {
        height = _height > 1 ? _height : req_height;
    }

    window_panel win( _label.translated(), _label, height, width,
                      !has_flag( json_flag_W_DISABLED_BY_DEFAULT ) );
    win.set_widget( this->id );
    win.set_draw_func( custom_draw_func );
    return win;
}

bool widget::uses_text_function() const
{
    switch( _var ) {
        case widget_var::activity_text:
        case widget_var::body_graph:
        case widget_var::body_graph_temp:
        case widget_var::body_graph_encumb:
        case widget_var::body_graph_status:
        case widget_var::body_graph_wet:
        case widget_var::bp_armor_outer_text:
        case widget_var::carry_weight_text:
        case widget_var::carry_weight_value:
        case widget_var::compass_text:
        case widget_var::compass_legend_text:
        case widget_var::date_text:
        case widget_var::env_temp_text:
        case widget_var::faction_territory:
        case widget_var::mood_text:
        case widget_var::move_count_mode_text:
        case widget_var::pain_text:
        case widget_var::overmap_loc_text:
        case widget_var::overmap_text:
        case widget_var::place_text:
        case widget_var::power_text:
        case widget_var::power_balance_text:
        case widget_var::safe_mode_text:
        case widget_var::safe_mode_classic_text:
        case widget_var::style_text:
        case widget_var::technique_cooldowns_text:
        case widget_var::sundial_text:
        case widget_var::sundial_time_text:
        case widget_var::time_text:
        case widget_var::veh_azimuth_text:
        case widget_var::veh_battery_text:
        case widget_var::veh_cruise_text:
        case widget_var::veh_fuel_text:
        case widget_var::weariness_text:
        case widget_var::weary_malus_text:
        case widget_var::snow_depth_text:
        case widget_var::weather_text:
        case widget_var::wielding_text:
        case widget_var::wielding_simple_text:
        case widget_var::wielding_mode_text:
        case widget_var::wielding_ammo_text:
        case widget_var::wind_text:
            return true;
        default:
            return false;
    }
}

std::string widget::color_text_function_string( const avatar &ava, unsigned int max_width )
{
    std::string ret;
    std::pair<std::string, nc_color> desc;
    desc.second = c_light_gray;
    bool apply_color = true;
    bool update_height = false;

    if( !resolve_body_or_graphic_text( *this, ava, max_width, desc, apply_color, update_height ) &&
        !resolve_character_or_world_text( *this, ava, desc, apply_color ) ) {
        debugmsg( "Unexpected widget_var %s - no text_color function defined",
                  io::enum_to_string<widget_var>( _var ) );
        return _( "???" );
    }

    if( update_height && has_flag( json_flag_W_DYNAMIC_HEIGHT ) ) {
        set_height_for_widget( id, _height );
    } else {
        _height = _height_max;
    }
    if( !_colors.empty() ) {
        ret += colorize( desc.first, _colors.front() );
    } else if( apply_color ) {
        ret += colorize( desc.first, desc.second );
    } else {
        ret += desc.first;
    }
    return ret;
}
