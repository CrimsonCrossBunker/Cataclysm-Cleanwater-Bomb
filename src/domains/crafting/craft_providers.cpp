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
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"

static const itype_id itype_brick_oven_pseudo( "brick_oven_pseudo" );
static const itype_id itype_butchery_tree_pseudo( "butchery_tree_pseudo" );
static const itype_id itype_fire( "fire" );
static const itype_id itype_water_faucet( "water_faucet" );
static const ter_str_id ter_t_brick_oven( "t_brick_oven" );

namespace ccb::internal::crafting_split
{

namespace
{

void admit_item_provider_tree(
    std::vector<provider_candidate> &out,
    const item &root, const bool carried,
    const std::set<const item *> *independent_contents = nullptr )
{
    const int64_t root_uid = root.uid().get_value();
    root.visit_items( [&out, root_uid, carried, independent_contents]( const item * node,
    const item * parent ) {
        if( parent != nullptr && independent_contents && independent_contents->count( node ) ) {
            return VisitResponse::SKIP;
        }
        provider_candidate cand;
        cand.kind = craft_reservation::provider_kind::item;
        cand.it = node;
        cand.provider_uid = node->uid().get_value();
        cand.nested = parent != nullptr;
        cand.root_uid = root_uid;
        cand.carried = carried;
        out.push_back( cand );
        return VisitResponse::NEXT;
    } );
}

void enumerate_map_terrain_and_env_providers(
    map &m, const std::vector<tripoint_bub_ms> &reachable,
    std::vector<provider_candidate> &out )
{
    for( const tripoint_bub_ms &p : reachable ) {
        const ter_id &t = m.ter( p );
        const itype_id terrain_pseudo =
            t->has_flag( ter_furn_flag::TFLAG_TREE ) ? itype_butchery_tree_pseudo
            : t == ter_t_brick_oven ? itype_brick_oven_pseudo
            : itype_id::NULL_ID();
        if( !terrain_pseudo.is_null() ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::terrain;
            cand.tile = m.get_abs( p );
            cand.ter = t;
            cand.pseudo_type = terrain_pseudo;
            cand.synthesized = item( terrain_pseudo, calendar::now( m.world() ) );
            out.push_back( cand );
        }
    }
    for( const tripoint_bub_ms &p : reachable ) {
        const furn_id &f = m.furn( p );
        if( f != furn_str_id::NULL_ID() && !f->crafting_pseudo_item.is_empty() &&
            furniture_pseudo_available( m, p, f ) ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::furniture;
            cand.tile = m.get_abs( p );
            cand.furn = f;
            cand.pseudo_type = f->crafting_pseudo_item;
            cand.synthesized = furniture_pseudo_item( m, p, f );
            out.push_back( cand );
        }
    }
    for( const tripoint_bub_ms &p : reachable ) {
        const optional_vpart_position vp = m.veh_at( p );
        if( !vp ) {
            continue;
        }
        for( const vpart_tool_source &src_tool : vp->get_tools_with_sources( m ) ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::vehicle_part;
            cand.provider_uid = src_tool.part_base_uid;
            cand.pseudo_type = src_tool.tool.typeId();
            cand.synthesized = src_tool.tool;
            out.push_back( cand );
        }
    }
    bool fire_admitted = false;
    for( const tripoint_bub_ms &p : reachable ) {
        if( !fire_admitted && ccb::domains::maps::has_nearby_fire( m, p, 0 ) ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::environment;
            cand.pseudo_type = itype_fire;
            cand.synthesized = item( itype_fire, calendar::now( m.world() ) );
            cand.synthesized->charges = 1;
            out.push_back( cand );
            fire_admitted = true;
        }
        const item water = ccb::domains::maps::liquid_from( m, p );
        if( !water.is_null() ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::environment;
            cand.pseudo_type = water.typeId();
            cand.synthesized = water;
            out.push_back( cand );
        }
        if( m.furn( p )->has_examine( iexamine::keg ) ) {
            for( const item &held : m.i_at( p ) ) {
                if( held.made_of( phase_id::LIQUID ) ) {
                    provider_candidate cand;
                    cand.kind = craft_reservation::provider_kind::environment;
                    cand.pseudo_type = held.typeId();
                    cand.synthesized = held;
                    out.push_back( cand );
                }
            }
        }
        const optional_vpart_position vp = m.veh_at( p );
        if( vp && vp->part_with_tool( m, itype_water_faucet ) ) {
            for( const item *tank_content : ccb::domains::vehicles::fuel::fuel_items_left( vp->vehicle() ) ) {
                if( tank_content->made_of( phase_id::LIQUID ) ) {
                    provider_candidate cand;
                    cand.kind = craft_reservation::provider_kind::environment;
                    cand.pseudo_type = tank_content->typeId();
                    cand.synthesized = *tank_content;
                    out.push_back( cand );
                }
            }
        }
    }
}

} // namespace

// Deliberately unfiltered: validation searches this layer for providers this craft
// already holds.
std::vector<provider_candidate> enumerate_admitted_providers(
    map &m, const step_source_context &src )
{
    std::vector<provider_candidate> out;
    const std::vector<tripoint_bub_ms> reachable =
        ccb::domains::maps::reachable_flood_steps( m, src.origin, src.radius, 1, 100 );

    for( const tripoint_bub_ms &p : reachable ) {
        if( !ccb::domains::maps::accessible_items( m, p ) ) {
            continue;
        }
        for( const item &stack_item : m.i_at( p ) ) {
            if( ( src.present_char != nullptr && !stack_item.is_owned_by( *src.present_char, true ) ) ||
                stack_item.made_of( phase_id::LIQUID ) ) {
                continue;
            }
            admit_item_provider_tree( out, stack_item, false );
        }
    }

    if( src.present_char != nullptr ) {
        for( const item_location &carried : src.present_char->all_items_loc() ) {
            if( carried && carried.parent_item() == item_location::nowhere ) {
                if( src.present_char->is_worn( *carried ) ) {
                    std::set<const item *> contents;
                    for( const item *child : carried->all_items_top( pocket_type::CONTAINER ) ) {
                        contents.insert( child );
                    }
                    admit_item_provider_tree( out, *carried, true, &contents );
                    for( const item *child : contents ) {
                        admit_item_provider_tree( out, *child, true );
                    }
                } else {
                    admit_item_provider_tree( out, *carried, true );
                }
            }
        }
    }

    for( const tripoint_bub_ms &p : reachable ) {
        if( const std::optional<vpart_reference> vp = m.veh_at( p ).cargo() ) {
            for( const item &it : vp->items() ) {
                if( !it.made_of( phase_id::LIQUID ) ) {
                    admit_item_provider_tree( out, it, false );
                }
            }
        }
    }

    enumerate_map_terrain_and_env_providers( m, reachable, out );

    if( src.present_char != nullptr ) {
        provider_candidate cand;
        cand.kind = craft_reservation::provider_kind::intrinsic;
        cand.intrinsic_owner = src.present_char->getID();
        out.push_back( cand );
        for( const item &pseudo : ccb::domains::character::crafting_pseudo_items( *src.present_char ) ) {
            provider_candidate typed;
            typed.kind = craft_reservation::provider_kind::intrinsic;
            typed.intrinsic_owner = src.present_char->getID();
            typed.pseudo_type = pseudo.typeId();
            typed.synthesized = pseudo;
            out.push_back( typed );
        }
    }
    return out;
}

std::vector < provider_candidate > filter_available_for_binding(
    const ccb::sim::WorldRuntime *const world,
    std::vector < provider_candidate > admitted, const item &craft )
{
    const craft_reservation_index *const idx = try_get_craft_reservations( world );
    if( idx == nullptr ) {
        return admitted;
    }
    const int64_t owner = ccb::domains::items::peek_reservation_owner_token( craft );
    // Every crafting inventory hides a whole top-level item for one claimed descendant,
    // so a root holding another craft's provider is unavailable in full.
    std::set < int64_t > claimed_roots;
    for( const provider_candidate &c : admitted ) {
        if( c.kind == craft_reservation::provider_kind::item &&
            idx->item_claimed_by_other( c.provider_uid, owner ) ) {
            claimed_roots.insert( c.root_uid );
        }
    }
    admitted.erase( std::remove_if( admitted.begin(), admitted.end(),
    [idx, &claimed_roots, owner]( const provider_candidate & c ) {
        switch( c.kind ) {
            case craft_reservation::provider_kind::item:
                return claimed_roots.count( c.root_uid ) > 0 ||
                       idx->item_claimed_by_other( c.provider_uid, owner );
            case craft_reservation::provider_kind::vehicle_part:
                return idx->part_claimed_by_other( c.provider_uid, owner );
            case craft_reservation::provider_kind::furniture:
            case craft_reservation::provider_kind::terrain:
                return c.tile && idx->provider_tile_claimed_by_other( *c.tile, owner );
            default:
                return false;
        }
    } ), admitted.end() );
    return admitted;
}


// Runs on the selection, before anything is written, so a shortfall is a rejection
// rather than a mid-craft pause.  Models the real debit: batch-scaled units through the
// remaining buckets, times charge_factor, against the pool each allocation draws from.
bool charged_pool_feasible_without(
    map &here, const item &craft, const step_source_context &src,
    const std::vector < provider_candidate > &debitable,
    const std::vector < craft_reservation::binding > &selected )
{
    craft_reservation::note_search_expansion( here.world() );
    const std::vector < std::vector < step_tool_alloc>> &allocs = ccb::domains::items::get_step_tool_allocs( craft );
    const int idx = ccb::domains::items::get_current_step( craft );
    if( idx < 0 || idx >= static_cast < int >( allocs.size() ) ) {
        return true;
    }
    // What the step owes by the time it completes: earlier steps are settled, this one
    // runs to its last bucket, later ones have not started.
    std::vector < int > targets( allocs.size(), 0 );
    for( int s = 0; s <= idx; ++s ) {
        targets[s] = 20;
    }
    const bool pin_to_map = src.present_char == nullptr;
    std::map < itype_id, int > need_player;
    std::map < itype_id, int > need_map;
    std::map < itype_id, int > need_both;
    aggregate_tool_debits( collect_step_tool_debits( allocs, targets, pin_to_map, nullptr ),
                           need_player, need_map, need_both );
    if( need_player.empty() && need_map.empty() && need_both.empty() ) {
        return true;
    }

    const hidden_units hidden = units_hidden_by( selected, debitable );
    // Sources with no per-instance charge count of their own are treated as sufficient
    // unless the selection hid them, so the check never refuses a step over a furniture
    // or vehicle tool it cannot meter.  They sit on the map, so a player-only draw
    // cannot reach them.
    const auto unmetered_map_source = [&]( const itype_id & type ) {
        return std::any_of( debitable.begin(), debitable.end(),
        [&]( const provider_candidate & cand ) {
            return cand.kind != craft_reservation::provider_kind::item &&
                   cand.pseudo_type == type && !hidden.covers( cand );
        } );
    };
    // Carried uids the selection puts out of reach, taken from the same enumeration the
    // binding searched.  `covers` tests the exclusion unit, so a sibling sharing a hidden
    // root comes with it; reading the character's own roots instead would miss a wielded
    // tool it cannot drop, which discovery admits and inv_dump omits.
    std::set < int64_t > hidden_carried_uids;
    for( const provider_candidate &cand : debitable ) {
        if( cand.carried && cand.kind == craft_reservation::provider_kind::item &&
            cand.it != nullptr && hidden.covers( cand ) ) {
            hidden_carried_uids.insert( cand.provider_uid );
        }
    }
    // charges_of folds in UPS and bionic power, which belong to no item and vanish along
    // with the last visible tool that can draw on them.  Hiding the selection inside the
    // query is what makes this and the debit reach the same number.
    const auto carried_charges = [&]( const itype_id & type ) {
        if( src.present_char == nullptr ) {
            return 0;
        }
        return src.present_char->charges_of( type, INT_MAX,
        [&hidden_carried_uids]( const item & it ) {
            return unreserved_filter( it ) &&
                   hidden_carried_uids.count( it.uid().get_value() ) == 0;
        } );
    };
    const auto map_charges = [&]( const itype_id & type ) {
        if( unmetered_map_source( type ) ) {
            return INT_MAX;
        }
        int charges = 0;
        std::set < const vehicle * > counted_pools;
        for( const provider_candidate &cand : debitable ) {
            if( cand.kind == craft_reservation::provider_kind::item && cand.it != nullptr &&
                !cand.carried && cand.it->typeId() == type && !hidden.covers( cand ) ) {
                charges += cand.it->ammo_remaining();
                // A cabled tool draws on the vehicle it is plugged into, and the debit
                // discharges that battery, but the battery is shared: it counts once
                // however many tools reach it.
                const vehicle *pool = linked_power_source( here, *cand.it );
                if( pool != nullptr && counted_pools.insert( pool ).second ) {
                    charges += ccb::domains::items::ammo_remaining_linked( *(cand.it),  here ) - cand.it->ammo_remaining();
                }
            }
        }
        return charges;
    };

    // The three pools overlap: a both-sourced draw competes with the player-only and
    // map-only ones for the same charges, so each pool must clear its own supply and
    // all three must clear the combined one.
    std::set < itype_id > types;
    for( const std::map < itype_id, int > *need : {
             &need_player, &need_map, &need_both
         } ) {
        for( const std::pair < const itype_id, int > &n : *need ) {
            types.insert( n.first );
        }
    }
    for( const itype_id &type : types ) {
        const auto owed = []( const std::map < itype_id, int > &need, const itype_id & t ) {
            const auto found = need.find( t );
            return found == need.end() ? 0 : found->second;
        };
        const int from_player = carried_charges( type );
        const int from_map = map_charges( type );
        if( owed( need_player, type ) > from_player || owed( need_map, type ) > from_map ) {
            return false;
        }
        if( from_map != INT_MAX &&
            owed( need_player, type ) + owed( need_map, type ) + owed( need_both, type ) >
            from_player + from_map ) {
            return false;
        }
    }
    return true;
}


// Root qualities are excluded: the unattended gate reads step requirements only, so
// binding root ones would create claims it never validated.
std::vector < craft_reservation::binding > step_binding_requests(
    const item &craft, const recipe &rec, int idx )
{
    const recipe_step &step = rec.steps()[idx];
    std::vector < craft_reservation::binding > reqs;
    const requirement_data::alter_quali_req_vector &quals = step.requirements.get_qualities();
    for( size_t g = 0; g < quals.size(); ++g ) {
        if( quals[g].empty() ) {
            continue;
        }
        // Alternatives are an OR; alternative_index is what a later load validates.
        for( size_t a = 0; a < quals[g].size(); ++a ) {
            craft_reservation::binding req;
            req.group_index = static_cast < int >( g );
            req.alternative_index = static_cast < int >( a );
            req.req = craft_reservation::requirement_kind::quality;
            req.qual = quals[g][a].type;
            req.level = quals[g][a].level;
            // requirement_data::operator* scales tools and components, not qualities.
            req.group_count = quals[g][a].count;
            reqs.push_back( req );
        }
    }

    // The allocation names which alternative of an OR group is in play, and a
    // recipe-root tool reaches a step only as an allocation.
    const std::vector < std::vector < step_tool_alloc>> &allocs = ccb::domains::items::get_step_tool_allocs( craft );
    if( idx >= static_cast < int >( allocs.size() ) ) {
        return reqs;
    }
    const std::vector < std::vector < tool_comp>> &tools = step.requirements.get_tools();
    const std::vector < std::vector < tool_comp>> &root_tools = rec.root_requirements().get_tools();
    for( size_t a = 0; a < allocs[idx].size(); ++a ) {
        const step_tool_alloc &alloc = allocs[idx][a];
        // Charged allocations drain a pool by type, so pinning one instance would make
        // the preflight and the debit disagree.
        if( alloc.sel.comp.count > 0 || alloc.sel.use_from == usage_from::none ||
            alloc.sel.use_from == usage_from::cancel ) {
            continue;
        }
        if( alloc.root_derived != ( a >= tools.size() ) ) {
            continue;
        }
        const std::vector < std::vector < tool_comp>> &groups = alloc.root_derived ? root_tools : tools;
        const size_t group = alloc.root_derived ? a - tools.size() : a;
        if( group >= groups.size() ) {
            continue;
        }
        // The recipe decides charged versus presence; the allocation only decides which
        // alternative of the group was taken.
        int alternative = -1;
        for( size_t k = 0; k < groups[group].size(); ++k ) {
            if( groups[group][k].type == alloc.sel.comp.type && groups[group][k].count <= 0 ) {
                alternative = static_cast < int >( k );
                break;
            }
        }
        if( alternative < 0 ) {
            continue;
        }
        craft_reservation::binding req;
        req.group_index = static_cast < int >( quals.size() + a );
        req.alternative_index = alternative;
        req.req = craft_reservation::requirement_kind::presence_tool;
        req.tool_type = alloc.sel.comp.type;
        // A negative count is the presence idiom, and its magnitude is how many the
        // requirement check demands.
        req.group_count = std::max( 1, std::abs( groups[group][alternative].count ) );
        reqs.push_back( req );
    }
    return reqs;
}

} // namespace ccb::internal::crafting_split
