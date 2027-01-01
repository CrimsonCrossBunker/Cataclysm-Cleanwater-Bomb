#include "domains/character/sleep.h"

#include <optional>
#include <string>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_wait_service.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "item.h"
#include "domains/items/item_stack.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/character/char_inventory_ops.h"

namespace
{
const bionic_id bio_soporific( "bio_soporific" );
const efftype_id effect_alarm_clock( "alarm_clock" );
const efftype_id effect_sleep( "sleep" );

bool valid_fixed_wait( time_duration duration, bool alarm, bool watch )
{
    if( alarm ) {
        return duration == 30_minutes ||
               ( duration >= 1_hours && duration <= 9_hours &&
                 duration == 1_hours * to_hours<int>( duration ) );
    }
    return duration == 20_seconds || duration == 1_minutes || duration == 5_minutes ||
           duration == 30_minutes ||
           ( watch && ( duration == 1_hours || duration == 2_hours || duration == 3_hours ||
                        duration == 6_hours ) );
}

int find_character_subtile_part_at( const vehicle &veh, const map &here,
                                    const tripoint_bub_ms &p, const Character *who )
{
    if( who == nullptr || !veh.is_subtile() ) {
        return -1;
    }
    const int psg_part = veh.find_passenger_part( *who );
    if( psg_part < 0 || psg_part >= veh.part_count() ) {
        return -1;
    }
    const vehicle_part &pt = veh.part( psg_part );
    if( pt.removed || pt.is_fake || pt.is_broken() ) {
        return -1;
    }
    if( veh.pos_bub( here ) + pt.precalc[0] != p ) {
        return -1;
    }
    return psg_part;
}

bool item_is_or_contains_sleep_aid( const item &candidate )
{
    if( candidate.has_flag( flag_SLEEP_AID ) ) {
        return true;
    }
    if( !candidate.has_flag( flag_SLEEP_AID_CONTAINER ) ||
        ccb::domains::items::num_item_stacks( candidate ) > 1 ) {
        return false;
    }
    for( const item *it : candidate.all_items_top() ) {
        if( it->has_flag( flag_SLEEP_AID ) ) {
            return true;
        }
    }
    return false;
}

bool find_sleep_aid_in_stack( const item_stack &stack, item &result )
{
    for( const item &candidate : stack ) {
        if( item_is_or_contains_sleep_aid( candidate ) ) {
            result = candidate;
            return true;
        }
    }
    return false;
}

bool try_get_sleep_aid_from_part( vehicle &veh, const vehicle_part &vp, item &result,
                                  bool &checked_any_cargo )
{
    if( vp.removed || vp.is_fake || vp.is_broken() || !vp.info().has_flag( VPFLAG_CARGO ) ) {
        return false;
    }
    checked_any_cargo = true;
    const vehicle_stack vs = veh.get_items( vp );
    return find_sleep_aid_in_stack( vs, result );
}

bool try_get_subtile_sleep_aid( vehicle &veh, const int psg_part, item &result,
                                bool &checked_any_cargo )
{
    const vehicle_part &psg_vp = veh.part( psg_part );
    const tripoint_rel_ms psg_mount = psg_vp.mount_pos3();
    if( try_get_sleep_aid_from_part( veh, psg_vp, result, checked_any_cargo ) ) {
        return true;
    }
    for( const int idx : veh.parts_at_relative( psg_mount, true ) ) {
        if( idx == psg_part ) {
            continue;
        }
        if( try_get_sleep_aid_from_part( veh, veh.part( idx ), result, checked_any_cargo ) ) {
            return true;
        }
    }
    for( const int idx : veh.cargo_parts_at_world_tile( psg_vp.precalc[0], true, false ) ) {
        const vehicle_part &tile_vp = veh.part( idx );
        if( tile_vp.mount_pos3() == psg_mount ) {
            continue;
        }
        if( try_get_sleep_aid_from_part( veh, tile_vp, result, checked_any_cargo ) ) {
            return true;
        }
    }
    return false;
}

bool eval_vehicle_comfort_condition( const map &here, const Character &guy,
                                     const tripoint_bub_ms &p, const std::string &flag )
{
    const optional_vpart_position vp = here.veh_at( p );
    if( !vp || flag.empty() ) {
        return !!vp;
    }
    const vehicle &veh = vp->vehicle();
    const int psg_part = find_character_subtile_part_at( veh, here, p, &guy );
    if( psg_part >= 0 ) {
        return veh.part_with_feature( veh.part( psg_part ).mount_pos3(), flag, true ) >= 0;
    }
    return !!vp.part_with_feature( flag, true );
}

void add_uncomfortable_vehicle_msg( const Character &guy, const map &here,
                                    const optional_vpart_position &vp,
                                    const tripoint_bub_ms &pos, const int comfort )
{
    const vehicle &veh = vp->vehicle();
    const int psg_part = find_character_subtile_part_at( veh, here, pos, &guy );
    if( psg_part >= 0 ) {
        const vehicle_part &pt = veh.part( psg_part );
        const int aisle_idx = veh.part_with_feature( pt.mount_pos3(), VPFLAG_AISLE, true );
        if( aisle_idx >= 0 ) {
            //~ %1$s: vehicle name, %2$s: vehicle part name
            guy.add_msg_if_player(
                m_bad, _( "It's a little hard to get to sleep on this %2$s in %1$s." ),
                veh.disp_name(), veh.part( aisle_idx ).name( false ) );
        } else if( pt.info().has_flag( VPFLAG_BOARDABLE ) && comfort >= -2 ) {
            //~ %1$s: vehicle name, %2$s: vehicle part name
            guy.add_msg_if_player(
                m_bad, _( "It's a little hard to get to sleep on this %2$s in %1$s." ),
                veh.disp_name(), pt.name( false ) );
        } else {
            //~ %1$s: vehicle name
            guy.add_msg_if_player( m_bad, _( "It's hard to get to sleep in %1$s." ),
                                   veh.disp_name() );
        }
        return;
    }
    if( const std::optional<vpart_reference> aisle = vp.part_with_feature( "AISLE", true ) ) {
        //~ %1$s: vehicle name, %2$s: vehicle part name
        guy.add_msg_if_player(
            m_bad, _( "It's a little hard to get to sleep on this %2$s in %1$s." ),
            veh.disp_name(), aisle->part().name( false ) );
    } else {
        //~ %1$s: vehicle name
        guy.add_msg_if_player( m_bad, _( "It's hard to get to sleep in %1$s." ),
                               veh.disp_name() );
    }
}
} // namespace

