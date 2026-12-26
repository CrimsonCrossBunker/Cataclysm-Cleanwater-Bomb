#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"

#include "domains/character/character_action_guard.h"
#include <stdexcept>
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "domains/crafting/shearing.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/items/liquid_transfer.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/systems/safe_reference.h"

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

static const efftype_id effect_sheared( "sheared" );
static const efftype_id effect_tied( "tied" );
static const quality_id qual_DIG( "DIG" );
static const quality_id qual_SHEAR( "SHEAR" );
static const ter_str_id ter_t_greenhouse( "t_greenhouse" );
static const ter_str_id ter_t_greenhouse_tilled( "t_greenhouse_tilled" );

void milk_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = total_moves;
    act.moves_left = total_moves;
    next_unit_move = calendar::now( who.world() ) + time_duration::from_moves( moves_per_unit );
}

void milk_activity_actor::do_turn( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms source_pos = here.get_bub( monster_coords );
    monster *source_mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                          who.world()->creatures()->creature_at<monster>( source_pos ) : nullptr;
    if( source_mon == nullptr ) {
        // We might end up here if the creature dies while being milked
        who.add_msg_if_player( m_bad, _( "The udders slip out of your hands." ) );
        act.set_to_null();
        return;
    }

    if( target.dest_opt != LD_NULL ) { // Backward compatibility check 2025-04-29.
        if( calendar::now( who.world() ) >= next_unit_move ) {
            // Add one since we've included that in next_unit_move.
            int units = to_moves<int>( calendar::now( who.world() ) - next_unit_move ) / moves_per_unit + 1;
            next_unit_move += time_duration::from_moves( moves_per_unit );

            auto milked_item = source_mon->ammo.find( source_mon->type->starting_ammo.begin()->first );
            units = std::min( units, milked_item->second );
            item milk( milked_item->first, calendar::now( who.world() ), units );
            ccb::domains::items::set_item_temperature( milk,  units::from_celsius( 38.6 ) );

            if( liquid_handler::handle_liquid( who, milk, target, nullptr, 1, nullptr, nullptr, -1,
                                               source_mon, true ) ) {
                milked_item->second--;
                milked_units += 1;
                if( milked_item->second == 0 ) {
                    who.add_msg_if_player( _( "The %s's udders run dry." ), source_mon->get_name() );
                }
            }
        }
    }
}

void milk_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    map &here = target_map( who );
    const tripoint_bub_ms source_pos = here.get_bub( monster_coords );
    monster *source_mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                          who.world()->creatures()->creature_at<monster>( source_pos ) : nullptr;
    if( source_mon == nullptr ) {
        debugmsg( "could not find source creature for liquid transfer" );
        return;
    }
    // The temporary tie belongs to this activity, even if the milk source or
    // liquid destination became invalid before completion.
    if( milking_tie ) {
        source_mon->remove_effect( effect_tied );
    }
    const itype_id milk_id = source_mon->type->starting_ammo.begin()->first;
    auto milked_item = source_mon->ammo.find( milk_id );
    if( milked_item == source_mon->ammo.end() ) {
        debugmsg( "animal has no milkable ammo type" );
        return;
    }
    int remaining_units = milked_item->second;
    if( milked_item->second <= 0 ) {
        if( milked_units <= 0 ) {
            debugmsg( "started milking but udders are now empty before milking finishes" );
            return;
        }
    } else {
        item milk( milked_item->first, calendar::now( who.world() ), milked_item->second );
        ccb::domains::items::set_item_temperature( milk,  units::from_celsius( 38.6 ) );
        const int before_units = milked_item->second;
        if( liquid_handler::handle_liquid( who, milk, target, nullptr, 1, nullptr, nullptr, -1,
                                           source_mon ) ) {
            milked_item->second = milk.charges > 0 ? milk.charges : 0;
            if( milked_item->second == 0 ) {
                who.add_msg_if_player( _( "The %s's udders run dry." ), source_mon->get_name() );
            }
            if( before_units > milked_item->second ) {
                milked_units += before_units - milked_item->second;
            }
        }
        remaining_units = milked_item->second;
    }
    if( milked_units > 0 ) {
        ccb::sim::scripting::IDomainScriptPort &script_port =
            ccb::sim::scripting::domain_script_port( who.world() );
        if( script_port.has_native_hook( "on_monster_milk" ) ) {
            script_port.dispatch_native_hook( "on_monster_milk", {
                { "character", static_cast<const Character *>( &who ) },
                { "monster", static_cast<const Creature *>( source_mon ) },
                { "item", ccb::sim::scripting::DomainCallbackId{ "item", milk_id.str() } },
                { "amount", milked_units },
                { "remaining", remaining_units }
            } );
        }
    }
}

