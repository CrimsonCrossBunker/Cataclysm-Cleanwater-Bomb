#include "domains/movement/movement_system.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/game_internal.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/game_constants.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_pet_ops.h"

namespace ccb::domains::movement
{
namespace
{

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

struct WalkStepProfiler {
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double checks_ms = 0.0;
    double hooks_ms = 0.0;
    double cost_noise_ms = 0.0;
    double place_ms = 0.0;
    double move_event_ms = 0.0;
    double misc_ms = 0.0;
    double on_move_ms = 0.0;

    WalkStepProfiler() {
        if( slow_ms > 0.0 ) {
            started = std::chrono::steady_clock::now();
            stage_start = started;
        }
    }
    void mark( double &slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage_start ).count();
            stage_start = now;
        }
    }
    ~WalkStepProfiler() {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        if( checks_ms == 0.0 && hooks_ms == 0.0 && cost_noise_ms == 0.0 &&
            place_ms == 0.0 && move_event_ms == 0.0 && on_move_ms == 0.0 ) {
            checks_ms = total_ms;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow walk_detail: total_ms=" << total_ms
                << " checks_ms=" << checks_ms
                << " hooks_ms=" << hooks_ms
                << " cost_noise_ms=" << cost_noise_ms
                << " place_ms=" << place_ms
                << " move_event_ms=" << move_event_ms
                << " misc_ms=" << misc_ms
                << " on_move_ms=" << on_move_ms;
    }
};

const efftype_id effect_cramped_space( "cramped_space" );
const efftype_id effect_took_xanax( "took_xanax" );

const itype_id itype_rope_30( "rope_30" );

const json_character_flag json_flag_CLIMB_FLYING( "CLIMB_FLYING" );
const json_character_flag json_flag_CLIMB_NO_LADDER( "CLIMB_NO_LADDER" );
const json_character_flag json_flag_NYCTOPHOBIA( "NYCTOPHOBIA" );
const json_character_flag json_flag_PHASE_MOVEMENT( "PHASE_MOVEMENT" );

const proficiency_id proficiency_prof_parkour( "prof_parkour" );

const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );
const trait_id trait_M_IMMUNE( "M_IMMUNE" );

bool check_walk_passage_and_mount( Character &who, const map &here,
                                   const tripoint_bub_ms &dest_loc, const bool via_ramp )
{
    if( here.has_flag_ter( ter_furn_flag::TFLAG_SMALL_PASSAGE, dest_loc ) ) {
        if( who.get_size() > creature_size::medium ) {
            who.add_msg_if_player( m_warning, _( "You can't fit there." ) );
            return false;
        }
        if( who.is_mounted() && who.body_state().mounted_creature->get_size() > creature_size::medium ) {
            who.add_msg_if_player( m_warning, _( "Your mount can't fit there." ) );
            return false;
        }
    }

    const tripoint_bub_ms pos = who.pos_bub( here );
    const int ramp_adjust = via_ramp ? pos.z() : dest_loc.z();
    const float dest_light_level = here.ambient_light_at(
                                       tripoint_bub_ms( point_bub_ms( dest_loc.xy() ), ramp_adjust ) );
    const float nyctophobia_threshold = LIGHT_AMBIENT_LIT - 3.0f;
    if( who.has_flag( json_flag_NYCTOPHOBIA ) && !who.has_effect( effect_took_xanax ) &&
        !who.is_running() && dest_light_level < nyctophobia_threshold ) {
        who.add_msg_if_player( m_bad,
                               _( "It's so dark and scary in there!  You can't force yourself to walk into this tile.  Switch to running movement mode to move there." ) );
        return false;
    }

    if( who.is_mounted() ) {
        monster *mons = who.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) && !ccb::domains::creatures::check_mech_powered( *mons ) ) {
            who.add_msg_if_player( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                                   mons->get_name() );
            return false;
        }
        if( !mons->move_effects( false ) ) {
            who.add_msg_if_player( m_bad, _( "You cannot move as your %s isn't able to move." ),
                                   mons->get_name() );
            return false;
        }
    }
    return true;
}

struct WalkGrabState {
    bool pushing = false;
    bool pulling = false;
    bool shifting_furniture = false;
    bool grabbed = false;
    bool grabbed_has_wheels = false;
    int64_t expected_grab_vehicle = 0;
    object_type expected_grab_type = object_type::NONE;
    uint64_t expected_grab_generation = 0;
    tripoint_rel_ms expected_grab_point;
    furn_id expected_grab_furniture;
    int64_t grabbed_vehicle_id = 0;
    int64_t grabbed_part_id = 0;
    tripoint_bub_ms furn_pos;
    tripoint_bub_ms furn_dest;
};

