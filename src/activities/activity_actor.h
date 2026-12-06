#pragma once
#ifndef CATA_SRC_ACTIVITY_ACTOR_H
#define CATA_SRC_ACTIVITY_ACTOR_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "activities/activity_type.h"
#include "domains/systems/clone_ptr.h"
#include "domains/map/coords_fwd.h"
#include "sim/world/mutation_scope.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_fwd.h"

class Character;
class JsonObject;
class JsonOut;
class JsonValue;
class item;
class item_location;
class map;
class player_activity;
class training_activity_actor;
class vehicle;
struct activity_host_op_context;
struct activity_host_tracking;
struct unload_liquid_choice;
struct zone_query_context;

class activity_actor
{
    private:
        /**
         * Returns true if `this` activity is resumable, and `this` and @p other
         * are "equivalent" i.e. similar enough that `this` activity
         * can be resumed instead of starting @p other.
         * Many activities are not resumable, so the default is returning
         * false.
         * @pre @p other is the same type of actor as `this`
         */
        virtual bool can_resume_with_internal( const activity_actor &,
                                               const Character & ) const {
            return false;
        }

        /**
         * Updates stored values used for activity with values from another
         * activity of the same type.
         * Nothing is updated by default. Each activity_actor type should handle
         * its own values if required.
         * @pre @p other is the same type of actor as `this`
         */
        virtual void set_resume_values_internal( const activity_actor &,
                const Character & ) { }

    public:
        virtual ~activity_actor() = default;

        /**
         * Should return the activity id of the corresponding activity
         */
        virtual const activity_id &get_type() const = 0;

        /**
         * Called once at the start of the activity.
         * This may be used to preform setup actions and/or set
         * player_activity::moves_left/moves_total.
         */
        virtual void start( player_activity &act, Character &who ) = 0;

        /**
         * Called on every turn of the activity
         * It may be used to stop the activity prematurely by setting it to null.
         */
        virtual void do_turn( player_activity &act, Character &who ) = 0;

        /**
         * Called when the activity runs out of moves, assuming that it has not
         * already been set to null
         */
        virtual void finish( player_activity &act, Character &who ) = 0;

        // Elapsed work can still require its owner's input. Defer completion
        // hooks as well as finish(), so waiting/retries never replay callbacks.
        virtual bool ready_to_finish() const {
            return true;
        }

        /**
         * Called just before Character::cancel_activity() executes.
         * This may be used to perform cleanup
         */
        virtual void canceled( player_activity &/*act*/, Character &/*who*/ ) {}

        /**
         * Declares which world/actor domains this activity mutates for
         * conflict detection and incremental replication.
         */
        virtual ccb::sim::MutationScope declare_mutations() const;