void wait_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "target", target );
    out.member( "duration", duration );
    out.member( "alarm", alarm );
    out.end_object();
}

void wait_selection::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "target", target, true );
    data.read( "duration", duration, true );
    data.read( "alarm", alarm, true );
}

bool is_wait_activity( std::string_view id )
{
    return id == "ACT_WAIT" || id == "ACT_WAIT_STAMINA" || id == "ACT_WAIT_WEATHER" ||
           id == "ACT_WAIT_FOLLOWERS" || id == "ACT_WAIT_NPC";
}

bool is_rest_activity( std::string_view id )
{
    return id == "ACT_TRY_SLEEP" || is_wait_activity( id );
}

bool can_wait_here( const Character &who, map &here )
{
    const vehicle *veh = controlled_vehicle( who, here );
    return !veh || veh->can_use_rails( here ) ||
           ( !veh->is_flying_in_air() && !veh->is_falling && !veh->velocity &&
             !( veh->cruise_velocity &&
                ( ( veh->is_watercraft() && veh->can_float( here ) ) ||
                  ccb::domains::vehicles::kinematics::sufficient_wheel_config( *( veh ) ) ) ) &&
             !( veh->is_in_water( true ) && !veh->can_float( here ) ) );
}

time_duration wait_time_until( std::string_view target, time_point now,
                               const ccb::sim::WorldRuntime *const world )
{
    const time_point midnight = now - time_past_midnight( now );
    time_point when = midnight;
    if( target == "daylight" ) {
        when = daylight_time( world, now );
    } else if( target == "noon" ) {
        when += 12_hours;
    } else if( target == "night" ) {
        when = night_time( world, now );
    } else if( target != "midnight" ) {
        return 0_turns;
    }
    return ( when > now ? when : when + 1_days ) - now;
}

