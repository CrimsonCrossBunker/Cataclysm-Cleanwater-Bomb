#include "domains/map/clzones.h"

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/debug.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "domains/character/player_control.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_zone.h"
#include "domains/systems/translations.h"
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
#include "domains/map/clzones_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );

bool zone_manager::has_defined( const zone_type_id &type, const faction_id &fac ) const
{
    const auto &type_iter = area_cache.find( zone_data::make_type_hash( type, fac ) );
    return type_iter != area_cache.end();
}

void zone_manager::cache_data( bool update_avatar )
{
    invalidate_zone_queries();
    area_cache.clear();
    if( world() == nullptr ) {
        return;
    }
    Character &player_character = world()->u();
    tripoint_abs_ms cached_shift = player_character.pos_abs();
    for( zone_data &elem : zones ) {
        if( !elem.get_enabled() || ( elem.get_is_personal() && elem.get_personal_owner().is_valid() &&
                                     elem.get_personal_owner() != player_character.getID() ) ) {
            continue;
        }

        // update the current cached locations for each personal zone
        // if we are flagged to update the locations with this cache
        // but do not update while a zone activity has frozen the shift
        if( elem.get_is_personal() && update_avatar && !personal_shift_frozen ) {
            elem.update_cached_shift( cached_shift );
        }

        const std::string &type_hash = elem.get_type_hash();
        auto &cache = area_cache[type_hash];

        // Draw marked area
        for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                 elem.get_start_point(), elem.get_end_point() ) ) {
            cache.insert( p );
        }
    }
}

void zone_manager::reset_disabled()
{
    bool changed = false;
    for( zone_data &elem : zones ) {
        if( elem.get_temporarily_disabled() ) {
            elem.set_enabled( *this, true );
            elem.set_temporary_disabled( *this, false );
            changed = true;
        }
    }

    if( changed ) {
        cache_data();
    }
}

void zone_manager::cache_avatar_location()
{
    if( personal_shift_frozen || world() == nullptr ) {
        return;
    }

    Character &player_character = world()->u();
    tripoint_abs_ms cached_shift = player_character.pos_abs();
    for( zone_data &elem : zones ) {
        // update the current cached locations for each personal zone
        if( elem.get_is_personal() && ( !elem.get_personal_owner().is_valid() ||
                                        elem.get_personal_owner() == player_character.getID() ) ) {
            elem.update_cached_shift( cached_shift );
        }
    }
}

void zone_manager::freeze_personal_shift()
{
    personal_shift_frozen = true;
}

void zone_manager::unfreeze_personal_shift()
{
    personal_shift_frozen = false;
}

void zone_manager::cache_vzones_if_dirty( map *pmap )
{
    map *const here = pmap == nullptr ? ccb::internal::clzones_split::zone_map( *this ) : pmap;
    if( here == nullptr ) {
        return;
    }
    if( !vzones_dirty_ && cached_vzones_abs_sub_ == here->get_abs_sub() &&
        !ccb::domains::maps::check_vehicle_zones( *here, here->get_abs_sub().z() ) ) {
        return;
    }
    cache_vzones( here );
}

void zone_manager::cache_vzones( map *pmap )
{
    invalidate_zone_queries();
    vzone_cache.clear();
    map *const here = pmap == nullptr ? ccb::internal::clzones_split::zone_map( *this ) : pmap;
    if( here == nullptr ) {
        vzones_dirty_ = true;
        cached_vzones_abs_sub_ = tripoint_abs_sm::invalid;
        return;
    }
    vzones_dirty_ = false;
    cached_vzones_abs_sub_ = here->get_abs_sub();
    auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
    for( zone_data *elem : vzones ) {
        if( !elem->get_enabled() ) {
            continue;
        }

        const std::string &type_hash = elem->get_type_hash();
        auto &cache = vzone_cache[type_hash];

        // TODO: looks very similar to the above cache_data - maybe merge it?

        // Draw marked area
        for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                 elem->get_start_point(), elem->get_end_point() ) ) {
            cache.insert( p );
        }
    }
}

