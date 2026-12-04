#include "item_sub_internal.h"
#include "domains/items/item_firearm_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::item_sub_split;

static const flag_id json_flag_CASING( "CASING" );
static const flag_id json_flag_MAG_DESTROY( "MAG_DESTROY" );
static const flag_id json_flag_MAG_EJECT( "MAG_EJECT" );

units::length item_contents::max_containable_length( const bool unrestricted_pockets_only ) const
{
    units::length ret = 0_mm;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        bool restriction_condition = !pocket.is_type( pocket_type::CONTAINER ) ||
                                     pocket.is_ablative() || pocket.holster_full();
        if( unrestricted_pockets_only ) {
            restriction_condition = restriction_condition && pocket.is_restricted();
        }
        if( restriction_condition ) {
            continue;
        }
        units::length candidate = pocket.max_containable_length();
        if( candidate > ret ) {
            ret = candidate;
        }
    }
    return ret;
}

units::length item_contents::min_containable_length() const
{
    units::length ret = 0_mm;
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) || pocket.is_ablative() ||
            pocket.holster_full() ) {
            continue;
        }
        units::length candidate = pocket.min_containable_length();
        if( candidate > ret ) {
            ret = candidate;
        }
    }
    return ret;
}

std::set<flag_id> item_contents::magazine_flag_restrictions() const
{
    std::set<flag_id> ret;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            const pocket_data::FlagsSetType &src = pocket.get_pocket_data()->get_flag_restrictions();
            ret.clear();
            ret.insert( src.begin(), src.end() );
        }
    }
    return ret;
}

units::volume item_contents::max_containable_volume( const bool unrestricted_pockets_only ) const
{
    units::volume ret = 0_ml;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        bool restriction_condition = !pocket.is_type( pocket_type::CONTAINER ) ||
                                     pocket.is_ablative() || pocket.holster_full() ||
                                     pocket.volume_capacity() >= pocket_data::max_volume_for_container;
        if( unrestricted_pockets_only ) {
            restriction_condition = restriction_condition && pocket.is_restricted();
        }
        if( restriction_condition ) {
            continue;
        }
        units::volume candidate = pocket.remaining_volume();
        if( candidate > ret ) {
            ret = candidate;
        }

    }
    return ret;
}

ret_val<void> item_contents::is_compatible( const item &it ) const
{
    ret_val<void> ret = ret_val<void>::make_failure( _( "is not a container" ) );
    for( const item_pocket &pocket : contents ) {
        // mod, migration, corpse, and software aren't regular pockets.
        if( !pocket.is_standard_type() ) {
            continue;
        }
        const ret_val<item_pocket::contain_code> pocket_contain_code = pocket.is_compatible( it );
        if( pocket_contain_code.success() ) {
            return ret_val<void>::make_success();
        }
        ret = ret_val<void>::make_failure( pocket_contain_code.str() );
    }
    return ret;
}

ret_val<void> item_contents::can_contain_rigid( const item &it,
        const bool ignore_pkt_settings, const bool ignore_non_container_pocket ) const
{
    int copies = 1;
    return can_contain_rigid( it, copies, ignore_pkt_settings, ignore_non_container_pocket );
}

