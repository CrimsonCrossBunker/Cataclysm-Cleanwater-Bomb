#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/player_control.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctalk_rules.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::dialogue_split;

namespace
{

const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );

struct character_npc_binding {
    talkfunction_ptr key;
    void ( *fn )( npc &, Character & );
    dialogue_consequence consequence;
};

map &builtin_target_map( const dialogue &d, const bool is_npc )
{
    talker *const actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *const actor_creature = actor != nullptr ? actor->get_creature() : nullptr;
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    return rt->current_map();
}

bool try_bind_mission_or_char_npc_effect( talk_effect_t &target, const talkfunction_ptr ptr )
{
    struct dialogue_fn_binding {
        talkfunction_ptr key;
        void ( *fn )( dialogue & );
    };
    static const dialogue_fn_binding dialogue_bindings[] = {
        { &talk_function::assign_mission, []( dialogue & d ) { mission_dialogue::assign_selected_mission( d ); } },
        { &talk_function::mission_success, []( dialogue & d ) { mission_dialogue::succeed_selected_mission( d ); } },
        { &talk_function::mission_failure, []( dialogue & d ) { mission_dialogue::fail_selected_mission( d ); } },
        { &talk_function::clear_mission, []( dialogue & d ) { mission_dialogue::clear_selected_mission( d ); } },
        { &talk_function::start_training, []( dialogue & d ) { mission_dialogue::start_selected_training( d ); } },
        { &talk_function::start_training_npc, []( dialogue & d ) { mission_dialogue::start_selected_training_npc( d ); } },
        { &talk_function::start_training_seminar, []( dialogue & d ) { mission_dialogue::start_selected_training_seminar( d ); } },
        { &talk_function::mission_reward, []( dialogue & d ) { mission_dialogue::reward_selected_mission( d ); } },
        { &talk_function::start_trade, &talk_function::start_trade_for_dialogue },
    };
    for( const dialogue_fn_binding &b : dialogue_bindings ) {
        if( ptr == b.key ) {
            target.set_effect_consequence( talk_effect_fun_t( b.fn ), dialogue_consequence::none );
            return true;
        }
    }

    static const character_npc_binding char_npc_bindings[] = {
        { static_cast<talkfunction_ptr>( &talk_function::give_equipment ), &talk_function::give_equipment, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::lesser_give_aid ), &talk_function::lesser_give_aid, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::lesser_give_all_aid ), &talk_function::lesser_give_all_aid, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::give_aid ), &talk_function::give_aid, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::give_all_aid ), &talk_function::give_all_aid, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::repair_bionic_limbs ), &talk_function::repair_bionic_limbs, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::buy_haircut ), &talk_function::buy_haircut, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::buy_shave ), &talk_function::buy_shave, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::morale_chat_activity ), &talk_function::morale_chat_activity, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::follow ), &talk_function::follow, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::drop_stolen_item ), &talk_function::drop_stolen_item, dialogue_consequence::none },
        { static_cast<talkfunction_ptr>( &talk_function::player_weapon_away ), &talk_function::player_weapon_away, dialogue_consequence::helpless },
        { static_cast<talkfunction_ptr>( &talk_function::player_weapon_drop ), &talk_function::player_weapon_drop, dialogue_consequence::helpless },
        { static_cast<talkfunction_ptr>( &talk_function::lead_to_safety ), &talk_function::lead_to_safety, dialogue_consequence::none },
    };
    for( const character_npc_binding &b : char_npc_bindings ) {
        if( ptr == b.key ) {
            void ( *fn )( npc &, Character & ) = b.fn;
            target.set_effect_consequence(
            talk_effect_fun_t( [fn]( dialogue & d ) {
                Character *const u = mission_dialogue::resolve_dialogue_character( d, false );
                npc *const p = mission_dialogue::resolve_dialogue_npc( d, true );
                if( u != nullptr && p != nullptr && d.has_beta ) {
                    fn( *p, *u );
                }
            } ), b.consequence );
            return true;
        }
    }
    return false;
}

