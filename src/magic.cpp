#include "magic.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h"
#include "enums.h"
#include "game_constants.h"
#include "imgui/imgui.h"
#include "input_context.h"
#include "localized_comparator.h"
#include "map.h"
#include "messages.h"
#include "mutation.h"
#include "npc.h"
#include "npc_attack.h"
#include "output.h"
#include "ranged.h"
#include "requirements.h"
#include "string_formatter.h"
#include "translations.h"
#include "uilist.h"

static const trait_id trait_NONE( "NONE" );

namespace ccb::internal::magic_split
{
bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( "%s", msg );
}

void notify_popup_or_headless( const char *source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, "%s", msg );
        return;
    }
    popup( "%s", msg );
}

void blood_magic( Character *you, int cost )
{
    std::vector<bodypart_id> parts;
    for( const bodypart_id &bp : you->get_all_body_parts( get_body_part_flags::only_main ) ) {
        parts.push_back( bp );
    }
    int action = -1;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( parts.size() );
        for( size_t idx = 0; idx < parts.size(); ++idx ) {
            const bodypart_id &bp = parts[idx];
            const int hp_cur = you->get_part_hp_cur( bp );
            const std::pair<std::string, nc_color> &hp = get_hp_bar( hp_cur, you->get_part_hp_max( bp ) );
            options.push_back( {
                static_cast<int>( idx ),
                bp.id().str(),
                string_format( "%s (%s)", body_part_hp_bar_ui_text( bp ), hp.first ),
                hp_cur > cost
            } );
        }
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "magic::blood_magic", _( "Choose part\nto draw blood from." ), options, true );
        if( !chosen.has_value() || *chosen < 0 ||
            static_cast<size_t>( *chosen ) >= parts.size() ||
            !options[static_cast<size_t>( *chosen )].enabled ) {
            return;
        }
        action = *chosen;
    } else {
        std::vector<uilist_entry> uile;
        int i = 0;
        for( const bodypart_id &bp : parts ) {
            const int hp_cur = you->get_part_hp_cur( bp );
            uilist_entry entry( i, hp_cur > cost, i + 49, body_part_hp_bar_ui_text( bp ) );

            const std::pair<std::string, nc_color> &hp = get_hp_bar( hp_cur, you->get_part_hp_max( bp ) );
            entry.ctxt = colorize( hp.first, hp.second );
            uile.emplace_back( entry );
            i++;
        }
        while( action < 0 ) {
            action = uilist( _( "Choose part\nto draw blood from." ), uile );
        }
    }
    you->mod_part_hp_cur( parts[action], - cost );
    you->mod_pain( std::max( 1, cost / 3 ) );
}
} // namespace ccb::internal::magic_split

std::optional<tripoint_bub_ms> spell::select_target( Creature *source )
{
    const map &here = get_map();

    tripoint_bub_ms target = source->pos_bub();
    bool target_is_valid = false;
    if( range( *source ) > 0 && !is_valid_target( spell_target::none ) &&
        !has_flag( spell_flag::RANDOM_TARGET ) ) {
        if( source->is_avatar() ) {
            int headless_tries = 0;
            do {
                avatar &source_avatar = *source->as_avatar();
                std::vector<tripoint_bub_ms> trajectory = target_handler::mode_spell( source_avatar, *this, true,
                    true );
                if( !trajectory.empty() ) {
                    target = trajectory.back();
                    target_is_valid = is_valid_target( source_avatar, target );
                    if( !( is_valid_target( spell_target::ground ) || source_avatar.sees( here, target ) ) ) {
                        target_is_valid = false;
                    }
                } else {
                    target_is_valid = false;
                }
                if( !target_is_valid ) {
                    if( ccb::internal::magic_split::confirm_yn_or_headless( "magic::stop_targeting",
                            _( "Stop targeting?  Time spent will be lost." ) ) ) {
                        return std::nullopt;
                    }
                    if( ccb::core::has_active_ui_prompt_hook() && ++headless_tries >= 8 ) {
                        return std::nullopt;
                    }
                }
            } while( !target_is_valid );
        } else if( source->is_npc() ) {
            npc &source_npc = *source->as_npc();
            npc_attack_spell npc_spell( id() );
            // recalculate effectiveness because it's been a few turns since the npc started casting.
            const npc_attack_rating effectiveness = npc_spell.evaluate( source_npc,
                source_npc.last_target.lock().get() );
            if( effectiveness < 0 ) {
                add_msg_debug( debugmode::debug_filter::DF_NPC, "%s cancels casting %s, target lost",
                               source_npc.disp_name(), name() );
                return std::nullopt;
            } else {
                target = effectiveness.target();
            }
        } // TODO: move monster spell attack targeting here
    } else if( has_flag( spell_flag::RANDOM_TARGET ) ) {
        const std::optional<tripoint_bub_ms> target_ = random_valid_target( *source, source->pos_bub() );
        if( !target_ ) {
            if( !type->description.empty() ) {
                source->add_msg_if_player( game_message_params{ m_bad, gmf_bypass_cooldown },
                                           _( "You can't find a suitable target." ) );
            }
            return std::nullopt;
        }
        target = *target_;
    }
    return target;
}

