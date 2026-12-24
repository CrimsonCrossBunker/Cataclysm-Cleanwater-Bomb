#include "legacy_frontends/menus/crafting_gui_internal.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/char_progression_social_ops.h"
#include "domains/character/mutation.h"
#include "domains/character/proficiency.h"
#include "domains/character/skill.h"
#include "domains/character/vitamin.h"
#include "domains/items/flag.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "domains/items/visitable.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/character/character.h"

namespace ccb::legacy_frontends::menus::crafting_detail
{

namespace
{

const efftype_id effect_contacts( "contacts" );
const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
const skill_id skill_electronics( "electronics" );
const skill_id skill_tailor( "tailor" );

void mod_time_pct_cell( const float time_mult )
{
    const float pct = ( time_mult - 1.0f ) * 100.f;
    ImGui::TableNextColumn();
    if( std::abs( pct ) < 0.5f ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "-" );
    } else {
        const nc_color col = pct > 0.5f ? c_red : c_green;
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%+.0f%%", pct );
    }
}

void mod_skill_cell( const float val )
{
    ImGui::TableNextColumn();
    if( std::abs( val ) < 0.01f ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "-" );
    } else {
        const nc_color col = val > 0.01f ? c_green : c_red;
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%+.1f", val );
    }
}

void mod_dash_cell()
{
    ImGui::TableNextColumn();
    ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "-" );
}

void mod_section_label( const char *label )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "%s", label );
    ImGui::TableNextColumn();
    ImGui::TableNextColumn();
}

void draw_condition_row_text( const float row_indent, const char *label, const nc_color col )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Indent( row_indent );
    ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s", label );
    ImGui::Unindent( row_indent );
}

void draw_condition_time_row( const float row_indent, const char *label, const float mult )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Indent( row_indent );
    ImGui::Text( "%s", label );
    ImGui::Unindent( row_indent );
    mod_time_pct_cell( 1.0f / mult );
    mod_dash_cell();
}

} // namespace

void crafting_ui_impl::draw_modifier_skills( const recipe &recp, const float row_indent )
{
    const bool has_skills = static_cast<bool>( recp.skill_used ) || !recp.required_skills.empty();
    if( has_skills ) {
        mod_section_label( _( "Skills" ) );
    }
    const auto skill_row = [&]( const skill_id & sk, const int required_level,
    const std::string & suffix ) {
        const int level = crafter->get_skill_level( sk );
        const int delta = level - required_level;
        const nc_color col = delta >= 2 ? c_green : delta >= 0 ? c_light_gray :
                             delta >= -2 ? c_yellow : c_red;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Indent( row_indent );
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s %d/%d",
                            sk->name().c_str(), level, required_level );
        if( !suffix.empty() ) {
            ImGui::SameLine( 0, 0 );
            ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), " %s",
                                suffix.c_str() );
        }
        ImGui::Unindent( row_indent );
        mod_dash_cell();
        mod_skill_cell( static_cast<float>( delta ) );
    };

    if( recp.skill_used ) {
        std::string range;
        if( recp.is_practice() && recp.practice_data &&
            recp.practice_data->min_difficulty != recp.practice_data->max_difficulty ) {
            range = string_format( "(%d-%d)",
                                   recp.practice_data->min_difficulty,
                                   recp.practice_data->max_difficulty );
        }
        skill_row( recp.skill_used, recp.get_difficulty( *crafter ), range );
    }
    for( const auto &secondary : recp.required_skills ) {
        skill_row( secondary.first, secondary.second, {} );
    }
}

