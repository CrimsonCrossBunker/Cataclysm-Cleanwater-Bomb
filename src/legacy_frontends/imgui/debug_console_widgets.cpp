#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/proficiency.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/imgui/debug_console.h"

namespace debug_menu
{

namespace
{

std::unordered_map<std::string, colw_cache> &colw_caches()
{
    static std::unordered_map<std::string, colw_cache> m;
    return m;
}

void draw_proficiency_actions( Character &ch, character_edit_state &st )
{
    ImGui::SetNextItemWidth( 220.0f );
    ImGui::InputTextWithHint( "##prof_filter", "filter", &st.prof_filter );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Learn all##profs" ) ) {
        for( const proficiency &pr : proficiency::get_all() ) {
            if( !ch.has_proficiency( pr.prof_id() ) ) {
                ch.add_proficiency( pr.prof_id(), true );
            }
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Mark every loaded proficiency as learned, bypassing prerequisite chains" );
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Forget all##profs" ) ) {
        for( const proficiency_id &pid : ccb::domains::character::known_proficiencies( ch ) ) {
            ccb::domains::character::lose_proficiency( ch,  pid, true );
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Drop every proficiency this character currently knows" );
    }
}

void draw_proficiency_row( Character &ch, const proficiency &pr )
{
    const proficiency_id pid = pr.prof_id();
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( pr.name(), c_white );
    ImGui::TableNextColumn();
    bool known = ch.has_proficiency( pid );
    if( ImGui::Checkbox( ( "##k_" + pid.str() ).c_str(), &known ) ) {
        if( known ) {
            ch.add_proficiency( pid, true );
        } else {
            ccb::domains::character::lose_proficiency( ch,  pid, true );
        }
    }
    ImGui::TableNextColumn();
    if( known ) {
        ImGui::TextDisabled( "%s", "learned" );
    } else {
        const int max_turns = to_turns<int>( pr.time_to_learn() );
        const int cur_turns = to_turns<int>( ccb::domains::character::get_proficiency_practiced_time( ch,
                                             pid ) );
        int pct = max_turns > 0 ? cur_turns * 100 / max_turns : 0;
        ImGui::SetNextItemWidth( -1.0f );
        if( ImGui::SliderInt( ( "##p_" + pid.str() ).c_str(), &pct, 0, 100, "%d%%" ) ) {
            if( pct >= 100 ) {
                ch.add_proficiency( pid, true );
            } else {
                ccb::domains::character::set_proficiency_practiced_time( ch,  pid, pct * max_turns / 100 );
            }
        }
    }
    ImGui::TableNextColumn();
    add_monitor_button(
        ( "prof_mon_" + pid.str() ).c_str(),
        ch.get_name() + " prof:" + pid.str(),
        snap::char_proficiency( ch.getID(), pid ) );
}

} // namespace

void kv_row( const char *k, const std::string &v )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled( "%s", k );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( v.c_str() );
}

void kv_panel( const char *id, const std::function<void()> &body )
{
    if( ImGui::BeginTable( id, 2, ImGuiTableFlags_SizingStretchProp ) ) {
        ImGui::TableSetupColumn( "k", ImGuiTableColumnFlags_WidthFixed, 160.0f );
        ImGui::TableSetupColumn( "v" );
        body();
        ImGui::EndTable();
    }
}

colw_cache &get_colw_cache( const char *cache_id )
{
    return colw_caches()[cache_id];
}

colw_cache *find_colw_cache( const char *cache_id )
{
    auto it = colw_caches().find( cache_id );
    return it == colw_caches().end() ? nullptr : &it->second;
}

uint64_t lk_mix( uint64_t h, uint64_t v )
{
    return h ^ ( v + 0x9e3779b97f4a7c15ULL + ( h << 6 ) + ( h >> 2 ) );
}

uint64_t lk_str( uint64_t h, const std::string &s )
{
    return lk_mix( h, std::hash<std::string> {}( s ) );
}

void clip_tooltip( const std::string &full, float cell_w )
{
    if( ImGui::IsItemHovered() && ImGui::CalcTextSize( full.c_str() ).x > cell_w ) {
        ImGui::SetTooltip( "%s", full.c_str() );
    }
}

std::string creature_ref::to_string() const
{
    if( k == kind::npc ) {
        return "npc:" + std::to_string( npc_id );
    }
    if( mon_pos_str.has_value() ) {
        return "mon:" + mon_type + "@" + *mon_pos_str;
    }
    return "mon:" + mon_type;
}

std::optional<creature_ref> creature_ref::parse( std::string_view s )
{
    if( s.rfind( "npc:", 0 ) == 0 ) {
        const std::string id_part( s.substr( 4 ) );
        try {
            return creature_ref{ kind::npc, std::stoi( id_part ), {}, std::nullopt };
        } catch( const std::exception & ) {
            return std::nullopt;
        }
    }
    if( s.rfind( "mon:", 0 ) == 0 ) {
        const std::string body( s.substr( 4 ) );
        const std::size_t at = body.find( '@' );
        creature_ref r;
        r.k = kind::monster;
        if( at == std::string::npos ) {
            r.mon_type = body;
        } else {
            r.mon_type = body.substr( 0, at );
            r.mon_pos_str = body.substr( at + 1 );
        }
        return r;
    }
    return std::nullopt;
}

std::string item_source_ref::to_string() const
{
    switch( k ) {
        case kind::avatar:
            return "avatar";
        case kind::tile_current:
            return "tile:current";
        case kind::npc:
            return "npc:" + std::to_string( npc_id );
        case kind::monster:
            if( mon_pos_str.has_value() ) {
                return "mon:" + mon_type + "@" + *mon_pos_str;
            }
            return "mon:" + mon_type;
    }
    return "avatar";
}

std::optional<item_source_ref> item_source_ref::parse( std::string_view s )
{
    if( s == "avatar" ) {
        return item_source_ref{ kind::avatar, 0, {}, std::nullopt };
    }
    if( s == "tile:current" ) {
        return item_source_ref{ kind::tile_current, 0, {}, std::nullopt };
    }
    if( const std::optional<creature_ref> cr = creature_ref::parse( s );
        cr.has_value() ) {
        item_source_ref r;
        r.k = ( cr->k == creature_ref::kind::npc ) ? kind::npc : kind::monster;
        r.npc_id = cr->npc_id;
        r.mon_type = cr->mon_type;
        r.mon_pos_str = cr->mon_pos_str;
        return r;
    }
    return std::nullopt;
}

void framed_section( const char *id, const char *label,
                     const std::function<void()> &body )
{
    ImGui::SeparatorText( label );
    ImGui::PushID( id );
    ImGui::Indent();
    body();
    ImGui::Unindent();
    ImGui::PopID();
}

float fit_table_height( int n_rows, float cap_h )
{
    const float row_h = ImGui::GetTextLineHeightWithSpacing();
    const float header_h = ImGui::GetFrameHeightWithSpacing();
    const float content_h = header_h
                            + row_h * static_cast<float>( std::max( 1, n_rows ) )
                            + 4.0f;
    return std::min( content_h, cap_h );
}

void fit_col( const char *label, ImGuiTableColumnFlags extra_flags )
{
    // init width 0 => ImGui auto-sizes the fixed column to the wider of its
    // header and its submitted (visible, under a clipper) cells.
    ImGui::TableSetupColumn( label, ImGuiTableColumnFlags_WidthFixed | extra_flags, 0.0f );
}

void scalar_slider_table( const char *id, const std::vector<slider_row> &rows,
                          int pairs_per_row )
{
    if( rows.empty() || pairs_per_row < 1 ) {
        return;
    }
    // Shared label-column width so all slider tracks start at the same x.
    float label_w = 0.0f;
    for( const slider_row &r : rows ) {
        label_w = std::max( label_w, ImGui::CalcTextSize( r.label.c_str() ).x );
    }
    label_w += 8.0f;
    ImGui::PushID( id );
    if( ImGui::BeginTable( "scalar_sliders", pairs_per_row * 2,
                           ImGuiTableFlags_SizingStretchProp ) ) {
        for( int p = 0; p < pairs_per_row; p++ ) {
            ImGui::TableSetupColumn( "l", ImGuiTableColumnFlags_WidthFixed, label_w );
            ImGui::TableSetupColumn( "s", ImGuiTableColumnFlags_WidthStretch );
        }
        for( size_t i = 0; i < rows.size(); i++ ) {
            if( i % static_cast<size_t>( pairs_per_row ) == 0 ) {
                ImGui::TableNextRow();
            }
            const slider_row &r = rows[i];
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted( r.label.c_str() );
            ImGui::TableNextColumn();
            int v = r.get();
            ImGui::PushID( static_cast<int>( i ) );
            ImGui::SetNextItemWidth( -1.0f );
            if( ImGui::SliderInt( "##v", &v, r.lo, r.hi ) ) {
                r.set( v );
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
}

void add_monitor_button( const char *id, const std::string &label,
                         std::function<std::string()> snap,
                         monitor_mode mode )
{
    ImGui::PushID( id );
    const bool clicked = ImGui::SmallButton( "+M" );
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Add monitor (visible in Trace > Monitors)" );
    }
    if( clicked ) {
        debug_capture::instance().add_monitor( label, std::move( snap ), mode );
        debug_capture::instance().push_debug_log(
            debugmode::DF_MONITOR, "added monitor " + label );
    }
    ImGui::PopID();
}

ImVec4 category_color( int cat )
{
    const float golden = 137.508f;
    float hue = std::fmod( static_cast<float>( cat ) * golden, 360.0f ) / 360.0f;
    float r = 0.0f;
    float gv = 0.0f;
    float b = 0.0f;
    ImGui::ColorConvertHSVtoRGB( hue, 0.55f, 0.95f, r, gv, b );
    return ImVec4( r, gv, b, 1.0f );
}

int fuzzy_score( std::string_view haystack, std::string_view needle )
{
    if( needle.empty() ) {
        return 1;
    }
    std::string h;
    h.reserve( haystack.size() );
    for( char c : haystack ) {
        h.push_back( static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) ) );
    }
    std::string n;
    n.reserve( needle.size() );
    for( char c : needle ) {
        n.push_back( static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) ) );
    }

    size_t ni = 0;
    int score = 0;
    int run = 0;
    int last_idx = -2;
    for( size_t i = 0; i < h.size() && ni < n.size(); i++ ) {
        if( h[i] == n[ni] ) {
            ni++;
            if( static_cast<int>( i ) == last_idx + 1 ) {
                run++;
                score += 3 + run;
            } else {
                run = 0;
                score += 1;
            }
            if( i == 0 ) {
                score += 2;
            }
            last_idx = static_cast<int>( i );
        }
    }
    if( ni < n.size() ) {
        return 0;
    }
    return score;
}

