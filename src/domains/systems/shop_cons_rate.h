#pragma once
#ifndef CATA_SRC_SHOP_CONS_RATE_H
#define CATA_SRC_SHOP_CONS_RATE_H

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/generic_factory.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class JsonObject;
class JsonValue;
class item;
class npc;
class Character;
struct const_dialogue;

namespace cata::lua_platform
{
class content_transaction;

using shop_condition_predicate = std::function<bool( const item *, const npc &, const Character & )>;

namespace detail
{
shop_condition_predicate read_ordered_shop_condition( const JsonObject &jo,
        std::string_view policy, std::string_view selector_kind, std::string_view selector_id );
} // namespace detail
} // namespace cata::lua_platform


constexpr char const *SHOPKEEPER_CONSUMPTION_RATES = "shopkeeper_consumption_rates";
constexpr char const *SHOPKEEPER_BLACKLIST = "shopkeeper_blacklist";
constexpr char const *SHOPKEEPER_WHITELIST = "shopkeeper_whitelist";

struct icg_entry {
    itype_id itype;
    item_category_id category;
    item_group_id item_group;
    translation message;

    std::function<bool( const_dialogue const & )> condition;
    cata::lua_platform::shop_condition_predicate platform_condition;

    bool operator==( icg_entry const &rhs ) const;
    bool matches( item const &it, npc const &beta ) const;
    // The legacy overload keeps its native player/avatar semantics.  Platform
    // trade supplies the exact other Character through this overload.
    bool matches( item const &it, npc const &beta,
                  const Character &counterparty ) const;
};

class icg_entry_reader : public generic_typed_reader<icg_entry_reader>
{
    public:
        static icg_entry _part_get_next( JsonObject const &jo );
        static icg_entry get_next( JsonValue &jv );
};

struct shopkeeper_cons_rate_entry: public icg_entry {
    int rate = 0;

    shopkeeper_cons_rate_entry() = default;
    explicit shopkeeper_cons_rate_entry( icg_entry const &rhs ) : icg_entry( rhs ), rate( 0 ) {}

    bool operator==( shopkeeper_cons_rate_entry const &rhs ) const;
};

struct shopkeeper_cons_rates {
    shopkeeper_cons_rates_id id;
    friend class cata::lua_platform::content_transaction;
    bool was_loaded = false;

    int default_rate = -1;
    units::money junk_threshold = 1_cent;
    std::vector<shopkeeper_cons_rate_entry> rates;

    shopkeeper_cons_rates() = default;

    static void reset();
    static const std::vector<shopkeeper_cons_rates> &get_all();
    static void load_rate( const JsonObject &jo, std::string const &src );
    static void finalize_all();
    static void check_all();
    void load( const JsonObject &jo, std::string_view src );
    void check() const;

    int get_rate( item const &it, npc const &beta ) const;
    bool matches( item const &it, npc const &beta ) const;
};

struct shopkeeper_blacklist {
    shopkeeper_blacklist_id id;
    friend class cata::lua_platform::content_transaction;
    bool was_loaded = false;

    std::vector<icg_entry> entries;

    static void reset();
    static const std::vector<shopkeeper_blacklist> &get_all();
    static void load_blacklist( const JsonObject &jo, std::string const &src );
    static void finalize_all();
    void load( const JsonObject &jo, std::string_view src );
    icg_entry const *matches( item const &it, npc const &beta ) const;
    icg_entry const *matches( item const &it, npc const &beta,
                              const Character &counterparty ) const;
};

struct shopkeeper_whitelist {
    shopkeeper_whitelist_id id;
    friend class cata::lua_platform::content_transaction;
    bool was_loaded = false;

    std::vector<icg_entry> entries;
    translation message;
    icg_entry lua_match;
    std::string lua_mod_id;
    std::string lua_predicate;

    static void reset();
    static const std::vector<shopkeeper_whitelist> &get_all();
    static void load_whitelist( const JsonObject &jo, std::string const &src );
    static void finalize_all();
    void load( const JsonObject &jo, std::string_view src );
    icg_entry const *matches( item const &it, npc const &beta ) const;
    icg_entry const *matches( item const &it, npc const &beta,
                              const Character &counterparty ) const;
};

#endif // CATA_SRC_SHOP_CONS_RATE_H
