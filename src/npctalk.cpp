#include "domains/dialogue/dialogue_internal.h"

#include "core/ui_prompt_hook.h"
#include "game_inventory.h"
#include "input_popup.h"
#include "inventory_ui.h"
#include "overmap_ui.h"
#include "popup.h"
#include "ranged.h"
#include "string_input_popup.h"
#include "uilist.h"

using namespace ccb::internal::dialogue_split;

namespace
{
void notify_or_popup( const std::string &source, const std::string &msg,
                      const PopupFlags flags = PF_NONE )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, msg );
    } else {
        popup( msg, flags );
    }
}

bool confirm_yn_or_headless( const std::string &source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( msg );
}

int validate_headless_choice( const std::optional<int> &chosen,
                              const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen || *chosen < 0 ) {
        return UILIST_CANCEL;
    }
    for( const ccb::core::ui_prompt_option &opt : options ) {
        if( opt.enabled && opt.retval == *chosen ) {
            return *chosen;
        }
    }
    return UILIST_CANCEL;
}

void add_map_items_in_radius( inventory_selector &inv_s, const tripoint_bub_ms &center,
                              int min_radius, int max_radius, bool accessible )
{
    for( const tripoint_bub_ms &pos : get_map().points_in_radius( center, max_radius ) ) {
        if( rl_dist( center, pos ) >= min_radius ) {
            if( accessible ) {
                inv_s.add_map_items( pos );
            } else {
                inv_s.add_inaccessible_map_items( pos );
            }
        }
    }
}
} // namespace

// given a vector of NPCs, presents a menu to allow a player to pick one.
// everyone == true adds another entry at the end to allow selecting all listed NPCs
// this implies a return value of npc_list.size() means "everyone"
static int npc_select_menu( const std::vector < npc * > &npc_list, const std::string &prompt,
                            const bool everyone = true )
{
    if( npc_list.empty() ) {
        return -1;
    }
    const int npc_count = npc_list.size();
    if( npc_count == 1 ) {
        return 0;
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( npc_list.size() + ( everyone ? 1 : 0 ) );
        for( int i = 0; i < npc_count; ++i ) {
            options.push_back( { i, std::to_string( i ), npc_list[i]->name_and_activity(), true } );
        }
        if( npc_count > 1 && everyone ) {
            options.push_back( { npc_count, "everyone", _( "Everyone" ), true } );
        }
        return validate_headless_choice(
                   ccb::core::try_headless_choose( "npctalk::npc_select_menu", prompt, options, true ),
                   options );
    }
    uilist nmenu;
    std::vector < tripoint_bub_ms > locations;
    nmenu.text = prompt;
    for( const npc *elem : npc_list ) {
        nmenu.addentry( -1, true, MENU_AUTOASSIGN, elem->name_and_activity() );
        locations.emplace_back( elem->pos_bub() );
    }
    if( npc_count > 1 && everyone ) {
        nmenu.addentry( -1, true, MENU_AUTOASSIGN, _( "Everyone" ) );
        locations.emplace_back( get_avatar().pos_bub() );
    }
    pointmenu_cb callback( locations );
    nmenu.callback = &callback;
    nmenu.query();
    return nmenu.ret;
}

static int creature_select_menu( const std::vector < Creature * > &talker_list,
                                 const std::string &prompt,
                                 const bool everyone = true )
{
    if( talker_list.empty() ) {
        return -1;
    }
    const int npc_count = talker_list.size();
    if( npc_count == 1 ) {
        return 0;
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( talker_list.size() + ( everyone ? 1 : 0 ) );
        for( int i = 0; i < npc_count; ++i ) {
            const Creature *elem = talker_list[i];
            const std::string label = elem->is_npc() ? elem->as_npc()->name_and_activity() :
                                      elem->disp_name();
            options.push_back( { i, std::to_string( i ), label, true } );
        }
        if( npc_count > 1 && everyone ) {
            options.push_back( { npc_count, "everyone", _( "Everyone" ), true } );
        }
        return validate_headless_choice(
                   ccb::core::try_headless_choose( "npctalk::creature_select_menu", prompt, options, true ),
                   options );
    }
    uilist nmenu;
    std::vector < tripoint_bub_ms > locations;
    nmenu.text = prompt;
    for( const Creature *elem : talker_list ) {
        if( elem->is_npc() ) {
            nmenu.addentry( -1, true, MENU_AUTOASSIGN, elem->as_npc()->name_and_activity() );
        } else {
            nmenu.addentry( -1, true, MENU_AUTOASSIGN, elem->disp_name() );
        }
        locations.emplace_back( elem->pos_bub() );
    }
    if( npc_count > 1 && everyone ) {
        nmenu.addentry( -1, true, MENU_AUTOASSIGN, _( "Everyone" ) );
        locations.emplace_back( get_avatar().pos_bub() );
    }
    pointmenu_cb callback( locations );
    nmenu.callback = &callback;
    nmenu.query();
    return nmenu.ret;
}

