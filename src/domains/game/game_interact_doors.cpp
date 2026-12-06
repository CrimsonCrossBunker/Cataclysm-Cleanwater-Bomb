#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "clzones.h"
#include "computer.h"
#include "computer_session.h"
#include "condition.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "event_bus.h"
#include "faction.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "game_inventory.h"
#include "sim/world/world_runtime.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "sim/scripting/domain_script_port.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mtype.h"
#include "north_america.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "power_network.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "veh_appliance.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "veh_type.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weather.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/game/sim_world.h"
#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const itype_id fuel_type_animal( "animal" );
static const json_character_flag json_flag_CANNOT_USE_COMPUTERS( "CANNOT_USE_COMPUTERS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const skill_id skill_survival( "survival" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );

namespace ccb::domains::game
{

void use_computer( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( sw.u.has_trait( trait_ILLITERATE ) ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "You can not read a computer screen!" ) );
        return;
    }
    if( sw.u.is_blind() ) {
        // we don't have screen readers in game
        ccb::sim::messages::push( here.world(),  m_info, _( "You can not see a computer screen!" ) );
        return;
    }
    if( sw.u.has_flag( json_flag_HYPEROPIC ) && !sw.u.worn_with_flag( flag_FIX_FARSIGHT ) &&
        !sw.u.has_effect( effect_contacts ) && !sw.u.has_effect( effect_transition_contacts ) &&
        !sw.u.has_flag( json_flag_ENHANCED_VISION ) ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "You'll need to put on reading glasses before you can see the screen." ) );
        return;
    }
    if( sw.u.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "Without hands, you can't use a computer." ) );
        return;
    }
    if( sw.u.has_effect( effect_incorporeal ) ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "You lack the substance to use the computer." ) );
        return;
    }
    if( sw.u.has_flag( json_flag_CANNOT_USE_COMPUTERS ) ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "You don't have any idea how to use this thing." ) );
        return;
    }

    computer *used = here.computer_at( p );

    if( used == nullptr ) {
        if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) { //Console without map data
            ccb::sim::messages::push( here.world(),  m_bad,
                                      _( "The console doesn't display anything coherent." ) );
        } else {
            dbg( D_ERROR ) << "game:use_computer: Tried to use computer at (" <<
                           p.x() << ", " << p.y() << ", " << p.z() << ") - none there";
            debugmsg( "Tried to use computer at (%d, %d, %d) - none there", p.x(), p.y(), p.z() );
        }
        return;
    }
    const safe_reference<computer> terminal_reference = used->get_safe_reference();
    if( used->has_platform_access_handler() &&
        !ccb::sim::scripting::domain_script_port( &wr ).invoke_computer_access_handler(
            *used, sw.u ).value_or( false ) ) {
        return;
    }
    if( !terminal_reference ) {
        return;
    }
    if( used->dialogue_on_access ) {
        ccb::domains::character::talk_to( sw.u, talker::create( used ) );
    } else {
        computer_session( *used, &wr ).use();
    }
}
void exam_appliance( ccb::sim::WorldRuntime &wr, vehicle &veh, const point_rel_ms &c )
{
    map &here = wr.current_map();
    ccb::sim::prompts::run_veh_appliance_ui( here, veh, { c.x(), c.y(), 0 } );
}

void exam_vehicle( ccb::sim::WorldRuntime &wr, vehicle &veh, const point_rel_ms &c, int deck )
{
    map &here = wr.current_map();

    if( veh.magic ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "This is your %s" ), veh.name );
        return;
    }
    ccb::sim::prompts::run_veh_interact( here, veh, { c.x(), c.y(), 0 }, deck );
}

void open_gate( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    gates::open_gate( p, ccb::internal::game_split::sim_world_ref( wr ).u );
}

void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc )
{
    moving_vehicle_dismount( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc );
}

