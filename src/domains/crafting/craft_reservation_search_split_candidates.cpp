#include "domains/crafting/craft_reservation_search.h"

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include <item.h>
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <map>
#include <memory>
#include <string_view>

#include "domains/systems/calendar.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

#include "domains/crafting/craft_reservation_search_split_internal.h"

// nullopt rejects the candidate; lower ranks better.
static std::optional<int> score_reservation_candidate(
    const provider_candidate &cand, const craft_reservation::binding &req,
    const Character *who )
{
    // Non-item providers rank first, leaving the player their portable tools.
    switch( cand.kind ) {
        case craft_reservation::provider_kind::furniture:
        case craft_reservation::provider_kind::terrain: {
            if( req.req != craft_reservation::requirement_kind::quality ) {
                return cand.pseudo_type == req.tool_type ? std::optional<int>( 0 )
                       : std::nullopt;
            }
            const int level = provider_pseudo_quality( cand, req.qual, who );
            return level >= req.level ? std::optional<int>( level ) : std::nullopt;
        }
        case craft_reservation::provider_kind::vehicle_part: {
            if( req.req != craft_reservation::requirement_kind::quality ) {
                return cand.pseudo_type == req.tool_type ? std::optional<int>( 1 )
                       : std::nullopt;
            }
            const int level = provider_pseudo_quality( cand, req.qual, who );
            return level >= req.level ? std::optional<int>( 1 + level ) : std::nullopt;
        }
        case craft_reservation::provider_kind::environment: {
            // Ranks ahead of anything exclusive: binding a fire denies nobody.
            if( req.req != craft_reservation::requirement_kind::quality ) {
                return cand.pseudo_type == req.tool_type ? std::optional<int>( 0 )
                       : std::nullopt;
            }
            return provider_pseudo_quality( cand, req.qual, who ) >= req.level
                   ? std::optional<int>( 0 )
                   : std::nullopt;
        }
        case craft_reservation::provider_kind::intrinsic: {
            if( who == nullptr || who->getID() != cand.intrinsic_owner ) {
                return std::nullopt;
            }
            if( req.req != craft_reservation::requirement_kind::presence_tool ) {
                if( !cand.pseudo_type.is_null() ) {
                    return std::nullopt;
                }
                // Capacity, not presence: one mutation must not cover several
                // occurrences.  Not has_quality, which also walks the crafter's items,
                // so a carried tool would bind as an innate capability and hide nothing.
                if( !ccb::domains::character::has_intrinsic_quality( *(who),  req.qual, req.level, req.group_count ) ) {
                    return std::nullopt;
                }
                return std::optional<int>( 100 );
            }
            if( cand.pseudo_type != req.tool_type ) {
                return std::nullopt;
            }
            return std::optional<int>( 100 );
        }
        case craft_reservation::provider_kind::item:
            break;
        default:
            return std::nullopt;
    }

    if( cand.it == nullptr || cand.it->has_flag( flag_ITEM_BROKEN ) ) {
        return std::nullopt;
    }
    if( req.req == craft_reservation::requirement_kind::quality ) {
        const int level = provider_quality_level( *cand.it, req.qual, who,
            true );
        if( level < req.level ) {
            return std::nullopt;
        }
        return 10000 + ( cand.nested ? 1000 : 0 ) + level * 10 +
               ( cand.it->is_favorite ? 1 : 0 );
    }
    if( cand.it->typeId() != req.tool_type ) {
        return std::nullopt;
    }
    return 10000 + ( cand.nested ? 1000 : 0 ) + ( cand.it->is_favorite ? 1 : 0 );
}

