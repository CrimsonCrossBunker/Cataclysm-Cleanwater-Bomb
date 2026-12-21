#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"

#include "domains/systems/cata_path.h"
#include "domains/character/pimpl.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <iterator>
#include <iostream>
#include <string_view>
#include <system_error>

#include "domains/systems/builtin_mods.h" // IWYU pragma: keep
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h" // IWYU pragma: keep
#include "domains/systems/filesystem.h"
#include "domains/systems/get_version.h"
#include "domains/systems/json.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/game/worldfactory.h"

static constexpr std::size_t LUA_PLATFORM_DIAGNOSTIC_LIMIT = 4096;

static std::string bounded_lua_platform_diagnostic( const std::string &reason )
{
    std::string result = reason;
    std::replace( result.begin(), result.end(), '\0', '?' );
    static constexpr std::string_view suffix = "…[diagnostic truncated]";
    if( result.size() > LUA_PLATFORM_DIAGNOSTIC_LIMIT ) {
        result.resize( LUA_PLATFORM_DIAGNOSTIC_LIMIT - suffix.size() );
        result += std::string( suffix );
    }
    return result;
}

static bool path_is_within( const std::filesystem::path &path,
                            const std::filesystem::path &directory )
{
    const std::filesystem::path normalized_path = path.lexically_normal();
    const std::filesystem::path normalized_directory = directory.lexically_normal();
    auto path_it = normalized_path.begin();
    auto directory_it = normalized_directory.begin();
    while( directory_it != normalized_directory.end() ) {
        if( path_it == normalized_path.end() || *path_it != *directory_it ) {
            return false;
        }
        ++path_it;
        ++directory_it;
    }
    return true;
}

static bool is_manifest_builtin_root( const MOD_INFORMATION &mod )
{
    const std::filesystem::path builtin_root =
        PATH_INFO::moddir().get_unrelative_path().lexically_normal();
    const cata_path &source_root = mod.mod_root_path.empty() ? mod.path : mod.mod_root_path;
    const std::filesystem::path source_path = source_root.get_unrelative_path().lexically_normal();
    if( !path_is_within( source_path, builtin_root ) ) {
        return false;
    }
    const std::string relative_root =
        source_path.lexically_relative( builtin_root ).generic_u8string();
    return std::find( builtin_mod_roots.begin(), builtin_mod_roots.end(), relative_root ) !=
           builtin_mod_roots.end();
}

bool is_unexpected_builtin_mod( const MOD_INFORMATION &mod )
{
    if( test_mode || !builtin_mod_manifest_available ||
        mod.ident.str().find( '#' ) != std::string::npos ) {
        return false;
    }
    if( std::find( builtin_mod_ids.begin(), builtin_mod_ids.end(), mod.ident.str() ) !=
        builtin_mod_ids.end() ) {
        return false;
    }
    if( is_manifest_builtin_root( mod ) ) {
        return false;
    }
    const cata_path &source_root = mod.mod_root_path.empty() ? mod.path : mod.mod_root_path;
    return path_is_within( source_root.get_unrelative_path(),
                           PATH_INFO::moddir().get_unrelative_path() );
}

std::string get_mod_error_source( std::string_view src, const mod_manager *const mman )
{
    if( src == "core" || src == "custom" || mman == nullptr ) {
        return {};
    }

    const mod_id base_mod = get_mod_base_id_from_src( mod_id( std::string( src ) ) );
    const MOD_INFORMATION *const mod_ptr = mman->has_mod( base_mod ) ? mman->find_mod(
            base_mod ) : nullptr;
    if( mod_ptr == nullptr ) {
        return {};
    }

    const MOD_INFORMATION &mod = *mod_ptr;
    std::string result = string_format( _( "Mod source: %s [%s]" ), mod.name(), mod.ident.str() );
    if( !builtin_mod_manifest_available ) {
        return result;
    }

    const bool is_builtin =
        std::find( builtin_mod_ids.begin(), builtin_mod_ids.end(), mod.ident.str() ) !=
        builtin_mod_ids.end() || is_manifest_builtin_root( mod );
    if( is_builtin ) {
        return result + "\n" + string_format( _( "Game version: %s" ), getVersionString() );
    }

    result += "\n";
    result += _( "This error may originate from a third-party mod." );
    if( !mod.version.empty() ) {
        result += "\n" + string_format( _( "Mod version: %s" ), mod.version );
    }
    return result;
}

