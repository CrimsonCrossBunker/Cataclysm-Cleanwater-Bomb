#include "activities/activity_actor.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"

#include <cmath>
#include <optional>
#include <stdexcept>

#include "activities/player_activity.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

namespace
{

map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

const furn_str_id furn_f_safe_o( "f_safe_o" );
const quality_id qual_HACK( "HACK" );
const skill_id skill_computer( "computer" );
const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
const ter_str_id ter_t_door_metal_c( "t_door_metal_c" );
const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );

enum class hack_result : int {
    UNABLE,
    FAIL,
    NOTHING,
    SUCCESS
};

enum class hack_type : int {
    SAFE,
    DOOR,
    GAS,
    VEHICLE,
    NONE
};

int hack_level( const Character &who, item_location &tool )
{
    // Quality of 2 is a base electrohack, which results in no modifier
    const int tool_quality_modifier = ccb::domains::items::get_quality( *tool, qual_HACK ) - 2;
    ///\EFFECT_COMPUTER increases success chance of hacking
    // odds go up with int>8, down with int<8
    // 4 int stat is worth 1 computer skill here
    ///\EFFECT_INT increases success chance of hacking
    // tool_quality_modifier may increase or reduce the success chance of hacking
    return std::round(
               ccb::domains::character::get_greater_skill_or_knowledge_level( who, skill_computer ) +
               tool_quality_modifier + static_cast<float>( who.get_int() ) / 2.0f - 8 );
}

hack_result hack_attempt( map &here, Character &who, item_location &tool )
{
    who.practice( skill_computer, 20 );

    // only skilled supergenius never cause short circuits, but the odds are low for people
    // with moderate skills
    const int hack_stddev = 5;
    const int success = std::ceil( normal_roll( who.world(), hack_level( who, tool ), hack_stddev ) );
    if( success < 0 ) {
        who.add_msg_if_player( _( "You cause a short circuit!" ) );
        ccb::domains::items::consume_tool_uses( *tool, 1, here, tool.pos_bub( here ), &who );
        if( success <= -5 ) {
            ccb::domains::items::consume_tool_uses( *tool, 2, here, tool.pos_bub( here ), &who );
        }
        return hack_result::FAIL;
    }
    if( success < 6 ) {
        return hack_result::NOTHING;
    }
    return hack_result::SUCCESS;
}

hack_type get_hack_type( const map &here, const tripoint_bub_ms &examp )
{
    if( const optional_vpart_position vp = here.veh_at( examp ) ) {
        if( vp->vehicle().has_locked_electronic_part_at( here, examp ) ) {
            return hack_type::VEHICLE;
        }
    }
    const furn_t &xfurn_t = here.furn( examp ).obj();
    const ter_t &xter_t = here.ter( examp ).obj();
    if( xter_t.has_examine( iexamine::pay_gas ) || xfurn_t.has_examine( iexamine::pay_gas ) ) {
        return hack_type::GAS;
    }
    if( xter_t.has_examine( "cardreader" ) || xfurn_t.has_examine( "cardreader" ) ) {
        return hack_type::DOOR;
    }
    if( xter_t.has_examine( iexamine::gunsafe_el ) || xfurn_t.has_examine( iexamine::gunsafe_el ) ) {
        return hack_type::SAFE;
    }
    return hack_type::NONE;
}

void finish_hack_success( Character &who, map &here, const tripoint_bub_ms &examp,
                          const hack_type type )
{
    if( type == hack_type::GAS ) {
        int tankUnits;
        fuel_station_fuel_type fuelType;
        const std::optional<tripoint_bub_ms> pTank_ = iexamine::getNearFilledGasTank(
                    here, examp, tankUnits, fuelType );
        if( !pTank_ ) {
            return;
        }
        const int pump = who.world() != nullptr ?
                         who.world()->activity_ui().ags_pay_gas_selected_pump : 0;
        const std::optional<tripoint_bub_ms> pGasPump =
            iexamine::getGasPumpByNumber( here, examp, pump );
        if( pGasPump && iexamine::toPumpFuel( here, *pTank_, *pGasPump, tankUnits ) ) {
            who.add_msg_if_player( _( "You hack the terminal and route all available fuel to your pump!" ) );
            sounds::sound( who.world(), examp, 6, sounds::sound_t::activity,
                           _( "Glug Glug Glug Glug Glug Glug Glug Glug Glug" ), true, "tool", "gaspump" );
        } else {
            who.add_msg_if_player( _( "Nothing happens." ) );
        }
    } else if( type == hack_type::SAFE ) {
        who.add_msg_if_player( m_good, _( "The door on the safe swings open." ) );
        here.furn_set( examp, furn_f_safe_o );
    } else if( type == hack_type::DOOR ) {
        who.add_msg_if_player( _( "You activate the panel!" ) );
        who.add_msg_if_player( m_good, _( "The nearby doors unlock." ) );
        here.ter_set( examp, ter_t_card_reader_broken );
        for( const tripoint_bub_ms &tmp : here.points_in_radius( examp, 3 ) ) {
            if( here.ter( tmp ) == ter_t_door_metal_locked ) {
                here.ter_set( tmp, ter_t_door_metal_c );
            }
        }
    } else if( type == hack_type::VEHICLE ) {
        if( const optional_vpart_position vp = here.veh_at( examp ) ) {
            vehicle &veh = vp->vehicle();
            ccb::domains::vehicles::interaction::unlock( veh );
            sounds::sound( who.world(), examp, 6, sounds::sound_t::electronic_speech,
                           _( "Beep-beep!" ), true, "tool", "lockpick_success" );
            who.add_msg_if_player( m_good,
                                   _( "You bypass the %s's electronic security system, unlocking it!" ),
                                   veh.name );
        }
    }
}

} // namespace

void hacking_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( 5_minutes );
    act.moves_left = to_moves<int>( 5_minutes );
}

void hacking_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms examp = here.get_bub( act.placement );
    const hack_type type = get_hack_type( here, examp );
    switch( hack_attempt( here, who, tool ) ) {
        case hack_result::UNABLE:
            who.add_msg_if_player( _( "You cannot hack this." ) );
            break;
        case hack_result::FAIL:
            // currently all things that can be hacked have equivalent alarm failure states.
            // this may not always be the case with new hackable things.
            if( type == hack_type::VEHICLE ) {
                if( const optional_vpart_position vp = here.veh_at( examp ) ) {
                    vp->vehicle().is_alarm_on =
                        ccb::domains::vehicles::interaction::has_security_working( vp->vehicle(), here );
                }
            }
            if( who.world() != nullptr && who.world()->events() != nullptr ) {
                who.world()->events()->send<event_type::triggers_alarm>( who.getID() );
            }
            sounds::sound( who.world(), who.pos_bub(), MAX_VIEW_DISTANCE, sounds::sound_t::music,
                           _( "an alarm sound!" ), true, "environment", "alarm" );
            break;
        case hack_result::NOTHING:
            who.add_msg_if_player( _( "You fail the hack, but no alarms are triggered." ) );
            break;
        case hack_result::SUCCESS:
            finish_hack_success( who, here, examp, type );
            break;
    }
    act.set_to_null();
}

void hacking_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "tool", tool );
    jsout.end_object();
}

std::unique_ptr<activity_actor> hacking_activity_actor::deserialize( JsonValue &jsin )
{
    hacking_activity_actor actor( {} );
    JsonObject data = jsin.get_object();
    data.read( "tool", actor.tool );
    return actor.clone();
}
