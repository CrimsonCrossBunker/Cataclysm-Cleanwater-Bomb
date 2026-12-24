#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/creatures/monster.h"

namespace char_creation
{
using namespace ccb::legacy_frontends::menus::newcharacter_detail;

void draw_profession_details()
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    bool drawn_anything = false;

    if( !selected_profession.get_requirements().empty() ) {
        draw_header( drawn_anything, _( "Profession requirements:" ) );
        ret_val<void> can_pick_prof = selected_profession.can_pick();
        if( can_pick_prof.success() ) {
            std::vector<std::string> req_names;
            for( const achievement_id &req : selected_profession.get_requirements() ) {
                req_names.emplace_back( req->name().translated() );
            }
            draw_colored_text_wrap( string_format( n_gettext( _( "Completed \"%s\"\n" ), _( "Completed: %s\n" ),
                                                   req_names.size() ), enumerate_as_string( req_names ) ),
                                    COL_NOTE_MINOR );
        } else { // fail, can't pick so display ret_val's reason
            draw_colored_text_wrap( can_pick_prof.str(), c_red );
        }
    }

    draw_profession_addictions( drawn_anything, _( "Profession addictions:" ), selected_profession );
    draw_profession_traits( drawn_anything, _( "Profession traits:" ), selected_profession );

    // Profession martial art styles
    const auto prof_ma_known = selected_profession.ma_known();
    const auto prof_ma_choices = selected_profession.ma_choices();
    int ma_amount = selected_profession.ma_choice_amount;

    if( !prof_ma_known.empty() || !prof_ma_choices.empty() ) {
        draw_header( drawn_anything, _( "Profession martial arts:" ) );
        if( !prof_ma_known.empty() ) {
            draw_colored_text_wrap( _( "Known:" ), c_cyan );
            for( const matype_id &ma : prof_ma_known ) {
                const martialart &style = ma.obj();
                draw_colored_text_wrap( style.name.translated(), c_cyan );
            }
        }
        if( !prof_ma_known.empty() && !prof_ma_choices.empty() ) {
            ImGui::NewLine();
        }
        if( !prof_ma_choices.empty() ) {
            draw_colored_text_wrap( string_format( _( "Choose %d:" ), ma_amount ), c_cyan );
            for( const matype_id &ma : prof_ma_choices ) {
                const martialart &style = ma.obj();
                draw_colored_text_wrap( style.name.translated(), c_cyan );
            }
        }
    }

    // Profession skills
    const profession::StartingSkillList prof_skills = selected_profession.skills();
    if( !prof_skills.empty() ) {
        draw_header( drawn_anything, _( "Profession skills:" ) );
        for( const auto &sl : prof_skills ) {
            const char *format = pgettext( "set_profession_skill", "%1$s (%2$d)" );
            draw_colored_text_wrap( string_format( format, sl.first.obj().name(),
                                                   sl.second ), COL_NOTE_MINOR );
        }
    }

    draw_profession_bionics( drawn_anything, _( "Profession bionics:" ), selected_profession );
    draw_profession_proficiencies( drawn_anything, _( "Profession proficiencies:" ),
                                   selected_profession );

    std::vector<recipe_id> prof_recipe = selected_profession.recipes();
    if( !prof_recipe.empty() ) {
        draw_header( drawn_anything, _( "Profession recipes:" ) );
        for( const recipe_id &recipe : prof_recipe ) {
            draw_colored_text_wrap( recipe->result_name(), COL_NOTE_MINOR );
        }
    }

    if( !selected_profession.pets().empty() ) {
        draw_header( drawn_anything, _( "Profession pets:" ) );
        for( const mtype_id &elem : selected_profession.pets() ) {
            monster mon( elem ); // why not get name from mtype?
            draw_colored_text_wrap( mon.get_name(), COL_NOTE_MINOR );
        }
    }

