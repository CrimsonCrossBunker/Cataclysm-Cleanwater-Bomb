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
#include "domains/npc/npc_perception_cache.h"
#include "domains/character/player_control.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster_ai_tier.h"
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
#include "domains/npc/npc.h"
#include "domains/map/map.h"

class Creature;
#include "domains/game/do_turn_internal.h"

static const bionic_id bio_alarm( "bio_alarm" );
static const efftype_id effect_controlled( "controlled" );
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
                                     const ccb::domains::creatures::MonsterTierTurnContext *tier_ctx,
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
            if( tier_ctx != nullptr && &terrain == &primary ) {
                const auto tier = ccb::domains::creatures::classify_monster_ai_tier(
                                      *tier_ctx, wr, terrain, critter );
                if( !ccb::domains::creatures::should_run_ai_this_turn( *tier_ctx, critter, tier ) ) {
                    continue;
                }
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
    dbg( D_WARNING ) << "game:monmove: " << critter.name()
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
    // Suppress corpse/loot so emergency stuck-monster cleanup cannot be farmed.
    critter.death_drops = false;
    critter.no_corpse_quiet = true;
    critter.die( &m, nullptr );
}

static void execute_monster_move_loop( ccb::sim::WorldRuntime &wr, map &m,
                                       monster &critter, monster_motion_metrics &metrics )
{
    const auto measure = []( double & total, auto &&operation ) {
        const auto start = std::chrono::steady_clock::now();
        operation();
        total += elapsed_ms_since( start );
    };
    creature_tracker &creatures = *( critter.world() != nullptr ? critter.world() :
                                     &wr )->creatures();
    while( critter.get_moves() > 0 && !critter.is_dead() &&
           creatures.is_present( &critter ) && !critter.has_effect( effect_ridden ) ) {
        critter.made_footstep = false;
        if( !critter.has_effect( effect_controlled ) ) {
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
        } );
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
                script_port.dispatch_native_hook( "on_creature_do_turn", payload );
            }
            if( has_monster_do_turn ) {
                payload.front().name = "monster";
                script_port.dispatch_native_hook( "on_monster_do_turn", payload );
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
    execute_monster_move_loop( wr, m, critter, metrics );

    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool server_mode = hooks != nullptr && hooks->is_server_mode( wr );
    if( !server_mode ) {
        check_monster_motion_alarm( wr, u, critter );
    }

    const double monster_ms = elapsed_ms_since( mon_t0 );
    if( monster_ms > metrics.slowest_monster_ms ) {
        metrics.slowest_monster_ms = monster_ms;
        metrics.slowest_monster = critter.type->id.str();
    }
    if( hooks != nullptr && hooks->is_hosting( wr ) ) {
        const int mon_ms = static_cast<int>( monster_ms );
        if( mon_ms >= 10 ) {
            mon_slow_log += " " + critter.type->id.str() + "=" + std::to_string( mon_ms ) + "ms";
        }
    }
}

bool defer_or_wake_monster_tier(
    const ccb::domains::creatures::MonsterTierTurnContext *const tier_ctx,
    ccb::sim::WorldRuntime &wr, const map &primary, const map &m, monster &critter )
{
    if( tier_ctx == nullptr || &m != &primary ) {
        if( critter.ai_deferred_turns() > 0 ) {
            critter.tick_deferred_special_cooldowns( critter.ai_deferred_turns() );
            critter.set_ai_deferred_turns( 0 );
        }
        return false;
    }
    const auto tier = ccb::domains::creatures::classify_monster_ai_tier(
                          *tier_ctx, wr, m, critter );
    if( !ccb::domains::creatures::should_run_ai_this_turn( *tier_ctx, critter, tier ) ) {
        if( critter.get_moves() < 0 ) {
            critter.set_moves( std::min( 0, critter.get_moves() + critter.get_speed() ) );
        }
        if( critter.ai_deferred_turns() < 255 ) {
            critter.set_ai_deferred_turns( critter.ai_deferred_turns() + 1 );
        }
        return true;
    }
    if( critter.ai_deferred_turns() > 0 ) {
        critter.tick_deferred_special_cooldowns( critter.ai_deferred_turns() );
        critter.set_ai_deferred_turns( 0 );
    }
    return false;
}

} // namespace

namespace do_turn_detail
{
static void run_active_npc_turns( ccb::sim::WorldRuntime &wr, map &primary,
                                  const ccb::sim::session::IMpSessionHooks *hooks, bool regional,
                                  bool has_creature_do_turn, bool has_npc_do_turn )
{
    ccb::domains::npcs::NpcTurnPerceptionScope perception_scope( wr, primary );
    ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache( &wr );
    for( npc &guy : ccb::domains::game::all_npcs( wr ) ) {
        if( perception_cache != nullptr ) {
            perception_cache->refresh_if_needed( wr, primary );
        }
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
        const std::uint64_t val_rev_before = guy.values_revision();
        const std::uint64_t script_rev_before = guy.identity().lua_character_state.revision();
        process_single_npc_turn( wr, m, guy, regional, has_creature_do_turn, has_npc_do_turn );
        const bool world_mut_possible =
            has_creature_do_turn || has_npc_do_turn ||
            guy.values_revision() != val_rev_before ||
            guy.identity().lua_character_state.revision() != script_rev_before;
        perception_scope.sync_after_npc_turn( wr, m, guy, world_mut_possible );
    }
    ccb::domains::game::cleanup_dead( wr );
}

void monmove( ccb::sim::WorldRuntime &wr, Character &u )
{
    CATA_PROFILE_SCOPE();
    ccb::domains::game::cleanup_dead( wr );
    map &primary = ( u.world() != nullptr && u.world()->active_map_context() != nullptr ) ?
                   u.world()->current_map() : wr.current_map();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool regional = hooks != nullptr && hooks->has_regions( wr );
    const bool server_mode = hooks != nullptr && hooks->is_server_mode( wr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( &wr );

    int mon_count = 0;
    std::string mon_slow_log;
    const bool has_creature_do_turn = script_port.has_native_hook( "on_creature_do_turn" );
    const bool has_monster_do_turn = script_port.has_native_hook( "on_monster_do_turn" );
    const bool has_npc_do_turn = script_port.has_native_hook( "on_npc_do_turn" );
    monster_motion_profile::frame detail( wr.monster_motion_profile_slot() );
    const auto motion_started = std::chrono::steady_clock::now();
    monster_motion_metrics metrics;
    const std::size_t worker_count = monster_path_batch::worker_count();
    std::optional<ccb::domains::creatures::MonsterTierTurnContext> tier_ctx;
    if( !regional && !server_mode && !has_creature_do_turn && !has_monster_do_turn ) {
        tier_ctx.emplace( ccb::domains::creatures::build_monster_tier_context( wr, u, primary ) );
    }
    std::list<monster_path_batch> path_batches;
    std::list<monster_scent_batch> scent_batches;
    prepare_monster_motion_batches( wr, primary, hooks, regional, worker_count,
                                    tier_ctx ? &*tier_ctx : nullptr, path_batches,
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
        if( defer_or_wake_monster_tier( tier_ctx ? &*tier_ctx : nullptr, wr, primary, m, critter ) ) {
            continue;
        }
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
    ccb::domains::game::despawn_nonlocal_monsters( wr );
    run_active_npc_turns( wr, primary, hooks, regional, has_creature_do_turn, has_npc_do_turn );
}
} // namespace do_turn_detail
