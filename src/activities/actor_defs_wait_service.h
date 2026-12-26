#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_WAIT_SERVICE_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_WAIT_SERVICE_H

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_zone_multi.h"
#include "item.h"


class mop_activity_actor : public activity_actor
{
    public:
        mop_activity_actor() = default;
        explicit mop_activity_actor( int moves ) : moves( moves ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_MOP( "ACT_MOP" );
            return ACT_MOP;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<mop_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        int moves;
};

// for unloading items from zones
class unload_loot_activity_actor : public zone_activity_actor
{
    public:
        unload_loot_activity_actor() = default;

        const activity_id &get_type() const override {
            static const activity_id ACT_UNLOAD_LOOT( "ACT_UNLOAD_LOOT" );
            return ACT_UNLOAD_LOOT;
        }

        void stage_init( player_activity &, Character &you ) override;
        bool stage_think( player_activity &act, Character &you ) override;
        void stage_do( player_activity &, Character &you ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<unload_loot_activity_actor>( *this );
        }

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class pulp_activity_actor : public activity_actor
{
    public:
        pulp_activity_actor() = default;
        explicit pulp_activity_actor( const tripoint_abs_ms placement ) : placement( { placement } ) {}
        explicit pulp_activity_actor( const std::set<tripoint_abs_ms> &placement ) : placement(
                placement ) {}
        explicit pulp_activity_actor( const item_location &corpses ) : corpses( { corpses } ) {}
        explicit pulp_activity_actor( const std::vector<item_location> &corpses ) : corpses( corpses ) {}
        const activity_id &get_type() const override {
            static const activity_id ACT_PULP( "ACT_PULP" );
            return ACT_PULP;
        }

        void start( player_activity &act, Character &you ) override;
        void do_turn( player_activity &act, Character &you ) override;
        bool punch_corpse_once( item &corpse, Character &you, tripoint_bub_ms pos, map &here );
        void finish( player_activity &, Character & ) override;

        bool can_pulp( item &corpse, Character &you );
        const std::optional<tripoint_abs_ms> &work_location() const {
            return owned_target;
        }
        bool needs_confirmation() const {
            return awaiting_confirmation;
        }
        void confirm_long_pulp( bool accepted );
        void send_final_message( Character &you ) const;
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<pulp_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        // list of corpses we are iterating over, from last
        // if not provided, is constructed from `placement`
        std::vector<item_location> corpses;

        // tripoints with corpses we need to pulp;
        // either single tripoint shoved into set, or 3x3 zone around u/npc
        std::set<tripoint_abs_ms> placement; // NOLINT(cata-serialize)

        std::optional<tripoint_abs_ms> owned_target;
        tripoint_abs_ms origin;
        character_id operator_id;
        bool awaiting_confirmation = false;
        float float_corpse_damage_accum = 0.0f;

        int unpulped_corpses_qty = 0;

        // query player if they want to pulp corpses that cost more than 10 minutes to pulp
        bool too_long_to_pulp = false;
        bool too_long_to_pulp_interrupted = false;
        // if corpse cost more than hour to pulp, drop it
        bool way_too_long_to_pulp = false;

        bool acid_corpse = false;

        // how many corpses we pulped
        int num_corpses = 0;

        pulp_data pd;
};

class butchery_activity_actor : public activity_actor
{
    public:
        butchery_activity_actor() = default;
        explicit butchery_activity_actor( butchery_data bd ) : bd( { std::move( bd ) } ) {}
        explicit butchery_activity_actor( std::vector<butchery_data> bd ) : bd( std::move( bd ) ) {}

        const activity_id &get_type() const override;
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &act, Character & /* you */ ) override;
        void canceled( player_activity &act, Character &who ) override;
        const item *pending_liquid( Character &who ) const;
        bool apply_liquid_choice( Character &who, const unload_liquid_choice &choice,
                                  bool allow_consequences );
        bool ready_to_finish() const override {
            return bd.empty() && pending_blood.empty();
        }
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<butchery_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        // store said data in this_bd
        void calculate_butchery_data( Character &you, butchery_data &this_bd );
        // return false if preparation failed for some reason
        bool initiate_butchery( player_activity &act, Character &you, butchery_data &this_bd );

