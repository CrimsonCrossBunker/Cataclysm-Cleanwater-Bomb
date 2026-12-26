#include "legacy_frontends/menus/overmap_ui_helpers.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_ui.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/overmap_sidebar_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "session/multiplayer/mp_gamestate.h"

namespace
{
class map_notes_callback : public uilist_callback
{
    private:
        overmapbuffer::t_notes_vector _notes;
        int _z;
        int _selected = 0;

        catacurses::window w_preview;
        catacurses::window w_preview_title;
        catacurses::window w_preview_map;
        std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;
        ui_adaptor ui;

        point_abs_omt point_selected() {
            return _notes[_selected].first;
        }
        tripoint_abs_omt note_location() {
            return tripoint_abs_omt( point_selected(), _z );
        }
    public:
        map_notes_callback( const overmapbuffer::t_notes_vector &notes, int z )
            : _notes( notes ), _z( z ) {
            ui.on_screen_resize( [this]( ui_adaptor & ui ) {
                w_preview = catacurses::newwin(
                                overmap_ui::npm_height + 2,
                                overmap_ui::max_note_display_length - overmap_ui::npm_width - 1,
                                point( overmap_ui::npm_width + 2, 2 ) );
                w_preview_title = catacurses::newwin(
                                      2, overmap_ui::max_note_display_length + 1, point::zero );
                w_preview_map = catacurses::newwin(
                                    overmap_ui::npm_height + 2, overmap_ui::npm_width + 2, point( 0, 2 ) );
                preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );
                ui.position( point::zero,
                             point( overmap_ui::max_note_display_length + 1,
                                    overmap_ui::npm_height + 4 ) );
            } );
            ui.mark_resize();
            ui.on_redraw( [this]( const ui_adaptor & ) {
                if( _selected >= 0 && static_cast<size_t>( _selected ) < _notes.size() ) {
                    const tripoint_abs_omt note_pos = note_location();
                    overmap_ui::update_note_preview(
                        overmap_buffer.note( note_pos ),
                        overmap_ui::get_overmap_neighbors( note_pos ), preview_windows );
                } else {
                    overmap_ui::update_note_preview( {}, {}, preview_windows );
                }
            } );
        }
        bool key( const input_context &ctxt, const input_event &event, int, uilist *menu ) override {
            _selected = menu->selected;
            if( _selected < 0 || _selected >= static_cast<int>( _notes.size() ) ) {
                return false;
            }
            const std::string &action = ctxt.input_to_action( event );
            if( action == "DELETE_NOTE" ) {
                if( overmap_buffer.has_note( note_location() ) &&
                    query_yn( _( "Really delete note?" ) ) ) {
                    overmap_buffer.delete_note( note_location() );
                    cata_mp::mp_sync_note_delete( note_location() );
                }
                menu->ret = overmap_ui::UILIST_MAP_NOTE_DELETED;
                return true;
            }
            if( action == "EDIT_NOTE" ) {
                if( overmap_ui::create_note( note_location() ) ) {
                    menu->ret = overmap_ui::UILIST_MAP_NOTE_EDITED;
                }
                return true;
            }
            if( action == "MARK_DANGER" ) {
                const int danger_radius = overmap_buffer.note_danger_radius( note_location() );
                if( danger_radius >= 0 && query_yn( _( "Remove dangerous mark?" ) ) ) {
                    overmap_buffer.mark_note_dangerous( note_location(), 0, false );
                    menu->ret = overmap_ui::UILIST_MAP_NOTE_EDITED;
                    return true;
                }
                bool has_note = overmap_buffer.has_note( note_location() );
                if( !has_note ) {
                    has_note = overmap_ui::create_note( note_location(), _( "Create a danger note." ) );
                }
                if( !has_note ) {
                    return true;
                }
                const int max_amount = 20;
                int amount = clamp( danger_radius, 0, max_amount );
                // NOLINTNEXTLINE(cata-text-style): No need for two whitespaces
                if( query_int( amount, true, _( "Danger radius in overmap squares? (0-%d)" ), max_amount ) &&
                    amount >= 0 && amount <= max_amount ) {
                    overmap_buffer.mark_note_dangerous( note_location(), amount, true );
                    menu->ret = overmap_ui::UILIST_MAP_NOTE_EDITED;
                    return true;
                }
            }
            return false;
        }
        void select( uilist *menu ) override {
            _selected = menu->selected;
            ui.invalidate_ui();
        }
};

