#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/game/init.h"
#include "domains/character/player_control.h"
#include "domains/map/clzones.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const zone_type_id zone_type_NPC_INVESTIGATE_ONLY( "NPC_INVESTIGATE_ONLY" );
static const zone_type_id zone_type_NPC_NO_INVESTIGATE( "NPC_NO_INVESTIGATE" );

using namespace ccb::internal::dialogue_split;

void npc::handle_sound( const sounds::sound_t spriority, const std::string &description,
                        int heard_volume, const tripoint_bub_ms &spos )
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_avatar() != nullptr && rt->creatures() != nullptr );
    const map &here = rt->current_map();
    const tripoint_abs_ms s_abs_pos = here.get_abs( spos );
    const tripoint_abs_ms my_abs_pos = pos_abs();

    add_msg_debug( debugmode::DF_NPC,
                   "%s heard '%s', priority %d at volume %d from %d:%d, my pos %d:%d",
                   disp_name(), description, static_cast < int >( spriority ), heard_volume,
                   s_abs_pos.x(), s_abs_pos.y(), my_abs_pos.x(), my_abs_pos.y() );

    Character &player_character = rt->player();
    bool player_ally = player_character.pos_bub() == spos && is_player_ally();
    Character *const sound_source = rt->creatures()->creature_at < Character > ( spos );
    bool npc_ally = sound_source && !( sound_source->world() != nullptr &&
                                       sound_source->world()->controls() != nullptr ? sound_source->world()->controls()->controlled(
                                           *sound_source ) : sound_source->has_native_player_control() ) && is_ally( *sound_source );

    if( ( player_ally || npc_ally ) && spriority == sounds::sound_t::order ) {
        say( chat_snippets().snip_acknowledged.translated() );
    }

    if( sees( here, spos ) || is_hallucination() ) {
        return;
    }
    // ignore low priority sounds if the NPC "knows" it came from a friend.
    // TODO: NPC will need to respond to talking noise eventually
    // but only for bantering purposes, not for investigating.
    if( spriority < sounds::sound_t::alarm ) {
        if( player_ally ) {
            add_msg_debug( debugmode::DF_NPC, "Allied NPC ignored same faction %s", get_name() );
            return;
        }
        if( npc_ally ) {
            add_msg_debug( debugmode::DF_NPC, "NPC ignored same faction %s", get_name() );
            return;
        }
    }
    // discount if sound source is player, or seen by player,
    // and listener is friendly and sound source is combat or alert only.
    if( spriority < sounds::sound_t::alarm && player_character.sees( here, spos ) ) {
        if( is_player_ally() ) {
            add_msg_debug( debugmode::DF_NPC, "NPC %s ignored low priority noise that player can see",
                           get_name() );
            return;
            // discount if sound source is player, or seen by player,
            // listener is neutral and sound type is worth investigating.
        } else if( spriority < sounds::sound_t::destructive_activity &&
                   get_attitude_group( get_attitude() ) != attitude_group::hostile ) {
            return;
        }
    }
    // patrolling guards will investigate more readily than stationary NPCS
    int investigate_dist = 10;
    if( mission == NPC_MISSION_GUARD_ALLY || mission == NPC_MISSION_GUARD_PATROL ) {
        investigate_dist = 50;
    }
    if( rules.has_flag( ally_rule::ignore_noise ) ) {
        investigate_dist = 0;
    }
    if( ai_cache.total_danger < 1.0f ) {
        if( spriority == sounds::sound_t::movement && !body_state_.in_vehicle ) {
            warn_about( "movement_noise", ccb::sim::random::range( player_character.world(),  1,
                        10 ) * 1_minutes, description );
        } else if( spriority > sounds::sound_t::movement ) {
            if( ( spriority == sounds::sound_t::speech || spriority == sounds::sound_t::alert ||
                  spriority == sounds::sound_t::order ) && sound_source &&
                !has_faction_relationship( *sound_source, npc_factions::relationship::knows_your_voice ) ) {
                warn_about( "speech_noise", ccb::sim::random::range( player_character.world(),  1,
                            10 ) * 1_minutes );
            } else if( spriority > sounds::sound_t::activity ) {
                warn_about( "combat_noise", ccb::sim::random::range( player_character.world(),  1,
                            10 ) * 1_minutes );
            }
            bool should_check = rl_dist( pos_bub(), spos ) < investigate_dist;
            if( should_check ) {
                cata_assert( rt->zones() != nullptr );
                const zone_manager &mgr = *rt->zones();
                // NOLINTNEXTLINE(bugprone-branch-clone)
                if( mgr.has( zone_type_NPC_NO_INVESTIGATE, s_abs_pos, identity_.fac_id ) ) {
                    should_check = false;
                } else if( mgr.has( zone_type_NPC_INVESTIGATE_ONLY, my_abs_pos, identity_.fac_id ) &&
                           !mgr.has( zone_type_NPC_INVESTIGATE_ONLY, s_abs_pos, identity_.fac_id ) ) {
                    should_check = false;
                }
            }
            if( should_check ) {
                add_msg_debug( debugmode::DF_NPC, "%s added noise at pos %d:%d", get_name(),
                               s_abs_pos.x(), s_abs_pos.y() );
                dangerous_sound temp_sound;
                temp_sound.abs_pos = s_abs_pos;
                temp_sound.volume = heard_volume;
                temp_sound.type = spriority;
                if( !ai_cache.sound_alerts.empty() ) {
                    if( ai_cache.sound_alerts.back().abs_pos != s_abs_pos ) {
                        ai_cache.sound_alerts.push_back( temp_sound );
                    }
                } else {
                    ai_cache.sound_alerts.push_back( temp_sound );
                }
            }
        }
    }
}