WalkGrabState inspect_walk_grab_state( Character &who, const map &here,
                                       const tripoint_bub_ms &pos, const tripoint_bub_ms &dest_loc,
                                       const bool furniture_move )
{
    WalkGrabState st;
    const optional_vpart_position vp_there = here.veh_at( dest_loc );
    const optional_vpart_position vp_grab = here.veh_at( pos + who.body_state().grab_point );
    const vehicle *grabbed_vehicle = veh_pointer_or_null( vp_grab );
    st.expected_grab_vehicle = grabbed_vehicle ? grabbed_vehicle->uid().get_value() : 0;
    st.expected_grab_type = who.get_grab_type();
    st.expected_grab_generation = ccb::domains::character::grab_generation( who );
    st.expected_grab_point = who.body_state().grab_point;
    st.expected_grab_furniture = here.furn( pos + who.body_state().grab_point );
    st.furn_pos = pos + who.body_state().grab_point;
    st.furn_dest = dest_loc + who.body_state().grab_point.xy();
    st.grabbed = st.expected_grab_type != object_type::NONE;
    if( st.grabbed ) {
        const tripoint_rel_ms dp = dest_loc - pos;
        st.pushing = dp.xy() == who.body_state().grab_point.xy();
        st.pulling = dp.xy() == -who.body_state().grab_point.xy();
    }
    if( st.grabbed && st.expected_grab_type == object_type::FURNITURE ) {
        if( here.has_furn( pos + who.body_state().grab_point ) ) {
            st.shifting_furniture = !st.pushing && !st.pulling;
        } else {
            st.grabbed = false;
        }
    } else if( st.grabbed && st.expected_grab_type == object_type::VEHICLE ) {
        if( !vp_grab ) {
            st.grabbed = false;
        } else if( vp_there && !st.pushing && !here.impassable( dest_loc ) &&
                   !empty( grabbed_vehicle->get_avail_parts( VPFLAG_OBSTACLE ) ) &&
                   &vp_there->vehicle() == grabbed_vehicle ) {
            who.add_msg_if_player( m_warning, _( "You move into the %s, releasing it." ),
                                   grabbed_vehicle->name );
            who.grab( object_type::NONE );
            st.grabbed = false;
        }
    } else if( st.grabbed && st.expected_grab_type != object_type::FURNITURE_ON_VEHICLE ) {
        st.grabbed = false;
    }
    if( who.body_state().grab_point != tripoint_rel_ms::zero && !st.grabbed && !furniture_move ) {
        debugmsg( "Can't find grabbed object." );
        who.grab( object_type::NONE );
    }
    if( vp_grab && st.grabbed && who.get_grab_type() == object_type::VEHICLE ) {
        st.grabbed_has_wheels = grabbed_vehicle && !grabbed_vehicle->wheelcache.empty();
        st.grabbed_vehicle_id = grabbed_vehicle ? grabbed_vehicle->uid().get_value() : 0;
        st.grabbed_part_id =
            vp_grab->vehicle().part( vp_grab->part_index() ).get_base().uid().get_value();
    }
    return st;
}

bool dispatch_lua_try_move_hooks( Character &who, const tripoint_bub_ms &pos,
                                  const tripoint_bub_ms &dest_loc, const bool via_ramp,
                                  const std::function<bool()> &still_at_origin )
{
    ccb::sim::WorldRuntime *const rt = who.world();
    const bool has_player = ccb::sim::scripting::domain_script_port( rt )
                            .has_native_hook( "on_player_try_move" );
    const bool has_char = ccb::sim::scripting::domain_script_port( rt )
                          .has_native_hook( "on_character_try_move" );
    if( !has_player && !has_char ) {
        return true;
    }
    const auto mount = who.is_mounted() ? who.body_state().mounted_creature :
                       shared_ptr_fast<monster>();
    ccb::sim::scripting::DomainCallbackArgs payload = {
        { "player", static_cast<const Character *>( &who ) },
        { "from", ccb::sim::scripting::DomainCallbackPoint{ "bub_ms", tripoint_rel_ms( pos.x(), pos.y(), pos.z() ) } },
        { "to", ccb::sim::scripting::DomainCallbackPoint{ "bub_ms", tripoint_rel_ms( dest_loc.x(), dest_loc.y(), dest_loc.z() ) } },
        { "movement_mode", who.current_movement_mode().str() },
        { "via_ramp", via_ramp },
        { "mounted", mount != nullptr },
        { "mount", static_cast<const Creature *>( mount.get() ) }
    };
    bool allowed = true;
    if( has_player ) {
        allowed = ccb::sim::scripting::domain_script_port( rt )
                  .dispatch_native_hook( "on_player_try_move", payload ) && allowed;
    }
    if( !still_at_origin() || who.body_state().mounted_creature != mount ) {
        return false;
    }
    if( has_char ) {
        payload.front().name = "character";
        allowed = ccb::sim::scripting::domain_script_port( rt )
                  .dispatch_native_hook( "on_character_try_move", payload ) && allowed;
    }
    return allowed && still_at_origin() && who.body_state().mounted_creature == mount;
}

