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

#include "sim/session/frontend_hooks.h"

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
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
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
#include "domains/vehicles/vehicle.h"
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

static const efftype_id effect_ridden_ui( "ridden" );
static const flag_id json_flag_CANNOT_MOVE_ui( "CANNOT_MOVE" );
static const json_character_flag json_flag_BLIND( "BLIND" );

static const ter_str_id ter_t_grave_new( "t_grave_new" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_pit_shallow( "t_pit_shallow" );

static const trap_str_id tr_unfinished_construction_ui( "tr_unfinished_construction" );

static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_INATTENTIVE_ui( "INATTENTIVE" );

static const std::map<creature_size, translation> monster_size_names_ui {
    { creature_size::tiny, to_translation( "size adj", "tiny" ) },
    { creature_size::small, to_translation( "size adj", "small" ) },
    { creature_size::medium, to_translation( "size adj", "medium" ) },
    { creature_size::large, to_translation( "size adj", "large" ) },
    { creature_size::huge, to_translation( "size adj", "huge" ) }
};

void game_tile_info_ui::print_all_tile_info(
    game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
    const std::string_view area_name, int column,
    int &line,
    const int last_line,
    const visibility_variables &cache )
{
    map &here = get_map();

    visibility_type visibility = visibility_type::HIDDEN;
    const bool inbounds = here.inbounds( lp );
    if( inbounds ) {
        visibility = ccb::domains::maps::get_visibility( here,  ccb::domains::maps::apparent_light_at( here,  lp, cache ), cache );
    }
    const Creature *creature = get_creature_tracker().creature_at( lp, true );
    switch( visibility ) {
        case visibility_type::CLEAR: {
            const optional_vpart_position vp = here.veh_at( lp );
            print_terrain_info( g_inst, lp, w_look, area_name, column, line, true );
            print_fields_info( g_inst, lp, w_look, column, line );
            print_trap_info( g_inst, lp, w_look, column, line );
            print_part_con_info( lp, w_look, column, line );
            print_creature_info( g_inst, creature, w_look, column, line, last_line );
            print_vehicle_info( veh_pointer_or_null( vp ), vp ? vp->part_index() : -1, w_look, column, line,
                                last_line );
            print_items_info( g_inst, lp, w_look, column, line, last_line );
            print_graffiti_info( lp, w_look, column, line, last_line );
        }
        break;
        case visibility_type::BOOMER:
        case visibility_type::BOOMER_DARK:
        case visibility_type::DARK:
        case visibility_type::LIT:
        case visibility_type::HIDDEN:
            print_terrain_info( g_inst, lp, w_look, area_name, column, line, false );
            print_visibility_info( w_look, column, line, visibility );

            static std::string raw_description;
            static std::string parsed_description;
            if( creature != nullptr ) {
                const_dialogue d( get_const_talker_for( g_inst.sim_world().u ), get_const_talker_for( *creature ) );
                const enchant_cache::special_vision sees_with_special = g_inst.sim_world().u.enchantment_cache->get_vision( d );
                if( !sees_with_special.is_empty() ) {
                    // handling against re-evaluation and snippet replacement on redraw
                    if( raw_description.empty() ) {
                        const enchant_cache::special_vision_descriptions special_vis_desc =
                            g_inst.sim_world().u.enchantment_cache->get_vision_description_struct( sees_with_special, d );
                        raw_description = special_vis_desc.description.translated();
                        parse_tags( raw_description, *g_inst.sim_world().u.as_character(), *creature );
                        parsed_description = raw_description;
                    }
                    mvwprintw( w_look, point( 1, ++line ), parsed_description );
                }
            } else {
                raw_description.clear();
            }
            break;
    }
    print_debug_info( lp, w_look, column, line );
    if( !inbounds ) {
        return;
    }
    const int max_width = getmaxx( w_look ) - column - 1;

    std::string this_sound = sounds::sound_at( lp );
    if( !this_sound.empty() ) {
        const int lines = fold_and_print( w_look, point( 1, ++line ), max_width, c_light_gray,
                                          _( "From here you heard %s" ),
                                          this_sound );
        line += lines - 1;
    } else {
        // Check other z-levels
        tripoint_bub_ms tmp = lp;
        for( tmp.z() = -OVERMAP_DEPTH; tmp.z() <= OVERMAP_HEIGHT; tmp.z()++ ) {
            if( tmp.z() == lp.z() ) {
                continue;
            }

            std::string zlev_sound = sounds::sound_at( tmp );
            if( !zlev_sound.empty() ) {
                const int lines = fold_and_print( w_look, point( 1, ++line ), max_width, c_light_gray,
                                                  tmp.z() > lp.z() ?
                                                  _( "From above you heard %s" ) : _( "From below you heard %s" ), zlev_sound );
                line += lines - 1;
            }
        }
    }
}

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

    // Print light level on the selected tile.
    std::pair<std::string, nc_color> ll = get_light_level( std::max( 1.0,
        LIGHT_AMBIENT_LIT - here.ambient_light_at( lp ) + 1.0 ) );
    mvwprintz( w_look, point( column, ++line ), c_light_gray, _( "Lighting: " ) );
    mvwprintz( w_look, point( column + utf8_width( _( "Lighting: " ) ), line ), ll.second, ll.first );

    // Print the terrain and any furntiure on the tile below and whether it is walkable.
    if( lp.z() > -OVERMAP_DEPTH && !ccb::domains::maps::has_floor( here,  lp ) ) {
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
    if( creature != nullptr && ( g_inst.sim_world().u.sees( here, *creature ) || creature == &g_inst.sim_world().u ) ) {
        line = creature_ui::print_info( *creature, w_look, ++line, vLines, column );
    }
}

void game_tile_info_ui::print_vehicle_info( const vehicle *veh, int veh_part,
        const catacurses::window &w_look, const int column, int &line, const int last_line )
{
    if( veh ) {
        // Print the name of the vehicle.
        if( veh->is_appliance() ) {
            mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----APPLIANCE-----" ) );
        } else {
            mvwprintz( w_look, point( column, ++line ), c_light_blue, _( "-----VEHICLE-----" ) );
        }
        mvwprintz( w_look, point( column, ++line ), c_white, "%s", veh->name );
        // Then the list of parts on that tile.
        line = vehicle_ui::print_part_list( *veh, w_look, ++line, last_line, getmaxx( w_look ), veh_part );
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

void game_tile_info_ui::pre_print_all_tile_info( game &g_inst, const tripoint_bub_ms &lp,
        const catacurses::window &w_info, int &first_line, const int last_line,
        const visibility_variables &cache )
{
    map &here = get_map();

    // get global area info according to look_around caret position
    tripoint_abs_omt omp( coords::project_to<coords::omt>( here.get_abs( lp ) ) );
    const oter_id &cur_ter_m = overmap_buffer.ter( omp );
    om_vision_level vision = overmap_buffer.seen( omp );
    // we only need the area name and then pass it to print_all_tile_info() function below
    const std::string area_name = cur_ter_m->get_name( vision );
    print_all_tile_info( g_inst, lp, w_info, area_name, 1, first_line, last_line, cache );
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
    ccb::sim::session::set_debug_ui_screen_ready( false );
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
};

scoped_main_ui_bridge::scoped_main_ui_bridge()
    : pimpl_( std::make_unique<impl>( impl{ g->create_or_get_main_ui_adaptor() } ) )
{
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

namespace
{

std::optional<char32_t> get_map_memory_symbol_at( const tripoint_bub_ms &p )
{
    const memorized_tile &mt =
        ccb::domains::character::get_memorized_tile( get_avatar(), get_map().get_abs( p ) );
    if( mt.symbol != 0 ) {
        return mt.symbol;
    }
    return std::nullopt;
}

} // namespace

void map_draw_ui::draw( map &here, const catacurses::window &w, const tripoint_bub_ms &center )
{
    if( is_draw_tiles_mode() ) {
        return;
    }

    g->reset_light_level();

    here.update_visibility_cache( center.z() );
    const visibility_variables &cache = here.get_visibility_variables_cache();

    const auto &visibility_cache = here.get_cache_ref( center.z() ).visibility_cache;

    int wnd_h = getmaxy( w );
    int wnd_w = getmaxx( w );
    const tripoint_bub_ms offs = center - tripoint_rel_ms( wnd_w / 2, wnd_h / 2, 0 );

    const point_bub_ms min_mm_reg{
        std::min( 0, offs.x() ),
        std::min( 0, offs.y() )
    };
    const point_bub_ms max_mm_reg{
        std::max( MAPSIZE_X, offs.x() + wnd_w ),
        std::max( MAPSIZE_Y, offs.y() + wnd_h )
    };
    avatar &player_character = get_avatar();
    ccb::domains::character::prepare_map_memory_region(
        player_character,
        here.get_abs( { min_mm_reg, center.z() } ),
        here.get_abs( { max_mm_reg, center.z() } ) );

    const auto draw_background = [&]( const tripoint_bub_ms & p ) {
        int sym = ' ';
        nc_color col = c_black;
        if( const std::optional<char32_t> memorized_symbol = get_map_memory_symbol_at( p ) ) {
            sym = *memorized_symbol;
            col = c_brown;
        }
        wputch( w, col, sym );
    };

    const auto draw_vision_effect = [&]( const visibility_type vis ) -> bool {
        int sym = '#';
        nc_color col;
        switch( vis )
        {
            case visibility_type::LIT:
                col = c_light_gray;
                break;
            case visibility_type::BOOMER:
                col = c_pink;
                break;
            case visibility_type::BOOMER_DARK:
                col = c_magenta;
                break;
            default:
                return false;
        }
        wputch( w, col, sym );
        return true;
    };

    drawsq_params params = drawsq_params().memorize( true );
    for( int wy = 0; wy < wnd_h; wy++ ) {
        for( int wx = 0; wx < wnd_w; wx++ ) {
            wmove( w, point( wx, wy ) );
            const tripoint_bub_ms p = offs + tripoint_rel_ms( wx, wy, 0 );
            if( !here.inbounds( p ) ) {
                draw_background( p );
                continue;
            }

            const lit_level lighting = visibility_cache[p.x()][p.y()];
            const visibility_type vis = ccb::domains::maps::get_visibility( here,  lighting, cache );

            if( draw_vision_effect( vis ) ) {
                continue;
            }

            if( vis == visibility_type::HIDDEN || vis == visibility_type::DARK ) {
                draw_background( p );
                continue;
            }

            const const_maptile curr_maptile =
                ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ),  p );
            params
            .low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );
            if( draw_maptile( here, w, p, curr_maptile, params ) ) {
                continue;
            }
            const const_maptile tile_below =
                ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ),  p + tripoint::below );
            draw_from_above( here, w, p + tripoint::below, tile_below, params );
        }
    }

    half_open_rectangle<point_bub_ms> display( offs.xy(), offs.xy() + point( wnd_w, wnd_h ) );
    drawsq_params mm_params = drawsq_params().memorize( true ).output( false );
    for( int y = 0; y < MAPSIZE_Y; y++ ) {
        for( int x = 0; x < MAPSIZE_X; x++ ) {
            const tripoint_bub_ms p( x, y, center.z() );
            if( display.contains( p.xy() ) ) {
                continue;
            }

            const lit_level lighting = visibility_cache[p.x()][p.y()];
            const visibility_type vis = ccb::domains::maps::get_visibility( here,  lighting, cache );

            if( vis != visibility_type::CLEAR ) {
                continue;
            }

            const const_maptile curr_maptile =
                ccb::domains::maps::maptile_at_internal( const_cast<const map &>( here ),  p );
            mm_params
            .low_light( lighting == lit_level::LOW )
            .bright_light( lighting == lit_level::BRIGHT );

            draw_maptile( here, w, p, curr_maptile, mm_params );
        }
    }
}

