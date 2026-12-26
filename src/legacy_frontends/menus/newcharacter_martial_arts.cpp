#include "legacy_frontends/menus/newcharacter_internal.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace
{
const bionic_id ma_bio_armor_arms( "bio_armor_arms" );
const bionic_id ma_bio_armor_legs( "bio_armor_legs" );
const bionic_id ma_bio_cqb( "bio_cqb" );
const skill_id ma_skill_unarmed( "unarmed" );
const weapon_category_id ma_weapon_category_OTHER_INVALID_WEAP_CAT( "OTHER_INVALID_WEAP_CAT" );

std::string ma_required_skill_as_string( const skill_id &skill, const int required_skill,
        const int player_skill )
{
    std::string difficulty_tag;
    if( required_skill <= player_skill ) {
        difficulty_tag = "good";
    } else {
        difficulty_tag = "bad";
    }
    return string_format( "<info>%s</info> <%s>(%d/%d)</%s>", skill->name(), difficulty_tag,
                          player_skill, required_skill, difficulty_tag );
}

class ma_details_ui
{
        friend class ma_details_ui_impl;
    public:
        void draw_ma_details_ui( const matype_id &style_selected );
};

class ma_details_ui_impl : public cataimgui::window
{
    public:
        std::string last_action;
        explicit ma_details_ui_impl( const matype_id &style_selected ) : cataimgui::window(
                string_format( _( "Martial art style details - %s" ),
                               style_selected.obj().name.translated().c_str() ),
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav ) {
            touch_scrollable = true;
            ma_style = style_selected;
        };
        void init_data();

    private:
        void draw_ma_details_text();

        size_t window_width = ImGui::GetMainViewport()->Size.x * 8 / 9;
        size_t window_height = ImGui::GetMainViewport()->Size.y * 8 / 9;

        bool general_info_group_collapsed = false;
        bool buffs_group_collapsed = false;
        bool techniques_group_collapsed = false;
        bool weapons_group_collapsed = false;

        matype_id ma_style;
        std::vector<std::string> general_info_text;
        std::map<std::string, std::vector<std::string>> buffs_text;
        std::map<std::string, std::vector<std::string>> techniques_text;
        std::map<std::string, std::string> weapons_text;
        int buffs_total = 0;
        int weapons_total = 0;

        cataimgui::scroll s = cataimgui::scroll::none;

    protected:
        void draw_controls() override;
};

void ma_details_ui::draw_ma_details_ui( const matype_id &style_selected )
{
    input_context ctxt( "MA_DETAILS_UI" );
    ma_details_ui_impl p_impl( style_selected );

    p_impl.init_data();

    ctxt.register_navigate_ui_list();
    ctxt.register_leftright();
    ctxt.register_action( "TOGGLE_GENERAL_INFO_GROUP" );
    ctxt.register_action( "TOGGLE_BUFFS_GROUP" );
    ctxt.register_action( "TOGGLE_TECHNIQUES_GROUP" );
    ctxt.register_action( "TOGGLE_WEAPONS_GROUP" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.set_timeout( 10 );

    while( true ) {
        ui_manager::redraw_invalidated();

        p_impl.last_action = ctxt.handle_input();

        if( p_impl.last_action == "QUIT" || !p_impl.get_is_open() ) {
            break;
        }
    }
}

void init_ma_general_info( const martialart &ma, std::vector<std::string> &general_info_text )
{
    if( ma.force_unarmed ) {
        general_info_text.emplace_back(
            _( "This style <bold>forces you to use unarmed strikes</bold>, even if wielding a weapon." ) );
    } else if( ma.allow_all_weapons ) {
        general_info_text.emplace_back( _( "This style can be used with <bold>all</bold> weapons." ) );
    } else if( ma.strictly_melee ) {
        general_info_text.emplace_back( _( "This is an <bold>armed</bold> combat style." ) );
    }
    if( ma.arm_block_with_bio_armor_arms || ma.arm_block != 99 ||
        ma.leg_block_with_bio_armor_legs || ma.leg_block != 99 ||
        ma.nonstandard_block != 99 ) {
        Character &u = get_player_character();
        int unarmed_skill = u.get_skill_level( ma_skill_unarmed );
        if( ccb::domains::character::has_active_bionic( u, ma_bio_cqb ) ) {
            unarmed_skill = BIO_CQB_LEVEL;
        }
        if( ma.arm_block_with_bio_armor_arms ) {
            general_info_text.emplace_back(
                _( "You can <info>arm block</info> by installing the <info>Arms Alloy Plating CBM</info>" ) );
        } else if( ma.arm_block != 99 ) {
            general_info_text.emplace_back( string_format( _( "You can <info>arm block</info> at %s" ),
                                            ma_required_skill_as_string( ma_skill_unarmed, ma.arm_block, unarmed_skill ) ) );
        }
        if( ma.leg_block_with_bio_armor_legs ) {
            general_info_text.emplace_back(
                _( "You can <info>leg block</info> by installing the <info>Legs Alloy Plating CBM</info>" ) );
        } else if( ma.leg_block != 99 ) {
            general_info_text.emplace_back( string_format( _( "You can <info>leg block</info> at %s" ),
                                            ma_required_skill_as_string( ma_skill_unarmed, ma.leg_block, unarmed_skill ) ) );
            if( ma.nonstandard_block != 99 ) {
                general_info_text.emplace_back( string_format(
                                                    _( "You can <info>block with mutated limbs</info> at %s" ),
                                                    ma_required_skill_as_string( ma_skill_unarmed, ma.nonstandard_block, unarmed_skill ) ) );
            }
        }
    }
    for( std::string &entry : general_info_text ) {
        entry = replace_colors( entry );
    }
}

void init_ma_buffs( const martialart &ma, int &buffs_total,
                    std::map<std::string, std::vector<std::string>> &buffs_text )
{
    auto buff_desc = [&]( const std::string & title, const std::vector<mabuff_id> &buffs,
    bool passive = false ) {
        for( const auto &buff : buffs ) {
            buffs_total++;
            std::vector<std::string> buff_lines =
                string_split( replace_colors( buff->get_description( nullptr, passive ) ), '\n' );
            buffs_text[title].insert( buffs_text[title].end(), buff_lines.begin(), buff_lines.end() );
        }
    };
    buff_desc( _( "Passive buffs" ), ma.static_buffs, true );
    buff_desc( _( "Move buffs" ), ma.onmove_buffs );
    buff_desc( _( "Pause buffs" ), ma.onpause_buffs );
    buff_desc( _( "Hit buffs" ), ma.onhit_buffs );
    buff_desc( _( "Miss buffs" ), ma.onmiss_buffs );
    buff_desc( _( "Attack buffs" ), ma.onattack_buffs );
    buff_desc( _( "Crit buffs" ), ma.oncrit_buffs );
    buff_desc( _( "Kill buffs" ), ma.onkill_buffs );
    buff_desc( _( "Dodge buffs" ), ma.ondodge_buffs );
    buff_desc( _( "Block buffs" ), ma.onblock_buffs );
    buff_desc( _( "Get hit buffs" ), ma.ongethit_buffs );
}

void init_ma_weapons( const martialart &ma, int &weapons_total,
                      std::map<std::string, std::string> &weapons_text )
{
    std::vector<itype_id> valid_ma_weapons;
    std::copy( ma.weapons.begin(), ma.weapons.end(), std::back_inserter( valid_ma_weapons ) );
    for( const itype *itp : item_controller->all() ) {
        const itype_id &weap_id = itp->get_id();
        if( ma.has_weapon( weap_id ) ) {
            valid_ma_weapons.emplace_back( weap_id );
        }
    }
    if( valid_ma_weapons.empty() ) {
        return;
    }
    Character &player = get_player_character();
    std::map<weapon_category_id, std::vector<std::string>> weaps_by_cat;
    std::sort( valid_ma_weapons.begin(), valid_ma_weapons.end(),
    []( const itype_id & w1, const itype_id & w2 ) {
        return localized_compare( item::nname( w1 ), item::nname( w2 ) );
    } );
    for( const itype_id &w : valid_ma_weapons ) {
        const bool carrying = player.has_item_with( [&w]( const item & it ) {
            return it.typeId() == w;
        } );
        const std::string wname = player.get_wielded_item() && player.get_wielded_item()->typeId() == w ?
                                  colorize( item::nname( w ) + _( " (wielded)" ), c_light_cyan ) :
                                  carrying ? colorize( item::nname( w ), c_yellow ) : item::nname( w );
        bool cat_found = false;
        for( const weapon_category_id &w_cat : w->weapon_category ) {
            if( ma.weapon_category.empty() || ma.weapon_category.count( w_cat ) > 0 ) {
                weaps_by_cat[w_cat].push_back( wname );
                cat_found = true;
            }
        }
        if( !cat_found ) {
            weaps_by_cat[ma_weapon_category_OTHER_INVALID_WEAP_CAT].push_back( wname );
        }
        weapons_total++;
    }
    bool has_other_cat = false;
    for( auto &weaps : weaps_by_cat ) {
        if( weaps.first == ma_weapon_category_OTHER_INVALID_WEAP_CAT ) {
            has_other_cat = true;
            continue;
        }
        weaps.second.erase( std::unique( weaps.second.begin(), weaps.second.end() ), weaps.second.end() );
        const std::string w_cat = weaps.first.is_valid() ?
                                  weaps.first->name().translated() :
                                  weaps.first.str() + " - MISSING JSON DEFINITION";
        weapons_text.emplace( w_cat, enumerate_as_string( weaps.second ) );
    }
    if( has_other_cat ) {
        std::vector<std::string> &weaps = weaps_by_cat[ma_weapon_category_OTHER_INVALID_WEAP_CAT];
        weaps.erase( std::unique( weaps.begin(), weaps.end() ), weaps.end() );
        weapons_text.emplace( _( "OTHER" ), enumerate_as_string( weaps ) );
    }
}

void ma_details_ui_impl::init_data()
{
    general_info_text.clear();
    buffs_text.clear();
    techniques_text.clear();
    weapons_text.clear();

    buffs_total = 0;
    weapons_total = 0;

    if( ma_style.str().empty() ) {
        return;
    }
    const martialart &ma = ma_style.obj();
    init_ma_general_info( ma, general_info_text );
    init_ma_buffs( ma, buffs_total, buffs_text );
    for( const auto &tech : ma.techniques ) {
        std::vector<std::string> technique_lines =
            string_split( replace_colors( tech.obj().get_description() ), '\n' );
        techniques_text[tech.obj().name.translated()] = technique_lines;
    }
    init_ma_weapons( ma, weapons_total, weapons_text );
}

void ma_details_ui_impl::draw_ma_details_text()
{
    if( !general_info_text.empty() &&
        ImGui::CollapsingHeader( _( "General info" ),
                                 general_info_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : general_info_text ) {
            cataimgui::TextColoredParagraph( c_light_gray, entry );
            ImGui::NewLine();
        }
    }

    if( !buffs_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Buffs (%d in %d categories)" ),
                                 buffs_total, buffs_text.size() ).c_str(),
                                 buffs_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : buffs_text ) {
            cataimgui::TextColoredParagraph( c_header, entry.first );
            ImGui::NewLine();
            for( const auto &buff_line : entry.second ) {
                cataimgui::TextColoredParagraph( c_light_gray, buff_line );
                ImGui::NewLine();
            }
            ImGui::Separator();
        }
    }

    if( !techniques_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Techniques (%d)" ), techniques_text.size() ).c_str(),
                                 techniques_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : techniques_text ) {
            cataimgui::TextColoredParagraph( c_header, _( "Technique: " ) );
            ImGui::SameLine();
            cataimgui::TextColoredParagraph( c_bold, entry.first );
            ImGui::NewLine();
            for( const auto &technique_line : entry.second ) {
                cataimgui::TextColoredParagraph( c_light_gray, technique_line );
                ImGui::NewLine();
            }
            ImGui::Separator();
        }
    }

    if( !weapons_text.empty() &&
        ImGui::CollapsingHeader( string_format( _( "Weapons (%d in %d categories)" ),
                                 weapons_total, weapons_text.size() ).c_str(),
                                 weapons_group_collapsed ? ImGuiTreeNodeFlags_None : ImGuiTreeNodeFlags_DefaultOpen ) ) {
        for( const auto &entry : weapons_text ) {
            cataimgui::TextColoredParagraph( c_header, entry.first );
            ImGui::NewLine();
            cataimgui::TextColoredParagraph( c_white, entry.second );
            ImGui::NewLine();
            ImGui::Separator();
        }
    }

    cataimgui::set_scroll( s );
}

