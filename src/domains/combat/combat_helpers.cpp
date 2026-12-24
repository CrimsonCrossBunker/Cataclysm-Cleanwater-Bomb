#define MP_ENABLED
#include "combat_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/output_text.h"
#include "domains/map/point.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );

static const efftype_id effect_natural_stance( "natural_stance" );

static const skill_id skill_swimming( "swimming" );

static const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );
static const trait_id trait_DEFT( "DEFT" );

namespace ccb::internal::combat_split
{

std::array<std::pair<damage_type_id, proficiency_id>, 3> mounted_damage_proficiencies()
{
    const riding_config &config = get_riding_config();
    return {{
            { damage_bash, config.mounted_bashing_proficiency },
            { damage_cut, config.mounted_cutting_proficiency },
            { damage_stab, config.mounted_piercing_proficiency }
        }};
}

double mounted_damage_total( const item &weapon )
{
    double total = 0.0;
    for( const auto &[damage_type, proficiency] : mounted_damage_proficiencies() ) {
        total += std::max( 0, ccb::domains::items::damage_melee( weapon,  damage_type ) );
    }
    if( weapon.is_null() ) {
        total = std::max( total, 1.0 );
    }
    return total;
}

double learned_mounted_damage_fraction( const Character &character, const item &weapon )
{
    const double total = mounted_damage_total( weapon );
    if( total <= 0.0 ) {
        return 0.0;
    }

    double learned_damage = 0.0;
    for( const auto &[damage_type, proficiency] : mounted_damage_proficiencies() ) {
        double amount = std::max( 0, ccb::domains::items::damage_melee( weapon,  damage_type ) );
        if( weapon.is_null() && damage_type == damage_bash ) {
            amount = std::max( amount, 1.0 );
        }
        if( character.has_proficiency( proficiency ) ) {
            learned_damage += amount;
        }
    }
    return learned_damage / total;
}

void practice_mounted_melee( Character &character, const item &weapon )
{
    if( !character.is_mounted() ||
        ccb::domains::character::get_steed_type( character ) != steed_type::ANIMAL ) {
        return;
    }

    const riding_config &config = get_riding_config();
    character.practice( skill_swimming, config.melee_practice );
    const time_duration base_practice = time_duration::from_seconds(
                                            config.proficiency_practice_seconds );
    character.practice_proficiency( config.mounted_combat_proficiency, base_practice );
    if( !character.has_proficiency( config.mounted_combat_proficiency ) ) {
        return;
    }

    const double total = mounted_damage_total( weapon );
    if( total <= 0.0 ) {
        return;
    }
    for( const auto &[damage_type, proficiency] : mounted_damage_proficiencies() ) {
        double amount = std::max( 0, ccb::domains::items::damage_melee( weapon,  damage_type ) );
        if( weapon.is_null() && damage_type == damage_bash ) {
            amount = std::max( amount, 1.0 );
        }
        if( amount <= 0.0 ) {
            continue;
        }
        const int seconds = std::max( 1, static_cast<int>( std::round(
                                          config.proficiency_practice_seconds * amount / total ) ) );
        character.practice_proficiency( proficiency, time_duration::from_seconds( seconds ) );
    }
}

int stumble( Character &u, const item_location &weap )
{
    if( !weap || u.has_trait( trait_DEFT ) ) {
        return 0;
    }
    item cur_weap = weap ? *weap : null_item_reference();
    units::mass str_mod = ccb::domains::character::get_arm_str( u ) * 10_gram;
    // Ceph and Slime mutants still need good posture to prevent stumbling
    if( u.is_on_ground() ) {
        str_mod /= 4;
        // but quadrupeds fight naturally on all fours
    } else if( u.is_crouching() && ( !u.has_effect( effect_natural_stance ) && !u.unarmed_attack() ) ) {
        str_mod /= 2;
    }

    // Examples:
    // 10 str with a hatchet: 4 + 8 = 12
    // 5 str with a battle axe: 26 + 49 = 75
    // Fist: 0

    /** @EFFECT_STR reduces chance of stumbling with heavier weapons */
    return ( weap->volume() / 125_ml ) +
           ( weap->weight() / ( str_mod + 13.0_gram ) );
}

std::string melee_message( const ma_technique &tec, Character &p,
                           const dealt_damage_instance &ddi )
{
    // Those could be extracted to a json

    // Three last values are for low damage
    static const std::array<std::string, 6> player_stab = {{
            translate_marker( "You impale %s" ),
            translate_marker( "You gouge %s" ),
            translate_marker( "You run %s through" ),
            translate_marker( "You puncture %s" ),
            translate_marker( "You pierce %s" ),
            translate_marker( "You poke %s" )
        }
    };
    static const std::array<std::string, 6> npc_stab = {{
            translate_marker( "<npcname> impales %s" ),
            translate_marker( "<npcname> gouges %s" ),
            translate_marker( "<npcname> runs %s through" ),
            translate_marker( "<npcname> punctures %s" ),
            translate_marker( "<npcname> pierces %s" ),
            translate_marker( "<npcname> pokes %s" )
        }
    };
    // First 5 are for high damage, next 2 for medium, then for low and then for v. low
    static const std::array<std::string, 9> player_cut = {{
            translate_marker( "You gut %s" ),
            translate_marker( "You chop %s" ),
            translate_marker( "You slash %s" ),
            translate_marker( "You mutilate %s" ),
            translate_marker( "You maim %s" ),
            translate_marker( "You stab %s" ),
            translate_marker( "You slice %s" ),
            translate_marker( "You cut %s" ),
            translate_marker( "You nick %s" )
        }
    };
    static const std::array<std::string, 9> npc_cut = {{
            translate_marker( "<npcname> guts %s" ),
            translate_marker( "<npcname> chops %s" ),
            translate_marker( "<npcname> slashes %s" ),
            translate_marker( "<npcname> mutilates %s" ),
            translate_marker( "<npcname> maims %s" ),
            translate_marker( "<npcname> stabs %s" ),
            translate_marker( "<npcname> slices %s" ),
            translate_marker( "<npcname> cuts %s" ),
            translate_marker( "<npcname> nicks %s" )
        }
    };

    // Three last values are for low damage
    static const std::array<std::string, 6> player_bash = {{
            translate_marker( "You clobber %s" ),
            translate_marker( "You smash %s" ),
            translate_marker( "You thrash %s" ),
            translate_marker( "You batter %s" ),
            translate_marker( "You whack %s" ),
            translate_marker( "You hit %s" )
        }
    };
    static const std::array<std::string, 6> npc_bash = {{
            translate_marker( "<npcname> clobbers %s" ),
            translate_marker( "<npcname> smashes %s" ),
            translate_marker( "<npcname> thrashes %s" ),
            translate_marker( "<npcname> batters %s" ),
            translate_marker( "<npcname> whacks %s" ),
            translate_marker( "<npcname> hits %s" )
        }
    };

    int total_dam = 0;
    std::pair<damage_type_id, int> dominant_type = { damage_bash, 0 };
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.melee_only ) {
            int dmg = ddi.type_damage( dt.id );
            total_dam += dmg;
            if( dominant_type.second < dmg ) {
                dominant_type = { dt.id, dmg };
            }
        }
    }

    if( tec.id != tec_none ) {
        std::string message;
        if( !( p.world() != nullptr &&
               p.world()->controls() != nullptr ? p.world()->controls()->controlled( p ) :
               p.has_native_player_control() ) ) {
            message = tec.npc_message.translated();
        } else {
            message = tec.avatar_message.translated();
        }
        if( !message.empty() ) {
            return message;
        }
    }

    const bool npc = !( p.world() != nullptr &&
                        p.world()->controls() != nullptr ? p.world()->controls()->controlled( p ) :
                        p.has_native_player_control() );

    // Cutting has more messages and so needs different handling
    const bool cutting = dominant_type.first == damage_cut;
    size_t index;
    if( total_dam > 30 ) {
        index = cutting ? ccb::sim::random::range( p.world(),  0, 4 ) : ccb::sim::random::range( p.world(),
                0, 2 );
    } else if( total_dam > 20 ) {
        index = cutting ? ccb::sim::random::range( p.world(),  5, 6 ) : 3;
    } else if( total_dam > 10 ) {
        index = cutting ? 7 : 4;
    } else {
        index = cutting ? 8 : 5;
    }

    std::string message;
    // FIXME: Hardcoded damage type messages
    if( dominant_type.first == damage_stab ) {
        message = npc ? _( npc_stab[index] ) : _( player_stab[index] );
    } else if( dominant_type.first == damage_cut ) {
        message = npc ? _( npc_cut[index] ) : _( player_cut[index] );
    } else if( dominant_type.first == damage_bash ) {
        message = npc ? _( npc_bash[index] ) : _( player_bash[index] );
    } else {
        message = npc ? _( "<npcname> hits %s" ) : _( "You hit %s" );
    }
    if( ddi.wp_hit.empty() ) {
        return message;
    } else {
        //~ %1$s: "Somone hit something", %2$s: the weakpoint that was hit
        return string_format( _( "%1$s in %2$s" ), message, ddi.wp_hit );
    }

    return _( "The bugs attack %s" );
}

