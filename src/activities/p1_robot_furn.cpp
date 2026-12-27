#include "activities/activity_actor.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_docile( "docile" );
static const efftype_id effect_paid( "paid" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_sensor_stun( "sensor_stun" );
static const efftype_id effect_worked_on( "worked_on" );
static const itype_id
itype_robofac_yrax_trifacet_deactivation_manual( "robofac_yrax_trifacet_deactivation_manual" );
static const mtype_id mon_yrax_trifacet( "mon_yrax_trifacet" );
static const skill_id skill_computer( "computer" );
static const skill_id skill_electronics( "electronics" );
static const skill_id skill_mechanics( "mechanics" );

void disable_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
    monster *critter = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                       who.world()->creatures()->creature_at<monster>( target ) : nullptr;
    if( critter != nullptr ) {
        critter->add_effect( effect_worked_on, 1_turns );
    }
}

void disable_activity_actor::do_turn( player_activity &, Character &who )
{
    monster *const mon_ptr = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                             who.world()->creatures()->creature_at<monster>( target ) : nullptr;
    if( !mon_ptr ) {
        who.add_msg_if_player( _( "The robot has moved somewhere else." ) );
        who.cancel_activity();
        return;
    }

    monster &critter = *mon_ptr;
    if( !can_disable_or_reprogram( critter ) ) {
        // I think recovery from stunned is the only reason this could happen
        who.add_msg_if_player( _( "The %s recovers before you can finish." ), critter.name() );
        who.cancel_activity();
        return;
    }

    critter.add_effect( effect_worked_on, 1_turns );
}

void disable_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );

    // Should never be null as we just checked in do_turn
    if( who.world()->creatures() == nullptr ) {
        act.set_to_null();
        return;
    }
    monster *critter_ptr = who.world()->creatures()->creature_at<monster>( target );
    if( critter_ptr == nullptr ) {
        act.set_to_null();
        return;
    }
    monster &critter = *critter_ptr;

    if( reprogram ) {
        if( critter.has_effect( effect_docile ) ) {
            critter.remove_effect( effect_docile );
            if( ccb::sim::random::chance( who.world(),  3 ) ) {
                ccb::sim::messages::push( who.world(),  _( "The %s hovers momentarily as it surveys the area." ),
                                          critter.name() );
            }
        } else {
            critter.add_effect( effect_docile, 1_turns, true );
            if( ccb::sim::random::chance( who.world(),  3 ) ) {
                ccb::sim::messages::push( who.world(),
                                          _( "The %s lets out a whirring noise and starts to follow you." ),
                                          critter.name() );
            }
        }
    } else {
        here.add_item_or_charges( target, critter.to_item() );
        if( !critter.has_flag( mon_flag_INTERIOR_AMMO ) ) {
            for( std::pair<const itype_id, int> &ammodef : critter.ammo ) {
                if( ammodef.second > 0 ) {
                    here.spawn_item( target.xy(), ammodef.first, 1, ammodef.second, calendar::now( who.world() ) );
                }
            }
        }
        if( who.world() != nullptr && who.world()->creatures() != nullptr ) {
            who.world()->creatures()->remove( critter );
        }
    }

    act.set_to_null();
}

bool disable_activity_actor::can_disable_or_reprogram( const monster &monster )
{
    Character *u = monster.world() != nullptr ? monster.world()->primary_avatar() : nullptr;
    if( u == nullptr ||
        u->get_knowledge_level( skill_electronics ) + u->get_knowledge_level( skill_mechanics ) <= 0 ) {
        return false;
    }

    return ( ( monster.friendly != 0 || monster.has_effect( effect_sensor_stun ) ) &&
             !monster.has_flag( mon_flag_RIDEABLE_MECH ) &&
             !( monster.has_flag( mon_flag_PAY_BOT ) && monster.has_effect( effect_paid ) ) ) &&
           ( !monster.type->revert_to_itype.is_empty() ) &&
           ( u->has_identified( itype_robofac_yrax_trifacet_deactivation_manual ) ||
             monster.type->id != mon_yrax_trifacet );
}

int disable_activity_actor::get_disable_turns( const Character &who )
{
    const float elec_skill = who.get_skill_level( skill_electronics );
    const float mech_skill = who.get_skill_level( skill_mechanics );
    const float time_scale = std::max( elec_skill + mech_skill, 1.0f );
    return 2000 / time_scale;
}

void disable_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "reprogram", reprogram );
    jsout.member( "moves_total", moves_total );
    jsout.end_object();
}

std::unique_ptr<activity_actor> disable_activity_actor::deserialize( JsonValue &jsin )
{
    disable_activity_actor actor = disable_activity_actor();

    JsonObject data = jsin.get_object();

    data.read( "target", actor.target );
    data.read( "reprogram", actor.reprogram );
    data.read( "moves_total", actor.moves_total );

    return actor.clone();
}

