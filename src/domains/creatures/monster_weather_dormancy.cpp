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
} // namespace

bool monster::is_weather_frozen() const
{
    return get_effect_int( effect_weather_cold ) >= 2;
}

bool monster::is_deep_frozen() const
{
    return get_effect_int( effect_weather_cold ) >= 3;
}

bool monster::is_weather_dormant() const
{
    return has_effect( effect_hibernating ) || get_effect_int( effect_weather_torpor ) >= 2;
}

double monster::frozen_temperature_c() const
{
    return weather_body_temperature_c;
}

void monster::warm_frozen_body( const int adjusted_damage )
{
    weather_body_temperature_c = std::min( 20.0, weather_body_temperature_c + adjusted_damage * 0.15 );
}

void monster::init_frozen_temperature( const double celsius )
{
    weather_body_temperature_c = celsius;
    weather_exposure_initialized = true;
    last_weather_update = calendar::now( world() );
    const int stage = zombie_cold_stage( weather_body_temperature_c );
    if( stage > 0 ) {
        add_effect( effect_weather_cold, 1_turns, true, stage, true );
    }
}

void monster::refresh_weather_exposure_if_initialized()
{
    ccb::sim::WorldRuntime *const rt = world();
    if( weather_exposure_initialized && rt != nullptr && rt->active_map_context() != nullptr &&
        rt->current_map().inbounds( pos_bub( rt->current_map() ) ) ) {
        update_weather_exposure( true );
    }
}

void monster::inherit_weather_exposure( const monster &source )
{
    weather_body_temperature_c = source.weather_body_temperature_c;
    weather_exposure_initialized = source.weather_exposure_initialized;
    last_weather_update = source.last_weather_update;
    if( source.is_weather_frozen() ) {
        add_effect( effect_weather_cold, 1_turns, true,
                    source.get_effect_int( effect_weather_cold ), true );
    }
    initialize_weather_exposure();
}

bool monster::wants_winter_shelter() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->weather() == nullptr ) {
        return false;
    }
    const time_point now = calendar::now( rt );
    const season_type season = season_of_year( rt, now );
    const tripoint_abs_omt surface( project_to<coords::omt>( pos_abs() ).xy(), 0 );
    return has_flag( mon_flag_HIBERNATES.id() ) && is_warm() && !in_species( species_ZOMBIE ) &&
           ( season == AUTUMN || season == WINTER ) &&
           rt->weather()->get_area_temperature( surface ) <
           units::from_celsius( has_effect( effect_hibernating ) ? 10 : 5 );
}

bool monster::wants_weather_shelter() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->weather() == nullptr || rt->active_map_context() == nullptr ) {
        return false;
    }
    if( in_species( species_ZOMBIE ) || is_hallucination() ||
        is_likely_underwater( dormancy_target_map( *this ) ) ||
        has_flag( mon_flag_FIREY ) || has_flag( mon_flag_COLDPROOF.id() ) ) {
        return false;
    }
    const bool ectotherm = !is_warm() && ( has_flag( mon_flag_COLD_BLOODED.id() ) ||
                                           has_flag( mon_flag_ARTHROPOD_BLOOD ) );
    return wants_winter_shelter() ||
           ( ( has_flag( mon_flag_ANIMAL ) || ectotherm ) &&
             rt->weather()->get_area_temperature( project_to<coords::omt>( pos_abs() ) ) <
             units::from_celsius( ectotherm ? 10 : -20 ) );
}

bool monster::is_weather_shelter( const tripoint_bub_ms &p ) const
{
    map &here = dormancy_target_map( *this );
    if( !here.inbounds( p ) ) {
        return false;
    }
    if( !here.is_outside( p ) || here.has_flag( ter_furn_flag::TFLAG_HIDE_PLACE, p ) ||
        ( has_flag( mon_flag_SMALL_HIDER ) && here.has_flag( ter_furn_flag::TFLAG_SMALL_HIDE, p ) ) ) {
        return true;
    }
    if( has_flag( mon_flag_HIBERNATES.id() ) && get_size() >= creature_size::medium &&
        here.has_flag( ter_furn_flag::TFLAG_DIGGABLE, p ) ) {
        for( const tripoint_bub_ms &neighbor : here.points_in_radius( p, 1 ) ) {
            if( here.inbounds( neighbor ) && here.has_flag( ter_furn_flag::TFLAG_TREE, neighbor ) ) {
                return true;
            }
        }
    }
    return false;
}

void monster::disturb_hibernation()
{
    if( has_effect( effect_hibernating ) ) {
        remove_effect( effect_hibernating );
        add_effect( effect_hibernation_disturbed, 1_hours );
    }
}

void monster::initialize_weather_exposure()
{
    if( !weather_exposure_initialized ) {
        const ccb::sim::WorldRuntime *const rt = world();
        last_weather_update = std::min( calendar::start_of_cataclysm_for( rt ), calendar::now( rt ) );
        weather_exposure_initialized = true;
    }
    update_weather_exposure( true );
}

