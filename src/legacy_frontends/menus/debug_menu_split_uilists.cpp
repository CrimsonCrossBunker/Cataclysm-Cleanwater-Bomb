#include "legacy_frontends/menus/debug_menu_split_internal.h"
#include "domains/worldgen/north_america.h"

namespace debug_menu
{

void prompt_map_reveal( const std::optional<tripoint_abs_omt> &p )
{
    uilist vis_sel;
    vis_sel.text = _( "Reveal at which vision level?" );
    for( int i = static_cast<int>( om_vision_level::full );
         i >= static_cast<int>( om_vision_level::unseen ); --i ) {
        vis_sel.addentry( i, true, std::nullopt, io::enum_to_string( static_cast<om_vision_level>( i ) ) );
    }
    vis_sel.query();
    if( vis_sel.ret == UILIST_CANCEL ) {
        return;
    }
    if( vis_sel.ret == static_cast<int>( om_vision_level::full ) ) {
        if( !!p ) {
            int reveal_radius = 0;
            if( query_int( reveal_radius, false,
                           _( "Overmap reveal radius: (0-5)" ) ) ) {
                reveal_radius = std::clamp( reveal_radius, 0, 5 );
            }
            tripoint_abs_om p_om = project_to<coords::om>( *p );
            tripoint_range<tripoint_abs_om> p_om_radius = points_in_radius( p_om, reveal_radius );

            for( const tripoint_abs_om &surrounding_om : p_om_radius ) {
                map_reveal( vis_sel.ret, project_to<coords::omt>( surrounding_om ) );
            }
        }
        return;
    }
    map_reveal( vis_sel.ret, p );
}

int player_uilist()
{
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::MUTATE, true, 'M', _( "Mutate" ) ) },
        { uilist_entry( debug_menu_index::CHANGE_SKILLS, true, 's', _( "Change all skills" ) ) },
        { uilist_entry( debug_menu_index::CHANGE_THEORY, true, 'T', _( "Change all skills theoretical knowledge" ) ) },
        { uilist_entry( debug_menu_index::LEARN_MA, true, 'l', _( "Learn all melee styles" ) ) },
        { uilist_entry( debug_menu_index::UNLOCK_RECIPES, true, 'r', _( "Unlock all recipes" ) ) },
        { uilist_entry( debug_menu_index::FORGET_ALL_RECIPES, true, 'f', _( "Forget all recipes" ) ) },
        { uilist_entry( debug_menu_index::FORGET_ALL_ITEMS, true, 'F', _( "Forget all items" ) ) },
        { uilist_entry( debug_menu_index::EDIT_PLAYER, true, 'p', _( "Edit player/NPC" ) ) },
        { uilist_entry( debug_menu_index::DAMAGE_SELF, true, 'd', _( "Damage self" ) ) },
        { uilist_entry( debug_menu_index::BLEED_SELF, true, 'b', _( "Bleed self" ) ) },
        { uilist_entry( debug_menu_index::SET_AUTOMOVE, true, 'a', _( "Set auto move route" ) ) },
        { uilist_entry( debug_menu_index::CONTROL_NPC, true, 'x', _( "Control NPC follower" ) ) },
        { uilist_entry( debug_menu_index::IMPORT_FOLLOWER, true, 'i', _( "Import follower" ) ) },
        { uilist_entry( debug_menu_index::EXPORT_FOLLOWER, true, 'e', _( "Export follower" ) ) },
        { uilist_entry( debug_menu_index::EXPORT_SELF, true, 'E', _( "Export self" ) ) },
    };
    if( !spell_type::get_all().empty() ) {
        uilist_initializer.emplace_back( debug_menu_index::CHANGE_SPELLS, true, 'S',
                                         _( "Change spells" ) );
    }

    return uilist( _( "Player…" ), uilist_initializer );
}

tripoint_abs_ms player_picks_tile()
{
    std::optional<tripoint_bub_ms> newpos = g->look_around();
    return newpos ? get_map().get_abs( *newpos ) : get_player_character().pos_abs();
}

