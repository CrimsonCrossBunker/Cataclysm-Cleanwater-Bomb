#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_vehicle_leisure.h"

#include <stdexcept>

#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/map/submap.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle_heating.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/liquid_transfer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/game_inventory.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

static const itype_id itype_battery( "battery" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

bool heat_has_pending_choice( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( rt );
    return cs != nullptr && cs->has_pending_choice();
}

bool consume_heat_source( Character &p, map &here, heater &heat_source,
                          const heating_requirements &heating_cost )
{
    if( !heat_source.consume_flag ) {
        return true;
    }
    if( heat_source.pseudo_flag ) {
        const optional_vpart_position vp = here.veh_at( heat_source.vpt );
        if( !vp ) {
            p.add_msg_if_player( _( "You can't find the appliance any more." ) );
            return false;
        }
        const int cost = heating_cost.ammo * heat_source.heating_effect;
        vehicle &veh = vp->vehicle();
        const int available = heat_source.fuel_type == itype_battery ?
                              veh.connected_battery_power_level( here ).first :
                              veh.fuel_left( here, heat_source.fuel_type );
        if( available < cost ) {
            p.add_msg_if_player( _( "The appliance doesn't have enough power." ) );
            return false;
        }
        if( heat_source.fuel_type == itype_battery ) {
            ccb::domains::vehicles::power_grid::discharge_battery( veh, here, cost );
        } else {
            ccb::domains::vehicles::fuel::drain( veh, here, heat_source.fuel_type, cost );
        }
    } else {
        if( !heat_source.loc ) {
            p.add_msg_if_player( _( "You can't find the heater any more." ) );
            return false;
        }
        ccb::domains::items::activation_consume(
            *( heat_source.loc ), heating_cost.ammo, heat_source.loc.pos_bub( here ), &p );
    }
    heat_source.consume_flag = false;
    return true;
}

bool heat_single_target( Character &p, drop_location &ait )
{
    item_location cold_item = ait.first;
    if( !cold_item ) {
        p.add_msg_if_player( _( "Some of the food you selected is gone." ) );
        return true;
    }
    if( cold_item->count_by_charges() ) {
        const int qty = std::min( ait.second, cold_item->charges );
        item copy( *cold_item );
        copy.charges = qty;
        ccb::domains::items::heat_up( copy );
        if( copy.made_of( phase_id::LIQUID ) ) {
            const int before = copy.charges;
            liquid_handler::handle_all_liquid_ref( copy, pickup_range, nullptr, p.world() );
            const int handled = std::max( 0, before - copy.charges );
            if( handled > 0 ) {
                cold_item->charges -= handled;
                ait.second -= handled;
                if( cold_item->charges <= 0 ) {
                    cold_item.remove_item();
                }
            }
            if( heat_has_pending_choice( p.world() ) ) {
                return false;
            }
            if( cold_item && ait.second > 0 ) {
                cold_item->charges -= ait.second;
                if( cold_item->charges <= 0 ) {
                    cold_item.remove_item();
                }
            }
            return true;
        }
        cold_item->charges -= qty;
        if( cold_item->charges <= 0 ) {
            cold_item.remove_item();
        }
        p.i_add_or_drop( copy );
        return true;
    }
    item copy( *cold_item );
    ccb::domains::items::heat_up( copy );
    if( copy.made_of( phase_id::LIQUID ) ) {
        liquid_handler::handle_all_liquid_ref( copy, pickup_range, nullptr, p.world() );
        if( heat_has_pending_choice( p.world() ) ) {
            return false;
        }
        cold_item.remove_item();
        return true;
    }
    ccb::domains::items::heat_up( *( cold_item ) );
    p.i_add_or_drop( *cold_item );
    cold_item.remove_item();
    return true;
}
} // namespace

static const activity_id ACT_CONSUME( "ACT_CONSUME" );
static const skill_id skill_survival( "survival" );

int heat_activity_actor::get_available_heater( Character &p, item_location &loc ) const
{
    const map &here = target_map( p );

    int available_heater = 0;
    if( !ccb::domains::items::has_no_links( *( loc ) ) ) {
        available_heater = ccb::domains::items::link( *( loc ) ).t_veh->connected_battery_power_level(
                               here ).first;
    } else if( !loc->has_flag( flag_USE_UPS ) ) {
        available_heater = loc->ammo_remaining( );
    } else if( loc->has_flag( flag_USE_UPS ) ) {
        available_heater = units::to_kilojoule( ccb::domains::character::available_ups( p ) );
    }
    return available_heater;
}