bool check_walk_dangers( Character &who, map &here, const tripoint_bub_ms &dest_loc,
                         const walk_move_choices *const choices, const bool shifting_furniture,
                         const bool pushing, bool &out_handled_without_move )
{
    out_handled_without_move = false;
    if( shifting_furniture || pushing ) {
        return true;
    }
    std::vector<std::string> harmful_stuff =
        ccb::internal::game_split::get_dangerous_tile( who, dest_loc );
    if( harmful_stuff.empty() ) {
        return true;
    }
    const tripoint_abs_ms dest_loc_abs = here.get_abs( dest_loc );
    if( choices && harmful_stuff.size() == 1 && harmful_stuff.front() == "ledge" ) {
        return false;
    }
    if( choices || who.world() == nullptr || who.world()->primary_avatar() != &who ) {
        return choices && choices->allow_danger && choices->confirms( dest_loc_abs ) &&
               !( who.is_mounted() && ccb::domains::maps::is_open_air( here,  dest_loc ) );
    }
    if( harmful_stuff.size() == 1 && harmful_stuff[0] == "ledge" ) {
        iexamine::ledge( who, tripoint_bub_ms( dest_loc ) );
        out_handled_without_move = true;
        return true;
    }
    const std::string policy = options_manager::get_option<std::string>( who.world()->options(),
        "DANGEROUS_TERRAIN_WARNING_PROMPT" );
    if( policy == "ALWAYS" &&
        !ccb::internal::game_split::prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) {
        out_handled_without_move = true;
        return true;
    }
    if( policy == "RUNNING" &&
        ( !who.is_running() ||
          !ccb::internal::game_split::prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) ) {
        who.add_msg_if_player( m_warning,
                               _( "Stepping into that %1$s looks risky.  Run into it if you wish to enter anyway." ),
                               enumerate_as_string( harmful_stuff ) );
        out_handled_without_move = true;
        return true;
    }
    if( policy == "CROUCHING" &&
        ( !who.is_crouching() ||
          !ccb::internal::game_split::prompt_dangerous_tile( who, dest_loc, &harmful_stuff ) ) ) {
        who.add_msg_if_player( m_warning,
                               _( "Stepping into that %1$s looks risky.  Crouch and move into it if you wish to enter anyway." ),
                               enumerate_as_string( harmful_stuff ) );
        out_handled_without_move = true;
        return true;
    }
    if( policy == "NEVER" && !who.is_running() ) {
        who.add_msg_if_player( m_warning,
                               _( "Stepping into that %1$s looks risky.  Run into it if you wish to enter anyway." ),
                               enumerate_as_string( harmful_stuff ) );
        out_handled_without_move = true;
        return true;
    }
    return true;
}

void report_slow_walk( Character &who, map &here, const tripoint_bub_ms &pos,
                       const tripoint_bub_ms &dest_loc, const int mcost_from )
{
    const optional_vpart_position vp_here = here.veh_at( pos );
    const optional_vpart_position vp_there = here.veh_at( dest_loc );
    const int mcost_to = here.move_cost( dest_loc );
    const bool fungus = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos ) ||
                        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, dest_loc );
    const bool slowed = ( ( !who.has_proficiency( proficiency_prof_parkour ) && ( mcost_to > 2 ||
        mcost_from > 2 ) ) ||
                          mcost_to > 4 || mcost_from > 4 ) ||
                        ( !who.has_trait( trait_M_IMMUNE ) && fungus );
    if( !slowed || who.is_mounted() ) {
        return;
    }
    const bool dest_slower = mcost_to >= mcost_from;
    const optional_vpart_position &vp = dest_slower ? vp_there : vp_here;
    const tripoint_bub_ms &tile = dest_slower ? dest_loc : pos;
    const char *msg = dest_slower ? _( "Moving onto this %s is slow!" )
                      : _( "Moving off of this %s is slow!" );
    if( auto displayed_part = vp.part_displayed() ) {
        who.add_msg_if_player( m_warning, msg, displayed_part->part().name() );
        if( who.world() != nullptr && who.world()->primary_avatar() == &who ) {
            sfx::do_obstacle( who.world(), displayed_part->part().info().id.str() );
        }
    } else {
        who.add_msg_if_player( m_warning, msg, here.name( tile ) );
        if( who.world() != nullptr && who.world()->primary_avatar() == &who ) {
            sfx::do_obstacle( who.world(), here.has_furn( tile ) ? here.furn( tile ).id().str()
                              : here.ter( tile ).id().str() );
        }
    }
}