    if( selected_profession.vehicle() ) {
        draw_header( drawn_anything, _( "Profession vehicle:" ) );
        vproto_id veh_id = selected_profession.vehicle();
        draw_colored_text_wrap( veh_id->name.translated(), COL_NOTE_MINOR );
    }

    draw_profession_spells( drawn_anything, _( "Profession spells:" ), selected_profession );
    draw_profession_missions( drawn_anything, _( "Profession missions:" ), selected_profession );

    std::optional<int> cash = selected_profession.starting_cash();
    if( cash.has_value() ) {
        draw_header( drawn_anything, _( "Profession money:" ) );
        draw_colored_text_wrap( format_money( cash.value() ), COL_NOTE_MINOR );
    }
}

void draw_profession_inventory_items( const std::string &category,
                                      const std::vector<std::string> &item_names )
{
    draw_colored_text_wrap( category, c_cyan );

    if( item_names.empty() ) {
        draw_colored_text_wrap( _( "None" ), COL_NOTE_MINOR );
    } else {
        for( const std::string &item_name : item_names ) {
            draw_colored_text_wrap( item_name, COL_NOTE_MINOR );
        }
    }
}

void draw_profession_inventory( const avatar &u )
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    if( cc_uistate.cached_profession_inventory.empty() ) {
        cc_uistate.cached_profession_inventory = selected_profession.items(
                    ccb::legacy_frontends::menus::newcharacter_detail::outfit, u.get_mutations() );
    }
    const std::list<item> &prof_items = cc_uistate.cached_profession_inventory;

    draw_colored_text_wrap( _( "Profession items:" ), COL_HEADER );
    if( prof_items.empty() ) {
        ImGui::NewLine();
        draw_colored_text_wrap( pgettext( "set_profession_item", "None" ), COL_NOTE_MINOR );
    } else {
        // TODO: If the item group is randomized *at all*, these will be different each time
        // and it won't match what you actually start with
        // TODO: Put like items together like the inventory does, so we don't have to scroll
        // through a list of a dozen forks.
        std::vector<std::string> assembled_wielded;
        std::vector<std::string> assembled_worn;
        std::vector<std::string> assembled_inventory;
        for( const item &it : prof_items ) {
            if( it.has_flag( json_flag_no_auto_equip ) ) { // NOLINT(bugprone-branch-clone)
                assembled_inventory.emplace_back( it.display_name() );
            } else if( it.has_flag( json_flag_auto_wield ) ) {
                assembled_wielded.emplace_back( it.display_name() );
            } else if( it.is_armor() ) {
                assembled_worn.emplace_back( it.display_name() );
            } else {
                assembled_inventory.emplace_back( it.display_name() );
            }
        }

        draw_profession_inventory_items( _( "Wielded:" ), assembled_wielded );
        draw_profession_inventory_items( _( "Worn:" ), assembled_worn );
        draw_profession_inventory_items( _( "Inventory:" ), assembled_inventory );
    }
}

void draw_hobby_header( const avatar &u )
{
    const profession &selected_hobby = *cc_uistate.get_selected_hobby();
    draw_colored_text_wrap( _( "Background story:" ), COL_HEADER );
    draw_colored_text_wrap( selected_hobby.description( u.get_gender() ), COL_NOTE_MINOR );
}

