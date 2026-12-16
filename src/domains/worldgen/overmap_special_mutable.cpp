#include "domains/worldgen/omdata.h" // IWYU pragma: associated

#include "domains/map/cube_direction.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <optional>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_views.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/distribution.h"
#include "domains/systems/enum_conversions.h"
#include "domains/npc/faction.h"
#include "domains/systems/generic_factory.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/weighted_list.h"

struct overmap_location;

template<>
struct enum_traits<join_type> {
    static constexpr join_type last = join_type::last;
};

namespace io
{

template<>
std::string enum_to_string<join_type>( join_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case join_type::mandatory: return "mandatory";
        case join_type::available: return "available";
        // *INDENT-ON*
        case join_type::last:
            break;
    }
    cata_fatal( "Invalid join_type" );
}

} // namespace io

void mutable_overmap_terrain_join::finalize( const std::string &context,
        const std::unordered_map<std::string, mutable_overmap_join *> &joins )
{
    auto join_it = joins.find( join_id );
    if( join_it != joins.end() ) {
        join = join_it->second;
    } else {
        debugmsg( "invalid join id %s in %s", join_id, context );
    }
    for( const std::string &alt_join_id : alternative_join_ids ) {
        auto alt_join_it = joins.find( alt_join_id );
        if( alt_join_it != joins.end() ) {
            alternative_joins.insert( alt_join_it->second );
        } else {
            debugmsg( "invalid join id %s in %s", alt_join_id, context );
        }
    }
}

std::optional<mutable_overmap_phase_remainder::can_place_result>
mutable_overmap_phase_remainder::can_place(
    const overmap &om, const mutable_overmap_placement_rule_remainder &rule,
    const tripoint_om_omt &origin, om_direction::type dir,
    const joins_tracker &unresolved
) const
{
    int context_mandatory_joins_shortfall = 0;

    for( const mutable_overmap_piece_candidate &piece : rule.pieces( origin, dir ) ) {
        if( !overmap::inbounds( piece.pos ) ) {
            return std::nullopt;
        }
        if( om.is_atlas_road_reserved( piece.pos ) &&
            !overmap::is_amongst_locations( oter_id( "road_nesw" ), piece.overmap->locations ) ) {
            return std::nullopt;
        }
        if( !om.is_amongst_locations_at( piece.pos, piece.overmap->locations ) ) {
            return std::nullopt;
        }
        if( unresolved.any_postponed_at( piece.pos ) ) {
            return std::nullopt;
        }
        context_mandatory_joins_shortfall -= unresolved.count_unresolved_at( piece.pos );
    }

    int num_my_non_available_matched = 0;

    std::vector<om_pos_dir> suppressed_joins;

    for( const std::pair<om_pos_dir, const mutable_overmap_terrain_join *> &p :
         rule.outward_joins( origin, dir ) ) {
        const om_pos_dir &pos_d = p.first;
        const mutable_overmap_terrain_join &ter_join = *p.second;
        const mutable_overmap_join &join = *ter_join.join;
        switch( unresolved.allows( pos_d, ter_join ) ) {
            case joins_tracker::join_status::disallowed:
                return std::nullopt;
            case joins_tracker::join_status::matched_non_available:
                ++context_mandatory_joins_shortfall;
                [[fallthrough]];
            case joins_tracker::join_status::matched_available:
                if( ter_join.type != join_type::available ) {
                    ++num_my_non_available_matched;
                }
                continue;
            case joins_tracker::join_status::mismatched_available:
                suppressed_joins.push_back( pos_d );
                break;
            case joins_tracker::join_status::free:
                break;
        }
        if( ter_join.type == join_type::available ) {
            continue;
        }
        // Verify that the remaining joins lead to
        // suitable locations
        tripoint_om_omt neighbour = pos_d.p + displace( pos_d.dir );
        if( !overmap::inbounds( neighbour ) ) {
            return std::nullopt;
        }
        if( om.is_atlas_road_reserved( neighbour ) &&
            !overmap::is_amongst_locations( oter_id( "road_nesw" ), join.into_locations ) ) {
            return std::nullopt;
        }
        if( !om.is_amongst_locations_at( neighbour, join.into_locations ) ) {
            return std::nullopt;
        }
    }
    return mutable_overmap_phase_remainder::can_place_result{ context_mandatory_joins_shortfall,
            num_my_non_available_matched, suppressed_joins };
}

