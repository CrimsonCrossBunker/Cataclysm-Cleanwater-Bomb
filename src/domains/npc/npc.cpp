#include "domains/systems/cata_assert.h"
#include "domains/npc/npc_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

nc_color npc::basic_symbol_color() const
{
    if( attitude == NPCATT_KILL ) { // NOLINT(bugprone-branch-clone)
        return c_red;
    } else if( attitude == NPCATT_FLEE || attitude == NPCATT_FLEE_TEMP ) {
        return c_light_red;
    } else if( is_player_ally() ) {
        return c_green;
    } else if( is_walking_with() ) {
        return c_light_green;
    } else if( guaranteed_hostile() ) {
        return c_red;
    }
    return c_pink;
}

std::vector<std::string> npc::extended_description() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                 wr->primary_character() != nullptr );
    const map &here = wr->current_map();

    std::vector<std::string> tmp = Character::extended_description();

    tmp.emplace_back( "--" );

    Character &player_character = wr->player();
    Attitude att = attitude_to( player_character );
    const std::pair<translation, nc_color> res = Creature::get_attitude_ui_data( att );
    tmp.emplace_back( string_format( "%s; %s", colorize( res.first, res.second ),
                                     colorize( npc_attitude_name( get_attitude() ), symbol_color() ) ) );

    tmp.emplace_back( sees( here, player_character ) ? colorize( _( "Aware of your presence" ),
                      c_yellow ) :
                      colorize( _( "Unaware of you" ), c_green ) );

    if( is_player_ally() && !autonomy.reason.empty() ) {
        tmp.emplace_back( string_format( _( "Current plan: %s" ), autonomy.reason ) );
    }

    if( hit_by_player ) {
        tmp.emplace_back( "--" );
        tmp.emplace_back( _( "Is still innocent and killing them will be considered murder." ) );
        // TODO: "But you don't care because you're an edgy psycho"
    }

    std::vector<std::string> ret;
    ret.reserve( tmp.size() );
    for( const std::string &s : tmp ) {
        ret.emplace_back( replace_colors( s ) );
    }

    return ret;
}

std::string npc::get_epilogue() const
{
    return SNIPPET.random_from_category(
               get_gender() ? "epilogue_npc_male" : "epilogue_npc_female"
               , world() ).value_or( translation() ).translated();
}

std::pair<std::string, nc_color> npc::hp_description() const
{
    int cur_hp = hp_percentage();
    std::string damage_info;
    std::string pronoun;
    if( get_gender() ) {
        pronoun = _( "He " );
    } else {
        pronoun = _( "She " );
    }
    nc_color col;
    if( cur_hp == 100 ) {
        damage_info = pronoun + _( "is uninjured." );
        col = c_green;
    } else if( cur_hp >= 80 ) {
        damage_info = pronoun + _( "is lightly injured." );
        col = c_light_green;
    } else if( cur_hp >= 60 ) {
        damage_info = pronoun + _( "is moderately injured." );
        col = c_yellow;
    } else if( cur_hp >= 30 ) {
        damage_info = pronoun + _( "is heavily injured." );
        col = c_yellow;
    } else if( cur_hp >= 10 ) {
        damage_info = pronoun + _( "is severely injured." );
        col = c_light_red;
    } else {
        damage_info = pronoun + _( "is nearly dead!" );
        col = c_red;
    }
    return std::make_pair( damage_info, col );
}

std::string npc::describe_mission() const
{
    switch( mission ) {
        case NPC_MISSION_SHELTER:
            return string_format( _( "I'm holing up here for safety.  Long term, %s" ),
                                  myclass.obj().get_job_description() );
        case NPC_MISSION_SHOPKEEP:
            return _( "I run the shop here." );
        case NPC_MISSION_GUARD:
        case NPC_MISSION_GUARD_ALLY:
        case NPC_MISSION_GUARD_PATROL:
            return string_format( _( "Currently, I'm guarding this location.  Overall, %s" ),
                                  myclass.obj().get_job_description() );
        case NPC_MISSION_ACTIVITY:
            return string_format( _( "Right now, I'm <current_activity>.  In general, %s" ),
                                  myclass.obj().get_job_description() );
        case NPC_MISSION_CAMP_RESIDENT:
            return string_format( _( "I'm working at the camp.  Overall, %s" ),
                                  myclass.obj().get_job_description() );
        case NPC_MISSION_TRAVELLING:
        case NPC_MISSION_NULL:
            return myclass.obj().get_job_description();
        default:
            debugmsg( "ERROR: Someone forgot to code an npc_mission text for mission: %d.",
                      static_cast<int>( mission ) );
            return "";
    } // switch (mission)
}

std::string npc::display_name( bool possessive, bool /*capitalize_first*/ ) const
{
    const std::string profession = ccb::domains::character::disp_profession( *this );
    if( profession.empty() ) {
        return possessive ? string_format( _( "%1$s's" ), get_name() ) : get_name();
    }
    return possessive ? string_format( _( "%1$s, %2$s's" ), get_name(),
                                       profession ) : string_format( _( "%1$s, %2$s" ), get_name(), profession );
}

std::string npc::name_and_activity() const
{
    if( current_activity_id ) {
        //~ %1$s - npc name, %2$s - npc current activity name.
        return string_format( _( "%1$s (%2$s)" ), disp_name(), get_current_activity() );
    } else {
        return disp_name();
    }
}

std::string npc::name_and_maybe_activity() const
{
    return name_and_activity();
}

std::string npc::get_current_activity() const
{
    if( current_activity_id ) {
        return current_activity_id.obj().verb().translated();
    } else {
        return _( "nothing" );
    }
}