void monster_ammo_edit( monster &mon )
{
    uilist smenu;
    int pos = 0;
    char hotkey = 'a';
    const auto &ammo_map = mon.type->starting_ammo;
    std::vector<itype_id> ammos;
    ammos.reserve( ammo_map.size() );
    for( const std::pair<const itype_id, int> &pair : ammo_map ) {
        ammos.emplace_back( pair.first );
        const itype *display_type = item::find_type( pair.first );
        smenu.addentry( pos, true, hotkey, "%s: %d", display_type->nname( 1 ), mon.ammo[pair.first] );
        pos++;
        hotkey++;
    }
    smenu.query();

    if( smenu.ret > static_cast<int>( ammo_map.size() ) || smenu.ret < 0 ) {
        return;
    }
    itype_id new_ammo;
    new_ammo = ammos[smenu.ret];
    if( new_ammo.is_valid() ) {
        int value = mon.ammo[new_ammo];
        const itype *display_type = item::find_type( new_ammo );
        if( query_int( value, true, _( "Set %s to how much ammo?" ), display_type->nname( 1 ) ) )  {
            if( value < 0 ) {
                value = 0;
            }
            mon.ammo[new_ammo] = value;
        }
    }
}

std::string query_var_value_text()
{
    string_input_popup_imgui popup_val( 85 );
    popup_val.set_label( _( "Text value:" ) );
    return popup_val.query();
}

void edit_vars( std::string const &title, global_variables::impl_t &vars )
{
    uilist global_var_list;
    global_var_list.desc_enabled = true;
    global_var_list.title = title;
    // some ordering shennanigans so that i == 0 is the option to add a new var
    int i = 1;
    std::vector<std::string> keymap_index = {_( "Add new variable" )};
    global_var_list.addentry_desc( 0, true, input_event(), keymap_index[0], "" );
    for( global_variables::impl_t::value_type &some_global : vars ) {
        keymap_index.emplace_back( some_global.first );
        std::string description = string_format( _( "raw var value: %s" ),
            some_global.second.to_string( true ) );
        if( some_global.second.is_dbl() ) {
            double globvar_as_dbl = some_global.second.dbl();
            description += "\n";
            description += string_format( _( "as time_duration: %s" ),
                                          to_string( time_duration::from_turns( globvar_as_dbl ) ) );
            description += "\n";
            description += string_format( _( "as time_point: %s" ),
                                          to_string( calendar::turn_zero + time_duration::from_turns( globvar_as_dbl ) ) );
        }
        global_var_list.addentry_desc( i, true, input_event(), some_global.first, description );
        i++;
    }
    global_var_list.query();
    int selected_globvar = global_var_list.ret;
    if( selected_globvar == 0 ) {
        std::string key;
        string_input_popup_imgui popup_key( 85 );
        popup_key.set_label( _( "Key\n" ) );
        key = popup_key.query();
        if( query_yn( "Is the value a number or a text?  [Y]es for number, [N]o for text." ) ) {
            int value;
            query_int( value, false, "Numeric value:" );
            get_globals().set_global_value( key, value );
        } else {
            const std::string value = query_var_value_text();
            get_globals().set_global_value( key, value );
        }
    } else if( selected_globvar > 0 && selected_globvar <= static_cast<int>( keymap_index.size() ) ) {
        if( query_yn( "Is the value a number or a text?  [Y]es for number, [N]o for text." ) ) {
            int value;
            query_int( value, false, "Numeric value:" );
            get_globals().set_global_value( keymap_index[selected_globvar], value );
        } else {
            const std::string value = query_var_value_text();
            get_globals().set_global_value( keymap_index[selected_globvar], value );
        }
    }
}

void run_eoc_menu( Creature *, bool )
{
    popup( _( "C++ EOC runtime has been retired; use the Lua Platform debug tab." ) );
}

int creature_uilist()
{
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::EDIT_MONSTER, true, 'c', _( "Edit monster" ) ) },
    };

    return uilist( _( "Monster…" ), uilist_initializer );
}

