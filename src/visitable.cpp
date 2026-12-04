#include "visitable.h"

#include <type_id.h>
#include <algorithm>
#include <climits>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "bionics.h"
#include "bodypart.h"
#include "character.h"
#include "character_attire.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "debug.h"
#include "flag.h"
#include "game.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "itype.h"
#include "map.h"
#include "map_selector.h"
#include "mapdata.h"
#include "mutation.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "requirements.h"
#include "stomach.h"
#include "submap.h"
#include "temp_crafting_inventory.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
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
#include "sim/world/world_runtime.h"

static const bionic_id bio_ups( "bio_ups" );

static const flag_id json_flag_ITEM_BROKEN( "ITEM_BROKEN" );
static const flag_id json_flag_PSEUDO( "PSEUDO" );
static const flag_id json_flag_USES_BIONIC_POWER( "USES_BIONIC_POWER" );
static const flag_id json_flag_USE_UPS( "USE_UPS" );

static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

static const itype_id itype_UPS( "UPS" );
static const itype_id itype_any( "any" );
static const itype_id itype_apparatus( "apparatus" );

static const quality_id qual_SMOKE_PIPE( "SMOKE_PIPE" );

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
template <typename T>
static T sum_no_wrap( T a, T b )
{
    if( a > std::numeric_limits<T>::max() - b ||
        b > std::numeric_limits<T>::max() - a ) {
        return std::numeric_limits<T>::max();
    }
    return a + b;
}

// `measure` decides what quality an item supplies, `count` how many providers it is worth.
// Empty falls back to get_quality and item::count().
template <typename T>
static int has_quality_internal( const T &self, const quality_id &qual, int level, int limit,
                                 const std::function<int( const item & )> &measure = {},
                                 const std::function<int( const item & )> &count = {} )
{
    int qty = 0;

    self.visit_items( [&qual, level, &limit, &qty, &measure, &count]( item * e, item * ) {
        const int supplied = measure ? measure( *e ) : ccb::domains::items::get_quality( *(e),  qual );
        if( supplied >= level ) {
            qty = sum_no_wrap( qty, count ? count( *e ) : static_cast<int>( e->count() ) );
            if( qty >= limit ) {
                // found sufficient items
                return VisitResponse::ABORT;
            }
        }
        return VisitResponse::NEXT;
    } );
    return std::min( qty, limit );
}

static int has_quality_from_vpart( const vehicle &veh, int part, const quality_id &qual, int level,
                                   int limit )
{
    int qty = 0;

    point_rel_ms pos = veh.part( part ).mount;
    for( const int n : veh.parts_at_relative( pos, true ) ) {
        const vehicle_part &vp = veh.part( n );
        // only unbroken parts can provide tool qualities
        if( !vp.is_broken() ) {
            auto tq = vp.info().qualities;
            auto iter = tq.find( qual );

            // does the part provide this quality?
            if( iter != tq.end() && iter->second >= level ) {
                qty = sum_no_wrap( qty, 1 );
            }
        }
    }
    return std::min( qty, limit );
}

bool read_only_visitable::has_quality( const quality_id &qual, int level, int qty ) const
{
    return has_quality_internal( *this, qual, level, qty ) == qty;
}

thread_local scoped_provider_quality_cache *scoped_provider_quality_cache::active = nullptr;

scoped_provider_quality_cache::scoped_provider_quality_cache( const read_only_visitable &source )
    : source( source ), previous( active )
{
    active = this;
}