void draw_sprint_trail( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &pos,
                        const tripoint_bub_ms &oldpos )
{
    if( !options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                            "ANIMATIONS" ) ) {
        return;
    }
    const char *anim_id = nullptr;
    const char *glyph = nullptr;
    if( pos.y() < oldpos.y() ) {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_nw";
            glyph = "\\";
        } else if( pos.x() == oldpos.x() ) {
            anim_id = "run_n";
            glyph = "|";
        } else {
            anim_id = "run_ne";
            glyph = "/";
        }
    } else if( pos.y() == oldpos.y() ) {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_w";
            glyph = "-";
        } else {
            anim_id = "run_e";
            glyph = "-";
        }
    } else {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_sw";
            glyph = "/";
        } else if( pos.x() == oldpos.x() ) {
            anim_id = "run_s";
            glyph = "|";
        } else {
            anim_id = "run_se";
            glyph = "\\";
        }
    }
    ccb::internal::game_split::draw_sprint_trail_anim( oldpos, anim_id, glyph );
}

bool compute_walk_slope_climb_cost( Character &who, const map &here, const tripoint_bub_ms &pos,
                                    const tripoint_bub_ms &dest_loc, const bool via_ramp,
                                    const bool climb_slope, int &out_climb_cost )
{
    out_climb_cost = 0;
    const bool flying_mount = who.body_state().mounted_creature &&
                              who.body_state().mounted_creature->flies();
    if( via_ramp || flying_mount || who.has_flag( json_flag_CLIMB_FLYING ) ||
        !north_america::sheer_slope( here, pos, dest_loc ) ) {
        return true;
    }
    const bool anchor = here.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, pos ) ||
                        here.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, dest_loc );
    const double grade = std::abs( north_america::grade_between( here, pos, dest_loc ) );
    const bool rope = who.has_amount( itype_rope_30, 1 );
    if( who.is_mounted() || who.get_grab_type() != object_type::NONE ||
        ccb::domains::character::get_working_arm_count( who ) < 2 ||
        ( !climb_slope && !rope && !anchor && !who.has_flag( json_flag_CLIMB_NO_LADDER ) ) ||
        grade > north_america::rope_grade_limit ) {
        who.add_msg_if_player( m_info, _( "That slope is too steep to cross on foot." ) );
        return false;
    }
    out_climb_cost = static_cast<int>( 100 * grade );
    return true;
}

