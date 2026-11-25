#include "domains/creatures/mon_internal.h"

#include "cata_imgui.h"
#include "cursesdef.h"
#include "imgui/imgui.h"

static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_monster_armor( "monster_armor" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const material_id material_bone( "bone" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_iron( "iron" );
static const material_id material_steel( "steel" );
static const material_id material_veggy( "veggy" );
static const trait_id trait_INATTENTIVE( "INATTENTIVE" );

static const std::map<creature_size, translation> size_names {
    { creature_size::tiny, to_translation( "size adj", "tiny" ) },
    { creature_size::small, to_translation( "size adj", "small" ) },
    { creature_size::medium, to_translation( "size adj", "medium" ) },
    { creature_size::large, to_translation( "size adj", "large" ) },
    { creature_size::huge, to_translation( "size adj", "huge" ) },
};

static const std::map<monster_attitude, std::pair<std::string, color_id>> attitude_names {
    {monster_attitude::MATT_FRIEND, {translate_marker( "Friendly." ), def_h_white}},
    {monster_attitude::MATT_FPASSIVE, {translate_marker( "Passive." ), def_h_white}},
    {monster_attitude::MATT_FLEE, {translate_marker( "Fleeing!" ), def_c_green}},
    {monster_attitude::MATT_FOLLOW, {translate_marker( "Tracking." ), def_c_yellow}},
    {monster_attitude::MATT_IGNORE, {translate_marker( "Ignoring." ), def_c_light_gray}},
    {monster_attitude::MATT_ATTACK, {translate_marker( "Hostile!" ), def_c_red}},
    {monster_attitude::MATT_NULL, {translate_marker( "BUG: Behavior unnamed." ), def_h_red}},
};


std::string monster::get_name() const
{
    return name( 1 );
}

std::string monster::name( unsigned int quantity ) const
{
    if( !type ) {
        debugmsg( "monster::name empty type!" );
        return std::string();
    }
    std::string result = type->nname( quantity );
    if( !nickname.empty() ) {
        return nickname;
    }
    if( !unique_name.empty() ) {
        //~ %1$s: monster name, %2$s: unique name
        result = string_format( pgettext( "unique monster name", "%1$s: %2$s" ),
                                result, unique_name );
    }
    if( !mission_fused.empty() ) {
        //~ name when a monster fuses with a mission target
        result = string_format( pgettext( "fused mission monster", "*%s" ), result );
    }
    return result;
}

// TODO: MATERIALS put description in materials.json?
std::string monster::name_with_armor() const
{
    std::string ret;
    if( made_of( material_iflesh ) ) {
        ret = _( "carapace" );
    } else if( made_of( material_veggy ) ) {
        ret = _( "thick bark" );
    } else if( made_of( material_bone ) ) {
        ret = _( "exoskeleton" );
    } else if( made_of( material_flesh ) || made_of( material_hflesh ) ) {
        ret = _( "thick hide" );
    } else if( made_of( material_iron ) || made_of( material_steel ) ) {
        ret = _( "armor plating" );
    } else if( made_of( phase_id::LIQUID ) ) {
        ret = _( "dense jelly mass" );
    } else {
        ret = _( "armor" );
    }
    if( has_effect( effect_monster_armor ) && !inv.empty() ) {
        for( const item &armor : inv ) {
            if( armor.is_pet_armor( true ) ) {
                ret += string_format( _( "wearing %1$s" ), armor.tname( 1 ) );
                break;
            }
        }
    }

    return ret;
}

std::string monster::disp_name( bool possessive, bool capitalize_first ) const
{
    if( !possessive ) {
        return string_format( capitalize_first ? _( "The %s" ) : _( "the %s" ), name() );
    } else {
        return string_format( capitalize_first ? _( "The %s's" ) : _( "the %s's" ), name() );
    }
}

std::string monster::skin_name() const
{
    return name_with_armor();
}

void monster::get_HP_Bar( nc_color &color, std::string &text ) const
{
    std::tie( text, color ) = ::get_hp_bar( hp, type->hp, true );
}

std::pair<std::string, nc_color> monster::get_attitude() const
{
    const auto att = attitude_names.at( attitude( &get_player_character() ) );
    return {
        _( att.first ),
        all_colors.get( att.second )
    };
}

static std::pair<std::string, nc_color> hp_description( int cur_hp, int max_hp )
{
    std::string damage_info;
    nc_color col;
    if( cur_hp >= max_hp ) {
        damage_info = _( "It is uninjured." );
        col = c_green;
    } else if( cur_hp >= max_hp * 0.8 ) {
        damage_info = _( "It is lightly injured." );
        col = c_light_green;
    } else if( cur_hp >= max_hp * 0.6 ) {
        damage_info = _( "It is moderately injured." );
        col = c_yellow;
    } else if( cur_hp >= max_hp * 0.3 ) {
        damage_info = _( "It is heavily injured." );
        col = c_yellow;
    } else if( cur_hp >= max_hp * 0.1 ) {
        damage_info = _( "It is severely injured." );
        col = c_light_red;
    } else {
        damage_info = _( "It is nearly dead!" );
        col = c_red;
    }

    if( debug_mode ) {
        damage_info += "  ";
        damage_info += string_format( _( "%1$d/%2$d HP" ), cur_hp, max_hp );
    }

    return std::make_pair( damage_info, col );
}

std::string monster::speed_description( float mon_speed_rating,
                                        bool immobile,
                                        const speed_description_id &speed_desc )
{
    if( speed_desc.is_null() || !speed_desc.is_valid() ) {
        return std::string();
    }

    const avatar &ply = get_avatar();
    double player_runcost = ply.run_cost( 100 );
    if( player_runcost <= 0.00 ) {
        player_runcost = 0.01f;
    }

    // tpt = tiles per turn
    const double player_tpt = ply.get_speed() / player_runcost;
    double ratio_tpt = player_tpt == 0.00 ?
                       100.00 : mon_speed_rating / player_tpt;
    ratio_tpt *= immobile ? 0.00 : 1.00;

    for( const speed_description_value &speed_value : speed_desc->values() ) {
        if( ratio_tpt >= speed_value.value() ) {
            return random_entry( speed_value.descriptions(), translation() ).translated();
        }
    }

    return std::string();
}

int monster::print_info( const catacurses::window &w, int vStart, int vLines, int column ) const
{
    const map &here = get_map();

    const int vEnd = vStart + vLines;
    const int max_width = getmaxx( w ) - column - 1;
    std::ostringstream oss;

    // This header specifically refers to them as a somewhat-misleading "Creatures" instead of "Monsters".
    // This is because many of our "Monster" objects do not represent things that are pejorative monsters.
    // Therefore the header is intentionally *neutral* on the language.
    mvwprintz( w, point( column, vStart++ ), c_light_blue, _( "-----CREATURE-----" ) );

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        oss << get_tag_from_color( c_white ) << get_origin( type->src ) << "</color>" << "\n";
    }

    if( debug_mode ) {
        oss << colorize( type->id.str(), c_white );
    }
    oss << "\n";

    // Print health bar, monster name, then statuses on the first line.
    nc_color bar_color = c_white;
    std::string bar_str;
    get_HP_Bar( bar_color, bar_str );
    oss << get_tag_from_color( bar_color ) << bar_str << "</color>";
    oss << "<color_white>" << std::string( 5 - utf8_width( bar_str ), '.' ) << "</color> ";
    oss << get_tag_from_color( basic_symbol_color() ) << name() << "</color> ";
    oss << "<color_h_white>" << get_effect_status() << "</color>";
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, oss.str() );

    Character &pc = get_player_character();
    bool sees_player = sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE );

    // Hostility indicator on the second line.
    std::pair<std::string, nc_color> att = get_attitude();
    if( player_knows ) {
        mvwprintz( w, point( column, vStart++ ), att.second, att.first );
    }

    // Difficulty indicator in the third line.
    const std::string difficulty_str = debug_mode ?
                                       _( "Difficulty " ) + std::to_string( type->get_total_difficulty() ) :
                                       type->get_difficulty_description();
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, difficulty_str );

    // Awareness indicator in the fourth line.
    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, player_knows &&
                                  sees_player ? c_red : c_green,
                                  senses_str );
    }

    const std::string speed_desc = speed_description(
                                       speed_rating(),
                                       has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE ),
                                       type->speed_desc );
    vStart += fold_and_print( w, point( column, vStart ), max_width, c_white, speed_desc );

    // Monster description on following lines.
    std::vector<std::string> lines = foldstring( type->get_description(), max_width );
    int numlines = lines.size();
    wattron( w, c_light_gray );
    for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
        mvwprintw( w, point( column, vStart++ ), lines[i] );
    }

    if( !mission_fused.empty() ) {
        // Mission monsters fused into this monster
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
            enumerate_as_string( mission_fused ) );
        lines = foldstring( fused_desc, max_width );
        numlines = lines.size();
        for( int i = 0; i < numlines && vStart < vEnd; i++ ) {
            mvwprintw( w, point( column, ++vStart ), lines[i] );
        }
    }
    wattroff( w, c_light_gray );

    // Print "taming" food information
    if( !type->petfood.food.empty() ) {
        vStart += fold_and_print( w, point( column, vStart ), max_width, c_light_blue,
                                  _( "Seems to be familiar with people and could be tamed with:" ) );

        for( std::string food_category : type->petfood.food ) {
            std::vector<const itype *> food_items = Item_factory::find( [&]( const itype & t ) {
                return t.use_methods.count( "PETFOOD" ) && t.comestible &&
                       t.comestible->petfood.count( food_category );
            } );
            for( const itype *food_item_type : food_items ) {
                mvwprintz( w, point( column, ++vStart ), c_white, food_item_type->nname( 1 ) );
            }
        }
    }

    // Riding indicator on next line after description.
    if( has_effect( effect_ridden ) && mounted_player ) {
        mvwprintz( w, point( column, ++vStart ), c_white, _( "Rider: %s" ), mounted_player->disp_name() );
    }

    // Show monster size on the last line
    if( size_bonus > 0 ) {
        mvwprintz( w, point( column, ++vStart ), c_light_gray, _( " It is %s." ),
                   size_names.at( get_size() ) );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = type->get_picture_id();
        if( art.is_valid() ) {
            for( const std::string &line : art->picture ) {
                fold_and_print( w, point( column, ++vStart ), max_width, c_white, line );
            }
        }
    }
    return ++vStart;
}