scoped_provider_quality_cache::~scoped_provider_quality_cache()
{
    active = previous;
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
    for( auto *scope = scoped_provider_quality_cache::active; scope != nullptr;
         scope = scope->previous ) {
        if( &scope->source == this ) {
            auto &results = scope->results[who];
            const auto key = std::make_tuple( qual, level, qty, mode );
            const auto found = results.find( key );
            if( found != results.end() ) {
                return found->second;
            }
            return results.emplace( key, check() ).first->second;
        }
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

bool ccb::domains::character::has_unreserved_quality( const Character &char_self,  const quality_id &qual, int level, int qty )
{
    // intrinsic branches are not filtered: a bionic or mutation is shared, so no craft can
    // take one.  only the item walk is, and per item rather than by ancestry, since the
    // selector returns one item and the action is node-local.
    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        // Crafter-aware, or a charged bionic quality resolves through the avatar.
        if( provider_quality_level( bio.get_weapon(), qual, (&char_self),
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
                float( char_self.get_part_hp_cur( bp ) ) / float( char_self.get_part_hp_max( bp ) ) >= bp_q.disable_percent ) {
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
        return craft_reservation::usable_by_automation( it )
               ? provider_quality_level( it, qual, (&char_self), false )
               : INT_MIN;
    };
    return has_quality_internal( char_self, qual, level, qty, measure ) == qty;
}

bool ccb::domains::character::has_intrinsic_quality( const Character &char_self,  const quality_id &qual, int level, int qty )
{
    return static_cast<int>( ccb::domains::character::intrinsic_quality_sources( char_self,  qual, level ).size() ) >= qty;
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
        res = std::max( res, ccb::domains::items::get_quality( *(e),  qual ) );
        return VisitResponse::NEXT;
    } );
    return res;
}

static int max_quality_from_vpart( const vehicle &veh, int part, const quality_id &qual )
{
    int res = INT_MIN;

    point_rel_ms pos = veh.part( part ).mount;
    for( const int &n : veh.parts_at_relative( pos, true ) ) {
        const vehicle_part &vp = veh.part( n );

        // only unbroken parts can provide tool qualities
        if( !vp.is_broken() ) {
            auto tq = vp.info().qualities;
            auto iter = tq.find( qual );

            // does the part provide this quality?
            if( iter != tq.end() ) {
                res = std::max( res, iter->second );
            }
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

static VisitResponse visit_internal( const std::function<VisitResponse( item *, item * )> &func,
                                     const item *node, item *parent = nullptr )
{
    // hack to avoid repetition
    item *m_node = const_cast<item *>( node );

    switch( func( m_node, parent ) ) {
        case VisitResponse::ABORT:
            return VisitResponse::ABORT;

        case VisitResponse::NEXT:
            if( ccb::domains::items::visit_contents( *(m_node),  func, m_node ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
            [[fallthrough]];

        case VisitResponse::SKIP:
            return VisitResponse::NEXT;
    }

    /* never reached but suppresses GCC warning */
    return VisitResponse::ABORT;
}

VisitResponse ccb::domains::items::visit_contents( item &item_self,  const std::function<VisitResponse( item *, item * )>
                                    &func, item *parent )
{
    return item_self.get_contents().visit_contents( func, parent );
}

VisitResponse item_contents::visit_contents( const std::function<VisitResponse( item *, item * )>
        &func, item *parent )
{
    for( item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            // anything that is not CONTAINER is accessible only via its specific accessor
            continue;
        }
        switch( pocket.visit_contents( func, parent ) ) {
            case VisitResponse::ABORT:
                return VisitResponse::ABORT;
            default:
                break;
        }
    }
    return VisitResponse::NEXT;
}

VisitResponse item_pocket::visit_contents( const std::function<VisitResponse( item *, item * )>
        &func, item *parent )
{
    for( item &e : contents ) {
        switch( visit_internal( func, &e, parent ) ) {
            case VisitResponse::ABORT:
                return VisitResponse::ABORT;
            default:
                break;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse item::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    return visit_internal( func, this );
}

/** @relates visitable */
VisitResponse inventory::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( const auto &stack : items ) {
        for( const item &it : stack ) {
            if( visit_internal( func, &it ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse temp_crafting_inventory::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( item *it : items ) {
        if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    for( item *it : item_copies ) {
        if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    for( const item_location &loc : items_loc ) {
        const item *it = loc.get_item();
        if( it == nullptr ) {
            continue;
        }
        if( visit_internal( func, it ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

VisitResponse outfit::visit_items( const std::function<VisitResponse( item *, item * )> &func )
const
{
    for( const item &e : worn ) {
        if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse Character::visit_items( const std::function<VisitResponse( item *, item * )> &func )
const
{
    if( !inventory_.weapon.is_null() &&
        visit_internal( func, &inventory_.weapon ) == VisitResponse::ABORT ) {
        return VisitResponse::ABORT;
    }

    if( inventory_.worn.visit_items( func ) == VisitResponse::ABORT ) {
        return VisitResponse::ABORT;
    }

    for( const item *e : ccb::domains::character::get_pseudo_items( *this ) ) {
        if( visit_internal( func, e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }

    return inventory_.inv->visit_items( func );
}

static VisitResponse visit_items_internal( map *here,
        const tripoint_bub_ms p, const std::function<VisitResponse( item *, item * )> &func )
{
    // check furniture pseudo items
    if( here->furn( p ) != furn_str_id::NULL_ID() ) {
        itype_id it_id = here->furn( p )->crafting_pseudo_item;
        if( it_id.is_valid() ) {
            item it( it_id );
            if( visit_internal( func, &it ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }

    // skip inaccessible items
    if( here->has_flag( ter_furn_flag::TFLAG_SEALED, p ) &&
        !here->has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, p ) ) {
        return VisitResponse::NEXT;
    }

    for( item &e : here->i_at( p ) ) {
        if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse map_cursor::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return VisitResponse::NEXT;
    }
    map &here = wr->current_map();
    if( here.inbounds( pos_bub() ) ) {
        return visit_items_internal( &here, pos_bub(), func );
    } else {
        // Tinymap is sufficient. Only looking at single location, so no Z level need.
        tinymap here_tiny( wr );
        // pos returns the pos_bub location of the target relative to the reality bubble
        // even though the location isn't actually inside of it. Thus, we're loading a map
        // around that location to do our work.
        const tripoint_abs_ms abs_pos = pos_abs();
        here_tiny.load( project_to<coords::omt>( abs_pos ), false );
        tripoint_omt_ms p = here_tiny.get_omt( abs_pos );
        return visit_items_internal( here_tiny.cast_to_map(), rebase_bub( p ), func );
    }
}

/** @relates visitable */
VisitResponse map_selector::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( map_cursor &cursor : * ( const_cast<map_selector *>( this ) ) ) {
        if( cursor.visit_items( func ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse vehicle_cursor::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    const vehicle_part &vp = veh.part( part );
    const int idx = veh.part_with_feature( vp.mount, "CARGO", true );
    if( idx >= 0 ) {
        for( item &e : veh.get_items( veh.part( idx ) ) ) {
            if( visit_internal( func, &e ) == VisitResponse::ABORT ) {
                return VisitResponse::ABORT;
            }
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
VisitResponse vehicle_selector::visit_items(
    const std::function<VisitResponse( item *, item * )> &func ) const
{
    for( const vehicle_cursor &cursor :  *this ) {
        if( cursor.visit_items( func ) == VisitResponse::ABORT ) {
            return VisitResponse::ABORT;
        }
    }
    return VisitResponse::NEXT;
}

/** @relates visitable */
item visitable::remove_item( item &it )
{
    auto obj = remove_items_with( [&it]( const item & e ) {
        return &e == &it;
    }, 1 );
    if( !obj.empty() ) {
        return obj.front();

    } else {
        debugmsg( "Tried removing item '%s' (typeId=%s, charges=%d) "
                  "from object which did not contain it",
                  it.tname(), it.typeId().str(), it.charges );
        return item();
    }
}

/** @relates visitable */
std::list<item> item::remove_items_with( const std::function<bool( const item &e )>
        &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    contents.remove_internal( filter, count, res );

    // updating pockets is only necessary when removing mods,
    // but no way to determine where something got removed here
    ccb::domains::items::update_modified_pockets( *this );

    if( !res.empty() ) {
        on_contents_changed();
    }

    return res;
}

/** @relates visitable */
std::list<item> inventory::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    for( auto stack = items.begin(); stack != items.end() && count > 0; ) {
        std::list<item> &istack = *stack;
        const char original_invlet = istack.front().invlet;

        for( auto istack_iter = istack.begin(); istack_iter != istack.end() && count > 0; ) {
            if( filter( *istack_iter ) ) {
                count--;
                res.splice( res.end(), istack, istack_iter++ );
                // The non-first items of a stack may have different invlets, the code
                // in inventory only ever checks the invlet of the first item. This
                // ensures that the first item of a stack always has the same invlet, even
                // after the original first item was removed.
                if( istack_iter == istack.begin() && istack_iter != istack.end() ) {
                    istack_iter->invlet = original_invlet;
                }

            } else {
                ccb::domains::items::remove_internal( *(istack_iter),  filter, count, res );
                ++istack_iter;
            }
        }

        if( istack.empty() ) {
            stack = items.erase( stack );
        } else {
            ++stack;
        }
    }

    // Invalidate binning cache
    binned = false;

    return res;
}

// note this doesn't remove items from the copy list - this list will just contain extra items
// until the temp_crafting_inventory goes away (since this is an ephemeral class
std::list<item> temp_crafting_inventory::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    invalidate_query_cache();
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    for( auto iter = items.begin(); iter != items.end(); ) {
        if( filter( **iter ) ) {
            const int c = ( *iter )->count();
            res.push_back( **iter );
            iter = items.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many items" );
            }
            return res;
        }
    }

    for( auto iter = temp_owned_items.begin(); iter != temp_owned_items.end(); ) {
        if( filter( *iter ) ) {
            const int c = iter->count();
            res.push_back( *iter );
            for( auto it = item_copies.begin(); it != item_copies.end(); ) {
                if( *it == &*iter ) {
                    item_copies.erase( it );
                    break;
                }
                ++it;
            }
            iter = temp_owned_items.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many item copies" );
            }
            return res;
        }
    }

    for( auto iter = items_loc.begin(); iter != items_loc.end(); ) {
        if( filter( **iter ) ) {
            const int c = ( *iter )->count();
            res.push_back( **iter );
            iter = items_loc.erase( iter );
            count -= c;
        } else {
            ++iter;
        }
        if( count <= 0 ) {
            if( count < 0 ) {
                debugmsg( "temp_crafting_inventory::remove_items_with removed too many item locs" );
            }
            return res;
        }
    }

    return res;
}

std::list<item> outfit::remove_items_with( Character &guy,
        const std::function<bool( const item & )> &filter, int &count )
{
    std::list<item> res;
    for( auto iter = worn.begin(); iter != worn.end(); ) {
        if( filter( *iter ) ) {
            ccb::domains::items::on_takeoff( *(iter),  guy );
            res.splice( res.end(), worn, iter++ );
            if( --count == 0 ) {
                return res;
            }
        } else {
            ccb::domains::items::remove_internal( *(iter),  filter, count, res );
            if( count == 0 ) {
                return res;
            }
            ++iter;
        }
    }
    return res;
}

/** @relates visitable */
std::list<item> Character::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    invalidate_weight_carried_cache();

    // first try and remove items from the inventory
    res = inventory_.inv->remove_items_with( filter, count );
    count -= res.size();
    if( count == 0 ) {
        return res;
    }

    // then try any worn items
    std::list<item> worn_res = inventory_.worn.remove_items_with( *this, filter, count );
    res.insert( res.end(), worn_res.begin(), worn_res.end() );

    if( count > 0 ) {
        // finally try the currently wielded item (if any)
        if( filter( inventory_.weapon ) ) {
            res.push_back( remove_weapon() );
            count--;
        } else {
            ccb::domains::items::remove_internal( inventory_.weapon,  filter, count, res );
        }
    }

    return res;
}

/** @relates visitable */
std::list<item> map_cursor::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }

    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return res;
    }
    map &here = wr->current_map();
    if( !here.inbounds( pos_bub() ) ) {
        debugmsg( "cannot remove items from map: cursor out-of-bounds" );
        return res;
    }

    // fetch the appropriate item stack
    point_sm_ms offset;
    submap *sub = here.get_submap_at( pos_bub(), offset );
    cata::colony<item> &stack = sub->get_items( offset );

    for( auto iter = stack.begin(); iter != stack.end(); ) {
        if( filter( *iter ) ) {
            // if necessary remove item from the luminosity map
            sub->update_lum_rem( offset, *iter );
            if( iter->is_emissive() ) {
                ccb::domains::maps::set_lightmap_cache_dirty( here,  pos_bub().z() );
            }

            // finally remove the item
            res.push_back( *iter );
            iter = stack.erase( iter );

            if( --count == 0 ) {
                break;
            }
        } else {
            ccb::domains::items::remove_internal( *(iter),  filter, count, res );
            if( count == 0 ) {
                break;
            }
            ++iter;
        }
    }
    return res;
}

/** @relates visitable */
std::list<item> map_selector::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    for( map_cursor &cursor : *this ) {
        std::list<item> out = cursor.remove_items_with( filter, count );
        count -= out.size();
        res.splice( res.end(), out );
    }

    return res;
}

/** @relates visitable */
std::list<item> vehicle_cursor::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    if( count <= 0 ) {
        // nothing to do
        return res;
    }
    const vehicle_part &vp = veh.part( part );
    const int idx = veh.part_with_feature( vp.mount, "CARGO", false );
    if( idx < 0 ) {
        return res;
    }

    cata::colony<item> &items = veh.part( idx ).items;
    for( auto iter = items.begin(); iter != items.end(); ) {
        if( filter( *iter ) ) {
            if( iter->is_emissive() ) {
                if( veh.world() != nullptr && veh.world()->active_map_context() != nullptr ) {
                    map &here = veh.world()->current_map();
                    ccb::domains::maps::set_lightmap_cache_dirty( here, veh.bub_part_pos( here,
                            veh.part( part ) ).z() );
                }
            }
            res.push_back( *iter );
            iter = items.erase( iter );

            if( --count == 0 ) {
                return res;
            }
        } else {
            ccb::domains::items::remove_internal( *(iter),  filter, count, res );
            if( count == 0 ) {
                return res;
            }
            ++iter;
        }
    }

    if( !res.empty() ) {
        // if we removed any items then invalidate the cached mass
        ccb::domains::vehicles::kinematics::invalidate_mass( veh );
    }

    return res;
}

/** @relates visitable */
std::list<item> vehicle_selector::remove_items_with( const
        std::function<bool( const item &e )> &filter, int count )
{
    std::list<item> res;

    for( vehicle_cursor &cursor : *this ) {
        std::list<item> out = cursor.remove_items_with( filter, count );
        count -= out.size();
        res.splice( res.end(), out );
    }

    return res;
}

namespace
{
// Per-tool stock for charges_of dedup. Legacy contributes local charges;
// multimag records per-battery-pocket so shared-pool greedy can bill K uses
// without re-solving firing_requirements.
struct tool_stock_entry {
    enum class kind_t { LEGACY, MULTIMAG };
    kind_t kind = kind_t::LEGACY;
    bool uses_ups = false;
    bool uses_bionic = false;
    int local_charges = 0;
    const item *src = nullptr;
    std::vector<std::pair<int, int>> battery;
};
} // namespace

static tool_stock_entry build_multimag_entry( const item &e )
{
    tool_stock_entry out;
    out.kind = tool_stock_entry::kind_t::MULTIMAG;
    out.uses_ups = e.has_flag( json_flag_USE_UPS );
    out.uses_bionic = e.has_flag( json_flag_USES_BIONIC_POWER );
    out.src = &e;

    // Tools lower consumption_per_use into firing_requirements per_mode[DEFAULT].
    const std::vector<pocket_consumption_entry> *entries =
        e.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr ) {
        return out;
    }
    for( const pocket_consumption_entry &pce : *entries ) {
        const item_pocket *pkt = ccb::domains::items::pocket_by_id( e,  pce.pocket );
        if( pkt == nullptr || pce.qty < 1 ) {
            continue;
        }
        if( ccb::domains::items::pocket_accepts_battery( e,  pkt ) ) {
            out.battery.emplace_back( ccb::domains::items::ammo_remaining_in_pocket( e,  pce.pocket ), pce.qty );
        }
    }
    return out;
}

template <typename T>
static void scan_tool_charges( const T &self, const ccb::sim::WorldRuntime *&wr,
                               const itype_id &id,
                               const std::function<bool( const item & )> &filter,
                               bool in_tools, std::vector<tool_stock_entry> &entries,
                               int &raw_ups_charges )
{
    self.visit_items( [&]( const item * e, item * ) {
        if( ( id == e->typeId() || ( in_tools && id == e->ammo_current() ) ||
              ( id == itype_UPS && e->has_flag( flag_IS_UPS ) ) ) &&
            filter( *e ) && !e->is_broken() ) {
            if( wr == nullptr && e->runtime_state().world != nullptr ) {
                wr = e->runtime_state().world;
            }
            const ccb::sim::WorldRuntime *const item_wr =
                e->runtime_state().world != nullptr ? e->runtime_state().world : wr;
            const map *const here = ( item_wr != nullptr && item_wr->active_map_context() != nullptr ) ?
                                    &item_wr->current_map() : nullptr;
            if( id == itype_UPS && e->has_flag( flag_IS_UPS ) ) {
                const int ups = here != nullptr ?
                                ccb::domains::items::ammo_remaining_linked( *( e ), *here, nullptr ) :
                                e->ammo_remaining( nullptr );
                raw_ups_charges = sum_no_wrap( raw_ups_charges, ups );
            } else if( id != itype_UPS ) {
                if( ccb::domains::items::uses_firing_requirements( *( e ) ) ) {
                    entries.push_back( build_multimag_entry( *e ) );
                } else {
                    tool_stock_entry entry;
                    entry.kind = tool_stock_entry::kind_t::LEGACY;
                    if( e->count_by_charges() ) {
                        entry.local_charges = e->charges;
                    } else {
                        entry.local_charges = here != nullptr ?
                                              ccb::domains::items::ammo_remaining_linked( *( e ), *here, nullptr ) :
                                              e->ammo_remaining( nullptr );
                        entry.uses_ups = e->has_flag( json_flag_USE_UPS );
                        entry.uses_bionic = e->has_flag( json_flag_USES_BIONIC_POWER );
                    }
                    entries.push_back( entry );
                }
            }
        }
        return e->is_container() ? VisitResponse::NEXT : VisitResponse::SKIP;
    } );
}

template <typename M>
static int apply_external_pools_legacy( const M &main, const ccb::sim::WorldRuntime *const wr,
                                        const std::vector<tool_stock_entry> &entries, int limit,
                                        const std::function<void( int )> &visitor )
{
    int qty = 0;
    bool any_ups = false;
    bool any_bionic = false;
    for( const tool_stock_entry &e : entries ) {
        qty = sum_no_wrap( qty, e.local_charges );
        any_ups = any_ups || e.uses_ups;
        any_bionic = any_bionic || e.uses_bionic;
    }
    // bio_ups: USE_UPS tools also drain active bio_ups bionic energy.
    if( wr != nullptr && any_ups && qty < limit &&
        ccb::domains::character::has_active_bionic( wr->player(), bio_ups ) ) {
        qty = sum_no_wrap( qty, static_cast<int>( units::to_kilojoule(
                wr->player().get_power_level() ) ) );
    }
    if( wr != nullptr && any_bionic ) {
        qty = sum_no_wrap( qty, static_cast<int>( units::to_kilojoule(
                wr->player().get_power_level() ) ) );
    }
    if( qty < limit && any_ups ) {
        const int used_ups = main.charges_of( itype_UPS, limit - qty );
        qty += used_ups;
        if( visitor ) {
            visitor( used_ups );
        }
    }
    return std::min( qty, limit );
}

template <typename M>
static int apply_external_pools_multimag( const M &main, const ccb::sim::WorldRuntime *const wr,
        const std::vector<tool_stock_entry> &entries, int limit )
{
    bool any_ups = false;
    bool any_bionic = false;
    for( const tool_stock_entry &e : entries ) {
        any_ups = any_ups || e.uses_ups;
        any_bionic = any_bionic || e.uses_bionic;
    }
    // UPS goes through main so ground UPS in crafting_inventory is seen.
    // Character::charges_of(itype_UPS) strips bio_ups; add it back here.
    int external = 0;
    if( wr != nullptr && any_bionic ) {
        external = sum_no_wrap( external, static_cast<int>( units::to_kilojoule(
                wr->player().get_power_level() ) ) );
    }
    if( any_ups ) {
        if( wr != nullptr && ccb::domains::character::has_active_bionic( wr->player(), bio_ups ) ) {
            external = sum_no_wrap( external, static_cast<int>( units::to_kilojoule(
                    wr->player().get_power_level() ) ) );
        }
        external = sum_no_wrap( external, main.charges_of( itype_UPS, INT_MAX ) );
    }

    int total = 0;
    int external_remaining = external;
    map *const here = ( wr != nullptr && wr->active_map_context() != nullptr ) ?
                      &wr->current_map() : nullptr;
    for( const tool_stock_entry &e : entries ) {
        if( e.src == nullptr ) {
            continue;
        }
        // Cable to a linked vehicle battery is per-tool, not shared, so it
        // adds to this tool's budget without affecting the shared external.
        const int cable_pool = here != nullptr ?
                               ccb::domains::items::available_cable_charges( *( e.src ), *here ) : 0;
        const int budget = sum_no_wrap( external_remaining, cable_pool );
        const int uses = ccb::domains::items::feasible_tool_uses( *( e.src ),  budget );
        // Battery consumed for K uses is sum max(0, K * per_use - local) over
        // battery pockets. Drain cable first (matches firing-loop order), then
        // bill the remainder to the shared external pool.
        int64_t consumed = 0;
        for( const std::pair<int, int> &b : e.battery ) {
            const int64_t per = b.second;
            const int64_t local = b.first;
            consumed += std::max<int64_t>( 0, static_cast<int64_t>( uses ) * per - local );
        }
        const int64_t cable_used = std::min<int64_t>( consumed, cable_pool );
        const int64_t shared_used = consumed - cable_used;
        external_remaining -= static_cast<int>(
                                  std::min<int64_t>( shared_used, external_remaining ) );
        total = sum_no_wrap( total, uses );
        if( total >= limit ) {
            break;
        }
    }
    return std::min( total, limit );
}

template <typename M>
static int apply_external_pools( const M &main, const ccb::sim::WorldRuntime *const wr,
                                 const std::vector<tool_stock_entry> &entries, int limit,
                                 const std::function<void( int )> &visitor, int raw_ups_charges )
{
    if( raw_ups_charges > 0 ) {
        return std::min( raw_ups_charges, limit );
    }
    std::vector<tool_stock_entry> legacy;
    std::vector<tool_stock_entry> multi;
    legacy.reserve( entries.size() );
    multi.reserve( entries.size() );
    for( const tool_stock_entry &e : entries ) {
        if( e.kind == tool_stock_entry::kind_t::MULTIMAG ) {
            multi.push_back( e );
        } else {
            legacy.push_back( e );
        }
    }
    int total = 0;
    if( !legacy.empty() ) {
        total = sum_no_wrap( total, apply_external_pools_legacy( main, wr, legacy, limit, visitor ) );
    }
    if( !multi.empty() && total < limit ) {
        total = sum_no_wrap( total, apply_external_pools_multimag( main, wr, multi, limit - total ) );
    }
    return std::min( total, limit );
}

template <typename T, typename M>
static int charges_of_internal( const T &self, const M &main, const ccb::sim::WorldRuntime *wr,
                                const itype_id &id, int limit,
                                const std::function<bool( const item & )> &filter,
                                const std::function<void( int )> &visitor, bool in_tools )
{
    std::vector<tool_stock_entry> entries;
    int raw_ups_charges = 0;
    scan_tool_charges( self, wr, id, filter, in_tools, entries, raw_ups_charges );
    if( wr == nullptr && !entries.empty() && g != nullptr ) {
        wr = &g->runtime(); // WAVE2-CROSS-SHARD
    }
    return apply_external_pools( main, wr, entries, limit, visitor, raw_ups_charges );
}

template <typename T>
static std::pair<int, int> kcal_range_of_internal( const T &self, const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character )
{
    std::pair<int, int> result( INT_MAX, INT_MIN );
    self.visit_items( [&result, &id, &filter, &player_character]( const item * e, item * ) {
        if( e->typeId() == id && filter( *e ) ) {
            int kcal = ccb::domains::character::compute_effective_nutrients( player_character,  *e ).kcal();
            if( kcal < result.first ) {
                result.first = kcal;
            }
            if( kcal > result.second ) {
                result.second = kcal;
            }
        }
        return VisitResponse::NEXT;
    } );
    return result;
}

std::pair<int, int> read_only_visitable::kcal_range( const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character ) const
{
    return kcal_range_of_internal( *this, id, filter, player_character );
}

std::pair<int, int> inventory::kcal_range( const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character ) const
{
    return kcal_range_of_internal( *this, id, filter, player_character );
}

std::pair<int, int> ccb::domains::character::kcal_range( const Character &char_self,  const itype_id &id,
        const std::function<bool( const item & )> &filter, Character &player_character )
{
    return kcal_range_of_internal( char_self, id, filter, player_character );
}

/** @relates visitable */
int read_only_visitable::charges_of( const itype_id &what, int limit,
                                     const std::function<bool( const item & )> &filter,
                                     const std::function<void( int )> &visitor, bool in_tools ) const
{
    return charges_of_internal( *this, *this, nullptr, what, limit,
                                filter, visitor, in_tools );
}

int read_only_visitable::charges_of_in_world( const ccb::sim::WorldRuntime *world,
        const itype_id &what, int limit, const std::function<bool( const item & )> &filter,
        const std::function<void( int )> &visitor, bool in_tools ) const
{
    return charges_of_internal( *this, *this, world, what, limit, filter, visitor, in_tools );
}

namespace
{
// The index already follows the appropriate traversal.  Visiting a candidate
// must not recursively count its children a second time.
struct crafting_index_view {
    const std::vector<item *> &items;
    void visit_items( const std::function<VisitResponse( item *, item * )> &func ) const {
        for( item *node : items ) {
            if( func( node, nullptr ) == VisitResponse::ABORT ) {
                break;
            }
        }
    }
};
} // namespace

int temp_crafting_inventory::charges_of( const itype_id &what, int limit,
        const std::function<bool( const item & )> &filter,
        const std::function<void( int )> &visitor, bool in_tools ) const
{
    // Ammo-type queries can match tools of other types; keep their full traversal.
    if( !in_tools ) {
        if( const std::vector<item *> *matches = cached_items( what, true ) ) {
            return charges_of_internal( crafting_index_view{ *matches }, *this,
                                        nullptr, what,
                                        limit, filter, visitor, false );
        }
    }
    return read_only_visitable::charges_of( what, limit, filter, visitor, in_tools );
}

/** @relates visitable */
int inventory::charges_of( const itype_id &what, int limit,
                           const std::function<bool( const item & )> &filter,
                           const std::function<void( int )> &visitor, bool in_tools ) const
{
    const itype_bin &binned = get_binned_items();
    const auto iter = what == itype_UPS ? std::find_if( binned.begin(),
    binned.end(), [&what]( itype_bin::value_type const & it ) {
        return it.first == what || it.first->has_flag( flag_IS_UPS );
    } ) : binned.find( what );
    if( iter == binned.end() ) {
        return 0;
    }

    // Scan every matching item into one entry list so apply_external_pools can
    // dedup the shared UPS / bionic pool across tools (legacy and multimag).
    std::vector<tool_stock_entry> entries;
    int raw_ups_charges = 0;
    const ccb::sim::WorldRuntime *wr = world();
    for( const item *it : iter->second ) {
        scan_tool_charges( *it, wr, what, filter, in_tools, entries, raw_ups_charges );
    }
    if( wr == nullptr && !entries.empty() && g != nullptr ) {
        wr = &g->runtime(); // STEP3-LEGACY-WRAPPER (LF-ONLY)
    }
    return apply_external_pools( *this, wr, entries, limit, visitor, raw_ups_charges );
}

/** @relates visitable */
int Character::charges_of( const itype_id &what, int limit,
                           const std::function<bool( const item & )> &filter,
                           const std::function<void( int )> &visitor, bool in_tools ) const
{
    if( what == itype_UPS ) {
        int ups_power = units::to_kilojoule( ccb::domains::character::available_ups( *this ) );
        if( ccb::domains::character::has_active_bionic( *this,  bio_ups ) ) {
            // Subtract bionic UPS as that is not handled here
            ups_power -= units::to_kilojoule( get_power_level() );
        }
        return std::min( ups_power, limit );
    }
    return charges_of_internal( *this, *this, world(), what, limit, filter, visitor, in_tools );
}

template <typename T>
static int amount_of_internal( const T &self, const itype_id &id, bool pseudo, int limit,
                               const std::function<bool( const item & )> &filter )
{
    int qty = 0;
    self.visit_items( [&qty, &id, &pseudo, &limit, &filter]( const item * e, item * ) {
        if( ( id == itype_any || e->typeId() == id ) &&
            !e->has_flag( json_flag_ITEM_BROKEN ) && filter( *e ) &&
            ( pseudo || !e->has_flag( json_flag_PSEUDO ) ) ) {
            qty = sum_no_wrap( qty, 1 );
        }
        return qty != limit ? VisitResponse::NEXT : VisitResponse::ABORT;
    } );
    return qty;
}

/** @relates visitable */
int read_only_visitable::amount_of( const itype_id &what, bool pseudo, int limit,
                                    const std::function<bool( const item & )> &filter ) const
{
    return amount_of_internal( *this, what, pseudo, limit, filter );
}

int temp_crafting_inventory::amount_of( const itype_id &what, bool pseudo, int limit,
                                        const std::function<bool( const item & )> &filter ) const
{
    // A zero limit makes the generic visitor stop even at an unrelated first item.
    if( what != itype_any && limit != 0 ) {
        if( const std::vector<item *> *matches = cached_items( what ) ) {
            return amount_of_internal( crafting_index_view{ *matches }, what, pseudo, limit, filter );
        }
    }
    return read_only_visitable::amount_of( what, pseudo, limit, filter );
}

/** @relates visitable */
int inventory::amount_of( const itype_id &what, bool pseudo, int limit,
                          const std::function<bool( const item & )> &filter ) const
{
    const itype_bin &binned = get_binned_items();
    const auto iter = binned.find( what );
    if( iter == binned.end() && what != itype_any ) {
        return 0;
    }

    int res = 0;
    if( what == itype_any ) {
        for( const auto &kv : binned ) {
            for( const item *it : kv.second ) {
                res = sum_no_wrap( res, it->amount_of( what, pseudo, limit, filter ) );
            }
        }
    } else {
        for( const item *it : iter->second ) {
            res = sum_no_wrap( res, it->amount_of( what, pseudo, limit, filter ) );
        }
    }

    return std::min( limit, res );
}

/** @relates visitable */
int Character::amount_of( const itype_id &what, bool pseudo, int limit,
                          const std::function<bool( const item & )> &filter ) const
{
    if( pseudo ) {
        for( const item *pseudos : ccb::domains::character::get_pseudo_items( *this ) ) {
            if( pseudos->typeId() == what ) {
                return 1;
            }
        }
    }

    if( what == itype_apparatus && pseudo ) {
        int qty = 0;
        visit_items( [&qty, &limit, &filter]( const item * e, item * ) {
            if( ccb::domains::items::get_quality( *(e),  qual_SMOKE_PIPE ) >= 1 && filter( *e ) ) {
                qty = sum_no_wrap( qty, 1 );
            }
            return qty < limit ? VisitResponse::SKIP : VisitResponse::ABORT;
        } );
        return std::min( qty, limit );
    }

    return amount_of_internal( *this, what, pseudo, limit, filter );
}

/** @relates visitable */
bool read_only_visitable::has_amount( const itype_id &what, int qty, bool pseudo,
                                      const std::function<bool( const item & )> &filter ) const
{
    return amount_of( what, pseudo, qty, filter ) == qty;
}