void map_draw_ui::drawsq( const map &here, const catacurses::window &w, const tripoint_bub_ms &p,
                          const drawsq_params &params )
{
    if( is_draw_tiles_mode() ) {
        if( params.highlight() ) {
            g->draw_highlight( p );
        }
        return;
    }

    if( !here.inbounds( p ) ) {
        return;
    }

    const ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
            ( g != nullptr ? &g->runtime() : nullptr );
    const tripoint_bub_ms fallback_center = ( wr != nullptr && wr->primary_avatar() != nullptr ) ?
                                            wr->u().pos_bub() : tripoint_bub_ms::zero;
    const tripoint_bub_ms view_center = params.center_or( fallback_center );
    const int k = p.x() + getmaxx( w ) / 2 - view_center.x();
    const int j = p.y() + getmaxy( w ) / 2 - view_center.y();
    if( k < 0 || k >= getmaxx( w ) || j < 0 || j >= getmaxy( w ) ) {
        return;
    }
    wmove( w, point( k, j ) );

    const const_maptile tile = here.maptile_at( p );
    if( draw_maptile( here, w, p, tile, params ) ) {
        return;
    }

    tripoint_bub_ms below( p + tripoint::below );
    const const_maptile tile_below = here.maptile_at( below );
    draw_from_above( here, w, below, tile_below, params );
}

bool map_draw_ui::draw_maptile( const map &here, const catacurses::window &w,
                                const tripoint_bub_ms &p, const const_maptile &curr_maptile,
                                const drawsq_params &params )
{
    drawsq_params param = params;
    nc_color tercol;
    const ter_t &curr_ter = params.terrain_override().is_null()
                            ? curr_maptile.get_ter_t() : params.terrain_override().obj();
    const furn_id actual_furn = curr_maptile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn =
        params.furniture_override().is_null() && !actual_furn ?
        ccb::domains::maps::vehicle_ladder_furniture_at( here,  p ) : std::nullopt;
    const furn_t *curr_furn = &curr_maptile.get_furn_t();
    if( !params.furniture_override().is_null() ) {
        curr_furn = &params.furniture_override().obj();
    } else if( vehicle_ladder_furn ) {
        curr_furn = &vehicle_ladder_furn->obj();
    }
    const trap &curr_trap = curr_maptile.get_trap().obj();
    const field &curr_field = curr_maptile.get_field();
    int sym;
    int memory_sym;
    bool hi = false;
    bool graf = false;
    bool draw_item_sym = false;

    const time_point now = calendar::turn;
    if( curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ) {
        memory_sym = sym = ccb::domains::maps::determine_wall_corner( here,  p );
        tercol = curr_ter.color( now );
    } else {
        memory_sym = sym = curr_ter.symbol( now );
        tercol = curr_ter.color( now );
    }

    avatar &player_character = get_avatar();
    if( curr_furn->id ) {
        sym = curr_furn->symbol( now );
        tercol = curr_furn->color( now );
        if( !vehicle_ladder_furn && !( player_character.get_grab_type() == object_type::FURNITURE
                                       && p == player_character.pos_bub() + player_character.body_state().grab_point ) ) {
            memory_sym = sym;
        }
    }
    if( curr_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
        curr_ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
        !player_character.is_underwater() ) {
        param.show_items( false );
    }
    if( curr_trap.can_see( p, player_character ) ) {
        tercol = curr_trap.color;
        if( curr_trap.sym == '%' ) {
            // Cosmetic glyph cycling must not consume the simulation RNG stream.
            static std::mt19937 tile_info_cosmetic_rng( 0x5eed1235u );
            static std::uniform_int_distribution<int> cosmetic_sym_dist( 1, 5 );
            switch( cosmetic_sym_dist( tile_info_cosmetic_rng ) ) {
                case 1:
                    memory_sym = sym = '*';
                    break;
                case 2:
                    memory_sym = sym = '0';
                    break;
                case 3:
                    memory_sym = sym = '8';
                    break;
                case 4:
                    memory_sym = sym = '&';
                    break;
                case 5:
                    memory_sym = sym = '+';
                    break;
            }
        } else {
            memory_sym = sym = curr_trap.sym;
        }
    }
    if( ccb::domains::maps::partial_con_at( const_cast<map &>( here ),  p ) != nullptr ) {
        tercol = tr_unfinished_construction_ui->color;
        memory_sym = sym = tr_unfinished_construction_ui->sym;
    }
    if( curr_field.field_count() > 0 ) {
        const field_type_id &fid = curr_field.displayed_field_type();
        const field_entry *fe = curr_field.find_field( fid );
        const std::string field_symbol = fid->get_symbol();
        if( field_symbol == "&" || fe == nullptr ) {
            // invisible field
        } else if( field_symbol == "*" ) {
            // Cosmetic glyph cycling must not consume the simulation RNG stream.
            static std::mt19937 field_cosmetic_rng( 0x5eed1235u );
            static std::uniform_int_distribution<int> field_sym_dist( 1, 5 );
            switch( field_sym_dist( field_cosmetic_rng ) ) {
                case 1:
                    memory_sym = sym = '*';
                    break;
                case 2:
                    memory_sym = sym = '0';
                    break;
                case 3:
                    memory_sym = sym = '8';
                    break;
                case 4:
                    memory_sym = sym = '&';
                    break;
                case 5:
                    memory_sym = sym = '+';
                    break;
            }
        } else {
            draw_item_sym = ( field_symbol == "%" );
            if( ( field_symbol != "%" && fid.obj().priority > 1 ) || ( field_symbol != "%" &&
                    sym == '.' ) )  {
                memory_sym = sym = static_cast<uint8_t>( field_symbol[0] );
            }
            tercol = fe->color();
        }
    }

    std::string item_sym;

    if( param.show_items() && curr_maptile.get_item_count() > 0 &&
        ccb::domains::maps::sees_some_items( here,  p, player_character ) ) {
        if( sym != '.' && sym != '%' && !draw_item_sym ) {
            hi = true;
        } else {
            item_sym = curr_maptile.get_uppermost_item().symbol();
            if( !draw_item_sym ) {
                tercol = curr_maptile.get_uppermost_item().color();
            }
            if( curr_maptile.get_item_count() > 1 ) {
                param.highlight( !param.highlight() );
            }
        }
    }

    int veh_part = 0;
    const vehicle *veh = ccb::domains::maps::veh_at_internal( here,  p, veh_part );
    if( veh != nullptr ) {
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile( *(veh),  veh->part( veh_part ).mount_pos3() );
        sym = vd.symbol_curses;
        tercol = vd.color;
        item_sym.clear();

        if( !veh->forward_velocity() && !veh->player_in_control( here, player_character )
            && !( player_character.get_grab_type() == object_type::VEHICLE
                  && veh->get_points().count( ( player_character.pos_abs() +
                                                player_character.body_state().grab_point ) ) ) ) {
            memory_sym = sym;
        }
        if( !vd.carried_furn.empty() ) {
            furn_str_id furn( vd.carried_furn );
            sym = furn->symbol( now );
            tercol = furn->color( now );
        }
    }

    if( param.memorize() && ccb::domains::maps::memory_cache_ter_is_dirty( here,  p ) ) {
        ccb::domains::character::memorize_symbol( player_character, here.get_abs( p ), memory_sym );
        ccb::domains::maps::memory_cache_ter_set_dirty( here,  p, false );
    }

    if( curr_maptile.has_graffiti() ) {
        graf = true;
    }

    const auto u_vision = ccb::domains::character::get_vision_modes( player_character );
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = param.bright_light() ? c_white : c_light_green;
    } else if( param.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( param.highlight() ) {
        tercol = invert_color( tercol );
    } else if( hi ) {
        tercol = hilite( tercol );
    } else if( graf ) {
        tercol = red_background( tercol );
    }

    if( item_sym.empty() && sym == ' ' ) {
        if( !here.supports_zlevels() || p.z() <= -OVERMAP_DEPTH ||
            !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            tercol = c_black;
        } else {
            return false;
        }
    }

    if( params.output() ) {
        if( item_sym.empty() ) {
            wputch( w, tercol, sym );
        } else {
            wprintz( w, tercol, item_sym );
        }
    }
    return true;
}

