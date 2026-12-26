#include "domains/creatures/monster_weather_dormancy.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <optional>

#include "domains/character/effect.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_hibernating( "hibernating" );
static const efftype_id effect_hibernation_disturbed( "hibernation_disturbed" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_weather_cold( "weather_cold" );
static const efftype_id effect_weather_torpor( "weather_torpor" );

static const mon_flag_str_id mon_flag_COLDPROOF( "COLDPROOF" );
static const mon_flag_str_id mon_flag_COLD_BLOODED( "COLD_BLOODED" );
static const mon_flag_str_id mon_flag_HIBERNATES( "HIBERNATES" );

static const species_id species_ZOMBIE( "ZOMBIE" );

namespace ccb::domains::creatures
{

struct weather_dormancy_access {
    static double &body_temp_c( monster &mon ) {
        return mon.weather_body_temperature_c;
    }
    static double body_temp_c( const monster &mon ) {
        return mon.weather_body_temperature_c;
    }
    static bool &exposure_initialized( monster &mon ) {
        return mon.weather_exposure_initialized;
    }
    static bool exposure_initialized( const monster &mon ) {
        return mon.weather_exposure_initialized;
    }
    static time_point &last_weather_update( monster &mon ) {
        return mon.last_weather_update;
    }
    static time_point last_weather_update( const monster &mon ) {
        return mon.last_weather_update;
    }
    static time_point &last_shelter_search( monster &mon ) {
        return mon.last_shelter_search;
    }
    static std::optional<tripoint_abs_ms> &weather_shelter( monster &mon ) {
        return mon.weather_shelter;
    }
};

} // namespace ccb::domains::creatures

namespace
{
map &dormancy_target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}

int zombie_cold_stage( const double body_temp_c )
{
    if( body_temp_c <= -15.0 ) {
        return 3;
    }
    if( body_temp_c <= -8.0 ) {
        return 2;
    }
    return body_temp_c < 0.0 ? 1 : 0;
}

bool wants_winter_shelter( const monster &mon )
{
    const ccb::sim::WorldRuntime *const rt = mon.world();
    if( rt == nullptr || rt->weather() == nullptr ) {
        return false;
    }
    const time_point now = calendar::now( rt );
    const season_type season = season_of_year( rt, now );
    const tripoint_abs_omt surface( project_to<coords::omt>( mon.pos_abs() ).xy(), 0 );
    return mon.has_flag( mon_flag_HIBERNATES.id() ) && mon.is_warm() &&
           !mon.in_species( species_ZOMBIE ) &&
           ( season == AUTUMN || season == WINTER ) &&
           rt->weather()->get_area_temperature( surface ) <
           units::from_celsius( mon.has_effect( effect_hibernating ) ? 10 : 5 );
}

bool wants_weather_shelter( const monster &mon )
{
    const ccb::sim::WorldRuntime *const rt = mon.world();
    if( rt == nullptr || rt->weather() == nullptr || rt->active_map_context() == nullptr ) {
        return false;
    }
    if( mon.in_species( species_ZOMBIE ) || mon.is_hallucination() ||
        mon.is_likely_underwater( dormancy_target_map( mon ) ) ||
        mon.has_flag( mon_flag_FIREY ) || mon.has_flag( mon_flag_COLDPROOF.id() ) ) {
        return false;
    }
    const bool ectotherm = !mon.is_warm() && ( mon.has_flag( mon_flag_COLD_BLOODED.id() ) ||
                           mon.has_flag( mon_flag_ARTHROPOD_BLOOD ) );
    return wants_winter_shelter( mon ) ||
           ( ( mon.has_flag( mon_flag_ANIMAL ) || ectotherm ) &&
             rt->weather()->get_area_temperature( project_to<coords::omt>( mon.pos_abs() ) ) <
             units::from_celsius( ectotherm ? 10 : -20 ) );
}

bool is_weather_shelter( const monster &mon, const tripoint_bub_ms &p )
{
    map &here = dormancy_target_map( mon );
    if( !here.inbounds( p ) ) {
        return false;
    }
    if( !here.is_outside( p ) || here.has_flag( ter_furn_flag::TFLAG_HIDE_PLACE, p ) ||
        ( mon.has_flag( mon_flag_SMALL_HIDER ) &&
          here.has_flag( ter_furn_flag::TFLAG_SMALL_HIDE, p ) ) ) {
        return true;
    }
    if( mon.has_flag( mon_flag_HIBERNATES.id() ) && mon.get_size() >= creature_size::medium &&
        here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ) ) {
        for( const tripoint_bub_ms &neighbor : here.points_in_radius( p, 1 ) ) {
            if( here.inbounds( neighbor ) && here.has_flag( ter_furn_flag::TFLAG_TREE, neighbor ) ) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

namespace ccb::domains::creatures
{

bool is_weather_frozen( const monster &mon )
{
    return mon.get_effect_int( effect_weather_cold ) >= 2;
}

bool is_deep_frozen( const monster &mon )
{
    return mon.get_effect_int( effect_weather_cold ) >= 3;
}

bool is_weather_dormant( const monster &mon )
{
    return mon.has_effect( effect_hibernating ) || mon.get_effect_int( effect_weather_torpor ) >= 2;
}

double frozen_temperature_c( const monster &mon )
{
    return weather_dormancy_access::body_temp_c( mon );
}

void warm_frozen_body( monster &mon, const int adjusted_damage )
{
    double &temp = weather_dormancy_access::body_temp_c( mon );
    temp = std::min( 20.0, temp + adjusted_damage * 0.15 );
}

void init_frozen_temperature( monster &mon, const double celsius )
{
    weather_dormancy_access::body_temp_c( mon ) = celsius;
    weather_dormancy_access::exposure_initialized( mon ) = true;
    weather_dormancy_access::last_weather_update( mon ) = calendar::now( mon.world() );
    const int stage = zombie_cold_stage( celsius );
    if( stage > 0 ) {
        mon.add_effect( effect_weather_cold, 1_turns, true, stage, true );
    }
}

void refresh_weather_exposure_if_initialized( monster &mon )
{
    ccb::sim::WorldRuntime *const rt = mon.world();
    if( weather_dormancy_access::exposure_initialized( mon ) && rt != nullptr &&
        rt->active_map_context() != nullptr &&
        rt->current_map().inbounds( mon.pos_bub( rt->current_map() ) ) ) {
        update_weather_exposure( mon, true );
    }
}

void inherit_weather_exposure( monster &mon, const monster &source )
{
    weather_dormancy_access::body_temp_c( mon ) = weather_dormancy_access::body_temp_c( source );
    weather_dormancy_access::exposure_initialized( mon ) =
        weather_dormancy_access::exposure_initialized( source );
    weather_dormancy_access::last_weather_update( mon ) =
        weather_dormancy_access::last_weather_update( source );
    if( is_weather_frozen( source ) ) {
        mon.add_effect( effect_weather_cold, 1_turns, true,
                        source.get_effect_int( effect_weather_cold ), true );
    }
    initialize_weather_exposure( mon );
}

void disturb_hibernation( monster &mon )
{
    if( mon.has_effect( effect_hibernating ) ) {
        mon.remove_effect( effect_hibernating );
        mon.add_effect( effect_hibernation_disturbed, 1_hours );
    }
}

void initialize_weather_exposure( monster &mon )
{
    if( !weather_dormancy_access::exposure_initialized( mon ) ) {
        const ccb::sim::WorldRuntime *const rt = mon.world();
        weather_dormancy_access::last_weather_update( mon ) =
            std::min( calendar::start_of_cataclysm_for( rt ), calendar::now( rt ) );
        weather_dormancy_access::exposure_initialized( mon ) = true;
    }
    update_weather_exposure( mon, true );
}

void update_weather_exposure( monster &mon, const bool force )
{
    ccb::sim::WorldRuntime *const rt = mon.world();
    if( rt == nullptr || rt->weather() == nullptr || rt->active_map_context() == nullptr ) {
        return;
    }
    const time_point now = calendar::now( rt );
    time_point &last_update = weather_dormancy_access::last_weather_update( mon );
    bool &initialized = weather_dormancy_access::exposure_initialized( mon );
    if( !initialized || last_update == calendar::before_time_starts ) {
        last_update = std::min( calendar::start_of_cataclysm_for( rt ), now );
        initialized = true;
    } else if( last_update > now ) {
        last_update = now;
    }
    if( !force && now - last_update < 1_minutes ) {
        return;
    }
    map &here = dormancy_target_map( mon );
    const bool exempt = mon.is_hallucination() || mon.has_flag( mon_flag_FIREY ) ||
                        mon.has_flag( mon_flag_COLDPROOF.id() );
    const bool undead = !exempt && mon.in_species( species_ZOMBIE );
    const bool ectotherm = !exempt && !mon.in_species( species_ZOMBIE ) && !mon.is_warm() &&
                           ( mon.has_flag( mon_flag_COLD_BLOODED.id() ) ||
                             mon.has_flag( mon_flag_ARTHROPOD_BLOOD ) );
    const bool sheltered = !here.is_outside( mon.pos_bub( here ) );
    const bool submerged = mon.is_likely_underwater( here );
    if( !exempt && wants_winter_shelter( mon ) && is_weather_shelter( mon, mon.pos_bub( here ) ) &&
        !mon.has_effect( effect_hibernation_disturbed ) && !mon.has_effect( effect_ridden ) &&
        !mon.has_effect( effect_harnessed ) ) {
        if( !mon.has_effect( effect_hibernating ) ) {
            mon.add_effect( effect_hibernating, 1_turns, true );
        }
    } else {
        mon.remove_effect( effect_hibernating );
    }
    if( !undead ) {
        mon.remove_effect( effect_weather_cold );
    }
    if( !ectotherm ) {
        mon.remove_effect( effect_weather_torpor );
    }
    if( !undead && !ectotherm ) {
        last_update = now;
        return;
    }
    double &body_temp = weather_dormancy_access::body_temp_c( mon );
    const double size_scale = 0.5 + static_cast<int>( mon.get_size() ) * 0.25;
    const double time_constant = to_seconds<double>( undead ? 2_hours : 30_minutes ) *
                                 size_scale * ( sheltered ? 4.0 : 1.0 );
    if( now - last_update >= 1_minutes ) {
        weather_manager &weather = *rt->weather();
        const units::temperature local_temperature = weather.get_temperature( mon.pos_bub( here ) );
        const units::temperature_delta local_modifier = local_temperature -
                weather.get_area_temperature( project_to<coords::omt>( mon.pos_abs() ) );
        // Bound catch-up work after long absences to at most 24 weather samples.
        time_point sample = std::max( last_update, now - 48_hours );
        while( sample < now ) {
            const time_point end = std::min( sample + 2_hours, now );
            const units::temperature ambient = end == now || mon.posz() < 0 ||
                                               weather.forced_temperature ? local_temperature :
                                               weather.get_historical_temperature( mon.pos_abs(), sample ) + local_modifier;
            const double temperature = submerged ? std::max( 4.0f, units::to_celsius( ambient ) ) :
                                       units::to_celsius( ambient );
            const double retention = std::exp( -to_seconds<double>( end - sample ) / time_constant );
            body_temp = temperature + ( body_temp - temperature ) * retention;
            sample = end;
        }
        last_update = now;
    }
    if( ectotherm ) {
        const bool torpid = mon.get_effect_int( effect_weather_torpor ) >= 2;
        const int stage = body_temp < ( torpid ? 8.0 : 2.0 ) ? 2 :
                          body_temp < 15.0 ? 1 : 0;
        if( stage == 0 ) {
            mon.remove_effect( effect_weather_torpor );
        } else if( mon.get_effect_int( effect_weather_torpor ) != stage ) {
            mon.add_effect( effect_weather_torpor, 1_turns, true, stage, true );
            mon.get_effect( effect_weather_torpor ).set_intensity( stage );
        }
        return;
    }
    const int stage = zombie_cold_stage( body_temp );
    if( stage == 0 ) {
        mon.remove_effect( effect_weather_cold );
    } else if( mon.get_effect_int( effect_weather_cold ) != stage ) {
        mon.add_effect( effect_weather_cold, 1_turns, true, stage, true );
        mon.get_effect( effect_weather_cold ).set_intensity( stage );
        if( stage >= 2 ) {
            mon.remove_effect( effect_bleed );
        }
    }
}

bool seek_weather_shelter_in_move( monster &mon, map &here, const bool can_seek_idle,
                                   bool &moved_below )
{
    moved_below = false;
    std::optional<tripoint_abs_ms> &shelter = weather_dormancy_access::weather_shelter( mon );
    if( mon.friendly != 0 || !can_seek_idle || !wants_weather_shelter( mon ) ) {
        shelter.reset();
        return false;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, mon.pos_bub( here ) ) ) {
        const tripoint_bub_ms below = mon.pos_bub( here ) + tripoint::below;
        if( here.inbounds( below ) &&
            ccb::domains::maps::valid_move( here, mon.pos_bub( here ), below, false, true ) &&
            mon.move_to( below ) ) {
            moved_below = true;
            return true;
        }
    }
    if( is_weather_shelter( mon, mon.pos_bub( here ) ) ) {
        return false;
    }
    const time_point now = calendar::now( mon.world() );
    time_point &last_search = weather_dormancy_access::last_shelter_search( mon );
    if( shelter && ( !here.inbounds( here.get_bub( *shelter ) ) ||
                     !mon.can_move_to( here.get_bub( *shelter ) ) ||
                     now - last_search >= 10_minutes ) ) {
        shelter.reset();
    }
    if( !shelter && ( last_search == calendar::before_time_starts ||
                      now - last_search >= 10_minutes ) ) {
        last_search = now;
        int distance = INT_MAX;
        for( const tripoint_bub_ms &p : here.points_in_radius( mon.pos_bub( here ), 12 ) ) {
            if( !here.inbounds( p ) ) {
                continue;
            }
            const int candidate_distance = rl_dist( mon.pos_bub( here ), p ) +
                                           ( here.is_outside( p ) ? 12 : 0 );
            if( candidate_distance < distance &&
                ( is_weather_shelter( mon, p ) || here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, p ) ) &&
                mon.can_move_to( p ) && here.clear_path( mon.pos_bub( here ), p, 12, 1, 100 ) ) {
                shelter = here.get_abs( p );
                distance = candidate_distance;
            }
        }
    }
    if( !shelter ) {
        return false;
    }
    mon.set_dest( *shelter );
    return true;
}

} // namespace ccb::domains::creatures
