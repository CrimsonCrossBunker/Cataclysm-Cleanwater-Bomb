#include "activities/player_activity.h"

#include "activities/activity_actor.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <limits>
#include <memory>

#include "activities/activity_helpers.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "item.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/messages.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_control.h"

static const activity_id ACT_AIM( "ACT_AIM" );
static const activity_id ACT_CHOP_LOGS( "ACT_CHOP_LOGS" );
static const activity_id ACT_CHOP_PLANKS( "ACT_CHOP_PLANKS" );
static const activity_id ACT_CHOP_TREE( "ACT_CHOP_TREE" );
static const activity_id ACT_CLEAR_RUBBLE( "ACT_CLEAR_RUBBLE" );
static const activity_id ACT_HACKSAW( "ACT_HACKSAW" );
static const activity_id ACT_HEATING( "ACT_HEATING" );
static const activity_id ACT_INVOKE_ITEM( "ACT_INVOKE_ITEM" );
static const activity_id ACT_JACKHAMMER( "ACT_JACKHAMMER" );
static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_NULL( "ACT_NULL" );
static const activity_id ACT_PICKAXE( "ACT_PICKAXE" );
static const activity_id ACT_READ( "ACT_READ" );
static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );
static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
static const activity_id ACT_WORKOUT_ACTIVE( "ACT_WORKOUT_ACTIVE" );
static const activity_id ACT_WORKOUT_HARD( "ACT_WORKOUT_HARD" );
static const activity_id ACT_WORKOUT_LIGHT( "ACT_WORKOUT_LIGHT" );
static const activity_id ACT_WORKOUT_MODERATE( "ACT_WORKOUT_MODERATE" );

static const efftype_id effect_nausea( "nausea" );

static bool client_firearm_view( const Character &who, const activity_id &type )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    const auto *const mp_hooks = wr != nullptr ? wr->mp_hooks() : nullptr;
    return ( mp_hooks != nullptr && mp_hooks->inventory_activity_view( who.mind().activity ) ) ||
           ( wr != nullptr && wr->primary_character() != nullptr && &who == &wr->player() &&
             type == ACT_AIM &&
             mp_hooks != nullptr &&
             mp_hooks->is_client_mode( *wr ) &&
             mp_hooks->client_firearm_phase( *wr ) !=
             ccb::sim::session::FirearmViewPhase::inactive );
}

std::uint64_t player_activity::identity_token::next_value() noexcept
{
    static std::atomic<std::uint64_t> next{ 1 };
    std::uint64_t current = next.load( std::memory_order_relaxed );
    do {
        if( current == std::numeric_limits<std::uint64_t>::max() ) {
            std::terminate();
        }
    } while( !next.compare_exchange_weak( current, current + 1,
                                          std::memory_order_relaxed ) );
    return current;
}

player_activity::player_activity() : type( activity_id::NULL_ID() ) { }

player_activity::player_activity( activity_id t, int turns, int Index, int pos,
                                  const std::string &name_in ) :
    type( t ), moves_total( turns ), moves_left( turns ),
    index( Index ),
    position( pos ), name( name_in ),
    placement( tripoint_abs_ms::min )
{
    if( type != ACT_NULL ) {
        for( const distraction_type dt : type->default_ignored_distractions() ) {
            ignored_distractions.emplace( dt );
        }
    }
}

player_activity::player_activity( const activity_actor &actor ) : type( actor.get_type() ),
    actor( actor.clone() )
{
    if( type != ACT_NULL ) {
        for( const distraction_type dt : type->default_ignored_distractions() ) {
            ignored_distractions.emplace( dt );
        }
    }
}

void player_activity::set_to_null()
{
    identity_.value = identity_token::next_value();
    type = activity_id::NULL_ID();
    sfx::end_activity_sounds(); // kill activity sounds when activity is nullified
}

void player_activity::synchronize_type_with_actor()
{
    if( actor && type != activity_id::NULL_ID() ) {
        type = actor->get_type();
    }
}

bool player_activity::rooted() const
{
    return type->rooted();
}

std::string player_activity::get_stop_phrase() const
{
    return type->stop_phrase();
}

const translation &player_activity::get_verb() const
{
    return type->verb();
}

int player_activity::get_value( size_t index, int def ) const
{
    return index < values.size() ? values[index] : def;
}

bool player_activity::can_resume() const
{
    return type->can_resume();
}

bool player_activity::is_multi_type() const
{
    return type->multi_activity();
}