void player_hit_message( Character *attacker, const std::string &message,
                         Creature &t, int dam, bool crit, bool technique, const std::string &wp_hit )
{
    map &here = target_map( attacker != nullptr ? *attacker : t );
    const tripoint_bub_ms pos = attacker->pos_bub( here );
    const tripoint_bub_ms t_pos = t.pos_bub( here );

    std::string msg;
    game_message_type msgtype = m_good;
    std::string sSCTmod;
    game_message_type gmtSCTcolor = m_good;

    Character *const player_character = here.world() != nullptr ? here.world()->primary_character() :
                                        nullptr;
    if( dam <= 0 ) {
        if( !( attacker->world() != nullptr &&
               attacker->world()->controls() != nullptr ? attacker->world()->controls()->controlled(
                   *attacker ) : attacker->has_native_player_control() ) ) {
            //~ NPC hits something but does no damage
            msg = string_format( _( "%s but does no damage." ), message );
        } else {
            //~ someone hits something but do no damage
            msg = string_format( _( "%s but do no damage." ), message );
        }
        msgtype = m_neutral;
    } else if( crit ) {
        //Player won't see exact numbers of damage dealt by NPC unless player has DEBUG_NIGHTVISION trait
        if( !( attacker->world() != nullptr &&
               attacker->world()->controls() != nullptr ? attacker->world()->controls()->controlled(
                   *attacker ) : attacker->has_native_player_control() ) &&
            ( player_character == nullptr || !player_character->has_trait( trait_DEBUG_NIGHTVISION ) ) ) {
            //~ NPC hits something (critical)
            msg = string_format( _( "%s.  Critical!" ), message );
        } else if( technique && !wp_hit.empty() ) {
            //~ %1$s: "someone hits something", %2$d: damage dealt, %3$s: the weakpoint hit
            msg = string_format( _( "%1$s for %2$d damage, and hit it in %3$s.  Critical!" ), message, dam,
                                 wp_hit );
        } else {
            //~ someone hits something for %d damage (critical)
            msg = string_format( _( "%s for %d damage.  Critical!" ), message, dam );
        }
        sSCTmod = _( "Critical!" );
        gmtSCTcolor = m_critical;
    } else {
        if( !( attacker->world() != nullptr &&
               attacker->world()->controls() != nullptr ? attacker->world()->controls()->controlled(
                   *attacker ) : attacker->has_native_player_control() ) &&
            ( player_character == nullptr || !player_character->has_trait( trait_DEBUG_NIGHTVISION ) ) ) {
            //~ NPC hits something
            msg = string_format( _( "%s." ), message );
        } else if( technique && !wp_hit.empty() ) {
            //~ %1$s: "someone hits something", %2$d: damage dealt, %3$s: the weakpoint hit
            msg = string_format( _( "%1$s for %2$d damage, and hit it in %3$s." ), message, dam, wp_hit );
        } else {
            //~ someone hits something for %d damage
            msg = string_format( _( "%s for %d damage." ), message, dam );
        }
    }

    if( dam > 0 && &*attacker == player_character ) {
        //player hits monster melee
        SCT.add( t_pos.xy().raw(),
                 direction_from( point::zero, point( t_pos.x() - pos.x(), t_pos.y() - pos.y() ) ),
                 get_hp_bar( dam, t.get_hp_max(), true ).first, m_good,
                 sSCTmod, gmtSCTcolor );

        if( t.get_hp() > 0 ) {
            SCT.add( t_pos.xy().raw(),
                     direction_from( point::zero, point( t_pos.x() - pos.x(), t_pos.y() - pos.y() ) ),
                     get_hp_bar( t.get_hp(), t.get_hp_max(), true ).first, m_good,
                     //~ "hit points", used in scrolling combat text
                     _( "HP" ), m_neutral,
                     "hp" );
        } else {
            SCT.removeCreatureHP();
        }
    }

    // same message is used for player and npc,
    // just using this for the <npcname> substitution.
    attacker->add_msg_player_or_npc( msgtype, msg, msg, t.disp_name() );
}

