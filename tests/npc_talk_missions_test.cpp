#include "npc_talk_test_helpers.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/dialogue/dialogue_internal.h"
#include "sim/world/choice_session.h"

static const mission_type_id mission_TEST_MISSION_FIND_ITEM( "TEST_MISSION_FIND_ITEM" );
static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );

static const mtype_id mon_zombie( "mon_zombie" );

static const skill_id skill_driving( "driving" );

TEST_CASE( "competing_dialogue_mission_assignment_and_unauthorized_selection_are_rejected",
           "[npc_talk][mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    npc &other_npc = create_test_talker();
    npc &remote = spawn_npc( point_bub_ms( 26, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );

    mission_type &reward_def = const_cast<mission_type &>(
                                   mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_follow_up( reward_def.follow_up );
    reward_def.follow_up = mission_TEST_MISSION_FIND_ITEM;

    mission *contested = get_missions().reserve_new(
                             mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
    mission *foreign_npc_mission = get_missions().reserve_new(
                                       mission_TEST_MISSION_FIND_ITEM, other_npc.getID() );
    REQUIRE( contested != nullptr );
    REQUIRE( foreign_npc_mission != nullptr );
    provider.chatbin.missions = { contested };
    other_npc.chatbin.missions = { foreign_npc_mission };

    dialogue host_dialogue( get_talker_for( host ), get_talker_for( provider ) );
    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
    host_dialogue.actor( true )->select_mission( contested );
    remote_dialogue.actor( true )->select_mission( contested );
    CHECK( host_dialogue.const_actor( true )->selected_mission() == contested );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == contested );

    remote_dialogue.actor( true )->select_mission( foreign_npc_mission );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );
    remote_dialogue.actor( true )->select_mission( contested );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == contested );

    talk_effect_t assign_effect(
        json_loader::from_string( R"({"effect":"assign_mission"})" ).get_object(),
        "effect", "test" );
    assign_effect.apply( host_dialogue );
    CHECK( contested->get_assigned_player_id() == host.getID() );
    CHECK( provider.chatbin.missions.empty() );
    CHECK( provider.chatbin.missions_assigned == std::vector<mission *> { contested } );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );

    assign_effect.apply( remote_dialogue );
    CHECK( contested->get_assigned_player_id() == host.getID() );
    CHECK( remote.get_active_missions().empty() );

    remote_dialogue.actor( true )->select_mission( contested );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );

    talk_effect_t clear_effect(
        json_loader::from_string( R"({"effect":"clear_mission"})" ).get_object(),
        "effect", "test" );
    talk_effect_t success_effect(
        json_loader::from_string( R"({"effect":"mission_success"})" ).get_object(),
        "effect", "test" );
    talk_effect_t fail_effect(
        json_loader::from_string( R"({"effect":"mission_failure"})" ).get_object(),
        "effect", "test" );

    // Remote cannot succeed, fail, or clear host's assigned mission.
    success_effect.apply( remote_dialogue );
    fail_effect.apply( remote_dialogue );
    clear_effect.apply( remote_dialogue );
    CHECK( contested->in_progress() );
    CHECK( provider.chatbin.missions_assigned == std::vector<mission *> { contested } );

    // Host succeeding twice only grants opinion/wrap_up once, and clear only spawns follow-up once.
    success_effect.apply( host_dialogue );
    CHECK( contested->has_succeeded() );
    const int value_after_first_success = provider.opinion_of( host.getID() ).value;
    success_effect.apply( host_dialogue );
    fail_effect.apply( host_dialogue );
    CHECK( provider.opinion_of( host.getID() ).value == value_after_first_success );
    CHECK_FALSE( contested->has_failed() );

    clear_effect.apply( host_dialogue );
    CHECK( provider.chatbin.missions_assigned.empty() );
    REQUIRE( provider.chatbin.missions.size() == 1 );
    CHECK( provider.chatbin.missions.front()->mission_id() == mission_TEST_MISSION_FIND_ITEM );
    clear_effect.apply( host_dialogue );
    CHECK( provider.chatbin.missions.size() == 1 );
}

