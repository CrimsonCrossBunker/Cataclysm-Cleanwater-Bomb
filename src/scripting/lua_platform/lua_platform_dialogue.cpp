#include "scripting/lua_platform/lua_platform_dialogue.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/items/flag.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

#include "domains/creatures/creature.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation_gendered.h"

#include "scripting/lua_platform/dialogue/dialogue_internal.h"
#include "domains/items/item_reload.h"

namespace cata::lua_platform::dialogue
{
using namespace dialogue_detail;

struct context::state {
    lua_State *lua_state = nullptr;
    std::string topic_id;
    bool allow_write = false;
    bool response_action_phase = false;
    std::string invalid_context_message;
    actor_converter convert_actor;
    dialogue_session_ptr session;
    game_handle_runtime runtime_identity;
    std::size_t world_generation = 0;
    std::shared_ptr<dialogue_context_lifetime> context_lifetime;
    native_callback_talker speaker_snapshot;
    native_callback_talker interlocutor_snapshot;

    ::dialogue *dialogue_ptr() const noexcept {
        return context_lifetime ? context_lifetime->dialogue_ptr() : nullptr;
    }

    ::dialogue &dialogue_ref() const {
        return *dialogue_ptr();
    }
};

namespace
{

talk_trial make_native_dialogue_trial(
    const std::string &kind, const int difficulty,
    const std::string &requested_skill )
{
    talk_trial result;
    result.difficulty = difficulty;
    if( kind == "none" ) {
        result.type = TALK_TRIAL_NONE;
    } else if( kind == "lie" ) {
        result.type = TALK_TRIAL_LIE;
    } else if( kind == "persuade" ) {
        result.type = TALK_TRIAL_PERSUADE;
    } else if( kind == "intimidate" ) {
        result.type = TALK_TRIAL_INTIMIDATE;
    } else if( kind == "skill_check" ) {
        const skill_id skill( requested_skill );
        if( requested_skill.empty() || !skill.is_valid() ) {
            throw std::invalid_argument(
                "dialogue skill trial requires a valid skill id" );
        }
        result.type = TALK_TRIAL_SKILL_CHECK;
        result.skill_required = requested_skill;
        return result;
    } else {
        throw std::invalid_argument(
            "dialogue trial kind must be none, lie, persuade, intimidate, or skill_check" );
    }
    if( !requested_skill.empty() ) {
        throw std::invalid_argument(
            "dialogue trial skill is only valid for skill_check" );
    }
    return result;
}

} // namespace

context::context( lua_State *const lua_state, ::dialogue &d, std::string topic_id,
                  const bool allow_write, std::string invalid_context_message,
                  actor_converter convert_actor,
                  dialogue_session_ptr session,
                  game_handle_runtime runtime_identity,
                  const std::size_t world_generation,
                  const bool response_action_phase )
    : state_( std::make_shared<state>() )
{
    state_->lua_state = lua_state;
    state_->topic_id = std::move( topic_id );
    state_->allow_write = allow_write;
    state_->response_action_phase = response_action_phase;
    state_->invalid_context_message = std::move( invalid_context_message );
    state_->convert_actor = std::move( convert_actor );
    state_->session = session ? std::move( session ) :
                      session_for( d, state_->topic_id, runtime_identity,
                                   world_generation );
    state_->runtime_identity = std::move( runtime_identity );
    state_->world_generation = world_generation;
    state_->context_lifetime = std::make_shared<dialogue_context_lifetime>();
    state_->context_lifetime->native = &d;
    if( const std::shared_ptr<dialogue_lifetime> lifetime = active_lifetime_for( d ) ) {
        lifetime->contexts.push_back( state_->context_lifetime );
    } else {
        state_->context_lifetime->retire();
    }
    if( state_->session ) {
        state_->session->contexts_.push_back( state_->context_lifetime );
        if( !state_->session->active() ) {
            state_->context_lifetime->retire();
        }
    }
    if( state_->session ) {
        state_->speaker_snapshot = state_->session->speaker_snapshot();
        state_->interlocutor_snapshot = state_->session->interlocutor_snapshot();
    }
}

bool context::valid() const noexcept
{
    return state_ != nullptr && state_->dialogue_ptr() != nullptr &&
           state_->session != nullptr &&
           state_->session->active_for( state_->topic_id, state_->runtime_identity,
                                        state_->world_generation, state_->dialogue_ptr() );
}

std::optional<game_handle_error> context::validation_error() const
{
    if( state_ == nullptr || state_->session == nullptr ) {
        return game_handle_error {
            "stale_identity", "Lua dialogue context is no longer valid"
        };
    }
    const ::dialogue *native_dialogue = state_->dialogue_ptr();
    if( native_dialogue == nullptr ) {
        return game_handle_error {
            "destroyed", "Lua dialogue context native dialogue lifetime is no longer valid"
        };
    }
    if( const std::optional<game_handle_error> error = state_->session->validation_error(
            native_dialogue, state_->runtime_identity, state_->world_generation ) ) {
        return error;
    }
    if( !state_->session->active_for( state_->topic_id, state_->runtime_identity,
                                      state_->world_generation, native_dialogue ) ) {
        return game_handle_error {
            "stale_identity", "Lua dialogue context topic or participant is no longer live"
        };
    }
    return std::nullopt;
}

void context::invalidate() noexcept
{
    if( state_ != nullptr && state_->context_lifetime ) {
        state_->context_lifetime->retire();
    }
}

std::uint64_t context::generation() const
{
    return require_state().session->generation();
}

context::state &context::require_state() const
{
    if( !valid() ) {
        throw std::runtime_error( state_ == nullptr ?
                                  "Lua dialogue context is no longer valid" :
                                  state_->invalid_context_message );
    }
    return *state_;
}

context::state &context::require_write_state() const
{
    state &result = require_state();
    if( !result.allow_write ) {
        throw std::runtime_error(
            "Lua dialogue mutation requires an active Platform write callback" );
    }
    return result;
}

context::state &context::require_action_write_state() const
{
    state &result = require_write_state();
    if( !result.response_action_phase ) {
        throw std::runtime_error(
            "native dialogue effects require an active on_action callback" );
    }
    return result;
}

std::string context::topic() const
{
    return require_state().topic_id;
}

std::string context::topic_item() const
{
    return require_state().dialogue_ref().cur_item.str();
}

std::string context::sample_technique( const bool critical, const bool dodge_counter,
                                       const bool block_counter, const sol::object &blacklist ) const
{
    const ::dialogue &d = require_state().dialogue_ref();
    const std::vector<matec_id> excluded = detail::read_technique_blacklist(
            blacklist, "dialogue context sample_technique" );
    const const_talker *alpha = d.has_alpha ? d.const_actor( false ) : nullptr;
    const const_talker *beta = d.has_beta ? d.const_actor( true ) : nullptr;
    const Creature *target = beta ? beta->get_const_creature() : nullptr;
    if( alpha == nullptr || target == nullptr ) {
        throw std::invalid_argument(
            "dialogue context sample_technique requires a speaker and a Creature interlocutor" );
    }
    // Native selection is allowed in dialogue predicates. It advances the
    // shared RNG but does not execute an attack or retain either participant.
    return alpha->get_random_technique( *target, critical, dodge_counter, block_counter,
                                        excluded ).str();
}

bool context::has_speaker() const
{
    return require_state().speaker_snapshot.present;
}

bool context::has_interlocutor() const
{
    return require_state().interlocutor_snapshot.present;
}

bool context::interlocutor_at_safe_space() const
{
    const state &current = require_state();
    const ::dialogue &d = current.dialogue_ref();
    if( !d.has_beta ) {
        return false;
    }
    const const_talker *const beta = d.const_actor( true );
    if( beta == nullptr ) {
        return false;
    }
    const Creature *const beta_creature = beta->get_const_creature();
    ccb::sim::WorldRuntime *const fallback_world = current.runtime_identity.world_runtime();
    overmapbuffer *const omb = ( beta_creature != nullptr && beta_creature->world() != nullptr )
                               ? beta_creature->world()->overmaps()
                               : ( fallback_world != nullptr ? fallback_world->overmaps() : nullptr );
    return omb != nullptr && omb->is_safe( beta->pos_abs_omt() ) &&
           beta->is_safe();
}

std::size_t context::assigned_mission_count() const
{
    return require_state().dialogue_ref().missions_assigned.size();
}

void context::clear_selected_mission() const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    mission_dialogue::clear_selected_mission( d );
}