static std::optional<mutable_overmap_phase_remainder::satisfy_result> match_rule_at_pos(
    const overmap &om, const mutable_overmap_phase_remainder &phase,
    mutable_overmap_placement_rule_remainder &rule, const tripoint_om_omt &pos,
    const joins_tracker &unresolved )
{
    std::vector<mutable_overmap_phase_remainder::satisfy_result> pos_dir_options;
    mutable_overmap_phase_remainder::can_place_result best_result{ 0, 0, {} };

    for( om_direction::type dir : om_direction::all ) {
        for( const tripoint_rel_omt &piece_pos : rule.positions( dir ) ) {
            tripoint_om_omt origin = pos - piece_pos;
            std::optional<mutable_overmap_phase_remainder::can_place_result> result =
                phase.can_place( om, rule, origin, dir, unresolved );
            if( !result ) {
                continue;
            }
            if( best_result < *result ) {
                pos_dir_options.clear();
                best_result = *result;
            }
            if( *result == best_result ) {
                pos_dir_options.emplace_back(
                    origin, dir, &rule, result.value().supressed_joins, std::string{} );
            }
        }
    }
    return random_entry_opt( om.world(), pos_dir_options );
}

mutable_overmap_phase_remainder::satisfy_result mutable_overmap_phase_remainder::satisfy(
    const overmap &om, const tripoint_om_omt &pos,
    const joins_tracker &unresolved )
{
    weighted_int_list<satisfy_result> options;

    for( mutable_overmap_placement_rule_remainder &rule : rules ) {
        if( std::optional<satisfy_result> chosen_result =
                match_rule_at_pos( om, *this, rule, pos, unresolved ) ) {
            options.add( *chosen_result, rule.get_weight() );
        }
    }
    std::string joins_s = enumerate_as_string( unresolved.all_unresolved_at( pos ),
    []( const joins_tracker::join * j ) {
        return string_format( "%s: %s", io::enum_to_string( j->where.dir ), j->join->id );
    } );

    if( satisfy_result *picked = options.pick( ccb::sim::random::bits( om.world() ) ) ) {
        om_direction::type dir = picked->dir;
        const mutable_overmap_placement_rule_remainder &rule = *picked->rule;
        picked->description =
            string_format(
                // NOLINTNEXTLINE(cata-translate-string-literal)
                "At %s chose '%s' rot %d with neighbours N:%s E:%s S:%s W:%s and constraints "
                "%s",
                pos.to_string(), rule.description(), static_cast<int>( dir ),
                om.ter( pos + point::north ).id().str(), om.ter( pos + point::east ).id().str(),
                om.ter( pos + point::south ).id().str(), om.ter( pos + point::west ).id().str(),
                joins_s );
        picked->rule->decrement();
        return *picked;
    } else {
        std::string rules_s = enumerate_as_string( rules,
        []( const mutable_overmap_placement_rule_remainder & rule ) {
            if( rule.is_exhausted() ) {
                return string_format( "(%s)", rule.description() );
            } else {
                return rule.description();
            }
        } );
        std::string message =
            string_format(
                // NOLINTNEXTLINE(cata-translate-string-literal)
                "At %s FAILED to match on terrain %s with neighbours N:%s E:%s S:%s W:%s and "
                "constraints %s from amongst rules %s",
                pos.to_string(), om.ter( pos ).id().str(),
                om.ter( pos + point::north ).id().str(), om.ter( pos + point::east ).id().str(),
                om.ter( pos + point::south ).id().str(), om.ter( pos + point::west ).id().str(),
                joins_s, rules_s );
        return satisfy_result{ {}, om_direction::type::invalid, nullptr, std::vector<om_pos_dir>{}, std::move( message ) };
    }
}

void mutable_overmap_terrain_join::deserialize( const JsonValue &jin )
{
    if( jin.test_string() ) {
        jin.read( join_id, true );
    } else if( jin.test_object() ) {
        JsonObject jo = jin.get_object();
        jo.read( "id", join_id, true );
        jo.read( "type", type, true );
        jo.read( "alternatives", alternative_join_ids, true );
    } else {
        jin.throw_error( "Expected string or object" );
    }
}

