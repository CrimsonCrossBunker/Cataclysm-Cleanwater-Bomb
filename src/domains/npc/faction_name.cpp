#include "domains/npc/faction.h"

#include <string>

#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/north_america.h"
#include "sim/world/world_runtime.h"

std::string faction::get_name() const
{
    static const faction_id church( "gods_community" );
    const ccb::sim::WorldRuntime *const wr = world();
    if( id != church || !north_america::active( wr ) ) {
        return faction_template::get_name();
    }
    if( wr != nullptr && wr->overmaps() != nullptr ) {
        overmapbuffer &omb = *wr->overmaps();
        for( const auto &member : members ) {
            const auto person = omb.find_npc( member.first );
            if( !person || person->get_faction_id() != church ) {
                continue;
            }
            const std::string region = north_america::jurisdiction_name_at( person->pos_abs().xy() );
            if( !region.empty() ) {
                return string_format( _( "%s Church Community" ), region );
            }
        }
    }
    return _( "Regional Church Community" );
}
