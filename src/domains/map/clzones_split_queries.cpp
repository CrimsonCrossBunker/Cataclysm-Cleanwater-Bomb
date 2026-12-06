#include "domains/map/clzones.h"

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/identity_random.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/character/player_control.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/study_zone_ui.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_zone.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "domains/map/clzones_split_internal.h"

static const flag_id json_flag_FIREWOOD( "FIREWOOD" );
static const item_category_id item_category_food( "food" );
static const itype_id itype_disassembly( "disassembly" );
static const zone_type_id zone_type_CAMP_FOOD( "CAMP_FOOD" );
static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_DISASSEMBLE( "DISASSEMBLE" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_LOOT_CORPSE( "LOOT_CORPSE" );
static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_DEFAULT( "LOOT_DEFAULT" );
static const zone_type_id zone_type_LOOT_DRINK( "LOOT_DRINK" );
static const zone_type_id zone_type_LOOT_FOOD( "LOOT_FOOD" );
static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );
static const zone_type_id zone_type_LOOT_PDRINK( "LOOT_PDRINK" );
static const zone_type_id zone_type_LOOT_PFOOD( "LOOT_PFOOD" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );
static const zone_type_id zone_type_LOOT_WOOD( "LOOT_WOOD" );
static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );
static const zone_type_id zone_type_NO_NPC_PICKUP( "NO_NPC_PICKUP" );

namespace
{
bool query_contains( const zone_data &zone, const tripoint_abs_ms &point,
                     const zone_query_context &query )
{
    const auto bounds = zone.query_bounds( query );
    return zone.get_enabled() && zone.matches_query( query ) &&
           inclusive_cuboid<tripoint_abs_ms>( bounds.first, bounds.second ).contains( point );
}

bool query_near( const zone_data &zone, const tripoint_abs_ms &point, int range,
                 const zone_query_context &query )
{
    if( range < 0 || !zone.matches_query( query ) || !zone.get_enabled() ) {
        return false;
    }
    const auto bounds = zone.query_bounds( query );
    if( bounds.first.x() > bounds.second.x() || bounds.first.y() > bounds.second.y() ||
        bounds.first.z() > bounds.second.z() ) {
        return false;
    }
    const tripoint_abs_ms nearest( std::clamp( point.x(), bounds.first.x(), bounds.second.x() ),
                                   std::clamp( point.y(), bounds.first.y(), bounds.second.y() ),
                                   std::clamp( point.z(), bounds.first.z(), bounds.second.z() ) );
    return square_dist( point, nearest ) <= range;
}
} // namespace

const std::unordered_set<tripoint_abs_ms> &zone_manager::get_point_set( const zone_type_id &type,
        const faction_id &fac ) const
{
    static const std::unordered_set<tripoint_abs_ms> empty_set;
    const auto &type_iter = area_cache.find( zone_data::make_type_hash( type, fac ) );
    if( type_iter == area_cache.end() ) {
        return empty_set;
    }

    return type_iter->second;
}

std::unordered_set<tripoint_bub_ms> zone_manager::get_point_set_loot( const tripoint_abs_ms &where,
        int radius, const faction_id &fac ) const
{
    return get_point_set_loot( where, radius, false, fac );
}

