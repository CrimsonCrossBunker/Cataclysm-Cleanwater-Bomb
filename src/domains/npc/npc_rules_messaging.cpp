#include "npc_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/player_control.h"
#include "domains/character/player_identity.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

namespace
{
bool is_player_proxy_npc( const npc &actor )
{
    const auto *tag = actor.maybe_get_value( "mp_proxy" );
    return tag && tag->is_str() && tag->str() == "1";
}
} // namespace

static const efftype_id effect_sleep( "sleep" );
static const mfaction_str_id monfaction_bee( "bee" );
static const mfaction_str_id monfaction_human( "human" );
static const mfaction_str_id monfaction_player( "player" );
static const trait_id trait_BEE( "BEE" );
static const trait_id trait_NO_BASH( "NO_BASH" );

void npc::say( const std::string &line, const sounds::sound_t spriority ) const
{
    if( ( world() != nullptr && world()->controls() != nullptr ?
          world()->controls()->controlled( *this ) : has_native_player_control() ) ||
        is_player_proxy_npc( *this ) ) {
        return;
    }

    std::string formatted_line = line;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    parse_tags( formatted_line, player_character, *this );
    if( ccb::domains::character::is_mute( *this ) ) {
        return;
    }

    if( player_character.is_deaf() && !player_character.is_blind() ) {
        add_msg_if_player_sees( *this, m_warning, _( "%1$s says something but you can't hear it!" ),
                                get_name() );
    }
    if( ccb::domains::character::is_mute( player_character ) ) {
        add_msg_if_player_sees( *this, m_warning, _( "%1$s says something but you can't reply to it!" ),
                                get_name() );
    }
    // Hallucinations don't make noise when they speak
    if( is_hallucination() ) {
        ccb::sim::messages::push( player_character.world(),  _( "%1$s saying \"%2$s\"" ), get_name(),
                                  formatted_line );
        return;
    }

    std::string sound = string_format( _( "%1$s saying \"%2$s\"" ), get_name(), formatted_line );

    // Sound happens even if we can't hear it
    if( spriority == sounds::sound_t::order || spriority == sounds::sound_t::alert ) {
        sounds::sound( world(), pos_bub(), ccb::domains::character::get_shout_volume( *this ), spriority,
                       sound, false, "speech",
                       get_gender() ? "NPC_m" : "NPC_f" );
    } else {
        // Always shouting when in danger or short time since being in danger
        sounds::sound( world(), pos_bub(), danger_assessment() > NPC_DANGER_VERY_LOW ?
                       ccb::domains::character::get_shout_volume( *this ) : indoor_voice(),
                       sounds::sound_t::speech,
                       sound, false, "speech",
                       get_gender() ? "NPC_m_loud" : "NPC_f_loud" );
    }
}

int npc::indoor_voice() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();

    const int max_volume = ccb::domains::character::get_shout_volume( *this );
    const int min_volume = 1;
    // Actual hearing distance is incredibly dependent on ambient noise and our noise propagation model is... rather binary
    // But we'll assume people normally want to project their voice about 6 meters away.
    int wanted_volume = 6;
    Character &player = rt->player();
    const int distance_to_player = rl_dist( pos_abs(), player.pos_abs() );
    if( is_following() || is_ally( player ) ) {
        wanted_volume = distance_to_player;
    } else if( is_enemy() && sees( here, player ) ) {
        // Battle cry! Bandits have no concept of indoor voice, even when not threatened.
        wanted_volume = max_volume;
    }
    // Possible fallthrough: neutral or unaware enemy NPCs talk at default wanted_volume

    // Don't wake up friends when using our indoor voice
    for( const auto &bunk_buddy : get_cached_friends() ) {
        Character *char_buddy = nullptr;
        if( auto buddy = bunk_buddy.lock() ) {
            char_buddy = dynamic_cast<Character *>( buddy.get() );
        }
        if( !char_buddy ) {
            continue;
        }
        if( char_buddy->has_effect( effect_sleep ) ) {
            int distance_to_sleeper = rl_dist( pos_bub(), char_buddy->pos_bub() );
            if( wanted_volume >= distance_to_sleeper ) {
                // Speak just quietly enough to not disturb anyone
                wanted_volume = distance_to_sleeper - 1;
            }
        }
    }

    return std::clamp( wanted_volume, min_volume, max_volume );
}

void npc::add_msg_if_player( const std::string &msg ) const
{
    add_msg_if_player( m_neutral, msg );
}

