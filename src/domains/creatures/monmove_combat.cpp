// Monster movement code; essentially, the AI
#include "domains/creatures/monster.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/safe_reference.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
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
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/gates.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster_destination_plan.h"
#include "domains/creatures/monster_movement_plan.h"
#include "domains/creatures/monster_oracle.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/map/pathfinding.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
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
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"

#include "domains/creatures/monmove_internal.h"
#include "domains/creatures/monster_ops.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

using ccb::internal::monmove_split::target_map;

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_pushed( "pushed" );
static const efftype_id effect_stunned( "stunned" );
static const flag_id json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const itype_id itype_gasoline( "gasoline" );
static const itype_id itype_napalm( "napalm" );
static const itype_id itype_pressurized_tank( "pressurized_tank" );

static tripoint_bub_ms find_closest_stair( const map &here, const tripoint_bub_ms &near_this,
        const ter_furn_flag stair_type )
{
    std::optional<tripoint_bub_ms> candidate = find_point_closest_first( near_this, 0, 10, [&here,
    stair_type]( const tripoint_bub_ms & candidate ) {
        return here.has_flag( stair_type, candidate );
    } );

    if( candidate != std::nullopt ) {
        return *candidate;
    }
    // we didn't find it
    return near_this;
}

static void log_monster_water_transition( const monster &mon, const map &here,
        const tripoint_bub_ms &pos, const tripoint_bub_ms &destination,
        const bool was_water, const bool will_be_water )
{
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    if( !options_manager::get_option<bool>( rt != nullptr ? rt->options() : nullptr,
                                            "LOG_MONSTER_MOVEMENT" ) ) {
        return;
    }
    if( was_water && mon.flies() ) {
        if( ccb::sim::random::chance( here.world(),  4 ) ) {
            add_msg_if_player_sees( mon, m_warning, _( "A %1$s flies over the %2$s!" ),
                                    mon.name(), here.tername( pos ) );
        }
    } else if( was_water && !will_be_water ) {
        add_msg_if_player_sees( mon, m_warning,
                                pgettext( "monster movement", "A %1$s %2$s from the %3$s!" ),
                                mon.name(), mon.swims() || mon.has_flag( mon_flag_AQUATIC )
                                ? _( "leaps" ) : _( "emerges" ), here.tername( pos ) );
    } else if( !was_water && will_be_water ) {
        add_msg_if_player_sees( mon, m_warning,
                                pgettext( "monster movement", "A %1$s %2$s into the %3$s!" ),
                                mon.name(), mon.swims() || mon.has_flag( mon_flag_AQUATIC )
                                ? _( "dives" ) : _( "sinks" ), here.tername( destination ) );
    }
}

