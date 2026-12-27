#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_BUILD_CAMP_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_BUILD_CAMP_H

#include "activities/actor_defs_common.h"
#include "item.h"


class disassemble_activity_actor : public activity_actor
{
    private:
        int moves_total;
        float activity_override = NO_EXERCISE; // NOLINT(cata-serialize)
        float cached_workbench_multiplier; // NOLINT(cata-serialize)
        bool use_cached_workbench_multiplier = false; // NOLINT(cata-serialize)
        character_id operator_id;
        tripoint_abs_ms origin;
        std::vector<disassembly_selection> pending;
        item_location reserved_original;
        std::optional<disassembly_preparation> preparation;
        recipe_id expected_recipe;
        bool recursive = false;
        std::vector<item_location> pending_liquids;
        bool advance_after_results = false;
        bool owns_work( Character &who );
        void reserve_next( Character &who );
        void queue_recursive( Character &who );
    public:
        item_location target;

        explicit disassemble_activity_actor( int moves_total ) :
            moves_total( moves_total ) {}
        disassemble_activity_actor( std::vector<disassembly_selection> selected, bool repeat );
        const activity_id &get_type() const override {
            static const activity_id ACT_DISASSEMBLE( "ACT_DISASSEMBLE" );
            return ACT_DISASSEMBLE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;
        std::optional<disassembly_selection> pending_preparation( Character &who ) const;
        bool apply_preparation( Character &who, disassembly_preparation choice );
        const item *pending_liquid( Character &who ) const;
        bool apply_liquid_choice( Character &who, const unload_liquid_choice &choice,
                                  bool allow_consequences );
        bool ready_to_finish() const override {
            return !target && pending.empty() && pending_liquids.empty() && !advance_after_results;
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

        float exertion_level() const override;

        std::string get_progress_message( const player_activity &, const Character & ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<disassemble_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class move_furniture_activity_actor : public activity_actor
{
    private:
        tripoint_rel_ms dp;
        bool via_ramp;
        bool stairs_move = false;
        character_id operator_id;
        uint64_t grab_generation = 0;
        tripoint_abs_ms origin;
        grab_selection source;
        std::optional<walk_move_choices> choices;
        bool bind_target( Character &who );
        bool target_valid( const Character &who ) const;
        bool owns_grab( const Character &who ) const;

    public:
        move_furniture_activity_actor( const tripoint_rel_ms &dp, bool via_ramp,
                                       std::optional<walk_move_choices> choices = std::nullopt,
                                       bool stairs_move = false ) :
            dp( dp ), via_ramp( via_ramp ), stairs_move( stairs_move ), choices( std::move( choices ) ) {}
        const activity_id &get_type() const override {
            static const activity_id ACT_FURNITURE_MOVE( "ACT_FURNITURE_MOVE" );
            return ACT_FURNITURE_MOVE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<move_furniture_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &value );
};

class insert_item_activity_actor : public activity_actor
{
    private:
        item_location holster;
        drop_locations items;
        contents_change_handler handler;
        bool all_pockets_rigid = false;
        bool reopen_menu = false;
        // allow put charge items into holster's nested pocket
        bool allow_fill_count_by_charge_item_nested = true;
        bool server_owned = false;
        bool view_only = false;
        insert_selection owned_selection;
        std::vector<item_source> owned_unsealed;
        void remember_owned_locations( const Character &who );

    public:

        insert_item_activity_actor() = default;
        insert_item_activity_actor( const item_location &holster, const drop_locations &holstered_list,
                                    bool reopen_menu = false, bool allow_fill_count_by_charge_item_nested = true,
                                    bool owned = false ) : holster( holster ),
            items( holstered_list ),
            reopen_menu( reopen_menu ), allow_fill_count_by_charge_item_nested(
                allow_fill_count_by_charge_item_nested ), server_owned( owned ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_INSERT_ITEM( "ACT_INSERT_ITEM" );
            return ACT_INSERT_ITEM;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        static insert_item_activity_actor client_view();
        bool is_server_owned() const override {
            return server_owned;
        }
        bool is_client_view() const override {
            return view_only;
        }
        bool prepare_owned_turn( Character &who );
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &/*act*/, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<insert_item_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class tent_placement_activity_actor : public activity_actor
{
    private:
        int moves_total;
        tripoint_rel_ms target;
        int radius = 1;
        item it;
        string_id<furn_t> wall;
        string_id<furn_t> floor;
        std::optional<string_id<furn_t>> floor_center;
        string_id<furn_t> door_closed;

    public:
        tent_placement_activity_actor( int moves_total, tripoint_rel_ms target, int radius, const item &it,
                                       string_id<furn_t> wall, string_id<furn_t> floor, std::optional<string_id<furn_t >> floor_center,
                                       string_id<furn_t> door_closed ) : moves_total( moves_total ), target( target ), radius( radius ),
            it( it ), wall( wall ), floor( floor ), floor_center( floor_center ),
            door_closed( door_closed ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_TENT_PLACE( "ACT_TENT_PLACE" );
            return ACT_TENT_PLACE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &p ) override;
        void canceled( player_activity &, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<tent_placement_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class oxytorch_activity_actor : public activity_actor
{
    public:
        explicit oxytorch_activity_actor( const tripoint_bub_ms &target,
                                          const item_location &tool,
                                          const std::optional<tool_activity_target> &owned = std::nullopt ) :
            target( target ), tool( tool ), owned_target( owned ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_OXYTORCH( "ACT_OXYTORCH" );
            return ACT_OXYTORCH;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &/*act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<oxytorch_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        // debugmsg causes a backtrace when fired during cata_test
        bool testing = false;  // NOLINT(cata-serialize)
    private:
        tripoint_bub_ms target;
        item_location tool;
        std::optional<tool_activity_target> owned_target;

        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
};

class outfit_swap_actor : public activity_actor
{
    public:
        explicit outfit_swap_actor( const item_location &outfit_item ) : outfit_item( outfit_item ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_OUTFIT_SWAP( "ACT_OUTFIT_SWAP" );
            return ACT_OUTFIT_SWAP;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<outfit_swap_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
    private:
        item_location outfit_item;

        bool can_resume_with_internal( const activity_actor &, const Character & ) const override {
            return false;
        }
};

class meditate_activity_actor : public activity_actor
{
    public:
        meditate_activity_actor() = default;
        const activity_id &get_type() const override {
            static const activity_id ACT_MEDITATE( "ACT_MEDITATE" );
            return ACT_MEDITATE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<meditate_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

// become one with the trees, providing mapping, socialization, and morale benefits
// this activity continues indefinitely or until all forest tiles are mapped
class tree_communion_activity_actor : public activity_actor
{
    public:
        explicit tree_communion_activity_actor( int root_stage_turns ) : root_stage_turns(
                root_stage_turns ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_TREE_COMMUNION( "ACT_TREE_COMMUNION" );
            return ACT_TREE_COMMUNION;
        }

        void start( player_activity &, Character & ) override {};
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<tree_communion_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        tree_communion_activity_actor() = default;
        // how many turns remain in the preliminary "root" stage
        // once the "root" stage is finished, communion begins
        int root_stage_turns;
};

class play_with_pet_activity_actor : public activity_actor
{
    private:
        std::string pet_name;
        std::string playstr;
    public:
        play_with_pet_activity_actor() = default;
        explicit play_with_pet_activity_actor( const std::string &pet_name ) :
            pet_name( pet_name ) {};
        explicit play_with_pet_activity_actor( const std::string &pet_name, const std::string &playstr ) :
            pet_name( pet_name ), playstr( playstr ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_PLAY_WITH_PET( "ACT_PLAY_WITH_PET" );
            return ACT_PLAY_WITH_PET;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<play_with_pet_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class prying_activity_actor : public activity_actor
{
    public:
        explicit prying_activity_actor( const tripoint_bub_ms &target,
                                        const item_location &tool ) : target( target ), tool( tool ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_PRYING( "ACT_PRYING" );
            return ACT_PRYING;
        }

        static time_duration prying_time( const activity_data_common &data, const item_location &tool,
                                          const Character &who );

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &/*act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<prying_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        // debugmsg causes a backtrace when fired during cata_test
        bool testing = false;  // NOLINT(cata-serialize)
    private:
        tripoint_bub_ms target;
        item_location tool;
        bool prying_nails = false;
        std::optional<tool_activity_target> owned_target;

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;

        // regular prying has lots of conditionals...
        void handle_prying( Character &who );
        // prying nails is much simpler
        void handle_prying_nails( Character &who );
};

class tent_deconstruct_activity_actor : public activity_actor
{
    private:
        int moves_total;
        int radius;
        tripoint_bub_ms target;
        itype_id tent;

    public:
        tent_deconstruct_activity_actor( int moves_total, int radius, tripoint_bub_ms target,
                                         itype_id tent ) : moves_total( moves_total ), radius( radius ), target( target ), tent( tent ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_TENT_DECONSTRUCT( "ACT_TENT_DECONSTRUCT" );
            return ACT_TENT_DECONSTRUCT;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<tent_deconstruct_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class build_construction_activity_actor : public activity_actor
{
    public:
        build_construction_activity_actor() = default;
        explicit build_construction_activity_actor( const tripoint_abs_ms &construction_location,
                Character *owner = nullptr );
        static build_construction_activity_actor client_view();
        bool is_server_owned() const override {
            return server_owned;
        }
        bool is_client_view() const override {
            return view_only;
        }
        bool retain_client_activity_id_on_finish() const override {
            return true;
        }
        bool supports_blueprint_resume() const override {
            return view_only;
        }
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
        const tripoint_abs_ms &location() const {
            return construction_location;
        }
        int64_t site_identity() const {
            return site_uid;
        }
        bool prepare_owned_turn( Character &who );
        bool apply_owned_choice( Character &who, const JsonObject &data );
        const std::string &waiting_for() const {
            return decision;
        }
        const std::string &choice_prompt() const {
            return prompt;
        }
        bool choice_is_text() const {
            return text_choice;
        }
        bool confirmed( const std::string &key ) const;
        std::optional<bool> owned_construction_confirmation( const std::string &key ) const override {
            return server_owned ? std::optional<bool>( confirmed( key ) ) : std::nullopt;
        }
        void set_view_progress( std::string progress ) {
            view_progress = std::move( progress );
        }

        const activity_id &get_type() const override {
            static const activity_id ACT_BUILD( "ACT_BUILD" );
            return ACT_BUILD;
        }

        void start( player_activity &, Character &who ) override;
        void do_turn( player_activity &act, Character &you ) override;
        void finish( player_activity &, Character & ) override {};
        void canceled( player_activity &, Character & ) override;

        void complete_construction( player_activity &act, Character &you );
        std::string get_progress_message( const player_activity &act,
                                          const Character &who ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<build_construction_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        tripoint_abs_ms construction_location;
        bool server_owned = false;
        bool view_only = false;
        character_id owner_id;
        int64_t site_uid = 0;
        construction_str_id construction_type;
        std::map<std::string, std::string> answers;
        std::string decision;
        std::string prompt;
        bool text_choice = false;
        std::string view_progress;
        bool need_choice( const std::string &key, const std::string &message, bool text = false );
};

class reel_cable_activity_actor : public activity_actor
{
    private:
        int moves_total;
        item_location cable;
        std::optional<item_source> owned_cable;
        character_id operator_id;
    public:
        reel_cable_activity_actor( int moves_total, const item_location &cable ) :
            moves_total( moves_total ), cable( cable ) {}
        const activity_id &get_type() const override {
            static const activity_id ACT_REEL_CABLE( "ACT_REEL_CABLE" );
            return ACT_REEL_CABLE;
        }

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &/*who*/ ) const override {
            const reel_cable_activity_actor &actor = static_cast<const reel_cable_activity_actor &>
                    ( other );
            if( owned_cable || actor.owned_cable ) {
                return owned_cable && actor.owned_cable && operator_id == actor.operator_id &&
                       owned_cable->path == actor.owned_cable->path && cable == actor.cable;
            }
            return cable == actor.cable;
        }

        void bind_owner( Character &who );
        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<reel_cable_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class shave_activity_actor : public activity_actor
{
    public:
        shave_activity_actor() = default;
        const activity_id &get_type() const override {
            static const activity_id ACT_SHAVE( "ACT_SHAVE" );
            return ACT_SHAVE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<shave_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

class haircut_activity_actor : public activity_actor
{
    public:
        haircut_activity_actor() = default;
        const activity_id &get_type() const override {
            static const activity_id ACT_HAIRCUT( "ACT_HAIRCUT" );
            return ACT_HAIRCUT;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {}
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<haircut_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_BUILD_CAMP_H
