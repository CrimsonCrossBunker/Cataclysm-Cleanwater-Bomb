#include <coordinates.h>
#include "sim/prompts/inventory_prompt_port.h"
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
#include "avatar.h"
#include "avatar_action.h"
#include "body_part_set.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "character_action_guard.h"
#include "color.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "distraction_manager.h"
#include "domains/movement/movement_system.h"
#include "effect.h"
#include "enums.h"
#include "flag.h"
#include "game.h"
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
#include "legacy_frontends/menus/gameplay_prompts.h"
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
#include "sim/prompts/movement_prompt_port.h"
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
#include "uistate.h"
#include "veh_type.h"
#include "vehicle.h"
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
#include "sim/prompts/vehicle_map_prompt_port.h"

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

namespace
{

bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    return ccb::legacy_frontends::menus::confirm_gameplay_yn( source, msg );
}

} // namespace

bool avatar_action::confirm_non_hostile_melee_attack( Character &you, const monster &critter )
{
    if( !uistate.distraction_non_hostile_melee ||
        critter.attitude_to( you ) == Creature::Attitude::HOSTILE ) {
        return true;
    }
    return ccb::sim::prompts::confirm_non_hostile_melee(
    { critter.name() },
    []() {
        return uistate.distraction_non_hostile_melee;
    } );
}

std::optional<walk_move_choices> avatar_action::query_walk( avatar &you, map &m,
        const tripoint_rel_ms &d )
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const character_action_guard lifetime( you );
    if( !lifetime || !g->check_safe_mode_allowed() || d.z() != 0 ||
        std::abs( d.x() ) > 1 || std::abs( d.y() ) > 1 || d == tripoint_rel_ms::zero ) {
        return std::nullopt;
    }
    const tripoint_abs_ms origin = you.pos_abs();
    tripoint_bub_ms destination = you.pos_bub( m ) + d;
    if( !m.inbounds( destination ) ) {
        return std::nullopt;
    }
    if( m.has_flag( ter_furn_flag::TFLAG_RAMP_UP, destination ) ) {
        destination.z() += 1;
    } else if( m.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, destination ) ) {
        destination.z() -= 1;
    }
    if( !m.inbounds( destination ) ) {
        return std::nullopt;
    }
    walk_move_choices choices;
    choices.destination = m.get_abs( destination );
    const ter_id terrain = m.ter( destination );
    const furn_id furniture = m.furn( destination );
    const auto unchanged = [&]() {
        return lifetime && you.pos_abs() == origin && m.inbounds( *choices.destination ) &&
               m.ter( m.get_bub( *choices.destination ) ) == terrain &&
               m.furn( m.get_bub( *choices.destination ) ) == furniture;
    };
    // Modal UI may pump network updates. Carry identities, never borrowed parts.
    const std::vector<tripoint_abs_ms> targets = { *choices.destination,
                                                   m.get_abs( you.pos_bub( m ) + you.body_state().grab_point )
                                                 };
    for( const auto &target : targets ) {
        const optional_vpart_position vp = m.veh_at( m.get_bub( target ) );
        if( !vp || !vp->vehicle().has_owner() || vp->vehicle().is_owned_by( you ) ||
            choices.permits_theft( vp->vehicle() ) ) {
            continue;
        }
        const int64_t identity = vp->vehicle().uid().get_value();
        const std::string owner = vp->vehicle().get_owner_name();
        const std::string theft_msg = string_format(
                                          _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                          owner );
        if( !ccb::sim::prompts::confirm_movement_yn(
                "avatar_action::query_walk_theft", theft_msg ) || !unchanged() ) {
            return std::nullopt;
        }
        const optional_vpart_position current = m.veh_at( m.get_bub( target ) );
        if( !current || current->vehicle().uid().get_value() != identity ) {
            return std::nullopt;
        }
        choices.allow_theft = true;
        choices.theft_vehicles.push_back( identity );
    }
    const optional_vpart_position from = m.veh_at( you.pos_bub( m ) );
    const bool dive_from_vehicle = from && std::abs( from->vehicle().velocity ) > 100 &&
                                   !m.veh_at( destination );
    if( dive_from_vehicle ) {
        choices.allow_dismount = ccb::sim::prompts::confirm_movement_yn(
                                     "avatar_action::query_walk_dismount", _( "Dive from moving vehicle?" ) );
        if( !choices.allow_dismount || !unchanged() ) {
            return std::nullopt;
        }
    }
    const bool swimming = m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) &&
                          m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, destination ) &&
                          !m.has_flag_furn( "BRIDGE", destination ) && !m.veh_at( destination ) &&
                          !you.has_flag( json_flag_WATERWALKING );
    if( swimming ) {
        const bool already_swimming = !from &&
                                      m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, you.pos_bub( m ) ) &&
                                      m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, you.pos_bub( m ) );
        choices.allow_swimming = already_swimming ||
                                 ccb::domains::movement::confirm_water_affect_items_for( you );
        if( !choices.allow_swimming || !unchanged() ) {
            return std::nullopt;
        }
    } else {
        auto dangers = g->get_dangerous_tile( you, destination );
        if( !dangers.empty() ) {
            const std::string policy = get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" );
            const move_mode_id mode = you.can_switch_to( you.get_desired_move_mode() ) ?
                                      you.get_desired_move_mode() : you.current_movement_mode();
            if( ( ( policy == "RUNNING" || policy == "NEVER" ) && mode->type() != move_mode_type::RUNNING ) ||
                ( policy == "CROUCHING" && mode->type() != move_mode_type::CROUCHING ) ) {
                you.add_msg_if_player( m_warning,
                                       _( "Change movement mode before entering dangerous terrain." ) );
                return std::nullopt;
            }
            choices.allow_danger = policy == "NEVER" ||
                                   g->prompt_dangerous_tile( you, destination, &dangers );
            if( !choices.allow_danger ) {
                return std::nullopt;
            }
        }
    }
    return unchanged() ? std::optional<walk_move_choices>( choices ) : std::nullopt;
}