std::vector<point_abs_omt> collect_overmap_search_locations(
    const tripoint_abs_omt &curs, const std::string &term, int radius )
{
    std::vector<point_abs_omt> locations;
    std::vector<point_abs_om> overmap_checked;
    for( const tripoint_abs_omt &p : points_in_radius( curs, radius ) ) {
        overmap_with_local_coords om_loc = overmap_buffer.get_existing_om_global( p );
        if( !om_loc ) {
            continue;
        }
        const tripoint_om_omt om_relative = om_loc.local;
        const point_abs_om om_cache = project_to<coords::om>( p.xy() );
        if( std::find( overmap_checked.begin(), overmap_checked.end(),
                       om_cache ) == overmap_checked.end() ) {
            overmap_checked.push_back( om_cache );
            std::vector<point_abs_omt> notes = om_loc.om->find_notes( curs.z(), term );
            locations.insert( locations.end(), notes.begin(), notes.end() );
        }
        const om_vision_level vision = om_loc.om->seen( om_relative );
        if( vision != om_vision_level::unseen &&
            match_include_exclude( om_loc.om->ter( om_relative )->get_name( vision ), term ) ) {
            locations.push_back( project_combine( om_loc.om->pos(), om_relative.xy() ) );
        }
    }
    std::sort( locations.begin(), locations.end(),
    [&]( const point_abs_omt & lhs, const point_abs_omt & rhs ) {
        return trig_dist( curs, tripoint_abs_omt( lhs, curs.z() ) ) <
               trig_dist( curs, tripoint_abs_omt( rhs, curs.z() ) );
    } );
    return locations;
}

int prompt_overmap_placement_selection( bool terrain, std::vector<const overmap_special *> &oslist )
{
    uilist pmenu;
    if( terrain ) {
        pmenu.title = _( "Select terrain to place:" );
        for( const oter_t &oter : overmap_terrains::get_all() ) {
            const std::string entry_text = string_format(
                                               _( "sym: [ %s %s ], color: [ %s %s], name: [ %s ], id: [ %s ]" ),
                                               colorize( oter.get_symbol( om_vision_level::full ),
                                                       oter.get_color( om_vision_level::full ) ),
                                               colorize( oter.get_symbol( om_vision_level::full, true ),
                                                       oter.get_color( om_vision_level::full, true ) ),
                                               colorize( string_from_color( oter.get_color( om_vision_level::full ) ),
                                                       oter.get_color( om_vision_level::full ) ),
                                               colorize( string_from_color( oter.get_color( om_vision_level::full, true ) ),
                                                       oter.get_color( om_vision_level::full, true ) ),
                                               colorize( oter.get_name( om_vision_level::full ),
                                                       oter.get_color( om_vision_level::full ) ),
                                               colorize( oter.id.str(), c_white ) );
            pmenu.addentry( oter.id.id().to_i(), true, 0, entry_text );
        }
    } else {
        pmenu.title = _( "Select special to place:" );
        for( const overmap_special &elem : overmap_specials::get_all() ) {
            oslist.push_back( &elem );
            pmenu.addentry( oslist.size() - 1, true, 0, elem.id.str() );
        }
    }
    pmenu.query();
    return pmenu.ret;
}