void map_draw_ui::draw_from_above( const map &here, const catacurses::window &w,
                                   const tripoint_bub_ms &p, const const_maptile &curr_tile,
                                   const drawsq_params &params )
{
    static const int AUTO_WALL_PLACEHOLDER = 2;

    nc_color tercol = c_dark_gray;
    int sym = ' ';

    const ter_t &curr_ter = curr_tile.get_ter_t();
    const furn_id actual_furn = curr_tile.get_furn();
    const std::optional<furn_id> vehicle_ladder_furn = !actual_furn ?
        ccb::domains::maps::vehicle_ladder_furniture_at( here,  p ) : std::nullopt;
    const furn_t *curr_furn = vehicle_ladder_furn ? &vehicle_ladder_furn->obj() :
                              &curr_tile.get_furn_t();
    int part_below;
    const vehicle *veh;
    const time_point now = calendar::turn;
    if( curr_furn->has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        sym = curr_furn->symbol( now );
        tercol = curr_furn->color( now );
    } else if( curr_furn->movecost < 0 ) {
        sym = '.';
        tercol = curr_furn->color( now );
    } else if( ( veh = ccb::domains::maps::veh_at_internal( here,  p, part_below ) ) != nullptr ) {
        const vpart_position vpp( const_cast<vehicle &>( *veh ), part_below );
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile( *(veh),  vpp.mount_pos3(), true, true, true );
        const int roof = veh->roof_at_part( part_below );
        sym = vd.symbol_curses;
        tercol = roof >= 0 || vpp.obstacle_at_part() ? c_light_gray : c_light_gray_cyan;
    } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_SEEN_FROM_ABOVE ) ) {
        if( curr_ter.has_flag( ter_furn_flag::TFLAG_AUTO_WALL_SYMBOL ) ) {
            sym = AUTO_WALL_PLACEHOLDER;
        } else if( curr_ter.has_flag( ter_furn_flag::TFLAG_RAMP ) ) {
            sym = '>';
        } else {
            sym = curr_ter.symbol( now );
        }
        tercol = curr_ter.color( now );
    } else if( curr_ter.movecost == 0 ) {
        sym = '.';
        tercol = curr_ter.color( now );
    } else if( !curr_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        sym = '.';
        if( curr_ter.color( now ) != c_cyan ) {
            tercol = cyan_background( curr_ter.color( now ) );
        } else {
            tercol = c_black_cyan;
        }
    } else {
        sym = curr_ter.symbol( now );
        tercol = curr_ter.color( now );
    }

    if( sym == AUTO_WALL_PLACEHOLDER ) {
        sym = ccb::domains::maps::determine_wall_corner( here,  p );
    }

    const std::bitset<NUM_VISION_MODES> &u_vision = ccb::domains::character::get_vision_modes( get_player_character() );
    if( u_vision[BOOMERED] ) {
        tercol = c_magenta;
    } else if( u_vision[NV_GOGGLES] ) {
        tercol = params.bright_light() ? c_white : c_light_green;
    } else if( params.low_light() || u_vision[DARKNESS] ) {
        tercol = c_dark_gray;
    }

    if( params.highlight() ) {
        tercol = invert_color( tercol );
    }

    if( params.output() ) {
        wputch( w, tercol, sym );
    }
}

int creature_ui::print_monster_info( const monster &m, const catacurses::window &w, int vStart,
                                     int vLines, int column )
{
    const map &here = get_map();

    const int vEnd = vStart + vLines;
    const int max_width = getmaxx( w ) - column - 1;
    std::ostringstream oss;

    mvwprintz( w, point( column, vStart++ ), c_light_blue, _( "-----CREATURE-----" ) );

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman = ( g != nullptr && g->runtime().worlds() != nullptr ) ?
                                        &g->runtime().worlds()->get_mod_manager() : nullptr;
        oss << get_tag_from_color( c_white ) << get_origin( m.type->src, mman ) << "</color>" << "\n";
    }

    if( debug_mode ) {
        oss << colorize( m.type->id.str(), c_white );
    }
    oss << "\n";

    nc_color bar_color = c_white;
    std::string bar_str;
    m.get_HP_Bar( bar_color, bar_str );
    oss << get_tag_from_color( bar_color ) << bar_str << "</color>";
    oss << "<color_white>" << std::string( 5 - utf8_width( bar_str ), '.' ) << "</color> ";
    oss << get_tag_from_color( m.basic_symbol_color() ) << m.name() << "</color> ";
    oss << "<color_h_white>" << m.get_effect_status() << "</color>";
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, oss.str() );

    Character &pc = get_player_character();
    bool sees_player = m.sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE_ui );

    std::pair<std::string, nc_color> att = m.get_attitude();
    if( player_knows ) {
        mvwprintz( w, point( column, vStart++ ), att.second, att.first );
    }

    const std::string difficulty_str = debug_mode ?
                                       _( "Difficulty " ) + std::to_string( m.type->get_total_difficulty() ) :
                                       m.type->get_difficulty_description();
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, difficulty_str );

    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, player_knows &&
                                  sees_player ? c_red : c_green,
                                  senses_str );
    }

    const std::string speed_desc = monster::speed_description(
                                       pc,
                                       m.speed_rating(),
                                       m.has_flag( mon_flag_IMMOBILE ) || m.has_flag( json_flag_CANNOT_MOVE_ui ),
                                       m.type->speed_desc );
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, speed_desc );

    std::vector<std::string> lines = foldstring( m.type->get_description(), max_width );
    int numlines = lines.size();
    wattron( w, c_light_gray );
    for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
        mvwprintw( w, point( column, vStart++ ), lines[i] );
    }

    if( !m.mission_fused.empty() ) {
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
            enumerate_as_string( m.mission_fused ) );
        lines = foldstring( fused_desc, max_width );
        numlines = lines.size();
        for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
            mvwprintw( w, point( column, ++vStart ), lines[i] );
        }
    }
    wattroff( w, c_light_gray );

    if( !m.type->petfood.food.empty() ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, c_light_blue,
                                  _( "Seems to be familiar with people and could be tamed with:" ) );

        for( std::string food_category : m.type->petfood.food ) {
            std::vector<const itype *> food_items = Item_factory::find( [&]( const itype & t ) {
                return t.use_methods.count( "PETFOOD" ) && t.comestible &&
                       t.comestible->petfood.count( food_category );
            } );
            for( const itype *food_item_type : food_items ) {
                mvwprintz( w, point( column, ++vStart ), c_white, food_item_type->nname( 1 ) );
            }
        }
    }

    if( m.has_effect( effect_ridden_ui ) && m.mounted_player ) {
        mvwprintz( w, point( column, ++vStart ), c_white, _( "Rider: %s" ), m.mounted_player->disp_name() );
    }

    if( m.size_bonus > 0 ) {
        mvwprintz( w, point( column, ++vStart ), c_light_gray, _( " It is %s." ),
                   monster_size_names_ui.at( m.get_size() ) );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = m.type->get_picture_id();
        if( art.is_valid() ) {
            for( const std::string &line : art->picture ) {
                fold_and_print( w, point( column, ++vStart ), max_width, c_white, line );
            }
        }
    }
    return ++vStart;
}

