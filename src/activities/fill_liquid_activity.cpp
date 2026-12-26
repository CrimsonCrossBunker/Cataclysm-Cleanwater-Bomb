#include "activities/fill_liquid_activity.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/map/finite_water.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/liquid_transfer.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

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

static const activity_id ACT_FILL_LIQUID( "ACT_FILL_LIQUID" );

static const furn_str_id furn_f_compost_empty( "f_compost_empty" );
static const furn_str_id furn_f_compost_full( "f_compost_full" );
static const furn_str_id furn_f_fvat_empty( "f_fvat_empty" );
static const furn_str_id furn_f_fvat_wood_empty( "f_fvat_wood_empty" );
static const furn_str_id furn_f_fvat_wood_full( "f_fvat_wood_full" );

const activity_id &fill_liquid_activity_actor::get_type() const
{
    return ACT_FILL_LIQUID;
}

void fill_liquid_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = calendar::INDEFINITELY_LONG;
    act.moves_left = calendar::INDEFINITELY_LONG;
}

void fill_liquid_activity_actor::set_source( const vehicle &veh, const int part_num,
        const item &liquid )
{
    map &here = target_map( veh );
    source_type = liquid_source_type::VEHICLE;
    source_part_or_index = part_num;
    if( part_num != -1 ) {
        source_pos = here.get_abs( veh.bub_part_pos( here, part_num ) );
    } else {
        source_pos = veh.pos_abs();
    }
    liquid_serialized = ::serialize( liquid );
}

void fill_liquid_activity_actor::set_source( map &here, const tripoint_bub_ms &pos,
        const item &liquid )
{
    const map_stack stack = here.i_at( pos );
    // Need to store the index of the item on the ground, or detect finite/infinite map source.
    const auto iter = std::find_if( stack.begin(), stack.end(), [&]( const item & i ) {
        return &i == &liquid;
    } );
    if( iter == stack.end() ) {
        const item finite = finite_water::finite_liquid_from( here, here.get_abs( pos ) );
        source_type = !finite.is_null() &&
                      finite.typeId() == liquid.typeId() &&
                      !ccb::domains::items::has_infinite_charges( liquid ) ?
                      liquid_source_type::FINITE_MAP :
                      liquid_source_type::INFINITE_MAP;
        source_part_or_index = 0;
    } else {
        source_type = liquid_source_type::MAP_ITEM;
        source_part_or_index = static_cast<int>( std::distance( stack.begin(), iter ) );
    }
    source_pos = here.get_abs( pos );
    liquid_serialized = ::serialize( liquid );
}

void fill_liquid_activity_actor::set_target( const vpart_reference &vp )
{
    map &here = target_map( vp.vehicle() );
    target_type = liquid_target_type::VEHICLE;
    target_pos = here.get_abs( vp.vehicle().bub_part_pos( here, 0 ) );
    target_part_index = vp.part_index();
    has_target_container = false;
    target_container = item_location();
}

void fill_liquid_activity_actor::set_target( const item_location &container_item )
{
    target_type = liquid_target_type::CONTAINER;
    target_pos = tripoint_abs_ms();
    target_part_index = -1;
    has_target_container = true;
    target_container = container_item;
}

void fill_liquid_activity_actor::set_target( const map &here, const tripoint_bub_ms &pos )
{
    target_type = liquid_target_type::MAP;
    target_pos = here.get_abs( pos );
    target_part_index = -1;
    has_target_container = false;
    target_container = item_location();
}

