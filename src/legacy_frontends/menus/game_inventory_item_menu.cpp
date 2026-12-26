#define MP_ENABLED
#include "domains/items/game_inventory.h"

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
#include "legacy_frontends/legacy_world_globals.h"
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
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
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

using namespace ccb::legacy_frontends::menus::game_inv_detail;

namespace
{

struct inv_menu_entry {
    char key;
    std::string text;
    hint_rating hint;
};

struct inv_item_menu_ctx {
    avatar &u;
    item_location locThisItem;
    item &oThisItem;
    const ccb::sim::WorldRuntime *wr;
    bool bHPR = false;
    int iScrollPos = 0;
    int iScrollHeight = 0;
    std::unique_ptr<ui_adaptor> ui{};
    shared_ptr_fast<uilist_impl> ui_impl{};
};

std::vector<inv_menu_entry> build_inv_item_menu_entries(
    avatar &u, const item_location &locThisItem, const item &oThisItem, bool bHPR )
{
    std::vector<inv_menu_entry> entries;
    const hint_rating rate_drop_item = u.get_wielded_item() &&
                                       u.get_wielded_item()->has_flag( flag_NO_UNWIELD ) ?
                                       hint_rating::cant : hint_rating::good;
    const auto addentry = [&]( const char key, const std::string & text, const hint_rating hint ) {
        entries.push_back( { key, text, hint } );
    };
    addentry( 'a', pgettext( "action", "activate" ), rate_action_use( u, oThisItem ) );
    addentry( 'R', pgettext( "action", "read" ), rate_action_read( u, oThisItem ) );
    addentry( 'E', pgettext( "action", "eat" ), rate_action_eat( u, oThisItem ) );
    addentry( 'W', pgettext( "action", "wear" ), rate_action_wear( u, oThisItem ) );
    addentry( 'w', pgettext( "action", "wield" ), rate_action_wield( u, oThisItem ) );
    addentry( 't', pgettext( "action", "throw" ), rate_action_wield( u, oThisItem ) );
    addentry( 'c', pgettext( "action", "change side" ), rate_action_change_side( u, oThisItem ) );
    addentry( 'T', pgettext( "action", "take off" ), rate_action_take_off( u, oThisItem ) );
    addentry( 'd', pgettext( "action", "drop" ), rate_drop_item );
    addentry( 'U', pgettext( "action", "unload" ), ccb::domains::character::rate_action_unload( u,
              oThisItem ) );
    addentry( 'r', pgettext( "action", "reload" ), ccb::domains::character::rate_action_reload( u,
              oThisItem ) );
    addentry( 'p', pgettext( "action", "part reload" ), ccb::domains::character::rate_action_reload( u,
              oThisItem ) );
    addentry( 'm', pgettext( "action", "mend" ), rate_action_mend( u, oThisItem ) );
    addentry( 'D', pgettext( "action", "disassemble" ), rate_action_disassemble( u, oThisItem ) );
    if( oThisItem.is_container() && !oThisItem.is_corpse() ) {
        addentry( 'i', pgettext( "action", "insert" ),
                  ccb::internal::game_split::rate_action_insert( u, locThisItem ) );
        if( ccb::domains::items::num_item_stacks( oThisItem ) > 0 ) {
            addentry( 'o', pgettext( "action", "open" ), hint_rating::good );
        }
        addentry( 'v', pgettext( "action", "pocket settings" ), hint_rating::good );
    }
    addentry( 'f', oThisItem.is_favorite ? pgettext( "action", "unfavorite" ) : pgettext( "action",
              "favorite" ),
              hint_rating::good );
    addentry( 'V', pgettext( "action", "view recipe" ), rate_action_view_recipe( u, oThisItem ) );
    addentry( '>', pgettext( "action", "hide contents" ), rate_action_collapse( oThisItem ) );
    addentry( '<', pgettext( "action", "show contents" ), rate_action_expand( oThisItem ) );
    addentry( '=', pgettext( "action", "reassign" ), hint_rating::good );
    addentry( bHPR ? '-' : '+', _( "Auto pickup" ), bHPR ? hint_rating::iffy : hint_rating::good );
    return entries;
}

void execute_inv_menu_activate( avatar &u, item_location &locThisItem )
{
    contents_change_handler handler;
    handler.unseal_pocket_containing( locThisItem );
    if( ( locThisItem->is_gun() && !locThisItem->is_gunmod() ) ||
        ( locThisItem.get_item()->type->has_use() &&
          !ccb::domains::items::item_has_uses_recursive( *locThisItem.get_item(),
                  true ) ) ) { // NOLINT(bugprone-branch-clone)
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::use_item( u, locThisItem );
        } );
    } else if( ccb::domains::items::item_has_uses_recursive( *locThisItem.get_item() ) ) {
        g->item_action_menu( locThisItem );
    } else if( ccb::domains::items::has_relic_activation( *locThisItem.get_item() ) &&
               ccb::domains::items::can_use_relic( *locThisItem.get_item(), u ) ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::use_item( u, locThisItem );
        } );
    } else {
        add_msg( m_info, _( "You can't use a %s there." ), locThisItem->tname() );
        return;
    }
    handler.handle_by( u );
}