void crafting_ui_impl::draw_modifier_proficiencies( const recipe &recp, const availability &avail,
        const float row_indent )
{
    const auto &profs = recp.get_proficiencies();
    if( profs.empty() ) {
        return;
    }
    mod_section_label( _( "Proficiencies" ) );
    const auto crafter_or_helper_has_proficiency = [&avail]( const proficiency_id & prof ) {
        if( avail.crafter.has_proficiency( prof ) ) {
            return true;
        }
        std::vector<Character *> helpers = ccb::domains::character::get_crafting_group( avail.crafter );
        return std::any_of( helpers.begin(), helpers.end(), [&prof]( const Character * helper ) {
            return helper->has_proficiency( prof );
        } );
    };

    for( const recipe_proficiency &prof : profs ) {
        const bool known = crafter_or_helper_has_proficiency( prof.id );
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Indent( row_indent );

        if( prof.required ) {
            const nc_color col = known ? c_dark_gray : c_red;
            ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s",
                                prof.id->name().c_str() );
            ImGui::Unindent( row_indent );
            if( known ) {
                mod_dash_cell();
            } else {
                ImGui::TableNextColumn();
                ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s", _( "required" ) );
            }
            mod_dash_cell();
        } else if( known ) {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "%s",
                                prof.id->name().c_str() );
            ImGui::Unindent( row_indent );
            mod_dash_cell();
            mod_dash_cell();
        } else {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s",
                                prof.id->name().c_str() );
            ImGui::Unindent( row_indent );
            mod_time_pct_cell( prof.time_multiplier );
            mod_skill_cell( -prof.skill_penalty );
        }
    }
}

void crafting_ui_impl::draw_modifier_conditions( const recipe &recp, const float row_indent )
{
    const float morale_mult = ccb::domains::character::morale_crafting_speed_multiplier( *( crafter ),
                              recp );
    const float light_mult = ccb::domains::character::lighting_craft_speed_multiplier( *( crafter ),
                             recp );
    const float pain_mult = ccb::domains::character::pain_crafting_speed_multiplier( *( crafter ),
                            recp );
    const float limb_mult = ccb::domains::character::limb_score_crafting_speed_multiplier( *( crafter ),
                            recp );
    const float mut_mult = ccb::domains::character::mut_crafting_speed_multiplier( *( crafter ), recp );
    float mut_skill_bonus = 0.0f;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( *( crafter ) ) ) {
        for( const std::pair<const skill_id, int> &bonus : mut->craft_skill_bonus ) {
            if( recp.skill_used == bonus.first ) {
                mut_skill_bonus += bonus.second;
            }
        }
    }
    const float int_delta = crafter->get_int() / 4.0f - 2.0f;
    float vision_penalty = 0.0f;
    if( crafter->has_flag( json_flag_HYPEROPIC ) && !crafter->worn_with_flag( flag_FIX_FARSIGHT ) &&
        !crafter->has_effect( effect_contacts ) ) {
        vision_penalty = recp.skill_used == skill_electronics ? 2.0f :
                         recp.skill_used == skill_tailor ? 1.0f : 0.0f;
    }
    const bool has_farsight = vision_penalty > 0.0f;
    const bool has_conditions = std::abs( morale_mult - 1.0f ) > 0.01f || light_mult <= 0.0f ||
                                std::abs( light_mult - 1.0f ) > 0.01f || std::abs( pain_mult - 1.0f ) > 0.01f ||
                                std::abs( limb_mult - 1.0f ) > 0.01f || std::abs( mut_mult - 1.0f ) > 0.01f ||
                                std::abs( mut_skill_bonus ) > 0.01f || std::abs( int_delta ) > 0.01f || has_farsight;
    if( !has_conditions ) {
        return;
    }
    mod_section_label( _( "Conditions" ) );
    if( std::abs( morale_mult - 1.0f ) > 0.01f ) {
        draw_condition_time_row( row_indent, _( "morale" ), morale_mult );
    }
    if( light_mult <= 0.0f ) {
        draw_condition_row_text( row_indent, _( "lighting" ), c_red );
        ImGui::TableNextColumn();
        ImGui::TextColored( cataimgui::imvec4_from_color( i_red ), "%s", _( "blocked" ) );
        mod_dash_cell();
    } else if( std::abs( light_mult - 1.0f ) > 0.01f ) {
        draw_condition_time_row( row_indent, _( "lighting" ), light_mult );
    }
    if( std::abs( pain_mult - 1.0f ) > 0.01f ) {
        draw_condition_time_row( row_indent, _( "pain" ), pain_mult );
    }
    if( std::abs( limb_mult - 1.0f ) > 0.01f ) {
        draw_condition_time_row( row_indent, _( "limbs" ), limb_mult );
    }
    if( std::abs( mut_mult - 1.0f ) > 0.01f || std::abs( mut_skill_bonus ) > 0.01f ) {
        draw_condition_row_text( row_indent, _( "mutations" ), c_white );
        std::abs( mut_mult - 1.0f ) > 0.01f ? mod_time_pct_cell( 1.0f / mut_mult ) : mod_dash_cell();
        std::abs( mut_skill_bonus ) > 0.01f ? mod_skill_cell( mut_skill_bonus ) : mod_dash_cell();
    }
    if( std::abs( int_delta ) > 0.01f ) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Indent( row_indent );
        ImGui::Text( "%s %d", _( "intelligence" ), crafter->get_int() );
        ImGui::Unindent( row_indent );
        mod_dash_cell();
        mod_skill_cell( int_delta );
    }
    if( has_farsight ) {
        draw_condition_row_text( row_indent, _( "farsightedness" ), c_white );
        mod_dash_cell();
        mod_skill_cell( -vision_penalty );
    }
}

