#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "sim/world/choice_session.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"

namespace
{
map &target_map( const dialogue &d, bool is_npc )
{
    talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    return rt->current_map();
}
} // namespace

static const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t f_spawn_item( const JsonObject &jo, std::string_view member,
                                std::string_view )
{
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    str_or_var container_name;
    optional( jo, false, "container", container_name );

    bool use_item_group = jo.get_bool( "use_item_group", false );
    bool suppress_message = jo.get_bool( "suppress_message", false );
    dbl_or_var count;
    optional( jo, false, "count", count, 1 );
    bool add_talker = true;
    if( member == "u_spawn_item" ) {
        add_talker = true;
    } else if( member == "map_spawn_item" ) {
        add_talker = false;
    }
    std::optional < var_info > loc_var;
    optional( jo, false, "loc", loc_var );
    bool force_equip = jo.get_bool( "force_equip", false );

    std::vector < str_or_var > flags;
    for( JsonValue jv : jo.get_array( "flags" ) ) {
        flags.emplace_back( get_str_or_var( jv, "flags" ) );
    }
    talk_effect_fun_t ret( [item_name, count, container_name, use_item_group, suppress_message,
    add_talker, loc_var, force_equip, flags]( dialogue & d ) {
        tripoint_abs_ms target_location;
        if( loc_var ) {
            target_location = read_var_value( *loc_var, d ).tripoint();
        } else {
            target_location = d.actor( false )->pos_abs();
        }
        std::vector < std::string > flags_str;
        flags_str.reserve( flags.size() );
        for( const str_or_var &flat_sov : flags ) {
            flags_str.emplace_back( flat_sov.evaluate( d ) );
        }
        if( use_item_group ) {
            const item_group_id group_id = item_group_id( item_name.evaluate( d ) );
            receive_item_group( group_id, d, suppress_message, flags_str, add_talker, target_location,
                                force_equip );
        } else {
            const itype_id item_id = itype_id( item_name.evaluate( d ) );
            const itype_id container_id = itype_id( container_name.evaluate( d ) );
            receive_item( item_id, count.evaluate( d ), container_id, d, suppress_message,
                          flags_str, add_talker, target_location, force_equip );
        }
    } );
    ret.get_likely_rewards().emplace_back( count, item_name );
    return ret;
}

talk_effect_fun_t::func f_quote_npc_trade_item( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var count;
    optional( jo, false, "count", count, 1 );
    const std::string prefix = jo.get_string( "prefix", "quote" );

    return [item_name, count, prefix]( dialogue & d ) {
        const auto set_quote = [&d, &prefix]( const std::string & item_id,
                                              const std::string & display_name,
        int item_count, int cost ) {
            d.set_value( prefix + "_item_id", item_id );
            d.set_value( prefix + "_item_name", display_name );
            d.set_value( prefix + "_count", item_count );
            d.set_value( prefix + "_cost", cost );
        };

        const std::string current_item_name = item_name.evaluate( d );
        const itype_id item_id( current_item_name );
        const int current_count = count.evaluate( d );
        const int stored_count = current_count > 0 ? current_count : 0;
        Character *buyer = d.actor( false )->get_character();
        Character *seller = d.actor( true )->get_character();
        if( npc *seller_npc = d.actor( true )->get_npc() ) {
            seller = &seller_npc->get_trade_delegate();
        }

        if( buyer == nullptr || seller == nullptr || current_count <= 0 || !item_id.is_valid() ) {
            set_quote( current_item_name, current_item_name, stored_count, -1 );
            return;
        }

        item quote_item( item_id, calendar::now( d.world() ) );
        if( quote_item.count_by_charges() ) {
            quote_item.charges = current_count;
        }
        const int quoted_cost = npc_trading::trading_price_for_order( *buyer, *seller, quote_item,
            current_count );
        set_quote( item_id.str(), item::nname( item_id, current_count ), current_count,
                   quoted_cost > 0 ? quoted_cost : -1 );
    };
}

