#include <coordinates.h>
#include <cstdint>
#include <input_enums.h>
#include <item_disposition.h>
#include <item_uid.h>
#include <memory_fast.h>
#include <monster_uid.h>
#include <mp_peek.h>
#include <player_activity.h>
#include <safe_reference.h>
#include <translation.h>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar_action.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "body_part_set.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "character_action_guard.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "distraction_manager.h"
#include "domains/game/world_ops.h"
#include "domains/movement/movement_system.h"
#include "effect.h"
#include "enums.h"
#include "event_bus.h"
#include "flag.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gun_mode.h"
#include "gunmod_ui.h"
#include "inventory.h"
#include "item_consumption.h"
#include "item_healing.h"
#include "item_location.h"
#include "item_pocket.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "messages.h"
#include "monster.h"
#include "mounted_charge.h"
#include "move_mode.h"
#include "mp_client_conn.h"
#include "mp_gamestate.h"
#include "mp_inventory_activity.h"
#include "mp_melee.h"
#include "mp_throw.h"
#include "mp_unload.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "ret_val.h"
#include "rng.h"
#include "sling.h"
#include "sounds.h"
#include "string_formatter.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "type_id.h"
#include "domains/character/world_ui_session.h"
#include "veh_type.h"
#include "vehicle_turret_control.h"
#include "vehicle_uid.h"
#include "vpart_position.h"
#include "walking.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"

