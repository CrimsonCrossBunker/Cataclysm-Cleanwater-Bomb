#include "map_internal.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/rng.h"

static const item_group_id Item_spawn_data_default_zombie_clothes( "default_zombie_clothes" );
static const item_group_id Item_spawn_data_default_zombie_items( "default_zombie_items" );
static const mtype_id mon_zombie( "mon_zombie" );


static cata::colony<item> nulitems;          // Returned when &i_at() is asked for an OOB value


std::unordered_set<item_location> map::all_items( Character &who, accessor_flags flags )
{
    // Includes dummy filter that all items pass, only accessor_flags determines what gets returned.
    return all_items( return_true<item>, who, flags );
}


std::unordered_set<item_location> map::all_items( const std::function<bool( const item & )> &filter,
        Character &who, accessor_flags flags )
{
    std::unordered_set<item_location> ret;

    auto recursive_add_contained_items = [&]( const std::function<bool( const item & )> &filter,
    item_location & it ) {
        it->visit_items( [&]( item * content_item, item * parent ) {
            if( !parent ) {
                // This is itself the top-level item.
                // E.g. Calling visit_items() on a backpack > 2 soaps would first visit the backpack, which has no parent (it is not contained in itself)
                // So just skip to the actual contents, rather than trying to say the backpack is in itself.
                return VisitResponse::NEXT;
            }
            if( filter( *content_item ) ) {
                item_location content_loc = form_loc_recursive( it, *content_item );
                ret.emplace( content_loc );
            }
            return VisitResponse::NEXT;
        } );
    };


    if( flags & Access_Inventory )  {
        for( item_location &it : who.all_items_loc() ) {
            if( filter( *it ) ) {
                // NOTE: No need to recursively check here, all_items_loc() already did that.
                ret.emplace( it );
            }
        }
    }


    if( flags & Access_Map_All )  {
        for( int i = -OVERMAP_DEPTH; i <= OVERMAP_HEIGHT; i++ ) {
            for( const tripoint_bub_ms &pt : points_on_zlevel( i ) ) {
                for( item &it : i_at( pt ) ) {
                    // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                    item_location there( map_cursor( *this, pt ), &it );
                    recursive_add_contained_items( filter, there );
                    if( filter( it ) ) {
                        ret.emplace( there );
                    }
                }
            }
        }
    } else if( flags & Access_Map_Current_Z )  {
        for( const tripoint_bub_ms &pt : points_on_zlevel( who.posz() ) ) {
            for( item &it : i_at( pt ) ) {
                // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                item_location there( map_cursor( *this, pt ), &it );
                recursive_add_contained_items( filter, there );
                if( filter( it ) ) {
                    ret.emplace( there );
                }
            }
        }
    } else if( flags & Access_Map_Around )  {
        for( const tripoint_bub_ms &pt : points_in_radius( who.pos_bub(), pickup_range ) ) {
            for( item &it : i_at( pt ) ) {
                // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                item_location there( map_cursor( *this, pt ), &it );
                recursive_add_contained_items( filter, there );
                if( filter( it ) ) {
                    ret.emplace( there );
                }
            }
        }
    }

    if( flags & Access_Vehicle )  {
        for( wrapped_vehicle &v : get_vehicles() ) {
            vehicle *veh = v.v;
            if( veh ) {
                for( vpart_reference vp : veh->get_all_parts() ) {
                    for( item &it : veh->get_items( vp.part() ) ) {
                        // We always want to recurse even if the top-level item doesn't pass our filter - the contained items still might!
                        item_location there( vehicle_cursor( *veh, vp.part_index() ), &it );
                        recursive_add_contained_items( filter, there );
                        if( filter( it ) ) {
                            ret.emplace( there );
                        }
                    }
                }
            }
        }
    }

    return ret;
}


// Items: 3D

map_stack map::i_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        nulitems.clear();
        return map_stack{ &nulitems, p, this};
    }

    point_sm_ms l;
    submap *const current_submap = unsafe_get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to get items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        nulitems.clear();
        return map_stack{ &nulitems, p, this};
    }

    return map_stack{ &current_submap->get_items( l ), p, this};
}


map_stack::iterator map::i_rem( const tripoint_bub_ms &p, const map_stack::const_iterator &it )
{
    point_sm_ms l;
    submap *const current_submap = get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to remove items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        nulitems.clear();
        return map_stack{ &nulitems, p, this} .begin();
    }

    current_submap->update_lum_rem( l, *it );
    if( it->is_emissive() ) {
        ccb::domains::maps::set_lightmap_cache_dirty( *this,  p.z() );
    }

    return current_submap->get_items( l ).erase( it );
}