ret_val<void> item_contents::can_contain_rigid( const item &it, int &copies_remaining,
        const bool ignore_pkt_settings, const bool ignore_non_container_pocket ) const
{
    ret_val<void> ret = ret_val<void>::make_failure( _( "is not a container" ) );
    for( const item_pocket &pocket : contents ) {
        // Only count container in pickup_inventory_preset.
        if( ignore_non_container_pocket && !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        if( pocket.is_type( pocket_type::MOD ) ||
            pocket.is_type( pocket_type::CORPSE ) ||
            pocket.is_type( pocket_type::MIGRATION ) ) {
            continue;
        }
        if( !pocket.rigid() ) {
            ret = ret_val<void>::make_failure( _( "is not rigid" ) );
            continue;
        }
        if( !ignore_pkt_settings && !pocket.settings.accepts_item( it ) ) {
            ret = ret_val<void>::make_failure( _( "denied by pocket auto insert settings" ) );
            continue;
        }
        const ret_val<item_pocket::contain_code> pocket_contain_code = pocket.can_contain( it,
            copies_remaining, false );
        if( copies_remaining <= 0 || pocket_contain_code.success() ) {
            return ret_val<void>::make_success();
        }
        ret = ret_val<void>::make_failure( pocket_contain_code.str() );
    }
    return ret;
}

ret_val<void> item_contents::can_contain( const item &it, const bool ignore_pkt_settings,
        const bool ignore_non_container_pocket, units::volume remaining_parent_volume ) const
{
    int copies = 1;
    return can_contain( it, copies, ignore_pkt_settings, ignore_non_container_pocket,
                        remaining_parent_volume );
}

ret_val<void> item_contents::can_contain( const item &it, int &copies_remaining,
        const bool ignore_pkt_settings, const bool ignore_non_container_pocket,
        units::volume remaining_parent_volume ) const
{
    ret_val<void> ret = ret_val<void>::make_failure( _( "is not a container" ) );
    bool has_ret = false;

    if( copies_remaining <= 0 ) {
        return ret_val<void>::make_success();
    }
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        // Only count container in pickup_inventory_preset.
        if( ignore_non_container_pocket && !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        // mod, migration, corpse, and software aren't regular pockets.
        if( !pocket.is_standard_type() ) {
            continue;
        }
        if( !ignore_pkt_settings && !pocket.settings.accepts_item( it ) ) {
            ret = ret_val<void>::make_failure( _( "denied by pocket auto insert settings" ) );
            continue;
        }
        if( !pocket.rigid() && it.volume() > remaining_parent_volume ) {
            continue;
        }
        const ret_val<item_pocket::contain_code> pocket_contain_code = pocket.can_contain( it,
            copies_remaining );
        if( copies_remaining <= 0 ) {
            return ret_val<void>::make_success();
        }
        int n = copies_remaining;
        bool could_contain = pocket.can_contain( it, n, /*ignore_contents=*/true ).success();
        if( has_ret && !could_contain ) {
            // This pocket could never contain the item, even if the pocket was emptied.
            // So we would prefer to get the failure msg from another pocket which could potentially hold the item.
            continue;
        }
        ret = ret_val<void>::make_failure( pocket_contain_code.str() );
        has_ret = true;
    }
    return ret;
}

bool item_contents::can_contain_liquid( bool held_or_ground ) const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) &&
            pocket.can_contain_liquid( held_or_ground ) ) {
            return true;
        }
    }
    return false;
}

bool item_contents::contains_no_solids() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) &&
            pocket.contains_phase( phase_id::SOLID ) ) {
            return false;
        }
    }

    return true;
}

bool item_contents::can_reload_with( const item &ammo, const bool now ) const
{
    for( const item_pocket *pocket : get_all_reloadable_pockets() ) {
        if( pocket->can_reload_with( ammo, now ) ) {
            return true;
        }
    }
    return false;

}

bool item_contents::can_unload_liquid() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) && pocket.can_unload_liquid() ) {
            return true;
        }
    }
    return false;
}

size_t item_contents::num_item_stacks() const
{
    size_t num = 0;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MOD ) ||
            pocket.is_type( pocket_type::MAGAZINE_WELL ) ||
            pocket.is_type( pocket_type::CORPSE ) ) {
            // mods and magazine wells aren't really a contained item, which this function gets
            continue;
        }
        num += pocket.size();
    }
    return num;
}

void item_contents::on_pickup( Character &guy, item *avoid )
{
    for( item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::MOD ) ) {
            pocket.on_pickup( guy, avoid );
        }
    }
}