void crafting_ui_impl::draw_modifier_totals( const recipe &recp, const int batch_size )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Separator();
    ImGui::TableNextColumn();
    ImGui::Separator();
    ImGui::TableNextColumn();
    ImGui::Separator();

    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Total" ) );

    const int expected_turns = expected_time( recp, batch_size ) / to_moves<int>( 1_turns );
    ImGui::TableNextColumn();
    ImGui::TextColored( cataimgui::imvec4_from_color( c_cyan ), "%s",
                        to_string( time_duration::from_turns( expected_turns ) ).c_str() );

    const float success = 100.f * ccb::domains::character::recipe_success_chance( *( crafter ), recp );
    const nc_color success_col = success < 25.f ? c_red :
                                 success < 50.f ? c_yellow :
                                 success < 75.f ? c_light_gray : c_green;
    ImGui::TableNextColumn();
    ImGui::TextColored( cataimgui::imvec4_from_color( success_col ), "%.1f%% %s",
                        success, _( "success" ) );

    const float cata_fail = 100.f * ccb::domains::character::item_destruction_chance( *( crafter ),
                            recp );
    if( cata_fail > 0.01f ) {
        const nc_color cata_col = cata_fail > 50.f ? i_red :
                                  cata_fail > 20.f ? c_red :
                                  cata_fail > 5.f ? c_yellow : c_light_gray;
        ImGui::TextColored( cataimgui::imvec4_from_color( cata_col ), "%.1f%% %s",
                            cata_fail, _( "destroy" ) );
    }
}

void crafting_ui_impl::draw_modifier_table( const recipe &recp, const availability &avail,
        const int batch_size )
{
    const float row_indent = ImGui::CalcTextSize( "  " ).x;
    if( ImGui::BeginTable( "##MODIFIERS", 3, ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_SizingFixedFit ) ) {
        ImGui::TableSetupColumn( "source", ImGuiTableColumnFlags_WidthFixed );
        ImGui::TableSetupColumn( "time", ImGuiTableColumnFlags_WidthFixed );
        ImGui::TableSetupColumn( "eff_skill", ImGuiTableColumnFlags_WidthFixed );
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Source" ) );
        ImGui::TableNextColumn();
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Time" ) );
        ImGui::TableNextColumn();
        // NOLINTNEXTLINE(cata-text-style)
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Eff. skill" ) );

        const int64_t base_moves = recp.time_to_craft_moves(
                                       *crafter, {}, recipe_time_flag::ignore_proficiencies );
        const std::string base_str = to_string( time_duration::from_moves( base_moves ) );
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s",
                            batch_size > 1 ? _( "base (per item)" ) :
                            pgettext( "Value without modifier", "base" ) );
        ImGui::TableNextColumn();
        ImGui::TextColored( cataimgui::imvec4_from_color( c_light_gray ), "%s", base_str.c_str() );
        mod_dash_cell();

        draw_modifier_skills( recp, row_indent );
        draw_modifier_proficiencies( recp, avail, row_indent );
        draw_modifier_conditions( recp, row_indent );
        draw_modifier_totals( recp, batch_size );
        ImGui::EndTable();
    }

    const std::string darkness = recp.has_flag( "BLIND_EASY" ) ? _( "easy" ) :
                                 recp.has_flag( "BLIND_HARD" ) ? _( "hard" ) : _( "impossible" );
    ImGui::TextColored( cataimgui::imvec4_from_color( c_light_gray ), "%s",
                        string_format( _( "Crafting in the dark: %s" ), darkness ).c_str() );
    if( recp.result() ) {
        const int nearby = crafter->crafting_inventory().count_item( recp.result() );
        if( nearby > 0 ) {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_yellow ), "%s",
                                string_format( _( "%d already nearby" ), nearby ).c_str() );
        }
    }
    ImGui::Spacing();
}

