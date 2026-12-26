#include "legacy_frontends/menus/debug_menu_internal.h"

#include <limits>

#include "domains/systems/try_parse_integer.h"
#include "domains/worldgen/north_america.h"
#include "domains/character/char_health_ops.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "legacy_frontends/input/pending_teleport.h"

namespace debug_menu
{

void spawn_artifact()
{
    map &here = get_map();
    uilist relic_menu;
    std::vector<relic_procgen_id> relic_list;
    for( const relic_procgen_data &elem : relic_procgen_data::get_all() ) {
        relic_list.emplace_back( elem.id );
    }
    relic_menu.text = _( "Choose artifact data:" );
    std::sort( relic_list.begin(), relic_list.end(), localized_compare );
    int menu_ind = 0;
    for( auto &elem : relic_list ) {
        relic_menu.addentry( menu_ind, true, MENU_AUTOASSIGN, elem.c_str() );
        ++menu_ind;
    }
    relic_menu.query();
    int artifact_max_attributes = 0;
    int artifact_power_level = 0;
    bool artifact_is_resonant = false;
    int artifact_max_negative_value = 0;
    if( relic_menu.ret >= 0 && relic_menu.ret < static_cast<int>( relic_list.size() ) ) {
        if( query_int( artifact_max_attributes, false, _( "Enter max attributes:" ) )
            && query_int( artifact_power_level, false, _( "Enter power level:" ) )
            && query_int( artifact_max_negative_value, false, _( "Enter negative power limit:" ) ) ) {
            if( const std::optional<tripoint_bub_ms> center = g->look_around() ) {
                if( query_yn( _( "Is the artifact resonant?" ) ) ) {
                    artifact_is_resonant = true;
                }
                ccb::domains::maps::spawn_artifact( here,  *center, relic_list[relic_menu.ret],
                                                    artifact_max_attributes,
                                                    artifact_power_level, artifact_max_negative_value, artifact_is_resonant );
            }
        }
    }
}

void teleport_short()
{
    const std::optional<tripoint_bub_ms> where = g->look_around();
    const Character &player_character = get_player_character();
    if( !where || *where == player_character.pos_bub() ) {
        return;
    }
    g->place_player( *where );
    const tripoint_bub_ms new_pos( player_character.pos_bub() );
    add_msg( _( "You teleport to point %s." ), new_pos.to_string() );
}

void teleport_long()
{
    const tripoint_abs_omt where( ui::omap::choose_point( _( "Choose a teleport destination." ),
                                  true ) );
    if( where.is_invalid() ) {
        return;
    }
    debug_menu::teleport_to_overmap( where );
}

namespace
{
std::optional<tripoint_abs_omt> query_teleport_coordinates()
{
    const tripoint_abs_omt current = get_player_character().pos_abs_omt();
    const bool geographic = north_america::active();
    string_input_popup_imgui coord_popup( 65, "", _( "Teleport where?" ) );
    if( geographic ) {
        coord_popup.set_text( string_format( "%d,%d", current.x(), current.y() ) );
        coord_popup.set_description( string_format(
                                         _( "Format: x,y (absolute overmap tile coordinates)\nCurrent location: %d,%d" ),
                                         current.x(), current.y() ) + "\n" +
                                     ( north_america::elevation_active( &g->runtime() ) ?
                                       _( "Choose the destination elevation in metres next." ) :
                                       _( "The destination uses local ground level (z = 0)." ) ) );
    } else {
        tripoint_abs_om om_coord;
        point_om_omt om_tile;
        std::tie( om_coord, om_tile ) = project_remain<coords::om>( current );
        coord_popup.set_description( string_format(
                                         _( "Format: %d'%d,%d'%d,%d (current location)\nThe explicit subcoordinates after the ' are optional." ),
                                         om_coord.x(), om_tile.x(), om_coord.y(), om_tile.y(), om_coord.z() ) );
    }
    while( true ) {
        const std::string input = coord_popup.query();
        if( coord_popup.cancelled() || input.empty() ) {
            return std::nullopt;
        }
        if( geographic ) {
            const std::vector<std::string> parts = string_split( input, ',' );
            if( parts.size() != 2 ) {
                popup( _( "Enter x,y as two comma-separated overmap tile coordinates.  Elevation is chosen separately." ) );
                continue;
            }
            const ret_val<int> x = try_parse_integer<int>( parts[0], false );
            const ret_val<int> y = try_parse_integer<int>( parts[1], false );
            if( !x.success() || !y.success() ) {
                popup( !x.success() ? x.str() : y.str() );
                continue;
            }
            // Leave room for the loaded map when projecting to map-square coordinates.
            constexpr int limit = std::numeric_limits<int>::max() / ( 2 * std::max( SEEX, SEEY ) ) -
                                  2 * std::max( OMAPX, OMAPY );
            if( x.value() < -limit || x.value() > limit || y.value() < -limit || y.value() > limit ) {
                popup( _( "These coordinates are outside the supported map range." ) );
                continue;
            }
            return tripoint_abs_omt( x.value(), y.value(), 0 );
        }
        const ret_val<tripoint_abs_omt> result = try_parse_coordinate_abs( input );
        if( result.success() ) {
            return result.value();
        }
        popup( result.str() );
    }
}
} // namespace

void teleport_overmap( bool specific_coordinates )
{
    Character &player_character = get_player_character();
    std::optional<tripoint_abs_omt> where;
    if( specific_coordinates ) {
        where = query_teleport_coordinates();
    } else {
        const std::optional<tripoint_rel_ms> dir_ = choose_direction(
                    _( "Where is the desired overmap?" ) );
        if( !dir_ ) {
            return;
        }
        const tripoint offset = tripoint( OMAPX * dir_->x(), OMAPY * dir_->y(), dir_->z() );
        where = player_character.pos_abs_omt() + offset;
    }
    if( specific_coordinates && where && north_america::elevation_active( &g->runtime() ) ) {
        debug_menu::teleport_to_overmap( *where );
    } else if( !!where ) {
        ccb::legacy_frontends::execute_or_queue_overmap_teleport( *g, *where, true, false );

        const tripoint_abs_om new_pos =
            project_to<coords::om>( player_character.pos_abs_omt() );
        add_msg( _( "You teleport to overmap %s." ), new_pos.to_string() );
    }
}

void teleport_city()
{
    if( north_america::active() ) {
        const std::vector<north_america::place> &places = north_america::cities();
        if( places.empty() ) {
            popup( _( "No North American cities are available." ) );
            return;
        }
        std::vector<std::pair<std::string, std::string>> regions;
        for( const north_america::place &place : places ) {
            const std::pair<std::string, std::string> region( place.country, place.region );
            if( regions.empty() || regions.back() != region ) {
                regions.push_back( region );
            }
        }
        uilist region_menu;
        region_menu.title = _( "Destination state, province, or territory" );
        region_menu.filtering = true;
        for( size_t i = 0; i < regions.size(); ++i ) {
            region_menu.addentry( i, true, MENU_AUTOASSIGN, string_format( "%s — %s",
                                  regions[i].first, regions[i].second ) );
        }
        region_menu.query();
        if( region_menu.ret < 0 || region_menu.ret >= static_cast<int>( regions.size() ) ) {
            return;
        }
        const auto &[country, region] = regions[region_menu.ret];
        uilist city_menu;
        city_menu.title = string_format( _( "Teleport to a city in %s" ), region );
        city_menu.filtering = true;
        for( size_t i = 0; i < places.size(); ++i ) {
            const north_america::place &place = places[i];
            if( place.country == country && place.region == region ) {
                city_menu.addentry( i, true, MENU_AUTOASSIGN, place.name );
            }
        }
        city_menu.query();
        if( city_menu.ret >= 0 && city_menu.ret < static_cast<int>( places.size() ) ) {
            debug_menu::teleport_to_overmap( tripoint_abs_omt( places[city_menu.ret].position, 0 ) );
        }
        return;
    }
    std::vector<city> cities( city::get_all() );
    const auto cities_cmp_population = []( const city & a, const city & b ) {
        return std::tie( a.population, a.name ) > std::tie( b.population, b.name );
    };
    std::sort( cities.begin(), cities.end(), cities_cmp_population );
    uilist cities_menu;
    ui::omap::setup_cities_menu( cities_menu, cities );
    std::optional<city> c = ui::omap::select_city( cities_menu, cities, false );
    if( c.has_value() ) {
        const tripoint_abs_omt where = tripoint_abs_omt(
                                           project_to<coords::omt>( c->pos_om ) + c->pos.raw(), 0 );
        if( north_america::elevation_active( &g->runtime() ) ) {
            debug_menu::teleport_to_overmap( where );
        } else {
            ccb::legacy_frontends::execute_or_queue_overmap_teleport( *g, where, true, false );
        }
    }
}

void spawn_nested_mapgen()
{
    uilist nest_menu;
    std::vector<nested_mapgen_id> nest_ids;
    for( auto &nested : nested_mapgens ) {
        nest_menu.addentry( -1, true, -1, nested.first.str() );
        nest_ids.push_back( nested.first );
    }
    nest_menu.query();
    const int nest_choice = nest_menu.ret;
    if( nest_choice >= 0 && nest_choice < static_cast<int>( nest_ids.size() ) ) {
        const std::optional<tripoint_bub_ms> where = g->look_around();
        if( !where ) {
            return;
        }

        map &here = get_map();
        const tripoint_abs_ms abs_ms( here.get_abs( *where ) );
        const tripoint_abs_omt abs_omt = project_to<coords::omt>( abs_ms );
        const tripoint_abs_sm abs_sub = project_to<coords::sm>( abs_ms );

        map target_map;
        target_map.bind_world( &g->runtime() );
        target_map.load( abs_sub, true );
        const tripoint_bub_ms local_ms = target_map.get_bub( abs_ms );
        mapgendata md( abs_omt, target_map, 0.0f, calendar::turn, nullptr );
        const auto &ptr = nested_mapgens[nest_ids[nest_choice]].funcs().pick( rng_bits() );
        if( ptr == nullptr ) {
            return;
        }
        ( *ptr )->nest( md, tripoint_rel_ms( local_ms.x(), local_ms.y(), 0 ), "debug menu" );
        target_map.save();
        g->load_npcs();
        here.invalidate_map_cache( here.get_abs_sub().z() );
    }
}

void control_npc_menu()
{
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        ccb::domains::character::control_npc_menu( get_avatar(), true );
    } );
}

