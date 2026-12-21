#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/npc/npc.h"

namespace debug_menu
{

void append_debug_actions_part_6( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::WRITE_TIMED_EVENTS, translate_marker( "Write timed events" ), "timed event write", "Data", []()
            {
                write_to_file( "timed_event_list.output", []( std::ostream & testfile ) {
                    testfile << "|;when;type;key;string_id;strength;map_point;faction_id;" << std::endl;
                    for( const timed_event &te : get_timed_events().get_all() ) {
                        testfile << "|;" << to_string( te.when ) << ";" << static_cast<int>( te.type ) << ";" << te.key <<
                                    ";" << te.string_id << ";" << te.strength << ";" << te.map_point << ";" << te.faction_id << ";" <<
                                 std::endl;
                    }
                }, "timed_event_list" );
                popup( _( "Var list written to timed_event_list.output" ) );
            },
            translate_marker( "Dump the queued timed-event list to a file in the save dir" )
        },
        {
            debug_menu_index::WRITE_CITY_LIST, translate_marker( "Write cities" ), "city write", "Data", []()
            {
                write_city_list();
            },
            translate_marker( "Dump the loaded overmap city list to a file in the save dir" )
        },
        {
            debug_menu_index::EDIT_FACTION, translate_marker( "Edit faction" ), "faction edit", "Data", []()
            {
                faction_edit_menu();
            },
            translate_marker( "Open the faction editor uilist" )
        },
        {
            debug_menu_index::PRINT_FACTION_INFO, translate_marker( "Print faction info" ), "faction print", "Data", []()
            {
                int count = 0;
                for( const auto &elem : g->sim_world().faction_manager_ptr->all() ) {
                    std::cout << std::to_string( count ) << " Faction_id key in factions map = " << elem.first.str() <<
                              std::endl;
                    std::cout << std::to_string( count ) << " Faction name associated with this id is " <<
                              elem.second.get_name() << std::endl;
                    std::cout << std::to_string( count ) << " the id of that faction object is " << elem.second.id.str()
                              << std::endl;
                    count++;
                }
                std::cout << "Player faction is " << get_avatar().get_faction()->id.str() << std::endl;
            },
            translate_marker( "Print every loaded faction's relations to the log" )
        },
        {
            debug_menu_index::PRINT_NPC_MAGIC, translate_marker( "NPC magic" ), "npc magic", "Data", []()
            {
                print_npc_magic();
            },
            translate_marker( "Dump nearby NPC spell and magic state to the log" )
        },
        {
            debug_menu_index::TALK_TOPIC, translate_marker( "Talk topic" ), "talk topic dialog", "Data", []()
            {
                display_talk_topic();
            },
            translate_marker( "Pick a dialogue topic and run it on the avatar" )
        },
        {
            debug_menu_index::SHOW_MUT_CAT, translate_marker( "Mutation categories" ), "mutation category", "Data", []()
            {
                for( const auto &elem : get_avatar().body_state().mutation_category_level ) {
                    add_msg( "%s: %d", elem.first.c_str(), elem.second );
                }
            },
            translate_marker( "Print avatar mutation-category scores" )
        },
        {
            debug_menu_index::TEST_IT_GROUP, translate_marker( "Test item group" ), "test item group", "Data", []()
            {
                wishitemgroup( true );
            },
            translate_marker( "Sample an item group and print contents" )
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_7( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::TRAIT_GROUP, translate_marker( "Test trait group" ), "test trait group", "Data", []()
            {
                std::vector<trait_group::Trait_group_tag> groups = mutation_branch::get_all_group_names();
                uilist menu;
                menu.text = _( "Test which group?" );
                for( size_t i = 0; i < groups.size(); ++i ) {
                    menu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, groups[i].str() );
                }
                while( true ) {
                    menu.query();
                    const int index = menu.ret;
                    if( index < 0 || index >= static_cast<int>( groups.size() ) ) {
                        break;
                    }
                    std::map<std::string, int> traitnames;
                    for( size_t a = 0; a < 100; ++a ) {
                        const trait_group::Trait_list traits = trait_group::traits_from( groups[index] );
                        for( const trait_and_var &tr : traits ) {
                            traitnames[tr.name()]++;
                        }
                    }
                    std::multimap<int, std::string> traitnames2;
                    for( const auto &e : traitnames ) {
                        traitnames2.insert( std::pair<int, std::string>( e.second, e.first ) );
                    }
                    uilist results_menu;
                    results_menu.text = _( "Result of 100 spawns:" );
                    for( const auto &e : traitnames2 ) {
                        results_menu.addentry( static_cast<int>( results_menu.entries.size() ), true,
                                               MENU_AUTOASSIGN, string_format( _( "%d x %s" ), e.first, e.second ) );
                    }
                    results_menu.query();
                }
            },
            translate_marker( "Sample a trait group and print contents" )
        },
        {
            debug_menu_index::TEST_MAP_EXTRA_DISTRIBUTION, translate_marker( "Test map extras" ), "test map extra", "Data", []()
            {
                MapExtras::debug_spawn_test( legacy_rng_world() );
            },
            translate_marker( "Roll the map-extra distribution many times and print frequencies" )
        },
        {
            debug_menu_index::BENCHMARK, translate_marker( "Benchmark" ), "benchmark perf", "Data", []()
            {
                int ms = 5000;
                if( query_int( ms, true, _( "Enter benchmark length (in milliseconds):" ) ) ) {
                    draw_benchmark( ms );
                }
            },
            translate_marker( "Run a draw-loop benchmark for a fixed time" )
        },
        {
            debug_menu_index::TEST_WEATHER, translate_marker( "Test weather" ), "weather test", "Data", []()
            {
                get_weather().get_cur_weather_gen().test_weather(
                    g->get_seed(), calendar::turn, g != nullptr ? &g->runtime() : nullptr );
            },
            translate_marker( "Step the weather forecast and print results" )
        },
        {
            debug_menu_index::GENERATE_EFFECT_LIST, translate_marker( "Generate effect list" ), "effect generate", "Data", []()
            {
                generate_effect_list();
            },
            translate_marker( "Dump every effect_type definition to a file in the save dir" )
        },
        {
            debug_menu_index::GAME_STATE, translate_marker( "Game state" ), "game state debug", "Data", []()
            {
                debug_menu_game_state();
            },
            nullptr, true
        },
        {
            debug_menu_index::DISPLAY_HORDES, translate_marker( "Display hordes" ), "display horde", "Overlays", []()
            {
                ui::omap::display_hordes();
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_8( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::DISPLAY_WEATHER, translate_marker( "Display weather" ), "display weather", "Overlays", []()
            {
                ui::omap::display_weather();
            }
        },
        {
            debug_menu_index::DISPLAY_SCENTS, translate_marker( "Display scents" ), "display scent", "Overlays", []()
            {
                ui::omap::display_scents();
            }
        },
        {
            debug_menu_index::DISPLAY_SCENTS_LOCAL, translate_marker( "Display scents (local)" ), "display scent local", "Overlays", []()
            {
                g->display_scent();
                g->display_toggle_overlay( ACTION_DISPLAY_SCENT );
            }
        },
        {
            debug_menu_index::DISPLAY_SCENTS_TYPE_LOCAL, translate_marker( "Display scent type (local)" ), "display scent type local", "Overlays", []()
            {
                g->display_scent();
                g->display_toggle_overlay( ACTION_DISPLAY_SCENT_TYPE );
            }
        },
        {
            debug_menu_index::DISPLAY_TEMP, translate_marker( "Display temperature" ), "display temperature temp", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_TEMPERATURE );
            }
        },
        {
            debug_menu_index::DISPLAY_SNOW_DEPTH, translate_marker( "Display snow depth" ), "display snow depth", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_SNOW_DEPTH );
            }
        },
        {
            debug_menu_index::DISPLAY_VEHICLE_AI, translate_marker( "Display vehicle AI" ), "display vehicle ai", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_VEHICLE_AI );
            }
        },
        {
            debug_menu_index::DISPLAY_VISIBILITY, translate_marker( "Display visibility" ), "display visibility vision", "Overlays", []()
            {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    g->display_visibility();
                } );
            }
        },
        {
            debug_menu_index::DISPLAY_LIGHTING, translate_marker( "Display lighting" ), "display light", "Overlays", []()
            {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    g->display_lighting();
                } );
            }
        },
        {
            debug_menu_index::DISPLAY_TRANSPARENCY, translate_marker( "Display transparency" ), "display transparency", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_TRANSPARENCY );
            }
        },
        {
            debug_menu_index::DISPLAY_RADIATION, translate_marker( "Display radiation" ), "display radiation", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_RADIATION );
            }
        },
        {
            debug_menu_index::DISPLAY_NPC_PATH, translate_marker( "Display NPC path" ), "display npc path pathfinding", "Overlays", []()
            {
                g->debug_pathfinding = !g->debug_pathfinding;
            }
        },
        {
            debug_menu_index::DISPLAY_NPC_ATTACK, translate_marker( "Display NPC attack" ), "display npc attack potential", "Overlays", []()
            {
                g->display_toggle_overlay( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL );
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_9( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::SHOW_SOUND, translate_marker( "Sound clustering" ), "sound show", "Overlays", []()
            {
                show_sound();
            }
        },
        {
            debug_menu_index::HOUR_TIMER, translate_marker( "Hour timer" ), "hour timer", "Overlays", []()
            {
                g->toggle_debug_hour_timer();
            }
        },
        {
            debug_menu_index::QUICK_SETUP, translate_marker( "Quick setup" ), "quick setup", "Game", []()
            {
                do_debug_quick_setup();
            }
        },
        {
            debug_menu_index::QUICK_SETUP_CLEAR_MAP, translate_marker( "Clear map" ), "Clear map", "Game", []()
            {
                clear_map( -OVERMAP_DEPTH, OVERMAP_HEIGHT );
            }
        },
        {
            debug_menu_index::TOGGLE_SETUP_MUTATION, translate_marker( "Toggle debug mutations" ), "debug mutation", "Game", []()
            {
                Character &u = get_avatar();
                for( const trait_id &trait : get_setup_traits() ) {
                    u.toggle_trait( trait );
                }
            }
        },
        {
            debug_menu_index::NORMALIZE_BODY_STAT, translate_marker( "Normalize body" ), "normalize body", "Game", []()
            {
                normalize_body( get_avatar() );
            }
        },
        {
            debug_menu_index::SIX_MILLION_DOLLAR_SURVIVOR, translate_marker( "Install ALL bionics" ), "bionic install all", "Player", []()
            {
                Character &u = get_avatar();
                for( const bionic_data &bionic : bionic_data::get_all() ) {
                    u.add_bionic( bionic.id, 0, true );
                }
                u.set_power_level( 2500_kJ );
            }
        },
        {
            debug_menu_index::ENABLE_ACHIEVEMENTS, translate_marker( "Enable achievements" ), "achievement enable", "Game", []()
            {
                achievements_tracker &achievements = get_achievements();
                if( achievements.is_enabled() ) {
                    popup( _( "Achievements are already enabled" ) );
                } else {
                    achievements.set_enabled( true );
                    popup( _( "Achievements enabled" ) );
                }
            }
        },
        {
            debug_menu_index::UNLOCK_ALL, translate_marker( "Unlock all" ), "unlock all", "Game", []()
            {
                unlock_all();
            }
        },
        {
            debug_menu_index::SAVE_SCREENSHOT, translate_marker( "Screenshot" ), "screenshot save", "Game", []()
            {
                g->queue_screenshot = true;
            }
        },
        {
            debug_menu_index::GAME_REPORT, translate_marker( "Game report" ), "game report", "Game", []()
            {
                game_report();
            }
        },
        {
            debug_menu_index::GAME_MIN_ARCHIVE, translate_marker( "Save archive" ), "save archive", "Game", []()
            {
                export_save_archive_and_game_report();
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_10( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::QUICKLOAD, translate_marker( "Quickload" ), "quickload load", "Game", []()
            {
                if( query_yn(
                        _( "Quickload without saving?  This may cause issues such as duplicated or missing items and vehicles!" ) ) ) {
                    g->quickload();
                }
            }
        },
        {
            debug_menu_index::SNAPSHOT_MENU, translate_marker( "Snapshot save/load menu" ),
            "snapshot save load", "Game", []()
            {
                g->snapshot_menu();
            }
        },
        {
            debug_menu_index::QUIT_NOSAVE, translate_marker( "Quit (no save)" ), "quit nosave exit", "Game", []()
            {
                if( query_yn(
                        _( "Quit without saving?  This may cause issues such as duplicated or missing items and vehicles!" ) ) ) {
                    get_avatar().set_moves( 0 );
                    g->sim_world().uquit = QUIT_NOSAVED;
                }
            }
        },
        {
            debug_menu_index::SHOW_MSG, translate_marker( "Show debug msg" ), "debug msg show", "Game", []()
            {
                debugmsg( "Test debugmsg" );
            }
        },
        {
            debug_menu_index::CRASH_GAME, translate_marker( "Crash game" ), "crash", "Game", []()
            {
                if( query_yn( _( "Are you sure you want to crash the game?" ) ) ) {
                    if( query_yn( _( "Are you REALLY sure you want to crash the game?" ) ) ) {
                        static_cast<void>( raise( SIGSEGV ) );
                    }
                }
            }
        },
        {
            debug_menu_index::TEST_END_SCREEN, translate_marker( "Test end screen" ), "test end screen credits", "Game", []()
            {
                end_screen_data new_instance;
                new_instance.draw_end_screen_ui();
            }
        },
        {
            debug_menu_index::IMGUI_DEMO, translate_marker( "ImGui demo" ), "imgui demo", "Game", []()
            {
                run_imgui_demo();
            }
        },
        {
            debug_menu_index::RELOAD_LUA_SCRIPTS, translate_marker( "Reload Lua Mod scripts" ),
            "reload lua mod scripts platform", "Game", []()
            {
                if( !cata::lua_platform::is_enabled() ) {
                    popup( _( "This build does not include Lua Platform support." ) );
                    return;
                }
                const std::vector<std::string> mods = cata::lua_platform::loaded_mod_ids();
                if( mods.empty() ) {
                    popup( _( "No Lua Mods are active in this world." ) );
                    return;
                }
                std::string error;
                if( !cata::lua_platform::reload_active_mods( error ) ) {
                    if( error.find( "requires_full_data_reload:" ) == 0 ) {
                        popup( _( "Lua static content changed.  Restart the game to reload its definitions.  "
                                  "The previous script registrations remain active.\n\n%s" ), error );
                    } else {
                        popup( _( "Lua script reload failed.  The previous script registrations remain "
                                  "active.\n\n%s" ), error );
                    }
                    return;
                }
                add_msg( m_info, _( "Replaced Lua script registrations for %zu Mods.  "
                                    "Check the message log for callback errors." ), mods.size() );
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_11( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::RELOAD_GPU_SHADERS, translate_marker( "Reload GPU shaders" ), "reload gpu shaders sdl3", "Game", []()
            {
#if defined(TILES)
                cata_shader::request_reprobe();
                add_msg( _( "GPU shaders will reload on next frame." ) );
#endif
            }
        },
        {
            debug_menu_index::SHADER_TINT_SELF_TEST, translate_marker( "Shader tint self-test" ), "shader tint self test gpu", "Game", []()
            {
#if defined(TILES)
                run_shader_tint_self_test();
#endif
            },
            translate_marker( "Draw tinted sprites offscreen and compare them with the expected pixels" )
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

const std::vector<debug_action_entry> &all_actions()
{
    static const std::vector<debug_action_entry> table = []() {
        std::vector<debug_action_entry> out;
        append_debug_actions_part_1( out );
        append_debug_actions_part_2( out );
        append_debug_actions_part_3( out );
        append_debug_actions_part_4( out );
        append_debug_actions_part_5( out );
        append_debug_actions_part_6( out );
        append_debug_actions_part_7( out );
        append_debug_actions_part_8( out );
        append_debug_actions_part_9( out );
        append_debug_actions_part_10( out );
        append_debug_actions_part_11( out );
        return out;
    }();
    return table;
}

const debug_action_entry *find_action( debug_menu_index id )
{
    static const auto idx = []() {
        std::array<const debug_action_entry *, static_cast<size_t>( debug_menu_index::last )> a{};
        for( const debug_action_entry &e : all_actions() ) {
            a[static_cast<size_t>( e.id )] = &e;
        }
        return a;
    }
    ();
    const size_t i = static_cast<size_t>( id );
    return i < idx.size() ? idx[i] : nullptr;
}

void execute_action( debug_menu_index action )
{
    achievements_tracker &achievements = get_achievements();
    static const std::unordered_set<debug_menu_index> non_cheaty_options = {
        debug_menu_index::ENABLE_ACHIEVEMENTS
    };
    if( !is_debug_character() && !non_cheaty_options.count( action ) &&
        achievements.is_enabled() ) {
        add_msg( m_mixed, _( "Achievements have been disabled." ) );
        achievements.set_enabled( false );
    }

    get_event_bus().send<event_type::uses_debug_menu>( action );

    if( action == debug_menu_index::last ) {
        return;
    }
    const debug_action_entry *entry = find_action( action );
    if( entry && entry->execute ) {
        entry->execute();
    }

    get_map().invalidate_map_cache( get_map().get_abs_sub().z() );
}

void debug()
{
    std::optional<debug_menu_index> action = debug_menu_uilist();
    if( !action ) {
        return;
    }
    execute_action( *action );
}

} // namespace debug_menu