void monster::print_info_imgui() const
{
    const map &here = get_map();

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        ImGui::TextUnformatted( get_origin( type->src ).c_str() );
    }
    if( debug_mode ) {
        ImGui::TextUnformatted( type->id.c_str() );
    }
    ImGui::NewLine();

    // Print health bar, monster name, then statuses on the first line.
    nc_color bar_color = c_white;
    std::string bar_str;
    get_HP_Bar( bar_color, bar_str );
    ImGui::TextColored( bar_color, "%s", bar_str.c_str() );
    std::string unbar_str = std::string( 5 - utf8_width( bar_str ), '.' );
    ImGui::SameLine( 0, 0 );
    ImGui::TextColored( c_white, "%s", unbar_str.c_str() );
    nc_color symbol_color = basic_symbol_color();
    ImGui::SameLine();
    ImGui::TextColored( symbol_color, "%s %s", name().c_str(),
                        get_effect_status().c_str() );

    if( debug_mode ) {
        dialogue d( get_talker_for( const_cast<monster *>( this ) ), get_talker_for( get_avatar() ) );
        for( const std::pair<const std::string, mtype_special_attack> &attack : type->special_attacks ) {
            ImGui::Text( "%s: %g", attack.first.c_str(), attack.second->cooldown.evaluate( d ) );
        }
    }

    Character &pc = get_player_character();
    bool sees_player = sees( here, pc );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE );

    // Hostility indicator on the second line.
    std::pair<std::string, nc_color> att = get_attitude();
    if( player_knows ) {
        ImGui::TextColored( att.second, "%s", att.first.c_str() );
    }

    // Awareness indicator in the third line.
    std::string senses_str = sees_player ? _( "Can see to your current location" ) :
                             _( "Can't see to your current location" );

    if( player_knows ) {
        cataimgui::draw_colored_text( senses_str, ( player_knows && sees_player ) ? c_red : c_green );
    }

    const std::string speed_desc = speed_description(
                                       speed_rating(),
                                       has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE ),
                                       type->speed_desc );
    cataimgui::draw_colored_text( speed_desc, c_white );

    // Monster description on following lines.
    ImGui::NewLine();
    ImGui::TextWrapped( "%s", type->get_description().c_str() );
    ImGui::NewLine();

    if( !mission_fused.empty() ) {
        // Mission monsters fused into this monster
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
            enumerate_as_string( mission_fused ) );
        ImGui::TextWrapped( "%s", fused_desc.c_str() );
    }

    // Riding indicator on next line after description.
    if( has_effect( effect_ridden ) && mounted_player ) {
        ImGui::Text( _( "Rider: %s" ), mounted_player->disp_name().c_str() );
    }

    // Show monster size on the last line
    if( size_bonus > 0 ) {
        ImGui::Text( _( " It is %s." ), size_names.at( get_size() ).translated().c_str() );
    }

    if( get_option<bool>( "ENABLE_ASCII_ART" ) ) {
        const ascii_art_id art = type->get_picture_id();
        if( art.is_valid() ) {
            cataimgui::PushMonoFont();
            for( const std::string &line : art->picture ) {
                cataimgui::draw_colored_text( line, c_white );
            }
            ImGui::PopFont();
        }
    }
}

