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

#include "action.h"
#include "activity_actor_definitions.h"
#include "activities/travel_activity.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "bodypart.h"
#include "butchery.h"
#include "cached_options.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "dialogue.h"
#include "sim/prompts/session_prompt_port.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "sim/world/world_runtime.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "sim/prompts/movement_prompt_port.h"
#include "player_control.h"
#include "line.h"
#include "loading_ui.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "north_america.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "options.h"
#include "domains/systems/output_text.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "worldfactory.h"
#include "zzip.h"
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
            ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
            return false;
        }
    }
    if( !sw.u.mind().activity || sw.u.mind().activity.is_distraction_ignored( type ) ) {
        return false;
    }

    const std::string action =
        ccb::sim::prompts::prompt_cancel_activity_or_ignore(
            text, sw.u.mind().activity.get_stop_phrase() );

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

    ccb::sim::prompts::redraw_gameplay_ui();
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
            ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
            return false;
        }
    }
    if( !sw.u.mind().activity || sw.u.mind().activity.is_distraction_ignored( type ) ) {
        return false;
    }

    ccb::sim::prompts::prompt_portal_storm_ack( text );

    // ensure it never happens again during this activity - shouldn't be an issue anyway
    sw.u.mind().activity.ignore_distraction( type );
    for( player_activity &activity : sw.u.mind().backlog ) {
        activity.ignore_distraction( type );
    }

    ccb::sim::prompts::redraw_gameplay_ui();
    ccb::sim::session::refresh_display();

    return false;
}

bool cancel_activity_query( ccb::sim::WorldRuntime &wr, const std::string &text )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( sw.u.has_destination() ) {
        if( ccb::internal::game_split::cancel_auto_move( sw.u, text ) ) {
            return true;
        } else if( ccb::domains::character::has_distant_destination( sw.u ) ) {
            ccb::domains::character::set_destination( sw.u,  ccb::domains::character::get_auto_move_route( sw.u ), player_activity( travel_activity_actor() ) );
            return false;
        }
    }
    if( !sw.u.mind().activity ) {
        return false;
    }
    ccb::sim::session::invalidate_main_ui();
    if( ccb::sim::prompts::confirm_gameplay_yn( "game::cancel_activity_query",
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

    if( ( peeking && !would_move )
        || ( !would_move && !( choices ? choices->allow_blocker : local_input &&
                               ccb::sim::prompts::confirm_movement_yn(
                                   "game::stairs_push_past",
                                   string_format(
                                       //~ %s is a warning about monster/hostile NPC in the way, e.g. "There's a zombie in the way!"
                                       _( "%s  Attempt to push past?  You may have to fight your way back up." ),
                                       msg ) ) ) ) ) {
        who.add_msg_if_player( msg );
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
               ccb::sim::prompts::confirm_movement_yn(
                   "game::stairs_one_way_up",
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
            ccb::sim::prompts::confirm_gameplay_yn(
                "game::stairs_web_descend",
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
            ccb::sim::prompts::confirm_gameplay_yn(
                "game::stairs_vines_descend",
                _( "There is a sheer drop halfway down.  Use your vines to descend?" ) ) ) {
            if( who.has_trait( trait_VINES2 ) ) {
                if( choices ? choices->detach_vine : local_input &&
                    ccb::sim::prompts::confirm_gameplay_yn(
                        "game::stairs_detach_vine",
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
                } else {
                    who.add_msg_if_player( _( "You gingerly descend using your vines." ) );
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
            ccb::sim::prompts::confirm_gameplay_yn(
                "game::stairs_grapnel_descend",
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
            ccb::sim::prompts::confirm_gameplay_yn(
                "game::stairs_rope_descend",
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
           ccb::sim::prompts::confirm_gameplay_yn(
               "game::stairs_jump",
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
               ccb::sim::prompts::confirm_movement_yn(
                   "game::stairs_lava_down",
                   _( "There is a LOT of heat coming out of there, even the stairs have melted away.  Jump down?  You won't be able to get back up." ) ) ) ) {
            return std::nullopt;
        }
        if( movez > 0 &&
            !( choices ? choices->allow_one_way : local_input &&
               ccb::sim::prompts::confirm_movement_yn(
                   "game::stairs_lava_up",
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
