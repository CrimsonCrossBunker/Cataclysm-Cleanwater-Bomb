#pragma once
#ifndef CATA_SRC_WORLDFACTORY_H
#define CATA_SRC_WORLDFACTORY_H

#include <cstddef>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <vector>
#include <string>
#include <string_view>

#include "core/world_services_fwd.h"
#include "domains/systems/options.h"
#include "domains/character/pimpl.h"
#include "domains/systems/type_id.h"
#include "domains/game/world_identity.h"
#include "domains/items/container_tidying.h"

enum class special_game_type;

class JsonArray;
class JsonObject;
class mod_manager;

constexpr std::string_view zzip_overmap_directory = "overmaps";
constexpr std::string_view zzip_suffix = ".zzip";

class save_t
{
    private:
        std::string name;

        explicit save_t( const std::string &name );

    public:
        std::string decoded_name() const;
        std::string base_path() const;

        static save_t from_save_id( const std::string &save_id );
        static save_t from_base_path( std::string_view base_path );

        bool operator==( const save_t &rhs ) const {
            return name == rhs.name;
        }
        bool operator!=( const save_t &rhs ) const {
            return !operator==( rhs );
        }
        save_t( const save_t & ) = default;
        save_t &operator=( const save_t & ) = default;
};

struct WORLD {
    public:
        /**
         * @returns A path to a folder in the file system that should contain
         * all the world specific files. It depends on @ref world_name,
         * changing that will also change the result of this function.
         */
        cata_path folder_path() const;

        std::string world_name;
        options_manager::options_container WORLD_OPTIONS;
        ccb::domains::items::tidy_settings container_tidy;
        std::vector<save_t> world_saves;
        /**
         * A (possibly empty) list of (idents of) mods that
         * should be loaded for this world.
         */
        std::vector<mod_id> active_mod_order;
        std::string timestamp;

        WORLD();
        explicit WORLD( mod_manager *mman );
        explicit WORLD( const std::string &name, mod_manager *mman = nullptr );
        void COPY_WORLD( const WORLD *world_to_copy );
        void bind_mod_manager( mod_manager *mman ) noexcept {
            mman_ = mman;
        }

        bool save_exists( const save_t &name ) const;
        void add_save( const save_t &name );

        bool save( mod_manager *mman = nullptr ) const;

        // Lazily read/migrate durable identity at a checked load/save boundary.
        // May throw on persistence failure. Never infer this from name or seed.
        const world_id &identity() const;

        void load_options( const JsonArray &options_json );
        bool load_options();

        bool save_timestamp() const;
        bool load_timestamp();
        bool create_timestamp();

        bool has_compression_enabled() const;
        bool set_compression_enabled( bool enabled );
        // Drop the memoized compression state so the next has_compression_enabled()
        // re-probes the on-disk dictionaries. Needed after the world files are
        // replaced underneath a loaded WORLD (e.g. snapshot restore).
        void invalidate_compression_cache();
        void bind_options( options_manager *opts ) noexcept {
            options_ = opts;
        }
        options_manager *options() const noexcept {
            return options_;
        }
    private:
        mutable world_id identity_;
        mutable std::optional<bool> is_compressed;
        mod_manager *mman_ = nullptr;
        options_manager *options_ = nullptr;

};

struct worldfactory_ui;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class worldfactory
{
    public:
        worldfactory();
        ~worldfactory();

        // Generate a world
        WORLD *make_new_world( bool show_prompt = true, const std::string &world_to_copy = "" );
        WORLD *make_new_world( special_game_type special_type );
        // Used for unit tests - does NOT verify if the mods can be loaded
        WORLD *make_new_world( const std::string &name, const std::vector<mod_id> &mods );
        WORLD *make_new_world( const std::vector<mod_id> &mods );
        /// Returns the *existing* world of given name.
        WORLD *get_world( const std::string &name );
        /// Returns the *existing* world's name from its index in the world list.
        std::string get_world_name( size_t index );
        /// Returns the *existing* world's index in the world list from its name.
        size_t get_world_index( const std::string &name );
        bool has_world( const std::string &name ) const;

        void set_active_world( WORLD *world );

        void init();

        WORLD *pick_world( bool show_prompt = true, bool empty_only = false );

        WORLD *current_world = nullptr;
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
        void bind_options( options_manager *opts ) noexcept {
            options_ = opts;
        }
        options_manager *options() const noexcept {
            return options_;
        }

        std::vector<std::string> all_worldnames() const;

        std::string last_world_name;
        std::string last_character_name;

        void save_last_world_info() const;

        mod_manager &get_mod_manager();

        void remove_world( const std::string &worldname );
        bool valid_worldname( const std::string &name, bool automated = false ) const;

        /**
         * @param delete_folder If true: delete all the files and directories of the given
         * world folder. Else just avoid deleting the config files and the directory
         * itself.
         * @return True when the requested operation completed.  When deleting the
         * world, success means its directory no longer exists.
         */
        bool delete_world( const std::string &worldname, bool delete_folder );

        const std::map<std::string, std::unique_ptr<WORLD>> &get_all_worlds() const;

    private:
        friend struct worldfactory_ui;

        std::map<std::string, std::unique_ptr<WORLD>> all_worlds;

        void load_last_world_info();

        std::string pick_random_name();

        WORLD *add_world( std::unique_ptr<WORLD> retworld );

        pimpl<mod_manager> mman;
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
        options_manager *options_ = nullptr;
};

void load_world_option( const JsonObject &jo );

//load external option from json
void load_external_option( const JsonObject &jo );

#endif // CATA_SRC_WORLDFACTORY_H
