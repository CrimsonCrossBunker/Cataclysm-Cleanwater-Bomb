#include "domains/npc/npc_perception_cache.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <string_view>

#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_types.h"
#include "domains/map/submap.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::npcs
{
namespace
{

std::uint64_t mix_u64( std::uint64_t seed, std::uint64_t value ) noexcept
{
    value += 0x9e3779b97f4a7c15ULL;
    value = ( value ^ ( value >> 30 ) ) * 0xbf58476d1ce4e5b9ULL;
    value = ( value ^ ( value >> 27 ) ) * 0x94d049bb133111ebULL;
    value ^= ( value >> 31 );
    seed ^= value + 0x9e3779b97f4a7c15ULL + ( seed << 6 ) + ( seed >> 2 );
    return seed;
}

std::uint64_t mix_str( std::uint64_t seed, const std::string_view text ) noexcept
{
    seed = mix_u64( seed, static_cast<std::uint64_t>( text.size() ) );
    for( std::size_t i = 0; i < text.size(); i += 8 ) {
        std::uint64_t chunk = 0;
        const std::size_t n = std::min<std::size_t>( 8, text.size() - i );
        std::memcpy( &chunk, text.data() + i, n );
        seed = mix_u64( seed, chunk );
    }
    return seed;
}

NpcSnapshotEntry capture_npc_entry(
    const npc &guy, const shared_ptr_fast<npc> &guy_ptr, const map &here )
{
    NpcSnapshotEntry entry;
    entry.guy = const_cast<npc *>( &guy );
    entry.shared = shared_ptr_fast<Creature>( guy_ptr );
    entry.pos_bub = guy.pos_bub( here );
    entry.pos_abs = guy.pos_abs();
    entry.fac_id = guy.get_fac_id();
    entry.id = guy.getID();
    entry.leader_id = guy.follower_leader_id();
    entry.attitude = static_cast<int>( guy.get_attitude() );
    entry.mission = static_cast<int>( guy.mission );
    entry.dead_state = guy.is_dead_state();
    entry.hit_by_player = guy.hit_by_player;
    entry.is_enemy = guy.is_enemy();
    entry.guaranteed_hostile = guy.guaranteed_hostile();
    entry.has_companion_mission = guy.has_companion_mission();
    entry.is_invisible = ccb::domains::character::is_invisible( guy );
    entry.faction_api_version = guy.identity().faction_api_version;
    entry.rescue_patient = guy.autonomy.rescue_patient;
    return entry;
}

std::uint64_t compute_single_npc_entry_hash(
    const tripoint_abs_ms &pos_abs, const faction_id &fac_id,
    const std::int64_t id_val, const std::int64_t leader_val,
    const int attitude, const int mission, const bool dead_state,
    const bool hit_by_player, const bool is_enemy, const bool guaranteed_hostile,
    const bool has_companion_mission, const bool is_invisible,
    const int faction_api_version ) noexcept
{
    std::uint64_t h = mix_u64( 0x243f6a8885a308d3ULL, static_cast<std::uint64_t>( id_val ) );
    h = mix_u64( h, static_cast<std::uint64_t>( pos_abs.x() ) );
    h = mix_u64( h, static_cast<std::uint64_t>( pos_abs.y() ) );
    h = mix_u64( h, static_cast<std::uint64_t>( pos_abs.z() ) );
    h = mix_str( h, fac_id.str() );
    h = mix_u64( h, static_cast<std::uint64_t>( leader_val ) );
    h = mix_u64( h, static_cast<std::uint64_t>( attitude ) );
    h = mix_u64( h, static_cast<std::uint64_t>( mission ) );
    const std::uint64_t flags =
        ( dead_state ? 1ULL : 0ULL ) | ( hit_by_player ? 2ULL : 0ULL ) |
        ( is_enemy ? 4ULL : 0ULL ) | ( guaranteed_hostile ? 8ULL : 0ULL ) |
        ( has_companion_mission ? 16ULL : 0ULL ) | ( is_invisible ? 32ULL : 0ULL );
    h = mix_u64( h, flags );
    return mix_u64( h, static_cast<std::uint64_t>( faction_api_version ) );
}

std::uint64_t compute_npc_entry_hash( const NpcSnapshotEntry &e ) noexcept
{
    return compute_single_npc_entry_hash(
               e.pos_abs, e.fac_id, e.id.get_value(), e.leader_id.get_value(),
               e.attitude, e.mission, e.dead_state, e.hit_by_player, e.is_enemy,
               e.guaranteed_hostile, e.has_companion_mission, e.is_invisible,
               e.faction_api_version );
}

int spatial_cell_for_pos( const tripoint_bub_ms &pos ) noexcept
{
    const int cx = pos.x() / SEEX;
    const int cy = pos.y() / SEEY;
    if( cx < 0 || cx >= NpcTurnPerceptionCache::kSpatialGridDim ||
        cy < 0 || cy >= NpcTurnPerceptionCache::kSpatialGridDim ) {
        return -1;
    }
    return cy * NpcTurnPerceptionCache::kSpatialGridDim + cx;
}

void move_index_between_buckets(
    std::array<std::vector<std::uint32_t>, NpcTurnPerceptionCache::kSpatialCellCount> &buckets,
    std::vector<std::uint32_t> &overflow,
    const std::uint32_t idx, const int old_cell, const int new_cell )
{
    if( old_cell == new_cell ) {
        return;
    }
    std::vector<std::uint32_t> &src = old_cell >= 0 ? buckets[old_cell] : overflow;
    const auto it = std::find( src.begin(), src.end(), idx );
    if( it != src.end() ) {
        *it = src.back();
        src.pop_back();
    }
    std::vector<std::uint32_t> &dst = new_cell >= 0 ? buckets[new_cell] : overflow;
    dst.push_back( idx );
}

void query_spatial_buckets(
    const std::array<std::vector<std::uint32_t>, NpcTurnPerceptionCache::kSpatialCellCount> &buckets,
    const std::vector<std::uint32_t> &overflow,
    const tripoint_bub_ms &pos, const int radius, std::vector<std::uint32_t> &out )
{
    out.clear();
    const int x0 = std::clamp( ( pos.x() - radius ) / SEEX, 0,
                               NpcTurnPerceptionCache::kSpatialGridDim - 1 );
    const int x1 = std::clamp( ( pos.x() + radius ) / SEEX, 0,
                               NpcTurnPerceptionCache::kSpatialGridDim - 1 );
    const int y0 = std::clamp( ( pos.y() - radius ) / SEEY, 0,
                               NpcTurnPerceptionCache::kSpatialGridDim - 1 );
    const int y1 = std::clamp( ( pos.y() + radius ) / SEEY, 0,
                               NpcTurnPerceptionCache::kSpatialGridDim - 1 );
    for( int cy = y0; cy <= y1; ++cy ) {
        const int row = cy * NpcTurnPerceptionCache::kSpatialGridDim;
        for( int cx = x0; cx <= x1; ++cx ) {
            const auto &cell = buckets[row + cx];
            out.insert( out.end(), cell.begin(), cell.end() );
        }
    }
    if( !overflow.empty() ) {
        out.insert( out.end(), overflow.begin(), overflow.end() );
    }
    std::sort( out.begin(), out.end() );
}

NpcTurnPerceptionCache *ensure_cache( const ccb::sim::WorldRuntime &wr )
{
    return wr.get_or_init_cache_ptr<NpcTurnPerceptionCache>(
               ccb::sim::WorldDomainSlot::npc_perception_cache,
    []() {
        return std::make_unique<NpcTurnPerceptionCache>();
    } );
}

void rebuild_npc_snapshot(
    NpcTurnPerceptionCache &cache, const ccb::sim::WorldRuntime &wr, const map &here )
{
    const creature_tracker *const creatures = wr.creatures();
    cache.live_npcs.clear();
    cache.npc_index_by_ptr.clear();
    for( auto &bucket : cache.npc_spatial_buckets ) {
        bucket.clear();
    }
    cache.npc_overflow_bucket.clear();
    cache.npc_roster_xor_sum = 0;
    cache.any_rescue_active = false;
    if( creatures != nullptr ) {
        cache.live_npcs.reserve( creatures->active_npc.size() );
        cache.npc_index_by_ptr.reserve( creatures->active_npc.size() );
        for( const shared_ptr_fast<npc> &guy_ptr : creatures->active_npc ) {
            if( !guy_ptr || guy_ptr->is_dead() ) {
                continue;
            }
            const std::size_t idx = cache.live_npcs.size();
            NpcSnapshotEntry entry = capture_npc_entry( *guy_ptr, guy_ptr, here );
            entry.entry_hash = compute_npc_entry_hash( entry );
            entry.spatial_cell = spatial_cell_for_pos( entry.pos_bub );
            cache.npc_roster_xor_sum ^= entry.entry_hash;
            if( entry.spatial_cell >= 0 ) {
                cache.npc_spatial_buckets[entry.spatial_cell].push_back(
                    static_cast<std::uint32_t>( idx ) );
            } else {
                cache.npc_overflow_bucket.push_back( static_cast<std::uint32_t>( idx ) );
            }
            cache.any_rescue_active |= entry.rescue_patient.has_value();
            cache.npc_index_by_ptr.emplace( entry.guy, idx );
            cache.live_npcs.emplace_back( std::move( entry ) );
        }
        cache.captured_npc_revision = creatures->npc_revision();
    } else {
        cache.captured_npc_revision = 0;
    }
    cache.npc_roster_hash = mix_u64( cache.live_npcs.size(), cache.npc_roster_xor_sum );
}

void rebuild_monster_snapshot(
    NpcTurnPerceptionCache &cache, const ccb::sim::WorldRuntime &wr, const map &here )
{
    const creature_tracker *const creatures = wr.creatures();
    cache.live_monsters.clear();
    for( auto &bucket : cache.monster_spatial_buckets ) {
        bucket.clear();
    }
    cache.monster_overflow_bucket.clear();
    if( creatures != nullptr ) {
        const auto &monsters = creatures->get_monsters_list();
        cache.live_monsters.reserve( monsters.size() );
        for( const shared_ptr_fast<monster> &mon_ptr : monsters ) {
            if( !mon_ptr || mon_ptr->is_dead() ) {
                continue;
            }
            const std::uint32_t idx = static_cast<std::uint32_t>( cache.live_monsters.size() );
            MonsterSnapshotEntry entry;
            entry.critter = mon_ptr.get();
            entry.shared = shared_ptr_fast<Creature>( mon_ptr );
            entry.pos_bub = mon_ptr->pos_bub( here );
            const int cell = spatial_cell_for_pos( entry.pos_bub );
            if( cell >= 0 ) {
                cache.monster_spatial_buckets[cell].push_back( idx );
            } else {
                cache.monster_overflow_bucket.push_back( idx );
            }
            cache.live_monsters.emplace_back( std::move( entry ) );
        }
        cache.captured_monster_revision = creatures->monster_revision();
    } else {
        cache.captured_monster_revision = 0;
    }
}

} // namespace

void NpcTurnPerceptionCache::begin_turn_scope(
    const ccb::sim::WorldRuntime &wr, const map &here )
{
    turn_scope_active = true;
    npc_turn_may_mutate_world = false;
    ++turn_generation;
    active_map = &here;
    map_abs_sub = here.get_abs_sub();
    player_ptr = wr.primary_character();
    player_base_vision_threshold.reset();
    player_has_true_seeing.reset();
    player_is_invisible.reset();
    faction_relations_hash = compute_faction_relations_hash( wr );
    has_active_explosives = map_has_active_special( here, special_item_type::explosive );
    has_revivable_corpses = map_has_active_special( here, special_item_type::corpse );
    rebuild_npc_snapshot( *this, wr, here );
    rebuild_monster_snapshot( *this, wr, here );
}

void NpcTurnPerceptionCache::end_turn_scope() noexcept
{
    turn_scope_active = false;
    active_map = nullptr;
}

void NpcTurnPerceptionCache::refresh_if_needed(
    const ccb::sim::WorldRuntime &wr, const map &here )
{
    if( !turn_scope_active ) {
        return;
    }
    npc_turn_may_mutate_world = false;
    const creature_tracker *const creatures = wr.creatures();
    const std::uint64_t npc_rev = creatures != nullptr ? creatures->npc_revision() : 0;
    const std::uint64_t mon_rev = creatures != nullptr ? creatures->monster_revision() : 0;
    const bool map_changed = active_map != &here || map_abs_sub != here.get_abs_sub();
    if( map_changed ) {
        active_map = &here;
        map_abs_sub = here.get_abs_sub();
        has_active_explosives = map_has_active_special( here, special_item_type::explosive );
        has_revivable_corpses = map_has_active_special( here, special_item_type::corpse );
    }
    if( map_changed || npc_rev != captured_npc_revision ) {
        rebuild_npc_snapshot( *this, wr, here );
    }
    if( map_changed || mon_rev != captured_monster_revision ) {
        rebuild_monster_snapshot( *this, wr, here );
    }
}

void NpcTurnPerceptionCache::post_npc_turn_sync(
    const ccb::sim::WorldRuntime &wr, const map &here, npc &guy, const bool world_mut_possible )
{
    if( !turn_scope_active ) {
        return;
    }

    const creature_tracker *const creatures = wr.creatures();
    const std::uint64_t npc_rev = creatures != nullptr ? creatures->npc_revision() : 0;
    const std::uint64_t mon_rev = creatures != nullptr ? creatures->monster_revision() : 0;
    const bool map_or_rev_changed =
        npc_rev != captured_npc_revision || active_map != &here || map_abs_sub != here.get_abs_sub() ||
        world_mut_possible || npc_turn_may_mutate_world || guy.is_dead();
    bool roster_changed = false;
    if( map_or_rev_changed ) {
        active_map = &here;
        map_abs_sub = here.get_abs_sub();
        rebuild_npc_snapshot( *this, wr, here );
    } else if( NpcSnapshotEntry *const entry = find_npc( &guy ) ) {
        const tripoint_abs_ms new_abs = guy.pos_abs();
        const faction_id new_fac = guy.get_fac_id();
        const character_id new_leader = guy.follower_leader_id();
        const int new_att = static_cast<int>( guy.get_attitude() );
        const int new_mission = static_cast<int>( guy.mission );
        const bool new_dead = guy.is_dead_state();
        const bool new_hit = guy.hit_by_player;
        const bool new_enemy = guy.is_enemy();
        const bool new_gh = guy.guaranteed_hostile();
        const bool new_comp = guy.has_companion_mission();
        const bool new_invis = ccb::domains::character::is_invisible( guy );
        const int new_fac_ver = guy.identity().faction_api_version;
        const std::optional<character_id> new_rescue = guy.autonomy.rescue_patient;

        roster_changed =
            entry->pos_abs != new_abs || entry->fac_id != new_fac ||
            entry->leader_id != new_leader || entry->attitude != new_att ||
            entry->mission != new_mission || entry->dead_state != new_dead ||
            entry->hit_by_player != new_hit || entry->is_enemy != new_enemy ||
            entry->guaranteed_hostile != new_gh || entry->has_companion_mission != new_comp ||
            entry->is_invisible != new_invis ||
            entry->faction_api_version != new_fac_ver;
        const bool rescue_changed = entry->rescue_patient != new_rescue;

        entry->pos_bub = guy.pos_bub( here );
        entry->pos_abs = new_abs;
        entry->fac_id = new_fac;
        entry->leader_id = new_leader;
        entry->attitude = new_att;
        entry->mission = new_mission;
        entry->dead_state = new_dead;
        entry->hit_by_player = new_hit;
        entry->is_enemy = new_enemy;
        entry->guaranteed_hostile = new_gh;
        entry->has_companion_mission = new_comp;
        entry->is_invisible = new_invis;
        entry->faction_api_version = new_fac_ver;
        entry->rescue_patient = new_rescue;

        if( rescue_changed ) {
            if( new_rescue.has_value() ) {
                any_rescue_active = true;
            } else if( any_rescue_active ) {
                any_rescue_active = std::any_of( live_npcs.begin(), live_npcs.end(),
                []( const NpcSnapshotEntry & it ) {
                    return it.rescue_patient.has_value();
                } );
            }
        }
        if( roster_changed ) {
            entry->clear_perception_memos();
            const std::uint64_t new_hash = compute_npc_entry_hash( *entry );
            npc_roster_xor_sum ^= entry->entry_hash ^ new_hash;
            entry->entry_hash = new_hash;
            npc_roster_hash = mix_u64( live_npcs.size(), npc_roster_xor_sum );
            const int new_cell = spatial_cell_for_pos( entry->pos_bub );
            if( new_cell != entry->spatial_cell ) {
                const auto idx_it = npc_index_by_ptr.find( &guy );
                if( idx_it != npc_index_by_ptr.end() ) {
                    move_index_between_buckets(
                        npc_spatial_buckets, npc_overflow_bucket,
                        static_cast<std::uint32_t>( idx_it->second ),
                        entry->spatial_cell, new_cell );
                }
                entry->spatial_cell = new_cell;
            }
        } else {
            // Clear turn-local stat threshold memo after this NPC finishes its own turn.
            entry->base_vision_threshold.reset();
        }
    }
    const bool mon_changed = mon_rev != captured_monster_revision;
    if( mon_changed ) {
        rebuild_monster_snapshot( *this, wr, here );
    }
    const bool need_world_rehash = world_mut_possible || npc_turn_may_mutate_world ||
                                   roster_changed || map_or_rev_changed || mon_changed;
    npc_turn_may_mutate_world = false;
    if( need_world_rehash ) {
        faction_relations_hash = compute_faction_relations_hash( wr );
    }
    if( here.get_submaps_with_active_items().empty() ) {
        has_active_explosives = false;
        has_revivable_corpses = false;
    } else if( need_world_rehash ) {
        has_active_explosives = map_has_active_special( here, special_item_type::explosive );
        has_revivable_corpses = map_has_active_special( here, special_item_type::corpse );
    }
}

void NpcTurnPerceptionCache::invalidate_character( const Character *const ch ) noexcept
{
    if( !turn_scope_active || ch == nullptr ) {
        return;
    }
    if( ch == player_ptr ) {
        player_base_vision_threshold.reset();
        player_has_true_seeing.reset();
        player_is_invisible.reset();
        for( NpcSnapshotEntry &entry : live_npcs ) {
            entry.sees_player.reset();
        }
        return;
    }
    if( NpcSnapshotEntry *const entry = find_npc( ch->as_npc() ) ) {
        entry->clear_perception_memos();
    }
}

NpcSnapshotEntry *NpcTurnPerceptionCache::find_npc( const npc *const guy ) noexcept
{
    if( guy == nullptr ) {
        return nullptr;
    }
    const auto iter = npc_index_by_ptr.find( guy );
    if( iter == npc_index_by_ptr.end() || iter->second >= live_npcs.size() ) {
        return nullptr;
    }
    return &live_npcs[iter->second];
}

const NpcSnapshotEntry *NpcTurnPerceptionCache::find_npc( const npc *const guy ) const noexcept
{
    if( guy == nullptr ) {
        return nullptr;
    }
    const auto iter = npc_index_by_ptr.find( guy );
    if( iter == npc_index_by_ptr.end() || iter->second >= live_npcs.size() ) {
        return nullptr;
    }
    return &live_npcs[iter->second];
}

NpcTurnPerceptionScope::NpcTurnPerceptionScope(
    const ccb::sim::WorldRuntime &wr, const map &here )
    : cache_( ensure_cache( wr ) ), primary_map_( &here )
{
    if( cache_ != nullptr && !cache_->turn_scope_active ) {
        cache_->begin_turn_scope( wr, here );
        owns_scope_ = true;
    }
}

NpcTurnPerceptionScope::~NpcTurnPerceptionScope()
{
    if( owns_scope_ && cache_ != nullptr ) {
        cache_->end_turn_scope();
    }
}

void NpcTurnPerceptionScope::sync_after_npc_turn(
    const ccb::sim::WorldRuntime &wr, const map &here, npc &guy, const bool world_mut_possible )
{
    if( cache_ == nullptr ) {
        return;
    }
    if( &here == primary_map_ ) {
        cache_->post_npc_turn_sync( wr, here, guy, world_mut_possible );
    } else {
        cache_->mark_world_mutation_possible();
        cache_->invalidate_character( &guy );
    }
}

NpcTurnPerceptionCache *get_active_npc_perception_cache(
    const ccb::sim::WorldRuntime *const wr ) noexcept
{
    if( wr == nullptr ) {
        return nullptr;
    }
    NpcTurnPerceptionCache *const cache = ensure_cache( *wr );
    return cache != nullptr && cache->turn_scope_active ? cache : nullptr;
}

std::uint64_t compute_faction_relations_hash( const ccb::sim::WorldRuntime &wr )
{
    const faction_manager *const fm = wr.factions();
    if( fm == nullptr ) {
        return 0;
    }
    std::uint64_t h = mix_u64( 0x517cc1b727220a95ULL, fm->all().size() );
    for( const auto &[fac_id, fac] : fm->all() ) {
        h = mix_str( h, fac_id.str() );
        h = mix_u64( h, static_cast<std::uint64_t>( fac.likes_u ) );
        h = mix_u64( h, static_cast<std::uint64_t>( fac.respects_u ) );
        h = mix_u64( h, static_cast<std::uint64_t>( fac.trusts_u ) );
        h = mix_u64( h, fac.relations.size() );
        for( const auto &[target, bits] : fac.relations ) {
            h = mix_str( h, target );
            h = mix_u64( h, static_cast<std::uint64_t>( bits.to_ullong() ) );
        }
    }
    return h;
}

void NpcTurnPerceptionCache::query_npc_candidates(
    const tripoint_bub_ms &pos, const int radius, std::vector<std::uint32_t> &out ) const
{
    query_spatial_buckets( npc_spatial_buckets, npc_overflow_bucket, pos, radius, out );
}

void NpcTurnPerceptionCache::query_monster_candidates(
    const tripoint_bub_ms &pos, const int radius, std::vector<std::uint32_t> &out ) const
{
    query_spatial_buckets( monster_spatial_buckets, monster_overflow_bucket, pos, radius, out );
}

std::uint64_t compute_npc_roster_hash( const ccb::sim::WorldRuntime &wr )
{
    const creature_tracker *const creatures = wr.creatures();
    if( creatures == nullptr ) {
        return 0;
    }
    std::uint64_t xor_sum = 0;
    std::size_t count = 0;
    for( const shared_ptr_fast<npc> &guy_ptr : creatures->active_npc ) {
        if( !guy_ptr || guy_ptr->is_dead() ) {
            continue;
        }
        const npc &guy = *guy_ptr;
        xor_sum ^= compute_single_npc_entry_hash(
                       guy.pos_abs(), guy.get_fac_id(),
                       guy.getID().get_value(), guy.follower_leader_id().get_value(),
                       static_cast<int>( guy.get_attitude() ),
                       static_cast<int>( guy.mission ), guy.is_dead_state(),
                       guy.hit_by_player, guy.is_enemy(), guy.guaranteed_hostile(),
                       guy.has_companion_mission(),
                       ccb::domains::character::is_invisible( guy ),
                       guy.identity().faction_api_version );
        ++count;
    }
    return mix_u64( count, xor_sum );
}

bool map_has_active_special( const map &here, const special_item_type type )
{
    const auto &active_submaps = here.get_submaps_with_active_items();
    if( active_submaps.empty() ) {
        return false;
    }
    const point_abs_sm base = here.get_abs_sub().xy();
    for( const tripoint_abs_sm &abs_sm : active_submaps ) {
        const tripoint_rel_sm rel( abs_sm.xy() - base, abs_sm.z() );
        const submap *const sm = here.grid_view().submap_at_grid( rel.x(), rel.y(), rel.z() );
        if( sm != nullptr && sm->active_items.has_special( type ) ) {
            return true;
        }
    }
    return false;
}

bool any_fire_fields_near( const map &here, const tripoint_bub_ms &pos, const int radius ) noexcept
{
    const int mapsize = here.grid_view().mapsize();
    if( mapsize <= 0 ) {
        return false;
    }
    const int max_tile_x = mapsize * SEEX - 1;
    const int max_tile_y = mapsize * SEEY - 1;
    const int min_x = std::clamp( pos.x() - radius, 0, max_tile_x ) / SEEX;
    const int max_x = std::clamp( pos.x() + radius, 0, max_tile_x ) / SEEX;
    const int min_y = std::clamp( pos.y() - radius, 0, max_tile_y ) / SEEY;
    const int max_y = std::clamp( pos.y() + radius, 0, max_tile_y ) / SEEY;
    for( int gx = min_x; gx <= max_x; ++gx ) {
        for( int gy = min_y; gy <= max_y; ++gy ) {
            const submap *const sm = here.grid_view().submap_at_grid( gx, gy, pos.z() );
            if( sm != nullptr && sm->field_count > 0 ) {
                return true;
            }
        }
    }
    return false;
}

bool cached_npc_sees_player(
    const npc &who, const map &here, const Character &player_character )
{
    const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : here.world();
    NpcTurnPerceptionCache *const pc = get_active_npc_perception_cache( rt );
    if( pc != nullptr && pc->active_map == &here ) {
        if( NpcSnapshotEntry *const entry = pc->find_npc( &who ) ) {
            const tripoint_bub_ms from = who.pos_bub( here );
            const tripoint_bub_ms ppos = player_character.pos_bub( here );
            const std::uint64_t lrev = here.cache_state().lightmap_revision_;
            const std::uint64_t skew_clear = here.cache_state().skew_vision_cache.clear_count();
            if( entry->sees_player.has_value() &&
                entry->sees_player_from == from &&
                entry->sees_player_pos == ppos &&
                entry->sees_player_lightmap_rev == lrev &&
                entry->sees_player_skew_clear_count == skew_clear ) {
                return *entry->sees_player;
            }
            const bool visible = who.sees( here, player_character );
            entry->sees_player = visible;
            entry->sees_player_from = from;
            entry->sees_player_pos = ppos;
            entry->sees_player_lightmap_rev = lrev;
            entry->sees_player_skew_clear_count = skew_clear;
            return visible;
        }
    }
    return who.sees( here, player_character );
}

} // namespace ccb::domains::npcs
