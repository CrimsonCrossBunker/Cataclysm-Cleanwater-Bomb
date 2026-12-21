#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

using namespace ccb::internal::vehicle_split;

static const fault_id fault_broken_window( "fault_broken_window" );

std::vector<int> vehicle::parts_at_relative( const tripoint_rel_ms &dp, const bool use_cache,
        bool include_fake ) const
{
    std::vector<int> res;
    if( !use_cache ) {
        if( include_fake ) {
            for( const vpart_reference &vp : get_all_parts_with_fakes() ) {
                if( vp.mount_pos3() == dp && !vp.part().removed ) {
                    res.push_back( static_cast<int>( vp.part_index() ) );
                }
            }
        } else {
            for( const vpart_reference &vp : get_all_parts() ) {
                if( vp.mount_pos3() == dp && !vp.part().removed ) {
                    res.push_back( static_cast<int>( vp.part_index() ) );
                }
            }
        }
    } else {
        const auto &iter = relative_parts.find( dp.xy() );
        if( iter != relative_parts.end() ) {
            res.reserve( iter->second.size() );
            for( const int vp : iter->second ) {
                if( parts[vp].mount_level == dp.z() &&
                    ( include_fake || !parts[vp].is_fake ) ) {
                    res.push_back( vp );
                }
            }
        }
    }
    return res;
}

int vehicle::part_with_feature( int part, vpart_bitflags flag, bool unbroken,
                                bool include_fake ) const
{
    if( part < 0 ) {
        return -1;
    }

    const vehicle_part &vp = this->part( part );
    if( vp.info().has_flag( flag ) && !( unbroken && vp.is_broken() ) ) {
        return part;
    }
    return part_with_feature( vp.mount_pos3(), flag, unbroken, include_fake );
}

int vehicle::part_with_feature( const tripoint_rel_ms &pt, vpart_bitflags f, bool unbroken,
                                bool include_fake ) const
{
    const auto iter = relative_parts.find( pt.xy() );
    if( iter == relative_parts.end() ) {
        return -1;
    }
    for( const int p : iter->second ) {
        const vehicle_part &vp_here = parts[p];
        if( vp_here.mount_level != pt.z() || ( !include_fake && vp_here.is_fake ) ) {
            continue;
        }
        if( vp_here.info().has_flag( f ) && !( unbroken && vp_here.is_broken() ) ) {
            return p;
        }
    }
    return -1;
}

int vehicle::part_with_feature( const tripoint_rel_ms &pt, const std::string &flag, bool unbroken,
                                bool include_fake ) const
{
    const auto check_part = [&]( const vpart_reference & vpr ) -> int {
        const vehicle_part &vp_here = vpr.part();
        if( vpr.mount_pos3() == pt && !vp_here.removed &&
            vp_here.info().has_flag( flag ) && !( unbroken && vp_here.is_broken() ) )
        {
            return static_cast<int>( vpr.part_index() );
        }
        return -1;
    };
    if( include_fake ) {
        for( const vpart_reference &vpr : get_all_parts_with_fakes() ) {
            const int found = check_part( vpr );
            if( found >= 0 ) {
                return found;
            }
        }
    } else {
        for( const vpart_reference &vpr : get_all_parts() ) {
            const int found = check_part( vpr );
            if( found >= 0 ) {
                return found;
            }
        }
    }
    return -1;
}

int vehicle::avail_part_with_feature( int part, vpart_bitflags flag ) const
{
    const int part_a = part_with_feature( part, flag, true );
    if( ( part_a >= 0 ) && this->part( part_a ).is_available() ) {
        return part_a;
    }
    return -1;
}

int vehicle::avail_part_with_feature( const tripoint_rel_ms &pt, const std::string &flag ) const
{
    const int part_a = part_with_feature( pt, flag, true );
    if( ( part_a >= 0 ) && this->part( part_a ).is_available() ) {
        return part_a;
    }
    return -1;
}