std::vector<int> npcs_select_menu( const std::vector<std::string> &names,
                                   const std::string &prompt, const std::vector<bool> &enabled )
{
    const auto npc_enabled = [&enabled]( int index ) {
        return enabled.empty() || enabled[index];
    };

    std::vector < int > picked;
    if( names.empty() ) {
        return picked;
    }
    const int npc_count = names.size();
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( npc_count + 2 );
        for( int i = 0; i < npc_count; ++i ) {
            options.push_back( { i, std::to_string( i ), names[i], npc_enabled( i ) } );
        }
        options.push_back( { npc_count, "everyone", _( "Everyone" ), true } );
        options.push_back( { npc_count + 1, "finish", _( "Finish selection" ), true } );
        const int chosen_ret = validate_headless_choice(
                                   ccb::core::try_headless_choose( "npctalk::npcs_select_menu", prompt, options, true ),
                                   options );
        if( chosen_ret < 0 || chosen_ret > npc_count ) {
            return picked;
        }
        if( chosen_ret == npc_count ) {
            for( int i = 0; i < npc_count; ++i ) {
                if( npc_enabled( i ) ) {
                    picked.emplace_back( i );
                }
            }
            return picked;
        }
        picked.push_back( chosen_ret );
        return picked;
    }
    int last_index = 0;
    do {
        uilist nmenu;
        nmenu.text = prompt;
        for( int i = 0; i < npc_count; i++ ) {
            std::string entry;
            if( std::find( picked.begin(), picked.end(), i ) != picked.end() ) {
                entry = "* ";
            }
            bool enable = npc_enabled( i );
            entry += names[i];
            nmenu.addentry( i, enable, MENU_AUTOASSIGN, entry );
        }
        nmenu.addentry( npc_count, true, 'e', _( "Everyone" ) );
        nmenu.addentry( npc_count + 1, true, 'f', _( "Finish selection" ) );
        nmenu.selected = nmenu.fselected = last_index;
        nmenu.query();
        if( nmenu.ret < 0 ) {
            return std::vector < int > ();
        } else if( nmenu.ret == npc_count ) {
            picked.clear();
            for( int i = 0; i < npc_count; i++ ) {
                if( npc_enabled( i ) ) {
                    picked.emplace_back( i );
                }
            }
            last_index = nmenu.fselected;
            continue;
        } else if( nmenu.ret > npc_count ) {
            break;
        }
        std::vector < int >::iterator exists = std::find( picked.begin(), picked.end(), nmenu.ret );
        if( exists != picked.end() ) {
            picked.erase( exists );
        } else {
            picked.push_back( nmenu.ret );
        }
        last_index = nmenu.fselected;
    } while( true );
    return picked;
}

static std::string training_select_menu( const Character &c, const std::string &prompt )
{
    const std::vector<training_option_entry> entries = build_training_options( c );
    std::vector<ccb::core::ui_prompt_option> options;
    std::vector<std::string> trainlist;
    options.reserve( entries.size() );
    trainlist.reserve( entries.size() );
    for( size_t i = 0; i < entries.size(); ++i ) {
        options.push_back( { static_cast<int>( i ), entries[i].id, entries[i].label, entries[i].enabled } );
        trainlist.emplace_back( entries[i].id );
    }
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose( "npctalk::training_select_menu", prompt, options, true ),
                         options );
    } else {
        uilist nmenu;
        nmenu.text = prompt;
        for( const ccb::core::ui_prompt_option &opt : options ) {
            nmenu.addentry( opt.retval, opt.enabled, MENU_AUTOASSIGN, opt.label );
        }
        nmenu.query();
        chosen_ret = nmenu.ret;
    }
    if( chosen_ret > -1 && chosen_ret < static_cast<int>( trainlist.size() ) ) {
        return trainlist[chosen_ret];
    }
    return "";
}