bool start_wait( Character &who, map &here, const wait_selection &choice,
                 activity_execution execution )
{
    const character_action_guard lifetime( who );
    if( !lifetime || who.is_dead_state() || who.in_sleep_state() || who.mind().activity ||
        who.get_moves() <= 0 || who.pos_abs() != choice.origin || !here.inbounds( choice.origin ) ||
        !can_wait_here( who, here ) || ( choice.alarm &&
                                         !ccb::domains::character::has_alarm_clock( who ) ) ) {
        return false;
    }
    const bool watch = ccb::domains::character::has_watch( who ) || choice.alarm;
    const bool time_of_day_available = who.posz() >= 0 || watch;
    player_activity activity;
    if( !choice.alarm && choice.target == "stamina" && who.get_stamina() < who.get_stamina_max() ) {
        activity = player_activity( wait_stamina_activity_actor() );
    } else if( !choice.alarm && choice.target == "weather" && time_of_day_available ) {
        activity = player_activity( wait_weather_activity_actor() );
    } else if( !choice.alarm && choice.target == "followers" &&
               !wait_followers_activity_actor::get_absent_followers( who ).empty() ) {
        activity = player_activity( wait_followers_activity_actor() );
    } else {
        const bool cancel_alarm = choice.alarm && choice.target == "cancel" &&
                                  who.has_effect( effect_alarm_clock );
        const time_duration duration = choice.target == "duration" &&
                                       valid_fixed_wait( choice.duration, choice.alarm, watch ) ?
                                       choice.duration : time_of_day_available ?
                                       wait_time_until( choice.target, calendar::now( who.world() ), who.world() ) : 0_turns;
        if( !cancel_alarm && duration <= 0_turns ) {
            return false;
        }
        if( choice.alarm ) {
            who.remove_effect( effect_alarm_clock );
            if( !lifetime ) {
                return false;
            }
            if( cancel_alarm ) {
                who.add_msg_if_player( _( "You cancel your alarm." ) );
            } else {
                who.add_effect( effect_alarm_clock, duration );
                if( lifetime ) {
                    who.add_msg_if_player( _( "You set your alarm." ) );
                }
            }
            return static_cast<bool>( lifetime );
        }
        activity = player_activity( wait_activity_actor( duration ) );
    }
    activity.set_execution( execution );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.id() == activity.id();
}

void sleep_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "origin", origin );
    out.member( "alarm_hours", alarm_hours );
    out.member( "save_before_sleep", save_before_sleep );
    out.member( "allow_faction_offense", allow_faction_offense );
    out.end_object();
}

void sleep_selection::deserialize( const JsonObject &data )
{
    data.read( "origin", origin, true );
    data.read( "alarm_hours", alarm_hours, true );
    data.read( "save_before_sleep", save_before_sleep, true );
    data.read( "allow_faction_offense", allow_faction_offense, true );
}

ret_val<void> can_start_sleep( Character &who, map &here )
{
    if( who.is_dead_state() || who.has_effect( effect_sleep ) || who.mind().activity ||
        who.get_moves() <= 0 ) {
        return ret_val<void>::make_failure();
    }
    if( controlled_vehicle( who, here ) ) {
        return ret_val<void>::make_failure( _( "You can't sleep while controlling a vehicle." ) );
    }
    if( who.is_mounted() ) {
        return ret_val<void>::make_failure( _( "You cannot sleep while mounted." ) );
    }
    const tripoint_bub_ms p = who.pos_bub( here );
    if( !here.inbounds( p ) ) {
        return ret_val<void>::make_failure();
    }
    if( !here.veh_at( p ) &&
        ccb::domains::character::get_comfort_data_for( who,  p ).human_or_impossible() ) {
        if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, p ) ) {
            return ret_val<void>::make_failure( _( "You cannot sleep while swimming." ) );
        }
        if( here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) ) {
            return ret_val<void>::make_failure( _( "You cannot sleep while airborne." ) );
        }
    }
    return ret_val<void>::make_success();
}

