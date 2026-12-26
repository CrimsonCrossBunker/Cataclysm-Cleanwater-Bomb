#include "item_sub_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

using namespace ccb::internal::item_sub_split;

std::optional<item_pocket::item_position> item_pocket::extract_item_to(
    const item &it, std::list<item> &escrow )
{
    if( !escrow.empty() || bulk_fill_volume || !it.uid().is_valid() ) {
        return std::nullopt;
    }
    const auto found = std::find_if( contents.begin(), contents.end(), [&it]( const item & entry ) {
        return &entry == &it;
    } );
    if( found == contents.end() ) {
        return std::nullopt;
    }
    item_position position;
    position.source = this;
    position.uid = it.uid().get_value();
    if( found != contents.begin() ) {
        position.previous_uid = std::prev( found )->uid().get_value();
    }
    const auto next = std::next( found );
    if( next != contents.end() ) {
        position.next_uid = next->uid().get_value();
    }
    escrow.splice( escrow.end(), contents, found );
    return position;
}

bool item_pocket::restore_item_from( std::list<item> &escrow, const item_position &position )
{
    if( position.source != this || bulk_fill_volume || escrow.size() != 1 ||
        position.uid <= 0 || escrow.front().uid().get_value() != position.uid ) {
        return false;
    }
    auto insertion = contents.end();
    if( position.next_uid != 0 ) {
        insertion = std::find_if( contents.begin(), contents.end(), [&position]( const item & entry ) {
            return entry.uid().get_value() == position.next_uid;
        } );
        if( insertion == contents.end() ) {
            return false;
        }
    }
    const std::int64_t previous_uid = insertion == contents.begin() ? 0 :
                                      std::prev( insertion )->uid().get_value();
    if( previous_uid != position.previous_uid ) {
        return false;
    }
    const bool duplicate = std::any_of( contents.begin(), contents.end(),
    [&position]( const item & entry ) {
        return entry.uid().get_value() == position.uid;
    } );
    if( duplicate ) {
        return false;
    }
    contents.splice( insertion, escrow, escrow.begin() );
    return true;
}

std::optional<item> item_pocket::remove_item( const item &it )
{
    item ret( it );
    const size_t sz = contents.size();
    contents.remove_if( [&it]( const item & rhs ) {
        return &rhs == &it;
    } );
    if( sz == contents.size() ) {
        return std::nullopt;
    } else {
        return ret;
    }
}

bool item_pocket::remove_internal( const std::function<bool( item & )> &filter,
                                   int &count, std::list<item> &res )
{
    for( auto it = contents.begin(); it != contents.end(); ) {
        if( filter( *it ) ) {
            res.splice( res.end(), contents, it++ );
            if( --count == 0 ) {
                return true;
            }
        } else {
            ccb::domains::items::remove_internal( *( it ),  filter, count, res );
            ++it;
        }
    }
    return false;
}

std::optional<item> item_pocket::remove_item( const item_location &it )
{
    if( !it ) {
        return std::nullopt;
    }
    return remove_item( *it );
}

static void move_to_parent_pocket_recursive( map &here, const tripoint_bub_ms &pos, item &it,
        const item_location &loc, Character *carrier )
{
    if( loc ) {
        item_pocket *parent_pocket = loc.parent_pocket();
        if( parent_pocket && parent_pocket->can_contain( it ).success() ) {
            if( carrier ) {
                carrier->add_msg_if_player( m_bad, _( "Your %1$s falls into your %2$s." ),
                                            it.display_name(), ccb::domains::items::label( *( loc.parent_item() ),  1 ) );
            }
            parent_pocket->insert_item( it );
            return;
        }
        if( loc.where() == item_location::type::container ) {
            move_to_parent_pocket_recursive( here, pos, it, loc.parent_item(), carrier );
            return;
        }
    }

    if( carrier ) {
        carrier->invalidate_weight_carried_cache();
        carrier->add_msg_player_or_npc( m_bad, _( "Your %s falls to the ground." ),
                                        _( "<npcname>'s %s falls to the ground." ), it.display_name() );
    } else {
        // TODO: Make operation map aware.
        const map &bubble_map = here.world() ? here.bubble_map() : here;
        add_msg_if_player_sees( here.world(), bubble_map.get_bub( here.get_abs( pos ) ), m_bad,
                                _( "The %s falls to the ground." ),
                                it.display_name() );
    }
    here.add_item_or_charges( pos, it );
}

