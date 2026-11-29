#include "vehicle_control.h"
#include "character_action_guard.h"
#include "cata_scope_helpers.h"
#include "mp_client_conn.h"
#include "vpart_position.h"
#include "vpart_range.h"

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_uid.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_utility.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker_vehicle.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_seed_buckwheat( "seed_buckwheat" );

bool vehicle::do_environmental_effects( map &here ) const
{
    bool needed = false;
    // check for smoking parts
    for( const vpart_reference &vp : get_all_parts() ) {
        /* Only lower blood level if:
         * - The part is outside.
         * - The weather is any effect that would cause the player to be wet. */
        if( vp.part().blood > 0 && here.is_outside( vp.pos_bub( here ) ) ) {
            needed = true;
            if( get_weather().weather_id->rains &&
                get_weather().weather_id->precip != precip_class::very_light ) {
                vp.part().blood--;
            }
        }
    }
    return needed;
}

void vehicle::spew_field( map &here, double joules, int part, field_type_id type,
                          int intensity ) const
{
    if( rng( 1, 10000 ) > joules ) {
        return;
    }
    intensity = std::max( joules / 10000, static_cast<double>( intensity ) );
    const tripoint_bub_ms dest = exhaust_dest( &here, part );
    ccb::domains::maps::mod_field_intensity( here,  dest, type, intensity );
}

/**
 * Generate noise or smoke from a vehicle with engines turned on
 * load = how hard the engines are working, from 0.0 until 1.0
 * time = how many seconds to generated smoke for
 */
void vehicle::noise_and_smoke( map &here, int load, time_duration time )
{
    static const std::array<std::pair<std::string, int>, 8> sounds = { {
            { translate_marker( "hmm" ), 0 }, { translate_marker( "hummm!" ), 15 },
            { translate_marker( "whirrr!" ), 30 }, { translate_marker( "vroom!" ), 60 },
            { translate_marker( "roarrr!" ), 100 }, { translate_marker( "ROARRR!" ), 140 },
            { translate_marker( "BRRROARRR!" ), 180 }, { translate_marker( "BRUMBRUMBRUMBRUM!" ), INT_MAX }
        }
    };
    const std::string heli_noise = translate_marker( "WUMPWUMPWUMP!" );
    double noise = 0.0;
    double mufflesmoke = 0.0;
    double muffle;
    int exhaust_part;
    std::tie( exhaust_part, muffle ) = get_exhaust_part();

    bool bad_filter = false;
    bool combustion = false;

    this->vehicle_noise = 0; // reset noise, in case all combustion engines are dead
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( engine_on && is_engine_on( vp ) && engine_fuel_left( here, vp ) ) {
            // convert current engine load to units of watts/40K
            // then spew more smoke and make more noise as the engine load increases
            int part_watts = units::to_watt( part_vpower_w( here,  vp, true ) );
            double max_stress = static_cast<double>( part_watts / 40000.0 );
            double cur_stress = load / 1000.0 * max_stress;
            // idle stress = 1.0 resulting in nominal working engine noise = engine_noise_factor()
            // and preventing noise = 0
            cur_stress = std::max( cur_stress, 1.0 );
            double part_noise = cur_stress * vp.info().engine_info->noise_factor;

            if( is_engine_type_combustion( vp ) ) {
                combustion = true;
                double health = vp.health_percent();
                if( vp.has_fault_flag( "ENG_BACKFIRE" ) ) {
                    health = 0.0;
                }
                if( health < vp.info().engine_info->backfire_threshold && one_in( 50 + 150 * health ) ) {
                    backfire( &here, vp );
                }
                double j = cur_stress * to_turns<int>( time ) * muffle * 1000;

                if( vp.has_fault_flag( "EXTRA_EXHAUST" ) ) {
                    bad_filter = true;
                    j *= j;
                }

                if( ( exhaust_part == -1 ) && engine_on ) {
                    spew_field( here, j, p, fd_smoke, bad_filter ? fd_smoke->get_max_intensity() : 1 );
                } else {
                    mufflesmoke += j;
                }
                part_noise = ( part_noise + max_stress * 3 + 5 ) * muffle;
            }
            noise = std::max( noise, part_noise ); // Only the loudest engine counts.
        }
    }
    if( !combustion ) {
        return;
    }
    /// TODO: handle other engine types: muscle / animal / wind / coal / ...

    if( exhaust_part != -1 && engine_on ) {
        spew_field( here, mufflesmoke, exhaust_part, fd_smoke,
                    bad_filter ? fd_smoke->get_max_intensity() : 1 );
    }
    if( is_rotorcraft( here ) ) {
        noise *= 2;
    }
    // Cap engine noise to avoid deafening.
    noise = std::min( noise, 100.0 );
    // Even a vehicle with engines off will make noise traveling at high speeds
    noise = std::max( noise, static_cast<double>( std::fabs( velocity / 500.0 ) ) );
    int lvl = 0;
    if( one_in( 4 ) && rng( 0, 30 ) < noise ) {
        while( noise > sounds[lvl].second ) {
            lvl++;
        }
    }
    add_msg_debug( debugmode::DF_VEHICLE, "VEH NOISE final: %d", static_cast<int>( noise ) );
    vehicle_noise = static_cast<unsigned char>( noise );
    sounds::sound( pos_bub( here ), noise, sounds::sound_t::movement,
                   _( is_rotorcraft( here ) ? heli_noise : sounds[lvl].first ), true );
}