std::string player_activity::get_str_value( size_t index, std::string_view def ) const
{
    return std::string( index < str_values.size() ? str_values[index] : def );
}

std::optional<std::string> player_activity::get_progress_message( const Character &u ) const
{
    if( execution_ == activity_execution::presentation ) {
        ccb::sim::WorldRuntime *const wr = u.world();
        if( wr != nullptr && wr->mp_hooks() != nullptr ) {
            return wr->mp_hooks()->client_item_use_progress( *wr );
        }
        return std::nullopt;
    }
    if( type == ACT_NULL || get_verb().empty() ) {
        return std::optional<std::string>();
    }

    if( type == ACT_AIM ||
        type == ACT_INVOKE_ITEM
      ) {
        return std::nullopt;
    }

    std::string extra_info;
    if( type == ACT_READ ) {
        if( const item *book = targets.front().get_item() ) {
            if( const auto &reading = book->type->book ) {
                const skill_id &skill = reading->skill;
                if( skill && u.get_knowledge_level( skill ) < reading->level &&
                    u.get_skill_level_object( skill ).can_train() && u.has_identified( book->typeId() ) ) {
                    const SkillLevel &skill_level = u.get_skill_level_object( skill );
                    //~ skill_name current_skill_level (% of next level) -> next_skill_level
                    extra_info = string_format( pgettext( "reading progress", "%1s %2d (%4d%%) -> %3d" ),
                                                skill.obj().name(),
                                                skill_level.knowledgeLevel(),
                                                skill_level.knowledgeLevel() + 1,
                                                skill_level.knowledgeExperience() );
                }
            }
        }
    } else if( moves_total > 0 ) {
        if( type == ACT_HACKSAW ||
            type == ACT_JACKHAMMER ||
            type == ACT_PICKAXE ||
            type == ACT_VEHICLE ||
            type == ACT_CHOP_TREE ||
            type == ACT_CHOP_LOGS ||
            type == ACT_CHOP_PLANKS ||
            type == ACT_HEATING
          ) {
            const int percentage = ( ( moves_total - moves_left ) * 100 ) / moves_total;

            extra_info = string_format( "%d%%", percentage );
        }
    }

    if( actor ) {
        extra_info = actor->get_progress_message( *this, u );
    }

    return extra_info.empty() ? string_format( _( "%s…" ),
            get_verb().translated() ) : string_format( _( "%s: %s" ),
                    get_verb().translated(), extra_info );
}

void player_activity::start_or_resume( Character &who, bool resuming )
{
    if( execution_ == activity_execution::presentation ) {
        return;
    }
    const character_action_guard lifetime( who );
    const std::uint64_t identity = identity_generation();
    if( !lifetime ) {
        return;
    }
    if( actor && !resuming ) {
        actor->start( *this, who );
        if( !lifetime || identity_generation() != identity ) {
            return;
        }
    }
    if( !type.is_null() && rooted() ) {
        ccb::domains::character::rooted_message( who );
    }
    // last, as start function may have changed the type
    synchronize_type_with_actor();
    if( !client_firearm_view( who, type ) ) {
        if( ccb::sim::WorldRuntime *const wr = who.world(); wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::character_starts_activity>( who.getID(), type, resuming );
        }
    }
}

