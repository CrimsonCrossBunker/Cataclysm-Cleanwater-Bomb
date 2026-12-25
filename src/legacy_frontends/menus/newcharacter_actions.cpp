#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace
{

bool confirm_character_action( const std::string_view title,
                               const std::string &message,
                               const std::string &confirm_label,
                               const bool danger )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return adaptive_imgui_dialog::confirm( std::string( title ), message, confirm_label,
                                               _( "Cancel" ), danger );
    }
#endif
    ( void )title;
    ( void )confirm_label;
    ( void )danger;
    return query_yn( message );
}

void mod_stat_base( avatar &you, int mod_value )
{
    character_stat selected_stat = static_cast<character_stat>( cc_uistate.selected_stat_index );
    const int maximum = character_creation_stat_max( cc_uistate.pool );
    cc_uistate.stats[cc_uistate.selected_stat_index] = std::clamp(
                cc_uistate.stats[cc_uistate.selected_stat_index] + mod_value,
                CHARACTER_STAT_MIN, maximum );
    set_stat_base( you, selected_stat, cc_uistate.stats[cc_uistate.selected_stat_index] );
}

void mod_skill( avatar &you, int mod_value )
{
    const skill_id selected_skill = cc_uistate.get_selected_skill();
    const int current_level = you.get_skill_level( selected_skill );
    if( ( current_level == MIN_SKILL && mod_value < 0 ) ||
        ( current_level == MAX_SKILL && mod_value > 0 ) ) {
        return;
    }
    const int new_level = character_creation_adjust_skill( cc_uistate.pool, current_level,
                          mod_value );
    you.set_skill_level( selected_skill, new_level );
    you.set_knowledge_level( selected_skill, new_level );
}

void finish_character_creation( avatar &you )
{
    std::string query = _( "Are you finished creating your character?" );
    const std::map<rating_category, OP_level> ratings =
        player_difficulty::getInstance().get_ratings();
    for( const auto &rating : ratings ) {
        query += "\n";
        //~ A character creation rating, for example "Defense: overpowered".
        query += string_format( _( "%1$s: %2$s" ),
                                io::enum_to_string( rating.first ),
                                player_difficulty::format_text_for( rating.second ) );
    }
    if( you.identity().name.empty() ) {
        query += "\n\n" + std::string( _( "Your name will be randomly generated." ) );
    }
    if( confirm_character_action( _( "Finish Character" ), query, _( "Finish" ), false ) ) {
        if( you.identity().name.empty() ) {
            ccb::domains::character::pick_name( you );
        }
        cc_uistate.finished_character_creator = true;
    }
}

void randomize_char_description( avatar &you )
{
    const bool gender_selection = one_in( 2 );
    you.set_gender( gender_selection, false );
    set_chargen_outfit_gender( you, one_in( 10 ) ? !gender_selection : gender_selection );
    if( !MAP_SHARING::isSharing() ) {
        ccb::domains::character::pick_name( you );
    }
    ccb::domains::character::set_base_age( you, rng( CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
    ccb::domains::character::randomize_height( you );
    ccb::domains::character::randomize_blood( you );
    ccb::domains::character::randomize_heartrate( you );
}

void handle_choose_city_action( avatar &you )
{
    std::vector<city> cities( city::get_all() );
    const auto cities_cmp_population = []( const city & a, const city & b ) {
        return std::tie( a.population, a.name ) > std::tie( b.population, b.name );
    };
    std::sort( cities.begin(), cities.end(), cities_cmp_population );
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> city_entries;
        city_entries.reserve( cities.size() + 1 );
        city_entries.push_back( { _( "Random" ), _( "Let the game choose a starting city." ),
                                  true, false } );
        int initial_selection = 0;
        for( size_t index = 0; index < cities.size(); ++index ) {
            const city &candidate = cities[index];
            city_entries.push_back( { candidate.name,
                                      string_format( _( "Population: %d" ), candidate.population ),
                                      true, false } );
            if( you.identity().starting_city && you.identity().starting_city->name == candidate.name &&
                you.identity().starting_city->pos_om == candidate.pos_om ) {
                initial_selection = static_cast<int>( index ) + 1;
            }
        }
        const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                _( "Starting City" ), city_entries,
                                                std::string(), initial_selection );
        if( selected && *selected == 0 ) {
            you.identity().starting_city.reset();
            you.identity().world_origin.reset();
        } else if( selected ) {
            const city &chosen = cities[*selected - 1];
            you.identity().starting_city = chosen;
            you.identity().world_origin = chosen.pos_om;
        }
        return;
    }
#endif
    uilist cities_menu;
    ui::omap::setup_cities_menu( cities_menu, cities );
    std::optional<city> c = ui::omap::select_city( cities_menu, cities, false );
    if( c.has_value() ) {
        you.identity().starting_city = c;
        you.identity().world_origin = c->pos_om;
    }
}

