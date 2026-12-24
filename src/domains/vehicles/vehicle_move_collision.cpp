#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_health_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tied( "tied" );

static const flag_id json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );

static const vpart_location_id vpart_location_structure( "structure" );

static void probe_rotor_collision( vehicle &veh_self, map &here, int p, const vpart_info &info,
                                   const tripoint_abs_ms &dsp, bool just_detect,
                                   std::vector<veh_collision> &colls, veh_collision &coll )
{
    if( coll.type != veh_coll_nothing || !info.has_flag( VPFLAG_ROTOR ) ) {
        return;
    }
    const size_t radius = static_cast<size_t>( std::round( info.rotor_info->rotor_diameter / 2.0f ) );
    for( const tripoint_bub_ms &rotor_point : here.points_in_radius( here.get_bub( dsp ), radius ) ) {
        const veh_collision rotor_coll = veh_self.part_collision(
                                             here, p, here.get_abs( rotor_point ), just_detect, false );
        if( rotor_coll.type != veh_coll_nothing ) {
            coll = rotor_coll;
            if( just_detect ) {
                return;
            }
            colls.push_back( rotor_coll );
        }
    }
}

bool ccb::domains::vehicles::collision::collision( vehicle &veh_self,  map &here,
        std::vector<veh_collision> &colls,
        const tripoint_rel_ms &dp,
        bool just_detect, bool bash_floor )
{
    /*
     * Big TODO:
     * Rewrite this function so that it has "pre-collision" phase (detection)
     *  and "post-collision" phase (applying damage).
     * Then invoke the functions cyclically (pre-post-pre-post-...) until
     *  velocity == 0 or no collision happens.
     * Make all post-collisions in a given phase use the same momentum.
     *
     * How it works right now: find the first obstacle, then ram it over and over
     *  until either the obstacle is removed or the vehicle stops.
     * Bug: when ramming a critter without enough force to send it flying,
     *  the vehicle will phase into it.
     */

    if( dp.z() != 0 && ( dp.x() != 0 || dp.y() != 0 ) ) {
        // Split into horizontal + vertical
        return ccb::domains::vehicles::collision::collision( veh_self,  here, colls,
                tripoint_rel_ms( dp.xy(), 0 ), just_detect, bash_floor ) ||
               ccb::domains::vehicles::collision::collision( veh_self,  here, colls, tripoint_rel_ms( 0,    0,
                       dp.z() ), just_detect, bash_floor );
    }

    if( dp.z() == -1 && !bash_floor ) {
        // First check current level, then the one below if current had no collisions
        // Bash floors on the current one, but not on the one below.
        if( ccb::domains::vehicles::collision::collision( veh_self,  here, colls, tripoint_rel_ms::zero,
                just_detect, true ) ) {
            return true;
        }
    }

    const bool vertical = bash_floor || dp.z() != 0;
    const int &coll_velocity = vertical ? veh_self.vertical_velocity : veh_self.velocity;
    // Skip collisions when there is no apparent movement, except verticially moving rotorcraft.
    if( coll_velocity == 0 && !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        just_detect = true;
    }

    const int velocity_before = coll_velocity;
    int lowest_velocity = coll_velocity;
    const int sign_before = sgn( velocity_before );
    bool empty = true;
    ccb::domains::vehicles::topology::part_project_points( veh_self,  dp );
    std::vector<ccb::domains::vehicles::subtile::collision_probe> probes;
    ccb::domains::vehicles::subtile::collect_collision_probes( veh_self, dp, probes, empty );
    for( const ccb::domains::vehicles::subtile::collision_probe &probe : probes ) {
        const int p = probe.part_idx;
        const vehicle_part &vp = veh_self.parts.at( p );
        const vpart_info &info = vp.info();
        const tripoint_abs_ms dsp = probe.target_tile;
        veh_collision coll = veh_self.part_collision( here, p, dsp, just_detect, bash_floor );
        if( coll.type == veh_coll_veh && coll.target != nullptr ) {
            const vehicle *const other = static_cast<const vehicle *>( coll.target );
            if( ( veh_self.is_subtile() || other->is_subtile() ) &&
                !veh_self.subtile_overlaps_vehicle( *other, dp, here ) ) {
                coll.type = veh_coll_nothing;
            }
        }
        probe_rotor_collision( veh_self, here, p, info, dsp, just_detect, colls, coll );
        if( coll.type == veh_coll_nothing ) {
            continue;
        }

        colls.push_back( coll );

        if( just_detect ) {
            // DO insert the first collision so we can tell what was it
            return true;
        }

        const int velocity_after = coll_velocity;
        // A hack for falling vehicles: restore the velocity so that it hits at full force everywhere
        // TODO: Make this more elegant
        if( vertical ) {
            if( velocity_before < 0 ) {
                lowest_velocity = std::max( lowest_velocity, coll_velocity );
            } else {
                lowest_velocity = std::min( lowest_velocity, coll_velocity );
            }
            veh_self.vertical_velocity = velocity_before;
        } else if( sgn( velocity_after ) != sign_before ) {
            // Sign of velocity inverted, collisions would be in wrong direction
            break;
        }
    }

    if( veh_self.is_subtile() && !bash_floor && !( just_detect && !colls.empty() ) ) {
        ccb::domains::vehicles::subtile::collect_subtile_vehicle_collisions(
            veh_self, here, dp, colls, just_detect );
    }

    if( vertical ) {
        veh_self.vertical_velocity = lowest_velocity;
        if( veh_self.vertical_velocity == 0 ) {
            veh_self.is_falling = false;
        }
    }

    if( empty ) {
        // HACK: Hack for dirty vehicles that didn't yet get properly removed
        veh_collision fake_coll;
        fake_coll.type = veh_coll_other;
        colls.push_back( fake_coll );
        veh_self.velocity = 0;
        veh_self.vertical_velocity = 0;
        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Collision check on a dirty vehicle %s", veh_self.name );
        return true;
    }

    return !colls.empty();
}

