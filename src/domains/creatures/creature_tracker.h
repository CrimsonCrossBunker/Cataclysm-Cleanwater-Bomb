#pragma once
#ifndef CATA_SRC_CREATURE_TRACKER_H
#define CATA_SRC_CREATURE_TRACKER_H

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "core/world_services_fwd.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"

namespace ai_reachability
{
struct output;
} // namespace ai_reachability
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class character_id;
class Creature;
class creature_tracker;
class JsonArray;
class JsonOut;
class creature_reachability_filter;
class map;
class monster;
class npc;

template<typename T>
class tracker_non_dead_range
{
    public:
        std::vector<weak_ptr_fast<T>> items;

        class iterator
        {
            private:
                bool valid();
            public:
                std::vector<weak_ptr_fast<T>> &items;
                typename std::vector<weak_ptr_fast<T>>::iterator iter;
                shared_ptr_fast<T> current;

                iterator( std::vector<weak_ptr_fast<T>> &i,
                          const typename std::vector<weak_ptr_fast<T>>::iterator t ) : items( i ), iter( t ) {
                    while( iter != items.end() && !valid() ) {
                        ++iter;
                    }
                }

                iterator &operator++() {
                    do {
                        ++iter;
                    } while( iter != items.end() && !valid() );
                    return *this;
                }

                bool operator==( const iterator &rhs ) const {
                    return iter == rhs.iter;
                }
                bool operator!=( const iterator &rhs ) const {
                    return iter != rhs.iter;
                }
                T &operator*() const {
                    return *current;
                }
        };

        iterator begin() {
            return iterator( items, items.begin() );
        }
        iterator end() {
            return iterator( items, items.end() );
        }
};

class tracker_monster_range : public tracker_non_dead_range<monster>
{
    public:
        explicit tracker_monster_range( const creature_tracker &ct );
};

class tracker_npc_range : public tracker_non_dead_range<npc>
{
    public:
        explicit tracker_npc_range( const creature_tracker &ct );
};

class tracker_creature_range : public tracker_non_dead_range<Creature>
{
    private:
        shared_ptr_fast<Character> u;

    public:
        explicit tracker_creature_range( const creature_tracker &ct );
};

class creature_tracker
{
    public:
        creature_tracker();
        ~creature_tracker();
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
        void set_primary_character_shared( shared_ptr_fast<Character> ch ) noexcept {
            primary_character_shared_ = std::move( ch );
        }
        const shared_ptr_fast<Character> &primary_character_shared() const noexcept {
            return primary_character_shared_;
        }
        const std::list<shared_ptr_fast<npc>> &active_npcs() const noexcept {
            return active_npc;
        }
        std::list<shared_ptr_fast<npc>> &active_npcs_mut() noexcept {
            return active_npc;
        }
        void add_active_npc( const shared_ptr_fast<npc> &n ) {
            active_npc.push_back( n );
            ++npc_revision_;
        }
        void bump_npc_revision() noexcept {
            ++npc_revision_;
        }
        std::uint64_t npc_revision() const noexcept {
            return npc_revision_;
        }
        std::uint64_t monster_revision() const noexcept {
            return monster_revision_;
        }
        std::uint64_t friendliness_revision() const noexcept {
            return friendliness_revision_;
        }
        std::uint64_t faction_revision() const noexcept {
            return faction_revision_;
        }
        void notify_monster_died() noexcept {
            ++monster_revision_;
        }
        void notify_npc_died() noexcept {
            ++npc_revision_;
        }
        size_t num_creatures() const noexcept {
            return monsters_list.size() + active_npc.size() + 1;
        }
        npc *find_npc( character_id id ) const;
        npc *find_npc_by_unique_id( const std::string &unique_id ) const;
        template<typename T = Creature>
        T * critter_by_id( const character_id &id ) const;
        template<typename T = Creature>
        shared_ptr_fast<T> shared_from( const T &critter ) const;
        tracker_creature_range all_creatures() const;
        tracker_monster_range all_monsters() const;
        tracker_npc_range all_npcs() const;
        std::vector<Creature *> get_creatures_if( const std::function<bool( const Creature & )> &pred )
        const;
        std::vector<Character *> get_characters_if( const std::function<bool( const Character & )> &pred )
        const;
        std::vector<npc *> get_npcs_if( const std::function<bool( const npc & )> &pred ) const;
        Creature *get_creature_if( const std::function<bool( const Creature & )> &pred ) const;
        /**
         * Returns the monster at the given location.
         * If there is no monster, it returns a `nullptr`.
         * Dead monsters are ignored and not returned.
         */
        shared_ptr_fast<monster> find( const tripoint_abs_ms &pos ) const;