bool vehicle::has_part( const std::string &flag, bool enabled ) const
{
    for( const vpart_reference &vpr : get_all_parts() ) {
        if( !vpr.part().removed && ( !enabled || vpr.part().enabled ) && !vpr.part().is_broken() &&
            vpr.part().info().has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

tiny_bitset vehicle::has_parts( const std::vector<std::string> &flags, bool enabled ) const
{
    tiny_bitset ret = tiny_bitset( flags.size() );
    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &part = vpr.part();
        if( !part.removed && ( !enabled || part.enabled ) && !part.is_broken() ) {
            // Check whether the part has any of the flags we are looking for
            for( size_t i = 0; i < flags.size(); i++ ) {
                const std::string &flag = flags[i];
                if( part.info().has_flag( flag ) ) {
                    ret.set( i );
                }
            }
            // Exit early if we have found parts matching each flag.
            if( ret.all() ) {
                return ret;
            }
        }
    }
    return ret;
}

bool vehicle::has_part( map *here, const tripoint_bub_ms &pos, const std::string &flag,
                        bool enabled ) const
{
    return vehicle::has_part( here->get_abs( pos ), flag, enabled );
}

bool vehicle::has_part( const tripoint_abs_ms &pos, const std::string &flag, bool enabled ) const
{
    const tripoint_rel_ms relative_pos = pos - pos_abs();

    for( const vpart_reference &vpr : get_all_parts() ) {
        if( vpr.part().precalc[0] != relative_pos ) {
            continue;
        }
        if( !vpr.part().removed && ( !enabled || vpr.part().enabled ) && !vpr.part().is_broken() &&
            vpr.part().info().has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

// NOLINTNEXTLINE(readability-make-member-function-const)
std::vector<vehicle_part *> vehicle::get_parts_at( map *here, const tripoint_bub_ms &pos,
        const std::string &flag,
        const part_status_flag condition )
{
    return vehicle::get_parts_at( here->get_abs( pos ), flag, condition );
}

// NOLINTNEXTLINE(readability-make-member-function-const)
std::vector<vehicle_part *> vehicle::get_parts_at( const tripoint_abs_ms &pos,
        const std::string &flag,
        const part_status_flag condition )
{
    // TODO: provide access to fake parts via argument ?
    const tripoint_rel_ms relative_pos = pos - pos_abs();
    std::vector<vehicle_part *> res;
    for( const vpart_reference &vpr : get_all_parts() ) {
        if( vpr.part().precalc[0] != relative_pos ) {
            continue;
        }
        if( !vpr.part().removed &&
            ( flag.empty() || vpr.part().info().has_flag( flag ) ) &&
            ( !( condition & part_status_flag::enabled ) || vpr.part().enabled ) &&
            ( !( condition & part_status_flag::working ) || !vpr.part().is_broken() ) ) {
            res.push_back( &vpr.part() );
        }
    }
    return res;
}

int ccb::domains::vehicles::interaction::next_part_to_close( const vehicle &veh_self, int p,
        bool outside, bool include_hood )
{
    const std::vector<int> parts_here = veh_self.is_subtile()
                                        ? veh_self.parts_at_world_tile( veh_self.parts[p].precalc[0] )
                                        : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true );

    // We want reverse, since we close the innermost thing first (door), and then the outermost thing (curtains)
    for( std::vector<int>::const_reverse_iterator part_it = parts_here.rbegin();
         part_it != parts_here.rend();
         ++part_it ) {
        const vehicle_part &vp = veh_self.part( *part_it );
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
            ( include_hood || !vpi.has_flag( "ENGINE_HOOD" ) ) &&
            vp.is_available() && vp.open == 1 &&
            ( !outside || !vpi.has_flag( "OPENCLOSE_INSIDE" ) ) ) {
            return *part_it;
        }
    }
    return -1;
}

int ccb::domains::vehicles::interaction::next_part_to_open( const vehicle &veh_self, int p,
        bool outside, bool include_hood )
{
    const std::vector<int> parts_here = veh_self.is_subtile()
                                        ? veh_self.parts_at_world_tile( veh_self.parts[p].precalc[0] )
                                        : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true );
    // We want forwards, since we open the outermost thing first (curtains), and then the innermost thing (door)
    for( const int elem : parts_here ) {
        const vehicle_part &vp = veh_self.part( elem );
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
            ( include_hood || !vpi.has_flag( "ENGINE_HOOD" ) ) &&
            vp.is_available() && vp.open == 0 &&
            !( vp.locked && ccb::domains::vehicles::interaction::part_has_lock( veh_self, elem ) ) &&
            ( !outside || !vpi.has_flag( "OPENCLOSE_INSIDE" ) ) ) {
            return elem;
        }
    }
    return -1;
}

bool ccb::domains::vehicles::interaction::part_has_lock( const vehicle &veh_self, int p )
{
    if( p < 0 || p >= veh_self.part_count() ) {
        return false;
    }
    if( veh_self.part_has_electronic_lock( p ) ) {
        return true;
    }
    const std::vector<int> parts_here = veh_self.is_subtile()
                                        ? veh_self.parts_at_world_tile( veh_self.parts[p].precalc[0] )
                                        : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = veh_self.parts[elem];
        if( ( vp.info().has_flag( "DOOR_LOCKING" ) || vp.info().has_flag( "DOOR_ELOCKING" ) ) &&
            vp.is_available() ) {
            return true;
        }
    }
    return false;
}

