#pragma once
#ifndef CATA_SRC_ACTIVITIES_ACTOR_DEFS_STUDY_LOOT_H
#define CATA_SRC_ACTIVITIES_ACTOR_DEFS_STUDY_LOOT_H

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_zone_multi.h"
#include "item.h"


class read_activity_actor : public activity_actor
{
    public:
        enum class book_type : int { normal, martial_art };

        read_activity_actor() = default;

        explicit read_activity_actor(
            time_duration read_time, item_location &book, item_location &ereader,
            bool continuous = false, int learner_id = -1 )
            : moves_total( to_moves<int>( read_time ) ), book( book ), ereader( ereader ),
              continuous( continuous ), learner_id( learner_id ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_READ( "ACT_READ" );
            return ACT_READ;
        }

        static void read_book( Character &learner, const cata::value_ptr<islot_book> &islotbook,
                               SkillLevel &skill_level, double penalty );

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::string get_progress_message( const player_activity &act,
                                          const Character &you ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<read_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        int moves_total = 0;
        character_id operator_id;
        item_location book;
        std::optional<book_type> bktype; // NOLINT(cata-serialize)

        // Using an electronic book reader
        item_location ereader;
        bool using_ereader = false;

        // Read until the learner with this ID gets a level
        bool continuous = false;
        int learner_id = -1;

        bool cancel_if_invalid( player_activity &act, Character &who );

        // Will return true if activity must be set to null
        bool player_read( Character &you );
        bool player_readma( Character &you );  // Martial arts book
        bool npc_read( npc &learner );

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character & ) const override;
};

class study_spell_activity_actor : public activity_actor
{
    public:
        //learn
        explicit study_spell_activity_actor( spell_id selected_spell ) :
            selected_spell( selected_spell ), learning( true )
        {};
        //study for duration
        explicit study_spell_activity_actor(
            spell_id selected_spell, time_duration initial_moves ) :
            selected_spell( selected_spell ), initial_moves( initial_moves ), learning( false )
        {};
        //study until next level
        explicit study_spell_activity_actor(
            spell_id selected_spell, int next_spell_level ) :
            selected_spell( selected_spell ), learning( false ), next_spell_level( next_spell_level ),
            until_level_gained( true )
        {};

        const activity_id &get_type() const override {
            static const activity_id ACT_STUDY_SPELL( "ACT_STUDY_SPELL" );
            return ACT_STUDY_SPELL;
        }

        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<study_spell_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        study_spell_activity_actor() = default;
        spell_id selected_spell;
        time_duration initial_moves;
        // false = learn, true = study
        bool learning;

        int next_spell_level = 0;
        bool until_level_gained = false;
        int xp_gained = 0;
        bool cancelled = false;
};

class spellcasting_activity_actor : public activity_actor
{
    public:
        explicit spellcasting_activity_actor( time_duration initial_moves, spell_id spell_selected,
                                              std::optional<tripoint_abs_ms> spell_target = std::nullopt,
                                              std::optional<int> fake_spell_level = std::nullopt,
                                              bool always_succeeds = false, bool mana_cost_override = false,
                                              const item_location &spell_item_casting = item_location::nowhere ) :
            initial_moves( initial_moves ), spell_selected( spell_selected ), spell_target( spell_target ),
            fake_spell_level( fake_spell_level ), always_succeeds( always_succeeds ),
            mana_cost_override( mana_cost_override ), spell_item_casting( spell_item_casting ),
            casting_item_required( static_cast<bool>( spell_item_casting ) )
        {};

        const activity_id &get_type() const override {
            static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
            return ACT_SPELLCASTING;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        const std::optional<spell_casting_prompt> &pending_choice() const {
            return prompt;
        }
        bool apply_choice( Character &who, spell_casting_choice choice );
        bool ready_to_finish() const override {
            return !prompt;
        }
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;

        std::string get_progress_message( const player_activity &, const Character & ) const override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<spellcasting_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        spellcasting_activity_actor() = default;
        time_duration initial_moves;
        spell_id spell_selected;
        // if not provided, spell prompts to select target
        std::optional<tripoint_abs_ms> spell_target;
        // if provided, constructs a standalone `spell_selected` with this given level
        // for items/bionics
        std::optional<int> fake_spell_level;
        bool always_succeeds = false; // if true, the spell never fails
        bool mana_cost_override = false; // if true, spell does not consume mana
        // for handling cleanup of item passed from cast_spell_actor::use()
        item_location spell_item_casting;
        bool casting_item_required = false;
        bool valid_casting_item( const Character &who ) const;
        std::optional<spell_casting_prompt> prompt;
        std::optional<spell_casting_choice> owned_choice;
        bool owned_target = false;
};

class move_items_activity_actor : public activity_actor
{
    private:
        std::vector<item_location> target_items;
        std::vector<int> quantities;
        bool to_vehicle;
        tripoint_rel_ms relative_destination;
        bool hauling_mode;
        character_id operator_id;
        std::optional<item_move_selection> owned_selection;