static const efftype_id effect_amigara( "amigara" );
static const efftype_id effect_berserk( "berserk" );
static const efftype_id effect_bile_irritant( "bile_irritant" );
static const efftype_id effect_glowing( "glowing" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_quadruped_full( "quadruped_full" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_winded( "winded" );

static const furn_str_id furn_f_safe_c( "f_safe_c" );

static const itype_id itype_swim_fins( "swim_fins" );

static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_FLOTATION( "FLOTATION" );
static const json_character_flag json_flag_ITEM_WATERPROOFING( "ITEM_WATERPROOFING" );
static const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );

static const move_mode_id move_mode_prone( "prone" );

static const skill_id skill_swimming( "swimming" );

static const ter_str_id ter_t_door_bar_locked( "t_door_bar_locked" );
static const ter_str_id ter_t_door_locked( "t_door_locked" );
static const ter_str_id ter_t_door_locked_alarm( "t_door_locked_alarm" );
static const ter_str_id ter_t_door_locked_interior( "t_door_locked_interior" );
static const ter_str_id ter_t_door_locked_peep( "t_door_locked_peep" );
static const ter_str_id ter_t_fault( "t_fault" );

static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

#define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "

bool avatar_action::confirm_non_hostile_melee_attack( Character &you, const monster &critter )
{
    if( you.world() == nullptr || !you.world()->distractions().distraction_non_hostile_melee ||
        critter.attitude_to( you ) == Creature::Attitude::HOSTILE ) {
        return true;
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            you.world(),
        ccb::protocol::ChoiceSpec::confirm(
            "melee::non_hostile",
            string_format( _( "Really attack the %s?" ), critter.name() ) ) );
    return ans != nullptr && ans->confirmed && !ans->cancelled;
}

bool avatar_action::move( Character &you, map &m, const tripoint_rel_ms &d )
{
    return move( you, m, d, nullptr );
}

bool avatar_action::move( Character &you, map &m, const tripoint_rel_ms &d,
                          const walk_move_choices *choices )
{
    return ccb::domains::movement::default_movement_system().execute_avatar_step(
               you, m, d, choices );
}

void avatar_action::swim( map &m, Character &you, const tripoint_bub_ms &p )
{
    swim( m, you, p, nullptr );
}

void avatar_action::swim( map &m, Character &you, const tripoint_bub_ms &p,
                          const walk_move_choices *choices )
{
    const character_action_guard lifetime( you );
    if( !lifetime || !m.inbounds( p ) ) {
        return;
    }
    const tripoint_abs_ms origin = you.pos_abs();
    const auto at_origin = [&]() {
        return lifetime && you.pos_abs() == origin;
    };
    if( const Creature *occupant = ( m.world() != nullptr && m.world()->creatures() != nullptr ) ?
                                   m.world()->creatures()->creature_at( p ) : nullptr ) {
        if( occupant != &you ) {
            return;
        }
    }

    if( !m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, p ) ) {
        dbg( D_ERROR ) << "game:plswim: Tried to swim in "
                       << m.tername( p ) << "!";
        debugmsg( "Tried to swim in %s!", m.tername( p ) );
        return;
    }
    if( you.has_effect( effect_onfire ) ) {
        you.add_msg_if_player( _( "The water puts out the flames!" ) );
        you.remove_effect( effect_onfire );
        if( you.is_mounted() ) {
            monster *mon = you.body_state().mounted_creature.get();
            if( mon->has_effect( effect_onfire ) ) {
                mon->remove_effect( effect_onfire );
            }
        }
    }
    if( you.has_effect( effect_glowing ) ) {
        you.add_msg_if_player( _( "The water washes off the glowing goo!" ) );
        you.remove_effect( effect_glowing );
    }
    if( you.has_effect( effect_bile_irritant ) ) {
        you.add_msg_if_player( _( "The water washes off the acidic bile!" ) );
        you.remove_effect( effect_bile_irritant );
    }

    if( !at_origin() ) {
        return;
    }
    if( you.world() != nullptr ) {
        ccb::domains::game::water_affect_items( *you.world(), you );
    }
    if( !at_origin() ) {
        return;
    }

    int movecost = ccb::domains::character::swim_speed( you );
    you.practice( skill_swimming, you.is_underwater() ? 2 : 1 );
    if( !at_origin() ) {
        return;
    }
    if( ( movecost >= 500 || you.has_effect( effect_winded ) ) &&
        !you.has_flag( json_flag_WATERWALKING ) && !you.worn_with_flag( json_flag_FLOTATION ) ) {
        if( !you.is_underwater() &&
            !( ccb::domains::character::shoe_type_count( you,  itype_swim_fins ) == 2 ||
               ( ccb::domains::character::shoe_type_count( you,  itype_swim_fins ) == 1 &&
                 ccb::sim::random::chance( you.world(),  2 ) ) ) ) {
            you.add_msg_if_player( m_bad, _( "You sink like a rock!" ) );
            ccb::domains::character::set_underwater( you,  true );
        }
    }
    if( you.metabolism().oxygen <= 5 && you.is_underwater() ) {
        if( movecost < 500 ) {
            you.add_msg_if_player( m_warning, _( "You need to breathe!  (%s to surface.)" ),
                                   press_x( ACTION_MOVE_UP ) );
        } else {
            you.add_msg_if_player( m_warning,
                                   _( "You need to breathe but you can't swim!  Get to dry land, quick!" ) );
        }
    }
    const tripoint_bub_ms you_pos = you.pos_bub( m );
    bool diagonal = p.x() != you_pos.x() && p.y() != you_pos.y();
    if( you.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( m,  you.pos_bub() );
    }
    if( you.is_mounted() && m.veh_at( you.pos_bub() ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        you.add_msg_if_player( m_warning, _( "You cannot board a vehicle while mounted." ) );
        return;
    }
    if( const auto vp = m.veh_at( p ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        if( choices && vp->vehicle().has_owner() && !vp->vehicle().is_owned_by( you ) &&
            !choices->permits_theft( vp->vehicle() ) ) {
            return;
        }
        if( !vp->vehicle().handle_potential_theft( you, false,
                !choices && you.world() != nullptr && you.world()->primary_character() == &you ) ||
            !at_origin() ) {
            return;
        }
    }
    if( !at_origin() ) {
        return;
    }
    tripoint_abs_ms old_abs_pos = you.pos_abs();
    you.setpos( m, p );
    if( !lifetime ) {
        return;
    }
    if( you.world() != nullptr && you.world()->primary_character() == &you ) {
        ccb::domains::game::update_map( *you.world(), you );
    }
    cata_event_dispatch::character_moves( old_abs_pos, you, m );
    if( !lifetime ) {
        return;
    }

    if( m.veh_at( you.pos_bub() ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( m,  you.pos_bub(), &you );
    }
    you.mod_moves( -( ( movecost > 200 ? 200 : movecost ) * ( trigdist && diagonal ? M_SQRT2 : 1 ) ) );
    you.inventory_state().inv->rust_iron_items( you );

    if( !you.is_mounted() ) {
        ccb::domains::character::burn_move_stamina( you,  movecost );
    }

    body_part_set flags;
    if( !you.is_underwater() ) {
        flags = you.get_drenching_body_parts( false, true, true );
    } else {
        flags = you.get_drenching_body_parts();
    }

    ccb::domains::character::drench( you,  100, flags, false );
}

static std::string multi_projectile_count_description( const int hit_count )
{
    // Building a phrase to summarize the fragment effects.
    // Target, Number of impacts, total amount of damage, proportion of deflected fragments.
    const std::map<int, std::string> impact_count_descriptions = {
        { 1, _( "a" ) }, { 2, _( "several" ) }, { 5, _( "many" ) },
        { 20, _( "a large number of" ) }, { 100, _( "a huge number of" ) },
        { INT_MAX, _( "an immense number of" ) }
    };
    return std::find_if(
               impact_count_descriptions.begin(), impact_count_descriptions.end(),
    [hit_count]( const std::pair<int, std::string> &desc ) {
        return desc.first >= hit_count;
    } )->second;
}

void Character::report_multi_projectile_hit( const int count, const std::string &proj_name,
        const std::string &dam_desc ) const
{
    if( mind_.player_session == nullptr ) {
        return;
    }
    const std::string impact_count = multi_projectile_count_description( count );
    //~ Phrase describing getting hit by multiple projectiles, i.e. "You are hit by many bomb fragments, dealing 50 damage."
    ccb::sim::messages::push( world(),  _( "You are hit by %s %s, %s." ), impact_count, proj_name,
                              dam_desc );
}

void npc::report_multi_projectile_hit( const int count, const std::string &proj_name,
                                       const std::string &dam_desc ) const
{
    const std::string impact_count = multi_projectile_count_description( count );
    //~ Phrase describing getting hit by multiple projectiles, i.e. "Fred Johnson is hit by many bomb fragments, dealing 50 damage."
    add_msg_if_npc( _( "<npcname> is hit by %s %s, %s." ), impact_count, proj_name, dam_desc );
}

void monster::report_multi_projectile_hit( const int count, const std::string &proj_name,
        const std::string &dam_desc ) const
{
    const std::string impact_count = multi_projectile_count_description( count );
    //~ Phrase describing getting hit by multiple projectiles, i.e. "The zombie is hit by many bomb fragments, dealing 50 damage."
    ccb::sim::messages::push( world(),  _( "%s is hit by %s %s, %s." ), disp_name( false, true ),
                              impact_count, proj_name,
                              dam_desc );
}

float npc::threat_difficulty_rating() const
{
    item_location wielded = get_wielded_item();
    if( wielded ) {
        return ccb::domains::character::evaluate_weapon( *this, *wielded );
    }
    return ccb::domains::character::unarmed_value( *this );
}

float monster::threat_difficulty_rating() const
{
    return type->get_total_difficulty();
}

void avatar_action::autoattack( Character &you, map &m )
{
    if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You are incapable of attacking!" ) );
        return;
    }
    const item_location weapon = you.get_wielded_item();
    int reach = weapon ? ccb::domains::items::reach_range( *(weapon),  you ).first : std::max( 1,
        static_cast<int>( you.calculate_by_enchantment( 1, enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
    std::vector<Creature *> critters = ccb::domains::character::get_targetable_creatures( you,  reach, true );
    critters.erase( std::remove_if( critters.begin(), critters.end(), [&you,
    reach]( const Creature * c ) {
        if( reach == 1 && !you.is_adjacent( c, true ) ) {
            return true;
        }
        if( !ccb::domains::character::can_reach_attack( you,  *c ) ) { // target on different z-level
            return true;
        }
        return c->script_actor_kind() == "npc" &&
               c->attitude_perceived_by( you ) != Creature::Attitude::HOSTILE;
    } ), critters.end() );
    if( critters.empty() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "No hostile creature in reach.  Waiting a turn." ) );
        if( you.world() != nullptr && ccb::domains::game::check_safe_mode_allowed( *you.world() ) ) {
            ccb::domains::character::pause( you );
        }
        return;
    }

    Creature &best = **std::max_element( critters.begin(), critters.end(),
    []( const Creature * l, const Creature * r ) {
        return l->threat_difficulty_rating() > r->threat_difficulty_rating();
    } );

    const tripoint_rel_ms diff = best.pos_bub() - you.pos_bub();
    ccb::sim::WorldRuntime *const rt = you.world();
    if( rt != nullptr && rt->multiplayer_session() != nullptr &&
        cata_mp::is_client_mode( *rt->multiplayer_session() ) ) {
        const bool adjacent = std::abs( diff.x() ) <= 1 && std::abs( diff.y() ) <= 1 && diff.z() == 0;
        cata_mp::client_request_melee( *rt, best.pos_bub(), adjacent ? cata_mp::melee_action::strike :
                                       cata_mp::melee_action::reach );
        return;
    }

    if( std::abs( diff.x() ) <= 1 && std::abs( diff.y() ) <= 1 && diff.z() == 0 ) {
        move( you, m, tripoint_rel_ms( diff.xy(), 0 ) );
        return;
    }

    if( weapon && !you.used_weapon() && !weapon->is_gun() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You can't use reach attacks while forcing yourself to fight unarmed." ) );
        return;
    } else {
        ccb::domains::character::reach_attack( you,  best.pos_bub() );
    }
}

bool avatar_action::mounted_charge_available( const Character &you )
{
    const item_location weapon = you.get_wielded_item();
    if( !weapon || !ccb::domains::items::has_technique( *(weapon),  tec_mounted_charge ) ||
        !weapon->type->mounted_charge || !weapon->type->mounted_charge->valid() ||
        !you.body_state().mounted_creature ||
        !you.active_technique_availability( tec_mounted_charge ).success() ) {
        return false;
    }
    return tec_mounted_charge->activation_allowed( you, "start" );
}

void avatar_action::mounted_charge( Character &you )
{
    if( !mounted_charge_available( you ) ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You cannot begin a mounted charge right now." ) );
        return;
    }
    const item_location weapon = you.get_wielded_item();
    const target_handler::trajectory trajectory =
        target_handler::mode_select_only( you, weapon->type->mounted_charge->max_steps );
    if( trajectory.empty() ) {
        return;
    }

    map &here = you.active_map();
    const tripoint_bub_ms destination = trajectory.back();
    if( destination == you.pos_bub( here ) || destination.z() != you.pos_bub( here ).z() ) {
        return;
    }

    you.assign_activity( mounted_charge_activity_actor( here.get_abs( destination ),
            you.body_state().mounted_creature->uid().get_value(), weapon->uid().get_value(), you.pos_abs(),
            weapon->typeId() ) );
}

// TODO: Move data/functions related to targeting out of game class
bool avatar_action::can_fire_weapon( Character &you, const map &m, const item &weapon )
{
    if( !weapon.is_gun() ) {
        debugmsg( "Expected item to be a gun" );
        return false;
    }

    ccb::sim::WorldRuntime *const rt = you.world();
    if( ( rt == nullptr || !cata_mp::client_uses_firearm_intents( *rt, weapon ) ) &&
        !ccb::domains::character::try_break_relax_gas( you,  _( "Your eyes steel, and you raise your weapon!" ),
                                  _( "You can't fire your weapon, it's too heavy…" ) ) ) {
        return false;
    }

    std::vector<std::string> messages;
    bool selected_mode_is_empty = false;

    for( const std::pair<const gun_mode_id, gun_mode> &mode_map : ccb::domains::items::gun_all_modes( weapon ) ) {
        bool check_common = gunmode_checks_common( you, m, messages, mode_map.second );
        bool check_weapon = gunmode_checks_weapon( you, m, messages, mode_map.second );
        if( mode_map.first == ccb::domains::items::gun_get_mode_id( weapon ) ) {
            selected_mode_is_empty = check_common &&
                                     !ccb::domains::items::ammo_sufficient( *(mode_map.second),  &you ) &&
                                     !mode_map.second->has_flag( flag_RELOAD_AND_SHOOT ) &&
                                     !mode_map.second->ammo_remaining();
        }
        bool can_use_mode = check_common && check_weapon;
        if( can_use_mode ) {
            return true;
        }
    }

    if( selected_mode_is_empty ) {
        sfx::play_variant_sound( m.world(), "fire_gun", "empty",
                                 sfx::get_heard_volume( m.world(), you.pos_bub() ) );
    }
    for( const std::string &message : messages ) {
        ccb::sim::messages::push( you.world(),  m_info, message );
    }
    return false;
}

void avatar_action::fire_wielded_weapon( Character &you, bool sweeping )
{
    const item_location weapon = you.get_wielded_item();

    if( !weapon ) {
        return;
    }

    if( is_sling_launcher( *weapon ) ) {
        aim_sling( you );
        return;
    }

    if( weapon->is_gunmod() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                 _( "The %s must be attached to a gun, it can not be fired separately." ),
                 weapon->tname() );
        return;
    } else if( !weapon->is_gun() ) {
        return;
    } else if( !ccb::domains::items::uses_firing_requirements( *(weapon) ) && ccb::domains::items::has_ammo_data( *(weapon) ) &&
               !weapon->ammo_types().count( ccb::domains::items::loaded_ammo( *(weapon) ).ammo_type() ) ) {
        // Multimag guns enforce per-pocket ammo at load time; this gate is for
        // single-mag guns whose accepted ammo can shift via gunmod conversion.
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "The %s can't be fired while loaded with incompatible ammunition %s" ),
                                  weapon->tname(), weapon->ammo_current()->nname( 1 ) );
        return;
    }

    you.assign_activity( aim_activity_actor::use_wielded( sweeping ) );
}