int ccb::domains::vehicles::interaction::next_part_to_lock( const vehicle &veh_self, int p,
        bool outside )
{
    if( !ccb::domains::vehicles::interaction::part_has_lock( veh_self, p ) ) {
        return -1;
    }
    const std::vector<int> parts_here = veh_self.is_subtile()
                                        ? veh_self.parts_at_world_tile( veh_self.parts[p].precalc[0] )
                                        : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true );
    // We want reverse, since we lock the innermost thing first (door), and then the outermost thing
    for( std::vector<int>::const_reverse_iterator part_it = parts_here.rbegin();
         part_it != parts_here.rend();
         ++part_it ) {
        const vehicle_part &vp = veh_self.part( *part_it );
        if( vp.info().has_flag( "LOCKABLE_DOOR" ) && vp.is_available() &&
            vp.open == 0 && !vp.locked && !outside ) {
            return *part_it;
        }
    }
    return -1;
}

int ccb::domains::vehicles::interaction::next_part_to_unlock( const vehicle &veh_self, int p,
        bool outside )
{
    cata_assert( p >= 0 );
    cata_assert( p < veh_self.part_count() );
    if( !ccb::domains::vehicles::interaction::part_has_lock( veh_self, p ) ) {
        return -1;
    }
    const std::vector<int> parts_here = veh_self.is_subtile()
                                        ? veh_self.parts_at_world_tile( veh_self.parts[p].precalc[0] )
                                        : veh_self.parts_at_relative( veh_self.parts[p].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = veh_self.part( elem );
        if( !vp.info().has_flag( "LOCKABLE_DOOR" ) || !vp.is_available() || !vp.locked ) {
            continue;
        }
        // Electronic locks require a paired car key fob or an electrohack.
        if( veh_self.part_has_electronic_lock( elem ) ) {
            continue;
        }
        if( !outside || veh_self.has_broken_window_for_part( elem ) ) {
            return elem;
        }
    }
    return -1;
}

vehicle_part_with_feature_range<std::string> vehicle::get_avail_parts( std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ),
            static_cast<part_status_flag>( part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_avail_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            static_cast<part_status_flag>( part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<std::string> vehicle::get_parts_including_carried(
    std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ), part_status_flag::working );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_parts_including_carried(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            part_status_flag::working );
}

vehicle_part_with_feature_range<std::string> vehicle::get_any_parts( std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ), part_status_flag::any );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_any_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            part_status_flag::any );
}

vehicle_part_with_feature_range<std::string> vehicle::get_enabled_parts(
    std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ),
            static_cast<part_status_flag>( part_status_flag::enabled |
                                           part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_enabled_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            static_cast<part_status_flag>( part_status_flag::enabled |
                                           part_status_flag::working |
                                           part_status_flag::available ) );
}

/**
 * Returns all parts in the vehicle that exist in the given location slot. If
 * the empty string is passed in, returns all parts with no slot.
 * @param location The location slot to get parts for.
 * @return A list of indices to all parts with the specified location.
 */
std::vector<int> vehicle::all_parts_at_location( const vpart_location_id &location ) const
{
    std::vector<int> parts_found;
    vehicle_part_range all_parts = get_all_parts();
    for( const vpart_reference &vpr : all_parts ) {
        if( vpr.info().location == location && !parts[vpr.part_index()].removed ) {
            parts_found.push_back( vpr.part_index() );
        }
    }
    return parts_found;
}