using join_map = std::unordered_map<cube_direction, mutable_overmap_terrain_join>;

void mutable_overmap_terrain::finalize( const std::string &context,
                                        const std::unordered_map<std::string, mutable_overmap_join *> &special_joins,
                                        const cata::flat_set<string_id<overmap_location>> &default_locations )
{
    if( locations.empty() ) {
        locations = default_locations;
    }
    for( join_map::value_type &p : joins ) {
        mutable_overmap_terrain_join &ter_join = p.second;
        ter_join.finalize( context, special_joins );
    }
}

void mutable_overmap_terrain::check( const std::string &context ) const
{
    if( !terrain.is_valid() ) {
        debugmsg( "invalid overmap terrain id %s in %s", terrain.str(), context );
    }

    if( locations.empty() ) {
        debugmsg( "In %s, no locations are defined", context );
    }

    for( const string_id<overmap_location> &loc : locations ) {
        if( !loc.is_valid() ) {
            debugmsg( "invalid overmap location id %s in %s", loc.str(), context );
        }
    }

    for( const std::pair<const cube_direction, mutable_special_connection> &p :
         connections ) {
        p.second.check( string_format( "connection %s in %s", io::enum_to_string( p.first ),
                                       context ) );
    }
    if( camp_owner.has_value() ) {
        if( !npc_factions::is_valid( camp_owner.value() ) ) {
            debugmsg( "In %s, camp at %s has invalid owner %s", context, terrain.str(),
                      camp_owner.value().c_str() );
        }
        if( camp_name.empty() ) {
            debugmsg( "In %s, camp was defined but missing a camp_name.", context );
        }
    } else if( !camp_name.empty() ) {
        debugmsg( "In %s, camp_name defined but no owner.  Invalid name is discarded.", context );
    }
}

void mutable_overmap_terrain::deserialize( const JsonObject &jo )
{
    jo.read( "overmap", terrain, true );
    jo.read( "locations", locations );
    for( int i = 0; i != static_cast<int>( cube_direction::last ); ++i ) {
        cube_direction dir = static_cast<cube_direction>( i );
        std::string dir_s = io::enum_to_string( dir );
        if( jo.has_member( dir_s ) ) {
            jo.read( dir_s, joins[dir], true );
        }
    }
    jo.read( "connections", connections );
    jo.read( "camp", camp_owner );
    jo.read( "camp_name", camp_name );
}

std::string mutable_overmap_placement_rule::description() const
{
    if( !name.empty() ) {
        return name;
    }
    std::string first_om_id = pieces[0].overmap_id;
    if( pieces.size() == 1 ) {
        return first_om_id;
    } else {
        return "chunk using overmap " + first_om_id;
    }
}

