#include "activities/activity_actor.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/systems/spell_casting_choice.h"
#include "activities/tool_activity_target.h"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_helpers.h"
#include "activities/activity_liquid_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
static const itype_id itype_attachable_ear_muffs( "attachable_ear_muffs" );
static const itype_id itype_attached_ear_plugs_off( "attached_ear_plugs_off" );
static const itype_id itype_flight_helmet( "flight_helmet" );
static const itype_id itype_makeshift_ear_plugs_off( "makeshift_ear_plugs_off" );
static const itype_id itype_powered_earmuffs( "powered_earmuffs" );
static const itype_id itype_powered_earplugs( "powered_earplugs" );
static const json_character_flag json_flag_DEAF( "DEAF" );
static const json_character_flag json_flag_IMMUNE_HEARING_DAMAGE( "IMMUNE_HEARING_DAMAGE" );
static const json_character_flag json_flag_PARTIAL_DEAF( "PARTIAL_DEAF" );
static const mongroup_id GROUP_FISH( "GROUP_FISH" );
static const quality_id qual_FISHING_ROD( "FISHING_ROD" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_survival( "survival" );
static const trap_str_id tr_target_spinner( "tr_target_spinner" );
static const std::string gun_mechanical_simple( "gun_mechanical_simple" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

// fish-with-rod fish catching function.
static void rod_fish( Character &who, const std::vector<monster *> &fishables )
{
    map &here = target_map( who );
    constexpr auto caught_corpse = []( Character & who, map & here, const mtype & corpse_type ) {
        item corpse = item::make_corpse( corpse_type.id,
                                         calendar::now( who.world() != nullptr ? who.world() : here.world() ) + ccb::sim::random::range(
                                             who.world(),  0_turns,
                                             3_hours ) );
        activity_helpers::mark_activity_item( corpse, who );
        item_location loc = here.add_item_or_charges_ret_loc( who.pos_bub(), corpse );
        who.add_msg_if_player( m_good, _( "You caught a %s." ), corpse_type.nname() );
        if( loc ) {
            who.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( loc );
        }
    };
    //if the vector is empty (no fish around) the player is still given a small chance to get a (let us say it was hidden) fish
    if( fishables.empty() ) {
        const std::vector<mtype_id> fish_group = MonsterGroupManager::GetMonstersFromGroup(
                    GROUP_FISH, true );
        const mtype_id fish_mon = random_entry_ref( who.world(),  fish_group );
        caught_corpse( who, here, fish_mon.obj() );
    } else {
        monster *chosen_fish = random_entry( who.world(),  fishables );
        chosen_fish->fish_population -= 1;
        if( chosen_fish->fish_population <= 0 ) {
            Character *who_ptr = &who;
            if( who.world() != nullptr ) {
                ccb::domains::game::catch_a_monster( *who.world(), chosen_fish, who.pos_bub(), who_ptr,
                                                     50_hours );
            }
        } else {
            if( chosen_fish->type != nullptr ) {
                caught_corpse( who, here, *( chosen_fish->type ) );
            }
        }
    }
}

void fish_activity_actor::start( player_activity &act, Character & )
{
    act.moves_left = to_moves<int>( fishing_duration );
}

void fish_activity_actor::do_turn( player_activity &, Character &who )
{

    float fish_chance = 1.0f;
    float survival_skill = who.get_skill_level( skill_survival );
    switch( ccb::domains::items::get_quality( *( fishing_rod ),  qual_FISHING_ROD ) ) {
        case 1:
            survival_skill += dice( who.world(),  1, 6 );
            break;
        case 2:
            // Much better chances with a good fishing implement.
            survival_skill += dice( who.world(),  4, 9 );
            survival_skill *= 2;
            break;
        default:
            debugmsg( "ERROR: Invalid FISHING_ROD tool quality on %s", item::nname( fishing_rod->typeId() ) );
            break;
    }
    std::vector<monster *> fishables =
        who.world() != nullptr ? ccb::domains::game::get_fishable_monsters( *who.world(), fishing_zone ) :
        std::vector<monster *> {};
    // Fish are always there, even if it doesn't seem like they are visible!
    if( fishables.empty() ) {
        fish_chance += survival_skill / 2;
    } else {
        // if they are visible however, it implies a larger population
        for( monster *elem : fishables ) {
            fish_chance += elem->fish_population;
        }
        fish_chance += survival_skill;
    }
    // no matter the population of fish, your skill and tool limits the ease of catching.
    fish_chance = std::min( survival_skill * 10, fish_chance );
    if( ccb::sim::random::ratio( who.world(),  fish_chance, 600000 ) ) {
        who.add_msg_if_player( m_good, _( "You feel a tug on your line!" ) );
        rod_fish( who, fishables );
    }
    if( calendar::once_every( who.world(), 60_minutes ) ) {
        who.practice( skill_survival, ccb::sim::random::range( who.world(),  1, 3 ) );
    }
}

void fish_activity_actor::finish( player_activity &act, Character &who )
{
    act.set_to_null();
    who.add_msg_if_player( m_info, _( "You finish fishing" ) );
    if( !who.mind().backlog.empty() && who.mind().backlog.front().id() == ACT_MULTIPLE_FISH ) {
        who.mind().backlog.clear();
    }
}

void fish_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "fishing_zone", fishing_zone );
    jsout.member( "fishing_rod", fishing_rod );
    jsout.member( "fishing_duration", fishing_duration );

    jsout.end_object();
}

