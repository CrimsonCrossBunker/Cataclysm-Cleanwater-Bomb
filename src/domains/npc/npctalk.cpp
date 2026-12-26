#include "domains/dialogue/dialogue_internal.h"

#include "domains/character/player_session_state.h"
#include "domains/game/world_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

using namespace ccb::internal::dialogue_split;

namespace
{
map &target_map( ccb::sim::WorldRuntime *const wr, const Character &who )
{
    ccb::sim::WorldRuntime *const map_wr =
        ( who.world() != nullptr && who.world()->active_map_context() != nullptr )
        ? who.world() : wr;
    return map_wr->current_map();
}

void notify_or_popup( const ccb::sim::WorldRuntime *const world, const std::string &source,
                      const std::string &msg, const PopupFlags flags = PF_NONE )
{
    if( world != nullptr && world->can_invoke_interactive_choice() ) {
        ( void )world->invoke_interactive_choice(
            ccb::protocol::ChoiceSpec::notice( source, msg, msg, static_cast<int>( flags ) ) );
        return;
    }
    ccb::sim::messages::push( world, m_info, "%s", msg );
}

std::optional<int> query_indexed_option( ccb::sim::WorldRuntime *const wr,
        const std::string &choice_id, const std::string &/*key*/,
        const std::string &prompt, std::vector<ccb::protocol::ChoiceOption> options,
        const bool allow_cancel = true )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_one( choice_id, prompt, std::move( options ),
                        allow_cancel ) );
    if( !ans || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ) {
        return std::nullopt;
    }
    return *ans->selected_index;
}

std::vector<item_location> collect_map_item_candidates( ccb::sim::WorldRuntime *const wr,
        const Character &guy,
        const tripoint_bub_ms &center,
        const int min_radius, const int max_radius, const bool accessible,
        const item_location_filter &filter )
{
    ccb::sim::WorldRuntime *const map_wr =
        ( guy.world() != nullptr && guy.world()->active_map_context() != nullptr )
        ? guy.world() : wr;
    if( map_wr == nullptr || map_wr->active_map_context() == nullptr ) {
        return {};
    }
    map &here = map_wr->current_map();
    std::vector<item_location> out;
    for( const tripoint_bub_ms &pos : here.points_in_radius( center, max_radius ) ) {
        if( rl_dist( center, pos ) < min_radius ) {
            continue;
        }
        if( accessible && here.has_flag( ter_furn_flag::TFLAG_SEALED, pos ) && !here.passable( pos ) ) {
            continue;
        }
        for( item &it : here.i_at( pos ) ) {
            item_location loc( map_cursor( here, pos ), &it );
            if( filter( loc ) ) {
                out.push_back( std::move( loc ) );
            }
        }
    }
    return out;
}

} // namespace

// given a vector of NPCs, presents a menu to allow a player to pick one.
// everyone == true adds another entry at the end to allow selecting all listed NPCs
// this implies a return value of npc_list.size() means "everyone"
static int npc_select_menu( ccb::sim::WorldRuntime *const wr,
                            const std::vector < npc * > &npc_list, const std::string &prompt,
                            const bool everyone = true )
{
    if( npc_list.empty() ) {
        return -1;
    }
    const int npc_count = npc_list.size();
    if( npc_count == 1 ) {
        return 0;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( npc_list.size() + ( everyone ? 1 : 0 ) );
    for( int i = 0; i < npc_count; ++i ) {
        ccb::protocol::ChoiceOption opt;
        opt.id = std::to_string( i );
        opt.label = npc_list[i]->name_and_activity();
        opt.enabled = true;
        const tripoint_abs_ms pos = npc_list[i]->pos_abs();
        opt.location = ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
        options.push_back( std::move( opt ) );
    }
    if( npc_count > 1 && everyone ) {
        ccb::protocol::ChoiceOption opt;
        opt.id = "everyone";
        opt.label = _( "Everyone" );
        opt.enabled = true;
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            const tripoint_abs_ms pos = wr->player().pos_abs();
            opt.location = ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
        }
        options.push_back( std::move( opt ) );
    }
    const std::optional<int> idx = query_indexed_option(
                                       wr, "npctalk::npc_select_menu", "npc_select", prompt,
                                       std::move( options ) );
    if( !idx || *idx > npc_count ) {
        return -1;
    }
    return *idx;
}

