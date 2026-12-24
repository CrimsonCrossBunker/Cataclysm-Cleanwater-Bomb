#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/init.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"

static const activity_id ACT_TRY_SLEEP( "ACT_TRY_SLEEP" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_sleep( "sleep" );
static const trait_id trait_INTERCOM_OPERATOR( "INTERCOM_OPERATOR" );
static const trait_id trait_TRADE_BACKEND( "TRADE_BACKEND" );

bool npc::wants_to_sell( const item_location &it ) const
{
    if( !it->is_owned_by( *this ) ) {
        return false;
    }
    return wants_to_sell( it, value( *it ) ).success();
}

ret_val<void> npc::wants_to_sell( const item_location &it, int at_price ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    return wants_to_sell( it, at_price, rt->player() );
}

ret_val<void> npc::wants_to_sell( const item_location &it, const int at_price,
                                  const Character &buyer ) const
{
    if( will_exchange_items_freely() ) {
        return ret_val<void>::make_success();
    }

    // Keep items that we never want to trade and the ones we don't want to trade while in use.
    if( it->has_flag( flag_TRADER_KEEP ) ||
        is_worn( *it ) ||
        ( ( !myclass->sells_belongings || it->has_flag( flag_TRADER_KEEP_EQUIPPED ) ) &&
          it.held_by( *this ) ) ) {
        return ret_val<void>::make_failure( _( "Won't sell their own equipment" ) );
    }

    for( const shopkeeper_item_group &ig : myclass->get_shopkeeper_items() ) {
        if( ig.can_sell( *this, &buyer ) ) {
            continue;
        }
        item const *const check_it = ccb::domains::items::this_or_single_content( *( it ) );
        if( item_group::group_contains_item( ig.id, check_it->typeId() ) ) {
            return ret_val<void>::make_failure( ig.get_refusal() );
        }
    }

    // TODO: Base on inventory
    return at_price >= 0 ? ret_val<void>::make_success() : ret_val<void>::make_failure();
}

bool npc::wants_to_buy( const item &it ) const
{

    return wants_to_buy( it, value( it ) ).success();
}

ret_val<void> npc::wants_to_buy( const item &it, int at_price ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    return wants_to_buy( it, at_price, rt->player() );
}

ret_val<void> npc::wants_to_buy( const item &it, const int at_price,
                                 const Character &seller ) const
{
    if( it.has_flag( flag_DANGEROUS ) || ( it.has_flag( flag_BOMB ) && it.active ) ) {
        return ret_val<void>::make_failure();
    }

    if( will_exchange_items_freely() ) {
        return ret_val<void>::make_success();
    }


    if( it.has_flag( flag_TRADER_AVOID ) || it.has_var( VAR_TRADE_IGNORE ) ) {
        return ret_val<void>::make_failure( _( "Will never buy this" ) );
    }

    if( it.is_filthy() ) {
        return ret_val<void>::make_failure( _( "Will not buy filthy items" ) );
    }

    if( myclass->has_whitelist() ) {
        const shopkeeper_whitelist &wl = myclass->get_shopkeeper_whitelist();
        icg_entry const *wl_icg = myclass->get_shopkeeper_whitelist().matches(
                                      it, *this, seller );
        if( wl_icg != nullptr ) {
            return ret_val<void>::make_success();
        } else {
            return ret_val<void>::make_failure( wl.message.translated() );
        }
    }

    icg_entry const *bl = myclass->get_shopkeeper_blacklist().matches(
                              it, *this, seller );
    if( bl != nullptr ) {
        return ret_val<void>::make_failure( bl->message.translated() );
    }

    // TODO: Base on inventory
    return at_price >= 0 ? ret_val<void>::make_success() : ret_val<void>::make_failure();
}

// Will the NPC freely exchange items with the player?
bool npc::will_exchange_items_freely() const
{
    return is_player_ally();
}

// What's the maximum credit the NPC is willing to extend to the player?
// This is currently very scrooge-like; NPCs are only likely to extend a few dollars
// of credit at most.
int npc::max_credit_extended() const
{
    return max_credit_extended( op_of_u );
}

int npc::max_credit_extended( const npc_opinion &opinion ) const
{
    if( is_player_ally() ) {
        return INT_MAX;
    }

    const int credit_trust    = 50;
    const int credit_value    = 50;
    const int credit_fear     = 50;
    const int credit_altruism = 100;
    const int credit_anger    = -200;

    const int64_t credit = static_cast<int64_t>( opinion.trust ) * credit_trust +
                           static_cast<int64_t>( opinion.value ) * credit_value +
                           static_cast<int64_t>( opinion.fear ) * credit_fear +
                           personality.altruism * credit_altruism +
                           static_cast<int64_t>( opinion.anger ) * credit_anger;
    return static_cast<int>( std::clamp<int64_t>( credit, 0, INT_MAX ) );
}

// How much is the NPC willing to owe the player?
// This is much more generous, as it's the essentially the player holding the risk here.
int npc::max_willing_to_owe() const
{
    return max_willing_to_owe( op_of_u );
}

int npc::max_willing_to_owe( const npc_opinion &opinion ) const
{
    if( is_player_ally() ) {
        return INT_MAX;
    }

    const int credit_trust    = 10000;
    const int credit_value    = 10000;
    const int credit_fear     = 10000;
    const int credit_altruism = 10000;
    const int credit_anger    = -10000;
    const int credit_default  = 10000;

    // NPCs will usually be happy to owe at least credit_default, but may be willing to owe
    // more if they trust, value, are fearful, or altruistic.
    // Angry NPCs could conceiveably refuse to owe you money, out of spite.
    const int64_t credit = credit_default +
                           std::max<int64_t>( 0, opinion.trust ) * credit_trust +
                           std::max<int64_t>( 0, opinion.value ) * credit_value +
                           std::max<int64_t>( 0, opinion.fear ) * credit_fear +
                           std::max<int64_t>( 0, personality.altruism ) * credit_altruism +
                           static_cast<int64_t>( opinion.anger ) * credit_anger;
    return static_cast<int>( std::clamp<int64_t>( credit, 0, INT_MAX ) );
}

void npc::shop_restock()
{
    // Shops restock once every restock_interval
    time_duration elapsed = calendar::now( world() ) - restock;
    if( restock != calendar::turn_zero &&
        elapsed < myclass->get_shop_restock_interval() ) {
        return;
    }

    if( is_player_ally() || !is_shopkeeper() ) {
        return;
    }
    restock = calendar::now( world() );

    std::vector<item_group_id> rigid_groups;
    std::vector<item_group_id> value_groups;
    for( const shopkeeper_item_group &ig : myclass->get_shopkeeper_items() ) {
        if( ig.can_restock( *this ) ) {
            if( ig.rigid ) {
                rigid_groups.emplace_back( ig.id );
            } else {
                value_groups.emplace_back( ig.id );
            }
        }
    }

    std::list<item> ret;
    int shop_value = 75000;
    if( identity_.my_fac ) {
        shop_value = identity_.my_fac->wealth * 0.0075;
        if( !identity_.my_fac->currency.is_empty() ) {
            item my_currency( identity_.my_fac->currency );
            if( !my_currency.is_null() ) {
                my_currency.set_owner( *this );
                int my_amount = ccb::sim::random::range( world(),  5,
                                15 ) * shop_value / 100 / ccb::domains::items::price( my_currency,  true );
                for( int lcv = 0; lcv < my_amount; lcv++ ) {
                    ret.push_back( my_currency );
                }
            }
        }
    }

    // First, populate trade goods using rigid groups.
    // Rigid groups are always processed a single time, regardless of the shopkeeper's inventory size or desired total value of goods.
    for( const item_group_id &rg : rigid_groups ) {
        item_group::ItemList rigid_items = item_group::items_from( rg, calendar::now( world() ) );
        if( !rigid_items.empty() ) {
            for( item &tmpit : rigid_items ) {
                if( !tmpit.is_null() ) {
                    tmpit.set_owner( *this );
                    ret.push_back( tmpit );
                }
            }
        }
    }

    // Then, populate with valued groups.
    // Value groups will run many times until the shopkeeper's total space is full or "shop_value"  is completely spent.
    if( !value_groups.empty() ) {
        int count = 0;
        bool last_item = false;
        while( shop_value > 0 && !last_item ) {
            item tmpit = item_group::item_from( random_entry( world(),  value_groups ),
                                                calendar::now( world() ) );
            if( !tmpit.is_null() ) {
                tmpit.set_owner( *this );
                ret.push_back( tmpit );
                shop_value -= ccb::domains::items::price( tmpit,  true );
                count += 1;
                last_item = count > 10 && ccb::sim::random::chance( world(),  100 );
            }
        }

        // This removes some items according to item spawn scaling factor
        const options_manager *const opts = world() != nullptr && world()->options() != nullptr ?
                                            world()->options() :
                                            DynamicDataLoader::get_instance().options();
        const float spawn_rate = options_manager::get_option<float>( opts, "ITEM_SPAWNRATE" );
        if( spawn_rate < 1 ) {
            ret.remove_if( [this, spawn_rate]( auto & ) {
                return !( rng_float( world(),  0, 1 ) < spawn_rate );
            } );
        }
    }

    add_fallback_zone( *this );
    consume_items_in_zones( *this, elapsed );
    distribute_items_to_npc_zones( ret, *this );
}

time_point npc::restock_time() const
{
    return restock + myclass->get_shop_restock_interval();
}

std::string npc::get_restock_interval() const
{
    time_duration const restock_remaining =
        restock + myclass->get_shop_restock_interval() - calendar::now( world() );
    std::string restock_rem = to_string( world(), restock_remaining );
    return restock_rem;
}

bool npc::is_shopkeeper() const
{
    return !is_player_ally() && !myclass->get_shopkeeper_items().empty();
}

npc &npc::get_trade_delegate()
{
    if( !has_trait( trait_INTERCOM_OPERATOR ) ) {
        return *this;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const faction_id fac = get_fac_id();
    for( npc *guy : rt->creatures()->get_npcs_if( [&fac]( const npc & n ) {
    return n.has_trait( trait_TRADE_BACKEND ) &&
               n.get_fac_id() == fac;
    } ) ) {
        return *guy;
    }
    return *this;
}

const npc &npc::get_trade_delegate() const
{
    if( !has_trait( trait_INTERCOM_OPERATOR ) ) {
        return *this;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const faction_id fac = get_fac_id();
    for( const npc *guy : rt->creatures()->get_npcs_if( [&fac]( const npc & n ) {
    return n.has_trait( trait_TRADE_BACKEND ) &&
               n.get_fac_id() == fac;
    } ) ) {
        return *guy;
    }
    return *this;
}

void npc::reconcile_schedule()
{
    if( has_native_player_control() ) {
        return;
    }
    if( myclass.is_null() ) {
        return;
    }
    const auto &[shift_start, shift_end] = myclass.obj().get_work_hours();
    if( shift_start == 0 && shift_end == 24 ) {
        return;
    }
    const int hour = to_hours<int>( time_past_midnight( calendar::now( world() ) ) );
    const bool on_shift = is_within_work_hours( hour, shift_start, shift_end );

    if( on_shift && in_sleep_state() ) {
        remove_effect( effect_sleep );
        remove_effect( effect_lying_down );
        remove_effect( effect_npc_suspend );
        if( mind_.activity.id() == ACT_TRY_SLEEP ) {
            mind_.activity.set_to_null();
        }
        if( !ccb::domains::character::needs_food( *this ) ) {
            set_sleepiness( 0 );
        }
        clear_committed_goal();
    } else if( !on_shift && !in_sleep_state() && !ccb::domains::character::needs_food( *this ) ) {
        // NO_NPC_FOOD keeps NPCs perpetually rested; do not raise sleepiness to TIRED.
        set_sleepiness( 0 );
    }
}

void npc::reconcile_schedule_on_load()
{
    if( has_native_player_control() ) {
        return;
    }
    reconcile_schedule();

    if( ccb::domains::character::needs_food( *this ) || myclass.is_null() ) {
        return;
    }
    const auto &[shift_start, shift_end] = myclass.obj().get_work_hours();
    if( shift_start == 0 && shift_end == 24 ) {
        return;
    }
    const int hour = to_hours<int>( time_past_midnight( calendar::now( world() ) ) );
    const int minute = to_minutes<int>( time_past_midnight( calendar::now( world() ) ) ) % 60;
    const int now_mins = hour * 60 + minute;
    const int start_mins = shift_start * 60;
    const int end_mins = shift_end * 60;
    const bool wraps = shift_start > shift_end;
    const bool on_shift = wraps ? ( now_mins >= start_mins || now_mins < end_mins )
                          : ( now_mins >= start_mins && now_mins < end_mins );
    const int shift_len = wraps ? ( 24 * 60 - start_mins + end_mins )
                          : ( end_mins - start_mins );

    if( on_shift && shift_len > 0 ) {
        // NO_NPC_FOOD keeps NPCs perpetually rested regardless of shift progress.
        set_sleepiness( 0 );
    }
}

int npc::minimum_item_value() const
{
    // TODO: Base on inventory
    int ret = 20;
    ret -= personality.collector;
    return ret;
}

void npc::update_worst_item_value()
{
    worst_item_value = 99999;
    // TODO: Cache this
    int inv_val = inventory_.inv->worst_item_value( this );
    if( inv_val < worst_item_value ) {
        worst_item_value = inv_val;
    }
}

double npc::value( const item &it ) const
{
    if( ccb::domains::items::is_dangerous( it ) || ( it.has_flag( flag_BOMB ) && it.active ) ) {
        return -1000;
    }

    int market_price = ccb::domains::items::price( it,  true );
    return value( it, market_price );
}

namespace
{
enum class npc_trade_utility_role {
    food,
    ammo,
    book,
    tool,
    none
};

npc_trade_utility_role classify_trade_utility_role( const item &it, const Character &buyer )
{
    if( it.is_food() && ccb::domains::character::will_eat( buyer, it ).success() ) {
        return npc_trade_utility_role::food;
    }
    if( it.is_food() ) {
        return npc_trade_utility_role::none;
    }
    if( it.is_ammo() ) {
        return npc_trade_utility_role::ammo;
    }
    if( it.is_book() ) {
        return npc_trade_utility_role::book;
    }
    if( it.is_tool() ) {
        return npc_trade_utility_role::tool;
    }
    return npc_trade_utility_role::none;
}
} // namespace

double npc::value( const item &it, double market_price ) const
{
    if( is_shopkeeper() ||
        // faction currency trades at market price
        ( identity_.my_fac != nullptr && identity_.my_fac->currency == it.typeId() ) ) {
        return market_price;
    }

    const item_location weapon = get_wielded_item();
    float ret = 1;
    if( ccb::domains::items::is_maybe_melee_weapon( it ) || it.is_gun() ) {
        // todo: remove when weapon_value takes an item_location
        double wield_val = weapon ? ccb::domains::character::evaluate_weapon( *this,
                           *weapon ) : ccb::domains::character::evaluate_weapon( *this,  null_item_reference() );
        double weapon_val = ccb::domains::character::evaluate_weapon( *this,  it ) - wield_val;

        if( weapon_val > 0 ) {
            ret += weapon_val * 0.0002;
        }
    }

    switch( classify_trade_utility_role( it, *this ) ) {
        case npc_trade_utility_role::food: {
            int const kcal_need = get_healthy_kcal() - get_stored_kcal() + metabolism_.stomach.get_calories();
            int const quench_need = get_thirst();
            if( kcal_need > ccb::domains::character::compute_effective_nutrients( *this,  it ).kcal() * 2 ) {
                ret += std::min( 3.0, 0.00005 * kcal_need );
            }
            if( quench_need > it.get_comestible()->quench * 2 ) {
                ret += std::min( 3.0, 0.0055 * quench_need );
            }
            break;
        }
        case npc_trade_utility_role::ammo: {
            // TODO: magazines - don't count ammo as usable if the weapon isn't.
            if( ( weapon && weapon->is_gun() && weapon->ammo_types().count( it.ammo_type() ) ) ||
                ccb::domains::character::has_gun_for_ammo( *this,  it.ammo_type() ) ) {
                ret += 0.2;
            }
            break;
        }
        case npc_trade_utility_role::book: {
            islot_book &book = *it.type->book;
            ret += book.fun * 0.01;
            int const skill = get_knowledge_level( book.skill );
            if( book.skill && skill < book.level && skill >= book.req ) {
                ret += ( book.level - skill ) * 0.1;
            }
            break;
        }
        case npc_trade_utility_role::tool: {
            if( !has_amount( it.typeId(), 1 ) ) {
                // TODO: Sometimes we want more than one tool?  Also we don't want EVERY tool.
                ret += 0.1;
            }
            break;
        }
        case npc_trade_utility_role::none:
            break;
    }
    return std::round( ret * market_price );
}

faction_price_rule const *npc::get_price_rules( item const &it, const Character *customer ) const
{
    faction_price_rule const *ret = myclass->get_price_rules( it, *this, customer );
    if( ret == nullptr && get_faction() != nullptr ) {
        ret = get_faction()->get_price_rules( it, *this, customer );
    }
    return ret;
}
