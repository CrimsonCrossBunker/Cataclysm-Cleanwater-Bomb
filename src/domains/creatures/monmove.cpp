// Monster movement code; essentially, the AI
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <optional>
#include <string>

#include "domains/character/bionics.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/gates.h"
#include "domains/map/line.h"
#include "domains/map/map_movement_query.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster_destination_plan.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/monster_oracle.h"
#include "domains/creatures/monster_path_batch.h"
#include "domains/creatures/monster_target_selection.h"
#include "domains/creatures/mtype.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

#include "domains/creatures/monmove_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

namespace ccb::internal::monmove_split
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace ccb::internal::monmove_split

using ccb::internal::monmove_split::target_map;

static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_absorbed_acidic( "absorbed_acidic" );
static const efftype_id effect_absorbed_electric( "absorbed_electric" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const material_id material_iflesh( "iflesh" );
static const species_id species_FUNGUS( "FUNGUS" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_pit( "t_pit" );
static const ter_str_id ter_t_pit_glass( "t_pit_glass" );
static const ter_str_id ter_t_pit_spiked( "t_pit_spiked" );

bool monster::is_immune_field( const field_type_id &fid ) const
{
    if( fid == fd_fungal_haze ) {
        return has_flag( mon_flag_NO_BREATHE ) || type->in_species( species_FUNGUS );
    }
    if( fid == fd_fungicidal_gas ) {
        return !type->in_species( species_FUNGUS );
    }
    if( fid == fd_insecticidal_gas ) {
        return !made_of( material_iflesh ) || has_flag( mon_flag_INSECTICIDEPROOF );
    }
    if( fid == fd_web ) {
        return has_flag( mon_flag_WEBWALK );
    }
    if( fid == fd_sludge || fid == fd_sap ) {
        return flies();
    }
    const field_type &ft = fid.obj();
    if( ft.has_fume ) {
        return has_flag( mon_flag_NO_BREATHE );
    }
    if( ft.has_acid ) {
        return has_flag( mon_flag_ACIDPROOF ) || flies() || has_effect( effect_absorbed_acidic );
    }
    if( ft.has_fire ) {
        return has_flag( mon_flag_FIREPROOF );
    }
    if( ft.has_elec ) {
        return has_flag( mon_flag_ELECTRIC ) || has_effect( effect_absorbed_electric );
    }
    if( ft.immune_mtypes.count( type->id ) > 0 ) {
        return true;
    }
    if( check_immunity_data( ft.immunity_data ) ) {
        return true;
    }
    // No specific immunity was found, so fall upwards
    return Creature::is_immune_field( fid );
}


static bool z_is_valid( const map &here, const int z )
{
    return here.inbounds_z( z );
}

static bool can_monster_enter_vehicle_tile( const monster &mon, map &here,
        const tripoint_bub_ms &p, bool &out_subtile_clear )
{
    using ccb::domains::vehicles::subtile::can_climb_through_subtile_window_part;
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::has_nearby_subtile_boundary;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;

    out_subtile_clear = false;
    const tripoint_bub_ms cur = mon.pos_bub( here );
    const optional_vpart_position vp_cur = here.inbounds( cur ) ? here.veh_at( cur ) :
                                           optional_vpart_position( std::nullopt );
    const optional_vpart_position vp_dst = here.veh_at( p );
    vehicle *const veh_cur = vp_cur ? &vp_cur->vehicle() : nullptr;
    vehicle *const veh_dst = vp_dst ? &vp_dst->vehicle() : nullptr;

    const bool nearby_subtile =
        here.inbounds( cur ) && cur.z() == p.z() && rl_dist( cur, p ) == 1 &&
        has_nearby_subtile_boundary( here, cur, p );
    if( veh_cur == nullptr && veh_dst == nullptr && !nearby_subtile ) {
        return true;
    }

    const bool same_veh = veh_cur != nullptr && veh_cur == veh_dst;
    const bool cur_enclosed = veh_cur != nullptr && veh_cur->enclosed_at( &here, cur );
    const bool dst_enclosed = veh_dst != nullptr && veh_dst->enclosed_at( &here, p );
    const bool dst_moving = veh_dst != nullptr &&
                            ( veh_dst->is_moving() || veh_dst->vertical_velocity != 0 );

    // Never allow ground/swimming monsters to enter an enclosed or obstructed moving vehicle from outside.
    if( dst_moving && !mon.flies() && ( !same_veh || !cur_enclosed ) &&
        ( dst_enclosed || vp_dst.obstacle_at_part() ) ) {
        return false;
    }

    const bool involves_subtile = ( veh_cur != nullptr && veh_cur->is_subtile() ) ||
                                  ( veh_dst != nullptr && veh_dst->is_subtile() ) ||
                                  nearby_subtile;
    if( involves_subtile && here.inbounds( cur ) && cur.z() == p.z() && rl_dist( cur, p ) == 1 ) {
        step_actor_ctx ctx;
        ctx.ch = nullptr;
        ctx.allow_interior_slide = false;
        ctx.allow_threshold_step = true;
        ctx.assume_inside_if_on_boardable = true;

        const subtile_step_plan plan = evaluate_vehicle_step( here, cur, p, ctx );
        if( plan.verdict == step_verdict::clear ) {
            if( dst_moving && !mon.flies() && ( !same_veh || !cur_enclosed ) &&
                plan.is_vehicle_entry ) {
                return false;
            }
            if( plan.target_vehicle != nullptr || plan.is_vehicle_entry ||
                plan.is_vehicle_exit || plan.is_threshold_step ) {
                out_subtile_clear = true;
            }
            return true;
        }
        if( ( plan.verdict == step_verdict::blocked_door ||
              plan.verdict == step_verdict::blocked_window ) && !dst_moving &&
            mon.get_pathfinding_settings().allow_climb_vehicle_windows &&
            here.passable_ter_furn( p ) &&
            plan.target_vehicle != nullptr && plan.blocker_part_idx >= 0 &&
            can_climb_through_subtile_window_part( *plan.target_vehicle, plan.blocker_part_idx ) ) {
            return true;
        }
        return mon.flies() && !cur_enclosed && !dst_enclosed;
    }

    if( veh_dst == nullptr ) {
        return true;
    }

    if( cur.z() == p.z() && !mon.flies() && ( !same_veh || dst_enclosed ) &&
        std::abs( p.x() - cur.x() ) == 1 && std::abs( p.y() - cur.y() ) == 1 ) {
        const tripoint_bub_ms c1( p.x(), cur.y(), p.z() );
        const tripoint_bub_ms c2( cur.x(), p.y(), p.z() );
        const bool b1 = !here.passable_ter_furn( c1 ) || here.veh_at( c1 ).obstacle_at_part();
        const bool b2 = !here.passable_ter_furn( c2 ) || here.veh_at( c2 ).obstacle_at_part();
        if( ( here.veh_at( c1 ) || here.veh_at( c2 ) ) && b1 && b2 ) {
            return false;
        }
    }
    return true;
}

bool ccb::domains::creatures::can_climb_vehicle_window( const monster &mon,  const map &here,
        const tripoint_bub_ms &p )
{
    if( !mon.get_pathfinding_settings().allow_climb_vehicle_windows || !here.passable_ter_furn( p ) ) {
        return false;
    }
    const optional_vpart_position vehicle_tile = here.veh_at( p );
    return vehicle_tile && vehicle_tile->can_climb_through_window();
}

bool monster::will_move_to( map *here, const tripoint_bub_ms &p ) const
{
    if( !flies() && !climbs() &&
        north_america::sheer_slope( *here, pos_bub( *here ), p ) ) {
        return false;
    }
    bool subtile_clear = false;
    if( here != nullptr && !can_monster_enter_vehicle_tile( *this, *here, p, subtile_clear ) ) {
        return false;
    }
    const map_movement_query tile( *here, p );
    const field &fields = tile.fields();
    bool has_impassable_fields = false;
    for( const auto &pair : fields ) {
        has_impassable_fields |= pair.second.get_intensity_level().move_cost < 0;
        if( pair.first.obj().block_mtypes.count( type->id ) > 0 ) {
            return false;
        }
    }
    // Keep immunity checks after terrain passability, in the original field
    // order. Most tiles need neither a second scan nor an allocated ID vector.
    const auto immune_to_impassable_fields = [&]() {
        for( const auto &pair : fields ) {
            if( pair.second.get_intensity_level().move_cost < 0 &&
                !is_immune_field( pair.first ) ) {
                return false;
            }
        }
        return true;
    };

    if( tile.has_flag( ter_furn_flag::TFLAG_MON_AVOID_STRICT ) ) {
        return false;
    }

    const bool passable_base = subtile_clear
                               ? ( ( here != nullptr && here->veh_at( p ).standing_part() ) ||
                                   ( here != nullptr && here->passable_ter_furn( p ) ) )
                               : tile.passable_skip_fields();
    if( ( !passable_base &&
          !ccb::domains::creatures::can_climb_vehicle_window( *this,  *here, p ) ) ||
        tile.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
        ( has_impassable_fields && !immune_to_impassable_fields() ) ) {
        if( digging() ) {
            if( !tile.has_flag( ter_furn_flag::TFLAG_BURROWABLE ) ) {
                return false;
            }
        } else if( !( can_climb() && tile.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ) ) {
            return false;
        }
    }

    if( !tile.has_vehicle_floor() ) {
        if( !can_submerge() && !flies() && tile.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
            return false;
        }
    }

    // digging monster can ONLY move underground?
    if( digs() && !tile.has_flag( ter_furn_flag::TFLAG_DIGGABLE ) &&
        !tile.has_flag( ter_furn_flag::TFLAG_BURROWABLE ) ) {
        return false;
    }
    // one dimensional creatures can ONLY move in their home dimension
    if( has_flag( mon_flag_ONE_DIMENSIONAL_X ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_X ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }

    if( has_flag( mon_flag_ONE_DIMENSIONAL_Y ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Y ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }
    if( has_flag( mon_flag_ONE_DIMENSIONAL_Z ) && (
            !tile.has_flag( ter_furn_flag::TFLAG_ONE_DIMENSIONAL_Z ) ||
            // In the off chance a multidimensional vehicle enters a one dimensional tile
            ( here->veh_at( p ) && !here->veh_at( pos_bub() ) )
        ) ) {
        return false;
    }

    if( has_flag( mon_flag_AQUATIC ) && (
            !( tile.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
               tile.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER ) ) ||
            // AQUATIC (confined to water) monster avoid vehicles, unless they are already underneath one
            ( here->veh_at( p ) && !here->veh_at( pos_bub( *here ) ) )
        ) ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = ( here != nullptr && here->world() != nullptr ) ? here->world() :
                                       world();
    if( rt != nullptr && has_flag( mon_flag_SUNDEATH ) &&
        ccb::domains::game::is_in_sunlight( *rt, here, p ) ) {
        return false;
    }

    if( get_size() > creature_size::medium &&
        tile.has_terrain_flag( ter_furn_flag::TFLAG_SMALL_PASSAGE ) ) {
        return false; // if a large critter, can't move through tight passages
    }

    return true;
}
bool monster::will_move_to( const tripoint_bub_ms &p ) const
{
    map &here = target_map( *this );
    return monster::will_move_to( &here, p );
}
bool monster::know_danger_at( map *here, const tripoint_bub_ms &p ) const
{
    // Various avoiding behaviors.

    bool avoid_simple = has_flag( mon_flag_PATH_AVOID_DANGER );

    bool avoid_fire = avoid_simple || has_flag( mon_flag_PATH_AVOID_FIRE );
    bool avoid_fall = avoid_simple || has_flag( mon_flag_PATH_AVOID_FALL );
    bool avoid_sharp = avoid_simple || get_pathfinding_settings().avoid_sharp;

    bool avoid_dangerous_fields = get_pathfinding_settings().avoid_dangerous_fields;
    bool avoid_traps = get_pathfinding_settings().avoid_traps;

    // technically this will shortcut in evaluation from fire or fall
    // before hitting simple or complex but this is more explicit
    if( avoid_fire || avoid_fall || avoid_simple ||
        avoid_traps || avoid_dangerous_fields || avoid_sharp ) {
        const ter_id &target = here->ter( p );
        if( !ccb::domains::maps::has_vehicle_floor( *( here ),  p ) ) {
            // Don't enter lava if we have any concept of heat being bad
            if( avoid_fire && target == ter_t_lava ) {
                return false;
            }

            if( avoid_fall ) {
                // Don't throw ourselves off cliffs if we have a concept of falling
                if( !ccb::domains::maps::has_floor_or_water( *( here ),  p ) && !flies() ) {
                    return false;
                }

                // Don't enter open pits ever unless tiny, can fly or climb well
                if( !( type->size == creature_size::tiny || can_climb() ) &&
                    ( target == ter_t_pit || target == ter_t_pit_spiked || target == ter_t_pit_glass ) ) {
                    return false;
                }
            }

            // Some things are only avoided if we're not attacking
            const ccb::sim::WorldRuntime *const rt =
                ( here != nullptr && here->world() != nullptr ) ? here->world() : world();
            const Character *const player_character = rt != nullptr ? rt->primary_character() : nullptr;
            if( player_character == nullptr || player_character->pos_abs() != get_dest() ||
                attitude( player_character ) != MATT_ATTACK ) {
                // Sharp terrain is ignored while attacking
                if( avoid_sharp && here->has_flag( ter_furn_flag::TFLAG_SHARP, p ) &&
                    !( type->size == creature_size::tiny || flies() ||
                       get_armor_type( damage_cut, bodypart_id( "torso" ) ) >= 10 ) ) {
                    return false;
                }
            }

            // Don't step on any traps (if we can see)
            const trap &target_trap = here->tr_at( p );
            if( avoid_traps && has_flag( mon_flag_SEES ) &&
                !target_trap.is_benign() && ccb::domains::maps::has_floor_or_water( *( here ),  p ) ) {
                return false;
            }
        }

        const field &target_field = here->field_at( p );
        // Higher awareness is needed for identifying these as threats.
        if( avoid_dangerous_fields && is_dangerous_fields( target_field ) ) {
            return false;
        }

        // Without avoid_complex, only fire and electricity are checked for field avoidance.
        if( avoid_fire && target_field.find_field( fd_fire ) && !is_immune_field( fd_fire ) ) {
            return false;
        }
        if( avoid_simple && target_field.find_field( fd_electricity ) &&
            !is_immune_field( fd_electricity ) ) {
            return false;
        }
    }

    return true;
}

bool monster::know_danger_at( const tripoint_bub_ms &p ) const
{
    return monster::know_danger_at( &target_map( *this ), p );
}

bool monster::can_reach_to( const tripoint_bub_ms &p ) const
{
    map &here = target_map( *this );
    const tripoint_bub_ms &current_p = pos_bub();
    if( p.z() > posz() && z_is_valid( here, posz() ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, p + tripoint_rel_ms::below ) ) {
            return true;
        }
        if( ( !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, current_p ) &&
              ccb::domains::maps::has_floor( here,  p ) ) ||
            ( here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, current_p ) && !can_climb() ) ) {
            // can't go through the roof
            return false;
        }
    } else if( p.z() < posz() && z_is_valid( here, posz() ) ) {
        const tripoint_bub_ms above = p + tripoint::above;
        if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, above ) ) {
            return true;
        }
        if( ( !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, current_p ) &&
              ( ccb::domains::maps::has_floor( here,  above ) || ( !flies() &&
                      !ccb::domains::maps::has_floor_or_water( here,  above ) ) ) ) ||
            ( here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, current_p ) && !can_climb() ) ) {
            // can't go through the floor
            // Check floors for flying monsters movement
            return false;
        }
    }
    return true;
}