void handle_choose_location_action( avatar &you )
{
    int selected_location_index = -1;
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> location_entries;
        std::vector<int> location_ids;
        location_entries.push_back( { _( "Random location" ),
                                      string_format( n_gettext( "%d variant", "%d variants",
                                              get_scenario()->start_location_targets_count() ),
                                              get_scenario()->start_location_targets_count() ),
                                      true, false } );
        location_ids.push_back( RANDOM_START_LOC_ENTRY );
        int initial_selection = 0;
        for( const start_location &loc : start_locations::get_all() ) {
            if( !get_scenario()->allowed_start( loc.id ) ) {
                continue;
            }
            location_entries.push_back( { loc.name(),
                                          string_format( n_gettext( "%d variant", "%d variants",
                                                  loc.targets_count() ), loc.targets_count() ),
                                          true, false } );
            location_ids.push_back( loc.id.id().to_i() );
            if( !you.identity().random_start_location && loc.id == you.identity().start_location ) {
                initial_selection = static_cast<int>( location_ids.size() ) - 1;
            }
        }
        const std::optional<int> location_choice = adaptive_imgui_dialog::select(
                    _( "Starting Location" ), location_entries, std::string(), initial_selection );
        selected_location_index = location_choice ? location_ids[*location_choice] : -1;
    } else
#endif
    {
        selected_location_index = choose_location( you );
    }
    if( selected_location_index == RANDOM_START_LOC_ENTRY ) {
        you.identity().random_start_location = true;
    } else if( selected_location_index >= 0 ) {
        for( const start_location &loc : start_locations::get_all() ) {
            if( loc.id.id().to_i() == selected_location_index ) {
                you.identity().random_start_location = false;
                you.identity().start_location = loc.id;
                break;
            }
        }
    }
}

void cycle_blood_type( avatar &you )
{
    if( !you.body_state().blood_rh_factor ) {
        you.body_state().blood_rh_factor = true;
        return;
    }
    const int next_type = static_cast<int>( you.body_state().my_blood_type ) + 1;
    if( static_cast<blood_type>( next_type ) < blood_type::blood_acid ) {
        you.body_state().my_blood_type = static_cast<blood_type>( next_type );
    } else {
        you.body_state().my_blood_type = static_cast<blood_type>( 0 );
    }
    you.body_state().blood_rh_factor = false;
}

