#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "butchery.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "contents_change_handler.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "live_view.h"
#include "loading_ui.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "npc.h"
#include "npctrade.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "panels.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "popup.h"
#include "profession.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "thread_pool.h"
#include "tool_activity_target.h"
#include "translation_cache.h"
#include "translations.h"
#include "trap.h"
#include "ui_helpers.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#if defined(__ANDROID__)
    extern bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back ); // NOLINT
#endif
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif
#if defined(__clang__) || defined(__GNUC__)
    #define UNUSED __attribute__((unused))
#else
    #define UNUSED
#endif

static const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );
static const skill_id skill_gun( "gun" );

static hint_rating rate_action_change_side( const avatar &you, const item &it )
{
    if( !it.is_sided() ) {
        return hint_rating::cant;
    }

    return you.is_worn( it ) ? hint_rating::good : hint_rating::iffy;
}

static hint_rating rate_action_disassemble( avatar &you, const item &it )
{
    if( you.can_disassemble( it, you.crafting_inventory() ).success() ) {
        // Possible right now
        return hint_rating::good;
    } else if( it.is_disassemblable() ) {
        // Potentially possible, but we currently lack requirements
        return hint_rating::iffy;
    } else {
        // Never possible
        return hint_rating::cant;
    }
}

static hint_rating rate_action_view_recipe( avatar &you, const item &it )
{
    if( it.is_craft() ) {
        const recipe &craft_recipe = it.get_making();
        if( craft_recipe.is_null() || !craft_recipe.ident().is_valid() ) {
            return hint_rating::cant;
        } else if( you.get_group_available_recipes().contains( &craft_recipe ) ) {
            return hint_rating::good;
        }
    } else {
        itype_id item = it.typeId();
        bool is_byproduct = false;  // product or byproduct
        bool can_craft = false;
        // Does a recipe for the item exist?
        for( const auto& [_, r] : recipe_dict ) {
            if( !r.obsolete && ( item == r.result() || r.in_byproducts( item ) ) ) {
                is_byproduct = true;
                // If a recipe exists, does my group know it?
                if( you.get_group_available_recipes().contains( &r ) ) {
                    can_craft = true;
                    break;
                }
            }
        }
        if( !is_byproduct ) {
            return hint_rating::cant;
        } else if( can_craft ) {
            return hint_rating::good;
        }
    }
    return hint_rating::iffy;
}

static void view_recipe_crafting_menu( const item &it )
{
    avatar &you = get_avatar();
    std::string itname;
    if( it.is_craft() ) {
        recipe_id id = it.get_making().ident();
        if( !you.get_group_available_recipes().contains( &id.obj() ) ) {
            add_msg( m_info, _( "You don't know how to craft the %s!" ), id->result_name() );
            return;
        }
        you.craft( std::nullopt, id );
        return;
    }
    itype_id item = it.typeId();
    itname = item->nname( 1U );

    bool is_byproduct = false;  // product or byproduct
    bool can_craft = false;
    // Does a recipe for the item exist?
    for( const auto& [_, r] : recipe_dict ) {
        if( !r.obsolete && ( item == r.result() || r.in_byproducts( item ) ) ) {
            is_byproduct = true;
            // If a recipe exists, does my group know it?
            if( you.get_group_available_recipes().contains( &r ) ) {
                can_craft = true;
                break;
            }
        }
    }
    if( !is_byproduct ) {
        add_msg( m_info, _( "You wonder if it's even possible to craft the %s…" ), itname );
        return;
    } else if( !can_craft ) {
        add_msg( m_info, _( "You don't know how to craft the %s!" ), itname );
        return;
    }

    std::string filterstring = string_format( "r:%s", itname );
    you.craft( std::nullopt, recipe_id(), filterstring );
}

static hint_rating rate_action_eat( const avatar &you, const item &it )
{
    if( it.is_container() ) {
        hint_rating best_rate = hint_rating::cant;
        it.visit_items( [&you, &best_rate]( item * node, item * ) {
            if( you.can_consume_as_is( *node ) )  {
                ret_val<edible_rating> rate = you.will_eat( *node );
                if( rate.success() ) {
                    best_rate = hint_rating::good;
                    return VisitResponse::ABORT;
                } else if( rate.value() != INEDIBLE && rate.value() != INEDIBLE_MUTATION ) {
                    best_rate = hint_rating::iffy;
                }
            }
            return VisitResponse::NEXT;
        } );
        return best_rate;
    }

    if( !you.can_consume_as_is( it ) ) {
        return hint_rating::cant;
    }

    const auto rating = you.will_eat( it );
    if( rating.success() ) {
        return hint_rating::good;
    } else if( rating.value() == INEDIBLE || rating.value() == INEDIBLE_MUTATION ) {
        return hint_rating::cant;
    }

    return hint_rating::iffy;
}

