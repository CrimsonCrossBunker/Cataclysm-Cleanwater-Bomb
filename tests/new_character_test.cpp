#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/mutation.h"
#include "domains/character/pimpl.h"
#include "domains/game/world_ops.h"
#include "domains/items/inventory.h"
#include "domains/items/visitable.h"
#include "domains/systems/event.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/systems/past_achievements_info.h"
#include "domains/systems/past_games_info.h"
#include "domains/systems/profession.h"
#include "domains/systems/scenario.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/newcharacter_internal.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "sim/world/world_runtime.h"

static const profession_id profession_baseball_player( "baseball_player" );

static const trait_id trait_ALBINO( "ALBINO" );
static const trait_id trait_ANTIFRUIT( "ANTIFRUIT" );
static const trait_id trait_ANTIJUNK( "ANTIJUNK" );
static const trait_id trait_ANTIWHEAT( "ANTIWHEAT" );
static const trait_id trait_ASTHMA( "ASTHMA" );
static const trait_id trait_CANNIBAL( "CANNIBAL" );
static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_MEATARIAN( "MEATARIAN" );
static const trait_id trait_SUNLIGHT_DEPENDENT( "SUNLIGHT_DEPENDENT" );
static const trait_id trait_TAIL_FLUFFY( "TAIL_FLUFFY" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );
static const trait_id trait_WOOLALLERGY( "WOOLALLERGY" );
static const trait_id trait_hair_buzzcut( "hair_buzzcut" );
static const trait_id trait_hair_crewcut( "hair_crewcut" );

namespace
{

struct failure {
    string_id<profession> prof;
    std::vector<trait_id> mut;
    itype_id item_name;
    std::string reason;
};

} // namespace

namespace std
{
template<>
struct less<failure> {
    bool operator()( const failure &lhs, const failure &rhs ) const {
        return lhs.prof < rhs.prof;
    }
};
} // namespace std

TEST_CASE( "Generated_character_with_category_mutations", "[mutation]" )
{
    REQUIRE( !trait_TAIL_FLUFFY.obj().category.empty() );
    avatar &u = get_avatar();
    clear_avatar();
    REQUIRE( u.get_mutations().empty() );
    REQUIRE( ccb::domains::character::get_base_traits( u ).empty() );
    REQUIRE( u.body_state().mutation_category_level.empty() );

    SECTION( "Mutations have category levels" ) {
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( u.has_trait( trait_TAIL_FLUFFY ) );
        CHECK( !u.get_mutations().empty() );
        CHECK( ccb::domains::character::get_base_traits( u ).empty() );
        CHECK( !u.body_state().mutation_category_level.empty() );
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( !u.has_trait( trait_TAIL_FLUFFY ) );
        CHECK( u.get_mutations().empty() );
        CHECK( ccb::domains::character::get_base_traits( u ).empty() );
        CHECK( u.body_state().mutation_category_level.empty() );
    }

    SECTION( "Category mutations can be removed" ) {
        ccb::domains::character::toggle_trait_deps( u,  trait_TAIL_FLUFFY );
        CHECK( u.has_trait( trait_TAIL_FLUFFY ) );
        ccb::domains::character::remove_mutation( u,  trait_TAIL_FLUFFY );
        CHECK( !u.has_trait( trait_TAIL_FLUFFY ) );
    }
}

TEST_CASE( "cannibal_not_randomly_selected", " [character] [traits] [random]" )
{
    for( int i = 0; i < 1000; ++i ) {
        trait_id random_trait = ccb::domains::character::random_bad_trait( get_avatar() );
        REQUIRE( random_trait != trait_CANNIBAL );
    }
}

