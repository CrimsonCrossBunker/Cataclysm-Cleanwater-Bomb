#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodygraph.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/movement/climbing.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_actions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/game/sim_world.h"

static const climbing_aid_id climbing_aid_default( "default" );
static const flag_id json_flag_SPLINT( "SPLINT" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const skill_id skill_firstaid( "firstaid" );

namespace
{

enum npc_menu_choices : int {
    npc_choice_talk = 0,
    npc_choice_swap_pos,
    npc_choice_push,
    npc_choice_tap_shoulder,
    npc_choice_help_with_task,
    npc_choice_pass_item,
    npc_choice_high_five,
    npc_choice_examine_wounds,
    npc_choice_examine_status,
    npc_choice_use_item,
    npc_choice_sort_armor,
    npc_choice_attack,
    npc_choice_disarm,
    npc_choice_steal,
    npc_choice_trade
};

struct npc_menu_entry {
    int retval;
    bool enabled;
    std::string id;
    std::string label;
};

std::vector<npc_menu_entry> build_npc_menu_options(
    const Character &u, const npc &who, const bool obeys )
{
    std::vector<npc_menu_entry> entries;
    const ccb::sim::WorldRuntime *const world = u.world();
    const ccb::sim::session::IMpSessionHooks *const hooks =
        world != nullptr ? world->mp_hooks() : nullptr;
    const bool partner_npc = hooks != nullptr &&
                             hooks->is_partner_npc( *world, who.getID().get_value() );
    if( !partner_npc ) {
        entries.push_back( { npc_choice_talk, true, "talk", _( "Talk" ) } );
    }
    entries.push_back( { npc_choice_swap_pos, obeys && !who.is_mounted() && !u.is_mounted(), "swap_pos", _( "Swap positions" ) } );
    entries.push_back( { npc_choice_push, ( debug_mode || ( !who.is_enemy() && !who.in_sleep_state() ) ) && !who.is_mounted(), "push", _( "Push away" ) } );
    const bool mp_active = hooks != nullptr &&
                           ( hooks->is_client_mode( *world ) || hooks->is_hosting( *world ) );
    if( mp_active && partner_npc &&
        hooks->is_partner_in_wait_activity( *world, who.getID().get_value() ) ) {
        entries.push_back( { npc_choice_tap_shoulder, true, "tap_shoulder", _( "Tap on shoulder" ) } );
    }
    if( mp_active && partner_npc &&
        hooks->partner_activity_accepts_help( *world, who.getID().get_value() ) &&
        !u.mind().activity ) {
        entries.push_back( { npc_choice_help_with_task, true, "help_with_task", _( "Help with task" ) } );
    }
    if( mp_active && partner_npc ) {
        entries.push_back( { npc_choice_pass_item, true, "pass_item", _( "Pass item" ) } );
        entries.push_back( { npc_choice_high_five, true, "high_five", _( "High five" ) } );
    }
    entries.push_back( { npc_choice_examine_wounds, true, "examine_wounds", _( "Examine wounds" ) } );
    entries.push_back( { npc_choice_examine_status, true, "examine_status", _( "Examine status" ) } );
    entries.push_back( { npc_choice_use_item, true, "use_item", _( "Use item on" ) } );
    if( !partner_npc ) {
        entries.push_back( { npc_choice_sort_armor, true, "sort_armor", _( "Sort armor" ) } );
        entries.push_back( { npc_choice_attack, true, "attack", _( "Attack" ) } );
    }
    if( !who.is_player_ally() ) {
        entries.push_back( { npc_choice_disarm, who.is_armed(), "disarm", _( "Disarm" ) } );
        entries.push_back( { npc_choice_steal, !who.is_enemy(), "steal", _( "Steal" ) } );
    } else {
        entries.push_back( { npc_choice_trade, true, "trade", _( "Trade" ) } );
    }

    return entries;
}

void handle_npc_menu_displacement( ccb::sim::WorldRuntime &wr, npc &who, const int choice,
                                   const bool obeys )
{
    Character &u = ccb::internal::game_split::sim_world_ref( wr ).u;
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool mp_partner = hooks != nullptr && hooks->is_client_mode( wr ) &&
                            hooks->is_partner_npc( wr, who.getID().get_value() );
    if( choice == npc_choice_swap_pos ) {
        if( !ccb::domains::game::prompt_dangerous_tile( wr, who.pos_bub() ) ) {
            return;
        }
        if( u.get_grab_type() != object_type::NONE ) {
            ccb::sim::messages::push( u.world(),  _( "You cannot swap places while grabbing something." ) );
        } else {
            if( mp_partner ) {
                ccb::sim::messages::push( u.world(),  _( "You swap places with %s." ), who.get_name() );
                hooks->client_send_partner_action( wr, "swap_with_partner", who.getID().get_value() );
                u.mod_moves( -200 );
            } else {
                ccb::sim::messages::push( u.world(),  _( "You swap places with %s." ), who.get_name() );
                ccb::domains::game::swap_critters( wr, u, who );
                u.mod_moves( -200 );
                if( hooks != nullptr && hooks->is_hosting( wr ) &&
                    hooks->is_partner_npc( wr, who.getID().get_value() ) ) {
                    hooks->mark_partner_swap_pending( wr, who.getID().get_value() );
                }
            }
        }
        return;
    }
    if( !obeys ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                u.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "game::npc_push",
                    string_format( _( "%s may be upset by this.  Continue?" ), who.identity().name ),
                    false ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return;
        }
        npc_opinion &attitude = who.op_of_u;
        attitude.anger += 3;
        attitude.trust -= 3;
        attitude.value -= 1;
        who.form_opinion( u );
    }
    if( mp_partner ) {
        ccb::sim::messages::push( u.world(),  _( "You push %s." ), who.get_name() );
        hooks->client_send_partner_action( wr, "push_partner", who.getID().get_value() );
        u.mod_moves( -20 );
    } else {
        const tripoint_bub_ms oldpos = who.pos_bub();
        who.move_away_from( u.pos_bub(), true );
        u.mod_moves( -20 );
        if( oldpos != who.pos_bub() ) {
            ccb::sim::messages::push( u.world(),  _( "%s moves out of the way." ), who.get_name() );
            if( hooks != nullptr && hooks->is_hosting( wr ) &&
                hooks->is_partner_npc( wr, who.getID().get_value() ) ) {
                hooks->mark_partner_push_pending( wr, who.getID().get_value() );
            }
        } else {
            ccb::sim::messages::push( u.world(),  m_warning, _( "%s has nowhere to go!" ), who.get_name() );
        }
    }
}

bool handle_npc_menu_use_item( Character &u, npc &who )
{
    static const std::string heal_string( "heal" );
    const auto will_accept = [&who]( const item & it ) {
        if( it.has_flag( json_flag_SPLINT ) && who.can_wear( it ).success() ) {
            return true;
        }
        const use_function *use_fun = it.get_use( heal_string );
        if( use_fun == nullptr ) {
            return false;
        }
        const iuse_actor *actor = use_fun->get_actor_ptr();
        return actor != nullptr &&
               actor->is_healing_actor() &&
               actor->healing_limb_power() >= 0 &&
               actor->healing_head_power() >= 0 &&
               actor->healing_torso_power() >= 0;
    };
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( const item_location &cand : u.all_items_loc() ) {
        if( cand && will_accept( *cand ) ) {
            opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    item_location loc;
    if( !candidates.empty() ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                u.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "game::npc_use_item", _( "Use which item?" ), std::move( opts ) ) );
        if( ans == nullptr ) {
            return false;
        }
        if( !ans->cancelled ) {
            if( ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<size_t>( *ans->selected_index ) < candidates.size() ) {
                loc = candidates[*ans->selected_index];
            } else if( !ans->selected_id.empty() ) {
                for( size_t i = 0; i < opts.size(); ++i ) {
                    if( opts[i].id == ans->selected_id ) {
                        loc = candidates[i];
                        break;
                    }
                }
            }
        }
    }
    if( !loc ) {
        ccb::sim::messages::push( u.world(),  _( "Never mind" ) );
        return false;
    }
    item &used = *loc;
    if( used.has_flag( json_flag_SPLINT ) ) {
        std::string reason = _( "Nope." );
        if( who.wear_if_wanted( used, reason ) ) {
            u.i_rem( &used );
        }
    } else {
        if( u.invoke_item( &used, heal_string, who.pos_bub() ) ) {
            u.mod_moves( -300 );
        }
    }
    return true;
}

void handle_npc_menu_examine_and_combat( Character &u, npc &who, const int choice )
{
    if( choice == npc_choice_examine_wounds ) {
        float prof_bonus = u.get_skill_level( skill_firstaid );
        prof_bonus = u.has_proficiency( proficiency_prof_wound_care ) ? prof_bonus + 1 : prof_bonus;
        prof_bonus = u.has_proficiency( proficiency_prof_wound_care_expert ) ? prof_bonus + 2 : prof_bonus;
        const bool precise = prof_bonus * 4 + u.get_per() >= 20;
        ccb::domains::character::body_window( who, _( "Limbs of: " ) + who.disp_name(), true, precise,
                                              0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f );
    } else if( choice == npc_choice_examine_status ) {
        if( debug_mode || who.op_of_u.trust >= 5 || who.is_friendly( u ) ||
            who.in_sleep_state() ) {
            ccb::sim::prompts::show_bodygraph( who, "" );
        } else {
            who.say( SNIPPET.random_from_category( "<no>", u.world() ).value_or( translation() ).translated() );
        }
    } else if( choice == npc_choice_sort_armor ) {
        if( who.is_hallucination() ) {
            who.say( SNIPPET.random_from_category( "<no>", u.world() ).value_or( translation() ).translated() );
        } else {
            ccb::sim::prompts::sort_armor_ui( who );
            u.mod_moves( -100 );
        }
    } else if( choice == npc_choice_attack ) {
        bool proceed = who.is_enemy();
        if( !proceed ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    u.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "game::npc_attack", _( "You may be attacked!  Proceed?" ), false ) );
            proceed = ans != nullptr && !ans->cancelled && ans->confirmed;
        }
        if( proceed ) {
            if( u.world() != nullptr && u.world()->mp_hooks() != nullptr &&
                u.world()->mp_hooks()->is_client_mode( *u.world() ) ) {
                const tripoint_bub_ms target_bub = who.pos_bub();
                u.world()->mp_hooks()->client_request_melee(
                    *u.world(),
                    ccb::protocol::world_coord{ target_bub.x(), target_bub.y(), target_bub.z() },
                    ccb::protocol::MeleeActionKind::strike );
            } else {
                u.melee_attack( who, true );
                who.on_attacked( u );
            }
        }
    } else if( choice == npc_choice_disarm ) {
        bool proceed = who.is_enemy();
        if( !proceed ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    u.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "game::npc_disarm", _( "You may be attacked!  Proceed?" ), false ) );
            proceed = ans != nullptr && !ans->cancelled && ans->confirmed;
        }
        if( proceed ) {
            ccb::domains::character::disarm_npc( u, who );
        }
    } else if( choice == npc_choice_steal ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                u.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "game::npc_steal", _( "You may be attacked!  Proceed?" ), false ) );
        if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
            ccb::domains::character::steal_from_npc( u, who );
        }
    } else if( choice == npc_choice_trade ) {
        if( who.is_hallucination() ) {
            who.say( SNIPPET.random_from_category( "<hallu_dont_trade>", u.world() ).value_or(
                         translation() ).translated() );
        } else {
            npc_trading::trade( who, 0, _( "Trade" ) );
        }
    }
}

} // namespace

