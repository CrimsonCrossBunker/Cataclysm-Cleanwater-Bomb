#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "sim/world/choice_session.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "character.h"
#include "player_control.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"

static const ammotype ammo_battery( "battery" );
static const efftype_id effect_docile( "docile" );
static const itype_id itype_barometer( "barometer" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_geiger_on( "geiger_on" );
static const itype_id itype_hygrometer( "hygrometer" );
static const itype_id
itype_mws_advanced_weather_sensor_array( "mws_advanced_weather_sensor_array" );
static const itype_id itype_mws_weather_sensor_array( "mws_weather_sensor_array" );
static const itype_id itype_thermometer( "thermometer" );
static const itype_id itype_weather_reader( "weather_reader" );
static const mtype_id mon_hologram( "mon_hologram" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );


std::optional<int> iuse::geiger( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "Your %s fails to react." ), it->tname() );
        return std::nullopt;
    }

    map &here = target_map( p );

    const std::string title = _( "Geiger counter:" );
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "scan_person", _( "Scan yourself or other person" ), true },
        { "scan_ground", _( "Scan the ground" ), true },
        { "continuous", _( "Turn continuous scan on" ), true },
    };
    const ccb::protocol::ChoiceAnswer *const geiger_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        ccb::protocol::ChoiceSpec::select_one( "iuse::geiger", title, std::move( options ) ) );
    const int ch = ( geiger_ans && !geiger_ans->cancelled && geiger_ans->selected_index )
                   ? *geiger_ans->selected_index : -1;
    creature_tracker &creatures = ( *( p->world() != nullptr &&
                                       p->world()->creatures() != nullptr ? p->world()->creatures() : g->runtime().creatures() ) );
    switch( ch ) {
        case 0: {
            std::vector<ccb::protocol::ChoiceOption> scan_hints;
            for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
                if( creatures.creature_at<Character>( cand ) != nullptr ) {
                    const tripoint_abs_ms abs_c = here.get_abs( cand );
                    const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
                    scan_hints.push_back( { cid, cid, true } );
                }
            }
            if( scan_hints.empty() ) {
                p->add_msg_if_player( m_info, _( "There is no one to scan nearby." ) );
                return std::nullopt;
            }
            const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
                ccb::protocol::ChoiceSpec::target_coord(
                    "iuse::geiger_scan", _( "Scan whom?" ), std::move( scan_hints ) ) );
            if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
                return std::nullopt;
            }
            const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
                pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );
            if( pnt == p->pos_bub() ) {
                p->add_msg_if_player( m_info, _( "Your radiation level: %d mSv (%d mSv from items)" ), p->get_rad(),
                                      static_cast<int>( ccb::domains::character::get_leak_level( *(p) ) ) );
                break;
            }
            if( npc *const person_ = creatures.creature_at<npc>( pnt ) ) {
                npc &person = *person_;
                p->add_msg_if_player( m_info, _( "%s's radiation level: %d mSv (%d mSv from items)" ),
                                      person.get_name(), person.get_rad(),
                                      static_cast<int>( ccb::domains::character::get_leak_level( person ) ) );
            }
            break;
        }
        case 1:
            p->add_msg_if_player( m_info, _( "The ground's radiation level: %d mSv/h" ),
                                  ccb::domains::maps::get_radiation( here,  p->pos_bub() ) );
            break;
        case 2:
            p->add_msg_if_player( _( "The geiger counter's scan LED turns on." ) );
            it->convert( itype_geiger_on, p ).active = true;
            break;
        default:
            return std::nullopt;
    }
    p->mod_moves( -100 );

    return 1;
}

