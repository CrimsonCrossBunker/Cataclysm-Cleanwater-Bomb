#include "domains/worldgen/mapgen_internal.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/all_enum_values.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cube_direction.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/generic_factory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/weighted_dbl_or_var_list.h"
#include "domains/systems/rng.h"

namespace
{

/**
 * Calls another mapgen call inside the current one.
 */
class jmapgen_nested : public jmapgen_piece
{
    private:
        class neighbor_oter_check
        {
            private:
                std::unordered_map<direction, cata::flat_set<std::pair<std::string, ot_match_type>>> neighbors;
            public:
                neighbor_oter_check() = default;
                explicit neighbor_oter_check( const JsonObject &jsi ) {
                    for( direction dir : all_enum_values<direction>() ) {
                        std::string location = io::enum_to_string( dir );
                        cata::flat_set<std::pair<std::string, ot_match_type>> dir_neighbors;
                        if( !jsi.has_string( location ) ) {
                            for( const JsonValue entry : jsi.get_array( location ) ) {
                                std::pair<std::string, ot_match_type> dir_neighbor;
                                if( entry.test_string() ) {
                                    dir_neighbor.first = entry.get_string();
                                    dir_neighbor.second = ot_match_type::contains;
                                } else {
                                    JsonObject jo = entry.get_object();
                                    dir_neighbor.first = jo.get_string( "om_terrain" );
                                    dir_neighbor.second = jo.get_enum_value<ot_match_type>( "om_terrain_match_type",
                                        ot_match_type::contains );
                                }
                                dir_neighbors.insert( dir_neighbor );
                            }
                        } else {
                            std::pair<std::string, ot_match_type> dir_neighbor;
                            dir_neighbor.first = jsi.get_string( location );
                            dir_neighbor.second = ot_match_type::contains;
                            dir_neighbors.insert( dir_neighbor );
                        }
                        if( !dir_neighbors.empty() ) {
                            neighbors[dir] = std::move( dir_neighbors );
                        }
                    }
                }

                bool test( const mapgendata &dat ) const {
                    for( const std::pair<const direction, cata::flat_set<std::pair<std::string, ot_match_type>>> &p :
                         neighbors ) {
                        const direction dir = p.first;
                        const cata::flat_set<std::pair<std::string, ot_match_type>> &allowed_neighbors = p.second;

                        cata_assert( !allowed_neighbors.empty() );

                        bool this_direction_matches = false;
                        for( const std::pair<std::string, ot_match_type> &allowed_neighbor : allowed_neighbors ) {
                            this_direction_matches |=
                                is_ot_match( allowed_neighbor.first, dat.neighbor_at( dir ).id(),
                                             allowed_neighbor.second );
                        }
                        if( !this_direction_matches ) {
                            return false;
                        }
                    }
                    return true;
                }
        };

        class neighbor_join_check
        {
            private:
                std::unordered_map<cube_direction, cata::flat_set<std::string>> neighbors;
            public:
                neighbor_join_check() = default;
                explicit neighbor_join_check( const JsonObject &jsi ) {
                    for( cube_direction dir : all_enum_values<cube_direction>() ) {
                        cata::flat_set<std::string> dir_neighbors =
                            jsi.get_tags<std::string, cata::flat_set<std::string>>(
                                io::enum_to_string( dir ) );
                        if( !dir_neighbors.empty() ) {
                            neighbors[dir] = std::move( dir_neighbors );
                        }
                    }
                }

                void check( std::string_view, const mapgen_parameters & ) const {
                    // TODO: check join ids are valid
                }

                bool test( const mapgendata &dat ) const {
                    for( const std::pair<const cube_direction, cata::flat_set<std::string>> &p :
                         neighbors ) {
                        const cube_direction dir = p.first;
                        const cata::flat_set<std::string> &allowed_joins = p.second;

                        cata_assert( !allowed_joins.empty() );

                        bool this_direction_has_join = false;
                        for( const std::string &allowed_join : allowed_joins ) {
                            this_direction_has_join |= dat.has_join( dir, allowed_join );
                        }
                        if( !this_direction_has_join ) {
                            return false;
                        }
                    }
                    return true;
                }
        };
        class neighbor_flag_check
        {
            private:
                std::unordered_map<direction, cata::flat_set<oter_flags>> neighbors;
            public:
                neighbor_flag_check() = default;
                explicit neighbor_flag_check( const JsonObject &jsi ) {
                    for( direction dir : all_enum_values<direction>() ) {
                        cata::flat_set<oter_flags> dir_neighbors;
                        std::string location = io::enum_to_string( dir );
                        optional( jsi, false, location, dir_neighbors );
                        if( !dir_neighbors.empty() ) {
                            neighbors[dir] = std::move( dir_neighbors );
                        }
                    }
                }

