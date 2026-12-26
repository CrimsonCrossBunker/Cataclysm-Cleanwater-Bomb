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
#include <iostream>
#include <memory>
#include <queue>
#include <string_view>

#include "domains/systems/builtin_mods.h" // IWYU pragma: keep
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/game/worldfactory.h"

struct ccb::domains::registries::mod_migrations_state {
    std::map<mod_id, mod_id> migrated_mods;
    std::map<mod_id, translation> removed_mods;
};

static const mod_id MOD_INFORMATION_dev_default( "dev:default" );
static const mod_id MOD_INFORMATION_user_default( "user:default" );

static const std::string MOD_SEARCH_FILE( "modinfo.json" );

void mod_migrations::load( const JsonObject &jo )
{
    ccb::domains::registries::mod_migrations_state &state =
        DynamicDataLoader::get_instance().domain_state<ccb::domains::registries::mod_migrations_state>();
    const mod_id old_id( jo.get_string( "id" ) );
    if( jo.has_string( "new_id" ) ) {
        const mod_id new_id( jo.get_string( "new_id" ) );
        state.migrated_mods[ old_id ] = new_id;
    } else {
        translation removal_reason;
        jo.read( "removal_reason", removal_reason );
        state.removed_mods[ old_id ] = removal_reason;
    }
}

void mod_migrations::reset()
{
    if( ccb::domains::registries::mod_migrations_state *state =
            DynamicDataLoader::get_instance().find_domain_state<ccb::domains::registries::mod_migrations_state>() ) {
        state->migrated_mods.clear();
        state->removed_mods.clear();
    }
}

void mod_migrations::check( const mod_manager *mman )
{
    if( mman == nullptr ) {
        return;
    }
    const ccb::domains::registries::mod_migrations_state *state =
        DynamicDataLoader::get_instance().find_domain_state<ccb::domains::registries::mod_migrations_state>();
    if( state == nullptr ) {
        return;
    }
    for( const auto &migration : state->migrated_mods ) {
        if( !mman->has_mod( migration.second ) ) {
            debugmsg( "mod_migration from '%s' specifies invalid new_id '%s'", migration.first.c_str(),
                      migration.second.c_str() );
        }
    }
}

dependency_tree &mod_manager::get_tree()
{
    return *tree;
}

void mod_manager::clear()
{
    tree->clear();
    mod_map.clear();
    default_mods.clear();
    mod_migrations::reset();
}

void mod_manager::refresh_mod_list()
{
    clear();

    if( !dir_exist( PATH_INFO::user_moddir() ) ) {
        assure_dir_exist( PATH_INFO::user_moddir() );
    }

    std::map<mod_id, std::vector<mod_id>> mod_dependency_map;
    load_mods_from( PATH_INFO::moddir() );
    load_mods_from( PATH_INFO::user_moddir_path() );

    if( file_exist( PATH_INFO::mods_dev_default() ) ) {
        load_mod_info( PATH_INFO::mods_dev_default() );
    }
    if( file_exist( PATH_INFO::mods_user_default() ) ) {
        load_mod_info( PATH_INFO::mods_user_default() );
    }

    // Apply aliases after both JSON and Lua metadata have been discovered,
    // before default lists and the dependency graph consume their IDs.
    for( auto &entry : mod_map ) {
        canonicalize_mod_list( entry.second.dependencies );
        canonicalize_mod_list( entry.second.conflicts );
    }

    if( !set_default_mods( MOD_INFORMATION_user_default ) ) {
        set_default_mods( MOD_INFORMATION_dev_default );
    }
    for( auto &elem : mod_map ) {
        const auto &deps = elem.second.dependencies;
        mod_dependency_map[elem.second.ident] = std::vector<mod_id>( deps.begin(), deps.end() );
    }
    tree->init( mod_dependency_map );
}

bool mod_manager::set_default_mods( const mod_id &ident )
{
    // can't use string_id::is_valid as the global mod_manger instance does not exist yet
    const auto iter = mod_map.find( ident );
    if( iter == mod_map.end() ) {
        return false;
    }
    const MOD_INFORMATION &mod = iter->second;
    auto deps = std::vector<mod_id>( mod.dependencies.begin(), mod.dependencies.end() );
    default_mods = deps;
    return true;
}