void execute_inv_menu_wear_or_wield( avatar &u, item_location &locThisItem, bool is_wear )
{
#ifdef MP_ENABLED
    if( cata_mp::is_client_mode() ) {
        cata_mp::client_select_equipment( is_wear ? "wear" : "wield", locThisItem, true );
        return;
    }
#endif
    if( !is_wear && !u.can_wield( *locThisItem ).success() ) {
        add_msg( m_info, "%s", u.can_wield( *locThisItem ).c_str() );
        return;
    }
    contents_change_handler handler;
    handler.unseal_pocket_containing( locThisItem );
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        if( is_wear ) {
            u.wear( locThisItem );
        } else {
            u.wield( locThisItem );
        }
    } );
    handler.handle_by( u );
}

void execute_inv_menu_equip_or_use( game &g_inst, inv_item_menu_ctx &ctx, int chosen_menu )
{
    avatar &u = ctx.u;
    item_location &locThisItem = ctx.locThisItem;
    switch( chosen_menu ) {
        case 'a':
            execute_inv_menu_activate( u, locThisItem );
            break;
        case 'E':
            if( !locThisItem.get_item()->is_container() ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                    avatar_action::eat( u, locThisItem );
                } );
            } else {
                uistate.open_menu = [locThisItem = locThisItem]() {
                    const item_location consume_loc =
                        game_menus::inv::consume( std::string(), locThisItem );
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        avatar_action::eat_or_use( get_avatar(), consume_loc );
                    } );
                };
            }
            break;
        case 'W':
        case 'w':
            execute_inv_menu_wear_or_wield( u, locThisItem, chosen_menu == 'W' );
            break;
        case 't': {
            ctx.ui_impl.reset();
            contents_change_handler handler;
            handler.unseal_pocket_containing( locThisItem );
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                avatar_action::plthrow( u, locThisItem );
            } );
            handler.handle_by( u );
            break;
        }
        case 'c':
            ccb::domains::character::change_side( u, locThisItem );
            break;
        case 'T':
#ifdef MP_ENABLED
            if( cata_mp::is_client_mode() ) {
                cata_mp::client_select_equipment( "takeoff", locThisItem );
                break;
            }
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                u.takeoff( locThisItem.obtain( u ) );
            } );
            break;
        case 'd':
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                u.drop( locThisItem, u.pos_bub() );
            } );
            break;
        case 'U':
