#include <algorithm>
#include <array>
#include <bitset>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/android_hud.h"
    #include "core/android_ui_mode.h"
#endif
#include "domains/worldgen/ascii_art.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/map/map_internal.h"
#include "domains/map/drawing_primitives.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/menus/game_ui.h"
#include "domains/iexamine/iexamine.h"
#include "imgui/imgui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "item.h"
#include "domains/items/item_factory.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/creatures/monattack.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/systems/path_info.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/speed_description.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/timed_event.h"
#include "domains/map/tileray.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#if !defined(TUI)
    #include "legacy_frontends/curses/cursesport.h"
#endif
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdl_utils.h"
#endif

enum class om_vision_level : int8_t;
static const json_character_flag json_flag_BLIND( "BLIND" );
static const ter_str_id ter_t_grave_new( "t_grave_new" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_pit_shallow( "t_pit_shallow" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

void game_tile_info_ui::print_visibility_info( const catacurses::window &w_look, int column,
        int &line, visibility_type visibility )
{
    const char *visibility_message = nullptr;
    switch( visibility ) {
        case visibility_type::CLEAR:
            visibility_message = _( "Clearly visible." );
            break;
        case visibility_type::BOOMER:
            visibility_message = _( "A bright pink blur." );
            break;
        case visibility_type::BOOMER_DARK:
            visibility_message = _( "A pink blur." );
            break;
        case visibility_type::DARK:
            visibility_message = _( "Darkness." );
            break;
        case visibility_type::LIT:
            visibility_message = _( "Bright light." );
            break;
        case visibility_type::HIDDEN:
            visibility_message = _( "Unseen." );
            break;
    }

    mvwprintz( w_look, point( column, line ), c_light_gray, visibility_message );
    line += 2;
}

void game_tile_info_ui::print_terrain_info(
    const game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
    const std::string_view area_name, int column, int &line, bool visible )
{
    map &here = get_map();

    if( !visible && !get_avatar().has_memory_at( here.get_abs( lp ) ) ) {
        return;
    }

    const int max_width = getmaxx( w_look ) - column - 1;

    const ter_t &terrain = visible
                           ? here.ter( lp ).obj()
                           : ter_str_id( ccb::domains::character::get_memorized_tile(
                                   get_avatar(), here.get_abs( lp ) ).get_ter_id() ).id().obj();
    // Print OMT type and terrain type on first two lines
    // if can't fit in one line.
    const std::string tile = uppercase_first_letter( terrain.name() );
    std::string area = uppercase_first_letter( area_name );
    if( visible ) {
        if( const timed_event *e = get_timed_events().get( timed_event_type::OVERRIDE_PLACE ) ) {
            area = e->string_id;
        }
    }
    mvwprintz( w_look, point( column, line++ ), c_yellow, area );
    mvwprintz( w_look, point( column, line++ ), c_light_blue, _( "-----TERRAIN-----" ) );
    mvwprintz( w_look, point( column, line++ ), c_white, tile );
    std::string desc = string_format( terrain.description.translated() );
    std::vector<std::string> lines = foldstring( desc, max_width );
    int numlines = lines.size();
    wattron( w_look, c_light_gray );
    for( int i = 0; i < numlines; i++ ) {
        mvwprintw( w_look, point( column, line++ ), lines[i] );
    }
    wattroff( w_look, c_light_gray );

    // Furniture, if any
    print_furniture_info( lp, w_look, column, line, visible );
    if( !visible ) {
        // separate visibility_message
        ++line;
        return;
    }

    // Cover percentage from terrain and furniture next.
    fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray, _( "Concealment: %d%%" ),
                    ccb::domains::maps::coverage( here,  lp ) );

    if( here.has_flag( ter_furn_flag::TFLAG_TREE, lp ) ) {
        const int lines = fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray,
                                          _( "Can be <color_green>cut down</color> with the right tools." ) );
        line += lines - 1;
    }

    // Terrain and furniture flags next. These can be several lines for some combinations of
    // furnitures and terrains.
    lines = foldstring( ccb::domains::maps::features( here,  lp ), max_width );
    numlines = lines.size();
    wattron( w_look, c_light_gray );
    for( int i = 0; i < numlines; i++ ) {
        mvwprintw( w_look, point( column, ++line ), lines[i] );
    }
    wattroff( w_look, c_light_gray );

    // Move cost from terrain and furniture and vehicle parts.
    // Vehicle part information is printed in a different function.
    if( here.impassable( lp ) ) {
        mvwprintz( w_look, point( column, ++line ), c_light_red, _( "Impassable" ) );
    } else {
        mvwprintz( w_look, point( column, ++line ), c_light_gray, _( "Move cost: %d" ),
                   here.move_cost( lp ) * 50 );
    }

    // Next print the string on any SIGN flagged furniture if any.
    std::string signage = here.get_signage( lp );
    if( !signage.empty() ) {
        std::string sign_string = g_inst.sim_world().u.has_trait( trait_ILLITERATE ) ? "???" : signage;
        const int lines = fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray,
                                          _( "Sign: %s" ), sign_string );
        line += lines - 1;
    }

    if( north_america::elevation_active( here.world() ) ) {
        mvwprintz( w_look, point( column, ++line ), c_light_gray, _( "Elevation: %.1f m" ),
                   north_america::altitude_at( here, lp ) );
    }

    // Print light level on the selected tile.
    std::pair<std::string, nc_color> ll = get_light_level( std::max( 1.0,
                                          LIGHT_AMBIENT_LIT - here.ambient_light_at( lp ) + 1.0 ) );
    mvwprintz( w_look, point( column, ++line ), c_light_gray, _( "Lighting: " ) );
    mvwprintz( w_look, point( column + utf8_width( _( "Lighting: " ) ), line ), ll.second, ll.first );

    // Print the terrain and any furntiure on the tile below and whether it is walkable.
    if( lp.z() > here.min_z() && !ccb::domains::maps::has_floor( here,  lp ) ) {
        tripoint_bub_ms below( lp + tripoint::below );
        std::string tile_below = here.tername( below );
        if( here.has_furn( below ) ) {
            tile_below += ", " + here.furnname( below );
        }

        if( !ccb::domains::maps::has_floor_or_support( here,  lp ) ) {
            fold_and_print( w_look, point( column, ++line ), max_width, c_dark_gray,
                            _( "Below: %s; No support" ), tile_below );
        } else {
            fold_and_print( w_look, point( column, ++line ), max_width, c_dark_gray, _( "Below: %s; Walkable" ),
                            tile_below );
        }
    }

    ++line;
}

