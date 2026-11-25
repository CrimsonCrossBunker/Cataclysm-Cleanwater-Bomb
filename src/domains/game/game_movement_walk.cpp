#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "avatar.h"
#include "avatar_action.h"
#include "butchery_requirements.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "condition.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "field.h"
#include "field_type.h"
#include "flexbuffer_json-inl.h"
#include "game_constants.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "lightmap.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "move_mode.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "power_network.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weather.h"

static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_took_xanax( "took_xanax" );
static const json_character_flag json_flag_NYCTOPHOBIA( "NYCTOPHOBIA" );
static const json_character_flag json_flag_PHASE_MOVEMENT( "PHASE_MOVEMENT" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );

bool game::walk_move( const tripoint_bub_ms &dest_loc, const bool via_ramp,
                      const bool furniture_move )
{
    return walk_move( get_avatar(), dest_loc, via_ramp, furniture_move );
}

bool game::walk_move( Character &who, const tripoint_bub_ms &dest_loc, const bool via_ramp,
                      const bool furniture_move, const walk_move_choices *choices )
{
    map &here = get_map();
    const character_action_guard lifetime( who );
    if( !lifetime || !here.inbounds( dest_loc ) ) {
        return false;
    }
    if( !furniture_move && who.get_grab_type() != object_type::NONE &&
        !who.validate_grab( here ) ) {
        who.grab( object_type::NONE );
    }
    if( const Character *occupant = get_creature_tracker().creature_at<Character>( dest_loc ) ) {
        if( occupant != &who ) {
            return false;
        }
    }
    const tripoint_abs_ms original_position = who.pos_abs();
    const auto still_at_origin = [&]() {
        return lifetime && who.pos_abs() == original_position;
    };
    const auto permitted_vehicle = [&]( vehicle & target ) {
        if( choices || !who.is_avatar() ) {
            if( target.has_owner() && !target.is_owned_by( who ) &&
                ( !choices || !choices->permits_theft( target ) ) ) {
                return false;
            }
            return target.handle_potential_theft( who, false, false ) && still_at_origin();
        }
        return target.handle_potential_theft( who ) && still_at_origin();
    };
    if( who.has_flag( json_flag_PHASE_MOVEMENT ) ) {
        place_character( who, dest_loc );
        return true; // debug trait immunity to gravity, walls etc
    }
    const tripoint_bub_ms pos = who.pos_bub( here );

    const tripoint_abs_ms dest_loc_abs = here.get_abs( dest_loc );

    if( here.has_flag_ter( ter_furn_flag::TFLAG_SMALL_PASSAGE, dest_loc ) ) {
        if( who.get_size() > creature_size::medium ) {
            who.add_msg_if_player( m_warning, _( "You can't fit there." ) );
            return false; // character too large to fit through a tight passage
        }
        if( who.is_mounted() ) {
            monster *mount = who.mounted_creature.get();
            if( mount->get_size() > creature_size::medium ) {
                who.add_msg_if_player( m_warning, _( "Your mount can't fit there." ) );
                return false; // char's mount is too large for tight passages
            }
        }
    }

    const int ramp_adjust = via_ramp ? pos.z() : dest_loc.z();
    const float dest_light_level = here.ambient_light_at( tripoint_bub_ms( point_bub_ms(
            dest_loc.xy() ), ramp_adjust ) );

    // Allow players with nyctophobia to move freely through cloudy and dark tiles
    const float nyctophobia_threshold = LIGHT_AMBIENT_LIT - 3.0f;

    // Forbid players from moving through very dark tiles, unless they are running or took xanax
    if( who.has_flag( json_flag_NYCTOPHOBIA ) && !who.has_effect( effect_took_xanax ) &&
        !who.is_running() &&
        dest_light_level < nyctophobia_threshold ) {
        who.add_msg_if_player( m_bad,
                               _( "It's so dark and scary in there!  You can't force yourself to walk into this tile.  Switch to running movement mode to move there." ) );
        return false;
    }

    if( who.is_mounted() ) {
        monster *mons = who.mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                who.add_msg_if_player( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                                       mons->get_name() );
                return false;
            }
        }
        if( !mons->move_effects( false ) ) {
            who.add_msg_if_player( m_bad, _( "You cannot move as your %s isn't able to move." ),
                                   mons->get_name() );
            return false;
        }
    }
    optional_vpart_position vp_here = here.veh_at( pos );
    optional_vpart_position vp_there = here.veh_at( dest_loc );
    optional_vpart_position vp_grab = here.veh_at( pos + who.grab_point );
    const vehicle *grabbed_vehicle = veh_pointer_or_null( vp_grab );
    const int64_t expected_grab_vehicle = grabbed_vehicle ? grabbed_vehicle->uid().get_value() : 0;
    const object_type expected_grab_type = who.get_grab_type();
    const uint64_t expected_grab_generation = who.grab_generation();
    const tripoint_rel_ms expected_grab_point = who.grab_point;
    const furn_id expected_grab_furniture = here.furn( pos + who.grab_point );

    bool pushing = false; // moving -into- grabbed tile; skip check for move_cost > 0
    bool pulling = false; // moving -away- from grabbed tile; check for move_cost > 0
    bool shifting_furniture = false; // moving furniture and staying still; skip check for move_cost > 0

    const tripoint_bub_ms furn_pos = pos + who.grab_point;
    const tripoint_bub_ms furn_dest = dest_loc + who.grab_point.xy();

    bool grabbed = who.get_grab_type() != object_type::NONE;
    if( grabbed ) {
        const tripoint_rel_ms dp = dest_loc - pos;
        pushing = dp.xy() == who.grab_point.xy();
        pulling = dp.xy() == -who.grab_point.xy();
    }

    // Now make sure we're actually holding something
    if( grabbed && who.get_grab_type() == object_type::FURNITURE ) {
        // We only care about shifting, because it's the only one that can change our destination
        if( here.has_furn( pos + who.grab_point ) ) {
            shifting_furniture = !pushing && !pulling;
        } else {
            // We were grabbing a furniture that isn't there
            grabbed = false;
        }
    } else if( grabbed && who.get_grab_type() == object_type::VEHICLE ) {
        if( !vp_grab ) {
            // We were grabbing a vehicle that isn't there anymore
            grabbed = false;
        }
        //can't board vehicle with solid parts while grabbing it
        else if( vp_there && !pushing && !here.impassable( dest_loc ) &&
                 !empty( grabbed_vehicle->get_avail_parts( VPFLAG_OBSTACLE ) ) &&
                 &vp_there->vehicle() == grabbed_vehicle ) {
            who.add_msg_if_player( m_warning, _( "You move into the %s, releasing it." ),
                                   grabbed_vehicle->name );
            who.grab( object_type::NONE );
            grabbed = false;
        }
    } else if( grabbed && who.get_grab_type() != object_type::FURNITURE_ON_VEHICLE ) {
        // We were grabbing something WEIRD, let's pretend we weren't
        grabbed = false;
    }
    if( who.grab_point != tripoint_rel_ms::zero && !grabbed && !furniture_move ) {
        debugmsg( "Can't find grabbed object." );
        who.grab( object_type::NONE );
    }

    std::vector<field_type_id> impassable_field_ids = here.get_impassable_field_type_ids_at(
            dest_loc );

    if( ( !here.passable_skip_fields( dest_loc ) || ( !impassable_field_ids.empty() &&
            !who.is_immune_fields( impassable_field_ids ) ) ) && !pushing && !shifting_furniture ) {
        if( vp_there && who.mounted_creature && who.mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) &&
            permitted_vehicle( vp_there->vehicle() ) ) {
            tripoint_rel_ms diff = dest_loc - pos;
            if( diff.x() < 0 ) {
                diff.x() -= 2;
            } else if( diff.x() > 0 ) {
                diff.x() += 2;
            }
            if( diff.y() < 0 ) {
                diff.y() -= 2;
            } else if( diff.y() > 0 ) {
                diff.y() += 2;
            }
            who.mounted_creature->shove_vehicle( dest_loc + diff.xy(),
                                                 dest_loc );
        } else if( who.is_avatar() && vp_there &&
                   vp_there->vehicle().part_has_lock( vp_there->part_index() ) ) {
            // Automatically try to open locked door. Prints appropriate messages to log, etc.
            if( doors::can_unlock_door( here, who, dest_loc ) ) {
                doors::unlock_door( here, who, dest_loc );
            } else if( who.is_avatar() ) {
                iexamine::locked_object( who, dest_loc );
            }
        }
        return false;
    }
    if( choices && vp_grab && who.get_grab_type() == object_type::VEHICLE &&
        vp_grab->vehicle().has_owner() && !vp_grab->vehicle().is_owned_by( who ) &&
        !choices->permits_theft( vp_grab->vehicle() ) ) {
        return false;
    }
    if( vp_there && !permitted_vehicle( vp_there->vehicle() ) ) {
        return false;
    }
    if( !still_at_origin() ) {
        return false;
    }
    vp_here = here.veh_at( pos );
    vp_there = here.veh_at( dest_loc );
    vp_grab = here.veh_at( pos + who.grab_point );
    grabbed_vehicle = veh_pointer_or_null( vp_grab );
    if( who.is_mounted() && !pushing && vp_there ) {
        who.add_msg_if_player( m_warning, _( "You cannot board a vehicle whilst riding." ) );
        return false;
    }
    who.set_underwater( false );

    const bool has_player_try_move =
        cata::lua_platform::has_native_hook( "on_player_try_move" );
    const bool has_character_try_move =
        cata::lua_platform::has_native_hook( "on_character_try_move" );
    if( has_player_try_move || has_character_try_move ) {
        const auto mount = who.is_mounted() ? who.mounted_creature : shared_ptr_fast<monster>();
        cata::lua_platform::native_callback_arguments payload = {
            { "player", static_cast<const Character *>( &who ) },
            {
                "from", cata::lua_platform::native_callback_point {
                    "bub_ms", tripoint_rel_ms( pos.x(), pos.y(), pos.z() )
                }
            },
            {
                "to", cata::lua_platform::native_callback_point {
                    "bub_ms", tripoint_rel_ms( dest_loc.x(), dest_loc.y(), dest_loc.z() )
                }
            },
            { "movement_mode", who.current_movement_mode().str() },
            { "via_ramp", via_ramp },
            { "mounted", mount != nullptr },
            { "mount", static_cast<const Creature *>( mount.get() ) }
        };
        bool allowed = true;
        if( has_player_try_move ) {
            const bool player_allowed =
                cata::lua_platform::dispatch_native_hook(
                    "on_player_try_move", payload );
            allowed = player_allowed && allowed;
        }
        if( !still_at_origin() || who.mounted_creature != mount ) {
            return false;
        }
        if( has_character_try_move ) {
            payload.front().name = "character";
            const bool character_allowed =
                cata::lua_platform::dispatch_native_hook(
                    "on_character_try_move", payload );
            allowed = character_allowed && allowed;
        }
        if( !allowed || !still_at_origin() || who.mounted_creature != mount ) {
            return false;
        }
    }
    if( !still_at_origin() ) {
        return false;
    }
    vp_here = here.veh_at( pos );
    vp_there = here.veh_at( dest_loc );
    vp_grab = here.veh_at( pos + who.grab_point );
    grabbed_vehicle = veh_pointer_or_null( vp_grab );
    // A movement hook may replace the destination or held object. Recheck the
    // live map before any collision, cost or assignment uses the earlier view.
    impassable_field_ids = here.get_impassable_field_type_ids_at( dest_loc );
    if( !still_at_origin() ||
        ( !pushing && !shifting_furniture &&
          ( !here.passable_skip_fields( dest_loc ) ||
            ( !impassable_field_ids.empty() && !who.is_immune_fields( impassable_field_ids ) ) ) ) ) {
        return false;
    }
    if( grabbed && ( ( !furniture_move && !who.grab_matches( here ) ) ||
                     who.grab_generation() != expected_grab_generation ||
                     who.get_grab_type() != expected_grab_type ||
                     who.grab_point != expected_grab_point ||
                     ( expected_grab_type == object_type::VEHICLE &&
                       ( !grabbed_vehicle || grabbed_vehicle->uid().get_value() != expected_grab_vehicle ) ) ||
                     ( expected_grab_type == object_type::FURNITURE &&
                       here.furn( pos + who.grab_point ) != expected_grab_furniture ) ) ) {
        return false;
    }

    std::vector<std::string> harmful_stuff = get_dangerous_tile( who, dest_loc );
    if( !shifting_furniture && !pushing && !harmful_stuff.empty() ) {
        // A stale walking confirmation cannot silently become a fall. The owner
        // must choose climb/jump/fall/glide through the ledge command instead.
        if( choices && harmful_stuff.size() == 1 && harmful_stuff.front() == "ledge" ) {
            return false;
        }
        if( choices || !who.is_avatar() ) {
            if( !choices || !choices->allow_danger || !choices->confirms( dest_loc_abs ) ||
                ( who.is_mounted() && here.is_open_air( dest_loc ) ) ) {
                return false;
            }
        } else if( harmful_stuff.size() == 1 && harmful_stuff[0] == "ledge" ) {
            iexamine::ledge( who, tripoint_bub_ms( dest_loc ) );
            return true;
        } else if( get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" ) == "ALWAYS" &&
                   !prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) {
            return true;
        } else if( get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" ) == "RUNNING" &&
                   ( !who.is_running() || !prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) ) {
            who.add_msg_if_player( m_warning,
                                   _( "Stepping into that %1$s looks risky.  Run into it if you wish to enter anyway." ),
                                   enumerate_as_string( harmful_stuff ) );
            return true;
        } else if( get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" ) == "CROUCHING" &&
                   ( !who.is_crouching() || !prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) ) {
            who.add_msg_if_player( m_warning,
                                   _( "Stepping into that %1$s looks risky.  Crouch and move into it if you wish to enter anyway." ),
                                   enumerate_as_string( harmful_stuff ) );
            return true;
        } else if( get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" ) == "NEVER" &&
                   !who.is_running() ) {
            who.add_msg_if_player( m_warning,
                                   _( "Stepping into that %1$s looks risky.  Run into it if you wish to enter anyway." ),
                                   enumerate_as_string( harmful_stuff ) );
            return true;
        }
    }
    if( !still_at_origin() ) {
        return false;
    }
    if( const Character *occupant = get_creature_tracker().creature_at<Character>( dest_loc ) ) {
        if( occupant != &who ) {
            return false;
        }
    }
    // Used to decide whether to print a 'moving is slow message
    const int mcost_from = here.move_cost( pos ); //calculate this _before_ calling grabbed_move

    int modifier = 0;
    if( grabbed && who.get_grab_type() == object_type::FURNITURE &&
        ( pos + who.grab_point ) == dest_loc ) {
        modifier = -here.furn( dest_loc ).obj().movecost;
    }

    if( !still_at_origin() ) {
        return false;
    }
    const bool grabbed_has_wheels = grabbed && who.get_grab_type() == object_type::VEHICLE &&
                                    grabbed_vehicle && !grabbed_vehicle->wheelcache.empty();
    const int64_t grabbed_vehicle_id = grabbed_vehicle ? grabbed_vehicle->uid().get_value() : 0;
    const int64_t grabbed_part_id = vp_grab ?
                                    vp_grab->vehicle().part( vp_grab->part_index() ).get_base().uid().get_value() : 0;
    const int mcost = here.combined_movecost( pos, dest_loc, grabbed ? grabbed_vehicle : nullptr,
        modifier,
        via_ramp, false, !impassable_field_ids.empty() && who.is_immune_fields( impassable_field_ids ) );

    if( !furniture_move && grabbed_move( who, dest_loc - pos, via_ramp, false, choices ) ) {
        return true;
    } else if( mcost == 0 ) {
        return false;
    }
    if( !still_at_origin() ) {
        return true;
    }
    vp_here = here.veh_at( pos );
    vp_there = here.veh_at( dest_loc );
    bool diag = trigdist && pos.x() != dest_loc.x() && pos.y() != dest_loc.y();
    const int previous_moves = who.get_moves();
    if( who.is_mounted() ) {
        auto *crit = who.mounted_creature.get();
        if( !crit->has_flag( mon_flag_RIDEABLE_MECH ) &&
            ( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_MOUNTABLE, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED, dest_loc ) ) ) {
            who.add_msg_if_player( m_warning, _( "You cannot pass obstacles whilst mounted." ) );
            return false;
        }
        const double crit_speed = who.mount_speed();
        const double base_moves = who.run_cost( mcost, diag, dest_loc ) * 100.0 / crit_speed;
        const double encumb_moves = who.get_weight() / 4800.0_gram;
        who.mod_moves( -static_cast<int>( std::ceil( base_moves + encumb_moves ) ) );
        crit->use_mech_power( who.current_movement_mode()->mech_power_use() );
    } else {
        who.mod_moves( -who.run_cost( mcost, diag, dest_loc ) );
        /**
        TODO:
        This should really use the mounted creatures stamina, if mounted.
        Monsters don't currently have stamina however.
        For the time being just don't burn players stamina when mounted.
        */
        if( !grabbed_has_wheels ) {
            //Burn normal amount of stamina if no vehicle grabbed or vehicle lacks wheels
            who.burn_move_stamina( previous_moves - who.get_moves() );
        } else {
            //Burn half as much stamina if vehicle has wheels, without changing move time
            who.burn_move_stamina( 0.50 * ( previous_moves - who.get_moves() ) );
        }
    }
    if( !still_at_origin() ) {
        return true;
    }
    // Max out recoil & reset aim point
    who.recoil = MAX_RECOIL;
    who.last_target_pos = std::nullopt;

    // Print a message if movement is slow
    const int mcost_to = here.move_cost( dest_loc ); //calculate this _after_ calling grabbed_move
    const bool fungus = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos ) ||
                        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS,
                            dest_loc ); //fungal furniture has no slowing effect on Mycus characters
    const bool slowed = ( ( !who.has_proficiency( proficiency_prof_parkour ) && ( mcost_to > 2 ||
        mcost_from > 2 ) ) ||
                          mcost_to > 4 || mcost_from > 4 ) ||
                        ( !who.has_trait( trait_M_IMMUNE ) && fungus );
    if( slowed && !who.is_mounted() ) {
        // Unless who.pos() has a higher movecost than dest_loc, state that dest_loc is the cause
        if( mcost_to >= mcost_from ) {
            if( auto displayed_part = vp_there.part_displayed() ) {
                who.add_msg_if_player( m_warning, _( "Moving onto this %s is slow!" ),
                                       displayed_part->part().name() );
                if( who.is_avatar() ) {
                    sfx::do_obstacle( displayed_part->part().info().id.str() );
                }
            } else {
                who.add_msg_if_player( m_warning, _( "Moving onto this %s is slow!" ), here.name( dest_loc ) );
                if( here.has_furn( dest_loc ) ) {
                    if( who.is_avatar() ) {
                        sfx::do_obstacle( here.furn( dest_loc ).id().str() );
                    }
                } else {
                    if( who.is_avatar() ) {
                        sfx::do_obstacle( here.ter( dest_loc ).id().str() );
                    }
                }
            }
        } else {
            if( auto displayed_part = vp_here.part_displayed() ) {
                who.add_msg_if_player( m_warning, _( "Moving off of this %s is slow!" ),
                                       displayed_part->part().name() );
                if( who.is_avatar() ) {
                    sfx::do_obstacle( displayed_part->part().info().id.str() );
                }
            } else {
                who.add_msg_if_player( m_warning, _( "Moving off of this %s is slow!" ), here.name( pos ) );
                if( here.has_furn( pos ) ) {
                    if( who.is_avatar() ) {
                        sfx::do_obstacle( here.furn( pos ).id().str() );
                    }
                } else {
                    if( who.is_avatar() ) {
                        sfx::do_obstacle( here.ter( pos ).id().str() );
                    }
                }
            }
        }
    }
    if( !who.is_mounted() && who.has_trait( trait_LEG_TENT_BRACE ) &&
        who.is_barefoot() ) {
        // DX and IN are long suits for Cephalopods,
        // so this shouldn't cause too much hardship
        // Presumed that if it's swimmable, they're
        // swimming and won't stick
        ///\EFFECT_DEX decreases chance of tentacles getting stuck to the ground

        ///\EFFECT_INT decreases chance of tentacles getting stuck to the ground
        if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest_loc ) &&
            one_in( 80 + who.get_dex() + who.get_int() ) ) {
            who.add_msg_if_player( _( "Your tentacles stick to the ground, but you pull them free." ) );
            who.mod_sleepiness( 1 );
        }
    }

    who.make_footstep_noise();

    //only clatter items every so often based on activity level
    if( to_turns<int>( calendar::turn - who.last_pocket_noise ) > std::max( static_cast<int>
            ( 10 - who.activity_level() ), 1 ) ) {
        who.make_clatter_sound();
        who.last_pocket_noise = calendar::turn;
    }

    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_HIDE_PLACE, dest_loc ) ) {
        who.add_msg_if_player( m_good, _( "You are hiding in the %s." ), here.name( dest_loc ) );
    }

    tripoint_bub_ms oldpos = pos;
    tripoint_abs_ms old_abs_pos = here.get_abs( oldpos );

    bool moving = dest_loc != oldpos;

    point_rel_sm submap_shift = place_character( who, dest_loc );
    point_rel_ms ms_shift = coords::project_to<coords::ms>( submap_shift );
    oldpos = oldpos - ms_shift.raw();

    if( !lifetime ) {
        return true;
    }
    if( moving && who.pos_abs() != old_abs_pos ) {
        cata_event_dispatch::character_moves( old_abs_pos, who, here );
        if( !lifetime ) {
            return true;
        }

        // Add trail animation when sprinting
        if( who.is_avatar() && get_option<bool>( "ANIMATIONS" ) && who.is_running() ) {
            if( pos.y() < oldpos.y() ) {
                if( pos.x() < oldpos.x() ) {
                    draw_async_anim( oldpos, "run_nw", "\\", c_light_gray );
                } else if( pos.x() == oldpos.x() ) {
                    draw_async_anim( oldpos, "run_n", "|", c_light_gray );
                } else {
                    draw_async_anim( oldpos, "run_ne", "/", c_light_gray );
                }
            } else if( pos.y() == oldpos.y() ) {
                if( pos.x() < oldpos.x() ) {
                    draw_async_anim( oldpos, "run_w", "-", c_light_gray );
                } else {
                    draw_async_anim( oldpos, "run_e", "-", c_light_gray );
                }
            } else {
                if( pos.x() < oldpos.x() ) {
                    draw_async_anim( oldpos, "run_sw", "/", c_light_gray );
                } else if( pos.x() == oldpos.x() ) {
                    draw_async_anim( oldpos, "run_s", "|", c_light_gray );
                } else {
                    draw_async_anim( oldpos, "run_se", "\\", c_light_gray );
                }
            }
        }
    }

    if( furniture_move ) {
        // Adjust the grab_point if player has changed z level.
        who.grab_point.z() -= pos.z() - oldpos.z();
    }

    if( grabbed_vehicle_id != 0 && who.get_grab_type() == object_type::VEHICLE ) {
        vehicle *live = vehicle::find_vehicle_by_uid( here, grabbed_vehicle_id );
        bool found = false;
        if( live ) {
            for( const vpart_reference &part : live->get_all_parts() ) {
                if( part.part().get_base().uid().get_value() == grabbed_part_id ) {
                    who.grab_point.z() = part.pos_abs().z() - who.posz();
                    found = true;
                    break;
                }
            }
        }
        if( !found ) {
            who.grab( object_type::NONE );
        }
    }

    if( pulling ) {
        const tripoint_bub_ms shifted_furn_pos = furn_pos - ms_shift;
        const tripoint_bub_ms shifted_furn_dest = furn_dest - ms_shift;
        const time_duration fire_age = here.get_field_age( shifted_furn_pos, fd_fire );
        const int fire_intensity = here.get_field_intensity( shifted_furn_pos, fd_fire );
        here.remove_field( shifted_furn_pos, fd_fire );
        here.set_field_intensity( shifted_furn_dest, fd_fire, fire_intensity );
        here.set_field_age( shifted_furn_dest, fd_fire, fire_age );
    }

    if( who.is_hauling() ) {
        start_hauling( who, oldpos );
    }

    if( who.will_be_cramped_in_vehicle_tile( here, dest_loc_abs ) ) {
        if( who.get_size() == creature_size::huge ) {
            who.add_msg_if_player( m_warning, _( "You barely fit in this tiny human vehicle." ) );
        } else if( who.get_total_volume() > who.get_base_volume() ) {
            who.add_msg_if_player( m_warning,
                                   _( "All the stuff you're carrying isn't making it any easier to move in here." ) );
        }
        who.add_effect( effect_cramped_space, 2_turns, true );
    }

    on_move_effects( who );

    return true;
}
