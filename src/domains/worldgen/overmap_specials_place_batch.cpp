#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/regional_climate.h"
#include "sim/world/world_runtime.h"

namespace
{

using ccb::internal::overmap_split::allows_atlas_military_base;

bool is_atlas_tower( const overmap_special &special )
{
    return special.id == overmap_special_id( "Fungal Tower" ) ||
           special.id == overmap_special_id( "Mi-Go Scout Tower" );
}

double special_climate_weight( const ccb::sim::WorldRuntime *world, point_abs_omt center )
{
    const point_abs_ms pos = project_to<coords::ms>( center );
    const bool elevation = north_america::elevation_active( world );
    const auto climate = regional_climate::at( north_america::location( pos ), elevation );
    if( !climate ) {
        return 1.0;
    }
    double offset = 0.0;
    if( elevation && climate->reference_elevation_m ) {
        offset = north_america::temperature_delta_at_height( north_america::surface_elevation( world, pos ),
                 *climate->reference_elevation_m );
    }
    double coldest_night = climate->months.front().low_c;
    double hottest_day = climate->months.front().high_c;
    for( const auto &month : climate->months ) {
        coldest_night = std::min( coldest_night, month.low_c );
        hottest_day = std::max( hottest_day, month.high_c );
    }
    // Long-term normal temperatures, independent of when the player explores the area.
    const double winter = std::clamp( ( coldest_night + offset + 36.0 ) / 24.0, 0.10, 1.0 );
    const double summer = std::clamp( ( hottest_day + offset - 3.0 ) / 16.0, 0.10, 1.0 );
    const double heat = std::clamp( ( 46.0 - hottest_day - offset ) / 11.0, 0.10, 1.0 );
    return std::min( { winter, summer, heat } );
}

double tower_density_weight( point_abs_omt origin )
{
    static constexpr double density_weight[] = { 0.18, 0.27, 0.42, 0.60, 0.80, 1.0, 1.0, 1.0 };
    double density = 0.0;
    for( const int y : {
             OMAPY / 6, OMAPY / 2, 5 * OMAPY / 6
         } ) {
        for( const int x : {
                 OMAPX / 6, OMAPX / 2, 5 * OMAPX / 6
             } ) {
            density += density_weight[north_america::population_band( origin + point( x, y ) )];
        }
    }
    return density / 9;
}

bool limit_atlas_special_slots( const overmap &om, overmap_special_placement &placement,
                                double weight )
{
    const overmap_special &special = *placement.special_details;
    const int maximum = special.get_constraints().occurrences.max;
    if( special.has_flag( "OVERMAP_UNIQUE" ) ) {
        // Decline this overmap before drawing from the deck, so the next sector or
        // overmap cannot make up the shortfall by retrying the rejected placement.
        if( ccb::sim::random::ratio( om.world(), static_cast<int>( std::lround( weight * 1000 ) ),
                                     1000 ) ) {
            return false;
        }
        placement.instances_placed = maximum;
    } else {
        const int remaining = std::max( 0, maximum - placement.instances_placed );
        const int expected = static_cast<int>( std::lround( remaining * weight * 1000 ) );
        const int allowed = expected / 1000 + ccb::sim::random::ratio( om.world(), expected % 1000, 1000 );
        placement.instances_placed = maximum - allowed;
    }
    return true;
}

struct atlas_special_weights {
    std::optional<double> climate;
    std::optional<double> tower_density;