void npc::add_msg_if_player( const game_message_params &params, const std::string &msg ) const
{
    if( world() != nullptr && world()->mp_hooks() != nullptr ) {
        world()->mp_hooks()->queue_player_feedback_msg(
            *this, static_cast<int>( params.type ), msg );
    }
}

void npc::add_msg_if_npc( const std::string &msg ) const
{
    ccb::sim::messages::push( world(),  replace_with_npc_name( msg ) );
}

void npc::add_msg_player_or_npc( const std::string &player_msg,
                                 const std::string &npc_msg ) const
{
    add_msg_player_or_npc( m_neutral, player_msg, npc_msg );
}

void npc::add_msg_if_npc( const game_message_params &params, const std::string &msg ) const
{
    ccb::sim::messages::push( world(),  params, replace_with_npc_name( msg ) );
}

void npc::add_msg_player_or_npc( const game_message_params &params,
                                 const std::string &player_msg,
                                 const std::string &npc_msg ) const
{
    ccb::sim::WorldRuntime *const rt = world();
    const std::optional<std::string> owner =
        ( rt != nullptr && rt->mp_hooks() != nullptr )
        ? rt->mp_hooks()->queue_player_feedback_msg(
            *this, static_cast<int>( params.type ), player_msg )
        : std::nullopt;
    if( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr &&
        rt->player_view()->sees( rt->current_map(), *this ) ) {
        std::optional<player_id> owner_id;
        if( owner ) {
            owner_id = player_id( *owner );
        }
        ccb::sim::messages::observer( rt, params, replace_with_npc_name( npc_msg ), owner_id );
    }
    if( rt != nullptr && rt->mp_hooks() != nullptr &&
        rt->mp_hooks()->has_remote_players( *rt ) && !npc_msg.empty() ) {
        ccb::sim::MessageSpec spec;
        spec.subject = ccb::protocol::entity_ref::from_character( getID().get_value() );
        const tripoint_abs_ms abs_pos = pos_abs();
        spec.location = ccb::protocol::world_coord{ abs_pos.x(), abs_pos.y(), abs_pos.z() };
        switch( params.type ) {
            case m_good:
                spec.severity = ccb::sim::MessageSeverity::good;
                break;
            case m_bad:
                spec.severity = ccb::sim::MessageSeverity::bad;
                break;
            case m_warning:
                spec.severity = ccb::sim::MessageSeverity::warning;
                break;
            case m_mixed:
                spec.severity = ccb::sim::MessageSeverity::mixed;
                break;
            case m_debug:
                spec.severity = ccb::sim::MessageSeverity::debug;
                break;
            case m_info:
            default:
                spec.severity = ccb::sim::MessageSeverity::info;
                break;
        }
        spec.first_person_template = player_msg;
        spec.third_person_template = npc_msg;
        for( size_t pos = 0;
             ( pos = spec.third_person_template.find( "<npcname>", pos ) ) != std::string::npos; ) {
            spec.third_person_template.replace( pos, 9, "{subject}" );
            pos += 9;
        }
        rt->mp_hooks()->broadcast_observer_message_excl( *rt, spec, get_name(), {}, owner );
    }
}

void npc::add_msg_player_or_say( const std::string &player_msg,
                                 const std::string &npc_speech ) const
{
    add_msg_player_or_say( m_neutral, player_msg, npc_speech );
}

void npc::add_msg_player_or_say( const game_message_params &params,
                                 const std::string &player_msg, const std::string &npc_speech ) const
{
    if( world() == nullptr || world()->mp_hooks() == nullptr ||
        !world()->mp_hooks()->queue_player_feedback_msg(
            *this, static_cast<int>( params.type ), player_msg ) ) {
        say( npc_speech );
    }
}

float npc::speed_rating() const
{
    float ret = get_speed() / 100.0f;
    ret *= 100.0f / ccb::domains::character::run_cost( *this,  100, false );

    return ret;
}