static void refresh_favorite( uilist *menu, std::vector<spell *> known_spells )
{
    for( uilist_entry &entry : menu->entries ) {
        if( get_player_character().magic->is_favorite( known_spells[entry.retval]->id() ) ) {
            entry.extratxt.left = 0;
            entry.extratxt.txt = _( "*" );
            entry.extratxt.color = c_white;
        } else {
            entry.extratxt.txt = "";
        }
    }
}

namespace
{
class spellcasting_callback : public uilist_callback
{
    private:
        std::vector<spell *> known_spells;
        cataimgui::scroll spell_info_scroll = cataimgui::scroll::none;
        void display_spell_info( size_t index );
    public:
        // invlets reserved for special functions
        static const std::set<int> reserved_invlets;
        bool casting_ignore;

        spellcasting_callback( std::vector<spell *> &spells,
                               bool casting_ignore ) : known_spells( spells ),
            casting_ignore( casting_ignore ) {}
        bool key( const input_context &ctxt, const input_event &event, int entnum,
                  uilist *menu ) override {
            const std::string &action = ctxt.input_to_action( event );
            if( action == "CAST_IGNORE" ) {
                casting_ignore = !casting_ignore;
                return true;
            } else if( action == "CHOOSE_INVLET" ) {
                int invlet = 0;
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                            "magic::choose_invlet", _( "Choose a new hotkey for this spell." ) ) ) {
                        if( !input->empty() ) {
                            invlet = static_cast<int>( static_cast<unsigned char>( ( *input )[0] ) );
                        }
                    }
                } else {
                    invlet = popup_getkey( _( "Choose a new hotkey for this spell." ) );
                }
                if( inv_chars.valid( invlet ) ) {
                    if( spellcasting_callback::reserved_invlets.count( invlet ) ) {
                        ccb::internal::magic_split::notify_popup_or_headless( "magic::reserved_hotkey",
                                _( "Can't use a reserved hotkey." ) );
                    } else {
                        const bool invlet_set = get_player_character().magic->set_invlet(
                                                    known_spells[entnum]->id(), invlet );
                        if( !invlet_set ) {
                            if( ccb::internal::magic_split::confirm_yn_or_headless( "magic::swap_hotkeys",
                                    _( "Hotkey already used.  Swap hotkeys?" ) ) ) {
                                get_player_character().magic->swap_invlet( known_spells[entnum]->id(), invlet );
                                ccb::internal::magic_split::notify_popup_or_headless(
                                    "magic::hotkey_set",
                                    string_format(
                                        _( "%c set.  Close and reopen spell menu to refresh list with changes." ),
                                        invlet ) );
                            }
                        } else {
                            ccb::internal::magic_split::notify_popup_or_headless(
                                "magic::hotkey_set",
                                string_format(
                                    _( "%c set.  Close and reopen spell menu to refresh list with changes." ),
                                    invlet ) );
                        }
                    }
                } else {
                    ccb::internal::magic_split::notify_popup_or_headless( "magic::hotkey_removed",
                            _( "Hotkey removed." ) );
                    get_player_character().magic->rem_invlet( known_spells[entnum]->id() );
                }
                return true;
            } else if( action == "SCROLL_FAVORITE" ) {
                get_player_character().magic->toggle_favorite( known_spells[entnum]->id() );
                refresh_favorite( menu, known_spells );
            } else if( action == "SCROLL_UP_SPELL_MENU" ) {
                spell_info_scroll = cataimgui::scroll::line_up;
            } else if( action == "SCROLL_DOWN_SPELL_MENU" ) {
                spell_info_scroll = cataimgui::scroll::line_down;
            }
            return false;
        }

        float desired_extra_space_right( ) override {
            return std::clamp( float( EVEN_MINIMUM_TERM_WIDTH * ImGui::CalcTextSize( "X" ).x ),
                               ImGui::GetMainViewport()->Size.x * 3 / 8, ImGui::GetMainViewport()->Size.x );
        }

        void refresh( uilist *menu ) override {
            ImGui::TableSetColumnIndex( 2 );
            ImGui::SameLine( 0.0, -1.0 );
            ImVec2 info_size = ImGui::GetContentRegionAvail();
            info_size.y -= ImGui::GetTextLineHeightWithSpacing();
            if( ImGui::BeginChild( "spell info", info_size, ImGuiChildFlags_None,
                                   ImGuiWindowFlags_None ) ) {
                if( menu->previewing >= 0 && static_cast<size_t>( menu->previewing ) < known_spells.size() ) {
                    display_spell_info( menu->previewing );
                }
            }
            ImGui::EndChild();
            std::string ignore_string = casting_ignore ? _( "Ignore Distractions" ) :
                                        _( "Popup Distractions" );
            ImGui::TextColored( casting_ignore ? c_red : c_light_green, "%s %s", "[I]", ignore_string.c_str() );
            ImGui::SameLine();
            if( cataimgui::BeginRightAlign( "hotkeys" ) ) {
                ImGui::TextColored( c_yellow, "%s", _( "Assign Hotkey [=]" ) );
                cataimgui::EndRightAlign();
            }
        }
};
} // namespace