// One candidate per merge class, so a group cannot be covered by two providers the gate
// counts as one.  Reservation filtering has already run, so a claimed member never
// represents its class, and a member this craft already holds keeps its own.
std::vector<provider_candidate> collapse_merge_classes(
    const std::vector<provider_candidate> &available,
    const std::vector<craft_reservation::binding> &held,
    const std::vector<craft_reservation::binding> &requests, const Character *who )
{
    std::vector<const provider_candidate *> order;
    order.reserve( available.size() );
    for( const provider_candidate &cand : available ) {
        order.push_back( &cand );
    }
    const auto best_score = [&requests, who]( const provider_candidate & cand ) {
        std::optional<int> best;
        for( const craft_reservation::binding &req : requests ) {
            const std::optional<int> score = score_reservation_candidate( cand, req, who );
            if( score && ( !best || *score < *best ) ) {
                best = score;
            }
        }
        return best;
    };
    const auto already_held = [&held]( const provider_candidate & cand ) {
        for( const craft_reservation::binding &b : held ) {
            if( b.kind == cand.kind && b.provider_uid == cand.provider_uid &&
                b.pseudo_type == cand.pseudo_type ) {
                return true;
            }
        }
        return false;
    };
    // Held first, then by score, so the representative is the one binding would prefer
    // rather than whichever source happened to be enumerated first.
    std::stable_sort( order.begin(), order.end(),
    [&]( const provider_candidate * a, const provider_candidate * b ) {
        if( already_held( *a ) != already_held( *b ) ) {
            return already_held( *a );
        }
        const std::optional<int> lhs = best_score( *a );
        const std::optional<int> rhs = best_score( *b );
        if( lhs.has_value() != rhs.has_value() ) {
            return lhs.has_value();
        }
        if( lhs && *lhs != *rhs ) {
            return *lhs < *rhs;
        }
        return ccb::internal::craft_reservation_search_split::provider_identity( *a ) < ccb::internal::craft_reservation_search_split::provider_identity( *b );
    } );

    std::vector<const provider_candidate *> kept;
    for( const provider_candidate *cand : order ) {
        const bool merged = std::any_of( kept.begin(), kept.end(),
        [cand]( const provider_candidate * other ) {
            return candidate_merges_with( *cand, *other );
        } );
        if( !merged ) {
            kept.push_back( cand );
        }
    }

    std::vector<provider_candidate> out;
    out.reserve( kept.size() );
    // Enumeration order, which class building and the fingerprint both depend on.
    for( const provider_candidate &cand : available ) {
        if( std::find( kept.begin(), kept.end(), &cand ) != kept.end() ) {
            out.push_back( cand );
        }
    }
    return out;
}

// Whether an abstract multiset can back `wanted` occurrences at once.  Abstract
// providers are shared, so they are never taken, but a group's slots still map onto
// distinct sources.
static bool abstract_capacity_allows( const provider_candidate &cand,
                                      const craft_reservation::binding &req,
                                      const step_source_context &src,
                                      const std::vector<provider_candidate> &pool, int wanted )
{
    if( cand.kind == craft_reservation::provider_kind::intrinsic ) {
        if( src.present_char == nullptr ) {
            return false;
        }
        if( req.req == craft_reservation::requirement_kind::presence_tool ) {
            return intrinsic_exposure( *src.present_char, req.tool_type ) >= wanted;
        }
        return ccb::domains::character::has_intrinsic_quality( *(src.present_char),  req.qual, req.level, wanted );
    }
    if( cand.kind == craft_reservation::provider_kind::environment ) {
        const int sources = std::count_if( pool.begin(), pool.end(),
        [&cand]( const provider_candidate & other ) {
            return other.kind == craft_reservation::provider_kind::environment &&
                   other.pseudo_type == cand.pseudo_type;
        } );
        return sources >= wanted;
    }
    return true;
}

