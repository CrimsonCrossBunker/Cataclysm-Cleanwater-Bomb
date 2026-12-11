#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_INTERNAL_H
#define CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_INTERNAL_H

#include <algorithm> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/cata_variant.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/worldgen/mapgen.h" // IWYU pragma: export
#include "domains/worldgen/mapgen_parameter.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/worldgen/mapgen_primitives.h" // IWYU pragma: export
#include "domains/systems/mapgendata.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/weighted_list.h" // IWYU pragma: export

namespace ccb::internal::mapgen_split
{

extern const furn_str_id furn_f_console;
extern const furn_str_id furn_f_rubble;
extern const itype_id itype_avgas;
extern const itype_id itype_diesel;
extern const itype_id itype_gasoline;
extern const itype_id itype_jp8;
extern const ter_str_id ter_t_dirt;
extern const ter_str_id ter_t_grass;
extern const ter_str_id ter_t_null;

extern std::unordered_map<std::string, tripoint_abs_ms> queued_points;

namespace mapgen_defer
{
extern std::string member;
extern std::string message;
extern bool defer;
extern JsonObject jsi;
} // namespace mapgen_defer

void set_mapgen_defer( const JsonObject &jsi, const std::string &member,
                       const std::string &message );

struct cached_sibling_coords {
    std::set<point_rel_ms> terrain;
    std::set<point_rel_ms> furniture;
    int ter_min_x = 0;
    int ter_max_x = 0;
    int ter_min_y = 0;
    int ter_max_y = 0;
    int furn_min_x = 0;
    int furn_max_x = 0;
    int furn_min_y = 0;
    int furn_max_y = 0;
};

struct mapgen_check_cache {
    std::unordered_map<const mapgen_function_json_nested *, terrain_coord_map> nest_terrain_cache;
    std::unordered_map<const mapgen_function_json_nested *, cached_sibling_coords>
    sibling_coords_cache;
};

struct phase_comparator {
    mapgen_phase get_phase( mapgen_phase p ) const {
        return p;
    }

    mapgen_phase get_phase( const jmapgen_setmap &s ) const {
        return s.phase();
    }

    template<typename PiecePtr>
    mapgen_phase get_phase( const std::pair<jmapgen_place, PiecePtr> &p ) const {
        return p.second->phase();
    }

    template<typename T, typename U>
    bool operator()( const T &l, const U &r ) const {
        return get_phase( l ) < get_phase( r );
    }
};

inline const phase_comparator compare_phases{};

bool common_check_bounds( const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                          const point_rel_ms &mapgensize, const JsonObject &jso );

void for_each_setmap_point( const jmapgen_setmap &sm,
                            const std::function<void( const point_rel_ms & )> &callback );

ret_val<void> apply_mapgen_in_phases(
    const mapgendata &md, const std::vector<jmapgen_setmap> &setmap_points,
    const jmapgen_objects &objects, const tripoint_rel_ms &offset, const std::string &context,
    bool verify = false );

template<typename T>
inline bool is_null_helper( const string_id<T> &id )
{
    return id.is_null();
}

template<typename T>
inline bool is_null_helper( const int_id<T> &id )
{
    return id.id().is_null();
}

inline bool is_null_helper( std::string_view )
{
    return false;
}

template<typename T>
struct make_null_helper;

template<>
struct make_null_helper<std::string> {
    std::string operator()() const {
        return {};
    }
};

template<typename T>
struct make_null_helper<string_id<T>> {
    string_id<T> operator()() const {
        return string_id<T>::NULL_ID();
    }
};

template<typename T>
struct make_null_helper<int_id<T>> {
    int_id<T> operator()() const {
        return string_id<T>::NULL_ID().id();
    }
};

template<typename T>
inline string_id<T> to_string_id_helper( const string_id<T> &id )
{
    return id;
}

template<typename T>
inline string_id<T> to_string_id_helper( const int_id<T> &id )
{
    return id.id();
}

inline std::string to_string_id_helper( const std::string &s )
{
    return s;
}

template<typename T>
inline bool is_valid_helper( const string_id<T> &id )
{
    return id.is_valid();
}

bool is_valid_helper( const faction_id &id );

template<typename T>
inline bool is_valid_helper( const int_id<T> & )
{
    return true;
}

inline bool is_valid_helper( std::string_view )
{
    return true;
}

template<typename Value>
class jmapgen_constrained : public jmapgen_piece
{
    public:
        jmapgen_constrained( shared_ptr_fast<const jmapgen_piece> und,
                             const std::vector<mapgen_constraint<Value>> &cons )
            : underlying_piece( std::move( und ) )
            , constraints( cons )
        {}