const std::set<int> spellcasting_callback::reserved_invlets { 'I', '=', '*' };

namespace ccb::internal::magic_split
{
const std::set<int> &reserved_spell_invlets()
{
    return spellcasting_callback::reserved_invlets;
}
} // namespace ccb::internal::magic_split

void spellcasting_callback::display_spell_info( size_t index )
{
    const spell &sp = *known_spells[ index ];
    Character &pc = get_player_character();

    cataimgui::set_scroll( spell_info_scroll );
    ImGui::TextColored( c_yellow, "%s", sp.spell_class() == trait_NONE ? _( "Classless" ) :
                        sp.spell_class()->name().c_str() );
    std::string desc = sp.description();
    parse_tags( desc, *get_avatar().as_character(), *get_avatar().as_character() );
    std::vector<std::string> lines = string_split( desc, '\n' );
    for( std::string &l : lines ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    std::vector<std::string> lines2 = string_split( sp.enumerate_spell_data( pc ), '\n' );
    for( std::string &l : lines2 ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    if( sp.is_channeling_spell() ) {
        cataimgui::TextColoredParagraph( c_light_blue,
                                         _( "Passing turns after casting this spell will actively channel it, causing continued effects." ) );
        ImGui::NewLine();
    }

    // Calculates temp_level_adjust from EoC, saves it to the spell for later use, and prepares to display the result
    int temp_level_adjust = sp.get_temp_level_adjustment();
    std::string temp_level_adjust_string;
    if( temp_level_adjust < 0 ) {
        temp_level_adjust_string = " (-" + std::to_string( -temp_level_adjust ) + ")";
    } else if( temp_level_adjust > 0 ) {
        temp_level_adjust_string = " (+" + std::to_string( temp_level_adjust ) + ")";
    }
    const bool is_psi = sp.has_flag( spell_flag::PSIONIC );

    double column_width = ImGui::GetContentRegionAvail().x / 2.0;
    if( ImGui::BeginTable( "data", 2 ) ) {
        ImGui::TableSetupColumn( "current level", ImGuiTableColumnFlags_WidthFixed, column_width );
        ImGui::TableSetupColumn( "max level", ImGuiTableColumnFlags_WidthFixed, column_width );

        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d%s%s", is_psi ? _( "Power Level" ) : _( "Spell Level" ),
                     sp.get_effective_level(),
                     sp.is_max_level( pc ) ? _( " (MAX)" ) : "", temp_level_adjust_string.c_str() );
        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d", _( "Max Level" ), sp.get_max_level( pc ) );

        ImGui::TableNextColumn();

        if( !sp.valid_caster_condition( pc ) ) {
            cataimgui::draw_colored_text( sp.failed_caster_condition_message(), c_light_red, column_width );
        } else {
            cataimgui::draw_colored_text( sp.colorized_fail_percent( pc ), c_white );
        }
        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d", _( "Difficulty" ), sp.get_difficulty( pc ) );

        ImGui::TableNextColumn();
        ImGui::Text( "%s: ", _( "Current Exp" ) );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( c_light_green, "%d", sp.xp() );
        ImGui::TableNextColumn();
        ImGui::Text( "%s: ", _( "to Next Level" ) );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( c_light_green, "%d", sp.exp_to_next_level() );

        ImGui::EndTable();
    }
    ImGui::NewLine();

    const bool cost_encumb = sp.energy_cost_encumbered( pc );
    if( pc.magic->has_enough_energy( pc, sp ) ) {
        std::string cost_string = cost_encumb ? _( "Casting Cost (impeded)" ) : _( "Casting Cost" );
        std::string psi_cost_string = cost_encumb ? _( "Channeling Cost (impeded)" ) :
                                      _( "Channeling Cost" );
        std::string energy_cur = sp.energy_source() == magic_energy_type::hp ? "" :
                                 string_format( _( " (%s current)" ), sp.energy_cur_string( pc ) );
        cataimgui::draw_colored_text( string_format( "%s: %s %s%s",
                is_psi ? psi_cost_string.c_str() : cost_string.c_str(),
                sp.energy_cost_string( pc ).c_str(),
                sp.energy_string().c_str(), energy_cur.c_str() ) );
    } else {
        ImGui::TextColored( c_red, "%s %s", _( "Not Enough" ), sp.energy_string().c_str() );
        ImGui::SameLine( 0, 0 );
        cataimgui::draw_colored_text( string_format( ": %s %s",
                sp.energy_cost_string( pc ).c_str(),
                sp.energy_string().c_str() ) );
    }
    const bool c_t_encumb = sp.casting_time_encumbered( pc );
    std::string psi_cast_time = c_t_encumb ? _( "Channeling Time (impeded)" ) : _( "Channeling Time" );
    std::string cast_time = c_t_encumb ? _( "Casting Time (impeded)" ) : _( "Casting Time" );
    ImGui::Text( "%s: ", is_psi ? psi_cast_time.c_str() : cast_time.c_str() );
    ImGui::SameLine( 0, 0 );
    ImGui::TextColored( c_t_encumb ? c_red : c_white, "%s",
                        ccb::internal::magic_split::moves_to_string( sp.casting_time( pc ) ).c_str() );

    std::string targets;
    if( sp.is_valid_target( spell_target::none ) ) {
        targets = _( "self" );
    } else {
        targets = sp.enumerate_targets();
    }
    ImGui::Text( "%s: %s", _( "Valid Targets" ), targets.c_str() );
    ImGui::NewLine();

    std::string target_ids;
    target_ids = sp.list_targeted_monster_names();
    if( !target_ids.empty() ) {
        ImGui::TextWrapped( _( "Only affects the monsters: %s" ), target_ids.c_str() );
        ImGui::NewLine();
    }

    // Range / AOE in two columns
    std::string range = sp.range( pc ) <= 0 ? _( "self" ) : std::to_string( sp.range( pc ) );
    ImGui::Text( "%s: %s", _( "Range" ), range.c_str() );

    const ccb::internal::magic_split::spell_display_summary summary =
        ccb::internal::magic_split::build_spell_display_summary( sp, pc );
    if( !summary.aoe_line.empty() ) {
        ImGui::Text( "%s", summary.aoe_line.c_str() );
    }
    if( !summary.effect_prefix.empty() ) {
        ImGui::Text( "%s: ", summary.effect_prefix.c_str() );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( summary.effect_color, "%s", summary.effect_text.c_str() );
    } else if( !summary.effect_text.empty() ) {
        ImGui::TextColored( summary.effect_color, "%s", summary.effect_text.c_str() );
    }

    // Show duration for spells that endure
    if( sp.duration( pc ) > 0 || sp.has_flag( spell_flag::PERMANENT ) ||
        sp.has_flag( spell_flag::PERMANENT_ALL_LEVELS ) ) {
        ImGui::Text( "%s: %s", _( "Duration" ), sp.duration_string( pc ).c_str() );
    }

    if( sp.has_components() ) {
        ImGui::NewLine();
        if( !sp.components().get_components().empty() ) {
            for( const std::string &line : sp.components().get_folded_components_list(
                     &pc, 0, c_light_gray, pc.crafting_inventory( pc.pos_bub(), 0, false ), return_true<item> ) ) {
                cataimgui::TextColoredParagraph( c_white, line );
                ImGui::NewLine();
            }
        }
        if( !( sp.components().get_tools().empty() && sp.components().get_qualities().empty() ) ) {
            for( const std::string &line : sp.components().get_folded_tools_list(
                     &pc, 0, c_light_gray, pc.crafting_inventory( pc.pos_bub(), 0, false ) ) ) {
                cataimgui::TextColoredParagraph( c_white, line );
                ImGui::NewLine();
            }
        }
    }
}

spell &known_magic::select_spell( Character &guy )
{
    std::vector<spell *> known_spells_sorted = get_spells();

    // Sort the spell lists by 3 dimensions.
    sort( known_spells_sorted.begin(), known_spells_sorted.end(),
    [&guy, this]( spell * left, spell * right ) -> int {
        const bool l_fav = guy.magic->is_favorite( left->id() );
        const bool r_fav = guy.magic->is_favorite( right->id() );
        // 1. Favorite spells before non-favorite
        if( l_fav != r_fav )
        {
            return l_fav > r_fav;
        }
        const int l_invlet = get_invlet( left->id() );
        const int r_invlet = get_invlet( right->id() );
        // 2. By invlet, if present (but in allowed_chars order; e.g.,
        //    lower-case first)
        if( l_invlet != r_invlet )
        {
            return inv_chars.ordinal( l_invlet ) < inv_chars.ordinal( r_invlet );
        }
        // 3. By spell name
        return strcmp( left->name().c_str(), right->name().c_str() ) < 0;
    } );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( known_spells_sorted.size() );
        for( size_t i = 0; i < known_spells_sorted.size(); i++ ) {
            options.push_back( {
                static_cast<int>( i ),
                known_spells_sorted[i]->id().str(),
                known_spells_sorted[i]->name(),
                known_spells_sorted[i]->can_cast( guy )
            } );
        }
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "magic::select_spell",
                                              _( "Choose a Supernatural Power" ),
                                              options,
                                              true );
        if( !chosen.has_value() || *chosen < 0 ||
            static_cast<size_t>( *chosen ) >= known_spells_sorted.size() ||
            !options[static_cast<size_t>( *chosen )].enabled ) {
            static spell null_spell_reference( spell_id::NULL_ID() );
            return null_spell_reference;
        }
        return *known_spells_sorted[static_cast<size_t>( *chosen )];
    }

    // set the height of the spell ui
    const float min_y_pix = EVEN_MINIMUM_TERM_HEIGHT * ImGui::GetTextLineHeight();
    float spell_menu_height = std::max( std::min( ( ( known_spells_sorted.size() + 3 ) *
        ImGui::GetTextLineHeightWithSpacing() ), ImGui::GetMainViewport()->Size.y * 9 / 10 ),
                                        float( ( ImGui::GetMainViewport()->Size.y < min_y_pix * 1.50 ) ? min_y_pix : min_y_pix * 1.50 ) );

    uilist spell_menu;
    spell_menu.desired_bounds = {
        -1.0,
        -1.0,
        std::clamp( float( EVEN_MINIMUM_TERM_WIDTH * ImGui::CalcTextSize( "X" ).x ), ImGui::GetMainViewport()->Size.x * 3 / 8, ImGui::GetMainViewport()->Size.x ),
        spell_menu_height
    };

    spell_menu.title = _( "Choose a Supernatural Power" );
    spell_menu.input_category = "SPELL_MENU";
    spell_menu.additional_actions.emplace_back( "CHOOSE_INVLET", translation() );
    spell_menu.additional_actions.emplace_back( "CAST_IGNORE", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_UP_SPELL_MENU", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_DOWN_SPELL_MENU", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_FAVORITE", translation() );
    spell_menu.hilight_disabled = true;
    spellcasting_callback cb( known_spells_sorted, casting_ignore );
    spell_menu.callback = &cb;
    spell_menu.add_category( "all", _( "All" ) );
    spell_menu.add_category( "favorites", _( "Favorites" ) );

    std::vector<std::pair<std::string, std::string>> categories;
    for( const spell *s : known_spells_sorted ) {
        if( ( s->spell_class().is_valid() || s->spell_class() == trait_NONE ) ) {
            const std::string spell_class_name = s->spell_class() == trait_NONE ? _( "Classless" ) :
                                                 s->spell_class().obj().name();
            categories.emplace_back( s->spell_class().str(), spell_class_name );
            std::sort( categories.begin(), categories.end(), []( const std::pair<std::string, std::string> &a,
            const std::pair<std::string, std::string> &b ) {
                return localized_compare( a.second, b.second );
            } );
            const auto itr = std::unique( categories.begin(), categories.end() );
            categories.erase( itr, categories.end() );
        }
    }
    for( std::pair<std::string, std::string> &cat : categories ) {
        spell_menu.add_category( cat.first, cat.second );
    }

    spell_menu.set_category_filter( [&guy, known_spells_sorted]( const uilist_entry & entry,
    const std::string & key )->bool {
        if( key == "all" )
        {
            return true;
        } else if( key == "favorites" )
        {
            return guy.magic->is_favorite( known_spells_sorted[entry.retval]->id() );
        }
        return ( known_spells_sorted[entry.retval]->spell_class().is_valid() || known_spells_sorted[entry.retval]->spell_class() == trait_NONE ) && known_spells_sorted[entry.retval]->spell_class().str() == key;
    } );
    if( !favorites.empty() ) {
        spell_menu.set_category( "favorites" );
    } else {
        spell_menu.set_category( "all" );
    }

    for( size_t i = 0; i < known_spells_sorted.size(); i++ ) {
        spell_menu.addentry( static_cast<int>( i ), known_spells_sorted[i]->can_cast( guy ),
                             get_invlet( known_spells_sorted[i]->id() ), known_spells_sorted[i]->name() );
    }
    refresh_favorite( &spell_menu, known_spells_sorted );

    spell_menu.query( true, 50, true );

    casting_ignore = static_cast<spellcasting_callback *>( spell_menu.callback )->casting_ignore;
    if( spell_menu.ret < 0 ) {
        static spell null_spell_reference( spell_id::NULL_ID() );
        return null_spell_reference;
    }
    spell *selected_spell = known_spells_sorted[spell_menu.ret];
    return *selected_spell;
}

