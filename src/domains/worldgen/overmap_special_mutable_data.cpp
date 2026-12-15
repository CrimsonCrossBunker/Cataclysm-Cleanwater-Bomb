#include "domains/worldgen/omdata.h" // IWYU pragma: associated

#include "domains/map/cube_direction.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>
#include <unordered_set>
#include <vector>

#include "domains/systems/all_enum_values.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/distribution.h"
#include "domains/systems/enum_conversions.h"
#include "domains/npc/faction.h"
#include "domains/systems/generic_factory.h"
#include "domains/map/map.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"

// When building a mutable overmap special we maintain a collection of
// unresolved joins.  We need to be able to index that collection in
// various ways, so it gets its own struct to maintain the relevant invariants.

namespace
{
template<typename DescList>
void report_unresolved_postponed_joins(
    joins_tracker &unresolved, const overmap_special_id &parent_id, overmap &om,
    const DescList &descriptions )
{
    if( !unresolved.any_postponed() ) {
        return;
    }
    unresolved.restore_postponed();
    if( parent_id->has_flag( "WILDERNESS" ) && !parent_id->has_flag( "MAN_MADE" ) ) {
        // Atlas road reservations intentionally bound natural features.
        while( unresolved.any_unresolved() &&
               om.is_atlas_road_reserved( unresolved.pick_top_priority( om.world() ) ) ) {
            unresolved.postpone( unresolved.pick_top_priority( om.world() ) );
        }
    }
    if( unresolved.any_unresolved() ) {
        // This is an error in the JSON; extract some useful info to help
        // the user debug it
        tripoint_om_omt p = unresolved.pick_top_priority( om.world() );

        const oter_id &current_terrain = om.ter( p );
        std::string joins = enumerate_as_string( unresolved.all_unresolved_at( p ),
        []( const joins_tracker::join * dir_join ) {
            // NOLINTNEXTLINE(cata-translate-string-literal)
            return string_format( "%s: %s", io::enum_to_string( dir_join->where.dir ),
                                  dir_join->join->id );
        } );

        debugmsg( "Spawn of mutable special %s had unresolved joins.  Existing terrain "
                  "at %s was %s; joins were %s\nComplete record of placement follows:\n%s",
                  parent_id.str(), p.to_string(), current_terrain.id().str(), joins,
                  string_join( descriptions, "\n" ) );

        om.add_note(
            p, string_format(
                // NOLINTNEXTLINE(cata-translate-string-literal)
                "U:R;DEBUG: unresolved joins %s at %s placing %s",
                joins, p.to_string(), parent_id.str() ) );
    }
}

template<typename ConnectionList, typename CityRef>
void connect_mutable_special_exits(
    const ConnectionList &connections_placed, const CityRef &cit, overmap &om,
    const bool must_be_unexplored )
{
    // TODO: JSONification of logic + don't treat non roads like roads + deduplicate with fixed data
    for( const auto &elem : connections_placed ) {
        const tripoint_om_omt &pos = elem.where.p;
        cube_direction connection_dir = elem.where.dir;

        point_om_omt target;
        if( cit ) {
            target = cit.pos;
        } else {
            target = om.get_fallback_road_connection_point();
        }
        om.build_special_connection( target, pos, *elem.connection, must_be_unexplored,
                                     connection_dir );
    }
}
} // namespace

void joins_tracker::consistency_check() const
{
#if 0 // Enable this to check the class invariants, at the cost of more runtime
    // verify that there are no positions in common between the
    // resolved and postponed lists
    for( const join &j : postponed ) {
        auto j_pos = j.where.p;
        if( unresolved.any_at( j_pos ) ) {
            std::vector<iterator> unr = unresolved.all_at( j_pos );
            if( unr.empty() ) {
                cata_fatal( "inconsistency between all_at and any_at" );
            } else {
                const join &unr_j = *unr.front();
                cata_fatal( "postponed and unresolved should be disjoint but are not at "
                            "%s where unresolved has %s: %s",
                            j_pos.to_string(), unr_j.where.p.to_string(), unr_j.join_id );
            }
        }
    }
#endif
}

