#include "domains/character/addiction.h"

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/rng.h"
#include "sim/stats/modifier_stack.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"

static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_shakes( "shakes" );

static const morale_type morale_craving_alcohol( "morale_craving_alcohol" );
static const morale_type morale_craving_cannabis( "morale_craving_cannabis" );
static const morale_type morale_craving_cocaine( "morale_craving_cocaine" );
static const morale_type morale_craving_crack( "morale_craving_crack" );
static const morale_type morale_craving_diazepam( "morale_craving_diazepam" );
static const morale_type morale_craving_nicotine( "morale_craving_nicotine" );
static const morale_type morale_craving_opiate( "morale_craving_opiate" );
static const morale_type morale_craving_speed( "morale_craving_speed" );

namespace
{

generic_factory<add_type> add_type_factory( "addiction" );

} // namespace

generic_factory<add_type> &ccb::domains::registries::addiction_type_registry()
{
    return add_type_factory;
}

/** @relates string_id */
template<>
const add_type &string_id<add_type>::obj() const
{
    return add_type_factory.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<add_type>::is_valid() const
{
    return add_type_factory.is_valid( *this );
}

void add_type::load_add_types( const JsonObject &jo, const std::string &src )
{
    add_type_factory.load( jo, src );
}

void add_type::finalize_all()
{
    add_type_factory.finalize();
}

void add_type::reset()
{
    add_type_factory.reset();
}

const std::vector<add_type> &add_type::get_all()
{
    return add_type_factory.get_all();
}

namespace
{
constexpr int add_dream_alcohol_key = 1001;
constexpr int add_dream_diazepam_key = 1002;
constexpr int add_dream_cocaine_key = 1003;
constexpr int add_dream_crack_key = 1004;
constexpr int add_dream_nicotine_key = 1005;
constexpr int add_dream_cannabis_key = 1006;
constexpr int add_dream_opiate_key = 1007;
constexpr int add_dream_amphetamine_key = 1008;

time_point &dream_timestamp( Character &u, const int key )
{
    auto &dreams = u.metabolism().last_addiction_dream;
    auto it = dreams.find( key );
    if( it == dreams.end() ) {
        it = dreams.emplace( key, calendar::turn_zero ).first;
    }
    return it->second;
}
} // namespace

static bool alcohol_diazepam_add( Character &u, int in, bool is_alcohol )
{
    time_point &last_alc_dream = dream_timestamp( u, add_dream_alcohol_key );
    time_point &last_dia_dream = dream_timestamp( u, add_dream_diazepam_key );
    const bool recent_dream = ( is_alcohol &&
                                ( calendar::now( u.world() ) - last_alc_dream < 2_hours ) ) ||
                              ( !is_alcohol && ( calendar::now( u.world() ) - last_dia_dream < 2_hours ) );
    const morale_type morale_type = is_alcohol ? morale_craving_alcohol :
                                    morale_craving_diazepam;
    bool ret = false;
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::per, "suffer:addiction",
            "Addiction", -1 );
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::intel, "suffer:addiction",
            "Addiction", -1 );
    if( ccb::sim::random::ratio( u.world(),  in, to_turns<int>( 2_hours ) ) ) {
        u.mod_daily_health( -1, -in * 10 );
        ret = true;
    }
    if( ccb::sim::random::chance( u.world(),  20 ) &&
        ccb::sim::random::range( u.world(),  0, 20 ) < in && ( !u.in_sleep_state() || !recent_dream ) ) {
        const std::string msg_1 =
            is_alcohol ?
            ( u.in_sleep_state() ? "addict_alcohol_mild_asleep" : "addict_alcohol_mild_awake" ) :
            ( u.in_sleep_state() ? "addict_diazepam_mild_asleep" : "addict_diazepam_mild_awake" );
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg_1, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_type, -35, -10 * in );
        ret = true;
        if( u.in_sleep_state() ) {
            if( is_alcohol ) {
                last_alc_dream = calendar::now( u.world() );
            } else {
                last_dia_dream = calendar::now( u.world() );
            }
        }
    } else if( ccb::sim::random::range( u.world(),  8, 300 ) < in && ( !u.in_sleep_state() ||
               !recent_dream ) ) {
        const std::string msg_2 =
            is_alcohol ?
            ( u.in_sleep_state() ? "addict_alcohol_strong_asleep" : "addict_alcohol_strong_awake" ) :
            ( u.in_sleep_state() ? "addict_diazepam_strong_asleep" : "addict_diazepam_strong_awake" );
        u.add_msg_if_player( m_bad,
                             SNIPPET.random_from_category( msg_2, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_type, -35, -10 * in );
        u.add_effect( effect_shakes, 5_minutes );
        ret = true;
        if( u.in_sleep_state() ) {
            if( is_alcohol ) {
                last_alc_dream = calendar::now( u.world() );
            } else {
                last_dia_dream = calendar::now( u.world() );
            }
        }
    } else if( !u.has_effect( effect_hallu ) && ccb::sim::random::range( u.world(),  10, 1600 ) < in ) {
        u.add_effect( effect_hallu, 6_hours );
        ret = true;
    }
    return ret;
}

