// Monster movement code; essentially, the AI
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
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
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/gates.h"
#include "domains/map/line.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster_destination_plan.h"
#include "domains/creatures/monster_local_cache.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/monster_oracle.h"
#include "domains/creatures/monster_scent_batch.h"
#include "domains/creatures/mtype.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/game/viewer.h"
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
#include "domains/vehicles/vehicle_uid.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"

#include "domains/creatures/monmove_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/map/map.h"

using ccb::internal::monmove_split::target_map;

static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const field_type_str_id field_fd_last_known( "fd_last_known" );
static const flag_id json_flag_AQUATIC( "AQUATIC" );
static const flag_id json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const flag_id json_flag_FLIES( "FLIES" );
static const json_character_flag json_flag_SNOWWALKING( "SNOWWALKING" );
static const species_id species_ZOMBIE( "ZOMBIE" );

// footsteps will determine how loud a monster's normal movement is
// and create a sound in the monsters location when they move
void monster::footsteps( const tripoint_bub_ms &p )
{
    if( is_hallucination() ) {
        return;
    }

    if( made_footstep ) {
        return;
    }
    made_footstep = true;
    int volume = 6; // same as player's footsteps
    if( flies() || has_flag( mon_flag_SILENTMOVES ) ) {
        volume = 0;    // Flying monsters don't have footsteps!
    }
    if( digging() ) {
        volume = 10;
    }
    switch( type->size ) {
        case creature_size::tiny:
            volume = 0; // No sound for the tinies
            break;
        case creature_size::small:
            volume /= 3;
            break;
        case creature_size::medium:
            break;
        case creature_size::large:
            volume *= 1.5;
            break;
        case creature_size::huge:
            volume *= 2;
            break;
        default:
            break;
    }
    if( has_flag( mon_flag_LOUDMOVES ) ) {
        volume += 6;
    } else if( has_flag( mon_flag_QUIETMOVES ) ) {
        volume -= 3;
    }
    if( volume == 0 ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    int dist = rl_dist( p, rt->player().pos_bub() );
    sounds::add_footstep( rt, p, volume, dist, this, type->get_footsteps() );
}

static bool is_monster_scent_compatible( const mtype *type, const scenttype_id &type_scent )
{
    const std::set<scenttype_id> &tracked_scents = type->scents_tracked;
    const std::set<scenttype_id> &ignored_scents = type->scents_ignored;
    bool right_scent = false;
    if( !tracked_scents.empty() ) {
        right_scent = tracked_scents.find( type_scent ) != tracked_scents.end();
    }
    if( !type_scent.is_empty() ) {
        const std::set<species_id> &receptive_species = type_scent->receptive_species;
        const std::set<species_id> &monster_species = type->species;
        std::vector<species_id> v_intersection;
        std::set_intersection( receptive_species.begin(), receptive_species.end(), monster_species.begin(),
                               monster_species.end(), std::back_inserter( v_intersection ) );
        if( !v_intersection.empty() ) {
            right_scent = true;
        }
    }
    if( !ignored_scents.empty() && ignored_scents.find( type_scent ) != ignored_scents.end() ) {
        right_scent = false;
    }
    return right_scent;
}

tripoint_bub_ms ccb::domains::creatures::scent_move( monster &mon )
{
    map &here = target_map( mon );
    // TODO: Remove when scentmap is 3D
    if( std::abs( mon.posz() - here.get_abs_sub().z() ) > SCENT_MAP_Z_REACH ) {
        return { -1, -1, INT_MIN };
    }
    ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->scent() != nullptr && rt->primary_character() != nullptr );
    scent_map &scents = *rt->scent();
    bool in_range = scents.inbounds( mon.pos_bub() );
    if( !in_range ) {
        return { -1, -1, INT_MIN };
    }

    std::vector<tripoint_bub_ms> sdirection;
    std::vector<tripoint_bub_ms> smoves;

    int bestsmell = 10; // Squares with smell 0 are not eligible targets.
    int smell_threshold = 200; // Squares at or above this level are ineligible.
    if( mon.has_flag( mon_flag_KEENNOSE ) ) {
        bestsmell = 1;
        smell_threshold = 400;
    }
    if( here.is_outside( mon.pos_bub() ) && !mon.is_likely_underwater( here ) &&
        rt->weather() != nullptr ) {
        weather_manager &weather = *rt->weather();
        const int precipitation = static_cast<int>( weather.weather_id->precip );
        const int wind = std::max( 0, weather.windspeed );
        bestsmell += precipitation * 3 + wind / 5;
        if( weather.get_temperature( mon.pos_bub() ) < units::from_celsius( 0 ) ) {
            bestsmell *= mon.is_warm() && !mon.in_species( species_ZOMBIE ) ? 2 : 3;
        }
    }

    Character &player_character = rt->player();
    const bool fleeing = mon.is_fleeing( player_character );
    int scent_here = scents.get_unsafe( mon.pos_bub() );
    if( fleeing ) {
        bestsmell = scent_here;
    }

    tripoint_bub_ms next( -1, -1, mon.posz() );
    // Scent is too weak, can't follow it.
    if( scent_here == 0 ) {
        return next;
    }
    // Check for the scent type being compatible.
    const scenttype_id &type_scent = scents.get_type();
    if( !is_monster_scent_compatible( mon.type, type_scent ) ) {
        return { -1, -1, INT_MIN };
    }

    const bool can_bash = !mon.type->bash_skill.empty();
    if( !fleeing && scent_here > smell_threshold ) {
        // Smell too strong to track, wander around
        sdirection.push_back( mon.pos_bub() );
    } else if( const auto prepared = fleeing ? std::nullopt :
                                     monster_scent_batch::directions( here, scents, mon.pos_bub(), bestsmell ) ) {
        sdirection = *prepared;
    } else {
        const bool sample_scent = monster_scent_batch::should_observe_serial( here );
        const auto scent_started = sample_scent ? std::chrono::steady_clock::now() :
                                   std::chrono::steady_clock::time_point{};
        // Get direction of scent
        for( const tripoint_bub_ms &dest : here.points_in_radius( mon.pos_bub(), 1, SCENT_MAP_Z_REACH ) ) {
            int smell = scents.get( dest );

            if( ( !fleeing && smell < bestsmell ) || ( fleeing && smell > bestsmell ) ) {
                continue;
            }
            if( ( !fleeing && smell > bestsmell ) || ( fleeing && smell < bestsmell ) ) {
                sdirection.clear();
                sdirection.push_back( dest );
                bestsmell = smell;
            } else if( ( !fleeing && smell == bestsmell ) || ( fleeing && smell == bestsmell ) ) {
                sdirection.push_back( dest );
            }
        }
        if( sample_scent ) {
            monster_scent_batch::observe_serial( here, std::chrono::duration<double, std::micro>(
                    std::chrono::steady_clock::now() - scent_started ).count() );
        }
    }

    monster_local_cache<bool, 2, SCENT_MAP_Z_REACH> movement_cache;
    std::optional<std::map<damage_type_id, int>> estimate;
    const tripoint_bub_ms origin = mon.pos_bub();
    for( const tripoint_bub_ms &direction : sdirection ) {
        // Retain duplicate destinations: they weight the random choice.
        for( const tripoint_bub_ms &dest : here.points_in_radius( direction, 1 ) ) {
            const tripoint_rel_ms offset = dest - origin;
            if( movement_cache.get( offset.raw(), [&]() {
            if( !ccb::domains::maps::valid_move( here,  origin, dest, can_bash, true ) ) {
                    return false;
                }
                if( mon.can_move_to( dest ) || dest == player_character.pos_bub() ) {
                    return true;
                }
                if( !can_bash ) {
                    return false;
                }
                if( !estimate ) {
                    estimate = ccb::domains::creatures::bash_estimate( mon );
                }
                return ccb::domains::maps::bash_rating( here,  *estimate, dest ) > 0;
            } ) ) {
                smoves.push_back( dest );
            }
        }
    }

    return random_entry( player_character.world(),  smoves, next );
}

