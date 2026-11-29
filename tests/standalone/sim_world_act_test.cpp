#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "sim/activities/activity_policy.h"
#include "sim/control/prompt_queue.h"
#include "sim/crafting/craft_ops.h"
#include "sim/map/submap_grid_view.h"
#include "sim/map/tile_ops.h"

namespace
{

class mock_map_world final : public ccb::sim::map_ops::map_world_iface
{
    public:
        void set_actor( const ccb::protocol::actor_handle actor,
                        const ccb::protocol::world_coord pos ) {
            known_actor_ = actor;
            actor_position_ = pos;
        }

        void set_blocked( const bool blocked ) noexcept {
            blocked_ = blocked;
        }

        void set_interact_allowed( const bool allowed ) noexcept {
            interact_allowed_ = allowed;
        }

        std::optional<ccb::protocol::world_coord> actor_pos(
            const ccb::protocol::actor_handle actor ) const override {
            if( actor == known_actor_ ) {
                return actor_position_;
            }
            return std::nullopt;
        }

        bool move_actor_rel( const ccb::protocol::actor_handle actor,
                             const int dx, const int dy, const int dz,
                             ccb::protocol::world_coord &out_new_pos,
                             std::string &out_error ) override {
            if( actor != known_actor_ ) {
                out_error = "Unknown actor";
                return false;
            }
            if( blocked_ ) {
                out_error = "Tile is impassable";
                return false;
            }
            actor_position_.x += dx;
            actor_position_.y += dy;
            actor_position_.z += dz;
            out_new_pos = actor_position_;
            return true;
        }

        bool interact_tile( const ccb::protocol::actor_handle actor,
                            const ccb::protocol::world_coord &target,
                            std::string &out_desc,
                            std::string &out_error ) override {
            if( actor != known_actor_ ) {
                out_error = "Unknown actor";
                return false;
            }
            if( !interact_allowed_ ) {
                out_error = "Nothing to interact with";
                return false;
            }
            last_interacted_ = target;
            out_desc = "Opened wooden door";
            return true;
        }

        const std::optional<ccb::protocol::world_coord> &last_interacted() const noexcept {
            return last_interacted_;
        }

    private:
        ccb::protocol::actor_handle known_actor_;
        ccb::protocol::world_coord actor_position_;
        bool blocked_ = false;
        bool interact_allowed_ = true;
        std::optional<ccb::protocol::world_coord> last_interacted_;
};

class mock_craft_world final : public ccb::sim::crafting::craft_world_iface
{
    public:
        void set_actor( const ccb::protocol::actor_handle actor ) {
            known_actor_ = actor;
        }

        void set_recipes( std::vector<ccb::protocol::craft_recipe_view> recipes ) {
            recipes_ = std::move( recipes );
        }

        void set_fail_message( std::string msg ) {
            fail_message_ = std::move( msg );
        }

        std::vector<ccb::protocol::craft_recipe_view> list_recipes(
            const ccb::protocol::actor_handle actor ) const override {
            if( actor != known_actor_ ) {
                return {};
            }
            return recipes_;
        }

        bool start_or_run_craft( const ccb::protocol::actor_handle actor,
                                 const std::string &recipe_id,
                                 const int batch,
                                 std::string &out_error ) override {
            if( actor != known_actor_ ) {
                out_error = "Actor not found";
                return false;
            }
            if( !fail_message_.empty() ) {
                out_error = fail_message_;
                return false;
            }
            last_recipe_id_ = recipe_id;
            last_batch_ = batch;
            return true;
        }

        const std::string &last_recipe_id() const noexcept {
            return last_recipe_id_;
        }

        int last_batch() const noexcept {
            return last_batch_;
        }