void game_tile_info_ui::print_furniture_info( const tripoint_bub_ms &lp,
        const catacurses::window &w_look, int column, int &line, bool visible )
{
    map &here = get_map();

    const furn_str_id &f_memory = furn_str_id( ccb::domains::character::get_memorized_tile(
                                      get_avatar(), here.get_abs( lp ) ).get_dec_id() );
    // Do nothing if there is no furniture here
    if( ( visible && !here.has_furn( lp ) ) || ( !visible && !f_memory.is_valid() ) ) {
        return;
    }
    const int max_width = getmaxx( w_look ) - column - 1;

    // Print an empty line as padding IF and only if we're going to print any furniture info.
    mvwprintw( w_look, point( column, line++ ), "" );

    mvwprintz( w_look, point( column, line++ ), c_light_blue, _( "-----FURNITURE-----" ) );

    const furn_id &f = visible ? here.furn( lp ) : f_memory.id();
    // Print furniture name in white
    std::string desc = uppercase_first_letter( visible ? here.furnname( lp ) : f.obj().name() );
    mvwprintz( w_look, point( column, line++ ), c_white, desc );

    // Print each line of furniture description in gray
    desc = string_format( f.obj().description.translated() );
    std::vector<std::string> lines = foldstring( desc, max_width );
    int numlines = lines.size();
    wattron( w_look, c_light_gray );
    for( int i = 0; i < numlines; i++ ) {
        mvwprintw( w_look, point( column, line++ ), lines[i] );
    }
    wattroff( w_look, c_light_gray );

    // If this furniture has a crafting pseudo item, check for tool qualities and print them
    if( !f->crafting_pseudo_item.is_empty() ) {
        // Make a pseudo item instance so we can use qualities_info later
        const item pseudo( f->crafting_pseudo_item );
        // Set up iteminfo query to show qualities
        std::vector<iteminfo_parts> quality_part = { iteminfo_parts::QUALITIES };
        const iteminfo_query quality_query( quality_part );
        // Render info into info_vec
        std::vector<iteminfo> info_vec;
        ccb::domains::items::qualities_info( pseudo, info_vec, &quality_query, 1, false,
                                             g != nullptr ? &g->runtime() : nullptr );
        // Get a newline-separated string of quality info, then parse and print each line
        std::string quality_string = format_item_info( info_vec, {} );
        size_t strpos = 0;
        while( ( strpos = quality_string.find( '\n' ) ) != std::string::npos ) {
            trim_and_print( w_look, point( column, line++ ), max_width, c_light_gray,
                            quality_string.substr( 0, strpos + 1 ) );
            // Delete used token
            quality_string.erase( 0, strpos + 1 );
        }
    }

    // Show plant age and irrigation status for plantable furniture.
    if( f->plant ) {
        ccb::domains::maps::grow_plant( here,  lp );

        const std::string water_desc = iexamine::plant_water_description( here, lp );
        if( !water_desc.empty() ) {
            // Irrigated planters already include age inside the water description.
            for( const std::string &water_line : string_split( water_desc, '\n' ) ) {
                fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray,
                                water_line );
            }
        } else {
            // Non-irrigated farm plots have no water info, so print age on its own.
            item *seed = iexamine::get_seed_at( here, lp );
            if( seed != nullptr ) {
                const std::string age_desc = iexamine::plant_age_description( *seed,
                                             f->plant->growth_multiplier, calendar::turn );
                fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray,
                                age_desc );
            }
        }
    }
}

