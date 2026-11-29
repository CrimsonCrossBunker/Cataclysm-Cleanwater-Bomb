#include "map_internal.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"

static const itype_id itype_salt_water( "salt_water" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );


// clang-tidy is confused and thinks obj can be made into a const reference, but it can't
// on_drop is not a const function
// NOLINTNEXTLINE(performance-unnecessary-value-param)
std::pair<item *, tripoint_bub_ms> ccb::domains::maps::_add_item_or_charges( map &map_self,  const tripoint_bub_ms &pos, item obj,
        int &copies_remaining, bool overflow, Character *dropper,
        const std::function<bool( int )> &take_source )
{
    const auto context = map_self.get_context_reference();
    std::optional<character_action_guard> dropper_lifetime;
    if( dropper ) {
        dropper_lifetime.emplace( *dropper );
    }
    const auto on_drop = [&]( item & value, const tripoint_bub_ms & tile ) {
        if( dropper_lifetime && !*dropper_lifetime ) {
            return true;
        }
        const int quantity = value.count();
        const bool consumed = ccb::domains::items::on_drop( value,  tile, map_self, dropper );
        if( consumed && take_source ) {
            take_source( quantity );
        }
        return consumed || !context ||
               ( dropper_lifetime && !*dropper_lifetime );
    };

    // Checks if item would not be destroyed if added to this tile
    auto valid_tile = [&]( const tripoint_bub_ms & e ) {
        if( !map_self.inbounds( e ) ) {
            dbg( D_INFO ) << e; // should never happen
            return false;
        }

        // Some tiles destroy items (e.g. lava)
        if( map_self.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, e ) ) {
            return false;
        }

        // Cannot drop liquids into tiles that are comprised of liquid
        if( obj.made_of_from_type( phase_id::LIQUID ) && map_self.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, e ) ) {
            return false;
        }

        return true;
    };

    // Get how many copies of the item can fit in a tile. Only used for items
    // that are not count_by_charges; charge-counted stacks are split by charges
    // in a dedicated branch further down.
    auto how_many_copies_fit = [&]( const tripoint_bub_ms & e ) {
        return std::min( { copies_remaining,
                           obj.volume() == 0_ml ? INT_MAX : ccb::domains::maps::free_volume( map_self,  e ) / obj.volume(),
                           static_cast<int>( max_item_in_square - map_self.i_at( e ).size() ) } );
    };

    // Performs the actual insertion of the object onto the map
    auto place_item = [&]( const tripoint_bub_ms & tile, int &copies ) -> item& {
        ccb::domains::maps::support_dirty( map_self,  tile );
        // After the final placement no overflow path needs the original.
        // Transfer its identity; only additional copies get fresh IDs.
        if( copies_remaining == 0 )
        {
            return map_self.add_item( tile, std::move( obj ), copies );
        }
        return map_self.add_item( tile, obj, copies );
    };

    if( item_is_blacklisted( obj.typeId() ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // Some items never exist on map as a discrete item (must be contained by another item)
    if( obj.has_flag( flag_NO_DROP ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // If intended drop tile destroys the item then we don't attempt to overflow
    if( !valid_tile( pos ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // count_by_charges items are a single divisible stack. Treating the whole
    // stack as one indivisible "copy" makes a stack larger than a tile's volume
    // vanish, and dumping it all onto one tile overfills the tile past its limit.
    // Instead split it across the target tile and, if needed, adjacent tiles by
    // each tile's free volume, so a huge stack spreads into several normal
    // stacks. Only when no reachable tile can hold the remainder do we overfill,
    // as a last resort, so items are never silently destroyed.
    if( obj.count_by_charges() ) {
        // For charge-counted items, copies collapse into a single stack's charge
        // count (N identical stacks on a tile would merge into one anyway).
        const std::int64_t total_charges = static_cast<std::int64_t>( obj.charges ) *
                                           std::max( copies_remaining, 1 );
        obj.charges = static_cast<int>( std::min<std::int64_t>( total_charges, INT_MAX ) );

        std::optional<std::pair<item *, tripoint_bub_ms>> charge_first_added;

        auto drop_action_applies = []( const item & it ) {
            return it.made_of( phase_id::LIQUID ) || !it.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID );
        };

        // Whether placing item it on tile e needs no new item slot (there is
        // already a stack to merge into) or there is still room for a new stack.
        auto room_for_stack = [&]( const tripoint_bub_ms & e, const item & stack_item ) {
            for( item &it : map_self.i_at( e ) ) {
                if( it.stacks_with( stack_item ) ) {
                    return true;
                }
            }
            return static_cast<int>( map_self.i_at( e ).size() ) < max_item_in_square;
        };

        // Place up to qty charges of obj on tile e, merging into an existing
        // identical stack when possible. Runs drop actions on the per-tile slice
        // so quantity-scaled effects and item mutations match what is inserted.
        // Decrements obj.charges by the amount handled and records the first
        // stack we touched.
        auto place_charges = [&]( const tripoint_bub_ms & e, int qty ) {
            if( qty < 1 ) {
                return false;
            }
            item slice = obj;
            slice.charges = qty;
            if( drop_action_applies( slice ) && on_drop( slice, e ) ) {
                obj.charges -= qty;
                return true;
            }
            if( !room_for_stack( e, slice ) ) {
                return false;
            }
            // Drop actions may replace the destination or remove the original
            // source. Commit its debit only after those callbacks have returned.
            if( take_source && ( !valid_tile( e ) ||
                                 ( map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, e ) &&
                                   !( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, e ) && slice.made_of( phase_id::LIQUID ) ) ) ||
                                 map_self.i_at( e ).amount_can_fit( slice ) < slice.count() || !take_source( qty ) ) ) {
                return true;
            }
            item *placed = nullptr;
            for( item &it : map_self.i_at( e ) ) {
                if( ccb::domains::items::merge_charges( it,  slice ) ) {
                    placed = &it;
                    break;
                }
            }
            if( placed == nullptr ) {
                ccb::domains::maps::support_dirty( map_self,  e );
                int one = 1;
                placed = &map_self.add_item( e, slice, one );
            }
            if( placed != nullptr && !placed->is_null() ) {
                obj.charges -= qty;
                if( !charge_first_added ) {
                    charge_first_added = std::make_pair( placed, e );
                }
            }
            return false;
        };

        // How many charges of obj fit in tile e's current free volume.
        auto charges_that_fit = [&]( const tripoint_bub_ms & e ) {
            const units::volume avail = std::max( ccb::domains::maps::free_volume( map_self,  e ), 0_ml );
            return std::min( obj.charges, ccb::domains::items::charges_per_volume( obj,  avail, true ) );
        };

        auto tile_accepts_items = [&]( const tripoint_bub_ms & e ) {
            return !map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
                   ( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, e ) && obj.made_of( phase_id::LIQUID ) );
        };

        // Target tile first.
        if( tile_accepts_items( pos ) ) {
            if( room_for_stack( pos, obj ) ) {
                if( place_charges( pos, charges_that_fit( pos ) ) ) {
                    return { &null_item_reference(), tripoint_bub_ms::invalid };
                }
            }
        }

        // Spill the remainder across nearby tiles, each up to its free volume.
        if( overflow && obj.charges > 0 ) {
            const int max_dist = 2;
            std::vector<tripoint_bub_ms> tiles = closest_points_first( pos, 1, max_dist );
            const int max_path_length = 4 * max_dist;
            const pathfinding_settings setting( {}, max_dist, max_path_length, 0, false, false, true, false,
                                                false, false );
            for( const tripoint_bub_ms &e : tiles ) {
                if( obj.charges <= 0 ) {
                    break;
                }
                if( !map_self.inbounds( e ) || !valid_tile( e ) ) {
                    continue;
                }
                if( map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
                    map_self.has_flag( ter_furn_flag::TFLAG_SEALED, e ) ) {
                    continue;
                }
                // must be a path to the target tile
                if( ccb::domains::maps::route( map_self,  pos, pathfinding_target::point( e ), setting ).empty() ) {
                    continue;
                }
                if( room_for_stack( e, obj ) ) {
                    if( place_charges( e, charges_that_fit( e ) ) ) {
                        return charge_first_added ? charge_first_added.value() :
                               std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
                    }
                }
            }
        }

        // If no reachable tile can hold the rest by volume, the leftover charges
        // are intentionally dropped: every placed stack stays within its tile's
        // volume limit (no overfilling), so the stack is effectively reduced to
        // what the available tiles can legitimately hold.
        copies_remaining = obj.charges > 0 ? std::max( copies_remaining, 1 ) : 0;
        return charge_first_added ? charge_first_added.value() :
               std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
    }

    std::optional<std::pair<item *, tripoint_bub_ms>> first_added;
    int copies_to_add_here = how_many_copies_fit( pos );

    if( ( !map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, pos ) ||
          ( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) && obj.made_of( phase_id::LIQUID ) ) ) &&
        copies_to_add_here > 0 ) {
        // Pass map into on_drop, because this map may not be the global map object (in mapgen, for instance).
        if( obj.made_of( phase_id::LIQUID ) || !obj.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID ) ) {
            if( on_drop( obj, pos ) ) {
                return { &null_item_reference(), tripoint_bub_ms::invalid };
            }
        }
        // If tile can contain items place here...
        if( take_source && ( !valid_tile( pos ) || how_many_copies_fit( pos ) < copies_to_add_here ||
                             ( map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, pos ) &&
                               !( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) && obj.made_of( phase_id::LIQUID ) ) ) ||
                             !take_source( copies_to_add_here ) ) ) {
            return { &null_item_reference(), tripoint_bub_ms::invalid };
        }
        copies_remaining -= copies_to_add_here;
        first_added = first_added ? first_added : std::make_pair( &place_item( pos, copies_to_add_here ),
            pos );
    }
    if( overflow && copies_remaining > 0 ) {
        // ...otherwise try to overflow to adjacent tiles (if permitted)
        const int max_dist = 2;
        std::vector<tripoint_bub_ms> tiles = closest_points_first( pos, 1, max_dist );
        const int max_path_length = 4 * max_dist;
        const pathfinding_settings setting( {}, max_dist, max_path_length, 0, false, false, true, false,
                                            false, false );
        const auto overflow_capacity = [&]( const tripoint_bub_ms & tile ) {
            if( !valid_tile( tile ) || map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, tile ) ||
                map_self.has_flag( ter_furn_flag::TFLAG_SEALED, tile ) ) {
                return 0;
            }
            return how_many_copies_fit( tile );
        };
        for( const tripoint_bub_ms &e : tiles ) {
            if( copies_remaining <= 0 ) {
                break;
            }
            if( overflow_capacity( e ) <= 0 ||
                ccb::domains::maps::route( map_self,  pos, pathfinding_target::point( e ), setting ).empty() ) {
                continue;
            }
            if( obj.made_of( phase_id::LIQUID ) || !obj.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID ) ) {
                if( on_drop( obj, e ) ) {
                    return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
                            tripoint_bub_ms::invalid );
                }
            }

            copies_to_add_here = overflow_capacity( e );
            if( take_source && ( copies_to_add_here <= 0 || !take_source( copies_to_add_here ) ) ) {
                return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
                        tripoint_bub_ms::invalid );
            }
            if( copies_to_add_here <= 0 ) {
                continue;
            }
            copies_remaining -= copies_to_add_here;
            std::pair<item *, tripoint_bub_ms> new_item = { &place_item( e, copies_to_add_here ), e };
            first_added = first_added ? first_added : new_item;
        }
    }

    // If first_added has no value, no items were added due to lack of space at target tile (+/- overflow tiles)
    return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
            tripoint_bub_ms::invalid );
}


