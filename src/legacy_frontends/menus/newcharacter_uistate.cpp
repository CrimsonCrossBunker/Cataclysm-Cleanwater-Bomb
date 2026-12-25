#include "legacy_frontends/menus/newcharacter_internal.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

void character_creator_uistate::recalc_scenario_list( const avatar &u )
{
    if( recalc_scenarios ) {
        std::vector<const scenario *> new_scenarios;
        for( const scenario &scen : scenario::get_all() ) {
            if( scen.scen_is_blacklisted() ) {
                continue;
            }
            new_scenarios.push_back( &scen );
        }
        scenario_sorter scen_sorter{ true, u.get_gender(), cities_enabled() };
        std::stable_sort( new_scenarios.begin(), new_scenarios.end(), scen_sorter );
        sorted_scenarios = new_scenarios;
        selected_scenario_index = find_index( sorted_scenarios, get_scenario() );
        recalc_scenarios = false;
    }
}

void character_creator_uistate::recalc_profession_list( const avatar &u )
{
    if( recalc_professions ) {
        std::vector<profession_id> new_profs = get_scenario()->permitted_professions();
        profession_sorter prof_sorter { true, u.get_gender() };
        std::stable_sort( new_profs.begin(), new_profs.end(), prof_sorter );
        sorted_professions = new_profs;
        selected_profession_index = find_index( sorted_professions, u.identity().prof->ident() );
        recalc_professions = false;
    }
}

void character_creator_uistate::recalc_hobby_list( const avatar &u )
{
    if( recalc_hobbies ) {
        std::vector<profession_id> new_hobbies = get_scenario()->permitted_hobbies();
        new_hobbies.erase( std::remove_if( new_hobbies.begin(), new_hobbies.end(),
        [&u]( const string_id<profession> &hobby ) {
            return !u.identity().prof->allows_hobby( hobby );
        } ), new_hobbies.end() );
        if( new_hobbies.empty() ) {
            debugmsg( "Why would you blacklist all hobbies?" );
            new_hobbies = profession::get_all_hobbies();
        }
        profession_sorter prof_sorter { true, u.get_gender() };
        std::stable_sort( new_hobbies.begin(), new_hobbies.end(), prof_sorter );
        sorted_hobbies = new_hobbies;
        selected_hobby_index = 0;
        recalc_hobbies = false;
    }
}

void character_creator_uistate::recalc_hobbies_taken_list( const avatar &u )
{
    if( recalc_hobbies_taken ) {
        sorted_hobbies_taken.clear();
        for( const profession_id prof : sorted_hobbies ) {
            sorted_hobbies_taken.emplace_back( u.identity().hobbies.count( &*prof ) == 0 );
        }
        recalc_hobbies_taken = false;
    }
}

static bool report_hobby_trait_conflict( const avatar &u, const trait_and_var &new_trait )
{
    bool conflict_reason_found = false;
    for( const trait_and_var &suspect : u.identity().prof->get_locked_traits() ) {
        if( are_conflicting_traits( new_trait.trait, suspect.trait ) ) {
            conflict_reason_found = true;
            popup( _( "The trait [%1$s] conflicts with profession [%2$s]'s trait [%3$s]." ), new_trait.name(),
                   u.identity().prof->gender_appropriate_name( u.get_gender() ), suspect.name() );
        }
    }
    for( const profession *hobby : u.identity().hobbies ) {
        for( const trait_and_var &suspect : hobby->get_locked_traits() ) {
            if( are_conflicting_traits( new_trait.trait, suspect.trait ) ) {
                conflict_reason_found = true;
                popup( _( "The trait [%1$s] conflicts with background [%2$s]'s trait [%3$s]." ), new_trait.name(),
                       hobby->gender_appropriate_name( u.get_gender() ), suspect.name() );
            }
        }
    }
    return conflict_reason_found;
}

bool character_creator_uistate::hobby_conflict_check( const avatar &u )
{
    // Do not allow selection of hobby if there's a trait conflict
    const profession_id &selected_hobby = get_selected_hobby();
    bool conflict_found = false;
    bool conflict_reason_found = false;
    for( const trait_and_var &new_trait : selected_hobby->get_locked_traits() ) {
        if( !ccb::domains::character::has_conflicting_trait( u, new_trait.trait ) ) {
            continue;
        }
        conflict_found = true;
        if( report_hobby_trait_conflict( u, new_trait ) ) {
            conflict_reason_found = true;
        }
    }
    if( conflict_found ) {
        if( !conflict_reason_found ) {
            popup( _( "A conflicting trait is preventing you from taking %s" ),
                   selected_hobby->gender_appropriate_name( u.get_gender() ) );
        }
        return false;
    }
    return true;
}