void draw_overmap_editor_window( const catacurses::window &w_editor, const input_context &ctxt,
                                 bool terrain, bool can_rotate )
{
    draw_border( w_editor );
    if( terrain ) {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_editor, point( 1, 1 ), c_white, _( "Place overmap terrain:" ) );
        mvwprintz( w_editor, point( 1, 2 ), c_light_blue, "                         " );
        mvwprintz( w_editor, point( 1, 2 ), c_light_blue, uistate.place_terrain->id.c_str() );
    } else {
        mvwprintz( w_editor, point::south_east, c_white, _( "Place overmap special:" ) );
        mvwprintz( w_editor, point( 1, 2 ), c_light_blue, "                         " );
        mvwprintz( w_editor, point( 1, 2 ), c_light_blue, uistate.place_special->id.c_str() );
    }
    const std::string &rotation = om_direction::name( uistate.omedit_rotation );
    mvwprintz( w_editor, point( 1, 3 ), c_light_gray, "                         " );
    mvwprintz( w_editor, point( 1, 3 ), c_light_gray, _( "Rotation: %s %s" ), rotation,
               can_rotate ? "" : _( "(fixed)" ) );
    fold_and_print( w_editor, point( 1, 5 ), getmaxx( w_editor ) - 2, c_red,
                    _( "Highlighted regions already have map content generated.  Their overmap id will change, but not their contents." ) );
    if( ( terrain && uistate.place_terrain->is_rotatable() ) ||
        ( !terrain && uistate.place_special->is_rotatable() ) ) {
        mvwprintz( w_editor, point( 1, 10 ), c_white, _( "[%s] Rotate" ), ctxt.get_desc( "ROTATE" ) );
    }
    mvwprintz( w_editor, point( 1, 11 ), c_white, _( "[%s] Place" ),
               ctxt.get_desc( "CONFIRM_MULTIPLE" ) );
    mvwprintz( w_editor, point( 1, 12 ), c_white, _( "[%s] Place and close" ),
               ctxt.get_desc( "CONFIRM" ) );
    mvwprintz( w_editor, point( 1, 13 ), c_white, _( "[ESCAPE/Q] Cancel" ) );
    wnoutrefresh( w_editor );
}

void handle_overmap_editor_action( const std::string &action, const input_context &ctxt,
                                   const ui_adaptor &om_ui, tripoint_abs_omt &curs,
                                   bool terrain, bool can_rotate )
{
    if( const std::optional<tripoint_rel_omt> vec = ctxt.get_direction_rel_omt( action ) ) {
        curs += *vec;
    } else if( action == "LEVEL_DOWN" && curs.z() > -OVERMAP_DEPTH ) {
        curs.z()--;
    } else if( action == "LEVEL_UP" && curs.z() < OVERMAP_HEIGHT ) {
        curs.z()++;
    } else if( action == "SELECT" ) {
        if( std::optional<tripoint_rel_omt> mouse_pos = ctxt.get_coordinates_rel_omt(
                    game_windows( *g ).w_overmap, point::zero, true ); mouse_pos ) {
            curs = curs + mouse_pos->xy();
        }
    } else if( action == "zoom_out" ) {
        g->zoom_out_overmap();
        om_ui.mark_resize();
    } else if( action == "zoom_in" ) {
        g->zoom_in_overmap();
        om_ui.mark_resize();
    } else if( action == "CONFIRM" || action == "CONFIRM_MULTIPLE" ) {
        if( terrain ) {
            overmap_buffer.ter_set( curs, uistate.place_terrain->id.id() );
            overmap_buffer.set_seen( curs, om_vision_level::full );
        } else if( const auto used_points = overmap_buffer.place_special(
                                                *uistate.place_special, curs, uistate.omedit_rotation, false, true ) ) {
            for( const tripoint_abs_omt &pos : *used_points ) {
                overmap_buffer.set_seen( pos, om_vision_level::full );
            }
        }
    } else if( action == "ROTATE" && can_rotate ) {
        uistate.omedit_rotation = om_direction::turn_right( uistate.omedit_rotation );
        if( terrain ) {
            uistate.place_terrain = &uistate.place_terrain->get_rotated( uistate.omedit_rotation ).obj();
        }
    }
    if( uistate.overmap_blinking ) {
        uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
    }
}
} // namespace

