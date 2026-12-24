#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/vehicles/vehicle_sleep.h"
#include "domains/character/player_session_state.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/rng.h"
#include "domains/character/character.h"
static const flag_id json_flag_DIGGABLE( "DIGGABLE" );
static const flag_id json_flag_EASY_DECONSTRUCT( "EASY_DECONSTRUCT" );
static const flag_id json_flag_FLAT( "FLAT" );
static const flag_id json_flag_PHASE_BACK( "PHASE_BACK" );
static const flag_id json_flag_PLOWABLE( "PLOWABLE" );


// End of 3D vehicle

void map::set( const tripoint_bub_ms &p, const ter_id &new_terrain, const furn_id &new_furniture )
{
    furn_set( p, new_furniture );
    ter_set( p, new_terrain );
}


std::string map::name( const tripoint_bub_ms &p )
{
    return has_furn( p ) ? furnname( p ) : tername( p );
}


std::string map::disp_name( const tripoint_bub_ms &p )
{
    return string_format( _( "the %s" ), name( p ) );
}


std::string ccb::domains::maps::obstacle_name( map &map_self,  const tripoint_bub_ms &p )
{
    if( const std::optional<vpart_reference> vp = map_self.veh_at( p ).obstacle_at_part() ) {
        return vp->info().name();
    }
    return map_self.name( p );
}


/*
 * Get the terrain integer id. This is -not- a number guaranteed to remain
 * the same across revisions; it is a load order, and can change when mods
 * are loaded or removed. The old t_floor style constants will still work but
 * are -not- guaranteed; if a mod removes t_lava, t_lava will equal t_null;
 * New terrains added to the core game generally do not need this, it's
 * retained for high performance comparisons, save/load, and gradual transition
 * to string terrain.id
 */
ter_id map::ter( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return ter_str_id::NULL_ID().id();
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to process terrain at (%d,%d) of submap of (%d,%d,%d) but the submap is not loaded.  my_MAPSIZE: %d",
                  l.x(), l.y(), p.x(), p.y(), p.z(), grid_view_.mapsize() );
        return ter_str_id::NULL_ID().id();
    }

    return current_submap->get_ter( l );
}


int ccb::domains::maps::get_map_damage( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_map_damage for unloaded submap" );
        return 0;
    }
    return current_submap->get_map_damage( l );
}


bool ccb::domains::maps::has_original_terrain_at( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called has_original_terrain_at for unloaded submap" );
        return false;
    }
    return current_submap->has_original_ter( l );
}


ter_id ccb::domains::maps::get_original_terrain_at( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return ter_id();
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_original_terrain_at for unloaded submap" );
        return ter_id();
    }
    return current_submap->get_original_ter( l );
}


void ccb::domains::maps::set_original_terrain_at( map &map_self,  const tripoint_bub_ms &p,
        const ter_id &t )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->set_original_ter( l, t );
}


void ccb::domains::maps::clear_original_terrain_at( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called clear_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->clear_original_ter( l );
}


void ccb::domains::maps::set_map_damage( map &map_self,  const tripoint_bub_ms &p, int dmg )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_map_damage for unloaded submap" );
        return;
    }
    current_submap->set_map_damage( l, dmg );
}


const terrain_growth_state *ccb::domains::maps::get_terrain_growth( const map &map_self,
        const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms l;
    const submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    return current_submap == nullptr ? nullptr : current_submap->get_terrain_growth( l );
}


void ccb::domains::maps::set_terrain_growth( map &map_self,  const tripoint_bub_ms &p,
        const terrain_growth_state &state )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->set_terrain_growth( l, state );
    }
}


void ccb::domains::maps::clear_terrain_growth( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = map_self.unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->clear_terrain_growth( l );
    }
}


const graded_surface *map::get_surface_grade( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms offset;
    const submap *const sm = unsafe_get_submap_at( p, offset );
    return sm != nullptr ? sm->get_grade( offset ) : nullptr;
}


void map::set_surface_grade( const tripoint_bub_ms &p, graded_surface grade )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms offset;
    if( submap *const sm = unsafe_get_submap_at( p, offset ) ) {
        sm->set_grade( offset, grade );
    }
}


