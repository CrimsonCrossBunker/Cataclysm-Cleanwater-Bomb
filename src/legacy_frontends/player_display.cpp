#include "legacy_frontends/menus/player_display_split_internal.h"

using namespace ccb::legacy_frontends::menus::player_display_detail;

namespace ccb::legacy_frontends::menus::player_display_detail
{

// Rescale temperature value to one that the player sees
static int temperature_print_rescaling( units::temperature temp )
{
    return ( units::to_legacy_bodypart_temp( temp ) / 100.0 ) * 2 - 100;
}

static bool should_combine_bps( const Character &p, const bodypart_id &l, const bodypart_id &r,
                                const item *selected_clothing )
{
    return l != r && // are different parts
           l ==  r->opposite_part && r == l->opposite_part && // are complementary parts
           // same encumbrance & temperature
           p.compare_encumbrance_data( l, r ) &&
           temperature_print_rescaling( p.get_part_temp_conv( l ) ) == temperature_print_rescaling(
               p.get_part_temp_conv( r ) ) &&
           // selected_clothing covers both or neither parts
           ( !selected_clothing || ( ccb::domains::items::covers( *(selected_clothing),  l ) == ccb::domains::items::covers( *(selected_clothing),  r ) ) ) &&
           // they have the same HP
           p.get_part_hp_cur( l ) == p.get_part_hp_cur( r );

}

std::vector<std::pair<bodypart_id, bool>> list_and_combine_bps( const Character &p,
        const item *selected_clothing )
{
    // bool represents whether the part has been combined with its other half
    std::vector<std::pair<bodypart_id, bool>> bps;
    for( const bodypart_id &bp : p.get_all_body_parts( get_body_part_flags::sorted ) ) {
        // assuming that a body part has at most one other half
        if( should_combine_bps( p, bp, bp->opposite_part.id(), selected_clothing ) ) {
            if( std::find( bps.begin(), bps.end(), std::pair<bodypart_id, bool>( bp->opposite_part.id(),
                    true ) ) == bps.end() ) {
                // only add one
                bps.emplace_back( bp, true );
            }
        } else {
            bps.emplace_back( bp, false );
        }
    }
    return bps;
}

} // namespace ccb::legacy_frontends::menus::player_display_detail


void character_ui::print_encumbrance( const Character &who, ui_adaptor &ui,
                                      const catacurses::window &win, const int line,
                                      const item *const selected_clothing )
{
    // bool represents whether the part has been combined with its other half
    const std::vector<std::pair<bodypart_id, bool>> bps = list_and_combine_bps( who,
        selected_clothing );

    // width/height excluding title & scrollbar
    const int height = getmaxy( win ) - 1;
    const bool do_draw_scrollbar = height < static_cast<int>( bps.size() );
    const int width = getmaxx( win ) - ( do_draw_scrollbar ? 1 : 0 );
    // index of the first printed bodypart from `bps`
    const int firstline = clamp( line - height / 2, 0, std::max( 0,
        static_cast<int>( bps.size() ) - height ) );

    /*** I chose to instead only display X+Y instead of X+Y=Z. More room was needed ***
     *** for displaying triple digit encumbrance, due to new encumbrance system.    ***
     *** If the player wants to see the total without having to do them maths, the  ***
     *** armor layers ui shows everything they want :-) -Davek                      ***/
    for( int i = 0; i < height; ++i ) {
        int thisline = firstline + i;
        if( thisline < 0 ) {
            continue;
        }
        if( static_cast<size_t>( thisline ) >= bps.size() ) {
            break;
        }

        const bodypart_id &bp = bps[thisline].first;
        const bool combine = bps[thisline].second;
        int encumbrance = who.get_part_encumbrance( bp );
        int layer_penalty = who.get_part_layer_penalty( bp );

        const bool highlighted = selected_clothing ? ccb::domains::items::covers( *(selected_clothing),  bp ) : false;
        std::string out = body_part_name_as_heading( bp, combine ? 2 : 1 );
        if( utf8_width( out ) > 7 ) {
            out = utf8_truncate( out, 7 );
        }

        // Two different highlighting schemes, highlight if the line is selected as per line being set.
        // Make the text green if this part is covered by the passed in item.
        const bool highlight_line = thisline == line;
        nc_color limb_color = highlight_line ?
                              ( highlighted ? h_green : h_light_gray ) :
                              ( highlighted ? c_green : c_light_gray );
        const int y_pos = 1 + i;
        if( highlight_line ) {
            ui.set_cursor( win, point( 1, y_pos ) );
        }
        mvwprintz( win, point( 1, y_pos ), limb_color, "%s", out );
        // accumulated encumbrance from clothing, plus extra encumbrance from layering
        int column = std::max( 10, ( width / 2 ) - 3 ); //Ideally the encumbrance data is centred
        mvwprintz( win, point( column, y_pos ), display::encumb_color( encumbrance ), "%3d",
                   encumbrance - layer_penalty );
        // separator in low toned color
        column += 3; //Prepared for 3-digit encumbrance
        mvwprintz( win, point( column, y_pos ), c_light_gray, "+" );
        column += 1; // "+"
        // take into account the new encumbrance system for layers
        mvwprintz( win, point( column, y_pos ), display::encumb_color( encumbrance ), "%-3d",
                   layer_penalty );
        // print warmth, tethered to right hand side of the window
        mvwprintz( win, point( width - 6, y_pos ), display::bodytemp_color( who, bp ), "(% 3d)",
                   temperature_print_rescaling( who.get_part_temp_conv( bp ) ) );
    }

    if( do_draw_scrollbar ) {
        draw_scrollbar( win, firstline, height, bps.size(), point( width, 1 ), c_white, true );
    }
}

