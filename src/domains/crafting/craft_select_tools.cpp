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
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"

static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

using ccb::internal::crafting_split::aggregate_tool_debits;
using ccb::internal::crafting_split::collect_step_tool_debits;
using ccb::internal::crafting_split::pending_tool_debit;
using ccb::internal::crafting_split::settled_tool_bucket;
using ccb::internal::crafting_split::step_buckets_for_fraction;
using ccb::internal::crafting_split::tool_covered_by_binding;

comp_selection < tool_comp >
ccb::domains::character::select_tool_component( Character &char_self,  const std::vector < tool_comp > &tools, int batch,
                                  temp_crafting_inventory &map_inv, bool can_cancel, bool player_inv, bool npc_query,
                                  const std::function < int( int ) > &charges_required_modifier, bool automatic )
{

    comp_selection < tool_comp > selected;
    auto calc_charges = [&]( const tool_comp & t, bool ui = false ) {
        const int full_craft_charges = item::find_type( t.type )->charge_factor() * t.count * batch;
        const int modified_charges = charges_required_modifier( full_craft_charges );
        return std::max( ui ? full_craft_charges : modified_charges, 1 );
    };

    bool found_nocharge = false;
    std::vector < tool_comp > player_has;
    std::vector < tool_comp > map_has;
    std::vector < tool_comp > both_has;
    // Use charges of any tools that require charges used
    for( auto it = tools.begin(); it != tools.end() && !found_nocharge; ++it ) {
        itype_id type = it->type;
        if( it->count > 0 ) {
            const int count = calc_charges( *it );
            if( player_inv && char_self.crafting_inventory( char_self.pos_bub(), -1 ).has_charges( type, count ) ) {
                player_has.push_back( *it );
            }
            if( map_inv.has_charges( type, count ) ) {
                map_has.push_back( *it );
            }
            // Needed for tools that can have power in a different location, such as a UPS.
            // Will only populate if no other options were found.
            if( player_inv && player_has.size() + map_has.size() == 0 &&
                char_self.crafting_inventory().has_charges( type, count ) ) {
                both_has.push_back( *it );
            }
        } else if( ( player_inv && char_self.has_amount( type, 1 ) ) || map_inv.has_tools( type, 1 ) ) {
            selected.comp = *it;
            found_nocharge = true;
        }
    }
    if( found_nocharge ) {
        selected.use_from = usage_from::none;
        return selected;    // Default to using a tool that doesn't require charges
    }

    if( ( both_has.size() + player_has.size() + map_has.size() == 1 ) || automatic ||
        ( !npc_query && !( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) ) ) {
        if( !both_has.empty() ) {
            selected.use_from = usage_from::both;
            selected.comp = both_has[0];
        } else if( !map_has.empty() ) {
            selected.use_from = usage_from::map;
            selected.comp = map_has[0];
        } else if( !player_has.empty() ) {
            selected.use_from = usage_from::player;
            selected.comp = player_has[0];
        } else {
            selected.use_from = usage_from::none;
            return selected;
        }
    } else { // Variety of options, list them and pick one
        // Populate the list
        struct tool_choice_entry {
            std::string id;
            std::string label;
        };
        std::vector<tool_choice_entry> entries;
        entries.reserve( map_has.size() + player_has.size() + both_has.size() );
        for( const tool_comp &map_ha : map_has ) {
            std::string tmpStr;
            if( item::find_type( map_ha.type )->maximum_charges() > 1 ) {
                tmpStr = string_format( _( "%s (%d/%d charges nearby)" ),
                                        item::nname( map_ha.type ), calc_charges( map_ha, true ),
                                        map_inv.charges_of( map_ha.type ) );
            } else {
                tmpStr = item::nname( map_ha.type ) + _( " (nearby)" );
            }
            entries.push_back( { map_ha.type.str(), std::move( tmpStr ) } );
        }
        for( const tool_comp &player_ha : player_has ) {
            std::string tmpStr;
            if( item::find_type( player_ha.type )->maximum_charges() > 1 ) {
                tmpStr = string_format( _( "%s (%d/%d charges on person)" ),
                                        item::nname( player_ha.type ), calc_charges( player_ha, true ),
                                        char_self.charges_of( player_ha.type ) );
            } else {
                tmpStr = item::nname( player_ha.type );
            }
            entries.push_back( { player_ha.type.str(), std::move( tmpStr ) } );
        }
        for( const tool_comp &both_ha : both_has ) {
            std::string tmpStr;
            if( item::find_type( both_ha.type )->maximum_charges() > 1 ) {
                tmpStr = string_format( _( "%s (%d/%d charges nearby or on person)" ),
                                        item::nname( both_ha.type ), calc_charges( both_ha, true ),
                                        char_self.charges_of( both_ha.type ) );
            } else {
                tmpStr = item::nname( both_ha.type ) + _( " (at hand)" );
            }
            entries.push_back( { both_ha.type.str(), std::move( tmpStr ) } );
        }

        if( entries.empty() ) {  // This SHOULD only happen if cooking with a fire,
            selected.use_from = usage_from::none;
            return selected;    // and the fire goes out.
        }

        const std::string prompt_title = _( "Use which tool?" );
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( entries.size() );
        for( size_t i = 0; i < entries.size(); ++i ) {
            options.push_back( { entries[i].id, entries[i].label, true } );
        }
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            char_self.world(),
            ccb::protocol::ChoiceSpec::select_one(
                "crafting::select_tool_component", prompt_title, std::move( options ), can_cancel ) );
        const int chosen_ret = ( ans != nullptr && !ans->cancelled && ans->selected_index )
                               ? *ans->selected_index : -1;

        if( chosen_ret < 0 || static_cast < size_t>( chosen_ret ) >= map_has.size()
            + player_has.size() + both_has.size() ) {
            selected.use_from = usage_from::cancel;
            return selected;
        }

        size_t uselection = static_cast < size_t >( chosen_ret );
        if( uselection < map_has.size() ) {
            selected.use_from = usage_from::map;
            selected.comp = map_has[uselection];
        } else if( uselection < map_has.size() + player_has.size() ) {
            uselection -= map_has.size();
            selected.use_from = usage_from::player;
            selected.comp = player_has[uselection];
        } else {
            uselection -= map_has.size() + player_has.size();
            selected.use_from = usage_from::both;
            selected.comp = both_has[uselection];
        }
    }

    return selected;
}