bool apply_walk_cost_and_noise( Character &who, map &here, const tripoint_bub_ms &pos,
                                const tripoint_bub_ms &dest_loc, const int mcost,
                                const int mcost_from, const int climb_cost,
                                const bool grabbed_has_wheels,
                                const std::function<bool()> &still_at_origin )
{
    const bool diag = trigdist && pos.x() != dest_loc.x() && pos.y() != dest_loc.y();
    const int previous_moves = who.get_moves();
    if( who.is_mounted() ) {
        monster *crit = who.body_state().mounted_creature.get();
        if( !crit->has_flag( mon_flag_RIDEABLE_MECH ) &&
            ( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_MOUNTABLE, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED, dest_loc ) ||
              here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED, dest_loc ) ) ) {
            who.add_msg_if_player( m_warning, _( "You cannot pass obstacles whilst mounted." ) );
            return false;
        }
        const double crit_speed = ccb::domains::character::mount_speed( who );
        const double base_moves = ccb::domains::character::run_cost( who,  mcost, diag,
            dest_loc ) * 100.0 / crit_speed;
        const double encumb_moves = who.get_weight() / 4800.0_gram;
        who.mod_moves( -static_cast<int>( std::ceil( base_moves + encumb_moves ) ) );
        ccb::domains::creatures::use_mech_power( *crit,  who.current_movement_mode()->mech_power_use() );
    } else {
        who.mod_moves( -ccb::domains::character::run_cost( who,  mcost, diag, dest_loc ) - climb_cost );
        ccb::domains::character::burn_move_stamina( who, ( grabbed_has_wheels ? 0.50 : 1.0 ) *
                ( previous_moves - who.get_moves() ) );
    }
    if( !still_at_origin() ) {
        return true;
    }

    who.body_state().recoil = MAX_RECOIL;
    who.mind().last_target_pos = std::nullopt;
    report_slow_walk( who, here, pos, dest_loc, mcost_from );
    if( !who.is_mounted() && who.has_trait( trait_LEG_TENT_BRACE ) &&
        ccb::domains::character::is_barefoot( who ) &&
        !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest_loc ) &&
        ccb::sim::random::chance( who.world(),  80 + who.get_dex() + who.get_int() ) ) {
        who.add_msg_if_player( _( "Your tentacles stick to the ground, but you pull them free." ) );
        who.mod_sleepiness( 1 );
    }
    ccb::domains::character::make_footstep_noise( who );
    const time_point now = calendar::now( who.world() != nullptr ? who.world() : here.world() );
    if( to_turns<int>( now - who.inventory_state().last_pocket_noise ) >
        std::max( static_cast<int>( 10 - ccb::domains::character::activity_level( who ) ), 1 ) ) {
        ccb::domains::character::make_clatter_sound( who );
        who.inventory_state().last_pocket_noise = now;
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_HIDE_PLACE, dest_loc ) ) {
        who.add_msg_if_player( m_good, _( "You are hiding in the %s." ), here.name( dest_loc ) );
    }
    return true;
}

void commit_walk_position( Character &who, map &here, const tripoint_bub_ms &pos,
                           const tripoint_bub_ms &dest_loc, const tripoint_abs_ms &dest_loc_abs,
                           const bool furniture_move, const WalkGrabState &grab_st,
                           const character_action_guard &lifetime,
                           ccb::sim::WorldMutationLog *const log, WalkStepProfiler &prof )
{
    tripoint_bub_ms oldpos = pos;
    const tripoint_abs_ms old_abs_pos = here.get_abs( oldpos );
    const bool moving = dest_loc != oldpos;
    const point_rel_sm submap_shift = ccb::internal::game_split::place_character( who, dest_loc );
    prof.mark( prof.place_ms );
    const point_rel_ms ms_shift = coords::project_to<coords::ms>( submap_shift );
    oldpos = oldpos - ms_shift.raw();
    if( !lifetime ) {
        return;
    }
    if( moving && who.pos_abs() != old_abs_pos ) {
        cata_event_dispatch::character_moves( old_abs_pos, who, here );
        prof.mark( prof.move_event_ms );
        if( !lifetime ) {
            return;
        }
        if( who.world() != nullptr && who.world()->primary_avatar() == &who && who.is_running() ) {
            draw_sprint_trail( who.world(), pos, oldpos );
        }
        detail::record_move_mutation( log, who, old_abs_pos, who.pos_abs() );
    }

    if( furniture_move ) {
        who.body_state().grab_point.z() -= pos.z() - oldpos.z();
    }
    if( grab_st.grabbed_vehicle_id != 0 && who.get_grab_type() == object_type::VEHICLE ) {
        vehicle *live = vehicle::find_vehicle_by_uid( here, grab_st.grabbed_vehicle_id );
        bool found = false;
        if( live ) {
            for( const vpart_reference &part : live->get_all_parts() ) {
                if( part.part().get_base().uid().get_value() == grab_st.grabbed_part_id ) {
                    who.body_state().grab_point.z() = part.pos_abs().z() - who.posz();
                    found = true;
                    break;
                }
            }
        }
        if( !found ) {
            who.grab( object_type::NONE );
        }
    }
    if( grab_st.pulling ) {
        const tripoint_bub_ms shifted_furn_pos = grab_st.furn_pos - ms_shift;
        const tripoint_bub_ms shifted_furn_dest = grab_st.furn_dest - ms_shift;
        const time_duration fire_age = here.get_field_age( shifted_furn_pos, fd_fire );
        const int fire_intensity = here.get_field_intensity( shifted_furn_pos, fd_fire );
        here.remove_field( shifted_furn_pos, fd_fire );
        ccb::domains::maps::set_field_intensity( here,  shifted_furn_dest, fd_fire, fire_intensity );
        ccb::domains::maps::set_field_age( here,  shifted_furn_dest, fd_fire, fire_age );
    }
    if( who.is_hauling() ) {
        ccb::internal::game_split::start_hauling( who, oldpos );
    }
    if( who.will_be_cramped_in_vehicle_tile( here, dest_loc_abs ) ) {
        if( who.get_size() == creature_size::huge ) {
            who.add_msg_if_player( m_warning, _( "You barely fit in this tiny human vehicle." ) );
        } else if( ccb::domains::character::get_total_volume( who ) > ccb::domains::character::get_base_volume( who ) ) {
            who.add_msg_if_player( m_warning,
                                   _( "All the stuff you're carrying isn't making it any easier to move in here." ) );
        }
        who.add_effect( effect_cramped_space, 2_turns, true );
    }
    prof.mark( prof.misc_ms );
    ccb::internal::game_split::on_move_effects( who );
    prof.mark( prof.on_move_ms );
}