// CAREFUL: This function has the ability to move the passed in zone reference depending on
// which constructor of the key-value pair we use which depends on new_zone being an rvalue or lvalue and constness.
// If you are passing new_zone from a non-const iterator, be prepared for a move! This
// may break some iterators like map iterators if you are less specific!
zone_data *zone_manager::create_vehicle_loot_zone( vehicle &vehicle,
        const tripoint_rel_ms &mount_point,
        zone_data &new_zone, map *pmap )
{
    //create a vehicle loot zone
    auto *previous_owner = new_zone.get_vehicle_owner().get();
    new_zone.set_is_vehicle( true );
    new_zone.set_vehicle_owner( vehicle );
    auto nz = vehicle.loot_zones.emplace( mount_point, new_zone );
    const vehicle_zone_locator locator{ vehicle.get_safe_reference(), nz->second.get_lifetime_identity() };
    if( map *const here = pmap == nullptr ? ccb::internal::clzones_split::zone_map( *this ) : pmap ) {
        ccb::domains::maps::register_vehicle_zone( *here, &vehicle );
    }
    if( !rebind_vehicle_zone_locators( locator ) && previous_owner == nullptr ) {
        added_vzones.push_back( locator );
    }
    cache_vzones( pmap );
    return find_vehicle_zone( locator );
}

namespace
{
enum class vehicle_bind_outcome { not_vehicle, cancelled, bound };

vehicle_bind_outcome try_bind_vehicle_zone(
    zone_manager &mgr, map *const here, const faction_id &fac,
    const zone_type_id &type, const tripoint_abs_ms &start, const tripoint_abs_ms &end,
    const bool silent, zone_data &new_zone, map *const pmap, zone_data *&out_zone )
{
    out_zone = nullptr;
    if( here == nullptr || start != end ) {
        return vehicle_bind_outcome::not_vehicle;
    }
    const optional_vpart_position vp = here->veh_at( here->get_bub( start ) );
    if( !vp || vp->vehicle().get_owner() != fac || !vp.cargo() ) {
        return vehicle_bind_outcome::not_vehicle;
    }
    bool bind_vehicle = silent;
    if( !silent && ccb::sim::active_choice_session( mgr.world() ) != nullptr ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    mgr.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "clzones::bind_vehicle_cargo",
                        _( "Bind this zone to the cargo part here?" ), true ) );
        if( ans == nullptr || ans->cancelled ) {
            return vehicle_bind_outcome::cancelled;
        }
        bind_vehicle = ans->confirmed;
    }
    if( !bind_vehicle ) {
        return vehicle_bind_outcome::not_vehicle;
    }
    // TODO: refactor zone options for proper validation code
    if( !silent &&
        ( type == zone_type_FARM_PLOT || type == zone_type_CONSTRUCTION_BLUEPRINT ) ) {
        ccb::sim::messages::push(
            mgr.world(), m_info, "%s",
            _( "You cannot add that type of zone to a vehicle." ) );
        return vehicle_bind_outcome::cancelled;
    }
    out_zone = mgr.create_vehicle_loot_zone( vp->vehicle(), vp->mount_pos3(), new_zone, pmap );
    return vehicle_bind_outcome::bound;
}
} // namespace

zone_data *zone_manager::add( const std::string &name, const zone_type_id &type,
                              const faction_id &fac,
                              const bool invert, const bool enabled, const tripoint_abs_ms &start,
                              const tripoint_abs_ms &end, const shared_ptr_fast<zone_options> &options,
                              bool silent, map *pmap, bool allow_vehicle_binding )
{
    map *const here = pmap == nullptr ? ccb::internal::clzones_split::zone_map( *this ) : pmap;
    zone_data new_zone = zone_data( name, type, fac, invert, enabled, start, end, options );
    // only non personal zones can be vehicle zones
    if( allow_vehicle_binding ) {
        zone_data *bound_zone = nullptr;
        const vehicle_bind_outcome outcome = try_bind_vehicle_zone(
                *this, here, fac, type, start, end, silent, new_zone, pmap, bound_zone );
        if( outcome == vehicle_bind_outcome::cancelled || outcome == vehicle_bind_outcome::bound ) {
            return bound_zone;
        }
    }

    //Create a regular zone
    zones.push_back( new_zone );

    cache_data();
    return &zones.back();
}

zone_data *zone_manager::add( const std::string &name, const zone_type_id &type,
                              const faction_id &fac,
                              const bool invert, const bool enabled, const tripoint_rel_ms &start,
                              const tripoint_rel_ms &end, const shared_ptr_fast<zone_options> &options, character_id owner )
{
    zone_data new_zone = zone_data( name, type, fac, invert, enabled, start, end, options );

    new_zone.personal_owner = owner.is_valid() ? owner : ( world() != nullptr ? world()->u().getID() :
                              character_id() );

    //Create a regular zone
    zones.push_back( new_zone );
    num_personal_zones++;
    cache_data();
    return &zones.back();
}