void milk_activity_actor::canceled( player_activity &, Character &who )
{
    if( !milking_tie ) {
        return;
    }
    const tripoint_bub_ms source_pos = target_map( who ).get_bub( monster_coords );
    monster *source_mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                          who.world()->creatures()->creature_at<monster>( source_pos ) : nullptr;
    if( source_mon ) {
        source_mon->remove_effect( effect_tied );
    }
}

void milk_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "total_moves", total_moves );
    jsout.member( "monster_coords", monster_coords );
    jsout.member( "milking_tie", milking_tie );
    jsout.member( "targer_dest_opt", static_cast<int>( target.dest_opt ) );

    switch( target.dest_opt ) {
        case LD_ITEM:
            jsout.member( "target_item_loc", target.item_loc );
            break;

        case LD_KEG:
            jsout.member( "target_pos", target.pos );
            break;

        case LD_NULL:
        case LD_CONSUME:
        case LD_GROUND:
        case LD_VEH:
            break;
    }
    jsout.member( "moves_per_unit", moves_per_unit );
    jsout.member( "next_unit_move", next_unit_move );
    jsout.member( "milked_units", milked_units );

    jsout.end_object();
}

std::unique_ptr<activity_actor> milk_activity_actor::deserialize( JsonValue &jsin )
{
    milk_activity_actor actor;
    JsonObject data = jsin.get_object();

    data.read( "moves_total", actor.total_moves );
    data.read( "monster_coords", actor.monster_coords );
    // Backward compatibility introduced 2025-04-29.
    // When removing it, there's no need for the 'if' check.
    if( data.read( "milking_tie", actor.milking_tie ) ) {
        int temp;
        data.read( "target_dest_opt", temp );
        actor.target.dest_opt = static_cast<liquid_dest>( temp );

        switch( actor.target.dest_opt ) {
            case LD_ITEM:
                data.read( "target_item_loc", actor.target.item_loc );
                break;

            case LD_KEG:
                data.read( "target_pos", actor.target.pos );
                break;

            case LD_NULL:
            case LD_CONSUME:
            case LD_GROUND:
            case LD_VEH:
                actor.target.dest_opt = LD_NULL;
                break;
        }

        data.read( "moves_per_unit", actor.moves_per_unit );
        data.read( "next_unit_move", actor.next_unit_move );
        data.read( "milked_units", actor.milked_units );
    } else {
        std::string temp;
        data.read( "string_values", temp );
        actor.milking_tie = !temp.empty();
        actor.target.dest_opt = LD_NULL;
        actor.moves_per_unit = 3000;
        actor.next_unit_move = calendar::turn_zero;
    }

    return actor.clone();
}