void map::i_rem( const tripoint_bub_ms &p, item *it )
{
    map_stack map_items = i_at( p );
    map_stack::const_iterator iter = map_items.get_iterator_from_pointer( it );
    if( iter != map_items.end() ) {
        i_rem( p, iter );
    }
}


void map::i_clear( const tripoint_bub_ms &p )
{
    point_sm_ms l;
    submap *const current_submap = get_submap_at( p, l );
    if( current_submap == nullptr ) {
        debugmsg( "Tried to clear items at (%d,%d) but the submap is not loaded", l.x(), l.y() );
        return;
    }

    if( current_submap->get_lum( l ) > 0 ) {
        ccb::domains::maps::set_lightmap_cache_dirty( *this,  p.z() );
    }
    current_submap->set_lum( l, 0 );
    current_submap->get_items( l ).reset();
}


std::vector<item *> map::spawn_items( const tripoint_bub_ms &p, const std::vector<item> &new_items )
{
    std::vector<item *> ret;
    if( !inbounds( p ) || has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return ret;
    }
    const bool swimmable = has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p );
    for( const item &new_item : new_items ) {

        if( new_item.made_of( phase_id::LIQUID ) && swimmable ) {
            continue;
        }
        item &it = add_item_or_charges( p, new_item );
        if( !it.is_null() ) {
            ret.push_back( &it );
        }
    }

    return ret;
}


void ccb::domains::maps::spawn_artifact( map &map_self,  const tripoint_bub_ms &p, const relic_procgen_id &id,
                          const int max_attributes,
                          const int power_level, const int max_negative_power, const bool is_resonant )
{
    relic_procgen_data::generation_rules rules;
    rules.max_attributes = max_attributes;
    rules.power_level = power_level;
    rules.max_negative_power = max_negative_power;
    rules.resonant = is_resonant;

    map_self.add_item_or_charges( p, id->create_item( rules, calendar::now( map_self.world() ) ) );
}


void map::spawn_item( const tripoint_bub_ms &p, const itype_id &type_id, const unsigned quantity,
                      const int charges, const time_point &birthday, const int damlevel, const std::set<flag_id> &flags,
                      const std::string &variant, const std::string &faction )
{
    if( type_id.is_null() ) {
        return;
    }

    if( item_is_blacklisted( type_id ) ) {
        return;
    }
    // recurse to spawn (quantity - 1) items
    for( size_t i = 1; i < quantity; i++ ) {
        spawn_item( p, type_id, 1, charges, birthday, damlevel, flags, variant, faction );
    }
    if( auto prepared = prepare_spawn_item( p, type_id, charges, birthday, damlevel, flags, variant,
                                            faction ) ) {
        add_item_or_charges( p, *prepared );
    }
}


std::optional<item> map::prepare_spawn_item( const tripoint_bub_ms &p, const itype_id &type_id,
        const int charges, const time_point &birthday, const int damlevel, const std::set<flag_id> &flags,
        const std::string &variant, const std::string &faction ) const
{
    if( type_id.is_null() || item_is_blacklisted( type_id ) ) {
        return std::nullopt;
    }
    // migrate and spawn the item
    itype_id mig_type_id = item_controller->migrate_id( type_id );
    const time_point resolved_birthday = ( birthday == calendar::before_time_starts ) ?
                                         calendar::start_of_cataclysm_for( world() ) : birthday;
    item new_item( mig_type_id, resolved_birthday );
    ccb::domains::items::set_itype_variant( new_item,  variant, world() );
    new_item.set_owner( faction_id( faction ) );
    if( ccb::sim::random::chance( world(),  3 ) && new_item.has_flag( flag_VARSIZE ) ) {
        new_item.set_flag( flag_FIT );
    }

    if( charges && new_item.charges > 0 ) {
        //let's fail silently if we specify charges for an item that doesn't support it
        new_item.charges = charges;
    }
    new_item = ccb::domains::items::in_its_container( new_item );
    new_item.set_owner( faction_id( faction ) ); // Set faction to the container as well
    if( ( new_item.made_of( phase_id::LIQUID ) && has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) ||
        has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, p ) ) {
        return std::nullopt;
    }

    new_item.set_damage( damlevel );
    ccb::domains::items::rand_degradation( new_item, world() );
    for( const flag_id &flag : flags ) {
        new_item.set_flag( flag );
    }

    return new_item;
}


