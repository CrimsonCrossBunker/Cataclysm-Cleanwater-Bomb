#include "domains/worldgen/overmap_internal.h"

#include "domains/game/world_ops.h"
#include "domains/systems/options.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
static const mongroup_id GROUP_NEMESIS( "GROUP_NEMESIS" );
static const mongroup_id GROUP_OCEAN_DEEP( "GROUP_OCEAN_DEEP" );
static const mongroup_id GROUP_OCEAN_SHORE( "GROUP_OCEAN_SHORE" );
static const mongroup_id GROUP_RIVER( "GROUP_RIVER" );
static const mongroup_id GROUP_SWAMP( "GROUP_SWAMP" );
static const mongroup_id GROUP_ZOMBIE_HORDE( "GROUP_ZOMBIE_HORDE" );

static const oter_str_id oter_forest_water( "forest_water" );

static const oter_type_str_id oter_type_road( "road" );

bool overmap::mongroup_check( const mongroup &candidate ) const
{
    tripoint_om_sm relp = candidate.rel_pos();
    const auto matching_range = zg.equal_range( relp );
    return std::find_if( matching_range.first, matching_range.second,
    [candidate]( const std::pair<tripoint_om_sm, mongroup> &match ) {
        // This is extra strict since we're using it to test serialization.
        return candidate.type == match.second.type && candidate.abs_pos == match.second.abs_pos &&
               candidate.population == match.second.population &&
               candidate.target == match.second.target &&
               candidate.interest == match.second.interest &&
               candidate.dying == match.second.dying &&
               candidate.horde == match.second.horde;
    } ) != matching_range.second;
}

void overmap::process_mongroups()
{
    bool changed = false;
    for( auto it = zg.begin(); it != zg.end(); ) {
        mongroup &mg = it->second;
        if( mg.dying ) {
            const unsigned int prev_pop = mg.population;
            mg.population = ( mg.population * 4 ) / 5;
            if( mg.population != prev_pop ) {
                changed = true;
            }
        }
        if( mg.empty() ) {
            zg.erase( it++ );
            changed = true;
        } else {
            ++it;
        }
    }
    if( changed ) {
        mark_mongroups_dirty();
    }
}

void overmap::clear_mon_groups()
{
    if( !zg.empty() ) {
        zg.clear();
        mark_mongroups_dirty();
    }
}