void context::succeed_selected_mission() const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    mission_dialogue::succeed_selected_mission( d );
}

void context::fail_selected_mission() const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    mission_dialogue::fail_selected_mission( d );
}

void context::end_interlocutor_conversation() const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    if( !d.has_beta ) {
        return;
    }
    talker *const interlocutor = d.actor( true );
    if( interlocutor == nullptr ) {
        return;
    }
    npc *const provider = interlocutor->get_npc();
    if( provider != nullptr ) {
        talk_function::end_conversation( *provider );
    }
}

void context::start_trade() const
{
    talk_function::start_trade_for_dialogue( require_action_write_state().dialogue_ref() );
}

void context::set_speaker_variable_string( const std::string &key, const std::string &value ) const
{
    const state &current = require_action_write_state();
    ::dialogue &d = current.dialogue_ref();
    if( d.has_alpha ) {
        talker *const speaker = d.actor( false );
        speaker->set_value( key, value );
        ccb::sim::WorldRuntime *const world =
            speaker->world() != nullptr ? speaker->world() : current.runtime_identity.world_runtime();
        if( world != nullptr && world->events() != nullptr ) {
            ( *world->events() ).send<event_type::u_var_changed>( key, value );
        }
    }
}

void context::set_interlocutor_variable_string( const std::string &key,
        const std::string &value ) const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    if( d.has_beta ) {
        if( talker *const interlocutor = d.actor( true ) ) {
            interlocutor->set_value( key, value );
        }
    }
}

