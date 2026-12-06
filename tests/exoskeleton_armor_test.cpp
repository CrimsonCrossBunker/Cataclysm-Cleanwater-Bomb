#include <initializer_list>
#include <string>
#include <vector>

#include "cata_catch.h"
#include "item.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/items/item_armor_ops.h"

TEST_CASE( "exoskeleton_reinforcement_preserves_plate_protection",
           "[item][armor][exoskeleton_reinforcement]" )
{
    const std::string weight = GENERATE( "light", "medium", "heavy" );
    const std::string part = GENERATE( "head", "torso", "arm", "leg" );
    const std::string id = "combat_exoskeleton_armor_" + part + "_" + weight;
    const item original{ itype_id( id ) };
    const item reinforced{ itype_id( id + "_reinforced" ) };
    const std::vector<sub_bodypart_id> covered = ccb::domains::items::get_covered_sub_body_parts( original );
    REQUIRE_FALSE( covered.empty() );

    bool improved_protection = false;
    for( const sub_bodypart_id &bp : covered ) {
        for( const char *damage : {
                 "bash", "cut", "bullet"
             } ) {
            // Compare the same impact on the same body part, including plate gaps.
            // Adding chainmail must not reduce the protection of the original plate.
            for( int roll = 0; roll <= 100; ++roll ) {
                CAPTURE( id, bp, damage, roll );
                const float before = ccb::domains::items::resist( original,  damage_type_id( damage ), false, bp, roll );
                const float after = ccb::domains::items::resist( reinforced,  damage_type_id( damage ), false, bp, roll );
                CHECK( after >= before );
                improved_protection |= after > before;
            }
        }
    }
    CHECK( improved_protection );
}
