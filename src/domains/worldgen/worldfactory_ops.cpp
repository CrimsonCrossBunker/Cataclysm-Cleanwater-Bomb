#include "domains/game/worldfactory.h"
#include "domains/game/world_identity_store.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <ctime>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/char_validity_check.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/game/init.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"

namespace
{
options_manager *resolve_world_options( options_manager *bound,
                                        const ccb::sim::WorldRuntime *rt = nullptr ) noexcept
{
    if( bound != nullptr ) {
        return bound;
    }
    if( rt != nullptr && rt->options() != nullptr ) {
        return rt->options();
    }
    return DynamicDataLoader::get_instance().options();
}
} // namespace

namespace
{

std::string get_next_valid_worldname()
{
    return SNIPPET.expand( "<world_name>" );
}

// Helper predicate to exclude files from deletion when resetting a world directory.
bool isForbidden( const cata_path &candidate )
{
    const std::filesystem::path candidate_path = candidate.get_unrelative_path();
    const std::string filename = candidate_path.filename().generic_u8string();
    return filename == PATH_INFO::worldoptions()
           || filename == "mods.json"
           || candidate_path.extension().generic_u8string() == ".dict";
}

void make_world_tree_writable( const std::filesystem::path &worldpath )
{
    std::error_code ec;
    std::filesystem::permissions( worldpath, std::filesystem::perms::owner_all,
                                  std::filesystem::perm_options::add, ec );

    std::filesystem::recursive_directory_iterator iter(
        worldpath, std::filesystem::directory_options::skip_permission_denied, ec );
    const std::filesystem::recursive_directory_iterator end;
    while( iter != end ) {
        const std::filesystem::path entry_path = iter->path();
        std::error_code status_ec;
        const std::filesystem::file_status status = iter->symlink_status( status_ec );
        if( !status_ec && !std::filesystem::is_symlink( status ) ) {
            const std::filesystem::perms permissions = std::filesystem::is_directory( status ) ?
                    std::filesystem::perms::owner_all : std::filesystem::perms::owner_write;
            std::error_code permissions_ec;
            std::filesystem::permissions( entry_path, permissions,
                                          std::filesystem::perm_options::add, permissions_ec );
        }
        iter.increment( ec );
        if( ec ) {
            ec.clear();
        }
    }
}

bool remove_world_directory( const std::filesystem::path &worldpath,
                             std::error_code &result_error )
{
    std::error_code remove_error;
    const std::filesystem::path native_path = native_file_path( worldpath, true );
    std::filesystem::remove_all( native_path, remove_error );

    std::error_code exists_error;
    bool directory_remains = std::filesystem::exists( native_path, exists_error );
    if( !directory_remains && !exists_error ) {
        return true;
    }

    make_world_tree_writable( native_path );
    remove_error.clear();
    std::filesystem::remove_all( native_path, remove_error );

    exists_error.clear();
    directory_remains = std::filesystem::exists( native_path, exists_error );
    if( !directory_remains && !exists_error ) {
        return true;
    }

    if( exists_error ) {
        result_error = exists_error;
    } else if( remove_error ) {
        result_error = remove_error;
    } else {
        result_error = std::make_error_code( std::errc::directory_not_empty );
    }
    return false;
}

} // namespace

WORLD::WORLD()
    : WORLD( static_cast<mod_manager *>( nullptr ) )
{
}

WORLD::WORLD( mod_manager *mman )
    : mman_( mman )
{
    world_name = get_next_valid_worldname();
    if( options_manager *const opts = resolve_world_options( options_ ) ) {
        WORLD_OPTIONS = opts->get_world_defaults();
    }

    world_saves.clear();
    if( mman_ != nullptr ) {
        active_mod_order = mman_->get_default_mods();
    }
}

WORLD::WORLD( const std::string &name, mod_manager *mman )
    : mman_( mman )
{
    world_name = name;
    if( options_manager *const opts = resolve_world_options( options_ ) ) {
        WORLD_OPTIONS = opts->get_world_defaults();
    }

    world_saves.clear();
    if( mman_ != nullptr ) {
        active_mod_order = mman_->get_default_mods();
    }
}