namespace
{

struct liquid_source_handles {
    vehicle *source_veh = nullptr;
    map_stack::iterator on_ground;
    monster *source_mon = nullptr;
    item liquid;
    std::vector<tripoint_abs_ms> finite_body_tiles;
    int part_num = -1;
    int veh_charges = 0;
};

bool gather_liquid_source( map &here, player_activity &act, liquid_source_type source_type,
                           const tripoint_abs_ms &source_pos, int source_part_or_index,
                           const std::string &liquid_serialized, const tripoint_bub_ms &src_bub,
                           map_stack &source_stack, liquid_source_handles &src )
{
    switch( source_type ) {
        case liquid_source_type::VEHICLE:
            src.source_veh = veh_pointer_or_null( here.veh_at( src_bub ) );
            if( src.source_veh == nullptr ) {
                throw std::runtime_error( "could not find source vehicle for liquid transfer" );
            }
            deserialize_from_string( src.liquid, liquid_serialized );
            src.part_num = source_part_or_index;
            src.veh_charges = src.liquid.charges;
            break;
        case liquid_source_type::INFINITE_MAP:
            deserialize_from_string( src.liquid, liquid_serialized );
            src.liquid.charges = item::INFINITE_CHARGES;
            break;
        case liquid_source_type::FINITE_MAP:
            src.liquid = finite_water::finite_liquid_from( here, source_pos, &src.finite_body_tiles );
            if( src.liquid.is_null() ) {
                act.set_to_null();
                return false;
            }
            break;
        case liquid_source_type::MAP_ITEM:
            if( source_part_or_index < 0 ||
                static_cast<size_t>( source_part_or_index ) >= source_stack.size() ) {
                throw std::runtime_error( "could not find source item on ground for liquid transfer" );
            }
            src.on_ground = source_stack.begin();
            std::advance( src.on_ground, source_part_or_index );
            src.liquid = *src.on_ground;
            break;
        case liquid_source_type::MONSTER: {
            Creature *c = ( here.world() != nullptr && here.world()->creatures() != nullptr ) ?
                          here.world()->creatures()->creature_at( src_bub ) : nullptr;
            src.source_mon = dynamic_cast<monster *>( c );
            if( src.source_mon == nullptr ) {
                debugmsg( "could not find source creature for liquid transfer" );
                act.set_to_null();
            }
            deserialize_from_string( src.liquid, liquid_serialized );
            src.liquid.charges = 1;
            break;
        }
    }
    return true;
}

bool transfer_liquid_to_target( map &here, player_activity &act, Character &who,
                                liquid_target_type target_type, const tripoint_abs_ms &target_pos,
                                int target_part_index, bool has_target_container,
                                item_location &target_container, const vehicle *source_veh,
                                item &liquid, const vehicle *&target_veh, size_t &target_part )
{
    switch( target_type ) {
        case liquid_target_type::VEHICLE: {
            const optional_vpart_position vp = here.veh_at( here.get_bub( target_pos ) );
            if( target_part_index >= 0 && vp ) {
                const vpart_reference vpr( vp->vehicle(), target_part_index );
                target_veh = &vp->vehicle();
                target_part = static_cast<size_t>( target_part_index );
                if( source_veh &&
                    source_veh->fuel_left( here, liquid.typeId(),
                                           ( target_veh ? std::function<bool( const vehicle_part & )> { [&]( const vehicle_part & pa )
            {
                return &target_veh->part( target_part ) != &pa;
                }
                                                                                                      } : return_true<const vehicle_part &> ) ) <= 0 ) {
                    act.set_to_null();
                    return false;
                }
                ccb::domains::character::pour_into( who, vpr, liquid );
            } else {
                throw std::runtime_error( "could not find target vehicle for liquid transfer" );
            }
            break;
        }
        case liquid_target_type::CONTAINER:
            if( !has_target_container ) {
                throw std::runtime_error( "could not find target container for liquid transfer" );
            }
            ccb::domains::character::pour_into( who, target_container, liquid, true, true );
            break;
        case liquid_target_type::MAP:
            if( iexamine::has_keg( here, here.get_bub( target_pos ) ) ) {
                iexamine::pour_into_keg( here, here.get_bub( target_pos ), liquid, false );
            } else if( finite_water::can_pour_into( here, target_pos ) ) {
                finite_water::pour_into_finite_water( here, target_pos, liquid );
            } else {
                here.add_item_or_charges( here.get_bub( target_pos ), liquid );
                who.add_msg_if_player( _( "You pour %1$s onto the ground." ), liquid.tname() );
                liquid.charges = 0;
            }
            break;
        case liquid_target_type::MONSTER:
            liquid.charges = 0;
            break;
    }
    return true;
}

void consume_liquid_source( map &here, player_activity &act, liquid_source_type source_type,
                            const tripoint_abs_ms &source_pos, const tripoint_bub_ms &src_bub,
                            map_stack &source_stack, std::string &liquid_serialized,
                            liquid_source_handles &src, const vehicle *target_veh,
                            size_t target_part, int removed_charges )
{
    switch( source_type ) {
        case liquid_source_type::VEHICLE:
            if( src.part_num != -1 ) {
                const vehicle_part &pt = src.source_veh->part( src.part_num );
                if( pt.is_leaking() && !pt.ammo_remaining() ) {
                    act.set_to_null();
                    return;
                }
                ccb::domains::vehicles::fuel::drain( *( src.source_veh ), here, src.part_num,
                                                     removed_charges );
                src.liquid.charges = src.veh_charges - removed_charges;
                if( !src.liquid.charges ) {
                    act.set_to_null();
                } else {
                    liquid_serialized = ::serialize( src.liquid );
                }
            } else {
                ccb::domains::vehicles::fuel::drain( *( src.source_veh ), here, src.liquid.typeId(),
                                                     removed_charges,
                                                     ( target_veh ? std::function<bool( vehicle_part & )> { [&]( vehicle_part & pa )
                {
                    return &target_veh->part( target_part ) != &pa;
                }
                                                                                                          } : return_true<vehicle_part &> ) );
            }
            break;
        case liquid_source_type::MAP_ITEM:
            src.on_ground->charges -= removed_charges;
            if( src.on_ground->charges <= 0 ) {
                source_stack.erase( src.on_ground );
                if( here.ter( src_bub )->has_examine( iexamine::gaspump ) ) {
                    ccb::sim::messages::push( here.world(),
                                              _( "With a clang and a shudder, the %s pump goes silent." ),
                                              src.liquid.type_name( 1 ) );
                } else if( const furn_id &f = here.furn( src_bub ); f->has_examine( iexamine::fvat_full ) ) {
                    ccb::sim::messages::push( here.world(),  _( "You squeeze the last drops of %s from the vat." ),
                                              src.liquid.type_name( 1 ) );
                    if( here.i_at( src_bub ).empty() ) {
                        here.furn_set( src_bub, f == furn_f_fvat_wood_full ?
                                       furn_f_fvat_wood_empty : furn_f_fvat_empty );
                    }
                } else if( f->has_examine( iexamine::compost_full ) ) {
                    ccb::sim::messages::push( here.world(),  _( "You squeeze the last drops of %s from the tank." ),
                                              src.liquid.type_name( 1 ) );
                    if( here.i_at( src_bub ).empty() && f == furn_f_compost_full ) {
                        here.furn_set( src_bub, furn_f_compost_empty );
                    }
                } else if( iexamine::has_keg( here, src_bub ) ) {
                    ccb::sim::messages::push( here.world(),  _( "You squeeze the last drops of %1$s from the %2$s." ),
                                              src.liquid.type_name( 1 ), here.furnname( src_bub ) );
                }
                act.set_to_null();
            }
            break;
        case liquid_source_type::INFINITE_MAP:
            break;
        case liquid_source_type::FINITE_MAP: {
            bool source_has_liquid = false;
            if( finite_water::withdraw_finite_liquid( here, source_pos, removed_charges,
                    &source_has_liquid, &src.finite_body_tiles ) != removed_charges ||
                !source_has_liquid ) {
                act.set_to_null();
            }
            break;
        }
        case liquid_source_type::MONSTER:
            if( src.liquid.charges == 0 ) {
                act.set_to_null();
            }
            break;
    }
}

} // namespace