void moving_vehicle_dismount( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest_loc )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    map &here = wr.current_map();

    const tripoint_bub_ms pos = who.pos_bub( );

    const optional_vpart_position vp = here.veh_at( pos );
    if( !vp ) {
        debugmsg( "Tried to exit non-existent vehicle." );
        return;
    }
    vehicle *const veh = &vp->vehicle();
    if( pos == dest_loc ) {
        debugmsg( "Need somewhere to dismount towards." );
        return;
    }
    tileray ray( dest_loc.xy() - pos.xy() );
    // TODO:: make dir() const correct!
    const units::angle d = ray.dir();
    who.add_msg_if_player( _( "You dive from the %s." ), veh->name );
    const int velocity = veh->velocity;
    const units::angle facing = veh->face.dir();
    ccb::domains::maps::unboard_vehicle( here,  pos );
    who.mod_moves( -to_moves<int>( 2_seconds ) );
    // Dive three tiles in the direction of tox and toy
    fling_creature( wr, &who, d, 30, true, true );
    if( !lifetime ) {
        return;
    }
    // Hit the ground according to vehicle speed
    if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ) {
        if( velocity > 0 ) {
            fling_creature( wr, &who, facing, velocity / static_cast<float>( 100 ), false, true );
        } else {
            fling_creature( wr, &who, facing + 180_degrees,
                            -velocity / static_cast<float>( 100 ), false, true );
        }
    }
}

