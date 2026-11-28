#include "map_internal.h"
#include "legacy_frontends/input/input.h"
#include "domains/items/item_crafting_ops.h"


// Map stack methods.
map_stack::iterator map_stack::erase( map_stack::const_iterator it )
{
    return myorigin->i_rem( location, it );
}


void map_stack::insert( map &, const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}


void map_stack::insert( const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}


units::volume map_stack::max_volume() const
{
    if( !myorigin->inbounds( location ) ) {
        return 0_ml;
    } else if( myorigin->has_furn( location ) ) {
        return myorigin->furn( location ).obj().max_volume;
    }
    return myorigin->ter( location ).obj().max_volume;
}


// Map class methods.

map::map( int mapsize, bool zlev ) : my_MAPSIZE( mapsize ), my_HALF_MAPSIZE( mapsize / 2 ),
    zlevels( zlev )
{

    if( zlevels ) {
        grid.resize( static_cast<size_t>( my_MAPSIZE ) * my_MAPSIZE * OVERMAP_LAYERS, nullptr );
    } else {
        grid.resize( static_cast<size_t>( my_MAPSIZE ) * my_MAPSIZE, nullptr );
    }

    for( auto &ptr : pathfinding_caches ) {
        ptr = std::make_unique<pathfinding_cache>();
    }

    dbg( D_INFO ) << "map::map(): my_MAPSIZE: " << my_MAPSIZE << " z-levels enabled:" << zlevels;
    traplocs.resize( trap::count() );
}


map::~map()
{
    context_lifetime_.reset();
    if( ( _main_requires_cleanup && !_main_cleanup_override ) ||
        ( _main_cleanup_override && *_main_cleanup_override ) ) {
        map &bubble_map = reality_bubble();

        bubble_map.reset_vehicles_sm_pos();
        bubble_map.rebuild_vehicle_level_caches();
        g->load_npcs();
    }
}

// NOLINTNEXTLINE(performance-noexcept-move-constructor)
map &map::operator=( map && ) = default;


std::list<std::unique_ptr<level_cache>> map::free_cache_pool;


std::unique_ptr<level_cache, map::level_cache_free> map::alloc_cache()
{
    std::unique_ptr<level_cache, level_cache_free> cache;
    if( !free_cache_pool.empty() ) {
        cache.reset( free_cache_pool.front().release() );
        free_cache_pool.pop_front();
        cache->clear();
    } else {
        cache.reset( new level_cache{} );
    }
    return cache;
}


void map::save( const map_simulation_regions *regions )
{
    const int min_z = zlevels ? -OVERMAP_DEPTH : abs_sub.z();
    const int max_z = zlevels ? OVERMAP_HEIGHT : abs_sub.z();
    for( int gridx = 0; gridx < my_MAPSIZE; ++gridx ) {
        for( int gridy = 0; gridy < my_MAPSIZE; ++gridy ) {
            for( int gridz = min_z; gridz <= max_z; ++gridz ) {
                const tripoint_abs_sm absolute = abs_sub.xy() + tripoint_rel_sm( gridx, gridy, gridz );
                if( !regions || regions->owns( *this, absolute ) ) {
                    saven( { gridx, gridy, gridz } );
                }
            }
        }
    }
}


void map::load( const tripoint_abs_sm &w, const bool update_vehicle,
                const bool pump_events, const map_simulation_regions *regions )
{
    context_lifetime_.reset();
    viewpoint_.reset();
    previous_visibility_observer.reset();
    invalidate_visibility_cache();
    map &main_map = get_map();
    // It used to be unsafe to load a map that overlaps with the primary map;
    // Show an info line in tests to help track new errors
    if( test_mode && this != &main_map && main_map.inbounds( project_to<coords::ms>( w ) ) ) {
        DebugLog( D_INFO, DC_ALL )
                << "loading non-main map at " << w.to_string()
                << " which overlaps with main map (abs_sub = " << main_map.abs_sub.to_string() << ")";
    }
    for( auto &traps : traplocs ) {
        traps.clear();
    }
    field_furn_locs.clear();
    field_ter_locs.clear();
    support_cache_dirty.clear();
    submaps_with_active_items.clear();
    submaps_with_active_items_dirty.clear();
    set_abs_sub( w );
    std::fill( grid.begin(), grid.end(), nullptr );
    clear_vehicle_level_caches();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        clear_vehicle_list( z );
    }
    for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
        for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
            loadn( { gridx, gridy }, update_vehicle, regions );
            if( pump_events ) {
                inp_mngr.pump_events();
            }
        }
    }
    rebuild_vehicle_level_caches();

    if( !explosion_handler::explosion_processing_active() ) {
        // actualize after loading all submaps to prevent errors
        // with entities at the edges
        for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
            for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
                const int zmin = zlevels ? -OVERMAP_DEPTH : abs_sub.z();
                const int zmax = zlevels ? OVERMAP_HEIGHT : abs_sub.z();
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    actualize( { gridx, gridy, gridz }, regions );
                    if( pump_events ) {
                        inp_mngr.pump_events();
                    }
                }
            }
        }
    }

    // A view load cannot clear claims made in other active maps.
    if( !ccb::internal::map_split::is_replica_window( *this ) ) {
        reconcile_loaded_items( !regions && this == &get_map()
                                ? reconcile_scope::full_rebuild
                                : reconcile_scope::additive );
    }
}


