#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#include "sim/world/world_session_hooks.h"
#include "domains/systems/translation.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_type.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_turn.h"
#include "domains/map/current_map.h"
#include "domains/character/player_control.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_motion_profile.h"
#include "domains/creatures/monster_path_batch.h"
#include "domains/creatures/monster_scent_batch.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/systems/profiling.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

class Creature;
#include "domains/game/do_turn_internal.h"

static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const bionic_id bio_alarm( "bio_alarm" );
static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sleep( "sleep" );

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace do_turn_detail
{
bool update_character_environment( Character &u, const ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::character::update_bodytemp( u, true ) ) {
        return false;
    }
    {
        weather_manager &weather = *( u.world() != nullptr ? u.world() : &wr )->weather();
        ccb::domains::character::update_body_wetness( u,  *weather.weather_precise );
        ccb::domains::character::apply_wetness_morale( u,  weather.temperature );
    }

    if( calendar::once_every( u.world(), 1_minutes ) ) {
        ccb::domains::character::update_morale( u );
    }
    return true;
}
} // namespace do_turn_detail

namespace
{
using do_turn_detail::update_character_environment;

struct monster_motion_metrics {
    double plan_ms = 0;
    double move_ms = 0;
    double process_turn_ms = 0;
    double hooks_ms = 0;
    double field_ms = 0;
    double triggers_ms = 0;
    double daily_ms = 0;
    double slowest_monster_ms = 0;
    std::string slowest_monster;
    std::size_t plan_calls = 0;
    std::size_t move_calls = 0;
};

double elapsed_ms_since( const std::chrono::steady_clock::time_point start )
{
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start ).count();
}

void prepare_monster_motion_batches( ccb::sim::WorldRuntime &wr, map &primary,
                                     const ccb::sim::session::IMpSessionHooks *hooks,
                                     const bool regional, const std::size_t worker_count,
                                     std::list<monster_path_batch> &path_batches,
                                     std::list<monster_scent_batch> &scent_batches )
{
    const std::size_t population = wr.creatures() != nullptr ? wr.creatures()->size() : 0;
    const bool collect_paths = monster_path_batch::worth_collecting( wr, population );
    const bool collect_scent = monster_scent_batch::worth_collecting( wr, population );
    if( population < 32 || worker_count <= 1 || ( !collect_paths && !collect_scent ) ) {
        return;
    }
    const auto prepare_for_map = [&]( map & terrain ) {
        std::optional<swap_map> context;
        if( &terrain != &primary ) {
            context.emplace( terrain );
        }
        scent_map *const scents = wr.scent();
        auto &paths = path_batches.emplace_back();
        auto &scent_paths = scent_batches.emplace_back();
        for( const monster &critter : ccb::domains::game::all_monsters( wr ) ) {
            if( critter.is_dead() || !terrain.inbounds( critter.pos_abs() ) ) {
                continue;
            }
            if( regional ) {
                const tripoint_abs_sm critter_sm = critter.pos_abs_sm();
                if( hooks->loaded_map_at_sm(
                        wr, primary,
                        ccb::protocol::world_coord{ critter_sm.x(), critter_sm.y(), critter_sm.z() } ) !=
                    &terrain ) {
                    continue;
                }
            }
            if( collect_paths ) {
                critter.prepare_path_search( paths, terrain );
            }
            if( collect_scent && scents != nullptr && critter.has_flag( mon_flag_SMELLS ) &&
                scents->inbounds( critter.pos_bub( terrain ) ) &&
                scents->get_unsafe( critter.pos_bub( terrain ) ) > 0 ) {
                scent_paths.add( critter.pos_bub( terrain ) );
            }
        }
        paths.prepare( terrain );
        if( scents != nullptr ) {
            scent_paths.prepare( terrain, *scents );
        }
    };
    if( hooks != nullptr ) {
        hooks->for_each_active_map( wr, primary, prepare_for_map );
    } else {
        prepare_for_map( primary );
    }
}