static int calc_monster_filtered_fieldcost( const monster &mon, const field &fld )
{
    int cost = 0;
    for( const std::pair<const int_id<field_type>, field_entry> &pair : fld ) {
        if( !mon.is_immune_field( pair.first ) ) {
            const int mc = pair.second.get_intensity_level().move_cost;
            if( mc >= 0 ) {
                cost += mc;
            } else {
                debugmsg( "%s cannot pass through field %s. monster::calc_movecost expects to be called with valid destination.",
                          mon.get_name(), pair.first->get_name() );
                return -1;
            }
        }
    }
    return cost;
}

static int compute_subtile_monster_movecost( const map &here, const tripoint_bub_ms &from,
        const tripoint_bub_ms &to, const tripoint_bub_ms &where )
{
    using ccb::domains::vehicles::subtile::evaluate_vehicle_step;
    using ccb::domains::vehicles::subtile::step_actor_ctx;
    using ccb::domains::vehicles::subtile::step_verdict;
    using ccb::domains::vehicles::subtile::subtile_step_plan;
    step_actor_ctx ctx;
    ctx.ch = nullptr;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = true;
    const subtile_step_plan plan = evaluate_vehicle_step( here, from, to, ctx );
    if( plan.verdict != step_verdict::clear && where != from ) {
        return 0;
    }
    int part_pen = 0;
    if( where == to && plan.target_vehicle != nullptr && plan.target_part_idx >= 0 &&
        plan.target_part_idx < plan.target_vehicle->part_count() ) {
        part_pen = plan.target_vehicle->part( plan.target_part_idx ).move_penalty();
    }
    return std::max( 2, part_pen + 4 );
}

