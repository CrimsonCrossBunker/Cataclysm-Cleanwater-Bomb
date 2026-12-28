#include "legacy_frontends/menus/crafting_gui_internal.h"

#include <array>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/char_combat_ops.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/character/proficiency.h"
#include "domains/character/skill.h"
#include "domains/combat/bonuses.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/itype.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/display.h"
#include "domains/systems/enums.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"

namespace ccb::legacy_frontends::menus::crafting_detail
{

namespace
{

constexpr std::array character_requirement_display_order = { STAT_STR, STAT_DEX, STAT_INT, STAT_PER };

std::string character_stat_name( const scaling_stat stat )
{
    switch( stat ) {
        case STAT_STR:
            return _( "strength" );
        case STAT_DEX:
            return _( "dexterity" );
        case STAT_INT:
            return _( "intelligence" );
        case STAT_PER:
            return _( "perception" );
        default:
            return "<-error->";
    }
}

std::string character_requirement_text( const scaling_stat stat, const int requirement,
                                        const int current )
{
    const std::string name = character_stat_name( stat );
    std::string text = string_format( "%s %d", name, requirement );
    if( current < requirement ) {
        //~ Shown after an unmet crafting stat requirement. %1$s: stat name, %2$d: current stat value
        text += string_format( _( " (current %1$s %2$d)" ), name, current );
    }
    return text;
}

void draw_recipe_step_entry( const recipe &recp, const recipe_step &step, const size_t si,
                             const Character &crafter, const int batch_size,
                             const crafting_cost_context &step_ctx, const float sub_indent )
{
    const double step_moves = recp.step_budget_moves( crafter, si, batch_size, step_ctx );
    const std::string time_str = to_string(
                                     time_duration::from_moves( static_cast<int64_t>( step_moves ) ) );
    const std::string activity = display::activity_level_str( step.exertion );
    const nc_color act_col = activity_level_color( step.exertion );

    std::string batch_note;
    if( batch_size > 1 ) {
        const double single_moves = recp.step_budget_moves( crafter, si, 1, step_ctx );
        if( step_moves < single_moves * batch_size * 0.99 ) {
            batch_note = string_format( _( " (x%d, saves %s)" ), batch_size,
                                        to_string( time_duration::from_moves(
                                                static_cast<int64_t>( single_moves * batch_size - step_moves ) ) ) );
        }
    }

    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ),
                        "%d. %s", static_cast<int>( si + 1 ),
                        step.name.translated().c_str() );
    ImGui::SameLine( 0, ImGui::CalcTextSize( "  " ).x );
    ImGui::TextColored( cataimgui::imvec4_from_color( c_cyan ), "%s", time_str.c_str() );
    if( !batch_note.empty() ) {
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( cataimgui::imvec4_from_color( c_light_green ), "%s",
                            batch_note.c_str() );
    }
    ImGui::SameLine( 0, ImGui::CalcTextSize( "  " ).x );
    ImGui::TextColored( cataimgui::imvec4_from_color( act_col ), "%s", activity.c_str() );
    if( step.attention == step_attention::unattended ) {
        ImGui::SameLine( 0, ImGui::CalcTextSize( "  " ).x );
        ImGui::TextColored( cataimgui::imvec4_from_color( c_yellow ), "%s", _( "[unattended]" ) );
    }

    if( step.proficiencies.empty() ) {
        return;
    }
    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Proficiencies:" ) );
    ImGui::Indent( sub_indent );
    for( const recipe_proficiency &prof : step.proficiencies ) {
        const bool known = crafter.has_proficiency( prof.id );
        const nc_color pcol = prof.required ? ( known ? c_green : c_red ) :
                              ( known ? c_dark_gray : c_yellow );
        ImGui::TextColored( cataimgui::imvec4_from_color( pcol ), "%s%s",
                            prof.id->name().c_str(),
                            prof.required && !known ? _( " (required)" ) : "" );
    }
    ImGui::Unindent( sub_indent );
}

} // namespace