joins_tracker::join_status joins_tracker::allows( const om_pos_dir &this_side,
        const mutable_overmap_terrain_join &this_ter_join ) const
{
    om_pos_dir other_side = this_side.opposite();

    auto is_allowed_opposite = [&]( const std::string & candidate ) {
        const mutable_overmap_join &this_join = *this_ter_join.join;

        if( this_join.opposite_id == candidate ) {
            return true;
        }

        for( const mutable_overmap_join *alt_join : this_ter_join.alternative_joins ) {
            if( alt_join->opposite_id == candidate ) {
                return true;
            }
        }

        return false;
    };

    if( const join *existing = resolved.find( other_side ) ) {
        bool other_side_mandatory = unresolved.count( this_side );
        if( is_allowed_opposite( existing->join->id ) ) {
            return other_side_mandatory
                   ? join_status::matched_non_available : join_status::matched_available;
        } else {
            if( other_side_mandatory || this_ter_join.type != join_type::available ) {
                return join_status::disallowed;
            } else {
                return join_status::mismatched_available;
            }
        }
    } else {
        return join_status::free;
    }
}

void joins_tracker::add_joins_for(
    const mutable_overmap_terrain &ter, const tripoint_om_omt &pos,
    om_direction::type rot, const std::vector<om_pos_dir> &suppressed_joins )
{
    consistency_check();

    std::unordered_set<om_pos_dir> avoid(
        suppressed_joins.begin(), suppressed_joins.end() );

    for( const std::pair<const cube_direction, mutable_overmap_terrain_join> &p :
         ter.joins ) {
        cube_direction dir = p.first + rot;
        const mutable_overmap_terrain_join &this_side_join = p.second;

        om_pos_dir this_side{ pos, dir };
        om_pos_dir other_side = this_side.opposite();

        if( const join *other_side_join = resolved.find( other_side ) ) {
            erase_unresolved( this_side );
            if( !avoid.count( this_side ) ) {
                used.emplace_back( other_side, other_side_join->join->id );
                // Because of the existence of alternative joins, we don't
                // simply add this_side_join here, we add the opposite of
                // the opposite that was actually present (this saves us
                // from heaving to search through the alternates to find
                // which one actually matched).
                used.emplace_back( this_side, other_side_join->join->opposite_id );
            }
        } else {
            // If there were postponed joins pointing into this point,
            // so we need to un-postpone them because it might now be
            // possible to satisfy them.
            restore_postponed_at( other_side.p );
            if( this_side_join.type == join_type::mandatory ) {
                if( !overmap::inbounds( other_side.p ) ) {
                    debugmsg( "out of bounds join" );
                    continue;
                }
                const mutable_overmap_join *opposite_join = this_side_join.join->opposite;
                add_unresolved( other_side, opposite_join );
            }
        }
        resolved.add( this_side, this_side_join.join );
    }
    consistency_check();
}

tripoint_om_omt joins_tracker::pick_top_priority(
    const ccb::sim::WorldRuntime *world ) const
{
    cata_assert( any_unresolved() );
    auto priority_it =
        std::find_if( unresolved_priority_index.begin(), unresolved_priority_index.end(),
    []( const cata::flat_set<jl_iterator, compare_iterators> &its ) {
        return !its.empty();
    } );
    cata_assert( priority_it != unresolved_priority_index.end() );
    auto it = random_entry( world,  *priority_it );
    const tripoint_om_omt &pos = it->where.p;
    cata_assert( !postponed.any_at( pos ) );
    return pos;
}
void joins_tracker::postpone( const tripoint_om_omt &pos )
{
    consistency_check();
    for( jl_iterator it : unresolved.all_at( pos ) ) {
        postponed.add( *it );
        [[maybe_unused]] const bool erased = erase_unresolved( it->where );
        cata_assert( erased );
    }
    consistency_check();
}
void joins_tracker::restore_postponed_at( const tripoint_om_omt &pos )
{
    for( jl_iterator it : postponed.all_at( pos ) ) {
        add_unresolved( it->where, it->join );
        postponed.erase( it );
    }
    consistency_check();
}
void joins_tracker::restore_postponed()
{
    consistency_check();
    for( const join &j : postponed ) {
        add_unresolved( j.where, j.join );
    }
    postponed.clear();
}

std::vector<joins_tracker::jl_iterator> joins_tracker::indexed_joins::all_at(
    const tripoint_om_omt &pos ) const
{
    std::vector<jl_iterator> result;
    for( cube_direction dir : all_enum_values<cube_direction>() ) {
        om_pos_dir key{ pos, dir };
        auto pos_it = position_index.find( key );
        if( pos_it != position_index.end() ) {
            result.push_back( pos_it->second );
        }
    }
    return result;
}