void avatar_action::fire_ranged_mutation( Character &you, const item &fake_gun )
{
    you.assign_activity( aim_activity_actor::use_mutation( fake_gun ) );
}

void avatar_action::fire_ranged_bionic( Character &you, const item &fake_gun, unsigned int uid )
{
    you.assign_activity( aim_activity_actor::use_bionic( fake_gun, uid ) );
}

bool avatar_action::fire_turret_manual( Character &you, map &m, turret_data &turret, bool sweeping )
{
    const optional_vpart_position at = m.veh_at( you.pos_abs() );
    return turret && at && use_vehicle_turrets( you, m, at->vehicle(), you.pos_abs(), "fire_direct",
            true, sweeping );
}

void avatar_action::mend( Character &you, item_location loc )
{

    if( you.fine_detail_vision_mod() > 4 ) {
        ccb::sim::messages::push( you.world(),  m_bad, _( "It's too dark to work on mending this." ) );
        return;
    }

    if( !loc ) {
        if( you.is_armed() ) {
            loc = you.get_wielded_item();
        } else {
            ccb::sim::messages::push( you.world(),  m_info, _( "You're not wielding anything." ) );
            return;
        }
    }

    if( you.has_item( *loc ) ) {
        ccb::domains::character::mend_item( you,  item_location( loc ) );
    }
}