void character_edit_stats_menu( Character &you )
{
    uilist smenu;
    smenu.addentry( 0, true, 'S', "%s: %d", _( "Base strength" ), you.get_str_base() );
    smenu.addentry( 1, true, 'D', "%s: %d", _( "Base dexterity" ), you.get_dex_base() );
    smenu.addentry( 2, true, 'I', "%s: %d", _( "Base intelligence" ), you.get_int_base() );
    smenu.addentry( 3, true, 'P', "%s: %d", _( "Base perception" ), you.get_per_base() );
    smenu.query();

    int value = -1;
    if( query_int( value, true, _( "Set the base stat to?" ) ) && value >= 0 ) {
        switch( smenu.ret ) {
            case 0:
                you.set_str_base( value );
                break;
            case 1:
                you.set_dex_base( value );
                break;
            case 2:
                you.set_int_base( value );
                break;
            case 3:
                you.set_per_base( value );
                break;
            default:
                break;
        }
        you.reset_stats();
    }
}

namespace
{

std::string build_needs_summary( const Character &you )
{
    std::pair<std::string, nc_color> hunger_pair = display::hunger_text_color( you );
    std::pair<std::string, nc_color> thirst_pair = display::thirst_text_color( you );
    std::pair<std::string, nc_color> sleepiness_pair = display::sleepiness_text_color( you );
    std::pair<std::string, nc_color> weariness_pair = display::weariness_text_color( you );

    std::stringstream data;
    data << string_format( _( "Hunger: %d  %s" ), you.get_hunger(), colorize( hunger_pair.first,
                           hunger_pair.second ) ) << std::endl;
    data << string_format( _( "Thirst: %d  %s" ), you.get_thirst(), colorize( thirst_pair.first,
                           thirst_pair.second ) ) << std::endl;
    data << string_format( _( "Sleepiness: %d  %s" ), you.get_sleepiness(),
                           colorize( sleepiness_pair.first,
                                     sleepiness_pair.second ) ) << std::endl;
    data << string_format( _( "Weariness: %d  %s" ), ccb::domains::character::weariness( you ),
                           colorize( weariness_pair.first, weariness_pair.second ) ) << std::endl;
    data << std::endl;
    data << _( "Stored kcal: " ) << you.get_stored_kcal() << std::endl;
    data << _( "Total kcal: " ) << you.get_stored_kcal() + you.metabolism().stomach.get_calories() +
         you.metabolism().guts.get_calories() << std::endl;
    data << std::endl;
    data << _( "Stomach contents" ) << std::endl;
    data << _( "  Total volume: " ) << vol_to_string( you.metabolism().stomach.contains() ) <<
         std::endl;
    data << _( "  Water volume: " ) << vol_to_string( you.metabolism().stomach.get_water() ) <<
         std::endl;
    data << string_format( _( "  kcal: %d" ), you.metabolism().stomach.get_calories() ) << std::endl;
    data << std::endl;
    data << _( "Gut contents" ) << std::endl;
    data << _( "  Total volume: " ) << vol_to_string( you.metabolism().guts.contains() ) << std::endl;
    data << _( "  Water volume: " ) << vol_to_string( you.metabolism().guts.get_water() ) << std::endl;
    data << string_format( _( "  kcal: %d" ), you.metabolism().guts.get_calories() ) << std::endl;
    return data.str();
}

void apply_needs_menu_choice( Character &you, int choice, int vitamin_entry_base )
{
    int value = 0;
    switch( choice ) {
        case 0:
            value = you.get_hunger();
            if( query_int( value, true, _( "Set hunger to?" ) ) ) {
                you.set_hunger( value );
            }
            break;
        case 1:
            value = you.get_stored_kcal();
            if( query_int( value, true, _( "Set stored kcal to?" ) ) ) {
                you.set_stored_kcal( value );
            }
            break;
        case 2:
            value = you.metabolism().stomach.get_calories();
            if( query_int( value, true, _( "Set stomach kcal to?" ) ) ) {
                you.metabolism().stomach.mod_calories( value - you.metabolism().stomach.get_calories() );
            }
            break;
        case 3:
            value = you.metabolism().guts.get_calories();
            if( query_int( value, true, _( "Set gut kcal to?" ) ) ) {
                you.metabolism().guts.mod_calories( value - you.metabolism().guts.get_calories() );
            }
            break;
        case 4:
            value = you.get_thirst();
            if( query_int( value, true, _( "Set thirst to?" ) ) ) {
                you.set_thirst( value );
            }
            break;
        case 5:
            value = you.get_sleepiness();
            if( query_int( value, true, _( "Set sleepiness to?" ) ) ) {
                you.set_sleepiness( value );
            }
            break;
        case 6:
            value = you.get_sleep_deprivation();
            if( query_int( value, true, _( "Set sleep deprivation to?" ) ) ) {
                you.set_sleep_deprivation( value );
            }
            break;
        case 7:
            value = ccb::domains::character::weariness( you );
            if( query_int( value, true, _( "Set weariness to?" ) ) ) {
                you.metabolism().activity_history.weary_clear();
            }
            break;
        case 8:
            value = you.metabolism().activity_history.debug_get_tracker();
            if( query_int( value, true, _( "Set weariness tracker to?" ) ) ) {
                you.metabolism().activity_history.debug_set_tracker( value );
            }
            break;
        case 9:
            ccb::domains::character::initialize_stomach_contents( you );
            you.set_hunger( 0 );
            you.set_thirst( 0 );
            you.set_sleepiness( 0 );
            you.set_sleep_deprivation( 0 );
            you.set_stored_kcal( you.get_healthy_kcal() );
            you.metabolism().activity_history.weary_clear();
            break;
        case 10:
            you.metabolism().stomach.empty();
            you.metabolism().guts.empty();
            break;
        default: {
            const auto &vits = vitamin::all();
            if( choice >= vitamin_entry_base &&
                choice < vitamin_entry_base + static_cast<int>( vits.size() ) ) {
                const vitamin &vit = *std::next( vits.begin(), choice - vitamin_entry_base );
                value = you.vitamin_get( vit.id );
                if( query_int( value, true, _( "Set %s to?" ), vit.name() ) ) {
                    ccb::domains::character::vitamin_set( you,  vit.id, value );
                }
            }
            break;
        }
    }
}

} // namespace

