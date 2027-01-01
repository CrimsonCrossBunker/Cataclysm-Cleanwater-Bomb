#pragma once
#ifndef CATA_SRC_INIT_H
#define CATA_SRC_INIT_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <list>
#include <map>
#include <memory>
#include <string> // IWYU pragma: keep
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/mod_world_option.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonValue;
class mod_manager;
class options_manager;
struct WORLD;

namespace ccb::domains::registries
{
struct staged_mission_actions_buffer;
struct activity_type_catalog_state;
struct auto_note_settings_state;
struct auto_pickup_settings_state;
struct bionic_migrations_state;
struct mutation_group_catalog_state;
struct damage_order_catalog_state;
struct monster_adjustment_state;
struct magazine_compat_state;
struct spell_migration_catalog_state;
struct pending_spell_fields_state;
struct profession_blacklist_state;
struct vehicle_palette_registry;
struct effect_migration_catalog_state;
struct monster_whitelist_filter_state;
struct connect_group_catalog_state;
struct map_extras_catalog_state;
struct na_atlas_prewarm_state;
struct overmap_migration_catalog_state;
struct recipe_deferred_json_state;
struct requirement_catalog_state;
struct tname_segment_cache_state;
struct mod_migrations_state;
} // namespace ccb::domains::registries

namespace ccb::internal::dev_bridge_split
{
struct bridge_state;
} // namespace ccb::internal::dev_bridge_split

namespace ccb::internal::live_zeus_split
{
struct adapter_state;
} // namespace ccb::internal::live_zeus_split

namespace cata::lua_platform::loader_detail
{
struct bytecode_cache_store;
struct loader_session_state;
struct static_fb_cache_store;
} // namespace cata::lua_platform::loader_detail

class player_difficulty;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

/**
 * This class is used to load (and unload) the dynamic
 * (and moddable) data from json files.
 * There exists only one instance of this class, which
 * can be accessed with @ref get_instance
 *
 * Usage is basically this:
 * - Let user decide which world to play in.
 * - Call @ref unload_data (to unload data from a
 * previously loaded world, if any)
 * - Call @ref load_data_from_path(...) repeatedly with
 * different paths for the core data and all the mods
 * of the current world.
 * - Call @ref finalize_loaded_data when all mods have been
 * loaded.
 * - Play.
 *
 * The object initializes itself upon first usage.
 * It also unloads everything when the program ends.
 *
 *
 *
 * Porting stuff to json works like this:
 * - create a function
 *       void load_my_object(JsonObject &jo);
 * - Add an entry to @ref type_function_map (inside of @ref initialize)
 *   that calls the new function.
 * - Inside that function load the data from the json object.
 * You must also provide a reset function and add a call to
 * that function in @ref unload_data
 * - Optional: create a finalize function and call it from
 * @ref finalize_loaded_data
 * - Optional: create a function to check the consistency of
 * the loaded data and call this function from @ref check_consistency
 * - Than create json files.
 */
class DynamicDataLoader
{
    public:
        /**
         * JSON data dependent upon as-yet unparsed definitions
         * first: JSON source location, second: source identifier
         */
        using deferred_json = std::list<std::pair<JsonObject, std::string>>;

        using lua_data_loader = std::function<void( const std::string &, const cata_path & )>;

        void set_mod_load_order( const std::vector<mod_id> &mods );
        std::tuple<int, std::size_t, std::string_view> source_load_order( std::string_view source ) const;

    private:
        std::vector<mod_id> mod_load_order;
        bool finalized = false;
        std::uint64_t fingerprint_h1 = 0xcbf29ce484222325ULL;
        std::uint64_t fingerprint_h2 = 0x100000001b3f5a79ULL;
        std::uint64_t errors_at_load_start = 0;
        bool force_verification = false;
        void load_data_files( const cata_path &path, const std::string &src,
                              const lua_data_loader &load_ordered_lua, bool exclude_interactions );

        struct cached_streams;

        std::unique_ptr<cached_streams> stream_cache;

