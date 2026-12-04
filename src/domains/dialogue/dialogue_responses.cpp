#include "dialogue_internal.h"
#include "domains/character/char_health_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "rng.h"

static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const efftype_id effect_narcosis( "narcosis" );
static const skill_id skill_firstaid( "firstaid" );
static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
static const trait_id trait_PROF_CHURL( "PROF_CHURL" );

using namespace ccb::internal::dialogue_split;

std::string dialogue::dynamic_line( const talk_topic &the_topic )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
    bool native_line = false;
    return make_dynamic_line( the_topic, native_line );
}

namespace
{

std::string make_native_dynamic_line( dialogue &d, const std::string &topic )
{
    if( topic == "TALK_NPC_NOFACE" ) {
        return string_format( _( "&%s stays silent." ), d.actor( true )->disp_name() );
    }
    if( topic == "TALK_NOFACE" ) {
        return _( "&You can't talk without your face." );
    }
    if( topic == "TALK_DEAF" ) {
        return _( "&You are deaf and can't talk." );
    }
    if( topic == "TALK_DEAF_ANGRY" ) {
        return string_format(
                   _( "&You are deaf and can't talk.  When you don't respond, %s becomes angry!" ),
                   d.actor( true )->disp_name() );
    }
    if( topic == "TALK_MUTE" ) {
        return _( "&You are mute and can't talk." );
    }
    if( topic == "TALK_MUTE_ANGRY" ) {
        return string_format(
                   _( "&You are mute and can't talk.  When you don't respond, %s becomes angry!" ),
                   d.actor( true )->disp_name() );
    }
    if( topic == "TALK_CHURL" ) {
        return string_format(
                   _( "&Thou art but a lowley churl and ye know not this newe tongue.  %s seems unable to understand what you're saying." ),
                   d.actor( true )->disp_name() );
    }
    if( topic == "TALK_CHURL_ANGRY" ) {
        return string_format(
                   _( "&Thou art but a lowley churl and ye know not this newe tongue.  Unable to understand your dialect, %s becomes angry!" ),
                   d.actor( true )->disp_name() );
    }
    if( topic == "TALK_CHURL_TRADE" ) {
        return string_format(
                   _( "&Thou art but a lowley churl wyth litel understonding of this newe langage, yet %s can understand you and seems willing to trade!" ),
                   d.actor( true )->disp_name() );
    }
    const Character *speaker = d.actor( false )->get_character();
    if( topic == "TALK_SEDATED" && speaker && d.actor( true )->get_npc() ) {
        return string_format( _( "%1$s is sedated and can't be moved or woken up until the "
                                 "medication or sedation wears off.\nYou estimate it will wear "
                                 "off in %2$s." ),
                              d.actor( true )->disp_name(),
                              to_string_approx( ccb::domains::character::estimate_effect_dur( *( speaker ), skill_firstaid,
                                      effect_narcosis, 90_minutes, 60_minutes, 6,
                                      *d.actor( true )->get_npc() ) ) );
    }

    static const std::unordered_set<std::string> mission_topics = {{
            "TALK_MISSION_DESCRIBE", "TALK_MISSION_DESCRIBE_URGENT",
            "TALK_MISSION_OFFER", "TALK_MISSION_ACCEPTED",
            "TALK_MISSION_REJECTED", "TALK_MISSION_ADVICE", "TALK_MISSION_INQUIRE",
            "TALK_MISSION_SUCCESS", "TALK_MISSION_SUCCESS_LIE", "TALK_MISSION_FAILURE"
        }
    };
    if( mission_topics.count( topic ) > 0 ) {
        mission *miss = d.actor( true )->selected_mission();
        if( miss == nullptr ) {
            return "mission_selected == nullptr; BUG!  (npctalk.cpp:dynamic_line)";
        }
        const mission_type &type = miss->get_type();
        const std::string &ret = miss->dialogue_for_topic( topic );
        if( ret.empty() ) {
            debugmsg( "Bug in npctalk.cpp:dynamic_line.  Wrong mission_id(%s) or topic(%s)",
                      type.id.c_str(), topic.c_str() );
            return "";
        }
        if( topic == "TALK_MISSION_SUCCESS" && miss->has_follow_up() ) {
            switch( ccb::sim::random::range( d.world(),  1, 3 ) ) {
                case 1:
                    return ret + _( "  And I have more I'd like you to do." );
                case 2:
                    return ret + _( "  I could use a hand with something else if you are interested." );
                case 3:
                    return ret + _( "  If you are interested, I have another job for you." );
            }
        }
        return ret;
    }

    if( topic == "TALK_NONE" || topic == "TALK_DONE" ) {
        return bye_message( d.actor( true )->get_npc() );
    }
    if( topic == "TALK_TRAIN" ) {
        if( speaker && !speaker->mind().backlog.empty() &&
            speaker->mind().backlog.front().id() == ACT_TRAIN ) {
            return _( "Shall we resume?" );
        }
        if( !d.actor( false )->can_see() ) {
            return _( "Sorry, I'm not sure how to teach the blind." );
        }
        if( d.actor( true )->skills_offered_to( *d.actor( false ) ).empty() &&
            d.actor( true )->styles_offered_to( *d.actor( false ) ).empty() &&
            d.actor( true )->spells_offered_to( *d.actor( false ) ).empty() &&
            d.actor( true )->proficiencies_offered_to( *d.actor( false ) ).empty() ) {
            return _( "Sorry, but it doesn't seem I have anything to teach you." );
        }
        return _( "Here's what I can teach you…" );
    }
    if( topic == "TALK_TRAIN_NPC" ) {
        if( d.actor( false )->skills_offered_to( *d.actor( true ) ).empty() &&
            d.actor( false )->styles_offered_to( *d.actor( true ) ).empty() &&
            d.actor( false )->spells_offered_to( *d.actor( true ) ).empty() &&
            d.actor( false )->proficiencies_offered_to( *d.actor( true ) ).empty() ) {
            return _( "Sorry, there's nothing I can learn from you." );
        }
        return _( "Sure, I'm all ears." );
    }
    if( topic == "TALK_TRAIN_SEMINAR" ) {
        return _( "What do you want me to teach?" );
    }
    if( topic == "TALK_HOW_MUCH_FURTHER" ) {
        return d.actor( true )->distance_to_goal();
    }
    if( topic == "TALK_DESCRIBE_MISSION" ) {
        return d.actor( true )->get_job_description();
    }
    if( topic == "TALK_SHOUT" ) {
        if( d.actor( false )->is_deaf() ) {
            return _( "&You yell, but can't hear yourself." );
        }
        return d.actor( false )->is_mute() ? _( "&You yell, but can't form words." ) : _( "&You yell." );
    }
    if( topic == "TALK_SIZE_UP" ) {
        return d.actor( true )->evaluation_by( *d.actor( false ) );
    }
    if( topic == "TALK_ASSESS_PERSON" ) {
        return d.actor( true )->view_personality_traits();
    }
    if( topic == "TALK_LOOK_AT" ) {
        return d.actor( false )->can_see() ? "&" + d.actor( true )->short_description() :
               string_format( _( "&You're blind and can't look at %s." ), d.actor( true )->disp_name() );
    }
    if( topic == "TALK_OPINION" ) {
        return "&" + d.actor( true )->opinion_text();
    }
    if( topic == "TALK_MIND_CONTROL" ) {
        return _( "YES, MASTER!" );
    }

    debugmsg( "I don't know what to say for %s. (BUG (npctalk.cpp:dynamic_line))", topic );
    return "";
}

template<typename AddResp, typename AddNone>
void gen_training_offer_responses( talker &teacher, talker &student,
                                   const std::string &start_topic,
                                   AddResp &&add_resp, AddNone &&add_none )
{
    for( const spell_id &sp : teacher.spells_offered_to( student ) ) {
        const std::string &text =
            string_format( "%s: %s", _( "Spell" ), teacher.spell_training_text( student, sp ) );
        if( !text.empty() ) {
            add_resp( text, start_topic, sp );
        }
    }
    for( const matype_id &ma : teacher.styles_offered_to( student ) ) {
        const std::string &text =
            string_format( "%s: %s", _( "Style" ), teacher.style_training_text( student, ma ) );
        if( !text.empty() ) {
            add_resp( text, start_topic, ma.obj() );
        }
    }
    for( const skill_id &sk : teacher.skills_offered_to( student ) ) {
        const std::string &text =
            string_format( "%s: %s", _( "Skill" ), teacher.skill_training_text( student, sk ) );
        if( !text.empty() && !sk->obsolete() ) {
            add_resp( text, start_topic, sk );
        }
    }
    for( const proficiency_id &pr : teacher.proficiencies_offered_to( student ) ) {
        const std::string &text =
            string_format( "%s: %s", _( "Proficiency" ),
                           teacher.proficiency_training_text( student, pr ) );
        if( !text.empty() ) {
            add_resp( text, start_topic, pr );
        }
    }
    add_none( _( "Eh, never mind." ) );
}

template<typename AddResp, typename AddNone>
bool gen_seminar_responses( talker &beta, AddResp &&add_resp, AddNone &&add_none )
{
    const std::vector<skill_id> &sklist = beta.skills_teacheable();
    const std::vector<proficiency_id> &prlist = beta.proficiencies_teacheable();
    const std::vector<matype_id> &malist = beta.styles_teacheable();
    const std::vector<spell_id> &splist = beta.spells_teacheable();
    if( sklist.empty() && prlist.empty() && malist.empty() && splist.empty() ) {
        add_none( _( "Oh, okay." ) );
        return false;
    }
    for( const skill_id &sk : sklist ) {
        if( !sk->obsolete() ) {
            add_resp( string_format( "%s: %s", _( "Skill" ), beta.skill_seminar_text( sk ) ),
                      "TALK_TRAIN_SEMINAR_START", sk );
        }
    }
    for( const proficiency_id &pr : prlist ) {
        add_resp( string_format( "%s: %s", _( "Proficiency" ), beta.proficiency_seminar_text( pr ) ),
                  "TALK_TRAIN_SEMINAR_START", pr );
    }
    for( const matype_id &ma : malist ) {
        add_resp( string_format( "%s: %s", _( "Style" ), beta.style_seminar_text( ma ) ),
                  "TALK_TRAIN_SEMINAR_START", ma.obj() );
    }
    for( const spell_id &sp : splist ) {
        add_resp( string_format( "%s: %s", _( "Spell" ), beta.spell_seminar_text( sp ) ),
                  "TALK_TRAIN_SEMINAR_START", sp );
    }
    add_none( _( "Eh, never mind." ) );
    return true;
}

template<typename AddResp>
void add_resume_training_response( talker &beta, Character *player_character, AddResp &&add_resp )
{
    if( !player_character || player_character->mind().backlog.empty() ||
        player_character->mind().backlog.front().id() != ACT_TRAIN ||
        player_character->mind().backlog.front().index != beta.getID().get_value() ) {
        return;
    }
    player_activity &backlog = player_character->mind().backlog.front();
    const skill_id skillt( backlog.name );
    if( skillt.is_valid() ) {
        add_resp( string_format( _( "Yes, let's resume training %s" ), skillt->name() ),
                  "TALK_TRAIN_START", skillt );
        return;
    }
    const matype_id styleid( backlog.name );
    if( styleid.is_valid() ) {
        const martialart &style = styleid.obj();
        add_resp( string_format( _( "Yes, let's resume training %s" ), style.name ),
                  "TALK_TRAIN_START", style );
        return;
    }
    const proficiency_id profid( backlog.name );
    if( profid.is_valid() ) {
        add_resp( string_format( _( "Yes, let's resume training %s" ), profid->name() ),
                  "TALK_TRAIN_START", profid );
        return;
    }
    const spell_id sp_id( backlog.name );
    if( beta.knows_spell( sp_id ) ) {
        add_resp( string_format( _( "Yes, let's resume training %s" ), sp_id->name ),
                  "TALK_TRAIN_START", sp_id );
    }
}

} // namespace