bool handle_char_desc_action( avatar &you, const std::string &action )
{
    if( action == "RANDOMIZE_CHAR_NAME" ) {
        // Don't allow random names when sharing maps.
        // We don't need to check at the top as you won't be able to edit the name
        if( !MAP_SHARING::isSharing() ) {
            ccb::domains::character::pick_name( you );
        }
        return true;
    }
    if( action == "RANDOMIZE_CHAR_DESCRIPTION" ) {
        randomize_char_description( you );
        return true;
    }
    if( action == "CHANGE_GENDER" ) {
        you.set_gender( !you.get_gender(), false );
        return true;
    }
    if( action == "CHANGE_OUTFIT" ) {
        set_chargen_outfit_gender( you, !ccb::legacy_frontends::menus::newcharacter_detail::outfit );
        return true;
    }
    if( action == "CHANGE_NAME" ) {
        string_input_popup_imgui popup( 60, you.identity().name );
        popup.set_description( _( "Enter name.  Cancel to delete all." ) );
        popup.set_max_input_length( NAME_CHARACTER_LIMIT );
        you.identity().name = popup.query();
        return true;
    }
    if( action == "CHANGE_AGE" ) {
        const int age_current = ccb::domains::character::base_age( you );
        number_input_popup<int> age_query( 0, age_current,
                                           string_format( _( "Enter age in years.  Minimum %d, maximum %d" ),
                                                   CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
        const int age_result = age_query.query();
        if( age_result != age_current ) {
            ccb::domains::character::set_base_age( you, clamp( age_result, CHARACTER_AGE_MIN,
                                                   CHARACTER_AGE_MAX ) );
        }
        return true;
    }
    if( action == "CHANGE_HEIGHT" ) {
        const int height_current = ccb::domains::character::base_height( you );
        const int min_allowed_height = ccb::domains::character::min_height();
        const int max_allowed_height = Character::max_height();
        number_input_popup<int> height_query( 0, height_current,
                                              string_format( _( "Enter height in centimeters.  Minimum %d, maximum %d" ),
                                                      min_allowed_height, max_allowed_height ) );
        const int height_result = height_query.query();
        if( height_result != height_current ) {
            ccb::domains::character::set_base_height( you,  clamp( height_result, min_allowed_height,
                    max_allowed_height ) );
        }
        return true;
    }
    if( action == "CHANGE_BLOOD_TYPE" ) {
        cycle_blood_type( you );
        return true;
    }
    return false;
}

bool handle_world_start_action( avatar &you, const std::string &action )
{
    if( action == "CHANGE_START_OF_CATACLYSM" ) {
        const scenario *scen = get_scenario();
        scen->change_start_of_cataclysm( calendar_ui::select_time_point( scen->start_of_cataclysm(),
                                         _( "Select cataclysm start date" ), calendar_ui::granularity::hour, true ) );
        return true;
    }
    if( action == "CHANGE_START_OF_GAME" ) {
        const scenario *scen = get_scenario();
        scen->change_start_of_game( calendar_ui::select_time_point( scen->start_of_game(),
                                    _( "Select game start date" ), calendar_ui::granularity::hour, true,
                                    scen->start_of_cataclysm() ) );
        return true;
    }
    if( action == "RESET_CALENDAR" ) {
        get_scenario()->reset_calendar();
        return true;
    }
    if( action == "CHOOSE_CITY" && north_america::offer_starting_city() ) {
        char_creation::choose_north_american_city( you );
        return true;
    }
    if( action == "CHOOSE_CITY" && !city::get_all().empty() ) {
        handle_choose_city_action( you );
        return true;
    }
    if( action == "CHOOSE_LOCATION" ) {
        handle_choose_location_action( you );
        return true;
    }
    if( action == "TOGGLE_START_OUTSKIRTS" ) {
        you.identity().start_outskirts = !you.identity().start_outskirts;
        return true;
    }
    return false;
}

void confirm_points_tab( int uilist_returned )
{
    cc_uistate.selected_pool_index = uilist_returned;
    const pool_type selected_pool = cc_uistate.get_selected_pool();
    cc_uistate.pool = selected_pool;
    if( cc_uistate.compatibility_pool && selected_pool != *cc_uistate.compatibility_pool ) {
        cc_uistate.compatibility_pool.reset();
        cc_uistate.sorted_pools = cc_uistate.allowed_pools;
        cc_uistate.selected_pool_index = std::distance(
                                             cc_uistate.sorted_pools.begin(),
                                             std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(),
                                                     selected_pool ) );
    }
}

bool confirm_scenario_tab( avatar &u, int uilist_returned )
{
    cc_uistate.selected_scenario_index = uilist_returned;
    const scenario *selected_scenario = cc_uistate.get_selected_scenario();
    const ret_val<void> can_pick = selected_scenario->can_pick();
    const scenario_sorter sorter{ true, u.get_gender(), cities_enabled() };
    if( !can_pick.success() ) {
        popup( can_pick.str() );
        return false;
    }
    if( selected_scenario->has_flag( "CITY_START" ) && !sorter.cities_enabled ) {
        return false;
    }
    reset_scenario( u, selected_scenario );
    cc_uistate.recalc_professions = true;
    cc_uistate.recalc_hobbies = true;
    cc_uistate.recalc_traits = true;
    return true;
}

bool confirm_profession_tab( avatar &u, int uilist_returned )
{
    cc_uistate.selected_profession_index = uilist_returned;
    const profession_id selected_profession = cc_uistate.get_selected_profession();
    const ret_val<void> can_pick = selected_profession->can_pick();
    if( !can_pick.success() ) {
        popup( can_pick.str() );
        return false;
    }
    for( const trait_and_var &old : u.identity().prof->get_locked_traits() ) {
        ccb::domains::character::toggle_trait_deps( u, old.trait );
    }
    u.identity().prof = &*selected_profession;
    for( const trait_and_var &new_trait : selected_profession->get_locked_traits() ) {
        if( !ccb::domains::character::has_conflicting_trait( u, new_trait.trait ) ) {
            continue;
        }
        for( const trait_id &suspect_trait : u.get_mutations() ) {
            if( are_conflicting_traits( new_trait.trait, suspect_trait ) ) {
                popup( _( "Your trait %1$s has been removed since it conflicts with the %2$s's %3$s trait." ),
                       u.mutation_name( suspect_trait ),
                       u.identity().prof->gender_appropriate_name( u.get_gender() ), new_trait.name() );
                ccb::domains::character::toggle_trait_deps( u, suspect_trait );
            }
        }
    }
    ccb::domains::character::add_traits( u );
    cc_uistate.recalc_hobbies = true;
    cc_uistate.recalc_traits = true;
    cc_uistate.cached_profession_inventory.clear();
    return true;
}

bool confirm_background_tab( avatar &u )
{
    if( !cc_uistate.hobby_conflict_check( u ) ) {
        return false;
    }
    const profession *selected_hobby = &*cc_uistate.get_selected_hobby();
    bool enabling = false;
    if( u.identity().hobbies.count( selected_hobby ) == 0 ) {
        u.identity().hobbies.insert( selected_hobby );
        enabling = true;
    } else {
        u.identity().hobbies.erase( selected_hobby );
    }
    for( const trait_and_var &cur : selected_hobby->get_locked_traits() ) {
        const trait_id &trait = cur.trait;
        if( enabling ) {
            if( !u.has_trait( trait ) ) {
                ccb::domains::character::toggle_trait_deps( u, trait );
            }
            continue;
        }
        int from_other_hobbies = u.identity().prof->is_locked_trait( trait ) ? 1 : 0;
        for( const profession *hby : u.identity().hobbies ) {
            if( hby->ident() != selected_hobby->ident() && hby->is_locked_trait( trait ) ) {
                from_other_hobbies++;
            }
        }
        if( from_other_hobbies == 0 ) {
            ccb::domains::character::toggle_trait_deps( u, trait );
        }
    }
    cc_uistate.recalc_traits = true;
    cc_uistate.recalc_hobbies_taken = true;
    cc_uistate.recalc_hobbies_taken_list( u );
    return true;
}

void confirm_stats_tab( avatar &u )
{
    const int selected_stat_index = cc_uistate.selected_stat_index;
    const character_stat selected_stat = static_cast<character_stat>( selected_stat_index );
    const int stat_queried = cc_uistate.stats[selected_stat_index];
    const int maximum = character_creation_stat_max( cc_uistate.pool );
    number_input_popup<int> stat_query( 0, stat_queried,
                                        string_format( _( "Set new %s (between %d and %d):" ),
                                                _( io::enum_to_full_string( selected_stat ) ),
                                                CHARACTER_STAT_MIN, maximum ) );
    const int stat_result_clamped = std::clamp( stat_query.query(), CHARACTER_STAT_MIN, maximum );
    if( stat_result_clamped != stat_queried ) {
        set_stat_base( u, selected_stat, stat_result_clamped );
        cc_uistate.stats[selected_stat_index] = stat_result_clamped;
    }
}

int compute_existing_trait_removal( avatar &u, const trait_id &cur_trait )
{
    if( !cur_trait->variants.empty() ) {
        const mutation_variant *rval = char_creation::variant_trait_selection_menu( cur_trait );
        if( rval == nullptr ) {
            return -1;
        }
        ccb::domains::character::set_mut_variant( u,  cur_trait, rval );
        return 0;
    }
    int inc_type = -1;
    if( get_scenario()->is_locked_trait( cur_trait ) ) {
        inc_type = 0;
        popup( _( "Your scenario of %s prevents you from removing this trait." ),
               get_scenario()->gender_appropriate_name( u.get_gender() ) );
    } else if( u.identity().prof->is_locked_trait( cur_trait ) ) {
        inc_type = 0;
        popup( _( "Your profession of %s prevents you from removing this trait." ),
               u.identity().prof->gender_appropriate_name( u.get_gender() ) );
    }
    for( const profession *hobbies : u.identity().hobbies ) {
        if( hobbies->is_locked_trait( cur_trait ) ) {
            inc_type = 0;
            popup( _( "Your background of %s prevents you from removing this trait." ),
                   hobbies->gender_appropriate_name( u.get_gender() ) );
        }
    }
    return inc_type;
}

int compute_new_trait_addition( const avatar &u, const trait_id &cur_trait, std::string &variant )
{
    const std::vector<bionic_id> cbms_blocking_trait =
        bionics_cancelling_trait( u.identity().prof->CBMs(), cur_trait );
    const std::unordered_set<trait_id> conflicting_traits =
        ccb::domains::character::get_conflicting_traits( u, cur_trait );
    if( !conflicting_traits.empty() ) {
        std::vector<std::string> conflict_names;
        conflict_names.reserve( conflicting_traits.size() );
        for( const trait_id &trait : conflicting_traits ) {
            conflict_names.emplace_back( u.mutation_name( trait ) );
        }
        popup( _( "You already picked some conflicting traits: %s." ),
               enumerate_as_string( conflict_names ) );
        return 0;
    }
    if( get_scenario()->is_forbidden_trait( cur_trait ) ) {
        popup( _( "The scenario you picked prevents you from taking this trait!" ) );
        return 0;
    }
    if( u.identity().prof->is_forbidden_trait( cur_trait ) ) {
        popup( _( "Your profession of %s prevents you from taking this trait." ),
               u.identity().prof->gender_appropriate_name( u.get_gender() ) );
        return 0;
    }
    if( !cbms_blocking_trait.empty() ) {
        std::vector<std::string> conflict_names;
        conflict_names.reserve( cbms_blocking_trait.size() );
        for( const bionic_id &conflict : cbms_blocking_trait ) {
            conflict_names.emplace_back( conflict->name.translated() );
        }
        popup( _( "The following bionics prevent you from taking this trait: %s." ),
               enumerate_as_string( conflict_names ) );
        return 0;
    }
    if( cur_trait->variants.empty() ) {
        return 1;
    }
    const mutation_variant *rval = char_creation::variant_trait_selection_menu( cur_trait );
    if( rval == nullptr ) {
        return 0;
    }
    variant = rval->id;
    return 1;
}

void confirm_traits_tab( avatar &u )
{
    const trait_id cur_trait = cc_uistate.get_selected_trait();
    std::string variant;
    const int inc_type = u.has_trait( cur_trait ) ?
                         compute_existing_trait_removal( u, cur_trait ) :
                         compute_new_trait_addition( u, cur_trait, variant );
    if( inc_type == 0 ) {
        return;
    }
    if( inc_type > 0 && legacy_point_pool( cc_uistate.pool ) ) {
        const int max_trait_points = get_option<int>( "MAX_TRAIT_POINTS" );
        const std::pair<int, int> current_points = selected_trait_points( u );
        if( cur_trait->points > 0 && !character_creation_trait_limit_allows(
                current_points.first, cur_trait->points, max_trait_points ) ) {
            popup( _( "You may only take %d points of positive traits in a legacy point mode." ),
                   max_trait_points );
            return;
        }
        if( cur_trait->points < 0 && !character_creation_trait_limit_allows(
                current_points.second, -cur_trait->points, max_trait_points ) ) {
            popup( _( "You may only take %d points of negative traits in a legacy point mode." ),
                   max_trait_points );
            return;
        }
    }
    ccb::domains::character::toggle_trait_deps( u, cur_trait, variant );
}

void confirm_skills_tab( avatar &u )
{
    const skill_id skill_queried = cc_uistate.get_selected_skill();
    const int previous_skill_level = u.get_skill_level( skill_queried );
    number_input_popup<int> skill_query( 0, previous_skill_level,
                                         string_format( "Set new %s skill level (between %d and %d):",
                                                 skill_queried->name(), MIN_SKILL, MAX_SKILL ) );
    const int skill_queried_result = skill_query.query();
    if( skill_queried_result != previous_skill_level ) {
        const int skill_result_clamped = character_creation_normalize_skill(
                                             cc_uistate.pool, skill_queried_result );
        u.set_skill_level( skill_queried, skill_result_clamped );
        u.set_knowledge_level( skill_queried, skill_result_clamped );
    }
}

} // namespace

