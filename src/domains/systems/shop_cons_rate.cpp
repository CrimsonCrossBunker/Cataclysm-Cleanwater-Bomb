#include "domains/character/character.h"
#include "domains/systems/string_id.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include "sim/scripting/domain_script_port.h"
#include <algorithm>

#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/npc/npc.h"
#include "domains/systems/shop_cons_rate.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_thermal_ops.h"

namespace
{

generic_factory<shopkeeper_cons_rates> shop_cons_rate_factory( SHOPKEEPER_CONSUMPTION_RATES );
generic_factory<shopkeeper_blacklist> shop_blacklist_factory( SHOPKEEPER_BLACKLIST );
generic_factory<shopkeeper_whitelist> shop_whitelist_factory( SHOPKEEPER_WHITELIST );

} // namespace

bool icg_entry::operator==( icg_entry const &rhs ) const
{
    return itype == rhs.itype && category == rhs.category && item_group == rhs.item_group;
}

bool icg_entry::matches( item const &it, npc const &beta ) const
{
    const ccb::sim::WorldRuntime *const wr = beta.world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    return matches( it, beta, wr->u() );
}

bool icg_entry::matches( item const &it, npc const &beta,
                         const Character &counterparty ) const
{
    const_dialogue temp( get_const_talker_for( counterparty ),
                         get_const_talker_for( beta ) );
    return ( !condition || condition( temp ) ) &&
           ( !platform_condition || platform_condition( &it, beta, counterparty ) ) &&
           ( itype.is_empty() || it.typeId() == itype ) &&
           ( category.is_empty() || ccb::domains::items::get_category_shallow( it ).id == category ) &&
           ( item_group.is_empty() ||
             item_group::group_contains_item( item_group, it.typeId() ) );
}