void fill_liquid_activity_actor::do_turn( player_activity &act, Character &who )
{
    try {
        if( !valid_legacy_data ) {
            throw std::runtime_error( "invalid legacy liquid transfer activity data" );
        }
        map &here = target_map( who );
        const tripoint_bub_ms src_bub = here.get_bub( source_pos );
        map_stack source_stack = here.i_at( src_bub );
        liquid_source_handles src;
        if( !gather_liquid_source( here, act, source_type, source_pos, source_part_or_index,
                                   liquid_serialized, src_bub, source_stack, src ) ) {
            return;
        }

        const units::volume volume_per_second = source_type == liquid_source_type::VEHICLE
                                                ? units::from_liter( 0.25F )
                                                : units::from_liter( 4.0F / 6.0F );
        const int charges_per_second = std::max( 1, ccb::domains::items::charges_per_volume(
                                           src.liquid, volume_per_second ) );
        src.liquid.charges = std::min( charges_per_second, src.liquid.charges );
        const int original_charges = src.liquid.charges;
        if( ccb::domains::items::has_temperature( src.liquid ) &&
            units::to_joule_per_gram( src.liquid.specific_energy ) < 0 &&
            who.world() != nullptr && who.world()->weather() != nullptr ) {
            ccb::domains::items::set_item_temperature( src.liquid,
                    std::max( who.world()->weather()->get_temperature( who.pos_bub() ),
                              temperatures::cold ) );
        }

        const vehicle *target_veh = nullptr;
        size_t target_part = 0;
        if( !transfer_liquid_to_target( here, act, who, target_type, target_pos, target_part_index,
                                        has_target_container, target_container, src.source_veh,
                                        src.liquid, target_veh, target_part ) ) {
            return;
        }

        const int removed_charges = original_charges - src.liquid.charges;
        if( removed_charges == 0 ) {
            act.set_to_null();
            return;
        }

        consume_liquid_source( here, act, source_type, source_pos, src_bub, source_stack,
                               liquid_serialized, src, target_veh, target_part, removed_charges );

        if( removed_charges < original_charges ) {
            act.set_to_null();
        }
    } catch( const std::runtime_error &err ) {
        debugmsg( "error in activity data: \"%s\"", err.what() );
        act.set_to_null();
    }
}