std::unordered_set<tripoint_bub_ms> zone_manager::get_point_set_loot( const tripoint_abs_ms &where,
        int radius, bool npc_search, const faction_id &fac, const zone_query_context *query ) const
{
    std::unordered_set<tripoint_bub_ms> res;
    map *const here = ccb::internal::clzones_split::zone_map( *this );
    if( here == nullptr ) {
        return res;
    }
    if( query ) {
        const auto collect = [&]( const zone_data & zone ) {
            if( zone.get_faction() != fac || zone.get_type().str().compare( 0, 4, "LOOT" ) != 0 ||
                !query_near( zone, where, radius, *query ) ) {
                return;
            }
            const auto bounds = zone.query_bounds( *query );
            const auto offset = []( int value, int64_t amount ) {
                return static_cast<int>( std::clamp<int64_t>( static_cast<int64_t>( value ) + amount,
                    INT_MIN, INT_MAX ) );
            };
            const tripoint_abs_ms low( std::max( bounds.first.x(), offset( where.x(), -int64_t( radius ) ) ),
                                       std::max( bounds.first.y(), offset( where.y(), -int64_t( radius ) ) ),
                                       std::max( bounds.first.z(), offset( where.z(), -int64_t( radius ) ) ) );
            const tripoint_abs_ms high( std::min( bounds.second.x(), offset( where.x(), radius ) ),
                                        std::min( bounds.second.y(), offset( where.y(), radius ) ),
                                        std::min( bounds.second.z(), offset( where.z(), radius ) ) );
            for( const tripoint_abs_ms &point : tripoint_range<tripoint_abs_ms>( low, high ) ) {
                if( !npc_search || !has( zone_type_NO_NPC_PICKUP, point, fac, query ) ) {
                    res.insert( here->get_bub( point ) );
                }
            }
        };
        for( const zone_data &zone : zones ) {
            collect( zone );
        }
        if( query->scope != zone_scope::personal_only ) {
            for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                collect( *zone );
            }
        }
        return res;
    }
    // The cache key is "<type>__FAC__<faction>", so the zone type prefix can be
    // tested directly on the key without unhashing or allocating a substring.
    // Only entries that clear that cheap test pay for constructing the faction id.
    for( const auto &cache : area_cache ) {
        if( !string_starts_with( cache.first, "LOOT" ) ||
            fac != zone_data::unhash_fac( cache.first ) ) {
            continue;
        }
        for( const tripoint_abs_ms &point : cache.second ) {
            if( square_dist( where, point ) <= radius ) {
                res.emplace( here->get_bub( point ) );
            }
        }
    }
    for( const auto &cache : vzone_cache ) {
        if( !string_starts_with( cache.first, "LOOT" ) ||
            fac != zone_data::unhash_fac( cache.first ) ) {
            continue;
        }
        for( const tripoint_abs_ms &point : cache.second ) {
            if( square_dist( where, point ) <= radius ) {
                res.emplace( here->get_bub( point ) );
            }
        }
    }

    if( npc_search ) {
        for( const auto &cache : vzone_cache ) {
            zone_type_id type = zone_data::unhash_type( cache.first );
            if( type == zone_type_NO_NPC_PICKUP ) {
                for( const tripoint_abs_ms &point : cache.second ) {
                    res.erase( here->get_bub( point ) );
                }
            }
        }
    }

    return res;
}

const std::unordered_set<tripoint_abs_ms> &zone_manager::get_vzone_set( const zone_type_id &type,
        const faction_id &fac ) const
{
    static const std::unordered_set<tripoint_abs_ms> empty_set;
    //Only regenerate the vehicle zone cache if any vehicles have moved
    const auto &type_iter = vzone_cache.find( zone_data::make_type_hash( type, fac ) );
    if( type_iter == vzone_cache.end() ) {
        return empty_set;
    }

    return type_iter->second;
}

bool zone_manager::has_terrain( const zone_type_id &type, const tripoint_abs_ms &where,
                                const faction_id &fac, const zone_query_context *query ) const
{
    if( query ) {
        return std::any_of( zones.begin(), zones.end(), [&]( const zone_data & zone ) {
            return zone.get_enabled() && zone.get_type() == type && zone.get_faction() == fac &&
                   query_contains( zone, where, *query );
        } );
    }
    const auto &it = area_cache.find( zone_data::make_type_hash( type, fac ) );
    return it != area_cache.end() && it->second.count( where ) > 0;
}

bool zone_manager::has_vehicle( const zone_type_id &type, const tripoint_abs_ms &where,
                                const faction_id &fac, const zone_query_context *query ) const
{
    if( query && query->scope == zone_scope::personal_only ) {
        return false;
    }
    if( query ) {
        map *const here = ccb::internal::clzones_split::zone_map( *this );
        if( here == nullptr ) {
            return false;
        }
        for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
            if( zone->get_type() == type && zone->get_faction() == fac &&
                query_contains( *zone, where, *query ) ) {
                return true;
            }
        }
        return false;
    }
    const auto &it = vzone_cache.find( zone_data::make_type_hash( type, fac ) );
    return it != vzone_cache.end() && it->second.count( where ) > 0;
}

