#include "item_sub_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::item_sub_split;

static int charges_per_volume_recursive( const units::volume &max_item_volume,
        const item &it )
{
    int min_charges = item::INFINITE_CHARGES;

    if( !ccb::domains::items::is_soft( it ) ) {
        return ccb::domains::items::charges_per_volume( it,  max_item_volume );
    }

    for( const item *content : it.all_items_top() ) {
        min_charges = std::min( min_charges, charges_per_volume_recursive( max_item_volume, *content ) );
        if( min_charges == 0 ) {
            return 0;
        }
    }

    return min_charges;
}

ret_val<item_pocket::contain_code> item_pocket::is_compatible( const item &it ) const
{
    if( data->type == pocket_type::MIGRATION ) {
        // migration pockets need to always succeed
        return ret_val<item_pocket::contain_code>::make_success();
    }

    if( data->type == pocket_type::MOD ) {
        if( ccb::domains::items::is_toolmod( it ) || it.is_gunmod() ) {
            return ret_val<item_pocket::contain_code>::make_success();
        } else {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_MOD, _( "only mods can go into mod pocket" ) );
        }
    }

    if( data->type == pocket_type::CORPSE ) {
        // corpses can't have items stored in them the normal way,
        // we simply don't want them to "spill"
        return ret_val<item_pocket::contain_code>::make_success();
    }
    if( data->type == pocket_type::E_FILE_STORAGE ) {
        if( ccb::domains::items::is_estorable( it ) ) {
            return ret_val<item_pocket::contain_code>::make_success();
        } else {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_MOD, _( "only books, e-scannable items can go into e-file pocket" ) );
        }
    }

    if( data->type == pocket_type::CABLE ) {
        if( it.has_flag( flag_CABLE_SPOOL ) ) {
            return ret_val<item_pocket::contain_code>::make_success();
        } else {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_MOD, _( "only cables can go into cable pocket" ) );
        }
    }

    if( it.has_flag( flag_NO_UNWIELD ) ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_MOD, _( "cannot unwield item" ) );
    }

    if( !data->item_id_restriction.empty() || !data->get_flag_restrictions().empty() ||
        !data->material_restriction.empty() ) {
        if( data->item_id_restriction.count( it.typeId() ) == 0 &&
            !it.has_any_flag( data->get_flag_restrictions() ) &&
            !data->material_restriction.count( ccb::domains::items::get_base_material( it ).id ) ) {
            return ret_val<item_pocket::contain_code>::make_failure( contain_code::ERR_FLAG,
                    _( "holster does not accept this item type or form factor" ) );
        }
    }

    // ammo restriction overrides item volume/weight and watertight/airtight data
    if( !data->ammo_restriction.empty() ) {
        if( !it.is_ammo() ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_AMMO, _( "item is not ammunition" ) );
        }

        const auto ammo_restriction_iter = data->ammo_restriction.find( it.ammo_type() );

        if( ammo_restriction_iter == data->ammo_restriction.end() ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_AMMO, _( "item is not the correct ammo type" ) );
        }

        return ret_val<item_pocket::contain_code>::make_success();
    }

    if( it.made_of( phase_id::LIQUID ) ) {
        if( !data->watertight && !it.has_flag( flag_FROM_FROZEN_LIQUID ) ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_LIQUID, _( "can't contain liquid" ) );
        }
    }
    if( it.made_of( phase_id::GAS ) ) {
        if( !data->airtight ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_GAS, _( "can't contain gas" ) );
        }
    }

    // liquids and gases avoid the size limit altogether
    // soft items also avoid the size limit
    // count_by_charges items check volume of single charge
    if( !it.made_of( phase_id::LIQUID ) && !it.made_of( phase_id::GAS ) &&
        !ccb::domains::items::is_frozen_liquid( it ) && data->max_item_volume &&
        !charges_per_volume_recursive( *data->max_item_volume, it ) ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_BIG, _( "item is too big" ) );
    }
    if( it.length() > data->max_item_length ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_BIG, _( "item is too long" ) );
    }

    if( it.length() < data->min_item_length ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_SMALL, _( "item is too short" ) );
    }

    if( ( it.count_by_charges() ? it.volume( false, false, 1 ) : it.volume() )
        < data->min_item_volume ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_SMALL, _( "item is too small" ) );
    }
    return ret_val<item_pocket::contain_code>::make_success();
}

