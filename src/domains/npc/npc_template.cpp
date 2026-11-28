#include "npc_internal.h"

static std::map<string_id<npc_template>, npc_template> npc_templates;

std::map<npc_template_id, npc_template> &npc_template::get_npc_templates()
{
    return npc_templates;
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
        if( jsobj.get_string( "gender" ) == "male" ) {
            tem.gender_override = gender::male;
        } else {
            tem.gender_override = gender::female;
        }
    }
    if( jsobj.has_string( "faction" ) ) {
        guy.set_fac_id( jsobj.get_string( "faction" ) );
    }
    if( jsobj.has_string( "class" ) ) {
        guy.myclass = npc_class_id( jsobj.get_string( "class" ) );
    }
    if( jsobj.has_string( "temp_suffix" ) ) {
        jsobj.read( "temp_suffix", tem.temp_suffix );
    }
    std::set allowed_attitudes = {
        NPCATT_NULL,
        NPCATT_TALK,
        NPCATT_FOLLOW,
        NPCATT_LEAD,
        NPCATT_WAIT,
        NPCATT_MUG,
        NPCATT_WAIT_FOR_LEAVE,
        NPCATT_KILL,
        NPCATT_FLEE,
        NPCATT_HEAL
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
    guy.chatbin.first_topic = jsobj.get_string( "chat" );
    if( jsobj.has_string( "mission_offered" ) ) {
        guy.miss_ids.emplace_back( jsobj.get_string( "mission_offered" ) );
    } else if( jsobj.has_array( "mission_offered" ) ) {
        for( const std::string line : jsobj.get_array( "mission_offered" ) ) {
            guy.miss_ids.emplace_back( line );
        }
    }
    if( jsobj.has_string( "talk_radio" ) ) {
        guy.chatbin.talk_radio = jsobj.get_string( "talk_radio" );
    }
    if( jsobj.has_string( "talk_leader" ) ) {
        guy.chatbin.talk_leader = jsobj.get_string( "talk_leader" );
    }
    if( jsobj.has_string( "talk_friend" ) ) {
        guy.chatbin.talk_friend = jsobj.get_string( "talk_friend" );
    }
    if( jsobj.has_string( "talk_stole_item" ) ) {
        guy.chatbin.talk_stole_item = jsobj.get_string( "talk_stole_item" );
    }
    if( jsobj.has_string( "talk_wake_up" ) ) {
        guy.chatbin.talk_wake_up = jsobj.get_string( "talk_wake_up" );
    }
    if( jsobj.has_string( "talk_mug" ) ) {
        guy.chatbin.talk_mug = jsobj.get_string( "talk_mug" );
    }
    if( jsobj.has_string( "talk_stranger_aggressive" ) ) {
        guy.chatbin.talk_stranger_aggressive = jsobj.get_string( "talk_stranger_aggressive" );
    }
    if( jsobj.has_string( "talk_stranger_scared" ) ) {
        guy.chatbin.talk_stranger_scared = jsobj.get_string( "talk_stranger_scared" );
    }
    if( jsobj.has_string( "talk_stranger_wary" ) ) {
        guy.chatbin.talk_stranger_wary = jsobj.get_string( "talk_stranger_wary" );
    }
    if( jsobj.has_string( "talk_stranger_friendly" ) ) {
        guy.chatbin.talk_stranger_friendly = jsobj.get_string( "talk_stranger_friendly" );
    }
    if( jsobj.has_string( "talk_stranger_neutral" ) ) {
        guy.chatbin.talk_stranger_neutral = jsobj.get_string( "talk_stranger_neutral" );
    }
    if( jsobj.has_string( "talk_friend_guard" ) ) {
        guy.chatbin.talk_friend_guard = jsobj.get_string( "talk_friend_guard" );
    }
    if( jsobj.has_string( "talk_mission_inquire" ) ) {
        guy.chatbin.talk_mission_inquire = jsobj.get_string( "talk_mission_inquire" );
    }
    if( jsobj.has_string( "talk_mission_describe_urgent" ) ) {
        guy.chatbin.talk_mission_describe_urgent = jsobj.get_string( "talk_mission_describe_urgent" );
    }
    jsobj.read( "<acknowledged>", tem.snippets.snip_acknowledged );
    jsobj.read( "<camp_food_thanks>", tem.snippets.snip_camp_food_thanks );
    jsobj.read( "<camp_larder_empty>", tem.snippets.snip_camp_larder_empty );
    jsobj.read( "<camp_water_thanks>", tem.snippets.snip_camp_water_thanks );
    jsobj.read( "<cant_flee>", tem.snippets.snip_cant_flee );
    jsobj.read( "<close_distance>", tem.snippets.snip_close_distance );
    jsobj.read( "<combat_noise_warning>", tem.snippets.snip_combat_noise_warning );
    jsobj.read( "<danger_close_distance>", tem.snippets.snip_danger_close_distance );
    jsobj.read( "<done_mugging>", tem.snippets.snip_done_mugging );
    jsobj.read( "<far_distance>", tem.snippets.snip_far_distance );
    jsobj.read( "<fire_bad>", tem.snippets.snip_fire_bad );
    jsobj.read( "<fire_in_the_hole_h>", tem.snippets.snip_fire_in_the_hole_h );
    jsobj.read( "<fire_in_the_hole>", tem.snippets.snip_fire_in_the_hole );
    jsobj.read( "<general_danger_h>", tem.snippets.snip_general_danger_h );
    jsobj.read( "<general_danger>", tem.snippets.snip_general_danger );
    jsobj.read( "<heal_self>", tem.snippets.snip_heal_self );
    jsobj.read( "<hungry>", tem.snippets.snip_hungry );
    jsobj.read( "<im_leaving_you>", tem.snippets.snip_im_leaving_you );
    jsobj.read( "<its_safe_h>", tem.snippets.snip_its_safe_h );
    jsobj.read( "<its_safe>", tem.snippets.snip_its_safe );
    jsobj.read( "<keep_up>", tem.snippets.snip_keep_up );
    jsobj.read( "<kill_npc_h>", tem.snippets.snip_kill_npc_h );
    jsobj.read( "<kill_npc>", tem.snippets.snip_kill_npc );
    jsobj.read( "<kill_player_h>", tem.snippets.snip_kill_player_h );
    jsobj.read( "<let_me_pass>", tem.snippets.snip_let_me_pass );
    jsobj.read( "<lets_talk>", tem.snippets.snip_lets_talk );
    jsobj.read( "<medium_distance>", tem.snippets.snip_medium_distance );
    jsobj.read( "<monster_warning_h>", tem.snippets.snip_monster_warning_h );
    jsobj.read( "<monster_warning>", tem.snippets.snip_monster_warning );
    jsobj.read( "<movement_noise_warning>", tem.snippets.snip_movement_noise_warning );
    jsobj.read( "<need_batteries>", tem.snippets.snip_need_batteries );
    jsobj.read( "<need_booze>", tem.snippets.snip_need_booze );
    jsobj.read( "<need_fuel>", tem.snippets.snip_need_fuel );
    jsobj.read( "<no_to_thorazine>", tem.snippets.snip_no_to_thorazine );
    jsobj.read( "<run_away>", tem.snippets.snip_run_away );
    jsobj.read( "<speech_warning>", tem.snippets.snip_speech_warning );
    jsobj.read( "<thirsty>", tem.snippets.snip_thirsty );
    jsobj.read( "<wait>", tem.snippets.snip_wait );
    jsobj.read( "<warn_sleep>", tem.snippets.snip_warn_sleep );
    jsobj.read( "<yawn>", tem.snippets.snip_yawn );
    jsobj.read( "<yes_to_lsd>", tem.snippets.snip_yes_to_lsd );
    jsobj.read( "snip_pulp_zombie", tem.snippets.snip_pulp_zombie );
    jsobj.read( "snip_heal_player", tem.snippets.snip_heal_player );
    jsobj.read( "snip_mug_dontmove", tem.snippets.snip_mug_dontmove );
    jsobj.read( "snip_wound_infected", tem.snippets.snip_wound_infected );
    jsobj.read( "snip_wound_bite", tem.snippets.snip_wound_bite );
    jsobj.read( "snip_radiation_sickness", tem.snippets.snip_radiation_sickness );
    jsobj.read( "snip_bleeding", tem.snippets.snip_bleeding );
    jsobj.read( "snip_bleeding_badly", tem.snippets.snip_bleeding_badly );
    jsobj.read( "snip_lost_blood", tem.snippets.snip_lost_blood );
    jsobj.read( "snip_bye", tem.snippets.snip_bye );
    jsobj.read( "snip_consume_cant_accept", tem.snippets.snip_consume_cant_accept );
    jsobj.read( "snip_consume_cant_consume", tem.snippets.snip_consume_cant_consume );
    jsobj.read( "snip_consume_rotten", tem.snippets.snip_consume_rotten );
    jsobj.read( "snip_consume_eat", tem.snippets.snip_consume_eat );
    jsobj.read( "snip_consume_need_item", tem.snippets.snip_consume_need_item );
    jsobj.read( "snip_consume_med", tem.snippets.snip_consume_med );
    jsobj.read( "snip_consume_nocharge", tem.snippets.snip_consume_nocharge );
    jsobj.read( "snip_consume_use_med", tem.snippets.snip_consume_use_med );
    jsobj.read( "snip_give_nope", tem.snippets.snip_give_nope );
    jsobj.read( "snip_give_to_hallucination", tem.snippets.snip_give_to_hallucination );
    jsobj.read( "snip_give_cancel", tem.snippets.snip_give_cancel );
    jsobj.read( "snip_give_dangerous", tem.snippets.snip_give_dangerous );
    jsobj.read( "snip_give_wield", tem.snippets.snip_give_wield );
    jsobj.read( "snip_give_weapon_weak", tem.snippets.snip_give_weapon_weak );
    jsobj.read( "snip_give_carry", tem.snippets.snip_give_carry );
    jsobj.read( "snip_give_carry_cant", tem.snippets.snip_give_carry_cant );
    jsobj.read( "snip_give_carry_cant_few_space", tem.snippets.snip_give_carry_cant_few_space );
    jsobj.read( "snip_give_carry_cant_no_space", tem.snippets.snip_give_carry_cant_no_space );
    jsobj.read( "snip_give_carry_too_heavy", tem.snippets.snip_give_carry_too_heavy );
    jsobj.read( "snip_wear", tem.snippets.snip_wear );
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
    for( const auto &[legacy_id, handler] : migrated ) {
        if( current.identity().lua_platform_death_handler != handler ) {
            continue;
        }
        const auto obsolete = std::remove_if( identity_.death_eocs.begin(), identity_.death_eocs.end(),
        [legacy_id]( const effect_on_condition_id & effect ) {
            return effect.str() == legacy_id;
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
    randomize( myclass, ident );
    if( tem.gender_override != npc_template::gender::random ) {
        identity_.male = tem.gender_override == npc_template::gender::male;
    }
    identity_.name = SNIPPET.expand( identity_.male ? "<male_full_name>" : "<female_full_name>" );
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
        add_new_mission( mission::reserve_new( miss_id, getID() ) );
    }
    identity_.death_eocs = tguy.identity().death_eocs;
    identity_.lua_platform_death_mod = tguy.identity().lua_platform_death_mod;
    identity_.lua_platform_death_handler = tguy.identity().lua_platform_death_handler;
}