std::set<item *> collect_bulk_trade_items( talker &seller, const itype_id &traded_itype_id )
{
    std::set<item *> items_to_transfer;
    seller.get_character()->visit_items( [&]( item * visited, item * parent ) {
        if( visited->typeId() == traded_itype_id ) {
            if( parent && ( ccb::domains::items::all_pockets_sealed( *parent ) ||
                            visited->made_of( phase_id::LIQUID ) ||
                            parent->has_flag( json_flag_NO_UNLOAD ) ) ) {
                items_to_transfer.emplace( parent );
            } else {
                items_to_transfer.emplace( visited );
            }
        }
        return VisitResponse::NEXT;
    } );
    return items_to_transfer;
}

bool confirm_bulk_transfer( const dialogue &d, talker &seller, const std::set<item *> &items,
                            const bool is_trade, const int number_to_transfer )
{
    Character *const seller_ch = seller.get_character();
    ccb::sim::WorldRuntime *const seller_rt =
        ( seller_ch != nullptr && seller_ch->world() != nullptr ) ? seller_ch->world() : d.world();
    if( seller_ch == nullptr || seller_rt == nullptr ||
        seller_rt->primary_avatar() == nullptr || seller_ch != &seller_rt->player() ) {
        return true;
    }
    std::string warning = _( "Really continue?  You will hand over the following items:" );
    int num_warnings = 0;
    for( item *checked_item : items ) {
        warning += "\n" + checked_item->tname();
        num_warnings++;
        if( !is_trade && num_warnings >= number_to_transfer ) {
            break;
        }
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                seller_rt, ccb::protocol::ChoiceSpec::confirm( "npctalk::bulk_trade_confirm", warning ) );
    return ans != nullptr && !ans->cancelled && ans->confirmed;
}

void transfer_bulk_items( talker &seller, talker &buyer, const std::set<item *> &items )
{
    for( item *transferred : items ) {
        item transfer_copy( *transferred );
        transfer_copy.set_owner( *buyer.get_character() );
        buyer.i_add_or_drop( transfer_copy );
        seller.remove_items_with( [transferred]( const item & it ) {
            return &it == const_cast<const item *>( transferred );
        } );
    }
}

void execute_bulk_trade( dialogue &d, talker &seller, talker &buyer, const bool is_npc,
                         const itype_id &traded_itype_id, const std::set<item *> &items )
{
    const int npc_debt = d.actor( true )->debt();
    int price = total_price( seller, traded_itype_id ) * ( is_npc ? -1 : 1 ) + npc_debt;
    if( d.actor( true )->get_faction() && d.actor( true )->get_faction()->currency.is_empty() ) {
        debugmsg( "%s has no faction currency to pay with in bulk_trade_accept!",
                  d.actor( true )->disp_name() );
        return;
    }
    const itype_id &currency_type = d.actor( true )->get_faction()->currency;
    item one_currency_unit( currency_type );
    const int unit_value = d.actor( true )->value( one_currency_unit );
    if( unit_value <= 0 ) {
        debugmsg( "%s pays in bulk_trade_accept with faction currency worth %d!",
                  d.actor( true )->disp_name(), unit_value );
        return;
    }
    int num_currency = price / unit_value;
    if( is_npc ) {
        num_currency = std::min( num_currency, buyer.charges_of( currency_type ) );
        buyer.use_charges( currency_type, num_currency );
    } else if( num_currency == 1 ) {
        notify_or_popup_dialogue( d.world(), "npctalk::bulk_trade",
                                  string_format( _( "%1$s gives you a %2$s." ), buyer.disp_name(),
                                          one_currency_unit.tname() ) );
    } else if( num_currency > 1 ) {
        notify_or_popup_dialogue( d.world(), "npctalk::bulk_trade",
                                  string_format( _( "%1$s gives you %2$d %3$s." ), buyer.disp_name(),
                                          num_currency, one_currency_unit.tname() ) );
    }
    for( int i = 0; i < num_currency; i++ ) {
        seller.i_add( one_currency_unit );
        price -= unit_value;
    }
    d.actor( true )->add_debt( -npc_debt );
    d.actor( true )->add_debt( price );
    transfer_bulk_items( seller, buyer, items );
}