bool avatar_action::move( avatar &you, map &m, const tripoint_rel_ms &d )
{
    return move( static_cast<Character &>( you ), m, d, nullptr );
}

bool avatar_action::move( Character &you, map &m, const tripoint_rel_ms &d,
                          const walk_move_choices *choices )
{
    return ccb::domains::movement::default_movement_system().execute_avatar_step(
               you, m, d, choices );
}

void avatar_action::swim( map &m, avatar &you, const tripoint_bub_ms &p )
{
    swim( m, static_cast<Character &>( you ), p, nullptr );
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
    if( const Creature *occupant = get_creature_tracker().creature_at( p ) ) {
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
    g->water_affect_items( you );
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
               ( ccb::domains::character::shoe_type_count( you,  itype_swim_fins ) == 1 && one_in( 2 ) ) ) ) {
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
        if( !vp->vehicle().handle_potential_theft( you, false, you.capabilities().requires_prompts && !choices ) ||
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
    if( you.capabilities().requires_prompts ) {
        g->update_map( you );
    }
    cata_event_dispatch::character_moves( old_abs_pos, you, m );
    if( !lifetime ) {
        return;
    }

    if( m.veh_at( you.pos_bub() ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( m,  you.pos_bub(), &you );
    }
    you.mod_moves( -( ( movecost > 200 ? 200 : movecost ) * ( trigdist && diagonal ? M_SQRT2 : 1 ) ) );
    you.inventory_state().inv->rust_iron_items();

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

static float rate_critter( const Creature &c )
{
    const npc *np = dynamic_cast<const npc *>( &c );
    if( np != nullptr ) {
        item_location wielded = np->get_wielded_item();
        if( wielded ) {
            return ccb::domains::character::evaluate_weapon( *(np),  *wielded );
        } else {
            return ccb::domains::character::unarmed_value( *(np) );
        }
    }

    const monster *m = dynamic_cast<const monster *>( &c );
    return m->type->get_total_difficulty();
}

void avatar_action::autoattack( avatar &you, map &m )
{
    if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        add_msg( m_info, _( "You are incapable of attacking!" ) );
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
        const npc *guy = c->as_npc();
        if( !guy ) {
            return false;
        }
        return !guy->is_enemy();
    } ), critters.end() );
    if( critters.empty() ) {
        add_msg( m_info, _( "No hostile creature in reach.  Waiting a turn." ) );
        if( g->check_safe_mode_allowed() ) {
            ccb::domains::character::pause( you );
        }
        return;
    }

    Creature &best = **std::max_element( critters.begin(), critters.end(),
    []( const Creature * l, const Creature * r ) {
        return rate_critter( *l ) > rate_critter( *r );
    } );

    const tripoint_rel_ms diff = best.pos_bub() - you.pos_bub();
    if( cata_mp::is_client_mode() ) {
        const bool adjacent = std::abs( diff.x() ) <= 1 && std::abs( diff.y() ) <= 1 && diff.z() == 0;
        cata_mp::client_request_melee( best.pos_bub(), adjacent ? cata_mp::melee_action::strike :
                                       cata_mp::melee_action::reach );
        return;
    }

    if( std::abs( diff.x() ) <= 1 && std::abs( diff.y() ) <= 1 && diff.z() == 0 ) {
        move( you, m, tripoint_rel_ms( diff.xy(), 0 ) );
        return;
    }

    if( weapon && !you.used_weapon() && !weapon->is_gun() ) {
        add_msg( m_info, _( "You can't use reach attacks while forcing yourself to fight unarmed." ) );
        return;
    } else {
        ccb::domains::character::reach_attack( you,  best.pos_bub() );
    }
}

