#include "domains/creatures/monster_movement_plan.h"

#include <algorithm>

#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/effect.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/creatures/monster_ops.h"

static const efftype_id effect_pacified( "pacified" );

namespace
{
std::optional<tripoint_abs_ms> current_goal( const monster &source )
{
    return source.has_dest() ? std::optional<tripoint_abs_ms>( source.get_dest() ) : std::nullopt;
}
} // namespace

float monster_stagger_adjustment( const tripoint_bub_ms &source, const tripoint_bub_ms &goal,
                                  const tripoint_bub_ms &step, bool use_trig_distance )
{
    const float initial = use_trig_distance ? trig_dist( source, goal ) : square_dist( source.raw(),
                          goal.raw() );
    const float next = use_trig_distance ? trig_dist( step, goal ) : square_dist( step.raw(),
                       goal.raw() );
    return std::max( 0.01f, initial - next );
}

monster_movement_plan::monster_movement_plan( monster &source, map &here,
        monster_movement_proposal proposal ) :
    source_( source.get_safe_reference() ), map_( here.get_context_reference() ),
    proposal_( proposal ), source_position_( source.pos_abs() ), origin_( here.get_abs_sub() ),
    previous_goal_( current_goal( source ) ), terrain_( here.ter( here.get_bub( proposal.step ) ) ),
    furniture_( here.furn( here.get_bub( proposal.step ) ) ), source_type_( source.type ),
    turn_( calendar::now( here.world() ) ), moves_( source.get_moves() ), anger_( source.anger ),
    morale_( source.morale ), friendly_( source.friendly ), hp_( source.get_hp() ),
    hallucination_( source.is_hallucination() ),
    effect_pacified_( source.has_effect( effect_pacified ) )
{
    ccb::sim::WorldRuntime *const wr = here.world();
    Creature *occupant = ( wr != nullptr && wr->creatures() != nullptr ) ?
                         wr->creatures()->creature_at( proposal.step, hallucination_ ) : nullptr;
    if( occupant ) {
        had_occupant_ = true;
        occupant_ = occupant->get_safe_reference();
    }
    if( const optional_vpart_position vp = here.veh_at( here.get_bub( proposal.step ) ) ) {
        had_vehicle_ = true;
        vehicle_ = vp->vehicle().get_safe_reference();
        vehicle_position_ = vp->vehicle().pos_abs();
        vehicle_part_ = vp->part_index();
    }
}

namespace
{

bool try_monster_open_subtile_door( monster &source, map &here, const tripoint_bub_ms &step,
                                    const optional_vpart_position &vp )
{
    if( step.z() != source.posz() ) {
        return false;
    }
    const tripoint_bub_ms src_pos = source.pos_bub( here );
    const optional_vpart_position vp_src = here.veh_at( src_pos );
    if( !( ( vp_src && vp_src->vehicle().is_subtile() ) ||
           ( vp && vp->vehicle().is_subtile() ) ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary( here, src_pos, step ) ) ) {
        return false;
    }
    ccb::domains::vehicles::subtile::step_actor_ctx ctx;
    ctx.ch = nullptr;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = true;
    const ccb::domains::vehicles::subtile::subtile_step_plan plan =
        ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, src_pos, step, ctx );
    if( plan.verdict != ccb::domains::vehicles::subtile::step_verdict::blocked_door ||
        plan.target_vehicle == nullptr || plan.blocker_part_idx < 0 ) {
        return false;
    }
    vehicle *const bveh =
        vehicle::find_vehicle_by_uid( here, plan.target_vehicle->uid().get_value() );
    if( bveh == nullptr || plan.blocker_part_idx >= bveh->part_count() ) {
        return false;
    }
    const vehicle_part &dvp = bveh->part( plan.blocker_part_idx );
    const bool outside = !vp_src || &vp_src->vehicle() != bveh;
    if( dvp.locked || ( outside && dvp.info().has_flag( "OPENCLOSE_INSIDE" ) ) ) {
        return false;
    }
    if( outside ) {
        ccb::domains::vehicles::interaction::open_all_at( *bveh, here, plan.blocker_part_idx );
    } else {
        ccb::domains::vehicles::interaction::open( *bveh, here, plan.blocker_part_idx );
    }
    source.mod_moves( -source.get_speed() );
    return true;
}

} // namespace

