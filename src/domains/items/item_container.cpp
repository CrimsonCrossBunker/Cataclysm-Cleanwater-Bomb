/**
* This file is for container-related functions strictly in the `item` class.
*
* This file is NOT for `item_pocket` or `item_contents` function definitions;
* many of this file's functions forward to identically-named `item_pocket` or `item_contents`
* functions, which is intended.
*/

#include "domains/systems/string_formatter.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "domains/systems/translations.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/messages.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

#include "domains/items/item_container_split_internal.h"

class map;

item ccb::domains::items::in_its_container( const item &item_self, int qty,
        const ccb::sim::WorldRuntime *const world )
{
    return ccb::domains::items::in_container( item_self,
            item_self.type->default_container.value_or( itype_id::NULL_ID() ), qty,
            item_self.type->default_container_sealed, item_self.type->default_container_variant.value_or( "" ),
            world );
}

item ccb::domains::items::in_container( const item &item_self,  const itype_id &cont, int qty,
                                        bool sealed,
                                        const std::string &variant, const ccb::sim::WorldRuntime *const world )
{
    if( cont.is_null() ) {
        return item_self;
    }

    if( qty <= 0 ) {
        qty = item_self.count();
    }
    item container( cont, ccb::domains::items::birthday( item_self ), -1, world );
    if( !variant.empty() ) {
        ccb::domains::items::set_itype_variant( container,  variant, world );
    }
    if( container.is_container() || ccb::domains::items::is_estorage( container ) ) {
        ccb::domains::items::fill_with( container,  item_self, qty );
        container.invlet = item_self.invlet;
        if( sealed ) {
            ccb::domains::items::seal( container );
        }
        if( !container.has_item_with( [&cont]( const item & it ) {
        return it.typeId() == cont;
        } ) ) {
            debugmsg( "ERROR: failed to put %s in its container %s", item_self.typeId().c_str(), cont.c_str() );
            return item_self;
        }
        ccb::domains::items::add_automatic_whitelist( container );
        return container;
    }
    return item_self;
}

void ccb::domains::items::add_automatic_whitelist( item &item_self )
{
    std::vector<item_pocket *> pkts = ccb::domains::items::get_container_pockets( item_self );
    if( pkts.size() == 1 && ccb::domains::items::contents_only_one_type( item_self ) ) {
        pkts.front()->settings.whitelist_item( item_self.get_contents().first_item().typeId() );
        pkts.front()->settings.set_priority( 100 );
        pkts.front()->settings.set_collapse( true );
    }
}

void ccb::domains::items::clear_automatic_whitelist( item &item_self )
{
    std::vector<item_pocket *> pkts = ccb::domains::items::get_container_pockets( item_self );
    if( pkts.size() == 1 && !pkts.front()->settings.was_edited() ) {
        cata::flat_set<itype_id> const &wl = pkts.front()->settings.get_item_whitelist();
        if( !wl.empty() ) {
            pkts.front()->settings.clear_item( *wl.begin() );
            pkts.front()->settings.set_priority( 0 );
        }
    }
}

