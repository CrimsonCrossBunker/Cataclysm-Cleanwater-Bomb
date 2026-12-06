#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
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

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"

using namespace ccb::internal::vehicle_split;

static const itype_id itype_seed_buckwheat( "seed_buckwheat" );

bool ccb::domains::vehicles::fuel::do_environmental_effects( const vehicle &veh_self,  map &here )
{
    bool needed = false;
    // check for smoking parts
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        /* Only lower blood level if:
         * - The part is outside.
         * - The weather is any effect that would cause the player to be wet. */
        if( vp.part().blood > 0 && here.is_outside( vp.pos_bub( here ) ) ) {
            needed = true;
            if( veh_self.world() != nullptr && veh_self.world()->weather() != nullptr &&
                veh_self.world()->weather()->weather_id->rains &&
                veh_self.world()->weather()->weather_id->precip != precip_class::very_light ) {
                vp.part().blood--;
            }
        }
    }
    return needed;
}

void ccb::domains::vehicles::fuel::spew_field( const vehicle &veh_self,  map &here, double joules, int part, field_type_id type,
                          int intensity )
{
    if( ccb::sim::random::range( here.world(),  1, 10000 ) > joules ) {
        return;
    }
    intensity = std::max( joules / 10000, static_cast<double>( intensity ) );
    const tripoint_bub_ms dest = ccb::domains::vehicles::fuel::exhaust_dest( veh_self,  &here, part );
    ccb::domains::maps::mod_field_intensity( here,  dest, type, intensity );
}

/**
 * Generate noise or smoke from a vehicle with engines turned on
 * load = how hard the engines are working, from 0.0 until 1.0
 * time = how many seconds to generated smoke for
 */