void monster::print_info_imgui() const
{
    const map &here = get_map();

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() :
                ( g != nullptr ? &g->runtime() : nullptr );
        const mod_manager *const mman = ( wr != nullptr && wr->worlds() != nullptr ) ?
                                        &wr->worlds()->get_mod_manager() : nullptr;
        ImGui::TextUnformatted( get_origin( type->src, mman ).c_str() );
    }
    if( debug_mode ) {
        ImGui::TextUnformatted( type->id.c_str() );
    }
    ImGui::NewLine();

    nc_color bar_color = c_white;
    std::string bar_str;
    get_HP_Bar( bar_color, bar_str );
    ImGui::TextColored( bar_color, "%s", bar_str.c_str() );
    std::string unbar_str = std::string( 5 - utf8_width( bar_str ), '.' );
    ImGui::SameLine( 0, 0 );
    ImGui::TextColored( c_white, "%s", unbar_str.c_str() );
    nc_color symbol_color = basic_symbol_color();
    ImGui::SameLine();
    ImGui::TextColored( symbol_color, "%s %s", name().c_str(),
                        get_effect_status().c_str() );

    if( debug_mode ) {
        dialogue d( get_talker_for( const_cast<monster *>( this ) ), get_talker_for( get_avatar() ) );
        for( const std::pair<const std::string, mtype_special_attack> &attack : type->special_attacks ) {
            ImGui::Text( "%s: %g", attack.first.c_str(), attack.second->cooldown.evaluate( d ) );
        }
    }

    Character &pc = get_player_character();
    bool sees_player = sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE_ui );

    std::pair<std::string, nc_color> att = get_attitude();
    if( player_knows ) {
        ImGui::TextColored( att.second, "%s", att.first.c_str() );
    }

    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        cataimgui::draw_colored_text( senses_str, ( player_knows && sees_player ) ? c_red : c_green );
    }

    const std::string speed_desc = speed_description(
                                       pc,
                                       speed_rating(),
                                       has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE_ui ),
                                       type->speed_desc );
    cataimgui::draw_colored_text( speed_desc, c_white );

    ImGui::NewLine();
    ImGui::TextWrapped( "%s", type->get_description().c_str() );
    ImGui::NewLine();

    if( !mission_fused.empty() ) {
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
            enumerate_as_string( mission_fused ) );
        ImGui::TextWrapped( "%s", fused_desc.c_str() );
    }

    if( has_effect( effect_ridden_ui ) && mounted_player ) {
        ImGui::Text( _( "Rider: %s" ), mounted_player->disp_name().c_str() );
    }

    if( size_bonus > 0 ) {
        ImGui::Text( _( " It is %s." ), monster_size_names_ui.at( get_size() ).translated().c_str() );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = type->get_picture_id();
        if( art.is_valid() ) {
            cataimgui::PushMonoFont();
            for( const std::string &line : art->picture ) {
                cataimgui::draw_colored_text( line, c_white );
            }
            ImGui::PopFont();
        }
    }
}

bool is_valid_in_w_terrain( const point_rel_ms &p )
{
    return p.x() >= 0 && p.x() < TERRAIN_WINDOW_WIDTH && p.y() >= 0 && p.y() < TERRAIN_WINDOW_HEIGHT;
}
#if defined(TUI)
    extern void check_encoding(); // NOLINT
    extern void ensure_term_size(); // NOLINT
#endif

void game_ui::init_ui()
{
    static bool first_init = true;

    if( first_init ) {
#if defined(TUI)
        check_encoding();
#endif

        first_init = false;

#if defined(TILES)
        pixel_minimap_option = get_option<bool>( "PIXEL_MINIMAP" );
        if( get_option<std::string>( "PIXEL_MINIMAP_BG" ) == "theme" ) {
            SDL_Color pixel_minimap_color = curses_color_to_SDL( c_black );
            pixel_minimap_r = pixel_minimap_color.r;
            pixel_minimap_g = pixel_minimap_color.g;
            pixel_minimap_b = pixel_minimap_color.b;
            pixel_minimap_a = pixel_minimap_color.a;
        } else {
            pixel_minimap_r = 0x00;
            pixel_minimap_g = 0x00;
            pixel_minimap_b = 0x00;
            pixel_minimap_a = 0xFF;
        }
#endif // TILES
    }

#if !defined(TUI)
    TERMX = get_terminal_width();
    TERMY = get_terminal_height();

    get_options().get_option( "TERMINAL_X" ).setValue( TERMX * get_scaling_factor() );
    get_options().get_option( "TERMINAL_Y" ).setValue( TERMY * get_scaling_factor() );
    get_options().save();
#else
    TERMY = getmaxy( catacurses::stdscr );
    TERMX = getmaxx( catacurses::stdscr );

    ensure_term_size();

    if( TERMY % 2 ) {
        FULL_SCREEN_HEIGHT = EVEN_MINIMUM_TERM_HEIGHT + 1;
    } else {
        FULL_SCREEN_HEIGHT = EVEN_MINIMUM_TERM_HEIGHT;
    }
#endif
}

void game::toggle_fullscreen()
{
#if !defined(TILES)
    fullscreen = !fullscreen;
    mark_main_ui_adaptor_resize();
#else
    toggle_fullscreen_window();
#endif
}

void game::toggle_pixel_minimap() const
{
#if defined(TILES)
    if( pixel_minimap_option ) {
        clear_window_area( game_windows( *this ).w_pixel_minimap );
    }
    pixel_minimap_option = !pixel_minimap_option;
    mark_main_ui_adaptor_resize();
#endif // TILES
}

bool game::is_tileset_isometric() const
{
#if defined(TILES)
    return use_tiles && tilecontext && tilecontext->is_isometric();
#else
    return false;
#endif
}