        /**
         * Returns the loaded, live monster with the given UID.
         * If there is no such monster, or the UID is invalid, returns nullptr.
         */
        shared_ptr_fast<monster> find_by_uid( int64_t uid ) const;

        // Owner-only membership query. Callers must already hold a valid lifetime
        // reference; removed-this-turn objects may remain alive but not present.
        bool is_present( const Creature *creature ) const;

        /**
         * Returns the reachable creature matching the given predicate.
         *  - CreaturePredicateFn: bool(Creature*)
         * If there is no creature, it returns a `nullptr`.
         * Dead monsters are ignored and not returned.
         */
        template <typename PredicateFn>
        Creature *find_reachable( const Creature &origin, PredicateFn &&predicate_fn );

        /**
         * Returns the reachable creature matching the given predicates.
         *  - FactionPredicateFn: bool(const mfaction_id&)
         *  - CreaturePredicateFn: bool(Creature*)
         * If there is no creature, it returns a `nullptr`.
         * Dead monsters are ignored and not returned.
         */
        template <typename FactionPredicateFn, typename CreaturePredicateFn>
        Creature *find_reachable( const Creature &origin, FactionPredicateFn &&faction_fn,
                                  CreaturePredicateFn &&creature_fn );
        /**
         * Visits all reachable creatures using the given functor.
         *  - VisitFn: void(Creature*)
         * Dead monsters are ignored and not visited.
         */
        template <typename VisitFn>
        void for_each_reachable( const Creature &origin, VisitFn &&visit_fn );

        /**
         * Visits all reachable creatures using the given functor matching the given predicate.
         *  - FactionPredicateFn: bool(const mfaction_id&)
         *  - CreatureVisitFn: void(Creature*)
         * Dead monsters are ignored and not visited.
         */
        template <typename FactionPredicateFn, typename CreatureVisitFn>
        void for_each_reachable( const Creature &origin, FactionPredicateFn &&faction_fn,
                                 CreatureVisitFn &&creature_fn );

        /**
         * Returns a temporary id of the given monster (which must exist in the tracker).
         * The id is valid until monsters are added or removed from the tracker.
         * The id remains valid through serializing and deserializing.
         * Use @ref from_temporary_id to get the monster pointer back. (The later may
         * return a nullptr if the given id is not valid.)
         */
        int temporary_id( const monster &critter ) const;
        shared_ptr_fast<monster> from_temporary_id( int id );
        /**
        * Adds the given monster to the tracker. @p critter must not be null.
         * If the operation succeeded, the monster pointer is now managed by this tracker.
         * @return Whether the operation was successful. It may fail if there is already
         * another monster at the location of the new monster.
         */
        bool add( const shared_ptr_fast<monster> &critter );
        size_t size() const;
        bool faction_has_reachable_characters( const mfaction_id &faction ) const {
            return reachability_character_factions_.count( faction ) != 0;
        }
        // Conservative, ordered non-friendly candidates for friendly-monster searches.
        // False asks the caller to use the original full-list traversal.
        bool nearby_monster_targets( const tripoint_abs_ms &origin,
                                     std::vector<shared_ptr_fast<monster>> &out );
        /** Updates the position of the given monster to the given point. Returns whether the operation
         *  was successful. */
        bool update_pos( const monster &critter, const tripoint_abs_ms &old_pos,
                         const tripoint_abs_ms &new_pos );
        /** Removes the given monster from the Creature tracker, adjusting other entries as needed. */
        void remove( const monster &critter );
        void clear();
        void clear_npcs() {
            active_npc.clear();
            ++npc_revision_;
        }
        /** Swaps the positions of two monsters */
        void swap_positions( monster &first, monster &second );
        /** Kills 0 hp monsters. Returns if it killed any. */
        bool kill_marked_for_death();
        /** Removes dead monsters from. Their pointers are invalidated. */
        void remove_dead();

