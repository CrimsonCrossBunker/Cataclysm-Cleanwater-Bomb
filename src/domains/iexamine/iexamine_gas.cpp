#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

static const furn_str_id furn_f_diesel_tank( "f_diesel_tank" );
static const furn_str_id furn_f_gas_tank( "f_gas_tank" );
static const itype_id itype_cash_card( "cash_card" );
static const ter_str_id ter_t_diesel_pump( "t_diesel_pump" );
static const ter_str_id ter_t_diesel_pump_a( "t_diesel_pump_a" );
static const ter_str_id ter_t_gas_pump( "t_gas_pump" );
static const ter_str_id ter_t_gas_pump_a( "t_gas_pump_a" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

static int getNearPumpCount( const tripoint_bub_ms &p, fuel_station_fuel_type &fuel_type )
{
    int result = 0;
    map &here = get_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( p, 12 ) ) {
        const ter_id &t = here.ter( tmp );
        if( t == ter_t_gas_pump || t == ter_t_gas_pump_a ) {
            result++;
            fuel_type = FUEL_TYPE_GASOLINE;
        } else if( t == ter_t_diesel_pump || t == ter_t_diesel_pump_a ) {
            result++;
            fuel_type = FUEL_TYPE_DIESEL;
        }
    }
    return result;
}

std::optional<tripoint_bub_ms> iexamine::getNearFilledGasTank( const tripoint_bub_ms &center,
        int &fuel_units,
        fuel_station_fuel_type &fuel_type )
{
    std::optional<tripoint_bub_ms> tank_loc;
    int distance = INT_MAX;
    fuel_units = 0;

    map &here = get_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( center, SEEX * 2 ) ) {

        const furn_id &check_for_fuel_tank = here.furn( tmp );

        if( ( fuel_type == FUEL_TYPE_GASOLINE && check_for_fuel_tank != furn_f_gas_tank ) ||
            ( fuel_type == FUEL_TYPE_DIESEL && check_for_fuel_tank != furn_f_diesel_tank ) ) {
            continue;
        }

        const int new_distance = rl_dist( center, tmp );

        if( new_distance >= distance ) {
            continue;
        }
        if( !tank_loc ) {
            // Return a potentially empty tank, but only if we don't find a closer full one.
            tank_loc.emplace( tmp );
        }
        for( item &k : here.i_at( tmp ) ) {
            if( k.made_of( phase_id::LIQUID ) ) {
                distance = new_distance;
                tank_loc.emplace( tmp );
                fuel_units = k.charges;
                break;
            }
        }
    }
    return tank_loc;
}

static int getGasDiscountCardQuality( const item &it )
{
    for( const flag_id &tag : it.type->get_flags() ) {
        if( string_starts_with( tag->id.str(), "DISCOUNT_VALUE_" ) ) {
            ret_val<int> discount_value =
                try_parse_integer<int>( tag->id.str().substr( 15 ), false );
            if( discount_value.success() ) {
                return discount_value.value();
            } else {
                debugmsg( "Error parsing ammo DISCOUNT_VALUE_ suffix: %s", discount_value.str() );
            }
        }
    }
    return 0;
}

static int findBestGasDiscount( Character &you )
{
    int discount = 0;

    you.cache_visit_items_with( flag_GAS_DISCOUNT, [&discount]( const item_location & it ) {
        discount = std::max( discount, getGasDiscountCardQuality( *it ) );
    } );

    return discount;
}

static std::string str_to_illiterate_str( std::string s )
{
    if( !get_player_character().has_trait( trait_ILLITERATE ) ) {
        return s;
    } else {
        for( char &i : s ) {
            i = i + rng( 0, 5 ) - rng( 0, 5 );
            if( i < ' ' ) {
                // some control character, most likely not handled correctly be the print functions
                i = ' ';
            } else if( i == '%' ) {
                // avoid characters that trigger formatting in the various print functions
                i++;
            }
        }
        return s;
    }
}

static std::string getGasDiscountName( int discount )
{
    if( discount == 3 ) {
        return str_to_illiterate_str( _( "Platinum member" ) );
    } else if( discount == 2 ) {
        return str_to_illiterate_str( _( "Gold member" ) );
    } else if( discount == 1 ) {
        return str_to_illiterate_str( _( "Silver member" ) );
    } else {
        return str_to_illiterate_str( _( "Beloved customer" ) );
    }
}

static int getGasPricePerLiter( int discount )
{
    // Those prices are in cents
    static constexpr std::array<int, 4> prices = { 1400, 1320, 1200, 1000 };
    if( discount < 0 || discount > 3 ) {
        return prices[0];
    } else {
        return prices[discount];
    }
}