talk_effect_fun_t::func f_u_buy_item( const JsonObject &jo, std::string_view member,
                                      std::string_view src )
{
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    dbl_or_var cost = get_dbl_or_var( jo, "cost", false, 0 );
    dbl_or_var count;
    optional( jo, false, "count", count, 1 );
    bool use_item_group = jo.get_bool( "use_item_group", false );
    bool suppress_message = jo.get_bool( "suppress_message", false );
    str_or_var container_name;
    optional( jo, false, "container", container_name );

    std::vector < str_or_var > flags;
    for( JsonValue jv : jo.get_array( "flags" ) ) {
        flags.emplace_back( get_str_or_var( jv, "flags" ) );
    }
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    return [item_name, cost, count, container_name, true_eocs, false_eocs,
    use_item_group, suppress_message, flags]( dialogue & d ) {
        if( !d.actor( true )->buy_from( cost.evaluate( d ) ) ) {
            const map &here = target_map( d, false );
            ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : d.world();
            if( rt != nullptr && rt->primary_avatar() != nullptr &&
                mission_dialogue::resolve_dialogue_character( d, false ) == &rt->u() ) {
                notify_or_popup_dialogue( d.world(), "npctalk::buy_item", _( "You can't afford it!" ) );
            }
            run_eoc_vector( false_eocs, d );
            return;
        }
        std::vector < std::string > flags_str;
        flags_str.reserve( flags.size() );
        for( const str_or_var &flat_sov : flags ) {
            flags_str.emplace_back( flat_sov.evaluate( d ) );
        }
        if( use_item_group ) {
            const item_group_id group_id = item_group_id( item_name.evaluate( d ) );
            receive_item_group( group_id, d, suppress_message, flags_str );
        } else {
            const itype_id item_id = itype_id( item_name.evaluate( d ) );
            const itype_id container_id = itype_id( container_name.evaluate( d ) );
            receive_item( item_id, count.evaluate( d ), container_id, d, suppress_message,
                          flags_str );
        }
        run_eoc_vector( true_eocs, d );
    };
}

talk_effect_fun_t::func f_u_sell_item( const JsonObject &jo, std::string_view member,
                                       std::string_view src )
{
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    dbl_or_var cost = get_dbl_or_var( jo, "cost", false, 0 );
    dbl_or_var count;
    optional( jo, false, "count", count, 1 );
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    return [give = ::dialogue_action::transfer_items( std::move( item_name ), std::move( count ),
    std::move( cost ) ), true_eocs, false_eocs]( dialogue & d ) {
        run_eoc_vector( give( d ) ? true_eocs : false_eocs, d );
    };
}

talk_effect_fun_t::func f_consume_item( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var charges = get_dbl_or_var( jo, "charges", false, 0 );
    dbl_or_var count;
    optional( jo, false, "count", count, !jo.has_int( "charges" ) );
    const bool do_popup = jo.get_bool( "popup", false );
    return [do_popup, is_npc, item_name, count, charges]( dialogue & d ) {
        // this is stupid, but I couldn't get the assignment to work
        int current_count = count.evaluate( d );
        int current_charges = charges.evaluate( d );
        itype_id current_item_name = itype_id( item_name.evaluate( d ) );
        const auto consume_item = [&]( talker & p, const itype_id & item_name, int current_count,
        int current_charges ) {
            if( current_charges == 0 && item::count_by_charges( item_name ) ) {
                current_charges = current_count;
                current_count = 0;
            }

            if( current_count == 0 && current_charges > 0 &&
                p.has_charges( item_name, current_charges, true ) ) {
                p.use_charges( item_name, current_charges, true );
            } else if( p.has_amount( item_name, current_count ) ) {
                if( current_charges > 0 && p.has_charges( item_name, current_charges, true ) ) {
                    p.use_charges( item_name, current_charges, true );
                }
                p.use_amount( item_name, current_count );
            } else {
                item old_item( item_name );
                //~ %1%s is the "You" or the NPC name, %2$s are a translated item name
                notify_or_popup_dialogue( d.world(), "npctalk::consume_item",
                                          string_format( _( "%1$s doesn't have a %2$s!" ), p.disp_name(), old_item.tname() ) );
            }
        };
        if( is_npc ) {
            consume_item( *d.actor( true ), current_item_name, current_count, current_charges );
        } else {
            if( do_popup ) {
                if( current_count == 1 ) {
                    notify_or_popup_dialogue( d.world(), "npctalk::consume_item",
                                              string_format( _( "You give %1$s a %2$s." ), d.actor( true )->disp_name(),
                                                      item::nname( current_item_name ) ) );
                } else {
                    notify_or_popup_dialogue( d.world(), "npctalk::consume_item",
                                              string_format( _( "You give %1$s %2$d %3$s." ), d.actor( true )->disp_name(),
                                                      current_count, item::nname( current_item_name ), current_count ) );
                }
            }
            consume_item( *d.actor( false ), current_item_name, current_count, current_charges );
        }
    };
}

