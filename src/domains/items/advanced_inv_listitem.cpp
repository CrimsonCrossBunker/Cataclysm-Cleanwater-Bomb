#include "domains/items/advanced_inv_listitem.h"

#include "domains/items/auto_pickup.h"
#include "domains/systems/cata_assert.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

advanced_inv_listitem::advanced_inv_listitem( const item_location &an_item, int index, int count,
        aim_location area, bool from_vehicle )
    : idx( index )
    , area( area )
    , id( an_item->typeId() )
    , name( an_item->tname( count ) )
    , name_without_prefix( an_item->tname( 1, tname::tname_sort_key ) )
    , contents_count( ccb::domains::items::aggregated_contents( *(an_item) ).count )
    , autopickup( get_auto_pickup().has_rule( & * an_item ) )
    , stacks( count )
      // stacks is always 1 for count_by_charges items, so count * count() == count()
    , amount( an_item->count_by_charges() ? an_item->count() : count )
    , volume( an_item->volume() * stacks )
    , weight( an_item->weight() * stacks )
    , cat( &ccb::domains::items::get_category_of_contents( *(an_item) ) )
    , from_vehicle( from_vehicle )
{
    items.push_back( an_item );
    cata_assert( stacks >= 1 );
}

advanced_inv_listitem::advanced_inv_listitem( const std::vector<item_location> &list, int index,
        aim_location area, bool from_vehicle ) :
    idx( index ),
    area( area ),
    id( list.front()->typeId() ),
    items( list ),
    name( list.front()->tname( 1 ) ),
    name_without_prefix( list.front()->tname( 1, tname::tname_sort_key ) ),
    contents_count( ccb::domains::items::aggregated_contents( *(list.front()) ).count ),
    autopickup( get_auto_pickup().has_rule( & * list.front() ) ),
    stacks( list.size() ),
    amount( [ & list]()
{
    int n = 0;
    for( const item_location &loc : list ) {
        n += loc->count();
    }
    return n;
}
() ),
volume( list.front()->volume() * stacks ),
weight( list.front()->weight() * stacks ),
cat( &ccb::domains::items::get_category_of_contents( *(list.front()) ) ),
from_vehicle( from_vehicle )
{
    cata_assert( stacks >= 1 );
}