ret_val<item_pocket::contain_code> item_pocket::can_contain( const item &it,
        int &copies_remaining, bool ignore_contents ) const
{
    return _can_contain( it, copies_remaining, ignore_contents );
}

ret_val<item_pocket::contain_code> item_pocket::can_contain( const item &it,
        bool ignore_contents ) const
{
    int copies = 1;
    return _can_contain( it, copies, ignore_contents );
}

namespace
{

ret_val<item_pocket::contain_code> check_pocket_phase_mixing(
    const pocket_data &data, const std::list<item> &contents, const item &it )
{
    const size_t pocket_size = contents.size();
    if( it.made_of( phase_id::LIQUID ) ) {
        if( pocket_size != 0 && !ccb::domains::items::can_combine( contents.front(), it ) &&
            data.watertight ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       item_pocket::contain_code::ERR_LIQUID, _( "can't mix liquid with contained item" ) );
        }
    } else if( pocket_size == 1 && !ccb::domains::items::is_frozen_liquid( it ) &&
               contents.front().made_of( phase_id::LIQUID ) && data.watertight ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   item_pocket::contain_code::ERR_LIQUID, _( "can't put non liquid into pocket with liquid" ) );
    }

    if( ccb::domains::items::is_frozen_liquid( it ) ) {
        if( pocket_size != 0 && !ccb::domains::items::can_combine( contents.front(), it ) &&
            data.watertight ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       item_pocket::contain_code::ERR_LIQUID,
                       _( "can't mix frozen liquid with contained item in the watertight container" ) );
        }
    } else if( data.watertight ) {
        if( pocket_size == 1 && ccb::domains::items::is_frozen_liquid( contents.front() ) &&
            !ccb::domains::items::can_combine( contents.front(), it ) ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       item_pocket::contain_code::ERR_LIQUID,
                       _( "can't mix item with contained frozen liquid in the watertight container" ) );
        }
    }

    if( it.made_of( phase_id::GAS ) ) {
        if( pocket_size != 0 && !ccb::domains::items::can_combine( contents.front(), it ) ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       item_pocket::contain_code::ERR_GAS, _( "can't mix gas with contained item" ) );
        }
    } else if( pocket_size == 1 && contents.front().made_of( phase_id::GAS ) ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   item_pocket::contain_code::ERR_GAS, _( "can't put non gas into pocket with gas" ) );
    }

    return ret_val<item_pocket::contain_code>::make_success();
}

ret_val<item_pocket::contain_code> check_ablative_pocket_contain(
    const std::list<item> &contents, const std::set<sub_bodypart_id> &no_rigid,
    const item &it, int &copies_remaining )
{
    if( !contents.empty() ) {
        if( ccb::domains::items::can_combine( contents.front(), it ) ) {
            // Only items with charges can succeed here.
            return ret_val<item_pocket::contain_code>::make_success();
        }
        return ret_val<item_pocket::contain_code>::make_failure(
                   item_pocket::contain_code::ERR_NO_SPACE, _( "ablative pocket already contains a plate" ) );
    }

    if( ccb::domains::items::is_rigid( it ) ) {
        for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( it ) ) {
            if( ccb::domains::items::is_bp_rigid( it, sbp ) &&
                std::count( no_rigid.begin(), no_rigid.end(), sbp ) != 0 ) {
                return ret_val<item_pocket::contain_code>::make_failure(
                           item_pocket::contain_code::ERR_NO_SPACE,
                           _( "ablative pocket is being worn with hard armor can't support hard plate" ) );
            }
        }
    }
    copies_remaining = std::max( 0, copies_remaining - 1 );
    return ret_val<item_pocket::contain_code>::make_success();
}

} // namespace

