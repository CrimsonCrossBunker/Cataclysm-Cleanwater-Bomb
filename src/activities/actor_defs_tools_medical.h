#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_TOOLS_MEDICAL_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_TOOLS_MEDICAL_H

#include "activities/actor_defs_common.h"


class invoke_item_activity_actor : public activity_actor
{
    public:
        invoke_item_activity_actor( item_location item, std::string method ) :
            item( std::move( item ) ),
            method( std::move( method ) ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_INVOKE_ITEM( "ACT_INVOKE_ITEM" );
            return ACT_INVOKE_ITEM;
        }

        void start( player_activity &, Character & ) override {};
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<invoke_item_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );

    private:
        item_location item;
        std::string method;
};

class chop_logs_activity_actor : public activity_actor
{
    public:
        chop_logs_activity_actor() = default;
        chop_logs_activity_actor( int moves, const item_location &tool,
                                  std::optional<owned_tool_activity_source> owned_source = std::nullopt ) :
            moves( moves ), tool( tool ), source( std::move( owned_source ) ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CHOP_LOGS( "ACT_CHOP_LOGS" );
            return ACT_CHOP_LOGS;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<chop_logs_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        bool continue_work( player_activity &act, Character &who );
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        int moves = 0;
        item_location tool;
        std::optional<owned_tool_activity_source> source;
};

class chop_planks_activity_actor : public activity_actor
{
    public:
        chop_planks_activity_actor() = default;
        explicit chop_planks_activity_actor( int moves ) : moves( moves ) {}
        chop_planks_activity_actor( Character &who, const item_location &tool, bool automatic );

        const activity_id &get_type() const override {
            static const activity_id ACT_CHOP_PLANKS( "ACT_CHOP_PLANKS" );
            return ACT_CHOP_PLANKS;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<chop_planks_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        bool continue_work( player_activity &act, Character &who );
        int moves = 0;
        character_id operator_id;
        std::optional<tripoint_abs_ms> origin;
        std::optional<item_source> tool;
        bool automatic = false;
};

class chop_tree_activity_actor : public activity_actor
{
    public:
        chop_tree_activity_actor() = default;
        chop_tree_activity_actor( int moves, const item_location &tool, bool automatic = false,
                                  std::optional<owned_tool_activity_source> owned_source = std::nullopt ) :
            moves( moves ), tool( tool ), source( std::move( owned_source ) ), automatic( automatic ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CHOP_TREE( "ACT_CHOP_TREE" );
            return ACT_CHOP_TREE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        bool ready_to_finish() const override {
            return direction.has_value();
        }
        bool pending_direction() const {
            return waiting_for_direction;
        }
        bool apply_direction( Character &who, const tripoint_rel_ms &choice );
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<chop_tree_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        bool continue_work( player_activity &act, Character &who );
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        int moves = 0;
        item_location tool;
        std::optional<owned_tool_activity_source> source;
        bool automatic = false;
        bool waiting_for_direction = false;
        std::optional<tripoint_rel_ms> direction;
};

class churn_activity_actor : public activity_actor
{
    public:
        churn_activity_actor() = default;
        churn_activity_actor( int moves, const item_location &tool,
                              std::optional<owned_tool_activity_source> owned_source = std::nullopt ) :
            moves( moves ), tool( tool ), source( std::move( owned_source ) ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CHURN( "ACT_CHURN" );
            return ACT_CHURN;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<churn_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        bool continue_work( player_activity &act, Character &who );
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        int moves = 0;
        item_location tool;
        std::optional<owned_tool_activity_source> source;
};

class fertilize_plant_activity_actor : public activity_actor
{
    public:
        fertilize_plant_activity_actor( time_duration initial_moves, const map &here,
                                        const tripoint_bub_ms &plant_position,
                                        itype_id fertilizer );

