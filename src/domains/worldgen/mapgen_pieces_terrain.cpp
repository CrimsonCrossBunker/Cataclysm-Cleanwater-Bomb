#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/item_group.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/mapdata.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/trap.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"

static const furn_str_id furn_f_null( "f_null" );

namespace
{

template<typename PieceType>
class jmapgen_alternatively : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        std::vector<PieceType> alternatives;
        jmapgen_alternatively() = default;
        template<typename Id>
        explicit jmapgen_alternatively( const std::vector<std::pair<Id, int>> &choices ) {
            alternatives.reserve( choices.size() );
            cumulative_weights_.reserve( choices.size() );
            int total = 0;
            for( const auto &[id, weight] : choices ) {
                if( weight < 1 || weight > std::numeric_limits<int>::max() - total ) {
                    throw std::invalid_argument( "Mapgen tile choices exceed the native weight range" );
                }
                total += weight;
                alternatives.emplace_back( id );
                cumulative_weights_.push_back( total );
            }
        }
        mapgen_phase phase() const override {
            if( alternatives.empty() ) {
                return mapgen_phase::default_;
            }
            return alternatives[0].phase();
        }
        void check( const std::string &context, const mapgen_parameters &params,
                    const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z ) const override {
            if( alternatives.empty() ) {
                debugmsg( "zero alternatives in jmapgen_alternatively in %s", context );
            }
            for( const PieceType &piece : alternatives ) {
                piece.check( context, params, x, y, z );
            }
        }
        bool check_depends_on_coords() const override {
            return std::any_of( alternatives.begin(), alternatives.end(), []( const PieceType & p ) {
                return p.check_depends_on_coords();
            } );
        }
        void merge_parameters_into( mapgen_parameters &params,
                                    const std::string &outer_context ) const override {
            for( const PieceType &piece : alternatives ) {
                piece.merge_parameters_into( params, outer_context );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            if( !cumulative_weights_.empty() ) {
                const int slot = ccb::sim::random::range( dat.m.world(),  0, cumulative_weights_.back() - 1 );
                const auto selected = std::upper_bound( cumulative_weights_.begin(),
                                                        cumulative_weights_.end(), slot );
                alternatives[std::distance( cumulative_weights_.begin(), selected )].apply(
                    dat, x, y, z, context );
            } else if( const auto chosen = random_entry_opt( dat.m.world(),  alternatives ) ) {
                chosen->get().apply( dat, x, y, z, context );
            }
        }

    private:
        std::vector<int> cumulative_weights_;
};

/**
 * Place a trap.
 * "trap": id of the trap.
 */
class jmapgen_trap : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        mapgen_value<trap_id> id;