/*
 * Get the results of harvesting this tile's furniture or terrain
 */
const harvest_id &ccb::domains::maps::get_harvest( const map &map_self,
        const tripoint_bub_ms &pos )
{
    const harvest_id &furn_harvest = map_self.furn( pos )->get_harvest( calendar::now(
                                         map_self.world() ), map_self.world() );
    if( !furn_harvest.is_null() ) {
        return furn_harvest;
    }
    const ter_t &ground = map_self.ter( pos ).obj();
    if( ground.fruit_climate &&
        has_local_fruit_climate( map_self.world(), map_self.get_abs( pos ) ) ) {
        if( !ground.has_flag( ter_furn_flag::TFLAG_HARVESTED ) &&
            local_fruit_is_ripe( map_self.world(), *ground.fruit_climate, map_self.get_abs( pos ),
                                 calendar::now( map_self.world() ) ) ) {
            return ground.fruit_climate->harvest;
        }
        return harvest_id::NULL_ID();
    }
    return ground.get_harvest( calendar::now( map_self.world() ), map_self.world() );
}


const std::set<std::string> &ccb::domains::maps::get_harvest_names( const map &map_self,
        const tripoint_bub_ms &pos )
{
    const furn_id &furn_here = map_self.furn( pos );
    if( furn_here->can_examine( map_self, pos ) ) {
        return furn_here->get_harvest_names( calendar::now( map_self.world() ), map_self.world() );
    }
    if( map_self.ter( pos )->fruit_climate ) {
        static const std::set<std::string> unripe;
        const harvest_id &fruit = ccb::domains::maps::get_harvest( map_self,  pos );
        return fruit.is_null() ? unripe : fruit->names();
    }
    return map_self.ter( pos )->get_harvest_names( calendar::now( map_self.world() ),
            map_self.world() );
}


/*
 * Get the terrain transforms_into id (what will the terrain transforms into)
 */
ter_id ccb::domains::maps::get_ter_transforms_into( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.ter( p ).obj().transforms_into.id();
}


/**
 * Examines the tile pos, with character as the "examinator"
 * Casts Character to player because player/NPC split isn't done yet
 */
void ccb::domains::maps::examine( const map &map_self,  Character &you, const tripoint_bub_ms &pos )
{
    const furn_t furn_here = map_self.furn( pos ).obj();
    if( furn_here.can_examine( map_self, pos ) ) {
        furn_here.examine( you, pos );
    } else {
        map_self.ter( pos ).obj().examine( you, pos );
    }
}


bool ccb::domains::maps::is_harvestable( const map &map_self,  const tripoint_bub_ms &pos )
{
    const harvest_id &harvest_here = ccb::domains::maps::get_harvest( map_self,  pos );
    return !harvest_here.is_null() && !harvest_here->empty();
}