void control_vehicle( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( !p && !here.veh_at( sw.u.pos_bub() ) ) {
        if( vehicle *remote_veh = remoteveh( wr ) ) { // remote controls have priority
            for( const vpart_reference &vpr : remote_veh->get_avail_parts( "REMOTE_CONTROLS" ) ) {
                ccb::domains::vehicles::interaction::interact_with( *(remote_veh),  &here, vpr.pos_bub( here ) );
                return;
            }
        }
    }

    vehicle *veh = nullptr;
    bool controls_ok = false;
    bool reins_ok = false;
    const tripoint_bub_ms player_pos = sw.u.pos_bub();
    const tripoint_bub_ms target_pos = p.value_or( player_pos );

    if( const optional_vpart_position vp = here.veh_at( target_pos ) ) {
        veh = &vp->vehicle();
        const int controls_idx = veh->avail_part_with_feature( vp->mount_pos3(), "CONTROLS" );
        const int reins_idx = veh->avail_part_with_feature( vp->mount_pos3(), "CONTROL_ANIMAL" );
        controls_ok = controls_idx >= 0; // controls available to "drive"
        reins_ok = reins_idx >= 0 // reins + animal available to "drive"
                   && ccb::domains::vehicles::fuel::has_engine_type( *(veh),  fuel_type_animal, false )
                   && ccb::domains::vehicles::fuel::get_harnessed_animal( *(veh),  here );

        if( target_pos == player_pos ) {
            if( veh->player_in_control( here, sw.u ) ) {
                // player already "driving" - offer ways to leave
                if( controls_ok ) {
                    ccb::domains::vehicles::interaction::interact_with( *(veh),  &here, sw.u.pos_bub() );
                } else if( reins_idx >= 0 ) {
                    sw.u.body_state().controlling_vehicle = false;
                    ccb::sim::messages::push( here.world(),  m_info, _( "You let go of the reins." ) );
                }
                return;
            }
        }

        if( controls_ok || reins_ok ) {
            if( veh->is_locked ) {
                ccb::domains::vehicles::interaction::interact_with( *(veh),  &here, target_pos );
                return; // interact_with offers to hotwire
            }
            const auto selection = query_vehicle_control( sw.u, here, *veh, here.get_abs( target_pos ), "take" );
            if( !selection || !execute_vehicle_control( sw.u, here, *selection ) ) {
                return;
            }
            // Native activity assignment can invoke callbacks that remove the vehicle.
            veh = vehicle::find_vehicle_by_uid( here, selection->vehicle_id );
            if( !veh ) {
                return;
            }
            // Success!
            if( sw.u.body_state().controlling_vehicle ) {
                for( const tripoint_abs_ms &target : veh->get_points() ) {
                    ccb::domains::character::memorize_clear_decoration( sw.u, target, "vp_" );
                    ccb::domains::maps::memory_cache_dec_set_dirty( here,  here.get_bub( target ), true );
                }
                veh->is_following = false;
                veh->is_patrolling = false;
                veh->autopilot_on = false;
                veh->is_autodriving = false;
            }
            return;
        }
    }

    if( !p ) {
        // Fallback search nearby if no target point provided and no controls at player position
        int num_valid_controls = 0;
        std::optional<tripoint_bub_ms> vehicle_position;
        std::optional<vpart_reference> vehicle_controls;
        for( const tripoint_bub_ms &elem : here.points_in_radius( sw.u.pos_bub(), 1 ) ) {
            if( const optional_vpart_position vp = here.veh_at( elem ) ) {
                const std::optional<vpart_reference> controls = vp.value().part_with_feature( "CONTROLS", true );
                if( controls ) {
                    num_valid_controls++;
                    vehicle_position = elem;
                    vehicle_controls = controls;
                }
            }
        }
        if( num_valid_controls < 1 ) {
            ccb::sim::messages::push( here.world(),  _( "No vehicle controls found." ) );
            return;
        } else if( num_valid_controls > 1 ) {
            const std::optional<ccb::protocol::world_coord> temp =
                ccb::sim::prompts::choose_adjacent_tile( _( "Control vehicle where?" ) );
            if( !temp ) {
                return;
            }
            vehicle_position = tripoint_bub_ms( temp->x, temp->y, temp->z );
            const optional_vpart_position vp = here.veh_at( *vehicle_position );
            if( vp ) {
                vehicle_controls = vp.value().part_with_feature( "CONTROLS", true );
                if( !vehicle_controls ) {
                    ccb::sim::messages::push( here.world(),  _( "The vehicle doesn't have controls there." ) );
                    return;
                }
            } else {
                ccb::sim::messages::push( here.world(),  _( "There's no vehicle there." ) );
                return;
            }
        }
        if( vehicle_controls ) {
            veh = &vehicle_controls->vehicle();
            if( !veh->handle_potential_theft( sw.u ) ) {
                return;
            }
            ccb::domains::vehicles::interaction::interact_with( *(veh),  &here, *vehicle_position );
        }
    } else {
        ccb::sim::messages::push( here.world(),  _( "No vehicle controls found there." ) );
    }

    if( sw.u.body_state().controlling_vehicle && veh ) {
        for( const tripoint_abs_ms &target : veh->get_points() ) {
            ccb::domains::character::memorize_clear_decoration( sw.u, target, "vp_" );
            ccb::domains::maps::memory_cache_dec_set_dirty( here,  here.get_bub( target ), true );
        }
        veh->is_following = false;
        veh->is_patrolling = false;
        veh->autopilot_on = false;
        veh->is_autodriving = false;
    }
}
void examine( ccb::sim::WorldRuntime &wr, bool with_pickup )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // if we are driving a vehicle, examine the
    // current tile without asking.
    const optional_vpart_position vp = here.veh_at( sw.u.pos_bub() );
    if( vp && vp->vehicle().player_in_control( here, sw.u ) ) {
        examine( wr, sw.u.pos_bub(), with_pickup );
        return;
    }

    std::optional<ccb::protocol::world_coord> examp_wc;
    if( with_pickup ) {
        // Examine and/or pick up items
        examp_wc = ccb::sim::prompts::choose_adjacent_highlight_action(
                       here, _( "Examine terrain, furniture, or items where?" ),
                       _( "There is nothing that can be examined nearby." ),
                       ACTION_EXAMINE_AND_PICKUP, false );
    } else {
        // Examine but do not pick up items
        examp_wc = ccb::sim::prompts::choose_adjacent_highlight_action(
                       here, _( "Examine terrain or furniture where?" ),
                       _( "There is nothing that can be examined nearby." ),
                       ACTION_EXAMINE, false );
    }

    if( !examp_wc ) {
        return;
    }
    const tripoint_bub_ms examp( examp_wc->x, examp_wc->y, examp_wc->z );
    sw.u.mind().manual_examine = true;
    examine( wr, examp, with_pickup );
    sw.u.mind().manual_examine = false;
}