void render_char_stats( Character &ch )
{
    framed_section( "p_stats", "Stats", [&]() {
        scalar_slider_table( "p_stats", {
            {
                "STR", 1, 30, [&] { return ch.get_str_base(); }, [&]( int v )
                {
                    ch.set_str_base( v );
                }
            },
            {
                "DEX", 1, 30, [&] { return ch.get_dex_base(); }, [&]( int v )
                {
                    ch.set_dex_base( v );
                }
            },
            {
                "INT", 1, 30, [&] { return ch.get_int_base(); }, [&]( int v )
                {
                    ch.set_int_base( v );
                }
            },
            {
                "PER", 1, 30, [&] { return ch.get_per_base(); }, [&]( int v )
                {
                    ch.set_per_base( v );
                }
            },
        } );
    } );
}

void render_char_vitals( Character &ch )
{
    framed_section( "p_vitals", "Vitals", [&]() {
        add_monitor_button( "vitals_mon", ch.get_name() + ":vitals",
                            snap::char_vitals( ch.getID() ) );
        scalar_slider_table( "p_vitals", {
            {
                "Hunger", -300, 600, [&] { return ch.get_hunger(); }, [&]( int v )
                {
                    ch.set_hunger( v );
                }
            },
            {
                "Thirst", -100, 1200, [&] { return ch.get_thirst(); }, [&]( int v )
                {
                    ch.set_thirst( v );
                }
            },
            {
                "Sleepiness", 0, 1500, [&] { return ch.get_sleepiness(); }, [&]( int v )
                {
                    ch.set_sleepiness( v );
                }
            },
            {
                "Pain", 0, 500, [&] { return ch.get_pain(); }, [&]( int v )
                {
                    ch.set_pain( v );
                }
            },
            {
                "Focus", 0, 200, [&] { return ch.get_focus(); }, [&]( int v )
                {
                    ccb::domains::character::set_focus( ch, v );
                }
            },
            {
                "Painkiller", 0, 240, [&] { return ch.get_painkiller(); }, [&]( int v )
                {
                    ch.set_painkiller( v );
                }
            },
        } );
    } );
}