static hint_rating rate_action_collapse( const item &it )
{
    for( const item_pocket *pocket : it.get_standard_pockets() ) {
        if( !pocket->settings.is_collapsed() ) {
            return hint_rating::good;
        }
    }
    return hint_rating::cant;
}

static hint_rating rate_action_expand( const item &it )
{
    for( const item_pocket *pocket : it.get_standard_pockets() ) {
        if( pocket->settings.is_collapsed() ) {
            return hint_rating::good;
        }
    }
    return hint_rating::cant;
}

static hint_rating rate_action_mend( const avatar &, const item &it )
{
    // TODO: check also if item damage could be repaired via a tool
    if( !it.faults.empty() ) {
        return hint_rating::good;
    }
    return it.faults_potential().empty() ? hint_rating::cant : hint_rating::iffy;
}

static hint_rating rate_action_read( const avatar &you, const item &it )
{
    if( !it.is_book() ) {
        return hint_rating::cant;
    }

    std::vector<std::string> dummy;
    return you.get_book_reader( it, dummy ) ? hint_rating::good : hint_rating::iffy;
}

static hint_rating rate_action_take_off( const avatar &you, const item &it )
{
    if( !it.is_armor() || it.has_flag( flag_NO_TAKEOFF ) || it.has_flag( flag_INTEGRATED ) ) {
        return hint_rating::cant;
    }

    if( you.is_worn( it ) ) {
        return hint_rating::good;
    }

    return hint_rating::iffy;
}

static hint_rating rate_action_use( const avatar &you, const item &it )
{
    if( it.is_container() && it.item_has_uses_recursive() ) {
        return hint_rating::good;
    }
    if( it.is_broken() ) {
        return hint_rating::iffy;
    } else if( it.is_tool() ) {
        return it.ammo_sufficient( &you ) ? hint_rating::good : hint_rating::iffy;
    } else if( it.is_gunmod() ) {
        /** @EFFECT_GUN >0 allows rating estimates for gun modifications */
        if( static_cast<int>( you.get_skill_level( skill_gun ) ) == 0 ) {
            return hint_rating::iffy;
        } else {
            return hint_rating::good;
        }
    } else if( it.is_food() || it.is_medication() || it.is_book() || it.is_armor() ) {
        if( it.is_medication() && !you.can_use_heal_item( it ) ) {
            return hint_rating::cant;
        }
        if( it.is_comestible() && it.is_frozen_liquid() ) {
            return hint_rating::cant;
        }
        // The rating is subjective, could be argued as hint_rating::cant or hint_rating::good as well
        return hint_rating::iffy;
    } else if( it.type->has_use() ) {
        return hint_rating::good;
    }

    return hint_rating::cant;
}

static hint_rating rate_action_wear( const avatar &you, const item &it )
{
    if( !it.is_armor() ) {
        return hint_rating::cant;
    }

    if( you.is_worn( it ) ) {
        return hint_rating::iffy;
    }

    return you.can_wear( it ).success() ? hint_rating::good : hint_rating::iffy;
}

static hint_rating rate_action_wield( const avatar &you, const item &it )
{
    return you.can_wield( it ).success() ? hint_rating::good : hint_rating::iffy;
}

static hint_rating rate_action_insert( const avatar &you, const item_location &loc )
{
    if( loc->will_spill_if_unsealed()
        && loc.where() != item_location::type::map
        && !you.is_wielding( *loc ) ) {

        return hint_rating::cant;
    }
    if( loc.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        return hint_rating::cant;
    }
    return hint_rating::good;
}