std::string dialogue::make_dynamic_line( const talk_topic &the_topic, bool &native_line )
{
    native_line = false;
    if( !mission_dialogue::participants_live( *this ) ) {
        return "";
    }
    if( !the_topic.item_type.is_null() ) {
        cur_item = the_topic.item_type;
    }

    const std::string &topic = the_topic.id;
    if( std::optional<std::string> lua_line =
            ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
                ( g != nullptr ? &g->runtime() : nullptr ) ) ).dialogue_dynamic_line( *this, the_topic ) ) {
        return *lua_line;
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return "";
    }

    const auto iter = talk_topics_map().find( topic );
    if( iter != talk_topics_map().end() ) {
        std::string line = iter->second.get_dynamic_line( *this );
        if( !line.empty() ) {
            return line;
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return "";
    }

    native_line = true;
    return make_native_dynamic_line( *this, topic );
}

void dialogue::apply_speaker_effects( const talk_topic &the_topic )
{
    if( response_step_in_progress_ || !mission_dialogue::participants_live( *this ) ) {
        return;
    }
    const restore_on_out_of_scope restore_step( response_step_in_progress_ );
    response_step_in_progress_ = true;
    ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ) ).apply_lua_dialogue_speaker_effects( *this,
                    the_topic );
    if( !mission_dialogue::participants_live( *this ) ) {
        return;
    }
    const std::string &topic = the_topic.id;
    const auto iter = talk_topics_map().find( topic );
    if( iter == talk_topics_map().end() ) {
        return;
    }
    for( json_dynamic_line_effect &npc_effect : iter->second.get_speaker_effects() ) {
        const bool applicable = npc_effect.test_condition( *this );
        if( !mission_dialogue::participants_live( *this ) ) {
            return;
        }
        if( applicable ) {
            npc_effect.apply( *this );
        }
        if( !mission_dialogue::participants_live( *this ) ) {
            return;
        }
    }
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const bool first )
{
    talk_response result = talk_response();
    result.truetext = no_translation( text );
    result.truefalse_condition = []( const_dialogue const & ) {
        return true;
    };
    result.success.next_topic = talk_topic( r );
    if( first ) {
        add_gen_response( result, true );
        return responses.front();
    } else {
        add_gen_response( result, false );
        return responses.back();
    }
}