std::string get_fire_fuel_string( const ccb::sim::WorldRuntime &wr,
                                  const tripoint_bub_ms &examp )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    if( here.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER, examp ) ) {
        field_entry *fire = here.get_field( examp, fd_fire );
        if( fire ) {
            std::string ss;
            ss += _( "There is a fire here." );
            ss += " ";
            if( fire->get_field_intensity() > 1 ) {
                ss += _( "It's too big and unpredictable to evaluate how long it will last." );
                return ss;
            }
            time_duration fire_age = fire->get_field_age();
            // half-life inclusion
            int mod = 5 - sw.u.get_skill_level( skill_survival );
            mod = std::max( mod, 0 );
            if( fire_age >= 0_turns ) {
                if( mod >= 4 ) { // = survival level 0-1
                    ss += _( "It's going to go out soon without extra fuel." );
                    return ss;
                } else {
                    fire_age = 30_minutes - fire_age;
                    if( to_string_approx( wr, fire_age - fire_age * mod / 5 ) == to_string_approx(
                            wr, fire_age + fire_age * mod / 5 ) ) {
                        ss += string_format(
                                  _( "Without extra fuel it might burn yet for maybe %s, but might also go out sooner." ),
                                  to_string_approx( wr, fire_age - fire_age * mod / 5 ) );
                    } else {
                        ss += string_format(
                                  _( "Without extra fuel it might burn yet for between %s to %s, but might also go out sooner." ),
                                  to_string_approx( wr, fire_age - fire_age * mod / 5 ),
                                  to_string_approx( wr, fire_age + fire_age * mod / 5 ) );
                    }
                    return ss;
                }
            } else {
                fire_age = fire_age * -1 + 30_minutes;
                if( mod >= 4 ) { // = survival level 0-1
                    if( fire_age <= 1_hours ) {
                        ss += _( "It's quite decent and looks like it'll burn for a bit without extra fuel." );
                        return ss;
                    } else if( fire_age <= 3_hours ) {
                        ss += _( "It looks solid, and will burn for a few hours without extra fuel." );
                        return ss;
                    } else {
                        ss += _( "It's very well supplied and even without extra fuel might burn for at least a part of a day." );
                        return ss;
                    }
                } else {
                    if( to_string_approx( wr, fire_age - fire_age * mod / 5 ) == to_string_approx(
                            wr, fire_age + fire_age * mod / 5 ) ) {
                        ss += string_format( _( "Without extra fuel it will burn for %s." ),
                                             to_string_approx( wr, fire_age - fire_age * mod / 5 ) );
                    } else {
                        ss += string_format( _( "Without extra fuel it will burn for between %s to %s." ),
                                             to_string_approx( wr, fire_age - fire_age * mod / 5 ),
                                             to_string_approx( wr, fire_age + fire_age * mod / 5 ) );
                    }
                    return ss;
                }
            }
        }
    }
    return {};
}

} // namespace ccb::domains::game

namespace
{
bool examine_tile_creature( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp )
{
    Creature *c = wr.creatures()->creature_at( examp );
    if( c == nullptr ) {
        return false;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    monster *mon = dynamic_cast<monster *>( c );
    if( mon != nullptr ) {
        map &here = wr.current_map();
        ccb::sim::messages::push( here.world(), _( "There is a %s." ), mon->get_name() );
        if( ccb::sim::scripting::domain_script_port( &wr ).allow_native_monster_interaction(
                sw.u, *mon ) ) {
            if( mon->has_effect( effect_pet ) && !sw.u.is_mounted() ) {
                if( monexamine::pet_menu( *mon ) ) {
                    return true;
                }
            } else if( mon->has_flag( mon_flag_RIDEABLE_MECH ) &&
                       !mon->has_effect( effect_pet ) ) {
                if( monexamine::mech_hack( *mon ) ) {
                    return true;
                }
            } else if( mon->has_flag( mon_flag_PAY_BOT ) ) {
                if( monexamine::pay_bot( *mon ) ) {
                    return true;
                }
            } else if( mon->attitude_to( sw.u ) == Creature::Attitude::FRIENDLY &&
                       !sw.u.is_mounted() ) {
                if( monexamine::mfriend_menu( *mon ) ) {
                    return true;
                }
            } else if( mon->has_flag( mon_flag_CONVERSATION ) &&
                       !mon->type->chat_topics.empty() ) {
                ccb::domains::character::talk_to( sw.u, talker::create( mon ) );
            }
        }
    } else {
        ccb::domains::character::cant_do_mounted( sw.u );
    }
    npc *np = dynamic_cast<npc *>( c );
    return np != nullptr && !ccb::domains::character::cant_do_mounted( sw.u ) &&
           ccb::domains::game::npc_menu( wr, *np );
}
} // namespace

namespace ccb::domains::game
{

void examine( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &examp, bool with_pickup )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( disable_robot( wr, examp ) ) {
        return;
    }