bool zone_manager::has( const zone_type_id &type, const tripoint_abs_ms &where,
                        const faction_id &fac, const zone_query_context *query ) const
{
    return has_terrain( type, where, fac, query ) || has_vehicle( type, where, fac, query );
}

bool zone_manager::has_near( const zone_type_id &type, const tripoint_abs_ms &where, int range,
                             const faction_id &fac, const zone_query_context *query ) const
{
    if( query ) {
        for( const zone_data &zone : zones ) {
            if( zone.get_type() == type && zone.get_faction() == fac &&
                query_near( zone, where, range, *query ) ) {
                return true;
            }
        }
        if( query->scope != zone_scope::personal_only ) {
            if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
                for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                    if( zone->get_type() == type && zone->get_faction() == fac &&
                        query_near( *zone, where, range, *query ) ) {
                        return true;
                    }
                }
            }
        }
        return false;
    }
    const auto &point_set = get_point_set( type, fac );
    for( const tripoint_abs_ms &point : point_set ) {
        if( square_dist( point, where ) <= range ) {
            return true;
        }
    }

    const auto &vzone_set = get_vzone_set( type, fac );
    for( const tripoint_abs_ms &point : vzone_set ) {
        if( point.z() == where.z() ) {
            if( square_dist( point, where ) <= range ) {
                return true;
            }
        }
    }

    return false;
}

std::vector<zone_data const *> zone_manager::get_near_zones( const zone_type_id &type,
        const tripoint_abs_ms &where, int range,
        const faction_id &fac ) const
{
    std::vector<zone_data const *> ret;
    for( const zone_data &zone : zones ) {
        if( square_dist( zone.get_center_point(), where ) <= range && zone.get_type() == type &&
            zone.get_faction() == fac ) {
            ret.emplace_back( &zone );
        }
    }

    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( const zone_data *zone : vzones ) {
            if( square_dist( zone->get_center_point(), where ) <= range && zone->get_type() == type &&
                zone->get_faction() == fac ) {
                ret.emplace_back( zone );
            }
        }
    }

    return ret;
}

bool zone_manager::has_loot_dest_near( const tripoint_abs_ms &where ) const
{
    for( const auto &ztype : get_types() ) {
        const zone_type_id &type = ztype.first;
        if( type == zone_type_CAMP_FOOD || type == zone_type_FARM_PLOT ||
            type == zone_type_LOOT_UNSORTED || type == zone_type_LOOT_IGNORE ||
            type == zone_type_CONSTRUCTION_BLUEPRINT ||
            type == zone_type_NO_AUTO_PICKUP || type == zone_type_NO_NPC_PICKUP ) {
            continue;
        }
        if( has_near( type, where ) ) {
            return true;
        }
    }
    return false;
}

const zone_data *zone_manager::get_zone_at( const tripoint_abs_ms &where,
        const zone_type_id &type, const faction_id &fac, const zone_query_context *query ) const
{
    std::vector<zone_data const *> ret = get_zones_at( where, type, fac, query );
    if( !ret.empty() ) {
        return ret.front();
    }

    return nullptr;
}

std::vector<zone_data const *> zone_manager::get_zones_at( const tripoint_abs_ms &where,
        const zone_type_id &type, const faction_id &fac, const zone_query_context *query ) const
{
    std::vector<zone_data const *> ret;
    for( const zone_data &zone : zones ) {
        if( ( query ? query_contains( zone, where, *query ) : zone.has_inside( where ) ) &&
            zone.get_type() == type && zone.get_faction() == fac ) {
            ret.emplace_back( &zone );
        }
    }
    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here,
                      query ? where.z() : here->get_abs_sub().z() );
        for( const zone_data *zone : vzones ) {
            if( ( query ? query_contains( *zone, where, *query ) : zone->has_inside( where ) ) &&
                zone->get_type() == type && zone->get_faction() == fac ) {
                ret.emplace_back( zone );
            }
        }
    }
    return ret;
}