// another NPC probably removed a part in the time it took to walk here and start the activity.
// as the part index was first "chosen" before the NPC started traveling here.
// therefore the part index is now invalid shifted by one or two ( depending on how many other NPCs working on this vehicle )
// so loop over the part indexes in reverse order to get the next one down that matches the part type we wanted to remove
int ccb::domains::vehicles::topology::get_next_shifted_index( const vehicle &veh_self,
        int original_index, Character &you )
{
    int ret_index = original_index;
    bool found_shifted_index = false;
    for( const vpart_reference &vpr : veh_self.get_all_parts() ) {
        if( you.get_value( "veh_index_type" ).str() == vpr.info().name() ) {
            ret_index = vpr.part_index();
            found_shifted_index = true;
            break;
        }
    }
    if( !found_shifted_index ) {
        // we are probably down to a few parts left, and things get messy here, so an alternative index maybe can't be found
        // if loads of npcs are all removing parts at the same time.
        // if that's the case, just bail out and give up, somebody else is probably doing the job right now anyway.
        return -1;
    } else {
        return ret_index;
    }
}

/**
 * Returns all parts in the vehicle that have the specified flag in their vpinfo and
 * are on the same X-axis or Y-axis as the input part and are contiguous with each other.
 * @param part The part to find adjacent parts to
 * @param flag The flag to match
 * @return A list of lists of indices of all parts sharing the flag and contiguous with the part
 * on the X or Y axis. Returns 0, 1, or 2 lists of indices.
 */
static std::vector<int> find_subtile_hood_cluster( const vehicle &veh_self, int part,
        const vehicle_part_with_feature_range<std::string> &possible_parts )
{
    const vehicle_part &vp = veh_self.parts[part];
    std::vector<int> panels = { part };
    for( size_t next = 0; next < panels.size(); ++next ) {
        const vehicle_part &panel = veh_self.parts[panels[next]];
        for( const vpart_reference &candidate : possible_parts ) {
            const int index = static_cast<int>( candidate.part_index() );
            const vehicle_part &other = candidate.part();
            if( other.is_fake || other.mount_level != vp.mount_level ||
                other.mount.x() != vp.mount.x() || !other.info().has_flag( "ENGINE_HOOD" ) ||
                std::find( panels.begin(), panels.end(), index ) != panels.end() ) {
                continue;
            }
            // Quarterpanels on six-unit mounting rows leave a one-unit seam.
            if( 2 * std::abs( panel.mount.y() - other.mount.y() ) <=
                veh_self.effective_sub_size( panel ).y + veh_self.effective_sub_size( other ).y + 2 ) {
                panels.push_back( index );
            }
        }
    }
    return panels;
}

