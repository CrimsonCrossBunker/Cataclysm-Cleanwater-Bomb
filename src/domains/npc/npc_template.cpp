#include "npc_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/missions/mission.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/npc/npc.h"
#include "domains/game/world_ops.h"

namespace
{
std::map<string_id<npc_template>, npc_template> npc_templates;
} // namespace

std::map<npc_template_id, npc_template> &npc_template::get_npc_templates()
{
    return npc_templates;
}

static void load_npc_template_chatbin( const JsonObject &jsobj, dialogue_chatbin &chatbin )
{
    chatbin.first_topic = jsobj.get_string( "chat" );
    const auto read_topic = [&]( const char *key, std::string & dst ) {
        if( jsobj.has_string( key ) ) {
            dst = jsobj.get_string( key );
        }
    };
    read_topic( "talk_radio", chatbin.talk_radio );
    read_topic( "talk_leader", chatbin.talk_leader );
    read_topic( "talk_friend", chatbin.talk_friend );
    read_topic( "talk_stole_item", chatbin.talk_stole_item );
    read_topic( "talk_wake_up", chatbin.talk_wake_up );
    read_topic( "talk_mug", chatbin.talk_mug );
    read_topic( "talk_stranger_aggressive", chatbin.talk_stranger_aggressive );
    read_topic( "talk_stranger_scared", chatbin.talk_stranger_scared );
    read_topic( "talk_stranger_wary", chatbin.talk_stranger_wary );
    read_topic( "talk_stranger_friendly", chatbin.talk_stranger_friendly );
    read_topic( "talk_stranger_neutral", chatbin.talk_stranger_neutral );
    read_topic( "talk_friend_guard", chatbin.talk_friend_guard );
    read_topic( "talk_mission_inquire", chatbin.talk_mission_inquire );
    read_topic( "talk_mission_describe_urgent", chatbin.talk_mission_describe_urgent );
}