static int creature_select_menu( ccb::sim::WorldRuntime *const wr,
                                 const std::vector < Creature * > &talker_list,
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
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( talker_list.size() + ( everyone ? 1 : 0 ) );
    for( int i = 0; i < npc_count; ++i ) {
        const Creature *elem = talker_list[i];
        ccb::protocol::ChoiceOption opt;
        opt.id = std::to_string( i );
        opt.label = elem->display_name_and_activity();
        opt.enabled = true;
        const tripoint_abs_ms pos = elem->pos_abs();
        opt.location = ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
        options.push_back( std::move( opt ) );
    }
    if( npc_count > 1 && everyone ) {
        ccb::protocol::ChoiceOption opt;
        opt.id = "everyone";
        opt.label = _( "Everyone" );
        opt.enabled = true;
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            const tripoint_abs_ms pos = wr->player().pos_abs();
            opt.location = ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
        }
        options.push_back( std::move( opt ) );
    }
    const std::optional<int> idx = query_indexed_option(
                                       wr, "npctalk::creature_select_menu", "creature_select", prompt,
                                       std::move( options ) );
    if( !idx || *idx > npc_count ) {
        return -1;
    }
    return *idx;
}

static std::string training_select_menu( const Character &c, const std::string &prompt )
{
    const std::vector<training_option_entry> entries = build_training_options( c );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const training_option_entry &entry : entries ) {
        options.push_back( { entry.id, entry.label, entry.enabled } );
    }
    const std::optional<int> idx = query_indexed_option(
                                       const_cast<ccb::sim::WorldRuntime *>( c.world() ),
                                       "npctalk::training_select_menu", "training_select", prompt,
                                       std::move( options ) );
    if( idx && static_cast<std::size_t>( *idx ) < entries.size() ) {
        return entries[*idx].id;
    }
    return "";
}

static void npc_temp_orders_menu( ccb::sim::WorldRuntime *const wr,
                                  const std::vector<npc *> &npc_list )
{
    if( npc_list.empty() ) {
        return;
    }
    npc *guy = npc_list.front();
    const std::vector<temp_order_entry_data> entries = build_temp_order_entries( *guy );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const temp_order_entry_data &entry : entries ) {
        options.push_back( { std::to_string( entry.retval ), entry.label, true } );
    }
    const std::optional<int> idx = query_indexed_option(
                                       wr != nullptr ? wr : guy->world(),
                                       "npctalk::npc_temp_orders_menu", "npc_temp_orders",
                                       _( "Issue what temporary order?" ), std::move( options ) );
    if( idx && static_cast<std::size_t>( *idx ) < entries.size() ) {
        apply_temp_order_choice( entries[*idx].retval, npc_list );
    }
}

static int npc_activities_menu( ccb::sim::WorldRuntime *const wr )
{
    const std::vector<chat_activity_entry_data> &entries = get_npc_activity_entries();
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const chat_activity_entry_data &entry : entries ) {
        options.push_back( { std::to_string( entry.retval ), entry.label, true } );
    }
    const std::optional<int> idx = query_indexed_option(
                                       wr, "npctalk::npc_activities_menu", "npc_activities",
                                       _( "What should be worked on?" ), std::move( options ) );
    if( !idx || static_cast<std::size_t>( *idx ) >= entries.size() ) {
        return -1;
    }
    return entries[*idx].retval;
}

