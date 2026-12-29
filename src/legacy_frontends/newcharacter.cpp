#include "legacy_frontends/menus/newcharacter_internal.h"
#include "sim/world/world_runtime.h"

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
character_creator_uistate cc_uistate;
bool outfit = true;

void draw_colored_text_wrap( const std::string &original_text, nc_color color )
{
    cataimgui::draw_colored_text( original_text, color, ImGui::GetContentRegionAvail().x );
}

bool cities_enabled()
{
    return ccb::domains::character::chargen_cities_enabled();
}

void draw_spacer()
{
    ImGui::NewLine();
}

void set_detail_scroll()
{
    if( cc_uistate.scrolled_down ) {
        cc_uistate.scrolled_down = false;
        ImGui::SetScrollY( std::clamp( ImGui::GetScrollY() + ImGui::GetContentRegionAvail().y, 0.0f,
                                       ImGui::GetScrollMaxY() ) );
    } else if( cc_uistate.scrolled_up ) {
        cc_uistate.scrolled_up = false;
        ImGui::SetScrollY( std::clamp( ImGui::GetScrollY() - ImGui::GetContentRegionAvail().y, 0.0f,
                                       ImGui::GetScrollMaxY() ) );
    }
}
#if defined(TILES)
// tileset can actually produce a preview. Isometric tilesets are unsupported by
// render_character_preview (it always returns null for them), so excluding them here keeps an
// empty 1px "Preview" column from appearing on every tab. Kept as a predicate so the column count
// and the per-tab tables stay in agreement.
bool character_preview_active()
{
    return use_tiles && get_option<bool>( "USE_CHARACTER_PREVIEW" ) && tilecontext &&
           !tilecontext->is_isometric();
}
#endif

// Number of extra table columns the character preview adds (one when active, else none). Owns the
// #if TILES guard so callers can express their column count as base + this, keeping every table in
// agreement about when the preview column exists.
int preview_extra_columns()
{
#if defined(TILES)
    return character_preview_active() ? 1 : 0;
#else
    return 0;
#endif
}

// Column count for the per-tab list/detail tables: base of two (placeholder + detail) plus the
// preview column when it is enabled.
int list_detail_columns()
{
    return 2 + preview_extra_columns();
}

void setup_list_detail_ui( const std::string &header, float uilist_width )
{
    ImGui::TableSetupScrollFreeze( 0, 1 ); // Make top row always visible
#if defined(TILES)
    if( character_preview_active() ) {
        // Three columns: [placeholder | detail | preview]. The placeholder column must keep its
        // absolute width (a fraction of the viewport, matching the separate left-hand list window
        // it sits under) rather than a fraction of the table -- if it stayed a stretch column, the
        // fixed preview column would shrink it below that fraction and the detail text would slide
        // left out from under the list (the earlier dropped-character bug). So the placeholder is
        // pinned to viewport width, the detail column stretches to fill what remains, and the
        // preview column is fixed to the rendered sprite's width. The preview is ordinary cell
        // content, so it scrolls with the detail column instead of floating above it.
        const ImGuiStyle &style = ImGui::GetStyle();
        const float placeholder_w = uilist_width * ImGui::GetMainViewport()->WorkSize.x;
        int pw = 0;
        int ph = 0;
        character_preview_texture( get_avatar(), pw, ph );
        const float preview_w = pw > 0 ? pw + style.CellPadding.x * 2.0f + style.ScrollbarSize
                                : 1.0f;
        ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthFixed, placeholder_w );
        ImGui::TableSetupColumn( header.empty() ? _( "No entries found!" ) : header.c_str(),
                                 ImGuiTableColumnFlags_WidthStretch, 1.0f );
        ImGui::TableSetupColumn( _( "Preview" ), ImGuiTableColumnFlags_WidthFixed, preview_w );
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex( 2 );
        draw_character_preview_cell( get_avatar() );
        ImGui::TableSetColumnIndex( 1 ); // leave the cursor in the detail column for the caller
        set_detail_scroll();
        return;
    }
#endif
    // reserve space for uilist
    ImGui::TableSetupColumn( "", ImGuiTableColumnFlags_WidthStretch, uilist_width );
    ImGui::TableSetupColumn( header.empty() ? _( "No entries found!" ) : header.c_str(),
                             ImGuiTableColumnFlags_WidthStretch, 1.0f - uilist_width );
    ImGui::TableHeadersRow();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();

    set_detail_scroll();
}

