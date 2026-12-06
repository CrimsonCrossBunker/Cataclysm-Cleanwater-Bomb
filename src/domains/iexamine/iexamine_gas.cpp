#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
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

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const furn_str_id furn_f_diesel_tank( "f_diesel_tank" );
static const furn_str_id furn_f_gas_tank( "f_gas_tank" );
static const itype_id itype_cash_card( "cash_card" );
static const ter_str_id ter_t_diesel_pump( "t_diesel_pump" );
static const ter_str_id ter_t_diesel_pump_a( "t_diesel_pump_a" );
static const ter_str_id ter_t_gas_pump( "t_gas_pump" );
static const ter_str_id ter_t_gas_pump_a( "t_gas_pump_a" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

static int getNearPumpCount( map &here, const tripoint_bub_ms &p,
                             fuel_station_fuel_type &fuel_type )
{
    int result = 0;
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

std::optional<tripoint_bub_ms> iexamine::getNearFilledGasTank( map &here,
        const tripoint_bub_ms &center,
        int &fuel_units,
        fuel_station_fuel_type &fuel_type )
{
    std::optional<tripoint_bub_ms> tank_loc;
    int distance = INT_MAX;
    fuel_units = 0;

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

    ccb::domains::character::cache_visit_items_with( you,  flag_GAS_DISCOUNT, [&discount]( const item_location & it ) {
        discount = std::max( discount, getGasDiscountCardQuality( *it ) );
    } );

    return discount;
}

static std::string str_to_illiterate_str( const Character &you, std::string s )
{
    if( !you.has_trait( trait_ILLITERATE ) ) {
        return s;
    } else {
        for( char &i : s ) {
            i = i + rng_visual( 0, 5 ) - rng_visual( 0, 5 );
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

static std::string getGasDiscountName( const Character &you, int discount )
{
    if( discount == 3 ) {
        return str_to_illiterate_str( you, _( "Platinum member" ) );
    } else if( discount == 2 ) {
        return str_to_illiterate_str( you, _( "Gold member" ) );
    } else if( discount == 1 ) {
        return str_to_illiterate_str( you, _( "Silver member" ) );
    } else {
        return str_to_illiterate_str( you, _( "Beloved customer" ) );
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

std::optional<tripoint_bub_ms> iexamine::getGasPumpByNumber( const map &here,
        const tripoint_bub_ms &p, int number )
{
    int k = 0;
    for( const tripoint_bub_ms &tmp : here.points_in_radius( p, 12 ) ) {
        const ter_id &t = here.ter( tmp );
        if( ( t == ter_t_gas_pump || t == ter_t_gas_pump_a
              || t == ter_t_diesel_pump || t == ter_t_diesel_pump_a ) && number == k++ ) {
            return tmp;
        }
    }
    return std::nullopt;
}

bool iexamine::toPumpFuel( map &here, const tripoint_bub_ms &src, const tripoint_bub_ms &dst,
                           int units )
{
    map_stack items = here.i_at( src );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            if( item_it->charges < units ) {
                return false;
            }

            item_it->charges -= units;

            item liq_d( item_it->type, calendar::now( here.world() ), units );

            here.add_item_or_charges( dst, liq_d );

            if( item_it->charges < 1 ) {
                items.erase( item_it );
            }

            return true;
        }
    }

    return false;
}

static int fromPumpFuel( map &here, const tripoint_bub_ms &dst, const tripoint_bub_ms &src )
{
    map_stack items = here.i_at( src );
    for( auto item_it = items.begin(); item_it != items.end(); ++item_it ) {
        if( item_it->made_of( phase_id::LIQUID ) ) {
            // how much do we have in the pump?
            const int amount = item_it->charges;
            item liq_d( item_it->type, calendar::now( here.world() ), amount );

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

static void turnOnSelectedPump( map &here, const tripoint_bub_ms &p, int number,
                                fuel_station_fuel_type &fuel_type )
{
    int k = 0;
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

namespace
{

void pay_gas_choose_pump( const Character &you, map &here, const tripoint_bub_ms &examp,
                          const int pumpCount, fuel_station_fuel_type &fuelType,
                          const std::string &fuelTypeStr )
{
    const std::string pump_title = str_to_illiterate_str( you,
                                       string_format( _( "Please choose %s pump:" ), fuelTypeStr ) );
    std::vector<ccb::sim::prompts::PromptMenuOption> pump_options;
    std::vector<ccb::protocol::world_coord> pumps;
    pump_options.reserve( pumpCount );
    pumps.reserve( pumpCount );
    for( int i = 0; i < pumpCount; i++ ) {
        pump_options.emplace_back(
            i, string_format( "pump_%d", i + 1 ),
            str_to_illiterate_str( you, _( "Pump " ) ) + std::to_string( i + 1 ),
            true );
        const tripoint_bub_ms pump_pos =
            iexamine::getGasPumpByNumber( here, examp, i ).value_or( examp );
        pumps.push_back( { pump_pos.x(), pump_pos.y(), pump_pos.z() } );
    }
    ccb::sim::prompts::PromptMenuConfig pump_cfg;
    pump_cfg.text = pump_title;
    pump_cfg.initial_selected = you.world() != nullptr ?
                                you.world()->activity_ui().ags_pay_gas_selected_pump : 0;
    pump_cfg.points = std::move( pumps );
    const int choice = ccb::sim::prompts::choose_iexamine_menu(
                           "iexamine::pay_gas_pump", pump_cfg, pump_options );
    if( choice < 0 ) {
        return;
    }
    if( you.world() != nullptr ) {
        you.world()->activity_ui().ags_pay_gas_selected_pump = choice;
    }
    turnOnSelectedPump( here, examp, choice, fuelType );
}

void pay_gas_buy_fuel( Character &you, map &here, const tripoint_bub_ms &examp,
                       const tripoint_bub_ms &pTank,
                       const int tankUnits, const int pricePerUnit, const std::string &fuelTypeStr )
{
    int money = you.charges_of( itype_cash_card );
    if( money < pricePerUnit ) {
        const std::string msg = str_to_illiterate_str( you,
                                    _( "Not enough money, please refill your cash card." ) );
        ccb::sim::prompts::notify_iexamine_popup( "iexamine::pay_gas_not_enough_money", msg );
        return;
    }
    const int maximum_liters = std::min( money / pricePerUnit, tankUnits / 1000 );
    int liters = maximum_liters;
    const std::string liters_prompt = string_format(
                                          str_to_illiterate_str( you, _( "How many liters of %s to buy?  Max: %d L." ) ).c_str(),
                                          fuelTypeStr, maximum_liters );
    const std::optional<int> got_liters =
        ccb::sim::prompts::prompt_iexamine_query_int(
            "iexamine::pay_gas_liters", liters_prompt, liters, true );
    if( !got_liters || *got_liters <= 0 ) {
        return;
    }
    liters = clamp( *got_liters, 0, maximum_liters );

    const std::optional<tripoint_bub_ms> pGasPump = iexamine::getGasPumpByNumber( here, examp,
            you.world() != nullptr ? you.world()->activity_ui().ags_pay_gas_selected_pump : 0 );
    if( !pGasPump || !iexamine::toPumpFuel( here, pTank, *pGasPump, liters * 1000 ) ) {
        return;
    }
    sounds::sound( you.world(), you.pos_bub(), 6, sounds::sound_t::activity, _( "Glug Glug Glug" ),
                   true, "tool", "gaspump" );
    const int cost = liters * pricePerUnit;
    money -= cost;
    you.use_charges( itype_cash_card, cost );
    ccb::sim::messages::push( you.world(),  m_info, _( "Your cash cards now hold %s." ),
                              format_money( money ) );
    you.mod_moves( -to_moves<int>( 5_seconds ) );
}

void pay_gas_refund_fuel( Character &you, const map &here, const tripoint_bub_ms &examp,
                          const tripoint_bub_ms &pTank )
{
    std::vector<item_location> cash_cards = ccb::domains::character::cache_get_items_with( you,
                                            "is_cash_card", &item::is_cash_card );
    if( cash_cards.empty() ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_no_card", _( "You do not have a cash card to refund money!" ) );
        return;
    }
    const std::optional<tripoint_bub_ms> pGasPump = iexamine::getGasPumpByNumber( here, examp,
            you.world() != nullptr ? you.world()->activity_ui().ags_pay_gas_selected_pump : 0 );
    const int amount_fuel = pGasPump ? fromPumpFuel( target_map( you ), pTank, *pGasPump ) : -1;
    if( amount_fuel < 0 ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_no_fuel_refund", _( "Unable to refund, no fuel in pump." ) );
        return;
    }
    sounds::sound( you.world(), you.pos_bub(), 6, sounds::sound_t::activity, _( "Glug Glug Glug" ),
                   true, "tool", "gaspump" );
    int amount_money = amount_fuel * getGasPricePerLiter( 3 ) / 1000.0f;
    std::sort( cash_cards.begin(), cash_cards.end(), []( item_location & l, const item_location & r ) {
        return l->ammo_remaining() > r->ammo_remaining();
    } );
    for( item_location &cc : cash_cards ) {
        if( amount_money == 0 ) {
            break;
        }
        const int transfer = std::min( amount_money, ccb::domains::items::remaining_ammo_capacity( *( cc ) ) );
        cc->ammo_set( cc->ammo_default(), transfer + cc->ammo_remaining() );
        amount_money -= transfer;
    }
    if( amount_money ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "All cash cards at maximum capacity." ) );
    }
    ccb::sim::messages::push( you.world(),  m_info, _( "Your cash cards now hold %s." ),
             format_money( you.charges_of( itype_cash_card ) ) );
    you.mod_moves( -to_moves<int>( 5_seconds ) );
}

} // namespace

void iexamine::pay_gas( Character &you, const tripoint_bub_ms &examp )
{
    const int buy_gas = 1;
    const int choose_pump = 2;
    const int hack = 3;
    const int refund = 4;

    if( you.has_trait( trait_ILLITERATE ) ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_illiterate", _( "You can't make sense of the text on the screen." ) );
    }

    map &here = target_map( you );
    fuel_station_fuel_type fuelType = FUEL_TYPE_NONE;
    const int pumpCount = getNearPumpCount( here, examp, fuelType );
    const std::string fuelTypeStr =
        fuelType == FUEL_TYPE_GASOLINE ? _( "gasoline" ) :
        fuelType == FUEL_TYPE_DIESEL ? _( "diesel" ) : "";
    if( pumpCount == 0 ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_no_pumps",
            str_to_illiterate_str( you, string_format( _( "Failure!  No %s pumps found!" ),
                                   fuelTypeStr ) ) );
        return;
    }

    int tankUnits;
    const std::optional<tripoint_bub_ms> pTank_ = getNearFilledGasTank( here, examp, tankUnits,
            fuelType );
    if( !pTank_ ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_no_tank",
            str_to_illiterate_str( you, string_format( _( "Failure!  No %s tank found!" ),
                                   fuelTypeStr ) ) );
        return;
    }
    const tripoint_bub_ms pTank = *pTank_;
    if( tankUnits == 0 ) {
        ccb::sim::prompts::notify_iexamine_popup(
            "iexamine::pay_gas_empty",
            str_to_illiterate_str( you, string_format(
                                       _( "This station is out of %s.  We apologize for the inconvenience." ),
                                       fuelTypeStr ) ) );
        return;
    }

    int selected_pump = 0;
    if( you.world() != nullptr ) {
        if( you.world()->activity_ui().ags_pay_gas_selected_pump + 1 > pumpCount ) {
            you.world()->activity_ui().ags_pay_gas_selected_pump = 0;
        }
        selected_pump = you.world()->activity_ui().ags_pay_gas_selected_pump;
    }

    const int discount = findBestGasDiscount( you );
    const std::string discountName = getGasDiscountName( you, discount );
    const int pricePerUnit = getGasPricePerLiter( discount );

    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( 0, "info_header", str_to_illiterate_str( you,
                          _( "What would you like to do?" ) ),
                          false, -1 );
    options.emplace_back( buy_gas, "buy_gas",
                          str_to_illiterate_str( you, string_format( _( "Buy %s." ), fuelTypeStr ) ),
                          true, 'b' );
    options.emplace_back( refund, "refund", str_to_illiterate_str( you, _( "Refund cash." ) ),
                          true, 'r' );
    options.emplace_back( 0, "info_pump",
                          str_to_illiterate_str( you, string_format( _( "Current %s pump: " ), fuelTypeStr ) +
                                  std::to_string( selected_pump + 1 ) ), false, -1 );
    options.emplace_back( choose_pump, "choose_pump",
                          str_to_illiterate_str( you, string_format( _( "Choose a %s pump." ), fuelTypeStr ) ),
                          true, 'p' );
    options.emplace_back( 0, "info_discount",
                          str_to_illiterate_str( you, _( "Your discount: " ) ) + discountName, false, -1 );
    options.emplace_back( 0, "info_price",
                          string_format( str_to_illiterate_str( you, _( "Your price per %s unit: " ) ),
                                         fuelTypeStr ) +
                          format_money( pricePerUnit ), false, -1 );
    if( can_hack( you ) ) {
        options.emplace_back( hack, "hack", _( "Hack console." ), true, 'h' );
    }

    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = str_to_illiterate_str( you, _( "Welcome to AutoGas!" ) );
    menu_cfg.initial_selected = 1;
    const int choice = ccb::sim::prompts::choose_iexamine_menu(
                           "iexamine::pay_gas", menu_cfg, options );

    if( choose_pump == choice ) {
        pay_gas_choose_pump( you, here, examp, pumpCount, fuelType, fuelTypeStr );
    } else if( buy_gas == choice ) {
        pay_gas_buy_fuel( you, here, examp, pTank, tankUnits, pricePerUnit, fuelTypeStr );
    } else if( hack == choice ) {
        try_start_hacking( you, examp );
    } else if( refund == choice ) {
        pay_gas_refund_fuel( you, here, examp, pTank );
    }
}
