#include "domains/systems/coordinates.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "activities/player_activity.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "domains/character/avatar_action.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/body_part_set.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/inventory.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mounted_charge.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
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
#include "domains/creatures/monster_pet_ops.h"
#include "domains/vehicles/vehicle.h"

static const efftype_id effect_bile_irritant( "bile_irritant" );
static const efftype_id effect_glowing( "glowing" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_winded( "winded" );
static const itype_id itype_swim_fins( "swim_fins" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_FLOTATION( "FLOTATION" );
static const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );
static const skill_id skill_swimming( "swimming" );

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
                    string_format( _( "Really attack %s?" ), critter.name() ) ) );
    return ans != nullptr && ans->confirmed && !ans->cancelled;
}

namespace
{
double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

double elapsed_ms_since( const std::chrono::steady_clock::time_point start )
{
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start ).count();
}

void run_swim_map_and_move_hooks( Character &you, map &m, const tripoint_abs_ms &old_abs_pos )
{
    const double slow_ms = slow_turn_threshold_ms();
    double update_map_ms = 0.0;
    if( you.world() != nullptr && you.world()->primary_character() == &you ) {
        const auto t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                        : std::chrono::steady_clock::time_point{};
        ccb::domains::game::update_map( *you.world(), you );
        if( slow_ms > 0.0 ) {
            update_map_ms = elapsed_ms_since( t0 );
        }
    }
    const auto t1 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
                    : std::chrono::steady_clock::time_point{};
    cata_event_dispatch::character_moves( old_abs_pos, you, m );
    if( slow_ms > 0.0 ) {
        const double move_event_ms = elapsed_ms_since( t1 );
        const double total_ms = update_map_ms + move_event_ms;
        if( total_ms >= slow_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow avatar_step: total_ms=" << total_ms
                    << " update_map_ms=" << update_map_ms
                    << " move_event_ms=" << move_event_ms;
        }
    }
}
} // namespace

bool avatar_action::move( Character &you, map &m, const tripoint_rel_ms &d )
{
    return move( you, m, d, nullptr );
}

bool avatar_action::move( Character &you, map &m, const tripoint_rel_ms &d,
                          const walk_move_choices *choices )
{
    const double slow_ms = slow_turn_threshold_ms();
    if( slow_ms <= 0.0 ) {
        return ccb::domains::movement::default_movement_system().execute_avatar_step(
                   you, m, d, choices );
    }
    const auto started = std::chrono::steady_clock::now();
    const bool moved = ccb::domains::movement::default_movement_system().execute_avatar_step(
                           you, m, d, choices );
    const double total_ms = elapsed_ms_since( started );
    if( total_ms >= slow_ms ) {
        DebugLog( D_WARNING, D_MAIN ) << "slow avatar_move: total_ms=" << total_ms;
    }
    return moved;
}

void avatar_action::swim( map &m, Character &you, const tripoint_bub_ms &p )
{
    swim( m, you, p, nullptr );
}

