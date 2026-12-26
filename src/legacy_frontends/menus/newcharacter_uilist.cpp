#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/character/char_health_ops.h"

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
cataimgui::bounds uilist_reset_desired_bounds()
{
    return { 0, -1.0f, 0.33f * ImGui::GetMainViewport()->WorkSize.x, -1.0f };
}


void set_uilist_selected( std::shared_ptr<uilist> &menu, int idx )
{
    if( !menu->entries.empty() ) {
        menu->set_selected( idx );
        menu->scrollby( uilist::scroll_amount::abs( idx ) );
    }
}

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

void character_creator_ui::setup_new_uilist()
{
    std::shared_ptr<uilist> new_uilist = get_current_tab_uilist();

    if( !new_uilist ) {
        const avatar &u = get_avatar();

        input_context new_uilist_input;
        setup_input_context( new_uilist_input,
                             cc_uistate.selected_tab == CHARCREATOR_STATS || cc_uistate.selected_tab == CHARCREATOR_SKILLS );

        if( cc_uistate.selected_tab != CHARCREATOR_SUMMARY ) {
            set_current_tab_uilist( std::make_shared<uilist>() );
            new_uilist = get_current_tab_uilist();
            new_uilist->allow_additional = true;
            new_uilist->allow_cancel = false;
            new_uilist->desc_enabled = true;
            new_uilist->allow_disabled = true;
            new_uilist->hilight_disabled = true;
            new_uilist->size_to_all_categories = true;
            new_uilist->callback = &cc_callback;
            //snap to left edge of screen, position and height updated later
            new_uilist->desired_bounds = uilist_reset_desired_bounds();
            new_uilist->force_desired_bounds = true;
        }

        switch( cc_uistate.selected_tab ) {
            case CHARCREATOR_POINTS:
            case CHARCREATOR_STATS: {
                new_uilist->filtering = false;
                break;
            }
            case CHARCREATOR_TRAITS: {
                cc_uistate.recalc_trait_list( u );
                std::vector<trait_id> &sorted_traits = cc_uistate.sorted_traits;
                new_uilist->set_category_filter( [&]( const uilist_entry & entry,
                const std::string & key )->bool {
                    const trait_id entry_trait = sorted_traits[entry.retval];
                    if( entry_trait.is_valid() )
                    {
                        if( key == CHARACTER_CREATOR_UILIST_ALL.translated() ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_POSITIVE.translated() && entry_trait->points > 0 ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_NEGATIVE.translated() && entry_trait->points < 0 ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_NEUTRAL.translated() && entry_trait->points == 0 &&
                            !entry_trait->vanity ) {
                            return true;
                        }
                        if( key == CHARACTER_CREATOR_TRAITS_COSMETIC.translated() && entry_trait->vanity ) {
                            return true;
                        }
                    }
                    return false;
                } );

                new_uilist->add_category( CHARACTER_CREATOR_UILIST_ALL.translated(),
                                          CHARACTER_CREATOR_UILIST_ALL.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_POSITIVE.translated(),
                                          CHARACTER_CREATOR_TRAITS_POSITIVE.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_NEGATIVE.translated(),
                                          CHARACTER_CREATOR_TRAITS_NEGATIVE.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_NEUTRAL.translated(),
                                          CHARACTER_CREATOR_TRAITS_NEUTRAL.translated() );
                new_uilist->add_category( CHARACTER_CREATOR_TRAITS_COSMETIC.translated(),
                                          CHARACTER_CREATOR_TRAITS_COSMETIC.translated() );
                break;
            }
            case CHARCREATOR_SKILLS: {

                new_uilist->add_category( CHARACTER_CREATOR_UILIST_ALL.translated(),
                                          CHARACTER_CREATOR_UILIST_ALL.translated() );
                for( const SkillDisplayType &skill_category : SkillDisplayType::skillTypes ) {
                    const std::string category_key = skill_category.display_string();
                    const std::string first_word = string_split( category_key, ' ' ).front();
                    new_uilist->add_category( category_key, to_upper_case( first_word ) );
                }

                cc_uistate.recalc_skill_list();

                new_uilist->set_category_filter( [&]( const uilist_entry & entry,
                const std::string & key )->bool {
                    if( key == CHARACTER_CREATOR_UILIST_ALL.translated() )
                    {
                        return true;
                    }
                    const Skill *entry_skill = cc_uistate.sorted_skills[entry.retval];
                    if( entry_skill )
                    {
                        return key == entry_skill->display_category()->display_string();
                    }
                    return false;
                } );
                break;
            }
            default:
                // do nothing; doesn't use a uilist
                break;
        }
        //add inputs from uilist to input_context
        if( new_uilist ) {
            new_uilist->register_uilist_inputs( new_uilist_input );
            new_uilist->setup();
        }
        set_current_tab_input( new_uilist_input );
    }
}

