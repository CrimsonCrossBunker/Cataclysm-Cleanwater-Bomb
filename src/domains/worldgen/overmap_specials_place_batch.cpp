#include "domains/worldgen/overmap_internal.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"

namespace
{

using ccb::internal::overmap_split::allows_atlas_military_base;

void filter_and_draw_specials_batch( const overmap &om, overmap_special_batch &enabled_specials )
{
    bool overmap_has_lake = false;
    bool overmap_has_ocean = false;
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT && !overmap_has_lake; z++ ) {
        for( int x = 0; x < OMAPX && !overmap_has_lake; x++ ) {
            for( int y = 0; y < OMAPY && !overmap_has_lake; y++ ) {
                overmap_has_lake = om.ter_unsafe( { x, y, z } )->is_lake();
            }
        }
    }
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT && !overmap_has_ocean; z++ ) {
        for( int x = 0; x < OMAPX && !overmap_has_ocean; x++ ) {
            for( int y = 0; y < OMAPY && !overmap_has_ocean; y++ ) {
                overmap_has_ocean = om.ter_unsafe( { x, y, z } )->is_ocean();
            }
        }
    }

    for( auto iter = enabled_specials.begin(); iter != enabled_specials.end(); ) {
        if( iter->special_details->has_flag( "LAKE" ) && !overmap_has_lake ) {
            iter = enabled_specials.erase( iter );
            continue;
        }
        if( iter->special_details->has_flag( "OCEAN" ) && !overmap_has_ocean ) {
            iter = enabled_specials.erase( iter );
            continue;
        }

        if( allows_atlas_military_base( om.world(), *iter->special_details ) ) {
            const int maximum = iter->special_details->get_constraints().occurrences.max;
            const bool eligible = north_america::military_base_region( om.pos(),
                om.world() != nullptr ? ccb::domains::game::get_seed( *om.world() ) : 0U );
            iter->instances_placed = eligible ? std::max( 0, maximum - 1 ) : maximum;
            ++iter;
            continue;
        }

        const bool unique = iter->special_details->has_flag( "OVERMAP_UNIQUE" );
        const bool globally_unique = iter->special_details->has_flag( "GLOBALLY_UNIQUE" );
        if( unique || globally_unique ) {
            const overmap_special_id &id = iter->special_details->id;
            const overmap_special_placement_constraints &constraints =
                iter->special_details->get_constraints();
            const int occ_min = constraints.occurrences.min;
            const int occ_max = constraints.occurrences.max;

            if( occ_min <= 0 || occ_max <= 0 ) {
                iter = enabled_specials.erase( iter );
                continue;
            }
            overmapbuffer *const omb = om.world() != nullptr ? om.world()->overmaps() : nullptr;
            if( omb == nullptr ) {
                ++iter;
                continue;
            }
            if( globally_unique && omb->contains_unique_special( id ) ) {
                iter = enabled_specials.erase( iter );
                continue;
            }

            unique_special_deck_state &deck =
                omb->get_deck_state( id, occ_min, occ_max );

            if( deck.to_place <= 0 ) {
                if( deck.successes_remain > 0 &&
                    ccb::sim::random::ratio( om.world(), deck.successes_remain, deck.cards_remain ) ) {
                    deck.successes_remain--;
                    deck.cards_remain--;
                    deck.to_place++;
                } else {
                    deck.cards_remain--;
                }
                if( deck.cards_remain <= 0 ) {
                    deck.successes_remain = occ_min;
                    deck.cards_remain = occ_max;
                }
            }

            if( deck.to_place > 0 ) {
                iter->instances_placed = constraints.occurrences.max - 1;
            } else {
                iter->instances_placed = constraints.occurrences.max;
            }
        }
        ++iter;
    }
}