void character_edit_needs_menu( Character &you )
{
    uilist smenu;
    smenu.text = build_needs_summary( you );
    smenu.addentry( 0, true, 'h', "%s: %d", _( "Hunger" ), you.get_hunger() );
    smenu.addentry( 1, true, 's', "%s: %d", _( "Stored kcal" ), you.get_stored_kcal() );
    smenu.addentry( 2, true, 'S', "%s: %d", _( "Stomach kcal" ),
                    you.metabolism().stomach.get_calories() );
    smenu.addentry( 3, true, 'G', "%s: %d", _( "Gut kcal" ), you.metabolism().guts.get_calories() );
    smenu.addentry( 4, true, 't', "%s: %d", _( "Thirst" ), you.get_thirst() );
    smenu.addentry( 5, true, 'f', "%s: %d", _( "Sleepiness" ), you.get_sleepiness() );
    smenu.addentry( 6, true, 'd', "%s: %d", _( "Sleep Deprivation" ), you.get_sleep_deprivation() );
    smenu.addentry( 7, true, 'w', "%s: %d", _( "Weariness" ),
                    ccb::domains::character::weariness( you ) );
    smenu.addentry( 8, true, 'W', "%s: %d", _( "Weariness tracker" ),
                    you.metabolism().activity_history.debug_get_tracker() );
    smenu.addentry( 9, true, 'a', _( "Reset all basic needs" ) );
    smenu.addentry( 10, true, 'e', _( "Empty stomach and guts" ) );

    const auto &vits = vitamin::all();
    const int vitamin_entry_base = 11;
    int vitamin_idx = 0;
    for( const vitamin &v : vits ) {
        smenu.addentry( vitamin_entry_base + vitamin_idx, true, 0, _( "%s: daily %d, overall %d" ),
                        v.name(), ccb::domains::character::get_daily_vitamin( you,  v.id ), you.vitamin_get( v.id ) );
        ++vitamin_idx;
    }
    smenu.query();
    apply_needs_menu_choice( you, smenu.ret, vitamin_entry_base );
}