static void load_npc_template_snippets( const JsonObject &jsobj,
                                        dialogue_chatbin_snippets &snippets )
{
    jsobj.read( "<acknowledged>", snippets.snip_acknowledged );
    jsobj.read( "<camp_food_thanks>", snippets.snip_camp_food_thanks );
    jsobj.read( "<camp_larder_empty>", snippets.snip_camp_larder_empty );
    jsobj.read( "<camp_water_thanks>", snippets.snip_camp_water_thanks );
    jsobj.read( "<cant_flee>", snippets.snip_cant_flee );
    jsobj.read( "<close_distance>", snippets.snip_close_distance );
    jsobj.read( "<combat_noise_warning>", snippets.snip_combat_noise_warning );
    jsobj.read( "<danger_close_distance>", snippets.snip_danger_close_distance );
    jsobj.read( "<done_mugging>", snippets.snip_done_mugging );
    jsobj.read( "<far_distance>", snippets.snip_far_distance );
    jsobj.read( "<fire_bad>", snippets.snip_fire_bad );
    jsobj.read( "<fire_in_the_hole_h>", snippets.snip_fire_in_the_hole_h );
    jsobj.read( "<fire_in_the_hole>", snippets.snip_fire_in_the_hole );
    jsobj.read( "<general_danger_h>", snippets.snip_general_danger_h );
    jsobj.read( "<general_danger>", snippets.snip_general_danger );
    jsobj.read( "<heal_self>", snippets.snip_heal_self );
    jsobj.read( "<hungry>", snippets.snip_hungry );
    jsobj.read( "<im_leaving_you>", snippets.snip_im_leaving_you );
    jsobj.read( "<its_safe_h>", snippets.snip_its_safe_h );
    jsobj.read( "<its_safe>", snippets.snip_its_safe );
    jsobj.read( "<keep_up>", snippets.snip_keep_up );
    jsobj.read( "<kill_npc_h>", snippets.snip_kill_npc_h );
    jsobj.read( "<kill_npc>", snippets.snip_kill_npc );
    jsobj.read( "<kill_player_h>", snippets.snip_kill_player_h );
    jsobj.read( "<let_me_pass>", snippets.snip_let_me_pass );
    jsobj.read( "<lets_talk>", snippets.snip_lets_talk );
    jsobj.read( "<medium_distance>", snippets.snip_medium_distance );
    jsobj.read( "<monster_warning_h>", snippets.snip_monster_warning_h );
    jsobj.read( "<monster_warning>", snippets.snip_monster_warning );
    jsobj.read( "<movement_noise_warning>", snippets.snip_movement_noise_warning );
    jsobj.read( "<need_batteries>", snippets.snip_need_batteries );
    jsobj.read( "<need_booze>", snippets.snip_need_booze );
    jsobj.read( "<need_fuel>", snippets.snip_need_fuel );
    jsobj.read( "<no_to_thorazine>", snippets.snip_no_to_thorazine );
    jsobj.read( "<run_away>", snippets.snip_run_away );
    jsobj.read( "<speech_warning>", snippets.snip_speech_warning );
    jsobj.read( "<thirsty>", snippets.snip_thirsty );
    jsobj.read( "<wait>", snippets.snip_wait );
    jsobj.read( "<warn_sleep>", snippets.snip_warn_sleep );
    jsobj.read( "<yawn>", snippets.snip_yawn );
    jsobj.read( "<yes_to_lsd>", snippets.snip_yes_to_lsd );
    jsobj.read( "snip_pulp_zombie", snippets.snip_pulp_zombie );
    jsobj.read( "snip_heal_player", snippets.snip_heal_player );
    jsobj.read( "snip_mug_dontmove", snippets.snip_mug_dontmove );
    jsobj.read( "snip_wound_infected", snippets.snip_wound_infected );
    jsobj.read( "snip_wound_bite", snippets.snip_wound_bite );
    jsobj.read( "snip_radiation_sickness", snippets.snip_radiation_sickness );
    jsobj.read( "snip_bleeding", snippets.snip_bleeding );
    jsobj.read( "snip_bleeding_badly", snippets.snip_bleeding_badly );
    jsobj.read( "snip_lost_blood", snippets.snip_lost_blood );
    jsobj.read( "snip_bye", snippets.snip_bye );
    jsobj.read( "snip_consume_cant_accept", snippets.snip_consume_cant_accept );
    jsobj.read( "snip_consume_cant_consume", snippets.snip_consume_cant_consume );
    jsobj.read( "snip_consume_rotten", snippets.snip_consume_rotten );
    jsobj.read( "snip_consume_eat", snippets.snip_consume_eat );
    jsobj.read( "snip_consume_need_item", snippets.snip_consume_need_item );
    jsobj.read( "snip_consume_med", snippets.snip_consume_med );
    jsobj.read( "snip_consume_nocharge", snippets.snip_consume_nocharge );
    jsobj.read( "snip_consume_use_med", snippets.snip_consume_use_med );
    jsobj.read( "snip_give_nope", snippets.snip_give_nope );
    jsobj.read( "snip_give_to_hallucination", snippets.snip_give_to_hallucination );
    jsobj.read( "snip_give_cancel", snippets.snip_give_cancel );
    jsobj.read( "snip_give_dangerous", snippets.snip_give_dangerous );
    jsobj.read( "snip_give_wield", snippets.snip_give_wield );
    jsobj.read( "snip_give_weapon_weak", snippets.snip_give_weapon_weak );
    jsobj.read( "snip_give_carry", snippets.snip_give_carry );
    jsobj.read( "snip_give_carry_cant", snippets.snip_give_carry_cant );
    jsobj.read( "snip_give_carry_cant_few_space", snippets.snip_give_carry_cant_few_space );
    jsobj.read( "snip_give_carry_cant_no_space", snippets.snip_give_carry_cant_no_space );
    jsobj.read( "snip_give_carry_too_heavy", snippets.snip_give_carry_too_heavy );
    jsobj.read( "snip_wear", snippets.snip_wear );
}