namespace
{

void handle_activity_auto_consume( player_activity &act, Character &you )
{
    if( calendar::once_every( you.world(), 30_minutes ) ) {
        act.no_food_nearby_for_auto_consume = false;
        act.no_drink_nearby_for_auto_consume = false;
    }
    // Only do once every two minutes to loosely simulate consume times,
    // the exact amount of time is added correctly below, here we just want to prevent eating something every second
    if( calendar::once_every( you.world(), 2_minutes ) && act && ( you.world() != nullptr &&
            you.world()->controls() != nullptr ? you.world()->controls()->controlled(
                you ) : you.has_native_player_control() ) ) {
        if( act.id()->valid_auto_needs() && !you.has_effect( effect_nausea ) ) {
            if( you.metabolism().stomach.contains() <= you.metabolism().stomach.capacity( you ) / 4 &&
                you.get_kcal_percent() < 0.95f && !act.no_food_nearby_for_auto_consume ) {
                int consume_moves = get_auto_consume_moves( you, true );
                act.moves_left += consume_moves;
                act.moves_total += consume_moves;
                if( consume_moves == 0 ) {
                    act.no_food_nearby_for_auto_consume = true;
                }
            }
            if( you.get_thirst() > 130 && !act.no_drink_nearby_for_auto_consume ) {
                int consume_moves = get_auto_consume_moves( you, false );
                act.moves_left += consume_moves;
                act.moves_total += consume_moves;
                if( consume_moves == 0 ) {
                    act.no_drink_nearby_for_auto_consume = true;
                }
            }
        }
    }
}

void advance_activity_moves( player_activity &act, Character &you )
{
    const float activity_mult = ccb::domains::character::exertion_adjusted_move_multiplier( you,
                                act.exertion_level() );
    if( act.id()->based_on() == based_on_type::TIME ) {
        // NPCs that re-enter the reality bubble may have a large backlog of moves.
        // Allow them to fast-forward time-based activities proportionally.
        const int base_progress = 100;
        // A remote player's NPC body follows the same clock as the avatar.
        const bool npc_catchup = you.uses_npc_activity_catchup();
        const int npc_bonus = npc_catchup ? std::max( 0, you.get_moves() - base_progress ) : 0;
        const int progress = base_progress + npc_bonus;
        if( act.moves_left >= progress ) {
            act.moves_left -= progress * activity_mult;
            if( npc_catchup ) {
                you.mod_moves( -progress );
            } else {
                you.set_moves( 0 );
            }
        } else {
            you.mod_moves( -you.get_moves() * act.moves_left / progress );
            act.moves_left = 0;
        }
    } else if( act.id()->based_on() == based_on_type::SPEED ) {
        if( you.get_moves() <= act.moves_left ) {
            act.moves_left -= you.get_moves() * activity_mult;
            you.set_moves( 0 );
        } else {
            you.mod_moves( -act.moves_left );
            act.moves_left = 0;
        }
    }
}

bool handle_low_stamina_interruption( player_activity &act, Character &you,
                                      const character_action_guard &character_reference,
                                      int previous_stamina, bool travel_activity,
                                      bool &ignoreQuery )
{
    // Activities should never excessively drain stamina.
    // adjusted stamina because
    // autotravel doesn't reduce stamina after do_turn()
    // it just sets a destination, clears the activity, then moves afterwards
    // so set stamina -1 if that is the case
    // to simulate that the next step will surely use up some stamina anyway
    // this is to ensure that resting will occur when traveling overburdened
    const int adjusted_stamina = travel_activity ? you.get_stamina() - 1 : you.get_stamina();
    activity_id act_id = act.actor ? act.actor->get_type() : act.id();
    bool excluded = act_id == ACT_WORKOUT_HARD ||
                    act_id == ACT_WORKOUT_ACTIVE ||
                    act_id == ACT_WORKOUT_MODERATE ||
                    act_id == ACT_WORKOUT_LIGHT;
    if( excluded || adjusted_stamina >= previous_stamina ||
        you.get_stamina() >= you.get_stamina_max() / 3 ) {
        return false;
    }

    const std::uint64_t stamina_identity = act.identity_generation();
    if( ccb::sim::random::chance( you.world(),  50 ) ) {
        you.add_msg_if_player( _( "You pause for a moment to catch your breath." ) );
    }

    act.auto_resume = true;
    ccb::sim::WorldRuntime *const wr = you.world();
    if( wr != nullptr && wr->primary_character() != nullptr && &you == &wr->player() &&
        !ignoreQuery ) {
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "You struggle to continue.  Keep trying?" );
        cfg.text = _( "You struggle to continue.  Keep trying?" );
        const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
            { 1, "continue", _( "Continue after a break." ), true, 'c', {}, {} },
            { 2, "maybe_later", _( "Maybe later." ), true, 'm', {}, {} },
            { 3, "finish_it", _( "Finish it." ), true, 'f', {}, {} },
        };
        const int tired_choice = ccb::sim::prompts::choose_item_menu(
                                     "player_activity::stamina_check", cfg, options );
        switch( tired_choice ) {
            case ccb::sim::prompts::PROMPT_CANCEL:
            case 2:
                act.auto_resume = false;
                if( travel_activity ) {
                    ccb::domains::character::abort_automove( you );
                }
                you.cancel_activity();
                break;
            case 3:
                ignoreQuery = true;
                break;
            default:
                act.canceled( you );
                break;
        }
    }
    if( !character_reference || act.identity_generation() != stamina_identity ) {
        return true;
    }
    if( !ignoreQuery && act.auto_resume ) {
        you.assign_activity( wait_stamina_activity_actor( you.get_stamina_max() ) );
        if( !character_reference ) {
            return true;
        }
    }
    activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now( you );
    return true;
}