void render_char_metabolism( Character &ch )
{
    framed_section( "p_metab", "Metabolism", [&]() {
        ImGui::Text( "%s", string_format(
                         "Hunger: %d  Thirst: %d  kcal: %d/%d  BMI: %.1f  BMR: %d",
                         ch.get_hunger(), ch.get_thirst(),
                         ch.get_stored_kcal(), ch.get_healthy_kcal(),
                         ch.get_bmi_fat(), ccb::domains::character::get_bmr( ch ) ).c_str() );
        ImGui::SameLine();
        add_monitor_button( "p_metab_mon", ch.get_name() + ":metabolism",
                            snap::char_metabolism( ch.getID() ) );
        ImGui::Text( "%s", string_format(
                         "Stomach: %d/%d mL, %d kcal  |  Guts: %d/%d mL, %d kcal",
                         units::to_milliliter( ch.metabolism().stomach.contains() ),
                         units::to_milliliter( ch.metabolism().stomach.capacity( ch ) ),
                         ch.metabolism().stomach.get_calories(),
                         units::to_milliliter( ch.metabolism().guts.contains() ),
                         units::to_milliliter( ch.metabolism().guts.capacity( ch ) ),
                         ch.metabolism().guts.get_calories() ).c_str() );
        ImGui::SameLine();
        add_monitor_button( "p_gi_mon", ch.get_name() + ":gi",
                            snap::char_gi( ch.getID() ) );
    } );
}

