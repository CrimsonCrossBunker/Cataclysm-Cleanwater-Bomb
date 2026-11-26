#include <cassert>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/ui_model.h"
#include "sim/control/player_control_modes.h"
#include "sim/control/prompt_queue.h"
#include "sim/world/sim_world_iface.h"

namespace
{

class mock_sim_world final : public ccb::sim::sim_world_iface
{
    public:
        void set_turn( const std::int64_t turn ) noexcept {
            turn_ = turn;
        }

        void add_actor( ccb::sim::actor_summary actor ) {
            actors_.push_back( std::move( actor ) );
        }

        std::int64_t current_turn() const override {
            return turn_;
        }

        bool actor_exists( const ccb::protocol::actor_handle handle ) const override {
            for( const ccb::sim::actor_summary &actor : actors_ ) {
                if( actor.handle == handle ) {
                    return true;
                }
            }
            return false;
        }

        std::optional<ccb::protocol::world_coord> actor_position(
            const ccb::protocol::actor_handle handle ) const override {
            for( const ccb::sim::actor_summary &actor : actors_ ) {
                if( actor.handle == handle ) {
                    return actor.pos;
                }
            }
            return std::nullopt;
        }

        std::vector<ccb::sim::actor_summary> list_actors_near(
            const ccb::protocol::world_coord origin, const int radius ) const override {
            std::vector<ccb::sim::actor_summary> result;
            for( const ccb::sim::actor_summary &actor : actors_ ) {
                const int dx = std::abs( actor.pos.x - origin.x );
                const int dy = std::abs( actor.pos.y - origin.y );
                if( dx <= radius && dy <= radius && actor.pos.z == origin.z ) {
                    result.push_back( actor );
                }
            }
            return result;
        }

    private:
        std::int64_t turn_ = 0;
        std::vector<ccb::sim::actor_summary> actors_;
};

void test_prompt_queue()
{
    ccb::sim::prompt_queue queue;
    assert( queue.empty() );
    assert( queue.size() == 0 );
    assert( !queue.last_resolved().has_value() );

    const std::uint64_t first_id = queue.enqueue( ccb::protocol::prompt_request{
        0,
        ccb::protocol::prompt_kind::confirm_yn,
        "Confirm",
        "Proceed with action?",
        {}
    } );
    assert( first_id == 1 );
    assert( !queue.empty() );
    assert( queue.pending().size() == 1 );

    const std::uint64_t second_id = queue.enqueue( ccb::protocol::prompt_request{
        0,
        ccb::protocol::prompt_kind::choose_option,
        "Choose",
        "Select a target",
        {
            { "opt_a", "Option A", true },
            { "opt_b", "Option B", false }
        }
    } );
    assert( second_id == 2 );
    assert( queue.pending().size() == 2 );

    const ccb::core::status bad_zero = queue.resolve( ccb::protocol::prompt_response{
        0, true, "", "", 0, {}
    } );
    assert( !bad_zero.ok() );
    assert( bad_zero.code == ccb::core::status_code::invalid_argument );

    const ccb::core::status missing_prompt = queue.resolve( ccb::protocol::prompt_response{
        99, true, "", "", 0, {}
    } );
    assert( !missing_prompt.ok() );
    assert( missing_prompt.code == ccb::core::status_code::not_found );

    const ccb::core::status disabled_opt = queue.resolve( ccb::protocol::prompt_response{
        second_id, true, "opt_b", "", 0, {}
    } );
    assert( !disabled_opt.ok() );
    assert( disabled_opt.code == ccb::core::status_code::precondition_failed );

    const ccb::core::status bad_opt = queue.resolve( ccb::protocol::prompt_response{
        second_id, true, "opt_missing", "", 0, {}
    } );
    assert( !bad_opt.ok() );
    assert( bad_opt.code == ccb::core::status_code::invalid_argument );

    const ccb::core::status ok_opt = queue.resolve( ccb::protocol::prompt_response{
        second_id, true, "opt_a", "", 0, {}
    } );
    assert( ok_opt.ok() );
    assert( queue.pending().size() == 1 );
    assert( queue.last_resolved().has_value() );
    assert( queue.last_resolved()->prompt_id == second_id );
    assert( queue.last_resolved()->selected_id == "opt_a" );

    const ccb::core::status ok_confirm = queue.resolve( ccb::protocol::prompt_response{
        first_id, true, "", "", 0, {}
    } );
    assert( ok_confirm.ok() );
    assert( queue.empty() );
    assert( queue.last_resolved()->prompt_id == first_id );

    queue.enqueue( ccb::protocol::prompt_request{
        0,
        ccb::protocol::prompt_kind::text_input,
        "Name",
        "Enter name",
        {}
    } );
    assert( !queue.empty() );
    queue.clear();
    assert( queue.empty() );
    assert( !queue.last_resolved().has_value() );
}

void test_player_control_modes()
{
    mock_sim_world world;
    world.set_turn( 42 );
    const ccb::protocol::actor_handle avatar{ 101 };
    const ccb::protocol::actor_handle npc{ 202 };
    const ccb::protocol::actor_handle missing{ 999 };
    const ccb::protocol::world_coord avatar_pos{ 10, 20, 0 };
    const ccb::protocol::world_coord npc_pos{ 35, -12, 1 };

    world.add_actor( { avatar, "Survivor", avatar_pos, true, true } );
    world.add_actor( { npc, "Follower", npc_pos, false, true } );
    assert( world.current_turn() == 42 );
    assert( world.list_actors_near( avatar_pos, 5 ).size() == 1 );

    ccb::sim::player_control_modes modes;
    const ccb::sim::player_control_modes &const_modes = modes;
    assert( modes.prompts().empty() );
    assert( const_modes.prompts().empty() );
    assert( !ccb::sim::player_control_modes::has_zeus_privilege(
                ccb::protocol::command_authority::player ) );
    assert( ccb::sim::player_control_modes::has_zeus_privilege(
                ccb::protocol::command_authority::zeus_gm ) );
    assert( ccb::sim::player_control_modes::has_zeus_privilege(
                ccb::protocol::command_authority::script_director ) );
    assert( ccb::sim::player_control_modes::has_zeus_privilege(
                ccb::protocol::command_authority::dev_mcp ) );

    const ccb::core::status no_primary = modes.restore_primary(
            1, ccb::protocol::command_authority::zeus_gm, world );
    assert( !no_primary.ok() );
    assert( no_primary.code == ccb::core::status_code::precondition_failed );

    modes.bind_primary_actor( avatar );
    assert( modes.primary_actor() == avatar );
    assert( modes.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( modes.attached_actor() == avatar );
    assert( modes.effective_view_center( world ) == avatar_pos );
    assert( modes.effective_view_radius() == 24 );

    const ccb::core::status player_release = modes.apply( {
        1,
        ccb::protocol::command_authority::player,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{}, 32 }
    }, world );
    assert( !player_release.ok() );
    assert( player_release.code == ccb::core::status_code::unauthorized );

    const ccb::core::status zeus_release = modes.apply( {
        1,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{}, 40 }
    }, world );
    assert( zeus_release.ok() );
    assert( modes.mode() == ccb::protocol::controller_mode::zeus_observer );
    assert( !modes.attached_actor().is_valid() );
    assert( modes.observer_position() == avatar_pos );
    assert( modes.effective_view_center( world ) == avatar_pos );
    assert( modes.effective_view_radius() == 40 );

