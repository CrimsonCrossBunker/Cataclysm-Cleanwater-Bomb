#include "item_sub_internal.h"
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::item_sub_split;

units::volume item_contents::biggest_pocket_capacity() const
{
    units::volume max_vol = 0_ml;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            max_vol = std::max( max_vol, pocket.volume_capacity() );
        }
    }
    return max_vol;
}

units::volume item_contents::remaining_volume( const std::function<bool( const item_pocket & )> &
        include_pocket ) const
{
    units::volume total_vol = 0_ml;
    for( const item_pocket *pocket : get_pockets( include_pocket ) ) {
        total_vol += pocket->remaining_volume();
    }
    return total_vol;
}

units::volume item_contents::remaining_volume_recursive( const
        std::function<bool( const item_pocket & )> &
        include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree,
        units::volume &out_volume_expansion ) const
{
    units::volume ret = 0_ml;
    for( const item_pocket *pocket : get_pockets( check_pocket_tree ) ) {
        units::volume pocket_remaining_space = pocket->remaining_volume();
        units::volume nested_remaining_space = 0_ml;
        units::volume nested_expansion = 0_ml;
        for( const auto *it : pocket->all_items_top() ) {
            nested_remaining_space += ccb::domains::items::get_remaining_volume_recursive( *(it),  include_pocket, check_pocket_tree,
                nested_expansion );
        }
        units::volume nested_void_space = nested_remaining_space -
                                          nested_expansion; // free space 'trapped' in rigid pockets
        units::volume this_pocket_space = std::max(
                                              include_pocket( *pocket ) ? pocket_remaining_space : 0_ml, //the pocket counts directly, or
                                              std::min( pocket_remaining_space, nested_expansion ) //the pocket's children can expand into it
                                          );

        ret += this_pocket_space + nested_void_space;
        if( !pocket->rigid() ) {
            out_volume_expansion += this_pocket_space;
        }
    }
    return ret;
}

units::volume item_contents::contents_volume( const std::function<bool( const item_pocket & )>
        &include_pocket ) const
{
    units::volume total_vol = 0_ml;
    for( const item_pocket *pocket : get_pockets( include_pocket ) ) {
        total_vol += pocket->contents_volume();
    }
    return total_vol;
}

units::mass item_contents::remaining_container_capacity_weight( const bool
        unrestricted_pockets_only ) const
{
    units::mass total_weight = 0_gram;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        bool restriction_condition = pocket.is_type( pocket_type::CONTAINER );
        if( unrestricted_pockets_only ) {
            restriction_condition = restriction_condition && !pocket.is_restricted();
        }
        if( restriction_condition ) {
            total_weight += pocket.remaining_weight();
        }
    }
    return total_weight;
}

units::mass item_contents::total_contained_weight( const bool unrestricted_pockets_only ) const
{
    units::mass total_weight = 0_gram;
    for( const item_pocket &pocket : contents ) {
        bool restriction_condition = pocket.is_type( pocket_type::CONTAINER );
        if( unrestricted_pockets_only ) {
            restriction_condition = restriction_condition && !pocket.is_restricted();
        }
        if( restriction_condition ) {
            total_weight += pocket.contains_weight();
        }
    }
    return total_weight;
}

void item_contents::remove_internal( const std::function<bool( item & )> &filter,
                                     int &count, std::list<item> &res )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.remove_internal( filter, count, res ) ) {
            return;
        }
    }
}

void item_contents::process( map &here, Character *carrier, const tripoint_bub_ms &pos,
                             float insulation,
                             temperature_flag flag, float spoil_multiplier_parent, bool watertight_container )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) || pocket.is_type( pocket_type::MOD ) ||
            pocket.is_type( pocket_type::MAGAZINE_WELL ) )  {
            pocket.process( here, carrier, pos, std::max( pocket.insulation(), insulation ), flag,
                            spoil_multiplier_parent,
                            watertight_container );
        }
    }
}

void item_contents::leak( map &here, Character *carrier, const tripoint_bub_ms &pos,
                          item_pocket *pocke )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            pocket.leak( here, carrier, pos, pocke );
        }
    }
}

int item_contents::remaining_capacity_for_liquid( const item &liquid ) const
{
    int charges_of_liquid = 0;
    item liquid_copy = liquid;
    liquid_copy.charges = 1;
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        charges_of_liquid += pocket.remaining_capacity_for_item( liquid );
    }
    return charges_of_liquid;
}

float item_contents::relative_encumbrance() const
{
    units::volume nonrigid_max_volume;
    units::volume nonrigid_volume;
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        if( pocket.rigid() ) {
            continue;
        }
        // need to modify by pockets volume encumbrance modifier since some pockets may have less effect than others
        float modifier = pocket.get_pocket_data()->volume_encumber_modifier;
        nonrigid_volume += std::max( 0_ml,
                                     ( pocket.contents_volume() - pocket.magazine_well() ) ) * modifier;
        nonrigid_max_volume += ( pocket.volume_capacity() - pocket.magazine_well() ) * modifier;
    }
    if( nonrigid_volume > nonrigid_max_volume ) {
        // volume exceeds capacity and will spill until 1 or lower if picked up, so assume 1
        return 1;
    }
    if( nonrigid_max_volume == 0_ml ) {
        return 0;
    }
    return nonrigid_volume * 1.0 / nonrigid_max_volume;
}