void shearing_activity_actor::start( player_activity &act, Character &who )
{
    monster *mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                   who.world()->creatures()->creature_at<monster>( mon_coords ) : nullptr;
    if( !mon ) {
        debugmsg( "shearing lost monster when starting" );
        act.set_to_null();
        return;
    }

    std::string pet_name_capitalized = mon->unique_name.empty() ? mon->disp_name( false,
                                       true ) : mon->unique_name;

    if( !ccb::domains::creatures::shearable( *mon ) ) {
        ccb::sim::messages::push( who.world(),  _( "%1$s has nothing %2$s could shear." ),
                                  pet_name_capitalized, who.disp_name() );
        if( shearing_tie ) {
            mon->remove_effect( effect_tied );
        }
        act.set_to_null();
        return;
    }

    const int shearing_quality = who.max_quality( qual_SHEAR );
    if( !( shearing_quality > 0 ) ) {
        if( who.world() != nullptr && &who == who.world()->primary_character() ) {
            ccb::sim::messages::push( who.world(),  m_info, _( "%1$s don't have a shearing tool." ),
                                      who.disp_name( false, true ) );
        } else { // who.is_npc
            // npcs can't shear monsters yet, this is for when they are able to
            add_msg_if_player_sees( who, _( "%1$s doesn't have a shearing tool." ), who.disp_name(),
                                    mon->disp_name() );
        }
        if( shearing_tie ) {
            mon->remove_effect( effect_tied );
        }
        act.set_to_null();
        return;
    }

    const time_duration shearing_time = 30_minutes / shearing_quality;
    add_msg_debug( debugmode::DF_ACT_SHEARING, "shearing_time time = %s",
                   to_string_writable( shearing_time ) );

    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "%1$s start shearing %2$s." ), who.disp_name( false, true ), mon->disp_name() );
    } else { // who.is_npc
        // npcs can't shear monsters yet, this is for when they are able to
        add_msg_if_player_sees( who, _( "%1$s starts shearing %2$s." ), who.disp_name(),
                                mon->disp_name() );
    }

    act.moves_total = to_moves<int>( shearing_time );
    act.moves_left = act.moves_total;
}

void shearing_activity_actor::do_turn( player_activity &, Character &who )
{
    if( !who.has_quality( qual_SHEAR ) ) {
        if( who.world() != nullptr && &who == who.world()->primary_character() ) {
            ccb::sim::messages::push( who.world(),
                                      m_bad,
                                      _( "%1$s don't have a shearing tool anymore." ),
                                      who.disp_name( false, true ) );
        } else {
            add_msg_if_player_sees(
                who,
                _( "%1$s doesn't have a shearing tool anymore." ),
                who.disp_name() );
        }
        who.cancel_activity();
    }
}

void shearing_activity_actor::finish( player_activity &act, Character &who )
{
    monster *mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                   who.world()->creatures()->creature_at<monster>( mon_coords ) : nullptr;
    if( !mon ) {
        debugmsg( "shearing monster at position disappeared" );
        act.set_to_null();
        return;
    }

    const shearing_data &shear_data = mon->type->shearing;
    if( !shear_data.valid() ) {
        debugmsg( "shearing monster does not have shearing_data" );
        if( shearing_tie ) {
            mon->remove_effect( effect_tied );
        }
        act.set_to_null();
        return;
    }

    const std::vector<shearing_roll> shear_roll = shear_data.roll_all( *mon );
    std::vector<ccb::sim::scripting::MonsterDropEntry> drops;
    drops.reserve( shear_roll.size() );
    for( const shearing_roll &roll : shear_roll ) {
        drops.push_back( { roll.result.str(), roll.amount, false } );
    }
    int cooldown_turns = to_turns<int>( calendar::season_length( who.world() ) );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::domain_script_port( who.world() );
    if( script_port.has_native_hook( "on_monster_shear" ) ) {
        const safe_reference<Creature> mon_ref = mon->get_safe_reference();
        const character_action_guard actor_guard( who );
        const ccb::sim::scripting::MonsterShearPlan plan =
            script_port.dispatch_monster_shear( who, *mon, drops, cooldown_turns );
        if( !actor_guard || !mon_ref || mon->is_dead() ) {
            act.set_to_null();
            return;
        }
        if( !plan.allowed ) {
            if( shearing_tie ) {
                mon->remove_effect( effect_tied );
            }
            act.set_to_null();
            return;
        }
        if( plan.drops_replaced ) {
            drops = plan.drops;
        }
        cooldown_turns = plan.cooldown_turns;
    }

    map &mp = target_map( who );

    add_msg_if_player_sees( who,
                            string_format(
                                _( "%1$s finished shearing %2$s and got:" ),
                                who.disp_name( false, true ),
                                mon->unique_name.empty() ? mon->disp_name() : mon->unique_name ) );

    for( const ccb::sim::scripting::MonsterDropEntry &entry : drops ) {
        const itype_id drop_id( entry.item_id );
        if( entry.amount <= 0 || !drop_id.is_valid() ) {
            continue;
        }
        if( drop_id->count_by_charges() ) {
            item shear_item( drop_id, calendar::now( who.world() ), entry.amount );
            mp.add_item_or_charges( who.pos_bub(), shear_item );
            add_msg_if_player_sees( who, shear_item.display_name() );
        } else {
            item shear_item( drop_id, calendar::now( who.world() ) );
            for( int i = 0; i < entry.amount; ++i ) {
                mp.add_item_or_charges( who.pos_bub(), shear_item );
            }
            add_msg_if_player_sees( who,
                                    //~ %1$s - item, %2$d - amount
                                    string_format( _( "%1$s x%2$d" ),
                                                   shear_item.display_name(), entry.amount ) );
        }
    }

    if( cooldown_turns > 0 ) {
        mon->add_effect( effect_sheared, time_duration::from_turns( cooldown_turns ) );
    }
    if( shearing_tie ) {
        mon->remove_effect( effect_tied );
    }

    act.set_to_null();
}