TEST_CASE( "clear_chargen_transient_state_discards_chargen_logs_and_events",
           "[character][chargen][regression]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    ccb::sim::WorldRuntime *const wr = u.world();
    REQUIRE( wr != nullptr );
    ccb::domains::game::clear_chargen_transient_state( *wr );
    REQUIRE( ccb::sim::messages::size( wr ) == 0 );
    REQUIRE( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    REQUIRE( wr->memorial()->dump().empty() );

    ccb::domains::character::toggle_trait_deps( u, trait_TAIL_FLUFFY );
    REQUIRE( u.has_trait( trait_TAIL_FLUFFY ) );
    ccb::domains::character::toggle_trait_deps( u, trait_TAIL_FLUFFY );
    REQUIRE_FALSE( u.has_trait( trait_TAIL_FLUFFY ) );

    CHECK( ccb::sim::messages::size( wr ) > 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() > 0 );

    ccb::domains::character::toggle_trait_deps( u, trait_ALBINO );
    REQUIRE( u.has_trait( trait_ALBINO ) );

    ccb::domains::game::clear_chargen_transient_state( *wr );
    CHECK( ccb::sim::messages::size( wr ) == 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    CHECK( wr->memorial()->dump().empty() );
    CHECK( u.has_trait( trait_ALBINO ) );
    CHECK_FALSE( u.has_trait( trait_TAIL_FLUFFY ) );
}

TEST_CASE( "isolated_preview_avatar_does_not_leak_world_messages_or_events",
           "[character][chargen][regression]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    ccb::sim::WorldRuntime *const wr = u.world();
    REQUIRE( wr != nullptr );
    ccb::domains::game::clear_chargen_transient_state( *wr );

    ccb::sim::WorldRuntimeServices preview_services;
    preview_services.options = wr->options();
    ccb::sim::WorldRuntime preview_world( preview_services );
    preview_world.transient_state().chargen_outfit_gender = true;
    avatar preview;
    preview.bind_world( &preview_world );
    preview.set_gender( true, false );
    preview.set_body();
    preview.identity().prof = &profession_baseball_player.obj();
    preview.set_mutation( trait_TAIL_FLUFFY );
    ccb::domains::character::recalc_hp( preview );
    ccb::domains::character::add_profession_items( preview, false );

    CHECK( preview.has_trait( trait_TAIL_FLUFFY ) );
    CHECK( preview.is_armed() );
    CHECK( ccb::sim::messages::size( wr ) == 0 );
    CHECK( wr->stats()->get_events( event_type::gains_mutation ).count() == 0 );
    CHECK( wr->memorial()->dump().empty() );
}

TEST_CASE( "character_preview_overlay_ids_do_not_leak_variants",
           "[character][chargen][character_preview]" )
{
    avatar &u = get_avatar();
    clear_avatar();
    u.set_mutation( trait_hair_buzzcut, trait_hair_buzzcut->variant( "blond" ) );
    u.set_mutation( trait_ALBINO );
    u.set_mutation( trait_ASTHMA );
    u.set_mutation( trait_TAIL_FLUFFY );

    const auto overlays = ccb::domains::character::get_overlay_ids( u );
    bool saw_buzzcut = false;
    for( const auto &ov : overlays ) {
        if( ov.first == "mutation_hair_buzzcut" ) {
            saw_buzzcut = true;
            CHECK( ov.second == "blond" );
        } else if( ov.first == "mutation_ALBINO" || ov.first == "mutation_ASTHMA" ||
                   ov.first == "mutation_TAIL_FLUFFY" ) {
            CHECK( ov.second.empty() );
        }
    }
    CHECK( saw_buzzcut );
}

TEST_CASE( "character_preview_signature_and_live_resolution",
           "[character][chargen][character_preview]" )
{
    namespace ncd = ccb::legacy_frontends::menus::newcharacter_detail;
    avatar &u = get_avatar();
    clear_avatar();
    u.set_gender( true, false );
    u.identity().prof = profession::generic();
    u.set_mutation( trait_hair_buzzcut, trait_hair_buzzcut->variant( "black" ) );

    character_creator_uistate state;
    state.selected_tab = CHARCREATOR_POINTS;
    const ncd::character_preview_state base_spec =
        ncd::resolve_character_preview_state( u, state, true );
    const std::string base_sig = ncd::character_preview_signature( base_spec, 96, "Chibi_Ultica" );

    // Changing outfit gender or tileset must invalidate signature.
    ncd::character_preview_state outfit_spec = base_spec;
    outfit_spec.outfit_gender = false;
    CHECK( ncd::character_preview_signature( outfit_spec, 96, "Chibi_Ultica" ) != base_sig );
    CHECK( ncd::character_preview_signature( base_spec, 96, "MSXotto+" ) != base_sig );

    // Previewing a different variant overrides the confirmed avatar without mutating it.
    state.preview_variant_override = preview_trait_override{ trait_hair_buzzcut, "blond" };
    const ncd::character_preview_state var_spec =
        ncd::resolve_character_preview_state( u, state, true );
    CHECK( ncd::character_preview_signature( var_spec, 96, "Chibi_Ultica" ) != base_sig );
    CHECK( ccb::domains::character::has_trait_variant( u, { trait_hair_buzzcut, "black" } ) );
    state.preview_variant_override.reset();

    // Hovering a profession previews it without mutating the confirmed avatar.
    state.selected_tab = CHARCREATOR_PROFESSION;
    state.sorted_professions = { profession_baseball_player };
    state.selected_profession_index = 0;
    const ncd::character_preview_state prof_spec =
        ncd::resolve_character_preview_state( u, state, true );
    CHECK( prof_spec.prof == profession_baseball_player );
    CHECK( u.identity().prof == profession::generic() );

    // Hovering a conflicting hair trait replaces the existing one and inherits its variant.
    state.selected_tab = CHARCREATOR_TRAITS;
    state.sorted_traits = { trait_hair_crewcut };
    state.selected_trait_index = 0;
    const ncd::character_preview_state trait_spec =
        ncd::resolve_character_preview_state( u, state, true );
    bool saw_crewcut_black = false;
    bool saw_buzzcut = false;
    for( const auto &mut : trait_spec.mutations ) {
        if( mut.first == trait_hair_crewcut ) {
            saw_crewcut_black = mut.second == "black";
        }
        if( mut.first == trait_hair_buzzcut ) {
            saw_buzzcut = true;
        }
    }
    CHECK( saw_crewcut_black );
    CHECK_FALSE( saw_buzzcut );
    CHECK( u.has_trait( trait_hair_buzzcut ) );
    CHECK_FALSE( u.has_trait( trait_hair_crewcut ) );

    // populate_preview_avatar applies profession, variant, and outfit_gender on a throwaway world.
    ccb::sim::WorldRuntimeServices preview_services;
    preview_services.options = u.world()->options();
    ccb::sim::WorldRuntime preview_world( preview_services );
    avatar preview;
    preview.bind_world( &preview_world );
    ncd::character_preview_state full_spec = prof_spec;
    full_spec.outfit_gender = false;
    full_spec.mutations = { { trait_hair_crewcut, "blond" } };
    ncd::populate_preview_avatar( full_spec, preview );
    CHECK( preview.identity().prof == &profession_baseball_player.obj() );
    CHECK( preview_world.transient_state().chargen_outfit_gender == false );
    CHECK( ccb::domains::character::has_trait_variant( preview, { trait_hair_crewcut, "blond" } ) );
    CHECK( preview.is_armed() );
}

TEST_CASE( "single_whitelisted_scenario_preloads_past_achievements_before_can_pick",
           "[new_character][scenario]" )
{
    clear_past_achievements();
    clear_past_games();
    get_past_achievements();

    const scenario *scen = scenario::generic();
    REQUIRE( scen != nullptr );
    std::vector<const scenario *> only_one = { scen };
    scenario_sorter sorter{ true, true, true };
    std::stable_sort( only_one.begin(), only_one.end(), sorter );
    REQUIRE( only_one.size() == 1 );
    CHECK( only_one.front()->can_pick().success() );
}

TEST_CASE( "chargen_uilist_entry_keeps_label_when_screen_reader_mode_enabled",
           "[new_character][ui][uilist]" )
{
    namespace ncd = ccb::legacy_frontends::menus::newcharacter_detail;
    {
        override_option screen_reader( "SCREEN_READER_MODE", "true" );
        const uilist_entry entry = ncd::get_uilist_entry( "Survivor" );
        CHECK( entry.txt == "Survivor" );
    }
    {
        override_option screen_reader( "SCREEN_READER_MODE", "false" );
        const uilist_entry entry = ncd::get_uilist_entry( "Survivor" );
        CHECK( entry.txt == "Survivor" );
    }
}

TEST_CASE( "chargen_preview_handles_sunlight_dependent_and_all_starting_traits_without_map",
           "[character][chargen][character_preview][regression]" )
{
    namespace ncd = ccb::legacy_frontends::menus::newcharacter_detail;
    avatar &u = get_avatar();
    clear_avatar();
    REQUIRE( u.world() != nullptr );
    REQUIRE( trait_SUNLIGHT_DEPENDENT.is_valid() );

    ccb::sim::WorldRuntimeServices preview_services;
    preview_services.options = u.world()->options();
    ccb::sim::WorldRuntime preview_world( preview_services );
    REQUIRE( preview_world.active_map_context() == nullptr );
    REQUIRE( preview_world.weather() == nullptr );

    ncd::character_preview_state sunlight_spec;
    sunlight_spec.male = true;
    sunlight_spec.outfit_gender = true;
    sunlight_spec.prof = profession::generic()->ident();
    sunlight_spec.mutations = { { trait_WOOLALLERGY, "" }, { trait_SUNLIGHT_DEPENDENT, "" } };

    avatar sunlight_preview;
    sunlight_preview.bind_world( &preview_world );
    REQUIRE_NOTHROW( ncd::populate_preview_avatar( sunlight_spec, sunlight_preview ) );
    CHECK( sunlight_preview.has_trait( trait_WOOLALLERGY ) );
    CHECK( sunlight_preview.has_trait( trait_SUNLIGHT_DEPENDENT ) );

    for( const mutation_branch &mut : mutation_branch::get_all() ) {
        if( !mut.startingtrait ) {
            continue;
        }
        CAPTURE( mut.id.str() );
        ncd::character_preview_state spec;
        spec.male = true;
        spec.outfit_gender = true;
        spec.prof = profession::generic()->ident();
        const std::string variant_id = mut.variants.empty() ? std::string() : mut.variants.begin()->first;
        spec.mutations = { { mut.id, variant_id } };

        avatar preview;
        preview.bind_world( &preview_world );
        CHECK_NOTHROW( ncd::populate_preview_avatar( spec, preview ) );
    }
}
