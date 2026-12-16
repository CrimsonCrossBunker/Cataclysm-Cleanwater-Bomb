#include <algorithm>
#include <string>

#include "domains/character/bodypart.h"
#include "domains/character/wound.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/type_id.h"
#include "widget_test_helpers.h"

using namespace widget_test_helpers;

static const bodypart_str_id body_part_arm_leathery_l( "arm_leathery_l" );
static const trait_id trait_ARMS_BAT( "ARMS_BAT" );
static const widget_id widget_i_bp_LA_hp_graph( "i_bp_LA_hp_graph" );
static const widget_id widget_i_bp_LA_status_sym( "i_bp_LA_status_sym" );
static const widget_id widget_i_bp_RA_status_sym( "i_bp_RA_status_sym" );
static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

TEST_CASE( "mobile_burn_icon_uses_the_limb_shown_by_the_hp_widget", "[widget][thermal_burn]" )
{
    clear_avatar();
    const on_out_of_scope reset_avatar( clear_avatar );
    avatar &ava = get_avatar();
    const bool replaced = GENERATE( false, true );
    const wound_type_id injury = GENERATE( wound_thermal_blister, wound_thermal_burn );
    CAPTURE( replaced, injury.str() );
    if( replaced ) {
        ava.set_mutation( trait_ARMS_BAT );
    }
    REQUIRE( ava.has_part( body_part_arm_l ) == !replaced );
    const bodypart_id arm = replaced ? body_part_arm_leathery_l.id() : body_part_arm_l.id();
    REQUIRE( ava.has_part( arm ) );
    bodypart &part = *ava.get_part( arm );
    part.set_hp_cur( 17 );
    CHECK( widget_i_bp_LA_hp_graph->get_var_value( ava ) == 17 );

    widget left = widget_i_bp_LA_status_sym.obj();
    widget right = widget_i_bp_RA_status_sym.obj();
    const std::string unburned = "▮▮▮▮▮▮";
    CHECK( remove_color_tags( left.layout( ava ) ) == unburned );
    part.add_wound( injury );
    CHECK( remove_color_tags( left.layout( ava ) ) == "▮▮▮▮∞▮" );
    CHECK( remove_color_tags( right.layout( ava ) ) == unburned );

    const auto &body = ava.get_body();
    const auto exact_it = body.find( body_part_arm_l );
    int exact_count = 0;
    if( exact_it != body.end() ) {
        for( const wound &w : exact_it->second.get_wounds() ) {
            if( w.type == wound_thermal_blister || w.type == wound_thermal_burn ) {
                ++exact_count;
            }
        }
    }
    CHECK( exact_count == ( replaced ? 0 : 1 ) );

    part.remove_wound( injury );
    CHECK( remove_color_tags( left.layout( ava ) ) == unburned );
}
