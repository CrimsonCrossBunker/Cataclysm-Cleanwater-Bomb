#include "map_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/vehicles/vehicle.h"
#include "domains/creatures/monster.h"

static const itype_id itype_car_key_fob( "car_key_fob" );
static const species_id species_ZOMBIE( "ZOMBIE" );

namespace
{

bool is_residential_house_omt( const oter_id &om )
{
    if( !om ) {
        return false;
    }
    const std::string &id = om.id().str();
    const auto starts = [&id]( std::string_view prefix ) {
        return id.rfind( prefix, 0 ) == 0;
    };
    return starts( "house" ) || starts( "bungalow" ) || starts( "rural_house" ) ||
           starts( "duplex" ) || starts( "apart" ) || starts( "mansion" ) ||
           starts( "trailer_residential" ) || starts( "mobile_home" ) ||
           starts( "trailer_hub" ) || starts( "farm" );
}

bool is_preferred_key_surface( const furn_id &fid )
{
    static const std::array<furn_str_id, 8> surfaces = {
        furn_str_id( "f_dresser" ), furn_str_id( "f_table" ), furn_str_id( "f_table_fancy" ),
        furn_str_id( "f_coffee_table" ), furn_str_id( "f_desk" ), furn_str_id( "f_counter" ),
        furn_str_id( "f_sofa" ), furn_str_id( "f_armchair" )
    };
    for( const furn_str_id &s : surfaces ) {
        if( fid == s.id() ) {
            return true;
        }
    }
    return false;
}

item make_paired_car_key( const map &here, const vehicle &veh )
{
    item key( itype_car_key_fob, calendar::start_of_cataclysm_for( here.world() ) );
    key.set_var( "vehicle_lock_id", std::to_string( veh.lock_key_id ) );
    key.set_var( "vehicle_key_name", veh.name );
    return key;
}

bool place_key_in_house_bounds( map &m, const tripoint_bub_ms &bmin, const tripoint_bub_ms &bmax,
                                const item &key )
{
    std::vector<tripoint_bub_ms> preferred;
    std::vector<tripoint_bub_ms> fallback;
    const int z = bmin.z();
    for( int y = bmin.y(); y <= bmax.y(); ++y ) {
        for( int x = bmin.x(); x <= bmax.x(); ++x ) {
            const tripoint_bub_ms p( x, y, z );
            if( !m.inbounds( p ) || m.veh_at( p ) || m.is_outside( p ) ||
                !m.can_put_items_ter_furn( p ) ||
                m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOITEM, p ) ) {
                continue;
            }
            if( m.has_furn( p ) && is_preferred_key_surface( m.furn( p ) ) ) {
                preferred.push_back( p );
            } else if( m.passable( p ) ) {
                fallback.push_back( p );
            }
        }
    }
    std::vector<tripoint_bub_ms> &pool = !preferred.empty() ? preferred : fallback;
    if( pool.empty() ) {
        return false;
    }
    const tripoint_bub_ms chosen = random_entry( m.world(), pool );
    m.add_item_or_charges( chosen, key );
    return true;
}

bool monster_already_has_car_key( const monster &mon )
{
    return std::any_of( mon.inv.begin(), mon.inv.end(), []( const item & it ) {
        return it.typeId() == itype_car_key_fob;
    } );
}

std::vector<monster *> collect_zombie_key_candidates( map &m, const tripoint_bub_ms &vpos )
{
    std::vector<monster *> zombie_cands;
    if( m.world() == nullptr || m.world()->creatures() == nullptr ) {
        return zombie_cands;
    }
    for( const shared_ptr_fast<monster> &mon_sp : m.world()->creatures()->get_monsters_list() ) {
        monster *mon = mon_sp.get();
        if( mon == nullptr || mon->is_dead() || mon->is_hallucination() || !mon->death_drops ||
            !mon->type->in_species( species_ZOMBIE ) || mon->posz() != vpos.z() ||
            monster_already_has_car_key( *mon ) ) {
            continue;
        }
        if( rl_dist( mon->pos_bub( m ), vpos ) <= 48 ) {
            zombie_cands.push_back( mon );
        }
    }
    return zombie_cands;
}