// Whether player character knows creature's position and can roughly track it with the aim cursor
bool pl_sees( const Creature &cr )
{
    const map &here = target_map( cr );

    const Character *const u = here.world() != nullptr ? here.world()->primary_character() : nullptr;
    return u != nullptr && ( u->sees( here, cr ) ||
                             ccb::domains::character::sees_with_specials( *u, cr ) );
}

// Whether player character knows vehicle's position and can roughly track it with the aim cursor
bool pl_sees( const optional_vpart_position &ovp )
{
    const Character *const u = ( ovp && ovp->vehicle().world() != nullptr ) ?
                               ovp->vehicle().world()->primary_character() : nullptr;
    if( u == nullptr ) {
        return false;
    }
    const map &here = target_map( *u );

    return u->sees( here, ovp.value().pos_bub( here ) );
}

aim_type get_default_aim_type()
{
    // dummy aim type for unaimed shots
    return { _( "Immediate" ), "", "", false, static_cast<int>( MAX_RECOIL ) };
}

bool has_vehicle_control( Character &player_character )
{
    map &here = target_map( player_character );

    if( player_character.is_dead_state() ) {
        return false;
    }
    const optional_vpart_position vp = here.veh_at( player_character.pos_bub() );
    if( vp && vp->vehicle().player_in_control( here, player_character ) ) {
        return true;
    }
    return player_character.world() != nullptr &&
           ccb::domains::game::remoteveh( *player_character.world() ) != nullptr;
}