bool finish_completed_activity( player_activity &act, Character &you,
                                const character_action_guard &character_reference )
{
    if( !( act && act.moves_left <= 0 && ( !act.actor || act.actor->ready_to_finish() ) ) ) {
        return false;
    }
    // Note: For some activities "finish" is a misnomer; that's why we explicitly check if the
    // type is ACT_NULL below.
    const std::uint64_t completion_identity = act.identity_generation();
    if( act.id()->has_lua_completion_handler() ) {
        ccb::sim::scripting::domain_script_port( you.world() ).invoke_activity_type_handler(
            act.id().str(), "completion", act, you );
    }
    if( !character_reference ||
        ( act && act.identity_generation() != completion_identity ) ) {
        return true;
    }
    // A Lua completion policy may cancel the activity or extend it by
    // restoring moves_left.  Only finish the native activity if it still
    // exists and remains complete after the callback.
    if( act && act.moves_left <= 0 ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "Setting activity %s to null for %s, no moves left.",
                       act.id().c_str(), you.identity().name );
        const std::uint64_t finished_identity = act.identity_generation();
        ccb::sim::WorldRuntime *const wr = you.world();
        const activity_id finished_act_id = act.id();
        const bool fire_finished_event = !client_firearm_view( you, finished_act_id ) &&
                                         wr != nullptr && wr->events() != nullptr;
        if( wr != nullptr ) {
            ccb::domains::game::wait_popup_reset( *wr );
        }
        if( act && act.actor ) {
            act.actor->finish( act, you );
        } else if( act ) {
            act.set_to_null();
        }
        const bool paused_for_choice = act && wr != nullptr &&
                                       wr->choice_session() != nullptr &&
                                       wr->choice_session()->has_pending_choice();
        if( fire_finished_event && !paused_for_choice ) {
            wr->events()->send<event_type::character_finished_activity>(
                you.getID(), finished_act_id, false );
        }
        if( !character_reference ||
            ( act && act.identity_generation() != finished_identity ) ) {
            return true;
        }
    }
    return false;
}

} // namespace