void collect_house_key_tiles( const map &m, const tripoint_bub_ms &vpos,
                              std::vector<tripoint_bub_ms> &house_preferred,
                              std::vector<tripoint_bub_ms> &house_fallback )
{
    if( m.world() == nullptr || m.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *m.world()->overmaps();
    const int min_x = std::max( 0, vpos.x() - 36 );
    const int max_x = std::min( m.getmapsize() * SEEX - 1, vpos.x() + 36 );
    const int min_y = std::max( 0, vpos.y() - 36 );
    const int max_y = std::min( m.getmapsize() * SEEY - 1, vpos.y() + 36 );
    tripoint_abs_omt cached_omt;
    bool cached_is_house = false;
    bool has_cached = false;
    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const tripoint_bub_ms p( x, y, vpos.z() );
            const tripoint_abs_omt omt = project_to<coords::omt>( m.get_abs( p ) );
            if( !has_cached || omt != cached_omt ) {
                cached_omt = omt;
                cached_is_house = is_residential_house_omt( omb.ter_existing( omt ) );
                has_cached = true;
            }
            if( !cached_is_house || m.veh_at( p ) || m.is_outside( p ) ||
                !m.can_put_items_ter_furn( p ) ||
                m.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOITEM, p ) ) {
                continue;
            }
            if( m.has_furn( p ) && is_preferred_key_surface( m.furn( p ) ) ) {
                house_preferred.push_back( p );
            } else if( m.passable( p ) ) {
                house_fallback.push_back( p );
            }
        }
    }
}

} // namespace

void map::try_place_paired_key_for_vehicle( vehicle &veh )
{
    if( !veh.has_electronic_lock || veh.lock_key_id == 0 || !veh.key_spawn_pending ) {
        return;
    }
    const tripoint_bub_ms vpos = veh.pos_bub( *this );
    std::vector<monster *> zombie_cands = collect_zombie_key_candidates( *this, vpos );
    std::vector<tripoint_bub_ms> house_preferred;
    std::vector<tripoint_bub_ms> house_fallback;
    collect_house_key_tiles( *this, vpos, house_preferred, house_fallback );

    const bool has_house = !house_preferred.empty() || !house_fallback.empty();
    const bool has_zombie = !zombie_cands.empty();
    if( !has_house && !has_zombie ) {
        return;
    }

    const bool choose_house = has_house && ( !has_zombie || ccb::sim::random::chance( world(), 2 ) );
    if( choose_house ) {
        std::vector<tripoint_bub_ms> &pool = !house_preferred.empty() ? house_preferred : house_fallback;
        add_item_or_charges( random_entry( world(), pool ), make_paired_car_key( *this, veh ) );
        veh.key_spawn_pending = false;
    } else if( has_zombie ) {
        monster *chosen = random_entry( world(), zombie_cands );
        chosen->inv.push_back( make_paired_car_key( *this, veh ) );
        veh.key_spawn_pending = false;
    }
}

void map::try_place_keys_for_house_area( const tripoint_abs_omt &omt_pos )
{
    if( world() == nullptr || world()->overmaps() == nullptr ||
        !is_residential_house_omt( world()->overmaps()->ter_existing( omt_pos ) ) ) {
        return;
    }
    const tripoint_abs_ms abs_origin = project_to<coords::ms>( omt_pos );
    const tripoint_bub_ms bmin = get_bub( abs_origin );
    const tripoint_bub_ms bmax = bmin + point( SEEX * 2 - 1, SEEY * 2 - 1 );
    if( !inbounds( bmin ) ) {
        return;
    }
    const tripoint_bub_ms center = bmin + point( SEEX, SEEY );
    for( const wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr || !wv.v->key_spawn_pending || wv.v->lock_key_id == 0 ||
            wv.pos.z() != omt_pos.z() ) {
            continue;
        }
        if( rl_dist( wv.pos, center ) <= 60 && ccb::sim::random::ratio( world(), 55, 100 ) ) {
            if( place_key_in_house_bounds( *this, bmin, bmax, make_paired_car_key( *this, *wv.v ) ) ) {
                wv.v->key_spawn_pending = false;
            }
        }
    }
}

void map::try_attach_paired_key_to_monster( monster &mon )
{
    if( !mon.type->in_species( species_ZOMBIE ) || mon.is_hallucination() ||
        !mon.death_drops || monster_already_has_car_key( mon ) ) {
        return;
    }
    const tripoint_bub_ms mpos = mon.pos_bub( *this );
    for( const wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr || !wv.v->key_spawn_pending || wv.v->lock_key_id == 0 ||
            wv.pos.z() != mpos.z() ) {
            continue;
        }
        if( rl_dist( wv.pos, mpos ) <= 48 && ccb::sim::random::chance( world(), 6 ) ) {
            mon.inv.push_back( make_paired_car_key( *this, *wv.v ) );
            wv.v->key_spawn_pending = false;
            break;
        }
    }
}
