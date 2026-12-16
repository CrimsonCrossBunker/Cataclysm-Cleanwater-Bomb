#include "domains/character/bodypart.h"

#include <algorithm>
#include <limits>
#include <random>
#include <utility>

#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/character/wound.h"

static const wound_type_id wound_thermal_blister( "thermal_blister" );
static const wound_type_id wound_thermal_burn( "thermal_burn" );

namespace
{
constexpr time_duration blister_exposure = 30_seconds;
constexpr time_duration severe_burn_exposure = 2_minutes;
} // namespace

bool bodypart::is_thermal_wound( const wound_type_id &type )
{
    return type == wound_thermal_blister || type == wound_thermal_burn;
}

bool bodypart::has_thermal_wound() const
{
    return std::any_of( wounds.begin(), wounds.end(), []( const wound & wd ) {
        return is_thermal_wound( wd.type );
    } );
}

void bodypart::on_wound_removed( bool thermal )
{
    if( thermal && !has_thermal_wound() ) {
        reset_heat_exposure();
        thermal_wound_cleared = true;
    }
}

bool bodypart::erase_wound( const wound_type_id &type )
{
    const auto it = std::find_if( wounds.begin(), wounds.end(), [&type]( const wound & existing ) {
        return existing.type == type;
    } );
    if( it == wounds.end() ) {
        return false;
    }
    wounds.erase( it );
    return true;
}

void bodypart::add_or_worsen_wound( Character &who, const wound_type_id type, bool allow_thermal )
{
    if( is_thermal_wound( type ) ) {
        if( allow_thermal ) {
            ccb::domains::character::apply_thermal_burn( who, get_id(), type == wound_thermal_burn );
        }
        return;
    }
    const ccb::sim::WorldRuntime *const world = who.world();
    wound wd( type, world );
    const std::vector<wound_progress> &wound_progression = wd.type->wound_progression;

    // todo: move one_in( 2 ) to something more reasonable
    // maybe checking hit_size of a limb against some new wound size property?
    if( has_wound( wd.type ) && !wound_progression.empty() && ccb::sim::random::chance( world, 2 ) ) {
        for( const wound_progress &wdp : wound_progression ) {
            const bool thermal = is_thermal_wound( wdp.id );
            if( thermal && !allow_thermal ) {
                continue;
            }
            if( !ccb::sim::random::ratio( world, wdp.chance, 100 ) ) {
                continue;
            }
            if( thermal ) {
                if( !ccb::domains::character::apply_thermal_burn( who, get_id(),
                        wdp.id == wound_thermal_burn ) ) {
                    continue;
                }
                // A blocked or redundant burn is not a successful progression.
                remove_wound( type );
                who.on_stat_change( "perceived_pain", who.get_perceived_pain() );
                return;
            }

            const wound *old_wound = get_wound( wd.type );
            wound new_wound( wdp.id, world );
            new_wound += *old_wound;
            add_msg_debug( debugmode::DF_WOUNDS,
                           "at bodypart %s, wound %s (pain %d, duration %s) progresses to wound %s (pain %d, duration %s).",
                           id.str(), wd.type.str(), wd.get_pain(), to_string_writable( wd.get_healing_time() ),
                           new_wound.type.str(), new_wound.get_pain(),
                           to_string_writable( new_wound.get_healing_time() ) );
            remove_wound( *old_wound );
            wounds.emplace_back( std::move( new_wound ) );
            return;
        }
    } else {
        add_msg_debug( debugmode::DF_WOUNDS,
                       "at bodypart %s, adding wound %s (pain %d, duration %s).",
                       id.str(), wd.type.str(), wd.get_pain(),
                       to_string_writable( wd.get_healing_time() ) );
        wounds.emplace_back( std::move( wd ) );
    }
}

bool bodypart::try_sample_heat_exposure( time_point now )
{
    if( now == last_heat_exposure_update ) {
        return false;
    }
    last_heat_exposure_update = now;
    return true;
}

void bodypart::reset_heat_exposure()
{
    heat_exposure = 0_turns;
}

bool bodypart::needs_heat_exposure_reset() const
{
    return thermal_wound_cleared;
}

void bodypart::acknowledge_heat_exposure_reset()
{
    thermal_wound_cleared = false;
}

bodypart::thermal_burn_tier bodypart::update_heat_exposure( int rate )
{
    if( rate < 0 ) {
        if( heat_exposure > 0_turns ) {
            heat_exposure -= 1_turns;
        }
        return thermal_burn_tier::none;
    }

    const time_duration previous = heat_exposure;
    heat_exposure = std::min( previous + 1_turns * rate, severe_burn_exposure );
    if( previous < severe_burn_exposure && heat_exposure >= severe_burn_exposure ) {
        return thermal_burn_tier::severe;
    }
    if( previous < blister_exposure && heat_exposure >= blister_exposure ) {
        return thermal_burn_tier::blister;
    }
    return thermal_burn_tier::none;
}

void bodypart::write_thermal_state( JsonOut &out, const bodypart_str_id &exposure_target ) const
{
    if( !has_thermal_wound() && !has_heat_exposure() && !thermal_wound_cleared ) {
        return;
    }
    out.member( id.str() );
    out.start_object();
    if( has_heat_exposure() ) {
        out.member( "exposure", heat_exposure );
        out.member( "exposure_target", exposure_target );
    }
    out.member( "wound_cleared", thermal_wound_cleared );
    out.member( "wounds" );
    out.start_array();
    for( const wound &wd : wounds ) {
        if( is_thermal_wound( wd.type ) ) {
            out.write( wd );
        }
    }
    out.end_array();
    out.end_object();
}

void bodypart::thermal_state::deserialize( const JsonObject &jo )
{
    jo.read( "exposure", exposure, true );
    jo.read( "exposure_target", exposure_target );
    wound_cleared = jo.get_bool( "wound_cleared" );
    jo.read( "wounds", wounds, true );
    if( std::any_of( wounds.begin(), wounds.end(), []( const wound & wd ) {
    return !is_thermal_wound( wd.type );
    } ) ) {
        jo.throw_error_at( "wounds", "Non-thermal wound in a thermal snapshot" );
    }
}

void bodypart::restore_thermal_state( thermal_state &&state )
{
    wounds.erase( std::remove_if( wounds.begin(), wounds.end(), []( const wound & wd ) {
        return is_thermal_wound( wd.type );
    } ), wounds.end() );
    for( wound &wd : state.wounds ) {
        wounds.push_back( std::move( wd ) );
    }
    // Do not rewind the last sample timestamp: the current turn must not count twice.
    heat_exposure = std::clamp( state.exposure, 0_turns, severe_burn_exposure );
    thermal_wound_cleared = state.wound_cleared;
}

std::uint64_t bodypart::ensure_rewind_identity()
{
    if( rewind_identity == 0 ) {
        // Save JSON reads only signed 64-bit integers. Do not consume gameplay RNG.
        std::random_device entropy;
        rewind_identity = std::uniform_int_distribution<std::uint64_t>(
                              1, std::numeric_limits<std::int64_t>::max() )( entropy );
    }
    return rewind_identity;
}

bool bodypart::matches_rewind_identity( const JsonObject &identities ) const
{
    std::uint64_t captured = 0;
    return rewind_identity != 0 && identities.read( id.str(), captured ) &&
           captured == rewind_identity;
}