static void apply_monster_move_trails( monster &mon, map &here, const tripoint_bub_ms &pos,
                                       const tripoint_bub_ms &destination )
{
    if( mon.digging() && here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos ) ) {
        int factor = 4;
        switch( mon.type->size ) {
            case creature_size::medium:
                factor = 4;
                break;
            case creature_size::large:
                factor = 3;
                break;
            case creature_size::huge:
                factor = 2;
                break;
            case creature_size::num_sizes:
                debugmsg( "ERROR: Invalid Creature size class." );
                factor = 0;
                break;
            default:
                factor = 4;
                break;
        }
        here.add_field( pos, fd_churned_earth, 2 );
        for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 1, 0 ) ) {
            if( here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, dest ) &&
                ccb::sim::random::chance( here.world(),  factor ) ) {
                here.add_field( dest, fd_churned_earth, 2 );
            }
        }
    }
    if( mon.has_flag( mon_flag_ACIDTRAIL ) ) {
        here.add_field( pos, fd_acid, 3 );
    }
    if( mon.has_flag( mon_flag_SHORTACIDTRAIL ) && ccb::sim::random::chance( here.world(),  5 ) ) {
        here.add_field( pos, fd_acid, 3 );
    }
    if( mon.has_flag( mon_flag_SLUDGETRAIL ) ) {
        for( const tripoint_bub_ms &sludge_p : here.points_in_radius( pos, 1 ) ) {
            const int fstr = 3 - ( std::abs( sludge_p.x() - pos.x() ) + std::abs( sludge_p.y() - pos.y() ) );
            if( fstr >= 2 ) {
                here.add_field( sludge_p, fd_sludge, fstr );
            }
        }
    }
    if( mon.has_flag( mon_flag_SMALLSLUDGETRAIL ) && ccb::sim::random::chance( here.world(),  2 ) ) {
        here.add_field( pos, fd_sludge, 1 );
    }
    if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) ) {
        if( mon.has_flag( mon_flag_DRIPS_NAPALM ) && ccb::sim::random::chance( here.world(),  10 ) &&
            mon.ammo[itype_pressurized_tank] > 0 ) {
            here.add_item_or_charges( pos, item( itype_napalm, calendar::now( mon.world() ), 50 ) );
            mon.ammo[itype_pressurized_tank] -= 50;
        }
        if( mon.has_flag( mon_flag_DRIPS_GASOLINE ) && ccb::sim::random::chance( here.world(),  5 ) ) {
            here.add_item_or_charges( pos, item( itype_gasoline ) );
        }
    }
}