bool npc::process_turn()
{
    const bool player_controlled = world() != nullptr && world()->controls() != nullptr ?
                                   world()->controls()->controlled( *this ) :
                                   has_native_player_control();
    if( !Character::process_turn() ) {
        return false;
    }

    if( player_controlled || is_player_proxy_npc( *this ) ) {
        // The native NPC representation does not grant a controlled player
        // or view proxy free stamina or autonomous follower-opinion updates.
        return true;
    }

    // NPCs shouldn't be using stamina, but if they have, set it back to max
    // If the stamina is higher than the max (Languorous), set it back to max
    if( calendar::once_every( world(), 1_minutes ) && get_stamina() != get_stamina_max() ) {
        set_stamina( get_stamina_max() );
    }

    if( is_player_ally() && calendar::once_every( world(), 1_hours ) &&
        get_hunger() < 200 && get_thirst() < 100 && op_of_u.trust < 5 ) {
        // Friends who are well fed will like you more
        // 24 checks per day, best case chance at trust 0 is 1 in 48 for +1 trust per 2 days
        float trust_chance = 5 - op_of_u.trust;
        // Penalize for bad impression
        // TODO: Penalize for traits and actions (especially murder, unless NPC is psycho)
        int op_penalty = std::max( 0, op_of_u.anger ) +
                         std::max( 0, -op_of_u.value ) +
                         std::max( 0, op_of_u.fear );
        // Being barely hungry and thirsty, not in pain and not wounded means good care
        int state_penalty = get_hunger() + get_thirst() + ( 100 - hp_percentage() ) + get_pain();
        if( ccb::sim::random::ratio( world(),  trust_chance, 240 + 10 * op_penalty + state_penalty ) ) {
            op_of_u.trust++;
        }

        // TODO: Similar checks for fear and anger
    }

    // TODO: Add decreasing trust/value/etc. here when player doesn't provide food
    // TODO: Make NPCs leave the player if there's a path out of map and player is sleeping/unseen/etc.
    return true;
}

const pathfinding_settings &npc::get_pathfinding_settings() const
{
    return get_pathfinding_settings( false );
}

const pathfinding_settings &npc::get_pathfinding_settings( bool no_bashing ) const
{
    mind_.path_settings->bash_strength = !no_bashing ? smash_ability() :
                                         std::map<damage_type_id, int>();
    if( has_trait( trait_NO_BASH ) ) {
        mind_.path_settings->bash_strength = {};
    }
    // TODO: Extract climb skill
    const int climb = std::min( 20, get_dex() );
    if( climb > 1 ) {
        // Success is !one_in(dex), so 0%, 50%, 66%, 75%...
        // Penalty for failure chance is 1/success = 1/(1-failure) = 1/(1-(1/dex)) = dex/(dex-1)
        mind_.path_settings->climb_cost = ( 10 - climb / 5.0f ) * climb / ( climb - 1 );
    } else {
        // Climbing at this dexterity will always fail
        mind_.path_settings->climb_cost = 0;
    }

    return *mind_.path_settings;
}

std::function<bool( const tripoint_bub_ms & )> npc::get_path_avoid() const
{
    return [this]( const tripoint_bub_ms & p ) {
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->creatures() != nullptr && rt->active_map_context() != nullptr );
        if( rt->creatures()->creature_at( p ) ) {
            return true;
        }
        map &here = rt->current_map();
        if( rules.has_flag( ally_rule::avoid_doors ) && here.open_door( *this, p, true, true ) ) {
            return true;
        }
        if( rules.has_flag( ally_rule::avoid_locks ) &&
            doors::can_unlock_door( here, *this, p ) ) {
            return true;
        }
        if( ccb::domains::maps::is_open_air( here,  p ) ) {
            return true;
        }
        if( rules.has_flag( ally_rule::hold_the_line ) ) {
            cata_assert( rt->primary_character() != nullptr );
            const Character &u = rt->player();
            if( rl_dist( p, u.pos_bub() ) == 1 &&
                ( here.close_door( p, true, true ) ||
                  ( here.move_cost( p ) > 2  &&
                    // Ignore if target location is on same vehicle as the avatar occupies
                    !( here.veh_at( p ).has_value() && here.veh_at( u.pos_abs() ) &&
                       here.veh_at( p ).value().vehicle().pos_abs() == here.veh_at(
                           u.pos_abs() ).value().vehicle().pos_abs() ) ) ) ) {
                return true;
            }
        }
        if( sees_dangerous_field( p ) ) {
            return true;
        }
        // pathfinder prices bashing itself. guarding only movement functions would
        // repath into the same wall every turn.
        if( craft_reservation::bashing_would_break_reservation( here, *this, p ) ) {
            return true;
        }
        return false;
    };
}

mfaction_id npc::get_monster_faction() const
{
    if( identity_.my_fac ) {
        if( identity_.my_fac->mon_faction.is_valid() ) {
            return identity_.my_fac->mon_faction;
        }
    }

    // legacy checks
    if( is_player_ally() ) {
        return monfaction_player.id();
    }

    if( has_trait( trait_BEE ) ) {
        return monfaction_bee.id();
    }

    return monfaction_human.id();
}

