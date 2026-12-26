#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_submenu.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/event_subscriber.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_selector.h"
#include "domains/creatures/monster.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_knife_combat( "knife_combat" );
static const itype_id itype_test_rag_bundle( "test_rag_bundle" );

static const mtype_id mon_chicken( "mon_chicken" );
static const mtype_id mon_deer( "mon_deer" );
static const mtype_id mon_turtle_snapping_common( "mon_turtle_snapping_common" );
static const mtype_id mon_zombie( "mon_zombie" );

static const skill_id skill_survival( "survival" );

TEST_CASE( "completed_butchery_delivers_products_and_consumes_the_corpse",
           "[butchery][activity_completion]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    map &here = get_map();
    item knife( itype_knife_combat );
    you.wield( knife );
    you.set_skill_level( skill_survival, 10 );
    you.set_dex_base( 12 );
    const mtype_id type = GENERATE( mon_deer, mon_chicken, mon_zombie );
    CAPTURE( type );
    const tripoint_bub_ms position = you.pos_bub();
    monster victim( here, type, position );
    victim.die( &here, nullptr );
    item_location corpse;
    for( item &value : here.i_at( position ) ) {
        if( value.is_corpse() ) {
            corpse = item_location( map_cursor( here, position ), &value );
            break;
        }
    }
    REQUIRE( corpse );
    SECTION( "ordinary_corpse" ) {}
    SECTION( "corpse_with_an_unfinished_workpiece" ) {
        item component( itype_test_rag_bundle );
        item unfinished( &recipe_dictionary::get_uncraft( component.typeId() ), 1, component );
        REQUIRE( corpse->put_in( unfinished, pocket_type::CONTAINER ).success() );
    }
    const item snapshot( *corpse );
    INFO( "Corpse stacks with its untouched copy: " <<
          static_cast<bool>( corpse->stacks_with( snapshot, true, false, false, 0, 999, true ) ) );
    butchery_data work( corpse, butcher_type::QUICK );
    work.time_to_butcher = 1_seconds;
    work.progress = work.time_to_butcher;
    you.assign_activity( butchery_activity_actor( work ) );
    REQUIRE( you.mind().activity );
    you.mind().activity.do_turn( you );
    CHECK_FALSE( corpse );
    bool produced_material = false;
    for( const item &value : here.i_at( position ) ) {
        produced_material |= value.is_comestible();
    }
    CHECK( produced_material );
}

TEST_CASE( "butchery_rechecks_the_corpse_after_training_callbacks",
           "[butchery][activity_completion]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    map &here = get_map();
    item knife( itype_knife_combat );
    you.wield( knife );
    you.set_skill_level( skill_survival, 10 );
    item_location corpse = here.add_item_or_charges_ret_loc( you.pos_bub(),
                           item::make_corpse( mon_deer, calendar::turn ) );
    REQUIRE( corpse );
    class change_corpse_on_training : public event_subscriber
    {
        public:
            using event_subscriber::notify;

            item_location corpse;
            bool fired = false;
            explicit change_corpse_on_training( item_location corpse ) : corpse( std::move( corpse ) ) {
                get_event_bus().subscribe( this );
            }
            void notify( const cata::event &event ) override {
                if( !fired && event.type() == event_type::gains_proficiency ) {
                    fired = true;
                    corpse->set_damage( 1000 );
                }
            }
    } callback( corpse );
    butchery_data work( corpse, butcher_type::QUICK );
    // Ensure proficiency training emits its synchronous callback during harvest.
    work.time_to_butcher = 30_days;
    destroy_the_carcass( work, you );
    REQUIRE( callback.fired );
    REQUIRE( corpse );
    CHECK( corpse->damage() == 1000 );
    CHECK( here.i_at( you.pos_bub() ).size() == 1 );
}