// A helper to make sure mass and density is always calculated the same way
static void terrain_collision_data( map &here, const tripoint_bub_ms &p, bool bash_floor,
                                    float &mass, float &density, float &elastic )
{
    elastic = 0.30;
    // Just a rough rescale for now to obtain approximately equal numbers
    const int bash_min = here.bash_resistance( p, bash_floor );
    const int bash_max = here.bash_strength( p, bash_floor );
    mass = ( bash_min + bash_max ) / 2.0;
    density = bash_min;
}

namespace
{

struct part_collision_target {
    float mass2 = 0.0f;
    // e = 0 -> plastic collision; e = 1 -> inelastic collision
    float e = 0.3f;
    float part_dens = 0.0f;
};

void push_swimmable_critter_aside( vehicle &veh, map &here, int part, int coll_velocity,
                                   Creature &critter )
{
    tripoint_abs_ms end_pos = critter.pos_abs();
    tripoint_abs_ms start_pos;
    const std::set<tripoint_abs_ms> projected_points =
        ccb::domains::vehicles::topology::get_projected_part_points( veh );
    const units::angle angle =
        veh.move.dir() + ( coll_velocity > 0 ? 0_degrees : 180_degrees ) + 45_degrees *
        ( veh.parts[part].mount.x() > ccb::domains::vehicles::kinematics::pivot_point( veh,
                here ).x() ? -1 : 1 );
    const std::set<tripoint_abs_ms> &cur_points = veh.get_points( true );
    // push the animal out of way until it's no longer in our vehicle and not in
    // anyone else's position
    const creature_tracker *creatures = here.world() != nullptr ? here.world()->creatures() : nullptr;
    while( ( creatures != nullptr && creatures->creature_at( end_pos, true ) ) ||
           cur_points.find( end_pos ) != cur_points.end() ||
           projected_points.find( end_pos ) != projected_points.end() ) {
        start_pos = end_pos;
        calc_ray_end( angle, 2, start_pos, end_pos );
    }
    critter.setpos( end_pos );
}

part_collision_target classify_part_collision_target( vehicle &veh, map &here,
        const tripoint_bub_ms &pos, bool bash_floor, bool is_body_collision, Creature *critter,
        const vehicle_part &vp, veh_collision &ret )
{
    part_collision_target target;
    std::optional<field_entry> potential_impassable_field = ccb::domains::maps::get_impassable_field_at(
                here,  pos );
    if( potential_impassable_field.has_value() ) {
        // impassable fields are not destructible
        ret.type = veh_coll_other;
        target.mass2 = 1000;
        target.e = 0.10f;
        target.part_dens = 80;
        ret.target_name = potential_impassable_field.value().name();
    } else if( is_body_collision ) {
        // Check any monster/NPC/player on the way
        ret.type = veh_coll_body;
        ret.target = critter;
        target.e = 0.30f;
        target.part_dens = 15;
        target.mass2 = units::to_kilogram( critter->get_weight() );
        ret.target_name = critter->disp_name();
    } else if( ( bash_floor && here.is_bashable_ter_furn( pos, true ) ) ||
               ( here.is_bashable_ter_furn( pos, false ) &&
                 ccb::domains::maps::move_cost_ter_furn( here,  pos ) != 2 &&
                 // Don't collide with tiny things, like flowers, unless we have a wheel in our space.
                 ( veh.part_with_feature( ret.part, VPFLAG_WHEEL, true ) >= 0 ||
                   !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_TINY, pos ) ) &&
                 // Protrusions don't collide with short terrain.
                 // Tiny also doesn't, but it's already excluded unless there's a wheel present.
                 !( veh.part_with_feature( vp.mount, "PROTRUSION", true ) >= 0 &&
                    here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SHORT, pos ) ) &&
                 // These are bashable, but don't interact with vehicles.
                 !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOCOLLIDE, pos ) &&
                 !( here.has_flag_ter( ter_furn_flag::TFLAG_RAIL, pos ) &&
                    !ccb::domains::maps::is_bashable_furn( here, pos ) ) ) ) {
        // Movecost 2 indicates flat terrain like a floor, no collision there.
        ret.type = veh_coll_bashable;
        terrain_collision_data( here, pos, bash_floor, target.mass2, target.part_dens, target.e );
        ret.target_name = here.disp_name( pos );
    } else if( ccb::domains::maps::impassable_ter_furn( here,  pos ) ||
               ( bash_floor && !here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) ) {
        // not destructible
        ret.type = veh_coll_other;
        target.mass2 = 1000;
        target.e = 0.10f;
        target.part_dens = 80;
        ret.target_name = here.disp_name( pos );
    }
    return target;
}