npc_follower_rules::npc_follower_rules()
{
    engagement = combat_engagement::CLOSE;
    aim = aim_rule::WHEN_CONVENIENT;
    overrides = ally_rule::DEFAULT;
    override_enable = ally_rule::DEFAULT;

    set_flag( ally_rule::use_guns );
    clear_flag( ally_rule::use_grenades );
    clear_flag( ally_rule::use_silent );
    set_flag( ally_rule::avoid_friendly_fire );

    set_flag( ally_rule::allow_pick_up );
    set_flag( ally_rule::share_supplies );
    clear_flag( ally_rule::allow_bash );
    set_flag( ally_rule::allow_sleep );
    set_flag( ally_rule::allow_complain );
    set_flag( ally_rule::allow_pulp );
    set_flag( ally_rule::close_doors );
    set_flag( ally_rule::follow_close );
    clear_flag( ally_rule::avoid_doors );
    clear_flag( ally_rule::hold_the_line );
    set_flag( ally_rule::ignore_noise );
    clear_flag( ally_rule::forbid_engage );
    clear_flag( ally_rule::follow_distance_2 );
}

bool npc_follower_rules::has_flag( ally_rule test, bool check_override ) const
{
    if( check_override && ( static_cast<int>( test ) & static_cast<int>( override_enable ) ) ) {
        // if the override is set and false, return false
        if( static_cast<int>( test ) & ~static_cast<int>( overrides ) ) {
            return false;
            // if the override is set and true, return true
        } else if( static_cast<int>( test ) & static_cast<int>( overrides ) ) {
            return true;
        }
    }
    return static_cast<int>( test ) & static_cast<int>( flags );
}

void npc_follower_rules::set_flag( ally_rule setit )
{
    flags = static_cast<ally_rule>( static_cast<int>( flags ) | static_cast<int>( setit ) );
}

void npc_follower_rules::clear_flag( ally_rule clearit )
{
    flags = static_cast<ally_rule>( static_cast<int>( flags ) & ~static_cast<int>( clearit ) );
}

void npc_follower_rules::toggle_flag( ally_rule toggle )
{
    if( has_flag( toggle ) ) {
        clear_flag( toggle );
    } else {
        set_flag( toggle );
    }
}

void npc_follower_rules::set_specific_override_state( ally_rule rule, bool state )
{
    if( state ) {
        set_override( rule );
    } else {
        clear_override( rule );
    }
    enable_override( rule );
}

void npc_follower_rules::toggle_specific_override_state( ally_rule rule, bool state )
{
    if( has_override_enable( rule ) && has_override( rule ) == state ) {
        clear_override( rule );
        disable_override( rule );
    } else {
        set_specific_override_state( rule, state );
    }
}

bool npc_follower_rules::has_override_enable( ally_rule test ) const
{
    return static_cast<int>( test ) & static_cast<int>( override_enable );
}

void npc_follower_rules::enable_override( ally_rule setit )
{
    override_enable = static_cast<ally_rule>( static_cast<int>( override_enable ) |
                      static_cast<int>( setit ) );
}

void npc_follower_rules::disable_override( ally_rule clearit )
{
    override_enable = static_cast<ally_rule>( static_cast<int>( override_enable ) &
                      ~static_cast<int>( clearit ) );
}

bool npc_follower_rules::has_override( ally_rule test ) const
{
    return static_cast<int>( test ) & static_cast<int>( overrides );
}

void npc_follower_rules::set_override( ally_rule setit )
{
    overrides = static_cast<ally_rule>( static_cast<int>( overrides ) | static_cast<int>( setit ) );
}

void npc_follower_rules::clear_override( ally_rule clearit )
{
    overrides = static_cast<ally_rule>( static_cast<int>( overrides ) &
                                        ~static_cast<int>( clearit ) );
}

void npc_follower_rules::set_danger_overrides()
{
    overrides = ally_rule::DEFAULT;
    override_enable = ally_rule::DEFAULT;
    set_override( ally_rule::follow_close );
    set_override( ally_rule::avoid_doors );
    set_override( ally_rule::hold_the_line );
    enable_override( ally_rule::follow_close );
    enable_override( ally_rule::allow_sleep );
    enable_override( ally_rule::close_doors );
    enable_override( ally_rule::avoid_doors );
    enable_override( ally_rule::hold_the_line );
}

void npc_follower_rules::clear_overrides()
{
    overrides = ally_rule::DEFAULT;
    override_enable = ally_rule::DEFAULT;
}

void npc_follower_rules::clear_flags()
{
    flags = ally_rule::DEFAULT;
}