void execute_bulk_donate( talker &seller, talker &buyer, const itype_id &traded_itype_id,
                          const std::set<item *> &items, const int number_to_transfer )
{
    int number_transferred = 0;
    for( item *transferred : items ) {
        item transfer_copy( *transferred );
        transfer_copy.set_owner( *buyer.get_character() );
        buyer.i_add_or_drop( transfer_copy );
        if( transferred->typeId() != traded_itype_id ) {
            number_transferred += item( traded_itype_id ).count_by_charges() ?
                                  transferred->charges_of( traded_itype_id ) :
                                  transferred->amount_of( traded_itype_id );
        } else {
            number_transferred += transferred->count_by_charges() ? transferred->charges : 1;
        }
        seller.remove_items_with( [transferred]( const item & it ) {
            return &it == const_cast<const item *>( transferred );
        } );
        if( number_transferred >= number_to_transfer ) {
            return;
        }
    }
}

talk_effect_fun_t::func make_bulk_trade_action( const bool is_trade, const bool is_npc )
{
    return [is_trade, is_npc]( dialogue & d ) {
        talker *const seller = d.actor( is_npc );
        talker *const buyer = d.actor( !is_npc );
        const itype_id traded_itype_id = d.cur_item;
        const int number_to_transfer = -1;
        const std::set<item *> items = collect_bulk_trade_items( *seller, traded_itype_id );
        if( !confirm_bulk_transfer( d, *seller, items, is_trade, number_to_transfer ) ) {
            return;
        }
        if( is_trade ) {
            execute_bulk_trade( d, *seller, *buyer, is_npc, traded_itype_id, items );
        } else {
            execute_bulk_donate( *seller, *buyer, traded_itype_id, items, number_to_transfer );
        }
    };
}

talk_effect_fun_t::func make_npc_rules_menu_action()
{
    return []( const dialogue & d ) {
        npc *const guy = d.actor( true )->get_npc();
        if( guy == nullptr ) {
            return;
        }
        std::vector<std::string> rule_keys;
        std::vector<ccb::protocol::ChoiceOption> options;
        for( const auto &entry : ally_rule_strs ) {
            const bool active = guy->rules.has_flag( entry.second.rule );
            rule_keys.push_back( entry.first );
            options.push_back( {
                entry.first,
                string_format( "[%s] %s", active ? "X" : " ", entry.first ),
                true
            } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    guy->world() != nullptr ? guy->world() : d.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "dialogue::follower_rules", _( "Toggle follower rule:" ), std::move( options ) ) );
        if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < rule_keys.size() ) {
            d.actor( true )->toggle_ai_rule( "ally_rule", rule_keys[*ans->selected_index] );
        }
    };
}

talk_effect_fun_t::func make_ranged_attack_action( const bool is_npc )
{
    return [is_npc]( dialogue & d ) {
        talker *const target = d.actor( !is_npc );
        Character *const attacker = d.actor( is_npc )->get_character();
        Creature *const c = target->get_creature();
        if( c == nullptr || attacker == nullptr ) {
            return;
        }
        item_location wielded = attacker->get_wielded_item();
        if( !wielded || !wielded->is_gun() ) {
            return;
        }
        const gun_mode mode = ccb::domains::items::gun_current_mode( *wielded );
        const ccb::sim::WorldRuntime *const wr =
            attacker->world() != nullptr ? attacker->world() : d.world();
        const int available = mode.shots_available( calendar::now( wr ) );
        if( available > 0 && ccb::domains::items::ammo_sufficient( *wielded, attacker, available * 2 ) ) {
            attacker->fire_gun( builtin_target_map( d, is_npc ), c->pos_bub(), mode );
        }
    };
}

talk_effect_fun_t::func make_make_radio_representative_action( const bool is_beta )
{
    return [is_beta]( const dialogue & d ) {
        talker *const representative = d.actor( is_beta );
        npc *const guy = representative != nullptr ? representative->get_npc() : nullptr;
        if( guy == nullptr ) {
            debugmsg( "Trying to make radio representative, but %s talker is nullptr.  %s",
                      is_beta ? "beta" : "alpha", d.get_callstack() );
            return;
        }
        guy->faction_representative = true;
        talker *const other = d.actor( !is_beta );
        Character *const contact_owner = other != nullptr ? other->get_character() : nullptr;
        if( contact_owner != nullptr && contact_owner != guy && guy->getID().is_valid() ) {
            contact_owner->identity().faction_representatives.insert( guy->getID() );
        }
    };
}

