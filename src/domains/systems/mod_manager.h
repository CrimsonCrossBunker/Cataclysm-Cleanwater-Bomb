#pragma once
#ifndef CATA_SRC_MOD_MANAGER_H
#define CATA_SRC_MOD_MANAGER_H

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/mod_world_option.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;
class dependency_tree;
class mod_manager;
struct WORLD;

const std::vector<std::pair<std::string, translation>> &get_mod_list_categories();
const std::vector<std::pair<std::string, translation>> &get_mod_list_tabs();
const std::map<std::string, std::string> &get_mod_list_cat_tab();

mod_id get_mod_base_id_from_src( mod_id src );

struct MOD_INFORMATION {
    private:
        friend mod_manager;
        translation name_;

        /** Optional Lua-first entry requested by the legacy MOD_INFO. */
        std::optional<std::string> configured_lua_entry;

    public:
        std::string name() const;

        mod_id ident;

        /** Directory to load JSON from relative to directory containing modinfo.json */
        cata_path path;

        /** Packaged Mod root, including when the JSON data path points below it. */
        cata_path mod_root_path;

        /** Lua-first Platform v1 entry resolved inside @ref mod_root_path. */
        cata_path lua_platform_entry;

        /** Non-zero when this Mod has a Lua-first Platform entry. */
        int lua_platform_version = 0;
        bool lua_load_with_data = false;
        bool lua_ordered_data_files = false;

        /** Discovery-time reason the Platform entry cannot run in this build. */
        std::string lua_platform_error;

        /** World options registered from Lua metadata at this Mod's load position. */
        mod_world_options lua_world_options;
        mod_interaction_world_options lua_interaction_world_options;

        /** All authors who have added content to the mod (excluding maintenance changes) */
        std::set<std::string> authors;

        /**
         *  Assigned maintainers responsible for maintaining compatibility with core
         *  @note these should be verbatim GH account names
         */
        std::set<std::string> maintainers;

        /** Full filenames (including extension) of any loading screens this mod may have */
        std::set<std::string> loading_images;

        /** Determines if other loading screens should be used */
        bool disable_other_loading_screens = false;

        translation description;
        std::string version;

        /** What other mods must be loaded prior to this one? */
        std::vector<mod_id> dependencies;

        /** What other mods are incompatible with this one? */
        std::vector<mod_id> conflicts;

        /** Core mods are loaded before any other mods */
        bool core = false;

        /** Obsolete mods are loaded for legacy saves but cannot be used when starting new worlds */
        bool obsolete = false;

        std::pair<int, translation> category = { -1, translation() };
};

/**
 * Returns true when a mod is installed below the built-in mod directory but
 * its ID was not present in the manifest generated from the distributed mods.
 */
bool is_unexpected_builtin_mod( const MOD_INFORMATION &mod );

/**
 * Returns concise error context for a loaded mod source, or an empty string
 * when that source is not a mod.
 */
std::string get_mod_error_source( std::string_view src, const mod_manager *mman );

// Enumerates and formats the mod origin
template<typename src_id>
std::string get_origin( const std::vector<std::pair<src_id, mod_id>> &src,
                        const mod_manager *mman );

struct mod_migrations {
    static void load( const JsonObject &jo );
    static void check( const mod_manager *mman = nullptr );
    static void reset();
};

class mod_manager
{
    public:
        using t_mod_list = std::vector<mod_id>;

        /** Notify once before discovery executes any Lua metadata.
         * The default displays an execution-risk notice. Embedders may supply
         * their own user-facing notification before creating this manager.
         */
        explicit mod_manager( std::function<void()> lua_execution_notice = {} );
        ~mod_manager();
        /**
         * Reload the map of available mods (@ref mod_map).
         * This also reloads the dependency tree.
         */
        void refresh_mod_list();

        std::vector<mod_id> all_mods() const;
        const MOD_INFORMATION *find_mod( const mod_id &id ) const;
        bool has_mod( const mod_id &id ) const;
        void write_catalog( JsonOut &out ) const;

        /**
         * Returns the dependency tree for the loaded mods.
         * @returns @ref dependency_tree
         */
        dependency_tree &get_tree();
        /**
         * Clear @ref mod_map and delete @ref dependency_tree.
         */
        void clear();
        /**
         * Copy the JSON and Lua files of the listed mods into the
         * given folder (output_base_path)
         * @param mods_to_copy A list (of idents) of mods whose
         * content should be copied.
         * @param output_base_path The folder where to put the copies.
         * The function creates a sub folder for each mod and
         * puts the files there. The original folder structure is
         * retained.
         */
        bool copy_mod_contents( const t_mod_list &mods_to_copy, const cata_path &output_base_path ) const;

