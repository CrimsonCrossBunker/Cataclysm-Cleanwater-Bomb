#include "domains/crafting/fireplace.h"

#include "activities/activity_helpers.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/combat/damage.h"
#include "domains/items/flag.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace
{
const bionic_id bio_lighter( "bio_lighter" );
const damage_type_id damage_bash( "bash" );
const field_type_str_id field_fd_fire( "fd_fire" );

const firestarter_actor *firestarter_for( const item_location &tool )
{
    const use_function *use = tool ? tool->type->get_use( "firestarter" ) : nullptr;
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    return actor ? actor->get_firestarter_actor() : nullptr;
}

bool available_fireplace_supply( Character &who, const item_location &loc )
{
    return loc && loc->is_owned_by( who, true ) && can_remove_from_item_pockets( who, loc ) &&
           !activity_helpers::activity_item_reserved_for_other( *loc, who );
}

} // namespace

void fireplace_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "action", static_cast<int>( action ) );
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "tool", tool );
    out.member( "tinder", tinder );
    out.end_object();
}

void fireplace_selection::deserialize( const JsonObject &data )
{
    const int value = data.get_int( "action" );
    if( value < static_cast<int>( fireplace_action::light_with_tool ) ||
        value > static_cast<int>( fireplace_action::extinguish ) ) {
        data.throw_error_at( "action", "Invalid fireplace action" );
    }
    action = static_cast<fireplace_action>( value );
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    data.read( "tool", tool );
    data.read( "tinder", tinder );
}

item_location find_fireplace_firestarter( Character &who, map &here, const tripoint_bub_ms &tile )
{
    if( who.pos_bub( here ) == tile ) {
        return {};
    }
    item_location best;
    const iuse_actor *best_method = nullptr;
    const auto consider = [&]( const item_location & candidate ) {
        const iuse_actor *method = firestarter_for( candidate );
        if( method && ( !best_method || method->firestarter_fast_moves() < best_method->firestarter_fast_moves() ) &&
            !candidate->is_broken() && available_fireplace_supply( who, candidate ) &&
            method->can_use( who, *candidate, &here, tile ).success() ) {
            best = candidate;
            best_method = method;
        }
    };
    for( const item_location &candidate : who.all_items_loc() ) {
        consider( candidate );
    }
    for( const tripoint_bub_ms &pos : ccb::domains::maps::reachable_item_points( here,  who.pos_bub( here ),
            pickup_range, 1, 100 ) ) {
        if( pos != tile && here.has_loaded_submap( pos ) && ccb::domains::maps::accessible_items( here,  pos ) ) {
            for( const item_location &candidate : here.items_with( pos, []( const item & it ) {
            return it.type->can_use( "firestarter" );
            } ) ) {
                consider( candidate );
            }
        }
    }
    return best;
}

bool can_light_fireplace_with_bionic( const Character &who )
{
    return who.has_bionic( bio_lighter ) && ccb::domains::character::enough_power_for( who,  bio_lighter );
}

bool has_fireplace_quencher( Character &who, map &here, const tripoint_bub_ms &tile )
{
    const auto can_bash = []( const item & it ) {
        return !it.has_flag( flag_PSEUDO ) && ccb::domains::items::damage_melee( it,  damage_bash ) > 0;
    };
    for( item *candidate : who.items_with( can_bash ) ) {
        const item_location tool = locate_item_with_parents( item_location( who, candidate ) );
        if( available_fireplace_supply( who, tool ) ) {
            return true;
        }
    }
    for( const tripoint_bub_ms &pos : ccb::domains::maps::reachable_item_points( here,  who.pos_bub( here ),
            pickup_range, 1, 100 ) ) {
        if( pos == tile || !here.has_loaded_submap( pos ) || !ccb::domains::maps::accessible_items( here,  pos ) ) {
            continue;
        }
        for( const item_location &candidate : here.items_with( pos, can_bash ) ) {
            if( available_fireplace_supply( who, candidate ) ) {
                return true;
            }
        }
    }
    return false;
}

