#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "activities/player_activity.h"
#include "cata_catch.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_components.h"
#include "domains/character/character_id.h"
#include "domains/character/player_control.h"
#include "domains/character/player_identity.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_inline.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/dialogue/talker_topic.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_location.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc_entity.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/json_out.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "npc_talk_test_helpers.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/world/choice_session.h"

static const activity_id ACT_TRAIN( "ACT_TRAIN" );

static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_knife_huge( "knife_huge" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_test_apple( "test_apple" );
static const itype_id itype_test_rock( "test_rock" );

static const mission_type_id mission_TEST_MISSION_GENERIC_REWARD( "TEST_MISSION_GENERIC_REWARD" );

static const morale_type morale_haircut( "morale_haircut" );

static const skill_id skill_driving( "driving" );
static const skill_id skill_speech( "speech" );

TEST_CASE( "dialogue_choice_revalidates_and_commits_only_once", "[npc_talk][ownership]" )
{
    clear_avatar();
    clear_map();
    npc &provider = create_test_talker();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    dialogue conversation( get_talker_for( get_avatar() ), get_talker_for( provider ) );
    const talk_topic topic( "TALK_DONE" );
    conversation.gen_responses( topic );
    REQUIRE_FALSE( conversation.responses.empty() );
    const std::uint64_t old_revision = conversation.response_revision();
    conversation.gen_responses( topic );
    const std::uint64_t revision = conversation.response_revision();
    REQUIRE( revision != old_revision );
    int executions = 0;
    bool permitted = true;
    talk_response choice;
    choice.condition = [&]( const const_dialogue & ) {
        rng( 1, 100 );
        return permitted;
    };
    choice.success.next_topic = talk_topic( "TALK_DONE" );
    choice.success.set_effect( talk_effect_fun_t( [&]( dialogue & d ) {
        ++executions;
        CHECK_FALSE( d.select_response( 0, revision ) );
        d.gen_responses( topic );
        CHECK( d.response_revision() == revision );
        CHECK_FALSE( d.select_response( 0, d.response_revision() ) );
        rng( 1, 100 );
    } ) );
    conversation.responses = { choice };
    conversation.response_condition_exists = { true };
    conversation.response_condition_eval = { true };
    const std::string before = gameplay_rng_state();
    conversation.responses.front().deferred_text_condition = []( dialogue & ) {
        return rng( 1, 100 ) > 0;
    };
    conversation.responses.front().create_option_line( conversation, "" );
    CHECK( gameplay_rng_state() == before );
    CHECK_FALSE( conversation.select_response( 9, revision ) );
    CHECK_FALSE( conversation.select_response( 0, old_revision ) );
    dialogue copy( conversation );
    CHECK_FALSE( copy.select_response( 0, revision ) );
    CHECK( gameplay_rng_state() == before );
    CHECK( executions == 0 );

    SECTION( "changed_condition_rejects_without_gameplay_randomness_or_effects" ) {
        permitted = false;
        rng( 1, 100 );
        const std::string before_choice = gameplay_rng_state();
        CHECK_FALSE( conversation.select_response( 0, revision ) );
        CHECK( executions == 0 );
        CHECK( gameplay_rng_state() == before_choice );
    }
    SECTION( "success_cannot_repeat_or_reenter" ) {
        rng( 1, 100 );
        const std::string before_choice = gameplay_rng_state();
        const auto next = conversation.select_response( 0, revision );
        REQUIRE( next );
        CHECK( next->id == "TALK_DONE" );
        CHECK( executions == 1 );
        CHECK( gameplay_rng_state() != before_choice );
        const std::string after = gameplay_rng_state();
        CHECK_FALSE( conversation.select_response( 0, revision ) );
        CHECK( executions == 1 );
        CHECK( gameplay_rng_state() == after );
    }
}

TEST_CASE( "dialogue_opens_native_topics_only_once", "[npc_talk]" )
{
    clear_avatar();
    int topic_queries = 0;
    class counting_talker : public talker_topic
    {
        public:
            explicit counting_talker( int &queries ) : queries_( queries ) {}
            std::vector<std::string> get_topics( bool ) const override {
                ++queries_;
                return {};
            }
        private:
            int &queries_;
    };
    CHECK( ccb::domains::character::talk_to(
               get_avatar(), std::make_unique<counting_talker>( topic_queries ) ) ==
           avatar_talk_to_result::not_started );
    CHECK( topic_queries == 1 );
}

TEST_CASE( "dialogue_choice_rejects_mission_taken_by_another_player",
           "[npc_talk][mission][ownership]" )
{
    clear_avatar();
    clear_map();
    avatar &owner = get_avatar();
    ccb::domains::character::reset_all_missions( owner );
    get_missions().clear_all();
    npc &provider = create_test_talker();
    npc remote;
    remote.bind_world( provider.world() );
    remote.normalize();
    ccb::domains::character::setID( remote,  character_id( 87433 ) );
    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( remote );
        ccb::domains::character::reset_all_missions( owner );
        get_missions().clear_all();
        clear_npcs();
    } );
    mission_type &definition = const_cast<mission_type &>( mission_TEST_MISSION_GENERIC_REWARD.obj() );
    const restore_on_out_of_scope restore_start( definition.start );
    definition.start = []( mission *, Character & ) {};
    mission *task = get_missions().reserve_new( mission_TEST_MISSION_GENERIC_REWARD, provider.getID() );
    provider.chatbin.missions = { task };
    dialogue first( get_talker_for( owner ), get_talker_for( provider ) );
    first.gen_responses( talk_topic( "TALK_MISSION_LIST" ) );
    const auto offered = std::find_if( first.responses.begin(), first.responses.end(),
    [task]( const talk_response & response ) {
        return response.mission_selected_uid == task->get_id();
    } );
    REQUIRE( offered != first.responses.end() );
    const std::size_t index = std::distance( first.responses.begin(), offered );
    dialogue second( get_talker_for( remote ), get_talker_for( provider ) );
    second.actor( true )->select_mission( task );
    mission_dialogue::assign_selected_mission( second );
    REQUIRE( task->get_assigned_player_id() == remote.getID() );
    const std::string before = gameplay_rng_state();
    CHECK_FALSE( first.select_response( index, first.response_revision() ) );
    CHECK( first.actor( true )->selected_mission() == nullptr );
    CHECK( owner.get_active_missions().empty() );
    CHECK( task->get_assigned_player_id() == remote.getID() );
    CHECK( gameplay_rng_state() == before );
}

