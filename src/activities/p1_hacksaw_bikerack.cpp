#include "activities/activity_actor.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/systems/calendar.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/systems/safecracking.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/sounds.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/world_runtime.h"

namespace
{
template<typename T>
map &target_map( const T &obj )
{
    if( obj.world() == nullptr ) {
        throw std::logic_error( "Object has no bound WorldRuntime" );
    }
    return obj.world()->current_map();
}
} // namespace

static const efftype_id effect_incorporeal( "incorporeal" );
static const quality_id qual_SAW_M( "SAW_M" );

void hacksaw_activity_actor::start( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    const map &here = target_map( who );
    int moves_before_quality;

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->hacksaw->valid() ) {
            if( !testing ) {
                debugmsg( "%s hacksaw is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        moves_before_quality = to_moves<int>( furn_type->hacksaw->duration() );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->hacksaw->valid() ) {
            if( !testing ) {
                debugmsg( "%s hacksaw is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }
        moves_before_quality = to_moves<int>( ter_type->hacksaw->duration() );
    } else {
        if( !testing ) {
            debugmsg( "hacksaw activity called on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    int qual = get_tool_quality();
    if( qual < 2 ) {
        if( !testing ) {
            debugmsg( "Item %s with 'HACKSAW' use action requires SAW_M quality of at least 2.",
                      type ? type->c_str() : tool->typeId().c_str() );
        }
        act.set_to_null();
        return;
    }

    quality_at_start = qual;
    powered = type ? ( ( *type )->charges_to_use() > 0 || !( *type )->firing_requirements.empty() ) :
              ccb::domains::items::needs_charges_to_use( *( tool ) );

    // Speed based on the SAW_M quality.  A hacksaw, at SAW_M 2, matches the duration in JSON data.
    // The reciprocating saw has SAW_M 3 and it cuts twice as fast as a hacksaw since it's an 800
    // watt power tool.  SAW_M 4 is thrice as fast as a hacksaw and so on.
    act.moves_total = moves_before_quality / ( qual - 1 );
    add_msg_debug( debugmode::DF_ACTIVITY, "%s moves_total: %d", act.id().str(), act.moves_total );
    act.moves_left = act.moves_total;
    moves_left = act.moves_left;
}

void hacksaw_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    bool supplied = false;
    if( mounted ) {
        supplied = consume_mounted_tool_turn( who, here, *mounted );
    } else if( ccb::domains::items::ammo_sufficient( *( tool ),  &who, "HACKSAW" ) ) {
        const auto scale = tool->type->ammo_scale.find( "HACKSAW" );
        const int uses = scale == tool->type->ammo_scale.end() ? 1 : scale->second;
        supplied = ccb::domains::items::consume_tool_uses( *( tool ),  uses, here, tool.pos_bub( here ),
                   &who ) == uses;
    }
    if( !supplied ) {
        const std::string name = mounted ? itype_id( mounted->tool.tool )->nname( 1 ) : tool->tname();
        who.add_msg_if_player( m_bad, _( "Your %1$s ran out of charges." ), name );
        act.moves_left = moves_left;
        who.cancel_activity();
        return;
    }
    moves_left = act.moves_left;
    sfx::play_activity_sound( who.world(), "tool", "hacksaw",
                              sfx::get_heard_volume( who.world(), target ) );
    if( calendar::once_every( who.world(), 1_minutes ) ) {
        //~ Sound of a metal sawing tool at work!
        sounds::sound( who.world(), target, 15, sounds::sound_t::destructive_activity,
                       _( "grnd grnd grnd" ) );
    }
}

void hacksaw_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const activity_data_common *data;

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->hacksaw->valid() ) {
            if( !testing ) {
                debugmsg( "%s hacksaw is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const furn_str_id new_furn = furn_type->hacksaw->result();
        if( !new_furn.is_valid() ) {
            if( !testing ) {
                debugmsg( "hacksaw furniture: %s invalid furniture", new_furn.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*furn_type->hacksaw );
        here.furn_set( target, new_furn );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->hacksaw->valid() ) {
            if( !testing ) {
                debugmsg( "%s hacksaw is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const ter_str_id new_ter = ter_type->hacksaw->result();
        if( !new_ter.is_valid() ) {
            if( !testing ) {
                debugmsg( "hacksaw terrain: %s invalid terrain", new_ter.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*ter_type->hacksaw );
        here.ter_set( target, new_ter );
    } else {
        if( !testing ) {
            debugmsg( "hacksaw activity finished on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    for( const activity_byproduct &byproduct : data->byproducts() ) {
        const int amount = byproduct.roll();
        if( byproduct.item->count_by_charges() ) {
            item byproduct_item( byproduct.item, calendar::now( who.world() ), amount );
            here.add_item_or_charges( target, byproduct_item );
        } else {
            item byproduct_item( byproduct.item, calendar::now( who.world() ) );
            for( int i = 0; i < amount; ++i ) {
                here.add_item_or_charges( target, byproduct_item );
            }
        }
    }

    if( !data->message().empty() ) {
        who.add_msg_if_player( m_info, data->message().translated() );
    }

    act.set_to_null();
}

void hacksaw_activity_actor::bind_owned_work( Character &who, const tripoint_abs_ms &position,
        const mounted_tool_source *source )
{
    map &here = target_map( who );
    owned_target = tool_activity_target::capture( here, position );
    if( source ) {
        mounted = *source;
        type = itype_id( source->tool.tool );
        veh_pos = here.get_bub( source->position );
        tool = item_location::nowhere;
    } else if( tool ) {
        owned_target->tool_source = capture_item_source( who, tool );
    }
    quality_at_start = get_tool_quality();
    powered = type ? ( ( *type )->charges_to_use() > 0 || !( *type )->firing_requirements.empty() ) :
              ( tool && ccb::domains::items::needs_charges_to_use( *( tool ) ) );
}

bool hacksaw_activity_actor::continue_work( player_activity &act, Character &who )
{
    map &here = target_map( who );
    if( type && veh_pos && !mounted ) {
        // Upgrade an older position-only mounted activity once. Subsequent
        // turns and saves retain the exact vehicle and hardware identities.
        const optional_vpart_position part = here.veh_at( *veh_pos );
        const auto source = part ? capture_mounted_tool( part->vehicle(), here.get_abs( *veh_pos ),
                            *type, "HACKSAW" ) : std::nullopt;
        if( !source || !here.inbounds( target ) ) {
            act.set_to_null();
            return false;
        }
        bind_owned_work( who, here.get_abs( target ), &*source );
        act.set_execution( activity_execution::authoritative );
    }
    if( mounted && !mounted_tool_item( who, here, *mounted ) ) {
        act.set_to_null();
        return false;
    }
    if( act.execution() == activity_execution::authoritative ) {
        if( who.is_mounted() || who.has_effect( effect_incorporeal ) ||
            !continue_owned_tool_activity( act, who, mounted ? std::nullopt :
                                           std::make_optional( tool ), owned_target ) ) {
            act.set_to_null();
            return false;
        }
        target = here.get_bub( owned_target->position );
    } else if( !tool ) {
        act.set_to_null();
        return false;
    }
    return true;
}

float hacksaw_activity_actor::exertion_level() const
{
    const bool legacy_powered = type && ( ( *type )->charges_to_use() > 0 ||
                                          !( *type )->firing_requirements.empty() );
    return ( powered || legacy_powered || ( !type && tool &&
                                            ccb::domains::items::needs_charges_to_use( *( tool ) ) ) ) ?
           LIGHT_EXERCISE : get_type()->exertion_level();
}

int hacksaw_activity_actor::get_tool_quality() const
{
    if( type ) {
        int quality = 0;
        for( const auto &entry : ( *type )->qualities ) {
            if( entry.first == qual_SAW_M ) {
                quality = entry.second.level;
            }
        }
        for( const auto &entry : ( *type )->charged_qualities ) {
            if( entry.first == qual_SAW_M ) {
                quality = std::max( quality, entry.second.level );
            }
        }
        return quality;
    }
    return tool ? ccb::domains::items::get_quality( *( tool ),  qual_SAW_M ) : 0;
}

bool hacksaw_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const hacksaw_activity_actor &next = static_cast<const hacksaw_activity_actor &>( other );
    if( owned_target && ( !owned_target->matches( target_map( who ) ) || !next.owned_target ||
                          owned_target->position != next.owned_target->position ) ) {
        return false;
    }
    // Older saves do not store quality. Resolve their original tool lazily,
    // after the character's inventory has been restored.
    const int old_quality = quality_at_start > 1 ? quality_at_start : get_tool_quality();
    return old_quality > 1 && next.get_tool_quality() > 1 &&
           ( owned_target || target == next.target );
}

void hacksaw_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const hacksaw_activity_actor &next = static_cast<const hacksaw_activity_actor &>( other );
    const int quality = next.get_tool_quality();
    const int old_quality = quality_at_start > 1 ? quality_at_start : get_tool_quality();
    // Keep completed work when switching saw quality or portable/mounted source.
    moves_left = static_cast<int>( static_cast<int64_t>( moves_left ) *
                                   ( old_quality - 1 ) / ( quality - 1 ) );
    target = next.target;
    tool = next.tool;
    type = next.type;
    veh_pos = next.veh_pos;
    mounted = next.mounted;
    owned_target = next.owned_target;
    quality_at_start = quality;
    powered = next.powered;
}

void hacksaw_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "tool", tool );
    jsout.member( "type", type );
    jsout.member( "veh_pos", veh_pos );
    jsout.member( "moves_left", moves_left );
    jsout.member( "owned_target", owned_target );
    jsout.member( "mounted", mounted );
    jsout.member( "quality", quality_at_start );
    jsout.member( "powered", powered );
    jsout.end_object();
}

std::unique_ptr<activity_actor> hacksaw_activity_actor::deserialize( JsonValue &jsin )
{
    hacksaw_activity_actor actor( {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    data.read( "tool", actor.tool );
    data.read( "type", actor.type );
    data.read( "veh_pos", actor.veh_pos );
    data.read( "moves_left", actor.moves_left );
    data.read( "owned_target", actor.owned_target );
    data.read( "mounted", actor.mounted );
    data.read( "quality", actor.quality_at_start );
    data.read( "powered", actor.powered );
    return std::make_unique<hacksaw_activity_actor>( actor );
}

static std::string enumerate_ints_to_string( const std::vector<int> &vec )
{
    return enumerate_as_string( vec, []( const int &it ) {
        return std::to_string( it );
    } );
}

bikerack_racking_activity_actor::bikerack_racking_activity_actor( const vehicle &parent_vehicle,
        const vehicle &racked_vehicle, const std::vector<int> &racks )
    : racks( racks )
{
    map &here = target_map( parent_vehicle );
    parent_vehicle_pos = parent_vehicle.bub_part_pos( here,  0 );
    racked_vehicle_pos = racked_vehicle.bub_part_pos( here, 0 );
}

void bikerack_racking_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void bikerack_racking_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );

    const optional_vpart_position ovp_parent = here.veh_at( parent_vehicle_pos );
    if( !ovp_parent ) {
        debugmsg( "racking actor lost parent vehicle at %s", parent_vehicle_pos.to_string() );
        act.set_to_null();
        return;
    }

    const optional_vpart_position ovp_racked = here.veh_at( racked_vehicle_pos );
    if( !ovp_racked ) {
        debugmsg( "racking actor lost racked vehicle at %s", racked_vehicle_pos.to_string() );
        act.set_to_null();
        return;
    }

    vehicle &parent_veh = ovp_parent->vehicle();
    vehicle &racked_veh = ovp_racked->vehicle();

    if( !ccb::domains::vehicles::topology::merge_rackable_vehicle( parent_veh,  &here, &racked_veh,
            racks ) ) {
        debugmsg( "racking actor failed: failed racking %s on %s, racks: [%s].",
                  racked_veh.name, parent_veh.name, enumerate_ints_to_string( racks ) );
    }
    act.set_to_null();
}

void bikerack_racking_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "parent_vehicle_pos", parent_vehicle_pos );
    jsout.member( "racked_vehicle_pos", racked_vehicle_pos );
    jsout.member( "racks", racks );
    jsout.end_object();
}

std::unique_ptr<activity_actor> bikerack_racking_activity_actor::deserialize( JsonValue &jsin )
{
    bikerack_racking_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "moves_total", actor.moves_total );
    data.read( "parent_vehicle_pos", actor.parent_vehicle_pos );
    data.read( "racked_vehicle_pos", actor.racked_vehicle_pos );
    data.read( "racks", actor.racks );

    return actor.clone();
}

bikerack_unracking_activity_actor::bikerack_unracking_activity_actor( const vehicle &parent_vehicle,
        const std::vector<int> &parts, const std::vector<int> &racks )
    : parts( parts ), racks( racks )
{
    map &here = target_map( parent_vehicle );
    parent_vehicle_pos = parent_vehicle.bub_part_pos( here,  0 );
}

void bikerack_unracking_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void bikerack_unracking_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );

    const optional_vpart_position ovp = here.veh_at( parent_vehicle_pos );
    if( !ovp ) {
        debugmsg( "unracking actor lost vehicle." );
        act.set_to_null();
        return;
    }

    vehicle &parent_vehicle = ovp->vehicle();

    if( !ccb::domains::vehicles::topology::remove_carried_vehicle( parent_vehicle,  here, parts,
            racks ) ) {
        debugmsg( "unracking actor failed on %s, parts: [%s], racks: [%s]", parent_vehicle.name,
                  enumerate_ints_to_string( parts ), enumerate_ints_to_string( racks ) );
    }
    act.set_to_null();
}

void bikerack_unracking_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "parent_vehicle_pos", parent_vehicle_pos );
    jsout.member( "parts", parts );
    jsout.member( "racks", racks );
    jsout.end_object();
}

std::unique_ptr<activity_actor> bikerack_unracking_activity_actor::deserialize( JsonValue &jsin )
{
    bikerack_unracking_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "moves_total", actor.moves_total );
    data.read( "parent_vehicle_pos", actor.parent_vehicle_pos );
    data.read( "parts", actor.parts );
    data.read( "racks", actor.racks );

    return actor.clone();
}
