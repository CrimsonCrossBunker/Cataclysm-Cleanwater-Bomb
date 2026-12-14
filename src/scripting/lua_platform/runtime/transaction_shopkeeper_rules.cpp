#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <limits>
#include <set>
#include <stdexcept>
#include <string>

namespace cata::lua_platform
{

using namespace runtime_detail;

void content_transaction::impl::validate_shopkeeper_rules( const runtime &owner_runtime ) const
{
    std::set<std::string> shopkeeper_ids;
    for( const shopkeeper_registration &entry : shopkeeper_rules ) {
        const shopkeeper_blacklist_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "shopkeeper rule" );
        if( !definition.predicate.empty() &&
            ( definition.kind != "whitelist" ||
              owner_runtime.handlers.count( definition.predicate ) == 0 ) ) {
            throw std::runtime_error( "shopkeeper whitelist '" + definition.id +
                                      "' requires a registered predicate handler" );
        }
        if( !shopkeeper_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                      "' has a duplicate registration" );
        }
        if( definition.default_rate < std::numeric_limits<int>::min() ||
            definition.default_rate > std::numeric_limits<int>::max() ||
            definition.junk_threshold_cents < 0 ||
            definition.junk_threshold_cents > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                      "' has an out-of-range consumption rate or junk threshold" );
        }
        for( const shopkeeper_entry_definition_data &rule : definition.entries ) {
            if( rule.rate < std::numeric_limits<int>::min() ||
                rule.rate > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                          "' entry has an out-of-range rate" );
            }
            if( !rule.condition_handler.empty() &&
                owner_runtime.handlers.count( rule.condition_handler ) == 0 ) {
                throw std::runtime_error( "shopkeeper rule '" + definition.id +
                                          "' references missing condition handler '" +
                                          rule.condition_handler + "'" );
            }
        }
    }
}

void content_transaction::impl::fingerprint_shopkeeper_rules( std::uint64_t &state ) const
{
    for( const shopkeeper_registration &entry : shopkeeper_rules ) {
        hash_part( state, "shopkeeper_rule" );
        hash_part( state, operation_name( entry.operation ) );
        const shopkeeper_blacklist_definition_data &value = *entry.definition;
        hash_part( state, value.kind );
        hash_part( state, value.id );
        hash_part( state, value.message );
        hash_part( state, value.predicate );
        hash_part( state, std::to_string( value.default_rate ) );
        hash_part( state, std::to_string( value.junk_threshold_cents ) );
        for( const shopkeeper_entry_definition_data &rule : value.entries ) {
            hash_part( state, rule.item );
            hash_part( state, rule.category );
            hash_part( state, rule.item_group );
            hash_part( state, rule.message );
            hash_part( state, std::to_string( rule.rate ) );
            hash_part( state, rule.condition_handler );
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
