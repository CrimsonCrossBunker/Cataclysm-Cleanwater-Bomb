#include <type_id.h>
#include "sim/prompts/inventory_prompt_port.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "auto_pickup.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "debug.h"
#include "cata_assert.h"
#include "dialogue_chatbin.h"
#include "domains/game/world_ops.h"
#include "faction.h"
#include "game_inventory.h"
#include "item.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "item_location.h"
#include "item_source.h"
#include "map.h"
#include "itype.h"
#include "memory_fast.h"
#include "messages.h"
#include "mission.h"
#include "mission_companion.h"
#include "mutation.h"
#include "npc.h"
#include "npc_opinion.h"
#include "npctalk.h"
#include "npctrade.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "ret_val.h"
#include "sim/world/world_runtime.h"
#include "stomach.h"
#include "string_formatter.h"
#include "talker.h"
#include "talker_npc.h"
#include "translation.h"
#include "translations.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"

static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_sleep( "sleep" );

static const flag_id json_flag_NO_UNWIELD( "NO_UNWIELD" );

static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );

static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
static const trait_id trait_PROF_CHURL( "PROF_CHURL" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );

void talker_npc_const::bind_interlocutor( const character_id who, Character *const who_char )
{
    interlocutor = who;
    has_bound_interlocutor_ = true;
    interlocutor_lifetime_.reset();
    if( who_char && who_char->getID() == who ) {
        interlocutor_lifetime_.emplace( *who_char );
    }
}

character_id talker_npc_const::interlocutor_id() const
{
    Character *who = interlocutor_character();
    return who ? who->getID() : character_id();
}

Character *talker_npc_const::interlocutor_character() const
{
    if( !has_bound_interlocutor_ ) {
        // Explicit local compatibility for talkers created outside a dialogue.
        ccb::sim::WorldRuntime *const wr = me_npc != nullptr ? me_npc->world() : nullptr;
        return ( wr != nullptr && wr->primary_character() != nullptr ) ? &wr->player() : nullptr;
    }
    return interlocutor_lifetime_ ? interlocutor_lifetime_->get() : nullptr;
}

const npc_opinion &talker_npc_const::opinion() const
{
    return me_npc->opinion_of( interlocutor_id() );
}

npc_opinion *talker_npc::mutable_opinion()
{
    if( !is_valid() ) {
        return nullptr;
    }
    // Event dialogues can bind a monster, or outlive their Character interlocutor.
    // Neither owns a character opinion, and neither may inherit the avatar's.
    const character_id who = interlocutor_id();
    return who.is_valid() ? &me_npc->opinion_of( who ) : nullptr;
}

std::string talker_npc_const::distance_to_goal() const
{
    // TODO: this ignores the z-component
    int dist = rl_dist( me_npc->pos_abs_omt(), me_npc->goal );
    std::string response;
    dist *= 100;
    if( dist >= 1300 ) {
        int miles = dist / 25; // *100, e.g. quarter mile is "25"
        miles -= miles % 25; // Round to nearest quarter-mile
        int fullmiles = ( miles - miles % 100 ) / 100; // Left of the decimal point
        if( fullmiles < 0 ) {
            fullmiles = 0;
        }
        response = string_format( _( "%d.%d miles." ), fullmiles, miles );
    } else {
        response = string_format( n_gettext( "%d foot.", "%d feet.", dist ), dist );
    }
    return response;
}

bool talker_npc::will_talk_to_u( const Character &you, bool force ) const
{
    if( you.is_dead_state() ) {
        me_npc->set_attitude( NPCATT_NULL );
        return false;
    }
    if( ccb::sim::WorldRuntime *const wr = you.world();
        wr != nullptr && wr->primary_character() != nullptr && wr->player().getID() == you.getID() ) {
        if( me_npc->get_faction() ) {
            me_npc->get_faction()->known_by_u = true;
        }
        me_npc->set_known_to_u( true );
    }
    // This is necessary so that we don't bug the player over and over
    if( me_npc->get_attitude() == NPCATT_TALK ) {
        me_npc->set_attitude( NPCATT_NULL );
    } else if( !force && ( me_npc->get_attitude() == NPCATT_FLEE ||
                           me_npc-> get_attitude() == NPCATT_FLEE_TEMP ) ) {
        ccb::sim::messages::push( you.world(),  _( "%s is fleeing from you!" ), disp_name() );
        return false;
    } else if( !force && me_npc->get_attitude() == NPCATT_KILL ) {
        ccb::sim::messages::push( you.world(),  _( "%s is hostile!" ), disp_name() );
        return false;
    }
    return true;
}