static bool crack_coke_add( Character &u, int in, int stim, bool is_crack )
{
    time_point &last_coke_dream = dream_timestamp( u, add_dream_cocaine_key );
    time_point &last_crack_dream = dream_timestamp( u, add_dream_crack_key );
    const bool recent_dream = ( is_crack &&
                                ( calendar::now( u.world() ) - last_crack_dream < 2_hours ) ) ||
                              ( !is_crack && ( calendar::now( u.world() ) - last_coke_dream < 2_hours ) );
    const std::string cur_msg =
        !is_crack ?
        ( u.in_sleep_state() ? "addict_coke_asleep" : "addict_coke_awake" ) :
        ( u.in_sleep_state() ? "addict_crack_asleep" : "addict_crack_awake" );
    const morale_type morale_type = !is_crack ? morale_craving_cocaine :
                                    morale_craving_crack;
    bool ret = false;
    auto run_addict_eff = [&ret, &morale_type, &last_crack_dream, &last_coke_dream]( Character & u,
    int in, bool is_crack, const std::string & snippet ) {
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( snippet, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_type, -20, -15 * in );
        ret = true;
        if( u.in_sleep_state() ) {
            if( is_crack ) {
                last_crack_dream = calendar::now( u.world() );
            } else {
                last_coke_dream = calendar::now( u.world() );
            }
        }
    };

    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::intel, "suffer:addiction",
            "Addiction", -1 );
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::per, "suffer:addiction",
            "Addiction", -1 );
    if( ccb::sim::random::chance( u.world(),  900 - 30 * in ) && ( !u.in_sleep_state() ||
            !recent_dream ) ) {
        run_addict_eff( u, in, is_crack, cur_msg );
    }
    if( dice( u.world(),  2, 80 ) <= in && ( !u.in_sleep_state() || !recent_dream ) ) {
        run_addict_eff( u, in, is_crack, cur_msg );
        if( stim > -150 ) {
            u.mod_stim( -3 );
        }
    }
    return ret;
}

/************** Builtin effects **************/

static bool nicotine_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            return false;
        }
    }
    time_point &last_dream = dream_timestamp( u, add_dream_nicotine_key );
    const int in = std::min( 20, add.intensity );
    const int current_stim = u.get_stim();
    if( ccb::sim::random::chance( u.world(),  2000 - 20 * in ) && ( !u.in_sleep_state() ||
                                      calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const bool strong = ccb::sim::random::range( u.world(),  0, 6 ) < in;
        const std::string msg =
            !strong ?
            ( u.in_sleep_state() ? "addict_nicotine_mild_asleep" : "addict_nicotine_mild_awake" ) :
            ( u.in_sleep_state() ? "addict_nicotine_strong_asleep" : "addict_nicotine_strong_awake" );
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_craving_nicotine, -15, -3 * in );
        if( ccb::sim::random::chance( u.world(),  800 - 50 * in ) ) {
            u.mod_sleepiness( 1 );
        }
        //Withdrawal only erodes a mild, non-overdose stimulant effect: it must
        //never fabricate depressant symptoms or ease an ongoing overdose.
        if( current_stim > 0 && current_stim <= 30 &&
            ccb::sim::random::chance( u.world(),  400 - 20 * in ) ) {
            u.mod_stim( -1 );
        }
        return true;
    }
    return false;
}

static bool cannabis_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            return false;
        }
    }
    time_point &last_dream = dream_timestamp( u, add_dream_cannabis_key );
    const int in = std::min( 20, add.intensity );

    bool ret = false;

    if( ccb::sim::random::ratio( u.world(),  in, 80 ) && ( !u.in_sleep_state() ||
                              calendar::now( u.world() ) - last_dream > 3_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const bool strong = ccb::sim::random::range( u.world(),  0, 14 ) < in;
        const std::string msg =
            !strong ?
            ( u.in_sleep_state() ? "addict_cannabis_mild_asleep" : "addict_cannabis_mild_awake" ) :
            ( u.in_sleep_state() ? "addict_cannabis_strong_asleep" : "addict_cannabis_strong_awake" );
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        if( !u.in_sleep_state() ) {
            // Deeper sensory dulling (tolerance) hits withdrawal cravings harder.
            const int sens_scale = 100 + std::max( 0, 100 - ccb::domains::character::get_sensitive( u ) );
            u.add_morale( morale_craving_cannabis, -5 * sens_scale / 100, -2 * in, 1_hours,
                          30_minutes, true );
        }

        ret = true;
    }

    if( ccb::sim::random::chance( u.world(),  90 - 3 * in ) ) {
        u.mod_sleepiness( -1 );
    }
    if( in > 5 && ccb::sim::random::chance( u.world(),  90 - in ) ) {
        u.add_effect( effect_nausea, ( in - 5 ) * 1_minutes );
    }
    return ret;
}

