#include <cassert>
#include <string>

#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

namespace
{

using namespace ccb::protocol;
using namespace ccb::sim;

void test_json_roundtrips()
{
    {
        WalkMoveCmd move;
        move.dx = 1;
        move.dy = -1;
        move.dz = 1;
        move.allow_danger = true;
        move.allow_theft = true;
        move.destination = world_coord{ 12, 34, -1 };
        move.theft_vehicles = { 77, 88 };
        const WorldCommand cmd{ 10, ActorRef::from_character( 42, 3 ), command_authority::player, move };
        const std::string json = to_json( cmd );
        std::string err;
        const auto decoded = world_command_from_json( json, &err );
        assert( decoded.has_value() );
        assert( err.empty() );
        assert( *decoded == cmd );
    }
    {
        PickupCmd pickup;
        pickup.autopickup = true;
        pickup.items.push_back( PickupItemEntry{ 9001, world_coord{ 5, 6, 0 }, 3 } );
        const WorldCommand cmd{ 11, ActorRef::from_actor_handle( actor_handle{ 9 }, 1 ),
                                command_authority::dev_mcp, pickup };
        const auto decoded = world_command_from_json( to_json( cmd ) );
        assert( decoded.has_value() );
        assert( *decoded == cmd );
    }
    {
        ThrowCmd thr;
        thr.method = ThrowMethod::sling;
        thr.origin = world_coord{ 1, 2, 0 };
        thr.target = world_coord{ 8, 9, 0 };
        thr.item.kind = "inventory";
        thr.item.position = world_coord{ 1, 2, 0 };
        thr.item.path = { 101, 202 };
        thr.wielded = 101;
        thr.disposition_action = "stash";
        thr.disposition_container = 500;
        const WorldCommand cmd{ 12, ActorRef::from_character( 7 ), command_authority::zeus_gm, thr };
        const auto decoded = world_command_from_json( to_json( cmd ) );
        assert( decoded.has_value() );
        assert( *decoded == cmd );
    }
    {
        CastSpellCmd cast;
        cast.spell_id = "magic_missile";
        cast.target = world_coord{ 20, 21, 0 };
        cast.components.push_back( SpellComponentChoice{ "bone", 2, "player" } );
        cast.tools.push_back( SpellComponentChoice{ "knife", 1, "both" } );
        const WorldCommand cmd{ 13, ActorRef::from_monster( 99 ),
                                command_authority::script_director, cast };
        const auto decoded = world_command_from_json( to_json( cmd ) );
        assert( decoded.has_value() );
        assert( *decoded == cmd );
    }
    {
        MeleeAttackCmd melee;
        melee.action = MeleeActionKind::technique;
        melee.origin = world_coord{ 10, 11, 0 };
        melee.target = world_coord{ 10, 12, 0 };
        melee.technique = "tec_feint";
        melee.allow_collateral = true;
        const WorldCommand cmd{ 14, ActorRef::from_character( 8 ),
                                command_authority::player, melee };
        const auto decoded = world_command_from_json( to_json( cmd ) );
        assert( decoded.has_value() );
        assert( *decoded == cmd );
    }
    {
        FirearmActionCmd fire;
        fire.action = "FIRE";
        fire.weapon = 4242;
        fire.bionic = 7;
        fire.request = 3;
        fire.mode = "DEFAULT";
        fire.burst_rounds = 3;
        fire.ammo = ItemSourceRef{ "inventory", world_coord{ 5, 6, 0 }, { 9 }, 0, 0 };
        fire.origin = world_coord{ 5, 6, 0 };
        fire.target = world_coord{ 9, 6, 0 };
        const WorldCommand cmd{ 15, ActorRef::from_character( 8 ),
                                command_authority::player, fire };
        const auto decoded = world_command_from_json( to_json( cmd ) );
        assert( decoded.has_value() );
        assert( *decoded == cmd );
    }
    {
        ChoiceSpec choice;
        choice.choice_id = "confirm_danger";
        choice.kind = ChoiceKind::confirm;
        choice.prompt_key = "step_into_fire";
        choice.prompt_fallback = "Step into danger?\nConfirm";
        choice.suggested_target = world_coord{ 3, 4, 0 };
        choice.options.push_back( ChoiceOption{ "yes", "Yes", true } );
        choice.options.push_back( ChoiceOption{ "no", "No", true } );
        const CommandResult r_choice = CommandResult::need_choice( choice );
        const std::string r_choice_json = to_json( r_choice );
        assert( r_choice_json.find( "\"location\"" ) == std::string::npos );
        const auto decoded_choice = command_result_from_json( r_choice_json );
        assert( decoded_choice.has_value() );
        assert( *decoded_choice == r_choice );
        assert( !decoded_choice->choice->options[0].location.has_value() );

        ChoiceSpec located = ChoiceSpec::select_one( "pick_npc", "Talk to whom?", {} );
        ChoiceOption npc_opt;
        npc_opt.id = "0";
        npc_opt.label = "Alice";
        npc_opt.enabled = true;
        npc_opt.location = world_coord{ 12, -34, 1 };
        located.options.push_back( npc_opt );
        located.options.push_back( ChoiceOption{ "1", "Bob", true } );
        const CommandResult r_loc = CommandResult::need_choice( located );
        const std::string r_loc_json = to_json( r_loc );
        assert( r_loc_json.find( R"("location":{"x":12,"y":-34,"z":1})" ) != std::string::npos );
        const auto decoded_loc = command_result_from_json( r_loc_json );
        assert( decoded_loc.has_value() && decoded_loc->choice && *decoded_loc->choice == located );
        assert( decoded_loc->choice->options[0].location == npc_opt.location );
        assert( !decoded_loc->choice->options[1].location.has_value() );

        const std::string legacy_json =
            R"({"status":"need_choice","reason_code":"","detail":"","moves_spent":0,)"
            R"("choice":{"choice_id":"legacy","kind":"select_one","prompt_key":"",)"
            R"("prompt_fallback":"Pick","suggested_target":null,"allow_cancel":true,)"
            R"("options":[{"id":"0","label":"Old","enabled":true}]}})";
        const auto decoded_legacy = command_result_from_json( legacy_json );
        assert( decoded_legacy.has_value() && decoded_legacy->choice );
        assert( decoded_legacy->choice->options.size() == 1 );
        assert( !decoded_legacy->choice->options[0].location.has_value() );

        const ChoiceSpec int_def = ChoiceSpec::integer_input( "qty", "How many?", true, 7 );
        const auto dec_int = command_result_from_json( to_json( CommandResult::need_choice( int_def ) ) );
        assert( dec_int.has_value() && dec_int->choice && *dec_int->choice == int_def );
        assert( dec_int->choice->default_int == 7 );

        const ChoiceSpec txt_def = ChoiceSpec::text_input( "name", "Rename?", true, "DefaultTag" );
        const auto dec_txt = command_result_from_json( to_json( CommandResult::need_choice( txt_def ) ) );
        assert( dec_txt.has_value() && dec_txt->choice && *dec_txt->choice == txt_def );
        assert( dec_txt->choice->default_text == "DefaultTag" );

        const ChoiceSpec notice_flags = ChoiceSpec::notice(
                                            "npctalk::receive_item", "Smokes gives you 25 Merch.",
                                            "Smokes gives you 25 Merch.", 1 );
        assert( notice_flags.kind == ChoiceKind::notice );
        assert( !notice_flags.allow_cancel );
        assert( notice_flags.default_int == 1 );
        const auto dec_notice_flags = command_result_from_json(
                                          to_json( CommandResult::need_choice( notice_flags ) ) );
        assert( dec_notice_flags.has_value() && dec_notice_flags->choice &&
                *dec_notice_flags->choice == notice_flags );
        assert( dec_notice_flags->choice->kind == ChoiceKind::notice );
        assert( dec_notice_flags->choice->default_int == 1 );

        const ChoiceSpec notice_plain = ChoiceSpec::notice( "iuse::notice", "Done." );
        assert( notice_plain.kind == ChoiceKind::notice );
        assert( !notice_plain.allow_cancel );
        assert( !notice_plain.default_int.has_value() );
        const auto dec_notice_plain = command_result_from_json(
                                          to_json( CommandResult::need_choice( notice_plain ) ) );
        assert( dec_notice_plain.has_value() && dec_notice_plain->choice &&
                *dec_notice_plain->choice == notice_plain );
        assert( !dec_notice_plain->choice->default_int.has_value() );

        const CommandResult r_applied = CommandResult::applied( 125 );
        assert( *command_result_from_json( to_json( r_applied ) ) == r_applied );

        const CommandResult r_rej = CommandResult::rejected( "bad_target", "Out of range" );
        assert( *command_result_from_json( to_json( r_rej ) ) == r_rej );
    }
}

ccb::core::status validate_auth( const WorldRuntime &, const WorldCommand &cmd )
{
    if( cmd.authority == command_authority::dev_mcp ) {
        return ccb::core::status::failure( ccb::core::status_code::unauthorized, "mcp denied" );
    }
    return ccb::core::status::success();
}

CommandResult handle_walk( WorldRuntime &runtime, WorldMutationLog &mlog,
                           const WorldCommand &cmd, const WalkMoveCmd &walk )
{
    if( !walk.allow_danger && walk.dx > 5 ) {
        ChoiceSpec spec;
        spec.choice_id = "confirm_danger";
        spec.kind = ChoiceKind::confirm;
        spec.prompt_fallback = "Danger ahead";
        return CommandResult::need_choice( spec );
    }
    mlog.tile_changed( world_coord{ walk.dx, walk.dy, walk.dz } );
    mlog.entity_changed( cmd.actor.entity );
    runtime.clock().advance( 1 );
    return CommandResult::applied( 100 );
}

CommandResult handle_use_item( WorldRuntime &handler_rt, WorldMutationLog &mlog,
                               const WorldCommand &cmd, const UseItemCmd &use )
{
    ccb::sim::ChoiceSession *session = ccb::sim::active_choice_session( &handler_rt );
    const ChoiceAnswer *ans = session != nullptr ? session->find_answer( "confirm_use" ) : nullptr;
    if( ans == nullptr ) {
        ChoiceSpec spec;
        spec.choice_id = "confirm_use";
        spec.kind = ChoiceKind::confirm;
        spec.prompt_fallback = "Confirm use " + use.item_id + "?";
        session->request_choice( std::move( spec ) );
        return CommandResult::rejected( "pending_choice" );
    }
    if( ans->cancelled || !ans->confirmed ) {
        return CommandResult::rejected( "cancelled" );
    }
    mlog.entity_changed( cmd.actor.entity );
    return CommandResult::applied( 50 );
}

CommandResult handle_wait( WorldRuntime &handler_rt, WorldMutationLog &,
                           const WorldCommand &, const WaitCmd & )
{
    const ChoiceSpec confirm_spec = ChoiceSpec::confirm( "confirm_continue", "Keep waiting?", true );
    const auto *c_ans = ccb::sim::ChoiceSession::query_active( &handler_rt, confirm_spec );
    if( c_ans == nullptr ) {
        return CommandResult::rejected( "pending_choice" );
    }
    if( c_ans->cancelled ) {
        return CommandResult::rejected( "esc_cancelled", "aborted by ESC" );
    }
    if( !c_ans->confirmed ) {
        return CommandResult::applied( 10 );
    }
    const ChoiceSpec int_spec = ChoiceSpec::integer_input( "wait_turns", "Turns?", true, 7 );
    const ChoiceAnswer *const n_ans = ccb::sim::ChoiceSession::query_active( &handler_rt, int_spec );
    if( n_ans == nullptr ) {
        return CommandResult::rejected( "pending_choice" );
    }
    const ChoiceSpec text_spec = ChoiceSpec::text_input( "wait_note", "Note?", true, "rest" );
    const ChoiceAnswer *const t_ans = ccb::sim::ChoiceSession::query_active( &handler_rt, text_spec );
    if( t_ans == nullptr ) {
        return CommandResult::rejected( "pending_choice" );
    }
    return CommandResult::applied( n_ans->int_value.value_or( 0 ) +
                                   static_cast<std::int64_t>( t_ans->text_value.size() ) );
}

void test_dispatcher()
{
    const ContentDatabase db = ContentDatabase::empty();
    const SimConfig cfg = SimConfig::defaults();
    WorldRuntime rt = WorldRuntime::create_standalone( db, cfg, 17 );
    WorldMutationLog log;
    CommandDispatcher dispatcher;

    dispatcher.set_authority_validator( validate_auth );
    dispatcher.register_handler<WalkMoveCmd>( handle_walk );

    // 1. Invalid actor rejected
    const WorldCommand bad_actor{ 1, ActorRef{}, command_authority::player,
                                  WalkMoveCmd{ 1, 0, 0, false, false, false, false, {}, {} } };
    assert( dispatcher.dispatch( rt, log, bad_actor ).status == CommandStatus::rejected );

    // 2. Unauthorized rejected
    const WorldCommand bad_auth{ 2, ActorRef::from_character( 1 ),
                                 command_authority::dev_mcp,
                                 WalkMoveCmd{ 1, 0, 0, false, false, false, false, {}, {} } };
    assert( dispatcher.dispatch( rt, log, bad_auth ).reason_code == "unauthorized" );

    // 3. Unregistered command type rejected
    const WorldCommand unsupported{ 3, ActorRef::from_character( 1 ),
                                    command_authority::player, PickupCmd{} };
    assert( dispatcher.dispatch( rt, log, unsupported ).reason_code == "unsupported_command" );

    // 4. Need choice
    const WorldCommand need_c{ 4, ActorRef::from_character( 1 ),
                               command_authority::player,
                               WalkMoveCmd{ 6, 0, 0, false, false, false, false, {}, {} } };
    const CommandResult need_res = dispatcher.dispatch( rt, log, need_c );
    assert( need_res.status == CommandStatus::need_choice );
    assert( need_res.choice->choice_id == "confirm_danger" );

    // 5. Applied via JSON dispatch
    const WorldCommand valid_cmd{ 5, ActorRef::from_character( 1 ),
                                  command_authority::player,
                                  WalkMoveCmd{ 1, 2, 0, false, false, false, false, {}, {} } };
    const CommandResult app_res = dispatcher.dispatch_json( rt, log, to_json( valid_cmd ) );
    assert( app_res.status == CommandStatus::applied );
    assert( app_res.moves_spent == 100 );
    assert( rt.clock().current_turn() == 1 );
    assert( log.dirty_tiles().size() == 1 );
    assert( log.dirty_entities().size() == 1 );

    // 6. Invalid JSON rejected
    assert( dispatcher.dispatch_json( rt, log, "{broken" ).reason_code == "invalid_json" );

    // 7. WorldRuntime-owned CommandDispatcher + ChoiceSession non-blocking roundtrip
    rt.commands().register_handler<UseItemCmd>( handle_use_item );

    WorldCommand use_cmd{
        7, ActorRef::from_character( 3 ), command_authority::player,
        UseItemCmd{ "bandages", {}, world_coord{ 1, 2, 0 }, std::nullopt, false, false }
    };
    const CommandResult step1 = rt.commands().dispatch( rt, log, use_cmd );
    assert( step1.status == CommandStatus::need_choice );
    assert( step1.choice && step1.choice->choice_id == "confirm_use" );

    ChoiceAnswer yes;
    yes.choice_id = "confirm_use";
    yes.confirmed = true;
    use_cmd.choices.push_back( yes );
    const std::optional<WorldCommand> roundtrip = world_command_from_json( to_json( use_cmd ) );
    assert( roundtrip && *roundtrip == use_cmd );

    const CommandResult step2 = rt.commands().dispatch_json( rt, log, to_json( use_cmd ) );
    assert( step2.status == CommandStatus::applied );
    assert( step2.moves_spent == 50 );

    // 7b. Distinguish No (confirmed=false, cancelled=false) vs ESC (cancelled=true) & preserve defaults
    rt.commands().register_handler<WaitCmd>( handle_wait );

    WorldCommand wait_no{
        8, ActorRef::from_character( 3 ), command_authority::player, WaitCmd{ 1 }
    };
    const CommandResult wait_prompt = rt.commands().dispatch( rt, log, wait_no );
    assert( wait_prompt.status == CommandStatus::need_choice );
    assert( wait_prompt.choice && wait_prompt.choice->allow_cancel );

    ChoiceAnswer no_choice;
    no_choice.choice_id = "confirm_continue";
    no_choice.confirmed = false;
    no_choice.cancelled = false;
    wait_no.choices.push_back( no_choice );
    const CommandResult no_res = rt.commands().dispatch( rt, log, wait_no );
    assert( no_res.status == CommandStatus::applied && no_res.moves_spent == 10 );

    WorldCommand wait_esc = wait_no;
    wait_esc.choices.back().cancelled = true;
    const CommandResult esc_res = rt.commands().dispatch( rt, log, wait_esc );
    assert( esc_res.status == CommandStatus::rejected && esc_res.reason_code == "esc_cancelled" );

    WorldCommand wait_defaults = wait_no;
    wait_defaults.choices.back().confirmed = true;
    const CommandResult int_prompt = rt.commands().dispatch( rt, log, wait_defaults );
    assert( int_prompt.status == CommandStatus::need_choice );
    assert( int_prompt.choice && int_prompt.choice->default_int == 7 );
    ChoiceAnswer int_ans;
    int_ans.choice_id = "wait_turns";
    int_ans.confirmed = true;
    int_ans.int_value = 7;
    wait_defaults.choices.push_back( int_ans );
    const CommandResult text_prompt = rt.commands().dispatch( rt, log, wait_defaults );
    assert( text_prompt.status == CommandStatus::need_choice );
    assert( text_prompt.choice && text_prompt.choice->default_text == "rest" );

    // 7c. Multi-prompt FIFO disambiguation for duplicate choice_ids in one pass
    const std::vector<ChoiceOption> dup_opts = {
        ChoiceOption{ "hammer", "hammer", true },
        ChoiceOption{ "knife", "knife", true }
    };
    ChoiceSpec dup_spec = ChoiceSpec::select_one(
                              "crafting::select_tool_component", "Use which tool?", dup_opts, true );
    ChoiceAnswer ans0;
    ans0.choice_id = "crafting::select_tool_component";
    ans0.selected_index = 0;
    ans0.selected_id = "hammer";
    ChoiceAnswer ans1;
    ans1.choice_id = "crafting::select_tool_component";
    ans1.selected_index = 1;
    ans1.selected_id = "knife";
    std::vector<ChoiceAnswer> fifo_answers = { ans0, ans1 };
    ccb::sim::ChoiceSession fifo_session( fifo_answers );
    {
        const ccb::sim::ScopedChoiceSession bind_fifo( rt, &fifo_session );
        const ChoiceAnswer *first = ccb::sim::ChoiceSession::query_active( &rt, dup_spec );
        const ChoiceAnswer *second = ccb::sim::ChoiceSession::query_active( &rt, dup_spec );
        const ChoiceAnswer *third = ccb::sim::ChoiceSession::query_active( &rt, dup_spec );
        assert( first != nullptr && first->selected_id == "hammer" );
        assert( second != nullptr && second->selected_id == "knife" );
        assert( third == nullptr && fifo_session.has_pending_choice() );
    }

    // 8. Extended payload JSON roundtrips
    const std::vector<WorldCommandPayload> extra_payloads = {
        VerticalMoveCmd{ 1, false, false, true, false, world_coord{ 1, 0, 0 }, world_coord{ 5, 6, 1 } },
        DropItemCmd{ "crowbar", 2, std::nullopt },
        EquipItemCmd{ "backpack", true, {}, std::nullopt },
        WieldItemCmd{ "crowbar", std::nullopt },
        CraftRecipeCmd{ "bandages_makeshift", 2 },
        DialogueActionCmd{ 42, 1, 9, false, false },
        InteractTileCmd{ world_coord{ 4, 5, 0 }, "open" },
        DriveVehicleCmd{ "pldrive", 1, -1, 0 },
        PartnerActionCmd{ "swap_with_partner", "p2", -1, {} },
        WaitCmd{ 100 },
        InventoryActivityCmd{ "start", 99, "12", "{\"operation\":\"start\"}" },
    };
    std::uint64_t seq = 20;
    for( const WorldCommandPayload &payload : extra_payloads ) {
        const WorldCommand c{ seq++, ActorRef::from_character( 4 ), command_authority::player, payload };
        std::string err;
        const std::optional<WorldCommand> dec = world_command_from_json( to_json( c ), &err );
        assert( dec.has_value() && *dec == c );
    }
}

} // namespace

int main()
{
    test_json_roundtrips();
    test_dispatcher();
    return 0;
}
