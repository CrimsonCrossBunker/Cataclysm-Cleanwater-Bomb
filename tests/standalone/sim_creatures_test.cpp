#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/zeus_commands.h"
#include "sim/actors/actor_capabilities.h"
#include "sim/creatures/ai_orders.h"
#include "sim/creatures/dialogue_ops.h"
#include "sim/vehicles/vehicle_ops.h"
#include "sim/vehicles/vehicle_topology.h"
#include "sim/world/world_mutation_log.h"

namespace
{

class mock_dialogue_world final : public ccb::sim::creatures::dialogue_world_iface
{
    public:
        void set_next_view( std::optional<ccb::protocol::dialogue_view_model> view ) {
            next_view_ = std::move( view );
        }

        void set_error( std::string error ) {
            error_ = std::move( error );
        }

        std::optional<ccb::protocol::dialogue_view_model> advance_dialogue(
            const ccb::protocol::actor_handle actor,
            const std::uint64_t session_id,
            const int response_index,
            std::string &out_error ) override {
            last_actor_ = actor;
            last_session_id_ = session_id;
            last_response_index_ = response_index;
            ++calls_;
            if( !error_.empty() ) {
                out_error = error_;
                return std::nullopt;
            }
            return next_view_;
        }

        ccb::protocol::actor_handle last_actor() const noexcept {
            return last_actor_;
        }

        std::uint64_t last_session_id() const noexcept {
            return last_session_id_;
        }

        int last_response_index() const noexcept {
            return last_response_index_;
        }

        int calls() const noexcept {
            return calls_;
        }

