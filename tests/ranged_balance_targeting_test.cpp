#include <map>
#include <optional>
#include <vector>

#include "cata_catch.h"
#include "domains/character/anatomy.h"
#include "ranged_balance_targeting_helpers.h"

static constexpr float fudge_factor = ranged_targeting_fudge_factor;

TEST_CASE( "targeting_graph_linear_distribution", "[targeting_graph][random]" )
{
    // Represents a typical circle target with  N+1 equally spaced rings
    // The center circle is twice as wide as any ring
    // All chances assume hit selection is totally random
    // As a line:
    // 00->1->2->3->..->N
    // For N = 1:
    // 66% chance to hit center (0), 33% to hit 1
    // For N = 2:
    // 50% to hit center (0), 25% to hit 1, 25% to hit 2
    struct circle_target {
        static int connection( const int &i ) {
            if( i == 0 ) {
                return 0;
            }
            return i - 1;
        }

        static double weight( const int &i ) {
            if( i == 0 ) {
                return 2;
            }
            return 1;
        }
    };

    std::vector<int> parts = { 0, 1, 2 };
    targeting_graph<int, circle_target> graph;
    graph.generate( 0, parts );

    std::map<int, float> hits;
    SECTION( "With random hits, hit probability is evenly split between rings (with center counting as double" ) {
        hits = ranged_hit_distribution( graph );

        // Check that we're within 2.5% of the expected distribution for simple targets
        CHECK( hits[0] == Approx( 0.5 ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 0.25 ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 0.25 ).margin( fudge_factor ) );
    }

    SECTION( "With a perfectly accurate hit, only the center is hit" ) {
        hits = ranged_hit_distribution( graph, std::optional<float>( 0.0f ) );
        REQUIRE( hits[0] == 1.0f );
        CHECK( hits[1] == 0.0f );
        CHECK( hits[2] == 0.0f );
    }

    SECTION( "With the least accurate hit, only the end is hit" ) {
        hits = ranged_hit_distribution( graph, std::optional<float>( 1.0f ) );
        REQUIRE( hits[2] == 1.0f );
        CHECK( hits[0] == 0.0f );
        CHECK( hits[1] == 0.0f );
    }

    SECTION( "With a middling hit, only the middle ring is hit" ) {
        hits = ranged_hit_distribution( graph, std::optional<float>( 0.6f ) );
        REQUIRE( hits[1] == 1.0f );
        CHECK( hits[0] == 0.0f );
        CHECK( hits[2] == 0.0f );
    }
}

