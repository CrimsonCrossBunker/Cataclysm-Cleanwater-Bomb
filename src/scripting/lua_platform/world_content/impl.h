#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_IMPL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_IMPL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/world_content/helpers.h" // IWYU pragma: export

namespace cata::lua_platform
{

using namespace world_content_detail;

struct world_content_transaction::impl {
    struct staged_mapgen_definition {
        std::string id;
        std::optional<int> nested_size;
        int weight;
        sol::protected_function build;
    };

    using faction_handle = definition_handle<faction_data>;
    using npc_class_handle = definition_handle<npc_class_data>;
    using npc_handle = definition_handle<npc_data>;
    using omt_handle = definition_handle<overmap_terrain_data>;
    using special_handle = definition_handle<overmap_special_data>;
    using vpart_handle = definition_handle<vehicle_part_data>;
    using vehicle_handle = definition_handle<vehicle_data>;

    void install_faction_api( sol::table &content ) const;
    void apply_faction();
    void install_npc_class_api( sol::table &content ) const;
    void apply_npc_class();
    void install_npc_api( sol::table &content ) const;
    void apply_npc();
    void install_overmap_terrain_api( sol::table &content ) const;
    void apply_overmap_terrain();
    void install_overmap_special_api( sol::table &content );
    void apply_overmap_special();
    static void populate_fixed_overmap_special_data( const overmap_special_data &source,
            overmap_special &native );
    static void populate_mutable_overmap_special_data( const overmap_special_id &id,
            const overmap_special_data &source, overmap_special &native );
    void apply_mapgens();
    void install_vehicle_part_api( sol::table &content ) const;
    void apply_vehicle_part( std::string &error );
    static void apply_vehicle_part_basic_fields( const vehicle_part_data &source,
            vpart_info &native );
    static void apply_vehicle_part_collections_and_flags( const vehicle_part_data &source,
            vpart_info &native, std::string &error );
    static void apply_vehicle_part_variants_and_tools( const vehicle_part_data &source,
            vpart_info &native );
    static void apply_vehicle_part_damage_and_controls( const vehicle_part_data &source,
            vpart_info &native );
    void install_vehicle_api( sol::table &content ) const;
    void apply_vehicle();

    impl( std::string owner_id, std::size_t owner_generation ) :
        owner( std::move( owner_id ) ), generation( owner_generation ),
        handle_token( std::make_shared<token>() ) {}

    std::string owner;
    std::size_t generation = 0;
    std::shared_ptr<token> handle_token;
    bool applied = false;
    mutable bool finalization_validated = false;

    std::vector<registration<faction_data>> factions;
    std::vector<registration<npc_class_data>> npc_classes;
    std::vector<registration<npc_data>> npcs;
    std::vector<registration<overmap_terrain_data>> overmap_terrains;
    std::vector<registration<overmap_special_data>> overmap_specials;
    std::map<std::string, std::set<std::string>> overmap_special_flag_additions;
    std::vector<staged_mapgen_definition> mapgen_definitions;
    std::vector<std::pair<nested_mapgen_id, std::shared_ptr<mapgen_function_json_nested>>>
    nested_mapgen_undo;
    std::vector<std::pair<update_mapgen_id, const update_mapgen_function_json *>> update_mapgen_undo;
    std::vector<registration<vehicle_part_data>> vehicle_parts;
    std::vector<registration<vehicle_data>> vehicles;

    std::vector<std::pair<faction_id, std::optional<faction_template>>> faction_undo;
    std::vector<std::pair<npc_class_id, std::optional<npc_class>>> npc_class_undo;
    std::vector<std::pair<npc_template_id,
        std::map<npc_template_id, npc_template>::node_type>> npc_undo;
    struct overmap_terrain_undo_data {
        oter_type_str_id id;
        std::optional<oter_type_t> previous;
        std::vector<oter_id> generated;
    };
    std::vector<overmap_terrain_undo_data> overmap_terrain_undo;
    std::vector<std::pair<overmap_special_id, std::optional<overmap_special>>>
    overmap_special_undo;
    std::vector<std::pair<vpart_id, std::optional<vpart_info>>> vehicle_part_undo;
    std::vector<std::pair<vproto_id, std::optional<vehicle_prototype>>> vehicle_undo;
    std::vector<std::pair<std::string, std::optional<VehicleGroup>>>
    vehicle_self_group_undo;
};

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_WORLD_CONTENT_IMPL_H
