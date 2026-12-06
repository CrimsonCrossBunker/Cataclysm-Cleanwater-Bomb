#include "domains/items/item_reload.h"
#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_trade.h"

#include "domains/character/character_id.h"
#include "domains/items/item_uid.h"

extern "C" {
#include <lua.h>
}
#include "domains/npc/npc_opinion.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/npc/faction.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "domains/npc/npc.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/trade/trade_internal.h"
#include "sim/world/world_runtime.h"

static const skill_id skill_speech( "speech" );

namespace cata::lua_platform::trade_detail
{
bool present( const sol::object &value )
{
    return value.valid() && value.get_type() != sol::type::nil;
}

void hash_trade_part( std::uint64_t &value, const std::string_view part )
{
    // FNV-1a is used only as a compact change generation.  It is never used
    // as an identity or as a substitute for the native Item/Character checks.
    for( const unsigned char byte : part ) {
        value ^= byte;
        value *= 1099511628211ULL;
    }
    value ^= 0xffU;
    value *= 1099511628211ULL;
}

void hash_trade_optional_double( std::uint64_t &value,
                                 const std::optional<double> &part )
{
    hash_trade_part( value, part ? std::to_string( *part ) : "none" );
}

void hash_trade_optional_int( std::uint64_t &value,
                              const std::optional<int> &part )
{
    hash_trade_part( value, part ? std::to_string( *part ) : "none" );
}

void hash_trade_faction_inputs( std::uint64_t &value, const Character &party )
{
    if( !party.can_provide_npc_trade_services() ) {
        hash_trade_part( value, "no_faction" );
        return;
    }
    hash_trade_part( value, party.identity().fac_id.str() );
    const faction *entry_faction = party.get_faction();
    if( entry_faction == nullptr ) {
        hash_trade_part( value, "missing_faction" );
        return;
    }
    hash_trade_part( value, entry_faction->id.str() );
    hash_trade_part( value, entry_faction->currency.str() );
    hash_trade_integer( value, entry_faction->likes_u );
    hash_trade_integer( value, entry_faction->respects_u );
    hash_trade_integer( value, entry_faction->trusts_u );
    hash_trade_integer( value, entry_faction->wealth );
    hash_trade_integer( value, entry_faction->price_rules.size() );
    for( const faction_price_rule &rule : entry_faction->price_rules ) {
        hash_trade_part( value, rule.itype.str() );
        hash_trade_part( value, rule.item_group.str() );
        hash_trade_integer( value, rule.markup );
        hash_trade_integer( value, rule.premium );
        hash_trade_optional_double( value, rule.fixed_adj );
        hash_trade_optional_int( value, rule.price );
    }
}

void hash_trade_npc_inputs( std::uint64_t &value, const Character &party )
{
    const npc *entry = party.as_npc();
    hash_trade_part( value, party.script_actor_kind() == "avatar" ? "avatar" :
                     party.trade_party_kind() );
    hash_trade_integer( value, party.get_int() );
    hash_trade_integer( value, party.get_skill_level( skill_speech ) );
    if( entry != nullptr ) {
        hash_trade_integer( value, entry->op_of_u.trust );
        hash_trade_integer( value, entry->op_of_u.fear );
        hash_trade_integer( value, entry->op_of_u.value );
        hash_trade_integer( value, entry->op_of_u.anger );
        hash_trade_integer( value, entry->op_of_u.owed );
        hash_trade_integer( value, entry->op_of_u.sold );
        hash_trade_integer( value, entry->max_credit_extended() );
        hash_trade_integer( value, entry->max_willing_to_owe() );
        hash_trade_part( value, entry->will_exchange_items_freely() ?
                         "free" : "priced" );
        hash_trade_part( value, entry->is_shopkeeper() ?
                         "shopkeeper" : "ordinary" );
    }
    hash_trade_faction_inputs( value, party );
}

void hash_trade_opinion_inputs( std::uint64_t &value, const Character &party )
{
    const npc *entry = party.as_npc();
    if( entry == nullptr ) {
        hash_trade_part( value, "no_opinion" );
        return;
    }
    hash_trade_integer( value, entry->op_of_u.trust );
    hash_trade_integer( value, entry->op_of_u.fear );
    hash_trade_integer( value, entry->op_of_u.value );
    hash_trade_integer( value, entry->op_of_u.anger );
    hash_trade_integer( value, entry->op_of_u.sold );
}

void hash_trade_debt_inputs( std::uint64_t &value, const Character &party )
{
    const npc *entry = party.as_npc();
    if( entry == nullptr ) {
        hash_trade_part( value, "no_debt" );
        return;
    }
    hash_trade_integer( value, entry->op_of_u.owed );
    hash_trade_integer( value, entry->max_credit_extended() );
    hash_trade_integer( value, entry->max_willing_to_owe() );
}

void hash_trade_item_inputs( std::uint64_t &value, const item &entry,
                             const Character &pricing_buyer,
                             const Character &pricing_seller )
{
    hash_trade_part( value, entry.typeId().str() );
    hash_trade_integer( value, entry.uid().get_value() );
    hash_trade_integer( value, entry.charges );
    hash_trade_integer( value, ccb::domains::items::price( entry,  true ) );
    hash_trade_integer( value, ccb::domains::items::price_no_contents( entry,  true ) );
    const auto hash_party_rule = [&]( const char *label, const Character &party_chr ) {
        if( const faction_price_rule *rule = party_chr.find_trade_price_rules( entry ) ) {
            hash_trade_part( value, label );
            hash_trade_part( value, rule->itype.str() );
            hash_trade_part( value, rule->item_group.str() );
            hash_trade_integer( value, rule->markup );
            hash_trade_integer( value, rule->premium );
            hash_trade_optional_double( value, rule->fixed_adj );
            hash_trade_optional_int( value, rule->price );
        }
    };
    hash_party_rule( "buyer_rule", pricing_buyer );
    hash_party_rule( "seller_rule", pricing_seller );
}

std::uint64_t trade_faction_generation( const Character &seller,
                                        const Character &buyer )
{
    std::uint64_t result = 1469598103934665603ULL;
    hash_trade_faction_inputs( result, seller );
    hash_trade_faction_inputs( result, buyer );
    return result;
}

std::uint64_t trade_debt_generation( const Character &seller,
                                     const Character &buyer )
{
    std::uint64_t result = 1469598103934665603ULL;
    hash_trade_debt_inputs( result, seller );
    hash_trade_debt_inputs( result, buyer );
    return result;
}

std::uint64_t trade_opinion_generation( const Character &seller,
                                        const Character &buyer )
{
    std::uint64_t result = 1469598103934665603ULL;
    hash_trade_opinion_inputs( result, seller );
    hash_trade_opinion_inputs( result, buyer );
    return result;
}

std::optional<game_handle_error> read_trade_holder(
    const sol::table &requested, const std::string_view api_name,
    trade_holder_input &result )
{
    const sol::object raw_kind = requested.raw_get<sol::object>( "kind" );
    if( !raw_kind.is<std::string>() ) {
        throw std::invalid_argument(
            std::string( api_name ) + " holder.kind must be a string" );
    }
    if( raw_kind.as<std::string>() != "character" ) {
        return game_handle_error{
            "unsupported_holder",
            "trade quote holders must be explicit Character holders"
        };
    }
    for( const auto &field : requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder keys must be strings" );
        }
        const std::string name = field.first.as<std::string>();
        if( name != "kind" && name != "character" && name != "slot" &&
            name != "container" && name != "pocket_index" ) {
            throw std::invalid_argument(
                std::string( api_name ) + " holder received unknown field '" +
                name + "'" );
        }
    }
    const sol::object raw_character =
        requested.raw_get<sol::object>( "character" );
    const sol::object raw_slot = requested.raw_get<sol::object>( "slot" );
    if( !raw_character.is<game_handle>() || !raw_slot.is<std::string>() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " Character holders require character and slot" );
    }
    result.character = raw_character.as<game_handle>();
    result.slot = raw_slot.as<std::string>();
    if( result.slot != "inventory" && result.slot != "worn" &&
        result.slot != "wielded" && result.slot != "contained" ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " Character holder.slot must be inventory, worn, wielded, or contained" );
    }
    const sol::object container = requested.raw_get<sol::object>( "container" );
    const sol::object pocket = requested.raw_get<sol::object>( "pocket_index" );
    if( result.slot == "contained" ) {
        if( !container.is<game_handle>() || !pocket.is<lua_Integer>() ||
            pocket.as<lua_Integer>() < 0 || pocket.as<lua_Integer>() > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "Contained trade holders require an exact container and nonnegative pocket_index" );
        }
        result.container = container.as<game_handle>();
        result.pocket_index = static_cast<int>( pocket.as<lua_Integer>() );
    } else if( present( container ) || present( pocket ) ) {
        throw std::invalid_argument( "Only contained trade holders accept container and pocket_index" );
    }
    return std::nullopt;
}