bool monster::move_to( const tripoint_bub_ms &p, bool force, bool step_on_critter,
                       const float stagger_adjustment )
{
    monster_motion_profile::scope timing( ccb::internal::monmove_split::active_profile( *this ),
                                          monster_motion_profile::stage::step );
    map &here = target_map( *this );
    const tripoint_bub_ms pos = pos_bub( here );

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( rt );
    if( script_port.has_native_hook( "on_monster_try_move" ) ) {
        const safe_reference<map> context = here.get_context_reference();
        const ccb::sim::scripting::DomainCallbackArgs payload = {
            { "monster", static_cast<const Creature *>( this ) },
            { "from", ccb::sim::scripting::DomainCallbackPoint( "bub_ms", pos ) },
            { "to", ccb::sim::scripting::DomainCallbackPoint( "bub_ms", p ) },
            { "force", force }
        };
        if( !script_port.dispatch_native_hook( "on_monster_try_move", payload ) ||
            context.get() != &here ||
            !rt->creatures()->is_present( this ) ) {
            return false;
        }
    }

    const bool on_ground = !digging() && !flies();
    const bool z_move = p.z() != pos.z();
    const bool going_up = p.z() > pos.z();
    tripoint_bub_ms destination( p );
    if( going_up && here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) ) {
        destination = find_closest_stair( here, tripoint_bub_ms( p ), ter_furn_flag::TFLAG_GOES_DOWN );
    } else if( z_move && !going_up && here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) ) {
        destination = find_closest_stair( here, tripoint_bub_ms( p ), ter_furn_flag::TFLAG_GOES_UP );
    }

    Creature *critter = rt->creatures()->creature_at( destination, is_hallucination() );
    if( !force && ( !can_move_to( destination ) || ( critter != nullptr && !step_on_critter ) ) ) {
        return false;
    }

    const float cost = stagger_adjustment *
                       static_cast<float>( ccb::domains::creatures::calc_movecost( *this,  here, pos, destination,
                                           force ) );
    if( cost <= 0.0f ) {
        return false;
    }
    mod_moves( -static_cast<int>( std::ceil( cost ) ) );

    const bool was_water = is_likely_underwater( here );
    const bool will_be_water =
        on_ground && (
            has_flag( mon_flag_AQUATIC ) || ( can_submerge() && !here.veh_at( destination ) ) ||
            ( swims() && here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, destination ) )
        ) && ( here.is_divable( destination ) ||
               here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, destination ) ||
               ( has_flag( mon_flag_AQUATIC ) &&
                 here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) ) );
    log_monster_water_transition( *this, here, pos, destination, was_water, will_be_water );

    if( const optional_vpart_position vp_orig = here.veh_at( pos_abs() ) ) {
        ccb::domains::vehicles::kinematics::invalidate_mass( vp_orig->vehicle() );
    }
    setpos( here, destination );
    footsteps( destination );
    underwater = will_be_water;
    if( const optional_vpart_position vp_dest = here.veh_at( destination ) ) {
        ccb::domains::vehicles::kinematics::invalidate_mass( vp_dest->vehicle() );
        if( will_be_cramped_in_vehicle_tile( here, here.get_abs( p ) ) ) {
            add_effect( effect_cramped_space, 2_turns, true );
        }
    }
    if( is_hallucination() ) {
        return true;
    }

    if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, destination ) &&
        on_ground && !ccb::domains::maps::has_vehicle_floor( here, destination ) ) {
        add_effect( effect_bouldering, 1_turns, true );
    } else if( has_effect( effect_bouldering ) ) {
        remove_effect( effect_bouldering );
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_SIGHT, destination ) && on_ground ) {
        add_effect( effect_no_sight, 1_turns, true );
    } else if( has_effect( effect_no_sight ) ) {
        remove_effect( effect_no_sight );
    }

    if( !ccb::domains::maps::has_vehicle_floor( here, destination ) ) {
        if( type->size != creature_size::tiny && on_ground ) {
            const int sharp_damage = ccb::sim::random::range( here.world(),  1, 10 );
            const int rough_damage = ccb::sim::random::range( here.world(),  1, 2 );
            if( here.has_flag( ter_furn_flag::TFLAG_SHARP, pos ) &&
                !ccb::sim::random::chance( here.world(),  4 ) &&
                get_armor_type( damage_cut, bodypart_id( "torso" ) ) < sharp_damage &&
                get_hp() > sharp_damage ) {
                ccb::domains::maps::bash( here, pos, sharp_damage );
                apply_damage( nullptr, bodypart_id( "torso" ), sharp_damage );
            }
            if( here.has_flag( ter_furn_flag::TFLAG_ROUGH, pos ) &&
                ccb::sim::random::chance( here.world(),  6 ) &&
                get_armor_type( damage_cut, bodypart_id( "torso" ) ) < rough_damage &&
                get_hp() > rough_damage ) {
                apply_damage( nullptr, bodypart_id( "torso" ), rough_damage );
            }
        }
        ccb::domains::maps::creature_on_trap( here, *this );
        if( is_dead() ) {
            return true;
        }
    }
    if( !will_be_water && ( digs() || can_dig() ) ) {
        underwater = here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, pos );
    }
    apply_monster_move_trails( *this, here, pos, destination );
    return true;
}