bool avatar_action::eat_here( Character &you )
{
    map &here = you.active_map();
    ccb::sim::WorldRuntime *const rt = you.world();
    return ( rt != nullptr && rt->multiplayer_session() != nullptr &&
             cata_mp::is_client_mode( *rt->multiplayer_session() ) ) ?
           select_client_ground_food( you, here ) :
           start_ground_food( you, here );
}

void avatar_action::eat( Character &you, item_location &loc )
{
    map &here = you.active_map();

    if( !loc ) {
        you.cancel_activity();
        ccb::sim::messages::push( you.world(),  _( "Never mind." ) );
        return;
    }
    ccb::sim::WorldRuntime *const rt = you.world();
    if( rt == nullptr || rt->multiplayer_session() == nullptr ||
        !cata_mp::is_client_mode( *rt->multiplayer_session() ) ) {
        loc.overflow( here );
        you.inventory_state().last_item = loc->typeId();
    }
    start_item_consumption( you, loc, true );
}

void avatar_action::eat_or_use( Character &you, item_location loc )
{
    if( loc && ccb::domains::items::is_medical_tool( *(loc) ) ) {
        avatar_action::use_item( you, loc, "heal" );
    } else {
        avatar_action::eat( you, loc );
    }
}

namespace
{

void plthrow_client_mode( Character &you, map &here, item_location &loc, bool in_mech,
                          const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    if( !cata_mp::can_prepare_throw( you, loc ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You can't throw that item right now." ) );
        return;
    }
    cata_mp::throw_intent intent = cata_mp::make_throw_intent( you, loc );
    if( !in_mech && !cata_mp::throw_keeps_wielded( you, loc ) && !you.is_wielding( *loc ) ) {
        if( !avatar_action::check_stealing( you, *loc ) ) {
            return;
        }
        intent.allow_theft = !loc->is_owned_by( you, true );
    }
    if( !in_mech && !cata_mp::throw_keeps_wielded( you, loc ) &&
        !you.is_wielding( *loc ) && you.has_wield_conflicts( *loc ) &&
        !you.get_wielded_item()->has_flag( flag_NO_UNWIELD ) ) {
        intent.disposition = query_item_disposition( you, you.get_wielded_item() );
        if( !intent.disposition ) {
            return;
        }
    }
    if( blind_throw_from_pos ) {
        intent.blind_from = here.get_abs( *blind_throw_from_pos );
    }
    ccb::sim::session::temp_exit_fullscreen();
    const on_out_of_scope restore_view( [&]() {
        ccb::sim::session::reenter_fullscreen();
    } );
    item preview = *loc;
    ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : here.world();
    if( rt == nullptr ) {
        return;
    }
    const auto peek = cata_mp::client_peek_authorization( *rt );
    if( intent.blind_from ) {
        if( !peek || peek->origin != intent.origin || peek->viewpoint != *intent.blind_from ) {
            return;
        }
        intent.peek_request = peek->request;
    }
    const int z_range = peek && intent.blind_from && peek->origin == intent.origin &&
                        peek->viewpoint == *intent.blind_from ? peek->z_range : -1;
    const target_handler::trajectory trajectory = target_handler::mode_throw( you, preview,
            blind_throw_from_pos, z_range );
    if( !trajectory.empty() ) {
        intent.target = here.get_abs( trajectory.back() );
    }
    cata_mp::client_request_throw( *rt, intent );
}

void finish_plthrow_consume_and_throw( Character &you, item_location &loc, item_location &weapon,
                                       item *orig, item &thrown, bool in_mech, bool keep_wielded,
                                       const tripoint_bub_ms &dest,
                                       const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    if( keep_wielded ) {
        you.mod_moves( -loc.obtain_cost( you ) );
        if( orig->count_by_charges() && orig->charges > 1 ) {
            ccb::domains::items::mod_charges( *( orig ), -1 );
            thrown.charges = 1;
        } else {
            loc.remove_item();
        }
    } else if( weapon->count_by_charges() && weapon->charges > 1 ) {
        ccb::domains::items::mod_charges( *( weapon ), -1 );
        thrown.charges = 1;
    } else if( in_mech ) {
        loc.remove_item();
    } else {
        you.remove_weapon();
    }
    you.throw_item( dest, thrown, blind_throw_from_pos );
}

} // namespace

void avatar_action::plthrow( Character &you, item_location loc,
                             const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    map &here = you.active_map();

    const bool in_shell = you.has_active_mutation( trait_SHELL2 ) ||
                          you.has_active_mutation( trait_SHELL3 );
    if( in_shell ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You can't effectively throw while you're in your shell." ) );
        return;
    } else if( you.has_effect( effect_incorporeal ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You lack the substance to affect anything." ) );
        return;
    } else if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You are incapable of throwing anything!" ) );
        return;
    }

    bool in_mech = false;
    if( you.is_mounted() ) {
        monster *mons = you.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                ccb::sim::messages::push( you.world(),  m_bad,
                                          _( "Your %s refuses to move as its batteries have been drained." ),
                                          mons->get_name() );
                return;
            }
            in_mech = true;
        }
    }

    if( !loc ) {
        return;
    }

    ccb::sim::WorldRuntime *const rt = you.world();
    if( rt != nullptr && rt->multiplayer_session() != nullptr &&
        cata_mp::is_client_mode( *rt->multiplayer_session() ) ) {
        plthrow_client_mode( you, here, loc, in_mech, blind_throw_from_pos );
        return;
    }

    item *orig = loc.get_item();
    item thrown = *orig;

    // Throwing aids such as slings can stay wielded while hurling another item.
    const item_location wielded_item = you.get_wielded_item();
    const bool keep_wielded = !in_mech && wielded_item &&
                              !you.is_wielding( *orig ) && !you.is_worn( *orig ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );

    if( !in_mech && !keep_wielded ) {
        const ret_val<void> ret = you.can_wield( *loc );
        if( !ret.success() ) {
            ccb::sim::messages::push( you.world(),  m_info, "%s", ret.c_str() );
            return;
        }
    }

    const int range = ccb::domains::character::throw_range( you, thrown );
    if( range < 0 ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You don't have that item." ) );
        return;
    } else if( range == 0 ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "That is too heavy to throw." ) );
        return;
    }

    if( you.is_wielding( *orig ) && orig->has_flag( flag_NO_UNWIELD ) ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "That's part of your body, you can't throw that!" ) );
        return;
    }

    if( !ccb::domains::character::try_break_relax_gas( you,
            _( "You concentrate mightily, and your body obeys!" ),
            _( "You can't muster up the effort to throw anything…" ) ) ) {
        return;
    }
    if( you.is_worn( *orig ) ) {
        ret_val<void> ret = you.can_takeoff( *orig );
        if( !ret.success() ) {
            ccb::sim::messages::push( you.world(),  m_info, "%s", ret.c_str() );
            return;
        }
    }
    if( !in_mech && !keep_wielded && !you.is_wielding( *orig ) && !you.wield( *orig ) ) {
        return;
    }

    item_location weapon = in_mech ? loc : ( keep_wielded ? wielded_item : you.get_wielded_item() );
    if( !weapon ) {
        return;
    }
    ccb::sim::session::temp_exit_fullscreen();
    const on_out_of_scope restore_view( [&]() {
        ccb::sim::session::reenter_fullscreen();
    } );
    const tripoint_abs_ms throw_origin = you.pos_abs();
    item &relevant = thrown;
    const target_handler::trajectory trajectory = target_handler::mode_throw( you, relevant,
            blind_throw_from_pos );

    if( trajectory.empty() || you.pos_abs() != throw_origin || !weapon ||
        ( keep_wielded && !loc ) ) {
        return;
    }

    finish_plthrow_consume_and_throw( you, loc, weapon, orig, thrown, in_mech, keep_wielded,
                                      trajectory.back(), blind_throw_from_pos );
}