TEST_CASE( "dialogue_choice_stops_after_participant_removal", "[npc_talk][lifetime]" )
{
    clear_avatar();
    clear_map();
    npc &provider = create_test_talker();
    const character_id provider_id = provider.getID();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    dialogue conversation( get_talker_for( get_avatar() ), get_talker_for( provider ) );
    conversation.gen_responses( talk_topic( "TALK_DONE" ) );
    REQUIRE_FALSE( conversation.responses.empty() );
    talk_response choice;
    choice.success.set_effect( talk_effect_fun_t( [provider_id]( dialogue & ) {
        g->remove_npc( provider_id );
    } ) );
    bool later_effect_ran = false;
    choice.success.set_effect( talk_effect_fun_t( [&]( dialogue & ) {
        later_effect_ran = true;
    } ) );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    bool lua_ran = false;
    choice.lua_response_id = cata::lua_platform::dialogue::register_response_callback(
                                 cata::lua_platform::dialogue::response_callback_origin::platform,
    [&]( dialogue &, const talk_topic & fallback, bool ) {
        lua_ran = true;
        return fallback;
    } );
    const on_out_of_scope clear_callbacks( []() {
        cata::lua_platform::dialogue::clear_response_callbacks();
    } );
#endif
    conversation.responses = { choice };
    conversation.response_condition_exists = { false };
    conversation.response_condition_eval = { true };
    const auto next = conversation.select_response( 0, conversation.response_revision() );
    REQUIRE( next );
    CHECK( next->id == "TALK_DONE" );
    CHECK_FALSE( later_effect_ran );
    CHECK( conversation.actor( true )->get_npc() == nullptr );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    CHECK_FALSE( lua_ran );
#endif
}