void avatar_action::active_technique( avatar &you, map &m )
{
    if( you.is_mounted() && you.body_state().mounted_creature &&
        you.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        add_msg( m_info, _( "You cannot use an active technique while piloting a mech." ) );
        return;
    }
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( you,  true );
    if( available.empty() ) {
        add_msg( m_info,
                 _( "You have no active techniques available with your current style and weapon." ) );
        return;
    }

    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options;
    options.reserve( available.size() );
    for( size_t i = 0; i < available.size(); ++i ) {
        const matec_id technique = available[i];
        const ret_val<void> status = you.active_technique_availability( technique );
        bool enabled = status.success() && ( technique != tec_mounted_charge ||
                                             ( !cata_mp::is_client_mode() && mounted_charge_available( you ) ) );
        const std::string state = status.success() ? _( "Ready" ) : status.str();
        std::string description = technique->get_description() + "\n" + state;
        if( !technique->grapple_action.empty() ) {
            enabled = enabled && technique->activation_allowed( you, "start" );
            if( you.has_effect( technique->grapple_cooldown_effect() ) ) {
                const effect &cooldown = you.get_effect( technique->grapple_cooldown_effect() );
                description += string_format( _( "\nRecovering: %s remaining.\n" ),
                                              to_string( cooldown.get_duration() ) );
            }
        }
        options.emplace_back(
            static_cast<int>( i ),
            technique.str(),
            technique->name.translated() + "  [" + state + "]",
            enabled,
            -1,
            description );
    }
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.title = _( "Use which active technique?" );
    cfg.desc_enabled = true;
    cfg.hilight_disabled = true;
    const int selected_ret = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                 "avatar_action::use_active_technique", cfg, options );
    if( selected_ret < 0 || static_cast<size_t>( selected_ret ) >= available.size() ) {
        return;
    }
    const matec_id technique = available[selected_ret];
    if( technique == tec_mounted_charge ) {
        mounted_charge( you );
        return;
    }

    if( technique->targets_position() ) {
        if( cata_mp::is_client_mode() ) {
            add_msg( m_info, _( "Position techniques are not available to remote players yet." ) );
            return;
        }
        const auto eligible_position = [&you, &technique]( const tripoint_bub_ms & position ) {
            return ccb::domains::character::can_use_active_technique_at( you,  position, technique );
        };
        const std::optional<ccb::protocol::world_coord> pos_wc =
            ccb::sim::prompts::choose_adjacent_highlight_pred(
                m, _( "Use the technique where?" ), _( "No eligible position is adjacent." ),
                [&eligible_position]( const ccb::protocol::world_coord c ) { return eligible_position( tripoint_bub_ms( c.x, c.y, c.z ) ); },
                false, false );
        const std::optional<tripoint_bub_ms> position = pos_wc
            ? std::optional<tripoint_bub_ms>( tripoint_bub_ms( pos_wc->x, pos_wc->y, pos_wc->z ) )
            : std::nullopt;
        if( position && eligible_position( *position ) &&
            ccb::domains::character::try_break_relax_gas( you,  _( "Your willpower asserts itself, and so do you!" ),
                                     _( "You're too pacified to strike anything." ) ) &&
            !ccb::domains::character::use_active_technique( you,  *position, technique ) ) {
            add_msg( m_info, _( "You cannot use that technique at this position right now." ) );
        }
        return;
    }

    const auto eligible_target = [&you, &m, &technique]( const tripoint_bub_ms & p ) {
        Creature *const target = get_creature_tracker().creature_at( p, true );
        if( !target || target == &you || target->is_dead_state() || !you.sees( m, *target ) ) {
            return false;
        }
        return technique->activation_allowed( you, "target", target );
    };
    bool has_target = false;
    for( const tripoint_bub_ms &p : m.points_in_radius( you.pos_bub( m ), 1 ) ) {
        if( eligible_target( p ) ) {
            has_target = true;
            break;
        }
    }
    if( !has_target && ccb::domains::character::active_technique_range( you,  technique ) <= 1 ) {
        add_msg( m_info, _( "No eligible creature is adjacent." ) );
        return;
    }
    std::optional<tripoint_bub_ms> target_pos;
    if( ccb::domains::character::active_technique_range( you,  technique ) > 1 ) {
        const target_handler::trajectory trajectory = target_handler::mode_select_only(
                you, ccb::domains::character::active_technique_range( you,  technique ) );
        if( !trajectory.empty() ) {
            target_pos = trajectory.back();
        }
    } else if( const std::optional<ccb::protocol::world_coord> wc =
                   ccb::sim::prompts::choose_adjacent_highlight_pred(
                       m, _( "Use the technique on whom?" ), _( "No eligible creature is adjacent." ),
                       [&eligible_target]( const ccb::protocol::world_coord c ) { return eligible_target( tripoint_bub_ms( c.x, c.y, c.z ) ); },
                       false, false ) ) {
        target_pos = tripoint_bub_ms( wc->x, wc->y, wc->z );
    }
    if( !target_pos || !eligible_target( *target_pos ) ) {
        return;
    }

    Creature *const target = get_creature_tracker().creature_at( *target_pos, true );
    if( !target ) {
        return;
    }
    if( const monster *const creature = target->as_monster();
        creature && !confirm_non_hostile_melee_attack( you, *creature ) ) {
        return;
    }
    if( const npc *const person = target->as_npc();
        person && !person->is_enemy() &&
        !confirm_yn_or_headless(
            "avatar_action::use_active_technique_npc",
            string_format( _( "Really use %1$s on the non-hostile %2$s?" ),
                           technique->name.translated(), person->disp_name() ) ) ) {
        return;
    }
    if( cata_mp::is_client_mode() ) {
        cata_mp::client_request_melee( *target_pos, cata_mp::melee_action::technique, technique );
        return;
    }
    if( !ccb::domains::character::try_break_relax_gas( you,  _( "Your willpower asserts itself, and so do you!" ),
                                  _( "You're too pacified to strike anything." ) ) ) {
        return;
    }
    if( !ccb::domains::character::use_active_technique( you,  *target, technique ) ) {
        add_msg( m_info, _( "You cannot use that technique on this target right now." ) );
        return;
    }
}