bool character_creator_ui::handle_action( const std::string &action )
{
    avatar &you = get_avatar();

    if( action == "QUIT" && confirm_character_action( _( "Create Character" ),
            _( "Return to main menu?" ), _( "Return" ), true ) ) {
        cc_uistate.quit_to_main_menu = true;
    } else if( action == "PREV_TAB" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_POINTS ) {
            if( confirm_character_action( _( "Create Character" ), _( "Return to main menu?" ),
                                          _( "Return" ), true ) ) {
                cc_uistate.quit_to_main_menu = true;
            }
        } else {
            --cc_uistate.selected_tab;
            cc_uistate.switched_tab = cc_uistate.selected_tab;
            upon_switching_tab();
        }
    } else if( action == "NEXT_TAB" ) {
        if( cc_uistate.selected_tab == CHARCREATOR_SUMMARY ) {
            if( !legacy_character_is_valid( you ) ) {
                return true;
            }
            finish_character_creation( you );
        } else {
            ++cc_uistate.selected_tab;
            cc_uistate.switched_tab = cc_uistate.selected_tab;
            upon_switching_tab();
        }
    } else if( action == "SCROLL_INFOBOX_UP" ) {
        cc_uistate.scrolled_up = true;
    } else if( action == "SCROLL_INFOBOX_DOWN" ) {
        cc_uistate.scrolled_down = true;
    } else if( action == "TOGGLE_TOP_BAR" ) {
        cc_uistate.top_bar_is_open = !cc_uistate.top_bar_is_open;
    } else if( action == "SAVE_TEMPLATE" ) {
        if( const auto name = query_for_template_name() ) {
            ccb::legacy_frontends::save_avatar_template( you, *name, cc_uistate.pool );
        }
    } else if( action == "REROLL_CHARACTER" ) {
        cc_uistate.reset();
        you.randomize( true );
        sync_outfit_from_world( you );
        update_uilist_entries();
    } else if( action == "REROLL_CHARACTER_WITH_SCENARIO" ) {
        cc_uistate.reset();
        you.randomize( false );
        sync_outfit_from_world( you );
        update_uilist_entries();
    } else if( action == "INCREASE_VALUE" || action == "DECREASE_VALUE" ) {
        const int delta = action == "INCREASE_VALUE" ? 1 : -1;
        if( cc_uistate.selected_tab == CHARCREATOR_SKILLS ) {
            mod_skill( you, delta );
        } else if( cc_uistate.selected_tab == CHARCREATOR_STATS ) {
            mod_stat_base( you, delta );
        }
        update_uilist_entries();
    } else if( !handle_char_desc_action( you, action ) &&
               !handle_world_start_action( you, action ) ) {
        return false;
    }
    cc_uistate.recalc_rating = true;
    cc_uistate.cached_profession_inventory.clear();
    return true;
}

