#include "legacy_frontends/menus/newcharacter_internal.h"

#include "domains/character/char_progression_social_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/systems/past_achievements_info.h"

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
void draw_point_change( int change )
{
    if( !legacy_point_pool( cc_uistate.pool ) ) {
        return;
    }
    const point_pool_status status( get_avatar() );
    const bool affordable = change <= 0 || change <= status.spendable_points( cc_uistate.pool );
    const nc_color color = affordable ? c_light_green : c_light_red;
    if( change > 0 ) {
        draw_colored_text_wrap( string_format( _( "Net cost: %d point(s)" ), change ), color );
    } else if( change < 0 ) {
        draw_colored_text_wrap( string_format( _( "Net refund: %d point(s)" ), -change ), color );
    } else {
        draw_colored_text_wrap( _( "Net cost: 0 points" ), color );
    }
    draw_spacer();
}

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

static void init_creator_pool_state( pool_type pool )
{
    cc_uistate.reset();
    cc_uistate.pool = pool;
    cc_uistate.allowed_pools = allowed_point_pools(
                                   get_option<std::string>( "CHARACTER_POINT_POOLS" ) );
    cc_uistate.sorted_pools = cc_uistate.allowed_pools;
    cc_uistate.compatibility_pool.reset();
    if( std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(), pool ) ==
        cc_uistate.sorted_pools.end() ) {
        cc_uistate.sorted_pools.insert( cc_uistate.sorted_pools.begin(), pool );
        cc_uistate.compatibility_pool = pool;
    }
    cc_uistate.selected_pool_index = std::distance( cc_uistate.sorted_pools.begin(),
                                     std::find( cc_uistate.sorted_pools.begin(), cc_uistate.sorted_pools.end(), pool ) );
}

#if defined(__ANDROID__)
static void dispatch_adaptive_mobile_action( character_creator_ui &ui,
        character_creator_callback &cc_callback,
        const adaptive_character_creator_action &mobile_action )
{
    if( mobile_action.type == adaptive_character_creator_action_type::select_tab ) {
        cc_uistate.selected_tab = static_cast<character_creator_tab>( mobile_action.index );
        cc_uistate.switched_tab = cc_uistate.selected_tab;
        ui.upon_switching_tab();
        return;
    }
    if( mobile_action.type == adaptive_character_creator_action_type::command ) {
        ui.handle_action( mobile_action.command );
        return;
    }
    if( mobile_action.type == adaptive_character_creator_action_type::set_name ) {
        get_avatar().identity().name = utf8_truncate( mobile_action.value, NAME_CHARACTER_LIMIT );
        return;
    }
    if( mobile_action.type == adaptive_character_creator_action_type::set_age ) {
        const ret_val<int> age = try_parse_integer<int>( mobile_action.value, true );
        if( age.success() ) {
            ccb::domains::character::set_base_age(
                get_avatar(), clamp( age.value(), CHARACTER_AGE_MIN, CHARACTER_AGE_MAX ) );
        }
        return;
    }
    if( mobile_action.type == adaptive_character_creator_action_type::set_height ) {
        const ret_val<int> height = try_parse_integer<int>( mobile_action.value, true );
        if( height.success() ) {
            ccb::domains::character::set_base_height( get_avatar(),  clamp( height.value(),
                    ccb::domains::character::min_height(),
                    Character::max_height() ) );
        }
        return;
    }
    if( mobile_action.type == adaptive_character_creator_action_type::save_template ) {
        if( !mobile_action.value.empty() && mobile_action.value.find( '/' ) == std::string::npos ) {
            ccb::legacy_frontends::save_avatar_template( get_avatar(), mobile_action.value, cc_uistate.pool );
        }
        return;
    }
    std::shared_ptr<uilist> menu = ui.get_current_tab_uilist();
    if( !menu || mobile_action.index < 0 ||
        mobile_action.index >= static_cast<int>( menu->entries.size() ) ) {
        return;
    }
    menu->selected = mobile_action.index;
    cc_callback.select( menu.get() );
    if( mobile_action.type == adaptive_character_creator_action_type::activate_row ) {
        menu->ret = mobile_action.index;
        cc_callback.confirm( menu.get() );
    }
}