std::unique_ptr<activity_actor> fish_activity_actor::deserialize( JsonValue &jsin )
{
    fish_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "fishing_zone", actor.fishing_zone );
    data.read( "fishing_rod", actor.fishing_rod );
    data.read( "fishing_duration", actor.fishing_duration );

    return actor.clone();
}

bool target_practice_activity_actor::check_character( Character &who )
{
    if( who.is_blind() ) {
        who.add_msg_if_player( m_bad,
                               _( "You need to be able to see for target practice." ) );
        return false;
    }

    if( who.cant_do_underwater() ) {
        who.add_msg_if_player( m_bad,
                               _( "And how exactly are you planning on doing that underwater?" ) );
        return false;
    }

    if( who.is_limb_broken( body_part_arm_l ) && who.is_limb_broken( body_part_arm_r ) ) {
        who.add_msg_if_player( m_bad,
                               _( "Both your arms are broken!  You can't do target practice." ) );
        return false;
    }

    return true;
}

bool target_practice_activity_actor::get_gun( Character &who )
{
    item_location g;
    ccb::sim::prompts::inv_pick_target_practice_gun_into( who, g );

    // check if location is valid
    if( !g ) {
        return false;
    }

    gun_loc = g;
    return true;
}

bool target_practice_activity_actor::check_character_and_gun( Character &who )
{

    if( !who.can_use( *gun_loc ) ) {
        return false;
    }

    // todo: move this to pick_target_practice_gun() maybe?
    // todo2: limb scores boogalo
    if( who.is_limb_broken( body_part_arm_l ) || who.is_limb_broken( body_part_arm_r ) ) {
        const bool is_pistol = ccb::domains::items::gun_type( *( gun_loc ) ) == gun_type_type( "pistol" );

        if( is_pistol ) {
            who.add_msg_if_player( m_good,
                                   _( "Even though your arm is broken, you can still get some useful practice with this pistol." ) );
        } else {
            who.add_msg_if_player( m_bad,
                                   _( "Both your arms need to be intact to do target practice with this weapon." ) );
            return false;
        }
    }

    static const std::set<itype_id> transforms_into_hearing_protection = {
        itype_attachable_ear_muffs,
        itype_powered_earmuffs,
        itype_powered_earplugs,
        itype_flight_helmet,
        itype_attached_ear_plugs_off,
        itype_makeshift_ear_plugs_off
    };

    const bool has_hearing_protection =
        who.cache_has_item_with( flag_DEAF ) || who.cache_has_item_with( flag_PARTIAL_DEAF ) ||
        who.has_flag( json_flag_DEAF ) || who.has_flag( json_flag_PARTIAL_DEAF ) ||
    who.has_item_with( [&]( const item & held_item ) {
        return transforms_into_hearing_protection.count( held_item.typeId() ) > 0;
    } );

    const bool immune = who.has_flag( json_flag_IMMUNE_HEARING_DAMAGE );
    const bool gun_is_quiet = gun_loc->has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ||
                              ccb::domains::items::gun_type( *( gun_loc ) ) == gun_type_type( "bow" ) ||
                              ccb::domains::items::gun_type( *( gun_loc ) ) == gun_type_type( "crossbow" );

    if( !has_hearing_protection && !immune && !gun_is_quiet ) {
        who.add_msg_if_player( m_bad,
                               _( "You need hearing protection, basic earplugs would do." ) );
        return false;
    }

    return true;
}