void crafting_ui_impl::draw_recipe_header_name( const recipe &recp )
{
    const std::string recipe_name = recp.result_name( true, crafter->world() );
    cataimgui::PushGuiFont1_5x();
    const float region_w = ImGui::GetContentRegionAvail().x;
    const float space = ImGui::CalcTextSize( " " ).x;

    const bool show_batch_ui = !recp.is_nested();
    const bool show_minus = show_batch_ui && manual_batch > 1;
    const bool show_plus = show_batch_ui && manual_batch < crafting_batch_input_max;

    std::string mult_str;
    if( show_batch_ui && manual_batch > 1 ) {
        mult_str = string_format( " x%d", manual_batch );
    }

    float total_w = ImGui::CalcTextSize( recipe_name.c_str() ).x;
    if( show_minus ) {
        total_w += ImGui::CalcTextSize( "-" ).x + space;
    }
    if( !mult_str.empty() ) {
        total_w += ImGui::CalcTextSize( mult_str.c_str() ).x;
    }
    if( show_plus ) {
        total_w += space + ImGui::CalcTextSize( "+" ).x;
    }
    if( total_w < region_w ) {
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - total_w ) / 2.f );
    }

    if( show_minus ) {
        if( clickable_text( "-", c_dark_gray ) ) {
            pending_batch_delta = -1;
        }
        ImGui::SameLine( 0, space );
    }

    ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", recipe_name.c_str() );

    if( !mult_str.empty() ) {
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( cataimgui::imvec4_from_color( c_cyan ), "%s", mult_str.c_str() );
    }

    if( show_plus ) {
        ImGui::SameLine( 0, space );
        if( clickable_text( "+", c_dark_gray ) ) {
            pending_batch_delta = 1;
        }
    }

    cataimgui::PopGuiFont1_5x();

    if( const auto *tracked =
            ccb::domains::crafting::find_tracked_recipe( *crafter, recp.ident() ) ) {
        const std::string status =
            tracked->auto_pickup
            ? string_format( _( "[Tracking x%d: V-list high priority + quantitative auto-pickup]" ),
                             tracked->batch_size )
            : string_format( _( "[Tracking x%d: V-list high priority only]" ),
                             tracked->batch_size );
        const nc_color status_col = tracked->auto_pickup ? c_cyan : c_yellow;
        const float status_w = ImGui::CalcTextSize( status.c_str() ).x;
        if( status_w < region_w ) {
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - status_w ) / 2.f );
        }
        ImGui::TextColored( cataimgui::imvec4_from_color( status_col ), "%s", status.c_str() );
    }
}

void crafting_ui_impl::draw_recipe_source_attribution( const recipe &recp,
        const availability &avail, const float region_w )
{
    std::string source_text;
    if( !crafter->knows_recipe( &recp ) ) {
        const temp_crafting_inventory &src_inv = avail.inv_override
                ? *avail.inv_override : crafter->crafting_inventory();
        const std::set<itype_id> books = ccb::domains::character::get_books_for_recipe(
                                             *( crafter ), src_inv, &recp );
        if( !books.empty() ) {
            source_text = string_format( _( "as written in %s" ), item::nname( *books.begin() ) );
            const int extra = static_cast<int>( books.size() ) - 1;
            if( extra > 0 ) {
                source_text += string_format( _( ", and %d more" ), extra );
            }
        }
    }
    if( source_text.empty() && !recp.is_nested() ) {
        const float success = ccb::domains::character::recipe_success_chance( *( crafter ), recp );
        const size_t idx = std::hash<std::string> {}( recp.ident().str() );
        if( success >= 0.6f ) {
            static const std::array<std::string, 2> confident = {{
                    translate_marker( "(\u2026as you remember it)" ),
                    translate_marker( "(\u2026as you recall it)" ),
                }
            };
            source_text = _( confident[idx % confident.size()] );
        } else {
            static const std::array<std::string, 2> uncertain = {{
                    translate_marker( "(\u2026as you imagine it)" ),
                    translate_marker( "(\u2026as you see it)" ),
                }
            };
            source_text = _( uncertain[idx % uncertain.size()] );
        }
    }
    if( !source_text.empty() ) {
        const float text_w = ImGui::CalcTextSize( source_text.c_str() ).x;
        if( text_w < region_w ) {
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - text_w ) / 2.f );
        }
        cataimgui::draw_colored_text( source_text, c_dark_gray, region_w );
    }
}

