#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/npc/npc.h"

namespace debug_menu
{

std::string mission_status_string( mission::mission_status status )
{
    static const std::map<mission::mission_status, std::string> desc{ {
            { mission::mission_status::yet_to_start, translate_marker( "Yet to start" ) },
            { mission::mission_status::in_progress, translate_marker( "In progress" ) },
            { mission::mission_status::success, translate_marker( "Success" ) },
            { mission::mission_status::failure, translate_marker( "Failure" ) }
        }
    };

    const auto &iter = desc.find( status );
    if( iter != desc.end() ) {
        return _( iter->second );
    }

    return _( "Bugged" );
}

std::string mission_debug::describe( const mission &m )
{
    std::stringstream data;
    data << _( "Type:" ) << m.type->id.str();
    data << _( " Status:" ) << mission_status_string( m.status );
    data << _( " ID:" ) << m.uid;
    data << _( " NPC ID:" ) << m.npc_id;
    data << _( " Target:" ) << m.target.to_string();
    data << _( "Player ID:" ) << m.player_id;

    return data.str();
}

void add_header( uilist &mmenu, const std::string &str )
{
    if( !mmenu.entries.empty() ) {
        mmenu.addentry( -1, false, -1, "" );
    }
    uilist_entry header( -1, false, -1, str, c_yellow, c_yellow );
    header.force_color = true;
    mmenu.entries.push_back( header );
}

void mission_debug::edit( Character &who )
{
    if( &who == &get_avatar() ) {
        edit_player();
    } else if( who.is_npc() ) {
        edit_npc( dynamic_cast<npc &>( who ) );
    }
}

void mission_debug::edit_npc( npc &who )
{
    dialogue_chatbin &bin = who.chatbin;
    std::vector<mission *> all_missions;

    uilist mmenu;
    mmenu.text = _( "Select mission to edit" );

    add_header( mmenu, _( "Currently assigned missions:" ) );
    for( mission *m : bin.missions_assigned ) {
        mmenu.addentry( all_missions.size(), true, MENU_AUTOASSIGN, "%s", m->type->id.c_str() );
        all_missions.emplace_back( m );
    }

    add_header( mmenu, _( "Not assigned missions:" ) );
    for( mission *m : bin.missions ) {
        mmenu.addentry( all_missions.size(), true, MENU_AUTOASSIGN, "%s", m->type->id.c_str() );
        all_missions.emplace_back( m );
    }

    mmenu.query();
    if( mmenu.ret < 0 || mmenu.ret >= static_cast<int>( all_missions.size() ) ) {
        return;
    }

    edit_mission( *all_missions[mmenu.ret] );
}

void mission_debug::edit_player()
{
    std::vector<mission *> all_missions;

    uilist mmenu;
    mmenu.text = _( "Select mission to edit" );

    avatar &player_character = get_avatar();
    add_header( mmenu, _( "Active missions:" ) );
    for( mission *m : player_character.identity().active_missions ) {
        mmenu.addentry( all_missions.size(), true, MENU_AUTOASSIGN, "%s", m->type->id.c_str() );
        all_missions.emplace_back( m );
    }

    add_header( mmenu, _( "Completed missions:" ) );
    for( mission *m : player_character.identity().completed_missions ) {
        mmenu.addentry( all_missions.size(), true, MENU_AUTOASSIGN, "%s", m->type->id.c_str() );
        all_missions.emplace_back( m );
    }

    add_header( mmenu, _( "Failed missions:" ) );
    for( mission *m : player_character.identity().failed_missions ) {
        mmenu.addentry( all_missions.size(), true, MENU_AUTOASSIGN, "%s", m->type->id.c_str() );
        all_missions.emplace_back( m );
    }

    mmenu.query();
    if( mmenu.ret < 0 || mmenu.ret >= static_cast<int>( all_missions.size() ) ) {
        return;
    }

    edit_mission( *all_missions[mmenu.ret] );
}

bool remove_from_vec( std::vector<mission *> &vec, mission *m )
{
    auto iter = std::remove( vec.begin(), vec.end(), m );
    bool ret = iter != vec.end();
    vec.erase( iter, vec.end() );
    return ret;
}

void mission_debug::remove_mission( mission &m )
{
    avatar &player_character = get_avatar();
    if( remove_from_vec( player_character.identity().active_missions, &m ) ) {
        add_msg( _( "Removing from active_missions" ) );
    }
    if( remove_from_vec( player_character.identity().completed_missions, &m ) ) {
        add_msg( _( "Removing from completed_missions" ) );
    }
    if( remove_from_vec( player_character.identity().failed_missions, &m ) ) {
        add_msg( _( "Removing from failed_missions" ) );
    }

    if( player_character.identity().active_mission == &m ) {
        player_character.identity().active_mission = nullptr;
        add_msg( _( "Unsetting current objective" ) );
    }

    npc *giver = g->find_npc( m.npc_id );
    if( giver != nullptr ) {
        if( remove_from_vec( giver->chatbin.missions_assigned, &m ) ) {
            add_msg( _( "Removing from %s missions_assigned" ), giver->get_name() );
        }
        if( remove_from_vec( giver->chatbin.missions, &m ) ) {
            add_msg( _( "Removing from %s missions" ), giver->get_name() );
        }
    }
}

void mission_debug::edit_mission( mission &m )
{
    uilist mmenu;
    mmenu.text = describe( m );

    enum {
        M_FAIL, M_SUCCEED, M_REMOVE
    };

    mmenu.addentry( M_FAIL, true, 'f', "%s", _( "Fail mission" ) );
    mmenu.addentry( M_SUCCEED, true, 'c', "%s", _( "Mark as complete" ) );
    mmenu.addentry( M_REMOVE, true, 'r', "%s", _( "Remove mission without proper cleanup" ) );

    mmenu.query();
    switch( mmenu.ret ) {
        case M_FAIL:
            m.fail();
            break;
        case M_SUCCEED:
            m.status = mission::mission_status::success;
            break;
        case M_REMOVE:
            remove_mission( m );
            break;
    }
}

void draw_benchmark( int max_difference )
{
    // call the draw procedure as many times as possible in max_difference milliseconds
    std::chrono::steady_clock::time_point start_tick = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point end_tick = std::chrono::steady_clock::now();
    int64_t difference = 0;
    int draw_counter = 0;

    static_popup popup;
    popup.on_top( true ).message( "%s", _( "Benchmark in progress…" ) );

    while( true ) {
        end_tick = std::chrono::steady_clock::now();
        difference = std::chrono::duration_cast<std::chrono::milliseconds>( end_tick - start_tick ).count();
        if( difference >= max_difference ) {
            break;
        }
        g->invalidate_main_ui_adaptor();
        inp_mngr.pump_events();
        ui_manager::redraw_invalidated();
        refresh_display();
        draw_counter++;
    }

    DebugLog( D_INFO, DC_ALL ) << "Draw benchmark:\n" <<
                               "\n| USE_TILES |  RENDERER | FRAMEBUFFER_ACCEL | USE_COLOR_MODULATED_TEXTURES | FPS |" <<
                               "\n|:---:|:---:|:---:|:---:|:---:|\n| " <<
                               get_option<bool>( "USE_TILES" ) << " | " <<
#if !defined(__ANDROID__)
                               get_option<std::string>( "RENDERER" ) << " | " <<
#else
                               get_option<bool>( "SOFTWARE_RENDERING" ) << " | " <<
#endif
                               get_option<bool>( "FRAMEBUFFER_ACCEL" ) << " | " <<
                               get_option<bool>( "USE_COLOR_MODULATED_TEXTURES" ) << " | " <<
                               static_cast<int>( 1000.0 * draw_counter / static_cast<double>( difference ) ) << " |\n";

    add_msg( m_info, _( "Drew %d times in %.3f seconds.  (%.3f fps average)" ), draw_counter,
             difference / 1000.0, 1000.0 * draw_counter / static_cast<double>( difference ) );
}

#if defined(TILES)
// draws the self-test cases through tint.frag into an offscreen target, reads it
// back once, and logs one line per check plus a summary
void run_shader_tint_self_test()
{
    namespace st = shader_tint_self_test;
    cata_shader::variant_pass *vp = get_shared_variant_pass();
    if( renderer_should_abort_frame() || !vp ||
        vp->ensure_probed() != cata_shader::probe_state::available ) {
        add_msg( m_bad, _( "Shader tint self-test: the shader path is unavailable." ) );
        return;
    }
    const SDL_Renderer_Ptr &renderer = get_sdl_renderer();
    const SDL_Surface_Ptr surface = create_surface_32( st::source_width, st::source_height );
    if( !surface ) {
        add_msg( m_bad, _( "Shader tint self-test did not run.  Details are in debug.log." ) );
        DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: not run: no source surface";
        return;
    }
    for( int y = 0; y < st::source_height; ++y ) {
        for( int x = 0; x < st::source_width; ++x ) {
            const int index = y * st::source_width + x;
            const st::rgba &c = st::source_texels()[static_cast<size_t>( index )];
            const SDL_Rect texel = { x, y, 1, 1 };
            FillRect( surface, &texel, MapRGBA( surface, c.r, c.g, c.b, c.a ) );
        }
    }
    const SDL_Texture_Ptr source = CreateTextureFromSurface( renderer, surface );
    const SDL_Texture_Ptr target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA32,
                                   SDL_TEXTUREACCESS_TARGET, st::target_size, st::target_size );
    if( !source || !target ) {
        add_msg( m_bad, _( "Shader tint self-test did not run.  Details are in debug.log." ) );
        DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: not run: no source or target texture";
        return;
    }
    // expectation assumes nearest sampling and a straight-alpha blend
    SetTextureScaleQuality( source, "nearest" );
    SetTextureBlendMode( source, SDL_BLENDMODE_BLEND );