void game::reload_tileset()
{
#if defined(TILES)
    ui_adaptor ui( ui_adaptor::disable_uis_below {} );
    try {
        closetilecontext->reinit();
        closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                        false, true, true, false );
        closetilecontext->do_tile_loading_report();

        tilecontext = closetilecontext;
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the tileset failed: %s" ), err.what() );
        if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    if( use_far_tiles ) {
        try {
            if( fartilecontext->is_valid() ) {
                fartilecontext->reinit();
            }
            fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                          false, true, true, false );
            fartilecontext->do_tile_loading_report();
        } catch( const std::exception &err ) {
            const std::string msg = string_format( _( "Loading the zoomed out tileset failed: %s" ),
                                                   err.what() );
            if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset_far", msg ) ) {
                add_msg( m_bad, "%s", msg );
            }
        }
    }
    try {
        overmap_tilecontext->reinit();
        overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                           false, true, true, true );
        overmap_tilecontext->do_tile_loading_report();
    } catch( const std::exception &err ) {
        const std::string msg = string_format( _( "Loading the overmap tileset failed: %s" ), err.what() );
        if( ccb::legacy_frontends::menus::notify_popup( "game::reload_tileset_overmap", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
    }
    g->reset_zoom();
    g->mark_main_ui_adaptor_resize();
#endif // TILES
}

void game::temp_exit_fullscreen()
{
    if( fullscreen ) {
        was_fullscreen = true;
        toggle_fullscreen();
    } else {
        was_fullscreen = false;
    }
}

void game::reenter_fullscreen()
{
    if( was_fullscreen ) {
        if( !fullscreen ) {
            toggle_fullscreen();
        }
    }
}

shared_ptr_fast<ui_adaptor> game::create_or_get_main_ui_adaptor()
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( !ui ) {
        main_ui_adaptor = ui = make_shared_fast<ui_adaptor>();
        ui->on_redraw( []( ui_adaptor & ui ) {
            g->draw( ui );
        } );
        ui->on_screen_resize( [this]( ui_adaptor & ui ) {
            const int sidebar_left = panel_manager::get_manager().get_width_left();
            const int sidebar_right = panel_manager::get_manager().get_width_right();

            TERRAIN_WINDOW_HEIGHT = TERMY;
            TERRAIN_WINDOW_WIDTH = TERMX - ( sidebar_left + sidebar_right );
            TERRAIN_WINDOW_TERM_WIDTH = TERRAIN_WINDOW_WIDTH;
            TERRAIN_WINDOW_TERM_HEIGHT = TERRAIN_WINDOW_HEIGHT;

            to_map_font_dimension( TERRAIN_WINDOW_WIDTH, TERRAIN_WINDOW_HEIGHT );

            POSX = TERRAIN_WINDOW_WIDTH / 2;
            POSY = TERRAIN_WINDOW_HEIGHT / 2;

            game_frontend_windows &wins = game_windows( *this );
            wins.w_terrain = wins.w_terrain_ptr = catacurses::newwin( TERRAIN_WINDOW_HEIGHT,
                TERRAIN_WINDOW_WIDTH,
                point( sidebar_left, 0 ) );

            wins.w_minimap = wins.w_minimap_ptr = catacurses::newwin( MINIMAP_HEIGHT, MINIMAP_WIDTH,
                point::zero );

            wins.w_pixel_minimap = catacurses::newwin( 1, 1, point::zero );

            ui.position_from_window( catacurses::stdscr );
        } );
        ui->mark_resize();
    }
    return ui;
}

void game::invalidate_main_ui_adaptor() const
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->invalidate_ui();
    }
}

void game::mark_main_ui_adaptor_resize() const
{
    shared_ptr_fast<ui_adaptor> ui = main_ui_adaptor.lock();
    if( ui ) {
        ui->mark_resize();
    }
}

game_draw_callback_t::game_draw_callback_t( const std::function<void()> &cb )
    : cb( cb )
{
}

game_draw_callback_t::~game_draw_callback_t()
{
    if( added ) {
        g->invalidate_main_ui_adaptor();
    }
}

void game_draw_callback_t::operator()()
{
    if( cb ) {
        cb();
    }
}

void game::add_draw_callback( const shared_ptr_fast<draw_callback_t> &cb )
{
    draw_callbacks.erase(
        std::remove_if( draw_callbacks.begin(), draw_callbacks.end(),
    []( const weak_ptr_fast<draw_callback_t> &cbw ) {
        return cbw.expired();
    } ),
    draw_callbacks.end()
    );
    draw_callbacks.emplace_back( cb );
    cb->set_added( true );
    invalidate_main_ui_adaptor();
}

void game::draw( ui_adaptor &ui )
{
    if( !should_draw ) {
        return;
    }

    map &here = get_map();

    if( test_mode ) {
        return;
    }

    try_activate_zone_sort_viewport();

    const tripoint_rel_ms real_offset = sim_world().u.mind().view_offset;
    const ccb::domains::character::zone_sort_viewport_t &zone_viewport =
        ccb::domains::character::player_session( sim_world().u ).zone_sort_viewport;
    if( zone_viewport.active ) {
        sim_world().u.mind().view_offset = here.get_bub( zone_viewport.center ) - sim_world().u.pos_bub( here );
    }

    ter_view_p.z() = ( sim_world().u.pos_bub() + sim_world().u.mind().view_offset ).z();
    ccb::domains::maps::build_map_cache( here,  ter_view_p.z() );
    here.update_visibility_cache( ter_view_p.z() );

    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    werase( w_ter );
    void_blink_curses();
    draw_ter();
    draw_vehicle_guidance();
    for( auto it = draw_callbacks.begin(); it != draw_callbacks.end(); ) {
        shared_ptr_fast<draw_callback_t> cb = it->lock();
        if( cb ) {
            ( *cb )();
            ++it;
        } else {
            it = draw_callbacks.erase( it );
        }
    }
    draw_async_anim_curses();
    if( blink_active_phase ) {
        draw_blink_curses();
    }
    wnoutrefresh( w_ter );

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        android_hud::publish_snapshot( u, static_cast<int>( safe_mode ) );
    } else {
        draw_panels( true );
    }
#else
    draw_panels( true );
#endif

    ui.set_cursor( w_ter, -sim_world().u.mind().view_offset.xy().raw() + point( POSX, POSY ) );

    sim_world().u.mind().view_offset = real_offset;
}

void game_tile_info_ui::draw_pixel_minimap( game &g_inst, const catacurses::window &w )
{
    game_windows( g_inst ).w_pixel_minimap = w;
}

bool game::is_in_viewport( const tripoint_bub_ms &p, int margin ) const
{
    map &here = get_map();

    const tripoint_rel_ms diff( sim_world().u.pos_bub( here ) + sim_world().u.mind().view_offset - p );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;

    return ( std::abs( diff.x() ) <= getmaxx( w_ter ) / 2 - margin ) &&
           ( std::abs( diff.y() ) <= getmaxy( w_ter ) / 2 - margin );
}

#if defined(TILES)
    static constexpr int MAXIMUM_ZOOM_LEVEL = 4;
#endif

void game::zoom_out()
{
#if defined(TILES)
    if( uistate.tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
        uistate.tileset_zoom = uistate.tileset_zoom / 2;
    } else {
        uistate.tileset_zoom = 64;
    }
    rescale_tileset( uistate.tileset_zoom );
#endif
}

void game::zoom_out_overmap()
{
#if defined(TILES)
    if( uistate.overmap_tileset_zoom > MAXIMUM_ZOOM_LEVEL ) {
        uistate.overmap_tileset_zoom /= 2;
    } else {
        uistate.overmap_tileset_zoom = 64;
    }
    overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
#endif
}

void game::zoom_in()
{
#if defined(TILES)
    if( uistate.tileset_zoom == 64 ) {
        uistate.tileset_zoom = MAXIMUM_ZOOM_LEVEL;
    } else {
        uistate.tileset_zoom = uistate.tileset_zoom * 2;
    }
    rescale_tileset( uistate.tileset_zoom );
#endif
}

void game::zoom_in_overmap()
{
#if defined(TILES)
    if( uistate.overmap_tileset_zoom == 64 ) {
        uistate.overmap_tileset_zoom = MAXIMUM_ZOOM_LEVEL;
    } else {
        uistate.overmap_tileset_zoom *= 2;
    }
    overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
#endif
}

void game::reset_zoom()
{
#if defined(TILES)
    uistate.tileset_zoom = DEFAULT_TILESET_ZOOM;
    rescale_tileset( uistate.tileset_zoom );
#endif // TILES
}

void game::set_zoom( const int level )
{
#if defined(TILES)
    const int safe_level = level > 0 ? level : DEFAULT_TILESET_ZOOM;
    if( uistate.tileset_zoom != safe_level ) {
        uistate.tileset_zoom = safe_level;
        rescale_tileset( uistate.tileset_zoom );
    }
#else
    static_cast<void>( level );
#endif // TILES
}

void game::set_overmap_zoom( const int level )
{
#if defined(TILES)
    const int safe_level = level > 0 ? level : DEFAULT_TILESET_ZOOM;
    if( uistate.overmap_tileset_zoom != safe_level ) {
        uistate.overmap_tileset_zoom = safe_level;
        overmap_tilecontext->set_draw_scale( uistate.overmap_tileset_zoom );
    }
#else
    static_cast<void>( level );
#endif // TILES
}

int game::get_zoom() const
{
#if defined(TILES)
    return uistate.tileset_zoom;
#else
    return DEFAULT_TILESET_ZOOM;
#endif
}

#if defined(TILES)
bool game::take_screenshot( std::string_view path ) const
{
    return save_screenshot( std::string( path ) );
}

