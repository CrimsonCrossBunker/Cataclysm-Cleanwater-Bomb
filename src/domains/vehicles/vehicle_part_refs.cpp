#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/character/character_action_guard.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_tool_source.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/systems/calendar.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"


item_location vehicle::part_base( int p )
{
    return item_location( vehicle_cursor( *this, p ), &parts[ p ].base );
}

item_group::ItemList vehicle_part::pieces_for_broken_part( const time_point &now ) const
{
    const item_group_id &group = info().breaks_into_group;
    // TODO: make it optional? Or use id of empty item group?
    if( group.is_empty() ) {
        return {};
    }

    return item_group::items_from( group, now );
}

namespace
{

const fault_id fault_broken_window( "fault_broken_window" );

template<typename Flag>
std::optional<vpart_reference> find_avail_world_part( const vpart_position &pos, const Flag &f )
{
    vehicle &veh = pos.vehicle();
    if( !veh.is_subtile() ) {
        return std::nullopt;
    }
    for( const int idx : veh.parts_at_world_tile( veh.part( pos.part_index() ).precalc[0] ) ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_fake || vp.is_broken() ) {
            continue;
        }
        if( vp.info().has_flag( f ) && vp.is_available() ) {
            return vpart_reference( veh, idx );
        }
    }
    return std::nullopt;
}

bool subtile_leaves_other_standing_part( const vehicle &veh, const std::vector<int> &candidates,
        const vehicle_part &wall_vp )
{
    const point wsz = veh.effective_sub_size( wall_vp );
    for( const int sidx : candidates ) {
        const vehicle_part &svp = veh.part( sidx );
        if( svp.removed || svp.is_fake || svp.is_broken() ||
            svp.mount_level != wall_vp.mount_level || svp.mount == wall_vp.mount ||
            !veh.can_stand_on_part( sidx ) ) {
            continue;
        }
        if( 2 * std::abs( svp.mount.x() - wall_vp.mount.x() ) > wsz.x ||
            2 * std::abs( svp.mount.y() - wall_vp.mount.y() ) > wsz.y ) {
            return true;
        }
    }
    return false;
}

bool subtile_has_climbable_window_at_mount( const vehicle &veh, const std::vector<int> &tile_parts,
        const point_rel_ms &mount, const int mount_level )
{
    for( const int widx : tile_parts ) {
        const vehicle_part &wvp = veh.part( widx );
        if( wvp.removed || wvp.mount != mount || wvp.mount_level != mount_level ) {
            continue;
        }
        const vpart_info &wvpi = wvp.info();
        const bool window_broken = wvp.is_broken() || wvp.has_fault( fault_broken_window );
        if( wvpi.has_flag( "CABIN_WINDOW" ) && ( wvp.open != 0 || window_broken ) ) {
            return true;
        }
        if( wvpi.has_flag( VPFLAG_WINDOW ) && !wvpi.has_flag( VPFLAG_CURTAIN ) && window_broken ) {
            return true;
        }
    }
    return false;
}

bool subtile_can_climb_through_window( const vehicle &veh, const tripoint_rel_ms &tile_rel )
{
    const std::vector<int> &tile_parts = veh.parts_at_world_tile( tile_rel );
    for( const int didx : tile_parts ) {
        const vehicle_part &dvp = veh.part( didx );
        if( dvp.removed || dvp.is_broken() || dvp.open != 0 ) {
            continue;
        }
        const vpart_info &dvpi = dvp.info();
        if( !dvpi.has_flag( VPFLAG_OPENABLE ) || dvpi.has_flag( "CABIN_WINDOW" ) ||
            dvpi.has_flag( "ENGINE_HOOD" ) || dvpi.has_flag( VPFLAG_CURTAIN ) ||
            ( !dvpi.has_flag( "DOOR" ) && !dvpi.has_flag( VPFLAG_BOARDABLE ) ) ) {
            continue;
        }
        if( subtile_has_climbable_window_at_mount( veh, tile_parts, dvp.mount, dvp.mount_level ) &&
            !ccb::domains::vehicles::subtile::has_unbroken_window_guard_for_part( veh, didx ) ) {
            return true;
        }
    }
    return false;
}