std::optional<int> iuse::geiger_active( Character *p, item *it, const tripoint_bub_ms &pos )
{
    bool activation_success = ccb::domains::items::activation_success( *( it ),
                              ( p != nullptr ? p->world() : nullptr ) );

    const int rads = ccb::domains::maps::get_radiation( target_map( p ),  pos );
    if( rads == 0 && activation_success ) {
        return 0;
    }
    std::string description = rads > 50 ? _( "buzzing" ) :
                              rads > 25 ? _( "rapid clicking" ) : _( "clicking" );

    // Soundpack variants are stable internal identifiers and must not be translated.
    const std::string sound_var = rads > 50 ? "geiger_high" :
                                  rads > 25 ? "geiger_medium" : "geiger_low";

    if( !activation_success ) {
        sounds::sound( pos, 6, sounds::sound_t::alarm, _( "distorted buzz-clicking" ), true, "tool",
                       sound_var );
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The %s produces a distorted buzz-clicking noise." ), it->tname() );
        return std::nullopt;
    }

    sounds::sound( pos, 6, sounds::sound_t::alarm, description, true, "tool", sound_var );
    if( !ccb::domains::character::can_hear( ( ( p != nullptr &&
            p->world() != nullptr ) ? p->world()->u() : g->runtime().u() ),  pos, 6 ) ) {
        // can not hear it, but may have alarmed other creatures
        return 0;
    }
    if( rads > 50 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The geiger counter buzzes intensely." ) );
    } else if( rads > 35 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The geiger counter clicks wildly." ) );
    } else if( rads > 25 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The geiger counter clicks rapidly." ) );
    } else if( rads > 15 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The geiger counter clicks steadily." ) );
    } else if( rads > 8 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_warning,
                                  _( "The geiger counter clicks slowly." ) );
    } else if( rads > 4 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                  _( "The geiger counter clicks intermittently." ) );
    } else {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                  _( "The geiger counter clicks once." ) );
    }
    return 0;
}

std::optional<int> iuse::solarpack( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !p ) {
        debugmsg( "%s called action solarpack that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }
    const bionic_id rem_bid = ccb::domains::character::get_remote_fueled_bionic( *(p) );
    if( rem_bid.is_empty() ) {  // Cable CBM required
        p->add_msg_if_player(
            _( "You have no cable charging system to plug it into, so you leave it alone." ) );
        return std::nullopt;
    } else if( !ccb::domains::character::has_active_bionic( *(p),  rem_bid ) ) {  // when OFF it takes no effect
        p->add_msg_if_player( _( "Activate your cable charging system to take advantage of it." ) );
    }

    if( it->is_armor() && !p->is_worn( *it ) ) {
        p->add_msg_if_player( m_neutral, _( "You need to wear the %1$s before you can unfold it." ),
                              it->tname() );
        return std::nullopt;
    }
    // no doubled sources of power
    if( p->worn_with_flag( flag_SOLARPACK_ON ) ) {
        p->add_msg_if_player( m_neutral, _( "You can't use the %1$s with another of its kind." ),
                              it->tname() );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You try to unfold your %s, but it keeps falling back to its folded configuration." ),
                              it->tname() );
        return std::nullopt;
    }

    p->add_msg_if_player(
        _( "You unfold the solar array from the pack.  You still need to connect it with a cable." ) );

    it->convert( itype_id( it->typeId().str() + "_on" ), p );
    return 0;
}

std::optional<int> iuse::solarpack_off( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    if( !p ) {
        debugmsg( "%s called action solarpack_off that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You try to fold your %s into the pack, but it keeps falling out." ),
                              it->tname() );
        return std::nullopt;
    }

    if( !p->is_worn( *it ) ) {  // folding when not worn
        p->add_msg_if_player( _( "You fold your portable solar array into the pack." ) );
    } else {
        p->add_msg_if_player( _( "You unplug your portable solar array, and fold it into the pack." ) );
    }

    it->erase_var( "cable" );

    // 3 = "_on"
    it->convert( itype_id( it->typeId().str().substr( 0,
            it->typeId().str().size() - 3 ) ), p ).active = false;
    ccb::domains::character::process_items( *(p),  &here ); // Process carried items to disconnect any connected cables
    return 0;
}

