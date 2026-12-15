#include <cctype>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "avatar.h"
#include "cata_catch.h"
#include "domains/creatures/monster.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/items/flag.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/magic.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/player_display_internal.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "map_helpers_tests.h"
#include "options_helpers.h"
#include "player_helpers.h"
#include "protocol/command.h"
#include "protocol/play_commands.h"
#include "sim/world/choice_session.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"

#include "legacy_frontends/curses/cursesport.h"

namespace
{

const activity_id ACT_AIM( "ACT_AIM" );
const activity_id ACT_RELOAD( "ACT_RELOAD" );
const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
const itype_id itype_9mm( "9mm" );
const itype_id itype_arrow_field_point_fletched( "arrow_field_point_fletched" );
const itype_id itype_arrow_wood( "arrow_wood" );
const itype_id itype_debug_backpack( "debug_backpack" );
const itype_id itype_glock_19( "glock_19" );
const itype_id itype_glockbigmag( "glockbigmag" );
const itype_id itype_glockmag( "glockmag" );
const itype_id itype_rock( "rock" );
const itype_id itype_selfbow( "selfbow" );
const itype_id itype_test_rag( "test_rag" );
const spell_id spell_test_eoc_spell( "test_eoc_spell" );
const spell_id spell_test_spell_json( "test_spell_json" );
const spell_id spell_test_spell_pew( "test_spell_pew" );

void prepare_combat_arena( avatar &you, map &here, const tripoint_bub_ms &center )
{
    clear_map_without_vision();
    clear_avatar();
    set_time_to_day();
    for( int dx = -2; dx <= 6; ++dx ) {
        for( int dy = -2; dy <= 2; ++dy ) {
            const tripoint_bub_ms pt = center + tripoint( dx, dy, 0 );
            here.ter_set( pt, ter_id( "t_floor" ) );
            here.furn_set( pt, furn_id( "f_null" ) );
            here.i_clear( pt );
        }
    }
    you.setpos( here, center );
    you.set_moves( 100 );
    ccb::domains::maps::build_map_cache( here, center.z(), true );
    here.update_visibility_cache( center.z() );
}

item make_loaded_mag( const itype_id &mag_id, const itype_id &ammo_id, const int qty )
{
    item mag( mag_id );
    mag.ammo_set( ammo_id, qty );
    return mag;
}

ccb::protocol::ChoiceAnswer make_coord_answer(
    const std::string &choice_id, const tripoint_abs_ms &abs_pt )
{
    ccb::protocol::ChoiceAnswer ans;
    ans.choice_id = choice_id;
    ans.confirmed = true;
    ans.target_coord = ccb::protocol::world_coord{ abs_pt.x(), abs_pt.y(), abs_pt.z() };
    return ans;
}

ccb::protocol::ChoiceAnswer make_timeout_or_fire_answer(
    const ccb::protocol::ChoiceSpec &spec, avatar &you,
    const tripoint_abs_ms &target_abs, int &fire_calls )
{
    if( ++fire_calls == 1 ) {
        you.set_moves( 0 );
        ccb::protocol::ChoiceAnswer ans;
        ans.choice_id = spec.choice_id;
        return ans;
    }
    return make_coord_answer( spec.choice_id, target_abs );
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__( ( noinline ) )
#endif
unsigned char clobber_stack_frame()
{
    volatile unsigned char trash[4096];
    for( std::size_t i = 0; i < sizeof( trash ); ++i ) {
        trash[i] = 0xA5U;
    }
    return trash[sizeof( trash ) - 1];
}

#if !defined(TUI)
std::optional<int> parse_signed_int_after_colon( const std::string &row )
{
    const std::size_t colon = row.find( ':' );
    if( colon == std::string::npos ) {
        return std::nullopt;
    }
    std::size_t i = colon + 1;
    while( i < row.size() && std::isspace( static_cast<unsigned char>( row[i] ) ) ) {
        ++i;
    }
    const std::size_t start = i;
    if( i < row.size() && ( row[i] == '-' || row[i] == '+' ) ) {
        ++i;
    }
    const std::size_t digits_start = i;
    while( i < row.size() && std::isdigit( static_cast<unsigned char>( row[i] ) ) ) {
        ++i;
    }
    return i > digits_start ? std::optional<int>( std::stoi( row.substr( start, i - start ) ) )
           : std::nullopt;
}

std::string scrape_window_row( const catacurses::window &w, const int row_idx )
{
    const auto *win = static_cast<const cata_cursesport::WINDOW *>( w.get() );
    if( win == nullptr || row_idx < 0 || static_cast<std::size_t>( row_idx ) >= win->line.size() ) {
        return {};
    }
    std::string text;
    for( const auto &cell : win->line[row_idx].chars ) {
        text += cell.ch;
    }
    return text;
}
#endif

} // namespace

TEST_CASE( "stage_e_p0_01_multi_turn_aim_timeout_fire_and_bow_ras",
           "[gameplay_regression][stage_e][ranged][aim]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    const override_option no_reaim( "AIM_AFTER_FIRING", "false" );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    const tripoint_bub_ms target_pos = center + tripoint( 3, 0, 0 );

    SECTION( "ACT_AIM timeout yields turn then fires on turn 2" ) {
        prepare_combat_arena( you, here, center );
        arm_shooter( you, itype_glock_19, {}, itype_9mm );
        REQUIRE( you.get_wielded_item() );
        const int ammo_before = you.get_wielded_item()->ammo_remaining();
        REQUIRE( ammo_before > 0 );
        spawn_test_monster( "mon_zombie", target_pos, false );
        const tripoint_abs_ms target_abs = here.get_abs( target_pos );

        you.assign_activity( aim_activity_actor::use_wielded() );
        REQUIRE( you.mind().activity.id() == ACT_AIM );

        int fire_calls = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            if( spec.choice_id == "ranged::mode_fire" ) {
                return make_timeout_or_fire_answer( spec, you, target_abs, fire_calls );
            }
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            return ans;
        } );