mod_id get_mod_base_id_from_src( mod_id src )
{
    mod_id base_mod_id;
    size_t split_loc = src.str().find( '#' );
    if( split_loc == std::string::npos ) {
        return canonical_mod_id( src );
    } else {
        return canonical_mod_id( mod_id( src.str().substr( 0, split_loc ) ) );
    }
}

const MOD_INFORMATION *mod_manager::find_mod( const mod_id &id ) const
{
    const auto iter = mod_map.find( get_mod_base_id_from_src( id ) );
    return iter != mod_map.end() ? &iter->second : nullptr;
}

bool mod_manager::has_mod( const mod_id &id ) const
{
    return mod_map.count( canonical_mod_id( id ) ) > 0;
}

std::string MOD_INFORMATION::name() const
{
    if( name_.empty() ) {
        // "No name" gets confusing if many mods have no name
        //~ name of a mod that has no name entry, (%s is the mods identifier)
        return string_format( _( "No name (%s)" ), ident.c_str() );
    } else {
        return name_.translated();
    }
}

// These accessors are to delay the initialization of the strings in the respective containers until after gettext is initialized.
const std::vector<std::pair<std::string, translation>> &get_mod_list_categories()
{
    static const std::vector<std::pair<std::string, translation>> mod_list_categories = {
        {"total_conversion", to_translation( "TOTAL CONVERSIONS" )},
        {"content", to_translation( "CORE CONTENT PACKS" )},
        {"items", to_translation( "ITEM ADDITION MODS" )},
        {"creatures", to_translation( "CREATURE MODS" )},
        {"misc_additions", to_translation( "MISC ADDITIONS" )},
        {"buildings", to_translation( "BUILDINGS MODS" )},
        {"vehicles", to_translation( "VEHICLE MODS" )},
        {"rebalance", to_translation( "REBALANCING MODS" )},
        {"magical", to_translation( "MAGICAL MODS" )},
        {"item_exclude", to_translation( "ITEM EXCLUSION MODS" )},
        {"monster_exclude", to_translation( "MONSTER EXCLUSION MODS" )},
        {"graphical", to_translation( "GRAPHICAL MODS" )},
        {"accessibility", to_translation( "ACCESSIBILITY MODS" )},
        {"", to_translation( "NO CATEGORY" )}
    };

    return mod_list_categories;
}

const std::vector<std::pair<std::string, translation>> &get_mod_list_tabs()
{
    static const std::vector<std::pair<std::string, translation>> mod_list_tabs = {
        {"tab_default", to_translation( "Default" )},
        {"tab_blacklist", to_translation( "Blacklist" )},
        {"tab_balance", to_translation( "Balance" )}
    };

    return mod_list_tabs;
}

const std::map<std::string, std::string> &get_mod_list_cat_tab()
{
    static const std::map<std::string, std::string> mod_list_cat_tab = {
        {"item_exclude", "tab_blacklist"},
        {"monster_exclude", "tab_blacklist"},
        {"rebalance", "tab_balance"}
    };

    return mod_list_cat_tab;
}

static void show_lua_execution_notice()
{
    const std::string message = _(
                                    "Lua Mods are executable programs with access to your files and system.  "
                                    "Cataclysm: Cleanwater Bomb does not sandbox them or protect your system from their actions.\n\n"
                                    "Reading the Mod list can already execute mod.lua metadata, before a Mod "
                                    "is selected for a world.  Only install Mods you choose to trust.  "
                                    "Native libraries can also crash the game.\n\n"
                                    "Continuing will scan the installed Lua Mods.  This notice appears once "
                                    "per game session." );
#if !defined(HEADLESS)
    if( !test_mode ) {
        // The manager is constructed before load_static_data initializes
        // keybindings. Accept a raw key instead of requiring CONFIRM/QUIT.
        ccb::sim::prompts::notify_gameplay_popup_getkey(
            "mod_manager::execution_notice",
            message + "\n\n" + _( "Press any key to continue." ) );
        return;
    }
#endif
    // --check-mods sets test_mode without initializing the UI. It must still
    // receive the execution notice, just like a headless launcher.
    std::cerr << message << std::endl;
}

mod_manager::mod_manager( std::function<void()> execution_notice ) :
    lua_execution_notice( execution_notice ? std::move( execution_notice ) :
                          show_lua_execution_notice )
{
    refresh_mod_list();
    set_usable_mods();
}

mod_manager::~mod_manager() = default;