void npc_template::load( const JsonObject &jsobj, std::string_view src )
{
    npc_template tem;
    npc &guy = tem.guy;
    jsobj.get_member( "id" ).read( guy.idz );
    guy.identity().name.clear();
    jsobj.read( "name_unique", tem.name_unique );
    jsobj.read( "name_suffix", tem.name_suffix );
    if( jsobj.has_string( "gender" ) ) {
        tem.gender_override = jsobj.get_string( "gender" ) == "male" ? gender::male : gender::female;
    }
    if( jsobj.has_string( "faction" ) ) {
        ccb::domains::character::set_fac_id( guy,  jsobj.get_string( "faction" ) );
    }
    if( jsobj.has_string( "class" ) ) {
        guy.myclass = npc_class_id( jsobj.get_string( "class" ) );
    }
    if( jsobj.has_string( "temp_suffix" ) ) {
        jsobj.read( "temp_suffix", tem.temp_suffix );
    }
    static const std::set<npc_attitude> allowed_attitudes = {
        NPCATT_NULL, NPCATT_TALK, NPCATT_FOLLOW, NPCATT_LEAD, NPCATT_WAIT,
        NPCATT_MUG, NPCATT_WAIT_FOR_LEAVE, NPCATT_KILL, NPCATT_FLEE, NPCATT_HEAL
    };
    const npc_attitude to_set = static_cast<npc_attitude>( jsobj.get_int( "attitude" ) );
    if( allowed_attitudes.count( to_set ) > 0 ) {
        guy.set_attitude( to_set );
    } else {
        debugmsg( "NPC class %s has invalid attitude enum %d", guy.idz.c_str(),
                  static_cast<int>( to_set ) );
        guy.set_attitude( NPCATT_NULL );
    }
    guy.set_attitude( static_cast<npc_attitude>( jsobj.get_int( "attitude" ) ) );
    if( jsobj.has_string( "mission" ) ) {
        guy.mission = io::string_to_enum<npc_mission>( jsobj.get_string( "mission" ) );
    }
    if( jsobj.has_string( "mission_offered" ) ) {
        guy.miss_ids.emplace_back( jsobj.get_string( "mission_offered" ) );
    } else if( jsobj.has_array( "mission_offered" ) ) {
        for( const std::string line : jsobj.get_array( "mission_offered" ) ) {
            guy.miss_ids.emplace_back( line );
        }
    }
    load_npc_template_chatbin( jsobj, guy.chatbin );
    load_npc_template_snippets( jsobj, tem.snippets );
    jsobj.read( "age", tem.age );
    jsobj.read( "height", tem.height );
    jsobj.read( "str", tem.str );
    jsobj.read( "dex", tem.dex );
    jsobj.read( "int", tem.intl );
    jsobj.read( "per", tem.per );
    if( jsobj.has_object( "personality" ) ) {
        const JsonObject personality = jsobj.get_object( "personality" );
        tem.personality = npc_personality();
        tem.personality->aggression = personality.get_int( "aggression" );
        tem.personality->bravery = personality.get_int( "bravery" );
        tem.personality->collector = personality.get_int( "collector" );
        tem.personality->altruism = personality.get_int( "altruism" );
    }
    if( jsobj.has_member( "death_eocs" ) ) {
        static_cast<void>( jsobj.get_member( "death_eocs" ) );
    }
    if( const auto handler = jsobj.get_member_opt( "//ccb_lua_npc_death_handler" ) ) {
        if( handler->has_source_file() ) {
            handler->throw_error( "NPC death handler metadata is reserved for ordered Lua definitions" );
        }
        guy.identity().lua_platform_death_mod = std::string( src );
        guy.identity().lua_platform_death_handler = handler->get_string();
    }

    npc_templates.emplace( guy.idz, std::move( tem ) );
}

void npc::migrate_death_effects()
{
    if( identity_.death_eocs.empty() || !identity_.lua_platform_death_handler.empty() ) {
        return;
    }
    const auto definition = npc_templates.find( idz );
    if( definition == npc_templates.end() ||
        definition->second.guy.identity().lua_platform_death_handler.empty() ) {
        return;
    }
    const npc &current = definition->second.guy;
    // Only translate IDs retired by the current template. A Mod that still
    // defines an old effect retains that effect on its saved NPCs.
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 3> migrated = {{
            { "ROBOFAC_PAT_DEATH", "record_hub_pat_death" },
            { "EOC_event_NPC_DEATH_test", "prevent_debug_npc_death" },
            { "EOC_DEATH_FORGE_LORD", "trigger_forge_lockdown_on_death" },
        }
    };
    for( const auto &entry : migrated ) {
        if( current.identity().lua_platform_death_handler != entry.second ) {
            continue;
        }
        const auto obsolete = std::remove_if( identity_.death_eocs.begin(), identity_.death_eocs.end(),
        [legacy_id = entry.first]( const std::string & effect ) {
            return effect == legacy_id;
        } );
        if( obsolete != identity_.death_eocs.end() ) {
            identity_.death_eocs.erase( obsolete, identity_.death_eocs.end() );
            identity_.lua_platform_death_mod = current.identity().lua_platform_death_mod;
            identity_.lua_platform_death_handler = current.identity().lua_platform_death_handler;
        }
        return;
    }
}

void npc_template::reset()
{
    npc_templates.clear();
}