void map::reconcile_loaded_items( const reconcile_scope scope )
{
    item_wakeup_manager &wakeups = get_item_wakeups();
    craft_reservation_index &index = get_craft_reservations();
    if( scope == reconcile_scope::full_rebuild ) {
        index.clear();
    }

    std::vector<int64_t> seen;
    auto reconcile_one = [&wakeups, &index, &seen]( item_location loc ) {
        item *it = loc.get_item();
        if( it == nullptr ) {
            return;
        }
        if( it->is_craft() ) {
            // On the token as well as the live step: the stale branch keeps the token and
            // clears passive_started_at, and that record still needs cleaning.
            const bool live = ccb::domains::items::get_passive_started_at( *(it) ) != calendar::before_time_starts;
            const int64_t token = ccb::domains::items::peek_reservation_owner_token( *(it) );
            if( live || token != 0 ) {
                // A pre-feature save was stamped before reservations existed, so nothing
                // would ever call acquisition and the step would run unreserved to
                // completion.  The wakeup rebuild below picks up the cursor set here.
                if( live && token == 0 &&
                    ccb::domains::items::get_env_check_at( *(it) ) == calendar::before_time_starts ) {
                    ccb::domains::items::set_env_check_at( *(it),  calendar::turn );
                }
                index.rebuild_for_craft( loc );
                if( ccb::domains::items::peek_reservation_owner_token( *(it) ) != 0 ) {
                    seen.push_back( ccb::domains::items::peek_reservation_owner_token( *(it) ) );
                }
            }
        }
        wakeups.rebuild_for_item( loc );
    };

    auto walk_recursive = [&reconcile_one]( auto & self, item_location loc ) -> void {
        if( !loc || loc.get_item() == nullptr )
        {
            return;
        }
        reconcile_one( loc );
        for( item *child : loc.get_item()->all_items_top() )
        {
            self( self, item_location( loc, child ) );
        }
    };

    // Submaps rather than tiles, and the z range guarded by zlevels: get_nonant drops the z
    // index on a map that does not support z levels, so every level would alias the one the
    // map holds and the walk would repeat itself once per level.
    for( int gridx = 0; gridx < my_MAPSIZE; gridx++ ) {
        for( int gridy = 0; gridy < my_MAPSIZE; gridy++ ) {
            const int zmin = zlevels ? -OVERMAP_DEPTH : abs_sub.z();
            const int zmax = zlevels ? OVERMAP_HEIGHT : abs_sub.z();
            for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                const tripoint_rel_sm grid( gridx, gridy, gridz );
                submap *const sm = get_submap_at_grid( grid );
                if( sm == nullptr ) {
                    continue;
                }
                for( int sx = 0; sx < SEEX; ++sx ) {
                    for( int sy = 0; sy < SEEY; ++sy ) {
                        for( item &it : sm->get_items( { sx, sy } ) ) {
                            const tripoint_bub_ms p( sx + gridx * SEEX,
                                                     sy + gridy * SEEY, gridz );
                            item_location loc( map_cursor( get_abs( p ) ), &it );
                            walk_recursive( walk_recursive, loc );
                        }
                    }
                }
            }
        }
    }

    // Every part that holds items, not only the cargo part a tile resolves to, or a second
    // cargo part at the same mount is never walked.
    for( wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr ) {
            continue;
        }
        for( const vpart_reference &vpr : wv.v->get_all_parts() ) {
            vehicle_part &vp = wv.v->part( vpr.part_index() );
            for( item &it : wv.v->get_items( vp ) ) {
                item_location loc( vehicle_cursor( *wv.v, vpr.part_index() ), &it );
                walk_recursive( walk_recursive, loc );
            }
        }
    }

    auto walk_character = [&reconcile_one]( Character & c ) {
        // all_items_loc() is already recursive; reconcile per location directly.
        for( item_location &loc : c.all_items_loc() ) {
            if( loc && loc.get_item() != nullptr ) {
                reconcile_one( loc );
            }
        }
    };
    walk_character( get_avatar() );
    for( npc &n : g->all_npcs() ) {
        walk_character( n );
    }

    // Crafts this pass did not walk are left alone: the index retains earlier entries.
    for( const int64_t token : seen ) {
        const craft_reservation_index::record *rec = index.find( token );
        if( rec != nullptr && rec->empty() ) {
            index.erase( token );
        }
    }
}