bool monster::can_move_to( const tripoint_bub_ms &p ) const
{
    return can_reach_to( p ) && will_move_to( p );
}

float monster::rate_target( Creature &c, float best, bool smart ) const
{
    return rate_target_impl( c, best, smart, false );
}

float monster::rate_target_impl( Creature &c, float best, bool smart, bool already_visible ) const
{
    monster_motion_profile::frame *const profile = ccb::internal::monmove_split::active_profile(
                *this );
    monster_motion_profile::scope timing( profile, monster_motion_profile::stage::rate_target );
    monster_motion_profile::increment( profile, monster_motion_profile::counter::ratings );
    const map &here = target_map( *this );

    const FastDistanceApproximation d = rl_dist_fast( pos_bub( here ), c.pos_bub( here ) );
    if( d <= 0 ) {
        return FLT_MAX;
    }

    // Check a very common and cheap case first
    if( !smart && d >= best ) {
        return FLT_MAX;
    }

    if( !already_visible && !sees( here, c ) ) {
        return FLT_MAX;
    }

    if( !smart ) {
        return static_cast<int>( d );
    }

    float power = c.power_rating();
    // Their attitude to us and not ours to them, so that bobcats won't get gunned down
    power = observed_monster_target_power( power,
                                           c.uses_hostile_monster_target_power_bonus() &&
                                           c.attitude_to( *this ) == Attitude::HOSTILE );

    if( power > 0 ) {
        return score_visible_monster_target( static_cast<int>( d ), power );
    }

    return FLT_MAX;
}