talk_effect_fun_t::func f_consume_item_sum( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    // Only after i implemented it, i realised it is a bad way to make it
    // What it should be is an expansion of f_run_inv_eocs
    // that allow to pick multiple ids and limit it to some amount of it

    std::vector < std::pair < str_or_var, dbl_or_var>> item_and_amount;

    for( const JsonObject jsobj : jo.get_array( member ) ) {
        const str_or_var item = get_str_or_var( jsobj.get_member( "item" ), "item", true );
        const dbl_or_var amount = get_dbl_or_var( jsobj, "amount", true, 1 );
        item_and_amount.emplace_back( item, amount );
    }

    return [item_and_amount, is_npc]( dialogue & d ) {
        add_msg_debug( debugmode::DF_TALKER, "using _consume_item_sum:" );

        itype_id item_to_remove;
        double percent = 0.0f;
        double amount_desired = 0.0f;
        Character *you = d.actor( is_npc )->get_character();
        map &here = target_map( d, is_npc );
        auto legal_to_consume = [&]( const item & it ) {
            return it.is_owned_by( *you );
        };
        std::unordered_set < item_location > all_items = here.all_items( legal_to_consume,
            *you, Access_Inventory | Access_Map_Around | Access_Vehicle );

        for( const auto &pair : item_and_amount ) {
            item_to_remove = itype_id( pair.first.evaluate( d ) );
            amount_desired = pair.second.evaluate( d );
            auto iter = all_items.begin();
            while( iter != all_items.end() && percent < 1.0 ) {
                item_location it = *iter;
                if( it && it->typeId() == item_to_remove ) {
                    const int available = it->count_by_charges() ? it->charges : 1;
                    const int amount_to_remove = std::min( available,
                                                           static_cast < int >( std::ceil( ( 1.0 - percent ) * amount_desired ) ) );
                    percent += amount_to_remove / amount_desired;

                    if( amount_to_remove >= available ) {
                        ccb::domains::items::spill_contents( *( it ), &here, it.pos_bub( here ) );
                        it.remove_item();
                        iter = all_items.erase( iter );
                    } else {
                        ccb::domains::items::mod_charges( *(it),  -amount_to_remove );
                        ++iter;
                    }
                } else {
                    ++iter;
                }
            }
        }
    };
}

talk_effect_fun_t::func f_remove_item_with( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var item_name = get_str_or_var( jo.get_member( member ), member, true );
    return ::dialogue_action::remove_items( is_npc, std::move( item_name ) );
}

talk_effect_fun_t::func f_u_spend_cash( const JsonObject &jo, std::string_view member,
                                        std::string_view src )
{
    dbl_or_var amount = get_dbl_or_var( jo, member );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [amount, true_eocs, false_eocs]( dialogue & d ) {
        if( d.actor( true )->buy_from( amount.evaluate( d ) ) ) {
            run_eoc_vector( true_eocs, d );
        } else {
            run_eoc_vector( false_eocs, d );
        }
    };
}

