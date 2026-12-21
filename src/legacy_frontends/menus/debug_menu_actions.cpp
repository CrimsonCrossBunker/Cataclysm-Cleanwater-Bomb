#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/npc/npc.h"
#include "domains/creatures/monster.h"

#include <cstddef>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "scripting/lua_platform/hook_cli.h"
#endif

namespace debug_menu
{

void write_hooks()
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    std::size_t hook_count = 0;
    write_to_file( "hooks.output", [&hook_count]( std::ostream & testfile ) {
        hook_count = cata::lua_platform::write_active_hooks_text( testfile );
    }, "hooks" );
    popup( string_format( _( "Wrote %zu Lua hook(s) to hooks.output" ), hook_count ) );
#else
    popup( _( "Lua Platform is disabled in this build." ) );
#endif
}

void append_debug_actions_part_1( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::EDIT_PLAYER, translate_marker( "Edit player/NPC" ), "edit player npc character stat", "Player", []()
            {
                character_edit_menu();
            }
        },
        {
            debug_menu_index::MUTATE, translate_marker( "Mutate" ), "mutation trait", "Player", []()
            {
                wishmutate( &get_avatar() );
            }
        },
        {
            debug_menu_index::CHANGE_SKILLS, translate_marker( "Skills" ), "skill xp level", "Player", []()
            {
                wishskill( &get_avatar() );
            }
        },
        {
            debug_menu_index::CHANGE_THEORY, translate_marker( "Theory" ), "skill theory level", "Player", []()
            {
                wishskill( &get_avatar(), true );
            }
        },
        {
            debug_menu_index::WISHPROFICIENCY, translate_marker( "Proficiencies" ), "proficiency learn", "Player", []()
            {
                wishproficiency( &get_avatar() );
            }
        },
        {
            debug_menu_index::CHANGE_SPELLS, translate_marker( "Spells" ), "spell magic learn", "Player", []()
            {
                change_spells( get_avatar() );
            }
        },
        {
            debug_menu_index::LEARN_MA, translate_marker( "Learn all martial arts" ), "martial arts ma", "Player", []()
            {
                add_msg( m_info, _( "Martial arts debug." ) );
                add_msg( _( "Your eyes blink rapidly as knowledge floods your brain." ) );
                for( auto &style : all_martialart_types() ) {
                    if( style != style_none ) {
                        get_avatar().progression().martial_arts_data->add_martialart( style );
                    }
                }
                add_msg( m_good, _( "You now know a lot more than just 10 styles of kung fu." ) );
            }
        },
        {
            debug_menu_index::UNLOCK_RECIPES, translate_marker( "Unlock recipes" ), "recipe learn unlock", "Player", []()
            {
                add_msg( m_info, _( "Recipe debug." ) );
                add_msg( _( "Your eyes blink rapidly as knowledge floods your brain." ) );
                for( const auto &e : recipe_dict ) {
                    get_avatar().learn_recipe( &e.second );
                }
                add_msg( m_good, _( "You know how to craft that now." ) );
            }
        },
        {
            debug_menu_index::FORGET_ALL_RECIPES, translate_marker( "Forget recipes" ), "recipe forget", "Player", []()
            {
                add_msg( m_info, _( "Recipe debug: forget recipes." ) );
                ccb::domains::character::forget_all_recipes( get_avatar() );
                add_msg( m_bad, _( "You don't know how to craft anymore." ) );
            }
        },
        {
            debug_menu_index::FORGET_ALL_ITEMS, translate_marker( "Forget items" ), "item forget", "Player", []()
            {
                add_msg( m_info, _( "Recipe debug: forget items." ) );
                uistate.read_items.clear();
                add_msg( m_bad, _( "You don't know about any items anymore." ) );
            }
        },
        {
            debug_menu_index::DAMAGE_SELF, translate_marker( "Damage self" ), "hurt damage hp", "Player", []()
            {
                damage_self();
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_2( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::BLEED_SELF, translate_marker( "Bleed self" ), "bleed bleeding", "Player", []()
            {
                bleed_self();
            }
        },
        {
            debug_menu_index::SET_AUTOMOVE, translate_marker( "Set automove" ), "automove auto move", "Player", []()
            {
                set_automove();
            }
        },
        {
            debug_menu_index::CONTROL_NPC, translate_marker( "Control NPC" ), "npc swap control", "Player", []()
            {
                control_npc_menu();
            }
        },
        {
            debug_menu_index::EDIT_MONSTER, translate_marker( "Edit monster" ), "monster edit", "Player", []()
            {
                monster_edit_menu();
            },
            nullptr, true
        },
        {
            debug_menu_index::IMPORT_FOLLOWER, translate_marker( "Import follower" ), "npc follower import", "Player", []()
            {
                import_folower();
            }
        },
        {
            debug_menu_index::EXPORT_FOLLOWER, translate_marker( "Export follower" ), "npc follower export", "Player", []()
            {
                npc *export_me = select_follower_to_export();
                if( !export_me ) {
                    return;
                }
                cata_path export_name = prepare_export_dir_and_find_unused_name( export_me->identity().name );
                export_me->export_to( export_name );
                popup( _( "Written: %s" ), export_name.get_unrelative_path().string() );
            }
        },
        {
            debug_menu_index::EXPORT_SELF, translate_marker( "Export self" ), "export self npc", "Player", []()
            {
                cata_path export_name = prepare_export_dir_and_find_unused_name( get_avatar().identity().name );
                ccb::domains::character::export_as_npc( get_avatar(), export_name );
                popup( _( "Written: %s" ), export_name.get_unrelative_path().string() );
            }
        },
        {
            debug_menu_index::WISH, translate_marker( "Spawn item" ), "item wish spawn create", "Spawn", []()
            {
                wishitem( &get_avatar() );
            }
        },
        {
            debug_menu_index::SPAWN_ITEM_GROUP, translate_marker( "Spawn item group" ), "item group spawn", "Spawn", []()
            {
                wishitemgroup( false );
            }
        },
        {
            debug_menu_index::SPAWN_ARTIFACT, translate_marker( "Spawn artifact" ), "artifact spawn", "Spawn", []()
            {
                spawn_artifact();
            }
        },
        {
            debug_menu_index::SPAWN_CLAIRVOYANCE, translate_marker( "Spawn clairvoyance" ), "clairvoyance spawn", "Spawn", []()
            {
                get_avatar().i_add( item( itype_architect_cube, calendar::turn ) );
            }
        },
        {
            debug_menu_index::SPAWN_MON, translate_marker( "Spawn monster" ), "monster spawn mon", "Spawn", []()
            {
                wishmonster( std::nullopt );
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_3( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::SPAWN_HORDE, translate_marker( "Spawn horde" ), "horde spawn", "Spawn", []()
            {
                const tripoint_abs_ms &player_abs_ms = get_player_character().pos_abs();
                tripoint_abs_sm horde_dest = project_to<coords::sm>( player_abs_ms + point{0, -240} );
                overmap_buffer.spawn_mongroup( horde_dest, GROUP_DEBUG_EXACTLY_ONE, 1 );
            }
        },
        {
            debug_menu_index::SPAWN_NPC, translate_marker( "Spawn NPC" ), "npc spawn", "Spawn", []()
            {
                spawn_npc();
            }
        },
        {
            debug_menu_index::SPAWN_NPC_FOLLOWER, translate_marker( "Spawn NPC follower" ), "npc follower spawn", "Spawn", []()
            {
                spawn_npc_follower();
            }
        },
        {
            debug_menu_index::SPAWN_NAMED_NPC, translate_marker( "Spawn named NPC" ), "npc spawn named", "Spawn", []()
            {
                spawn_named_npc();
            }
        },
        {
            debug_menu_index::SPAWN_OM_NPC, translate_marker( "Spawn OM NPC" ), "npc overmap spawn om", "Spawn", []()
            {
                int num_of_npcs = 1;
                if( query_int( num_of_npcs, true, _( "How many NPCs to try spawning?" ) ) ) {
                    for( int i = 0; i < num_of_npcs; i++ ) {
                        g->perhaps_add_random_npc( true );
                    }
                }
            }
        },
        {
            debug_menu_index::SPAWN_VEHICLE, translate_marker( "Spawn vehicle" ), "vehicle spawn car", "Spawn", []()
            {
                debug_menu_spawn_vehicle();
            }
        },
        {
            debug_menu_index::SHORT_TELEPORT, translate_marker( "Short teleport" ), "teleport tp short", "Map", []()
            {
                teleport_short();
            }
        },
        {
            debug_menu_index::LONG_TELEPORT, translate_marker( "Long teleport" ), "teleport tp long", "Map", []()
            {
                teleport_long();
            }
        },
        {
            debug_menu_index::OM_TELEPORT, translate_marker( "Teleport adjacent OM" ), "teleport overmap om adjacent", "Map", []()
            {
                teleport_overmap();
            }
        },
        {
            debug_menu_index::OM_TELEPORT_COORDINATES, translate_marker( "Teleport OM coords" ), "teleport overmap coord", "Map", []()
            {
                teleport_overmap( true );
            }
        },
        {
            debug_menu_index::OM_TELEPORT_CITY, translate_marker( "Teleport city" ), "teleport city", "Map", []()
            {
                teleport_city();
            }
        },
        {
            debug_menu_index::MAP_EDITOR, translate_marker( "Map editor" ), "map editor edit", "Map", []()
            {
                g->look_debug();
            }
        },
        {
            debug_menu_index::OM_EDITOR, translate_marker( "Overmap editor" ), "om overmap editor", "Map", []()
            {
                ui::omap::display_editor();
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_4( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::PALETTE_VIEWER, translate_marker( "Palette viewer" ), "palette mapgen", "Map", []()
            {
                debug_palettes::debug_view_all_palettes();
            }
        },
        {
            debug_menu_index::MAP_EXTRA, translate_marker( "Map extra" ), "map extra mapextra", "Map", []()
            {
                map_extra();
            }
        },
        {
            debug_menu_index::NESTED_MAPGEN, translate_marker( "Nested mapgen" ), "nested mapgen", "Map", []()
            {
                spawn_nested_mapgen();
            }
        },
        {
            debug_menu_index::CHANGE_WEATHER, translate_marker( "Change weather" ), "weather", "Map", []()
            {
                change_weather();
            }
        },
        {
            debug_menu_index::WIND_DIRECTION, translate_marker( "Wind direction" ), "wind direction weather", "Map", []()
            {
                wind_direction();
            }
        },
        {
            debug_menu_index::WIND_SPEED, translate_marker( "Wind speed" ), "wind speed weather", "Map", []()
            {
                wind_speed();
            }
        },
        {
            debug_menu_index::FORCE_TEMP, translate_marker( "Force temperature" ), "temperature force weather", "Map", []()
            {
                debug_menu_force_temperature();
            }
        },
        {
            debug_menu_index::CHANGE_TIME, translate_marker( "Change time" ), "time turn calendar", "Map", []()
            {
                const time_point previous = calendar::turn;
                calendar::turn = calendar_ui::select_time_point( previous, _( "Select time point" ) );
                if( calendar::turn > previous ) {
                    map &here = get_map();
                    get_weather().set_nextweather( calendar::turn );
                    for( const tripoint_bub_ms &position : here.points_on_zlevel( get_avatar().pos_bub().z() ) ) {
                        if( here.furn( position )->has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                            ccb::domains::maps::grow_plant( here, position );
                        }
                    }
                }
            }
        },
        {
            debug_menu_index::KILL_AREA, translate_marker( "Kill in area" ), "kill area", "Map", []()
            {
                kill_area();
            }
        },
        {
            debug_menu_index::KILL_MONS, translate_marker( "Kill all monsters" ), "kill monster mons", "Map", []()
            {
                map &m = get_map();
                for( monster &critter : g->all_monsters() ) {
                    if( critter.type->id != mon_generator ) {
                        critter.die( &m, nullptr );
                    }
                }
                g->cleanup_dead();
            }
        },
        {
            debug_menu_index::KILL_NPCS, translate_marker( "Kill all NPCs" ), "kill npc", "Map", []()
            {
                for( npc &guy : g->all_npcs() ) {
                    add_msg( _( "%s's head implodes!" ), guy.get_name() );
                    guy.set_part_hp_cur( bodypart_id( "head" ), 0 );
                }
            }
        },
        {
            debug_menu_index::GEN_SOUND, translate_marker( "Generate sound" ), "sound", "Map", []()
            {
                gen_sound();
            }
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}

void append_debug_actions_part_5( std::vector<debug_action_entry> &out )
{
    // NOLINTBEGIN(cata-no-static-translation)
    const std::vector<debug_action_entry> entries = {
        {
            debug_menu_index::VFX_PREVIEW, translate_marker( "Preview explosion VFX" ), "explosion vfx light shockwave preview", "Map", []()
            {
                vfx_preview();
            }
        },
        {
            debug_menu_index::PRINT_OVERMAPS, translate_marker( "Print overmaps" ), "overmap print dump", "Map", []()
            {
                print_overmaps();
            }
        },
        {
            debug_menu_index::PRINT_REGION_LAYOUT, translate_marker( "Print region layout" ), "overmap region layout dump", "Map", []()
            {
                overmap_buffer.print_region_layout();
            }
        },
        {
            debug_menu_index::VEHICLE_BATTERY_CHARGE, translate_marker( "Vehicle battery charge" ), "vehicle battery charge", "Vehicle", []()
            {
                vehicle_battery_charge();
            }
        },
        {
            debug_menu_index::VEHICLE_DELETE, translate_marker( "Delete vehicle" ), "vehicle delete", "Vehicle", []()
            {
                map &m = get_map();
                if( const optional_vpart_position ovp = m.veh_at( player_picks_tile() ) ) {
                    m.destroy_vehicle( &ovp->vehicle() );
                    return;
                }
                if( query_yn( _( "There's no vehicle there, destroy vehicles in all loaded submaps?" ) ) ) {
                    for( VehicleList vehs = m.get_vehicles(); !vehs.empty(); vehs = m.get_vehicles() ) {
                        vehicle *veh = vehs.begin()->v;
                        m.destroy_vehicle( veh );
                    }
                }
            }
        },
        {
            debug_menu_index::VEHICLE_EXPORT, translate_marker( "Export vehicle prototype" ), "vehicle export prototype", "Vehicle", []()
            {
                vehicle_export();
            }
        },
        {
            debug_menu_index::VEHICLE_EFFECTS, translate_marker( "Vehicle effects" ), "vehicle effect", "Vehicle", []()
            {
                vehicle_effects();
            }
        },
        {
            debug_menu_index::EDIT_GLOBAL_VARS, translate_marker( "Edit global vars" ), "global var variable edit", "Data", []()
            {
                edit_vars( _( "Edit global variables" ), get_globals().get_global_values() );
            },
            translate_marker( "Open the legacy global variable editor uilist" )
        },
        {
            debug_menu_index::WRITE_GLOBAL_VARS, translate_marker( "Write global vars" ), "global var write export", "Data", []()
            {
                write_global_vars();
            },
            translate_marker( "Dump every global variable to a file in the save dir" )
        },
        {
            debug_menu_index::WRITE_HOOKS, translate_marker( "Write hooks" ), "hook lua write export dump", "Data", []()
            {
                write_hooks();
            },
            translate_marker( "Dump registered Lua hooks to hooks.output" )
        },
    };
    // NOLINTEND(cata-no-static-translation)
    out.insert( out.end(), entries.begin(), entries.end() );
}


} // namespace debug_menu
