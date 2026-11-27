#include "domains/dialogue/dialogue_internal.h"

#include "game_inventory.h"
#include "inventory_ui.h"
#include "legacy_frontends/menus/dialogue_prompts.h"

using namespace ccb::internal::dialogue_split;

namespace
{
void notify_or_popup( const std::string &source, const std::string &msg,
                      const PopupFlags flags = PF_NONE )
{
    ccb::legacy_frontends::menus::notify_dialogue_popup( source.c_str(), msg,
            static_cast<int>( flags ) );
}

bool confirm_yn_or_headless( const std::string &source, const std::string &msg )
{
    return ccb::legacy_frontends::menus::confirm_dialogue_yn( source.c_str(), msg );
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
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    options.reserve( npc_list.size() + ( everyone ? 1 : 0 ) );
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.text = prompt;
    cfg.points.reserve( npc_list.size() + ( everyone ? 1 : 0 ) );
    for( int i = 0; i < npc_count; ++i ) {
        options.emplace_back( i, std::to_string( i ), npc_list[i]->name_and_activity(), true );
        cfg.points.emplace_back( npc_list[i]->pos_bub() );
    }
    if( npc_count > 1 && everyone ) {
        options.emplace_back( npc_count, "everyone", _( "Everyone" ), true );
        cfg.points.emplace_back( get_avatar().pos_bub() );
    }
    return ccb::legacy_frontends::menus::choose_dialogue_menu(
               "npctalk::npc_select_menu", cfg, options );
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
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    options.reserve( talker_list.size() + ( everyone ? 1 : 0 ) );
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.text = prompt;
    cfg.points.reserve( talker_list.size() + ( everyone ? 1 : 0 ) );
    for( int i = 0; i < npc_count; ++i ) {
        const Creature *elem = talker_list[i];
        const std::string label = elem->is_npc() ? elem->as_npc()->name_and_activity() :
                                  elem->disp_name();
        options.emplace_back( i, std::to_string( i ), label, true );
        cfg.points.emplace_back( elem->pos_bub() );
    }
    if( npc_count > 1 && everyone ) {
        options.emplace_back( npc_count, "everyone", _( "Everyone" ), true );
        cfg.points.emplace_back( get_avatar().pos_bub() );
    }
    return ccb::legacy_frontends::menus::choose_dialogue_menu(
               "npctalk::creature_select_menu", cfg, options );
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
    if( ccb::legacy_frontends::menus::is_dialogue_prompt_headless() ) {
        std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
        options.reserve( npc_count + 2 );
        for( int i = 0; i < npc_count; ++i ) {
            options.emplace_back( i, std::to_string( i ), names[i], npc_enabled( i ) );
        }
        options.emplace_back( npc_count, "everyone", _( "Everyone" ), true );
        options.emplace_back( npc_count + 1, "finish", _( "Finish selection" ), true );
        ccb::legacy_frontends::menus::dialogue_menu_config cfg;
        cfg.text = prompt;
        const int chosen_ret = ccb::legacy_frontends::menus::choose_dialogue_menu(
                                   "npctalk::npcs_select_menu", cfg, options );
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
        std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
        options.reserve( npc_count + 2 );
        for( int i = 0; i < npc_count; i++ ) {
            std::string entry;
            if( std::find( picked.begin(), picked.end(), i ) != picked.end() ) {
                entry = "* ";
            }
            entry += names[i];
            options.emplace_back( i, std::to_string( i ), entry, npc_enabled( i ) );
        }
        options.emplace_back( npc_count, "everyone", _( "Everyone" ), true, 'e' );
        options.emplace_back( npc_count + 1, "finish", _( "Finish selection" ), true, 'f' );
        ccb::legacy_frontends::menus::dialogue_menu_config cfg;
        cfg.text = prompt;
        cfg.initial_selected = last_index;
        int fselected = last_index;
        const int ret = ccb::legacy_frontends::menus::choose_dialogue_menu(
                            "npctalk::npcs_select_menu", cfg, options, nullptr, &fselected );
        if( ret < 0 ) {
            return std::vector < int > ();
        } else if( ret == npc_count ) {
            picked.clear();
            for( int i = 0; i < npc_count; i++ ) {
                if( npc_enabled( i ) ) {
                    picked.emplace_back( i );
                }
            }
            last_index = fselected;
            continue;
        } else if( ret > npc_count ) {
            break;
        }
        std::vector < int >::iterator exists = std::find( picked.begin(), picked.end(), ret );
        if( exists != picked.end() ) {
            picked.erase( exists );
        } else {
            picked.push_back( ret );
        }
        last_index = fselected;
    } while( true );
    return picked;
}

static std::string training_select_menu( const Character &c, const std::string &prompt )
{
    const std::vector<training_option_entry> entries = build_training_options( c );
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    std::vector<std::string> trainlist;
    options.reserve( entries.size() );
    trainlist.reserve( entries.size() );
    for( size_t i = 0; i < entries.size(); ++i ) {
        options.emplace_back( static_cast<int>( i ), entries[i].id, entries[i].label,
                              entries[i].enabled );
        trainlist.emplace_back( entries[i].id );
    }
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.text = prompt;
    const int chosen_ret = ccb::legacy_frontends::menus::choose_dialogue_menu(
                               "npctalk::training_select_menu", cfg, options );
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
        std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
        options.reserve( entries.size() );
        for( const temp_order_entry_data &entry : entries ) {
            options.emplace_back( entry.retval, std::to_string( entry.retval ), entry.label,
                                  true, entry.hotkey );
        }
        ccb::legacy_frontends::menus::dialogue_menu_config cfg;
        cfg.text = _( "Issue what temporary order?" );
        cfg.desc_enabled = true;
        cfg.footer_text = output_string;
        const int chosen_ret = ccb::legacy_frontends::menus::choose_dialogue_menu(
                                   "npctalk::npc_temp_orders_menu", cfg, options );
        done = apply_temp_order_choice( chosen_ret, npc_list );
    }
}