void robot_control_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void robot_control_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !controlled_monster_temp_id ) {
        debugmsg( "No monster assigned in ACT_ROBOT_CONTROL" );
        act.set_to_null();
        return;
    }
    const shared_ptr_fast<monster> z =
        ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
        who.world()->creatures()->from_temporary_id( *controlled_monster_temp_id ) :
        shared_ptr_fast<monster>();

    if( !z || !iuse::robotcontrol_can_target( who, *z ) ) {
        who.add_msg_if_player( _( "Target lost.  IFF override failed." ) );
        act.set_to_null();
        return;
    }

    // TODO: Add some kind of chance of getting the target's attention
}

void robot_control_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();

    if( !controlled_monster_temp_id ) {
        debugmsg( "No monster assigned in ACT_ROBOT_CONTROL" );
        return;
    }

    shared_ptr_fast<monster> z =
        ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
        who.world()->creatures()->from_temporary_id( *controlled_monster_temp_id ) :
        shared_ptr_fast<monster>();
    controlled_monster_temp_id.reset();

    if( !z || !iuse::robotcontrol_can_target( who, *z ) ) {
        who.add_msg_if_player( _( "Target lost.  IFF override failed." ) );
        return;
    }

    who.add_msg_if_player( _( "You unleash your override attack on the %s." ), z->name() );

    /** @EFFECT_INT increases chance of successful robot reprogramming, vs difficulty */
    /** @EFFECT_COMPUTER increases chance of successful robot reprogramming, vs difficulty */
    const float computer_skill = who.get_skill_level( skill_computer );
    const float randomized_skill = ccb::sim::random::range( who.world(),  2,
                                   who.get_int() ) + computer_skill;
    float success = computer_skill - 3 * z->type->get_total_difficulty() / randomized_skill;
    if( z->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        success = randomized_skill - ccb::sim::random::range( who.world(),  1, 11 );
    }
    // rideable mechs are not hostile, they have no AI, they do not resist control as much.
    if( success >= 0 ) {
        who.add_msg_if_player( _( "You successfully override the %s's IFF protocols!" ),
                               z->name() );
        z->friendly = -1;
        if( z->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            z->add_effect( effect_pet, 1_turns, true );
        }
    } else if( success >= -2 ) {
        //A near success
        who.add_msg_if_player( _( "The %s short circuits as you attempt to reprogram it!" ), z->name() );
        //damage it a little
        z->apply_damage( &who, bodypart_id( "torso" ), ccb::sim::random::range( who.world(),  1, 10 ) );
        if( z->is_dead() ) {
            who.practice( skill_computer, 10 );
            // Do not do the other effects if the robot died
            return;
        }
        if( ccb::sim::random::chance( who.world(),  3 ) ) {
            who.add_msg_if_player( _( "…and turns friendly!" ) );
            //did the robot became friendly permanently?
            if( ccb::sim::random::chance( who.world(),  3 ) ) {
                //it did
                z->friendly = -1;
            } else {
                // it didn't
                z->friendly = ccb::sim::random::range( who.world(),  5, 40 );
            }
        }
    } else {
        who.add_msg_if_player( _( "…but the robot refuses to acknowledge you as an ally!" ) );
    }
    who.practice( skill_computer, 10 );
}

void robot_control_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "controlled_monster_temp_id", controlled_monster_temp_id );
    jsout.end_object();
}

std::unique_ptr<activity_actor> robot_control_activity_actor::deserialize( JsonValue &jsin )
{
    robot_control_activity_actor actor;

    JsonObject data = jsin.get_object();
    data.read( "controlled_monster_temp_id", actor.controlled_monster_temp_id );

    return actor.clone();
}

