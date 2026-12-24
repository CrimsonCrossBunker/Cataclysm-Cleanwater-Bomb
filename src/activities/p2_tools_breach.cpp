#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"

#include <cmath>
#include <map>
#include <stdexcept>

#include "domains/character/character_action_guard.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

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

static const ammotype ammo_battery( "battery" );
static const itype_id itype_battery( "battery" );
static const quality_id qual_PRY( "PRY" );
static const quality_id qual_PRYING_NAIL( "PRYING_NAIL" );
static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_mechanics( "mechanics" );

static void tool_out_of_charges( Character &who, const std::string &tool_name )
{
    if( who.world() != nullptr && who.world()->controls() != nullptr ?
        who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
        who.add_msg_if_player( m_bad, _( "Your %1$s ran out of charges." ), tool_name );
    } else { // who.is_npc()
        add_msg_if_player_sees( who.world(), who.pos_bub(), _( "%1$s %2$s ran out of charges." ),
                                who.disp_name( false, true ), tool_name );
    }
    who.cancel_activity();
}

void oxytorch_activity_actor::start( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::torch ) ) {
        return;
    }

    const map &here = target_map( who );

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->oxytorch->valid() ) {
            if( !testing ) {
                debugmsg( "%s oxytorch is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        act.moves_total = to_moves<int>( furn_type->oxytorch->duration() );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->oxytorch->valid() ) {
            if( !testing ) {
                debugmsg( "%s oxytorch is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }
        act.moves_total = to_moves<int>( ter_type->oxytorch->duration() );
    } else {
        if( !testing ) {
            debugmsg( "oxytorch activity called on invalid terrain" );
        }
        act.set_to_null();
        return;
    }
    // Fuel-shortage consent belongs to the invoking player's frontend.
    add_msg_debug( debugmode::DF_ACTIVITY, "%s moves_total: %d", act.id().str(), act.moves_total );
    act.moves_left = act.moves_total;
}

void oxytorch_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::torch ) ) {
        return;
    }

    map &here = target_map( who );

    if( ccb::domains::items::ammo_sufficient( *( tool ),  &who ) ) {
        ccb::domains::items::consume_tool_uses( *( tool ),  1, here, tool.pos_bub( here ), &who );
        sfx::play_activity_sound( who.world(), "tool", "oxytorch",
                                  sfx::get_heard_volume( who.world(), target ) );
        if( calendar::once_every( who.world(), 2_turns ) ) {
            sounds::sound( who.world(), target, 10, sounds::sound_t::destructive_activity,
                           _( "hissssssssss!" ) );
        }
    } else {
        tool_out_of_charges( who, tool->tname() );
    }
}

