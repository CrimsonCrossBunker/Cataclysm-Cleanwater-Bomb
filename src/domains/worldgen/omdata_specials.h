#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_OMDATA_SPECIALS_H
#define CATA_SRC_DOMAINS_WORLDGEN_OMDATA_SPECIALS_H

#include "sim/scripting/domain_content_registries.h"

// LINE_**** corresponds to the ACS_**** macros in ncurses, and are patterned
// the same way; LINE_NESW, where X indicates a line and O indicates no line
// (thus, LINE_OXXX looks like 'T'). LINE_ is defined in output.h.  The ACS_
// macros can't be used here, since ncurses hasn't been initialized yet.

// Overmap specials--these are "special encounters," dungeons, nests, etc.
// This specifies how often and where they may be placed.

// OMSPEC_FREQ determines the length of the side of the square in which each
// overmap special will be placed.  At OMSPEC_FREQ 6, the overmap is divided
// into 900 squares; lots of space for interesting stuff!
constexpr int OMSPEC_FREQ = 15;

struct overmap_special_spawns : public overmap_spawns {
    numeric_interval<int> radius;

    bool operator==( const overmap_special_spawns &rhs ) const {
        return overmap_spawns::operator==( rhs ) && radius == rhs.radius;
    }

    void deserialize( const JsonValue &jsin ) {
        JsonObject jo = jsin.get_object();
        overmap_spawns::load( jo );
        jo.read( "radius", radius );
    }
};

// This is the information needed to know whether you can place a particular
// piece of an overmap_special at a particular location
struct overmap_special_locations {
    tripoint_rel_omt p;
    cata::flat_set<string_id<overmap_location>> locations;
    // True only when inherited from surface defaults so explicit z != 0 constraints stay strict.
    bool allow_default_terrain = false;

    /**
     * Returns whether this terrain of the special can be placed on the specified terrain.
     * It's true if oter meets any of locations.
     */
    bool can_be_placed_on( const oter_id &oter ) const;
    void deserialize( const JsonArray &ja );
};

struct overmap_special_terrain : overmap_special_locations {
    overmap_special_terrain() = default;
    overmap_special_terrain( const tripoint_rel_omt &, const oter_str_id &,
                             const cata::flat_set<string_id<overmap_location>> &,
                             const std::set<std::string> & );
    oter_str_id terrain;
    std::set<std::string> flags;
    std::optional<faction_id> camp_owner;
    translation camp_name;

    void deserialize( const JsonObject &om );
};

struct overmap_special_connection {
    tripoint_rel_omt p;
    std::optional<tripoint_rel_omt> from;
    cube_direction initial_dir = cube_direction::last; // NOLINT(cata-serialize)
    // TODO: Remove it.
    string_id<oter_type_t> terrain;
    string_id<overmap_connection> connection;
    bool existing = false;

    void deserialize( const JsonObject &jo );
};

struct overmap_special_placement_constraints {
    numeric_interval<int> city_size{ 0, INT_MAX };
    numeric_interval<int> city_distance{ 0, INT_MAX };
    numeric_interval<int> occurrences;
};

enum class overmap_special_subtype {
    fixed,
    mutable_,
    last
};

template<>
struct enum_traits<overmap_special_subtype> {
    static constexpr overmap_special_subtype last = overmap_special_subtype::last;
};

struct overmap_special_data;
struct special_placement_result;

enum class special_rural_tier : std::uint8_t {
    none = 0,
    agricultural_estate,
    rural_homestead
};

struct overmap_special_placement_cache {
    bool valid = false;
    bool globally_unique = false;
    bool overmap_unique = false;
    bool wilderness = false;
    bool safe_at_worldgen = false;
    bool is_mil_base = false;
    bool is_farm_mutable = false;
    bool requires_rail_connection = false;
    bool dry_footprint = true;
    bool exclude_urban = false;
    int urban_clearance = 4;
    int longest_side = 1;
    special_rural_tier rural_tier = special_rural_tier::none;
    std::vector<overmap_special_locations> req_locations;
    std::vector<unsigned char> loc_allows_road;
    std::vector<unsigned char> loc_is_z0;
};

class overmap_special
{
        friend class cata::lua_platform::world_content_transaction;
    public:
        overmap_special() = default;
        overmap_special( const overmap_special_id &, const overmap_special_terrain & );
        overmap_special_subtype get_subtype() const {
            return subtype_;
        }
        const overmap_special_placement_constraints &get_constraints() const {
            return constraints_;
        }
        bool is_rotatable() const {
            return rotatable_;
        }
        bool can_spawn( int city_size ) const;
        /** Returns terrain at the given point. */
        const overmap_special_terrain &get_terrain_at( const tripoint_rel_omt &p ) const;
        /** @returns true if this special requires a city */
        bool requires_city() const;
        /** @returns whether the special at specified tripoint can belong to the specified city. */
        bool can_belong_to_city( const tripoint_om_omt &p, const city &cit, const overmap &omap ) const;
        const cata::flat_set<std::string> &get_flags() const {
            return flags_;
        }
        bool has_flag( const std::string & ) const;
        int get_priority() const {
            return priority_;
        }
        int longest_side() const;
        //NOTE: only useful for fixed overmap special
        std::vector<overmap_special_terrain> get_terrains() const;
        std::vector<overmap_special_terrain> preview_terrains() const;
        std::vector<oter_type_id> get_terrain_type_ids() const;
        std::vector<overmap_special_locations> required_locations() const;
        int score_rotation_at( const overmap &om, const tripoint_om_omt &p,
                               om_direction::type r ) const;
        special_placement_result place(
            overmap &om, const tripoint_om_omt &origin, om_direction::type dir,
            const city &cit, bool must_be_unexplored ) const;
        const overmap_special_spawns &get_monster_spawns() const {
            return monster_spawns_;
        }