static void step_adaptive_creator_input( character_creator_ui &ui,
        adaptive_character_creator_ui &adaptive_ccui,
        character_creator_callback &cc_callback,
        input_context &current_tab_input )
{
    while( const std::optional<adaptive_character_creator_action> mobile_action =
               adaptive_ccui.take_action() ) {
        // Model actions may synchronously open another UI or load persistent data.  Publish a
        // busy snapshot first so a nested redraw never observes a half-applied character state.
        adaptive_ccui.show_loading();
        dispatch_adaptive_mobile_action( ui, cc_callback, *mobile_action );
    }
    const std::string input_action = current_tab_input.handle_input( 33 );
    if( !input_action.empty() && input_action != "TIMEOUT" && input_action != "MOUSE_MOVE" ) {
        adaptive_ccui.show_loading();
        ui.handle_action( input_action );
    }
}
#endif

bool character_creator_ui::display( pool_type &pool )
{
    init_creator_pool_state( pool );
    // Preload past achievements and memorial data before registering the ImGui
    // character creator window.  When a mod whitelists a single scenario (e.g.
    // Sky Island), std::stable_sort in recalc_scenario_list() makes zero
    // comparisons and skips scenario::can_pick(); deferring that load until
    // draw_controls() triggers past_games_info::ensure_loaded()'s status popup
    // redraw inside ImGui::BeginTabItem() and crashes with SIGSEGV.
    get_past_achievements();

    std::unique_ptr<character_creator_ui_impl> standard_ccui;
#if defined(__ANDROID__)
    std::unique_ptr<adaptive_character_creator_ui> adaptive_ccui;
    if( !android_ui_mode::is_new_ui_build() ) {
        standard_ccui = std::make_unique<character_creator_ui_impl>( this );
    }
#else
    standard_ccui = std::make_unique<character_creator_ui_impl>( this );
#endif

    // setup all uilists/inputs
    character_creator_tab preserve_first_tab = cc_uistate.selected_tab;
    cc_uistate.selected_tab = CHARCREATOR_POINTS;
    for( int i = 0; i < CHARACTER_CREATOR_TAB_COUNT; i++ ) {
        setup_new_uilist();
        ++cc_uistate.selected_tab;
    }
    cc_uistate.selected_tab = preserve_first_tab;

    // load scenarios so that the past_games_info::ensure_loaded
    // redraw isn't called during uilist setup
    cc_uistate.recalc_scenario_list( get_avatar() );

    // set first tab
    upon_switching_tab();

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        // Register the adaptive Tiles window only after character data is initialized. Scenario sorting
        // can load historical achievements and trigger a nested redraw; registering before that point
        // would expose partially built selection vectors to the view.
        adaptive_ccui = std::make_unique<adaptive_character_creator_ui>(
                            draw_adaptive_character_creator_details, draw_adaptive_character_preview );
    }
#endif

    ui_manager::invalidate_all_ui_adaptors();
    cc_uistate.quit_to_main_menu = false;
    cc_uistate.finished_character_creator = false;

    while( !cc_uistate.finished_character_creator ) {

        input_context &current_tab_input = get_current_tab_input();
        input_context::scoped_activation active_tab_context( current_tab_input );

#if defined(__ANDROID__)
        if( adaptive_ccui ) {
            adaptive_ccui->set_snapshot( make_adaptive_character_creator_snapshot( *this ) );
        }
#endif
        ui_manager::redraw();
#if defined(__ANDROID__)
        if( adaptive_ccui ) {
            step_adaptive_creator_input( *this, *adaptive_ccui, cc_callback, current_tab_input );
        } else
#endif
        {
            std::shared_ptr<uilist> current_tab_uilist = get_current_tab_uilist();
            if( current_tab_uilist ) {
                cc_uilist_current = current_tab_uilist->create_or_get_ui();
                if( current_tab_uilist->query_setup() ) {
                    current_tab_uilist->query_once( current_tab_input, 33 );
                }
            } else {
                cc_uilist_current.reset();
                handle_action( current_tab_input.handle_input( 33 ) );
            }
        }
        if( !cc_uistate.top_bar_button_action.empty() ) {
#if defined(__ANDROID__)
            if( adaptive_ccui ) {
                adaptive_ccui->show_loading();
            }
#endif
            handle_action( cc_uistate.top_bar_button_action );
            cc_uistate.top_bar_button_action.clear();
        }
        if( cc_uistate.quit_to_main_menu ) {
            return false;
        }
    }
    pool = cc_uistate.pool;
    return true;
}