void context::grant_item_to_speaker( const script_game_id &item_type ) const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    if( item_type.kind() != "item" || item_type.value().empty() ||
        item_type.value().size() > 256 ||
        item_type.value().find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "dialogue grant_item_to_speaker requires a bounded GameId<item>" );
    }
    const itype_id native_type( item_type.value() );
    if( !native_type.is_valid() ) {
        throw std::invalid_argument(
            "dialogue grant_item_to_speaker requires a registered item type" );
    }
    talker *const speaker = d.has_alpha ? d.actor( false ) : nullptr;
    if( speaker == nullptr ) {
        throw std::runtime_error(
            "dialogue grant_item_to_speaker requires a live native speaker" );
    }

    // This is the no-parameter TALK u_spawn_item path: count defaults to one,
    // the actor is dialogue alpha, and Character talkers own native
    // i_add_or_drop (including its inventory/map fallback).
    item received( native_type, calendar::now( d.world() != nullptr ? d.world() :
                   ( speaker->get_const_character() != nullptr ? speaker->get_const_character()->world() :
                     nullptr ) ) );
    if( received.has_flag( flag_PRESERVE_SPAWN_LOC ) ) {
        ccb::domains::items::preserve_location( received,  speaker->pos_abs() );
    }
    if( received.count_by_charges() ) {
        received.charges = 1;
    } else {
        const itype_id default_ammo = received.ammo_default();
        if( !default_ammo.is_null() ) {
            received.ammo_set( default_ammo );
        }
    }
    speaker->i_add_or_drop( received );

    if( d.has_beta ) {
        talker *const interlocutor = d.actor( true );
        if( interlocutor != nullptr && !interlocutor->disp_name().empty() ) {
            //~ %1$s is the NPC name, %2$s is an item
            ccb::sim::prompts::notify_scripting_popup(
                "lua_platform_dialogue::give_item",
                string_format( _( "%1$s gives you a %2$s." ), interlocutor->disp_name(),
                               received.tname() ) );
        }
    }
    bump_item_query_mutation_epoch();
}

