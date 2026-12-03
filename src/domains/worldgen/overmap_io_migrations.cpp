#include "domains/worldgen/overmap_internal.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/world/world_runtime.h"

namespace
{

bool overmap_compression_enabled( const overmap &om )
{
    const ccb::sim::WorldRuntime *const rt = om.world() != nullptr ? om.world() :
        ( g != nullptr ? &g->runtime() : nullptr );
    const WORLD *const cur_world = rt != nullptr ? rt->current_world() : nullptr;
    return cur_world != nullptr && cur_world->has_compression_enabled();
}

} // namespace

void overmap::populate( overmap_special_batch &enabled_specials )
{

    const region_settings_feature_flag &overmap_feature_flag = settings->overmap_feature_flag;
    const bool should_blacklist = !overmap_feature_flag.blacklist.empty();
    const bool should_whitelist = !overmap_feature_flag.whitelist.empty();

    // If this region's settings has blacklisted or whitelisted overmap feature flags, let's
    // filter our default batch.

    // Remove any items that have a flag that is present in the blacklist.
    if( should_blacklist ) {
        for( auto it = enabled_specials.begin(); it != enabled_specials.end(); ) {
            if( cata::sets_intersect( overmap_feature_flag.blacklist,
                                      it->special_details->get_flags() ) ) {
                it = enabled_specials.erase( it );
            } else {
                ++it;
            }
        }
    }

    // Remove any items which do not have any of the flags from the whitelist.
    if( should_whitelist ) {
        for( auto it = enabled_specials.begin(); it != enabled_specials.end(); ) {
            if( cata::sets_intersect( overmap_feature_flag.whitelist,
                                      it->special_details->get_flags() ) ) {
                ++it;
            } else {
                it = enabled_specials.erase( it );
            }
        }
    }
    try {
        open( enabled_specials );
    } catch( const std::exception &err ) {
        debugmsg( "overmap (%d,%d) failed to load: %s", loc.x(), loc.y(), err.what() );
    }
}

void overmap::populate()
{
    overmap_special_batch enabled_specials = overmap_specials::get_default_batch( loc,
        settings->get_settings_city().city_size );
    populate( enabled_specials );
}

static std::map<std::string, std::string> oter_id_migrations;
static std::map<oter_type_str_id, std::pair<translation, faction_id>> camp_migration_map;

void overmap::load_oter_id_migration( const JsonObject &jo )
{
    for( const JsonMember &kv : jo.get_object( "oter_ids" ) ) {
        const std::string old_id = kv.name();
        const std::string new_id = kv.get_string();
        // Allow overriding migrations for omts moved to mods
        if( old_id == new_id ) {
            if( auto it = oter_id_migrations.find( old_id ); it != oter_id_migrations.end() ) {
                oter_id_migrations.erase( it );
            }
        } else {
            // Allow overriding migrations for mods that have better omts to use
            oter_id_migrations.insert_or_assign( old_id, new_id );
        }
    }
}

void ccb::domains::registries::insert_platform_oter_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    oter_id_migrations.insert_or_assign( value.from_id, value.to_id );
}

void ccb::domains::registries::erase_platform_oter_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    oter_id_migrations.erase( value.from_id );
}

std::vector<std::pair<std::string, std::string>>
ccb::domains::registries::oter_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( oter_id_migrations.size() );
    for( const auto &[from_id, to_id] : oter_id_migrations ) {
        result.emplace_back( from_id, to_id );
    }
    return result;
}

void overmap::load_oter_id_camp_migration( const JsonObject &jo )
{
    std::string name;
    oter_type_str_id oter;
    faction_id owner;
    JsonObject jsobj = jo.get_object( "camp_migrations" );
    jsobj.read( "name", name );
    jsobj.read( "overmap_terrain", oter );
    jsobj.read( "faction", owner );
    camp_migration_map[ oter ] =
        std::pair<translation, faction_id>( translation::to_translation( name ), owner );
}

void overmap::reset_oter_id_camp_migrations()
{
    camp_migration_map.clear();
}

void overmap::reset_oter_id_migrations()
{
    oter_id_migrations.clear();
}

bool overmap::oter_id_should_have_camp( const oter_type_str_id &oter )
{
    return camp_migration_map.count( oter ) > 0;
}

bool overmap::is_oter_id_obsolete( const std::string &oterid )
{
    return oter_id_migrations.count( oterid ) > 0;
}

void overmap::migrate_oter_ids( const std::unordered_map<tripoint_om_omt, std::string> &points )
{
    for( const auto&[pos, old_id] : points ) {
        const oter_str_id new_id = oter_str_id( oter_id_migrations.at( old_id ) );
        const tripoint_abs_sm pos_abs = project_to<coords::sm>( project_combine( this->pos(), pos ) );

        if( new_id.is_valid() ) {
            DebugLog( D_WARNING, DC_ALL ) << "migrated oter_id '" << old_id << "' at " << pos_abs
                                          << " to '" << new_id.str() << "'";

            ter_set( pos, new_id );
        } else {
            debugmsg( "oter_id migration defined from '%s' to invalid ter_id '%s'", old_id, new_id.str() );
        }
    }
}

