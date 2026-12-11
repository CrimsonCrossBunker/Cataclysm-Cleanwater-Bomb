#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEH_PROTOTYPE_H
#define CATA_SRC_DOMAINS_VEHICLES_VEH_PROTOTYPE_H

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class JsonObject;
class JsonOut;
class vehicle;
struct mod_tracker;
template <typename T> class generic_factory;

namespace cata::lua_platform
{
class world_content_transaction;
} // namespace cata::lua_platform

struct vehicle_prototype;

namespace vehicles
{
void load_prototype( const JsonObject &jo, const std::string &src );
void reset_prototypes();
void finalize_prototypes();
const std::vector<vehicle_prototype> &get_all_prototypes();
} // namespace vehicles

struct vehicle_item_spawn {
    point_rel_ms pos;
    int mount_level = 0;
    int chance = 0;
    /** Chance [0-100%] for items to spawn with ammo (plus default magazine if necessary) */
    int with_ammo = 0;
    /** Chance [0-100%] for items to spawn with their default magazine (if any) */
    int with_magazine = 0;
    // item_ids, with variants specified (empty is ignored)
    std::vector<std::pair<itype_id, std::string>> item_ids;
    std::vector<item_group_id> item_groups;

    void deserialize( const JsonObject &jo );
};

/**
 * Prototype of a vehicle. The blueprint member is filled in during the finalizing, before that it
 * is a nullptr. Creating a new vehicle copies the blueprint vehicle.
 */
struct vehicle_prototype {
        friend class cata::lua_platform::world_content_transaction;
    public:
        struct part_def {
            point_rel_ms pos;
            int mount_level = 0;
            vpart_id part;
            std::string variant;
            int with_ammo = 0;
            std::set<itype_id> ammo_types;
            std::pair<int, int> ammo_qty = { -1, -1 };
            itype_id fuel = itype_id::NULL_ID();
            std::vector<itype_id> tools;
            double direction = 0;

            bool operator==( const part_def &other ) const {
                return pos == other.pos && mount_level == other.mount_level && part == other.part &&
                       variant == other.variant && direction == other.direction &&
                       with_ammo == other.with_ammo && ammo_types == other.ammo_types && ammo_qty == other.ammo_qty &&
                       fuel == other.fuel && tools == other.tools;
            }
        };

        struct zone_def {
            zone_type_id zone_type;
            std::string name;
            std::string filter;
            point_rel_ms pt;
            int mount_level = 0;

            void deserialize( const JsonObject &jo );
            bool operator==( const zone_def &other ) const {
                return zone_type == other.zone_type && name == other.name && filter == other.name &&
                       pt == other.pt && mount_level == other.mount_level;
            }
        };

        vproto_id id;
        translation name;
        int grid_scale = 1;
        units::mass target_curb_mass = 0_gram;
        std::vector<part_def> parts;
        std::vector<vehicle_item_spawn> item_spawns;
        std::vector<zone_def> zone_defs;
        std::vector<std::pair<vproto_id, mod_id>> src;

        /** Optional random color palette applied to parts when the vehicle spawns. */
        vpalette_id color_palette;
        /** Built during finalization: part-id string -> palette color-group index. */
        std::map<std::string, int> color_match;

        std::string drive_layout;
        std::string engine_orientation;
        std::string gear_selector;
        std::string front_tire;
        std::string rear_tire;
        shared_ptr_fast<vehicle> blueprint;

        void load( const JsonObject &jo, std::string_view src );
        static void save_vehicle_as_prototype( const vehicle &veh, JsonOut &json );
    private:
        bool was_loaded = false; // used by generic_factory
        friend class generic_factory<vehicle_prototype>;
        friend struct mod_tracker;
};

/**
 * Holder for all vpart migrations, when loading parts with vpart_id present
 * in the map keys they'll be replaced by vpart_id in the pair's value
 */
class vpart_migration
{
    public:
        vpart_id part_id_old;
        vpart_id part_id_new;
        std::optional<std::string> variant;
        std::vector<itype_id> add_veh_tools;

        /** Handler for loading "vehicle_part_migration" type of json object */
        static void load( const JsonObject &jo );

        /** Clears migration list */
        static void reset();

        /** Finalizes migrations */
        static void finalize();

        /** Checks migrations */
        static void check();

        /** Find the last migration entry of the given vpart_id */
        static const vpart_migration *find_migration( const vpart_id &original );
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VEH_PROTOTYPE_H