void item_pocket::overflow( map &here, const tripoint_bub_ms &pos, const item_location &loc )
{
    if( is_type( pocket_type::MOD ) || is_type( pocket_type::CORPSE ) ||
        is_type( pocket_type::CABLE ) ||
        is_type( pocket_type::E_FILE_STORAGE ) ) {
        return;
    }
    if( empty() ) {
        // no items to overflow
        return;
    }

    // overflow recursively
    for( item &it : contents ) {
        if( loc ) {
            item_location content_loc( loc, &it );
            content_loc.overflow( here );
        } else {
            ccb::domains::items::overflow( it,  here, pos );
        }
    }

    Character *carrier = loc.carrier();

    // first remove items that shouldn't be in there anyway
    std::unordered_map<itype_id, bool> contained_type_validity;
    for( auto iter = contents.begin(); iter != contents.end(); ) {

        // if item has any contents, check it individually
        if( !iter->get_contents().empty_with_no_mods() ) {
            if( !is_type( pocket_type::MIGRATION ) && can_contain( *iter, true ).success() ) {
                ++iter;
            } else {
                move_to_parent_pocket_recursive( here, pos, *iter, loc, carrier );
                iter = contents.erase( iter );
            }
            continue;
        }

        // otherwise, use cached results per item type
        auto cont_copy_type = contained_type_validity.emplace( iter->typeId(), true );
        if( cont_copy_type.second ) {
            cont_copy_type.first->second = !is_type( pocket_type::MIGRATION ) &&
                                           can_contain( *iter, true ).success();
        }
        if( cont_copy_type.first->second ) {
            ++iter;
        } else {
            move_to_parent_pocket_recursive( here, pos, *iter, loc, carrier );
            iter = contents.erase( iter );
        }
    }

    if( empty() ) {
        // we've removed the migration pockets and items that didn't fit
        return;
    }

    if( !data->ammo_restriction.empty() ) {
        const ammotype contained_ammotype = contents.front().ammo_type();
        const auto ammo_iter = data->ammo_restriction.find( contained_ammotype );
        if( ammo_iter == data->ammo_restriction.end() ) {
            // only one ammotype is allowed in an ammo restricted pocket
            // so if the first one is wrong, they're all wrong
            spill_contents( &here, pos );
            return;
        }
        int total_qty = 0;
        for( auto iter = contents.begin(); iter != contents.end(); ) {
            item &ammo = *iter;
            total_qty += ammo.count();
            const int overflow_count = total_qty - ammo_iter->second;
            if( overflow_count > 0 ) {
                ammo.charges -= overflow_count;
                item dropped_ammo( ammo.typeId(), ccb::domains::items::birthday( ammo ), overflow_count );
                move_to_parent_pocket_recursive( here, pos, *iter, loc, carrier );
                total_qty -= overflow_count;
            }
            if( ammo.count() == 0 ) {
                iter = contents.erase( iter );
            } else {
                ++iter;
            }
        }
        // return early, the rest of this function checks against volume and weight
        // and ammo_restriction is an override
        return;
    }

    if( remaining_volume() < 0_ml ) {
        contents.sort( []( const item & left, const item & right ) {
            return left.volume() > right.volume();
        } );
        while( remaining_volume() < 0_ml && !contents.empty() ) {
            move_to_parent_pocket_recursive( here, pos, contents.front(), loc, carrier );
            contents.pop_front();
        }
    }
    if( remaining_weight() < 0_gram ) {
        contents.sort( []( const item & left, const item & right ) {
            return left.weight() > right.weight();
        } );
        while( remaining_weight() < 0_gram && !contents.empty() ) {
            move_to_parent_pocket_recursive( here, pos, contents.front(), loc, carrier );
            contents.pop_front();
        }
    }
}

void item_pocket::on_pickup( Character &guy, item *avoid )
{
    if( will_spill() ) {
        while( !empty() ) {
            const size_t before_size = contents.size();
            const int before_charges = contents.front().charges;
            handle_liquid_or_spill( guy, avoid );
            if( !empty() && contents.size() == before_size &&
                contents.front().charges == before_charges ) {
                break;
            }
        }
        restack();
    }
}

void item_pocket::on_contents_changed()
{
    unseal();
    restack();
}

