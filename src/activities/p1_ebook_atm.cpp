#include "activities/activity_actor.h"
#include <algorithm>
#include <stdexcept>
#include <vector>
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_study_loot.h"
#include "activities/activity_item_handling.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor_transform_tools.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const ammotype ammo_money( "money" );
static const itype_id itype_cash_card( "cash_card" );

int ebooksave_activity_actor::total_pages(
    const std::vector<item_location> &books )
{
    int pages = 0;
    for( const item_location &book : books ) {
        pages += ccb::domains::items::pages_in_book( *book->type );
    }
    return pages;
}

time_duration ebooksave_activity_actor::required_time(
    const std::vector<item_location> &books )
{
    return total_pages( books ) * time_per_page;
}

// TODO(multimag): UI estimate uses ammo_required for legacy compatibility;
// for multimag conversions of e-readers this would need a uses-based formula.
int ebooksave_activity_actor::required_charges(
    const std::vector<item_location> &books,
    const item_location &ereader )
{
    const int charges = total_pages( books ) / pages_per_charge;
    return charges * ccb::domains::items::ammo_required( *( ereader ) );
}

void ebooksave_activity_actor::start_scanning_next_book( player_activity &act )
{
    while( !books.empty() && !books.back() ) {
        add_msg_debug( debugmode::DF_ACT_EBOOK, "Skipping unavailable book at %s",
                       books.back().describe() );
        books.pop_back();
    }
    if( books.empty() ) {
        act.moves_left = 0;
        return;
    }
    const item_location &current_book = books.back();
    const int pages_in_current_book = ccb::domains::items::pages_in_book( *current_book->type );
    turns_left_on_current_book = to_turns<int>( pages_in_current_book * time_per_page );
    act.moves_left = to_moves<int>( required_time( books ) );
}

void ebooksave_activity_actor::start( player_activity &act, Character &/*who*/ )
{
    const time_duration scanning_time = required_time( books );
    add_msg_debug( debugmode::DF_ACT_EBOOK, "scanning_time time = %s",
                   to_string_writable( scanning_time ) );
    act.moves_total = to_moves<int>( scanning_time );
    start_scanning_next_book( act );
}

void ebooksave_activity_actor::do_turn( player_activity &act, Character &who )
{
    // The device may have disappeared, or its item_location may have failed to
    // resolve after loading a save.  Do not dereference a lost (or legacy
    // index-mismatched) target.
    if( !ereader || !ccb::domains::items::is_estorage( *( ereader ) ) ) {
        who.add_msg_player_or_npc(
            _( "You no longer have the e-book reader!" ),
            _( "<npcname> no longer has the e-book reader!" ) );
        act.set_to_null();
        return;
    }

    // only consume charges every pages_per_charge pages
    if( calendar::once_every( who.world(), pages_per_charge * time_per_page ) ) {
        if( !ccb::domains::items::ammo_sufficient( *( ereader ),  &who ) ) {
            add_msg_if_player_sees(
                who,
                _( "%1$s %2$s ran out of batteries." ),
                who.disp_name( true, true ),
                item::nname( ereader->typeId() ) );
            who.cancel_activity();
            return;
        }

        if( who.world() == nullptr ) {
            throw std::logic_error( "Activity character has no bound WorldRuntime" );
        }
        map &here = who.world()->current_map();
        ccb::domains::items::consume_tool_uses( *( ereader ),  1, here, who.pos_bub(), &who );
    }

    turns_left_on_current_book--;
    if( turns_left_on_current_book > 0 ) {
        return; // not fully scanned yet
    }

    // We have now spent enough time to fully scan current book
    completed_scanning_current_book( act, who );
}

void ebooksave_activity_actor::completed_scanning_current_book( player_activity &act,
        Character &who )
{
    item_location scanned_book = books.back();

    books.pop_back();
    if( scanned_book ) {

        ereader->put_in( *scanned_book, pocket_type::E_FILE_STORAGE );

        if( who.world() != nullptr && who.world()->controls() != nullptr ?
            who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
            if( ccb::domains::items::is_identifiable( *( scanned_book ) ) &&
                !who.has_identified( scanned_book->typeId() ) ) {
                who.identify( *scanned_book );
            }
        }
        handled_books++;
    } else {
        add_msg_debug( debugmode::DF_ACT_EBOOK,
                       "Spent time to scan book at %s, but it is no longer available?",
                       scanned_book.describe() );
    }
    start_scanning_next_book( act );
}