bool avatar_action::mounted_charge_available( const avatar &you )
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

void avatar_action::mounted_charge( avatar &you )
{
    if( !mounted_charge_available( you ) ) {
        add_msg( m_info, _( "You cannot begin a mounted charge right now." ) );
        return;
    }
    const item_location weapon = you.get_wielded_item();
    const target_handler::trajectory trajectory =
        target_handler::mode_select_only( you, weapon->type->mounted_charge->max_steps );
    if( trajectory.empty() ) {
        return;
    }

    map &here = get_map();
    const tripoint_bub_ms destination = trajectory.back();
    if( destination == you.pos_bub( here ) || destination.z() != you.pos_bub( here ).z() ) {
        return;
    }

    you.assign_activity( mounted_charge_activity_actor( here.get_abs( destination ),
            you.body_state().mounted_creature->uid().get_value(), weapon->uid().get_value(), you.pos_abs(),
            weapon->typeId() ) );
}

// TODO: Move data/functions related to targeting out of game class
bool avatar_action::can_fire_weapon( avatar &you, const map &m, const item &weapon )
{
    if( !weapon.is_gun() ) {
        debugmsg( "Expected item to be a gun" );
        return false;
    }

    if( !cata_mp::client_uses_firearm_intents( weapon ) &&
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
        sfx::play_variant_sound( "fire_gun", "empty", sfx::get_heard_volume( you.pos_bub() ) );
    }
    for( const std::string &message : messages ) {
        add_msg( m_info, message );
    }
    return false;
}