bool check_walk_destination_passable( Character &who, map &here, const tripoint_bub_ms &pos,
                                      const tripoint_bub_ms &dest_loc, const WalkGrabState &grab_st,
                                      const std::function<bool( vehicle & )> &permitted_vehicle )
{
    const std::vector<field_type_id> impassable_field_ids =
        ccb::domains::maps::get_impassable_field_type_ids_at( here, dest_loc );
    if( ( !ccb::domains::maps::passable_skip_fields( here, dest_loc ) ||
          ( !impassable_field_ids.empty() && !who.is_immune_fields( impassable_field_ids ) ) ) &&
        !grab_st.pushing && !grab_st.shifting_furniture ) {
        const optional_vpart_position vp_there = here.veh_at( dest_loc );
        if( vp_there && who.body_state().mounted_creature &&
            who.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) &&
            permitted_vehicle( vp_there->vehicle() ) ) {
            tripoint_rel_ms diff = dest_loc - pos;
            diff.x() += diff.x() < 0 ? -2 : ( diff.x() > 0 ? 2 : 0 );
            diff.y() += diff.y() < 0 ? -2 : ( diff.y() > 0 ? 2 : 0 );
            ccb::domains::creatures::shove_vehicle( *who.body_state().mounted_creature,  dest_loc + diff.xy(), dest_loc );
        } else if( who.world() != nullptr && who.world()->primary_avatar() == &who &&
                   vp_there &&
                   ccb::domains::vehicles::interaction::part_has_lock( vp_there->vehicle(),
                           vp_there->part_index() ) ) {
            if( doors::can_unlock_door( here, who, dest_loc ) ) {
                doors::unlock_door( here, who, dest_loc );
            } else {
                iexamine::locked_object( who, dest_loc );
            }
        }
        return false;
    }
    return true;
}

bool check_walk_vehicle_permissions( Character &who, map &here, const tripoint_bub_ms &pos,
                                     const tripoint_bub_ms &dest_loc, const WalkGrabState &grab_st,
                                     const walk_move_choices *const choices,
                                     const std::function<bool()> &still_at_origin,
                                     const std::function<bool( vehicle & )> &permitted_vehicle )
{
    if( const optional_vpart_position vp_grab = here.veh_at( pos + who.body_state().grab_point );
        choices && vp_grab && who.get_grab_type() == object_type::VEHICLE &&
        vp_grab->vehicle().has_owner() && !vp_grab->vehicle().is_owned_by( who ) &&
        !choices->permits_theft( vp_grab->vehicle() ) ) {
        return false;
    }
    if( const optional_vpart_position vp_there = here.veh_at( dest_loc );
        vp_there && !permitted_vehicle( vp_there->vehicle() ) ) {
        return false;
    }
    if( !still_at_origin() ) {
        return false;
    }
    if( const optional_vpart_position vp_there = here.veh_at( dest_loc );
        who.is_mounted() && !grab_st.pushing && vp_there ) {
        who.add_msg_if_player( m_warning, _( "You cannot board a vehicle whilst riding." ) );
        return false;
    }
    return true;
}