std::vector<mod_id> mod_manager::all_mods() const
{
    std::vector<mod_id> result;
    std::transform( mod_map.begin(), mod_map.end(),
    std::back_inserter( result ), []( const decltype( mod_manager::mod_map )::value_type & pair ) {
        return pair.first;
    } );
    return result;
}

void mod_manager::write_catalog( JsonOut &out ) const
{
    out.start_array();
    const auto &categories = get_mod_list_categories();
    for( const auto &[id, mod] : mod_map ) {
        out.start_object();
        out.member( "id", id.str() );
        out.member( "path", mod.path.get_unrelative_path().generic_u8string() );
        const int category = mod.category.first;
        out.member( "category", category < 0 ? std::string() :
                    categories[static_cast<std::size_t>( category )].first );
        out.member( "dependencies", mod.dependencies );
        out.member( "conflicts", mod.conflicts );
        out.member( "obsolete", mod.obsolete );
        std::set<mod_id> interactions;
        const cata_path interaction_root = mod.path / "mod_interactions";
        if( dir_exist( interaction_root.get_unrelative_path() ) ) {
            for( const cata_path &folder : get_directories( interaction_root, false ) ) {
                interactions.insert( canonical_mod_id( mod_id(
                        folder.get_relative_path().filename().u8string() ) ) );
            }
        }
        out.member( "interactions", interactions );
        if( !mod.lua_platform_error.empty() ) {
            out.member( "lua_error", mod.lua_platform_error );
        }
        out.end_object();
    }
    out.end_array();
}