namespace
{
bool should_skip_mod_subdir( const std::filesystem::path &dir_path )
{
    const std::string name = dir_path.filename().generic_u8string();
    static constexpr std::array<std::string_view, 13> skipped = {
        ".git", ".hg", ".svn", "gfx", "sound", "sounds", "fonts",
        "lang", "locale", "locales", "node_modules", "__pycache__", "obj-lua"
    };
    return std::find( skipped.begin(), skipped.end(), name ) != skipped.end();
}

void collect_mod_dirs( const cata_path &dir, const int depth,
                       std::vector<cata_path> &json_modinfos,
                       std::vector<cata_path> &lua_mod_dirs )
{
    constexpr int max_mod_scan_depth = 6;
    const bool has_modinfo = file_exist( dir / MOD_SEARCH_FILE );
    if( has_modinfo ) {
        json_modinfos.push_back( dir / MOD_SEARCH_FILE );
    }
    const bool has_lua_mod =
        depth > 0 && ( file_exist( dir / "main.lua" ) || file_exist( dir / "mod.lua" ) );
    if( has_lua_mod ) {
        lua_mod_dirs.push_back( dir );
    }
    if( has_modinfo || has_lua_mod || depth >= max_mod_scan_depth ) {
        return;
    }
    std::vector<cata_path> subdirs = get_directories( dir, false );
    std::sort( subdirs.begin(), subdirs.end(), []( const cata_path & a, const cata_path & b ) {
        return a.get_unrelative_path() < b.get_unrelative_path();
    } );
    for( const cata_path &sub : subdirs ) {
        if( !should_skip_mod_subdir( sub.get_unrelative_path() ) ) {
            collect_mod_dirs( sub, depth + 1, json_modinfos, lua_mod_dirs );
        }
    }
}
} // namespace

void mod_manager::load_mods_from( const cata_path &path )
{
    if( !dir_exist( path.get_unrelative_path() ) ) {
        return; // don't try to enumerate non-existing directories
    }
    std::vector<cata_path> json_modinfos;
    std::vector<cata_path> lua_mod_dirs;
    collect_mod_dirs( path, 0, json_modinfos, lua_mod_dirs );
    for( const cata_path &modinfo : json_modinfos ) {
        load_mod_info( modinfo );
    }
    for( const cata_path &lua_dir : lua_mod_dirs ) {
        load_lua_platform_mod( lua_dir );
    }
}

void mod_manager::load_modfile( const JsonObject &jo, const cata_path &path )
{
    if( !jo.has_string( "type" ) || jo.get_string( "type" ) != "MOD_INFO" ) {
        // Ignore anything that is not a mod-info
        jo.allow_omitted_members();
        return;
    }

    const mod_id m_ident( jo.get_string( "id" ) );
    // can't use string_id::is_valid as the global mod_manger instance does not exist yet
    if( mod_map.count( m_ident ) > 0 ) {
        // TODO: change this to make unique ident for the mod
        // (instead of discarding it?)
        debugmsg( "there is already a mod with ident %s", m_ident.c_str() );
        return;
    }
    if( m_ident.str().find( '#' ) != std::string::npos ) {
        debugmsg( "Mod id %s contains illegal '#' character.", m_ident.str() );
        return;
    }

    translation m_name;
    jo.read( "name", m_name );

    std::string m_cat = jo.get_string( "category", "" );
    std::pair<int, translation> p_cat = {-1, translation()};
    bool bCatFound = false;

    do {
        for( size_t i = 0; i < get_mod_list_categories().size(); ++i ) {
            if( get_mod_list_categories()[i].first == m_cat ) {
                p_cat = { static_cast<int>( i ), get_mod_list_categories()[i].second };
                bCatFound = true;
                break;
            }
        }

        if( !bCatFound && !m_cat.empty() ) {
            m_cat.clear();
        } else {
            break;
        }
    } while( !bCatFound );

    MOD_INFORMATION modfile;
    modfile.ident = m_ident;
    modfile.name_ = m_name;
    modfile.category = p_cat;
    modfile.mod_root_path = path;

    std::string mod_json_path;
    if( jo.has_member( "path" ) ) {
        optional( jo, false, "path", mod_json_path );
        modfile.path = path / mod_json_path;
    } else {
        modfile.path = path;
    }

    optional( jo, false, "authors", modfile.authors );
    optional( jo, false, "maintainers", modfile.maintainers );
    optional( jo, false, "description", modfile.description );
    optional( jo, false, "version", modfile.version );
    optional( jo, false, "dependencies", modfile.dependencies );
    optional( jo, false, "conflicts", modfile.conflicts );
    canonicalize_mod_list( modfile.dependencies );
    canonicalize_mod_list( modfile.conflicts );
    optional( jo, false, "core", modfile.core, false );
    optional( jo, false, "obsolete", modfile.obsolete, false );
    optional( jo, false, "loading_images", modfile.loading_images );
    optional( jo, false, "disable_other_loading_screens", modfile.disable_other_loading_screens,
              false );

    if( std::find( modfile.dependencies.begin(), modfile.dependencies.end(),
                   modfile.ident ) != modfile.dependencies.end() ) {
        jo.throw_error_at( "dependencies", "mod specifies self as a dependency" );
    }

    // TODO: Temporary migration, remove after 0.I stable
    if( !modfile.obsolete && modfile.ident.str() == "user:default" ) {
        modfile.obsolete = true;
        set_default_mods( modfile.dependencies );
    }

    mod_map[modfile.ident] = std::move( modfile );
}

