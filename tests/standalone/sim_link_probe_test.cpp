// R-Plan v2.2 §4.9 #5 standalone link probe:
// Links all pure L0/L1 sources (src/core, src/protocol, src/sim) and non-popup
// default port dispatchers with ZERO src/legacy_frontends/ files and ZERO
// SDL/curses/ImGui libraries.
#include <cassert>
#include <string>
#include <vector>

#include "protocol/command.h"
#include "protocol/handles.h"
#include "sim/actors/actor_capabilities.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/scripting/script_hook_registry.h"
#include "sim/session/legacy_runtime_bridge.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/message_sink.h"
#include "sim/world/sim_config.h"
#include "sim/world/simulation_region.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

namespace
{

void verify_pure_l1_runtime_stack()
{
    ccb::sim::ContentDatabase content;
    content.freeze( 1 );
    assert( content.is_ready() );

    const ccb::sim::SimConfig cfg = ccb::sim::SimConfig::defaults();
    ccb::sim::WorldRuntime runtime = ccb::sim::WorldRuntime::create_standalone( content, cfg, 12345 );
    ccb::sim::WorldMutationLog mutations;
    assert( runtime.script_hooks() == nullptr );

    ccb::protocol::WalkMoveCmd move;
    move.dx = 1;
    move.dy = 0;
    const ccb::protocol::WorldCommand cmd{
        1,
        ccb::protocol::ActorRef::from_character( 1 ),
        ccb::protocol::command_authority::player,
        move
    };
    const std::string encoded = ccb::protocol::to_json( cmd );
    const auto decoded = ccb::protocol::world_command_from_json( encoded );
    assert( decoded.has_value() );
    assert( *decoded == cmd );

    ccb::sim::CommandDispatcher dispatcher;
    bool executed = false;
    dispatcher.register_handler<ccb::protocol::WalkMoveCmd>(
        [&]( ccb::sim::WorldRuntime & rt, ccb::sim::WorldMutationLog & mlog,
             const ccb::protocol::WorldCommand & c,
    const ccb::protocol::WalkMoveCmd & walk ) -> ccb::protocol::CommandResult {
        executed = ( c.sequence == 1 );
        mlog.tile_changed( ccb::protocol::world_coord{ walk.dx, walk.dy, walk.dz } );
        rt.clock().advance( 1 );
        return ccb::protocol::CommandResult::applied( 100 );
    } );
    const ccb::protocol::CommandResult res = dispatcher.dispatch( runtime, mutations, cmd );
    assert( res.status == ccb::protocol::CommandStatus::applied );
    assert( executed );
    assert( !mutations.dirty_tiles().empty() );
}

void verify_non_popup_defaults_without_frontends()
{
    ccb::sim::prompts::reset_all_prompt_ports();
    ccb::sim::session::register_viewport_presentation_port( nullptr );
    ccb::sim::session::register_legacy_runtime_bridge_port( nullptr );

    // Interactive prompt defaults: non-blocking, safe fallbacks.
    assert( !ccb::sim::prompts::confirm_combat_yn( "probe", "attack?" ) );
    assert( ccb::sim::prompts::choose_combat_label(
                "probe", "title", { "a", "b" }, true ) == ccb::sim::prompts::PROMPT_CANCEL );
    assert( !ccb::sim::prompts::confirm_movement_yn( "probe", "step?" ) );
    assert( !ccb::sim::prompts::confirm_crafting_yn( "probe", "craft?" ) );
    assert( !ccb::sim::prompts::confirm_item_yn( "probe", "use?" ) );
    assert( !ccb::sim::prompts::confirm_iexamine_yn( "probe", "examine?" ) );
    assert( !ccb::sim::prompts::confirm_dialogue_yn( "probe", "talk?" ) );
    assert( !ccb::sim::prompts::confirm_gameplay_yn( "probe", "proceed?" ) );

    // Passive presentation defaults: no-op, safe fallback values.
    ccb::sim::session::invalidate_main_ui();
    ccb::sim::session::refresh_display();
    assert( ccb::sim::session::get_zoom() == 16 );
    const ccb::sim::session::RgbaColor4 rgba =
        ccb::sim::session::curses_color_to_rgba( { 0, false, false } );
    assert( rgba.a == 255 );
    ccb::sim::session::render_terminal_screen( 1, 1, {} );
    ccb::sim::session::clear_mp_dialogue_view();
    ccb::sim::session::release_game_windows( nullptr );
    assert( !ccb::sim::prompts::handle_player_turn_action() );
    int term_w = 0;
    int term_h = 0;
    ccb::sim::prompts::run_computer_terminal_ui(
    [&]( const int w, const int h ) {
        term_w = w;
        term_h = h;
    }, {} );
    assert( term_w == 78 && term_h == 22 );

    // Unregistered platform runtime bridge defaults: non-blocking safe fallbacks.
    ccb::sim::session::sync_music_volume();
    assert( ccb::sim::session::android_get_jni_env() == nullptr );
    assert( ccb::sim::session::android_get_activity() == nullptr );
    ccb::sim::session::android_handle_extra_buttons();
}

} // namespace

int main()
{
    verify_pure_l1_runtime_stack();
    verify_non_popup_defaults_without_frontends();
    return 0;
}