        shared_ptr_fast<const jmapgen_piece> underlying_piece;
        std::vector<mapgen_constraint<Value>> constraints;

        const jmapgen_piece *unwrap_constrained() const override {
            return underlying_piece ? underlying_piece->unwrap_constrained() : this;
        }

        mapgen_phase phase() const override {
            return underlying_piece->phase();
        }
        void check( const std::string &context, const mapgen_parameters &params,
                    const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z ) const override {
            underlying_piece->check( context, params, x, y, z );
        }
        bool check_depends_on_coords() const override {
            return underlying_piece->check_depends_on_coords();
        }
        void merge_parameters_into( mapgen_parameters &params, const std::string &outer_context
                                  ) const override {
            underlying_piece->merge_parameters_into( params, outer_context );
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            for( const mapgen_constraint<Value> &constraint : constraints ) {
                Value param_value = dat.get_arg<Value>( constraint.parameter_name );
                if( param_value != constraint.value ) {
                    return;
                }
            }
            underlying_piece->apply( dat, x, y, z, context );
        }
};

const jmapgen_piece *unwrap_constrained_piece( const jmapgen_piece *piece );

template<typename PieceType>
inline void load_place_mapings( const JsonObject &jobj,
                                mapgen_palette::placing_map::mapped_type &vect,
                                const std::string &context )
{
    vect.push_back( make_shared_fast<PieceType>( jobj, context ) );
}

template<typename PieceType>
inline void load_place_mapings( const JsonValue &value,
                                mapgen_palette::placing_map::mapped_type &vect,
                                const std::string &context )
{
    if( value.test_object() ) {
        load_place_mapings<PieceType>( value.get_object(), vect, context );
    } else {
        for( JsonObject jo : value.get_array() ) {
            load_place_mapings<PieceType>( jo, vect, context );
        }
    }
}

template<typename PieceType>
inline void load_place_mapings_string(
    const JsonValue &value, mapgen_palette::placing_map::mapped_type &vect,
    const std::string &context )
{
    if( value.test_string() || value.test_object() ) {
        try {
            vect.push_back( make_shared_fast<PieceType>( value ) );
        } catch( const std::runtime_error &err ) {
            value.throw_error( err.what() );
        }
    } else {
        for( const JsonValue entry : value.get_array() ) {
            if( entry.test_string() ) {
                try {
                    vect.push_back( make_shared_fast<PieceType>( entry ) );
                } catch( const std::runtime_error &err ) {
                    entry.throw_error( err.what() );
                }
            } else {
                load_place_mapings<PieceType>( entry.get_object(), vect, context );
            }
        }
    }
}

// Piece loaders & factories across mapgen_pieces_*.cpp
void load_terrain_object( jmapgen_objects &objects, const JsonObject &jo,
                          const std::string &member_name, const std::string &context );
void load_terrain_palette( mapgen_palette &pal, const JsonObject &jo,
                           const std::string &member_name, const std::string &context );

void load_item_object( jmapgen_objects &objects, const JsonObject &jo,
                       const std::string &member_name, const std::string &context );
void load_item_palette( mapgen_palette &pal, const JsonObject &jo,
                        const std::string &member_name, const std::string &context );

void load_spawn_object( jmapgen_objects &objects, const JsonObject &jo,
                        const std::string &member_name, const std::string &context );
void load_spawn_palette( mapgen_palette &pal, const JsonObject &jo,
                         const std::string &member_name, const std::string &context );

void load_prop_object( jmapgen_objects &objects, const JsonObject &jo,
                       const std::string &member_name, const std::string &context );
void load_prop_palette( mapgen_palette &pal, const JsonObject &jo,
                        const std::string &member_name, const std::string &context );

void load_nested_object( jmapgen_objects &objects, const JsonObject &jo,
                         const std::string &member_name, const std::string &context );
void load_nested_palette( mapgen_palette &pal, const JsonObject &jo,
                          const std::string &member_name, const std::string &context );

std::vector<palette_id> get_all_palette_ids();

shared_ptr_fast<const jmapgen_piece> make_jmapgen_terrain( const ter_str_id &id );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_terrain_choices(
    const std::vector<std::pair<ter_str_id, int>> &choices );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_furniture( const furn_str_id &id );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_furniture_choices(
    const std::vector<std::pair<furn_str_id, int>> &choices );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_monster_group(
    const mongroup_id &group, const jmapgen_int &pack_size, bool one_or_none,
    bool mission_target, const std::optional<translation> &name );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_monster(
    const mtype_id &monster, const jmapgen_int &chance, bool one_or_none );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_npc(
    const npc_template_id &id, bool mission_target, const std::string &unique_id );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_remove_npcs(
    const npc_template_id &id, const std::string &unique_id );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_faction( const faction_id &owner );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_item_group(
    const item_group_id &group, const jmapgen_int &chance );
shared_ptr_fast<const jmapgen_piece> make_jmapgen_nested(
    const std::vector<std::pair<nested_mapgen_id, int>> &choices );

std::set<ter_str_id> get_jmapgen_terrain_ids( const jmapgen_piece *piece,
        const mapgen_parameters &params );
bool is_jmapgen_terrain_effectively_nop( const jmapgen_piece *piece,
        const mapgen_parameters &params );
bool is_jmapgen_furniture_effectively_nop( const jmapgen_piece *piece,
        const mapgen_parameters &params );
bool is_jmapgen_rubble_piece( const jmapgen_piece *piece );
bool is_jmapgen_vehicle_piece( const jmapgen_piece *piece );
bool for_each_nested_piece_id(
    const jmapgen_piece *piece, const mapgen_parameters &params,
    const std::function<bool( const nested_mapgen_id & )> &cb );

} // namespace ccb::internal::mapgen_split