void heat_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = requirements.time;
    act.moves_left = requirements.time;
}

void heat_activity_actor::do_turn( player_activity &act, Character &p )
{
    map &here = target_map( p );

    // use a hack in use_vehicle_tool vehicle_use.cpp
    // this is to update the heater vehicle part position per-turn
    if( !act.coords.empty() ) {
        heater_data.vpt = act.coords[0];
    }
    std::optional<vpart_position> vp = here.veh_at( heater_data.vpt );
    if( heater_data.pseudo_flag ) {
        if( !vp ) {
            p.add_msg_if_player( _( "You can't find the appliance any more." ) );
            act.set_to_null();
            return;
        }
        vehicle &veh = vp->vehicle();
        const int available = heater_data.fuel_type == itype_battery ?
                              veh.connected_battery_power_level( here ).first :
                              veh.fuel_left( here, heater_data.fuel_type );
        if( available < requirements.ammo * heater_data.heating_effect ) {
            p.add_msg_if_player( _( "You need more energy to heat these items." ) );
            act.set_to_null();
            return;
        }
    } else {
        if( !heater_data.loc ) {
            p.add_msg_if_player( _( "You can't find the heater any more." ) );
            act.set_to_null();
            return;
        }
        if( get_available_heater( p, heater_data.loc ) < requirements.ammo * heater_data.heating_effect ) {
            p.add_msg_if_player( _( "You need more energy to heat these items." ) );
            act.set_to_null();
            return;
        }
    }
    for( drop_location &ait : to_heat ) {
        if( !ait.first ) {
            p.add_msg_if_player( _( "Some of the food you selected is gone." ) );
            act.set_to_null();
            return;
        }
    }
}

void heat_activity_actor::finish( player_activity &act, Character &p )
{
    map &here = target_map( p );

    for( const drop_location &target : to_heat ) {
        if( !target.first ) {
            p.add_msg_if_player( _( "Some of the food you selected is gone." ) );
            act.set_to_null();
            return;
        }
    }

    if( !consume_heat_source( p, here, heater_data, requirements ) ) {
        act.set_to_null();
        return;
    }

    while( !to_heat.empty() ) {
        if( !heat_single_target( p, to_heat.front() ) ) {
            return;
        }
        to_heat.erase( to_heat.begin() );
    }
    act.set_to_null();
    p.add_msg_if_player( m_good, _( "You heated your items." ) );

    p.invalidate_crafting_inventory();
}

void heat_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "to_heat", to_heat );
    jsout.member( "time", requirements.time );
    jsout.member( "ammo", requirements.ammo );
    jsout.member( "heater_data", heater_data );
    jsout.end_object();
}

std::unique_ptr<activity_actor> heat_activity_actor::deserialize( JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    if( data.get_bool( "vehicle_heating", false ) ) {
        // The delegated reader checks the fields of this actor variant.
        data.allow_omitted_members();
        return deserialize_vehicle_heating( jsin );
    }
    heat_activity_actor actor;
    data.read( "to_heat", actor.to_heat );
    data.read( "time", actor.requirements.time );
    data.read( "ammo", actor.requirements.ammo );


    if( data.has_member( "heater_data" ) ) {
        data.read( "heater_data", actor.heater_data );
    } else {
        // Remove after 0.J, migration for heater_data struct
        heater legacy_heater_data;
        data.read( "heating_effect", legacy_heater_data.heating_effect );
        data.read( "loc", legacy_heater_data.loc );
        data.read( "consume_flag", legacy_heater_data.consume_flag );
        data.read( "pseudo_flag", legacy_heater_data.pseudo_flag );
        data.read( "vpt", legacy_heater_data.vpt );
        actor.heater_data = legacy_heater_data;
    }
    return actor.clone();
}