units::volume ccb::domains::maps::max_volume( map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.i_at( p ).max_volume();
}


// total volume of all the things
units::volume ccb::domains::maps::stored_volume( map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.i_at( p ).stored_volume();
}


// free space
units::volume ccb::domains::maps::free_volume( map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.i_at( p ).free_volume();
}


item_location map::add_item_or_charges_ret_loc( const tripoint_bub_ms &pos, item obj,
        bool overflow, Character *dropper )
{
    int copies = 1;
    std::pair<item *, tripoint_bub_ms> ret = ccb::domains::maps::_add_item_or_charges( *this,  pos, std::move( obj ), copies,
        overflow, dropper );
    if( ret.first != nullptr && !ret.first->is_null() ) {
        return item_location{ map_cursor{ *this, get_abs( ret.second ) }, ret.first };
    }

    return {};
}


int ccb::domains::maps::transfer_item_or_charges( map &map_self,  const tripoint_bub_ms &pos, item_location source,
                                   item prepared, Character &dropper, int source_range, bool overflow, item_location *placed )
{
    return ccb::domains::maps::transfer_item_or_charges_impl( map_self,  pos, std::move( source ), std::move( prepared ), &dropper,
                                          source_range, overflow, placed, false );
}


int ccb::domains::maps::unload_furniture_item( map &map_self,  item_location source, Character &who, item_location *placed )
{
    return source ? ccb::domains::maps::unload_furniture_item( map_self,  who.pos_bub( map_self ), source, item( *source ), who,
                                           placed ) : 0;
}


int ccb::domains::maps::unload_furniture_item( map &map_self,  const tripoint_bub_ms &destination, item_location source,
                                item portion, Character &who, item_location *placed )
{
    if( !source || source.where() != item_location::type::map || source.has_parent() ||
        !map_self.has_loaded_submap( destination ) || !map_self.inbounds( source.pos_abs() ) ) {
        return 0;
    }
    const tripoint_bub_ms origin = who.pos_bub( map_self );
    const tripoint_bub_ms pos = map_self.get_bub( source.pos_abs() );
    if( origin.z() != pos.z() || rl_dist( origin, pos ) > 1 ||
        origin.z() != destination.z() || rl_dist( origin, destination ) > 1 || !map_self.has_loaded_submap( pos ) ||
        !map_self.furn( pos )->has_flag( ter_furn_flag::TFLAG_SEALED ) ) {
        return 0;
    }
    return ccb::domains::maps::transfer_item_or_charges_impl( map_self,  destination, source, std::move( portion ), &who,
                                          1, true, placed, true );
}


int ccb::domains::maps::settle_item_on_ground( map &map_self,  const tripoint_bub_ms &pos, item_location source,
                                Character *dropper, item_location *placed )
{
    if( placed ) {
        *placed = item_location::nowhere;
    }
    if( !map_self.inbounds( pos ) || !source || source.where() != item_location::type::map ||
        source.has_parent() || source.pos_abs() != map_self.get_abs( pos ) ) {
        return 0;
    }
    if( !dropper && source->type->drop_action ) {
        if( placed ) {
            *placed = source;
        }
        return 0;
    }
    return ccb::domains::maps::transfer_item_or_charges_impl( map_self,  pos, source, item( *source ), dropper,
                                          0, true, placed, true );
}


