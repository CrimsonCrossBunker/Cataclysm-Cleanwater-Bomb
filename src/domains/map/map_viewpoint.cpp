#include "domains/map/map_viewpoint.h"

#include <algorithm>

#include "domains/systems/cached_options.h"
#include "domains/systems/game_constants.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"

scoped_map_viewpoint::scoped_map_viewpoint( map &here, const Character &observer,
        const tripoint_abs_ms &position, bool standing, int z_range ) : here( here ),
    context( here.get_context_reference() ), previous( here.cache_state().viewpoint_ )
{
    if( here.inbounds( position ) ) {
        here.cache_state().viewpoint_ = map_viewpoint{ observer.getID(), observer.pos_abs(), position, standing,
                                         z_range < 0 ? fov_3d_z_range : std::clamp( z_range, 0, OVERMAP_DEPTH + OVERMAP_HEIGHT ) };
        here.invalidate_visibility_cache();
        here.set_seen_cache_dirty( here.get_bub( position ) );
    }
}

scoped_map_viewpoint::~scoped_map_viewpoint()
{
    if( !context ) {
        return;
    }
    if( here.cache_state().viewpoint_ && here.inbounds( here.cache_state().viewpoint_->position ) ) {
        here.set_seen_cache_dirty( here.get_bub( here.cache_state().viewpoint_->position ) );
    }
    here.cache_state().viewpoint_ = previous;
    here.invalidate_visibility_cache();
}

const map_viewpoint *map::viewpoint_for( const Creature &observer ) const
{
    const Character *who = observer.as_character();
    // A network update or callback may move/replace the real actor while a view
    // is open. Never overwrite that state or reuse the old observation origin.
    return cache_state_.viewpoint_ && who && who->getID() == cache_state_.viewpoint_->observer &&
           observer.pos_abs() == cache_state_.viewpoint_->origin && inbounds( cache_state_.viewpoint_->position ) ?
           &*cache_state_.viewpoint_ : nullptr;
}

tripoint_bub_ms ccb::domains::maps::observer_position( const map &map_self,  const Creature &observer )
{
    const auto *view = map_self.viewpoint_for( observer );
    return view ? map_self.get_bub( view->position ) : observer.pos_bub( map_self );
}

std::optional<map_viewpoint> ccb::domains::maps::observer_viewpoint( const map &map_self,  const Creature &observer )
{
    const auto *view = map_self.viewpoint_for( observer );
    return view ? std::make_optional( *view ) : std::nullopt;
}

bool ccb::domains::maps::observer_standing( const map &map_self,  const Character &observer )
{
    const auto *view = map_self.viewpoint_for( observer );
    return view && view->standing;
}

int ccb::domains::maps::observer_z_range( const map &map_self,  const Creature &observer )
{
    const auto *view = map_self.viewpoint_for( observer );
    return view ? view->z_range : fov_3d_z_range;
}
