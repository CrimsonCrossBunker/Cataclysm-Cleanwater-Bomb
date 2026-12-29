#include "domains/items/visitable.h"

#include "domains/items/visitable_internal.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/character/mutation.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

/** @relates visitable */
item *read_only_visitable::find_parent( const item &it ) const
{
    item *res = nullptr;
    if( visit_items( [&]( item * node, item * parent ) {
    if( node == &it ) {
            res = parent;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } ) != VisitResponse::ABORT ) {
        debugmsg( "Tried to find item parent using an object that doesn't contain it" );
    }
    return res;
}

/** @relates visitable */
std::vector<item *> read_only_visitable::parents( const item &it ) const
{
    std::vector<item *> res;
    for( item *obj = find_parent( it ); obj; obj = find_parent( *obj ) ) {
        res.push_back( obj );
    }
    return res;
}

/** @relates visitable */
bool read_only_visitable::has_item( const item &it ) const
{
    return visit_items( [&it]( const item * node, item * ) {
        return node == &it ? VisitResponse::ABORT : VisitResponse::NEXT;
    } ) == VisitResponse::ABORT;
}

/** @relates visitable */
bool read_only_visitable::has_item_with( const std::function<bool( const item & )> &filter ) const
{
    return visit_items( [&filter]( const item * node, item * ) {
        return filter( *node ) ? VisitResponse::ABORT : VisitResponse::NEXT;
    } ) == VisitResponse::ABORT;
}

/** Sums the two terms, being careful to not trigger overflow.
 * Doesn't handle underflow.
 *
 * @param a The first addend.
 * @param b The second addend.
 * @return the sum of the addends, but truncated to std::numeric_limits<int>::max().
 */

// `measure` decides what quality an item supplies, `count` how many providers it is worth.
// Empty falls back to get_quality and item::count().
template <typename T>
static int has_quality_internal( const T &self, const quality_id &qual, int level, int limit,
                                 const std::function<int( const item & )> &measure = {},
                                 const std::function<int( const item & )> &count = {} )
{
    int qty = 0;

    self.visit_items( [&qual, level, &limit, &qty, &measure, &count]( item * e, item * ) {
        const int supplied = measure ? measure( *e ) : ccb::domains::items::get_quality( *( e ),  qual );
        if( supplied >= level ) {
            qty = visitable_sum_no_wrap( qty, count ? count( *e ) : static_cast<int>( e->count() ) );
            if( qty >= limit ) {
                // found sufficient items
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );
    return std::min( qty, limit );
}

static std::vector<int> vpart_indices_for_quality( const vehicle &veh, int part )
{
    const vehicle_part &vp = veh.part( part );
    if( veh.is_subtile() ) {
        return veh.parts_at_world_tile( vp.precalc[0] );
    }
    return veh.parts_at_relative( vp.mount_pos3(), true );
}

static int has_quality_from_vpart( const vehicle &veh, int part, const quality_id &qual, int level,
                                   int limit )
{
    int qty = 0;

    for( const int n : vpart_indices_for_quality( veh, part ) ) {
        const vehicle_part &vp = veh.part( n );
        // only unbroken real parts can provide tool qualities
        if( vp.removed || vp.is_fake || vp.is_broken() ) {
            continue;
        }
        const auto &tq = vp.info().qualities;
        const auto iter = tq.find( qual );

        // does the part provide this quality?
        if( iter != tq.end() && iter->second >= level ) {
            qty = visitable_sum_no_wrap( qty, 1 );
        }
    }
    return std::min( qty, limit );
}

bool read_only_visitable::has_quality( const quality_id &qual, int level, int qty ) const
{
    return has_quality_internal( *this, qual, level, qty ) == qty;
}

scoped_provider_quality_cache::scoped_provider_quality_cache( const read_only_visitable &source )
    : source( source ), previous( source.active_quality_cache_ )
{
    source.active_quality_cache_ = this;
}

scoped_provider_quality_cache::~scoped_provider_quality_cache()
{
    source.active_quality_cache_ = previous;
}

bool read_only_visitable::has_provider_quality( const quality_id &qual, int level, int qty,
        const Character *who, const quality_count mode ) const
{
    const auto check = [&]() {
        const std::function<int( const item & )> measure = [&qual, who]( const item & it ) {
            return provider_quality_level( it, qual, who, true );
        };
        const std::function<int( const item & )> tally = [mode]( const item & it ) {
            return mode == quality_count::units ? it.count() : 1;
        };
        return has_quality_internal( *this, qual, level, qty, measure, tally ) == qty;
    };
    if( scoped_provider_quality_cache *const scope = active_quality_cache_ ) {
        auto &results = scope->results[who];
        const auto key = std::make_tuple( qual, level, qty, mode );
        const auto found = results.find( key );
        if( found != results.end() ) {
            return found->second;
        }
        return results.emplace( key, check() ).first->second;
    }
    return check();
}

/** @relates visitable */
bool inventory::has_quality( const quality_id &qual, int level, int qty ) const
{
    const quality_query query{ qual, level, qty };

    if( qualities_cache.find( query ) == qualities_cache.end() ) {
        int res = 0;
        for( const auto &stack : this->items ) {
            res += stack.size() * has_quality_internal( stack.front(), qual, level, qty );
            if( res >= qty ) {
                qualities_cache[query] = true;
            }
        }
    }

    return qualities_cache[query];
}

/** @relates visitable */
bool vehicle_selector::has_quality( const quality_id &qual, int level, int qty ) const
{
    for( const vehicle_cursor &cursor : *this ) {
        if( cursor.ignore_vpart ) {
            continue;
        }

        qty -= has_quality_from_vpart( cursor.veh, cursor.part, qual, level, qty );
        if( qty <= 0 ) {
            return true;
        }
    }
    return has_quality_internal( *this, qual, level, qty ) == qty;
}

/** @relates visitable */
bool vehicle_cursor::has_quality( const quality_id &qual, int level, int qty ) const
{
    if( !ignore_vpart ) {
        qty -= has_quality_from_vpart( veh, part, qual, level, qty );
    }
    return qty <= 0 ? true : has_quality_internal( *this, qual, level, qty ) == qty;
}

/** @relates visitable */
bool Character::has_quality( const quality_id &qual, int level, int qty ) const
{
    for( const bionic &bio : *this->body_state().my_bionics ) {
        if( bio.get_quality( qual ) >= level ) {
            if( qty <= 1 ) {
                return true;
            }

            qty--;
        }
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
        const auto &q = mut->provided_qualities.find( qual );
        if( q != mut->provided_qualities.end() ) {
            return true;
        }
    }

    for( const bodypart_id &bp : get_all_body_parts() ) {
        for( const bp_qualities_provided &bp_q : bp->qualities ) {
            if( bp_q.quality == qual && bp_q.level >= level &&
                float( get_part_hp_cur( bp ) ) / float( get_part_hp_max( bp ) ) >= bp_q.disable_percent ) {
                return true;
            }
        }
    }

    return qty <= 0 ? true : has_quality_internal( *this, qual, level, qty ) == qty;
}

bool ccb::domains::character::has_unreserved_quality( const Character &char_self,
        const quality_id &qual, int level, int qty )
{
    // intrinsic branches are not filtered: a bionic or mutation is shared, so no craft can
    // take one.  only the item walk is, and per item rather than by ancestry, since the
    // selector returns one item and the action is node-local.
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        // Crafter-aware, or a charged bionic quality resolves through the avatar.
        if( provider_quality_level( bio.get_weapon(), qual, ( &char_self ),
                                    false ) >= level ) {
            if( qty <= 1 ) {
                return true;
            }
            qty--;
        }
    }

    // level/qty are deliberately ignored on this branch, matching Character::has_quality. an
    // automation caller must answer as that function does when no reservation is involved,
    // or converting a call site silently changes what an NPC will do. the crafting gate
    // counts occurrences instead, through has_intrinsic_quality
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const auto &q = mut->provided_qualities.find( qual );
        if( q != mut->provided_qualities.end() ) {
            return true;
        }
    }

    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        for( const bp_qualities_provided &bp_q : bp->qualities ) {
            if( bp_q.quality == qual && bp_q.level >= level &&
                float( char_self.get_part_hp_cur( bp ) ) / float( char_self.get_part_hp_max(
                            bp ) ) >= bp_q.disable_percent ) {
                return true;
            }
        }
    }

    if( qty <= 0 ) {
        return true;
    }
    // Nonrecursive, so a container is not credited for a tool inside it that the
    // selector would then decline to return.
    const auto measure = [&qual, &char_self]( const item & it ) {
        return craft_reservation::usable_by_automation( char_self.world(), it )
               ? provider_quality_level( it, qual, ( &char_self ), false )
               : INT_MIN;
    };
    return has_quality_internal( char_self, qual, level, qty, measure ) == qty;
}

bool ccb::domains::character::has_intrinsic_quality( const Character &char_self,
        const quality_id &qual, int level, int qty )
{
    return static_cast<int>( ccb::domains::character::intrinsic_quality_sources( char_self,  qual,
                             level ).size() ) >= qty;
}

bool read_only_visitable::has_tools( const itype_id &it, int quantity,
                                     const std::function<bool( const item & )> &filter ) const
{
    return has_amount( it, quantity, true, filter );
}

bool read_only_visitable::has_components( const itype_id &it, int quantity,
        const std::function<bool( const item & )> &filter ) const
{
    return has_amount( it, quantity, false, filter );
}

bool read_only_visitable::has_charges( const itype_id &it, int quantity,
                                       const std::function<bool( const item & )> &filter ) const
{
    return ( charges_of( it, INT_MAX, filter ) >= quantity );
}

template <typename T>
static int max_quality_internal( const T &self, const quality_id &qual )
{
    int res = INT_MIN;
    self.visit_items( [&res, &qual]( item * e, item * ) {
        res = std::max( res, ccb::domains::items::get_quality( *( e ),  qual ) );
        return VisitResponse::NEXT;
    } );
    return res;
}

static int max_quality_from_vpart( const vehicle &veh, int part, const quality_id &qual )
{
    int res = INT_MIN;

    for( const int n : vpart_indices_for_quality( veh, part ) ) {
        const vehicle_part &vp = veh.part( n );

        // only unbroken real parts can provide tool qualities
        if( vp.removed || vp.is_fake || vp.is_broken() ) {
            continue;
        }
        const auto &tq = vp.info().qualities;
        const auto iter = tq.find( qual );

        // does the part provide this quality?
        if( iter != tq.end() ) {
            res = std::max( res, iter->second );
        }
    }
    return res;
}

int read_only_visitable::max_quality( const quality_id &qual ) const
{
    return max_quality_internal( *this, qual );
}

/** @relates visitable */
int Character::max_quality( const quality_id &qual ) const
{
    int res = INT_MIN;

    for( const bionic &bio : *body_state_.my_bionics ) {
        res = std::max( res, bio.get_quality( qual ) );
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *this ) ) {
        const auto &q = mut->provided_qualities.find( qual );
        if( q != mut->provided_qualities.end() ) {
            res = std::max( res, q->second );
        }
    }


    for( const bodypart_id &bp : get_all_body_parts() ) {
        for( const bp_qualities_provided &bp_q : bp->qualities ) {
            if( bp_q.quality == qual &&
                float( get_part_hp_cur( bp ) ) / float( get_part_hp_max( bp ) ) >= bp_q.disable_percent ) {
                res = std::max( res, bp_q.level );
            }
        }
    }

    return std::max( res, max_quality_internal( *this, qual ) );
}