void ccb::domains::items::update_modified_pockets( item &item_self )
{
    std::vector<const pocket_data *> mag_or_mag_wells;
    std::vector<const pocket_data *> container_pockets;

    // Mods that supply magazine pockets via pocket_mods replace the base
    // item's mag wells (e.g. battery adapter mods).
    bool mod_supplies_mag_pockets = false;
    bool external_power_mod = false;
    for( const item *mod : ccb::domains::items::mods( item_self ) ) {
        if( item_self.is_tool() && ( mod->has_flag( flag_USE_UPS ) ||
                           mod->has_flag( flag_USES_BIONIC_POWER ) ) ) {
            external_power_mod = true;
        }
        if( mod->type->mod ) {
            for( const pocket_data &pocket : mod->type->mod->add_pockets ) {
                if( pocket.type == pocket_type::MAGAZINE ||
                    pocket.type == pocket_type::MAGAZINE_WELL ) {
                    mod_supplies_mag_pockets = true;
                    break;
                }
            }
        }
    }

    // Prevent cleanup of pockets belonging to the item base type
    for( const pocket_data &pocket : item_self.type->pockets ) {
        if( pocket.type == pocket_type::CONTAINER ) {
            container_pockets.push_back( &pocket );
        } else if( !mod_supplies_mag_pockets &&
                   ( pocket.type == pocket_type::MAGAZINE ||
                     pocket.type == pocket_type::MAGAZINE_WELL ) ) {
            const item_pocket base_pocket( &pocket );
            if( !external_power_mod || !ccb::domains::items::pocket_accepts_battery( item_self,  &base_pocket ) ) {
                mag_or_mag_wells.push_back( &pocket );
            }
        }
    }

    // Prevent cleanup of added modular pockets
    for( const item *it : item_self.get_contents().get_added_pockets() ) {
        for( const pocket_data &pocket : it->type->pockets ) {
            if( pocket.type == pocket_type::CONTAINER ) {
                container_pockets.push_back( &pocket );
            }
        }
    }

    for( const item *mod : ccb::domains::items::mods( item_self ) ) {
        if( mod->type->mod ) {
            for( const pocket_data &pocket : mod->type->mod->add_pockets ) {
                if( pocket.type == pocket_type::CONTAINER ) {
                    container_pockets.push_back( &pocket );
                } else if( pocket.type == pocket_type::MAGAZINE ||
                           pocket.type == pocket_type::MAGAZINE_WELL ) {
                    mag_or_mag_wells.push_back( &pocket );
                }
            }
        }
    }

    item_self.get_contents().update_modified_pockets( std::move( mag_or_mag_wells ), std::move( container_pockets ) );

    // A gunmod's hide_modes can remove the gun's selected mode; reselect a
    // survivor. All modes hidden leaves no selection, and shot resolution refuses.
    if( item_self.is_gun() ) {
        const std::map<gun_mode_id, gun_mode> modes = ccb::domains::items::gun_all_modes( item_self );
        if( !modes.empty() && modes.count( ccb::domains::items::gun_get_mode_id( item_self ) ) == 0 ) {
            ccb::domains::items::gun_cycle_mode( item_self );
        }
    }

    // Restamp per-pocket capacity scaling from installed mods. Reset first so
    // removing a mod restores base capacity; combine multiple mods by product.
    for( item_pocket *p : ccb::domains::items::get_pockets( item_self,  []( const item_pocket & ) {
    return true;
} ) ) {
        p->set_capacity_mult( 1.0f );
    }
    for( const item *mod : ccb::domains::items::mods( item_self ) ) {
        if( mod->type == nullptr || !mod->type->mod ) {
            continue;
        }
        for( const pocket_capacity_mod &cm : mod->type->mod->capacity_mods ) {
            item_pocket *p = ccb::domains::items::pocket_by_id( item_self,  cm.pocket );
            if( p != nullptr && p->is_type( pocket_type::MAGAZINE ) ) {
                p->set_capacity_mult( p->get_capacity_mult() * cm.multiply );
            }
        }
    }

    ccb::domains::items::validate_mod_pocket_refs( item_self );
}

void ccb::domains::items::validate_mod_pocket_refs( const item &item_self )
{
    if( !item_self.is_gun() && !item_self.is_tool() ) {
        return;
    }
    std::set<std::string> seen;
    for( const item_pocket *p : ccb::domains::items::get_pockets( item_self,  []( const item_pocket & q ) {
    return q.get_pocket_data() && !q.get_pocket_data()->pocket_id.empty();
    } ) ) {
        const std::string &id = p->get_pocket_data()->pocket_id;
        if( !seen.insert( id ).second ) {
            debugmsg( "%s has duplicate pocket id \"%s\" after mod merge", item_self.tname(), id );
        }
    }
    const auto check = [&item_self]( const std::string & id, const char *what ) {
        if( ccb::domains::items::pocket_by_id( item_self,  id ) == nullptr ) {
            debugmsg( "%s: mod %s references unknown pocket id \"%s\"", item_self.tname(), what, id );
        }
    };
    for( const item *mod : ccb::domains::items::mods( item_self ) ) {
        if( mod->type == nullptr ) {
            continue;
        }
        if( mod->type->gunmod ) {
            for( const std::pair<const gun_mode_id, std::vector<pocket_consumption_entry>> &mp :
                 mod->type->gunmod->firing_requirements.per_mode ) {
                for( const pocket_consumption_entry &e : mp.second ) {
                    check( e.pocket, "mode_firing_requirements" );
                }
            }
        }
        if( mod->type->mod ) {
            for( const pocket_consumption_mod &cm : mod->type->mod->consumption_mods ) {
                check( cm.pocket, "consumption_mods" );
            }
            for( const pocket_capacity_mod &cm : mod->type->mod->capacity_mods ) {
                const item_pocket *p = ccb::domains::items::pocket_by_id( item_self,  cm.pocket );
                if( p == nullptr ) {
                    debugmsg( "%s: mod capacity_mods references unknown pocket id \"%s\"",
                              item_self.tname(), cm.pocket );
                } else if( !p->is_type( pocket_type::MAGAZINE ) ) {
                    debugmsg( "%s: capacity_mods pocket \"%s\" is not an integral MAGAZINE; "
                              "well capacity is the loaded magazine's", item_self.tname(), cm.pocket );
                }
            }
        }
    }
}

