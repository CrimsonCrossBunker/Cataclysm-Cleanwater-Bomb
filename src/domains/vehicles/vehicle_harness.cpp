#include "domains/vehicles/vehicle_harness.h"

#include <string>
#include <utility>

#include "domains/game/action.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_range.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

namespace
{
vehicle_part *find_harness( vehicle &target, const tripoint_abs_ms &position, int64_t identity )
{
    for( const vpart_reference &part : target.get_avail_parts( "ANIMAL_CTRL" ) ) {
        if( target.abs_part_pos( part.part() ) == position &&
            ( identity == 0 || part.part().get_base().uid().get_value() == identity ) ) {
            return &part.part();
        }
    }
    return nullptr;
}
} // namespace

void vehicle_harness_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "part", part );
    out.member( "animal", animal );
    out.member( "animal_position", animal_position );
    out.end_object();
}

void vehicle_harness_selection::deserialize( const JsonObject &data )
{
    data.read( "part", part, true );
    data.read( "animal", animal, true );
    data.read( "animal_position", animal_position, true );
}

bool valid_vehicle_harness( Character &who, map &here, vehicle &target,
                            const tripoint_abs_ms &position, const vehicle_harness_selection &choice )
{
    ccb::sim::WorldRuntime *wr = who.world() != nullptr ? who.world() : here.world();
    if( who.is_dead_state() || who.has_effect( efftype_id( "incorporeal" ) ) ||
        choice.part <= 0 || choice.animal <= 0 ||
        !here.inbounds( position ) || !here.inbounds( choice.animal_position ) ||
        who.pos_abs().z() != position.z() || who.pos_abs().z() != choice.animal_position.z() ||
        rl_dist( who.pos_abs(), position ) > 1 ||
        rl_dist( who.pos_abs(), choice.animal_position ) > 1 ||
        wr == nullptr || wr->creatures() == nullptr ||
        !ccb::domains::game::is_empty( *wr, &here, position ) ) {
        return false;
    }
    const vehicle_part *part = find_harness( target, position, choice.part );
    const auto animal = wr->creatures()->find_by_uid( choice.animal );
    return part && animal && !animal->is_dead_state() &&
           animal->pos_abs() == choice.animal_position && animal->friendly != 0 &&
           !animal->has_effect( efftype_id( "harnessed" ) ) &&
           ( animal->has_flag( mon_flag_PET_MOUNTABLE ) || animal->has_flag( mon_flag_PET_HARNESSABLE ) ) &&
           ( part->info().has_flag( "HARNESS_any" ) ||
             part->info().has_flag( "HARNESS_" + animal->type->bodytype ) );
}

bool execute_vehicle_harness( Character &who, map &here, vehicle &target,
                              const tripoint_abs_ms &position, const vehicle_harness_selection &choice )
{
    if( !valid_vehicle_harness( who, here, target, position, choice ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *wr = who.world() != nullptr ? who.world() : here.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto animal = wr->creatures()->find_by_uid( choice.animal );
    const int64_t vehicle_id = target.uid().get_value();
    const std::string vehicle_name = target.disp_name();
    const std::string animal_name = animal->get_name();
    animal->add_effect( efftype_id( "harnessed" ), 1_turns, true );
    vehicle *live = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !lifetime || animal->is_dead_state() ||
        wr->creatures()->find_by_uid( choice.animal ) != animal ||
        !live || !find_harness( *live, position, choice.part ) ||
        animal->pos_abs() != choice.animal_position ||
        !ccb::domains::game::is_empty( *wr, &here, position ) ) {
        animal->remove_effect( efftype_id( "harnessed" ) );
        return false;
    }
    animal->setpos( position );
    if( lifetime ) {
        who.add_msg_if_player( m_info, _( "You harness your %1$s to %2$s." ),
                               animal_name, vehicle_name );
    }
    if( animal->has_effect( efftype_id( "tied" ) ) ) {
        auto rope = std::move( animal->tied_item );
        animal->remove_effect( efftype_id( "tied" ) );
        if( lifetime ) {
            who.add_msg_if_player( m_info, _( "You untie your %s." ), animal_name );
            if( rope ) {
                who.i_add( *rope );
            }
        } else if( rope ) {
            here.add_item_or_charges( here.get_bub( position ), std::move( *rope ) );
        }
    }
    return true;
}

std::optional<vehicle_control_selection> query_vehicle_harness( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position, int64_t part )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    const int64_t vehicle_id = target.uid().get_value();
    auto command = query_vehicle_control( who, here, target, position, "harness" );
    vehicle *live = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !lifetime || !live ) {
        return std::nullopt;
    }
    vehicle_part *harness = find_harness( *live, position, part );
    ccb::sim::WorldRuntime *wr = who.world() != nullptr ? who.world() : here.world();
    if( !command || !harness || wr == nullptr || wr->creatures() == nullptr ) {
        return std::nullopt;
    }
    if( !ccb::domains::game::is_empty( *wr, &here, position ) ) {
        who.add_msg_if_player( m_info, _( "The harness is blocked." ) );
        return std::nullopt;
    }
    const int64_t identity = harness->get_base().uid().get_value();
    const tripoint_bub_ms origin = who.pos_bub();
    const std::optional<ccb::protocol::world_coord> selected =
        ccb::sim::prompts::choose_adjacent_tile_from(
            { origin.x(), origin.y(), origin.z() }, _( "Where is the creature to harness?" ) );
    live = vehicle::find_vehicle_by_uid( here, vehicle_id );
    if( !selected || !lifetime || !live ) {
        return std::nullopt;
    }
    const auto animal = wr->creatures()->find(
                            here.get_abs( tripoint_bub_ms( selected->x, selected->y, selected->z ) ) );
    if( !animal ) {
        who.add_msg_if_player( m_info, _( "No creature there." ) );
        return std::nullopt;
    }
    vehicle_harness_selection choice{ identity, animal->uid().get_value(), animal->pos_abs() };
    if( !valid_vehicle_harness( who, here, *live, position, choice ) ) {
        who.add_msg_if_player( m_info, _( "This creature cannot be harnessed here." ) );
        return std::nullopt;
    }
    command->harness = choice;
    return command;
}