        // Turn 1: Timeout yield must keep ACT_AIM alive and aimed.
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        REQUIRE( fire_calls == 1 );
        REQUIRE( you.mind().activity.id() == ACT_AIM );
        CHECK( you.mind().activity.moves_left > 0 );
        const auto *aim = dynamic_cast<const aim_activity_actor *>( you.mind().activity.actor.get() );
        REQUIRE( aim != nullptr );
        CHECK_FALSE( aim->aborted );
        CHECK( you.get_wielded_item()->ammo_remaining() == ammo_before );

        // Turn 2: Valid Fire target fires bullet and decrements ammo by 1.
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( fire_calls == 2 );
        CHECK( you.mind().activity.is_null() );
        CHECK( you.get_wielded_item()->ammo_remaining() == ammo_before - 1 );
    }

    SECTION( "RELOAD_AND_SHOOT bow with 2 arrow stacks resolves without premature abort" ) {
        prepare_combat_arena( you, here, center );
        you.set_str_base( 14 );
        you.wear_item( item( itype_debug_backpack ), false );
        you.i_add( item( itype_arrow_field_point_fletched, calendar::turn, 5 ) );
        you.i_add( item( itype_arrow_wood, calendar::turn, 5 ) );
        you.set_wielded_item( item( itype_selfbow ) );
        REQUIRE( ( you.get_wielded_item() && you.get_wielded_item()->has_flag( flag_RELOAD_AND_SHOOT ) ) );
        const int arrows_before =
            you.charges_of( itype_arrow_field_point_fletched ) + you.charges_of( itype_arrow_wood );
        REQUIRE( arrows_before == 10 );
        spawn_test_monster( "mon_zombie", target_pos, false );
        const tripoint_abs_ms target_abs = here.get_abs( target_pos );
        you.assign_activity( aim_activity_actor::use_wielded() );
        REQUIRE( you.mind().activity.id() == ACT_AIM );

        int ammo_prompts = 0;
        int fire_calls = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            if( spec.choice_id == "ranged::mode_fire" ) {
                return make_timeout_or_fire_answer( spec, you, target_abs, fire_calls );
            }
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "character::select_ammo" ) {
                ++ammo_prompts;
                ans.selected_index = 1;
            }
            return ans;
        } );

        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( ammo_prompts == 1 );
        REQUIRE( you.mind().activity.id() == ACT_AIM );
        const auto *aim = dynamic_cast<const aim_activity_actor *>( you.mind().activity.actor.get() );
        REQUIRE( aim != nullptr );
        CHECK_FALSE( aim->aborted );
        CHECK( static_cast<bool>( aim->reload_loc ) );

        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( fire_calls == 2 );
        CHECK( you.mind().activity.is_null() );
        CHECK( you.charges_of( itype_arrow_field_point_fletched ) +
               you.charges_of( itype_arrow_wood ) == arrows_before - 1 );
    }
}

