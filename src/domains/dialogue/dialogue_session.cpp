#include "core/world_services_fwd.h"
#include "dialogue_internal.h"
#include "domains/character/character.h"
#include "domains/character/character_components.h"
#include "domains/character/player_session_state.h"
#include "domains/dialogue/dialogue_tags.h"
#include "domains/game/world_ops.h"
#include "protocol/command.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "sim/world/world_session_hooks.h"

static const activity_id ACT_AIM( "ACT_AIM" );
static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
static const activity_id ACT_TRAIN( "ACT_TRAIN" );
static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );
static const efftype_id effect_under_operation( "under_operation" );
static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );

using namespace ccb::internal::dialogue_split;

dialogue_start_result dialogue::begin_conversation( const bool radio_contact,
        const std::string &initial_topic, const bool force_initial_topic )
{
    if( conversation_active_ || conversation_step_in_progress_ || response_step_in_progress_ ||
        !has_actor( false ) || !has_actor( true ) ||
        !mission_dialogue::participants_live( *this ) ) {
        return dialogue_start_result::not_started;
    }
    Character *speaker = actor( false )->get_character();
    if( !speaker ) {
        return dialogue_start_result::not_started;
    }
    const restore_on_out_of_scope restore_step( conversation_step_in_progress_ );
    conversation_step_in_progress_ = true;
    if( !actor( true )->will_talk_to_u( *speaker,
                                        speaker->has_trait( trait_DEBUG_MIND_CONTROL ) ||
                                        ( !initial_topic.empty() && force_initial_topic ) ) ) {
        return dialogue_start_result::rejected;
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return dialogue_start_result::not_started;
    }
    done = false;
    by_radio = radio_contact;
    topic_prepared_ = false;
    responses_pending_ = false;
    topic_stack.clear();
    prepared_challenge_.clear();
    actor( true )->check_missions();
    talk_effect_t::update_missions( *this );
    if( !mission_dialogue::participants_live( *this ) ) {
        return dialogue_start_result::not_started;
    }
    if( initial_topic.empty() ) {
        for( const std::string &topic_id : actor( true )->get_topics( radio_contact ) ) {
            add_topic( topic_id );
        }
    } else {
        add_topic( initial_topic );
    }
    if( topic_stack.empty() || !mission_dialogue::participants_live( *this ) ) {
        return dialogue_start_result::not_started;
    }
    ccb::sim::scripting::domain_script_port( world() ).begin_dialogue_session( *this );
    conversation_active_ = true;
    last_topic_ = topic_stack.back().id;
    const ccb::sim::scripting::DomainHookResult hook =
        ccb::sim::scripting::domain_script_port( world() ).dispatch_native_dialogue_hook(
            "on_dialogue_start", *actor( false ), *actor( true ), last_topic_,
            std::nullopt, by_radio,
            reason.empty() ? std::nullopt : std::optional < std::string_view > ( reason ) );
    if( mission_dialogue::participants_live( *this ) && hook.result &&
        *hook.result != last_topic_ ) {
        add_topic( *hook.result );
    }
    return dialogue_start_result::started;
}