void mutable_overmap_placement_rule::finalize( const std::string &context,
        const std::unordered_map<std::string, mutable_overmap_terrain> &special_overmaps
                                             )
{
    std::unordered_map<tripoint_rel_omt, const mutable_overmap_placement_rule_piece *>
    pieces_by_pos;
    for( mutable_overmap_placement_rule_piece &piece : pieces ) {
        bool inserted = pieces_by_pos.emplace( piece.pos, &piece ).second;
        if( !inserted ) {
            debugmsg( "phase of %s has chunk with duplicated position %s",
                      context, piece.pos.to_string() );
        }
        auto it = special_overmaps.find( piece.overmap_id );
        if( it == special_overmaps.end() ) {
            cata_fatal( "phase of %s specifies overmap %s which is not defined for that "
                        "special", context, piece.overmap_id );
        } else {
            piece.overmap = &it->second;
        }
    }
    for( const mutable_overmap_placement_rule_piece &piece : pieces ) {
        const mutable_overmap_terrain &ter = *piece.overmap;
        for( const join_map::value_type &p : ter.joins ) {
            const cube_direction dir = p.first;
            const mutable_overmap_terrain_join &ter_join = p.second;
            rel_pos_dir this_side{ piece.pos, dir + piece.rot };
            rel_pos_dir other_side = this_side.opposite();
            auto opposite_piece = pieces_by_pos.find( other_side.p );
            if( opposite_piece == pieces_by_pos.end() ) {
                outward_joins.emplace_back( this_side, &ter_join );
            } else {
                const std::string &opposite_join = ter_join.join->opposite_id;
                const mutable_overmap_placement_rule_piece &other_piece =
                    *opposite_piece->second;
                const mutable_overmap_terrain &other_om = *other_piece.overmap;

                auto opposite_om_join =
                    other_om.joins.find( other_side.dir - other_piece.rot );
                if( opposite_om_join == other_om.joins.end() ) {
                    debugmsg( "in phase of %s, %s has adjacent pieces %s at %s and %s at "
                              "%s where the former has a join %s pointed towards the latter, "
                              "but the latter has no join pointed towards the former",
                              context, description(), piece.overmap_id, piece.pos.to_string(),
                              other_piece.overmap_id, other_piece.pos.to_string(),
                              ter_join.join_id );
                } else if( opposite_om_join->second.join_id != opposite_join ) {
                    debugmsg( "in phase of %s, %s has adjacent pieces %s at %s and %s at "
                              "%s where the former has a join %s pointed towards the latter, "
                              "expecting a matching join %s whereas the latter has the join %s "
                              "pointed towards the former",
                              context, description(), piece.overmap_id, piece.pos.to_string(),
                              other_piece.overmap_id, other_piece.pos.to_string(),
                              ter_join.join_id, opposite_join,
                              opposite_om_join->second.join_id );
                }
            }
        }
    }
}
void mutable_overmap_placement_rule::check( const std::string &context ) const
{
    if( pieces.empty() ) {
        cata_fatal( "phase of %s has chunk with zero pieces" );
    }
    int min_max = max.minimum();
    if( min_max < 0 ) {
        debugmsg( "phase of %s specifies max which might be as low as %d; this should "
                  "be a positive number", context, min_max );
    }
}

void mutable_overmap_placement_rule::deserialize( const JsonObject &jo )
{
    jo.read( "name", name );
    if( jo.has_member( "overmap" ) ) {
        pieces.emplace_back();
        jo.read( "overmap", pieces.back().overmap_id, true );
    } else if( jo.has_member( "chunk" ) ) {
        jo.read( "chunk", pieces );
    } else {
        jo.throw_error( R"(placement rule must specify at least one of "overmap" or "chunk")" );
    }
    jo.read( "max", max );
    jo.read( "weight", weight );
    if( !jo.has_member( "max" ) && weight == INT_MAX ) {
        jo.throw_error( R"(placement rule must specify at least one of "max" or "weight")" );
    }
}

mutable_overmap_placement_rule_remainder mutable_overmap_placement_rule::realise(
    const ccb::sim::WorldRuntime *const world ) const
{
    return mutable_overmap_placement_rule_remainder{ this, max.sample( world ), weight };
}

cata::views::transform<std::vector<mutable_overmap_placement_rule_piece>, mutable_overmap_piece_candidate>
mutable_overmap_placement_rule_remainder::pieces( const tripoint_om_omt &origin,
        om_direction::type rot ) const
{
    using orig_t = mutable_overmap_placement_rule_piece;
    using dest_t = mutable_overmap_piece_candidate;
    return cata::views::transform < decltype( parent->pieces ), dest_t > ( parent->pieces,
    [origin, rot]( const orig_t &piece ) -> dest_t {
        tripoint_rel_omt rotated_offset = rotate( piece.pos, rot );
        return { piece.overmap, origin + rotated_offset, add( rot, piece.rot ) };
    } );
}

cata::views::transform<std::vector<std::pair<rel_pos_dir, const mutable_overmap_terrain_join *>>,
     mutable_overmap_placement_rule_remainder::dest_outward_t>
     mutable_overmap_placement_rule_remainder::outward_joins( const tripoint_om_omt &origin,
             om_direction::type rot ) const
{
    using orig_t = std::pair<rel_pos_dir, const mutable_overmap_terrain_join *>;
    return cata::views::transform < decltype( parent->outward_joins ),
           dest_outward_t > ( parent->outward_joins,
    [origin, rot]( const orig_t &p ) -> dest_outward_t {
        tripoint_rel_omt rotated_offset = rotate( p.first.p, rot );
        om_pos_dir p_d{ origin + rotated_offset, p.first.dir + rot };
        return { p_d, p.second };
    } );
}
