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
#include "activity_liquid_handling.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "legacy_frontends/menus/crafting_prompts.h"
#include "inventory.h"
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
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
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
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );

std::vector < Character * > ccb::domains::character::get_crafting_helpers( const Character &char_self )
{
    return g->get_characters_if( [&char_self]( const Character & guy ) {
        // NPCs can help craft if awake, taking orders, within pickup range and have clear path
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( guy.getID() );
        return char_self.getID() != guy.getID()
               && !guy.capabilities().requires_prompts
               && ( !is_mp_partner || cata_mp::is_partner_helping( guy.getID(), char_self.getID() ) )
               && !guy.in_sleep_state()
               && guy.is_obeying( char_self )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && get_map().clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#else
        return getID() != guy.getID()
               && !guy.capabilities().requires_prompts
               && !guy.in_sleep_state()
               && guy.is_obeying( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && get_map().clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#endif
    } );
}

std::vector < Character * > ccb::domains::character::get_crafting_group( const Character &char_self )
{
    return g->get_characters_if( [&char_self]( const Character & guy ) {
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( guy.getID() );
        return guy.is_ally( char_self )
               && ( !is_mp_partner || cata_mp::is_partner_helping( guy.getID(), char_self.getID() ) )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && get_map().clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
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
            ( guy.mind().activity.id() == ACT_CRAFT || guy.mind().activity.id() == ACT_CRAFT_WAIT ) &&
            !guy.mind().activity.targets.empty() ) {
            item_location target = guy.mind().activity.targets.back();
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
        if( itm->get_var( "crafter", "" ) == identity_.name ) {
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
            if( itm.get_var( "crafter", "" ) == identity_.name ) {
                to_craft = item_location( map_cursor( adj ), &itm );
                if( !is_anyone_crafting( to_craft, this ) ) {
                    return to_craft;
                }
            }
        }
        if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
            for( item &itm : vp->items() ) {
                if( itm.get_var( "crafter", "" ) == identity_.name ) {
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
        if( itm->is_craft() && ccb::domains::items::get_making( *(itm) ).npc_can_craft( dummy ) ) {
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
            if( itm.is_craft() && ccb::domains::items::get_making( itm ).npc_can_craft( dummy ) ) {
                item_location to_craft = item_location( map_cursor( adj ), &itm );
                if( !is_anyone_crafting( to_craft, this ) ) {
                    craft_item_list.push_back( to_craft );
                }
            }
        }
        if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
            for( item &itm : vp->items() ) {
                if( itm.is_craft() && ccb::domains::items::get_making( itm ).npc_can_craft( dummy ) ) {
                    item_location to_craft = item_location( vehicle_cursor( vp->vehicle(), vp->part_index() ), &itm );
                    if( !is_anyone_crafting( to_craft, this ) ) {
                        craft_item_list.push_back( to_craft );
                    }
                }
            }
        }
    }

    if( craft_item_list.empty() ) {
        ccb::domains::character::craft( *this,  loc, goto_recipe );
    } else {
        ccb::legacy_frontends::menus::crafting_menu_config mode_cfg;
        mode_cfg.text = "Craft what?";
        const std::vector<ccb::legacy_frontends::menus::crafting_menu_option> options = {
            { 0, "craft_new", _( "Craft new item" ), true },
            { 1, "work_on_craft", _( "Work on craft" ), true },
        };
        const int menu_ret = ccb::legacy_frontends::menus::choose_crafting_menu(
                                 "crafting::do_npc_craft_mode", mode_cfg, options );

        if( menu_ret == 0 ) {
            ccb::domains::character::craft( *this,  loc, goto_recipe );
        } else if( menu_ret == 1 ) {
            int selected = 0;
            auto build_entries = [&]( int prev_selected ) {
                std::vector<ccb::legacy_frontends::menus::crafting_menu_option> item_opts;
                item_opts.reserve( 2 + craft_item_list.size() );
                item_opts.emplace_back( 0, "0", "Start crafting", true );
                item_opts.emplace_back( 1, "1", "Select all", true );
                int index = 2;

                for( item_location &itm : craft_item_list ) {
                    // set flag to craft
                    bool enable = itm->get_var( "crafter", "" ) == identity_.name;
                    if( prev_selected == 1 ) {
                        itm->set_var( "crafter", identity_.name );
                        enable = true;
                    } else if( prev_selected == index ) {
                        if( enable ) {
                            itm->erase_var( "crafter" );
                            enable = false;
                        } else {
                            itm->set_var( "crafter", identity_.name );
                            enable = true;
                        }
                    }
                    const std::string entry = enable ?
                                              string_format( "[x] %s", itm->tname() ) :
                                              string_format( "[ ] %s", itm->tname() );
                    item_opts.emplace_back( index, std::to_string( index ), entry, true );
                    index++;
                }
                return item_opts;
            };

            do {
                const auto item_opts = build_entries( selected );
                ccb::legacy_frontends::menus::crafting_menu_config item_cfg;
                item_cfg.text = "Craft what?";
                item_cfg.initial_selected = selected;
                selected = ccb::legacy_frontends::menus::choose_crafting_menu(
                               "crafting::do_npc_craft_items", item_cfg, item_opts );
                if( selected == 0 ) {
                    assign_activity( multi_craft_activity_actor() );
                }
            } while( selected >= 1 );
        }
    }
}
