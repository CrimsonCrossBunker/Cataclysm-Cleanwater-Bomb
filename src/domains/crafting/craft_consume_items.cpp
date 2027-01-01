#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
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
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const itype_id itype_water_faucet( "water_faucet" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

// Prompts player to empty all newly-unsealed containers in inventory
// Called after something that might have opened containers (making them buckets) but not emptied them
static void empty_buckets( Character &p )
{
    // First grab (remove) all items that are non-empty buckets and not wielded
    auto buckets = p.remove_items_with( [&p]( const item & it ) {
        return ccb::domains::items::is_bucket_nonempty( it ) && ( !p.get_wielded_item() ||
                &it != &*p.get_wielded_item() );
    }, INT_MAX );
    for( item &it : buckets ) {
        for( const item *in : it.all_items_top() ) {
            drop_or_handle( *in, p );
        }

        ccb::domains::items::clear_items( it );
        drop_or_handle( it, p );
    }
}

namespace
{

struct crafting_component_preview {
    item_location location;
    item snapshot;
    int quantity = 0;
    bool by_charges = false;
    bool infinite_map_source = false;
    vehicle *vehicle_source = nullptr;
    itype_id vehicle_fuel_type;
};

struct finite_water_preview {
    std::map < tripoint_abs_ms, size_t > body_by_tile;
    std::vector < item > bodies;

    item &source_at( map &here, const tripoint_abs_ms &point ) {
        const auto found = body_by_tile.find( point );
        if( found != body_by_tile.end() ) {
            return bodies[found->second];
        }
        std::vector < tripoint_abs_ms > body_tiles;
        item source = finite_water::finite_liquid_from( here, point, &body_tiles );
        const size_t index = bodies.size();
        body_by_tile.emplace( point, index );
        if( !source.is_null() ) {
            for( const tripoint_abs_ms &tile : body_tiles ) {
                body_by_tile.emplace( tile, index );
            }
        }
        bodies.push_back( std::move( source ) );
        return bodies.back();
    }
};

void append_preview_source_locations( item_location location,
                                      const std::function < bool( const item & ) > &filter,
                                      std::vector < item_location > &locations )
{
    if( filter( *location ) ) {
        locations.push_back( location );
    }
    for( item *contained : location->all_items_top( pocket_type::CONTAINER ) ) {
        append_preview_source_locations( item_location( location, contained ), filter, locations );
    }
}

std::vector < tripoint_bub_ms > reachable_crafting_item_points(
    const map &here, const Character &crafter, int radius )
{
    std::vector < tripoint_bub_ms > reachable = ccb::domains::maps::reachable_item_points(
                here, crafter.pos_bub(), radius, 1, 100 );
    ccb::domains::maps::append_crafting_storage_zone_points(
        here, crafter.pos_bub(), radius, &crafter, reachable );
    return reachable;
}

std::vector < item_location > preview_source_locations( map &here, Character &crafter,
        const comp_selection < item_comp > &selection,
        const std::function < bool( const item & ) > &filter, bool preferred, int radius )
{
    const itype_id type = selection.comp.type;
    const std::function < bool( const item & ) > source_filter =
    [&crafter, &filter, &type, preferred]( const item & candidate ) {
        return candidate.typeId() == type && filter( candidate ) &&
               ( !preferred || is_preferred_component( candidate, crafter ) );
    };
    const std::function < bool( const item & ) > map_source_filter =
    [&crafter, &source_filter]( const item & candidate ) {
        return candidate.is_owned_by( crafter, true ) && source_filter( candidate );
    };
    std::vector < item_location > locations;
    if( selection.use_from & usage_from::map ) {
        const std::vector < tripoint_bub_ms > reachable =
            reachable_crafting_item_points( here, crafter, radius );
        for( const tripoint_bub_ms &point : reachable ) {
            if( !ccb::domains::maps::accessible_items( here,  point ) ) {
                continue;
            }
            std::list < item_location > at_point = here.items_with( point, []( const item & ) {
                return true;
            } );
            for( item_location &location : at_point ) {
                append_preview_source_locations( location, map_source_filter, locations );
            }
        }
    }
    if( selection.use_from & usage_from::player ) {
        for( item *candidate : crafter.items_with( source_filter ) ) {
            locations.emplace_back( crafter, candidate );
        }
    }
    return locations;
}

std::optional < item > preview_infinite_map_charge_source( map &here, Character &crafter,
        const itype_id &type, int radius )
{
    const std::vector < tripoint_bub_ms > reachable = ccb::domains::maps::reachable_item_points( here,
            crafter.pos_bub(), radius, 1, 100 );
    for( const tripoint_bub_ms &point : reachable ) {
        item source = ccb::domains::maps::liquid_from( here,  point );
        if( source.typeId() == type && source.charges == item::INFINITE_CHARGES ) {
            return source;
        }
    }
    return std::nullopt;
}

void add_vehicle_preview_source( map &here, const tripoint_bub_ms &point, const itype_id &type,
                                 int &remaining, std::vector < crafting_component_preview > &sources )
{
    const itype_id vehicle_tool_type = type.obj().phase > phase_id::SOLID ?
                                       itype_water_faucet : type;
    const optional_vpart_position vehicle_position = here.veh_at( point );
    if( !vehicle_position ) {
        return;
    }
    const std::optional < vpart_reference > tool_part = vehicle_position->part_with_tool( here,
            vehicle_tool_type );
    if( !tool_part ) {
        return;
    }
    const itype_id &tool_fuel_type = type->tool_slot_first_ammo();
    const itype_id &fuel_type = tool_fuel_type.is_null() ? type : tool_fuel_type;
    vehicle &source_vehicle = tool_part->vehicle();
    int already_planned = 0;
    for( const crafting_component_preview &source : sources ) {
        if( source.vehicle_source == &source_vehicle && source.vehicle_fuel_type == fuel_type ) {
            already_planned += source.quantity;
        }
    }
    const int available = static_cast < int >( source_vehicle.fuel_left( here, fuel_type ) ) -
                          already_planned;
    const int quantity = std::min( remaining, available );
    if( quantity <= 0 ) {
        return;
    }
    item snapshot( type, calendar::turn_zero );
    snapshot.charges = quantity;
    sources.push_back( { item_location::nowhere, snapshot, quantity, true, false,
                         &source_vehicle, fuel_type } );
    remaining -= quantity;
}

} // namespace

namespace
{

void add_preview_candidate( item_location &location, const bool by_charges,
                            std::vector<crafting_component_preview> &sources,
                            std::vector<item_location> &planned_locations, int &remaining )
{
    if( remaining <= 0 || std::find( planned_locations.begin(), planned_locations.end(),
                                     location ) != planned_locations.end() ) {
        return;
    }
    int already_planned = 0;
    for( const crafting_component_preview &source : sources ) {
        if( source.location == location ) {
            already_planned += source.quantity;
        }
    }
    const int available = by_charges ? location->charges - already_planned :
                          ( already_planned == 0 ? 1 : 0 );
    const int quantity = std::min( remaining, available );
    if( quantity <= 0 ) {
        return;
    }
    item snapshot = *location;
    if( by_charges && quantity < snapshot.charges ) {
        ccb::domains::items::mod_charges( snapshot, quantity - snapshot.charges );
    }
    sources.push_back( { location, snapshot, quantity, by_charges, false, nullptr, itype_id() } );
    planned_locations.push_back( location );
    remaining -= quantity;
}

void preview_finite_liquid_sources( map &here, Character &char_self,
                                    const comp_selection<item_comp> &selection,
                                    const std::function<bool( const item & )> &filter,
                                    const std::vector<tripoint_bub_ms> &reachable,
                                    const bool preferred, finite_water_preview &finite_sources,
                                    std::vector<crafting_component_preview> &sources,
                                    int &remaining )
{
    for( const tripoint_bub_ms &point : reachable ) {
        if( remaining <= 0 ) {
            break;
        }
        item &water = finite_sources.source_at( here, here.get_abs( point ) );
        if( water.typeId() != selection.comp.type || water.charges <= 0 ||
            !filter( water ) || !water.is_owned_by( char_self, true ) ||
            ( preferred && !is_preferred_component( water, char_self ) ) ) {
            continue;
        }
        const int quantity = std::min( remaining, water.charges );
        item snapshot = water;
        snapshot.charges = quantity;
        sources.push_back( { item_location::nowhere, snapshot, quantity, true,
                             false, nullptr, itype_id() } );
        water.charges -= quantity;
        remaining -= quantity;
    }
}

void preview_map_selection_pass( map &here, Character &char_self,
                                 const comp_selection<item_comp> &selection,
                                 const std::function<bool( const item & )> &filter,
                                 const int radius, const bool by_charges, const bool preferred,
                                 finite_water_preview &finite_sources,
                                 std::vector<crafting_component_preview> &sources,
                                 std::vector<item_location> &planned_locations, int &remaining )
{
    comp_selection<item_comp> map_selection = selection;
    map_selection.use_from = usage_from::map;
    std::vector<item_location> map_candidates = preview_source_locations(
                here, char_self, map_selection, filter, preferred, radius );
    const std::vector<tripoint_bub_ms> reachable =
        reachable_crafting_item_points( here, char_self, radius );
    if( by_charges && selection.comp.type->phase == phase_id::LIQUID ) {
        preview_finite_liquid_sources( here, char_self, selection, filter, reachable, preferred,
                                       finite_sources, sources, remaining );
    }
    const bool vehicle_first = !by_charges;
    for( const tripoint_bub_ms &point : reachable ) {
        for( item_location &location : map_candidates ) {
            const bool vehicle_location = location.where_recursive() == item_location::type::vehicle;
            if( location.pos_bub( here ) == point && vehicle_location == vehicle_first ) {
                add_preview_candidate( location, by_charges, sources, planned_locations, remaining );
            }
        }
        if( by_charges && remaining > 0 ) {
            add_vehicle_preview_source( here, point, selection.comp.type, remaining, sources );
        }
        for( item_location &location : map_candidates ) {
            const bool vehicle_location = location.where_recursive() == item_location::type::vehicle;
            if( location.pos_bub( here ) == point && vehicle_location != vehicle_first ) {
                add_preview_candidate( location, by_charges, sources, planned_locations, remaining );
            }
        }
    }
}

bool preview_single_selection( map &here, Character &char_self,
                               const comp_selection<item_comp> &selection, const int batch,
                               const std::function<bool( const item & )> &filter, const int radius,
                               finite_water_preview &finite_sources,
                               std::vector<crafting_component_preview> &sources )
{
    const bool by_charges = item::count_by_charges( selection.comp.type ) && selection.comp.count > 0;
    int remaining = selection.comp.count > 0 ? selection.comp.count * batch :
                    std::abs( selection.comp.count );
    if( by_charges && ( selection.use_from & usage_from::map ) ) {
        std::optional<item> infinite_source = preview_infinite_map_charge_source(
                here, char_self, selection.comp.type, radius );
        if( infinite_source ) {
            infinite_source->charges = remaining;
            sources.push_back( { item_location::nowhere, *infinite_source, remaining, true,
                                 true, nullptr, itype_id() } );
            return true;
        }
    }
    std::vector<item_location> planned_locations;
    for( int pass = 0; pass < 2 && remaining > 0; ++pass ) {
        const bool preferred = pass == 0;
        if( selection.use_from & usage_from::map ) {
            preview_map_selection_pass( here, char_self, selection, filter, radius, by_charges,
                                        preferred, finite_sources, sources, planned_locations, remaining );
        }
        if( ( selection.use_from & usage_from::player ) && remaining > 0 ) {
            comp_selection<item_comp> player_selection = selection;
            player_selection.use_from = usage_from::player;
            for( item_location &location : preview_source_locations(
                     here, char_self, player_selection, filter, preferred, radius ) ) {
                add_preview_candidate( location, by_charges, sources, planned_locations, remaining );
            }
        }
    }
    return remaining <= 0;
}

} // namespace

std::optional < item_components > ccb::domains::character::preview_crafting_components(
    Character &char_self,
    const std::vector < comp_selection < item_comp>> &selections, int batch,
    const std::function < bool( const item & ) > &filter, int radius )
{
    std::vector < crafting_component_preview > sources;
    finite_water_preview finite_sources;
    if( char_self.world() == nullptr || char_self.world()->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    map &here = char_self.world()->current_map();
    for( const comp_selection < item_comp > &selection : selections ) {
        if( !preview_single_selection( here, char_self, selection, batch, filter, radius,
                                       finite_sources, sources ) ) {
            return std::nullopt;
        }
    }

    item_components preview;
    for( crafting_component_preview &source : sources ) {
        preview.add( source.snapshot );
    }
    return preview;
}

namespace
{

void consume_component_pass( Character &who, map &m, const usage_from use_from,
                             const std::vector<tripoint_bub_ms> &reachable_pts,
                             const item_comp &selected_comp, const bool by_charges,
                             const bool select_ind, const bool deduct_count,
                             const bool preserve_contents,
                             const std::function<bool( const item & )> &map_filter,
                             const std::function<bool( const item & )> &char_filter,
                             int &real_count, std::list<item> &ret )
{
    const auto prepare_components = [&who, preserve_contents]( std::list<item> &components ) {
        if( !preserve_contents ) {
            remove_ammo( components, who );
        }
    };
    if( use_from & usage_from::map ) {
        if( by_charges ) {
            std::list<item> tmp = m.use_charges( reachable_pts, selected_comp.type, real_count,
                                                 map_filter );
            ret.splice( ret.end(), tmp );
        } else {
            std::list<item> tmp = m.use_amount( reachable_pts, selected_comp.type, real_count,
                                                map_filter, select_ind );
            prepare_components( tmp );
            ret.splice( ret.end(), tmp );
        }
    }
    if( use_from & usage_from::player ) {
        if( by_charges ) {
            std::list<item> tmp = who.use_charges( selected_comp.type, real_count, char_filter );
            if( deduct_count ) {
                for( const item &it : tmp ) {
                    real_count -= it.charges;
                }
            }
            ret.splice( ret.end(), tmp );
        } else {
            std::list<item> tmp = who.use_amount( selected_comp.type, real_count, char_filter,
                                                  select_ind );
            if( deduct_count ) {
                real_count -= tmp.size();
            }
            prepare_components( tmp );
            ret.splice( ret.end(), tmp );
        }
    }
}

void merge_consumed_charges( std::list<item> &ret )
{
    for( auto outer = std::begin( ret ); outer != std::end( ret ); ++outer ) {
        for( auto inner = std::next( outer ); inner != std::end( ret ); ) {
            if( ccb::domains::items::merge_charges( *outer, *inner ) ) {
                inner = ret.erase( inner );
            } else {
                ++inner;
            }
        }
    }
}

} // namespace

std::list < item > Character::consume_items( const comp_selection < item_comp > &is, int batch,
        const std::function < bool( const item & ) > &filter, bool select_ind, bool disable_preference,
        bool preserve_contents )
{
    std::list < item > ret;
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return ret;
    }
    map &m = world()->current_map();

    if( has_trait( trait_DEBUG_HS ) ) {
        return ret;
    }
    // populate a grid of spots that can be reached
    const std::vector < tripoint_bub_ms > reachable_pts =
        reachable_crafting_item_points( m, *this, pickup_range );
    return consume_items( m, is, batch, filter, reachable_pts, select_ind, disable_preference,
                          preserve_contents );
}

std::list < item > Character::consume_items( map &m, const comp_selection < item_comp > &is,
        int batch,
        const std::function < bool( const item & ) > &filter,
        const std::vector < tripoint_bub_ms > &reachable_pts,
        bool select_ind, bool disable_preference, bool preserve_contents )
{
    std::function < bool( const item & ) > unreserved = [&filter]( const item & it ) {
        return filter( it ) && unreserved_filter( it );
    };
    std::function < bool( const item & ) > active_preferred_filter = [this,
    &unreserved]( const item & it ) {
        return unreserved( it ) && is_preferred_component( it, *this );
    };
    std::function < bool( const item & ) > preferred_filter = disable_preference ? unreserved :
            active_preferred_filter;
    const std::function < bool( const item & ) > map_filter =
    [this, &unreserved]( const item & candidate ) {
        return candidate.is_owned_by( *this, true ) && unreserved( candidate );
    };
    const std::function < bool( const item & ) > map_preferred_filter =
    [this, &preferred_filter]( const item & candidate ) {
        return candidate.is_owned_by( *this, true ) && preferred_filter( candidate );
    };

    std::list < item > ret;
    if( has_trait( trait_DEBUG_HS ) ) {
        return ret;
    }

    const item_comp &selected_comp = is.comp;
    const bool by_charges = item::count_by_charges( selected_comp.type ) && selected_comp.count > 0;
    int real_count = ( selected_comp.count > 0 ) ? selected_comp.count * batch : std::abs(
                         selected_comp.count );

    consume_component_pass( *this, m, is.use_from, reachable_pts, selected_comp, by_charges,
                            select_ind, true, preserve_contents, map_preferred_filter,
                            preferred_filter, real_count, ret );
    if( real_count > 0 ) {
        consume_component_pass( *this, m, is.use_from, reachable_pts, selected_comp, by_charges,
                                select_ind, false, preserve_contents, map_filter, filter,
                                real_count, ret );
    }

    if( by_charges && ret.size() > 1 ) {
        merge_consumed_charges( ret );
    }
    // Installation transfers the item intact, including gunmods and loaded magazines.
    if( preserve_contents ) {
        return ret;
    }
    for( item &it : ret ) {
        // leave battery/liquids/gases in their containers, spill out solids
        if( !ccb::domains::items::contains_no_solids( it ) ) {
            ccb::domains::items::spill_contents( it,  *this );
        }
        // todo: make a proper solution that overflows with the proper item_location
        ccb::domains::items::overflow( it,  m, pos_bub( m ) );
    }
    empty_buckets( *this );
    return ret;
}

/* This call is in-efficient when doing it for multiple items with the same map inventory.
In that case, consider using select_item_component with 1 pre-created map inventory, and then passing the results
to consume_items */
std::list < item > Character::consume_items( const std::vector < item_comp > &components, int batch,
        const std::function < bool( const item & ) > &filter,
        const std::function < bool( const itype_id & ) > &select_ind,
        const bool can_cancel, const bool disable_preference, const bool preserve_contents )
{
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( pos_bub(), pickup_range, this );
    comp_selection < item_comp > sel = ccb::domains::character::select_item_component( *this,
                                       components, batch, map_inv, can_cancel,
                                       filter );
    return consume_items( sel, batch, filter, select_ind( sel.comp.type ), disable_preference,
                          preserve_contents );
}

bool ccb::domains::character::consume_software_container( Character &char_self,
        const itype_id &software_id )
{
    for( item_location it : char_self.all_items_loc() ) {
        if( !it.get_item() ) {
            continue;
        }
        if( ccb::domains::items::is_estorage( *( it.get_item() ) ) ) {
            for( const item *soft : ccb::domains::items::softwares( *( it.get_item() ) ) ) {
                if( soft->typeId() == software_id ) {
                    it.remove_item();
                    return true;
                }
            }
        }
    }
    return false;
}
