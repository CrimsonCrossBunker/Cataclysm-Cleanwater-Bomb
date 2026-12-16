#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_CRAFT_FARM_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_CRAFT_FARM_H

#include "activities/actor_defs_common.h"


class safecracking_activity_actor : public activity_actor
{
    public:
        safecracking_activity_actor( const safe_interaction &target, character_id operator_id )
            : target_( target ), operator_id_( operator_id ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CRACKING( "ACT_CRACKING" );
            return ACT_CRACKING;
        }

        static time_duration safecracking_time( const Character &who );
        std::optional<tripoint_abs_ms> work_location() const;

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<safecracking_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        safecracking_activity_actor() = default;

        std::optional<safe_interaction> target_;
        character_id operator_id_;
        std::optional<tripoint_bub_ms> legacy_safe_;
        int exp_step = 0;

        bool valid_work( const Character &who, map &here );
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other, const Character &who ) override;
};

// for unloading items from the inventory
class unload_activity_actor : public activity_actor
{
    private:
        int moves_total;
        item_location target;
        unload_liquid_choices liquid_choices;
        item_source owned_source;
        bool view_only = false;
    public:
        unload_activity_actor( int moves_total, const item_location &target,
                               const unload_liquid_choices &choices = std::nullopt ) :
            moves_total( moves_total ), target( target ), liquid_choices( choices ) {}
        static unload_activity_actor client_view();
        bool is_client_view() const override {
            return view_only;
        }
        bool is_server_owned() const override {
            return liquid_choices.has_value();
        }
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        item_location unload_target( Character &who ) const;
        const activity_id &get_type() const override {
            static const activity_id ACT_UNLOAD( "ACT_UNLOAD" );
            return ACT_UNLOAD;
        }