item &map::add_item_or_charges( const tripoint_bub_ms &pos, item obj, int &copies_remaining,
                                bool overflow )
{
    return *ccb::domains::maps::_add_item_or_charges( *this,  pos, std::move( obj ), copies_remaining, overflow ).first;
}


float ccb::domains::maps::item_category_spawn_rate( map &/*map_self*/, const item &itm )
{
    const item_category_id &cat = ccb::domains::items::get_category_of_contents( itm ).id;
    const float spawn_rate = cat.obj().get_spawn_rate();

    return spawn_rate > 1.0f ? roll_remainder( spawn_rate ) : spawn_rate;
}


item &map::add_item( const tripoint_bub_ms &p, item new_item )
{
    int copies = 1;
    return add_item( p, std::move( new_item ), copies );
}


item &map::add_item( const tripoint_bub_ms &p, item new_item, int copies )
{
    return add_item_impl( p, std::move( new_item ), copies, false );
}


item &ccb::domains::maps::add_item_unprocessed( map &map_self,  const tripoint_bub_ms &p, item new_item, bool retain_liquid )
{
    return map_self.add_item_impl( p, std::move( new_item ), 1, retain_liquid, false );
}


item &map::add_item_impl( const tripoint_bub_ms &p, item new_item, int copies,
                          bool allow_liquid_on_swimmable, bool process_item )
{
    if( item_is_blacklisted( new_item.typeId() ) ) {
        return null_item_reference();
    }

    if( copies <= 0 ) {
        return null_item_reference();
    }

    if( !inbounds( p ) ) {
        return null_item_reference();
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to add items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return null_item_reference();
    }

    // Process foods and temperature tracked items when they are added to the map, here instead of add_item_at()
    // to avoid double processing food during active item processing.
    if( process_item && ccb::domains::items::has_temperature( new_item ) && !new_item.is_corpse() ) {
        const auto context = get_context_reference();
        ccb::domains::items::process( new_item,  *this, nullptr, p );
        if( !context ) {
            return null_item_reference();
        }
    }

    if( !allow_liquid_on_swimmable &&
        new_item.made_of( phase_id::LIQUID ) && has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) {
        return null_item_reference();
    }

    if( has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return null_item_reference();
    }

    if( process_item && new_item.has_flag( flag_ACT_IN_FIRE ) && get_field( p, fd_fire ) != nullptr ) {
        if( new_item.has_flag( flag_BOMB ) && ccb::domains::items::is_transformable( new_item ) ) {
            //Convert a bomb item into its transformable version, e.g. incendiary grenade -> active incendiary grenade
            const use_function *use = new_item.type->get_use( "transform" );
            if( const std::optional<itype_id> target =
                    ( use && use->get_actor_ptr() ) ? use->get_actor_ptr()->transformation_target() : std::nullopt ) {
                new_item.convert( *target );
            }
        }
        new_item.active = true;
    }

    ccb::domains::items::preserve_location( new_item,  get_abs( p ) );

    if( process_item && new_item.has_flag( flag_ACTIVATE_ON_PLACE ) ) {
        new_item.activate();
    }

    current_submap->ensure_nonuniform();
    ccb::domains::maps::invalidate_max_populated_zlev( *this,  p.z() );

    current_submap->update_lum_add( l, new_item );
    if( new_item.is_emissive() ) {
        ccb::domains::maps::set_lightmap_cache_dirty( *this,  p.z() );
    }

    // Transfer the original identity into the map; only additional copies are new items.
    const map_stack::iterator new_pos = current_submap->get_items( l ).insert( std::move( new_item ) );
    while( --copies > 0 ) {
        current_submap->get_items( l ).insert( *new_pos );
    }

    if( current_submap->active_items.add( *new_pos, l ) ) {
        // TODO: fix point types
        tripoint_abs_sm const loc( abs_sub.x() + p.x() / SEEX, abs_sub.y() + p.y() / SEEY, p.z() );
        indices_.submaps_with_active_items_dirty.insert( loc );

        map &bubble_map = reality_bubble();

        if( this != &bubble_map && bubble_map.inbounds( loc ) ) {
            ccb::domains::maps::make_active( bubble_map,  loc );
        }
    }

    return *new_pos;
}