bool zone_manager::custom_loot_has( const tripoint_abs_ms &where, const item *it,
                                    const zone_type_id &ztype, const faction_id &fac,
                                    std::optional<bool> from_vehicle,
                                    std::unordered_map<const zone_data *, bool> *memo, const zone_query_context *query ) const
{
    std::vector<zone_data const *> const zones = get_zones_at( where, ztype, fac, query );
    if( zones.empty() || !it ) {
        return false;
    }
    item const *const check_it = ccb::domains::items::this_or_single_content( *(it) );
    for( zone_data const *zone : zones ) {
        if( !zone->get_enabled() ) {
            continue;
        }
        if( from_vehicle && zone->get_is_vehicle() != *from_vehicle ) {
            continue;
        }
        if( memo ) {
            const auto cached = memo->find( zone );
            if( cached != memo->end() ) {
                if( cached->second ) {
                    return true;
                }
                continue;
            }
        }

        std::string const filter_string = zone->options().get_mark_value();
        bool has = false;
        if( ztype == zone_type_LOOT_CUSTOM ) {
            const std::function<bool( const item & )> &z = cached_item_filter( filter_string );
            has = z( *check_it ) || ( check_it != it && z( *it ) );
        } else if( ztype == zone_type_LOOT_ITEM_GROUP ) {
            has = item_group::group_contains_item( item_group_id( filter_string ),
                                                   check_it->typeId() ) ||
                  ( check_it != it &&
                    item_group::group_contains_item( item_group_id( filter_string ),
                        it->typeId() ) );
        }
        if( memo ) {
            memo->emplace( zone, has );
        }
        if( has ) {
            return true;
        }
    }

    return false;
}

std::unordered_set<tripoint_abs_ms> zone_manager::get_near( const zone_type_id &type,
        const tripoint_abs_ms &where, int range, const item *it, const faction_id &fac,
        const zone_query_context *query ) const
{
    std::unordered_set<tripoint_abs_ms> selected_points;
    if( query ) {
        // Enumerate only the requested neighborhood, without changing the
        // global avatar cache or expanding a distant personal rectangle.
        const auto offset = []( int value, int64_t amount ) {
            return static_cast<int>( std::clamp<int64_t>( static_cast<int64_t>( value ) + amount,
                INT_MIN, INT_MAX ) );
        };
        for( const zone_data &zone : zones ) {
            if( zone.get_type() != type || zone.get_faction() != fac ||
                !query_near( zone, where, range, *query ) ) {
                continue;
            }
            const auto bounds = zone.query_bounds( *query );
            const tripoint_abs_ms low( std::max( bounds.first.x(), offset( where.x(), -int64_t( range ) ) ),
                                       std::max( bounds.first.y(), offset( where.y(), -int64_t( range ) ) ),
                                       std::max( bounds.first.z(), offset( where.z(), -int64_t( range ) ) ) );
            const tripoint_abs_ms high( std::min( bounds.second.x(), offset( where.x(), range ) ),
                                        std::min( bounds.second.y(), offset( where.y(), range ) ),
                                        std::min( bounds.second.z(), offset( where.z(), range ) ) );
            for( const tripoint_abs_ms &point : tripoint_range<tripoint_abs_ms>( low, high ) ) {
                selected_points.insert( point );
            }
        }
    }
    const auto &point_set = query ? selected_points : get_point_set( type, fac );
    std::unordered_set<tripoint_abs_ms> near_point_set;
    // filtered zone answers the same for every tile it covers, and one zone can
    // cover hundreds of them
    std::unordered_map<const zone_data *, bool> filter_memo;

    for( const tripoint_abs_ms &point : point_set ) {
        if( square_dist( point, where ) <= range ) {
            if( ( type != zone_type_LOOT_CUSTOM && type != zone_type_LOOT_ITEM_GROUP ) ||
                ( it != nullptr && custom_loot_has( point, it, type, fac, std::nullopt,
                                                    &filter_memo, query ) ) ) {
                near_point_set.insert( point );
            }
        }
    }

    if( query && query->scope == zone_scope::personal_only ) {
        return near_point_set;
    }
    std::unordered_set<tripoint_abs_ms> selected_vehicle_points;
    if( query ) {
        if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
            for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                if( zone->get_type() == type && zone->get_faction() == fac &&
                    query_near( *zone, where, range, *query ) ) {
                    // Native vehicle zones are bound to one cargo mount.
                    selected_vehicle_points.insert( zone->get_start_point() );
                }
            }
        }
    }
    const auto &vzone_set = query ? selected_vehicle_points : get_vzone_set( type, fac );
    for( const tripoint_abs_ms &point : vzone_set ) {
        if( point.z() == where.z() ) {
            if( square_dist( point, where ) <= range ) {
                if( ( type != zone_type_LOOT_CUSTOM && type != zone_type_LOOT_ITEM_GROUP ) ||
                    ( it != nullptr && custom_loot_has( point, it, type, fac, std::nullopt,
                                                        &filter_memo, query ) ) ) {
                    near_point_set.insert( point );
                }
            }
        }
    }

    return near_point_set;
}