bool sleep_uses_private_property( const Character &who, const map &here )
{
    const tripoint_bub_ms p = who.pos_bub( here );
    const auto vehicle = here.veh_at( p );
    return ( vehicle && !vehicle->vehicle().is_owned_by( who ) ) ||
           ( here.has_furn( p ) && !here.has_flag( "FREE_TO_EXAMINE", p ) );
}

bool start_sleep( Character &who, map &here, const sleep_selection &choice,
                  activity_execution execution )
{
    ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() : who.world();
    if( wr == nullptr ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto valid = [&]() {
        if( !lifetime || !context || who.pos_abs() != choice.origin ) {
            return false;
        }
        const auto allowed = can_start_sleep( who, here );
        if( !allowed.success() ) {
            if( !allowed.str().empty() ) {
                who.add_msg_if_player( m_info, allowed.str() );
            }
            return false;
        }
        if( choice.alarm_hours != 0 &&
            ( choice.alarm_hours < 3 || choice.alarm_hours > 9 ||
              !ccb::domains::character::has_alarm_clock( who ) ) ) {
            who.add_msg_if_player( m_info, _( "You can't set that alarm." ) );
            return false;
        }
        if( sleep_uses_private_property( who, here ) && !choice.allow_faction_offense ) {
            const std::string warning = ccb::domains::game::local_faction_action_warning( *wr, who, true );
            if( !warning.empty() ) {
                who.add_msg_if_player( m_info, warning );
                return false;
            }
        }
        return true;
    };
    if( !valid() ) {
        return false;
    }
    if( choice.save_before_sleep ) {
        if( &who == &wr->u() ) {
            ccb::domains::game::quicksave( *wr, true );
        } else if( !ccb::domains::game::save( *wr ) ) {
            if( lifetime ) {
                who.add_msg_if_player( m_bad, _( "Saving failed.  You haven't started trying to sleep." ) );
            }
            return false;
        }
        if( !valid() ) {
            return false;
        }
    }
    if( sleep_uses_private_property( who, here ) &&
        !ccb::domains::game::warn_character_maybe_anger_local_faction(
            *wr, who, false, true, choice.allow_faction_offense ) ) {
        return false;
    }
    time_duration duration = 24_hours;
    if( choice.alarm_hours > 0 ) {
        const time_duration alarm = 1_hours * choice.alarm_hours;
        who.add_effect( effect_alarm_clock, alarm );
        if( !lifetime || !context || who.mind().activity || who.pos_abs() != choice.origin ) {
            return false;
        }
        duration = alarm + 1_turns;
    }
    for( item *entry : who.inv_dump() ) {
        if( entry->active && entry->get_use( "musical_instrument" ) != nullptr ) {
            who.add_msg_if_player( _( "You stop playing your %s before trying to sleep." ),
                                   entry->tname() );
            entry->active = false;
        }
    }
    ccb::domains::character::get_comfort_at( who,  who.pos_bub( here ) ).add_try_msgs( who );
    who.add_msg_if_player( _( "You start trying to fall asleep." ) );
    if( ccb::domains::character::has_active_bionic( who,  bio_soporific ) ) {
        who.metabolism().bio_soporific_powered_at_last_sleep_check = ccb::domains::character::has_power(
                    who );
        if( who.metabolism().bio_soporific_powered_at_last_sleep_check ) {
            who.add_msg_if_player( m_good, _( "Your soporific inducer starts working its magic." ) );
        } else {
            who.add_msg_if_player( m_bad, _( "Your soporific inducer doesn't have enough power to operate." ) );
        }
    }
    who.set_moves( 0 );
    player_activity activity{ try_sleep_activity_actor( duration ) };
    activity.set_execution( execution );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.id() == activity.id();
}

namespace io
{
template<> std::string enum_to_string<comfort_data::category>( comfort_data::category data )
{
    switch( data ) {
        case comfort_data::category::terrain:
            return "terrain";
        case comfort_data::category::furniture:
            return "furniture";
        case comfort_data::category::trap:
            return "trap";
        case comfort_data::category::field:
            return "field";
        case comfort_data::category::vehicle:
            return "vehicle";
        case comfort_data::category::character:
            return "character";
        case comfort_data::category::trait:
            return "trait";
        case comfort_data::category::last:
            break;
    }
    cata_fatal( "Invalid comfort_data::category" );
}
} // namespace io

const comfort_data &comfort_data::human()
{
    static const comfort_data human_comfort = []() {
        comfort_data data;
        data.base_comfort = 0;
        data.add_human_comfort = true;
        data.add_sleep_aids = true;
        data.was_loaded = true;
        return data;
    }
    ();
    return human_comfort;
}

int comfort_data::human_comfort_at( const map &here, const tripoint_bub_ms &p,
                                    const Character *who )
{
    const optional_vpart_position vp = here.veh_at( p );
    const furn_id &furn = here.furn( p );
    const trap &trap = here.tr_at( p );

    if( vp ) {
        const vehicle &veh = vp->vehicle();
        const int psg_part = find_character_subtile_part_at( veh, here, p, who );
        if( psg_part >= 0 ) {
            const vehicle_part &pt = veh.part( psg_part );
            if( pt.info().has_flag( VPFLAG_BOARDABLE ) ) {
                return pt.info().comfort;
            }
            const int board_idx = veh.part_with_feature(
                                      pt.mount_pos3(), VPFLAG_BOARDABLE, true );
            return board_idx >= 0 ? veh.part( board_idx ).info().comfort : -here.move_cost( p );
        }
        const std::optional<vpart_reference> board = vp.part_with_feature( "BOARDABLE", true );
        return board ? board->info().comfort : -here.move_cost( p );
    } else if( furn != furn_str_id::NULL_ID() ) {
        return furn->comfort;
    } else if( !trap.is_null() ) {
        return trap.comfort;
    } else {
        return here.ter( p )->comfort - here.move_cost( p );
    }
}

bool comfort_data::try_get_sleep_aid_at( map &here, const tripoint_bub_ms &p, item &result,
        const Character *who )
{
    const optional_vpart_position vp = here.veh_at( p );
    if( vp ) {
        vehicle &veh = vp->vehicle();
        const int psg_part = find_character_subtile_part_at( veh, here, p, who );
        if( psg_part >= 0 ) {
            bool checked_any_cargo = false;
            if( try_get_subtile_sleep_aid( veh, psg_part, result, checked_any_cargo ) ) {
                return true;
            }
            if( checked_any_cargo ) {
                return false;
            }
        } else if( const std::optional<vpart_reference> cargo = vp.cargo() ) {
            const vehicle_stack vs = cargo->items();
            return find_sleep_aid_in_stack( vs, result );
        }
    }

    const map_stack items = here.i_at( p );
    return find_sleep_aid_in_stack( items, result );
}

void comfort_data::deserialize_comfort( const JsonObject &jo, bool was_loaded,
                                        const std::string &name, int &member )
{
    if( !was_loaded ) {
        if( jo.has_int( name ) ) {
            member = jo.get_int( name );
        } else if( jo.has_string( name ) ) {
            const std::string str = jo.get_string( name );
            if( str == "impossible" ) {
                member = COMFORT_IMPOSSIBLE;
            } else if( str == "uncomfortable" ) {
                member = COMFORT_UNCOMFORTABLE;
            } else if( str == "neutral" ) {
                member = COMFORT_NEUTRAL;
            } else if( str == "slightly_comfortable" ) {
                member = COMFORT_SLIGHTLY_COMFORTABLE;
            } else if( str == "sleep_aid" ) {
                member = COMFORT_SLEEP_AID;
            } else if( str == "comfortable" ) {
                member = COMFORT_COMFORTABLE;
            } else if( str == "very_comfortable" ) {
                member = COMFORT_VERY_COMFORTABLE;
            } else {
                jo.throw_error( "invalid comfort level" );
            }
        }
    }
}

bool comfort_data::condition::is_condition_true( const Character &guy,
        const tripoint_bub_ms &p ) const
{
    bool result = false;
    const map *const here_ptr = ( guy.world() != nullptr &&
                                  guy.world()->active_map_context() != nullptr ) ?
                                &guy.world()->current_map() : nullptr;
    switch( ccategory ) {
        case category::terrain:
            if( here_ptr == nullptr ) {
                break;
            }
            if( !id.empty() ) {
                result = ter_id( id ) == here_ptr->ter( p );
            } else if( !flag.empty() ) {
                result = here_ptr->has_flag_ter( flag, p );
            }
            break;
        case category::furniture:
            if( here_ptr == nullptr ) {
                break;
            }
            if( !id.empty() ) {
                result = furn_id( id ) == here_ptr->furn( p );
            } else if( !flag.empty() ) {
                result = here_ptr->has_flag_furn( flag, p );
            }
            break;
        case category::trap:
            if( here_ptr != nullptr ) {
                result = trap_id( id ) == here_ptr->tr_at( p ).id;
            }
            break;
        case category::field:
            if( here_ptr != nullptr ) {
                result = here_ptr->get_field_intensity( p, field_type_id( id ) ) >= intensity;
            }
            break;
        case category::vehicle:
            if( here_ptr != nullptr ) {
                result = eval_vehicle_comfort_condition( *here_ptr, guy, p, flag );
            }
            break;
        case category::character:
            result = guy.has_flag( json_character_flag( flag ) );
            break;
        case category::trait:
            if( active ) {
                result = guy.has_active_mutation( trait_id( id ) );
            } else {
                result = guy.has_trait( trait_id( id ) );
            }
            break;
        case category::last:
            break;
    }
    return result != invert;
}

void comfort_data::condition::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "type", ccategory );
    switch( ccategory ) {
        case category::terrain:
        case category::furniture:
            optional( jo, false, "id", id );
            optional( jo, false, "flag", flag );
            break;
        case category::trap:
            mandatory( jo, false, "id", id );
            break;
        case category::field:
            mandatory( jo, false, "id", id );
            optional( jo, false, "intensity", intensity, 1 );
            break;
        case category::vehicle:
            optional( jo, false, "flag", flag );
            break;
        case category::character:
            mandatory( jo, false, "flag", flag );
            break;
        case category::trait:
            mandatory( jo, false, "id", id );
            optional( jo, false, "active", active );
            break;
        case category::last:
            break;
    }
    optional( jo, false, "invert", invert );
}