void log_slow_monster_motion( const int mon_count, const std::size_t worker_count,
                              const std::chrono::steady_clock::time_point motion_started,
                              const std::chrono::steady_clock::time_point motion_prepared,
                              const std::chrono::steady_clock::time_point motion_finished,
                              const monster_motion_metrics &metrics,
                              const std::list<monster_path_batch> &path_batches,
                              const std::list<monster_scent_batch> &scent_batches,
                              const monster_motion_profile::frame &detail )
{
    const auto total_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                              motion_finished - motion_started ).count();
    if( total_ms < 250 ) {
        return;
    }
    std::size_t paths_prepared = 0;
    std::size_t paths_used = 0;
    std::size_t scent_uses = 0;
    for( const auto &batch : path_batches ) {
        paths_prepared += batch.prepared_count();
        paths_used += batch.used_count();
    }
    for( const auto &batch : scent_batches ) {
        scent_uses += batch.used_count();
    }
    const double prepare_ms = std::chrono::duration<double, std::milli>(
                                  motion_prepared - motion_started ).count();
    const double measured_ms = prepare_ms + metrics.plan_ms + metrics.move_ms +
                               metrics.process_turn_ms + metrics.hooks_ms + metrics.field_ms +
                               metrics.triggers_ms + metrics.daily_ms;
    const double other_ms = std::max( 0.0, std::chrono::duration<double, std::milli>(
                                          motion_finished - motion_started ).count() - measured_ms );
    DebugLog( D_WARNING, D_MAIN ) << "monster motion: count=" << mon_count
                                  << " total_ms=" << total_ms
                                  << " workers=" << worker_count
                                  << " prepare_ms=" << prepare_ms
                                  << " plan_ms=" << metrics.plan_ms
                                  << " move_ms=" << metrics.move_ms
                                  << " process_turn_ms=" << metrics.process_turn_ms
                                  << " hooks_ms=" << metrics.hooks_ms
                                  << " field_ms=" << metrics.field_ms
                                  << " triggers_ms=" << metrics.triggers_ms
                                  << " daily_ms=" << metrics.daily_ms
                                  << " other_ms=" << other_ms
                                  << " plan_calls=" << metrics.plan_calls
                                  << " move_calls=" << metrics.move_calls
                                  << " slowest_monster=" << metrics.slowest_monster
                                  << " slowest_monster_ms=" << metrics.slowest_monster_ms
                                  << " paths_prepared=" << paths_prepared
                                  << " paths_used=" << paths_used
                                  << " scent_uses=" << scent_uses;
    std::ostringstream breakdown;
    breakdown << "monster detail: exclusive_ms/calls";
    for( std::size_t i = 0; i < detail.samples.size(); ++i ) {
        const auto &sample = detail.samples[i];
        if( sample.calls != 0 ) {
            breakdown << " " << monster_motion_profile::names[i] << "="
                      << std::chrono::duration<double, std::milli>( sample.elapsed ).count()
                      << "/" << sample.calls;
        }
    }
    for( std::size_t i = 0; i < detail.counters.size(); ++i ) {
        breakdown << " " << monster_motion_profile::counter_names[i] << "=" << detail.counters[i];
    }
    DebugLog( D_WARNING, D_MAIN ) << breakdown.str();
}

void check_monster_motion_alarm( ccb::sim::WorldRuntime &wr, Character &u, const monster &critter )
{
    if( critter.is_dead() || critter.is_hallucination() ||
        rl_dist( u.pos_abs(), critter.pos_abs() ) >= u.enchantment_cache->modify_value(
            enchant_vals::mod::MOTION_ALARM, 0 ) ) {
        return;
    }
    if( ccb::domains::character::has_active_bionic( u, bio_alarm ) ) {
        ccb::domains::character::mod_power_level( u, -bio_alarm->power_trigger );
        ccb::sim::messages::push( u.world(), m_warning, _( "Your motion alarm goes off!" ) );
        ccb::domains::game::cancel_activity_or_ignore_query(
            wr, distraction_type::motion_alarm, _( "Your motion alarm goes off!" ) );
    } else {
        ccb::sim::messages::push( u.world(), m_warning, _( "You suddenly feel alerted!" ) );
        ccb::domains::game::cancel_activity_or_ignore_query(
            wr, distraction_type::motion_alarm, _( "Your instincts warn you for danger!" ) );
    }
    if( u.has_effect( effect_sleep ) ) {
        u.wake_up();
    }
}