bool is_host_ui_action( action_id act )
{
#ifdef MP_ENABLED
    // Actions the host may take while locked (moves <= 0, waiting for client).
    static const std::set<action_id> host_ui_actions = {
        ACTION_ZOOM_IN, ACTION_ZOOM_OUT,
        ACTION_MAP, ACTION_LIST_ITEMS,
        ACTION_INVENTORY, ACTION_COMPARE, ACTION_ORGANIZE,
        ACTION_LOOK,
        ACTION_HELP, ACTION_MESSAGES,
        ACTION_PL_INFO, ACTION_MORALE,
        ACTION_FACTIONS, ACTION_MISSIONS, ACTION_MEDICAL,
        ACTION_MUTATIONS, ACTION_BIONICS,
        ACTION_DIARY,
        ACTION_PICKUP, ACTION_PICKUP_ALL, ACTION_LOOT,
        ACTION_CRAFT, ACTION_RECRAFT, ACTION_LONGCRAFT,
        ACTION_DISASSEMBLE,
        ACTION_BUTCHER,
        ACTION_TOGGLE_RUN, ACTION_TOGGLE_CROUCH, ACTION_TOGGLE_PRONE,
        ACTION_CYCLE_MOVE, ACTION_CYCLE_MOVE_REVERSE,
        ACTION_OPTIONS, ACTION_TOGGLE_PANEL_ADM,
        ACTION_AUTOPICKUP, ACTION_AUTONOTES,
        ACTION_SAFEMODE, ACTION_DISTRACTION_MANAGER,
        ACTION_TOGGLE_SAFEMODE, ACTION_TOGGLE_AUTOSAFE,
        ACTION_IGNORE_ENEMY, ACTION_WHITELIST_ENEMY,
        ACTION_COLOR, ACTION_WORLD_MODS,
        ACTION_QUICKSAVE, ACTION_SAVE,
        ACTION_KEYBINDINGS,
        ACTION_MAIN_MENU,
        ACTION_EXPORT_BUG_REPORT_ARCHIVE,
        ACTION_MANAGE_ANDROID_EXTRA_BUTTONS,
        ACTION_COOP_CHAT,
        ACTION_COOP_SESSION,
    };
    return host_ui_actions.count( act ) > 0;
#else
    ( void )act;
    return false;
#endif
}

