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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/mutation.h"
#include "domains/character/pimpl.h"
#include "domains/game/world_ops.h"
#include "domains/items/inventory.h"
#include "domains/items/visitable.h"
#include "domains/systems/event.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/profession.h"
#include "domains/systems/scenario.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

static const profession_id profession_baseball_player( "baseball_player" );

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

TEST_CASE( "clear_chargen_transient_state_discards_chargen_logs_and_events",
           "[character][chargen][regression]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    ccb::sim::WorldRuntime *const wr = u.world();
    REQUIRE( wr != nullptr );
    ccb::domains::game::clear_chargen_transient_state( *wr );
    REQUIRE( ccb::sim::messages::size( wr ) == 0 );
    REQUIRE( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    REQUIRE( wr->memorial()->dump().empty() );

    ccb::domains::character::toggle_trait_deps( u, trait_TAIL_FLUFFY );
    REQUIRE( u.has_trait( trait_TAIL_FLUFFY ) );
    ccb::domains::character::toggle_trait_deps( u, trait_TAIL_FLUFFY );
    REQUIRE_FALSE( u.has_trait( trait_TAIL_FLUFFY ) );

    CHECK( ccb::sim::messages::size( wr ) > 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() > 0 );

    ccb::domains::character::toggle_trait_deps( u, trait_ALBINO );
    REQUIRE( u.has_trait( trait_ALBINO ) );

    ccb::domains::game::clear_chargen_transient_state( *wr );
    CHECK( ccb::sim::messages::size( wr ) == 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    CHECK( wr->memorial()->dump().empty() );
    CHECK( u.has_trait( trait_ALBINO ) );
    CHECK_FALSE( u.has_trait( trait_TAIL_FLUFFY ) );
}

TEST_CASE( "isolated_preview_avatar_does_not_leak_world_messages_or_events",
           "[character][chargen][regression]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    ccb::sim::WorldRuntime *const wr = u.world();
    REQUIRE( wr != nullptr );
    ccb::domains::game::clear_chargen_transient_state( *wr );

    ccb::sim::WorldRuntimeServices preview_services;
    preview_services.options = wr->options();
    ccb::sim::WorldRuntime preview_world( preview_services );
    preview_world.transient_state().chargen_outfit_gender = true;
    avatar preview;
    preview.bind_world( &preview_world );
    preview.set_gender( true, false );
    preview.set_body();
    preview.identity().prof = &profession_baseball_player.obj();
    preview.set_mutation( trait_TAIL_FLUFFY );
    ccb::domains::character::recalc_hp( preview );
    ccb::domains::character::add_profession_items( preview, false );

    CHECK( preview.has_trait( trait_TAIL_FLUFFY ) );
    CHECK( preview.is_armed() );
    CHECK( ccb::sim::messages::size( wr ) == 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    CHECK( wr->memorial()->dump().empty() );
}
