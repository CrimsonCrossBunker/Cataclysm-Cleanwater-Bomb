#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

template<typename T>
class generic_factory;

class spell_type;
class widget;
struct bionic_data;
struct bodygraph;
struct construction;
struct crafting_category;
struct end_screen;
struct option_slider;

namespace ccb::domains::registries
{

struct PlatformBlacklistData {
    std::string kind;
    bool whitelist = false;
    std::vector<std::string> entries;
    bool registered = false;
    bool exclusive = false;
    std::vector<std::string> categories;
    std::vector<std::string> species;
};

struct PlatformMigrationData {
    std::string kind;
    std::string from_id;
    std::string to_id;
    bool registered = false;
};

struct OptionSliderNativeOption {
    std::string option;
    std::string type;
    std::string value;
};

struct OptionSliderNativeLevel {
    std::int64_t level = 0;
    std::string name;
    std::string description;
    std::vector<OptionSliderNativeOption> options;
};

struct OptionSliderNativeDefinition {
    std::string id;
    std::string name;
    std::string context;
    std::int64_t default_level = 0;
    std::vector<OptionSliderNativeLevel> levels;
    bool registered = false;
};

generic_factory<bodygraph> &bodygraph_registry();
generic_factory<bionic_data> &bionic_registry();
void refresh_bionic_registry_cache();
void insert_platform_bionic_migration( const PlatformMigrationData &value );
void erase_platform_bionic_migration( const PlatformMigrationData &value );

generic_factory<construction> &construction_registry();
generic_factory<crafting_category> &crafting_category_registry();
generic_factory<end_screen> &end_screen_registry();
generic_factory<spell_type> &spell_registry();
generic_factory<widget> &widget_registry();

generic_factory<option_slider> &option_slider_registry();
option_slider make_option_slider_native( const OptionSliderNativeDefinition &definition );

std::size_t platform_item_blacklist_count();
void insert_platform_item_blacklist( const PlatformBlacklistData &value );
void truncate_platform_item_blacklist( std::size_t count );

void insert_platform_savegame_blacklist( const PlatformBlacklistData &value );
void erase_platform_savegame_blacklist( const PlatformBlacklistData &value );
void insert_platform_savegame_migration( const PlatformMigrationData &value );
void erase_platform_savegame_migration( const PlatformMigrationData &value );
std::vector<std::pair<std::string, std::string>> terrain_migration_snapshot();
std::vector<std::pair<std::string, std::string>> furniture_migration_snapshot();
std::vector<std::pair<std::string, std::string>> trap_migration_snapshot();
std::vector<std::string> charge_removal_blacklist_snapshot();
std::vector<std::string> temperature_removal_blacklist_snapshot();

void insert_platform_oter_migration( const PlatformMigrationData &value );
void erase_platform_oter_migration( const PlatformMigrationData &value );
std::vector<std::pair<std::string, std::string>> oter_migration_snapshot();

} // namespace ccb::domains::registries

#include "sim/scripting/domain_content_registries_entities.h" // IWYU pragma: export
#include "sim/scripting/domain_content_registries_world.h" // IWYU pragma: export

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_CONTENT_REGISTRIES_H