    private:
        std::optional<ccb::protocol::dialogue_view_model> next_view_;
        std::string error_;
        ccb::protocol::actor_handle last_actor_;
        std::uint64_t last_session_id_ = 0;
        int last_response_index_ = -1;
        int calls_ = 0;
};

void test_ai_order_registry()
{
    using ccb::protocol::ai_order_kind;
    using ccb::protocol::entity_kind;
    using ccb::protocol::entity_ref;
    using ccb::protocol::world_coord;
    using ccb::sim::creatures::ai_order_entry;
    using ccb::sim::creatures::ai_order_registry;

    ai_order_registry registry;
    assert( registry.size() == std::size_t{ 0 } );
    assert( registry.list_orders().empty() );

    const entity_ref invalid_entity{};
    assert( !invalid_entity.is_valid() );
    assert( invalid_entity.kind() == entity_kind::none );
    assert( invalid_entity.raw_id() == 0 );
    assert( !entity_ref::from_character( 0 ).is_valid() );
    assert( !entity_ref::from_character( -5 ).is_valid() );
    assert( !entity_ref::from_monster( 0 ).is_valid() );
    assert( !entity_ref::from_item( 0 ).is_valid() );

    registry.set_order( ai_order_entry{
        invalid_entity, ai_order_kind::patrol, world_coord{ 1, 2, 0 }, 4, "bandits"
    } );
    assert( registry.size() == std::size_t{ 0 } );
    assert( !registry.get_order( invalid_entity ).has_value() );
    assert( !registry.clear_order( invalid_entity ) );

    const entity_ref char_2 = entity_ref::from_character( 20 );
    const entity_ref mon_10 = entity_ref::from_monster( 10 );
    const entity_ref mon_30 = entity_ref::from_monster( 30 );
    const entity_ref item_77 = entity_ref::from_item( 77 );
    assert( char_2.is_valid() && char_2.as_character_id() == 20 );
    assert( !char_2.as_monster_uid().has_value() );
    assert( mon_10.is_valid() && mon_10.as_monster_uid() == 10 );
    assert( !mon_10.as_character_id().has_value() );
    assert( item_77.is_valid() && item_77.as_item_uid() == 77 );
    assert( mon_10 != mon_30 );
    assert( mon_10 == entity_ref::from_monster( 10 ) );

    registry.set_order( ai_order_entry{
        char_2, ai_order_kind::guard_area, world_coord{ 5, 6, 0 }, 8, "your_followers"
    } );
    registry.set_order( ai_order_entry{
        mon_30, ai_order_kind::attack_target, world_coord{ 9, 9, 0 }, 3, "zombie"
    } );
    registry.set_order( ai_order_entry{
        mon_10, ai_order_kind::move_to, world_coord{ 1, 1, 0 }, 2, "zombie"
    } );
    assert( registry.size() == std::size_t{ 3 } );

    // Deterministic ordering by (kind, raw_id):
    // character(1) < monster(2), then id 10 < id 30.
    const std::vector<ai_order_entry> ordered = registry.list_orders();
    assert( ordered.size() == std::size_t{ 3 } );
    assert( ordered[0].entity == char_2 );
    assert( ordered[1].entity == mon_10 );
    assert( ordered[2].entity == mon_30 );

    // Overwrite existing entry.
    registry.set_order( ai_order_entry{
        mon_10, ai_order_kind::patrol, world_coord{ 7, 8, 1 }, 10, "free_merchants"
    } );
    assert( registry.size() == std::size_t{ 3 } );
    const std::optional<ai_order_entry> updated = registry.get_order( mon_10 );
    assert( updated.has_value() );
    assert( updated->order == ai_order_kind::patrol );
    assert( updated->destination == ( world_coord{ 7, 8, 1 } ) );
    assert( updated->radius == 10 );
    assert( updated->faction_id == "free_merchants" );

    assert( registry.clear_order( mon_10 ) );
    assert( !registry.clear_order( mon_10 ) );
    assert( registry.size() == std::size_t{ 2 } );
    assert( !registry.get_order( mon_10 ).has_value() );
}

void test_dialogue_ops()
{
    using ccb::core::status_code;
    using ccb::protocol::actor_handle;
    using ccb::protocol::command_authority;
    using ccb::protocol::dialogue_response_view;
    using ccb::protocol::dialogue_select_cmd;
    using ccb::protocol::dialogue_view_model;
    using ccb::protocol::move_rel_cmd;
    using ccb::protocol::play_command_envelope;
    using ccb::sim::creatures::dialogue_op_result;
    using ccb::sim::creatures::execute_dialogue_command;

    mock_dialogue_world world;
    const actor_handle valid_actor{ 42 };

    const dialogue_op_result bad_actor = execute_dialogue_command(
            play_command_envelope{ 1, actor_handle{}, command_authority::player, dialogue_select_cmd{ 7, 0 } },
            world );
    assert( !bad_actor.status.ok() );
    assert( bad_actor.status.code == status_code::invalid_argument );
    assert( !bad_actor.view.has_value() );
    assert( world.calls() == 0 );

    const dialogue_op_result wrong_payload = execute_dialogue_command(
            play_command_envelope{ 2, valid_actor, command_authority::player, move_rel_cmd{ 1, 0, 0 } },
            world );
    assert( !wrong_payload.status.ok() );
    assert( wrong_payload.status.code == status_code::unsupported );
    assert( world.calls() == 0 );

    const dialogue_op_result zero_session = execute_dialogue_command(
            play_command_envelope{ 3, valid_actor, command_authority::player, dialogue_select_cmd{ 0, 0 } },
            world );
    assert( !zero_session.status.ok() );
    assert( zero_session.status.code == status_code::invalid_argument );
    assert( world.calls() == 0 );

    const dialogue_op_result neg_response = execute_dialogue_command(
            play_command_envelope{ 4, valid_actor, command_authority::player, dialogue_select_cmd{ 7, -1 } },
            world );
    assert( !neg_response.status.ok() );
    assert( neg_response.status.code == status_code::invalid_argument );
    assert( world.calls() == 0 );

    world.set_next_view( dialogue_view_model{
        7,
        "Refugee Guard",
        "Keep moving.",
        { dialogue_response_view{ 0, "Understood.", true } }
    } );
    const dialogue_op_result next_res = execute_dialogue_command(
                                            play_command_envelope{ 5, valid_actor, command_authority::player, dialogue_select_cmd{ 7, 1 } },
                                            world );
    assert( next_res.status.ok() );
    assert( next_res.view.has_value() );
    assert( next_res.view->speaker_name == "Refugee Guard" );
    assert( world.calls() == 1 );
    assert( world.last_actor() == valid_actor );
    assert( world.last_session_id() == 7 );
    assert( world.last_response_index() == 1 );

    // Cleanly ended dialogue returns success with empty view.
    world.set_next_view( std::nullopt );
    const dialogue_op_result end_res = execute_dialogue_command(
                                           play_command_envelope{ 6, valid_actor, command_authority::player, dialogue_select_cmd{ 7, 0 } },
                                           world );
    assert( end_res.status.ok() );
    assert( !end_res.view.has_value() );
    assert( world.calls() == 2 );

    world.set_error( "Dialogue session expired" );
    const dialogue_op_result err_res = execute_dialogue_command(
                                           play_command_envelope{ 7, valid_actor, command_authority::player, dialogue_select_cmd{ 7, 0 } },
                                           world );
    assert( !err_res.status.ok() );
    assert( err_res.status.code == status_code::precondition_failed );
    assert( err_res.status.message == "Dialogue session expired" );
    assert( !err_res.view.has_value() );
}

void test_vehicle_ops()
{
    using ccb::core::status_code;
    using ccb::sim::vehicles::validate_vehicle_command;
    using ccb::sim::vehicles::vehicle_command_spec;

    assert( !validate_vehicle_command( vehicle_command_spec{} ).ok() );
    assert( validate_vehicle_command( vehicle_command_spec{} ).code ==
            status_code::invalid_argument );

    const vehicle_command_spec valid_drive{ "Armored Van", 2500, -15, true };
    assert( validate_vehicle_command( valid_drive ).ok() );

    const vehicle_command_spec valid_stop{ "Bicycle", 0, 0, false };
    assert( validate_vehicle_command( valid_stop ).ok() );

    const vehicle_command_spec bad_vel_high{ "Jet Cart", 50001, 0, false };
    assert( validate_vehicle_command( bad_vel_high ).code == status_code::invalid_argument );

    const vehicle_command_spec bad_vel_low{ "Jet Cart", -20001, 0, false };
    assert( validate_vehicle_command( bad_vel_low ).code == status_code::invalid_argument );

    const vehicle_command_spec bad_turn_high{ "Buggy", 500, 181, false };
    assert( validate_vehicle_command( bad_turn_high ).code == status_code::invalid_argument );

    const vehicle_command_spec bad_turn_low{ "Buggy", 500, -181, false };
    assert( validate_vehicle_command( bad_turn_low ).code == status_code::invalid_argument );
}

void test_vehicle_topology_and_mutation_helpers()
{
    using ccb::protocol::entity_kind;
    using ccb::protocol::entity_ref;
    using ccb::protocol::world_coord;
    using ccb::sim::DomainEventKind;
    using ccb::sim::WorldMutationLog;
    using ccb::sim::vehicles::collect_dirty_vehicle_uids;
    using ccb::sim::vehicles::MountBounds2;
    using ccb::sim::vehicles::MountCoord3;
    using ccb::sim::vehicles::PartNode;
    using ccb::sim::vehicles::record_vehicle_changed;
    using ccb::sim::vehicles::record_vehicle_moved;
    using ccb::sim::vehicles::record_vehicle_removed;
    using ccb::sim::vehicles::VehicleTopologyGraph;

    // 1. entity_ref::from_vehicle / as_vehicle_uid
    assert( !entity_ref::from_vehicle( 0 ).is_valid() );
    assert( !entity_ref::from_vehicle(
                static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) + 1 ).is_valid() );
    const entity_ref veh_ref = entity_ref::from_vehicle( 9001 );
    assert( veh_ref.is_valid() );
    assert( veh_ref.kind() == entity_kind::vehicle );
    assert( veh_ref.as_vehicle_uid() == std::optional<std::uint64_t>( 9001 ) );
    assert( !entity_ref::from_item( 9001 ).as_vehicle_uid().has_value() );

