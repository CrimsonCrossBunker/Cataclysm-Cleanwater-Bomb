#include "item_sub_internal.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::item_sub_split
{

// sorts with localized_compare, and enumerates entries, if more than \p max entries
// the rest are abbreviated into " and %d more"
std::string enumerate_lcsorted_with_limit( const std::vector<std::string> &v,
        const int max )
{
    if( max < 1 ) {
        debugmsg( "Expected max to be 1 or more" );
        return std::string();
    }
    std::vector<std::string> c( std::min<size_t>( max, v.size() ) );
    std::partial_sort_copy( v.begin(), v.end(), c.begin(), c.end(), localized_compare );
    const int more = static_cast<int>( v.size() - c.size() );
    if( more == 0 ) {
        return enumerate_as_string( c );
    }
    const std::string res = enumerate_as_string( c, enumeration_conjunction::none );
    return string_format( max == 1 ? _( "%s and %d more" ) : _( "%s, and %d more" ), res, more );
}

// TODO: Get rid of, handle multiple types gracefully
int get_ranged_pierce( const common_ranged_data &ranged )
{
    if( ranged.damage.empty() ) {
        return 0;
    }

    return ranged.damage.damage_units.front().res_pen;
}

void insert_separation_line( std::vector<iteminfo> &info )
{
    if( info.empty() || info.back().sName != "--" ) {
        info.emplace_back( "DESCRIPTION", "--" );
    }
}

void armor_protect_dmg_info( int dmg, std::vector<iteminfo> &info )
{
    if( dmg > 0 ) {
        info.emplace_back( "ARMOR", _( "Protection values are <bad>reduced by damage</bad> and "
                           "you may be able to <info>improve them by repairing this "
                           "item</info>." ) );
    }
}

/**
 * Return true, if item_pocket* needle is (eventually) in item* haystack.
 */
bool is_pocket_in_item( const item *haystack, const item_pocket *needle )
{
    for( const item_pocket *pocket : ccb::domains::items::get_standard_pockets( *(haystack) ) ) {
        if( needle == pocket ) {
            return true;
        }
        for( const item *itm : pocket->all_items_top() ) {
            if( is_pocket_in_item( itm, needle ) ) {
                return true;
            }
        }
    }
    return false;
}

void collect_nearby_pocket_item_names(
    const item_pocket *selected_pocket,
    const cata::flat_set<itype_id> &listed_itypes,
    std::vector<std::pair<itype_id, std::string>> &listed_names,
    std::vector<std::pair<itype_id, std::string>> &nearby_names )
{
    collect_nearby_pocket_item_names( selected_pocket, listed_itypes, listed_names, nearby_names,
                                      g->runtime().player() ); // STEP3-LEGACY-WRAPPER (LF-ONLY)
}

void collect_nearby_pocket_item_names(
    const item_pocket *selected_pocket,
    const cata::flat_set<itype_id> &listed_itypes,
    std::vector<std::pair<itype_id, std::string>> &listed_names,
    std::vector<std::pair<itype_id, std::string>> &nearby_names,
    const Character &viewer )
{
    cata::flat_set<itype_id> nearby_itypes;
    viewer.crafting_inventory().visit_items(
    [&]( item * node, item * ) {
        nearby_itypes.insert( node->typeId() );
        return VisitResponse::NEXT;
    }
    );

    listed_names.reserve( listed_itypes.size() );
    nearby_names.reserve( nearby_itypes.size() );
    for( const itype_id &id : listed_itypes ) {
        listed_names.emplace_back( id, id->nname( 1 ) );
    }
    for( const itype_id &id : nearby_itypes ) {
        if( !listed_itypes.count( id ) && selected_pocket->is_compatible( item( id ) ).success() ) {
            nearby_names.emplace_back( id, id->nname( 1 ) );
        }
    }
    const auto compare_names = []( const std::pair<itype_id, std::string> &lhs,
    const std::pair<itype_id, std::string> &rhs ) {
        return localized_compare( lhs.second, rhs.second );
    };
    std::sort( listed_names.begin(), listed_names.end(), compare_names );
    std::sort( nearby_names.begin(), nearby_names.end(), compare_names );
}

std::vector<item_category> sorted_pocket_categories(
    const cata::flat_set<item_category_id> &listed_cat )
{
    std::vector<item_category> all_cat = item_category::get_all();
    std::sort( all_cat.begin(), all_cat.end(), [&]( const item_category & lhs,
    const item_category & rhs ) {
        const bool lhs_in_list = listed_cat.count( lhs.get_id() );
        const bool rhs_in_list = listed_cat.count( rhs.get_id() );
        if( lhs_in_list && !rhs_in_list ) {
            return true;
        } else if( !lhs_in_list && rhs_in_list ) {
            return false;
        }
        return localized_compare( lhs.name_header(), rhs.name_header() );
    } );
    return all_cat;
}

void whitelist_pocket_contents( item_pocket *selected_pocket )
{
    const cata::flat_set<itype_id> whitelisted_items = selected_pocket->settings.get_item_whitelist();
    bool modified = false;
    for( item *it : selected_pocket->all_items_top() ) {
        if( whitelisted_items.find( it->typeId() ) == whitelisted_items.end() ) {
            selected_pocket->settings.whitelist_item( it->typeId() );
            modified = true;
        }
    }
    if( modified ) {
        selected_pocket->settings.set_was_edited();
    }
}

} // namespace ccb::internal::item_sub_split