static void npc_temp_orders_menu( const std::vector<npc *> &npc_list )
{
    if( npc_list.empty() ) {
        return;
    }
    npc *guy = npc_list.front();
    bool done = false;
    while( !done ) {
        const std::string output_string = build_temp_orders_footer( npc_list );
        const std::vector<temp_order_entry_data> entries = build_temp_order_entries( *guy );
        int chosen_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( entries.size() );
            for( const temp_order_entry_data &entry : entries ) {
                options.push_back( { entry.retval, std::to_string( entry.retval ), entry.label, true } );
            }
            chosen_ret = validate_headless_choice(
                             ccb::core::try_headless_choose(
                                 "npctalk::npc_temp_orders_menu", _( "Issue what temporary order?" ), options, true ),
                             options );
        } else {
            uilist nmenu;
            nmenu.text = _( "Issue what temporary order?" );
            nmenu.desc_enabled = true;
            nmenu.footer_text = output_string;
            for( const temp_order_entry_data &entry : entries ) {
                nmenu.addentry( entry.retval, true, entry.hotkey, entry.label );
            }
            nmenu.query();
            chosen_ret = nmenu.ret;
        }
        done = apply_temp_order_choice( chosen_ret, npc_list );
    }
}

static int npc_activities_menu()
{
    const std::vector<chat_activity_entry_data> &entries = get_npc_activity_entries();
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const chat_activity_entry_data &entry : entries ) {
            options.push_back( { entry.retval, std::to_string( entry.retval ), entry.label, true } );
        }
        return validate_headless_choice(
                   ccb::core::try_headless_choose(
                       "npctalk::npc_activities_menu", _( "What should be worked on?" ), options, true ),
                   options );
    }
    uilist nmenu;
    nmenu.text = _( "What should be worked on?" );
    for( const chat_activity_entry_data &entry : entries ) {
        nmenu.addentry( entry.retval, true, entry.hotkey, entry.label );
    }
    nmenu.query();
    return nmenu.ret;
}