TEST_CASE( "dialogue_native_topic_actions_run_once_outside_text_preview",
           "[npc_talk][ownership]" )
{
    clear_avatar();
    clear_map();
    npc &provider = create_test_talker();
    npc remote;
    clear_character( remote );
    ccb::domains::character::setID( remote,  character_id( 87434 ), true );
    remote.setpos( get_map(), tripoint_bub_ms( 26, 25, 0 ) );
    ccb::domains::character::set_underwater( remote,  true );
    remote.metabolism().oxygen = 200;
    const on_out_of_scope cleanup( []() {
        sounds::reset_sounds();
        clear_npcs();
    } );
    avatar &host = get_avatar();
    const int host_oxygen = host.metabolism().oxygen;
    dialogue conversation( get_talker_for( remote ), get_talker_for( provider ) );
    const std::string preview_rng = gameplay_rng_state();
    CHECK_FALSE( conversation.dynamic_line( talk_topic( "TALK_SHOUT" ) ).empty() );
    CHECK( remote.metabolism().oxygen == 200 );
    CHECK( gameplay_rng_state() == preview_rng );
    REQUIRE( conversation.begin_conversation( false, "TALK_SHOUT", true ) ==
             dialogue_start_result::started );
    REQUIRE( conversation.prepare_topic() );
    const int after_shout = remote.metabolism().oxygen;
    CHECK( after_shout == 200 - ccb::domains::character::get_shout_volume( remote ) );
    CHECK( host.metabolism().oxygen == host_oxygen );
    const std::uint64_t revision = conversation.response_revision();
    const std::string after_rng = gameplay_rng_state();
    const std::string line = conversation.prepared_challenge();
    REQUIRE( conversation.prepare_topic() );
    CHECK( remote.metabolism().oxygen == after_shout );
    CHECK( conversation.prepared_challenge() == line );
    CHECK( conversation.response_revision() == revision );
    CHECK( gameplay_rng_state() == after_rng );
    conversation.finish_conversation();
    conversation.finish_conversation();
    CHECK_FALSE( conversation.prepare_topic() );
    CHECK_FALSE( conversation.select_response( 0, revision ) );
    CHECK( remote.metabolism().oxygen == after_shout );
}

TEST_CASE( "dialogue_native_lifecycle_rejects_a_retired_participant",
           "[npc_talk][lifetime]" )
{
    clear_avatar();
    clear_map();
    npc &provider = create_test_talker();
    const character_id provider_id = provider.getID();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    dialogue conversation( get_talker_for( get_avatar() ), get_talker_for( provider ) );
    REQUIRE( conversation.begin_conversation( false, "TALK_TEST_START", true ) ==
             dialogue_start_result::started );
    SECTION( "removal_before_first_snapshot" ) {
        g->remove_npc( provider_id );
        CHECK_FALSE( conversation.prepare_topic() );
    }
    SECTION( "removal_after_preparing_choices" ) {
        REQUIRE( conversation.prepare_topic() );
        const std::uint64_t revision = conversation.response_revision();
        g->remove_npc( provider_id );
        const auto next = conversation.select_response( 0, revision );
        REQUIRE( next );
        CHECK( next->id == "TALK_DONE" );
        CHECK_FALSE( conversation.advance_conversation( *next ) );
    }
    conversation.finish_conversation();
    CHECK( conversation.done );
    CHECK_FALSE( conversation.prepare_topic() );
}