void relocate_stuck_monster( ccb::sim::WorldRuntime &wr, map &m, monster &critter )
{
    const tripoint_bub_ms critter_pos = critter.pos_bub( m );
    if( critter.is_dead() || !m.impassable( critter_pos ) ||
        ccb::domains::maps::get_impassable_field_at( m, critter_pos ).has_value() ||
        critter.can_move_to( critter_pos ) ) {
        return;
    }
    dbg( D_ERROR ) << "game:monmove: " << critter.name()
                   << " can't move to its location!  (" << critter_pos.x()
                   << ":" << critter_pos.y() << ":" << critter_pos.z() << "), "
                   << m.tername( critter_pos );
    add_msg_debug( debugmode::DF_MONSTER, "%s can't move to its location!  (%d,%d,%d), %s",
                   critter.name(),
                   critter_pos.x(), critter_pos.y(), critter_pos.z(), m.tername( critter_pos ) );
    for( const tripoint_bub_ms &dest : m.points_in_radius( critter_pos, 3 ) ) {
        if( critter.can_move_to( dest ) && ccb::domains::game::is_empty( wr, dest ) ) {
            critter.setpos( m, dest );
            return;
        }
    }
    // die of "natural" cause (overpopulation is natural)
    critter.die( &m, nullptr );
}

void process_single_monster_turn( ccb::sim::WorldRuntime &wr, Character &u, map &m,
                                  monster &critter, bool has_creature_do_turn, bool has_monster_do_turn,
                                  std::string &mon_slow_log, monster_motion_metrics &metrics )
{
    const auto measure = []( double & total, auto &&operation ) {
        const auto start = std::chrono::steady_clock::now();
        operation();
        total += elapsed_ms_since( start );
    };
    const std::chrono::steady_clock::time_point mon_t0 = std::chrono::steady_clock::now();

    // Critters in impassable tiles get pushed away, unless it's not impassable for them
    relocate_stuck_monster( wr, m, critter );

    if( !critter.is_dead() ) {
        if( has_creature_do_turn || has_monster_do_turn ) {
            const auto hooks_started = std::chrono::steady_clock::now();
            ccb::sim::scripting::IDomainScriptPort &script_port =
                ccb::sim::scripting::active_domain_script_port( &wr );
            ccb::sim::scripting::DomainCallbackArgs payload = {
                {
                    "creature",
                    static_cast<const Creature *>( &critter )
                }
            };
            if( has_creature_do_turn ) {
                script_port.dispatch_native_hook(
                    "on_creature_do_turn", payload );
            }
            if( has_monster_do_turn ) {
                payload.front().name = "monster";
                script_port.dispatch_native_hook(
                    "on_monster_do_turn", payload );
            }
            metrics.hooks_ms += elapsed_ms_since( hooks_started );
        }
        if( !critter.is_dead() ) {
            bool keep_acting = true;
            measure( metrics.process_turn_ms, [&]() {
                keep_acting = critter.process_turn();
            } );
            if( !keep_acting ) {
                return;
            }
        }
    }

    measure( metrics.field_ms, [&]() {
        ccb::domains::maps::creature_in_field( m, critter );
    } );
    if( calendar::once_every( critter.world(), 1_days ) ) {
        const auto daily_started = std::chrono::steady_clock::now();
        if( critter.has_flag( mon_flag_MILKABLE ) ) {
            critter.refill_udders();
        }
        critter.try_biosignature();
        critter.try_reproduce();
        metrics.daily_ms += elapsed_ms_since( daily_started );
    }
    creature_tracker &creatures = *( critter.world() != nullptr ? critter.world() :
                                     &wr )->creatures();
    while( critter.get_moves() > 0 && !critter.is_dead() &&
           creatures.is_present( &critter ) && !critter.has_effect( effect_ridden ) ) {
        critter.made_footstep = false;
        // Controlled critters don't make their own plans
        if( !critter.has_effect( effect_controlled ) ) {
            // Formulate a path to follow
            ++metrics.plan_calls;
            measure( metrics.plan_ms, [&]() {
                critter.plan();
            } );
        } else {
            critter.set_moves( 0 );
            break;
        }
        if( !critter.is_dead() && !creatures.is_present( &critter ) ) {
            break;
        }
        ++metrics.move_calls;
        measure( metrics.move_ms, [&]() {
            critter.move();
        } ); // Includes attacks and pathfinding.
        if( !critter.is_dead() && !creatures.is_present( &critter ) ) {
            break;
        }
        measure( metrics.triggers_ms, [&]() {
            critter.process_triggers();
        } );
        measure( metrics.field_ms, [&]() {
            ccb::domains::maps::creature_in_field( m, critter );
        } );
    }

    check_monster_motion_alarm( wr, u, critter );

    const double monster_ms = elapsed_ms_since( mon_t0 );
    if( monster_ms > metrics.slowest_monster_ms ) {
        metrics.slowest_monster_ms = monster_ms;
        metrics.slowest_monster = critter.type->id.str();
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        const int mon_ms = static_cast<int>( monster_ms );
        if( mon_ms >= 10 ) {
            mon_slow_log += " " + critter.type->id.str() + "=" + std::to_string( mon_ms ) + "ms";
        }
    }
}