bool item_pocket::spill_contents( const tripoint_bub_ms &pos )
{
    map *here = nullptr;
    for( const item &it : contents ) {
        if( it.runtime_state().world != nullptr &&
            it.runtime_state().world->active_map_context() != nullptr ) {
            here = &it.runtime_state().world->current_map();
            break;
        }
    }
    return item_pocket::spill_contents( here, pos );
}

bool item_pocket::spill_contents( map *here, const tripoint_bub_ms &pos )
{
    if( here == nullptr || is_type( pocket_type::E_FILE_STORAGE ) ||
        is_type( pocket_type::CORPSE ) || is_type( pocket_type::CABLE ) ) {
        return false;
    }

    for( item &it : contents ) {
        here->add_item_or_charges( pos, it );
    }

    contents.clear();
    return true;
}

void item_pocket::clear_items()
{
    contents.clear();
}

void item_pocket::move_contents_to( item_pocket &destination )
{
    destination.contents.splice( destination.contents.end(), contents );
}

bool item_pocket::has_item( const item &it ) const
{
    return contents.end() !=
    std::find_if( contents.begin(), contents.end(), [&it]( const item & e ) {
        return &it == &e || e.has_item( it );
    } );
}

item *item_pocket::get_item_with( const std::function<bool( const item & )> &filter )
{
    for( item &it : contents ) {
        if( filter( it ) ) {
            return &it;
        }
    }
    return nullptr;
}

const item *item_pocket::get_item_with( const std::function<bool( const item & )> &filter ) const
{
    for( const item &it : contents ) {
        if( filter( it ) ) {
            return &it;
        }
    }
    return nullptr;
}

void item_pocket::remove_items_if( const std::function<bool( item & )> &filter )
{
    contents.remove_if( filter );
    on_contents_changed();
}

void item_pocket::process( map &here, Character *carrier, const tripoint_bub_ms &pos,
                           float insulation,
                           temperature_flag flag, float spoil_multiplier_parent, bool watertight_container )
{
    for( auto iter = contents.begin(); iter != contents.end(); ) {
        if( ccb::domains::items::process( *( iter ),  here, carrier, pos, insulation, flag,
                                          // spoil multipliers on pockets are not additive or multiplicative, they choose the best
                                          std::min( spoil_multiplier_parent, spoil_multiplier() ),
                                          watertight_container || can_contain_liquid( false ) ) ) {
            ccb::domains::items::spill_contents( *( iter ),  &here, pos );
            iter = contents.erase( iter );
        } else {
            ++iter;
        }
    }
}

void item_pocket::leak( map &here, Character *carrier, const tripoint_bub_ms &pos,
                        item_pocket *pocke )
{
    std::vector<item *> erases;
    for( auto iter = contents.begin(); iter != contents.end(); ) {
        if( ccb::domains::items::leak( *( iter ),  here, carrier, pos, this ) ) {
            if( watertight() ) {
                ++iter;
                continue;
            }
            item *it = &*iter;

            if( pocke != nullptr ) {
                if( pocke->watertight() ) {
                    ++iter;
                    continue;
                }
                pocke->add( *it );
            } else {
                iter->unset_flag( flag_FROM_FROZEN_LIQUID );
                ccb::domains::items::on_drop( *( iter ), pos, here, carrier );
                here.add_item_or_charges( pos, *iter );
                if( carrier != nullptr ) {
                    carrier->invalidate_weight_carried_cache();
                    carrier->add_msg_if_player( _( "Liquid leaked out from the %s and dripped onto the ground!" ),
                                                this->get_name() );
                }
            }
            iter = contents.erase( iter );
        } else {
            ++iter;
        }
    }
}

bool item_pocket::is_default_state() const
{
    return empty() && settings.is_null() && !sealable();
}

bool item_pocket::empty() const
{
    return contents.empty();
}

bool item_pocket::full( bool allow_bucket ) const
{
    if( contents.empty() ) {
        return false;
    }

    if( !allow_bucket && will_spill() ) {
        return true;
    }

    if( is_type( pocket_type::MAGAZINE ) && !data->ammo_restriction.empty() ) {
        // Fullness from remaining ammo capacity instead of volume
        for( const item &it : contents ) {
            if( it.has_flag( flag_CASING ) ) {
                continue;
            } else {
                return remaining_ammo_capacity( it.ammo_type() ) == 0;
            }
        }
        return false;
    }

    if( remaining_volume() == 0_ml ) {
        return true;
    }

    if( remaining_capacity_for_item( contents.front() ) == 0 ) {
        bool has_only_one_type = true;
        // maybe there is a better way?
        for( const item &it : contents ) {
            if( it.type->id != contents.front().type->id ) {
                has_only_one_type = false;
                break;
            }
        }
        return has_only_one_type;
    }

    return false;
}

