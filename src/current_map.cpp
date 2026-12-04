#include <memory>
#include <stdexcept>

#include "current_map.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "map.h"
#include "sim/world/world_runtime.h"

current_map::current_map( map &initial ) : current( &initial ), base( &initial )
{
}

void current_map::set( map *new_map )
{
    base = new_map;
    if( !top ) {
        current = base;
    }
}

map &current_map::get()
{
    if( !current ) {
        throw std::logic_error( "Map context has no selected map" );
    }
    return *current;
}

map &ccb::sim::WorldRuntime::current_map() const
{
    if( services_.active_map == nullptr ) {
        throw std::logic_error( "WorldRuntime has no active_map context" );
    }
    return services_.active_map->get();
}

// STEP3-LEGACY-WRAPPER
current_map &swap_map::active_context()
{
    if( !g ) {
        throw std::logic_error( "No active game map context" );
    }
    return g->sim_world().current_map;
}

swap_map::swap_map( map &new_map ) : swap_map( *new_map.world()->active_map_context(), new_map )
{
}

swap_map::swap_map( current_map &context, map &new_map ) :
    owner( context.lifetime.reference_to( &context ) ), target( &new_map ), previous( context.top )
{
    if( previous ) {
        previous->next = this;
    }
    context.top = this;
    context.current = target;
}

swap_map::~swap_map()
{
    if( current_map *context = owner.get() ) {
        if( previous ) {
            previous->next = next;
        }
        if( next ) {
            next->previous = previous;
        } else {
            context->top = previous;
            context->current = previous ? previous->target : context->base;
        }
    }
}