std::optional<tripoint_abs_ms> zone_manager::get_nearest( const zone_type_id &type,
        const tripoint_abs_ms &where, int range, const faction_id &fac ) const
{
    if( range < 0 ) {
        return std::nullopt;
    }

    tripoint_abs_ms nearest_pos( INT_MIN, INT_MIN, INT_MIN );
    int nearest_dist = range + 1;
    const std::unordered_set<tripoint_abs_ms> &point_set = get_point_set( type, fac );
    for( const tripoint_abs_ms &p : point_set ) {
        int cur_dist = square_dist( p, where );
        if( cur_dist < nearest_dist ) {
            nearest_dist = cur_dist;
            nearest_pos = p;
            if( nearest_dist == 0 ) {
                return nearest_pos;
            }
        }
    }

    const std::unordered_set<tripoint_abs_ms> &vzone_set = get_vzone_set( type, fac );
    for( const tripoint_abs_ms &p : vzone_set ) {
        int cur_dist = square_dist( p, where );
        if( cur_dist < nearest_dist ) {
            nearest_dist = cur_dist;
            nearest_pos = p;
            if( nearest_dist == 0 ) {
                return nearest_pos;
            }
        }
    }
    if( nearest_dist > range ) {
        return std::nullopt;
    }
    return nearest_pos;
}