std::vector<std::vector<int>> ccb::domains::vehicles::topology::find_lines_of_parts(
                               const vehicle &veh_self,
                               int part, const std::string &flag, bool only_healthy )
{
    const auto possible_parts = only_healthy ? veh_self.get_avail_parts( flag ) :
                                veh_self.get_any_parts( flag );
    std::vector<std::vector<int>> ret_parts;
    if( empty( possible_parts ) ) {
        return ret_parts;
    }

    std::vector<int> x_parts;
    std::vector<int> y_parts;

    // start from the real part, otherwise it fails in certain orientations
    part = veh_self.get_non_fake_part( part );

    const vehicle_part &vp = veh_self.parts[part];
    const vpart_id &part_id = vp.info().id;
    const point_rel_ms target = vp.mount;
    if( veh_self.is_subtile() && vp.info().has_flag( "ENGINE_HOOD" ) ) {
        return { find_subtile_hood_cluster( veh_self, part, possible_parts ) };
    }
    // create vectors of parts on the same X or Y axis
    for( const vpart_reference &vpr : possible_parts ) {
        const vehicle_part &vp_other = vpr.part();
        const vpart_info &vpi_other = vp_other.info();
        if( vp_other.mount_level != vp.mount_level || ( vp_other.is_broken() && only_healthy ) ||
            !vpi_other.has_flag( "MULTISQUARE" ) ||
            vpi_other.id != part_id )  {
            continue;
        }
        if( vp_other.mount.x() == target.x() ) {
            x_parts.push_back( vpr.part_index() );
        }
        if( vp_other.mount.y() == target.y() ) {
            y_parts.push_back( vpr.part_index() );
        }
    }

    if( x_parts.size() > 1 ) {
        std::vector<int> x_ret;
        // sort by Y-axis, since they're all on the same X-axis
        const auto x_sorter = [&]( const int lhs, const int rhs ) {
            return veh_self.parts[lhs].mount.y() > veh_self.parts[rhs].mount.y();
        };
        std::sort( x_parts.begin(), x_parts.end(), x_sorter );
        int first_part = 0;
        int prev_y = veh_self.parts[ x_parts[ 0 ] ].mount.y();
        int i;
        bool found_part = x_parts[ 0 ] == part;
        for( i = 1; static_cast<size_t>( i ) < x_parts.size(); i++ ) {
            // if the Y difference is > 1, there's a break in the run
            if( std::abs( veh_self.parts[ x_parts[ i ] ].mount.y() - prev_y )  > 1 ) {
                // if we found the part, this is the run we wanted
                if( found_part ) {
                    break;
                }
                first_part = i;
            }
            found_part |= x_parts[ i ] == part;
            prev_y = veh_self.parts[ x_parts[ i ] ].mount.y();
        }
        for( size_t j = first_part; j < static_cast<size_t>( i ); j++ ) {
            x_ret.push_back( x_parts[ j ] );
        }
        ret_parts.push_back( x_ret );
    }
    if( y_parts.size() > 1 ) {
        std::vector<int> y_ret;
        const auto y_sorter = [&]( const int lhs, const int rhs ) {
            return veh_self.parts[lhs].mount.x() > veh_self.parts[rhs].mount.x();
        };
        std::sort( y_parts.begin(), y_parts.end(), y_sorter );
        int first_part = 0;
        int prev_x = veh_self.parts[ y_parts[ 0 ] ].mount.x();
        int i;
        bool found_part = y_parts[ 0 ] == part;
        for( i = 1; static_cast<size_t>( i ) < y_parts.size(); i++ ) {
            if( std::abs( veh_self.parts[ y_parts[ i ] ].mount.x() - prev_x )  > 1 ) {
                if( found_part ) {
                    break;
                }
                first_part = i;
            }
            found_part |= y_parts[ i ] == part;
            prev_x = veh_self.parts[ y_parts[ i ] ].mount.x();
        }
        for( size_t j = first_part; j < static_cast<size_t>( i ); j++ ) {
            y_ret.push_back( y_parts[ j ] );
        }
        ret_parts.push_back( y_ret );
    }
    if( y_parts.size() == 1 && x_parts.size() == 1 ) {
        ret_parts.push_back( x_parts );
    }
    return ret_parts;
}

int vehicle::part_at( const point_rel_ms &dp ) const
{
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.part().precalc[0].xy() == dp && !vp.part().removed ) {
            return static_cast<int>( vp.part_index() );
        }
    }
    return -1;
}

int vehicle::index_of_part( const vehicle_part *part, bool include_removed ) const
{
    if( !part || ( !include_removed && part->removed ) ) {
        return -1;
    }
    for( size_t i = 0; i < parts.size(); i++ ) {
        if( &parts[i] == part ) {
            return static_cast<int>( i );
        }
    }
    return -1;
}

/**
 * Returns which part (as an index into the parts list) is the one that will be
 * displayed for the given square. Returns -1 if there are no parts in that
 * square.
 * @param dp The local coordinate.
 * @param below_roof Include parts below roof.
 * @param roof Include roof parts.
 * @return The index of the part that will be displayed.
 */
