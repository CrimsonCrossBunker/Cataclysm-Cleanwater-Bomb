#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_MINING_DAILY_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_MINING_DAILY_H

#include "activities/actor_defs_common.h"
#include "item.h"
#include "activities/actor_defs_study_loot.h"


/**
* This activity handles electronic file browsing/transferring for electronic devices.
* On a per-turn basis:
* e-devices are "booted" until success or failure.
* for each e-device, e-files are processed until success or failure.
* See related functions: iuse::efiledevice, game_menus::inv::edevice_select/efile_select
*/
class efile_activity_actor : public activity_actor
{
    public:
        explicit efile_activity_actor() = default;
        /**
        * @param action_type - which sub-activity to do
        * @param combo_type - which sub-activity to do immediately after action_type
        * @param used_edevice - the edevice used from iuse::efiledevice
        * @param target_edevices - all e-devices to perform e-file operation with
        * @param selected_efiles - if provided, action only uses the given files
        */
        explicit efile_activity_actor(
            const item_location &used_edevice,
            const std::vector<item_location> &target_edevices,
            const std::vector<item_location> &selected_efiles,
            efile_action action_type,
            efile_combo combo_type
        ) : used_edevice( used_edevice ),
            target_edevices( target_edevices ), selected_efiles( selected_efiles ),
            action_type( action_type ), combo_type( combo_type ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_E_FILE( "ACT_E_FILE" );
            return ACT_E_FILE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<efile_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        //TODO: base all of these constants on actual statistics?
        /** Abstract flat time to look at a file's filename and extension,
        determine whether it's junk or not, and open it to verify its contents */
        static constexpr time_duration time_per_browsed_efile = 15_seconds;
        /** One charge consumed per 4 minutes*/
        static constexpr time_duration charge_per_transfer_time = 4_minutes;
        /** One charge consumed per 32 files (8 minutes) */
        static constexpr time_duration charge_per_browse_time = time_per_browsed_efile * 32;
        /** Time required to boot an e-device */
        static constexpr time_duration device_bootup_time = 10_seconds;
        /** Generic local file transfer speed */
        static constexpr units::ememory local_etransfer_rate = 200_MB;

        /** Converts `efile_action` enum to human-readable string
        * @param extended - for move/copy actions, e.g. "move files onto" */
        static std::string efile_action_name( efile_action action_type, bool past_tense = false,
                                              bool extended = false );
        /** Returns if the action automatically excludes the used e-device with its target e-devices */
        static bool efile_action_exclude_used( efile_action action_type );
        /** Returns if the action is moving files from an e-device */
        static bool efile_action_is_from( efile_action action_type );
        /** Returns if we can skip transfering this file because a copy of it already exists */
        static bool efile_skip_copy( const efile_transfer &transfer, const item &efile );
        /** Returns time needed to process the given file with the given transfer */
        static time_duration efile_processing_time( const item_location &efile,
                const efile_transfer &transfer,
                efile_action action_type, Character &who, bool computer_low_skill );
        /** Returns time needed to process all given e-devices with the given transfer */
        static time_duration total_processing_time( const item_location &used_edevice,
                const std::vector<item_location> &currently_processed_edevices,
                const std::vector<item_location> &selected_efiles,
                efile_action action_type, Character &who, bool computer_low_skill );
        /** Returns the effective electronic transfer rate with `external_transfer_rate` factored in */
        static units::ememory current_etransfer_rate( Character &who, const efile_transfer &transfer,
                const item_location &efile );
        /** Returns all e-files on this device that are in the filter_files list,
        * and removes matching efiles from filter_files list
        * @param filter_files list of e-files to use, usually selected_files */
        static std::vector<item_location> filter_edevice_efiles( const item_location &edevice,
                std::vector<item_location> &filter_files );
        /** Returns the most optimal estorage (if needed) for improving transfer speed given the two edevices provided */
        static item_location find_external_transfer_estorage( Character &p,
                const item_location &efile, const item_location &ed1, const item_location &ed2 );
        /** Returns whether the given edevice can process files (expand later if needed) */
        static bool edevice_has_use( const item *edevice );
        enum edevice_compatible {
            ECOMPAT_NONE,
            ECOMPAT_SLOW,
            ECOMPAT_FAST
        };
        /** Returns the given edevices' compatibility type based on their itypes and e_port_banned */
        static edevice_compatible edevices_compatible( const item_location &ed1, const item_location &ed2 );
        static edevice_compatible edevices_compatible( const item &ed1, const item &ed2 );
    private:
        item_location used_edevice;
        std::vector<item_location> target_edevices;
        /** Held for combo activity */
        std::vector<item_location> target_edevices_copy;
        /** e-files that have yet to be processed, across all devices */
        std::vector<item_location> selected_efiles;
        efile_action action_type = EF_INVALID;
        efile_combo combo_type = COMBO_NONE;
        /** e-files currently processed on current e-device */
        std::vector<item_location> currently_processed_efiles;
        /** How many e-devices this activity started with. */
        int target_edevices_count = 0;
        /** How many e-devices this activity has successfully processed so far. */
        int processed_edevices = 0;
        /** How many e-devices this activity has failed to process so far. */
        int failed_edevices = 0;
        /** How many e-files this activity has successfully processed so far. */
        int processed_efiles = 0;
        /** How many e-files this activity has failed to process so far. */
        int failed_efiles = 0;
        /** Have we started processing e-devices? */
        bool started_processing = false;
        /** Have we finished processing e-devices? */
        bool done_processing = false;
        /** Have we finished booting the current e-device? */
        bool next_edevice_booted = false;
        /** actor computer skill < 1 */
        bool computer_low_skill = false;
        /** How many turns left on this e-device until it is fully proccessed.
        If empty, no e-device is currently being processed */
        std::optional<int> turns_left_on_current_edevice;
        /** How many turns left on this file until it is fully proccessed. */
        int turns_left_on_current_efile = 0;

        void start_processing_next_edevice();
        void start_processing_next_efile( player_activity &/*act*/, Character &who );
        void failed_processing_current_edevice();
        void completed_processing_current_edevice();
        void failed_processing_current_efile( player_activity &act, Character &who );
        /** Action upon completing processing an e-file (depends on action_type) */
        void completed_processing_current_efile( player_activity &/*act*/, Character &who );

        item_location &get_currently_processed_edevice();
        item_location &get_currently_processed_efile();
        bool processed_edevices_remain() const;
        bool processed_efiles_remain() const;

        /** Segway to the next player activity for a combo type */
        void combo_next_activity( Character &who );
        time_duration charge_time( efile_action action_type );
};

enum atm_options : int {
    cancel,
    // these have no do_turn, only finish
    purchase_card,
    deposit_money,
    withdraw_money,
    // these have do_turn
    exchange_cash,
    transfer_all_money
};

// all items for ATMs are automatically obtained through the inventory cache
class atm_activity_actor : public activity_actor
{
    public:
        explicit atm_activity_actor( atm_options option_selected, int cash_amount = 0 ) :
            option_selected( option_selected ), cash_amount( cash_amount ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_ATM( "ACT_ATM" );
            return ACT_ATM;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<atm_activity_actor>( *this );
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        atm_activity_actor() = default;
        atm_options option_selected;
        // for deposit/withdrawal only
        int cash_amount;
};

class fish_activity_actor : public activity_actor
{
    public:
        fish_activity_actor() = default;
        fish_activity_actor( const item_location &fishing_rod,
                             const std::unordered_set<tripoint_abs_ms> &fishing_zone,
                             time_duration fishing_duration ) :
            fishing_rod( fishing_rod ), fishing_zone( fishing_zone ), fishing_duration( fishing_duration ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_FISH( "ACT_FISH" );
            return ACT_FISH;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<fish_activity_actor>( *this );
        }
        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        item_location fishing_rod;
        std::unordered_set<tripoint_abs_ms> fishing_zone;
        time_duration fishing_duration;
};

class target_practice_activity_actor : public activity_actor
{
    public:
        target_practice_activity_actor() = default;