bool context::purchase_pet(
    const script_game_id &monster_type,
    const sol::optional<sol::table> &requested_options ) const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    if( monster_type.kind() != "monster" || monster_type.value().empty() ||
        monster_type.value().size() > 256 ||
        monster_type.value().find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "dialogue purchase_pet requires a bounded GameId<monster>" );
    }
    const mtype_id native_type( monster_type.value() );
    if( !native_type.is_valid() ) {
        throw std::invalid_argument(
            "dialogue purchase_pet requires a registered monster type" );
    }
    if( !d.has_beta ) {
        throw std::runtime_error(
            "dialogue purchase_pet requires a native interlocutor" );
    }

    int cost = 0;
    int count = 1;
    bool pacified = false;
    std::string name;
    if( requested_options ) {
        for( const auto &entry : *requested_options ) {
            const sol::object key_object = entry.first;
            if( key_object.get_type() != sol::type::string ) {
                throw std::invalid_argument(
                    "dialogue purchase_pet option keys must be strings" );
            }
            const std::string key = key_object.as<std::string>();
            const sol::object value = entry.second;
            if( key == "cost" || key == "count" ) {
                if( value.get_type() != sol::type::number ) {
                    throw std::invalid_argument(
                        "dialogue purchase_pet cost and count must be numbers" );
                }
                const double number = value.as<double>();
                if( !std::isfinite( number ) ||
                    number < std::numeric_limits<int>::min() ||
                    number > std::numeric_limits<int>::max() ) {
                    throw std::invalid_argument(
                        "dialogue purchase_pet cost and count must fit a native integer" );
                }
                // Native TALK's dbl_or_var values are implicitly converted to
                // the int arguments of talker::buy_monster (truncation toward zero).
                const int native_value = static_cast<int>( number );
                if( key == "cost" ) {
                    cost = native_value;
                } else {
                    count = native_value;
                }
            } else if( key == "pacified" ) {
                if( value.get_type() != sol::type::boolean ) {
                    throw std::invalid_argument(
                        "dialogue purchase_pet pacified must be a boolean" );
                }
                pacified = value.as<bool>();
            } else if( key == "name" ) {
                if( value.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "dialogue purchase_pet name must be a string" );
                }
                name = value.as<std::string>();
            } else {
                throw std::invalid_argument(
                    "dialogue purchase_pet received unknown option '" + key + "'" );
            }
        }
    }

    talker *const buyer = d.has_alpha ? d.actor( false ) : nullptr;
    talker *const seller = d.has_beta ? d.actor( true ) : nullptr;
    if( buyer == nullptr || seller == nullptr ) {
        throw std::runtime_error(
            "dialogue purchase_pet requires live alpha and beta talkers" );
    }

    // The native operation owns payment, placement, disposition, naming, and
    // feedback. In particular, a partial placement still returns its native
    // successful result, and an empty name remains untranslated and empty.
    return buyer->buy_monster( *seller, native_type, cost, count, pacified,
                               no_translation( name ) );
}