namespace
{

enum monster_edit_choice {
    MON_D_HP, MON_D_MORALE, MON_D_AGGRO, MON_D_ADD_EFFECT, MON_D_ADD_AMMO,
    MON_D_TELE, MON_D_WANDER_DES, MON_D_WANDER, MON_D_ALPHA_EOC, MON_D_BETA_EOC
};

std::string build_monster_debug_summary( const monster &critter )
{
    std::string size_string = "DEBUG";
    // This existing map isn't already extracted for translation...?
    for( const std::pair<const std::string, creature_size> &size_pair : monster::size_map ) {
        if( size_pair.second == critter.get_size() ) {
            size_string = size_pair.first;
            break;
        }
    }
    std::stringstream data;
    data << string_format( _( "Monster %s of type %s" ), critter.disp_name(),
                           critter.type->id.c_str() ) << std::endl;
    if( Creature *summoner = critter.get_summoner() ) {
        data << string_format( _( "Summoned by: %s" ), summoner->disp_name() ) << std::endl;
    }
    if( const time_point summon_t = const_cast<monster &>( critter ).get_summon_time();
        summon_t != calendar::turn_zero ) {
        data << string_format( _( "Expires in: %s" ),
                               to_string( summon_t - calendar::turn ) ) << std::endl;
    }
    data << string_format( _( "Faction: %s" ), critter.get_monster_faction().id().str() ) << std::endl;
    data << string_format( _( "HP(max): %d (%d)" ), critter.get_hp(),
                           critter.get_hp_max() ) << std::endl;
    data << string_format( _( "Volume: %.2fL (size %s)" ), units::to_liter( critter.get_volume() ),
                           size_string ) << std::endl;
    data << string_format( _( "Speed(base): %d (%d)" ), critter.get_speed(),
                           critter.get_speed_base() ) << std::endl;
    data << string_format( _( "Aggression(base): %d (%d)" ), critter.anger,
                           critter.type->agro ) << std::endl;
    data << string_format( _( "Morale(base): %d (%d)" ), critter.morale,
                           critter.type->morale ) << std::endl;
    for( const auto &ammos : critter.ammo ) {
        data << string_format( _( "Ammo: %s rounds of %s" ), ammos.second,
                               ammos.first.c_str() ) << std::endl;
    }
    if( critter.wander_pos != critter.pos_abs() && critter.wander_pos != tripoint_abs_ms() ) {
        data << string_format( _( "Wandering towards: %s" ), critter.wander_pos.to_string() ) << std::endl;
        data << string_format( _( "From cur location: %s" ),
                               critter.pos_abs().to_string() ) << std::endl;
        data << string_format( _( "Desire to wander: %d" ), critter.wandf ) << std::endl;
    }
    for( const item &drop : critter.inv ) {
        data << string_format( _( "Cached item drop: %s" ), drop.tname() ) << std::endl;
    }
    for( const item &harvest : critter.dissectable_inv ) {
        data << string_format( _( "Cached dissection result: %s" ), harvest.tname() ) << std::endl;
    }
    return data.str();
}

void apply_monster_edit_action( monster *critter, int ret )
{
    switch( ret ) {
        case MON_D_HP: {
            int value = critter->get_hp();
            if( query_int( value, true, _( "Set the hitpoints to?" ) ) ) {
                critter->set_hp( value );
            }
            break;
        }
        case MON_D_MORALE: {
            int value = critter->morale;
            if( query_int( value, true, _( "Set the morale to?" ) ) ) {
                critter->morale = value;
            }
            break;
        }
        case MON_D_AGGRO: {
            int value = critter->anger;
            if( query_int( value, true, _( "Set aggression to?" ) ) ) {
                critter->anger = value;
            }
            break;
        }
        case MON_D_ADD_EFFECT:
            wisheffect( *critter->as_monster() );
            break;
        case MON_D_ADD_AMMO:
            if( critter->ammo.empty() ) {
                popup( _( "This monster doesn't have any defined ammo." ) );
                break;
            }
            monster_ammo_edit( *critter );
            break;
        case MON_D_TELE:
            if( tripoint_abs_ms newpos = player_picks_tile(); newpos != get_avatar().pos_abs() ) {
                critter->setpos( newpos );
            }
            break;
        case MON_D_WANDER_DES:
            if( tripoint_abs_ms newpos = player_picks_tile(); newpos != get_avatar().pos_abs() ) {
                critter->wander_to( newpos, 1000 );
            }
            break;
        case MON_D_WANDER: {
            int value = critter->wandf;
            if( query_int( value, true, _( "Set wander desire to?" ) ) ) {
                critter->wandf = value;
            }
            break;
        }
        case MON_D_ALPHA_EOC:
            run_eoc_menu( critter, true );
            break;
        case MON_D_BETA_EOC:
            run_eoc_menu( critter );
            break;
    }
}

} // namespace