void crafting_ui_impl::draw_quality_requirement_row(
    const std::vector<quality_requirement> &qual_alts,
    const temp_crafting_inventory &crafting_inv )
{
    std::vector<bool> qual_has;
    qual_has.reserve( qual_alts.size() );
    bool any_has = false;
    for( const quality_requirement &qr : qual_alts ) {
        const bool has = qr.has( &get_player_character(), crafting_inv, return_true<item>, 1 );
        qual_has.push_back( has );
        any_has = any_has || has;
    }
    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "  \u2022 " );
    ImGui::SameLine( 0, 0 );
    std::vector<std::string> req_str;
    for( size_t qi = 0; qi < qual_alts.size(); ++qi ) {
        const nc_color col = qual_has[qi] ? c_green : ( any_has ? c_dark_gray : c_red );
        req_str.emplace_back( colorize( qual_alts[qi].to_string( 1 ), col ) );
    }
    const char *lookup_label = "[?]";
    const float lookup_width = ImGui::CalcTextSize( " " ).x +
                               ImGui::CalcTextSize( lookup_label ).x;
    const float avail_width = ImGui::GetContentRegionAvail().x - lookup_width;
    ImGui::BeginGroup();
    cataimgui::draw_colored_text( string_join( req_str, _( " OR " ) ), avail_width );
    ImGui::EndGroup();
    ImGui::SameLine( 0, ImGui::CalcTextSize( " " ).x );
    if( nav_clickable( lookup_label, c_cyan ) ) {
        pending_quality_providers = qual_alts;
    }
}

void crafting_ui_impl::draw_tool_requirement_group( const std::vector<tool_comp> &alts,
        const temp_crafting_inventory &crafting_inv, const int batch_size, const int global_gi )
{
    if( alts.empty() ) {
        return;
    }
    const std::string &group_name = find_tool_group_name( alts );
    const bool is_expanded = info_panel.expanded_tool_groups.count( global_gi ) > 0;
    bool any_available = false;
    std::set<itype_id> seen;
    std::vector<std::pair<const tool_comp *, bool>> unique_alts;
    for( const tool_comp &tc : alts ) {
        if( seen.insert( tc.type ).second ) {
            const bool has = tc.has( &get_player_character(), crafting_inv, return_true<item>, batch_size );
            unique_alts.emplace_back( &tc, has );
            any_available = any_available || has;
        }
    }
    std::stable_partition( unique_alts.begin(), unique_alts.end(),
    []( const std::pair<const tool_comp *, bool> &entry ) {
        return entry.second;
    } );

    const std::string label = string_format( _( "\u2022 %s: " ),
                              !group_name.empty() ? group_name : _( "One of" ) );
    if( is_expanded ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "  %s", label.c_str() );
        const float indent = ImGui::CalcTextSize( "      " ).x;
        ImGui::Indent( indent );
        for( const std::pair<const tool_comp *, bool> &entry : unique_alts ) {
            const nc_color col = entry.second ? c_green : ( any_available ? c_dark_gray : c_red );
            ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s",
                                entry.first->to_string( batch_size ).c_str() );
        }
        if( nav_clickable( _( "show less" ), c_dark_gray ) ) {
            info_panel.expanded_tool_groups.erase( global_gi );
        }
        ImGui::Unindent( indent );
        ImGui::Dummy( ImVec2( 0, 0 ) );
        return;
    }

    const float avail_width = ImGui::GetContentRegionAvail().x;
    const float or_w = ImGui::CalcTextSize( _( " or " ) ).x;
    const std::string bullet_label = "  " + label;
    float used_w = ImGui::CalcTextSize( bullet_label.c_str() ).x;
    int fits = 0;
    for( size_t i = 0; i < unique_alts.size(); ++i ) {
        const std::string text = unique_alts[i].first->to_string( batch_size );
        const float tw = ImGui::CalcTextSize( text.c_str() ).x;
        const float sep = ( i > 0 ) ? or_w : 0.f;
        const int rem = static_cast<int>( unique_alts.size() ) - fits - 1;
        const float reserve = rem > 0 ?
                              or_w + ImGui::CalcTextSize( string_format( _( "or %d more" ), rem ).c_str() ).x : 0.f;
        if( used_w + sep + tw + reserve > avail_width && fits > 0 ) {
            break;
        }
        used_w += sep + tw;
        fits++;
    }
    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", bullet_label.c_str() );
    ImGui::SameLine( 0, 0 );
    for( int i = 0; i < fits; ++i ) {
        if( i > 0 ) {
            ImGui::SameLine( 0, 0 );
            ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "%s", _( " or " ) );
            ImGui::SameLine( 0, 0 );
        }
        const nc_color col = unique_alts[i].second ? c_green : ( any_available ? c_dark_gray : c_red );
        ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s",
                            unique_alts[i].first->to_string( batch_size ).c_str() );
    }
    const int remaining = static_cast<int>( unique_alts.size() ) - fits;
    if( remaining > 0 ) {
        ImGui::SameLine( 0, 0 );
        const std::string more_text = string_format( _( " or %d more" ), remaining );
        if( nav_clickable( more_text.c_str(), c_cyan ) ) {
            info_panel.expanded_tool_groups.insert( global_gi );
        }
    }
    ImGui::Dummy( ImVec2( 0, 0 ) );
}