#ifdef MP_ENABLED
            if( cata_mp::is_client_mode() ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                    cata_mp::client_select_unload( locThisItem );
                } );
                break;
            }
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                ccb::domains::character::unload( u, locThisItem );
            } );
            break;
        case 'r':
        case 'p':
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                g_inst.reload( locThisItem, chosen_menu == 'p' );
            } );
            break;
        case 'm':
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                avatar_action::mend( u, locThisItem );
            } );
            break;
        case 'R':
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                ccb::domains::character::read_book( u, locThisItem );
            } );
            break;
        case 'D':
            ccb::legacy_frontends::menus::run_with_interactive_choices( g_inst.runtime(), [&]() {
                ccb::domains::character::disassemble( u, locThisItem, false );
            } );
            break;
        default:
            break;
    }
}

void execute_inv_menu_meta_action( inv_item_menu_ctx &ctx, int chosen_menu )
{
    item_location &locThisItem = ctx.locThisItem;
    item &oThisItem = ctx.oThisItem;
    switch( chosen_menu ) {
        case 'f':
            oThisItem.is_favorite = !oThisItem.is_favorite;
            if( locThisItem.has_parent() ) {
                if( item_pocket *const pocket = locThisItem.parent_pocket() ) {
                    pocket->restack();
                } else {
                    debugmsg( "parent container does not contain item" );
                }
            }
            break;
        case 'v':
            if( oThisItem.is_container() ) {
                ctx.ui_impl.reset();
                locThisItem->get_contents().favorite_settings_menu( locThisItem );
            }
            break;
        case 'V':
            ctx.ui_impl.reset();
            view_recipe_crafting_menu( oThisItem );
            break;
        case 'i':
            if( oThisItem.is_container() ) {
                ctx.ui_impl.reset();
                game_menus::inv::insert_items( locThisItem );
            }
            break;
        case 'o':
            if( oThisItem.is_container() && ccb::domains::items::num_item_stacks( oThisItem ) > 0 ) {
                ctx.ui_impl.reset();
                game_menus::inv::common( locThisItem );
            }
            break;
        case '=':
            game_menus::inv::reassign_letter( oThisItem );
            break;
        case KEY_PPAGE:
            ctx.iScrollPos -= ctx.iScrollHeight;
            if( ctx.ui ) {
                ctx.ui->invalidate_ui();
            }
            break;
        case KEY_NPAGE:
            ctx.iScrollPos += ctx.iScrollHeight;
            if( ctx.ui ) {
                ctx.ui->invalidate_ui();
            }
            break;
        case '+':
            if( !ctx.bHPR ) {
                get_auto_pickup().add_rule( &oThisItem, true );
                if( !get_options().get_option( "AUTO_PICKUP" ).value_as<bool>() &&
                    query_yn( _( "Auto pickup is not enabled in the options.  Enable it now?" ) ) ) {
                    get_options().get_option( "AUTO_PICKUP" ).setNext();
                    get_options().save();
                }
                add_msg( m_info, _( "'%s' added to character pickup rules." ), oThisItem.tname( 1, false ) );
            }
            break;
        case '-':
            if( ctx.bHPR ) {
                get_auto_pickup().remove_rule( &oThisItem );
                add_msg( m_info, _( "'%s' removed from character pickup rules." ), oThisItem.tname( 1, false ) );
            }
            break;
        case '<':
        case '>':
            for( item_pocket *pocket : ccb::domains::items::get_standard_pockets( oThisItem ) ) {
                pocket->settings.set_collapse( chosen_menu == '>' );
            }
            break;
        default:
            break;
    }
}

void execute_inv_item_menu_action( game &g_inst, inv_item_menu_ctx &ctx, int chosen_menu )
{
    execute_inv_menu_equip_or_use( g_inst, ctx, chosen_menu );
    execute_inv_menu_meta_action( ctx, chosen_menu );
}