namespace overmap_ui
{
point_abs_omt draw_notes( const tripoint_abs_omt &origin )
{
    point_abs_omt result = point_abs_omt::invalid;
    bool refresh = true;
    bool first = true;
    uilist nmenu;
    while( refresh ) {
        refresh = false;
        nmenu.color_error( false );
        int selected = nmenu.selected;
        nmenu.init();
        nmenu.selected = selected;
        nmenu.desc_enabled = true;
        nmenu.input_category = "OVERMAP_NOTES";
        nmenu.additional_actions.emplace_back( "DELETE_NOTE", translation() );
        nmenu.additional_actions.emplace_back( "EDIT_NOTE", translation() );
        nmenu.additional_actions.emplace_back( "MARK_DANGER", translation() );
        const input_context ctxt( nmenu.input_category, keyboard_mode::keycode );
        nmenu.text = string_format(
                         _( "<%s> - center on note, <%s> - edit note, <%s> - mark as dangerous, <%s> - delete note, <%s> - close window" ),
                         colorize( ctxt.get_desc( "CONFIRM", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "EDIT_NOTE", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "MARK_DANGER", 1 ), c_red ),
                         colorize( ctxt.get_desc( "DELETE_NOTE", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "QUIT", 1 ), c_yellow ) );
        int row = 0;
        overmapbuffer::t_notes_vector notes = overmap_buffer.get_all_notes( origin.z() );
        nmenu.title = string_format( _( "Map notes (%d)" ), notes.size() );
        for( const auto &point_with_note : notes ) {
            const point_abs_omt p = point_with_note.first;
            if( first && p == origin.xy() ) {
                nmenu.selected = row;
            }
            const std::string &note = point_with_note.second;
            const auto om_symbol = get_note_display_info( note );
            const nc_color note_color = std::get<1>( om_symbol );
            const std::string note_symbol = std::string( 1, std::get<0>( om_symbol ) );
            const std::string note_text = note.substr( std::get<2>( om_symbol ), std::string::npos );
            const point_abs_omt p_omt( p );
            const point_abs_omt p_player = get_player_character().pos_abs_omt().xy();
            const int distance_player = rl_dist( p_player, p_omt );
            const point_abs_sm sm_pos = project_to<coords::sm>( p_omt );
            const point_abs_om p_om = project_to<coords::om>( p_omt );
            const std::string location_desc = overmap_buffer.get_description_at(
                                                  tripoint_abs_sm( sm_pos, origin.z() ),
                                                  get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
            const bool is_dangerous =
                overmap_buffer.is_marked_dangerous( tripoint_abs_omt( p, origin.z() ) );
            const int note_danger_radius =
                overmap_buffer.note_danger_radius( tripoint_abs_omt( p, origin.z() ) );
            const nc_color bracket_color = note_danger_radius >= 0 ? c_red : c_light_gray;
            const std::string danger_desc_text = note_danger_radius >= 0
                                                 ? string_format( _( "DANGEROUS AREA!  (R=%d)" ), note_danger_radius )
                                                 : ( is_dangerous ? _( "IN DANGEROUS AREA!" ) : "" );
            nmenu.addentry_desc(
                string_format( colorize( _( "[%s] %s" ), bracket_color ),
                               colorize( note_symbol, note_color ), note_text ),
                string_format( _( "<color_red>LEVEL %i, %d'%d, %d'%d</color>: %s "
                                  "(Distance: <color_white>%d</color>) <color_red>%s</color>" ),
                               origin.z(), p_om.x(), p_omt.x(), p_om.y(), p_omt.y(), location_desc,
                               distance_player, danger_desc_text ) );
            nmenu.entries[row].ctxt = string_format(
                                          _( "<color_light_gray>Distance: </color><color_white>%d</color>" ),
                                          distance_player );
            row++;
        }
        map_notes_callback cb( notes, origin.z() );
        nmenu.callback = &cb;
        nmenu.query();
        if( nmenu.ret == UILIST_MAP_NOTE_DELETED || nmenu.ret == UILIST_MAP_NOTE_EDITED ) {
            refresh = true;
        } else if( nmenu.ret >= 0 && nmenu.ret < static_cast<int>( notes.size() ) ) {
            result = notes[nmenu.ret].first;
            refresh = false;
        }
        first = false;
    }
    return result;
}

bool create_note( const tripoint_abs_omt &curs, std::optional<std::string> context )
{
    if( curs.z() < -OVERMAP_DEPTH || curs.z() > OVERMAP_HEIGHT ) {
        popup( _( "This overmap layer does not store map notes." ) );
        return false;
    }
    const std::string old_note = overmap_buffer.note( curs );
    if( !context ) {
        context = old_note.empty() ? _( "Add a note to the map." ) : _( "Edit an existing note." );
    }
    std::string color_notes = string_format( "%s\n%s\n\n", *context,
                              _( "For a custom GLYPH or COLOR follow the examples below.  "
                                 "Default GLYPH and COLOR looks like this: <color_yellow>N</color>" ) );
    color_notes += _( "Color codes: " );
    for( const std::pair<const std::string, note_color> &color_pair : get_note_color_names() ) {
        color_notes += string_format( pgettext( "note color", "%1$s:%2$s, " ), color_pair.first,
                                      colorize( color_pair.second.name, color_pair.second.color ) );
    }
    const std::string helper_text = string_format( ".\n\n%s\n%s\n%s\n\n",
                                    _( "Type GLYPH<color_yellow>:</color>TEXT to set a custom glyph." ),
                                    _( "Type COLOR<color_yellow>;</color>TEXT to set a custom color." ),
                                    // NOLINTNEXTLINE(cata-text-style): literal exclamation mark
                                    _( "Examples: B:Base | g;Loot | !:R;Minefield" ) );
    color_notes.replace( color_notes.end() - 2, color_notes.end(), helper_text );

    std::string new_note = old_note;
    const auto map_around = get_overmap_neighbors( curs );
    catacurses::window w_preview;
    catacurses::window w_preview_title;
    catacurses::window w_preview_map;
    std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_preview = catacurses::newwin( npm_height + 2, max_note_display_length - npm_width - 1,
                                        point( npm_width + 2, 2 ) );
        w_preview_title = catacurses::newwin( 2, max_note_display_length + 1, point::zero );
        w_preview_map = catacurses::newwin( npm_height + 2, npm_width + 2, point( 0, 2 ) );
        preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );
        ui.position( point::zero, point( max_note_display_length + 1, npm_height + 4 ) );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        update_note_preview( new_note, map_around, preview_windows );
    } );

    bool esc_pressed = false;
    string_input_popup input_popup;
    input_popup.title( _( "Note:" ) ).width( max_note_length ).text( new_note )
    .description( color_notes ).title_color( c_white ).desc_color( c_light_gray )
    .string_color( c_yellow ).identifier( "map_note" );

    do {
        new_note = input_popup.query_string( false );
        if( input_popup.canceled() ) {
            new_note = old_note;
            esc_pressed = true;
            break;
        }
        if( input_popup.confirmed() ) {
            break;
        }
        ui.invalidate_ui();
    } while( true );

    if( !esc_pressed && new_note.empty() && !old_note.empty() ) {
        if( query_yn( _( "Really delete note?" ) ) ) {
            overmap_buffer.delete_note( curs );
            return true;
        }
    } else if( !esc_pressed && old_note != new_note ) {
        overmap_buffer.add_note( curs, new_note );
        cata_mp::mp_sync_note_add( curs, new_note );
        return true;
    }
    return false;
}