bool ccb::domains::character::craft_consume_tools( Character &char_self,  item &craft, int multiplier, bool start_craft )
{
    if( !craft.is_craft() ) {
        debugmsg( "craft_consume_tools() called on non-craft '%s.' Aborting.", craft.tname() );
        return false;
    }
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }

    const auto calc_charges = [&craft, &start_craft, &multiplier]( int charges ) {
        int ret = charges;

        if( ret <= 0 ) {
            return ret;
        }

        // Account for batch size
        ret *= ccb::domains::items::get_making_batch_size( craft );

        // In case more than 5% progress was accomplished in one turn
        ret *= multiplier;

        // Only for the next 5% progress
        ret /= 20;

        // If just starting consume the remainder as well
        if( start_craft ) {
            ret += ( charges * ccb::domains::items::get_making_batch_size( craft ) ) % 20;
        }
        return ret;
    };

    // First check if we still have our cached selections
    std::vector < comp_selection < tool_comp>> cached_tool_selections;
    for( const std::vector < step_tool_alloc > &step_allocs : ccb::domains::items::get_step_tool_allocs( craft ) ) {
        for( const step_tool_alloc &alloc : step_allocs ) {
            cached_tool_selections.push_back( alloc.sel );
        }
    }

    temp_crafting_inventory map_inv;
    map_inv.form_from_map( char_self.pos_bub(), pickup_range, (&char_self) );

    for( const comp_selection < tool_comp > &tool_sel : cached_tool_selections ) {
        itype_id type = tool_sel.comp.type;
        if( tool_sel.comp.count > 0 ) {
            const int count = calc_charges( tool_sel.comp.count );
            switch( tool_sel.use_from ) {
                case usage_from::player:
                    if( !char_self.has_charges( type, count ) ) {
                        char_self.add_msg_player_or_npc(
                            _( "You have insufficient %s charges and can't continue crafting." ),
                            _( "<npcname> has insufficient %s charges and can't continue crafting." ),
                            item::nname( type ) );
                        ccb::domains::items::set_tools_to_continue( craft,  false );
                        return false;
                    }
                    break;
                case usage_from::map:
                    if( !map_inv.has_charges( type, count ) ) {
                        char_self.add_msg_player_or_npc(
                            _( "You have insufficient %s charges and can't continue crafting." ),
                            _( "<npcname> has insufficient %s charges and can't continue crafting." ),
                            item::nname( type ) );
                        ccb::domains::items::set_tools_to_continue( craft,  false );
                        return false;
                    }
                    break;
                case usage_from::both:
                    if( !char_self.crafting_inventory().has_charges( type, count ) ) {
                        char_self.add_msg_player_or_npc(
                            _( "You have insufficient %s charges and can't continue crafting." ),
                            _( "<npcname> has insufficient %s charges and can't continue crafting." ),
                            item::nname( type ) );
                        ccb::domains::items::set_tools_to_continue( craft,  false );
                        return false;
                    }
                    break;
                case usage_from::none:
                case usage_from::cancel:
                case usage_from::num_usages_from:
                    break;
            }
        } else if( ( type != itype_id::NULL_ID() ) && !char_self.has_amount( type, 1 ) &&
                   !map_inv.has_tools( type, 1 ) ) {
            char_self.add_msg_player_or_npc(
                _( "You no longer have a %s and can't continue crafting." ),
                _( "<npcname> no longer has a %s and can't continue crafting." ),
                item::nname( type ) );
            ccb::domains::items::set_tools_to_continue( craft,  false );
            return false;
        }
    }

    // We have the selections, so consume them
    for( const comp_selection < tool_comp > &tool : cached_tool_selections ) {
        comp_selection < tool_comp > to_consume = tool;
        to_consume.comp.count = calc_charges( to_consume.comp.count );
        ccb::domains::character::consume_tools( char_self,  to_consume, 1 );
    }
    return true;
}