zone_type_id zone_manager::get_near_zone_type_for_item( const item &it,
        const tripoint_abs_ms &where, int range, const faction_id &fac,
        const float base_spoil_multiplier, const zone_query_context *query ) const
{
    const item_category &cat = ccb::domains::items::get_category_of_contents( it );

    if( has_near( zone_type_LOOT_CUSTOM, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_CUSTOM, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_CUSTOM;
        }
    }
    if( has_near( zone_type_LOOT_ITEM_GROUP, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_ITEM_GROUP, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_ITEM_GROUP;
        }
    }
    if( it.has_flag( json_flag_FIREWOOD ) ) {
        if( has_near( zone_type_LOOT_WOOD, where, range, fac, query ) ) {
            return zone_type_LOOT_WOOD;
        }
    }
    if( it.is_corpse() ) {
        if( has_near( zone_type_LOOT_CORPSE, where, range, fac, query ) ) {
            return zone_type_LOOT_CORPSE;
        }
    }
    if( it.typeId() == itype_disassembly ) {
        if( has_near( zone_type_DISASSEMBLE, where, range, fac, query ) ) {
            return zone_type_DISASSEMBLE;
        }
    }

    std::optional<zone_type_id> zone_check_first = cat.priority_zone( it );
    if( zone_check_first && has_near( *zone_check_first, where, range, fac, query ) ) {
        return *zone_check_first;
    }

    std::optional<zone_type_id> zone_cat = cat.zone();
    if( zone_cat && has_near( *zone_cat, where, range, fac, query ) ) {
        return *cat.zone();
    }

    if( cat.get_id() == item_category_food ) {

        const item *it_food = nullptr;
        bool perishable = false;
        // Look for food, and whether any contents which will spoil if left out.
        // Food crafts and food without comestible, like MREs, will fall down to LOOT_FOOD.
        it.visit_items( [&it_food, &perishable, base_spoil_multiplier](
        const item * node, const item * parent ) {
            if( node && node->is_food() ) {
                it_food = node;

                if( ccb::domains::items::goes_bad( *(node) ) ) {
                    float spoil_multiplier = base_spoil_multiplier;
                    if( parent ) {
                        const item_pocket *parent_pocket = ccb::domains::items::contained_where( *(parent),  *node );
                        if( parent_pocket ) {
                            spoil_multiplier = std::min( spoil_multiplier,
                                                         parent_pocket->spoil_multiplier() );
                        }
                    }
                    if( spoil_multiplier > 0.0f ) {
                        perishable = true;
                    }
                }
            }
            return VisitResponse::NEXT;
        } );

        if( it_food != nullptr ) {
            if( it_food->get_comestible()->comesttype == "DRINK" ) {
                if( perishable && has_near( zone_type_LOOT_PDRINK, where, range, fac, query ) ) {
                    if( !get_near( zone_type_LOOT_PDRINK, where, range, &it, fac, query ).empty() ) {
                        return zone_type_LOOT_PDRINK;
                    }
                } else if( has_near( zone_type_LOOT_DRINK, where, range, fac, query ) ) {
                    if( !get_near( zone_type_LOOT_DRINK, where, range, &it, fac, query ).empty() ) {
                        return zone_type_LOOT_DRINK;
                    }
                }
            }

            if( perishable && has_near( zone_type_LOOT_PFOOD, where, range, fac, query ) ) {
                if( !get_near( zone_type_LOOT_PFOOD, where, range, &it, fac, query ).empty() ) {
                    return zone_type_LOOT_PFOOD;
                }
            }
        }
        if( !get_near( zone_type_LOOT_FOOD, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_FOOD;
        }
    }

    if( has_near( zone_type_LOOT_DEFAULT, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_DEFAULT, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_DEFAULT;
        }
    }

    return zone_type_id::NULL_ID();
}

std::vector<zone_data> zone_manager::get_zones( const zone_type_id &type,
        const tripoint_abs_ms &where, const faction_id &fac, const zone_query_context *query ) const
{
    auto zones = std::vector<zone_data>();

    for( const zone_data &zone : this->zones ) {
        if( zone.get_type() == type && zone.get_faction() == fac ) {
            if( query ? query_contains( zone, where, *query ) : zone.has_inside( where ) ) {
                zones.emplace_back( zone );
            }
        }
    }

    return zones;
}

const zone_data *zone_manager::get_zone_at( const tripoint_abs_ms &where, bool loot_only,
        const faction_id &fac, const zone_query_context *query ) const
{
    auto const check = [&fac, loot_only, &where, query]( zone_data const & z ) {
        return z.get_faction() == fac &&
               ( !loot_only || z.get_type().str().substr( 0, 4 ) == "LOOT" ) &&
               ( query ? query_contains( z, where, *query ) : z.has_inside( where ) );
    };
    for( auto it = zones.rbegin(); it != zones.rend(); ++it ) {
        if( check( *it ) ) {
            return &*it;
        }
    }
    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto const vzones = ccb::domains::maps::get_vehicle_zones( *here,
                            query ? where.z() : here->get_abs_sub().z() );
        for( zone_data *it : vzones ) {
            if( check( *it ) ) {
                return &*it;
            }
        }
    }
    return nullptr;
}

const zone_data *zone_manager::get_bottom_zone(
    const tripoint_abs_ms &where, const faction_id &fac ) const
{
    for( auto it = zones.rbegin(); it != zones.rend(); ++it ) {
        const zone_data &zone = *it;
        if( zone.get_faction() != fac ) {
            continue;
        }

        if( zone.has_inside( where ) ) {
            return &zone;
        }
    }
    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( auto it = vzones.rbegin(); it != vzones.rend(); ++it ) {
            const zone_data *zone = *it;
            if( zone->get_faction() != fac ) {
                continue;
            }

            if( zone->has_inside( where ) ) {
                return zone;
            }
        }
    }

    return nullptr;
}