bool fire_start_activity_actor::validate( Character &who )
{
    map &here = target_map( who );
    if( ( operator_id.is_valid() && operator_id != who.getID() ) ||
        !here.inbounds( fire_placement ) || who.pos_abs().z() != fire_placement.z() ||
        rl_dist( who.pos_abs(), fire_placement ) != 1 ||
        !here.has_loaded_submap( here.get_bub( fire_placement ) ) ) {
        return false;
    }
    if( !fire_starter || fire_starter->is_broken() ||
        ( owned_target && !owned_target->matches( here ) ) ) {
        return false;
    }
    if( !owned_target ) {
        owned_target = tool_activity_target::capture( here, fire_placement );
    }
    if( !owned_target->tool_source ) {
        owned_target->tool_source = capture_item_source( who, fire_starter );
    }
    if( resolve_item_source( who, here, *owned_target->tool_source, pickup_range ) != fire_starter ) {
        return false;
    }
    const item *tool = ccb::domains::items::get_usable_item( *( fire_starter ),  "firestarter" );
    const use_function *use = tool ? tool->get_use( "firestarter" ) : nullptr;
    const iuse_actor *fire = use ? use->get_actor_ptr() : nullptr;
    if( !fire || !fire->is_firestarter() ||
        !fire->can_use( who, *tool, &here, here.get_bub( fire_placement ) ).success() ||
        here.get_field( here.get_bub( fire_placement ), fd_fire ) ) {
        return false;
    }
    // Legacy activities bind once to their real carrier and surviving tool.
    // New saves retain the original surface, source UID and operator.
    operator_id = who.getID();
    return true;
}

void fire_start_activity_actor::append_work_tiles( std::vector<tripoint_abs_ms> &tiles ) const
{
    tiles.push_back( fire_placement );
    if( owned_target && owned_target->tool_source && owned_target->tool_source->kind != "carried" ) {
        tiles.push_back( owned_target->tool_source->position );
    }
    if( tinder_source && tinder_source->kind != "carried" ) {
        tiles.push_back( tinder_source->position );
    }
}

void fire_start_activity_actor::start( player_activity &act, Character &who )
{
    if( !validate( who ) ) {
        act.set_to_null();
        return;
    }
    if( selected_tinder ) {
        tinder_source = capture_item_source( who, selected_tinder );
    }
    act.moves_total = initial_moves;
    act.moves_left = initial_moves;
}

void fire_start_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !validate( who ) ) {
        who.cancel_activity();
        return;
    }
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const uint64_t generation = act.identity_generation();
    const auto still_working = [&]() {
        return lifetime && context && who.mind().activity.identity_generation() == generation &&
               who.mind().activity.actor.get() == this;
    };
    const tripoint_bub_ms where = here.get_bub( fire_placement );
    const furn_id furniture = here.furn( where );
    if( !charcoal_kiln::is_idle( furniture ) && !smoking_rack::is_idle( furniture ) &&
        !ccb::domains::maps::is_flammable( here,  where ) ) {
        try_fuel_fire( who, where );
        if( !still_working() ) {
            return;
        }
        if( !validate( who ) || !ccb::domains::maps::is_flammable( here,  where ) ) {
            who.add_msg_if_player( m_info, here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, where ) ||
                                   here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, where ) ?
                                   _( "You can't light a fire on water." ) : _( "There's nothing to light there." ) );
            who.cancel_activity();
            return;
        }
    }

    const item *tool = ccb::domains::items::get_usable_item( *( fire_starter ),  "firestarter" );
    if( tool->has_flag( flag_REQUIRES_TINDER ) && !used_tinder ) {
        if( !tinder_source && !selected_tinder &&
            who.world() != nullptr && &who == who.world()->primary_character() &&
            act.execution() != activity_execution::authoritative ) {
            // Compatibility for an old single-player save that had not yet
            // displayed its tinder picker. New activities select before start.
            item_location tinder;
            ccb::sim::prompts::prompt_item_pick_nearby_into(
                who,
            []( const item_location & loc ) {
                return loc->has_flag( flag_TINDER );
            },
            _( "Select tinder to use for lighting a fire" ),
            pickup_range,
            tinder );
            if( !still_working() ) {
                return;
            }
            selected_tinder = tinder;
            if( tinder ) {
                tinder_source = capture_item_source( who, tinder );
            }
        }
        item_location tinder = tinder_source ?
                               resolve_item_source( who, here, *tinder_source, pickup_range ) : item_location();
        if( !tinder || tinder != selected_tinder || !tinder->has_flag( flag_TINDER ) ||
            tinder->count() <= 0 || !tinder->is_owned_by( who, true ) || tinder == fire_starter ) {
            who.add_msg_if_player( m_info, _( "This item requires tinder to light." ) );
            who.cancel_activity();
            return;
        }
        used_tinder = true;
        if( tinder->count_by_charges() && tinder->charges > 1 ) {
            --tinder->charges;
        } else {
            tinder.remove_item();
        }
        selected_tinder = item_location();
        tinder_source.reset();
    }

    // Selection callbacks may have transformed or replaced the original tool.
    if( !validate( who ) ) {
        who.cancel_activity();
        return;
    }
    tool = ccb::domains::items::get_usable_item( *( fire_starter ),  "firestarter" );
    const iuse_actor *fire = tool->get_use( "firestarter" )->get_actor_ptr();
    const float light = fire->light_mod( &here, who.pos_bub( here ) );
    who.mod_moves( -who.get_moves() );
    act.moves_left -= light * 100;
    if( light < 0.1 ) {
        who.add_msg_if_player( m_bad,
                               _( "There is not enough sunlight to start a fire now.  You stop trying." ) );
        who.cancel_activity();
    }
}