    public:
        move_items_activity_actor( item_move_selection selection, character_id who )
            : to_vehicle( false ), hauling_mode( false ), operator_id( who ),
              owned_selection( std::move( selection ) ) {}
        const item_move_selection *selected_move() const {
            return owned_selection ? &*owned_selection : nullptr;
        }
        void collect_host_replication_hints(
            const Character &who, const map &here,
            activity_host_tracking &tracking ) const override;
        float exertion_level() const override {
            static const activity_id ACT_DROP( "ACT_DROP" );
            return owned_selection && owned_selection->dropping ? ACT_DROP->exertion_level() :
                   activity_actor::exertion_level();
        }
        move_items_activity_actor( std::vector<item_location> target_items, std::vector<int> quantities,
                                   bool to_vehicle, tripoint_rel_ms relative_destination, bool hauling_mode = false ) :
            target_items( std::move( target_items ) ), quantities( std::move( quantities ) ),
            to_vehicle( to_vehicle ),
            relative_destination( relative_destination ),
            hauling_mode( hauling_mode ) {}

        const activity_id &get_type() const override {
            static const activity_id ACT_MOVE_ITEMS( "ACT_MOVE_ITEMS" );
            return ACT_MOVE_ITEMS;
        }

        void start( player_activity &, Character & ) override {}
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {}

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<move_items_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class pickup_activity_actor : public activity_actor
{
    private:
        /** Target items and the quantities thereof */
        std::vector<item_location> target_items;
        std::vector<int> quantities;
        Pickup::pick_info info;

        /**
         * Position of the character when the activity is started. This is
         * stored so that we can cancel the activity if the player moves
         * (e.g. if the player is in a moving vehicle). This should be null
         * if not grabbing from the ground.
         */
        std::optional<tripoint_bub_ms> starting_pos;

    public:
        pickup_activity_actor( const std::vector<item_location> &target_items,
                               const std::vector<int> &quantities,
                               const std::optional<tripoint_bub_ms> &starting_pos,
                               bool autopickup ) : target_items( target_items ),
            quantities( quantities ), starting_pos( starting_pos ), stash_successful( true ),
            autopickup( autopickup ) {
            info = Pickup::pick_info();
        }
        pickup_activity_actor( const std::vector<item_location> &target_items,
                               const std::vector<int> &quantities,
                               const std::optional<tripoint_bub_ms> &starting_pos,
                               bool autopickup, Pickup::pick_info &info ) : target_items( target_items ),
            quantities( quantities ), info( info ), starting_pos( starting_pos ), stash_successful( true ),
            autopickup( autopickup ) {}

        /**
          * Used to check at the end of a pickup activity if the character was able
          * to stash everything. If not, a message is displayed to clarify.
          */
        bool stash_successful;
        bool autopickup;

        const activity_id &get_type() const override {
            static const activity_id ACT_PICKUP( "ACT_PICKUP" );
            return ACT_PICKUP;
        }

        void start( player_activity &, Character & ) override {}
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &, Character & ) override {}

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<pickup_activity_actor>( *this );
        }

        std::string get_progress_message( const player_activity &, const Character & ) const override {
            return std::string();
        }

        bool do_drop_invalid_inventory() const override {
            return false;
        }