void avatar_action::fire_wielded_weapon( avatar &you, bool sweeping )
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
        add_msg( m_info,
                 _( "The %s must be attached to a gun, it can not be fired separately." ),
                 weapon->tname() );
        return;
    } else if( !weapon->is_gun() ) {
        return;
    } else if( !ccb::domains::items::uses_firing_requirements( *(weapon) ) && ccb::domains::items::has_ammo_data( *(weapon) ) &&
               !weapon->ammo_types().count( ccb::domains::items::loaded_ammo( *(weapon) ).ammo_type() ) ) {
        // Multimag guns enforce per-pocket ammo at load time; this gate is for
        // single-mag guns whose accepted ammo can shift via gunmod conversion.
        add_msg( m_info, _( "The %s can't be fired while loaded with incompatible ammunition %s" ),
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

bool avatar_action::fire_turret_manual( avatar &you, map &m, turret_data &turret, bool sweeping )
{
    const optional_vpart_position at = m.veh_at( you.pos_abs() );
    return turret && at && use_vehicle_turrets( you, m, at->vehicle(), you.pos_abs(), "fire_direct",
            true, sweeping );
}

void avatar_action::mend( avatar &you, item_location loc )
{

    if( you.fine_detail_vision_mod() > 4 ) {
        add_msg( m_bad, _( "It's too dark to work on mending this." ) );
        return;
    }

    if( !loc ) {
        if( you.is_armed() ) {
            loc = you.get_wielded_item();
        } else {
            add_msg( m_info, _( "You're not wielding anything." ) );
            return;
        }
    }

    if( you.has_item( *loc ) ) {
        ccb::domains::character::mend_item( you,  item_location( loc ) );
    }
}

bool avatar_action::eat_here( Character &you )
{
    map &here = get_map();
    return cata_mp::is_client_mode() ? select_client_ground_food( you, here ) :
           start_ground_food( you, here );
}

void avatar_action::eat( avatar &you, item_location &loc )
{
    map &here = get_map();

    if( !loc ) {
        you.cancel_activity();
        add_msg( _( "Never mind." ) );
        return;
    }
    if( !cata_mp::is_client_mode() ) {
        loc.overflow( here );
        you.inventory_state().last_item = loc->typeId();
    }
    start_item_consumption( you, loc, true );
}

void avatar_action::eat_or_use( avatar &you, item_location loc )
{
    if( loc && ccb::domains::items::is_medical_tool( *(loc) ) ) {
        avatar_action::use_item( you, loc, "heal" );
    } else {
        avatar_action::eat( you, loc );
    }
}

void avatar_action::plthrow( avatar &you, item_location loc,
                             const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    map &here = get_map();

    bool in_shell = you.has_active_mutation( trait_SHELL2 ) ||
                    you.has_active_mutation( trait_SHELL3 );
    if( in_shell ) {
        add_msg( m_info, _( "You can't effectively throw while you're in your shell." ) );
        return;
    } else if( you.has_effect( effect_incorporeal ) ) {
        add_msg( m_info, _( "You lack the substance to affect anything." ) );
        return;
    } else if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        add_msg( m_info, _( "You are incapable of throwing anything!" ) );
        return;
    }

    bool in_mech = false;
    if( you.is_mounted() ) {
        monster *mons = get_player_character().body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                add_msg( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                         mons->get_name() );
                return;
            }
            in_mech = true;
        }
    }

    if( !loc ) {
        ccb::sim::prompts::inv_titled_menu_into( you, _( "Throw item" ), _( "You don't have any items to throw." ), loc );
    }

    if( !loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }

    if( cata_mp::is_client_mode() ) {
        if( !cata_mp::can_prepare_throw( you, loc ) ) {
            add_msg( m_info, _( "You can't throw that item right now." ) );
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
        g->temp_exit_fullscreen();
        const on_out_of_scope restore_view( [&]() {
            g->reenter_fullscreen();
        } );
        item preview = *loc;
        const auto peek = cata_mp::client_peek_authorization();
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
        cata_mp::client_request_throw( intent );
        return;
    }

    // make a copy and get the original.
    // the copy is thrown and has its and the originals charges set appropriately
    // or deleted from inventory if its charges(1) or not stackable.
    item *orig = loc.get_item();
    item thrown = *orig;

    // Throwing aids such as slings can stay wielded while hurling another item.
    const item_location wielded_item = you.get_wielded_item();
    const bool keep_wielded = !in_mech && wielded_item &&
                              !you.is_wielding( *orig ) && !you.is_worn( *orig ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );

    // Bypass check for whether we can wield an item if we're inside a mech
    // or if a throwing aid is already wielded.
    if( !in_mech && !keep_wielded ) {
        const ret_val<void> ret = you.can_wield( *loc );
        if( !ret.success() ) {
            add_msg( m_info, "%s", ret.c_str() );
            return;
        }
    }

    int range = ccb::domains::character::throw_range( you,  thrown );
    if( range < 0 ) {
        add_msg( m_info, _( "You don't have that item." ) );
        return;
    } else if( range == 0 ) {
        add_msg( m_info, _( "That is too heavy to throw." ) );
        return;
    }

    if( you.is_wielding( *orig ) && orig->has_flag( flag_NO_UNWIELD ) ) {
        // pos == -1 is the weapon, NO_UNWIELD is used for bio_claws_weapon
        add_msg( m_info, _( "That's part of your body, you can't throw that!" ) );
        return;
    }

    if( !ccb::domains::character::try_break_relax_gas( you,  _( "You concentrate mightily, and your body obeys!" ),
                                  _( "You can't muster up the effort to throw anything…" ) ) ) {
        return;
    }
    // if you're wearing the item you need to be able to take it off
    if( you.is_worn( *orig ) ) {
        ret_val<void> ret = you.can_takeoff( *orig );
        if( !ret.success() ) {
            add_msg( m_info, "%s", ret.c_str() );
            return;
        }
    }
    // You must wield the item to throw it, unless a throwing aid is already wielded.
    // If we're in the mech, let's assume the mech wields the item.
    if( !in_mech && !keep_wielded ) {
        if( !you.is_wielding( *orig ) ) {
            if( !you.wield( *orig ) ) {
                return;
            }
        }
    }

    item_location weapon = in_mech ? loc : ( keep_wielded ? wielded_item : you.get_wielded_item() );
    if( !weapon ) {
        return;
    }
    g->temp_exit_fullscreen();
    const on_out_of_scope restore_view( [&]() {
        g->reenter_fullscreen();
    } );
    const tripoint_abs_ms throw_origin = you.pos_abs();
    item &relevant = thrown;
    const target_handler::trajectory trajectory = target_handler::mode_throw( you, relevant,
        blind_throw_from_pos );

    if( trajectory.empty() || you.pos_abs() != throw_origin || !weapon ||
        ( keep_wielded && !loc ) ) {
        return;
    }

    if( keep_wielded ) {
        // Throwing aids let us keep the aid wielded, but we still pay the cost to retrieve
        // the projectile from inventory/container/ground.  Pay it only after the throw is
        // confirmed so that previewing/canceling the target UI doesn't consume moves.
        you.mod_moves( -loc.obtain_cost( you ) );
        if( orig->count_by_charges() && orig->charges > 1 ) {
            ccb::domains::items::mod_charges( *(orig),  -1 );
            thrown.charges = 1;
        } else {
            loc.remove_item();
        }
    } else if( weapon->count_by_charges() && weapon->charges > 1 ) {
        ccb::domains::items::mod_charges( *(weapon),  -1 );
        thrown.charges = 1;
    } else {
        if( in_mech ) {
            loc.remove_item();
        } else {
            you.remove_weapon();
        }
    }
    you.throw_item( trajectory.back(), thrown, blind_throw_from_pos );
}