void oxytorch_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_metal_cutting_work( act, who, tool, target, owned_target,
                                      adjacent_tool_action::torch ) ) {
        return;
    }

    map &here = target_map( who );
    const tripoint_bub_ms position = target;
    const activity_data_common *data;
    const character_action_guard lifetime( who );

    if( here.has_furn( position ) ) {
        const furn_id &furn_type = here.furn( position );
        if( !furn_type->oxytorch->valid() ) {
            if( !testing ) {
                debugmsg( "%s oxytorch is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const furn_str_id new_furn = furn_type->oxytorch->result();
        if( !new_furn.is_valid() ) {
            if( !testing ) {
                debugmsg( "oxytorch furniture: %s invalid furniture", new_furn.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*furn_type->oxytorch );
        act.set_to_null();
        here.furn_set( position, new_furn );
        if( !lifetime ) {
            return;
        }
    } else if( const ter_id &ter_type = here.ter( position ); !ter_type->is_null() ) {
        if( !ter_type->oxytorch->valid() ) {
            if( !testing ) {
                debugmsg( "%s oxytorch is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        const ter_str_id new_ter = ter_type->oxytorch->result();
        if( !new_ter.is_valid() ) {
            if( !testing ) {
                debugmsg( "oxytorch terrain: %s invalid terrain", new_ter.str() );
            }
            act.set_to_null();
            return;
        }

        data = static_cast<const activity_data_common *>( &*ter_type->oxytorch );
        act.set_to_null();
        here.ter_set( position, new_ter );
        if( !lifetime ) {
            return;
        }
    } else {
        if( !testing ) {
            debugmsg( "oxytorch activity finished on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    for( const activity_byproduct &byproduct : data->byproducts() ) {
        const int amount = byproduct.roll();
        if( byproduct.item->count_by_charges() ) {
            item byproduct_item( byproduct.item, calendar::now( who.world() ), amount );
            here.add_item_or_charges( position, byproduct_item );
            if( !lifetime ) {
                return;
            }
        } else {
            item byproduct_item( byproduct.item, calendar::now( who.world() ) );
            for( int i = 0; i < amount; ++i ) {
                here.add_item_or_charges( position, byproduct_item );
                if( !lifetime ) {
                    return;
                }
            }
        }
    }

    // 50% chance of starting a fire.
    if( ccb::sim::random::chance( who.world(),  2 ) &&
        ccb::domains::maps::flammable_items_at( here,  position ) ) {
        here.add_field( position, fd_fire, 1, 10_minutes );
    }

    if( !data->message().empty() ) {
        who.add_msg_if_player( m_info, data->message().translated() );
    }

}

void oxytorch_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "tool", tool );
    jsout.member( "owned_target", owned_target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> oxytorch_activity_actor::deserialize( JsonValue &jsin )
{
    oxytorch_activity_actor actor( {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    data.read( "tool", actor.tool );
    data.read( "owned_target", actor.owned_target );
    return actor.clone();
}

bool oxytorch_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const oxytorch_activity_actor &next = static_cast<const oxytorch_activity_actor &>( other );
    return owned_target ? owned_target->matches( target_map( who ) ) && next.owned_target &&
           owned_target->position == next.owned_target->position : target == next.target;
}

void oxytorch_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const oxytorch_activity_actor &next = static_cast<const oxytorch_activity_actor &>( other );
    target = next.target;
    tool = next.tool;
    owned_target = next.owned_target;
}

void reel_cable_activity_actor::bind_owner( Character &who )
{
    owned_cable = capture_item_source( who, cable );
    operator_id = who.getID();
}

void reel_cable_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

void reel_cable_activity_actor::finish( player_activity &act, Character &who )
{
    item_location target = cable;
    if( owned_cable ) {
        target = who.getID() == operator_id ? resolve_item_source( who, target_map( who ), *owned_cable ) :
                 item_location();
    }
    act.set_to_null();
    if( !target || !ccb::domains::items::link_has_state( *( target ),  link_state::needs_reeling ) ) {
        return;
    }
    ccb::domains::items::reset_link( *( target ),  false, &who, -2 );
    who.add_msg_if_player( m_info, _( "You reel in the %s and wind it up." ),
                           ccb::domains::items::link_name( *( target ) ) );
    if( target->has_flag( flag_NO_DROP ) ) {
        target.remove_item();
    } else {
        target.on_contents_changed();
    }
}

void reel_cable_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "cable", cable );
    if( owned_cable ) {
        jsout.member( "owned_cable", *owned_cable );
        jsout.member( "operator", operator_id );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> reel_cable_activity_actor::deserialize( JsonValue &jsin )
{
    reel_cable_activity_actor actor( 0, {} );
    JsonObject data = jsin.get_object();
    data.read( "moves_total", actor.moves_total );
    data.read( "cable", actor.cable );
    data.read( "owned_cable", actor.owned_cable );
    data.read( "operator", actor.operator_id );

    return actor.clone();
}

time_duration prying_activity_actor::prying_time( const activity_data_common &data,
        const item_location &tool, const Character &who )
{
    const pry_data &pdata = data.prying_data();
    if( data.duration() > 1_seconds ) {
        return data.duration();
    }

    int difficulty = pdata.difficulty;
    difficulty -= ccb::domains::items::get_quality( *( tool ),  qual_PRY ) - pdata.prying_level;
    return time_duration::from_seconds(
               /** @ARM_STR speeds up crowbar prying attempts */
               std::max( 5, 2 * ( 4 * difficulty - ccb::domains::character::get_arm_str( who ) ) ) );
}

void prying_activity_actor::start( player_activity &act, Character &who )
{
    map &here = target_map( who );
    start_owned_tool_activity( act, who, tool, here.get_abs( target ), owned_target );
    if( !act ) {
        return;
    }

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", furn_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        prying_nails = furn_type->prying->prying_data().prying_nails;
        act.moves_total = to_moves<int>(
                              prying_time( *furn_type->prying, tool, who ) );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", ter_type.id().str() );
            }
            act.set_to_null();
            return;
        }

        prying_nails = ter_type->prying->prying_data().prying_nails;
        act.moves_total = to_moves<int>(
                              prying_time( *ter_type->prying, tool, who ) );
    } else {
        if( !testing ) {
            debugmsg( "prying activity called on invalid terrain" );
        }
        act.set_to_null();
        return;
    }

    if( prying_nails && !tool->has_quality( qual_PRYING_NAIL ) ) {
        who.add_msg_if_player( _( "You can't use your %1$s to pry up the nails." ), tool->tname() );
        act.set_to_null();
        return;
    }

    add_msg_debug( debugmode::DF_ACTIVITY, "%s moves_total: %d", act.id().str(), act.moves_total );
    act.moves_left = act.moves_total;
}

void prying_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !continue_owned_tool_activity( act, who, tool, owned_target ) ) {
        return;
    }
    map &here = target_map( who );
    if( owned_target ) {
        target = here.get_bub( owned_target->position );
    }

    std::string method = "CROWBAR";

    if( ccb::domains::items::ammo_sufficient( *( tool ),  &who, method ) ) {
        std::map<std::string, int>::const_iterator iter = tool->type->ammo_scale.find( method );
        const int uses = iter == tool->type->ammo_scale.end() ? 1 : iter->second;
        ccb::domains::items::consume_tool_uses( *( tool ),  uses, here, tool.pos_bub( here ), &who );
        if( prying_nails ) {
            sfx::play_activity_sound( who.world(), "tool", "hammer",
                                      sfx::get_heard_volume( who.world(), target ) );
        }
    } else {
        tool_out_of_charges( who, tool->tname() );
    }
}

namespace
{
void emit_prying_outcome( Character &who, map &here, const tripoint_bub_ms &target,
                          const activity_data_common *data )
{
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

    const pry_data &pdata = data->prying_data();
    if( pdata.noisy ) {
        sounds::sound( who.world(), target, 12, sounds::sound_t::combat, _( "crunch!" ), true,
                       "tool", "crowbar" );
    }
    if( pdata.alarm ) {
        if( who.world() != nullptr && who.world()->events() != nullptr ) {
            who.world()->events()->send<event_type::triggers_alarm>( who.getID() );
        }
        sounds::sound( who.world(), who.pos_bub(), 40, sounds::sound_t::alarm,
                       _( "an alarm sound!" ), true, "environment", "alarm" );
    }
    if( !data->message().empty() ) {
        who.add_msg_if_player( m_info, data->message().translated() );
    }
}
} // namespace

void prying_activity_actor::handle_prying( Character &who )
{
    map &here = target_map( who );
    const activity_data_common *data;

    // check if Character passed the difficulty check
    auto difficulty_check = [&]( const activity_data_common & d ) -> bool {
        const pry_data &pdata = d.prying_data();
        const int difficulty = pdata.difficulty -
        ( ccb::domains::items::get_quality( *tool, qual_PRY ) - pdata.prying_level );
        /** @ARM_STR increases chance of prying success */
        const int dice_str = dice( who.world(), 4, ccb::domains::character::get_arm_str( who ) );
        return dice( who.world(), 4, difficulty ) < dice_str;
    };

    auto handle_failure = [&]( const pry_data & pdata ) -> void {
        if( pdata.breakable )
        {
            const int difficulty = pdata.difficulty -
            ( ccb::domains::items::get_quality( *tool, qual_PRY ) - pdata.prying_level );
            /** @EFFECT_MECHANICS reduces chance of breaking when prying */
            const int dice_mech = dice( who.world(), 2,
                                        static_cast<int>( round( who.get_skill_level( skill_mechanics ) ) ) );
            /** @ARM_STR reduces chance of breaking when prying */
            const int dice_str = dice( who.world(), 2, ccb::domains::character::get_arm_str( who ) );
            if( dice( who.world(), 4, difficulty ) > dice_mech + dice_str ) {
                // bash will always succeed
                ccb::domains::maps::bash( here, target, 0, false, true );
            }
        }
        if( !data->prying_data().failure.empty() )
        {
            who.add_msg_if_player( m_info, data->prying_data().failure.translated() );
        }
    };

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", furn_type.id().str() );
            }
            return;
        }
        data = static_cast<const activity_data_common *>( &*furn_type->prying );
        if( !difficulty_check( *furn_type->prying ) ) {
            handle_failure( furn_type->prying->prying_data() );
            return;
        }
        const furn_str_id new_furn = furn_type->prying->result();
        if( !new_furn.is_valid() ) {
            if( !testing ) {
                debugmsg( "prying furniture: %s invalid furniture", new_furn.str() );
            }
            return;
        }
        here.furn_set( target, new_furn );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", ter_type.id().str() );
            }
            return;
        }
        data = static_cast<const activity_data_common *>( &*ter_type->prying );
        if( !difficulty_check( *ter_type->prying ) ) {
            handle_failure( ter_type->prying->prying_data() );
            return;
        }
        const ter_str_id new_ter = ter_type->prying->result();
        if( !new_ter.is_valid() ) {
            if( !testing ) {
                debugmsg( "prying terrain: %s invalid terrain", new_ter.str() );
            }
            return;
        }
        here.ter_set( target, new_ter );
    } else {
        if( !testing ) {
            debugmsg( "prying activity finished on invalid terrain" );
        }
        return;
    }

    emit_prying_outcome( who, here, target, data );
}