const std::map<action_id, std::string> &actions_disabled_in_shell()
{
    static const std::map<action_id, std::string> disabled = {
        { ACTION_OPEN,               _( "You can't open things while you're in your shell." ) },
        { ACTION_CLOSE,              _( "You can't close things while you're in your shell." ) },
        { ACTION_SMASH,              _( "You can't smash things while you're in your shell." ) },
        { ACTION_EXAMINE,            _( "You can't examine your surroundings while you're in your shell." ) },
        { ACTION_EXAMINE_AND_PICKUP, _( "You can't examine your surroundings while you're in your shell." ) },
        { ACTION_ADVANCEDINV,        _( "You can't move mass quantities while you're in your shell." ) },
        { ACTION_PICKUP,             _( "You can't pick anything up while you're in your shell." ) },
        { ACTION_PICKUP_ALL,         _( "You can't pick anything up while you're in your shell." ) },
        { ACTION_GRAB,               _( "You can't grab things while you're in your shell." ) },
        { ACTION_HAUL,               _( "You can't haul things while you're in your shell." ) },
        { ACTION_HAUL_TOGGLE,        _( "You can't haul things while you're in your shell." ) },
        { ACTION_BUTCHER,            _( "You can't butcher while you're in your shell." ) },
        { ACTION_PEEK,               _( "You can't peek around corners while you're in your shell." ) },
        { ACTION_DROP,               _( "You can't drop things while you're in your shell." ) },
        { ACTION_CRAFT,              _( "You can't craft while you're in your shell." ) },
        { ACTION_RECRAFT,            _( "You can't craft while you're in your shell." ) },
        { ACTION_LONGCRAFT,          _( "You can't craft while you're in your shell." ) },
        { ACTION_DISASSEMBLE,        _( "You can't disassemble while you're in your shell." ) },
        { ACTION_CONSTRUCT,          _( "You can't construct while you're in your shell." ) },
        { ACTION_CONTROL_VEHICLE,    _( "You can't operate a vehicle while you're in your shell." ) },
        { ACTION_VEHICLE_TURNING_ASSIST, _( "You can't operate a vehicle while you're in your shell." ) },
    };
    return disabled;
}

const std::set<action_id> &actions_disabled_in_incorporeal()
{
    static const std::set<action_id> disabled {
        ACTION_OPEN,
        ACTION_CLOSE,
        ACTION_SMASH,
        ACTION_ADVANCEDINV,
        ACTION_PICKUP,
        ACTION_PICKUP_ALL,
        ACTION_DROP,
        ACTION_DIR_DROP,
        ACTION_GRAB,
        ACTION_HAUL,
        ACTION_HAUL_TOGGLE,
        ACTION_BUTCHER,
        ACTION_CRAFT,
        ACTION_RECRAFT,
        ACTION_LONGCRAFT,
        ACTION_DISASSEMBLE,
        ACTION_CONSTRUCT,
        ACTION_CONTROL_VEHICLE,
        ACTION_VEHICLE_TURNING_ASSIST,
    };
    return disabled;
}