static std::string faction_or_fallback( const_talker const &guy )
{
    faction *fac = guy.get_faction();
    if( !fac ) {
        return guy.get_name();
    }
    return fac->get_name();
}

void parse_tags( std::string &phrase, const Character &u, const Creature &me,
                 const itype_id &item_type )
{
    const_dialogue d( get_const_talker_for( u ), get_const_talker_for( me ) );
    parse_tags( phrase, u, me, d, item_type );
}

void parse_tags( std::string &phrase, const Character &u, const Creature &me,
                 const_dialogue const &d,
                 const itype_id &item_type )
{
    parse_tags( phrase, *get_const_talker_for( u ), *get_const_talker_for( me ), d, item_type );
}

namespace
{

std::optional<std::string> resolve_simple_dialogue_tag(
    const std::string &tag, const_talker const &u, const_talker const &me,
    const Character *u_chr, const Character *me_chr, const npc *me_npc,
    const itype_id &item_type )
{
    const item_location u_weapon = u_chr ? u_chr->get_wielded_item() : item_location();
    const item_location me_weapon = me_chr ? me_chr->get_wielded_item() : item_location();
    if( tag == "<yrwp>" ) {
        return remove_color_tags( u_weapon->tname() );
    }
    if( tag == "<mywp>" ) {
        return ( me_chr && !me_chr->is_armed() ) ? _( "fists" ) : remove_color_tags( me_weapon->tname() );
    }
    if( tag == "<u_name>" ) {
        return u.get_name();
    }
    if( tag == "<npc_name>" ) {
        return me.get_name();
    }
    if( tag == "<u_faction>" ) {
        return faction_or_fallback( u );
    }
    if( tag == "<npc_faction>" ) {
        return faction_or_fallback( me );
    }
    if( tag == "<ammo>" ) {
        return ( !me_weapon || !me_weapon->is_gun() ) ? _( "BADAMMO" ) :
               me_weapon->ammo_current()->nname( 1 );
    }
    if( tag == "<current_activity>" ) {
        return ( me_npc && me_npc->current_activity_id ) ? me_npc->get_current_activity() :
               _( "doing this and that" );
    }
    if( tag == "<mypronoun>" ) {
        return me.is_male() ? pgettext( "npc", "He" ) : pgettext( "npc", "She" );
    }
    if( tag == "<mypossesivepronoun>" ) {
        return me.is_male() ? pgettext( "npc", "his" ) : pgettext( "npc", "her" );
    }
    if( tag == "<topic_item>" ) {
        return item::nname( item_type, 2 );
    }
    if( tag == "<topic_item_price>" ) {
        item tmp( item_type );
        return format_money( ccb::domains::items::price( tmp, true ) );
    }
    if( tag == "<topic_item_my_total_price>" ) {
        return format_money( total_price( me, item_type ) );
    }
    if( tag == "<topic_item_your_total_price>" ) {
        return format_money( total_price( u, item_type ) );
    }
    if( tag == "<interval>" ) {
        const npc *trader = me_npc ? &me_npc->get_trade_delegate() : nullptr;
        return trader ? trader->get_restock_interval() : _( "a few days" );
    }
    if( tag == "<restock_time_point>" ) {
        const npc *trader = me_npc ? &me_npc->get_trade_delegate() : nullptr;
        if( trader == nullptr ) {
            return _( "the future" );
        }
        const options_manager *const opts =
            ( me_npc != nullptr && me_npc->world() != nullptr && me_npc->world()->options() != nullptr )
            ? me_npc->world()->options()
            : ( u.world() != nullptr && u.world()->options() != nullptr
                ? u.world()->options()
                : DynamicDataLoader::get_instance().options() );
        const ccb::sim::WorldRuntime *const tag_world =
            ( me_npc != nullptr && me_npc->world() != nullptr ) ? me_npc->world() : u.world();
        if( options_manager::get_option<bool>( opts, "SHOW_MONTHS" ) &&
            calendar::year_length( tag_world ) == 364_days ) {
            const std::pair<month, int> month_day = month_and_day( tag_world, trader->restock_time() );
            return string_format( pgettext( "month, day and time", "%1$s %2$d, %3$s" ),
                                  to_string( month_day.first ), month_day.second,
                                  to_string_time_of_day( trader->restock_time() ) );
        }
        return string_format( pgettext( "season, day, and time", "%1$s %2$d, %3$s" ),
                              calendar::name_season( season_of_year( tag_world, trader->restock_time() ) ),
                              day_of_season<int>( tag_world, trader->restock_time() ) + 1,
                              to_string_time_of_day( trader->restock_time() ) );
    }
    if( tag.find( "<city>" ) == 0 ) {
        const Character *speaker = u.get_const_character();
        const ccb::sim::WorldRuntime *const rt =
            ( speaker != nullptr && speaker->world() != nullptr ) ? speaker->world()
            : ( u.world() != nullptr ? u.world() : me.world() );
        if( rt == nullptr || rt->active_map_context() == nullptr || rt->overmaps() == nullptr ) {
            return std::string( "nowhere" );
        }
        const map &here = rt->current_map();
        overmapbuffer &omb = ( here.world() && here.world()->overmaps() )
                             ? *here.world()->overmaps()
                             : *rt->overmaps();
        const city *c = omb.closest_city( here.get_abs_sub() ).city;
        return c != nullptr ? c->name : std::string( "nowhere" );
    }
    if( tag.find( "<time_survived>" ) == 0 ) {
        const Character *speaker = u.get_const_character();
        const ccb::sim::WorldRuntime *const rt =
            ( speaker != nullptr && speaker->world() != nullptr ) ? speaker->world()
            : ( u.world() != nullptr ? u.world() : me.world() );
        return to_string( rt, calendar::now( rt ) - calendar::start_of_game_for( rt ), true );
    }
    if( tag.find( "<total_kills>" ) == 0 ) {
        const Character *speaker = u.get_const_character();
        return std::to_string(
                   speaker ? ccb::domains::character::get_kill_statistics( *( speaker ) ).monster_kill_count() : 0 );
    }
    return std::nullopt;
}

std::optional<std::string> resolve_parameterized_dialogue_tag(
    const std::string &tag, const_talker const &u, const_talker const &me,
    const_dialogue const &d, const Character *u_chr, const Character *me_chr,
    const itype_id &item_type )
{
    const auto extract_nested = [&]() {
        std::string var = tag.substr( tag.find( ':' ) + 1 );
        var.pop_back();
        parse_tags( var, u, me, d, item_type );
        return var;
    };
    if( tag.find( "<u_val:" ) == 0 ) {
        return u.get_value( extract_nested() ).to_string();
    }
    if( tag.find( "<npc_val:" ) == 0 ) {
        return me.get_value( extract_nested() ).to_string();
    }
    if( tag.find( "<global_val:" ) == 0 ) {
        const ccb::sim::WorldRuntime *const rt = me.world() != nullptr ? me.world() : u.world();
        cata_assert( rt != nullptr && rt->global_vars() != nullptr );
        return rt->global_vars()->get_global_value( extract_nested() ).to_string();
    }
    if( tag.find( "<context_val:" ) == 0 ) {
        return d.get_value( extract_nested() ).to_string();
    }
    if( tag.find( "<money:" ) == 0 ) {
        const diag_value &value = d.get_value( extract_nested() );
        const int amount = value.is_dbl() ? static_cast<int>( value.dbl() ) : 0;
        return format_money( amount );
    }
    if( tag.find( "<item_name:" ) == 0 ) {
        return itype_id( extract_nested() )->nname( 1 );
    }
    if( tag.find( "<item_description:" ) == 0 ) {
        return itype_id( extract_nested() )->description.translated();
    }
    if( tag.find( "<vehicle_name:" ) == 0 ) {
        return vproto_id( extract_nested() )->name.translated();
    }
    if( tag.find( "<trait_name:" ) == 0 ) {
        return trait_id( extract_nested() )->name();
    }
    if( tag.find( "<trait_description:" ) == 0 ) {
        const trait_id trait( extract_nested() );
        const Character *const character = me_chr ? me_chr : u_chr;
        return character ? character->mutation_desc( trait ) : trait->desc();
    }
    if( tag.find( "<spell_name:" ) == 0 ) {
        return spell_id( extract_nested() )->name.translated();
    }
    if( tag.find( "<spell_description:" ) == 0 ) {
        return spell_id( extract_nested() )->description.translated();
    }
    if( tag.find( "<u_spell_level:" ) == 0 ) {
        return std::to_string( u.get_spell_level( spell_id( extract_nested() ) ) );
    }
    if( tag.find( "<keybind:" ) == 0 ) {
        std::string var = tag.substr( tag.find( ':' ) + 1 );
        var.pop_back();
        std::string keybind = var;
        std::string category = "DEFAULTMODE";
        const size_t pos_category_split = var.find( ':' );
        if( pos_category_split != std::string::npos ) {
            category = var.substr( 0, pos_category_split );
            keybind = var.substr( pos_category_split + 1 );
        }
        return ccb::sim::session::format_dialogue_keybind_tag( category, keybind, tag );
    }
    return std::nullopt;
}

} // namespace