std::vector<std::string> talker_npc::get_topics( bool radio_contact ) const
{
    if( !is_valid() || !interlocutor_character() ) {
        return { "TALK_DONE" };
    }
    Character *interlocutor_char = interlocutor_character();
    const character_id current_interlocutor_id = interlocutor_id();
    std::vector<std::string> add_topics;
    // For each active mission we have, let the mission know we talked to this NPC.
    if( interlocutor_char != nullptr ) {
        for( mission *&mission : interlocutor_char->get_active_missions() ) {
            if( mission_dialogue::is_live_mission( mission ) ) {
                mission->on_talk_with_npc( me_npc->getID() );
            }
        }
    }

    add_topics.push_back( me_npc->chatbin.first_topic );
    if( radio_contact ) {
        add_topics.emplace_back( me_npc->chatbin.talk_radio );
    } else if( me_npc->is_leader() ) {
        add_topics.emplace_back( me_npc->chatbin.talk_leader );
    } else if( me_npc->is_player_ally() && ( me_npc->is_walking_with() || me_npc->has_activity() ) ) {
        add_topics.emplace_back( me_npc->chatbin.talk_friend );
    } else if( me_npc->get_attitude() == NPCATT_RECOVER_GOODS ) {
        add_topics.emplace_back( me_npc->chatbin.talk_stole_item );
    }
    int most_difficult_mission = 0;
    for( mission *mission : mission_dialogue::filter_available_missions( *me_npc ) ) {
        const mission_type &type = mission->get_type();
        if( type.urgent && type.difficulty > most_difficult_mission ) {
            add_topics.emplace_back( me_npc->chatbin.talk_mission_describe_urgent );
            selected_mission_ = mission_dialogue::identify_mission( mission );
            most_difficult_mission = type.difficulty;
        }
    }
    most_difficult_mission = 0;
    bool chosen_urgent = false;
    for( mission *mission : mission_dialogue::filter_assigned_missions_for( *me_npc,
            current_interlocutor_id ) ) {
        const mission_type &type = mission->get_type();
        if( ( type.urgent && !chosen_urgent ) || ( type.difficulty > most_difficult_mission &&
                ( type.urgent || !chosen_urgent ) ) ) {
            chosen_urgent = type.urgent;
            add_topics.emplace_back( me_npc->chatbin.talk_mission_inquire );
            selected_mission_ = mission_dialogue::identify_mission( mission );
            most_difficult_mission = type.difficulty;
        }
    }

    // Needs
    if( me_npc->has_effect( effect_npc_suspend ) ) {
        add_topics.emplace_back( "TALK_REBOOT" );
    }
    if( me_npc->has_effect( effect_sleep ) || me_npc->has_effect( effect_lying_down ) ) {
        if( me_npc->has_effect( effect_narcosis ) ) {
            add_topics.emplace_back( "TALK_SEDATED" );
        } else {
            add_topics.emplace_back( me_npc->chatbin.talk_wake_up );
        }
    }

    if( add_topics.back() == "TALK_NONE" && interlocutor_char != nullptr ) {
        add_topics.back() = me_npc->pick_talk_topic( *interlocutor_char );
    }
    me_npc->mod_moves( -to_moves<int>( 1_seconds ) );

    if( interlocutor_char != nullptr && interlocutor_char->is_deaf() ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_DEAF_ANGRY" );
        } else {
            add_topics.emplace_back( "TALK_DEAF" );
        }
    }
    if( interlocutor_char != nullptr && ccb::domains::character::is_mute( *(interlocutor_char) ) ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_MUTE_ANGRY" );
        } else {
            add_topics.emplace_back( "TALK_MUTE" );
        }
    }
    if( interlocutor_char != nullptr && interlocutor_char->has_trait( trait_PROF_CHURL ) ) {
        if( add_topics.back() == me_npc->chatbin.talk_mug ||
            add_topics.back() == me_npc->chatbin.talk_stranger_aggressive ) {
            me_npc->make_angry();
            add_topics.emplace_back( "TALK_CHURL_ANGRY" );
        } else if( ( opinion().trust >= 0 ) && ( opinion().anger <= 0 ) &&
                   ( me_npc->get_int() >= 9 ) ) {
            add_topics.emplace_back( "TALK_CHURL_TRADE" );
        } else {
            add_topics.emplace_back( "TALK_CHURL" );
        }
    }

    if( me_npc->has_trait( trait_PROF_FOODP ) &&
        !( me_npc->is_wearing( itype_foodperson_mask_on ) ||
           me_npc->is_wearing( itype_foodperson_mask ) ) ) {
        add_topics.emplace_back( "TALK_NPC_NOFACE" );
    }
    me_npc->decide_needs();

    return add_topics;
}

void talker_npc::check_missions()
{
    me_npc->chatbin.check_missions();
}

void talker_npc::update_missions( const std::vector<mission *> &missions_assigned )
{
    if( selected_mission() == nullptr ) {
        // if possible, select a mission to talk about
        const std::vector<mission *> available = available_missions();
        if( !available.empty() ) {
            select_mission( available.front() );
        } else {
            for( mission *miss : missions_assigned ) {
                if( mission_dialogue::is_assigned_chatbin_mission_for(
                        *me_npc, interlocutor_id(), miss ) ) {
                    select_mission( miss );
                    break;
                }
            }
        }
    }
}

bool talker_npc_const::check_hostile_response( const int anger ) const
{
    return opinion().anger + anger > me_npc->hostile_anger_level( interlocutor_id() );
}