namespace
{
void wash_swim_effects( Character &you )
{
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
}
} // namespace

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
    wash_swim_effects( you );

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
    if( you.is_mounted() && m.veh_at( you.pos_bub() ).standing_part() ) {
        you.add_msg_if_player( m_warning, _( "You cannot board a vehicle while mounted." ) );
        return;
    }
    if( const auto vp = m.veh_at( p ).standing_part() ) {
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
    run_swim_map_and_move_hooks( you, m, old_abs_pos );
    if( !lifetime ) {
        return;
    }

    if( m.veh_at( you.pos_bub() ).standing_part() ) {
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
    int reach = weapon ? ccb::domains::items::reach_range( *( weapon ),  you ).first : std::max( 1,
                static_cast<int>( you.calculate_by_enchantment( 1, enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) );
    std::vector<Creature *> critters = ccb::domains::character::get_targetable_creatures( you,  reach,
                                       true );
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
    if( rt != nullptr && rt->mp_hooks() != nullptr &&
        rt->mp_hooks()->is_client_mode( *rt ) ) {
        const bool adjacent = std::abs( diff.x() ) <= 1 && std::abs( diff.y() ) <= 1 && diff.z() == 0;
        const tripoint_bub_ms target_bub = best.pos_bub();
        rt->mp_hooks()->client_request_melee(
            *rt, ccb::protocol::world_coord{ target_bub.x(), target_bub.y(), target_bub.z() },
            adjacent ? ccb::protocol::MeleeActionKind::strike :
            ccb::protocol::MeleeActionKind::reach );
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

bool avatar_action::mounted_charge_available( const Character &you, bool body_charge )
{
    const matec_id technique = body_charge ? tec_wild_charge : tec_mounted_charge;
    if( !you.body_state().mounted_creature ||
        ccb::domains::creatures::get_load_weight( *you.body_state().mounted_creature ) >
        you.body_state().mounted_creature->weight_capacity() ||
        !ccb::domains::character::active_technique_availability( you,  technique ).success() ) {
        return false;
    }
    if( body_charge ) {
        return you.is_running() && technique->activation_allowed( you, "start" );
    }
    const item_location weapon = you.get_wielded_item();
    if( !weapon || !ccb::domains::items::has_technique( *( weapon ), tec_mounted_charge ) ||
        !weapon->type->mounted_charge || !weapon->type->mounted_charge->valid() ) {
        return false;
    }
    return tec_mounted_charge->activation_allowed( you, "start" );
}

void avatar_action::mounted_charge( Character &you, bool body_charge )
{
    if( !mounted_charge_available( you, body_charge ) ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "You cannot begin a mounted charge right now." ) );
        return;
    }
    const item_location weapon = you.get_wielded_item();
    const mounted_charge_profile &profile = body_charge ? mounted_body_charge_profile() :
                                            *weapon->type->mounted_charge;
    const target_handler::trajectory trajectory =
        target_handler::mode_select_only( you, profile.max_steps );
    if( trajectory.empty() ) {
        return;
    }

    map &here = you.active_map();
    const tripoint_bub_ms destination = trajectory.back();
    if( destination == you.pos_bub( here ) || destination.z() != you.pos_bub( here ).z() ) {
        return;
    }

    you.assign_activity( mounted_charge_activity_actor( here.get_abs( destination ),
                         you.body_state().mounted_creature->uid().get_value(),
                         body_charge ? 0 : weapon->uid().get_value(), you.pos_abs(),
                         body_charge ? itype_id() : weapon->typeId(), body_charge ) );
}

// TODO: Move data/functions related to targeting out of game class
bool avatar_action::can_fire_weapon( Character &you, const map &m, const item &weapon )
{
    if( !weapon.is_gun() ) {
        debugmsg( "Expected item to be a gun" );
        return false;
    }

    ccb::sim::WorldRuntime *const rt = you.world();
    if( ( rt == nullptr || rt->mp_hooks() == nullptr ||
          !rt->mp_hooks()->client_uses_firearm_intents( *rt, weapon ) ) &&
        !ccb::domains::character::try_break_relax_gas( you,
                _( "Your eyes steel, and you raise your weapon!" ),
                _( "You can't fire your weapon, it's too heavy…" ) ) ) {
        return false;
    }

    std::vector<std::string> messages;
    bool selected_mode_is_empty = false;

    for( const std::pair<const gun_mode_id, gun_mode> &mode_map : ccb::domains::items::gun_all_modes(
             weapon ) ) {
        bool check_common = gunmode_checks_common( you, m, messages, mode_map.second );
        bool check_weapon = gunmode_checks_weapon( you, m, messages, mode_map.second );
        if( mode_map.first == ccb::domains::items::gun_get_mode_id( weapon ) ) {
            selected_mode_is_empty = check_common &&
                                     !ccb::domains::items::ammo_sufficient( *( mode_map.second ),  &you ) &&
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
    } else if( !ccb::domains::items::uses_firing_requirements( *( weapon ) ) &&
               ccb::domains::items::has_ammo_data( *( weapon ) ) &&
               ccb::domains::items::ammo_data( *( weapon ) )->ammo &&
               !weapon->ammo_types().count( ccb::domains::items::ammo_data( *( weapon ) )->ammo->type ) ) {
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