void avatar_action::plthrow_wielded( avatar &you,
                                     const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    item_location weapon = you.get_wielded_item();
    if( !weapon ) {
        add_msg( _( "You aren't holding something you can throw." ) );
        return;
    }
    avatar_action::plthrow( you, weapon, blind_throw_from_pos );
}

static void update_lum( item_location loc, bool add )
{
    switch( loc.where() ) {
        case item_location::type::map:
            ccb::domains::maps::update_lum( get_map(),  loc, add );
            break;
        default:
            break;
    }
}

void avatar_action::use_item( Character &you )
{
    item_location loc;
    avatar_action::use_item( you, loc );
}

void avatar_action::use_item( Character &you, item_location &loc, std::string const &method )
{
    map &here = get_map();
    std::string selected_method = method;

    if( you.has_effect( effect_incorporeal ) ) {
        you.add_msg_if_player( m_bad, _( "You can't use anything while incorporeal." ) );
        return;
    }

    // Some items may be used without being picked up first
    bool use_in_place = false;

    if( !loc ) {
        ccb::sim::prompts::inv_use_into( loc );

        if( !loc ) {
            add_msg( _( "Never mind." ) );
            return;
        }
    }

    if( loc->is_gun() && !loc->is_gunmod() && method.empty() ) {
        bool manage = true;
        if( loc->type->has_use() || ccb::domains::items::has_relic_activation( *(loc) ) ) {
            const std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options = {
                { 0, "manage", _( "Manage gun modifications" ), true, 'm' },
                { 1, "activate", _( "Activate item" ), true, 'a' }
            };
            ccb::legacy_frontends::menus::gameplay_menu_config cfg;
            cfg.text = loc->tname();
            const int chosen = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                   "avatar_action::use_item_gun", cfg, options );
            if( chosen < 0 || ( chosen != 0 && chosen != 1 ) ) {
                return;
            }
            manage = chosen == 0;
        }
        if( manage ) {
            if( avatar_action::check_stealing( get_player_character(), *loc.get_item() ) ) {
                ccb::sim::prompts::show_gunmod_ui( you, loc );
            }
            return;
        }
    }

    // Submit the original source before obtain/overflow can mutate the replica.
    // Native medication use already follows the consumption activity path.
    if( cata_mp::is_client_mode() && loc->is_craft() ) {
        cata_mp::client_resume_craft( loc );
        return;
    }
    if( cata_mp::is_client_mode() && method == "heal" && healing_action( loc ) ) {
        select_client_healing( you, loc );
        return;
    }
    if( cata_mp::is_client_mode() &&
        ( !loc->is_medication() ||
          cata::lua_platform::has_platform_item_use_handler( loc->typeId().str() ) ) &&
        cata_mp::client_activate_item( loc, selected_method ) ) {
        return;
    }
    if( cata_mp::is_client_mode() && loc->is_medication() ) {
        start_item_consumption( you, loc );
        return;
    }

    if( !avatar_action::check_stealing( get_player_character(), *loc.get_item() ) ) {
        return;
    }

    loc.overflow( here );

    if( loc->wetness && loc->has_flag( flag_WATER_BREAK_ACTIVE ) ) {
        if( confirm_yn_or_headless(
                "avatar_action::use_item_wet",
                _( "This item is still wet and it will break if you turn it on.  Proceed?" ) ) ) {
            loc->deactivate();
            ccb::domains::items::set_random_fault_of_type( *(loc.get_item()),  "wet", true );
            // An electronic item in water is also shorted.
            if( loc->has_flag( flag_ELECTRONIC ) ) {
                ccb::domains::items::set_random_fault_of_type( *(loc.get_item()),  "shorted", true );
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
        update_lum( loc, false );
        you.use( loc, pre_obtain_moves, selected_method );
        if( loc ) {
            update_lum( loc, true );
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

void avatar_action::unload( avatar &you )
{
    std::pair<item_location, bool> ret;
    ret.second = ccb::sim::prompts::inv_unload_into( you, ret.first );
    if( !ret.first ) {
        add_msg( _( "Never mind." ) );
        return;
    }

    if( ret.second || !ret.first->is_container() ) {
        // Auto contain
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_unload( ret.first );
        } else {
            ccb::domains::character::unload( you,  ret.first );
        }
    } else {
        // Manual contain
        item_location new_container = g->inv_map_splice( [&you]( const item_location & it ) {
            return it->is_container() && !it->is_corpse() && ccb::domains::character::rate_action_insert( you,  it ) == hint_rating::good;
        }, _( "Insert item" ), 1, _( "You have no container to insert items." ) );

        if( !new_container ) {
            add_msg( _( "Never mind." ) );
            return;
        }
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_unload( ret.first, new_container );
        } else {
            ccb::domains::character::unload( you,  ret.first, false, new_container );
        }
    }
}