void ccb::domains::vehicles::fuel::noise_and_smoke( vehicle &veh_self,  map &here, int load, time_duration time )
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
    std::tie( exhaust_part, muffle ) = ccb::domains::vehicles::fuel::get_exhaust_part( veh_self );

    bool bad_filter = false;
    bool combustion = false;

    veh_self.vehicle_noise = 0; // reset noise, in case all combustion engines are dead
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( veh_self.engine_on && ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) && ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) ) {
            // convert current engine load to units of watts/40K
            // then spew more smoke and make more noise as the engine load increases
            int part_watts = units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here,  vp, true ) );
            double max_stress = static_cast<double>( part_watts / 40000.0 );
            double cur_stress = load / 1000.0 * max_stress;
            // idle stress = 1.0 resulting in nominal working engine noise = engine_noise_factor()
            // and preventing noise = 0
            cur_stress = std::max( cur_stress, 1.0 );
            double part_noise = cur_stress * vp.info().engine_info->noise_factor;

            if( ccb::domains::vehicles::fuel::is_engine_type_combustion( veh_self,  vp ) ) {
                combustion = true;
                double health = vp.health_percent();
                if( vp.has_fault_flag( "ENG_BACKFIRE" ) ) {
                    health = 0.0;
                }
                if( health < vp.info().engine_info->backfire_threshold &&
                    ccb::sim::random::chance( here.world(),  50 + 150 * health ) ) {
                    ccb::domains::vehicles::fuel::backfire( veh_self,  &here, vp );
                }
                double j = cur_stress * to_turns<int>( time ) * muffle * 1000;

                if( vp.has_fault_flag( "EXTRA_EXHAUST" ) ) {
                    bad_filter = true;
                    j *= j;
                }

                if( ( exhaust_part == -1 ) && veh_self.engine_on ) {
                    ccb::domains::vehicles::fuel::spew_field( veh_self,  here, j, p, fd_smoke, bad_filter ? fd_smoke->get_max_intensity() : 1 );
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

    if( exhaust_part != -1 && veh_self.engine_on ) {
        ccb::domains::vehicles::fuel::spew_field( veh_self,  here, mufflesmoke, exhaust_part, fd_smoke,
                    bad_filter ? fd_smoke->get_max_intensity() : 1 );
    }
    if( veh_self.is_rotorcraft( here ) ) {
        noise *= 2;
    }
    // Cap engine noise to avoid deafening.
    noise = std::min( noise, 100.0 );
    // Even a vehicle with engines off will make noise traveling at high speeds
    noise = std::max( noise, static_cast<double>( std::fabs( veh_self.velocity / 500.0 ) ) );
    int lvl = 0;
    if( ccb::sim::random::chance( here.world(),  4 ) &&
        ccb::sim::random::range( here.world(),  0, 30 ) < noise ) {
        while( noise > sounds[lvl].second ) {
            lvl++;
        }
    }
    add_msg_debug( debugmode::DF_VEHICLE, "VEH NOISE final: %d", static_cast<int>( noise ) );
    veh_self.vehicle_noise = static_cast<unsigned char>( noise );
    sounds::sound( here.world(), veh_self.pos_bub( here ), noise, sounds::sound_t::movement,
                   _( veh_self.is_rotorcraft( here ) ? heli_noise : sounds[lvl].first ), true );
}

void ccb::domains::vehicles::collision::check_flats_do_rim_damage_or_sounds( vehicle &veh_self,  map &here )
{
    if( veh_self.wheelcache.empty() || veh_self.velocity == 0 ) {
        return; // No wheels or (somehow) not moving
    }

    for( int part_num : veh_self.wheelcache ) {
        vehicle_part &vp = veh_self.parts[part_num];

        const tripoint_bub_ms part_bub_pos = veh_self.bub_part_pos( here, vp );

        if( ccb::domains::items::has_fault( vp.get_base(),  fault_punctured_tires ) ) {
            // Most tire leaks are actually silent or nearly silent! But we don't represent a range of possibilities, so this is a pretty random asspull number.
            const int leaking_sound_vol = 5;
            sounds::sound( here.world(), part_bub_pos, leaking_sound_vol,
                           sounds::sound_t::sensory,
                           //~Sound of a vehicle's tire rapidly losing air.
                           string_format( _( "hissssssss!" ) ) );

            if( ccb::sim::random::chance( here.world(),  vp.info().durability ) ) {
                if( vp.fault_set( fault_flat_tire_riding_on_rims ) ) {
                    ccb::domains::items::remove_fault( vp.base,  fault_punctured_tires );
                    ccb::domains::vehicles::kinematics::refresh_pivot( veh_self,  here );
                }
            }
        } else if( ccb::domains::items::has_fault( vp.get_base(),  fault_flat_tire_riding_on_rims ) ) {
            const int arbitrary_sound_volume = 40;
            sounds::sound( here.world(), part_bub_pos, arbitrary_sound_volume,
                           sounds::sound_t::destructive_activity,
                           //~Sound of a vehicle's wheel rim grinding against the ground after the rubber tire has gone entirely flat.
                           string_format( _( "sccchrrrrrk!" ) ) );

            if( ccb::sim::random::chance( here.world(),  vp.info().durability ) ) {
                Character *driver = veh_self.get_driver( here );
                const Character *const pc = veh_self.world() != nullptr ? veh_self.world()->primary_character() :
                                            ( here.world() != nullptr ? here.world()->primary_character() : nullptr );
                if( driver == pc || ( pc != nullptr && pc->sees( here, part_bub_pos ) ) ) {
                    ccb::sim::messages::push( ( driver != nullptr ? driver->world() : nullptr ),
                                              _( "The %s is damaged by driving with a flat!" ), vp.name() );
                }
                // bullshit to work around vehicle::damage_direct() --> vehicle::mod_hp() doing incorrect(??) calculations.
                // Each damage instance should be worth exactly one 'level' of vehicle part damage.
                const int one_damage_level = vp.info().durability *
                                             ( static_cast<double>( itype::damage_scale ) / vp.max_damage() );
                ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp, one_damage_level );

                // We may have just invalidated the wheelcache, so it is unsafe to continue iterating. (We're inside a for-loop of wheelcache)
                // This puts an upper limit of one vp damage per call to this function (per turn), but whatever.
                return;
            }
        }
    }
}