void WORLD::COPY_WORLD( const WORLD *world_to_copy )
{
    identity_ = {};
    world_name = world_to_copy->world_name + "_copy";
    WORLD_OPTIONS = world_to_copy->WORLD_OPTIONS;
    container_tidy = world_to_copy->container_tidy;
    active_mod_order = world_to_copy->active_mod_order;
    is_compressed = world_to_copy->is_compressed;
    if( world_to_copy->mman_ != nullptr ) {
        mman_ = world_to_copy->mman_;
    }
}

worldfactory::worldfactory()
    : current_world( nullptr )
{
}

worldfactory::~worldfactory()
{
    if( current_world != nullptr ) {
        if( options_manager *const opts = resolve_world_options( options_, world() ) ) {
            opts->set_world_options( nullptr );
        }
        current_world = nullptr;
        if( ccb::sim::WorldRuntime *const rt = world() ) {
            rt->set_current_world( nullptr );
        }
    }
}

WORLD *worldfactory::add_world( std::unique_ptr<WORLD> retworld )
{
    options_manager *const opts = resolve_world_options( options_, world() );
    retworld->bind_options( opts );
    retworld->bind_mod_manager( &*mman );
    if( !retworld->save( &*mman ) ) {
        return nullptr;
    }
    if( opts != nullptr && opts->has_option( "WORLD_COMPRESSION2" ) &&
        opts->get_option( "WORLD_COMPRESSION2" ).value_as<bool>() ) {
        cata_path dictionary_folder = PATH_INFO::compression_folder_path();
        cata_path maps_dict = dictionary_folder / "maps.dict";
        cata_path mmr_dict = dictionary_folder / "mmr.dict";
        cata_path overmaps_dict = dictionary_folder / "overmaps.dict";

        if( !copy_file( maps_dict, retworld->folder_path() / "maps.dict" ) ||
            !copy_file( mmr_dict, retworld->folder_path() / "mmr.dict" ) ||
            !copy_file( overmaps_dict, retworld->folder_path() / "overmaps.dict" ) ) {
            return nullptr;
        }
    }
    if( const auto existing = all_worlds.find( retworld->world_name );
        existing != all_worlds.end() && current_world == existing->second.get() ) {
        set_active_world( nullptr );
    }
    return ( all_worlds[ retworld->world_name ] = std::move( retworld ) ).get();
}

WORLD *worldfactory::make_new_world( const std::vector<mod_id> &mods )
{
    std::unique_ptr<WORLD> retworld = std::make_unique<WORLD>( &*mman );
    retworld->active_mod_order = mods;
    retworld->create_timestamp();
    return add_world( std::move( retworld ) );
}

WORLD *worldfactory::make_new_world( const std::string &name, const std::vector<mod_id> &mods )
{
    if( !is_lexically_valid( std::filesystem::u8path( name ) ) ) {
        return nullptr;
    }
    std::unique_ptr<WORLD> retworld = std::make_unique<WORLD>( name, &*mman );
    retworld->active_mod_order = mods;
    retworld->create_timestamp();
    return add_world( std::move( retworld ) );
}