        const activity_id &get_type() const override {
            static const activity_id ACT_FERTILIZE_PLANT( "ACT_FERTILIZE_PLANT" );
            return ACT_FERTILIZE_PLANT;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<fertilize_plant_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        fertilize_plant_activity_actor() = default;
        time_duration initial_moves = 10_seconds;
        tripoint_abs_ms plant_position;
        itype_id fertilizer;
        character_id operator_id;
        std::optional<tool_activity_target> target;
        std::optional<item_source> seed_source;
        bool continue_work( player_activity &act, Character &who );
};

class hand_crank_activity_actor : public activity_actor
{
    public:
        hand_crank_activity_actor() = default;
        hand_crank_activity_actor( time_duration initial_moves, const item_location &hand_crank_tool ) :
            initial_moves( initial_moves ), hand_crank_tool( hand_crank_tool ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_HAND_CRANK( "ACT_HAND_CRANK" );
            return ACT_HAND_CRANK;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<hand_crank_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        time_duration initial_moves; // NOLINT(cata-serialize)
        item_location hand_crank_tool;
};

class clear_rubble_activity_actor : public activity_actor
{
    public:
        clear_rubble_activity_actor() = default;
        explicit clear_rubble_activity_actor( int moves,
                                              std::optional<tripoint_abs_ms> target = std::nullopt ) :
            moves( moves ), target( target ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_CLEAR_RUBBLE( "ACT_CLEAR_RUBBLE" );
            return ACT_CLEAR_RUBBLE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<clear_rubble_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        int moves = 0;
        std::optional<tripoint_abs_ms> target;
};

class disable_activity_actor : public activity_actor
{
    public:
        disable_activity_actor() = default;
        disable_activity_actor( const tripoint_bub_ms &target, int moves_total,
                                bool reprogram ) : target( target ), moves_total( moves_total ), reprogram( reprogram ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_DISABLE( "ACT_DISABLE" );
            return ACT_DISABLE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity & /*&act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<disable_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        /** Returns whether the given monster is a robot and can currently be disabled or reprogrammed */
        static bool can_disable_or_reprogram( const monster &monster );

        static int get_disable_turns( const Character &who );

    private:
        tripoint_bub_ms target;
        int moves_total;
        bool reprogram;
};

class robot_control_activity_actor : public activity_actor
{
    public:

        robot_control_activity_actor( time_duration initial_moves, int controlled_monster_temp_id ) :
            initial_moves( initial_moves ), controlled_monster_temp_id( controlled_monster_temp_id ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_ROBOT_CONTROL( "ACT_ROBOT_CONTROL" );
            return ACT_ROBOT_CONTROL;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<robot_control_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        robot_control_activity_actor() = default;
        time_duration initial_moves; // NOLINT(cata-serialize)
        // obtained through creature_tracker::temporary_id()
        std::optional<int> controlled_monster_temp_id;
};

class firstaid_activity_actor : public activity_actor
{
    public:
        firstaid_activity_actor() = default;
        firstaid_activity_actor( int moves, std::string name, character_id patientID ) : moves( moves ),
            name( std::move( name ) ), patientID( patientID ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
            return ACT_FIRSTAID;
        }

        static firstaid_activity_actor client_view( bool reopen = false );
        void set_owned_target( const item_source &source, const itype_id &type,
                               const bodypart_str_id &part, bool allow_theft );
        bool prepare_owned_turn( Character &who );
        bool is_server_owned() const override {
            return server_owned;
        }
        bool is_client_view() const override {
            return view_only;
        }
        bool should_reprompt_client_view() const override {
            return view_only && reprompt;
        }
        bool should_reprompt() const {
            return reprompt;
        }
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        character_id patient_id() const {
            return patientID;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<firstaid_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &input );

    private:
        int moves = 0;
        std::string name;
        character_id patientID;
        bool server_owned = false;
        bool view_only = false;
        bool reprompt = false;
        bool allow_theft = false;
        item_source owned_source;
        itype_id source_type;
        bodypart_str_id selected_part;
};

class forage_activity_actor : public activity_actor
{
    public:
        forage_activity_actor() = default;
        explicit forage_activity_actor( tripoint_abs_ms target ) : target( target ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_FORAGE( "ACT_FORAGE" );
            return ACT_FORAGE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<forage_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &input );

