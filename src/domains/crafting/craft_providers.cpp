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

// Deliberately unfiltered: validation searches this layer for providers this craft
// already holds.
std::vector < provider_candidate > enumerate_admitted_providers(
    const step_source_context &src )
{
    map &m = get_map();
    std::vector < provider_candidate > out;
    // The same flood fill the crafting inventory and the charge debit use, so a provider
    // behind a wall cannot bind and then fail every gate that would draw on it.
    const std::vector < tripoint_bub_ms > reachable =
        ccb::domains::maps::reachable_flood_steps( m,  src.origin, src.radius, 1, 100 );

    const auto admit_tree = [&out]( const item & root, bool carried,
    const std::set < const item * > *independent_contents = nullptr ) {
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
    };

    // Mirrors form_from_map: accessibility is judged per provider tile, and ownership
    // gates the top-level item only.
    for( const tripoint_bub_ms &p : reachable ) {
        if( !ccb::domains::maps::accessible_items( m,  p ) ) {
            continue;
        }
        for( const item &stack_item : m.i_at( p ) ) {
            if( src.present_char != nullptr &&
                !stack_item.is_owned_by( *src.present_char, true ) ) {
                continue;
            }
            if( stack_item.made_of( phase_id::LIQUID ) ) {
                continue;
            }
            admit_tree( stack_item, false );
        }
    }

    if( src.present_char != nullptr ) {
        for( const item_location &carried : src.present_char->all_items_loc() ) {
            if( carried && carried.parent_item() == item_location::nowhere ) {
                if( src.present_char->is_worn( *carried ) ) {
                    // A worn backpack can carry multiple independent providers.
                    // Magazine/mod pockets still belong to the worn item's unit.
                    std::set < const item * > contents;
                    for( const item *child : carried->all_items_top( pocket_type::CONTAINER ) ) {
                        contents.insert( child );
                    }
                    admit_tree( *carried, true, &contents );
                    for( const item *child : contents ) {
                        admit_tree( *child, true );
                    }
                } else {
                    admit_tree( *carried, true );
                }
            }
        }
    }

    // Vehicle cargo enters outside the accessibility block, mirroring form_inventory.
    for( const tripoint_bub_ms &p : reachable ) {
        if( const std::optional < vpart_reference > vp = m.veh_at( p ).cargo() ) {
            for( const item &it : vp->items() ) {
                if( !it.made_of( phase_id::LIQUID ) ) {
                    admit_tree( it, false );
                }
            }
        }
    }

    // Terrain has no pseudo item field, so trees and brick ovens reach the pool through
    // the same hardcoded pair form_from_map uses.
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
            cand.synthesized = item( terrain_pseudo, calendar::turn );
            out.push_back( cand );
        }
    }

    // Unlike ground items, these face no accessibility or ownership check.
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

    // Keyed by the part's base item, which survives renumbering and movement.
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

    // Generated sources, abstract and shared: a fire is taken from nobody by being bound.
    // Only fire is deduplicated, matching provide_pseudo_item against the liquid rows'
    // ordinary stacking.
    bool fire_admitted = false;
    for( const tripoint_bub_ms &p : reachable ) {
        if( !fire_admitted && ccb::domains::maps::has_nearby_fire( m,  p, 0 ) ) {
            provider_candidate cand;
            cand.kind = craft_reservation::provider_kind::environment;
            cand.pseudo_type = itype_fire;
            cand.synthesized = item( itype_fire, calendar::turn );
            cand.synthesized->charges = 1;
            out.push_back( cand );
            fire_admitted = true;
        }
        const item water = ccb::domains::maps::liquid_from( m,  p );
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

    // Read from the admitted character, not resolve_crafter, which resolves anywhere in
    // the bubble and would outlive the range that drops their carried items.
    if( src.present_char != nullptr ) {
        provider_candidate cand;
        cand.kind = craft_reservation::provider_kind::intrinsic;
        cand.intrinsic_owner = src.present_char->getID();
        out.push_back( cand );
        // A presence requirement names an item type, so innate items enter typed while
        // the capability candidate above covers qualities.
        for( const item &pseudo : ccb::domains::character::crafting_pseudo_items( *(src.present_char) ) ) {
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
    std::vector < provider_candidate > admitted, const item &craft )
{
    const craft_reservation_index &idx = get_craft_reservations();
    const int64_t owner = ccb::domains::items::peek_reservation_owner_token( craft );
    // Every crafting inventory hides a whole top-level item for one claimed descendant,
    // so a root holding another craft's provider is unavailable in full.
    std::set < int64_t > claimed_roots;
    for( const provider_candidate &c : admitted ) {
        if( c.kind == craft_reservation::provider_kind::item &&
            idx.item_claimed_by_other( c.provider_uid, owner ) ) {
            claimed_roots.insert( c.root_uid );
        }
    }
    admitted.erase( std::remove_if( admitted.begin(), admitted.end(),
    [&idx, &claimed_roots, owner]( const provider_candidate & c ) {
        switch( c.kind ) {
            case craft_reservation::provider_kind::item:
                return claimed_roots.count( c.root_uid ) > 0 ||
                       idx.item_claimed_by_other( c.provider_uid, owner );
            case craft_reservation::provider_kind::vehicle_part:
                return idx.part_claimed_by_other( c.provider_uid, owner );
            case craft_reservation::provider_kind::furniture:
            case craft_reservation::provider_kind::terrain:
                return c.tile && idx.provider_tile_claimed_by_other( *c.tile, owner );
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
    const item &craft, const step_source_context &src,
    const std::vector < provider_candidate > &debitable,
    const std::vector < craft_reservation::binding > &selected )
{
    craft_reservation::note_search_expansion();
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
        map &here = get_map();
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