// What selecting a candidate takes out of the pool, so two candidates that look alike
// but hide different things never collapse into one class.
static std::string exclusion_signature( const provider_candidate &cand,
                                        const std::vector<provider_candidate> &pool )
{
    std::map<itype_id, int> charges;
    std::set<itype_id> tools;
    for( const provider_candidate &other : pool ) {
        const bool same_unit =
            cand.kind == craft_reservation::provider_kind::item
            ? other.kind == craft_reservation::provider_kind::item &&
            other.root_uid == cand.root_uid
            : cand.kind == craft_reservation::provider_kind::vehicle_part
            ? other.kind == craft_reservation::provider_kind::vehicle_part &&
            other.provider_uid == cand.provider_uid
            // Both tile kinds, since provider_tile_reserved hides everything the tile
            // offers rather than only the pseudo tools of one kind.
            : cand.tile && other.tile == cand.tile &&
            ( other.kind == craft_reservation::provider_kind::furniture ||
              other.kind == craft_reservation::provider_kind::terrain );
        if( !same_unit ) {
            continue;
        }
        if( other.it != nullptr ) {
            charges[other.it->typeId()] += other.it->ammo_remaining();
        } else {
            tools.insert( other.pseudo_type );
        }
    }
    std::string sig;
    for( const std::pair<const itype_id, int> &c : charges ) {
        sig += c.first.str() + ':' + std::to_string( c.second ) + ',';
    }
    sig += '|';
    for( const itype_id &t : tools ) {
        sig += t.str() + ',';
    }
    return sig;
}

// What makes two candidates interchangeable.  Abstract providers hide nothing, so they
// collapse on capability alone.
static std::string candidate_class_key( const provider_candidate &cand,
                                        const std::vector<std::optional<int>> &scores,
                                        const std::string &signature )
{
    std::string key = std::to_string( static_cast<int>( cand.kind ) ) + '/' +
                      cand.pseudo_type.str() + '/' +
                      ( cand.it != nullptr ? cand.it->typeId().str() : std::string() ) + '/' +
                      ( cand.carried ? '1' : '0' ) + '/';
    for( const std::optional<int> &s : scores ) {
        key += s ? std::to_string( *s ) : std::string( "x" );
        key += ',';
    }
    return key + signature;
}

// `available` supplies the members; `pool` is the uncollapsed set the exclusion signature
// is measured against, since a merge class hides only its representative but a debit can
// still reach every stack behind it.  `held` names what this craft already has, which is
// hidden already and so costs nothing more to reuse.
std::vector<candidate_class> build_candidate_classes(
    const std::vector<provider_candidate> &available,
    const std::vector<provider_candidate> &pool,
    const std::vector<craft_reservation::binding> &requests,
    const std::vector<craft_reservation::binding> &held, const Character *who )
{
    std::set<provider_key> held_keys;
    for( const craft_reservation::binding &b : held ) {
        if( b.kind == craft_reservation::provider_kind::item ||
            b.kind == craft_reservation::provider_kind::vehicle_part ) {
            held_keys.insert( provider_key{ 1, b.provider_uid, tripoint_abs_ms() } );
        } else if( b.tile ) {
            held_keys.insert( provider_key{ 2, 0, *b.tile } );
        }
    }
    std::set<const provider_candidate *> held_members;
    std::map<std::string, candidate_class> by_key;
    // Units are numbered rather than compared as text: the order only has to be stable.
    std::map<std::string, size_t> unit_ids;
    std::map<const provider_candidate *, size_t> unit_of;
    for( const provider_candidate &cand : available ) {
        std::vector<std::optional<int>> scores;
        scores.reserve( requests.size() );
        bool usable = false;
        for( const craft_reservation::binding &req : requests ) {
            scores.push_back( score_reservation_candidate( cand, req, who ) );
            usable = usable || scores.back().has_value();
        }
        if( !usable ) {
            continue;
        }
        const std::string signature =
            ccb::internal::craft_reservation_search_split::provider_is_exclusive( cand ) ? exclusion_signature( cand, pool ) : std::string();
        const std::string key = candidate_class_key( cand, scores, signature );
        candidate_class &cls = by_key[key];
        cls.key = key;
        cls.scores = scores;
        cls.abstract = !ccb::internal::craft_reservation_search_split::provider_is_exclusive( cand );
        cls.members.push_back( &cand );
        if( ccb::internal::craft_reservation_search_split::provider_is_exclusive( cand ) && held_keys.count( ccb::internal::craft_reservation_search_split::provider_identity( cand ) ) > 0 ) {
            held_members.insert( &cand );
        }
        const std::string unit = ccb::internal::craft_reservation_search_split::exclusion_unit_key( cand );
        const auto inserted = unit_ids.emplace( unit, unit_ids.size() );
        unit_of[&cand] = inserted.first->second;
    }

    std::vector<candidate_class> classes;
    classes.reserve( by_key.size() );
    for( std::pair<const std::string, candidate_class> &entry : by_key ) {
        candidate_class &cls = entry.second;
        // Draining one unit before opening another hides strictly less, so the fixed
        // order is optimal and never needs searching over.  A member already held hides
        // nothing at all, which is why those come first.
        std::stable_sort( cls.members.begin(), cls.members.end(),
        [&unit_of, &held_members]( const provider_candidate * a, const provider_candidate * b ) {
            const bool a_held = held_members.count( a ) > 0;
            const bool b_held = held_members.count( b ) > 0;
            if( a_held != b_held ) {
                return a_held;
            }
            if( unit_of[a] != unit_of[b] ) {
                return unit_of[a] < unit_of[b];
            }
            return ccb::internal::craft_reservation_search_split::provider_identity( *a ) < ccb::internal::craft_reservation_search_split::provider_identity( *b );
        } );
        cls.held = 0;
        for( const provider_candidate *member : cls.members ) {
            if( held_members.count( member ) > 0 ) {
                ++cls.held;
            }
        }
        classes.push_back( std::move( cls ) );
    }
    return classes;
}