bool target_practice_activity_actor::get_round_qty()
{
    const std::optional<int> choice = ccb::sim::prompts::prompt_item_int(
                                          "p1_fish_target::round_qty", _( "How many rounds to fire?" ), 45, 0,
                                          _( "Enter the number of rounds (500 max):" ) );
    if( !choice ) {
        return false;
    }
    rounds_planned = std::min( *choice, 500 );
    return true;
}

bool target_practice_activity_actor::get_trajectory( Character &who )
{
    const int range = ccb::domains::items::gun_range( *( gun_loc ) );
    target_handler::trajectory traj = target_handler::mode_select_only( who, range );

    if( traj.empty() ) {
        return false;
    }

    const tripoint_bub_ms target_local = traj.back();

    map &here = target_map( who );
    target_position = here.get_abs( target_local );

    if( !who.sees( here, target_local ) ) {
        who.add_msg_if_player( m_bad, _( "You cannot see the target!" ) );
        return false;
    }

    if( rl_dist( who.pos_bub(), target_local ) < 5 ) {
        who.add_msg_if_player( m_bad, _( "You cannot practice shooting if target is this close." ) );
        return false;
    }

    return true;
}

bool target_practice_activity_actor::check_target_valid( Character &who )
{
    const int range = ccb::domains::items::gun_range( *( gun_loc ) );
    const int distance = rl_dist( who.pos_abs(), target_position );

    if( distance > range ) {
        who.add_msg_if_player( m_bad, _( "The target is out of range!" ) );
        return false;
    }

    map &here = target_map( who );
    const tripoint_bub_ms target_local = here.get_bub( target_position );

    if( !who.sees( here, target_local ) ) {
        who.add_msg_if_player( m_bad, _( "You cannot see the target!" ) );
        return false;
    }

    return true;
}

bool target_practice_activity_actor::finish_setup( player_activity &act, Character &who )
{
    const auto is_pending = [&]() {
        const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
        return cs != nullptr && cs->has_pending_choice();
    };
    if( !gun_loc ) {
        if( !get_gun( who ) ) {
            if( !is_pending() ) {
                act.set_to_null();
            }
            return false;
        }
        if( !check_character_and_gun( who ) ) {
            act.set_to_null();
            return false;
        }
    }
    if( rounds_planned <= 0 ) {
        if( !get_round_qty() ) {
            if( !is_pending() ) {
                act.set_to_null();
            }
            return false;
        }
    }
    if( !trajectory_chosen ) {
        if( !get_trajectory( who ) ) {
            if( !is_pending() ) {
                act.set_to_null();
            }
            return false;
        }
        trajectory_chosen = true;
    }
    if( !who.is_wielding( *gun_loc ) ) {
        if( !who.wield( gun_loc ) ) {
            if( !is_pending() ) {
                act.set_to_null();
            }
            return false;
        }
        // who.wield() invalidates location, so locate it back
        gun_loc = who.get_wielded_item();
    }

    map &here = target_map( who );
    tripoint_bub_ms target_local = here.get_bub( target_position );
    is_spinner_target = ( here.tr_at( target_local ).id == tr_target_spinner );

    if( is_spinner_target ) {
        who.add_msg_if_player( m_info,
                               _( "You begin target practice with a spinner target." ) );
    } else {
        who.add_msg_if_player( m_info, _( "You begin practicing your marksmanship." ) );
    }

    // Try to employ a follower as a coach
    const skill_id weapon_skill = ccb::domains::items::gun_skill( *( gun_loc.get_item() ) );
    npc *found_coach = find_coach( who, weapon_skill );
    if( found_coach ) {
        coach_id = found_coach->getID();
        who.add_msg_if_player( m_good, _( "%s offers to coach you during your practice." ),
                               found_coach->get_name() );
    }
    setup_complete = true;
    return true;
}

