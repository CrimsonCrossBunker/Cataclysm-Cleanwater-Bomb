#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <climits>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/travel_activity.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_type.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/dialogue.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/character/player_control.h"
#include "domains/map/line.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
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
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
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
#include "domains/systems/zzip.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "domains/game/sim_world.h"

static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const efftype_id effect_gliding( "gliding" );
static const itype_id itype_grapnel( "grapnel" );
static const itype_id itype_rope_30( "rope_30" );
static const json_character_flag json_flag_WEB_RAPPEL( "WEB_RAPPEL" );
static const skill_id skill_dodge( "dodge" );
static const ter_str_id ter_t_elevator( "t_elevator" );
static const ter_str_id ter_t_lava( "t_lava" );
static const ter_str_id ter_t_manhole_cover( "t_manhole_cover" );
static const trait_id trait_VINES2( "VINES2" );
static const trait_id trait_VINES3( "VINES3" );

namespace
{

bool is_choice_pending( const ccb::sim::WorldRuntime *const wr ) noexcept
{
    const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( wr );
    return session != nullptr && session->has_pending_choice();
}

bool confirm_choice( ccb::sim::WorldRuntime *const wr, const char *const id,
                     const std::string &prompt )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            wr, ccb::protocol::ChoiceSpec::confirm( id, prompt, false ) );
    return ans != nullptr && !ans->cancelled && ans->confirmed;
}

} // namespace

namespace ccb::domains::game
{

bool cancel_activity_or_ignore_query( ccb::sim::WorldRuntime &wr, const distraction_type type,
                                      const std::string &text )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( ccb::domains::character::has_distant_destination( sw.u ) ) {
        if( ccb::internal::game_split::cancel_auto_move( sw.u, text ) ) {
            return true;
        } else {
            if( is_choice_pending( &wr ) ) {
                return false;
            }
            ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
            return false;
        }
    }
    if( !sw.u.mind().activity || sw.u.mind().activity.is_distraction_ignored( type ) ) {
        return false;
    }

    const std::string prompt_msg = string_format(
                                       pgettext( "cancel_activity_or_ignore_query", "%s %s" ),
                                       text, sw.u.mind().activity.get_stop_phrase() );
    const std::vector<ccb::protocol::ChoiceOption> opts = {
        { "YES", _( "Yes" ), true },
        { "NO", _( "No" ), true },
        { "MANAGER", _( "Manager" ), true },
        { "IGNORE", _( "Ignore" ), true }
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            &wr,
            ccb::protocol::ChoiceSpec::select_one(
                "game::cancel_activity_or_ignore_query", prompt_msg, opts, false ) );
    if( ans == nullptr ) {
        return false;
    }
    std::string action = "NO";
    if( !ans->cancelled ) {
        if( !ans->selected_id.empty() ) {
            action = ans->selected_id;
        } else if( ans->selected_index && *ans->selected_index >= 0 &&
                   static_cast<size_t>( *ans->selected_index ) < opts.size() ) {
            action = opts[*ans->selected_index].id;
        }
    }

    if( action == "YES" ) {
        sw.u.cancel_activity();
        return true;
    }
    if( action == "IGNORE" ) {
        sw.u.mind().activity.ignore_distraction( type );
        for( player_activity &activity : sw.u.mind().backlog ) {
            activity.ignore_distraction( type );
        }
    }
    if( action == "MANAGER" ) {
        sw.u.cancel_activity();
        ccb::sim::prompts::show_distraction_manager_ui();
        return true;
    }

    ccb::sim::session::redraw_viewport();
    ccb::sim::session::refresh_display();

    return false;
}

bool portal_storm_query( ccb::sim::WorldRuntime &wr, const distraction_type type,
                         const std::string &text )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( ccb::domains::character::has_distant_destination( sw.u ) ) {
        if( ccb::internal::game_split::cancel_auto_move( sw.u, text ) ) {
            return true;
        } else {
            if( is_choice_pending( &wr ) ) {
                return false;
            }
            ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
            return false;
        }
    }
    if( !sw.u.mind().activity || sw.u.mind().activity.is_distraction_ignored( type ) ) {
        return false;
    }

    const std::vector<ccb::protocol::ChoiceOption> opts = {
        { "YES0", _( "Yes" ), true },
        { "YES1", _( "Yes" ), true },
        { "YES2", _( "Yes" ), true }
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            &wr,
            ccb::protocol::ChoiceSpec::select_one(
                "game::portal_storm_query", text, opts, false ) );
    if( ans == nullptr ) {
        return false;
    }

    // ensure it never happens again during this activity - shouldn't be an issue anyway
    sw.u.mind().activity.ignore_distraction( type );
    for( player_activity &activity : sw.u.mind().backlog ) {
        activity.ignore_distraction( type );
    }

    ccb::sim::session::redraw_viewport();
    ccb::sim::session::refresh_display();

    return false;
}