ret_val<item_pocket::contain_code> item_pocket::_can_contain( const item &it,
        int &copies_remaining, const bool ignore_contents ) const
{
    ret_val<item_pocket::contain_code> compatible = is_compatible( it );

    if( copies_remaining <= 0 ) {
        return ret_val<item_pocket::contain_code>::make_success();
    }
    // To prevent debugmsg. Casings can only be inserted in a magazine during firing.
    if( data->type == pocket_type::MAGAZINE && it.has_flag( flag_CASING ) ) {
        copies_remaining = 0;
        return ret_val<item_pocket::contain_code>::make_success();
    }

    if( !compatible.success() ) {
        return compatible;
    }
    if( !is_standard_type() ) {
        copies_remaining = 0;
        return ret_val<item_pocket::contain_code>::make_success();
    }

    ret_val<item_pocket::contain_code> phase_check = check_pocket_phase_mixing( *data, contents, it );
    if( !phase_check.success() ) {
        return phase_check;
    }

    if( ignore_contents ) {
        // Skip all the checks against other pocket contents.
        if( it.weight() > weight_capacity() ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_TOO_HEAVY, _( "item is too heavy" ) );
        }
        if( it.volume() > volume_capacity() ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_TOO_BIG, _( "item is too big" ) );
        }
        return ret_val<item_pocket::contain_code>::make_success();
    }

    if( data->type == pocket_type::MAGAZINE && !empty() ) {
        for( const item &contained : contents ) {
            if( contained.has_flag( flag_CASING ) ) {
                continue;
            } else if( contained.ammo_type() != it.ammo_type() ) {
                return ret_val<item_pocket::contain_code>::make_failure(
                           contain_code::ERR_NO_SPACE, _( "can't mix different ammo" ) );
            }
        }
    }

    if( data->ablative ) {
        return check_ablative_pocket_contain( contents, no_rigid, it, copies_remaining );
    }

    if( data->holster && !contents.empty() ) {
        if( ccb::domains::items::can_combine( contents.front(), it ) ) {
            // Only items with charges can succeed here.
            return ret_val<item_pocket::contain_code>::make_success();
        } else {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_NO_SPACE, _( "holster already contains an item" ) );
        }
    }

    if( !data->ammo_restriction.empty() ) {
        const ammotype it_ammo = it.ammo_type();
        if( it.count() > remaining_ammo_capacity( it_ammo ) ) {
            return ret_val<item_pocket::contain_code>::make_failure(
                       contain_code::ERR_NO_SPACE, _( "tried to put too many charges of ammo in item" ) );
        }
        // ammo restriction overrides item volume/weight and watertight/airtight data
        copies_remaining = std::max( 0, copies_remaining - remaining_ammo_capacity( it_ammo ) );
        return ret_val<item_pocket::contain_code>::make_success();
    }

    units::mass weight = it.weight();
    if( weight > weight_capacity() ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_HEAVY, _( "item is too heavy" ) );
    }
    units::volume volume = it.volume();
    if( volume > volume_capacity() ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_TOO_BIG, _( "item is too big" ) );
    }

    int fallback_capacity = it.count_by_charges() ? it.charges : copies_remaining;
    int copy_weight_capacity = weight <= 0_gram ? fallback_capacity :
                               charges_per_remaining_weight( it );
    int copy_volume_capacity = volume <= 0_ml ? fallback_capacity :
                               charges_per_remaining_volume( it );

    if( copy_weight_capacity < it.count() ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_CANNOT_SUPPORT, _( "pocket is holding too much weight" ) );
    }
    if( copy_volume_capacity < it.count() ) {
        return ret_val<item_pocket::contain_code>::make_failure(
                   contain_code::ERR_NO_SPACE, _( "not enough space" ) );
    }

    if( copies_remaining > 1 ) {
        int how_many_copies_fit = std::min( { data->holster ? 1 : copies_remaining, copy_weight_capacity, copy_volume_capacity } );
        copies_remaining -= how_many_copies_fit;
    } else {
        copies_remaining = 0;
    }

    return ret_val<item_pocket::contain_code>::make_success();
}