namespace
{
void trample_pushed_monster( monster &pusher, monster &critter, map &here,
                             ccb::sim::WorldRuntime &rt, const int movecost_from,
                             const int movecost_attacker )
{
    ccb::domains::game::swap_critters( rt, critter, pusher );
    critter.add_effect( effect_stunned, ccb::sim::random::range( here.world(), 0_turns, 2_turns ) );
    cata_assert( rt.primary_character() != nullptr );
    Character &player_character = rt.player();
    // Only print the message when near player or it can get spammy
    if( rl_dist( player_character.pos_bub(), pusher.pos_bub() ) < 4 ) {
        add_msg_if_player_sees( critter, m_warning, _( "The %1$s tramples %2$s." ),
                                pusher.name(), critter.disp_name() );
    }

    pusher.mod_moves( -movecost_attacker );
    if( movecost_from > 100 ) {
        critter.add_effect( effect_downed, time_duration::from_turns( movecost_from / 100 + 1 ) );
    } else {
        critter.mod_moves( -movecost_from );
    }
}
bool try_push_critter_onto_dest( monster &pusher, monster &critter, map &here,
                                 creature_tracker &creatures, const tripoint_bub_ms &p,
                                 const tripoint_bub_ms &dest, const int roll,
                                 const int movecost_from, const int movecost_attacker,
                                 const size_t depth, bool &abort_push )
{
    const int dest_movecost_from = 50 * here.move_cost( dest );
    Creature *critter_recur = creatures.creature_at( dest );
    if( !( critter_recur == nullptr || critter_recur->is_hallucination() ) ) {
        // Try to push recursively
        if( !critter_recur->can_be_recursively_pushed() ) {
            return false;
        }
        if( !ccb::domains::creatures::push_to( critter,  dest, roll, depth + 1 ) ) {
            abort_push = true;
            return false;
        }
        // The tile isn't necessarily free, need to check
        if( !creatures.creature_at( p ) ) {
            pusher.move_to( p );
        }
        pusher.mod_moves( -movecost_attacker );
        // Don't knock down a creature that successfully pushed another creature, just reduce moves
        critter.mod_moves( -dest_movecost_from );
        return true;
    }

    critter_recur = creatures.creature_at( dest );
    if( critter_recur != nullptr ) {
        if( critter_recur->is_hallucination() ) {
            critter_recur->die( &here, nullptr );
        }
    } else if( !critter.has_flag( mon_flag_IMMOBILE ) ) {
        critter.setpos( here, dest );
        pusher.move_to( p );
        pusher.mod_moves( -movecost_attacker );
        critter.add_effect( effect_downed, time_duration::from_turns( movecost_from / 100 + 1 ) );
    }
    return true;
}
} // namespace

bool ccb::domains::creatures::push_to( monster &mon,  const tripoint_bub_ms &p, const int boost,
                                       const size_t depth )
{
    monster_motion_profile::scope timing( ccb::internal::monmove_split::active_profile( mon ),
                                          monster_motion_profile::stage::push );
    map &here = target_map( mon );

    if( mon.is_hallucination() ) {
        // Don't let hallucinations push, not even other hallucinations
        return false;
    }

    if( !mon.has_flag( mon_flag_PUSH_MON ) || depth > 2 || mon.has_effect( effect_pushed ) ||
        mon.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return false;
    }

    ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    // TODO: Generalize this to Creature
    monster *const critter = creatures.creature_at<monster>( p );
    if( critter == nullptr || critter == ( &mon ) ||
        p == mon.pos_bub() || critter->movement_impaired() ) {
        return false;
    }

    if( !mon.can_move_to( p ) ) {
        return false;
    }

    if( critter->is_hallucination() ) {
        // Kill the hallu, but return false so that the regular move_to is uses instead
        critter->die( &here, nullptr );
        return false;
    }

    // Stability roll of the pushed critter
    const int defend = critter->stability_roll();
    // Stability roll of the pushing zed
    const int attack = mon.stability_roll() + boost;
    if( defend > attack ) {
        return false;
    }

    const int movecost_from = 50 * here.move_cost( p );
    const int movecost_attacker = std::max( movecost_from, 200 - 10 * ( attack - defend ) );
    const tripoint_rel_ms dir = p - mon.pos_bub();

    // Mark self as pushed to simplify recursive pushing
    mon.add_effect( effect_pushed, 1_turns );

    for( size_t i = 0; i < 6; i++ ) {
        const point_rel_ms d( ccb::sim::random::range( here.world(),  -1, 1 ),
                              ccb::sim::random::range( here.world(),  -1, 1 ) );
        if( d.x() == 0 && d.y() == 0 ) {
            continue;
        }

        // Pushing forward is easier than pushing aside
        const int direction_penalty = std::abs( d.x() - dir.x() ) + std::abs( d.y() - dir.y() );
        if( direction_penalty > 2 ) {
            continue;
        }

        const tripoint_bub_ms dest( p + d );
        // Pushing into cars/windows etc. is harder
        const int movecost_penalty = here.move_cost( dest ) - 2;
        if( movecost_penalty <= -2 ) {
            // Can't push into unpassable terrain
            continue;
        }

        const int roll = attack - ( defend + direction_penalty + movecost_penalty );
        if( roll < 0 ) {
            continue;
        }

        bool abort_push = false;
        if( try_push_critter_onto_dest( mon, *critter, here, creatures, p, dest, roll,
                                        movecost_from, movecost_attacker, depth, abort_push ) ) {
            return true;
        }
        if( abort_push ) {
            return false;
        }
    }

    // Try to trample over a much weaker zed (or one with worse rolls)
    // Don't allow trampling with boost
    if( boost > 0 || attack < 2 * defend ) {
        return false;
    }

    trample_pushed_monster( mon, *critter, here, *rt, movecost_from, movecost_attacker );
    return true;
}

