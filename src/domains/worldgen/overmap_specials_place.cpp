#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/north_america_soil.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"

static const oter_type_str_id oter_type_road( "road" );
void city_buildings::load( const JsonObject &jo, const std::string &src )
{
    // Just an alias
    overmap_specials::load( jo, src );
}

void overmap::place_special_forced( const overmap_special_id &special_id,
                                    const tripoint_om_omt &p,
                                    om_direction::type dir )
{
    // Dummy city for place_special's road-connection fallback.
    // "" avoids city() default ctor that eats RNG via SNIPPET.
    static const city invalid_city( "" );
    place_special( *special_id, p, dir, invalid_city, false, true );
}

om_direction::type overmap::random_special_rotation( const overmap_special &special,
        const tripoint_om_omt &p, const bool must_be_unexplored ) const
{
    std::vector<om_direction::type> rotations( om_direction::size );
    const auto first = rotations.begin();
    auto last = first;

    int top_score = 0; // Maximal number of existing connections (roads).
    // Try to find the most suitable rotation: satisfy as many connections
    // as possible with the existing terrain.
    for( om_direction::type r : om_direction::all ) {
        int score = special.score_rotation_at( *this, p, r );

        if( score >= top_score ) {
            if( score > top_score ) {
                top_score = score;
                last = first; // New top score. Forget previous rotations.
            }
            *last = r;
            ++last;
        }

        if( !special.is_rotatable() ) {
            break;
        }
    }
    // Pick first valid rotation at random.
    std::shuffle( first, last, ccb::sim::random::engine( world() ) );
    const bool check_road_overlap = north_america::active( world() ) &&
                                    ( settings->place_roads || settings->overmap_highway.has_value() ||
                                      ( settings->city_spec && settings->get_settings_city().city_size > 0 ) );
    const bool mapped_roads = settings->place_roads || settings->overmap_highway.has_value();
    const bool city_streets = settings->city_spec && settings->get_settings_city().city_size > 0;
    const point_abs_omt base = coords::project_to<coords::omt>( pos() );
    const std::vector<overmap_special_locations> fixed = special.required_locations();
    const oter_id sample_road = oter_type_road->get_linear( 5 );
    const auto rotation = std::find_if( first, last, [&]( om_direction::type elem ) {
        if( check_road_overlap && std::any_of( fixed.begin(), fixed.end(),
        [&]( const overmap_special_locations & loc ) {
        if( loc.p.z() != 0 || loc.can_be_placed_on( sample_road ) ) {
                return false;
            }
            const tripoint_om_omt tile = p + om_direction::rotate( loc.p, elem );
            return north_america::building_blocked_road_at( world(), base + tile.xy().raw(),
                    mapped_roads, city_streets );
        } ) ) {
            return false;
        }
        return can_place_special( special, p, elem, must_be_unexplored );
    } );

    return rotation != last ? *rotation : om_direction::type::invalid;
}

void overmap::log_unique_special( const overmap_special_id &id )
{
    if( contains_unique_special( id ) ) {
        debugmsg( "Overmap unique overmap special placed more than once: %s", id.str() );
    }
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->log_unique_special( id );
    }
}

bool overmap::contains_unique_special( const overmap_special_id &id ) const
{
    return std::find_if( overmap_special_placements.begin(),
    overmap_special_placements.end(), [&id]( const auto & it ) {
        return it.second == id;
    } ) != overmap_special_placements.end();
}

static bool allows_atlas_military_base( const ccb::sim::WorldRuntime *world,
                                        const overmap_special &special )
{
    static const overmap_special_id military_base( "mil_base" );
    return north_america::active( world ) && special.id == military_base;
}