TEST_CASE( "dialogue_npc_services_use_session_character_ownership",
           "[npc_talk][multiplayer]" )
{
    clear_avatar();
    clear_map();
    npc &provider = create_test_talker();
    npc &remote = create_test_talker();
    remote.identity().name = "Remote Player";
    remote.setpos( get_map(), tripoint_bub_ms( 26, 25, 0 ) );

    const on_out_of_scope cleanup( [&]() {
        ccb::domains::character::reset_all_missions( remote );
        ccb::domains::character::reset_all_missions( get_avatar() );
        clear_npcs();
    } );

    avatar &host = get_avatar();
    host.identity().cash = 1000;
    remote.identity().cash = 2000;
    provider.op_of_u.owed = 50000;
    provider.opinion_of( remote.getID() ).owed = 50000;

    SECTION( "radio_contact_discovery_belongs_to_the_speaker_and_survives_save" ) {
        dialogue remote_d( get_talker_for( remote ), get_talker_for( provider ) );
        const JsonValue definition = json_loader::from_string(
                                         R"({"effect":"npc_make_radio_representative"})" );
        const talk_effect_t learn_contact( definition.get_object(), "effect", "test" );
        learn_contact.apply( remote_d );

        CHECK( provider.faction_representative );
        CHECK( remote.identity().faction_representatives.count( provider.getID() ) == 1 );
        CHECK( host.identity().faction_representatives.count( provider.getID() ) == 0 );

        std::ostringstream encoded;
        JsonOut out( encoded );
        remote.serialize( out );
        npc restored;
        restored.bind_world( &g->runtime() );
        restored.deserialize( json_loader::from_string( encoded.str() ).get_object() );
        CHECK( restored.identity().faction_representatives == remote.identity().faction_representatives );
    }

    SECTION( "session_training_selection_and_remote_paid_or_reward_training" ) {
        provider.set_skill_level( skill_driving, 5 );
        provider.set_knowledge_level( skill_driving, 5 );
        provider.set_skill_level( skill_speech, 5 );
        provider.set_knowledge_level( skill_speech, 5 );
        host.set_skill_level( skill_driving, 0 );
        host.set_knowledge_level( skill_driving, 0 );
        host.set_skill_level( skill_speech, 0 );
        host.set_knowledge_level( skill_speech, 0 );
        remote.set_skill_level( skill_driving, 0 );
        remote.set_knowledge_level( skill_driving, 0 );
        remote.set_skill_level( skill_speech, 0 );
        remote.set_knowledge_level( skill_speech, 0 );

        dialogue remote_d( get_talker_for( remote ), get_talker_for( provider ) );
        dialogue host_d( get_talker_for( host ), get_talker_for( provider ) );

        remote_d.actor( true )->store_chosen_training(
            skill_driving, matype_id(), spell_id(), proficiency_id() );
        host_d.actor( true )->store_chosen_training(
            skill_speech, matype_id(), spell_id(), proficiency_id() );

        CHECK( remote_d.const_actor( true )->chosen_training_skill() == skill_driving );
        CHECK( host_d.const_actor( true )->chosen_training_skill() == skill_speech );

        const int host_owed_before = provider.op_of_u.owed;
        const int remote_owed_before = provider.opinion_of( remote.getID() ).owed;

        talk_effect_t train_effect;
        train_effect.set_effect( &talk_function::start_training );
        train_effect.apply( remote_d );

        CHECK( provider.op_of_u.owed == host_owed_before );
        CHECK( provider.opinion_of( remote.getID() ).owed < remote_owed_before );
        CHECK( remote.mind().activity.id() == ACT_TRAIN );
        CHECK_FALSE( host.mind().activity.id() == ACT_TRAIN );

        remote.cancel_activity();
        provider.cancel_activity();

        mission *reward_miss = get_missions().reserve_new(
                                   mission_TEST_MISSION_GENERIC_REWARD,
                                   provider.getID() );
        REQUIRE( reward_miss != nullptr );
        provider.chatbin.missions.push_back( reward_miss );
        remote_d.actor( true )->select_mission( reward_miss );
        mission_dialogue::assign_selected_mission( remote_d );
        remote.i_add( item( itype_test_rock ) );
        REQUIRE( reward_miss->is_complete( provider.getID(), remote ) );

        const int remote_owed_after_paid = provider.opinion_of( remote.getID() ).owed;
        remote_d.actor( true )->store_chosen_training(
            skill_speech, matype_id(), spell_id(), proficiency_id() );
        train_effect.apply( remote_d );

        CHECK( provider.opinion_of( remote.getID() ).owed == remote_owed_after_paid );
        CHECK( provider.chatbin.missions_assigned.empty() );
        CHECK( remote.mind().activity.id() == ACT_TRAIN );
    }

    SECTION( "remote_mission_reward_credits_remote_debt_without_host_ui" ) {
        mission *miss = get_missions().reserve_new(
                            mission_TEST_MISSION_GENERIC_REWARD,
                            provider.getID() );
        REQUIRE( miss != nullptr );
        provider.chatbin.missions.push_back( miss );
        dialogue remote_d( get_talker_for( remote ), get_talker_for( provider ) );
        remote_d.actor( true )->select_mission( miss );
        mission_dialogue::assign_selected_mission( remote_d );

        const int host_owed_before = provider.op_of_u.owed;
        const int remote_owed_before = provider.opinion_of( remote.getID() ).owed;

        talk_effect_t reward_effect;
        reward_effect.set_effect( &talk_function::mission_reward );
        reward_effect.apply( remote_d );

        CHECK( miss->generic_reward_claimed() );
        CHECK( provider.op_of_u.owed == host_owed_before );
        CHECK( provider.opinion_of( remote.getID() ).owed ==
               remote_owed_before + miss->get_value() );
    }

    SECTION( "remote_offer_can_take_only_the_speakers_item" ) {
        const player_control control = g->player_controls().claim(
                                           player_id( std::string( 32, 'c' ) ), remote );
        REQUIRE( control.get() == &remote );
        provider.setpos( get_map(), remote.pos_bub() + tripoint::west );
        ccb::domains::character::clear_worn( provider );
        REQUIRE( provider.wear_item( item( itype_debug_backpack ), false ) );
        host.set_wielded_item( item( itype_knife_huge ) );
        item_location offered = host.get_wielded_item();
        REQUIRE( offered );
        talker_npc receiver( &provider );
        receiver.bind_interlocutor( remote.getID(), &remote );
        CHECK( receiver.give_item_to( offered, false ) ==
               _( "You are not carrying that item." ) );
        CHECK( offered.held_by( host ) );
        CHECK( host.is_wielding( *offered ) );

        remote.set_wielded_item( item( itype_rock ) );
        const item_location remote_offer = remote.get_wielded_item();
        const int before = provider.amount_of( itype_rock );
        CHECK( receiver.give_item_to( remote_offer, false ) ==
               provider.chat_snippets().snip_give_carry.translated() );
        CHECK_FALSE( remote_offer );
        CHECK( provider.amount_of( itype_rock ) == before + 1 );
        CHECK( offered.held_by( host ) );

        provider.set_hunger( 100 );
        const int host_trust = provider.op_of_u.trust;
        const int remote_trust = provider.opinion_of( remote.getID() ).trust;
        remote.set_wielded_item( item( itype_test_apple ) );
        const item_location food = remote.get_wielded_item();
        CHECK( receiver.give_item_to( food, true ) ==
               provider.chat_snippets().snip_consume_eat.translated() );
        CHECK_FALSE( food );
        CHECK( provider.opinion_of( remote.getID() ).trust > remote_trust );
        CHECK( provider.op_of_u.trust == host_trust );

        provider.remove_weapon();
        remote.set_wielded_item( item( itype_knife_huge ) );
        const item_location weapon = remote.get_wielded_item();
        CHECK( receiver.give_item_to( weapon, true ) ==
               provider.chat_snippets().snip_give_wield.translated() );
        CHECK_FALSE( weapon );
        REQUIRE( provider.get_wielded_item() );
        CHECK( provider.get_wielded_item()->typeId() == itype_knife_huge );
    }

    SECTION( "remote_buy_from_follow_and_services_target_remote_character" ) {
        dialogue remote_d( get_talker_for( remote ), get_talker_for( provider ) );

        const int host_owed_before = provider.op_of_u.owed;
        const int remote_owed_before = provider.opinion_of( remote.getID() ).owed;
        CHECK( remote_d.actor( true )->buy_from( 1500 ) );
        CHECK( provider.op_of_u.owed == host_owed_before );
        CHECK( provider.opinion_of( remote.getID() ).owed == remote_owed_before - 1500 );

        provider.identity().cash = 750;
        const int host_cash_before = host.identity().cash;
        const int remote_cash_before = remote.identity().cash;
        CHECK( remote_d.actor( true )->enslave_mind() );
        CHECK( host.identity().cash == host_cash_before );
        CHECK( remote.identity().cash == remote_cash_before + 750 );
        CHECK( provider.identity().cash == 0 );

        talk_effect_t haircut_effect;
        haircut_effect.set_effect( &talk_function::buy_haircut );
        haircut_effect.apply( remote_d );
        CHECK( remote.has_morale( morale_haircut ) > 0 );
        CHECK( host.has_morale( morale_haircut ) == 0 );

        remote.wield( remote.i_add( item( itype_knife_huge ) ) );
        host.wield( host.i_add( item( itype_knife_huge ) ) );
        REQUIRE( remote.is_armed() );
        REQUIRE( host.is_armed() );
        talk_effect_t drop_weap_effect;
        drop_weap_effect.set_effect( &talk_function::player_weapon_drop );
        drop_weap_effect.apply( remote_d );
        CHECK_FALSE( remote.is_armed() );
        CHECK( host.is_armed() );
    }
}