WORLD *worldfactory::make_new_world( bool show_prompt, const std::string &world_to_copy )
{
    std::unique_ptr<WORLD> retworld = std::make_unique<WORLD>( &*mman );

    if( !world_to_copy.empty() ) {
        retworld->COPY_WORLD( get_world( world_to_copy ) );
    }

    if( show_prompt ) {
        ccb::sim::prompts::WorldgenPromptData data;
        data.world_name = retworld->world_name;
        data.advanced_mode = !world_to_copy.empty();
        data.active_mod_ids.reserve( retworld->active_mod_order.size() );
        for( const mod_id &mid : retworld->active_mod_order ) {
            data.active_mod_ids.push_back( mid.str() );
        }
        for( const auto &[opt_name, opt_obj] : retworld->WORLD_OPTIONS ) {
            data.world_option_values[opt_name] = opt_obj.getValue( true );
        }
        if( !ccb::sim::prompts::prompt_worldgen_setup( data ) ) {
            return nullptr;
        }
        retworld->world_name = data.world_name;
        retworld->active_mod_order.clear();
        retworld->active_mod_order.reserve( data.active_mod_ids.size() );
        for( const std::string &mod_str : data.active_mod_ids ) {
            retworld->active_mod_order.emplace_back( mod_str );
        }
        for( const auto &[opt_name, opt_val] : data.world_option_values ) {
            auto it = retworld->WORLD_OPTIONS.find( opt_name );
            if( it != retworld->WORLD_OPTIONS.end() ) {
                it->second.setValue( opt_val );
            }
        }
    }

    for( const mod_id &checked_mod : retworld->active_mod_order ) {
        std::optional<mod_id> conflict = mod_manager::find_mod_conflict( *mman, checked_mod,
                                         retworld->active_mod_order );
        if( conflict ) {
            const MOD_INFORMATION *const checked_info = mman->find_mod( checked_mod );
            const MOD_INFORMATION *const conflict_info = mman->find_mod( *conflict );
            ccb::sim::prompts::notify_gameplay_popup(
                "worldfactory::make_new_world",
                string_format( _( "Unable to create new world: %s conflicts with %s." ),
                               checked_info ? checked_info->name() : checked_mod.c_str(),
                               conflict_info ? conflict_info->name() : conflict->c_str() ) );
            return nullptr;
        }
    }

    retworld->create_timestamp();

    return add_world( std::move( retworld ) );
}

WORLD *worldfactory::make_new_world( special_game_type special_type )
{
    std::string worldname;
    switch( special_type ) {
        case special_game_type::TUTORIAL:
            worldname = "TUTORIAL";
            break;
        default:
            return nullptr;
    }

    if( has_world( worldname ) ) {
        return all_worlds[worldname].get();
    }

    std::unique_ptr<WORLD> special_world = std::make_unique<WORLD>( &*mman );
    special_world->world_name = worldname;

    special_world->WORLD_OPTIONS["WORLD_END"].setValue( "delete" );

    special_world->create_timestamp();

    if( !special_world->save( &*mman ) ) {
        return nullptr;
    }

    return ( all_worlds[worldname] = std::move( special_world ) ).get();
}

void worldfactory::set_active_world( WORLD *world )
{
    options_manager *const opts = resolve_world_options( options_, this->world() );
    if( current_world != world && opts != nullptr ) {
        opts->restore_mod_world_options();
    }
    current_world = world;
    if( ccb::sim::WorldRuntime *const rt = this->world() ) {
        rt->set_current_world( world );
    }
    if( world != nullptr && opts != nullptr ) {
        world->bind_options( opts );
        opts->set_world_options( &world->WORLD_OPTIONS );
    } else if( opts != nullptr ) {
        opts->set_world_options( nullptr );
    }
}

bool WORLD::save( mod_manager *mman ) const
{
    if( !assure_dir_exist( folder_path() ) ) {
        debugmsg( "Unable to create or open world[%s] directory for saving", world_name );
        DebugLog( D_ERROR, DC_ALL ) << "Unable to create or open world[" << world_name <<
                                    "] directory for saving";
        return false;
    }

    try {
        identity();
    } catch( const std::exception &error ) {
        debugmsg( "Unable to persist world identity: %s", error.what() );
        return false;
    }

    if( !save_timestamp() ) {
        return false;
    }

    const cata_path savefile = folder_path() / PATH_INFO::worldoptions();
    const bool saved = write_to_file( savefile, [&]( std::ostream & fout ) {
        JsonOut jout( fout );

        jout.start_array();

        for( const auto &elem : WORLD_OPTIONS ) {
            if( !elem.second.getDefaultText().empty() ) {
                jout.start_object();

                jout.member( "info", elem.second.getTooltip() );
                jout.member( "default", elem.second.getDefaultText( false ) );
                jout.member( "name", elem.first );
                jout.member( "value", elem.second.getValue( true ) );

                jout.end_object();
            }
        }

        jout.end_array();
    }, _( "world data" ) );
    if( !saved ) {
        return false;
    }
    if( !ccb::domains::items::save_tidy_settings(
            ( folder_path() / "container_tidy.txt" ).get_unrelative_path(), container_tidy ) ) {
        return false;
    }

    mod_manager *mm = mman != nullptr ? mman : mman_;
    if( mm != nullptr ) {
        mm->save_mods_list( this );
    }
    return true;
}