/* item submenu for 'i' and '/'
* It use draw_item_info to draw item info and action menu
*
* @param locThisItem the item
* @param iStartX Left coordinate of the item info window
* @param iWidth width of the item info window (height = height of terminal)
* @return getch
*/
int game::inventory_item_menu( item_location locThisItem,
                               const std::function<int()> &iStartX,
                               const std::function<int()> &iWidth,
                               UNUSED const inventory_item_menu_position position )
{
    int cMenu = static_cast<int>( '+' );

    item &oThisItem = *locThisItem;
    // u.has_item(oThisItem) do not include mod pockets, where mounted flashlights are
    if( /* u.has_item(oThisItem) */ true ) {
#if defined(__ANDROID__)
        if( get_option<bool>( "ANDROID_INVENTORY_AUTOADD" ) ) {
            add_key_to_quick_shortcuts( oThisItem.invlet, "INVENTORY", false );
        }
#endif
        const bool bHPR = get_auto_pickup().has_rule( &oThisItem );
        std::vector<iteminfo> vThisItem;
        std::vector<iteminfo> vDummy;
        item_info_data data;
        int iScrollPos = 0;
        int iScrollHeight = 0;
        std::unique_ptr<ui_adaptor> ui;
        shared_ptr_fast<uilist_impl> ui_impl;

        struct inv_menu_entry {
            char key;
            std::string text;
            hint_rating hint;
        };
        const auto build_menu_entries = [&]() {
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
            addentry( 'U', pgettext( "action", "unload" ), u.rate_action_unload( oThisItem ) );
            addentry( 'r', pgettext( "action", "reload" ), u.rate_action_reload( oThisItem ) );
            addentry( 'p', pgettext( "action", "part reload" ), u.rate_action_reload( oThisItem ) );
            addentry( 'm', pgettext( "action", "mend" ), rate_action_mend( u, oThisItem ) );
            addentry( 'D', pgettext( "action", "disassemble" ), rate_action_disassemble( u, oThisItem ) );
            if( oThisItem.is_container() && !oThisItem.is_corpse() ) {
                addentry( 'i', pgettext( "action", "insert" ), rate_action_insert( u, locThisItem ) );
                if( oThisItem.num_item_stacks() > 0 ) {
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

            if( bHPR ) {
                addentry( '-', _( "Auto pickup" ), hint_rating::iffy );
            } else {
                addentry( '+', _( "Auto pickup" ), hint_rating::good );
            }
            return entries;
        };

        const auto execute_menu_action = [&]( const int chosen_menu ) {
            switch( chosen_menu ) {
                case 'a': {
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    if( ( locThisItem->is_gun() && !locThisItem->is_gunmod() ) ||
                        ( locThisItem.get_item()->type->has_use() &&
                          !locThisItem.get_item()->item_has_uses_recursive( true ) ) ) { // NOLINT(bugprone-branch-clone)
                        avatar_action::use_item( u, locThisItem );
                    } else if( locThisItem.get_item()->item_has_uses_recursive() ) {
                        game::item_action_menu( locThisItem );
                    } else if( locThisItem.get_item()->has_relic_activation() &&
                               locThisItem.get_item()->can_use_relic( u ) ) {
                        avatar_action::use_item( u, locThisItem );
                    } else {
                        add_msg( m_info, _( "You can't use a %s there." ), locThisItem->tname() );
                        break;
                    }
                    handler.handle_by( u );
                    break;
                }
                case 'E':
                    if( !locThisItem.get_item()->is_container() ) {
                        avatar_action::eat( u, locThisItem );
                    } else {
                        uistate.open_menu = [locThisItem = locThisItem]() {
                            avatar_action::eat_or_use( get_avatar(),
                                                       game_menus::inv::consume( std::string(), locThisItem ) );
                        };
                    }
                    break;
                case 'W': {
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "wear", locThisItem, true );
                        break;
                    }
#endif
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    u.wear( locThisItem );
                    handler.handle_by( u );
                    break;
                }
                case 'w':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "wield", locThisItem, true );
                        break;
                    }
#endif
                    if( u.can_wield( *locThisItem ).success() ) {
                        contents_change_handler handler;
                        handler.unseal_pocket_containing( locThisItem );
                        u.wield( locThisItem );
                        handler.handle_by( u );
                    } else {
                        add_msg( m_info, "%s", u.can_wield( *locThisItem ).c_str() );
                    }
                    break;
                case 't': {
                    ui_impl.reset();
                    contents_change_handler handler;
                    handler.unseal_pocket_containing( locThisItem );
                    avatar_action::plthrow( u, locThisItem );
                    handler.handle_by( u );
                    break;
                }
                case 'c':
                    u.change_side( locThisItem );
                    break;
                case 'T':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_equipment( "takeoff", locThisItem );
                        break;
                    }
#endif
                    u.takeoff( locThisItem.obtain( u ) );
                    break;
                case 'd':
                    u.drop( locThisItem, u.pos_bub() );
                    break;
                case 'U':
#ifdef MP_ENABLED
                    if( cata_mp::is_client_mode() ) {
                        cata_mp::client_select_unload( locThisItem );
                        break;
                    }
#endif
                    u.unload( locThisItem );
                    break;
                case 'r':
                    reload( locThisItem );
                    break;
                case 'p':
                    reload( locThisItem, true );
                    break;
                case 'm':
                    avatar_action::mend( u, locThisItem );
                    break;
                case 'R':
                    u.read( locThisItem );
                    break;
                case 'D':
                    u.disassemble( locThisItem, false );
                    break;
                case 'f':
                    oThisItem.is_favorite = !oThisItem.is_favorite;
                    if( locThisItem.has_parent() ) {
                        item_location parent = locThisItem.parent_item();
                        item_pocket *const pocket = locThisItem.parent_pocket();
                        if( pocket ) {
                            pocket->restack();
                        } else {
                            debugmsg( "parent container does not contain item" );
                        }
                    }
                    break;
                case 'v':
                    if( oThisItem.is_container() ) {
                        ui_impl.reset();
                        locThisItem.favorite_settings_menu();
                    }
                    break;
                case 'V': {
                    ui_impl.reset();
                    view_recipe_crafting_menu( oThisItem );
                    break;
                }
                case 'i':
                    if( oThisItem.is_container() ) {
                        ui_impl.reset();
                        game_menus::inv::insert_items( locThisItem );
                    }
                    break;
                case 'o':
                    if( oThisItem.is_container() && oThisItem.num_item_stacks() > 0 ) {
                        ui_impl.reset();
                        game_menus::inv::common( locThisItem );
                    }
                    break;
                case '=':
                    game_menus::inv::reassign_letter( oThisItem );
                    break;
                case KEY_PPAGE:
                    iScrollPos -= iScrollHeight;
                    if( ui ) {
                        ui->invalidate_ui();
                    }
                    break;
                case KEY_NPAGE:
                    iScrollPos += iScrollHeight;
                    if( ui ) {
                        ui->invalidate_ui();
                    }
                    break;
                case '+':
                    if( !bHPR ) {
                        get_auto_pickup().add_rule( &oThisItem, true );
                        add_msg( m_info, _( "'%s' added to character pickup rules." ), oThisItem.tname( 1,
                                false ) );
                    }
                    break;
                case '-':
                    if( bHPR ) {
                        get_auto_pickup().remove_rule( &oThisItem );
                        add_msg( m_info, _( "'%s' removed from character pickup rules." ), oThisItem.tname( 1,
                                false ) );
                    }
                    break;
                case '<':
                case '>':
                    for( item_pocket *pocket : oThisItem.get_standard_pockets() ) {
                        pocket->settings.set_collapse( chosen_menu == '>' );
                    }
                    break;
                default:
                    break;
            }
        };

        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<inv_menu_entry> entries = build_menu_entries();
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( entries.size() );
            for( const inv_menu_entry &entry : entries ) {
                options.push_back( {
                    static_cast<int>( entry.key ), std::string( 1, entry.key ), entry.text, true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "game::inventory_item_menu", oThisItem.tname(), options, true ) ) {
                if( ccb::internal::game_split::is_valid_headless_choice( options, *chosen ) ) {
                    cMenu = *chosen;
                    execute_menu_action( cMenu );
                    return cMenu;
                }
            }
            return 0;
        }

        uilist action_menu;

        bool exit = false;
        bool first_execution = true;
        static int lang_version = detail::get_current_language_version();
        catacurses::window w_info;
        do {
            //lang check here is needed to redraw the menu when using "Toggle language to English" option
            if( first_execution || lang_version != detail::get_current_language_version() ) {
                action_menu.reset();
                action_menu.allow_anykey = true;
                float popup_width = 0.0;
                for( const inv_menu_entry &menu_item : build_menu_entries() ) {
                    popup_width = std::max( popup_width,
                                            ccb::internal::game_split::calc_imgui_text_width( menu_item.text.c_str() ) );
                    // The char is used as retval from the uilist *and* as hotkey.
                    action_menu.addentry( menu_item.key, true, menu_item.key, menu_item.text );
                    auto &entry = action_menu.entries.back();
                    switch( menu_item.hint ) {
                        case hint_rating::cant:
                            entry.text_color = c_light_gray;
                            break;
                        case hint_rating::iffy:
                            entry.text_color = c_light_red;
                            break;
                        case hint_rating::good:
                            entry.text_color = c_light_green;
                            break;
                    }
                }

                oThisItem.info( true, vThisItem );

                popup_width += ccb::internal::game_split::calc_imgui_menu_padding_width();
                // Filtering isn't needed, the number of entries is manageable.
                action_menu.filtering = false;
                // Default menu border color is different, this matches the border of the item info window.
                action_menu.border_color = BORDER_COLOR;

                data = item_info_data( oThisItem.tname(), oThisItem.type_name(), vThisItem, vDummy, iScrollPos );
                data.without_getch = true;

                ui = std::make_unique<ui_adaptor>();
                float x = 0.0;
                ui->on_screen_resize( [&]( ui_adaptor & ui ) {
                    w_info = catacurses::newwin( TERMY, iWidth(), point( iStartX(), 0 ) );
                    iScrollHeight = TERMY - 2;
                    ui.position_from_window( w_info );

                    switch( position ) {
                        default:
                        case RIGHT_TERMINAL_EDGE:
                            x = 0.0;
                            break;
                        case LEFT_OF_INFO:
                            x = ( iStartX() * ccb::internal::game_split::calc_imgui_text_width( "X" ) ) - popup_width;
                            break;
                        case RIGHT_OF_INFO:
                            x = ( iStartX() + iWidth() ) * ccb::internal::game_split::calc_imgui_text_width( "X" );
                            break;
                        case LEFT_TERMINAL_EDGE:
                            x = ccb::internal::game_split::calc_imgui_viewport_width() - popup_width;
                            break;
                    }
                    action_menu.desired_bounds = { x, 0.0, popup_width, -1.0 };
                    action_menu.reposition();
                } );
                ui->mark_resize();

                ui->on_redraw( [&]( const ui_adaptor & ) {
                    draw_item_info( w_info, data );
                } );

                action_menu.additional_actions = {
                    { "RIGHT", translation() },
                    { "SCROLL_ITEM_INFO_UP", translation() },
                    { "SCROLL_ITEM_INFO_DOWN", translation() }
                };

                lang_version = detail::get_current_language_version();
                first_execution = false;
            }

            const int prev_selected = action_menu.selected;
            ui_impl = action_menu.query( false );
            if( action_menu.ret >= 0 ) {
                cMenu = action_menu.ret; /* Remember: hotkey == retval, see addentry above. */
            } else if( action_menu.ret == UILIST_UNBOUND && action_menu.ret_act == "RIGHT" ) {
                // Simulate KEY_RIGHT == '\n' (confirm currently selected entry) for compatibility with old version.
                // TODO: ideally this should be done in the uilist, maybe via a callback.
                cMenu = action_menu.ret = action_menu.entries[action_menu.selected].retval;
            } else if( action_menu.ret_act == "PAGE_UP" || action_menu.ret_act == "PAGE_DOWN" ) {
                cMenu = action_menu.ret_act == "PAGE_UP" ? KEY_PPAGE : KEY_NPAGE;
                // Prevent the menu from scrolling with this key. TODO: Ideally the menu
                // could be instructed to ignore these two keys instead of scrolling.
                action_menu.selected = prev_selected;
                action_menu.fselected = prev_selected;
            } else if( action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ||
                       action_menu.ret_act == "SCROLL_ITEM_INFO_DOWN" ) {
                cMenu = action_menu.ret_act == "SCROLL_ITEM_INFO_UP" ? KEY_PPAGE : KEY_NPAGE;
            } else {
                cMenu = 0;
            }

            if( action_menu.ret != UILIST_WAIT_INPUT && action_menu.ret != UILIST_UNBOUND ) {
                exit = true;
                ui = nullptr;
            }

#if defined(TILES)
            action_menu.set_hide( true );
#endif
            execute_menu_action( cMenu );
#if defined(TILES)
            action_menu.set_hide( false );
#endif
        } while( !exit );
    }
    return cMenu;
}