TEST_CASE( "npc_dialogue_special_talk_actions_via_choice_spec", "[npc_talk][dialogue]" )
{
    clear_avatar();
    clear_map();
    npc &partner = create_test_talker();
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    avatar &you = get_avatar();
    const auto run_sequence = [&]( const bool is_computer, const std::string & remote_name,
    const std::vector<std::string> &inputs ) {
        std::vector<std::string> visited;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
        g->runtime(), [&]( const ccb::protocol::ChoiceSpec & spec ) {
            const std::size_t step = visited.size();
            visited.push_back( spec.choice_id );
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( step < inputs.size() ) {
                ans.confirmed = true;
                ans.selected_id = inputs[step];
            } else {
                ans.cancelled = true;
            }
            return ans;
        } );
        const avatar_talk_to_result res =
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return ccb::domains::character::talk_to(
                       you, get_talker_for( partner ), !remote_name.empty(), is_computer,
                       false, "TALK_DONE", remote_name, true );
        } );
        CHECK( res == avatar_talk_to_result::completed );
        return visited;
    };
    const std::vector<std::string> all_inputs = {
        "special::LOOK_AT", "special::SIZE_UP_STATS", "special::ASSESS_PERSONALITY",
        "special::CHECK_OPINION", "special::YELL"
    };
    const std::vector<std::string> all_expected = {
        "dialogue::topic::TALK_DONE::0", "dialogue::topic::TALK_LOOK_AT::1",
        "dialogue::topic::TALK_SIZE_UP::2", "dialogue::topic::TALK_ASSESS_PERSON::3",
        "dialogue::topic::TALK_OPINION::4", "dialogue::topic::TALK_SHOUT::5"
    };
    CHECK( run_sequence( false, "", all_inputs ) == all_expected );
    const std::vector<std::string> comp_expected = {
        "dialogue::topic::TALK_DONE::0", "dialogue::topic::TALK_DONE::1"
    };
    CHECK( run_sequence( true, "", { "special::LOOK_AT" } ) == comp_expected );
    const std::vector<std::string> remote_inputs = { "special::LOOK_AT", "special::CHECK_OPINION" };
    const std::vector<std::string> remote_expected = {
        "dialogue::topic::TALK_DONE::0", "dialogue::topic::TALK_DONE::1",
        "dialogue::topic::TALK_OPINION::2"
    };
    CHECK( run_sequence( false, "intercom", remote_inputs ) == remote_expected );
}