void character_creator_ui::update_uilist_entries()
{
    std::shared_ptr<uilist> menu = get_current_tab_uilist();
    const avatar &u = get_avatar();

    if( menu ) {
        menu->entries.clear();
    }

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_POINTS: {
            for( pool_type pool : cc_uistate.sorted_pools ) {
                uilist_entry entry = get_uilist_entry( point_pool_name( pool ) );
                entry.text_color = pool == cc_uistate.pool ? COL_SELECTED : COL_NOT_SELECTED;
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_pool_index );
            break;
        }
        case CHARCREATOR_SCENARIO: {
            cc_uistate.recalc_scenario_list( u );

            for( const scenario *scen : cc_uistate.sorted_scenarios ) {
                uilist_entry entry = get_uilist_entry( scen->gender_appropriate_name( u.get_gender() ) );
                entry.text_color = scen == cc_uistate.get_selected_scenario() ? COL_SELECTED : COL_NOT_SELECTED;
                entry.enabled = scen->can_pick().success();
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_scenario_index );
            break;
        }
        case CHARCREATOR_PROFESSION: {
            cc_uistate.recalc_profession_list( u );

            for( const profession_id prof_id : cc_uistate.sorted_professions ) {
                uilist_entry entry = get_uilist_entry( prof_id->gender_appropriate_name( u.get_gender() ) );
                entry.text_color = prof_id == cc_uistate.get_selected_profession() ? COL_SELECTED :
                                   COL_NOT_SELECTED;
                entry.enabled = prof_id->can_pick().success();
                menu->addentry( entry );
            }
            set_uilist_selected( menu, cc_uistate.selected_profession_index );
            break;
        }
        case CHARCREATOR_BACKGROUND: {
            cc_uistate.recalc_hobby_list( u );

            for( const profession_id prof_id : cc_uistate.sorted_hobbies ) {
                uilist_entry entry = get_uilist_entry( prof_id->gender_appropriate_name( u.get_gender() ) );
                entry.text_color = u.identity().hobbies.count( &*prof_id ) ? COL_SELECTED : COL_NOT_SELECTED;
                menu->addentry( entry );
            }
            break;
        }
        case CHARCREATOR_STATS: {
            cc_uistate.stats[static_cast<int>( character_stat::STRENGTH )] = u.get_str_base();
            cc_uistate.stats[static_cast<int>( character_stat::PERCEPTION )] = u.get_per_base();
            cc_uistate.stats[static_cast<int>( character_stat::INTELLIGENCE )] = u.get_int_base();
            cc_uistate.stats[static_cast<int>( character_stat::DEXTERITY )] = u.get_dex_base();

            const int stat_count = static_cast<int>( character_stat::DUMMY_STAT );
            for( int i = 0; i < stat_count; i++ ) {
                uilist_entry entry = get_uilist_entry( char_creation::get_character_stat_header( i ) );
                menu->addentry( get_uilist_entry( char_creation::get_character_stat_header( i ) ) );
            }
            break;
        }
        case CHARCREATOR_TRAITS: {
            cc_uistate.recalc_trait_list( u );
            const int trait_count = cc_uistate.sorted_traits.size();
            for( int i = 0; i < trait_count; i++ ) {
                trait_id current_trait = cc_uistate.sorted_traits[i];
                uilist_entry trait_entry = get_uilist_entry( current_trait->name() );
                trait_entry.retval = i;
                trait_entry.text_color = u.has_trait( current_trait ) ? COL_SELECTED : COL_NOT_SELECTED;
                trait_entry.enabled = !( ccb::domains::character::has_conflicting_trait( u,  current_trait ) ||
                                         get_scenario()->is_forbidden_trait( current_trait ) ||
                                         u.identity().prof->is_forbidden_trait( current_trait ) );
                menu->addentry( trait_entry );
            }
            break;
        }
        case CHARCREATOR_SKILLS: {
            cc_uistate.recalc_skill_list();
            const int skill_count = cc_uistate.sorted_skills.size();
            for( int i = 0; i < skill_count; i++ ) {
                uilist_entry skill_entry = get_uilist_entry( get_skill_entry_text(
                                               cc_uistate.sorted_skills[i]->ident(), u ) );
                skill_entry.retval = i;
                menu->addentry( skill_entry );
            }
            break;
        }
        default:
            break;
    }
    if( menu ) {
        menu->desired_bounds = uilist_reset_desired_bounds();
        menu->filterlist();
        menu->setup();
    }
}