// Mapgen often uses various id values.  Usually these are specified verbatim
// as strings, but they can also be parameterized.  This class encapsulates
// such a value.  It records how the value was specified so that it can be
// calculated later based on the parameters chosen for a particular instance of
// the mapgen.
template<typename Id>
class mapgen_value
{
    public:
        using StringId = to_string_id_t<Id>;
        struct void_;

        using Id_unless_string =
            std::conditional_t<std::is_same_v<Id, std::string>, void_, Id>;

        enum class source_kind { null_src, id_src, param_src, distribution_src, switch_src };

        struct value_source {
            virtual ~value_source() = default;
            virtual source_kind kind() const = 0;
            virtual Id get( const mapgendata & ) const = 0;
            virtual void check( const std::string &/*oter_name*/, const mapgen_parameters &
                              ) const {};
            virtual void check_consistent_with(
                const value_source &, const std::string &context ) const = 0;
            virtual std::vector<StringId> all_possible_results(
                const mapgen_parameters & ) const = 0;
            virtual const std::string *get_name_if_parameter() const {
                return nullptr;
            }
        };

        struct null_source : value_source {
            source_kind kind() const override { return source_kind::null_src; }

            Id get( const mapgendata & ) const override {
                return ccb::internal::mapgen_split::make_null_helper<Id> {}();
            }

            void check_consistent_with(
                const value_source &o, const std::string &context ) const override {
                if( o.kind() == source_kind::null_src ) {
                    // OK
                } else {
                    debugmsg( "inconsistent default types for %s", context );
                }
            }

            std::vector<StringId> all_possible_results( const mapgen_parameters & ) const override {
                return { ccb::internal::mapgen_split::make_null_helper<StringId>{}() };
            }
        };

        struct id_source : value_source {
            Id id;

            source_kind kind() const override { return source_kind::id_src; }

            explicit id_source( const std::string &s ) :
                id( s ) {
            }

            explicit id_source( const Id_unless_string &s ) :
                id( s ) {
            }