void render_char_skills( Character &ch, character_edit_state &st )
{
    if( !ImGui::CollapsingHeader( "Skills##p_skills" ) ) {
        return;
    }
    ImGui::Indent();
    const float slider_w = 180.0f;
    ImGui::SetNextItemWidth( slider_w );
    ImGui::SliderInt( "Set all theory##bulk", &st.bulk_theory, 0, 10 );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Apply##bulk_th" ) ) {
        for( const Skill &sk : Skill::skills ) {
            ch.set_knowledge_level( sk.ident(), st.bulk_theory );
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Set the theory (knowledge level of every skill to the slider value)" );
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( slider_w );
    ImGui::SliderInt( "Set all practice##bulk", &st.bulk_practice, 0, 10 );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Apply##bulk_pr" ) ) {
        for( const Skill &sk : Skill::skills ) {
            ch.set_skill_level( sk.ident(), st.bulk_practice );
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Set the practice level of every skill to the slider value" );
    }
    ImGui::Separator();
    if( ImGui::BeginTable( "p_skills_table", 4,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                           ImGuiTableFlags_SizingStretchProp ) ) {
        ImGui::TableSetupColumn( "Skill", ImGuiTableColumnFlags_WidthStretch );
        // Slider cells have no intrinsic width; pin a fixed column so they
        // don't collapse to the header.
        ImGui::TableSetupColumn( "Theory", ImGuiTableColumnFlags_WidthFixed, 200.0f );
        ImGui::TableSetupColumn( "Practice", ImGuiTableColumnFlags_WidthFixed, 200.0f );
        fit_col( "+M" );
        ImGui::TableHeadersRow();
        for( const Skill &sk : Skill::skills ) {
            const skill_id &sid = sk.ident();
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            cataimgui::draw_colored_text( sk.name(), c_white );
            ImGui::TableNextColumn();
            int theory = ch.get_knowledge_level( sid );
            ImGui::SetNextItemWidth( -1.0f );
            if( ImGui::SliderInt( ( "##th_" + sid.str() ).c_str(), &theory, 0, 10 ) ) {
                ch.set_knowledge_level( sid, theory );
            }
            ImGui::TableNextColumn();
            int practice = static_cast<int>( ch.get_skill_level( sid ) );
            ImGui::SetNextItemWidth( -1.0f );
            if( ImGui::SliderInt( ( "##pr_" + sid.str() ).c_str(), &practice, 0, 10 ) ) {
                ch.set_skill_level( sid, practice );
            }
            ImGui::TableNextColumn();
            add_monitor_button(
                ( "skill_mon_" + sid.str() ).c_str(),
                ch.get_name() + " skill:" + sid.str(),
                snap::char_skill( ch.getID(), sid ) );
        }
        ImGui::EndTable();
    }
    ImGui::Unindent();
}

void render_char_proficiencies( Character &ch, character_edit_state &st )
{
    if( !ImGui::CollapsingHeader( "Proficiencies##p_profs" ) ) {
        return;
    }
    ImGui::Indent();
    draw_proficiency_actions( ch, st );
    const std::vector<proficiency> &all_profs = proficiency::get_all();
    std::vector<const proficiency *> filtered;
    filtered.reserve( all_profs.size() );
    for( const proficiency &pr : all_profs ) {
        if( st.prof_filter.empty() ||
            pr.name().find( st.prof_filter ) != std::string::npos ) {
            filtered.push_back( &pr );
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled( "%d / %d", static_cast<int>( filtered.size() ),
                         static_cast<int>( all_profs.size() ) );
    if( ImGui::BeginTable( "p_profs_table", 4,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                           ImGuiTableFlags_NoSavedSettings,
                           ImVec2( 0.0f, 320.0f ) ) ) {
        const uint64_t key = lk_mix( lk_str( lk_mix( 0u, filtered.size() ),
                                             st.prof_filter ),
                                     static_cast<uint64_t>( ch.getID().get_value() ) );
        setup_columns<const proficiency *>( "p_profs_table", key, {
            { "Name", colw::stretch },
            { "Known", colw::fit },
            { "Progress", colw::widget, {}, 220.0f },
            { "+M", colw::widget, {}, 40.0f },
        }, filtered );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin( static_cast<int>( filtered.size() ) );
        while( clipper.Step() ) {
            for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
                draw_proficiency_row( ch, *filtered[i] );
            }
        }
        ImGui::EndTable();
    }
    ImGui::Unindent();
}

} // namespace debug_menu
