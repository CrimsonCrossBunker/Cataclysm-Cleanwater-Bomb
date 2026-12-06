#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"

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

#include "activities/activity_actor_definitions.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/choice_session.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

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
        const bool is_mp_partner = char_self.world()->mp_hooks() != nullptr &&
                                   char_self.world()->mp_hooks()->is_partner_npc(
                                       *char_self.world(), guy.getID().get_value() );
        return char_self.getID() != guy.getID()
               && !( guy.world() != nullptr && &guy == &guy.world()->player() )
               && ( is_mp_partner ?
                    char_self.world()->mp_hooks()->is_partner_helping(
                        *char_self.world(), guy.getID().get_value(),
                        char_self.getID().get_value() ) :
                    !( guy.world() != nullptr && guy.world()->controls() != nullptr ?
                       guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() ) )
               && !guy.in_sleep_state()
               && guy.is_obeying( char_self )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && here.clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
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
        const bool is_mp_partner = char_self.world()->mp_hooks() != nullptr &&
                                   char_self.world()->mp_hooks()->is_partner_npc(
                                       *char_self.world(), guy.getID().get_value() );
        return guy.is_ally( char_self )
               && ( !is_mp_partner ||
                    char_self.world()->mp_hooks()->is_partner_helping(
                        *char_self.world(), guy.getID().get_value(),
                        char_self.getID().get_value() ) )
               && rl_dist( guy.pos_bub(), char_self.pos_bub() ) < pickup_range
               && here.clear_path( char_self.pos_bub(), guy.pos_bub(), pickup_range, 1, 100 );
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
