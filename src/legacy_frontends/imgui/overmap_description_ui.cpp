#include "domains/systems/overmapbuffer.h"

#include <string>

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/line.h"
#include "domains/systems/mod_manager.h"
#include "domains/worldgen/omdata.h"
#include "legacy_frontends/output.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"

void overmapbuffer::display_description_at( const tripoint_abs_sm &where, bool draw_origin )
{
    const oter_id oter = ter( project_to<coords::omt>( where ) );
    om_vision_level vision = seen( project_to<coords::omt>( where ) );
    nc_color ter_color = oter->get_color( vision );
    std::string ter_name = colorize( oter->get_name( vision ), ter_color );

    auto draw_origin_line = [this, &draw_origin, &oter]() {
        if( !draw_origin ) {
            return;
        }
        const ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() :
                ( g != nullptr ? &g->runtime() : nullptr );
        const mod_manager *const mman = ( wr != nullptr && wr->worlds() != nullptr ) ?
                                        &wr->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( oter->get_type_id()->src, mman );
        if( !origin.empty() ) {
            ImGui::NewLine();
            cataimgui::TextColoredParagraph( c_light_gray, origin );
        }
    };

    if( oter->blends_adjacent( vision ) ) {
        oter_vision::blended_omt blended = oter_vision::get_blended_omt_info(
                                               *this, project_to<coords::omt>( where ), vision );
        ter_color = blended.color;
        ter_name = colorize( blended.name, ter_color );
    }

    if( where.z() != 0 ) {
        cataimgui::TextColoredParagraph( ter_color, ter_name );
        draw_origin_line();
        return;
    }

    const city_reference closest_cref = closest_known_city( where );

    if( !closest_cref ) {
        cataimgui::TextColoredParagraph( ter_color, ter_name );
        draw_origin_line();
        return;
    }

    const struct city &closest_city = *closest_cref.city;
    const std::string closest_city_name = colorize( closest_city.name, c_yellow );
    const direction dir = direction_from( closest_cref.abs_sm_pos, where );
    const std::string dir_name = colorize( direction_name( dir ), c_light_gray );

    const int sm_size = 2 * closest_cref.city->size;
    const int sm_dist = closest_cref.distance;

    //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
    std::string format_string = pgettext( "terrain description", "%1$s %2$s from %3$s" );
    if( sm_dist <= 3 * sm_size / 4 ) {
        if( sm_size >= 16 ) {
            // The city is big enough to be split in districts.
            if( sm_dist <= sm_size / 4 ) {
                //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
                format_string = pgettext( "terrain description", "%1$s in central %3$s" );
            } else {
                //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
                format_string = pgettext( "terrain description", "%1$s in %2$s %3$s" );
            }
        } else {
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s in %3$s" );
        }
    } else if( sm_dist <= sm_size ) {
        if( sm_size >= 8 ) {
            // The city is big enough to have outskirts.
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s on the %2$s outskirts of %3$s" );
        } else {
            //~ First parameter is a terrain name, second parameter is a direction, and third parameter is a city name.
            format_string = pgettext( "terrain description", "%1$s in %3$s" );
        }
    }

    cataimgui::TextColoredParagraph( ter_color, string_format( format_string, ter_name, dir_name,
            closest_city_name ) );
    draw_origin_line();
}