static bool try_bash_subtile_blocker( monster &mon, map &here, const tripoint_bub_ms &p )
{
    const tripoint_bub_ms mon_pos = mon.pos_bub( here );
    const optional_vpart_position vp_from = here.inbounds( mon_pos ) ? here.veh_at( mon_pos ) :
                                            optional_vpart_position( std::nullopt );
    const optional_vpart_position vp_to = here.veh_at( p );
    if( !( ( vp_from && vp_from->vehicle().is_subtile() ) ||
           ( vp_to && vp_to->vehicle().is_subtile() ) ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary( here, mon_pos, p ) ) ) {
        return false;
    }
    ccb::domains::vehicles::subtile::step_actor_ctx ctx;
    ctx.ch = nullptr;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = true;
    const ccb::domains::vehicles::subtile::subtile_step_plan plan =
        ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, mon_pos, p, ctx );
    if( plan.verdict == ccb::domains::vehicles::subtile::step_verdict::clear ||
        plan.target_vehicle == nullptr || plan.blocker_part_idx < 0 ) {
        return false;
    }
    vehicle *const bveh =
        vehicle::find_vehicle_by_uid( here, plan.target_vehicle->uid().get_value() );
    if( bveh == nullptr || plan.blocker_part_idx >= bveh->part_count() ) {
        return false;
    }
    const tripoint_bub_ms bash_pos = bveh->bub_part_pos( here, plan.blocker_part_idx );
    const std::map<damage_type_id, int> bashskill =
        ccb::domains::creatures::group_bash_skill( mon, p );
    for( const std::pair<const damage_type_id, int> &dam : bashskill ) {
        ccb::domains::vehicles::collision::damage( *bveh, here, plan.blocker_part_idx, dam.second,
                dam.first );
    }
    sounds::sound( here.world(), bash_pos, 18, sounds::sound_t::combat, _( "crash!" ),
                   false, "smash_success", "hit_vehicle" );
    mon.mod_moves( -mon.get_speed() );
    return true;
}