void crafting_ui_impl::draw_recipe_flavor_text( const recipe &recp, const float region_w )
{
    std::string desc;
    if( recp.is_nested() || recp.is_practice() ) {
        desc = recp.get_description( *crafter );
    } else if( recp.result() ) {
        if( !recp.variant().empty() ) {
            item temp_result( recp.result() );
            ccb::domains::items::set_itype_variant( temp_result, recp.variant() );
            desc = ccb::domains::items::variant_description( temp_result );
        }
        if( desc.empty() ) {
            desc = item::find_type( recp.result() )->description.translated();
        }
        if( desc == "generic item template" ) {
            desc.clear();
        }
    }
    if( desc.empty() ) {
        return;
    }
    const float cap_w = region_w * 0.7f;
    const float desc_w = ImGui::CalcTextSize( desc.c_str() ).x;
    if( desc_w <= cap_w ) {
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - desc_w ) / 2.f );
        ImGui::TextColored( cataimgui::imvec4_from_color( c_light_gray ), "%s", desc.c_str() );
        return;
    }
    const float offset = ( region_w - cap_w ) / 2.f;
    ImGui::SetCursorPosX( ImGui::GetCursorPosX() + offset );
    ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + cap_w );
    ImGui::TextColored( cataimgui::imvec4_from_color( c_light_gray ), "%s", desc.c_str() );
    ImGui::PopTextWrapPos();
}

void crafting_ui_impl::draw_recipe_summary_stats( const recipe &recp, const int batch_size,
        const float region_w )
{
    if( !recp.is_nested() ) {
        const int expected_turns = expected_time( recp, batch_size ) / to_moves<int>( 1_turns );
        const float success = 100.f * ccb::domains::character::recipe_success_chance(
                                  *( crafter ), recp );
        const nc_color success_col = success < 25.f ? c_red :
                                     success < 50.f ? c_yellow :
                                     success < 75.f ? c_light_gray : c_green;
        const nc_color activity_col = activity_level_color( recp.exertion_level() );

        const std::string activity_lc = lowercase_first_letter( display::activity_level_str(
                                            recp.exertion_level() ) );
        const std::string chance_str = string_format( "~%.0f%%", success );
        const std::string time_str = approx_craft_time( expected_turns );
        const std::string activity_str = string_format( _( "%s activity" ), activity_lc );
        const int total_yield = recp.makes_amount() * batch_size;

        std::string plain;
        std::string colored;
        if( total_yield > 1 ) {
            //~ %1$s: success chance, %2$s: yield count, %3$s: time, %4$s: activity level
            const std::string fmt = _( "%1$s chance to yield %2$s in %3$s of %4$s" );
            const std::string yield_as_string = recp.result()->item_measure_prefix( total_yield );
            plain = string_format( fmt, chance_str, yield_as_string, time_str, activity_str );
            colored = string_format( fmt, colorize( chance_str, success_col ),
                                     colorize( yield_as_string, c_light_blue ),
                                     colorize( time_str, c_cyan ),
                                     colorize( activity_str, activity_col ) );
        } else {
            //~ %1$s: success chance, %2$s: time, %3$s: activity level
            const std::string fmt = _( "%1$s chance you can make it in %2$s of %3$s" );
            plain = string_format( fmt, chance_str, time_str, activity_str );
            colored = string_format( fmt, colorize( chance_str, success_col ),
                                     colorize( time_str, c_cyan ),
                                     colorize( activity_str, activity_col ) );
        }
        const float line_w = ImGui::CalcTextSize( plain.c_str() ).x;
        if( line_w < region_w ) {
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - line_w ) / 2.f );
        }
        cataimgui::draw_colored_text( colored, c_light_gray, region_w );
    }

    if( !recp.is_nested() && ccb::domains::character::lighting_craft_speed_multiplier(
            *( crafter ), recp ) <= 0.0f ) {
        const std::string lighting_str = _( "Lighting conditions are too poor to craft this." );
        const float line_w = ImGui::CalcTextSize( lighting_str.c_str() ).x;
        if( line_w < region_w ) {
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( region_w - line_w ) / 2.f );
        }
        cataimgui::draw_colored_text( lighting_str, c_red, region_w );
    }
    ImGui::Separator();
}