std::optional<vpart_reference> find_subtile_obstacle( vehicle &veh,
        const tripoint_rel_ms &tile_rel,
        const std::vector<int> &candidates, const bool has_boardable )
{
    const auto *cell = veh.find_world_tile_cell( tile_rel );
    const bool has_free_standing_space =
        has_boardable && ( cell == nullptr || ( cell->walkable_mask & ~cell->solid_mask ) != 0 );
    const auto has_open_door_at_mount = [&]( const tripoint_rel_ms & mount ) {
        for( const int other_idx : candidates ) {
            const vehicle_part &ovp = veh.part( other_idx );
            if( !ovp.removed && !ovp.is_broken() && ovp.mount_pos3() == mount &&
                ovp.info().has_flag( "DOOR" ) && ovp.open ) {
                return true;
            }
        }
        return false;
    };
    for( const int idx : candidates ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_broken() || !vp.info().has_flag( VPFLAG_OBSTACLE ) ) {
            continue;
        }
        if( vp.info().has_flag( VPFLAG_OPENABLE ) ) {
            if( !vp.info().has_flag( "ENGINE_HOOD" ) && vp.open ) {
                continue;
            }
            if( vp.info().has_flag( "CABIN_WINDOW" ) ) {
                if( has_open_door_at_mount( vp.mount_pos3() ) ) {
                    continue;
                }
                return vpart_reference( veh, idx );
            }
            return vpart_reference( veh, idx );
        }
        const point esz = veh.effective_sub_size( vp );
        const bool thin_edge = esz.x <= 2 || esz.y <= 2;
        if( has_boardable && ( thin_edge || vp.info().has_flag( VPFLAG_SHELL ) ) ) {
            continue;
        }
        if( has_free_standing_space && subtile_leaves_other_standing_part( veh, candidates, vp ) ) {
            continue;
        }
        return vpart_reference( veh, idx );
    }
    return std::nullopt;
}

} // namespace

std::optional<vpart_reference> vpart_position::obstacle_at_part() const
{
    ::vehicle &veh = this->vehicle();
    const tripoint_rel_ms tile_rel = veh.part( part_index() ).precalc[0];
    const std::vector<int> candidates = veh.is_subtile()
                                        ? veh.parts_at_world_tile( tile_rel )
                                        : veh.parts_at_relative( mount_pos3(), false );
    bool has_boardable = false;
    for( const int idx : candidates ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_broken() ) {
            continue;
        }
        if( vp.info().has_flag( VPFLAG_BOARDABLE ) || veh.can_stand_on_part( idx ) ) {
            has_boardable = true;
        }
        if( !vp.info().has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) || !vp.info().cargo_passable_size ) {
            continue;
        }
        const units::volume thr = *vp.info().cargo_passable_size;
        if( thr >= vp.info().size ) {
            continue;
        }
        const vpart_reference ref( veh, idx );
        if( ref.items().stored_volume() > thr ) {
            return ref;
        }
    }

    if( veh.is_subtile() ) {
        return find_subtile_obstacle( veh, tile_rel, candidates, has_boardable );
    }

    std::optional<vpart_reference> part = part_with_feature( VPFLAG_OBSTACLE, true, true );
    if( !part ) {
        return std::nullopt; // No obstacle here
    }

    if( part->has_feature( VPFLAG_OPENABLE ) && part->part().open ) {
        return std::nullopt; // Open door here
    }

    return part;
}

std::optional<vpart_reference> vpart_position::standing_part() const
{
    ::vehicle &veh = vehicle();
    if( !veh.is_subtile() ) {
        return part_with_feature( VPFLAG_BOARDABLE, true );
    }
    int frame = -1;
    for( const int idx : veh.parts_at_world_tile( veh.part( part_index() ).precalc[0] ) ) {
        if( !veh.can_stand_on_part( idx ) ) {
            continue;
        }
        if( veh.part( idx ).info().has_flag( VPFLAG_BOARDABLE ) ) {
            return vpart_reference( veh, idx );
        }
        if( frame < 0 ) {
            frame = idx;
        }
    }
    return frame >= 0 ? std::make_optional( vpart_reference( veh, frame ) ) : std::nullopt;
}