bool mod_manager::set_default_mods( const t_mod_list &mods )
{
    default_mods = mods;
    canonicalize_mod_list( default_mods );
    return write_to_file( PATH_INFO::mods_user_default(), [&]( std::ostream & fout ) {
        JsonOut json( fout, true ); // pretty-print
        json.start_object();
        json.member( "type", "MOD_INFO" );
        json.member( "id", "user:default" );
        json.member( "conflicts", std::vector<std::string>() );
        json.member( "dependencies" );
        json.write( default_mods );
        json.member( "//",
                     "Not really obsolete!  Marked as such to prevent it from showing in the main list" );
        json.member( "obsolete", true );
        json.end_object();
    }, _( "list of default mods" ) );
}

bool mod_manager::copy_mod_contents( const t_mod_list &mods_to_copy,
                                     const cata_path &output_base_path )
{
    if( mods_to_copy.empty() ) {
        // nothing to copy, so technically we succeeded already!
        return true;
    }
    std::vector<std::string> search_extensions;
    search_extensions.emplace_back( ".json" );
    search_extensions.emplace_back( ".lua" );

    DebugLog( D_INFO, DC_ALL ) << "Copying mod contents into directory: " << output_base_path;

    if( !assure_dir_exist( output_base_path ) ) {
        DebugLog( D_ERROR, DC_ALL ) << "Unable to create or open mod directory at [" << output_base_path <<
                                    "] for saving";
        return false;
    }

    for( size_t i = 0; i < mods_to_copy.size(); ++i ) {
        const MOD_INFORMATION *const mod_ptr = find_mod( mods_to_copy[i] );
        if( mod_ptr == nullptr ) {
            debugmsg( "Invalid mod %s requested", mods_to_copy[i].str() );
            continue;
        }
        const MOD_INFORMATION &mod = *mod_ptr;
        cata_path mod_base_path = mod.mod_root_path.empty() ? mod.path : mod.mod_root_path;

        // Gather both legacy data and Lua-first source files.
        auto input_files = get_files_from_path( ".json", mod.path, true, true );
        std::vector<cata_path> lua_files = get_files_from_path( ".lua", mod_base_path,
                                           true, true );
        input_files.insert( input_files.end(), lua_files.begin(), lua_files.end() );
        std::sort( input_files.begin(), input_files.end(), []( const cata_path & lhs,
        const cata_path & rhs ) {
            // File discovery order must be independent of the UI language.
            // NOLINTNEXTLINE(cata-use-localized-sorting)
            return lhs.generic_u8string() < rhs.generic_u8string();
        } );
        input_files.erase( std::unique( input_files.begin(), input_files.end() ), input_files.end() );
        auto input_dirs = get_directories_with( search_extensions, mod_base_path, true );

        if( input_files.empty() && mod.path.get_relative_path().filename().u8string() == MOD_SEARCH_FILE ) {
            // Self contained mod, all data is inside the modinfo.json file
            input_files.push_back( mod.path );
            mod_base_path = mod.path.parent_path();
        }

        if( input_files.empty() ) {
            continue;
        }

        // create needed directories
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const cata_path cur_mod_dir = output_base_path / string_format( "mod_%05d", i + 1 );

        std::queue<cata_path> dir_to_make;
        dir_to_make.push( cur_mod_dir );
        for( cata_path &input_dir : input_dirs ) {
            dir_to_make.push( cur_mod_dir / input_dir.get_relative_path().lexically_relative(
                                  mod_base_path.get_relative_path() ) );
        }

        while( !dir_to_make.empty() ) {
            if( !assure_dir_exist( dir_to_make.front() ) ) {
                DebugLog( D_ERROR, DC_ALL ) << "Unable to create or open mod directory at [" <<
                                            dir_to_make.front() << "] for saving";
            }

            dir_to_make.pop();
        }

        // trim file paths from full length down to just /data forward
        for( cata_path &input_file : input_files ) {
            cata_path output_path = cur_mod_dir / ( input_file.get_relative_path().lexically_relative(
                    mod_base_path.get_relative_path() ) );
            copy_file( input_file, output_path );
        }
    }
    return true;
}