void worldfactory::init()
{
    load_last_world_info();

    if( current_world != nullptr ) {
        set_active_world( nullptr );
    } else if( options_manager *const opts = resolve_world_options( options_, world() ) ) {
        opts->set_world_options( nullptr );
    }
    all_worlds.clear();

    static const auto is_save_dir = []( const std::string & maybe_save_dir ) {
        return file_exist( maybe_save_dir + "/" + PATH_INFO::worldoptions() ) ||
               file_exist( maybe_save_dir + "/" + SAVE_MASTER );
    };

    const auto add_existing_world = [&]( const std::string & world_dir ) {
        auto world_sav_files = get_files_from_path( SAVE_EXTENSION, world_dir, false );
        for( auto &world_sav_file : world_sav_files ) {
            const size_t start_of_file = world_dir.size() + 1;
            const size_t save_index = world_sav_file.find( SAVE_EXTENSION, start_of_file );
            world_sav_file = world_sav_file.substr( start_of_file,
                                                    save_index - start_of_file );
        }

        const size_t name_index = world_dir.find_last_of( "/\\" );
        const std::string worldname = world_dir.substr( name_index + 1 );

        all_worlds[worldname] = std::make_unique<WORLD>( &*mman );
        all_worlds[worldname]->world_name = worldname;

        bool save = false;

        if( !all_worlds[worldname]->load_timestamp() ) {
            all_worlds[worldname]->create_timestamp();
            save = true;
        }

        for( auto &world_sav_file : world_sav_files ) {
            all_worlds[worldname]->world_saves.push_back( save_t::from_base_path( world_sav_file ) );
        }
        mman->load_mods_list( all_worlds[worldname].get() );

        all_worlds[worldname]->bind_options( resolve_world_options( options_, world() ) );
        if( !all_worlds[worldname]->load_options() ) {
            if( options_manager *const opts = resolve_world_options( options_, world() ) ) {
                all_worlds[worldname]->WORLD_OPTIONS = opts->get_world_defaults();
            }
            all_worlds[worldname]->WORLD_OPTIONS["WORLD_END"].setValue( "delete" );
            save = true;
        }
        ccb::domains::items::load_tidy_settings(
            ( all_worlds[worldname]->folder_path() / "container_tidy.txt" ).get_unrelative_path(),
            all_worlds[worldname]->container_tidy );

        if( save ) {
            all_worlds[worldname]->save();
        }
    };

    for( const std::string &dir : get_files_from_path( "", PATH_INFO::savedir(), false ) ) {
        if( !is_save_dir( dir ) ) {
            continue;
        }
        add_existing_world( dir );
    }
}

std::vector<std::string> worldfactory::all_worldnames() const
{
    std::vector<std::string> result;
    result.reserve( all_worlds.size() );
    for( const auto &elem : all_worlds ) {
        result.push_back( elem.first );
    }
    return result;
}

void worldfactory::remove_world( const std::string &worldname )
{
    const auto it = all_worlds.find( worldname );
    if( it != all_worlds.end() ) {
        WORLD *wptr = it->second.get();
        if( current_world == wptr ) {
            if( options_manager *const opts = resolve_world_options( options_, world() ) ) {
                opts->set_world_options( nullptr );
            }
            current_world = nullptr;
            if( ccb::sim::WorldRuntime *const rt = world() ) {
                rt->set_current_world( nullptr );
            }
        }
        all_worlds.erase( it );
    }
}

void worldfactory::load_last_world_info()
{
    const cata_path lastworld_path = PATH_INFO::lastworld();
    if( !file_exist( lastworld_path ) ) {
        return;
    }

    try {
        JsonValue jsin = json_loader::from_path( lastworld_path );
        JsonObject data = jsin.get_object();
        last_world_name = data.get_string( "world_name" );
        last_character_name = data.get_string( "character_name" );
    } catch( std::exception const &e ) {
        DebugLog( D_INFO, DC_ALL ) << e.what();
        last_world_name = std::string{};
        last_character_name = std::string{};
    }
}