void prying_activity_actor::handle_prying_nails( Character &who )
{
    map &here = target_map( who );
    const activity_data_common *data;

    if( here.has_furn( target ) ) {
        const furn_id &furn_type = here.furn( target );
        if( !furn_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", furn_type.id().str() );
            }
            return;
        }

        const furn_str_id new_furn = furn_type->prying->result();
        if( !new_furn.is_valid() ) {
            if( !testing ) {
                debugmsg( "prying furniture: %s invalid furniture", new_furn.str() );
            }
            return;
        }

        data = static_cast<const activity_data_common *>( &*furn_type->prying );
        here.furn_set( target, new_furn );
    } else if( const ter_id &ter_type = here.ter( target ); !ter_type->is_null() ) {
        if( !ter_type->prying->valid() ) {
            if( !testing ) {
                debugmsg( "%s prying is invalid", ter_type.id().str() );
            }
            return;
        }

        const ter_str_id new_ter = ter_type->prying->result();
        if( !new_ter.is_valid() ) {
            if( !testing ) {
                debugmsg( "prying terrain: %s invalid terrain", new_ter.str() );
            }
            return;
        }

        data = static_cast<const activity_data_common *>( &*ter_type->prying );
        here.ter_set( target, new_ter );
    } else {
        if( !testing ) {
            debugmsg( "prying nails activity finished on invalid terrain" );
        }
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

    who.practice( skill_fabrication, 1, 1 );
}

