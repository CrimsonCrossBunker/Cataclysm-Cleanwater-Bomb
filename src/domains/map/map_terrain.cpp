#include "map_internal.h"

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


std::string map::obstacle_name( const tripoint_bub_ms &p )
{
    if( const std::optional<vpart_reference> vp = veh_at( p ).obstacle_at_part() ) {
        return vp->info().name();
    }
    return name( p );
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
                  l.x(), l.y(), p.x(), p.y(), p.z(), my_MAPSIZE );
        return ter_str_id::NULL_ID().id();
    }

    return current_submap->get_ter( l );
}


int map::get_map_damage( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return 0;
    }

    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_map_damage for unloaded submap" );
        return 0;
    }
    return current_submap->get_map_damage( l );
}


bool map::has_original_terrain_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called has_original_terrain_at for unloaded submap" );
        return false;
    }
    return current_submap->has_original_ter( l );
}


ter_id map::get_original_terrain_at( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return ter_id();
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called get_original_terrain_at for unloaded submap" );
        return ter_id();
    }
    return current_submap->get_original_ter( l );
}


void map::set_original_terrain_at( const tripoint_bub_ms &p, const ter_id &t )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->set_original_ter( l, t );
}


void map::clear_original_terrain_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called clear_original_terrain_at for unloaded submap" );
        return;
    }
    current_submap->clear_original_ter( l );
}


void map::set_map_damage( const tripoint_bub_ms &p, int dmg )
{
    if( !inbounds( p ) ) {
        return;
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Called set_map_damage for unloaded submap" );
        return;
    }
    current_submap->set_map_damage( l, dmg );
}


const terrain_growth_state *map::get_terrain_growth( const tripoint_bub_ms &p ) const
{
    if( !inbounds( p ) ) {
        return nullptr;
    }
    point_sm_ms l;
    const submap *const current_submap = unsafe_get_submap_at( p, l );
    return current_submap == nullptr ? nullptr : current_submap->get_terrain_growth( l );
}


void map::set_terrain_growth( const tripoint_bub_ms &p, const terrain_growth_state &state )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->set_terrain_growth( l, state );
    }
}


void map::clear_terrain_growth( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return;
    }
    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap != nullptr ) {
        current_submap->clear_terrain_growth( l );
    }
}


/*
 * Get the results of harvesting this tile's furniture or terrain
 */
const harvest_id &map::get_harvest( const tripoint_bub_ms &pos ) const
{
    const harvest_id &furn_harvest = furn( pos )->get_harvest();
    if( !furn_harvest.is_null() ) {
        return furn_harvest;
    }
    const ter_t &ground = ter( pos ).obj();
    if( ground.fruit_climate && has_local_fruit_climate( get_abs( pos ) ) ) {
        if( !ground.has_flag( ter_furn_flag::TFLAG_HARVESTED ) &&
            local_fruit_is_ripe( *ground.fruit_climate, get_abs( pos ), calendar::turn ) ) {
            return ground.fruit_climate->harvest;
        }
        return harvest_id::NULL_ID();
    }
    return ground.get_harvest();
}


const std::set<std::string> &map::get_harvest_names( const tripoint_bub_ms &pos ) const
{
    const furn_id &furn_here = furn( pos );
    if( furn_here->can_examine( pos ) ) {
        return furn_here->get_harvest_names();
    }
    if( ter( pos )->fruit_climate ) {
        static const std::set<std::string> unripe;
        const harvest_id &fruit = get_harvest( pos );
        return fruit.is_null() ? unripe : fruit->names();
    }
    return ter( pos )->get_harvest_names();
}


/*
 * Get the terrain transforms_into id (what will the terrain transforms into)
 */
ter_id map::get_ter_transforms_into( const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().transforms_into.id();
}


/**
 * Examines the tile pos, with character as the "examinator"
 * Casts Character to player because player/NPC split isn't done yet
 */
void map::examine( Character &you, const tripoint_bub_ms &pos ) const
{
    const furn_t furn_here = furn( pos ).obj();
    if( furn_here.can_examine( pos ) ) {
        furn_here.examine( dynamic_cast<Character &>( you ), pos );
    } else {
        ter( pos ).obj().examine( dynamic_cast<Character &>( you ), pos );
    }
}


bool map::is_harvestable( const tripoint_bub_ms &pos ) const
{
    const harvest_id &harvest_here = get_harvest( pos );
    return !harvest_here.is_null() && !harvest_here->empty();
}