bool toggle_point_of_interest( const tripoint_abs_omt &curs )
{
    avatar &player_character = get_avatar();
    for( const point_of_interest &pt :
         ccb::domains::character::get_points_of_interest( player_character ) ) {
        if( pt.pos == curs ) {
            if( query_yn( _( "Really delete point of interest \"%s\"?" ), pt.text ) ) {
                ccb::domains::character::delete_point_of_interest( player_character, curs );
                return true;
            }
            return false;
        }
    }

    std::string new_note;
    catacurses::window w_preview;
    catacurses::window w_preview_title;
    catacurses::window w_preview_map;
    std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_preview = catacurses::newwin( npm_height + 2, max_note_display_length - npm_width - 1,
                                        point( npm_width + 2, 2 ) );
        w_preview_title = catacurses::newwin( 2, max_note_display_length + 1, point::zero );
        w_preview_map = catacurses::newwin( npm_height + 2, npm_width + 2, point( 0, 2 ) );
        preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );
        ui.position( point::zero, point( max_note_display_length + 1, npm_height + 4 ) );
    } );
    ui.mark_resize();

    bool esc_pressed = false;
    string_input_popup input_popup;
    input_popup.title( _( "Description:" ) ).width( max_note_length ).text( new_note )
    .description( _( "Add a Point of Interest entry to the Mission UI" ) )
    .title_color( c_white ).desc_color( c_light_gray ).string_color( c_yellow )
    .identifier( "map_note" );

    do {
        new_note = input_popup.query_string( false );
        if( input_popup.canceled() ) {
            new_note.clear();
            esc_pressed = true;
            break;
        }
        if( input_popup.confirmed() ) {
            break;
        }
        ui.invalidate_ui();
    } while( true );

    if( !esc_pressed && !new_note.empty() ) {
        ccb::domains::character::add_point_of_interest( player_character, { curs, new_note } );
        return true;
    }
    return false;
}