    private:
        character_id operator_id;
        tripoint_abs_ms origin;
        bool owns_work( Character &who );
        void release_corpses( Character &who );
        // list of butcheries we want to perform in this activity
        // we iterate over it, starting from last, and pop_back() when instance is finished
        // when vector is empty, we are done
        std::vector<butchery_data> bd;
        std::vector<item_location> pending_blood;
};

/**
* NPC-only activity to find and mount the nearest mountable creature
* TODO: fails often because routing destination is equal to mounting destination,
* and the mounted monster can move in-between the start and end of the route
*/
class find_mount_activity_actor : public activity_actor
{
    public:
        find_mount_activity_actor() = default;
        explicit find_mount_activity_actor( const std::int64_t target_monster_uid ) :
            target_monster_uid( target_monster_uid ) {}

        void start( player_activity &, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        const activity_id &get_type() const override {
            static const activity_id ACT_FIND_MOUNT( "ACT_FIND_MOUNT" );
            return ACT_FIND_MOUNT;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<find_mount_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );

    private:
        std::int64_t target_monster_uid = 0;
};

/**
* Wait (do nothing) for a given duration (indefinitely by default)
*/
class wait_activity_actor : public activity_actor
{

    public:
        wait_activity_actor() = default;
        explicit wait_activity_actor( time_duration initial_wait_time ) :
            initial_wait_time( initial_wait_time ) {};

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_WAIT( "ACT_WAIT" );
            return ACT_WAIT;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wait_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );

    protected:
        time_duration initial_wait_time = time_duration::from_turns( calendar::INDEFINITELY_LONG );
};

class wait_stamina_activity_actor : public wait_activity_actor
{

    public:
        // Wait until stamina is at the maximum.
        wait_stamina_activity_actor() = default;

        // If we're given a threshold, wait until stamina is at least this value.
        explicit wait_stamina_activity_actor( int stamina_threshold ) : stamina_threshold(
                stamina_threshold ) {};

        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &act, Character &you ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_WAIT_STAMINA( "ACT_WAIT_STAMINA" );
            return ACT_WAIT_STAMINA;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wait_stamina_activity_actor>( *this );
        }

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        int stamina_threshold = -1;
        int initial_stamina = -1;
};

class wait_followers_activity_actor : public wait_activity_actor
{
    public:
        wait_followers_activity_actor() = default;

        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &act, Character &you ) override;

        static std::vector<npc *> get_absent_followers( Character &you );

        const activity_id &get_type() const override {
            static const activity_id ACT_WAIT_FOLLOWERS( "ACT_WAIT_FOLLOWERS" );
            return ACT_WAIT_FOLLOWERS;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wait_followers_activity_actor>( *this );
        }

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

// wait_activity_actor, but takes an NPC name to display on finish
// used mostly for NPC talk functions
class wait_npc_activity_actor : public wait_activity_actor
{
    public:
        wait_npc_activity_actor( time_duration initial_wait_time,
                                 const std::string &waiting_for_npc_name ) :
            wait_activity_actor( initial_wait_time ), waiting_for_npc_name( waiting_for_npc_name ) {
        };

        void finish( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_WAIT_NPC( "ACT_WAIT_NPC" );
            return ACT_WAIT_NPC;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wait_npc_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        std::string waiting_for_npc_name;
        // private empty constructor for deserialization
        explicit wait_npc_activity_actor() = default;
};

class vehicle_part_repair_service_activity_actor : public wait_activity_actor
{
    public:
        vehicle_part_repair_service_activity_actor( time_duration initial_wait_time,
                character_id mechanic_id, const tripoint_abs_ms &vehicle_pos,
                std::string vehicle_snapshot, int part_index, int paid_cost ) :
            wait_activity_actor( initial_wait_time ), mechanic_id( mechanic_id ),
            vehicle_pos( vehicle_pos ), vehicle_snapshot( std::move( vehicle_snapshot ) ),
            part_index( part_index ), paid_cost( paid_cost ) {}

        vehicle_part_repair_service_activity_actor( time_duration initial_wait_time,
                character_id mechanic_id, bool full_vehicle = false ) :
            wait_activity_actor( initial_wait_time ), mechanic_id( mechanic_id ),
            full_vehicle( full_vehicle ) {}