        const overmap_special_placement_cache &placement_cache() const {
            return placement_cache_;
        }
        bool requires_rail_connection() const;
        void finalize_placement_cache();

        void force_one_occurrence();

        const mapgen_parameters &get_params() const {
            return mapgen_params_;
        }
        mapgen_arguments get_args( const mapgendata & ) const;

        overmap_special_id id;
        // TODO: fix how this works with fake specials
        // Due to fake specials being created after data loading, if any mod has a region settings
        // which has a fake special defined in DDA, it will count as from the same src, and thus
        // a duplicate.
        //std::vector<std::pair<overmap_special_id, mod_id>> src;

        // Used by generic_factory
        bool was_loaded = false;
        void load( const JsonObject &jo, std::string_view src );
        void finalize();
        void finalize_mapgen_parameters();
        void check() const;
    private:
        overmap_special_subtype subtype_;
        overmap_special_placement_constraints constraints_;
        shared_ptr_fast<const overmap_special_data> data_;
        bool rotatable_ = true;
        overmap_special_spawns monster_spawns_;
        cata::flat_set<std::string> flags_;
        int priority_ = 0;

        // These locations are the default values if ones are not specified for the individual OMTs.
        cata::flat_set<string_id<overmap_location>> default_locations_;
        mapgen_parameters mapgen_params_;
        overmap_special_placement_cache placement_cache_;
};

struct overmap_special_migration {
    public:
        friend class cata::lua_platform::content_transaction;
        friend std::vector<std::pair<std::string, std::string>>
                ccb::domains::registries::overmap_special_migration_snapshot();
        static void load_migrations( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        static void reset();
        void load( const JsonObject &jo, std::string_view src );
        static void check();
        // Check if the given overmap special should be migrated
        static bool migrated( const overmap_special_id &os_id );
        // Get the migrated id. Returns null id if the special was removed,
        // or the same id if no migration is necessary
        static overmap_special_id migrate( const overmap_special_id &old_id );

    private:
        bool was_loaded = false;
        overmap_special_migration_id id;
        std::vector<std::pair<overmap_special_migration_id, mod_id>> src;
        overmap_special_id new_id;
        friend generic_factory<overmap_special_migration>;
        friend struct mod_tracker;
};

namespace overmap_terrains
{

void load( const JsonObject &jo, const std::string &src );
void check_consistency();
void finalize();
void reset();

const std::vector<oter_t> &get_all();

} // namespace overmap_terrains

namespace overmap_land_use_codes
{

void load( const JsonObject &jo, const std::string &src );
void finalize();
void check_consistency();
void reset();

const std::vector<overmap_land_use_code> &get_all();

} // namespace overmap_land_use_codes

namespace overmap_specials
{

void load( const JsonObject &jo, const std::string &src );
void finalize();
void finalize_mapgen_parameters();
void finalize_placement_caches();
void check_consistency();
void reset();

const std::vector<overmap_special> &get_all();

overmap_special_batch get_default_batch( const point_abs_om &origin, int city_size );
/**
 * Generates a simple special from a building id.
 */
overmap_special_id create_building_from( const string_id<oter_type_t> &base );

} // namespace overmap_specials

namespace city_buildings
{

void load( const JsonObject &jo, const std::string &src );

} // namespace city_buildings

struct overmap_special_data {
    virtual ~overmap_special_data() = default;
    virtual void finalize(
        const std::string &context,
        const cata::flat_set<string_id<overmap_location>> &default_locations ) = 0;
    virtual void finalize_mapgen_parameters(
        mapgen_parameters &, const std::string &context ) const = 0;
    virtual void check( const std::string &context ) const = 0;
    virtual std::vector<overmap_special_terrain> get_terrains() const = 0;
    virtual std::vector<overmap_special_terrain> preview_terrains() const = 0;
    virtual std::vector<oter_type_id> get_terrain_type_ids() const = 0;
    virtual std::vector<overmap_special_locations> required_locations() const = 0;
    virtual bool requires_rail_connection() const {
        return false;
    }
    virtual int score_rotation_at( const overmap &om, const tripoint_om_omt &p,
                                   om_direction::type r ) const = 0;
    virtual special_placement_result place(
        overmap &om, const tripoint_om_omt &origin, om_direction::type dir, bool blob,
        const city &cit, bool must_be_unexplored ) const = 0;
};

struct fixed_overmap_special_data : overmap_special_data {
    fixed_overmap_special_data() = default;
    explicit fixed_overmap_special_data( const overmap_special_terrain &ter )
        : terrains{ ter } {
    }

    void finalize(
        const std::string &/*context*/,
        const cata::flat_set<string_id<overmap_location>> &default_locations ) override;
    void finalize_mapgen_parameters( mapgen_parameters &params,
                                     const std::string &context ) const override;
    void check( const std::string &context ) const override;
    const overmap_special_terrain &get_terrain_at( const tripoint_rel_omt &p ) const;
    std::vector<overmap_special_terrain> get_terrains() const override;
    std::vector<overmap_special_terrain> preview_terrains() const override;
    std::vector<oter_type_id> get_terrain_type_ids() const override;
    std::vector<overmap_special_locations> required_locations() const override;
    bool requires_rail_connection() const override;
    int score_rotation_at( const overmap &om, const tripoint_om_omt &p,
                           om_direction::type r ) const override;
    special_placement_result place(
        overmap &om, const tripoint_om_omt &origin, om_direction::type dir, bool blob,
        const city &cit, bool must_be_unexplored ) const override;

    std::vector<overmap_special_terrain> terrains;
    std::vector<overmap_special_connection> connections;
};

#endif // CATA_SRC_DOMAINS_WORLDGEN_OMDATA_SPECIALS_H