TEST_CASE( "stage_e_p0_02_multi_ammo_reload_and_mid_aim_reload_requested",
           "[gameplay_regression][stage_e][reload][aim]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );

    SECTION( "direct reload with 2 distinct compatible magazines assigns ACT_RELOAD" ) {
        prepare_combat_arena( you, here, center );
        you.wear_item( item( itype_debug_backpack ), false );
        you.set_wielded_item( item( itype_glock_19 ) );
        you.i_add( make_loaded_mag( itype_glockmag, itype_9mm, 10 ) );
        you.i_add( make_loaded_mag( itype_glockbigmag, itype_9mm, 20 ) );

        int ammo_prompts = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "character::select_ammo" ) {
                ++ammo_prompts;
                CHECK( spec.options.size() >= 2 );
                ans.selected_index = 1;
            }
            return ans;
        } );

        item_location gun_loc = you.get_wielded_item();
        REQUIRE( gun_loc );
        ccb::domains::game::reload( g->runtime(), gun_loc, true );
        CHECK( ammo_prompts == 1 );
        CHECK( you.mind().activity.id() == ACT_RELOAD );
    }

    SECTION( "mid-aim reload_requested during aim_activity_actor::finish assigns ACT_RELOAD" ) {
        prepare_combat_arena( you, here, center );
        you.wear_item( item( itype_debug_backpack ), false );
        item gun( itype_glock_19 );
        REQUIRE( gun.put_in( make_loaded_mag( itype_glockmag, itype_9mm, 5 ),
                             pocket_type::MAGAZINE_WELL ).success() );
        you.set_wielded_item( gun );
        you.i_add( make_loaded_mag( itype_glockmag, itype_9mm, 10 ) );
        you.i_add( make_loaded_mag( itype_glockbigmag, itype_9mm, 20 ) );

        you.assign_activity( aim_activity_actor::use_wielded() );
        REQUIRE( you.mind().activity.id() == ACT_AIM );

        int ammo_prompts = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "ranged::mode_fire" ) {
                if( auto *aim = dynamic_cast<aim_activity_actor *>(
                                    you.mind().activity.actor.get() ) ) {
                    aim->reload_requested = true;
                }
                ans.cancelled = true;
            } else if( spec.choice_id == "character::select_ammo" ) {
                ++ammo_prompts;
                ans.selected_index = 0;
            }
            return ans;
        } );

        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( ammo_prompts == 1 );
        CHECK( you.mind().activity.id() == ACT_RELOAD );
    }
}