void worldfactory::save_last_world_info() const
{
    write_to_file( PATH_INFO::lastworld(), [&]( std::ostream & file ) {
        JsonOut jsout( file, true );
        jsout.start_object();
        jsout.member( "world_name", last_world_name );
        jsout.member( "character_name", last_character_name );
        jsout.end_object();
    }, _( "last world info" ) );
}

std::string worldfactory::pick_random_name()
{
    return get_next_valid_worldname();
}

bool worldfactory::valid_worldname( const std::string &name, bool automated ) const
{
    std::string msg;

    if( name.empty() ) {
        msg = _( "World name cannot be empty!" );
    } else if( name == "save" || name == "TUTORIAL" || name == "DEFENSE" ) {
        msg = string_format( _( "%s is a reserved name!" ), name );
    } else if( has_world( name ) ) {
        msg = string_format( _( "A world named %s already exists!" ), name );
    } else {
        bool allowed = true;
        for( const char ch : name ) {
            const unsigned char uc = static_cast<unsigned char>( ch );
            if( !is_char_allowed( uc ) ) {
                if( std::isprint( uc ) ) {
                    msg = string_format( _( "World name contains invalid character: '%c'" ), uc );
                } else {
                    msg = string_format( _( "World name contains invalid character: 0x%x" ), uc );
                }
                allowed = false;
                break;
            }
        }
        if( allowed ) {
            return true;
        }
    }
    if( !automated ) {
        ccb::sim::prompts::notify_gameplay_popup_getkey( "worldfactory::valid_worldname", msg );
    }
    return false;
}

bool WORLD::create_timestamp()
{
#if defined( TIME_UTC ) && !defined( MACOSX ) && !defined(__ANDROID__)
    std::timespec t;
    if( std::timespec_get( &t, TIME_UTC ) != TIME_UTC ) {
        return false;
    }
#else
    timespec t;
    if( clock_gettime( CLOCK_REALTIME, &t ) != 0 ) {
        return false;
    }
#endif

    std::array<char, sizeof( "yyyymmddHHMMSS" )> ts;
    const std::size_t ts_len = strftime( ts.data(), ts.size(), "%Y%m%d%H%M%S",
                                         std::gmtime( &t.tv_sec ) );
    if( !ts_len ) {
        return false;
    }

    std::ostringstream str;
    str.imbue( std::locale::classic() );
    str << std::string_view( ts.data(), ts_len );
    str << std::setw( 9 ) << std::setfill( '0' ) << t.tv_nsec;
    timestamp = str.str();
    return true;
}

bool WORLD::save_timestamp() const
{
    if( timestamp.empty() ) {
        return true;
    }

    const cata_path path = folder_path() / PATH_INFO::world_timestamp();
    return write_to_file( path, [this]( std::ostream & file ) {
        JsonOut jsout( file );
        jsout.write( timestamp );
    }, _( "world timestamp" ) );
}

bool WORLD::load_timestamp()
{
    const cata_path path = folder_path() / PATH_INFO::world_timestamp();
    return read_from_file_optional_json( path, [this]( const JsonValue & jv ) {
        const std::string ts = jv.get_string();
        for( const char ch : ts ) {
            if( ch < '0' || ch > '9' ) {
                jv.throw_error( "Invalid character encountered in world timestamp." );
            }
        }
        timestamp = ts;
    } );
}

void WORLD::load_options( const JsonArray &options_json )
{
    options_manager *const opts = resolve_world_options( options_ );
    if( opts == nullptr ) {
        return;
    }

    for( JsonObject jo : options_json ) {
        jo.allow_omitted_members();
        const std::string name = opts->migrateOptionName( jo.get_string( "name" ) );
        const std::string value = opts->migrateOptionValue( jo.get_string( "name" ),
                                  jo.get_string( "value" ) );

        if( opts->has_option( name ) && opts->get_option( name ).getPage() == "world_default" ) {
            WORLD_OPTIONS[ name ].setValue( value );
        }
    }
}

