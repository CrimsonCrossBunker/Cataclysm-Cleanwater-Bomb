#include "legacy_frontends/sdl/map_view_cache_state.h"

#include <limits>

#include "domains/map/map.h"

void map_view_cache_state::observe( map &source, character_id observer )
{
    const uint64_t revision = source.draw_cache_revision();
    const int min_z = source.min_z();
    if( source_.get() != &source || observer_ != observer || revision_ != revision ||
        min_z_ != min_z || revision == std::numeric_limits<uint64_t>::max() ) {
        dirty = true;
        source_ = source.get_context_reference();
        revision_ = revision;
        min_z_ = min_z;
        observer_ = observer;
    }
}