static bool calc_monster_tile_movecost( const monster &mon, const map &here,
                                        const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                                        const tripoint_bub_ms &where, const bool force,
                                        int &cost )
{
    if( mon.flies() &&
        !( mon.swims() && here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, where ) ) ) {
        cost += 2;
        return true;
    }
    const furn_t &furniture = here.furn( where ).obj();
    const ter_t &terrain = here.ter( where ).obj();
    const field &fld = here.field_at( where );
    const optional_vpart_position vp = here.veh_at( where );
    vehicle *const veh = vp ? &vp->vehicle() : nullptr;
    const int part = veh ? vp->part_index() : -1;

    if( veh != nullptr && !mon.has_flag( json_flag_AQUATIC ) ) {
        const vpart_position vpos( const_cast<vehicle &>( *veh ), part );
        int veh_movecost = vpos.get_movecost();
        if( veh_movecost == 0 && ccb::domains::creatures::can_climb_vehicle_window( mon,  here, where ) ) {
            veh_movecost = vpart_position::window_climb_movecost;
        }
        if( veh_movecost <= 0 && veh->is_subtile() ) {
            veh_movecost = compute_subtile_monster_movecost( here, from, to, where );
        }
        const int fieldcost = calc_monster_filtered_fieldcost( mon, fld );
        if( ( veh_movecost <= 0 || fieldcost < 0 ) && where == from ) {
            debugmsg( "%s cannot move to %s. monster::calc_movecost expects to be called with valid destination.",
                      mon.get_name(), veh_movecost ? veh->disp_name() : fld.displayed_field_type().id().str() );
            return false;
        }
        cost += veh_movecost + fieldcost;
        return true;
    }

    if( terrain.movecost < 0 && where == to ) {
        debugmsg( "%s cannot enter unwalkable terrain %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), terrain.name() );
        return false;
    }
    if( ccb::domains::creatures::is_aquatic_danger( mon,  where ) && where == to ) {
        debugmsg( "%s cannot swim or move in %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), veh ? veh->disp_name() : terrain.name() );
        return false;
    }
    if( terrain.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
        terrain.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER ) ) {
        if( mon.swims() ) {
            cost += ccb::domains::creatures::get_swim_mod( mon );
            return true;
        }
        cost += terrain.movecost;
    } else if( mon.has_flag( mon_flag_AQUATIC ) && !force && where == to ) {
        debugmsg( "Aquatic %s cannot enter non-swimmable %s. monster::calc_movecost expects to be called with valid destination.",
                  mon.get_name(), veh ? veh->disp_name() : terrain.name() );
        return false;
    } else if( mon.digging() && terrain.has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ) {
        cost += ccb::domains::creatures::get_dig_mod( mon );
        return true;
    } else if( terrain.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
               ( from.z() != to.z() && terrain.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z ) ) ) {
        if( mon.climbs() ) {
            cost += terrain.movecost * ccb::domains::creatures::get_climb_mod( mon );
        } else if( force || where == from ) {
            cost += terrain.movecost;
            return true;
        } else {
            debugmsg( "%s cannot climb over %s. monster::calc_movecost expects to be called with valid destination.",
                      mon.get_name(), terrain.name() );
            return false;
        }
    } else {
        cost += terrain.movecost;
    }

    if( furniture.id ) {
        if( furniture.movecost <= 0 ) {
            add_msg_debug( debugmode::DF_MONMOVE, "%s cannot move over furn at: (%i, %i, %i): %s, movemod:%i",
                           mon.name(), where.x(), where.y(), where.z(), furniture.name(), furniture.movecost );
        } else if( furniture.has_flag( ter_furn_flag::TFLAG_CLIMBABLE ) ||
                   ( from.z() != to.z() && terrain.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z ) ) ) {
            if( mon.climbs() || force ) {
                cost += furniture.movecost * ccb::domains::creatures::get_climb_mod( mon );
            } else if( where == to ) {
                cost += furniture.movecost;
            } else {
                debugmsg( "%s cannot climb over %s. monster::calc_movecost expects to be called with valid destination.",
                          mon.get_name(), furniture.name() );
                return false;
            }
        } else if( furniture.has_flag( "BRIDGE" ) ) {
            cost = furniture.movecost + 2;
        } else {
            cost += furniture.movecost;
        }
    }
    const int fieldcost = calc_monster_filtered_fieldcost( mon, fld );
    if( fieldcost < 0 && !force ) {
        return false;
    }
    cost += fieldcost;
    return true;
}