namespace
{
struct atlas_special_site_rules {
    bool allowed = true;
    bool dry_footprint = false;
    bool exclude_urban = false;
    int urban_clearance = 4;
};

template<typename WorldPtr>
atlas_special_site_rules compute_atlas_special_site_rules(
    const WorldPtr world_ptr, const overmap_special &special,
    const std::vector<overmap_special_locations> &fixed_terrains,
    const point_abs_omt &base, const tripoint_om_omt &p )
{
    atlas_special_site_rules rules;
    if( north_america::active( world_ptr ) && p.z() == 0 && special.has_flag( "FARM" ) ) {
        const point_abs_ms center = project_to<coords::ms>( base + p.xy().raw() ) +
                                    point( SEEX, SEEY );
        if( north_america::cropland_coverage_at( center ) == 0 ) {
            rules.allowed = false;
            return rules;
        }
    }
    // Explicit waterfront locations opt into shoreline overlap (docks, marinas, etc.).
    rules.dry_footprint = north_america::active( world_ptr ) &&
                          std::none_of( fixed_terrains.begin(), fixed_terrains.end(),
    []( const overmap_special_locations & elem ) {
        return elem.p.z() == 0 && ( elem.can_be_placed_on( oter_id( "river_center" ) ) ||
                                    elem.can_be_placed_on( oter_id( "lake_shore" ) ) ||
                                    elem.can_be_placed_on( oter_id( "lake_surface" ) ) ||
                                    elem.can_be_placed_on( oter_id( "ocean_shore" ) ) ||
                                    elem.can_be_placed_on( oter_id( "ocean_surface" ) ) );
    } );
    // Keep wilderness/exurban specials (and their outer spawns) clear of North American cities,
    // since place_specials() runs before build_atlas_neighborhoods() fills urban blocks.
    const overmap_special_placement_constraints &constraints = special.get_constraints();
    rules.exclude_urban = rules.dry_footprint &&
                          ( special.has_flag( "WILDERNESS" ) ||
                            ( constraints.city_distance.min >= 5 &&
                              constraints.city_distance.max > std::max( OMAPX, OMAPY ) ) );
    rules.urban_clearance = special.has_flag( "WILDERNESS" ) ?
                            std::clamp( constraints.city_distance.min, 2, 6 ) : 4;
    return rules;
}
} // namespace