std::optional<int> iuse::hand_crank( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        // Long action
        return std::nullopt;
    }
    if( p->is_underwater() ) {
        p->add_msg_if_player( m_info, _( "It's not waterproof enough to work underwater." ) );
        return std::nullopt;
    }
    if( p->get_sleepiness() >= sleepiness_levels::DEAD_TIRED ) {
        p->add_msg_if_player( m_info, _( "You're too exhausted to keep cranking." ) );
        return std::nullopt;
    }
    item *magazine = ccb::domains::items::magazine_current( *(it) );
    if( magazine && magazine->has_flag( flag_RECHARGE ) ) {
        if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
            p->add_msg_if_player( m_bad,
                                  _( "You try to use your %s, but the handle detached, so you reattach it." ), it->tname() );
            return std::nullopt;
        }
        if( ccb::domains::items::ammo_capacity( *(it),  ammo_battery ) > it->ammo_remaining( ) ) {
            p->add_msg_if_player( _( "You start cranking the %s to charge its %s." ), it->tname(),
                                  ccb::domains::items::magazine_current( *(it) )->tname() );
            // 1 day is an upper bound; expectation is it runs until the player is too tired.
            p->assign_activity( hand_crank_activity_actor( 1_days, item_location( *p, it ) ) );
        } else {
            p->add_msg_if_player( _( "You could use the %s to charge its %s, but it's already charged." ),
                                  it->tname(), magazine->tname() );
        }
    } else {
        p->add_msg_if_player( m_info, _( "You need a rechargeable battery cell to charge." ) );
    }
    return 0;
}

std::optional<int> iuse::weather_tool( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    weather_manager &weather = ( *( p->world() != nullptr &&
                                    p->world()->weather() != nullptr ? p->world()->weather() : g->runtime().weather() ) );
    const w_point weatherPoint = *weather.weather_precise;

    /* Possibly used twice. Worth spending the time to precalculate. */
    const units::temperature player_local_temp = weather.get_temperature( p->pos_bub() );
    const float sun_irrad = sun_irradiance( calendar::now( p->world() ) );

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "The %s doesn't seem to work.  Try again." ),
                              it->tname() );
        return std::nullopt;
    }

    if( it->typeId() == itype_weather_reader ) {
        p->add_msg_if_player( m_neutral, _( "The system displays a snapshot of atmospheric data:" ),
                              it->tname() );
    }
    if( it->has_flag( flag_THERMOMETER ) ) {
        std::string temperature_str;
        if( here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, p->pos_bub() ) ||
            here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, p->pos_bub() ) ) {
            temperature_str = print_temperature( ( *( p->world() != nullptr &&
                                                   p->world()->weather() != nullptr ? p->world()->weather() :
                                                   g->runtime().weather() ) ).get_cur_weather_gen().get_water_temperature(
                                                           calendar::now( p->world() != nullptr ? p->world() : here.world() ) ) );
        } else {
            temperature_str = print_temperature( player_local_temp );
        }
        if( it->typeId() == itype_thermometer ) {
            p->add_msg_if_player( m_neutral, _( "The %1$s reads %2$s." ), it->tname(),
                                  temperature_str );
        } else {
            p->add_msg_if_player(
                m_neutral, _( "Temperature: %s." ), temperature_str );
        }
    }
    if( it->has_flag( flag_HYGROMETER ) ) {
        if( it->typeId() == itype_hygrometer ) {
            p->add_msg_if_player(
                m_neutral, _( "The %1$s reads %2$s." ), it->tname(),
                print_humidity( get_local_humidity( weatherPoint.humidity, ( *( p->world() != nullptr &&
                        p->world()->weather() != nullptr ? p->world()->weather() : g->runtime().weather() ) ).weather_id,
                                                    g->is_sheltered( p->pos_bub() ) ) ) );
        } else {
            p->add_msg_if_player(
                m_neutral, _( "Relative Humidity: %s." ),
                print_humidity( get_local_humidity( weatherPoint.humidity, ( *( p->world() != nullptr &&
                        p->world()->weather() != nullptr ? p->world()->weather() : g->runtime().weather() ) ).weather_id,
                                                    g->is_sheltered( p->pos_bub() ) ) ) );
        }
    }
    if( it->has_flag( flag_BAROMETER ) ) {
        if( it->typeId() == itype_barometer ) {
            p->add_msg_if_player(
                m_neutral, _( "The %1$s reads %2$s." ), it->tname(),
                print_pressure( static_cast<int>( weatherPoint.pressure ) ) );
        } else {
            p->add_msg_if_player( m_neutral, _( "Pressure: %s." ),
                                  print_pressure( static_cast<int>( weatherPoint.pressure ) ) );
        }
    }

    if( ( it->typeId() == itype_weather_reader ) ||
        ( it->typeId() == itype_mws_weather_sensor_array ) ||
        ( it->typeId() == itype_mws_advanced_weather_sensor_array ) ) {
        int vehwindspeed = 0;
        if( optional_vpart_position vp = here.veh_at( p->pos_bub() ) ) {
            vehwindspeed = std::abs( vp->vehicle().velocity / 100 ); // For mph
        }
        overmapbuffer &omb = ( p && p->world() && p->world()->overmaps() )
                             ? *p->world()->overmaps()
                             : ( ( here.world() && here.world()->overmaps() )
                                 ? *here.world()->overmaps()
                                 : *g->runtime().overmaps() );
        const oter_id &cur_om_ter = omb.ter( p->pos_abs_omt() );
        const int windpower = get_local_windpower( weather.windspeed + vehwindspeed, cur_om_ter,
            p->pos_abs(), weather.winddirection, g->is_sheltered( p->pos_bub() ) );

        p->add_msg_if_player( m_neutral, _( "Wind Speed: %.1f %s." ),
                              convert_velocity( windpower * 100, VU_WIND ),
                              velocity_units( VU_WIND ) );
        p->add_msg_if_player(
            m_neutral, _( "Feels Like: %s." ),
            print_temperature( player_local_temp + get_local_windchill( weatherPoint.temperature,
                    weatherPoint.humidity, windpower ) ) );
        std::string dirstring = get_dirstring( weather.winddirection );
        p->add_msg_if_player( m_neutral, _( "Wind Direction: From the %s." ), dirstring );
    }
    if( it->typeId() == itype_mws_advanced_weather_sensor_array ) {
        p->add_msg_if_player( m_neutral, _( "Ambient radiation: %d mSv/h." ),
                              ccb::domains::maps::get_radiation( here,  p->pos_bub() ) );
        p->add_msg_if_player( m_neutral,
                              _( "Irradiance: %.1f." ), sun_irrad );
    }
    return 1; //TODO check
}