void vehicle::check_flats_do_rim_damage_or_sounds( map &here )
{
    if( wheelcache.empty() || velocity == 0 ) {
        return; // No wheels or (somehow) not moving
    }

    for( int part_num : wheelcache ) {
        vehicle_part &vp = parts[part_num];

        const tripoint_bub_ms part_bub_pos = bub_part_pos( here, vp );

        if( ccb::domains::items::has_fault( vp.get_base(),  fault_punctured_tires ) ) {
            // Most tire leaks are actually silent or nearly silent! But we don't represent a range of possibilities, so this is a pretty random asspull number.
            const int leaking_sound_vol = 5;
            sounds::sound( part_bub_pos, leaking_sound_vol,
                           sounds::sound_t::sensory,
                           //~Sound of a vehicle's tire rapidly losing air.
                           string_format( _( "hissssssss!" ) ) );

            if( one_in( vp.info().durability ) ) {
                if( vp.fault_set( fault_flat_tire_riding_on_rims ) ) {
                    ccb::domains::items::remove_fault( vp.base,  fault_punctured_tires );
                    refresh_pivot( here );
                }
            }
        } else if( ccb::domains::items::has_fault( vp.get_base(),  fault_flat_tire_riding_on_rims ) ) {
            const int arbitrary_sound_volume = 40;
            sounds::sound( part_bub_pos, arbitrary_sound_volume,
                           sounds::sound_t::destructive_activity,
                           //~Sound of a vehicle's wheel rim grinding against the ground after the rubber tire has gone entirely flat.
                           string_format( _( "sccchrrrrrk!" ) ) );

            if( one_in( vp.info().durability ) ) {
                Character *driver = get_driver( here );
                if( driver == &get_player_character() || get_player_character().sees( here, part_bub_pos ) ) {
                    add_msg( _( "The %s is damaged by driving with a flat!" ), vp.name() );
                }
                // bullshit to work around vehicle::damage_direct() --> vehicle::mod_hp() doing incorrect(??) calculations.
                // Each damage instance should be worth exactly one 'level' of vehicle part damage.
                const int one_damage_level = vp.info().durability *
                                             ( static_cast<double>( itype::damage_scale ) / vp.max_damage() );
                damage_direct( here, vp, one_damage_level );

                // We may have just invalidated the wheelcache, so it is unsafe to continue iterating. (We're inside a for-loop of wheelcache)
                // This puts an upper limit of one vp damage per call to this function (per turn), but whatever.
                return;
            }
        }
    }
}

