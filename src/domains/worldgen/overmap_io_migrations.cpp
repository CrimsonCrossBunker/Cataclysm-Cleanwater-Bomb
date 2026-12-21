#include "domains/worldgen/overmap_internal.h"
#include "domains/game/init.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"

#include <utility>
#include <vector>

namespace ccb::domains::registries
{
struct overmap_migration_catalog_state {
    std::map<std::string, std::string> oter_id_migrations;
    std::map<oter_type_str_id, std::pair<translation, faction_id>> camp_migration_map;
};
} // namespace ccb::domains::registries

void overmap::filter_specials_by_region( overmap_special_batch &enabled_specials ) const
{
    const region_settings_feature_flag &overmap_feature_flag = settings->overmap_feature_flag;
    const bool should_blacklist = !overmap_feature_flag.blacklist.empty();
    const bool should_whitelist = !overmap_feature_flag.whitelist.empty();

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
}

void overmap::populate( overmap_special_batch &enabled_specials )
{
    filter_specials_by_region( enabled_specials );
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

void overmap::generate_speculative( overmap_speculative_ctx &ctx )
{
    overmap_special_batch enabled_specials = overmap_specials::get_default_batch( loc,
            settings->get_settings_city().city_size );
    filter_specials_by_region( enabled_specials );
    overmap_speculative_ctx *const prev_ctx = spec_ctx_;
    spec_ctx_ = &ctx;
    on_out_of_scope reset_ctx( [this, prev_ctx]() {
        spec_ctx_ = prev_ctx;
    } );
    std::vector<const overmap *> empty_neighbors( four_adjacent_offsets.size(), nullptr );
    try {
        generate( empty_neighbors, enabled_specials );
    } catch( const std::exception & ) {
        ctx.aborted = true;
    }
}

namespace
{

ccb::domains::registries::overmap_migration_catalog_state &migration_state()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::overmap_migration_catalog_state>();
}

ccb::domains::registries::overmap_migration_catalog_state *find_migration_state() noexcept
{
    return DynamicDataLoader::get_instance()
           .find_domain_state<ccb::domains::registries::overmap_migration_catalog_state>();
}

} // namespace

void overmap::load_oter_id_migration( const JsonObject &jo )
{
    auto &oter_id_migrations = migration_state().oter_id_migrations;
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
    migration_state().oter_id_migrations.insert_or_assign( value.from_id, value.to_id );
}

void ccb::domains::registries::erase_platform_oter_migration(
    const ccb::domains::registries::PlatformMigrationData &value )
{
    if( auto *const state = find_migration_state() ) {
        state->oter_id_migrations.erase( value.from_id );
    }
}

std::vector<std::pair<std::string, std::string>>
        ccb::domains::registries::oter_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    const auto *const state = find_migration_state();
    if( state == nullptr ) {
        return result;
    }
    result.reserve( state->oter_id_migrations.size() );
    for( const auto &[from_id, to_id] : state->oter_id_migrations ) {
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
    migration_state().camp_migration_map[ oter ] =
        std::pair<translation, faction_id>( translation::to_translation( name ), owner );
}

void overmap::reset_oter_id_camp_migrations()
{
    if( auto *const state = find_migration_state() ) {
        state->camp_migration_map.clear();
    }
}

void overmap::reset_oter_id_migrations()
{
    if( auto *const state = find_migration_state() ) {
        state->oter_id_migrations.clear();
    }
}

bool overmap::oter_id_should_have_camp( const oter_type_str_id &oter )
{
    const auto *const state = find_migration_state();
    return state != nullptr && state->camp_migration_map.count( oter ) > 0;
}

bool overmap::is_oter_id_obsolete( const std::string &oterid )
{
    const auto *const state = find_migration_state();
    return state != nullptr && state->oter_id_migrations.count( oterid ) > 0;
}

void overmap::migrate_oter_ids( const std::unordered_map<tripoint_om_omt, std::string> &points )
{
    const auto *const state = find_migration_state();
    if( state == nullptr ) {
        return;
    }
    for( const auto&[pos, old_id] : points ) {
        const oter_str_id new_id = oter_str_id( state->oter_id_migrations.at( old_id ) );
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
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    map *const here = ( world() != nullptr && world()->active_map_context() != nullptr ) ?
                      &world()->current_map() : nullptr;
    if( omb == nullptr || here == nullptr || points.empty() ) {
        return;
    }
    auto &camp_migration_map = migration_state().camp_migration_map;
    for( const tripoint_abs_omt &point : points ) {
        std::optional<basecamp *> bcp = omb->find_camp( point.xy() );
        if( bcp ) {
            continue; // Already a camp nearby, can't put down another one
        }
        here->add_camp( point, "faction_camp", false );
        bcp = omb->find_camp( point.xy() );
        if( !bcp ) {
            debugmsg( "Camp placement failed during migration?!" );
            continue;
        }
        basecamp *temp_camp = *bcp;
        temp_camp->bind_world( world() );
        const oter_type_str_id &keyvalue = ter( project_remain<coords::om>
                                                ( point ).remainder_tripoint )->get_type_id();
        temp_camp->set_owner( camp_migration_map[keyvalue].second );
        temp_camp->set_name( camp_migration_map[keyvalue].first.translated() );
        temp_camp->define_camp( point, "faction_base_bare_bones_NPC_camp_0", false );
    }
}

oter_id overmap::get_or_migrate_oter( const std::string &oterid )
{
    const auto *const state = find_migration_state();
    if( state != nullptr ) {
        const auto migration = state->oter_id_migrations.find( oterid );
        if( migration != state->oter_id_migrations.end() ) {
            return oter_id( migration->second );
        }
    }
    return oter_id( oterid );
}