std::string get_character_stat_name( int selected_stat_index )
{
    return uppercase_first_letter( _( io::enum_to_full_string(
                                          static_cast<character_stat>( selected_stat_index ) ) ) );
}

std::string get_skill_entry_text( const skill_id selected_skill, const avatar &u )
{
    int prof_skill_level = 0;
    for( auto &prof_skill : u.identity().prof->skills() ) {
        if( prof_skill.first == selected_skill ) {
            prof_skill_level += prof_skill.second;
            break;
        }
    }
    for( const profession *hobby : u.identity().hobbies ) {
        for( auto &hobby_skill : hobby->skills() ) {
            if( hobby_skill.first == selected_skill ) {
                prof_skill_level = std::max( prof_skill_level, hobby_skill.second );
                break;
            }
        }
    }

    const int my_skill = u.get_skill_level( selected_skill );
    auto green_if_positive = [&my_skill, &prof_skill_level]( const std::string & text ) {
        if( my_skill + prof_skill_level > 0 ) {
            return colorize( text, c_green );
        }
        return text;
    };
    std::string skill_entry_text = prof_skill_level == 0 ?
                                   string_format( "%s (%d)", selected_skill->name(), my_skill ) :
                                   string_format( "%s (%d + %d)", selected_skill->name(), my_skill, prof_skill_level );

    return green_if_positive( skill_entry_text );
}

uilist_entry get_uilist_entry( const std::string &name )
{
    // Keep entry labels visible in the ImGui character creator list even when
    // SCREEN_READER_MODE is enabled; blanking them leaves empty rows with only
    // the selection highlight bar.
    uilist_entry cc_entry( name );
    cc_entry.hotkey = input_event();

    return cc_entry;
}

void append_screen_reader_active( std::string &entry_text )
{
    if( get_option<bool>( "SCREEN_READER_MODE" ) ) {
        entry_text = entry_text.append( string_format( " - %s", _( "active" ) ) );
    }
}

void set_stat_base( avatar &u, character_stat stat, int amt )
{
    // minimum stat specific to character creator UI
    if( amt < CHARACTER_STAT_MIN ) {
        return;
    }
    switch( stat ) {
        case character_stat::STRENGTH:
            u.set_str_base( amt );
            break;
        case character_stat::DEXTERITY:
            u.set_dex_base( amt );
            break;
        case character_stat::INTELLIGENCE:
            u.set_int_base( amt );
            break;
        case character_stat::PERCEPTION:
            u.set_per_base( amt );
            break;
        default:
            break;
    }
}

std::string point_pool_name( pool_type pool )
{
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Survivor" );
        case pool_type::ONE_POOL:
            return _( "Single pool" );
        case pool_type::MULTI_POOL:
            return _( "Multiple pools" );
        case pool_type::TRANSFER:
            return _( "Transfer" );
    }
    return _( "Unknown" );
}

std::string point_pool_description( pool_type pool )
{
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Create any survivor you want.  Stats, traits and skills are not limited by points." );
        case pool_type::ONE_POOL:
            return _( "Legacy single-pool creation.  Stats, traits, scenario, profession, backgrounds and skills all draw from one shared pool." );
        case pool_type::MULTI_POOL:
            return _( "Legacy multiple-pool creation.  Stat points may pay for traits or skills, and trait points may pay for skills, but points cannot be borrowed in the opposite direction." );
        case pool_type::TRANSFER:
            return _( "Transferred characters bypass character creation." );
    }
    return std::string();
}

std::string colored_balance( int value )
{
    return colorize( std::to_string( value ), value < 0 ? c_light_red : c_light_green );
}

std::string point_pool_status_text( const Character &u, pool_type pool )
{
    const point_pool_status status( u );
    switch( pool ) {
        case pool_type::FREEFORM:
            return _( "Point mode: Survivor (unlimited)" );
        case pool_type::ONE_POOL:
            return string_format( _( "Points remaining: %s" ),
                                  colored_balance( status.one_pool_points_left() ) );
        case pool_type::MULTI_POOL:
            return string_format(
                       _( "Spendable points (shared, not additive) — stats: %1$s, traits: %2$s, skills: %3$s" ),
                       colored_balance( status.stat_points_left ),
                       colored_balance( status.trait_points_left ),
                       colored_balance( status.skill_points_left ) );
        case pool_type::TRANSFER:
            return std::string();
    }
    return std::string();
}