    protected:
        /**
         * Maps the type string (coming from json) to the
         * functor that loads that kind of object from json.
         */
        using type_string = std::string;
        using t_type_function_map =
            std::map<type_string, std::function<void( const JsonObject &, const std::string &, const cata_path &, const cata_path & )>>;
        using str_vec = std::vector<std::string>;
        t_type_function_map type_function_map;
        void add( const std::string &type, const std::function<void( const JsonObject & )> &f );
        void add( const std::string &type,
                  const std::function<void( const JsonObject &, const std::string & )> &f );
        void add( const std::string &type,
                  const std::function<void( const JsonObject &, const std::string &, const std::string &, const std::string & )>
                  &f );
        void add( const std::string &type,
                  const std::function<void( const JsonObject &, const std::string &, const cata_path &, const cata_path & )>
                  &f );
        /**
         * Load all the types from that json data.
         * @param jsin Might contain single object,
         * or an array of objects. Each object must have a
         * "type", that is part of the @ref type_function_map
         * @param src String identifier for mod this data comes from
         * @param ui Finalization status display.
         * @throws std::exception on all kind of errors.
         */
        void load_all_from_json( const JsonValue &jsin, const std::string &src,
                                 const cata_path &base_path, const cata_path &full_path );
        /**
         * Load a single object from a json object.
         * @param jo The json object to load the C++-object from.
         * @param src String identifier for mod this data comes from
         * @throws std::exception on all kind of errors.
         */
        void load_object( const JsonObject &jo, const std::string &src,
                          const cata_path &base_path = cata_path{},
                          const cata_path &full_path = cata_path{} );

        DynamicDataLoader();
        ~DynamicDataLoader();
        /**
         * Initializes @ref type_function_map
         */
        void initialize();
        /**
         * Check the consistency of all the loaded data.
         * May print a debugmsg if something seems wrong.
         * @param ui Finalization status display.
         */
        void check_consistency();

    public:
        /**
         * Returns the single instance of this class.
         */
        static DynamicDataLoader &get_instance();
        /**
         * Load all data from json files located in
         * the path (recursive).
         * @param path Either a folder (recursively load all
         * files with the extension .json), or a file (load only
         * that file, don't check extension).
         * @param src String identifier for mod this data comes from
         * @param ui Finalization status display.
         * @throws std::exception on all kind of errors.
         */
        /*@{*/
        void load_data_from_path( const cata_path &path, const std::string &src,
                                  const lua_data_loader &load_ordered_lua = {} );

        /**
         * Load native data recursively, excluding mod_interactions.
         * @param path A data directory or a single data file.
         * @param src String identifier for mod this data comes from.
         * @param load_ordered_lua Optional executor for .data.lua files in native file order.
         * @throws std::exception on all kind of errors.
         */
        /*@{*/
        void load_mod_data_from_path( const cata_path &path, const std::string &src,
                                      const lua_data_loader &load_ordered_lua = {} );
        /**
         * Load directories located within the given path if they are named after a currently loaded mod id.
         * @param path a folder.
         * @param src String identifier for mod this data comes from.
         * @throws std::exception on all kind of errors.
         */
        /*@{*/
        void load_mod_interaction_files_from_path(
            const std::vector<mod_id> &loaded_mods,
            options_manager *opts,
            const mod_manager *mman,
            const cata_path &path, const std::string &src,
            const mod_interaction_world_options &options = {},
            const lua_data_loader &load_lua = {},
            const lua_data_loader &load_ordered_lua = {} );
        void load_mod_interaction_files_from_path( const cata_path &path, const std::string &src,
                const mod_interaction_world_options &options = {},
                const lua_data_loader &load_lua = {},
                const lua_data_loader &load_ordered_lua = {} );
        /*@}*/
        /**
         * Deletes and unloads all the data previously loaded with
         * @ref load_data_from_path
         */
        void unload_data();
        /**
         * Called to finalize the loaded data. This should be called
         * after all the mods have been loaded.
         * It must be called once after loading all data.
         * It also checks the consistency of the loaded data with
         * @ref check_consistency
         * @param ui Finalization status display.
         * @throw std::exception if the loaded data is not valid. The
         * game should *not* proceed in that case.
         */
        /*@{*/
        void finalize_loaded_data( const WORLD *world );
        void finalize_loaded_data();
        /*@}*/

        void bind_options( options_manager *opts ) noexcept {
            options_ = opts;
        }
        void bind_mod_manager( const mod_manager *mman ) noexcept {
            mod_manager_ = mman;
        }
        void bind_world( const WORLD *world ) noexcept {
            bound_world_ = world;
        }
        void bind_runtime( ccb::sim::WorldRuntime *rt ) noexcept {
            bound_runtime_ = rt;
        }
        ccb::sim::WorldRuntime *runtime() const noexcept {
            return bound_runtime_;
        }
        options_manager *options() const noexcept {
            return options_;
        }