talk_effect_fun_t::func f_bulk_trade_accept( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    dbl_or_var dov_quantity;
    optional( jo, false, member, dov_quantity, -1 );

    bool is_trade = member == "u_bulk_trade_accept" || member == "npc_bulk_trade_accept";

    return [is_trade, is_npc, dov_quantity]( dialogue & d ) {
        talker *seller = d.actor( is_npc );
        talker *buyer = d.actor( !is_npc );
        itype_id traded_itype_id = d.cur_item;
        int number_to_transfer = dov_quantity.evaluate( d );

        // Use a set! No duplicates! Duplicate pointers will be bad(crash) when we try to remove the item later.
        std::set < item * > items_to_transfer;

        seller->get_character()->visit_items( [&]( item * visited, item * parent ) {
            if( visited->typeId() == traded_itype_id ) {
                if( parent && ( ccb::domains::items::all_pockets_sealed( *(parent) ) || visited->made_of( phase_id::LIQUID ) ||
                                parent->has_flag( json_flag_NO_UNLOAD ) ) ) {
                    items_to_transfer.emplace( parent );
                } else {
                    items_to_transfer.emplace( visited );
                }
            }
            return VisitResponse::NEXT;
        } );

        Character *seller_ch = seller->get_character();
        ccb::sim::WorldRuntime *const seller_rt =
            ( seller_ch != nullptr && seller_ch->world() != nullptr ) ? seller_ch->world() : d.world();
        if( seller_ch != nullptr && seller_rt != nullptr &&
            seller_rt->primary_avatar() != nullptr && seller_ch == &seller_rt->player() ) {
            std::string warning = _( "Really continue?  You will hand over the following items:" );
            int num_warnings = 0;
            for( item *checked_item : items_to_transfer ) {
                warning += "\n" + checked_item->tname();
                num_warnings++;
                if( !is_trade && num_warnings >= number_to_transfer ) {
                    break; // bulk donate has a variable number to transfer but bulk trade always takes everything
                }
            }
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        seller_rt,
                        ccb::protocol::ChoiceSpec::confirm( "npctalk::bulk_trade_confirm", warning ) );
            if( !ans || ans->cancelled || !ans->confirmed ) {
                return;
            }
        }

        if( is_trade ) {

            const int npc_debt = d.actor( true )->debt();
            int price = total_price( *seller, traded_itype_id ) * ( is_npc ? -1 : 1 ) + npc_debt;
            if( d.actor( true )->get_faction() && d.actor( true )->get_faction()->currency.is_empty() ) {
                debugmsg( "%s has no faction currency to pay with in bulk_trade_accept!",
                          d.actor( true )->disp_name() );
                return; // Fatal, no reasonable way to recover.
            }

            // This can be very confusing, so for the benefit of future contributors I have elected to make the variable names
            // terribly verbose.
            const itype_id &currency_type = d.actor( true )->get_faction()->currency;
            item one_currency_unit( currency_type );
            const int int_value_of_one_currency_unit = d.actor( true )->value( one_currency_unit );
            if( int_value_of_one_currency_unit <= 0 ) {
                debugmsg( "%s pays in bulk_trade_accept with faction currency worth %d!",
                          d.actor( true )->disp_name(), int_value_of_one_currency_unit );
                return; // Fatal, no reasonable way to recover.
            }

            int num_transferred_currency_units = price / int_value_of_one_currency_unit;
            if( is_npc ) {
                num_transferred_currency_units = std::min( num_transferred_currency_units,
                    buyer->charges_of( currency_type ) );
                buyer->use_charges( currency_type, num_transferred_currency_units );
            } else {

                if( num_transferred_currency_units == 1 ) {
                    //~ %1%s is the NPC name, %2$s is an item
                    notify_or_popup_dialogue( d.world(), "npctalk::bulk_trade",
                                              string_format( _( "%1$s gives you a %2$s." ), buyer->disp_name(),
                                                      one_currency_unit.tname() ) );
                } else if( num_transferred_currency_units > 1 ) {
                    //~ %1%s is the NPC name, %2$d is a number of items, %3$s are items
                    notify_or_popup_dialogue( d.world(), "npctalk::bulk_trade",
                                              string_format( _( "%1$s gives you %2$d %3$s." ), buyer->disp_name(),
                                                      num_transferred_currency_units, one_currency_unit.tname() ) );
                }

            }

            // Currency is actually transferred
            for( int i = 0; i < num_transferred_currency_units; i++ ) {
                seller->i_add( one_currency_unit );
                price -= int_value_of_one_currency_unit;
            }

            // Tally up debts
            d.actor( true )->add_debt( -npc_debt );
            d.actor( true )->add_debt( price );

            // Now let's actually transfer the items!
            for( item *transferred : items_to_transfer ) {
                item transfer_copy( *transferred );
                transfer_copy.set_owner( *buyer->get_character() );
                buyer->i_add_or_drop( transfer_copy );

                auto remove_items_filter = [&]( const item & it ) {
                    return &it == const_cast < const item * >( transferred );
                };

                seller->remove_items_with( remove_items_filter );
            }


        } else { // u_bulk_donate

            int number_transferred = 0;
            for( item *transferred : items_to_transfer ) {
                item transfer_copy( *transferred );
                transfer_copy.set_owner( *buyer->get_character() );
                buyer->i_add_or_drop( transfer_copy );

                // Count now, while the item still exists
                if( transferred->typeId() != traded_itype_id ) {
                    // Container traded over
                    if( item( traded_itype_id ).count_by_charges() ) {
                        number_transferred += transferred->charges_of( traded_itype_id );
                    } else {
                        number_transferred += transferred->amount_of( traded_itype_id );
                    }
                } else {
                    // Loose items traded over
                    if( transferred->count_by_charges() ) {
                        number_transferred += transferred->charges;
                    } else {
                        number_transferred++;
                    }
                }

                auto remove_items_filter = [&]( const item & it ) {
                    return &it == const_cast < const item * >( transferred );
                };

                seller->remove_items_with( remove_items_filter );

                if( number_transferred >= number_to_transfer ) {
                    return;
                }
            }

        }
    };
}