void vehicle::idle( map &here, bool on_map )
{
    avg_velocity = ( velocity + avg_velocity ) / 2;

    power_parts( here );
    Character &player_character = get_player_character();
    if( engine_on && total_power( here ) > 0_W ) {
        // Consume fuel at here only if the vehicle is not thrusting.
        // See the condition under which vehicle::thrust() is called in vehicle::gain_moves().
        if( !( ( vehicle_operator( *this, here ) || tags.count( "IN_CONTROL_OVERRIDE" ) ||
                 is_following || is_patrolling ) &&
               cruise_velocity != 0 ) ) {
            int idle_rate = alternator_load;
            if( idle_rate < 10 ) {
                idle_rate = 10;    // minimum idle is 1% of full throttle
            }
            if( has_engine_type_not( fuel_type_muscle, true ) ) {
                consume_fuel( here, idle_rate, true );
            }

            if( on_map ) {
                noise_and_smoke( here, idle_rate, 1_turns );
            }
        }
    } else {
        if( engine_on &&
            ( has_engine_type_not( fuel_type_muscle, true ) && has_engine_type_not( fuel_type_animal, true ) &&
              has_engine_type_not( fuel_type_wind, true ) && has_engine_type_not( fuel_type_mana, true ) ) ) {
            add_msg_if_player_sees( pos_bub( here ), _( "The %s's engine dies!" ), name );
        }
        engine_on = false;
    }

    // FIXME/HACK: Always checks buckwheat seeds!
    // Returned string intentionally discarded!
    // TODO: move it to planter function that tries to plant, and maybe cache it there
    // (warm_enough_to_plant() is very expensive)
    if( !planters.empty() && calendar::once_every( 5_minutes ) ) {
        ret_val < void > can_plant = warm_enough_to_plant( player_character.pos_bub(),
            itype_seed_buckwheat );
        if( !can_plant.success() ) {
            for( int i : planters ) {
                vehicle_part &vp = parts[ i ];
                if( vp.enabled ) {
                    add_msg_if_player_sees( pos_bub( here ),
                                            _( "The %s's planter turns off due to unsuitable planting conditions." ),
                                            name );
                    vp.enabled = false;
                }
            }
        }
    }

    linked_item_epower_this_turn = 0_W;
    recharge_epower_this_turn = 0_W;
    smart_controller_handle_turn( here );

    if( !on_map ) {
        return;
    } else {
        update_time( here, calendar::turn );
    }

    // Parts emitting fields
    const std::pair < int, double > exhaust_and_muffle = get_exhaust_part();
    for( const int emitter_idx : emitters ) {
        const vehicle_part &pt = parts[emitter_idx];
        if( pt.is_unavailable() || !pt.enabled ) {
            continue;
        }
        for( const emit_id &e : pt.info().emissions ) {
            here.emit_field( bub_part_pos( here, pt ), e );
        }
        for( const emit_id &e : pt.info().exhaust ) {
            if( exhaust_and_muffle.first == -1 ) {
                here.emit_field( bub_part_pos( here, pt ), e );
            } else {
                here.emit_field( exhaust_dest( &here, exhaust_and_muffle.first ), e );
            }
        }
    }

    tiny_bitset flags = has_parts( { "STEREO", "CHIMES", "CRASH_TERRAIN_AROUND" }, true );

    if( flags.test( 0 ) ) {
        play_music( here );
    }

    if( flags.test( 1 ) ) {
        play_chimes( here );
    }

    if( flags.test( 2 ) ) {
        crash_terrain_around( here );
    }

    if( is_alarm_on ) {
        alarm( here );
    }

    // Notify player about status of all turrets if they're at controls
    bool player_at_controls = !get_parts_at( player_character.pos_abs(), "CONTROLS",
        part_status_flag::working ).empty();

    for( vehicle_part *turret : turrets() ) {
        item_location base = turret_query( *turret ).base();
        // Notify player about status of a turret if they're on the same tile
        if( player_at_controls || player_character.pos_abs( ) == base.pos_abs() ) {
            ccb::domains::items::process( *(base),  here, &player_character, base.pos_bub( here ) );
        } else {
            ccb::domains::items::process( *(base),  here, nullptr, base.pos_bub( here ) );
        }
    }
}

void vehicle::on_move( map &here )
{
    if( cata_mp::is_client_mode() || on_move_in_progress ) {
        return;
    }
    const auto lifetime = get_safe_reference();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = pos_abs();
    on_move_in_progress = true;
    const on_out_of_scope finish( [lifetime]() {
        if( lifetime ) {
            lifetime->on_move_in_progress = false;
        }
    } );
    const auto current = [&]() {
        return lifetime && context && pos_abs() == origin;
    };
    tiny_bitset part_flags = has_parts( { "TRANSFORM_TERRAIN", "SCOOP", "PLANTER", "REAPER" }, true );
    if( part_flags.test( 0 ) ) {
        transform_terrain( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 1 ) ) {
        operate_scoop( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 2 ) ) {
        operate_planter( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 3 ) ) {
        operate_reaper( here );
    }
    if( !current() ) {
        return;
    }

    Character &pc = get_player_character();
    cata::event e = cata::event::make < event_type::vehicle_moves > (
                        is_passenger( pc ), player_in_control( here, pc ), remote_controlled( pc ),
                        is_flying_in_air(), is_watercraft() && can_float( here ), can_use_rails( here ),
                        is_falling, is_in_water( true ) && !can_float( here ),
                        skidding, velocity, sm_pos.z() );
    get_event_bus().send_with_talker( this, vehicle_operator( *this, here ), e );
}