void game_tile_info_ui::print_fields_info( const game &g_inst, const tripoint_bub_ms &lp,
        const catacurses::window &w_look, int column, int &line )
{
    map &here = get_map();

    const field &tmpfield = here.field_at( lp );
    int size = std::distance( tmpfield.begin(), tmpfield.end() );
    if( size == 0 ) {
        return;
    }

    // Header.
    mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----FIELDS-----" ) );
    for( const auto &fld : tmpfield ) {
        const field_entry &cur = fld.second;
        if( fld.first.obj().has_fire && ( here.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER, lp ) ||
                                          here.ter( lp ) == ter_t_pit_shallow || here.ter( lp ) == ter_t_pit ) ) {
            const int max_width = getmaxx( w_look ) - column - 2;
            int lines = fold_and_print( w_look, point( column, ++line ), max_width, cur.color(),
                                        g_inst.get_fire_fuel_string( lp ) ) - 1;
            line += lines;
        } else {
            mvwprintz( w_look, point( column, ++line ), cur.color(), cur.name() );
        }
    }

    // Padding for whatever comes afterwards. Not sure why it needs to be in this function!
    mvwprintz( w_look, point( column, ++line ), c_white, "\n" );
}

void game_tile_info_ui::print_trap_info( const game &g_inst, const tripoint_bub_ms &lp,
        const catacurses::window &w_look, const int column, int &line )
{
    map &here = get_map();

    const trap &tr = here.tr_at( lp );
    if( tr.is_null() ) {
        return; // Nothing here!
    }

    if( tr.can_see( lp, g_inst.sim_world().u ) ) {
        // Header. Only printed if we actually know there's a trap there. ;)
        mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----TRAP-----" ) );

        mvwprintz( w_look, point( column, ++line ), tr.color, tr.name() );

        // Padding for whatever comes afterwards. Not sure why it needs to be in this function!
        ++line;
    }
}