void overflow_mandatory_specials_to_neighbor( const overmap &om,
        overmap_special_batch &custom_overmap_specials )
{
    const bool any_below_minimum =
        std::any_of( custom_overmap_specials.begin(), custom_overmap_specials.end(),
                     []( const overmap_special_placement & placement ) {
        return placement.instances_placed <
               placement.special_details->get_constraints().occurrences.min;
    } );

    if( !any_below_minimum ) {
        return;
    }

    int previous_distance = 0;
    std::vector<point_abs_om> nearest_candidates;
    overmapbuffer *const omb = om.world() != nullptr ? om.world()->overmaps() : nullptr;
    if( omb == nullptr ) {
        return;
    }
    for( const point_abs_om &candidate_addr : closest_points_first(
             custom_overmap_specials.get_origin(), 2 ) ) {
        if( !omb->has( candidate_addr ) ) {
            const int current_distance = square_dist( om.pos(), candidate_addr );
            if( nearest_candidates.empty() || current_distance == previous_distance ) {
                nearest_candidates.push_back( candidate_addr );
                previous_distance = current_distance;
            } else {
                break;
            }
        }
    }
    if( !nearest_candidates.empty() ) {
        const point_abs_om new_om_addr = random_entry( om.world(), nearest_candidates );
        omb->create_custom_overmap( new_om_addr, custom_overmap_specials );
    } else {
        std::string msg =
            "The following specials could not be placed, some missions may fail to initialize: ";
        int n = 0;
        for( auto iter = custom_overmap_specials.begin(); iter != custom_overmap_specials.end(); ) {
            if( iter->instances_placed < iter->special_details->get_constraints().occurrences.min ) {
                msg.append( iter->special_details->id.c_str() ).append( ", " );
                n++;
            }
            ++iter;
        }
        if( n > 0 ) {
            msg = msg.substr( 0, msg.length() - 2 );
        } else {
            msg = msg.append( "<unknown>" );
        }
        ccb::sim::messages::push( om.world(), _( msg ) );
    }
}

void reconcile_placed_specials_batch( overmap_special_batch &enabled_specials,
                                      overmap_special_batch &custom_overmap_specials )
{
    std::map<overmap_special_id, int> processed_specials;
    for( overmap_special_placement &elem : custom_overmap_specials ) {
        processed_specials[elem.special_details->id] = elem.instances_placed;
    }

    for( auto it = enabled_specials.begin(); it != enabled_specials.end(); ) {
        auto iter = processed_specials.find( it->special_details->id );
        if( iter != processed_specials.end() ) {
            it->instances_placed += ( iter->second - it->instances_placed );
            if( it->instances_placed >= it->special_details->get_constraints().occurrences.max ) {
                it = enabled_specials.erase( it );
            } else {
                ++it;
            }
        } else {
            it = enabled_specials.erase( it );
        }
    }
}

} // namespace

om_special_sectors get_sectors( const int sector_width,
                                const ccb::sim::WorldRuntime *world )
{
    std::vector<point_om_omt> res;

    res.reserve( static_cast<std::size_t>( OMAPX / sector_width ) * static_cast<std::size_t>
                 ( OMAPY / sector_width ) );
    for( int x = 0; x < OMAPX; x += sector_width ) {
        for( int y = 0; y < OMAPY; y += sector_width ) {
            res.emplace_back( x, y );
        }
    }
    std::shuffle( res.begin(), res.end(), ccb::sim::random::engine( world ) );
    return om_special_sectors{ res, sector_width };
}