bool try_headless_inv_item_menu( game &g_inst, inv_item_menu_ctx &ctx, int &cMenu )
{
    const std::vector<inv_menu_entry> entries =
        build_inv_item_menu_entries( ctx.u, ctx.locThisItem, ctx.oThisItem, ctx.bHPR );
    std::vector<ccb::core::ui_prompt_option> options;
    options.reserve( entries.size() );
    for( const inv_menu_entry &entry : entries ) {
        options.push_back( {
            static_cast<int>( entry.key ), std::string( 1, entry.key ), entry.text, true
        } );
    }
    const std::optional<int> chosen = ccb::core::try_headless_choose(
                                          "game::inventory_item_menu", ctx.oThisItem.tname(), options, true );
    if( !chosen ) {
        cMenu = 0;
        return true;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    if( valid ) {
        cMenu = *chosen;
        execute_inv_item_menu_action( g_inst, ctx, cMenu );
        return true;
    }
    cMenu = 0;
    return true;
}

float populate_inv_action_menu(
    uilist &action_menu, inv_item_menu_ctx &ctx,
    std::vector<iteminfo> &vThisItem, std::vector<iteminfo> &vDummy, item_info_data &data )
{
    action_menu.reset();
    action_menu.allow_anykey = true;
    float popup_width = 0.0;
    for( const inv_menu_entry &menu_item :
         build_inv_item_menu_entries( ctx.u, ctx.locThisItem, ctx.oThisItem, ctx.bHPR ) ) {
        popup_width = std::max( popup_width,
                                ccb::internal::game_split::calc_imgui_text_width( menu_item.text.c_str() ) );
        // The char is used as retval from the uilist *and* as hotkey.
        action_menu.addentry( menu_item.key, true, menu_item.key, menu_item.text );
        auto &entry = action_menu.entries.back();
        if( menu_item.hint == hint_rating::cant ) {
            entry.text_color = c_light_gray;
        } else if( menu_item.hint == hint_rating::iffy ) {
            entry.text_color = c_light_red;
        } else if( menu_item.hint == hint_rating::good ) {
            entry.text_color = c_light_green;
        }
    }

    ccb::domains::items::info( ctx.oThisItem, true, vThisItem, ctx.wr );
    popup_width += ccb::internal::game_split::calc_imgui_menu_padding_width();
    // Filtering isn't needed, the number of entries is manageable.
    action_menu.filtering = false;
    // Default menu border color is different, this matches the border of the item info window.
    action_menu.border_color = BORDER_COLOR;

    data = item_info_data( ctx.oThisItem.tname(), ctx.oThisItem.type_name(),
                           vThisItem, vDummy, ctx.iScrollPos );
    data.without_getch = true;
    return popup_width;
}

cataimgui::bounds calc_inv_menu_bounds(
    const std::function<int()> &iStartX, const std::function<int()> &iWidth,
    game::inventory_item_menu_position position, float popup_width )
{
    const float cw = ccb::internal::game_split::calc_imgui_text_width( "X" );
    float x = 0.0f;
    if( position == game::LEFT_OF_INFO ) {
        x = ( iStartX() * cw ) - popup_width;
    } else if( position == game::RIGHT_OF_INFO ) {
        x = ( iStartX() + iWidth() ) * cw;
    } else if( position == game::LEFT_TERMINAL_EDGE ) {
        x = ccb::internal::game_split::calc_imgui_viewport_width() - popup_width;
    }
    return { x, 0.0f, popup_width, -1.0f };
}

void attach_inv_menu_ui(
    inv_item_menu_ctx &ctx, uilist &action_menu, catacurses::window &w_info,
    item_info_data &data, const std::function<int()> &iStartX,
    const std::function<int()> &iWidth, game::inventory_item_menu_position position, float popup_width )
{
    action_menu.desired_bounds = calc_inv_menu_bounds( iStartX, iWidth, position, popup_width );
    ctx.ui = std::make_unique<ui_adaptor>();
    ctx.ui->on_screen_resize( [&ctx, &action_menu, &w_info, iStartX, iWidth, position,
          popup_width]( ui_adaptor & ui ) {
        w_info = catacurses::newwin( TERMY, iWidth(), point( iStartX(), 0 ) );
        ctx.iScrollHeight = TERMY - 2;
        ui.position_from_window( w_info );

        action_menu.desired_bounds = calc_inv_menu_bounds( iStartX, iWidth, position, popup_width );
        action_menu.reposition();
    } );
    ctx.ui->mark_resize();
    ctx.ui->on_redraw( [&]( const ui_adaptor & ) {
        draw_item_info( w_info, data );
    } );
    action_menu.additional_actions = {
        { "RIGHT", translation() },
        { "SCROLL_ITEM_INFO_UP", translation() },
        { "SCROLL_ITEM_INFO_DOWN", translation() }
    };
}

int resolve_inv_menu_choice( uilist &action_menu, int prev_selected )
{
    if( action_menu.ret >= 0 ) {
        return action_menu.ret; /* Remember: hotkey == retval, see addentry above. */
    }
    if( action_menu.ret == UILIST_UNBOUND && action_menu.ret_act == "RIGHT" ) {
        // Simulate KEY_RIGHT == '\n' (confirm currently selected entry) for compatibility with old version.
        return action_menu.ret = action_menu.entries[action_menu.selected].retval;
    }
    if( action_menu.ret_act == "PAGE_UP" || action_menu.ret_act == "PAGE_DOWN" ) {
        action_menu.selected = prev_selected;
        action_menu.fselected = prev_selected;
        return action_menu.ret_act == "PAGE_UP" ? KEY_PPAGE : KEY_NPAGE;
    }
    if( action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ||
        action_menu.ret_act == "SCROLL_ITEM_INFO_DOWN" ) {
        return action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ? KEY_PPAGE : KEY_NPAGE;
    }
    return 0;
}

} // namespace