void comfort_data::message::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "text", text );
    optional( jo, false, "rating", type );
}

void comfort_data::response::add_try_msgs( const Character &guy ) const
{
    const message &msg_try = data->msg_try;
    if( !msg_try.text.empty() ) {
        guy.add_msg_if_player( msg_try.type, msg_try.text );
    }

    const message &msg_hint = data->msg_hint;
    if( !msg_hint.text.empty() ) {
        guy.add_msg_if_player( msg_hint.type, msg_hint.text );
    }

    if( !sleep_aid.empty() ) {
        //~ %s: item name
        guy.add_msg_if_player( m_info, _( "You use your %s for comfort." ), sleep_aid );
    }

    if( comfort > COMFORT_NEUTRAL ) {
        guy.add_msg_if_player( m_good, _( "This is a comfortable place to sleep." ) );
    } else if( guy.world() == nullptr || guy.world()->active_map_context() == nullptr ) {
        if( comfort >= -2 ) {
            guy.add_msg_if_player( m_bad, _( "It's a little hard to get to sleep here." ) );
        } else {
            guy.add_msg_if_player( m_bad, _( "It's hard to get to sleep here." ) );
        }
    } else {
        const map &here = guy.world()->current_map();
        if( const optional_vpart_position &vp = here.veh_at( last_position ) ) {
            add_uncomfortable_vehicle_msg( guy, here, vp, last_position, comfort );
        } else {
            std::string name;
            const furn_id &furn = here.furn( last_position );
            const trap &trap = here.tr_at( last_position );
            const ter_id &ter = here.ter( last_position );
            if( furn != furn_str_id::NULL_ID() ) {
                name = furn->name();
            } else if( !trap.is_null() ) {
                name = trap.name();
            } else {
                name = ter->name();
            }
            if( comfort >= -2 ) {
                //~ %s: terrain/furniture/trap name
                guy.add_msg_if_player( m_bad, _( "It's a little hard to get to sleep on this %s." ), name );
            } else {
                //~ %s: terrain/furniture/trap name
                guy.add_msg_if_player( m_bad, _( "It's hard to get to sleep on this %s." ), name );
            }
        }
    }
}