bool zone_manager::remove( zone_data &zone, map *pmap )
{
    for( auto it = zones.begin(); it != zones.end(); ++it ) {
        if( &zone == &*it ) {
            if( zone.get_is_displayed() ) {
                zone.toggle_display( *this );
            }
            // if removing a personal zone reduce the number of counted personal zones
            if( it->get_is_personal() ) {
                num_personal_zones--;
            }
            zones.erase( it );
            cache_data();
            return true;
        }
    }

    map *const here = pmap == nullptr ? ccb::internal::clzones_split::zone_map( *this ) : pmap;
    if( here == nullptr ) {
        return false;
    }
    const std::optional<vehicle_zone_locator> maybe_locator = make_vehicle_zone_locator( zone, here );
    if( !maybe_locator ) {
        return false;
    }
    const vehicle_zone_locator &locator = *maybe_locator;
    zone_data *current_zone = find_vehicle_zone( locator );
    if( current_zone == nullptr ) {
        return false;
    }

    zone_data old_zone = zone_data( *current_zone );
    std::optional<std::size_t> changed_index;
    //If the zone was previously edited this session
    //Move original data out of changed
    for( std::size_t i = 0; i < changed_vzones.size(); ++i ) {
        if( changed_vzones[i].locator == locator ) {
            old_zone = zone_data( changed_vzones[i].original );
            changed_index = i;
            break;
        }
    }
    bool added = false;
    std::optional<std::size_t> added_index;
    //If the zone was added this session
    //remove from added, and don't add to removed
    for( std::size_t i = 0; i < added_vzones.size(); ++i ) {
        if( added_vzones[i] == locator ) {
            added = true;
            added_index = i;
            break;
        }
    }

    if( here == nullptr || !ccb::domains::maps::deregister_vehicle_zone( *here, *current_zone ) ) {
        debugmsg( "Tried to remove a zone from an unloaded vehicle" );
        return false;
    }
    if( changed_index ) {
        changed_vzones.erase( changed_vzones.begin() + *changed_index );
    }
    if( added_index ) {
        added_vzones.erase( added_vzones.begin() + *added_index );
    }
    if( !added ) {
        removed_vzones.push_back( old_zone );
    }
    cache_vzones( pmap );
    return true;
}

void zone_manager::swap( zone_data &a, zone_data &b )
{
    if( a.get_is_vehicle() || b.get_is_vehicle() ) {
        //Current swap mechanic will change which vehicle the zone is on
        // TODO: track and update vehicle zone priorities?
        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "You cannot change the order of vehicle loot zones." ) );
        return;
    }
    std::swap( a, b );
    invalidate_zone_queries();
}

namespace
{
void _rotate_zone( zone_manager &mgr, map &target_map, zone_data &zone, int turns )
{
    const point dim( SEEX * 2, SEEY * 2 );
    const tripoint_bub_ms a_start( 0, 0, target_map.get_abs_sub().z() );
    const tripoint_bub_ms a_end( SEEX * 2 - 1, SEEY * 2 - 1, a_start.z() );
    const tripoint_bub_ms z_start = target_map.get_bub( zone.get_start_point() );
    const tripoint_bub_ms z_end = target_map.get_bub( zone.get_end_point() );
    const inclusive_cuboid<tripoint_bub_ms> boundary( a_start, a_end );
    if( boundary.contains( z_start ) && boundary.contains( z_end ) ) {
        // don't rotate centered squares
        if( z_start.x() == z_start.y() && z_end.x() == z_end.y() &&
            z_start.x() + z_end.x() == a_end.x() ) {
            return;
        }
        point_bub_ms z_l_start = z_start.xy().rotate( turns, dim );
        point_bub_ms z_l_end = z_end.xy().rotate( turns, dim );
        tripoint_abs_ms first =
            target_map.get_abs( tripoint_bub_ms( std::min( z_l_start.x(), z_l_end.x() ),
                                std::min( z_l_start.y(), z_l_end.y() ),
                                z_start.z() ) );
        tripoint_abs_ms second =
            target_map.get_abs( tripoint_bub_ms( std::max( z_l_start.x(), z_l_end.x() ),
                                std::max( z_l_start.y(), z_l_end.y() ),
                                z_end.z() ) );
        zone.set_position( mgr, std::make_pair( first, second ), false, true, false, true );
    }
}

} // namespace

