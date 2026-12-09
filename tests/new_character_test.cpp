#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/character/mutation.h"
#include "domains/character/pimpl.h"
#include "player_helpers.h"
#include "domains/systems/profession.h"
#include "domains/systems/scenario.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const trait_id trait_ALBINO( "ALBINO" );
static const trait_id trait_ANTIFRUIT( "ANTIFRUIT" );
static const trait_id trait_ANTIJUNK( "ANTIJUNK" );
static const trait_id trait_ANTIWHEAT( "ANTIWHEAT" );
static const trait_id trait_ASTHMA( "ASTHMA" );
static const trait_id trait_CANNIBAL( "CANNIBAL" );
static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_MEATARIAN( "MEATARIAN" );
static const trait_id trait_TAIL_FLUFFY( "TAIL_FLUFFY" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );
static const trait_id trait_WOOLALLERGY( "WOOLALLERGY" );

static std::ostream &operator<<( std::ostream &s, const std::vector<trait_id> &v )
{
    for( const auto &e : v ) {
        s << e.c_str() << " ";
    }
    return s;
}

static std::vector<trait_id> next_subset( const std::vector<trait_id> &set )
{
    // Doing it this way conveniently returns a vector containing solely set[foo] before
    // it returns any other vectors with set[foo] in it
    static unsigned bitset = 0;
    std::vector<trait_id> ret;

    ++bitset;
    // Check each bit position for a match
    for( size_t idx = 0; idx < set.size(); idx++ ) {
        if( bitset & ( 1 << idx ) ) {
            ret.push_back( set[idx] );
        }
    }
    return ret;
}

static bool try_set_traits( const std::vector<trait_id> &traits )
{
    avatar &player_character = get_avatar();
    ccb::domains::character::clear_mutations( player_character );
    ccb::domains::character::add_traits( player_character ); // mandatory prof/scen traits
    std::vector<trait_id> oked_traits;
    for( const trait_id &tr : traits ) {
        if( ccb::domains::character::has_conflicting_trait( player_character,  tr ) ||
            !get_scenario()->traitquery( tr ) ) {
            return false;
        } else if( !player_character.has_trait( tr ) ) {
            oked_traits.push_back( tr );
        }
    }
    ccb::domains::character::set_mutations( player_character,  oked_traits );
    return true;
}

static int get_item_count( const std::set<const item *> &items )
{
    int sum = 0;
    for( const item *it : items ) {
        sum += it->count();
    }
    return sum;
}

namespace
{

struct failure {
    string_id<profession> prof;
    std::vector<trait_id> mut;
    itype_id item_name;
    std::string reason;
};

} // namespace

namespace std
{
template<>
struct less<failure> {
    bool operator()( const failure &lhs, const failure &rhs ) const {
        return lhs.prof < rhs.prof;
    }
};
} // namespace std

TEST_CASE( "Generated_character_with_category_mutations", "[mutation]" )
{
    REQUIRE( !trait_TAIL_FLUFFY.obj().category.empty() );
    avatar &u = get_avatar();
    clear_avatar();
    REQUIRE( u.get_mutations().empty() );
    REQUIRE( ccb::domains::character::get_base_traits( u ).empty() );
    REQUIRE( u.body_state().mutation_category_level.empty() );

    SECTION( "Mutations have category levels" ) {
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( u.has_trait( trait_TAIL_FLUFFY ) );
        CHECK( !u.get_mutations().empty() );
        CHECK( ccb::domains::character::get_base_traits( u ).empty() );
        CHECK( !u.body_state().mutation_category_level.empty() );
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( !u.has_trait( trait_TAIL_FLUFFY ) );
        CHECK( u.get_mutations().empty() );
        CHECK( ccb::domains::character::get_base_traits( u ).empty() );
        CHECK( u.body_state().mutation_category_level.empty() );
    }

    SECTION( "Category mutations can be removed" ) {
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( u.has_trait( trait_TAIL_FLUFFY ) );
        ccb::domains::character::remove_mutation( u,  trait_TAIL_FLUFFY );
        CHECK( !u.has_trait( trait_TAIL_FLUFFY ) );
    }
}

TEST_CASE( "cannibal_not_randomly_selected", " [character] [traits] [random]" )
{
    for( int i = 0; i < 1000; ++i ) {
        trait_id random_trait = ccb::domains::character::random_bad_trait( get_avatar() );
        REQUIRE( random_trait != trait_CANNIBAL );
    }
}