void target_practice_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = 1;
    act.moves_left = 1;
    if( !check_character( who ) ) {
        act.set_to_null();
        return;
    }
    finish_setup( act, who );
}

bool target_practice_activity_actor::check_weapon_valid( Character &who )
{
    item *gun = gun_loc.get_item();
    if( !gun ) {
        who.add_msg_if_player( m_bad, _( "Your weapon is no longer available." ) );
        return false;
    }

    if( !who.is_wielding( *gun ) ) {
        who.add_msg_if_player( m_bad, _( "You aren't holding your weapon anymore." ) );
        return false;
    }

    return true;
}

bool target_practice_activity_actor::attempt_reload( Character &who )
{
    // TODO(multimag): pocket_index defaults to -1; target practice cannot
    // pick a specific well on multi-well guns yet.
    item *gun = gun_loc.get_item();

    std::vector<item_location> ammo_locs;
    item_location reload_target = gun_loc;

    // Try to find compatible loaded magazines, or ammo for guns without detachable magazines
    ammo_locs = ccb::domains::character::find_ammo( who,  *gun, false, 3 );

    // Didn't find loaded magazines, try to find loose ammo for the magazine inside the gun
    if( ammo_locs.empty() && ccb::domains::items::magazine_current( *( gun ) ) ) {
        const item *mag = ccb::domains::items::magazine_current( *( gun ) );
        ammo_locs = ccb::domains::character::find_ammo( who,  *mag, false, 3 );
        reload_target = item_location( gun_loc, const_cast<item *>( mag ) );
    }

    if( ammo_locs.empty() ) {
        who.add_msg_if_player( m_bad, _( "You ran out of ammunition." ) );
        return false;
    }

    item_location ammo_loc = ammo_locs.front();
    item *ammo = ammo_loc.get_item();

    int quantity_to_reload = ccb::domains::items::ammo_capacity( *reload_target, ammo->ammo_type(),
                             false,
                             who.world() );

    if( !ccb::domains::items::reload( *( reload_target ),  who, ammo_loc, quantity_to_reload ) ) {
        who.add_msg_if_player( m_bad, _( "Failed to reload." ) );
        return false;
    }

    return true;
}

void target_practice_activity_actor::fire_shot( Character &who, player_activity &act )
{
    item *gun = gun_loc.get_item();
    map &here = target_map( who );
    tripoint_bub_ms target_local = here.get_bub( target_position );

    // Simulate max aim
    who.body_state().recoil = 0;

    int shots_fired = who.fire_gun( here, target_local, 1, *gun );

    if( shots_fired > 0 ) {
        rounds_fired++;
    } else {
        // Firing failed, check if it requires player attention to fix
        // otherwise it's a simple misfire that can be fixed by firing again
        if( ccb::domains::items::has_fault_of_type( *( gun ),  gun_mechanical_simple ) ) {
            finish( act, who );
        }
    }
}

void target_practice_activity_actor::show_flavor_message( Character &who,
        float effective_skill ) const
{
    if( ccb::sim::random::chance( who.world(),  2 ) ) {
        return;
    }

    if( effective_skill < 3.0f && ccb::sim::random::chance( who.world(),  2 ) ) {
        who.add_msg_if_player( m_warning,
                               SNIPPET.random_from_category( "target_practice_novice",
                                       who.world() ).value_or( translation() ).translated() );
    } else {
        who.add_msg_if_player( m_good,
                               SNIPPET.random_from_category( "target_practice_common",
                                       who.world() ).value_or( translation() ).translated() );
    }

    if( is_spinner_target && ccb::sim::random::chance( who.world(),  5 ) ) {
        who.add_msg_if_player( m_good,
                               SNIPPET.random_from_category( "target_practice_spinner",
                                       who.world() ).value_or( translation() ).translated() );
    }
}