            Id get( const mapgendata & ) const override {
                return id;
            }

            void check( const std::string &context, const mapgen_parameters & ) const override {
                if( !ccb::internal::mapgen_split::is_valid_helper( id ) ) {
                    debugmsg( "mapgen '%s' uses invalid entry '%s'",
                              context, cata_variant( id ).get_string() );
                }
            }

            void check_consistent_with(
                const value_source &o, const std::string &context ) const override {
                if( o.kind() == source_kind::id_src ) {
                    const id_source *other = static_cast<const id_source *>( &o );
                    if( id != other->id ) {
                        debugmsg( "inconsistent default values for %s (%s vs %s)",
                                  context, cata_variant( id ).get_string(),
                                  cata_variant( other->id ).get_string() );
                    }
                } else {
                    debugmsg( "inconsistent default types for %s", context );
                }
            }

            std::vector<StringId> all_possible_results( const mapgen_parameters & ) const override {
                return { ccb::internal::mapgen_split::to_string_id_helper( id ) };
            }
        };

        struct param_source : value_source {
            std::string param_name;
            std::optional<StringId> fallback;

            source_kind kind() const override { return source_kind::param_src; }

            explicit param_source( const JsonObject &jo )
                : param_name( jo.get_string( "param" ) ) {
                jo.read( "fallback", fallback, false );
            }

            Id get( const mapgendata &dat ) const override {
                if( fallback ) {
                    return Id( dat.get_arg_or<StringId>( param_name, *fallback ) );
                } else {
                    return Id( dat.get_arg<StringId>( param_name ) );
                }
            }

            void check( const std::string &context, const mapgen_parameters &parameters
                      ) const override {
                auto param_it = parameters.map.find( param_name );
                if( param_it == parameters.map.end() ) {
                    debugmsg( "mapgen '%s' uses undefined parameter '%s'", context, param_name );
                } else {
                    const mapgen_parameter &param = param_it->second;
                    constexpr cata_variant_type req_type = cata_variant_type_for<StringId>();
                    cata_variant_type param_type = param.type();
                    if( param_type != req_type && req_type != cata_variant_type::string ) {
                        debugmsg( "mapgen '%s' uses parameter '%s' of type '%s' in a context "
                                  "expecting type '%s'", context, param_name,
                                  io::enum_to_string( param_type ),
                                  io::enum_to_string( req_type ) );
                    }
                    if( param.scope() == mapgen_parameter_scope::overmap_special && !fallback ) {
                        debugmsg( "mapgen '%s' uses parameter '%s' of map_special scope without a "
                                  "fallback.  Such parameters must provide a fallback to allow "
                                  "for changes to overmap_special definitions", context,
                                  param_name );
                    }
                }
            }

            void check_consistent_with(
                const value_source &o, const std::string &context ) const override {
                if( o.kind() == source_kind::param_src ) {
                    const param_source *other = static_cast<const param_source *>( &o );
                    if( param_name != other->param_name ) {
                        debugmsg( "inconsistent default values for %s (%s vs %s)",
                                  context, param_name, other->param_name );
                    }
                } else {
                    debugmsg( "inconsistent default types for %s", context );
                }
            }

            std::vector<StringId> all_possible_results(
                const mapgen_parameters &params ) const override {
                auto param_it = params.map.find( param_name );
                if( param_it == params.map.end() ) {
                    return {};
                } else {
                    const mapgen_parameter &param = param_it->second;
                    std::vector<StringId> result;
                    for( const std::string &s : param.all_possible_values( params ) ) {
                        result.emplace_back( s );
                    }
                    return result;
                }
            }

            const std::string *get_name_if_parameter() const override {
                return &param_name;
            }
        };

        struct distribution_source : value_source {
            weighted_int_list<StringId> list;

            source_kind kind() const override { return source_kind::distribution_src; }

            explicit distribution_source( const JsonObject &jo ) {
                list.deserialize( jo.get_member( "distribution" ) );
            }

            Id get( const mapgendata &dat ) const override {
                return *list.pick( ccb::sim::random::bits( dat.m.world() ) );
            }