int vehicle::part_displayed_at( const tripoint_rel_ms &dp, bool include_fake, bool below_roof,
                                bool roof ) const
{
    std::vector<int> parts_in_square = parts_at_relative( dp, true, include_fake );

    if( parts_in_square.empty() ) {
        return -1;
    }

    bool in_vehicle = !roof;

    if( roof ) {
        in_vehicle = world() != nullptr && world()->primary_character() != nullptr &&
                     is_passenger( *world()->primary_character() );
    }

    int hide_z_at_or_above = in_vehicle ? vpart_location_on_roof->z_order : INT_MAX;

    int top_part = -1;
    int top_z_order = ( below_roof ? 0 : vpart_location_on_roof->z_order ) - 1;
    for( size_t index = 0; index < parts_in_square.size(); index++ ) {
        int test_index = parts_in_square[index];
        const vehicle_part &vp = parts.at( test_index );
        if( !vp.is_real_or_active_fake() || part_hidden_by_hood( test_index ) ) {
            continue;
        }
        int test_z_order = vp.info().location->z_order;
        if( ( top_z_order < test_z_order ) && ( test_z_order < hide_z_at_or_above ) ) {
            top_part = index;
            top_z_order = test_z_order;
        }
    }
    if( top_part < 0 ) {
        return top_part;
    }

    return parts_in_square[top_part];
}

int vehicle::roof_at_part( const int part ) const
{
    for( const int p : parts_at_relative( parts[part].mount_pos3(), true ) ) {
        const vehicle_part &vp = parts[p];
        if( vp.info().location == vpart_location_on_roof || vp.info().has_flag( VPFLAG_ROOF ) ) {
            return p;
        }
    }
    return -1;
}

vehicle_part &vehicle::part( int part_num )
{
    return parts[part_num];
}

const vehicle_part &vehicle::part( int part_num ) const
{
    return parts[part_num];
}

int vehicle::get_non_fake_part( const int part_num ) const
{
    if( part_num < 0 || part_num >= part_count() ) {
        debugmsg( "get_non_fake_part(%d) returning -1 on '%s', which has %d parts.",
                  part_num, disp_name(), parts.size() );
        return -1;
    }
    const vehicle_part &vp = parts[part_num];
    return vp.is_fake ? vp.fake_part_to : part_num;
}

vehicle_part_range vehicle::get_all_parts() const
{
    return vehicle_part_range( const_cast < vehicle & >( *this ) );
}

int vehicle::part_count() const
{
    return static_cast < int >( parts.size() );
}

int vehicle::part_count_real() const
{
    return std::count_if( parts.begin(), parts.end(),
    []( const vehicle_part & vp ) {
        return !vp.is_fake;
    } );
}

int vehicle::part_count_real_cached() const
{
    return static_cast < int >( parts.size() - fake_parts.size() );
}

std::vector < std::reference_wrapper < const vehicle_part>> vehicle::real_parts() const
{
    std::vector < std::reference_wrapper < const vehicle_part>> ret;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        ret.emplace_back( std::ref( vp ) );
    }
    return ret;
}

vehicle_part_with_fakes_range vehicle::get_all_parts_with_fakes( bool with_inactive ) const
{
    return vehicle_part_with_fakes_range( const_cast < vehicle & >( *this ), with_inactive );
}

template < >
bool vehicle_part_with_feature_range < std::string >::matches( const size_t part ) const
{
    const vehicle_part &vp = this->vehicle().part( part );
    return !vp.removed && !vp.is_fake && vp.info().has_flag( feature_ ) &&
           ( !( part_status_flag::working & required_ ) || !vp.is_broken() ) &&
           ( !( part_status_flag::available & required_ ) || vp.is_available() ) &&
           ( !( part_status_flag::enabled & required_ ) || vp.enabled );
}

template < >
bool vehicle_part_with_feature_range < vpart_bitflags >::matches( const size_t part ) const
{
    const vehicle_part &vp = this->vehicle().part( part );
    return !vp.removed && !vp.is_fake && vp.info().has_flag( feature_ ) &&
           ( !( part_status_flag::working & required_ ) || !vp.is_broken() ) &&
           ( !( part_status_flag::available & required_ ) || vp.is_available() ) &&
           ( !( part_status_flag::enabled & required_ ) || vp.enabled );
}

bool vehicle_part_range::matches( const size_t part ) const
{
    return !this->vehicle().part( part ).is_fake;
}

bool vehicle_part_with_fakes_range::matches( const size_t part ) const
{
    return this->with_inactive_fakes_ ||
           ( static_cast < int >( part ) < this->vehicle().part_count() &&
             this->vehicle().part( part ).is_real_or_active_fake() );
}