void character_creator_ui::setup_avatar()
{
    avatar &u = get_avatar();

    switch( cc_uistate.selected_tab ) {
        case CHARCREATOR_STATS:
            u.reset();
            u.reset_stats();
            ccb::domains::character::recalc_speed_bonus( u );
            u.set_stored_kcal( u.get_healthy_kcal() );
            // Removes pollution of stats by modifications appearing inside reset_stats().
            // Is reset_stats() even necessary in this context?
            u.reset_bonuses();
            break;
        default:
            break;
    }
}

void character_creator_ui::update_uilist_position( ImVec2 new_position )
{
    std::shared_ptr<uilist> current_uilist = get_current_tab_uilist();
    current_uilist->desired_bounds = uilist_reset_desired_bounds();
    current_uilist->desired_bounds->y = new_position.y;
    current_uilist->desired_bounds->h = ImGui::GetContentRegionAvail().y;
    current_uilist->reposition();
    if( cc_uilist_current ) {
        cc_uilist_current->mark_resized();
    }
}

void character_creator_ui_impl::draw_controls()
{
    avatar &pc = get_avatar();

    const character_creator_tab switched_tab = cc_uistate.switched_tab;
    std::array<ImGuiTabItemFlags, CHARACTER_CREATOR_TAB_COUNT> tab_selected;
    tab_selected.fill( ImGuiTabItemFlags_None );

    // handle tab switch keyboard input
    if( switched_tab != character_creator_tab_LAST ) {
        tab_selected[static_cast<int>( switched_tab )] = ImGuiTabItemFlags_SetSelected;
        cc_uistate.selected_tab = switched_tab;
        cc_uistate.switched_tab = character_creator_tab_LAST;
    }

    auto check_new_tab = [this]( character_creator_tab new_tab ) {
        if( new_tab != cc_uistate.previous_tab ) {
            cc_uistate.selected_tab = new_tab;
            ui_parent->upon_switching_tab();
        }
        std::shared_ptr<uilist> current_uilist = ui_parent->get_current_tab_uilist();
        if( current_uilist ) {
            const ImVec2 cursor_pos = ImGui::GetCursorScreenPos();
            if( current_uilist->desired_bounds->y != cursor_pos.y ||
                current_uilist->desired_bounds->w != uilist_reset_desired_bounds().w ) {
                ui_parent->update_uilist_position( cursor_pos );
            }
        }
    };

    draw_colored_text_wrap( point_pool_status_text( pc, cc_uistate.pool ), c_white );
    ImGui::Separator();

    bool &top_bar_is_open = cc_uistate.top_bar_is_open;
    ImGui::SetNextItemOpen( top_bar_is_open );
    if( ( top_bar_is_open = ImGui::CollapsingHeader( string_format(
                                _( "General Info (Click or %s to %s)" ),
                                ui_parent->get_current_tab_input().get_desc( "TOGGLE_TOP_BAR" ),
                                top_bar_is_open ? _( "collapse" ) : _( "open" ) ).c_str() ) ) ) {
        draw_top_bar( pc );
    }

    if( ImGui::BeginTabBar( "CHARACTER_CREATOR_TABS" ) ) {
        if( ImGui::BeginTabItem( _( "POINTS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_POINTS )] ) ) {
            check_new_tab( CHARCREATOR_POINTS );
            draw_points();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SCENARIO" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SCENARIO )] ) ) {
            check_new_tab( CHARCREATOR_SCENARIO );
            draw_scenarios();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "PROFESSION" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_PROFESSION )] ) ) {
            check_new_tab( CHARCREATOR_PROFESSION );
            draw_professions();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "BACKGROUND" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_BACKGROUND )] ) ) {
            check_new_tab( CHARCREATOR_BACKGROUND );
            draw_backgrounds();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "STATS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_STATS )] ) ) {
            check_new_tab( CHARCREATOR_STATS );
            draw_stats();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "TRAITS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_TRAITS )] ) ) {
            check_new_tab( CHARCREATOR_TRAITS );
            draw_traits();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SKILLS" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SKILLS )] ) ) {
            check_new_tab( CHARCREATOR_SKILLS );
            draw_skills();
            ImGui::EndTabItem();
        }
        if( ImGui::BeginTabItem( _( "SUMMARY" ), nullptr,
                                 tab_selected[static_cast<int>( CHARCREATOR_SUMMARY )] ) ) {
            check_new_tab( CHARCREATOR_SUMMARY );
            draw_summary();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    cc_uistate.previous_tab = cc_uistate.selected_tab;
}