static nc_color limb_score_current_color( float cur_score, float bp_score )
{
    if( cur_score < bp_score * 0.25 ) {
        return c_brown;
    }
    if( cur_score < bp_score * 0.5 ) {
        return c_light_red;
    }
    if( cur_score < bp_score * 0.8 ) {
        return c_yellow;
    }
    return c_white;
}

static std::string get_score_text( const std::string &sc_name, float cur_score, float bp_score )
{
    if( std::abs( bp_score ) <= std::numeric_limits<float>::epsilon() ) {
        return std::string();
    }

    nc_color score_c = limb_score_current_color( cur_score, bp_score );
    std::string sc_txt = colorize( string_format( "%.2f (%.f%%)", cur_score,
        cur_score * 100.f / bp_score ), score_c );
    //~ 1$ = name of the limb score (ex: Balance), 2$ = current score value (colored)
    return string_format( _( "%1$s score: %2$s" ), sc_name, sc_txt );
}

std::vector<std::string> display::get_encumbrance_description( const Character &you,
        const bodypart_id &bp )
{
    std::vector<std::string> s;
    const bodypart *part = you.get_part( bp );
    if( !part ) {
        return s;
    }
    if( !bp->encumb_text.empty() ) {
        s.emplace_back( colorize( string_format( _( "Encumbrance effects: %s" ), bp->encumb_text ),
                                  c_magenta ) );
    }
    for( const limb_score &sc : limb_score::get_all() ) {
        if( !bp->has_limb_score( sc.getId() ) ) {
            continue;
        }
        float cur_score = part->get_limb_score( you, sc.getId() );
        float bp_score = bp->get_limb_score( sc.getId() );
        // Check for any global limb score modifiers
        for( const effect &eff : you.get_effects_with_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
            cur_score *= eff.get_limb_score_mod( sc.getId(), you.resists_effect( eff ) );
        }
        // Check for local score-modifying effects only if we have any
        if( you.has_flag( flag_EFFECT_LIMB_SCORE_MOD_LOCAL ) ) {
            for( const effect &local : you.get_effects_from_bp( part->get_id() ) ) {
                float local_mul = 1.0f;
                if( local.has_flag( flag_EFFECT_LIMB_SCORE_MOD_LOCAL ) ) {
                    local_mul = local.get_limb_score_mod( sc.getId(), you.resists_effect( local ) );
                    cur_score *= local_mul;
                }
            }
        }
        s.emplace_back( get_score_text( sc.name().translated(), cur_score, bp_score ) );
    }
    for( const character_modifier &mod : character_modifier::get_all() ) {
        for( const auto &sc : mod.use_limb_scores() ) {
            if( sc.second == 0.0f || sc.first.is_null() || !bp->has_limb_score( sc.first ) ) {
                continue;
            }
            std::string desc = mod.description().translated();
            std::string valstr = colorize( string_format( "%.2f", mod.modifier( you ) ),
                                           limb_score_current_color( part->get_limb_score( you, sc.first ) * sc.second,
                                               bp->get_limb_score( sc.first ) * sc.second ) );
            s.emplace_back( string_format( "%s: %s%s", desc, mod.mod_type_str(), valstr ) );
        }
    }
    return s;
}

