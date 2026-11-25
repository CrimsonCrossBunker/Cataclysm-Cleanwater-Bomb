#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "bodygraph.h"
#include "butchery.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "climbing.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "debug_capture.h"
#include "dialogue.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
#include "input_context.h"
#include "inventory.h"
#include "item.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "line.h"
#include "live_view.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "monexamine.h"
#include "mongroup.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "npc.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "panels.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "scent_map.h"
#include "sounds.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "ui_helpers.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "worldfactory.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

static const climbing_aid_id climbing_aid_default( "default" );
static const flag_id json_flag_SPLINT( "SPLINT" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const skill_id skill_firstaid( "firstaid" );
static const trait_id trait_NPC_STARTING_NPC( "NPC_STARTING_NPC" );
static const trait_id trait_NPC_STATIC_NPC( "NPC_STATIC_NPC" );

namespace
{
struct npc_dist_to_player {
    const tripoint_abs_omt ppos{};
    npc_dist_to_player() : ppos( get_player_character().pos_abs_omt() ) { }
    // Operator overload required to leverage sort API.
    bool operator()( const shared_ptr_fast<npc> &a,
                     const shared_ptr_fast<npc> &b ) const {
        const tripoint_abs_omt apos = a->pos_abs_omt();
        const tripoint_abs_omt bpos = b->pos_abs_omt();
        return square_dist( ppos.xy(), apos.xy() ) <
               square_dist( ppos.xy(), bpos.xy() );
    }
};
} // namespace

void game::disp_NPCs()
{
    map &here = get_map();

    const tripoint_abs_omt ppos = u.pos_abs_omt();
    const tripoint_bub_ms lpos = u.pos_bub();
    const int scan_range = 120;
    std::vector<shared_ptr_fast<npc>> npcs = overmap_buffer.get_npcs_near_player( scan_range );
    std::sort( npcs.begin(), npcs.end(), npc_dist_to_player() );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        ( void )ccb::core::try_headless_notify_popup(
            "game::disp_NPCs",
            string_format(
                _( "Your overmap position: %s\nYour local position: %s\nTotal NPCs within %d OMTs: %d." ),
                ppos.to_string(), lpos.to_string(), scan_range, npcs.size() ) );
        return;
    }

    catacurses::window w;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        ui_helpers::full_screen_window( ui, &w );
    } );
    ui.mark_resize();
    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w );
        mvwprintz( w, point::zero, c_white, _( "Your overmap position: %s" ), ppos.to_string() );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w, point( 0, 1 ), c_white, _( "Your local position: %s" ), lpos.to_string() );
        size_t i;
        int static_npc_count = 0;
        for( i = 0; i < npcs.size(); i++ ) {
            if(
                npcs[i]->has_trait( trait_NPC_STARTING_NPC ) || npcs[i]->has_trait( trait_NPC_STATIC_NPC ) ) {
                static_npc_count++;
            }
        }
        mvwprintz( w, point( 0, 2 ), c_white, _( "Total NPCs within %d OMTs: %d.  %d are static NPCs." ),
                   scan_range, npcs.size(), static_npc_count );
        for( i = 0; i < 20 && i < npcs.size(); i++ ) {
            const tripoint_abs_omt apos = npcs[i]->pos_abs_omt();
            mvwprintz( w, point( 0, i + 4 ), c_white, "%s: %s", npcs[i]->get_name(),
                       apos.to_string() );
        }
        wattron( w, c_white );
        for( const monster &m : all_monsters() ) {
            const tripoint_bub_ms m_pos = m.pos_bub( here );
            mvwprintw( w, point( 0, i + 4 ), "%s: %d, %d, %d", m.name(),
                       m_pos.x(), m_pos.y(), m.posz() );
            ++i;
        }
        wattroff( w, c_white );
        wnoutrefresh( w );
    } );

    input_context ctxt( "DISP_NPCS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    bool stop = false;
    while( !stop ) {
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "CONFIRM" || action == "QUIT" ) {
            stop = true;
        }
    }
}
bool game::npc_menu( npc &who )
{
    if( !cata::lua_platform::begin_native_npc_interaction(
            u, who ) ) {
        return false;
    }

    enum choices : int {
        talk = 0,
        swap_pos,
        push,
        tap_shoulder,
        help_with_task,
        pass_item,
        high_five,
        examine_wounds,
        examine_status,
        use_item,
        sort_armor,
        attack,
        disarm,
        steal,
        trade
    };

    const bool obeys = debug_mode || ( who.is_friendly( u ) && !who.in_sleep_state() );
    const std::string title = string_format( _( "What to do with %s?" ), who.disp_name() );

    struct npc_menu_entry {
        int retval;
        bool enabled;
        int hotkey;
        std::string id;
        std::string label;
    };
    std::vector<npc_menu_entry> entries;
#ifdef MP_ENABLED
    if( !cata_mp::is_partner_npc( who.getID() ) ) {
#endif
        entries.push_back( { talk, true, 't', "talk", _( "Talk" ) } );
#ifdef MP_ENABLED
    }
#endif
    entries.push_back( { swap_pos, obeys && !who.is_mounted() && !u.is_mounted(), 's', "swap_pos", _( "Swap positions" ) } );
    entries.push_back( { push, ( debug_mode || ( !who.is_enemy() && !who.in_sleep_state() ) ) && !who.is_mounted(), 'p', "push", _( "Push away" ) } );
#ifdef MP_ENABLED
    if( ( cata_mp::is_client_mode() || cata_mp::is_hosting() ) &&
        cata_mp::is_partner_npc( who.getID() ) &&
        cata_mp::is_partner_in_wait_activity( who.getID() ) ) {
        entries.push_back( { tap_shoulder, true, 't', "tap_shoulder", _( "Tap on shoulder" ) } );
    }
    if( ( cata_mp::is_client_mode() || cata_mp::is_hosting() ) &&
        cata_mp::is_partner_npc( who.getID() ) &&
        cata_mp::partner_activity_accepts_help( who.getID() ) &&
        !u.activity ) {
        entries.push_back( { help_with_task, true, 'h', "help_with_task", _( "Help with task" ) } );
    }
    if( ( cata_mp::is_client_mode() || cata_mp::is_hosting() ) &&
        cata_mp::is_partner_npc( who.getID() ) ) {
        entries.push_back( { pass_item, true, 'g', "pass_item", _( "Pass item" ) } );
        entries.push_back( { high_five, true, 'f', "high_five", _( "High five" ) } );
    }
#endif
    entries.push_back( { examine_wounds, true, 'w', "examine_wounds", _( "Examine wounds" ) } );
    entries.push_back( { examine_status, true, 'e', "examine_status", _( "Examine status" ) } );
    entries.push_back( { use_item, true, 'i', "use_item", _( "Use item on" ) } );
#ifdef MP_ENABLED
    const bool partner = cata_mp::is_partner_npc( who.getID() );
    if( !partner ) {
#endif
        entries.push_back( { sort_armor, true, 'r', "sort_armor", _( "Sort armor" ) } );
        entries.push_back( { attack, true, 'a', "attack", _( "Attack" ) } );
#ifdef MP_ENABLED
    }
#endif
    if( !who.is_player_ally() ) {
        entries.push_back( { disarm, who.is_armed(), 'd', "disarm", _( "Disarm" ) } );
        entries.push_back( { steal, !who.is_enemy(), 'S', "steal", _( "Steal" ) } );
    } else {
        entries.push_back( { trade, true, 'b', "trade", _( "Trade" ) } );
    }

    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const npc_menu_entry &entry : entries ) {
            options.push_back( { entry.retval, entry.id, entry.label, entry.enabled } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "game::npc_menu", title, options, true ) ) {
            if( ccb::internal::game_split::is_valid_headless_choice( options, *chosen ) ) {
                choice = *chosen;
            }
        }
    } else {
        uilist amenu;
        amenu.text = title;
        for( const npc_menu_entry &entry : entries ) {
            amenu.addentry( entry.retval, entry.enabled, entry.hotkey, entry.label );
        }
        amenu.query();
        choice = amenu.ret;
    }
