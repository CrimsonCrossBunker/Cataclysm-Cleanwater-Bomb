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

namespace
{
const itype_id itype_cash_card_ui( "cash_card" );

using vend_entry_t = std::map<std::string, std::vector<map_stack::iterator>>::value_type *;

bool purchase_vending_item( Character &you, map_stack &vend_items,
                            std::vector<vend_entry_t> &item_list, int idx, int &money,
                            bool &used_machine, bool use_bank, int moves_cost,
                            int &cur_pos, int &item_info_scroll_pos )
{
    auto &cur_items = item_list[static_cast<size_t>( idx )]->second;
    auto &cur_item = cur_items.back();
    const int iprice = ccb::domains::items::price( *( cur_item ), false );
    if( iprice > money ) {
        ccb::legacy_frontends::menus::notify_popup(
            "iexamine::vending_cant_afford", _( "You can't afford that item." ), 0, true );
        return false;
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
    if( cur_items.empty() ) {
        item_info_scroll_pos = 0;
        const int prev_count = static_cast<int>( item_list.size() );
        item_list.erase( std::begin( item_list ) + idx );
        if( item_list.empty() ) {
            add_msg( _( "With a beep, the empty vending machine shuts down." ) );
            return true;
        }
        if( cur_pos == prev_count - 1 ) {
            cur_pos--;
        }
    }
    return false;
}

void run_headless_vending( Character &you, map_stack &vend_items,
                           std::vector<vend_entry_t> &item_list, int &money,
                           bool &used_machine, bool use_bank, int moves_cost )
{
    int dummy_pos = 0;
    int dummy_scroll = 0;
    while( !item_list.empty() ) {
        std::vector<ccb::sim::prompts::PromptMenuOption> options;
        options.reserve( item_list.size() );
        for( size_t i = 0; i < item_list.size(); ++i ) {
            const auto &elem = item_list[i];
            const int iprice = ccb::domains::items::price( *( elem->second.back() ), false );
            const std::string label = string_format( "%d x %s (%s)",
                                      static_cast<int>( elem->second.size() ), elem->first, format_money( iprice ) );
            options.emplace_back( static_cast<int>( i ), elem->second.back()->typeId().str(),
                                  label, iprice <= money );
        }
        const std::string title = string_format( _( "Money left: %s" ), format_money( money ) );
        const std::optional<int> chosen = ccb::legacy_frontends::menus::try_choose_headless_menu(
                                              "iexamine::vending", title, options, true, false, true );
        if( !chosen || *chosen < 0 || static_cast<size_t>( *chosen ) >= item_list.size() ) {
            break;
        }
        if( ccb::domains::items::price( *( item_list[static_cast<size_t>( *chosen )]->second.back() ),
                                        false ) > money ) {
            ccb::legacy_frontends::menus::notify_popup(
                "iexamine::vending_cant_afford", _( "You can't afford that item." ), 0, true );
            break;
        }
        if( purchase_vending_item( you, vend_items, item_list, *chosen, money,
                                   used_machine, use_bank, moves_cost, dummy_pos, dummy_scroll ) ) {
            return;
        }
    }
}

void draw_vending_windows( const catacurses::window &w, const catacurses::window &w_item_info,
                           int w_items_w, int list_lines, int lines_above, int lines_below,
                           const std::vector<vend_entry_t> &item_list, int cur_pos,
                           int item_info_scroll_pos, int money )
{
    constexpr int first_item_offset = 3;
    const int num_items = item_list.size();
    const int page_size = std::min( num_items, list_lines );

    werase( w );
    draw_border( w );
    wattron( w, BORDER_COLOR );
    mvwhline( w, point( 1, first_item_offset - 1 ), LINE_OXOX, w_items_w - 2 );
    mvwaddch( w, point( 0, first_item_offset - 1 ), LINE_XXXO );
    mvwaddch( w, point( w_items_w - 1, first_item_offset - 1 ), LINE_XOXX );
    wattroff( w, BORDER_COLOR );

    trim_and_print( w, point( 2, 1 ), w_items_w - 3, c_light_gray,
                    _( "Money left: %s" ), format_money( money ) );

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

    auto &cur_item = item_list[static_cast<size_t>( cur_pos )]->second.back();
    std::vector<iteminfo> cur_item_info;
    ccb::domains::items::info( *( cur_item ), true, cur_item_info,
                               g != nullptr ? &g->runtime() : nullptr );
    item_info_data data( cur_item->display_name(), "", cur_item_info, {}, item_info_scroll_pos );
    data.without_getch = true;
    draw_item_info( w_item_info, data );
}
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
        ccb::legacy_frontends::menus::notify_popup(
            "iexamine::vending_no_money", _( "You need some money on a cash card to buy things." ),
            0, true );
    }