void character_edit_hp_menu( Character &you )
{
    uilist smenu;
    int pos = 0;
    char hotkey = 'a';
    std::vector<bodypart_id> part_ids = you.get_all_body_parts( get_body_part_flags::only_main );
    for( bodypart_id part_id : part_ids ) {
        smenu.addentry( pos, true, hotkey, "%s: %d", part_id->name, you.get_part_hp_cur( part_id ) );
        pos++;
        hotkey++;
    }
    smenu.addentry( pos, true, hotkey, "%s: %d-%d", _( "All" ),
                    ccb::domains::character::get_lowest_hp( you ),
                    ccb::domains::character::get_highest_hp( you ) );
    part_ids.emplace_back( bodypart_str_id::NULL_ID().id() );
    smenu.query();
    bodypart_str_id bp = body_part_no_a_real_part;
    bool all_select = false;

    if( smenu.ret > static_cast<int>( part_ids.size() ) || smenu.ret < 0 ) {
        return;
    }
    bp = part_ids.at( smenu.ret ).id();
    if( bp == bodypart_str_id::NULL_ID() ) {
        all_select = true;
    }

    if( bp.is_valid() && bp != bodypart_str_id::NULL_ID() ) {
        int value = you.get_part_hp_cur( bp.id() );
        if( query_int( value, true, _( "Set the hitpoints to?" ) ) &&
            value >= 0 )  {
            you.set_part_hp_cur( bp.id(), value );
            you.reset_stats();
        }
    } else if( all_select ) {
        int value = ccb::domains::character::get_lowest_hp( you );
        if( query_int( value, true, _( "Set the hitpoints to?  Current highest %d, Current lowest:" ),
                       ccb::domains::character::get_highest_hp( you ) ) && value >= 0 ) {
            for( bodypart_id part_id : you.get_all_body_parts( get_body_part_flags::only_main ) ) {
                you.set_part_hp_cur( part_id, value );
            }
            you.reset_stats();
        }
    }
}