bool ccb::domains::character::consume_step_tool_targets( Character &char_self,  item &craft, const std::vector < int > &targets,
        const tripoint_bub_ms &origin, int radius, bool pin_to_map, bool report_shortfall )
{
    const craft_reservation::scoped_own_claims own_claims( char_self.world(), craft );
    std::vector < std::vector < step_tool_alloc>> allocs = ccb::domains::items::get_step_tool_allocs( craft );

    // A selected non-charged tool drains nothing but must still be present, or
    // the step would advance free using a tool the crafter no longer has.
    struct pending_presence {
        itype_id type;
        int step_idx = 0;
        int alloc_idx = 0;
        int new_count = 0;
    };
    std::vector < pending_presence > presence;
    for( int s = 0; s < static_cast < int >( allocs.size() ) &&
         s < static_cast < int >( targets.size() ); ++s ) {
        for( int a = 0; a < static_cast < int >( allocs[s].size() ); ++a ) {
            const step_tool_alloc &alloc = allocs[s][a];
            // Re-check non-charged tool presence on bucket transitions only;
            // verify_step_tools sweeps the step at completion to catch a
            // tool removed within the final bucket.
            if( alloc.sel.comp.count <= 0 && targets[s] > alloc.consumed_buckets &&
                !tool_covered_by_binding( craft, alloc.sel.comp.type ) ) {
                presence.push_back( { alloc.sel.comp.type, s, a, targets[s] } );
            }
        }
    }
    std::vector < settled_tool_bucket > settled;
    const std::vector < pending_tool_debit > debits =
        collect_step_tool_debits( allocs, targets, pin_to_map, &settled );
    for( const settled_tool_bucket &s : settled ) {
        allocs[s.step_idx][s.alloc_idx].consumed_buckets = s.new_count;
    }

    if( debits.empty() && presence.empty() ) {
        ccb::domains::items::set_step_tool_allocs( craft,  allocs );
        return true;
    }

    std::map < itype_id, int > need_player;
    std::map < itype_id, int > need_map;
    std::map < itype_id, int > need_both;
    aggregate_tool_debits( debits, need_player, need_map, need_both );
    // form_from_map is expensive in dense areas; defer it until a map-sourced
    // check actually needs it.  Active crafts with player-held tools never hit
    // need_map and pin_to_map=false, so the inventory is never built.
    std::optional < temp_crafting_inventory > map_inv;
    const auto get_map_inv = [&]() -> const temp_crafting_inventory & {
        if( !map_inv )
        {
            map_inv.emplace();
            map_inv->form_from_map( origin, radius, (&char_self) );
        }
        return *map_inv;
    };
    const auto shortfall = [&]( const std::map < itype_id, int > &need, int which ) -> bool {
for( const std::pair < const itype_id, int > &n : need )
    {
        // The same filter the debit applies, or a reserved tool passes the check
        // and then supplies nothing while the bucket is recorded as paid.
        bool ok = which == 0 ? char_self.has_charges( n.first, n.second, unreserved_filter )
            : which == 1 ? get_map_inv().has_charges( n.first, n.second )
            : char_self.crafting_inventory().has_charges( n.first, n.second );
            if( !ok ) {
                if( report_shortfall ) {
                    char_self.add_msg_player_or_npc(
                        _( "You have insufficient %s charges and can't continue crafting." ),
                        _( "<npcname> has insufficient %s charges and can't continue crafting." ),
                        item::nname( n.first ) );
                }
                return true;
            }
        }
        return false;
    };
    bool presence_short = false;
    for( const pending_presence &p : presence ) {
        // Source the presence check the same way charges are: from the craft tile
        // when the crafter is out of reach, otherwise from the crafter.
        const bool present = pin_to_map ? get_map_inv().has_tools( p.type, 1 )
                             : char_self.crafting_inventory().has_tools( p.type, 1 );
        if( !present ) {
            if( report_shortfall ) {
                char_self.add_msg_player_or_npc(
                    _( "You no longer have the %s and can't continue crafting." ),
                    _( "<npcname> no longer has the %s and can't continue crafting." ),
                    item::nname( p.type ) );
            }
            presence_short = true;
            break;
        }
    }
    if( shortfall( need_player, 0 ) || shortfall( need_map, 1 ) || shortfall( need_both, 2 )
        || presence_short ) {
        ccb::domains::items::set_tools_to_continue( craft,  false );
        return false;
    }

    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        ccb::domains::items::set_tools_to_continue( craft,  false );
        return false;
    }
    map &m = char_self.world()->current_map();
    for( const pending_tool_debit &d : debits ) {
        comp_selection < tool_comp > to_consume = d.sel;
        to_consume.use_from = d.eff_use;
        to_consume.comp.count = d.units;
        ccb::domains::character::consume_tools( char_self,  m, to_consume, 1, origin, radius );
        allocs[d.step_idx][d.alloc_idx].consumed_buckets = d.new_count;
    }
    for( const pending_presence &p : presence ) {
        allocs[p.step_idx][p.alloc_idx].consumed_buckets = p.new_count;
    }
    ccb::domains::items::set_step_tool_allocs( craft,  allocs );
    return true;
}

