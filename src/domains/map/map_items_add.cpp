#include "map_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_salt_water( "salt_water" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );

bool ccb::domains::maps::is_safe_item_drop_tile( const map &here, const tripoint_bub_ms &tile )
{
    return here.inbounds( tile ) && here.has_loaded_submap( tile ) &&
           here.can_put_items_ter_furn( tile ) &&
           !here.has_flag( ter_furn_flag::TFLAG_PLANT, tile ) &&
           !here.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, tile );
}

namespace
{

using drop_callback = std::function<bool( item &, const tripoint_bub_ms & )>;

bool valid_drop_tile( map &map_self, const item &obj, const tripoint_bub_ms &e )
{
    if( !map_self.inbounds( e ) ) {
        dbg( D_INFO ) << e; // should never happen
        return false;
    }
    // Some tiles destroy items (e.g. lava)
    if( map_self.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, e ) ) {
        return false;
    }
    // Cannot drop liquids into tiles that are comprised of liquid
    if( obj.made_of_from_type( phase_id::LIQUID ) &&
        map_self.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, e ) ) {
        return false;
    }
    return true;
}

bool tile_accepts_drop_item( map &map_self, const item &obj, const tripoint_bub_ms &e )
{
    return !map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
           ( map_self.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, e ) && obj.made_of( phase_id::LIQUID ) );
}

bool drop_action_applies_to( const item &it )
{
    return it.made_of( phase_id::LIQUID ) || !it.has_flag( flag_DROP_ACTION_ONLY_IF_LIQUID );
}

bool has_room_for_stack( map &map_self, const tripoint_bub_ms &e, const item &stack_item )
{
    for( item &it : map_self.i_at( e ) ) {
        if( it.stacks_with( stack_item ) ) {
            return true;
        }
    }
    return static_cast<int>( map_self.i_at( e ).size() ) < max_item_in_square;
}

bool place_charge_slice_on_tile( map &map_self, const tripoint_bub_ms &e, item &obj, int qty,
                                 const drop_callback &on_drop,
                                 const std::function<bool( int )> &take_source,
                                 std::optional<std::pair<item *, tripoint_bub_ms>> &charge_first_added,
                                 const bool skip_room_check = false )
{
    if( qty < 1 ) {
        return false;
    }
    item slice = obj;
    slice.charges = qty;
    const bool ran_on_drop = drop_action_applies_to( slice );
    if( ran_on_drop && on_drop( slice, e ) ) {
        obj.charges -= qty;
        return true;
    }
    if( ( ran_on_drop || !skip_room_check ) && !has_room_for_stack( map_self, e, slice ) ) {
        return false;
    }
    // Drop actions may replace the destination or remove the original
    // source. Commit its debit only after those callbacks have returned.
    if( take_source && ( !valid_drop_tile( map_self, obj, e ) ||
                         !tile_accepts_drop_item( map_self, slice, e ) ||
                         map_self.i_at( e ).amount_can_fit( slice ) < slice.count() || !take_source( qty ) ) ) {
        return true;
    }
    item *placed = nullptr;
    for( item &it : map_self.i_at( e ) ) {
        if( ccb::domains::items::merge_charges( it, slice ) ) {
            placed = &it;
            ccb::domains::maps::memory_cache_itm_set_dirty( map_self, e, true );
            break;
        }
    }
    if( placed == nullptr ) {
        ccb::domains::maps::support_dirty( map_self, e );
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
}

std::pair<item *, tripoint_bub_ms> add_counted_charges_to_map(
    map &map_self, const tripoint_bub_ms &pos, item &obj, int &copies_remaining, bool overflow,
    const drop_callback &on_drop, const std::function<bool( int )> &take_source )
{
    const std::int64_t total_charges = static_cast<std::int64_t>( obj.charges ) *
                                       std::max( copies_remaining, 1 );
    obj.charges = static_cast<int>( std::min<std::int64_t>( total_charges, INT_MAX ) );

    std::optional<std::pair<item *, tripoint_bub_ms>> charge_first_added;
    auto charges_that_fit = [&]( const tripoint_bub_ms & e ) {
        const units::volume avail = std::max( ccb::domains::maps::free_volume( map_self, e ), 0_ml );
        return std::min( obj.charges, ccb::domains::items::charges_per_volume( obj, avail, true ) );
    };

    // Target tile first.
    if( tile_accepts_drop_item( map_self, obj, pos ) && has_room_for_stack( map_self, pos, obj ) ) {
        if( place_charge_slice_on_tile( map_self, pos, obj, charges_that_fit( pos ), on_drop,
                                        take_source, charge_first_added, true ) ) {
            return { &null_item_reference(), tripoint_bub_ms::invalid };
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
            if( !map_self.inbounds( e ) || !valid_drop_tile( map_self, obj, e ) ) {
                continue;
            }
            if( map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, e ) ||
                map_self.has_flag( ter_furn_flag::TFLAG_SEALED, e ) ) {
                continue;
            }
            const int fit = charges_that_fit( e );
            if( fit < 1 || !has_room_for_stack( map_self, e, obj ) ) {
                continue;
            }
            if( ccb::domains::maps::route( map_self, pos, pathfinding_target::point( e ), setting ).empty() ) {
                continue;
            }
            if( place_charge_slice_on_tile( map_self, e, obj, fit, on_drop,
                                            take_source, charge_first_added, true ) ) {
                return charge_first_added ? charge_first_added.value() :
                       std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
            }
        }
    }

    copies_remaining = obj.charges > 0 ? std::max( copies_remaining, 1 ) : 0;
    return charge_first_added ? charge_first_added.value() :
           std::make_pair( &null_item_reference(), tripoint_bub_ms::invalid );
}

