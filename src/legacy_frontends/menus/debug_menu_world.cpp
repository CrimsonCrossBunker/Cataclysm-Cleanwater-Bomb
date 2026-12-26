#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/npc/npc.h"

namespace debug_menu
{

void bleed_self()
{
    uilist smenu;
    smenu.addentry( 0, true, 'q', _( "Torso" ) );
    smenu.addentry( 1, true, 'w', _( "Head" ) );
    smenu.addentry( 2, true, 'a', _( "Left arm" ) );
    smenu.addentry( 3, true, 's', _( "Right arm" ) );
    smenu.addentry( 4, true, 'z', _( "Left leg" ) );
    smenu.addentry( 5, true, 'x', _( "Right leg" ) );
    smenu.query();
    bodypart_id part;
    int intensity = 0;
    switch( smenu.ret ) {
        case 0:
            part = bodypart_id( "torso" );
            break;
        case 1:
            part = bodypart_id( "head" );
            break;
        case 2:
            part = bodypart_id( "arm_l" );
            break;
        case 3:
            part = bodypart_id( "arm_r" );
            break;
        case 4:
            part = bodypart_id( "leg_l" );
            break;
        case 5:
            part = bodypart_id( "leg_r" );
            break;
        default:
            break;
    }
    if( query_int( intensity, false, _( "Add bleeding duration in minutes, equal to intensity:" ) ) ) {
        get_avatar().add_effect( effect_bleed,  1_minutes * intensity, part );
    }
}

void change_weather()
{
    uilist weather_menu;
    weather_menu.text = _( "Select new weather pattern:" );
    weather_manager &weather = get_weather();
    weather_generator wgen = weather.get_cur_weather_gen();
    weather_menu.text = _( "Select new weather pattern:" );
    weather_menu.addentry( 0, true, MENU_AUTOASSIGN, weather.weather_override == WEATHER_NULL ?
                           _( "Keep normal weather patterns" ) : _( "Disable weather forcing" ) );
    for( size_t i = 0; i < wgen.sorted_weather.size(); i++ ) {
        weather_menu.addentry( i, true, MENU_AUTOASSIGN,
                               wgen.sorted_weather[i]->name.translated() );
    }

    weather_menu.query();

    if( weather_menu.ret >= 0 &&
        static_cast<size_t>( weather_menu.ret ) < wgen.sorted_weather.size() ) {
        const weather_type_id selected_weather = wgen.sorted_weather[weather_menu.ret]->id;
        cata::lua_platform::invoke_weather_debug_handler(
            weather.weather_id.str(), false, get_avatar() );
        cata::lua_platform::invoke_weather_debug_handler(
            selected_weather.str(), true, get_avatar() );
        weather.weather_override = selected_weather;
        weather.set_nextweather( calendar::turn );
    }
}

void damage_self()
{
    avatar &player_character = get_avatar();
    const std::vector<bodypart_id> parts = player_character.get_all_body_parts(
            get_body_part_flags::only_main );
    uilist smenu;
    int i = 0;
    for( const bodypart_id &part : parts ) {
        smenu.addentry( i, true, ' ', "%s: %d",
                        part->name.translated(), player_character.get_part_hp_cur( part ) );
        i++;
    }
    smenu.query();
    bodypart_id part;
    int dbg_damage;
    if( smenu.ret >= 0 && static_cast<std::size_t>( smenu.ret ) <= parts.size() ) {
        part = parts[smenu.ret];
        dbg_damage = player_character.get_part_hp_cur( part );
    }
    if( query_int( dbg_damage, true, _( "Damage your %s for how much?" ), part->name.translated() ) ) {
        player_character.apply_damage( nullptr, part, dbg_damage );
        if( player_character.is_dead_state() ) {
            player_character.die( &get_map(), nullptr );
        }
    }
}

void game_report()
{
    show_game_report();
}

void generate_effect_list()
{
    write_to_file( "effect_list.output", [&]( std::ostream & testfile ) {
        testfile << "|;id;duration;intensity;perm;bp" << std::endl;

        for( const effect &eff :  get_player_character().get_effects() ) {
            testfile << "|;" << eff.get_id().str() << ";" << to_string( eff.get_duration() ) << ";" <<
                     eff.get_intensity() << ";" << ( eff.is_permanent() ? "true" : "false" ) << ";" <<
                     eff.get_bp().id().str()
                     << std::endl;
        }

    }, "effect_list" );

    popup( _( "Effect list written to effect_list.output" ) );
}

void gen_sound()
{
    const std::optional<tripoint_bub_ms> where = g->look_around();
    if( !where ) {
        return;
    }

    int volume = 0;
    if( !query_int( volume, false, _( "Volume of sound: " ) ) || volume < 0 ) {
        return;
    }

    sounds::sound( *where, volume, sounds::sound_t::order, string_format( _( "DEBUG SOUND ( %d )" ),
                   volume ) );
}

void vfx_preview()
{
    // Pick an explosion_light recipe to preview.
    const std::vector<explosion_light> &recipes = explosion_lights::get_all();
    if( recipes.empty() ) {
        popup( _( "No explosion_light recipes are loaded." ) );
        return;
    }
    uilist rmenu;
    rmenu.text = _( "Explosion VFX recipe to preview" );
    for( size_t i = 0; i < recipes.size(); i++ ) {
        rmenu.addentry( static_cast<int>( i ), true, MENU_AUTOASSIGN, "%s", recipes[i].id.str() );
    }
    rmenu.query();
    if( rmenu.ret < 0 || rmenu.ret >= static_cast<int>( recipes.size() ) ) {
        return;
    }
    const explosion_light_str_id light = recipes[rmenu.ret].id;

    // Pick a shape.
    uilist smenu;
    smenu.text = _( "Shape" );
    smenu.addentry( 0, true, 'd', _( "Disc (radial blast)" ) );
    smenu.addentry( 1, true, 'l', _( "Line (beam)" ) );
    smenu.addentry( 2, true, 'c', _( "Cone (fan)" ) );
    smenu.addentry( 3, true, 'p', _( "Point" ) );
    smenu.query();
    if( smenu.ret < 0 ) {
        return;
    }

    vfx_emit e;
    e.light = light;
    e.origin = get_avatar().pos_bub();
    switch( smenu.ret ) {
        case 0:
            e.shape = vfx_shape::disc;
            e.radius = 6;
            break;
        case 1:
            e.shape = vfx_shape::line;
            e.radius = 3;  // width
            e.range = 10;
            break;
        case 2:
            e.shape = vfx_shape::cone;
            e.arc_degrees = 60;
            e.range = 10;
            break;
        default:
            e.shape = vfx_shape::point;
            break;
    }

    // Disc/point are centred on a picked tile; line/cone sweep from the avatar
    // toward a picked target.
    if( e.shape == vfx_shape::disc || e.shape == vfx_shape::point ) {
        const std::optional<tripoint_bub_ms> where = g->look_around();
        if( !where ) {
            return;
        }
        e.origin = *where;
        e.target = *where;
    } else {
        const std::optional<tripoint_bub_ms> where = g->look_around();
        if( !where ) {
            return;
        }
        e.target = *where;
    }

    explosion_handler::play_vfx( e );
}

void import_folower()
{
    cata_path export_dir{ cata_path::root_path::user,  "export_dir" };
    std::vector<cata_path> npc_files = get_files_from_path( ".npc",
                                       export_dir, /* recursive_search */ false, /* match_extension */ true );
    if( npc_files.empty() ) {
        popup( _( "There's no NPCs to import!" ) );
        return;
    }
    uilist filemenu;
    int filenum = 0;
    for( const cata_path &path : npc_files ) {
        filemenu.addentry( filenum++, true, MENU_AUTOASSIGN, path.get_unrelative_path().stem().string() );
    }
    filemenu.query();
    if( filemenu.ret < 0 || static_cast<size_t>( filemenu.ret ) >= npc_files.size() ) {
        return;
    }
    try {
        shared_ptr_fast<npc> temp = make_shared_fast<npc>();
        temp->bind_world( &g->runtime() );
        temp->import_and_clean( npc_files[filemenu.ret] );
        g->add_npc_follower( temp->getID() );
        temp->set_attitude( NPCATT_FOLLOW );
        temp->set_fac( faction_your_followers );
        temp->spawn_at_precise( get_avatar().pos_abs() + point( -4, -4 ) );
        overmap_buffer.insert_npc( temp );
        g->load_npcs();
        cata::lua_platform::dispatch_native_npc_spawn(
            *temp, "debug_import" );
    } catch( const std::exception &err ) {
        debugmsg( _( "Failed to read NPC: %s" ), err.what() );
    }
}

void kill_area()
{
    map &here = get_map();
    static_popup popup;
    popup.on_top( true );
    popup.message( "%s", _( "Select first point." ) );

    tripoint_bub_ms initial_pos = get_avatar().pos_bub();
    const look_around_result first = g->look_around( false, initial_pos, initial_pos,
                                     false, true, false );

    if( !first.position ) {
        return;
    }

    popup.message( "%s", _( "Select second point." ) );
    const look_around_result second = g->look_around( false, initial_pos, *first.position,
                                      true, true, false );

    if( !second.position ) {
        return;
    }

    const tripoint_range<tripoint_bub_ms> points = here.points_in_rectangle(
                tripoint_bub_ms( first.position.value() ), tripoint_bub_ms( second.position.value() ) );

    std::vector<Creature *> creatures = g->get_creatures_if(
    [&points]( const Creature & critter ) -> bool {
        return &critter != &get_avatar() && points.is_point_inside( critter.pos_bub() );
    } );

    for( Creature *critter : creatures ) {
        critter->die( &here, nullptr );
    }

    g->cleanup_dead();
}

void map_extra()
{
    map &here = get_map();
    const std::vector<map_extra_id> &mx_str = MapExtras::get_all_function_names();
    uilist mx_menu;
    for( const map_extra_id &extra : mx_str ) {
        mx_menu.addentry( -1, true, -1, extra.str() );
    }
    mx_menu.query();
    int mx_choice = mx_menu.ret;
    if( mx_choice >= 0 && mx_choice < static_cast<int>( mx_str.size() ) ) {
        const tripoint_abs_omt where_omt( ui::omap::choose_point(
                                              _( "Select location to spawn map extra." ), true ) );
        if( !where_omt.is_invalid() ) {
            smallmap mx_map( &g->runtime() );
            swap_map swap( *mx_map.cast_to_map() );
            mx_map.load( where_omt, false );
            MapExtras::apply_function( mx_str[mx_choice], mx_map, where_omt );
            g->load_npcs();
            here.invalidate_map_cache( here.get_abs_sub().z() );
        }
    }
}

void print_npc_magic()
{
    for( npc &guy : g->all_npcs() ) {
        const std::vector<spell_id> spells = guy.progression().magic->spells();
        if( spells.empty() ) {
            std::cout << guy.disp_name() << " does not know any spells." << std::endl;
            continue;
        }
        std::cout << guy.disp_name() << "knows : ";
        int counter = 1;
        for( const spell_id &sp : spells ) {
            std::cout << sp->name.translated() << " ";
            if( counter < static_cast<int>( spells.size() ) ) {
                std::cout << "and ";
            } else {
                std::cout << "." << std::endl;
            }
            counter++;
        }
    }
}

void show_sound()
{
#if defined(TILES)
    map &here = get_map();

    avatar &player_character = get_avatar();
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    const auto &sounds_to_draw = sounds::get_monster_sounds();

    shared_ptr_fast<game::draw_callback_t> sound_cb = make_shared_fast<game::draw_callback_t>( [&]() {
        const point offset {
            player_character.mind().view_offset.xy().raw() + point( POSX - pos.x(), POSY - pos.y() )
        };
        const catacurses::window &w_ter = game_windows( *g ).w_terrain;
        wattron( w_ter, c_yellow );
        for( const tripoint_bub_ms &sound : sounds_to_draw.first ) {
            mvwaddch( w_ter, sound.xy().raw() + offset, '?' );
        }
        wattroff( w_ter, c_yellow );
        wattron( w_ter, c_red );
        for( const tripoint_bub_ms &sound : sounds_to_draw.second ) {
            mvwaddch( w_ter, sound.xy().raw() + offset, '?' );
        }
        wattroff( w_ter, c_red );
    } );
    g->add_draw_callback( sound_cb );

    ui_manager::redraw();
    inp_mngr.wait_for_any_key();
#else
    popup( _( "This binary was not compiled with tiles support." ) );
#endif
}

void set_automove()
{
    avatar &player_character = get_avatar();
    const std::optional<tripoint_bub_ms> dest = g->look_around();
    if( !dest || *dest == player_character.pos_bub() ) {
        return;
    }

    std::vector<tripoint_bub_ms> rt = ccb::domains::maps::route( get_map(),  player_character,
                                      pathfinding_target::point( *dest ) );
    if( !rt.empty() ) {
        ccb::domains::character::set_destination( player_character,  rt );
    } else {
        popup( "Couldn't find path" );
    }
}

void spawn_npc()
{
    avatar &player_character = get_avatar();
    shared_ptr_fast<npc> temp = make_shared_fast<npc>();
    temp->bind_world( &g->runtime() );
    temp->normalize();
    temp->randomize();
    temp->spawn_at_precise( player_character.pos_abs() + point( -4, -4 ) );
    overmap_buffer.insert_npc( temp );
    temp->form_opinion( player_character );
    temp->mission = NPC_MISSION_NULL;
    temp->add_new_mission( get_missions().reserve_random( ORIGIN_ANY_NPC, temp->pos_abs_omt(),
                           temp->getID() ) );
    std::string new_fac_id = "solo_";
    new_fac_id += temp->identity().name;
    new_fac_id += std::to_string( temp->getID().get_value() );
    // create a new "lone wolf" faction for this one NPC
    faction *new_solo_fac = g->sim_world().faction_manager_ptr->add_new_faction( temp->identity().name,
                            faction_id( new_fac_id ), faction_no_faction );
    temp->set_fac( new_solo_fac ? new_solo_fac->id : faction_no_faction );
    g->load_npcs();
    cata::lua_platform::dispatch_native_npc_spawn( *temp, "debug" );
}

void spawn_npc_follower()
{
    avatar &player_character = get_avatar();
    shared_ptr_fast<npc> temp = make_shared_fast<npc>();
    temp->bind_world( &g->runtime() );
    temp->normalize();
    temp->randomize();
    temp->spawn_at_precise( player_character.pos_abs() + point( -4, -4 ) );
    overmap_buffer.insert_npc( temp );
    temp->form_opinion( player_character );
    temp->set_attitude( NPCATT_FOLLOW );
    temp->set_fac( faction_your_followers );
    g->add_npc_follower( temp->getID() );
    temp->mission = NPC_MISSION_NULL;
    temp->add_new_mission( get_missions().reserve_random( ORIGIN_ANY_NPC, temp->pos_abs_omt(),
                           temp->getID() ) );
    g->load_npcs();
    cata::lua_platform::dispatch_native_npc_spawn(
        *temp, "debug_follower" );
}

void spawn_named_npc()
{
    uilist npc_menu;

    npc_menu.text = _( "Choose NPC:" );

    std::vector<npc_template_id> npc_list;

    for( const auto &e : npc_template::get_npc_templates() ) {
        npc_list.emplace_back( e.first );
    }

    std::sort( npc_list.begin(), npc_list.end(), localized_compare );
    int index = 0;

    for( auto &e : npc_list ) {
        npc_menu.addentry( index++, true, MENU_AUTOASSIGN, e.str().c_str() );
    }

    npc_menu.query();

    if( npc_menu.ret >= 0 && npc_menu.ret < static_cast<int>( npc_list.size() ) ) {
        const auto &chosen = npc_list.at( npc_menu.ret );
        if( !chosen.is_valid() ) {
            popup( _( "Invalid NPC template" ) );
            return;
        }

        avatar &player_character = get_avatar();
        shared_ptr_fast<npc> temp = make_shared_fast<npc>();
        temp->bind_world( &g->runtime() );
        temp->normalize();
        temp->load_npc_template( chosen );
        temp->spawn_at_precise( player_character.pos_abs() + point( -4, -4 ) );
        overmap_buffer.insert_npc( temp );
        temp->form_opinion( player_character );

        g->load_npcs();
        cata::lua_platform::dispatch_native_npc_spawn(
            *temp, "debug_template" );
    }

}

void unlock_all()
{
    if( query_yn( _(
                      "Activating this will add the Arcade Mode achievement unlocking all starting "
                      "scenarios and professions for all worlds.  You will need to save the "
                      "character in order to record this.  Achievements are tracked from the "
                      "'achievements' folder if you need to get rid of this (and the 'memorial' "
                      "folder if you need to get rid of this from a dead character in a legacy "
                      "save).  Activating this will spoil factions and situations you may otherwise "
                      "stumble upon naturally while playing.  Some scenarios are frustrating for the "
                      "uninitiated, and some professions skip portions of the game's content.  If "
                      "new to the game, meta progression will help you be introduced to mechanics at "
                      "a reasonable pace." ) ) ) {
        get_achievements().report_achievement( &achievement_achievement_arcade_mode.obj(),
                                               achievement_completion::completed );
    }
}

void vehicle_battery_charge()
{
    map &here = get_map();

    optional_vpart_position v_part_pos = here.veh_at( player_picks_tile() );
    if( !v_part_pos ) {
        add_msg( m_bad, _( "There's no vehicle there." ) );
        return;
    }

    int amount = 0;
    number_input_popup<int> popup( 50, 0, "Charge Battery" );
    popup.set_description( _( "By how much?  (in kJ, negative to discharge)" ) );
    amount = popup.query();
    if( !popup.cancelled() ) {
        vehicle &veh = v_part_pos->vehicle();
        if( amount >= 0 ) {
            ccb::domains::vehicles::power_grid::charge_battery( veh,  here, amount, false );
        } else {
            ccb::domains::vehicles::power_grid::discharge_battery( veh,  here, -amount, false );
        }
    }
}

void vehicle_export()
{
    map &here = get_map();

    if( optional_vpart_position ovp = here.veh_at( get_avatar().pos_abs() ) ) {
        cata_path export_dir{ cata_path::root_path::user,  "export_dir" };
        assure_dir_exist( export_dir );
        string_input_popup_imgui file_popup( 50, "", _( "Export vehicle" ) );
        file_popup.set_description( _( "Exported file name?" ) );
        const std::string text = file_popup.query();
        if( file_popup.cancelled() || text.empty() ) {
            return;
        }
        cata_path veh_path = export_dir / ( text + ".json" );
        try {
            write_to_file( veh_path, [&]( std::ostream & fout ) {
                JsonOut jsout( fout );
                ovp->vehicle().refresh( );
                vehicle_prototype::save_vehicle_as_prototype( ovp->vehicle(), jsout );
            } );
            popup( _( "Written: %s .\n Please format the exported file for readability." ),
                   veh_path.get_unrelative_path().string() );
        } catch( const std::exception &err ) {
            debugmsg( _( "Failed to export vehicle: %s" ), err.what() );
        }
        return;
    }
    add_msg( m_bad, _( "There's no vehicle there." ) );
}

void vehicle_effects()
{
    map &here = get_map();

    optional_vpart_position v_part_pos = here.veh_at( player_picks_tile() );
    if( !v_part_pos ) {
        add_msg( m_bad, _( "There's no vehicle there." ) );
        return;
    }

    write_to_file( "effect_list.output", [&]( std::ostream & testfile ) {
        testfile << "|;id;duration;intensity;perm;bp" << std::endl;

        for( const effect &eff :  v_part_pos.value().vehicle().get_effects() ) {
            testfile << "|;" << eff.get_id().str() << ";" << to_string( eff.get_duration() ) << ";" <<
                     eff.get_intensity() << ";" << ( eff.is_permanent() ? "true" : "false" ) << ";" << std::endl;
        }

    }, "effect_list" );

    popup( _( "Effect list written to effect_list.output" ) );

}

void wind_direction()
{
    uilist wind_direction_menu;
    wind_direction_menu.text = _( "Select new wind direction:" );
    weather_manager &weather = get_weather();
    wind_direction_menu.addentry( 0, true, MENU_AUTOASSIGN, weather.wind_direction_override ?
                                  _( "Disable direction forcing" ) : _( "Keep normal wind direction" ) );
    int count = 1;
    for( int angle = 0; angle <= 315; angle += 45 ) {
        wind_direction_menu.addentry( count, true, MENU_AUTOASSIGN, get_wind_arrow( angle ) );
        count += 1;
    }
    wind_direction_menu.query();
    if( wind_direction_menu.ret == 0 ) {
        weather.wind_direction_override = std::nullopt;
        weather.set_nextweather( calendar::turn );
    } else if( wind_direction_menu.ret >= 0 && wind_direction_menu.ret < 9 ) {
        weather.wind_direction_override = ( wind_direction_menu.ret - 1 ) * 45;
        weather.set_nextweather( calendar::turn );
    }
}

void wind_speed()
{
    uilist wind_speed_menu;
    wind_speed_menu.text = _( "Select new wind speed:" );
    weather_manager &weather = get_weather();
    wind_speed_menu.addentry( 0, true, MENU_AUTOASSIGN, weather.wind_direction_override ?
                              _( "Disable speed forcing" ) : _( "Keep normal wind speed" ) );
    int count = 1;
    for( int speed = 0; speed <= 100; speed += 10 ) {
        std::string speedstring = std::to_string( speed ) + " " + velocity_units( VU_WIND );
        wind_speed_menu.addentry( count, true, MENU_AUTOASSIGN, speedstring );
        count += 1;
    }
    wind_speed_menu.query();
    if( wind_speed_menu.ret == 0 ) {
        weather.windspeed_override = std::nullopt;
        weather.set_nextweather( calendar::turn );
    } else if( wind_speed_menu.ret >= 0 && wind_speed_menu.ret < 12 ) {
        int selected_wind_speed = ( wind_speed_menu.ret - 1 ) * 10;
        weather.windspeed_override = selected_wind_speed;
        weather.set_nextweather( calendar::turn );
    }
}

//prints overmaps in provided bounds, saves to file, copies to clipboard
void print_overmaps()
{
    string_input_popup_imgui pop1( 50 );
    pop1.set_description( _( "Top-left point?" ) );
    std::optional<tripoint_abs_omt> p1 = pop1.query_coordinate();
    if( !!p1 ) {
        string_input_popup_imgui pop2( 50 );
        pop2.set_description( _( "Bottom-right point?" ) );
        std::optional<tripoint_abs_omt> p2 = pop2.query_coordinate();
        if( !!p2 ) {
            if( p1->z() != p2->z() ) {
                popup( _( "z-values must match!  (provided %d, %d)" ), p1->z(), p2->z() );
                return;
            }
            if( p1->x() > p2->x() || p1->y() > p2->y() ) {
                popup( _( "Second point was not bottom-left!" ) );
                return;
            }
            tripoint_abs_om p1_om = project_to<coords::om>( *p1 );
            tripoint_abs_om p2_om = project_to<coords::om>( *p2 );
            int p1_z = p1_om.z();
            point_rel_om diff = p2_om.xy() - p1_om.xy();

            std::vector<std::string> final_lines;
            oter_display_args oter_args( om_vision_level::full );
            const oter_display_options oter_opts( *p1, 100 );

            for( int row = 0; row <= diff.y(); row++ ) {
                std::vector<std::vector<std::string>> row_lines;
                for( int col = 0; col <= diff.x(); col++ ) {

                    const overmap *current_om = overmap_buffer.get_existing( point_abs_om( p1_om.x() + col,
                                                p1_om.y() + row ) );
                    std::vector<std::string> om_lines;
                    for( int j = 0; j < OMAPY; j++ ) {
                        std::string om_row;
                        for( int i = 0; i < OMAPX; i++ ) {
                            om_row += current_om != nullptr ?
                                      oter_symbol_and_color( current_om->global_base_point() + tripoint_rel_omt( i, j, p1_z ), oter_args,
                                                             oter_opts ).first
                                      //current_om->ter( tripoint_om_omt( i, j, p1_z ) )->get_symbol( om_vision_level::full )
                                      : " ";
                        }
                        om_lines.emplace_back( om_row );
                    }
                    row_lines.emplace_back( om_lines );
                }
                for( int r = 0; r < OMAPY; r++ ) {
                    std::string final_line;
                    for( const std::vector<std::string> &iter_om_lines : row_lines ) {
                        final_line += iter_om_lines[r];
                    }
                    final_lines.emplace_back( final_line );
                }
            }

            //build string
            std::string final_text;
            for( const std::string &line : final_lines ) {
                final_text += line + '\n';
            }
            //copy to clipboard
            ImGui::SetClipboardText( final_text.c_str() );
            popup( _( "Copied overmap in points %s, %s to clipboard!" ), p1_om.to_string_writable(),
                   p2_om.to_string_writable() );
        }
    }
}

void run_imgui_demo()
{
    imgui_demo_ui demo;
    demo.run();
}

void write_city_list()
{
    write_to_file( "cities.output", [&]( std::ostream & testfile ) {
        overmap &cur_om = g->get_cur_om();
        testfile << "name;size;pos_om;pos" << std::endl;
        for( const city &c : cur_om.cities ) {
            testfile << c.name << ";"
                     << c.size << ";"
                     << c.pos_om.to_string() << ";"
                     << c.pos.to_string()
                     << std::endl;
        }

    }, "city_list" );
    popup( string_format( _( "city list written to cities.output" ) ) );
}

void write_global_vars()
{
    write_to_file( "var_list.output", [&]( std::ostream & testfile ) {
        testfile << "Global" << std::endl;
        testfile << "|;key;value;" << std::endl;
        global_variables::impl_t &globals = get_globals().get_global_values();
        for( const auto &value : globals ) {
            testfile << "|;" << value.first << ";" << value.second.to_string() << ";" << std::endl;
        }

    }, "var_list" );

    popup( _( "Var list written to var_list.output" ) );
}


} // namespace debug_menu