void monster_edit_menu()
{
    std::vector<tripoint_bub_ms> locations;
    uilist monster_menu;
    int charnum = 0;
    for( const monster &mon : g->all_monsters() ) {
        monster_menu.addentry( charnum++, true, MENU_AUTOASSIGN, mon.disp_name() );
        locations.emplace_back( mon.pos_bub() );
    }

    if( locations.empty() ) {
        popup( _( "No monsters found inside the bubble, aborting." ) );
        return;
    }

    pointmenu_cb callback( locations );
    monster_menu.callback = &callback;
    monster_menu.query();
    if( monster_menu.ret < 0 || static_cast<size_t>( monster_menu.ret ) >= locations.size() ) {
        return;
    }
    monster *critter = get_creature_tracker().creature_at<monster>( locations[monster_menu.ret], true );
    if( !critter ) {
        return; //No monster, no editing!
    }

    uilist nmenu;
    nmenu.text = build_monster_debug_summary( *critter );
    nmenu.addentry( MON_D_HP, true, 'h', "%s", _( "Set hit points" ) );
    nmenu.addentry( MON_D_MORALE, true, 'o', "%s", _( "Set morale" ) );
    nmenu.addentry( MON_D_AGGRO, true, 'a', "%s", _( "Set aggression" ) );
    nmenu.addentry( MON_D_ADD_EFFECT, true, 'E', "%s", _( "Add an effect" ) );
    nmenu.addentry( MON_D_ADD_AMMO, true, 'A', "%s", _( "Modify ammo" ) );
    nmenu.addentry( MON_D_TELE, true, 'e', "%s", _( "Teleport" ) );
    nmenu.addentry( MON_D_WANDER_DES, true, 'W', "%s",
                    _( "Set wander destination (also sets wander desire to 1000 turns)" ) );
    nmenu.addentry( MON_D_WANDER, true, 'w', "%s", _( "Set wander desire" ) );
    nmenu.addentry( MON_D_ALPHA_EOC, true, 'r', "%s",
                    _( "Run EOC with monster as alpha talker (avatar as beta)" ) );
    nmenu.addentry( MON_D_BETA_EOC, true, 't', "%s",
                    _( "Run EOC with monster as beta talker (avatar as alpha)" ) );

    nmenu.query();
    apply_monster_edit_action( critter, nmenu.ret );
}

