#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_SORT_MOUNT_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_SORT_MOUNT_H

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_item_handling.h"
#include "domains/systems/game_constants.h"


namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

class zone_sort_activity_actor : public zone_activity_actor
{
    public:
        zone_sort_activity_actor() = default;
        explicit zone_sort_activity_actor( zone_scope scope ) : zone_activity_actor( scope ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
            return ACT_MOVE_LOOT;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<zone_sort_activity_actor>( *this );
        }

        void do_turn( player_activity &act, Character &you ) override;
        void canceled( player_activity &act, Character &you ) override;

        void stage_init( player_activity &, Character &you ) override;
        bool stage_think( player_activity &act, Character &you ) override;
        void stage_do( player_activity &act, Character &you ) override;

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        void update_other_activity_items( const ccb::sim::WorldRuntime *world );

        void on_no_progress( Character &you ) override;

        // Viewport lock: restore zoom and clear Character viewport state.
        void restore_viewport( Character &you );

        const std::unordered_set<tripoint_abs_ms> &get_coord_set() const {
            return coord_set;
        }
        const std::vector<tripoint_abs_ms> &get_dropoff_coords() const {
            return dropoff_coords;
        }
        std::optional<int> zone_sort_viewport_restore_zoom( bool had_visual_lock ) const override {
            return ( viewport_was_active || had_visual_lock ) ?
                   std::optional<int>( viewport_saved_zoom ) : std::nullopt;
        }
        bool collect_zone_sort_viewport_tiles( std::unordered_set<tripoint_abs_ms> &tiles,
                                               bool &has_active_viewport ) const override {
            has_active_viewport = viewport_was_active;
            if( viewport_was_active ) {
                tiles.insert( coord_set.begin(), coord_set.end() );
                tiles.insert( dropoff_coords.begin(), dropoff_coords.end() );
            }
            return true;
        }

        // Viewport lock state -- serialized for save/load zoom restoration
        bool viewport_was_active = false;
        int viewport_saved_zoom = DEFAULT_TILESET_ZOOM;

    private:
        std::vector<item_location> other_activity_items;
        // Items we've picked up and are queued to drop at their sorted destination
        std::vector<item_location> picked_up_stuff;
        int64_t cargo_vehicle_id = 0;
        uint64_t cargo_grab_generation = 0;
        bool owns_picked_item( const Character &who, const item_location &loc ) const;
        void prune_picked_items( Character &who );
        void release_picked_items( Character &who );
        // Place(s) that the current stuff can be dropped off at.
        std::vector<tripoint_abs_ms> dropoff_coords;
        // Zone type for the current dropoff batch. Used by the batching volume
        // check to decide whether ground space counts at a destination.
        zone_type_id current_dropoff_zt_id;
        bool pickup_failure_reported = false;
        bool spillable_skip_reported = false; // NOLINT(cata-serialize)
        // Tracks whether current batch used virtual pickup (items left on cart).
        // Batch-scoped: captured and cleared in pre-loop section of stage_do.
        bool virtual_pickup_active = false;
        // Source tiles where routing failed or cart blocked pickup this cycle.
        // Cleared when player position or grab state changes (per stage_think).
        // Destination reachability is probed fresh per-source in stage_do.
        std::unordered_set<tripoint_abs_ms> unreachable_sources; // NOLINT(cata-serialize)

        // State for position-based clearing of unreachable_sources.
        // When position or grab orientation changes, sources are re-probed.
        tripoint_abs_ms last_think_position; // NOLINT(cata-serialize)
        object_type last_think_grab_type = object_type::NONE; // NOLINT(cata-serialize)
        tripoint_rel_ms last_think_grab_point; // NOLINT(cata-serialize)
        uint64_t last_think_grab_generation = 0; // NOLINT(cata-serialize)
        // Forces a clear on first stage_think call (fresh construction or deserialization).
        // Avoids edge case where default-initialized values match real game state.
        bool force_clear_unreachable = true; // NOLINT(cata-serialize)
        // Persists across do_turn calls so batching fires even when the initial
        // pickup exhausted moves. Reset after the batching check evaluates.
        bool picked_up_this_pass = false; // NOLINT(cata-serialize)
        // Worst terrain tile on route to destination for drag feasibility checks.
        // Computed once when dropoff_coords is first populated in stage_do,
        // persists across do_turn re-entries within the same source.
        std::optional<tripoint_bub_ms> drag_worst_tile; // NOLINT(cata-serialize)