bool ccb::domains::items::same_contents( const item &item_self,  const item &rhs )
{
    return item_self.get_contents().same_contents( rhs.get_contents() );
}

int ccb::domains::items::obtain_cost( const item &item_self,  const item &it )
{
    return item_self.get_contents().obtain_cost( it );
}

int ccb::domains::items::insert_cost( const item &item_self,  const item &it )
{
    return item_self.get_contents().insert_cost( it );
}

bool stackable_container_contents_need_split( const item &it )
{
    return ccb::internal::item_container_split::is_stackable_container_stack( it ) && !ccb::domains::items::container_type_pockets_empty( it );
}

bool split_stackable_container_contents_from_stack( item &it, item &empty_stack )
{
    if( !stackable_container_contents_need_split( it ) ) {
        return false;
    }

    const int old_charges = it.charges;
    empty_stack = it;
    it.charges = 1;
    empty_stack.charges = old_charges - 1;
    empty_stack.get_contents().clear_pockets_if( []( const item_pocket & pocket ) {
        return pocket.is_type( pocket_type::CONTAINER );
    } );
    ccb::domains::items::update_inherited_flags( it );
    ccb::domains::items::update_inherited_flags( empty_stack );
    DebugLog( D_INFO, D_MAIN ) << string_format(
                                   "Loaded stackable container %s with contents and %d charges; split off %d empty container(s).",
                                   it.tname(), old_charges, old_charges - 1 );
    return true;
}

ret_val<void> item::put_in( const item &payload, pocket_type pk_type,
                            const bool unseal_pockets, Character *carrier, const bool quiet )
{
    if( ccb::internal::item_container_split::is_stackable_container_stack( *this ) ) {
        return ret_val<void>::make_failure( _( "can't put contents into a stackable container stack" ) );
    }
    ret_val<item *> result = contents.insert_item( payload, pk_type, false, unseal_pockets );
    if( !result.success() ) {
        if( !quiet ) {
            debugmsg( "tried to put an item (%s) count (%d) in a container (%s) that cannot contain it: %s",
                      payload.typeId().str(), payload.count(), typeId().str(), result.str() );
        }
        return ret_val<void>::make_failure( result.str() );
    }
    if( pk_type == pocket_type::MOD ) {
        ccb::domains::items::update_modified_pockets( *this );
    }
    if( carrier ) {
        ccb::domains::items::bind_item_world( *( result.value() ), carrier->world() );
        ccb::domains::items::on_pickup( *(result.value()),  *carrier );
    } else if( runtime_state_.world != nullptr ) {
        ccb::domains::items::bind_item_world( *( result.value() ), runtime_state_.world );
    }
    on_contents_changed();
    return ret_val<void>::make_success( result.str() );
}

void ccb::domains::items::force_insert_item( item &item_self,  const item &it, pocket_type pk_type )
{
    item_self.get_contents().force_insert_item( it, pk_type );
    if( item_self.runtime_state().world != nullptr ) {
        bind_item_world( item_self, item_self.runtime_state().world );
    }
    item_self.on_contents_changed();
}

void item::on_contents_changed()
{
    contents.update_open_pockets();
    runtime_state_.cached_relative_encumbrance.reset();
    encumbrance_update_ = true;
    ccb::domains::items::update_inherited_flags( *this );
    runtime_state_.cached_category.timestamp = calendar::turn_max;
    if( ccb::domains::items::empty_container( *this ) ) {
        ccb::domains::items::clear_automatic_whitelist( *this );
    }
}

bool ccb::domains::items::is_collapsed( const item &item_self )
{
    return !item_self.get_contents().get_pockets( []( item_pocket const & pocket ) {
        return pocket.settings.is_collapsed() &&
               ( pocket.is_standard_type() || pocket.is_type( pocket_type::MOD ) );
    } ).empty();
}

bool ccb::domains::items::seal( item &item_self )
{
    if( ccb::domains::items::is_container_full( item_self ) ) {
        return item_self.get_contents().seal_all_pockets();
    } else {
        return false;
    }
}

bool ccb::domains::items::all_pockets_sealed( const item &item_self )
{
    return item_self.get_contents().all_pockets_sealed();
}

bool ccb::domains::items::any_pockets_sealed( const item &item_self )
{
    return item_self.get_contents().any_pockets_sealed();
}