        /**
         * Returns the Creature at the given location. Optionally casted to the given
         * type of creature: @ref npc, @ref player, @ref monster - if there is a creature,
         * but it's not of the requested type, returns nullptr.
         * @param allow_hallucination Whether to return monsters that are actually hallucinations.
         */
        template<typename T = Creature>
        T * creature_at( const tripoint_bub_ms &p, bool allow_hallucination = false );
        template<typename T = Creature>
        T * creature_at( const tripoint_abs_ms &p, bool allow_hallucination = false );
        template<typename T = Creature>
        const T * creature_at( const tripoint_bub_ms &p, bool allow_hallucination = false ) const;
        template<typename T = Creature>
        const T * creature_at( const tripoint_abs_ms &p, bool allow_hallucination = false ) const;

        const std::vector<shared_ptr_fast<monster>> &get_monsters_list() const {
            return monsters_list;
        }
        std::list<shared_ptr_fast<npc>> active_npc; // NOLINT(cata-serialize)

        void serialize( JsonOut &jsout ) const;
        void deserialize( const JsonArray &ja );

        // This must be called when persistent visibility from terrain or furniture changes
        // (this excludes vehicles and fields) or when persistent traversability changes,
        // which means walls and floors.
        void invalidate_reachability_cache();

        // Preserve original creature/flood order; workers only prepare values.
        void precompute_all_zones();

    private:
        /** Remove the monsters entry in @ref monsters_by_location */
        void remove_from_location_map( const monster &critter );

        using reachable_factions = std::unordered_map<mfaction_id, std::vector<shared_ptr_fast<Creature>>>;
        using passability_grid = std::array<std::array<std::bitset<MAPSIZE_Y>, MAPSIZE_X>, OVERMAP_LAYERS>;
        struct reachability_zones;
        reachable_factions *reachable_creatures( const Creature &origin );
        void flood_fill_zone( const Creature &origin,
                              const creature_reachability_filter *occupancy = nullptr );
        void flood_fill_zone( const Creature &origin, map &here, const passability_grid &bitmap,
                              reachability_zones *regional,
                              const creature_reachability_filter *occupancy );
        reachability_zones &zones_for( map &terrain );
        void reset_reachability_zones();
        creature_reachability_filter creature_locations_for_flood() const;

        void rebuild_cache();
        size_t location_bucket( const tripoint_abs_ms &pos ) const;
        void rebuild_location_filter();
        void cache_location( const tripoint_abs_ms &pos, const shared_ptr_fast<monster> &critter );

        /** Rebuild the passability bitmap from level caches. Called when dirty_ is set. */
        void rebuild_passability_bitmap();
        static void fill_passability_bitmap( const map &terrain, passability_grid &bitmap );
        void invalidate_reachability_preparation();
        const ai_reachability::output *prepare_reachability_geometry();

        std::vector<shared_ptr_fast<monster>> monsters_list;
        // NOLINTNEXTLINE(cata-serialize)
        std::unordered_map<tripoint_abs_ms, shared_ptr_fast<monster>> monsters_by_location;

        // Owner-only conservative index of location-map keys. Collisions and
        // removed positions may keep bits set; every insertion marks its key.
        // Periodic rebuilding bounds false positives during sustained movement.
        std::bitset<8192> location_filter_; // NOLINT(cata-serialize)
        size_t location_filter_updates_ = 0; // NOLINT(cata-serialize)

        /**
         * Creatures that get removed via @ref remove are stored here until the end of the turn.
         * This keeps the objects valid and they can still be accessed instead of causing UB.
         */
        std::unordered_set<shared_ptr_fast<monster>> removed_this_turn_;  // NOLINT(cata-serialize)