void monster::update_weather_exposure( const bool force )
{
    ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->weather() == nullptr || rt->active_map_context() == nullptr ) {
        return;
    }
    const time_point now = calendar::now( rt );
    if( !weather_exposure_initialized || last_weather_update == calendar::before_time_starts ) {
        last_weather_update = std::min( calendar::start_of_cataclysm_for( rt ), now );
        weather_exposure_initialized = true;
    } else if( last_weather_update > now ) {
        last_weather_update = now;
    }
    if( !force && now - last_weather_update < 1_minutes ) {
        return;
    }
    map &here = dormancy_target_map( *this );
    const bool exempt = is_hallucination() || has_flag( mon_flag_FIREY ) ||
                        has_flag( mon_flag_COLDPROOF.id() );
    const bool undead = !exempt && in_species( species_ZOMBIE );
    const bool ectotherm = !exempt && !in_species( species_ZOMBIE ) && !is_warm() &&
                           ( has_flag( mon_flag_COLD_BLOODED.id() ) || has_flag( mon_flag_ARTHROPOD_BLOOD ) );
    const bool sheltered = !here.is_outside( pos_bub( here ) );
    const bool submerged = is_likely_underwater( here );
    if( !exempt && wants_winter_shelter() && is_weather_shelter( pos_bub( here ) ) &&
        !has_effect( effect_hibernation_disturbed ) && !has_effect( effect_ridden ) &&
        !has_effect( effect_harnessed ) ) {
        if( !has_effect( effect_hibernating ) ) {
            add_effect( effect_hibernating, 1_turns, true );
        }
    } else {
        remove_effect( effect_hibernating );
    }
    if( !undead ) {
        remove_effect( effect_weather_cold );
    }
    if( !ectotherm ) {
        remove_effect( effect_weather_torpor );
    }
    if( !undead && !ectotherm ) {
        last_weather_update = now;
        return;
    }
    const double size_scale = 0.5 + static_cast<int>( get_size() ) * 0.25;
    const double time_constant = to_seconds<double>( undead ? 2_hours : 30_minutes ) *
                                 size_scale * ( sheltered ? 4.0 : 1.0 );
    if( now - last_weather_update >= 1_minutes ) {
        weather_manager &weather = *rt->weather();
        const units::temperature local_temperature = weather.get_temperature( pos_bub( here ) );
        const units::temperature_delta local_modifier = local_temperature -
                weather.get_area_temperature( project_to<coords::omt>( pos_abs() ) );
        // Bound catch-up work after long absences to at most 24 weather samples.
        time_point sample = std::max( last_weather_update, now - 48_hours );
        while( sample < now ) {
            const time_point end = std::min( sample + 2_hours, now );
            const units::temperature ambient = end == now || posz() < 0 ||
                                               weather.forced_temperature ? local_temperature :
                                               weather.get_historical_temperature( pos_abs(), sample ) + local_modifier;
            const double temperature = submerged ? std::max( 4.0f, units::to_celsius( ambient ) ) :
                                       units::to_celsius( ambient );
            const double retention = std::exp( -to_seconds<double>( end - sample ) / time_constant );
            weather_body_temperature_c = temperature +
                                         ( weather_body_temperature_c - temperature ) * retention;
            sample = end;
        }
        last_weather_update = now;
    }
    if( ectotherm ) {
        const bool torpid = get_effect_int( effect_weather_torpor ) >= 2;
        const int stage = weather_body_temperature_c < ( torpid ? 8.0 : 2.0 ) ? 2 :
                          weather_body_temperature_c < 15.0 ? 1 : 0;
        if( stage == 0 ) {
            remove_effect( effect_weather_torpor );
        } else if( get_effect_int( effect_weather_torpor ) != stage ) {
            add_effect( effect_weather_torpor, 1_turns, true, stage, true );
            get_effect( effect_weather_torpor ).set_intensity( stage );
        }
        return;
    }
    const int stage = zombie_cold_stage( weather_body_temperature_c );
    if( stage == 0 ) {
        remove_effect( effect_weather_cold );
    } else if( get_effect_int( effect_weather_cold ) != stage ) {
        add_effect( effect_weather_cold, 1_turns, true, stage, true );
        get_effect( effect_weather_cold ).set_intensity( stage );
        if( stage >= 2 ) {
            remove_effect( effect_bleed );
        }
    }
}

bool monster::seek_weather_shelter_in_move( map &here, const bool can_seek_idle, bool &moved_below )
{
    moved_below = false;
    if( friendly != 0 || !can_seek_idle || !wants_weather_shelter() ) {
        weather_shelter.reset();
        return false;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos_bub( here ) ) ) {
        const tripoint_bub_ms below = pos_bub( here ) + tripoint::below;
        if( here.inbounds( below ) &&
            ccb::domains::maps::valid_move( here, pos_bub( here ), below, false, true ) &&
            move_to( below ) ) {
            moved_below = true;
            return true;
        }
    }
    if( is_weather_shelter( pos_bub( here ) ) ) {
        return false;
    }
    const time_point now = calendar::now( world() );
    if( weather_shelter && ( !here.inbounds( here.get_bub( *weather_shelter ) ) ||
                             !can_move_to( here.get_bub( *weather_shelter ) ) ||
                             now - last_shelter_search >= 10_minutes ) ) {
        weather_shelter.reset();
    }
    if( !weather_shelter && ( last_shelter_search == calendar::before_time_starts ||
                              now - last_shelter_search >= 10_minutes ) ) {
        last_shelter_search = now;
        int distance = INT_MAX;
        for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub( here ), 12 ) ) {
            if( !here.inbounds( p ) ) {
                continue;
            }
            const int candidate_distance = rl_dist( pos_bub( here ), p ) + ( here.is_outside( p ) ? 12 : 0 );
            if( candidate_distance < distance &&
                ( is_weather_shelter( p ) || here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, p ) ) &&
                can_move_to( p ) && here.clear_path( pos_bub( here ), p, 12, 1, 100 ) ) {
                weather_shelter = here.get_abs( p );
                distance = candidate_distance;
            }
        }
    }
    if( !weather_shelter ) {
        return false;
    }
    set_dest( *weather_shelter );
    return true;
}