// saven saves a single nonant.  worldx and worldy are used for the file
// name and specifies where in the world this nonant is.  gridx and gridy are
// the offset from the top left nonant:
// 0,0 1,0 2,0
// 0,1 1,1 2,1
// 0,2 1,2 2,2
// (worldx,worldy,worldz) denotes the absolute coordinate of the submap
// in grid[0].
void map::saven( const tripoint_bub_sm &grid )
{
    dbg( D_INFO ) << "map::saven(worldx[" << abs_sub.x() << "], worldy[" << abs_sub.y()
                  << "], worldz[" << abs_sub.z()
                  << "], gridx[" << grid.x() << "], gridy[" << grid.y() << "], gridz[" << grid.z() << "])";
    const int gridn = get_nonant( rebase_rel( grid ) );
    submap *submap_to_save = getsubmap( gridn );
    if( submap_to_save == nullptr ) {
        debugmsg( "Tried to save submap node (%d) but it's not loaded", gridn );
        return;
    }

    tripoint_rel_sm relative_origin = rebase_rel( grid );
    on_unload( relative_origin );
    const tripoint_abs_sm abs = abs_sub.xy() + relative_origin;

    if( !zlevels && grid.z() != abs_sub.z() ) {
        debugmsg( "Tried to save submap (%d,%d,%d) as (%d,%d,%d), which isn't supported in non-z-level builds",
                  abs.x(), abs.y(), abs_sub.z(), abs.x(), abs.y(), grid.z() );
    }

    dbg( D_INFO ) << "map::saven abs: " << abs
                  << "  gridn: " << gridn;
    submap_to_save->last_touched = calendar::turn;
    MAPBUFFER.add_submap( abs, submap_to_save );
}


// Legacy active-world entry points. Explicit map owners use their buffer directly.
bool generate_uniform( const tripoint_abs_sm &p, const ter_str_id &ter )
{
    return MAPBUFFER.generate_uniform( p, ter );
}


bool generate_uniform_omt( const tripoint_abs_sm &p, const oter_id &terrain_type )
{
    return MAPBUFFER.generate_uniform_omt( p, terrain_type );
}