float compute_part_collision_k( const vehicle &veh, int part_idx, const vpart_info &vpi,
                                float mass, float mass2, float part_dens )
{
    const itype *type = item::find_type( vpi.base_item );
    const auto &mats = type->materials;
    float mat_total = type->mat_portion_total == 0 ? 1 : type->mat_portion_total;
    float vpart_dens = 0.0f;
    if( !mats.empty() ) {
        for( const std::pair<const material_id, int> &mat_id : mats ) {
            vpart_dens += mat_id.first->density() * ( static_cast<float>( mat_id.second ) / mat_total );
        }
        // average
        vpart_dens /= mats.size();
    }

    //k=100 -> 100% damage on part
    //k=0 -> 100% damage on obj
    const int hardness_eff = veh.effective_part_hardness( part_idx );
    const float vpart_resistance = vpart_dens + static_cast<float>( hardness_eff ) * 0.45f;
    float material_factor = ( part_dens - vpart_resistance ) * 0.45f;
    material_factor = std::max( -25.0f, std::min( 25.0f, material_factor ) );
    // factor = -25 if mass is much greater than mass2
    // factor = +25 if mass2 is much greater than mass
    const float weight_factor = mass >= mass2 ?
                                -25 * ( std::log( mass ) - std::log( mass2 ) ) / std::log( mass ) :
                                25 * ( std::log( mass2 ) - std::log( mass ) ) / std::log( mass2 );

    float k = 50 + material_factor + weight_factor;
    return std::max( 10.0f, std::min( 90.0f, k ) );
}