TEST_CASE( "batch_butchery_skips_processed_corpses", "[butchery][batch]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    item knife( itype_knife_combat );
    you.wield( knife );
    item fresh = item::make_corpse( mon_deer, calendar::turn );
    item dressed = fresh;
    dressed.set_flag( flag_FIELD_DRESS );
    item skinned = fresh;
    skinned.set_flag( flag_SKINNED );

    CHECK( butcher_action_applicable( you, fresh, butcher_type::FIELD_DRESS ) );
    CHECK( butcher_action_applicable( you, fresh, butcher_type::SKIN ) );
    CHECK_FALSE( butcher_action_applicable( you, dressed, butcher_type::FIELD_DRESS ) );
    CHECK( butcher_action_applicable( you, dressed, butcher_type::SKIN ) );
    CHECK_FALSE( butcher_action_applicable( you, skinned, butcher_type::SKIN ) );
    CHECK( butcher_action_applicable( you, skinned, butcher_type::FIELD_DRESS ) );
}

TEST_CASE( "coarse_butchery_progress_only_blocks_its_own_corpse", "[butchery][batch]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    item knife( itype_knife_combat );
    you.wield( knife );
    item fresh = item::make_corpse( mon_deer, calendar::turn );
    item started = fresh;
    started.set_var( butcher_progress_var( butcher_type::QUICK ), 0.5 );

    CHECK_FALSE( butcher_action_applicable( you, started, butcher_type::FULL ) );
    CHECK( butcher_action_applicable( you, fresh, butcher_type::FULL ) );
    CHECK( butcher_action_applicable( you, started, butcher_type::QUICK ) );
    CHECK( butcher_action_applicable( you, started, butcher_type::DISMEMBER ) );
}

TEST_CASE( "butcher_submenu_emits_eight_valid_options_with_dismember_and_descs",
           "[butchery][submenu][regression]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    map &here = get_map();
    item knife( itype_knife_combat );
    you.wield( knife );

    const tripoint_bub_ms pos = you.pos_bub();
    item_location corpse = here.add_item_or_charges_ret_loc(
                               pos, item::make_corpse( mon_turtle_snapping_common, calendar::turn ) );
    REQUIRE( corpse );

    map_stack items = here.i_at( pos );
    std::vector<map_stack::iterator> corpses;
    for( map_stack::iterator it = items.begin(); it != items.end(); ++it ) {
        if( it->is_corpse() ) {
            corpses.push_back( it );
        }
    }
    REQUIRE( corpses.size() == 1 );

    SECTION( "fresh_corpse_lists_eight_non_empty_options_with_descriptions" ) {
        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind_choices( *you.world(), &session );

        CHECK_FALSE( butcher_submenu( you, corpses, 0 ).has_value() );
        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "butchery::choose_type" );
        REQUIRE( spec.options.size() == 8 );
        bool saw_dismember = false;
        for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
            CHECK_FALSE( opt.id.empty() );
            CHECK_FALSE( opt.label.empty() );
            CHECK_FALSE( opt.description.empty() );
            if( opt.id == "dismember" ) {
                saw_dismember = true;
                CHECK( opt.enabled );
            }
        }
        CHECK( saw_dismember );

        ccb::protocol::ChoiceAnswer pick_dismember;
        pick_dismember.choice_id = "butchery::choose_type";
        pick_dismember.selected_id = "dismember";
        session.push_answer( pick_dismember );
        CHECK( butcher_submenu( you, corpses, 0 ) == butcher_type::DISMEMBER );
    }

    SECTION( "frozen_corpse_without_metal_saw_disables_all_eight_options" ) {
        corpse->set_flag( flag_FROZEN );
        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind_choices( *you.world(), &session );

        CHECK_FALSE( butcher_submenu( you, corpses, 0 ).has_value() );
        REQUIRE( session.pending_choice().has_value() );
        const ccb::protocol::ChoiceSpec &spec = *session.pending_choice();
        CHECK( spec.choice_id == "butchery::choose_type" );
        REQUIRE( spec.options.size() == 8 );
        for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
            CHECK_FALSE( opt.id.empty() );
            CHECK_FALSE( opt.label.empty() );
            CHECK_FALSE( opt.description.empty() );
            CHECK_FALSE( opt.enabled );
        }
    }
}
