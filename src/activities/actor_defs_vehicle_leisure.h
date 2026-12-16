#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_VEHICLE_LEISURE_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_VEHICLE_LEISURE_H

#include "activities/actor_defs_common.h"


/** TODO: split up further by vehicle_action
* vehicle_activity_actor currently handles all possible vehicle activities.
* This was a carry-over from the legacy activity_handler
* Notably, none of these activities use start/do_turn, just finish
*/
class vehicle_activity_actor : public activity_actor
{
    public:
        vehicle_activity_actor() = default;
        explicit vehicle_activity_actor(
            vehicle_action sub_activity,
            time_duration vehicle_act_duration,
            vehicle *vehicle_target,
            const tripoint_abs_ms &vp_location,
            const tripoint_rel_ms &vp_mount_location,
            int vp_index,
            vpart_id vp_id,
            const item_location &refill_location = item_location() );

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );
            return ACT_VEHICLE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &you ) override;

        /**
         * Called when the activity timer for installing parts, repairing, etc times
         * out and the action is complete.
         */
        void complete_vehicle( player_activity &act, Character &you );
        static bool start_owned_work( Character &who, map &here, vehicle_work_selection selection );
        std::optional<tripoint_abs_ms> owned_work_position() const {
            return owned_work ? std::optional<tripoint_abs_ms>( owned_work->position ) : std::nullopt;
        }
        int64_t changed_vehicle_snapshot() const {
            return owned_work && sub_activity == VEHICLE_SHAPE ? vehicle_uid : 0;
        }
        bool can_continue_owned_work( const Character &who, map &here );
        // Used by other work orders to avoid claiming the same live part.
        std::optional<int> target_part_index( const vehicle &target ) const;
        std::optional<int> target_vehicle_part_index( const vehicle &target ) const override {
            return target_part_index( target );
        }
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        //index
        vehicle_action sub_activity = VEHICLE_INSTALL;
        //moves parameter
        time_duration vehicle_act_duration = 0_seconds;

        int64_t vehicle_uid = 0;
        int64_t part_uid = 0;
        character_id operator_id;
        vehicle *resolve_target( map &here );
        std::optional<time_duration> validate_owned_work( Character &who, map &here, vehicle &target );
        std::optional<vehicle_work_selection> owned_work;
        int initial_repair_damage = -1;

        //formerly coord_set
        std::unordered_set<tripoint_abs_ms> vehicle_points;
        //values[0/1] x/y AND placement[0]???, absolute mount
        tripoint_abs_ms vp_location;
        //values[2/3] x/y, mount, NEVER USED!?
        tripoint_rel_ms vp_mount_location;
        //values[4/5] x/y, -mount, referenced only in veh_interact::complete
        tripoint_rel_ms vp_mount_location_opp;
        //values[6]; index of vehicle part in vehicle
        int vp_index = -1;
        //str_values[0]
        vpart_id vp_id;
        //targets[0]
        item_location refill_location;

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
};


class vehicle_folding_activity_actor : public activity_actor
{
    private:
        tripoint_abs_ms target_pos;
        int64_t vehicle_id = 0;
        int64_t part_id = 0;
        character_id operator_id;
        faction_id vehicle_owner;
        vehicle *resolve_target( Character &who ) const;
        // time folding the vehicle should take
        time_duration folding_time;
        // This tries folding, optionally bailing early and only checking for errors
        // @param check_only if true stops early, only checking if folding is possible
        // @returns ( check_only && folding is possible ) || ( !check_only and successfully folded )
        bool fold_vehicle( Character &p, bool check_only ) const;