void fire_start_activity_actor::finish( player_activity &act, Character &who )
{
    if( !validate( who ) ) {
        act.set_to_null();
        return;
    }
    map &here = target_map( who );
    const tripoint_bub_ms position = here.get_bub( fire_placement );
    const tool_activity_target target = *owned_target;
    const furn_id f_id = here.furn( position );
    firestarter_actor::start_type kind = firestarter_actor::start_type::FIRE;
    bool ready;
    if( smoking_rack::is_idle( f_id ) ) {
        kind = firestarter_actor::start_type::SMOKER;
        ready = smoking_rack::prepare( who, here, position ) == smoking_rack::preparation::ready;
    } else if( charcoal_kiln::is_idle( f_id ) ) {
        kind = firestarter_actor::start_type::KILN;
        ready = charcoal_kiln::prepare( who, here, position );
    } else {
        ready = ccb::domains::maps::is_flammable( here,  position );
    }
    if( !ready ) {
        act.set_to_null();
        return;
    }
    item_location tool = fire_starter;
    const int skill_gain = potential_skill_gain;
    if( ccb::domains::items::get_usable_item( *( tool ),
            "firestarter" )->has_flag( flag_REQUIRES_TINDER ) && !used_tinder ) {
        act.set_to_null();
        return;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    act.set_to_null();
    const uint64_t generation = act.identity_generation();
    ccb::domains::items::activation_consume( *( tool ),  1, tool.pos_bub( here ), &who );
    if( !lifetime || !context || who.mind().activity.identity_generation() != generation ) {
        return;
    }
    who.practice( skill_survival, skill_gain, 5 );
    if( lifetime && context && who.mind().activity.identity_generation() == generation &&
        target.matches( here ) &&
        who.pos_abs().z() == target.position.z() && rl_dist( who.pos_abs(), target.position ) == 1 ) {
        firestarter_actor::resolve_firestarter_use( &who, &here, position, kind );
    }
}

void fire_start_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "fire_placement", fire_placement );
    jsout.member( "fire_starter", fire_starter );
    jsout.member( "potential_skill_gain", potential_skill_gain );
    jsout.member( "initial_moves", initial_moves );
    jsout.member( "used_tinder", used_tinder );
    jsout.member( "selected_tinder", selected_tinder );
    jsout.member( "tinder_source", tinder_source );
    jsout.member( "operator_id", operator_id );
    jsout.member( "owned_target", owned_target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> fire_start_activity_actor::deserialize( JsonValue &jsin )
{
    fire_start_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "fire_placement", actor.fire_placement );
    data.read( "fire_starter", actor.fire_starter );
    data.read( "potential_skill_gain", actor.potential_skill_gain );
    data.read( "initial_moves", actor.initial_moves );
    data.read( "used_tinder", actor.used_tinder );
    data.read( "selected_tinder", actor.selected_tinder );
    data.read( "tinder_source", actor.tinder_source );
    data.read( "operator_id", actor.operator_id );
    data.read( "owned_target", actor.owned_target );
    return actor.clone();
}