TEST_CASE( "dialogue_choice_flags_and_special_id_helpers_propagate", "[npc_talk][dialogue]" )
{
    namespace dc = ccb::domains::dialogue_choice;
    CHECK( dc::parse_special_choice_id( dc::make_special_choice_id( "LOOK_AT" ) ) == "LOOK_AT" );
    CHECK( dc::parse_special_choice_id( dc::make_special_choice_id( "SIZE_UP_STATS" ) ) ==
           "SIZE_UP_STATS" );
    CHECK( dc::parse_special_choice_id( dc::make_special_choice_id( "ASSESS_PERSONALITY" ) ) ==
           "ASSESS_PERSONALITY" );
    CHECK( dc::parse_special_choice_id( dc::make_special_choice_id( "YELL" ) ) == "YELL" );
    CHECK( dc::parse_special_choice_id( dc::make_special_choice_id( "CHECK_OPINION" ) ) ==
           "CHECK_OPINION" );
    CHECK_FALSE( dc::parse_special_choice_id( "special::" ).has_value() );
    CHECK_FALSE( dc::parse_special_choice_id( "special::UNKNOWN" ).has_value() );
    CHECK_FALSE( dc::parse_special_choice_id( "0" ).has_value() );

    const dc::ui_flags flags = dc::decode_ui_flags( dc::encode_ui_flags( { true, false, true } ) );
    CHECK( flags.is_computer );
    CHECK_FALSE( flags.is_not_conversation );
    CHECK( flags.is_remote );

    dialogue setup_d;
    npc &partner = prep_test( setup_d );
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    avatar &you = get_avatar();
    std::string seen_flags;
    const ccb::sim::ScopedInteractiveChoiceHandler handler(
    g->runtime(), [&]( const ccb::protocol::ChoiceSpec & spec ) {
        seen_flags = spec.default_text;
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        ans.cancelled = true;
        return ans;
    } );
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        return ccb::domains::character::talk_to(
                   you, get_talker_for( partner ), true, true, true, "TALK_DONE", "intercom", true );
    } );
    const dc::ui_flags decoded = dc::decode_ui_flags( seen_flags );
    CHECK( decoded.is_computer );
    CHECK( decoded.is_not_conversation );
    CHECK( decoded.is_remote );
}