bool verify_walk_state_after_hooks( Character &who, map &here, const tripoint_bub_ms &pos,
                                    const tripoint_bub_ms &dest_loc, bool furniture_move,
                                    const WalkGrabState &grab_st,
                                    const std::function<bool()> &still_at_origin,
                                    const vehicle *&grabbed_vehicle,
                                    std::vector<field_type_id> &impassable_field_ids )
{
    const optional_vpart_position vp_grab_now = here.veh_at( pos + who.body_state().grab_point );
    grabbed_vehicle = veh_pointer_or_null( vp_grab_now );
    impassable_field_ids = ccb::domains::maps::get_impassable_field_type_ids_at( here, dest_loc );
    if( !still_at_origin() ||
        ( !grab_st.pushing && !grab_st.shifting_furniture &&
          ( !ccb::domains::maps::passable_skip_fields( here, dest_loc ) ||
            ( !impassable_field_ids.empty() && !who.is_immune_fields( impassable_field_ids ) ) ) ) ) {
        return false;
    }
    if( grab_st.grabbed && ( ( !furniture_move &&
                               !ccb::domains::character::grab_matches( who, here ) ) ||
                             ccb::domains::character::grab_generation( who ) != grab_st.expected_grab_generation ||
                             who.get_grab_type() != grab_st.expected_grab_type ||
                             who.body_state().grab_point != grab_st.expected_grab_point ||
                             ( grab_st.expected_grab_type == object_type::VEHICLE &&
                               ( !grabbed_vehicle ||
                                 grabbed_vehicle->uid().get_value() != grab_st.expected_grab_vehicle ) ) ||
                             ( grab_st.expected_grab_type == object_type::FURNITURE &&
                               here.furn( pos + who.body_state().grab_point ) != grab_st.expected_grab_furniture ) ) ) {
        return false;
    }
    return true;
}

bool resolve_walk_cost_and_grab( Character &who, map &here, const tripoint_bub_ms &pos,
                                 const tripoint_bub_ms &dest_loc, const WalkGrabState &grab_st,
                                 const vehicle *const grabbed_vehicle,
                                 const std::vector<field_type_id> &impassable_field_ids,
                                 const bool via_ramp, const bool furniture_move,
                                 const int climb_cost, const tripoint_abs_ms &original_position,
                                 const walk_move_choices *const choices,
                                 const std::function<bool()> &still_at_origin,
                                 ccb::sim::WorldMutationLog *const log, bool &out_result )
{
    const int mcost_from = here.move_cost( pos );
    int modifier = 0;
    if( grab_st.grabbed && who.get_grab_type() == object_type::FURNITURE &&
        ( pos + who.body_state().grab_point ) == dest_loc ) {
        modifier = -here.furn( dest_loc ).obj().movecost;
    }
    const int mcost = ccb::domains::maps::combined_movecost( here, pos, dest_loc,
        grab_st.grabbed ? grabbed_vehicle : nullptr, modifier, via_ramp, false,
        !impassable_field_ids.empty() && who.is_immune_fields( impassable_field_ids ) );
    if( !furniture_move &&
        ccb::internal::game_split::dispatch_grabbed_move( who, dest_loc - pos, via_ramp, false,
                choices ) ) {
        detail::record_move_mutation( log, who, original_position, who.pos_abs() );
        out_result = true;
        return false;
    }
    if( mcost == 0 ) {
        out_result = false;
        return false;
    }
    if( !still_at_origin() ) {
        out_result = true;
        return false;
    }
    if( !apply_walk_cost_and_noise( who, here, pos, dest_loc, mcost, mcost_from, climb_cost,
                                    grab_st.grabbed_has_wheels, still_at_origin ) ) {
        out_result = false;
        return false;
    }
    if( !still_at_origin() ) {
        out_result = true;
        return false;
    }
    return true;
}

} // namespace

namespace detail
{

void record_move_mutation( ccb::sim::WorldMutationLog *const log, const Character &actor,
                           const tripoint_abs_ms &old_abs, const tripoint_abs_ms &new_abs )
{
    if( log == nullptr || old_abs == new_abs ) {
        return;
    }
    const protocol::entity_ref ref = protocol::entity_ref::from_character( actor.getID().get_value() );
    log->entity_changed( ref );
    ccb::sim::DomainEvent ev;
    ev.kind = ccb::sim::DomainEventKind::entity_moved;
    ev.actor = ref;
    ev.from_pos = protocol::world_coord{ old_abs.x(), old_abs.y(), old_abs.z() };
    ev.to_pos = protocol::world_coord{ new_abs.x(), new_abs.y(), new_abs.z() };
    ev.tag = new_abs.to_string_writable();
    log->emit( std::move( ev ) );
}

} // namespace detail

const MovementSystem &default_movement_system()
{
    static const MovementSystem instance;
    return instance;
}