bool context::has_interlocutor_effect( const script_game_id &effect_type ) const
{
    const ::dialogue &d = require_state().dialogue_ref();
    if( effect_type.kind() != "effect" || effect_type.value().empty() ||
        effect_type.value().size() > 256 ||
        effect_type.value().find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "dialogue has_interlocutor_effect requires a bounded GameId<effect>" );
    }
    if( !effect_type.is_valid() ) {
        throw std::invalid_argument(
            "dialogue has_interlocutor_effect requires a registered effect type" );
    }
    if( !d.has_beta ) {
        return false;
    }
    const const_talker *const interlocutor = d.const_actor( true );
    if( interlocutor == nullptr ) {
        return false;
    }

    // Native TALK npc_has_effect uses dialogue.reason as an implicit body part
    // when the condition has no explicit bodypart member.
    bodypart_id body_part = bodypart_str_id::NULL_ID();
    if( !d.reason.empty() ) {
        body_part = bodypart_id( d.reason );
        if( !body_part.is_valid() ) {
            body_part = bodypart_str_id::NULL_ID();
        }
    }
    const effect active = interlocutor->get_effect(
                              efftype_id( effect_type.value() ), body_part );
    return !active.is_null() && active.get_intensity() >= -1;
}

bool context::by_radio() const
{
    return require_state().dialogue_ref().by_radio;
}

bool context::has_reason() const
{
    return !require_state().dialogue_ref().reason.empty();
}

std::string context::reason() const
{
    return require_state().dialogue_ref().reason;
}

std::string context::offer_item_to_interlocutor( const bool use_item ) const
{
    ::dialogue &d = require_action_write_state().dialogue_ref();
    if( !d.has_beta ) {
        throw std::runtime_error(
            "dialogue item offer requires a native interlocutor" );
    }
    talker *const interlocutor = d.actor( true );
    if( interlocutor == nullptr ) {
        throw std::runtime_error(
            "dialogue item offer requires a live native interlocutor" );
    }
    return d.offer_item_to_interlocutor( use_item );
}

int context::trial_chance( const std::string &kind, const int difficulty,
                           const std::string &skill ) const
{
    const talk_trial trial = make_native_dialogue_trial(
                                 kind, difficulty, skill );
    return trial.calc_chance( require_state().dialogue_ref() );
}

bool context::roll_trial( const std::string &kind, const int difficulty,
                          const std::string &skill ) const
{
    talk_trial trial = make_native_dialogue_trial(
                           kind, difficulty, skill );
    return trial.roll( require_write_state().dialogue_ref() );
}

std::string context::expand_text( const std::string &text,
                                  const std::string &item_id ) const
{
    ::dialogue &d = require_state().dialogue_ref();
    const_talker empty_participant;
    const const_talker &speaker = d.has_alpha ? *d.const_actor( false ) :
                                  empty_participant;
    const const_talker &interlocutor = d.has_beta ? *d.const_actor( true ) :
                                       empty_participant;
    std::string result = text;
    parse_tags( result, speaker, interlocutor, d,
                item_id.empty() ? itype_id::NULL_ID() : itype_id( item_id ) );
    return result;
}

std::string context::gendered_text( const std::string &text,
                                    const std::vector<std::string> &participants ) const
{
    const ::dialogue &d = require_state().dialogue_ref();
    GenderMap genders;
    for( const std::string &participant : participants ) {
        if( participant == "speaker" ) {
            if( d.has_alpha && d.const_actor( false ) != nullptr ) {
                genders["u"] = d.const_actor( false )->get_grammatical_genders();
            }
        } else if( participant == "interlocutor" ) {
            if( d.has_beta && d.const_actor( true ) != nullptr ) {
                genders["npc"] = d.const_actor( true )->get_grammatical_genders();
            }
        } else {
            throw std::invalid_argument( "dialogue gendered_text participants must be speaker or interlocutor" );
        }
    }
    return gettext_gendered( genders, text );
}

sol::object context::speaker() const
{
    state &current = require_state();
    if( !current.speaker_snapshot.present ) {
        return sol::make_object(
                   sol::state_view( current.lua_state ),
                   sol::lua_nil );
    }
    if( !current.convert_actor ) {
        throw std::runtime_error(
            "Lua dialogue actor conversion is unavailable" );
    }
    return current.convert_actor( current.speaker_snapshot );
}

