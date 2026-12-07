#include "domains/systems/sounds.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "activities/activity_type.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/items/itype.h" // IWYU pragma: keep
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h" // IWYU pragma: keep
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"

#include "domains/systems/sounds_split_internal.h"

namespace
{
float get_sfx_volume_multiplier( const ccb::sim::WorldRuntime *const world ) noexcept
{
    if( world != nullptr && world->sim_world() != nullptr ) {
        return world->sim_world()->sfx_volume_multiplier;
    }
    return 1.0f;
}
} // namespace

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<sounds::sound_t>( sounds::sound_t data )
{
    switch ( data ) {
    case sounds::sound_t::background: return "background";
    case sounds::sound_t::weather: return "weather";
    case sounds::sound_t::sensory: return "sensory";
    case sounds::sound_t::music: return "music";
    case sounds::sound_t::movement: return "movement";
    case sounds::sound_t::speech: return "speech";
    case sounds::sound_t::electronic_speech: return "electronic_speech";
    case sounds::sound_t::activity: return "activity";
    case sounds::sound_t::destructive_activity: return "destructive_activity";
    case sounds::sound_t::alarm: return "alarm";
    case sounds::sound_t::combat: return "combat";
    case sounds::sound_t::alert: return "alert";
    case sounds::sound_t::order: return "order";
    case sounds::sound_t::LAST: break;
    }
    cata_fatal( "Invalid valid_target" );
}
// *INDENT-ON*
} // namespace io

namespace ccb::internal::sounds_split
{

SoundWorldState &ensure_sound_state( const ccb::sim::WorldRuntime &world )
{
    std::shared_ptr<void> &slot = world.sounds_slot();
    if( !slot ) {
        slot = std::make_shared<SoundWorldState>();
    }
    return *static_cast<SoundWorldState *>( slot.get() );
}

SoundWorldState *find_sound_state( const ccb::sim::WorldRuntime &world ) noexcept
{
    return static_cast<SoundWorldState *>( world.sounds_slot().get() );
}

int sound_distance( const tripoint_bub_ms &source, const tripoint_bub_ms &sink )
{
    const int lower_z = std::min( source.z(), sink.z() );
    const int upper_z = std::max( source.z(), sink.z() );
    const int vertical_displacement = upper_z - lower_z;
    int vertical_attenuation = vertical_displacement;
    if( lower_z < 0 && vertical_displacement > 0 ) {
        // Apply a moderate bonus attenuation (5x) for the first level of vertical displacement.
        vertical_attenuation += 4;
        // At displacements greater than one, apply a large additional attenuation (100x) per level.
        const int underground_displacement = std::min( -lower_z, vertical_displacement );
        vertical_attenuation += ( underground_displacement - 1 ) * 20;
    }
    // Regardless of underground effects, scale the vertical distance by 5x.
    vertical_attenuation *= 5;
    return rl_dist( source.xy(), sink.xy() ) + vertical_attenuation;
}

std::string season_str( const season_type &season )
{
    switch( season ) {
        case season_type::SPRING:
            return "spring";
        case season_type::SUMMER:
            return "summer";
        case season_type::AUTUMN:
            return "autumn";
        case season_type::WINTER:
            return "winter";
        default:
            return "";
    }
}

} // namespace ccb::internal::sounds_split

using ccb::internal::sounds_split::centroid;
using ccb::internal::sounds_split::cluster_sounds;
using ccb::internal::sounds_split::ensure_sound_state;
using ccb::internal::sounds_split::find_sound_state;
using ccb::internal::sounds_split::monster_sound_event;
using ccb::internal::sounds_split::season_str;
using ccb::internal::sounds_split::sound_distance;
using ccb::internal::sounds_split::sound_event;
using ccb::internal::sounds_split::SoundWorldState;

static bool is_provocative( sounds::sound_t category )
{
    switch( category ) {
        case sounds::sound_t::background:
        case sounds::sound_t::weather:
        case sounds::sound_t::sensory:
        case sounds::sound_t::music:
        case sounds::sound_t::activity:
        case sounds::sound_t::destructive_activity:
        case sounds::sound_t::alarm:
        case sounds::sound_t::combat:
        case sounds::sound_t::movement:
            return false;
        case sounds::sound_t::speech:
        case sounds::sound_t::electronic_speech:
        case sounds::sound_t::alert:
        case sounds::sound_t::order:
            return true;
        case sounds::sound_t::LAST:
            break;
    }
    cata_fatal( "Invalid sound_t category" );
}

void sounds::ambient_sound( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p,
                            const int vol, const sound_t category, const std::string &description )
{
    sound( world, p, vol, category, description, true );
}

