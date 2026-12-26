#include "domains/map/finite_water.h"
#include "domains/map/finite_water_internal.h"

#include <algorithm>
#include <map>
#include <tuple>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/map/submap.h"
#include "domains/map/map.h"

namespace finite_water::split
{

namespace
{

const ter_str_id ter_pond_water_sh( "t_pond_water_sh" );
const ter_str_id ter_pond_water_dp( "t_pond_water_dp" );
const ter_str_id ter_pond_water_dp_low( "t_pond_water_dp_low" );
const ter_str_id ter_pond_bottom_dry_sh( "t_pond_bottom_dry_sh" );
const ter_str_id ter_pond_bottom_dry_dp( "t_pond_bottom_dry_dp" );
const ter_str_id ter_salt_pond_water_sh( "t_salt_pond_water_sh" );
const ter_str_id ter_salt_pond_water_dp( "t_salt_pond_water_dp" );
const ter_str_id ter_salt_pond_water_dp_low( "t_salt_pond_water_dp_low" );
const ter_str_id ter_salt_pond_bottom_dry_sh( "t_salt_pond_bottom_dry_sh" );
const ter_str_id ter_salt_pond_bottom_dry_dp( "t_salt_pond_bottom_dry_dp" );
const ter_str_id ter_pool_water( "t_pool_water" );
const ter_str_id ter_pool_water_low( "t_pool_water_low" );
const ter_str_id ter_pool_water_shallow( "t_pool_water_shallow" );
const ter_str_id ter_pool_water_outdoors( "t_pool_water_outdoors" );
const ter_str_id ter_pool_water_outdoors_low( "t_pool_water_outdoors_low" );
const ter_str_id ter_pool_water_shallow_outdoors( "t_pool_water_shallow_outdoors" );
const ter_str_id ter_pool_bottom_dry( "t_pool_bottom_dry" );
const ter_str_id ter_pool_bottom_dry_shallow( "t_pool_bottom_dry_shallow" );
const ter_str_id ter_pool_bottom_dry_outdoors( "t_pool_bottom_dry_outdoors" );
const ter_str_id ter_pool_bottom_dry_shallow_outdoors( "t_pool_bottom_dry_shallow_outdoors" );
const ter_str_id ter_channel_dry( "t_channel_dry" );
const ter_str_id ter_channel_water_fresh( "t_channel_water_fresh" );
const ter_str_id ter_channel_water_salt( "t_channel_water_salt" );
const ter_str_id ter_channel_flowing_fresh( "t_channel_flowing_fresh" );
const ter_str_id ter_channel_flowing_salt( "t_channel_flowing_salt" );

const ter_str_id ter_water_sh( "t_water_sh" );
const ter_str_id ter_water_sh_underground( "t_water_sh_underground" );
const ter_str_id ter_water_dp( "t_water_dp" );
const ter_str_id ter_water_dp_underground( "t_water_dp_underground" );
const ter_str_id ter_water_moving_sh( "t_water_moving_sh" );
const ter_str_id ter_water_moving_sh_underground( "t_water_moving_sh_underground" );
const ter_str_id ter_water_moving_dp( "t_water_moving_dp" );
const ter_str_id ter_water_moving_dp_underground( "t_water_moving_dp_underground" );
const ter_str_id ter_swater_sh( "t_swater_sh" );
const ter_str_id ter_swater_sh_underground( "t_swater_sh_underground" );
const ter_str_id ter_swater_dp( "t_swater_dp" );
const ter_str_id ter_swater_dp_underground( "t_swater_dp_underground" );
const ter_str_id ter_swater_surf( "t_swater_surf" );
const ter_str_id ter_water_murky( "t_water_murky" );
const ter_str_id ter_water_sh_murky_underground( "t_water_sh_murky_underground" );
const ter_str_id ter_sewage( "t_sewage" );
const ter_str_id ter_water_hot( "t_water_hot" );
const ter_str_id ter_water_sh_flood( "t_water_sh_flood" );
const ter_str_id ter_nl_water_pool( "t_nl_water_pool" );
const ter_str_id ter_nl_water_pool_low( "t_nl_water_pool_low" );
const ter_str_id ter_interstice_mutagen_sh( "t_interstice_mutagen_sh" );
const ter_str_id ter_interstice_mutagen_pool( "t_interstice_mutagen_pool" );
const ter_str_id ter_murky_bottom_dry( "t_murky_bottom_dry" );
const ter_str_id ter_murky_bottom_dry_underground( "t_murky_bottom_dry_underground" );
const ter_str_id ter_sewage_bottom_dry( "t_sewage_bottom_dry" );
const ter_str_id ter_hot_spring_bottom_dry( "t_hot_spring_bottom_dry" );
const ter_str_id ter_flood_bottom_dry( "t_flood_bottom_dry" );
const ter_str_id ter_nl_pool_bottom_dry( "t_nl_pool_bottom_dry" );
const ter_str_id ter_interstice_bottom_dry_sh( "t_interstice_bottom_dry_sh" );
const ter_str_id ter_interstice_pool_bottom_dry( "t_interstice_pool_bottom_dry" );
const ter_str_id ter_water_pool_legacy( "t_water_pool" );
const ter_str_id ter_water_pool_shallow_legacy( "t_water_pool_shallow" );
const ter_str_id ter_water_pool_outdoors_legacy( "t_water_pool_outdoors" );
const ter_str_id ter_water_pool_shallow_outdoors_legacy( "t_water_pool_shallow_outdoors" );

const itype_id itype_water( "water" );
const itype_id itype_water_clean( "water_clean" );
const itype_id itype_salt_water( "salt_water" );
const itype_id itype_water_murky( "water_murky" );
const itype_id itype_water_sewage( "water_sewage" );
const itype_id itype_mutagen_interstice( "mutagen_interstice" );

bool set_terrain_at( map &here, const tripoint_abs_ms &p, const ter_id &tid );
bool is_pond_water_ter( const ter_id &tid );
bool is_pond_dry_ter( const ter_id &tid );
bool is_salt_pond_water_ter( const ter_id &tid );
bool is_salt_pond_dry_ter( const ter_id &tid );

} // namespace

bool locate_tile( const map &here, const tripoint_abs_ms &p, tile_location &loc )
{
    loc.bub = here.get_bub( p );
    tripoint_abs_sm abs_sm;
    point_sm_ms local;
    std::tie( abs_sm, local ) = project_remain<coords::sm>( p );
    loc.local = local;
    loc.in_bubble = here.inbounds( loc.bub );
    mapbuffer *const mb = here.world() != nullptr ? here.world()->submaps() : nullptr;
    loc.sm = mb != nullptr ? mb->lookup_submap( abs_sm ) : nullptr;
    return loc.sm != nullptr;
}

ter_id terrain_at( const map &here, const tripoint_abs_ms &p )
{
    tile_location loc;
    if( !locate_tile( here, p, loc ) ) {
        return ter_id();
    }
    return loc.sm->get_ter( loc.local );
}

itype_id canonical_liquid_id( const itype_id &liquid )
{
    return liquid == itype_water_clean ? itype_water : liquid;
}

bool is_legacy_pool_ter( const ter_id &tid )
{
    return tid == ter_water_pool_legacy || tid == ter_water_pool_shallow_legacy ||
           tid == ter_water_pool_outdoors_legacy ||
           tid == ter_water_pool_shallow_outdoors_legacy;
}

bool is_pond_or_pool_ter( const ter_id &tid )
{
    return is_pond_water_ter( tid ) || is_pond_dry_ter( tid ) ||
           is_salt_pond_water_ter( tid ) || is_salt_pond_dry_ter( tid );
}

bool is_fresh_channel_ter( const ter_id &tid )
{
    return tid == ter_channel_water_fresh || tid == ter_channel_flowing_fresh;
}

bool is_salt_channel_ter( const ter_id &tid )
{
    return tid == ter_channel_water_salt || tid == ter_channel_flowing_salt;
}

bool is_channel_ter( const ter_id &tid )
{
    return tid == ter_channel_dry || is_fresh_channel_ter( tid ) ||
           is_salt_channel_ter( tid );
}

namespace
{

bool is_pond_water_ter( const ter_id &tid )
{
    return tid == ter_pond_water_sh || tid == ter_pond_water_dp || tid == ter_pond_water_dp_low ||
           tid == ter_pool_water || tid == ter_pool_water_low || tid == ter_pool_water_shallow ||
           tid == ter_pool_water_outdoors || tid == ter_pool_water_outdoors_low ||
           tid == ter_pool_water_shallow_outdoors;
}

bool is_salt_pond_water_ter( const ter_id &tid )
{
    return tid == ter_salt_pond_water_sh || tid == ter_salt_pond_water_dp ||
           tid == ter_salt_pond_water_dp_low;
}

bool is_salt_pond_dry_ter( const ter_id &tid )
{
    return tid == ter_salt_pond_bottom_dry_sh || tid == ter_salt_pond_bottom_dry_dp;
}

bool is_other_water_ter( const ter_id &tid )
{
    return tid == ter_water_murky || tid == ter_water_sh_murky_underground ||
           tid == ter_sewage || tid == ter_water_hot || tid == ter_water_sh_flood ||
           tid == ter_nl_water_pool || tid == ter_nl_water_pool_low ||
           tid == ter_interstice_mutagen_sh ||
           tid == ter_interstice_mutagen_pool;
}

bool is_other_dry_ter( const ter_id &tid )
{
    return tid == ter_murky_bottom_dry || tid == ter_murky_bottom_dry_underground ||
           tid == ter_sewage_bottom_dry || tid == ter_hot_spring_bottom_dry ||
           tid == ter_flood_bottom_dry || tid == ter_nl_pool_bottom_dry ||
           tid == ter_interstice_bottom_dry_sh || tid == ter_interstice_pool_bottom_dry;
}

ter_str_id wet_terrain_for_other_dry( const ter_id &tid )
{
    if( tid == ter_murky_bottom_dry_underground ) {
        return ter_water_sh_murky_underground;
    }
    if( tid == ter_sewage_bottom_dry ) {
        return ter_sewage;
    }
    if( tid == ter_hot_spring_bottom_dry ) {
        return ter_water_hot;
    }
    if( tid == ter_flood_bottom_dry ) {
        return ter_water_sh_flood;
    }
    if( tid == ter_nl_pool_bottom_dry ) {
        return ter_nl_water_pool;
    }
    if( tid == ter_interstice_bottom_dry_sh ) {
        return ter_interstice_mutagen_sh;
    }
    if( tid == ter_interstice_pool_bottom_dry ) {
        return ter_interstice_mutagen_pool;
    }
    return ter_water_murky;
}


itype_id liquid_for_other_dry( const ter_id &tid )
{
    if( tid == ter_sewage_bottom_dry ) {
        return itype_water_sewage;
    }
    if( tid == ter_nl_pool_bottom_dry ) {
        return itype_salt_water;
    }
    if( tid == ter_interstice_bottom_dry_sh || tid == ter_interstice_pool_bottom_dry ) {
        return itype_mutagen_interstice;
    }
    return tid == ter_murky_bottom_dry || tid == ter_murky_bottom_dry_underground ||
           tid == ter_hot_spring_bottom_dry ? itype_water_murky : itype_water;
}

ter_str_id finite_terrain_for_legacy( const ter_id &tid )
{
    if( tid == ter_swater_dp || tid == ter_swater_dp_underground ) {
        return ter_salt_pond_water_dp;
    }
    if( tid == ter_swater_sh || tid == ter_swater_sh_underground || tid == ter_swater_surf ) {
        return ter_salt_pond_water_sh;
    }
    if( tid == ter_water_dp || tid == ter_water_dp_underground ||
        tid == ter_water_moving_dp || tid == ter_water_moving_dp_underground ) {
        return ter_pond_water_dp;
    }
    if( tid == ter_water_pool_legacy ) {
        return ter_pool_water;
    }
    if( tid == ter_water_pool_shallow_legacy ) {
        return ter_pool_water_shallow;
    }
    if( tid == ter_water_pool_outdoors_legacy ) {
        return ter_pool_water_outdoors;
    }
    if( tid == ter_water_pool_shallow_outdoors_legacy ) {
        return ter_pool_water_shallow_outdoors;
    }
    if( tid == ter_water_moving_sh || tid == ter_water_moving_sh_underground ) {
        return ter_channel_water_fresh;
    }
    return ter_pond_water_sh;
}

bool is_pond_dry_ter( const ter_id &tid )
{
    return tid == ter_pond_bottom_dry_sh || tid == ter_pond_bottom_dry_dp ||
           tid == ter_pool_bottom_dry || tid == ter_pool_bottom_dry_shallow ||
           tid == ter_pool_bottom_dry_outdoors || tid == ter_pool_bottom_dry_shallow_outdoors;
}

ter_str_id wet_terrain_for_dry( const ter_id &tid )
{
    if( tid == ter_pond_bottom_dry_dp ) {
        return ter_pond_water_dp;
    }
    if( tid == ter_pool_bottom_dry ) {
        return ter_pool_water;
    }
    if( tid == ter_pool_bottom_dry_shallow ) {
        return ter_pool_water_shallow;
    }
    if( tid == ter_pool_bottom_dry_outdoors ) {
        return ter_pool_water_outdoors;
    }
    if( tid == ter_pool_bottom_dry_shallow_outdoors ) {
        return ter_pool_water_shallow_outdoors;
    }
    return ter_pond_water_sh;
}

ter_str_id wet_terrain_for_salt_dry( const ter_id &tid )
{
    return tid == ter_salt_pond_bottom_dry_dp ? ter_salt_pond_water_dp :
           ter_salt_pond_water_sh;
}

ter_str_id terrain_for_water_level( const ter_id &tid, int charges )
{
    const bool low = charges <= 400;
    if( tid == ter_pond_water_dp || tid == ter_pond_water_dp_low ) {
        return low ? ter_pond_water_dp_low : ter_pond_water_dp;
    }
    if( tid == ter_pool_water || tid == ter_pool_water_low ) {
        return low ? ter_pool_water_low : ter_pool_water;
    }
    if( tid == ter_pool_water_outdoors || tid == ter_pool_water_outdoors_low ) {
        return low ? ter_pool_water_outdoors_low : ter_pool_water_outdoors;
    }
    if( tid == ter_salt_pond_water_dp || tid == ter_salt_pond_water_dp_low ) {
        return low ? ter_salt_pond_water_dp_low : ter_salt_pond_water_dp;
    }
    if( tid == ter_nl_water_pool || tid == ter_nl_water_pool_low ) {
        return low ? ter_nl_water_pool_low : ter_nl_water_pool;
    }
    return tid.id();
}

bool is_core_fresh_water( const ter_id &tid )
{
    return tid == ter_water_sh || tid == ter_water_sh_underground ||
           tid == ter_water_dp || tid == ter_water_dp_underground ||
           tid == ter_water_moving_sh || tid == ter_water_moving_sh_underground ||
           tid == ter_water_moving_dp || tid == ter_water_moving_dp_underground;
}

bool is_core_salt_water( const ter_id &tid )
{
    return tid == ter_swater_sh || tid == ter_swater_sh_underground ||
           tid == ter_swater_dp || tid == ter_swater_dp_underground ||
           tid == ter_swater_surf;
}

bool is_legacy_closed_water( const ter_id &tid )
{
    return tid == ter_water_sh || tid == ter_water_sh_underground ||
           tid == ter_water_dp || tid == ter_water_dp_underground ||
           tid == ter_water_moving_sh || tid == ter_water_moving_sh_underground ||
           tid == ter_water_moving_dp || tid == ter_water_moving_dp_underground ||
           is_legacy_pool_ter( tid ) || is_core_salt_water( tid );
}

std::optional<ter_id> legacy_water_target( const map &here, const tripoint_abs_ms &p,
        const ter_id &tid )
{
    if( !is_legacy_closed_water( tid ) ) {
        return std::nullopt;
    }
    if( here.world() == nullptr || here.world()->overmaps() == nullptr ) {
        return std::nullopt;
    }
    overmapbuffer &omb = *here.world()->overmaps();
    const oter_id omt = omb.ter( project_to<coords::omt>( p ) );
    if( is_core_fresh_water( tid ) &&
        ( is_lake_or_river( omt ) || omt->has_flag( oter_flags::stream ) ) ) {
        return std::nullopt;
    }
    if( is_core_salt_water( tid ) && is_ocean( omt ) ) {
        return std::nullopt;
    }
    return finite_terrain_for_legacy( tid ).id();
}

ter_id migrate_legacy_water( map &here, const tripoint_abs_ms &p, const ter_id &tid )
{
    const std::optional<ter_id> migrated = legacy_water_target( here, p, tid );
    if( !migrated ) {
        return tid;
    }
    if( set_terrain_at( here, p, *migrated ) ) {
        return *migrated;
    }
    return tid;
}

tile_water_kind classify_uncached_impl( map *mutable_here, const map &here,
                                        const tripoint_abs_ms &p )
{
    ter_id tid = terrain_at( here, p );
    if( tid == ter_id() ) {
        return tile_water_kind::not_water;
    }
    if( mutable_here != nullptr ) {
        tid = migrate_legacy_water( *mutable_here, p, tid );
    } else if( const std::optional<ter_id> migrated = legacy_water_target( here, p, tid ) ) {
        tid = *migrated;
    }
    if( tid == ter_channel_dry ) {
        return tile_water_kind::channel_dry;
    }
    if( is_fresh_channel_ter( tid ) ) {
        return tile_water_kind::channel_fresh;
    }
    if( is_salt_channel_ter( tid ) ) {
        return tile_water_kind::channel_salt;
    }
    if( is_pond_water_ter( tid ) ) {
        return tile_water_kind::pond_water;
    }
    if( is_pond_dry_ter( tid ) ) {
        return tile_water_kind::pond_dry;
    }
    if( is_salt_pond_water_ter( tid ) ) {
        return tile_water_kind::salt_pond_water;
    }
    if( is_salt_pond_dry_ter( tid ) ) {
        return tile_water_kind::salt_pond_dry;
    }
    if( is_other_water_ter( tid ) ) {
        return tile_water_kind::other_water;
    }
    if( is_other_dry_ter( tid ) ) {
        return tile_water_kind::other_dry;
    }

    // JSON-defined finite water surfaces using the same hidden-state
    // contract participate without requiring their terrain id to be added to
    // this file.  Built-in dry bottoms still have explicit reverse mappings
    // so they can be refilled after depletion.
    const ter_t &ter = tid.obj();
    const bool hidden_finite = !ter.liquid_source_item_id.is_null() &&
                               ter.liquid_source_count != std::make_pair( 0, 0 ) &&
                               !ter.dries_to.is_empty() && !ter.dries_to.is_null();
    if( hidden_finite && ( ter.liquid_source_item_id == itype_water ||
                           ter.liquid_source_item_id == itype_water_clean ) ) {
        return tile_water_kind::pond_water;
    }
    if( hidden_finite && ter.liquid_source_item_id == itype_id( "salt_water" ) ) {
        return tile_water_kind::salt_pond_water;
    }
    if( hidden_finite ) {
        return tile_water_kind::other_water;
    }

    overmapbuffer *const omb = here.world() != nullptr ? here.world()->overmaps() : nullptr;
    const oter_id omt = omb != nullptr ? omb->ter( project_to<coords::omt>( p ) ) :
                        oter_id();
    if( omb != nullptr && is_core_fresh_water( tid ) &&
        ( is_lake_or_river( omt ) || omt->has_flag( oter_flags::stream ) ) ) {
        return tile_water_kind::natural_fresh;
    }
    if( omb != nullptr && is_core_salt_water( tid ) && is_ocean( omt ) ) {
        return tile_water_kind::natural_salt;
    }
    if( !ter.liquid_source_item_id.is_null() &&
        ter.liquid_source_count == std::make_pair( 0, 0 ) ) {
        return tile_water_kind::natural_other;
    }
    return tile_water_kind::not_water;
}

int tile_water_capacity( const ter_t &ter )
{
    return ter.liquid_source_count == std::make_pair( 0, 0 ) ? 0 :
           ter.liquid_source_count.second;
}

bool uses_hidden_finite_liquid( const ter_t &ter )
{
    return !ter.liquid_source_item_id.is_null() &&
           ter.liquid_source_count != std::make_pair( 0, 0 ) &&
           !ter.dries_to.is_empty() && !ter.dries_to.is_null();
}

bool set_terrain_at( map &here, const tripoint_abs_ms &p, const ter_id &tid )
{
    tile_location loc;
    if( !locate_tile( here, p, loc ) ) {
        return false;
    }
    if( loc.sm->get_ter( loc.local ) == tid ) {
        return true;
    }
    if( loc.in_bubble ) {
        here.ter_set( loc.bub, tid );
        return here.ter( loc.bub ) == tid;
    }
    loc.sm->player_adjusted_map = true;
    loc.sm->set_ter( loc.local, tid );
    loc.sm->clear_terrain_growth( loc.local );
    loc.sm->set_map_damage( loc.local, 0 );
    loc.sm->clear_original_ter( loc.local );
    return true;
}

} // namespace

tile_water_kind classify_uncached( map &here, const tripoint_abs_ms &p )
{
    return classify_uncached_impl( &here, here, p );
}

tile_water_kind classify_uncached_readonly( const map &here, const tripoint_abs_ms &p )
{
    return classify_uncached_impl( nullptr, here, p );
}

tile_water_kind tile_classifier::get( const tripoint_abs_ms &p )
{
    const auto found = cache.find( p );
    if( found != cache.end() ) {
        return found->second;
    }
    return cache.emplace( p, classify_uncached_readonly( here, p ) ).first->second;
}

int tile_water_charges( map &here, const tripoint_abs_ms &p )
{
    tile_location loc;
    if( !locate_tile( here, p, loc ) ) {
        return 0;
    }
    const ter_t &ter = loc.sm->get_ter( loc.local ).obj();
    if( uses_hidden_finite_liquid( ter ) ) {
        if( loc.sm->has_finite_liquid( loc.local ) ) {
            return loc.sm->get_finite_liquid( loc.local );
        }

        // Lazy migration covers already-loaded legacy submaps as well as old
        // saves whose water item was missing.  Once absorbed, the liquid is no
        // longer part of the visible/pickable ground stack.
        int legacy_total = 0;
        cata::colony<item> &items = loc.sm->get_items( loc.local );
        for( auto it = items.begin(); it != items.end(); ) {
            if( it->typeId() == ter.liquid_source_item_id ) {
                legacy_total += std::max( 0, it->charges );
                it = items.erase( it );
            } else {
                ++it;
            }
        }
        const int stored = legacy_total > 0 ?
                           std::min( legacy_total, tile_water_capacity( ter ) ) :
                           tile_water_capacity( ter );
        loc.sm->set_finite_liquid( loc.local, stored );
        return stored;
    }
    int total = 0;
    for( const item &it : loc.sm->get_items( loc.local ) ) {
        if( it.typeId() == ter.liquid_source_item_id && it.charges > 0 ) {
            total += it.charges;
        }
    }
    return total;
}

bool set_water_charges( map &here, const tripoint_abs_ms &p, int charges,
                        const itype_id &liquid_id )
{
    tile_location loc;
    if( !locate_tile( here, p, loc ) ) {
        return false;
    }
    ter_id tid = loc.sm->get_ter( loc.local );
    if( tid == ter_channel_dry ) {
        if( charges <= 0 ) {
            loc.sm->set_finite_liquid( loc.local, 0 );
            return true;
        }
        const ter_id wet_channel = liquid_id == itype_salt_water ? ter_channel_water_salt.id() :
                                   ter_channel_water_fresh.id();
        if( !set_terrain_at( here, p, wet_channel ) || !locate_tile( here, p, loc ) ) {
            return false;
        }
        tid = loc.sm->get_ter( loc.local );
    }
    if( is_pond_dry_ter( tid ) && charges <= 0 ) {
        loc.sm->set_finite_liquid( loc.local, 0 );
        return true;
    }
    if( is_pond_dry_ter( tid ) && charges > 0 ) {
        if( !set_terrain_at( here, p, wet_terrain_for_dry( tid ) ) ||
            !locate_tile( here, p, loc ) ) {
            return false;
        }
        tid = loc.sm->get_ter( loc.local );
    }
    if( is_salt_pond_dry_ter( tid ) && charges <= 0 ) {
        loc.sm->set_finite_liquid( loc.local, 0 );
        return true;
    }
    if( is_salt_pond_dry_ter( tid ) && charges > 0 ) {
        if( !set_terrain_at( here, p, wet_terrain_for_salt_dry( tid ) ) ||
            !locate_tile( here, p, loc ) ) {
            return false;
        }
        tid = loc.sm->get_ter( loc.local );
    }
    if( is_other_dry_ter( tid ) && charges <= 0 ) {
        loc.sm->set_finite_liquid( loc.local, 0 );
        return true;
    }
    if( is_other_dry_ter( tid ) && charges > 0 ) {
        if( canonical_liquid_id( liquid_for_other_dry( tid ) ) !=
            canonical_liquid_id( liquid_id ) ||
            !set_terrain_at( here, p, wet_terrain_for_other_dry( tid ) ) ||
            !locate_tile( here, p, loc ) ) {
            return false;
        }
        tid = loc.sm->get_ter( loc.local );
    }

    const ter_t &ter = tid.obj();
    if( ter.liquid_source_item_id.is_null() ||
        ter.liquid_source_count == std::make_pair( 0, 0 ) ||
        canonical_liquid_id( ter.liquid_source_item_id ) != canonical_liquid_id( liquid_id ) ) {
        return false;
    }
    if( uses_hidden_finite_liquid( ter ) ) {
        loc.sm->player_adjusted_map = true;
        loc.sm->set_finite_liquid( loc.local, std::max( 0, charges ) );
        if( charges > 0 ) {
            const ter_id level_terrain = terrain_for_water_level( tid, charges ).id();
            return level_terrain == tid || set_terrain_at( here, p, level_terrain );
        }
        if( !ter.dries_to.is_empty() && !ter.dries_to.is_null() ) {
            return set_terrain_at( here, p, ter.dries_to );
        }
        return true;
    }
    cata::colony<item> &items = loc.sm->get_items( loc.local );
    for( auto it = items.begin(); it != items.end(); ) {
        if( it->typeId() == ter.liquid_source_item_id ) {
            it = items.erase( it );
        } else {
            ++it;
        }
    }
    if( charges > 0 ) {
        item water( ter.liquid_source_item_id, calendar::start_of_cataclysm_for( here.world() ) );
        water.charges = charges;
        items.insert( std::move( water ) );
        return true;
    }
    if( !ter.dries_to.is_empty() && !ter.dries_to.is_null() ) {
        return set_terrain_at( here, p, ter.dries_to );
    }
    return true;
}

itype_id finite_liquid_id_at( map &here, const tripoint_abs_ms &p, tile_water_kind kind )
{
    switch( kind ) {
        case tile_water_kind::channel_fresh:
        case tile_water_kind::pond_water:
        case tile_water_kind::pond_dry:
            return itype_water;
        case tile_water_kind::channel_salt:
        case tile_water_kind::salt_pond_water:
        case tile_water_kind::salt_pond_dry:
            return itype_salt_water;
        case tile_water_kind::other_water:
            return canonical_liquid_id( terrain_at( here, p )->liquid_source_item_id );
        case tile_water_kind::other_dry:
            return canonical_liquid_id( liquid_for_other_dry( terrain_at( here, p ) ) );
        case tile_water_kind::not_water:
        case tile_water_kind::natural_fresh:
        case tile_water_kind::natural_salt:
        case tile_water_kind::natural_other:
        case tile_water_kind::channel_dry:
            return itype_id::NULL_ID();
    }
    return itype_id::NULL_ID();
}

bool belongs_to_finite_body( map &here, const tripoint_abs_ms &p, tile_water_kind kind,
                             const itype_id &liquid_id )
{
    const itype_id canonical = canonical_liquid_id( liquid_id );
    if( kind == tile_water_kind::channel_dry ) {
        return canonical == itype_water || canonical == itype_salt_water;
    }
    return !canonical.is_null() && finite_liquid_id_at( here, p, kind ) == canonical;
}

int capacity_at( map &here, const tripoint_abs_ms &p )
{
    ter_id tid = terrain_at( here, p );
    if( is_pond_dry_ter( tid ) ) {
        tid = wet_terrain_for_dry( tid ).id();
    } else if( is_salt_pond_dry_ter( tid ) ) {
        tid = wet_terrain_for_salt_dry( tid ).id();
    } else if( is_other_dry_ter( tid ) ) {
        tid = wet_terrain_for_other_dry( tid ).id();
    } else if( tid == ter_channel_dry ) {
        tid = ter_channel_water_fresh.id();
    }
    return tile_water_capacity( tid.obj() );
}

void set_channel_flow_state( map &here, const std::vector<tripoint_abs_ms> &tiles,
                             bool flowing, bool salt )
{
    const ter_id target = salt ?
                          ( flowing ? ter_channel_flowing_salt.id() : ter_channel_water_salt.id() ) :
                          ( flowing ? ter_channel_flowing_fresh.id() : ter_channel_water_fresh.id() );
    for( const tripoint_abs_ms &tile : tiles ) {
        const ter_id tid = terrain_at( here, tile );
        if( ( salt && is_salt_channel_ter( tid ) ) ||
            ( !salt && is_fresh_channel_ter( tid ) ) ) {
            set_terrain_at( here, tile, target );
        }
    }
}

} // namespace finite_water::split
