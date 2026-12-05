#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_02_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_02_H

#include "activities/actor_defs_common.h"


class aim_activity_actor : public activity_actor
{
    private:
        std::optional<item> fake_weapon;
        int64_t turret_vehicle_id = 0;
        int64_t turret_gun_id = 0;
        unsigned int bionic_uid = 0;
        int64_t bionic_weapon_source = 0;
        std::vector<tripoint_bub_ms> fin_trajectory;

    public:
        std::string action;
        int burst_rounds = 0; // Confirmed rounds while an aim-and-fire action is pending.
        bool sweeping = false;
        std::optional<tripoint_abs_ms> sweep_end;
        int sweep_speed = 0;
        int aif_duration = 0; // Counts aim-and-fire duration
        bool aiming_at_critter = false; // Whether aiming at critter or a tile
        bool should_unload_RAS = false;
        bool snap_to_target = false;
        /* Item location for RAS weapon reload */
        item_location reload_loc;
        bool shifting_view = false;
        tripoint_rel_ms initial_view_offset;
        bool initial_view_offset_captured = false;
        /** Target UI requested to abort aiming */
        bool aborted = false;
        /** if true abort if no targets are available when re-entering aiming ui after shooting */
        bool abort_if_no_targets = false;
        /**
         * Target UI requested to abort aiming and reload weapon
         * Implies aborted = true
         */
        bool reload_requested = false;
        /**
         * A friendly creature may enter line of fire during aim-and-shoot,
         * and that generates a warning to proceed/abort. If player decides to
         * proceed, that creature is saved in this vector to prevent the same warning
         * from popping up on the following turn(s).
         */
        std::vector<weak_ptr_fast<Creature>> acceptable_losses; // NOLINT(cata-serialize)

        aim_activity_actor() = default;

        /** Aiming wielded gun */
        static aim_activity_actor use_wielded( bool sweeping = false );
        static aim_activity_actor reaim_turret( int64_t vehicle_id, int64_t gun_id );

        /** Aiming fake gun provided by a bionic */
        static aim_activity_actor use_bionic( const item &fake_gun, unsigned int uid );

        /** Aiming fake gun provided by a mutation */
        static aim_activity_actor use_mutation( const item &fake_gun );

        const activity_id &get_type() const override {
            static const activity_id ACT_AIM( "ACT_AIM" );
            return ACT_AIM;
        }

        void start( player_activity &act, Character &who ) override;
        bool check_gun_ability_to_shoot( Character &who, item &it );
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<aim_activity_actor>( *this );
        }
        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        item_location get_weapon(); // STEP3-LEGACY-WRAPPER (LF-ONLY)
        item_location get_weapon( Character &who );
        unsigned int bionic_source() const {
            return bionic_uid;
        }
        void update_bionic_weapon( unsigned int uid, const item &weapon );
        bool resolve_aim_weapon( Character &who, item_location &out ) override;
        bool apply_bionic_weapon_preview( unsigned int uid, const item &preview ) override;
        void restore_view( Character &who ) const;
        // Load/unload a RELOAD_AND_SHOOT weapon
        bool load_RAS_weapon( Character &you );
        void unload_RAS_weapon( Character &you );
};

class autodrive_activity_actor : public activity_actor
{
    private:
        // The player's vehicle, updated at the very start.
        // Will be updated again if, e.g., the player gets unboarded,
        // to make sure the pointer is still valid; the pointer might be invalid due to summoning despawn.
        vehicle *player_vehicle = nullptr;

        // Update player_vehicle; will set it to nullptr if the player no longer has a vehicle.
        void update_player_vehicle( Character & );

    public:
        autodrive_activity_actor() = default;

        const activity_id &get_type() const override {
            static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
            return ACT_AUTODRIVE;
        }