int ccb::domains::creatures::calc_movecost( const monster &mon,  const map &here,
        const tripoint_bub_ms &from,
        const tripoint_bub_ms &to, const bool force )
{
    std::map<tripoint_bub_ms, int> tilecosts = { { from, 0 }, { to, 0 } };
    for( auto &[where, cost] : tilecosts ) {
        if( !calc_monster_tile_movecost( mon, here, from, to, where, force, cost ) ) {
            return 0;
        }
    }
    int movecost = std::max( tilecosts[from] + tilecosts[to], 1 ) * 25;
    if( !mon.has_flag( json_flag_FLIES ) && !mon.has_flag( json_flag_SNOWWALKING ) ) {
        const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
        cata_assert( rt != nullptr && rt->weather() != nullptr );
        movecost += snow_move_penalty( rt->weather()->get_snow_cover( here, to ) );
    }
    const bool swimming = mon.swims() &&
                          here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, to );
    if( ( !mon.flies() || swimming ) && north_america::elevation_active( here.world() ) ) {
        const double grade = north_america::grade_between( here, from, to );
        movecost = std::max( 1, static_cast<int>( std::lround(
                                 movecost * north_america::grade_move_multiplier( grade ) ) ) );
    }
    return movecost;
}

/*
 * Return points of an area extending 1 tile to either side and
 * (maxdepth) tiles behind basher.
 */
static std::vector<tripoint_bub_ms> get_bashing_zone( const tripoint_bub_ms &bashee,
        const tripoint_bub_ms &basher,
        int maxdepth )
{
    std::vector<tripoint_bub_ms> direction;
    direction.reserve( 2 );
    direction.push_back( bashee );
    direction.push_back( basher );
    // Draw a line from the target through the attacker.
    std::vector<tripoint_bub_ms> path = continue_line( direction, maxdepth );
    // Remove the target.
    path.insert( path.begin(), basher );
    std::vector<tripoint_bub_ms> zone;
    // Go ahead and reserve enough room for all the points since
    // we know how many it will be.
    zone.reserve( 3 * maxdepth );
    tripoint_bub_ms previous = bashee;
    for( const tripoint_bub_ms &p : path ) {
        std::vector<point_bub_ms> swath = squares_in_direction( previous.xy(), p.xy() );
        for( const point_bub_ms &q : swath ) {
            zone.emplace_back( q, bashee.z() );
        }

        previous = p;
    }
    return zone;
}