void draw_hobby_details()
{
    const profession &selected_hobby = *cc_uistate.get_selected_hobby();
    bool drawn_anything = false;

    draw_profession_addictions( drawn_anything, _( "Background addictions:" ), selected_hobby );
    draw_profession_traits( drawn_anything, _( "Background traits:" ), selected_hobby );

    // Background skills
    const profession::StartingSkillList prof_skills = selected_hobby.skills();
    if( !prof_skills.empty() ) {
        draw_header( drawn_anything, _( "Background skill experience:" ) );
        for( const auto &sl : prof_skills ) {
            const Skill &skill = sl.first.obj();
            const int level = sl.second;
            if( level < 1 ) {
                debugmsg( "Unexpected skill level for %s: %d", skill.ident().str(), level );
                continue;
            }
            std::string skill_degree;
            if( level == 1 ) {
                skill_degree = pgettext( "set_profession_skill", "beginner" );
            } else if( level == 2 ) {
                skill_degree = pgettext( "set_profession_skill", "intermediate" );
            } else if( level == 3 ) {
                skill_degree = pgettext( "set_profession_skill", "competent" );
            } else {
                skill_degree = pgettext( "set_profession_skill", "advanced" );
            }
            draw_colored_text_wrap( string_format( "%s (%s)", skill.name(),
                                                   skill_degree ), COL_NOTE_MINOR );
        }
    }

    draw_profession_proficiencies( drawn_anything, _( "Background proficiencies:" ), selected_hobby );
    draw_profession_bionics( drawn_anything, _( "Background bionics:" ), selected_hobby );
    draw_profession_spells( drawn_anything, _( "Background spells:" ), selected_hobby );
    draw_profession_missions( drawn_anything, _( "Background missions:" ), selected_hobby );
}

void draw_hobby_selected( const avatar &u )
{
    cataimgui::draw_colored_text( _( "Backgrounds Selected:" ), COL_HEADER );
    for( const profession *hobby : u.identity().hobbies ) {
        cataimgui::draw_colored_text( hobby->gender_appropriate_name( u.get_gender() ), COL_NOTE_MINOR );
    }
}

void draw_skill_details( const avatar &u,
                         const std::map<skill_id, int> &prof_skills, skill_id currentSkill )
{
    draw_colored_text_wrap( _( "Your skill level grants access to the following recipes:" ), c_white );
    draw_spacer();

    std::string assembled;
    // We want recipes from profession skills displayed, but
    // without boosting the skills. Copy the skills, and boost the copy
    SkillLevelMap with_prof_skills = ccb::domains::character::get_all_skills( u );
    for( const auto &sk : prof_skills ) {
        with_prof_skills.mod_skill_level( sk.first, sk.second );
    }

    //TODO: this recipe list is not easily navigable, put it in a searchable list
    std::map<std::string, std::vector<std::pair<std::string, int> > > recipes;
    for( const auto &e : recipe_dict ) {
        const recipe &r = e.second;
        if( r.is_practice() || r.has_flag( "SECRET" ) ) {
            continue;
        }
        //Find out if the current skill and its level is in the requirement list
        auto req_skill = r.required_skills.find( currentSkill );
        int skill = req_skill != r.required_skills.end() ? req_skill->second : 0;
        bool would_autolearn_recipe =
            recipe_dict.all_autolearn().count( &r ) &&
            with_prof_skills.meets_skill_requirements( r.autolearn_requirements );

        if( !would_autolearn_recipe && !r.never_learn &&
            ( r.skill_used == currentSkill || skill > 0 ) &&
            with_prof_skills.has_recipe_requirements( r ) ) {

            recipes[r.skill_used->name()].emplace_back( r.result_name( /*decorated=*/true, u.world() ),
                    ( skill > 0 ) ? skill : r.difficulty );
        }
        // TODO: Find out why kevlar gambeson hood disppears when going from tailoring 7->8
    }

    for( auto &elem : recipes ) {
        std::sort( elem.second.begin(), elem.second.end(),
                   []( const std::pair<std::string, int> &lhs,
        const std::pair<std::string, int> &rhs ) {
            return localized_compare( std::make_pair( lhs.second, lhs.first ),
                                      std::make_pair( rhs.second, rhs.first ) );
        } );

        const std::string rec_temp = enumerate_as_string( elem.second.begin(), elem.second.end(),
        []( const std::pair<std::string, int> &rec ) {
            return string_format( "%s (%d)", rec.first, rec.second );
        } );

        if( elem.first == currentSkill->name() ) {
            draw_colored_text_wrap( rec_temp, c_brown );
        } else {
            draw_colored_text_wrap( string_format( "[%s] %s", elem.first, rec_temp ), c_brown );
        }
    }
    if( recipes.empty() ) {
        draw_colored_text_wrap( _( "None!" ), c_light_red );
    }
}