int Character::max_quality( const quality_id &qual, int radius ) const
{
    int res = max_quality( qual );

    if( radius > 0 ) {
        res = std::max( res,
                        crafting_inventory( tripoint_bub_ms::zero, radius, true )
                        .max_quality( qual ) );
    }

    return res;
}

/** @relates visitable */
int vehicle_cursor::max_quality( const quality_id &qual ) const
{
    int vpart = ignore_vpart ? 0 : max_quality_from_vpart( veh, part, qual );
    return std::max( vpart, max_quality_internal( *this, qual ) );
}

/** @relates visitable */
int vehicle_selector::max_quality( const quality_id &qual ) const
{
    int res = INT_MIN;
    for( const vehicle_cursor &e : *this ) {
        res = std::max( res, e.max_quality( qual ) );
    }
    return res;
}

template<typename T, typename V>
static inline std::vector<T> items_with_internal( V &self, const std::function<bool( const item & )>
        &filter )
{
    std::vector<T> res;
    self.visit_items( [&res, &filter]( const item * node, item * ) {
        if( filter( *node ) ) {
            res.push_back( const_cast<T>( node ) );
        }
        return VisitResponse::NEXT;
    } );
    return res;
}

/** @relates visitable */
std::vector<const item *> read_only_visitable::items_with(
    const std::function<bool( const item & )> &filter ) const
{
    return items_with_internal<const item *>( *this, filter );
}
/** @relates visitable */
std::vector<item *> read_only_visitable::items_with(
    const std::function<bool( const item & )> &filter )
{
    return items_with_internal<item *>( *this, filter );
}

