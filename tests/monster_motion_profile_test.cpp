#include <chrono>

#include "cata_catch.h"
#include "domains/creatures/monster_motion_profile.h"

TEST_CASE( "monster_motion_profile_nested_scopes_restore_owner", "[monster][profiling]" )
{
    namespace p = monster_motion_profile;
    p::frame *active = nullptr;
    REQUIRE( active == nullptr );
    {
        p::scope disabled( active, p::stage::plan_setup );
        p::increment( active, p::counter::ratings );
    }
    {
        p::frame frame( active );
        const auto start = std::chrono::steady_clock::now();
        {
            p::scope outer( active, p::stage::move_commit );
            {
                p::scope inner( active, p::stage::push );
                p::scope recursive( active, p::stage::push );
                p::increment( active, p::counter::ratings );
            }
            outer.next( p::stage::step );
            {
                p::frame nested( active );
                p::scope other( active, p::stage::plan_setup );
                CHECK( active == &nested );
            }
            CHECK( active == &frame );
        }
        const auto elapsed = std::chrono::steady_clock::now() - start;
        std::chrono::steady_clock::duration charged{};
        for( const auto &sample : frame.samples ) {
            charged += sample.elapsed;
        }
        CHECK( charged <= elapsed );
        CHECK( frame.samples[static_cast<std::size_t>( p::stage::push )].calls == 2 );
        CHECK( frame.samples[static_cast<std::size_t>( p::stage::step )].calls == 1 );
        CHECK( frame.samples[static_cast<std::size_t>( p::stage::plan_setup )].calls == 0 );
        CHECK( frame.counters[static_cast<std::size_t>( p::counter::ratings )] == 1 );
        CHECK( frame.top == nullptr );
    }
    CHECK( active == nullptr );
}