void comfort_data::response::add_sleep_msgs( const Character &guy ) const
{
    const message &msg_sleep = data->msg_sleep;
    if( !msg_sleep.text.empty() ) {
        guy.add_msg_if_player( msg_sleep.type, msg_sleep.text );
    }
}

bool comfort_data::human_or_impossible() const
{
    return this == &human() || base_comfort == COMFORT_IMPOSSIBLE;
}

// The logic isn't intuitive at all, but it works. Conditions are ORed together if `conditions_or`
// is true and ANDed together if it's false. Somehow.
bool comfort_data::are_conditions_true( const Character &guy, const tripoint_bub_ms &p ) const
{
    for( const condition &cond : conditions ) {
        const bool passed = cond.is_condition_true( guy, p );
        if( conditions_or == passed ) {
            return conditions_or;
        }
    }
    return !conditions_or;
}

comfort_data::response comfort_data::get_comfort_at( const Character &guy, const tripoint_bub_ms &p,
        const time_point &now ) const
{
    if( guy.world() != nullptr && guy.world()->active_map_context() != nullptr ) {
        return get_comfort_at( guy.world()->current_map(), p, now, &guy );
    }
    response result;
    result.data = this;
    result.comfort = base_comfort;
    result.last_position = p;
    result.last_time = now;
    return result;
}