bool overmap::can_place_special( const overmap_special &special, const tripoint_om_omt &p,
                                 om_direction::type dir, const bool must_be_unexplored, int margin ) const
{
    cata_assert( dir != om_direction::type::invalid );

    if( !special.id ) {
        return false;
    }
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    if( ( special.has_flag( "GLOBALLY_UNIQUE" ) && !allows_atlas_military_base( world(), special ) &&
          omb != nullptr && omb->contains_unique_special( special.id ) ) ||
        ( special.has_flag( "OVERMAP_UNIQUE" ) && contains_unique_special( special.id ) ) ) {
        return false;
    }

    const point_abs_omt base = coords::project_to<coords::omt>( this->pos() );
    const std::vector<overmap_special_locations> fixed_terrains = special.required_locations();
    const atlas_special_site_rules site_rules = compute_atlas_special_site_rules(
                world(), special, fixed_terrains, base, p );
    if( !site_rules.allowed ) {
        return false;
    }

    const bool terrain_ok = std::all_of( fixed_terrains.begin(), fixed_terrains.end(),
    [&]( const overmap_special_locations & elem ) {
        const tripoint_om_omt rp = p + om_direction::rotate( elem.p, dir );

        if( !inbounds( rp, margin ) ) {
            return false;
        }

        if( must_be_unexplored ) {
            // If this must be unexplored, check if we've already got a submap generated.
            const bool existing_submap = is_omt_generated( rp );

            // If there is an existing submap, this area has already been explored and this
            // isn't a valid placement.
            if( existing_submap ) {
                return false;
            }
        }

        const oter_id &tid = ter( rp );

        if( is_atlas_road_reserved( rp ) && !elem.can_be_placed_on( oter_id( "road_nesw" ) ) ) {
            return false;
        }

        if( site_rules.exclude_urban && rp.z() == 0 &&
            north_america::in_urban_footprint( base + rp.xy().raw(), site_rules.urban_clearance ) ) {
            return false;
        }

        if( site_rules.dry_footprint && rp.z() == 0 &&
            !north_america::dry_building_site( world(), base + rp.xy().raw() ) ) {
            return false;
        }

        // Only fall back to default off-surface terrain when a fixed special tile inherited
        // surface defaults rather than declaring an explicit z-level constraint (e.g. ocean_bed).
        return elem.can_be_placed_on( tid ) ||
               ( elem.allow_default_terrain && rp.z() != 0 &&
                 tid == get_default_terrain( rp.z() ) );
    } );
    if( !terrain_ok ) {
        return false;
    }

    const tripoint_abs_omt absolute_position =
        tripoint_abs_omt{ base, p.z() } + point_rel_omt{ p.x(), p.y() };
    const city &nearest_city = get_nearest_city( p );
    const std::optional<bool> lua_condition =
        ccb::sim::scripting::domain_script_port( world() )
        .invoke_overmap_special_condition_handler(
            special.id.str(), ccb::sim::scripting::to_domain_point3( absolute_position ),
            static_cast<int>( dir ),
            nearest_city.name, nearest_city.size, nearest_city.population );
    if( lua_condition && !*lua_condition ) {
        return false;
    }

    // Don't spawn monster areas over locations designated as safe.
    // We're using the maximum radius rather than the generated one, as the latter hasn't been
    // produced yet, and it also provides some extra breathing room margin in most cases.
    const overmap_special_spawns &spawns = special.get_monster_spawns();
    if( spawns.group ) {
        for( int x = p.x() - spawns.radius.max; x <= p.x() + spawns.radius.max; x++ ) {
            for( int y = p.y() - spawns.radius.max; y <= p.y() + spawns.radius.max; y++ ) {
                if( x >= 0 && x < OMAPX && y >= 0 && y < OMAPY ) {
                    if( !overmap_special_placements.empty() ) {
                        const auto it = overmap_special_placements.find( tripoint_om_omt{ x, y, p.z() } );
                        if( it != overmap_special_placements.end() &&
                            it->second.obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                            return false;
                        }
                    }
                    continue;
                }
                const tripoint_abs_omt target = tripoint_abs_omt{ base, p.z() } + point_rel_omt{ x, y };
                if( omb != nullptr &&
                    omb->get_existing( coords::project_to<coords::om>( target.xy() ) ) ) {
                    const std::optional<overmap_special_id> spec = omb->overmap_special_at( target );
                    if( spec.has_value() &&
                        spec.value().obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                        return false;
                    }
                }
            }
        }
    }

    return true;
}