void sounds::sound( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p,
                    const int vol, const sound_t category, const std::string &description,
                    const bool ambient, const std::string &id, const std::string &variant )
{
    if( vol < 0 ) {
        // Bail out if no volume.
        debugmsg( "negative sound volume %d", vol );
        return;
    }
    // Description is not an optional parameter
    if( description.empty() ) {
        debugmsg( "Sound at %d:%d has no description!", p.x(), p.y() );
    }
    if( world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const season_type seas = season_of_year( rt, calendar::now( rt ) );
    const std::string seas_str = season_str( seas );
    const tripoint_abs_ms absolute = rt.current_map().get_abs( p );
    SoundWorldState &state = ensure_sound_state( rt );
    // Silent sounds are inaudible to monsters and would divide by zero in cluster_sounds.
    if( vol > 0 ) {
        state.recent_sounds.emplace_back( absolute, monster_sound_event{ vol, is_provocative( category ) } );
    }
    state.sounds_since_last_turn.emplace_back( absolute,
            sound_event{ vol, category, description, ambient,
                         false, id, variant, seas_str } );
}

void sounds::sound( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p,
                    const int vol, const sound_t category, const translation &description,
                    const bool ambient, const std::string &id, const std::string &variant )
{
    sounds::sound( world, p, vol, category, description.translated(), ambient, id, variant );
}

void sounds::add_footstep( const ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &p,
                           const int volume, int, monster *, const std::string &footstep )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const season_type seas = season_of_year( rt, calendar::now( rt ) );
    const std::string seas_str = season_str( seas );
    SoundWorldState &state = ensure_sound_state( rt );
    state.sounds_since_last_turn.emplace_back( rt.current_map().get_abs( p ), sound_event { volume,
            sound_t::movement, footstep, false, true, "", "", seas_str} );
}

template <typename C>
static void vector_quick_remove( std::vector<C> &source, int index )
{
    if( source.size() != 1 ) {
        // Swap the target and the last element of the vector.
        // This scrambles the vector, but makes removal O(1).
        std::iter_swap( source.begin() + index, source.end() - 1 );
    }
    source.pop_back();
}

namespace ccb::internal::sounds_split
{
std::vector<centroid> cluster_sounds(
    std::vector<std::pair<tripoint_bub_ms, monster_sound_event>>
    input_sounds, bool preview, const ccb::sim::WorldRuntime *world )
{
    // If there are too many monsters and too many noise sources (which can be monsters, go figure),
    // applying sound events to monsters can dominate processing time for the whole game,
    // so we cluster sounds and apply the centroids of the sounds to the monster AI
    // to fight the combinatorial explosion.
    std::vector<centroid> sound_clusters;
    if( input_sounds.empty() ) {
        return sound_clusters;
    }
    const int num_seed_clusters =
        std::max( std::min( input_sounds.size(), static_cast<size_t>( 10 ) ),
                  static_cast<size_t>( std::log( input_sounds.size() ) ) );
    const size_t stopping_point = input_sounds.size() - num_seed_clusters;
    const size_t max_map_distance = sound_distance( { point_bub_ms::zero, OVERMAP_DEPTH },
    { MAPSIZE_X, MAPSIZE_Y, OVERMAP_HEIGHT } );
    // Randomly choose cluster seeds.
    for( size_t i = input_sounds.size(); i > stopping_point; i-- ) {
        size_t index = preview ? rng_visual( 0, i - 1 ) : ccb::sim::random::range( world,  0, i - 1 );
        // The volume and cluster weight are the same for the first element.
        sound_clusters.push_back(
            // Assure the compiler that these int->float conversions are safe.
        {
            static_cast<float>( input_sounds[index].first.x() ), static_cast<float>( input_sounds[index].first.y() ),
            static_cast<float>( input_sounds[index].first.z() ),
            static_cast<float>( input_sounds[index].second.volume ), static_cast<float>( input_sounds[index].second.volume ),
            input_sounds[index].second.provocative
        } );
        vector_quick_remove( input_sounds, index );
    }
    for( const auto &sound_event_pair : input_sounds ) {
        auto found_centroid = sound_clusters.begin();
        float dist_factor = max_map_distance;
        const auto cluster_end = sound_clusters.end();
        for( auto centroid_iter = sound_clusters.begin(); centroid_iter != cluster_end;
             ++centroid_iter ) {
            // Scale the distance between the two by the max possible distance.
            tripoint_bub_ms centroid_pos { static_cast<int>( centroid_iter->x ), static_cast<int>( centroid_iter->y ), static_cast<int>( centroid_iter->z ) };
            const int dist = sound_distance( tripoint_bub_ms( sound_event_pair.first ), centroid_pos );
            const float dist_squared = static_cast<float>( dist ) * dist;
            if( dist_squared < dist_factor ) {
                found_centroid = centroid_iter;
                dist_factor = dist_squared;
            }
        }
        const float volume_sum = static_cast<float>( sound_event_pair.second.volume ) +
                                 found_centroid->weight;
        if( volume_sum <= 0.0f ) {
            // Both the sound and its nearest cluster are silent; averaging their
            // positions would divide by zero and corrupt the centroid.
            continue;
        }
        // Set the centroid location to the average of the two locations, weighted by volume.
        found_centroid->x = static_cast<float>( ( sound_event_pair.first.x() *
                                                sound_event_pair.second.volume ) +
                                                ( found_centroid->x * found_centroid->weight ) ) / volume_sum;
        found_centroid->y = static_cast<float>( ( sound_event_pair.first.y() *
                                                sound_event_pair.second.volume ) +
                                                ( found_centroid->y * found_centroid->weight ) ) / volume_sum;
        found_centroid->z = static_cast<float>( ( sound_event_pair.first.z() *
                                                sound_event_pair.second.volume ) +
                                                ( found_centroid->z * found_centroid->weight ) ) / volume_sum;
        // Set the centroid volume to the larger of the volumes.
        found_centroid->volume = std::max( found_centroid->volume,
                                           static_cast<float>( sound_event_pair.second.volume ) );
        // Set the centroid weight to the sum of the weights.
        found_centroid->weight = volume_sum;
        // Set and keep provocative if any sound in the centroid is provocative
        found_centroid->provocative |= sound_event_pair.second.provocative;
    }
    return sound_clusters;
}
} // namespace ccb::internal::sounds_split