comfort_data::response comfort_data::get_comfort_at( map &here, const tripoint_bub_ms &p,
        const time_point &now, const Character *who ) const
{
    response result;
    result.data = this;
    result.comfort = base_comfort;
    const int hc = human_comfort_at( here, p, who );
    if( use_better_comfort && hc > base_comfort ) {
        result.comfort = hc;
    } else if( add_human_comfort ) {
        result.comfort += hc;
    }
    item sleep_aid;
    if( add_sleep_aids && try_get_sleep_aid_at( here, p, sleep_aid, who ) ) {
        result.comfort += COMFORT_SLEEP_AID;
        result.sleep_aid = sleep_aid.tname();
    }
    result.last_position = p;
    result.last_time = now;
    return result;
}

void comfort_data::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "conditions", conditions );
    optional( jo, was_loaded, "conditions_any", conditions_or );
    deserialize_comfort( jo, was_loaded, "comfort", base_comfort );
    optional( jo, was_loaded, "add_human_comfort", add_human_comfort );
    optional( jo, was_loaded, "use_better_comfort", use_better_comfort );
    optional( jo, was_loaded, "add_sleep_aids", add_sleep_aids );
    optional( jo, was_loaded, "msg_try", msg_try );
    optional( jo, was_loaded, "msg_hint", msg_hint );
    optional( jo, was_loaded, "msg_sleep", msg_sleep );
    was_loaded = true;
}
