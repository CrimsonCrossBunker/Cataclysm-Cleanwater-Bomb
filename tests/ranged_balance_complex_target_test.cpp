#include <map>
#include <utility>
#include <vector>

#include "cata_catch.h"
#include "domains/character/anatomy.h"
#include "domains/character/bodypart.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "ranged_balance_targeting_helpers.h"

static constexpr float fudge_factor = ranged_targeting_fudge_factor;

TEST_CASE( "targeting_graph_complex_target", "[targeting_graph][random]" )
{

    struct node {
        int val;
        int weight;
        const node *connect = nullptr;

        node() = default;
        node( int a, int b ) : val( a ), weight( b ) {}
        bool operator==( const node &rhs ) const {
            return val == rhs.val;
        }
        bool operator<( const node &rhs ) const {
            return val < rhs.val;
        }
    };

    struct graph_wrapper {
        static node connection( const node &nd ) {
            return *nd.connect;
        }

        static double weight( const node &nd ) {
            return nd.weight;
        }
    };

    /* Test complex construction and hit distribution
     * Here's the complex graph being represented, all connections are one-way and down
     * if an element has no connections, it connects to itself.
     *
     * 1   2    3
     *  \ /    |
     *   4     |
     *    \   /
     *      5
     * 6 7  |
     *  \|  |
     *   8  |  9
     *    \ | /
     *      0
     *
     * 5 is the biggest node
     */
    std::map<int, int> connections = {
        {1, 4},
        {2, 4},
        {3, 5},
        {4, 5},
        {5, 0},
        {6, 8},
        {7, 8},
        {8, 0},
        {9, 0},
        {0, 0}
    };

    SECTION( "Equally weighted nodes" ) {
        std::vector<node> nodes = {
            {0, 1},
            {1, 1},
            {2, 1},
            {3, 1},
            {4, 1},
            {5, 1},
            {6, 1},
            {7, 1},
            {8, 1},
            {9, 1}
        };
        for( node &nd : nodes ) {
            nd.connect = &nodes[connections[nd.val]];
        }

        targeting_graph<node, graph_wrapper> graph;
        graph.generate( nodes[5], nodes );

        std::map<node, float> node_hits = ranged_hit_distribution( graph );
        std::map<int, float> hits;
        for( const std::pair<const node, float> &entry : node_hits ) {
            hits.emplace( entry.first.val, entry.second );
        }

        /* Hit chances:
         * 5 connects to 0, 4, 3
         * 0 connects to 8, 9
         * 8 connects to 6, 7
         * 4 connects to 1, 2
         *
         * Potential paths:
         * 5 0 8 6
         * 5 0 8 7
         * 5 0 9
         * 5 4 1
         * 5 4 2
         * 5 3
         *
         * 1/3 of hits go down the 0 path:
         * 0 8 6
         * 0 8 7
         * 0 9
         * of those, 1/2 go down the 8 path:
         * 8 6
         * 8 7
         * and 1/2 of those go down the 6, 1/2 down the 7
         *
         * of those, 1/2 go down the 9 path
         *
         * 1/3 of hits go down the 4 path:
         * 4 1
         * 4 2
         * of those, 1/2 go down the 1 path, 1/2 go down the 2 path
         *
         * 1/3 of hits go down the 3 path:
         * 3
         *
         * So, we have these paths, with these probabilities of being selected
         * (1/12) 5 0 8 6
         * (1/12) 5 0 8 7
         * (1/ 6) 5 0 9
         * (1/ 6) 5 4 1
         * (1/ 6) 5 4 2
         * (1/ 3) 5 3
         *
         * Each individual element in a path has a 1/(length) chance of being selected
         * So, at the edges:
         * 6 has a 1/4 * 1/12 = 1/48 chance of being selected
         * 7 has a 1/4 * 1/12 = 1/48 chance of being selected
         * 9 has a 1/3 * 1/ 6 = 1/18 chance of being selected
         * 1 has a 1/3 * 1/ 6 = 1/18 chance of being selected
         * 2 has a 1/3 * 1/ 6 = 1/18 chance of being selected
         * 3 has a 1/2 * 1/ 3 = 1/ 6 chance of being selected
         *
         * 8 has a 2 * 1/4 * 1/12 = 1/24 chance of being selected
         * 4 has a 2 * 1/3 * 1/ 6 = 1/ 9 chance of being selected
         *
         * 0 has a 2 * 1/12 * 1/4
         *       + 1 * 1/ 6 * 1/3
         *       = 1/24 + 1/18
         *       = 7/72 chance of being selected
         *
         * 5 has a 2 * 1/12 * 1/4
         *       + 3 * 1/ 6 * 1/3
         *       + 1 * 1/ 3 * 1/2
         *       = 1/24 + 1/6 + 1/6
         *       = 3/8 chance of being selected
         */
        CHECK( hits[6] == Approx( 1.0f / 48.0f ).margin( fudge_factor ) );
        CHECK( hits[7] == Approx( 1.0f / 48.0f ).margin( fudge_factor ) );
        CHECK( hits[9] == Approx( 1.0f / 18.0f ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 1.0f / 18.0f ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 1.0f / 18.0f ).margin( fudge_factor ) );
        CHECK( hits[3] == Approx( 1.0f /  6.0f ).margin( fudge_factor ) );

        CHECK( hits[8] == Approx( 1.0f / 24.0f ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 1.0f /  9.0f ).margin( fudge_factor ) );

        CHECK( hits[0] == Approx( 7.0f / 72.0f ).margin( fudge_factor ) );

        CHECK( hits[5] == Approx( 3.0f /  8.0f ).margin( fudge_factor ) );
    }

    SECTION( "Non-equally weighted nodes" ) {
        std::vector<node> nodes = {
            {0, 12},
            {1, 2},
            {2, 4},
            {3, 8},
            {4, 12},
            {5, 16},
            {6, 1},
            {7, 1},
            {8, 4},
            {9, 1}
        };
        for( node &nd : nodes ) {
            nd.connect = &nodes[connections[nd.val]];
        }

        targeting_graph<node, graph_wrapper> graph;
        graph.generate( nodes[5], nodes );

        std::map<node, float> node_hits = ranged_hit_distribution( graph );
        std::map<int, float> hits;
        for( const std::pair<const node, float> &entry : node_hits ) {
            hits.emplace( entry.first.val, entry.second );
        }

        /* Hit chances:
         * 5 connects to 0, 4, 3
         * 0 connects to 8, 9
         * 8 connects to 6, 7
         * 4 connects to 1, 2
         *
         * Potential paths:
         * 5 0 8 6
         * 5 0 8 7
         * 5 0 9
         * 5 4 1
         * 5 4 2
         * 5 3
         *
         * 12/32 = 3/8 of hits go down the 0 path:
         * 0 8 6
         * 0 8 7
         * 0 9
         * of those 4/5 go down the 8 path:
         * 8 6
         * 8 7
         * then 1/2 of that goes to 6, and the other 1/2 to 7
         * so 1/5 go to 9
         *
         * 12/32 = 3/8 of hits go down the 4 path:
         * 4 1
         * 4 2
         * then 2/6 = 1/3 of that go to 1
         * and  4/6 = 2/3 of that go to 2
         *
         * 8/32 = 1/4 of hits go down the 3 path:
         * 3
         *
         * So, we have these paths, with these probabilities of being selected
         * (3/20) 5 0 8 6 [16 + 12 + 4 + 1 = 33]
         * (3/20) 5 0 8 7 [16 + 12 + 4 + 1 = 33]
         * (3/40) 5 0 9   [16 + 12 + 1     = 29]
         * (1/ 8) 5 4 1   [16 + 12 + 2     = 30]
         * (1/ 4) 5 4 2   [16 + 12 + 4     = 32]
         * (1/ 4) 5 3     [16 +  8         = 24]
         *
         * Each individual element in a path has a weight/(sum of weights) chance of being selected
         * So, at the edges:
         * 6 has a 3/20 * 1/33 = 1/ 220 chance of being selected
         * 7 has a 3/20 * 1/33 = 1/ 220 chance of being selected
         * 9 has a 3/40 * 1/29 = 1/1160 chance of being selected
         * 1 has a 1/ 8 * 2/30 = 1/ 120 chance of being selected
         * 2 has a 1/ 4 * 4/32 = 1/  32 chance of being selected
         * 3 has a 1/ 4 * 8/24 = 1/  12 chance of being selected
         *
         * 8 has a 2 * 3/20 *  4/33 = 2 / 55 chance of being selected
         * 4 has a 1 * 1/ 8 * 12/30
         *       + 1 * 1/ 4 * 12/32 = 23/160 chance of being selected
         *
         * 0 has a 2 * 3/20 * 12/33
         *       + 1 * 3/40 * 12/29
         *       = 447 / 3190 chance of being selected
         *
         * 5 has a 2 * 3/20 * 16/33
         *       + 1 * 3/40 * 16/29
         *       + 1 * 1/ 8 * 16/30
         *       + 1 * 1/ 4 * 16/32
         *       + 1 * 1/ 4 * 16/24
         *       = 20869/38280 chance of being selected
         */
        CHECK( hits[6] == Approx( 1.0f /  220.0f ).margin( fudge_factor ) );
        CHECK( hits[7] == Approx( 1.0f /  220.0f ).margin( fudge_factor ) );
        CHECK( hits[9] == Approx( 1.0f / 1160.0f ).margin( fudge_factor ) );
        CHECK( hits[1] == Approx( 1.0f /  120.0f ).margin( fudge_factor ) );
        CHECK( hits[2] == Approx( 1.0f /   32.0f ).margin( fudge_factor ) );
        CHECK( hits[3] == Approx( 1.0f /   12.0f ).margin( fudge_factor ) );

        CHECK( hits[8] == Approx( 2.0f /  55.0f ).margin( fudge_factor ) );
        CHECK( hits[4] == Approx( 23.0f / 160.0f ).margin( fudge_factor ) );

        CHECK( hits[0] == Approx( 447.0f / 3190.0f ).margin( fudge_factor ) );

        CHECK( hits[5] == Approx( 20869.0f / 38280.0f ).margin( fudge_factor ) );
    }
}