void player_activity::do_turn( Character &you )
{
    if( execution_ == activity_execution::presentation ) {
        if( ccb::sim::WorldRuntime *const wr = you.world() ) {
            if( wr->mp_hooks() != nullptr ) {
                wr->mp_hooks()->client_step_inventory_activity( *wr );
            }
        }
        return;
    }
    ccb::sim::WorldRuntime *const activity_wr = you.world();
    if( activity_wr != nullptr && activity_wr->mp_hooks() != nullptr &&
        activity_wr->mp_hooks()->inventory_activity_view( *this ) ) {
        // Progress and all gameplay/Lua lifecycle hooks belong to the server.
        actor->do_turn( *this, you );
        return;
    }
    const character_action_guard character_reference( you );
    if( !character_reference ) {
        return;
    }
    const bool authoritative = execution_ == activity_execution::authoritative;
    const on_out_of_scope continue_authority( [&]() {
        // Legacy actors sometimes replace the activity directly instead of
        // calling Character::assign_activity. Keep their continuation owned.
        if( authoritative && character_reference ) {
            you.mind().activity.set_execution( you.mind().activity ? activity_execution::authoritative :
                                               activity_execution::local );
        }
    } );
    // Specifically call the do turn function for the cancellation activity early
    // This is because the game can get stuck trying to fuel a fire when it's not...
    if( type == ACT_MIGRATION_CANCEL ) {
        actor->do_turn( *this, you );
        if( !character_reference ) {
            return;
        }
        activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now( you );
        return;
    }
    // first to ensure sync with actor
    synchronize_type_with_actor();
    // Should happen before activity or it may fail due to 0 moves
    if( you.get_moves() > 0 || moves_left > 0 ) {
        if( *this && type->will_refuel_fires() && have_fire ) {
            have_fire = try_fuel_fire( you );
        }
        handle_activity_auto_consume( *this, you );
    }
    advance_activity_moves( *this, you );
    int previous_stamina = you.get_stamina();
    if( !( ( you.world() != nullptr &&
             you.world()->controls() != nullptr ? you.world()->controls()->controlled(
                 you ) : you.has_native_player_control() ) ) &&
        ccb::domains::character::check_outbounds_activity( you, *this ) ) {
        // npc might be operating at the edge of the reality bubble.
        // or just now reloaded back into it, and their activity target might
        // be still unloaded, can cause infinite loops.
        set_to_null();
        ccb::domains::character::drop_invalid_inventory( you );
        return;
    }
    const bool travel_activity = id() == ACT_TRAVELLING;
    ccb::domains::character::set_activity_level( you, exertion_level() );

    const std::uint64_t dispatched_identity = identity_generation();
    if( type->has_lua_turn_handler() ) {
        ccb::sim::scripting::domain_script_port( you.world() ).invoke_activity_type_handler(
            type.str(), "do_turn", *this, you );
    }
    if( !character_reference ||
        ( *this && identity_generation() != dispatched_identity ) ) {
        return;
    }
    if( !*this ) {
        activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now( you );
        return;
    }

    // This might finish the activity (set it to null)
    if( actor ) {
        const activity_id prior_act_id = id();
        const std::uint64_t prior_identity = identity_generation();
        actor->do_turn( *this, you );
        if( !character_reference ) {
            return;
        }

        // if an activity was assigned during this activity, stop processing immediately
        if( *this && ( prior_act_id != id() || prior_identity != identity_generation() ) ) {
            return;
        }
    }

    if( handle_low_stamina_interruption( *this, you, character_reference, previous_stamina,
                                         travel_activity, ignoreQuery ) ) {
        return;
    }
    if( *this && type->rooted() ) {
        ccb::domains::character::rooted( you );
        ccb::domains::character::pause( you );
    }
    if( finish_completed_activity( *this, you, character_reference ) ) {
        return;
    }
    if( !*this ) {
        // Make sure data of previous activity is cleared
        you.mind().activity = player_activity();
        // Don't resume backlog while auto-moving to a destination --
        // the destination_activity will restore the right activity on
        // arrival. Resuming now would re-trigger the same fetch/route
        // cycle within the same frame.
        if( !you.has_destination() ) {
            you.resume_backlog_activity();
        }
        // If whatever activity we were doing forced us to pick something up to
        // handle it, drop any overflow that may have caused
        ccb::domains::character::drop_invalid_inventory( you );
    }
    // According to the existing code, if 'you' is an NPC, the outer layer may try to resume activity from the
    // backlog  (in npc::do_player_activity()), which results is (!you.activity) && (!you.get_destination_activity())
    // is true here not meaning that mult_activity ends, so npc's activity_var cannot be handled here.
    // only avatar's activity_var is erased in player_activity::do_turn.
    activity_helpers::clean_may_activity_occupancy_items_var_if_is_avatar_and_no_activity_now( you );
}

void player_activity::canceled( Character &who )
{
    if( execution_ == activity_execution::presentation ) {
        if( ccb::sim::WorldRuntime *const wr = who.world() ) {
            if( wr->mp_hooks() != nullptr ) {
                wr->mp_hooks()->client_cancel_inventory_activity( *wr );
            }
        }
        return;
    }
    const character_action_guard lifetime( who, true );
    const std::uint64_t identity = identity_generation();
    const bool view_only = client_firearm_view( who, type );
    if( *this && actor ) {
        actor->canceled( *this, who );
        if( !lifetime || ( *this && identity_generation() != identity ) ) {
            return;
        }
    }
    activity_helpers::clean_may_activity_occupancy_items_var( who );
    ccb::sim::WorldRuntime *const wr = who.world();
    if( !view_only && wr != nullptr && wr->events() != nullptr ) {
        wr->events()->send<event_type::character_finished_activity>( who.getID(), type, true );
        if( !lifetime || ( *this && identity_generation() != identity ) ) {
            return;
        }
    }
    if( wr != nullptr ) {
        ccb::domains::game::wait_popup_reset( *wr );
    }
}

float player_activity::exertion_level() const
{
    if( actor ) {
        return actor->exertion_level();
    }
    return type->exertion_level();
}

template <typename T>
static bool containers_equal( const T &left, const T &right )
{
    if( left.size() != right.size() ) {
        return false;
    }

    return std::equal( left.begin(), left.end(), right.begin() );
}

bool player_activity::can_resume_with( const player_activity &other, const Character &who ) const
{
    // Should be used for relative positions
    // And to forbid resuming now-invalid crafting

    if( !*this || !other || !type->can_resume() ) {
        return false;
    }

    if( id() != other.id() ) {
        return false;
    }

    // if actor XOR other.actor then id() != other.id() so
    // we will correctly return false based on final return statement
    if( actor && other.actor ) {
        return actor->can_resume_with( *other.actor, who );
    }

    if( id() == ACT_CLEAR_RUBBLE ) {
        if( other.coords.empty() || other.coords[0] != coords[0] ) {
            return false;
        }
    } else if( id() == ACT_VEHICLE ) {
        if( values != other.values || str_values != other.str_values ) {
            return false;
        }
    }

    return !auto_resume && index == other.index &&
           position == other.position && name == other.name && targets == other.targets;
}