bool cancel_activity_query( ccb::sim::WorldRuntime &wr, const std::string &text )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.u.has_destination() ) {
        if( ccb::internal::game_split::cancel_auto_move( sw.u, text ) ) {
            return true;
        } else {
            if( is_choice_pending( &wr ) ) {
                return false;
            }
            if( ccb::domains::character::has_distant_destination( sw.u ) ) {
                ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
                return false;
            }
        }
    }
    if( !sw.u.mind().activity ) {
        return false;
    }
    ccb::sim::session::invalidate_main_ui();
    if( confirm_choice( &wr, "game::cancel_activity_query",
                        string_format( "%s %s", text, sw.u.mind().activity.get_stop_phrase() ) ) ) {
        sw.u.cancel_activity();
        ccb::domains::character::abort_automove( sw.u );
        sw.u.resume_backlog_activity();
        return true;
    }
    return false;
}
bool check_zone( const ccb::sim::WorldRuntime &wr, const zone_type_id &type,
                 const tripoint_bub_ms &where )
{
    map &here = wr.current_map();

    return wr.zones()->has( type, here.get_abs( where ) );
}

bool check_near_zone( const ccb::sim::WorldRuntime &wr, const zone_type_id &type,
                      const tripoint_bub_ms &where )
{
    map &here = wr.current_map();

    return wr.zones()->has_near( type, here.get_abs( where ) );
}

bool is_zones_manager_open( const ccb::sim::WorldRuntime &wr )
{
    return ccb::internal::game_split::sim_world_ref( wr ).zones_manager_open;
}
void try_activate_zone_sort_viewport( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    auto &zone_sort_viewport = ccb::domains::character::player_session( sw.u ).zone_sort_viewport;
    if( zone_sort_viewport.active ) {
        return;  // already active
    }

    std::unordered_set<tripoint_abs_ms> all_tiles;
    bool has_active_viewport = false;
    const activity_actor *sort_actor = nullptr;
    if( sw.u.mind().activity && sw.u.mind().activity.id() == ACT_MOVE_LOOT && sw.u.mind().activity.actor ) {
        if( sw.u.mind().activity.actor->collect_zone_sort_viewport_tiles(
                all_tiles, has_active_viewport ) ) {
            sort_actor = sw.u.mind().activity.actor.get();
        }
    }
    if( !sort_actor ) {
        const player_activity &dest = ccb::domains::character::peek_destination_activity( sw.u );
        if( !dest.is_null() && dest.id() == ACT_MOVE_LOOT && dest.actor ) {
            if( dest.actor->collect_zone_sort_viewport_tiles(
                    all_tiles, has_active_viewport ) ) {
                sort_actor = dest.actor.get();
            }
        }
    }

    if( !sort_actor || !has_active_viewport || all_tiles.empty() ) {
        return;
    }

    zone_sorting::viewport_bbox bbox = zone_sorting::calc_zone_bbox( all_tiles );
    const auto [tw_w, tw_h] = ccb::sim::session::terrain_window_size();
    int target = zone_sorting::calc_target_zoom(
                     bbox.width(), bbox.height(),
                     tw_w, tw_h,
                     ccb::sim::session::get_zoom(), sort_actor->zone_sort_viewport_restore_zoom( true ).value_or( ccb::sim::session::get_zoom() ) );

    zone_sort_viewport.active = true;
    zone_sort_viewport.center = bbox.centroid;
    zone_sort_viewport.target_zoom = target;
    zone_sort_viewport.bbox_min = bbox.min_corner;
    zone_sort_viewport.bbox_max = bbox.max_corner;
    if( !test_mode ) {
        ccb::sim::session::set_zoom( target );
        ccb::sim::session::mark_main_ui_resize();
    }
}
std::optional<tripoint_bub_ms> find_stairs( ccb::sim::WorldRuntime &, const map &mp, int z_after,
        const tripoint_bub_ms &pos )
{
    if( !mp.inbounds( pos ) || !mp.inbounds_z( z_after ) ) {
        return std::nullopt;
    }
    const int movez = z_after - pos.z();
    const bool going_down_1 = movez == -1;
    const bool going_up_1 = movez == 1;

    // If there are stairs on the same x and y as we currently are, use those
    if( going_down_1 && mp.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos + tripoint::below ) ) {
        return pos + tripoint::below;
    }
    if( going_up_1 && mp.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos + tripoint::above ) ) {
        return pos + tripoint::above;
    }
    // We did not find stairs directly above or below, so search the map for them
    // If there's empty space right below us, we can just go down that way.
    int best = INT_MAX;
    std::optional<tripoint_bub_ms> stairs;
    const int omtilesz = SEEX * 2 - 1;
    const tripoint_abs_ms abs_omt_base( project_to<coords::ms>( project_to<coords::omt>( mp.get_abs(
                pos ) ) ) );

    tripoint_bub_ms omtile_align_start( mp.get_bub( tripoint_abs_ms( abs_omt_base.xy(),
            z_after ) ) );
    tripoint_bub_ms omtile_align_end( omtile_align_start + point( omtilesz, omtilesz ) );

    if( !ccb::domains::maps::is_open_air( mp,  pos ) ) {
        for( const tripoint_bub_ms &dest : mp.points_in_rectangle( omtile_align_start,
                omtile_align_end ) ) {
            if( rl_dist( pos, dest ) <= best &&
                ( ( going_down_1 && mp.has_flag( ter_furn_flag::TFLAG_GOES_UP, dest ) ) ||
                  ( going_up_1 && ( mp.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, dest ) ||
                                    mp.ter( dest ) == ter_t_manhole_cover ) ) ||
                  ( ( movez == 2 || movez == -2 ) && mp.ter( dest ) == ter_t_elevator ) ) ) {
                stairs.emplace( dest );
                best = rl_dist( pos, dest );
            }
        }
    }

    return stairs;
}