std::optional<game_handle_error> resolve_trade_participant(
    const game_handle &handle, const game_handle_runtime &runtime,
    const std::size_t world_generation, Character *&result, npc **out_npc )
{
    if( out_npc != nullptr ) {
        *out_npc = nullptr;
    }
    std::optional<game_handle_error> error;
    result = resolve_exact_character( handle, runtime, world_generation, error );
    if( result == nullptr ) {
        return error;
    }
    const std::string subtype = handle.subtype_name();
    if( subtype != "avatar" && subtype != "character" && subtype != "npc" ) {
        return game_handle_error{
            "wrong_subtype",
            "trade participants require an exact avatar, Character, or NPC handle"
        };
    }
    npc *const npc_result = result->as_npc();
    if( subtype == "avatar" && result->script_actor_kind() != "avatar" ) {
        return game_handle_error{
            "wrong_subtype", "The trade participant is not the exact avatar subtype"
        };
    }
    if( subtype == "npc" && npc_result == nullptr ) {
        return game_handle_error{
            "wrong_subtype", "The trade participant is not the exact NPC subtype"
        };
    }
    if( subtype == "character" && ( result->script_actor_kind() == "avatar" ||
                                    npc_result != nullptr ) ) {
        return game_handle_error{
            "wrong_subtype", "The trade participant is not the exact Character subtype"
        };
    }
    if( !result->getID().is_valid() || handle.locator().stable_id <= 0 ||
        result->getID().get_value() != handle.locator().stable_id ) {
        return game_handle_error{
            "stale_identity", "The trade participant handle has no exact stable identity"
        };
    }
    if( out_npc != nullptr ) {
        *out_npc = npc_result;
    }
    return std::nullopt;
}