                bool test( const mapgendata &dat ) const {
                    for( const std::pair<const direction, cata::flat_set<oter_flags>> &p :
                         neighbors ) {
                        const direction dir = p.first;
                        const cata::flat_set<oter_flags> &allowed_flags = p.second;

                        cata_assert( !allowed_flags.empty() );

                        bool this_direction_has_flag = false;
                        for( const oter_flags &allowed_flag : allowed_flags ) {
                            this_direction_has_flag |=
                                dat.neighbor_at( dir )->has_flag( allowed_flag );
                        }
                        if( !this_direction_has_flag ) {
                            return false;
                        }
                    }
                    return true;
                }
        };
        class neighbor_flag_any_check
        {
            private:
                std::unordered_map<direction, cata::flat_set<oter_flags>> neighbors;
            public:
                neighbor_flag_any_check() = default;
                explicit neighbor_flag_any_check( const JsonObject &jsi ) {
                    for( direction dir : all_enum_values<direction>() ) {
                        cata::flat_set<oter_flags> dir_neighbors;
                        std::string location = io::enum_to_string( dir );
                        optional( jsi, false, location, dir_neighbors );
                        if( !dir_neighbors.empty() ) {
                            neighbors[dir] = std::move( dir_neighbors );
                        }
                    }
                }

                bool test( const mapgendata &dat ) const {
                    for( const std::pair<const direction, cata::flat_set<oter_flags>> &p :
                         neighbors ) {
                        const direction dir = p.first;
                        const cata::flat_set<oter_flags> &allowed_flags = p.second;

                        cata_assert( !allowed_flags.empty() );

                        for( const oter_flags &allowed_flag : allowed_flags ) {
                            if( dat.neighbor_at( dir )->has_flag( allowed_flag ) ) {
                                return true;
                            }
                        }
                    }
                    return neighbors.empty();
                }
        };
        class predecessor_oter_check
        {
            private:
                cata::flat_set<std::pair<std::string, ot_match_type>> allowed_predecessors;
            public:
                predecessor_oter_check() = default;
                explicit predecessor_oter_check( const JsonArray &jarr ) {
                    for( const JsonValue entry : jarr ) {
                        std::pair<std::string, ot_match_type> allowed_predecessor;
                        if( entry.test_string() ) {
                            allowed_predecessor.first = entry.get_string();
                            allowed_predecessor.second = ot_match_type::contains;
                        } else {
                            JsonObject jo = entry.get_object();
                            allowed_predecessor.first = jo.get_string( "om_terrain" );
                            allowed_predecessor.second = jo.get_enum_value<ot_match_type>( "om_terrain_match_type",
                                ot_match_type::contains );
                        }
                        allowed_predecessors.insert( allowed_predecessor );
                    }
                }

                bool test( const mapgendata &dat ) const {
                    const std::vector<oter_id> predecessors = dat.get_predecessors();
                    for( const std::pair<std::string, ot_match_type> &allowed_predecessor : allowed_predecessors ) {
                        for( const oter_id &predecessor : predecessors ) {
                            if( is_ot_match( allowed_predecessor.first, predecessor, allowed_predecessor.second ) ) {
                                return true;
                            }
                        }
                    }
                    return allowed_predecessors.empty();
                }
        };
        class correct_z_level_check
        {
            private:
                std::unordered_set<int> required_z;
            public:
                correct_z_level_check() = default;
                explicit correct_z_level_check( const JsonArray &jarr ) {
                    for( const JsonValue entry : jarr ) {
                        required_z.emplace( entry.get_int() );
                    }
                }
                bool test( const mapgendata &dat ) const {
                    return required_z.empty() || required_z.count( dat.zlevel() ) == 1;
                }
        };