/**
 * Returns true if the given square presents a possibility of drowning for the monster: it's deep water, it's liquid,
 * the monster can drown, and there is no boardable vehicle part present.
 */
bool ccb::domains::creatures::is_aquatic_danger( const monster &mon,
        const tripoint_bub_ms &at_pos )
{
    map &here = target_map( mon );
    return here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, at_pos ) &&
           here.has_flag( ter_furn_flag::TFLAG_LIQUID, at_pos ) &&
           mon.can_drown() && !here.veh_at( at_pos ).part_with_feature( "BOARDABLE", false );
}

bool ccb::domains::creatures::die_if_drowning( monster &mon,  const tripoint_bub_ms &at_pos,
        const int chance )
{
    map &here = target_map( mon );

    if( ccb::domains::creatures::is_aquatic_danger( mon, at_pos ) &&
        ccb::sim::random::chance( here.world(),  chance ) ) {
        add_msg_if_player_sees( here.world(), at_pos, _( "The %s drowns!" ), mon.name() );
        mon.die( &here, nullptr );
        return true;
    }
    return false;
}

void monster::prepare_path_search( monster_path_batch &batch, const map &here ) const
{
    if( is_dead() || is_wandering() || !can_pathfind() || !here.inbounds( pos_abs() ) ) {
        return;
    }
    const tripoint_bub_ms destination = here.get_bub( get_dest() );
    const pathfinding_settings &settings = get_pathfinding_settings();
    if( settings.max_dist < rl_dist( pos_abs(), get_dest() ) ||
        ( !path.empty() && rl_dist( pos_bub(), path.front() ) < 2 && path.back() == destination ) ) {
        return;
    }
    batch.add( *this, destination );
}

