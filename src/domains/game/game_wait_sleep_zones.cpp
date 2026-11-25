#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <climits>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "bodypart.h"
#include "butchery.h"
#include "cached_options.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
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
#include "dialogue.h"
#include "distraction_manager.h"
#include "editmap.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "item.h"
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
#include "line.h"
#include "live_view.h"
#include "loading_ui.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "npc.h"
#include "npc_lifetime.h"
#include "npctrade.h"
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
#include "popup.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "ui_helpers.h"
#include "ui_manager.h"
#include "uistate.h"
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
#include "zzip.h"

static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );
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

bool game::cancel_activity_or_ignore_query( const distraction_type type, const std::string &text )
{
    if( u.has_distant_destination() ) {
        if( ccb::internal::game_split::cancel_auto_move( u, text ) ) {
            return true;
        } else {
            u.set_destination( u.get_auto_move_route(), player_activity( ACT_TRAVELLING ) );
            return false;
        }
    }
    if( !u.activity || u.activity.is_distraction_ignored( type ) ) {
        return false;
    }

    std::string action;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::string prompt_msg = string_format(
                                           pgettext( "cancel_activity_or_ignore_query", "%s %s" ),
                                           text, u.activity.get_stop_phrase() );
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES", _( "Yes" ), true },
            { 1, "NO", _( "No" ), true },
            { 2, "MANAGER", _( "Manager" ), true },
            { 3, "IGNORE", _( "Ignore" ), true }
        };
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "game::cancel_activity_or_ignore_query", prompt_msg, options, false );
        if( !chosen.has_value() || *chosen < 0 || *chosen == 1 ) {
            action = "NO";
        } else if( *chosen == 0 ) {
            action = "YES";
        } else if( *chosen == 2 ) {
            action = "MANAGER";
        } else if( *chosen == 3 ) {
            action = "IGNORE";
        } else {
            action = "NO";
        }
    } else {
        const bool force_uc = get_option<bool>( "FORCE_CAPITAL_YN" );
        const auto &allow_key = force_uc ? input_context::disallow_lower_case_or_non_modified_letters
                                : input_context::allow_all_keys;

        action = query_popup()
                 .preferred_keyboard_mode( keyboard_mode::keycode )
                 .context( "CANCEL_ACTIVITY_OR_IGNORE_QUERY" )
                 .message( force_uc && !is_keycode_mode_supported() ?
                           pgettext( "cancel_activity_or_ignore_query",
                                     "<color_light_red>%s %s (Case Sensitive)</color>" ) :
                           pgettext( "cancel_activity_or_ignore_query",
                                     "<color_light_red>%s %s</color>" ),
                           text, u.activity.get_stop_phrase() )
                 .option( "YES", allow_key )
                 .option( "NO", allow_key )
                 .option( "MANAGER", allow_key )
                 .option( "IGNORE", allow_key )
                 .query()
                 .action;
    }

    if( action == "YES" ) {
        u.cancel_activity();
        return true;
    }
    if( action == "IGNORE" ) {
        u.activity.ignore_distraction( type );
        for( player_activity &activity : u.backlog ) {
            activity.ignore_distraction( type );
        }
    }
    if( action == "MANAGER" ) {
        u.cancel_activity();
        if( !ccb::core::has_active_ui_prompt_hook() ) {
            get_distraction_manager().show();
        }
        return true;
    }

    ui_manager::redraw();
    refresh_display();

    return false;
}

bool game::portal_storm_query( const distraction_type type, const std::string &text )
{
    if( u.has_distant_destination() ) {
        if( ccb::internal::game_split::cancel_auto_move( u, text ) ) {
            return true;
        } else {
            u.set_destination( u.get_auto_move_route(), player_activity( ACT_TRAVELLING ) );
            return false;
        }
    }
    if( !u.activity || u.activity.is_distraction_ignored( type ) ) {
        return false;
    }

    static const std::vector<nc_color> color_list = {
        c_light_red, c_red, c_green, c_light_green,
        c_blue, c_light_blue, c_yellow
    };
    const nc_color color = random_entry( color_list );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "YES0", _( "Yes" ), true },
            { 1, "YES1", _( "Yes" ), true },
            { 2, "YES2", _( "Yes" ), true }
        };
        ( void )ccb::core::try_headless_choose(
            "game::portal_storm_query", text, options, false );
    } else {
        query_popup()
        .context( "YES_QUERY" )
        .message( "%s", text )
        .option( "YES0" )
        .option( "YES1" )
        .option( "YES2" )
        .default_color( color )
        .query();
    }

    // ensure it never happens again during this activity - shouldn't be an issue anyway
    u.activity.ignore_distraction( type );
    for( player_activity &activity : u.backlog ) {
        activity.ignore_distraction( type );
    }

    ui_manager::redraw();
    refresh_display();

    return false;
}