    private:
        int moves = 0;
        std::optional<tripoint_abs_ms> target;
        character_id operator_id;
        std::optional<tool_activity_target> surface;
        int season = -1;
        bool continue_work( player_activity &act, Character &who );
};

class mend_item_activity_actor : public activity_actor
{
    public:
        mend_item_activity_actor( time_duration initial_moves, const item_location &mended_item,
                                  fault_id mended_fault, fault_fix_id mending_method ) :
            initial_moves( initial_moves ), mended_item( mended_item ),
            mended_fault( mended_fault ), mending_method( mending_method ) { }
        mend_item_activity_actor( time_duration duration, item_repair::mending_selection selection,
                                  character_id operator_id );
        const item_repair::mending_selection *owned_selection() const {
            return owned_mend ? &*owned_mend : nullptr;
        }
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;

        const activity_id &get_type() const override {
            static const activity_id ACT_MEND_ITEM( "ACT_MEND_ITEM" );
            return ACT_MEND_ITEM;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<mend_item_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        mend_item_activity_actor() = default;
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        time_duration initial_moves; // NOLINT(cata-serialize)
        item_location mended_item;
        fault_id mended_fault;
        fault_fix_id mending_method;
        std::optional<item_repair::mending_selection> owned_mend;
        character_id operator_id;
};

class fix_wound_activity_actor : public activity_actor
{
    public:
        fix_wound_activity_actor( time_duration initial_moves, bodypart_id healed_bp,
                                  wound_type_id mended_wound, wound_fix_id mending_method ) :
            initial_moves( initial_moves ), healed_bp( healed_bp ),
            mended_wound( mended_wound ), mending_method( mending_method ) { }

        const activity_id &get_type() const override {
            static const activity_id ACT_TREAT_WOUND( "ACT_TREAT_WOUND" );
            return ACT_TREAT_WOUND;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<fix_wound_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        fix_wound_activity_actor() = default;
        time_duration initial_moves; // NOLINT(cata-serialize)
        bodypart_id healed_bp;
        wound_type_id mended_wound;
        wound_fix_id mending_method;
};

class gunmod_add_activity_actor : public activity_actor
{
    public:
        bool reopen_menu = false;

        gunmod_add_activity_actor() = default;
        gunmod_add_activity_actor( int moves, std::string name ) : moves( moves ),
            name( std::move( name ) ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_GUNMOD_ADD( "ACT_GUNMOD_ADD" );
            return ACT_GUNMOD_ADD;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<gunmod_add_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        int moves;
        std::string name;
};

class toolmod_add_activity_actor : public activity_actor
{
    public:
        toolmod_add_activity_actor( time_duration initial_moves, const item_location &tool_to_mod,
                                    const item_location &mod_installed ) :
            initial_moves( initial_moves ), tool_to_mod( tool_to_mod ), mod_installed( mod_installed ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_TOOLMOD_ADD( "ACT_TOOLMOD_ADD" );
            return ACT_TOOLMOD_ADD;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<toolmod_add_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        toolmod_add_activity_actor() = default;
        time_duration initial_moves; // NOLINT(cata-serialize)
        item_location tool_to_mod;
        item_location mod_installed;
};

class longsalvage_activity_actor : public activity_actor
{
    public:
        longsalvage_activity_actor() = default;
        longsalvage_activity_actor( Character &who, const item_location &source,
                                    const std::vector<salvage_selection> &targets );

        const activity_id &get_type() const override {
            static const activity_id ACT_LONGSALVAGE( "ACT_LONGSALVAGE" );
            return ACT_LONGSALVAGE;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        bool ready_to_finish() const override {
            return pending.empty();
        }

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<longsalvage_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        character_id operator_id;
        tripoint_abs_ms origin;
        item_source tool;
        itype_id tool_type;
        // Reversed so each completed selection can be removed in constant time.
        std::vector<salvage_selection> pending;
        item_location resolve_tool( Character &who ) const;
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_TOOLS_MEDICAL_H