std::optional<tripoint_bub_ms> iexamine::getGasPumpByNumber( const tripoint_bub_ms &p, int number )
{
    int k = 0;
    map &here = get_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( p, 12 ) ) {
        const ter_id &t = here.ter( tmp );
        if( ( t == ter_t_gas_pump || t == ter_t_gas_pump_a
              || t == ter_t_diesel_pump || t == ter_t_diesel_pump_a ) && number == k++ ) {
            return tmp;
        }
    }
    return std::nullopt;
}

bool iexamine::toPumpFuel( const tripoint_bub_ms &src, const tripoint_bub_ms &dst, int units )
{
    map &here = get_map();
    map_stack items = here.i_at( src );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            if( item_it->charges < units ) {
                return false;
            }

            item_it->charges -= units;

            item liq_d( item_it->type, calendar::turn, units );

            here.add_item_or_charges( dst, liq_d );

            if( item_it->charges < 1 ) {
                items.erase( item_it );
            }

            return true;
        }
    }

    return false;
}

static int fromPumpFuel( const tripoint_bub_ms &dst, const tripoint_bub_ms &src )
{
    map &here = get_map();
    map_stack items = here.i_at( src );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            // how much do we have in the pump?
            const int amount = item_it->charges;
            item liq_d( item_it->type, calendar::turn, amount );

            // add the charges to the destination
            const ter_id &backup_ter = here.ter( dst );
            const furn_id &backup_furn = here.furn( dst );
            here.ter_set( dst, ter_str_id::NULL_ID() );
            here.furn_set( dst, furn_str_id::NULL_ID() );
            here.add_item_or_charges( dst, liq_d );
            here.ter_set( dst, backup_ter );
            here.furn_set( dst, backup_furn );

            // remove the liquid from the pump
            items.erase( item_it );
            return amount;
        }
    }
    return -1;
}

static void turnOnSelectedPump( const tripoint_bub_ms &p, int number,
                                fuel_station_fuel_type &fuel_type )
{
    int k = 0;
    map &here = get_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( p, 12 ) ) {
        const ter_id &t = here.ter( tmp );
        if( fuel_type == FUEL_TYPE_GASOLINE ) {
            if( t == ter_t_gas_pump || t == ter_t_gas_pump_a ) {
                if( number == k++ ) {
                    here.ter_set( tmp, ter_t_gas_pump_a );
                } else {
                    here.ter_set( tmp, ter_t_gas_pump );
                }
            }
        } else if( fuel_type == FUEL_TYPE_DIESEL ) {
            if( t == ter_t_diesel_pump || t == ter_t_diesel_pump_a ) {
                if( number == k++ ) {
                    here.ter_set( tmp, ter_t_diesel_pump_a );
                } else {
                    here.ter_set( tmp, ter_t_diesel_pump );
                }
            }
        }
    }
}