std::optional<game_handle_error> resolve_trade_holder(
    const trade_holder_input &holder, const game_handle_runtime &runtime,
    const std::size_t world_generation, Character *&character )
{
    return resolve_trade_participant( holder.character, runtime,
                                      world_generation, character );
}

bool trade_holder_contains_item( const Character &character, const item &entry,
                                 const std::string &slot )
{
    if( !character.has_item( entry ) ) {
        return false;
    }
    if( slot == "wielded" ) {
        return character.is_wielding( entry );
    }
    if( slot == "worn" ) {
        return character.is_worn( entry );
    }
    if( slot == "contained" ) {
        return !character.parents( entry ).empty();
    }
    return !character.is_wielding( entry ) && !character.is_worn( entry ) &&
           character.parents( entry ).empty();
}

bool same_trade_locator( const game_handle_locator &lhs,
                         const game_handle_locator &rhs )
{
    return lhs.scope == rhs.scope && lhs.stable_id == rhs.stable_id &&
           lhs.x == rhs.x && lhs.y == rhs.y && lhs.z == rhs.z &&
           lhs.path == rhs.path &&
           lhs.owner_generation == rhs.owner_generation;
}

std::optional<game_handle_error> validate_trade_item_line(
    const trade_line_input &line, Character &seller, Character &buyer,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    item *&resolved_item )
{
    std::optional<game_handle_error> error;
    Character *source = nullptr;
    Character *destination = nullptr;
    if( const std::optional<game_handle_error> holder_error = resolve_trade_holder(
            line.source, runtime, world_generation, source ) ) {
        return holder_error;
    }
    if( const std::optional<game_handle_error> holder_error = resolve_trade_holder(
            line.destination, runtime, world_generation, destination ) ) {
        return holder_error;
    }
    const bool seller_to_buyer = line.direction == "seller_to_buyer";
    const bool buyer_to_seller = line.direction == "buyer_to_seller";
    if( !seller_to_buyer && !buyer_to_seller ) {
        return game_handle_error{
            "invalid_direction", "trade quote direction is not supported"
        };
    }
    if( ( seller_to_buyer && ( source != &seller || destination != &buyer ) ) ||
        ( buyer_to_seller && ( source != &buyer || destination != &seller ) ) ) {
        return game_handle_error{
            "wrong_holder",
            "trade line source and destination holders do not match its direction"
        };
    }
    if( source == destination ) {
        return game_handle_error{
            "overlapping_holder", "trade line source and destination must differ"
        };
    }
    const native_handle_result<item> native_item = line.item.resolve_item(
            runtime, world_generation );
    if( !native_item ) {
        return native_item.error;
    }
    resolved_item = native_item.value;
    if( resolved_item == nullptr || resolved_item->is_null() ||
        !resolved_item->uid().is_valid() ||
        line.item.identity_generation() == 0 ) {
        return game_handle_error{
            "invalid_identity", "trade quote requires a live generation-safe Item"
        };
    }
    if( !trade_holder_contains_item( *source, *resolved_item, line.source.slot ) ) {
        return game_handle_error{
            "stale_holder", "trade quote source holder no longer owns the Item"
        };
    }
    if( line.source.slot == "contained" ) {
        if( !line.source.container || line.source.pocket_index < 0 ) {
            return game_handle_error{ "unsupported_holder", "The exact source container and pocket are required" };
        }
        const auto container = line.source.container->resolve_item( runtime, world_generation );
        if( !container ) {
            return container.error;
        }
        if( !source->has_item( *container.value ) ) {
            return game_handle_error{ "wrong_holder", "The source Character no longer holds the container" };
        }
        const auto pockets = container.value->get_contents().get_pockets( []( const item_pocket & ) {
            return true;
        } );
        if( static_cast<std::size_t>( line.source.pocket_index ) >= pockets.size() ||
            pockets[line.source.pocket_index] == nullptr ) {
            return game_handle_error{ "wrong_holder", "The exact source pocket no longer exists" };
        }
        const auto direct = pockets[line.source.pocket_index]->all_items_top();
        if( std::find( direct.begin(), direct.end(), resolved_item ) == direct.end() ) {
            return game_handle_error{ "wrong_holder", "The exact source pocket no longer contains the Item" };
        }
    }
    const std::int64_t available = resolved_item->count_by_charges() ?
                                   resolved_item->charges : 1;
    if( line.quantity <= 0 || line.quantity > available ||
        ( !resolved_item->count_by_charges() && line.quantity != 1 ) ) {
        return game_handle_error{
            "invalid_quantity", "trade quote quantity is outside the exact Item bounds"
        };
    }
    if( line.quantity < available && resolved_item->is_container() &&
        !ccb::domains::items::container_type_pockets_empty( *(resolved_item) ) ) {
        return game_handle_error{
            "unsupported_item",
            "partial charge quotes for containers with contents are unsupported"
        };
    }
    if( line.destination.slot != "inventory" ) {
        return game_handle_error{
            "unsupported_holder",
            "trade quote destinations must be the other Character inventory"
        };
    }
    return std::nullopt;
}