void process_single_npc_turn( ccb::sim::WorldRuntime &wr, map &m, npc &guy, bool regional,
                              bool has_creature_do_turn, bool has_npc_do_turn )
{
    if( regional ) {
        guy.update_ai_map_origin( m );
    }
    // Network input replaces AI, not physical character turns. The same
    // owned-character path below advances effects/body without NPC actions.
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool remote_controlled = hooks != nullptr && hooks->prepare_remote_character_turn( guy );
    if( remote_controlled ) {
        hooks->mp_tick_proxy_activity( guy );
    }
    if( has_creature_do_turn || has_npc_do_turn ) {
        const safe_reference<Creature> guy_ref = guy.get_safe_reference();
        ccb::sim::scripting::IDomainScriptPort &script_port =
            ccb::sim::scripting::active_domain_script_port( &wr );
        ccb::sim::scripting::DomainCallbackArgs payload = {
            {
                "creature",
                static_cast<const Creature *>( &guy )
            }
        };
        if( has_creature_do_turn ) {
            script_port.dispatch_native_hook(
                "on_creature_do_turn", payload );
            if( !guy_ref || guy.is_dead() ) {
                return;
            }
        }
        if( has_npc_do_turn ) {
            payload.front().name = "npc";
            script_port.dispatch_native_hook(
                "on_npc_do_turn", payload );
            if( !guy_ref || guy.is_dead() ) {
                return;
            }
        }
    }
    const std::chrono::steady_clock::time_point npc_t0 = std::chrono::steady_clock::now();
    // Ownership, not transport membership, decides who supplies actions.
    // Keep physical phases in the existing NPC order; a local controller
    // must not also have its move budget consumed by autonomous NPC AI.
    player_control_registry &controls = *wr.controls();
    const bool player_controlled = controls.is_claimed( guy );
    int turns = 0;
    int real_count = 0;
    const int count_limit = std::max( 10, guy.get_moves() / 64 );
    if( guy.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( guy );
    }
    ccb::domains::maps::creature_in_field( m, guy );
    if( player_controlled ) {
        if( !controls.process_turn( guy ) ) {
            return;
        }
    } else if( !guy.has_effect( effect_npc_suspend ) && !guy.process_turn() ) {
        return;
    }
    while( !player_controlled && !guy.is_dead() && ( !guy.in_sleep_state() ||
            guy.mind().activity.id() == ACT_OPERATION ||
            guy.mind().activity.id() == ACT_MIGRATION_CANCEL ) &&
           guy.get_moves() > 0 && turns < 10 ) {
        const int moves = guy.get_moves();
        const bool has_destination = guy.has_destination_activity();
        guy.move();
        if( moves == guy.get_moves() ) {
            // Count every time we exit npc::move() without spending any moves.
            real_count++;
            if( has_destination == guy.has_destination_activity() || real_count > count_limit ) {
                turns++;
            }
        }
        // Turn on debug mode when in infinite loop
        // It has to be done before the last turn, otherwise
        // there will be no meaningful debug output.
        if( turns == 9 ) {
            debugmsg( "NPC '%s' entered infinite loop, npc activity id: '%s'",
                      guy.get_name(), guy.mind().activity.id().str() );
        }
    }

    // If we spun too long trying to decide what to do (without spending moves),
    // Invoke cognitive suspension to prevent an infinite loop.
    if( turns == 10 ) {
        ccb::sim::messages::push( guy.world(),  _( "%s faints!" ), guy.get_name() );
        guy.reboot();
    }

    if( !guy.is_dead() ) {
        if( player_controlled ) {
            if( controls.update_body( guy ) ) {
                // Updates last_updated as well, so release/unload cannot
                // replay this interval through NPC catch-up. AI schedules
                // must not wake or redirect a player-controlled character.
                if( !update_character_environment( guy, wr ) ) {
                    return;
                }
                ccb::domains::game::finish_character_turn( guy );
            }
        } else if( !guy.npc_update_body() ) {
            return;
        }
    }

    if( remote_controlled && hooks != nullptr ) {
        hooks->finish_remote_character_turn( guy );
    }

    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        const int npc_ms = static_cast<int>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - npc_t0 ).count() );
        if( npc_ms >= 10 ) {
            hooks->mp_log( "[cdda-mp] monmove slow NPC: " + guy.get_name() +
                           " activity=" + guy.mind().activity.id().str() +
                           " " + std::to_string( npc_ms ) + "ms" );
        }
    }
}

} // namespace