// checks around the selected point to see if the special can be placed there
std::vector<tripoint_om_omt> overmap::place_special(
    const overmap_special &special, const tripoint_om_omt &p, om_direction::type dir,
    const city &cit, const bool must_be_unexplored, const bool force, int margin )
{
    cata_assert( dir != om_direction::type::invalid );
    if( !force ) {
        cata_assert( can_place_special( special, p, dir, must_be_unexplored, margin ) );
    }

    if( special.has_flag( "GLOBALLY_UNIQUE" ) && !allows_atlas_military_base( world(), special ) ) {
        if( world() != nullptr && world()->overmaps() != nullptr ) {
            world()->overmaps()->add_unique_special( special.id );
        }
        // Debug output if you want to know where all globally unique locations are
        //       point_abs_omt location = coords::project_to<coords::omt>(this->pos()) + p.xy().raw();
        //        DebugLog(DL_ALL, DC_ALL) << "Globally Unique " << special.id.c_str() << " added at " << location.to_string_writable();
    } else if( special.has_flag( "OVERMAP_UNIQUE" ) ) {
        log_unique_special( special.id );
    }
    // CITY_UNIQUE is handled in place_building()

    const bool is_safe_zone = special.has_flag( "SAFE_AT_WORLDGEN" );

    std::optional<mapgen_arguments> *mapgen_args_p = &*mapgen_arg_storage.emplace();
    special_placement_result result = special.place( *this, p, dir, cit, must_be_unexplored );
    for( const std::pair<om_pos_dir, std::string> &join : result.joins_used ) {
        joins_used[join.first] = join.second;
    }
    for( const tripoint_om_omt &location : result.omts_used ) {
        overmap_special_placements[location] = special.id;
        mapgen_args_index[location] = mapgen_args_p;
        if( is_safe_zone ) {
            safe_at_worldgen.emplace( location );
        }
    }

    // Collect unique pp_generators referenced by any OMT of this special.
    std::set<pp_generator_id> special_pp_gens;
    for( const tripoint_om_omt &location : result.omts_used ) {
        for( const pp_generator_id &gen_id : ter( location )->get_post_process_generators() ) {
            special_pp_gens.insert( gen_id );
        }
    }
    if( !special_pp_gens.empty() ) {
        std::vector<pp_resolved_generator> decisions;
        for( const pp_generator_id &gen_id : special_pp_gens ) {
            const pp_generator &gen = gen_id.obj();
            pp_resolved_generator resolved;
            resolved.generator = gen_id;
            std::map<sub_generator_type, uint8_t> type_counts;
            for( const pp_sub_generator &sg : gen.sub_generators() ) {
                const uint8_t ord = type_counts[sg.type];
                if( sg.scope == pp_sub_generator_scope::overmap_special ) {
                    pp_sub_decision dec;
                    dec.type = sg.type;
                    dec.ordinal = ord;
                    dec.st = pp_sub_decision::status::not_evaluated;
                    dec.seed = ccb::sim::random::bits( world() );
                    resolved.sub_decisions.push_back( dec );
                }
                type_counts[sg.type]++;
            }
            if( !resolved.sub_decisions.empty() ) {
                decisions.push_back( std::move( resolved ) );
            }
        }
        if( !decisions.empty() ) {
            std::vector<pp_resolved_generator> *decisions_p =
                &*pp_decision_storage.emplace( std::move( decisions ) );
            for( const tripoint_om_omt &location : result.omts_used ) {
                pp_decisions_index[location] = decisions_p;
            }
        }
    }

    // Place spawns.
    const overmap_special_spawns &spawns = special.get_monster_spawns();
    if( spawns.group ) {
        const int pop = ccb::sim::random::range( world(),  spawns.population.min, spawns.population.max );
        const int rad = ccb::sim::random::range( world(),  spawns.radius.min, spawns.radius.max );
        spawn_mon_group(
            mongroup( spawns.group, project_to<coords::sm>( project_combine( pos(), p ) ), pop ),
            rad );
    }
    // If it's a safe zone, remove existing spawns
    if( is_safe_zone ) {
        for( auto it = zg.begin(); it != zg.end(); ) {
            tripoint_om_omt pos = project_to<coords::omt>( it->second.rel_pos() );
            if( safe_at_worldgen.find( pos ) != safe_at_worldgen.end() ) {
                zg.erase( it++ );
            } else {
                ++it;
            }
        }
    }

    return result.omts_used;
}

om_special_sectors get_sectors( const int sector_width,
                                const ccb::sim::WorldRuntime *world )
{
    std::vector<point_om_omt> res;

    res.reserve( static_cast<size_t>( OMAPX / sector_width ) * static_cast<size_t>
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

    const tripoint_om_omt p( ccb::sim::random::range( world(),  p2.x(), p2.x() + sector_width - 1 ),
                             ccb::sim::random::range( world(),  p2.y(), p2.y() + sector_width - 1 ), 0 );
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
        const size_t attempts = 10;
        bool placed = false;
        for( size_t i = 0; i < attempts; ++i ) {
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

namespace
{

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
                    ccb::sim::random::ratio( om.world(),  deck.successes_remain, deck.cards_remain ) ) {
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
        const point_abs_om new_om_addr = random_entry( om.world(),  nearest_candidates );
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
        ccb::sim::messages::push( om.world(),  _( msg ) );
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
