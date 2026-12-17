#pragma once
#ifndef CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_TYPES_H
#define CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_TYPES_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

class Character;
class item;
class map;
class mapgendata;
class npc;
class translation;

namespace ccb::sim::scripting
{

/** Integer 3D grid coordinate crossing the L1 script-port boundary without legacy coordinate headers. */
struct DomainPoint3 {
    int x = 0;
    int y = 0;
    int z = 0;
};

template<typename Pt>
inline DomainPoint3 to_domain_point3( const Pt &p ) noexcept
{
    return DomainPoint3{ static_cast<int>( p.x() ), static_cast<int>( p.y() ), static_cast<int>( p.z() ) };
}

/**
 * Gives native domain entities a process-local identity that cannot be reused
 * after allocator address reuse. Copying creates a new logical identity while
 * moving transfers the existing identity.
 */
class NativeObjectIdentity
{
    public:
        NativeObjectIdentity() noexcept
            : value_( next_value() ) {}

        NativeObjectIdentity( const NativeObjectIdentity & ) noexcept
            : NativeObjectIdentity() {}

        NativeObjectIdentity &operator=( const NativeObjectIdentity &other ) noexcept {
            if( this != &other ) {
                value_ = next_value();
            }
            return *this;
        }

        NativeObjectIdentity( NativeObjectIdentity &&other ) noexcept
            : value_( other.value_ ) {
            other.value_ = next_value();
        }

        NativeObjectIdentity &operator=( NativeObjectIdentity &&other ) noexcept {
            if( this != &other ) {
                value_ = other.value_;
                other.value_ = next_value();
            }
            return *this;
        }

        std::uint64_t value() const noexcept {
            return value_;
        }

    private:
        static std::uint64_t next_value() noexcept {
            const std::uint64_t result =
                next_.fetch_add( 1, std::memory_order_relaxed );
            if( result == 0 ||
                result == std::numeric_limits<std::uint64_t>::max() ) {
                std::terminate();
            }
            return result;
        }

        inline static std::atomic<std::uint64_t> next_{ 1 };
        std::uint64_t value_;
};

/** Classifies the load origin of a scripted content source. */
enum class ModSourceType : int {
    mod,
    core_content,
    interaction_content
};

/** Pure L1 descriptor for one scripted mod or content entry point. */
struct ModSource {
    std::string id;
    std::filesystem::path root;
    std::filesystem::path entry;
    ModSourceType type = ModSourceType::mod;
};

using ModWorldOption = std::variant<bool, int, float, std::string>;
using ModWorldOptions = std::map<std::string, ModWorldOption>;
using ModInteractionWorldOptions = std::map<std::string, ModWorldOptions>;

/** Pure L1 metadata returned from inspecting an optional scripted mod definition. */
struct ModDefinition {
    std::string id;
    std::string name;
    std::string version;
    std::string entry = "main.lua";
    std::string data_path;
    std::vector<std::string> dependencies;
    std::vector<std::string> authors;
    std::string description;
    std::shared_ptr<translation> localized_name;
    std::shared_ptr<translation> localized_description;
    std::string category;
    std::optional<std::vector<std::string>> conflicts;
    std::optional<std::vector<std::string>> maintainers;
    std::optional<std::vector<std::string>> loading_images;
    std::optional<bool> disable_other_loading_screens;
    std::optional<bool> obsolete;
    ModWorldOptions world_options;
    ModInteractionWorldOptions interaction_world_options;
    bool core = false;
    bool load_with_data = false;
    bool ordered_data_files = false;

    bool id_set = false;
    bool name_set = false;
    bool version_set = false;
    bool entry_set = false;
    bool dependencies_set = false;
    bool authors_set = false;
    bool description_set = false;
    bool category_set = false;
    bool core_set = false;
    bool ordered_data_files_set = false;
};

/** Pure L1 descriptor for a script-contributed interactive menu entry. */
struct NativeMenuEntry {
    std::string id;
    std::string label;
    bool enabled = true;
};

/** Pure L1 descriptor for a script-overridden field emission profile. */
struct EmissionProfile {
    std::string field;
    int intensity = 1;
    int quantity = 1;
    int chance = 100;
};

/** Generation-checked mission handle descriptor passed across callback hooks. */
struct DomainCallbackMission {
    int uid = 0;
    std::size_t identity_generation = 0;
};

/** Policy predicate evaluated for ordered Lua shopkeeper rules. */
using ShopConditionPredicate =
    std::function<bool( const item *, const npc &, const Character & )>;

/** Abstract ordered-data loading session spanning multiple mod data files. */
class IOrderedDataSession
{
    public:
        virtual ~IOrderedDataSession() = default;
        virtual void load_file( const std::string &source_id,
                                const std::filesystem::path &entry ) = 0;
};

/** Pure L1 descriptor referencing an active scripted mapgen execution context. */
struct ScriptMapgenContext {
    ::map *target_map = nullptr;
    mapgendata *data = nullptr;
    bool allow_write = false;
    std::shared_ptr<void> state;
};

} // namespace ccb::sim::scripting

#endif // CATA_SRC_SIM_SCRIPTING_DOMAIN_SCRIPT_TYPES_H