bool game::cancel_activity_query( const std::string &text )
{
    if( u.has_destination() ) {
        if( ccb::internal::game_split::cancel_auto_move( u, text ) ) {
            return true;
        } else if( u.has_distant_destination() ) {
            u.set_destination( u.get_auto_move_route(), player_activity( ACT_TRAVELLING ) );
            return false;
        }
    }
    if( !u.activity ) {
        return false;
    }
    g->invalidate_main_ui_adaptor();
    if( ccb::internal::game_split::confirm_yn_or_headless( "game::cancel_activity_query",
            string_format( "%s %s", text, u.activity.get_stop_phrase() ) ) ) {
        u.cancel_activity();
        u.abort_automove();
        u.resume_backlog_activity();
        return true;
    }
    return false;
}
bool game::check_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const
{
    map &here = get_map();

    return zone_manager::get_manager().has( type, here.get_abs( where ) );
}

bool game::check_near_zone( const zone_type_id &type, const tripoint_bub_ms &where ) const
{
    map &here = get_map();

    return zone_manager::get_manager().has_near( type, here.get_abs( where ) );
}

bool game::is_zones_manager_open() const
{
    return zones_manager_open;
}
void game::try_activate_zone_sort_viewport()
{
    if( u.zone_sort_viewport.active ) {
        return;  // already active
    }
    if( !u.is_avatar() ) {
        return;
    }

    const zone_sort_activity_actor *actor = nullptr;

    if( u.activity && u.activity.id() == ACT_MOVE_LOOT ) {
        actor = dynamic_cast<const zone_sort_activity_actor *>( u.activity.actor.get() );
    }
    if( !actor ) {
        const player_activity &dest = u.peek_destination_activity();
        if( !dest.is_null() && dest.id() == ACT_MOVE_LOOT ) {
            actor = dynamic_cast<const zone_sort_activity_actor *>( dest.actor.get() );
        }
    }

    if( !actor || !actor->viewport_was_active ) {
        return;
    }

    std::unordered_set<tripoint_abs_ms> all_tiles = actor->get_coord_set();
    for( const tripoint_abs_ms &d : actor->get_dropoff_coords() ) {
        all_tiles.insert( d );
    }
    if( all_tiles.empty() ) {
        return;
    }

    zone_sorting::viewport_bbox bbox = zone_sorting::calc_zone_bbox( all_tiles );
    int target = zone_sorting::calc_target_zoom(
                     bbox.width(), bbox.height(),
                     TERRAIN_WINDOW_WIDTH, TERRAIN_WINDOW_HEIGHT,
                     get_zoom(), actor->viewport_saved_zoom );

    u.zone_sort_viewport.active = true;
    u.zone_sort_viewport.center = bbox.centroid;
    u.zone_sort_viewport.target_zoom = target;
    u.zone_sort_viewport.bbox_min = bbox.min_corner;
    u.zone_sort_viewport.bbox_max = bbox.max_corner;
    if( !test_mode ) {
        set_zoom( target );
        mark_main_ui_adaptor_resize();
    }
}
std::optional<tripoint_bub_ms> game::find_stairs( const map &mp, int z_after,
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

    if( !mp.is_open_air( pos ) ) {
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

std::optional<tripoint_bub_ms> game::find_or_make_stairs( map &mp, const int z_after,
        bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos )
{
    return find_or_make_stairs( get_avatar(), mp, z_after, rope_ladder, peeking, pos, nullptr );
}

std::optional<tripoint_bub_ms> game::find_or_make_stairs( Character &who, map &mp,
        const int z_after, bool &rope_ladder, bool peeking, const tripoint_bub_ms &pos,
        const vertical_move_choices *choices )
{
    const bool is_actor = who.pos_bub( mp ) == pos;
    const bool local_input = who.is_avatar() && !choices;
    const tripoint_abs_ms origin = who.pos_abs();
    const character_action_guard lifetime( who );
    if( !lifetime || !mp.inbounds_z( z_after ) ) {
        return std::nullopt;
    }
    const int movez = z_after - pos.z();

    // Try to find the stairs.
    std::optional<tripoint_bub_ms> stairs = find_stairs( mp, z_after, pos );

    creature_tracker &creatures = get_creature_tracker();
    if( stairs.has_value() ) {
        if( choices && choices->landing && mp.get_abs( *stairs ) != *choices->landing ) {
            return std::nullopt;
        }
        if( !is_actor ) {
            if( !lifetime || who.pos_abs() != origin ) {
                return std::nullopt;
            }
            return stairs;
        }
        if( Creature *blocking_creature = creatures.creature_at( stairs.value() ) ) {
            npc *guy = dynamic_cast<npc *>( blocking_creature );
            monster *mon = dynamic_cast<monster *>( blocking_creature );
            const Character *other = blocking_creature->as_character();
            if( other && other != &who && ( other->is_avatar() || other->is_player_controlled() ) ) {
                who.add_msg_if_player( _( "Another player is blocking the stairs." ) );
                return std::nullopt;
            }
            bool would_move = ( guy && !guy->is_enemy() ) || ( mon && mon->friendly == -1 );
            std::string cr_name = blocking_creature->get_name();
            std::string msg;
            if( guy ) {
                //~ %s is the name of hostile NPC
                msg = string_format( _( "%s is in the way!" ), cr_name );
            } else {
                //~ %s is some monster
                msg = string_format( _( "There's a %s in the way!" ), cr_name );
            }

            if( ( peeking && !would_move )
                || ( !would_move && !( choices ? choices->allow_blocker : local_input &&
                                       ccb::internal::game_split::confirm_yn_or_headless(
                                           "game::stairs_push_past",
                                           string_format(
                                               //~ %s is a warning about monster/hostile NPC in the way, e.g. "There's a zombie in the way!"
                                               _( "%s  Attempt to push past?  You may have to fight your way back up." ),
                                               msg ) ) ) ) ) {
                who.add_msg_if_player( msg );
                return std::nullopt;
            }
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
               ccb::internal::game_split::confirm_yn_or_headless(
                   "game::stairs_lava_down",
                   _( "There is a LOT of heat coming out of there, even the stairs have melted away.  Jump down?  You won't be able to get back up." ) ) ) ) {
            return std::nullopt;
        }
        if( movez > 0 &&
            !( choices ? choices->allow_one_way : local_input &&
               ccb::internal::game_split::confirm_yn_or_headless(
                   "game::stairs_lava_up",
                   _( "There is a LOT of heat coming out of there.  Push through the half-molten rocks and ascend?  You will not be able to get back down." ) ) ) ) {
            return std::nullopt;
        }

        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( who.has_effect( effect_gliding ) && mp.is_open_air( who.pos_bub( mp ) ) ) {
        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( movez > 0 ) {
        if( !mp.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, *stairs ) ) {
            if( mp.has_floor_or_support( *stairs ) ) {
                if( !( choices ? choices->allow_one_way : local_input &&
                       ccb::internal::game_split::confirm_yn_or_headless(
                           "game::stairs_one_way_up",
                           _( "You may be unable to return back down these stairs.  Continue up?" ) ) ) ) {
                    return std::nullopt;
                }
            } else {
                // query for target, same as climbing
                std::vector<tripoint_bub_ms> pts;

                for( const tripoint_bub_ms &pt : mp.points_in_radius( *stairs, 1 ) ) {
                    if( mp.passable_through( pt ) ) {
                        pts.push_back( pt );
                    }
                }

                if( pts.empty() ) {
                    who.add_msg_if_player( m_info,
                                           _( "You can't climb here - there is no terrain above you that would support your weight." ) );
                    return std::nullopt;
                } else {
                    const std::optional<tripoint_bub_ms> pnt = choices ?
                        ( choices->landing && mp.inbounds( *choices->landing ) ?
                          std::make_optional( mp.get_bub( *choices->landing ) ) : std::nullopt ) :
                        local_input ? point_selection_menu( pts ) : std::nullopt;
                    if( !pnt || std::find( pts.begin(), pts.end(), *pnt ) == pts.end() ) {
                        return std::nullopt;
                    }
                    stairs = pnt;
                }
            }

        }
        // Manhole covers need this to work
        // Maybe require manhole cover here and fail otherwise?
        if( !lifetime || who.pos_abs() != origin ) {
            return std::nullopt;
        }
        return stairs;
    }

    if( mp.impassable( *stairs ) ) {
        who.add_msg_if_player( _( "Halfway down, the way down becomes blocked off." ) );
        return std::nullopt;
    }

    if( who.has_flag( json_flag_WEB_RAPPEL ) ) {
        if( choices ? choices->drop_aid == "web" : local_input &&
            ccb::internal::game_split::confirm_yn_or_headless(
                "game::stairs_web_descend",
                _( "There is a sheer drop halfway down.  Web-descend?" ) ) ) {
            rope_ladder = true;
            if( rng( 4, 8 ) < who.get_skill_level( skill_dodge ) ) {
                who.add_msg_if_player(
                    _( "You attach a web and dive down headfirst, flipping upright and landing on your feet." ) );
            } else {
                who.add_msg_if_player(
                    _( "You securely web up and work your way down, lowering yourself safely." ) );
            }
        } else {
            return std::nullopt;
        }
    } else if( who.has_trait( trait_VINES2 ) || who.has_trait( trait_VINES3 ) ) {
        if( choices ? choices->drop_aid == "vines" : local_input &&
            ccb::internal::game_split::confirm_yn_or_headless(
                "game::stairs_vines_descend",
                _( "There is a sheer drop halfway down.  Use your vines to descend?" ) ) ) {
            if( who.has_trait( trait_VINES2 ) ) {
                if( choices ? choices->detach_vine : local_input &&
                    ccb::internal::game_split::confirm_yn_or_headless(
                        "game::stairs_detach_vine",
                        _( "Detach a vine?  It'll hurt, but you'll be able to climb back up…" ) ) ) {
                    rope_ladder = true;
                    who.add_msg_if_player( m_bad,
                                           _( "You descend on your vines, though leaving a part of you behind stings." ) );
                    who.mod_pain( 5 );
                    who.apply_damage( nullptr, bodypart_id( "torso" ), 5 );
                    if( !lifetime ) {
                        return std::nullopt;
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
        } else {
            return std::nullopt;
        }
    } else if( who.has_amount( itype_grapnel, 1 ) ) {
        if( choices ? choices->drop_aid == "grapnel" : local_input &&
            ccb::internal::game_split::confirm_yn_or_headless(
                "game::stairs_grapnel_descend",
                _( "There is a sheer drop halfway down.  Climb your grappling hook down?" ) ) ) {
            rope_ladder = true;
            for( item &used_item : who.use_amount( itype_grapnel, 1 ) ) {
                used_item.spill_contents( who );
            }
        } else {
            return std::nullopt;
        }
    } else if( who.has_amount( itype_rope_30, 1 ) ) {
        if( choices ? choices->drop_aid == "rope" : local_input &&
            ccb::internal::game_split::confirm_yn_or_headless(
                "game::stairs_rope_descend",
                _( "There is a sheer drop halfway down.  Climb your rope down?" ) ) ) {
            rope_ladder = true;
            for( item &used_item : who.use_amount( itype_rope_30, 1 ) ) {
                used_item.spill_contents( who );
            }
        } else {
            return std::nullopt;
        }
    } else if( !( choices ? choices->drop_aid == "jump" : local_input &&
                  ccb::internal::game_split::confirm_yn_or_headless(
                      "game::stairs_jump",
                      _( "There is a sheer drop halfway down.  Jump?" ) ) ) ) {
        return std::nullopt;
    }

    if( !lifetime || who.pos_abs() != origin ) {
        return std::nullopt;
    }
    return stairs;
}
// Redraw window and show spinner, so cata window doesn't look frozen while pathfinding on overmap
void game::display_om_pathfinding_progress( size_t /* open_set */, size_t /* known_size */ )
{
    ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
    static_popup pop;
    pop.on_top( true ).wait_message( "%s", _( "Hang on a bit…" ) );
    ui_manager::redraw();
    refresh_display();
    inp_mngr.pump_events();
}

void game::wait_popup_reset()
{
    wait_popup.reset();
}