        ccb::sim::MutationScope declare_mutations() const override {
            return ccb::sim::MutationScope::tiles_and_inventory();
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class boltcutting_activity_actor : public activity_actor
{
    public:
        explicit boltcutting_activity_actor( const tripoint_bub_ms &target,
                                             const item_location &tool,
                                             const std::optional<tool_activity_target> &owned = std::nullopt ) :
            target( target ), tool( tool ), owned_target( owned ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_BOLTCUTTING( "ACT_BOLTCUTTING" );
            return ACT_BOLTCUTTING;
        }

        void start( player_activity &act, Character &/*who*/ ) override;
        void do_turn( player_activity &/*act*/, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<boltcutting_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

        // debugmsg causes a backtrace when fired during cata_test
        bool testing = false; // NOLINT(cata-serialize)

    private:
        tripoint_bub_ms target;
        item_location tool;
        std::optional<tool_activity_target> owned_target;

        bool can_resume_with_internal( const activity_actor &other,
                                       const Character &who ) const override;
        void set_resume_values_internal( const activity_actor &other,
                                         const Character &who ) override;
};

class lockpick_activity_actor : public activity_actor
{
    private:
        int moves_total;
        std::optional<item_location> lockpick;
        std::optional<item> fake_lockpick;
        unsigned int bionic_uid = 0;
        bool check_bionic( player_activity &act, Character &who ) const;
        tripoint_abs_ms target;
        std::optional<tool_activity_target> owned_target;

        lockpick_activity_actor(
            int moves_total,
            const std::optional<item_location> &lockpick,
            const std::optional<item> &fake_lockpick,
            const tripoint_abs_ms &target
        ) : moves_total( moves_total ), lockpick( lockpick ), fake_lockpick( fake_lockpick ),
            target( target ) {}

    public:
        /** Use regular lockpick. */
        static lockpick_activity_actor use_item(
            const item_location &lockpick,
            const tripoint_abs_ms &target,
            const Character &who
        );

        /** Use bionic lockpick. */
        static lockpick_activity_actor use_bionic(
            const tripoint_abs_ms &target, unsigned int bionic_uid = 0
        );

        static int lockpicking_moves( const item_location &lockpick, const Character &who );

        const activity_id &get_type() const override {
            static const activity_id ACT_LOCKPICK( "ACT_LOCKPICK" );
            return ACT_LOCKPICK;
        }

        void start( player_activity &act, Character & ) override;
        void do_turn( player_activity &, Character & ) override;
        void finish( player_activity &act, Character &who ) override;

        static std::optional<tripoint_bub_ms> select_location( Character &you );

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<lockpick_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );
};

class ebooksave_activity_actor : public activity_actor
{
    public:
        explicit ebooksave_activity_actor( const std::vector<item_location> &books,
                                           const item_location &ereader ) :
            books( books ), ereader( ereader ) {};

        const activity_id &get_type() const override {
            static const activity_id ACT_EBOOKSAVE( "ACT_EBOOKSAVE" );
            return ACT_EBOOKSAVE;
        }

        static int total_pages( const std::vector<item_location> &books );
        static time_duration required_time( const std::vector<item_location> &books );
        static int required_charges( const std::vector<item_location> &books,
                                     const item_location &ereader );

        void start( player_activity &act, Character &/*who*/ ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;

        std::unique_ptr<activity_actor> clone() const override {
            return std::make_unique<ebooksave_activity_actor>( *this );
        }

        void serialize( JsonOut &jsout ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &jsin );

    private:
        /**
         * All remaining books left to scan.
         * After a book is fully scanned to ereader, this list is modified so that the scanned book is removed from here.
        */
        std::vector<item_location> books;
        item_location ereader;
        /** How many books this activity has scanned to ereader so far. */
        int handled_books = 0;
        /** How much time is left on this book until it is fully scanned and we can move on to the next book. */
        int turns_left_on_current_book = 0;

        static constexpr time_duration time_per_page = 5_seconds;
        // Every 120 pages requires one charge of the ereader (equivalent of 1500 mWh, so roughly 6 charges per hour )
        static constexpr int pages_per_charge = 120;

        void start_scanning_next_book( player_activity &act );
        void completed_scanning_current_book( player_activity &act, Character &who );
};

/**
Handles any e-file processing on an e-device
*/

enum efile_action : int {
    EF_BROWSE,
    EF_READ,
    EF_MOVE_FROM_THIS,
    EF_MOVE_ONTO_THIS,
    EF_COPY_FROM_THIS,
    EF_COPY_ONTO_THIS,
    EF_WIPE,
    EF_INVALID,
    EF_ACTION_COUNT
};
template<>
struct enum_traits<efile_action> {
    static constexpr efile_action last = efile_action::EF_ACTION_COUNT;
};
enum efile_combo : int {
    COMBO_MOVE_ONTO_BROWSE,
    COMBO_NONE,
    EFILE_COMBO_COUNT
};
template<>
struct enum_traits<efile_combo> {
    static constexpr efile_combo last = efile_combo::EFILE_COMBO_COUNT;
};

namespace io
{
template<>
std::string enum_to_string<efile_action>( efile_action data );

template<>
std::string enum_to_string<efile_combo>( efile_combo data );

template<>
std::string enum_to_string<open_tile_result>( open_tile_result data );

template<>
std::string enum_to_string<close_tile_result>( close_tile_result data );
} // namespace io

/**
Holds an e-file transfer's devices
*/
struct efile_transfer {
    //the e-device initiating the action -- always usable
    const item_location &used_edevice;
    //the e-device receiving the action -- optionally usable
    const item_location &target_edevice;

    efile_transfer( const item_location &used_edevice, const item_location &target_edevice ) :
        used_edevice( used_edevice ),
        target_edevice( target_edevice ) {};
};

#endif // CATA_SRC_ACTIVITIES_ACTOR_DEFS_STUDY_LOOT_H