std::vector<trade_line_input> read_trade_lines( const sol::table &requested )
{
    const std::size_t count = requested.size();
    if( count == 0 || count > maximum_trade_quote_lines ) {
        throw std::invalid_argument(
            "services.trade.quote requires 1..256 dense line entries" );
    }
    for( const auto &entry : requested ) {
        if( !entry.first.is<lua_Integer>() ||
            entry.first.as<lua_Integer>() <= 0 ||
            static_cast<std::size_t>( entry.first.as<lua_Integer>() ) > count ) {
            throw std::invalid_argument(
                "services.trade.quote lines must be a dense one-based array" );
        }
    }
    std::vector<trade_line_input> result;
    result.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_line = requested[static_cast<int>( index )];
        if( !raw_line.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.trade.quote line entries must be tables" );
        }
        const sol::table line_table = raw_line.as<sol::table>();
        for( const auto &field : line_table ) {
            if( !field.first.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.trade.quote line keys must be strings" );
            }
            const std::string name = field.first.as<std::string>();
            if( name != "direction" && name != "item" && name != "quantity" &&
                name != "source_holder" && name != "destination_holder" ) {
                throw std::invalid_argument(
                    "services.trade.quote line received unknown field '" + name + "'" );
            }
        }
        const sol::object raw_direction =
            line_table.raw_get<sol::object>( "direction" );
        const sol::object raw_item = line_table.raw_get<sol::object>( "item" );
        const sol::object raw_quantity =
            line_table.raw_get<sol::object>( "quantity" );
        const sol::object raw_source =
            line_table.raw_get<sol::object>( "source_holder" );
        const sol::object raw_destination =
            line_table.raw_get<sol::object>( "destination_holder" );
        if( !raw_direction.is<std::string>() || !raw_item.is<game_handle>() ||
            !raw_quantity.is<lua_Integer>() || !raw_source.is<sol::table>() ||
            !raw_destination.is<sol::table>() ) {
            throw std::invalid_argument(
                "services.trade.quote lines require direction, Item, quantity, and both holders" );
        }
        trade_line_input parsed;
        parsed.direction = raw_direction.as<std::string>();
        parsed.item = raw_item.as<game_handle>();
        parsed.quantity = static_cast<std::int64_t>( raw_quantity.as<lua_Integer>() );
        if( parsed.quantity <= 0 || parsed.quantity > maximum_trade_quantity ||
            parsed.quantity > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.trade.quote line quantity is outside native bounds" );
        }
        if( const std::optional<game_handle_error> error = read_trade_holder(
                raw_source.as<sol::table>(), "services.trade.quote", parsed.source ) ) {
            throw std::invalid_argument( error->message );
        }
        if( const std::optional<game_handle_error> error = read_trade_holder(
                raw_destination.as<sol::table>(), "services.trade.quote",
                parsed.destination ) ) {
            throw std::invalid_argument( error->message );
        }
        result.push_back( std::move( parsed ) );
    }
    return result;
}

