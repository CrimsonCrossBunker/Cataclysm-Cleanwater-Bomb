#include "character.h"

#include "addiction.h"
#include "json.h"
#include "morale.h"

// Read-only state projection and replica restoration. These do not ingest food,
// digest it, replay morale/effect callbacks, or consume gameplay randomness.
void Character::store_needs_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "stomach", metabolism_.stomach );
    out.member( "guts", metabolism_.guts );
    out.member( "history", metabolism_.consumption_history );
    out.member( "vitamins", metabolism_.vitamin_levels );
    out.member( "daily_vitamins", metabolism_.daily_vitamins );
    out.member( "addictions", metabolism_.addictions );
    out.member( "hunger", metabolism_.hunger );
    out.member( "thirst", metabolism_.thirst );
    out.member( "calories", metabolism_.stored_calories );
    out.member( "sleepiness", metabolism_.sleepiness );
    out.member( "sleep_deprivation", metabolism_.sleep_deprivation );
    out.member( "lifestyle", metabolism_.lifestyle );
    out.member( "daily_health", metabolism_.daily_health );
    out.member( "health_tally", metabolism_.health_tally );
    out.member( "stim", metabolism_.stim );
    out.member( "pkill", metabolism_.pkill );
    out.member( "sensitive", metabolism_.sensitive );
    out.member( "sensitive_mod", metabolism_.sensitive_mod );
    mind_.morale->store( out );
    out.end_object();
}

void Character::load_needs_state( const JsonObject &data )
{
    data.read( "stomach", metabolism_.stomach, true );
    data.read( "guts", metabolism_.guts, true );
    data.read( "history", metabolism_.consumption_history, true );
    data.read( "vitamins", metabolism_.vitamin_levels, true );
    data.read( "daily_vitamins", metabolism_.daily_vitamins, true );
    data.read( "addictions", metabolism_.addictions, true );
    data.read( "hunger", metabolism_.hunger, true );
    data.read( "thirst", metabolism_.thirst, true );
    data.read( "calories", metabolism_.stored_calories, true );
    data.read( "sleepiness", metabolism_.sleepiness, true );
    data.read( "sleep_deprivation", metabolism_.sleep_deprivation, true );
    data.read( "lifestyle", metabolism_.lifestyle, true );
    data.read( "daily_health", metabolism_.daily_health, true );
    data.read( "health_tally", metabolism_.health_tally, true );
    data.read( "stim", metabolism_.stim, true );
    data.read( "pkill", metabolism_.pkill, true );
    data.read( "sensitive", metabolism_.sensitive, true );
    data.read( "sensitive_mod", metabolism_.sensitive_mod, true );
    mind_.morale->load( data );
}