bool ccb::domains::creatures::bash_at( monster &mon,  const tripoint_bub_ms &p )
{
    monster_motion_profile::scope timing( ccb::internal::monmove_split::active_profile( mon ),
                                          monster_motion_profile::stage::bash );
    map &here = target_map( mon );

    if( p.z() != mon.posz() ) {
        // TODO: Remove this
        return false;
    }

    //Hallucinations can't bash stuff.
    if( mon.is_hallucination() || ( ccb::domains::creatures::can_climb_vehicle_window( mon, here, p ) &&
                                    mon.can_move_to( p ) ) ) {
        return false;
    }

    // Don't bash if a friendly monster is standing there
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    monster *target = rt->creatures()->creature_at<monster>( p );
    if( target != nullptr && mon.attitude_to( *target ) == Creature::Attitude::FRIENDLY ) {
        return false;
    }

    // Note: Cramped space preventing movement is currently 'turned off', so the chance for them bashing is purposefully low
    // This variable remains for maintenance purposes and the 1-in-1000 chance to prevent clang from complaining.
    const bool cramped = mon.will_be_cramped_in_vehicle_tile( here, here.get_abs( p ) );
    bool try_bash = !mon.can_move_to( p ) ||
                    ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  3 ) || ( cramped &&
                            ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  1000 ) );
    if( !try_bash ) {
        return false;
    }

    if( mon.type->bash_skill.empty() ) {
        return false;
    }

    if( try_bash_subtile_blocker( mon, here, p ) ) {
        return true;
    }

    tripoint_bub_ms bash_pos = p;
    if( !( ccb::domains::maps::is_bashable_furn( here,  p ) || here.veh_at( p ).obstacle_at_part() ) ) {
        tripoint_bub_ms blocker_pos = p;
        const bool veh_blocked =
            ccb::domains::vehicles::subtile::find_vehicle_melee_blocker(
                here, mon.pos_bub(), p, nullptr, blocker_pos ) >= 0 &&
            blocker_pos.z() == mon.posz() && rl_dist( mon.pos_bub(), blocker_pos ) <= 1 &&
            here.veh_at( blocker_pos ).obstacle_at_part();
        if( veh_blocked ) {
            bash_pos = blocker_pos;
        } else {
            // if the only thing here is road or flat, rarely bash it
            bool flat_ground = here.has_flag( ter_furn_flag::TFLAG_ROAD, p ) ||
                               here.has_flag( ter_furn_flag::TFLAG_FLAT, p );
            if( !ccb::domains::maps::is_bashable_ter( here,  p ) || ( flat_ground &&
                    !ccb::sim::random::chance( ( target != nullptr ? target->world() : nullptr ),  50 ) ) ) {
                return false;
            }
        }
    }

    std::map<damage_type_id, int> bashskill = ccb::domains::creatures::group_bash_skill( mon,
            bash_pos );
    ccb::domains::maps::bash( here,  bash_pos, bashskill );
    mon.mod_moves( -mon.get_speed() );
    return true;
}

std::map<damage_type_id, int> ccb::domains::creatures::bash_estimate( const monster &mon )
{
    std::map<damage_type_id, int> estimate = ccb::domains::creatures::bash_skill( mon );
    if( mon.has_flag( mon_flag_GROUP_BASH ) ) {
        // Right now just give them a boost so they try to bash a lot of stuff.
        // TODO: base it on number of nearby friendlies.
        for( std::pair<const damage_type_id, int> &pr : estimate ) {
            pr.second *= 2;
        }
    }
    return estimate;
}

std::map<damage_type_id, int> ccb::domains::creatures::bash_skill( const monster &mon )
{
    return mon.type->bash_skill;
}

static void add_map( std::map<damage_type_id, int> &to, const std::map<damage_type_id, int> &from,
                     double divisor )
{
    for( const std::pair<const damage_type_id, int> &dam : from ) {
        auto ret = to.emplace( dam.first, static_cast<int>( dam.second / divisor ) );
        // add to existing, emplace had no effect
        if( !ret.second ) {
            ret.first->second += dam.second / divisor;
        }
    }
}

std::map<damage_type_id, int> ccb::domains::creatures::group_bash_skill( monster &mon,
        const tripoint_bub_ms &target )
{
    if( !mon.has_flag( mon_flag_GROUP_BASH ) ) {
        return ccb::domains::creatures::bash_skill( mon );
    }
    std::map<damage_type_id, int> ret;

    // pileup = more bash skill, but only help bashing mob directly in front of target
    const int max_helper_depth = 5;
    const std::vector<tripoint_bub_ms> bzone = get_bashing_zone( target, mon.pos_bub(),
            max_helper_depth );

    const ccb::sim::WorldRuntime *const rt = mon.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    monster_local_cache < monster *, max_helper_depth + 1, 0 > helper_cache;
    const tripoint_bub_ms origin = mon.pos_bub();
    for( const tripoint_bub_ms &candidate : bzone ) {
        monster *mon = nullptr;
        const auto visit = [&]( const tripoint_bub_ms & in_path ) {
            const tripoint_rel_ms offset = in_path - origin;
            mon = helper_cache.get( offset.raw(), [&]() -> monster * {
                monster *helper = creatures.creature_at<monster>( in_path );
                return helper && helper->has_flag( mon_flag_GROUP_BASH ) &&
                !helper->is_hallucination() ? helper : nullptr;
            } );
            return mon != nullptr;
        };
        // Match line_to's equal-endpoint case and traversal order without a vector.
        if( target == candidate ) {
            visit( target );
        } else {
            bresenham( target, candidate, 0, 0, visit );
        }
        if( !mon ) {
            continue;
        }
        add_map( ret, mon->type->bash_skill, rl_dist( candidate, target ) );
    }

    return ret;
}