int vpart_position::get_movecost() const
{

    if( obstacle_at_part() ) {
        return 0;
    } else if( part_with_feature( VPFLAG_AISLE, true ) ) {
        return 2;
    } else {
        return 8;
    }
}

bool vpart_position::can_climb_through_window() const
{
    ::vehicle &veh = vehicle();
    if( veh.is_moving() || veh.vertical_velocity != 0 ) {
        return false;
    }
    if( veh.is_subtile() ) {
        return subtile_can_climb_through_window( veh, veh.part( part_index() ).precalc[0] );
    }
    const std::optional<vpart_reference> window = part_with_feature( "CABIN_WINDOW", false, true );
    const std::optional<vpart_reference> obstacle = obstacle_at_part();
    if( !window || !( window->part().open || window->part().is_broken() ) ||
        !obstacle || !obstacle->has_feature( VPFLAG_OPENABLE ) ) {
        return false;
    }
    return !ccb::domains::vehicles::subtile::has_unbroken_window_guard_for_part(
               veh, window->part_index() );
}

std::optional<vpart_reference> vpart_position::part_displayed() const
{
    const int part_id = vehicle().is_subtile()
                        ? vehicle().part_displayed_at_world_tile( vehicle().part( part_index() ).precalc[0], true )
                        : vehicle().part_displayed_at( mount_pos3(), true );
    if( part_id == -1 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), part_id );
}

std::optional<vpart_reference> vpart_position::part_with_tool( map &here,
        const itype_id &tool_type ) const
{
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int idx : candidates ) {
        const vpart_reference vp( vehicle(), idx );
        if( vp.part().is_broken() ) {
            continue;
        }
        const std::map<item, int> tools = ccb::domains::vehicles::interaction::prepare_tools( vehicle(),
                                          here, vp.part() );
        if( std::find_if( tools.begin(), tools.end(),
        [&tool_type]( const std::pair<const item, int> &pair ) {
        return pair.first.typeId() == tool_type;
        } ) != tools.end() ) {
            return vp;
        }
    }
    return std::optional<vpart_reference>();
}

std::optional<vpart_reference> vpart_position::part_with_unreserved_tool( map &here,
        const itype_id &tool_type ) const
{
    const craft_reservation_index *const idx = try_get_craft_reservations( here.world() );
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int idx_part : candidates ) {
        const vpart_reference vp( vehicle(), idx_part );
        if( vp.part().is_broken() ||
            ( idx != nullptr && idx->vehicle_part_reserved(
                  vp.part().get_base().uid().get_value() ) ) ) {
            continue;
        }
        const std::map<item, int> tools = ccb::domains::vehicles::interaction::prepare_tools( vehicle(),
                                          here, vp.part() );
        if( std::find_if( tools.begin(), tools.end(),
        [&tool_type]( const std::pair<const item, int> &pair ) {
        return pair.first.typeId() == tool_type;
        } ) != tools.end() ) {
            return vp;
        }
    }
    return std::optional<vpart_reference>();
}

std::vector<vpart_tool_source> vpart_position::get_tools_with_sources( map &here ) const
{
    std::vector<vpart_tool_source> res;
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int part_idx : candidates ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : ccb::domains::vehicles::interaction::prepare_tools(
                 this->vehicle(),  here, vp ) ) {
            res.push_back( { tool_item, hk, part_idx, vp.get_base().uid().get_value() } );
        }
    }
    return res;
}