TEST_CASE( "mission_dialogue_callbacks_survive_mission_replacement_and_actor_retirement",
           "[npc_talk][mission][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    npc &remote = spawn_npc( point_bub_ms( 26, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        get_missions().clear_all();
        clear_npcs();
    } );

    mission_type &reward_def = const_cast<mission_type &>(
                                   mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_start( reward_def.start );

    SECTION( "same_uid_replacement_rejects_stale_session_selection" ) {
        mission *original = get_missions().reserve_new(
                                mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
        REQUIRE( original != nullptr );
        const int uid = original->get_id();
        const std::size_t original_gen = original->identity_generation();
        provider.chatbin.missions = { original };

        dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
        remote_dialogue.actor( true )->select_mission( original );
        REQUIRE( remote_dialogue.const_actor( true )->selected_mission() == original );

        mission replacement = *original;
        get_missions().add_existing( replacement );
        mission *replaced_ptr = get_missions().find( uid, true );
        REQUIRE( replaced_ptr != nullptr );
        CHECK( replaced_ptr->identity_generation() != original_gen );
        CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );

        talk_effect_t assign_effect(
            json_loader::from_string( R"({"effect":"assign_mission"})" ).get_object(),
            "effect", "test" );
        assign_effect.apply( remote_dialogue );
        CHECK_FALSE( replaced_ptr->is_assigned() );
    }

    SECTION( "start_callback_replacing_mission_or_retiring_character_does_not_corrupt_chatbin" ) {
        bool retire_remote_in_callback = false;
        SECTION( "callback_replaces_mission" ) {}
        SECTION( "callback_retires_remote" ) {
            retire_remote_in_callback = true;
        }
        std::optional<mission> unassigned_snapshot;
        reward_def.start = [&]( mission * task, Character & who ) {
            if( retire_remote_in_callback ) {
                if( npc *npc_who = who.as_npc() ) {
                    g->remove_npc( npc_who->getID() );
                }
            } else {
                REQUIRE( unassigned_snapshot );
                ccb::domains::character::remove_active_mission( who,  *task );
                get_missions().add_existing( *unassigned_snapshot );
                provider.chatbin.missions = { get_missions().find( unassigned_snapshot->get_id(), true ) };
            }
        };

        mission *task = get_missions().reserve_new(
                            mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
        REQUIRE( task != nullptr );
        const int uid = task->get_id();
        unassigned_snapshot = *task;
        provider.chatbin.missions = { task };

        dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
        remote_dialogue.actor( true )->select_mission( task );

        talk_effect_t assign_effect(
            json_loader::from_string( R"({"effect":"assign_mission"})" ).get_object(),
            "effect", "test" );
        assign_effect.apply( remote_dialogue );

        if( !retire_remote_in_callback ) {
            REQUIRE( provider.chatbin.missions.size() == 1 );
            CHECK( provider.chatbin.missions.front() == get_missions().find( uid, true ) );
            CHECK( provider.chatbin.missions_assigned.empty() );
            CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );
            mission *after = get_missions().find( uid, true );
            REQUIRE( after != nullptr );
            CHECK_FALSE( after->has_succeeded() );
            CHECK_FALSE( after->is_assigned() );
        } else {
            CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );
        }
    }
}