    public:
        weighted_dbl_or_var_list<mapgen_value<nested_mapgen_id>> entries;
        weighted_dbl_or_var_list<mapgen_value<nested_mapgen_id>> else_entries;
        neighbor_oter_check neighbor_oters;
        neighbor_join_check neighbor_joins;
        neighbor_flag_check neighbor_flags;
        neighbor_flag_any_check neighbor_flags_any;
        predecessor_oter_check predecessors;
        correct_z_level_check correct_z_level;
        explicit jmapgen_nested( const std::vector<std::pair<nested_mapgen_id, int>> &choices ) {
            for( const auto &[id, weight] : choices ) {
                entries.add( mapgen_value<nested_mapgen_id>( id ), dbl_or_var( weight ) );
            }
            entries.precalc();
        }
        jmapgen_nested( const JsonObject &jsi, std::string_view/*context*/ )
            : neighbor_oters( jsi.get_object( "neighbors" ) )
            , neighbor_joins( jsi.get_object( "joins" ) )
            , neighbor_flags( jsi.get_object( "flags" ) )
            , neighbor_flags_any( jsi.get_object( "flags_any" ) )
            , predecessors( jsi.get_array( "predecessors" ) )
            , correct_z_level( jsi.get_array( "check_z" ) ) {
            if( jsi.has_member( "chunks" ) ) {
                entries.load( jsi.get_member( "chunks" ), 100 );
            }
            if( jsi.has_member( "else_chunks" ) ) {
                else_entries.load( jsi.get_member( "else_chunks" ), 100 );
            }
        }
        mapgen_phase phase() const override {
            return mapgen_phase::nested_mapgen;
        }
        void merge_parameters_into( mapgen_parameters &params,
                                    const std::string &outer_context ) const override {
            auto merge_from = [&]( const mapgen_value<nested_mapgen_id> &val ) {
                for( const nested_mapgen_id &id : val.all_possible_results( params ) ) {
                    if( id.is_null() ) {
                        return;
                    }
                    const auto iter = nested_mapgens.find( id );
                    if( iter == nested_mapgens.end() ) {
                        debugmsg( "Unknown nested mapgen function id '%s'", id.str() );
                        return;
                    }
                    using Obj = std::pair<std::shared_ptr<mapgen_function_json_nested>, int>;
                    for( const Obj &nested : iter->second.funcs() ) {
                        nested.first->merge_non_nest_parameters_into( params, outer_context );
                    }
                }
            };
            for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &name : entries ) {
                merge_from( name.first );
            }
            for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &name : else_entries ) {
                merge_from( name.first );
            }
        }
        const weighted_dbl_or_var_list<mapgen_value<nested_mapgen_id>> &get_entries(
            const mapgendata &dat ) const {
            if( neighbor_oters.test( dat ) && neighbor_joins.test( dat ) && neighbor_flags.test( dat ) &&
                neighbor_flags_any.test( dat ) && predecessors.test( dat ) && correct_z_level.test( dat ) ) {
                return entries;
            } else {
                return else_entries;
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            const mapgen_value<nested_mapgen_id> *val = get_entries( dat ).pick( ccb::sim::random::bits(
                        dat.m.world() ), dat.m.world() );
            if( val == nullptr ) {
                return;
            }

            const nested_mapgen_id res = val->get( dat );
            if( res.is_empty() || res.is_null() ) {
                return;
            }
            const auto iter = nested_mapgens.find( res );
            if( iter == nested_mapgens.end() ) {
                debugmsg( "Unknown nested mapgen function id %s", res.str() );
                return;
            }

            const auto &ptr = iter->second.funcs().pick( ccb::sim::random::bits( dat.m.world() ) );
            if( ptr == nullptr ) {
                return;
            }

            ( *ptr )->nest( dat, tripoint_rel_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                                  z.get( dat.m.world() ) ), context );
        }
        bool check_depends_on_coords() const override {
            return true;
        }
        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z
                  ) const override {
            for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &p : entries ) {
                p.first.check( oter_name, parameters );
            }
            neighbor_joins.check( oter_name, parameters );

            std::unordered_map<point_rel_ms, nested_mapgen_id> nest_placement_coords;
            auto add_coords_from = [&]( const mapgen_value<nested_mapgen_id> &nest_id_val ) {
                for( const nested_mapgen_id &nest_id :
                     nest_id_val.all_possible_results( parameters ) ) {
                    if( nest_id.is_null() ) {
                        continue;
                    }
                    for( const point_rel_ms &p : nest_id->all_placement_coords() ) {
                        nest_placement_coords.emplace( p, nest_id );
                    }
                }
            };
            for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &p : entries ) {
                add_coords_from( p.first );
            }
            for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &p : else_entries ) {
                add_coords_from( p.first );
            }

            point max_relative;
            nested_mapgen_id offending_nest_x;
            nested_mapgen_id offending_nest_y;

            for( const std::pair<const point_rel_ms, nested_mapgen_id> &p : nest_placement_coords ) {
                if( p.first.x() > max_relative.x ) {
                    max_relative.x = p.first.x();
                    offending_nest_x = p.second;
                }
                if( p.first.y() > max_relative.y ) {
                    max_relative.y = p.first.y();
                    offending_nest_y = p.second;
                }
            }

            static constexpr int omt_size = SEEX * 2;
            point max = point( x.valmax % omt_size, y.valmax % omt_size ) + max_relative;

            if( max.x >= omt_size ) {
                debugmsg( "nest %s within %s can place something at x = %d, which is in a "
                          "different OMT from the smallest nest origin (%d, %d), and could lead to "
                          "an out of bounds placement",
                          offending_nest_x.str(), oter_name, x.valmax + max_relative.x, x.val,
                          y.val );
            }

            if( max.y >= omt_size ) {
                debugmsg( "nest %s within %s can place something at y = %d, which is in a "
                          "different OMT from the smallest nest origin (%d, %d), and could lead to "
                          "an out of bounds placement",
                          offending_nest_y.str(), oter_name, y.valmax + max_relative.y, x.val,
                          y.val );
            }
            if( z.val != z.valmax ) {
                debugmsg( "nest %s within %s defines a range for Z level placement, which isn't"
                          "permitted.  Range: %d - %d.",
                          offending_nest_x.str(), oter_name, z.val, z.valmax );
            }
        }
        ret_val<void> has_vehicle_collision( const mapgendata &dat,
                                             const tripoint_rel_ms &p ) const override {
            const weighted_dbl_or_var_list<mapgen_value<nested_mapgen_id>> &selected_entries =
                get_entries( dat );
            if( selected_entries.empty() ) {
                return ret_val<void>::make_success();
            }

            for( const auto &entry : selected_entries ) {
                nested_mapgen_id id = entry.first.get( dat );
                if( id.is_null() ) {
                    continue;
                }
                const auto iter = nested_mapgens.find( id );
                if( iter == nested_mapgens.end() ) {
                    return ret_val<void>::make_success();
                }
                for( const auto &nest : iter->second.funcs() ) {
                    const ret_val<void> collision = nest.first->has_vehicle_collision( dat, p );
                    if( !collision.success() ) {
                        return collision;
                    }
                }
            }
            return ret_val<void>::make_success();
        }
        bool collect_nested_ids( const mapgen_parameters &params,
                                 std::vector<nested_mapgen_id> &out ) const override {
            const auto append = [&]( const weighted_dbl_or_var_list<mapgen_value<nested_mapgen_id>> &list ) {
                for( const std::pair<mapgen_value<nested_mapgen_id>, dbl_or_var> &entry : list ) {
                    for( const nested_mapgen_id &nest_id : entry.first.all_possible_results( params ) ) {
                        out.push_back( nest_id );
                    }
                }
            };
            append( entries );
            append( else_entries );
            return true;
        }
};

} // namespace