namespace
{

std::vector<tripoint_om_sm> collect_city_horde_submaps(
    overmap &om,
    const city &elem,
    const tripoint_abs_omt &city_center,
    const float city_effective_radius,
    const int city_distance_increment )
{
    std::vector<tripoint_om_sm> submap_list;
    // gather all of the points in range to test for viable placement of hordes.
    for( const tripoint_om_omt &temp_omt : points_in_radius( tripoint_om_omt( elem.pos, 0 ),
            static_cast<int>( city_effective_radius ), 0 ) ) {
        // running too close to the edge of the overmap can get us cascading mapgen
        if( !overmap::inbounds( temp_omt, 2 ) ) {
            continue;
        }
        // right now we're only placing city horde spawns on roads, for simplicity.
        // this can be replaced with an OMT flag for later for better flexibility.
        if( !om.ter_unsafe( temp_omt )->type_is( oter_type_road ) ) {
            continue;
        }
        const tripoint_abs_omt target_omt = project_combine( elem.pos_om, temp_omt );
        const tripoint_om_sm this_sm = project_to<coords::sm>( temp_omt );
        // for some reason old style spawns are submap-aligned.
        // get all four quadrants for better distribution.
        std::array<tripoint_om_sm, 4> local_sm_list = {
            this_sm, this_sm + point::east, this_sm + point::south,
            this_sm + point::south_east
        };
        // shuffle, then prune submaps based on distance from city center
        // this should let us concentrate hordes closer to the center.
        // the shuffling is so they aren't all aligned consistently.
        const int new_size = 4 - ( trig_dist( target_omt, city_center ) / city_distance_increment );
        if( new_size > 0 ) {
            std::shuffle( local_sm_list.begin(), local_sm_list.end(), ccb::sim::random::engine( om.world() ) );
            submap_list.insert( submap_list.end(), local_sm_list.begin(),
                                local_sm_list.begin() + new_size );
        }
    }
    return submap_list;
}

void place_city_horde_mongroups( overmap &om )
{
    const options_manager *const opts = om.world() != nullptr ? om.world()->options() : nullptr;
    int city_spawn_threshold = options_manager::get_option<int>( opts, "SPAWN_CITY_HORDE_THRESHOLD" );
    if( city_spawn_threshold <= -1 ) {
        return;
    }
    int city_spawn_chance = options_manager::get_option<int>( opts,
                            "SPAWN_CITY_HORDE_SMALL_CITY_CHANCE" );
    float city_spawn_scalar = options_manager::get_option<float>( opts, "SPAWN_CITY_HORDE_SCALAR" );
    float city_spawn_spread = options_manager::get_option<float>( opts, "SPAWN_CITY_HORDE_SPREAD" );
    float spawn_density = options_manager::get_option<float>( opts, "SPAWN_DENSITY" );

    for( city &elem : om.cities ) {
        if( elem.size <= city_spawn_threshold &&
            !ccb::sim::random::chance( om.world(), city_spawn_chance ) ) {
            continue;
        }
        // with the default numbers (80 scalar, 1 density), a size 16 city
        // will produce 1280 zombies.
        int desired_zombies = elem.size * city_spawn_scalar * spawn_density;
        float city_effective_radius = elem.size * city_spawn_spread;
        int city_distance_increment = std::ceil( city_effective_radius / 4 );
        tripoint_abs_omt city_center = project_combine( elem.pos_om, tripoint_om_omt( elem.pos, 0 ) );

        std::vector<tripoint_om_sm> submap_list = collect_city_horde_submaps(
                    om, elem, city_center, city_effective_radius, city_distance_increment );

        if( submap_list.empty() ) {
            // somehow the city has no roads. this shouldn't happen.
            add_msg_debug( debugmode::DF_OVERMAP,
                           "tried to add zombie hordes to city %s centered at omt %s, but there were no roads!",
                           elem.name, city_center.to_string_writable() );
            continue;
        }

        add_msg_debug( debugmode::DF_OVERMAP, "adding %i zombies in hordes to city %s centered at omt %s.",
                       desired_zombies, elem.name, city_center.to_string_writable() );

        // if there aren't enough roads, we'll just reuse them, re-shuffled.
        while( desired_zombies > 0 ) {
            std::shuffle( submap_list.begin(), submap_list.end(), ccb::sim::random::engine( om.world() ) );
            for( tripoint_om_sm const &s : submap_list ) {
                if( desired_zombies <= 0 ) {
                    break;
                }
                om.spawn_mongroup( s, GROUP_ZOMBIE_HORDE, desired_zombies > 10 ? 10 : desired_zombies );
                desired_zombies -= 10;
            }
        }
    }
}

template<typename SpawnFn>
void place_swamp_and_river_mongroups( const overmap &om, const region_settings &settings,
                                      const SpawnFn &spawn_group )
{
    if( options_manager::get_option<bool>( om.world() != nullptr ? om.world()->options() : nullptr,
                                           "DISABLE_ANIMAL_CLASH" ) ) {
        // Figure out where swamps are, and place swamp monsters
        for( int x = 3; x < OMAPX - 3; x += 7 ) {
            for( int y = 3; y < OMAPY - 3; y += 7 ) {
                int swamp_count = 0;
                for( int sx = x - 3; sx <= x + 3; sx++ ) {
                    for( int sy = y - 3; sy <= y + 3; sy++ ) {
                        if( om.ter( { sx, sy, 0 } ) == oter_forest_water ) {
                            swamp_count += 2;
                        }
                    }
                }
                if( swamp_count >= 25 ) {
                    tripoint_om_omt p( x, y, 0 );
                    float norm_factor = std::abs( GROUP_SWAMP->freq_total / 1000.0f );
                    unsigned int pop =
                        std::round( norm_factor * ccb::sim::random::range( om.world(),  swamp_count * 8,
                                    swamp_count * 25 ) );
                    spawn_group(
                        mongroup(
                            GROUP_SWAMP, project_combine( om.pos(), project_to<coords::sm>( p ) ),
                            pop ), 3 );
                }
            }
        }
    }

    if( settings.overmap_river || settings.overmap_lake ) {
        // Figure out where rivers and lakes are, and place appropriate critters
        for( int x = 3; x < OMAPX - 3; x += 7 ) {
            for( int y = 3; y < OMAPY - 3; y += 7 ) {
                int river_count = 0;
                for( int sx = x - 3; sx <= x + 3; sx++ ) {
                    for( int sy = y - 3; sy <= y + 3; sy++ ) {
                        if( is_lake_or_river( om.ter( { sx, sy, 0 } ) ) ) {
                            river_count++;
                        }
                    }
                }
                if( river_count >= 25 && is_lake_or_river( om.ter( { x, y, 0 } ) ) ) {
                    tripoint_om_omt p( x, y, 0 );
                    float norm_factor = std::abs( GROUP_RIVER->freq_total / 1000.0f );
                    unsigned int pop =
                        std::round( norm_factor * ccb::sim::random::range( om.world(),  river_count * 8,
                                    river_count * 25 ) );
                    spawn_group(
                        mongroup( GROUP_RIVER, project_combine( om.pos(), project_to<coords::sm>( p ) ),
                                  pop ), 3 );
                }
            }
        }
    }
}

} // namespace