talk_effect_fun_t::func f_npc_gets_item( bool to_use )
{
    return [to_use]( dialogue & d ) {
        d.offer_item_to_interlocutor( to_use );
    };
}

talk_effect_fun_t::func f_add_mission( const JsonObject &jo, std::string_view member,
                                       std::string_view )
{
    str_or_var mission_id = get_str_or_var( jo.get_member( member ), member, true );
    return ::dialogue_action::offer_mission( std::move( mission_id ) );
}

talk_effect_fun_t::func f_u_buy_monster( const JsonObject &jo, std::string_view member,
        std::string_view src )
{
    str_or_var monster_type_id = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var cost = get_dbl_or_var( jo, "cost", false, 0 );
    dbl_or_var count = get_dbl_or_var( jo, "count", false, 1 );
    const bool pacified = jo.get_bool( "pacified", false );
    translation_or_var name;
    optional( jo, false, "name", name );

    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [buy = ::dialogue_action::purchase_pet( std::move( monster_type_id ), std::move( cost ),
    std::move( count ), pacified, std::move( name ) ), true_eocs, false_eocs]( dialogue & d ) {
        run_eoc_vector( buy( d ) ? true_eocs : false_eocs, d );
    };
}

talk_effect_fun_t::func f_set_item_category_spawn_rates( const JsonObject &jo,
        std::string_view member, std::string_view )
{
    if( jo.has_array( member ) ) {
        std::set < std::pair < item_category_id, float>> rates;
        for( const JsonObject joi : jo.get_array( member ) ) {
            item_category_id cat( joi.get_string( "id" ) );
            float spawn_rate = joi.get_float( "spawn_rate" );
            rates.insert( std::make_pair( cat, spawn_rate ) );
        }
        return [rates]( dialogue const &/* d */ ) {
            for( const std::pair < item_category_id, float > &rate : rates ) {
                rate.first.obj().set_spawn_rate( rate.second );
            }
        };
    } else {
        JsonObject joi = jo.get_member( member );
        item_category_id cat( joi.get_string( "id" ) );
        float spawn_rate = joi.get_float( "spawn_rate" );
        return [cat, spawn_rate]( dialogue const &/* d */ ) {
            cat.obj().set_spawn_rate( spawn_rate );
        };
    }
}