namespace
{

constexpr unsigned int info_win_size_y = 6;
constexpr unsigned int grid_height = 10;
constexpr unsigned int infooffsetytop = grid_height + 2;
constexpr unsigned int infooffsetybottom = infooffsetytop + 1 + info_win_size_y;

template<typename EffectsMap>
void append_pain_and_starvation_effects( const Character &you,
        std::vector<std::pair<std::string, std::string>> &effect_name_and_text )
{
    if( you.get_perceived_pain() > 0 ) {
        const stat_mod ppen = ccb::domains::character::read_pain_penalty( you );
        std::pair<std::string, nc_color> pain_desc = display::pain_text_color( you );
        std::string pain_text = colorize( string_format( _( "You are in %s\n" ), pain_desc.first ),
                                          pain_desc.second );
        const auto add_if = [&]( const int amount, const char *const name ) {
            if( amount > 0 ) {
                pain_text += string_format( name, amount ) + "   ";
            }
        };
        add_if( ppen.strength, _( "Strength -%d" ) );
        add_if( ppen.dexterity, _( "Dexterity -%d" ) );
        add_if( ppen.intelligence, _( "Intelligence -%d" ) );
        add_if( ppen.perception, _( "Perception -%d" ) );
        add_if( ppen.speed, _( "Speed -%d %%" ) );
        effect_name_and_text.emplace_back( _( "Pain" ), pain_text );
    }

    const float bmi = you.get_bmi_fat();
    if( bmi >= character_weight_category::underweight ) {
        return;
    }
    const bool severe = bmi < character_weight_category::emaciated;
    const std::string starvation_name = severe ? _( "Severely Malnourished" ) : _( "Malnourished" );
    std::string starvation_text = severe ?
                                  _( "Your body is severely weakened by starvation.  You might die if you don't start eating regular meals!\n\n" ) :
                                  _( "Your body is weakened by starvation.  Only time and regular meals will help you recover.\n\n" );
    if( bmi < character_weight_category::normal ) {
        const stat_mod wpen = ccb::domains::character::get_weight_penalty( you );
        starvation_text += std::string( _( "Strength" ) ) + " -" + string_format( "%d\n", wpen.strength );
        starvation_text += std::string( _( "Dexterity" ) ) + " -" + string_format( "%d\n", wpen.dexterity );
        starvation_text += std::string( _( "Intelligence" ) ) + " -" + string_format( "%d",
                           wpen.intelligence );
    }
    effect_name_and_text.emplace_back( starvation_name, starvation_text );
}

template<typename EffectsMap, typename AddictionsList>
std::vector<std::pair<std::string, std::string>> collect_disp_effects(
            const Character &you, const EffectsMap &effects_map, const AddictionsList &addictions,
            const std::vector<std::pair<std::string, std::string>> &enchant_details )
{
    std::vector<std::pair<std::string, std::string>> effect_name_and_text;
    const mod_manager *const mman =
        ( you.world() != nullptr && you.world()->worlds() != nullptr ) ?
        &you.world()->worlds()->get_mod_manager() : nullptr;
    for( const auto &elem : effects_map ) {
        for( const auto &effect_it : elem.second ) {
            const std::string name = effect_it.second.disp_name();
            effect_name_and_text.emplace_back( name,
                                               effect_it.second.disp_desc( false, calendar::now( you.world() ) ) +
                                               '\n' + effect_it.second.disp_mod_source_info( mman ) );
        }
    }
    append_pain_and_starvation_effects<EffectsMap>( you, effect_name_and_text );

    if( you.has_trait( trait_TROGLO3 ) && g->is_in_sunlight( you.pos_bub() ) ) {
        effect_name_and_text.emplace_back( _( "In Sunlight" ),
                                           _( "The sunlight irritates you terribly.\n"
                                              "Strength - 4;    Dexterity - 4;    Intelligence - 4;    Perception - 4" ) );
    } else if( you.has_trait( trait_TROGLO2 ) && g->is_in_sunlight( you.pos_bub() ) ) {
        const float irr = incident_sun_irradiance( get_weather().weather_id, calendar::turn );
        if( irr > irradiance::moderate ) {
            effect_name_and_text.emplace_back( _( "In Sunlight" ),
                                               _( "The sunlight irritates you badly.\n"
                                                  "Strength - 2;    Dexterity - 2;    Intelligence - 2;    Perception - 2" ) );
        } else if( irr > irradiance::low ) {
            effect_name_and_text.emplace_back( _( "In Sunlight" ),
                                               _( "The sunlight irritates you badly.\n"
                                                  "Strength - 1;    Dexterity - 1;    Intelligence - 1;    Perception - 1" ) );
        }
    } else if( you.has_trait( trait_TROGLO ) && g->is_in_sunlight( you.pos_bub() ) &&
               incident_sun_irradiance( get_weather().weather_id, calendar::turn ) > irradiance::moderate ) {
        effect_name_and_text.emplace_back( _( "In Sunlight" ),
                                           _( "The sunlight irritates you.\n"
                                              "Strength - 1;    Dexterity - 1;    Intelligence - 1;    Perception - 1" ) );
    }

    for( const addiction &elem : addictions ) {
        if( elem.sated < 0_turns && elem.intensity >= MIN_ADDICTION_LEVEL ) {
            effect_name_and_text.emplace_back( elem.type->get_name().translated(),
                                               elem.type->get_description().translated() );
        }
    }
    for( const std::pair<std::string, std::string> &detail : enchant_details ) {
        effect_name_and_text.emplace_back( detail );
    }

    // If any effects with no names have cropped up, let's remove them.
    //   NB: This can happen if an effect no longer exists.
    effect_name_and_text.erase( std::remove_if( effect_name_and_text.begin(),
    effect_name_and_text.end(), []( const std::pair<std::string, std::string> &e ) {
        return e.first.empty();
    } ), effect_name_and_text.end() );
    return effect_name_and_text;
}

template<typename BionicsList>
std::vector<bionic_grouping> collect_disp_bionics( const BionicsList &my_bionics )
{
    std::vector<bionic_grouping> bionicslist;
    const auto bio_comp = []( const bionic_data & lhs, const bionic_data & rhs ) {
        return lhs.name.translated_lt( rhs.name );
    };
    std::map<const bionic_data, int, decltype( bio_comp )> bionics_map( bio_comp );
    for( const bionic &bio : my_bionics ) {
        bionics_map[bio.info()]++;
    }
    for( const auto &pair : bionics_map ) {
        bionicslist.push_back( { pair.first.name, pair.first.description, pair.second } );
    }
    return bionicslist;
}

template<typename EffectsMap>
std::map<std::string, int> collect_disp_speed_effects( const Character &you,
        const EffectsMap &effects_map )
{
    std::map<std::string, int> speed_effects;
    for( const auto &elem : effects_map ) {
        for( const std::pair<const bodypart_id, effect> &effect_it : elem.second ) {
            const effect &it = effect_it.second;
            const bool reduced = you.resists_effect( it );
            const int move_adjust = it.get_mod( "SPEED", reduced );
            if( move_adjust != 0 ) {
                speed_effects[it.get_speed_name()] += move_adjust;
            }
        }
    }
    return speed_effects;
}

std::string build_disp_race_string( const Character &you, const std::string &custom_profession )
{
    if( !custom_profession.empty() || !you.crossed_threshold() ) {
        return std::string();
    }
    for( const trait_and_var &mut : you.get_mutations_variants() ) {
        if( mut.trait->threshold ) {
            return mut.name();
        }
    }
    return std::string();
}

input_context make_player_display_input_context()
{
    input_context ctxt( "PLAYER_INFO" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "COORDINATE" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "LEFT", to_translation( "Cycle to next category" ) );
    ctxt.register_action( "RIGHT", to_translation( "Cycle to previous category" ) );
    ctxt.register_action( "NEXT_TAB", to_translation( "Cycle to next category" ) );
    ctxt.register_action( "PREV_TAB", to_translation( "Cycle to previous category" ) );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "CONFIRM", to_translation( "Upgrade stat" ) );
    ctxt.register_action( "CHANGE_PROFESSION_NAME", to_translation( "Change profession name" ) );
    ctxt.register_action( "SWITCH_GENDER", to_translation( "Customize base appearance and name" ) );
    ctxt.register_action( "VIEW_PROFICIENCIES", to_translation( "View character proficiencies" ) );
    ctxt.register_action( "VIEW_BODYSTAT", to_translation( "View character's body status" ) );
    ctxt.register_action( "morale" );
    ctxt.register_action( "SCROLL_INFOBOX_UP", to_translation( "Scroll information box up" ) );
    ctxt.register_action( "SCROLL_INFOBOX_DOWN", to_translation( "Scroll information box down" ) );
    ctxt.register_action( "SELECT_TRAIT_VARIANT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "MEDICAL_MENU" );
    ctxt.register_action( "CHANGE_ARMOR_SPRITE" );
    ctxt.register_action( "SELECT_STATS_TAB" );
    ctxt.register_action( "SELECT_ENCUMBRANCE_TAB" );
    ctxt.register_action( "SELECT_SKILLS_TAB" );
    ctxt.register_action( "SELECT_TRAITS_TAB" );
    ctxt.register_action( "SELECT_BIONICS_TAB" );
    ctxt.register_action( "SELECT_EFFECTS_TAB" );
    ctxt.register_action( "SELECT_PROFICIENCIES_TAB" );
    return ctxt;
}

struct player_display_windows {
    border_helper borders;