void iexamine::pay_gas( Character &you, const tripoint_bub_ms &examp )
{
    int choice = -1;
    const int buy_gas = 1;
    const int choose_pump = 2;
    const int hack = 3;
    const int refund = 4;

    if( you.has_trait( trait_ILLITERATE ) ) {
        const std::string msg = _( "You can't make sense of the text on the screen." );
        if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_illiterate", msg ) ) {
            popup( msg );
        } else {
            add_msg( m_info, msg );
        }
    }

    fuel_station_fuel_type fuelType = FUEL_TYPE_NONE;
    std::string fuelTypeStr;
    int pumpCount = getNearPumpCount( examp, fuelType );
    fuelTypeStr = fuelType == FUEL_TYPE_GASOLINE ? _( "gasoline" ) : fuelType == FUEL_TYPE_DIESEL ?
                  _( "diesel" ) : "";
    if( pumpCount == 0 ) {
        const std::string msg = str_to_illiterate_str(
                                    string_format( _( "Failure!  No %s pumps found!" ), fuelTypeStr ) );
        if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_no_pumps", msg ) ) {
            popup( "%s", msg );
        } else {
            add_msg( m_info, "%s", msg );
        }
        return;
    }

    int tankUnits;
    const std::optional<tripoint_bub_ms> pTank_ = getNearFilledGasTank( examp, tankUnits, fuelType );
    if( !pTank_ ) {
        const std::string msg = str_to_illiterate_str(
                                    string_format( _( "Failure!  No %s tank found!" ), fuelTypeStr ) );
        if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_no_tank", msg ) ) {
            popup( "%s", msg );
        } else {
            add_msg( m_info, "%s", msg );
        }
        return;
    }
    const tripoint_bub_ms pTank = *pTank_;

    if( tankUnits == 0 ) {
        const std::string msg = str_to_illiterate_str(
                                    string_format( _( "This station is out of %s.  We apologize for the inconvenience." ),
                                        fuelTypeStr ) );
        if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_empty", msg ) ) {
            popup( "%s", msg );
        } else {
            add_msg( m_info, "%s", msg );
        }
        return;
    }

    if( uistate.ags_pay_gas_selected_pump + 1 > pumpCount ) {
        uistate.ags_pay_gas_selected_pump = 0;
    }

    int discount = findBestGasDiscount( you );
    std::string discountName = getGasDiscountName( discount );

    int pricePerUnit = getGasPricePerLiter( discount );

    struct gas_menu_entry {
        int retval = 0;
        bool enabled = true;
        int hotkey = -1;
        std::string id;
        std::string label;
    };
    const std::string menu_title = str_to_illiterate_str( _( "Welcome to AutoGas!" ) );
    std::vector<gas_menu_entry> menu_entries;
    menu_entries.push_back( {
        0, false, -1, "info_header", str_to_illiterate_str( _( "What would you like to do?" ) )
    } );
    menu_entries.push_back( {
        buy_gas, true, 'b', "buy_gas",
        str_to_illiterate_str( string_format( _( "Buy %s." ), fuelTypeStr ) )
    } );
    menu_entries.push_back( {
        refund, true, 'r', "refund", str_to_illiterate_str( _( "Refund cash." ) )
    } );
    std::string gaspumpselected = str_to_illiterate_str( string_format( _( "Current %s pump: " ),
        fuelTypeStr ) + std::to_string( uistate.ags_pay_gas_selected_pump + 1 ) );
    menu_entries.push_back( { 0, false, -1, "info_pump", gaspumpselected } );
    menu_entries.push_back( {
        choose_pump, true, 'p', "choose_pump",
        str_to_illiterate_str( string_format( _( "Choose a %s pump." ), fuelTypeStr ) )
    } );
    menu_entries.push_back( {
        0, false, -1, "info_discount",
        str_to_illiterate_str( _( "Your discount: " ) ) + discountName
    } );
    menu_entries.push_back( {
        0, false, -1, "info_price",
        string_format( str_to_illiterate_str( _( "Your price per %s unit: " ) ), fuelTypeStr ) +
        format_money( pricePerUnit )
    } );
    if( can_hack( you ) ) {
        menu_entries.push_back( { hack, true, 'h', "hack", _( "Hack console." ) } );
    }

    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( menu_entries.size() );
        for( const gas_menu_entry &entry : menu_entries ) {
            options.push_back( { entry.retval, entry.id, entry.label, entry.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::pay_gas", menu_title, options, true ) ) {
            for( const gas_menu_entry &entry : menu_entries ) {
                if( entry.enabled && entry.retval == *chosen ) {
                    choice = *chosen;
                    break;
                }
            }
        }
    } else {
        uilist amenu;
        amenu.selected = 1;
        amenu.text = menu_title;
        for( const gas_menu_entry &entry : menu_entries ) {
            amenu.addentry( entry.retval, entry.enabled, entry.hotkey, "%s", entry.label );
        }
        amenu.query();
        choice = amenu.ret;
    }

    if( choose_pump == choice ) {
        const std::string pump_title = str_to_illiterate_str(
                                           string_format( _( "Please choose %s pump:" ), fuelTypeStr ) );
        std::vector<std::string> pump_labels;
        pump_labels.reserve( pumpCount );
        for( int i = 0; i < pumpCount; i++ ) {
            pump_labels.push_back( str_to_illiterate_str( _( "Pump " ) ) + std::to_string( i + 1 ) );
        }
        choice = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( pumpCount );
            for( int i = 0; i < pumpCount; i++ ) {
                options.push_back( {
                    i, string_format( "pump_%d", i + 1 ), pump_labels[i], true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "iexamine::pay_gas_pump", pump_title, options, true ) ) {
                if( *chosen >= 0 && *chosen < pumpCount ) {
                    choice = *chosen;
                }
            }
        } else {
            uilist amenu;
            amenu.selected = uistate.ags_pay_gas_selected_pump;
            amenu.text = pump_title;

            std::vector<tripoint_bub_ms> pumps;
            for( int i = 0; i < pumpCount; i++ ) {
                amenu.addentry( i, true, -1, "%s", pump_labels[i] );
                pumps.emplace_back( getGasPumpByNumber( examp, i ).value_or( examp ) );
            }
            pointmenu_cb callback( pumps );
            amenu.callback = &callback;
            amenu.query();
            choice = amenu.ret;
        }

        if( choice < 0 ) {
            return;
        }

        uistate.ags_pay_gas_selected_pump = choice;

        turnOnSelectedPump( examp, uistate.ags_pay_gas_selected_pump, fuelType );

        return;

    }

    if( buy_gas == choice ) {
        int money = you.charges_of( itype_cash_card );

        if( money < pricePerUnit ) {
            const std::string msg = str_to_illiterate_str(
                                        _( "Not enough money, please refill your cash card." ) ); //or ride on a solar car, ha ha ha
            if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_not_enough_money", msg ) ) {
                popup( "%s", msg );
            } else {
                add_msg( m_info, "%s", msg );
            }
            return;
        }

        int maximum_liters = std::min( money / pricePerUnit, tankUnits / 1000 );

        int liters = maximum_liters;
        const std::string liters_prompt = string_format(
                                              str_to_illiterate_str( _( "How many liters of %s to buy?  Max: %d L." ) ).c_str(),
                                              fuelTypeStr, maximum_liters );
        bool got_liters = false;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            const std::optional<double> val = ccb::core::try_headless_number_input(
                                                  "iexamine::pay_gas_liters", liters_prompt,
                                                  static_cast<double>( liters ) );
            if( val && std::isfinite( *val ) && *val >= 0.0 &&
                *val <= static_cast<double>( INT_MAX ) ) {
                liters = static_cast<int>( *val );
                got_liters = true;
            }
        } else {
            got_liters = query_int( liters, true, "%s", liters_prompt );
        }
        if( !got_liters || liters <= 0 ) {
            return;
        }
        clamp( liters, 0, maximum_liters );

        const std::optional<tripoint_bub_ms> pGasPump = getGasPumpByNumber( examp,
            uistate.ags_pay_gas_selected_pump );
        if( !pGasPump || !toPumpFuel( pTank, *pGasPump, liters * 1000 ) ) {
            return;
        }

        sounds::sound( you.pos_bub(), 6, sounds::sound_t::activity, _( "Glug Glug Glug" ), true, "tool",
                       "gaspump" );

        int cost = liters * pricePerUnit;
        money -= cost;
        you.use_charges( itype_cash_card, cost );

        add_msg( m_info, _( "Your cash cards now hold %s." ), format_money( money ) );
        you.mod_moves( -to_moves<int>( 5_seconds ) );
        return;
    }

    if( hack == choice ) {
        try_start_hacking( you, examp );
    }

    if( refund == choice ) {
        std::vector<item_location> cash_cards = you.cache_get_items_with( "is_cash_card",
            &item::is_cash_card );
        if( cash_cards.empty() ) {
            const std::string msg = _( "You do not have a cash card to refund money!" );
            if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_no_card", msg ) ) {
                popup( msg );
            } else {
                add_msg( m_info, msg );
            }
            return;
        }

        const std::optional<tripoint_bub_ms> pGasPump = getGasPumpByNumber( examp,
            uistate.ags_pay_gas_selected_pump );
        int amount_fuel = pGasPump ? fromPumpFuel( pTank, *pGasPump ) : -1;
        if( amount_fuel < 0 ) {
            const std::string msg = _( "Unable to refund, no fuel in pump." );
            if( !ccb::core::try_headless_notify_popup( "iexamine::pay_gas_no_fuel_refund", msg ) ) {
                popup( msg );
            } else {
                add_msg( m_info, msg );
            }
            return;
        }
        sounds::sound( you.pos_bub(), 6, sounds::sound_t::activity, _( "Glug Glug Glug" ), true, "tool",
                       "gaspump" );

        // getGasPricePerLiter( platinum_discount) min price to avoid exploit
        int amount_money = amount_fuel * getGasPricePerLiter( 3 ) / 1000.0f;
        std::sort( cash_cards.begin(), cash_cards.end(), []( item_location & l, const item_location & r ) {
            return l->ammo_remaining( ) > r->ammo_remaining( );
        } );
        for( item_location &cc : cash_cards ) {
            if( amount_money == 0 ) {
                break;
            }
            const int transfer = std::min( amount_money, cc->remaining_ammo_capacity() );
            cc->ammo_set( cc->ammo_default(), transfer + cc->ammo_remaining( ) );
            amount_money -= transfer;
        }
        if( amount_money ) {
            add_msg( m_info, _( "All cash cards at maximum capacity." ) );
            // all fuel already removed from pump, so remaining amount_money simply ignored
        }
        add_msg( m_info, _( "Your cash cards now hold %s." ),
                 format_money( you.charges_of( itype_cash_card ) ) );
        you.mod_moves( -to_moves<int>( 5_seconds ) );
        return;
    }
}