bool item::is_container() const
{
    return contents.has_pocket_type( pocket_type::CONTAINER );
}

bool ccb::domains::items::is_container_with_restriction( const item &item_self )
{
    if( !item_self.is_container() ) {
        return false;
    }
    return item_self.get_contents().is_restricted_container();
}

bool ccb::domains::items::is_single_container_with_restriction( const item &item_self )
{
    return item_self.get_contents().is_single_restricted_container();
}

bool ccb::domains::items::has_pocket_type( const item &item_self,  pocket_type pk_type )
{
    return item_self.get_contents().has_pocket_type( pk_type );
}

bool ccb::domains::items::has_any_with( const item &item_self,  const std::function<bool( const item & )> &filter,
                         pocket_type pk_type )
{
    return item_self.get_contents().has_any_with( filter, pk_type );
}

bool ccb::domains::items::all_pockets_rigid( const item &item_self )
{
    return item_self.get_contents().all_pockets_rigid();
}

bool ccb::domains::items::container_type_pockets_empty( const item &item_self )
{
    return item_self.get_contents().container_type_pockets_empty();
}

std::vector<item_pocket *> ccb::domains::items::get_pockets( item &item_self,  const std::function<bool( const item_pocket &pocket )>
        &
        include_pocket )
{
    return item_self.get_contents().get_pockets( include_pocket );
}

std::vector<const item_pocket *> ccb::domains::items::get_pockets( const item &item_self,  const
        std::function<bool( const item_pocket &pocket )> &
        include_pocket )
{
    return item_self.get_contents().get_pockets( include_pocket );
}

std::vector<const item_pocket *> ccb::domains::items::get_container_pockets( const item &item_self )
{
    return item_self.get_contents().get_container_pockets();
}

std::vector<item_pocket *> ccb::domains::items::get_container_pockets( item &item_self )
{
    return item_self.get_contents().get_container_pockets();
}

std::vector<const item_pocket *> ccb::domains::items::get_standard_pockets( const item &item_self )
{
    return item_self.get_contents().get_standard_pockets();
}

std::vector<item_pocket *> ccb::domains::items::get_standard_pockets( item &item_self )
{
    return item_self.get_contents().get_standard_pockets();
}

std::vector<item_pocket *> ccb::domains::items::get_ablative_pockets( item &item_self )
{
    return item_self.get_contents().get_ablative_pockets();
}

std::vector<const item_pocket *> ccb::domains::items::get_ablative_pockets( const item &item_self )
{
    return item_self.get_contents().get_ablative_pockets();
}

std::vector<const item_pocket *> ccb::domains::items::get_container_and_mod_pockets( const item &item_self )
{
    return item_self.get_contents().get_container_and_mod_pockets();
}

std::vector<item_pocket *> ccb::domains::items::get_container_and_mod_pockets( item &item_self )
{
    return item_self.get_contents().get_container_and_mod_pockets();
}

void ccb::domains::items::begin_bulk_fill( item &item_self )
{
    item_self.get_contents().begin_bulk_fill();
}

void ccb::domains::items::end_bulk_fill( item &item_self )
{
    item_self.get_contents().end_bulk_fill();
}

item_pocket *ccb::domains::items::contained_where( item &item_self,  const item &contained )
{
    return item_self.get_contents().contained_where( contained );
}

const item_pocket *ccb::domains::items::contained_where( const item &item_self,  const item &contained )
{
    return ccb::domains::items::contained_where( *(const_cast<item *>( (&item_self) )),  contained );
}

bool ccb::domains::items::is_watertight_container( const item &item_self )
{
    return item_self.get_contents().can_contain_liquid( true );
}

bool ccb::domains::items::is_bucket_nonempty( const item &item_self )
{
    return !item_self.get_contents().empty() && ccb::domains::items::will_spill( item_self );
}

bool ccb::domains::items::is_container_empty( const item &item_self )
{
    return item_self.get_contents().empty();
}

bool ccb::domains::items::is_container_full( const item &item_self,  bool allow_bucket )
{
    return item_self.get_contents().full( allow_bucket );
}

bool ccb::domains::items::can_unload( const item &item_self )
{
    if( item_self.has_flag( flag_NO_UNLOAD ) ) {
        return false;
    }

    return item_self.get_contents().can_unload_liquid();
}

bool ccb::domains::items::contains_no_solids( const item &item_self )
{
    return item_self.get_contents().contains_no_solids();
}

bool ccb::domains::items::is_funnel_container( const item &item_self,  units::volume &bigger_than )
{
    if( ccb::domains::items::get_volume_capacity( item_self,  item_pocket::ok_all_containers ) <= bigger_than ) {
        return false; // skip contents check, performance
    }
    return item_self.get_contents().is_funnel_container( bigger_than );
}