std::pair<item *, tripoint_bub_ms> add_discrete_copies_to_map(
    map &map_self, const tripoint_bub_ms &pos, item &obj, int &copies_remaining, bool overflow,
    const drop_callback &on_drop, const std::function<bool( int )> &take_source )
{
    auto how_many_copies_fit = [&]( const tripoint_bub_ms & e ) {
        return std::min( { copies_remaining,
                           obj.volume() == 0_ml ? INT_MAX : ccb::domains::maps::free_volume( map_self, e ) / obj.volume(),
                           static_cast<int>( max_item_in_square - map_self.i_at( e ).size() ) } );
    };

    auto place_item = [&]( const tripoint_bub_ms & tile, int &copies ) -> item & {
        ccb::domains::maps::support_dirty( map_self, tile );
        if( copies_remaining == 0 )
        {
            return map_self.add_item( tile, std::move( obj ), copies );
        }
        return map_self.add_item( tile, obj, copies );
    };

    std::optional<std::pair<item *, tripoint_bub_ms>> first_added;
    int copies_to_add_here = how_many_copies_fit( pos );

    if( tile_accepts_drop_item( map_self, obj, pos ) && copies_to_add_here > 0 ) {
        if( drop_action_applies_to( obj ) && on_drop( obj, pos ) ) {
            return { &null_item_reference(), tripoint_bub_ms::invalid };
        }
        if( take_source && ( !valid_drop_tile( map_self, obj, pos ) ||
                             how_many_copies_fit( pos ) < copies_to_add_here ||
                             !tile_accepts_drop_item( map_self, obj, pos ) ||
                             !take_source( copies_to_add_here ) ) ) {
            return { &null_item_reference(), tripoint_bub_ms::invalid };
        }
        copies_remaining -= copies_to_add_here;
        first_added = first_added ? first_added : std::make_pair( &place_item( pos, copies_to_add_here ),
                      pos );
    }

    if( overflow && copies_remaining > 0 ) {
        const int max_dist = 2;
        std::vector<tripoint_bub_ms> tiles = closest_points_first( pos, 1, max_dist );
        const int max_path_length = 4 * max_dist;
        const pathfinding_settings setting( {}, max_dist, max_path_length, 0, false, false, true, false,
                                            false, false );
        const auto overflow_capacity = [&]( const tripoint_bub_ms & tile ) {
            if( !valid_drop_tile( map_self, obj, tile ) ||
                map_self.has_flag( ter_furn_flag::TFLAG_NOITEM, tile ) ||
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
                ccb::domains::maps::route( map_self, pos, pathfinding_target::point( e ), setting ).empty() ) {
                continue;
            }
            if( drop_action_applies_to( obj ) && on_drop( obj, e ) ) {
                return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
                        tripoint_bub_ms::invalid );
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

    return first_added ? first_added.value() : std::make_pair( &null_item_reference(),
            tripoint_bub_ms::invalid );
}

} // namespace

// clang-tidy is confused and thinks obj can be made into a const reference, but it can't
// on_drop is not a const function
// NOLINTNEXTLINE(performance-unnecessary-value-param)
std::pair<item *, tripoint_bub_ms> ccb::domains::maps::_add_item_or_charges( map &map_self,
        const tripoint_bub_ms &pos, item obj, int &copies_remaining, bool overflow, Character *dropper,
        const std::function<bool( int )> &take_source )
{
    const auto context = map_self.get_context_reference();
    std::optional<character_action_guard> dropper_lifetime;
    if( dropper ) {
        dropper_lifetime.emplace( *dropper );
    }
    const drop_callback on_drop = [&]( item & value, const tripoint_bub_ms & tile ) {
        if( dropper_lifetime && !*dropper_lifetime ) {
            return true;
        }
        const int quantity = value.count();
        const bool consumed = ccb::domains::items::on_drop( value, tile, map_self, dropper );
        if( consumed && take_source ) {
            take_source( quantity );
        }
        return consumed || !context || ( dropper_lifetime && !*dropper_lifetime );
    };

    if( item_is_blacklisted( obj.typeId() ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // Some items never exist on map as a discrete item (must be contained by another item)
    if( obj.has_flag( flag_NO_DROP ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    // If intended drop tile destroys the item then we don't attempt to overflow
    if( !valid_drop_tile( map_self, obj, pos ) ) {
        return { &null_item_reference(), tripoint_bub_ms::invalid };
    }

    if( obj.count_by_charges() ) {
        return add_counted_charges_to_map( map_self, pos, obj, copies_remaining, overflow, on_drop,
                                           take_source );
    }
    return add_discrete_copies_to_map( map_self, pos, obj, copies_remaining, overflow, on_drop,
                                       take_source );
}


item &map::add_item_or_charges( const tripoint_bub_ms &pos, item obj, int &copies_remaining,
                                bool overflow )
{
    return *ccb::domains::maps::_add_item_or_charges( *this,  pos, std::move( obj ), copies_remaining,
            overflow ).first;
}


float ccb::domains::maps::item_category_spawn_rate( map &map_self, const item &itm )
{
    const item_category_id &cat = ccb::domains::items::get_category_of_contents( itm ).id;
    const float spawn_rate = cat.obj().get_spawn_rate();

    return spawn_rate > 1.0f ? roll_remainder( map_self.world(), spawn_rate ) : spawn_rate;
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


item &ccb::domains::maps::add_item_unprocessed( map &map_self,  const tripoint_bub_ms &p,
        item new_item, bool retain_liquid )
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
    if( !cache_state_.mapgen_in_progress ) {
        if( const submap *const probe_sm = unsafe_get_submap_at( p );
            probe_sm != nullptr && probe_sm->is_deferred_mapgen() ) {
            ccb::domains::maps::materialize_deferred_at_bub( *this, p );
        }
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

    ccb::domains::items::bind_item_world( new_item, world() );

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
    ccb::domains::maps::memory_cache_itm_set_dirty( *this, p, true );

    if( current_submap->active_items.add( *new_pos, l ) ) {
        // TODO: fix point types
        tripoint_abs_sm const loc( abs_sub.x() + p.x() / SEEX, abs_sub.y() + p.y() / SEEY, p.z() );
        indices_.submaps_with_active_items_dirty.insert( loc );

        ccb::sim::WorldRuntime *const rt = world();
        map *const primary = rt != nullptr ? rt->primary_map() : nullptr;

        if( primary != nullptr && this != primary && primary->inbounds( loc ) ) {
            ccb::domains::maps::make_active( *primary,  loc );
        }
    }

    return *new_pos;
}


item ccb::domains::maps::liquid_from( map &map_self, const tripoint_bub_ms &p )
{
    weather_manager *const weather = map_self.world() != nullptr ? map_self.world()->weather() :
                                     nullptr;
    const tripoint_abs_ms abs_p = map_self.get_abs( p );
    const bool managed_source = finite_water::manages_liquid_source( map_self, abs_p );
    ter_t source_terrain = map_self.ter( p ).obj();

    bool infinite = !source_terrain.liquid_source_item_id.is_null() &&
                    source_terrain.liquid_source_count == std::make_pair( 0, 0 );
    if( managed_source ) {
        const water_source_kind connection = finite_water::check_connection( map_self, abs_p, false );
        infinite = ( connection == water_source_kind::fresh_infinite &&
                     ( source_terrain.liquid_source_item_id == itype_water ||
                       source_terrain.liquid_source_item_id == itype_water_clean ) ) ||
                   ( connection == water_source_kind::salt_infinite &&
                     source_terrain.liquid_source_item_id == itype_salt_water );
    }
    if( infinite ) {
        item ret( source_terrain.liquid_source_item_id, calendar::now( map_self.world() ),
                  item::INFINITE_CHARGES );
        const units::temperature temp = weather != nullptr ?
                                        std::max( weather->get_temperature( p ),
                                                units::from_celsius( source_terrain.liquid_source_min_temp ) ) :
                                        units::from_celsius( source_terrain.liquid_source_min_temp );
        ccb::domains::items::set_item_temperature( ret, temp );
        return ret;
    }
    return item();
}
