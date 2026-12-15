#include "domains/systems/type_id.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/items/auto_pickup.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/systems/cata_assert.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/game/world_ops.h"
#include "domains/npc/faction.h"
#include "domains/items/game_inventory.h"
#include "item.h"
#include "domains/npc/npc.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_companion.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_npc.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"

static const flag_id json_flag_NO_UNWIELD( "NO_UNWIELD" );
static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );

namespace
{
enum consumption_result {
    REFUSED = 0,
    CONSUMED_SOME, // Consumption didn't fail, but don't delete the item
    CONSUMED_ALL   // Consumption succeeded, delete the item
};
} // namespace

static consumption_result try_consume_food( npc &p, Character &giver, item &to_eat,
        const character_action_guard &recipient, const character_action_guard &donor,
        std::string &reason )
{
    if( !ccb::domains::character::can_consume_as_is( p, to_eat ) ) {
        reason = p.chat_snippets().snip_consume_cant_consume.translated();
        return REFUSED;
    }
    if( ccb::domains::items::rotten( to_eat ) && !p.has_trait( trait_SAPROVORE ) ) {
        //TODO: once npc needs are operational again check npc hunger state and allow eating if desperate
        reason = p.chat_snippets().snip_consume_rotten.translated();
        return REFUSED;
    }

    const auto &comest = to_eat.get_comestible();
    const time_duration consume_time = ccb::domains::character::get_consume_time( p, to_eat );
    const std::string accepted = p.chat_snippets().snip_consume_eat.translated();
    const int kcal = ccb::domains::character::compute_effective_nutrients( p, to_eat ).kcal();
    const int quench = comest->quench;
    const std::pair<int, int> fun = ccb::domains::character::fun_for( p, to_eat );
    const trinary consumed = ccb::domains::character::consume( p, to_eat );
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

    int trust_gain = std::clamp( static_cast<int>( std::round( trust_base ) ), 0, 4 );
    int value_gain = std::clamp( static_cast<int>( std::round( value_base ) ), 0, 4 );

    if( ( trust_gain > 0 || value_gain > 0 ) && giver.getID().is_valid() ) {
        npc_opinion &opinion = p.opinion_of( giver.getID() );
        opinion.trust += trust_gain;
        opinion.value += value_gain;
        add_msg_if_player_sees( p, _( "%s appreciates the food." ), p.disp_name() );
    }
    return consumed == trinary::ALL ? CONSUMED_ALL : CONSUMED_SOME;
}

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
        return try_consume_food( p, giver, to_eat, recipient, donor, reason );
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
    std::vector<item_location> candidates = player_character.all_items_loc();
    if( candidates.empty() ) {
        ccb::sim::messages::push( wr, m_info, "%s", _( "You have no items to offer." ) );
        return me_npc->chat_snippets().snip_give_cancel.translated();
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        options.push_back( { std::to_string( i ), candidates[i]->tname(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const offer_ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "talker_npc::offer_item", _( "Offer what?" ), std::move( options ) ) );
    if( !offer_ans || offer_ans->cancelled || !offer_ans->selected_index ||
        *offer_ans->selected_index < 0 ||
        static_cast<size_t>( *offer_ans->selected_index ) >= candidates.size() ) {
        return me_npc->chat_snippets().snip_give_cancel.translated();
    }
    item_location loc = std::move( candidates[*offer_ans->selected_index] );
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

namespace
{
template<typename TakeFn>
npc_item_offer_result offer_carry_item_to_npc( Character &donor, npc &recipient_npc,
        item_location &loc, const character_action_guard &giver,
        const character_action_guard &recipient, std::string &reason, const TakeFn &take )
{
    const bool volume = recipient_npc.can_pickVolume( *loc );
    const bool weight = ccb::domains::character::can_pickWeight( recipient_npc, *loc );
    if( volume && weight ) {
        const std::string accepted = recipient_npc.chat_snippets().snip_give_carry.translated();
        item prepared = *loc;
        ccb::domains::items::set_favorite( prepared, true );
        prepared.set_owner( recipient_npc );
        ccb::domains::character::transfer_item_to_inventory( recipient_npc, loc,
                std::move( prepared ), false, &donor );
        if( !loc ) {
            return take( accepted );
        }
    }
    if( !recipient || !giver ) {
        return { reason };
    }
    append_carry_rejection_reason( donor, recipient_npc, volume, weight, reason );
    return { reason };
}

template<typename StillOfferedFn, typename TakeFn>
npc_item_offer_result offer_armor_item_to_npc( npc &recipient_npc, item_location &loc,
        const bool donor_is_u, const std::optional<bool> replace_armor,
        const character_action_guard &recipient, const StillOfferedFn &still_offered,
        std::string &reason, const TakeFn &take )
{
    if( !loc->is_armor() || loc->is_gun() ) {
        return { reason };
    }
    const ret_val<void> possible = recipient_npc.can_wear( *loc, true );
    if( !possible.success() ) {
        return { possible.str() };
    }
    const ret_val<void> fits = recipient_npc.can_wear( *loc );
    if( !fits.success() ) {
        if( !replace_armor && !donor_is_u ) {
            return { fits.str(), true };
        }
        bool replace = false;
        if( replace_armor ) {
            replace = *replace_armor;
        } else {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        recipient_npc.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "talker_npc::replace_armor",
                            fits.str() + _( " Should I take something off?" ) ) );
            replace = ans != nullptr && !ans->cancelled && ans->confirmed;
        }
        if( !replace ) {
            return { fits.str() };
        }
    }
    if( !recipient || !still_offered() ) {
        return { reason };
    }
    const item prepared = *loc;
    if( recipient_npc.wear_if_wanted( prepared, reason, &loc ) ) {
        return take( reason );
    }
    return { reason };
}
} // namespace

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
        return offer_carry_item_to_npc( *donor, *me_npc, loc, giver, recipient, reason, take );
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

    return offer_armor_item_to_npc( *me_npc, loc, donor_is_u, replace_armor, recipient,
                                    still_offered, reason, take );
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