    bool used_machine = false;
    using iterator_t = decltype( std::begin( vend_items ) );
    std::map<std::string, std::vector<iterator_t>> item_map;
    for( auto it = std::begin( vend_items ); it != std::end( vend_items ); ++it ) {
        std::string suffix = it->count() > 1 ? string_format( " (%d)", it->count() ) : "";
        item_map[it->tname() + suffix].push_back( it );
    }
    std::vector<vend_entry_t> item_list;
    item_list.reserve( item_map.size() );
    for( auto &pair : item_map ) {
        item_list.emplace_back( &pair );
    }

    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        run_headless_vending( you, vend_items, item_list, money, used_machine, use_bank, moves_cost );
        return;
    }

    int w_items_w = 0;
    int list_lines = 0;
    int lines_above = 0;
    int lines_below = 0;
    catacurses::window w;
    catacurses::window w_item_info;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const point padding( std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 4,
                             std::max( 0, TERMY - FULL_SCREEN_HEIGHT ) / 6 );
        const int window_h = FULL_SCREEN_HEIGHT + std::max( 0, TERMY - FULL_SCREEN_HEIGHT ) * 2 / 3;
        const int window_w = FULL_SCREEN_WIDTH + std::max( 0, TERMX - FULL_SCREEN_WIDTH ) / 2;
        w_items_w = window_w / 2;
        list_lines = window_h - 4;
        lines_above = list_lines / 2;
        lines_below = list_lines / 2 + list_lines % 2;
        w = catacurses::newwin( window_h, w_items_w, padding );
        w_item_info = catacurses::newwin( window_h, window_w - w_items_w, padding + point( w_items_w, 0 ) );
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
    ui.on_redraw( [&]( const ui_adaptor & ) {
        draw_vending_windows( w, w_item_info, w_items_w, list_lines, lines_above, lines_below,
                              item_list, cur_pos, item_info_scroll_pos, money );
    } );

    for( ;; ) {
        ui_manager::redraw();
        const std::string &action = ctxt.handle_input();
        if( navigate_ui_list( action, cur_pos, 3, item_list.size(), true ) ) {
            item_info_scroll_pos = 0;
        } else if( action == "SCROLL_ITEM_INFO_UP" ) {
            item_info_scroll_pos -= list_lines;
        } else if( action == "SCROLL_ITEM_INFO_DOWN" ) {
            item_info_scroll_pos += list_lines;
        } else if( action == "CONFIRM" ) {
            if( purchase_vending_item( you, vend_items, item_list, cur_pos, money,
                                       used_machine, use_bank, moves_cost,
                                       cur_pos, item_info_scroll_pos ) ) {
                return;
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
    ccb::legacy_frontends::menus::draw_trail_between( sim_world().u.pos_bub(),
            sim_world().u.pos_bub() + t, bDrawX );
}

void game::draw_async_anim_curses()
{
    map &here = get_map();
    const tripoint_bub_ms pos = sim_world().u.pos_bub( here );
    const catacurses::window &w_ter = game_windows( *this ).w_terrain;

    for( const auto &anim : async_anim_layer_curses ) {
        const tripoint_bub_ms p = anim.first - sim_world().u.mind().view_offset + tripoint( POSX - pos.x(),
                                  POSY - pos.y(),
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
        const tripoint_bub_ms p = anim.first - sim_world().u.mind().view_offset + tripoint( POSX - pos.x(),
                                  POSY - pos.y(),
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
    const enchant_cache::special_vision sees_with_special = sim_world().u.enchantment_cache->get_vision(
                d );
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
        const point sp = indicator_offset->raw().xy() - sim_world().u.mind().view_offset.xy().raw() + point(
                             POSX, POSY );
        mvwputch( game_windows( *this ).w_terrain, sp, col, 'X' );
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
            ccb::legacy_frontends::menus::draw_scent_map_on_terrain( *this, sim_world().scent, div * 2,
                    center );
        } );
        add_draw_callback( scent_cb );

        ui_manager::redraw();
        ccb::legacy_frontends::menus::wait_any_key();
    }
}