void mod_manager::load_mod_info( const cata_path &info_file_path )
{
    const cata_path main_path = info_file_path.parent_path();
    read_from_file_optional_json( info_file_path, [&]( const JsonValue & jsin ) {
        if( jsin.test_object() ) {
            // find type and dispatch single object
            JsonObject jo = jsin.get_object();
            load_modfile( jo, main_path );
        } else if( jsin.test_array() ) {
            // find type and dispatch each object until array close
            for( JsonObject jo : jsin.get_array() ) {
                load_modfile( jo, main_path );
            }
        } else {
            // not an object or an array?
            jsin.throw_error( "expected array or object" );
        }
    } );
}

cata_path mod_manager::get_mods_list_file( const WORLD *world )
{
    return world->folder_path() / "mods.json";
}

void mod_manager::save_mods_list( const WORLD *world ) const
{
    if( world == nullptr ) {
        return;
    }
    const cata_path path = get_mods_list_file( world );
    if( world->active_mod_order.empty() ) {
        // If we were called from load_mods_list to prune the list,
        // and it's empty now, delete the file.
        remove_file( path.get_unrelative_path() );
        return;
    }
    write_to_file( path, [&]( std::ostream & fout ) {
        JsonOut json( fout, true ); // pretty-print
        auto mods = world->active_mod_order;
        canonicalize_mod_list( mods );
        json.write( mods );
    }, _( "list of mods" ) );
}

void mod_manager::load_mods_list( WORLD *world ) const
{
    if( world == nullptr ) {
        return;
    }
    std::vector<mod_id> &amo = world->active_mod_order;
    amo.clear();
    read_from_file_optional_json( get_mods_list_file( world ), [&]( const JsonArray & jsin ) {
        for( const std::string line : jsin ) {
            const mod_id mod = canonical_mod_id( mod_id( line ) );
            if( std::find( amo.begin(), amo.end(), mod ) != amo.end() ) {
                continue;
            }
            amo.push_back( mod );
        }
    } );
}