    std::vector<uint8_t> bytes( static_cast<size_t>( st::target_size * st::target_size * 4 ) );
    std::string failure;
    {
        scoped_render_target scope( renderer, target.get(), vp );
        if( !scope.is_valid() ) {
            add_msg( m_bad, _( "Shader tint self-test did not run.  Details are in debug.log." ) );
            DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: not run: target bind refused";
            return;
        }
        const st::rgba clear = st::clear_color();
        SetRenderDrawColor( renderer, clear.r, clear.g, clear.b, clear.a );
        RenderClear( renderer );
        for( const st::draw_case &c : st::draw_cases() ) {
            const cata_shader::variant_pass::begin_result br =
                vp->try_begin( cata_shader::variant_kind::NORMAL, true );
            if( br != cata_shader::variant_pass::begin_result::bound ) {
                if( br == cata_shader::variant_pass::begin_result::abort_frame ) {
                    display_buffer_scope_signal_recovery_required();
                }
                failure = "tint.frag did not bind";
                break;
            }
            SetTextureColorMod( source, c.mod.r, c.mod.g, c.mod.b );
            SetTextureAlphaMod( source, c.mod.a );
            const SDL_Rect dst = { c.dst.x, c.dst.y, st::source_width, st::source_height };
            const double angle = c.xform == st::transform::rotate_90 ? 90.0 : 0.0;
            const CataFlipMode flip = c.xform == st::transform::flip_horizontal
                                      ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
            RenderCopyEx( renderer, source.get(), nullptr, &dst, angle, nullptr, flip );
        }
        const SDL_Rect whole = { 0, 0, st::target_size, st::target_size };
        if( failure.empty() && !RenderReadPixels( renderer, &whole, SDL_PIXELFORMAT_RGBA32,
                bytes.data(), st::target_size * 4 ) ) {
            failure = "readback failed";
        }
        if( !scope.restore() && failure.empty() ) {
            failure = "display target restore failed";
        }
    }
    if( !failure.empty() ) {
        add_msg( m_bad, _( "Shader tint self-test did not run.  Details are in debug.log." ) );
        DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: not run: " << failure;
        return;
    }