trade_quote_options read_trade_quote_options( const sol::table &requested )
{
    trade_quote_options result;
    for( const auto &field : requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.trade.quote options keys must be strings" );
        }
        const std::string name = field.first.as<std::string>();
        if( name != "settlement" && name != "expiry_turns" ) {
            throw std::invalid_argument(
                "services.trade.quote options received unknown field '" + name + "'" );
        }
    }
    const sol::object raw_settlement =
        requested.raw_get<sol::object>( "settlement" );
    if( !raw_settlement.is<sol::table>() ) {
        throw std::invalid_argument(
            "services.trade.quote options.settlement is required" );
    }
    const sol::table settlement = raw_settlement.as<sol::table>();
    for( const auto &field : settlement ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.trade.quote settlement keys must be strings" );
        }
        const std::string name = field.first.as<std::string>();
        if( name != "strategy" && name != "currency" && name != "allowance" ) {
            throw std::invalid_argument(
                "services.trade.quote settlement received unknown field '" + name + "'" );
        }
    }
    const sol::object raw_strategy =
        settlement.raw_get<sol::object>( "strategy" );
    const sol::object raw_currency =
        settlement.raw_get<sol::object>( "currency" );
    if( !raw_strategy.is<std::string>() || !raw_currency.is<std::string>() ) {
        throw std::invalid_argument(
            "services.trade.quote settlement requires strategy and currency" );
    }
    result.settlement_strategy = raw_strategy.as<std::string>();
    result.currency = raw_currency.as<std::string>();
    const sol::object raw_allowance = settlement.raw_get<sol::object>( "allowance" );
    if( result.settlement_strategy == "npc_allowance" ) {
        if( !raw_allowance.is<lua_Integer>() ) {
            throw std::invalid_argument( "npc_allowance requires an explicit integer allowance" );
        }
        const lua_Integer amount = raw_allowance.as<lua_Integer>();
        if( amount < std::numeric_limits<int>::min() || amount > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "npc_allowance must fit native integer storage" );
        }
        result.allowance = static_cast<int>( amount );
    } else if( present( raw_allowance ) ) {
        throw std::invalid_argument( "allowance is only valid with npc_allowance settlement" );
    }

    const sol::object raw_expiry =
        requested.raw_get<sol::object>( "expiry_turns" );
    if( present( raw_expiry ) ) {
        if( !raw_expiry.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.trade.quote options.expiry_turns must be an integer" );
        }
        result.expiry_turns = static_cast<std::int64_t>( raw_expiry.as<lua_Integer>() );
    }
    if( result.expiry_turns <= 0 ||
        result.expiry_turns > maximum_trade_quote_expiry_turns ) {
        throw std::invalid_argument(
            "services.trade.quote options.expiry_turns must be within 1..10000" );
    }
    return result;
}

