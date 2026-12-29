#include <string>
#include <vector>

#include "cata_catch.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/fault.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_location.h"
#include "domains/map/clzones.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{

const fault_id fault_spearhead_bent_socket( "fault_spearhead_bent_socket" );
const itype_id itype_motor( "motor" );
const itype_id itype_qt_spear_steel( "qt_spear_steel" );
const itype_id itype_welding_kit( "welding_kit" );

const ccb::protocol::ChoiceOption *find_option( const ccb::protocol::ChoiceSpec &spec,
        const std::string &id )
{
    for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
        if( opt.id == id ) {
            return &opt;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE( "mend_item_choice_options_include_fault_and_repair_descriptions",
           "[choice_descriptions][repair][mend]" )
{
    clear_avatar();
    clear_map_without_vision();
    Character &you = get_player_character();
    REQUIRE( you.world() != nullptr );

    SECTION( "fault_fix_options_expose_requirements_and_skill_status" ) {
        item spear( itype_qt_spear_steel );
        REQUIRE( ccb::domains::items::set_fault(
                     spear, fault_spearhead_bent_socket, false, nullptr, true ) );
        REQUIRE_FALSE( fault_spearhead_bent_socket->get_fixes().empty() );
        REQUIRE( you.wield( spear ) );
        item_location target = you.get_wielded_item();
        REQUIRE( target );

        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind( *you.world(), &session );
        ccb::domains::character::mend_item( you, item_location( target ), true );

        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "character::mend_item" );
        REQUIRE_FALSE( spec.options.empty() );
        for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
            CHECK( opt.enabled );
            CHECK_FALSE( opt.description.empty() );
            CHECK( opt.description.find( "Time required:" ) != std::string::npos );
            CHECK( opt.description.find( "Skills:" ) != std::string::npos );
            CHECK( opt.description.find( "Removes fault:" ) != std::string::npos );
        }
    }

    SECTION( "repair_tool_options_expose_chances_materials_and_unavailability" ) {
        map &here = get_map();
        const tripoint_bub_ms pos = you.pos_bub();
        item motor( itype_motor );
        ccb::domains::items::force_set_damage( motor, 2000 );
        item &placed_motor = here.add_item( pos, motor );
        item_location target( map_cursor( here, pos ), &placed_motor );
        REQUIRE( target );
        item welder( itype_welding_kit );
        here.add_item( pos, welder );
        you.invalidate_crafting_inventory();

        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind( *you.world(), &session );
        ccb::domains::character::mend_item( you, item_location( target ), true );

        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "character::mend_item" );
        const ccb::protocol::ChoiceOption *opt = find_option( spec, "welding_kit" );
        REQUIRE( opt != nullptr );
        CHECK( opt->enabled );
        CHECK( opt->description.find( "Repair ordinary damage" ) != std::string::npos );
        CHECK( opt->description.find( "Skill:" ) != std::string::npos );
        CHECK( opt->description.find( "Success chance:" ) != std::string::npos );
        CHECK( opt->description.find( "Repair materials:" ) != std::string::npos );
        CHECK( opt->description.find( "currently unavailable" ) != std::string::npos );
    }
}

TEST_CASE( "zone_type_and_smoker_choice_options_include_descriptions", "[choice_descriptions]" )
{
    clear_avatar();
    clear_map_without_vision();
    Character &you = get_player_character();
    REQUIRE( you.world() != nullptr );

    SECTION( "zone_query_type_includes_descriptions" ) {
        REQUIRE( you.world()->zones() != nullptr );
        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind( *you.world(), &session );
        you.world()->zones()->query_type( false );

        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "clzones::query_type" );
        REQUIRE_FALSE( spec.options.empty() );
        bool saw_desc = false;
        for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
            if( !opt.description.empty() ) {
                saw_desc = true;
            }
        }
        CHECK( saw_desc );
    }

    SECTION( "smoker_options_include_descriptions" ) {
        const tripoint_bub_ms rack_pos = you.pos_bub() + tripoint::east;
        get_map().furn_set( rack_pos, furn_id( "f_smoking_rack" ) );

        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind( *you.world(), &session );
        iexamine::smoker_options( you, rack_pos );

        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "iexamine::smoker" );
        const ccb::protocol::ChoiceOption *light = find_option( spec, "light" );
        const ccb::protocol::ChoiceOption *load_food = find_option( spec, "load_food" );
        const ccb::protocol::ChoiceOption *load_fuel = find_option( spec, "load_fuel" );
        REQUIRE( light != nullptr );
        REQUIRE( load_food != nullptr );
        REQUIRE( load_fuel != nullptr );
        CHECK_FALSE( light->description.empty() );
        CHECK_FALSE( load_food->description.empty() );
        CHECK_FALSE( load_fuel->description.empty() );
    }
}