std::optional<int> iuse::sextant( Character *p, item *it, const tripoint_bub_ms &pos )
{
    const std::pair<units::angle, units::angle> sun_position = sun_azimuth_altitude( calendar::now(
                p->world() ) );
    const float altitude = to_degrees( sun_position.second );

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "Your %s gets stuck, so you try to address that." ), it->tname() );
        return std::nullopt;
    }

    if( debug_mode ) {
        // Debug mode always shows all sun angles
        const float azimuth = to_degrees( sun_position.first );
        p->add_msg_if_player( m_neutral, "Sun altitude %.1f°, azimuth %.1f°", altitude, azimuth );
    } else if( g->is_sheltered( pos ) ) {
        p->add_msg_if_player( m_neutral, _( "You can't see the Sun from here." ) );
    } else if( altitude > 0 ) {
        p->add_msg_if_player( m_neutral, _( "The Sun is at an altitude of %.1f°." ), altitude );
    } else {
        p->add_msg_if_player( m_neutral, _( "The Sun is below the horizon." ) );
    }

    return 0;
}

std::optional<int> iuse::lux_meter( Character *p, item *it, const tripoint_bub_ms &pos )
{
    p->add_msg_if_player( m_neutral, _( "The illumination is %.1f." ),
                          g->natural_light_level( pos.z() ) );

    return it->type->charges_to_use();
}