void game_tile_info_ui::print_part_con_info( const tripoint_bub_ms &lp,
        const catacurses::window &w_look, const int column, int &line )
{
    map &here = get_map();

    partial_con *pc = ccb::domains::maps::partial_con_at( here,  lp );
    std::string tr_name;
    if( pc != nullptr ) {
        const construction &built = pc->id.obj();
        tr_name = string_format( _( "Unfinished task: %s, %d%% complete" ), built.group->name(),
                                 pc->counter / 100000 );

        int const width = getmaxx( w_look ) - column - 2;
        fold_and_print( w_look, point( column, ++line ), width, c_white, tr_name );

        ++line;
    }
}

void game_tile_info_ui::print_creature_info( const game &g_inst, const Creature *creature,
        const catacurses::window &w_look, const int column, int &line, const int last_line )
{
    const map &here = get_map();

    int vLines = last_line - line;
    if( creature != nullptr && ( g_inst.sim_world().u.sees( here, *creature ) ||
                                 creature == &g_inst.sim_world().u ) ) {
        line = creature_ui::print_info( *creature, w_look, ++line, vLines, column );
    }
}

static void add_visible_items_recursive( std::map<std::string, std::pair<int, nc_color>>
        &item_names, const item &it, const Character *viewer )
{
    ++item_names[it.tname()].first;
    item_names[it.tname()].second = ccb::domains::items::color_in_inventory( it, viewer );

    for( const item *content : ccb::domains::items::all_known_contents( it ) ) {
        add_visible_items_recursive( item_names, *content, viewer );
    }
}

void game_tile_info_ui::print_items_info( const game &g_inst, const tripoint_bub_ms &lp,
        const catacurses::window &w_look, const int column, int &line, const int last_line )
{
    map &here = get_map();

    if( !ccb::domains::maps::sees_some_items( here,  lp, g_inst.sim_world().u ) ) {
        return;
    } else if( here.has_flag( ter_furn_flag::TFLAG_CONTAINER, lp ) &&
               !ccb::domains::maps::could_see_items( here,  lp, g_inst.sim_world().u ) ) {
        mvwprintw( w_look, point( column, ++line ), _( "You cannot see what is inside of it." ) );
    } else if( g_inst.sim_world().u.has_effect_with_flag( json_flag_BLIND ) ||
               g_inst.sim_world().u.worn_with_flag( flag_BLIND ) ) {
        mvwprintz( w_look, point( column, ++line ), c_yellow,
                   _( "There's something there, but you can't see what it is." ) );
        return;
    } else {
        std::map<std::string, std::pair<int, nc_color>> item_names;
        // This should probably use a map_entity_stack!
        for( const item &it : here.i_at( lp ) ) {
            add_visible_items_recursive( item_names, it, &g_inst.sim_world().u );
        }

        const int max_width = getmaxx( w_look ) - column - 1;
        for( auto it = item_names.begin(); it != item_names.end(); ++it ) {
            // last line but not last item
            if( line + 1 >= last_line && std::next( it ) != item_names.end() ) {
                mvwprintz( w_look, point( column, ++line ), c_yellow, _( "More items here…" ) );
                break;
            }

            if( it->second.first > 1 ) {
                trim_and_print( w_look, point( column, ++line ), max_width, it->second.second,
                                pgettext( "%s is the name of the item.  %d is the quantity of that item.", "%s [%d]" ),
                                it->first.c_str(), it->second.first );
            } else {
                trim_and_print( w_look, point( column, ++line ), max_width, it->second.second, it->first );
            }
        }
    }
}