TEST_CASE( "targeting_graph_simple_limb_distribution", "[targeting_graph][random]" )
{
    // A target with a center and N equally sized limbs connecting to it
    // All chances assume hit selection is totally random
    // Hit chance:
    // 0 -> 1 || 2 || .. || N
    // For N = 1:
    // 50% to hit center (0), 50% to hit 1
    // For N = 2:
    // 50% to hit center (0), 25% to hit 1, 25% to hit 2
    struct center_target {
        static int connection( const int & ) {
            return 0;
        }

        static double weight( const int & ) {
            return 1;
        }
    };

    SECTION( "With two options, and no hits hitting center, hits are equally split" ) {
        std::vector<int> parts = { 0, 1, 2 };
        targeting_graph<int, center_target> graph;
        graph.generate( 0, parts );

        std::map<int, float> hits = ranged_hit_distribution( graph, std::optional<float>( 0.9f ) );

        // Check that we're within 2.5% of the expected distribution for simple targets
        // Nothing should hit the center, the hit is too inaccurate for that
        REQUIRE( hits[0] == 0.0f );
        // And as these two are of equal weight, hits between them should be equally likely
        CHECK( hits[1] == Approx( 0.50 ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 0.50 ).margin( fudge_factor ) );
    }

    SECTION( "With entirely random hits, the center is hit 50% of the time, and the remainder of hits are split equally" ) {
        std::vector<int> parts = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
        targeting_graph<int, center_target> graph;
        graph.generate( 0, parts );
        std::map<int, float> hits = ranged_hit_distribution( graph );

        CHECK( hits[0] == Approx( 0.50 ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[3] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[5] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[6] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[7] == Approx( 0.0625 ).margin( fudge_factor ) );
        CHECK( hits[8] == Approx( 0.0625 ).margin( fudge_factor ) );
    }
}

TEST_CASE( "targeting_graph_complex_linear_distribution", "[targeting_graph][random]" )
{
    // A target with a center and N limbs connecting to it
    // N cannot be more than 9
    // For 9 limbs, with random hits the percent chance of each limb being hit is the weight
    // if the center is not hit.
    struct linear_target {
        static int connection( const int &i ) {
            if( i == 0 ) {
                return 0;
            }
            return i - 1;
        }

        static double weight( const int &i ) {
            switch( i ) {
                // *INDENT-OFF*
                case 0: return 10;
                case 1: return 40;
                case 2: return 8;
                case 3: return 9;
                case 4: return 2;
                case 6: return 10;
                case 5: return 1;
                case 7: return 10;
                case 8: return 4;
                case 9: return 6;
                // *INDENT-ON*
            }
            return 0;
        }
    };

    SECTION( "With random hits on a small target, hits follow weights" ) {
        std::vector<int> parts = { 0, 1, 2 };
        targeting_graph<int, linear_target> graph;
        graph.generate( 0, parts );

        std::map<int, float> hits = ranged_hit_distribution( graph );

        // 10 / 58
        CHECK( hits[0] == Approx( 10.0f / 58.0f ).margin( fudge_factor ) );
        // 40 / 58
        CHECK( hits[1] == Approx( 40.0f / 58.0f ).margin( fudge_factor ) );
        // 8 / 58
        CHECK( hits[2] == Approx( 8.0f / 58.0f ).margin( fudge_factor ) );
    }

    SECTION( "With a complete target, hits are split by weight" ) {
        std::vector<int> parts = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        targeting_graph<int, linear_target> graph;
        graph.generate( 0, parts );
        std::map<int, float> hits = ranged_hit_distribution( graph );

        CHECK( hits[0] == Approx( 0.10 ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 0.40 ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 0.08 ).margin( fudge_factor ) );
        CHECK( hits[3] == Approx( 0.09 ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 0.02 ).margin( fudge_factor ) );
        CHECK( hits[5] == Approx( 0.01 ).margin( fudge_factor ) );
        CHECK( hits[6] == Approx( 0.10 ).margin( fudge_factor ) );
        CHECK( hits[7] == Approx( 0.10 ).margin( fudge_factor ) );
        CHECK( hits[8] == Approx( 0.04 ).margin( fudge_factor ) );
        CHECK( hits[9] == Approx( 0.06 ).margin( fudge_factor ) );
    }
}

TEST_CASE( "targeting_graph_complex_limb_distribution", "[targeting_graph][random]" )
{
    // A target with a center and N limbs connecting to it
    // N cannot be more than 9
    // For 9 limbs, with random hits the percent chance of each limb being hit is the weight
    // if the center is not hit.
    struct center_target {
        static int connection( const int & ) {
            return 0;
        }

        static double weight( const int &i ) {
            switch( i ) {
                // *INDENT-OFF*
                case 0: return 10;
                case 1: return 40;
                case 2: return 8;
                case 3: return 9;
                case 4: return 7;
                case 7: return 10;
                case 5: return 3;
                case 6: return 10;
                case 8: return 8;
                case 9: return 5;
                // *INDENT-ON*
            }
            return 0;
        }
    };

    SECTION( "With two options, and no hits hitting center, hits follow weights" ) {
        std::vector<int> parts = { 0, 1, 2 };
        targeting_graph<int, center_target> graph;
        graph.generate( 0, parts );

        std::map<int, float> hits = ranged_hit_distribution( graph, std::optional<float>( 0.9f ) );

        // Nothing should hit the center, the hit is too inaccurate for that
        REQUIRE( hits[0] == 0.0f );
        // Weight 40 / 48
        CHECK( hits[1] == Approx( 5.0f / 6.0f ).margin( fudge_factor ) );
        // Weight 8 / 48
        CHECK( hits[2] == Approx( 1.0f / 6.0f ).margin( fudge_factor ) );
    }

    SECTION( "With all limbs, and no hits to center, hits are split by weight among limbs" ) {
        std::vector<int> parts = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        targeting_graph<int, center_target> graph;
        graph.generate( 0, parts );
        std::map<int, float> hits = ranged_hit_distribution( graph, std::optional<float>( 1.0f ) );

        REQUIRE( hits[0] == 0.0f );
        CHECK( hits[1] == Approx( 0.40 ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 0.08 ).margin( fudge_factor ) );
        CHECK( hits[3] == Approx( 0.09 ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 0.07 ).margin( fudge_factor ) );
        CHECK( hits[5] == Approx( 0.03 ).margin( fudge_factor ) );
        CHECK( hits[6] == Approx( 0.10 ).margin( fudge_factor ) );
        CHECK( hits[7] == Approx( 0.10 ).margin( fudge_factor ) );
        CHECK( hits[8] == Approx( 0.08 ).margin( fudge_factor ) );
        CHECK( hits[9] == Approx( 0.05 ).margin( fudge_factor ) );
    }

    SECTION( "With random hits, hits are split by weight among limbs and weight down branches" ) {
        // Weights 10, 40, 7, 3
        std::vector<int> parts = { 0, 1, 4, 5 };
        targeting_graph<int, center_target> graph;
        graph.generate( 0, parts );
        std::map<int, float> hits = ranged_hit_distribution( graph );

        /* Hit distribution expectations:
         * 80% of the time, the path chosen includes 1 -> 40 / 50
         * 14% of the time, the path chosen includes 4 ->  7 / 50
         *  6% of the time, the path chosen includes 5 ->  3 / 50
         *
         * When the path includes 1:
         * 20% of the time, 0 will be hit -> 10 / 50
         * 80% of the time, 1 will be hit -> 40 / 50
         *
         * When the path includes 4:
         * 59% of the time, 0 will be hit -> 10 / 17
         * 41% of the time, 4 will be hit ->  7 / 17
         *
         * When the path includes 5:
         * 77% of the time, 0 will be hit -> 10 / 13
         * 23% of the time, 5 will be hit ->  3 / 13
         *
         * In total:
         * 1 will be hit 80% * 80% = 64% of the time
         * 4 will be hit 41% * 14% = 5.7% of the time
         * 5 will be hit 23% * 6%  = 1.4% of the time
         * 0 will be hit 100% - 64% - 5.7% - 1.4% = 28.9% of the time
         */
        CHECK( hits[0] == Approx( 0.289 ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 0.640 ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 0.057 ).margin( fudge_factor ) );
        CHECK( hits[5] == Approx( 0.014 ).margin( fudge_factor ) );
    }
}