// Every OWED_VAL that the NPC owes you counts as +1 towards convincing
static constexpr int OWED_VAL = 1000;
int talker_npc_const::parse_mod( const std::string &attribute, const int factor ) const
{
    int modifier = 0;
    if( attribute == "ANGER" ) {
        modifier = opinion().anger;
    } else if( attribute == "FEAR" ) {
        modifier = opinion().fear;
    } else if( attribute == "TRUST" ) {
        modifier = opinion().trust;
    } else if( attribute == "VALUE" ) {
        modifier = opinion().value;
    } else if( attribute == "POS_FEAR" ) {
        modifier = std::max( 0, opinion().fear );
    } else if( attribute == "AGGRESSION" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.aggression;
    } else if( attribute == "ALTRUISM" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.altruism;
    } else if( attribute == "BRAVERY" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.bravery;
    } else if( attribute == "COLLECTOR" ) {
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        modifier = me_npc->personality.collector;
    } else if( attribute == "MISSIONS" ) {
        modifier = me_npc->assigned_missions_value() / OWED_VAL;
    } else if( attribute == "NPC_INTIMIDATE" ) {
        modifier = me_npc->intimidation();
    } else if( attribute.find( "npc_has_trait" ) != std::string::npos ) {
        // shim/hack, reusing the syntax from EOCs

        // Nasty string handling.
        const std::string after = "npc_has_trait: ";
        trait_id checked_trait = trait_id( attribute.substr( after.size() ) );
        modifier = me_npc->has_trait( checked_trait ) ? 1 : 0;
    }

    modifier *= factor;
    return modifier;
}

int talker_npc_const::trial_chance_mod( const std::string &trial_type ) const
{
    int chance = 0;
    if( trial_type == "lie" ) {
        chance += - ccb::domains::character::lie_skill( *(me_npc) ) + opinion().trust * 3;
    } else if( trial_type == "persuade" ) {
        chance += - static_cast<int>( ccb::domains::character::persuade_skill( *(me_npc) ) * 0.5 ) +
                  opinion().trust * 2 + opinion().value;
    } else if( trial_type == "intimidate" ) {
        chance += - me_npc->intimidation() + opinion().fear * 2 -
                  me_npc->personality.bravery * 2;
    }
    return chance;
}

void talker_npc::store_chosen_training( const skill_id &c_skill, const matype_id &c_style,
                                        const spell_id &c_spell, const proficiency_id &c_proficiency )
{
    if( c_skill == skill_id() && c_style == matype_id() &&
        c_spell == spell_id() && c_proficiency == proficiency_id() ) {
        return;
    }
    has_chosen_training_ = true;
    chosen_skill_ = skill_id();
    chosen_style_ = matype_id();
    chosen_spell_ = spell_id();
    chosen_proficiency_ = proficiency_id();
    if( c_skill != skill_id() ) {
        chosen_skill_ = c_skill;
    } else if( c_style != matype_id() ) {
        chosen_style_ = c_style;
    } else if( c_spell != spell_id() ) {
        chosen_spell_ = c_spell;
    } else if( c_proficiency != proficiency_id() ) {
        chosen_proficiency_ = c_proficiency;
    }
    if( is_valid() ) {
        ccb::sim::WorldRuntime *const wr = me_npc != nullptr ? me_npc->world() : nullptr;
        if( wr != nullptr && wr->primary_avatar() != nullptr &&
            interlocutor_character() == &wr->u() ) {
            me_npc->chatbin.store_chosen_training( c_skill, c_style, c_spell, c_proficiency );
        }
    }
}

int talker_npc_const::debt() const
{
    return opinion().owed;
}

void talker_npc::add_debt( const int cost )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->owed += cost;
    }
}

int talker_npc_const::sold() const
{
    return opinion().sold;
}

void talker_npc::add_sold( const int value )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->sold += value;
    }
}

int talker_npc_const::cash_to_favor( const int value ) const
{
    return npc_trading::cash_to_favor( *me_npc, value );
}

int talker_npc_const::value( const item &it ) const
{
    return me_npc->value( it );
}

namespace
{
enum consumption_result {
    REFUSED = 0,
    CONSUMED_SOME, // Consumption didn't fail, but don't delete the item
    CONSUMED_ALL   // Consumption succeeded, delete the item
};
} // namespace