namespace ccb::domains::game
{

bool npc_menu( ccb::sim::WorldRuntime &wr, npc &who )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !ccb::sim::scripting::domain_script_port( &wr ).begin_native_npc_interaction(
            sw.u, who ) ) {
        return false;
    }

    const bool obeys = debug_mode || ( who.is_friendly( sw.u ) && !who.in_sleep_state() );
    const std::vector<npc_menu_entry> entries = build_npc_menu_options( sw.u, who, obeys );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const npc_menu_entry &entry : entries ) {
        options.push_back( { entry.id, entry.label, entry.enabled } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            &wr,
            ccb::protocol::ChoiceSpec::select_one(
                "game::npc_menu", string_format( _( "What to do with %s?" ), who.disp_name() ),
                std::move( options ), true ) );
    if( ans == nullptr || ans->cancelled ) {
        return true;
    }
    int choice = -1;
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < entries.size() &&
        entries[*ans->selected_index].enabled ) {
        choice = entries[*ans->selected_index].retval;
    } else if( !ans->selected_id.empty() ) {
        for( const npc_menu_entry &entry : entries ) {
            if( entry.enabled && entry.id == ans->selected_id ) {
                choice = entry.retval;
                break;
            }
        }
    }
    if( choice < 0 ) {
        return true;
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool mp_partner = hooks != nullptr && hooks->is_client_mode( wr ) &&
                            hooks->is_partner_npc( wr, who.getID().get_value() );
    if( choice == npc_choice_talk ) {
        ccb::domains::character::talk_to( sw.u, talker::create( who ) );
    } else if( choice == npc_choice_swap_pos || choice == npc_choice_push ) {
        handle_npc_menu_displacement( wr, who, choice, obeys );
    } else if( choice == npc_choice_tap_shoulder ) {
        if( mp_partner ) {
            ccb::sim::messages::push( who.world(),  _( "You tap %s on the shoulder." ), who.get_name() );
            hooks->client_send_partner_action( wr, "tap_partner", who.getID().get_value() );
            sw.u.mod_moves( -10 );
        } else if( hooks != nullptr && hooks->is_hosting( wr ) &&
                   hooks->is_partner_npc( wr, who.getID().get_value() ) ) {
            const std::string name = who.get_name();
            if( hooks->tap_waiting_partner( sw.u, who ) ) {
                ccb::sim::messages::push( who.world(),  _( "You tap %s on the shoulder." ), name );
                sw.u.mod_moves( -10 );
            }
        }
    } else if( choice == npc_choice_help_with_task ) {
        if( hooks != nullptr && hooks->start_helping_partner( wr, who.getID().get_value() ) ) {
            ccb::sim::messages::push( who.world(),  m_info, _( "You join %s to help with their task." ),
                                      who.identity().name );
        }
    } else if( choice == npc_choice_pass_item ) {
        if( hooks != nullptr ) {
            hooks->mp_handle_pass_item( wr, who.getID().get_value() );
        }
    } else if( choice == npc_choice_high_five ) {
        if( hooks != nullptr ) {
            hooks->mp_high_five( wr, who.getID().get_value() );
        }
    } else if( choice == npc_choice_use_item ) {
        return handle_npc_menu_use_item( sw.u, who );
    } else {
        handle_npc_menu_examine_and_combat( sw.u, who, choice );
    }

    return true;
}

} // namespace ccb::domains::game
// These helpers map climbing aid IDs to/from integers for use as return values in menu list.
//   The integers are offset by 4096 to avoid collision with other options (see iexamine::ledge)
static int climb_affordance_menu_encode( const climbing_aid_id &aid_id )
{
    return 0x1000 + int_id<climbing_aid>( aid_id ).to_i();
}
static bool climb_affordance_menu_decode( int retval, climbing_aid_id &aid_id )
{
    int_id< climbing_aid > as_int_id( retval - 0x1000 );
    if( as_int_id.is_valid() ) {
        aid_id = as_int_id.id();
        return true;
    }
    return false;
}