        // Tracks the dirtiness of the visitable zones cache. This must be flipped when
        // persistent visibility from terrain or furniture changes (this excludes vehicles and fields)
        // or when persistent traversability changes, which means walls and floors.
        bool dirty_ = true;  // NOLINT(cata-serialize)
        int zone_tick_ = 1;  // NOLINT(cata-serialize)
        int zone_number_ = 0;  // NOLINT(cata-serialize)
        std::unordered_map<int, reachable_factions>
        creatures_by_zone_and_faction_; // NOLINT(cata-serialize)

        // Pre-computed passability bitmap for flood_fill_zone.  Each bit is
        // true when the tile is transparent-without-fields OR passable (terrain
        // movecost != 0).  Rebuilt only when dirty_ is set (terrain/furniture
        // changes), so vehicle positions may be stale — acceptable for zone
        // caching which is itself a lazy approximation.
        passability_grid passability_bitmap_{};  // NOLINT(cata-serialize)

        // Keep preparation and traversal scratch behind the same owner boundary.
        struct reachability_state;
        std::unique_ptr<reachability_state> reachability_state_; // NOLINT(cata-serialize)
        double reachability_flood_cost_ms_ = 0.0; // NOLINT(cata-serialize)
        double reachability_bitmap_cost_ms_ = 0.0; // NOLINT(cata-serialize)
        struct target_candidate_state;
        std::unique_ptr<target_candidate_state> target_candidates_; // NOLINT(cata-serialize)
        std::uint64_t friendliness_revision_ = 0; // NOLINT(cata-serialize)
        std::uint64_t faction_revision_ = 0; // NOLINT(cata-serialize)
        std::uint64_t reachability_faction_revision_ = 0; // NOLINT(cata-serialize)
        std::uint64_t monster_revision_ = 0; // NOLINT(cata-serialize)
        std::uint64_t npc_revision_ = 0; // NOLINT(cata-serialize)
        std::unordered_set<mfaction_id> reachability_character_factions_; // NOLINT(cata-serialize)
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
        shared_ptr_fast<Character> primary_character_shared_; // NOLINT(cata-serialize)

        friend class game_creature_range;
        friend class game_npc_range;
        friend class tracker_creature_range;
        friend class tracker_monster_range;
        friend class tracker_npc_range;
};

// Implementation Details

template <typename PredicateFn>
Creature *creature_tracker::find_reachable( const Creature &origin, PredicateFn &&predicate_fn )
{
    return find_reachable( origin, []( const mfaction_id & ) {
        return true;
    }, std::forward<PredicateFn>( predicate_fn ) );
}

template <typename FactionPredicateFn, typename CreaturePredicateFn>
Creature *creature_tracker::find_reachable( const Creature &origin, FactionPredicateFn &&faction_fn,
        CreaturePredicateFn &&creature_fn )
{
    if( reachable_factions *const reachable = reachable_creatures( origin ) ) {
        for( auto &[faction, creatures] : *reachable ) {
            if( !faction_fn( faction ) ) {
                continue;
            }
            for( std::size_t i = 0; i < creatures.size(); ) {
                if( Creature *other = creatures[i].get(); is_present( other ) ) {
                    if( creature_fn( other ) ) {
                        return other;
                    }
                    ++i;
                } else {
                    using std::swap;
                    swap( creatures[i], creatures.back() );
                    creatures.pop_back();
                }
            }
        }
    }
    return nullptr;
}

template <typename VisitFn>
void creature_tracker::for_each_reachable( const Creature &origin, VisitFn &&visit_fn )
{
    find_reachable( origin, [&visit_fn]( Creature * other ) {
        visit_fn( other );
        return false;
    } );
}

template <typename FactionPredicateFn, typename CreatureVisitFn>
void creature_tracker::for_each_reachable( const Creature &origin, FactionPredicateFn &&faction_fn,
        CreatureVisitFn &&creature_fn )
{
    find_reachable( origin, std::forward<FactionPredicateFn>( faction_fn ), [&creature_fn](
    Creature * other ) {
        creature_fn( other );
        return false;
    } );
}

#endif // CATA_SRC_CREATURE_TRACKER_H