/*
 * set terrain via string; this works for -any- terrain id
 */
bool map::ter_set( const tripoint_bub_ms &p, const ter_id &new_terrain, bool avoid_creatures )
{
    if( !inbounds( p ) ) {
        return false;
    }
    if( avoid_creatures ) {
        Creature *c = get_creature_tracker().creature_at( get_abs( p ), true );
        if( c ) {
            return false;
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
    if( !mapgen_in_progress ) {
        // TODO: Consider evaluating whether this is a "meaningful" adjustment instead of just any edit.
        current_submap->player_adjusted_map = true;
    }
    current_submap->set_ter( l, new_terrain );
    current_submap->clear_terrain_growth( l );
    current_submap->set_map_damage( point_sm_ms( l ), 0 );
    // Clear any recorded original terrain when terrain is explicitly set here.
    clear_original_terrain_at( p );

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
    visit_tile_views( p, [&]( map & view, const tripoint_bub_ms & local ) {
        view.refresh_terrain_cache( local, old_t, new_t, placed_trap );
    } );
    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) !=
        old_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        support_dirty( p );
    }

    const bool hidden_finite_source = !new_t.liquid_source_item_id.is_null() &&
                                      new_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                      !new_t.dries_to.is_empty() && !new_t.dries_to.is_null();
    const bool old_hidden_finite_source = !old_t.liquid_source_item_id.is_null() &&
                                          old_t.liquid_source_count != std::make_pair( 0, 0 ) &&
                                          !old_t.dries_to.is_empty() && !old_t.dries_to.is_null();
    const bool phase_transition = std::find( old_t.phase_targets.begin(), old_t.phase_targets.end(),
        new_terrain.id() ) != old_t.phase_targets.end();
    if( old_hidden_finite_source && !hidden_finite_source && !phase_transition ) {
        // Covering or replacing a finite water surface must not leave hidden
        // water that can reappear later.  Freezing is the exception: ice
        // keeps the stored amount for the eventual thaw.
        current_submap->set_finite_liquid( l, 0 );
    }
    if( hidden_finite_source ) {
        // Finite water surfaces keep their amount as hidden map state.  A
        // normal ground item would be drawn over the terrain and could be
        // picked up independently of the connected body of water.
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
                                rng( new_t.liquid_source_count.first, new_t.liquid_source_count.second );
            current_submap->set_finite_liquid( l, initial );
        }
    } else if( !new_t.liquid_source_item_id.is_null() &&
               new_t.liquid_source_count != std::make_pair( 0, 0 ) ) {
        // Only initialize the finite liquid when this tile actually becomes a
        // finite water surface.  Re-setting the same terrain (or thawing back
        // to it) must not refill the tile, otherwise partially drained water
        // would be topped up.  Leftover empty liquid items (charges == 0, e.g.
        // from a tile that dried out) are dropped here so that re-flooding
        // starts from a clean item stack.
        bool has_liquid = false;
        cata::colony<item> &items = current_submap->get_items( l );
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == new_t.liquid_source_item_id ) {
                if( it->charges > 0 ) {
                    has_liquid = true;
                    ++it;
                } else {
                    it = items.erase( it );
                }
            } else {
                ++it;
            }
        }
        if( !has_liquid ) {
            item water( new_t.liquid_source_item_id, calendar::start_of_cataclysm );
            water.charges = rng( new_t.liquid_source_count.first, new_t.liquid_source_count.second );
            // A terrain's own configured finite liquid must actually exist on the tile.
            // Bypass the generic rule that rejects liquid items on SWIMMABLE tiles,
            // otherwise finite water on water surfaces could never be generated.
            add_item_impl( p, std::move( water ), 1, true );
        }
    }

    avatar &player_character = get_avatar();
    if( player_character.sees( *this, p ) ) {
        player_character.memorize_clear_decoration( get_abs( p ), "t_" );
    }

    if( ( old_t.movecost == 0 ) != ( new_t.movecost == 0 ) ) {
        get_creature_tracker().invalidate_reachability_cache();
    }
    support_dirty( p + tripoint::above );

    return true;
}