int info_uilist()
{
    // always displayed
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::SAVE_SCREENSHOT, true, 'H', _( "Take screenshot" ) ) },
        { uilist_entry( debug_menu_index::GAME_REPORT, true, 'r', _( "Generate game report" ) ) },
        { uilist_entry( debug_menu_index::GAME_MIN_ARCHIVE, true, '!', _( "Generate minimized save archive" ) ) },
        { uilist_entry( debug_menu_index::GAME_STATE, true, 'g', _( "Check game state" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_HORDES, true, 'h', _( "Display hordes" ) ) },
        { uilist_entry( debug_menu_index::TEST_IT_GROUP, true, 'i', _( "Test item group" ) ) },
        { uilist_entry( debug_menu_index::SHOW_SOUND, true, 'c', _( "Show sound clustering" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_WEATHER, true, 'w', _( "Display weather" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_SCENTS, true, 'S', _( "Display overmap scents" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_SCENTS_LOCAL, true, 's', _( "Toggle display local scents" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_SCENTS_TYPE_LOCAL, true, 'y', _( "Toggle display local scents type" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_TEMP, true, 'T', _( "Toggle display temperature" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_SNOW_DEPTH, true, 'W', _( "Toggle display snow depth" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_VEHICLE_AI, true, 'V', _( "Toggle display vehicle autopilot overlay" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_VISIBILITY, true, 'v', _( "Toggle display visibility" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_LIGHTING, true, 'l', _( "Toggle display lighting" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_TRANSPARENCY, true, 'p', _( "Toggle display transparency" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_RADIATION, true, 'R', _( "Toggle display radiation" ) ) },
        { uilist_entry( debug_menu_index::SHOW_MUT_CAT, true, 'm', _( "Show mutation category levels" ) ) },
        { uilist_entry( debug_menu_index::BENCHMARK, true, 'b', _( "Draw benchmark (X seconds)" ) ) },
        { uilist_entry( debug_menu_index::HOUR_TIMER, true, 'E', _( "Toggle hour timer" ) ) },
        { uilist_entry( debug_menu_index::TRAIT_GROUP, true, 't', _( "Test trait group" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_NPC_PATH, true, 'n', _( "Toggle NPC pathfinding on map" ) ) },
        { uilist_entry( debug_menu_index::DISPLAY_NPC_ATTACK, true, 'A', _( "Toggle NPC attack potential values on map" ) ) },
        { uilist_entry( debug_menu_index::PRINT_FACTION_INFO, true, 'f', _( "Print factions info to console" ) ) },
        { uilist_entry( debug_menu_index::PRINT_NPC_MAGIC, true, 'M', _( "Print NPC magic info to console" ) ) },
        { uilist_entry( debug_menu_index::TEST_WEATHER, true, 'W', _( "Test weather" ) ) },
        { uilist_entry( debug_menu_index::WRITE_GLOBAL_EOCS, true, 'C', _( "Write global effect_on_condition(s) to eocs.output" ) ) },
        { uilist_entry( debug_menu_index::WRITE_GLOBAL_VARS, true, 'G', _( "Write global var(s) to var_list.output" ) ) },
        { uilist_entry( debug_menu_index::WRITE_TIMED_EVENTS, true, 'E', _( "Write Timed (E)vents to timed_event_list.output" ) ) },
        { uilist_entry( debug_menu_index::EDIT_GLOBAL_VARS, true, 'a', _( "Edit global v(a)rs" ) ) },
        { uilist_entry( debug_menu_index::TEST_MAP_EXTRA_DISTRIBUTION, true, 'e', _( "Test map extra list" ) ) },
        { uilist_entry( debug_menu_index::GENERATE_EFFECT_LIST, true, 'L', _( "Generate effect list" ) ) },
        { uilist_entry( debug_menu_index::WRITE_CITY_LIST, true, 'C', _( "Write city list to cities.output" ) ) },
        { uilist_entry( debug_menu_index::IMGUI_DEMO, true, 'u', _( "Open ImGui demo screen" ) ) },
#if defined(TILES)
        { uilist_entry( debug_menu_index::RELOAD_GPU_SHADERS, true, 'P', _( "Reload GPU shaders" ) ) },
        { uilist_entry( debug_menu_index::SHADER_TINT_SELF_TEST, true, 'x', _( "Run shader tint self-test" ) ) },
#endif
    };

    return uilist( _( "Info…" ), uilist_initializer );
}

int game_uilist()
{
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::ENABLE_ACHIEVEMENTS, true, 'a', _( "Enable achievements" ) ) },
        { uilist_entry( debug_menu_index::UNLOCK_ALL, true, 'u', _( "Unlock all progression" ) ) },
        { uilist_entry( debug_menu_index::SHOW_MSG, true, 'd', _( "Show debug message" ) ) },
        { uilist_entry( debug_menu_index::CRASH_GAME, true, 'C', _( "Crash game (test crash handling)" ) ) },
        { uilist_entry( debug_menu_index::TEST_END_SCREEN, true, 'T', _( "Show end screen (game over/graveyard)" ) ) },
        { uilist_entry( debug_menu_index::ACTIVATE_EOC, true, 'E', _( "Activate EOC" ) ) },
        { uilist_entry( debug_menu_index::QUIT_NOSAVE, true, 'Q', _( "Quit to main menu" ) )  },
        { uilist_entry( debug_menu_index::QUICKLOAD, true, 'q', _( "Quickload" ) )  },
        { uilist_entry( debug_menu_index::SNAPSHOT_MENU, true, 'n', _( "Snapshot save/load menu" ) )  },
        {
            uilist_entry( debug_menu_index::RELOAD_LUA_SCRIPTS,
                          cata::lua_platform::is_enabled(), 'l', _( "Reload Lua Mod scripts" ) )
        },
    };

    return uilist( _( "Game…" ), uilist_initializer );
}

int vehicle_uilist()
{
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::VEHICLE_BATTERY_CHARGE, true, 'b', _( "Change battery charge" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_VEHICLE, true, 's', _( "Spawn a vehicle" ) ) },
        { uilist_entry( debug_menu_index::VEHICLE_DELETE, true, 'd', _( "Delete vehicle" ) ) },
        { uilist_entry( debug_menu_index::VEHICLE_EXPORT, true, 'e', _( "Export vehicle as prototype" ) ) },
        { uilist_entry( debug_menu_index::VEHICLE_EFFECTS, true, 'f', _( "Export vehicle effects to file" ) ) }
    };

    return uilist( _( "Vehicle…" ), uilist_initializer );
}

int teleport_uilist()
{
    std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::SHORT_TELEPORT, true, 's', _( "Teleport - short range" ) ) },
        { uilist_entry( debug_menu_index::LONG_TELEPORT, true, 'l', _( "Teleport - long range" ) ) },
        { uilist_entry( debug_menu_index::OM_TELEPORT, true, 'o', _( "Teleport - adjacent overmap" ) ) },
        { uilist_entry( debug_menu_index::OM_TELEPORT_COORDINATES, true, 'p', _( "Teleport - specific overmap coordinates" ) ) },
    };

    const bool teleport_city_enabled = north_america::active() ||
                                       get_option<bool>( "SELECT_STARTING_CITY" );
    uilist_initializer.emplace_back( debug_menu_index::OM_TELEPORT_CITY,
                                     teleport_city_enabled, 'c', _( "Teleport - specific city" ) );

    return uilist( _( "Teleport…" ), uilist_initializer );
}

int spawning_uilist()
{
    const std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::WISH, true, 'w', _( "Spawn an item" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_ITEM_GROUP, true, 'W', _( "Spawn an item group" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_NPC, true, 'n', _( "Spawn NPC" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_NPC_FOLLOWER, true, 'f', _( "Spawn NPC follower" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_NAMED_NPC, true, 'p', _( "Spawn named NPC" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_OM_NPC, true, 'N', _( "Spawn random NPC on overmap" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_MON, true, 'm', _( "Spawn monster" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_VEHICLE, true, 'v', _( "Spawn a vehicle" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_ARTIFACT, true, 'a', _( "Spawn artifact" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_CLAIRVOYANCE, true, 'c', _( "Spawn clairvoyance artifact" ) ) },
        { uilist_entry( debug_menu_index::SPAWN_HORDE, true, 'H', _( "Spawn a dummy horde twenty submaps(10 OMTs) to the north" ) ) },
    };

    return uilist( _( "Spawning…" ), uilist_initializer );
}

int map_uilist()
{
    const std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::KILL_AREA, true, 'a', _( "Kill in Area" ) ) },
        { uilist_entry( debug_menu_index::KILL_NPCS, true, 'i', _( "Kill NPCs" ) ) },
        { uilist_entry( debug_menu_index::MAP_EDITOR, true, 'M', _( "Map editor" ) ) },
        { uilist_entry( debug_menu_index::PALETTE_VIEWER, true, 'P', _( "Palette viewer" ) ) },
        { uilist_entry( debug_menu_index::CHANGE_WEATHER, true, 'w', _( "Change weather" ) ) },
        { uilist_entry( debug_menu_index::WIND_DIRECTION, true, 'd', _( "Change wind direction" ) ) },
        { uilist_entry( debug_menu_index::WIND_SPEED, true, 's', _( "Change wind speed" ) ) },
        { uilist_entry( debug_menu_index::GEN_SOUND, true, 'S', _( "Generate sound" ) ) },
        { uilist_entry( debug_menu_index::VFX_PREVIEW, true, 'V', _( "Preview explosion VFX" ) ) },
        { uilist_entry( debug_menu_index::KILL_MONS, true, 'K', _( "Kill all monsters" ) ) },
        { uilist_entry( debug_menu_index::CHANGE_TIME, true, 't', _( "Change time" ) ) },
        { uilist_entry( debug_menu_index::FORCE_TEMP, true, 'T', _( "Force temperature" ) ) },
        { uilist_entry( debug_menu_index::OM_EDITOR, true, 'O', _( "Overmap editor" ) ) },
        { uilist_entry( debug_menu_index::MAP_EXTRA, true, 'm', _( "Spawn map extra" ) ) },
        { uilist_entry( debug_menu_index::NESTED_MAPGEN, true, 'n', _( "Spawn nested mapgen" ) ) },
        { uilist_entry( debug_menu_index::PRINT_OVERMAPS, true, 'v', _( "Print overmaps" ) ) },
        { uilist_entry( debug_menu_index::PRINT_REGION_LAYOUT, true, 'r', _( "Print region layout" ) ) }
    };

    return uilist( _( "Map…" ), uilist_initializer );
}

int quick_setup_uilist()
{
    const std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::QUICK_SETUP, true, 'Q', _( "Quick setup…" ) ) },
        { uilist_entry( debug_menu_index::QUICK_SETUP_CLEAR_MAP, true, 'm', _( "Clear map" ) ) },
        { uilist_entry( debug_menu_index::TOGGLE_SETUP_MUTATION, true, 't', _( "Toggle debug mutations" ) ) },
        { uilist_entry( debug_menu_index::NORMALIZE_BODY_STAT, true, 'n', _( "Normalize body stats" ) ) },
        { uilist_entry( debug_menu_index::SIX_MILLION_DOLLAR_SURVIVOR, true, 'B', _( "Install ALL bionics" ) ) },
    };

    return uilist( _( "Quick setup…" ), uilist_initializer );
}

int faction_uilist()
{
    const std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::EDIT_FACTION, true, 'e', _( "Edit faction" ) ) },
        { uilist_entry( debug_menu_index::PRINT_FACTION_INFO, true, 'p', _( "Print factions info to console" ) ) },
    };

    return uilist( _( "Faction" ), uilist_initializer );
}