namespace ccb::domains::game
{

static bool run_chat_activities( ccb::sim::WorldRuntime &wr, const game_chat_context &ctx )
{
    const int activity = npc_activities_menu( &wr );
    if( activity < 0 ) {
        return false;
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
    return true;
}

static bool prompt_chat_text( ccb::sim::WorldRuntime &wr, const std::string &choice_id,
                              const std::string &prompt, std::string &out )
{
    const ccb::protocol::ChoiceAnswer *const res = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::text_input( choice_id, prompt ) );
    if( res && !res->cancelled ) {
        out = res->text_value;
    }
    return false;
}

void chat( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p )
{
    game_chat_context ctx;
    if( !build_game_chat_context( wr, p, ctx ) ) {
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> chat_options;
    chat_options.reserve( ctx.chat_entries.size() );
    for( const chat_menu_entry_data &entry : ctx.chat_entries ) {
        chat_options.push_back( { std::to_string( entry.retval ), entry.label, entry.enabled } );
    }
    const std::optional<int> menu_idx = query_indexed_option(
                                            &wr,
                                            "npctalk::game_chat", "game_chat",
                                            _( "What do you want to do?" ), std::move( chat_options ) );
    if( !menu_idx || static_cast<std::size_t>( *menu_idx ) >= ctx.chat_entries.size() ) {
        return;
    }
    const int menu_ret = ctx.chat_entries[*menu_idx].retval;

    std::string message;
    std::string yell_msg;
    std::string emote_msg;
    bool is_order = true;
    switch( menu_ret ) {
        case NPC_CHAT_TALK: {
            const int npcselect = creature_select_menu( &wr, ctx.available, _( "Talk to whom?" ),
                                  false );
            if( npcselect < 0 ) {
                return;
            }
            ccb::domains::character::talk_to( wr.u(), talker::create( *ctx.available[npcselect] ) );
            break;
        }
        case NPC_CHAT_YELL:
            is_order = false;
            message = _( "loudly." );
            break;
        case NPC_CHAT_SENTENCE:
            is_order = prompt_chat_text( wr, "npctalk::yell_sentence",
                                         _( "Enter a sentence to yell" ), yell_msg );
            break;
        case NPC_CHAT_EMOTE:
            is_order = prompt_chat_text( wr, "npctalk::emote",
                                         _( "What do you want to emote?  (This will have no in-game effect!)" ),
                                         emote_msg );
            break;
        case NPC_CHAT_START_SEMINAR: {
            const std::string t = training_select_menu( wr.player(),
                                  _( "What would you like to teach?" ) );
            if( t.empty() ) {
                return;
            }
            start_seminar_for_selection( wr.player(), ctx.followers, t );
            break;
        }
        case NPC_CHAT_GUARD: {
            const int npcselect = npc_select_menu( &wr, ctx.followers, _( "Who should guard here?" ) );
            if( npcselect < 0 ) {
                return;
            }
            apply_game_chat_guard( ctx.followers, npcselect, yell_msg );
            break;
        }
        case NPC_CHAT_MOVE_TO_POS: {
            const int npcselect = npc_select_menu( &wr, ctx.followers, _( "Who should move?" ) );
            if( npcselect < 0 ) {
                return;
            }
            const ccb::protocol::ChoiceAnswer *const pos_ans = ccb::sim::ChoiceSession::query_active(
                        &wr,
                        ccb::protocol::ChoiceSpec::target_coord(
                            "npctalk::move_to_pos", _( "Choose destination:" ) ) );
            if( !pos_ans || pos_ans->cancelled || !pos_ans->target_coord ) {
                return;
            }
            const tripoint_bub_ms pos = wr.current_map().get_bub( tripoint_abs_ms(
                                            pos_ans->target_coord->x, pos_ans->target_coord->y, pos_ans->target_coord->z ) );
            if( !apply_game_chat_move_to_pos( wr, ctx.followers, npcselect, pos, yell_msg ) ) {
                return;
            }
            break;
        }
        case NPC_CHAT_FOLLOW: {
            const int npcselect = npc_select_menu( &wr, ctx.guards, _( "Who should follow you?" ) );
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
            npc_temp_orders_menu( &wr, ctx.followers );
            break;
        case NPC_CHAT_ANIMAL_VEHICLE_FOLLOW:
        case NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW:
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW:
        case NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW:
            apply_game_chat_vehicle_order( wr, menu_ret );
            break;
        case NPC_CHAT_ACTIVITIES:
            if( !run_chat_activities( wr, ctx ) ) {
                return;
            }
            break;
        default:
            return;
    }
    finalize_game_chat( wr, message, yell_msg, emote_msg, is_order, ctx.volume );
}

} // namespace ccb::domains::game

namespace ccb::internal::dialogue_split
{

std::vector<int> npcs_select_menu( ccb::sim::WorldRuntime *const world,
                                   const std::vector<std::string> &names,
                                   const std::string &prompt, const std::vector<bool> &enabled,
                                   const std::vector<tripoint_abs_ms> &locations )
{
    std::vector<int> picked;
    if( names.empty() ) {
        return picked;
    }
    const int npc_count = names.size();
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( npc_count );
    for( int i = 0; i < npc_count; ++i ) {
        const bool is_enabled = enabled.empty() || enabled[i];
        ccb::protocol::ChoiceOption opt;
        opt.id = std::to_string( i );
        opt.label = names[i];
        opt.enabled = is_enabled;
        if( static_cast<std::size_t>( i ) < locations.size() ) {
            const tripoint_abs_ms &pos = locations[i];
            opt.location = ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
        }
        options.push_back( std::move( opt ) );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_many(
                    "npctalk::npcs_select_menu", prompt, std::move( options ) ) );
    if( !ans || ans->cancelled ) {
        return picked;
    }
    for( const int idx : ans->selected_indices ) {
        if( idx >= 0 && idx < npc_count && ( enabled.empty() || enabled[idx] ) ) {
            picked.push_back( idx );
        }
    }
    return picked;
}

void notify_or_popup_dialogue( const ccb::sim::WorldRuntime *const world, const std::string &source,
                               const std::string &msg, const PopupFlags flags )
{
    notify_or_popup( world, source, msg, flags );
}

int prompt_pick_bodypart( ccb::sim::WorldRuntime *const world, const std::string &title,
                          const std::vector<bodypart_id> &final_bp, bool allow_cancel )
{
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( final_bp.size() );
    for( const bodypart_id &bp : final_bp ) {
        options.push_back( { bp.id().str(), body_part_name( bp ), true } );
    }
    const std::optional<int> idx = query_indexed_option(
                                       world, "npctalk::pick_bodypart", "pick_bodypart", title,
                                       std::move( options ), allow_cancel );
    if( !idx || static_cast<std::size_t>( *idx ) >= final_bp.size() ) {
        return -1;
    }
    return *idx;
}

std::optional<tripoint_bub_ms> prompt_query_tile( ccb::sim::WorldRuntime *const wr, bool is_avatar,
        const std::string &type, tripoint_bub_ms center, const std::string &message, int range,
        bool /*z_level*/ )
{
    if( !is_avatar || wr == nullptr || wr->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    const Character &avatar_char = wr->u();
    map &here = target_map( wr, avatar_char );
    if( type == "anywhere" ) {
        const tripoint_abs_ms abs_center = here.get_abs( center );
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                             "npctalk::query_tile_anywhere", message );
        spec.suggested_target = ccb::protocol::world_coord{
            abs_center.x(), abs_center.y(), abs_center.z()
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, std::move( spec ) );
        if( ans && !ans->cancelled && ans->target_coord ) {
            return here.get_bub( tripoint_abs_ms(
                                     ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
        }
    } else if( type == "line_of_sight" ) {
        const tripoint_abs_ms origin = ( avatar_char.world() != nullptr ? avatar_char.world()->u() :
                                         avatar_char ).pos_abs();
        ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                             "ranged::dialogue_los", message,
        { { "range", std::to_string( range ), true } } );
        spec.suggested_target = ccb::protocol::world_coord{
            origin.x(), origin.y(), origin.z()
        };
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    wr, std::move( spec ) );
        if( ans && !ans->cancelled && ans->target_coord ) {
            return here.get_bub( tripoint_abs_ms(
                                     ans->target_coord->x, ans->target_coord->y, ans->target_coord->z ) );
        }
    } else {
        debugmsg( string_format( "Invalid selection type: %s", type ) );
    }
    return std::nullopt;
}

std::optional<tripoint_abs_omt> prompt_query_omt( ccb::sim::WorldRuntime *const wr, bool is_avatar,
        const std::string &message, const tripoint_abs_omt &target_pos, int /*distance*/ )
{
    if( !is_avatar ) {
        return std::nullopt;
    }
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                         "npctalk::query_omt", message );
    spec.suggested_target = ccb::protocol::world_coord{
        target_pos.x(), target_pos.y(), target_pos.z()
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr, std::move( spec ) );
    if( ans && !ans->cancelled && ans->target_coord ) {
        return tripoint_abs_omt( ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
    }
    return std::nullopt;
}

std::optional<std::string> prompt_set_string_var( ccb::sim::WorldRuntime *const wr,
        const string_var_input_params &params )
{
    const std::string prompt = !params.label.empty() ? params.label : params.description;
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr, ccb::protocol::ChoiceSpec::text_input( "npctalk::set_string_var", prompt ) );
    if( !ans || ans->cancelled ) {
        return std::nullopt;
    }
    return ans->text_value;
}

item_location prompt_inv_pick_map_item( ccb::sim::WorldRuntime *const world,
                                        Character &guy, const std::string &title,
                                        const tripoint_bub_ms &center, int min_radius,
                                        int max_radius, bool accessible,
                                        const item_location_filter &filter )
{
    ccb::sim::WorldRuntime *const wr = guy.world() != nullptr ? guy.world() : world;
    std::vector<item_location> candidates =
        collect_map_item_candidates( wr, guy, center, min_radius, max_radius, accessible, filter );
    if( candidates.empty() ) {
        return item_location{};
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( std::size_t i = 0; i < candidates.size(); ++i ) {
        options.push_back( { std::to_string( i ), candidates[i]->tname(), true } );
    }
    const std::optional<int> idx = query_indexed_option(
                                       wr, "npctalk::pick_map_item", "pick_map_item", title,
                                       std::move( options ) );
    if( !idx || static_cast<std::size_t>( *idx ) >= candidates.size() ) {
        return item_location{};
    }
    return candidates[*idx];
}

drop_locations prompt_inv_multipick_map_items( ccb::sim::WorldRuntime *const world,
        Character &guy, const std::string &title,
        const tripoint_bub_ms &center, int min_radius,
        int max_radius, bool accessible,
        const item_location_filter &filter )
{
    drop_locations selected;
    ccb::sim::WorldRuntime *const wr = guy.world() != nullptr ? guy.world() : world;
    std::vector<item_location> candidates =
        collect_map_item_candidates( wr, guy, center, min_radius, max_radius, accessible, filter );
    if( candidates.empty() ) {
        return selected;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( std::size_t i = 0; i < candidates.size(); ++i ) {
        options.push_back( { std::to_string( i ), candidates[i]->tname(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_many(
                    "npctalk::multipick_map_items", title, std::move( options ) ) );
    if( ans && !ans->cancelled ) {
        for( const int idx : ans->selected_indices ) {
            if( idx >= 0 && static_cast<std::size_t>( idx ) < candidates.size() ) {
                selected.emplace_back( candidates[idx], candidates[idx]->count() );
            }
        }
    }
    return selected;
}

} // namespace ccb::internal::dialogue_split