    private:
        ccb::protocol::actor_handle known_actor_;
        std::vector<ccb::protocol::craft_recipe_view> recipes_;
        std::string fail_message_;
        std::string last_recipe_id_;
        int last_batch_ = 0;
};

void test_map_ops()
{
    using namespace ccb::protocol;
    using namespace ccb::sim::map_ops;

    mock_map_world world;
    const actor_handle avatar{ 11 };
    const actor_handle missing{ 99 };
    world.set_actor( avatar, world_coord{ 5, 6, 0 } );

    const tile_op_result invalid_actor = execute_map_command( {
        1,
        actor_handle{},
        command_authority::player,
        move_rel_cmd{ 1, 0, 0 }
    }, world );
    assert( !invalid_actor.status.ok() );
    assert( invalid_actor.status.code == ccb::core::status_code::invalid_argument );
    assert( invalid_actor.events.empty() );

    const tile_op_result unsupported_cmd = execute_map_command( {
        2,
        avatar,
        command_authority::player,
        drop_item_cmd{ "rock", 1 }
    }, world );
    assert( !unsupported_cmd.status.ok() );
    assert( unsupported_cmd.status.code == ccb::core::status_code::unsupported );
    assert( unsupported_cmd.events.empty() );

    const tile_op_result missing_actor = execute_map_command( {
        3,
        missing,
        command_authority::player,
        move_rel_cmd{ 1, 0, 0 }
    }, world );
    assert( !missing_actor.status.ok() );
    assert( missing_actor.status.code == ccb::core::status_code::not_found );
    assert( missing_actor.events.empty() );

    const tile_op_result moved = execute_map_command( {
        4,
        avatar,
        command_authority::player,
        move_rel_cmd{ 1, -2, 0 }
    }, world );
    assert( moved.status.ok() );
    assert( moved.events.size() == std::size_t{ 1 } );
    assert( moved.events[0].seq == 4 );
    assert( moved.events[0].kind == world_event_kind::entity_moved );
    assert( std::get<actor_handle>( moved.events[0].actor ) == avatar );
    assert( moved.events[0].from_pos == ( world_coord{ 5, 6, 0 } ) );
    assert( moved.events[0].to_pos == ( world_coord{ 6, 4, 0 } ) );

    world.set_blocked( true );
    const tile_op_result blocked_move = execute_map_command( {
        5,
        avatar,
        command_authority::player,
        move_rel_cmd{ 1, 0, 0 }
    }, world );
    assert( !blocked_move.status.ok() );
    assert( blocked_move.status.code == ccb::core::status_code::precondition_failed );
    assert( blocked_move.status.message == "Tile is impassable" );
    assert( blocked_move.events.empty() );

    const tile_op_result interacted = execute_map_command( {
        6,
        avatar,
        command_authority::player,
        interact_tile_cmd{ world_coord{ 7, 4, 0 } }
    }, world );
    assert( interacted.status.ok() );
    assert( world.last_interacted().has_value() );
    assert( *world.last_interacted() == ( world_coord{ 7, 4, 0 } ) );
    assert( interacted.events.size() == std::size_t{ 1 } );
    assert( interacted.events[0].seq == 6 );
    assert( interacted.events[0].kind == world_event_kind::tile_changed );
    assert( std::get<actor_handle>( interacted.events[0].actor ) == avatar );
    assert( std::get<world_coord>( interacted.events[0].target ) == ( world_coord{ 7, 4, 0 } ) );
    assert( interacted.events[0].from_pos == ( world_coord{ 6, 4, 0 } ) );
    assert( interacted.events[0].to_pos == ( world_coord{ 7, 4, 0 } ) );
    assert( interacted.events[0].text == "Opened wooden door" );

    world.set_interact_allowed( false );
    const tile_op_result failed_interact = execute_map_command( {
        7,
        avatar,
        command_authority::player,
        interact_tile_cmd{ world_coord{ 7, 4, 0 } }
    }, world );
    assert( !failed_interact.status.ok() );
    assert( failed_interact.status.code == ccb::core::status_code::precondition_failed );
    assert( failed_interact.events.empty() );
}

void test_activity_policy()
{
    using namespace ccb::sim::activities;

    ccb::sim::prompt_queue prompts;

    const activity_step_decision cont = evaluate_activity_tick(
                                            100, interrupt_reason::none, false, prompts );
    assert( cont.should_continue );
    assert( !cont.finished );
    assert( cont.prompt_id == 0 );
    assert( prompts.empty() );

    const activity_step_decision done = evaluate_activity_tick(
                                            0, interrupt_reason::hostile_spotted, false, prompts );
    assert( !done.should_continue );
    assert( done.finished );
    assert( done.prompt_id == 0 );
    assert( prompts.empty() );

    const activity_step_decision ignored = evaluate_activity_tick(
            50, interrupt_reason::danger_tile, true, prompts );
    assert( ignored.should_continue );
    assert( !ignored.finished );
    assert( ignored.prompt_id == 0 );
    assert( prompts.empty() );

    const activity_step_decision paused = evaluate_activity_tick(
            50, interrupt_reason::hostile_spotted, false, prompts );
    assert( !paused.should_continue );
    assert( !paused.finished );
    assert( paused.prompt_id != 0 );
    assert( prompts.size() == std::size_t{ 1 } );
    assert( prompts.pending()[0].prompt_id == paused.prompt_id );
    assert( prompts.pending()[0].kind == ccb::protocol::prompt_kind::confirm_yn );
    assert( !prompts.pending()[0].title.empty() );
    assert( !prompts.pending()[0].message.empty() );

    const activity_step_decision paused_pain = evaluate_activity_tick(
            25, interrupt_reason::pain, false, prompts );
    assert( !paused_pain.should_continue );
    assert( !paused_pain.finished );
    assert( paused_pain.prompt_id != 0 );
    assert( paused_pain.prompt_id != paused.prompt_id );
    assert( prompts.size() == std::size_t{ 2 } );
}

void test_craft_ops()
{
    using namespace ccb::protocol;
    using namespace ccb::sim::crafting;

    mock_craft_world world;
    const actor_handle avatar{ 21 };
    world.set_actor( avatar );
    world.set_recipes( {
        craft_recipe_view{ "makeshift_bandage", "makeshift bandage", "CC_CHEM", true, 300 }
    } );

    const craft_op_result invalid_actor = execute_craft_command( {
        1,
        actor_handle{},
        command_authority::player,
        craft_recipe_cmd{ "makeshift_bandage", 1 }
    }, world );
    assert( !invalid_actor.status.ok() );
    assert( invalid_actor.status.code == ccb::core::status_code::invalid_argument );
    assert( !invalid_actor.view.has_value() );

    const craft_op_result unsupported_cmd = execute_craft_command( {
        2,
        avatar,
        command_authority::player,
        move_rel_cmd{ 1, 0, 0 }
    }, world );
    assert( !unsupported_cmd.status.ok() );
    assert( unsupported_cmd.status.code == ccb::core::status_code::unsupported );
    assert( !unsupported_cmd.view.has_value() );

    const craft_op_result empty_recipe = execute_craft_command( {
        3,
        avatar,
        command_authority::player,
        craft_recipe_cmd{ "", 1 }
    }, world );
    assert( !empty_recipe.status.ok() );
    assert( empty_recipe.status.code == ccb::core::status_code::invalid_argument );

    const craft_op_result bad_batch = execute_craft_command( {
        4,
        avatar,
        command_authority::player,
        craft_recipe_cmd{ "makeshift_bandage", 0 }
    }, world );
    assert( !bad_batch.status.ok() );
    assert( bad_batch.status.code == ccb::core::status_code::invalid_argument );

    world.set_fail_message( "Missing rag" );
    const craft_op_result craft_fail = execute_craft_command( {
        5,
        avatar,
        command_authority::player,
        craft_recipe_cmd{ "makeshift_bandage", 2 }
    }, world );
    assert( !craft_fail.status.ok() );
    assert( craft_fail.status.code == ccb::core::status_code::precondition_failed );
    assert( craft_fail.status.message == "Missing rag" );
    assert( !craft_fail.view.has_value() );

    world.set_fail_message( "" );
    const craft_op_result craft_ok = execute_craft_command( {
        6,
        avatar,
        command_authority::player,
        craft_recipe_cmd{ "makeshift_bandage", 2 }
    }, world );
    assert( craft_ok.status.ok() );
    assert( world.last_recipe_id() == "makeshift_bandage" );
    assert( world.last_batch() == 2 );
    assert( craft_ok.view.has_value() );
    assert( craft_ok.view->owner == avatar );
    assert( craft_ok.view->recipes.size() == std::size_t{ 1 } );
    assert( craft_ok.view->recipes[0].recipe_id == "makeshift_bandage" );
}

void test_submap_grid_view()
{
    struct test_submap {
        int id = 0;
    };

    // Single-z 2x2 view (tinymap-shaped).
    ccb::sim::SubmapGridView<test_submap> tiny_view( 2, false, -10, 10, 12, 12 );
    assert( tiny_view.mapsize() == 2 );
    assert( tiny_view.half_mapsize() == 1 );
    assert( !tiny_view.zlevels() );
    assert( tiny_view.min_z() == -10 );
    assert( tiny_view.max_z() == 10 );
    assert( tiny_view.layer_count() == 1 );
    assert( tiny_view.grid_size() == std::size_t{ 4 } );

    tiny_view.set_origin( 5, 7, -2 );
    assert( tiny_view.origin_x() == 5 );
    assert( tiny_view.origin_y() == 7 );
    assert( tiny_view.origin_z() == -2 );

    assert( tiny_view.inbounds_z( -10 ) );
    assert( tiny_view.inbounds_z( 10 ) );
    assert( !tiny_view.inbounds_z( 11 ) );
    assert( tiny_view.inbounds_tile( 0, 0, -2 ) );
    assert( tiny_view.inbounds_tile( 23, 23, 3 ) );
    assert( !tiny_view.inbounds_tile( 24, 0, -2 ) );
    assert( !tiny_view.inbounds_tile( -1, 0, -2 ) );

    test_submap sm_tiny{ 42 };
    const std::size_t tiny_idx = tiny_view.index( 1, 1, -2 );
    assert( tiny_idx == std::size_t{ 3 } );
    assert( !tiny_view.set( tiny_idx, nullptr ) );
    assert( !tiny_view.set( std::size_t{ 99 }, &sm_tiny ) );
    assert( tiny_view.set( tiny_idx, &sm_tiny ) );
    assert( tiny_view.at( tiny_idx ) == &sm_tiny );
    assert( tiny_view.submap_at_grid( 1, 1, -2 ) == &sm_tiny );
    assert( tiny_view.submap_at_tile( 15, 20, -2 ) == &sm_tiny );
    assert( tiny_view.has_loaded_submap_tile( 15, 20, -2 ) );
    assert( !tiny_view.has_loaded_submap_tile( 15, 20, 0 ) );
    assert( tiny_view.submap_at_tile( 24, 20, -2 ) == nullptr );

    // Multi-z 11x11 view (reality bubble-shaped).
    ccb::sim::SubmapGridView<test_submap> full_view( 11, true, -10, 10, 12, 12 );
    assert( full_view.mapsize() == 11 );
    assert( full_view.half_mapsize() == 5 );
    assert( full_view.zlevels() );
    assert( full_view.layer_count() == 21 );
    assert( full_view.grid_size() == std::size_t{ 11 * 11 * 21 } );

    test_submap sm_z0{ 100 };
    test_submap sm_zn3{ 200 };
    const std::size_t idx_z0 = full_view.index( 3, 4, 0 );
    const std::size_t idx_zn3 = full_view.index( 3, 4, -3 );
    assert( idx_z0 == static_cast<std::size_t>( 10 + ( 3 + 4 * 11 ) * 21 ) );
    assert( idx_zn3 == static_cast<std::size_t>( 7 + ( 3 + 4 * 11 ) * 21 ) );
    assert( full_view.set( idx_z0, &sm_z0 ) );
    assert( full_view.set( idx_zn3, &sm_zn3 ) );

    const auto &cview = full_view;
    assert( cview.submap_at_grid( 3, 4, 0 ) == &sm_z0 );
    assert( cview.submap_at_tile( 3 * 12 + 5, 4 * 12 + 7, 0 ) == &sm_z0 );
    assert( cview.submap_at_tile( 3 * 12 + 5, 4 * 12 + 7, -3 ) == &sm_zn3 );
    assert( cview.has_loaded_submap_tile( 3 * 12 + 5, 4 * 12 + 7, 0 ) );
    assert( cview.has_loaded_submap_tile( 3 * 12 + 5, 4 * 12 + 7, -3 ) );
    assert( !cview.has_loaded_submap_tile( 3 * 12 + 5, 4 * 12 + 7, 1 ) );
    assert( full_view.raw_grid()[idx_z0] == &sm_z0 );
}

} // namespace

int main()
{
    test_map_ops();
    test_submap_grid_view();
    test_activity_policy();
    test_craft_ops();
    return 0;
}