void character_edit_opinion_menu( npc *np )
{
    uilist smenu;
    smenu.addentry( 0, true, 't', "%s: %d", _( "trust" ), np->op_of_u.trust );
    smenu.addentry( 1, true, 'f', "%s: %d", _( "fear" ), np->op_of_u.fear );
    smenu.addentry( 2, true, 'v', "%s: %d", _( "value" ), np->op_of_u.value );
    smenu.addentry( 3, true, 'a', "%s: %d", _( "anger" ), np->op_of_u.anger );
    smenu.addentry( 4, true, 'o', "%s: %d", _( "owed" ), np->op_of_u.owed );
    smenu.addentry( 5, true, 's', "%s: %d", _( "sold" ), np->op_of_u.sold );

    smenu.query();
    int value;
    switch( smenu.ret ) {
        case 0:
            value = np->op_of_u.trust;
            if( query_int( value, true, _( "Set trust to?" ) ) ) {
                np->op_of_u.trust = value;
            }
            break;
        case 1:
            value = np->op_of_u.fear;
            if( query_int( value, true, _( "Set fear to?" ) ) ) {
                np->op_of_u.fear = value;
            }
            break;
        case 2:
            value = np->op_of_u.value;
            if( query_int( value, true, _( "Set value to?" ) ) ) {
                np->op_of_u.value = value;
            }
            break;
        case 3:
            value = np->op_of_u.anger;
            if( query_int( value, true, _( "Set anger to?" ) ) ) {
                np->op_of_u.anger = value;
            }
            break;
        case 4:
            value = np->op_of_u.owed;
            if( query_int( value, true, _( "Set owed to?" ) ) ) {
                np->op_of_u.owed = value;
            }
            break;
        case 5:
            value = np->op_of_u.sold;
            if( query_int( value, true, _( "Set sold to?" ) ) ) {
                np->op_of_u.sold = value;
            }
            break;
    }
}

