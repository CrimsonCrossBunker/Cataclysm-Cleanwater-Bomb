#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/map/line.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_bash( "bash" );

static const fault_id fault_axle_broken( "fault_axle_broken" );
static const fault_id fault_cracked_rim( "fault_cracked_rim" );
static const fault_id fault_flat_tire_riding_on_rims( "fault_flat_tire_riding_on_rims" );
static const fault_id fault_punctured_tires( "fault_punctured_tires" );

static const flag_id json_flag_PUNCTURE_VEHICLE_WHEELS( "PUNCTURE_VEHICLE_WHEELS" );

static const skill_id skill_driving( "driving" );

static const trait_id trait_DEFT( "DEFT" );
static const trait_id trait_PROF_SKATER( "PROF_SKATER" );

static const trap_str_id tr_thick_ice( "tr_thick_ice" );

// Simple boilerplate extracted to a static to re-use.
static std::pair<double, double> item_hardness_calc( const item &it )
{
    // To prevent DBZ. A material's chip resist could well be 0!
    const double min_value_clamp = 0.001;
    const double max_value_clamp = 1000.0;
    // These are intentionally "reversed".
    double min_hardness = max_value_clamp;
    double max_hardness = min_value_clamp;
    const std::map<material_id, int> &mats = it.made_of();
    if( mats.empty() ) {
        // weird item, no defined materials. Just skip it.
        return std::make_pair( min_value_clamp, max_value_clamp );
    }
    for( const std::pair<const material_id, int> &mat_pair : mats ) {
        const double chip_resist = mat_pair.first->chip_resist();
        min_hardness = std::min( min_hardness, chip_resist );
        max_hardness = std::max( max_hardness, chip_resist );
    }
    min_hardness = std::clamp( min_hardness, min_value_clamp, max_value_clamp );
    max_hardness = std::clamp( max_hardness, min_value_clamp, max_value_clamp );
    return std::make_pair( min_hardness, max_hardness );
}

double vehicle::hit_probability( const item &it, const vehicle_part *vp_wheel )
{
    // We don't have item widths, so just go with length. This will cause long narrow items to cover the maximum
    // extent at all times, rather than account for orientation.
    const double item_coverage = to_millimeter( it.length() ) / 1000.0;

    const double wheel_coverage = static_cast<double>( vp_wheel->contact_area() ) / 100000.0;
    return std::min( wheel_coverage + item_coverage, 1.0 );
}

double ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( const vehicle &veh_self,  const item &it, const vehicle_part &vp_wheel )
{
    // We damage the tire, so we want to pick the weakest material
    double wheel_hardness = item_hardness_calc( vp_wheel.get_base() ).first;
    if( vp_wheel.info().has_flag( "RESIST_RUNOVER_DAMAGE" ) ) {
        // Wheels with the flag have double effective hardness due to their design, etc.
        wheel_hardness = wheel_hardness * 2.0;
    }
    // Items attempting to do damage use the best/hardest possible value, the pointy bits.
    const double item_hardness = item_hardness_calc( it ).second;
    // CCB: soften wheel damage from debris by using a sixth-power hardness
    // ratio capped at 0.2 instead of upstream's squared ratio.
    // It is exponentially more difficult for soft items to damage wheels, even if you're hitting a lot of them.
    const double chance_to_damage = std::min( std::pow( item_hardness / wheel_hardness, 6.0 ), 0.2 );
    add_msg_debug( debugmode::DF_VEHICLE_MOVE,
                   "Vehicle %s running over item %s."
                   "\n Chance to damage: %f%%."
                   "\n Item hardness: %f"
                   "\n Wheel hardness: %f",
                   veh_self.disp_name(), it.tname(), chance_to_damage * 100.0, item_hardness,
                   wheel_hardness );
    return chance_to_damage;
}