void prying_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_owned_tool_activity( act, who, tool, owned_target ) ) {
        return;
    }
    if( owned_target ) {
        target = target_map( who ).get_bub( owned_target->position );
    }
    act.set_to_null();

    if( prying_nails ) {
        handle_prying_nails( who );
    } else {
        handle_prying( who );
    }
}

bool prying_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const prying_activity_actor &actor = static_cast<const prying_activity_actor &>( other );
    const map &here = target_map( who );
    const tripoint_abs_ms own_position = owned_target ? owned_target->position : here.get_abs( target );
    const tripoint_abs_ms other_position = actor.owned_target ? actor.owned_target->position :
                                           here.get_abs( actor.target );
    return own_position == other_position &&
           ( ( !owned_target && !actor.owned_target ) || tool == actor.tool );
}

void prying_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "target", target );
    jsout.member( "tool", tool );
    jsout.member( "prying_nails", prying_nails );
    jsout.member( "owned_target", owned_target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> prying_activity_actor::deserialize( JsonValue &jsin )
{
    prying_activity_actor actor( {}, {} );
    JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    data.read( "tool", actor.tool );
    data.read( "prying_nails", actor.prying_nails );
    data.read( "owned_target", actor.owned_target );
    return actor.clone();
}

void hand_crank_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void hand_crank_activity_actor::do_turn( player_activity &act, Character &who )
{
    // Hand-crank chargers seem to range from 2 watt (very common easily verified)
    // to 10 watt (suspicious claims from some manufacturers) sustained output.
    // It takes 2.4 minutes to produce 1kj at just slightly under 7 watts (25 kj per hour)
    // time-based instead of speed based because it's a sustained activity
    if( !hand_crank_tool ) {
        act.set_to_null();
        return;
    }
    item &hand_crank_item = *hand_crank_tool;

    int time_to_crank = to_seconds<int>( 144_seconds );
    // Modify for weariness
    time_to_crank /= ccb::domains::character::exertion_adjusted_move_multiplier( who,
                     act.exertion_level() );
    if( calendar::once_every( who.world(), time_duration::from_seconds( time_to_crank ) ) ) {
        if( ccb::domains::items::ammo_capacity( hand_crank_item, ammo_battery, false,
                                                who.world() ) > hand_crank_item.ammo_remaining() ) {
            hand_crank_item.ammo_set( itype_battery, hand_crank_item.ammo_remaining() + 1 );
        } else {
            act.set_to_null();
            ccb::sim::messages::push( who.world(),  m_info, _( "You've charged the battery completely." ) );
        }
    }
    if( who.get_sleepiness() >= sleepiness_levels::DEAD_TIRED ) {
        act.set_to_null();
        ccb::sim::messages::push( who.world(),  m_info, _( "You're too exhausted to keep cranking." ) );
    }
}

void hand_crank_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "hand_crank_tool", hand_crank_tool );
    jsout.end_object();
}

std::unique_ptr<activity_actor> hand_crank_activity_actor::deserialize( JsonValue &jsin )
{
    hand_crank_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "hand_crank_tool", actor.hand_crank_tool );
    return actor.clone();
}