    std::vector<st::rgba> pixels( static_cast<size_t>( st::target_size * st::target_size ) );
    for( size_t i = 0; i < pixels.size(); ++i ) {
        pixels[i] = { bytes[i * 4], bytes[i * 4 + 1], bytes[i * 4 + 2], bytes[i * 4 + 3] };
    }
    const std::array<std::optional<st::mismatch>, st::check_count> results =
        st::compare_readback( pixels );
    size_t passed = 0;
    for( size_t i = 0; i < results.size(); ++i ) {
        const std::string check = i == st::background_index ? std::string( "background" ) :
                                  std::string( "case " ) + st::draw_cases()[i].name;
        if( !results[i] ) {
            ++passed;
            DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: " << check << " PASS";
            continue;
        }
        const st::mismatch &m = *results[i];
        DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: " << check << " FAIL at "
                                   << m.px.to_string() << " expected " << st::rgb_string( m.expected )
                                   << " actual " << st::rgb_string( m.actual );
    }
    DebugLog( D_INFO, DC_ALL ) << "shader tint self-test: " << passed << "/" << results.size()
                               << " checks passed, gpu_backend=" << GetGPUBackendName( renderer );
    add_msg( passed == results.size() ? m_good : m_bad,
             _( "Shader tint self-test: %1$d of %2$d checks passed.  Details are in debug.log." ),
             static_cast<int>( passed ), static_cast<int>( results.size() ) );
}
#endif