        // private empty constructor for deserialization
        explicit vehicle_folding_activity_actor() = default;
    public:
        explicit vehicle_folding_activity_actor( const vehicle &target );

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_FOLD( "ACT_VEHICLE_FOLD" );
            return ACT_VEHICLE_FOLD;
        }

        void start( player_activity &act, Character &p ) override;
        void do_turn( player_activity &act, Character &p ) override;
        void finish( player_activity &act, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_folding_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class vehicle_unfolding_activity_actor : public activity_actor
{
    private:
        // folded item to restore from
        item it;
        // time unfolding the vehicle should take
        time_duration unfolding_time;
        character_id operator_id;
        tripoint_abs_ms origin;
        bool owns_item = true;
        bool bind_operator( const Character &who );
        // This tries unfolding, optionally bailing early and only checking for errors
        // @param check_only if true stops early, only checking if unfolding is possible
        // @returns ( check_only && unfolding is possible ) || ( !check_only and successfully unfolded )
        bool unfold_vehicle( Character &p, bool check_only ) const;

        // private empty constructor for deserialization
        explicit vehicle_unfolding_activity_actor() = default;
    public:
        explicit vehicle_unfolding_activity_actor( item value );

        const activity_id &get_type() const override {
            static const activity_id ACT_VEHICLE_UNFOLD( "ACT_VEHICLE_UNFOLD" );
            return ACT_VEHICLE_UNFOLD;
        }

        void start( player_activity &act, Character &p ) override;
        void do_turn( player_activity &act, Character &p ) override;
        void finish( player_activity &act, Character &p ) override;
        void canceled( player_activity &act, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vehicle_unfolding_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class start_engines_activity_actor : public activity_actor
{
    private:
        time_duration initial_moves; // NOLINT(cata-serialize)
        tripoint_rel_ms engine_position;
        bool take_control = false;
        int64_t vehicle_id = 0;
        bool remote_control = false;
        std::optional<item_source> remote_source;
        unsigned int remote_bionic = 0;

        vehicle *target_vehicle( Character &who ) const;

        // private empty constructor for deserialization
        explicit start_engines_activity_actor() = default;
    public:
        explicit start_engines_activity_actor( time_duration initial_moves,
                                               tripoint_rel_ms engine_position, bool take_control,
                                               int64_t vehicle_id = 0, bool remote_control = false ) :
            initial_moves( initial_moves ), engine_position( engine_position ), take_control( take_control ),
            vehicle_id( vehicle_id ), remote_control( remote_control ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_START_ENGINES( "ACT_START_ENGINES" );
            return ACT_START_ENGINES;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        void allow_remote_start( Character &who, const item_location &controller,
                                 int64_t target_id ) override;
        void allow_bionic_remote_start( unsigned int uid, int64_t target_id ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<start_engines_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

// strictly for the avatar talking to an npc
// TODO: support for NPCs talking to each other
class socialize_activity_actor : public activity_actor
{
    public:
        explicit socialize_activity_actor( time_duration initial_moves, character_id socialize_partner ) :
            initial_moves( initial_moves ), socialize_partner( socialize_partner ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_SOCIALIZE( "ACT_SOCIALIZE" );
            return ACT_SOCIALIZE;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<socialize_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        time_duration initial_moves; // NOLINT(cata-serialize)
        character_id socialize_partner;

        explicit socialize_activity_actor() = default;
};

// for a Character teaching or learning from a teacher:
// skill, proficiency, martial arts technique, spell
class training_activity_actor : public activity_actor
{
    public:
        //teaching
        explicit training_activity_actor( time_duration initial_moves, talk_function::teach_domain subject,
                                          const std::vector<character_id> &trainees ) :
            initial_moves( initial_moves ), subject( subject ), teaching( true ), trainees( trainees ) {};
        //learning
        explicit training_activity_actor( time_duration initial_moves, talk_function::teach_domain subject,
                                          character_id teacher ) :
            initial_moves( initial_moves ), subject( subject ), teaching( false ), teacher( teacher ) {};

        bool matches_assignment( const training_activity_actor &other ) const {
            return initial_moves == other.initial_moves && subject.skill == other.subject.skill &&
                   subject.style == other.subject.style && subject.spell == other.subject.spell &&
                   subject.prof == other.subject.prof &&
                   teaching == other.teaching &&
                   ( teaching ? trainees == other.trainees : teacher == other.teacher );
        }
        bool matches_training_assignment( const training_activity_actor &other ) const override {
            return matches_assignment( other );
        }

        const activity_id &get_type() const override {
            static const activity_id ACT_TRAIN( "ACT_TRAIN" );
            return ACT_TRAIN;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        void train_spell( Character &who, spell_id trained_spell );
        void train_skill( Character &who, skill_id trained_skill );
        void train_proficiency( Character &who, proficiency_id trained_proficiency );
        void train_martial_art( Character &who, matype_id trained_martial_art );

        //clean up students' ACT_TRAIN
        void canceled( player_activity &, Character & ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<training_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        training_activity_actor() = default;
        time_duration initial_moves; // NOLINT(cata-serialize)
        talk_function::teach_domain subject;
        bool teaching; // false = learning
        character_id teacher;
        std::vector<character_id> trainees;
};

// Any entertainment action involving an item for a duration with one or more people
class generic_entertainment_activity_actor : public activity_actor
{
    public:
        generic_entertainment_activity_actor() = default;
        explicit generic_entertainment_activity_actor(
            time_duration entertain_duration,
            const item_location &entertain_item,
            const std::vector<character_id> &entertain_players,
            int winner_index = -1 ) :
            entertain_duration( entertain_duration ),
            entertain_item( entertain_item ),
            entertain_players( entertain_players ),
            winner_index( winner_index ) {};

        const activity_id &get_type() const override = 0;

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::string get_name() const;
        virtual int get_morale_bonus() const = 0;
        virtual int get_morale_bonus_max() const = 0;

        std::unique_ptr<activity_actor> clone() const override = 0;

        void serialize( JsonOut &jsout ) const override;
        JsonObject deserialize_base( JsonValue &jsin );
    private:
        time_duration entertain_duration;
        item_location entertain_item;
        std::vector<character_id> entertain_players;
        // index of player that won in `entertain_players`
        int winner_index;
};

class portable_game_activity_actor : public generic_entertainment_activity_actor
{
    public:
        using generic_entertainment_activity_actor::generic_entertainment_activity_actor;

        const activity_id &get_type() const override {
            static const activity_id ACT_GAME( "ACT_GAME" );
            return ACT_GAME;
        }

        int get_morale_bonus() const override {
            return 1;
        };
        int get_morale_bonus_max() const override {
            return 100;
        };

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<portable_game_activity_actor>( *this );
        };

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

// or otherwise non-portable game
class tabletop_game_activity_actor : public generic_entertainment_activity_actor
{
    public:
        using generic_entertainment_activity_actor::generic_entertainment_activity_actor;

        const activity_id &get_type() const override {
            static const activity_id ACT_GENERIC_GAME( "ACT_GENERIC_GAME" );
            return ACT_GENERIC_GAME;
        }

        int get_morale_bonus() const override {
            return 4;
        };
        int get_morale_bonus_max() const override {
            return 60;
        };

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<tabletop_game_activity_actor>( *this );
        };

        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};


// self-pleasure
class vibe_activity_actor : public activity_actor
{
    public:
        const activity_id &get_type() const override {
            static const activity_id ACT_VIBE( "ACT_VIBE" );
            return ACT_VIBE;
        }
        //install
        vibe_activity_actor() = default;
        explicit vibe_activity_actor( time_duration vibe_duration, const item_location &vibe_item ) :
            vibe_duration( vibe_duration ), vibe_item( vibe_item ) {};

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<vibe_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
    private:
        time_duration vibe_duration; // NOLINT(cata-serialize)
        item_location vibe_item;
};


class wash_activity_actor : public activity_actor
{
    private:
        wash_activity_actor() = default;
    public:
        wash_activity_actor( drop_locations to_wash,
                             washing_requirements &requirements ) :
            to_wash( std::move( to_wash ) ),
            requirements( requirements ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_WASH( "ACT_WASH" );
            return ACT_WASH;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override {};
        void finish( player_activity &act, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wash_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        drop_locations to_wash;
        washing_requirements requirements;
};

class heat_activity_actor : public activity_actor
{
    private:
        heat_activity_actor() = default;
        int get_available_heater( Character &p, item_location &loc ) const;
    public:
        heat_activity_actor( drop_locations to_heat,
                             heating_requirements &requirements,
                             heater heater_data ) :
            to_heat( std::move( to_heat ) ), requirements( requirements ),
            heater_data( std::move( heater_data ) ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_HEATING( "ACT_HEATING" );
            return ACT_HEATING;
        }
        bool is_legacy_heat_activity() const override {
            return true;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &p ) override;
        void finish( player_activity &act, Character &p ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<heat_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        drop_locations to_heat;
        heating_requirements requirements;
        heater heater_data;
};


class fire_start_activity_actor : public activity_actor
{
    private:
        fire_start_activity_actor() = default;
    public:
        fire_start_activity_actor( const tripoint_abs_ms &fire_placement, const item_location &fire_starter,
                                   int potential_skill_gain, int initial_moves,
                                   bool tinder_consumed = false, const item_location &tinder = item_location() ) :
            fire_placement( fire_placement ), fire_starter( fire_starter ),
            potential_skill_gain( potential_skill_gain ), initial_moves( initial_moves ),
            used_tinder( tinder_consumed ), selected_tinder( tinder ) {
        };
        const activity_id &get_type() const override {
            static const activity_id ACT_START_FIRE( "ACT_START_FIRE" );
            return ACT_START_FIRE;
        }

        void append_work_tiles( std::vector<tripoint_abs_ms> &tiles ) const;
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<fire_start_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        tripoint_abs_ms fire_placement;
        item_location fire_starter;
        int potential_skill_gain = 0;
        int initial_moves = 0;
        bool used_tinder = false;
        item_location selected_tinder;
        std::optional<item_source> tinder_source;
        character_id operator_id;
        std::optional<tool_activity_target> owned_target;
        bool validate( Character &who );
};

class wear_activity_actor : public activity_actor
{
    public:
        wear_activity_actor( std::vector<item_location> target_items, std::vector<int> quantities ) :
            target_items( std::move( target_items ) ),
            quantities( std::move( quantities ) ) {};
        explicit wear_activity_actor( std::string owned_selection_json ) :
            owned_selection_json( std::move( owned_selection_json ) ) {}
        const activity_id &get_type() const override {
            static const activity_id ACT_WEAR( "ACT_WEAR" );
            return ACT_WEAR;
        }

        void start( player_activity &, Character &who ) override {
            if( owned_selection_json && !operator_id.is_valid() ) {
                operator_id = who.getID();
            }
        }
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wear_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );

    private:
        std::vector<item_location> target_items;
        std::vector<int> quantities;
        contents_change_handler handler;
        character_id operator_id;
        std::optional<std::string> owned_selection_json;
};

class wield_activity_actor : public activity_actor
{
    public:
        wield_activity_actor( item_location target_item, int quantity ) :
            target_item( std::move( target_item ) ),
            quantity( quantity ) {};
        const activity_id &get_type() const override {
            static const activity_id ACT_WIELD( "ACT_WIELD" );
            return ACT_WIELD;
        }

        void start( player_activity &, Character & ) override {};
        void do_turn( player_activity &, Character &who ) override;
        void finish( player_activity &, Character & ) override {};

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<wield_activity_actor>( *this );
        }

        void serialize( JsonOut & ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue & );

    private:
        item_location target_item;
        int quantity;
        contents_change_handler handler;
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_VEHICLE_LEISURE_H
