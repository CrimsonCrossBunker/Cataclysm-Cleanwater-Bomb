#include "domains/crafting/construction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "avatar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/construction_group.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/construction_ui_internal.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

static const construction_group_str_id
construction_group_deconstruct_simple_furniture( "deconstruct_simple_furniture" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

using ccb::internal::crafting_split::finish_place_construction;
using ccb::internal::crafting_split::load_available_constructions;
using ccb::internal::crafting_split::player_can_build;
using ccb::internal::crafting_split::player_can_build_valid_constructions;
using ccb::internal::crafting_split::player_can_see_to_build;
using ccb::internal::crafting_split::valid_constructions_near_player;
using ccb::legacy_frontends::menus::construction_detail::construction_menu_state;
using ccb::legacy_frontends::menus::construction_detail::draw_single_construction_preview;
using ccb::legacy_frontends::menus::construction_detail::redraw_construction_menu;
using ccb::legacy_frontends::menus::construction_detail::resize_construction_menu;
using ccb::legacy_frontends::menus::construction_detail::run_construction_menu_loop;

namespace
{

std::optional<construction_id> construction_menu_headless_choose(
    const std::vector<construction_group_str_id> &available, const bool blueprint )
{
    if( !ccb::legacy_frontends::menus::is_prompt_headless() ) {
        return std::nullopt;
    }
    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( available.size() );
    for( size_t i = 0; i < available.size(); ++i ) {
        const bool enabled = blueprint || player_can_build( player_character, total_inv, available[i] );
        options.emplace_back(
            static_cast<int>( i ),
            available[i].str(),
            available[i]->name(),
            enabled );
    }
    const std::optional<int> chosen =
        ccb::legacy_frontends::menus::try_choose_headless_menu(
            "construction::menu",
            blueprint ? _( "Choose blueprint" ) : _( "Construct" ),
            options,
            true, false, true );
    if( !chosen.has_value() || *chosen < 0 ||
        static_cast<size_t>( *chosen ) >= available.size() ) {
        return construction_id( -1 );
    }
    const construction_group_str_id &selected_group = available[static_cast<size_t>( *chosen )];
    if( blueprint ) {
        const std::vector<construction> &list_constructions = get_constructions();
        for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
            if( selected_group == list_constructions[i].group ) {
                return construction_id( i );
            }
        }
        return construction_id( -1 );
    }
    if( selected_group != construction_group_deconstruct_simple_furniture &&
        !player_can_see_to_build( player_character, selected_group ) ) {
        add_msg( m_info, _( "It is too dark to construct right now." ) );
        return construction_id( -1 );
    }
    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return g->warn_player_maybe_anger_local_faction( true );
    } ) ) {
        place_construction( { selected_group } );
        uistate.last_construction = selected_group;
    }
    return construction_id( -1 );
}

shared_ptr_fast<game::draw_callback_t> construction_preview_callback(
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::optional<tripoint_bub_ms> &mouse_pos, const bool &blink )
{
    return make_shared_fast<game::draw_callback_t>( [&]() {
        for( const auto &elem : valid ) {
            const tripoint_bub_ms &loc = elem.first;
            const construction &con = *elem.second;
            const bool preview = !mouse_pos.has_value() || mouse_pos.value() == loc;
            draw_single_construction_preview( loc, con, blink && preview );
        }
    } );
}

void init_construction_context( input_context &ctxt )
{
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "SCROLL_STAGE_UP" );
    ctxt.register_action( "SCROLL_STAGE_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "TOGGLE_UNAVAILABLE_CONSTRUCTIONS" );
    ctxt.register_action( "LIST_QUALITY_ITEMS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "FILTER" );
    ctxt.register_action( "RESET_FILTER" );
    ctxt.set_timeout( get_option<int>( "BLINK_SPEED" ) );
}

[[maybe_unused]] int print_construction_time(
    const construction &c, const catacurses::window &w, const point &p,
    const int width, const nc_color col )
{
    std::string text = c.get_time_string( get_player_character() );
    return fold_and_print( w, p, width, col, text );
}

} // namespace

namespace ccb::legacy_frontends::menus::construction_detail
{

void draw_grid( const catacurses::window &w, const int list_width )
{
    draw_border( w );
    mvwprintz( w, point( 2, 0 ), c_light_red, _( " Construction " ) );

    wattron( w, c_light_gray );

    // draw internal lines
    mvwvline( w, point( list_width, 1 ), LINE_XOXO, getmaxy( w ) - 2 );
    mvwhline( w, point( 1, 2 ), LINE_OXOX, list_width );
    // draw intersections
    mvwaddch( w, point( list_width, 0 ), LINE_OXXX );
    mvwaddch( w, point( list_width, getmaxy( w ) - 1 ), LINE_XXOX );
    mvwaddch( w, point( 0, 2 ), LINE_XXXO );
    mvwaddch( w, point( list_width, 2 ), LINE_XOXX );

    wattroff( w, c_light_gray );

    wnoutrefresh( w );
}

nc_color construction_color( const construction_group_str_id &group, bool highlight )
{
    nc_color col = c_dark_gray;
    Character &player_character = get_player_character();
    if( player_character.has_trait( trait_DEBUG_HS ) ) {
        col = c_white;
    } else {
        std::vector<const construction *> cons = player_can_build_valid_constructions( player_character,
            player_character.crafting_inventory(), group );
        if( !cons.empty() ) {
            col = c_white;
            for( const auto &pr : cons.front()->required_skills ) {
                int s_lvl = player_character.get_skill_level( pr.first );
                if( s_lvl < pr.second ) {
                    col = c_red;
                } else if( s_lvl < pr.second * 1.25 ) {
                    col = c_light_blue;
                }
            }
        }
    }
    return highlight ? hilite( col ) : col;
}

} // namespace ccb::legacy_frontends::menus::construction_detail