npc *target_practice_activity_actor::find_coach( Character &who, const skill_id &weapon_skill )
{
    map &here = target_map( who );
    const float trainee_marksmanship_skill = who.get_skill_level( skill_gun );
    const float trainee_weapon_skill = who.get_skill_level( weapon_skill );

    std::vector<npc *> potential_coaches =
        ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
    who.world()->creatures()->get_npcs_if( [&]( const npc & npc ) {
        if( !npc.is_player_ally() || !npc.is_following() ) {
            return false;
        }

        if( !who.sees( here, npc ) || !npc.sees( here, who ) ) {
            return false;
        }

        const float npc_marksmanship_skill = npc.get_skill_level( skill_gun );
        const float npc_weapon_skill = npc.get_skill_level( weapon_skill );

        return npc_marksmanship_skill > trainee_marksmanship_skill ||
               npc_weapon_skill > trainee_weapon_skill;
    } ) : std::vector<npc *> {};

    npc *best_coach = nullptr;
    float best_coach_skill = 0.0f;

    // Find the best coach
    for( npc *coach : potential_coaches ) {
        const float coach_skill = coach->get_skill_level( skill_gun ) +
                                  coach->get_skill_level( weapon_skill );
        if( coach_skill > best_coach_skill ) {
            best_coach = coach;
            best_coach_skill = coach_skill;
        }
    }

    return best_coach;
}

void target_practice_activity_actor::apply_coaching( Character &who,
        const skill_id &weapon_skill )
{
    if( coach_id.is_valid() && who.world() != nullptr && who.world()->creatures() != nullptr ) {
        npc *coach_ptr = who.world()->creatures()->critter_by_id<npc>( coach_id );

        if( !coach_ptr ) {
            return;
        }

        const float coach_marksmanship_skill = coach_ptr->get_knowledge_level( skill_gun );
        const float coach_weapon_skill = coach_ptr->get_knowledge_level( weapon_skill );
        const float trainee_marksmanship_skill = who.get_skill_level( skill_gun );
        const float trainee_weapon_skill = who.get_skill_level( weapon_skill );

        // Scale the XP bonus based on the skill delta between the coach and trainee
        // 1XP (+20%) for each point of skill difference
        // For reference, the normal XP gain for 1 shot is 5XP, with a bonus 5XP for hitting a living target
        const int marksmanship_bonus = std::max( 0,
                                       static_cast<int>( coach_marksmanship_skill - trainee_marksmanship_skill ) );
        const int weapon_bonus = std::max( 0,
                                           static_cast<int>( coach_weapon_skill - trainee_weapon_skill ) );

        if( marksmanship_bonus > 0 ) {
            who.practice( skill_gun, marksmanship_bonus );
        }
        if( weapon_bonus > 0 ) {
            who.practice( weapon_skill, weapon_bonus );
        }

        // Show coaching flavour messages every ~10th shot
        if( !ccb::sim::random::chance( who.world(),  10 ) ) {
            return;
        }

        const std::string message_category = ( trainee_marksmanship_skill < 2.0f ||
                                               trainee_weapon_skill < 2.0f )
                                             ? "target_practice_coaching_beginner" : "target_practice_coaching_advanced";
        who.add_msg_if_player( m_good,
                               SNIPPET.random_from_category( message_category,
                                       who.world() ).value_or( translation() ).translated(),
                               coach_ptr->get_name() );
    }
}

