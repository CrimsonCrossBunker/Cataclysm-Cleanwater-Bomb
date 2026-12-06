#include "domains/systems/mod_manager.h" // IWYU pragma: associated

#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <exception>

#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/dependency_tree.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/string_formatter.h"

mod_ui::mod_ui( mod_manager &mman )
    : active_manager( mman )
    , mm_tree( active_manager.get_tree() )
{
}

std::string mod_ui::get_information( const MOD_INFORMATION *mod )
{
    if( mod == nullptr ) {
        return "";
    }

    std::string info;

    if( mod->lua_platform_version != 0 ) {
        info += colorize(
                    _( "Lua-first Platform Mod: trusted Lua code may run while Mods are scanned "
                       "and loaded.  It has full game-process privileges, including file, process, "
                       "and native-module access." ), c_red ) + "\n";
        if( mod->lua_platform_error.empty() && !cata::lua_platform::is_enabled() ) {
            info += colorize( _( "Unavailable: Lua-first Platform is not enabled in this build." ),
                              c_red ) + "\n";
        }
    }
    if( !mod->lua_platform_error.empty() ) {
        const std::string prefix = mod->lua_platform_version == 0 ?
                                   _( "Rejected optional Platform entry; legacy content remains available" ) :
                                   _( "Unavailable" );
        info += colorize( prefix + ": " + mod->lua_platform_error, c_red ) + "\n";
    }

    if( !mod->authors.empty() ) {
        info += colorize( n_gettext( "Author", "Authors", mod->authors.size() ),
                          c_light_blue ) + ": " + enumerate_as_string( mod->authors );
        if( mod->maintainers.empty() ) {
            info += "\n";
        } else {
            info += "  ";
        }
    }

    if( !mod->maintainers.empty() ) {
        info += colorize( n_gettext( "Maintainer", "Maintainers", mod->maintainers.size() ),
                          c_light_blue ) + u8":\u00a0"/*non-breaking space*/ + enumerate_as_string( mod->maintainers ) + "\n";
    }

    if( !mod->dependencies.empty() ) {
        const auto &deps = mod->dependencies;
        std::string str = enumerate_as_string( deps.begin(), deps.end(), [&]( const mod_id & e ) {
            if( const MOD_INFORMATION *const dep = active_manager.find_mod( e ) ) {
                return string_format( "[%s]", dep->name() );
            } else {
                return string_format( "[<color_red>%s</color>]", e.c_str() );
            }
        } );
        info += colorize( n_gettext( "Dependency", "Dependencies", deps.size() ),
                          c_light_blue ) + ": " + str + "\n";
    }

    if( !mod->version.empty() ) {
        info += colorize( _( "Mod version" ), c_light_blue ) + ": " + mod->version + "\n";
    }

    if( !mod->description.empty() ) {
        info += mod->description + "\n";
    }

    std::string note = !mm_tree.is_available( mod->ident ) ? mm_tree.get_node(
                           mod->ident )->s_errors() : "";
    if( !note.empty() ) {
        info += colorize( note, c_red );
    }

    return info;
}

std::optional<mod_id> mod_ui::find_mod_conflict( const mod_id &checked_mod,
        const std::vector<mod_id> &active_list )
{
    return mod_manager::find_mod_conflict( active_manager, checked_mod, active_list );
}