TEST_CASE( "stage_e_dual_mode_choice_session_isolation",
           "[gameplay_regression][stage_e][choice][command]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    ccb::sim::WorldRuntime &rt = g->runtime();
    REQUIRE_FALSE( rt.has_interactive_choice_handler() );

    ccb::sim::CommandDispatcher dispatcher;
    dispatcher.register_handler<ccb::protocol::WaitCmd>(
    []( ccb::sim::WorldRuntime & world, ccb::sim::WorldMutationLog &,
        const ccb::protocol::WorldCommand &, const ccb::protocol::WaitCmd & ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    &world, ccb::protocol::ChoiceSpec::confirm(
                        "stage_e::dispatch_probe", "Proceed with command?" ) );
        if( ans == nullptr ) {
            return ccb::protocol::CommandResult::applied( 0 );
        }
        return ans->confirmed ? ccb::protocol::CommandResult::applied( 10 )
               : ccb::protocol::CommandResult::rejected( "declined", "Declined" );
    } );

    int handler_calls = 0;
    {
        const ccb::sim::ScopedInteractiveChoiceHandler mounted(
            rt, [&]( const ccb::protocol::ChoiceSpec & spec ) {
            ++handler_calls;
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            ans.confirmed = true;
            ans.selected_index = 0;
            return ans;
        } );
        REQUIRE( rt.can_invoke_interactive_choice() );
        const auto *q1 = ccb::sim::ChoiceSession::query_active(
                             &rt, ccb::protocol::ChoiceSpec::confirm( "stage_e::q1", "First?" ) );
        const auto *q2 = ccb::sim::ChoiceSession::query_active(
                             &rt, ccb::protocol::ChoiceSpec::confirm( "stage_e::q2", "Nested?" ) );
        REQUIRE( ( q1 != nullptr && q2 != nullptr ) );
        CHECK( ( q1->choice_id == "stage_e::q1" && q2->choice_id == "stage_e::q2" ) );
        const auto c1 = ccb::sim::ChoiceSession::consume_active(
                            &rt, ccb::protocol::ChoiceSpec::confirm( "stage_e::c1", "Consume?" ) );
        REQUIRE( ( c1.has_value() && c1->confirmed ) );
        CHECK( handler_calls == 3 );

        ccb::sim::WorldMutationLog log;
        ccb::protocol::WorldCommand cmd{ 1, ccb::protocol::ActorRef::from_character(
            you.getID().get_value() ), ccb::protocol::command_authority::player,
            ccb::protocol::WaitCmd{ 1 } };
        const ccb::protocol::CommandResult need = dispatcher.dispatch( rt, log, cmd );
        CHECK( need.status == ccb::protocol::CommandStatus::need_choice );
        REQUIRE( need.choice.has_value() );
        CHECK( need.choice->choice_id == "stage_e::dispatch_probe" );
        CHECK( handler_calls == 3 );

        ccb::protocol::ChoiceAnswer supplied;
        supplied.choice_id = "stage_e::dispatch_probe";
        supplied.confirmed = true;
        cmd.choices.push_back( supplied );
        const ccb::protocol::CommandResult applied = dispatcher.dispatch( rt, log, cmd );
        CHECK( ( applied.status == ccb::protocol::CommandStatus::applied && applied.moves_spent == 10 ) );
        CHECK( handler_calls == 3 );
    }

    CHECK_FALSE( rt.has_interactive_choice_handler() );
    std::vector<ccb::protocol::ChoiceAnswer> empty_answers;
    ccb::sim::ChoiceSession session( empty_answers );
    const ccb::sim::ScopedChoiceSession bind_session( rt, &session );
    CHECK( ccb::sim::ChoiceSession::query_active(
               &rt, ccb::protocol::ChoiceSpec::confirm( "stage_e::unmounted", "Test?" ) ) == nullptr );
    CHECK( session.has_pending_choice() );
    CHECK( handler_calls == 3 );
}