namespace do_turn_detail
{
void monmove( ccb::sim::WorldRuntime &wr, Character &u )
{
    CATA_PROFILE_SCOPE();
    ccb::domains::game::cleanup_dead( wr );
    map &primary = ( u.world() != nullptr && u.world()->active_map_context() != nullptr ) ?
                   u.world()->current_map() : wr.current_map();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool regional = hooks != nullptr && hooks->has_regions( wr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( &wr );

    int mon_count = 0;
    std::string mon_slow_log;
    const bool has_creature_do_turn =
        script_port.has_native_hook( "on_creature_do_turn" );
    const bool has_monster_do_turn =
        script_port.has_native_hook( "on_monster_do_turn" );
    const bool has_npc_do_turn =
        script_port.has_native_hook( "on_npc_do_turn" );
    monster_motion_profile::frame detail( wr.monster_motion_profile_slot() );
    const auto motion_started = std::chrono::steady_clock::now();
    monster_motion_metrics metrics;
    const std::size_t worker_count = monster_path_batch::worker_count();
    std::list<monster_path_batch> path_batches;
    std::list<monster_scent_batch> scent_batches;
    prepare_monster_motion_batches( wr, primary, hooks, regional, worker_count, path_batches,
                                    scent_batches );
    const auto motion_prepared = std::chrono::steady_clock::now();
    for( monster &critter : ccb::domains::game::all_monsters( wr ) ) {
        const tripoint_abs_sm critter_sm = critter.pos_abs_sm();
        map *const owner = regional
                           ? hooks->loaded_map_at_sm(
                               wr, primary,
                               ccb::protocol::world_coord{ critter_sm.x(), critter_sm.y(), critter_sm.z() } )
                           : &primary;
        if( !owner || !owner->inbounds( critter.pos_abs() ) ) {
            continue;
        }
        map &m = *owner;
        std::optional<swap_map> context;
        if( &m != &primary ) {
            context.emplace( m );
        }
        ++mon_count;
        process_single_monster_turn( wr, u, m, critter, has_creature_do_turn,
                                     has_monster_do_turn, mon_slow_log, metrics );
    }

    log_slow_monster_motion( mon_count, worker_count, motion_started, motion_prepared,
                             std::chrono::steady_clock::now(), metrics, path_batches,
                             scent_batches, detail );

    if( hooks != nullptr && hooks->is_hosting( wr ) && !mon_slow_log.empty() ) {
        hooks->mp_log( "[cdda-mp] monmove slow monsters (count=" +
                       std::to_string( mon_count ) + "):" + mon_slow_log );
    }

    ccb::domains::game::cleanup_dead( wr );

    // The remaining monsters are all alive, but may be outside of the reality bubble.
    // If so, despawn them. This is not the same as dying, they will be stored for later and the
    // monster::die function is not called.
    ccb::domains::game::despawn_nonlocal_monsters( wr );

    // Now, do active NPCs.
    for( npc &guy : ccb::domains::game::all_npcs( wr ) ) {
        const tripoint_abs_sm guy_sm = guy.pos_abs_sm();
        map *const owner = regional
                           ? hooks->loaded_map_at_sm(
                               wr, primary,
                               ccb::protocol::world_coord{ guy_sm.x(), guy_sm.y(), guy_sm.z() } )
                           : &primary;
        if( !owner ) {
            continue;
        }
        map &m = *owner;
        std::optional<swap_map> context;
        if( &m != &primary ) {
            context.emplace( m );
        }
        process_single_npc_turn( wr, m, guy, regional, has_creature_do_turn, has_npc_do_turn );
    }
    ccb::domains::game::cleanup_dead( wr );
}

void overmap_npc_move( ccb::sim::WorldRuntime &wr, const Character &u )
{
    std::vector<npc *> travelling_npcs;
    static constexpr int move_search_radius = 600;
    overmapbuffer &omb = ( u.world() && u.world()->overmaps() ) ? *u.world()->overmaps() :
                         *wr.overmaps();
    for( auto &elem : omb.get_npcs_near_player( move_search_radius ) ) {
        if( !elem ) {
            continue;
        }
        npc *npc_to_add = elem.get();
        // A native player supplies travel decisions even outside the local
        // action radius. Preserve the legacy network proxy path until migrated.
        if( npc_to_add->has_native_player_control() ) {
            continue;
        }
        if( ( !npc_to_add->is_active() || rl_dist( u.pos_bub(), npc_to_add->pos_bub() ) > SEEX * 2 ) &&
            npc_to_add->mission == NPC_MISSION_TRAVELLING ) {
            travelling_npcs.push_back( npc_to_add );
        }
    }
    bool npcs_need_reload = false;
    for( npc *&elem : travelling_npcs ) {
        if( elem->has_omt_destination() ) {
            if( !elem->mind().omt_path.empty() ) {
                if( rl_dist( elem->mind().omt_path.back(), elem->pos_abs_omt() ) > 2 ) {
                    // recalculate path, we got distracted doing something else probably
                    elem->mind().omt_path.clear();
                } else if( elem->mind().omt_path.back() == elem->pos_abs_omt() ) {
                    elem->mind().omt_path.pop_back();
                }
            }
            if( elem->mind().omt_path.empty() ) {
                elem->mind().omt_path = omb.get_travel_path( elem->pos_abs_omt(), elem->goal,
                                        overmap_path_params::for_npc() ).points;
                if( elem->mind().omt_path.empty() ) { // goal is unreachable, or already reached goal, reset it
                    elem->goal = npc::no_goal_point;
                }
            } else {
                elem->travel_overmap( elem->mind().omt_path.back() );
                npcs_need_reload = true;
            }
        }
        if( !elem->has_omt_destination() && calendar::once_every( &wr, 1_hours ) &&
            ccb::sim::random::chance( u.world(),  3 ) ) {
            // travelling destination is reached/not set, try different one
            elem->set_omt_destination();
        }
    }
    if( npcs_need_reload ) {
        ccb::domains::game::reload_npcs( wr );
    }
}
} // namespace do_turn_detail