std::vector<ccb::internal::game_split::climb_down_option_entry>
ccb::internal::game_split::collect_climb_down_options( Character &you,
        const tripoint_bub_ms &examp )
{
    std::vector<ccb::internal::game_split::climb_down_option_entry> entries;
    ccb::sim::WorldRuntime *const world = you.world();
    if( world == nullptr ) {
        return entries;
    }
    map &here = world->active_map_context() != nullptr ? world->current_map() :
                *world->primary_map();

    if( !ccb::domains::maps::valid_move( here,  you.pos_bub(), examp, false, true ) ) {
        return entries;
    }

    const climbing_aid::fall_scan fall( *world, examp );
    add_msg_debug( debugmode::DF_IEXAMINE, "Ledge height %d", fall.height );
    if( fall.height == 0 ) {
        you.add_msg_if_player( _( "You can't climb down there." ) );
        return entries;
    }

    const std::string target_disp_name = here.disp_name( fall.pos_furniture_or_floor() );
    climbing_aid::condition_list conditions = climbing_aid::detect_conditions( you, examp );
    climbing_aid::aid_list aids = climbing_aid::list( conditions );

    {
        add_msg_debug( debugmode::DF_IEXAMINE, "Climbing aid conditions: %d", conditions.size() );
        for( climbing_aid::condition &cond : conditions ) {
            add_msg_debug( debugmode::DF_IEXAMINE, cond.category_string() + ": " + cond.flag );
        }
        add_msg_debug( debugmode::DF_IEXAMINE, "Climbing aids available: %d", aids.size() );
        for( const climbing_aid *aid : climbing_aid::list_all( conditions ) ) {
            add_msg_debug( debugmode::DF_IEXAMINE, "#%d %s: %s (%s)",
                           climb_affordance_menu_encode( aid->id ), aid->id.str(),
                           aid->down.menu_text.translated(), target_disp_name );
        }
        add_msg_debug( debugmode::DF_IEXAMINE, "%d-level drop; %d until furniture; %d until creature.",
                       fall.height, fall.height_until_furniture, fall.height_until_creature );
    }

    for( const climbing_aid *aid : aids ) {
        const int effective_max_height = ccb::internal::game_split::effective_vehicle_ladder_climb_height(
                                             *aid, conditions,
                                             aid->down.max_height );
        bool enable_aid = true;
        if( aid->down.deploys_furniture() &&
            fall.height_until_furniture < std::min( fall.height, effective_max_height ) ) {
            enable_aid = false;
        }
        if( !aid->down.allow_remaining_height && effective_max_height < fall.height ) {
            enable_aid = false;
        }

        int hotkey = aid->down.menu_hotkey;
        if( hotkey == 0 ) {
            hotkey = 'c';
        }

        const std::string text_translated = enable_aid ?
                                            aid->down.menu_text.translated() : aid->down.menu_cant.translated();
        entries.push_back( {
            climb_affordance_menu_encode( aid->id ),
            enable_aid,
            hotkey,
            string_format( text_translated, target_disp_name )
        } );
    }
    return entries;
}

namespace ccb::domains::game
{

bool climb_down_menu_pick( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp, int retval )
{
    climbing_aid_id aid_id = climbing_aid_default;

    if( climb_affordance_menu_decode( retval, aid_id ) ) {
        climb_down_using( wr, ccb::internal::game_split::sim_world_ref( wr ).u, examp, aid_id,
                          false, false );
        return true;
    } else {
        return false;
    }
}

} // namespace ccb::domains::game