#if defined(__ANDROID__)
    extern bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back );
#endif

/**
 * @param iWidth width of the item info window (height = height of terminal)
 */
int game::inventory_item_menu( item_location locThisItem,
                               const std::function<int()> &iStartX,
                               const std::function<int()> &iWidth,
                               const inventory_item_menu_position position )
{
    avatar &u = sim_world().u;
    int cMenu = static_cast<int>( '+' );
    item &oThisItem = *locThisItem;
#if defined(__ANDROID__)
    if( get_option<bool>( "ANDROID_INVENTORY_AUTOADD" ) ) {
        add_key_to_quick_shortcuts( oThisItem.invlet, "INVENTORY", false );
    }
#endif
    inv_item_menu_ctx ctx { u, locThisItem, oThisItem, &runtime(), get_auto_pickup().has_rule( &oThisItem ) };
    if( ccb::core::has_active_ui_prompt_hook() ) {
        try_headless_inv_item_menu( *this, ctx, cMenu );
        return cMenu;
    }

    std::vector<iteminfo> vThisItem;
    std::vector<iteminfo> vDummy;
    item_info_data data;
    uilist action_menu;
    bool exit = false;
    bool first_execution = true;
    static int lang_version = detail::get_current_language_version();
    catacurses::window w_info;
    do {
        //lang check here is needed to redraw the menu when using "Toggle language to English" option
        if( first_execution || lang_version != detail::get_current_language_version() ) {
            const float popup_width = populate_inv_action_menu( action_menu, ctx, vThisItem, vDummy, data );
            attach_inv_menu_ui( ctx, action_menu, w_info, data, iStartX, iWidth, position, popup_width );
            lang_version = detail::get_current_language_version();
            first_execution = false;
        }
        const int prev_selected = action_menu.selected;
        ctx.ui_impl = action_menu.query( false );
        cMenu = resolve_inv_menu_choice( action_menu, prev_selected );
        if( action_menu.ret != UILIST_WAIT_INPUT && action_menu.ret != UILIST_UNBOUND ) {
            exit = true;
            ctx.ui = nullptr;
        }
#if defined(TILES)
        action_menu.set_hide( true );
#endif
        execute_inv_item_menu_action( *this, ctx, cMenu );
#if defined(TILES)
        action_menu.set_hide( false );
#endif
    } while( !exit );
    return cMenu;
}
