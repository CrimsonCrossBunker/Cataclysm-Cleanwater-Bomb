#pragma once
#ifndef CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_OVERMAP_INTERNAL_H
#define CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_OVERMAP_INTERNAL_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/map/coords_fwd.h"
#include "domains/systems/colony.h"
#include "domains/systems/memory_fast.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap_structures.h"
#include "domains/worldgen/overmap_types.h"

class JsonArray;
class JsonObject;
class JsonOut;
class basecamp;
struct city;
class horde_map;
struct map_layer;
struct mapgen_arguments;
class npc;
class overmap;
struct mongroup;
struct pp_resolved_generator;
class scent_trace;

namespace ccb::internal::overmap_save_split
{

inline constexpr std::uint64_t kOvermapContentHashSeed = 0x4343424F4D484153ULL;

class dynamic_digest_accumulator
{
    public:
        dynamic_digest_accumulator();
        ~dynamic_digest_accumulator();
        dynamic_digest_accumulator( const dynamic_digest_accumulator & ) = delete;
        dynamic_digest_accumulator &operator=( const dynamic_digest_accumulator & ) = delete;

        void feed_slice( const std::string &buf, std::size_t start ) noexcept;
        std::uint64_t digest() const noexcept;
        std::size_t bytes() const noexcept {
            return bytes_;
        }

    private:
        struct impl;
        std::unique_ptr<impl> impl_;
        std::size_t bytes_ = 0;
};

void write_overmap_cities_value( JsonOut &json, const std::vector<city> &cities );
void write_overmap_rivers_value( JsonOut &json, const std::vector<overmap_river_node> &rivers );
void write_overmap_radios_value( JsonOut &json, const std::vector<radio_tower> &radios );
void write_overmap_tracked_vehicles_value(
    JsonOut &json, const std::map<int, om_vehicle> &vehicles );
void write_overmap_scent_traces_value(
    JsonOut &json, const std::unordered_map<tripoint_abs_omt, scent_trace> &scents );
void write_overmap_npcs_value( JsonOut &json, const std::vector<shared_ptr_fast<npc>> &npcs );
void write_overmap_camps_value( JsonOut &json, const std::map<point_abs_omt, basecamp> &camps );

void build_specials_and_joins_cache(
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    overmap_save_cache &cache );
void unserialize_overmap_arg_tables(
    const JsonObject &jsobj,
    cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index );
void build_mapgen_args_cache(
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    overmap_save_cache &cache );
void build_pp_decisions_cache(
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    overmap_save_cache &cache );
void build_predecessors_cache(
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    overmap_save_cache &cache );
void build_horde_map_cache( const horde_map &hordes, overmap_save_cache &cache );
void build_mongroups_cache(
    const std::multimap<tripoint_om_sm, mongroup> &zg,
    overmap_save_cache &cache );
void serialize_overmap_mapgen_metadata(
    JsonOut &json,
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    overmap_save_cache &cache );

void unserialize_overmap_from_string( overmap &om, std::string payload );
void unserialize_overmap_view_from_string( overmap &om, std::string payload );

bool try_stream_unserialize_overmap_layers(
    overmap &om, std::string_view json_body,
    std::size_t &out_layers_val_begin, std::size_t &out_layers_val_end,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::vector<tripoint_abs_omt> &camps_to_place,
    bool &out_had_layer_migrations );
bool unserialize_overmap_layers(
    overmap &om, const JsonObject &jsobj,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::vector<tripoint_abs_omt> &camps_to_place );
void unserialize_overmap_cities( const JsonArray &cities_json, std::vector<city> &cities );
void unserialize_overmap_rivers( const JsonArray &rivers_json,
                                 std::vector<overmap_river_node> &rivers );
void unserialize_overmap_roads_out( const JsonArray &roads_json,
                                    std::vector<tripoint_om_omt> &roads_out );
void unserialize_overmap_radios( const JsonArray &radios_json,
                                 std::vector<radio_tower> &radios );
void unserialize_overmap_special_placements(
    const JsonArray &special_placements_json,
    std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    std::unordered_set<tripoint_om_omt> &safe_at_worldgen,
    bool &had_migrations );
void unserialize_overmap_predecessors(
    overmap &om, const JsonArray &predecessors_json,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    bool &had_migrations );

} // namespace ccb::internal::overmap_save_split

#endif // CATA_SRC_DOMAINS_SAVEGAME_SAVEGAME_OVERMAP_INTERNAL_H
