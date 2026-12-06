#pragma once

// Vehicle color palettes (ported from CBN). A vehicle prototype may reference a
// palette by id via its "color_palette" JSON field; when the vehicle spawns,
// pick_colors() rolls one color per group and they are applied to the matching
// parts (see vehicle::apply_color_palette and vehicle_prototype::color_match).
// Palettes are defined in data/json/vehicle_palette.json.

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/hsv_color.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "sim/scripting/domain_content_registries.h"

class JsonObject;
class VehiclePalette;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class content_transaction;
namespace detail
{
const VehiclePalette *vehicle_color_palette_registry_find( const vpalette_id &id );
void vehicle_color_palette_registry_set( const VehiclePalette &value );
void vehicle_color_palette_registry_erase( const vpalette_id &id );
} // namespace detail
} // namespace cata::lua_platform

/**
 * Random vehicle color palette. Ported from Cataclysm: Bright Nights.
 *
 * Each palette maps fuzzy part-id prefixes (e.g. "door", "windshield") to a
 * weighted color group. When a vehicle spawns, one color per group is rolled
 * (see @ref pick_colors) and applied to the matching parts.
 */
class VehiclePalette
{
    public:
        VehiclePalette() = default;

        static void load( const JsonObject &jo );
        static void check();
        static void reset();

        /** Returns the color-group index a part id belongs to, or -1 if none matches. */
        int fuzzy_to_index( const vpart_id &id ) const;

        /**
         * Rolls one weighted-random color per color group. The result is indexed
         * the SAME way as @ref fuzzy_to_index: result[i] is the color for group i.
         * A group that rolls nothing (empty / all-zero-weight) yields nullopt in
         * its slot rather than being dropped, so later groups keep their indices.
         */
        std::vector<std::optional<RGBColor>> pick_colors(
                                              const ccb::sim::WorldRuntime *world = nullptr ) const;

    private:
        friend class cata::lua_platform::content_transaction;
        friend const VehiclePalette *ccb::domains::registries::vehicle_color_palette_registry_find(
            const vpalette_id &id );
        friend void ccb::domains::registries::vehicle_color_palette_registry_set(
            const VehiclePalette &value );
        friend void ccb::domains::registries::vehicle_color_palette_registry_erase(
            const vpalette_id &id );
        vpalette_id id;
        std::vector<weighted_int_list<std::string>> colors;
        std::map<std::string, int> fuzzy_color_match;
};
