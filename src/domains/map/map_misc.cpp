#include "map_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/game/world_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );


bool Character::check_open_door_schizo_hallucination() const
{
    return ( ( world() != nullptr && world()->controls() != nullptr ) ?
             world()->controls()->controlled( *this ) : has_native_player_control() ) &&
           ccb::domains::character::schizo_symptoms( *this, 50 );
}

bool Character::allow_vehicle_door_open_theft( vehicle &veh ) const
{
    return veh.handle_potential_theft( *this );
}

bool map::open_door( Creature const &u, const tripoint_bub_ms &p, const bool inside,
                     const bool check_only )
{
    if( u.has_effect( effect_incorporeal ) || ccb::domains::maps::impassable_field_at( *this,  p ) ||
        u.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        return false;
    }

    const ter_t &ter = this->ter( p ).obj();
    const furn_t &furn = this->furn( p ).obj();
    if( ter.open ) {
        if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
            return false;
        }

        if( !check_only ) {
            sounds::sound( world(), p, 6, sounds::sound_t::movement, _( "swish" ), true,
                           "open_door", ter.id.str() );
            ter_set( p, ter.open );

            if( u.check_open_door_schizo_hallucination() &&
                !ter.has_flag( ter_furn_flag::TFLAG_TRANSPARENT ) ) {
                tripoint_bub_ms mp = p + point_rel_ms( -2 * u.pos_bub().xy().raw() ) + tripoint_rel_ms{ 2 * p.x(), 2 * p.y(), p.z() };
                if( world() != nullptr ) {
                    ccb::domains::game::spawn_hallucination( *world(), mp );
                }
            }
        }

        return true;
    } else if( furn.open ) {
        if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
            return false;
        }

        if( !check_only ) {
            sounds::sound( world(), p, 6, sounds::sound_t::movement, _( "swish" ), true,
                           "open_door", furn.id.str() );
            furn_set( p, furn.open );
        }

        return true;
    } else if( const optional_vpart_position vp = veh_at( p ) ) {
        const optional_vpart_position creature_veh = veh_at( u.pos_bub() );
        const bool creature_outside = !creature_veh.has_value() ||
                                      &creature_veh->vehicle() != &veh_at( p )->vehicle();

        const int openable = ccb::domains::vehicles::interaction::next_part_to_open( vp->vehicle(),
                             vp->part_index(), creature_outside, false );
        if( openable >= 0 ) {
            if( !check_only ) {
                if( !u.allow_vehicle_door_open_theft( vp->vehicle() ) ) {
                    return false;
                }
                ccb::domains::vehicles::interaction::open_all_at( vp->vehicle(),  *this, openable );
            }

            return true;
        }

        return false;
    }

    return false;
}


bool map::close_door( const tripoint_bub_ms &p, const bool inside, const bool check_only )
{
    if( has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) && !inside ) {
        return false;
    }

    const ter_t &ter = this->ter( p ).obj();
    const furn_t &furn = this->furn( p ).obj();
    if( ter.close && !furn.id ) {
        if( !check_only ) {
            sounds::sound( world(), p, 10, sounds::sound_t::movement, _( "swish" ), true,
                           "close_door", ter.id.str() );
            ter_set( p, ter.close );
        }
        return true;
    } else if( furn.close ) {
        if( !check_only ) {
            sounds::sound( world(), p, 10, sounds::sound_t::movement, _( "swish" ), true,
                           "close_door", furn.id.str() );
            furn_set( p, furn.close );
        }
        return true;
    }
    return false;
}


std::string map::get_signage( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return "";
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return std::string();
    }

    return current_submap->get_signage( l );
}


void map::set_signage( const tripoint_bub_ms &p, const std::string &message )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried set signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->set_signage( l, message );
}


void ccb::domains::maps::delete_signage( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to delete signage at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->delete_signage( l );
}


int ccb::domains::maps::get_radiation( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get radiation at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return 0;
    }

    return current_submap->get_radiation( l );
}


void ccb::domains::maps::set_radiation( map &map_self,  const tripoint_bub_ms &p, const int value )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set radiation at (%d,%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    current_submap->set_radiation( l, value );
}


void ccb::domains::maps::adjust_radiation( map &map_self,  const tripoint_bub_ms &p,
        const int delta )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to adjust radiation at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    int current_radiation = current_submap->get_radiation( l );
    current_submap->set_radiation( l, current_radiation + delta );
}