void zone_manager::rotate_zones( map &target_map, const int turns )
{
    if( turns == 0 ) {
        return;
    }

    for( zone_data &zone : zones ) {
        if( !zone.get_is_personal() && target_map.inbounds_z( zone.get_center_point().z() ) ) {
            _rotate_zone( *this, target_map, zone, turns );
        }
    }

    for( int z_level = target_map.supports_zlevels() ? target_map.min_z() :
                       target_map.get_abs_sub().z();
         z_level <= ( target_map.supports_zlevels() ? target_map.max_z() : target_map.get_abs_sub().z() );
         z_level++ ) {
        for( zone_data *zone : ccb::domains::maps::get_vehicle_zones( target_map,  z_level ) ) {
            _rotate_zone( *this, target_map, *zone, turns );
        }
    }
}

std::vector<zone_manager::ref_zone_data> zone_manager::get_zones( const faction_id &fac )
{
    auto zones = std::vector<ref_zone_data>();

    for( zone_data &zone : this->zones ) {
        if( zone.get_faction() == fac ) {
            zones.emplace_back( zone );
        }
    }

    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( zone_data *zone : vzones ) {
            if( zone->get_faction() == fac ) {
                zones.emplace_back( *zone );
            }
        }
    }

    return zones;
}

std::vector<zone_manager::ref_const_zone_data> zone_manager::get_zones(
    const faction_id &fac ) const
{
    auto zones = std::vector<ref_const_zone_data>();

    for( const zone_data &zone : this->zones ) {
        if( zone.get_faction() == fac ) {
            zones.emplace_back( zone );
        }
    }

    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( zone_data *zone : vzones ) {
            if( zone->get_faction() == fac ) {
                zones.emplace_back( *zone );
            }
        }
    }

    return zones;
}

bool zone_manager::has_personal_zones() const
{
    // if there are more than 0 personal zones
    return num_personal_zones > 0;
}

bool zone_manager::has_nonpersonal( const zone_type_id &type,
                                    const tripoint_abs_ms &where,
                                    const faction_id &fac ) const
{
    for( const zone_data &z : zones ) {
        if( !z.get_is_personal() && z.get_enabled() && z.get_type() == type &&
            z.get_faction() == fac && z.has_inside( where ) ) {
            return true;
        }
    }

    // Vehicle zones are never personal, but they must still count as non-personal
    // destinations/sources when NPCs are filtering out personal zones.
    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        for( zone_data *z : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
            if( z->get_enabled() && z->get_type() == type && z->get_faction() == fac &&
                z->has_inside( where ) ) {
                return true;
            }
        }
    }

    return false;
}

bool zone_manager::zone_edited( zone_data &zone )
{
    if( zone.editing_draft ) {
        return true;
    }
    invalidate_zone_queries();
    if( !zone.get_is_vehicle() ) {
        return true;
    }

    map *const here = ccb::internal::clzones_split::zone_map( *this );
    const std::optional<vehicle_zone_locator> maybe_locator =
        here != nullptr ? make_vehicle_zone_locator( zone, here ) : std::nullopt;
    if( !maybe_locator || find_vehicle_zone( *maybe_locator ) == nullptr ) {
        debugmsg( "Could not snapshot vehicle zone before editing" );
        return false;
    }
    const vehicle_zone_locator &locator = *maybe_locator;

    //Check if this zone has already been stored
    for( const changed_vehicle_zone &changed_vzone : changed_vzones ) {
        if( changed_vzone.locator == locator ) {
            return true;
        }
    }

    //Add it to the list of changed zones
    changed_vzones.push_back( { locator, zone_data( zone ) } );
    return true;
}

