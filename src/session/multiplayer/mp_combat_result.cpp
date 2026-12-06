#include "session/multiplayer/mp_combat_result.h"

#include <sstream>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/systems/json.h"
#include "session/multiplayer/mp_pickup.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/units.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata_mp
{
std::string make_combat_result( const Character &actor, pickup_host_state &state )
{
    const std::string inventory = make_inventory_update( actor, state );
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "combat_result" );
    out.member( "inventory" );
    *out.get_stream() << inventory;
    out.set_need_separator();
    out.member( "stamina", actor.get_stamina() );
    out.member( "focus", ccb::domains::character::get_focus_pool( actor ) );
    out.member( "recoil", actor.body_state().recoil );
    out.member( "pain", actor.get_pain() );
    out.member( "power_mj", units::to_millijoule( actor.get_power_level() ) );
    out.member( "skills" );
    out.start_object();
    for( const auto &entry : ccb::domains::character::get_all_skills( actor ) ) {
        out.member( entry.first.str(), entry.second );
    }
    out.end_object();
    out.member( "effects" );
    out.start_array();
    for( const effect &eff : actor.get_effects() ) {
        out.write( eff );
    }
    out.end_array();
    out.end_object();
    return text.str();
}

bool apply_combat_result( Character &actor, const JsonObject &message, pickup_client_state &state )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( actor.world() ) );
    const int stamina = message.get_int( "stamina" );
    const int focus = message.get_int( "focus" );
    const double recoil = message.get_float( "recoil" );
    const int pain = message.get_int( "pain" );
    const units::energy power = units::from_millijoule( message.get_int64( "power_mj" ) );
    SkillLevelMap skills;
    for( const JsonMember &entry : message.get_object( "skills" ) ) {
        const skill_id id( entry.name() );
        if( !id.is_valid() ) {
            message.throw_error_at( "skills", "Unknown skill in melee result" );
        }
        skills[id].deserialize( entry.get_object() );
    }
    std::vector<effect> effects;
    for( JsonObject entry : message.get_array( "effects" ) ) {
        effect eff;
        eff.deserialize( entry );
        effects.push_back( eff );
    }
    JsonObject inventory = message.get_object( "inventory" );
    inventory.allow_omitted_members();
    if( !apply_inventory_update( actor, inventory, state ) ) {
        return false;
    }
    actor.set_stamina( stamina );
    ccb::domains::character::set_focus_pool( actor,  focus );
    actor.body_state().recoil = recoil;
    // The authority already resolved pain reactions and activity interruptions.
    actor.Creature::set_pain( pain );
    actor.set_power_level( power );
    for( const auto &entry : skills ) {
        actor.get_skill_level_object( entry.first ) = entry.second;
    }
    actor.restore_effects_snapshot( effects );
    actor.on_stat_change( "perceived_pain", actor.get_perceived_pain() );
    return true;
}

std::string make_player_resume_result( const Character &actor, pickup_host_state &state )
{
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "player_resume" );
    out.member( "inventory_revision", ++state.revision );
    out.member( "player_state" );
    ccb::domains::character::store_player_state( actor,  out );
    out.end_object();
    return text.str();
}

bool apply_player_resume_result( Character &actor, const JsonObject &message,
                                 pickup_client_state &state )
{
    const int64_t revision = message.get_int64( "inventory_revision" );
    if( revision <= state.revision ) {
        return false;
    }
    actor.load_player_state( message.get_object( "player_state" ) );
    state.revision = revision;
    state.pending_request = 0;
    return true;
}
} // namespace cata_mp