    const ccb::protocol::world_coord moved_pos{ 18, 28, 0 };
    const ccb::core::status move_obs = modes.apply( {
        2,
        ccb::protocol::command_authority::dev_mcp,
        ccb::protocol::move_observer_cmd{ moved_pos, 200 }
    }, world );
    assert( move_obs.ok() );
    assert( modes.observer_position() == moved_pos );
    assert( modes.effective_view_center( world ) == moved_pos );
    assert( modes.effective_view_radius() == 120 );

    const ccb::core::status possess_missing = modes.apply( {
        3,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::possess_actor_cmd{ missing }
    }, world );
    assert( !possess_missing.ok() );
    assert( possess_missing.code == ccb::core::status_code::not_found );
    assert( modes.mode() == ccb::protocol::controller_mode::zeus_observer );
    assert( modes.last_sequence() == 2 );

    const ccb::core::status possess_npc = modes.apply( {
        3,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::possess_actor_cmd{ npc }
    }, world );
    assert( possess_npc.ok() );
    assert( modes.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( modes.attached_actor() == npc );
    assert( modes.effective_view_center( world ) == npc_pos );

    const ccb::core::status player_restore = modes.restore_primary(
            4, ccb::protocol::command_authority::player, world );
    assert( !player_restore.ok() );
    assert( player_restore.code == ccb::core::status_code::unauthorized );
    assert( modes.attached_actor() == npc );

    const ccb::core::status zeus_restore = modes.restore_primary(
            4, ccb::protocol::command_authority::zeus_gm, world );
    assert( zeus_restore.ok() );
    assert( modes.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( modes.attached_actor() == avatar );
    assert( modes.effective_view_center( world ) == avatar_pos );
    assert( modes.last_sequence() == 4 );

    modes.reset();
    assert( !modes.primary_actor().is_valid() );
    assert( !modes.attached_actor().is_valid() );
    assert( modes.mode() == ccb::protocol::controller_mode::attached_actor );
    assert( modes.last_sequence() == 0 );
    assert( modes.observer_radius() == 24 );
    assert( modes.prompts().empty() );
}

} // namespace

int main()
{
    test_prompt_queue();
    test_player_control_modes();
    return 0;
}