bool item_pocket::rigid() const
{
    return data->rigid;
}

bool item_pocket::watertight() const
{
    return data->watertight;
}

bool item_pocket::transparent() const
{
    return data->transparent || ( data->open_container && !sealed() );
}

bool item_pocket::is_standard_type() const
{
    return data->type == pocket_type::CONTAINER ||
           data->type == pocket_type::MAGAZINE ||
           data->type == pocket_type::MAGAZINE_WELL;
}

bool item_pocket::is_container_like_type() const
{
    return is_standard_type() || data->type == pocket_type::E_FILE_STORAGE;
}

bool item_pocket::is_forbidden() const
{
    return data->forbidden;
}

bool item_pocket::airtight() const
{
    return data->airtight;
}

bool item_pocket::inherits_flags() const
{
    return data->inherits_flags;
}

bool item_pocket::allows_speedloader( const itype_id &speedloader_id ) const
{
    if( data->allowed_speedloaders.empty() ) {
        return false;
    } else {
        return data->allowed_speedloaders.count( speedloader_id );
    }
}

const pocket_data *item_pocket::get_pocket_data() const
{
    return data;
}

static bool is_invalid_stackable_container_payload( const item &it )
{
    return it.count_by_charges() && it.charges > 1 &&
           it.is_container() && !ccb::domains::items::container_type_pockets_empty( it );
}

void item_pocket::add( const item &it, item **ret )
{
    if( is_invalid_stackable_container_payload( it ) ) {
        debugmsg( "tried to add stackable container stack with contents to a pocket: %s", it.tname() );
        if( ret != nullptr ) {
            *ret = nullptr;
        }
        return;
    }
    contents.push_back( it );
    if( ret == nullptr ) {
        restack();
    } else {
        *ret = restack( &contents.back() );
    }
    if( bulk_fill_volume ) {
        *bulk_fill_volume += it.volume();
        *bulk_fill_weight += it.weight();
    }
}

void item_pocket::add( const item &it, const int copies, std::vector<item *> &added )
{
    if( is_invalid_stackable_container_payload( it ) ) {
        debugmsg( "tried to add stackable container stack with contents to a pocket: %s", it.tname() );
        return;
    }
    for( auto iter = contents.insert( contents.end(), copies, it ); iter != contents.end(); iter++ ) {
        added.push_back( &*iter );
    }
    if( bulk_fill_volume ) {
        *bulk_fill_volume += it.volume() * copies;
        *bulk_fill_weight += it.weight() * copies;
    }
}

bool item_pocket::can_unload_liquid() const
{
    if( contents.size() != 1 ) {
        return true;
    }

    const item &cts = contents.front();
    bool cts_is_frozen_liquid = cts.made_of_from_type( phase_id::LIQUID ) &&
                                cts.made_of( phase_id::SOLID );
    return will_spill() || !cts_is_frozen_liquid;
}

int item_pocket::fill_with( const item &contained, Character &guy, int amount,
                            bool allow_unseal, bool ignore_settings )
{
    int num_contained = 0;

    if( !contained.count_by_charges() || amount <= 0 ) {
        return 0;
    }
    if( !ignore_settings && ( !settings.accepts_item( contained ) ||
                              ( ( guy.world() != nullptr &&
                                  guy.world()->controls() != nullptr ? guy.world()->controls()->controlled(
                                      guy ) : guy.has_native_player_control() ) &&
                                settings.is_disabled( guy.world() ) ) ) ) {
        return 0;
    }
    if( !allow_unseal && sealed() ) {
        return 0;
    }

    item contained_item( contained );
    item_location loc;
    ammotype ammo = contained.ammo_type();
    if( ammo_capacity( ammo ) ) {
        contained_item.charges = std::min( amount - num_contained,
                                           remaining_ammo_capacity( ammo ) );
    } else {
        contained_item.charges = std::min( { amount - num_contained,
                                             charges_per_remaining_volume( contained_item ),
                                             charges_per_remaining_weight( contained_item )
                                           } );
    }
    if( contained_item.charges == 0 ) {
        return 0;
    }

    ccb::domains::items::handle_pickup_ownership( contained_item,  guy );
    ret_val<item *> result = insert_item( contained_item );
    if( !result.success() ) {
        debugmsg( "charges per remaining pocket volume does not fit in that very volume" );
        return 0;
    }

    num_contained += contained_item.charges;
    if( allow_unseal ) {
        unseal();
    }
    ccb::domains::items::on_pickup( *( result.value() ),  guy );
    return num_contained;
}