void game_tile_info_ui::print_graffiti_info( const tripoint_bub_ms &lp,
        const catacurses::window &w_look, const int column, int &line, const int last_line )
{
    map &here = get_map();

    if( line > last_line ) {
        return;
    }

    const int max_width = getmaxx( w_look ) - column - 2;
    if( ccb::domains::maps::has_graffiti_at( here,  lp ) ) {
        const int lines = fold_and_print( w_look, point( column, ++line ), max_width, c_light_gray,
                                          here.ter( lp ) == ter_t_grave_new ? _( "Graffiti: %s" ) : _( "Inscription: %s" ),
                                          ccb::domains::maps::graffiti_at( here,  lp ) );
        line += lines - 1;
    }
}

void game_tile_info_ui::print_debug_info( const tripoint_bub_ms &lp,
        const catacurses::window &w_look, const int column, int &line )
{
    if( debug_mode ) {
        const map &here = get_map();

        mvwprintz( w_look, point( column, ++line ), c_white, "tripoint_bub_ms: %s",
                   lp.to_string_writable() );
        mvwprintz( w_look, point( column, ++line ), c_white, "tripoint_abs_ms: %s",
                   here.get_abs( lp ).to_string_writable() );

        for( const std::pair<const field_type_id, field_entry> &fd : here.field_at( lp ) ) {
            mvwprintz( w_look, point( column, ++line ), c_white, "field: " );
            mvwprintz( w_look, point( column + utf8_width( "field: " ), line ), c_yellow, "%s",
                       fd.first.id().c_str() );
            mvwprintz( w_look, point( column, ++line ), c_white, "age: %s (%d seconds)",
                       to_string( fd.second.get_field_age() ), to_seconds<int>( fd.second.get_field_age() ) );
            mvwprintz( w_look, point( column, ++line ), c_white, "intensity: %d",
                       fd.second.get_field_intensity() );
            const Creature *const causer = fd.second.get_causer( here.world() );
            mvwprintz( w_look, point( column, ++line ), c_white, "causer: %s",
                       causer == nullptr ? "none" : causer->disp_name() );
            mvwprintz( w_look, point( column, ++line ), c_white, "\n" );
        }
    }
}