        void start( player_activity &, Character & ) override;
        void do_turn( player_activity &, Character & ) override;
        void canceled( player_activity &, Character & ) override;
        void finish( player_activity &act, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<autodrive_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class bash_activity_actor : public activity_actor
{
    private:
        tripoint_bub_ms target;
        std::optional<tripoint_abs_ms> owned_target;
        tripoint_abs_ms origin;
        character_id operator_id;
        ter_str_id terrain;
        furn_str_id furniture;
        int64_t vehicle = 0;
        bool allow_vehicle_theft = false;
        bool awaiting_confirmation = false;

    public:
        explicit bash_activity_actor( const tripoint_bub_ms &where ) : target( where ) {}
        bash_activity_actor( const Character &who, const tripoint_abs_ms &where,
                             const ter_str_id &terrain, const furn_str_id &furniture, int64_t vehicle,
                             bool allow_vehicle_theft );

        bool can_smash_at( const Character &who, map &here ) const;
        const std::optional<tripoint_abs_ms> &work_location() const {
            return owned_target;
        }
        bool needs_confirmation() const {
            return awaiting_confirmation;
        }
        void confirm_continuation() {
            awaiting_confirmation = false;
        }

        const activity_id &get_type() const override {
            static const activity_id ACT_BASH( "ACT_BASH" );
            return ACT_BASH;
        };

        void start( player_activity &, Character & ) override {}
        void canceled( player_activity &, Character & ) override {}
        void finish( player_activity &, Character & ) override {}

        void do_turn( player_activity &, Character & ) override;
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
            return std::make_unique<bash_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class contextual_action_activity_actor : public activity_actor
{
    private:
        tripoint_abs_ms target;
        std::vector<action_id> actions;
        size_t next_action = 0;

    public:
        contextual_action_activity_actor( const tripoint_abs_ms &target,
                                          std::vector<action_id> actions,
                                          size_t next_action = 0 ) :
            target( target ), actions( std::move( actions ) ), next_action( next_action ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CONTEXTUAL_ACTION( "ACT_CONTEXTUAL_ACTION" );
            return ACT_CONTEXTUAL_ACTION;
        }

        void start( player_activity &, Character & ) override {}
        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &, Character & ) override {}

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<contextual_action_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class gunmod_remove_activity_actor : public activity_actor
{
    private:
        int moves_total;
        item_location gun;
        int gunmod_idx;

    public:
        bool reopen_menu = false;

        gunmod_remove_activity_actor(
            int moves_total,
            const item_location &gun,
            int gunmod_idx
        ) : moves_total( moves_total ), gun( gun ), gunmod_idx( gunmod_idx ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_GUNMOD_REMOVE( "ACT_GUNMOD_REMOVE" );
            return ACT_GUNMOD_REMOVE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<gunmod_remove_activity_actor>( *this );
        }

        static bool gunmod_unload( Character &who, item &gunmod );
        static void gunmod_remove( Character &who, item &gun, item &mod );

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class hacksaw_activity_actor : public activity_actor
{
    public:
        explicit hacksaw_activity_actor( const tripoint_bub_ms &target,
                                         const item_location &tool ) : target( target ), tool( tool ) {};
        explicit hacksaw_activity_actor( const tripoint_bub_ms &target, const itype_id &type,
                                         const tripoint_bub_ms &veh_pos ) : target( target ), type( type ), veh_pos( veh_pos ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_HACKSAW( "ACT_HACKSAW" );
            return ACT_HACKSAW;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &/*act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        float exertion_level() const override;
        int get_tool_quality() const;
        void bind_owned_work( Character &who, const tripoint_abs_ms &position,
                              const mounted_tool_source *source = nullptr );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<hacksaw_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        std::optional<int> remaining_moves_on_resume() const override {
            return moves_left;
        }

        int moves_left = 0;
        // debugmsg causes a backtrace when fired during cata_test
        bool testing = false;  // NOLINT(cata-serialize)
    private:
        tripoint_bub_ms target;
        item_location tool;
        std::optional<itype_id> type;
        std::optional<tripoint_bub_ms> veh_pos;
        std::optional<tool_activity_target> owned_target;
        std::optional<mounted_tool_source> mounted;
        int quality_at_start = 0;
        bool powered = false;

        bool continue_work( player_activity &act, Character &who );

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;

        void set_resume_values_internal( const activity_actor &other,
                                         const Character &/*who*/ ) override;
};

class hacking_activity_actor : public activity_actor
{
    public:
        explicit hacking_activity_actor( const item_location &tool ): tool( tool ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_HACKING( "ACT_HACKING" );
            return ACT_HACKING;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<hacking_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        item_location tool;
};

class bookbinder_copy_activity_actor: public activity_actor
{
    private:
        item_location book_binder;
        recipe_id rec_id;
        int pages = 0;

    public:

        bookbinder_copy_activity_actor() = default;
        bookbinder_copy_activity_actor(
            const item_location &book_binder,
            const recipe_id &rec_id
        ) : book_binder( book_binder ), rec_id( rec_id ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_BINDER_COPY_RECIPE( "ACT_BINDER_COPY_RECIPE" );
            return ACT_BINDER_COPY_RECIPE;
        }

        bool can_resume_with_internal( const activity_actor &other, const Character & ) const override {
            const bookbinder_copy_activity_actor &act = static_cast<const bookbinder_copy_activity_actor &>
                ( other );
            return rec_id == act.rec_id && book_binder == act.book_binder;
        }

        static int pages_for_recipe( const recipe &r ) {
            return 1 + r.difficulty / 2;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character &p ) override;
        void finish( player_activity &act, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<bookbinder_copy_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class hotwire_car_activity_actor : public activity_actor
{
    private:
        int moves_total;

        // Control position plus persistent identity; old saves bind on first use.
        tripoint_abs_ms target;
        int64_t vehicle_id = 0;
        vehicle *target_vehicle( Character &who );

        bool can_resume_with_internal( const activity_actor &other, const Character & ) const override {
            const hotwire_car_activity_actor &a = static_cast<const hotwire_car_activity_actor &>( other );
            return target == a.target && vehicle_id == a.vehicle_id && moves_total == a.moves_total;
        }

    public:
        hotwire_car_activity_actor( int moves_total,
                                    const tripoint_abs_ms &target, int64_t vehicle_id = 0 ): moves_total( moves_total ),
            target( target ), vehicle_id( vehicle_id ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_HOTWIRE_CAR( "ACT_HOTWIRE_CAR" );
            return ACT_HOTWIRE_CAR;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<hotwire_car_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class glide_activity_actor : public activity_actor
{
    private:
        character_id operator_id;
        std::optional<tripoint_abs_ms> expected_position;
        std::optional<tripoint_abs_ms> entry_position;
        int jump_direction = -1;
        int glide_distance = 0;
        int moved_tiles = 0;
        int moves_total = to_moves<int>( 1_seconds );
        explicit glide_activity_actor() = default;
        bool bind_operator( Character &who );

    public:
        explicit glide_activity_actor( const Character &who, const tripoint_abs_ms &ledge,
                                       int jump_direction, int glide_distance );

        const activity_id &get_type() const override {
            static const activity_id ACT_GLIDE( "ACT_GLIDE" );
            return ACT_GLIDE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<glide_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &input );
};

// Creature::longpull(), but with a waiting period
class pull_creature_activity_actor : public activity_actor
{
    private:
        time_duration initial_moves; // NOLINT(cata-serialize)
        trait_id mutation_pulling;
        explicit pull_creature_activity_actor() = default;

    public:
        explicit pull_creature_activity_actor( time_duration initial_moves, trait_id mutation_pulling )
            : initial_moves( initial_moves ), mutation_pulling( mutation_pulling ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_PULL_CREATURE( "ACT_PULL_CREATURE" );
            return ACT_PULL_CREATURE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<pull_creature_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class bikerack_racking_activity_actor : public activity_actor
{
    private:
        int moves_total = to_moves<int>( 5_minutes );
        tripoint_bub_ms parent_vehicle_pos;
        tripoint_bub_ms racked_vehicle_pos;
        std::vector<int> racks;

        explicit bikerack_racking_activity_actor() = default;
    public:
        explicit bikerack_racking_activity_actor( const vehicle &parent_vehicle,
                const vehicle &racked_vehicle, const std::vector<int> &racks );

        const activity_id &get_type() const override {
            static const activity_id ACT_BIKERACK_RACKING( "ACT_BIKERACK_RACKING" );
            return ACT_BIKERACK_RACKING;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<bikerack_racking_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class bikerack_unracking_activity_actor : public activity_actor
{
    private:
        int moves_total = to_moves<int>( 5_minutes );
        tripoint_bub_ms parent_vehicle_pos;
        std::vector<int> parts;
        std::vector<int> racks;

        explicit bikerack_unracking_activity_actor() = default;
    public:
        explicit bikerack_unracking_activity_actor( const vehicle &parent_vehicle,
                const std::vector<int> &parts, const std::vector<int> &racks );

        const activity_id &get_type() const override {
            static const activity_id ACT_BIKERACK_UNRACKING( "ACT_BIKERACK_UNRACKING" );
            return ACT_BIKERACK_UNRACKING;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<bikerack_unracking_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

// the act of (un)installing a CBM into a subject through surgery (operation)
// TODO: split into two separate actors for uninstall/install?
class bionic_operation_activity_actor : public activity_actor
{
    public:
        const activity_id &get_type() const override {
            static const activity_id ACT_OPERATION( "ACT_OPERATION" );
            return ACT_OPERATION;
        }
        //install
        bionic_operation_activity_actor( bool installing, int operation_success, bool operation_autodoc,
                                         int operation_skill, int operation_difficulty, bionic_id installed_bionic,
                                         bionic_uid uninstalled_bionic, const std::string &installer_name = std::string(),
                                         const std::optional<item> &source_item = std::nullopt ) :
            installing( installing ), operation_success( operation_success ),
            operation_autodoc( operation_autodoc ), operation_skill( operation_skill ),
            operation_difficulty( operation_difficulty ), installed_bionic( installed_bionic ),
            uninstalled_bionic( uninstalled_bionic ), installer_name( installer_name ),
            source_item( source_item ) {};

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<bionic_operation_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        explicit bionic_operation_activity_actor() = default;

        bool installing;
        // see Character::bionics_uninstall_failure
        int operation_success;
        bool operation_autodoc;
        int operation_skill;
        int operation_difficulty;
        bionic_id installed_bionic;
        bionic_uid uninstalled_bionic;
        std::string installer_name;
        std::optional<item> source_item;
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_02_H