std::pair<int, int> selected_trait_points( const Character &u )
{
    int positive = 0;
    int negative = 0;
    for( const trait_id &trait : u.get_mutations( true ) ) {
        bool locked = get_scenario()->is_locked_trait( trait ) ||
                      u.identity().prof->is_locked_trait( trait );
        for( const profession *hobby : u.identity().hobbies ) {
            locked = locked || hobby->is_locked_trait( trait );
        }
        if( locked ) {
            continue;
        }
        if( trait->points > 0 ) {
            positive += trait->points;
        } else {
            negative -= trait->points;
        }
    }
    return { positive, negative };
}
static matype_id choose_ma_style( const character_type type, const std::vector<matype_id> &styles,
                                  const avatar &u )
{
    if( type == character_type::NOW || type == character_type::FULL_RANDOM ) {
        return random_entry( styles );
    }
    if( styles.size() == 1 ) {
        return styles.front();
    }

    input_context ctxt( "MELEE_STYLE_PICKER", keyboard_mode::keycode );
    ctxt.register_action( "SHOW_DESCRIPTION" );

    uilist menu;
    menu.allow_cancel = false;
    menu.title = _( "Select a style.\n" );
    menu.text = string_format( _( "STR: <color_white>%d</color>, DEX: <color_white>%d</color>, "
                                  "PER: <color_white>%d</color>, INT: <color_white>%d</color>\n"
                                  "Press [<color_yellow>%s</color>] for technique details and compatible weapons.\n" ),
                               u.get_str(), u.get_dex(), u.get_per(), u.get_int(),
                               ctxt.get_desc( "SHOW_DESCRIPTION" ) );
    ma_style_callback callback( 0, styles );
    menu.callback = &callback;
    menu.input_category = "MELEE_STYLE_PICKER";
    menu.additional_actions.emplace_back( "SHOW_DESCRIPTION", translation() );
    menu.desc_enabled = true;

    for( const matype_id &s : styles ) {
        const martialart &style = s.obj();
        menu.addentry_desc( style.name.translated(), style.description.translated() );
    }
    while( true ) {
        menu.query( true );
        const matype_id &selected = styles[menu.ret];
        if( query_yn( string_format( _( "Use the %s style?" ), selected.obj().name ) ) ) {
            return selected;
        }
    }
}


std::optional<std::string> query_for_template_name()
{
    static const std::set<int> fname_char_blacklist = {
#if defined(_WIN32)
        '\"', '*', '/', ':', '<', '>', '?', '\\', '|',
        '\x01', '\x02', '\x03', '\x04', '\x05', '\x06', '\x07',         '\x09',
        '\x0B', '\x0C',         '\x0E', '\x0F', '\x10', '\x11', '\x12',
        '\x13', '\x14',         '\x16', '\x17', '\x18', '\x19', '\x1A',
        '\x1C', '\x1D', '\x1E', '\x1F'
#else
        '/'
#endif
    };
    std::string title = _( "Name of template:" );
    std::string desc = _( "Keep in mind you may not use special characters like / in filenames" );

    string_input_popup_imgui spop( FULL_SCREEN_WIDTH - utf8_width( title ) - 8 );
    spop.set_label( title );
    spop.set_description( desc );
    for( int character : fname_char_blacklist ) {
        spop.add_callback( callback_input( character ), []() {
            return true;
        } );
    }

    std::string ret = spop.query();
    if( spop.cancelled() ) {
        return std::nullopt;
    } else {
        return ret;
    }
}