std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, map &mp,
        const int z_after, bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos )
{
    return find_or_make_stairs( wr, ccb::internal::game_split::sim_world_ref( wr ).u, mp, z_after,
                                rope_ladder, peeking, pos, nullptr );
}

} // namespace ccb::domains::game

std::string Creature::describe_stairs_blocker() const
{
    //~ %s is some monster
    return string_format( _( "There's a %s in the way!" ), get_name() );
}

std::string monster::describe_stairs_blocker() const
{
    //~ %s is some monster
    return string_format( _( "There's a %s in the way!" ), get_name() );
}

std::string npc::describe_stairs_blocker() const
{
    //~ %s is the name of hostile NPC
    return string_format( _( "%s is in the way!" ), get_name() );
}

namespace
{

bool confirm_stairs_blocker( const ccb::sim::WorldRuntime &wr, Character &who,
                             const tripoint_bub_ms &stairs_pos, bool peeking,
                             bool local_input, const vertical_move_choices *choices )
{
    creature_tracker &creatures = *( who.world() != nullptr ? who.world() : &wr )->creatures();
    Creature *blocking_creature = creatures.creature_at( stairs_pos );
    if( !blocking_creature ) {
        return true;
    }
    const ccb::sim::WorldRuntime *const rt = blocking_creature->world() != nullptr ?
        blocking_creature->world() : &wr;
    if( blocking_creature != &who && rt->controls() != nullptr &&
        rt->controls()->controlled( *blocking_creature ) ) {
        who.add_msg_if_player( _( "Another player is blocking the stairs." ) );
        return false;
    }
    const bool would_move = blocking_creature->yields_stairs_passage();
    const std::string msg = blocking_creature->describe_stairs_blocker();

    if( peeking && !would_move ) {
        who.add_msg_if_player( msg );
        return false;
    }
    if( !would_move && !( choices ? choices->allow_blocker : local_input &&
                          confirm_choice( who.world(), "game::stairs_push_past",
                                          string_format(
                                              //~ %s is a warning about monster/hostile NPC in the way, e.g. "There's a zombie in the way!"
                                              _( "%s  Attempt to push past?  You may have to fight your way back up." ),
                                              msg ) ) ) ) {
        if( !is_choice_pending( who.world() ) ) {
            who.add_msg_if_player( msg );
        }
        return false;
    }
    return true;
}

std::optional<tripoint_bub_ms> resolve_ascend_without_stairs( ccb::sim::WorldRuntime &wr,
        Character &who, const map &mp, const tripoint_bub_ms &stairs_pos, bool local_input,
        const vertical_move_choices *choices )
{
    if( mp.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, stairs_pos ) ) {
        return stairs_pos;
    }
    if( ccb::domains::maps::has_floor_or_support( mp, stairs_pos ) ) {
        if( !( choices ? choices->allow_one_way : local_input &&
               confirm_choice( who.world(), "game::stairs_one_way_up",
                               _( "You may be unable to return back down these stairs.  Continue up?" ) ) ) ) {
            return std::nullopt;
        }
        return stairs_pos;
    }