/**
 * Wander in a random direction, without stepping into water (if not a swimmer)
 * or into dangerious tiles (if has AVOID_DANGER flag)
 */
void ccb::domains::creatures::stumble_voluntary( monster &mon )
{
    add_msg_debug( debugmode::DF_MONMOVE, "%s starting monmove::stumble", mon.name() );
    mon.stumble_base( true );
}

/**
 * Forced stumble in a random direction
 */
void ccb::domains::creatures::stumble_involuntary( monster &mon )
{
    add_msg_debug( debugmode::DF_MONMOVE, "%s starting monmove::stumble_involuntary", mon.name() );
    mon.stumble_base( false );
}


/**
 * Stumble in a random direction
 */
void monster::stumble_base( const bool is_voluntary )
{
    monster_motion_profile::scope timing( ccb::internal::monmove_split::active_profile( *this ),
                                          monster_motion_profile::stage::stumble );
    // Only move every 10 turns.
    if( !ccb::sim::random::chance( world(),  10 ) ) {
        return;
    }

    map &here = target_map( *this );
    std::vector<tripoint_bub_ms> valid_stumbles;
    valid_stumbles.reserve( 11 );
    const bool avoid_water = has_flag( mon_flag_NO_BREATHE ) && !swims() &&
                             !has_flag( mon_flag_AQUATIC );
    for( const tripoint_bub_ms &dest : here.points_in_radius( pos_bub(), 1 ) ) {
        if( dest != pos_bub() ) {
            if( here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::below );
            } else if( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, dest ) ) {
                valid_stumbles.emplace_back( dest + tripoint::above );
            } else {
                valid_stumbles.push_back( dest );
            }
        }
    }

    // The same-z radius scan above cannot produce straight-up or straight-down
    // candidates; add them here, gated by stair / climb / swim / fly rules.
    if( is_voluntary ) {
        // Supported fliers can take off, aloft fliers prefer to settle and
        // don't get a stumble path upward.
        const bool flier_supported = flies() && ccb::domains::maps::has_floor_or_water( here,  pos_bub() );
        const bool flier_aloft = flies() && !ccb::domains::maps::has_floor_or_water( here,  pos_bub() );
        const tripoint_bub_ms below( pos_bub() + tripoint::below );
        if( ccb::domains::maps::valid_move( here,  pos_bub(), below, false, true ) ) {
            valid_stumbles.push_back( below );
            if( flier_aloft ) {
                valid_stumbles.push_back( below );
            }
        }
        const tripoint_bub_ms above( pos_bub() + tripoint::above );
        const bool stair_up = here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos_bub() ) &&
                              !here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos_bub() );
        const bool ladder_up = here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos_bub() ) &&
                               can_climb() &&
                               ccb::domains::maps::has_floor_or_support( here,  above );
        const bool swim_up = swims() &&
                             here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub() ) &&
                             here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, above );
        if( ( flier_supported || stair_up || ladder_up || swim_up ) &&
            ccb::domains::maps::valid_move( here,  pos_bub(), above, false, flies() ) ) {
            valid_stumbles.push_back( above );
        }
    }

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    creature_tracker &creatures = *rt->creatures();
    while( !valid_stumbles.empty() && !is_dead() ) {
        const tripoint_bub_ms dest = random_entry_removed( here.world(),  valid_stumbles );

        // Stop zombies and other non-breathing monsters wandering INTO water
        // (Unless they can swim/are aquatic)
        // But let them wander OUT of water if they are there.
        const bool avoiding_stepping_into_water = avoid_water &&
                here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest ) &&
                !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos_bub() );


        // If the stumble is voluntary (just moving around), don't step into water or known danger tiles
        // If monster is made to stumble, they might walk into them even if they wouldn't normally
        const bool safe_for_voluntary_step = !is_voluntary || ( !avoiding_stepping_into_water &&
                                             know_danger_at( &here, dest ) );


        if( can_move_to( dest ) &&
            safe_for_voluntary_step &&
            ( creatures.creature_at( dest, is_hallucination() ) == nullptr ) ) {
            if( move_to( dest, true, false ) ) {
                break;
            }
        }
    }
}