void npc_template::check_consistency()
{
    for( const auto &e : npc_templates ) {
        const npc &guy = e.second.guy;
        if( !guy.myclass.is_valid() ) {
            debugmsg( "Invalid NPC class %s", guy.myclass.c_str() );
        }
        std::string first_topic = guy.chatbin.first_topic;
        if( const json_talk_topic *topic = get_talk_topic( first_topic ) ) {
            cata::flat_set<std::string> reachable_topics =
                topic->get_directly_reachable_topics( true );
            if( reachable_topics.count( "TALK_MISSION_OFFER" ) ) {
                debugmsg(
                    "NPC template \"%s\" has dialogue \"%s\" which leads unconditionally to "
                    "\"TALK_MISSION_OFFER\", which doesn't check for an available mission.  "
                    "You should probably prefer \"TALK_MISSION_LIST\"",
                    e.first.str(), first_topic );
            }
        }
    }
}

template<>
bool string_id<npc_template>::is_valid() const
{
    return npc_templates.count( *this ) > 0;
}

template<>
const npc_template &string_id<npc_template>::obj() const
{
    const auto found = npc_templates.find( *this );
    if( found == npc_templates.end() ) {
        debugmsg( "Tried to get invalid npc: %s", c_str() );
        static const npc_template dummy{};
        return dummy;
    }
    return found->second;
}

void npc::load_npc_template( const string_id<npc_template> &ident )
{
    auto found = npc_templates.find( ident );
    if( found == npc_templates.end() ) {
        debugmsg( "Tried to get invalid npc: %s", ident.c_str() );
        return;
    }
    const npc_template &tem = found->second;
    const npc &tguy = tem.guy;

    idz = ident;
    myclass = npc_class_id( tguy.myclass );
    if( !getID().is_valid() ) {
        if( ccb::sim::WorldRuntime *const rt = world() ) {
            ccb::domains::character::setID( *this, ccb::domains::game::assign_npc_id( *rt ) );
        }
    }
    const character_action_guard lifetime( *this );
    randomize( myclass, ident );
    if( !lifetime.get() ) {
        return;
    }
    if( tem.gender_override != npc_template::gender::random ) {
        set_gender( tem.gender_override == npc_template::gender::male );
        if( !lifetime.get() ) {
            return;
        }
    }
    identity_.name = SNIPPET.expand( get_gender() ? "<male_full_name>" : "<female_full_name>",
                                     world() );
    if( !tem.name_unique.empty() ) {
        identity_.name = tem.name_unique.translated();
    }
    if( !tem.name_suffix.empty() ) {
        identity_.play_name_suffix = tem.name_suffix.translated();
    }
    if( !tem.temp_suffix.empty() ) {
        identity_.custom_profession = tem.temp_suffix.translated();
    }
    identity_.fac_id = tguy.identity().fac_id;
    set_fac( identity_.fac_id );
    attitude = tguy.attitude;
    mission = tguy.mission;
    chatbin.first_topic = tguy.chatbin.first_topic;
    chatbin.talk_radio = tguy.chatbin.talk_radio;
    chatbin.talk_leader = tguy.chatbin.talk_leader;
    chatbin.talk_friend = tguy.chatbin.talk_friend;
    chatbin.talk_stole_item = tguy.chatbin.talk_stole_item;
    chatbin.talk_wake_up = tguy.chatbin.talk_wake_up;
    chatbin.talk_mug = tguy.chatbin.talk_mug;
    chatbin.talk_stranger_aggressive = tguy.chatbin.talk_stranger_aggressive;
    chatbin.talk_stranger_scared = tguy.chatbin.talk_stranger_scared;
    chatbin.talk_stranger_wary = tguy.chatbin.talk_stranger_wary;
    chatbin.talk_stranger_friendly = tguy.chatbin.talk_stranger_friendly;
    chatbin.talk_stranger_neutral = tguy.chatbin.talk_stranger_neutral;
    chatbin.talk_friend_guard = tguy.chatbin.talk_friend_guard;
    chatbin.talk_mission_inquire = tguy.chatbin.talk_mission_inquire;
    chatbin.talk_mission_describe_urgent = tguy.chatbin.talk_mission_describe_urgent;

    for( const mission_type_id &miss_id : tguy.miss_ids ) {
        if( const ccb::sim::WorldRuntime *const rt = world();
            rt != nullptr && rt->missions() != nullptr ) {
            add_new_mission( rt->missions()->reserve_new( miss_id, getID() ) );
        }
    }
    identity_.death_eocs = tguy.identity().death_eocs;
    identity_.lua_platform_death_mod = tguy.identity().lua_platform_death_mod;
    identity_.lua_platform_death_handler = tguy.identity().lua_platform_death_handler;
}