namespace
{

bool is_virtual_mod_id( const mod_id &mod )
{
    return mod.str().find( '#' ) != std::string::npos;
}

bool handle_misplaced_builtin_mods( const mod_manager &mman, WORLD *world,
                                    std::vector<mod_id> &amo )
{
    std::set<std::string> mods_to_remove;
    std::vector<mod_id> incorrectly_installed_mods;
    for( const mod_id &mod : amo ) {
        const MOD_INFORMATION *const info = mman.has_mod( mod ) ? mman.find_mod( mod ) : nullptr;
        if( !is_virtual_mod_id( mod ) && info != nullptr && is_unexpected_builtin_mod( *info ) ) {
            mods_to_remove.emplace( mod.str() );
            incorrectly_installed_mods.emplace_back( mod );
        }
    }
    if( mods_to_remove.empty() ) {
        return true;
    }
    bool added_dependent;
    do {
        added_dependent = false;
        for( const mod_id &mod : amo ) {
            const MOD_INFORMATION *const info = mman.has_mod( mod ) ? mman.find_mod( mod ) : nullptr;
            if( is_virtual_mod_id( mod ) || info == nullptr || mods_to_remove.count( mod.str() ) > 0 ) {
                continue;
            }
            for( const mod_id &dependency : info->dependencies ) {
                if( mods_to_remove.count( get_mod_base_id_from_src( dependency ).str() ) > 0 ) {
                    mods_to_remove.emplace( mod.str() );
                    added_dependent = true;
                    break;
                }
            }
        }
    } while( added_dependent );

#if defined(RELEASE)
    std::vector<std::string> descriptions;
    descriptions.reserve( incorrectly_installed_mods.size() );
    for( const mod_id &mod : incorrectly_installed_mods ) {
        const MOD_INFORMATION *const info = mman.find_mod( mod );
        if( info == nullptr ) {
            continue;
        }
        std::string description = string_format( "%s [%s]", info->name(), mod.str() );
        if( !info->version.empty() ) {
            description += string_format( " (%s)", info->version );
        }
        description += string_format( "\n%s", info->path.generic_u8string() );
        descriptions.emplace_back( std::move( description ) );
    }
    const std::string warning = string_format(
                                    _( "<color_red>Third-party mods were installed in the built-in mod directory.</color>\n\n"
                                       "The following mods are not distributed with this game:\n%s\n\n"
                                       "Move them to %s and restart the game.\n\n"
                                       "Some resources loaded from the built-in mod directory do not support "
                                       "third-party mods.  This may cause parts of them to stop working.\n\n"
                                       "Choose Yes only to ignore this warning, permanently remove the listed mods "
                                       "and their dependents from this world's mod list, and continue loading." ),
                                    string_join( descriptions, "\n\n" ), PATH_INFO::user_moddir() );
    if( !ccb::sim::prompts::confirm_gameplay_yn(
            "mod_manager::remove_misplaced_mods", warning ) ) {
        return false;
    }
    amo.erase( std::remove_if( amo.begin(), amo.end(),
    [&mods_to_remove]( const mod_id & mod ) {
        return !is_virtual_mod_id( mod ) && mods_to_remove.count( mod.str() ) > 0;
    } ), amo.end() );
    mman.save_mods_list( world );
#else
    for( const mod_id &mod : incorrectly_installed_mods ) {
        const MOD_INFORMATION *const info = mman.find_mod( mod );
        if( info == nullptr ) {
            continue;
        }
        DebugLog( D_WARNING, D_MAIN ) << "Third-party mod '" << mod.str()
                                      << "' is installed in the built-in mod directory: "
                                      << info->path.generic_u8string();
    }
#endif
    return true;
}

} // namespace