void avatar_action::plthrow_wielded( Character &you,
                                     const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    item_location weapon = you.get_wielded_item();
    if( !weapon ) {
        ccb::sim::messages::push( you.world(),  _( "You aren't holding something you can throw." ) );
        return;
    }
    avatar_action::plthrow( you, weapon, blind_throw_from_pos );
}

static void update_lum( map &here, item_location loc, bool add )
{
    switch( loc.where() ) {
        case item_location::type::map:
            ccb::domains::maps::update_lum( here, loc, add );
            break;
        default:
            break;
    }
}

void avatar_action::use_item( Character &you, item_location &loc, std::string const &method )
{
    map &here = you.active_map();
    std::string selected_method = method;

    if( you.has_effect( effect_incorporeal ) ) {
        you.add_msg_if_player( m_bad, _( "You can't use anything while incorporeal." ) );
        return;
    }

    // Some items may be used without being picked up first
    bool use_in_place = false;

    if( !loc ) {
        return;
    }

    if( loc->is_gun() && !loc->is_gunmod() && method.empty() ) {
        bool manage = true;
        if( loc->type->has_use() || ccb::domains::items::has_relic_activation( *( loc ) ) ) {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( 2 );
            options.push_back( { "manage", _( "Manage gun modifications" ), true } );
            options.push_back( { "activate", _( "Activate item" ), true } );
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                    you.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "item::use_gun_choice", loc->tname(), std::move( options ) ) );
            if( ans == nullptr || ans->cancelled ||
                ( ans->selected_id != "manage" && ans->selected_id != "activate" ) ) {
                return;
            }
            manage = ans->selected_id == "manage";
        }
        if( manage ) {
            if( avatar_action::check_stealing( you, *loc.get_item() ) && you.world() != nullptr ) {
                auto &ui = ccb::domains::character::world_ui_session( *you.world() );
                ui.reopen_gunmod_loc = loc;
                ui.reopen_gunmod_wait = false;
            }
            return;
        }
    }

    // Submit the original source before obtain/overflow can mutate the replica.
    // Native medication use already follows the consumption activity path.
    ccb::sim::WorldRuntime *const rt = you.world();
    const bool client_mode = rt != nullptr && rt->multiplayer_session() != nullptr &&
                             cata_mp::is_client_mode( *rt->multiplayer_session() );
    if( client_mode && loc->is_craft() ) {
        cata_mp::client_resume_craft( *rt, loc );
        return;
    }
    if( client_mode && method == "heal" && healing_action( loc ) ) {
        select_client_healing( you, loc );
        return;
    }
    if( client_mode &&
        ( !loc->is_medication() ||
          cata::lua_platform::has_platform_item_use_handler( loc->typeId().str() ) ) &&
        cata_mp::client_activate_item( *rt, loc, selected_method ) ) {
        return;
    }
    if( client_mode && loc->is_medication() ) {
        start_item_consumption( you, loc );
        return;
    }

    if( !avatar_action::check_stealing( you, *loc.get_item() ) ) {
        return;
    }

    loc.overflow( here );

    if( loc->wetness && loc->has_flag( flag_WATER_BREAK_ACTIVE ) ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                you.world(),
            ccb::protocol::ChoiceSpec::confirm(
                "item::use_wet",
                _( "This item is still wet and it will break if you turn it on.  Proceed?" ) ) );
        if( ans != nullptr && ans->confirmed && !ans->cancelled ) {
            loc->deactivate();
            ccb::domains::items::set_random_fault_of_type( *( loc.get_item() ),  "wet", true );
            // An electronic item in water is also shorted.
            if( loc->has_flag( flag_ELECTRONIC ) ) {
                ccb::domains::items::set_random_fault_of_type( *( loc.get_item() ),  "shorted", true );
            }
        } else {
            return;
        }
    }

    item_pocket *parent_pocket = nullptr;
    bool on_person = true;
    int pre_obtain_moves = you.get_moves();
    if( loc->has_flag( flag_ALLOWS_REMOTE_USE ) || you.is_worn( *loc ) ) {
        use_in_place = true;
        // Activate holster on map only if hands are free.
    } else if( you.can_wield( *loc ).success() && ccb::domains::items::is_holster( *(loc) ) && !loc.held_by( you ) ) {
        use_in_place = true;
        // Adjustment because in player::wield_contents this amount is refunded.
        you.mod_moves( -loc.obtain_cost( you ) );
    } else {
        item_location::type loc_where = loc.where_recursive();
        std::string const name = loc->display_name();
        if( loc_where != item_location::type::character ) {
            pre_obtain_moves = -1;
            on_person = false;
        }

        // Get the parent pocket before the item is obtained.
        if( loc.has_parent() ) {
            parent_pocket = loc.parent_pocket();
        }

        loc = loc.obtain( you, 1 );

        if( parent_pocket ) {
            parent_pocket->on_contents_changed();
        }
        if( pre_obtain_moves == -1 ) {
            pre_obtain_moves = you.get_moves();
        }
        if( !loc ) {
            you.add_msg_if_player( _( "Couldn't pick up the %s." ), name );
            return;
        }
        if( loc_where != item_location::type::character ) {
            you.add_msg_if_player( _( "You pick up the %s." ), name );
        }
    }

    if( use_in_place ) {
        update_lum( here, loc, false );
        you.use( loc, pre_obtain_moves, selected_method );
        if( loc ) {
            update_lum( here, loc, true );
            loc.make_active();
        }
    } else {
        you.use( loc, pre_obtain_moves, selected_method );

        if( parent_pocket && on_person && parent_pocket->will_spill() ) {
            parent_pocket->handle_liquid_or_spill( you, loc.parent_item().get_item() );
        }
    }
    if( loc ) {
        loc.on_contents_changed();
    }

    you.body_state().recoil = MAX_RECOIL;

    you.invalidate_crafting_inventory();
}