void crafting_ui_impl::draw_requirement_tools( const requirement_data &req,
        const temp_crafting_inventory &crafting_inv, const int batch_size, const int group_offset )
{
    const requirement_data::alter_tool_comp_vector &tool_groups = req.get_tools();
    const requirement_data::alter_quali_req_vector &qual_groups = req.get_qualities();
    if( tool_groups.empty() && qual_groups.empty() ) {
        return;
    }
    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Tools:" ) );
    for( const auto &qual_alts : qual_groups ) {
        draw_quality_requirement_row( qual_alts, crafting_inv );
    }
    for( size_t gi = 0; gi < tool_groups.size(); ++gi ) {
        draw_tool_requirement_group( tool_groups[gi], crafting_inv, batch_size,
                                     group_offset + static_cast<int>( gi ) );
    }
}


void crafting_ui_impl::draw_components( const recipe &rec,
                                        const temp_crafting_inventory &crafting_inv,
                                        int batch_size,
                                        bool need_full_magazine )
{
    const auto key = std::make_pair( &rec, batch_size );
    auto found = component_cache.find( key );
    if( found == component_cache.end() ) {
        found = component_cache.emplace( key, build_component_display( rec, *crafter,
                                         crafting_inv, batch_size ) ).first;
    }
    const crafting_component_groups &comp_groups = found->second;
    if( comp_groups.empty() ) {
        return;
    }

    const auto component_text = [batch_size, need_full_magazine]
    ( const item_comp & comp, const int available ) {
        std::string text = comp.to_string( batch_size, available );
        if( need_full_magazine && item( comp.type ).is_magazine() ) {
            //~ Appended to the name of a battery or ammunition magazine in the crafting menu.  It means the component must be completely charged or loaded.
            text += _( " (full)" );
        }
        return text;
    };

    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s",
                        _( "Components:" ) );

    for( int gi = 0; gi < static_cast<int>( comp_groups.size() ); ++gi ) {
        const auto &sorted_alts = comp_groups[gi];
        if( sorted_alts.empty() ) {
            continue;
        }

        const bool is_expanded = info_panel.expanded_comp_groups.count( gi ) > 0;
        const std::string bullet = "  \u2022 ";

        if( is_expanded ) {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", bullet.c_str() );
            float indent = ImGui::CalcTextSize( "    " ).x;
            for( size_t i = 0; i < sorted_alts.size(); ++i ) {
                const crafting_component_display &entry = sorted_alts[i];
                // Draw the first item on the same line as the bullet, then indent the rest
                if( i == 0 ) {
                    ImGui::SameLine( 0, 0 );
                }
                if( i == 1 ) {
                    ImGui::Indent( indent );
                }
                ImGui::TextColored( cataimgui::imvec4_from_color( entry.color ), "%s",
                                    component_text( *entry.component, entry.count ).c_str() );
            }
            if( nav_clickable( _( "show less" ), c_dark_gray ) ) {
                info_panel.expanded_comp_groups.erase( gi );
            }
            ImGui::Unindent( indent );
        } else {
            const float avail_width = ImGui::GetContentRegionAvail().x;
            const float or_w = ImGui::CalcTextSize( _( " OR " ) ).x;
            float used_w = ImGui::CalcTextSize( bullet.c_str() ).x;

            int fits = 0;
            for( size_t i = 0; i < sorted_alts.size(); ++i ) {
                std::string text = component_text( *sorted_alts[i].component, sorted_alts[i].count );
                float tw = ImGui::CalcTextSize( text.c_str() ).x;
                float sep = ( i > 0 ) ? or_w : 0.f;
                int rem = static_cast<int>( sorted_alts.size() ) - fits - 1;
                float reserve = 0.f;
                if( rem > 0 ) {
                    std::string more = string_format( _( "or %d more" ), rem );
                    reserve = or_w + ImGui::CalcTextSize( more.c_str() ).x;
                }
                if( used_w + sep + tw + reserve > avail_width && fits > 0 ) {
                    break;
                }
                used_w += sep + tw;
                fits++;
            }

            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", bullet.c_str() );
            ImGui::SameLine( 0, 0 );

            for( int i = 0; i < fits; ++i ) {
                if( i > 0 ) {
                    ImGui::SameLine( 0, 0 );
                    ImGui::TextColored( cataimgui::imvec4_from_color( c_dark_gray ), "%s",
                                        _( " or " ) );
                    ImGui::SameLine( 0, 0 );
                }
                const nc_color col = sorted_alts[i].color;
                ImGui::TextColored( cataimgui::imvec4_from_color( col ), "%s",
                                    component_text( *sorted_alts[i].component, sorted_alts[i].count ).c_str() );
            }

            int remaining = static_cast<int>( sorted_alts.size() ) - fits;
            if( remaining > 0 ) {
                ImGui::SameLine( 0, 0 );
                std::string more_text = string_format( _( " or %d more" ), remaining );
                if( nav_clickable( more_text.c_str(), c_cyan ) ) {
                    info_panel.expanded_comp_groups.insert( gi );
                }
            }
        }
        ImGui::Dummy( ImVec2( 0, 0 ) );
    }
}

void crafting_ui_impl::draw_character_resources( const recipe &recp, const int batch_size ) const
{
    const character_resource_costs &resources = recp.get_character_resources();
    if( resources.empty() ) {
        return;
    }

    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Character resources:" ) );

    const auto draw_resource = [&]( const int amount, const int available, const std::string & name ) {
        if( amount == 0 ) {
            return;
        }
        const int total = amount * batch_size;
        const nc_color color = available >= total ? c_white : c_yellow;
        ImGui::TextColored( cataimgui::imvec4_from_color( color ), "  \u2022 %d %s", total,
                            name.c_str() );
    };

    draw_resource( resources.mana,
                   ccb::domains::character::craft_character_resource_available( *( crafter ),
                           magic_energy_type::mana ), _( "mana" ) );
    draw_resource( resources.stamina,
                   ccb::domains::character::craft_character_resource_available( *( crafter ),
                           magic_energy_type::stamina ), _( "stamina" ) );

    for( const vitamin_resource_cost &resource : resources.vitamins ) {
        draw_resource( resource.value, ccb::domains::character::craft_vitamin_available( *( crafter ),
                       resource ),
                       resource.vitamin.obj().name() );
    }
}

} // namespace ccb::legacy_frontends::menus::crafting_detail