        const activity_id &get_type() const override {
            static const activity_id ACT_TARGET_PRACTICE( "ACT_TARGET_PRACTICE" );
            return ACT_TARGET_PRACTICE;
        }

        // return false if fails
        bool check_character( Character &who );
        // return false if fails
        bool get_gun( Character &who );
        // return false if fails
        bool check_character_and_gun( Character &who );
        // return false if fails
        bool get_round_qty();
        // return false if fails
        bool get_trajectory( Character &who );

        bool check_target_valid( Character &who );

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<target_practice_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override;

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        item_location gun_loc;
        tripoint_abs_ms target_position;
        int rounds_planned = -1;
        int rounds_fired = 0;
        int delay_between_shots = 0;
        character_id coach_id;
        bool is_spinner_target = false;
        bool trajectory_chosen = false; // NOLINT(cata-serialize)
        bool setup_complete = false; // NOLINT(cata-serialize)

        bool finish_setup( player_activity &act, Character &who );
        bool check_weapon_valid( Character &who );
        // todo: when activity within activity will be possible, switch to reload_activity_actor
        bool attempt_reload( Character &who );
        void fire_shot( Character &who, player_activity &act );
        void show_flavor_message( Character &who, float effective_skill ) const;
        npc *find_coach( Character &who, const skill_id &weapon_skill );
        void apply_coaching( Character &who, const skill_id &weapon_skill );
        void apply_skill_modifiers( Character &who, const skill_id &weapon_skill,
                                    float effective_skill ) const;
};

class migration_cancel_activity_actor : public activity_actor
{
    public:
        migration_cancel_activity_actor() = default;
        explicit migration_cancel_activity_actor( activity_id migrated_id ) : migrated_id( migrated_id ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
            return ACT_MIGRATION_CANCEL;
        }