void character_edit_personality_menu( npc *np )
{
    uilist smenu;
    smenu.addentry( 0, true, 'h', "%s: %d", _( "aggression" ), np->personality.aggression );
    smenu.addentry( 1, true, 's', "%s: %d", _( "bravery" ), np->personality.bravery );
    smenu.addentry( 2, true, 't', "%s: %d", _( "collector" ), np->personality.collector );
    smenu.addentry( 3, true, 'f', "%s: %d", _( "altruism" ), np->personality.altruism );

    smenu.query();
    int value;
    switch( smenu.ret ) {
        case 0:
            value = static_cast<unsigned char>( np->personality.aggression );
            if( query_int( value, true, _( "Set aggression to?" ) ) ) {
                np->personality.aggression = value;
            }
            break;
        case 1:
            value = static_cast<unsigned char>( np->personality.bravery );
            if( query_int( value, true, _( "Set bravery to?" ) ) ) {
                np->personality.bravery = value;
            }
            break;
        case 2:
            value = static_cast<unsigned char>( np->personality.collector );
            if( query_int( value, true, _( "Set collector to?" ) ) ) {
                np->personality.collector = value;
            }
            break;
        case 3:
            value = static_cast<unsigned char>( np->personality.altruism );
            if( query_int( value, true, _( "Set altruism to?" ) ) ) {
                np->personality.altruism = value;
            }
            break;
    }
}