    // query for target, same as climbing
    std::vector<tripoint_bub_ms> pts;
    for( const tripoint_bub_ms &pt : mp.points_in_radius( stairs_pos, 1 ) ) {
        if( mp.passable_through( pt ) ) {
            pts.push_back( pt );
        }
    }

    if( pts.empty() ) {
        who.add_msg_if_player( m_info,
                               _( "You can't climb here - there is no terrain above you that would support your weight." ) );
        return std::nullopt;
    }

    const std::optional<tripoint_bub_ms> pnt = choices ?
            ( choices->landing && mp.inbounds( *choices->landing ) ?
              std::make_optional( mp.get_bub( *choices->landing ) ) : std::nullopt ) :
            local_input ? ccb::domains::game::point_selection_menu( wr, pts ) : std::nullopt;
    if( !pnt || std::find( pts.begin(), pts.end(), *pnt ) == pts.end() ) {
        return std::nullopt;
    }
    return pnt;
}

bool resolve_sheer_drop_descent( Character &who, const character_action_guard &lifetime,
                                 bool &rope_ladder, bool local_input,
                                 const vertical_move_choices *choices )
{
    if( who.has_flag( json_flag_WEB_RAPPEL ) ) {
        if( choices ? choices->drop_aid == "web" : local_input &&
            confirm_choice( who.world(), "game::stairs_web_descend",
                            _( "There is a sheer drop halfway down.  Web-descend?" ) ) ) {
            rope_ladder = true;
            if( ccb::sim::random::range( who.world(),  4, 8 ) < who.get_skill_level( skill_dodge ) ) {
                who.add_msg_if_player(
                    _( "You attach a web and dive down headfirst, flipping upright and landing on your feet." ) );
            } else {
                who.add_msg_if_player(
                    _( "You securely web up and work your way down, lowering yourself safely." ) );
            }
            return true;
        }
        return false;
    }
    if( who.has_trait( trait_VINES2 ) || who.has_trait( trait_VINES3 ) ) {
        if( choices ? choices->drop_aid == "vines" : local_input &&
            confirm_choice( who.world(), "game::stairs_vines_descend",
                            _( "There is a sheer drop halfway down.  Use your vines to descend?" ) ) ) {
            if( who.has_trait( trait_VINES2 ) ) {
                if( choices ? choices->detach_vine : local_input &&
                    confirm_choice( who.world(), "game::stairs_detach_vine",
                                    _( "Detach a vine?  It'll hurt, but you'll be able to climb back up…" ) ) ) {
                    rope_ladder = true;
                    who.add_msg_if_player( m_bad,
                                           _( "You descend on your vines, though leaving a part of you behind stings." ) );
                    who.mod_pain( 5 );
                    who.apply_damage( nullptr, bodypart_id( "torso" ), 5 );
                    if( !lifetime ) {
                        return false;
                    }
                    who.mod_stored_kcal( -87 );
                    who.mod_thirst( 10 );
                } else if( !is_choice_pending( who.world() ) ) {
                    who.add_msg_if_player( _( "You gingerly descend using your vines." ) );
                } else {
                    return false;
                }
            } else {
                who.add_msg_if_player(
                    _( "You effortlessly lower yourself and leave a vine rooted for future use." ) );
                rope_ladder = true;
                who.mod_stored_kcal( -87 );
                who.mod_thirst( 10 );
            }
            return true;
        }
        return false;
    }
    if( who.has_amount( itype_grapnel, 1 ) ) {
        if( choices ? choices->drop_aid == "grapnel" : local_input &&
            confirm_choice( who.world(), "game::stairs_grapnel_descend",
                            _( "There is a sheer drop halfway down.  Climb your grappling hook down?" ) ) ) {
            rope_ladder = true;
            for( item &used_item : who.use_amount( itype_grapnel, 1 ) ) {
                ccb::domains::items::spill_contents( used_item, who );
            }
            return true;
        }
        return false;
    }
    if( who.has_amount( itype_rope_30, 1 ) ) {
        if( choices ? choices->drop_aid == "rope" : local_input &&
            confirm_choice( who.world(), "game::stairs_rope_descend",
                            _( "There is a sheer drop halfway down.  Climb your rope down?" ) ) ) {
            rope_ladder = true;
            for( item &used_item : who.use_amount( itype_rope_30, 1 ) ) {
                ccb::domains::items::spill_contents( used_item, who );
            }
            return true;
        }
        return false;
    }
    return choices ? choices->drop_aid == "jump" : local_input &&
           confirm_choice( who.world(), "game::stairs_jump",
                           _( "There is a sheer drop halfway down.  Jump?" ) );
}

} // namespace