void ebooksave_activity_actor::finish( player_activity &act, Character &who )
{
    while( !books.empty() ) {
        // We can end up here with books left if the player has speed>100
        completed_scanning_current_book( act, who );
    }
    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You scan %d %s into your device." ),
                                  handled_books,
                                  n_gettext( "book", "books", handled_books ) );
    } else {
        if( who.world() != nullptr && who.world()->controls() != nullptr ?
            who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
            who.add_msg_if_player( m_info, _( "You scan %d %s into your device." ), handled_books,
                                   n_gettext( "book", "books", handled_books ) );
        }
        add_msg_if_player_sees( who, _( "%s scans %d %s into their device." ),
                                who.disp_name( false, true ), handled_books, n_gettext( "book", "books", handled_books ) );
    }
    act.set_to_null();
}

void ebooksave_activity_actor::canceled( player_activity &act, Character &who )
{
    if( who.world() != nullptr && &who == who.world()->primary_character() ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You stop scanning the remaining books." ) );
    } else {
        if( who.world() != nullptr && who.world()->controls() != nullptr ?
            who.world()->controls()->controlled( who ) : who.has_native_player_control() ) {
            who.add_msg_if_player( m_info, _( "You stop scanning the remaining books." ) );
        }
        add_msg_if_player_sees( who, _( "%s stops scanning books." ),
                                who.disp_name( false, true ) );
    }
    act.set_to_null();
}

void ebooksave_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "books", books );
    jsout.member( "ereader", ereader );
    jsout.member( "handled_books", handled_books );
    jsout.member( "turns_left_on_current_book", turns_left_on_current_book );
    jsout.end_object();
}

std::unique_ptr<activity_actor> ebooksave_activity_actor::deserialize( JsonValue &jsin )
{
    ebooksave_activity_actor actor = ebooksave_activity_actor( {}, {} );

    JsonObject data = jsin.get_object();
    data.read( "books", actor.books );
    if( data.has_member( "book" ) ) {
        // legacy compatibility: in 0.G, this activity only handled one book each
        item_location book;
        data.read( "book", book );
        actor.books.push_back( book );
    }
    data.read( "ereader", actor.ereader );
    data.read( "handled_books", actor.handled_books );
    data.read( "turns_left_on_current_book", actor.turns_left_on_current_book );
    return actor.clone();
}

void atm_activity_actor::start( player_activity &act, Character & )
{
    time_duration total_time = 0_seconds;
    switch( option_selected ) {
        case purchase_card:
            total_time = 5_seconds;
            break;
        case deposit_money:
        case withdraw_money:
            total_time = 10_seconds;
            break;
        case exchange_cash:
        case transfer_all_money:
        default:
            break;
    }
    act.moves_total = to_moves<int>( total_time );
    act.moves_left = act.moves_total;
}