bool dialogue::prepare_topic()
{
    if( !conversation_active_ || conversation_step_in_progress_ || response_step_in_progress_ ||
        done || topic_stack.empty() || !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    if( topic_prepared_ ) {
        return true;
    }
    const restore_on_out_of_scope restore_step( conversation_step_in_progress_ );
    conversation_step_in_progress_ = true;
    actor( true )->update_missions( missions_assigned );
    const on_out_of_scope stop_incomplete_entry( [&]() {
        if( !topic_prepared_ ) {
            done = true;
            responses_pending_ = false;
        }
    } );
    const talk_topic topic = topic_stack.back();
    last_topic_ = topic.id;
    bool native_line = false;
    {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
        prepared_challenge_ = make_dynamic_line( topic, native_line );
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    // These used to execute while generating text. Execute once on native topic
    // entry, outside the display RNG scope, never on a redraw or snapshot resend.
    if( native_line && topic.id == "TALK_SHOUT" ) {
        actor( false )->shout();
    } else if( native_line && topic.id == "TALK_MIND_CONTROL" ) {
        if( !actor( true )->enslave_mind() ) {
            prepared_challenge_.clear();
        }
    }
    if( !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    gen_responses( topic );
    if( !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
        parse_tags( prepared_challenge_, *actor( false ), *actor( true ), *this, topic.item_type );
    }
    apply_speaker_effects( topic );
    topic_prepared_ = !done && mission_dialogue::participants_live( *this ) &&
                      !responses.empty();
    return topic_prepared_;
}

bool dialogue::request_remote_trade( dialogue_trade_request request )
{
    const bool paid = request.service_cost > 0;
    if( request.service_cost < 0 || paid != static_cast<bool>( request.can_fulfill ) ||
        paid != static_cast<bool>( request.fulfill ) ) {
        return false;
    }
    return queue_remote_request( std::move( request ) );
}

bool dialogue::request_remote_seminar( dialogue_seminar_request request )
{
    return request.candidates && request.enroll && queue_remote_request( std::move( request ) );
}

bool dialogue::queue_remote_request( dialogue_remote_request request )
{
    if( !remote_prompts_enabled_ || !conversation_active_ || done || remote_request_ ) {
        return false;
    }
    remote_request_ = std::move( request );
    return true;
}

std::optional<dialogue_remote_request> dialogue::take_remote_request()
{
    return std::exchange( remote_request_, std::nullopt );
}

std::string dialogue::offer_item_to_interlocutor( bool use_item )
{
    if( !has_beta ) {
        return {};
    }
    talker *recipient = actor( true );
    if( !recipient ) {
        return {};
    }
    Character *donor = mission_dialogue::resolve_dialogue_character( *this );
    if( donor && ( donor->world() == nullptr || donor->world()->primary_avatar() == nullptr ||
                   donor != &donor->world()->u() ) &&
        donor->has_native_player_control() &&
        mission_dialogue::resolve_dialogue_npc( *this ) ) {
        if( !by_radio && queue_remote_request( dialogue_item_offer_request{ use_item } ) ) {
            reason.clear();
        } else {
            reason = _( "You cannot offer an item right now." );
        }
    } else {
        reason = recipient->give_item_to( use_item );
    }
    return reason;
}

bool dialogue::advance_conversation( talk_topic next )
{
    if( !conversation_active_ || !topic_prepared_ || conversation_step_in_progress_ ||
        response_step_in_progress_ || done || topic_stack.empty() ||
        !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    const restore_on_out_of_scope restore_step( conversation_step_in_progress_ );
    conversation_step_in_progress_ = true;
    topic_prepared_ = false;
    responses_pending_ = false;
    ccb::sim::scripting::domain_script_port( world() ).clear_dialogue_response_callbacks( *this );
    const ccb::sim::scripting::DomainHookResult hook =
        ccb::sim::scripting::domain_script_port( world() ).dispatch_native_dialogue_hook(
            "on_dialogue_option", *actor( false ), *actor( true ), last_topic_, next.id,
            by_radio, reason.empty() ? std::nullopt : std::optional < std::string_view > ( reason ) );
    if( !mission_dialogue::participants_live( *this ) ) {
        return false;
    }
    if( hook.result && *hook.result != next.id ) {
        next = talk_topic( *hook.result );
    }
    if( next.id == "TALK_NONE" ) {
        const int category = topic_category( topic_stack.back() );
        do {
            topic_stack.pop_back();
        } while( !topic_stack.empty() && category != -1 &&
                 topic_category( topic_stack.back() ) == category );
    }
    if( next.id == "TALK_DONE" || topic_stack.empty() ) {
        std::string farewell;
        {
            const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( world() ) );
            farewell = bye_message( actor( true )->get_npc() );
        }
        done = true;
        actor( true )->say( farewell );
    } else if( next.id != "TALK_NONE" ) {
        add_topic( next );
    }
    return true;
}

void dialogue::finish_conversation()
{
    if( !conversation_active_ || conversation_step_in_progress_ || response_step_in_progress_ ) {
        return;
    }
    const restore_on_out_of_scope restore_step( conversation_step_in_progress_ );
    conversation_step_in_progress_ = true;
    conversation_active_ = false;
    topic_prepared_ = false;
    responses_pending_ = false;
    remote_request_.reset();
    done = true;
    const on_out_of_scope end_session( [&]() {
        ccb::sim::scripting::domain_script_port( world() ).end_dialogue_session( *this );
    } );
    if( mission_dialogue::participants_live( *this ) ) {
        ccb::sim::scripting::domain_script_port( world() ).dispatch_native_dialogue_hook(
            "on_dialogue_end", *actor( false ), *actor( true ), last_topic_, std::nullopt,
            by_radio, reason.empty() ? std::nullopt : std::optional < std::string_view > ( reason ) );
    }
}

namespace
{

enum class dialogue_choice_status {
    advance,
    retry,
    stop
};

dialogue_choice_status resolve_dialogue_choice(
    dialogue &d, const ccb::protocol::ChoiceAnswer &ans,
    const bool is_computer, const bool is_not_conversation,
    const bool is_remote, std::optional<talk_topic> &out_topic )
{
    if( ans.cancelled ) {
        return dialogue_choice_status::stop;
    }
    if( !ans.selected_index ) {
        if( const std::optional<std::string> action =
                ccb::domains::dialogue_choice::parse_special_choice_id( ans.selected_id ) ) {
            out_topic = d.select_special_talk(
                            *action, d.response_revision(),
                            is_computer, is_not_conversation, is_remote );
            return out_topic ? dialogue_choice_status::advance
                   : dialogue_choice_status::retry;
        }
    }
    if( !ans.selected_index || *ans.selected_index < 0 ||
        static_cast<std::size_t>( *ans.selected_index ) >= d.responses.size() ) {
        return dialogue_choice_status::stop;
    }
    out_topic = d.select_response( static_cast<std::size_t>( *ans.selected_index ),
                                   d.response_revision(), false );
    return out_topic ? dialogue_choice_status::advance
           : dialogue_choice_status::stop;
}

} // namespace

avatar_talk_to_result ccb::domains::character::talk_to(
    Character &who,
    std::unique_ptr < talker > talk_with,
    const bool radio_contact, const bool is_computer,
    const bool is_not_conversation,
    const std::string &debug_topic,
    const std::string &remote_name,
    const bool force_debug_topic )
{
    if( !talk_with ) {
        return avatar_talk_to_result::not_started;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->mp_hooks() != nullptr &&
        wr->mp_hooks()->is_client_mode( *wr ) &&
        ( talk_with->get_const_npc() != nullptr || talk_with->get_const_monster() != nullptr ) ) {
        if( !debug_topic.empty() || force_debug_topic ) {
            return avatar_talk_to_result::not_started;
        }
        if( const std::optional < bool > handled = wr->mp_hooks()->client_start_dialogue(
                    *wr, *talk_with, radio_contact, is_computer, is_not_conversation, remote_name ) ) {
            return *handled ? avatar_talk_to_result::completed : avatar_talk_to_result::not_started;
        }
    }
    dialogue d( talker::create( who ), std::move( talk_with ), {} );
    bool &radio_flag = dialogue_by_radio( who );
    std::string &remote_label = dialogue_remote_name( who );
    const restore_on_out_of_scope restore_radio( radio_flag );
    const restore_on_out_of_scope restore_remote_name( remote_label );
    radio_flag = radio_contact;
    remote_label = remote_name;
    const dialogue_start_result started = d.begin_conversation(
            radio_contact, debug_topic, force_debug_topic );
    if( started != dialogue_start_result::started ) {
        return started == dialogue_start_result::rejected ?
               avatar_talk_to_result::rejected : avatar_talk_to_result::not_started;
    }
    {
        const ccb::sim::session::ScopedModalUiSession modal_ui_guard;
        int step = 0;
        while( !d.done && d.prepare_topic() ) {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( d.responses.size() );
            for( std::size_t idx = 0; idx < d.responses.size(); ++idx ) {
                const dialogue_option_line line =
                    d.responses[idx].create_option_line( d, std::to_string( idx + 1 ), is_computer );
                const bool enabled = d.responses[idx].truefalse_condition( d );
                options.push_back( { std::to_string( idx ), line.text, enabled } );
            }
            const std::string speaker = d.speaker_name( is_not_conversation, remote_name );
            const std::string prompt = speaker.empty()
                                       ? d.prepared_challenge()
                                       : string_format( "%s: %s", speaker, d.prepared_challenge() );
            ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
                                                 "dialogue::topic::" + d.topic_stack.back().id + "::" + std::to_string( step++ ),
                                                 prompt, std::move( options ) );
            spec.default_text = ccb::domains::dialogue_choice::encode_ui_flags( {
                is_computer, is_not_conversation, !remote_name.empty()
            } );
            const std::optional<ccb::protocol::ChoiceAnswer> ans =
                ccb::sim::ChoiceSession::consume_active( who.world(), std::move( spec ) );
            if( !ans ) {
                break;
            }
            std::optional<talk_topic> next;
            const dialogue_choice_status status = resolve_dialogue_choice(
                    d, *ans, is_computer, is_not_conversation, !remote_name.empty(), next );
            if( status == dialogue_choice_status::retry ) {
                continue;
            }
            if( status == dialogue_choice_status::stop || !next ||
                !d.advance_conversation( *next ) ) {
                break;
            }
        }
        d.finish_conversation();
    }
    if( !mission_dialogue::participants_live( d ) ) {
        return avatar_talk_to_result::completed;
    }

    if( who.mind().activity.id() == ACT_AIM && !who.has_weapon() ) {
        who.cancel_activity();
        // don't query certain activities that are started from dialogue
    } else if( who.mind().activity.id() == ACT_TRAIN || who.mind().activity.id() == ACT_WAIT_NPC ||
               who.mind().activity.id() == ACT_SOCIALIZE ||
               who.mind().activity.index == d.actor( true )->getID().get_value() ) {
        return avatar_talk_to_result::completed;
    }

    ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : d.world();
    if( rt != nullptr && rt->distractions().distraction_conversation &&
        !d.actor( true )->has_effect( effect_under_operation, bodypart_str_id::NULL_ID() ) ) {
        ccb::domains::game::cancel_activity_or_ignore_query(
            *rt, distraction_type::talked_to,
            string_format( _( "%s talked to you." ),
                           d.actor( true )->disp_name() ) );
    }
    return avatar_talk_to_result::completed;
}

std::string dialogue::speaker_name( const bool is_not_conversation,
                                    const std::string &remote_name ) const
{
    if( is_not_conversation || !mission_dialogue::participants_live( *this ) ) {
        return "";
    }
    if( !remote_name.empty() ) {
        return remote_name;
    }
    return actor( true )->disp_name();
}

std::string dialogue::speaker_name_headless() const
{
    if( !has_beta || !mission_dialogue::participants_live( *this ) ) {
        return "";
    }
    const talker *speaker = actor( true );
    return speaker != nullptr ? speaker->disp_name() : "";
}

nc_color dialogue::speaker_color() const
{
    const npc *npc_actor = has_beta && const_actor( true ) ?
                           const_actor( true )->get_const_npc() : nullptr;
    return npc_actor ? npc_actor->basic_symbol_color() : c_red;
}

void dialogue::add_topic( const std::string &topic_id )
{
    if( actor( true )->get_npc() ) {
        topic_stack.emplace_back( actor( true )->get_npc()->get_specified_talk_topic( topic_id ) );
    } else {
        topic_stack.emplace_back( topic_id );
    }
}

void dialogue::add_topic( const talk_topic &topic )
{
    if( actor( true )->get_npc() ) {
        std::string const &newid = actor( true )->get_npc()->get_specified_talk_topic( topic.id );
        topic_stack.emplace_back( newid, topic.item_type, topic.reason );
    } else {
        topic_stack.push_back( topic );
    }
}

void const_dialogue::set_value( const std::string &key, diag_value value )
{
    context[key] = std::move( value );
}

void const_dialogue::remove_value( const std::string &key )
{
    context->erase( key );
}

diag_value const &const_dialogue::get_value( const std::string &key ) const
{
    return global_variables::_common_get_value( key, context );
}

diag_value const *const_dialogue::maybe_get_value( const std::string &key ) const
{
    return global_variables::_common_maybe_get_value( key, context );
}

void const_dialogue::set_conditional( const std::string &key,
                                      const std::function < bool( const_dialogue const & ) > &value )
{
    conditionals[key] = value;
}

bool const_dialogue::evaluate_conditional( const std::string &key, const_dialogue const &d ) const
{
    auto it = conditionals->find( key );
    return ( it == conditionals->end() ) ? false : it->second( d );
}

global_variables::impl_t const &const_dialogue::get_context() const
{
    return context;
}

const std::unordered_map < std::string, std::function < bool( const_dialogue const & )>>
        &const_dialogue::get_conditionals() const
{
    return conditionals;
}

void const_dialogue::amend_callstack( const std::string &value )
{
    if( !callstack.empty() ) {
        callstack += " \\ " + value;
    } else {
        callstack = value;
    }
}

std::string const_dialogue::get_callstack() const
{
    if( !callstack.empty() ) {
        return "Callstack: " + callstack;
    }
    return "";
}

const_talker *const_dialogue::const_actor( bool is_beta ) const
{
    if( !has_beta && is_beta ) {
        debugmsg( "Tried to use an invalid beta talker.  %s", get_callstack() );
    } else if( !has_alpha && !is_beta ) {
        debugmsg( "Tried to use an invalid alpha talker.  %s", get_callstack() );
    }
    return ( is_beta ? beta : alpha ).get();
}

const_talker *dialogue::const_actor( const bool is_beta ) const
{
    return actor( is_beta );
}

talker *dialogue::actor( const bool is_beta ) const
{
    if( !has_beta && !has_alpha ) {
        debugmsg( "Attempted to use a dialogue with no actors!  %s", get_callstack() );
    }
    if( is_beta && !has_beta ) {
        debugmsg( "Tried to use an invalid beta talker.  %s", get_callstack() );
        // Try to avoid a crash by using the alpha if it exists
        if( has_alpha ) {
            return alpha.get();
        }
    }
    if( !is_beta && !has_alpha ) {
        debugmsg( "Tried to use an invalid alpha talker.  %s", get_callstack() );
        // Try to avoid a crash by using the beta if it exists
        if( has_beta ) {
            return beta.get();
        }
    }
    return ( is_beta ? beta : alpha ).get();
}

bool const_dialogue::has_actor( bool is_beta ) const
{
    return is_beta ? has_beta : has_alpha;
}

const_dialogue::const_dialogue( const const_dialogue &d )
    : has_beta( d.has_beta ), has_alpha( d.has_alpha ),
      cur_item( d.cur_item ), reason( d.reason ),
      missions_assigned( d.missions_assigned ), by_radio( d.by_radio ),
      world_( d.world_ )
{
    if( has_alpha ) {
        alpha = d.const_actor( false )->const_clone();
    }
    if( has_beta ) {
        beta = d.const_actor( true )->const_clone();
    }
    if( !has_alpha && !has_beta ) {
        debugmsg( "Constructed a dialogue with no actors!  %s", get_callstack() );
    }
    if( d.context.has_value() ) {
        context = *d.context;
    }
    if( d.conditionals.has_value() ) {
        conditionals = *d.conditionals;
    }
    callstack = d.callstack;
}

dialogue::dialogue( const dialogue &d )
    : const_dialogue( d ),
      done( d.done ),
      topic_stack( d.topic_stack ),
      responses( d.responses ),
      response_condition_exists( d.response_condition_exists ),
      response_condition_eval( d.response_condition_eval ),
      debug_conditionals( d.debug_conditionals ),
      debug_effects( d.debug_effects ),
      debug_ignore_conditionals( d.debug_ignore_conditionals )
{
    if( has_alpha ) {
        alpha = d.actor( false )->clone();
    }
    if( has_beta ) {
        beta = d.actor( true )->clone();
    }
}

void dialogue::notify_session_retire() noexcept
{
    if( session_retire_hook_ ) {
        std::function<void( dialogue & )> hook = std::move( session_retire_hook_ );
        session_retire_hook_ = {};
        hook( *this );
    }
    ccb::sim::scripting::domain_script_port( world() ).end_dialogue_session( *this );
}

const_dialogue::const_dialogue( const_dialogue &&d ) noexcept
{
    *this = std::move( d );
}

const_dialogue &const_dialogue::operator=( const_dialogue &&d ) noexcept
{
    if( this == &d ) {
        return *this;
    }
    cur_item = d.cur_item;
    reason = std::move( d.reason );
    missions_assigned = std::move( d.missions_assigned );
    by_radio = d.by_radio;
    alpha = std::move( d.alpha );
    beta = std::move( d.beta );
    context = std::move( d.context );
    callstack = std::move( d.callstack );
    conditionals = std::move( d.conditionals );
    world_ = std::move( d.world_ );
    has_alpha = static_cast<bool>( alpha );
    has_beta = static_cast<bool>( beta );
    d.has_alpha = false;
    d.has_beta = false;
    d.by_radio = false;
    d.missions_assigned.clear();
    d.bind_world( nullptr );
    return *this;
}

dialogue::~dialogue() noexcept
{
    notify_session_retire();
}

dialogue::dialogue( dialogue &&d ) noexcept
{
    *this = std::move( d );
}

dialogue &dialogue::operator=( dialogue &&d ) noexcept
{
    if( this == &d ) {
        return *this;
    }

    notify_session_retire();
    d.notify_session_retire();
    responses_pending_ = false;
    d.responses_pending_ = false;
    conversation_active_ = false;
    d.conversation_active_ = false;
    topic_prepared_ = false;
    d.topic_prepared_ = false;
    remote_prompts_enabled_ = false;
    d.remote_prompts_enabled_ = false;
    remote_request_.reset();
    d.remote_request_.reset();
    prepared_challenge_.clear();
    last_topic_.clear();
    const_dialogue::operator=( std::move( static_cast < const_dialogue & >( d ) ) );
    done = d.done;
    topic_stack = std::move( d.topic_stack );
    responses = std::move( d.responses );
    response_condition_exists = std::move( d.response_condition_exists );
    response_condition_eval = std::move( d.response_condition_eval );
    debug_conditionals = d.debug_conditionals;
    debug_effects = d.debug_effects;
    debug_ignore_conditionals = d.debug_ignore_conditionals;
    alpha = std::move( d.alpha );
    beta = std::move( d.beta );
    has_alpha = static_cast<bool>( alpha );
    has_beta = static_cast<bool>( beta );
    d.has_alpha = false;
    d.has_beta = false;
    d.done = false;
    return *this;
}

const_dialogue::const_dialogue( std::unique_ptr < const_talker > alpha_in,
                                std::unique_ptr < const_talker > beta_in,
                                const std::unordered_map < std::string, std::function < bool( const_dialogue const & )>> &cond,
                                global_variables::impl_t const &ctx )
    : alpha( std::move( alpha_in ) ), beta( std::move( beta_in ) ), context( ctx ), conditionals( cond )
{
    has_alpha = static_cast < bool >( alpha );
    has_beta = static_cast < bool >( beta );
    ccb::sim::WorldRuntime *const w = alpha ? alpha->world() : nullptr;
    world_.bind( w != nullptr ? w : ( beta ? beta->world() : nullptr ) );
    if( alpha && beta ) {
        alpha->bind_interlocutor(
            beta->get_const_character() ? beta->getID() : character_id(),
            const_cast < Character * >( beta->get_const_character() ) );
        beta->bind_interlocutor(
            alpha->get_const_character() ? alpha->getID() : character_id(),
            const_cast < Character * >( alpha->get_const_character() ) );
        if( alpha->get_const_character() ) {
            missions_assigned = beta->assigned_missions();
        }
    }
}

dialogue::dialogue(
    std::unique_ptr < talker > alpha_in, std::unique_ptr < talker > beta_in,
    const std::unordered_map < std::string, std::function < bool( const_dialogue const & )>> &cond,
    global_variables::impl_t const &ctx )
    : const_dialogue( alpha_in ? alpha_in->const_clone() : nullptr,
                      beta_in ? beta_in->const_clone() : nullptr, cond, ctx ),
      alpha( std::move( alpha_in ) ), beta( std::move( beta_in ) )
{
    if( world() == nullptr ) {
        bind_world( alpha ? alpha->world() : nullptr );
        if( world() == nullptr && beta ) {
            bind_world( beta->world() );
        }
    }
    if( alpha && beta ) {
        alpha->bind_interlocutor(
            beta->get_const_character() ? beta->getID() : character_id(),
            beta->get_character() );
        beta->bind_interlocutor(
            alpha->get_const_character() ? alpha->getID() : character_id(),
            alpha->get_character() );
        if( alpha->get_const_character() ) {
            missions_assigned = beta->assigned_missions();
        }
    }
}
