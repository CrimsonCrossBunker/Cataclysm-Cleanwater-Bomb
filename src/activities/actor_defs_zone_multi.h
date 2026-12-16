#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_ZONE_MULTI_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_ZONE_MULTI_H

#include "activities/actor_defs_common.h"

enum zone_activity_stage : int {
    UNINIT = -1,
    INIT,
    THINK,
    DO,
    LAST
};
template<>
struct enum_traits<zone_activity_stage> {
    static constexpr zone_activity_stage last = LAST;
};

enum class close_tile_result {
    CLOSE_FAIL,
    CLOSE_DOOR,
    CLOSE_VEHICLE,
    CLOSE_TILE_RESULT_LAST
};

template<>
struct enum_traits<open_tile_result> {
    static constexpr open_tile_result last = open_tile_result::OPEN_TILE_RESULT_LAST;
};
template<>
struct enum_traits<close_tile_result> {
    static constexpr close_tile_result last = close_tile_result::CLOSE_TILE_RESULT_LAST;
};

/**
* Any activity that does operations in one or more zone types.
*/
class zone_activity_actor : public activity_actor
{
    public:
        zone_activity_actor() = default;
        explicit zone_activity_actor( int moves ) : moves( moves ) {}
        explicit zone_activity_actor( zone_scope scope ) : scope( scope ) {}
        zone_query_context query_for( const Character &who ) const;
        std::optional<zone_query_context> zone_query_for( const Character &who ) const override;
        void ensure_zone_origin( const Character &who );

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &, Character & ) override;
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;

        // INIT: determine types of zones to use, coordinates of those zones
        virtual void stage_init( player_activity &act, Character &you ) = 0;
        // THINK: determine what to DO next
        //if false, abort the current activity turn
        virtual bool stage_think( player_activity &act, Character &you ) = 0;
        // DO: run activity operation
        virtual void stage_do( player_activity &act, Character &you ) = 0;

        void serialize( JsonOut &jsout ) const override;

        std::unique_ptr<activity_actor> clone() const override = 0;

        void update_vehicle_zone_cache( map &here );

        // called when a run of DO passes stops making progress, before the stage
        // resets. base does nothing; overriders release what the stage held
        virtual void on_no_progress( Character & ) {}

    protected:
        zone_scope scope = zone_scope::all;
        std::optional<tripoint_abs_ms> personal_origin;
        character_id zone_owner;
        int moves = 0;
        int num_processed = 0;
        zone_activity_stage stage = UNINIT;
        std::unordered_set<tripoint_abs_ms> coord_set;
        tripoint_abs_ms placement;

        // DO passes in one turn that spent no moves. the caller re-enters
        // do_turn while moves remain, so an unbroken run of these never ends the
        // turn. stamped with its turn so a stale count cannot outlive it
        int zero_move_dispatches = 0; // NOLINT(cata-serialize)
        time_point zero_move_turn = calendar::turn_zero; // NOLINT(cata-serialize)

        // call from stage_do wherever real progress happens: route_to_destination
        // copies the activity, so a clone taken later in the same pass carries
        // the cleared count
        void note_progress() {
            zero_move_dispatches = 0;
        }

        // zero-move dispatches tolerated in one turn. one per source tile is
        // legitimate, so twice that plus a margin
        int zero_move_budget() const {
            return 2 * static_cast<int>( coord_set.size() ) + 8;
        }
};

/*
* General forwarding activity to handle single-tile activities performed in zones.
* This forwarding works in two ways:
* 1) when travelling to a destination zone tile, storing this multi-activity in Character::destination_activity,
*    which is restarted when the player reaches the destination
* 2) when doing the single-tile activity, backlogging a copy of the multi-activity actor in Character::backlog,
*    which is then restarted from the single-tile activity with activity_helpers::resume_for_multi_activities()
* Clones of one job share its transient scan progress; independent jobs never share it.
*
* TODO: unify zone_activity_actor and multi_zone_activity_actor?
*/
class multi_zone_activity_actor : public activity_actor
{
    private:
        struct work_progress {
            character_id owner;
            std::optional<tripoint_abs_ms> personal_origin;
            std::unordered_set<tripoint_abs_ms> sources;
            size_t initial_count = 0;
            activity_id act_type = activity_id::NULL_ID();
            tripoint_abs_ms scan_origin;
            uint64_t zone_revision = 0;
        };
        std::shared_ptr<work_progress> progress =
            std::make_shared<work_progress>(); // NOLINT(cata-serialize)
    public:
        zone_query_context query_for( const Character &who ) const;
        std::optional<zone_query_context> zone_query_for( const Character &who ) const override;
        bool is_multi_zone_activity() const override {
            return true;
        }
        void read_context( const JsonObject &data );
        void write_context( JsonOut &out ) const;
        explicit multi_zone_activity_actor( bool check_only = false ) : check_only( check_only ) {}