bool item_contents::all_pockets_rigid() const
{
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        if( !pocket.rigid() ) {
            return false;
        }
    }
    return true;
}

bool item_contents::container_type_pockets_empty() const
{
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        if( !pocket.empty() ) {
            return false;
        }
    }
    return true;
}

units::volume item_contents::item_size_modifier() const
{
    units::volume total_vol = 0_ml;
    for( const item_pocket &pocket : contents ) {
        total_vol += pocket.item_size_modifier();
    }
    return total_vol;
}

units::mass item_contents::item_weight_modifier() const
{
    units::mass total_mass = 0_gram;
    for( const item_pocket &pocket : contents ) {
        total_mass += pocket.item_weight_modifier();
    }
    return total_mass;
}

units::length item_contents::item_length_modifier() const
{
    units::length total_length = 0_mm;
    for( const item_pocket &pocket : contents ) {
        total_length = std::max( pocket.item_length_modifier(), total_length );
    }
    return total_length;
}

int item_contents::best_quality( const quality_id &id ) const
{
    int ret = 0;
    for( const item_pocket &pocket : contents ) {
        ret = std::max( pocket.best_quality( id ), ret );
    }
    return ret;
}


void item_contents::info( std::vector<iteminfo> &info, const iteminfo_query *parts,
                          const Character *viewer ) const
{
    int pocket_number = 1;
    std::vector<iteminfo> contents_info;
    std::vector<item_pocket> found_pockets;
    std::map<int, int> pocket_num; // index, amount
    const bool describe_contents = parts->test( iteminfo_parts::DESCRIPTION_CONTENTS );
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            bool found = false;
            int idx = 0;
            for( const item_pocket &found_pocket : found_pockets ) {
                if( found_pocket == pocket ) {
                    found = true;
                    pocket_num[idx]++;
                    break;
                }
                idx++;
            }
            if( !found ) {
                found_pockets.push_back( pocket );
                pocket_num[idx]++;
            }
            if( describe_contents ) {
                pocket.contents_info( contents_info, pocket_number++, contents.size() != 1, viewer );
            }
        }
    }
    if( parts->test( iteminfo_parts::DESCRIPTION_POCKETS ) ) {
        // start by saying what items are attached to this directly
        if( !additional_pockets.empty() ) {
            info.emplace_back( "CONTAINER", _( "<bold>This item incorporates</bold>:" ) );
            for( const item &it : additional_pockets ) {
                info.emplace_back( "CONTAINER", string_format( _( "%s." ),
                        it.display_name() ) );
            }
            info.back().bNewLine = true;
        }

        // If multiple pockets and/or multiple kinds of pocket, show total capacity section
        units::volume capacity = volume_capacity();
        units::mass weight = total_container_weight_capacity();
        if( ( found_pockets.size() > 1 || pocket_num[0] > 1 ) && capacity > 0_ml && weight > 0_gram ) {
            insert_separation_line( info );
            info.emplace_back( "CONTAINER", _( "<bold>Total capacity</bold>:" ) );
            info.push_back( vol_to_info( "CONTAINER", _( "Volume: " ), capacity, 2, false ) );
            info.push_back( weight_to_info( "CONTAINER", _( "  Weight: " ), weight,
                                            2, false ) );
            info.back().bNewLine = true;
        }

        int idx = 0;
        int pocket_number = 1;
        for( const item_pocket &pocket : found_pockets ) {
            if( pocket.is_forbidden() ) {
                continue;
            }
            insert_separation_line( info );
            // If there are multiple similar pockets, show their capacity as a set
            if( pocket_num[idx] > 1 ) {
                std::vector<int> pocket_numbers( pocket_num[idx] );
                std::iota( pocket_numbers.begin(), pocket_numbers.end(), pocket_number );
                std::string pocket_numbers_enumeration = enumerate_as_string( pocket_numbers.begin(),
                pocket_numbers.end(), []( int n ) {
                    // std::to_string is not addressable, can't be passed directly
                    return std::to_string( n );
                } );
                info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Pockets %s</bold>" ),
                        pocket_numbers_enumeration ) );
            } else {
                // If this is the only pocket the item has, label it "Total capacity"
                // Otherwise, give it a generic "Pocket" heading (is one of several pockets)
                bool only_one_pocket = ( found_pockets.size() == 1 && pocket_num[0] == 1 );
                if( only_one_pocket ) {
                    info.emplace_back( "DESCRIPTION", _( "<bold>Total capacity</bold>:" ) );
                } else {
                    info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Pocket %d</bold>" ), pocket_number ) );
                }
            }
            pocket_number += pocket_num[idx];
            idx++;
            pocket.general_info( info, idx, false, viewer );
        }
    }
    if( describe_contents ) {
        info.insert( info.end(), contents_info.begin(), contents_info.end() );
    }
}


void item_contents::apply_current_state( item_contents &&state )
{
    // Pool nodes across pockets of this container so pocket changes do not
    // invalidate surviving item locations. Additional pocket modules are values.
    std::list<item> existing;
    for( item_pocket &pocket : contents ) {
        pocket.release_current_nodes( existing );
    }
    for( item_pocket &pocket : state.contents ) {
        pocket.reuse_current_nodes( existing );
    }
    *this = std::move( state );
}