/* will_reach() is used for determining whether we'll get to stairs (and
 * potentially other locations of interest).  It is generally permissive.
 * TODO: Pathfinding;
         Make sure that non-smashing monsters won't "teleport" through windows
         Injure monsters if they're gonna be walking through pits or whatever
 */
bool monster::will_reach( const point_bub_ms &p )
{
    const map &here = target_map( *this );
    const tripoint_bub_ms t = { p, posz() };

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    monster_attitude att = attitude( &rt->player() );
    if( att != MATT_FOLLOW && att != MATT_ATTACK && att != MATT_FRIEND ) {
        return false;
    }

    if( digs() || has_flag( mon_flag_AQUATIC ) ) {
        return false;
    }

    if( ( has_flag( mon_flag_IMMOBILE ) || has_flag( mon_flag_RIDEABLE_MECH ) ||
          has_flag( json_flag_CANNOT_MOVE ) ) &&
        ( pos_bub().xy() != p ) ) {
        return false;
    }

    const std::vector<tripoint_bub_ms> path = ccb::domains::maps::route( here,  *this,
            pathfinding_target::point( t ) );
    if( path.empty() ) {
        return false;
    }

    cata_assert( rt->scent() != nullptr );
    const scent_map &scents = *rt->scent();
    if( has_flag( mon_flag_SMELLS ) &&
        scents.get( pos_bub() ) > 0 &&
        scents.get( { p, posz() } ) > scents.get( pos_bub() ) ) {
        return true;
    }

    if( can_hear() && wandf > 0 && rl_dist( here.get_bub( wander_pos ).xy(), p ) <= 2 &&
        rl_dist( pos_abs().xy(), wander_pos.xy() ) <= wandf ) {
        return true;
    }

    if( can_see() && sees( here, tripoint_bub_ms( p, posz() ) ) ) {
        return true;
    }

    return false;
}