using ccb::internal::magic_split::minmax_row_type;

static void draw_minmax_row( const dialogue &d, const std::string &label, const dbl_or_var &min_d,
                             const dbl_or_var &inc_d, const dbl_or_var &max_d, minmax_row_type type = minmax_row_type::DEFAULT,
                             bool check_minmax = false, bool absolute = false, const spell_type *sp = nullptr )
{
    const ccb::internal::magic_split::minmax_row_strings row =
        ccb::internal::magic_split::build_minmax_row_strings( d, min_d, inc_d, max_d, type,
            check_minmax, absolute, sp );
    if( row.skip ) {
        return;
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored( c_light_gray, "%s", label.c_str() );
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( row.min_str );
    ImGui::TableNextColumn();
    if( row.draw_inc ) {
        cataimgui::draw_colored_text( row.inc_str );
    }
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( row.max_str );
}

static void draw_spellbook_info( const spell_type &sp )
{
    const spell fake_spell( sp.id );
    Character &pc = get_player_character();
    dialogue d( get_talker_for( pc ), nullptr );

    cataimgui::draw_colored_text( sp.name.translated(), c_light_green );
    ImGui::SameLine();

    const std::string spell_class = sp.spell_class == trait_NONE ? _( "Classless" ) :
                                    sp.spell_class->name();
    float posX = ImGui::GetCursorPosX() + ImGui::GetColumnWidth() - ImGui::CalcTextSize(
                     spell_class.c_str() ).x
                 - ImGui::GetScrollX() - 2 * ImGui::GetStyle().ItemSpacing.x;
    if( posX > ImGui::GetCursorPosX() ) {
        ImGui::SetCursorPosX( posX );
    }
    ImGui::TextColored( c_yellow, "%s", spell_class.c_str() );

    ImGui::NewLine();
    std::vector<std::string> lines = string_split( sp.description.translated(), '\n' );
    for( std::string &l : lines ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    cataimgui::draw_colored_text( string_format( "%s: %d", _( "Difficulty" ),
            static_cast<int>( sp.difficulty.evaluate( d ) ) ) );
    cataimgui::draw_colored_text( string_format( "%s: %d", _( "Max Level" ),
            static_cast<int>( sp.max_level.evaluate( d ) ) ) );

    const ccb::internal::magic_split::spellbook_effect_labels labels =
        ccb::internal::magic_split::build_spellbook_effect_labels( sp, fake_spell, d );
    std::string damage_string = labels.damage_string;
    const std::string &aoe_string = labels.aoe_string;
    const bool has_damage_type = labels.has_damage_type;
    if( has_damage_type ) {
        cataimgui::draw_colored_text( string_format( "%s: %s",
                _( "Damage Type" ),
                colorize( fake_spell.damage_type_string(), fake_spell.damage_type_color() ) ) );
    }

    if( ImGui::BeginTable( "stats", 4,
                           ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersOuter |
                           ImGuiTableFlags_BordersInnerV ) ) {
        ImGui::TableSetupColumn( _( "Stat Gain" ), 0 );
        ImGui::TableSetupColumn( _( "lvl 0" ), 0 );
        ImGui::TableSetupColumn( _( "per lvl" ), 0 );
        ImGui::TableSetupColumn( _( "max lvl" ), 0 );
        ImGui::TableHeadersRow();

        if( !damage_string.empty() ) {
            if( damage_string == _( "Damage" ) && ( sp.min_damage.evaluate( d ) < 0 ||
                                                    sp.max_damage.evaluate( d ) < 0 ) ) {
                damage_string = _( "Healing" );
            }
            if( fake_spell.has_flag( spell_flag::RANDOM_DAMAGE ) ) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored( c_light_gray, "%s", damage_string.c_str() );
                ImGui::TableNextColumn();
                ImGui::TextColored( c_light_green, "%d-%d",
                                    static_cast<int>( std::abs( sp.min_damage.evaluate( d ) ) ),
                                    std::abs( static_cast<int>( sp.max_damage.evaluate( d ) ) ) );
                ImGui::TableNextColumn();
                const std::pair<float, float> increment = sp.calculate_damage_increment();
                ImGui::TextColored( c_light_green, "%.2f - %.2f", std::min( std::abs( increment.first ),
                        std::abs( increment.second ) ), std::max( std::abs( increment.first ),
                                std::abs( increment.second ) ) );
                ImGui::TableNextColumn();
                const std::pair<int, int> max_damage = sp.damage_at_max_level();
                ImGui::TextColored( c_light_green, "%d-%d", std::min( std::abs( max_damage.first ),
                        std::abs( max_damage.second ) ), std::max( std::abs( max_damage.first ),
                                std::abs( max_damage.second ) ) );
            } else {
                draw_minmax_row( d, damage_string, sp.min_damage, sp.damage_increment, sp.max_damage,
                                 minmax_row_type::DEFAULT, true );
            }
        }

        draw_minmax_row( d, _( "Range" ), sp.min_range, sp.range_increment, sp.max_range,
                         minmax_row_type::DEFAULT, true );

        if( !aoe_string.empty() ) {
            draw_minmax_row( d, aoe_string, sp.min_aoe, sp.aoe_increment, sp.max_aoe, minmax_row_type::DEFAULT,
                             true );
        }

        draw_minmax_row( d, _( "Duration" ), sp.min_duration, sp.duration_increment, sp.max_duration,
                         minmax_row_type::DURATION, true, false );
        draw_minmax_row( d, _( "Cast Cost" ), sp.base_energy_cost, sp.energy_increment,
                         sp.final_energy_cost, minmax_row_type::ENERGY, false, false, &sp );
        draw_minmax_row( d, _( "Cast Time" ), sp.base_casting_time, sp.casting_time_increment,
                         sp.final_casting_time, minmax_row_type::DURATION, false );

        ImGui::EndTable();
    }
}

float spellbook_callback::desired_extra_space_right( )
{
    return 38 * ImGui::CalcTextSize( "X" ).x;
}

void spellbook_callback::refresh( uilist *menu )
{
    ImGui::TableSetColumnIndex( 2 );
    ImVec2 info_size = ImGui::GetContentRegionAvail();
    if( ImGui::BeginChild( "spellbook info", info_size,
                           ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY,
                           ImGuiWindowFlags_None ) ) {
        if( menu->selected >= 0 && static_cast<size_t>( menu->selected ) < spells.size() ) {
            draw_spellbook_info( spells[menu->selected] );
        }
    }
    ImGui::EndChild();
}