units::length ccb::domains::items::max_containable_length( const item &item_self,  const bool unrestricted_pockets_only )
{
    return item_self.get_contents().max_containable_length( unrestricted_pockets_only );
}

units::length ccb::domains::items::min_containable_length( const item &item_self )
{
    return item_self.get_contents().min_containable_length();
}

units::volume ccb::domains::items::max_containable_volume( const item &item_self )
{
    return item_self.get_contents().max_containable_volume();
}

ret_val<void> ccb::domains::items::is_compatible( const item &item_self,  const item &it )
{
    if( (&item_self) == &it ) {
        // does the set of all sets contain itself?
        return ret_val<void>::make_failure();
    }
    // disallow putting portable holes into bags of holding
    if( item_self.get_contents().bigger_on_the_inside( item_self.volume() ) &&
        it.get_contents().bigger_on_the_inside( it.volume() ) ) {
        return ret_val<void>::make_failure();
    }

    return item_self.get_contents().is_compatible( it );
}

ret_val<void> ccb::domains::items::can_contain_directly( const item &item_self,  const item &it )
{
    return ccb::domains::items::can_contain( item_self,  it, false, false, true, false, item_location(), 10000000_ml, false );
}

ret_val<void> ccb::domains::items::can_contain( const item &item_self,  const item &it, const bool nested, const bool ignore_rigidity,
                                 const bool ignore_pkt_settings, const bool ignore_non_container_pocket,
                                 const item_location &parent_it,
                                 units::volume remaining_parent_volume, const bool allow_nested )
{
    int copies = 1;
    return ccb::domains::items::can_contain( item_self,  it, copies, nested, ignore_rigidity,
                        ignore_pkt_settings, ignore_non_container_pocket, parent_it,
                        remaining_parent_volume, allow_nested );
}

ret_val<void> ccb::domains::items::can_contain( const item &item_self,  const item &it, int &copies_remaining, const bool nested,
                                 const bool ignore_rigidity, const bool ignore_pkt_settings,
                                 const bool ignore_non_container_pocket, const item_location &parent_it,
                                 units::volume remaining_parent_volume,
                                 const bool allow_nested )
{
    if( copies_remaining <= 0 ) {
        return ret_val<void>::make_success();
    }
    if( (&item_self) == &it || ( parent_it.where() != item_location::type::invalid &&
                         (&item_self) == parent_it.get_item() ) ) {
        // does the set of all sets contain itself?
        // or does this already contain it?
        return ret_val<void>::make_failure( "can't put a container into itself" );
    }
    if( nested && !item_self.is_container() ) {
        return ret_val<void>::make_failure();
    }
    // disallow putting portable holes into bags of holding
    if( item_self.get_contents().bigger_on_the_inside( item_self.volume() ) &&
        it.get_contents().bigger_on_the_inside( it.volume() ) ) {
        return ret_val<void>::make_failure();
    }

    if( allow_nested ) {
        for( const item_pocket *pkt : item_self.get_contents().get_container_pockets() ) {
            if( pkt->empty() ) {
                continue;
            }

            // early exit for max length no nested item is gonna fix this
            if( pkt->max_containable_length() < it.length() ) {
                continue;
            }

            // If the current pocket has restrictions or blacklists the item or is a holster,
            // try the nested pocket regardless of whether it's soft or rigid.
            const bool ignore_nested_rigidity =
                !pkt->settings.accepts_item( it ) ||
                !pkt->get_pocket_data()->get_flag_restrictions().empty() || pkt->is_holster();
            units::volume remaining_volume = pkt->remaining_volume();
            for( const item *internal_it : pkt->all_items_top() ) {
                const int copies_remaining_before = copies_remaining;
                auto ret = ccb::domains::items::can_contain( *(internal_it),  it, copies_remaining, true, ignore_nested_rigidity,
                                                     ignore_pkt_settings, ignore_non_container_pocket, parent_it,
                                                     remaining_volume );
                if( copies_remaining <= 0 ) {
                    return ret;
                }
                if( copies_remaining_before != copies_remaining ) {
                    remaining_volume = pkt->remaining_volume();
                }
            }
        }
    }

    return nested && !ignore_rigidity
           ? item_self.get_contents().can_contain_rigid( it, copies_remaining, ignore_pkt_settings,
                                         ignore_non_container_pocket )
           : item_self.get_contents().can_contain( it, copies_remaining, ignore_pkt_settings, ignore_non_container_pocket,
                                   remaining_parent_volume );
}