void crafting_ui_impl::draw_recipe_warnings( const recipe &recp, const availability &avail )
{
    if( avail.can_craft && avail.would_use_rotten ) {
        cataimgui::TextColoredParagraphNewline( c_red, _( "Will use rotten ingredients" ) );
    }
    if( avail.can_craft && avail.would_use_favorite ) {
        cataimgui::TextColoredParagraphNewline( c_red, _( "Will use favorited ingredients" ) );
    }
    if( !avail.can_craft && !avail.has_proficiencies ) {
        cataimgui::TextColoredParagraph( c_red, _( "Missing required proficiencies: " ) );
        auto profs = recp.required_proficiencies();
        for( const auto &prof : profs ) {
            cataimgui::TextColoredParagraph( c_red, prof->name() );
            if( ( profs.size() > 1 ) && ( &prof != &profs.back() ) ) {
                cataimgui::TextColoredParagraph( c_red, _( ", " ) );
            }
        }
        cataimgui::TextColoredParagraphNewline( c_red, "" );
    }
    if( !avail.crafter_has_primary_skill ) {
        cataimgui::TextColoredParagraphNewline(
            c_red, recp.is_practice()
            ? _( "Crafter lacks theoretical knowledge to practice this." )
            : _( "Crafter lacks theoretical knowledge for this recipe." ) );
    }
    if( recp.is_nested() ) {
        return;
    }
    const bool too_complex = recp.deduped_requirements().is_too_complex();
    if( avail.can_craft && too_complex ) {
        cataimgui::TextColoredParagraphNewline(
            c_yellow,
            _( "Due to the complex overlapping requirements, this recipe "
               "may appear to be craftable when it is not." ) );
    }
    std::string npc_reason;
    const bool npc_cant = avail.crafter.is_npc() && !recp.npc_can_craft( npc_reason ) &&
                          !avail.inv_override;
    if( !avail.can_craft && avail.apparently_craftable && !npc_cant ) {
        cataimgui::TextColoredParagraphNewline(
            c_red,
            _( "Cannot be crafted because the same item is needed "
               "for multiple components." ) );
    }
    if( !avail.can_craft && npc_cant ) {
        cataimgui::TextColoredParagraphNewline( c_red, npc_reason );
    }
}

void crafting_ui_impl::draw_practice_details( const recipe &recp )
{
    if( !recp.is_practice() || !recp.practice_data ) {
        return;
    }
    ImGui::NewLine();
    if( !recp.skill_used ) {
        return;
    }
    const int skill_lvl = crafter->get_skill_level( recp.skill_used );
    if( skill_lvl < recp.practice_data->min_difficulty ) {
        ImGui::TextColored( cataimgui::imvec4_from_color( c_red ), "%s",
                            string_format(
                                _( "Requires minimum %s skill of %d (you have %d)" ),
                                recp.skill_used->name(),
                                recp.practice_data->min_difficulty,
                                skill_lvl ).c_str() );
    }
    std::string gains = string_format( _( "This practice will train %s" ),
                                       recp.skill_used->name() );
    if( recp.practice_data->skill_limit < MAX_SKILL ) {
        gains += string_format( _( " up to level %d" ), recp.practice_data->skill_limit );
    }
    const nc_color gain_col = skill_lvl >= recp.practice_data->skill_limit ? c_brown : c_green;
    ImGui::TextColored( cataimgui::imvec4_from_color( gain_col ), "%s", gains.c_str() );

    for( const recipe_proficiency &prof : recp.get_proficiencies() ) {
        if( !prof.required && !crafter->has_proficiency( prof.id ) ) {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_green ), "%s",
                                string_format( _( "Will train: %s" ), prof.id->name() ).c_str() );
        }
    }
}