TEST_CASE( "native_talk_effects_and_lua_dialogue_context_share_session_mission_semantics",
           "[npc_talk][mission][lua][multiplayer]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    ccb::domains::character::reset_all_missions( host );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    npc &remote = spawn_npc( point_bub_ms( 26, 25 ), "test_talker" );
    clear_character( remote, true );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( host );
        ccb::domains::character::reset_all_missions( remote );
        get_missions().clear_all();
        clear_npcs();
    } );

    dialogue remote_dialogue( get_talker_for( remote ), get_talker_for( provider ) );
    talk_effect_t add_effect;
    add_effect.set_effect( talk_effect_fun_t(
                               dialogue_action::offer_mission( str_or_var( "TEST_MISSION_GENERIC_REWARD" ) ) ) );
    add_effect.apply( remote_dialogue );
    REQUIRE( remote.get_active_missions().size() == 1 );
    CHECK( host.get_active_missions().empty() );
    mission *added = remote.get_active_missions().front();
    REQUIRE( added != nullptr );
    CHECK( added->get_assigned_player_id() == remote.getID() );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == added );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    sol::state lua;
    const cata::lua_platform::game_handle_runtime_owner_ptr runtime_owner =
        cata::lua_platform::make_game_handle_runtime_owner();
    const cata::lua_platform::game_handle_runtime runtime_identity( runtime_owner, 991 );
    cata::lua_platform::runtime_world_ready( true );
    const std::size_t world_generation = cata::lua_platform::runtime_world_generation();
    cata::lua_platform::dialogue::begin_session(
        remote_dialogue, runtime_identity, world_generation );
    const cata::lua_platform::dialogue::dialogue_session_ptr session =
        cata::lua_platform::dialogue::session_for(
            remote_dialogue, "TALK_TEST", runtime_identity, world_generation );
    REQUIRE( session != nullptr );
    cata::lua_platform::dialogue::context lua_ctx(
        lua.lua_state(), remote_dialogue, "TALK_TEST", true,
        "stale", {}, session, runtime_identity, world_generation, true );
    REQUIRE( lua_ctx.valid() );

    const int remote_value_before = provider.opinion_of( remote.getID() ).value;
    const int host_value_before = provider.opinion_of( host.getID() ).value;
    lua_ctx.succeed_selected_mission();
    CHECK( added->has_succeeded() );
    CHECK( provider.opinion_of( remote.getID() ).value > remote_value_before );
    CHECK( provider.opinion_of( host.getID() ).value == host_value_before );

    lua_ctx.clear_selected_mission();
    CHECK( provider.chatbin.missions_assigned.empty() );
    CHECK( remote_dialogue.const_actor( true )->selected_mission() == nullptr );
    mission *failed = get_missions().reserve_new(
                          mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
    provider.chatbin.missions.push_back( failed );
    remote_dialogue.actor( true )->select_mission( failed );
    mission_dialogue::assign_selected_mission( remote_dialogue );
    lua_ctx.fail_selected_mission();
    CHECK( failed->has_failed() );
    CHECK( failed->get_assigned_player_id() == remote.getID() );
    cata::lua_platform::dialogue::end_session( remote_dialogue );
    CHECK_FALSE( lua_ctx.valid() );
#endif
}


TEST_CASE( "mission_phase_removal_stops_the_outer_dialogue_effect_chain",
           "[npc_talk][mission][lifetime]" )
{
    clear_avatar();
    clear_map();
    avatar &owner = get_avatar();
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    const character_id provider_id = provider.getID();
    const npc_lifetime reference = g->npc_lifetimes().track_active( provider );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( owner );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_start( definition.start );
    const restore_on_out_of_scope restore_end( definition.end );
    const restore_on_out_of_scope restore_fail( definition.fail );
    const auto remove_provider = [provider_id]( mission *, Character & ) {
        g->remove_npc( provider_id );
    };
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD, provider_id );
    provider.chatbin.missions = { task };
    dialogue conversation( get_talker_for( owner ), get_talker_for( provider ) );
    conversation.actor( true )->select_mission( task );
    talk_effect_t effect;
    SECTION( "assign_start_removes_provider" ) {
        definition.start = remove_provider;
        effect.set_effect( &talk_function::assign_mission );
    }
    SECTION( "add_mission_start_removes_provider" ) {
        definition.start = remove_provider;
        effect.set_effect( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::add_mission_for_dialogue( d, mission_TEST_MISSION_GENERIC_REWARD );
        } ) );
    }
    SECTION( "finish_end_removes_provider" ) {
        mission_dialogue::assign_selected_mission( conversation );
        definition.end = remove_provider;
        effect.set_effect( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::finish_mission_by_type_for_dialogue(
                d, mission_TEST_MISSION_GENERIC_REWARD, true, -1 );
        } ) );
    }
    SECTION( "finish_fail_removes_provider" ) {
        mission_dialogue::assign_selected_mission( conversation );
        definition.fail = remove_provider;
        effect.set_effect( talk_effect_fun_t( []( dialogue & d ) {
            mission_dialogue::finish_mission_by_type_for_dialogue(
                d, mission_TEST_MISSION_GENERIC_REWARD, false, -1 );
        } ) );
    }
    bool later_effect_ran = false;
    effect.set_effect( talk_effect_fun_t( [&]( dialogue & ) {
        later_effect_ran = true;
    } ) );
    CHECK( effect.apply( conversation ).id == "TALK_DONE" );
    CHECK_FALSE( later_effect_ran );
    CHECK( reference.resolve( g->npc_lifetimes() ) == nullptr );
    CHECK( conversation.actor( true )->get_npc() == nullptr );
    CHECK( conversation.const_actor( true )->selected_mission() == nullptr );
    const_dialogue copied( static_cast<const const_dialogue &>( conversation ) );
    CHECK( copied.const_actor( true )->selected_mission() == nullptr );
}