// Returns true if we destroyed the item through consumption
// does not try to consume contents
static consumption_result try_consume( npc &p, Character &giver, item &it,
                                       std::string &reason )
{
    // TODO: Unify this with 'player::consume_item()'
    item &to_eat = it;
    if( to_eat.is_null() ) {
        debugmsg( "Null item to try_consume." );
        return REFUSED;
    }
    const auto &comest = to_eat.get_comestible();
    if( !comest ) {
        // Don't inform the player that we don't want to eat the lighter
        return REFUSED;
    }

    if( !p.will_accept_from_player( it, giver ) ) {
        reason = p.chat_snippets().snip_consume_cant_accept.translated();
        return REFUSED;
    }

    const character_action_guard recipient( p );
    const character_action_guard donor( giver );
    const auto food = it.get_safe_reference();
    int amount_used = 1;
    if( to_eat.is_food() ) {
        if( !ccb::domains::character::can_consume_as_is( p,  to_eat ) ) {
            reason = p.chat_snippets().snip_consume_cant_consume.translated();
            return REFUSED;
        } else {
            if( ccb::domains::items::rotten( to_eat ) && !p.has_trait( trait_SAPROVORE ) ) {
                //TODO: once npc needs are operational again check npc hunger state and allow eating if desperate
                reason = p.chat_snippets().snip_consume_rotten.translated();
                return REFUSED;
            }

            const time_duration consume_time = ccb::domains::character::get_consume_time( p,  to_eat );
            const std::string accepted = p.chat_snippets().snip_consume_eat.translated();
            const int kcal = ccb::domains::character::compute_effective_nutrients( p,  to_eat ).kcal();
            const int quench = comest->quench;
            const std::pair<int, int> fun = ccb::domains::character::fun_for( p,  to_eat );
            const trinary consumed = ccb::domains::character::consume( p,  to_eat );
            if( consumed == trinary::NONE ) {
                return REFUSED;
            }
            reason = accepted;
            if( !recipient || !donor ) {
                return consumed == trinary::ALL ? CONSUMED_ALL : CONSUMED_SOME;
            }
            p.mod_moves( -to_moves<int>( consume_time ) );

            // The NPC remembers who offered the food.
            const int stored_need = p.get_healthy_kcal() - p.get_stored_kcal() +
                                    p.metabolism().stomach.get_calories();
            const int kcal_need = std::max( 0, stored_need );
            const int thirst_need = std::max( 0, p.get_thirst() );

            // The hungrier or thirstier the NPC, the more they appreciate the food.
            const float hunger_factor = 1.0f + std::min( 1.0f,
                                        static_cast<float>( kcal_need ) / 2000.0f );
            const float thirst_factor = 1.0f + std::min( 1.0f,
                                        static_cast<float>( thirst_need ) / 200.0f );
            // Altruistic NPCs value gifts from others more highly.
            const float altruism_mod = 1.0f + static_cast<float>( p.personality.altruism ) / 20.0f;

            const float trust_base = ( kcal / 100.0f ) * hunger_factor;
            const float value_base = ( fun.first * 0.5f +
                                       quench / 10.0f * thirst_factor ) * altruism_mod;

            int trust_gain = static_cast<int>( std::round( trust_base ) );
            int value_gain = static_cast<int>( std::round( value_base ) );

            trust_gain = std::clamp( trust_gain, 0, 4 );
            value_gain = std::clamp( value_gain, 0, 4 );

            if( ( trust_gain > 0 || value_gain > 0 ) && giver.getID().is_valid() ) {
                npc_opinion &opinion = p.opinion_of( giver.getID() );
                opinion.trust += trust_gain;
                opinion.value += value_gain;
                add_msg_if_player_sees( p, _( "%s appreciates the food." ), p.disp_name() );
            }
            return consumed == trinary::ALL ? CONSUMED_ALL : CONSUMED_SOME;
        }

    } else if( to_eat.is_medication() ) {
        if( !comest->tool.is_null() ) {
            bool has = p.has_amount( comest->tool, 1 );
            if( item::count_by_charges( comest->tool ) ) {
                has = p.has_charges( comest->tool, 1 );
            }
            if( !has ) {
                std::string talktag = p.chat_snippets().snip_consume_need_item.translated();
                parse_tags( talktag, giver, p );
                reason = string_format( _( talktag ), item::nname( comest->tool ) );
                return REFUSED;
            }
            p.use_charges( comest->tool, 1 );
            if( !recipient || !donor || !food ) {
                return REFUSED;
            }
            reason = p.chat_snippets().snip_consume_med.translated();
        }
        if( to_eat.type->has_use() ) {
            amount_used = to_eat.type->invoke( &p, to_eat, p.pos_bub() ).value_or( 0 );
            if( !food ) {
                return CONSUMED_ALL;
            }
            if( !recipient || !donor ) {
                if( amount_used > 0 ) {
                    food->charges -= amount_used;
                    return food->charges <= 0 ? CONSUMED_ALL : CONSUMED_SOME;
                }
                return REFUSED;
            }
            if( amount_used <= 0 ) {
                reason = p.chat_snippets().snip_consume_nocharge.translated();
                return REFUSED;
            }
            reason = p.chat_snippets().snip_consume_use_med.translated();
        }

        ccb::domains::character::consume_effects( p,  to_eat );
        if( !food ) {
            return CONSUMED_ALL;
        }
        food->charges -= amount_used;
        if( recipient ) {
            p.mod_moves( -to_moves<int>( 1_seconds ) * 2.5 );
        }
    } else {
        debugmsg( "Unknown comestible type of item: %s\n", to_eat.tname() );
    }

    if( food && food->charges > 0 ) {
        return CONSUMED_SOME;
    }

    // If not consuming contents and charge <= 0, we just ate the last charge from the stack
    return CONSUMED_ALL;
}

std::string talker_npc::give_item_to( const bool to_use )
{
    ccb::sim::WorldRuntime *const wr = me_npc != nullptr ? me_npc->world() : nullptr;
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return _( "You cannot offer an item right now." );
    }
    Character &player_character = wr->u();
    if( interlocutor_character() != &player_character ) {
        return _( "You cannot offer an item right now." );
    }
    if( me_npc->is_hallucination() ) {
        return me_npc->chat_snippets().snip_give_to_hallucination.translated();
    }
    item_location loc;
    ccb::sim::prompts::inv_titled_menu_into( player_character, _( "Offer what?" ), _( "You have no items to offer." ), loc );
    if( !loc ) {
        return me_npc->chat_snippets().snip_give_cancel.translated();
    }
    return give_item_to( std::move( loc ), to_use );
}

std::string talker_npc::give_item_to( item_location loc, const bool to_use )
{
    return offer_item( std::move( loc ), to_use ).reason;
}

bool can_offer_npc_item( const Character &donor, const npc &recipient, const map &here )
{
    const tripoint_bub_ms from = donor.pos_bub( here );
    const tripoint_bub_ms to = recipient.pos_bub( here );
    return from.z() == to.z() && here.inbounds( from ) && here.inbounds( to ) &&
           rl_dist( from, to ) <= 1 && ( from == to || here.clear_path( from, to, 1, 1, 100 ) );
}