bool resolve_body_collision_step( vehicle &veh, const tripoint_abs_ms &p, bool vert_coll,
                                  Creature *critter, Character *ph, Character *driver,
                                  vehicle_part &vp, const vpart_info &vpi, float obj_dmg,
                                  float mass, float mass2, float e, float vel1_a, float vel2_a,
                                  float &vel2, time_duration &time_stunned, bool &smashed )
{
    int dam = obj_dmg * vpi.dmg_mod / 100;

    // We know critter is set for this type.  Assert to inform static
    // analysis.
    cata_assert( critter );

    // No blood from hallucinations
    if( !critter->is_hallucination() ) {
        if( vpi.has_flag( "SHARP" ) ) {
            vp.blood += 100 + 5 * dam;
        } else if( dam > ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  10,
                   30 ) ) {
            vp.blood += 50 + dam * 5 / 2;
        }

        veh.check_environmental_effects = true;
    }

    time_stunned = time_duration::from_turns( ( ccb::sim::random::range( (
                       driver != nullptr ? driver->world() : nullptr ),  0,
                   dam ) > 10 ) + ( ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  0,
                                    dam ) > 40 ) );
    if( time_stunned > 0_turns ) {
        critter->add_effect( effect_stunned, time_stunned );
    }

    if( ph != nullptr ) {
        ccb::domains::character::hitall( *( ph ),  dam, 40, driver );
    } else {
        const int armor = vpi.has_flag( "SHARP" ) ?
                          critter->get_armor_type( damage_cut, bodypart_id( "torso" ) ) :
                          critter->get_armor_type( damage_bash, bodypart_id( "torso" ) );
        dam = std::max( 0, dam - armor );
        critter->apply_damage( driver, bodypart_id( "torso" ), dam );
        if( !critter->has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
            const effect_source source = driver != nullptr ? effect_source( driver ) :
                                         effect_source::empty();
            if( vpi.has_flag( "SHARP" ) ) {
                critter->add_effect( source, effect_bleed,
                                     1_minutes * ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  1, dam ),
                                     critter->get_random_body_part_of_type( bp_type::torso ) );
            } else if( dam > 18 &&
                       ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  1, 20 ) > 15 ) {
                //low chance of lighter bleed even with non sharp objects.
                critter->add_effect( source, effect_bleed, 1_minutes,
                                     critter->get_random_body_part_of_type( bp_type::torso ) );
            }
        }
        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Critter collision damage: %d", dam );
    }

    // Don't fling if vertical - critter got smashed into the ground
    if( !vert_coll ) {
        if( std::fabs( vel2_a ) > 10.0f ||
            std::fabs( e * mass * vel1_a ) > std::fabs( mass2 * ( 10.0f - vel2_a ) ) ) {
            const units::angle angle = rng_float( ( driver != nullptr ? driver->world() : nullptr ),
                                                  -60_degrees, 60_degrees );
            // Also handle the weird case when we don't have enough force
            // but still have to push (in such case compare momentum)
            const float push_force = std::max<float>( std::fabs( vel2_a ), 10.1f );
            // move.dir is where the vehicle is facing. If velocity is negative,
            // we're moving backwards and have to adjust the angle accordingly.
            const units::angle angle_sum =
                angle + veh.move.dir() + ( vel2_a > 0 ? 0_degrees : 180_degrees );
            ccb::sim::WorldRuntime *wr = driver != nullptr ? driver->world() : veh.world();
            if( wr != nullptr ) {
                ccb::domains::game::fling_creature( *wr, critter, angle_sum, push_force );
            }
        } else if( std::fabs( vel2_a ) > std::fabs( vel2 ) ) {
            vel2 = vel2_a;
        } else {
            // Vehicle's momentum isn't big enough to push the critter
            veh.velocity = 0;
            return false;
        }

        if( critter->is_dead_state() ) {
            smashed = true;
        } else if( critter != nullptr ) {
            // Only count critter as pushed away if it actually changed position
            smashed = critter->pos_abs() != p;
        }
    }
    return true;
}