    catacurses::window w_tip;
    ui_adaptor ui_tip;

    catacurses::window w_stats;
    catacurses::window w_stats_border;
    border_helper::border_info &border_stats;
    ui_adaptor ui_stats;

    unsigned trait_win_size_y = 0;
    unsigned bionics_win_size_y = 0;
    catacurses::window w_traits;
    catacurses::window w_traits_border;
    border_helper::border_info &border_traits;
    ui_adaptor ui_traits;

    catacurses::window w_bionics;
    catacurses::window w_bionics_border;
    border_helper::border_info &border_bionics;
    ui_adaptor ui_bionics;

    catacurses::window w_encumb;
    catacurses::window w_encumb_border;
    border_helper::border_info &border_encumb;
    ui_adaptor ui_encumb;

    unsigned effect_win_size_y = 0;
    unsigned proficiency_win_size_y = 0;
    catacurses::window w_effects;
    catacurses::window w_effects_border;
    border_helper::border_info &border_effects;
    ui_adaptor ui_effects;

    catacurses::window w_proficiencies;
    catacurses::window w_proficiencies_border;
    border_helper::border_info &border_proficiencies;
    ui_adaptor ui_proficiencies;

    unsigned int skill_win_size_y = 0;
    catacurses::window w_skills;
    catacurses::window w_skills_border;
    border_helper::border_info &border_skills;
    ui_adaptor ui_skills;