        /**
         * Loads and then removes entries from @param data
         */
        // With final_pass=false, retain unresolved entries for later dependencies.
        void load_deferred( deferred_json &data, bool final_pass = true );

        /**
         * Returns whether the data is finalized and ready to be utilized.
         */
        bool is_data_finalized() const {
            return finalized;
        }

        static std::string compute_setup_options_signature(
            const options_manager *opts, const WORLD *cur );
        void record_reusable_setup_stamp( std::vector<mod_id> canonical_mods,
                                          bool has_custom_world_mods,
                                          std::string language,
                                          std::string options_signature );
        bool can_reuse_finalized_setup( const std::vector<mod_id> &canonical_mods,
                                        bool has_custom_world_mods,
                                        std::string_view language,
                                        std::string_view options_signature ) const noexcept;
        bool has_reusable_setup_stamp() const noexcept {
            return finalized && reusable_setup_stamp_.valid;
        }
        void invalidate_reusable_setup_stamp() noexcept;

        /**
         * Get a possibly cached stream for deferred data loading. If the cached
         * stream is still in use by outside code, this returns a new stream to
         * avoid conflict of stream cursor. The stream cursor is not reset if a
         * cached stream is returned.
         */
        shared_ptr_fast<std::istream> get_cached_stream( const std::string &path );

        void record_loaded_content_file( std::string_view tag, const std::filesystem::path &path,
                                         std::uint64_t size, std::int64_t mtime_ms );
        void record_loaded_content_token( std::string_view tag, std::string_view value );

        class scoped_force_verification
        {
            public:
                scoped_force_verification();
                ~scoped_force_verification();
                scoped_force_verification( const scoped_force_verification & ) = delete;
                scoped_force_verification &operator=( const scoped_force_verification & ) = delete;

            private:
                bool previous_ = false;
        };

    private:
        void initialize_core_registrations();
        void initialize_world_registrations();
        void initialize_magic_and_misc_registrations();
        static void run_finalization_batch_1();
        static void run_consistency_batch_1( ccb::sim::WorldRuntime *rt );
        static void run_consistency_batch_2();
        static void unload_gameplay_and_creature_data();
        const mod_manager *resolve_mod_manager( const mod_manager *explicit_mman = nullptr ) const noexcept;
        struct reusable_setup_stamp {
            bool valid = false;
            bool has_custom_world_mods = false;
            std::vector<mod_id> canonical_mods;
            std::string language;
            std::string options_signature;
        };
        reusable_setup_stamp reusable_setup_stamp_;
        options_manager *options_ = nullptr;
        const mod_manager *mod_manager_ = nullptr;
        const WORLD *bound_world_ = nullptr;
        ccb::sim::WorldRuntime *bound_runtime_ = nullptr;
        std::shared_ptr<ccb::domains::registries::staged_mission_actions_buffer> staged_mission_actions_;
        std::shared_ptr<cata::lua_platform::loader_detail::loader_session_state> lua_loader_session_;
        // Persistent across DynamicDataLoader::unload_data() reloads.
        std::shared_ptr<cata::lua_platform::loader_detail::bytecode_cache_store> bytecode_cache_store_;
        std::shared_ptr<cata::lua_platform::loader_detail::static_fb_cache_store> static_fb_cache_store_;
        std::shared_ptr<ccb::internal::dev_bridge_split::bridge_state> dev_bridge_state_;
        std::uint64_t zone_type_revision_ = 1;
        std::tuple <
        std::shared_ptr<ccb::domains::registries::activity_type_catalog_state>,
            std::shared_ptr<ccb::domains::registries::bionic_migrations_state>,
            std::shared_ptr<ccb::domains::registries::mutation_group_catalog_state>,
            std::shared_ptr<ccb::domains::registries::damage_order_catalog_state>,
            std::shared_ptr<ccb::domains::registries::monster_adjustment_state>,
            std::shared_ptr<ccb::domains::registries::magazine_compat_state>,
            std::shared_ptr<ccb::domains::registries::spell_migration_catalog_state>,
            std::shared_ptr<ccb::domains::registries::pending_spell_fields_state>,
            std::shared_ptr<ccb::domains::registries::profession_blacklist_state>,
            std::shared_ptr<ccb::domains::registries::vehicle_palette_registry>,
            std::shared_ptr<ccb::domains::registries::effect_migration_catalog_state>,
            std::shared_ptr<ccb::domains::registries::monster_whitelist_filter_state>,
            std::shared_ptr<ccb::domains::registries::connect_group_catalog_state>,
            std::shared_ptr<ccb::domains::registries::map_extras_catalog_state>,
            std::shared_ptr<ccb::domains::registries::overmap_migration_catalog_state>,
            std::shared_ptr<ccb::domains::registries::recipe_deferred_json_state>,
            std::shared_ptr<ccb::domains::registries::requirement_catalog_state>,
            std::shared_ptr<ccb::domains::registries::tname_segment_cache_state>,
            std::shared_ptr<ccb::domains::registries::mod_migrations_state>,
            std::shared_ptr<player_difficulty>
            > domain_catalog_states_;
        // Persistent across DynamicDataLoader::unload_data() reloads.
        std::tuple <
        std::shared_ptr<ccb::domains::registries::auto_pickup_settings_state>,
            std::shared_ptr<ccb::domains::registries::auto_note_settings_state>,
            std::shared_ptr<ccb::domains::registries::na_atlas_prewarm_state>,
            std::shared_ptr<ccb::internal::live_zeus_split::adapter_state>
            > persistent_domain_states_;

