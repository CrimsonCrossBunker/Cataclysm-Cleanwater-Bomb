#include "domains/savegame/savegame_internal.h"
#include "sim/scripting/domain_content_registries.h"

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"

void load_charge_removal_blacklist( const JsonObject &jo, std::string_view/*src*/ )
{
    jo.allow_omitted_members();
    std::set<itype_id> new_blacklist;
    jo.read( "list", new_blacklist );
    ccb::internal::savegame_split::charge_removal_blacklist().insert( new_blacklist.begin(),
            new_blacklist.end() );
}

void load_temperature_removal_blacklist( const JsonObject &jo, std::string_view/*src*/ )
{
    jo.allow_omitted_members();
    std::set<itype_id> new_blacklist;
    jo.read( "list", new_blacklist );
    ccb::internal::savegame_split::temperature_removal_blacklist().insert( new_blacklist.begin(),
            new_blacklist.end() );
}

void ccb::domains::registries::insert_platform_savegame_blacklist(
    const ccb::domains::registries::PlatformBlacklistData &value )
{
    if( value.kind == "charge_removal" ) {
        for( const std::string &entry : value.entries ) {
            ccb::internal::savegame_split::charge_removal_blacklist().insert( itype_id( entry ) );
        }
    } else if( value.kind == "temperature_removal" ) {
        for( const std::string &entry : value.entries ) {
            ccb::internal::savegame_split::temperature_removal_blacklist().insert( itype_id( entry ) );
        }
    }
}

void ccb::domains::registries::erase_platform_savegame_blacklist(
    const ccb::domains::registries::PlatformBlacklistData &value )
{
    if( value.kind == "charge_removal" ) {
        for( const std::string &entry : value.entries ) {
            ccb::internal::savegame_split::charge_removal_blacklist().erase( itype_id( entry ) );
        }
    } else if( value.kind == "temperature_removal" ) {
        for( const std::string &entry : value.entries ) {
            ccb::internal::savegame_split::temperature_removal_blacklist().erase( itype_id( entry ) );
        }
    }
}

void ter_furn_migrations::load( const JsonObject &jo )
{
    //TODO: Add support for migrating to items?
    const bool is_ter_migration = jo.has_string( "from_ter" );
    const bool is_furn_migration = jo.has_string( "from_furn" );
    if( ( is_ter_migration && is_furn_migration ) || ( !is_ter_migration && !is_furn_migration ) ) {
        debugmsg( "Should specify one of from_ter/from_furn" );
        return;
    }
    ter_str_id to_ter = ter_str_id::NULL_ID();
    furn_str_id to_furn = furn_str_id::NULL_ID();
    if( is_ter_migration ) {
        ter_str_id from_ter;
        mandatory( jo, false, "from_ter", from_ter );
        mandatory( jo, false, "to_ter", to_ter );
        optional( jo, false, "to_furn", to_furn, furn_str_id::NULL_ID() );
        ccb::internal::savegame_split::ter_migrations()[ from_ter ] = std::make_pair( to_ter, to_furn );
    } else {
        furn_str_id from_furn;
        mandatory( jo, false, "from_furn", from_furn );
        optional( jo, false, "to_ter", to_ter, ter_str_id::NULL_ID() );
        mandatory( jo, false, "to_furn", to_furn );
        ccb::internal::savegame_split::furn_migrations()[ from_furn ] = std::make_pair( to_ter, to_furn );
    }
}

void ter_furn_migrations::reset()
{
    ccb::internal::savegame_split::ter_migrations().clear();
    ccb::internal::savegame_split::furn_migrations().clear();
}

void ter_furn_migrations::check()
{
    auto check_to_ids_valid = []( const std::pair<ter_str_id, furn_str_id> &to_ids,
    const std::string & context ) {
        if( !to_ids.first.is_valid() ) {
            debugmsg( "ter_furn_migration from '%s' specifies invalid to_ter id '%s'", context,
                      to_ids.first.c_str() );
        }
        if( !to_ids.second.is_valid() ) {
            debugmsg( "ter_furn_migration from '%s' specifies invalid to_furn id '%s'", context,
                      to_ids.second.c_str() );
        }
    };
    for( const auto &migration : ccb::internal::savegame_split::ter_migrations() ) {
        check_to_ids_valid( migration.second, migration.first.c_str() );
    }
    for( const auto &migration : ccb::internal::savegame_split::furn_migrations() ) {
        check_to_ids_valid( migration.second, migration.first.c_str() );
    }
}

