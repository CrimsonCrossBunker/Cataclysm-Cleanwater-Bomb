#include "crafting.h"

#include <item_wakeup.h>

#define MP_ENABLED
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_liquid_handling.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "crafting_gui.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "effect_on_condition.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "input_popup.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "safe_reference.h"
#include "item_unload.h"
#include "mp_inventory_activity.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );

using ccb::internal::crafting_split::resolve_headless_choice;

std::vector < Character * > Character::get_crafting_helpers() const
{
    return g->get_characters_if( [this]( const Character & guy ) {
        // NPCs can help craft if awake, taking orders, within pickup range and have clear path
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( guy.getID() );
        return getID() != guy.getID()
               && guy.is_npc()
               && ( !is_mp_partner || cata_mp::is_partner_helping( guy.getID(), getID() ) )
               && !guy.in_sleep_state()
               && guy.is_obeying( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && get_map().clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#else
        return getID() != guy.getID()
               && guy.is_npc()
               && !guy.in_sleep_state()
               && guy.is_obeying( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && get_map().clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#endif
    } );
}

std::vector < Character * > Character::get_crafting_group() const
{
    return g->get_characters_if( [this]( const Character & guy ) {
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( guy.getID() );
        return guy.is_ally( *this )
               && ( !is_mp_partner || cata_mp::is_partner_helping( guy.getID(), getID() ) )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && get_map().clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#else
        return guy.is_ally( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && get_map().clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#endif
    } );
}

static bool is_anyone_crafting( const item_location &itm, const Character *you = nullptr )
{
    for( const npc &guy : g->all_npcs() ) {
        if( !( you && you->getID() == guy.getID() ) &&
            ( guy.activity.id() == ACT_CRAFT || guy.activity.id() == ACT_CRAFT_WAIT ) &&
            !guy.activity.targets.empty() ) {
            item_location target = guy.activity.targets.back();
            if( target == itm ) {
                return true;
            }
        }
    }
    return false;
}

item_location npc::get_item_to_craft()
{
    // check inventory
    item_location to_craft;
    visit_items( [ this, &to_craft ]( item * itm, item * ) {
        if( itm->get_var( "crafter", "" ) == name ) {
            to_craft = item_location( *this, itm );
            if( !is_anyone_crafting( to_craft, this ) ) {
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );
    if( to_craft ) {
        return to_craft;
    }

    // check items around npc
    map &here = get_map();
    for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
        if( here.dangerous_field_at( adj ) ) {
            continue;
        }
        for( item &itm : here.i_at( adj ) ) {
            if( itm.get_var( "crafter", "" ) == name ) {
                to_craft = item_location( map_cursor( adj ), &itm );
                if( !is_anyone_crafting( to_craft, this ) ) {
                    return to_craft;
                }
            }
        }
        if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
            for( item &itm : vp->items() ) {
                if( itm.get_var( "crafter", "" ) == name ) {
                    to_craft = item_location( vehicle_cursor( vp->vehicle(), vp->part_index() ), &itm );
                    if( !is_anyone_crafting( to_craft, this ) ) {
                        return to_craft;
                    }
                }
            }
        }
    }
    return to_craft;
}

void npc::do_npc_craft( const std::optional < tripoint_bub_ms > &loc, const recipe_id &goto_recipe )
{
    std::vector < item_location > craft_item_list;
    std::string dummy;

    visit_items( [ this, &craft_item_list, &dummy ]( item * itm, item * ) {
        if( itm->is_craft() && itm->get_making().npc_can_craft( dummy ) ) {
            item_location to_craft = item_location( *this, itm );
            if( !is_anyone_crafting( to_craft, this ) ) {
                craft_item_list.push_back( to_craft );
            }
        }
        return VisitResponse::NEXT;
    } );

    map &here = get_map();
    for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
        if( here.dangerous_field_at( adj ) ) {
            continue;
        }
        for( item &itm : here.i_at( adj ) ) {
            if( itm.is_craft() && itm.get_making().npc_can_craft( dummy ) ) {
                item_location to_craft = item_location( map_cursor( adj ), &itm );
                if( !is_anyone_crafting( to_craft, this ) ) {
                    craft_item_list.push_back( to_craft );
                }
            }
        }
        if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
            for( item &itm : vp->items() ) {
                if( itm.is_craft() && itm.get_making().npc_can_craft( dummy ) ) {
                    item_location to_craft = item_location( vehicle_cursor( vp->vehicle(), vp->part_index() ), &itm );
                    if( !is_anyone_crafting( to_craft, this ) ) {
                        craft_item_list.push_back( to_craft );
                    }
                }
            }
        }
    }

    if( craft_item_list.empty() ) {
        craft( loc, goto_recipe );
    } else {
        int menu_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::vector<ccb::core::ui_prompt_option> options = {
                { 0, "craft_new", _( "Craft new item" ), true },
                { 1, "work_on_craft", _( "Work on craft" ), true },
            };
            menu_ret = resolve_headless_choice(
                           ccb::core::try_headless_choose(
                               "crafting::do_npc_craft_mode", "Craft what?", options, true ),
                           options );
        } else {
            uilist menu;
            menu.text = "Craft what?";
            menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Craft new item" ) );
            menu.addentry( 1, true, MENU_AUTOASSIGN, _( "Work on craft" ) );
            menu.query();
            menu_ret = menu.ret;
        }

        if( menu_ret == 0 ) {
            craft( loc, goto_recipe );
        } else if( menu_ret == 1 ) {
            int selected = 0;
            auto build_entries = [&]( int prev_selected, const auto & add_entry ) {
                add_entry( 0, "Start crafting" );
                add_entry( 1, "Select all" );
                int index = 2;

                for( item_location &itm : craft_item_list ) {
                    // set flag to craft
                    bool enable = itm->get_var( "crafter", "" ) == name;
                    if( prev_selected == 1 ) {
                        itm->set_var( "crafter", name );
                        enable = true;
                    } else if( prev_selected == index ) {
                        if( enable ) {
                            itm->erase_var( "crafter" );
                            enable = false;
                        } else {
                            itm->set_var( "crafter", name );
                            enable = true;
                        }
                    }
                    const std::string entry = enable ?
                                              string_format( "[x] %s", itm->tname() ) :
                                              string_format( "[ ] %s", itm->tname() );
                    add_entry( index, entry );
                    index++;
                }
            };

            if( ccb::core::has_active_ui_prompt_hook() ) {
                do {
                    std::vector<ccb::core::ui_prompt_option> options;
                    options.reserve( 2 + craft_item_list.size() );
                    build_entries( selected, [&]( int retval, const std::string & label ) {
                        options.push_back( { retval, std::to_string( retval ), label, true } );
                    } );
                    selected = resolve_headless_choice(
                                   ccb::core::try_headless_choose(
                                       "crafting::do_npc_craft_items", "Craft what?", options, true ),
                                   options );
                    if( selected == 0 ) {
                        assign_activity( multi_craft_activity_actor() );
                    }
                } while( selected >= 1 );
            } else {
                uilist item_selection;
                do {
                    item_selection.init();
                    item_selection.text = "Craft what?";
                    item_selection.selected = selected;
                    build_entries( selected, [&]( int retval, const std::string & label ) {
                        item_selection.addentry( retval, true, MENU_AUTOASSIGN, label );
                    } );
                    item_selection.query();

                    selected = item_selection.ret;
                    if( selected == 0 ) {
                        assign_activity( multi_craft_activity_actor() );
                    }
                } while( selected >= 1 );
            }
        }
    }
}