talk_effect_fun_t::func f_transform_item( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var target_id = get_str_or_var( jo.get_member( member ), member, true );
    bool activate = jo.get_bool( "active", false );

    return [target_id, activate]( dialogue & d ) {
        item_location *it = d.actor( true )->get_item();

        if( it && it->get_item() ) {
            const std::string target_str = target_id.evaluate( d );
            ( *it )->convert( itype_id( target_str ), it->carrier() );
            ( *it )->active = activate || ccb::domains::items::has_temperature( *(( *it )) );
        } else {
            debugmsg( "beta talker must be Item." );
        }
    };
}

talk_effect_fun_t::func f_give_equipment( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    JsonObject jobj = jo.get_object( member );
    int allowance = 0;
    std::vector < trial_mod > debt_modifiers;
    if( jobj.has_int( "allowance" ) ) {
        allowance = jobj.get_int( "allowance" );
    } else if( jobj.has_array( "allowance" ) ) {
        for( JsonArray jmod : jobj.get_array( "allowance" ) ) {
            trial_mod this_modifier;
            this_modifier.first = jmod.next_string();
            this_modifier.second = jmod.next_int();
            debt_modifiers.push_back( this_modifier );
        }
    }
    return [debt_modifiers, allowance]( dialogue const & d ) {
        int debt = allowance;
        for( const trial_mod &this_mod : debt_modifiers ) {
            if( this_mod.first == "TOTAL" ) {
                debt *= this_mod.second;
            } else {
                debt += parse_mod( d, this_mod.first, this_mod.second );
            }
        }
        if( npc *p = d.actor( true )->get_npc() ) {
            if( Character *u = mission_dialogue::resolve_dialogue_character( d, false ) ) {
                talk_function::give_equipment_allowance( *p, *u, debt );
            }
        }
    };
}

talk_effect_fun_t::func f_pickup_items( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    var_info target_var = read_var_info( jo.get_object( member ) );
    int extra_moves_per_item = 0;
    units::volume max_volume = -1_ml;
    units::mass max_mass = -1_gram;
    if( jo.has_int( "extra_moves_per_item" ) ) {
        extra_moves_per_item = jo.get_int( "extra_moves_per_item" );
    }
    if( jo.has_float( "max_volume" ) ) {
        max_volume =  units::from_milliliter( jo.get_float( "max_volume" ) );
    }
    if( jo.has_float( "max_mass" ) ) {
        max_mass = units::from_gram( jo.has_float( "max_mass" ) );
    }
    return [is_npc, target_var, extra_moves_per_item, max_volume, max_mass]( dialogue const & d ) {
        map &here = target_map( d, is_npc );
        tripoint_abs_ms target_pos_abs = read_var_value( target_var, d ).tripoint();
        tripoint_bub_ms target_pos = here.get_bub( target_pos_abs );
        Character *c = d.actor( is_npc )->get_character();
        Pickup::pick_info info = Pickup::pick_info( extra_moves_per_item, max_volume, max_mass );
        if( c ) {
            std::vector<item_location> candidates;
            std::vector<ccb::protocol::ChoiceOption> options;
            for( item &it : here.i_at( target_pos ) ) {
                if( ( info.max_volume >= 0_ml && it.volume() > info.max_volume ) ||
                    ( info.max_mass >= 0_gram && it.weight() > info.max_mass ) ) {
                    continue;
                }
                options.push_back( { std::to_string( candidates.size() ), it.tname(), true } );
                candidates.emplace_back( map_cursor( here, target_pos ), &it );
            }
            if( !candidates.empty() ) {
                const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                            here.world() != nullptr ? here.world() : d.world(),
                            ccb::protocol::ChoiceSpec::select_many(
                                "dialogue::pickup_items", _( "Pick up items:" ), std::move( options ) ) );
                if( ans && !ans->cancelled ) {
                    drop_locations picked;
                    for( const int idx : ans->selected_indices ) {
                        if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                            picked.emplace_back( candidates[idx], candidates[idx]->count() );
                        }
                    }
                    if( !picked.empty() ) {
                        ( *c ).pick_up( picked );
                    }
                }
            }
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