void parse_tags( std::string &phrase, const_talker const &u, const_talker const &me,
                 const_dialogue const &d,
                 const itype_id &item_type )
{
    phrase = SNIPPET.expand( phrase, u.world() );

    const Character *u_chr = u.get_const_character();
    const Character *me_chr = me.get_const_character();
    const npc *const me_npc = me_chr ? me_chr->as_npc() : nullptr;
    size_t fa;
    size_t fb;
    std::string tag;
    do {
        fa = phrase.find( '<' );
        fb = phrase.find( '>' );
        while( fa != std::string::npos && ( phrase.compare( fa + 1, 6, "color_" ) == 0 ||
                                            phrase.compare( fa + 1, 7, "/color>" ) == 0 ) ) {
            fa = phrase.find( '<', fa + ( phrase.compare( fa + 1, 6, "color_" ) == 0 ? 7 : 8 ) );
            fb = phrase.find( '>', fa );
        }
        if( fa != std::string::npos ) {
            size_t nest = 0;
            size_t fa_ = phrase.find( '<', fa + 1 );
            while( fa_ < fb && fa_ != std::string::npos ) {
                nest++;
                fa_ = phrase.find( '<', fa_ + 1 );
            }
            while( nest > 0 && fb != std::string::npos ) {
                nest--;
                fb = phrase.find( '>', fb + 1 );
            }
        }
        if( fa == std::string::npos || fb == std::string::npos ) {
            return;
        }
        const int l = fb - fa + 1;
        tag = phrase.substr( fa, l );

        if( std::optional<std::string> resolved =
                resolve_simple_dialogue_tag( tag, u, me, u_chr, me_chr, me_npc, item_type ) ) {
            phrase.replace( fa, l, *resolved );
        } else if( std::optional<std::string> resolved =
                       resolve_parameterized_dialogue_tag( tag, u, me, d, u_chr, me_chr, item_type ) ) {
            phrase.replace( fa, l, *resolved );
        } else if( !tag.empty() ) {
            debugmsg( "Bad tag.  '%s' (%d - %d)", tag.c_str(), fa, fb );
            phrase.replace( fa, fb - fa + 1, "????" );
        }
    } while( fa != std::string::npos && fb != std::string::npos );
}