bool overmap::place_special_attempt(
    overmap_special_batch &enabled_specials, const point_om_omt &sector,
    const int sector_width, const bool place_optional, const bool must_be_unexplored )
{
    const point_om_omt p2( sector );

    const tripoint_om_omt p( ccb::sim::random::range( world(), p2.x(), p2.x() + sector_width - 1 ),
                             ccb::sim::random::range( world(), p2.y(), p2.y() + sector_width - 1 ), 0 );
    const city &nearest_city = get_nearest_city( p );

    std::shuffle( enabled_specials.begin(), enabled_specials.end(),
                  ccb::sim::random::engine( world() ) );
    std::set<int> priorities;
    for( const overmap_special_placement &os : enabled_specials ) {
        priorities.emplace( os.special_details->get_priority() );
    }
    for( auto pri_iter = priorities.rbegin(); pri_iter != priorities.rend(); ++pri_iter ) {
        for( auto iter = enabled_specials.begin(); iter != enabled_specials.end(); ++iter ) {
            const overmap_special &special = *iter->special_details;
            if( *pri_iter != special.get_priority() ) {
                continue;
            }
            const overmap_special_placement_constraints &constraints = special.get_constraints();
            // Deck-draw losers are kept in the batch for chain-spawned descendants
            // but must not be placed on this overmap.
            if( iter->instances_placed >= constraints.occurrences.max ) {
                continue;
            }
            // If we haven't finished placing minimum instances of all specials,
            // skip specials that are at their minimum count already.
            if( !place_optional && iter->instances_placed >= constraints.occurrences.min ) {
                continue;
            }
            // City check is the fastest => it goes first.
            if( allows_atlas_military_base( world(), special ) ?
                approx_distance_to_city( p, 5 ).has_value() :
                !special.can_belong_to_city( p, nearest_city, *this ) ) {
                continue;
            }
            // See if we can actually place the special there.
            const om_direction::type rotation = random_special_rotation( special, p, must_be_unexplored );
            if( rotation == om_direction::type::invalid ) {
                continue;
            }

            place_special( special, p, rotation, nearest_city, false, must_be_unexplored );

            // Only this call site participates in deck accounting.
            if( ( special.has_flag( "OVERMAP_UNIQUE" ) || special.has_flag( "GLOBALLY_UNIQUE" ) ) &&
                !allows_atlas_military_base( world(), special ) ) {
                if( world() != nullptr && world()->overmaps() != nullptr ) {
                    world()->overmaps()->consume_deck_placement( special.id );
                }
            }

            if( ++iter->instances_placed >= constraints.occurrences.max ) {
                enabled_specials.erase( iter );
            }

            return true;
        }
    }

    return false;
}

void overmap::place_specials_pass(
    overmap_special_batch &enabled_specials, om_special_sectors &sectors,
    const bool place_optional, const bool must_be_unexplored )
{
    // Walk over sectors in random order, to minimize "clumping".
    std::shuffle( sectors.sectors.begin(), sectors.sectors.end(), ccb::sim::random::engine( world() ) );
    for( auto it = sectors.sectors.begin(); it != sectors.sectors.end(); ) {
        const std::size_t attempts = 10;
        bool placed = false;
        for( std::size_t i = 0; i < attempts; ++i ) {
            if( place_special_attempt( enabled_specials, *it, sectors.sector_width, place_optional,
                                       must_be_unexplored ) ) {
                placed = true;
                it = sectors.sectors.erase( it );
                if( enabled_specials.empty() ) {
                    return; // Job done. Bail out.
                }
                break;
            }
        }

        if( !placed ) {
            ++it;
        }
    }
}

// Split map into sections, iterate through sections iterate through specials,
// check if special is valid pick & place special.
// When a sector is populated it's removed from the list,
// and when a special reaches max instances it is also removed.
void overmap::place_specials( overmap_special_batch &enabled_specials )
{
    filter_and_draw_specials_batch( *this, enabled_specials );

    const bool any_candidates = std::any_of( enabled_specials.begin(), enabled_specials.end(),
        []( const overmap_special_placement & p ) {
        return p.instances_placed < p.special_details->get_constraints().occurrences.max;
    } );
    if( !any_candidates ) {
        return;
    }
    om_special_sectors sectors = get_sectors( OMSPEC_FREQ, world() );

    place_specials_pass( enabled_specials, sectors, false, false );
    if( north_america::active( world() ) ) {
        place_specials_pass( enabled_specials, sectors, true, false );
        return;
    }

    overmap_special_batch custom_overmap_specials = enabled_specials;
    overflow_mandatory_specials_to_neighbor( *this, custom_overmap_specials );
    place_specials_pass( enabled_specials, sectors, true, false );
    reconcile_placed_specials_batch( enabled_specials, custom_overmap_specials );
}