        void start( player_activity &, Character &who ) override;
        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &, Character & ) override {};
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        // for allowing a return value from do_turn
        // @return whether this activity should continue to the next turn
        bool simulate_turn( player_activity &act, Character &you, bool check_only );

        /** Check whether activity can be done immediately if it has requirements */
        requirement_check_result check_requirements( Character &you, activity_reason_info &act_info,
                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc,
                const std::unordered_set<tripoint_abs_ms> &src_set, bool check_only = false );
        // assigns fetch activity to find provided requirements
        requirement_check_result fetch_requirements( Character &you, requirement_id what_we_need,
                activity_reason_info &act_info, const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc,
                const std::unordered_set<tripoint_abs_ms> &src_set );
        // @return equal types
        bool can_resume_with_internal( const activity_actor &,
                                       const Character & ) const override;

        // BEGIN interface block
        virtual std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you );
        virtual activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) = 0;
        // specific requirements for the activity, used in `check_requirements`
        virtual std::optional<requirement_id> multi_activity_requirements( Character &,
                activity_reason_info &, const tripoint_bub_ms &, const zone_data *zone = nullptr );
        // main activity body, once zone locations and requirements are satisfied
        // @return whether activity was NOT successful
        virtual bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                        const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) = 0;
        std::unique_ptr<activity_actor> clone() const override = 0;
        void serialize( JsonOut &jsout ) const override;
        // END interface block
        bool check_only = false;
};

class multi_mine_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_MINE( "ACT_MULTIPLE_MINE" );
            return ACT_MULTIPLE_MINE;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_mine_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_mop_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_MOP( "ACT_MULTIPLE_MOP" );
            return ACT_MULTIPLE_MOP;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_mop_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_chop_planks_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_CHOP_PLANKS( "ACT_MULTIPLE_CHOP_PLANKS" );
            return ACT_MULTIPLE_CHOP_PLANKS;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_chop_planks_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_chop_trees_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_CHOP_TREES( "ACT_MULTIPLE_CHOP_TREES" );
            return ACT_MULTIPLE_CHOP_TREES;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_chop_trees_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_vehicle_deconstruct_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_DECONSTRUCTION( "ACT_VEHICLE_DECONSTRUCTION" );
            return ACT_VEHICLE_DECONSTRUCTION;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_vehicle_deconstruct_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_vehicle_repair_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_REPAIR( "ACT_VEHICLE_REPAIR" );
            return ACT_VEHICLE_REPAIR;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_vehicle_repair_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_fish_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
            return ACT_MULTIPLE_FISH;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_fish_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_farm_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_FARM( "ACT_MULTIPLE_FARM" );
            return ACT_MULTIPLE_FARM;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        static std::optional<itype_id> query_fertilizer( Character &you );
        static ret_val<void> can_fertilize( Character &you, const tripoint_bub_ms &tile );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_farm_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_read_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_READ( "ACT_MULTIPLE_READ" );
            return ACT_MULTIPLE_READ;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_read_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_study_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
            return ACT_MULTIPLE_STUDY;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_study_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_craft_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_CRAFT( "ACT_MULTIPLE_CRAFT" );
            return ACT_MULTIPLE_CRAFT;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_craft_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_disassemble_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_DIS( "ACT_MULTIPLE_DIS" );
            return ACT_MULTIPLE_DIS;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_disassemble_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_build_construction_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
            return ACT_MULTIPLE_CONSTRUCTION;
        }
        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_build_construction_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class multi_butchery_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        bool allows_queued_construction() const override {
            return true;
        }
        const activity_id &get_type() const override {
            static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
            return ACT_MULTIPLE_BUTCHER;
        }
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        std::optional<requirement_id> multi_activity_requirements( Character &you,
                activity_reason_info &act_info, const tripoint_bub_ms &src_loc,
                const zone_data *zone = nullptr ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<multi_butchery_activity_actor>( *this );
        }
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

// find and retrieve items for the front multi-activity of the backlog
// NOTE: ACT_FETCH_REQUIRED is not a multi-activity but still uses the framework
class fetch_required_activity_actor : public multi_zone_activity_actor
{
    public:
        using multi_zone_activity_actor::multi_zone_activity_actor;
        explicit fetch_required_activity_actor( requirement_id fetch_requirements,
                                                do_activity_reason act_reason, tripoint_abs_ms fetched_item_destination,
                                                tripoint_abs_ms fetch_for_activity_position ) :
            fetch_requirements( fetch_requirements ), act_reason( act_reason ),
            fetched_item_destination( fetched_item_destination ),
            fetch_for_activity_position( fetch_for_activity_position ) {
        };
        const activity_id &get_type() const override {
            static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
            return ACT_FETCH_REQUIRED;
        }

        void set_npc_fetch_history( Character &you );
        std::vector<std::tuple<tripoint_bub_ms, itype_id, int>> requirements_map( Character &you,
                int distance = MAX_VIEW_DISTANCE );
        bool fetch_activity( Character &you, const tripoint_bub_ms &src_loc,
                             const activity_id &activity_to_restore, int distance = MAX_VIEW_DISTANCE );
        // is the front of the activity backlog a multi-activity?
        bool fetch_activity_valid( const Character &you ) const;

        std::unordered_set<tripoint_abs_ms> multi_activity_locations( Character &you ) override;
        activity_reason_info multi_activity_can_do( Character &you,
                const tripoint_bub_ms &src_loc ) override;
        bool multi_activity_do( Character &you, const activity_reason_info &act_info,
                                const tripoint_abs_ms &, const tripoint_bub_ms &src_loc ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<fetch_required_activity_actor>( *this );
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
    private:
        requirement_id fetch_requirements;
        do_activity_reason act_reason = do_activity_reason::UNKNOWN_ACTIVITY;
        // where should this item be placed
        tripoint_abs_ms fetched_item_destination;
        // what zone tile was the fetching multi-activity currently processing?
        tripoint_abs_ms fetch_for_activity_position;
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_ZONE_MULTI_H