talk_response &dialogue::add_response_done( const std::string &text )
{
    return add_response( text, "TALK_DONE" );
}

talk_response &dialogue::add_response_none( const std::string &text )
{
    return add_response( text, "TALK_NONE" );
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const talkfunction_ptr &effect_success, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.success.set_effect( effect_success );
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const std::function < void( npc & ) > &effect_success,
                                       dialogue_consequence consequence, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.success.set_effect_consequence( effect_success, consequence );
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       mission *miss, const bool first )
{
    if( miss == nullptr ) {
        debugmsg( "tried to select null mission" );
    }
    talk_response &result = add_response( text, r, first );
    result.mission_selected = miss;
    const mission_dialogue::mission_selection_identity identity =
        mission_dialogue::identify_mission( miss );
    result.mission_selected_uid = identity.uid;
    result.mission_selected_generation = identity.generation;
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const skill_id &skill, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.skill = skill;
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const proficiency_id &proficiency, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.proficiency = proficiency;
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const spell_id &sp, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.dialogue_spell = sp;
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const martialart &style, const bool first )
{
    talk_response &result = add_response( text, r, first );
    result.style = style.id;
    return result;
}

talk_response &dialogue::add_response( const std::string &text, const std::string &r,
                                       const itype_id &item_type, const bool first )
{
    if( item_type.is_null() ) {
        debugmsg( "explicitly specified null item" );
    }

    talk_response &result = add_response( text, r, first );
    result.success.next_topic.item_type = item_type;
    return result;
}