talk_effect_fun_t::func make_wants_to_talk_action( const bool is_npc )
{
    return [is_npc]( const dialogue & d ) {
        npc *const p = d.actor( is_npc )->get_npc();
        if( p == nullptr || p->get_attitude() == NPCATT_TALK ) {
            return;
        }
        ccb::sim::WorldRuntime *const rt = p->world() != nullptr ? p->world() : d.world();
        cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                     rt->primary_avatar() != nullptr );
        if( p->sees( rt->current_map(), rt->player() ) ) {
            ccb::sim::messages::push( rt, _( "%s wants to talk to you." ), p->get_name() );
        }
        p->set_attitude( NPCATT_TALK );
    };
}

talk_effect_fun_t::func make_take_control_action()
{
    return []( const dialogue & d ) {
        Character *const alpha = d.actor( false )->get_character();
        ccb::sim::WorldRuntime *const alpha_rt =
            ( alpha != nullptr && alpha->world() != nullptr ) ? alpha->world() : d.world();
        if( alpha == nullptr || alpha_rt == nullptr || alpha_rt->primary_avatar() == nullptr ||
            alpha != &alpha_rt->player() ) {
            return;
        }
        if( npc *const target_npc = d.actor( true )->get_npc() ) {
            ccb::sim::WorldRuntime *const npc_rt =
                target_npc->world() != nullptr ? target_npc->world() : alpha_rt;
            cata_assert( npc_rt != nullptr && npc_rt->primary_avatar() != nullptr );
            ccb::domains::character::control_npc( npc_rt->u(), *target_npc );
        }
    };
}

} // namespace

void talk_effect_t::set_effect( const talkfunction_ptr ptr )
{
    if( try_bind_mission_or_char_npc_effect( *this, ptr ) ) {
        return;
    }
    if( ptr == &talk_function::select_vehicle_part_service ||
        ptr == static_cast<talkfunction_ptr>( &talk_function::barber_beard ) ||
        ptr == static_cast<talkfunction_ptr>( &talk_function::barber_hair ) ||
        ptr == static_cast<talkfunction_ptr>( &talk_function::bionic_install ) ||
        ptr == &talk_function::bionic_install_allies ||
        ptr == static_cast<talkfunction_ptr>( &talk_function::bionic_remove ) ||
        ptr == &talk_function::bionic_remove_allies ||
        ptr == &talk_function::copy_npc_rules ||
        ptr == &talk_function::set_npc_pickup ||
        ptr == &talk_function::pick_style ||
        ptr == &talk_function::reveal_stats ||
        ptr == &talk_function::assign_camp ) {
        set_effect_consequence(
        talk_effect_fun_t( [ptr]( dialogue & d ) {
            Character *const u = mission_dialogue::resolve_dialogue_character( d, false );
            npc *const p = mission_dialogue::resolve_dialogue_npc( d, true );
            ccb::sim::WorldRuntime *const rt =
                ( p != nullptr && p->world() != nullptr ) ? p->world() : d.world();
            if( rt != nullptr && rt->primary_avatar() != nullptr && u == &rt->u() &&
                p != nullptr && d.has_beta ) {
                ptr( *p );
            }
        } ), dialogue_consequence::none );
        return;
    }
    const talk_effect_fun_t npctalk_setter( ptr );
    dialogue_consequence response = dialogue_consequence::none;
    if( ptr == &talk_function::hostile ) {
        response = dialogue_consequence::hostile;
    } else if( ptr == static_cast<talkfunction_ptr>( &talk_function::player_weapon_drop ) ||
               ptr == static_cast<talkfunction_ptr>( &talk_function::player_weapon_away ) ||
               ptr == &talk_function::start_mugging ) {
        response = dialogue_consequence::helpless;
    }
    set_effect_consequence( npctalk_setter, response );
}