static void append_carry_rejection_reason( Character &donor, const npc &recipient_npc,
        const bool volume, const bool weight, std::string &reason )
{
    if( !volume || weight ) {
        reason += " " + recipient_npc.chat_snippets().snip_give_carry_cant.translated() + " ";
        const units::volume free_space = ccb::domains::character::free_space( recipient_npc );
        if( free_space > 0_ml ) {
            std::string tag = recipient_npc.chat_snippets().snip_give_carry_cant_few_space.translated();
            parse_tags( tag, donor, recipient_npc );
            reason += string_format( _( tag ), format_volume( free_space ), volume_units_long() );
        } else {
            reason += recipient_npc.chat_snippets().snip_give_carry_cant_no_space.translated();
        }
    }
    if( !weight ) {
        reason += " " + recipient_npc.chat_snippets().snip_give_carry_too_heavy.translated();
    }
}

npc_item_offer_result talker_npc::offer_item( item_location loc, const bool to_use,
        const std::optional<bool> replace_armor )
{
    Character *donor = interlocutor_character();
    ccb::sim::WorldRuntime *const wr = donor != nullptr ? donor->world() : nullptr;
    const bool donor_is_u = wr != nullptr && wr->primary_avatar() != nullptr && donor == &wr->u();
    if( !is_valid() || !donor || donor == me_npc || wr == nullptr ||
        wr->active_map_context() == nullptr ||
        ( !donor_is_u && !donor->has_native_player_control() ) ) {
        return { _( "You cannot offer an item right now." ) };
    }
    const character_action_guard giver( *donor );
    const character_action_guard recipient( *me_npc );
    if( !giver || !recipient ) {
        return { _( "You cannot offer an item right now." ) };
    }
    const auto donor_map = [donor]() -> map & {
        ccb::sim::WorldRuntime *const donor_wr = donor->world();
        cata_assert( donor_wr != nullptr && donor_wr->active_map_context() != nullptr );
        return donor_wr->current_map();
    };
    if( !donor_is_u &&
        !can_offer_npc_item( *donor, *me_npc, donor_map() ) ) {
        return { _( "Move closer to hand over the item." ) };
    }
    if( me_npc->is_hallucination() ) {
        return { me_npc->chat_snippets().snip_give_to_hallucination.translated() };
    }
    if( !loc || !loc.held_by( *donor ) ) {
        return { _( "You are not carrying that item." ) };
    }
    const item_source source = capture_item_source( *donor, loc );
    const auto still_offered = [&]() {
        return giver && loc && resolve_item_source( *donor, donor_map(), source ) == loc;
    };
    if( !still_offered() ) {
        return { _( "You are not carrying that item." ) };
    }
    if( !can_remove_from_item_pockets( *donor, loc ) ||
        craft_reservation::contains_reserved_or_live_craft( donor->world(), *loc ) ) {
        return { _( "You cannot give away that item." ) };
    }
    if( ( donor->is_wielding( *loc ) && loc->has_flag( json_flag_NO_UNWIELD ) ) ||
        ( donor->is_worn( *loc ) && !donor->can_takeoff( *loc ).success() ) ) {
        return { _( "How?" ) };
    }
    if( ccb::domains::items::is_dangerous( *(loc) ) && !donor->has_trait( trait_DEBUG_MIND_CONTROL ) ) {
        return { me_npc->chat_snippets().snip_give_dangerous.translated() };
    }

    std::string reason = me_npc->chat_snippets().snip_give_nope.translated();
    const auto take = [&]( const std::string & reply ) -> npc_item_offer_result {
        if( giver )
        {
            donor->mod_moves( -to_moves<int>( 1_seconds ) );
        }
        if( recipient )
        {
            me_npc->has_new_items = true;
        }
        return { reply };
    };
    if( !to_use ) {
        const bool volume = me_npc->can_pickVolume( *loc );
        const bool weight = ccb::domains::character::can_pickWeight( *(me_npc),  *loc );
        if( volume && weight ) {
            const std::string accepted = me_npc->chat_snippets().snip_give_carry.translated();
            item prepared = *loc;
            ccb::domains::items::set_favorite( prepared,  true );
            prepared.set_owner( *me_npc );
            ccb::domains::character::transfer_item_to_inventory( *(me_npc),  loc, std::move( prepared ), false, donor );
            if( !loc ) {
                return take( accepted );
            }
        }
        if( !recipient || !giver ) {
            return { reason };
        }
        append_carry_rejection_reason( *donor, *me_npc, volume, weight, reason );
        return { reason };
    }

    if( !replace_armor ) {
        const consumption_result consumed = try_consume( *me_npc, *donor, *loc, reason );
        if( consumed != REFUSED ) {
            if( still_offered() ) {
                if( consumed == CONSUMED_ALL ) {
                    loc.remove_item();
                } else {
                    loc.on_contents_changed();
                    donor->invalidate_weight_carried_cache();
                }
            }
            if( giver ) {
                donor->mod_moves( -to_moves<int>( 1_seconds ) );
            }
            return { reason };
        }
        if( !recipient || !still_offered() ) {
            return { reason };
        }

        const item_location current = me_npc->get_wielded_item();
        const double new_value = ccb::domains::character::evaluate_weapon( *(me_npc),  *loc );
        const double old_value = ccb::domains::character::evaluate_weapon( *(me_npc),  current ? *current : null_item_reference() );
        if( new_value > old_value ) {
            const std::string accepted = me_npc->chat_snippets().snip_give_wield.translated();
            if( me_npc->wield_offered_item( loc, *donor ) ) {
                return take( accepted );
            }
            return { reason };
        }
        if( loc->is_gun() || !loc->is_armor() ) {
            reason += " " + string_format( me_npc->chat_snippets().snip_give_weapon_weak.translated() +
                                           _( "(new weapon value: %.1f vs %.1f)." ), new_value, old_value );
            return { reason };
        }
    }

    if( !loc->is_armor() || loc->is_gun() ) {
        return { reason };
    }
    const ret_val<void> possible = me_npc->can_wear( *loc, true );
    if( !possible.success() ) {
        return { possible.str() };
    }
    const ret_val<void> fits = me_npc->can_wear( *loc );
    if( !fits.success() ) {
        if( !replace_armor && !donor_is_u ) {
            return { fits.str(), true };
        }
        const bool replace = replace_armor ? *replace_armor :
                             ccb::sim::prompts::confirm_gameplay_yn(
                                 "talker_npc::replace_armor",
                                 fits.str() + _( " Should I take something off?" ) );
        if( !replace ) {
            return { fits.str() };
        }
    }
    if( !recipient || !still_offered() ) {
        return { reason };
    }
    const item prepared = *loc;
    if( me_npc->wear_if_wanted( prepared, reason, &loc ) ) {
        return take( reason );
    }
    return { reason };
}