void reset_scenario( avatar &u, const scenario *scen )
{
    profession_sorter psorter;
    const auto permitted = scen->permitted_professions();
    const auto default_prof = *std::min_element( permitted.begin(), permitted.end(), psorter );

    u.identity().random_start_location = true;
    u.set_str_base( 8 );
    u.set_dex_base( 8 );
    u.set_int_base( 8 );
    u.set_per_base( 8 );
    set_scenario( scen );
    u.identity().prof = &default_prof.obj();

    u.identity().hobbies.clear();
    if( !scen->has_flag( flag_SKIP_DEFAULT_BACKGROUND ) ) {
        ccb::domains::character::add_default_background( u );
    };
    ccb::domains::character::clear_mutations( u );
    ccb::domains::character::recalc_hp( u );
    ccb::domains::character::empty_skills( u );
    ccb::domains::character::add_traits( u );
}

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace ccb::legacy_frontends
{

bool create_avatar( Character &u, character_type type, const std::string &tempname )
{
    loading_ui::done();
    u.set_wielded_item( item() );

    u.identity().prof = profession::generic();
    set_scenario( scenario::generic() );

    const bool interactive = type != character_type::NOW &&
                             type != character_type::FULL_RANDOM;
    const bool skip_to_description = type == character_type::RANDOM ||
                                     type == character_type::TEMPLATE;

    const std::vector<pool_type> world_pools = allowed_point_pools(
                get_option<std::string>( "CHARACTER_POINT_POOLS" ) );
    pool_type pool = world_pools.front();

    switch( type ) {
        case character_type::CUSTOM:
            set_chargen_outfit_gender( u, ccb::legacy_frontends::menus::newcharacter_detail::outfit );
            if( !get_option<std::string>( "DEF_CHAR_NAME" ).empty() ) {
                u.identity().name = get_option<std::string>( "DEF_CHAR_NAME" );
            }
            ccb::domains::character::randomize_blood( u );
            ccb::domains::character::randomize_cosmetics( u );
            break;
        case character_type::RANDOM:
            //random scenario, default name if exist
            u.randomize( true );
            sync_outfit_from_world( u );
            //tabs.position.last();
            break;
        case character_type::NOW:
            //default world, fixed scenario, random name
            u.randomize( false, true );
            sync_outfit_from_world( u );
            break;
        case character_type::FULL_RANDOM:
            //default world, random scenario, random name
            u.randomize( true, true );
            sync_outfit_from_world( u );
            break;
        case character_type::TEMPLATE:
            if( !load_avatar_template( u, tempname, /*out*/ pool ) ) {
                return false;
            }

            // We want to prevent recipes known by the template from being applied to the
            // new character. The recipe list will be rebuilt when entering the game.
            // Except if it is a character transfer template
            if( pool != pool_type::TRANSFER ) {
                ccb::domains::character::forget_all_recipes( u );
            }
            //tabs.position.last();
            break;
    }
    // Don't apply the default backgrounds on a template or scenario with SKIP_DEFAULT_BACKGROUND
    if( type != character_type::TEMPLATE &&
        !get_scenario()->has_flag( flag_SKIP_DEFAULT_BACKGROUND ) ) {
        ccb::domains::character::add_default_background( u );
    }

    auto nameExists = [&]( const std::string & name ) {
        return world_generator->current_world->save_exists( save_t::from_save_id( name ) ) &&
               !query_yn( _( "A save with the name '%s' already exists in this world.\n"
                             "Saving will overwrite the already existing character.\n\n"
                             "Continue anyways?" ), name );
    };
    u.set_body();

    if( pool == pool_type::TRANSFER ) {
        return true;
    }

    if( !interactive ) {
        // no window is created because "Play now" does not require any configuration
        if( nameExists( u.identity().name ) ) {
            return false;
        }
    } else {
        if( skip_to_description ) {
            cc_uistate.set_initial_tab( CHARCREATOR_SUMMARY );
        } else {
            cc_uistate.set_initial_tab( CHARCREATOR_POINTS );
        }
        character_creator_ui ccui;
        cc_uistate.generation_type = type;
        ccui.display( pool );
        if( cc_uistate.quit_to_main_menu ) {
            return false;
        }
    }
    save_avatar_template( u, _( "Last Character" ), pool );

    initialize_avatar( u, type );

    return true;
}

void initialize_avatar( Character &u, character_type type )
{
    u.initialize();

    for( const matype_id &ma : u.identity().prof->ma_known() ) {
        if( !u.progression().martial_arts_data->has_martialart( ma ) ) {
            u.progression().martial_arts_data->add_martialart( ma );
        }
    }

    if( !u.identity().prof->ma_choices().empty() ) {
        for( int i = 0; i < u.identity().prof->ma_choice_amount; i++ ) {
            std::vector<matype_id> styles;
            for( const matype_id &ma : u.identity().prof->ma_choices() ) {
                if( !u.progression().martial_arts_data->has_martialart( ma ) ) {
                    styles.push_back( ma );
                }
            }
            if( !styles.empty() ) {
                const matype_id ma_type = choose_ma_style( type, styles, u );
                u.progression().martial_arts_data->add_martialart( ma_type );
            } else {
                break;
            }
        }
    }

    for( const trait_id &t : ccb::domains::character::get_base_traits( u ) ) {
        std::vector<matype_id> styles;
        for( const matype_id &s : t->initial_ma_styles ) {
            if( !u.progression().martial_arts_data->has_martialart( s ) ) {
                styles.push_back( s );
            }
        }
        if( !styles.empty() ) {
            const matype_id ma_type = choose_ma_style( type, styles, u );
            u.progression().martial_arts_data->add_martialart( ma_type );
        }
    }

    // Select a random known style
    std::vector<matype_id> selectable_styles =
        u.progression().martial_arts_data->get_known_styles( false );
    if( !selectable_styles.empty() ) {
        std::vector<matype_id>::iterator it_max_priority = std::max_element( selectable_styles.begin(),
        selectable_styles.end(), []( const matype_id & a, const matype_id & b ) {
            return a->priority < b->priority;
        } );
        int max_priority = ( *it_max_priority )->priority;
        selectable_styles.erase( std::remove_if( selectable_styles.begin(),
        selectable_styles.end(), [max_priority]( const matype_id & style ) {
            return style->priority != max_priority;
        } ), selectable_styles.end() );
    }
    u.progression().martial_arts_data->set_style( random_entry( selectable_styles, style_none ) );

    auto &pets = ccb::domains::character::starting_pets( u );
    for( const mtype_id &elem : u.identity().prof->pets() ) {
        pets.push_back( elem );
    }

    const scenario *scen = get_scenario();
    if( scen->vehicle() != vproto_id::NULL_ID() ) {
        ccb::domains::character::starting_vehicle( u ) = scen->vehicle();
    } else {
        ccb::domains::character::starting_vehicle( u ) = u.identity().prof->vehicle();
    }

    const point_rel_om &offset = scen->get_origin_offset();
    if( offset != point_rel_om::zero ) {
        u.identity().world_origin = u.identity().world_origin.value_or( point_abs_om() ) + offset;
    }

}

} // namespace ccb::legacy_frontends