void character_creator_uistate::recalc_trait_list( const avatar &u )
{
    if( recalc_traits ) {
        sorted_traits.clear();
        for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
            // Don't list blacklisted traits
            if( mutation_branch::trait_is_blacklisted( traits_iter.id ) ) {
                continue;
            }

            // Always show profession locked traits, regardless of if they are forbidden
            const std::vector<trait_and_var> proftraits = u.identity().prof->get_locked_traits();
            auto pred = [&traits_iter]( const trait_and_var & query ) {
                return query.trait == traits_iter.id;
            };
            const bool is_proftrait = std::find_if( proftraits.begin(), proftraits.end(),
                                                    pred ) != proftraits.end();

            bool is_hobby_locked_trait = false;
            for( const profession *hobby : u.identity().hobbies ) {
                is_hobby_locked_trait = is_hobby_locked_trait || hobby->is_locked_trait( traits_iter.id );
            }

            // We show all starting traits, even if we can't pick them, to keep the interface consistent.
            if( traits_iter.startingtrait || get_scenario()->traitquery( traits_iter.id ) || is_proftrait ||
                is_hobby_locked_trait ) {
                sorted_traits.emplace_back( traits_iter.id );
            }
        }
        std::sort( sorted_traits.begin(), sorted_traits.end(), trait_display_nocolor_sort );
        selected_trait_index = 0;
        recalc_traits = false;
    }
}

void character_creator_uistate::recalc_skill_list()
{
    if( recalc_skills ) {
        sorted_skills = Skill::get_skills_sorted_by(
        []( const Skill & a, const Skill & b ) {
            if( a.display_category() == b.display_category() ) {
                return localized_compare( a.name(), b.name() );
            } else {
                return a.display_category() < b.display_category();
            }
        } );
        recalc_skills = false;
    }
}

void character_creator_uistate::set_initial_tab( character_creator_tab first_tab )
{
    selected_tab = switched_tab = previous_tab = first_tab;
}

const scenario *character_creator_uistate::get_selected_scenario()
{
    if( selected_scenario_index < 0 ||
        selected_scenario_index >= static_cast<int>( sorted_scenarios.size() ) ) {
        return nullptr;
    }
    return sorted_scenarios[selected_scenario_index];
}

profession_id character_creator_uistate::get_selected_profession()
{
    if( selected_profession_index < 0 ||
        selected_profession_index >= static_cast<int>( sorted_professions.size() ) ) {
        return profession_id::NULL_ID();
    }
    return sorted_professions[selected_profession_index];
}

pool_type character_creator_uistate::get_selected_pool() const
{
    if( selected_pool_index < 0 || selected_pool_index >= static_cast<int>( sorted_pools.size() ) ) {
        return pool;
    }
    return sorted_pools[selected_pool_index];
}

profession_id character_creator_uistate::get_selected_hobby()
{
    if( selected_hobby_index < 0 ||
        selected_hobby_index >= static_cast<int>( sorted_hobbies.size() ) ) {
        return profession_id::NULL_ID();
    }
    return sorted_hobbies[selected_hobby_index];
}

trait_id character_creator_uistate::get_selected_trait()
{
    if( selected_trait_index < 0 ||
        selected_trait_index >= static_cast<int>( sorted_traits.size() ) ) {
        return trait_id::NULL_ID();
    }
    return sorted_traits[selected_trait_index];
}

skill_id character_creator_uistate::get_selected_skill()
{
    if( selected_skill_index < 0 ||
        selected_skill_index >= static_cast<int>( sorted_skills.size() ) ) {
        return skill_id::NULL_ID();
    }
    return sorted_skills[selected_skill_index]->ident();
}