bool talker_npc::buy_from( const int amount )
{
    if( !is_valid() ) {
        return false;
    }
    if( Character *buyer = interlocutor_character() ) {
        return npc_trading::pay_npc( *me_npc, *buyer, amount );
    }
    return false;
}

std::vector<mission *> talker_npc_const::available_missions() const
{
    if( !is_valid() || !interlocutor_character() ) {
        return {};
    }
    return mission_dialogue::filter_available_missions( *me_npc );
}

std::vector<mission *> talker_npc_const::assigned_missions() const
{
    if( !is_valid() || !interlocutor_character() ) {
        return {};
    }
    return mission_dialogue::filter_assigned_missions_for( *me_npc, interlocutor_id() );
}

mission *talker_npc_const::selected_mission() const
{
    if( !is_valid() || !interlocutor_character() ) {
        selected_mission_.reset();
        return nullptr;
    }
    return mission_dialogue::resolve_selected_mission(
               *me_npc, interlocutor_id(), selected_mission_ );
}

void talker_npc::select_mission( mission *selected )
{
    if( !is_valid() || !interlocutor_character() ||
        !mission_dialogue::is_authorized_dialogue_mission(
            *me_npc, interlocutor_id(), selected ) ) {
        selected_mission_.reset();
        return;
    }
    selected_mission_ = mission_dialogue::identify_mission( selected );
}

void talker_npc::add_mission( const mission_type_id &mission_id )
{
    Character *interlocutor_char = interlocutor_character();
    if( !is_valid() || interlocutor_char == nullptr || !mission_id.is_valid() ) {
        return;
    }
    const character_action_guard interlocutor_guard( *interlocutor_char );
    const character_action_guard npc_guard( *me_npc );
    if( !interlocutor_guard || !npc_guard ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->missions() == nullptr ) {
        return;
    }
    mission *miss = wr->missions()->reserve_new( mission_id, me_npc->getID() );
    if( miss == nullptr ) {
        return;
    }
    const mission_dialogue::mission_selection_identity identity =
        mission_dialogue::identify_mission( miss );
    miss->assign( *interlocutor_char );
    if( !interlocutor_guard || !npc_guard ) {
        return;
    }
    mission *live_miss = mission_dialogue::resolve_live_mission( wr, identity );
    if( live_miss == nullptr || live_miss->get_assigned_player_id() != interlocutor_char->getID() ||
        live_miss->get_npc_id() != me_npc->getID() ) {
        return;
    }
    if( std::find( me_npc->chatbin.missions_assigned.begin(),
                   me_npc->chatbin.missions_assigned.end(), live_miss ) ==
        me_npc->chatbin.missions_assigned.end() ) {
        me_npc->chatbin.missions_assigned.push_back( live_miss );
    }
}

void talker_npc::set_companion_mission( const std::string &role_id )
{
    me_npc->companion_mission_role_id = role_id;
    talk_function::companion_mission( *me_npc );
}

void talker_npc::set_fac( const faction_id &new_fac_name )
{
    me_npc->set_fac( new_fac_name );
}

void talker_npc::add_faction_rep( const int rep_change )
{
    if( !me_npc->get_faction()->lone_wolf_faction ) {
        me_npc->get_faction()->likes_u += rep_change;
        me_npc->get_faction()->respects_u += rep_change;
        me_npc->get_faction()->trusts_u += rep_change;
    }
}

bool talker_npc_const::is_following() const
{
    return me_npc->is_following();
}

bool talker_npc_const::is_friendly( const Character &guy ) const
{
    return me_npc->is_friendly( guy );
}

bool talker_npc_const::is_enemy() const
{
    return me_npc->is_enemy();
}

bool talker_npc_const::is_player_ally()  const
{
    return me_npc->is_player_ally();
}

bool talker_npc_const::turned_hostile() const
{
    return me_npc->turned_hostile( interlocutor_id() );
}

void talker_npc::make_angry()
{
    me_npc->make_angry();
}

