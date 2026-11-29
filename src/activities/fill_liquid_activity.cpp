#include "activities/fill_liquid_activity.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "calendar.h"
#include "cata_utility.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "finite_water.h"
#include "flexbuffer_json.h"
#include "iexamine.h"
#include "json.h"
#include "liquid_transfer.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "player_activity.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"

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
    map &here = get_map();
    source_type = liquid_source_type::VEHICLE;
    source_part_or_index = part_num;
    if( part_num != -1 ) {
        source_pos = here.get_abs( veh.bub_part_pos( here, part_num ) );
    } else {
        source_pos = veh.pos_abs();
    }
    liquid_serialized = ::serialize( liquid );
}

void fill_liquid_activity_actor::set_source( const tripoint_bub_ms &pos, const item &liquid )
{
    map &here = get_map();
    const map_stack stack = here.i_at( pos );
    // Need to store the index of the item on the ground, or detect finite/infinite map source.
    const auto iter = std::find_if( stack.begin(), stack.end(), [&]( const item & i ) {
        return &i == &liquid;
    } );
    if( iter == stack.end() ) {
        const item finite = finite_water::finite_liquid_from( here.get_abs( pos ) );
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
    map &here = get_map();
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

void fill_liquid_activity_actor::set_target( const tripoint_bub_ms &pos )
{
    target_type = liquid_target_type::MAP;
    target_pos = get_map().get_abs( pos );
    target_part_index = -1;
    has_target_container = false;
    target_container = item_location();
}

void fill_liquid_activity_actor::do_turn( player_activity &act, Character &who )
{
    try {
        if( !valid_legacy_data ) {
            throw std::runtime_error( "invalid legacy liquid transfer activity data" );
        }
        // 1. Gather the source item.
        vehicle *source_veh = nullptr;
        map &here = get_map();
        const tripoint_bub_ms src_bub = here.get_bub( source_pos );
        map_stack source_stack = here.i_at( src_bub );
        map_stack::iterator on_ground;
        monster *source_mon = nullptr;
        item liquid;
        std::vector<tripoint_abs_ms> finite_body_tiles;
        int part_num = -1;
        int veh_charges = 0;
        switch( source_type ) {
            case liquid_source_type::VEHICLE:
                source_veh = veh_pointer_or_null( here.veh_at( src_bub ) );
                if( source_veh == nullptr ) {
                    throw std::runtime_error( "could not find source vehicle for liquid transfer" );
                }
                deserialize_from_string( liquid, liquid_serialized );
                part_num = source_part_or_index;
                veh_charges = liquid.charges;
                break;
            case liquid_source_type::INFINITE_MAP:
                deserialize_from_string( liquid, liquid_serialized );
                liquid.charges = item::INFINITE_CHARGES;
                break;
            case liquid_source_type::FINITE_MAP:
                liquid = finite_water::finite_liquid_from( source_pos, &finite_body_tiles );
                if( liquid.is_null() ) {
                    act.set_to_null();
                    return;
                }
                break;
            case liquid_source_type::MAP_ITEM:
                if( source_part_or_index < 0 ||
                    static_cast<size_t>( source_part_or_index ) >= source_stack.size() ) {
                    throw std::runtime_error( "could not find source item on ground for liquid transfer" );
                }
                on_ground = source_stack.begin();
                std::advance( on_ground, source_part_or_index );
                liquid = *on_ground;
                break;
            case liquid_source_type::MONSTER: {
                Creature *c = get_creature_tracker().creature_at( src_bub );
                source_mon = dynamic_cast<monster *>( c );
                if( source_mon == nullptr ) {
                    debugmsg( "could not find source creature for liquid transfer" );
                    act.set_to_null();
                }
                deserialize_from_string( liquid, liquid_serialized );
                liquid.charges = 1;
                break;
            }
        }

        // Vehicle siphoning is slower than other liquid transfers
        const units::volume volume_per_second = source_type == liquid_source_type::VEHICLE
                                                ? units::from_liter( 0.25F )
                                                : units::from_liter( 4.0F / 6.0F );
        const int charges_per_second = std::max( 1, ccb::domains::items::charges_per_volume( liquid,  volume_per_second ) );
        liquid.charges = std::min( charges_per_second, liquid.charges );
        const int original_charges = liquid.charges;
        if( ccb::domains::items::has_temperature( liquid ) && units::to_joule_per_gram( liquid.specific_energy ) < 0 ) {
            ccb::domains::items::set_item_temperature( liquid,  std::max( get_weather().get_temperature( who.pos_bub() ),
                                                   temperatures::cold ) );
        }

        // 2. Transfer charges.
        const vehicle *veh = nullptr;
        size_t part = 0;
        switch( target_type ) {
            case liquid_target_type::VEHICLE: {
                const optional_vpart_position vp = here.veh_at( here.get_bub( target_pos ) );
                if( target_part_index >= 0 && vp ) {
                    const vpart_reference vpr( vp->vehicle(), target_part_index );
                    veh = &vp->vehicle();
                    part = static_cast<size_t>( target_part_index );
                    if( source_veh &&
                        source_veh->fuel_left( here, liquid.typeId(),
                                               ( veh ? std::function<bool( const vehicle_part & )> { [&]( const vehicle_part & pa )
                {
                    return &veh->part( part ) != &pa;
                    }
                                                                                                   } : return_true<const vehicle_part &> ) ) <= 0 ) {
                        act.set_to_null();
                        return;
                    }
                    ccb::domains::character::pour_into( who,  vpr, liquid );
                } else {
                    throw std::runtime_error( "could not find target vehicle for liquid transfer" );
                }
                break;
            }
            case liquid_target_type::CONTAINER:
                if( !has_target_container ) {
                    throw std::runtime_error( "could not find target container for liquid transfer" );
                }
                ccb::domains::character::pour_into( who,  target_container, liquid, true, true );
                break;
            case liquid_target_type::MAP:
                if( iexamine::has_keg( here.get_bub( target_pos ) ) ) {
                    iexamine::pour_into_keg( here.get_bub( target_pos ), liquid, false );
                } else if( finite_water::can_pour_into( target_pos ) ) {
                    // Store liquid in the shared capacity of a finite water
                    // body or channel; excess stays in the source.
                    finite_water::pour_into_finite_water( target_pos, liquid );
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

        const int removed_charges = original_charges - liquid.charges;
        if( removed_charges == 0 ) {
            // Nothing has been transferred, target must be full.
            act.set_to_null();
            return;
        }

        // 3. Remove charges from source.
        switch( source_type ) {
            case liquid_source_type::VEHICLE:
                if( part_num != -1 ) {
                    const vehicle_part &pt = source_veh->part( part_num );
                    if( pt.is_leaking() && !pt.ammo_remaining() ) {
                        act.set_to_null(); // leaky tank spilled while we were transferring
                        return;
                    }
                    ccb::domains::vehicles::fuel::drain( *(source_veh),  here, part_num, removed_charges );
                    liquid.charges = veh_charges - removed_charges;
                    // If there's no liquid left in this tank we're done, otherwise
                    // update our liquid serialization for the next turn.
                    if( !liquid.charges ) {
                        act.set_to_null();
                    } else {
                        liquid_serialized = ::serialize( liquid );
                    }
                } else {
                    ccb::domains::vehicles::fuel::drain( *(source_veh),  here, liquid.typeId(), removed_charges,
                                       ( veh ? std::function<bool( vehicle_part & )> { [&]( vehicle_part & pa )
                    {
                        return &veh->part( part ) != &pa;
                    }
                                                                                     } : return_true<vehicle_part &> ) );
                }
                break;
            case liquid_source_type::MAP_ITEM:
                on_ground->charges -= removed_charges;
                if( on_ground->charges <= 0 ) {
                    source_stack.erase( on_ground );
                    if( here.ter( src_bub )->has_examine( iexamine::gaspump ) ) {
                        add_msg( _( "With a clang and a shudder, the %s pump goes silent." ),
                                 liquid.type_name( 1 ) );
                    } else if( const furn_id &f = here.furn( src_bub ); f->has_examine( iexamine::fvat_full ) ) {
                        add_msg( _( "You squeeze the last drops of %s from the vat." ),
                                 liquid.type_name( 1 ) );
                        map_stack items_here = here.i_at( src_bub );
                        if( items_here.empty() ) {
                            if( f == furn_f_fvat_wood_full ) {
                                here.furn_set( src_bub, furn_f_fvat_wood_empty );
                            } else {
                                here.furn_set( src_bub, furn_f_fvat_empty );
                            }
                        }
                    } else if( f->has_examine( iexamine::compost_full ) ) {
                        add_msg( _( "You squeeze the last drops of %s from the tank." ),
                                 liquid.type_name( 1 ) );
                        map_stack items_here = here.i_at( src_bub );
                        if( items_here.empty() ) {
                            if( f == furn_f_compost_full ) {
                                here.furn_set( src_bub, furn_f_compost_empty );
                            }
                        }
                    } else if( iexamine::has_keg( src_bub ) ) {
                        add_msg( _( "You squeeze the last drops of %1$s from the %2$s." ),
                                 liquid.type_name( 1 ), here.furnname( src_bub ) );
                    }
                    act.set_to_null();
                }
                break;
            case liquid_source_type::INFINITE_MAP:
                // nothing, the liquid source is infinite
                break;
            case liquid_source_type::FINITE_MAP: {
                bool source_has_liquid = false;
                if( finite_water::withdraw_finite_liquid( source_pos,
                        removed_charges, &source_has_liquid,
                        &finite_body_tiles ) != removed_charges || !source_has_liquid ) {
                    act.set_to_null();
                }
                break;
            }
            case liquid_source_type::MONSTER:
                // liquid source charges handled in monexamine::milk_source
                if( liquid.charges == 0 ) {
                    act.set_to_null();
                }
                break;
        }

        if( removed_charges < original_charges ) {
            // Transferred less than the available charges -> target must be full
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