static void apply_tire_punctures( vehicle_part *vp_wheel, std::vector<std::string> *messages )
{
    if( vp_wheel->has_fault( fault_flat_tire_riding_on_rims ) ) { // Already in worst possible state.
        return;
    }

    if( !vp_wheel->has_fault( fault_punctured_tires ) ) {
        if( vp_wheel->fault_set( fault_punctured_tires ) ) {
            messages->emplace_back( string_format(
                                        _( "You hear a loud pop from below, and your vehicle suddenly start to wobble like crazy!" ) ) );
            return;
        }
    } else {
        // Already punctured, but get hit *again* --> chance to instantly set 100% flat
        if( vp_wheel->fault_set( fault_flat_tire_riding_on_rims ) ) {
            messages->emplace_back( string_format(
                                        _( "With a jolt, hitting something has blown out your tire!" ) ) );
            return;
        }
    }
}

static void apply_generic_wheel_fault( vehicle_part *vp_wheel, std::vector<std::string> *messages,
                                       const ccb::sim::WorldRuntime *world )
{
    if( vp_wheel->has_fault( fault_axle_broken ) ) { // Already in worst possible state.
        return;
    }

    // 90% chance to just crack rim on 'first' failure
    // 10% chance to go straight to broken axle on any 'first' failure
    // Wagon wheels are notorious for this kind of critical failure.
    if( !vp_wheel->has_fault( fault_cracked_rim ) && ccb::sim::random::ratio( world,  90, 100 ) ) {
        if( vp_wheel->fault_set( fault_cracked_rim ) ) {
            messages->emplace_back( string_format(
                                        _( "You hear a crunch as you run something over!" ) ) );
            return;
        }
    } else {
        if( vp_wheel->fault_set( fault_axle_broken ) ) {
            messages->emplace_back( string_format(
                                        _( "Your vehicle lurches as one of the wheels gives out!" ) ) );
            return;
        }
    }
}

static void apply_wheel_faults( vehicle_part *vp_wheel, std::vector<std::string> *messages,
                                const ccb::sim::WorldRuntime *world = nullptr )
{
    if( vp_wheel->faults_potential().count( fault_punctured_tires ) ) { // Most wheels
        apply_tire_punctures( vp_wheel, messages );
    } else if( vp_wheel->faults_potential().count( fault_cracked_rim ) ) { // Wooden cart wheels
        apply_generic_wheel_fault( vp_wheel, messages, world );
    }
}

void ccb::domains::vehicles::collision::damage_wheel_on_item( const vehicle &veh_self,  vehicle_part *vp_wheel, const item &it,
                                    std::vector<std::string> *messages )
{
    if( !it.has_flag( json_flag_PUNCTURE_VEHICLE_WHEELS ) ) {
        return;
    }
    if( veh_self.part_with_feature( veh_self.index_of_part( vp_wheel ), VPFLAG_TRAP_PROOF, true ) >= 0 ) {
        return;
    }

    const double chance_to_damage = ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( veh_self,  it, *vp_wheel );

    if( chance_to_damage > 0.0 && chance_to_damage >= rng_float( veh_self.world(),  0.0, 1.0 ) ) {
        apply_wheel_faults( vp_wheel, messages, veh_self.world() );
        if( veh_self.world() != nullptr && veh_self.world()->active_map_context() != nullptr ) {
            map &here = veh_self.world()->current_map();
            ccb::domains::vehicles::kinematics::refresh_pivot( veh_self, here );
        }
        return;
    }
}