void game::chat( const std::optional<tripoint_bub_ms> &p )
{
    game_chat_context ctx;
    if( !build_game_chat_context( p, ctx ) ) {
        return;
    }
    int menu_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( ctx.chat_entries.size() );
        for( const chat_menu_entry_data &entry : ctx.chat_entries ) {
            options.push_back( { entry.retval, std::to_string( entry.retval ), entry.label, entry.enabled } );
        }
        menu_ret = validate_headless_choice(
                       ccb::core::try_headless_choose(
                           "npctalk::game_chat", _( "What do you want to do?" ), options, true ),
                       options );
    } else {
        uilist nmenu;
        nmenu.text = std::string( _( "What do you want to do?" ) );
        for( const chat_menu_entry_data &entry : ctx.chat_entries ) {
            nmenu.addentry( entry.retval, entry.enabled, entry.hotkey, entry.label );
        }
        nmenu.query();
        menu_ret = nmenu.ret;
    }
    if( menu_ret < 0 ) {
        return;
    }

    std::string message;
    std::string yell_msg;
    std::string emote_msg;
    bool is_order = true;
    switch( menu_ret ) {
        case NPC_CHAT_TALK: {
            const int npcselect = creature_select_menu( ctx.available, _( "Talk to whom?" ), false );
            if( npcselect < 0 ) {
                return;
            }
            get_avatar().talk_to( get_talker_for( *ctx.available[npcselect] ) );
            break;
        }
        case NPC_CHAT_YELL:
            is_order = false;
            message = _( "loudly." );
            break;
        case NPC_CHAT_SENTENCE: {
            std::string popupdesc = _( "Enter a sentence to yell" );
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "npctalk::yell_sentence", _( "Yell a sentence" ) ) ) {
                yell_msg = *res;
            } else if( !ccb::core::has_active_ui_prompt_hook() ) {
                string_input_popup_imgui popup( 80 );
                popup.set_label( _( "Yell a sentence" ) );
                popup.set_description( popupdesc );
                popup.set_identifier( "sentence" );
                yell_msg = popup.query();
            }
            is_order = false;
            break;
        }
        case NPC_CHAT_EMOTE: {
            std::string popupdesc =
                _( "What do you want to emote?  (This will have no in-game effect!)" );
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "npctalk::emote", _( "Emote" ) ) ) {
                emote_msg = *res;
            } else if( !ccb::core::has_active_ui_prompt_hook() ) {
                string_input_popup_imgui popup( 80 );
                popup.set_label( _( "Emote" ) );
                popup.set_description( popupdesc );
                popup.set_identifier( "sentence" );
                emote_msg = popup.query();
            }
            is_order = false;
            break;
        }
        case NPC_CHAT_START_SEMINAR: {
            const std::string t = training_select_menu( get_player_character(),
                _( "What would you like to teach?" ) );
            if( t.empty() ) {
                return;
            }
            start_seminar_for_selection( get_player_character(), ctx.followers, t );
            break;
        }
        case NPC_CHAT_GUARD: {
            const int npcselect = npc_select_menu( ctx.followers, _( "Who should guard here?" ) );
            if( npcselect < 0 ) {
                return;
            }
            apply_game_chat_guard( ctx.followers, npcselect, yell_msg );
            break;
        }
        case NPC_CHAT_MOVE_TO_POS: {
            const int npcselect = npc_select_menu( ctx.followers, _( "Who should move?" ) );
            if( npcselect < 0 ) {
                return;
            }
            std::optional<tripoint_bub_ms> pos = ccb::core::has_active_ui_prompt_hook() ?
                                                 std::nullopt : look_around();
            if( !pos || !apply_game_chat_move_to_pos( ctx.followers, npcselect, *pos, yell_msg ) ) {
                return;
            }
            break;
        }
        case NPC_CHAT_FOLLOW: {
            const int npcselect = npc_select_menu( ctx.guards, _( "Who should follow you?" ) );
            if( npcselect < 0 ) {
                return;
            }
            apply_game_chat_follow( ctx.guards, npcselect, yell_msg );
            break;
        }
        case NPC_CHAT_AWAKE:
        case NPC_CHAT_MOUNT:
        case NPC_CHAT_DISMOUNT:
        case NPC_CHAT_DANGER:
        case NPC_CHAT_CLEAR_OVERRIDES:
            apply_game_chat_simple_team_order( menu_ret, ctx.followers, yell_msg );
            break;
        case NPC_CHAT_ORDERS:
            npc_temp_orders_menu( ctx.followers );
            break;
        case NPC_CHAT_ANIMAL_VEHICLE_FOLLOW:
        case NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW:
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW:
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW:
            apply_game_chat_vehicle_order( menu_ret );
            break;
        case NPC_CHAT_ACTIVITIES: {
            const int activity = npc_activities_menu();
            if( activity == UILIST_CANCEL ) {
                return;
            }
            std::vector<int> npcs_selected;
            if( ctx.available_for_activities.size() == 1 ) {
                npcs_selected.push_back( 0 );
            } else {
                std::vector<npc *> sorted_npcs( ctx.available_for_activities.begin(),
                                                ctx.available_for_activities.end() );
                std::sort( sorted_npcs.begin(), sorted_npcs.end(), []( const npc * a, const npc * b ) {
                    return localized_compare( a->get_name(), b->get_name() );
                } );
                std::vector<Character *> clist( sorted_npcs.begin(), sorted_npcs.end() );
                npcs_selected = npcs_select_menu( clist, _( "Who should we assign?" ), nullptr );
            }
            apply_game_chat_activity( activity, ctx.available_for_activities, npcs_selected );
            break;
        }
        default:
            return;
    }
    finalize_game_chat( message, yell_msg, emote_msg, is_order, ctx.volume );
}

namespace ccb::internal::dialogue_split
{

void notify_or_popup_dialogue( const std::string &source, const std::string &msg,
                               const PopupFlags flags )
{
    notify_or_popup( source, msg, flags );
}

bool confirm_yn_or_headless_dialogue( const std::string &source, const std::string &msg )
{
    return confirm_yn_or_headless( source, msg );
}

int prompt_pick_bodypart( const std::string &title, const std::vector<bodypart_id> &final_bp,
                          bool allow_cancel )
{
    int picked_idx = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( final_bp.size() );
        for( size_t i = 0; i < final_bp.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ), final_bp[i].id().str(), body_part_name( final_bp[i] ), true
            } );
        }
        picked_idx = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk::pick_bodypart", title, options, allow_cancel ),
                         options );
    } else {
        uilist list;
        list.allow_cancel = allow_cancel;
        list.title = title;
        for( const bodypart_id &bp : final_bp ) {
            list.addentry( MENU_AUTOASSIGN, true, MENU_AUTOASSIGN, body_part_name( bp ) );
        }
        list.query();
        picked_idx = list.ret;
    }
    return picked_idx;
}