    catacurses::window w_info;
    catacurses::window w_info_border;
    border_helper::border_info &border_info;
    ui_adaptor ui_info;

    catacurses::window w_speed;
    catacurses::window w_speed_border;
    border_helper::border_info &border_speed;
    ui_adaptor ui_speed;

    player_display_windows()
        : border_stats( borders.add_border() )
        , border_traits( borders.add_border() )
        , border_bionics( borders.add_border() )
        , border_encumb( borders.add_border() )
        , border_effects( borders.add_border() )
        , border_proficiencies( borders.add_border() )
        , border_skills( borders.add_border() )
        , border_info( borders.add_border() )
        , border_speed( borders.add_border() )
    {}

    void init_top_windows( Character &you, const std::string &race, const input_context &ctxt,
                          bool customize_character, int &tip_btn_highlight, unsigned int &line,
                          player_display_tab &curtab,
                          const std::vector<speedlist_entry> &speedlist, int move_cost )
    {
        ui_tip.on_screen_resize( [&]( ui_adaptor & ui_tip_arg ) {
            w_tip = catacurses::newwin( 1, FULL_SCREEN_WIDTH + 1, point::zero );
            ui_tip_arg.position_from_window( w_tip );
        } );
        ui_tip.mark_resize();
        ui_tip.on_redraw( [&]( ui_adaptor & ui_tip_arg ) {
            ui_tip_arg.disable_cursor();
            draw_tip( w_tip, you, race, ctxt, customize_character, tip_btn_highlight );
        } );

        ui_stats.on_screen_resize( [&]( ui_adaptor & ui_stats_arg ) {
            // NOLINTNEXTLINE(cata-use-named-point-constants)
            w_stats = catacurses::newwin( grid_height, grid_width, point( 0, 1 ) );
            // NOLINTNEXTLINE(cata-use-named-point-constants)
            w_stats_border = catacurses::newwin( grid_height + 1, grid_width + 1, point( 0, 1 ) );
            // NOLINTNEXTLINE(cata-use-named-point-constants)
            border_stats.set( point( -1, 0 ), point( grid_width + 2, grid_height + 2 ) );
            ui_stats_arg.position_from_window( w_stats_border );
        } );
        ui_stats.mark_resize();
        ui_stats.on_redraw( [&]( ui_adaptor & ui_stats_arg ) {
            borders.draw_border( w_stats_border );
            wnoutrefresh( w_stats_border );
            ui_stats_arg.disable_cursor();
            draw_stats_tab( ui_stats_arg, w_stats, you, line, curtab, ctxt );
        } );

        ui_encumb.on_screen_resize( [&]( ui_adaptor & ui_encumb_arg ) {
            w_encumb = catacurses::newwin( grid_height, grid_width, point( grid_width + 1, 1 ) );
            w_encumb_border = catacurses::newwin( grid_height + 1, grid_width + 1, point( grid_width + 1, 1 ) );
            border_encumb.set( point( grid_width, 0 ), point( grid_width + 2, grid_height + 2 ) );
            ui_encumb_arg.position_from_window( w_encumb_border );
        } );
        ui_encumb.mark_resize();
        ui_encumb.on_redraw( [&]( ui_adaptor & ui_encumb_arg ) {
            borders.draw_border( w_encumb_border );
            wnoutrefresh( w_encumb_border );
            ui_encumb_arg.disable_cursor();
            draw_encumbrance_tab( ui_encumb_arg, w_encumb, you, line, curtab, ctxt );
        } );

        ui_speed.on_screen_resize( [&]( ui_adaptor & ui_speed_arg ) {
            w_speed = catacurses::newwin( grid_height, grid_width, point( grid_width * 2 + 2, 1 ) );
            w_speed_border = catacurses::newwin( grid_height + 1, grid_width + 1,
                                                 point( grid_width * 2 + 2, 1 ) );
            border_speed.set( point( grid_width * 2 + 1, 0 ),
                              point( grid_width + 2, grid_height + 2 ) );
            ui_speed_arg.position_from_window( w_speed_border );
        } );
        ui_speed.mark_resize();
        ui_speed.on_redraw( [&]( ui_adaptor & ui_speed_arg ) {
            borders.draw_border( w_speed_border );
            wnoutrefresh( w_speed_border );
            ui_speed_arg.disable_cursor();
            draw_speed_tab( ui_speed_arg, w_speed, line, curtab, you, speedlist, move_cost );
        } );
    }