// NOLINTNEXTLINE(readability-make-member-function-const)
item ccb::domains::maps::liquid_from( const map &map_self,  const tripoint_bub_ms &p )
{
    weather_manager &weather = get_weather();
    const tripoint_abs_ms abs_p = map_self.get_abs( p );
    const bool managed_source = finite_water::manages_liquid_source( abs_p );
    ter_t source_terrain = map_self.ter( p ).obj();

    bool infinite = !source_terrain.liquid_source_item_id.is_null() &&
                    source_terrain.liquid_source_count == std::make_pair( 0, 0 );
    if( managed_source ) {
        const water_source_kind connection = finite_water::check_connection( abs_p, false );
        infinite = ( connection == water_source_kind::fresh_infinite &&
                     ( source_terrain.liquid_source_item_id == itype_water ||
                       source_terrain.liquid_source_item_id == itype_water_clean ) ) ||
                   ( connection == water_source_kind::salt_infinite &&
                     source_terrain.liquid_source_item_id == itype_salt_water );
    }
    if( infinite ) {
        item ret( source_terrain.liquid_source_item_id, calendar::turn, item::INFINITE_CHARGES );
        ccb::domains::items::set_item_temperature( ret,  std::max( weather.get_temperature( p ),
                                            units::from_celsius( source_terrain.liquid_source_min_temp ) ) );
        return ret;
    }
    return item();
}