bool game::take_screenshot() const
{
    cata_path map_directory = PATH_INFO::world_base_save_path() / "screenshots";
    assure_dir_exist( map_directory );

    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string tmp_file_name = string_format( "[%s]_%s.png", get_player_character().get_name(),
        timestamp_now() );

    std::string file_name = ensure_valid_file_name( tmp_file_name );
    cata_path current_file_path = map_directory / file_name;

    if( take_screenshot( current_file_path.generic_u8string() ) ) {
        const std::string msg = string_format( _( "Successfully saved your screenshot to: %s" ),
                                               map_directory );
        if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_ok", msg ) ) {
            add_msg( m_info, "%s", msg );
        }
        return true;
    } else {
        const std::string msg = _( "An error occurred while trying to save the screenshot." );
        if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_err", msg ) ) {
            add_msg( m_bad, "%s", msg );
        }
        return false;
    }
}
#else
bool game::take_screenshot( std::string_view /*path*/ ) const
{
    return false;
}

bool game::take_screenshot() const
{
    const std::string msg = _( "This binary was not compiled with tiles support." );
    if( ccb::legacy_frontends::menus::notify_popup( "game::take_screenshot_no_tiles", msg ) ) {
        add_msg( m_info, "%s", msg );
    }
    return false;
}
#endif

namespace ccb::internal::game_split
{

void mark_tileset_draw_cache_dirty()
{
#if defined(TILES)
    tilecontext->set_draw_cache_dirty();
#endif
}

float calc_imgui_text_width( const char *text )
{
    return ImGui::CalcTextSize( text ).x;
}

float calc_imgui_menu_padding_width()
{
    return ImGui::CalcTextSize( " [X] " ).x + 2 * ( ImGui::GetStyle().WindowPadding.x +
            ImGui::GetStyle().WindowBorderSize );
}

float calc_imgui_viewport_width()
{
    return ImGui::GetMainViewport()->Size.x;
}

} // namespace ccb::internal::game_split

namespace
{
const itype_id itype_cash_card_ui( "cash_card" );
} // namespace

/**
 * Generates vending machine UI and allows players to purchase contained items with a cash card.
 */