namespace
{
template<typename AddWaterFn>
void update_finite_liquid_on_ter_set( submap *current_submap, const point_sm_ms &l,
                                      const ter_t &old_t, const ter_t &new_t,
                                      const ccb::sim::WorldRuntime *world,
                                      AddWaterFn &&add_water )
{
    const bool hidden_finite_source = !new_t.liquid_source_item_id.is_null() &&
                                      new_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                      !new_t.dries_to.is_empty() && !new_t.dries_to.is_null();
    const bool old_hidden_finite_source = !old_t.liquid_source_item_id.is_null() &&
                                          old_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                          !old_t.dries_to.is_empty() && !old_t.dries_to.is_null();
    const bool phase_transition = std::find( old_t.phase_targets.begin(), old_t.phase_targets.end(),
                                  new_t.id ) != old_t.phase_targets.end();
    if( old_hidden_finite_source && !hidden_finite_source && !phase_transition ) {
        // Covering or replacing a finite water surface must not leave hidden
        // water that can reappear later. Freezing is the exception: ice
        // keeps the stored amount for the eventual thaw.
        current_submap->set_finite_liquid( l, 0 );
    }
    if( hidden_finite_source ) {
        // Finite water surfaces keep their amount as hidden map state so the
        // ground item isn't drawn or picked up independently.
        cata::colony<item> &items = current_submap->get_items( l );
        int legacy_charges = 0;
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == new_t.liquid_source_item_id ) {
                legacy_charges += std::max( 0, it->charges );
                it = items.erase( it );
            } else {
                ++it;
            }
        }
        if( !current_submap->has_finite_liquid( l ) ) {
            const int initial = legacy_charges > 0 ?
                                std::min( legacy_charges, new_t.liquid_source_count.second ) :
                                ccb::sim::random::range( world, new_t.liquid_source_count.first,
                                        new_t.liquid_source_count.second );
            current_submap->set_finite_liquid( l, initial );
        }
    } else if( !new_t.liquid_source_item_id.is_null() &&
               new_t.liquid_source_count != std::make_pair( 0, 0 ) ) {
        // Only initialize finite liquid when becoming a finite water surface.
        bool has_liquid = false;
        cata::colony<item> &items = current_submap->get_items( l );
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == new_t.liquid_source_item_id && it->charges > 0 ) {
                has_liquid = true;
                ++it;
            } else if( it->typeId() == new_t.liquid_source_item_id ) {
                it = items.erase( it );
            } else {
                ++it;
            }
        }
        if( !has_liquid ) {
            item water( new_t.liquid_source_item_id, calendar::start_of_cataclysm_for( world ) );
            water.charges = ccb::sim::random::range( world, new_t.liquid_source_count.first,
                            new_t.liquid_source_count.second );
            add_water( std::move( water ) );
        }
    }
}
} // namespace

/*
 * set terrain via string; this works for -any- terrain id
 */
bool map::ter_set( const tripoint_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    if( !inbounds( p ) ) {
        return false;
    }
    if( avoid_creatures && world() != nullptr && world()->creatures() != nullptr ) {
        Creature *c = world()->creatures()->creature_at( get_abs( p ), true );
        if( c ) {
            return false;
        }
    }

    if( !cache_state_.mapgen_in_progress ) {
        if( const submap *const probe_sm = unsafe_get_submap_at( p );
            probe_sm != nullptr && probe_sm->is_deferred_mapgen() ) {
            ccb::domains::maps::materialize_deferred_at_bub( *this, p );
        }
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( tripoint_bub_ms( p ), l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to set terrain at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return true;
    }
    const ter_id &old_id = current_submap->get_ter( l );
    if( old_id == new_terrain ) {
        // Nothing changed
        return false;
    }
    if( !cache_state_.mapgen_in_progress ) {
        // TODO: Consider evaluating whether this is a "meaningful" adjustment instead of just any edit.
        current_submap->player_adjusted_map = true;
    }
    current_submap->set_ter( l, new_terrain );
    current_submap->clear_terrain_growth( l );
    current_submap->set_map_damage( point_sm_ms( l ), 0 );
    // Clear any recorded original terrain when terrain is explicitly set here.
    ccb::domains::maps::clear_original_terrain_at( *this,  p );

    // Set the dirty flags
    const ter_t &old_t = old_id.obj();
    const ter_t &new_t = new_terrain.obj();

    if( current_submap->is_open_air( l ) ) {
        const furn_id &current_furn = current_submap->get_furn( l );
        if( current_furn != furn_str_id::NULL_ID() &&
            !current_furn->has_flag( ter_furn_flag::TFLAG_ALLOW_ON_OPEN_AIR ) ) {
            debugmsg( "Setting terrain %s at %s where furniture is %s.  Terrain is_open_air\n"
                      "If this is intentional, set the ALLOW_ON_OPEN_AIR flag on the furniture",
                      new_terrain.id().str(), p.to_string(), current_furn.id().str() );
        }
    }

    const trap_id placed_trap = current_submap->get_trap( l );
    ccb::internal::map_split::visit_tile_views( *this, p, [&]( map & view,
    const tripoint_bub_ms & local ) {
        ccb::domains::maps::refresh_terrain_cache( view,  local, old_t, new_t, placed_trap );
    } );
    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        ccb::domains::maps::support_dirty( *this,  p );
    }
    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
        new_t.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
        new_t.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        if( const optional_vpart_position vp = veh_at( p ) ) {
            ccb::domains::vehicles::sleep::wake_vehicle( *this, vp->vehicle(), true );
        }
    }

    update_finite_liquid_on_ter_set(
        current_submap, l, old_t, new_t, world(),
    [&]( item water ) {
        add_item_impl( p, std::move( water ), 1, true );
    } );

    if( Character *const player_character = world() != nullptr ? world()->primary_avatar() : nullptr ) {
        if( player_character->sees( *this, p ) ) {
            ccb::domains::character::memorize_clear_decoration( *player_character, get_abs( p ), "t_" );
        }
    }

    if( ( old_t.movecost == 0 ) != ( new_t.movecost == 0 ) &&
        world() != nullptr && world()->creatures() != nullptr ) {
        world()->creatures()->invalidate_reachability_cache();
    }
    ccb::domains::maps::support_dirty( *this,  p + tripoint::above );

    return true;
}