TEST_CASE( "stage_e_p0_03_targeted_and_self_cast_spells",
           "[gameplay_regression][stage_e][magic][spell]" )
{
    const restore_on_out_of_scope restore_turn( calendar::turn );
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms center( 60, 60, 0 );
    const tripoint_bub_ms target_pos = center + tripoint( 3, 0, 0 );

    SECTION( "targeted hostile spell avoids cancel loop in non-blocking mode" ) {
        prepare_combat_arena( you, here, center );
        you.progression().magic->learn_spell( spell_test_spell_pew, you, true );
        you.progression().magic->set_mana( you.progression().magic->max_mana( you ) );
        monster &zombie = spawn_test_monster( "mon_zombie", target_pos, false );
        const int hp_before = zombie.get_hp();
        const tripoint_abs_ms target_abs = here.get_abs( target_pos );

        you.assign_activity( spellcasting_activity_actor(
                                 time_duration::from_moves<int>( 1 ), spell_test_spell_pew,
                                 std::nullopt, std::nullopt, true, true ) );
        REQUIRE( you.mind().activity.id() == ACT_SPELLCASTING );

        std::vector<ccb::protocol::ChoiceAnswer> answers;
        ccb::sim::ChoiceSession session( answers );
        const ccb::sim::ScopedChoiceSession bind_session( g->runtime(), &session );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        REQUIRE( session.has_pending_choice() );
        CHECK( session.pending_choice()->choice_id == "ranged::mode_spell" );
        CHECK( you.mind().activity.id() == ACT_SPELLCASTING );
        CHECK( zombie.get_hp() == hp_before );

        session.take_pending_choice();
        session.push_answer( make_coord_answer( "ranged::mode_spell", target_abs ) );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( you.mind().activity.is_null() );
        CHECK( zombie.get_hp() < hp_before );
    }

    SECTION( "self-cast spell src==dst and component spell consume without cancel loop" ) {
        prepare_combat_arena( you, here, center );
        you.wear_item( item( itype_debug_backpack ), false );
        you.progression().magic->learn_spell( spell_test_eoc_spell, you, true );
        you.progression().magic->learn_spell( spell_test_spell_json, you, true );
        you.progression().magic->set_mana( you.progression().magic->max_mana( you ) );
        const tripoint_abs_ms self_abs = you.pos_abs();

        int mode_spell_calls = 0;
        int stop_targeting_calls = 0;
        const ccb::sim::ScopedInteractiveChoiceHandler handler(
            g->runtime(),
        [&]( const ccb::protocol::ChoiceSpec & spec ) {
            if( spec.choice_id == "ranged::mode_spell" ) {
                ++mode_spell_calls;
                return make_coord_answer( spec.choice_id, self_abs );
            }
            ccb::protocol::ChoiceAnswer ans;
            ans.choice_id = spec.choice_id;
            if( spec.choice_id == "magic::stop_targeting" ) {
                ++stop_targeting_calls;
                ans.confirmed = true;
            }
            return ans;
        } );

        you.assign_activity( spellcasting_activity_actor(
                                 time_duration::from_moves<int>( 1 ), spell_test_eoc_spell,
                                 std::nullopt, std::nullopt, true, true ) );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( mode_spell_calls == 1 );
        CHECK( stop_targeting_calls == 0 );
        CHECK( you.mind().activity.is_null() );
        CHECK( ( you.mind().last_magic_target_pos.has_value() &&
                 *you.mind().last_magic_target_pos == self_abs ) );

        you.i_add( item( itype_test_rag ) );
        you.i_add( item( itype_test_rag ) );
        you.invalidate_crafting_inventory();
        REQUIRE( you.amount_of( itype_test_rag ) == 2 );
        you.assign_activity( spellcasting_activity_actor(
                                 time_duration::from_moves<int>( 1 ), spell_test_spell_json,
                                 std::nullopt, std::nullopt, true, true ) );
        you.set_moves( 100 );
        you.mind().activity.do_turn( you );
        CHECK( you.mind().activity.is_null() );
        CHECK( you.amount_of( itype_test_rag ) == 1 );
    }
}