units::temperature_delta ccb::domains::maps::get_temperature_mod( const map &map_self,
        const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return units::from_kelvin_delta( 0 );
    }

    const submap *const current_submap = map_self.unsafe_get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get temperature at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(),
                  p.z() );
        return units::from_kelvin_delta( 0 );
    }

    return current_submap->get_temperature_mod();
}


void ccb::domains::maps::set_temperature_mod( map &map_self,  const tripoint_bub_ms &p,
        units::temperature_delta new_temperature_mod )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    submap *const current_submap = map_self.unsafe_get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set temperature at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(),
                  p.z() );
        return;
    }

    current_submap->set_temperature_mod( new_temperature_mod );
}


computer *map::computer_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return nullptr;
    }

    point_sm_ms l;
    submap *const sm = unsafe_get_submap_at( p, l );
    if( sm == nullptr ) {
        debugmsg( "Tried to get computer at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return nullptr;
    }
    return sm->get_computer( l );
}


void ccb::domains::maps::remove_submap_camp( map &map_self,  const tripoint_bub_ms &p )
{
    submap *const current_submap = map_self.get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove camp at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        return;
    }
    current_submap->camp.reset();
}


basecamp ccb::domains::maps::hoist_submap_camp( map &map_self,  const tripoint_bub_ms &p )
{
    submap *const current_submap = map_self.get_submap_at( p );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to hoist camp at (%d,%d,%d) but the submap is not loaded", p.x(), p.y(), p.z() );
        return basecamp();
    }
    basecamp *pcamp = current_submap->camp.get();
    if( pcamp == nullptr ) {
        return basecamp();
    }
    basecamp hoisted = *pcamp;
    if( hoisted.world() == nullptr ) {
        hoisted.bind_world( map_self.world() );
    }
    return hoisted;
}


void map::add_camp( const tripoint_abs_omt &omt_pos, const std::string &name, bool need_validate )
{
    ccb::sim::WorldRuntime *const rt = world();
    basecamp temp_camp = basecamp( name, omt_pos, rt );
    if( rt != nullptr && rt->overmaps() != nullptr ) {
        rt->overmaps()->add_camp( temp_camp );
    }
    if( rt != nullptr && rt->primary_character() != nullptr ) {
        rt->primary_character()->identity().camps.insert( omt_pos );
    }
    // Mapgen-spawned camps never need or want to validate, since they'll always be on newly generated OMTs
    if( need_validate && rt != nullptr ) {
        ccb::domains::game::validate_camps( *rt );
    }
}


void ccb::domains::maps::update_submaps_with_active_items( map &map_self )
{
    std::move( map_self.indices().submaps_with_active_items_dirty.begin(),
               map_self.indices().submaps_with_active_items_dirty.end(),
               std::inserter( map_self.indices().submaps_with_active_items,
                              map_self.indices().submaps_with_active_items.begin() ) );
    map_self.indices().submaps_with_active_items_dirty.clear();
}


void map::set_graffiti( const tripoint_bub_ms &p, const std::string &contents )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    current_submap->set_graffiti( l, contents );
    set_draw_points_cache_dirty();
}


void map::delete_graffiti( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to delete graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }
    current_submap->delete_graffiti( l );
    set_draw_points_cache_dirty();
}


const std::string &ccb::domains::maps::graffiti_at( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        static const std::string empty_string;
        return empty_string;
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        static const std::string empty_string;
        return empty_string;
    }
    return current_submap->get_graffiti( l );
}


bool ccb::domains::maps::has_graffiti_at( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get graffiti at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return false;
    }
    return current_submap->has_graffiti( l );
}

void ccb::domains::maps::set_radiation( map &map_self, const point_bub_ms &p, const int value )
{
    set_radiation( map_self, tripoint_bub_ms( p, map_self.get_abs_sub().z() ), value );
}

void ccb::domains::maps::adjust_radiation( map &map_self, const point_bub_ms &p, const int delta )
{
    adjust_radiation( map_self, tripoint_bub_ms( p, map_self.get_abs_sub().z() ), delta );
}

void ccb::domains::maps::set_temperature_mod( map &map_self, const point_bub_ms &p,
        units::temperature_delta new_temperature_mod )
{
    set_temperature_mod( map_self, tripoint_bub_ms( p, map_self.get_abs_sub().z() ),
                         new_temperature_mod );
}