void run_part_collision_impulse_loop( vehicle &veh, map &here, const tripoint_abs_ms &p,
                                      const tripoint_bub_ms &pos, bool vert_coll, bool bash_floor,
                                      Creature *critter, Character *ph, Character *driver,
                                      vehicle_part &vp, const vpart_info &vpi,
                                      float mass, float k, part_collision_target &target,
                                      veh_collision &ret, int &coll_velocity,
                                      bool &smashed, float &part_dmg, time_duration &time_stunned )
{
    float dmg = 0.0f;
    const int vel_sign = sgn( coll_velocity );
    // Velocity of the object we're hitting
    // Assuming it starts at 0, but we'll probably hit it many times
    // in one collision, so accumulate the velocity gain from each hit.
    float vel2 = 0.0f;
    do {
        smashed = false;
        // Impulse of vehicle
        const float vel1 = coll_velocity / 100.0f;
        // Velocity of car after collision
        const float vel1_a = ( mass * vel1 + target.mass2 * vel2 + target.e * target.mass2 *
                               ( vel2 - vel1 ) ) /
                             ( mass + target.mass2 );
        // Velocity of object after collision
        const float vel2_a = ( mass * vel1 + target.mass2 * vel2 + target.e * mass * ( vel1 - vel2 ) ) /
                             ( mass + target.mass2 );
        // Lost energy at collision -> deformation energy -> damage
        const float E_before = 0.5f * ( mass * vel1 * vel1 )     + 0.5f * ( target.mass2 * vel2 * vel2 );
        const float E_after  = 0.5f * ( mass * vel1_a * vel1_a ) + 0.5f * ( target.mass2 * vel2_a *
                               vel2_a );
        const float d_E = E_before - E_after;
        if( d_E <= 0 ) {
            // Deformation energy is signed
            // If it's negative, it means something went wrong
            // But it still does happen sometimes...
            if( std::fabs( vel1_a ) < std::fabs( vel1 ) ) {
                // Lower vehicle's speed to prevent infinite loops
                coll_velocity = vel1_a * 90;
            }
            if( std::fabs( vel2_a ) > std::fabs( vel2 ) ) {
                vel2 = vel2_a;
            }
            // this causes infinite loop
            if( target.mass2 == 0 ) {
                target.mass2 = 1;
            }
            continue;
        }

        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Deformation energy: %.2f", d_E );
        // Damage calculation: Damage dealt overall
        dmg += d_E / 400;
        // Damage for vehicle-part: Always if no critters, otherwise if critter is real
        if( critter == nullptr || !critter->is_hallucination() ) {
            const float shell_crumple = vpi.shell_info
                                        ? ( 1.0f - 0.15f * vpi.shell_info->crumple_absorption )
                                        : ( 1.0f - 0.10f * static_cast<float>( veh.shell_integrity() ) );
            part_dmg = dmg * k / 100.0f * std::max( 0.70f, shell_crumple );
            add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Part collision damage: %.2f", part_dmg );
        }
        // Damage for object
        const float obj_dmg = dmg * ( 100.0f - k ) / 100.0f;

        if( ret.type == veh_coll_bashable ) {
            // Something bashable -- use map::bash to determine outcome
            // NOTE: Floor bashing disabled for balance reasons
            //       Floor values are still used to set damage dealt to vehicle
            smashed = here.is_bashable_ter_furn( pos, false ) &&
                      here.bash_resistance( pos, bash_floor ) <= obj_dmg &&
                      ccb::domains::maps::bash( here,  pos, obj_dmg, false, false, false, &veh ).success;
            if( smashed ) {
                if( here.is_bashable_ter_furn( pos, bash_floor ) ) {
                    // There's new terrain there to smash
                    smashed = false;
                    terrain_collision_data( here, pos, bash_floor, target.mass2, target.part_dens, target.e );
                    ret.target_name = here.disp_name( pos );
                } else if( ccb::domains::maps::impassable_ter_furn( here,  pos ) ) {
                    // There's new terrain there, but we can't smash it!
                    smashed = false;
                    ret.type = veh_coll_other;
                    target.mass2 = 1000;
                    target.e = 0.10f;
                    target.part_dens = 80;
                    ret.target_name = here.disp_name( pos );
                }
            }
        } else if( ret.type == veh_coll_body ) {
            if( !resolve_body_collision_step( veh, p, vert_coll, critter, ph, driver, vp, vpi,
                                              obj_dmg, mass, target.mass2, target.e, vel1_a, vel2_a,
                                              vel2, time_stunned, smashed ) ) {
                break;
            }
        }

        if( critter == nullptr || !critter->is_hallucination() ) {
            coll_velocity = vel1_a * 100;
        }
        // Stop processing when sign inverts, not when we reach 0
    } while( !smashed && sgn( coll_velocity ) == vel_sign );
}