void target_practice_activity_actor::apply_skill_modifiers( Character &who,
        const skill_id &weapon_skill, float effective_skill ) const
{
    // Boost XP gain from using spinner target by 2XP (+40%) when you're skilled, and by 0.5XP (+10%) when you're noob
    // For reference, the normal XP gain for 1 shot is 5XP, with a bonus 5XP for hitting a living target
    if( is_spinner_target ) {
        if( effective_skill > 4 ) {
            who.practice( weapon_skill, 2 );
            who.practice( skill_gun, 2 );
        } else if( ccb::sim::random::chance( who.world(),  2 ) ) {
            who.practice( weapon_skill, 1 );
            who.practice( skill_gun, 1 );
        }
    }

    // Give a hint every ~50 shots
    if( !is_spinner_target && ( effective_skill > 4 ) &&
        ccb::sim::random::chance( who.world(),  50 ) ) {
        who.add_msg_if_player( m_neutral,
                               _( "At your level, you could benefit from a spinner target to better refine your skills." ) );
    }
}

void target_practice_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !setup_complete && !finish_setup( act, who ) ) {
        return;
    }
    if( !check_weapon_valid( who ) ) {
        finish( act, who );
        who.add_msg_if_player( m_bad, _( "Your weapon is gone!" ) );
        return;
    }

    // Process artificial/flavor delay between shots
    if( delay_between_shots > 0 ) {
        const int moves_this_turn = std::min( delay_between_shots, who.get_moves() );
        delay_between_shots -= moves_this_turn;
        who.mod_moves( -moves_this_turn );
        return;
    }

    // Fired the planned amount of rounds? C'est fini
    if( rounds_fired >= rounds_planned ) {
        finish( act, who );
        return;
    }

    // Need a reload?
    item *gun = gun_loc.get_item();
    if( gun->ammo_remaining() == 0 ) {
        if( !attempt_reload( who ) ) {
            who.add_msg_if_player( m_info,
                                   _( "You finish your target practice session because you've run out of ammo." ) );
            finish( act, who );
            return;
        }
    }

    if( !check_target_valid( who ) ) {
        finish( act, who );
        return;
    }

    const skill_id &weapon_skill = ccb::domains::items::gun_skill( *( gun ) );
    const float effective_skill = who.get_skill_level( weapon_skill ) +
                                  ( who.get_skill_level( skill_gun ) * 0.5f );
    apply_coaching( who, weapon_skill );
    apply_skill_modifiers( who, weapon_skill, effective_skill );
    show_flavor_message( who, effective_skill );
    fire_shot( who, act );

    // Artificial delay between shots; 100 = 1 second
    constexpr int base_delay = 2000;

    delay_between_shots = base_delay;
}

void target_practice_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( m_good, _( "You finish your target practice session." ) );
    who.add_msg_if_player( m_info, _( "Rounds fired: %d/%d" ), rounds_fired, rounds_planned );

    act.set_to_null();
}

void target_practice_activity_actor::canceled( player_activity &act, Character &who )
{
    finish( act, who );
}

std::string target_practice_activity_actor::get_progress_message( const player_activity &,
        const Character & ) const
{
    if( rounds_planned >= 0 ) {
        return string_format( _( "%d / %d rounds" ), rounds_fired, rounds_planned );
    }
    return string_format( _( "%d rounds" ), rounds_fired );
}

void target_practice_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "gun_loc", gun_loc );
    jsout.member( "target_position", target_position );
    jsout.member( "rounds_planned", rounds_planned );
    jsout.member( "rounds_fired", rounds_fired );
    jsout.member( "delay_between_shots", delay_between_shots );
    jsout.member( "coach_id", coach_id );
    jsout.member( "is_spinner_target", is_spinner_target );

    jsout.end_object();
}

std::unique_ptr<activity_actor> target_practice_activity_actor::deserialize( JsonValue &jsin )
{
    target_practice_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "gun_loc", actor.gun_loc );
    data.read( "target_position", actor.target_position );
    data.read( "rounds_planned", actor.rounds_planned );
    data.read( "rounds_fired", actor.rounds_fired );
    data.read( "delay_between_shots", actor.delay_between_shots );
    data.read( "coach_id", actor.coach_id );
    data.read( "is_spinner_target", actor.is_spinner_target );
    actor.trajectory_chosen = true;
    actor.setup_complete = true;

    return actor.clone();
}

std::unique_ptr<activity_actor> multi_fish_activity_actor::deserialize( JsonValue &jsin )
{
    multi_fish_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