construction_id construction_menu( const bool blueprint )
{
    // filter_mode: 0 = all, 1 = ready (skills & materials satisfied, but location not satisfied),
    // 2 = buildable here (skills & materials satisfied and location satisfied)
    static int filter_mode = 0;
    std::vector<construction_group_str_id> available;
    std::map<construction_category_id, std::vector<construction_group_str_id>> cat_available;
    load_available_constructions( get_avatar(), available, cat_available, filter_mode );

    if( available.empty() ) {
        ccb::legacy_frontends::menus::notify_popup(
            "construction::menu_empty",
            _( "You can not construct anything here." ), 0, true );
        return construction_id( -1 );
    }

    if( const std::optional<construction_id> headless_ret =
            construction_menu_headless_choose( available, blueprint ) ) {
        return *headless_ret;
    }

    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();
    input_context ctxt( "CONSTRUCTION" );
    auto quality_cache = std::make_unique<scoped_provider_quality_cache>( total_inv );
    init_construction_context( ctxt );

    const std::vector<construction_category> &construct_cat = construction_categories::get_all();
    const int tabcount = static_cast<int>( construction_category::count() );
    ui_adaptor ui;

    std::unique_ptr<on_out_of_scope> restore_ui = std::make_unique<on_out_of_scope>( []() {
#if defined( TILES )
        tilecontext->set_disable_occlusion( false );
#endif
        g->invalidate_main_ui_adaptor();
    } );
#if defined( TILES )
    tilecontext->set_disable_occlusion( true );
    g->invalidate_main_ui_adaptor();
#endif
    std::unique_ptr<restore_on_out_of_scope<tripoint_rel_ms>> restore_view =
        std::make_unique<restore_on_out_of_scope<tripoint_rel_ms>>( player_character.mind().view_offset );

    shared_ptr_fast<game::draw_callback_t> draw_preview;
    construction_menu_state state{
        blueprint, filter_mode, available, cat_available, player_character, total_inv,
        ctxt, quality_cache, construct_cat, tabcount, restore_ui, restore_view, ui, draw_preview
    };
    draw_preview = construction_preview_callback( state.con_preview, state.mouse_pos, state.blink );
    g->add_draw_callback( draw_preview );

    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        resize_construction_menu( adaptor, state );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( ui_adaptor & adaptor ) {
        redraw_construction_menu( adaptor, state );
    } );

    run_construction_menu_loop( state );
    uistate.construction_tab = int_id<construction_category>( state.tabindex ).id();
    return state.ret;
}

void place_construction( std::vector<construction_group_str_id> const &groups )
{
    avatar &player_character = get_avatar();
    const temp_crafting_inventory &total_inv = player_character.crafting_inventory();

    std::pair<std::map<tripoint_bub_ms, const construction *>, std::vector<const construction * >>
    valid_pair = valid_constructions_near_player( groups, total_inv, player_character );
    std::map<tripoint_bub_ms, const construction *> &valid = valid_pair.first;
    std::vector<const construction *> &cons = valid_pair.second;

    bool blink = true;
    std::optional<tripoint_bub_ms> mouse_pos;

#if defined( TILES )
    on_out_of_scope reenable_occlusion( []() {
        tilecontext->set_disable_occlusion( false );
        g->invalidate_main_ui_adaptor();
    } );
    tilecontext->set_disable_occlusion( true );
    g->invalidate_main_ui_adaptor();
#endif

    shared_ptr_fast<game::draw_callback_t> draw_preview = construction_preview_callback(
            valid, mouse_pos, blink );
    g->add_draw_callback( draw_preview );

    const tripoint_bub_ms &loc = player_character.pos_bub();
    const std::optional<tripoint_bub_ms> pnt_ = choose_adjacent(
            loc, _( "Construct where?" ),
            /*allow_vertical=*/false, /*timeout=*/get_option<int>( "BLINK_SPEED" ),
    [&]( const input_context & ctxt, const std::string & action ) {
        if( action == "TIMEOUT" ) {
            blink = !blink;
        } else {
            blink = true;
        }
        if( action == "MOUSE_MOVE" ) {
            const std::optional<tripoint_bub_ms> mouse_pos_raw = ctxt.get_coordinates(
                    game_windows( *g ).w_terrain, g->ter_view_p.raw().xy(), true );
            if( mouse_pos_raw.has_value() && mouse_pos_raw->z() == loc.z()
                && mouse_pos_raw->x() >= loc.x() - 1 && mouse_pos_raw->x() <= loc.x() + 1
                && mouse_pos_raw->y() >= loc.y() - 1 && mouse_pos_raw->y() <= loc.y() + 1 ) {
                mouse_pos = *mouse_pos_raw;
            } else {
                mouse_pos = std::nullopt;
            }
        }
        g->invalidate_main_ui_adaptor();
        return std::pair<bool, std::optional<tripoint_bub_ms>>( false, std::nullopt );
    } );
    if( !pnt_ ) {
        return;
    }
    const tripoint_bub_ms &pnt = *pnt_;
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        finish_place_construction( player_character, pnt, valid, cons );
    } );
}