void ma_details_ui_impl::draw_controls()
{
    ImGui::SetWindowSize( ImVec2( window_width, window_height ), ImGuiCond_Once );

    if( last_action == "QUIT" ) {
        return;
    } else if( last_action == "TOGGLE_GENERAL_INFO_GROUP" ) {
        general_info_group_collapsed = !general_info_group_collapsed;
    } else if( last_action == "TOGGLE_BUFFS_GROUP" ) {
        buffs_group_collapsed = !buffs_group_collapsed;
    } else if( last_action == "TOGGLE_TECHNIQUES_GROUP" ) {
        techniques_group_collapsed = !techniques_group_collapsed;
    } else if( last_action == "TOGGLE_WEAPONS_GROUP" ) {
        weapons_group_collapsed = !weapons_group_collapsed;
    } else if( last_action == "UP" ) {
        s = cataimgui::scroll::line_up;
    } else if( last_action == "DOWN" ) {
        s = cataimgui::scroll::line_down;
    } else if( last_action == "LEFT" ) {
        ImGui::SetScrollX( ImGui::GetScrollX() - ImGui::CalcTextSize( "x" ).x );
    } else if( last_action == "RIGHT" ) {
        ImGui::SetScrollX( ImGui::GetScrollX() + ImGui::CalcTextSize( "x" ).x );
    } else if( last_action == "PAGE_UP" ) {
        s = cataimgui::scroll::page_up;
    } else if( last_action == "PAGE_DOWN" ) {
        s = cataimgui::scroll::page_down;
    } else if( last_action == "HOME" ) {
        s = cataimgui::scroll::begin;
    } else if( last_action == "END" ) {
        s = cataimgui::scroll::end;
    }

    draw_ma_details_text();
}

} // namespace