std::string npc::pick_talk_topic( const Character &u )
{
    const npc_opinion &opinion = opinion_of( u.getID() );
    if( personality.aggression > 0 ) {
        if( opinion.fear * 2 < personality.bravery && personality.altruism < 0 ) {
            set_attitude( NPCATT_MUG );
            return chatbin.talk_mug ;
        }

        if( personality.aggression + personality.bravery - opinion.fear > 0 ) {
            return chatbin.talk_stranger_aggressive ;
        }
    }

    if( opinion.fear * 2 > personality.altruism + personality.bravery ) {
        return chatbin.talk_stranger_scared;
    }

    if( opinion.fear * 2 > personality.bravery + opinion.trust ) {
        return chatbin.talk_stranger_wary;
    }

    if( opinion.trust - opinion.fear +
        ( personality.bravery + personality.altruism ) / 2 > 0 ) {
        return chatbin.talk_stranger_friendly;
    }

    set_attitude( NPCATT_NULL );
    return chatbin.talk_stranger_neutral;
}

std::string npc::get_specified_talk_topic( std::string const &topic_id )
{
    static const dialogue_chatbin default_chatbin;
    std::vector < std::pair < std::string const &, std::string const &>> const talk_topics = {
        {default_chatbin.first_topic, chatbin.first_topic},
        {default_chatbin.talk_radio, chatbin.talk_radio},
        {default_chatbin.talk_leader, chatbin.talk_leader},
        {default_chatbin.talk_friend, chatbin.talk_friend},
        {default_chatbin.talk_stole_item, chatbin.talk_stole_item},
        {default_chatbin.talk_wake_up, chatbin.talk_wake_up},
        {default_chatbin.talk_mug, chatbin.talk_mug},
        {default_chatbin.talk_stranger_aggressive, chatbin.talk_stranger_aggressive},
        {default_chatbin.talk_stranger_scared, chatbin.talk_stranger_scared},
        {default_chatbin.talk_stranger_wary, chatbin.talk_stranger_wary},
        {default_chatbin.talk_stranger_friendly, chatbin.talk_stranger_friendly},
        {default_chatbin.talk_stranger_neutral, chatbin.talk_stranger_neutral},
        {default_chatbin.talk_friend_guard, chatbin.talk_friend_guard},
        {default_chatbin.talk_mission_inquire, chatbin.talk_mission_inquire},
        {default_chatbin.talk_mission_describe_urgent, chatbin.talk_mission_describe_urgent}
    };

    const auto iter = std::find_if( talk_topics.begin(), talk_topics.end(),
    [&topic_id]( const std::pair < std::string, std::string > &pair ) {
        return pair.first == topic_id;
    } );
    if( iter != talk_topics.end() ) {
        return iter->second;
    }

    return topic_id;
}

bool npc::has_item_whitelist() const
{
    return is_player_ally() && !rules.pickup_whitelist->empty();
}

bool npc::item_name_whitelisted( const std::string &to_match )
{
    if( !has_item_whitelist() ) {
        return true;
    }

    auto_pickup::npc_settings &wlist = *rules.pickup_whitelist;
    const rule_state rule = wlist.check_item( to_match );
    if( rule == rule_state::WHITELISTED ) {
        return true;
    }

    if( rule == rule_state::BLACKLISTED ) {
        return false;
    }

    wlist.create_rule( to_match );
    return wlist.check_item( to_match ) == rule_state::WHITELISTED;
}

bool npc::item_whitelisted( const item &it )
{
    if( !has_item_whitelist() ) {
        return true;
    }

    const std::string to_match = it.tname( 1, false );
    return item_name_whitelisted( to_match );
}
