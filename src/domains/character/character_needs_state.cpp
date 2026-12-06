#include "domains/character/character.h"

#include "domains/character/addiction.h"
#include "domains/systems/json.h"
#include "domains/character/morale.h"
#include "domains/character/char_progression_social_ops.h"

// Read-only state projection and replica restoration. These do not ingest food,
// digest it, replay morale/effect callbacks, or consume gameplay randomness.
void ccb::domains::character::store_needs_state( const Character &char_self,  JsonOut &out )
{
    out.start_object();
    out.member( "stomach", char_self.metabolism().stomach );
    out.member( "guts", char_self.metabolism().guts );
    out.member( "history", char_self.metabolism().consumption_history );
    out.member( "vitamins", char_self.metabolism().vitamin_levels );
    out.member( "daily_vitamins", char_self.metabolism().daily_vitamins );
    out.member( "addictions", char_self.metabolism().addictions );
    out.member( "hunger", char_self.metabolism().hunger );
    out.member( "thirst", char_self.metabolism().thirst );
    out.member( "calories", char_self.metabolism().stored_calories );
    out.member( "sleepiness", char_self.metabolism().sleepiness );
    out.member( "sleep_deprivation", char_self.metabolism().sleep_deprivation );
    out.member( "lifestyle", char_self.metabolism().lifestyle );
    out.member( "daily_health", char_self.metabolism().daily_health );
    out.member( "health_tally", char_self.metabolism().health_tally );
    out.member( "stim", char_self.metabolism().stim );
    out.member( "pkill", char_self.metabolism().pkill );
    out.member( "sensitive", char_self.metabolism().sensitive );
    out.member( "sensitive_mod", char_self.metabolism().sensitive_mod );
    char_self.mind().morale->store( out );
    out.end_object();
}

void ccb::domains::character::load_needs_state( Character &char_self,  const JsonObject &data )
{
    data.read( "stomach", char_self.metabolism().stomach, true );
    data.read( "guts", char_self.metabolism().guts, true );
    data.read( "history", char_self.metabolism().consumption_history, true );
    data.read( "vitamins", char_self.metabolism().vitamin_levels, true );
    data.read( "daily_vitamins", char_self.metabolism().daily_vitamins, true );
    data.read( "addictions", char_self.metabolism().addictions, true );
    data.read( "hunger", char_self.metabolism().hunger, true );
    data.read( "thirst", char_self.metabolism().thirst, true );
    data.read( "calories", char_self.metabolism().stored_calories, true );
    data.read( "sleepiness", char_self.metabolism().sleepiness, true );
    data.read( "sleep_deprivation", char_self.metabolism().sleep_deprivation, true );
    data.read( "lifestyle", char_self.metabolism().lifestyle, true );
    data.read( "daily_health", char_self.metabolism().daily_health, true );
    data.read( "health_tally", char_self.metabolism().health_tally, true );
    data.read( "stim", char_self.metabolism().stim, true );
    data.read( "pkill", char_self.metabolism().pkill, true );
    data.read( "sensitive", char_self.metabolism().sensitive, true );
    data.read( "sensitive_mod", char_self.metabolism().sensitive_mod, true );
    char_self.mind().morale->load( data );
}