static int get_signal_for_hordes( const centroid &centr, const ccb::sim::WorldRuntime &rt )
{
    //Volume in tiles. Signal for hordes in submaps
    //modify vol using weather vol.Weather can reduce monster hearing
    const int sound_attn = rt.weather() != nullptr ? rt.weather()->weather_id->sound_attn : 0;
    const int vol = centr.volume - sound_attn;
    const int min_vol_cap = 60; //Hordes can't hear volume lower than this
    const int underground_div = 2; //Coefficient for volume reduction underground
    const int hordes_sig_div = SEEX; //Divider coefficient for hordes
    const int min_sig_cap = 8; //Signal for hordes can't be lower that this if it pass min_vol_cap
    const int max_sig_cap = 180; //Signal for hordes can't be higher that this
    //Lower the level - lower the sound
    int vol_hordes = ( ( centr.z < 0 ) ? vol / ( underground_div * std::abs( centr.z ) ) : vol );
    if( vol_hordes > min_vol_cap ) {
        //Calculating horde hearing signal
        int sig_power = std::ceil( static_cast<float>( vol_hordes ) / hordes_sig_div );
        //Capping minimum horde hearing signal
        sig_power = std::max( sig_power, min_sig_cap );
        //Capping extremely high signal to hordes
        sig_power = std::min( sig_power, max_sig_cap );
        add_msg_debug( debugmode::DF_SOUND, "vol %d  vol_hordes %d sig_power %d ", vol, vol_hordes,
                       sig_power );
        return sig_power;
    }
    return 0;
}