#ifdef MP_ENABLED
    const bool mp_partner = cata_mp::is_client_mode() &&
                            cata_mp::is_partner_npc( who.getID() );
#endif
    if( choice == talk ) {
        u.talk_to( get_talker_for( who ) );
    } else if( choice == swap_pos ) {
        if( !prompt_dangerous_tile( who.pos_bub() ) ) {
            return true;
        }
        if( u.get_grab_type() != object_type::NONE ) {
            add_msg( _( "You cannot swap places while grabbing something." ) );
        } else {
#ifdef MP_ENABLED
            if( mp_partner ) {
                add_msg( _( "You swap places with %s." ), who.get_name() );
                cata_mp::client_send( cata_mp::client_partner_action( "swap_with_partner", who.getID() ) );
                cata_mp::client_mark_action_sent();
                u.mod_moves( -200 );
            } else {
#endif
                // TODO: Make NPCs protest when displaced onto dangerous crap
                add_msg( _( "You swap places with %s." ), who.get_name() );
                swap_critters( u, who );
                // TODO: Make that depend on stuff
                u.mod_moves( -200 );
#ifdef MP_ENABLED
                if( cata_mp::is_hosting() && cata_mp::is_partner_npc( who.getID() ) ) {
                    cata_mp::mark_partner_swap_pending( who.getID() );
                }
            }
#endif
        }
    } else if( choice == push ) {
        if( !obeys ) {
            if( !ccb::internal::game_split::confirm_yn_or_headless( "game::npc_push",
                    string_format( _( "%s may be upset by this.  Continue?" ),
                                   who.name ) ) ) {
                return true;
            }
            npc_opinion &attitude = who.op_of_u;
            attitude.anger += 3;
            attitude.trust -= 3;
            attitude.value -= 1;
            who.form_opinion( u );

        }
#ifdef MP_ENABLED
        if( mp_partner ) {
            add_msg( _( "You push %s." ), who.get_name() );
            cata_mp::client_send( cata_mp::client_partner_action( "push_partner", who.getID() ) );
            cata_mp::client_mark_action_sent();
            u.mod_moves( -20 );
        } else {
#endif
            // TODO: Make NPCs protest when displaced onto dangerous crap
            tripoint_bub_ms oldpos = who.pos_bub();
            who.move_away_from( u.pos_bub(), true );
            u.mod_moves( -20 );
            if( oldpos != who.pos_bub() ) {
                add_msg( _( "%s moves out of the way." ), who.get_name() );
#ifdef MP_ENABLED
                if( cata_mp::is_hosting() && cata_mp::is_partner_npc( who.getID() ) ) {
                    cata_mp::mark_partner_push_pending( who.getID() );
                }
#endif
            } else {
                add_msg( m_warning, _( "%s has nowhere to go!" ), who.get_name() );
            }
#ifdef MP_ENABLED
        }
#endif
    } else if( choice == tap_shoulder ) {
#ifdef MP_ENABLED
        if( mp_partner ) {
            add_msg( _( "You tap %s on the shoulder." ), who.get_name() );
            cata_mp::client_send( cata_mp::client_partner_action( "tap_partner", who.getID() ) );
            cata_mp::client_mark_action_sent();
            u.mod_moves( -10 );
        } else if( cata_mp::is_hosting() && cata_mp::is_partner_npc( who.getID() ) ) {
            const std::string name = who.get_name();
            if( cata_mp::tap_waiting_partner( u, who ) ) {
                add_msg( _( "You tap %s on the shoulder." ), name );
                u.mod_moves( -10 );
            }
        }
#endif
    } else if( choice == help_with_task ) {
#ifdef MP_ENABLED
        if( cata_mp::start_helping_partner( who.getID() ) ) {
            add_msg( m_info, _( "You join %s to help with their task." ), who.name );
        }
#endif
    } else if( choice == pass_item ) {
#ifdef MP_ENABLED
        cata_mp::mp_handle_pass_item( who.getID() );
#endif
    } else if( choice == high_five ) {
#ifdef MP_ENABLED
        cata_mp::mp_high_five( who.getID() );
#endif
    } else if( choice == examine_wounds ) {
        ///\EFFECT_PER slightly increases precision when examining NPCs' wounds
        ///\EFFECT_FIRSTAID increases precision when examining NPCs' wounds
        float prof_bonus = u.get_skill_level( skill_firstaid );
        prof_bonus = u.has_proficiency( proficiency_prof_wound_care ) ? prof_bonus + 1 : prof_bonus;
        prof_bonus = u.has_proficiency( proficiency_prof_wound_care_expert ) ? prof_bonus + 2 : prof_bonus;
        const bool precise = prof_bonus * 4 + u.get_per() >= 20;
        who.body_window( _( "Limbs of: " ) + who.disp_name(), true, precise, 0, 0, 0, 0.0f, 0.0f, 0.0f,
                         0.0f, 0.0f );
    } else if( choice == examine_status ) {
        if( debug_mode || ( who.is_npc() && ( who.as_npc()->op_of_u.trust >= 5 ||
                                              who.is_friendly( u ) ) ) ||
            who.in_sleep_state() ) {
            display_bodygraph( who );
        } else {
            who.say( SNIPPET.random_from_category( "<no>" ).value_or( translation() ).translated() );
        }
    } else if( choice == use_item ) {
        static const std::string heal_string( "heal" );
        const auto will_accept = [&who]( const item & it ) {
            if( it.has_flag( json_flag_SPLINT ) && who.can_wear( it ).success() ) {
                return true;
            }
            const use_function *use_fun = it.get_use( heal_string );
            if( use_fun == nullptr ) {
                return false;
            }

            const auto *actor = dynamic_cast<const heal_actor *>( use_fun->get_actor_ptr() );

            return actor != nullptr &&
                   actor->limb_power >= 0 &&
                   actor->head_power >= 0 &&
                   actor->torso_power >= 0;
        };
        item_location loc = game_menus::inv::titled_filter_menu( will_accept, u, _( "Use which item?" ) );

        if( !loc ) {
            add_msg( _( "Never mind" ) );
            return false;
        }
        item &used = *loc;
        if( used.has_flag( json_flag_SPLINT ) ) {
            std::string reason = _( "Nope." );
            if( who.wear_if_wanted( used, reason ) ) {
                u.i_rem( &used );
            }
        } else {
            bool did_use = u.invoke_item( &used, heal_string, who.pos_bub() );
            if( did_use ) {
                // Note: exiting a body part selection menu counts as use here
                u.mod_moves( -300 );
            }
        }
    } else if( choice == sort_armor ) {
        if( who.is_hallucination() ) {
            who.say( SNIPPET.random_from_category( "<no>" ).value_or( translation() ).translated() );
        } else {
            who.worn.sort_armor( who );
            u.mod_moves( -100 );
        }
    } else if( choice == attack ) {
        if( who.is_enemy() || ccb::internal::game_split::confirm_yn_or_headless( "game::npc_attack",
                _( "You may be attacked!  Proceed?" ) ) ) {
            if( cata_mp::is_client_mode() ) {
                cata_mp::client_request_melee( who.pos_bub(), cata_mp::melee_action::strike );
            } else {
                u.melee_attack( who, true );
                who.on_attacked( u );
            }
        }
    } else if( choice == disarm ) {
        if( who.is_enemy() || ccb::internal::game_split::confirm_yn_or_headless( "game::npc_disarm",
                _( "You may be attacked!  Proceed?" ) ) ) {
            u.disarm( who );
        }
    } else if( choice == steal && ccb::internal::game_split::confirm_yn_or_headless( "game::npc_steal",
            _( "You may be attacked!  Proceed?" ) ) ) {
        u.steal( who );
    } else if( choice == trade ) {
        if( who.is_hallucination() ) {
            who.say( SNIPPET.random_from_category( "<hallu_dont_trade>" ).value_or(
                         translation() ).translated() );
        } else {
            npc_trading::trade( who, 0, _( "Trade" ) );
        }
    }

    return true;
}
// These helpers map climbing aid IDs to/from integers for use as return values in uilist.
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
void game::climb_down_menu_gen( const tripoint_bub_ms &examp, uilist &cmenu )
{
    climb_down_menu_gen( get_avatar(), examp, cmenu );
}