void dialogue::gen_responses( const talk_topic &the_topic )
{
    if( response_step_in_progress_ ) {
        return;
    }
    responses_pending_ = false;
    responses.clear();
    response_condition_exists.clear();
    response_condition_eval.clear();
    ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ) ).clear_dialogue_response_callbacks( *this );
    if( done || !mission_dialogue::participants_live( *this ) ||
        response_revision_ == std::numeric_limits < std::uint64_t >::max() ) {
        return;
    }
    ++response_revision_;
    const restore_on_out_of_scope restore_step( response_step_in_progress_ );
    response_step_in_progress_ = true;
    const on_out_of_scope ready( [&]() {
        responses_pending_ = !done && mission_dialogue::participants_live( *this ) &&
                             !responses.empty();
    } );
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );

    if( ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ) ).gen_lua_dialogue_responses( *this, the_topic ) ||
        !mission_dialogue::participants_live( *this ) ) {
        return;
    }

    const auto iter = talk_topics_map().find( the_topic.id );
    if( iter != talk_topics_map().end() ) {
        json_talk_topic &jtt = iter->second;
        if( jtt.gen_responses( *this ) ) {
            if( mission_dialogue::participants_live( *this ) ) {
                ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
                        ( g != nullptr ? &g->runtime() : nullptr ) ) ).extend_lua_dialogue_responses( *this, the_topic );
            }
            return;
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( ( world() != nullptr ? world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ) ).extend_lua_dialogue_responses( *this, the_topic );
    if( !mission_dialogue::participants_live( *this ) ) {
        return;
    }

    const auto add_resp = [this]( const std::string & txt, const std::string & r,
    const auto & payload ) {
        add_response( txt, r, payload );
    };
    const auto add_none = [this]( const std::string & txt ) {
        add_response_none( txt );
    };

    Character *player_character = actor( false )->get_character();
    if( the_topic.id == "TALK_MISSION_LIST" ) {
        if( actor( true )->available_missions().size() == 1 ) {
            add_response( _( "Tell me about it." ), "TALK_MISSION_OFFER",
                          actor( true )->available_missions().front(), true );
        } else {
            for( mission *&mission : actor( true )->available_missions() ) {
                add_response( mission->get_type().tname(), "TALK_MISSION_OFFER", mission, true );
            }
        }
    } else if( the_topic.id == "TALK_MISSION_LIST_ASSIGNED" ) {
        if( missions_assigned.size() == 1 ) {
            add_response( _( "I have news." ), "TALK_MISSION_INQUIRE", missions_assigned.front() );
        } else {
            for( mission *&miss_it : missions_assigned ) {
                add_response( miss_it->get_type().tname(), "TALK_MISSION_INQUIRE", miss_it );
            }
        }
    } else if( the_topic.id == "TALK_TRAIN_NPC" ) {
        if( actor( false )->skills_offered_to( *actor( true ) ).empty() &&
            actor( false )->styles_offered_to( *actor( true ) ).empty() &&
            actor( false )->spells_offered_to( *actor( true ) ).empty() &&
            actor( false )->proficiencies_offered_to( *actor( true ) ).empty() ) {
            add_response_none( _( "Oh, okay." ) );
            return;
        }
        if( !actor( false )->can_see() ) {
            add_response_none( _( "You're not sure how to teach them while blind." ) );
            return;
        }
        gen_training_offer_responses( *actor( false ), *actor( true ), "TALK_TRAIN_NPC_START",
                                      add_resp, add_none );
    } else if( the_topic.id == "TALK_TRAIN_SEMINAR" ) {
        if( !gen_seminar_responses( *actor( true ), add_resp, add_none ) ) {
            return;
        }
    } else if( the_topic.id == "TALK_TRAIN" ) {
        add_resume_training_response( *actor( true ), player_character, add_resp );
        if( !actor( false )->can_see() ) {
            add_response_none( _( "Oh, okay." ) );
            return;
        }
        if( actor( true )->skills_offered_to( *actor( false ) ).empty() &&
            actor( true )->styles_offered_to( *actor( false ) ).empty() &&
            actor( true )->spells_offered_to( *actor( false ) ).empty() &&
            actor( true )->proficiencies_offered_to( *actor( false ) ).empty() ) {
            add_response_none( _( "Oh, okay." ) );
            return;
        }
        gen_training_offer_responses( *actor( true ), *actor( false ), "TALK_TRAIN_START",
                                      add_resp, add_none );
    } else if( the_topic.id == "TALK_HOW_MUCH_FURTHER" ) {
        add_response_none( _( "Okay, thanks." ) );
        add_response_done( _( "Let's keep moving." ) );
    }

    if( actor( false )->has_trait( trait_DEBUG_MIND_CONTROL ) && !actor( true )->is_player_ally() ) {
        add_response( _( "OBEY ME!" ), "TALK_MIND_CONTROL" );
        add_response_done( _( "Bye." ) );
    }

    if( player_character && player_character->has_trait( trait_PROF_CHURL ) &&
        ( actor( true )->get_npc_trust() >= 0 ) &&
        ( actor( true )->get_npc_anger() <= 0 ) && ( actor( true )->int_cur() >= 9 ) &&
        !( the_topic.id == "TALK_CHURL_FRIENDLY" ) ) {
        add_response( _( "Ho there, otherwyrldly devyl!  Have yow ware for to chaffare?" ),
                      "TALK_CHURL_FRIENDLY" );
        add_response_done( _( "Farewell!" ) );
    }

    if( responses.empty() ) {
        add_response_done( _( "Bye." ) );
    }
}

void dialogue::add_gen_response( const talk_response &resp, bool insert_front,
                                 bool condition_exists, bool condition_result,
                                 bool insert_before_standard_exits )
{
    if( insert_front ) {
        responses.insert( responses.begin(), resp );
        response_condition_exists.insert( response_condition_exists.begin(), condition_exists );
        response_condition_eval.insert( response_condition_eval.begin(), condition_result );
    } else if( insert_before_standard_exits ) {
        std::size_t dec_count = 0;
        if( !responses.empty() &&
            responses.back().success.next_topic.id == "TALK_DONE" ) {
            dec_count = 1;
        }
        if( responses.size() >= 2 &&
            responses[ responses.size() - 2 ].success.next_topic.id == "TALK_NONE" ) {
            dec_count = 2;
        }
        const std::size_t position = responses.size() - dec_count;
        responses.insert( responses.begin() + position, resp );
        response_condition_exists.insert(
            response_condition_exists.begin() + position, condition_exists );
        response_condition_eval.insert(
            response_condition_eval.begin() + position, condition_result );
    } else {
        responses.push_back( resp );
        response_condition_exists.emplace_back( condition_exists );
        response_condition_eval.emplace_back( condition_result );
    }
}