const std::map<action_id, std::string> &actions_disabled_in_handless_temporary_shapeshift()
{
    static const std::map<action_id, std::string> disabled = {
        { ACTION_OPEN,               _( "You can't open things while shapeshifted." ) },
        { ACTION_CLOSE,              _( "You can't close things while shapeshifted." ) },
        { ACTION_ADVANCEDINV,        _( "You can't move mass quantities while shapeshifted." ) },
        { ACTION_PICKUP,             _( "You can't pick anything up while shapeshifted." ) },
        { ACTION_PICKUP_ALL,         _( "You can't pick anything up while shapeshifted." ) },
        { ACTION_GRAB,               _( "You can't grab things while shapeshifted." ) },
        { ACTION_HAUL,               _( "You can't haul things while shapeshifted." ) },
        { ACTION_HAUL_TOGGLE,        _( "You can't haul things while shapeshifted." ) },
        { ACTION_BUTCHER,            _( "You can't butcher while shapeshifted." ) },
        { ACTION_DROP,               _( "You can't drop things while shapeshifted." ) },
        { ACTION_DIR_DROP,           _( "You can't drop things while shapeshifted." ) },
        { ACTION_CRAFT,              _( "You can't craft while shapeshifted." ) },
        { ACTION_RECRAFT,            _( "You can't craft while shapeshifted." ) },
        { ACTION_LONGCRAFT,          _( "You can't craft while shapeshifted." ) },
        { ACTION_DISASSEMBLE,        _( "You can't disassemble while shapeshifted." ) },
        { ACTION_CONSTRUCT,          _( "You can't construct while shapeshifted." ) },
        { ACTION_CONTROL_VEHICLE,    _( "You can't operate a vehicle while shapeshifted." ) },
        { ACTION_VEHICLE_TURNING_ASSIST, _( "You can't operate a vehicle while shapeshifted." ) },
    };
    return disabled;
}

const std::map<action_id, std::string> &actions_disabled_mounted()
{
    static const std::map<action_id, std::string> disabled = {
        { ACTION_DISASSEMBLE,        _( "You can't disassemble items while you're riding." ) },
        { ACTION_CONSTRUCT,          _( "You can't construct while you're riding." ) },
        { ACTION_OPEN,               _( "You can't open things while you're riding." ) },
        { ACTION_ADVANCEDINV,        _( "You can't move mass quantities while you're riding." ) },
        { ACTION_PICKUP,             _( "You can't pick anything up while you're riding." ) },
        { ACTION_PICKUP_ALL,         _( "You can't pick anything up while you're riding." ) },
        { ACTION_GRAB,               _( "You can't grab things while you're riding." ) },
        { ACTION_HAUL,               _( "You can't haul things while you're riding." ) },
        { ACTION_HAUL_TOGGLE,        _( "You can't haul things while you're riding." ) },
        { ACTION_BUTCHER,            _( "You can't butcher while you're riding." ) },
        { ACTION_PEEK,               _( "You can't peek around corners while you're riding." ) },
        { ACTION_CRAFT,              _( "You can't craft while you're riding." ) },
        { ACTION_RECRAFT,            _( "You can't craft while you're riding." ) },
        { ACTION_LONGCRAFT,          _( "You can't craft while you're riding." ) },
    };
    return disabled;
}

const std::vector<action_id> &actions_move_mode()
{
    static const std::vector<action_id> modes = {
        ACTION_CYCLE_MOVE,
        ACTION_CYCLE_MOVE_REVERSE,
        ACTION_RESET_MOVE,
        ACTION_TOGGLE_RUN,
        ACTION_TOGGLE_CROUCH,
        ACTION_TOGGLE_PRONE,
        ACTION_OPEN_MOVEMENT,
    };
    return modes;
}

} // namespace ccb::internal::combat_split