namespace ccb::legacy_frontends
{

void character_to_template( const Character &u, const std::string &name )
{
    save_avatar_template( u, name, pool_type::TRANSFER );
}

void save_avatar_template( const Character &u, const std::string &name, pool_type pool )
{
    write_to_file( PATH_INFO::templatedir() + name + ".template", [&]( std::ostream & fout ) {
        JsonOut jsout( fout, true );

        jsout.start_array();

        jsout.start_object();
        jsout.member( "limit", pool );
        jsout.member( "random_start_location", u.identity().random_start_location );
        jsout.member( "start_outskirts", u.identity().start_outskirts );
        if( !u.identity().random_start_location ) {
            jsout.member( "start_location", u.identity().start_location );
        }
        jsout.member( "outfit_gender", ccb::legacy_frontends::menus::newcharacter_detail::outfit );
        jsout.end_object();

        u.serialize( jsout );

        jsout.end_array();
    }, _( "player template" ) );
}

bool load_avatar_template( Character &u, const std::string &template_name, pool_type &pool )
{
    return read_from_file_json( PATH_INFO::templatedir_path() / ( template_name + ".template" ), [&](
    const JsonValue & jv ) {
        u.identity().start_outskirts = true;
        // Legacy templates are an object. Current templates are an array of 0, 1, or 2 objects.
        JsonObject legacy_template;
        if( jv.test_array() ) {
            // not a legacy template
            JsonArray template_array = jv;
            if( template_array.empty() ) {
                return;
            }

            JsonObject jobj = template_array.get_object( 0 );

            jobj.get_int( "stat_points", 0 );
            jobj.get_int( "trait_points", 0 );
            jobj.get_int( "skill_points", 0 );

            pool = static_cast<pool_type>( jobj.get_int( "limit" ) );

            u.identity().random_start_location = jobj.get_bool( "random_start_location", true );
            u.identity().start_outskirts = jobj.get_bool( "start_outskirts", true );
            const std::string jobj_start_location = jobj.get_string( "start_location", "" );

            ccb::legacy_frontends::menus::newcharacter_detail::outfit = jobj.get_bool( "outfit_gender", true );
            if( u.world() != nullptr ) {
                u.world()->transient_state().chargen_outfit_gender =
                    ccb::legacy_frontends::menus::newcharacter_detail::outfit;
            }

            // get_scenario()->allowed_start( loc.ident() ) is checked once scenario loads in load()
            for( const class start_location &loc : start_locations::get_all() ) {
                if( loc.id.str() == jobj_start_location ) {
                    u.identity().random_start_location = false;
                    u.identity().start_location = loc.id;
                    break;
                }
            }

            if( template_array.size() == 1 ) {
                return;
            }
            legacy_template = template_array.get_object( 1 );
        }

        u.deserialize( legacy_template );

        // If stored_calories the template is under a million (kcals < 1000), assume it predates the
        // kilocalorie-to-literal-calorie conversion and is off by a factor of 1000.
        if( u.get_stored_kcal() < 1000 ) {
            u.set_stored_kcal( 1000 * u.get_stored_kcal() );
        }

        if( MAP_SHARING::isSharing() ) {
            // just to make sure we have the right name
            u.identity().name = MAP_SHARING::getUsername();
        }
    } );
}

} // namespace ccb::legacy_frontends