namespace ccb::internal::mapgen_split
{

void load_nested_object( jmapgen_objects &objects, const JsonObject &jo,
                         const std::string &member_name, const std::string &context )
{
    if( member_name == "place_nested" ) {
        objects.load_objects<jmapgen_nested>( jo, member_name, context );
    }
}

void load_nested_palette( mapgen_palette &pal, const JsonObject &jo,
                          const std::string &member_name, const std::string &context )
{
    if( member_name == "nested" ) {
        pal.load_place_mapings<jmapgen_nested>( jo, member_name, pal.format_placings, context );
    }
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_nested(
    const std::vector<std::pair<nested_mapgen_id, int>> &choices )
{
    return make_shared_fast<jmapgen_nested>( choices );
}

bool for_each_nested_piece_id(
    const jmapgen_piece *piece, const mapgen_parameters &params,
    const std::function<bool( const nested_mapgen_id & )> &cb )
{
    std::vector<nested_mapgen_id> ids;
    if( !unwrap_constrained_piece( piece )->collect_nested_ids( params, ids ) ) {
        return false;
    }
    for( const nested_mapgen_id &nest_id : ids ) {
        if( !cb( nest_id ) ) {
            break;
        }
    }
    return true;
}

} // namespace ccb::internal::mapgen_split