        jmapgen_trap( const JsonObject &jsi, std::string_view/*context*/ ) :
            jmapgen_trap( jsi.get_member( "trap" ) ) {}
        explicit jmapgen_trap( const JsonValue &fid ) : id( fid ) {}

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            trap_id chosen_id = id.get( dat );
            if( chosen_id.id().is_null() ) {
                return;
            }
            const tripoint_bub_ms actual_loc{ x.get( dat.m.world() ), y.get( dat.m.world() ), dat.zlevel() + z.get( dat.m.world() ) };
            dat.m.trap_set( actual_loc, chosen_id );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

/**
 * Place a furniture.
 * "furn": id of the furniture.
 */
class jmapgen_furniture : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        mapgen_value<furn_id> id;
        jmapgen_furniture( const JsonObject &jsi, std::string_view/*context*/ ) :
            jmapgen_furniture( jsi.get_member( "furn" ) ) {}
        explicit jmapgen_furniture( const JsonValue &fid ) : id( fid ) {}
        explicit jmapgen_furniture( const furn_str_id &fid ) : id( fid.str() ) {}
        mapgen_phase phase() const override {
            return mapgen_phase::furniture;
        }
        bool is_furniture_effectively_nop( const mapgen_parameters &params ) const override {
            for( const furn_str_id &fid : id.all_possible_results( params ) ) {
                if( !fid.is_null() && fid != furn_f_null ) {
                    return false;
                }
            }
            return true;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            const furn_id &chosen_id = id.get( dat );
            if( chosen_id.id().is_null() ) {
                return;
            }
            const tripoint_bub_ms p( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            if( dat.has_flag( jmapgen_flags::skip_on_open_air ) &&
                ccb::domains::maps::is_open_air( dat.m,  p ) ) {
                return;
            }
            if( !dat.m.furn_set( p, chosen_id ) ) {
                debugmsg( "Problem setting furniture in %s", context );
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

/**
 * Place terrain.
 * "ter": id of the terrain.
 */
class jmapgen_terrain : public jmapgen_piece_with_has_vehicle_collision
{
    private:
        enum apply_action {
            act_unknown, act_ignore, act_dismantle, act_erase
        };
    public:
        mapgen_value<ter_str_id> id;
        jmapgen_terrain( const JsonObject &jsi, std::string_view/*context*/ ) :
            jmapgen_terrain( jsi.get_member( "ter" ) ) {}
        explicit jmapgen_terrain( const JsonValue &tid ) : id( mapgen_value<ter_str_id>( tid ) ) {}
        explicit jmapgen_terrain( const ter_str_id &tid ) : id( tid ) {}

        bool is_nop() const override {
            return id.is_null();
        }
        bool is_terrain_piece() const override {
            return true;
        }
        void collect_terrain_ids( const mapgen_parameters &params,
                                  std::set<ter_str_id> &out ) const override {
            for( const ter_str_id &tid : id.all_possible_results( params ) ) {
                if( !tid.is_null() && tid != ccb::internal::mapgen_split::ter_t_null ) {
                    out.insert( tid );
                }
            }
        }
        mapgen_phase phase() const override {
            return mapgen_phase::terrain;
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            const ter_id &chosen_id = id.get( dat ).id();
            if( chosen_id.id().is_null() ) {
                return;
            }
            tripoint_bub_ms p( x.get( dat.m.world() ), y.get( dat.m.world() ),
                               dat.zlevel() + z.get( dat.m.world() ) );

            const ter_id &terrain_here = dat.m.ter( p );
            const ter_t &chosen_ter = *chosen_id;
            const bool is_wall = chosen_ter.has_flag( ter_furn_flag::TFLAG_WALL );
            const bool place_item = chosen_ter.has_flag( ter_furn_flag::TFLAG_PLACE_ITEM );
            const bool is_boring_wall = is_wall && !place_item;

            apply_action act_furn = apply_action::act_unknown;
            apply_action act_trap = apply_action::act_unknown;
            apply_action act_item = apply_action::act_unknown;

            // Keep in sync with flags_clear_furniture() used by the static overlap check
            if( dat.has_flag( jmapgen_flags::allow_terrain_under_other_data ) ) {
                act_furn = apply_action::act_ignore;
                act_trap = apply_action::act_ignore;
                act_item = apply_action::act_ignore;
            } else if( dat.has_flag( jmapgen_flags::dismantle_all_before_placing_terrain ) ) {
                act_furn = apply_action::act_dismantle;
                act_trap = apply_action::act_dismantle;
                act_item = apply_action::act_ignore;
            } else if( dat.has_flag( jmapgen_flags::erase_all_before_placing_terrain ) ) {
                act_furn = apply_action::act_erase;
                act_trap = apply_action::act_erase;
                act_item = apply_action::act_erase;
            }

            if( dat.has_flag( jmapgen_flags::allow_terrain_under_furniture ) ) {
                act_furn = apply_action::act_ignore;
            } else if( dat.has_flag( jmapgen_flags::dismantle_furniture_before_placing_terrain ) ) {
                act_furn = apply_action::act_dismantle;
            } else if( dat.has_flag( jmapgen_flags::erase_furniture_before_placing_terrain ) ) {
                act_furn = apply_action::act_erase;
            }
            if( dat.has_flag( jmapgen_flags::allow_terrain_under_trap ) ) {
                act_trap = apply_action::act_ignore;
            } else if( dat.has_flag( jmapgen_flags::dismantle_trap_before_placing_terrain ) ) {
                act_trap = apply_action::act_dismantle;
            } else if( dat.has_flag( jmapgen_flags::erase_trap_before_placing_terrain ) ) {
                act_trap = apply_action::act_erase;
            }
            if( dat.has_flag( jmapgen_flags::allow_terrain_under_items ) ) {
                act_item = apply_action::act_ignore;
            } else if( dat.has_flag( jmapgen_flags::erase_items_before_placing_terrain ) ) {
                act_item = apply_action::act_erase;
            }

            if( act_item == apply_action::act_erase &&
                ( act_furn == apply_action::act_dismantle || act_trap == apply_action::act_dismantle ) ) {
                debugmsg( "In %s on %s, the mapgen is configured to dismantle preexisting furniture "
                          "and/or traps, but will also erase preexisting items.  This is probably a "
                          "mistake, as any dismantle outputs will not be preserved.",
                          context, dat.terrain_type().id().str() );
            }

            if( is_boring_wall || act_furn == apply_action::act_erase ) {
                dat.m.furn_clear( p );
                ccb::domains::maps::delete_signage( dat.m,  p );
            } else if( act_furn == apply_action::act_dismantle ) {
                int max_recurse = 10;
                std::string initial_furn = dat.m.furn( p ) != furn_str_id::NULL_ID() ? dat.m.furn(
                                               p ).id().str() : "";
                while( dat.m.has_furn( p ) && --max_recurse > 0 ) {
                    const furn_t &f = dat.m.furn( p ).obj();
                    if( f.deconstruct ) {
                        if( f.deconstruct->furn_set.str().empty() ) {
                            dat.m.furn_clear( p );
                        } else {
                            dat.m.furn_set( p, f.deconstruct->furn_set );
                        }
                        dat.m.spawn_items( p, item_group::items_from( f.deconstruct->drop_group,
                                           calendar::now( dat.m.world() ), spawn_flags::none, dat.m.world() ) );
                    } else {
                        const std::optional<map_furn_bash_info> &furn_bash = f.bash;
                        if( furn_bash ) {
                            if( furn_bash->furn_set.str().empty() ) {
                                dat.m.furn_clear( p );
                            } else {
                                dat.m.furn_set( p, furn_bash->furn_set );
                            }
                            ccb::domains::maps::drop_bash_results( dat.m,  f, p );
                        } else {
                            break;
                        }
                    }
                }
                if( max_recurse <= 0 ) {
                    dat.m.furn_clear( p );
                    debugmsg( "In %s on %s, the mapgen failed to arrive at an empty tile after "
                              "dismantling preexisting furniture %s at %s 10 times in succession.",
                              context, dat.terrain_type().id().str(), initial_furn, p.to_string() );
                }
                ccb::domains::maps::delete_signage( dat.m,  p );
            }

            if( is_boring_wall || act_trap == apply_action::act_erase ) {
                dat.m.remove_trap( p );
            } else if( act_trap == apply_action::act_dismantle ) {
                dat.m.tr_at( p ).on_disarmed( dat.m, p );
            }

            if( is_boring_wall || act_item == apply_action::act_erase ) {
                dat.m.i_clear( p );
            }

            if( chosen_id != terrain_here ) {
                std::string error;
                trap_str_id trap_here = dat.m.tr_at( p ).id;
                if( act_furn != apply_action::act_ignore && dat.m.furn( p ) != furn_str_id::NULL_ID() ) {
                    // NOLINTNEXTLINE(cata-translate-string-literal)
                    error = string_format( "furniture was %s", dat.m.furn( p ).id().str() );
                } else if( act_trap != apply_action::act_ignore && !trap_here.is_null() &&
                           trap_here.id() != terrain_here->trap ) {
                    // NOLINTNEXTLINE(cata-translate-string-literal)
                    error = string_format( "trap %s existed", trap_here.str() );
                } else if( act_item != apply_action::act_ignore && !dat.m.i_at( p ).empty() ) {
                    // NOLINTNEXTLINE(cata-translate-string-literal)
                    error = string_format( "item %s existed",
                                           dat.m.i_at( p ).begin()->typeId().str() );
                }
                if( !error.empty() ) {
                    debugmsg( "In %s on %s, setting terrain to %s (from %s) at %s when %s.  "
                              "Resolve this either by removing the terrain from this mapgen, "
                              "adding suitable removal commands to the mapgen, or by adding an "
                              "appropriate clearing flag to the innermost layered mapgen.  "
                              "Consult the \"mapgen flags\" section in MAPGEN.md for options.",
                              context, dat.terrain_type().id().str(), chosen_id.id().str(),
                              terrain_here.id().str(), p.to_string(), error );
                }
            }
            dat.m.delete_graffiti( p );
            dat.m.ter_set( p, chosen_id );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

/**
 * Run a transformation.
 * "transform": id of the ter_furn_transform to run.
 */
class jmapgen_ter_furn_transform : public jmapgen_piece
{
    public:
        mapgen_value<ter_furn_transform_id> id;
        jmapgen_ter_furn_transform( const JsonObject &jsi, std::string_view/*context*/ ) :
            id( jsi.get_member( "transform" ) ) {}

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            ter_furn_transform_id chosen_id = id.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            for( int ix = x.val; ix <= x.valmax; ix++ ) {
                for( int iy = y.val; iy <= y.valmax; iy++ ) {
                    chosen_id->transform( dat.m, tripoint_bub_ms( ix, iy, dat.zlevel() + z.get( dat.m.world() ) ) );
                }
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

/**
 * Calls @ref map::make_rubble to create rubble and destroy the existing terrain/furniture.
 */
class jmapgen_make_rubble : public jmapgen_piece
{
    public:
        bool is_rubble_piece() const override {
            return true;
        }
        mapgen_value<furn_id> rubble_type =
            mapgen_value<furn_id>( ccb::internal::mapgen_split::furn_f_rubble );
        bool items = false;
        mapgen_value<ter_id> floor_type =
            mapgen_value<ter_id>( ccb::internal::mapgen_split::ter_t_dirt );
        bool overwrite = false;
        jmapgen_make_rubble( const JsonObject &jsi, std::string_view/*context*/ ) {
            if( jsi.has_member( "rubble_type" ) ) {
                rubble_type = mapgen_value<furn_id>( jsi.get_member( "rubble_type" ) );
            }
            jsi.read( "items", items );
            if( jsi.has_member( "floor_type" ) ) {
                floor_type = mapgen_value<ter_id>( jsi.get_member( "floor_type" ) );
            }
            jsi.read( "overwrite", overwrite );
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const furn_id &chosen_rubble_type = rubble_type.get( dat );
            ter_id chosen_floor_type = floor_type.get( dat );
            if( chosen_rubble_type.id().is_null() ) {
                return;
            }
            if( chosen_floor_type.id().is_null() ) {
                debugmsg( "null floor type when making rubble" );
                chosen_floor_type = ccb::internal::mapgen_split::ter_t_dirt;
            }
            dat.m.make_rubble( tripoint_bub_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                                dat.zlevel() + z.get( dat.m.world() ) ),
                               chosen_rubble_type, items, chosen_floor_type, overwrite );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            rubble_type.check( oter_name, parameters );
            floor_type.check( oter_name, parameters );
        }
};

template<typename PieceType>
void load_place_mapings_alternatively(
    const JsonValue &value, mapgen_palette::placing_map::mapped_type &vect,
    const std::string &context )
{
    if( !value.test_array() ) {
        ccb::internal::mapgen_split::load_place_mapings_string<PieceType>( value, vect, context );
    } else {
        auto alter = make_shared_fast<jmapgen_alternatively<PieceType>>();
        for( const JsonValue entry : value.get_array() ) {
            if( entry.test_string() ) {
                try {
                    alter->alternatives.emplace_back( entry );
                } catch( const std::runtime_error &err ) {
                    entry.throw_error( err.what() );
                }
            } else if( entry.test_object() ) {
                JsonObject jsi = entry.get_object();
                alter->alternatives.emplace_back( jsi, context );
            } else if( entry.test_array() ) {
                JsonArray piece_and_count_jarr = entry.get_array();
                if( piece_and_count_jarr.size() != 2 ) {
                    piece_and_count_jarr.throw_error( "Array must have exactly two entries: the object, then the count." );
                }

                if( piece_and_count_jarr.test_string() || piece_and_count_jarr.test_object() ) {
                    try {
                        alter->alternatives.emplace_back( piece_and_count_jarr.next_value() );
                    } catch( const std::runtime_error &err ) {
                        piece_and_count_jarr.throw_error( err.what() );
                    }
                } else {
                    piece_and_count_jarr.throw_error( "First entry must be a string or object." );
                }

                if( piece_and_count_jarr.test_int() ) {
                    int repeat = std::max( 0, piece_and_count_jarr.next_int() - 1 );
                    PieceType piece_to_repeat = alter->alternatives.back();
                    for( int i = 0; i < repeat; i++ ) {
                        alter->alternatives.emplace_back( piece_to_repeat );
                    }
                } else {
                    piece_and_count_jarr.throw_error( "Second entry must be an integer." );
                }
            }
        }
        vect.push_back( alter );
    }
}

} // namespace

namespace ccb::internal::mapgen_split
{

template<>
void load_place_mapings<jmapgen_trap>(
    const JsonValue &value, mapgen_palette::placing_map::mapped_type &vect,
    const std::string &context )
{
    load_place_mapings_alternatively<jmapgen_trap>( value, vect, context );
}

template<>
void load_place_mapings<jmapgen_furniture>( const JsonValue &value,
        mapgen_palette::placing_map::mapped_type &vect, const std::string &context )
{
    load_place_mapings_alternatively<jmapgen_furniture>( value, vect, context );
}

template<>
void load_place_mapings<jmapgen_terrain>( const JsonValue &value,
        mapgen_palette::placing_map::mapped_type &vect, const std::string &context )
{
    load_place_mapings_alternatively<jmapgen_terrain>( value, vect, context );
}

void load_terrain_object( jmapgen_objects &objects, const JsonObject &jo,
                          const std::string &member_name, const std::string &context )
{
    if( member_name == "place_traps" ) {
        objects.load_objects<jmapgen_trap>( jo, member_name, context );
    } else if( member_name == "place_furniture" ) {
        objects.load_objects<jmapgen_furniture>( jo, member_name, context );
    } else if( member_name == "place_terrain" ) {
        objects.load_objects<jmapgen_terrain>( jo, member_name, context );
    } else if( member_name == "place_rubble" ) {
        objects.load_objects<jmapgen_make_rubble>( jo, member_name, context );
    } else if( member_name == "place_ter_furn_transforms" ) {
        objects.load_objects<jmapgen_ter_furn_transform>( jo, member_name, context );
    }
}

void load_terrain_palette( mapgen_palette &pal, const JsonObject &jo,
                           const std::string &member_name, const std::string &context )
{
    if( member_name == "terrain" ) {
        pal.load_place_mapings<jmapgen_terrain>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "furniture" ) {
        pal.load_place_mapings<jmapgen_furniture>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "traps" ) {
        pal.load_place_mapings<jmapgen_trap>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "rubble" ) {
        pal.load_place_mapings<jmapgen_make_rubble>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "ter_furn_transforms" ) {
        pal.load_place_mapings<jmapgen_ter_furn_transform>(
            jo, member_name, pal.format_placings, context );
    }
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_terrain( const ter_str_id &id )
{
    return make_shared_fast<jmapgen_terrain>( id );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_terrain_choices(
    const std::vector<std::pair<ter_str_id, int>> &choices )
{
    return make_shared_fast<jmapgen_alternatively<jmapgen_terrain>>( choices );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_furniture( const furn_str_id &id )
{
    return make_shared_fast<jmapgen_furniture>( id );
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_furniture_choices(
    const std::vector<std::pair<furn_str_id, int>> &choices )
{
    return make_shared_fast<jmapgen_alternatively<jmapgen_furniture>>( choices );
}

std::set<ter_str_id> get_jmapgen_terrain_ids( const jmapgen_piece *piece,
        const mapgen_parameters &params )
{
    std::set<ter_str_id> result;
    if( piece->is_nop() ) {
        return result;
    }
    unwrap_constrained_piece( piece )->collect_terrain_ids( params, result );
    return result;
}

bool is_jmapgen_terrain_effectively_nop( const jmapgen_piece *piece,
        const mapgen_parameters &params )
{
    if( piece->is_nop() ) {
        return true;
    }
    const std::set<ter_str_id> ids = get_jmapgen_terrain_ids( piece, params );
    if( !ids.empty() ) {
        return false;
    }
    return !unwrap_constrained_piece( piece )->is_terrain_piece();
}

bool is_jmapgen_furniture_effectively_nop( const jmapgen_piece *piece,
        const mapgen_parameters &params )
{
    if( piece->is_nop() ) {
        return true;
    }
    return unwrap_constrained_piece( piece )->is_furniture_effectively_nop( params );
}

bool is_jmapgen_rubble_piece( const jmapgen_piece *piece )
{
    return unwrap_constrained_piece( piece )->is_rubble_piece();
}

} // namespace ccb::internal::mapgen_split