    if( examine_tile_creature( wr, examp ) ) {
        return;
    }

    const optional_vpart_position vp = here.veh_at( examp );
    if( vp ) {
        if( !sw.u.is_mounted() || sw.u.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !vp->vehicle().is_appliance() ) {
                ccb::domains::vehicles::interaction::interact_with( vp->vehicle(),  &here, examp, with_pickup );
            } else {
                exam_appliance( wr, vp->vehicle(), vp->mount_pos() );
            }
            return;
        } else {
            ccb::sim::messages::push( here.world(),  m_warning,
                                      _( "You cannot interact with a vehicle while mounted." ) );
        }
    }

    iexamine::part_con( sw.u, examp );
    // trap::iexamine will handle the invisible traps.
    here.tr_at( examp ).examine( sw.u, examp );

    if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, examp ) && !sw.u.is_mounted() ) {
        use_computer( wr, examp );
        return;
    } else if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, examp ) && sw.u.is_mounted() ) {
        ccb::sim::messages::push( here.world(),  m_warning,
                                  _( "You cannot use a console while mounted." ) );
    }
    const furn_t &xfurn_t = here.furn( examp ).obj();
    const ter_t &xter_t = here.ter( examp ).obj();

    const tripoint_bub_ms player_pos = sw.u.pos_bub();

    if( here.has_furn( examp ) ) {
        if( !ccb::domains::character::cant_do_mounted( sw.u ) ) {
            if( !here.has_flag( "FREE_TO_EXAMINE", examp ) &&
                !warn_player_maybe_anger_local_faction( wr, false, true ) ) {
                return; // player declined to mess with faction's stuff
            }
            xfurn_t.examine( sw.u, examp );
        }
    } else {
        if( xter_t.can_examine( here, examp ) && !sw.u.is_mounted() ) {
            if( !here.has_flag( "FREE_TO_EXAMINE", examp ) &&
                !warn_player_maybe_anger_local_faction( wr, false, true ) ) {
                return; // player declined to mess with faction's stuff
            }
            xter_t.examine( sw.u, examp );
        }
    }

    // Did the player get moved? Bail out if so; our examp probably
    // isn't valid anymore.
    if( player_pos != sw.u.pos_bub() ) {
        return;
    }

    bool none = true;
    if( xter_t.can_examine( here, examp ) || xfurn_t.can_examine( here, examp ) ) {
        none = false;
    }

    // In case of teleport trap or somesuch
    if( player_pos != sw.u.pos_bub() ) {
        return;
    }

    // Feedback for fire lasting time, this can be judged while mounted
    const std::string fire_fuel = get_fire_fuel_string( wr, examp );
    if( !fire_fuel.empty() ) {
        ccb::sim::messages::push( here.world(),  fire_fuel );
    }

    if( here.has_flag( ter_furn_flag::TFLAG_SEALED, examp ) ) {
        if( none ) {
            if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, examp ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s is too unstable to remove anything." ),
                                          here.name( examp ) );
            } else {
                ccb::sim::messages::push( here.world(),  _( "The %s is firmly sealed." ), here.name( examp ) );
            }
        }
    } else {
        //examp has no traps, is a container and doesn't have a special examination function
        if( here.tr_at( examp ).is_null() && here.i_at( examp ).empty() &&
            here.has_flag( ter_furn_flag::TFLAG_CONTAINER, examp ) && none ) {
            ccb::sim::messages::push( here.world(),  _( "It is empty." ) );
        } else if( ( here.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER, examp ) &&
                     xfurn_t.has_examine( iexamine::fireplace ) ) ||
                   xfurn_t.has_examine( iexamine::workbench ) ) {
            return;
        } else {
            sounds::process_sound_markers( &sw.u );
            // Pick up items, if there are any, unless there is reason to not to
            if( with_pickup && here.has_items( examp ) && !sw.u.is_mounted() &&
                !here.has_flag( ter_furn_flag::TFLAG_NO_PICKUP_ON_EXAMINE, examp ) &&
                !ccb::domains::maps::only_liquid_in_liquidcont( here,  examp ) ) {
                pickup( wr, examp );
            }
        }
    }
}

} // namespace ccb::domains::game