TEST_CASE( "stage_e_p0_19_p1_14_p2_07_display_origin_and_path_info",
           "[gameplay_regression][stage_e][ui][mod_source][path_info]" )
{
    SECTION( "P0-19 @ display move-cost redraw stays positive after stack overwrite" ) {
        clear_avatar();
        avatar &you = get_avatar();
        const restore_on_out_of_scope restore_termx( TERMX );
        const restore_on_out_of_scope restore_termy( TERMY );
        TERMX = 120;
        TERMY = 40;

        namespace pd = ccb::legacy_frontends::menus::player_display_detail;
        int move_cost = 100;
        const std::map<std::string, int> speed_effects;
        const std::vector<pd::speedlist_entry> speedlist =
            pd::get_speedlist_entries( you, move_cost, speed_effects );
        REQUIRE( move_cost > 0 );

        input_context ctxt( "PLAYER_INFO" );
        for( const char *act : { "SWITCH_GENDER", "morale", "HELP_KEYBINDINGS",
                                 "VIEW_BODYSTAT", "SELECT_STATS_TAB", "SELECT_ENCUMBRANCE_TAB" } ) {
            ctxt.register_action( act );
        }
        pd::player_display_tab curtab = pd::player_display_tab::stats;
        unsigned int line = 0;
        int tip_btn_highlight = -1;
        const std::string race = "Human";

        pd::player_display_windows win_state;
        win_state.init_top_windows( you, race, ctxt, false, tip_btn_highlight,
                                    line, curtab, speedlist, move_cost );
        CHECK( clobber_stack_frame() == 0xA5U );
        REQUIRE( static_cast<bool>( win_state.speed_resize_cb ) );
        REQUIRE( static_cast<bool>( win_state.speed_redraw_cb ) );
        win_state.speed_resize_cb( win_state.ui_speed );
        win_state.speed_redraw_cb( win_state.ui_speed );

#if !defined(TUI)
        const std::string move_row = scrape_window_row( win_state.w_speed, 1 );
        const std::optional<int> rendered_move_cost = parse_signed_int_after_colon( move_row );
        INFO( move_row );
        REQUIRE( rendered_move_cost.has_value() );
        CHECK( *rendered_move_cost == move_cost );
        CHECK( *rendered_move_cost > 0 );
#endif
    }

    SECTION( "P1-14 get_origin filters core ccb/Migrated_Core and retains extension mods" ) {
        const mod_manager *const mman = g->runtime().worlds() != nullptr
                                        ? &g->runtime().worlds()->get_mod_manager() : nullptr;
        using src_list = std::vector<std::pair<itype_id, mod_id>>;
        CHECK( get_origin( src_list{ { itype_rock, mod_id( "ccb" ) } }, mman ).empty() );
        CHECK( get_origin( src_list{ { itype_rock, mod_id( "Migrated_Core" ) } }, mman ).empty() );
        const std::string ext_origin = get_origin( src_list{
            { itype_rock, mod_id( "ccb" ) },
            { itype_rock, mod_id( "stage_e_extension_mod" ) }
        }, mman );
        CHECK_FALSE( ext_origin.empty() );
        CHECK( ext_origin.find( "stage_e_extension_mod" ) != std::string::npos );
        CHECK( ext_origin.find( "'ccb'" ) == std::string::npos );
    }

    SECTION( "P2-07 PATH_INFO directory setters normalize missing trailing slash" ) {
        const std::string old_datadir = PATH_INFO::datadir();
        const std::string old_config = PATH_INFO::config_dir();
        const std::string old_savedir = PATH_INFO::savedir();
        const std::string old_memorial = PATH_INFO::memorialdir();
        const on_out_of_scope restore_paths( [&]() {
            PATH_INFO::set_datadir( old_datadir );
            PATH_INFO::set_config_dir( old_config );
            PATH_INFO::set_savedir( old_savedir );
            PATH_INFO::set_memorialdir( old_memorial );
        } );

        PATH_INFO::set_datadir( "./data" );
        CHECK( ( !PATH_INFO::datadir().empty() && PATH_INFO::datadir().back() == '/' ) );
        CHECK( PATH_INFO::fontdir().find( "datafont" ) == std::string::npos );
        CHECK( PATH_INFO::fontdir().find( "data/font/" ) != std::string::npos );
        PATH_INFO::set_config_dir( "./config" );
        CHECK( ( !PATH_INFO::config_dir().empty() && PATH_INFO::config_dir().back() == '/' ) );
        PATH_INFO::set_savedir( "./save" );
        CHECK( ( !PATH_INFO::savedir().empty() && PATH_INFO::savedir().back() == '/' ) );
        PATH_INFO::set_memorialdir( "./memorial" );
        CHECK( ( !PATH_INFO::memorialdir().empty() && PATH_INFO::memorialdir().back() == '/' ) );
    }
}