bool talker_npc_const::has_ai_rule( const std::string &type,
                                    const std::string &rule ) const
{
    if( type == "aim_rule" ) {
        auto rule_val = aim_rule_strs.find( rule );
        if( rule_val != aim_rule_strs.end() ) {
            return me_npc->rules.aim == rule_val->second;
        }
    } else if( type == "engagement_rule" ) {
        auto rule_val = combat_engagement_strs.find( rule );
        if( rule_val != combat_engagement_strs.end() ) {
            return me_npc->rules.engagement == rule_val->second;
        }
    } else if( type == "cbm_reserve_rule" ) {
        auto rule_val = cbm_reserve_strs.find( rule );
        if( rule_val != cbm_reserve_strs.end() ) {
            return me_npc->rules.cbm_reserve == rule_val->second;
        }
    } else if( type == "cbm_recharge_rule" ) {
        auto rule_val = cbm_recharge_strs.find( rule );
        if( rule_val != cbm_recharge_strs.end() ) {
            return me_npc->rules.cbm_recharge == rule_val->second;
        }
    } else if( type == "ally_rule" ) {
        auto rule_val = ally_rule_strs.find( rule );
        if( rule_val != ally_rule_strs.end() ) {
            return me_npc->rules.has_flag( rule_val->second.rule );
        }
    } else if( type == "ally_override" ) {
        auto rule_val = ally_rule_strs.find( rule );
        if( rule_val != ally_rule_strs.end() ) {
            return me_npc->rules.has_override_enable( rule_val->second.rule );
        }
    } else if( type == "pickup_rule" ) {
        if( rule == "any" ) {
            return !me_npc->rules.pickup_whitelist->empty();
        }
    }

    return false;
}

void talker_npc::toggle_ai_rule( const std::string &, const std::string &rule )
{
    auto toggle = ally_rule_strs.find( rule );
    if( toggle == ally_rule_strs.end() ) {
        return;
    }
    me_npc->rules.toggle_flag( toggle->second.rule );
    me_npc->invalidate_range_cache();
    me_npc->wield_better_weapon();
}

void talker_npc::set_ai_rule( const std::string &type, const std::string &rule )
{
    if( type == "aim_rule" ) {
        auto rule_val = aim_rule_strs.find( rule );
        if( rule_val != aim_rule_strs.end() ) {
            me_npc->rules.aim = rule_val->second;
            me_npc->invalidate_range_cache();
        }
    } else if( type == "engagement_rule" ) {
        auto rule_val = combat_engagement_strs.find( rule );
        if( rule_val != combat_engagement_strs.end() ) {
            me_npc->rules.engagement = rule_val->second;
            me_npc->invalidate_range_cache();
            me_npc->wield_better_weapon();
        }
    } else if( type == "cbm_reserve_rule" ) {
        auto rule_val = cbm_reserve_strs.find( rule );
        if( rule_val != cbm_reserve_strs.end() ) {
            me_npc->rules.cbm_reserve = rule_val->second;
        }
    } else if( type == "cbm_recharge_rule" ) {
        auto rule_val = cbm_recharge_strs.find( rule );
        if( rule_val != cbm_recharge_strs.end() ) {
            me_npc->rules.cbm_recharge = rule_val->second;
        }
    } else if( type == "ally_rule" ) {
        auto toggle = ally_rule_strs.find( rule );
        if( toggle == ally_rule_strs.end() ) {
            return;
        }
        me_npc->rules.set_flag( toggle->second.rule );
        me_npc->invalidate_range_cache();
        me_npc->wield_better_weapon();
    }
}

void talker_npc::clear_ai_rule( const std::string &, const std::string &rule )
{
    auto toggle = ally_rule_strs.find( rule );
    if( toggle == ally_rule_strs.end() ) {
        return;
    }
    me_npc->rules.clear_flag( toggle->second.rule );
    me_npc->invalidate_range_cache();
    me_npc->wield_better_weapon();
}

std::string talker_npc_const::get_job_description() const
{
    return me_npc->describe_mission();
}

std::string talker_npc_const::view_personality_traits() const
{
    // Special starting char so it doesn't appear as though the NPC is talking to us
    std::string assessment = "&";
    assessment += _( "<npc_name> seems to be:" );
    bool found_personality_trait = false;
    for( const auto &trait_data_pairs : me_npc->body_state().cached_mutations ) {
        const mutation_branch &mdata = trait_data_pairs.first.obj();
        if( mdata.personality_score ) {
            found_personality_trait = true;
            assessment += "\n";
            assessment += me_npc->mutation_name( mdata.id );
            assessment += " - ";
            assessment += me_npc->mutation_desc( mdata.id );
            // Example output:
            // John Doe seems to be:
            // Coward - John Doe flinches at the thought of fighting, whether it be other people or the undead.
            // Nice - John Doe has a higher than average altruism.
            // TRAIT NAME - TRAIT DESCRIPTION
        }
    }
    // Fallback
    if( !found_personality_trait ) {
        assessment += _( "\nNormal person - <npc_name> seems to be pretty normal." );
    }
    return assessment;
}