bool joins_tracker::indexed_joins::any_at( const tripoint_om_omt &pos ) const
{
    for( cube_direction dir : all_enum_values<cube_direction>() ) {
        if( count( om_pos_dir{ pos, dir } ) ) {
            return true;
        }
    }
    return false;
}

std::size_t joins_tracker::indexed_joins::count_at( const tripoint_om_omt &pos ) const
{
    std::size_t result = 0;
    for( cube_direction dir : all_enum_values<cube_direction>() ) {
        if( position_index.find( { pos, dir } ) != position_index.end() ) {
            ++result;
        }
    }
    return result;
}

void joins_tracker::add_unresolved( const om_pos_dir &p, const mutable_overmap_join *j )
{
    jl_iterator it = unresolved.add( p, j );
    unsigned priority = it->join->priority;
    if( unresolved_priority_index.size() <= priority ) {
        unresolved_priority_index.resize( priority + 1 );
    }
    [[maybe_unused]] const bool inserted = unresolved_priority_index[priority].insert( it ).second;
    cata_assert( inserted );
}

bool joins_tracker::erase_unresolved( const om_pos_dir &p )
{
    auto pos_it = unresolved.position_index.find( p );
    if( pos_it == unresolved.position_index.end() ) {
        return false;
    }
    jl_iterator it = pos_it->second;
    unsigned priority = it->join->priority;
    cata_assert( priority < unresolved_priority_index.size() );
    [[maybe_unused]] const size_t erased = unresolved_priority_index[priority].erase( it );
    cata_assert( erased );
    unresolved.erase( it );
    return true;
}

void mutable_overmap_special_data::finalize( const std::string &context,
        const cata::flat_set<string_id<overmap_location>> &default_locations )
{
    if( check_for_locations.empty() ) {
        check_for_locations.push_back( root_as_overmap_special_terrain() );
    }
    for( size_t i = 0; i != joins_vec.size(); ++i ) {
        mutable_overmap_join &join = joins_vec[i];
        if( join.into_locations.empty() ) {
            join.into_locations = default_locations;
        }
        join.priority = i;
        joins.emplace( join.id, &join );
    }
    for( mutable_overmap_join &join : joins_vec ) {
        if( join.opposite_id.empty() ) {
            join.opposite_id = join.id;
            join.opposite = &join;
            continue;
        }
        auto opposite_it = joins.find( join.opposite_id );
        if( opposite_it == joins.end() ) {
            // Error reported later in check()
            continue;
        }
        join.opposite = opposite_it->second;
    }
    for( std::pair<const std::string, mutable_overmap_terrain> &p : overmaps ) {
        mutable_overmap_terrain &ter = p.second;
        ter.finalize( string_format( "overmap %s in %s", p.first, context ), joins,
                      default_locations );
    }
    for( mutable_overmap_phase &phase : phases ) {
        for( mutable_overmap_placement_rule &rule : phase.rules ) {
            rule.finalize( context, overmaps );
        }
    }
}

void mutable_overmap_special_data::finalize_mapgen_parameters(
    mapgen_parameters &params, const std::string &context ) const
{
    for( const std::pair<const std::string, mutable_overmap_terrain> &p : overmaps ) {
        const mutable_overmap_terrain &t = p.second;
        std::string mapgen_id = t.terrain->get_mapgen_id();
        params.check_and_merge( get_map_special_params( mapgen_id ), context );
    }
}

void mutable_special_connection::check( const std::string &context ) const
{
    if( !connection.is_valid() ) {
        debugmsg( "invalid connection id %s in %s", connection.str(), context );
    }
}