void trap_migrations::load( const JsonObject &jo )
{
    trap_str_id from_trap;
    trap_str_id to_trap;
    mandatory( jo, false, "from_trap", from_trap );
    mandatory( jo, false, "to_trap", to_trap );
    ccb::internal::savegame_split::tr_migrations()[ from_trap ] = to_trap;
}


void trap_migrations::reset()
{
    ccb::internal::savegame_split::tr_migrations().clear();
}

void trap_migrations::check()
{
    for( const auto &migration : ccb::internal::savegame_split::tr_migrations() ) {
        if( !migration.second.is_valid() ) {
            debugmsg( "trap_migration specifies invalid to_trap id '%s'", migration.second.c_str() );
        }
    }
}

void ccb::domains::registries::insert_platform_savegame_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    if( value.kind == "trap" ) {
        ccb::internal::savegame_split::tr_migrations()[trap_str_id( value.from_id )] = trap_str_id(
                value.to_id );
    } else if( value.kind == "terrain" ) {
        ccb::internal::savegame_split::ter_migrations()[ter_str_id( value.from_id )] =
            std::make_pair( ter_str_id( value.to_id ), furn_str_id::NULL_ID() );
    } else if( value.kind == "furniture" ) {
        ccb::internal::savegame_split::furn_migrations()[furn_str_id( value.from_id )] =
            std::make_pair( ter_str_id::NULL_ID(), furn_str_id( value.to_id ) );
    } else if( value.kind == "field_type" ) {
        ccb::internal::savegame_split::field_migrations()[field_type_str_id( value.from_id )] =
            field_type_str_id( value.to_id );
    }
}

void ccb::domains::registries::erase_platform_savegame_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    if( value.kind == "trap" ) {
        ccb::internal::savegame_split::tr_migrations().erase( trap_str_id( value.from_id ) );
    } else if( value.kind == "terrain" ) {
        ccb::internal::savegame_split::ter_migrations().erase( ter_str_id( value.from_id ) );
    } else if( value.kind == "furniture" ) {
        ccb::internal::savegame_split::furn_migrations().erase( furn_str_id( value.from_id ) );
    } else if( value.kind == "field_type" ) {
        ccb::internal::savegame_split::field_migrations().erase( field_type_str_id( value.from_id ) );
    }
}

std::vector<std::pair<std::string, std::string>>
ccb::domains::registries::terrain_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( ccb::internal::savegame_split::ter_migrations().size() );
    for( const auto &[from_id, to_ids] : ccb::internal::savegame_split::ter_migrations() ) {
        result.emplace_back( from_id.str(), to_ids.first.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}

std::vector<std::pair<std::string, std::string>>
ccb::domains::registries::furniture_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( ccb::internal::savegame_split::furn_migrations().size() );
    for( const auto &[from_id, to_ids] : ccb::internal::savegame_split::furn_migrations() ) {
        result.emplace_back( from_id.str(), to_ids.second.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}

std::vector<std::pair<std::string, std::string>>
ccb::domains::registries::trap_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( ccb::internal::savegame_split::tr_migrations().size() );
    for( const auto &[from_id, to_id] : ccb::internal::savegame_split::tr_migrations() ) {
        result.emplace_back( from_id.str(), to_id.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}

std::vector<std::string>
ccb::domains::registries::charge_removal_blacklist_snapshot()
{
    std::vector<std::string> result;
    result.reserve( ccb::internal::savegame_split::charge_removal_blacklist().size() );
    for( const itype_id &id : ccb::internal::savegame_split::charge_removal_blacklist() ) {
        result.emplace_back( id.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}

std::vector<std::string>
ccb::domains::registries::temperature_removal_blacklist_snapshot()
{
    std::vector<std::string> result;
    result.reserve( ccb::internal::savegame_split::temperature_removal_blacklist().size() );
    for( const itype_id &id : ccb::internal::savegame_split::temperature_removal_blacklist() ) {
        result.emplace_back( id.str() );
    }
    std::sort( result.begin(), result.end() );
    return result;
}


void field_type_migrations::load( const JsonObject &jo )
{
    field_type_str_id from_field;
    field_type_str_id to_field;
    mandatory( jo, false, "from_field", from_field );
    mandatory( jo, false, "to_field", to_field );
    ccb::internal::savegame_split::field_migrations()[ from_field ] = to_field;
}

void field_type_migrations::reset()
{
    ccb::internal::savegame_split::field_migrations().clear();
}

void field_type_migrations::check()
{
    for( const auto &migration : ccb::internal::savegame_split::field_migrations() ) {
        if( !migration.second.is_valid() ) {
            debugmsg( "field_type_migration specifies invalid to_field id '%s'", migration.second.c_str() );
        }
    }
}