void monster::knock_back_to( const tripoint_bub_ms &to )
{
    map &here = target_map( *this );

    if( to == pos_bub( here ) ) {
        return; // No effect
    }

    if( hallucination_die( &here, nullptr ) ) {
        return;
    }

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr && rt->creatures() != nullptr );
    const viewer &player_view = *rt->player_view();
    bool u_see = player_view.sees( here, to );

    creature_tracker &creatures = *rt->creatures();
    // First, see if we hit another monster
    if( monster *const z = creatures.creature_at<monster>( to ) ) {
        apply_damage( z, bodypart_id( "torso" ), static_cast<float>( z->type->size ) );
        add_effect( effect_stunned, 1_turns );
        if( type->size > 1 + z->type->size ) {
            z->knock_back_from( pos_bub() ); // Chain reaction!
            z->apply_damage( this, bodypart_id( "torso" ), static_cast<float>( type->size ) );
            z->add_effect( effect_stunned, 1_turns );
        } else if( type->size > z->type->size ) {
            z->apply_damage( this, bodypart_id( "torso" ), static_cast<float>( type->size ) );
            z->add_effect( effect_stunned, 1_turns );
        }
        z->check_dead_state( &here );

        if( u_see ) {
            ccb::sim::messages::push( here.world(),  _( "The %1$s bounces off a %2$s!" ), name(), z->name() );
        }

        return;
    }

    if( npc *const p = creatures.creature_at<npc>( to ) ) {
        apply_damage( p, bodypart_id( "torso" ), 3 );
        add_effect( effect_stunned, 1_turns );
        p->deal_damage( this, bodypart_id( "torso" ),
                        damage_instance( damage_bash, static_cast<float>( type->size ) ) );
        if( u_see ) {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                      _( "The %1$s bounces off %2$s!" ), name(), p->get_name() );
        }

        p->check_dead_state( &here );
        return;
    }

    // If we're still in the function at this point, we're actually moving a tile!
    // die_if_drowning will kill the monster if necessary, but if the deep water
    // tile is on a vehicle, we should check for swimmers out of water
    if( !ccb::domains::creatures::die_if_drowning( *this,  to ) && has_flag( mon_flag_AQUATIC ) ) {
        die( &here, nullptr );
        if( u_see ) {
            ccb::sim::messages::push( world(),  _( "The %s flops around and dies!" ), name() );
        }
    }

    // It's some kind of wall.
    if( here.impassable( to ) ) {
        const int dam = static_cast<int>( type->size );
        apply_damage( nullptr, bodypart_id( "torso" ), dam );
        add_effect( effect_stunned, 2_turns );
        if( u_see ) {
            ccb::sim::messages::push( world(),  _( "The %1$s bounces off a %2$s and takes %3$d damage." ),
                                      name(),
                                      ccb::domains::maps::obstacle_name( here,  to ), dam );
        }

    } else { // It's no wall
        setpos( here, to );
    }
    check_dead_state( &here );
}