bool mod_manager::check_mods_list( WORLD *world ) const
{
    if( world == nullptr ) {
        return true;
    }
    std::vector<mod_id> &amo = world->active_mod_order;
    const auto original_mods = amo;
    canonicalize_mod_list( amo );
    bool changed = amo != original_mods;

    if( !handle_misplaced_builtin_mods( *this, world, amo ) ) {
        return false;
    }

    const ccb::domains::registries::mod_migrations_state *migrations =
        DynamicDataLoader::get_instance().find_domain_state<ccb::domains::registries::mod_migrations_state>();
    for( auto check_it = amo.begin(); check_it != amo.end(); ) {
        if( has_mod( *check_it ) ) {
            ++check_it;
            continue;
        }
        if( migrations != nullptr ) {
            if( const auto replace_it = migrations->migrated_mods.find( *check_it );
                replace_it != migrations->migrated_mods.end() ) {
                const mod_id &new_id = replace_it->second;
                if( !has_mod( new_id ) ) {
                    debugmsg( "mod_migration from '%s' specifies invalid new_id '%s'", check_it->c_str(),
                              new_id.c_str() );
                } else if( std::find( amo.begin(), amo.end(), new_id ) != amo.end() ) {
                    check_it = amo.erase( check_it );
                    changed = true;
                    continue;
                } else {
                    *check_it = new_id;
                    changed = true;
                    ++check_it;
                    continue;
                }
            }
        }
        const std::string cancel_option_name =
            ccb::sim::session::get_keybind_action_name( "YESNOQUIT", "QUIT" );
        int res = 1;
        if( migrations != nullptr ) {
            if( const auto it = migrations->removed_mods.find( *check_it );
                it != migrations->removed_mods.end() ) {
                res = ccb::sim::prompts::confirm_gameplay_ynq(
                          "mod_manager::removed_mod",
                          string_format(
                              _( "Mod %s has been removed with reason: %s\nRemove it from this world's active mods?  (%s aborts load)" ),
                              check_it->c_str(), it->second.translated(), cancel_option_name ) );
            } else {
                res = ccb::sim::prompts::confirm_gameplay_ynq(
                          "mod_manager::missing_mod",
                          string_format(
                              _( "Mod %s not found in mods folder, remove it from this world's active mods?  (%s aborts load)" ),
                              check_it->c_str(), cancel_option_name ) );
            }
        } else {
            res = ccb::sim::prompts::confirm_gameplay_ynq(
                      "mod_manager::missing_mod",
                      string_format(
                          _( "Mod %s not found in mods folder, remove it from this world's active mods?  (%s aborts load)" ),
                          check_it->c_str(), cancel_option_name ) );
        }
        switch( res ) {
            case 2:
                return false;
            case 1:
                ++check_it;
                break;
            case 0:
                check_it = amo.erase( check_it );
                changed = true;
                break;
            default:
                return false;
        }
    }
    // If we migrated or the player chose to remove a mod, overwrite the mod list.
    if( changed ) {
        save_mods_list( world );
    }
    return true;
}

const mod_manager::t_mod_list &mod_manager::get_default_mods() const
{
    return default_mods;
}

static bool compare_mod_by_name_and_category( const MOD_INFORMATION *const a,
        const MOD_INFORMATION *const b )
{
    return localized_compare( std::make_pair( a->category, a->name() ),
                              std::make_pair( b->category, b->name() ) );
}

void mod_manager::set_usable_mods()
{
    std::vector<mod_id> available_cores;
    std::vector<mod_id> available_supplementals;
    std::vector<mod_id> ordered_mods;

    std::vector<const MOD_INFORMATION *> mods;
    for( const auto &pair : mod_map ) {
        if( !pair.second.obsolete ) {
            mods.push_back( &pair.second );
        }
    }
    std::sort( mods.begin(), mods.end(), &compare_mod_by_name_and_category );

    for( const MOD_INFORMATION *const modinfo : mods ) {
        if( modinfo->core ) {
            available_cores.push_back( modinfo->ident );
        } else {
            available_supplementals.push_back( modinfo->ident );
        }
    }
    ordered_mods.insert( ordered_mods.begin(), available_supplementals.begin(),
                         available_supplementals.end() );
    ordered_mods.insert( ordered_mods.begin(), available_cores.begin(), available_cores.end() );

    usable_mods = ordered_mods;
}

std::optional<mod_id> mod_manager::find_mod_conflict( const mod_manager &mman,
        const mod_id &checked_mod, const std::vector<mod_id> &active_list )
{
    for( const mod_id &some_active_mod : active_list ) {
        const MOD_INFORMATION *const active_info = mman.find_mod( some_active_mod );
        if( active_info == nullptr ) {
            continue;
        }
        for( const mod_id &conflict_mod_id : active_info->conflicts ) {
            if( conflict_mod_id == checked_mod ) {
                return some_active_mod;
            }
        }
    }
    if( mman.has_mod( checked_mod ) ) {
        const MOD_INFORMATION *const checked_info = mman.find_mod( checked_mod );
        if( checked_info != nullptr ) {
            for( const mod_id &conflict_mod_id : checked_info->conflicts ) {
                const std::vector<mod_id>::const_iterator it = std::find( active_list.begin(),
                        active_list.end(), conflict_mod_id );
                if( it != active_list.end() ) {
                    return *it;
                }
            }
        }
    }
    return std::nullopt;
}