void mutable_overmap_special_data::check( const std::string &context ) const
{
    if( joins_vec.size() != joins.size() ) {
        debugmsg( "duplicate join id in %s", context );
    }
    for( const mutable_overmap_join &join : joins_vec ) {
        if( join.opposite ) {
            if( join.opposite->opposite_id != join.id ) {
                debugmsg( "in %1$s: join id %2$s specifies its opposite to be %3$s, but "
                          "the opposite of %3$s is %4$s, when it should match the "
                          "original id %2$s",
                          context, join.id, join.opposite_id, join.opposite->opposite_id );
            }
        } else {
            debugmsg( "in %s: join id '%s' specified as opposite of '%s' not valid",
                      context, join.opposite_id, join.id );
        }
    }
    for( const std::pair<const std::string, mutable_overmap_terrain> &p : overmaps ) {
        const mutable_overmap_terrain &ter = p.second;
        ter.check( string_format( "overmap %s in %s", p.first, context ) );
    }
    if( !overmaps.count( root ) ) {
        debugmsg( "root %s is not amongst the defined overmaps for %s", root, context );
    }
    for( const mutable_overmap_phase &phase : phases ) {
        for( const mutable_overmap_placement_rule &rule : phase.rules ) {
            rule.check( context );
        }
    }
}

overmap_special_terrain mutable_overmap_special_data::root_as_overmap_special_terrain() const
{
    auto it = overmaps.find( root );
    if( it == overmaps.end() ) {
        debugmsg( "root '%s' is not an overmap in this special", root );
        return {};
    }
    const mutable_overmap_terrain &root_om = it->second;
    return { tripoint_rel_omt::zero, root_om.terrain, root_om.locations, {} };
}


std::vector<overmap_special_terrain> mutable_overmap_special_data::get_terrains() const
{
    debugmsg( "currently not supported" );
    return std::vector<overmap_special_terrain> { root_as_overmap_special_terrain() };
}

std::vector<oter_type_id> mutable_overmap_special_data::get_terrain_type_ids() const
{
    std::vector<oter_type_id> result;
    result.reserve( overmaps.size() );
    for( const auto &pair : overmaps ) {
        if( pair.second.terrain.is_valid() ) {
            result.emplace_back( pair.second.terrain->get_type_id() );
        }
    }
    return result;
}

std::vector<overmap_special_terrain> mutable_overmap_special_data::preview_terrains() const
{
    return std::vector<overmap_special_terrain> { root_as_overmap_special_terrain() };
}

std::vector<overmap_special_locations> mutable_overmap_special_data::required_locations() const
{
    return check_for_locations;
}

int mutable_overmap_special_data::score_rotation_at( const overmap &, const tripoint_om_omt &,
        om_direction::type ) const
{
    // TODO: worry about connections for mutable specials
    // For now we just allow all rotations, but will be restricted by
    // can_place_special
    return 0;
}