std::list<item> &item_pocket::edit_contents()
{
    return contents;
}

namespace
{
item *restack_inserted_charge( std::list<item> &contents, std::list<item>::iterator inserted_it,
                               const bool into_bottom )
{
    if( !into_bottom ) {
        for( auto other = std::next( inserted_it ); other != contents.end(); ) {
            if( other->count_by_charges() && ccb::domains::items::combine( *inserted_it, *other ) ) {
                other = contents.erase( other );
            } else {
                ++other;
            }
        }
        return &*inserted_it;
    }
    for( auto other = contents.begin(); other != inserted_it; ++other ) {
        if( other->count_by_charges() && ccb::domains::items::combine( *other, *inserted_it ) ) {
            contents.erase( inserted_it );
            return &*other;
        }
    }
    return &*inserted_it;
}
} // namespace

ret_val<item *> item_pocket::insert_item( const item &it,
        const bool into_bottom, bool restack_charges, bool ignore_contents, bool already_checked )
{
    if( is_invalid_stackable_container_payload( it ) ) {
        return ret_val<item *>::make_failure( nullptr,
                                              _( "can't put a stackable container stack with contents in a pocket" ) );
    }
    if( !already_checked ) {
        ret_val<item_pocket::contain_code> containable = can_contain( it, ignore_contents );
        if( !containable.success() ) {
            return ret_val<item *>::make_failure( nullptr, containable.str() );
        }
    }

    item *inserted = nullptr;
    std::list<item>::iterator inserted_it;
    if( !into_bottom ) {
        contents.push_front( it );
        inserted_it = contents.begin();
    } else {
        contents.push_back( it );
        inserted_it = std::prev( contents.end() );
    }
    inserted = &*inserted_it;
    if( restack_charges && it.count_by_charges() && contents.size() > 1 ) {
        inserted = ( bulk_fill_volume.has_value() && !is_type( pocket_type::MAGAZINE ) ) ?
                   restack_inserted_charge( contents, inserted_it, into_bottom ) :
                   restack( inserted );
    }
    if( bulk_fill_volume ) {
        // restack conserves total volume/weight, so the inserted item's own
        // contribution is the delta regardless of any merge.
        *bulk_fill_volume += it.volume();
        *bulk_fill_weight += it.weight();
    }
    return ret_val<item *>::make_success( inserted );
}

ret_val<item *> item_pocket::insert_item( item &&it,
        const bool into_bottom, bool restack_charges, bool ignore_contents, bool already_checked )
{
    if( is_invalid_stackable_container_payload( it ) ) {
        return ret_val<item *>::make_failure( nullptr,
                                              _( "can't put a stackable container stack with contents in a pocket" ) );
    }
    if( !already_checked ) {
        ret_val<item_pocket::contain_code> containable = can_contain( it, ignore_contents );
        if( !containable.success() ) {
            return ret_val<item *>::make_failure( nullptr, containable.str() );
        }
    }

    const units::volume inserted_volume = it.volume();
    const units::mass inserted_weight = it.weight();
    item *inserted = nullptr;
    std::list<item>::iterator inserted_it;
    if( !into_bottom ) {
        contents.push_front( std::move( it ) );
        inserted_it = contents.begin();
    } else {
        contents.push_back( std::move( it ) );
        inserted_it = std::prev( contents.end() );
    }
    inserted = &*inserted_it;
    if( restack_charges && inserted->count_by_charges() && contents.size() > 1 ) {
        inserted = ( bulk_fill_volume.has_value() && !is_type( pocket_type::MAGAZINE ) ) ?
                   restack_inserted_charge( contents, inserted_it, into_bottom ) :
                   restack( inserted );
    }
    if( bulk_fill_volume ) {
        // restack conserves total volume/weight, so the inserted item's own
        // contribution is the delta regardless of any merge.
        *bulk_fill_volume += inserted_volume;
        *bulk_fill_weight += inserted_weight;
    }
    return ret_val<item *>::make_success( inserted );
}