bool item_contents::spill_contents( const tripoint_bub_ms &pos )
{
    bool spilled = false;
    for( item_pocket &pocket : contents ) {
        if( !pocket.get_pocket_data()->_no_unload ) {
            spilled = pocket.spill_contents( pos ) || spilled;
        }
    }
    return spilled;
}

bool item_contents::spill_contents( map *here, const tripoint_bub_ms &pos )
{
    bool spilled = false;
    for( item_pocket &pocket : contents ) {
        if( !pocket.get_pocket_data()->_no_unload ) {
            spilled = pocket.spill_contents( here, pos ) || spilled;
        }
    }
    return spilled;
}

void item_contents::overflow( map &here, const tripoint_bub_ms &pos, const item_location &loc )
{
    for( item_pocket &pocket : contents ) {
        pocket.overflow( here, pos, loc );
    }
}

void item_contents::heat_up()
{
    for( item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        pocket.heat_up();
    }
}

int item_contents::ammo_consume( int qty, const tripoint_bub_ms &pos, float fuel_efficiency )
{
    return item_contents::ammo_consume( qty, &g->runtime().current_map(), pos, fuel_efficiency ); // WAVE2-CROSS-SHARD
}

int item_contents::ammo_consume( int qty, map *here, const tripoint_bub_ms &pos,
                                 float fuel_efficiency )
{
    int consumed = 0;
    for( item_pocket &pocket : contents ) {
        if( qty <= 0 ) {
            break;
        }
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( pocket.empty() ) {
                continue;
            }
            item *mag = pocket.magazine_current();
            if( mag == nullptr ) {
                continue;
            }
            const int res = ccb::domains::items::ammo_consume( *(mag),  qty, *here, pos, nullptr );
            if( res && mag->ammo_remaining() == 0 ) {
                if( mag->has_flag( json_flag_MAG_DESTROY ) ) {
                    pocket.remove_item( *mag );
                } else if( mag->has_flag( json_flag_MAG_EJECT ) ) {
                    here->add_item( pos, *mag );
                    pocket.remove_item( *mag );
                }
            }
            qty -= res;
            consumed += res;
        } else if( pocket.is_type( pocket_type::MAGAZINE ) ) {
            if( !pocket.empty() && ccb::domains::items::is_fuel( pocket.front() ) && fuel_efficiency >= 0 ) {
                // if using fuel instead of battery, everything is in kJ
                // charges is going to be the energy needed over the energy in 1 unit of fuel * the efficiency of the generator
                int charges_used = ceil( static_cast<float>( units::from_kilojoule( static_cast<std::int64_t>
                    ( qty ) ).value() ) / (
                                             static_cast<float>( ccb::domains::items::fuel_energy( pocket.front() ).value() ) * fuel_efficiency ) );

                const int res = pocket.ammo_consume( charges_used );
                //calculate the amount of energy generated
                int energy_generated = res * units::to_kilojoule( ccb::domains::items::fuel_energy( pocket.front() ) );
                consumed += energy_generated;
                qty -= energy_generated;
                qty = std::max( 0, qty );
            } else {
                const int res = pocket.ammo_consume( qty );
                consumed += res;
                qty -= res;
            }
        }
    }
    return consumed;
}

int item_contents::ammo_consume_in_pocket( const std::string &id, int qty, map *here,
        const tripoint_bub_ms &pos )
{
    if( id.empty() || qty <= 0 ) {
        return 0;
    }
    for( item_pocket &pocket : contents ) {
        const pocket_data *pd = pocket.get_pocket_data();
        if( pd == nullptr || pd->pocket_id != id ) {
            continue;
        }
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            item *mag = pocket.magazine_current();
            if( mag == nullptr ) {
                return 0;
            }
            const int res = ccb::domains::items::ammo_consume( *(mag),  qty, *here, pos, nullptr );
            if( res && mag->ammo_remaining() == 0 ) {
                if( mag->has_flag( json_flag_MAG_DESTROY ) ) {
                    pocket.remove_item( *mag );
                } else if( mag->has_flag( json_flag_MAG_EJECT ) ) {
                    here->add_item( pos, *mag );
                    pocket.remove_item( *mag );
                }
            }
            return res;
        }
        if( pocket.is_type( pocket_type::MAGAZINE ) ) {
            return pocket.ammo_consume( qty );
        }
        return 0;
    }
    return 0;
}