character_creator_ui_impl::character_creator_ui_impl( character_creator_ui *parent ) :
    cataimgui::window( "CHARACTER_CREATOR",
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoNav )
{
    ui_parent = parent;
}

character_creator_ui::character_creator_ui()
{
    cc_callback = character_creator_callback( this );
}

std::shared_ptr<uilist> character_creator_ui::get_current_tab_uilist()
{
    return cc_uilist[static_cast<int>( cc_uistate.selected_tab )];
}

std::shared_ptr<uilist> character_creator_ui::get_tab_uilist( character_creator_tab tab )
{
    return cc_uilist[static_cast<int>( tab )];
}

void character_creator_ui::set_current_tab_uilist( const std::shared_ptr<uilist> &new_uilist )
{
    cc_uilist[static_cast<int>( cc_uistate.selected_tab )] = new_uilist;
}

input_context &character_creator_ui::get_current_tab_input()
{
    return cc_inputs[static_cast<int>( cc_uistate.selected_tab )];
}

void character_creator_ui::set_current_tab_input( const input_context &new_input )
{
    cc_inputs[static_cast<int>( cc_uistate.selected_tab )] = new_input;
}

void character_creator_ui::upon_switching_tab()
{
    setup_avatar();
    update_uilist_entries();
}

void character_creator_ui::setup_input_context( input_context &cc_ictxt, bool quick_value_change )
{
    const bool allow_reroll = cc_uistate.generation_type == character_type::RANDOM;

    cc_ictxt.register_action( "NEXT_TAB" );
    cc_ictxt.register_action( "PREV_TAB" );
    cc_ictxt.register_action( "QUIT" );
    cc_ictxt.register_action( "HELP_KEYBINDINGS" );

    cc_ictxt.register_action( "SAVE_TEMPLATE" );
    cc_ictxt.register_action( "RANDOMIZE_CHAR_NAME" );
    cc_ictxt.register_action( "RANDOMIZE_CHAR_DESCRIPTION" );
    if( !MAP_SHARING::isSharing() && allow_reroll ) {
        cc_ictxt.register_action( "REROLL_CHARACTER" );
        cc_ictxt.register_action( "REROLL_CHARACTER_WITH_SCENARIO" );
    }
    cc_ictxt.register_action( "CHANGE_GENDER" );
    cc_ictxt.register_action( "CHANGE_OUTFIT" );
    cc_ictxt.register_action( "CHANGE_NAME" );
    cc_ictxt.register_action( "CHANGE_AGE" );
    cc_ictxt.register_action( "CHANGE_HEIGHT" );
    cc_ictxt.register_action( "CHANGE_BLOOD_TYPE" );
    cc_ictxt.register_action( "CHANGE_START_OF_CATACLYSM" );
    cc_ictxt.register_action( "CHANGE_START_OF_GAME" );
    cc_ictxt.register_action( "RESET_CALENDAR" );
    cc_ictxt.register_action( "SCROLL_INFOBOX_UP" );
    cc_ictxt.register_action( "SCROLL_INFOBOX_DOWN" );
    cc_ictxt.register_action( "TOGGLE_TOP_BAR" );
    if( char_creation::show_starting_city() ) {
        cc_ictxt.register_action( "CHOOSE_CITY" );
    }
    cc_ictxt.register_action( "CHOOSE_LOCATION" );
    cc_ictxt.register_action( "TOGGLE_START_OUTSKIRTS" );
    if( quick_value_change ) {
        cc_ictxt.register_action( "INCREASE_VALUE" );
        cc_ictxt.register_action( "DECREASE_VALUE" );
    }
}