TEST_CASE( "mission_dialogue_rejects_freed_objects_and_same_id_substitutes",
           "[npc_talk][mission][lifetime]" )
{
    clear_avatar();
    clear_map();
    get_missions().clear_all();
    npc &provider = create_test_talker();
    const on_out_of_scope cleanup( []() {
        get_missions().clear_all();
        clear_npcs();
    } );
    auto speaker = std::make_unique<npc>();
    speaker->normalize();
    ccb::domains::character::setID( *( speaker ),  get_avatar().getID() );
    dialogue conversation( get_talker_for( *speaker ), get_talker_for( provider ) );
    CHECK( mission_dialogue::resolve_dialogue_character( conversation ) == speaker.get() );
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
    provider.chatbin.missions = { task };
    conversation.actor( true )->select_mission( task );
    REQUIRE( conversation.const_actor( true )->selected_mission() == task );
    const int uid = task->get_id();
    REQUIRE( get_missions().remove_unassigned( uid ) );
    CHECK_FALSE( mission_dialogue::identify_mission( task ).is_set() );
    CHECK( conversation.const_actor( true )->selected_mission() == nullptr );
    CHECK( conversation.const_actor( true )->available_missions().empty() );
    CHECK( mission::to_uid_vector( provider.world(), provider.chatbin.missions ).empty() );
    speaker = nullptr;
    CHECK( mission_dialogue::resolve_dialogue_character( conversation ) == nullptr );
    const_dialogue copied( static_cast<const const_dialogue &>( conversation ) );
    CHECK( mission_dialogue::resolve_dialogue_character( copied ) == nullptr );
    CHECK( copied.const_actor( true )->selected_mission() == nullptr );
    CHECK_FALSE( mission_dialogue::participants_live( copied ) );
}

TEST_CASE( "dialogue_training_uses_its_selected_reward_and_preserves_paid_training",
           "[npc_talk][mission][training]" )
{
    clear_avatar();
    clear_map();
    avatar &owner = get_avatar();
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    npc &teacher = create_test_talker();
    const on_out_of_scope cleanup( [&]() {
        owner.mind().activity.set_to_null();
        ccb::domains::character::reset_all_missions( owner );
        get_missions().clear_all();
        clear_npcs();
    } );
    teacher.chatbin.skill = skill_driving;
    teacher.set_skill_level( skill_driving, 4 );
    owner.set_skill_level( skill_driving, 0 );
    teacher.op_of_u.owed = 1000000;
    mission *reward = get_missions().reserve_new(
                          mission_TEST_MISSION_GENERIC_REWARD, teacher.getID() );
    reward->assign( owner );
    reward->wrap_up( owner );
    REQUIRE( reward->has_succeeded() );
    teacher.chatbin.missions_assigned = { reward };
    // A shared legacy selection must not silently turn ordinary training free.
    teacher.chatbin.mission_selected = reward;
    dialogue conversation( get_talker_for( owner ), get_talker_for( teacher ) );
    bool use_reward = false;
    SECTION( "selected_reward_does_not_charge_credit" ) {
        use_reward = true;
        conversation.actor( true )->select_mission( reward );
    }
    SECTION( "no_session_reward_uses_normal_payment" ) {}
    talk_effect_t start;
    start.set_effect( &talk_function::start_training );
    start.apply( conversation );
    CHECK( static_cast<bool>( owner.mind().activity ) );
    CHECK( static_cast<bool>( teacher.mind().activity ) );
    if( use_reward ) {
        CHECK( teacher.op_of_u.owed == 1000000 );
        CHECK( teacher.chatbin.missions_assigned.empty() );
        CHECK( conversation.const_actor( true )->selected_mission() == nullptr );
    } else {
        CHECK( teacher.op_of_u.owed < 1000000 );
        CHECK( teacher.chatbin.missions_assigned == std::vector<mission *> { reward } );
    }
}