int monster::turns_to_reach( const point_bub_ms &p )
{
    map &here = target_map( *this );
    const tripoint_bub_ms t = { p, posz() };
    // HACK: This function is a(n old) temporary hack that should soon be removed
    const std::vector<tripoint_bub_ms> path = ccb::domains::maps::route( here,  *this,
            pathfinding_target::point( t ) );
    if( path.empty() ) {
        return 999;
    }

    double turns = 0.;
    for( size_t i = 0; i < path.size(); i++ ) {
        const tripoint_bub_ms &next = path[i];
        if( here.impassable( next ) ) {
            // No bashing through, it looks stupid when you go back and find
            // the doors intact.
            return 999;
        } else if( i == 0 ) {
            turns += static_cast<double>( ccb::domains::creatures::calc_movecost( *this,  here, pos_bub(),
                                          next ) ) / get_speed();
        } else {
            turns += static_cast<double>( ccb::domains::creatures::calc_movecost( *this,  here, path[i - 1],
                                          next ) ) / get_speed();
        }
    }

    return static_cast<int>( turns + .9 ); // Halve (to get turns) and round up
}

void ccb::domains::creatures::shove_vehicle( monster &mon,
        const tripoint_bub_ms &remote_destination,
        const tripoint_bub_ms &nearby_destination )
{
    map &here = target_map( mon );
    if( !mon.has_flag( mon_flag_PUSH_VEH ) || mon.is_hallucination() ) {
        return;
    }
    optional_vpart_position vp = here.veh_at( nearby_destination );
    if( !vp ) {
        return;
    }
    vehicle &veh = vp->vehicle();
    const units::mass veh_mass = veh.total_mass( here );
    int shove_moves_minimal = 0;
    int shove_veh_mass_moves_factor = 0;
    int shove_velocity = 0;
    float shove_damage_min = 0.00F;
    float shove_damage_max = 0.00F;
    switch( mon.get_size() ) {
        case creature_size::tiny:
        case creature_size::small:
            break;
        case creature_size::medium:
            if( veh_mass < 500_kilogram ) {
                shove_moves_minimal = 150;
                shove_veh_mass_moves_factor = 20;
                shove_velocity = 500;
                shove_damage_min = 0.00F;
                shove_damage_max = 0.01F;
            }
            break;
        case creature_size::large:
            if( veh_mass < 1000_kilogram ) {
                shove_moves_minimal = 100;
                shove_veh_mass_moves_factor = 8;
                shove_velocity = 1000;
                shove_damage_min = 0.00F;
                shove_damage_max = 0.03F;
            }
            break;
        case creature_size::huge:
            if( veh_mass < 2000_kilogram ) {
                shove_moves_minimal = 50;
                shove_veh_mass_moves_factor = 4;
                shove_velocity = 1500;
                shove_damage_min = 0.00F;
                shove_damage_max = 0.05F;
            }
            break;
        default:
            break;
    }
    if( shove_velocity <= 0 ) {
        return;
    }
    //~ %1$s - monster name, %2$s - vehicle name
    add_msg_if_player_sees( mon.world(), mon.pos_bub(), m_bad,
                            _( "%1$s shoves %2$s out of their way!" ),
                            mon.disp_name(),
                            veh.disp_name() );
    int shove_moves = shove_veh_mass_moves_factor * veh_mass / 10_kilogram;
    shove_moves = std::max( shove_moves, shove_moves_minimal );
    mon.mod_moves( -shove_moves );
    const tripoint_rel_ms destination_delta( remote_destination - nearby_destination );
    const tripoint_rel_ms shove_destination( clamp( destination_delta.x(), -1, 1 ),
            clamp( destination_delta.y(), -1, 1 ),
            clamp( destination_delta.z(), -1, 1 ) );
    veh.skidding = true;
    veh.velocity = shove_velocity;
    if( shove_destination != tripoint_rel_ms::zero ) {
        if( shove_destination.z() != 0 ) {
            veh.vertical_velocity = shove_destination.z() < 0 ? -shove_velocity : +shove_velocity;
        }
        ccb::domains::maps::move_vehicle( here,  veh, shove_destination, veh.face );
    }
    veh.move = tileray( destination_delta.xy() );
    ccb::domains::vehicles::collision::smash( veh,  here, shove_damage_min, shove_damage_max, 0.10F );
}

bool monster::can_pathfind() const
{
    return pathfinding_cd <= calendar::now( world() );
}

void monster::reset_pathfinding_cd()
{
    pathfinding_cd = calendar::now( world() );
    pathfinding_backoff = 2_seconds;
}

void monster::increment_pathfinding_cd()
{
    pathfinding_cd = calendar::now( world() ) + pathfinding_backoff;
    pathfinding_backoff = std::min( pathfinding_backoff * 2, 10_seconds );
}