            void check( const std::string &context, const mapgen_parameters & ) const override {
                for( const std::pair<StringId, int> &wo : list ) {
                    if( !ccb::internal::mapgen_split::is_valid_helper( wo.first ) ) {
                        debugmsg( "mapgen '%s' uses invalid entry '%s' in weighted list",
                                  context, cata_variant( wo.first ).get_string() );
                    }
                }
            }

            void check_consistent_with(
                const value_source &o, const std::string &context ) const override {
                if( o.kind() == source_kind::distribution_src ) {
                    const distribution_source *other =
                        static_cast<const distribution_source *>( &o );
                    if( list != other->list ) {
                        const std::string my_list = list.to_debug_string();
                        const std::string other_list = other->list.to_debug_string();
                        debugmsg( "inconsistent default value distributions for %s (%s vs %s)",
                                  context, my_list, other_list );
                    }
                } else {
                    debugmsg( "inconsistent default types for %s", context );
                }
            }

            std::vector<StringId> all_possible_results( const mapgen_parameters & ) const override {
                std::vector<StringId> result;
                for( const std::pair<StringId, int> &wo : list ) {
                    result.push_back( wo.first );
                }
                return result;
            }
        };

        struct switch_source : value_source {
            std::unique_ptr<mapgen_value<std::string>> on;
            std::unordered_map<std::string, StringId> cases;

            source_kind kind() const override { return source_kind::switch_src; }

            explicit switch_source( const JsonObject &jo )
                : on( std::make_unique<mapgen_value<std::string>>( jo.get_object( "switch" ) ) ) {
                jo.read( "cases", cases, true );
            }

            Id get( const mapgendata &dat ) const override {
                std::string based_on = on->get( dat );
                auto it = cases.find( based_on );
                if( it == cases.end() ) {
                    debugmsg( "switch does not handle case %s", based_on );
                    return ccb::internal::mapgen_split::make_null_helper<Id> {}();
                }
                return Id( it->second );
            }

            void check( const std::string &context, const mapgen_parameters &params
                      ) const override {
                on->check( context, params );
                for( const std::pair<const std::string, StringId> &p : cases ) {
                    if( !ccb::internal::mapgen_split::is_valid_helper( p.second ) ) {
                        debugmsg( "mapgen '%s' uses invalid entry '%s' in switch",
                                  context, cata_variant( p.second ).get_string() );
                    }
                }
                std::vector<std::string> possible_values = on->all_possible_results( params );
                for( const std::string &value : possible_values ) {
                    if( !cases.count( value ) ) {
                        debugmsg( "mapgen '%s' has switch which does not account for potential "
                                  "case '%s' of the switched-on value", context, value );
                    }
                }
            }

            void check_consistent_with(
                const value_source &o, const std::string &context ) const override {
                if( o.kind() == source_kind::switch_src ) {
                    const switch_source *other = static_cast<const switch_source *>( &o );
                    on->check_consistent_with( *other->on, context );
                    if( cases != other->cases ) {
                        auto dump_set = []( const std::unordered_map<std::string, StringId> &s ) {
                            bool first = true;
                            std::string result = "{ ";
                            for( const std::pair<const std::string, StringId> &p : s ) {
                                if( first ) {
                                    first = false;
                                } else {
                                    result += ", ";
                                }
                                result += p.first;
                                result += ": ";
                                result += cata_variant( p.second ).get_string();
                            }
                            return result;
                        };

                        const std::string my_list = dump_set( cases );
                        const std::string other_list = dump_set( other->cases );
                        debugmsg( "inconsistent switch cases for %s (%s vs %s)",
                                  context, my_list, other_list );
                    }
                } else {
                    debugmsg( "inconsistent default types for %s", context );
                }
            }

            std::vector<StringId> all_possible_results( const mapgen_parameters & ) const override {
                std::vector<StringId> result;
                result.reserve( cases.size() );
                for( const std::pair<const std::string, StringId> &p : cases ) {
                    result.push_back( p.second );
                }
                return result;
            }
        };

        mapgen_value()
            : is_null_( true )
            , source_( make_shared_fast<null_source>() )
        {}