TEST_CASE( "dialogue_total_kills_belongs_to_its_speaker", "[npc_talk][multiplayer][kills]" )
{
    clear_avatar();
    clear_map();
    avatar &host = get_avatar();
    npc &speaker = create_test_talker();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    ccb::domains::character::get_kill_statistics( host ).reset( { { mon_zombie, 9 } }, {} );
    ccb::domains::character::get_kill_statistics( speaker ).reset( { { mon_zombie, 2 } }, {} );
    std::string local_text = "<total_kills>";
    std::string remote_text = "<total_kills>";
    parse_tags( local_text, host, speaker );
    parse_tags( remote_text, speaker, host );
    CHECK( local_text == "9" );
    CHECK( remote_text == "2" );
}

TEST_CASE( "npc_notify_or_popup_uses_notice_choice_when_interactive", "[npc_talk][popup]" )
{
    clear_avatar();
    avatar &host = get_avatar();
    REQUIRE( host.world() != nullptr );

    std::vector<ccb::protocol::ChoiceSpec> seen;
    {
        ccb::sim::ScopedInteractiveChoiceHandler bind(
            *host.world(),
        [&seen]( const ccb::protocol::ChoiceSpec & spec ) {
            seen.push_back( spec );
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            ans.confirmed = true;
            return ans;
        },
        false );
        ccb::internal::dialogue_split::notify_or_popup_dialogue(
            host.world(), "npctalk::receive_item", "Smokes gives you 25 Merch.", PF_GET_KEY );
        ccb::internal::dialogue_split::notify_or_popup_funcs(
            host.world(), "npctalk_funcs::give_equipment", "No equipment to give." );
    }
    REQUIRE( seen.size() == 2 );
    CHECK( seen[0].kind == ccb::protocol::ChoiceKind::notice );
    CHECK( seen[0].choice_id == "npctalk::receive_item" );
    CHECK( seen[0].prompt_fallback == "Smokes gives you 25 Merch." );
    CHECK( seen[0].default_int == static_cast<int>( PF_GET_KEY ) );
    CHECK( seen[1].kind == ccb::protocol::ChoiceKind::notice );
    CHECK( seen[1].choice_id == "npctalk_funcs::give_equipment" );
    CHECK( seen[1].prompt_fallback == "No equipment to give." );
    CHECK_FALSE( seen[1].default_int.has_value() );

    ccb::sim::messages::clear( host.world() );
    ccb::internal::dialogue_split::notify_or_popup_dialogue(
        host.world(), "npctalk::receive_item", "Fallback dialogue msg.", PF_NONE );
    ccb::internal::dialogue_split::notify_or_popup_funcs(
        host.world(), "npctalk_funcs::give_equipment", "Fallback funcs msg." );
    std::string combined;
    for( const auto &msg : ccb::sim::messages::recent( host.world(), 10 ) ) {
        combined += msg.second + "\n";
    }
    CHECK( combined.find( "Fallback dialogue msg." ) != std::string::npos );
    CHECK( combined.find( "Fallback funcs msg." ) != std::string::npos );
}