void iexamine::vending( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();

    constexpr int moves_cost = to_moves<int>( 5_seconds );
    int money = you.charges_of( itype_cash_card_ui );
    map_stack vend_items = here.i_at( examp );

    bool use_bank = here.has_flag_furn( "BANK_NETWORKED", examp );

    if( use_bank ) {
        money = you.identity().cash + you.charges_of( itype_cash_card_ui );
    }

    if( vend_items.empty() ) {
        add_msg( m_info, _( "The vending machine is empty." ) );
        return;
    }

    if( !money ) {
        const std::string msg = _( "You need some money on a cash card to buy things." );
        ccb::legacy_frontends::menus::notify_popup( "iexamine::vending_no_money", msg, 0, true );
    }

    bool used_machine = false;

    // Collate identical items.
    // First, build a map {item::tname} => {item_it, item_it, item_it...}
    using iterator_t = decltype( std::begin( vend_items ) ); // map_stack::iterator doesn't exist.

    std::map<std::string, std::vector<iterator_t>> item_map;
    for( auto it = std::begin( vend_items ); it != std::end( vend_items ); ++it ) {
        // |# {name}|
        // 123      4
        std::string suffix = it->count() > 1 ? string_format( " (%d)", it->count() ) : "";
        item_map[it->tname() + suffix].push_back( it );
    }

    // Next, put pointers to the pairs in the map in a vector to allow indexing.
    std::vector<std::map<std::string, std::vector<iterator_t>>::value_type *> item_list;
    item_list.reserve( item_map.size() );
    for( auto &pair : item_map ) {
        item_list.emplace_back( &pair );
    }

    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        while( !item_list.empty() ) {
            std::vector<ccb::sim::prompts::PromptMenuOption> options;
            options.reserve( item_list.size() );
            for( size_t i = 0; i < item_list.size(); ++i ) {
                const auto &elem = item_list[i];
                const int iprice = ccb::domains::items::price( *(elem->second.back()),  false );
                const std::string label = string_format( "%d x %s (%s)",
                    static_cast<int>( elem->second.size() ),
                    elem->first, format_money( iprice ) );
                options.emplace_back(
                    static_cast<int>( i ),
                    elem->second.back()->typeId().str(),
                    label,
                    iprice <= money );
            }
            const std::string title = string_format( _( "Money left: %s" ), format_money( money ) );
            const std::optional<int> chosen =
                ccb::legacy_frontends::menus::try_choose_headless_menu(
                    "iexamine::vending", title, options, true, false, true );
            if( !chosen || *chosen < 0 || static_cast<size_t>( *chosen ) >= item_list.size() ) {
                break;
            }
            const int idx = *chosen;
            auto &cur_items = item_list[static_cast<size_t>( idx )]->second;
            auto &cur_item = cur_items.back();
            const int iprice = ccb::domains::items::price( *(cur_item),  false );
            if( iprice > money ) {
                const std::string msg = _( "You can't afford that item." );
                ccb::legacy_frontends::menus::notify_popup(
                    "iexamine::vending_cant_afford", msg, 0, true );
                break;
            }

            if( !used_machine ) {
                used_machine = true;
                you.mod_moves( -moves_cost );
            }

            money -= iprice;
            if( iprice < you.charges_of( itype_cash_card_ui ) ) {
                you.use_charges( itype_cash_card_ui, iprice );
            } else if( use_bank ) {
                you.identity().cash -= iprice;
            }
            you.i_add_or_drop( *cur_item );

            vend_items.erase( cur_item );
            cur_items.pop_back();
            if( !cur_items.empty() ) {
                continue;
            }

            item_list.erase( std::begin( item_list ) + idx );
            if( item_list.empty() ) {
                add_msg( _( "With a beep, the empty vending machine shuts down." ) );
                return;
            }
        }
        return;
    }

    int w_items_w = 0;
    int w_info_w = 0;
    int list_lines = 0;
    int lines_above = 0;
    int lines_below = 0;
    constexpr int first_item_offset = 3; // header size

    catacurses::window w;
    catacurses::window w_item_info;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const point padding( std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 4, std::max( 0,
                TERMY - FULL_SCREEN_HEIGHT ) / 6 );
        const int window_h   = FULL_SCREEN_HEIGHT + std::max( 0, TERMY - FULL_SCREEN_HEIGHT ) * 2 / 3;
        const int window_w   = FULL_SCREEN_WIDTH + std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 2;
        w_items_w  = window_w / 2;
        w_info_w   = window_w - w_items_w;
        list_lines = window_h - 4; // minus for header and footer

        lines_above = list_lines / 2;                  // lines above the selector
        lines_below = list_lines / 2 + list_lines % 2; // lines below the selector

        w = catacurses::newwin( window_h, w_items_w,
                                padding );
        w_item_info = catacurses::newwin( window_h, w_info_w,
                                          padding + point( w_items_w, 0 ) );

        ui.position( padding, point( window_w, window_h ) );
    } );
    ui.mark_resize();

    input_context ctxt( "VENDING_MACHINE" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "SCROLL_ITEM_INFO_UP" );
    ctxt.register_action( "SCROLL_ITEM_INFO_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    int cur_pos = 0;
    int item_info_scroll_pos = 0;
    const int &item_info_scroll_delta = list_lines;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        const int num_items = item_list.size();
        const int page_size = std::min( num_items, list_lines );

        werase( w );
        draw_border( w );
        wattron( w, BORDER_COLOR );
        mvwhline( w, point( 1, first_item_offset - 1 ), LINE_OXOX, w_items_w - 2 );
        mvwaddch( w, point( 0, first_item_offset - 1 ), LINE_XXXO ); // |-
        mvwaddch( w, point( w_items_w - 1, first_item_offset - 1 ), LINE_XOXX ); // -|
        wattroff( w, BORDER_COLOR );

        trim_and_print( w, point( 2, 1 ), w_items_w - 3, c_light_gray,
                        _( "Money left: %s" ), format_money( money ) );

        // Keep the item selector centered in the page.
        int page_beg;
        if( cur_pos < num_items - cur_pos ) {
            page_beg = std::max( 0, cur_pos - lines_above );
        } else {
            int page_end = std::min( num_items, cur_pos + lines_below );
            page_beg = std::max( 0, page_end - list_lines );
        }

        for( int line = 0; line < page_size; ++line ) {
            const int i = page_beg + line;
            const nc_color color = ( i == cur_pos ) ? h_light_gray : c_light_gray;
            const auto &elem = item_list[i];
            const int count = elem->second.size();
            const char c = ( count < 10 ) ? ( '0' + count ) : '*';
            trim_and_print( w, point( 1, first_item_offset + line ), w_items_w - 3, color, "%c %s", c,
                            elem->first.c_str() );
        }

        draw_scrollbar( w, cur_pos, list_lines, num_items, point( 0, first_item_offset ) );
        wnoutrefresh( w );

        // Item info
        auto &cur_items = item_list[static_cast<size_t>( cur_pos )]->second;
        auto &cur_item  = cur_items.back();

        std::vector<iteminfo> cur_item_info;
        ccb::domains::items::info( *(cur_item), true, cur_item_info,
                                   g != nullptr ? &g->runtime() : nullptr );

        item_info_data data( cur_item->display_name(), "", cur_item_info, {}, item_info_scroll_pos );
        data.without_getch = true;
        draw_item_info( w_item_info, data );
    } );

    for( ;; ) {
        ui_manager::redraw();

        const int num_items = item_list.size();

        // Item info
        auto &cur_items = item_list[static_cast<size_t>( cur_pos )]->second;
        auto &cur_item  = cur_items.back();

        const std::string &action = ctxt.handle_input();
        if( navigate_ui_list( action, cur_pos, 3, num_items, true ) ) {
            item_info_scroll_pos = 0;
        } else if( action == "SCROLL_ITEM_INFO_UP" ) {
            // clamping to min/max is done in draw_item_info
            item_info_scroll_pos -= item_info_scroll_delta;
        } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
            item_info_scroll_pos += item_info_scroll_delta;
        } else if( action == "CONFIRM" ) {
            const int iprice = ccb::domains::items::price( *(cur_item),  false );

            if( iprice > money ) {
                const std::string msg = _( "You can't afford that item." );
                ccb::legacy_frontends::menus::notify_popup(
                    "iexamine::vending_cant_afford", msg, 0, true );
                continue;
            }

            if( !used_machine ) {
                used_machine = true;
                you.mod_moves( -moves_cost );
            }

            money -= iprice;

            if( iprice < you.charges_of( itype_cash_card_ui ) ) {
                // necessary to check just your cash card charges here because aftershock charges your cards first then your bank
                you.use_charges( itype_cash_card_ui, iprice );
            } else if( use_bank ) {
                you.identity().cash -= iprice;
            }
            you.i_add_or_drop( *cur_item );

            vend_items.erase( cur_item );
            cur_items.pop_back();
            if( !cur_items.empty() ) {
                continue;
            }

            item_info_scroll_pos = 0;
            item_list.erase( std::begin( item_list ) + cur_pos );
            if( item_list.empty() ) {
                add_msg( _( "With a beep, the empty vending machine shuts down." ) );
                return;
            } else if( cur_pos == num_items - 1 ) {
                cur_pos--;
            }
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

namespace ccb::legacy_frontends::menus
{

static void draw_trail_between( const tripoint_bub_ms &start, const tripoint_bub_ms &end,
                                const bool bDrawX )
{
    map &here = get_map();

    std::vector<tripoint_bub_ms> pts;
    avatar &player_character = get_avatar();
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    tripoint_bub_ms center = pos + player_character.mind().view_offset;
    if( start != end ) {
        pts = line_to( start, end, 0, 0 );
    } else {
        pts.emplace_back( start );
    }

    g->draw_line( end, center, pts );
    if( bDrawX ) {
        char sym = 'X';
        if( end.z() > center.z() ) {
            sym = '^';
        } else if( end.z() < center.z() ) {
            sym = 'v';
        }
        const catacurses::window &w_ter = game_windows( *g ).w_terrain;
        if( pts.empty() ) {
            mvwputch( w_ter, point( POSX, POSY ), c_white, sym );
        } else {
            const point sp = pts.back().raw().xy() - player_character.mind().view_offset.xy().raw() +
                             point( POSX - pos.x(), POSY - pos.y() );
            mvwputch( w_ter, sp, c_white, sym );
        }
    }
}

void run_with_pickup_tile_highlight(
    const ccb::protocol::world_coord &target_bub,
    const std::function<void()> &fn )
{
    if( !fn ) {
        return;
    }
    if( g == nullptr ) {
        fn();
        return;
    }
    const tripoint_bub_ms p( target_bub.x, target_bub.y, target_bub.z );
    shared_ptr_fast<game::draw_callback_t> cb = make_shared_fast<game::draw_callback_t>( [p]() {
        if( g != nullptr ) {
            map_draw_ui::drawsq(
                get_map(), game_windows( *g ).w_terrain, p, drawsq_params().highlight( true ) );
        }
    } );
    g->add_draw_callback( cb );
    fn();
}

void run_with_surroundings_trail_overlay(
    const std::optional<ccb::protocol::world_coord> &path_start_bub,
    const std::function<std::optional<ccb::protocol::world_coord>()> &get_path_end_bub,
    const std::function<void()> &fn )
{
    if( !fn ) {
        return;
    }
    if( g == nullptr ) {
        fn();
        return;
    }
    g->temp_exit_fullscreen();
    shared_ptr_fast<game::draw_callback_t> draw_trail;
    if( path_start_bub.has_value() && get_path_end_bub ) {
        const tripoint_bub_ms start( path_start_bub->x, path_start_bub->y, path_start_bub->z );
        draw_trail = make_shared_fast<game::draw_callback_t>( [start, &get_path_end_bub]() {
            if( const std::optional<ccb::protocol::world_coord> end = get_path_end_bub() ) {
                draw_trail_between( start, tripoint_bub_ms( end->x, end->y, end->z ), true );
            }
        } );
        g->add_draw_callback( draw_trail );
    }
    fn();
    g->reenter_fullscreen();
}

} // namespace ccb::legacy_frontends::menus

bool game_tile_info_ui::handle_player_turn_action( game &g_inst )
{
    return g_inst.handle_action();
}

void game::draw_trail_to_square( const tripoint_rel_ms &t, bool bDrawX )
{
    ccb::legacy_frontends::menus::draw_trail_between( sim_world().u.pos_bub(), sim_world().u.pos_bub() + t, bDrawX );
}

void game::draw_async_anim_curses()
{
    map &here = get_map();
    const tripoint_bub_ms pos = sim_world().u.pos_bub( here );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;

    for( const auto &anim : async_anim_layer_curses ) {
        const tripoint_bub_ms p = anim.first - sim_world().u.mind().view_offset + tripoint( POSX - pos.x(), POSY - pos.y(),
            -pos.z() );
        mvwprintz( w_ter, p.xy().raw(), anim.second.second, "%s", anim.second.first );
    }
}

void game::draw_blink_curses()
{
    map &here = get_map();
    const tripoint_bub_ms pos = sim_world().u.pos_bub( here );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;

    for( const auto &anim : blink_layer_curses ) {
        const tripoint_bub_ms p = anim.first - sim_world().u.mind().view_offset + tripoint( POSX - pos.x(), POSY - pos.y(),
            -sim_world().u.posz() );
        mvwprintz( w_ter, p.xy().raw(), anim.second.second, "%s", anim.second.first );
    }
}

void game::draw_vehicle_guidance()
{
    static const skill_id skill_driving_ui( "driving" );
    map &here = get_map();
    const vehicle *veh = controlled_vehicle( sim_world().u, here );
    if( !vehicle_guidance || !veh || is_looking || sim_world().u.mind().view_offset.z() != 0 ||
        veh->skidding || veh->is_flying_in_air() || veh->is_on_ramp ) {
        return;
    }
    const tripoint_bub_ms origin = veh->pos_bub( here );
    const tripoint_bub_ms center = sim_world().u.pos_bub( here ) + sim_world().u.mind().view_offset;
    const double heading = to_radians( veh->face.dir() );
    double left = 0.0;
    double right = 0.0;
    double front = 0.0;
    double rear = 0.0;
    for( const tripoint_abs_ms &p : veh->get_points() ) {
        const tripoint_rel_ms d = here.get_bub( p ) - origin;
        const double longitudinal = d.x() * std::cos( heading ) + d.y() * std::sin( heading );
        const double lateral = -d.x() * std::sin( heading ) + d.y() * std::cos( heading );
        left = std::min( left, lateral );
        right = std::max( right, lateral );
        rear = std::min( rear, longitudinal );
        front = std::max( front, longitudinal );
    }
    const int steps = std::clamp( static_cast<int>( std::ceil( std::abs( veh->velocity ) /
        vehicles::vmiph_per_tile ) ), 0, 60 );
    const double skill = sim_world().u.get_skill_level( skill_driving_ui );
    const int uncertainty = std::clamp( static_cast<int>( std::ceil( steps /
        ( 2.0 * ( skill + 1.0 ) ) ) ), 0, 6 );
    std::set<tripoint_bub_ms> guides;
    std::set<tripoint_bub_ms> estimate;
    tripoint_bub_ms predicted = origin;
    tileray ray = veh->face;
    std::optional<vehicle_turning_arc> arc = veh->turning_arc;
    if( !arc && veh->turn_dir != ray.dir() ) {
        ray.init( veh->turn_dir );
    }
    for( int step = 0; step <= steps; ++step ) {
        const double angle = to_radians( ray.dir() );
        for( const double side : {
                 left - 1.0, right + 1.0
             } ) {
            const tripoint_bub_ms p = predicted + point(
                                          std::lround( front * std::cos( angle ) - side * std::sin( angle ) ),
                                          std::lround( front * std::sin( angle ) + side * std::cos( angle ) ) );
            guides.insert( p );
        }
        if( step == steps ) {
            int min_x = INT_MAX;
            int max_x = INT_MIN;
            int min_y = INT_MAX;
            int max_y = INT_MIN;
            for( const double along : {
                     rear, front
                 } ) {
                for( const double side : {
                         left, right
                     } ) {
                    const point corner(
                        std::lround( along * std::cos( angle ) - side * std::sin( angle ) ),
                        std::lround( along * std::sin( angle ) + side * std::cos( angle ) ) );
                    min_x = std::min( min_x, corner.x - uncertainty );
                    max_x = std::max( max_x, corner.x + uncertainty );
                    min_y = std::min( min_y, corner.y - uncertainty );
                    max_y = std::max( max_y, corner.y + uncertainty );
                }
            }
            for( int x = min_x; x <= max_x; ++x ) {
                estimate.insert( predicted + point( x, min_y ) );
                estimate.insert( predicted + point( x, max_y ) );
            }
            for( int y = min_y; y <= max_y; ++y ) {
                estimate.insert( predicted + point( min_x, y ) );
                estimate.insert( predicted + point( max_x, y ) );
            }
            break;
        }
        if( arc ) {
            const units::angle next = ray.dir() + units::from_radians( arc->advance( angle ) );
            ray.redirect( next );
            if( arc->finished() ) {
                arc.reset();
            }
        }
        ray.advance( veh->velocity < 0 ? -1 : 1 );
        predicted += point( ray.dx(), ray.dy() );
    }
    guides.insert( estimate.begin(), estimate.end() );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    for( const tripoint_bub_ms &p : guides ) {
        if( !here.inbounds( p ) || !is_in_viewport( p ) || !sim_world().u.sees( here, p ) ) {
            continue;
        }
        if( use_tiles ) {
            draw_highlight( p );
        } else {
            const point screen = p.xy().raw() - center.xy().raw() + point( POSX, POSY );
            const nc_color col = estimate.count( p ) ? c_yellow : c_light_cyan;
            mvwputch( w_ter, screen, col, estimate.count( p ) ? '?' : '+' );
        }
    }
}

void game::draw_critter( const Creature &critter, const tripoint_bub_ms &center )
{
    const map &here = get_map();

    const tripoint_bub_ms critter_pos = critter.pos_bub( here );
    const int my = POSY + ( critter_pos.y() - center.y() );
    const int mx = POSX + ( critter_pos.x() - center.x() );
    if( !is_valid_in_w_terrain( { mx, my } ) ) {
        return;
    }
    if( critter_pos.z() != center.z() ) {
        if( critter_pos.z() == center.z() - 1 &&
            ( debug_mode || sim_world().u.sees( here, critter ) ) &&
            ccb::domains::maps::valid_move( here, critter_pos, critter_pos + tripoint::above, false, true ) ) {
            init_draw_blink_curses( { critter_pos.xy(), center.z() }, "v", c_green_cyan );
        }
        if( critter_pos.z() == center.z() + 1 &&
            ( debug_mode || sim_world().u.sees( here, critter ) ) &&
            ccb::domains::maps::valid_move( here, critter_pos, critter_pos + tripoint::below, false, true ) ) {
            init_draw_blink_curses( { critter_pos.xy(), center.z() }, "^", c_green_cyan );
        }
        return;
    }
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;
    if( sim_world().u.sees( here, critter ) || &critter == &sim_world().u ) {
        creature_ui::draw( critter, w_ter, center.xy(), false );
        return;
    }
    const_dialogue d( get_const_talker_for( sim_world().u ), get_const_talker_for( critter ) );
    const enchant_cache::special_vision sees_with_special = sim_world().u.enchantment_cache->get_vision( d );
    if( !sees_with_special.is_empty() ) {
        const enchant_cache::special_vision_descriptions special_vis_desc =
            sim_world().u.enchantment_cache->get_vision_description_struct( sees_with_special, d );
        mvwputch( w_ter, point( mx, my ), special_vis_desc.color, special_vis_desc.symbol );
    }
}

void game::draw_veh_dir_indicator( bool next )
{
    if( const std::optional<tripoint_rel_ms> indicator_offset = get_veh_dir_indicator_location(
            next ) ) {
        nc_color col = next ? c_white : c_dark_gray;
        const point sp = indicator_offset->raw().xy() - sim_world().u.mind().view_offset.xy().raw() + point( POSX, POSY );
        mvwputch( game_windows( *this ).w_terrain, sp, col, 'X' );
    }
}

void game::draw_look_around_cursor( const tripoint_bub_ms &lp, const visibility_variables &cache )
{
    const map &here = get_map();

    if( !game_windows( *this ).liveview->is_enabled() ) {
#if defined( TILES )
        if( is_draw_tiles_mode() ) {
            draw_cursor( lp );
            return;
        }
#endif
        const tripoint_bub_ms view_center = sim_world().u.pos_bub() + sim_world().u.mind().view_offset;
        visibility_type visibility = visibility_type::HIDDEN;
        const bool inbounds = here.inbounds( lp );
        if( inbounds ) {
            visibility = ccb::domains::maps::get_visibility(
                             here, ccb::domains::maps::apparent_light_at( here, lp, cache ), cache );
        }
        const catacurses::window &w_ter = game_windows( *this ).w_terrain;
        if( visibility == visibility_type::CLEAR ) {
            const Creature *const creature = get_creature_tracker().creature_at( lp, true );
            if( creature != nullptr && sim_world().u.sees( here, *creature ) ) {
                creature_ui::draw( *creature, w_ter, view_center, true );
            } else {
                map_draw_ui::drawsq( here, w_ter, lp,
                                     drawsq_params().highlight( true ).center( view_center ) );
            }
        } else {
            std::string visibility_indicator;
            nc_color visibility_indicator_color = c_white;
            switch( visibility ) {
                case visibility_type::CLEAR:
                    break;
                case visibility_type::BOOMER:
                case visibility_type::BOOMER_DARK:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_pink;
                    break;
                case visibility_type::DARK:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_dark_gray;
                    break;
                case visibility_type::LIT:
                    visibility_indicator = '#';
                    visibility_indicator_color = c_light_gray;
                    break;
                case visibility_type::HIDDEN:
                    visibility_indicator = 'x';
                    visibility_indicator_color = c_white;
                    break;
            }

            const tripoint_rel_ms screen_pos = point_rel_ms( POSX, POSY ) + lp - view_center;
            mvwputch( w_ter, screen_pos.xy().raw(), visibility_indicator_color, visibility_indicator );
        }
    }
}

void game::display_scent()
{
    if( !use_tiles ) {
        int div = 0;
        const std::string prompt_msg = _( "Set scent map sensitivity to?" );
        const std::optional<int> chosen_div =
            ccb::legacy_frontends::menus::prompt_query_int(
                "game::display_scent", prompt_msg, false );
        if( !chosen_div || *chosen_div != 0 ) {
            return;
        }
        div = *chosen_div;
        shared_ptr_fast<game::draw_callback_t> scent_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            const tripoint_bub_ms center = sim_world().u.pos_bub() + sim_world().u.mind().view_offset;
            ccb::legacy_frontends::menus::draw_scent_map_on_terrain( *this, sim_world().scent, div * 2, center );
        } );
        add_draw_callback( scent_cb );

        ui_manager::redraw();
        ccb::legacy_frontends::menus::wait_any_key();
    }
}
