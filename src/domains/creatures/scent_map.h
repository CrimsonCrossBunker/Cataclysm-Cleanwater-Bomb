#pragma once
#ifndef CATA_SRC_SCENT_MAP_H
#define CATA_SRC_SCENT_MAP_H

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "core/world_services_fwd.h"
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h" // IWYU pragma: keep
#include "domains/map/map_scale_constants.h"
#include "domains/systems/type_id.h"

class JsonObject;

constexpr int SCENT_MAP_Z_REACH = 1;

class map;

class scent_type
{
    public:
        static void load_scent_type( const JsonObject &jo, const std::string &src );
        void load( const JsonObject &jo, std::string_view );
        static void finalize_all();
        static const std::vector<scent_type> &get_all();
        static void check_scent_consistency();
        bool was_loaded = false;

        scenttype_id id;
        std::vector<std::pair<scenttype_id, mod_id>> src;
        std::set<species_id> receptive_species;
        static void reset();
};

class scent_map
{
    protected:
        template<typename T>
        using scent_array = std::array<std::array<T, MAPSIZE_Y>, MAPSIZE_X>;

        scent_array<int> grscent;
        scenttype_id typescent;
        std::optional<tripoint_bub_ms> player_last_position; // NOLINT(cata-serialize)
        time_point player_last_moved = calendar::before_time_starts; // NOLINT(cata-serialize)
        std::uint64_t revision_ = 0; // NOLINT(cata-serialize)

    public:
        scent_map() = default;
        explicit scent_map( ccb::sim::WorldRuntime *w ) {
            world_.bind( w );
        }

        std::uint64_t revision() const {
            return revision_;
        }
        std::vector<int> snapshot_values() const;

        void deserialize( const std::string &data, bool is_type = false );
        std::string serialize( bool is_type = false ) const;

        void update( const tripoint_bub_ms &center, map &m );
        void reset();
        void decay();
        void shift( const point_rel_ms &sm_shift );

        /**
         * Get the scent value at the given position.
         * An invalid position is allows and will yield a 0 value.
         * The coordinate system is the same as the @ref map (`g->m`) uses.
         */
        /**@{*/
        void set( const tripoint_bub_ms &p, int value, const scenttype_id &type = scenttype_id() );
        int get( const tripoint_bub_ms &p ) const;
        /**@}*/
        void set_unsafe( const tripoint_bub_ms &p, int value, const scenttype_id &type = scenttype_id() );
        int get_unsafe( const tripoint_bub_ms &p ) const;

        scenttype_id get_type() const;
        scenttype_id get_type( const tripoint_bub_ms &p ) const;

        bool inbounds( const tripoint_bub_ms &p ) const;
        bool inbounds( const point_bub_ms &p ) const;

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }

    private:
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

#endif // CATA_SRC_SCENT_MAP_H
