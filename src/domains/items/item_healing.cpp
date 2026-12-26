#include "domains/items/item_healing.h"

#include <algorithm>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/map/map_query_ops.h"
#include "sim/world/world_session_hooks.h"
#include "domains/npc/npc.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translations.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}
} // namespace

const iuse_actor *healing_action( const item_location &source )
{
    if( !source ) {
        return nullptr;
    }
    const use_function *use = source->type->get_use( "heal" );
    const iuse_actor *actor = use ? use->get_actor_ptr() : nullptr;
    return actor != nullptr && actor->is_healing_actor() ? actor : nullptr;
}

Character *find_healing_patient( Character &healer, character_id id )
{
    if( id == healer.getID() ) {
        return &healer;
    }
    ccb::sim::WorldRuntime *const wr = healer.world();
    if( wr == nullptr ) {
        return nullptr;
    }
    if( wr->primary_avatar() != nullptr ) {
        Character &player_character = wr->u();
        if( id == player_character.getID() ) {
            return &player_character;
        }
    }
    // Loaded actors only: treatment must never reach an unloaded NPC by ID.
    return wr->creatures() != nullptr ? wr->creatures()->critter_by_id<npc>( id ) : nullptr;
}

bool healing_allowed( Character &healer, Character &patient, const item_location &source,
                      const bodypart_id &part, bool allow_theft )
{
    map &here = target_map( healer );
    if( healer.is_dead_state() || patient.is_dead_state() || !source ||
        !healing_action( source ) || source->is_filthy() || source->is_broken() ||
        source->count() <= 0 || !ccb::domains::items::ammo_sufficient( *( source ),  &healer, "heal" ) ||
        healer.cant_do_underwater( false ) || ccb::domains::character::cant_do_mounted( healer,  false ) ||
        !ccb::domains::character::can_use_heal_item( patient,  *source ) || !part.is_valid() ||
        !patient.has_part( part ) ||
        ( !source->is_owned_by( healer, true ) && !allow_theft ) ||
        ( source->is_container() && !ccb::domains::items::is_container_empty( *( source ) ) ) ) {
        return false;
    }
    const auto parts = patient.get_all_body_parts( get_body_part_flags::only_main );
    if( std::find( parts.begin(), parts.end(), part ) == parts.end() ||
        healer.pos_abs().z() != patient.pos_abs().z() ||
        square_dist( healer.pos_abs().xy(), patient.pos_abs().xy() ) > 1 ||
        !ccb::domains::maps::inbounds( here, patient.pos_abs() ) ||
        resolve_item_source( healer, here, capture_item_source( healer, source ) ) != source ) {
        return false;
    }
    // Preserve an explicit source; opening an upright container must not spill
    // unrelated contents as a side effect of the remote player's treatment.
    item_location parent = source;
    while( parent.has_parent() ) {
        const item_pocket *pocket = parent.parent_pocket();
        parent = parent.parent_item();
        if( pocket && pocket->will_spill_if_unsealed() && !pocket->empty() &&
            parent.where() != item_location::type::map && !healer.is_wielding( *parent ) ) {
            return false;
        }
    }
    return true;
}

bool start_owned_healing( Character &healer, Character &patient, const item_location &source,
                          const bodypart_id &part, bool allow_theft )
{
    if( healer.mind().activity || healer.get_moves() <= 0 ||
        !healing_allowed( healer, patient, source, part, allow_theft ) ) {
        return false;
    }
    const iuse_actor *use = healing_action( source );
    if( !use->can_treat_bodypart( patient, part ) ) {
        return false;
    }
    firstaid_activity_actor activity( use->healing_action_cost( healer ), source->tname(),
                                      patient.getID() );
    activity.set_owned_target( capture_item_source( healer, source ), source->typeId(), part.id(),
                               allow_theft );
    healer.inventory_state().last_item = source->typeId();
    healer.assign_activity( activity );
    healer.set_moves( 0 );
    if( healer.world() != nullptr && healer.world()->mp_hooks() != nullptr ) {
        return healer.world()->mp_hooks()->owns_inventory_activity( healer );
    }
    return static_cast<bool>( healer.mind().activity ) &&
           healer.mind().activity.execution() == activity_execution::authoritative;
}

void select_client_healing( Character &healer, const item_location &source,
                            Character *patient, bool reprompt )
{
    ccb::sim::WorldRuntime *const wr = healer.world();
    const ccb::sim::session::IMpSessionHooks *const mp_hooks =
        wr != nullptr ? wr->mp_hooks() : nullptr;
    if( wr == nullptr || mp_hooks == nullptr ||
        !mp_hooks->is_client_mode( *wr ) ||
        wr->primary_avatar() == nullptr || &healer != &wr->u() ||
        mp_hooks->is_client_waiting_for_ack( *wr ) ||
        healer.get_moves() <= 0 ) {
        return;
    }
    const iuse_actor *use = healing_action( source );
    if( !use ) {
        return;
    }
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine(
                patient != nullptr ? patient->world() : wr ) );
    if( !patient ) {
        std::vector<safe_reference<Creature>> candidates{ healer.get_safe_reference() };
        std::vector<std::string> labels{ _( "Yourself" ) };
        map &here = target_map( healer );
        for( const tripoint_bub_ms &pos : ccb::domains::maps::points_in_radius( here, healer.pos_bub(),
                1 ) ) {
            Character *other = wr->creatures() != nullptr ?
                               wr->creatures()->creature_at<Character>( pos ) : nullptr;
            if( other && other != &healer && !other->is_dead_state() ) {
                labels.push_back( other->disp_name() );
                candidates.push_back( other->get_safe_reference() );
            }
        }
        if( candidates.size() > 1 ) {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( labels.size() );
            for( size_t i = 0; i < labels.size(); ++i ) {
                options.push_back( { std::to_string( i ), labels[i], true } );
            }
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        wr,
                        ccb::protocol::ChoiceSpec::select_one(
                            "item_healing::treat_whom", _( "Treat whom?" ), std::move( options ) ) );
            if( !ans || ans->cancelled || !ans->selected_index ||
                *ans->selected_index < 0 ||
                static_cast<size_t>( *ans->selected_index ) >= candidates.size() ||
                !candidates[*ans->selected_index] ) {
                return;
            }
            patient = candidates[*ans->selected_index]->as_character();
        } else {
            patient = &healer;
        }
    }
    if( !patient || !source ) {
        return;
    }
    const safe_reference<Creature> patient_lifetime = patient->get_safe_reference();
    item_location selected = source;
    const bodypart_id part = use->choose_healing_part( healer, *patient, *selected, false );
    if( source && patient_lifetime && part.is_valid() &&
        query_consumption_ownership( *source, healer ) ) {
        mp_hooks->client_start_firstaid( *wr, source, *patient, part.id().str(),
                                         !source->is_owned_by( healer, true ), reprompt );
    }
}