void atm_activity_actor::do_turn( player_activity &act, Character &who )
{

    if( option_selected == exchange_cash ) {
        // while the ATM activity is time-based, this option runs until invalid
        act.moves_left = calendar::INDEFINITELY_LONG;
        // get cash card
        item_location destination_cash_card;
        const std::vector<item_location> cash_cards = ccb::domains::character::cache_get_items_with( who,
                "is_cash_card",
                &item::is_cash_card );
        if( cash_cards.empty() ) {
            const std::string msg = _( "You do not have a cash card." );
            if( ccb::sim::prompts::notify_item_popup(
                    "p1_ebook_atm::no_cash_card", msg ) ) {
                who.add_msg_if_player( m_info, msg );
            }
            act.set_to_null();
            return;
        }
        destination_cash_card = *std::max_element( cash_cards.begin(),
        cash_cards.end(), []( const item_location & a, const item_location & b ) {
            return a->ammo_remaining() < b->ammo_remaining();
        } );

        // get first physical cash item; deposit exactly one bill per turn
        item *cash_item = nullptr;
        who.visit_items( [&]( item * e, const item * ) {
            if( e->type->has_flag( flag_OLD_CURRENCY ) ) {
                cash_item = e;
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );
        if( !cash_item ) {
            finish( act, who );
            return;
        }

        // immediately convert bill to e-money
        int value = units::to_cent( cash_item->type->price );
        value *= 0.99;  // subtract fee
        if( value > ccb::domains::items::ammo_capacity( *destination_cash_card, ammo_money, false,
                who.world() ) - destination_cash_card->ammo_remaining() ) {
            const std::string msg = _( "Destination card is full." );
            if( ccb::sim::prompts::notify_item_popup(
                    "p1_ebook_atm::card_full", msg ) ) {
                who.add_msg_if_player( m_info, msg );
            }
            act.set_to_null();
            return;
        }
        if( cash_item->charges > 1 ) {
            cash_item->charges--;
        } else {
            form_loc_recursive<Character>( who, *cash_item ).remove_item();
        }
        destination_cash_card->ammo_set( destination_cash_card->ammo_default(),
                                         destination_cash_card->ammo_remaining() + value );

    } else if( option_selected == transfer_all_money ) {
        // while the ATM activity is time-based, this option runs until invalid
        act.moves_left = calendar::INDEFINITELY_LONG;
        // get first available cash card
        item_location destination_cash_card;
        std::vector<item_location> cash_cards_on_hand = ccb::domains::character::cache_get_items_with( who,
                "is_cash_card",
                &item::is_cash_card );
        // if there aren't any, then we're done
        if( cash_cards_on_hand.empty() ) {
            ccb::sim::messages::push( who.world(),  m_info, _( "You do not have any cash cards!" ) );
            act.set_to_null();
            return;
        }
        destination_cash_card = *cash_cards_on_hand.begin();

        bool card_transferred = false;
        // find first available non-destination cash card with e-cash, re-run next turn
        for( item_location &cash_card_withdraw : cash_cards_on_hand ) {
            if( cash_card_withdraw == destination_cash_card ||
                cash_card_withdraw->ammo_remaining() <= 0 ||
                cash_card_withdraw->typeId() != itype_cash_card ) {
                continue;
            }
            // should we check for max capacity here?
            if( cash_card_withdraw->ammo_remaining() >
                ccb::domains::items::ammo_capacity( *destination_cash_card, ammo_money, false,
                                                    who.world() ) - destination_cash_card->ammo_remaining() ) {
                ccb::sim::messages::push( who.world(),  m_info,
                                          _( "Your highest-value cash card is full; remove from inventory and try another cash card." ) );
                act.set_to_null();
                return;
            }
            destination_cash_card->ammo_set( destination_cash_card->ammo_default(),
                                             cash_card_withdraw->ammo_remaining() + destination_cash_card->ammo_remaining() );
            cash_card_withdraw->ammo_set( cash_card_withdraw->ammo_default(), 0 );
            card_transferred = true;
            break;
        }
        if( !card_transferred ) {
            finish( act, who );
            return;
        }
    }
}

void atm_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    if( option_selected == purchase_card ) {
        item card( itype_cash_card, calendar::now( who.world() ) );
        card.ammo_set( card.ammo_default(), 0 );
        who.i_add( card );
        who.identity().cash -= 1000;
    } else if( option_selected == deposit_money ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You deposit %s into your account." ),
                                  format_money( cash_amount ) );
        who.use_charges( itype_cash_card, cash_amount );
        who.identity().cash += cash_amount;
    } else if( option_selected == withdraw_money ) {
        std::vector<item_location> cash_cards_on_hand = ccb::domains::character::cache_get_items_with( who,
                "is_cash_card",
                &item::is_cash_card );
        if( cash_cards_on_hand.empty() ) {
            //Just in case we run into an edge case
            ccb::sim::messages::push( who.world(),  m_info,
                                      _( "You do not have a cash card to withdraw money!" ) );
            act.set_to_null();
            return;
        }

        int inserted = 0;
        int remaining = cash_amount;

        std::sort( cash_cards_on_hand.begin(), cash_cards_on_hand.end(), []( item_location one,
        item_location  two ) {
            int balance_one = one->ammo_remaining();
            int balance_two = two->ammo_remaining();
            return balance_one > balance_two;
        } );

        for( item_location &cc : cash_cards_on_hand ) {
            if( inserted == cash_amount ) {
                break;
            }
            int max_cap = ccb::domains::items::ammo_capacity( *cc, ammo_money, false,
                          who.world() ) - cc->ammo_remaining();
            int to_insert = std::min( max_cap, remaining );
            // insert whatever there's room for + the old balance.
            cc->ammo_set( cc->ammo_default(), to_insert + cc->ammo_remaining() );
            inserted += to_insert;
            remaining -= to_insert;
        }

        if( remaining ) {
            ccb::sim::messages::push( who.world(),  m_info, _( "All cash cards at maximum capacity." ) );
        }
        who.identity().cash -= cash_amount - remaining;

    } else if( option_selected == exchange_cash ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You have exchanged all of your cash." ) );
        return;
    } else if( option_selected == transfer_all_money ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "You have consolidated all of your cash cards." ) );
        return;
    }

    if( who.identity().cash < 0 ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "Your debt is now %s." ),
                                  format_money( who.identity().cash ) );
    } else {
        ccb::sim::messages::push( who.world(),  m_info, _( "Your account now holds %s." ),
                                  format_money( who.identity().cash ) );
    }

}


void atm_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "option_selected", static_cast<int>( option_selected ) );
    jsout.member( "cash_amount", cash_amount );

    jsout.end_object();
}

std::unique_ptr<activity_actor> atm_activity_actor::deserialize( JsonValue &jsin )
{
    atm_activity_actor actor;

    JsonObject data = jsin.get_object();

    int option_as_int = 0;
    data.read( "option_selected", option_as_int );
    data.read( "cash_amount", actor.cash_amount );

    actor.option_selected = static_cast<atm_options>( option_as_int );

    return actor.clone();
}