void game::climb_down_menu_gen( Character &you, const tripoint_bub_ms &examp, uilist &cmenu )
{
    // NOTE this menu may be merged with the iexamine::ledge menu, manage keys carefully!

    map &here = get_map();

    if( !here.valid_move( you.pos_bub(), examp, false, true ) ) {
        // Can't move horizontally to the ledge
        return;
    }

    // Scan the height of the drop and what's in the way.
    const climbing_aid::fall_scan fall( examp );

    add_msg_debug( debugmode::DF_IEXAMINE, "Ledge height %d", fall.height );
    if( fall.height == 0 ) {
        you.add_msg_if_player( _( "You can't climb down there." ) );
        return;
    }

    // This is used to mention object names.  TODO make this more flexible.
    std::string target_disp_name = here.disp_name( fall.pos_furniture_or_floor() );

    climbing_aid::condition_list conditions = climbing_aid::detect_conditions( you, examp );

    climbing_aid::aid_list aids = climbing_aid::list( conditions );

    // Debug:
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
        // Enable climbing aid unless it would deploy furniture in occupied tiles.
        bool enable_aid = true;
        if( aid->down.deploys_furniture() &&
            fall.height_until_furniture < std::min( fall.height, effective_max_height ) ) {
            // Can't deploy because it would overwrite existing furniture.
            enable_aid = false;
        }

        // Certain climbing aids can't be used for partial descent.
        if( !aid->down.allow_remaining_height && effective_max_height < fall.height ) {
            // TODO this check could block the safest non-deploying aid!
            enable_aid = false;
        }

        int hotkey = aid->down.menu_hotkey;
        if( hotkey == 0 ) {
            // Deployables require a hotkey def and we only show one non-deployable; use 'c' for it.
            hotkey = 'c';
        }

        std::string text_translated = enable_aid ?
                                      aid->down.menu_text.translated() : aid->down.menu_cant.translated();
        cmenu.addentry( climb_affordance_menu_encode( aid->id ), enable_aid, hotkey,
                        string_format( text_translated, target_disp_name ) );
    }
}

bool game::climb_down_menu_pick( const tripoint_bub_ms &examp, int retval )
{
    climbing_aid_id aid_id = climbing_aid_default;

    if( climb_affordance_menu_decode( retval, aid_id ) ) {
        climb_down_using( examp, aid_id );
        return true;
    } else {
        return false;
    }
}