// Which class a request prefers, so the search tries the cheapest branch first.
std::vector<size_t> classes_for_request( const std::vector<candidate_class> &classes,
        size_t request_index )
{
    std::vector<size_t> order;
    for( size_t c = 0; c < classes.size(); ++c ) {
        if( classes[c].scores[request_index] ) {
            order.push_back( c );
        }
    }
    std::stable_sort( order.begin(), order.end(), [&]( size_t a, size_t b ) {
        return *classes[a].scores[request_index] < *classes[b].scores[request_index];
    } );
    return order;
}

// Two prefixes that took the same members of the same classes serve the same future
// groups, because every member of a class satisfies the same requests.  Only sound at
// group entry: mid-group the per-group identities decide what is still takeable, and
// they are not in the key.
static std::string memo_key( size_t depth, const search_state &state )
{
    std::string key = std::to_string( depth ) + ':';
    for( int used : state.usage ) {
        key += std::to_string( used ) + ',';
    }
    // Which multiset each held slot sits in, and which group minted it.  Two prefixes with
    // equal usage counts can still leave a later group different slots to share, which
    // decides whether it needs capacity of its own.
    std::vector<std::string> slots;
    for( const craft_reservation::binding &b : state.selected ) {
        if( b.occurrence_slot < 0 ) {
            continue;
        }
        slots.push_back( std::to_string( static_cast<int>( b.kind ) ) + '/' +
                         std::to_string( b.intrinsic_owner.get_value() ) + '/' +
                         b.qual.str() + '/' + std::to_string( b.level ) + '/' +
                         b.pseudo_type.str() + '/' +
                         std::to_string( b.group_index ) + '/' +
                         std::to_string( b.occurrence_slot ) );
    }
    std::sort( slots.begin(), slots.end() );
    key += '|';
    for( const std::string &slot : slots ) {
        key += slot + ';';
    }
    return key;
}

// Slots already held in one abstract multiset, keyed the way the multiset is: by
// capability for an intrinsic quality, by type for everything else.
static std::vector<std::pair<int, int>> abstract_slots_in_multiset(
    const search_state &state, const provider_candidate &cand,
    const craft_reservation::binding &req )
{
    std::vector<std::pair<int, int>> slots;
    for( const craft_reservation::binding &b : state.selected ) {
        if( b.occurrence_slot < 0 || b.kind != cand.kind ) {
            continue;
        }
        const bool same_source =
            cand.kind == craft_reservation::provider_kind::intrinsic
            ? b.intrinsic_owner == cand.intrinsic_owner &&
            ( req.req == craft_reservation::requirement_kind::presence_tool
              ? b.pseudo_type == cand.pseudo_type
              : b.qual == req.qual && b.level == req.level )
            : b.pseudo_type == cand.pseudo_type;
        if( same_source ) {
            slots.emplace_back( b.group_index, b.occurrence_slot );
        }
    }
    return slots;
}

