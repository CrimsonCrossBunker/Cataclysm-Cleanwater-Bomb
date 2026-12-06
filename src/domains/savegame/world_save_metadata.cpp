#include "domains/game/worldfactory.h"
#include "domains/game/world_identity_store.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/path_info.h"

save_t::save_t( const std::string &name ) : name( name ) {}

std::string save_t::decoded_name() const
{
    return name;
}

std::string save_t::base_path() const
{
    return base64_encode( name );
}

save_t save_t::from_save_id( const std::string &save_id )
{
    return save_t( save_id );
}

save_t save_t::from_base_path( const std::string_view base_path )
{
    return save_t( base64_decode( base_path ) );
}

cata_path WORLD::folder_path() const
{
    return PATH_INFO::savedir_path() / world_name;
}

bool WORLD::save_exists( const save_t &name ) const
{
    return std::find( world_saves.begin(), world_saves.end(), name ) != world_saves.end();
}

void WORLD::add_save( const save_t &name )
{
    if( !save_exists( name ) ) {
        if( !world_saves.empty() ) {
            return;
        }
        world_saves.push_back( name );
    }
}

const world_id &WORLD::identity() const
{
    if( !identity_.valid() ) {
        identity_ = load_or_create_world_identity( folder_path() );
    }
    return identity_;
}

bool WORLD::has_compression_enabled() const
{
    if( !is_compressed.has_value() ) {
        cata_path world_folder_path = folder_path();
        is_compressed.emplace(
            std::filesystem::exists( ( world_folder_path / "maps.dict" ).get_unrelative_path() ) ||
            std::filesystem::exists( ( world_folder_path / "mmr.dict" ).get_unrelative_path() ) ||
            std::filesystem::exists( ( world_folder_path / "overmaps.dict" ).get_unrelative_path() ) );
    }
    return is_compressed.value();
}

void WORLD::invalidate_compression_cache()
{
    is_compressed.reset();
}

bool worldfactory::has_world( const std::string &name ) const
{
    return all_worlds.count( name ) > 0;
}

const std::map<std::string, std::unique_ptr<WORLD>> &worldfactory::get_all_worlds() const
{
    return all_worlds;
}

mod_manager &worldfactory::get_mod_manager()
{
    return *mman;
}

WORLD *worldfactory::get_world( const std::string &name )
{
    const auto iter = all_worlds.find( name );
    if( iter == all_worlds.end() ) {
        debugmsg( "Requested non-existing world %s, prepare for crash", name );
        return nullptr;
    }
    return iter->second.get();
}