TEST_CASE( "npc_talk_creature_select_menu_includes_option_locations", "[npc_talk][dialogue]" )
{
    clear_avatar();
    clear_map();
    npc &first = spawn_npc( point_bub_ms( 25, 25 ), "test_talker" );
    npc &second = spawn_npc( point_bub_ms( 27, 25 ), "test_talker" );
    first.identity().name = "First Talker";
    second.identity().name = "Second Talker";
    const on_out_of_scope cleanup( []() {
        clear_npcs();
    } );
    map &here = get_map();
    avatar &you = get_avatar();
    you.setpos( here, tripoint_bub_ms( 26, 24, 0 ) );
    ccb::domains::maps::build_map_cache( here, 0 );

    std::vector<ccb::protocol::ChoiceOption> captured_options;
    bool saw_creature_select = false;
    const ccb::sim::ScopedInteractiveChoiceHandler handler(
    g->runtime(), [&]( const ccb::protocol::ChoiceSpec & spec ) {
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        if( spec.choice_id == "npctalk::game_chat" ) {
            ans.confirmed = true;
            ans.selected_index = 0;
            ans.selected_id = "1";
            return ans;
        }
        if( spec.choice_id == "npctalk::creature_select_menu" ) {
            saw_creature_select = true;
            captured_options = spec.options;
        }
        ans.cancelled = true;
        return ans;
    } );

    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        ccb::domains::game::chat( g->runtime() );
    } );

    REQUIRE( saw_creature_select );
    REQUIRE( captured_options.size() == 2 );
    const tripoint_abs_ms pos1 = first.pos_abs();
    const tripoint_abs_ms pos2 = second.pos_abs();
    const ccb::protocol::world_coord wc1{ pos1.x(), pos1.y(), pos1.z() };
    const ccb::protocol::world_coord wc2{ pos2.x(), pos2.y(), pos2.z() };
    bool found_first = false;
    bool found_second = false;
    for( const ccb::protocol::ChoiceOption &opt : captured_options ) {
        REQUIRE( opt.location.has_value() );
        if( opt.label.find( "First Talker" ) != std::string::npos ) {
            CHECK( *opt.location == wc1 );
            found_first = true;
        } else if( opt.label.find( "Second Talker" ) != std::string::npos ) {
            CHECK( *opt.location == wc2 );
            found_second = true;
        }
    }
    CHECK( found_first );
    CHECK( found_second );
}