void overmap::place_mongroups()
{
    // Cities can be full of zombies
    place_city_horde_mongroups( *this );

    place_swamp_and_river_mongroups( *this, *settings, [this]( const mongroup & group, int radius ) {
        spawn_mon_group( group, radius );
    } );

    if( settings->overmap_ocean ) {
        // Now place ocean mongroup. Weights may need to be altered.
        const region_settings_ocean &settings_ocean = settings->get_settings_ocean();
        const om_noise::om_noise_layer_ocean f( global_base_point(),
                                                world() != nullptr ? ccb::domains::game::get_seed( *world() ) : 0U );
        const point_abs_om this_om = pos();
        const bool oceans_disabled = !settings_ocean.ocean_start_north.has_value() &&
                                     !settings_ocean.ocean_start_east.has_value() &&
                                     !settings_ocean.ocean_start_west.has_value() && !settings_ocean.ocean_start_south.has_value();

        // noise threshold adjuster for deep ocean. Increase to make deep ocean move further from the shore.
        constexpr float DEEP_OCEAN_THRESHOLD_ADJUST = 1.25;

        // code taken from place_oceans, but noise threshold increased to determine "deep ocean".
        const auto is_deep_ocean = [&]( const point_om_omt & p ) {
            // credit to ehughsbaird for thinking up this inbounds solution to infinite flood fill lag.
            if( oceans_disabled ) {
                // you know you could just turn oceans off in global_settings.json right?
                return false;
            }
            bool inbounds = p.x() > -5 && p.y() > -5 && p.x() < OMAPX + 5 && p.y() < OMAPY + 5;
            if( !inbounds ) {
                return false;
            }
            float ocean_adjust = calculate_ocean_gradient( p, this_om );
            if( ocean_adjust == 0.0f ) {
                // It's too soon!  Too soon for an ocean!!  ABORT!!!
                return false;
            }
            return f.noise_at( p ) + ocean_adjust > settings_ocean.noise_threshold_ocean *
                   DEEP_OCEAN_THRESHOLD_ADJUST;
        };

        for( int x = 3; x < OMAPX - 3; x += 7 ) {
            for( int y = 3; y < OMAPY - 3; y += 7 ) {
                int ocean_count = 0;
                for( int sx = x - 3; sx <= x + 3; sx++ ) {
                    for( int sy = y - 3; sy <= y + 3; sy++ ) {
                        if( is_ocean( ter( { sx, sy, 0 } ) ) ) {
                            ocean_count++;
                        }
                    }
                }
                bool am_deep = is_deep_ocean( { x, y } );
                if( ocean_count >= 25 ) {
                    tripoint_om_omt p( x, y, 0 );
                    if( am_deep ) {
                        float norm_factor = std::abs( GROUP_OCEAN_DEEP->freq_total / 1000.0f );
                        unsigned int pop =
                            std::round( norm_factor * ccb::sim::random::range( world(),  ocean_count * 8, ocean_count * 25 ) );
                        spawn_mon_group(
                            mongroup( GROUP_OCEAN_DEEP, project_combine( pos(), project_to<coords::sm>( p ) ),
                                      pop ), 3 );
                    } else {
                        float norm_factor = std::abs( GROUP_OCEAN_SHORE->freq_total / 1000.0f );
                        unsigned int pop =
                            std::round( norm_factor * ccb::sim::random::range( world(),  ocean_count * 8, ocean_count * 25 ) );
                        spawn_mon_group(
                            mongroup( GROUP_OCEAN_SHORE, project_combine( pos(), project_to<coords::sm>( p ) ),
                                      pop ), 3 );
                    }
                }
            }
        }
    }
}

