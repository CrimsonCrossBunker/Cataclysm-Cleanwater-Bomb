#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"

#include "domains/game/worldfactory.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

bool mod_manager::remove_misplaced_builtin_mods( WORLD *world, t_mod_list &active_mods ) const
{
    const auto is_virtual_mod = []( const mod_id & mod ) {
        return mod.str().find( '#' ) != std::string::npos;
    };
    std::set<std::string> mods_to_remove;
    std::vector<mod_id> incorrectly_installed_mods;
    for( const mod_id &mod : active_mods ) {
        const MOD_INFORMATION *const info = has_mod( mod ) ? find_mod( mod ) : nullptr;
        if( !is_virtual_mod( mod ) && info != nullptr && is_unexpected_builtin_mod( *info ) ) {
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
        for( const mod_id &mod : active_mods ) {
            const MOD_INFORMATION *const info = has_mod( mod ) ? find_mod( mod ) : nullptr;
            if( is_virtual_mod( mod ) || info == nullptr || mods_to_remove.count( mod.str() ) > 0 ) {
                continue;
            }
            const bool has_removed_dependency = std::any_of(
                                                    info->dependencies.begin(), info->dependencies.end(),
            [&mods_to_remove]( const mod_id & dependency ) {
                return mods_to_remove.count( get_mod_base_id_from_src( dependency ).str() ) > 0;
            } );
            if( has_removed_dependency ) {
                mods_to_remove.emplace( mod.str() );
                added_dependent = true;
            }
        }
    } while( added_dependent );

#if defined(RELEASE)
    std::vector<std::string> descriptions;
    descriptions.reserve( incorrectly_installed_mods.size() );
    for( const mod_id &mod : incorrectly_installed_mods ) {
        const MOD_INFORMATION *const info = find_mod( mod );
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
    active_mods.erase( std::remove_if( active_mods.begin(), active_mods.end(),
    [&mods_to_remove, &is_virtual_mod]( const mod_id & mod ) {
        return !is_virtual_mod( mod ) && mods_to_remove.count( mod.str() ) > 0;
    } ), active_mods.end() );
    save_mods_list( world );
#else
    for( const mod_id &mod : incorrectly_installed_mods ) {
        const MOD_INFORMATION *const info = find_mod( mod );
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