void debug_menu_game_state()
{
    avatar &player_character = get_avatar();
    map &here = get_map();
    tripoint_abs_sm abs_sub = here.get_abs_sub();
    const tripoint_bub_ms pos = player_character.pos_bub( here );

    popup( ccb::domains::character::total_daily_calories_string( player_character ) );

    std::string s = _( "Location %d:%d in %d:%d, %s\n" );
    s += _( "Current turn: %d.\n" );
    s += n_gettext( "%d creature exists.\n", "%d creatures exist.\n", g->num_creatures() );

    std::unordered_map<std::string, int> creature_counts;
    for( Creature &critter : g->all_creatures() ) {
        std::string this_name = critter.get_name();
        creature_counts[this_name]++;
    }

    if( !creature_counts.empty() ) {
        std::vector<std::pair<std::string, int>> creature_names_sorted;
        creature_names_sorted.reserve( creature_counts.size() );
        for( const std::pair<const std::string, int> &it : creature_counts ) {
            creature_names_sorted.emplace_back( it );
        }

        std::stable_sort( creature_names_sorted.begin(), creature_names_sorted.end(),
        []( const auto & a, const auto & b ) {
            return a.second > b.second;
        } );

        s += _( "\nSpecific creature type list:\n" );
        for( const std::pair<std::string, int> &crit_name : creature_names_sorted ) {
            s += string_format( "%i %s\n", crit_name.second, crit_name.first );
        }
    }

    popup_top(
        s.c_str(),
        pos.x(), pos.y(), abs_sub.x(), abs_sub.y(),
        overmap_buffer.ter( player_character.pos_abs_omt() )->get_name( om_vision_level::full ),
        to_turns<int>( calendar::turn - calendar::turn_zero ),
        g->num_creatures() );
    for( const npc &guy : g->all_npcs() ) {
        tripoint_abs_sm t = guy.pos_abs_sm();
        const tripoint_bub_ms guy_pos = guy.pos_bub( here );

        add_msg( m_info, _( "%s: map ( %d:%d ) pos ( %d:%d )" ), guy.get_name(), t.x(),
                 t.y(), guy_pos.x(), guy_pos.y() );
    }

    add_msg( m_info, _( "(you: %d:%d)" ), pos.x(), pos.y() );
    std::string stom =
        _( "Stomach Contents: %d mL / %d mL kcal: %d, Water: %d mL" );
    add_msg( m_info, stom.c_str(),
             units::to_milliliter( player_character.metabolism().stomach.contains() ),
             units::to_milliliter( player_character.metabolism().stomach.capacity( player_character ) ),
             player_character.metabolism().stomach.get_calories(),
             units::to_milliliter( player_character.metabolism().stomach.get_water() ),
             player_character.get_hunger() );
    stom = _( "Guts Contents: %d mL / %d mL kcal: %d, Water: %d mL\nHunger: %d, Thirst: %d, kcal: %d / %d" );
    add_msg( m_info, stom.c_str(),
             units::to_milliliter( player_character.metabolism().guts.contains() ),
             units::to_milliliter( player_character.metabolism().guts.capacity( player_character ) ),
             player_character.metabolism().guts.get_calories(),
             units::to_milliliter( player_character.metabolism().guts.get_water() ),
             player_character.get_hunger(), player_character.get_thirst(), player_character.get_stored_kcal(),
             player_character.get_healthy_kcal() );
    add_msg( m_info, _( "Body Mass Index: %.0f\nBasal Metabolic Rate: %i" ),
             ccb::domains::character::get_bmi( player_character ),
             ccb::domains::character::get_bmr( player_character ) );
    add_msg( m_info, _( "Player activity level: %s" ),
             ccb::domains::character::activity_level_str( player_character ) );
    add_msg( m_info, _( "Is debugger active: %s" ), isDebuggerActive() ? _( "Yes" ) : _( "No" ) );
    g->invalidate_main_ui_adaptor();
    g->disp_NPCs();
}