    // 2. 3-tile line (-1,0,0) -- (0,0,0) -- (1,0,0) with non-structural turret on (1,0,0)
    VehicleTopologyGraph line;
    line.rebuild( {
        PartNode{ 0, { -1, 0, 0 }, true, false, false, false, false },
        PartNode{ 1, { 0, 0, 0 }, true, false, false, false, false },
        PartNode{ 2, { 1, 0, 0 }, true, false, false, false, false },
        PartNode{ 3, { 1, 0, 0 }, false, false, false, false, false },
        PartNode{ 4, { 9, 9, 0 }, true, true, false, false, false },
        PartNode{ 5, { 1, 1, 0 }, false, false, false, false, true }
    } );
    assert( !line.is_connected_without( { -1, 0, 0 }, { 1, 0, 0 }, { 0, 0, 0 } ) );
    assert( line.is_connected_without( { 0, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 } ) );
    assert( line.parts_at( { 1, 0, 0 } ) == ( std::vector<int> { 2, 3 } ) );
    const MountBounds2 line_bounds = line.mount_bounds();
    assert( line_bounds.valid );
    assert( line_bounds.min_x == -1 && line_bounds.max_x == 1 );
    assert( line_bounds.min_y == 0 && line_bounds.max_y == 0 );

    const auto line_splits = line.find_split_components( { 1 } );
    assert( line_splits.size() == 1 );
    assert( line_splits[0] == ( std::vector<int> { 2, 3 } ) );

