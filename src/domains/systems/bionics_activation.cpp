#include "domains/character/bionics.h"
#include "domains/game/world_ops.h"
#include "domains/systems/systems_internal.h"

#include "domains/vehicles/radio_car_control.h"
#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_study_loot.h"
#include "domains/character/avatar_action.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bionic_activation.h"
#include "domains/items/item_disposition.h"
#include "domains/character/bionic_water_activity.h"
#include "domains/character/bionic_world_effects.h"
#include "domains/character/character_action_guard.h"
#include "sim/world/world_session_hooks.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/combat/dispersion.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/character/character.h"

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

namespace
{

struct bionic_activation_ctx {
    Character &who;
    const character_action_guard &lifetime;
    const safe_reference<Creature> &char_ref;
    bionic_uid activation_uid;
    units::energy activation_cost;
    bool eff_only;
    bool mounted;
    bool *close_bionics_ui;
    const bionic_activation_choices *choices;

    void add_msg_activate( const bionic &bio ) const {
        if( !eff_only ) {
            who.add_msg_if_player( m_info, _( "You activate your %s." ), bio.info().name );
        }
    }
    void refund_power() const {
        if( !eff_only ) {
            ccb::domains::character::mod_power_level( who, activation_cost );
        }
    }
    bool finish_activation() const {
        if( !lifetime || !char_ref ) {
            return false;
        }
        const std::optional<bionic *> current_bionic = who.find_bionic_by_uid( activation_uid );
        if( !current_bionic ) {
            return false;
        }
        const bionic &current = **current_bionic;
        const bool refresh_items = current.has_weapon() || !current.info().passive_pseudo_items.empty() ||
                                   !current.info().toggled_pseudo_items.empty();
        who.body_state().bio_flag_cache.clear();
        who.calc_encumbrance();
        if( refresh_items ) {
            ccb::domains::character::invalidate_pseudo_items( who );
            who.invalidate_crafting_inventory();
        }
        return true;
    }
};

std::optional<bool> handle_bionic_preactivation( Character &ch,
        const character_action_guard &lifetime,
        bionic &initial_bio, bool eff_only, bool *close_bionics_ui,
        const bionic_activation_choices *choices )
{
    if( !eff_only && ch.world() != nullptr && ch.world()->mp_hooks() != nullptr &&
        &ch == ch.world()->primary_avatar() ) {
        if( const auto client = ch.world()->mp_hooks()->client_activate_bionic( *ch.world(), initial_bio,
                                choices ) ) {
            if( *client && close_bionics_ui ) {
                *close_bionics_ui = true;
            }
            return *client;
        }
    }
    if( choices && !valid_bionic_activation_choices( ch, initial_bio, *choices ) ) {
        return false;
    }
    const bool is_local_u = ch.world() != nullptr && &ch == ch.world()->primary_avatar();
    if( !choices && ( bionic_requires_adjacent_target( initial_bio.id ) ||
                      initial_bio.id == bio_water_extractor ||
                      ( is_local_u && initial_bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) ) ) {
        if( !is_local_u ) {
            return false;
        }
        const bionic_uid uid = initial_bio.get_uid();
        const auto selected = query_bionic_activation_choices( ch, initial_bio );
        const auto current = lifetime ? ch.find_bionic_by_uid( uid ) : std::nullopt;
        // Target selection may pump input/network updates; re-resolve the CBM.
        return selected && current &&
               ch.activate_bionic( **current, eff_only, close_bionics_ui, &*selected );
    }
    return std::nullopt;
}

bool handle_bionic_uninstall( Character &ch, bionic &initial_bio,
                              const safe_reference<Creature> &char_ref, bool *close_bionics_ui )
{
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
    ccb::domains::character::perform_uninstall( ch, initial_bio, difficulty, success_positive,
            pl_skill_big );
    if( !char_ref ) {
        return false;
    }
    ch.body_state().bio_flag_cache.clear();
    ch.calc_encumbrance();
    return true;
}

std::optional<bool> activate_gun_or_weapon_bionic( const bionic_activation_ctx &ctx, bionic &bio )
{
    Character &ch = ctx.who;
    if( bio.info().has_flag( json_flag_BIONIC_GUN ) ) {
        if( !bio.has_weapon() ) {
            debugmsg( "tried to activate gun bionic \"%s\" without fake_weapon", bio.info().id.str() );
            return false;
        }
        if( ccb::domains::items::get_gun_bionic_drain( bio.get_weapon() ) > ch.get_power_level() ) {
            ch.add_msg_if_player( m_info, _( "You need at least %s of bionic power to fire the %s!" ),
                                  units::display( ccb::domains::items::get_gun_bionic_drain( bio.get_weapon() ) ),
                                  bio.get_weapon().tname() );
            return false;
        }
        ctx.add_msg_activate( bio );
        if( ctx.close_bionics_ui ) {
            *ctx.close_bionics_ui = true;
        }
        if( ch.mind().activity.execution() == activity_execution::authoritative ) {
            // The owned firearm session supplies targeting and retains the fake gun.
            return ctx.finish_activation();
        }
        if( ch.world() == nullptr || &ch != ch.world()->primary_avatar() ) {
            return false;
        }
        avatar_action::fire_ranged_bionic( ch, bio.get_weapon(), ctx.activation_uid );
        return ctx.finish_activation();
    }
    if( !bio.info().has_flag( json_flag_BIONIC_WEAPON ) ) {
        return std::nullopt;
    }
    if( !bio.has_weapon() ) {
        debugmsg( "tried to activate weapon bionic \"%s\" without fake_weapon", bio.info().id.str() );
        ctx.refund_power();
        bio.powered = false;
        return false;
    }
    if( ch.inventory_state().weapon.has_flag( flag_NO_UNWIELD ) ) {
        if( ccb::domains::character::get_weapon_bionic_uid( ch ) ) {
            if( std::optional<bionic *> bio_opt = ch.find_bionic_by_uid(
                    ccb::domains::character::get_weapon_bionic_uid( ch ) ) ) {
                const bool deactivated = ch.deactivate_bionic( **bio_opt, ctx.eff_only );
                if( !ctx.lifetime || !ctx.char_ref ) {
                    return false;
                }
                const std::optional<bionic *> current_activation = ch.find_bionic_by_uid( ctx.activation_uid );
                if( !current_activation ) {
                    ctx.refund_power();
                    return false;
                }
                if( deactivated ) {
                    // restore state and try again
                    ctx.refund_power();
                    ( **current_activation ).powered = false;
                    // note: deep recursion is not possible, as `deactivate_bionic` won't return true second time
                    return ch.activate_bionic( **current_activation, ctx.eff_only, ctx.close_bionics_ui, ctx.choices );
                }
                ch.add_msg_if_player( m_info, _( "Deactivate your %s first!" ),
                                      ch.inventory_state().weapon.tname() );
                ctx.refund_power();
                ( **current_activation ).powered = false;
                return false;
            } else {
                debugmsg( "Can't find currently activated weapon bionic with UID %d",
                          ccb::domains::character::get_weapon_bionic_uid( ch ) );
                ch.body_state().weapon_bionic_uid = 0;
                ch.set_wielded_item( item() );
                ctx.refund_power();
                bio.powered = false;
                return false;
            }
        }
        ch.add_msg_if_player( m_info, _( "Deactivate your %s first!" ),
                              ch.inventory_state().weapon.tname() );
        ctx.refund_power();
        bio.powered = false;
        return false;
    }
    if( !ch.inventory_state().weapon.is_null() ) {
        const std::string query = string_format( _( "Stop wielding %s?" ),
                                  ch.inventory_state().weapon.tname() );
        const bool disposed = ctx.choices ? execute_item_disposition( ch,
                              item_location( ch, &ch.inventory_state().weapon ), *ctx.choices->unwield ) :
                              ch.dispose_item( item_location( ch, &ch.inventory_state().weapon ), query );
        if( !ctx.lifetime || !ctx.char_ref ) {
            return false;
        }
        const std::optional<bionic *> current_activation = ch.find_bionic_by_uid( ctx.activation_uid );
        if( !current_activation ) {
            ctx.refund_power();
            return false;
        }
        if( !disposed ) {
            ctx.refund_power();
            ( **current_activation ).powered = false;
            return false;
        }
        bionic &post_dispose_bio = **current_activation;
        if( !ctx.eff_only ) {
            ch.add_msg_if_player( m_info, _( "You activate your %s." ), post_dispose_bio.info().name );
        }
        ch.set_wielded_item( post_dispose_bio.get_weapon() );
        ch.get_wielded_item()->invlet = '#';
        ch.body_state().weapon_bionic_uid = post_dispose_bio.get_uid();
        return ctx.finish_activation();
    }
    ctx.add_msg_activate( bio );
    ch.set_wielded_item( bio.get_weapon() );
    ch.get_wielded_item()->invlet = '#';
    ch.body_state().weapon_bionic_uid = bio.get_uid();
    return ctx.finish_activation();
}

std::optional<bool> activate_body_and_env_bionic( const bionic_activation_ctx &ctx, bionic &bio,
        map &here )
{
    Character &ch = ctx.who;
    if( bio.id == bio_evap ) {
        if( ch.is_underwater() ) {
            ch.add_msg_if_player( m_info,
                                  _( "There's a lot of water around you already, no need to use your %s." ), bio.info().name );
            bio.powered = false;
            return false;
        }
        ctx.add_msg_activate( bio );
        weather_manager *const weather = ch.world() != nullptr ? ch.world()->weather() : nullptr;
        if( weather == nullptr ) {
            bio.powered = false;
            return false;
        }
        const w_point weatherPoint = *weather->weather_precise;
        int humidity = get_local_humidity( weatherPoint.humidity, weather->weather_id,
                                           ccb::domains::game::is_sheltered( *ch.world(), &here, ch.pos_bub() ) );
        // thirst units = 5 mL
        int water_available = std::lround( humidity * 3.0 / 100.0 );
        if( water_available == 0 ) {
            bio.powered = false;
            ch.add_msg_if_player( m_bad,
                                  _( "There is not enough humidity in the air for your %s to function." ), bio.info().name );
            return false;
        } else if( water_available == 1 ) {
            ch.add_msg_if_player( m_mixed,
                                  _( "Your %s issues a low humidity warning.  Efficiency will be reduced." ), bio.info().name );
        }
    } else if( bio.id == bio_cqb ) {
        ctx.add_msg_activate( bio );
        const bool selected = ctx.choices ? execute_martial_style_choice( ch,
                              *ctx.choices->martial_style ) :
                              ( ch.world() == nullptr || &ch != ch.world()->primary_avatar() ) ||
                              ch.progression().martial_arts_data->pick_style( ch );
        if( !ctx.lifetime ) {
            return false;
        }
        if( !selected ) {
            if( const auto current = ch.find_bionic_by_uid( ctx.activation_uid ) ) {
                ( *current )->powered = false;
            }
            ch.add_msg_if_player( m_info, _( "You change your mind and turn it off." ) );
            return false;
        }
    } else if( bio.id == bio_resonator ) {
        ctx.add_msg_activate( bio );
        if( !bionic_resonance( ch, here ) ) {
            return false;
        }
        ch.mod_moves( -100 );
    } else if( bio.id == bio_teleport ) {
        if( ctx.mounted ) {
            ctx.refund_power();
            ch.add_msg_if_player( m_info, _( "You cannot activate %s while mounted." ), bio.info().name );
            return false;
        }
        ctx.add_msg_activate( bio );
        teleport::teleport_creature( ch );
        ch.mod_moves( -100 );
    } else if( bio.id == bio_blood_anal ) {
        ctx.add_msg_activate( bio );
        ccb::domains::character::conduct_blood_analysis( ch );
    } else if( bio.id == bio_torsionratchet ) {
        ctx.add_msg_activate( bio );
        bool has_bionic_limbs = false;
        for( const bodypart_id &bp : ch.get_all_body_parts() ) {
            if( bp->has_flag( json_flag_BIONIC_LIMB ) ) {
                has_bionic_limbs = true;
            }
        }
        ch.add_msg_if_player( m_info, _( "Your torsion ratchets lock onto your joints." ) );
        if( has_bionic_limbs ) {
            ch.add_msg_if_player( m_bad, _( "Your torsion ratchets are straining your bionic limbs!" ) );
        }
    } else if( bio.id == bio_jointservo ) {
        ctx.add_msg_activate( bio );
        ch.add_msg_if_player( m_info, _( "You can now run faster, assisted by joint servomotors." ) );
    } else if( bio.id == bio_geiger ) {
        ctx.add_msg_activate( bio );
        ch.add_msg_if_player( m_info, _( "Your radiation level: %d" ), ch.get_rad() );
    } else if( bio.id == bio_radscrubber ) {
        ctx.add_msg_activate( bio );
        if( ch.get_rad() > 4 ) {
            ch.mod_rad( -5 );
        } else {
            ch.set_rad( 0 );
        }
    } else {
        return std::nullopt;
    }
    return ctx.finish_activation();
}

std::optional<bool> activate_targeted_and_world_bionic( const bionic_activation_ctx &ctx,
        bionic &bio, map &here, Character *player_character )
{
    Character &ch = ctx.who;
    if( bio.id == bio_lighter ) {
        std::optional<tripoint_bub_ms> pnt;
        if( ctx.choices ) {
            pnt = here.get_bub( *ctx.choices->target );
        } else if( const std::optional<ccb::protocol::world_coord> wc =
                       ccb::sim::prompts::choose_adjacent_tile( _( "Start a fire where?" ) ) ) {
            pnt = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
        if( pnt && ccb::domains::maps::is_flammable( here, *pnt ) && !here.get_field( *pnt, fd_fire ) ) {
            ctx.add_msg_activate( bio );
            here.add_field( *pnt, fd_fire, 1, 0_turns, true, effect_source( &ch ) );
            if( !ctx.lifetime ) {
                return false;
            }
            if( ccb::domains::character::has_unfulfilled_pyromania( ch ) ) {
                ccb::domains::character::fulfill_pyromania_msg( ch, _( "You happily light a fire." ), 5, 10,
                        3_hours, 2_hours );
            }
            ch.mod_moves( -100 );
        } else {
            ctx.refund_power();
            ch.add_msg_if_player( m_info, _( "There's nothing to light there." ) );
            return false;
        }
    } else if( bio.id == bio_emp ) {
        std::optional<tripoint_bub_ms> pnt;
        if( ctx.choices ) {
            pnt = here.get_bub( *ctx.choices->target );
        } else if( const std::optional<ccb::protocol::world_coord> wc =
                       ccb::sim::prompts::choose_adjacent_tile( _( "Create an EMP where?" ) ) ) {
            pnt = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
        if( pnt ) {
            ctx.add_msg_activate( bio );
            if( here.world() != nullptr ) {
                explosion_handler::emp_blast( *here.world(), *pnt );
            }
            if( !ctx.lifetime ) {
                return false;
            }
            ch.mod_moves( -100 );
        } else {
            ctx.refund_power();
            return false;
        }
    } else if( bio.id == bio_water_extractor ) {
        const bool owned = ch.mind().activity.execution() == activity_execution::authoritative;
        ch.assign_activity( bionic_water_activity_actor( *ctx.choices->water_corpse,
                            ctx.activation_uid, ctx.eff_only ? 0_kJ : ctx.activation_cost ) );
        if( !ctx.lifetime ) {
            return false;
        }
        if( owned && ctx.close_bionics_ui ) {
            *ctx.close_bionics_ui = true;
        }
        if( !owned && !run_local_bionic_water( ch ) ) {
            return false;
        }
        if( !ctx.lifetime ) {
            return false;
        }
    } else if( bio.id == bio_magnet ) {
        ctx.add_msg_activate( bio );
        if( !bionic_magnetic_attraction( ch, here ) ) {
            return false;
        }
        ch.mod_moves( -100 );
    } else if( bio.id == bio_lockpick ) {
        const std::optional<tripoint_bub_ms> target = ctx.choices ?
                std::make_optional( here.get_bub( *ctx.choices->target ) ) :
                ( player_character != nullptr && &ch == player_character ) ?
                lockpick_activity_actor::select_location( *player_character ) : std::nullopt;
        if( target.has_value() ) {
            ctx.add_msg_activate( bio );
            ch.assign_activity( lockpick_activity_actor::use_bionic( here.get_abs( *target ),
                                ctx.activation_uid ) );
            if( ctx.close_bionics_ui ) {
                *ctx.close_bionics_ui = true;
            }
        } else {
            ctx.refund_power();
            return false;
        }
    } else if( bio.id == bio_flashbang ) {
        ctx.add_msg_activate( bio );
        if( ccb::sim::WorldRuntime *const rt = ch.world() != nullptr ? ch.world() : here.world() ) {
            explosion_handler::flashbang( *rt, ch.pos_bub(), &ch );
        }
        if( !ctx.lifetime ) {
            return false;
        }
        ch.mod_moves( -100 );
    } else if( bio.id == bio_shockwave ) {
        ctx.add_msg_activate( bio );
        if( ccb::sim::WorldRuntime *const rt = ch.world() != nullptr ? ch.world() : here.world() ) {
            explosion_handler::shockwave( *rt, ch.pos_bub(), 3, 4, 2, 8, &ch );
        }
        if( !ctx.lifetime ) {
            return false;
        }
        ch.add_msg_if_player( m_neutral, _( "You unleash a powerful shockwave!" ) );
        ch.mod_moves( -100 );
    } else {
        return std::nullopt;
    }
    return ctx.finish_activation();
}

bool activate_meteorologist_bionic( const bionic_activation_ctx &ctx, const bionic &bio, map &here )
{
    Character &ch = ctx.who;
    ctx.add_msg_activate( bio );
    int vehwindspeed = 0;
    if( optional_vpart_position vp = here.veh_at( ch.pos_bub() ) ) {
        vehwindspeed = std::abs( vp->vehicle().velocity / 100 );
    }
    if( ch.world() == nullptr || ch.world()->overmaps() == nullptr ||
        ch.world()->weather() == nullptr ) {
        return false;
    }
    overmapbuffer &omb = *ch.world()->overmaps();
    const oter_id &cur_om_ter = omb.ter( ch.pos_abs_omt() );
    weather_manager &weather = *ch.world()->weather();
    const bool sheltered = ccb::domains::game::is_sheltered( *ch.world(), &here, ch.pos_bub() );
    const units::temperature player_local_temp = weather.get_temperature( ch.pos_bub() );
    const int windpower = get_local_windpower( &here, weather.windspeed + vehwindspeed, cur_om_ter,
                          ch.pos_abs(), weather.winddirection, sheltered );
    ch.add_msg_if_player( m_info, _( "Temperature: %s." ), print_temperature( player_local_temp ) );
    const w_point weatherPoint = *weather.weather_precise;
    ch.add_msg_if_player( m_info, _( "Relative Humidity: %s." ), print_humidity(
                              get_local_humidity( weatherPoint.humidity, weather.weather_id,
                                      sheltered ) ) );
    ch.add_msg_if_player( m_info, _( "Pressure: %s." ),
                          print_pressure( static_cast<int>( weatherPoint.pressure ) ) );
    ch.add_msg_if_player( m_info, _( "Wind Speed: %.1f %s." ), convert_velocity( windpower * 100,
                          VU_WIND ),
                          velocity_units( VU_WIND ) );
    ch.add_msg_if_player( m_info, _( "Feels Like: %s." ), print_temperature( player_local_temp +
                          get_local_windchill( weatherPoint.temperature, weatherPoint.humidity, windpower ) ) );
    ch.add_msg_if_player( m_info, _( "Wind Direction: From the %s." ),
                          get_dirstring( weather.winddirection ) );
    return true;
}

bool activate_remote_and_other_bionic( const bionic_activation_ctx &ctx, bionic &bio, map &here )
{
    Character &ch = ctx.who;
    if( bio.id == bio_meteorologist ) {
        if( !activate_meteorologist_bionic( ctx, bio, here ) ) {
            return false;
        }
    } else if( bio.id == bio_remote ) {
        if( ctx.choices ) {
            ctx.add_msg_activate( bio );
            const bool executed = execute_bionic_remote_choices( ch, ctx.activation_uid, *ctx.choices );
            return ctx.finish_activation() && executed;
        }
        const int choice = ccb::internal::bionics_split::prompt_bio_remote_choice( ch.world() );
        if( ch.world() != nullptr && ccb::sim::active_choice_session( ch.world() ) != nullptr &&
            ccb::sim::active_choice_session( ch.world() )->has_pending_choice() ) {
            ctx.refund_power();
            bio.powered = false;
            return false;
        }
        ctx.add_msg_activate( bio );
        if( choice >= 0 && choice <= 1 ) {
            item ctr = item( choice == 0 ? itype_remotevehcontrol : itype_radiocontrol, calendar::turn_zero );
            ctr.charges = units::to_kilojoule( ch.get_power_level() );
            // The facade has no physical battery. Let native tool consumption
            // draw its one charge from this operator's CBM power exactly once.
            ctr.set_flag( flag_USES_BIONIC_POWER );
            ch.invoke_item( &ctr, choice == 0 ? "REMOTEVEH" : "RADIOCONTROL" );
            if( !ctx.char_ref ) {
                return false;
            }
            const std::optional<bionic *> current_bionic = ch.find_bionic_by_uid( ctx.activation_uid );
            if( !current_bionic ) {
                return false;
            }
            ( **current_bionic ).powered = ctr.active;
        } else {
            bio.powered = get_remote_vehicle( ch, here ) != nullptr || has_radio_car_control( ch, here );
        }
    } else if( bio.info().is_remote_fueled ) {
        std::vector<item_location> cables = ccb::domains::character::cache_get_items_with( ch,
                                            flag_CABLE_SPOOL );
        bool free_cable = false;
        bool success = false;
        if( cables.empty() ) {
            ch.add_msg_if_player( m_info,
                                  _( "You need a jumper cable connected to a power source to drain power from it." ) );
        } else {
            for( const item_location &cable : cables ) {
                if( ccb::domains::items::has_no_links( *cable ) ) {
                    free_cable = true;
                } else if( ccb::domains::items::link_has_states( *cable, link_state::no_link,
                           link_state::bio_cable ) ) {
                    ch.add_msg_if_player( m_info,
                                          _( "You have a cable attached to your CBM but it also has to be connected to a power source." ) );
                } else if( ccb::domains::items::link_has_states( *cable, link_state::solarpack,
                           link_state::bio_cable ) ) {
                    ctx.add_msg_activate( bio );
                    success = true;
                    ch.add_msg_if_player( m_info,
                                          _( "You are attached to a solar pack.  It will charge you if it's unfolded and in sunlight." ) );
                } else if( ccb::domains::items::link_has_states( *cable, link_state::ups,
                           link_state::bio_cable ) ) {
                    ctx.add_msg_activate( bio );
                    success = true;
                    ch.add_msg_if_player( m_info,
                                          _( "You are attached to a UPS.  It will charge you if it has some juice in it." ) );
                } else if( ccb::domains::items::link_has_states( *cable, link_state::bio_cable,
                           link_state::vehicle_battery ) ||
                           ccb::domains::items::link_has_states( *cable, link_state::bio_cable, link_state::vehicle_port ) ) {
                    ctx.add_msg_activate( bio );
                    success = true;
                    ch.add_msg_if_player( m_info,
                                          _( "You are attached to a vehicle.  It will charge you if it has some juice in it." ) );
                } else if( ccb::domains::items::link_has_states( *cable, link_state::solarpack,
                           link_state::automatic ) ||
                           ccb::domains::items::link_has_states( *cable, link_state::ups, link_state::automatic ) ) {
                    ch.add_msg_if_player( m_info,
                                          _( "You have a cable attached to a portable power source, but you also need to connect it to your CBM." ) );
                } else if( ccb::domains::items::link_has_states( *cable, link_state::automatic,
                           link_state::vehicle_battery ) ||
                           ccb::domains::items::link_has_states( *cable, link_state::automatic, link_state::vehicle_port ) ) {
                    ch.add_msg_if_player( m_info,
                                          _( "You have a cable attached to a vehicle, but you also need to connect it to your CBM." ) );
                }
            }
            if( free_cable && !success ) {
                ch.add_msg_if_player( m_info,
                                      _( "You have at least one free cable in your inventory that you could use to connect yourself." ) );
            }
        }
        if( !success && bio.auto_shutdown ) {
            ctx.refund_power();
            bio.powered = false;
            return false;
        }
    } else {
        ctx.add_msg_activate( bio );
        const std::vector<bionic_id> &deactivated_bionics = bio.info().autodeactivated_bionics;
        if( !deactivated_bionics.empty() ) {
            for( bionic &it : *ch.body_state().my_bionics ) {
                if( std::find( deactivated_bionics.begin(), deactivated_bionics.end(),
                               it.id ) != deactivated_bionics.end() && it.powered ) {
                    it.powered = false;
                    ch.add_msg_if_player( m_info, _( "Your %s automatically turn off." ), it.info().name );
                }
            }
        }
    }
    return ctx.finish_activation();
}

} // namespace

bool Character::activate_bionic( bionic &initial_bio, bool eff_only, bool *close_bionics_ui,
                                 const bionic_activation_choices *choices )
{
    const character_action_guard lifetime( *this );
    if( !lifetime ) {
        return false;
    }
    if( const std::optional<bool> pre = handle_bionic_preactivation(
                                            *this, lifetime, initial_bio, eff_only, close_bionics_ui, choices ) ) {
        return *pre;
    }
    const auto initial_activity = mind_.activity.identity_generation();
    const safe_reference<Creature> character_reference = get_safe_reference();
    const bionic_uid activation_uid = initial_bio.get_uid();
    const bool mounted = is_mounted();
    if( initial_bio.incapacitated_time > 0_turns ) {
        ccb::sim::messages::push( world(),  m_info, _( "Your %s is shorting out and can't be activated." ),
                                  initial_bio.info().name );
        return false;
    }
    if( !eff_only && initial_bio.info().activate_remove_cbm ) {
        return handle_bionic_uninstall( *this, initial_bio, character_reference, close_bionics_ui );
    }
    const bionic_id activated_bionic_id = initial_bio.id;
    const units::energy activation_cost = initial_bio.info().power_activate;
    // eff_only means only do the effect without messing with stats or displaying messages
    if( !eff_only ) {
        if( initial_bio.powered ) {
            // It's already on!
            return false;
        }
        if( !ccb::domains::character::enough_power_for( *this, initial_bio.id ) ) {
            add_msg_if_player( m_info, _( "You don't have the power to activate your %s." ),
                               initial_bio.info().name );
            return false;
        }
        const ccb::internal::bionics_split::bionic_fuels result =
            ccb::internal::bionics_split::bionic_fuel_check( *this, initial_bio, true );
        if( !result.can_be_on ) {
            return false;
        }
        if( !initial_bio.activate_spell( *this ) ) {
            // the spell this bionic uses was unable to be cast
            return false;
        }
        if( !lifetime || !character_reference ) {
            return false;
        }
        const std::optional<bionic *> spell_bionic = find_bionic_by_uid( activation_uid );
        if( !spell_bionic ) {
            return false;
        }
        bionic &current_bio = **spell_bionic;
        // We can actually activate now, do activation-y things
        ccb::domains::character::mod_power_level( *this, -activation_cost );
        current_bio.powered = current_bio.info().has_flag( json_flag_BIONIC_TOGGLED ) ||
                              current_bio.info().charge_time > 0_turns;
        if( current_bio.info().charge_time > 0_turns ) {
            current_bio.charge_timer = current_bio.info().charge_time;
        }
        if( !current_bio.id->enchantments.empty() ) {
            recalculate_enchantment_cache();
        }
    }
    ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook( "on_bionic_activated", {
        { "character", this },
        { "bionic", ccb::sim::scripting::DomainCallbackId{ "bionic", activated_bionic_id.str() } },
        { "bionic_uid", static_cast<std::int64_t>( activation_uid ) },
        { "activation_cost_millijoules", units::to_millijoule( activation_cost ) }
    } );
    if( !lifetime || !character_reference ) {
        return false;
    }
    const std::optional<bionic *> activated_bionic = find_bionic_by_uid( activation_uid );
    if( !activated_bionic ) {
        return false;
    }
    bionic &bio = **activated_bionic;
    const bionic_activation_ctx ctx{ *this, lifetime, character_reference, activation_uid,
                                     activation_cost, eff_only, mounted, close_bionics_ui, choices };
    if( choices && ( mind_.activity.identity_generation() != initial_activity || mind_.activity ||
                     !valid_bionic_activation_choices( *this, bio, *choices ) ) ) {
        ctx.refund_power();
        return false;
    }
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return false;
    }
    Character *const player_character = world()->primary_avatar();
    map &here = world()->current_map();
    // On activation effects go here
    bool activated = false;
    if( const std::optional<bool> res = activate_gun_or_weapon_bionic( ctx, bio ) ) {
        activated = *res;
    } else if( const std::optional<bool> res = activate_body_and_env_bionic( ctx, bio, here ) ) {
        activated = *res;
    } else if( const std::optional<bool> res = activate_targeted_and_world_bionic( ctx, bio, here,
               player_character ) ) {
        activated = *res;
    } else {
        activated = activate_remote_and_other_bionic( ctx, bio, here );
    }
    if( activated && lifetime ) {
        ccb::domains::character::notify_conditions_changed( *this );
    }
    return activated;
}