/** @relates string_id */
template<>
shopkeeper_blacklist const &string_id<shopkeeper_blacklist>::obj() const
{
    return shop_blacklist_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<shopkeeper_blacklist>::is_valid() const
{
    return shop_blacklist_factory.is_valid( *this );
}

void shopkeeper_blacklist::reset()
{
    shop_blacklist_factory.reset();
}

generic_factory<shopkeeper_blacklist> &
ccb::domains::registries::shopkeeper_blacklist_registry()
{
    return shop_blacklist_factory;
}

generic_factory<shopkeeper_whitelist> &
ccb::domains::registries::shopkeeper_whitelist_registry()
{
    return shop_whitelist_factory;
}

generic_factory<shopkeeper_cons_rates> &
ccb::domains::registries::shopkeeper_cons_rates_registry()
{
    return shop_cons_rate_factory;
}

std::vector<shopkeeper_blacklist> const &shopkeeper_blacklist::get_all()
{
    return shop_blacklist_factory.get_all();
}

/** @relates string_id */
template<>
shopkeeper_whitelist const &string_id<shopkeeper_whitelist>::obj() const
{
    return shop_whitelist_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<shopkeeper_whitelist>::is_valid() const
{
    return shop_whitelist_factory.is_valid( *this );
}

void shopkeeper_whitelist::reset()
{
    shop_whitelist_factory.reset();
}

std::vector<shopkeeper_whitelist> const &shopkeeper_whitelist::get_all()
{
    return shop_whitelist_factory.get_all();
}

/** @relates string_id */
template<>
shopkeeper_cons_rates const &string_id<shopkeeper_cons_rates>::obj() const
{
    return shop_cons_rate_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<shopkeeper_cons_rates>::is_valid() const
{
    return shop_cons_rate_factory.is_valid( *this );
}

void shopkeeper_cons_rates::reset()
{
    shop_cons_rate_factory.reset();
}

std::vector<shopkeeper_cons_rates> const &shopkeeper_cons_rates::get_all()
{
    return shop_cons_rate_factory.get_all();
}

void shopkeeper_cons_rates::load_rate( const JsonObject &jo, std::string const &src )
{
    shop_cons_rate_factory.load( jo, src );
}

void shopkeeper_cons_rates::finalize_all()
{
    shop_cons_rate_factory.finalize();
}

void shopkeeper_blacklist::load_blacklist( const JsonObject &jo, std::string const &src )
{
    shop_blacklist_factory.load( jo, src );
}

void shopkeeper_blacklist::finalize_all()
{
    shop_blacklist_factory.finalize();
}

void shopkeeper_whitelist::load_whitelist( const JsonObject &jo, std::string const &src )
{
    shop_whitelist_factory.load( jo, src );
}

void shopkeeper_whitelist::finalize_all()
{
    shop_whitelist_factory.finalize();
}

void shopkeeper_cons_rates::check_all()
{
    shop_cons_rate_factory.check();
}

ccb::sim::scripting::ShopConditionPredicate
ccb::domains::registries::read_ordered_shop_condition( const JsonObject &jo,
        const std::string_view policy, const std::string_view selector_kind,
        const std::string_view selector_id )
{
    const auto marker = jo.get_member_opt( "//ccb_lua_shop_condition" );
    if( !marker ) {
        return {};
    }
    if( marker->has_source_file() ) {
        marker->throw_error( "shop condition metadata is reserved for ordered Lua definitions" );
    }
    const JsonObject binding = marker->get_object();
    return [mod = binding.get_string( "mod" ), owner = binding.get_string( "owner" ),
           handler = binding.get_string( "handler" ), policy = std::string( policy ),
           kind = std::string( selector_kind ), selector = std::string( selector_id )](
               const item *candidate, const npc &shopkeeper, const Character &customer ) {
        const ccb::sim::WorldRuntime *const wr =
            shopkeeper.world() != nullptr ? shopkeeper.world() : customer.world();
        return ccb::sim::scripting::active_domain_script_port( wr ).invoke_shop_condition_handler(
                   mod, owner, policy, kind, selector,
                   handler, candidate, shopkeeper, customer ).value_or( false );
    };
}

icg_entry icg_entry_reader::_part_get_next( JsonObject const &jo )
{
    icg_entry ret;
    optional( jo, false, "item", ret.itype );
    optional( jo, false, "category", ret.category );
    optional( jo, false, "group", ret.item_group );
    optional( jo, false, "message", ret.message );
    if( jo.has_member( "condition" ) ) {
        jo.throw_error_at( "condition", "Shop JSON conditions are retired; use Lua shop condition handlers" );
    }
    const char *kind = !ret.itype.is_empty() ? "item" :
                       !ret.item_group.is_empty() ? "group" :
                       !ret.category.is_empty() ? "category" : "all";
    const std::string &selector = !ret.itype.is_empty() ? ret.itype.str() :
                                  !ret.item_group.is_empty() ? ret.item_group.str() : ret.category.str();
    ret.platform_condition = ccb::domains::registries::read_ordered_shop_condition(
                                 jo, "npc_class_price_rule", kind, selector );
    return ret;
}
icg_entry icg_entry_reader::get_next( JsonValue &jv )
{
    JsonObject jo = jv.get_object();
    icg_entry ret( _part_get_next( jo ) );
    return ret;
}

namespace
{
class shopkeeper_cons_rates_reader : public generic_typed_reader<shopkeeper_cons_rates_reader>
{
    public:
        static shopkeeper_cons_rate_entry get_next( JsonValue &jv ) {
            JsonObject jo = jv.get_object();
            shopkeeper_cons_rate_entry ret( icg_entry_reader::_part_get_next( jo ) );
            mandatory( jo, false, "rate", ret.rate );
            return ret;
        }
};
} // namespace

bool shopkeeper_cons_rate_entry::operator==( shopkeeper_cons_rate_entry const &rhs ) const
{
    return icg_entry::operator==( rhs ) && rate == rhs.rate;
}

void shopkeeper_blacklist::load( JsonObject const &jo, std::string_view/*src*/ )
{
    optional( jo, was_loaded, "entries", entries, icg_entry_reader {} );
}

void shopkeeper_whitelist::load( JsonObject const &jo, std::string_view/*src*/ )
{
    optional( jo, was_loaded, "entries", entries, icg_entry_reader {} );
    optional( jo, was_loaded, "message", message,
              to_translation( "<npcname> will never buy this." ) );
}

void shopkeeper_cons_rates::load( JsonObject const &jo, std::string_view/*src*/ )
{
    optional( jo, was_loaded, "default_rate", default_rate );
    optional( jo, was_loaded, "junk_threshold", junk_threshold, money_reader {}, 1_cent );
    optional( jo, was_loaded, "rates", rates, shopkeeper_cons_rates_reader {} );
}

void shopkeeper_cons_rates::check() const
{
    for( const shopkeeper_cons_rate_entry &rate : rates ) {
        if( !rate.itype.is_empty() &&
            ( !rate.category.is_empty() || !rate.item_group.is_empty() ) ) {
            debugmsg( "category/item_group filters are redundant when itype is specified in %s.",
                      id.c_str() );
        }
        if( rate.itype.is_empty() && rate.category.is_empty() && rate.item_group.is_empty() ) {
            debugmsg( "empty shop rate filter in %s.", id.c_str() );
        }
    }
}

int shopkeeper_cons_rates::get_rate( item const &it, npc const &beta ) const
{
    if( it.type->price_post < junk_threshold ) {
        return -1;
    }
    for( auto rit = rates.crbegin(); rit != rates.crend(); ++rit ) {
        if( rit->matches( it, beta ) ) {
            return rit->rate;
        }
    }
    return default_rate;
}

icg_entry const *shopkeeper_blacklist::matches( item const &it, npc const &beta ) const
{
    auto const el = std::find_if( entries.begin(), entries.end(),
    [&it, &beta]( icg_entry const & rit ) {
        return rit.matches( it, beta );
    } );
    if( el != entries.end() ) {
        return &*el;
    }

    return nullptr;
}

icg_entry const *shopkeeper_blacklist::matches(
    item const &it, npc const &beta, const Character &counterparty ) const
{
    auto const el = std::find_if( entries.begin(), entries.end(),
    [&it, &beta, &counterparty]( icg_entry const & rit ) {
        return rit.matches( it, beta, counterparty );
    } );
    if( el != entries.end() ) {
        return &*el;
    }

    return nullptr;
}

icg_entry const *shopkeeper_whitelist::matches( item const &it, npc const &beta ) const
{
    const ccb::sim::WorldRuntime *const wr = beta.world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    return matches( it, beta, wr->u() );
}

icg_entry const *shopkeeper_whitelist::matches(
    item const &it, npc const &beta, const Character &counterparty ) const
{
    auto const el = std::find_if( entries.begin(), entries.end(),
    [&it, &beta, &counterparty]( icg_entry const & rit ) {
        return rit.matches( it, beta, counterparty );
    } );
    if( el != entries.end() ) {
        return &*el;
    }

    if( !lua_predicate.empty() &&
        ccb::sim::scripting::active_domain_script_port(
            beta.world() != nullptr ? beta.world() : counterparty.world() )
        .invoke_shopkeeper_whitelist_handler(
            lua_mod_id, lua_predicate, it, beta ).value_or( false ) ) {
        return &lua_match;
    }

    return nullptr;
}

bool shopkeeper_cons_rates::matches( item const &it, npc const &beta ) const
{
    return it.type->price_post < junk_threshold ||
           std::any_of( rates.begin(), rates.end(),
    [&it, &beta]( shopkeeper_cons_rate_entry const & rit ) {
        return rit.matches( it, beta );
    } );
}