void player_activity::set_resume_values( const player_activity &other, const Character &who )
{
    if( !can_resume_with( other, who ) ) {
        return;
    }

    if( actor && other.actor ) {
        actor->set_resume_values( *other.actor, who );
        if( const std::optional<int> remaining = actor->remaining_moves_on_resume() ) {
            moves_left = *remaining;
        }
    }
}

bool player_activity::is_interruptible() const
{
    return ( type.is_null() || type->interruptable() ) && interruptable;
}

bool player_activity::is_interruptible_with_kb() const
{
    return ( type.is_null() || type->interruptable_with_kb() ) && interruptable_with_kb;
}

bool player_activity::is_distraction_ignored( distraction_type distraction ) const
{
    return !is_interruptible() || ignored_distractions.count( distraction );
}

void player_activity::ignore_distraction( distraction_type type )
{
    ignored_distractions.emplace( type );
}

void player_activity::allow_distractions()
{
    ignored_distractions.clear();
}

void player_activity::inherit_distractions( const player_activity &other )
{
    for( const distraction_type &type : other.ignored_distractions ) {
        ignore_distraction( type );
    }
}

std::map<distraction_type, std::string> player_activity::get_distractions(
    const Character &who ) const
{
    std::map<distraction_type, std::string> res;
    if( moves_left <= 0 ) {
        return res;
    }
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr != nullptr && wr->distractions().distraction_hostile_close &&
        !is_distraction_ignored( distraction_type::hostile_spotted_near ) ) {
        if( Creature *hostile_critter = ccb::domains::game::is_hostile_very_close( *wr, true ) ) {
            res.emplace( distraction_type::hostile_spotted_near,
                         string_format( _( "The %s is dangerously close!" ), hostile_critter->get_name() ) );
        }
    }
    if( wr != nullptr && wr->distractions().distraction_dangerous_field &&
        !is_distraction_ignored( distraction_type::dangerous_field ) ) {
        if( field_entry *field = ccb::domains::game::is_in_dangerous_field( *wr ) ) {
            res.emplace( distraction_type::dangerous_field,
                         string_format( _( "You stand in %s!" ), field->name() ) );
        }
    }
    if( ( wr == nullptr || wr->distractions().distraction_hunger ) &&
        !is_distraction_ignored( distraction_type::hunger ) ) {
        // Starvation value of 5300 equates to about 5kCal.
        if( calendar::once_every( wr, 2_hours ) &&
            who.get_hunger() >= 300 &&
            who.get_starvation() > 5300 ) {
            res.emplace( distraction_type::hunger, _( "You are at risk of starving!" ) );
        }
    }
    if( ( wr == nullptr || wr->distractions().distraction_thirst ) &&
        !is_distraction_ignored( distraction_type::thirst ) ) {
        if( who.get_thirst() > 520 ) {
            res.emplace( distraction_type::thirst, _( "You are dangerously dehydrated!" ) );
        }
    }
    if( ( wr == nullptr || wr->distractions().distraction_temperature ) &&
        !is_distraction_ignored( distraction_type::temperature ) ) {
        for( const bodypart_id &bp : who.get_all_body_parts() ) {
            const units::temperature bp_temp = who.get_part_temp_cur( bp );
            if( bp_temp > BODYTEMP_VERY_HOT ) {
                res.emplace( distraction_type::temperature, _( "You are overheating!" ) );
                break;
            } else if( bp_temp < BODYTEMP_VERY_COLD ) {
                res.emplace( distraction_type::temperature, _( "You are freezing!" ) );
                break;
            }
        }
    }
    return res;
}

namespace activity_helpers
{

bool resume_for_multi_activities( Character &you )
{
    if( !you.mind().backlog.empty() ) {
        player_activity &back_act = you.mind().backlog.front();
        if( back_act.is_multi_type() ) {
            you.assign_activity( back_act );
            return true;
        }
    }
    return false;
}

} // namespace activity_helpers

bool Character::allows_local_disassembly_prep() const
{
    if( mind_.player_session == nullptr ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const wr = world();
    return wr == nullptr || wr->mp_hooks() == nullptr ||
           !wr->mp_hooks()->is_client_mode( *wr );
}