static bool alcohol_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            u.remove_effect( effect_shakes );
            return false;
        }
    }
    const int in = std::min( 20, add.intensity );
    return alcohol_diazepam_add( u, in, true );
}

static bool diazepam_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            u.remove_effect( effect_shakes );
            return false;
        }
    }
    const int in = std::min( 20, add.intensity );
    return alcohol_diazepam_add( u, in, false );
}

static bool opiate_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            u.remove_effect( effect_shakes );
            return false;
        }
    }
    time_point &last_dream = dream_timestamp( u, add_dream_opiate_key );
    const int in = std::min( 20, add.intensity );
    if( calendar::once_every( u.world(), time_duration::from_turns( 100 - in * 4 ) ) &&
        u.get_painkiller() > 20 - in ) {
        // Tolerance increases!
        u.mod_painkiller( -1 );
    }
    // No further effects if we're doped up.
    if( u.get_painkiller() >= add.intensity ) {
        add.sated = 0_turns;
        u.remove_effect( effect_shakes );
        return false;
    }
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::str, "suffer:addiction", "Addiction", -1 );
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::per, "suffer:addiction", "Addiction", -1 );
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::dex, "suffer:addiction", "Addiction", -1 );
    if( u.get_pain() < in * 2 ) {
        u.mod_pain( 1 );
    }
    if( ccb::sim::random::chance( u.world(),  1200 - 30 * in ) ) {
        u.mod_daily_health( -1, -in * 30 );
    }
    if( ccb::sim::random::chance( u.world(),  20 ) && dice( u.world(),  2, 20 ) < in &&
        ( !u.in_sleep_state() || calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const std::string msg =
            u.in_sleep_state() ? "addict_opiate_mild_asleep" : "addict_opiate_mild_awake";
        u.add_msg_if_player( m_bad,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_craving_opiate, -40, -10 * in );
        u.add_effect( effect_shakes, 2_minutes + in * 30_seconds );
    } else if( ccb::sim::random::chance( u.world(),  20 ) && dice( u.world(),  2, 30 ) < in &&
               ( !u.in_sleep_state() || calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const std::string msg =
            u.in_sleep_state() ? "addict_opiate_strong_asleep" : "addict_opiate_strong_awake";
        u.add_msg_if_player( m_bad,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_craving_opiate, -30, -10 * in );
    } else if( ccb::sim::random::chance( u.world(),  50 ) && dice( u.world(),  3, 50 ) < in ) {
        u.vomit();
    }
    return true;
}

static bool amphetamine_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            return false;
        }
    }
    time_point &last_dream = dream_timestamp( u, add_dream_amphetamine_key );
    const int in = std::min( 20, add.intensity );
    const int current_stim = u.get_stim();
    bool ret = false;
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::intel, "suffer:addiction", "Addiction", -1 );
    ccb::domains::character::add_stat_modifier( u,  ccb::sim::StatId::str, "suffer:addiction", "Addiction", -1 );
    if( current_stim > -100 && ccb::sim::random::ratio( u.world(),  in, 20 ) ) {
        u.mod_stim( -1 );
        ret = true;
    }
    if( ccb::sim::random::range( u.world(),  0, 150 ) <= in ) {
        u.mod_daily_health( -1, -in );
        ret = true;
    }
    if( dice( u.world(),  2, 100 ) < in && ( !u.in_sleep_state() ||
                                 calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const std::string msg =
            u.in_sleep_state() ? "addict_amphetamine_mild_asleep" : "addict_amphetamine_mild_awake";
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_craving_speed, -25, -20 * in );
        ret = true;
    } else if( ccb::sim::random::chance( u.world(),  10 ) && dice( u.world(),  2, 80 ) < in &&
               ( !u.in_sleep_state() || calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const std::string msg =
            u.in_sleep_state() ? "addict_amphetamine_strong_asleep" : "addict_amphetamine_strong_awake";
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.add_morale( morale_craving_speed, -25, -20 * in );
        u.add_effect( effect_shakes, in * 2_minutes );
        ret = true;
    } else if( ccb::sim::random::chance( u.world(),  50 ) && dice( u.world(),  2, 100 ) < in &&
               ( !u.in_sleep_state() || calendar::now( u.world() ) - last_dream > 2_hours ) ) {
        if( u.in_sleep_state() ) {
            last_dream = calendar::now( u.world() );
        }
        const std::string msg =
            u.in_sleep_state() ? "addict_amphetamine_paralysis_asleep" : "addict_amphetamine_paralysis_awake";
        u.add_msg_if_player( m_warning,
                             SNIPPET.random_from_category( msg, u.world() ).value_or( translation() ).translated() );
        u.mod_moves( -( u.in_sleep_state() ? 6000 : 300 ) );
        u.wake_up();
        ret = true;
    } else if( !u.has_effect( effect_hallu ) && ccb::sim::random::chance( u.world(),  20 ) &&
               8 + dice( u.world(),  2, 80 ) < in ) {
        u.add_effect( effect_hallu, 6_hours );
        ret = true;
    }
    return ret;
}