void overmap::place_nemesis( const tripoint_abs_omt &p, const int mission_id )
{
    tripoint_abs_sm pos_sm = project_to<coords::sm>( p );

    mongroup nemesis = mongroup( GROUP_NEMESIS, pos_sm, 1 );
    nemesis.horde = true;
    nemesis.behaviour = mongroup::horde_behaviour::nemesis;
    nemesis.nemesis_mission_id = mission_id;
    add_mon_group( nemesis );
}

void overmap::spawn_mon_group( const mongroup &group, int radius )
{
    tripoint_om_omt pos = project_to<coords::omt>( group.rel_pos() );
    if( safe_at_worldgen.find( pos ) != safe_at_worldgen.end() ) {
        return;
    }
    add_mon_group( group, radius );
}

void overmap::debug_force_add_group( const mongroup &group )
{
    add_mon_group( group, 1 );
}

std::vector<std::reference_wrapper<mongroup>> overmap::debug_unsafe_get_groups_at(
            tripoint_abs_omt &loc )
{
    point_abs_om overmap;
    tripoint_om_omt omt_within_overmap;
    std::tie( overmap, omt_within_overmap ) = project_remain<coords::om>( loc );
    tripoint_om_sm om_sm_pos = project_to<coords::sm>( omt_within_overmap );

    std::vector<std::reference_wrapper <mongroup>> groups_at;
    for( std::pair<const tripoint_om_sm, mongroup> &pair : zg ) {
        if( pair.first == om_sm_pos ) {
            groups_at.emplace_back( pair.second );
        }
    }
    if( !groups_at.empty() ) {
        mark_mongroups_dirty();
    }
    return groups_at;
}

void overmap::add_mon_group( const mongroup &group )
{
    zg.emplace( group.rel_pos(), group );
    mark_mongroups_dirty();
}

void overmap::add_mon_group( const mongroup &group, int radius )
{
    // We only spread the groups out when radius is greater than 1
    if( radius <= 1 ) {
        add_mon_group( group );
        return;
    }
    const int rad = std::max<int>( 0, radius );
    const double total_area = rad * rad * M_PI + 1;
    const double pop = std::max<int>( 0, group.population );
    for( int x = -rad; x <= rad; x++ ) {
        for( int y = -rad; y <= rad; y++ ) {
            const int dist = trig_dist( point( x, y ), point::zero );
            if( dist > rad ) {
                continue;
            }
            // Population on a single submap, *not* a integer
            double pop_here;
            if( rad == 0 ) {
                pop_here = pop;
            } else {
                // This computation is delicate, be careful and see
                // https://github.com/CleverRaven/Cataclysm-DDA/issues/26941
                pop_here = ( static_cast<double>( rad - dist ) / rad ) * pop / total_area;
            }
            if( pop_here > pop || pop_here < 0 ) {
                DebugLog( D_ERROR, D_GAME ) << group.type.str() << ": invalid population here: " << pop_here;
            }
            int p = std::max( 0, static_cast<int>( std::floor( pop_here ) ) );
            if( pop_here - p != 0 ) {
                // in case the population is something like 0.2, randomly add a
                // single population unit, this *should* on average give the correct
                // total population.
                const int mod = static_cast<int>( 10000.0 * ( pop_here - p ) );
                if( ccb::sim::random::ratio( world(),  mod, 10000 ) ) {
                    p++;
                }
            }
            if( p == 0 ) {
                continue;
            }
            // Exact copy to keep all important values, only change what's needed
            // for a single-submap group.
            mongroup tmp( group );
            tmp.abs_pos += point( x, y );
            tmp.population = p;
            // This *can* create groups outside of the area of this overmap.
            // As this function is called during generating the overmap, the
            // neighboring overmaps might not have been generated and one can't access
            // them through the overmapbuffer as this would trigger generating them.
            // This would in turn to lead to a call to this function again.
            // To avoid this, the overmapbuffer checks the monster groups when loading
            // an overmap and moves groups with out-of-bounds position to another overmap.
            add_mon_group( tmp );
        }
    }
}