void overmap::migrate_camps( const std::vector<tripoint_abs_omt> &points ) const
{
    overmapbuffer &omb = ( world() != nullptr && world()->overmaps() != nullptr ) ?
                         *world()->overmaps() : *g->runtime().overmaps();
    for( const tripoint_abs_omt &point : points ) {
        std::optional<basecamp *> bcp = omb.find_camp( point.xy() );
        if( bcp ) {
            continue; // Already a camp nearby, can't put down another one
        }
        map &here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                    world()->current_map() : g->runtime().current_map();
        here.add_camp( point, "faction_camp", false );
        bcp = omb.find_camp( point.xy() );
        if( !bcp ) {
            debugmsg( "Camp placement failed during migration?!" );
            continue;
        }
        basecamp *temp_camp = *bcp;
        if( world() != nullptr ) {
            temp_camp->bind_world( world() );
        } else if( temp_camp->world() == nullptr && g != nullptr ) {
            temp_camp->bind_world( &g->runtime() );
        }
        const oter_type_str_id &keyvalue = ter( project_remain<coords::om>
                                                ( point ).remainder_tripoint )->get_type_id();
        temp_camp->set_owner( camp_migration_map[keyvalue].second );
        temp_camp->set_name( camp_migration_map[keyvalue].first.translated() );
        temp_camp->define_camp( point, "faction_base_bare_bones_NPC_camp_0", false );
    }
}

oter_id overmap::get_or_migrate_oter( const std::string &oterid )
{
    auto migration = oter_id_migrations.find( oterid );
    if( migration != oter_id_migrations.end() ) {
        return oter_id( migration->second );
    } else {
        return oter_id( oterid );
    }
}

void overmap::open( overmap_special_batch &enabled_specials )
{
    if( overmap_compression_enabled( *this ) ) {
        assure_dir_exist( PATH_INFO::current_dimension_save_path() / zzip_overmap_directory );
        const std::string terfilename = overmapbuffer::terrain_filename( loc );
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path zzip_path = PATH_INFO::current_dimension_save_path() / zzip_overmap_directory /
                                    terfilename_path
                                    +
                                    zzip_suffix;
        if( file_exist( zzip_path ) ) {
            std::optional<zzip> z = zzip::load( zzip_path.get_unrelative_path(),
                                                ( PATH_INFO::world_base_save_path() / "overmaps.dict" ).get_unrelative_path()
                                              );

            if( z && read_from_zzip_optional( *z, terfilename_path, [this]( std::string_view sv ) {
            std::istringstream is{ std::string( sv ) };
            unserialize( is );
            } ) ) {
                const cata_path plrfilename = overmapbuffer::player_filename( loc );
                read_from_file_optional( plrfilename, [this, &plrfilename]( std::istream & is ) {
                    unserialize_view( plrfilename, is );
                } );
                return;
            }
        }
    } else {
        const cata_path terfilename = PATH_INFO::current_dimension_save_path() /
                                      overmapbuffer::terrain_filename(
                                          loc );

        if( read_from_file_optional( terfilename, [this, &terfilename]( std::istream & is ) {
        unserialize( terfilename, is );
        } ) ) {
            const cata_path plrfilename = overmapbuffer::player_filename( loc );
            read_from_file_optional( plrfilename, [this, &plrfilename]( std::istream & is ) {
                unserialize_view( plrfilename, is );
            } );
            return;
        }
    }

    // pointers looks like (north, south, west, east)
    overmapbuffer &omb = ( world() != nullptr && world()->overmaps() != nullptr ) ?
                         *world()->overmaps() : *g->runtime().overmaps();
    std::vector<const overmap *> neighbors;
    neighbors.reserve( four_adjacent_offsets.size() );
    for( const point &adjacent : four_adjacent_offsets ) {
        neighbors.emplace_back( omb.get_existing( loc + adjacent ) );
    }
    generate( neighbors, enabled_specials );
}

// Note: this may throw io errors from std::ofstream
void overmap::save() const
{
    write_to_file( overmapbuffer::player_filename( loc ), [&]( std::ostream & stream ) {
        serialize_view( stream );
    } );

    if( overmap_compression_enabled( *this ) ) {
        const std::string terfilename = overmapbuffer::terrain_filename( loc );
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path overmaps_folder = PATH_INFO::current_dimension_save_path() / zzip_overmap_directory;
        assure_dir_exist( overmaps_folder );
        const cata_path zzip_path = overmaps_folder / terfilename_path + zzip_suffix;
        std::optional<zzip> z = zzip::load( zzip_path.get_unrelative_path(),
                                            ( PATH_INFO::world_base_save_path() / "overmaps.dict" ).get_unrelative_path()
                                          );
        if( !z ) {
            throw std::runtime_error(
                string_format(
                    "Failed to open %s",
                    zzip_path.get_unrelative_path().generic_u8string().c_str()
                )
            );
        }

        std::stringstream s;
        serialize( s );

        if( !z->add_file( terfilename_path, s.str() ) ) {
            throw std::runtime_error( string_format( "Failed to save omap %d.%d to %s", loc.x(),
                    loc.y(), zzip_path.get_unrelative_path().generic_u8string().c_str() ) );
        }
        cata_path tmp_path = zzip_path + ".tmp";
        if( z->compact_to( tmp_path.get_unrelative_path(), 2.0 ) ) {
            z.reset();
            rename_file( tmp_path, zzip_path );
        }
    } else {
        write_to_file( PATH_INFO::current_dimension_save_path() /
                       overmapbuffer::terrain_filename(
                           loc ), [&](
        std::ostream & stream ) {
            serialize( stream );
        } );
    }
}