void ccb::domains::vehicles::kinematics::idle( vehicle &veh_self,  map &here, bool on_map )
{
    veh_self.avg_velocity = ( veh_self.velocity + veh_self.avg_velocity ) / 2;

    ccb::domains::vehicles::power_grid::power_parts( veh_self,  here );
    Character *const player_character = veh_self.world() != nullptr ?
                                        veh_self.world()->primary_character() :
                                        ( here.world() != nullptr ? here.world()->primary_character() : nullptr );
    if( veh_self.engine_on && ccb::domains::vehicles::kinematics::total_power( veh_self,  here ) > 0_W ) {
        // Consume fuel at here only if the vehicle is not thrusting.
        // See the condition under which vehicle::thrust() is called in vehicle::gain_moves().
        if( !( ( vehicle_operator( veh_self, here ) || veh_self.tags.count( "IN_CONTROL_OVERRIDE" ) ||
                 veh_self.is_following || veh_self.is_patrolling ) &&
               veh_self.cruise_velocity != 0 ) ) {
            int idle_rate = veh_self.alternator_load;
            if( idle_rate < 10 ) {
                idle_rate = 10;    // minimum idle is 1% of full throttle
            }
            if( ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,  fuel_type_muscle, true ) ) {
                ccb::domains::vehicles::fuel::consume_fuel( veh_self,  here, idle_rate, true );
            }

            if( on_map ) {
                ccb::domains::vehicles::fuel::noise_and_smoke( veh_self,  here, idle_rate, 1_turns );
            }
        }
    } else {
        if( veh_self.engine_on &&
            ( ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,  fuel_type_muscle, true ) && ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,  fuel_type_animal, true ) &&
              ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,  fuel_type_wind, true ) && ccb::domains::vehicles::fuel::has_engine_type_not( veh_self,  fuel_type_mana, true ) ) ) {
            add_msg_if_player_sees( veh_self.world() != nullptr ? veh_self.world() : here.world(),
                                    veh_self.pos_bub( here ), _( "The %s's engine dies!" ),
                                    veh_self.name );
        }
        veh_self.engine_on = false;
    }

    // FIXME/HACK: Always checks buckwheat seeds!
    // Returned string intentionally discarded!
    // TODO: move it to planter function that tries to plant, and maybe cache it there
    // (warm_enough_to_plant() is very expensive)
    if( !veh_self.planters.empty() && calendar::once_every( veh_self.world(), 5_minutes ) &&
        veh_self.world() != nullptr && veh_self.world()->weather() != nullptr ) {
        const tripoint_bub_ms check_pos = player_character != nullptr ? player_character->pos_bub() :
                                          veh_self.pos_bub( here );
        ret_val < void > can_plant = warm_enough_to_plant( *veh_self.world()->weather(), check_pos,
                                     itype_seed_buckwheat );
        if( !can_plant.success() ) {
            for( int i : veh_self.planters ) {
                vehicle_part &vp = veh_self.parts[ i ];
                if( vp.enabled ) {
                    add_msg_if_player_sees( veh_self.world() != nullptr ? veh_self.world() : here.world(),
                                            veh_self.pos_bub( here ),
                                            _( "The %s's planter turns off due to unsuitable planting conditions." ),
                                            veh_self.name );
                    vp.enabled = false;
                }
            }
        }
    }

    veh_self.linked_item_epower_this_turn = 0_W;
    veh_self.recharge_epower_this_turn = 0_W;
    ccb::domains::vehicles::power_grid::smart_controller_handle_turn( veh_self,  here );

    if( !on_map ) {
        return;
    } else {
        ccb::domains::vehicles::power_grid::update_time( veh_self,  here,
                calendar::now( veh_self.world() ) );
    }

    // Parts emitting fields
    const std::pair < int, double > exhaust_and_muffle = ccb::domains::vehicles::fuel::get_exhaust_part(
                veh_self );
    for( const int emitter_idx : veh_self.emitters ) {
        const vehicle_part &pt = veh_self.parts[emitter_idx];
        if( pt.is_unavailable() || !pt.enabled ) {
            continue;
        }
        for( const emit_id &e : pt.info().emissions ) {
            here.emit_field( veh_self.bub_part_pos( here, pt ), e );
        }
        for( const emit_id &e : pt.info().exhaust ) {
            if( exhaust_and_muffle.first == -1 ) {
                here.emit_field( veh_self.bub_part_pos( here, pt ), e );
            } else {
                here.emit_field( ccb::domains::vehicles::fuel::exhaust_dest( veh_self,  &here, exhaust_and_muffle.first ), e );
            }
        }
    }

    tiny_bitset flags = veh_self.has_parts( { "STEREO", "CHIMES", "CRASH_TERRAIN_AROUND" }, true );

    if( flags.test( 0 ) ) {
        ccb::domains::vehicles::interaction::play_music( veh_self,  here );
    }

    if( flags.test( 1 ) ) {
        ccb::domains::vehicles::interaction::play_chimes( veh_self,  here );
    }

    if( flags.test( 2 ) ) {
        ccb::domains::vehicles::collision::crash_terrain_around( veh_self,  here );
    }

    if( veh_self.is_alarm_on ) {
        ccb::domains::vehicles::interaction::alarm( veh_self,  here );
    }

    // Notify player about status of all turrets if they're at controls
    bool player_at_controls = player_character != nullptr &&
                              !veh_self.get_parts_at( player_character->pos_abs(), "CONTROLS",
                                      part_status_flag::working ).empty();

    for( vehicle_part *turret : ccb::domains::vehicles::interaction::turrets( veh_self ) ) {
        item_location base = ccb::domains::vehicles::interaction::turret_query( veh_self,  *turret ).base();
        // Notify player about status of a turret if they're on the same tile
        if( player_at_controls ||
            ( player_character != nullptr && player_character->pos_abs() == base.pos_abs() ) ) {
            ccb::domains::items::process( *(base),  here, player_character, base.pos_bub( here ) );
        } else {
            ccb::domains::items::process( *(base),  here, nullptr, base.pos_bub( here ) );
        }
    }
}