void map::loadn( const point_bub_sm &grid, bool update_vehicles,
                 const map_simulation_regions *regions )
{
    dbg( D_INFO ) << "map::loadn(game[" << g.get() << "], worldx[" << abs_sub.x()
                  << "], worldy[" << abs_sub.y() << "], grid " << grid << ")";

    const tripoint_abs_sm grid_abs_sub = abs_sub + rebase_rel( grid );
    const tripoint_abs_omt grid_abs_omt = project_to<coords::omt>( grid_abs_sub );
    // Get the base submap "grid" is an offset from.
    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    bool map_incomplete = false;
    const int start_z = zlevels ? -OVERMAP_DEPTH : abs_sub.z();
    const int stop_z = zlevels ? OVERMAP_HEIGHT : abs_sub.z();

    // A leading-edge slot can still point into the old window. Clear it
    // before storage access, including when map generation fails.
    for( int z = start_z; z <= stop_z; ++z ) {
        this->grid[get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) )] = nullptr;
    }

    map &bubble_map = reality_bubble();

    bool const main_inbounds =
        this != &bubble_map && bubble_map.inbounds( project_to<coords::ms>( grid_abs_sub ) );

    // It might be possible to just check the (0, 0) submap as we should never have
    // a case where only one submap is missing from an OMT level.
    for( int gridx = 0; !map_incomplete && gridx <= 1; gridx++ ) {
        for( int gridy = 0; !map_incomplete && gridy <= 1; gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                const tripoint grid_pos( gridx, gridy, gridz );
                if( !MAPBUFFER.submap_exists( grid_sm_base.xy() + grid_pos ) ) {
                    map_incomplete = true;
                    break;
                }
            }
        }
    }

    const bool replica = ccb::internal::map_split::is_replica_window( *this );
    if( map_incomplete ) {
        smallmap tmp_map;
        swap_map swap( *tmp_map.cast_to_map() );
        tmp_map.main_cleanup_override( false );
        tmp_map.generate( grid_abs_omt, calendar::turn, true );
        _main_requires_cleanup |= main_inbounds && tmp_map.is_main_cleanup_queued();

        for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
            const tripoint_abs_sm pos = {grid_sm_base.xy(), gridz };
            if( !MAPBUFFER.submap_exists( pos ) ) {
                dbg( D_ERROR ) << "failed to generate a submap at " << pos;
                debugmsg( "failed to generate a submap at %s", pos.to_string() );
                return;
            }
        }
    }

    for( int z = start_z; z <= stop_z; z++ ) {
        const tripoint_abs_sm pos = { grid_abs_sub.xy(), z };
        // New submap changes the content of the map and all caches must be recalculated
        set_transparency_cache_dirty( z );
        set_seen_cache_dirty( z );
        set_outside_cache_dirty( z );
        set_floor_cache_dirty( z );
        set_pathfinding_cache_dirty( z );
        submap *const tmpsub = MAPBUFFER.lookup_submap( pos );
        const size_t index = get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) );
        if( !tmpsub ) {
            debugmsg( "Failed to load submap at %s", pos.to_string() );
            continue;
        }
        setsubmap( index, tmpsub );
        if( !tmpsub->active_items.empty() ) {
            submaps_with_active_items_dirty.emplace( pos );
        }
        const bool already_active = regions && regions->loaded_elsewhere( *this, pos );

        // Destroy bugged no-part vehicles
        auto &veh_vec = tmpsub->vehicles;
        for( auto iter = veh_vec.begin(); !already_active && iter != veh_vec.end(); ) {
            vehicle *veh = iter->get();
            if( veh->part_count() > 0 ) {
                // Always fix submap coordinates for easier Z-level-related operations
                veh->sm_pos = abs_sub.xy() + tripoint_rel_sm{ rebase_rel( grid ), z};
                iter++;
                if( main_inbounds ) {
                    _main_requires_cleanup = true;
                }
            } else {
                if( veh->tracking_on ) {
                    overmap_buffer.remove_vehicle( veh );
                }
                dirty_vehicle_list.erase( veh );
                iter = veh_vec.erase( iter );
            }
        }

        // Update vehicle data
        if( update_vehicles ) {
            level_cache &map_cache = get_cache( z );
            for( const auto &veh : tmpsub->vehicles ) {
                if( veh->part_count() > 0 ) {
                    ccb::internal::map_split::add_vehicle_to_list( map_cache, veh.get() );
                }
            }
        }

        if( already_active || replica ) {
            continue;
        }
        if( zlevels ) {
            add_tree_tops( { grid.x(), grid.y(), z } );
        }
        // When a submap is loaded into the reality bubble, apply
        // temperature-based phase changes
        const weather_generator &wgen = get_weather().get_cur_weather_gen();
        const tripoint_abs_sm pos_sm = { grid_abs_sub.xy(), z };
        const tripoint_abs_ms sm_abs_ms = project_to<coords::ms>( pos_sm );
        const tripoint_bub_ms sm_origin = get_bub( sm_abs_ms );
        for( int sx = 0; sx < SEEX; ++sx ) {
            for( int sy = 0; sy < SEEX; ++sy ) {
                temp_based_phase_change_at( sm_origin + point( sx, sy ), wgen );
            }
        }
    }
}



// set up a map just long enough scribble on it
// this tinymap should never, ever get saved
fake_map::fake_map( const ter_id &ter_type )
{
    const tripoint_abs_sm tripoint_below_zero( 0, 0, fake_map_z );

    set_abs_sub( tripoint_below_zero );
    for( int gridx = 0; gridx < get_my_MAPSIZE(); gridx++ ) {
        for( int gridy = 0; gridy < get_my_MAPSIZE(); gridy++ ) {
            std::unique_ptr<submap> sm = std::make_unique<submap>();

            sm->set_all_ter( ter_type );
            sm->set_all_furn( furn_str_id::NULL_ID() );
            sm->set_all_traps( tr_null );

            setsubmap( get_nonant( tripoint_rel_sm{ gridx, gridy, fake_map_z } ), sm.get() );

            temp_submaps_.emplace_back( std::move( sm ) );
        }
    }
}


fake_map::~fake_map() = default;


small_fake_map::small_fake_map( const ter_id &ter_type )
{
    set_abs_sub( tripoint_abs_sm::zero );

    for( int gridx = 0; gridx < get_my_MAPSIZE(); gridx++ ) {
        for( int gridy = 0; gridy < get_my_MAPSIZE(); gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                std::unique_ptr<submap> sm = std::make_unique<submap>();

                sm->set_all_ter( ter_type, true );

                setsubmap( get_nonant( tripoint_rel_sm{ gridx, gridy, gridz } ), sm.get() );

                temp_submaps_.emplace_back( std::move( sm ) );
            }
        }
    }
}


small_fake_map::~small_fake_map() = default;


safe_reference<map> map::get_context_reference()
{
    return context_lifetime_.reference_to( this );
}


void map::queue_main_cleanup()
{
    if( this != &reality_bubble() ) {
        _main_requires_cleanup = true;
    }
}


bool map::is_main_cleanup_queued() const
{
    return _main_requires_cleanup;
}


void map::main_cleanup_override( bool over )
{
    _main_cleanup_override = over;
}
