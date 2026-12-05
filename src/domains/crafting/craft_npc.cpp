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
#include "creature_tracker.h"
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
#include "sim/world/choice_session.h"
#include "inventory.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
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
#include "player_control.h"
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
#include "sim/world/world_runtime.h"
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
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ||
        char_self.world()->creatures() == nullptr ) {
        return {};
    }
    const map &here = char_self.world()->current_map();
    return char_self.world()->creatures()->get_characters_if( [&char_self, &here]( const Character & guy ) {
        // NPCs can help craft if awake, taking orders, within pickup range and have clear path
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( *char_self.world(), guy.getID() );
        return char_self.getID() != guy.getID()
               && !( guy.world() != nullptr && &guy == &guy.world()->player() )
               && ( is_mp_partner ? cata_mp::is_partner_helping( *char_self.world(), guy.getID(), char_self.getID() ) :
                    !( guy.world() != nullptr && guy.world()->controls() != nullptr ?
                       guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() ) )
               && !guy.in_sleep_state()
               && guy.is_obeying( char_self )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && here.clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#else
        return getID() != guy.getID()
               && !( guy.world() != nullptr && guy.world()->controls() != nullptr ?
                     guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() )
               && !guy.in_sleep_state()
               && guy.is_obeying( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && here.clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#endif
    } );
}

std::vector < Character * > ccb::domains::character::get_crafting_group( const Character &char_self )
{
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ||
        char_self.world()->creatures() == nullptr ) {
        return {};
    }
    const map &here = char_self.world()->current_map();
    return char_self.world()->creatures()->get_characters_if( [&char_self, &here]( const Character & guy ) {
#ifdef MP_ENABLED
        const bool is_mp_partner = cata_mp::is_partner_npc( *char_self.world(), guy.getID() );
        return guy.is_ally( char_self )
               && ( !is_mp_partner || cata_mp::is_partner_helping( *char_self.world(), guy.getID(), char_self.getID() ) )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && here.clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#else
        return guy.is_ally( *this )
               && rl_dist( guy.pos_bub(), pos_bub() ) < pickup_range
               && here.clear_path( pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
#endif
    } );
}

static bool is_anyone_crafting( ccb::sim::WorldRuntime *rt, const item_location &itm,
                                const Character *you = nullptr )
{
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return false;
    }
    for( const npc &guy : rt->creatures()->all_npcs() ) {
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
            if( !is_anyone_crafting( world(), to_craft, this ) ) {
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );
    if( to_craft ) {
        return to_craft;
    }

    // check items around npc
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return to_craft;
    }
    map &here = world()->current_map();
    for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
        if( here.dangerous_field_at( adj ) ) {
            continue;
        }
        for( item &itm : here.i_at( adj ) ) {
            if( itm.get_var( "crafter", "" ) == identity_.name ) {
                to_craft = item_location( map_cursor( here, adj ), &itm );
                if( !is_anyone_crafting( world(), to_craft, this ) ) {
                    return to_craft;
                }
            }
        }
        if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
            for( item &itm : vp->items() ) {
                if( itm.get_var( "crafter", "" ) == identity_.name ) {
                    to_craft = item_location( vehicle_cursor( vp->vehicle(), vp->part_index() ), &itm );
                    if( !is_anyone_crafting( world(), to_craft, this ) ) {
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
            if( !is_anyone_crafting( world(), to_craft, this ) ) {
                craft_item_list.push_back( to_craft );
            }
        }
        return VisitResponse::NEXT;
    } );

    if( world() != nullptr && world()->active_map_context() != nullptr ) {
        map &here = world()->current_map();
        for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
            if( here.dangerous_field_at( adj ) ) {
                continue;
            }
            for( item &itm : here.i_at( adj ) ) {
                if( itm.is_craft() && ccb::domains::items::get_making( itm ).npc_can_craft( dummy ) ) {
                    item_location to_craft = item_location( map_cursor( here, adj ), &itm );
                    if( !is_anyone_crafting( world(), to_craft, this ) ) {
                        craft_item_list.push_back( to_craft );
                    }
                }
            }
            if( const std::optional < vpart_reference > vp = here.veh_at( adj ).cargo() ) {
                for( item &itm : vp->items() ) {
                    if( itm.is_craft() && ccb::domains::items::get_making( itm ).npc_can_craft( dummy ) ) {
                        item_location to_craft = item_location( vehicle_cursor( vp->vehicle(), vp->part_index() ), &itm );
                        if( !is_anyone_crafting( world(), to_craft, this ) ) {
                            craft_item_list.push_back( to_craft );
                        }
                    }
                }
            }
        }
    }

    if( craft_item_list.empty() ) {
        ccb::domains::character::craft( *this,  loc, goto_recipe );
    } else {
        const std::vector<ccb::protocol::ChoiceOption> options = {
            { "craft_new", _( "Craft new item" ), true },
            { "work_on_craft", _( "Work on craft" ), true }
        };
        const ccb::protocol::ChoiceAnswer *mode_ans = ccb::sim::ChoiceSession::query_active(
            world(),
            ccb::protocol::ChoiceSpec::select_one(
                "crafting::do_npc_craft_mode", _( "Craft what?" ), options ) );
        const int menu_ret = ( mode_ans != nullptr && !mode_ans->cancelled && mode_ans->selected_index )
                             ? *mode_ans->selected_index : -1;

        if( menu_ret == 0 ) {
            ccb::domains::character::craft( *this,  loc, goto_recipe );
        } else if( menu_ret == 1 ) {
            std::vector<ccb::protocol::ChoiceOption> item_opts;
            item_opts.reserve( craft_item_list.size() );
            for( size_t idx = 0; idx < craft_item_list.size(); ++idx ) {
                item_opts.push_back( {
                    std::to_string( idx ), craft_item_list[idx]->tname(), true
                } );
            }
            const ccb::protocol::ChoiceAnswer *items_ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::select_many(
                    "crafting::do_npc_craft_items", _( "Craft what?" ), std::move( item_opts ) ) );
            if( items_ans != nullptr && !items_ans->cancelled ) {
                for( const int picked : items_ans->selected_indices ) {
                    if( picked >= 0 && static_cast<size_t>( picked ) < craft_item_list.size() ) {
                        craft_item_list[picked]->set_var( "crafter", identity_.name );
                    }
                }
                assign_activity( multi_craft_activity_actor() );
            }
        }
    }
}
