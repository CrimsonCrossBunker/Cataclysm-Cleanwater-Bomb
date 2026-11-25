#include <cassert>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/commands.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"
#include "protocol/play_commands.h"
#include "protocol/ui_model.h"
#include "protocol/world_view.h"
#include "protocol/zeus_commands.h"
#include "sim/session/sim_session.h"
#include "sim/world/sim_world_iface.h"
#include "sim/world/zeus_executor.h"

namespace
{

struct coord_key {
    int x = 0;
    int y = 0;
    int z = 0;

    bool operator<( const coord_key &other ) const noexcept {
        return std::tie( z, y, x ) < std::tie( other.z, other.y, other.x );
    }
};

struct fake_tile {
    std::string terrain_id = "t_grass";
    std::string furniture_id = "f_null";
};

class fake_sim_world final : public ccb::sim::sim_world_iface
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
                if( actor.handle == handle && actor.alive ) {
                    return true;
                }
            }
            return false;
        }

        std::optional<ccb::protocol::world_coord> actor_position(
            const ccb::protocol::actor_handle handle ) const override {
            for( const ccb::sim::actor_summary &actor : actors_ ) {
                if( actor.handle == handle && actor.alive ) {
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

class fake_zeus_world final : public ccb::sim::zeus_world_iface
{
    public:
        std::string terrain_at( const ccb::protocol::world_coord &pos ) const {
            const auto it = tiles_.find( { pos.x, pos.y, pos.z } );
            return it == tiles_.end() ? "t_grass" : it->second.terrain_id;
        }

        ccb::sim::zeus_spawn_result spawn_entity(
            const ccb::protocol::spawn_entity_cmd & ) override {
            return {};
        }

        ccb::core::status delete_entity( const ccb::protocol::world_target &, int ) override {
            return ccb::core::status::success();
        }

        ccb::core::status teleport_entity( const ccb::protocol::world_target &,
                                           const ccb::protocol::world_coord &,
                                           ccb::protocol::world_coord & ) override {
            return ccb::core::status::success();
        }

        bool read_tile( const ccb::protocol::world_coord &pos,
                        std::string &out_terrain_id,
                        std::string &out_furniture_id ) const override {
            const auto it = tiles_.find( { pos.x, pos.y, pos.z } );
            if( it == tiles_.end() ) {
                out_terrain_id = "t_grass";
                out_furniture_id = "f_null";
                return true;
            }
            out_terrain_id = it->second.terrain_id;
            out_furniture_id = it->second.furniture_id;
            return true;
        }

        ccb::core::status write_tile( const ccb::protocol::world_coord &pos,
                                      const std::string &terrain_id,
                                      const std::string &furniture_id ) override {
            fake_tile &tile = tiles_[ { pos.x, pos.y, pos.z } ];
            if( !terrain_id.empty() ) {
                tile.terrain_id = terrain_id;
            }
            if( !furniture_id.empty() ) {
                tile.furniture_id = furniture_id;
            }
            return ccb::core::status::success();
        }

        ccb::core::status set_ai_order( const ccb::protocol::set_ai_order_cmd & ) override {
            return ccb::core::status::success();
        }

        ccb::core::status set_environment( const ccb::protocol::set_environment_cmd & ) override {
            return ccb::core::status::success();
        }

    private:
        std::map<coord_key, fake_tile> tiles_;
};

class fake_inspect_backend final : public ccb::sim::inspect_target_iface
{
    public:
        explicit fake_inspect_backend( const fake_zeus_world &world ) : world_( world ) {}

        bool inspect_target( const ccb::protocol::world_target &target,
                             ccb::protocol::inspect_snapshot &out_snapshot,
                             std::string &out_error ) const override {
            const auto *pos = std::get_if<ccb::protocol::world_coord>( &target );
            if( pos == nullptr ) {
                out_error = "Expected world_coord target";
                return false;
            }
            std::string ter;
            std::string furn;
            world_.read_tile( *pos, ter, furn );
            out_snapshot.target = target;
            out_snapshot.type_id = ter;
            out_snapshot.display_name = ter;
            out_snapshot.fields = {
                { "terrain_id", "Terrain", "tile", ter, false },
                { "furniture_id", "Furniture", "tile", furn, false }
            };
            return true;
        }

        bool apply_patch( const ccb::protocol::world_target &,
                          const ccb::protocol::property_patch &,
                          ccb::protocol::property_value &,
                          std::string &out_error ) override {
            out_error = "Not implemented in fake";
            return false;
        }

    private:
        const fake_zeus_world &world_;
};

void test_sim_session_lifecycle()
{
    fake_sim_world sim_world;
    sim_world.set_turn( 10 );
    const ccb::protocol::actor_handle primary{ 1 };
    const ccb::protocol::world_coord primary_pos{ 12, 18, 0 };
    sim_world.add_actor( { primary, "Survivor", primary_pos, true, true } );

    fake_zeus_world zeus_world;
    fake_inspect_backend inspect_backend( zeus_world );

    ccb::sim::sim_session session( 8, 16, 16 );

    // 1. Bind primary actor.
    session.bind_primary_actor( primary );
    assert( session.controller().primary_actor() == primary );
    assert( session.controller().state().attached_actor() == primary );
    assert( session.controller().state().mode() == ccb::protocol::controller_mode::attached_actor );

    // 2. Prompt open blocks step_if_ready.
    const std::uint64_t prompt_id = session.prompts().enqueue( ccb::protocol::prompt_request{
        0,
        ccb::protocol::prompt_kind::choose_option,
        "Choose",
        "Select item",
        {
            { "opt_a", "Option A", true },
            { "opt_b", "Option B", false }
        }
    } );
    assert( prompt_id == 1 );
    assert( session.read_ui_state().pending_prompts.size() == 1 );

    bool stepped = false;
    const ccb::core::status blocked = session.step_if_ready( [&]() {
        stepped = true;
        return ccb::core::status::success();
    } );
    assert( !blocked.ok() );
    assert( blocked.code == ccb::core::status_code::precondition_failed );
    assert( !stepped );

    // 3. resolve_prompt unblocks step_if_ready.
    assert( !session.resolve_prompt( { prompt_id, true, "opt_b", "", 0, {} } ) );
    assert( session.resolve_prompt( { prompt_id, true, "opt_a", "", 0, {} } ) );
    assert( session.read_ui_state().pending_prompts.empty() );

    const ccb::core::status unblocked = session.step_if_ready( [&]() {
        stepped = true;
        sim_world.set_turn( 11 );
        return ccb::core::status::success();
    } );
    assert( unblocked.ok() );
    assert( stepped );
    assert( sim_world.current_turn() == 11 );

    // 4. submit_play caches dialogue_view in read_ui_state().
    ccb::protocol::play_command_envelope play_cmd;
    play_cmd.sequence = 1;
    play_cmd.actor = primary;
    play_cmd.authority = ccb::protocol::command_authority::player;
    play_cmd.payload = ccb::protocol::dialogue_select_cmd{ 77, 0 };

    const ccb::core::status play_st = session.submit_play( play_cmd,
        []( const ccb::protocol::play_command_envelope & cmd,
            ccb::sim::prompt_queue &,
            std::vector<ccb::protocol::world_event> &out_events,
            std::optional<ccb::protocol::crafting_view_model> &,
            std::optional<ccb::protocol::dialogue_view_model> &out_dialogue,
    std::string & ) -> bool {
        ccb::protocol::world_event ev;
        ev.seq = cmd.sequence;
        ev.kind = ccb::protocol::world_event_kind::sound_emitted;
        ev.tag = "dialogue";
        ev.text = "Hello traveler";
        out_events.push_back( std::move( ev ) );

        ccb::protocol::dialogue_view_model dlg;
        dlg.session_id = 77;
        dlg.speaker_name = "Merchant";
        dlg.body_text = "Care to trade?";
        dlg.responses.push_back( { 0, "Show me your wares.", true } );
        out_dialogue = std::move( dlg );
        return true;
    } );
    assert( play_st.ok() );

    const ccb::protocol::ui_panel_state ui_state = session.read_ui_state();
    assert( ui_state.dialogue.has_value() );
    assert( ui_state.dialogue->session_id == 77 );
    assert( ui_state.dialogue->speaker_name == "Merchant" );

    // 5. release_zeus via submit_control.
    const ccb::core::status release_st = session.submit_control( {
        1,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::release_actor_cmd{ ccb::protocol::world_coord{}, 20 }
    }, sim_world );
    assert( release_st.ok() );
    assert( session.controller().state().mode() == ccb::protocol::controller_mode::zeus_observer );

    // 6. Zeus brush + inspect + undo + drain_events().
    const ccb::protocol::world_coord brush_pos{ 15, 20, 0 };
    const ccb::sim::zeus_exec_result brush_res = session.submit_zeus( {
        1,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::set_terrain_brush_cmd{ brush_pos, brush_pos, "t_pavement", "f_table" }
    }, zeus_world, &inspect_backend );
    assert( brush_res.status.ok() );
    assert( brush_res.affected == 1 );
    assert( session.executor().undo_depth() == 1 );

    ccb::protocol::inspect_snapshot snap;
    const ccb::core::status inspect_st =
        session.inspect_target( inspect_backend, brush_pos, snap );
    assert( inspect_st.ok() );
    assert( snap.type_id == "t_pavement" );

    const ccb::sim::zeus_exec_result undo_res = session.submit_zeus( {
        2,
        ccb::protocol::command_authority::zeus_gm,
        ccb::protocol::undo_edit_cmd{ 1 }
    }, zeus_world, &inspect_backend );
    assert( undo_res.status.ok() );
    assert( zeus_world.terrain_at( brush_pos ) == "t_grass" );
    assert( session.executor().undo_depth() == 0 );
    assert( session.executor().redo_depth() == 1 );

    const std::vector<ccb::protocol::world_event> drained = session.drain_events();
    assert( drained.size() >= 4 );
    assert( session.drain_events().empty() );

    // 7. restore_primary.
    const ccb::core::status restore_st = session.restore_primary(
            2, ccb::protocol::command_authority::zeus_gm, sim_world );
    assert( restore_st.ok() );
    assert( session.controller().state().mode() == ccb::protocol::controller_mode::attached_actor );
    assert( session.controller().state().attached_actor() == primary );
    assert( session.drain_events().size() == 1 );
}

} // namespace

int main()
{
    test_sim_session_lifecycle();
    return 0;
}