bool search( const ui_adaptor &om_ui, overmap_sidebar &sidebar, tripoint_abs_omt &curs,
             const tripoint_abs_omt &orig )
{
    input_context ctxt( "STRING_INPUT" );
    std::vector<std::string> act_descs;
    const auto add_action_desc = [&]( const std::string & act, const std::string & txt ) {
        act_descs.emplace_back( ctxt.get_desc( act, txt, input_context::allow_all_keys ) );
    };
    add_action_desc( "HISTORY_UP", pgettext( "string input", "History" ) );
    add_action_desc( "TEXT.CLEAR", pgettext( "string input", "Clear text" ) );
    add_action_desc( "TEXT.QUIT", pgettext( "string input", "Abort" ) );
    add_action_desc( "TEXT.CONFIRM", pgettext( "string input", "Save" ) );
    const std::string term = string_input_popup()
                             .title( _( "Search term:" ) )
                             .description( string_format( "%s\n%s",
                                           _( "Multiple entries separated with comma (,). Excludes starting with hyphen (-)." ),
                                           colorize( enumerate_as_string( act_descs, enumeration_conjunction::none ), c_green ) ) )
                             .desc_color( c_white ).identifier( "overmap_search" ).query_string();
    if( term.empty() ) {
        return false;
    }

    const int radius = OMAPX * 5;
    const std::vector<point_abs_omt> locations = collect_overmap_search_locations( curs, term, radius );
    if( locations.empty() ) {
        sfx::play_variant_sound( "menu_error", "default", 100 );
        popup( _( "No results found within %d tiles." ), radius );
        return false;
    }

    int i = 0;
    const tripoint_abs_omt prev_curs = curs;
    ctxt.register_action( "NEXT_TAB", to_translation( "Next result" ) );
    ctxt.register_action( "PREV_TAB", to_translation( "Previous result" ) );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "ANY_INPUT" );

    restore_on_out_of_scope restore_sidebar( sidebar.draw_search_controls );
    std::string button_action;
    sidebar.draw_search_controls = [&]() {
        cataimgui::TextColoredParagraph( c_light_blue, string_format( "%s %s", _( "Search:" ), term ) );
        cataimgui::TextColoredParagraph( c_light_red, string_format( "%s %d/%d",
                                         locations.size() == 1 ? _( "Result:" ) : _( "Results:" ), i + 1, locations.size() ) );
        const tripoint_abs_omt result( locations[i], orig.z() );
        cataimgui::TextColoredParagraph( c_white, string_format( "%s %d %s", _( "Direction:" ),
                                         static_cast<int>( trig_dist( orig, result ) ),
                                         direction_name_short( direction_from( orig, result ) ) ) );
        ImGui::Separator();
        const auto action_button = [&]( const std::string & action, const std::string & label ) {
            const std::string text = string_format( "%s [%s]", label, ctxt.get_desc( action ) );
            if( ImGui::Button( text.c_str() ) ) {
                button_action = action;
            }
        };
        if( locations.size() > 1 ) {
            action_button( "NEXT_TAB", _( "Next result" ) );
            action_button( "PREV_TAB", _( "Previous result" ) );
        }
        action_button( "CONFIRM", _( "Confirm" ) );
        action_button( "QUIT", _( "Quit" ) );
    };

    std::string action;
    do {
        curs.x() = locations[i].x();
        curs.y() = locations[i].y();
        om_ui.invalidate_ui();
        ui_manager::redraw();
        action = ctxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
        if( !button_action.empty() ) {
            action = std::exchange( button_action, {} );
        }
        if( uistate.overmap_blinking ) {
            uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
        }
        if( action == "NEXT_TAB" ) {
            i = ( i + 1 ) % locations.size();
        } else if( action == "PREV_TAB" ) {
            i = ( i + locations.size() - 1 ) % locations.size();
        } else if( action == "QUIT" ) {
            curs = prev_curs;
            om_ui.invalidate_ui();
        }
    } while( action != "CONFIRM" && action != "QUIT" );
    return true;
}