namespace
{

struct validated_lua_mod_metadata {
    std::vector<mod_id> dependencies;
    std::set<std::string> authors;
    std::vector<mod_id> conflicts;
    std::set<std::string> maintainers;
    std::set<std::string> loading_images;
    std::filesystem::path data_path;
    std::optional<std::pair<int, translation>> category;
};

bool prepare_lua_mod_rejection( const cata_path &root, const std::string &default_id,
                                const std::string &unbounded_reason,
                                const std::vector<MOD_INFORMATION *> &legacy_mods,
                                const std::map<mod_id, MOD_INFORMATION> &mod_map,
                                MOD_INFORMATION &diagnostic, std::string &diagnostic_name )
{
    const std::string reason = bounded_lua_platform_diagnostic( unbounded_reason );
    DebugLog( D_WARNING, D_MAIN ) << "Rejected Lua-first Mod at " << root << ": " << reason;
    if( legacy_mods.size() == 1 ) {
        MOD_INFORMATION &hybrid = *legacy_mods.front();
        hybrid.lua_platform_version = 0;
        hybrid.lua_load_with_data = false;
        hybrid.lua_ordered_data_files = false;
        hybrid.lua_platform_error = reason;
        hybrid.lua_platform_entry = cata_path();
        hybrid.lua_world_options.clear();
        hybrid.lua_interaction_world_options.clear();
        hybrid.mod_root_path = root;
        return false;
    }
    std::string diagnostic_base = default_id.empty() ? "lua_platform_candidate" : default_id;
    std::replace( diagnostic_base.begin(), diagnostic_base.end(), '#', '_' );
    if( diagnostic_base.empty() ) {
        diagnostic_base = "lua_platform_candidate";
    }
    std::string diagnostic_ident = diagnostic_base;
    std::size_t suffix = 1;
    while( mod_map.count( mod_id( diagnostic_ident ) ) > 0 ) {
        diagnostic_ident = diagnostic_base + "_lua_platform_rejected_" + std::to_string( suffix++ );
    }
    const mod_id diagnostic_id( diagnostic_ident );
    diagnostic.ident = diagnostic_id;
    diagnostic_name = diagnostic_ident == default_id ? default_id :
                      diagnostic_base + " (rejected Lua-first candidate)";
    const size_t default_category = get_mod_list_categories().size() - 1;
    diagnostic.category = { static_cast<int>( default_category ),
                            get_mod_list_categories()[default_category].second
                          };
    diagnostic.path = root;
    diagnostic.mod_root_path = root;
    diagnostic.lua_platform_entry = root / "main.lua";
    diagnostic.lua_platform_version =
        ccb::sim::scripting::active_domain_script_port().platform_version();
    diagnostic.lua_platform_error = reason;
    return true;
}

bool validate_lua_mod_core_fields( const ccb::sim::scripting::ModDefinition &definition,
                                   const std::string &ident_string, const mod_id &ident,
                                   validated_lua_mod_metadata &meta, std::string &rejection )
{
    if( definition.name_set &&
        ( definition.name.empty() || definition.name.size() > 512 ||
          definition.name.find( '\0' ) != std::string::npos ) ) {
        rejection = "Mod display name must contain between 1 and 512 bytes";
        return false;
    }
    if( definition.version_set &&
        ( definition.version.empty() || definition.version.size() > 128 ||
          definition.version.find( '\0' ) != std::string::npos ) ) {
        rejection = "Mod version must contain between 1 and 128 bytes";
        return false;
    }
    if( definition.description_set &&
        ( definition.description.size() > 4096 ||
          definition.description.find( '\0' ) != std::string::npos ) ) {
        rejection = "Mod description cannot exceed 4096 bytes or contain NUL";
        return false;
    }
    if( definition.category_set &&
        ( definition.category.empty() || definition.category.size() > 128 ||
          definition.category.find( '\0' ) != std::string::npos ) ) {
        rejection = "Mod category must contain between 1 and 128 bytes";
        return false;
    }
    if( ident_string.find( '#' ) != std::string::npos ) {
        rejection = "Mod id '" + ident_string + "' contains illegal '#' character";
        return false;
    }
    meta.dependencies.reserve( definition.dependencies.size() );
    for( const std::string &dependency_string : definition.dependencies ) {
        if( dependency_string.empty() || dependency_string.size() > 256 ||
            dependency_string.find( '#' ) != std::string::npos ||
            dependency_string.find( '\0' ) != std::string::npos ) {
            rejection = "invalid dependency id '" + dependency_string + "'";
            return false;
        }
        const mod_id dependency( dependency_string );
        if( dependency == ident ) {
            rejection = "Mod specifies itself as a dependency";
            return false;
        }
        if( std::find( meta.dependencies.begin(), meta.dependencies.end(),
                       dependency ) != meta.dependencies.end() ) {
            rejection = "duplicate dependency id '" + dependency_string + "'";
            return false;
        }
        meta.dependencies.push_back( dependency );
    }
    for( const std::string &author : definition.authors ) {
        if( author.empty() || author.size() > 256 || author.find( '\0' ) != std::string::npos ) {
            rejection = "Mod authors must contain between 1 and 256 bytes";
            return false;
        }
        if( !meta.authors.insert( author ).second ) {
            rejection = "duplicate Mod author '" + author + "'";
            return false;
        }
    }
    return true;
}

bool validate_lua_mod_extra_fields( const ccb::sim::scripting::ModDefinition &definition,
                                    const std::string &ident_string,
                                    validated_lua_mod_metadata &meta, std::string &rejection )
{
    std::set<mod_id> unique_conflicts;
    if( definition.conflicts ) {
        for( const std::string &conflict : *definition.conflicts ) {
            if( conflict.empty() || conflict.size() > 256 ||
                conflict.find( '#' ) != std::string::npos || conflict.find( '\0' ) != std::string::npos ||
                conflict == ident_string || !unique_conflicts.emplace( conflict ).second ) {
                rejection = "invalid or duplicate conflict id '" + conflict + "'";
                return false;
            }
            meta.conflicts.emplace_back( conflict );
        }
    }
    if( definition.maintainers ) {
        for( const std::string &maintainer : *definition.maintainers ) {
            if( maintainer.empty() || maintainer.size() > 256 ||
                maintainer.find( '\0' ) != std::string::npos ||
                !meta.maintainers.insert( maintainer ).second ) {
                rejection = "invalid or duplicate Mod maintainer '" + maintainer + "'";
                return false;
            }
        }
    }
    if( definition.loading_images ) {
        for( const std::string &image : *definition.loading_images ) {
            if( image.empty() || image.size() > 256 || image.find_first_of( "/\\" ) != std::string::npos ||
                image.find( '\0' ) != std::string::npos || !meta.loading_images.insert( image ).second ) {
                rejection = "invalid or duplicate Mod loading image filename '" + image + "'";
                return false;
            }
        }
    }
    meta.data_path = std::filesystem::u8path( definition.data_path );
    if( meta.data_path.has_root_path() || definition.data_path.find( '\0' ) != std::string::npos ) {
        rejection = "Mod data_path must be relative to the Mod directory";
        return false;
    }
    if( definition.category_set ) {
        const auto found = std::find_if(
                               get_mod_list_categories().begin(),
                               get_mod_list_categories().end(),
        [&definition]( const auto & entry ) {
            return entry.first == definition.category;
        } );
        if( found == get_mod_list_categories().end() ) {
            rejection = "unknown Mod category '" + definition.category + "'";
            return false;
        }
        meta.category = std::make_pair(
                            static_cast<int>( std::distance( get_mod_list_categories().begin(), found ) ),
                            found->second );
    }
    return true;
}

bool resolve_lua_mod_entry( const cata_path &root,
                            const ccb::sim::scripting::ModDefinition &definition,
                            const std::string_view platform_error, cata_path &entry,
                            std::string &rejection )
{
    namespace fs = std::filesystem;
    const std::string entry_string = definition.entry_set ? definition.entry : "main.lua";
    const fs::path relative_entry = fs::u8path( entry_string );
    entry = root / relative_entry;
    if( ( definition.ordered_data_files || !definition.world_options.empty() ||
          !definition.interaction_world_options.empty() ) && !definition.entry_set &&
        !file_exist( entry ) ) {
        entry = cata_path();
        return true;
    }
    if( !platform_error.empty() ) {
        return true;
    }
    if( entry_string.empty() || entry_string.size() > 4096 ||
        entry_string.find( '\0' ) != std::string::npos || relative_entry.is_absolute() ) {
        rejection = "entry must be a non-empty relative path";
        return false;
    }
    std::error_code filesystem_error;
    const fs::path canonical_root = fs::canonical( root.get_unrelative_path(), filesystem_error );
    if( filesystem_error ) {
        rejection = "cannot resolve Mod root: " + filesystem_error.message();
        return false;
    }
    const fs::path canonical_entry = fs::canonical( entry.get_unrelative_path(), filesystem_error );
    if( filesystem_error || !path_is_within( canonical_entry, canonical_root ) ) {
        rejection = "entry escapes the Mod root or cannot be resolved";
        return false;
    }
    if( !fs::is_regular_file( canonical_entry, filesystem_error ) || filesystem_error ) {
        rejection = "entry is not a regular file";
        return false;
    }
    return true;
}

void apply_lua_mod_public_metadata( MOD_INFORMATION &mod, const cata_path &root,
                                    ccb::sim::scripting::ModDefinition &definition,
                                    validated_lua_mod_metadata &meta, cata_path entry,
                                    std::string platform_error )
{
    if( !meta.data_path.empty() ) {
        mod.path = root / meta.data_path;
    }
    if( definition.description_set ) {
        mod.description = definition.localized_description ?
                          *definition.localized_description :
                          no_translation( definition.description );
    }
    if( definition.version_set ) {
        mod.version = definition.version;
    }
    if( definition.authors_set ) {
        mod.authors = std::move( meta.authors );
    }
    if( definition.dependencies_set ) {
        mod.dependencies = std::move( meta.dependencies );
    }
    if( definition.conflicts ) {
        mod.conflicts = std::move( meta.conflicts );
    }
    if( definition.maintainers ) {
        mod.maintainers = std::move( meta.maintainers );
    }
    if( definition.loading_images ) {
        mod.loading_images = std::move( meta.loading_images );
    }
    if( definition.disable_other_loading_screens ) {
        mod.disable_other_loading_screens = *definition.disable_other_loading_screens;
    }
    if( definition.core_set ) {
        mod.core = definition.core;
    }
    if( definition.obsolete ) {
        mod.obsolete = *definition.obsolete;
    }
    mod.mod_root_path = root;
    mod.lua_platform_entry = std::move( entry );
    mod.lua_load_with_data = definition.load_with_data;
    if( definition.ordered_data_files_set ) {
        mod.lua_ordered_data_files = definition.ordered_data_files;
    }
    mod.lua_world_options = std::move( definition.world_options );
    mod.lua_interaction_world_options = std::move( definition.interaction_world_options );
    mod.lua_platform_version = ccb::sim::scripting::active_domain_script_port().platform_version();
    mod.lua_platform_error = std::move( platform_error );
}

std::vector<MOD_INFORMATION *> find_legacy_mods_for_root(
    const cata_path &root, std::map<mod_id, MOD_INFORMATION> &mod_map )
{
    std::vector<MOD_INFORMATION *> legacy_mods;
    for( auto &known : mod_map ) {
        const cata_path &known_root = known.second.mod_root_path.empty() ?
                                      known.second.path : known.second.mod_root_path;
        if( path_is_within( known_root.get_unrelative_path().lexically_normal(),
                            root.get_unrelative_path().lexically_normal() ) ) {
            legacy_mods.push_back( &known.second );
        }
    }
    return legacy_mods;
}

} // namespace