// Mostly just a targeting graph test, but under a layer of indirection
TEST_CASE( "Default_anatomy_body_part_hit_chances", "[targeting_graph][anatomy][random]" )
{
    anatomy_id tested( "human_anatomy" );
    std::map<bodypart_id, float> hits;
    // This is the fewest number of iterations to get values that are relatively close to expected
    // But it does make this test a little slow (few seconds)
    const int total_hits = 1000000;
    for( int i = 0; i < total_hits; ++i ) {
        auto it = hits.emplace( tested->select_body_part_projectile_attack( 0, 1, rng_float( 0.0, 1.0 ) ),
                                0.f ).first;
        ++it->second;
    }

    for( std::pair<const bodypart_id, float> &hit : hits ) {
        hit.second /= total_hits;
    }

    /* The body is:
     *
     * h   H     f   F
     * |   |     |   |
     * a   A     l   L
     * \   \     /   /
     *  \   \   /   /
     *   \--- t ---/
     *        |
     *        d
     *       / \
     *      m   e
     *
     * Where
     * h,H = hand_l,r at HS  1.5
     * a,A = arm_l,r  at HS 13
     * f,F = foot_l,r at HS  2
     * l,L = leg_l,r  at HS 13
     * t   = torso    at HS 36
     * d   = head     at HS  4
     * m   = mouth    at HS  0.5
     * e   = eyes     at HS  0.5
     *
     * Number crunching:
     * (13/56) t a h [36 + 13 + 1.5 = 50.5]
     * (13/56) t A H [36 + 13 + 1.5 = 50.5]
     * (13/56) t l f [36 + 13 + 2   = 51  ]
     * (13/56) t L F [36 + 13 + 2   = 51  ]
     * ( 1/28) t d m [36 +  4 + 0.5 = 40.5]
     * ( 1/28) t d e [36 +  4 + 0.5 = 40.5]
     *
     * h,H = 13/56 *  1.5/50.5 =  39/5656
     * f,F = 13/56 *  2  /51   =  13/1428
     * a,A = 13/56 * 13  /50.5 = 169/2828
     * l,L = 13/56 * 13  /51   = 169/2856
     * m   =  1/28 *  0.5/40.5 =   1/2268
     * e   =  1/28 *  0.5/40.5 =   1/2268
     * d   =  1/14 *  4  /40.5 =   4/ 567
     * t   = 2 * 13/56 * 36/50.5
     *     + 2 * 13/56 * 36/51
     *     + 2 *  1/28 * 36/40.5
     *     =                     78121/108171
     *
     * For:
     * hands:  0.69%
     * feet :  0.91%
     * arms :  5.98%
     * legs :  5.92%
     * mouth:  0.04%
     * eyes :  0.04%
     * head :  0.71%
     * torso: 72.22%
     */

    CHECK( hits.at( body_part_eyes ) == Approx( 1.0f / 2268.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_head ) == Approx( 4.0f / 567.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_mouth ) == Approx( 1.0f / 2268.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_torso ) == Approx( 78121.0f / 108171.0f ).margin( fudge_factor ) );
    CHECK( hits.at( body_part_arm_l ) == Approx( 169.0f / 2828.0f ).margin( fudge_factor ) );
    CHECK( hits.at( body_part_arm_r ) == Approx( 169.0f / 2828.0f ).margin( fudge_factor ) );
    CHECK( hits.at( body_part_hand_l ) == Approx( 39.0f / 5656.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_hand_r ) == Approx( 39.0f / 5656.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_leg_l ) == Approx( 169.0f / 2856.0f ).margin( fudge_factor ) );
    CHECK( hits.at( body_part_leg_r ) == Approx( 169.0f / 2856.0f ).margin( fudge_factor ) );
    CHECK( hits.at( body_part_foot_l ) == Approx( 13.0f / 1428.0f ).margin( fudge_factor / 10 ) );
    CHECK( hits.at( body_part_foot_r ) == Approx( 13.0f / 1428.0f ).margin( fudge_factor / 10 ) );
}