        explicit mapgen_value( const std::string &s ) {
            init_string( s );
        }

        explicit mapgen_value( const Id_unless_string &id ) {
            init_string( id );
        }

        explicit mapgen_value( const JsonValue &jv ) {
            if( jv.test_string() ) {
                init_string( jv.get_string() );
            } else {
                init_object( jv.get_object() );
            }
        }

        explicit mapgen_value( const JsonObject &jo ) {
            init_object( jo );
        }

        template<typename S>
        void init_string( const S &s ) {
            source_ = make_shared_fast<id_source>( s );
            is_null_ = ccb::internal::mapgen_split::is_null_helper( s );
        }

        void init_object( const JsonObject &jo ) {
            if( jo.has_member( "param" ) ) {
                source_ = make_shared_fast<param_source>( jo );
            } else if( jo.has_member( "distribution" ) ) {
                source_ = make_shared_fast<distribution_source>( jo );
            } else if( jo.has_member( "switch" ) ) {
                source_ = make_shared_fast<switch_source>( jo );
            } else {
                jo.throw_error(
                    R"(Expected member "param", "distribution", or "switch" in mapgen object)" );
            }
        }

        bool is_null() const {
            return is_null_;
        }

        void check( const std::string &context, const mapgen_parameters &params ) const {
            source_->check( context, params );
        }
        void check_consistent_with( const mapgen_value &other, const std::string &context ) const {
            source_->check_consistent_with( *other.source_, context );
        }

        Id get( const mapgendata &dat ) const {
            return source_->get( dat );
        }
        std::vector<StringId> all_possible_results( const mapgen_parameters &params ) const {
            return source_->all_possible_results( params );
        }

        const std::string *get_name_if_parameter() const {
            return source_->get_name_if_parameter();
        }

        void deserialize( const JsonValue &jsin ) {
            if( jsin.test_object() ) {
                *this = mapgen_value( jsin.get_object() );
            } else {
                *this = mapgen_value( jsin.get_string() );
            }
        }
    private:
        bool is_null_ = false;
        shared_ptr_fast<const value_source> source_;
};

template<typename PieceType>
void jmapgen_objects::load_objects( const JsonArray &parray, std::string_view context )
{
    for( JsonObject jsi : parray ) {
        jmapgen_place where( jsi );
        where.offset( m_offset );

        if( check_bounds( where, jsi ) ) {
            add( where, make_shared_fast<PieceType>( jsi, context ) );
        } else {
            jsi.allow_omitted_members();
        }
    }
}

template<typename PieceType>
void jmapgen_objects::load_objects( const JsonObject &jsi, const std::string &member_name,
                                    const std::string &context )
{
    if( !jsi.has_member( member_name ) ) {
        return;
    }
    load_objects<PieceType>( jsi.get_array( member_name ), member_name + " in " + context );
}

template<typename PieceType>
void mapgen_palette::load_place_mapings( const JsonObject &jo, const std::string &member_name,
        placing_map &format_placings, const std::string &context )
{
    if( jo.has_object( "mapping" ) ) {
        for( const JsonMember member : jo.get_object( "mapping" ) ) {
            const map_key key( member );
            JsonObject sub = member.get_object();
            sub.allow_omitted_members();
            if( !sub.has_member( member_name ) ) {
                continue;
            }
            auto &vect = format_placings[ key ];
            // NOLINTNEXTLINE(cata-translate-string-literal)
            std::string this_context = string_format( "%s in mapping in %s", member_name, context );
            ccb::internal::mapgen_split::load_place_mapings<PieceType>(
                sub.get_member( member_name ), vect, this_context );
        }
    }
    if( !jo.has_object( member_name ) ) {
        return;
    }
    for( const JsonMember member : jo.get_object( member_name ) ) {
        const map_key key( member );
        auto &vect = format_placings[ key ];
        std::string this_context =
            // NOLINTNEXTLINE(cata-translate-string-literal)
            string_format( "%s %s in %s", member_name, member.name(), context );
        ccb::internal::mapgen_split::load_place_mapings<PieceType>( member, vect, this_context );
    }
}

#endif // CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_INTERNAL_H
