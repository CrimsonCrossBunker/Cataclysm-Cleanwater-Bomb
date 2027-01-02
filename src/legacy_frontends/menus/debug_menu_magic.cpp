#include "legacy_frontends/menus/debug_menu_internal.h"
#include "domains/creatures/monster.h"

namespace debug_menu
{

namespace
{

using spell_tuple = std::tuple<spell_type, int, std::string>;

void build_spell_effect_strings( const spell &spl, Character &chrc,
                                 std::string &damage_string, std::string &aoe_string )
{
    const int damage = spl.damage( chrc );
    const std::string spl_eff = spl.effect();
    if( spl_eff == "attack" ) {
        if( damage > 0 ) {
            std::string dot_string;
            if( spl.damage_dot( chrc ) ) {
                //~ amount of damage per second, abbreviated
                dot_string = string_format( _( ", %1$.2f/sec" ), spl.damage_dot( chrc ) );
            }
            damage_string = colorize( string_format( _( "Damage: %1$s %2$s%3$s" ),
                                      spl.damage_string( chrc ), spl.damage_type_string(), dot_string ),
                                      spl.damage_type_color() );
        } else if( damage < 0 ) {
            damage_string = string_format( _( "Healing: %1$s" ),
                                           colorize( spl.damage_string( chrc ), c_light_green ) );
        }
        if( spl.aoe( chrc ) > 0 ) {
            std::string aoe_string_temp = _( "Spell Radius" );
            std::string degree_string;
            if( spl.shape() == spell_shape::cone ) {
                aoe_string_temp = _( "Cone Arc" );
                degree_string = _( "degrees" );
            } else if( spl.shape() == spell_shape::line ) {
                aoe_string_temp = _( "Line Width" );
            }
            aoe_string = string_format( _( "%1$s: %2$d %3$s" ), aoe_string_temp, spl.aoe( chrc ),
                                        degree_string );
        }
        return;
    }
    if( spl_eff == "teleport_random" && spl.aoe( chrc ) > 0 ) {
        aoe_string = string_format( _( "Variance: %1$d" ), spl.aoe( chrc ) );
        return;
    }
    if( spl_eff == "spawn_item" ) {
        damage_string = spl.has_flag( spell_flag::SPAWN_GROUP ) ?
                        string_format( _( "Spawn item group %1$s %2$d times" ), spl.effect_data(),
                                       spl.damage( chrc ) ) :
                        string_format( _( "Spawn %1$d %2$s" ), spl.damage( chrc ),
                                       item::nname( itype_id( spl.effect_data() ), spl.damage( chrc ) ) );
        return;
    }
    if( spl_eff == "summon" ) {
        std::string monster_name = "FIXME";
        if( spl.has_flag( spell_flag::SPAWN_GROUP ) ) {
            if( MonsterGroupManager::isValidMonsterGroup( mongroup_id( spl.effect_data() ) ) ) {
                monster_name = string_format( _( "from %1$s" ), spl.effect_data() );
            } else {
                debugmsg( "Unknown monster group: %s", spl.effect_data() );
            }
        } else {
            monster_name = monster( mtype_id( spl.effect_data() ) ).get_name();
        }
        damage_string = string_format( _( "Summon: %1$d %2$s" ), spl.damage( chrc ), monster_name );
        aoe_string = string_format( _( "Spell Radius: %1$d" ), spl.aoe( chrc ) );
        return;
    }
    if( spl_eff == "targeted_polymorph" ) {
        std::string monster_name = spl.effect_data();
        if( spl.has_flag( spell_flag::POLYMORPH_GROUP ) ) {
            if( MonsterGroupManager::isValidMonsterGroup( mongroup_id( spl.effect_data() ) ) ) {
                monster_name = _( "random creature" );
            } else {
                debugmsg( "Unknown monster group: %s", spl.effect_data() );
            }
        } else if( monster_name.empty() ) {
            monster_name = _( "random creature" );
        } else {
            monster_name = mtype_id( spl.effect_data() )->nname();
        }
        damage_string = string_format( _( "Targets under: %1$dhp become a %2$s" ), spl.damage( chrc ),
                                       monster_name );
        return;
    }
    if( spl_eff == "ter_transform" ) {
        aoe_string = string_format( "Spell Radius: %1$s", spl.aoe_string( chrc ) );
        return;
    }
    if( spl_eff == "banishment" ) {
        damage_string = string_format( _( "Damage: %1$s %2$s" ), spl.damage_string( chrc ),
                                       spl.damage_type_string() );
        if( spl.aoe( chrc ) > 0 ) {
            aoe_string = string_format( _( "Spell Radius: %1$d" ), spl.aoe( chrc ) );
        }
    }
}

struct spell_win_info {
    catacurses::window window;
    border_helper::border_info *border = nullptr;
    int width = 0;
    point start;
};

int sync_debug_spells_cache( Character &character, std::vector<spell_tuple> &spells_all,
                             std::vector<spell_tuple *> &spells_relative )
{
    static character_id last_char_id = character.getID();
    const size_t spells_all_size = spell_type::get_all().size();

    bool rebuild_string_cache = false;
    if( spells_all.size() != spells_all_size || last_char_id != character.getID() ) {
        rebuild_string_cache = true;
        last_char_id = character.getID();
        spells_all.clear();
    }

    int spname_len = 0;
    for( size_t i = 0; i < spells_all_size; ++i ) {
        if( rebuild_string_cache ) {
            spells_all.emplace_back( spell_type{}, -1, std::string{} );
            std::get<2>( spells_all[i] ).clear();
        }
        if( std::get<0>( spells_all[i] ).id != spell_type::get_all()[i].id ) {
            std::get<0>( spells_all[i] ) = spell_type::get_all()[i];
            std::get<1>( spells_all[i] ) = -1;
            std::get<2>( spells_all[i] ).clear();
        }
        spells_relative[i] = &spells_all[i];
        spname_len = std::max( spname_len, utf8_width( std::get<0>( spells_all[i] ).name.translated() ) );
    }

    for( const spell *sp : character.progression().magic->get_spells() ) {
        auto iterator = std::find_if( spells_all.begin(),
        spells_all.end(), [&sp]( spell_tuple & spt ) -> bool {
            return std::get<0>( spt ).id == sp->id();
        } );
        std::get<1>( spells_all[iterator - spells_all.begin()] ) = sp->get_level( character.world() );
        std::get<2>( spells_all[iterator - spells_all.begin()] ).clear();
    }
    return spname_len + 2;
}

void set_debug_spell_level( Character &character, const spell_type &splt, int spell_level )
{
    if( spell_level == -1 ) {
        character.progression().magic->get_spellbook().erase( splt.id );
        return;
    }
    if( !character.progression().magic->knows_spell( splt.id ) ) {
        spell spl( splt.id );
        character.progression().magic->get_spellbook().emplace( splt.id, spl );
    }
    // storing the spell to be used instead of getting it twice somehow breaks the debug functionality.
    const int set_to_exp = character.progression().magic->get_spell( splt.id ).exp_for_level(
                               spell_level, character.world() );
    character.progression().magic->get_spell( splt.id ).set_exp( set_to_exp );
}

void draw_debug_spells_windows( Character &character, border_helper &borders,
                                spell_win_info &w_name,
                                spell_win_info &w_level, spell_win_info &w_descborder,
                                spell_win_info &w_desc, scrollbar &scrllbr,
                                const input_context &ctxt, const std::string &filterstring,
                                const std::vector<spell_tuple *> &spells_relative,
                                int spell_selected, int &spells_start )
{
    werase( w_name.window );
    werase( w_level.window );
    werase( w_descborder.window );
    werase( w_desc.window );

    borders.draw_border( w_name.window, c_magenta );
    borders.draw_border( w_level.window, c_magenta );
    borders.draw_border( w_descborder.window, c_magenta );

    center_print( w_name.window, 0, c_magenta, _( "<<color_white>Spell Name</color>>" ) );
    center_print( w_level.window, 0, c_magenta, _( "<<color_white>Level</color>>" ) );
    center_print( w_descborder.window, 0, c_magenta, _( "<<color_white>Description</color>>" ) );

    nc_color magenta = c_magenta;
    const std::string help_keybindings = string_format(
            _( "<<color_white>[<color_yellow>%1$s</color>] Keybindings</color>>" ),
            ctxt.get_desc( "HELP_KEYBINDINGS" ) );
    print_colored_text( w_descborder.window,
                        point( w_descborder.width - help_keybindings.length() + 42, TERMY - 1 ),
                        magenta, magenta, help_keybindings );

    const std::string help_filter = filterstring.empty() ?
                                    string_format( _( "<<color_white>[<color_yellow>%1$s</color>] Filter</color>>" ),
                                            ctxt.get_desc( "FILTER" ) ) :
                                    string_format( "<<color_white>%s</color>>", filterstring );
    print_colored_text( w_name.window, point( 1, TERMY - 1 ),
                        magenta, magenta, help_filter );

    const int relative_size = spells_relative.size();
    scrllbr.content_size( relative_size );
    scrllbr.viewport_pos( spell_selected );
    scrllbr.apply( w_name.window );

    calcStartPos( spells_start, spell_selected, TERMY - 2, relative_size );

    int line_number = 1;
    dialogue d( get_talker_for( character ), nullptr );
    for( int i = spells_start; i < relative_size; ++i ) {
        if( line_number == TERMY - 1 ) {
            break;
        }
        const spell_type &splt = std::get<0>( *spells_relative[i] );
        const int &spell_level = std::get<1>( *spells_relative[i] );
        nc_color spell_color = spell_level > -1 ? c_green : c_light_gray;
        spell_color = i == spell_selected ? hilite( spell_color ) : spell_color;
        mvwprintz( w_name.window, point( 2, line_number ),
                   spell_color, splt.name.translated() );
        mvwprintz( w_level.window, point( 1, line_number++ ), spell_color,
                   _( "%1$3d /%2$3d" ), spell_level, static_cast<int>( splt.max_level.evaluate( d ) ) );
    }

    nc_color gray = c_light_gray;
    print_colored_text( w_desc.window, point::zero, gray, gray,
                        std::get<2>( *spells_relative[spell_selected] ) );

    wnoutrefresh( w_name.window );
    wnoutrefresh( w_level.window );
    wnoutrefresh( w_descborder.window );
    wnoutrefresh( w_desc.window );
}

int select_spell_middle_or_id( const spell_id &spellid,
                               const std::vector<spell_tuple *> &spells_relative )
{
    if( spellid.is_empty() ) {
        return 0;
    }
    const size_t spells_relative_size = spells_relative.size();
    int spell_selected = std::min( ( TERMY - 2 ) / 2, static_cast<int>( spells_relative_size ) / 2 );
    for( size_t i = 0; i < spells_relative_size; ++i ) {
        if( std::get<0>( *spells_relative[i] ).id == spellid ) {
            return static_cast<int>( i );
        }
    }
    return spell_selected;
}

void filter_debug_spells( std::vector<spell_tuple> &spells_all,
                          std::vector<spell_tuple *> &spells_relative,
                          const std::string &filterstring, int &spell_selected )
{
    const spell_id spellid = std::get<0>( *spells_relative[spell_selected] ).id;
    spells_relative.clear();
    if( filterstring.empty() ) {
        for( spell_tuple &spt : spells_all ) {
            spells_relative.emplace_back( &spt );
        }
    } else {
        for( spell_tuple &spt : spells_all ) {
            const spell_type &spl = std::get<0>( spt );
            if( lcmatch( spl.name.translated(), filterstring ) ||
                lcmatch( spl.id.str(), filterstring ) ) {
                spells_relative.emplace_back( &spt );
            }
        }
        if( spells_relative.empty() ) {
            for( spell_tuple &spt : spells_all ) {
                spells_relative.emplace_back( &spt );
            }
            popup( _( "Nothing found." ) );
        }
    }
    spell_selected = select_spell_middle_or_id( spellid, spells_relative );
}

void toggle_all_debug_spells( int level, Character &character,
                              std::vector<spell_tuple *> &spells_relative )
{
    dialogue d( get_talker_for( character ), nullptr );
    for( spell_tuple *spt : spells_relative ) {
        std::get<1>( *spt ) = level > -2 ? level : std::get<0>( *spt ).max_level.evaluate( d );
        set_debug_spell_level( character, std::get<0>( *spt ), std::get<1>( *spt ) );
        std::get<2>( *spt ).clear();
    }
}

void toggle_only_learned_spells( std::vector<spell_tuple> &spells_all,
                                 std::vector<spell_tuple *> &spells_relative,
                                 bool &showing_only_learned, int &spell_selected )
{
    showing_only_learned = !showing_only_learned;
    const spell_id spellid = std::get<0>( *spells_relative[spell_selected] ).id;
    spells_relative.clear();
    if( showing_only_learned ) {
        for( spell_tuple &spt : spells_all ) {
            if( std::get<1>( spt ) > -1 ) {
                spells_relative.emplace_back( &spt );
            }
        }
        if( spells_relative.empty() ) {
            popup( _( "Nothing found." ) );
            showing_only_learned = false;
        }
    }
    if( !showing_only_learned ) {
        for( spell_tuple &spt : spells_all ) {
            spells_relative.emplace_back( &spt );
        }
    }
    spell_selected = select_spell_middle_or_id( spellid, spells_relative );
}

bool handle_debug_spells_action( const std::string &action, Character &character,
                                 std::vector<spell_tuple> &spells_all,
                                 std::vector<spell_tuple *> &spells_relative,
                                 std::string &filterstring, int &spell_selected,
                                 int &toggle_spells_state, bool &showing_only_learned,
                                 bool &force_update_description, dialogue &d )
{
    if( action == "FILTER" ) {
        string_input_popup_imgui filter_popup( 45, filterstring );
        filter_popup.set_label( _( "Filter:" ) );
        filter_popup.set_description( _( "Filter by spell name or id" ) );
        filterstring = filter_popup.query();
        showing_only_learned = false;
        filter_debug_spells( spells_all, spells_relative, filterstring, spell_selected );
        return true;
    }
    if( action == "RESET_FILTER" ) {
        showing_only_learned = false;
        filterstring.clear();
        filter_debug_spells( spells_all, spells_relative, filterstring, spell_selected );
        return true;
    }
    if( navigate_ui_list( action, spell_selected, 10, spells_relative.size(), true ) ) {
        return true;
    }
    if( action == "LEFT" || action == "RIGHT" || action == "CONFIRM" || action == "UNLEARN_SPELL" ) {
        int &spell_level = std::get<1>( *spells_relative[spell_selected] );
        const int max_lv = static_cast<int>( std::get<0>
                                             ( *spells_relative[spell_selected] ).max_level.evaluate( d ) );
        if( action == "LEFT" ) {
            spell_level = std::max( -1, spell_level - 1 );
        } else if( action == "RIGHT" ) {
            spell_level = std::min( spell_level + 1, max_lv );
        } else if( action == "CONFIRM" ) {
            query_int( spell_level, true, _( "Set spell level to?" ) );
            spell_level = clamp( spell_level, -1, max_lv );
        } else {
            spell_level = -1;
        }
        set_debug_spell_level( character, std::get<0>( *spells_relative[spell_selected] ), spell_level );
        force_update_description = true;
        return true;
    }
    if( action == "TOGGLE_ALL_SPELL" ) {
        const int levels[3] = { -1, 0, -2 };
        const int target_lv = levels[toggle_spells_state];
        toggle_spells_state = ( toggle_spells_state + 1 ) % 3;
        toggle_all_debug_spells( target_lv, character, spells_relative );
        return true;
    }
    if( action == "SHOW_ONLY_LEARNED" ) {
        toggle_only_learned_spells( spells_all, spells_relative, showing_only_learned, spell_selected );
        return true;
    }
    return false;
}

} // namespace

void spell_description(
    std::tuple<spell_type, int, std::string> &spl_data, int width, Character &chrc )
{
    std::ostringstream description;

    const int spl_level = std::get<1>( spl_data );
    spell spl( std::get<0>( spl_data ).id );
    spl.set_level( chrc, spl_level );

    nc_color gray = c_light_gray;
    nc_color yellow = c_yellow;

    // # spell_id
    description << colorize( string_format( "# %s", spl.id().str() ), c_cyan ) << '\n';

    // Name: spell name
    description << string_format( _( "Name: %1$s" ), colorize( spl.name(), c_white ) ) << '\n';

    // Class: Spell Class
    description << string_format( _( "Class: %1$s" ), colorize( spl.spell_class() == trait_NONE ?
                                  _( "Classless" ) : chrc.mutation_name( spl.spell_class() ),
                                  yellow ) ) << "\n";

    // Spell description
    description << spl.description() << '\n';

    // Spell Casting flags
    description << spl.enumerate_spell_data( chrc ) << '\n';

    // Spell Level: 0 / 0 (MAX)
    description << string_format(
                    //~ %1$s - spell current level, %2$s - spell max level, %3$s - is max level
                    _( "Spell Level: %1$s / %2$d %3$s" ),
                    spl_level == -1 ? _( "Unlearned" ) : std::to_string( spl_level ),
                    spl.get_max_level( chrc ),
                    spl_level == spl.get_max_level( chrc ) ? _( "(MAX)" ) : "" ) << '\n';

    // Difficulty: 0 ( 0.0 % Failure Chance)
    description << string_format(
                    //~ %1$d - difficulty, %2$s - failure chance
                    _( "Difficulty: %1$d (%2$s)" ),
                    spl.get_difficulty( chrc ), spl.colorized_fail_percent( chrc ) ) << '\n';

    const std::string impeded = _( "(impeded)" );

    // Casting Cost: 0 (impeded) ( 0 current )
    description << string_format(
                    //~ %1$s - energy cost, %2$s - is casting impeded, %3$s - current character energy
                    _( "Casting Cost: %1$s %2$s (%3$s current) " ),
                    spl.energy_cost_string( chrc ),
                    spl.energy_cost_encumbered( chrc ) ? impeded : "",
                    spl.energy_cur_string( chrc ) ) << '\n';
    dialogue d( get_talker_for( chrc ), nullptr );
    // Casting Time: 0 (impeded)
    description << string_format(
                    //~ %1$s - cast time, %2$s - is casting impeded, %3$s - casting base time
                    _( "Casting Time: %1$s %2$s (%3$s base time) " ),
                    to_string( time_duration::from_moves( spl.casting_time( chrc ) ) ),
                    spl.casting_time_encumbered( chrc ) ? impeded : "",
                    to_string( time_duration::from_moves( std::get<0>( spl_data ).base_casting_time.evaluate(
                                   d ) ) ) ) << '\n';

    const std::string targets = spl.is_valid_target( spell_target::none ) ?
                                _( "self" ) : spl.enumerate_targets();
    description << string_format( _( "Valid Targets: %1$s" ), targets ) << '\n';

    const std::string target_ids = spl.list_targeted_monster_names();
    if( !target_ids.empty() ) {
        description << string_format( _( "Only affects the monsters: %1$s" ), target_ids ) << '\n';
    }

    std::string damage_string;
    std::string aoe_string;
    build_spell_effect_strings( spl, chrc, damage_string, aoe_string );

    // Range / AOE in two columns
    description << string_format( _( "Range: %1$s" ),
                                  spl.range( chrc ) <= 0 ? _( "self" ) : std::to_string( spl.range( chrc ) ) ) << '\n';
    description << aoe_string << '\n';
    description << damage_string << '\n';

    if( spl.duration( chrc ) > 0 || spl.has_flag( spell_flag::PERMANENT ) ) {
        description << string_format( _( "Duration: %1$s" ), spl.duration_string( chrc ) ) << '\n';
    }

    const auto print_vec_string = [&]( const std::vector<std::string> &vec ) {
        for( const std::string &line_str : vec ) {
            description << line_str << '\n';
        }
    };
    if( spl.has_components() ) {
        if( !spl.components().get_components().empty() ) {
            print_vec_string( spl.components().get_folded_components_list( &chrc, width - 2, gray,
                              chrc.crafting_inventory(), return_true<item> ) );
        }
        if( !( spl.components().get_tools().empty() && spl.components().get_qualities().empty() ) ) {
            print_vec_string( spl.components().get_folded_tools_list( &chrc, width - 2, gray,
                              chrc.crafting_inventory() ) );
        }
    }

    std::get<2>( spl_data ) = description.str();
}

void change_spells( Character &character )
{
    if( spell_type::get_all().empty() ) {
        add_msg( m_info, _( "There are no spells to change." ) );
        return;
    }

    const size_t spells_all_size = spell_type::get_all().size();
    static std::vector<spell_tuple> spells_all( spells_all_size );
    std::vector<spell_tuple *> spells_relative( spells_all_size );
    const int spname_len = sync_debug_spells_cache( character, spells_all, spells_relative );

    ui_adaptor spellsui;
    border_helper borders;
    spell_win_info w_name;
    w_name.border = &borders.add_border();
    w_name.width = spname_len + 1;
    w_name.start = point::zero;

    spell_win_info w_level;
    w_level.border = &borders.add_border();
    w_level.width = 11;
    w_level.start = { w_name.width, 0 };

    spell_win_info w_descborder;
    w_descborder.border = &borders.add_border();
    spell_win_info w_desc;

    scrollbar scrllbr;
    scrllbr.offset_x( 0 ).offset_y( 1 ).border_color( c_magenta );

    spellsui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_descborder.start = { w_level.start.x + w_level.width, 0 };
        w_descborder.width = TERMX - w_descborder.start.x;
        w_desc.width = w_descborder.width - 4;
        w_desc.start = { w_descborder.start.x + 2, 1 };
        w_name.window = catacurses::newwin( TERMY, w_name.width, w_name.start );
        w_level.window = catacurses::newwin( TERMY, w_level.width, w_level.start );
        w_descborder.window = catacurses::newwin( TERMY, w_descborder.width, w_descborder.start );
        w_desc.window = catacurses::newwin( TERMY - 2, w_desc.width, w_desc.start );
        w_name.border->set( w_name.start, { w_name.width, TERMY } );
        w_level.border->set( w_level.start, { w_level.width, TERMY } );
        w_descborder.border->set( w_descborder.start, { w_descborder.width, TERMY } );
        scrllbr.viewport_size( TERMY - 2 );
        ui.position( point::zero, { TERMX, TERMY } );
    } );
    spellsui.mark_resize();

    input_context ctxt( "DEBUG_SPELLS" );
    ctxt.register_action( "UNLEARN_SPELL" );
    ctxt.register_action( "TOGGLE_ALL_SPELL" );
    ctxt.register_action( "SHOW_ONLY_LEARNED" );
    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "FILTER" );
    ctxt.register_action( "RESET_FILTER" );
    ctxt.register_action( "HELP_KEYBINDINGS" );

    int spells_start = 0;
    static spell_id last_selected_spellid;
    int spell_selected = select_spell_middle_or_id( last_selected_spellid, spells_relative );
    std::string filterstring;

    spellsui.on_redraw( [&]( const ui_adaptor & ) {
        draw_debug_spells_windows( character, borders, w_name, w_level, w_descborder, w_desc,
                                   scrllbr, ctxt, filterstring, spells_relative, spell_selected,
                                   spells_start );
    } );

    int toggle_spells_state = 1;
    bool showing_only_learned = false;
    bool force_update_description = false;
    dialogue d( get_talker_for( character ), nullptr );
    while( true ) {
        if( force_update_description || std::get<2>( *spells_relative[spell_selected] ).empty() ) {
            spell_description( *spells_relative[spell_selected], w_desc.width, character );
        }
        force_update_description = false;

        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "QUIT" ) {
            last_selected_spellid = std::get<0>( *spells_relative[spell_selected] ).id;
            break;
        }
        handle_debug_spells_action( action, character, spells_all, spells_relative,
                                    filterstring, spell_selected, toggle_spells_state,
                                    showing_only_learned, force_update_description, d );
    }
}


} // namespace debug_menu
