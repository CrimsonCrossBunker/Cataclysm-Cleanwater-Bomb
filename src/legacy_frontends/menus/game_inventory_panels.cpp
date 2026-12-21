#define MP_ENABLED
#include "domains/items/game_inventory.h"

#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/coordinates.h"
#include <imgui/imgui.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "activities/activity_actor_definitions.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "core/android_ui_mode.h"
    #include "legacy_frontends/menus/ui_profile.h" // IWYU pragma: keep
#endif
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/items/contents_change_handler.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/menus/game_inventory_ui.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/zone_manager_ui.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/character_actions.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gunmod_ui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "legacy_frontends/menus/inventory_ui.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/view_action.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vision_ops.h"

#include "legacy_frontends/menus/game_inventory_internal.h"

namespace
{

int compute_panel_log_height( panel_manager &mgr, int spacer )
{
    int log_height = 0;
    for( const window_panel &panel : mgr.get_current_layout().panels() ) {
        if( !panel.toggle || !panel.render() ) {
            continue;
        }
        const int p_height = panel.get_height();
        if( p_height != -2 ) {
            log_height += p_height + spacer;
        }
    }
    return std::max( TERMY - log_height, 3 );
}

void draw_panel_admin_overlay( const window_panel &panel, bool sidebar_right, int y, int h )
{
    const std::string panel_name = panel.get_name();
    const int panel_name_width = utf8_width( panel_name );
    const int name_x = sidebar_right
                       ? TERMX - panel.get_width() - panel_name_width - 1
                       : panel.get_width() + 1;
    catacurses::window label = catacurses::newwin( 1, panel_name_width, point( name_x, y ) );
    werase( label );
    mvwprintz( label, point::zero, c_light_red, panel_name );
    wnoutrefresh( label );

    const int line_x = sidebar_right ? TERMX - panel.get_width() - 1 : panel.get_width();
    label = catacurses::newwin( h, 1, point( line_x, y ) );
    werase( label );
    wattron( label, c_light_red );
    if( h == 1 ) {
        mvwaddch( label, point::zero, LINE_OXOX );
    } else {
        mvwaddch( label, point::zero, LINE_OXXX );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwvline( label, point( 0, 1 ), LINE_XOXO, h - 2 );
        mvwaddch( label, point( 0, h - 1 ), sidebar_right ? LINE_XXOO : LINE_XOOX );
    }
    wattroff( label, c_light_red );
    wnoutrefresh( label );
}

void draw_footsteps( const catacurses::window &window, const tripoint_rel_ms &offset )
{
    wattron( window, c_yellow );
    for( const tripoint_bub_ms &footstep : sounds::get_footstep_markers() ) {
        char glyph = '?';
        if( footstep.z() != offset.z() ) {
            glyph = footstep.z() > offset.z() ? '^' : 'v';
        }
        mvwaddch( window, footstep.raw().xy() + offset.raw().xy(), glyph );
    }
    wattroff( window, c_yellow );
}

} // namespace

namespace
{
int g_panels_previous_turn = -1;
} // namespace

void game::reset_panel_draw_cache()
{
    g_panels_previous_turn = -1;
}

void game::draw_panels( bool force_draw )
{
    const int current_turn = to_turns<int>( calendar::turn - calendar::turn_zero );
    const bool draw_this_turn = current_turn > g_panels_previous_turn || force_draw;
    panel_manager &mgr = panel_manager::get_manager();
    const auto &panels = mgr.get_current_layout().panels();
    if( !draw_this_turn && !show_panel_adm &&
    std::none_of( panels.begin(), panels.end(), []( const window_panel & p ) {
    return p.always_draw && p.toggle;
} ) ) {
        return;
    }
    const bool sidebar_right = get_option<std::string>( "SIDEBAR_POSITION" ) == "right";
    const int spacer = get_option<bool>( "SIDEBAR_SPACERS" ) ? 1 : 0;
    int log_height = compute_panel_log_height( mgr, spacer );
    int y = 0;

    for( const window_panel &panel : panels ) {
        if( !panel.render() || !panel.toggle ) {
            continue;
        }
        int h = std::min( panel.get_height(), TERMY - y );
        if( h == -2 ) {
            h = log_height;
        }
        h += spacer;
        if( h <= 0 ) {
            continue;
        }
        if( panel.always_draw || draw_this_turn ) {
            catacurses::window w = catacurses::newwin(
                                       h, panel.get_width(),
                                       point( sidebar_right ? TERMX - panel.get_width() : 0, y ) );
            const int tmp_h = panel.draw( { sim_world().u, w, panel.get_widget() } );
            h += tmp_h;
            if( tmp_h < 0 ) {
                y += h;
                log_height -= tmp_h;
                continue;
            }
        }
        if( show_panel_adm ) {
            draw_panel_admin_overlay( panel, sidebar_right, y, h );
        }
        y += h;
    }
    if( !cata_cursesport::is_capturing_sidebar_snapshot() ) {
        g_panels_previous_turn = current_turn;
    }
}