void apply_part_collision_aftermath( vehicle &veh, map &here, const tripoint_bub_ms &pos,
                                     bool vert_coll, bool smashed, Creature *critter,
                                     const vehicle_part &vp, const vpart_info &vpi,
                                     const veh_collision &ret, const std::string &snd,
                                     time_duration time_stunned, float part_dmg,
                                     int prev_velocity, int coll_velocity )
{
    // Apply special effects from collision.
    if( critter != nullptr ) {
        if( !critter->is_hallucination() ) {
            if( veh.player_is_driving_this_veh( &here ) ) {
                if( time_stunned > 0_turns ) {
                    //~ 1$s - vehicle name, 2$s - part name, 3$s - NPC or monster
                    ccb::sim::messages::push( here.world(),  m_warning,
                                              _( "Your %1$s's %2$s rams into %3$s and stuns it!" ),
                                              veh.name, vp.name(), ret.target_name );
                } else {
                    //~ 1$s - vehicle name, 2$s - part name, 3$s - NPC or monster
                    ccb::sim::messages::push( here.world(),  m_warning, _( "Your %1$s's %2$s rams into %3$s!" ),
                                              veh.name, vp.name(), ret.target_name );
                }
            }

            if( vpi.has_flag( "SHARP" ) ) {
                critter->bleed( here );
            } else {
                sounds::sound( here.world() != nullptr ? here.world() : veh.world(), pos, 20,
                               sounds::sound_t::combat, snd, false, "smash_success", "hit_vehicle" );
            }
        }
    } else {
        if( veh.player_is_driving_this_veh( &here ) ) {
            if( !snd.empty() ) {
                //~ 1$s - vehicle name, 2$s - part name, 3$s - collision object name, 4$s - sound message
                ccb::sim::messages::push( here.world(),  m_warning,
                                          _( "Your %1$s's %2$s rams into %3$s with a %4$s!" ),
                                          veh.name, vp.name(), ret.target_name, snd );
            } else {
                //~ 1$s - vehicle name, 2$s - part name, 3$s - collision object name
                ccb::sim::messages::push( here.world(),  m_warning, _( "Your %1$s's %2$s rams into %3$s!" ),
                                          veh.name, vp.name(), ret.target_name );
            }
        }

        sounds::sound( here.world() != nullptr ? here.world() : veh.world(), pos,
                       smashed ? 80 : 50, sounds::sound_t::combat, snd, false, "smash_success",
                       "hit_vehicle" );
    }

    if( smashed && !vert_coll ) {
        int turn_amount = ccb::sim::random::range( here.world(),  1,
                          3 ) * std::sqrt( static_cast<double>( part_dmg ) );
        turn_amount /= 15;
        if( turn_amount < 1 ) {
            turn_amount = 1;
        }
        turn_amount *= 15;
        if( turn_amount > 120 ) {
            turn_amount = 120;
        }
        int turn_roll = ccb::sim::random::range( here.world(),  0, 100 );
        // Probability of skidding increases with higher delta_v
        if( turn_roll < std::abs( ( prev_velocity - coll_velocity ) / 100.0f * 2.0f ) ) {
            //delta_v = vel1 - vel1_a
            //delta_v = 50 mph -> 100% probability of skidding
            //delta_v = 25 mph -> 50% probability of skidding
            veh.skidding = true;
            ccb::domains::vehicles::kinematics::turn( veh,
                    units::from_degrees( ccb::sim::random::chance( here.world(),  2 ) ? turn_amount : -turn_amount ) );
        }
    }
}

} // namespace