void character_creator_uistate::reset()
{
    sorted_scenarios.clear();
    sorted_professions.clear();
    cached_profession_inventory.clear();
    sorted_hobbies.clear();
    sorted_traits.clear();
    sorted_skills.clear();
    sorted_hobbies_taken.clear();

    rating_string.clear();
    top_bar_button_action.clear();

    stats = { 8, 8, 8, 8 };

    selected_profession_index = 0;
    selected_scenario_index = 0;
    selected_hobby_index = 0;
    selected_stat_index = 0;
    selected_trait_index = 0;
    selected_skill_index = 0;

    recalc_rating = true;
    recalc_scenarios = true;
    recalc_professions = true;
    recalc_hobbies = true;
    recalc_hobbies_taken = true;
    recalc_traits = true;
    recalc_skills = true;

    no_name_entered = false;
    scrolled_up = false;
    scrolled_down = false;
    quit_to_main_menu = false;
    finished_character_creator = false;
    preview_variant_override.reset();
    preview_cache.reset();
}


namespace ccb::legacy_frontends::menus::newcharacter_detail
{
int choose_location( const avatar &you )
{
    uilist select_location;
    select_location.text = _( "Select a starting location." );
    int offset = 1;
    const std::string random_start_location_text = string_format( n_gettext(
            "<color_red>* Random location *</color> (<color_white>%d</color> variant)",
            "<color_red>* Random location *</color> (<color_white>%d</color> variants)",
            get_scenario()->start_location_targets_count() ), get_scenario()->start_location_targets_count() );
    uilist_entry entry_random_start_location( RANDOM_START_LOC_ENTRY, true, -1,
            random_start_location_text );
    select_location.entries.emplace_back( entry_random_start_location );

    for( const start_location &loc : start_locations::get_all() ) {
        if( get_scenario()->allowed_start( loc.id ) ) {
            std::string loc_name = loc.name();
            if( loc.targets_count() > 1 ) {
                loc_name = string_format( n_gettext( "%s (<color_white>%d</color> variant)",
                                                     "%s (<color_white>%d</color> variants)", loc.targets_count() ),
                                          loc_name, loc.targets_count() );
            }

            uilist_entry entry( loc.id.id().to_i(), true, -1, loc_name );

            select_location.entries.emplace_back( entry );

            if( !you.identity().random_start_location && loc.id.id() == you.identity().start_location.id() ) {
                select_location.selected = offset;
            }
            offset++;
        }
    }
    if( you.identity().random_start_location ) {
        select_location.selected = 0;
    }
    select_location.setup();
    select_location.query();
    return select_location.ret;
}

bool legacy_character_is_valid( const avatar &you )
{
    if( !legacy_point_pool( cc_uistate.pool ) ) {
        return true;
    }

    if( you.get_str_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_dex_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_int_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ||
        you.get_per_base() > CHARACTER_CREATOR_LEGACY_STAT_MAX ) {
        popup( _( "Legacy point modes limit base stats to %d.  Lower the over-limit stats and try again." ),
               CHARACTER_CREATOR_LEGACY_STAT_MAX );
        return false;
    }

    const int max_trait_points = get_option<int>( "MAX_TRAIT_POINTS" );
    const std::pair<int, int> traits = selected_trait_points( you );
    if( traits.first > max_trait_points ) {
        popup( _( "You may only take %d points of positive traits in a legacy point mode." ),
               max_trait_points );
        return false;
    }
    if( traits.second > max_trait_points ) {
        popup( _( "You may only take %d points of negative traits in a legacy point mode." ),
               max_trait_points );
        return false;
    }

    const point_pool_status status( you );
    switch( status.get_error( cc_uistate.pool ) ) {
        case point_pool_error::TOTAL:
            popup( _( "Too many points allocated, change some features and try again." ) );
            return false;
        case point_pool_error::TRAIT:
            popup( _( "Too many trait points allocated, change some traits or lower some stats and try again." ) );
            return false;
        case point_pool_error::STAT:
            popup( _( "Too many stat points allocated, lower some stats and try again." ) );
            return false;
        case point_pool_error::NONE:
            break;
    }

    return !status.has_unspent_points() ||
           query_yn( _( "Remaining points will be discarded, are you sure you want to proceed?" ) );
}

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

bool character_creator_callback::key( const input_context &ctxt, const input_event &event,
                                      int, uilist * )
{
    const std::string &action = ctxt.input_to_action( event );
    if( !ui_parent->handle_action( action ) ) {
        return false;
    }
    return true;
}