namespace
{
bool move_loaded_furniture( Character &who, const tripoint_rel_ms &dp, const bool stairs_move )
{
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_rel_ms old_grab = who.body_state().grab_point;
    const auto position = who.pos_bub() + who.body_state().grab_point;
    optional_vpart_position from = here.veh_at( position );
    if( !from || !from->has_loaded_furniture() ) {
        who.add_msg_if_player( m_warning, _( "The grabbed furniture has been lost." ) );
        who.grab( object_type::NONE );
        return true;
    }
    const int64_t source_vehicle = from->vehicle().uid().get_value();
    const auto destination = position + dp;
    if( who.world() == nullptr ||
        !ccb::domains::game::can_move_furniture( *who.world(), who, destination, dp, stairs_move ) ) {
        who.add_msg_if_player( m_warning, _( "Can't drag to there." ) );
        if( stairs_move ) {
            who.grab( object_type::NONE );
        }
        return true;
    }
    const bool shifting = stairs_move || ( dp.xy() != who.body_state().grab_point.xy() &&
                                           dp.xy() != -who.body_state().grab_point.xy() );
    optional_vpart_position to = here.veh_at( destination );
    const auto tiedown = from->part_with_feature( "FURNITURE_TIEDOWN", true );
    if( !tiedown ) {
        if( stairs_move ) {
            who.grab( object_type::NONE );
        }
        return true;
    }
    if( to ) {
        const auto receiving = to->part_with_feature( "FURNITURE_TIEDOWN", true );
        if( !receiving ) {
            if( stairs_move ) {
                who.grab( object_type::NONE );
            }
            return true;
        }
        item from_base( tiedown->part().get_base() );
        item to_base( receiving->part().get_base() );
        const std::string furniture = from_base.get_var( "tied_down_furniture" );
        ccb::domains::items::remove_var( from_base,  "tied_down_furniture" );
        to_base.set_var( "tied_down_furniture", furniture );
        tiedown->part().set_base( std::move( from_base ) );
        receiving->part().set_base( std::move( to_base ) );
        ccb::domains::vehicles::kinematics::invalidate_mass( to->vehicle() );
    } else {
        tiedown->part().unload_furniture( here, destination );
        if( !lifetime || who.pos_abs() != origin || who.body_state().grab_point != old_grab ) {
            return true;
        }
        who.grab( object_type::FURNITURE, who.body_state().grab_point );
    }
    ccb::domains::character::rebind_grab( who,  here, destination );
    if( vehicle *current = vehicle::find_vehicle_by_uid( here, source_vehicle ) ) {
        ccb::domains::vehicles::kinematics::invalidate_mass( *( current ) );
    }
    if( !lifetime || who.pos_abs() != origin ) {
        return true;
    }
    if( shifting ) {
        const auto offset = who.body_state().grab_point + dp;
        if( std::abs( offset.x() ) < 2 && std::abs( offset.y() ) < 2 && std::abs( offset.z() ) < 2 ) {
            who.body_state().grab_point = offset;
        } else {
            who.grab( object_type::NONE );
        }
    }
    return shifting;
}
} // namespace

bool move_furniture_activity_actor::owns_grab( const Character &who ) const
{
    return operator_id == who.getID() &&
           grab_generation == ccb::domains::character::grab_generation( who ) &&
           source.position == who.pos_abs() + who.body_state().grab_point &&
           who.get_grab_type() == ( source.loaded_furniture ? object_type::FURNITURE_ON_VEHICLE :
                                    object_type::FURNITURE );
}

bool move_furniture_activity_actor::target_valid( const Character &who ) const
{
    map &here = target_map( who );
    if( !owns_grab( who ) || !ccb::domains::character::grab_matches( who,  here ) ||
        origin != who.pos_abs() ||
        !here.inbounds( source.position ) ) {
        return false;
    }
    const tripoint_bub_ms position = here.get_bub( source.position );
    if( !source.loaded_furniture ) {
        return !here.veh_at( position ) && here.furn( position ).id() == source.furniture;
    }
    const optional_vpart_position vp = here.veh_at( position );
    if( !vp || vp->vehicle().uid().get_value() != source.vehicle_id ) {
        return false;
    }
    for( const vpart_reference &part : vp->vehicle().get_avail_parts( "FURNITURE_TIEDOWN" ) ) {
        if( part.pos_abs() == source.position &&
            part.part().get_base().uid().get_value() == source.part_id &&
            part.part().get_base().get_var( "tied_down_furniture" ) == source.furniture.str() ) {
            return true;
        }
    }
    return false;
}

bool move_furniture_activity_actor::bind_target( Character &who )
{
    map &here = target_map( who );
    if( !ccb::domains::character::validate_grab( who,  here ) ) {
        return false;
    }
    if( operator_id != character_id() ) {
        if( grab_generation == 0 ) {
            grab_generation = ccb::domains::character::grab_generation( who );
        }
        return target_valid( who );
    }
    operator_id = who.getID();
    grab_generation = ccb::domains::character::grab_generation( who );
    origin = who.pos_abs();
    source.position = who.pos_abs() + who.body_state().grab_point;
    if( !here.inbounds( source.position ) ) {
        return false;
    }
    const tripoint_bub_ms position = here.get_bub( source.position );
    source.loaded_furniture = who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE;
    if( source.loaded_furniture ) {
        const optional_vpart_position vp = here.veh_at( position );
        const auto tiedown = vp.part_with_feature( "FURNITURE_TIEDOWN", true );
        if( !tiedown ) {
            return false;
        }
        source.vehicle_id = vp->vehicle().uid().get_value();
        source.part_id = tiedown->part().get_base().uid().get_value();
        source.furniture = furn_str_id( tiedown->part().get_base().get_var( "tied_down_furniture" ) );
    } else {
        source.furniture = here.furn( position ).id();
    }
    return source.furniture.is_valid() && !source.furniture.is_null() && target_valid( who );
}