void character_edit_desc_menu( Character &you )
{
    uilist smenu;
    std::string current_bloodt = io::enum_to_string( you.body_state().my_blood_type ) +
                                 ( you.body_state().blood_rh_factor ? "+" :
                                   "-" );
    smenu.text = _( "Select a value and press enter to change it." );
    if( &you == &get_avatar() ) {
        smenu.addentry( 0, true, 's', "%s: %s", _( "Current save file name" ),
                        ccb::domains::character::get_save_id( get_avatar() ) );
    }
    smenu.addentry( 1, true, 'n', "%s: %s", _( "Current pre-Cataclysm name" ), you.identity().name );
    smenu.addentry( 2, true, 'a', "%s: %d", _( "Current age" ),
                    ccb::domains::character::base_age( you ) );
    smenu.addentry( 3, true, 'h', "%s: %d", _( "Current height in cm" ),
                    ccb::domains::character::base_height( you ) );
    smenu.addentry( 4, true, 'b', "%s: %s", _( "Current blood type" ), current_bloodt );
    smenu.query();
    switch( smenu.ret ) {
        case 0: {
            std::string filterstring = ccb::domains::character::get_save_id( get_avatar() );
            string_input_popup_imgui popup( 85, filterstring );
            popup.set_label( _( "Rename save file (WARNING: this will duplicate the save):" ) );
            filterstring = popup.query();
            if( !popup.cancelled() ) {
                ccb::domains::character::set_save_id( get_avatar(), filterstring );
            }
        }
        break;
        case 1: {
            std::string filterstring = you.identity().name;
            string_input_popup_imgui popup( 85, filterstring );
            popup.set_label( _( "Rename character:" ) );
            filterstring = popup.query();
            if( !popup.cancelled() ) {
                you.identity().name = filterstring;
            }
        }
        break;
        case 2: {
            int result = ccb::domains::character::base_age( you );
            if( query_int( result, true, _( "Enter age in years.  Minimum %d, maximum %d" ), CHARACTER_AGE_MIN,
                           CHARACTER_AGE_MAX ) && result > 0 ) {
                ccb::domains::character::set_base_age( you,  clamp( result, CHARACTER_AGE_MIN,
                                                       CHARACTER_AGE_MAX ) );
            }
        }
        break;
        case 3: {
            int result = ccb::domains::character::base_height( you );
            if( query_int( result, true, _( "Enter height in centimeters.  Minimum %d, maximum %d" ),
                           ccb::domains::character::min_height(), Character::max_height() ) && result > 0 ) {
                ccb::domains::character::set_base_height( you,  clamp( result,
                        ccb::domains::character::min_height(), Character::max_height() ) );
            }
        }
        break;
        case 4: {
            uilist btype;
            btype.text = _( "Select blood type" );
            btype.addentry( static_cast<int>( blood_type::blood_O ), true, '1', "O" );
            btype.addentry( static_cast<int>( blood_type::blood_A ), true, '2', "A" );
            btype.addentry( static_cast<int>( blood_type::blood_B ), true, '3', "B" );
            btype.addentry( static_cast<int>( blood_type::blood_AB ), true, '4', "AB" );
            btype.query();
            if( btype.ret < 0 ) {
                break;
            }
            uilist bfac;
            bfac.text = _( "Select Rh factor" );
            bfac.addentry( 0, true, '-', _( "negative" ) );
            bfac.addentry( 1, true, '+', _( "positive" ) );
            bfac.query();
            if( bfac.ret < 0 ) {
                break;
            }
            you.body_state().my_blood_type = static_cast<blood_type>( btype.ret );
            you.body_state().blood_rh_factor = static_cast<bool>( bfac.ret );
            break;
        }
    }
}

faction *select_faction()
{
    std::vector<faction *> factions;
    for( const auto &elem : g->sim_world().faction_manager_ptr->all() ) {
        factions.push_back( g->sim_world().faction_manager_ptr->get( elem.first ) );
    }

    if( factions.empty() ) {
        return nullptr;
    }

    uilist factionlist;
    int facnum = 0;
    for( const faction *faction : factions ) {
        factionlist.addentry( facnum++, true, MENU_AUTOASSIGN, "%s", faction->get_name() );
    }

    factionlist.query();
    if( factionlist.ret < 0 || static_cast<size_t>( factionlist.ret ) >= factions.size() ) {
        return nullptr;
    }

    return factions[factionlist.ret];
}


} // namespace debug_menu