bool ccb::domains::character::verify_step_tools( Character &char_self,  item &craft, int step_idx,
                                   const tripoint_bub_ms &origin, int radius, bool pin_to_map,
                                   bool report_shortfall )
{
    if( char_self.has_trait( trait_DEBUG_HS ) ) {
        return true;
    }
    const std::vector < std::vector < step_tool_alloc>> &allocs = ccb::domains::items::get_step_tool_allocs( craft );
    if( step_idx < 0 || step_idx >= static_cast < int >( allocs.size() ) ) {
        return true;
    }
    std::optional < temp_crafting_inventory > map_inv;
    const auto get_map_inv = [&]() -> const temp_crafting_inventory & {
        if( !map_inv )
        {
            map_inv.emplace();
            map_inv->form_from_map( origin, radius, (&char_self) );
        }
        return *map_inv;
    };
    for( const step_tool_alloc &alloc : allocs[step_idx] ) {
        if( alloc.sel.comp.count > 0 ) {
            continue;
        }
        if( tool_covered_by_binding( craft, alloc.sel.comp.type ) ) {
            continue;
        }
        const bool present = pin_to_map ? get_map_inv().has_tools( alloc.sel.comp.type, 1 )
                             : char_self.crafting_inventory().has_tools( alloc.sel.comp.type, 1 );
        if( !present ) {
            if( report_shortfall ) {
                char_self.add_msg_player_or_npc(
                    _( "You no longer have the %s and can't continue crafting." ),
                    _( "<npcname> no longer has the %s and can't continue crafting." ),
                    item::nname( alloc.sel.comp.type ) );
            }
            // Resume must reselect; otherwise an OR alternative is unreachable.
            ccb::domains::items::set_tools_to_continue( craft,  false );
            return false;
        }
    }
    return true;
}