static int npc_activities_menu()
{
    const std::vector<chat_activity_entry_data> &entries = get_npc_activity_entries();
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    options.reserve( entries.size() );
    for( const chat_activity_entry_data &entry : entries ) {
        options.emplace_back( entry.retval, std::to_string( entry.retval ), entry.label,
                              true, entry.hotkey );
    }
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.text = _( "What should be worked on?" );
    return ccb::legacy_frontends::menus::choose_dialogue_menu(
               "npctalk::npc_activities_menu", cfg, options );
}

void game::chat( const std::optional<tripoint_bub_ms> &p )
{
    game_chat_context ctx;
    if( !build_game_chat_context( p, ctx ) ) {
        return;
    }
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> chat_options;
    chat_options.reserve( ctx.chat_entries.size() );
    for( const chat_menu_entry_data &entry : ctx.chat_entries ) {
        chat_options.emplace_back( entry.retval, std::to_string( entry.retval ), entry.label,
                                   entry.enabled, entry.hotkey );
    }
    ccb::legacy_frontends::menus::dialogue_menu_config chat_cfg;
    chat_cfg.text = std::string( _( "What do you want to do?" ) );
    const int menu_ret = ccb::legacy_frontends::menus::choose_dialogue_menu(
                             "npctalk::game_chat", chat_cfg, chat_options );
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
            const std::string popupdesc = _( "Enter a sentence to yell" );
            if( const std::optional<std::string> res =
                    ccb::legacy_frontends::menus::prompt_dialogue_text_imgui(
                        "npctalk::yell_sentence", 80, "", _( "Yell a sentence" ),
                        popupdesc, "sentence" ) ) {
                yell_msg = *res;
            }
            is_order = false;
            break;
        }
        case NPC_CHAT_EMOTE: {
            const std::string popupdesc =
                _( "What do you want to emote?  (This will have no in-game effect!)" );
            if( const std::optional<std::string> res =
                    ccb::legacy_frontends::menus::prompt_dialogue_text_imgui(
                        "npctalk::emote", 80, "", _( "Emote" ), popupdesc, "sentence" ) ) {
                emote_msg = *res;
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
            const std::optional<tripoint_bub_ms> pos =
                ccb::legacy_frontends::menus::prompt_dialogue_look_around(
                    true, tripoint_bub_ms::zero, false );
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
            if( activity == ccb::legacy_frontends::menus::DIALOGUE_PROMPT_CANCEL || activity < 0 ) {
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
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    options.reserve( final_bp.size() );
    for( size_t i = 0; i < final_bp.size(); ++i ) {
        options.emplace_back(
            static_cast<int>( i ), final_bp[i].id().str(), body_part_name( final_bp[i] ), true );
    }
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.title = title;
    cfg.allow_cancel = allow_cancel;
    return ccb::legacy_frontends::menus::choose_dialogue_menu(
               "npctalk::pick_bodypart", cfg, options );
}

std::optional<tripoint_bub_ms> prompt_query_tile( bool is_avatar, const std::string &type,
        tripoint_bub_ms center, const std::string &message, int range, bool z_level )
{
    std::optional<tripoint_bub_ms> loc;
    if( is_avatar && !ccb::legacy_frontends::menus::is_dialogue_prompt_headless() ) {
        if( type == "anywhere" ) {
            if( !message.empty() ) {
                ccb::legacy_frontends::menus::show_dialogue_static_popup( message, true );
            }
            loc = ccb::legacy_frontends::menus::prompt_dialogue_look_around(
                      false, center, z_level );
        } else if( type == "line_of_sight" ) {
            if( !message.empty() ) {
                ccb::legacy_frontends::menus::show_dialogue_static_popup( message, true );
            }
            loc = ccb::legacy_frontends::menus::prompt_dialogue_target_los(
                      get_avatar().pos_abs(), range );
        } else {
            debugmsg( string_format( "Invalid selection type: %s", type ) );
        }
    }
    return loc;
}

std::optional<tripoint_abs_omt> prompt_query_omt( bool is_avatar, const std::string &message,
        const tripoint_abs_omt &target_pos, int distance )
{
    if( is_avatar ) {
        return ccb::legacy_frontends::menus::prompt_dialogue_omt_point(
                   message, target_pos, distance );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_set_string_var( const string_var_input_params &params )
{
    return ccb::legacy_frontends::menus::prompt_dialogue_text_imgui(
               "npctalk::set_string_var", params.width, params.default_text,
               params.label, params.description, params.identifier );
}

int prompt_eoc_list( const std::string &list_text, const std::vector<eoc_menu_choice> &eoc_entries,
                     bool allow_cancel, bool desc_enabled, bool hilight_disabled )
{
    std::vector<ccb::legacy_frontends::menus::dialogue_menu_option> options;
    options.reserve( eoc_entries.size() );
    for( const eoc_menu_choice &item : eoc_entries ) {
        const int hotkey = item.hotkey.has_value() ? *item.hotkey : -1;
        options.emplace_back( item.retval, std::to_string( item.retval ), item.name,
                              item.enabled, hotkey, item.description );
    }
    ccb::legacy_frontends::menus::dialogue_menu_config cfg;
    cfg.text = list_text;
    cfg.allow_cancel = allow_cancel;
    cfg.desc_enabled = desc_enabled;
    cfg.hilight_disabled = hilight_disabled;
    return ccb::legacy_frontends::menus::choose_dialogue_menu(
               "npctalk::eoc_list", cfg, options );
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
    if( ccb::legacy_frontends::menus::is_dialogue_prompt_headless() ) {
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
    if( ccb::legacy_frontends::menus::is_dialogue_prompt_headless() ) {
        return drop_locations();
    }
    return inv_s.execute();
}

} // namespace ccb::internal::dialogue_split