sol::object context::interlocutor() const
{
    state &current = require_state();
    if( !current.interlocutor_snapshot.present ) {
        return sol::make_object(
                   sol::state_view( current.lua_state ),
                   sol::lua_nil );
    }
    if( !current.convert_actor ) {
        throw std::runtime_error(
            "Lua dialogue actor conversion is unavailable" );
    }
    return current.convert_actor( current.interlocutor_snapshot );
}

namespace
{
sol::object native_variable_string( lua_State *lua_state, const diag_value *value )
{
    sol::state_view lua( lua_state );
    // Presence is independent of the native string slot. Do not serialize
    // arrays or turn a present Null/type mismatch into a missing variable.
    return value == nullptr ? sol::make_object( lua, sol::lua_nil ) :
           sol::make_object( lua, value->str() );
}
} // namespace

sol::object context::get_string( const std::string &key ) const
{
    state &current = require_state();
    return native_variable_string( current.lua_state, current.dialogue_ref().maybe_get_value( key ) );
}

sol::object context::speaker_variable_string( const std::string &key ) const
{
    state &current = require_state();
    const ::dialogue &d = current.dialogue_ref();
    const const_talker *actor = d.has_alpha ? d.const_actor( false ) : nullptr;
    return native_variable_string( current.lua_state, actor ? actor->maybe_get_value( key ) : nullptr );
}

sol::object context::interlocutor_variable_string( const std::string &key ) const
{
    state &current = require_state();
    const ::dialogue &d = current.dialogue_ref();
    const const_talker *actor = d.has_beta ? d.const_actor( true ) : nullptr;
    return native_variable_string( current.lua_state, actor ? actor->maybe_get_value( key ) : nullptr );
}

sol::object context::get( const std::string &key ) const
{
    const ::dialogue &d = require_state().dialogue_ref();
    const diag_value *value = d.maybe_get_value( key );
    sol::state_view lua( require_state().lua_state );
    if( value == nullptr ) {
        return sol::make_object( lua, sol::lua_nil );
    }
    if( value->is_empty() ) {
        return sol::make_object( lua, script_null_value{} );
    }
    if( value->is_dbl() ) {
        return sol::make_object( lua, value->dbl() );
    }
    if( value->is_str() ) {
        return sol::make_object( lua, value->str() );
    }
    return sol::make_object( lua, value->to_string() );
}

void context::set( const std::string &key, const sol::object &value ) const
{
    ::dialogue &d = require_write_state().dialogue_ref();
    if( value.get_type() == sol::type::nil ) {
        d.remove_value( key );
    } else if( value.is<script_null_value>() ) {
        d.set_value( key, diag_value{} );
    } else if( value.get_type() == sol::type::number ) {
        d.set_value( key, value.as<double>() );
    } else if( value.get_type() == sol::type::string ) {
        d.set_value( key, value.as<std::string>() );
    } else if( value.get_type() == sol::type::boolean ) {
        d.set_value( key, value.as<bool>() ? "true" : "false" );
    } else {
        throw std::invalid_argument(
            "dialogue context values must be nil, string, number, or boolean" );
    }
}

void context::remove( const std::string &key ) const
{
    require_write_state().dialogue_ref().remove_value( key );
}

sol::object context::get_number( const std::string &key ) const
{
    state &current = require_state();
    const diag_value *value = current.dialogue_ref().maybe_get_value( key );
    sol::state_view lua( current.lua_state );
    if( value == nullptr ) {
        return sol::make_object( lua, sol::lua_nil );
    }
    return sol::make_object( lua, value->dbl() );
}

void context::set_conditional( const std::string &key, const bool value ) const
{
    ::dialogue &d = require_write_state().dialogue_ref();
    d.set_conditional( key, [value]( const const_dialogue & ) {
        return value;
    } );
}

bool context::evaluate_conditional( const std::string &key ) const
{
    const ::dialogue &d = require_state().dialogue_ref();
    return d.evaluate_conditional( key, d );
}

} // namespace cata::lua_platform::dialogue