std::string talker_npc_const::evaluation_by( const_talker const &alpha ) const
{
    if( !alpha.can_see() ) {
        return _( "&You're blind and can't make anything out." );
    }

    ///\EFFECT_PER affects whether player can size up NPCs

    ///\EFFECT_INT slightly affects whether player can size up NPCs
    int ability = alpha.per_cur() * 3 + alpha.int_cur();
    if( ability <= 10 ) {
        return _( "&You can't make anything out." );
    }

    if( is_player_ally() || ability > 100 ) {
        ability = 100;
    }

    std::string info = "&";
    int str_range = static_cast<int>( 100 / ability );
    int str_min = static_cast<int>( me_npc->get_str_base() / str_range ) * str_range;
    info += string_format( _( "Str %d - %d" ), str_min, str_min + str_range );

    if( ability >= 40 ) {
        int dex_range = static_cast<int>( 160 / ability );
        int dex_min = static_cast<int>( me_npc->get_dex_base() / dex_range ) * dex_range;
        info += string_format( _( "  Dex %d - %d" ), dex_min, dex_min + dex_range );
    }

    if( ability >= 50 ) {
        int int_range = static_cast<int>( 200 / ability );
        int int_min = static_cast<int>( me_npc->get_int_base() / int_range ) * int_range;
        info += string_format( _( "  Int %d - %d" ), int_min, int_min + int_range );
    }

    if( ability >= 60 ) {
        int per_range = static_cast<int>( 240 / ability );
        int per_min = static_cast<int>( me_npc->get_per_base() / per_range ) * per_range;
        info += string_format( _( "  Per %d - %d" ), per_min, per_min + per_range );
    }
    needs_rates rates = ccb::domains::character::calc_needs_rates( *(me_npc) );
    if( ability >= 100 - ( get_sleepiness() / 10 ) ) {
        std::string how_tired;
        if( get_sleepiness() > sleepiness_levels::EXHAUSTED ) {
            how_tired = _( "Exhausted" );
        } else if( get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
            how_tired = _( "Dead tired" );
        } else if( get_sleepiness() > sleepiness_levels::TIRED ) {
            how_tired = _( "Tired" );
        } else {
            how_tired = _( "Not tired" );
            if( ability >= 100 ) {
                time_duration sleep_at = 5_minutes * ( sleepiness_levels::TIRED -
                                                       get_sleepiness() ) / rates.sleepiness;
                how_tired += _( ".  Will need sleep in " ) + to_string_approx( me_npc->world(), sleep_at );
            }
        }
        info += "\n" + how_tired;
    }
    if( ability >= 100 ) {
        if( get_thirst() < 100 ) {
            time_duration thirst_at = 5_minutes * ( 100 - get_thirst() ) / rates.thirst;
            if( thirst_at > 1_hours ) {
                info += _( "\nWill need water in " ) + to_string_approx( me_npc->world(), thirst_at );
            }
        } else {
            info += _( "\nThirsty" );
        }
        if( get_hunger() < 100 ) {
            time_duration hunger_at = 5_minutes * ( 100 - get_hunger() ) / rates.hunger;
            if( hunger_at > 1_hours ) {
                info += _( "\nWill need food in " ) + to_string_approx( me_npc->world(), hunger_at );
            }
        } else {
            info += _( "\nHungry" );
        }
    }
    return info;

}

bool talker_npc_const::has_activity() const
{
    return !me_npc->mind().activity.is_null();
}

bool talker_npc_const::is_myclass( const npc_class_id &class_to_check ) const
{
    return me_npc->myclass == class_to_check;
}

void talker_npc::set_class( const npc_class_id &new_class )
{
    me_npc->myclass = new_class;
}

void talker_npc::say( const std::string &speech )
{
    me_npc->say( speech );
}

std::string talker_npc_const::opinion_text() const
{
    return me_npc->opinion_text( interlocutor_id() );
}

void talker_npc::add_opinion( const npc_opinion &op )
{
    if( npc_opinion *const current = mutable_opinion() ) {
        *current += op;
    }
}

bool talker_npc::enslave_mind()
{
    if( !is_valid() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = me_npc->world();
    bool not_following = wr != nullptr &&
                         ccb::domains::game::get_follower_list( *wr ).count( me_npc->getID() ) == 0;
    me_npc->companion_mission_role_id.clear();
    if( Character *master = interlocutor_character() ) {
        talk_function::follow( *me_npc, *master );
    } else {
        talk_function::follow( *me_npc );
    }
    return not_following;
}

void talker_npc::set_first_topic( const std::string &chat_topic )
{
    me_npc->chatbin.first_topic = chat_topic;
}

bool talker_npc_const::is_safe() const
{
    return me_npc->is_safe();
}

void talker_npc::die( map *here )
{
    me_npc->die( here, nullptr );
    ccb::sim::WorldRuntime *const wr = me_npc->world();
    if( wr == nullptr || wr->overmaps() == nullptr ) {
        return;
    }
    const shared_ptr_fast<npc> guy = wr->overmaps()->find_npc( me_npc->getID() );
    if( guy && !guy->is_dead() ) {
        guy->marked_for_death = true;
    }
}

void talker_npc::set_npc_trust( const int trust )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->trust = trust;
    }
}

int talker_npc_const::get_npc_trust() const
{
    return opinion().trust;
}

void talker_npc::set_npc_fear( const int fear )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->fear = fear;
    }
}

int talker_npc_const::get_npc_fear() const
{
    return opinion().fear;
}

void talker_npc::set_npc_value( const int value )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->value = value;
    }
}

int talker_npc_const::get_npc_value() const
{
    return opinion().value;
}

void talker_npc::set_npc_anger( const int anger )
{
    if( npc_opinion *const op = mutable_opinion() ) {
        op->anger = anger;
    }
}

int talker_npc_const::get_npc_anger() const
{
    return opinion().anger;
}