static void deliver_sound( const centroid &cluster, const tripoint_abs_ms &source,
                           const ccb::sim::WorldRuntime &rt, map &primary,
                           const std::vector<std::reference_wrapper<map>> &views,
                           const map_simulation_regions *regions )
{
    const ccb::sim::WorldRuntime *const world = primary.world() != nullptr ? primary.world() : &rt;
    const int sound_attn = ( world->weather() != nullptr ) ? world->weather()->weather_id->sound_attn :
                           0;
    const int vol = cluster.volume - sound_attn;
    if( const int signal = get_signal_for_hordes( cluster, *world ); signal > 0 &&
        world->overmaps() != nullptr ) {
        world->overmaps()->signal_hordes( project_to<coords::sm>( source ), signal );
    }
    const tripoint_bub_ms primary_source = primary.get_bub( source );
    const auto *const mp_hooks = world->mp_hooks();
    if( world->creatures() != nullptr ) {
        for( monster &critter : world->creatures()->all_monsters() ) {
            const int dist = sound_distance( primary_source, critter.pos_bub( primary ) );
            if( vol * 2 <= dist ) {
                continue;
            }
            const tripoint_abs_sm critter_sm = critter.pos_abs_sm();
            map &terrain = ( regions && mp_hooks != nullptr ) ?
                           mp_hooks->map_for_sm( *world, primary,
                                                 ccb::protocol::world_coord{ critter_sm.x(), critter_sm.y(), critter_sm.z() } ) :
                           primary;
            std::optional<swap_map> context;
            if( &terrain != &primary ) {
                context.emplace( terrain );
            }
            critter.hear_sound( terrain.get_bub( source ), vol, dist, cluster.provocative );
        }
    }
    for( const auto &entry : views ) {
        map &terrain = entry.get();
        const tripoint_bub_ms local_source = terrain.get_bub( source );
        std::optional<swap_map> context;
        if( &terrain != &primary ) {
            context.emplace( terrain );
        }
        for( const trap *trapType : trap::get_sound_triggered_traps() ) {
            // Triggering can remove a trap and edit the shared tile index.
            const auto locations = ccb::domains::maps::trap_locations( terrain,  trapType->id );
            for( const tripoint_bub_ms &tp : locations ) {
                const int dist = sound_distance( local_source, tp );
                if( vol * 2 <= dist || ( regions && !regions->owns( terrain,
                                         project_to<coords::sm>( terrain.get_abs( tp ) ) ) ) ) {
                    continue;
                }
                const trap &tr = terrain.tr_at( tp );
                if( tr.loadid == trapType->loadid && tr.triggered_by_sound( vol, dist ) ) {
                    tr.trigger( terrain, tp );
                }
            }
        }
    }
}

void sounds::process_sounds( const ccb::sim::WorldRuntime &rt )
{
    if( rt.active_map_context() == nullptr ) {
        return;
    }
    SoundWorldState *const state = find_sound_state( rt );
    if( state == nullptr || state->recent_sounds.empty() ) {
        return;
    }
    map &primary = rt.current_map();
    const auto *const mp_hooks = rt.mp_hooks();
    const std::vector<std::reference_wrapper<map>> views =
        mp_hooks != nullptr ? mp_hooks->active_maps( rt, primary ) :
        std::vector<std::reference_wrapper<map>>{ std::ref( primary ) };
    const auto process_with_regions = [&]( const map_simulation_regions * const regions ) {
        for( const auto &entry : views ) {
            const map &terrain = entry.get();
            std::vector<std::pair<tripoint_bub_ms, monster_sound_event>> local;
            if( regions == nullptr ) {
                local.reserve( state->recent_sounds.size() );
            }
            for( const auto &[position, sound] : state->recent_sounds ) {
                const tripoint_abs_sm pos_sm = project_to<coords::sm>( position );
                if( regions == nullptr || ( mp_hooks != nullptr &&
                                          &mp_hooks->map_for_sm( rt, primary,
                                                                 ccb::protocol::world_coord{ pos_sm.x(), pos_sm.y(), pos_sm.z() } ) ==
                                          &terrain ) ) {
                    local.emplace_back( terrain.get_bub( position ), sound );
                }
            }
            // Clustering is local to one coordinate frame. A distant event cannot
            // pull a cluster centroid away from its own region.
            const ccb::sim::WorldRuntime *const cluster_world =
                terrain.world() != nullptr ? terrain.world() : &rt;
            for( const centroid &cluster : cluster_sounds( std::move( local ), false, cluster_world ) ) {
                const tripoint_bub_ms pos( cluster.x, cluster.y, cluster.z );
                deliver_sound( cluster, terrain.get_abs( pos ), rt, primary, views, regions );
            }
        }
    };
    if( mp_hooks != nullptr && mp_hooks->has_regions( rt ) ) {
        mp_hooks->with_simulation_regions( rt, primary, process_with_regions );
    } else {
        process_with_regions( nullptr );
    }
    state->recent_sounds.clear();
}

#if !defined(SDL_SOUND)

namespace
{
std::unordered_map<std::string, sfx::playlist_definition> disabled_playlists;
}

std::optional<sfx::playlist_definition> sfx::playlist_registry_get(
    const std::string_view id )
{
    const auto found = disabled_playlists.find( std::string( id ) );
    return found == disabled_playlists.end() ? std::nullopt :
           std::optional<playlist_definition>( found->second );
}

void sfx::playlist_registry_set( const playlist_definition &value )
{
    disabled_playlists[value.id] = value;
}

void sfx::playlist_registry_erase( const std::string_view id )
{
    disabled_playlists.erase( std::string( id ) );
}