trade_commit_settlement read_trade_commit_settlement( const sol::table &requested )
{
    trade_commit_settlement result;
    for( const auto &field : requested ) {
        if( !field.first.is<std::string>() ) {
            throw std::invalid_argument(
                "services.trade.commit settlement keys must be strings" );
        }
        const std::string name = field.first.as<std::string>();
        if( name != "strategy" && name != "currency" ) {
            throw std::invalid_argument(
                "services.trade.commit settlement received unknown field '" +
                name + "'" );
        }
    }
    const sol::object raw_strategy =
        requested.raw_get<sol::object>( "strategy" );
    const sol::object raw_currency =
        requested.raw_get<sol::object>( "currency" );
    if( !raw_strategy.is<std::string>() || !raw_currency.is<std::string>() ) {
        throw std::invalid_argument(
            "services.trade.commit settlement requires strategy and currency" );
    }
    result.settlement_strategy = raw_strategy.as<std::string>();
    result.currency = raw_currency.as<std::string>();
    return result;
}

std::optional<game_handle_error> bind_allowance_offer(
    Character &seller, Character &buyer, const game_handle &item_handle,
    const std::string &direction, const std::int64_t quantity,
    const game_handle_runtime &runtime, const std::size_t world_generation,
    double &price )
{
    npc *provider = seller.as_npc();
    if( provider == nullptr || buyer.world() == nullptr ||
        buyer.world()->primary_avatar() == nullptr ||
        &buyer != &buyer.world()->u() ) {
        return game_handle_error{
            "unsupported_participants", "npc_allowance requires an NPC seller and the active avatar buyer"
        };
    }
    const auto resolved = item_handle.resolve_item( runtime, world_generation );
    if( !resolved ) {
        return resolved.error;
    }
    item &entry = *resolved.value;
    const std::int64_t whole_quantity = entry.count_by_charges() ? entry.charges : 1;
    if( direction != "seller_to_buyer" || quantity != whole_quantity ) {
        return game_handle_error{
            "unsupported_lines", "npc_allowance requires one whole offered item moving to the buyer"
        };
    }
    std::vector<item_pricing> offers = npc_trading::init_selling( *provider );
    for( item_pricing &offer : offers ) {
        if( offer.loc.get_item() == &entry ) {
            if( !std::isfinite( offer.price ) ) {
                return game_handle_error{ "invalid_price", "The native selling offer price is not finite" };
            }
            price = offer.price;
            return std::nullopt;
        }
    }
    return game_handle_error{ "offer_unavailable", "The exact item is no longer offered by this NPC" };
}

} // namespace cata::lua_platform::trade_detail

#endif // CATA_ENABLE_LUA_PLATFORM