void zone_manager::revert_vzones()
{
    if( map *const here = ccb::internal::clzones_split::zone_map( *this ) ) {
        for( zone_data zone : removed_vzones ) {
            //Code is copied from add() to avoid yn query
            const tripoint_bub_ms pos = here->get_bub( zone.get_start_point() );
            if( const std::optional<vpart_reference> vp = here->veh_at( pos ).cargo() ) {
                zone.set_is_vehicle( true );
                zone.set_vehicle_owner( vp->vehicle() );
                vp->vehicle().loot_zones.emplace( vp->mount_pos3(), zone );
                ccb::domains::maps::register_vehicle_zone( *here, &vp->vehicle() );
                cache_vzones();
            }
        }
    }
    for( const changed_vehicle_zone &changed_vzone : changed_vzones ) {
        zone_data *zone = find_vehicle_zone( changed_vzone.locator );
        if( zone == nullptr ) {
            continue;
        }
        *zone = changed_vzone.original;
        if( vehicle *owner = changed_vzone.locator.owner.get() ) {
            owner->zones_dirty = true;
        }
    }
    for( const vehicle_zone_locator &locator : added_vzones ) {
        erase_vehicle_zone( locator );
    }
    cache_vzones();
}

bool zone_manager::same_lifetime_identity( const std::weak_ptr<const void> &lhs,
        const std::weak_ptr<const void> &rhs )
{
    return !lhs.expired() && !rhs.expired() &&
           !lhs.owner_before( rhs ) && !rhs.owner_before( lhs );
}

std::optional<zone_manager::vehicle_zone_locator> zone_manager::make_vehicle_zone_locator(
    zone_data &zone, map *pmap )
{
    if( !zone.get_is_vehicle() ) {
        return std::nullopt;
    }

    const std::weak_ptr<const void> identity = zone.get_lifetime_identity();
    if( identity.expired() ) {
        return std::nullopt;
    }

    safe_reference<vehicle> owner_reference = zone.get_vehicle_owner();
    if( vehicle *owner = owner_reference.get() ) {
        return vehicle_zone_locator{ owner->get_safe_reference(), identity };
    }

    if( pmap == nullptr ) {
        return std::nullopt;
    }

    for( const wrapped_vehicle &wrapped : pmap->get_vehicles() ) {
        vehicle *owner = wrapped.v;
        if( owner == nullptr ) {
            continue;
        }
        for( auto &entry : owner->loot_zones ) {
            if( &entry.second == &zone ) {
                zone.set_vehicle_owner( *owner );
                return vehicle_zone_locator{ owner->get_safe_reference(), identity };
            }
        }
    }

    return std::nullopt;
}

bool zone_manager::rebind_vehicle_zone_locators( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return false;
    }

    bool rebound = false;
    for( vehicle_zone_locator &existing : added_vzones ) {
        if( same_lifetime_identity( existing.identity, locator.identity ) ) {
            existing.owner = locator.owner;
            rebound = true;
        }
    }
    for( changed_vehicle_zone &existing : changed_vzones ) {
        if( same_lifetime_identity( existing.locator.identity, locator.identity ) ) {
            existing.locator.owner = locator.owner;
            existing.original.set_vehicle_owner( *owner );
            rebound = true;
        }
    }
    return rebound;
}

zone_data *zone_manager::find_vehicle_zone( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return nullptr;
    }

    for( auto &entry : owner->loot_zones ) {
        const std::weak_ptr<const void> entry_identity = entry.second.get_lifetime_identity();
        if( same_lifetime_identity( locator.identity, entry_identity ) ) {
            return &entry.second;
        }
    }

    return nullptr;
}

bool zone_manager::erase_vehicle_zone( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return false;
    }

    for( auto it = owner->loot_zones.begin(); it != owner->loot_zones.end(); ++it ) {
        const std::weak_ptr<const void> entry_identity = it->second.get_lifetime_identity();
        if( same_lifetime_identity( locator.identity, entry_identity ) ) {
            owner->loot_zones.erase( it );
            return true;
        }
    }

    return false;
}

void mapgen_place_zone( tripoint_abs_ms const &start, tripoint_abs_ms const &end,
                        zone_type_id const &type,
                        faction_id const &fac, std::string const &name, std::string const &filter,
                        map *pmap )
{
    zone_manager *const mgr = ( pmap != nullptr &&
                                pmap->world() != nullptr ) ? pmap->world()->zones() : nullptr;
    if( mgr == nullptr ) {
        return;
    }
    auto options = zone_options::create( type );
    tripoint_abs_ms const s_ = std::min( start, end );
    tripoint_abs_ms const e_ = std::max( start, end );
    if( type == zone_type_LOOT_CUSTOM || type == zone_type_LOOT_ITEM_GROUP ) {
        if( options->options_kind() == zone_options_kind::loot ) {
            options->set_mark_value( filter );
        }
    }
    mgr->add( name, type, fac, false, true, s_, e_, options, true, pmap );
}