bool WORLD::load_options()
{
    if( options_manager *const opts = resolve_world_options( options_ ) ) {
        WORLD_OPTIONS = opts->get_world_defaults();
    }

    const cata_path path = folder_path() / PATH_INFO::worldoptions();
    return read_from_file_optional_json( path, [this]( const JsonValue & jsin ) {
        this->load_options( jsin );
    } );
}

void load_world_option( const JsonObject &jo )
{
    JsonArray arr = jo.get_array( "options" );
    if( arr.empty() ) {
        jo.throw_error_at( "options", "no options specified" );
    }
    options_manager *const opts = resolve_world_options( nullptr );
    if( opts == nullptr ) {
        return;
    }
    for( const std::string line : arr ) {
        opts->get_option( line ).setValue( "true" );
    }
}

void load_external_option( const JsonObject &jo )
{
    const std::string name = jo.get_string( "name" );
    const std::string stype = jo.get_string( "stype" );
    const bool stub = jo.get_bool( "stub", false );
    if( stub ) {
        jo.allow_omitted_members();
        return;
    }
    options_manager *const opts = resolve_world_options( nullptr );
    if( opts == nullptr ) {
        return;
    }
    if( !opts->has_option( name ) ) {
        opts->add_external( name, "external_options", stype );
    }
    options_manager::cOpt &opt = opts->get_option( name );
    if( stype == "float" ) {
        opt.setValue( static_cast<float>( jo.get_float( "value" ) ) );
    } else if( stype == "int" ) {
        opt.setValue( jo.get_int( "value" ) );
    } else if( stype == "bool" ) {
        opt.setValue( std::string( jo.get_bool( "value" ) ? "true" : "false" ) );
    } else if( stype == "string" || stype == "string_input" ) {
        opt.setValue( jo.get_string( "value" ) );
    } else {
        jo.throw_error_at( "stype", "Unknown or unsupported stype for external option" );
    }
    opts->update_options_cache();
}

std::string worldfactory::get_world_name( const size_t index )
{
    size_t i = 0;
    for( const auto &elem : all_worlds ) {
        if( i == index ) {
            return elem.first;
        }
        i++;
    }
    return "";
}

size_t worldfactory::get_world_index( const std::string &name )
{
    size_t i = 0;
    for( const auto &elem : all_worlds ) {
        if( elem.first == name ) {
            return i;
        }
        i++;
    }
    return 0;
}

bool worldfactory::delete_world( const std::string &worldname, const bool delete_folder )
{
    if( !has_world( worldname ) ) {
        DebugLog( D_ERROR, D_MAIN ) << "Unable to delete unknown world '" << worldname << "'";
        return false;
    }

    const cata_path worldpath = get_world( worldname )->folder_path();
    std::set<std::filesystem::path> directory_paths;

    if( delete_folder ) {
        const std::filesystem::path unrelative_worldpath = worldpath.get_unrelative_path();
        std::error_code ec;
        if( !remove_world_directory( unrelative_worldpath, ec ) ) {
            DebugLog( D_ERROR, D_MAIN ) << "Unable to delete world directory ['"
                                        << unrelative_worldpath.generic_u8string() << "']: "
                                        << ec.message();
            return false;
        }
        remove_world( worldname );
        return true;
    }

    auto file_paths = get_files_from_path( "", worldpath, true, true );
    const auto end = std::remove_if( file_paths.begin(), file_paths.end(), isForbidden );
    file_paths.erase( end, file_paths.end() );

    for( cata_path &file_path : file_paths ) {
        std::filesystem::path folder_path = file_path.get_unrelative_path().parent_path();
        while( folder_path.filename() != std::filesystem::u8path( worldname ) ) {
            directory_paths.insert( folder_path );
            folder_path = folder_path.parent_path();
        }
    }

    for( cata_path &file : file_paths ) {
        remove_file( file );
    }

    for( auto it = directory_paths.rbegin(); it != directory_paths.rend(); ++it ) {
        remove_directory( *it );
    }
    get_world( worldname )->world_saves.clear();
    return true;
}