    // 3. 2x2 structural ring + multi-deck bridge + protrusion/carried blocking
    VehicleTopologyGraph complex_graph;
    complex_graph.add_node( PartNode{ 0, { 0, 0, 0 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 1, { 1, 0, 0 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 2, { 0, 1, 0 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 3, { 1, 1, 0 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 4, { 0, 0, 1 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 5, { 0, 1, 1 }, true, false, false, false, false } );
    // Protrusion & carried tiles should not bridge structure.
    complex_graph.add_node( PartNode{ 6, { 2, 0, 0 }, true, false, false, true, false } );
    complex_graph.add_node( PartNode{ 7, { 3, 0, 0 }, true, false, false, false, false } );
    complex_graph.add_node( PartNode{ 8, { 0, 2, 0 }, true, false, true, false, false } );
    complex_graph.add_node( PartNode{ 9, { 0, 3, 0 }, true, false, false, false, false } );

    assert( complex_graph.is_connected_without( { 0, 0, 0 }, { 1, 1, 0 }, { 1, 0, 0 } ) );
    assert( complex_graph.is_connected_without( { 0, 0, 0 }, { 0, 1, 1 }, { 0, 1, 0 } ) );
    assert( !complex_graph.is_connected_without( { 1, 0, 0 }, { 3, 0, 0 }, { 99, 99, 0 } ) );
    assert( !complex_graph.is_connected_without( { 0, 1, 0 }, { 0, 3, 0 }, { 99, 99, 0 } ) );

    VehicleTopologyGraph ring;
    ring.rebuild( {
        PartNode{ 0, { 0, 0, 0 }, true, false, false, false, false },
        PartNode{ 1, { 1, 0, 0 }, true, false, false, false, false },
        PartNode{ 2, { 0, 1, 0 }, true, false, false, false, false },
        PartNode{ 3, { 1, 1, 0 }, true, false, false, false, false }
    } );
    assert( ring.find_split_components( { 0 } ).empty() );

    // 4. WorldMutationLog helpers
    WorldMutationLog log;
    record_vehicle_moved( log, 0, world_coord{ 1, 2, 0 }, world_coord{ 2, 2, 0 }, 5 );
    assert( log.empty() );
    record_vehicle_moved( log, 42, world_coord{ 10, 20, 0 }, world_coord{ 11, 20, 0 }, 7 );
    record_vehicle_changed( log, 42, world_coord{ 11, 20, 0 }, "vehicle_turn", 7 );
    record_vehicle_removed( log, 77, world_coord{ 5, 5, 0 }, 8 );

    assert( log.dirty_tiles().size() == 3 );
    assert( log.events().size() == 3 );
    assert( log.events()[0].kind == DomainEventKind::entity_moved );
    assert( log.events()[1].kind == DomainEventKind::entity_changed );
    assert( log.events()[1].tag == "vehicle_turn" );
    assert( log.events()[2].kind == DomainEventKind::entity_removed );
    const std::vector<std::uint64_t> dirty_uids = collect_dirty_vehicle_uids( log );
    assert( dirty_uids == ( std::vector<std::uint64_t> { 42, 77 } ) );
}

void test_actor_capabilities()
{
    using ccb::sim::ActorArchetype;
    using ccb::sim::ActorCapabilities;

    const ActorCapabilities human = ActorCapabilities::for_humanoid_character();
    assert( human.archetype == ActorArchetype::character );
    assert( human.is_character_archetype() );
    assert( !human.is_monster_archetype() );
    assert( human.controllable_by_player );
    assert( !human.is_ai_controlled() );
    assert( human.requires_prompts );
    assert( human.opens_doors && human.uses_items && human.wears_equipment );

    const ActorCapabilities remote = ActorCapabilities::for_remote_player();
    assert( remote.archetype == ActorArchetype::character );
    assert( remote.is_character_archetype() );
    assert( !remote.is_monster_archetype() );
    assert( remote.controllable_by_player );
    assert( !remote.is_ai_controlled() );
    assert( !remote.requires_prompts );
    assert( remote != human );

    const ActorCapabilities npc_caps = ActorCapabilities::for_autonomous_npc();
    assert( npc_caps.archetype == ActorArchetype::character );
    assert( npc_caps.is_character_archetype() );
    assert( !npc_caps.is_monster_archetype() );
    assert( !npc_caps.controllable_by_player );
    assert( npc_caps.is_ai_controlled() );
    assert( !npc_caps.requires_prompts );
    assert( npc_caps.opens_doors && npc_caps.uses_items );
    assert( npc_caps != remote );

    const ActorCapabilities mon = ActorCapabilities::for_monster( true, false, true, true, false );
    assert( mon.archetype == ActorArchetype::monster );
    assert( !mon.is_character_archetype() );
    assert( mon.is_monster_archetype() );
    assert( mon.is_ai_controlled() );
    assert( !mon.requires_prompts );
    assert( mon.opens_doors && !mon.climbs_stairs && mon.swims && mon.can_bash && !mon.flies );

    const ActorCapabilities obs = ActorCapabilities::for_observer();
    assert( obs.archetype == ActorArchetype::observer );
    assert( !obs.is_character_archetype() );
    assert( !obs.is_monster_archetype() );
    assert( !obs.is_ai_controlled() );
    assert( !obs.requires_prompts );
}

} // namespace

int main()
{
    test_ai_order_registry();
    test_dialogue_ops();
    test_vehicle_ops();
    test_vehicle_topology_and_mutation_helpers();
    test_actor_capabilities();
    return 0;
}
