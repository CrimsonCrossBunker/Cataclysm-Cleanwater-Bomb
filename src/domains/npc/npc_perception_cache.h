#pragma once
#ifndef CATA_SRC_DOMAINS_NPC_NPC_PERCEPTION_CACHE_H
#define CATA_SRC_DOMAINS_NPC_NPC_PERCEPTION_CACHE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/items/active_item_cache.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"

class Character;
class Creature;
class map;
class monster;
class npc;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::npcs
{

struct NpcSnapshotEntry {
    npc *guy = nullptr;
    shared_ptr_fast<Creature> shared;
    tripoint_bub_ms pos_bub;
    tripoint_abs_ms pos_abs;
    faction_id fac_id;
    character_id id;
    character_id leader_id;
    int attitude = 0;
    int mission = 0;
    bool dead_state = false;
    bool hit_by_player = false;
    bool is_enemy = false;
    bool guaranteed_hostile = false;
    bool has_companion_mission = false;
    bool is_invisible = false;
    int faction_api_version = 0;
    std::optional<character_id> rescue_patient;
    std::uint64_t entry_hash = 0;
    int spatial_cell = -1;

    // Per-turn perception memos; invalidated via invalidate_character() or pos/map change.
    std::optional<float> base_vision_threshold;
    std::optional<bool> has_true_seeing;
    std::optional<bool> cached_is_invisible;
    std::optional<bool> sees_player;
    tripoint_bub_ms sees_player_from;
    tripoint_bub_ms sees_player_pos;
    std::uint64_t sees_player_lightmap_rev = 0;
    std::uint64_t sees_player_skew_clear_count = 0;

    void clear_perception_memos() noexcept {
        base_vision_threshold.reset();
        has_true_seeing.reset();
        cached_is_invisible.reset();
        sees_player.reset();
    }
};

struct MonsterSnapshotEntry {
    monster *critter = nullptr;
    shared_ptr_fast<Creature> shared;
    tripoint_bub_ms pos_bub;
};

struct NpcTurnPerceptionCache {
    bool turn_scope_active = false;
    std::uint64_t turn_generation = 0;
    std::uint64_t captured_npc_revision = 0;
    std::uint64_t captured_monster_revision = 0;
    std::uint64_t npc_roster_hash = 0;
    std::uint64_t npc_roster_xor_sum = 0;
    std::uint64_t faction_relations_hash = 0;
    const map *active_map = nullptr;
    tripoint_abs_sm map_abs_sub;
    const Character *player_ptr = nullptr;
    std::optional<float> player_base_vision_threshold;
    std::optional<bool> player_has_true_seeing;
    std::optional<bool> player_is_invisible;
    bool has_active_explosives = false;
    bool has_revivable_corpses = false;
    bool any_rescue_active = false;
    bool npc_turn_may_mutate_world = false;
    std::vector<NpcSnapshotEntry> live_npcs;
    std::vector<MonsterSnapshotEntry> live_monsters;
    std::unordered_map<const npc *, std::size_t> npc_index_by_ptr;
    static constexpr int kSpatialGridDim = MAPSIZE;
    static constexpr int kSpatialCellCount = kSpatialGridDim * kSpatialGridDim;
    std::array<std::vector<std::uint32_t>, kSpatialCellCount> npc_spatial_buckets;
    std::vector<std::uint32_t> npc_overflow_bucket;
    std::array<std::vector<std::uint32_t>, kSpatialCellCount> monster_spatial_buckets;
    std::vector<std::uint32_t> monster_overflow_bucket;

    void query_npc_candidates( const tripoint_bub_ms &pos, int radius,
                               std::vector<std::uint32_t> &out ) const;
    void query_monster_candidates( const tripoint_bub_ms &pos, int radius,
                                   std::vector<std::uint32_t> &out ) const;

    void mark_world_mutation_possible() noexcept {
        npc_turn_may_mutate_world = true;
    }
    void begin_turn_scope( const ccb::sim::WorldRuntime &wr, const map &here );
    void end_turn_scope() noexcept;
    void refresh_if_needed( const ccb::sim::WorldRuntime &wr, const map &here );
    void post_npc_turn_sync( const ccb::sim::WorldRuntime &wr, const map &here, npc &guy,
                             bool world_mut_possible = false );
    void invalidate_character( const Character *ch ) noexcept;
    NpcSnapshotEntry *find_npc( const npc *guy ) noexcept;
    const NpcSnapshotEntry *find_npc( const npc *guy ) const noexcept;
};

class NpcTurnPerceptionScope
{
    public:
        NpcTurnPerceptionScope( const ccb::sim::WorldRuntime &wr, const map &here );
        ~NpcTurnPerceptionScope();
        NpcTurnPerceptionScope( const NpcTurnPerceptionScope & ) = delete;
        NpcTurnPerceptionScope &operator=( const NpcTurnPerceptionScope & ) = delete;

        void sync_after_npc_turn( const ccb::sim::WorldRuntime &wr, const map &here, npc &guy,
                                  bool world_mut_possible = false );

    private:
        NpcTurnPerceptionCache *cache_ = nullptr;
        const map *primary_map_ = nullptr;
        bool owns_scope_ = false;
};

NpcTurnPerceptionCache *get_active_npc_perception_cache( const ccb::sim::WorldRuntime *wr )
noexcept;
std::uint64_t compute_faction_relations_hash( const ccb::sim::WorldRuntime &wr );
std::uint64_t compute_npc_roster_hash( const ccb::sim::WorldRuntime &wr );
bool map_has_active_special( const map &here, special_item_type type );
bool any_fire_fields_near( const map &here, const tripoint_bub_ms &pos, int radius ) noexcept;
bool cached_npc_sees_player( const npc &who, const map &here, const Character &player_character );

} // namespace ccb::domains::npcs

#endif // CATA_SRC_DOMAINS_NPC_NPC_PERCEPTION_CACHE_H