void mod_ui::try_add( const mod_id &mod_to_add,
                      std::vector<mod_id> &active_list,
                      const bool confirm_trusted_lua )
{
    if( std::find( active_list.begin(), active_list.end(), mod_to_add ) != active_list.end() ) {
        // The same mod can not be added twice. That makes no sense.
        return;
    }
    const MOD_INFORMATION *const mod_ptr = active_manager.find_mod( mod_to_add );
    if( mod_ptr == nullptr ) {
        debugmsg( "Unable to load mod \"%s\".", mod_to_add.c_str() );
        return;
    }
    std::optional<mod_id> conflict = find_mod_conflict( mod_to_add, active_list );
    if( conflict ) {
        const MOD_INFORMATION *const conflict_mod = active_manager.find_mod( *conflict );
        const std::string conflict_name = conflict_mod != nullptr ? conflict_mod->name() : conflict->str();
        popup( _( "Unable to add %s.  It conflicts with %s." ),
               mod_ptr->name(), conflict_name );
        return;
    }

    const MOD_INFORMATION &mod = *mod_ptr;
    if( mod.lua_platform_version != 0 && !mod.lua_platform_error.empty() ) {
        popup( _( "Unable to add %1$s: %2$s" ), mod.name(), mod.lua_platform_error );
        return;
    }
    bool errs;
    try {
        dependency_node *checknode = mm_tree.get_node( mod.ident );
        if( !checknode ) {
            return;
        }
        errs = checknode->has_errors();
    } catch( std::exception & ) {
        errs = true;
    }

    if( errs ) {
        // cannot add, something wrong!
        return;
    }
    // get dependencies of selection in the order that they would appear from the top of the active list
    std::vector<mod_id> dependencies = mm_tree.get_dependencies_of_X_as_strings( mod.ident );
    for( const mod_id &dependency : dependencies ) {
        const MOD_INFORMATION *const dep_mod = active_manager.find_mod( dependency );
        if( dep_mod != nullptr && dep_mod->lua_platform_version != 0 &&
            !dep_mod->lua_platform_error.empty() ) {
            popup( _( "Unable to add %1$s because trusted Lua dependency %2$s is unavailable: %3$s" ),
                   mod.name(), dep_mod->name(), dep_mod->lua_platform_error );
            return;
        }
    }

    if( confirm_trusted_lua ) {
        std::vector<std::string> trusted_names;
        for( const mod_id &candidate : dependencies ) {
            const MOD_INFORMATION *const cand_mod = active_manager.find_mod( candidate );
            if( std::find( active_list.begin(), active_list.end(), candidate ) ==
                active_list.end() && cand_mod != nullptr && cand_mod->lua_platform_version != 0 ) {
                trusted_names.push_back( cand_mod->name() );
            }
        }
        if( mod.lua_platform_version != 0 ) {
            trusted_names.push_back( mod.name() );
        }
        if( !trusted_names.empty() &&
            !query_yn( _( "Enable trusted Lua-first Mod code for:\n\n%s\n\n"
                          "These Mods run with full game-process privileges and may access "
                          "files, start processes, or load native modules. Their mod.lua "
                          "metadata may already have run during installed-Mod discovery. Continue?" ),
                       enumerate_as_string( trusted_names ) ) ) {
            return;
        }
    }

    // check to see if mod is a core, and if so check to see if there is already a core in the mod list
    if( mod.core ) {
        //  (more than 0 active elements) && (active[0] is a CORE) && active[0] is not the add candidate
        const MOD_INFORMATION *const first_mod = !active_list.empty() ?
                active_manager.find_mod( active_list[0] ) : nullptr;
        if( !active_list.empty() && first_mod != nullptr && first_mod->core &&
            active_list[0] != mod_to_add ) {
            // remove existing core
            try_rem( 0, active_list );
        }

        // add to start of active_list if it doesn't already exist in it
        active_list.insert( active_list.begin(), mod_to_add );
    } else {
        // now check dependencies and add them as necessary
        std::vector<mod_id> mods_to_add;
        bool new_core = false;
        for( auto &i : dependencies ) {
            if( std::find( active_list.begin(), active_list.end(), i ) == active_list.end() ) {
                const MOD_INFORMATION *const dep_mod = active_manager.find_mod( i );
                if( dep_mod != nullptr && dep_mod->core ) {
                    mods_to_add.insert( mods_to_add.begin(), i );
                    new_core = true;
                } else {
                    mods_to_add.push_back( i );
                }
            }
        }

        if( new_core && !active_list.empty() ) {
            try_rem( 0, active_list );
            active_list.insert( active_list.begin(), mods_to_add[0] );
            mods_to_add.erase( mods_to_add.begin() );
        }
        // now add the rest of the dependencies serially to the end
        for( auto &i : mods_to_add ) {
            active_list.push_back( i );
        }
        // and finally add the one we are trying to add!
        active_list.push_back( mod.ident );
    }
}