    public:
        template<typename State>
        State &domain_state() {
            auto &slot = std::get<std::shared_ptr<State>>( domain_catalog_states_ );
            if( !slot ) {
                slot = std::make_shared<State>();
            }
            return *slot;
        }
        template<typename State>
        State *find_domain_state() const noexcept {
            return std::get<std::shared_ptr<State>>( domain_catalog_states_ ).get();
        }
        template<typename State>
        State &persistent_domain_state() {
            auto &slot = std::get<std::shared_ptr<State>>( persistent_domain_states_ );
            if( !slot ) {
                slot = std::make_shared<State>();
            }
            return *slot;
        }
        template<typename State>
        State *find_persistent_domain_state() const noexcept {
            return std::get<std::shared_ptr<State>>( persistent_domain_states_ ).get();
        }
        const std::shared_ptr<ccb::domains::registries::staged_mission_actions_buffer> &
        staged_mission_actions_buffer_ptr() const noexcept {
            return staged_mission_actions_;
        }
        void set_staged_mission_actions_buffer_ptr(
            std::shared_ptr<ccb::domains::registries::staged_mission_actions_buffer> buffer ) noexcept {
            staged_mission_actions_ = std::move( buffer );
        }
        const std::shared_ptr<cata::lua_platform::loader_detail::loader_session_state> &
        lua_loader_session_ptr() const noexcept {
            return lua_loader_session_;
        }
        void set_lua_loader_session_ptr(
            std::shared_ptr<cata::lua_platform::loader_detail::loader_session_state> state ) noexcept {
            lua_loader_session_ = std::move( state );
        }
        const std::shared_ptr<cata::lua_platform::loader_detail::bytecode_cache_store> &
        bytecode_cache_store_ptr() const noexcept {
            return bytecode_cache_store_;
        }
        void set_bytecode_cache_store_ptr(
            std::shared_ptr<cata::lua_platform::loader_detail::bytecode_cache_store> store ) noexcept {
            bytecode_cache_store_ = std::move( store );
        }
        const std::shared_ptr<cata::lua_platform::loader_detail::static_fb_cache_store> &
        static_fb_cache_store_ptr() const noexcept {
            return static_fb_cache_store_;
        }
        void set_static_fb_cache_store_ptr(
            std::shared_ptr<cata::lua_platform::loader_detail::static_fb_cache_store> store ) noexcept {
            static_fb_cache_store_ = std::move( store );
        }
        const std::shared_ptr<ccb::internal::dev_bridge_split::bridge_state> &
        dev_bridge_state_ptr() const noexcept {
            return dev_bridge_state_;
        }
        void set_dev_bridge_state_ptr(
            std::shared_ptr<ccb::internal::dev_bridge_split::bridge_state> state ) noexcept {
            dev_bridge_state_ = std::move( state );
        }
        std::uint64_t &zone_type_revision() noexcept {
            return zone_type_revision_;
        }
};

#endif // CATA_SRC_INIT_H