void crafting_ui_impl::draw_recipe_steps_section( const recipe &recp,
        const temp_crafting_inventory &crafting_inv, const int batch_size )
{
    if( !recp.has_steps() || recp.steps().size() <= 1 ) {
        draw_requirement_tools( recp.simple_requirements(), crafting_inv, batch_size, 0 );
        return;
    }
    const char *steps_label = uistate.crafting_expand_steps ? _( "- steps -" ) : _( "+ steps +" );
    const float btn_w = ImGui::CalcTextSize( steps_label ).x;
    const float rgn_w = ImGui::GetContentRegionAvail().x;
    if( btn_w < rgn_w ) {
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( rgn_w - btn_w ) / 2.f );
    }
    if( nav_clickable( steps_label, c_cyan ) ) {
        uistate.crafting_expand_steps = !uistate.crafting_expand_steps;
    }
    if( !uistate.crafting_expand_steps ) {
        draw_requirement_tools( recp.simple_requirements(), crafting_inv, batch_size, 0 );
        return;
    }
    int tool_group_offset = 0;
    const float step_indent = ImGui::CalcTextSize( "    " ).x;
    const float sub_indent = ImGui::CalcTextSize( "  " ).x;
    const crafting_cost_context step_ctx{
        ccb::domains::character::book_bonuses_nearby( *( crafter ) ),
        compute_tool_speeds( recp, *crafter )
    };
    for( size_t si = 0; si < recp.steps().size(); ++si ) {
        const recipe_step &step = recp.steps()[si];
        ImGui::Indent( step_indent );
        draw_recipe_step_entry( recp, step, si, *crafter, batch_size, step_ctx, sub_indent );
        const requirement_data &step_req = step.requirements;
        if( !step_req.get_tools().empty() || !step_req.get_qualities().empty() ) {
            draw_requirement_tools( step_req, crafting_inv, batch_size, tool_group_offset );
        }
        ImGui::Unindent( step_indent );
        tool_group_offset += step_req.get_tools().size();
    }
}

void crafting_ui_impl::draw_recipe_helpers_and_nested( const recipe &recp )
{
    if( !crafter->knows_recipe( &recp ) ) {
        std::vector<const Character *> helpers;
        for( const Character *h : crafting_group ) {
            if( crafter->getID() != h->getID() && h->knows_recipe( &recp ) ) {
                helpers.push_back( h );
            }
        }
        if( !helpers.empty() ) {
            const std::string helper_list = enumerate_as_string( helpers,
            []( const Character * h ) {
                return colorize( h == &get_avatar() ? _( "You" ) : h->get_name(), c_cyan );
            } );
            cataimgui::TextColoredParagraph( c_white,
                                             string_format( _( "Known by: %s" ), helper_list ) );
            ImGui::NewLine();
        }
    }
    if( !recp.is_nested() ) {
        return;
    }
    for( const recipe_id &child_id : recp.nested_category_data ) {
        const recipe &child = child_id.obj();
        if( !available_recipes->contains( &child ) ) {
            continue;
        }
        const availability &child_avail = cached_availability( *availability_cache, *crafter,
                                          child, camp_crafting, inventory_override );
        const nc_color col = child_avail.color();
        const std::string child_name = child.result_name( true, crafter->world() );
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "  \u2022 " );
        ImGui::SameLine( 0, 0 );
        if( nav_clickable( child_name.c_str(), col ) ) {
            filterstring = child_name;
            recalc = true;
        }
    }
}