veh_collision vehicle::part_collision( map &here, int part, const tripoint_abs_ms &p,
                                       bool just_detect, bool bash_floor )
{
    tripoint_bub_ms pos = here.get_bub( p );
    // Vertical collisions need to be handled differently
    // All collisions have to be either fully vertical or fully horizontal for now
    const bool vert_coll = bash_floor || p.z() != abs_part_pos( part ).z();
    Creature *critter = ( here.world() != nullptr && here.world()->creatures() != nullptr )
                        ? here.world()->creatures()->creature_at( p, true )
                        : nullptr;
    Character *ph = dynamic_cast<Character *>( critter );

    Character *driver = get_driver( here );

    // If in a vehicle assume it's this one
    if( ph != nullptr && ph->body_state().in_vehicle ) {
        critter = nullptr;
        ph = nullptr;
    }

    const optional_vpart_position ovp = here.veh_at( p );
    // Disable vehicle/critter collisions when bashing floor
    // TODO: More elegant code
    const bool is_veh_collision = !bash_floor && ovp && &ovp->vehicle() != this;
    const bool is_body_collision = !bash_floor && critter != nullptr;

    veh_collision ret;
    ret.type = veh_coll_nothing;
    ret.part = part;

    // Vehicle collisions are a special case. just return the collision.
    // The map takes care of the dynamic stuff.
    if( is_veh_collision ) {
        ret.type = veh_coll_veh;
        //"imp" is too simplistic for vehicle-vehicle collisions
        ret.target = &ovp->vehicle();
        ret.target_part = ovp->part_index();
        ret.target_name = ovp->vehicle().disp_name();
        return ret;
    }

    // Typical rotor tip speed in MPH * 100.
    int rotor_velocity = 45600;
    // Non-vehicle collisions can't happen when the vehicle is not moving
    int &coll_velocity = ( parts[part].info().has_flag( VPFLAG_ROTOR ) == 0 ) ?
                         ( vert_coll ? vertical_velocity : velocity ) :
                         rotor_velocity;
    if( !just_detect && coll_velocity == 0 ) {
        return ret;
    }

    if( is_body_collision ) {
        // Legitimate allied critters riding on a BOARDABLE part in this vehicle aren't colliding
        if( ovp && ( &ovp->vehicle() == this ) ) {
            if( const monster *const rider_mon = get_monster( here, ovp->part_index() ) ) {
                if( rider_mon->friendly != 0 || rider_mon->has_effect( effect_pet ) ||
                    rider_mon->has_effect( effect_harnessed ) ||
                    rider_mon->has_effect( effect_tied ) ) {
                    return ret;
                }
            }
        }
        // we just ran into a fish, so move it out of the way
        if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, critter->pos_bub() ) ) {
            push_swimmable_critter_aside( *this, here, part, coll_velocity, *critter );
            return ret;
        }
    }

    // Damage armor (or outer vehicle shell) before damaging any other parts
    // Actually target, not just damage - spiked plating will "hit back", for example
    int armor_part = part_with_feature( ret.part, VPFLAG_ARMOR, true );
    if( armor_part < 0 ) {
        armor_part = shell_covering_part( ret.part );
    }
    if( armor_part >= 0 ) {
        ret.part = armor_part;
    }
    vehicle_part &vp = this->part( ret.part );
    const vpart_info &vpi = vp.info();

    part_collision_target target = classify_part_collision_target( *this, here, pos, bash_floor,
                                   is_body_collision, critter, vp, ret );
    if( ret.type == veh_coll_nothing || just_detect ) {
        // Hit nothing or we aren't actually hitting
        return ret;
    }
    ccb::domains::vehicles::autopilot::stop_autodriving( *this );
    // Calculate mass AFTER checking for collision
    //  because it involves iterating over all cargo
    // Rotors only use rotor mass in calculation.
    const float mass = vpi.has_flag( VPFLAG_ROTOR )
                       ? to_kilogram( vp.base.weight() )
                       : to_kilogram( total_mass( here ) );

    const float k = compute_part_collision_k( *this, ret.part, vpi, mass, target.mass2,
                    target.part_dens );

    bool smashed = true;
    const std::string snd = _( "smash!" );
    float part_dmg = 0.0f;
    // Calculate Impulse of car
    time_duration time_stunned = 0_turns;
    const int prev_velocity = coll_velocity;

    run_part_collision_impulse_loop( *this, here, p, pos, vert_coll, bash_floor,
                                     critter, ph, driver, vp, vpi, mass, k, target,
                                     ret, coll_velocity, smashed, part_dmg, time_stunned );
    apply_part_collision_aftermath( *this, here, pos, vert_coll, smashed, critter,
                                    vp, vpi, ret, snd, time_stunned, part_dmg,
                                    prev_velocity, coll_velocity );

    ret.imp = part_dmg;
    return ret;
}
