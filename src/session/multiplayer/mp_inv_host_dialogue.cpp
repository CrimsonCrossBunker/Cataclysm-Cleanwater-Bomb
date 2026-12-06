#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_location.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/creature.h"
#include "domains/items/flag.h"
#include "domains/systems/input_enums.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_npc_trade.h"
#include "domains/npc/npc_radio.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/enums.h"
#include "domains/dialogue/dialogue.h"

#include "domains/creatures/mtype.h"
#include "domains/character/subbodypart.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_sim_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_AIM( "ACT_AIM" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static bool can_call_npc( const map &here, const Character &who, const npc &target )
{
    if( &target == &who || target.is_dead() || target.is_hallucination() ||
        is_player_proxy( target ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    const auto *sim = world != nullptr ? world->sim_ops() : nullptr;
    const std::vector<int> followers = sim != nullptr ? sim->follower_ids() : std::vector<int>{};
    const bool follower = target.is_ally( who ) &&
                          std::find( followers.begin(), followers.end(),
                                     target.getID().get_value() ) != followers.end();
    if( !follower && !npc_radio::knows_representative( who, target ) ) {
        return false;
    }
    return ( follower && npc_radio::can_contact( here, who, target ) ) ||
           npc_radio::can_radio_contact( who, target ) == npc_radio::radio_contact_result::YES;
}

static bool can_address_dialogue_target( const map &here, const Character &who,
        const Creature &target )
{
    return target.posz() == who.posz() && here.inbounds( target.pos_abs() ) &&
           rl_dist( who.pos_abs(), target.pos_abs() ) <= SEEX * 2 &&
           who.sees( here, target.pos_bub( here ) );
}

using npc_wardrobe = std::vector<std::tuple<int64_t, itype_id, side, int>>;

static npc_wardrobe current_npc_wardrobe( npc &recipient, const ccb::sim::WorldRuntime *fallback_world )
{
    npc_wardrobe clothes;
    const ccb::sim::WorldRuntime *const world =
        recipient.world() != nullptr ? recipient.world() : fallback_world;
    const auto *ops = world != nullptr ? world->session_domain_ops() : nullptr;
    if( ops == nullptr ) {
        return clothes;
    }
    for( const item_location &loc : ops->top_items_loc( recipient ) ) {
        if( loc && recipient.is_worn( *loc ) ) {
            clothes.emplace_back( loc->uid().get_value(), loc->typeId(),
                                  static_cast<side>( ops->item_armor_side_int( *loc ) ), loc->damage() );
        }
    }
    return clothes;
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

struct owned_npc_item_offer {
    bool use_item;
    std::optional<item_source> replacement_source;
    itype_id offered_type;
    int offered_count = 0;
    npc_wardrobe wardrobe;
    std::string refused_reason;
};

struct owned_dialogue_session {
    uint64_t session_id = 0;
    bool radio_contact = false;
    bool is_computer = false;
    bool is_not_conversation = false;
    std::string remote_name;
    dialogue session;
    dialogue_view_prompt current_prompt;
    std::variant<std::monostate, npc_trade_session, dialogue_seminar_request, owned_npc_item_offer>
    modal;
    std::optional<talk_topic> after_modal;
    std::string modal_response;
    int64_t last_modal_id = 0;
    bool trade_uses_delegate = false;

    owned_dialogue_session( uint64_t id, std::unique_ptr<talker> alpha,
                            std::unique_ptr<talker> beta, bool radio, bool is_computer_,
                            bool is_not_conversation_, std::string remote )
        : session_id( id ), radio_contact( radio ), is_computer( is_computer_ ),
          is_not_conversation( is_not_conversation_ ), remote_name( std::move( remote ) ),
          session( std::move( alpha ), std::move( beta ), {} ) {
        session.enable_remote_prompts();
    }

    ~owned_dialogue_session() {
        cancel();
    }

    std::string activity_id() const {
        return "dialogue:" + std::to_string( session_id );
    }

    const dialogue_view_prompt &prompt() const {
        return current_prompt;
    }

    bool participants_alive() const {
        const Character *alpha = session.actor( false ) ?
                                 session.actor( false )->get_const_character() : nullptr;
        const Creature *beta = session.actor( true ) ?
                               session.actor( true )->get_const_creature() : nullptr;
        return alpha != nullptr && !alpha->is_dead_state() && beta != nullptr &&
               !beta->is_dead_state();
    }

    void snapshot_prompt( const std::string &player_response, bool append_challenge ) {
        const Character *alpha_char = session.actor( false ) ?
                                      session.actor( false )->get_const_character() : nullptr;
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine(
                    alpha_char != nullptr ? alpha_char->world() : nullptr ) );
        current_prompt = {};
        current_prompt.session_id = session_id;
        current_prompt.response_revision = session.response_revision();
        current_prompt.speaker_name = session.speaker_name( is_not_conversation, remote_name );
        npc *npc_actor = session.actor( true ) ? session.actor( true )->get_npc() : nullptr;
        current_prompt.speaker_color = string_from_color(
                                           npc_actor ? npc_actor->basic_symbol_color() : c_red );
        current_prompt.challenge = session.prepared_challenge();
        current_prompt.player_response = player_response;
        current_prompt.remote_name = remote_name;
        current_prompt.is_computer = is_computer;
        current_prompt.is_not_conversation = is_not_conversation;
        current_prompt.is_remote = !remote_name.empty();
        current_prompt.append_challenge = append_challenge;
        current_prompt.options.reserve( session.responses.size() );
        for( std::size_t i = 0; i < session.responses.size(); ++i ) {
            talk_response &response = session.responses[i];
            const dialogue_option_line line = response.create_option_line(
                                                  session, "", is_computer );
            const std::set<dialogue_consequence> consequences =
                response.get_consequences( session );
            dialogue_view_option option;
            option.text = line.text;
            option.color = string_from_color( line.color );
            option.selectable = !( i < session.response_condition_exists.size() &&
                                   i < session.response_condition_eval.size() &&
                                   session.response_condition_exists[i] &&
                                   !session.response_condition_eval[i] );
            option.confirm_hostile = consequences.count( dialogue_consequence::hostile ) > 0;
            option.confirm_helpless = consequences.count( dialogue_consequence::helpless ) > 0;
            option.quit_candidate = option.selectable &&
                                    response.trial.calc_chance( session ) >= 100 &&
                                    response.success.effects.empty() &&
                                    response.success.next_topic.id == "TALK_DONE";
            current_prompt.options.push_back( std::move( option ) );
        }
    }

    template<typename Fn>
    auto with_radio_context( ccb::sim::WorldRuntime *world, Fn &&fn ) -> decltype( fn() ) {
        if( world != nullptr && world->primary_avatar() != nullptr &&
            world->session_domain_ops() != nullptr ) {
            Character &you = world->u();
            bool &radio_flag = world->session_domain_ops()->dialogue_by_radio( you );
            std::string &remote_label =
                world->session_domain_ops()->dialogue_remote_name( you );
            const restore_on_out_of_scope restore_radio( radio_flag );
            const restore_on_out_of_scope restore_remote_name( remote_label );
            radio_flag = radio_contact;
            remote_label = remote_name;
            return fn();
        }
        return fn();
    }

    void finish( Character &who ) {
        modal.emplace<std::monostate>();
        const character_action_guard actor( who );
        with_radio_context( who.world(), [&]() {
            const activity_execution previous = who.mind().activity.execution();
            who.mind().activity.set_execution( activity_execution::authoritative );
            const on_out_of_scope restore_execution( [&]() {
                if( actor ) {
                    who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative :
                                                       previous );
                }
            } );
            session.finish_conversation();
            if( actor && who.mind().activity.id() == ACT_AIM && !who.has_weapon() ) {
                who.cancel_activity();
            }
        } );
    }

    void cancel() {
        modal.emplace<std::monostate>();
        if( session.conversation_active() ) {
            Character *alpha_char = session.actor( false ) ? session.actor( false )->get_character() : nullptr;
            with_radio_context( alpha_char != nullptr ? alpha_char->world() : nullptr, [&]() {
                if( session.reason.empty() ) {
                    session.reason = "cancelled";
                }
                session.finish_conversation();
            } );
        }
    }

    npc *trade_provider() const {
        npc *provider = session.actor( true )->get_npc();
        return provider && trade_uses_delegate ? &provider->get_trade_delegate() : provider;
    }

    bool open_pending_prompt( Character &who, const map &here,
                              const std::optional<talk_topic> &next, const std::string &chosen_text ) {
        auto request = session.take_remote_request();
        if( !request || !who.has_native_player_control() ||
            last_modal_id == std::numeric_limits<int64_t>::max() ) {
            return false;
        }

        dialogue_view_prompt prompt;
        prompt.session_id = session_id;
        prompt.response_revision = session.response_revision();
        prompt.append_challenge = false;
        const int64_t id = ++last_modal_id;
        if( auto *trade_request = std::get_if<dialogue_trade_request>( &*request ) ) {
            trade_uses_delegate = trade_request->use_delegate;
            npc *provider = trade_provider();
            if( !provider ) {
                return false;
            }
            auto &trade = modal.emplace<npc_trade_session>( who, *provider, here, id,
                std::move( *trade_request ) );
            if( !trade.belongs_to( who, *provider, here ) || !participants_alive() ) {
                modal.emplace<std::monostate>();
                return false;
            }
            prompt.trade = std::make_shared<npc_trade_prompt>( trade.prompt() );
        } else if( auto *seminar = std::get_if<dialogue_seminar_request>( &*request ) ) {
            auto candidates = seminar->candidates();
            if( candidates.empty() ) {
                return false;
            }
            prompt.seminar = npc_seminar_prompt{ id, {}, std::move( candidates ) };
            modal.emplace<dialogue_seminar_request>( std::move( *seminar ) );
        } else {
            npc *recipient = session.actor( true )->get_npc();
            if( !recipient || !can_offer_npc_item( who, *recipient, here ) ) {
                session.reason = _( "Move closer to hand over the item." );
                return false;
            }
            prompt.item_offer = npc_item_offer_prompt{ id, {} };
            owned_npc_item_offer offer{};
            offer.use_item = std::get<dialogue_item_offer_request>( *request ).use_item;
            modal.emplace<owned_npc_item_offer>( std::move( offer ) );
        }
        after_modal = next;
        modal_response = chosen_text;
        current_prompt = std::move( prompt );
        return true;
    }

    bool finish_modal( Character &who, const map &here ) {
        auto next = std::exchange( after_modal, std::nullopt );
        std::string chosen_text = std::exchange( modal_response, std::string{} );
        modal.emplace<std::monostate>();
        return open_pending_prompt( who, here, next, chosen_text ) ||
               resume( who, here, std::move( next ), chosen_text );
    }

    bool choose_item_offer( Character &who, map &here, const JsonObject &choice,
                            owned_npc_item_offer &offer, inventory_activity_host_state &state ) {
        if( !current_prompt.item_offer || !choice.has_member( "id" ) ||
            choice.get_int64( "id" ) != current_prompt.item_offer->id ) {
            return true;
        }
        if( choice.get_bool( "cancel", false ) ) {
            session.reason = offer.replacement_source ? offer.refused_reason : _( "No item was offered." );
            return finish_modal( who, here );
        }
        npc *recipient = session.actor( true ) ? session.actor( true )->get_npc() : nullptr;
        if( !recipient || !can_offer_npc_item( who, *recipient, here ) ) {
            session.reason = _( "Move closer to hand over the item." );
            return finish_modal( who, here );
        }

        item_source source;
        const bool replacing = offer.replacement_source.has_value();
        if( replacing ) {
            if( !choice.has_bool( "replace_armor" ) ) {
                return true;
            }
            if( !choice.get_bool( "replace_armor" ) ) {
                session.reason = offer.refused_reason;
                return finish_modal( who, here );
            }
            source = *offer.replacement_source;
        } else if( !choice.has_object( "source" ) || !choice.read( "source", source, true ) ) {
            return true;
        }

        item_location loc = source.kind == "carried" ? resolve_item_source( who, here, source ) :
                            item_location();
        if( !loc || !loc.held_by( who ) ) {
            session.reason = _( "You are not carrying that item." );
            return finish_modal( who, here );
        }
        const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        if( replacing && ( loc->typeId() != offer.offered_type || loc->count() != offer.offered_count ||
                           current_npc_wardrobe( *recipient, world ) != offer.wardrobe ) ) {
            session.reason = _( "The equipment changed before you could hand it over." );
            return finish_modal( who, here );
        }

        const character_action_guard donor( who );
        const character_action_guard recipient_lifetime( *recipient );
        const tripoint_abs_ms recipient_position = recipient->pos_abs();
        talker_npc recipient_talker( recipient );
        recipient_talker.bind_interlocutor( who.getID(), &who );
        const npc_item_offer_result result = recipient_talker.offer_item(
                loc, offer.use_item, replacing ? std::optional<bool>( true ) : std::nullopt );
        if( !donor || !recipient_lifetime || !participants_alive() ) {
            cancel();
            return false;
        }
        if( result.needs_replacement && loc && loc.held_by( who ) &&
            last_modal_id < std::numeric_limits<int64_t>::max() ) {
            offer.replacement_source = capture_item_source( who, loc );
            offer.offered_type = loc->typeId();
            offer.offered_count = loc->count();
            offer.wardrobe = current_npc_wardrobe( *recipient, world );
            offer.refused_reason = result.reason;
            current_prompt.item_offer = npc_item_offer_prompt{
                ++last_modal_id, result.reason + _( " Should I take something off?" )
            };
            return true;
        }
        state.changed_tiles.push_back( recipient_position );
        refresh_vehicles_at_changed_tiles( here, state );
        session.reason = result.reason;
        return finish_modal( who, here );
    }

    bool resume( Character &who, const map &here, std::optional<talk_topic> next,
                 const std::string &chosen_text ) {
        const character_action_guard actor( who );
        if( actor && participants_alive() &&
            ( !next || session.advance_conversation( std::move( *next ) ) ) &&
            !session.done && session.prepare_topic() && actor && participants_alive() ) {
            if( !open_pending_prompt( who, here, std::nullopt, chosen_text ) ) {
                if( !actor || !participants_alive() ) {
                    cancel();
                    return false;
                }
                snapshot_prompt( chosen_text, true );
            }
            return true;
        }
        if( actor ) {
            finish( who );
        } else {
            cancel();
        }
        return false;
    }

    bool start( Character &who, const map &here ) {
        const character_action_guard actor( who );
        return with_radio_context( who.world() != nullptr ? who.world() : here.world(), [&]() -> bool {
            const activity_execution previous = who.mind().activity.execution();
            who.mind().activity.set_execution( activity_execution::authoritative );
            const on_out_of_scope restore_execution( [&]() {
                if( actor ) {
                    who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative :
                                                       previous );
                }
            } );
            if( session.begin_conversation( radio_contact, "", false ) !=
                dialogue_start_result::started ) {
                return false;
            }
            return actor && resume( who, here, std::nullopt, {} );
        } );
    }

    bool choose_seminar( Character &who, map &here, const JsonObject &request,
                         dialogue_seminar_request &seminar,
                         const character_action_guard &actor ) {
        if( !request.has_object( "npc_seminar" ) || !current_prompt.seminar ) {
            return true;
        }
        const JsonObject choice = request.get_object( "npc_seminar" );
        choice.allow_omitted_members();
        if( !choice.has_member( "id" ) || choice.get_int64( "id" ) != current_prompt.seminar->id ||
            !choice.has_array( "participants" ) ||
            choice.get_array( "participants" ).size() > current_prompt.seminar->candidates.size() ) {
            return true;
        }
        std::vector<character_id> chosen;
        if( !choice.read( "participants", chosen, true ) ) {
            return true;
        }
        if( chosen.empty() ) {
            return finish_modal( who, here );
        }

        const auto &candidates = current_prompt.seminar->candidates;
        const bool was_offered = std::all_of( chosen.begin(), chosen.end(), [&]( character_id id ) {
            return std::any_of( candidates.begin(), candidates.end(), [id]( const auto & candidate ) {
                return candidate.first == id;
            } );
        } );
        dialogue_seminar_request enrollment = std::move( seminar );
        modal.emplace<std::monostate>();
        const bool accepted = was_offered && enrollment.enroll( session, chosen );
        if( !actor || !participants_alive() ) {
            cancel();
            return false;
        }
        if( accepted || last_modal_id == std::numeric_limits<int64_t>::max() ) {
            return finish_modal( who, here );
        }
        current_prompt.seminar = npc_seminar_prompt{
            ++last_modal_id, _( "Those participants are no longer available." ), enrollment.candidates()
        };
        modal.emplace<dialogue_seminar_request>( std::move( enrollment ) );
        return true;
    }

    bool choose_dialogue_response( Character &who, map &here, const JsonObject &request,
                                   uint64_t revision, const character_action_guard &actor ) {
        std::optional<talk_topic> selected;
        std::string chosen_text;
        if( request.has_string( "special_action" ) ) {
            selected = session.select_special_talk(
                           request.get_string( "special_action" ), revision,
                           is_computer, is_not_conversation, !remote_name.empty() );
            if( !selected ) {
                return true;
            }
        } else if( request.has_int( "response_index" ) ) {
            const int raw_index = request.get_int( "response_index", -1 );
            if( raw_index < 0 ) {
                return true;
            }
            const std::size_t index = static_cast<std::size_t>( raw_index );
            if( index >= current_prompt.options.size() ||
                !current_prompt.options[index].selectable ) {
                return true;
            }
            chosen_text = current_prompt.options[index].text;
            selected = session.select_response( index, revision, false );
            if( !selected ) {
                if( !actor || !participants_alive() || session.done ) {
                    if( actor ) {
                        finish( who );
                    } else {
                        cancel();
                    }
                    return false;
                }
                if( !session.responses_pending() ) {
                    if( session.topic_stack.empty() ) {
                        finish( who );
                        return false;
                    }
                    session.gen_responses( session.topic_stack.back() );
                    if( session.responses.empty() ) {
                        finish( who );
                        return false;
                    }
                    snapshot_prompt( {}, false );
                }
                return true;
            }
        } else {
            return true;
        }
        if( !actor ) {
            cancel();
            return false;
        }
        return open_pending_prompt( who, here, selected, chosen_text ) ||
               ( actor && resume( who, here, std::move( selected ), chosen_text ) );
    }

    bool choose( Character &who, map &here, const JsonObject &request,
                 inventory_activity_host_state &state ) {
        if( request.has_member( "debug" ) || request.has_member( "debug_topic" ) ||
            request.has_member( "force_debug_topic" ) ||
            request.has_member( "debug_allow_unavailable" ) ||
            request.has_member( "topic" ) || request.has_member( "effect" ) ) {
            return true;
        }
        if( !participants_alive() ||
            session.const_actor( false )->get_const_character() != &who ) {
            finish( who );
            return false;
        }
        const Creature &target = *session.const_actor( true )->get_const_creature();
        const int64_t raw_session = request.has_member( "dialogue_session" ) ?
                                    request.get_int64( "dialogue_session" ) : 0;
        const int64_t raw_revision = request.has_member( "response_revision" ) ?
                                     request.get_int64( "response_revision" ) : 0;
        if( raw_session <= 0 || static_cast<uint64_t>( raw_session ) != session_id ||
            raw_revision <= 0 || static_cast<uint64_t>( raw_revision ) != session.response_revision() ) {
            return true;
        }
        if( radio_contact ) {
            const npc *contact = session.const_actor( true )->get_const_npc();
            if( contact == nullptr || !can_call_npc( here, who, *contact ) ) {
                finish( who );
                return false;
            }
        } else if( !can_address_dialogue_target( here, who, target ) ) {
            finish( who );
            return false;
        }
        const uint64_t revision = static_cast<uint64_t>( raw_revision );
        const character_action_guard actor( who );
        return with_radio_context( who.world() != nullptr ? who.world() : here.world(), [&]() -> bool {
            const activity_execution previous = who.mind().activity.execution();
            who.mind().activity.set_execution( activity_execution::authoritative );
            const on_out_of_scope restore_execution( [&]() {
                if( actor ) {
                    who.mind().activity.set_execution( who.mind().activity ? activity_execution::authoritative :
                                                       previous );
                }
            } );

            if( auto *offer = std::get_if<owned_npc_item_offer>( &modal ) ) {
                if( !request.has_object( "npc_item_offer" ) ) {
                    return true;
                }
                const JsonObject choice = request.get_object( "npc_item_offer" );
                choice.allow_omitted_members();
                return choose_item_offer( who, here, choice, *offer, state );
            }
            if( auto *seminar = std::get_if<dialogue_seminar_request>( &modal ) ) {
                return choose_seminar( who, here, request, *seminar, actor );
            }
            if( auto *trade = std::get_if<npc_trade_session>( &modal ) ) {
                npc_trade_choice choice;
                if( !request.has_object( "npc_trade" ) || !request.read( "npc_trade", choice, true ) ) {
                    return true;
                }
                npc *provider = trade_provider();
                if( provider && trade->apply( who, *provider, here, choice, state.changed_tiles ) ) {
                    current_prompt.trade = std::make_shared<npc_trade_prompt>( trade->prompt() );
                    return true;
                }
                refresh_vehicles_at_changed_tiles( here, state );
                return actor && finish_modal( who, here );
            }
            return choose_dialogue_response( who, here, request, revision, actor );
        } );
    }
};
} // namespace cata_mp

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void start_owned_dialogue( Character &who, map &here, const JsonObject &request,
                           inventory_activity_host_state &state )
{
    if( who.mind().activity || state.dialogue_session || who.is_dead_state() || who.get_moves() <= 0 ||
        state.next_dialogue_session == std::numeric_limits<uint64_t>::max() ) {
        return;
    }
    if( request.has_member( "debug" ) || request.has_member( "debug_topic" ) ||
        request.has_member( "force_debug_topic" ) ||
        request.has_member( "debug_allow_unavailable" ) ||
        request.has_member( "topic" ) || request.has_member( "effect" ) ) {
        return;
    }
    if( who.has_trait( trait_PROF_FOODP ) &&
        !( who.is_wearing( itype_foodperson_mask ) ||
           who.is_wearing( itype_foodperson_mask_on ) ) ) {
        who.add_msg_if_player( m_warning, _( "You can't speak without your face!" ) );
        return;
    }
    const bool radio_contact = request.get_bool( "radio_contact", false );
    const bool is_computer = !radio_contact && request.get_bool( "is_computer", false );
    const bool is_not_conversation = !radio_contact && request.get_bool( "is_not_conversation", false );
    std::string remote_name = radio_contact ? std::string() : request.get_string( "remote_name", "" );

    std::unique_ptr<talker> beta;
    if( request.has_int( "target_npc" ) ) {
        const int raw_id = request.get_int( "target_npc", -1 );
        if( raw_id <= 0 ) {
            return;
        }
        const character_id target_id( raw_id );
        ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
        npc *guy = ( world != nullptr && world->creatures() != nullptr ) ?
                   ( radio_contact ? world->creatures()->find_npc( target_id ) :
                     world->creatures()->critter_by_id<npc>( target_id ) ) : nullptr;
        if( !guy || guy == &who || guy->is_dead() || guy->is_hallucination() ||
            is_player_proxy( *guy ) ) {
            return;
        }
        if( radio_contact ) {
            if( !can_call_npc( here, who, *guy ) ) {
                who.add_msg_if_player( m_warning, _( "You cannot contact this NPC right now." ) );
                return;
            }
            remote_name = guy->chatbin.talk_radio;
        } else if( !can_address_dialogue_target( here, who, *guy ) ) {
            return;
        }
        beta = talker::create( *guy );
    } else if( request.has_member( "target" ) && !radio_contact ) {
        tripoint_abs_ms target_pos;
        request.read( "target", target_pos, true );
        if( !here.inbounds( target_pos ) ) {
            return;
        }
        ccb::sim::WorldRuntime *const world = here.world() != nullptr ? here.world() : who.world();
        Creature *critter = ( world != nullptr && world->creatures() != nullptr ) ?
                            world->creatures()->creature_at( here.get_bub( target_pos ) ) : nullptr;
        if( critter != nullptr && critter->can_converse_with_player() ) {
            const diag_value *proxy_tag = critter->maybe_get_value( "mp_proxy" );
            const bool proxy = proxy_tag != nullptr && proxy_tag->is_str() && proxy_tag->str() == "1";
            if( critter == &who || critter->is_dead_state() ||
                ( critter->has_multi_part_anatomy() && ( critter->is_hallucination() || proxy ) ) ||
                !can_address_dialogue_target( here, who, *critter ) ) {
                return;
            }
            beta = critter->make_talker();
        }
    }
    if( !beta ) {
        return;
    }

    auto session = std::make_shared<owned_dialogue_session>(
                       ++state.next_dialogue_session, talker::create( who ), std::move( beta ),
                       radio_contact, is_computer, is_not_conversation, remote_name );
    if( session->start( who, here ) ) {
        state.dialogue_session = std::move( session );
    }
}

bool dialogue_session_participants_alive( const owned_dialogue_session &ds )
{
    return ds.participants_alive();
}

void dialogue_session_finish( owned_dialogue_session &ds, Character &who )
{
    ds.finish( who );
}

std::string dialogue_session_activity_id( const owned_dialogue_session &ds )
{
    return ds.activity_id();
}

void dialogue_session_cancel( owned_dialogue_session &ds )
{
    ds.cancel();
}

bool dialogue_session_choose( owned_dialogue_session &ds, Character &who, map &here,
                              const JsonObject &request, inventory_activity_host_state &state )
{
    return ds.choose( who, here, request, state );
}

const dialogue_view_prompt &dialogue_session_prompt( const owned_dialogue_session &ds )
{
    return ds.prompt();
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