void game::draw_ter( const bool draw_sounds )
{
    avatar &u = sim_world().u;
    map &here = get_map();

    draw_ter( u.pos_bub( here ) + u.mind().view_offset, is_looking,
              draw_sounds );
}

void game::draw_ter( const tripoint_bub_ms &center, const bool looking, const bool draw_sounds )
{
    avatar &u = sim_world().u;
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();

    ter_view_p = center;

    map_draw_ui::draw( here, game_windows( *this ).w_terrain, tripoint_bub_ms( center ) );

    if( draw_sounds ) {
        draw_footsteps( game_windows( *this ).w_terrain, tripoint_rel_ms( -center.x(), -center.y(),
                        center.z() ) + point( POSX,
                                              POSY ) );
    }

    for( Creature &critter : all_creatures() ) {
        draw_critter( critter, center );
    }

    if( !destination_preview.empty() && u.mind().view_offset.z() == 0 ) {
        const tripoint_bub_ms &final_destination = destination_preview.back();
        tripoint_bub_ms line_center = pos + u.mind().view_offset;
        draw_line( final_destination, line_center, destination_preview, true );
        mvwputch( game_windows( *this ).w_terrain,
                  final_destination.xy().raw() - u.mind().view_offset.xy().raw() +
                  point( POSX - pos.x(), POSY - pos.y() ), c_white, 'X' );
    }

#ifdef MP_ENABLED
    if( ( u.body_state().controlling_vehicle || cata_mp::client_ctrl_veh() ) && !looking ) {
#else
    if( u.controlling_vehicle && !looking ) {
#endif
        draw_veh_dir_indicator( false );
        draw_veh_dir_indicator( true );
    }
}

namespace ccb::legacy_frontends::menus
{

item_location pick_mortar_projectile(
    Character &you, const int pickup_range, const std::vector<ammotype> &ammo_types )
{
    inventory_filter_preset preset( [ammo_types]( const item_location & loc ) {
        for( const ammotype &desired_ammo : ammo_types ) {
            if( desired_ammo == loc->ammo_type() ) {
                return true;
            }
        }
        return false;
    } );
    inventory_pick_selector inv_s( you, preset );
    inv_s.add_nearby_items( pickup_range );
    inv_s.add_character_items( you );
    inv_s.set_title( _( "Pick a projectile to be used." ) );

    if( inv_s.empty() || inv_s.item_entry_count() == 0 ) {
        add_msg( _( "You have no rounds to use the mortar." ) );
        return {};
    }
    if( inv_s.item_entry_count() == 1 ) {
        return inv_s.get_only_choice().first;
    }
    return inv_s.execute();
}

} // namespace ccb::legacy_frontends::menus

void creature_ui::draw( const Creature &c, const catacurses::window &w,
                        const point_bub_ms &origin, bool inverted )
{
    draw( c, w, tripoint_bub_ms( origin, c.posz() ), inverted );
}

void creature_ui::draw( const Creature &c, const catacurses::window &w,
                        const tripoint_bub_ms &origin, bool inverted )
{
    map &here = get_map();
    const tripoint_bub_ms pos = c.pos_bub( here );

    if( is_draw_tiles_mode() ) {
        return;
    }

    point draw( point( getmaxx( w ) / 2 + pos.x(), getmaxy( w ) / 2 + pos.y() ) - origin.xy().raw() );
    if( inverted ) {
        mvwputch_inv( w, draw, c.basic_symbol_color(), c.symbol() );
    } else if( c.is_symbol_highlighted() ) {
        mvwputch_hi( w, draw, c.basic_symbol_color(), c.symbol() );
    } else {
        mvwputch( w, draw, c.symbol_color(), c.symbol() );
    }
}

int creature_ui::print_info( const Creature &c, const catacurses::window &w, int vStart,
                             int vLines, int column )
{
    if( const Character *ch = c.as_character() ) {
        if( ch == &get_avatar() ) {
            return print_avatar_info( *ch, w, vStart, vLines, column );
        }
    }
    if( const npc *n = c.as_npc() ) {
        return print_npc_info( *n, w, vStart, vLines, column );
    }
    if( const monster *m = c.as_monster() ) {
        return print_monster_info( *m, w, vStart, vLines, column );
    }
    return vStart;
}

int creature_ui::print_avatar_info( const Character &a, const catacurses::window &w, int vStart,
                                    int,
                                    int column )
{
    return vStart + fold_and_print( w, point( column, vStart ), getmaxx( w ) - column - 1, c_dark_gray,
                                    _( "You (%s)" ),
                                    a.get_name() ) - 1;
}

int creature_ui::print_npc_info( const npc &n, const catacurses::window &w, int line, int vLines,
                                 int column )
{
    const map &here = get_map();

    const int last_line = line + vLines;
    const int iWidth = getmaxx( w ) - 1 - column;

    // Header.
    mvwprintz( w, point( column, line++ ), c_light_blue, _( "-----CHARACTER-----" ) );

    // Print health bar and NPC name on the first line.
    std::pair<std::string, nc_color> bar = get_hp_bar( n.hp_percentage(), 100 );
    mvwprintz( w, point( column, line ), bar.second, bar.first );
    const int bar_max_width = 5;
    const int bar_width = utf8_width( bar.first );
    mvwhline( w, point( column + 3, line ), c_white, '.', bar_max_width - bar_width );
    line += fold_and_print( w, point( column + bar_max_width + 1, line ),
                            iWidth - bar_max_width - 1, n.basic_symbol_color(), n.get_name() );

    Character &player_character = get_player_character();
    // Hostility and current attitude indicator on the second line.
    Creature::Attitude att = n.attitude_to( player_character );
    const std::pair<translation, nc_color> res = Creature::get_attitude_ui_data( att );
    mvwprintz( w, point( column, line++ ), res.second, res.first.translated() );
    wprintz( w, c_light_gray, ";" );
    wprintz( w, n.symbol_color(), " %s", npc_attitude_name( n.get_attitude() ) );

    // Awareness indicator on the third line.
    std::string senses_str = n.sees( here, player_character ) ? _( "Aware of your presence" ) :
                             _( "Unaware of you" );
    line += fold_and_print( w, point( column, line ), iWidth,
                            n.sees( here, player_character ) ? c_yellow : c_green,
                            senses_str );

    // Print what item the NPC is holding if any on the fourth line.
    if( n.is_armed() ) {
        line += fold_and_print( w, point( column, line ), iWidth, c_red,
                                std::string( "<color_light_gray>" ) + _( "Wielding: " ) + std::string( "</color>" ) +
                                n.get_wielded_item()->tname() );
    }

    // Worn gear list on following lines.
    const std::list<item_location> visible_worn_items = ccb::domains::character::get_visible_worn_items(
                n );
    const std::string worn_str = enumerate_as_string( visible_worn_items.begin(),
    visible_worn_items.end(), []( const item_location & it ) {
        return it.get_item()->tname();
    } );
    if( !worn_str.empty() ) {
        std::vector<std::string> worn_lines = foldstring( _( "Wearing: " ) + worn_str, iWidth );
        int worn_numlines = worn_lines.size();
        for( int i = 0; i < worn_numlines && line < last_line; i++ ) {
            if( line + 1 == last_line ) {
                worn_lines[i].append( "…" );
            }
            trim_and_print( w, point( column, line++ ), iWidth, c_light_gray, worn_lines[i] );
        }
    }

    if( line == last_line ) {
        return line;
    }

    int visibility_cap = ccb::domains::character::get_mutation_visibility_cap( player_character,  &n );
    const std::string trait_str = ccb::domains::character::visible_mutations( n,  visibility_cap );
    if( !trait_str.empty() ) {
        std::vector<std::string> trait_lines = foldstring( _( "Traits: " ) + trait_str, iWidth );
        int trait_numlines = trait_lines.size();
        for( int i = 0; i < trait_numlines && line < last_line; i++ ) {
            if( line + 1 == last_line ) {
                trait_lines[i].append( "…" );
            }
            trim_and_print( w, point( column, line++ ), iWidth, c_light_gray, trait_lines[i] );
        }
    }

    return line;
}