bool MovementSystem::execute_walk( Character &who, const tripoint_bub_ms &dest_loc,
                                   const bool via_ramp, const bool furniture_move,
                                   const walk_move_choices *const choices,
                                   ccb::sim::WorldMutationLog *const log,
                                   const bool climb_slope ) const
{
    WalkStepProfiler prof;
    map &here = who.active_map();
    creature_tracker *const creatures = who.world() != nullptr ? who.world()->creatures() : nullptr;
    const character_action_guard lifetime( who );
    if( !lifetime || !here.inbounds( dest_loc ) ||
        ( north_america::elevation_active( here.world() ) &&
          !north_america::within_altitude_limits(
              north_america::altitude_at( here, dest_loc ) ) ) ) {
        return false;
    }
    if( !furniture_move && who.get_grab_type() != object_type::NONE &&
        !ccb::domains::character::validate_grab( who, here ) ) {
        who.grab( object_type::NONE );
    }
    if( const Character *occupant = creatures != nullptr ? creatures->creature_at<Character>
                                    ( dest_loc ) : nullptr ) {
        if( occupant != &who ) {
            return false;
        }
    }
    const tripoint_abs_ms original_position = who.pos_abs();
    const auto still_at_origin = [&]() {
        return lifetime && who.pos_abs() == original_position;
    };
    const auto permitted_vehicle = [&]( vehicle & target ) {
        if( choices || who.world() == nullptr || who.world()->primary_avatar() != &who ) {
            if( target.has_owner() && !target.is_owned_by( who ) &&
                ( !choices || !choices->permits_theft( target ) ) ) {
                return false;
            }
            return target.handle_potential_theft( who, false, false ) && still_at_origin();
        }
        return target.handle_potential_theft( who ) && still_at_origin();
    };
    if( who.has_flag( json_flag_PHASE_MOVEMENT ) ) {
        ccb::internal::game_split::place_character( who, dest_loc );
        detail::record_move_mutation( log, who, original_position, who.pos_abs() );
        return true;
    }
    if( !check_walk_passage_and_mount( who, here, dest_loc, via_ramp ) ) {
        return false;
    }
    const tripoint_bub_ms pos = who.pos_bub( here );
    const tripoint_abs_ms dest_loc_abs = here.get_abs( dest_loc );
    int climb_cost = 0;
    if( !compute_walk_slope_climb_cost( who, here, pos, dest_loc, via_ramp, climb_slope,
                                        climb_cost ) ) {
        return false;
    }
    const WalkGrabState grab_st = inspect_walk_grab_state( who, here, pos, dest_loc, furniture_move );

    if( !check_walk_destination_passable( who, here, pos, dest_loc, grab_st, permitted_vehicle ) ||
        !check_walk_vehicle_permissions( who, here, pos, dest_loc, grab_st, choices,
                                         still_at_origin, permitted_vehicle ) ) {
        return false;
    }
    prof.mark( prof.checks_ms );
    ccb::domains::character::set_underwater( who, false );
    if( !dispatch_lua_try_move_hooks( who, pos, dest_loc, via_ramp, still_at_origin ) ) {
        return false;
    }

    const vehicle *grabbed_vehicle = nullptr;
    std::vector<field_type_id> impassable_field_ids;
    if( !verify_walk_state_after_hooks( who, here, pos, dest_loc, furniture_move, grab_st,
                                        still_at_origin, grabbed_vehicle, impassable_field_ids ) ) {
        return false;
    }
    prof.mark( prof.hooks_ms );

    bool danger_handled = false;
    if( !check_walk_dangers( who, here, dest_loc, choices, grab_st.shifting_furniture,
                             grab_st.pushing, danger_handled ) ) {
        return false;
    }
    if( danger_handled ) {
        return true;
    }
    if( !still_at_origin() ) {
        return false;
    }
    if( const Character *occupant = creatures != nullptr ? creatures->creature_at<Character>
                                    ( dest_loc ) : nullptr ) {
        if( occupant != &who ) {
            return false;
        }
    }

    bool resolved_result = false;
    if( !resolve_walk_cost_and_grab(
            who, here, pos, dest_loc, grab_st, grabbed_vehicle, impassable_field_ids,
            via_ramp, furniture_move, climb_cost, original_position, choices,
            still_at_origin, log, resolved_result ) ) {
        return resolved_result;
    }
    prof.mark( prof.cost_noise_ms );
    commit_walk_position( who, here, pos, dest_loc, dest_loc_abs, furniture_move, grab_st, lifetime,
                          log, prof );
    return true;
}

} // namespace ccb::domains::movement