// Returns a list of the points placed and a list of the joins used
special_placement_result mutable_overmap_special_data::place(
    overmap &om, const tripoint_om_omt &origin, om_direction::type dir, bool /*blob*/,
    const city &cit, bool must_be_unexplored ) const
{
    // TODO: respect must_be_unexplored
    std::vector<tripoint_om_omt> result;

    auto it = overmaps.find( root );
    if( it == overmaps.end() ) {
        debugmsg( "Invalid root %s", root );
        return { result, {} };
    }

    joins_tracker unresolved;

    struct placed_connection {
        overmap_connection_id connection;
        pos_dir<tripoint_om_omt> where;
    };

    std::vector<placed_connection> connections_placed;

    // This is for debugging only, it tracks a human-readable description
    // of what happened to be put in the debugmsg in the event of failure.
    std::vector<std::string> descriptions;

    // Helper function to add a particular mutable_overmap_terrain at a
    // particular place.
    auto add_ter = [&](
                       const mutable_overmap_terrain & ter, const tripoint_om_omt & pos,
    om_direction::type rot, const std::vector<om_pos_dir> &suppressed_joins ) {
        const oter_id tid = ter.terrain->get_rotated( rot );
        om.ter_set( pos, tid );
        if( ter.camp_owner.has_value() ) {
            tripoint_abs_omt camp_loc =  {project_combine( om.pos(), pos.xy() ), pos.z()};
            ccb::sim::WorldRuntime *const wr = om.world();
            cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                         wr->overmaps() != nullptr );
            map &here = wr->current_map();
            here.add_camp( camp_loc, "faction_camp", false );
            overmapbuffer &omb = *wr->overmaps();
            std::optional<basecamp *> bcp = omb.find_camp( camp_loc.xy() );
            if( !bcp ) {
                debugmsg( "Camp placement during special generation failed at %s", camp_loc.to_string() );
            } else {
                basecamp *temp_camp = *bcp;
                temp_camp->set_owner( ter.camp_owner.value() );
                temp_camp->set_name( ter.camp_name.translated() );
                // FIXME? Camp types are raw strings! Not ideal.
                temp_camp->define_camp( camp_loc, "faction_base_bare_bones_NPC_camp_0", false );
            }
        }
        unresolved.add_joins_for( ter, pos, rot, suppressed_joins );
        result.push_back( pos );

        // Accumulate connections to be dealt with later
        for( const std::pair<const cube_direction, mutable_special_connection> &p :
             ter.connections ) {
            cube_direction base_dir = p.first;
            const mutable_special_connection &conn = p.second;
            cube_direction dir = base_dir + rot;
            tripoint_om_omt conn_pos = pos + displace( dir );
            if( overmap::inbounds( conn_pos ) ) {
                connections_placed.push_back( { conn.connection, { conn_pos, dir } } );
            }
        }
    };

    const mutable_overmap_terrain &root_omt = it->second;
    add_ter( root_omt, origin, dir, {} );

    auto current_phase = phases.begin();
    mutable_overmap_phase_remainder phase_remaining = current_phase->realise( om.world() );

    while( unresolved.any_unresolved() ) {
        tripoint_om_omt next_pos = unresolved.pick_top_priority( om.world() );
        mutable_overmap_phase_remainder::satisfy_result satisfy_result =
            phase_remaining.satisfy( om, next_pos, unresolved );
        descriptions.push_back( std::move( satisfy_result.description ) );
        const mutable_overmap_placement_rule_remainder *rule = satisfy_result.rule;
        if( rule ) {
            const tripoint_om_omt &satisfy_origin = satisfy_result.origin;
            om_direction::type rot = satisfy_result.dir;
            for( const mutable_overmap_piece_candidate &piece : rule->pieces( satisfy_origin, rot ) ) {
                const mutable_overmap_terrain &ter = *piece.overmap;
                add_ter( ter, piece.pos, piece.rot, satisfy_result.suppressed_joins );
            }
        } else {
            unresolved.postpone( next_pos );
        }
        if( !unresolved.any_unresolved() || phase_remaining.all_rules_exhausted() ) {
            ++current_phase;
            if( current_phase == phases.end() ) {
                break;
            }
            descriptions.push_back(
                // NOLINTNEXTLINE(cata-translate-string-literal)
                string_format( "## Entering phase %td", current_phase - phases.begin() ) );
            phase_remaining = current_phase->realise( om.world() );
            unresolved.restore_postponed();
        }
    }

    report_unresolved_postponed_joins( unresolved, parent_id, om, descriptions );
    // Deal with connections
    connect_mutable_special_exits( connections_placed, cit, om, must_be_unexplored );

    return { result, unresolved.all_used() };
}

void mutable_overmap_special_data::load( const JsonObject &jo, bool was_loaded )
{
    optional( jo, was_loaded, "check_for_locations", check_for_locations );
    // this has poor copy-from/overwrite support...
    // It pushes to check_for_locations, and so if "check_for_locations" is not specified
    // then it will push to the old data, extending instead of overwriting.
    if( jo.has_array( "check_for_locations_area" ) ) {
        JsonArray jar = jo.get_array( "check_for_locations_area" );
        while( jar.has_more() ) {
            JsonObject joc = jar.next_object();

            cata::flat_set<string_id<overmap_location>> type;
            tripoint_rel_omt from;
            tripoint_rel_omt to;
            mandatory( joc, was_loaded, "type", type );
            mandatory( joc, was_loaded, "from", from );
            mandatory( joc, was_loaded, "to", to );
            if( from.x() > to.x() ) {
                std::swap( from.x(), to.x() );
            }
            if( from.y() > to.y() ) {
                std::swap( from.y(), to.y() );
            }
            if( from.z() > to.z() ) {
                std::swap( from.z(), to.z() );
            }
            for( int x = from.x(); x <= to.x(); x++ ) {
                for( int y = from.y(); y <= to.y(); y++ ) {
                    for( int z = from.z(); z <= to.z(); z++ ) {
                        overmap_special_locations loc;
                        loc.p = tripoint_rel_omt( x, y, z );
                        loc.locations = type;
                        check_for_locations.push_back( loc );
                    }
                }
            }
        }
    }
    mandatory( jo, was_loaded, "joins", joins_vec );
    mandatory( jo, was_loaded, "overmaps", overmaps );
    mandatory( jo, was_loaded, "root", root );
    mandatory( jo, was_loaded, "phases", phases );
}