    void init_shared_columns( Character &you, const input_context &ctxt,
                              unsigned int &line, unsigned int &info_line,
                              player_display_tab &curtab,
                              const std::vector<trait_and_var> &traitslist,
                              const std::vector<bionic_grouping> &bionicslist,
                              const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                              std::vector<HeaderSkill> &skillslist,
                              const std::vector<speedlist_entry> &speedlist,
                              unsigned int trait_win_size_y_max, unsigned int bionics_win_size_y_max,
                              unsigned int effect_win_size_y_max, unsigned int proficiency_win_size_y_max,
                              unsigned int skill_win_size_y_max )
    {
        ui_traits.on_screen_resize( [&, trait_win_size_y_max, bionics_win_size_y_max]( ui_adaptor & ui_traits_arg ) {
            std::tie( trait_win_size_y, bionics_win_size_y ) = calculate_shared_column_win_height(
                    TERMY - infooffsetybottom, trait_win_size_y_max, bionics_win_size_y_max );
            w_traits = catacurses::newwin( trait_win_size_y, grid_width,
                                           point( grid_width + 1, infooffsetybottom ) );
            w_traits_border = catacurses::newwin( trait_win_size_y + 1, grid_width + 2,
                                                  point( grid_width, infooffsetybottom ) );
            border_traits.set( point( grid_width, infooffsetybottom - 1 ),
                               point( grid_width + 2, trait_win_size_y + 2 ) );
            ui_traits_arg.position_from_window( w_traits_border );
        } );
        ui_traits.mark_resize();
        ui_traits.on_redraw( [&]( ui_adaptor & ui_traits_arg ) {
            borders.draw_border( w_traits_border );
            wnoutrefresh( w_traits_border );
            ui_traits_arg.disable_cursor();
            draw_traits_tab( ui_traits_arg, w_traits, line, curtab, traitslist, ctxt );
        } );

        ui_bionics.on_screen_resize( [&, trait_win_size_y_max, bionics_win_size_y_max]( ui_adaptor & ui_bionics_arg ) {
            std::tie( trait_win_size_y, bionics_win_size_y ) = calculate_shared_column_win_height(
                    TERMY - infooffsetybottom, trait_win_size_y_max, bionics_win_size_y_max );
            w_bionics = catacurses::newwin( bionics_win_size_y, grid_width,
                                            point( grid_width + 1,
                                                   infooffsetybottom + trait_win_size_y + 1 ) );
            w_bionics_border = catacurses::newwin( bionics_win_size_y + 1, grid_width + 2,
                                                   point( grid_width, infooffsetybottom + trait_win_size_y + 1 ) );
            border_bionics.set( point( grid_width, infooffsetybottom + trait_win_size_y ),
                                point( grid_width + 2, bionics_win_size_y + 2 ) );
            ui_bionics_arg.position_from_window( w_bionics_border );
        } );
        ui_bionics.mark_resize();
        ui_bionics.on_redraw( [&]( ui_adaptor & ui_bionics_arg ) {
            borders.draw_border( w_bionics_border );
            wnoutrefresh( w_bionics_border );
            ui_bionics_arg.disable_cursor();
            draw_bionics_tab( ui_bionics_arg, w_bionics, you, line, curtab, bionicslist, ctxt );
        } );

        ui_effects.on_screen_resize( [&, effect_win_size_y_max, proficiency_win_size_y_max]( ui_adaptor & ui_effects_arg ) {
            std::tie( effect_win_size_y, proficiency_win_size_y ) = calculate_shared_column_win_height(
                    TERMY - infooffsetybottom, effect_win_size_y_max, proficiency_win_size_y_max );
            w_effects = catacurses::newwin( effect_win_size_y, grid_width,
                                            point( grid_width * 2 + 2, infooffsetybottom ) );
            w_effects_border = catacurses::newwin( effect_win_size_y + 1, grid_width + 2,
                                                   point( grid_width * 2 + 1, infooffsetybottom ) );
            border_effects.set( point( grid_width * 2 + 1, infooffsetybottom - 1 ),
                                point( grid_width + 2, effect_win_size_y + 2 ) );
            ui_effects_arg.position_from_window( w_effects_border );
        } );
        ui_effects.mark_resize();
        ui_effects.on_redraw( [&]( ui_adaptor & ui_effects_arg ) {
            borders.draw_border( w_effects_border );
            wnoutrefresh( w_effects_border );
            ui_effects_arg.disable_cursor();
            draw_effects_tab( ui_effects_arg, w_effects, line, curtab, effect_name_and_text, ctxt );
        } );

        ui_proficiencies.on_screen_resize( [&, effect_win_size_y_max, proficiency_win_size_y_max]( ui_adaptor & ui_proficiencies_arg ) {
            std::tie( effect_win_size_y, proficiency_win_size_y ) = calculate_shared_column_win_height(
                    TERMY - infooffsetybottom, effect_win_size_y_max, proficiency_win_size_y_max );
            const point profstart = point( grid_width * 2 + 2, infooffsetybottom + effect_win_size_y + 1 );
            w_proficiencies = catacurses::newwin( proficiency_win_size_y, grid_width, profstart );
            w_proficiencies_border = catacurses::newwin( proficiency_win_size_y + 1, grid_width + 2,
                                                         profstart + point::west );
            border_proficiencies.set( profstart + point::north_west, point( grid_width + 2,
                                      proficiency_win_size_y + 2 ) );
            ui_proficiencies_arg.position_from_window( w_proficiencies_border );
        } );
        ui_proficiencies.mark_resize();
        ui_proficiencies.on_redraw( [&]( ui_adaptor & ui_proficiencies_arg ) {
            borders.draw_border( w_proficiencies_border );
            wnoutrefresh( w_proficiencies_border );
            ui_proficiencies_arg.disable_cursor();
            draw_proficiencies_tab( ui_proficiencies_arg, w_proficiencies, line, you, curtab, ctxt );
        } );

        ui_skills.on_screen_resize( [&, skill_win_size_y_max]( ui_adaptor & ui_skills_arg ) {
            const unsigned int maxy = static_cast<unsigned>( TERMY );
            skill_win_size_y = skill_win_size_y_max;
            if( skill_win_size_y + infooffsetybottom > maxy ) {
                skill_win_size_y = maxy - infooffsetybottom;
            }
            w_skills = catacurses::newwin( skill_win_size_y, grid_width,
                                           point( 0, infooffsetybottom ) );
            w_skills_border = catacurses::newwin( skill_win_size_y + 1, grid_width + 1,
                                                  point( 0, infooffsetybottom ) );
            border_skills.set( point( -1, infooffsetybottom - 1 ),
                               point( grid_width + 2, skill_win_size_y + 2 ) );
            ui_skills_arg.position_from_window( w_skills_border );
        } );
        ui_skills.mark_resize();
        ui_skills.on_redraw( [&]( ui_adaptor & ui_skills_arg ) {
            borders.draw_border( w_skills_border );
            wnoutrefresh( w_skills_border );
            ui_skills_arg.disable_cursor();
            draw_skills_tab( ui_skills_arg, w_skills, you, line, curtab, skillslist, ctxt );
        } );

        ui_info.on_screen_resize( [&]( ui_adaptor & ui_info_arg ) {
            w_info = catacurses::newwin( info_win_size_y, FULL_SCREEN_WIDTH,
                                         point( 0, infooffsetytop ) );
            w_info_border = catacurses::newwin( info_win_size_y + 1, FULL_SCREEN_WIDTH + 1,
                                                point( 0, infooffsetytop ) );
            border_info.set( point( -1, infooffsetytop - 1 ),
                             point( FULL_SCREEN_WIDTH + 2, info_win_size_y + 2 ) );
            ui_info_arg.position_from_window( w_info_border );
        } );
        ui_info.mark_resize();
        ui_info.on_redraw( [&]( ui_adaptor & ui_info_arg ) {
            borders.draw_border( w_info_border );
            wnoutrefresh( w_info_border );
            ui_info_arg.disable_cursor();
            draw_info_window( w_info, you, line, info_line, curtab,
                              speedlist, traitslist, bionicslist, effect_name_and_text, skillslist );
        } );
    }
};

} // namespace