monster_movement_result monster_movement_plan::commit( const monster_movement_proposal &proposal,
        map &here )
{
    if( consumed_ ) {
        return monster_movement_result::stale;
    }
    consumed_ = true;
    ccb::sim::WorldRuntime *const wr = here.world();
    if( map_.get() != &here || wr == nullptr || wr->active_map_context() == nullptr ||
        &here != &wr->current_map() ||
        origin_ != here.get_abs_sub() ||
        turn_ != calendar::now( wr ) || proposal.step != proposal_.step ||
        proposal.goal != proposal_.goal ||
        proposal.pacified != proposal_.pacified || proposal.can_open_doors != proposal_.can_open_doors ) {
        return monster_movement_result::stale;
    }
    Creature *observed = source_.get();
    monster *source = observed ? observed->as_monster() : nullptr;
    if( wr->creatures() == nullptr ) {
        return monster_movement_result::stale;
    }
    creature_tracker &tracker = *wr->creatures();
    // Pin only on the owner. A Lua hook may remove an actor during an action;
    // removed actors cannot continue the fall-through sequence.
    // find pins the live registered actor at the captured position. No owner
    // mutation occurs before the identity/position checks below, so a second
    // is_present lookup would validate the same registration again.
    const auto pin = tracker.find( source_position_ );
    if( !source || pin.get() != source || source->is_dead() ||
        source->pos_abs() != source_position_ || current_goal( *source ) != previous_goal_ ||
        source->type != source_type_ || source->get_moves() != moves_ || source->anger != anger_ ||
        source->morale != morale_ || source->friendly != friendly_ || source->get_hp() != hp_ ||
        source->is_hallucination() != hallucination_ ||
        source->has_effect( effect_pacified ) != effect_pacified_ ) {
        return monster_movement_result::stale;
    }
    const tripoint_bub_ms step = here.get_bub( proposal.step );
    Creature *occupant = tracker.creature_at( proposal.step, hallucination_ );
    if( ( had_occupant_ && ( !occupant_.get() || occupant_.get() != occupant ) ) ||
        ( !had_occupant_ && occupant ) || here.ter( step ) != terrain_ ||
        here.furn( step ) != furniture_ ) {
        return monster_movement_result::stale;
    }
    const optional_vpart_position vp = here.veh_at( step );
    if( had_vehicle_ ) {
        vehicle *observed_vehicle = vehicle_.get();
        if( !observed_vehicle || !vp || &vp->vehicle() != observed_vehicle ||
            vp->part_index() != vehicle_part_ || observed_vehicle->pos_abs() != vehicle_position_ ) {
            return monster_movement_result::stale;
        }
    } else if( vp ) {
        return monster_movement_result::stale;
    }
    const auto still_active = [&]() {
        return map_.get() == &here && origin_ == here.get_abs_sub() &&
               !source->is_dead() && tracker.is_present( source );
    };
    // Keep the old lazy order, including inside/outside and stagger queries.
    // Successful actions stop immediately; failed actions may have effects.
    if( !proposal.pacified ) {
        const bool melee_blocked =
            step.z() == source->posz() &&
            ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, source->pos_bub( here ), step, occupant, source );
        if( !melee_blocked && source->attack_at( step ) ) {
            return monster_movement_result::acted;
        }
        if( !still_active() ) {
            return monster_movement_result::cancelled;
        }
        if( proposal.can_open_doors && try_monster_open_subtile_door( *source, here, step, vp ) ) {
            return monster_movement_result::acted;
        }
        if( proposal.can_open_doors &&
            here.open_door( *source, step, !here.is_outside( source->pos_bub() ) ) ) {
            return monster_movement_result::acted;
        }
        if( !still_active() ) {
            return monster_movement_result::cancelled;
        }
        if( ccb::domains::creatures::bash_at( *source,  step ) ) {
            return monster_movement_result::acted;
        }
        if( !still_active() ) {
            return monster_movement_result::cancelled;
        }
        if( ccb::domains::creatures::push_to( *source,  step, 0, 0 ) ) {
            return monster_movement_result::acted;
        }
        if( !still_active() ) {
            return monster_movement_result::cancelled;
        }
    }
    const float adjustment = monster_stagger_adjustment( source->pos_bub(), proposal.goal, step,
                             trigdist );
    if( source->move_to( step, false, false, adjustment ) ) {
        return monster_movement_result::acted;
    }
    return still_active() ? monster_movement_result::blocked : monster_movement_result::cancelled;
}