/** Dummy implementations for builds without sound */
/*@{*/
void sfx::play_sound_file( std::string_view, int, bool ) { }
void sfx::load_sound_effects( const JsonObject & ) { }
void sfx::load_sound_effect_preload( const JsonObject & ) { }
void sfx::load_playlist( const JsonObject & ) { }
void sfx::register_sound_effect( const sound_effect_key &, int,
                                 const std::vector<std::string> & ) { }
void sfx::register_sound_effect_preload( const sound_effect_key & ) { }
void sfx::erase_sound_effect( const sound_effect_key & ) { }
void sfx::erase_sound_effect_preload( const sound_effect_key & ) { }
void sfx::play_variant_sound( const ccb::sim::WorldRuntime *, std::string_view, std::string_view, int,
                              units::angle, double, double ) { }
void sfx::play_variant_sound( const ccb::sim::WorldRuntime *, std::string_view, std::string_view,
                              int ) { }
void sfx::play_ambient_variant_sound( const ccb::sim::WorldRuntime *, std::string_view,
                                      std::string_view, int, channel, int, double, int ) { }
void sfx::play_activity_sound( const ccb::sim::WorldRuntime *, std::string_view, std::string_view,
                               int ) { }
void sfx::play_activity_sound( const ccb::sim::WorldRuntime *, std::string_view, std::string_view,
                               std::string_view, int ) { }
void sfx::end_activity_sounds( const ccb::sim::WorldRuntime * ) { }
void sfx::generate_gun_sound( const ccb::sim::WorldRuntime *, const Character &, const item &, int,
                              int, std::chrono::steady_clock::time_point ) { }
void sfx::generate_melee_sound( const ccb::sim::WorldRuntime *, const item &,
                                const tripoint_bub_ms &, const tripoint_bub_ms &,
                                bool, bool, std::string_view ) { }
void sfx::do_hearing_loss( int, const ccb::sim::WorldRuntime * ) { }
void sfx::remove_hearing_loss( const ccb::sim::WorldRuntime * ) { }
void sfx::do_projectile_hit( const Creature & ) { }
void sfx::do_footstep( const Character & ) { }
void sfx::do_danger_music( const ccb::sim::WorldRuntime * ) { }
void sfx::do_vehicle_engine_sfx( const ccb::sim::WorldRuntime * ) { }
void sfx::do_vehicle_exterior_engine_sfx( const ccb::sim::WorldRuntime * ) { }
void sfx::do_ambient( const ccb::sim::WorldRuntime * ) { }
void sfx::fade_audio_group( group, int ) { }
void sfx::fade_audio_channel( channel, int ) { }
bool sfx::is_channel_playing( channel )
{
    return false;
}
int sfx::set_channel_volume( channel, int )
{
    return 0;
}
bool sfx::has_variant_sound( const ccb::sim::WorldRuntime *, std::string_view, std::string_view )
{
    return false;
}
bool sfx::has_exact_variant_sound( const ccb::sim::WorldRuntime *, std::string_view,
                                   std::string_view )
{
    return false;
}
void sfx::stop_sound_effect_fade( channel, int ) { }
void sfx::stop_sound_effect_timed( channel, int ) { }
void sfx::do_player_death_hurt( const Character &, bool ) { }
void sfx::do_low_stamina_sfx( const ccb::sim::WorldRuntime * ) { }
void sfx::do_obstacle( const ccb::sim::WorldRuntime *, std::string_view ) { }
void sfx::play_variant_sound( std::string_view, std::string_view, std::string_view,
                              const std::optional<bool> &, const std::optional<bool> &, int ) { }
/*@}*/

#endif // !defined(SDL_SOUND)

/** Functions from sfx that do not use the SDL_mixer API at all. They can be used in builds
  * without sound support. */
/*@{*/
int sfx::get_heard_volume( const ccb::sim::WorldRuntime *const world,
                           const tripoint_bub_ms &source )
{
    if( world == nullptr ) {
        return 0;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    int distance = sound_distance( rt.player().pos_bub(), source );
    // fract = -100 / 24
    const float fract = -4.166666f;
    int heard_volume = fract * distance - 1 + 100;
    if( heard_volume <= 0 ) {
        heard_volume = 0;
    }
    heard_volume *= get_sfx_volume_multiplier( &rt );
    return heard_volume;
}


units::angle sfx::get_heard_angle( const ccb::sim::WorldRuntime *const world,
                                   const tripoint_bub_ms &source )
{
    if( world == nullptr ) {
        return 0_degrees;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    units::angle angle = coord_to_angle( rt.player().pos_bub(), source ) + 90_degrees;
    //add_msg(m_warning, "angle: %i", angle);
    return angle;
}
/*@}*/