void draw_scenario_details( const avatar &u )
{
    const scenario *current_scenario = cc_uistate.get_selected_scenario();
    if( current_scenario == nullptr ) {
        return;
    }
    std::string assembled;

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman = world_generator != nullptr ? &world_generator->get_mod_manager() :
                                        nullptr;
        const std::string origin = get_origin( current_scenario->src, mman );
        if( !origin.empty() ) {
            draw_colored_text_wrap( origin, COL_NOTE_MINOR );
            draw_spacer();
        }
    }

    char_creation::draw_time_cataclysm_start();
    char_creation::draw_time_game_start();
    draw_spacer();

    draw_colored_text_wrap( _( "Scenario Story:" ), COL_HEADER );
    draw_colored_text_wrap( current_scenario->description( u.get_gender() ), COL_NOTE_MINOR );
    draw_spacer();
    const std::optional<achievement_id> scenRequirement = current_scenario->get_requirement();

    if( scenRequirement.has_value() ||
        ( current_scenario->has_flag( "CITY_START" ) && !cities_enabled() ) ) {
        draw_colored_text_wrap( _( "Scenario Requirements:" ), COL_HEADER );
        if( current_scenario->has_flag( "CITY_START" ) && !cities_enabled() ) {
            draw_colored_text_wrap(
                _( "This scenario is not available in this world due to city size settings." ), c_red );
            draw_spacer();
        }
        if( scenRequirement.has_value() ) {
            ret_val<void> can_pick_scenario = current_scenario->can_pick();
            if( can_pick_scenario.success() ) {
                draw_colored_text_wrap(
                    string_format( _( "Completed \"%s\"" ), scenRequirement.value()->name() ), c_green );
            } else { // fail, can't pick so display ret_val's reason
                draw_colored_text_wrap( can_pick_scenario.str(), c_red );
            }
            draw_spacer();
        }
    }

    draw_colored_text_wrap( _( "Scenario Professions:" ), COL_HEADER );
    draw_colored_text_wrap( string_format( _( "%s, default: " ), current_scenario->prof_count_str() ),
                            COL_NOTE_MINOR );

    profession_sorter psorter;
    const auto permitted = current_scenario->permitted_professions();
    const auto default_prof = *std::min_element( permitted.begin(), permitted.end(), psorter );

    draw_colored_text_wrap( default_prof->gender_appropriate_name( u.get_gender() ), COL_NOTE_MINOR );

    draw_spacer();
    draw_colored_text_wrap( _( "Scenario Location:" ), COL_HEADER );
    draw_colored_text_wrap( string_format( _( "%s (%d locations, %d variants)" ),
                                           current_scenario->start_name(),
                                           current_scenario->start_location_count(),
                                           current_scenario->start_location_targets_count() ), COL_NOTE_MINOR );
    draw_spacer();

    if( current_scenario->vehicle() ) {
        draw_colored_text_wrap( _( "Scenario Vehicle:" ), COL_HEADER );
        draw_colored_text_wrap( current_scenario->vehicle()->name.translated(), COL_NOTE_MINOR );
        draw_spacer();
    }

    if( !current_scenario->missions().empty() ) {
        draw_colored_text_wrap( _( "Scenario missions:" ), COL_HEADER );
        for( mission_type_id mission_id : current_scenario->missions() ) {
            draw_colored_text_wrap( mission_type::get( mission_id )->tname(), COL_NOTE_MINOR );
        }
        draw_spacer();
    }

    //TODO: Move this to JSON?
    const std::vector<std::pair<std::string, std::string>> flag_descriptions = {
        { "FIRE_START", translate_marker( "Fire nearby" ) },
        { "SUR_START", translate_marker( "Zombies nearby" ) },
        { "HELI_CRASH", translate_marker( "Various limb wounds" ) },
        { "LONE_START", translate_marker( "No starting NPC" ) },
        { "BORDERED", translate_marker( "Starting location is bordered by an immense wall" ) },
    };

    bool flag_header_added = false;
    for( const std::pair<std::string, std::string> &flag_pair : flag_descriptions ) {
        if( current_scenario->has_flag( std::get<0>( flag_pair ) ) ) {
            if( !flag_header_added ) {
                draw_colored_text_wrap( _( "Scenario Flags:" ), COL_HEADER );
                flag_header_added = true;
            }
            draw_colored_text_wrap( _( std::get<1>( flag_pair ) ), COL_NOTE_MINOR );
        }
    }
}

