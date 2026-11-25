#include "bionics.h"
#include "domains/systems/systems_internal.h"

#include "radio_car_control.h"
#include <flat_set.h>
#include <magic.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <forward_list>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "avatar_action.h"
#include "ballistics.h"
#include "bionics.h"
#include "bionic_activation.h"
#include "item_disposition.h"
#include "bionic_water_activity.h"
#include "bionic_world_effects.h"
#include "character_action_guard.h"
#include "mp_inventory_activity.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "color.h"
#include "condition.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "dispersion.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "handle_liquid.h"
#include "item.h"
#include "item_location.h"
#include "itype.h"
#include "json.h"
#include "lua_platform_content.h"
#include "lua_platform_hooks.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "teleport.h"
#include "translations.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"

static const bionic_id bio_blood_anal( "bio_blood_anal" );
static const bionic_id bio_cqb( "bio_cqb" );
static const bionic_id bio_emp( "bio_emp" );
static const bionic_id bio_evap( "bio_evap" );
static const bionic_id bio_flashbang( "bio_flashbang" );
static const bionic_id bio_geiger( "bio_geiger" );
static const bionic_id bio_jointservo( "bio_jointservo" );
static const bionic_id bio_lighter( "bio_lighter" );
static const bionic_id bio_lockpick( "bio_lockpick" );
static const bionic_id bio_magnet( "bio_magnet" );
static const bionic_id bio_meteorologist( "bio_meteorologist" );
static const bionic_id bio_radscrubber( "bio_radscrubber" );
static const bionic_id bio_remote( "bio_remote" );
static const bionic_id bio_resonator( "bio_resonator" );
static const bionic_id bio_shockwave( "bio_shockwave" );
static const bionic_id bio_teleport( "bio_teleport" );
static const bionic_id bio_torsionratchet( "bio_torsionratchet" );
static const bionic_id bio_water_extractor( "bio_water_extractor" );
static const itype_id itype_radiocontrol( "radiocontrol" );
static const itype_id itype_remotevehcontrol( "remotevehcontrol" );
static const json_character_flag json_flag_BIONIC_GUN( "BIONIC_GUN" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );
static const json_character_flag json_flag_BIONIC_WEAPON( "BIONIC_WEAPON" );