namespace ccb::legacy_frontends::menus::newcharacter_detail
{
void show_ma_details_ui( const matype_id &style_selected )
{
    ma_details_ui new_instance;
    new_instance.draw_ma_details_ui( style_selected );
}

bool ma_style_callback::key( const input_context &ctxt, const input_event &event, int entnum,
                             uilist * )
{
    const std::string &action = ctxt.input_to_action( event );
    if( entnum < static_cast<int>( offset ) || action != "SHOW_DESCRIPTION" )  {
        return false;
    }

    matype_id style_selected;
    const size_t index = entnum;
    if( index >= offset && index - offset < styles.size() ) {
        style_selected = styles[index - offset];
    }

    show_ma_details_ui( style_selected );

    return true;
}

} // namespace ccb::legacy_frontends::menus::newcharacter_detail

std::optional<martial_style_choice> query_martial_style_choice( const Character &you,
        std::optional<unsigned int> activating_bionic )
{
    enum {
        KEEP_HANDS_FREE = 0,
        AUTO_STYLE,
        STYLE_OFFSET
    };
    const auto &arts = *you.progression().martial_arts_data;
    auto selectable_styles = available_martial_styles( you, activating_bionic );

    input_context ctxt( "MELEE_STYLE_PICKER", keyboard_mode::keycode );
    ctxt.register_action( "SHOW_DESCRIPTION" );

    uilist kmenu;
    kmenu.title = _( "Select a style.\n" );
    kmenu.text = string_format( _( "STR: <color_white>%d</color>, DEX: <color_white>%d</color>, "
                                   "PER: <color_white>%d</color>, INT: <color_white>%d</color>\n"
                                   "Press [<color_yellow>%s</color>] for technique details and compatible weapons.\n" ),
                                you.get_str(), you.get_dex(), you.get_per(), you.get_int(),
                                ctxt.get_desc( "SHOW_DESCRIPTION" ) );
    ma_style_callback callback( static_cast<size_t>( STYLE_OFFSET ), selectable_styles );
    kmenu.callback = &callback;
    kmenu.input_category = "MELEE_STYLE_PICKER";
    kmenu.additional_actions.emplace_back( "SHOW_DESCRIPTION", translation() );
    kmenu.desc_enabled = true;
    kmenu.addentry_desc( KEEP_HANDS_FREE, true, 'h',
                         arts.keep_hands_free ? _( "Keep hands free (on)" ) : _( "Keep hands free (off)" ),
                         _( "When this is enabled, player won't wield things unless explicitly told to." ) );

    kmenu.addentry_desc( AUTO_STYLE, true, 'a',
                         arts.auto_style ? _( "Switch style with weapon (on)" ) :
                         _( "Switch style with weapon (off)" ),
                         _( "Automatically select a learned style for your weapon.  While enabled, selecting a style remembers it as the preference for this weapon type (or for empty hands)." ) );

    kmenu.selected = STYLE_OFFSET;

    if( selectable_styles.size() > 1 ) {
        std::sort( selectable_styles.begin() + 1, selectable_styles.end(),
        []( const matype_id & a, const matype_id & b ) {
            return localized_compare( a->name.translated(), b->name.translated() );
        } );
    }

    for( size_t i = 0; i < selectable_styles.size(); i++ ) {
        const martialart &style = selectable_styles[i].obj();
        const bool selected = selectable_styles[i] == arts.selected_style();
        std::string entry_text = style.name.translated();
        if( selected ) {
            kmenu.selected = i + STYLE_OFFSET;
            entry_text = colorize( entry_text, c_pink );
        }
        kmenu.addentry_desc( i + STYLE_OFFSET, true, -1, entry_text,
                             style.description.translated() );
    }

    kmenu.query();
    int selection = kmenu.ret;

    if( selection >= STYLE_OFFSET &&
        static_cast<size_t>( selection - STYLE_OFFSET ) < selectable_styles.size() ) {
        return martial_style_choice{ martial_style_action::select, selectable_styles[selection - STYLE_OFFSET] };
    }
    if( selection == AUTO_STYLE ) {
        return martial_style_choice{ martial_style_action::toggle_auto, matype_id() };
    }
    if( selection == KEEP_HANDS_FREE ) {
        return martial_style_choice{ martial_style_action::toggle_hands_free, matype_id() };
    }
    return std::nullopt;
}