void fill_liquid_activity_actor::finish( player_activity &act, Character & )
{
    act.set_to_null();
}

std::unique_ptr<activity_actor> fill_liquid_activity_actor::clone() const
{
    return std::make_unique<fill_liquid_activity_actor>( *this );
}

void fill_liquid_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "source_type", static_cast<int>( source_type ) );
    jsout.member( "source_part_or_index", source_part_or_index );
    jsout.member( "source_pos", source_pos );
    jsout.member( "liquid", liquid_serialized );
    jsout.member( "target_type", static_cast<int>( target_type ) );
    jsout.member( "target_pos", target_pos );
    jsout.member( "target_part_index", target_part_index );
    jsout.member( "has_target_container", has_target_container );
    if( has_target_container ) {
        jsout.member( "target_container", target_container );
    }
    if( !valid_legacy_data ) {
        jsout.member( "valid_legacy_data", valid_legacy_data );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> fill_liquid_activity_actor::deserialize( JsonValue &jsin )
{
    const JsonObject data = jsin.get_object();
    if( data.has_member( "source" ) ) {
        data.allow_omitted_members();
        return deserialize_owned_liquid_transfer( jsin );
    }
    auto actor = std::make_unique<fill_liquid_activity_actor>();
    int src_type = 0;
    int tgt_type = 0;
    data.read( "source_type", src_type, true );
    actor->source_type = static_cast<liquid_source_type>( src_type );
    data.read( "source_part_or_index", actor->source_part_or_index, true );
    data.read( "source_pos", actor->source_pos, true );
    data.read( "liquid", actor->liquid_serialized, true );
    data.read( "target_type", tgt_type, true );
    actor->target_type = static_cast<liquid_target_type>( tgt_type );
    data.read( "target_pos", actor->target_pos, true );
    data.read( "target_part_index", actor->target_part_index, true );
    actor->has_target_container = data.get_bool( "has_target_container", false );
    if( actor->has_target_container ) {
        data.read( "target_container", actor->target_container, true );
    }
    actor->valid_legacy_data = data.get_bool( "valid_legacy_data", true );
    return actor;
}

std::unique_ptr<fill_liquid_activity_actor> fill_liquid_activity_actor::from_legacy_activity(
    const player_activity &act )
{
    auto actor = std::make_unique<fill_liquid_activity_actor>();
    if( act.values.size() < 3 || act.coords.size() < 2 ) {
        actor->valid_legacy_data = false;
        return actor;
    }
    actor->source_type = static_cast<liquid_source_type>( act.values[0] );
    actor->source_part_or_index = act.values[1];
    actor->source_pos = act.coords[0];
    const bool needs_serialized_liquid =
        actor->source_type == liquid_source_type::VEHICLE ||
        actor->source_type == liquid_source_type::INFINITE_MAP ||
        actor->source_type == liquid_source_type::MONSTER;
    if( needs_serialized_liquid && act.str_values.empty() ) {
        actor->valid_legacy_data = false;
        return actor;
    }
    if( !act.str_values.empty() ) {
        actor->liquid_serialized = act.str_values[0];
    }
    actor->target_type = static_cast<liquid_target_type>( act.values[2] );
    actor->target_pos = act.coords[1];
    if( actor->target_type == liquid_target_type::VEHICLE ) {
        if( act.values.size() <= 4 ) {
            actor->valid_legacy_data = false;
            return actor;
        }
        actor->target_part_index = act.values[4];
    } else if( actor->target_type == liquid_target_type::CONTAINER ) {
        if( act.targets.empty() ) {
            actor->valid_legacy_data = false;
            return actor;
        }
        actor->has_target_container = true;
        actor->target_container = act.targets[0];
    }
    return actor;
}