    bool apply( const overmap &om, overmap_special_placement &placement ) {
        const bool tower = is_atlas_tower( *placement.special_details );
        if( !tower && placement.special_details->id != overmap_special_id( "Triffid Grove" ) ) {
            return false;
        }
        const point_abs_omt origin = project_to<coords::omt>( om.pos() );
        if( !climate ) {
            climate = special_climate_weight( om.world(), origin + point( OMAPX / 2, OMAPY / 2 ) );
        }
        if( tower && !tower_density ) {
            tower_density = tower_density_weight( origin );
        }
        const double weight = *climate * ( tower ? *tower_density : 1.0 );
        return weight < 1.0 && limit_atlas_special_slots( om, placement, weight );
    }
};

void scan_overmap_water_presence( const overmap &om, bool &has_lake, bool &has_ocean )
{
    auto scan_z = [&]( int z ) {
        for( int x = 0; x < OMAPX && ( !has_lake || !has_ocean ); ++x ) {
            for( int y = 0; y < OMAPY && ( !has_lake || !has_ocean ); ++y ) {
                const oter_id &tid = om.ter_unsafe( { x, y, z } );
                has_lake = has_lake || tid->is_lake();
                has_ocean = has_ocean || tid->is_ocean();
            }
        }
    };
    scan_z( 0 );
    for( int z = -1; z >= -OVERMAP_DEPTH && ( !has_lake || !has_ocean ); --z ) {
        scan_z( z );
    }
    for( int z = 1; z <= OVERMAP_HEIGHT && ( !has_lake || !has_ocean ); ++z ) {
        scan_z( z );
    }
}

void filter_and_draw_specials_batch( const overmap &om, overmap_special_batch &enabled_specials )
{
    bool overmap_has_lake = false;
    bool overmap_has_ocean = false;
    scan_overmap_water_presence( om, overmap_has_lake, overmap_has_ocean );

    const bool atlas = north_america::active( om.world() );
    atlas_special_weights special_weights;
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

        if( atlas && special_weights.apply( om, *iter ) ) {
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
            overmap_speculative_ctx *const spec_ctx = om.speculative_ctx();
            overmapbuffer *const omb =
                ( spec_ctx == nullptr && om.world() != nullptr ) ? om.world()->overmaps() : nullptr;
            if( spec_ctx == nullptr && omb == nullptr ) {
                ++iter;
                continue;
            }
            if( globally_unique &&
                ( spec_ctx != nullptr ? spec_ctx->contains_unique_special( id ) :
                  omb->contains_unique_special( id ) ) ) {
                iter = enabled_specials.erase( iter );
                continue;
            }

            unique_special_deck_state &deck =
                spec_ctx != nullptr ?
                spec_ctx->get_deck_state( id, occ_min, occ_max ) :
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
    if( om.speculative_ctx() != nullptr ) {
        om.speculative_ctx()->aborted = true;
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
    struct candidate_order {
        int priority;
        std::vector<overmap_special_placement>::iterator iter;
    };
    std::vector<candidate_order> candidates;
    for( auto it = enabled_specials.begin(); it != enabled_specials.end(); ++it ) {
        const overmap_special_placement &os = *it;
        const overmap_special &special = *os.special_details;
        const overmap_special_placement_constraints &constraints = special.get_constraints();
        // Deck-draw losers are kept in the batch for chain-spawned descendants
        // but must not be placed on this overmap.
        if( os.instances_placed >= constraints.occurrences.max ) {
            continue;
        }
        // If we haven't finished placing minimum instances of all specials,
        // skip specials that are at their minimum count already.
        if( !place_optional && os.instances_placed >= constraints.occurrences.min ) {
            continue;
        }
        // City check is the fastest => it goes first.
        if( allows_atlas_military_base( world(), special ) ) {
            const std::optional<int> city_dist = approx_distance_to_city( p, 20 );
            if( ( city_dist && *city_dist <= 5 ) ||
                ( city_dist && nearest_city &&
                  !special.get_constraints().city_size.contains( nearest_city.size ) ) ) {
                continue;
            }
        } else if( !special.can_belong_to_city( p, nearest_city, *this ) ) {
            continue;
        }
        candidates.push_back( candidate_order{ special.get_priority(), it } );
    }
    std::stable_sort( candidates.begin(), candidates.end(),
    []( const candidate_order & lhs, const candidate_order & rhs ) {
        return lhs.priority > rhs.priority;
    } );
    for( const candidate_order &entry : candidates ) {
        std::vector<overmap_special_placement>::iterator iter = entry.iter;
        const overmap_special &special = *iter->special_details;
        const overmap_special_placement_constraints &constraints = special.get_constraints();
        // See if we can actually place the special there.
        const om_direction::type rotation = random_special_rotation( special, p, must_be_unexplored );
        if( rotation == om_direction::type::invalid ) {
            continue;
        }

        place_special( special, p, rotation, nearest_city, must_be_unexplored, false );

        // Only this call site participates in deck accounting.
        if( ( special.has_flag( "OVERMAP_UNIQUE" ) || special.has_flag( "GLOBALLY_UNIQUE" ) ) &&
            !allows_atlas_military_base( world(), special ) ) {
            if( spec_ctx_ != nullptr ) {
                spec_ctx_->consume_deck_placement( special.id );
            } else if( world() != nullptr && world()->overmaps() != nullptr ) {
                world()->overmaps()->consume_deck_placement( special.id );
            }
        }

        if( ++iter->instances_placed >= constraints.occurrences.max ) {
            enabled_specials.erase( iter );
        }

        return true;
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