void character_creator_ui_impl::draw_points() const
{
    if( ImGui::BeginTable( "POINTS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const pool_type selected_pool = cc_uistate.get_selected_pool();
        std::string pool_name = point_pool_name( selected_pool );
        if( selected_pool == cc_uistate.pool ) {
            append_screen_reader_active( pool_name );
        }
        setup_list_detail_ui( string_format( _( "Point mode: %s" ), pool_name ) );
        draw_spacer();
        draw_colored_text_wrap( point_pool_description( selected_pool ), c_white );
        if( cc_uistate.compatibility_pool && selected_pool == *cc_uistate.compatibility_pool &&
            std::find( cc_uistate.allowed_pools.begin(), cc_uistate.allowed_pools.end(),
                       selected_pool ) == cc_uistate.allowed_pools.end() ) {
            draw_spacer();
            draw_colored_text_wrap(
                _( "This mode was restored from the template but is not normally offered by this world.  If you switch away, only the world's allowed modes will remain available." ),
                c_yellow );
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_scenarios() const
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_scenario_list( u );
    const scenario *current_scenario = cc_uistate.get_selected_scenario();

    if( ImGui::BeginTable( "SCENARIO_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        if( current_scenario ) {
            std::string scenario_name = current_scenario->gender_appropriate_name( !u.get_gender() );
            if( current_scenario == get_scenario() ) {
                append_screen_reader_active( scenario_name );
            }
            setup_list_detail_ui( string_format( _( "Scenario: %s" ), scenario_name ) );
            draw_point_change( current_scenario->point_cost() - get_scenario()->point_cost() );
            char_creation::draw_scenario_details( u );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_professions() const
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_profession_list( u );

    if( ImGui::BeginTable( "PROFESSION_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const profession_id &selected_profession = cc_uistate.get_selected_profession();

        if( !selected_profession.is_null() ) {
            std::string profession_name = selected_profession->gender_appropriate_name( u.get_gender() );
            if( u.identity().prof->ident() == selected_profession ) {
                append_screen_reader_active( profession_name );
            }
            setup_list_detail_ui( string_format( _( "Profession: %s" ), profession_name ) );
            draw_point_change( selected_profession->point_cost() - u.identity().prof->point_cost() );
            char_creation::draw_profession_header( u );
            draw_spacer();
            if( ImGui::BeginTable( "PROFESSION_COLUMNS", 2 ) ) {
                ImGui::TableNextColumn();
                char_creation::draw_profession_inventory( u );
                ImGui::NewLine();
                ImGui::TableNextColumn();
                char_creation::draw_profession_details();
                ImGui::EndTable();
            }
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_backgrounds()
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_hobby_list( u );
    cc_uistate.recalc_hobbies_taken_list( u );

    if( ImGui::BeginTable( "BACKGROUNDS_MAIN", list_detail_columns(),
                           CHARACTER_CREATOR_TABLE_FLAGS ) ) {

        const profession_id selected_hobby = cc_uistate.get_selected_hobby();
        if( !selected_hobby.is_null() ) {
            std::string hobby_name = selected_hobby->gender_appropriate_name( u.get_gender() );
            if( u.identity().hobbies.count( &*selected_hobby ) ) {
                append_screen_reader_active( hobby_name );
            }
            setup_list_detail_ui( string_format( _( "Background: %s" ), hobby_name ) );
            ImGui::NewLine();
            draw_point_change( u.identity().hobbies.count( &*selected_hobby ) ? -selected_hobby->point_cost() :
                               selected_hobby->point_cost() );
            char_creation::draw_hobby_header( u );
            draw_spacer();
            if( ImGui::BeginTable( "BACKGROUNDS_COLUMNS", 2, ImGuiTableFlags_BordersInnerV,
                                   ImVec2( 0.0F, ImGui::GetContentRegionAvail().y ) ) ) {
                ImGui::TableNextColumn();
                char_creation::draw_hobby_details();
                ImGui::NewLine();
                ImGui::TableNextColumn();
                char_creation::draw_hobby_selected( u );
                ImGui::EndTable();
            }
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_stats()
{
    if( ImGui::BeginTable( "STATS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        setup_list_detail_ui( char_creation::get_character_stat_header( cc_uistate.selected_stat_index ) );
        ImGui::NewLine();
        char_creation::draw_stat_details( get_avatar() );
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_traits()
{
    const avatar &u = get_avatar();
    cc_uistate.recalc_trait_list( u );
    const trait_id selected_trait = cc_uistate.get_selected_trait();
    if( ImGui::BeginTable( "TRAITS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        if( !selected_trait.is_null() ) {
            std::string trait_name = selected_trait->name();
            if( u.has_trait( selected_trait ) ) {
                append_screen_reader_active( trait_name );
            }
            setup_list_detail_ui( trait_name );
            draw_spacer();
            draw_colored_text_wrap( selected_trait->desc(), c_white );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_skills()
{
    cc_uistate.recalc_skill_list();
    if( ImGui::BeginTable( "SKILLS_MAIN", list_detail_columns(), CHARACTER_CREATOR_TABLE_FLAGS ) ) {
        const skill_id selected_skill = cc_uistate.get_selected_skill();
        if( !selected_skill.is_null() ) {
            const avatar &u = get_avatar();
            setup_list_detail_ui( remove_color_tags( get_skill_entry_text( selected_skill, u ) ) );
            draw_spacer();
            if( legacy_point_pool( cc_uistate.pool ) ) {
                const int current_level = u.get_skill_level( selected_skill );
                const int next_level = character_creation_adjust_skill( cc_uistate.pool, current_level, 1 );
                const int next_cost = character_creation_skill_cost( next_level ) -
                                      character_creation_skill_cost( current_level );
                const point_pool_status status( u );
                const nc_color cost_color = next_cost <= status.spendable_points( cc_uistate.pool ) ?
                                            c_light_green : c_light_red;
                draw_colored_text_wrap( string_format( _( "Next upgrade cost: %d point(s)" ), next_cost ),
                                        cost_color );
                draw_spacer();
            }
            draw_colored_text_wrap( selected_skill->description(), c_white );
            draw_spacer();

            std::map<skill_id, int> prof_skills;
            const profession::StartingSkillList &pskills = u.identity().prof->skills();
            std::copy( pskills.begin(), pskills.end(),
                       std::inserter( prof_skills, prof_skills.begin() ) );

            char_creation::draw_skill_details( u, prof_skills, selected_skill );
        } else {
            setup_list_detail_ui();
        }
        ImGui::EndTable();
    }
}

void character_creator_ui_impl::draw_summary()
{
    avatar &u = get_avatar();
    const Character &who = get_player_character();
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 20.0f, 0.0f } );
    // One extra content-sized column holds the character preview when it is enabled, matching the
    // other tabs. This table sizes columns to their content (SizingFixedFit), so the preview simply
    // occupies its own right-hand column without disturbing the existing three.
    const int summary_cols = 3 + preview_extra_columns();
    if( ImGui::BeginTable( "DESCRIPTION_MAIN", summary_cols, CHARACTER_CREATOR_TABLE_FLAGS |
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX | ImGuiTableFlags_BordersInnerV ) ) {
        ImGui::TableNextColumn();

        char_creation::draw_character_stats( who, false );
        draw_spacer();
        char_creation::draw_character_skills( who );

        ImGui::NewLine();
        ImGui::TableNextColumn();
        char_creation::draw_character_traits( who );
        draw_spacer();
        char_creation::draw_character_proficiencies( who );
        draw_spacer();
        char_creation::draw_hobby_selected( u );

        ImGui::NewLine();
        ImGui::TableNextColumn();
        char_creation::draw_location( u );
        draw_spacer();
        if( char_creation::show_starting_city() ) {
            char_creation::draw_starting_city( u );
            draw_spacer();
        }
        char_creation::draw_starting_vehicle( who );
        draw_spacer();
        bool dummy = true;
        char_creation::draw_profession_bionics( dummy, _( "Bionics" ), *who.identity().prof );

        set_detail_scroll();

#if defined(TILES)
        if( character_preview_active() ) {
            ImGui::TableNextColumn();
            draw_character_preview_cell( u );
        }
#endif

        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

cataimgui::bounds character_creator_ui_impl::get_bounds()
{
    const ImVec2 viewport = ImGui::GetMainViewport()->WorkSize;
    return { 0, 0, viewport.x, viewport.y };
}