void Character::disp_info( bool customize_character )
{
    // Customizing any character is always enabled in debug mode
    customize_character |= debug_mode;

    std::vector<std::pair<std::string, std::string>> effect_name_and_text =
                collect_disp_effects( *this, *effects, metabolism_.addictions,
                                      enchantment_cache->details );

    const unsigned int effect_win_size_y_max = 1 + effect_name_and_text.size();
    const unsigned int proficiency_win_size_y_max = 1 +
            ccb::domains::character::display_proficiencies( *this ).size();

    std::vector<trait_and_var> traitslist = get_mutations_variants( false );
    std::sort( traitslist.begin(), traitslist.end(), trait_var_display_sort );
    const unsigned int trait_win_size_y_max = 1 + traitslist.size();

    std::vector<bionic_grouping> bionicslist = collect_disp_bionics( *body_state_.my_bionics );
    const unsigned int bionics_win_size_y_max = 2 + bionicslist.size();

    const std::vector<const Skill *> player_skill = Skill::get_skills_for_chr_display( *this,
    [&]( const Skill & a, const Skill & b ) {
        return a.get_sort_rank() < b.get_sort_rank();
    } );

    std::vector<HeaderSkill> skillslist = get_HeaderSkills( player_skill );
    const unsigned int skill_win_size_y_max = 1 + skillslist.size();
    const std::string race = build_disp_race_string( *this, identity_.custom_profession );
    input_context ctxt = make_player_display_input_context();

    int move_cost;
    const std::map<std::string, int> speed_effects = collect_disp_speed_effects( *this, *effects );
    std::vector<speedlist_entry> speedlist = get_speedlist_entries( *this, move_cost, speed_effects );

    player_display_tab curtab = player_display_tab::stats;
    unsigned int line = 0;
    unsigned int info_line = 0;
    int tip_btn_highlight = -1;

    player_display_windows win_state;
    win_state.init_top_windows( *this, race, ctxt, customize_character, tip_btn_highlight,
                                line, curtab, speedlist, move_cost );
    win_state.init_shared_columns( *this, ctxt, line, info_line, curtab, traitslist, bionicslist,
                                   effect_name_and_text, skillslist, speedlist,
                                   trait_win_size_y_max, bionics_win_size_y_max,
                                   effect_win_size_y_max, proficiency_win_size_y_max,
                                   skill_win_size_y_max );

    // needs to have the same windows in the same order as player_display_tab so that mouse scrolling can work
    std::vector<catacurses::window *> windows{
        &win_state.w_stats, &win_state.w_encumb, &win_state.w_speed, &win_state.w_skills,
        &win_state.w_traits, &win_state.w_bionics, &win_state.w_effects, &win_state.w_proficiencies
    };

    bool done = false;
    do {
        ui_manager::redraw_invalidated();

        done = handle_player_display_action( *this, line, info_line, curtab, ctxt,
                                             win_state.ui_tip, win_state.ui_info,
                                             win_state.ui_stats, win_state.ui_encumb,
                                             win_state.ui_speed, win_state.ui_traits,
                                             win_state.ui_bionics, win_state.ui_effects,
                                             win_state.ui_skills, win_state.ui_proficiencies,
                                             speedlist, traitslist, bionicslist,
                                             effect_name_and_text, skillslist,
                                             customize_character, windows, win_state.w_tip,
                                             tip_btn_highlight );
    } while( !done );
}
