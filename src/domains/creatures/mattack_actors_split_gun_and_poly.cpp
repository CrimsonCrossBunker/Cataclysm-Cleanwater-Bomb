#include "domains/creatures/mattack_actors.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/combat/damage.h"
#include "domains/systems/magic.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/generic_factory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/combat/melee.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"

#include "domains/creatures/mattack_actors_split_internal.h"

static const efftype_id effect_laserlocked( "laserlocked" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_sensor_stun( "sensor_stun" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_targeted( "targeted" );
static const efftype_id effect_was_laserlocked( "was_laserlocked" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const itype_id itype_backpack( "backpack" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_throw( "throw" );

gun_actor::gun_actor() : description( to_translation( "The %1$s fires its %2$s!" ) ),
    targeting_sound( to_translation( "beep-beep-beep!" ) )
{
}

void gun_actor::load_internal( const JsonObject &obj, const std::string & )
{
    obj.read( "gun_type", gun_type, true );

    obj.read( "ammo_type", ammo_type );

    if( obj.has_array( "fake_skills" ) ) {
        for( JsonArray cur : obj.get_array( "fake_skills" ) ) {
            fake_skills[skill_id( cur.get_string( 0 ) )] = cur.get_int( 1 );
        }
    }

    optional( obj, was_loaded, "fake_str", fake_str, 8 );
    optional( obj, was_loaded, "fake_dex", fake_dex, 8 );
    optional( obj, was_loaded, "fake_int", fake_int, 8 );
    optional( obj, was_loaded, "fake_per", fake_per, 8 );

    for( JsonArray mode : obj.get_array( "ranges" ) ) {
        if( mode.size() < 2 || mode.get_int( 0 ) > mode.get_int( 1 ) ) {
            obj.throw_error_at( "ranges", "incomplete or invalid range specified" );
        }
        ranges.emplace( std::make_pair<int, int>( mode.get_int( 0 ), mode.get_int( 1 ) ),
                        gun_mode_id( mode.size() > 2 ? mode.get_string( 2 ) : "" ) );
    }

    if( obj.has_member( "condition" ) ) {
        read_condition( obj, "condition", condition, false );
        has_condition = true;
    }

    obj.read( "max_ammo", max_ammo );

    obj.read( "move_cost", move_cost );

    obj.read( "description", description );
    obj.read( "failure_msg", failure_msg );
    if( !obj.read( "no_ammo_sound", no_ammo_sound ) ) {
        no_ammo_sound = to_translation( "Click." );
    }

    obj.read( "targeting_cost", targeting_cost );

    obj.read( "require_targeting_player", require_targeting_player );
    obj.read( "require_targeting_npc", require_targeting_npc );
    obj.read( "require_targeting_monster", require_targeting_monster );

    obj.read( "targeting_timeout", targeting_timeout );
    obj.read( "targeting_timeout_extend", targeting_timeout_extend );

    if( !obj.read( "targeting_sound", targeting_sound ) ) {
        targeting_sound = to_translation( "Beep." );
    }

    obj.read( "targeting_volume", targeting_volume );

    laser_lock = obj.get_bool( "laser_lock", false );

    obj.read( "target_moving_vehicles", target_moving_vehicles );

    obj.read( "require_sunlight", require_sunlight );
}

std::unique_ptr<mattack_actor> gun_actor::clone() const
{
    return std::make_unique<gun_actor>( *this );
}

int gun_actor::get_max_range()  const
{
    int max_range = 0;
    for( const auto &e : ranges ) {
        max_range = std::max( { max_range, e.first.first, e.first.second } );
    }

    add_msg_debug( debugmode::DF_MATTACK, "Max range %d", max_range );
    return max_range;
}

bool gun_actor::try_return_fire( monster &z, const tripoint_bub_ms &fire_point,
                                 int distance_to_source, int dispersion ) const
{
    sounds::sound( z.world(), z.pos_bub(), 50, sounds::sound_t::alert,
                   _( "Detected shots from unseen attacker, return fire mode engaged." ) );
    if( get_max_range() < distance_to_source ) {
        return false;
    }
    return shoot( z, fire_point, gun_mode_DEFAULT, dispersion );
}

bool gun_actor::call( monster &z ) const
{
    map &here = ccb::internal::mattack_actors_split::target_map( z );

    Creature *target;
    tripoint_bub_ms aim_at;
    bool untargeted = false;

    if( has_condition ) {
        dialogue d( talker::create( &z ), nullptr );
        if( !condition( d ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Attack conditionals failed" );
            return false;
        }
    }

    if( z.friendly ) {
        int max_range = get_max_range();

        int hostiles; // hostiles which cannot be engaged without risking friendly fire
        target = z.auto_find_hostile_target( max_range, hostiles );
        if( !target ) {
            if( hostiles > 0 ) {
                add_msg_if_player_sees( z, m_warning,
                                        n_gettext( "Pointed in your direction, the %s emits an IFF warning beep.",
                                                   "Pointed in your direction, the %s emits %d annoyed sounding beeps.",
                                                   hostiles ),
                                        z.name(), hostiles );
            }
            return false;
        }
        aim_at = target->pos_bub( here );
    } else {
        target = z.attack_target();
        aim_at = target ? target->pos_bub( here ) : tripoint_bub_ms::zero;
        if( !target || !z.sees( here, *target ) || ( !target->monster_type_id().has_value() && !z.aggro_character ) ) {
            if( !target_moving_vehicles ) {
                return false;
            }
            untargeted = true; // no living targets, try to find moving car parts
            const std::set<tripoint_bub_ms> moving_veh_parts = ccb::domains::maps::get_moving_vehicle_targets( here
                ,  z, get_max_range() );
            if( moving_veh_parts.empty() ) {
                return false;
            }
            aim_at = random_entry( ( target != nullptr ? target->world() : nullptr ),  moving_veh_parts,
                                   tripoint_bub_ms() );
        }
    }

    if( target && z.is_underwater() && !target->is_underwater() &&
        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIM_UNDER, z.pos_bub() ) ) {
        return false;
    }

    const int dist = rl_dist( z.pos_bub(), aim_at );
    if( target ) {
        add_msg_debug( debugmode::DF_MATTACK, "Target %s at range %d", target->disp_name(), dist );
    } else {
        add_msg_debug( debugmode::DF_MATTACK, "Shooting at vehicle at range %d", dist );
    }

    for( const auto &e : ranges ) {
        if( dist >= e.first.first && dist <= e.first.second ) {
            if( untargeted || try_target( z, *target ) ) {
                return shoot( z, aim_at, e.second );
            }
        }
    }
    return false;
}

bool gun_actor::try_target( monster &z, Creature &target ) const
{
    ccb::sim::WorldRuntime *const rt = z.world();
    cata_assert( rt != nullptr );
    if( require_sunlight && !ccb::domains::game::is_in_sunlight( *rt, z.pos_bub() ) ) {
        add_msg_debug( debugmode::DF_MATTACK, "Requires sunlight" );
        if( ccb::sim::random::chance( target.world(),  3 ) ) {
            add_msg_if_player_sees( z, failure_msg.translated(), z.name() );
        }
        return false;
    }

    const bool require_targeting = target.matches_gun_targeting_mask(
                                       require_targeting_player, require_targeting_npc,
                                       require_targeting_monster );
    const bool not_targeted = require_targeting && !z.has_effect( effect_targeted );
    const bool not_laser_locked = require_targeting && laser_lock &&
                                  !target.has_effect( effect_was_laserlocked );

    if( not_targeted || not_laser_locked ) {
        if( targeting_volume > 0 && !targeting_sound.empty() ) {
            sounds::sound( z.world(), z.pos_bub(), targeting_volume, sounds::sound_t::alarm,
                           targeting_sound );
        }
        if( not_targeted ) {
            add_msg_debug( debugmode::DF_MATTACK, "%s targeted", target.disp_name() );
            z.add_effect( effect_targeted, time_duration::from_turns( targeting_timeout ) );
        }
        if( not_laser_locked ) {
            add_msg_debug( debugmode::DF_MATTACK, "%s laser-locked", target.disp_name() );
            target.add_effect( effect_laserlocked, time_duration::from_turns( targeting_timeout ) );
            target.add_effect( effect_was_laserlocked, time_duration::from_turns( targeting_timeout ) );
            target.add_msg_if_player( m_warning,
                                      _( "You're not sure why you've got a laser dot on you…" ) );
        }

        z.mod_moves( -targeting_cost );
        return false;
    }

    if( require_targeting ) {
        z.add_effect( effect_targeted, time_duration::from_turns( targeting_timeout_extend ) );
    }
    if( laser_lock ) {
        // To prevent spamming laser locks when the player can tank that stuff somehow
        target.add_effect( effect_was_laserlocked, 5_turns );
    }
    return true;
}

bool gun_actor::shoot( monster &z, const tripoint_bub_ms &target, const gun_mode_id &mode,
                       int inital_recoil ) const
{
    itype_id mig_gun_type = item_controller->migrate_id( gun_type );
    item gun( mig_gun_type );
    ccb::domains::items::gun_set_mode( gun,  mode );
    const bool throwing = fake_skills.count( skill_throw ) != 0;
    const gun_mode firing_mode = ccb::domains::items::gun_current_mode( gun );
    const bool full_auto = !throwing && firing_mode.full_auto();
    std::string firing_turn_key;
    const time_point now = calendar::now( z.world() );
    const double second = to_seconds<double>( now - calendar::turn_zero );
    if( full_auto ) {
        // The gun is a temporary item for each attack. Store its cadence on the monster.
        firing_turn_key = "gun_rpm_fired_turn:" + mig_gun_type.str();
        const diag_value *previous = z.maybe_get_value( firing_turn_key );
        if( ( previous && previous->dbl() == second ) ||
            firing_mode.shots_available( now ) == 0 ) {
            return false;
        }
    }

    itype_id ammo = item_controller->migrate_id( ammo_type );
    if( ammo.is_null() ) {
        if( ccb::domains::items::magazine_integral( gun ) ) {
            ammo = gun.ammo_default();
        } else {
            ammo = item( ccb::domains::items::magazine_default( gun ) ).ammo_default();
        }
    }

    if( !ammo.is_null() ) {
        if( ccb::domains::items::magazine_integral( gun ) ) {
            gun.ammo_set( ammo, z.ammo[ammo_type] );
        } else {
            item mag( ccb::domains::items::magazine_default( gun ) );
            mag.ammo_set( ammo, z.ammo[ammo_type] );
            gun.put_in( mag, pocket_type::MAGAZINE_WELL );
        }
    }

    if( z.has_effect( effect_stunned ) || z.has_effect( effect_psi_stunned ) ||
        z.has_effect( effect_sensor_stun ) ) {
        return false;
    }

    add_msg_debug( debugmode::DF_MATTACK, "%d ammo (%s) remaining", z.ammo[ammo_type],
                   ccb::domains::items::ammo_sort_name( gun ) );

    if( !ccb::domains::items::ammo_sufficient( gun,  nullptr ) ) {
        if( !no_ammo_sound.empty() ) {
            sounds::sound( z.world(), z.pos_bub(), 10, sounds::sound_t::combat, no_ammo_sound );
        }
        return false;
    }
    z.mod_moves( -move_cost );
    standard_npc tmp( z.world(), _( "The " ) + z.name(), z.pos_bub(), {}, 8,
                      fake_str, fake_dex, fake_int, fake_per );
    tmp.inventory_state().worn.wear_item( tmp, item( itype_backpack ), false, false, true, true );
    tmp.set_fake( true );
    tmp.set_attitude( z.friendly ? NPCATT_FOLLOW : NPCATT_KILL );

    tmp.body_state().recoil = inital_recoil; // set initial recoil
    for( const auto &pr : fake_skills ) {
        tmp.set_skill_level( pr.first, pr.second );
    }

    tmp.set_wielded_item( gun );

    add_msg_if_player_sees( z, m_warning, description.translated(), z.name(),
                            tmp.get_wielded_item()->tname() );

    add_msg_debug( debugmode::DF_MATTACK,
                   "Temp NPC:\nSTR %d, DEX %d, INT %d, PER %d\nGun skill (%s) %d",
                   tmp.get_str(), tmp.get_dex(), tmp.get_int(), tmp.get_per(),
                   ccb::domains::items::gun_skill( gun ).c_str(), static_cast<int>( tmp.get_skill_level( throwing ? skill_throw :
                           skill_gun ) ) );

    if( throwing ) {
        tmp.throw_item( target, item( ammo, calendar::now( z.world() ), 1 ) );
        z.ammo[ammo_type]--;
    } else {
        if( full_auto ) {
            z.set_value( firing_turn_key, second );
        }
        const gun_mode active_mode = ccb::domains::items::gun_current_mode( *(tmp.get_wielded_item()) );
        const int fired = tmp.fire_gun( ccb::internal::mattack_actors_split::target_map( z ), target, active_mode );
        z.ammo[ammo_type] -= fired;
        if( active_mode.fixed_burst() ) {
            z.mod_moves( -firearm_burst_move_cost( std::max( 1, fired ), active_mode.rpm, z.get_speed() ) );
        }
    }
    return true;
}

void polymorph_special::load_internal( const JsonObject &jo, const std::string &/*src*/ )
{
    // required
    mon_id = mtype_id( jo.get_string( "mon_id" ) );

    // optional, default true
    optional( jo, was_loaded, "poly_keep_speed", keep_speed, true );
    optional( jo, was_loaded, "poly_keep_hp", keep_hp, true );
    optional( jo, was_loaded, "poly_keep_anger", keep_anger, true );

    if( jo.has_member( "condition" ) ) {
        read_condition( jo, "condition", condition, false );
        has_condition = true;
    }
}

bool polymorph_special::call( monster &z ) const
{
    const int old_speed = z.get_speed_base();
    const int old_hp = z.get_hp();
    const int old_anger = z.anger;

    z.poly( mon_id );

    if( keep_speed ) {
        z.set_speed_base( old_speed );
    }
    if( keep_hp ) {
        z.set_hp( old_hp );
    }
    if( keep_anger ) {
        z.anger = old_anger;
    }

    return true;
}

std::unique_ptr<mattack_actor> polymorph_special::clone() const
{
    return std::make_unique<polymorph_special>( *this );
}

bool Creature::grab_effect_matches_grabber( const monster &mon, const effect &eff ) const
{
    return mon.has_effect( ccb::internal::mattack_actors_split::effect_grabbing_id() ) &&
           mon.grabbed_limbs.find( eff.get_bp().id() ) != mon.grabbed_limbs.end();
}

bool monster::grab_effect_matches_grabber( const monster &, const effect & ) const
{
    return true;
}

bool monster::rejects_additional_grab() const
{
    return true;
}

void Character::on_grab_throw_pocket_spill( const monster &z )
{
    if( mind_.player_session == nullptr ) {
        return;
    }
    std::vector<item_pocket *> pd = inventory_state().worn.grab_drop_pockets();
    if( !pd.empty() ) {
        int index = ccb::sim::random::range( z.world(),  0, pd.size() - 1 );
        int chance = ccb::sim::random::range( z.world(),  0, z.type->melee_sides * z.type->melee_dice );
        int sturdiness = ccb::sim::random::range( z.world(),  0, pd[index]->get_pocket_data()->ripoff );
        if( sturdiness < chance ) {
            float path_distance = rng_float( z.world(),  0, 1.0 );
            tripoint_rel_ms vector = pos_bub() - z.pos_bub();
            vector = { vector.x() * path_distance, vector.y() * path_distance, vector.z() * path_distance };
            pd[index]->spill_contents( &ccb::internal::mattack_actors_split::target_map( z ), z.pos_bub() + vector );
            ccb::sim::messages::push( z.world(),  m_bad,
                                      _( "As you hit the ground something comes loose and is knocked away from you!" ) );
            ccb::sim::prompts::notify_gameplay_popup(
                "mattack_actors::knock_loose",
                _( "As you hit the ground something comes loose and is knocked away from you!" ) );
        }
    }
}