namespace
{
enum description_selector {
    NAME,
    GENDER,
    OUTFIT,
    HEIGHT,
    AGE,
    BLOOD,
    LOCATION
};
} // namespace

void draw_name( const avatar &you, bool no_name_entered )
{
    std::string displayed_player_name;
    const nc_color special_case_color = c_light_gray;

    if( no_name_entered ) {
        displayed_player_name = colorize( _( "--- NO NAME ENTERED ---" ), special_case_color );
    } else if( you.identity().name.empty() ) {
        displayed_player_name = colorize( _( "--- RANDOM NAME ---" ), special_case_color );
    } else {
        displayed_player_name = you.identity().name;
    }
    draw_action_button( _( "Name:" ), "CHANGE_NAME" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( displayed_player_name, c_white );
}

std::string get_gender_string( bool male )
{
    return male ? colorize( _( "Male" ), c_light_cyan ) : colorize( _( "Female" ), c_pink );
}

void draw_gender( const avatar &you )
{
    draw_action_button( _( "Gender:" ), "CHANGE_GENDER" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( get_gender_string( you.get_gender() ), c_white );
}

void draw_outfit()
{
    draw_action_button( _( "Outfit:" ), "CHANGE_OUTFIT" );
    ImGui::SameLine();
    cataimgui::draw_colored_text(
        get_gender_string( ccb::legacy_frontends::menus::newcharacter_detail::outfit ), c_white );
}

void draw_height( const Character &you )
{
    draw_action_button( _( "Height:" ), "CHANGE_HEIGHT" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( ccb::domains::character::height_string( you ), c_light_gray );
}

void draw_age( const Character &you )
{
    draw_action_button( _( "Age:" ), "CHANGE_AGE" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( ccb::domains::character::age_string( you,
                                  get_scenario()->start_of_game() ), c_light_gray );
}

void draw_blood( const Character &you )
{
    draw_action_button( _( "Blood type:" ), "CHANGE_BLOOD_TYPE" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( io::enum_to_string( you.body_state().my_blood_type ) +
                                  ( you.body_state().blood_rh_factor ? "+" : "-" ), c_light_gray );
}

void draw_scenario_profession( const avatar &you )
{
    draw_colored_text_wrap( string_format( _( "Scenario: %s  Profession: %s" ),
                                           colorize( get_scenario()->gender_appropriate_name( you.get_gender() ), c_light_gray ),
                                           colorize( you.identity().prof->gender_appropriate_name( you.get_gender() ), c_light_gray ) ),
                            c_white );
}

void draw_time_cataclysm_start()
{
    draw_action_button( _( "Start of cataclysm:" ), "CHANGE_START_OF_CATACLYSM" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( to_string( get_scenario()->start_of_cataclysm(), true ),
                                  c_light_gray );
}

void draw_time_game_start()
{
    draw_action_button( _( "Start of game:" ), "CHANGE_START_OF_GAME" );
    ImGui::SameLine();
    cataimgui::draw_colored_text( to_string( get_scenario()->start_of_game(), true ), c_light_gray );
}

void draw_location( avatar &you )
{
    std::string random_start_location_text = string_format( n_gettext(
                "<color_red>* Random location *</color> (<color_white>%d</color> variant)",
                "<color_red>* Random location *</color> (<color_white>%d</color> variants)",
                get_scenario()->start_location_targets_count() ), get_scenario()->start_location_targets_count() );

    if( get_scenario()->start_location_targets_count() == 1 ) {
        random_start_location_text = get_scenario()->start_location().obj().name();
    }

    char_creation::draw_action_button( _( "Starting location:" ), "CHOOSE_LOCATION" );
    ImGui::SameLine();
    const start_location &location = you.identity().random_start_location ?
                                     get_scenario()->start_location().obj() : you.identity().start_location.obj();
    if( !location.requires_campus() ) {
        ImGui::Checkbox( _( "Start on the far outskirts" ), &you.identity().start_outskirts );
        char_creation::draw_action_button( _( "Toggle far-outskirts start" ), "TOGGLE_START_OUTSKIRTS" );
    }

    if( you.identity().random_start_location ) {
        cataimgui::draw_colored_text( random_start_location_text, c_red );
    } else {
        // ::find will return empty location if id was not found. Debug msg will be printed too.
        cataimgui::draw_colored_text( string_format( n_gettext( "%s (%d variant)", "%s (%d variants)",
                                      you.identity().start_location.obj().targets_count() ),
                                      you.identity().start_location.obj().name(), you.identity().start_location.obj().targets_count() ),
                                      you.identity().random_start_location ? c_red : c_white );
    }
}

bool show_starting_city()
{
    return get_option<bool>( "SELECT_STARTING_CITY" ) || north_america::offer_starting_city();
}

void choose_north_american_city( avatar &you )
{
    const auto &places = north_america::cities();
    std::vector<std::pair<std::string, std::string>> regions;
    for( const north_america::place &place : places ) {
        const std::pair<std::string, std::string> region( place.country, place.region );
        if( regions.empty() || regions.back() != region ) {
            regions.push_back( region );
        }
    }

    uilist region_menu;
    region_menu.title = _( "Starting state, province, or territory" );
    region_menu.filtering = true;
    region_menu.addentry( 0, true, 'd', _( "Default (near Boston, Massachusetts)" ) );
    for( size_t i = 0; i < regions.size(); ++i ) {
        region_menu.addentry( i + 1, true, MENU_AUTOASSIGN,
                              string_format( "%s — %s", regions[i].first, regions[i].second ) );
    }
    region_menu.query();
    if( region_menu.ret < 0 ) {
        return;
    }
    if( region_menu.ret == 0 ) {
        you.identity().starting_city.reset();
        you.identity().world_origin.reset();
        return;
    }

    const auto &[country, region] = regions[region_menu.ret - 1];
    uilist city_menu;
    city_menu.title = string_format( _( "Starting city near %s" ), region );
    city_menu.filtering = true;
    for( size_t i = 0; i < places.size(); ++i ) {
        const north_america::place &place = places[i];
        if( place.country == country && place.region == region ) {
            city_menu.addentry( i, true, MENU_AUTOASSIGN, place.name );
        }
    }
    city_menu.query();
    if( city_menu.ret >= 0 ) {
        const north_america::place &place = places[city_menu.ret];
        city selected( place.name );
        std::tie( selected.pos_om, selected.pos ) = project_remain<coords::om>( place.position );
        selected.population = place.population;
        you.identity().world_origin = selected.pos_om;
        you.identity().starting_city = std::move( selected );
    }
}

void draw_starting_city( const avatar &you )
{
    char_creation::draw_action_button( _( "Starting city:" ), "CHOOSE_CITY" );
    if( you.identity().starting_city.has_value() ) {
        cataimgui::draw_colored_text( you.identity().starting_city->name, c_white );
    } else if( north_america::offer_starting_city() ) {
        cataimgui::draw_colored_text( _( "Near Boston, Massachusetts" ), c_white );
    } else {
        cataimgui::draw_colored_text( _( "Random" ), c_light_gray );
    }
}

} // namespace char_creation