        void start( player_activity &, Character & ) override {}
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {}

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<migration_cancel_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        // some migrated activities need to revert behavior
        // e.g. effects set by an activity
        void revert( player_activity &, Character &who );

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        activity_id migrated_id = activity_id::NULL_ID();
};

class mine_activity_actor : public activity_actor
{
    public:
        mine_activity_actor() = default;
        mine_activity_actor( const item_location &mining_tool,
                             const tripoint_abs_ms &mined_location, time_duration mining_duration ) :
            mining_tool( mining_tool ), mined_location( mined_location ), mining_duration( mining_duration ) {};

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override = 0;
        void finish( player_activity &act, Character &who ) override;

        //TODO: This is only for pickaxes and shouldn't be handled so specifically here
        virtual void mining_strain( Character & ) {};

        std::unique_ptr<activity_actor> clone() const override = 0;
        void serialize( JsonOut &jsout ) const override;
        // extending classes must implement static deserialize
        JsonObject deserialize_base( JsonValue &jsin );

    protected:
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        item_location mining_tool;
        tripoint_abs_ms mined_location;
        time_duration mining_duration;
        std::optional<tool_activity_target> owned_target;
};

class pickaxe_activity_actor : public mine_activity_actor
{
    public:
        using mine_activity_actor::mine_activity_actor;
        const activity_id &get_type() const override {
            static const activity_id ACT_PICKAXE( "ACT_PICKAXE" );
            return ACT_PICKAXE;
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<pickaxe_activity_actor>( *this );
        }
        void mining_strain( Character &who ) override;
        void do_turn( player_activity &, Character & ) override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class jackhammer_activity_actor : public mine_activity_actor
{
    public:
        using mine_activity_actor::mine_activity_actor;
        const activity_id &get_type() const override {
            static const activity_id ACT_JACKHAMMER( "ACT_JACKHAMMER" );
            return ACT_JACKHAMMER;
        }
        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<jackhammer_activity_actor>( *this );
        }
        void do_turn( player_activity &, Character & ) override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class open_gate_activity_actor : public activity_actor
{
    private:
        int moves_total;
        tripoint_bub_ms placement;

        /**
         * @pre @p other is a open_gate_activity_actor
         */
        bool can_resume_with_internal( const activity_actor &other, const Character & ) const override {
            const open_gate_activity_actor &og_actor = static_cast<const open_gate_activity_actor &>( other );
            return placement == og_actor.placement;
        }

    public:
        open_gate_activity_actor( int gate_moves, const tripoint_bub_ms &gate_placement ) :
            moves_total( gate_moves ), placement( gate_placement ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_OPEN_GATE( "ACT_OPEN_GATE" );
            return ACT_OPEN_GATE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<open_gate_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

// open a terrain, furniture, or vehicle tile if possible
class open_tile_activity_actor : public activity_actor
{
    public:
        open_tile_activity_actor() = default;
        explicit open_tile_activity_actor( std::optional<tripoint_bub_ms> tile_location ) : tile_location(
                tile_location ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_OPEN_TILE( "ACT_OPEN_TILE" );
            return ACT_OPEN_TILE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<open_tile_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        std::optional<tripoint_bub_ms> tile_location;
        open_tile_result open_success = open_tile_result::OPEN_FAIL;
        int opened_vehicle_part = -1;
};

// close a terrain, furniture, or vehicle tile if possible
class close_tile_activity_actor : public activity_actor
{
    public:
        close_tile_activity_actor() = default;
        // Network prediction and replay require the checked result immediately.
        static bool close_immediately( Character &who, const tripoint_bub_ms &target );
        explicit close_tile_activity_actor( tripoint_bub_ms tile_location ) : tile_location(
                tile_location ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CLOSE_TILE( "ACT_CLOSE_TILE" );
            return ACT_CLOSE_TILE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<close_tile_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        tripoint_bub_ms tile_location;
        close_tile_result close_success = close_tile_result::CLOSE_FAIL;
        int closed_vehicle_part = -1;
        std::optional<tripoint_abs_ms> target_location;
        int64_t vehicle_uid = 0;
        int64_t part_uid = 0;
};

class consume_activity_actor : public activity_actor
{
    private:
        item_location consume_location;
        item consume_item;
        bool was_canceled = false;
        bool server_owned = false;
        bool view_only = false;
        bool allow_consequences = false;
        bool allow_theft = false;
        item_source owned_source;
        std::optional<faction_id> vehicle_owner;
        std::optional<ground_food_target> ground_continuation;
        // whether to show the consume menu after this activity finishes
        bool reprompt_consume_menu = false;

        /**
         * @pre @p other is a consume_activity_actor
         */
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
    public:
        explicit consume_activity_actor( const item_location &consume_location,
                                         bool reprompt_consume_menu = false, bool owned = false,
                                         bool consequences = false, bool theft = false ) :
            consume_location( consume_location ), server_owned( owned ),
            allow_consequences( consequences ), allow_theft( theft ),
            reprompt_consume_menu( reprompt_consume_menu ) {}

        consume_activity_actor( item_source source, faction_id owner, bool consequences, bool theft ) :
            server_owned( true ), allow_consequences( consequences ), allow_theft( theft ),
            owned_source( std::move( source ) ), vehicle_owner( std::move( owner ) ) {}

        explicit consume_activity_actor( const item &consume_item, bool reprompt_consume_menu = false ) :
            consume_item( consume_item ), reprompt_consume_menu( reprompt_consume_menu ) {}

        consume_activity_actor( const item &food, const ground_food_target &continuation,
                                bool consequences ) :
            consume_item( food ), allow_consequences( consequences ), ground_continuation( continuation ) {}

        const std::optional<ground_food_target> &ground_food_after_harvest() const {
            return ground_continuation;
        }

        const activity_id &get_type() const override {
            static const activity_id ACT_CONSUME( "ACT_CONSUME" );
            return ACT_CONSUME;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override;
        static consume_activity_actor client_view( bool reprompt = false );
        bool should_reprompt() const {
            return reprompt_consume_menu;
        }
        bool is_server_owned() const override {
            return server_owned;
        }
        bool is_client_view() const override {
            return view_only;
        }
        bool should_reprompt_client_view() const override {
            return view_only && reprompt_consume_menu;
        }
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        bool consumes_vehicle_water() const;
        std::optional<tripoint_abs_ms> ground_source() const;
        bool prepare_owned_turn( Character &who );
        void finish( player_activity &act, Character & ) override;
        void canceled( player_activity &, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<consume_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class try_sleep_activity_actor : public activity_actor
{
    private:
        bool disable_query = false;
        time_duration duration;

    public:
        /*
         * @param dur Total duration, from when the character starts
         * trying to fall asleep toexplicit explicit when they're supposed to wake up
         */
        explicit try_sleep_activity_actor( const time_duration &dur ) : duration( dur ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_TRY_SLEEP( "ACT_TRY_SLEEP" );
            return ACT_TRY_SLEEP;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &, Character &who ) override;

        void query_keep_trying( player_activity &act, Character &who );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<try_sleep_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_MINING_DAILY_H