void mod_ui::try_rem( size_t selection, std::vector<mod_id> &active_list )
{
    // first make sure that what we are looking for exists in the list
    if( selection >= active_list.size() ) {
        // trying to access an out of bounds value! quit early
        return;
    }
    const mod_id sel_string = active_list[selection];

    const MOD_INFORMATION *const mod = active_manager.find_mod( sel_string );
    const mod_id &target_id = mod != nullptr ? mod->ident : sel_string;

    std::vector<mod_id> dependents = mm_tree.get_dependents_of_X_as_strings( target_id );

    // search through the rest of the active list for mods that depend on this one
    for( auto &i : dependents ) {
        auto rem = std::find( active_list.begin(), active_list.end(), i );
        if( rem != active_list.end() ) {
            active_list.erase( rem );
        }
    }
    std::vector<mod_id>::iterator rem = std::find( active_list.begin(), active_list.end(),
                                        sel_string );
    if( rem != active_list.end() ) {
        active_list.erase( rem );
    }
}

void mod_ui::try_shift( char direction, size_t &selection, std::vector<mod_id> &active_list )
{
    // error catch for out of bounds
    if( selection >= active_list.size() ) {
        return;
    }

    // eliminates 'uninitialized variable' warning
    size_t newsel = 0;
    size_t oldsel = 0;
    int selshift = 0;

    // shift up (towards 0)
    if( direction == '-' && can_shift_up( selection, active_list ) ) {
        // see if the mod at selection-1 is a) a core, or b) is depended on by this mod
        newsel = selection - 1;
        oldsel = selection;

        selshift = -1;
    }
    // shift down (towards active_list.size()-1)
    else if( direction == '+' && can_shift_down( selection, active_list ) ) {
        newsel = selection;
        oldsel = selection + 1;

        selshift = +1;
    } else {
        return;
    }

    mod_id modstring = active_list[newsel];
    mod_id selstring = active_list[oldsel];

    // we can shift!
    // switch values!
    active_list[newsel] = selstring;
    active_list[oldsel] = modstring;

    selection += selshift;
}

bool mod_ui::can_shift_up( size_t selection, const std::vector<mod_id> &active_list )
{
    // error catch for out of bounds
    if( selection >= active_list.size() ) {
        return false;
    }
    // dependencies of this active element
    std::vector<mod_id> dependencies = mm_tree.get_dependencies_of_X_as_strings(
                                           active_list[selection] );

    // figure out if we can move up!
    if( selection == 0 ) {
        // can't move up, don't bother trying
        return false;
    }
    // see if the mod at selection-1 is a) a core, or b) is depended on by this mod
    int newsel = selection - 1;

    mod_id newsel_id = active_list[newsel];
    bool newsel_is_dependency =
        std::find( dependencies.begin(), dependencies.end(), newsel_id ) != dependencies.end();
    const MOD_INFORMATION *const newsel_mod = active_manager.find_mod( newsel_id );

    return ( newsel_mod == nullptr || !newsel_mod->core ) && !newsel_is_dependency;
}

bool mod_ui::can_shift_down( size_t selection, const std::vector<mod_id> &active_list )
{
    // error catch for out of bounds
    if( selection >= active_list.size() ) {
        return false;
    }
    std::vector<mod_id> dependents = mm_tree.get_dependents_of_X_as_strings(
                                         active_list[selection] );

    // figure out if we can move down!
    if( selection == active_list.size() - 1 ) {
        // can't move down, don't bother trying
        return false;
    }
    int newsel = selection;
    int oldsel = selection + 1;

    mod_id modstring = active_list[newsel];
    mod_id selstring = active_list[oldsel];
    bool sel_is_dependency =
        std::find( dependents.begin(), dependents.end(), selstring ) != dependents.end();
    const MOD_INFORMATION *const mod_ptr = active_manager.find_mod( modstring );

    return ( mod_ptr == nullptr || !mod_ptr->core ) && !sel_is_dependency;
}