std::optional<int> iuse::dbg_lux_meter( Character *p, item *, const tripoint_bub_ms &pos )
{
    map &here = target_map( p );
    const float incident_light = incident_sunlight( current_weather( *( here.world() != nullptr &&
                                 here.world()->weather() != nullptr ? here.world()->weather() : g->runtime().weather() ),
                                 here.get_abs( pos ) ),
                                 calendar::now( p->world() ) );
    const float nat_light = g->natural_light_level( pos.z() );
    const float sunlight = sun_light_at( calendar::now( p->world() ) );
    const float sun_irrad = sun_irradiance( calendar::now( p->world() ) );
    const float incident_irrad = incident_sun_irradiance( current_weather( *( here.world() != nullptr &&
                                 here.world()->weather() != nullptr ? here.world()->weather() : g->runtime().weather() ),
                                 here.get_abs( pos ) ),
                                 calendar::now( p->world() ) );
    p->add_msg_if_player( m_neutral,
                          _( "Incident light: %.1f\nNatural light: %.1f\nSunlight: %.1f\nSun irradiance: %.1f\nIncident irradiance %.1f" ),
                          incident_light, nat_light, sunlight, sun_irrad, incident_irrad );

    return 0;
}

std::optional<int> iuse::calories_intake_tracker( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p->has_trait( trait_ILLITERATE ) ) {
        p->add_msg_if_player( m_info, _( "You don't know what you're looking at." ) );
        return std::nullopt;

    } else if( !ccb::domains::items::activation_success( *( it ),
               ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad, _( "Your %s doesn't display anything." ), it->tname() );
        return std::nullopt;

    } else {
        std::string msg;
        msg.append( "***  " );
        msg.append( string_format( _( "You check your registered calories intake on your %s." ),
                                   it->tname( 1, false ) ) );
        msg.append( "  ***\n\n" );
        msg.append( "-> " );
        msg.append( string_format( _( "You consumed %d kcal today and %d kcal yesterday." ),
                                   p->get_daily_ingested_kcal( false ),
                                   p->get_daily_ingested_kcal( true ) ) );
        p->add_msg_if_player( m_neutral, msg );
    }
    return 1;
}

std::optional<int> iuse::directional_hologram( Character *p, item *it, const tripoint_bub_ms & )
{
    if( it->is_armor() &&  !p->is_worn( *it ) ) {
        p->add_msg_if_player( m_neutral, _( "You need to wear the %1$s before activating it." ),
                              it->tname() );
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const pos_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        ccb::protocol::ChoiceSpec::target_coord(
            "iuse::directional_hologram", _( "Choose hologram direction." ) ) );
    if( !pos_ans || pos_ans->cancelled || !pos_ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_bub_ms pos_bub = target_map( p ).get_bub( tripoint_abs_ms(
            pos_ans->target_coord->x, pos_ans->target_coord->y, pos_ans->target_coord->z ) );
    const tripoint_rel_ms delta = pos_bub - ( ( p != nullptr &&
        p->world() != nullptr ) ? p->world()->player() : g->runtime().player() ).pos_bub();

    monster *const hologram = g->place_critter_at( mon_hologram, pos_bub );
    if( !hologram ) {
        p->add_msg_if_player( m_info, _( "Can't create a hologram there." ) );
        return std::nullopt;
    }
    tripoint_abs_ms target = p->pos_abs() + delta * ( 4 * SEEX );
    hologram->friendly = -1;
    hologram->add_effect( effect_docile, 1_hours );
    hologram->wandf = -30;
    hologram->set_summon_time( 60_seconds );
    hologram->set_dest( target );
    p->mod_moves( -to_moves<int>( 1_seconds ) );
    return 1;
}

std::optional<int> iuse::voltmeter( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );

    const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        ccb::protocol::ChoiceSpec::target_coord( "iuse::voltmeter", _( "Check voltage where?" ) ) );
    if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
        return std::nullopt;
    }

    const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
        pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );
    const optional_vpart_position vp = here.veh_at( pnt );

    if( !vp ) {
        p->add_msg_if_player( _( "There's nothing to measure there." ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( _( "The display of the %s remains blank." ), it->tname() );
        return std::nullopt;
    }

    if( vp->vehicle().fuel_left( here, itype_battery ) ) {
        p->add_msg_if_player( _( "The %1$s has voltage." ), vp->vehicle().name );
    } else {
        p->add_msg_if_player( _( "The %1$s has no voltage." ), vp->vehicle().name );
    }
    return 1;
}