int ccb::domains::maps::transfer_item_or_charges_impl( map &map_self,  const tripoint_bub_ms &pos, item_location source,
                                        item prepared, Character *dropper, int source_range, bool overflow,
                                        item_location *placed, bool direct_map_source )
{
    if( placed ) {
        *placed = item_location::nowhere;
    }
    if( !source || prepared.count() <= 0 || prepared.typeId() != source->typeId() ||
        prepared.count() > source->count() ||
        ( !source->count_by_charges() && prepared.count() != source->count() ) ) {
        return 0;
    }
    const auto context = map_self.get_context_reference();
    std::optional<character_action_guard> lifetime;
    if( dropper ) {
        lifetime.emplace( *dropper );
    }
    const item_source origin = direct_map_source ? item_source{} :
                               capture_item_source( *dropper, source );
    const tripoint_abs_ms direct_position = direct_map_source ? source.pos_abs() :
                                            tripoint_abs_ms::invalid;
    const tripoint_abs_ms target = map_self.get_abs( pos );
    const itype_id type = source->typeId();
    const int original_count = source->count();
    // Only actual drop actions need a snapshot to reject changes to the stack
    // or its contents before publishing the prepared payload.
    const std::optional<item> expected = prepared.type->drop_action ?
                                         std::make_optional( *source ) : std::nullopt;
    int handled = 0;
    const auto take_source = [&]( int quantity ) {
        if( !context || ( lifetime && !*lifetime ) || quantity <= 0 ) {
            return false;
        }
        item_location current;
        if( direct_map_source ) {
            if( source && source.where() == item_location::type::map && !source.has_parent() &&
                source.pos_abs() == direct_position && map_self.inbounds( direct_position ) ) {
                const map_stack items = map_self.i_at( map_self.get_bub( direct_position ) );
                if( direct_position == target || std::any_of( items.begin(), items.end(), [&]( const item & it ) {
                return &it == source.get_item();
                } ) ) {
                    current = source;
                }
            }
        } else {
            current = resolve_item_source( *dropper, map_self, origin, source_range );
        }
        if( !current || current != source || source->typeId() != type ||
            source->count() != original_count - handled ||
            source->count() < quantity ) {
            return false;
        }
        if( expected ) {
            // Canceling the activity releases its claim, but does not change
            // the item being placed by the already dispatched operation.
            item observed( *source );
            if( !observed.has_var( "activity_var" ) ) {
                for( const char *key : {
                         "activity_var", "activity_owner_id"
                     } ) {
                    if( expected->has_var( key ) ) {
                        observed.set_var( key, expected->get_var( key, "" ) );
                    }
                }
            }
            if( !observed.stacks_with( *expected, true, false, false, 0, 999, true ) ) {
                return false;
            }
        }
        if( source->count_by_charges() && source->charges > quantity ) {
            source->charges -= quantity;
            current.on_contents_changed();
        } else {
            current.remove_item();
        }
        handled += quantity;
        return true;
    };
    int copies = 1;
    const auto result = ccb::domains::maps::_add_item_or_charges( map_self,  pos, std::move( prepared ), copies, overflow, dropper,
        take_source );
    if( placed && context && result.first && !result.first->is_null() ) {
        *placed = item_location( map_cursor( map_self, map_self.get_abs( result.second ) ), result.first );
    }
    return handled;
}


item &map::add_item_or_charges( const tripoint_bub_ms &pos, item obj, bool overflow,
                                Character *dropper )
{
    int copies = 1;
    return *ccb::domains::maps::_add_item_or_charges( *this,  pos, std::move( obj ), copies, overflow, dropper ).first;
}


void ccb::domains::maps::add_corpse( map &map_self,  const tripoint_bub_ms &p )
{
    item body;

    const bool isReviveSpecial = ccb::sim::random::chance( map_self.world(),  10 );

    if( !isReviveSpecial ) {
        body = item::make_corpse();
    } else {
        body = item::make_corpse( mon_zombie );
        body.set_flag( flag_REVIVE_SPECIAL );
    }

    ccb::domains::maps::put_items_from_loc( map_self,  Item_spawn_data_default_zombie_clothes, p, calendar::turn_zero );
    if( ccb::sim::random::chance( map_self.world(),  3 ) ) {
        ccb::domains::maps::put_items_from_loc( map_self,  Item_spawn_data_default_zombie_items, p, calendar::turn_zero );
    }

    map_self.add_item_or_charges( p, body );
}


static bool is_haulable( const item &it )
{
    // Liquid cannot be picked up
    return !it.made_of_from_type( phase_id::LIQUID );
}


bool ccb::domains::maps::has_haulable_items( map &map_self,  const tripoint_bub_ms &pos )
{
    const map_stack items = map_self.i_at( pos );
    for( const item &it : items ) {
        if( is_haulable( it ) ) {
            return true;
        }
    }
    return false;
}


std::vector<item_location> ccb::domains::maps::get_haulable_items( map &map_self,  const tripoint_bub_ms &pos )
{
    std::vector<item_location> target_items;
    map_stack items = map_self.i_at( pos );
    target_items.reserve( items.size() );
    for( item &it : items ) {
        if( is_haulable( it ) ) {
            target_items.emplace_back( map_cursor( map_self, pos ), &it );
        }
    }
    return target_items;
}