        bool can_resume_with_internal( const activity_actor &other, const Character & ) const override {
            const unload_activity_actor &act = static_cast<const unload_activity_actor &>( other );
            return target == act.target && !is_server_owned() && !act.is_server_owned() &&
                   !view_only && !act.view_only;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override;
        void canceled( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        /** Unloads the magazine instantly. Can be called without an activity. May destroy the item. */
        static void unload( Character &who, item_location &target,
                            const unload_liquid_choices &choices = std::nullopt );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<unload_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class craft_activity_actor : public activity_actor
{
    public:
        enum class mode : uint8_t { active, waiting };
    private:
        craft_activity_actor() = default;

        item_location craft_item;
        bool is_long = false;
        mode mode_ = mode::active;
        bool server_owned = false;
        bool view_only = false;
        bool practice_choice_made = false;
        bool resume_planning = false;
        bool pending_practice_stop_query_ = false; // NOLINT(cata-serialize)
        bool pending_keep_practicing_query_ = false; // NOLINT(cata-serialize)
        bool pending_continue_craft_query_ = false; // NOLINT(cata-serialize)
        std::string view_progress;
        character_id owner_id;
        item_source owned_source;
        std::string input_needed;
        recipe_id next_recipe;
        int next_batch = 0;
        std::optional<tripoint_abs_ms> next_location;

        float activity_override = NO_EXERCISE;
        std::optional<requirement_data> cached_continuation_requirements; // NOLINT(cata-serialize)
        float cached_crafting_speed = 0; // NOLINT(cata-serialize)
        int cached_assistants = 0; // NOLINT(cata-serialize)
        crafting_cost_context cached_cost_ctx; // NOLINT(cata-serialize)
        bool cost_ctx_ready = false; // NOLINT(cata-serialize)
        double cached_base_total_moves = 1; // NOLINT(cata-serialize)
        double cached_cur_total_moves = 1; // NOLINT(cata-serialize)
        float cached_workbench_multiplier = 0; // NOLINT(cata-serialize)
        bool use_cached_workbench_multiplier = false; // NOLINT(cata-serialize)
        bool check_if_craft_okay( item_location &craft_item, Character &crafter );
        void check_failure( Character &crafter );
    public:
        craft_activity_actor( item_location &it, bool is_long, Character *owner = nullptr,
                              bool resuming = false );

        static craft_activity_actor client_view();
        bool is_client_view() const override {
            return view_only;
        }
        bool is_server_owned() const override {
            return server_owned;
        }
        bool suppresses_practice_sync() const override;
        std::optional<int> explicit_progress_counter( const map &here ) const override;
        void apply_client_view_progress( const JsonObject &response ) override;
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;
        bool prepare_owned_turn( Character &who );
        bool apply_owned_choice( Character &who, const JsonObject &choice );
        void deliver_owned_results( Character &who,
                                    const std::vector<unload_liquid_choice> &liquids = {} );
        const item_location &target() const {
            return craft_item;
        }
        const std::string &waiting_for() const {
            return input_needed;
        }
        void update_view_progress( const std::string &text ) {
            view_progress = text;
        }
        const recipe_id &repeat_recipe() const {
            return next_recipe;
        }
        int repeat_batch() const {
            return next_batch;
        }
        const std::optional<tripoint_abs_ms> &repeat_location() const {
            return next_location;
        }

        const activity_id &get_type() const override {
            static const activity_id ACT_CRAFT( "ACT_CRAFT" );
            static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );
            return mode_ == mode::waiting ? ACT_CRAFT_WAIT : ACT_CRAFT;
        }

        void start( player_activity &act, Character &crafter ) override;
        void do_turn( player_activity &act, Character &crafter ) override;
        void finish( player_activity &act, Character &crafter ) override;
        void canceled( player_activity &/*act*/, Character &/*who*/ ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<craft_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override;

        float exertion_level() const override;

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class workout_activity_actor : public activity_actor
{
    private:
        bool disable_query = false; // disables query, continue as long as possible
        bool rest_mode = false; // work or rest during training session
        time_duration duration;
        tripoint_bub_ms location;
        time_point stop_time; // can resume if time apart is not above
        activity_id act_id = activity_id( "ACT_WORKOUT_LIGHT" ); // variable activities
        int intensity_modifier = 1;
        int elapsed = 0;

    public:
        explicit workout_activity_actor( const tripoint_bub_ms &loc ) : location( loc ) {}

        // can assume different sub-activities
        const activity_id &get_type() const override {
            return act_id;
        }

        bool can_resume_with_internal( const activity_actor &other, const Character &who ) const override;

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &/*act*/, Character &/*who*/ ) override;

        bool query_keep_training( player_activity &act, Character &who );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<workout_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class drop_or_stash_item_info
{
    public:
        drop_or_stash_item_info()
            : _loc( item_location::nowhere ) {}
        drop_or_stash_item_info( const item_location &_loc, const int _count )
            : _loc( _loc ), _count( _count ) {}

        void serialize( JsonOut &jsout ) const;
        void deserialize( const JsonObject &jsobj );

        const item_location &loc() const {
            return _loc;
        }

        int count() const {
            return _count;
        }
    private:
        item_location _loc;
        int _count = 0;
};

/**
 * Activity to drop items to the ground or into a vehicle cargo part.
 * @items is the list of items to drop
 * @placement is the offset to the current position of the actor (use tripoint::zero for current pos)
 * @force_ground should the items be forced to the ground instead of e.g. a container at the position
 */
class drop_activity_actor : public activity_actor
{
    public:
        drop_activity_actor() = default;
        drop_activity_actor( const std::vector<drop_or_stash_item_info> &items,
                             const tripoint_rel_ms &placement, const bool force_ground )
            : items( items ), placement( placement ), force_ground( force_ground ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_DROP( "ACT_DROP" );
            return ACT_DROP;
        }

        void start( player_activity &/*act*/, Character &/*who*/ ) override {}
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &/*act*/, Character &/*who*/ ) override {}
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<drop_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        std::vector<drop_or_stash_item_info> items;
        contents_change_handler handler;
        tripoint_rel_ms placement;
        bool force_ground = false;
        bool current_bulk_unload = false;
};

class stash_activity_actor: public activity_actor
{
    public:
        stash_activity_actor() = default;
        stash_activity_actor( const std::vector<drop_or_stash_item_info> &items,
                              const tripoint_rel_ms &placement )
            : items( items ), placement( placement ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_STASH( "ACT_STASH" );
            return ACT_STASH;
        }

        void start( player_activity &/*act*/, Character &/*who*/ ) override {}
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &/*act*/, Character &/*who*/ ) override {}
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<stash_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        std::vector<drop_or_stash_item_info> items;
        contents_change_handler handler;
        tripoint_rel_ms placement;
        bool current_bulk_unload = false;
};

class harvest_activity_actor : public activity_actor
{
    public:
        explicit harvest_activity_actor( const map &here, const tripoint_bub_ms &position,
                                         bool automatic = false );

        const activity_id &get_type() const override {
            static const activity_id ACT_HARVEST( "ACT_HARVEST" );
            return ACT_HARVEST;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<harvest_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &input );

    private:
        tripoint_abs_ms target;
        character_id operator_id;
        std::optional<tool_activity_target> surface;
        harvest_id harvest = harvest_id::NULL_ID();
        bool continue_work( player_activity &act, Character &who );
        bool exam_furn = false;
        bool nectar = false;
        bool auto_forage = false;

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &/*who*/ ) const override {
            const harvest_activity_actor &actor = static_cast<const harvest_activity_actor &>
                                                  ( other );
            return target == actor.target && auto_forage == actor.auto_forage &&
                   operator_id == actor.operator_id && harvest == actor.harvest &&
                   exam_furn == actor.exam_furn && nectar == actor.nectar;
        }

    private:
        harvest_activity_actor() = default;
};


class plant_seed_activity_actor : public activity_actor
{
    public:
        plant_seed_activity_actor() = default;
        explicit plant_seed_activity_actor( tripoint_abs_ms plant_location, itype_id seed_type,
                                            time_duration plant_duration ) :
            plant_location( plant_location ), seed_type( seed_type ), plant_duration( plant_duration ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_PLANT_SEED( "ACT_PLANT_SEED" );
            return ACT_PLANT_SEED;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<plant_seed_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        tripoint_abs_ms plant_location;
        itype_id seed_type;
        time_duration plant_duration;
        character_id operator_id;
        std::optional<tool_activity_target> target;
        bool continue_work( player_activity &act, Character &who );
};

class reload_activity_actor : public activity_actor
{
    public:
        explicit reload_activity_actor( item::reload_option &&opt, int extra_moves = 0,
                                        bool server_owned = false );