void ccb::domains::maps::refresh_terrain_cache( map &map_self,  const tripoint_bub_ms &p,
        const ter_t &old_t,
        const ter_t &new_t, const trap_id &placed_trap )
{
    const trap_id old_trap = old_t.trap == tr_null ? placed_trap : old_t.trap;
    const trap_id new_trap = new_t.trap == tr_null ? placed_trap : new_t.trap;
    if( old_trap != new_trap ) {
        ccb::domains::maps::refresh_trap_cache( map_self,  p, old_trap, new_trap );
    }
    if( !old_t.emissions.empty() || !new_t.emissions.empty() ) {
        ccb::internal::map_split::update_tile_index( map_self.indices().field_ter_locs, p,
                !new_t.emissions.empty() );
    }
    if( old_t.transparent != new_t.transparent ||
        old_t.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) != new_t.has_flag(
            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
        map_self.set_transparency_cache_dirty( p );
        map_self.set_seen_cache_dirty( p );
    }

    if( old_t.light_emitted != new_t.light_emitted ||
        old_t.light_color != new_t.light_color ) {
        ccb::domains::maps::set_lightmap_cache_dirty( map_self,  p.z() );
    }

    if( old_t.has_flag( ter_furn_flag::TFLAG_INDOORS ) != new_t.has_flag(
            ter_furn_flag::TFLAG_INDOORS ) ) {
        map_self.set_outside_cache_dirty( p.z() );
    }

    const auto has_floor_gap = []( const ter_t & ter ) {
        return ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
               ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ||
               ter.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ||
               ter.has_flag( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR );
    };
    if( has_floor_gap( new_t ) != has_floor_gap( old_t ) ) {
        map_self.set_floor_cache_dirty( p.z() );
        map_self.set_seen_cache_dirty( p );
    }

    ccb::domains::maps::invalidate_max_populated_zlev( map_self,  p.z() );
    ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  p, true );
    ccb::domains::maps::memory_cache_ter_set_dirty( map_self,  p, true );
    if( old_t.connect_groups != new_t.connect_groups ||
        old_t.connect_to_groups != new_t.connect_to_groups ||
        old_t.rotate_to_groups != new_t.rotate_to_groups ) {
        for( const point &dir : four_cardinal_directions ) {
            const tripoint_bub_ms np = p + dir;
            if( map_self.inbounds( np ) ) {
                ccb::domains::maps::memory_cache_ter_set_dirty( map_self, np, true );
            }
        }
    }
    map_self.set_pathfinding_cache_dirty( p );
    map_self.set_draw_points_cache_dirty();
}


void ccb::domains::maps::kill_creature( map &map_self,  const tripoint_bub_ms &p,
                                        bool remove_corpse )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    Creature *tmp_critter = creatures != nullptr ? creatures->creature_at( map_self.get_abs( p ),
                            true ) : nullptr;
    if( tmp_critter != nullptr ) {
        const ccb::sim::WorldRuntime *const rt = tmp_critter->world() != nullptr ? tmp_critter->world() :
                map_self.world();
        const bool controlled = rt != nullptr && rt->controls() != nullptr ?
                                rt->controls()->controlled( *tmp_critter ) :
                                ( rt != nullptr && rt->primary_avatar() == tmp_critter );
        if( !controlled ) {
            if( remove_corpse ) {
                tmp_critter->suppress_corpse_and_death_message();
            }
            tmp_critter->die( ( &map_self ), nullptr );
        }
    }
}