void map::refresh_terrain_cache( const tripoint_bub_ms &p, const ter_t &old_t,
                                 const ter_t &new_t, const trap_id &placed_trap )
{
    const trap_id old_trap = old_t.trap == tr_null ? placed_trap : old_t.trap;
    const trap_id new_trap = new_t.trap == tr_null ? placed_trap : new_t.trap;
    if( old_trap != new_trap ) {
        refresh_trap_cache( p, old_trap, new_trap );
    }
    if( !old_t.emissions.empty() || !new_t.emissions.empty() ) {
        ccb::internal::map_split::update_tile_index( field_ter_locs, p, !new_t.emissions.empty() );
    }
    if( old_t.transparent != new_t.transparent ||
        old_t.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT ) != new_t.has_flag(
            ter_furn_flag::TFLAG_TRANSLUCENT ) ) {
        set_transparency_cache_dirty( p );
        set_seen_cache_dirty( p );
    }

    if( old_t.light_emitted != new_t.light_emitted ||
        old_t.light_color != new_t.light_color ) {
        set_lightmap_cache_dirty( p.z() );
    }

    if( old_t.has_flag( ter_furn_flag::TFLAG_INDOORS ) != new_t.has_flag(
            ter_furn_flag::TFLAG_INDOORS ) ) {
        set_outside_cache_dirty( p.z() );
    }

    if( new_t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) != old_t.has_flag(
            ter_furn_flag::TFLAG_NO_FLOOR ) ) {
        set_floor_cache_dirty( p.z() );
        set_seen_cache_dirty( p );
    }

    invalidate_max_populated_zlev( p.z() );
    memory_cache_dec_set_dirty( p, true );
    memory_cache_ter_set_dirty( p, true );
    set_pathfinding_cache_dirty( p );
    set_draw_points_cache_dirty();
}


void map::kill_creature( const tripoint_bub_ms &p, bool remove_corpse )
{
    Creature *tmp_critter = get_creature_tracker().creature_at( get_abs( p ), true );
    if( tmp_critter && !tmp_critter->capabilities().requires_prompts ) {
        if( remove_corpse ) {
            if( monster *mon = tmp_critter->as_monster(); mon != nullptr ) {
                mon->death_drops = false;
                mon->no_corpse_quiet = true;

            } else if( npc *npc = tmp_critter->as_npc(); npc != nullptr ) {
                npc->identity().death_drops = false;
                npc->quiet_death = true;
            }
        }
        tmp_critter->die( this, nullptr );
    }
}


std::string map::tername( const tripoint_bub_ms &p ) const
{
    return ter( p ).obj().name();
}


std::string map::features( const tripoint_bub_ms &p ) const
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
    add_if( is_bashable( p ), _( "Smashable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ), json_flag_DIGGABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PLOWABLE, p ), json_flag_PLOWABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PHASE_BACK, p ), json_flag_PHASE_BACK->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_ROUGH, p ), _( "Rough." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_UNSTABLE, p ), _( "Unstable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_SHARP, p ), _( "Sharp." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_FLAT, p ), json_flag_FLAT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_EASY_DECONSTRUCT, p ),
            json_flag_EASY_DECONSTRUCT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_MOUNTABLE, p ), _( "Mountable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
            has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ||
            has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD, p ), _( "Flammable." ) );
    return result;
}


void map::translate( const ter_id &from, const ter_id &to )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s",
                  from.obj().name(),
                  from.obj().name() );
        return;
    }
    for( const tripoint_bub_ms &p : points_on_zlevel() ) {
        if( ter( p ) == from ) {
            ter_set( p, to );
        }
    }
}


//This function performs the translate function within a given radius of the player.
void map::translate_radius( const ter_id &from, const ter_id &to, float radi,
                            const tripoint_bub_ms &p,
                            const bool same_submap, const bool toggle_between )
{
    if( from == to ) {
        debugmsg( "map::translate %s => %s", from.obj().name(), to.obj().name() );
        return;
    }

    const tripoint_abs_omt abs_omt_p = coords::project_to<coords::omt>( get_abs( p ) );
    for( const tripoint_bub_ms &t : points_on_zlevel() ) {
        const tripoint_abs_omt abs_omt_t = coords::project_to<coords::omt>( get_abs( t ) );
        const float radiX = trig_dist( p, t );
        if( ter( t ) == from ) {
            // within distance, and either no submap limitation or same overmap coords.
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                ter_set( t, to );
            }
        } else if( toggle_between && ter( t ) == to ) {
            if( radiX <= radi && ( !same_submap || abs_omt_t == abs_omt_p ) ) {
                ter_set( t, from );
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