int dialogue_uilist()
{
    const std::vector<uilist_entry> uilist_initializer = {
        { uilist_entry( debug_menu_index::TALK_TOPIC, true, 't', _( "Display talk topic" ) ) }
    };

    return uilist( _( "Dialogue…" ), uilist_initializer );
}

/**
 * Create the debug menu UI list.
 * @returns The chosen action.
 */
std::optional<debug_menu_index> debug_menu_uilist()
{
    enum {
        D_CONSOLE, D_INFO, D_GAME, D_SPAWNING, D_PLAYER, D_MONSTER, D_FACTION, D_VEHICLE, D_TELEPORT, D_MAP, D_DIALOGUE, D_QUICK_SETUP
    };

    const std::vector<uilist_entry> debug_menu = {
        { uilist_entry( D_CONSOLE,     true, 'C', _( "Console…" ) ) },
        { uilist_entry( D_INFO,        true, 'i', _( "Info…" ) ) },
        { uilist_entry( D_GAME,        true, 'g', _( "Game…" ) ) },
        { uilist_entry( D_SPAWNING,    true, 's', _( "Spawning…" ) ) },
        { uilist_entry( D_PLAYER,      true, 'p', _( "Player…" ) ) },
        { uilist_entry( D_MONSTER,     true, 'c', _( "Monster…" ) ) },
        { uilist_entry( D_FACTION,     true, 'f', _( "Faction…" ) ) },
        { uilist_entry( D_VEHICLE,     true, 'v', _( "Vehicle…" ) ) },
        { uilist_entry( D_TELEPORT,    true, 't', _( "Teleport…" ) ) },
        { uilist_entry( D_MAP,         true, 'm', _( "Map…" ) ) },
        { uilist_entry( D_DIALOGUE,    true, 'd', _( "Dialogue…" ) ) },
        { uilist_entry( D_QUICK_SETUP, true, 'q', _( "Quick setup…" ) ) },
    };

    while( true ) {
        // TODO(db48x): go back to allowing a uilist to have both a
        // titlebar and descriptive text, so that this menu makes
        // sense and can be auto–sized.
        uilist debug = uilist();
        debug.text = _( "Debug Functions" );
        debug.entries = debug_menu;
        debug.query();
        const int group = debug.ret;

        int action;

        switch( group ) {
            case D_CONSOLE:
                debug_menu::open_console();
                return std::nullopt;
            case D_INFO:
                action = info_uilist();
                break;
            case D_SPAWNING:
                action = spawning_uilist();
                break;
            case D_PLAYER:
                action = player_uilist();
                break;
            case D_MONSTER:
                action = creature_uilist();
                break;
            case D_FACTION:
                action = faction_uilist();
                break;
            case D_TELEPORT:
                action = teleport_uilist();
                break;
            case D_MAP:
                action = map_uilist();
                break;
            case D_GAME:
                action = game_uilist();
                break;
            case D_VEHICLE:
                action = vehicle_uilist();
                break;
            case D_DIALOGUE:
                action = dialogue_uilist();
                break;
            case D_QUICK_SETUP:
                action = quick_setup_uilist();
                break;

            default:
                return std::nullopt;
        }
        if( action >= 0 ) {
            return static_cast<debug_menu_index>( action );
        } else {
            return std::nullopt;
        }
    }
}


} // namespace debug_menu
