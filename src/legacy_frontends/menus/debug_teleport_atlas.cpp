#include "domains/systems/debug_menu.h"

#include <optional>
#include <string>

#include "domains/systems/coordinates.h"
#include "domains/systems/display.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/north_america_elevation.h"
#include "game.h"
#include "legacy_frontends/input/pending_teleport.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/output_ui.h"

namespace debug_menu
{

bool teleport_to_overmap( tripoint_abs_omt where )
{
    if( north_america::elevation_active( &g->runtime() ) ) {
        const float selected = static_cast<float>(
                                   north_america::altitude_at( &g->runtime(), where ) );
        number_input_popup<float> altitude( 42, selected, _( "Destination elevation (m)" ) );
        altitude.set_step_size( 4.0f, 40.0f );
        altitude.set_description( string_format(
                                      _( "Ground elevation: %.1f m. Travel uses the nearest 4 m level." ),
                                      north_america::altitude_at(
                                          &g->runtime(), tripoint_abs_omt( where.xy(), 0 ) ) ) );
        const float metres = altitude.query();
        if( altitude.cancelled() ) {
            return false;
        }
        const std::optional<tripoint_abs_omt> destination =
            north_america::overmap_at_altitude( &g->runtime(), where.xy(), metres );
        if( !destination ) {
            popup( _( "Choose an elevation between -16384 m and 16384 m." ) );
            return false;
        }
        where = *destination;
    }
    ccb::legacy_frontends::execute_or_queue_overmap_teleport( *g, where, true, true );
    add_msg( _( "You teleport to submap %s." ),
             display::overmap_position_text( &g->runtime(), where ) );
    return true;
}

} // namespace debug_menu