std::vector<std::string> monster::extended_description() const
{
    const map &here = get_map();

    std::vector<std::string> tmp;
    // Reserve the number of elements we know we will need.
    // Likely we will need more, but it's best to leave that to
    // exponential growth.
    tmp.reserve( 12 );

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        tmp.emplace_back( get_origin( type->src ) );
        tmp.emplace_back( "--" );
    }
    if( debug_mode ) {
        tmp.emplace_back( colorize( type->id.str(), c_white ) );

        const std::vector<std::pair<std::string, std::string>> overlays = get_overlay_ids();
        const std::string overlay_str = enumerate_as_string(
                                            overlays.begin(), overlays.end(),
        []( const std::pair<std::string, std::string> &overlay ) {
            return overlay.second.empty() ? overlay.first : overlay.first + "_" + overlay.second;
        } );
        if( overlay_str.empty() ) {
            tmp.emplace_back( colorize( _( "Overlays: none" ), c_white ) );
        } else {
            tmp.emplace_back( colorize( _( "Overlays: " ), c_white ) + overlay_str );
        }
    }

    nc_color bar_color = c_white;
    std::string bar_str;
    get_HP_Bar( bar_color, bar_str );
    std::string hpbar = colorize( bar_str, bar_color ) +
                        colorize( std::string( 5 - utf8_width( bar_str ), '.' ), c_white );
    Character &pc = get_player_character();
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE );
    const std::pair<std::string, nc_color> att = get_attitude();

    std::string att_colored = colorize( att.first, att.second );

    tmp.emplace_back( string_format( _( "This is a %s %s. %s" ), hpbar, colorize( name(),
            basic_symbol_color() ), player_knows ? att_colored : std::string() ) );
    tmp.emplace_back( "--" );

    std::string difficulty_str;
    if( debug_mode ) {
        difficulty_str = _( "Difficulty " ) + std::to_string( type->get_total_difficulty() );
    } else {
        difficulty_str = type->get_difficulty_description();
    }
    tmp.emplace_back( difficulty_str );

    std::string eff = get_effect_status();
    if( !eff.empty() ) {
        tmp.emplace_back( string_format( _( "<stat>It is %s.</stat>" ), eff ) );
    }

    bool sees_player = sees( here, pc );
    std::string senses_str = sees_player ? colorize( _( "Can see to your current location" ), c_red ) :
                             colorize( _( "Can't see to your current location" ), c_green );
    tmp.emplace_back( senses_str );

    const std::pair<std::string, nc_color> hp_bar = hp_description( hp, type->hp );
    tmp.emplace_back( colorize( hp_bar.first, hp_bar.second ) );

    const std::string speed_desc = speed_description(
                                       speed_rating(),
                                       has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE ),
                                       type->speed_desc );
    tmp.emplace_back( speed_desc );

    // Print "taming" food information
    if( !type->petfood.food.empty() ) {
        tmp.emplace_back( colorize( _( "Seems to be familiar with people and could be tamed with:" ),
                                    c_light_blue ) );

        for( std::string food_category : type->petfood.food ) {
            std::vector<const itype *> food_items = Item_factory::find( [&]( const itype & t ) {
                return t.use_methods.count( "PETFOOD" ) && t.comestible &&
                       t.comestible->petfood.count( food_category );
            } );
            for( const itype *food_item_type : food_items ) {
                tmp.emplace_back( colorize( food_item_type->nname( 1 ), c_white ) );
            }
        }
    }

    tmp.emplace_back( "--" );
    tmp.emplace_back( string_format( "<dark>%s</dark>", type->get_description() ) );
    tmp.emplace_back( "--" );
    if( !mission_fused.empty() ) {
        // Mission monsters fused into this monster
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
            enumerate_as_string( mission_fused ) );
        tmp.emplace_back( string_format( "<dark>%s</dark>", fused_desc ) );
        tmp.emplace_back( "--" );
    }

    tmp.emplace_back( string_format( _( "It is %s in size." ),
                                     size_names.at( get_size() ) ) );

    std::vector<std::string> types = type->species_descriptions();
    if( type->has_flag( mon_flag_ANIMAL ) ) {
        types.emplace_back( _( "an animal" ) );
    }
    if( !types.empty() ) {
        tmp.emplace_back( string_format( _( "It is %s." ),
                                         enumerate_as_string( types ) ) );
    }

    using flag_description = std::pair<const mon_flag_id, std::string>;
    const auto describe_flags = [this, &tmp](
                                    std::string_view format,
                                    const std::vector<flag_description> &flags_names,
    const std::string &if_empty = "" ) {
        std::string flag_descriptions = enumerate_as_string( flags_names.begin(),
        flags_names.end(), [this]( const flag_description & fd ) {
            return type->has_flag( fd.first ) ? fd.second : "";
        } );
        if( !flag_descriptions.empty() ) {
            tmp.emplace_back( string_format( format, flag_descriptions ) );
        } else if( !if_empty.empty() ) {
            tmp.emplace_back( if_empty );
        }
    };

    using property_description = std::pair<bool, std::string>;
    const auto describe_properties = [&tmp](
                                         std::string_view format,
                                         const std::vector<property_description> &property_names,
    const std::string &if_empty = "" ) {
        std::string property_descriptions = enumerate_as_string( property_names.begin(),
        property_names.end(), []( const property_description & pd ) {
            return pd.first ? pd.second : "";
        } );
        if( !property_descriptions.empty() ) {
            tmp.emplace_back( string_format( format, property_descriptions ) );
        } else if( !if_empty.empty() ) {
            tmp.emplace_back( if_empty );
        }
    };

    describe_flags( _( "It has the following senses: %s." ), {
        {mon_flag_HEARS, pgettext( "Hearing as sense", "hearing" )},
        {mon_flag_SEES, pgettext( "Sight as sense", "sight" )},
        {mon_flag_SMELLS, pgettext( "Smell as sense", "smell" )},
    }, _( "It doesn't have senses." ) );

    describe_properties( _( "It can %s." ), {
        {swims(), pgettext( "Swim as an action", "swim" )},
        {flies(), pgettext( "Fly as an action", "fly" )},
        {can_dig(), pgettext( "Dig as an action", "dig" )},
        {climbs(), pgettext( "Climb as an action", "climb" )}
    } );

    describe_flags( _( "<bad>In fight it can %s.</bad>" ), {
        {mon_flag_GRABS, pgettext( "Grab as an action", "grab" )},
        {mon_flag_VENOM, pgettext( "Poison as an action", "poison" )},
        {mon_flag_PARALYZEVENOM, pgettext( "Paralyze as an action", "paralyze" )}
    } );

    if( !type->has_flag( mon_flag_NOHEAD ) ) {
        tmp.emplace_back( _( "It has a head." ) );
    }

    if( debug_mode ) {
        tmp.emplace_back( "--" );

        tmp.emplace_back( string_format( _( "Current Speed: %1$d" ), get_speed() ) );
        tmp.emplace_back( string_format( _( "Anger: %1$d" ), anger ) );
        tmp.emplace_back( string_format( _( "Friendly: %1$d" ), friendly ) );
        tmp.emplace_back( string_format( _( "Morale: %1$d" ), morale ) );
        if( aggro_character ) {
            tmp.emplace_back( string_format( _( "<color_red>Aggressive towards characters</color>" ) ) );
        }

        const time_duration current_time = calendar::turn - calendar::turn_zero;
        tmp.emplace_back( string_format( _( "Current Time: Turn %1$d  |  Day: %2$d" ),
                                         to_turns<int>( current_time ),
                                         to_days<int>( current_time ) ) );

        tmp.emplace_back( string_format( _( "Upgrade time: %1$d (turns left %2$d) %3$s" ),
                                         upgrade_time,
                                         to_turns<int>( time_duration::from_days( upgrade_time ) - current_time ),
                                         can_upgrade() ? "" : _( "<color_red>(can't upgrade)</color>" ) ) );

        if( !special_attacks.empty() ) {
            std::string sattack_str = string_format( _( "%d special attack(s): " ), special_attacks.size() );
            for( const auto &attack : special_attacks ) {
                sattack_str += string_format( _( "%s, cooldown %d; " ), attack.first.c_str(),
                                              attack.second.cooldown );
            }
            tmp.emplace_back( sattack_str );
        }

        if( baby_timer.has_value() ) {
            tmp.emplace_back( string_format( _( "Reproduce time: %1$d (turns left %2$d) %3$s" ),
                                             to_turn<int>( baby_timer.value() ),
                                             to_turn<int>( baby_timer.value() - current_time ),
                                             reproduces ? "" : _( "<color_red>(can't reproduce)</color>" ) ) );
        }

        if( biosig_timer.has_value() ) {
            tmp.emplace_back( string_format( _( "Biosignature time: %1$d (turns left %2$d) %3$s" ),
                                             to_turn<int>( biosig_timer.value() ),
                                             to_turn<int>( biosig_timer.value()  - current_time ),
                                             biosignatures ? "" : _( "<color_red>(no biosignature)</color>" ) ) );
        }

        if( lifespan_end.has_value() ) {
            tmp.emplace_back( string_format( _( "Lifespan end time: %1$d (turns left %2$d)" ),
                                             to_turn<int>( lifespan_end.value() ),
                                             to_turn<int>( lifespan_end.value() - current_time ) ) );
        } else {
            tmp.emplace_back( "Lifespan end time: n/a <color_yellow>(indefinite)</color>" );
        }

        if( !type->weakpoints.weakpoint_list.empty() ) {
            tmp.emplace_back( colorize( "weakpoints:", c_white ) );
            for( const weakpoint &wp : type->weakpoints.weakpoint_list ) {
                tmp.emplace_back( string_format( "%s - coverage %.3f", wp.id, wp.coverage ) );
            }
        }

        const std::vector<std::reference_wrapper<const effect>> all_effects = get_effects();
        if( !all_effects.empty() ) {
            tmp.emplace_back( "Applied effects:" );
            for( const effect &eff : all_effects ) {
                const std::string is_permanent = eff.is_permanent() ? "(permanent)" : "";
                tmp.emplace_back( string_format( "%s [%d] (%s) %s", eff.get_id().c_str(),
                                                 eff.get_intensity(),
                                                 to_string_writable( eff.get_duration() ),
                                                 is_permanent ) );
            }
        }
    }

    std::vector<std::string> ret;
    ret.reserve( tmp.size() );
    for( const std::string &s : tmp ) {
        ret.emplace_back( replace_colors( s ) );
    }

    return ret;
}

const std::string &monster::symbol() const
{
    return type->sym;
}

nc_color monster::basic_symbol_color() const
{
    return type->color;
}

nc_color monster::symbol_color() const
{
    return color_with_effects();
}

bool monster::is_symbol_highlighted() const
{
    return friendly != 0;
}

nc_color monster::color_with_effects() const
{
    nc_color ret = type->color;
    if( has_effect( effect_beartrap ) || has_effect( effect_stunned ) ||
        has_effect( effect_psi_stunned ) || has_effect( effect_downed ) ||
        has_effect( effect_tied ) ||
        has_effect( effect_lightsnare ) || has_effect( effect_heavysnare ) ) {
        ret = hilite( ret );
    }
    if( has_effect( effect_pacified ) ) {
        ret = invert_color( ret );
    }
    if( has_effect( effect_onfire ) ) {
        ret = red_background( ret );
    }
    return ret;
}