item *item_contents::magazine_current()
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                return mag;
            }
        }
    }
    return nullptr;
}

const item *item_contents::magazine_current() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            const item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                return mag;
            }
        }
    }
    return nullptr;
}

std::vector<item *> item_contents::magazines_current()
{
    std::vector<item *> result;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                result.push_back( mag );
            }
        }
    }
    return result;
}

std::vector<const item *> item_contents::magazines_current() const
{
    std::vector<const item *> result;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            const item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                result.push_back( mag );
            }
        }
    }
    return result;
}

int item_contents::ammo_capacity( const ammotype &ammo ) const
{
    int ret = 0;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE ) ) {
            ret += pocket.ammo_capacity( ammo );
        }
    }
    return ret;
}

std::set<ammotype> item_contents::ammo_types() const
{
    std::set<ammotype> ret;
    for( const item_pocket &pocket : contents ) {
        for( const ammotype &ammo : pocket.ammo_types() ) {
            ret.emplace( ammo );
        }
    }
    return ret;
}

item &item_contents::first_ammo()
{
    if( contents.empty() ) {
        debugmsg( "Error: Contents has no pockets" );
        return null_item_reference();
    }
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( pocket.empty() ) {
                continue;
            }
            item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                item &ammo = ccb::domains::items::first_ammo( *(mag) );
                if( !ammo.is_null() ) {
                    return ammo;
                }
            }
            continue;
        }
        if( !pocket.is_type( pocket_type::MAGAZINE ) || pocket.empty() ) {
            continue;
        }
        if( pocket.front().has_flag( json_flag_CASING ) ) {
            for( item *i : pocket.all_items_top() ) {
                if( !i->has_flag( json_flag_CASING ) ) {
                    return *i;
                }
            }
            continue;
        }
        return pocket.front();
    }
    return null_item_reference();
}

const item &item_contents::first_ammo() const
{
    if( contents.empty() ) {
        debugmsg( "Error: Contents has no pockets" );
        return null_item_reference();
    }
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( pocket.empty() ) {
                continue;
            }
            const item *mag = pocket.magazine_current();
            if( mag != nullptr ) {
                const item &ammo = ccb::domains::items::first_ammo( *(mag) );
                if( !ammo.is_null() ) {
                    return ammo;
                }
            }
            continue;
        }
        if( !pocket.is_type( pocket_type::MAGAZINE ) || pocket.empty() ) {
            continue;
        }
        if( pocket.front().has_flag( json_flag_CASING ) ) {
            for( const item *i : pocket.all_items_top() ) {
                if( !i->has_flag( json_flag_CASING ) ) {
                    return *i;
                }
            }
            continue;
        }
        return pocket.front();
    }
    return null_item_reference();
}

bool item_contents::will_spill() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_standard_type() && pocket.will_spill() ) {
            return true;
        }
    }
    return false;
}

bool item_contents::will_spill_if_unsealed() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_standard_type() && pocket.will_spill_if_unsealed() ) {
            return true;
        }
    }
    return false;
}

bool item_contents::spill_open_pockets( Character &guy, const item *avoid )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_standard_type() && pocket.will_spill() ) {
            pocket.handle_liquid_or_spill( guy, avoid );
            if( !pocket.empty() ) {
                return false;
            }
        }
    }
    return true;
}

void item_contents::handle_liquid_or_spill( Character &guy, const item *const avoid )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_standard_type() ) {
            pocket.handle_liquid_or_spill( guy, avoid );
        }
    }
}