std::map<item, int> vpart_position::get_tools( map &here ) const
{
    std::map<item, int> res;
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int part_idx : candidates ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : ccb::domains::vehicles::interaction::prepare_tools(
                 this->vehicle(),  here, vp ) ) {
            res[tool_item] = hk;
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::cargo() const
{
    const std::vector<vpart_reference> parts = cargo_parts( true, true );
    if( parts.empty() ) {
        return std::nullopt;
    }
    return parts.front();
}

std::vector<vpart_reference> vpart_position::cargo_parts( const bool include_cleaner,
        const bool allow_open_door_forward ) const
{
    std::vector<vpart_reference> res;
    ::vehicle &veh = this->vehicle();
    if( veh.is_subtile() ) {
        for( const int idx : veh.cargo_parts_at_world_tile( veh.part( part_index() ).precalc[0],
                include_cleaner, allow_open_door_forward ) ) {
            res.emplace_back( veh, idx );
        }
        return res;
    }
    std::vector<int> indices;
    const int direct = veh.part_with_feature( part_index(), VPFLAG_CARGO, true, false );
    if( direct >= 0 ) {
        indices.push_back( direct );
    }
    for( const int idx : veh.parts_at_relative( mount_pos3(), true, false ) ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_fake || vp.is_broken() || !vp.info().has_flag( VPFLAG_CARGO ) ) {
            continue;
        }
        if( std::find( indices.begin(), indices.end(), idx ) == indices.end() ) {
            indices.push_back( idx );
        }
    }
    for( const int idx : indices ) {
        if( include_cleaner || !veh.part( idx ).is_cleaner_on() ) {
            res.emplace_back( veh, idx );
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::part_with_feature( const std::string &f,
        bool unbroken, bool include_fake ) const
{
    int i = vehicle().part_with_feature( mount_pos3(), f, unbroken, include_fake );
    if( i < 0 && vehicle().is_subtile() ) {
        for( const int idx : vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = vehicle().part( idx );
            if( !vp.removed && ( include_fake || !vp.is_fake ) &&
                vp.info().has_flag( f ) && !( unbroken && vp.is_broken() ) ) {
                i = idx;
                break;
            }
        }
    }
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

std::optional<vpart_reference> vpart_position::part_with_feature( const vpart_bitflags f,
        bool unbroken, bool include_fake ) const
{
    int i = vehicle().part_with_feature( part_index(), f, unbroken, include_fake );
    if( i < 0 && vehicle().is_subtile() ) {
        for( const int idx : vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = vehicle().part( idx );
            if( !vp.removed && ( include_fake || !vp.is_fake ) &&
                vp.info().has_flag( f ) && !( unbroken && vp.is_broken() ) ) {
                i = idx;
                break;
            }
        }
    }
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature(
    const std::string &f ) const
{
    const std::optional<vpart_reference> found = part_with_feature( f, true, false );
    if( found && found->part().is_available() ) {
        return found;
    }
    return find_avail_world_part( *this, f );
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature( vpart_bitflags f ) const
{
    const std::optional<vpart_reference> found = part_with_feature( f, true, false );
    if( found && found->part().is_available() ) {
        return found;
    }
    return find_avail_world_part( *this, f );
}

std::optional<vpart_reference> optional_vpart_position::part_with_feature( const std::string &f,
        const bool unbroken ) const
{
    return has_value() ? value().part_with_feature( f, unbroken ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_feature( const vpart_bitflags f,
        const bool unbroken ) const
{
    return has_value() ? value().part_with_feature( f, unbroken ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::cargo() const
{
    return has_value() ? value().cargo() : std::nullopt;
}

std::vector<vpart_reference> optional_vpart_position::cargo_parts( const bool include_cleaner,
        const bool allow_open_door_forward ) const
{
    return has_value()
           ? value().cargo_parts( include_cleaner, allow_open_door_forward )
           : std::vector<vpart_reference>();
}

std::optional<vpart_reference> optional_vpart_position::avail_part_with_feature(
    const std::string &f ) const
{
    return has_value() ? value().avail_part_with_feature( f ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::avail_part_with_feature(
    vpart_bitflags f ) const
{
    return has_value() ? value().avail_part_with_feature( f ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::obstacle_at_part() const
{
    return has_value() ? value().obstacle_at_part() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::standing_part() const
{
    return has_value() ? value().standing_part() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_displayed() const
{
    return has_value() ? value().part_displayed() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_tool(
    map &here, const itype_id &tool_type ) const
{
    return has_value() ? value().part_with_tool( here, tool_type ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_unreserved_tool(
    map &here, const itype_id &tool_type ) const
{
    return has_value() ? value().part_with_unreserved_tool( here, tool_type ) : std::nullopt;
}

std::vector<std::string> optional_vpart_position::extended_description() const
{
    std::vector<std::string> ret;
    if( !has_value() ) {
        return ret;
    }

    vehicle &v = value().vehicle();
    if( options_manager::get_option<bool>( v.world() != nullptr ? v.world()->options() :
                                           nullptr, "SHOW_OVERMAP_MOD_SOURCE" ) &&
        v.type.is_valid() &&
        !v.type->src.empty() ) {
        const mod_manager *const mman =
            ( v.world() != nullptr && v.world()->worlds() != nullptr ) ?
            &v.world()->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( v.type->src, mman );
        if( !origin.empty() ) {
            ret.emplace_back( origin );
            ret.emplace_back( "--" );
        }
    }

    const faction *owner_fac = ( v.world() != nullptr && v.world()->factions() != nullptr ) ?
                               v.world()->factions()->get( v.owner, false ) : nullptr;
    ret.emplace_back( string_format( _( "%s (%s)" ), v.name,
                                     owner_fac != nullptr ? owner_fac->get_name() : v.owner.str() ) );
    if( v.is_subtile() ) {
        ret.emplace_back( string_format( _( "%.2fm x %.2fm | Cd %.2f | Hardness %d" ),
                                         v.metric_length(), v.metric_width(),
                                         v.aerodynamic_cd(), v.average_hardness() ) );
    }
    ret.emplace_back( "--" );

    const std::vector<int> listed = v.is_subtile()
                                    ? v.parts_at_world_tile( v.part( value().part_index() ).precalc[0] )
                                    : v.parts_at_relative( value().mount_pos3(), true );
    for( int idx : listed ) {
        ret.emplace_back( v.part( idx ).name() );
    }

    return ret;
}

std::optional<std::string> vpart_position::get_label() const
{
    const auto it = vehicle().labels.find( label( mount_pos3() ) );
    if( it == vehicle().labels.end() ) {
        return std::nullopt;
    }
    if( it->text.empty() ) {
        // legacy support TODO: change labels into a map and keep track of deleted labels
        return std::nullopt;
    }
    return it->text;
}

void vpart_position::set_label( const std::string &text ) const
{
    std::set<label> &labels = vehicle().labels;
    const auto it = labels.find( label( mount_pos3() ) );
    // TODO: empty text should remove the label instead of just storing an empty string, see get_label
    if( it == labels.end() ) {
        labels.insert( label( mount_pos3(), text ) );
    } else {
        // labels should really be a map
        labels.insert( labels.erase( it ), label( mount_pos3(), text ) );
    }
}

bool vpart_position::is_inside() const
{
    // TODO: this is a bit of a hack as refresh_insides has side effects
    // this should be called elsewhere and not in a function that intends to just query
    // it's also a no-op if the insides are up to date.
    vehicle().refresh_insides();
    const class vehicle &veh = vehicle();
    if( veh.part( part_index() ).inside ) {
        return true;
    }
    if( veh.is_subtile() ) {
        for( const int idx : veh.parts_at_world_tile( veh.part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = veh.part( idx );
            if( vp.inside && veh.can_stand_on_part( idx ) ) {
                return true;
            }
        }
    }
    return false;
}

vehicle_part &vpart_reference::part() const
{
    cata_assert( part_index() < static_cast < size_t >( vehicle().part_count() ) );
    return vehicle().part( part_index() );
}

const vpart_info &vpart_reference::info() const
{
    return part().info();
}

vehicle_stack vpart_reference::items() const
{
    return vehicle().get_items( part() );
}

Character *vpart_reference::get_passenger() const
{
    return vehicle().get_passenger( part_index() );
}

bool vpart_position::operator<( const vpart_position &other ) const
{
    const ::vehicle *const v1 = &vehicle();
    const ::vehicle *const v2 = &other.vehicle();
    return std::make_pair( v1, part_index_ ) < std::make_pair( v2, other.part_index_ );
}

point_rel_ms vpart_position::mount_pos() const
{
    return vehicle().part( part_index() ).mount;
}

tripoint_bub_ms vpart_position::pos_bub( const map &here ) const
{
    return vehicle().bub_part_pos( here, part_index() );
}

tripoint_abs_ms vpart_position::pos_abs() const
{
    return vehicle().abs_part_pos( part_index() );
}

bool vpart_reference::has_feature( const std::string &f ) const
{
    return info().has_flag( f );
}

bool vpart_reference::has_feature( const vpart_bitflags f ) const
{
    return info().has_flag( f );
}