void shearing_activity_actor::canceled( player_activity &, Character &who )
{
    monster *mon = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                   who.world()->creatures()->creature_at<monster>( mon_coords ) : nullptr;
    if( !mon ) {
        return;
    }

    if( shearing_tie ) {
        // free the poor critter
        mon->remove_effect( effect_tied );
    }
}

void shearing_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "mon_coords", mon_coords );
    jsout.member( "shearing_tie", shearing_tie );
    jsout.end_object();
}

std::unique_ptr<activity_actor> shearing_activity_actor::deserialize( JsonValue &jsin )
{
    shearing_activity_actor actor = shearing_activity_actor( {} );

    JsonObject data = jsin.get_object();
    data.read( "mon_coords", actor.mon_coords );
    data.read( "shearing_tie", actor.shearing_tie );
    return actor.clone();
}

bool churn_activity_actor::continue_work( player_activity &act, Character &who )
{
    map &here = target_map( who );
    if( !source ) {
        if( !here.inbounds( act.placement ) ) {
            act.set_to_null();
            return false;
        }
        source = owned_tool_activity_source::capture( who, tool, act.placement );
    }
    const tripoint_bub_ms position = here.get_bub( source->target.position );
    const bool valid = source->target.tool_source ?
                       source->valid( who, tool, adjacent_tool_action::till ) :
                       source->matches( who ) && ccb::domains::character::has_unreserved_quality( who,  qual_DIG, 1 ) &&
                       source->target.position.z() == who.pos_abs().z() &&
                       rl_dist( who.pos_abs(), source->target.position ) <= 1 &&
                       here.has_flag( ter_furn_flag::TFLAG_PLOWABLE, position ) && !here.has_furn( position );
    if( !valid || source->target.position != act.placement ) {
        act.set_to_null();
        return false;
    }
    act.set_execution( activity_execution::authoritative );
    return true;
}

void churn_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = moves;
    act.moves_left = moves;
    continue_work( act, who );
}

bool churn_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const churn_activity_actor &next = static_cast<const churn_activity_actor &>( other );
    return source && next.source && source->operator_id == who.getID() &&
           source->target.position == next.source->target.position &&
           source->target.matches( target_map( who ) ) && tool == next.tool;
}

void churn_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const churn_activity_actor &next = static_cast<const churn_activity_actor &>( other );
    tool = next.tool;
    source = next.source;
}

void churn_activity_actor::do_turn( player_activity &act, Character &who )
{
    continue_work( act, who );
}

void churn_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    const character_action_guard lifetime( who );
    const tripoint_bub_ms position = here.get_bub( source->target.position );
    const bool greenhouse = here.ter( position ).id() == ter_t_greenhouse;
    act.set_to_null();
    here.ter_set( position, greenhouse ? ter_t_greenhouse_tilled.id() :
                  north_america::tilled_soil( here.ter( position ) ) );
    if( lifetime && context ) {
        who.add_msg_if_player( greenhouse ? _( "You finish preparing the greenhouse here." ) :
                               _( "You finish churning up the earth here." ) );
    }
}

void churn_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "tool", tool );
    jsout.member( "source", source );

    jsout.end_object();
}

std::unique_ptr<activity_actor> churn_activity_actor::deserialize( JsonValue &jsin )
{
    churn_activity_actor actor( {}, {} );

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );
    data.read( "tool", actor.tool );
    data.read( "source", actor.source );

    return actor.clone();
}