std::string npc::get_current_status() const
{
    if( current_target() != nullptr ) {
        return _( "In Combat!" );
    } else if( in_sleep_state() ) {
        return _( "Sleeping" );
    } else if( is_following() ) {
        return _( "Following" );
    } else if( is_leader() ) {
        return _( "Leading" );
    } else if( is_patrolling() ) {
        return _( "Patrolling" );
    } else if( mission == NPC_MISSION_CAMP_RESIDENT ) {
        return _( "At camp" );
    } else if( is_guarding() ) {
        return _( "Guarding" );
    } else {
        return get_current_activity();
    }
}

const dialogue_chatbin_snippets &npc::chat_snippets() const
{
    if( idz.is_null() ) {
        static const dialogue_chatbin_snippets dummy;
        return dummy;
    }
    return idz->snippets;
}

ccb::sim::ActorCapabilities npc::capabilities() const
{
    const bool remote_player = has_native_player_control() || is_mp_player_proxy();
    return remote_player ?
           ccb::sim::ActorCapabilities::for_remote_player() :
           ccb::sim::ActorCapabilities::for_autonomous_npc();
}

std::unique_ptr<talker> npc::make_talker()
{
    return std::make_unique<talker_npc>( this );
}

std::unique_ptr<const_talker> npc::make_const_talker() const
{
    return std::make_unique<talker_npc_const>( this );
}

std::unique_ptr<talker> talker::create( npc &guy )
{
    return std::make_unique<talker_npc>( &guy );
}
std::unique_ptr<talker> talker::create( npc *guy )
{
    return std::make_unique<talker_npc>( guy );
}

bool npc::is_alive_in_range() const
{
    return !is_dead();
}

int npc::attack_air_move_cost()
{
    // Simplified moves calculation from Character::melee_attack_abstract
    item_location cur_weapon = used_weapon();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();
    return attack_speed( cur_weap ) * ( 1 /
                                        ccb::domains::character::exertion_adjusted_move_multiplier( *this, EXPLOSIVE_EXERCISE ) );
}

bool npc::is_turret_hostile_target( const Character & ) const
{
    return get_attitude() == NPCATT_KILL;
}

void npc::on_missed_technique_attack( Character &attacker )
{
    on_attacked( attacker );
}

bool npc::has_autonomous_ai() const
{
    return !has_native_player_control() && !is_mp_player_proxy();
}

bool npc::yields_stairs_passage() const
{
    return !is_enemy() && has_autonomous_ai();
}

bool npc::simulates_stamina_and_cardio() const
{
    return !has_autonomous_ai();
}

bool npc::respects_npc_needs_option() const
{
    return has_autonomous_ai();
}

bool npc::tracks_activity_output_items() const
{
    return has_autonomous_ai();
}

bool npc::uses_zone_npc_rules() const
{
    return has_autonomous_ai();
}

bool npc::rejects_marloss_food() const
{
    return has_autonomous_ai();
}

bool npc::allows_ai_molotov_fire_source() const
{
    return has_autonomous_ai();
}

void npc::finalize_random_npc_setup()
{
    randomize_personality();
    generate_personality_traits();
    initialize();
    catchup_skills();
}

bool npc::counts_as_npc_for_missions() const
{
    return has_autonomous_ai();
}

bool npc::uses_npc_activity_catchup() const
{
    return has_autonomous_ai();
}

bool npc::allows_unwitnessed_vehicle_theft() const
{
    return has_autonomous_ai();
}

bool npc::triggers_grab_theft_prompt() const
{
    return has_autonomous_ai();
}

bool npc::allows_local_disassembly_prep() const
{
    return has_autonomous_ai();
}

void npc::complain_if_autonomous( const std::string &issue, const time_duration &dur,
                                  const std::string &snippet, const bool force )
{
    complain_about( issue, dur, snippet, force );
}

void npc::mark_hit_by_player_if_not_hostile()
{
    if( !guaranteed_hostile() ) {
        hit_by_player = true;
    }
}

void npc::on_camp_mutiny()
{
    mutiny();
}

void npc::say_line( const std::string &line ) const
{
    say( line );
}

void npc::clear_npc_activity_id()
{
    current_activity_id = activity_id::NULL_ID();
}

std::string npc::display_name_and_activity() const
{
    return name_and_activity();
}

bool npc::is_player_ally_character() const
{
    return is_player_ally();
}

const faction_price_rule *npc::find_trade_price_rules( const item &it,
        const Character *const customer ) const
{
    return get_price_rules( it, customer );
}

bool npc::is_npc_dead_state() const
{
    return is_dead();
}

std::string npc::get_zeus_faction_id() const
{
    return get_faction_id().str();
}

void npc::suppress_corpse_and_death_message()
{
    identity().death_drops = false;
    quiet_death = true;
}

uint64_t npc::platform_identity_gen() const
{
    return platform_identity_generation();
}

bool npc::is_in_safe_space() const
{
    return is_safe();
}

bool npc::is_mp_player_proxy() const
{
    if( world() != nullptr && world()->mp_hooks() != nullptr ) {
        return world()->mp_hooks()->is_player_proxy( *this );
    }
    const auto *tag = maybe_get_value( "mp_proxy" );
    return tag && tag->is_str() && tag->str() == "1";
}

bool npc::is_harvest_self_care_goal() const
{
    const std::string &goal = get_committed_goal();
    return goal == "eat_food" || goal == "drink_water";
}

void npc::configure_script_death_flags( const std::optional<bool> remove_corpse,
                                        const std::optional<bool> suppress_msg )
{
    if( remove_corpse ) {
        spawn_corpse = !*remove_corpse;
    }
    if( suppress_msg ) {
        quiet_death = *suppress_msg;
    }
}