std::optional<tripoint_bub_ms> prompt_query_tile( bool is_avatar, const std::string &type,
        tripoint_bub_ms center, const std::string &message, int range, bool z_level )
{
    std::optional<tripoint_bub_ms> loc;
    if( is_avatar && !ccb::core::has_active_ui_prompt_hook() ) {
        if( type == "anywhere" ) {
            if( !message.empty() ) {
                static_popup popup;
                popup.on_top( true );
                popup.message( "%s", message );
            }
            const look_around_params looka_params = { true, center, center, false, true, true, z_level };
            loc = g->look_around( looka_params ).position;
        } else if( type == "line_of_sight" ) {
            if( !message.empty() ) {
                static_popup popup;
                popup.on_top( true );
                popup.message( "%s", message );
            }
            avatar dummy;
            dummy.set_pos_abs_only( get_avatar().pos_abs() );
            target_handler::trajectory traj = target_handler::mode_select_only( dummy, range );
            if( !traj.empty() ) {
                loc = traj.back();
            }
        } else {
            debugmsg( string_format( "Invalid selection type: %s", type ) );
        }
    }
    return loc;
}

std::optional<tripoint_abs_omt> prompt_query_omt( bool is_avatar, const std::string &message,
        const tripoint_abs_omt &target_pos, int distance )
{
    if( is_avatar && !ccb::core::has_active_ui_prompt_hook() ) {
        const bool is_distance_set = distance != INT_MAX;
        if( is_distance_set ) {
            ui::omap::range_mark( target_pos, distance );
        }
        const tripoint_abs_omt pick =
            ui::omap::choose_point( message, target_pos, false, distance );
        if( is_distance_set ) {
            ui::omap::range_mark( target_pos, distance, false );
        }
        if( pick != tripoint_abs_omt::invalid ) {
            return pick;
        }
    }
    return std::nullopt;
}

std::optional<std::string> prompt_set_string_var( const string_var_input_params &params )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return ccb::core::try_headless_text_input(
                   "npctalk::set_string_var", params.label, params.default_text );
    }
    string_input_popup_imgui popup( params.width, params.default_text );
    popup.set_label( params.label );
    popup.set_description( params.description );
    popup.set_identifier( params.identifier );
    std::string str_temp = popup.query();
    if( !popup.cancelled() ) {
        return str_temp;
    }
    return std::nullopt;
}

int prompt_eoc_list( const std::string &list_text, const std::vector<eoc_menu_choice> &eoc_entries,
                     bool allow_cancel, bool desc_enabled, bool hilight_disabled )
{
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( eoc_entries.size() );
        for( const eoc_menu_choice &item : eoc_entries ) {
            options.push_back( { item.retval, std::to_string( item.retval ), item.name, item.enabled } );
        }
        chosen_ret = validate_headless_choice(
                         ccb::core::try_headless_choose(
                             "npctalk::eoc_list", list_text, options, allow_cancel ),
                         options );
    } else {
        uilist eoc_list;
        eoc_list.text = list_text;
        eoc_list.allow_cancel = allow_cancel;
        eoc_list.desc_enabled = desc_enabled;
        eoc_list.hilight_disabled = hilight_disabled;
        for( const eoc_menu_choice &item : eoc_entries ) {
            if( item.hotkey.has_value() ) {
                eoc_list.entries.emplace_back( item.retval, item.enabled, *item.hotkey, item.name,
                                               item.description );
            } else {
                eoc_list.entries.emplace_back( item.retval, item.enabled, std::nullopt, item.name,
                                               item.description );
            }
        }
        eoc_list.query();
        chosen_ret = eoc_list.ret;
    }
    return chosen_ret;
}

item_location prompt_inv_pick_map_item( Character &guy, const std::string &title,
                                        const tripoint_bub_ms &center, int min_radius,
                                        int max_radius, bool accessible,
                                        const item_location_filter &filter )
{
    inventory_filter_preset preset( filter );
    inventory_pick_selector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_or_popup( "npctalk::run_inv_eocs",
                         _( "You don't have the necessary item at hand." ), PF_GET_KEY );
        return item_location();
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return item_location();
    }
    return inv_s.execute();
}

drop_locations prompt_inv_multipick_map_items( Character &guy, const std::string &title,
        const tripoint_bub_ms &center, int min_radius,
        int max_radius, bool accessible,
        const item_location_filter &filter )
{
    inventory_filter_preset preset( filter );
    inventory_multiselector inv_s( guy, preset );
    inv_s.set_title( title );
    inv_s.set_display_stats( false );
    inv_s.clear_items();
    add_map_items_in_radius( inv_s, center, min_radius, max_radius, accessible );
    if( inv_s.empty() ) {
        notify_or_popup( "npctalk::run_inv_eocs",
                         _( "You don't have the necessary item at hand." ), PF_GET_KEY );
        return drop_locations();
    }
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return drop_locations();
    }
    return inv_s.execute();
}

} // namespace ccb::internal::dialogue_split