static void give_spawned_vehicle_key( map &here, vehicle &veh, Character &who )
{
    if( veh.is_appliance() || veh.magic ||
        ( !veh.has_part( "LOCKABLE_DOOR" ) && !veh.has_part( "SECURITY" ) && !veh.has_electronic_lock ) ) {
        return;
    }
    veh.has_electronic_lock = true;
    veh.assign_electronic_key_id();
    veh.key_spawn_pending = false;
    item key( itype_id( "car_key_fob" ), calendar::now( here.world() ) );
    key.set_var( "vehicle_lock_id", std::to_string( veh.lock_key_id ) );
    key.set_var( "vehicle_key_name", veh.name );
    who.i_add( key );
    who.add_msg_if_player( m_good, _( "A paired %s for the %s is added to your inventory." ),
                           key.tname(), veh.name );
}

static void board_spawned_vehicle( map &here, vehicle &veh, const tripoint_bub_ms &dest,
                                   Character &who )
{
    ccb::domains::vehicles::interaction::unlock( veh );
    give_spawned_vehicle_key( here, veh, who );
    if( here.veh_at( dest ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here, dest, &who );
        return;
    }
    int board_part = -1;
    for( const vpart_reference &vp : veh.get_avail_parts( "CONTROLS" ) ) {
        const int idx = veh.part_with_feature( vp.mount_pos3(), VPFLAG_BOARDABLE, true );
        if( idx >= 0 ) {
            board_part = idx;
            break;
        }
    }
    if( board_part < 0 ) {
        for( const vpart_reference &vp : veh.get_avail_parts( "BOARDABLE" ) ) {
            board_part = vp.part_index();
            break;
        }
    }
    if( board_part >= 0 ) {
        ccb::domains::maps::board_vehicle_part( here, veh, board_part, &who );
    }
}

void debug_menu_spawn_vehicle()
{
    avatar &player_character = get_avatar();
    map &here = get_map();
    if( here.veh_at( player_character.pos_bub() ) ) {
        dbg( D_ERROR ) << "game:load: There's already vehicle here";
        debugmsg( "There's already vehicle here" );
        return;
    }
    // Vector of name, id so that we can sort by name
    std::vector<std::pair<std::string, vproto_id>> veh_strings;
    for( const vehicle_prototype &proto : vehicles::get_all_prototypes() ) {
        if( !proto.parts.empty() ) {
            veh_strings.emplace_back( proto.name.translated(), proto.id );
        }
    }
    std::sort( veh_strings.begin(), veh_strings.end(), localized_compare );
    uilist veh_menu;
    veh_menu.text = _( "Choose vehicle to spawn" );
    int menu_ind = 0;
    for( auto &elem : veh_strings ) {
        //~ Menu entry in vehicle wish menu: 1st string: displayed name, 2nd string: internal name of vehicle
        veh_menu.addentry( menu_ind, true, MENU_AUTOASSIGN, _( "%1$s (%2$s)" ),
                           elem.first, elem.second.c_str() );
        ++menu_ind;
    }
    veh_menu.query();
    if( veh_menu.ret >= 0 && veh_menu.ret < static_cast<int>( veh_strings.size() ) ) {
        // Didn't cancel
        const vproto_id &selected_opt = veh_strings[veh_menu.ret].second;
        tripoint_bub_ms dest = player_character.pos_bub();
        uilist veh_cond_menu;
        veh_cond_menu.text = _( "Vehicle condition" );
        veh_cond_menu.addentry( 3, true, MENU_AUTOASSIGN, _( "Undamaged" ) );
        veh_cond_menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Light damage" ) );
        veh_cond_menu.addentry( 2, true, MENU_AUTOASSIGN, _( "Disabled (tires or engine)" ) );
        veh_cond_menu.query();

        if( veh_cond_menu.ret >= 0 && veh_cond_menu.ret < 4 ) {
            int angle = -90;
            if( query_int( angle, true,
                           _( "Direction in degrees? (0=East, 90=South, 180=West, -90=North)" ) ) ) {
                vehicle *veh = here.add_vehicle(
                                   selected_opt, dest, units::from_degrees( angle ), 100,
                                   static_cast<veh_spawn_status>( veh_cond_menu.ret - 1 ), true,
                                   true );
                if( veh != nullptr ) {
                    board_spawned_vehicle( here, *veh, dest, player_character );
                }
            }
        }
    }
}