namespace
{

const std::unordered_map<std::string_view, void( * )( npc & )> &builtin_npc_actions()
{
    static const std::unordered_map<std::string_view, void( * )( npc & )> static_functions = {
#define WRAP( function ) { #function, &talk_function::function }
        WRAP( assign_mission ), WRAP( mission_success ), WRAP( mission_failure ),
        WRAP( clear_mission ), WRAP( mission_reward ), WRAP( start_trade ),
        WRAP( sort_loot ), WRAP( find_mount ), WRAP( dismount ),
        WRAP( do_chop_plank ), WRAP( do_vehicle_deconstruct ), WRAP( do_vehicle_repair ),
        WRAP( select_vehicle_part_service ), WRAP( quote_vehicle_full_repair ),
        WRAP( start_vehicle_full_repair ), WRAP( do_chop_trees ), WRAP( do_fishing ),
        WRAP( do_construction ), WRAP( do_mining ), WRAP( do_mopping ),
        WRAP( do_read ), WRAP( do_eread ), WRAP( do_read_repeatedly ),
        WRAP( do_study ), WRAP( do_craft ), WRAP( do_butcher ), WRAP( do_farming ),
        WRAP( assign_guard ), WRAP( assign_camp ), WRAP( abandon_camp ),
        WRAP( stop_guard ), WRAP( return_to_camp_duties ), WRAP( start_camp ),
        WRAP( buy_cow ), WRAP( buy_chicken ), WRAP( buy_horse ),
        WRAP( basecamp_mission ), WRAP( wake_up ), WRAP( reveal_stats ),
        WRAP( end_conversation ), WRAP( insult_combat ), WRAP( give_equipment ),
        WRAP( lesser_give_aid ), WRAP( lesser_give_all_aid ), WRAP( give_aid ),
        WRAP( give_all_aid ), WRAP( barber_beard ), WRAP( barber_hair ),
        WRAP( buy_haircut ), WRAP( buy_shave ), WRAP( morale_chat_activity ),
        WRAP( bionic_install ), WRAP( bionic_install_allies ), WRAP( bionic_remove ),
        WRAP( bionic_remove_allies ), WRAP( repair_bionic_limbs ),
        WRAP( drop_items_in_place ), WRAP( follow ), WRAP( follow_only ),
        WRAP( deny_follow ), WRAP( deny_lead ), WRAP( deny_equipment ),
        WRAP( deny_train ), WRAP( deny_personal_info ), WRAP( hostile ),
        WRAP( flee ), WRAP( leave ), WRAP( stop_following ), WRAP( revert_activity ),
        WRAP( goto_location ), WRAP( stranger_neutral ), WRAP( start_mugging ),
        WRAP( player_leaving ), WRAP( drop_weapon ), WRAP( drop_stolen_item ),
        WRAP( remove_stolen_status ), WRAP( player_weapon_away ),
        WRAP( player_weapon_drop ), WRAP( lead_to_safety ), WRAP( start_training ),
        WRAP( start_training_npc ), WRAP( start_training_seminar ),
        WRAP( copy_npc_rules ), WRAP( set_npc_pickup ), WRAP( npc_thankful ),
        WRAP( clear_overrides ), WRAP( pick_style ), WRAP( do_disassembly ),
        WRAP( distribute_food_auto ), WRAP( nothing )
#undef WRAP
    };
    return static_functions;
}

bool apply_builtin_custom_action( talk_effect_t &target, const std::string_view action_id )
{
    if( action_id == "u_bulk_trade_accept" || action_id == "npc_bulk_trade_accept" ||
        action_id == "u_bulk_donate" || action_id == "npc_bulk_donate" ) {
        const bool is_trade = action_id == "u_bulk_trade_accept" || action_id == "npc_bulk_trade_accept";
        const bool is_npc = action_id == "npc_bulk_trade_accept" || action_id == "npc_bulk_donate";
        target.set_effect( talk_effect_fun_t( make_bulk_trade_action( is_trade, is_npc ) ) );
    } else if( action_id == "lightning" ) {
        target.set_effect( talk_effect_fun_t( []( const dialogue & d ) {
            const ccb::sim::WorldRuntime *const rt = d.world();
            cata_assert( rt != nullptr && rt->primary_avatar() != nullptr && rt->weather() != nullptr );
            if( rt->player().posz() >= 0 ) {
                rt->weather()->lightning_active = true;
            }
        } ) );
    } else if( action_id == "u_vomit" || action_id == "npc_vomit" ) {
        const bool is_npc = action_id == "npc_vomit";
        target.set_effect( talk_effect_fun_t( [is_npc]( dialogue & d ) {
            if( Character *const ch = d.actor( is_npc )->get_character() ) {
                ch->vomit();
            }
        } ) );
    } else if( action_id == "u_marlossify" || action_id == "npc_marlossify" ) {
        const bool is_npc = action_id == "npc_marlossify";
        target.set_effect( talk_effect_fun_t( [is_npc]( dialogue & d ) {
            map &here = builtin_target_map( d, is_npc );
            fungal_effects().marlossify( here, d.actor( is_npc )->pos_bub( here ) );
        } ) );
    } else if( action_id == "u_die" || action_id == "npc_die" ) {
        const bool is_npc = action_id[0] == 'n';
        target.set_effect( talk_effect_fun_t( [is_npc]( const dialogue & d ) {
            map &here = builtin_target_map( d, is_npc );
            d.actor( is_npc )->die( &here );
        } ) );
    } else if( action_id == "u_cancel_activity" || action_id == "npc_cancel_activity" ) {
        const bool is_npc = action_id[0] == 'n';
        target.set_effect( talk_effect_fun_t( [is_npc]( const dialogue & d ) {
            if( Character *const ch = d.actor( is_npc )->get_character() ) {
                ch->cancel_activity();
            }
        } ) );
    } else if( action_id == "u_prevent_death" || action_id == "npc_prevent_death" ) {
        const bool is_npc = action_id[0] == 'n';
        target.set_effect( talk_effect_fun_t( [is_npc]( const dialogue & d ) {
            if( Character *const ch = d.actor( is_npc )->get_character() ) {
                ch->prevent_death();
            }
        } ) );
    } else if( action_id == "next_weather" ) {
        target.set_effect( talk_effect_fun_t( []( const dialogue & d ) {
            ccb::sim::WorldRuntime *const rt = d.world();
            cata_assert( rt != nullptr && rt->weather() != nullptr );
            rt->weather()->set_nextweather( calendar::now( rt ) );
        } ) );
    } else if( action_id == "npc_gets_item" || action_id == "npc_gets_item_to_use" ) {
        const bool to_use = action_id == "npc_gets_item_to_use";
        target.set_effect( talk_effect_fun_t( [to_use]( dialogue & d ) {
            d.offer_item_to_interlocutor( to_use );
        } ) );
    } else if( action_id == "u_ranged_attack" || action_id == "npc_ranged_attack" ) {
        target.set_effect( talk_effect_fun_t( make_ranged_attack_action( action_id[0] == 'n' ) ) );
    } else if( action_id == "open_dialogue" ) {
        target.set_effect( talk_effect_fun_t( [open = dialogue_action::open_conversation( str_or_var( "" ) )]
        ( const dialogue & d ) {
            static_cast<void>( open( d ) );
        } ) );
    } else if( action_id == "take_control" ) {
        target.set_effect( talk_effect_fun_t( make_take_control_action() ) );
    } else if( action_id == "take_control_menu" ) {
        target.set_effect( talk_effect_fun_t( []( const dialogue & d ) {
            ccb::sim::WorldRuntime *const rt = d.world();
            if( rt != nullptr && rt->primary_avatar() != nullptr ) {
                ccb::domains::character::control_npc_menu( rt->u() );
            }
        } ) );
    } else if( action_id == "u_make_radio_representative" || action_id == "npc_make_radio_representative" ) {
        target.set_effect( talk_effect_fun_t( make_make_radio_representative_action( action_id[0] == 'n' ) ) );
    } else if( action_id == "u_wants_to_talk" || action_id == "npc_wants_to_talk" ) {
        target.set_effect( talk_effect_fun_t( make_wants_to_talk_action( action_id[0] == 'n' ) ) );
    } else if( action_id == "npc_rules_menu" ) {
        target.set_effect( talk_effect_fun_t( make_npc_rules_menu_action() ) );
    } else {
        return false;
    }
    return true;
}

} // namespace

bool dialogue_action::apply_builtin_action( talk_effect_t &target, const std::string_view action_id,
        const std::string_view )
{
    const auto &static_functions = builtin_npc_actions();
    if( const auto iter = static_functions.find( action_id ); iter != static_functions.end() ) {
        target.set_effect( iter->second );
        return true;
    }
    return apply_builtin_custom_action( target, action_id );
}