void crafting_ui_impl::draw_recipe_info_panel()
{
    if( current.empty() ) {
        return;
    }
    info_nav_count = 0;
    const recipe &recp = *current[line];
    const availability &avail = available[line];

    if( !ImGui::BeginChild( "##RECIPE_INFO", ImGui::GetContentRegionAvail(), false,
                            ImGuiWindowFlags_NoNav ) ) {
        ImGui::EndChild();
        info_nav_activated = -1;
        return;
    }
    cataimgui::set_scroll( recipe_info_scroll );
    draw_recipe_header_name( recp );

    const int batch_size = get_batch_size();
    const float region_w = ImGui::GetContentRegionAvail().x;
    draw_recipe_source_attribution( recp, avail, region_w );
    draw_recipe_flavor_text( recp, region_w );
    draw_recipe_summary_stats( recp, batch_size, region_w );
    draw_recipe_warnings( recp, avail );

    if( batch_size > 1 ) {
        const std::string savings = recp.batch_savings_string();
        if( !savings.empty() ) {
            cataimgui::draw_colored_text(
                string_format( _( "Batch time savings: %s" ), colorize( savings, c_cyan ) ),
                c_light_gray, region_w );
        }
    }

    if( !recp.is_nested() ) {
        const bool show_details = uistate.crafting_expand_details || recp.is_practice();
        if( !recp.is_practice() ) {
            const char *details_label = uistate.crafting_expand_details ? _( "- details -" ) :
                                        _( "+ details +" );
            const float btn_w = ImGui::CalcTextSize( details_label ).x;
            const float rgn_w = ImGui::GetContentRegionAvail().x;
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( rgn_w - btn_w ) / 2.f );
            if( nav_clickable( details_label, c_cyan ) ) {
                uistate.crafting_expand_details = !uistate.crafting_expand_details;
            }
        }
        if( show_details ) {
            draw_modifier_table( recp, avail, batch_size );
            draw_practice_details( recp );
        }
    }

    const bool has_recipe_content = !recp.is_nested() && (
                                        recp.has_character_requirements() ||
                                        !recp.simple_requirements().is_empty() ||
                                        recp.has_steps() ||
                                        !recp.get_character_resources().empty() );
    if( has_recipe_content ) {
        ImGui::NewLine();
        const char *recipe_hdr = _( "Recipe" );
        const float hdr_w = ImGui::CalcTextSize( recipe_hdr ).x;
        const float rgn_w = ImGui::GetContentRegionAvail().x;
        if( hdr_w < rgn_w ) {
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() + ( rgn_w - hdr_w ) / 2.f );
        }
        ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", recipe_hdr );
        ImGui::Separator();

        const temp_crafting_inventory &crafting_inv = avail.inv_override
                ? *avail.inv_override : crafter->crafting_inventory();
        if( recp.has_steps() && recp.steps().size() <= 1 ) {
            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ),
                                "%s", recp.steps().front().name.translated().c_str() );
            ImGui::NewLine();
        }
        if( recp.has_character_requirements() ) {
            //~ Header shown above a recipe's required primary character stats.
            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s",
                                _( "Character requirements:" ) );
            const auto &requirements = recp.get_character_requirements();
            for( const scaling_stat stat : character_requirement_display_order ) {
                const auto found = requirements.find( stat );
                if( found == requirements.end() ) {
                    continue;
                }
                const int val = ccb::domains::character::get_primary_stat_value( *( crafter ), stat );
                const nc_color color = val >= found->second ? c_green : c_red;
                ImGui::TextColored( cataimgui::imvec4_from_color( color ), "\u2022  %s",
                                    character_requirement_text( stat, found->second, val ).c_str() );
            }
            ImGui::Spacing();
        }
        draw_components( recp, crafting_inv, batch_size, recp.has_flag( "NEED_FULL_MAGAZINE" ) );
        if( recp.has_byproducts() ) {
            if( cached_byproduct_recipe != &recp ) {
                cached_byproduct_recipe = &recp;
                cached_byproducts = recp.get_byproducts();
            }
            ImGui::Spacing();
            ImGui::TextColored( cataimgui::imvec4_from_color( c_white ), "%s", _( "Byproducts:" ) );
            for( const auto &[bp_id, bp_count] : cached_byproducts ) {
                const int bp_c = bp_count * batch_size;
                ImGui::BulletText( "%s", string_format( "%s x%d", item::nname( bp_id, bp_c ),
                                                        bp_c ).c_str() );
            }
        }
        draw_recipe_steps_section( recp, crafting_inv, batch_size );
        draw_character_resources( recp, batch_size );
        draw_recipe_helpers_and_nested( recp );
    } else {
        draw_recipe_helpers_and_nested( recp );
    }
    ImGui::EndChild();
    info_nav_activated = -1;
}

} // namespace ccb::legacy_frontends::menus::crafting_detail