// Providers this group already holds, so its slots stay distinct while reuse across
// groups stays free.  Seeded from surviving bindings as well as this pass's picks.
static std::set<provider_key> group_taken( const search_state &state, int group )
{
    std::set<provider_key> taken;
    for( const craft_reservation::binding &b : state.selected ) {
        if( b.group_index != group ) {
            continue;
        }
        if( b.kind == craft_reservation::provider_kind::item ||
            b.kind == craft_reservation::provider_kind::vehicle_part ) {
            taken.insert( provider_key{ 1, b.provider_uid, tripoint_abs_ms() } );
        } else if( b.tile ) {
            taken.insert( provider_key{ 2, 0, *b.tile } );
        }
    }
    return taken;
}

// Take one more provider for the group at `depth`, trying each class in score order.
static selection_result take_one( selection_context &ctx, size_t depth, search_state &state )
{
    const int group = ctx.groups[depth].first;
    const std::set<provider_key> taken = group_taken( state, group );
    // A group is an OR of alternatives, so once one is chosen the rest of its providers
    // come from that same alternative rather than a mixture.
    int chosen_alternative = -1;
    for( const craft_reservation::binding &b : state.selected ) {
        if( b.group_index == group ) {
            chosen_alternative = b.alternative_index;
            break;
        }
    }
    bool budget_ran_out = false;
    for( size_t r = 0; r < ctx.requests->size(); ++r ) {
        const craft_reservation::binding &req = ( *ctx.requests )[r];
        if( req.group_index != group ||
            ( chosen_alternative >= 0 && req.alternative_index != chosen_alternative ) ) {
            continue;
        }
        // Scoped to the alternative: a class that cannot fill a wide alternative may
        // still be all a narrow one needs.
        std::set<size_t> tried;
        for( size_t c : classes_for_request( *ctx.classes, r ) ) {
            if( !tried.insert( c ).second ) {
                continue;
            }
            const candidate_class &cls = ( *ctx.classes )[c];
            const int used = state.usage[c];
            // Members already taken by an earlier group are free to reuse and hide
            // nothing further, so they are offered before opening a new one.
            std::vector<int> choices;
            choices.reserve( used + 1 );
            for( int m = 0; m < used; ++m ) {
                choices.push_back( m );
            }
            if( cls.abstract ) {
                choices.push_back( 0 );
            } else if( used < static_cast<int>( cls.members.size() ) ) {
                choices.push_back( used );
            }

            // A slot another group already minted for this source is reused rather than
            // claiming the multiset's capacity twice.
            std::vector<int> shared_slots;
            int multiset_held = 0;
            if( cls.abstract && !cls.members.empty() ) {
                const std::vector<std::pair<int, int>> slots =
                    abstract_slots_in_multiset( state, *cls.members[0], req );
                std::set<int> own_slots;
                std::set<int> distinct;
                for( const std::pair<int, int> &held : slots ) {
                    distinct.insert( held.second );
                    if( held.first == group ) {
                        own_slots.insert( held.second );
                    }
                }
                // Capacity is spent per slot, and one slot may back several groups.
                multiset_held = static_cast<int>( distinct.size() );
                for( const std::pair<int, int> &held : slots ) {
                    // A slot this group already holds cannot fill a second of its
                    // occurrences, or one source would cover a two-provider group.
                    if( held.first != group && own_slots.count( held.second ) == 0 ) {
                        shared_slots.push_back( held.second );
                    }
                }
            }

            for( const int member : choices ) {
                const bool fresh = !cls.abstract && member == used;
                const provider_candidate &cand = *cls.members[cls.abstract ? 0 : member];
                if( ccb::internal::craft_reservation_search_split::provider_is_exclusive( cand ) &&
                    taken.count( ccb::internal::craft_reservation_search_split::provider_identity( cand ) ) > 0 ) {
                    continue;
                }
                const bool shares_slot = cls.abstract && !shared_slots.empty();
                if( cls.abstract && !shares_slot &&
                    !abstract_capacity_allows( cand, req, *ctx.src, *ctx.bindable,
                                               multiset_held + 1 ) ) {
                    continue;
                }

                craft_reservation::binding bound = req;
                bound.kind = cand.kind;
                bound.provider_uid = cand.provider_uid;
                bound.tile = cand.tile;
                bound.furn = cand.furn;
                bound.ter = cand.ter;
                bound.intrinsic_owner = cand.intrinsic_owner;
                if( cand.kind == craft_reservation::provider_kind::intrinsic ) {
                    // Keyed by capability, so a quality binding names no item type.
                    bound.pseudo_type = req.req == craft_reservation::requirement_kind::quality
                                        ? itype_id::NULL_ID()
                                        : cand.pseudo_type;
                    bound.occurrence_slot = shares_slot ? shared_slots.front()
                                            : state.next_abstract_slot++;
                } else if( cand.kind == craft_reservation::provider_kind::environment ) {
                    bound.pseudo_type = cand.pseudo_type;
                    bound.occurrence_slot = shares_slot ? shared_slots.front()
                                            : state.next_abstract_slot++;
                } else if( cand.kind != craft_reservation::provider_kind::item ) {
                    bound.pseudo_type = cand.pseudo_type;
                }

                const bool claims_capacity = fresh || ( cls.abstract && !shares_slot );
                state.selected.push_back( bound );
                if( claims_capacity ) {
                    ++state.usage[c];
                }
                if( ctx.expansions_left == 0 ) {
                    state.selected.pop_back();
                    if( claims_capacity ) {
                        --state.usage[c];
                    }
                    if( bound.occurrence_slot >= 0 && !shares_slot ) {
                        --state.next_abstract_slot;
                    }
                    return selection_result::undetermined;
                }
                --ctx.expansions_left;
                const bool pool_ok = ctx.pool_feasible( state.selected );
                if( pool_ok ) {
                    int held = 0;
                    for( const craft_reservation::binding &b : state.selected ) {
                        if( b.group_index == group ) {
                            ++held;
                        }
                    }
                    const int left = std::max( 0, std::max( 1, req.group_count ) - held );
                    const selection_result rest = assign_from( ctx, depth, left, state );
                    if( rest == selection_result::feasible ) {
                        return rest;
                    }
                    budget_ran_out = budget_ran_out || rest == selection_result::undetermined;
                }
                state.selected.pop_back();
                if( claims_capacity ) {
                    --state.usage[c];
                }
                if( bound.occurrence_slot >= 0 && !shares_slot ) {
                    --state.next_abstract_slot;
                }
            }
        }
    }
    return budget_ran_out ? selection_result::undetermined : selection_result::infeasible;
}

selection_result assign_from( selection_context &ctx, size_t depth, int remaining,
                              search_state &state )
{
    if( remaining > 0 ) {
        // Only at group entry, where no per-group identity is held yet and the usage
        // vector alone decides what the remainder can do.
        const bool memoizable = remaining == ctx.groups[depth].second;
        const std::string key = memoizable ? memo_key( depth, state ) : std::string();
        if( memoizable && ctx.failed.count( key ) > 0 ) {
            return selection_result::infeasible;
        }
        const selection_result res = take_one( ctx, depth, state );
        if( memoizable && res == selection_result::infeasible ) {
            ctx.failed.insert( key );
        }
        return res;
    }
    if( depth + 1 >= ctx.groups.size() ) {
        return selection_result::feasible;
    }
    return assign_from( ctx, depth + 1, ctx.groups[depth + 1].second, state );
}