        void start( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_PART_REPAIR_SERVICE(
                "ACT_VEHICLE_PART_REPAIR_SERVICE" );
            return ACT_VEHICLE_PART_REPAIR_SERVICE;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_part_repair_service_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        character_id mechanic_id;
        bool full_vehicle = false;
        tripoint_abs_ms vehicle_pos;
        std::string vehicle_snapshot;
        int part_index = -1;
        int paid_cost = 0;

        void settle_failed_part_order( Character &who, const std::string &status );
        explicit vehicle_part_repair_service_activity_actor() = default;
};

struct vehicle_part_install_service_entry {
    point_rel_ms mount = point_rel_ms::zero;
    item reserved_part;
    bool supplied_by_mechanic = false;
    int paid_cost = 0;
    int mount_level = 0;
};

class vehicle_part_install_service_activity_actor : public wait_activity_actor
{
    public:
        vehicle_part_install_service_activity_actor( time_duration initial_wait_time,
                character_id mechanic_id, const tripoint_abs_ms &vehicle_pos,
                std::string vehicle_snapshot, const point_rel_ms &mount, const vpart_id &part_id,
                item &&reserved_part, bool supplied_by_mechanic, int paid_cost,
                std::string variant, int direction_degrees, bool disable_flyable ) :
            wait_activity_actor( initial_wait_time ), mechanic_id( mechanic_id ),
            vehicle_pos( vehicle_pos ), vehicle_snapshot( std::move( vehicle_snapshot ) ),
            part_id( part_id ),
            variant( std::move( variant ) ), direction_degrees( direction_degrees ),
            disable_flyable( disable_flyable ) {
            entries.push_back( { mount, std::move( reserved_part ), supplied_by_mechanic, paid_cost } );
        }

        vehicle_part_install_service_activity_actor( time_duration initial_wait_time,
                character_id mechanic_id, const tripoint_abs_ms &vehicle_pos,
                std::string vehicle_snapshot, const vpart_id &part_id,
                std::vector<vehicle_part_install_service_entry> entries,
                std::string variant, int direction_degrees, bool disable_flyable ) :
            wait_activity_actor( initial_wait_time ), mechanic_id( mechanic_id ),
            vehicle_pos( vehicle_pos ), vehicle_snapshot( std::move( vehicle_snapshot ) ),
            part_id( part_id ), entries( std::move( entries ) ),
            variant( std::move( variant ) ), direction_degrees( direction_degrees ),
            disable_flyable( disable_flyable ) {}

        static bool can_install_order( map &here, const vehicle &target, const vpart_id &part_id,
                                       const std::vector<vehicle_part_install_service_entry> &entries );

        void start( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_PART_INSTALL_SERVICE(
                "ACT_VEHICLE_PART_INSTALL_SERVICE" );
            return ACT_VEHICLE_PART_INSTALL_SERVICE;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_part_install_service_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        character_id mechanic_id;
        tripoint_abs_ms vehicle_pos;
        std::string vehicle_snapshot;
        vpart_id part_id;
        std::vector<vehicle_part_install_service_entry> entries;
        std::string variant;
        int direction_degrees = 0;
        bool disable_flyable = false;
        bool settled = false;

        void settle_failed_order( Character &who, const std::string &status );
        explicit vehicle_part_install_service_activity_actor() = default;
};

class vehicle_part_remove_service_activity_actor : public wait_activity_actor
{
    public:
        vehicle_part_remove_service_activity_actor( time_duration initial_wait_time,
                character_id mechanic_id, const tripoint_abs_ms &vehicle_pos,
                std::string vehicle_snapshot, int part_index, int paid_cost,
                const tripoint_abs_ms &output_pos, bool disable_flyable ) :
            wait_activity_actor( initial_wait_time ), mechanic_id( mechanic_id ),
            vehicle_pos( vehicle_pos ), vehicle_snapshot( std::move( vehicle_snapshot ) ),
            part_index( part_index ), paid_cost( paid_cost ), output_pos( output_pos ),
            disable_flyable( disable_flyable ) {}

        void start( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_PART_REMOVE_SERVICE(
                "ACT_VEHICLE_PART_REMOVE_SERVICE" );
            return ACT_VEHICLE_PART_REMOVE_SERVICE;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_part_remove_service_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        character_id mechanic_id;
        tripoint_abs_ms vehicle_pos;
        std::string vehicle_snapshot;
        int part_index = -1;
        int paid_cost = 0;
        tripoint_abs_ms output_pos;
        bool disable_flyable = false;

        void settle_failed_order( Character &who, const std::string &status );
        explicit vehicle_part_remove_service_activity_actor() = default;
};

class wait_weather_activity_actor : public wait_activity_actor
{

    public:
        wait_weather_activity_actor() = default;

        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_WAIT_WEATHER( "ACT_WAIT_WEATHER" );
            return ACT_WAIT_WEATHER;
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wait_weather_activity_actor>( *this );
        }

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_WAIT_SERVICE_H