namespace ccb::legacy_frontends::menus
{

point gameplay_terrain_window_dims()
{
    return point( getmaxx( game_windows( *g ).w_terrain ), getmaxy( game_windows( *g ).w_terrain ) );
}

bool has_gameplay_pixel_minimap()
{
    return static_cast<bool>( game_windows( *g ).w_pixel_minimap );
}

void refresh_gameplay_pixel_minimap( const bool clear_before_refresh )
{
    const catacurses::window &w = game_windows( *g ).w_pixel_minimap;
    if( clear_before_refresh ) {
        werase( w );
    }
    wnoutrefresh( w );
}

void init_curses_interface_bridge()
{
    catacurses::init_interface();
}

void shutdown_curses_interface_bridge()
{
    ccb::domains::systems::set_debug_ui_screen_ready( false );
    catacurses::endwin();
}

void set_curses_cursor_visibility_bridge( const int visibility )
{
    catacurses::curs_set( visibility );
}

void refresh_frontend_invalidated_bridge()
{
    ui_manager::redraw_invalidated();
    catacurses::doupdate();
}

void initialize_imgui_frontend_bridge()
{
    cataimgui::init_colors();
    ImGui::GetPlatformIO().Platform_LocaleDecimalPoint =
        static_cast<unsigned char>( *localeconv()->decimal_point );
}

void reset_imgui_client_bridge()
{
    imclient.reset();
}

void prime_imgui_frame_bridge()
{
    if( imclient ) {
        imclient->new_frame();
        imclient->end_frame();
    }
}

namespace
{

nc_color scent_severity_color( const size_t level )
{
    static const std::array<nc_color, 22> colors = { {
            c_cyan,
            c_light_cyan,
            c_light_blue,
            c_blue,
            c_light_green,
            c_green,
            c_yellow,
            c_pink,
            c_light_red,
            c_red,
            c_magenta,
            c_brown,
            c_cyan_red,
            c_light_cyan_red,
            c_light_blue_red,
            c_blue_red,
            c_light_green_red,
            c_green_red,
            c_yellow_red,
            c_pink_red,
            c_magenta_red,
            c_brown_red,
        }
    };
    return level < colors.size() ? colors[level] : c_dark_gray;
}

} // namespace

game_frontend_windows *create_game_frontend_windows()
{
    return new game_frontend_windows();
}

void destroy_game_frontend_windows( game_frontend_windows *win )
{
    delete win;
}

void draw_scent_map_on_terrain( game &g_inst, const scent_map &scent, const int div,
                                const tripoint_bub_ms &center )
{
    cata_assert( div != 0 );
    const catacurses::window &win = game_windows( g_inst ).w_terrain;
    const point max( getmaxx( win ), getmaxy( win ) );
    for( int x = 0; x < max.x; ++x ) {
        for( int y = 0; y < max.y; ++y ) {
            const int sn = scent.get( center + point( -max.x / 2 + x, -max.y / 2 + y ) ) / div;
            mvwprintz( win, point( x, y ), scent_severity_color( sn / 10 ), "%d", sn % 10 );
        }
    }
}

std::optional<tripoint_bub_ms> get_terrain_mouse_coordinates(
    const game &g_inst, const input_context &ctxt, const point &offset, const bool center_cursor )
{
    return ctxt.get_coordinates( game_windows( g_inst ).w_terrain, offset, center_cursor );
}

struct scoped_main_ui_bridge::impl {
    shared_ptr_fast<ui_adaptor> ui;
    std::optional<input_context> default_mode_ctxt;
    std::optional<input_context::scoped_activation> active_default_mode_ctxt;
    std::optional<ccb::sim::ScopedInteractiveChoiceHandler> interactive_choices;
};

scoped_main_ui_bridge::scoped_main_ui_bridge()
    : pimpl_( std::make_unique<impl>() )
{
    pimpl_->ui = g->create_or_get_main_ui_adaptor();
    if( g != nullptr && !cata_mp::is_server_mode() ) {
        pimpl_->default_mode_ctxt.emplace( get_default_mode_input_context() );
        pimpl_->active_default_mode_ctxt.emplace( *pimpl_->default_mode_ctxt );
        pimpl_->interactive_choices.emplace( g->runtime(), present_choice_spec );
    }
}

scoped_main_ui_bridge::~scoped_main_ui_bridge() = default;

namespace
{
std::unordered_map<const game *, std::unique_ptr<game_frontend_windows>> &legacy_game_windows_map()
{
    static std::unordered_map<const game *, std::unique_ptr<game_frontend_windows>> map;
    return map;
}
} // namespace

void release_legacy_game_windows( const void *game_ptr )
{
    legacy_game_windows_map().erase( static_cast<const game *>( game_ptr ) );
}

} // namespace ccb::legacy_frontends::menus

game_frontend_windows::game_frontend_windows()
    : liveview( std::make_unique<live_view>() )
{
}

game_frontend_windows::~game_frontend_windows() = default;

game_frontend_windows &game_windows( game &g_inst )
{
    if( game_frontend_windows *const existing = g_inst.frontend_windows() ) {
        return *existing;
    }
    auto &slot = ccb::legacy_frontends::menus::legacy_game_windows_map()[&g_inst];
    if( !slot ) {
        slot = std::make_unique<game_frontend_windows>();
    }
    return *slot;
}

const game_frontend_windows &game_windows( const game &g_inst )
{
    if( const game_frontend_windows *const existing = g_inst.frontend_windows() ) {
        return *existing;
    }
    auto &slot = ccb::legacy_frontends::menus::legacy_game_windows_map()[&g_inst];
    if( !slot ) {
        slot = std::make_unique<game_frontend_windows>();
    }
    return *slot;
}