namespace ccb::domains::game
{

std::optional<tripoint_bub_ms> find_or_make_stairs( ccb::sim::WorldRuntime &wr, Character &who,
        map &mp, const int z_after, bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos,
        const vertical_move_choices *choices )
{
    const bool is_actor = who.pos_bub( mp ) == pos;
    const bool local_input = &who == &ccb::internal::game_split::sim_world_ref( wr ).u && !choices;
    const tripoint_abs_ms origin = who.pos_abs();
    const character_action_guard lifetime( who );
    if( !lifetime || !mp.inbounds_z( z_after ) ) {
        return std::nullopt;
    }
    const int movez = z_after - pos.z();

    // Try to find the stairs.
    std::optional<tripoint_bub_ms> stairs = find_stairs( wr, mp, z_after, pos );

    if( stairs.has_value() ) {
        if( choices && choices->landing && mp.get_abs( *stairs ) != *choices->landing ) {
            return std::nullopt;
        }
        if( is_actor && !confirm_stairs_blocker( wr, who, *stairs, peeking, local_input,
                choices ) ) {
            return std::nullopt;
        }
        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( !is_actor || peeking ) {
        return std::nullopt;
    }
    // No stairs found! Try to make some
    rope_ladder = false;
    stairs.emplace( pos );
    stairs->z() = z_after;
    if( movez < 0 && choices && choices->landing && mp.get_abs( *stairs ) != *choices->landing ) {
        return std::nullopt;
    }
    // Check the destination area for lava.
    if( mp.ter( *stairs ) == ter_t_lava ) {
        if( movez < 0 &&
            !( choices ? choices->allow_one_way : local_input &&
               confirm_choice( who.world(), "game::stairs_lava_down",
                               _( "There is a LOT of heat coming out of there, even the stairs have melted away.  Jump down?  You won't be able to get back up." ) ) ) ) {
            return std::nullopt;
        }
        if( movez > 0 &&
            !( choices ? choices->allow_one_way : local_input &&
               confirm_choice( who.world(), "game::stairs_lava_up",
                               _( "There is a LOT of heat coming out of there.  Push through the half-molten rocks and ascend?  You will not be able to get back down." ) ) ) ) {
            return std::nullopt;
        }

        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( who.has_effect( effect_gliding ) && ccb::domains::maps::is_open_air( mp, who.pos_bub( mp ) ) ) {
        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( movez > 0 ) {
        stairs = resolve_ascend_without_stairs( wr, who, mp, *stairs, local_input, choices );
        // Manhole covers need this to work
        // Maybe require manhole cover here and fail otherwise?
        if( !stairs || !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( mp.impassable( *stairs ) ) {
        who.add_msg_if_player( _( "Halfway down, the way down becomes blocked off." ) );
        return std::nullopt;
    }

    if( !resolve_sheer_drop_descent( who, lifetime, rope_ladder, local_input, choices ) ) {
        return std::nullopt;
    }

    if( !lifetime || who.pos_abs() != origin ) {
        return std::nullopt;
    }
    return stairs;
}
// Redraw window and show spinner, so cata window doesn't look frozen while pathfinding on overmap
void display_om_pathfinding_progress( size_t /* open_set */, size_t /* known_size */ )
{
    ccb::sim::prompts::show_gameplay_wait_spinner( _( "Hang on a bit…" ) );
}

void wait_popup_reset( ccb::sim::WorldRuntime & )
{
    ccb::sim::prompts::reset_gameplay_wait_popup();
}

} // namespace ccb::domains::game
