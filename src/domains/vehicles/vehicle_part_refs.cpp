#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"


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

std::optional<vpart_reference> vpart_position::obstacle_at_part() const
{
    for( const int idx : vehicle().parts_at_relative( mount_pos3(), false ) ) {
        const vehicle_part &vp = vehicle().part( idx );
        if( vp.is_broken() ) {
            continue;
        }
        if( !vp.info().has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) ) {
            continue;
        }
        if( !vp.info().cargo_passable_size ) {
            continue;
        }
        const units::volume thr = *vp.info().cargo_passable_size;
        if( thr >= vp.info().size ) {
            continue;
        }
        const vpart_reference ref( vehicle(), idx );
        if( ref.items().stored_volume() > thr ) {
            return ref;
        }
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

std::optional<vpart_reference> vpart_position::part_displayed() const
{
    int part_id = vehicle().part_displayed_at( mount_pos3(), true );
    if( part_id == -1 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), part_id );
}

std::optional<vpart_reference> vpart_position::part_with_tool( map &here,
        const itype_id &tool_type ) const
{
    for( const int idx : vehicle().parts_at_relative( mount_pos3(), false ) ) {
        const vpart_reference vp( vehicle(), idx );
        if( vp.part().is_broken() ) {
            continue;
        }
        const std::map<item, int> tools = ccb::domains::vehicles::interaction::prepare_tools( vehicle(),  here, vp.part() );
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
    for( const int idx_part : vehicle().parts_at_relative( mount_pos3(), false ) ) {
        const vpart_reference vp( vehicle(), idx_part );
        if( vp.part().is_broken() ||
            ( idx != nullptr && idx->vehicle_part_reserved(
                  vp.part().get_base().uid().get_value() ) ) ) {
            continue;
        }
        const std::map<item, int> tools = ccb::domains::vehicles::interaction::prepare_tools( vehicle(),  here, vp.part() );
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
    for( const int part_idx : this->vehicle().parts_at_relative( this->mount_pos3(), false ) ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : ccb::domains::vehicles::interaction::prepare_tools( this->vehicle(),  here, vp ) ) {
            res.push_back( { tool_item, hk, part_idx, vp.get_base().uid().get_value() } );
        }
    }
    return res;
}

std::map<item, int> vpart_position::get_tools( map &here ) const
{
    std::map<item, int> res;
    for( const int part_idx : this->vehicle().parts_at_relative( this->mount_pos3(), false ) ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : ccb::domains::vehicles::interaction::prepare_tools( this->vehicle(),  here, vp ) ) {
            res[tool_item] = hk;
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::cargo() const
{
    return part_with_feature( VPFLAG_CARGO, true );
}

std::optional<vpart_reference> vpart_position::part_with_feature( const std::string &f,
        bool unbroken, bool include_fake ) const
{
    const int i = vehicle().part_with_feature( mount_pos3(), f, unbroken, include_fake );
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

std::optional<vpart_reference> vpart_position::part_with_feature( const vpart_bitflags f,
        bool unbroken, bool include_fake ) const
{
    const int i = vehicle().part_with_feature( part_index(), f, unbroken, include_fake );
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature(
    const std::string &f ) const
{
    const int i = vehicle().avail_part_with_feature( mount_pos3(), f );
    return i >= 0 ? vpart_reference( vehicle(), i ) : std::optional<vpart_reference>();
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature( vpart_bitflags f ) const
{
    const int i = vehicle().avail_part_with_feature( part_index(), f );
    return i >= 0 ? vpart_reference( vehicle(), i ) : std::optional<vpart_reference>();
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
        ret.emplace_back( get_origin( v.type->src, mman ) );
        ret.emplace_back( "--" );
    }

    const faction *owner_fac = ( v.world() != nullptr && v.world()->factions() != nullptr ) ?
                               v.world()->factions()->get( v.owner, false ) : nullptr;
    ret.emplace_back( string_format( _( "%s (%s)" ), v.name,
                                     owner_fac != nullptr ? owner_fac->get_name() : v.owner.str() ) );
    ret.emplace_back( "--" );

    for( int idx : v.parts_at_relative( value().mount_pos3(), true ) ) {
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
    return vehicle().part( part_index() ).inside;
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