void ccb::domains::vehicles::kinematics::on_move( vehicle &veh_self,  map &here )
{
    const ccb::sim::WorldRuntime *const rt = here.world();
    if( ( rt != nullptr && rt->mp_hooks() != nullptr && rt->mp_hooks()->is_client_mode( *rt ) ) ||
        veh_self.on_move_in_progress ) {
        return;
    }
    const auto lifetime = veh_self.get_safe_reference();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = veh_self.pos_abs();
    veh_self.on_move_in_progress = true;
    const on_out_of_scope finish( [lifetime]() {
        if( lifetime ) {
            lifetime->on_move_in_progress = false;
        }
    } );
    const auto current = [&]() {
        return lifetime && context && veh_self.pos_abs() == origin;
    };
    tiny_bitset part_flags = veh_self.has_parts( { "TRANSFORM_TERRAIN", "SCOOP", "PLANTER", "REAPER" }, true );
    if( part_flags.test( 0 ) ) {
        ccb::domains::vehicles::interaction::transform_terrain( veh_self,  here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 1 ) ) {
        ccb::domains::vehicles::interaction::operate_scoop( veh_self,  here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 2 ) ) {
        ccb::domains::vehicles::interaction::operate_planter( veh_self,  here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 3 ) ) {
        ccb::domains::vehicles::interaction::operate_reaper( veh_self,  here );
    }
    if( !current() ) {
        return;
    }

    Character *const pc = veh_self.world() != nullptr ? veh_self.world()->primary_character() :
                          ( here.world() != nullptr ? here.world()->primary_character() : nullptr );
    if( pc != nullptr && veh_self.world() != nullptr && veh_self.world()->events() != nullptr ) {
        cata::event e = cata::event::make < event_type::vehicle_moves > (
                            veh_self.is_passenger( *pc ), veh_self.player_in_control( here, *pc ), veh_self.remote_controlled( *pc ),
                            veh_self.is_flying_in_air(), veh_self.is_watercraft() && veh_self.can_float( here ), veh_self.can_use_rails( here ),
                            veh_self.is_falling, veh_self.is_in_water( true ) && !veh_self.can_float( here ),
                            veh_self.skidding, veh_self.velocity, veh_self.sm_pos.z() );
        veh_self.world()->events()->send_with_talker( ( &veh_self ), vehicle_operator( veh_self, here ), e );
    }
}
