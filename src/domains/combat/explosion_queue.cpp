#include "domains/combat/explosion.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated
#include "sim/world/world_runtime.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: associated

#include "domains/combat/explosion_split_internal.h"
#include "domains/systems/safe_reference.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/map/shadowcasting.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_collision.h"

namespace explosion_handler
{
namespace
{

struct ExplosionQueueState {
    std::vector<queued_explosion> queue;
    bool in_progress = false;
};

ExplosionQueueState *try_explosion_state( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    if( rt == nullptr ) {
        return nullptr;
    }
    return static_cast<ExplosionQueueState *>( rt->explosions_slot().get() );
}

ExplosionQueueState &explosion_state( const ccb::sim::WorldRuntime &rt )
{
    std::shared_ptr<void> &slot = rt.explosions_slot();
    std::shared_ptr<ExplosionQueueState> state =
        std::static_pointer_cast<ExplosionQueueState>( slot );
    if( !state ) {
        state = std::make_shared<ExplosionQueueState>();
        slot = state;
    }
    return *state;
}

} // namespace

// Blocks activation of maps loaded by process_explosions. Activation would trigger a recursive
// activation of whatever caused the explosion triggering the map loading, leading to a recursive
// death spiral. Activation could also trigger further explosions leading to a cascade effect which
// is also undesirable. Such explosions should not be triggered recursively, but by a direct action.
bool explosion_processing_active( const ccb::sim::WorldRuntime *const rt )
{
    const ExplosionQueueState *const state = try_explosion_state( rt );
    return state != nullptr && state->in_progress;
}

queued_explosion::queued_explosion( const Creature *source, const tripoint_abs_ms &pos,
                                    const explosion_data &data )
    : source( source ? const_cast<Creature *>( source )->get_safe_reference()
              : safe_reference<Creature>() )
    , pos( pos )
    , data( data ) {}

void explosion( const Creature *source, map *here, const tripoint_bub_ms &p,
                const explosion_data &ex )
{
    if( here == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = here->world() != nullptr ? here->world()
            : ( source != nullptr ? source->world() : nullptr );
    if( rt == nullptr ) {
        debugmsg( "explosion_handler::explosion called without bound WorldRuntime" );
        return;
    }
    explosion_state( *rt ).queue.emplace_back( source, here->get_abs( p ), ex );
}

void _make_explosion( map *m, const Creature *source, const tripoint_bub_ms &p,
                      const explosion_data &ex )
{
    const ccb::sim::WorldRuntime *const rt =
        ( m != nullptr && m->world() != nullptr ) ? m->world() :
        ( source != nullptr ? source->world() : nullptr );
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::active_domain_script_port( rt );
    if( script_port.has_native_hook( "on_explosion_start" ) ) {
        const tripoint_abs_ms position = m->get_abs( p );
        script_port.dispatch_native_hook(
        "on_explosion_start", {
            {
                "position",
                ccb::sim::scripting::DomainCallbackPoint( "abs_ms", position )
            },
            { "power", static_cast<double>( ex.power ) },
            { "source", source }
        } );
    }

    map *bubble_ptr = resolve_bubble_map( m );
    map &bubble_map = bubble_ptr != nullptr ? *bubble_ptr : *m;

    if( bubble_map.inbounds( m->get_abs( p ) ) ) {
        tripoint_bub_ms bubble_pos = bubble_map.get_bub( m->get_abs( p ) );
        int noise = ex.power * ( ex.fire ? 2 : 10 );
        noise = ( noise > ex.max_noise ) ? ex.max_noise : noise;

        if( noise >= 30 ) {
            sounds::sound( m->world(), bubble_pos, noise, sounds::sound_t::combat,
                           _( "a huge explosion!" ), false, "explosion", "huge" );
        } else if( noise >= 4 ) {
            sounds::sound( m->world(), bubble_pos, noise, sounds::sound_t::combat,
                           _( "an explosion!" ), false, "explosion", "default" );
        } else if( noise > 0 ) {
            sounds::sound( m->world(), bubble_pos, 3, sounds::sound_t::combat,
                           _( "a loud pop!" ), false, "explosion", "small" );
        }

        // Sound-driven screen shake: feed the loudness as heard at the player (raw
        // noise attenuated by distance, same shape as the sound system's falloff).
        // Measure the distance in absolute map coordinates so it stays correct when
        // the blast is on a map other than the player's reality bubble (bubble_pos
        // and pos_bub() can be in different bubble frames). The shake itself is
        // gated/scaled by options inside the helper.
        if( m != nullptr && m->world() != nullptr ) {
            const Character &player_character = m->world()->player();
            const int heard = noise - rl_dist( player_character.pos_abs(), m->get_abs( p ) );
            ccb::sim::session::trigger_screen_shake_from_sound( heard );
        }
    }

    if( ex.distance_factor >= 1.0f ) {
        debugmsg( "called game::explosion with factor >= 1.0 (infinite size)" );
    } else if( ex.distance_factor > 0.0f && ex.power > 0.0f ) {
        // Power rescaled to mean grams of TNT equivalent, this scales it roughly back to where
        // it was before until we re-do blasting power to be based on TNT-equivalent directly.
        do_blast( m, source, p, ex.power / 15.0, ex.distance_factor, ex.fire, ex.light_effect );
    }

    const shrapnel_data &shr = ex.shrapnel;
    if( shr.casing_mass > 0 ) {
        std::vector<tripoint_bub_ms> shrapnel_locations = shrapnel( m, source, p, ex.power, shr.casing_mass,
                shr.fragment_mass );

        // If explosion drops shrapnel...
        if( shr.recovery > 0 && !shr.drop.is_null() ) {

            // Extract only passable tiles affected by shrapnel
            std::vector<tripoint_bub_ms> tiles;
            for( const tripoint_bub_ms &e : shrapnel_locations ) {
                if( m->passable( e ) ) {
                    tiles.push_back( e );
                }
            }
            const itype *fragment_drop = item_controller->find_template( shr.drop );
            int qty = shr.casing_mass * std::min( 1.0, shr.recovery / 100.0 ) /
                      to_gram( fragment_drop->weight );
            // Truncate to a random selection
            std::shuffle( tiles.begin(), tiles.end(),
                          ccb::sim::random::engine( ( source != nullptr ? source->world() : nullptr ) ) );
            tiles.resize( std::min( static_cast<int>( tiles.size() ), qty ) );

            for( const tripoint_bub_ms &e : tiles ) {
                m->add_item_or_charges( e, item( shr.drop, calendar::now( m->world() ), item::solitary_tag{} ) );
            }
        }
    }
}

void process_explosions( ccb::sim::WorldRuntime &rt )
{
    ExplosionQueueState *const state = try_explosion_state( &rt );
    if( state == nullptr || state->queue.empty() ) {
        return;
    }

    // Need to copy and clear this vector before processing the explosions.
    // Part of processing in `_make_explosion` is handing out shrapnel damage,
    // which might kill monsters. That might have all sorts of consequences,
    // such as running eocs, loading new maps (via eoc) or other explosions
    // being added. There is therefore a chance that we might recursively
    // enter this function again during explosion processing, and we need to
    // guard against references becoming invalidated either by items being
    // added to the vector, or us clearing it here.
    std::vector<queued_explosion> explosions_copy( state->queue );
    state->queue.clear();

    for( const queued_explosion &ex : explosions_copy ) {
        const int safe_range = ex.data.safe_range();
        map &cur_map = rt.current_map();
        map *primary_ptr = resolve_bubble_map( &cur_map );
        map &primary = primary_ptr != nullptr ? *primary_ptr : cur_map;
        const ccb::sim::session::IMpSessionHooks *const hooks = rt.mp_hooks();
        const tripoint_abs_sm center = project_to<coords::sm>( ex.pos );
        const bool regional = hooks != nullptr && hooks->has_regions( rt );
        map &terrain = regional
                       ? hooks->map_for_sm(
                           rt, primary, ccb::protocol::world_coord{ center.x(), center.y(), center.z() } )
                       : primary;
        const tripoint_bub_ms local = terrain.get_bub( ex.pos );

        if( local.x() - safe_range < 0 || local.x() + safe_range > MAPSIZE_X ||
            local.y() - safe_range < 0 || local.y() + safe_range > MAPSIZE_Y ) {
            map m;
            m.bind_world( primary.world() ? primary.world() : &rt );
            const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
            // Create a map centered around the explosion point to allow an explosion with a radius of up to 5 submaps
            // to be created without being cut off by the map's boundary. That also means there is no need for the map
            // to actually overlap the reality bubble, so a large explosion can be detonated without blowing up the PC
            // or have a vehicle run into a crater suddenly appearing just in front of it.
            const auto run_load = [&]( const map_simulation_regions *loaded ) {
                const restore_on_out_of_scope restore_processing( state->in_progress );
                state->in_progress = true;
                m.load( origin, true, false, loaded );
                std::optional<swap_map> context;
                if( rt.active_map_context() != nullptr ) {
                    context.emplace( *rt.active_map_context(), m );
                }
                m.spawn_monsters( true, true );
                ccb::domains::game::load_npcs( rt, &m );
            };
            if( regional ) {
                hooks->with_simulation_regions( rt, primary, run_load );
            } else {
                run_load( nullptr );
            }
            std::optional<swap_map> context;
            if( rt.active_map_context() != nullptr ) {
                context.emplace( *rt.active_map_context(), m );
            }
            _make_explosion( &m, ex.source.get(), m.get_bub( ex.pos ), ex.data );
            ccb::domains::maps::process_falling( m );
        } else {
            std::optional<swap_map> context;
            if( &cur_map != &terrain && rt.active_map_context() != nullptr ) {
                context.emplace( *rt.active_map_context(), terrain );
            }
            _make_explosion( &terrain, ex.source.get(), local, ex.data );
        }
    }
}

} // namespace explosion_handler