static bool cocaine_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            return false;
        }
    }
    const int in = std::min( 20, add.intensity );
    const int current_stim = u.get_stim();
    return crack_coke_add( u, in, current_stim, false );
}

static bool crack_effect( Character &u, addiction &add )
{
    // We shouldn't be able to get here if we have the effect, but bail if we have.
    for( const efftype_id &effect : add.type->get_satisfying_effects() ) {
        if( u.has_effect( effect ) ) {
            add.sated = add.type->get_default_sated();
            return false;
        }
    }
    const int in = std::min( 20, add.intensity );
    const int current_stim = u.get_stim();
    return crack_coke_add( u, in, current_stim, true );
}

/*********************************************/

static const std::map<std::string, std::function<bool( Character &, addiction & )>> builtin_map {
    {"cannabis_effect",    ::cannabis_effect},
    {"nicotine_effect",    ::nicotine_effect},
    {"alcohol_effect",     ::alcohol_effect},
    {"diazepam_effect",    ::diazepam_effect},
    {"opiate_effect",      ::opiate_effect},
    {"amphetamine_effect", ::amphetamine_effect},
    {"cocaine_effect",     ::cocaine_effect},
    {"crack_effect",       ::crack_effect}
};

bool addiction::run_effect( Character &u )
{
    if( const std::optional<bool> lua_result =
            ccb::sim::scripting::active_domain_script_port( u.world() )
            .invoke_addiction_type_handler(
                type.str(), u, intensity, to_turns<std::int64_t>( sated ) ) ) {
        return *lua_result;
    }
    bool ret = false;
    auto iter = builtin_map.find( type->get_builtin() );
    if( iter != builtin_map.end() ) {
        ret = iter->second.operator()( u, *this );
    } else {
        debugmsg( "invalid builtin \"%s\" for addiction_type \"%s\"", type->get_builtin(), type.c_str() );
    }
    return ret;
}

void add_type::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", _name );
    mandatory( jo, was_loaded, "type_name", _type_name );
    mandatory( jo, was_loaded, "description", _desc );
    optional( jo, false, "satisfying_effects", _satisfying_effects );
    optional( jo, false, "sated", _sated, 2_hours );
    optional( jo, was_loaded, "craving_morale", _craving_morale, morale_type::NULL_ID() );
    optional( jo, was_loaded, "effect_on_condition", _effect );
    optional( jo, was_loaded, "builtin", _builtin );
}

void add_type::check_add_types()
{
    for( const add_type &add : add_type::get_all() ) {
        if( add._lua_policy ) {
            continue;
        }
        if( add._builtin.empty() ) {
            debugmsg( "addiction_type \"%s\" must define a builtin or Lua addiction handler.",
                      add.id.c_str() );
        }
        if( !add._builtin.empty() && builtin_map.find( add._builtin ) == builtin_map.end() ) {
            debugmsg( "invalid builtin \"%s\" for addiction_type \"%s\"", add._builtin, add.id.c_str() );
        }
    }
}

std::string add_type_legacy_conv( std::string const &v )
{
    if( v == "CAFFEINE" ) {
        return "caffeine";
    } else if( v == "ALCOHOL" ) {
        return "alcohol";
    } else if( v == "SLEEP" ) {
        return "sleeping pill";
    } else if( v == "PKILLER" ) {
        return "opiate";
    } else if( v == "SPEED" ) {
        return "amphetamine";
    } else if( v == "CIG" ) {
        return "nicotine";
    } else if( v == "COKE" ) {
        return "cocaine";
    } else if( v == "CRACK" ) {
        return "crack";
    } else if( v == "MUTAGEN" ) {
        return "mutagen";
    } else if( v == "DIAZEPAM" ) {
        return "diazepam";
    } else if( v == "MARLOSS_R" ) {
        return "marloss_r";
    } else if( v == "MARLOSS_B" ) {
        return "marloss_b";
    } else if( v == "MARLOSS_Y" ) {
        return "marloss_y";
    }
    return {};
}