void mod_manager::load_lua_platform_mod( const cata_path &root,
        const std::optional<std::string> &configured_entry )
{
    const std::string default_id = root.get_relative_path().filename().u8string();
    ccb::sim::scripting::ModDefinition definition;
    const bool has_metadata = file_exist( root / "mod.lua" );
    std::string platform_error;

    if( !has_metadata && configured_entry ) {
        definition.entry = *configured_entry;
        definition.entry_set = true;
    }

    std::vector<MOD_INFORMATION *> legacy_mods = find_legacy_mods_for_root( root, mod_map );

    const auto record_rejection = [&]( const std::string & unbounded_reason ) {
        MOD_INFORMATION diagnostic;
        std::string diagnostic_name;
        if( prepare_lua_mod_rejection( root, default_id, unbounded_reason, legacy_mods, mod_map,
                                       diagnostic, diagnostic_name ) ) {
            diagnostic.name_ = no_translation( diagnostic_name );
            const mod_id diagnostic_id = diagnostic.ident;
            mod_map.emplace( diagnostic_id, std::move( diagnostic ) );
        }
    };

    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port();
    if( !script_port.is_enabled() ) {
        record_rejection( "Lua-first Platform is not enabled in this build" );
        return;
    }

    if( !lua_execution_notice_shown ) {
        lua_execution_notice();
        lua_execution_notice_shown = true;
    }

    if( has_metadata ) {
        if( !script_port.read_mod_definition( root.get_unrelative_path(), definition,
                                              platform_error ) ) {
            record_rejection( platform_error );
            return;
        }
    }

    const bool use_legacy_id = !definition.id_set && legacy_mods.size() == 1;
    const std::string ident_string = use_legacy_id ? legacy_mods.front()->ident.str() :
                                     ( definition.id_set ? definition.id : default_id );
    if( ident_string.empty() || ident_string.size() > 256 ||
        ident_string.find( '\0' ) != std::string::npos ) {
        record_rejection( "Mod id must contain between 1 and 256 bytes" );
        return;
    }

    const mod_id ident( ident_string );
    validated_lua_mod_metadata meta;
    std::string rejection;
    if( !validate_lua_mod_core_fields( definition, ident_string, ident, meta, rejection ) ||
        !validate_lua_mod_extra_fields( definition, ident_string, meta, rejection ) ) {
        record_rejection( rejection );
        return;
    }

    cata_path entry;
    if( !resolve_lua_mod_entry( root, definition, platform_error, entry, rejection ) ) {
        record_rejection( rejection );
        return;
    }

    if( legacy_mods.size() > 1 ) {
        record_rejection( "Mod root contains more than one legacy MOD_INFO" );
        return;
    }
    if( legacy_mods.size() == 1 ) {
        MOD_INFORMATION &hybrid = *legacy_mods.front();
        if( hybrid.ident != ident ) {
            record_rejection( "Platform id '" + ident_string +
                              "' conflicts with legacy id '" + hybrid.ident.str() + "'" );
            return;
        }
        if( definition.name_set ) {
            hybrid.name_ = definition.localized_name ?
                           *definition.localized_name :
                           no_translation( definition.name );
        }
        if( meta.category ) {
            hybrid.category = *meta.category;
        }
        apply_lua_mod_public_metadata( hybrid, root, definition, meta, std::move( entry ),
                                       std::move( platform_error ) );
        return;
    }

    if( mod_map.count( ident ) > 0 ) {
        record_rejection( "another Mod already uses id '" + ident_string + "'" );
        return;
    }

    MOD_INFORMATION mod;
    mod.ident = ident;
    mod.name_ = definition.name_set ?
                ( definition.localized_name ?
                  *definition.localized_name :
                  no_translation( definition.name ) ) :
                no_translation( ident_string );
    const size_t default_category = get_mod_list_categories().size() - 1;
    mod.category = meta.category.value_or( std::make_pair(
            static_cast<int>( default_category ),
            get_mod_list_categories()[default_category].second ) );
    mod.path = root;
    apply_lua_mod_public_metadata( mod, root, definition, meta, std::move( entry ),
                                   std::move( platform_error ) );
    mod_map.emplace( ident, std::move( mod ) );
}