void character_creator_callback::confirm( uilist *menu )
{
    avatar &u = get_avatar();
    int uilist_returned = menu->ret;

    if( menu->ret == -1 ) {
        uilist_returned = menu->selected;
        if( uilist_returned == -1 ) {
            return;
        }
    }

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS:
            confirm_points_tab( uilist_returned );
            break;
        case CHARCREATOR_SCENARIO:
            if( !confirm_scenario_tab( u, uilist_returned ) ) {
                return;
            }
            break;
        case CHARCREATOR_PROFESSION:
            if( !confirm_profession_tab( u, uilist_returned ) ) {
                return;
            }
            break;
        case CHARCREATOR_BACKGROUND:
            select( menu );
            if( !confirm_background_tab( u ) ) {
                return;
            }
            break;
        case CHARCREATOR_STATS:
            select( menu );
            confirm_stats_tab( u );
            break;
        case CHARCREATOR_TRAITS:
            select( menu );
            confirm_traits_tab( u );
            break;
        case CHARCREATOR_SKILLS:
            select( menu );
            confirm_skills_tab( u );
            break;
        default:
            break;
    }
    cc_uistate.recalc_rating = true;
    ui_parent->update_uilist_entries();
}

void character_creator_callback::select( uilist *menu )
{
    int menu_selected = menu->selected;
    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS:
            cc_uistate.selected_pool_index = menu_selected;
            break;
        case CHARCREATOR_SCENARIO:
            cc_uistate.selected_scenario_index = menu_selected;
            break;
        case CHARCREATOR_PROFESSION:
            cc_uistate.selected_profession_index = menu_selected;
            cc_uistate.cached_profession_inventory.clear();
            break;
        case CHARCREATOR_BACKGROUND:
            cc_uistate.selected_hobby_index = menu_selected;
            break;
        case CHARCREATOR_STATS:
            cc_uistate.selected_stat_index = menu_selected;
            break;
        case CHARCREATOR_TRAITS: {
            cc_uistate.selected_trait_index = menu_selected < 0 ? 0 : menu_selected;
            break;
        }
        case CHARCREATOR_SKILLS: {
            cc_uistate.selected_skill_index = menu_selected;
            break;
        }
        default:
            break;
    }
}

void character_creator_callback::refresh( uilist *menu )
{
    menu->footer_text = !menu->filter.empty() ? string_format( "Filter: %s",
                        menu->filter ) : std::string();
}