void display_talk_topic()
{
    const map &here = get_map();

    avatar &a = get_avatar();
    int menu_ind = 0;
    uilist npc_menu;
    npc_menu.text = _( "Choose NPC to hold topic:" );
    std::vector<npc *> visible_npcs = g->get_npcs_if( [&]( const npc & n ) {
        return a.sees( here, n );
    } );
    int npc_count = static_cast<int>( visible_npcs.size() );
    if( npc_count > 0 ) {
        for( npc *n : visible_npcs ) {
            npc_menu.addentry( menu_ind, true, MENU_AUTOASSIGN, n->disp_name() );
            menu_ind++;
        }
        npc_menu.query();
        if( npc_menu.ret >= 0 && npc_menu.ret < npc_count ) {
            npc *selected_npc = visible_npcs[npc_menu.ret];
            std::vector<std::string> dialogue_ids = get_all_talk_topic_ids();
            std::sort( dialogue_ids.begin(), dialogue_ids.end(), localized_compare );
            uilist talk_topic_menu;
            talk_topic_menu.text = _( "Choose talk topic to display:" );
            menu_ind = 0;
            for( auto &elem : dialogue_ids ) {
                talk_topic_menu.addentry( menu_ind, true, MENU_AUTOASSIGN, elem );
                ++menu_ind;
            }
            talk_topic_menu.query();
            if( talk_topic_menu.ret >= 0 && talk_topic_menu.ret < static_cast<int>( dialogue_ids.size() ) ) {
                const std::string &selected_topic = dialogue_ids[talk_topic_menu.ret];
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    ccb::domains::character::talk_to( a, get_talker_for( selected_npc ), false, false, false,
                                                      selected_topic );
                } );
            }
        }
    } else {
        add_msg( m_bad, _( "You need an NPC to add a talk topic to." ) );
    }
}

void debug_menu_force_temperature()
{
    uilist tempmenu;
    std::optional<units::temperature> &forced_temp = get_weather().forced_temperature;

    tempmenu.addentry( 0, forced_temp.has_value(), MENU_AUTOASSIGN, _( "Reset" ) );
    tempmenu.addentry( 1, true, MENU_AUTOASSIGN, _( "Set" ) );
    tempmenu.query();
    if( tempmenu.ret == 0 ) {
        forced_temp.reset();
    } else {
        auto ask = []( const std::string & unit, std::optional<float> current ) {
            int ret = !!current ? static_cast<int>( std::round( *current ) ) :
                      static_cast<int>( std::round( get_weather().temperature.value() ) );
            return query_int( ret, !!current, _( "Set temperature to?  [%s]" ), unit ) ?
                   std::optional<float>( static_cast<float>( ret ) ) : current;
        };

        std::optional<float> current;
        std::string option = get_option<std::string>( "USE_CELSIUS" );

        if( option == "celsius" ) {
            if( forced_temp ) {
                current = units::to_celsius( *forced_temp );
            }
            std::optional<float> ret = ask( "C", current );
            if( ret ) {
                forced_temp = units::from_celsius( *ret );
            }
        } else if( option == "kelvin" ) {
            if( forced_temp ) {
                current = units::to_kelvin( *forced_temp );
            }
            std::optional<float> ret = ask( "K", current );
            if( ret ) {
                forced_temp = units::from_kelvin( *ret );
            }
        } else {
            if( forced_temp ) {
                current = units::to_fahrenheit( *forced_temp );
            }
            std::optional<float> ret = ask( "F", current );
            if( ret ) {
                forced_temp = units::from_fahrenheit( *ret );
            }
        }
    }
}

npc *select_follower_to_export()
{
    std::vector<npc *> followers;
    uilist charmenu;
    int charnum = 0;
    for( const character_id &elem : g->get_follower_list() ) {
        shared_ptr_fast<npc> follower = overmap_buffer.find_npc( elem );
        if( follower ) {
            followers.emplace_back( follower.get() );
            charmenu.addentry( charnum++, true, MENU_AUTOASSIGN, follower->get_name() );
        }
    }
    if( followers.empty() ) {
        popup( _( "There's no one to export!" ) );
        return nullptr;
    }
    charmenu.query();
    if( charmenu.ret < 0 || static_cast<size_t>( charmenu.ret ) >= followers.size() ) {
        return nullptr;
    }
    return followers[charmenu.ret];
}

cata_path prepare_export_dir_and_find_unused_name( const std::string &character_name )
{
    cata_path export_dir{ cata_path::root_path::user,  "export_dir" };
    assure_dir_exist( export_dir );
    cata_path ret = export_dir / ( character_name + ".npc" );
    int try_next = 1;
    while( file_exist( ret ) ) {
        ret = export_dir / ( character_name + " " + std::to_string( try_next ) + ".npc" );
        try_next++;
    }
    return ret;
}


} // namespace debug_menu