bool query_fireplace_ignition( Character &who, map &here, const item_location &tool,
                               fireplace_selection &choice )
{
    const iuse_actor *method = firestarter_for( tool );
    if( !method ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const item_source selected = capture_item_source( who, tool );
    tripoint_bub_ms tile = here.get_bub( choice.target.position );
    item_activation_choices activation;
    if( !method->query_fire_choices( who, *tool, here, tile, activation ) ||
        !lifetime || !context || !tool || who.pos_abs() != choice.origin ||
        here.get_abs( tile ) != choice.target.position || !choice.target.matches( here ) ||
        resolve_item_source( who, here, selected, pickup_range ) != tool ) {
        return false;
    }
    choice.tool = selected;
    choice.tinder = activation.fire_tinder;
    return true;
}

bool execute_fireplace_selection( Character &who, map &here, const fireplace_selection &choice,
                                  activity_execution execution,
                                  std::vector<tripoint_abs_ms> *changed_tiles )
{
    if( who.mind().activity || who.get_moves() <= 0 || who.is_dead_state() || ccb::domains::character::cant_do_mounted( who,  false ) ||
        who.has_effect( efftype_id( "incorporeal" ) ) || who.pos_abs() != choice.origin ||
        choice.target.position.z() != choice.origin.z() || !here.inbounds( choice.target.position ) ||
        !here.inbounds( choice.origin ) || square_dist( choice.origin, choice.target.position ) > 1 ) {
        return false;
    }
    const tripoint_bub_ms tile = here.get_bub( choice.target.position );
    if( !here.has_loaded_submap( tile ) || !here.has_loaded_submap( who.pos_bub( here ) ) ||
        !choice.target.matches( here ) ) {
        return false;
    }
    const bool wood_boiler = has_wood_boiler( here, tile );
    if( !wood_boiler && ( here.veh_at( tile ) ||
                          !( here.has_furn( tile ) ? here.furn( tile )->has_examine( iexamine::fireplace ) :
                             here.ter( tile )->has_examine( iexamine::fireplace ) ) ) ) {
        return false;
    }
    if( choice.action != fireplace_action::light_with_tool && ( choice.tool || choice.tinder ) ) {
        return false;
    }
    if( choice.action == fireplace_action::extinguish ) {
        if( !here.get_field( tile, field_fd_fire ) || !has_fireplace_quencher( who, here, tile ) ) {
            return false;
        }
        here.remove_field( tile, field_fd_fire );
        who.mod_moves( -200 );
        who.add_msg_if_player( m_info, _( "With a few determined moves you put out the fire in the %s." ),
                               wood_boiler ? _( "wood-fired boiler" ) : here.name( tile ) );
        return true;
    }
    if( ccb::domains::maps::has_nearby_fire( here,  tile, 0 ) ) {
        return false;
    }
    if( choice.action == fireplace_action::light_with_bionic ) {
        const character_action_guard lifetime( who );
        if( !lifetime || !can_light_fireplace_with_bionic( who ) ||
            !here.add_field( tile, field_fd_fire, 1 ) ) {
            return false;
        }
        if( lifetime ) {
            ccb::domains::character::mod_power_level( who,  -bio_lighter->power_activate );
            who.mod_moves( -to_moves<int>( 1_seconds ) );
        }
        return true;
    }

    item_location tool = choice.tool ? resolve_item_source( who, here, *choice.tool,
        pickup_range ) : item_location();
    const firestarter_actor *method = firestarter_for( tool );
    if( !method || tool->is_broken() || !available_fireplace_supply( who, tool ) ||
        ( !tool.held_by( who ) && tool.pos_abs() == choice.target.position ) ) {
        return false;
    }
    if( choice.tinder && !available_fireplace_supply( who,
            resolve_item_source( who, here, *choice.tinder, pickup_range ) ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const activity_execution previous = who.mind().activity.execution();
    who.mind().activity.set_execution( execution );
    const on_out_of_scope restore_execution( [&]() {
        if( lifetime && !who.mind().activity ) {
            who.mind().activity.set_execution( previous );
        }
    } );
    item_activation_choices activation;
    activation.fire_target = choice.target;
    activation.fire_tinder = choice.tinder;
    who.add_msg_if_player( _( "You attempt to start a fire with your %s…" ), tool->tname() );
    const auto spent = method->use_with_tool( who, tool, here, tile, activation );
    if( !spent ) {
        return false;
    }
    if( lifetime && context && tool && *spent > 0 ) {
        ccb::domains::items::activation_consume( *(tool),  *spent, tool.pos_bub( here ), &who );
    }
    if( changed_tiles ) {
        for( const auto *supply : {
                 &choice.tool, &choice.tinder
             } ) {
            if( *supply && ( *supply )->kind != "carried" ) {
                changed_tiles->push_back( ( *supply )->position );
            }
        }
    }
    return true;
}