bool item_pocket::can_contain_liquid( bool held_or_ground ) const
{
    if( held_or_ground ) {
        return data->watertight;
    } else {
        if( will_spill() ) {
            return false;
        }
        return data->watertight;
    }
}

bool item_pocket::contains_phase( phase_id phase ) const
{
    return !empty() && contents.front().made_of( phase );
}

bool item_pocket::can_reload_with( const item &ammo, const bool now ) const
{
    if( is_type( pocket_type::CONTAINER ) ) {
        // Only watertight container pockets are reloadable
        if( !watertight() ) {
            return false;
        }

        // CONTAINER pockets can reload liquids only
        if( !ammo.made_of( phase_id::LIQUID ) ) {
            return false;
        }
    }

    if( ammo.has_flag( flag_SPEEDLOADER ) ) {
        // The speedloader needs to be compatible,
        // The ammo in it needs to be compatible,
        // and the opcket needs to have enough space (except casings)
        return allows_speedloader( ammo.typeId() ) &&
               is_compatible( ccb::domains::items::loaded_ammo( ammo ) ).success() &&
               ( remaining_ammo_capacity( ccb::domains::items::loaded_ammo( ammo ).ammo_type() ) >= ammo.ammo_remaining( ) );
    }

    if( ammo.has_flag( flag_SPEEDLOADER_CLIP ) ) {
        // The speedloader clip needs to be compatible,
        // The ammo in it needs to be compatible,
        // and the pocket don't needs have enough space (except casings(if any))
        return allows_speedloader( ammo.typeId() ) &&
               is_compatible( ccb::domains::items::loaded_ammo( ammo ) ).success() &&
               ( remaining_ammo_capacity( ccb::domains::items::loaded_ammo( ammo ).ammo_type() ) + ammo_capacity(
                     ccb::domains::items::loaded_ammo( ammo ).ammo_type() ) > ammo_capacity( ccb::domains::items::loaded_ammo( ammo ).ammo_type() ) );
    }

    if( !is_compatible( ammo ).success() ) {
        return false;
    }

    if( !now ) {
        return true;
    } else {
        // Require that the new ammo can fit in with the old ammo.

        // No need to combine if empty.
        if( empty() ) {
            return true;
        }

        if( is_type( pocket_type::MAGAZINE ) ) {
            // Reloading is refused if
            // Pocket is full of ammo (casings are ignored)
            // Ammos are of different ammo type
            // If either of ammo is liquid while the other is not or they are different types

            if( full( false ) ) {
                return false;
            }

            for( const item *loaded : all_items_top() ) {
                if( loaded->has_flag( flag_CASING ) ) {
                    continue;
                }
                if( loaded->ammo_type() != ammo.ammo_type() ) {
                    return false;
                }
                if( loaded->made_of( phase_id::LIQUID ) || ammo.made_of( phase_id::LIQUID ) ) {
                    bool cant_combine = !loaded->made_of( phase_id::LIQUID ) || !ammo.made_of( phase_id::LIQUID ) ||
                                        loaded->type != ammo.type;
                    if( cant_combine ) {
                        return false;
                    }
                }
            }

            return true;

        } else if( is_type( pocket_type::MAGAZINE_WELL ) ) {
            // Reloading is refused if there already is full magazine here
            // Reloading with another identical mag with identical contents is also pointless so it is not allowed
            // Pocket can't know what ammo are compatible with the item so that is checked elsewhere

            return !ccb::domains::items::is_magazine_full( front() ) && !( front().typeId() == ammo.typeId() &&
                    ccb::domains::items::same_contents( front(),  ammo ) );
        } else if( is_type( pocket_type::CONTAINER ) ) {
            // Reloading is possible if liquid combines with old liquid

            if( ccb::domains::items::can_combine( front(),  ammo ) ) {
                return true;
            }
        }
    }
    return false;
}