        virtual bool is_server_owned() const {
            return false;
        }
        virtual bool is_client_view() const {
            return false;
        }
        virtual bool uses_host_placement() const {
            return false;
        }
        virtual bool suppresses_practice_sync() const {
            return false;
        }
        virtual bool retain_client_activity_id_on_finish() const {
            return false;
        }
        virtual bool should_reprompt_client_view() const {
            return false;
        }
        virtual bool supports_blueprint_resume() const {
            return false;
        }
        virtual std::optional<int> explicit_progress_counter( const map &/*here*/ ) const {
            return std::nullopt;
        }
        virtual void apply_client_view_progress( const JsonObject &/*response*/ ) {}
        virtual bool resolve_aim_weapon( Character &/*who*/, item_location &/*out*/ ) {
            return false;
        }
        virtual bool apply_bionic_weapon_preview( unsigned int /*uid*/, const item &/*preview*/ ) {
            return false;
        }
        virtual void collect_host_replication_hints(
            const Character &/*who*/, const map &/*here*/,
            activity_host_tracking &/*tracking*/ ) const {}
        virtual void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx );
        virtual void write_host_status(
            Character &/*who*/, const player_activity &/*act*/,
            bool /*active*/, bool /*needs_placement*/, JsonOut &/*out*/ ) const {}

        virtual std::optional<zone_query_context> zone_query_for( const Character &who ) const;
        virtual bool is_multi_zone_activity() const {
            return false;
        }
        virtual bool is_vehicle_heating_activity() const {
            return false;
        }
        virtual const item *pending_heating_liquid() const {
            return nullptr;
        }
        virtual std::optional<item> pop_heating_liquid( std::int64_t source_uid );
        virtual bool finish_heating_liquid( item &remaining, bool &queue_empty );
        virtual bool is_legacy_heat_activity() const {
            return false;
        }
        virtual bool on_bionic_water_transfer_result( Character &who, bool transferred,
                units::energy refund );
        virtual bool prepare_bionic_water_turn( Character &who, std::optional<item> &water_out,
                                                std::int64_t &source_uid_out );
        virtual bool apply_bionic_water_choice( Character &who, const unload_liquid_choice &choice,
                                                bool allow_consequences );
        virtual std::optional<int> zone_sort_viewport_restore_zoom( bool had_visual_lock ) const;
        virtual bool collect_zone_sort_viewport_tiles( std::unordered_set<tripoint_abs_ms> &tiles,
                bool &has_active_viewport ) const;
        virtual bool allows_queued_construction() const {
            return false;
        }
        virtual std::optional<bool> owned_construction_confirmation( const std::string &key ) const;
        virtual std::optional<int> target_vehicle_part_index( const vehicle &target ) const;
        virtual void allow_remote_start( Character &who, const item_location &controller,
                                         std::int64_t target_id );
        virtual void allow_bionic_remote_start( unsigned int uid, std::int64_t target_id );
        virtual void answer_security( Character &who, bool consent );
        virtual void append_liquid_transfer_changes( std::vector<tripoint_abs_ms> &tiles,
                std::vector<std::int64_t> &vehicles ) const;
        virtual bool matches_training_assignment( const training_activity_actor &other ) const;

        /**
         * Called in player_activity::can_resume_with
         * which allows suspended activities to be resumed instead of
         * starting a new activity in certain cases.
         * Checks that @p other has the same type as `this` so that
         * `can_resume_with_internal` can safely `static_cast` @p other.
         */
        bool can_resume_with( const activity_actor &other, const Character &who ) const {
            if( other.get_type() == get_type() ) {
                return can_resume_with_internal( other, who );
            }

            return false;
        }

        /**
         * Called in player_activity::set_resume_values when this activity is resumed
         * with another one.
         * Checks that @p other has the same type as `this` so that
         * `set_resume_values_internal` can safely `static_cast` @p other.
         */
        void set_resume_values( const activity_actor &other, const Character &who ) {
            if( other.get_type() == get_type() ) {
                set_resume_values_internal( other, who );
            }
        }

        // Actors which rescale work when switching tools publish the new value
        // before resume callbacks run. Frontends must not patch activity progress
        // after a callback may have replaced that activity.
        virtual std::optional<int> remaining_moves_on_resume() const {
            return std::nullopt;
        }

        /**
         * Used to generate the progress display at the top of the screen
         * See player_activity::get_progress_message()
         */
        virtual std::string get_progress_message( const player_activity &act,
                                                  const Character &who ) const;

        /**
         * Called every turn, in player_activity::do_turn
         * (with some indirection through player_activity::exertion_level)
         * How strenuous this activity level is
         */
        virtual float exertion_level() const {
            return get_type()->exertion_level();
        }

        /**
         * Override to false in actors that are slow because they frequently
         * invalidate the inventory and trigger excessive
         * drop_invalid_inventory() calls, and can guarantee that it is called
         * appropriately themselves.
         */
        virtual bool do_drop_invalid_inventory() const {
            return true;
        }

        /**
         * Returns a deep copy of this object. Example implementation:
         * \code
         * class my_activity_actor {
         *     std::unique_ptr<activity_actor> clone() const override {
         *         return std::make_unique<my_activity_actor>( *this );
         *     }
         * };
         * \endcode
         * The returned value should behave like the original item and must have the same type.
         */
        virtual std::unique_ptr<activity_actor> clone() const = 0;

        /**
         * Must write any custom members of the derived class to json
         * Note that a static member function for deserialization must also be created and
         * added to the `activity_actor_deserializers` hashmap in activity_actor.cpp
         */
        virtual void serialize( JsonOut &jsout ) const = 0;
};

void serialize( const cata::clone_ptr<activity_actor> &actor, JsonOut &jsout );
void deserialize( cata::clone_ptr<activity_actor> &actor, const JsonValue &jsin );

namespace activity_actors
{

// defined in activity_actor.cpp
extern const std::unordered_map<activity_id, std::unique_ptr<activity_actor>( * )( JsonValue & )>
deserialize_functions;

} // namespace activity_actors

#endif // CATA_SRC_ACTIVITY_ACTOR_H