void place_ter_or_special( const ui_adaptor &om_ui, tripoint_abs_omt &curs,
                           const std::string &om_action )
{
    std::vector<const overmap_special *> oslist;
    const bool terrain = om_action == "PLACE_TERRAIN";
    const int ret = prompt_overmap_placement_selection( terrain, oslist );
    if( ret < 0 ) {
        return;
    }

    catacurses::window w_editor;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_editor = catacurses::newwin( 15, OVERMAP_LEGEND_WIDTH - 1,
                                       point( TERMX - OVERMAP_LEGEND_WIDTH + 1, 10 ) );
        ui.position_from_window( w_editor );
    } );
    ui.mark_resize();

    input_context ctxt( "OVERMAP_EDITOR" );
    ctxt.register_directions();
    for( const char *act : {
             "SELECT", "LEVEL_UP", "LEVEL_DOWN", "zoom_in", "zoom_out",
             "CONFIRM", "CONFIRM_MULTIPLE", "ROTATE", "QUIT", "HELP_KEYBINDINGS", "ANY_INPUT"
         } ) {
        ctxt.register_action( act );
    }

    if( terrain ) {
        uistate.place_terrain = &oter_id( ret ).obj();
    } else {
        uistate.place_special = oslist[ret];
    }
    const bool can_rotate = terrain ? uistate.place_terrain->is_rotatable()
                            : uistate.place_special->is_rotatable();
    uistate.omedit_rotation = om_direction::type::none;
    if( terrain && can_rotate ) {
        for( om_direction::type r : om_direction::all ) {
            if( uistate.place_terrain->id.id() == uistate.place_terrain->get_rotated( r ) ) {
                uistate.omedit_rotation = r;
                break;
            }
        }
    }

    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_overmap_editor_window( w_editor, ctxt, terrain, can_rotate );
    } );

    std::string action;
    do {
        om_ui.invalidate_ui();
        ui_manager::redraw();
        action = ctxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
        handle_overmap_editor_action( action, ctxt, om_ui, curs, terrain, can_rotate );
    } while( action != "CONFIRM" && action != "QUIT" );

    uistate.place_terrain = nullptr;
    uistate.place_special = nullptr;
}
} // namespace overmap_ui

void ui::omap::range_mark( const tripoint_abs_omt &origin, int range, bool add_notes,
                           const std::string &message )
{
    std::vector<tripoint_abs_omt> note_pts;
    if( trigdist ) {
        note_pts.reserve( range * 7 );
        for( const tripoint_abs_omt &pos : points_on_radius_circ( origin, range ) ) {
            note_pts.emplace_back( pos );
        }
    } else {
        note_pts.reserve( range * 8 );
        for( int x = origin.x() - range; x < origin.x() + range + 1; x++ ) {
            note_pts.emplace_back( x, origin.y() - range, origin.z() );
            note_pts.emplace_back( x, origin.y() + range, origin.z() );
        }
        for( int y = origin.y() - range; y < origin.y() + range + 1; y++ ) {
            note_pts.emplace_back( origin.x() - range, y, origin.z() );
            note_pts.emplace_back( origin.x() + range, y, origin.z() );
        }
    }
    path_mark( note_pts, add_notes, message );
}

void ui::omap::line_mark( const tripoint_abs_omt &origin, const tripoint_abs_omt &dest,
                          bool add_notes, const std::string &message )
{
    path_mark( line_to( origin, dest ), add_notes, message );
}

void ui::omap::path_mark( const std::vector<tripoint_abs_omt> &note_pts, bool add_notes,
                          const std::string &message )
{
    for( const tripoint_abs_omt &pt : note_pts ) {
        if( add_notes ) {
            if( !overmap_buffer.has_note( pt ) ) {
                overmap_buffer.add_note( pt, message );
            }
        } else if( overmap_buffer.has_note( pt ) && overmap_buffer.note( pt ) == message ) {
            overmap_buffer.delete_note( pt );
        }
    }
}