bool monster::attack_at( const tripoint_bub_ms &p )
{
    monster_motion_profile::scope timing( ccb::internal::monmove_split::active_profile( *this ),
                                          monster_motion_profile::stage::attack );
    const map &here = target_map( *this );

    // Aquatic monsters that are underwater should not be able to attack
    // through the surface above them, except they may attack other monsters
    // that are also underwater (fish fighting under the ice).
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();

    if( is_underwater() && here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, pos_bub() ) ) {
        monster *target_mon = creatures.creature_at<monster>( p );
        if( !( target_mon != nullptr && target_mon->is_underwater() ) ) {
            return false;
        }
    }

    if( has_flag( mon_flag_PACIFIST ) || has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }

    cata_assert( rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    // Targeting player location
    if( p == player_character.pos_bub() &&
        ( p.z() == pos_bub().z() || here.on_matching_stairs( pos_bub(), p ) ) ) {
        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, pos_bub(), p, &player_character, this ) ) {
            return false;
        }
        if( sees( here, player_character ) ) {
            return melee_attack( player_character );
        } else {
            // Creature stumbles into a player it cannot see, briefly becoming aware of their location
            return stumble_invis( player_character );
        }
    }

    if( monster *mon_ = creatures.creature_at<monster>( p, is_hallucination() ) ) {
        monster &mon = *mon_;

        // Don't attack yourself.
        if( &mon == this ) {
            return false;
        }

        // With no melee dice, we can't attack, but we had to process until here
        // because hallucinations require no melee dice to destroy.
        if( type->melee_dice <= 0 ) {
            return false;
        }

        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, pos_bub(), p, &mon, this ) ) {
            return false;
        }

        Creature::Attitude attitude = attitude_to( mon );
        // mon_flag_ATTACKMON == hulk behavior, whack everything in your way
        if( attitude == Attitude::HOSTILE || has_flag( mon_flag_ATTACKMON ) ) {
            const int hp_before = mon.get_hp();
            const bool attacked = melee_attack( mon );
            if( attacked && rt->player_view() != nullptr && rt->player_view()->sees( here, p ) ) {
                const int dam_dealt = std::max( 0, hp_before - mon.get_hp() );
                ccb::sim::session::draw_hit_mon(
                { p.x(), p.y(), p.z() }, mon, mon.is_dead(), dam_dealt, this );
            }
            return attacked;
        }

        return false;
    }

    npc *const guy = creatures.creature_at<npc>( p, is_hallucination() );
    if( guy && type->melee_dice > 0 ) {
        if( ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, pos_bub(), p, guy, this ) ) {
            return false;
        }
        // For now we're always attacking NPCs that are getting into our
        // way. This is consistent with how it worked previously, but
        // later on not hitting allied NPCs would be cool.
        guy->on_attacked( *this ); // allow NPC hallucination to be one shot by monsters
        return melee_attack( *guy );
    }

    // Attack last known position despite empty
    if( has_effect( effect_stumbled_into_invisible ) &&
        ccb::domains::maps::has_field_at( here,  p, field_fd_last_known ) &&
        !sees( here, player_character ) &&
        attitude_to( player_character ) == Attitude::HOSTILE ) {
        return attack_air( tripoint_bub_ms( p ) );
    }

    // Nothing to attack.
    return false;
}