        /**
         * Save list of mods that are active in that world to
         * the world folder.
         */
        void save_mods_list( const WORLD *world ) const;
        /**
         * Load list of mods that should be active in that
         * world.
         */
        void load_mods_list( WORLD *world ) const;
        /**
        * Handle mod migrations/removals.
        * Returns false if the player decided to back out of loading after encountering a missing mod.
        */
        bool check_mods_list( WORLD *world ) const;
        const t_mod_list &get_default_mods() const;
        bool set_default_mods( const t_mod_list &mods );
        const std::vector<mod_id> &get_usable_mods() const {
            return usable_mods;
        }

    private:
        // Make this accessible for now
        friend class mod_ui;
        friend class worldfactory;
        friend mod_id;
        /**
         * @returns path of a file in the world folder that contains
         * the list of mods that should be loaded for this world.
         */
        static cata_path get_mods_list_file( const WORLD *world );
        /**
         * Load all modinfo.json files (recursively) from the
         * given root.
         * @param path The root folder from which the modinfo
         * files are searched.
         */
        void load_mods_from( const cata_path &path );
        /**
         * Load all mod information from a json file.
         * (@see load_modfile)
         */
        void load_mod_info( const cata_path &info_file_path );
        /** Discover and merge a root Lua entry or an explicit MOD_INFO lua_entry. */
        void load_lua_platform_mod( const cata_path &root,
                                    const std::optional<std::string> &configured_entry = std::nullopt );
        /**
         * Load mod info from a json object. Put the loaded modinfo
         * directly into @ref mod_map.
         * @throws JsonError on all kind of errors.
         */
        void load_modfile( const JsonObject &jo, const cata_path &path );

        bool set_default_mods( const mod_id &ident );
        bool remove_misplaced_builtin_mods( WORLD *world, t_mod_list &active_mods ) const;

        std::function<void()> lua_execution_notice;
        bool lua_execution_notice_shown = false;

        pimpl<dependency_tree> tree;

        /**
         * The map of known mods, key is the mod ident.
         */
        std::map<mod_id, MOD_INFORMATION> mod_map;
        t_mod_list default_mods;

        std::vector<mod_id> usable_mods;

        void set_usable_mods();

    public:
        static std::optional<mod_id> find_mod_conflict( const mod_manager &mman,
                const mod_id &checked_mod, const std::vector<mod_id> &active_list );
};

template<typename src_id>
std::string get_origin( const std::vector<std::pair<src_id, mod_id>> &src,
                        const mod_manager *const mman )
{
    std::vector<std::string> origins;
    origins.reserve( src.size() );
    for( const std::pair<src_id, mod_id> &source : src ) {
        const MOD_INFORMATION *const mod = mman != nullptr ? mman->find_mod( source.second ) : nullptr;
        if( source.second.str() == "ccb" || source.second.str() == "Migrated_Core" ||
            ( mod != nullptr && mod->core ) ) {
            continue;
        }
        origins.push_back( string_format( "'%s'", mod != nullptr ? mod->name() : source.second.str() ) );
    }
    if( origins.empty() ) {
        return std::string();
    }
    std::string origin_str = enumerate_as_string( origins.begin(), origins.end(),
    []( const std::string & entry ) {
        return entry;
    }, enumeration_conjunction::arrow );
    return string_format( _( "Origin: %s" ), origin_str );
}

class mod_ui
{
    public:
        explicit mod_ui( mod_manager &mman );

        std::string get_information( const MOD_INFORMATION *mod );
        mod_manager &active_manager;
        dependency_tree &mm_tree;

        void try_add( const mod_id &mod_to_add,
                      std::vector<mod_id> &active_list,
                      bool confirm_trusted_lua = false );
        void try_rem( size_t selection, std::vector<mod_id> &active_list );
        void try_shift( char direction, size_t &selection, std::vector<mod_id> &active_list );

        std::optional<mod_id> find_mod_conflict( const mod_id &checked_mod,
                const std::vector<mod_id> &active_list );

        bool can_shift_up( size_t selection, const std::vector<mod_id> &active_list );
        bool can_shift_down( size_t selection, const std::vector<mod_id> &active_list );
};

#endif // CATA_SRC_MOD_MANAGER_H