void ccb::domains::vehicles::collision::handle_trap( vehicle &veh_self,  map *here, const tripoint_bub_ms &p, vehicle_part &vp_wheel )
{
    if( !vp_wheel.info().has_flag( VPFLAG_WHEEL ) ) {
        debugmsg( "vehicle::handle_trap called on non-WHEEL part" );
        return;
    }
    if( veh_self.part_with_feature( veh_self.index_of_part( &vp_wheel ), VPFLAG_TRAP_PROOF, true ) >= 0 ) {
        return;
    }
    const trap &tr = here->tr_at( p );

    if( tr.is_null() ) {
        // If the trap doesn't exist, we can't interact with it, so just return
        return;
    }
    const vehicle_handle_trap_data &veh_data = tr.vehicle_data;

    if( veh_data.is_falling ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                       ( here != nullptr ? here->world() : nullptr );
    if( wr == nullptr || here == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    const Character *driver = veh_self.get_driver( *here );
    const bool seen = player_character.sees( *here, p );
    const bool known = tr.can_see( p, player_character );
    const bool damage_done = vp_wheel.info().durability <= veh_data.damage;
    if( seen && damage_done ) {
        if( known ) {
            //~ %1$s: name of the vehicle; %2$s: name of the related vehicle part; %3$s: trap name
            ccb::sim::messages::push( player_character.world(),  m_bad, _( "The %1$s's %2$s runs over %3$s." ),
                                      veh_self.name, vp_wheel.name(), tr.name() );
        } else {
            ccb::sim::messages::push( player_character.world(),  m_bad,
                                      _( "The %1$s's %2$s runs over something." ), veh_self.name, vp_wheel.name() );
        }
    }

    if( veh_data.chance >= ccb::sim::random::range( player_character.world(),  1, 100 ) ) {
        if( veh_data.sound_volume > 0 ) {
            sounds::sound( wr, p, veh_data.sound_volume, sounds::sound_t::combat, veh_data.sound,
                           false, veh_data.sound_type, veh_data.sound_variant );
        }
        if( veh_data.do_explosion ) {
            explosion_handler::explosion( driver, here, p, veh_data.damage, 0.5f, false, veh_data.shrapnel );
            // Don't damage wheels with very high durability, such as roller drums or rail wheels
        } else if( damage_done ) {
            // Hit the wheel directly since it ran right over the trap.
            ccb::domains::vehicles::collision::damage_direct( veh_self,  *here, vp_wheel, veh_data.damage );
        }
        bool still_has_trap = true;
        if( veh_data.remove_trap || veh_data.do_explosion ) {
            here->remove_trap( p );
            still_has_trap = false;
        }
        for( const auto &it : veh_data.spawn_items ) {
            int cnt = roll_remainder( player_character.world(),  it.second );
            if( cnt > 0 ) {
                here->spawn_item( p, it.first, cnt );
            }
        }
        if( veh_data.set_trap ) {
            here->trap_set( p, veh_data.set_trap.id() );
            still_has_trap = true;
        }
        if( still_has_trap && veh_self.player_is_driving_this_veh( here ) ) {
            const trap &tr = here->tr_at( p );
            if( seen || known ) {
                // known status has been reset by map::trap_set()
                ccb::domains::character::add_known_trap( player_character,  p, tr );
            }
            if( seen && !known ) {
                // hard to miss!
                const std::string direction = direction_name( direction_from( player_character.pos_bub(), p ) );
                if( tr.id != tr_thick_ice ) {
                    ccb::sim::messages::push( player_character.world(),  _( "You've spotted a %1$s to the %2$s!" ),
                                              tr.name(), direction );
                }
            }
        }
    }
}

units::angle ccb::domains::maps::shake_vehicle( map &map_self,  vehicle &veh, const int velocity_before,
                                 const units::angle &direction )
{
    map &here = ( map_self.world() != nullptr && map_self.world()->active_map_context() != nullptr )
                ? map_self.world()->current_map() : map_self;
    const int d_vel = std::abs( veh.velocity - velocity_before ) / 100;

    std::vector<rider_data> riders = veh.get_riders();

    units::angle coll_turn = 0_degrees;
    for( const rider_data &r : riders ) {
        const int ps = r.prt;
        Creature *rider = r.psg;
        if( rider == nullptr ) {
            debugmsg( "throw passenger: empty passenger at part %d", ps );
            continue;
        }

        const tripoint_bub_ms rider_pos = rider->pos_bub( here );
        const tripoint_bub_ms part_pos = veh.bub_part_pos( here, ps );
        if( rider->pos_bub() != part_pos ) {
            debugmsg( "throw passenger: passenger at %d,%d,%d, part at %d,%d,%d",
                      rider_pos.x(), rider_pos.y(), rider_pos.z(),
                      part_pos.x(), part_pos.y(), part_pos.z() );
            veh.part( ps ).remove_flag( vp_flag::passenger_flag );
            continue;
        }

        Character *psg = dynamic_cast<Character *>( rider );

        bool throw_from_seat = false;
        int dmg = d_vel * rng_float( here.world(),  1.0f, 2.0f );
        int move_resist = 1;
        if( psg ) {
            ///\EFFECT_STR reduces chance of being thrown from your seat when not wearing a seatbelt
            move_resist = psg->get_str() * 150 + 500;
            if( veh.part( ps ).info().has_flag( "SEAT_REQUIRES_BALANCE" ) ) {
                // Much harder to resist being thrown on a skateboard-like vehicle.
                // Penalty mitigated by Deft and Skater.
                int resist_penalty = 500;
                if( psg->has_trait( trait_PROF_SKATER ) ) {
                    resist_penalty -= 150;
                }
                if( psg->has_trait( trait_DEFT ) ) {
                    resist_penalty -= 150;
                }
                move_resist -= resist_penalty;
            }
        } else {
            const int pet_resist = static_cast<int>( to_kilogram( rider->get_weight() ) * 200 );
            move_resist = std::max( 100, pet_resist );
        }
        const int belt_idx = veh.part_with_feature( ps, VPFLAG_SEATBELT, true );
        if( belt_idx == -1 ) {
            ///\EFFECT_STR reduces chance of being thrown from your seat when not wearing a seatbelt
            throw_from_seat = d_vel * ccb::sim::random::range( here.world(),  80, 120 ) > move_resist;
        } else {
            // Reduce potential damage based on quality of seatbelt
            dmg -= veh.part( belt_idx ).info().bonus;
        }

        // Damage passengers if d_vel is too high
        if( !throw_from_seat && ( 10 * d_vel ) > 6 * ccb::sim::random::range( here.world(),  25, 50 ) ) {
            if( psg ) {
                psg->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash, dmg ) );
                psg->add_msg_player_or_npc( m_bad,
                                            _( "You take %d damage by the power of the impact!" ),
                                            _( "<npcname> takes %d damage by the power of the "
                                               "impact!" ), dmg );
            } else {
                rider->apply_damage( nullptr, bodypart_id( "torso" ), dmg );
            }
        }

        if( psg && veh.player_in_control( here, *psg ) ) {
            const int lose_ctrl_roll = ccb::sim::random::range( here.world(),  0, d_vel );
            ///\EFFECT_DEX reduces chance of losing control of vehicle when shaken

            ///\EFFECT_DRIVING reduces chance of losing control of vehicle when shaken
            if( lose_ctrl_roll > psg->get_dex() * 2 + psg->get_skill_level( skill_driving ) * 3 ) {
                psg->add_msg_player_or_npc( m_warning,
                                            _( "You lose control of the %s." ),
                                            _( "<npcname> loses control of the %s." ), veh.name );
                int turn_amount = ccb::sim::random::range( here.world(),  1,
                                  3 ) * std::sqrt( std::abs( veh.velocity ) ) / 30;
                if( turn_amount < 1 ) {
                    turn_amount = 1;
                }
                units::angle turn_angle = std::min( turn_amount * ::vehicles::steer_increment, 120_degrees );
                coll_turn = ccb::sim::random::chance( here.world(),  2 ) ? turn_angle : -turn_angle;
            }
        }

        if( throw_from_seat ) {
            ccb::sim::WorldRuntime *wr = here.world() != nullptr ? here.world() : map_self.world();
            if( psg ) {
                psg->add_msg_player_or_npc( m_bad,
                                            _( "You are hurled from the %s's seat by "
                                               "the power of the impact!" ),
                                            _( "<npcname> is hurled from the %s's seat by "
                                               "the power of the impact!" ), veh.name );
                ccb::domains::maps::unboard_vehicle( map_self,  vpart_reference( veh, ps ), psg );
            } else {
                add_msg_if_player_sees( wr, part_pos, m_bad,
                                        _( "The %s is hurled from %s's by the power of the impact!" ),
                                        rider->disp_name(), veh.name );
            }
            ///\EFFECT_STR reduces distance thrown from seat in a vehicle impact
            if( wr != nullptr ) {
                ccb::domains::game::fling_creature( *wr, rider,
                        direction + rng_float( wr, -30_degrees, 30_degrees ),
                        std::max( 10, d_vel - move_resist / 100 ) );
            }
        }
    }

    return coll_turn;
}