        const activity_id &get_type() const override {
            static const activity_id ACT_RELOAD( "ACT_RELOAD" );
            return ACT_RELOAD;
        }

        void start( player_activity &/*act*/, Character &/*who*/ ) override;
        void do_turn( player_activity &/*act*/, Character &/*who*/ ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        static reload_activity_actor client_view();
        bool is_client_view() const override {
            return view_only;
        }
        bool is_server_owned() const override {
            return server_owned;
        }
        bool uses_host_placement() const override {
            return server_owned && !view_only;
        }
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;
        bool prepare_owned_turn( Character &who );
        bool place_target( Character &who, bool wield );
        std::optional<item> preview_remaining() const;
        const item_location &target() const {
            return target_loc;
        }
        const item_location &ammunition() const {
            return ammo_loc;
        }
        bool needs_ammunition() const {
            return already_loaded < quantity;
        }

        void reload_msg( Character &who, bool finished = false );
        void reload( player_activity &act, Character &who, int load_qty = 1 );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<reload_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        explicit reload_activity_actor() = default;
        bool server_owned = false;
        bool view_only = false;
        int moves_total = 0;
        int quantity = 0;
        int seconds_per_round = 0;
        int already_loaded = 0;
        // MAGAZINE_WELL pocket index in target_loc->contents. Negative =
        // first-compatible-well fallback.
        int pocket_index = -1;
        // cache ammo because reloading deletes the location
        itype_id ammo_id; // NOLINT(cata-serialize)
        item_location target_loc;
        item_location ammo_loc;

        bool can_reload() const;
        void resolve_reload_overflow( Character &who );
        bool awaiting_overflow_choice_ = false; // NOLINT(cata-serialize)
        static void make_reload_sound( Character &who, item &reloadable );

};

class milk_activity_actor : public activity_actor
{
    public:
        milk_activity_actor() = default;
        milk_activity_actor( int moves, int moves_per_unit, tripoint_abs_ms coords,
                             liquid_dest_opt &target, bool milking_tie = true ) : total_moves( moves ),
            moves_per_unit( moves_per_unit ), monster_coords( coords ), target( target ),
            milking_tie( milking_tie ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_MILK( "ACT_MILK" );
            return ACT_MILK;
        }

        void start( player_activity &act, Character &/*who*/ ) override;
        void do_turn( player_activity &/*act*/, Character &/*who*/ ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &/*act*/, Character &/*who*/ ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<milk_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        int total_moves {};
        int moves_per_unit;
        tripoint_abs_ms monster_coords;
        liquid_dest_opt target;
        bool milking_tie; // was the monster tied due to milking.
        time_point next_unit_move;
};

class shearing_activity_actor : public activity_actor
{
    private:
        tripoint_bub_ms mon_coords;    // monster is tied for the duration
        bool shearing_tie;      // was the monster tied due to shearing

    public:
        explicit shearing_activity_actor(
            const tripoint_bub_ms &mon_coords, bool shearing_tie = true )
            : mon_coords( mon_coords ), shearing_tie( shearing_tie ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_SHEARING( "ACT_SHEARING" );
            return ACT_SHEARING;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &/*act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &/*act*/, Character &/*who*/ ) override;

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &/*who*/ ) const override {
            const shearing_activity_actor &actor = static_cast<const shearing_activity_actor &>
                                                   ( other );
            return actor.mon_coords == mon_coords;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<shearing_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_CRAFT_FARM_H