        // Batching discount: last item type that handling was charged for.
        // Consecutive same-type items are charged at a reduced rate.
        // Serialized so the discount stays continuous when a batch spans turns.
        itype_id last_batch_itype;

        // Destination tiles for which the delivery distance fee has already been
        // charged for the current batch. Cleared when the batch resets; not
        // serialized - after save/load the fee may be charged once more.
        std::unordered_set<tripoint_abs_ms> distance_fee_charged; // NOLINT(cata-serialize)

        // Delivery: drop off items already in picked_up_stuff.
        void deliver_picked_items( Character &you, const tripoint_bub_ms &src_bub );
        // Adjacent quick delivery for a single item; returns true if delivered.
        bool try_adjacent_delivery( Character &you, item &thisitem,
                                    const zone_type_id &zt_id,
                                    const std::unordered_set<tripoint_abs_ms> &dest_set,
                                    const tripoint_bub_ms &src_bub,
                                    zone_sorting::zone_items::iterator it, bool &drop_callback );
        // Pick up thisitem into inventory/cart; returns the item_location on success.
        std::optional<item_location> pick_up_item( Character &you, item &thisitem,
                zone_sorting::zone_items::iterator it, const tripoint_bub_ms &src_bub,
                bool &cart_or_carry_blocked, bool &drag_gate_fired, bool &knockdown_gate_fired );
        // Rebuild dropoff_coords from dest_set; returns true if any reachable dest exists.
        bool rebuild_dropoff_coords( Character &you,
                                     const std::unordered_set<tripoint_abs_ms> &dest_set,
                                     const zone_type_id &zt_id, const tripoint_abs_ms &abspos );
        // Find a destination that can hold the picked_up batch; returns true on success.
        bool find_dropoff_destination( Character &you, const tripoint_bub_ms &src_bub,
                                       tripoint_abs_ms &destination );

        // Handling cost for one item in a sort batch: bulk semantics, with a
        // discount for consecutive same-type items (updates last_batch_itype).
        int batch_handling_cost( Character &you, const item &it );

        // Returns all picked up items to the source tile and clears sorting state.
        // Used when routing to a destination fails.
        void return_items_to_source( Character &you, const tripoint_bub_ms &src_bub );
};

/** One-step-per-activity-call selected-route charge for an animal-mounted rider. */
class mounted_charge_activity_actor : public activity_actor
{
    public:
        mounted_charge_activity_actor() = default;
        mounted_charge_activity_actor( const tripoint_abs_ms &destination,
                                       int64_t mount_uid, int64_t weapon_uid,
                                       const tripoint_abs_ms &origin,
                                       const itype_id &charge_item_type, bool body_charge = false ) :
            destination( destination ), mount_uid( mount_uid ), weapon_uid( weapon_uid ), origin( origin ),
            charge_item_type( charge_item_type ), body_charge( body_charge ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_MOUNTED_CHARGE( "ACT_MOUNTED_CHARGE" );
            return ACT_MOUNTED_CHARGE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<mounted_charge_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        tripoint_abs_ms destination = tripoint_abs_ms::min;
        tripoint_rel_ms legacy_direction = tripoint_rel_ms::zero;
        int64_t mount_uid = 0;
        int64_t weapon_uid = 0;
        tripoint_abs_ms origin = tripoint_abs_ms::min;
        itype_id charge_item_type;
        bool body_charge = false;
        int completed_steps = 0;
        bool cooldown_started = false;

        bool valid_state( Character &who, const item *&weapon ) const;
        const mounted_charge_profile &charge_profile( const item *weapon ) const;
        std::optional<bool> execute_body_charge( player_activity &act, Character &who, map &here,
                Creature &target, const mounted_charge_profile &profile, const matec_id &technique,
                units::mass combined_weight ) const;
        bool resolve_target_collision( player_activity &act, Character &who, map &here,
                                       const tripoint_bub_ms &current, const tripoint_bub_ms &next,
                                       Creature &target, const mounted_charge_profile &profile,
                                       const matec_id &technique, time_duration cooldown );
        tripoint_abs_ms route_destination( int max_steps ) const;
        void stop( player_activity &act ) const;
};


#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_SORT_MOUNT_H