bool Character::activate_bionic( bionic &initial_bio, bool eff_only, bool *close_bionics_ui,
                                 const bionic_activation_choices *choices )
{
    const character_action_guard lifetime( *this );
    if( !lifetime ) {
        return false;
    }
    if( !eff_only && is_avatar() ) {
        const auto client = cata_mp::client_activate_bionic( initial_bio, choices );
        if( client ) {
            if( *client && close_bionics_ui ) {
                *close_bionics_ui = true;
            }
            return *client;
        }
    }
    if( choices && !valid_bionic_activation_choices( *this, initial_bio, *choices ) ) {
        return false;
    }
    if( !choices && ( bionic_requires_adjacent_target( initial_bio.id ) ||
                      initial_bio.id == bio_water_extractor ||
                      ( is_avatar() && initial_bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) ) ) {
        if( !is_avatar() ) {
            return false;
        }
        const bionic_uid uid = initial_bio.get_uid();
        const auto selected = query_bionic_activation_choices( *this, initial_bio );
        const auto current = lifetime ? find_bionic_by_uid( uid ) : std::nullopt;
        // Target selection may pump input/network updates; re-resolve the CBM.
        return selected && current && activate_bionic( **current, eff_only, close_bionics_ui, &*selected );
    }
    const auto initial_activity = activity.identity_generation();
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid activation_uid = initial_bio.get_uid();
    const bool mounted = is_mounted();
    if( initial_bio.incapacitated_time > 0_turns ) {
        add_msg( m_info, _( "Your %s is shorting out and can't be activated." ),
                 initial_bio.info().name );
        return false;
    }

    if( !eff_only && initial_bio.info().activate_remove_cbm ) {
        // Close bionics UI if caller requested it
        if( close_bionics_ui ) {
            *close_bionics_ui = true;
        }

        int difficulty = 12;
        if( item::type_is_defined( initial_bio.id->itype() ) ) {
            const itype *type = item::find_type( initial_bio.id->itype() );
            if( type->bionic ) {
                difficulty = type->bionic->difficulty;
            }
        }

        const int success_positive = 1;
        const int pl_skill_big = INT_MAX / 4;

        perform_uninstall( initial_bio, difficulty, success_positive, pl_skill_big );

        if( !character_reference ) {
            return false;
        }

        bio_flag_cache.clear();
        calc_encumbrance();

        return true;
    }

    const bionic_id activated_bionic_id = initial_bio.id;
    const units::energy activation_cost = initial_bio.info().power_activate;
    const std::vector<effect_on_condition_id> activation_eocs =
        activated_bionic_id->activated_eocs;

    // eff_only means only do the effect without messing with stats or displaying messages
    if( !eff_only ) {
        if( initial_bio.powered ) {
            // It's already on!
            return false;
        }
        if( !enough_power_for( initial_bio.id ) ) {
            add_msg_if_player( m_info, _( "You don't have the power to activate your %s." ),
                               initial_bio.info().name );
            return false;
        }

        const bionic_fuels result = bionic_fuel_check( initial_bio, true );
        if( !result.can_be_on ) {
            return false;
        }

        if( !initial_bio.activate_spell( *this ) ) {
            // the spell this bionic uses was unable to be cast
            return false;
        }

        Creature *live_creature = character_reference.get();
        Character *live_character = live_creature == nullptr ? nullptr :
                                    live_creature->as_character();
        if( !lifetime || live_character == nullptr ) {
            return false;
        }
        const std::optional<bionic *> spell_bionic =
            live_character->find_bionic_by_uid( activation_uid );
        if( !spell_bionic ) {
            return false;
        }
        bionic &current_bio = **spell_bionic;

        // We can actually activate now, do activation-y things
        mod_power_level( -activation_cost );

        current_bio.powered = current_bio.info().has_flag( json_flag_BIONIC_TOGGLED ) ||
                              current_bio.info().charge_time > 0_turns;

        if( current_bio.info().charge_time > 0_turns ) {
            current_bio.charge_timer = current_bio.info().charge_time;
        }
        if( !current_bio.id->enchantments.empty() ) {
            recalculate_enchantment_cache();
        }
    }

    for( const effect_on_condition_id &eoc : activation_eocs ) {
        dialogue d( get_talker_for( *this ), nullptr );
        write_var_value( var_type::context, "act_cost", &d,
                         units::to_millijoule( activation_cost ) );
        eoc->activate_activation_only( d, "a bionic activation", "bionic being activated", "bionic" );
        Creature *live_creature = character_reference.get();
        Character *live_character = live_creature == nullptr ? nullptr :
                                    live_creature->as_character();
        if( !lifetime || live_character == nullptr ||
            !live_character->find_bionic_by_uid( activation_uid ) ) {
            return false;
        }
    }
    cata::lua_platform::dispatch_native_hook( "on_bionic_activated", {
        { "character", this },
        { "bionic", cata::lua_platform::native_callback_id{ "bionic", activated_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( activation_uid ) },
        {
            "activation_cost_millijoules",
            units::to_millijoule( activation_cost )
        }
    } );
    Creature *live_creature = character_reference.get();
    Character *live_character = live_creature == nullptr ? nullptr :
                                live_creature->as_character();
    if( !lifetime || live_character == nullptr ) {
        return false;
    }
    const std::optional<bionic *> activated_bionic =
        live_character->find_bionic_by_uid( activation_uid );
    if( !activated_bionic ) {
        return false;
    }

    bionic &bio = **activated_bionic;
    auto add_msg_activate = [&]() {
        if( !eff_only ) {
            add_msg_if_player( m_info, _( "You activate your %s." ), bio.info().name );
        }
    };
    auto refund_power = [&]() {
        if( !eff_only ) {
            mod_power_level( activation_cost );
        }
    };
    const auto finish_activation = [&]() {
        Creature *current_creature = character_reference.get();
        Character *current_character = current_creature == nullptr ? nullptr :
                                       current_creature->as_character();
        if( !lifetime || current_character == nullptr ) {
            return false;
        }
        const std::optional<bionic *> current_bionic =
            current_character->find_bionic_by_uid( activation_uid );
        if( !current_bionic ) {
            return false;
        }
        const bionic &current = **current_bionic;
        const bool refresh_items = current.has_weapon() ||
                                   !current.info().passive_pseudo_items.empty() ||
                                   !current.info().toggled_pseudo_items.empty();
        current_character->bio_flag_cache.clear();
        current_character->calc_encumbrance();
        if( refresh_items ) {
            current_character->invalidate_pseudo_items();
            current_character->invalidate_crafting_inventory();
        }
        return true;
    };

    if( choices && ( activity.identity_generation() != initial_activity || activity ||
                     !valid_bionic_activation_choices( *this, bio, *choices ) ) ) {
        refund_power();
        return false;
    }

    item tmp_item;
    avatar &player_character = get_avatar();
    map &here = get_map();
    // On activation effects go here
    if( bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
        if( !bio.has_weapon() ) {
            debugmsg( "tried to activate gun bionic \"%s\" without fake_weapon",
                      bio.info().id.str() );
            return false;
        }
        if( bio.get_weapon().get_gun_bionic_drain() > get_power_level() ) {
            add_msg_if_player( m_info, _( "You need at least %s of bionic power to fire the %s!" ),
                               units::display( bio.get_weapon().get_gun_bionic_drain() ), bio.get_weapon().tname() );
            return false;
        }

        add_msg_activate();
        if( close_bionics_ui ) {
            *close_bionics_ui = true;
        }
        if( activity.execution() == activity_execution::authoritative ) {
            // The owned firearm session supplies targeting and retains the fake gun.
            return finish_activation();
        }
        if( !is_avatar() ) {
            return false;
        }
        avatar_action::fire_ranged_bionic( *as_avatar(), bio.get_weapon(), activation_uid );
    } else if( bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
        if( !bio.has_weapon() ) {
            debugmsg( "tried to activate weapon bionic \"%s\" without fake_weapon",
                      bio.info().id.str() );
            refund_power();
            bio.powered = false;
            return false;
        }

        if( weapon.has_flag( flag_NO_UNWIELD ) ) {
            if( get_weapon_bionic_uid() ) {
                if( std::optional<bionic *> bio_opt = find_bionic_by_uid( get_weapon_bionic_uid() ) ) {
                    const bool deactivated = deactivate_bionic( **bio_opt, eff_only );
                    Creature *live_creature = character_reference.get();
                    Character *live_character = live_creature == nullptr ? nullptr :
                                                live_creature->as_character();
                    if( !lifetime || live_character == nullptr ) {
                        return false;
                    }
                    const std::optional<bionic *> current_activation =
                        live_character->find_bionic_by_uid( activation_uid );
                    if( !current_activation ) {
                        refund_power();
                        return false;
                    }
                    if( deactivated ) {
                        // restore state and try again
                        refund_power();
                        ( **current_activation ).powered = false;
                        // note: deep recursion is not possible, as `deactivate_bionic` won't return true second time
                        return live_character->activate_bionic(
                                   **current_activation, eff_only,
                                   close_bionics_ui, choices );
                    }

                    add_msg_if_player( m_info, _( "Deactivate your %s first!" ),
                                       live_character->weapon.tname() );
                    refund_power();
                    ( **current_activation ).powered = false;
                    return false;
                } else {
                    debugmsg( "Can't find currently activated weapon bionic with UID %d", get_weapon_bionic_uid() );
                    weapon_bionic_uid = 0;
                    set_wielded_item( item() );
                    refund_power();
                    bio.powered = false;
                    return false;
                }
            }

            add_msg_if_player( m_info, _( "Deactivate your %s first!" ), weapon.tname() );
            refund_power();
            bio.powered = false;
            return false;
        }

        if( !weapon.is_null() ) {
            const std::string query = string_format( _( "Stop wielding %s?" ), weapon.tname() );
            const bool disposed = choices ? execute_item_disposition( *this,
                item_location( *this, &weapon ), *choices->unwield ) :
                                  dispose_item( item_location( *this, &weapon ), query );
            Creature *live_creature = character_reference.get();
            Character *live_character = live_creature == nullptr ? nullptr :
                                        live_creature->as_character();
            if( !lifetime || live_character == nullptr ) {
                return false;
            }
            const std::optional<bionic *> current_activation =
                live_character->find_bionic_by_uid( activation_uid );
            if( !current_activation ) {
                refund_power();
                return false;
            }
            if( !disposed ) {
                refund_power();
                ( **current_activation ).powered = false;
                return false;
            }
            bionic &post_dispose_bio = **current_activation;
            if( !eff_only ) {
                live_character->add_msg_if_player(
                    m_info, _( "You activate your %s." ),
                    post_dispose_bio.info().name );
            }

            live_character->set_wielded_item( post_dispose_bio.get_weapon() );
            live_character->get_wielded_item()->invlet = '#';
            live_character->weapon_bionic_uid = post_dispose_bio.get_uid();
            return finish_activation();
        }

        add_msg_activate();

        set_wielded_item( bio.get_weapon() );
        get_wielded_item()->invlet = '#';
        weapon_bionic_uid = bio.get_uid();
    } else if( bio.id == bio_evap ) {
        if( is_underwater() ) {
            add_msg_if_player( m_info,
                               _( "There's a lot of water around you already, no need to use your %s." ), bio.info().name );
            bio.powered = false;
            return false;
        }

        add_msg_activate();
        const w_point weatherPoint = *get_weather().weather_precise;
        int humidity = get_local_humidity( weatherPoint.humidity, get_weather().weather_id,
                                           g->is_sheltered( pos_bub() ) );
        // thirst units = 5 mL
        int water_available = std::lround( humidity * 3.0 / 100.0 );
        if( water_available == 0 ) {
            bio.powered = false;
            add_msg_if_player( m_bad, _( "There is not enough humidity in the air for your %s to function." ),
                               bio.info().name );
            return false;
        } else if( water_available == 1 ) {
            add_msg_if_player( m_mixed,
                               _( "Your %s issues a low humidity warning.  Efficiency will be reduced." ),
                               bio.info().name );
        }
    } else if( bio.id == bio_cqb ) {
        add_msg_activate();
        const bool selected = choices ? execute_martial_style_choice( *this, *choices->martial_style ) :
                              !is_avatar() || martial_arts_data->pick_style( *this );
        if( !lifetime ) {
            return false;
        }
        if( !selected ) {
            const auto current = find_bionic_by_uid( activation_uid );
            if( current ) {
                ( *current )->powered = false;
            }
            add_msg_if_player( m_info, _( "You change your mind and turn it off." ) );
            return false;
        }
    } else if( bio.id == bio_resonator ) {
        add_msg_activate();
        if( !bionic_resonance( *this, here ) ) {
            return false;
        }
        mod_moves( -100 );
    } else if( bio.id == bio_teleport ) {
        if( mounted ) {
            refund_power();
            add_msg_if_player( m_info, _( "You cannot activate %s while mounted." ), bio.info().name );
            return false;
        }
        add_msg_activate();

        teleport::teleport_creature( *this );
        mod_moves( -100 );
    } else if( bio.id == bio_blood_anal ) {
        add_msg_activate();
        conduct_blood_analysis();
    } else if( bio.id == bio_torsionratchet ) {
        add_msg_activate();
        bool has_bionic_limbs = false;
        for( const bodypart_id &bp : get_all_body_parts() ) {
            if( bp->has_flag( json_flag_BIONIC_LIMB ) ) {
                has_bionic_limbs = true;
            }
        }
        add_msg_if_player( m_info, _( "Your torsion ratchets lock onto your joints." ) );
        if( has_bionic_limbs ) {
            add_msg_if_player( m_bad, _( "Your torsion ratchets are straining your bionic limbs!" ) );
        }
    } else if( bio.id == bio_jointservo ) {
        add_msg_activate();
        add_msg_if_player( m_info, _( "You can now run faster, assisted by joint servomotors." ) );
    } else if( bio.id == bio_lighter ) {
        const std::optional<tripoint_bub_ms> pnt = choices ?
            std::make_optional( here.get_bub( *choices->target ) ) :
            choose_adjacent( _( "Start a fire where?" ) );
        if( pnt && here.is_flammable( *pnt ) && !here.get_field( *pnt, fd_fire ) ) {
            add_msg_activate();
            here.add_field( *pnt, fd_fire, 1, 0_turns, true, effect_source( this ) );
            if( !lifetime ) {
                return false;
            }
            if( has_unfulfilled_pyromania() ) {
                fulfill_pyromania_msg( _( "You happily light a fire." ), 5, 10, 3_hours, 2_hours );
            }
            mod_moves( -100 );
        } else {
            refund_power();
            add_msg_if_player( m_info, _( "There's nothing to light there." ) );
            return false;
        }
    } else if( bio.id == bio_geiger ) {
        add_msg_activate();
        add_msg_if_player( m_info, _( "Your radiation level: %d" ), get_rad() );
    } else if( bio.id == bio_radscrubber ) {
        add_msg_activate();
        if( get_rad() > 4 ) {
            mod_rad( -5 );
        } else {
            set_rad( 0 );
        }
    } else if( bio.id == bio_emp ) {
        if( const std::optional<tripoint_bub_ms> pnt = choices ?
            std::make_optional( here.get_bub( *choices->target ) ) :
            choose_adjacent( _( "Create an EMP where?" ) ) ) {
            add_msg_activate();
            explosion_handler::emp_blast( *pnt );
            if( !lifetime ) {
                return false;
            }
            mod_moves( -100 );
        } else {
            refund_power();
            return false;
        }
    } else if( bio.id == bio_water_extractor ) {
        const bool owned = activity.execution() == activity_execution::authoritative;
        assign_activity( bionic_water_activity_actor( *choices->water_corpse, activation_uid,
                eff_only ? 0_kJ : activation_cost ) );
        if( !lifetime ) {
            return false;
        }
        if( owned && close_bionics_ui ) {
            *close_bionics_ui = true;
        }
        if( !owned && !run_local_bionic_water( *this ) ) {
            return false;
        }
        if( !lifetime ) {
            return false;
        }
    } else if( bio.id == bio_magnet ) {
        add_msg_activate();
        if( !bionic_magnetic_attraction( *this, here ) ) {
            return false;
        }
        mod_moves( -100 );
    } else if( bio.id == bio_lockpick ) {
        const std::optional<tripoint_bub_ms> target = choices ?
            std::make_optional( here.get_bub( *choices->target ) ) :
            is_avatar() ? lockpick_activity_actor::select_location( player_character ) : std::nullopt;
        if( target.has_value() ) {
            add_msg_activate();
            assign_activity( lockpick_activity_actor::use_bionic( here.get_abs( *target ), activation_uid ) );
            if( close_bionics_ui ) {
                *close_bionics_ui = true;
            }
        } else {
            refund_power();
            return false;
        }
    } else if( bio.id == bio_flashbang ) {
        add_msg_activate();
        explosion_handler::flashbang( pos_bub(), this );
        if( !lifetime ) {
            return false;
        }
        mod_moves( -100 );
    } else if( bio.id == bio_shockwave ) {
        add_msg_activate();
        explosion_handler::shockwave( pos_bub(), 3, 4, 2, 8, this );
        if( !lifetime ) {
            return false;
        }
        add_msg_if_player( m_neutral, _( "You unleash a powerful shockwave!" ) );
        mod_moves( -100 );
    } else if( bio.id == bio_meteorologist ) {
        add_msg_activate();
        // Calculate local wind power
        int vehwindspeed = 0;
        if( optional_vpart_position vp = here.veh_at( pos_bub() ) ) {
            // vehicle velocity in mph
            vehwindspeed = std::abs( vp->vehicle().velocity / 100 );
        }
        const oter_id &cur_om_ter = overmap_buffer.ter( pos_abs_omt() );
        /* cache g->get_temperature( player location ) since it is used twice. No reason to recalc */
        weather_manager &weather = get_weather();
        const units::temperature player_local_temp = weather.get_temperature( pos_bub() );
        const int windpower = get_local_windpower( weather.windspeed + vehwindspeed,
            cur_om_ter, pos_abs(), weather.winddirection, g->is_sheltered( pos_bub() ) );
        add_msg_if_player( m_info, _( "Temperature: %s." ), print_temperature( player_local_temp ) );
        const w_point weatherPoint = *weather.weather_precise;
        add_msg_if_player( m_info, _( "Relative Humidity: %s." ),
                           print_humidity(
                               get_local_humidity( weatherPoint.humidity, get_weather().weather_id,
                                       g->is_sheltered( pos_bub() ) ) ) );
        add_msg_if_player( m_info, _( "Pressure: %s." ),
                           print_pressure( static_cast<int>( weatherPoint.pressure ) ) );
        add_msg_if_player( m_info, _( "Wind Speed: %.1f %s." ),
                           convert_velocity( windpower * 100, VU_WIND ),
                           velocity_units( VU_WIND ) );
        add_msg_if_player( m_info, _( "Feels Like: %s." ),
                           print_temperature( player_local_temp + get_local_windchill( weatherPoint.temperature,
                                   weatherPoint.humidity,  windpower ) ) );
        std::string dirstring = get_dirstring( weather.winddirection );
        add_msg_if_player( m_info, _( "Wind Direction: From the %s." ), dirstring );
    } else if( bio.id == bio_remote ) {
        add_msg_activate();
        if( choices ) {
            const bool executed = execute_bionic_remote_choices( *this, activation_uid, *choices );
            return finish_activation() && executed;
        }
        int choice = ccb::internal::bionics_split::prompt_bio_remote_choice();
        if( choice >= 0 && choice <= 1 ) {
            item ctr;
            if( choice == 0 ) {
                ctr = item( itype_remotevehcontrol, calendar::turn_zero );
            } else {
                ctr = item( itype_radiocontrol, calendar::turn_zero );
            }
            ctr.charges = units::to_kilojoule( get_power_level() );
            // The facade has no physical battery. Let native tool consumption
            // draw its one charge from this operator's CBM power exactly once.
            ctr.set_flag( flag_USES_BIONIC_POWER );
            invoke_item( &ctr, choice == 0 ? "REMOTEVEH" : "RADIOCONTROL" );
            if( !character_reference ) {
                return false;
            }
            const std::optional<bionic *> current_bionic =
                find_bionic_by_uid( activation_uid );
            if( !current_bionic ) {
                return false;
            }
            ( **current_bionic ).powered = ctr.active;
        } else {
            bio.powered = get_remote_vehicle( *this, get_map() ) != nullptr ||
                          has_radio_car_control( *this, get_map() );
        }
    } else if( bio.info().is_remote_fueled ) {
        std::vector<item_location> cables = cache_get_items_with( flag_CABLE_SPOOL );
        bool has_cable = !cables.empty();
        bool free_cable = false;
        bool success = false;
        if( !has_cable ) {
            add_msg_if_player( m_info,
                               _( "You need a jumper cable connected to a power source to drain power from it." ) );
        } else {
            for( const item_location &cable : cables ) {
                if( cable->has_no_links() ) {
                    free_cable = true;
                } else if( cable->link_has_states( link_state::no_link, link_state::bio_cable ) ) {
                    add_msg_if_player( m_info,
                                       _( "You have a cable attached to your CBM but it also has to be connected to a power source." ) );
                } else if( cable->link_has_states( link_state::solarpack, link_state::bio_cable ) ) {
                    add_msg_activate();
                    success = true;
                    add_msg_if_player( m_info,
                                       _( "You are attached to a solar pack.  It will charge you if it's unfolded and in sunlight." ) );
                } else if( cable->link_has_states( link_state::ups, link_state::bio_cable ) ) {
                    add_msg_activate();
                    success = true;
                    add_msg_if_player( m_info,
                                       _( "You are attached to a UPS.  It will charge you if it has some juice in it." ) );
                } else if( cable->link_has_states( link_state::bio_cable, link_state::vehicle_battery ) ||
                           cable->link_has_states( link_state::bio_cable, link_state::vehicle_port ) ) {
                    add_msg_activate();
                    success = true;
                    add_msg_if_player( m_info,
                                       _( "You are attached to a vehicle.  It will charge you if it has some juice in it." ) );
                } else if( cable->link_has_states( link_state::solarpack, link_state::automatic ) ||
                           cable->link_has_states( link_state::ups, link_state::automatic ) ) {
                    add_msg_if_player( m_info,
                                       _( "You have a cable attached to a portable power source, but you also need to connect it to your CBM." ) );
                } else if( cable->link_has_states( link_state::automatic, link_state::vehicle_battery ) ||
                           cable->link_has_states( link_state::automatic, link_state::vehicle_port ) ) {
                    add_msg_if_player( m_info,
                                       _( "You have a cable attached to a vehicle, but you also need to connect it to your CBM." ) );
                }
            }

            if( free_cable && !success ) {
                add_msg_if_player( m_info,
                                   _( "You have at least one free cable in your inventory that you could use to connect yourself." ) );
            }
        }
        if( !success && bio.auto_shutdown ) {
            refund_power();
            bio.powered = false;
            return false;
        }
    } else {
        add_msg_activate();

        const std::vector<bionic_id> &deactivated_bionics = bio.info().autodeactivated_bionics;
        if( !deactivated_bionics.empty() ) {
            for( bionic &it : *my_bionics ) {
                if( std::find( deactivated_bionics.begin(), deactivated_bionics.end(),
                               it.id ) != deactivated_bionics.end() ) {
                    if( it.powered ) {
                        it.powered = false;
                        add_msg_if_player( m_info, _( "Your %s automatically turn off." ), it.info().name );
                    }
                }
            }
        }
    }
    return finish_activation();
}