std::string map::tername( const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().name();
}


std::string ccb::domains::maps::features( const map &map_self,  const tripoint_bub_ms &p )
{
    std::string result;
    const auto add = [&]( const std::string & text ) {
        if( !result.empty() ) {
            result += " ";
        }
        result += text;
    };
    const auto add_if = [&]( const bool cond, const std::string & text ) {
        if( cond ) {
            add( text );
        }
    };
    // This is used in an info window that is 46 characters wide, and is expected
    // to take up one line.  So, make sure it does that.
    // FIXME: can't control length of localized text.
    add_if( ccb::domains::maps::is_bashable( map_self,  p ), _( "Smashable." ) );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ), json_flag_DIGGABLE->name() );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_PLOWABLE, p ), json_flag_PLOWABLE->name() );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_PHASE_BACK, p ), json_flag_PHASE_BACK->name() );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_ROUGH, p ), _( "Rough." ) );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_UNSTABLE, p ), _( "Unstable." ) );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_SHARP, p ), _( "Sharp." ) );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_FLAT, p ), json_flag_FLAT->name() );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_EASY_DECONSTRUCT, p ),
            json_flag_EASY_DECONSTRUCT->name() );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_MOUNTABLE, p ), _( "Mountable." ) );
    add_if( map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
            map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ||
            map_self.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD, p ), _( "Flammable." ) );
    return result;
}


void ccb::domains::maps::translate( map &map_self,  const ter_id &from, const ter_id &to )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s",
                  from.obj().name(),
                  from.obj().name() );
        return;
    }
    for( const tripoint_bub_ms &p : map_self.points_on_zlevel() ) {
        if( map_self.ter( p ) == from ) {
            map_self.ter_set( p, to );
        }
    }
}


//This function performs the translate function within a given radius of the player.
void ccb::domains::maps::translate_radius( map &map_self,  const ter_id &from, const ter_id &to,
        float radi,
        const tripoint_bub_ms &p,
        const bool same_submap, const bool toggle_between )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s", from.obj().name(), to.obj().name() );
        return;
    }

    const tripoint_abs_omt abs_omt_p = coords::project_to<coords::omt>( map_self.get_abs( p ) );
    for( const tripoint_bub_ms &t : map_self.points_on_zlevel() ) {
        const tripoint_abs_omt abs_omt_t = coords::project_to<coords::omt>( map_self.get_abs( t ) );
        const float radiX = trig_dist( p, t );
        if( map_self.ter( t ) == from ) {
            // within distance, and either no submap limitation or same overmap coords.
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                map_self.ter_set( t, to );
            }
        } else if( toggle_between && map_self.ter( t ) == to ) {
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                map_self.ter_set( t, from );
            }
        }
    }
}


// NOLINTNEXTLINE(readability-make-member-function-const)
void map::transform_radius( const ter_furn_transform_id &transform, int radi,
                            const tripoint_abs_ms &p )
{
    if( !inbounds( p - point( radi, radi ) ) || !inbounds( p + point( radi, radi ) ) ) {
        debugmsg( "transform_radius called for area out of bounds" );
    }
    tripoint_bub_ms const loc = get_bub( p );
    for( tripoint_bub_ms const &t : points_in_radius( loc, radi, 0 ) ) {
        if( trig_dist( loc, t ) <= radi ) {
            transform->transform( *this, t );
        }
    }
}


void map::transform_line( const ter_furn_transform_id &transform, const tripoint_abs_ms &first,
                          const tripoint_abs_ms &second )
{
    if( !inbounds( first ) || !inbounds( second ) ) {
        debugmsg( "transform_line called for line out of bounds" );
    }
    for( const tripoint_abs_ms &t : line_to( first, second ) ) {
        transform->transform( *this, get_bub( t ) );
    }
}