void move_furniture_activity_actor::start( player_activity &act, Character &who )
{
    if( !bind_target( who ) ) {
        if( stairs_move ) {
            who.grab( object_type::NONE );
        }
        act.set_to_null();
        return;
    }
    int moves = 50;
    if( source.loaded_furniture ) {
        if( source.furniture->move_str_req > ccb::domains::character::get_arm_str( who ) ) {
            moves = std::max<int>( 3000, source.furniture->move_str_req * 10 +
                                   std::pow( source.furniture->move_str_req, 2.0 ) * 10 );
        }
    } else if( who.world() != nullptr ) {
        moves = ccb::domains::game::grabbed_furn_move_time( *who.world(), who, dp, stairs_move );
    }
    act.moves_left = moves;
    act.moves_total = moves;
}

void move_furniture_activity_actor::finish( player_activity &act, Character &who )
{
    if( !bind_target( who ) ) {
        if( owns_grab( who ) || stairs_move ) {
            who.grab( object_type::NONE );
        }
        act.set_to_null();
        return;
    }
    const character_action_guard lifetime( who );
    const tripoint_rel_ms step = dp;
    const bool ramp = via_ramp;
    const bool on_stairs = stairs_move;
    const auto decisions = choices;
    const activity_execution execution = act.execution();
    const auto held_destination = source.position + dp;
    const bool stay = source.loaded_furniture ? move_loaded_furniture( who, dp, on_stairs ) :
                      ( who.world() != nullptr &&
                        ccb::domains::game::grabbed_furn_move( *who.world(), who, dp, on_stairs ) );
    if( !lifetime || act.actor.get() != this ) {
        return;
    }
    const uint64_t held_generation = ccb::domains::character::grab_generation( who );
    // Clear before stepping: placement may create hauling or another native
    // activity. Never erase that successor or access this actor after clearing.
    act.set_to_null();
    who.mind().activity.set_execution( execution );
    if( !stay && !on_stairs && who.world() != nullptr ) {
        ccb::domains::game::walk_move( *who.world(), who, who.pos_bub() + step, ramp, true,
                                       decisions ? &*decisions : nullptr );
        if( lifetime && ccb::domains::character::grab_generation( who ) == held_generation &&
            who.get_grab_type() != object_type::NONE ) {
            const auto offset = held_destination - who.pos_abs();
            if( std::abs( offset.x() ) < 2 && std::abs( offset.y() ) < 2 &&
                std::abs( offset.z() ) < 2 ) {
                who.body_state().grab_point = offset;
            }
            if( std::abs( offset.x() ) >= 2 || std::abs( offset.y() ) >= 2 ||
                std::abs( offset.z() ) >= 2 || !ccb::domains::character::grab_matches( who,  target_map( who ) ) ) {
                who.grab( object_type::NONE );
            }
        }
    } else if( on_stairs && lifetime && who.get_grab_type() != object_type::NONE &&
               who.body_state().grab_point.z() != 0 ) {
        who.grab( object_type::NONE );
    }
}

void move_furniture_activity_actor::canceled( player_activity &, Character &who )
{
    if( owns_grab( who ) || stairs_move ) {
        who.add_msg_if_player( m_warning, _( "You let go of the grabbed object." ) );
        who.grab( object_type::NONE );
    }
}

void move_furniture_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "dp", dp );
    out.member( "via_ramp", via_ramp );
    if( stairs_move ) {
        out.member( "stairs_move", stairs_move );
    }
    out.member( "operator", operator_id );
    out.member( "grab_generation", grab_generation );
    out.member( "origin", origin );
    out.member( "source", source );
    if( choices ) {
        out.member( "choices", *choices );
    }
    out.end_object();
}

std::unique_ptr<activity_actor> move_furniture_activity_actor::deserialize( JsonValue &value )
{
    move_furniture_activity_actor actor( tripoint_rel_ms::zero, false );
    const JsonObject data = value.get_object();
    data.read( "dp", actor.dp );
    data.read( "via_ramp", actor.via_ramp );
    data.read( "stairs_move", actor.stairs_move );
    data.read( "operator", actor.operator_id );
    data.read( "grab_generation", actor.grab_generation );
    data.read( "origin", actor.origin );
    data.read( "source", actor.source );
    if( data.has_object( "choices" ) ) {
        actor.choices.emplace();
        data.read( "choices", *actor.choices );
    } else if( data.has_bool( "allow_danger" ) ) {
        actor.choices.emplace();
        actor.choices->allow_danger = data.get_bool( "allow_danger" );
    }
    // Older saves contain only dp/via_ramp. Bind their current held object once,
    // including vehicle-loaded furniture, when the native actor first resumes.
    return actor.clone();
}

