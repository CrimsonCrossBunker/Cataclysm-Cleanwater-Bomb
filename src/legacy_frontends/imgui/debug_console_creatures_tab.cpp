#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

struct creature_row_data {
    // type of creature (npc, mon, you (ie avatar))
    std::string kind;
    std::string name;
    std::string type_id;
    std::string faction;
    int hp;
    int hp_max;
    int dist;
    std::string pos;
    std::string sel_key;
};

struct resolved_creature {
    Creature *sel = nullptr;
    monster *sel_mon = nullptr;
    npc *sel_npc = nullptr;
    // Set for the avatar and NPCs (any Character); drives the shared editable
    // sections. Stays null for monsters.
    Character *sel_char = nullptr;
};

std::vector<creature_row_data> collect_creature_rows( avatar &you, map &here,
        const tripoint_bub_ms &apos,
        const std::string &filter,
        bool within_bubble )
{
    std::vector<creature_row_data> rows;
    for( const monster &m : g->all_monsters() ) {
        const tripoint_bub_ms mpos = m.pos_bub( here );
        if( within_bubble && !here.inbounds( mpos ) ) {
            continue;
        }
        if( !filter.empty() &&
            m.get_name().find( filter ) == std::string::npos &&
            m.type->id.str().find( filter ) == std::string::npos ) {
            continue;
        }
        const std::string pos_str = mpos.to_string();
        creature_ref ref;
        ref.k = creature_ref::kind::monster;
        ref.mon_type = m.type->id.str();
        ref.mon_pos_str = pos_str;
        rows.push_back( {
            "mon", m.get_name(), m.type->id.str(),
            m.faction.id().str(), m.get_hp(), m.get_hp_max(),
            rl_dist( apos, mpos ), pos_str,
            ref.to_string()
        } );
    }
    for( const npc &n : g->all_npcs() ) {
        const tripoint_bub_ms npos = n.pos_bub( here );
        if( within_bubble && !here.inbounds( npos ) ) {
            continue;
        }
        if( !filter.empty() &&
            n.get_name().find( filter ) == std::string::npos ) {
            continue;
        }
        creature_ref ref;
        ref.k = creature_ref::kind::npc;
        ref.npc_id = n.getID().get_value();
        rows.push_back( {
            "npc", n.get_name(), "npc",
            n.get_faction() ? n.get_faction()->id.str() : std::string( "?" ),
            n.get_hp(), n.get_hp_max(),
            rl_dist( apos, npos ), npos.to_string(),
            ref.to_string()
        } );
    }
    if( filter.empty() || you.get_name().find( filter ) != std::string::npos ) {
        rows.push_back( {
            "you", you.get_name(), "avatar",
            you.get_faction() ? you.get_faction()->id.str() : std::string( "?" ),
            you.get_hp(), you.get_hp_max(),
            0, apos.to_string(),
            "avatar:player"
        } );
    }
    std::sort( rows.begin(), rows.end(),
               []( const creature_row_data & a, const creature_row_data & b ) {
        return a.dist < b.dist;
    } );
    return rows;
}

void export_creature_rows( debug_console &host,
                           const std::vector<creature_row_data> &rows )
{
    const std::vector<export_column<creature_row_data>> cols = {
        {
            "Kind", "kind", []( const creature_row_data & r ) { return r.kind; },
            []( const creature_row_data & r )
            {
                return "\"" + capture_json_escape( r.kind ) + "\"";
            }
        },
        {
            "Name", "name", []( const creature_row_data & r ) { return r.name; },
            []( const creature_row_data & r )
            {
                return "\"" + capture_json_escape( r.name ) + "\"";
            }
        },
        {
            "Type", "type", []( const creature_row_data & r ) { return r.type_id; },
            []( const creature_row_data & r )
            {
                return "\"" + capture_json_escape( r.type_id ) + "\"";
            }
        },
        {
            "Faction", "faction", []( const creature_row_data & r ) { return r.faction; },
            []( const creature_row_data & r )
            {
                return "\"" + capture_json_escape( r.faction ) + "\"";
            }
        },
        {
            "HP", "hp",
            []( const creature_row_data & r ) { return string_format( "%d/%d", r.hp, r.hp_max ); },
            []( const creature_row_data & r )
            {
                return std::to_string( r.hp );
            }
        },
        {
            "HP max", "hp_max",
            []( const creature_row_data & r ) { return std::to_string( r.hp_max ); },
            []( const creature_row_data & r )
            {
                return std::to_string( r.hp_max );
            }
        },
        {
            "Dist", "dist", []( const creature_row_data & r ) { return std::to_string( r.dist ); },
            []( const creature_row_data & r )
            {
                return std::to_string( r.dist );
            }
        },
        {
            "Pos", "pos", []( const creature_row_data & r ) { return r.pos; },
            []( const creature_row_data & r )
            {
                return "\"" + capture_json_escape( r.pos ) + "\"";
            }
        },
    };
    export_rows( host, "creatures", "creatures", rows, cols );
}

void draw_creature_table_row( const creature_row_data &r, std::string &selected_id )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const bool is_selected = selected_id == r.sel_key;
    if( ImGui::Selectable( ( r.kind + "##sel_" + r.sel_key ).c_str(),
                           is_selected,
                           ImGuiSelectableFlags_SpanAllColumns |
                           ImGuiSelectableFlags_AllowOverlap ) ) {
        selected_id = r.sel_key;
    }
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( r.name, c_white );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( r.type_id.c_str() );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( r.faction.c_str() );
    ImGui::TableNextColumn();
    ImGui::Text( "%d/%d", r.hp, r.hp_max );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", r.dist );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( r.pos.c_str() );
    ImGui::TableNextColumn();
    add_monitor_button(
        ( "cre_mon_" + r.sel_key ).c_str(),
        r.kind + ":" + r.name,
        snap::creature_named( r.name ) );
}

void draw_creature_table( const std::vector<creature_row_data> &rows,
                          const std::string &filter, bool within_bubble,
                          std::string &selected_id )
{
    const float details_h = ImGui::GetFrameHeightWithSpacing() * 8.0f;
    const float avail_y = ImGui::GetContentRegionAvail().y;
    const float table_h = avail_y - details_h - ImGui::GetStyle().ItemSpacing.y;

    if( !ImGui::BeginTable( "creatures_table", 8,
                            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                            ImGuiTableFlags_NoSavedSettings,
                            ImVec2( 0.0f, fit_table_height(
                                        static_cast<int>( rows.size() ),
                                        std::max( table_h, 120.0f ) ) ) ) ) {
        return;
    }
    const uint64_t key = lk_str( lk_mix( within_bubble ? 1u : 0u,
                                         rows.size() ), filter );
    const std::vector<colspec<creature_row_data>> specs = {
        {
            "Kind", colw::fit, []( const creature_row_data & r )
            {
                return r.kind;
            }
        },
        { "Name", colw::stretch },
        { "Type", colw::fit, []( const creature_row_data & r ) { return r.type_id; }, 0.0f, 1.0f, 0.25f },
        { "Faction", colw::fit, []( const creature_row_data & r ) { return r.faction; }, 0.0f, 1.0f, 0.2f },
        {
            "HP", colw::fit, []( const creature_row_data & r )
            {
                return string_format( "%d/%d", r.hp, r.hp_max );
            }
        },
        {
            "Dist", colw::fit, []( const creature_row_data & r )
            {
                return std::to_string( r.dist );
            }
        },
        { "Pos", colw::fit, []( const creature_row_data & r ) { return r.pos; }, 0.0f, 1.0f, 0.25f },
        { "+M", colw::widget, {}, 40.0f },
    };
    setup_columns<creature_row_data>( "creatures_table", key, specs, rows );
    ImGui::TableSetupScrollFreeze( 0, 1 );
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin( static_cast<int>( rows.size() ) );
    while( clipper.Step() ) {
        grow_columns<creature_row_data>( "creatures_table", specs, rows, clipper.DisplayStart,
                                         clipper.DisplayEnd );
        for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
            draw_creature_table_row( rows[i], selected_id );
        }
    }
    ImGui::EndTable();
}

resolved_creature resolve_selected_creature( const std::string &selected_id,
        avatar &you, map &here )
{
    resolved_creature rc;
    if( selected_id == "avatar:player" ) {
        rc.sel = &you;
        rc.sel_char = &you;
        return rc;
    }
    const std::optional<creature_ref> ref = creature_ref::parse( selected_id );
    if( !ref.has_value() ) {
        return rc;
    }
    if( ref->k == creature_ref::kind::npc ) {
        for( npc &n : g->all_npcs() ) {
            if( n.getID().get_value() == ref->npc_id ) {
                rc.sel = &n;
                rc.sel_npc = &n;
                rc.sel_char = &n;
                return rc;
            }
        }
        return rc;
    }
    for( monster &m : g->all_monsters() ) {
        if( m.type->id.str() != ref->mon_type ) {
            continue;
        }
        if( !ref->mon_pos_str.has_value() ||
            m.pos_bub( here ).to_string() == *ref->mon_pos_str ) {
            rc.sel = &m;
            rc.sel_mon = &m;
            return rc;
        }
    }
    return rc;
}

void draw_creature_summary_panel( const resolved_creature &rc, map &here )
{
    kv_panel( "creature_details", [&]() {
        kv_row( "name", rc.sel->get_name() );
        kv_row( "pos", rc.sel->pos_bub( here ).to_string() );
        kv_row( "hp", string_format( "%d / %d", rc.sel->get_hp(),
                                     rc.sel->get_hp_max() ) );
        if( rc.sel_mon ) {
            kv_row( "type", rc.sel_mon->type->id.str() );
            kv_row( "faction", rc.sel_mon->faction.id().str() );
            kv_row( "speed", std::to_string( rc.sel_mon->get_speed() ) );
            kv_row( "morale", std::to_string( rc.sel_mon->morale ) );
            kv_row( "anger", std::to_string( rc.sel_mon->anger ) );
        }
        if( rc.sel_npc ) {
            kv_row( "char id",
                    std::to_string( rc.sel_npc->getID().get_value() ) );
            kv_row( "faction",
                    rc.sel_npc->get_faction() ? rc.sel_npc->get_faction()->id.str()
                    : std::string( "?" ) );
            kv_row( "attitude",
                    std::to_string( static_cast<int>( rc.sel_npc->get_attitude() ) ) );
            kv_row( "likes/respects/trusts",
                    string_format( "%d / %d / %d",
                                   rc.sel_npc->op_of_u.trust,
                                   rc.sel_npc->op_of_u.value,
                                   rc.sel_npc->op_of_u.fear ) );
        }
    } );
}

void draw_creature_action_buttons( debug_console &host, const resolved_creature &rc,
                                   map &here, const tripoint_bub_ms &apos )
{
    // Heal/Kill/Teleport act on a non-avatar target. The avatar uses the
    // Player tab's Health controls and must not be Kill-able from here.
    if( !rc.sel_mon && !rc.sel_npc ) {
        return;
    }
    if( ImGui::Button( "Heal##cr" ) ) {
        if( rc.sel_mon ) {
            rc.sel_mon->set_hp( rc.sel_mon->get_hp_max() );
        } else if( rc.sel_npc ) {
            rc.sel_npc->healall( 9999 );
        }
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Restore the selected creature to full HP" );
    }
    ImGui::SameLine();
    if( ImGui::Button( "Kill##cr" ) ) {
        rc.sel->die( &here, nullptr );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Kill the selected creature with no killer attribution" );
    }
    ImGui::SameLine();
    if( ImGui::Button( "Teleport here##cr" ) ) {
        rc.sel->setpos( here, apos );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s",
                           "Move the selected creature to the avatar's tile" );
    }
    if( rc.sel_npc ) {
        ImGui::SameLine();
        if( ImGui::Button( "Control NPC##cr" ) ) {
            host.defer_action( debug_menu_index::CONTROL_NPC );
        }
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s",
                               "Launch the legacy Control NPC menu (this NPC may not be preselected)" );
        }
    }
}

void draw_creature_effects_section( Creature &sel )
{
    if( !ImGui::CollapsingHeader( "Effects##cr" ) ) {
        return;
    }
    const std::vector<std::reference_wrapper<const effect>> effs = sel.get_effects();
    if( effs.empty() ) {
        ImGui::TextDisabled( "%s", "(none)" );
        return;
    }
    if( !ImGui::BeginTable( "cr_effects", 3,
                            ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders |
                            ImGuiTableFlags_SizingStretchProp ) ) {
        return;
    }
    ImGui::TableSetupColumn( "Effect", ImGuiTableColumnFlags_WidthStretch );
    fit_col( "Intensity" );
    fit_col( "Bodypart" );
    ImGui::TableHeadersRow();
    for( const effect &e : effs ) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        cataimgui::draw_colored_text( e.disp_name(), c_white );
        ImGui::TableNextColumn();
        ImGui::Text( "%d", e.get_intensity() );
        ImGui::TableNextColumn();
        ImGui::TextUnformatted( e.get_bp().id().str().c_str() );
    }
    ImGui::EndTable();
}

void draw_monster_detail_sections( debug_console &host, monster &sel_mon, map &here )
{
    if( ImGui::CollapsingHeader( "Monster type##cr" ) ) {
        const mtype &mt = *sel_mon.type;
        kv_panel( "cr_mtype", [&]() {
            kv_row( "id", mt.id.str() );
            kv_row( "size", std::to_string( static_cast<int>( mt.size ) ) );
            kv_row( "difficulty", std::to_string( mt.get_total_difficulty() ) );
            kv_row( "base_speed", std::to_string( mt.speed ) );
            kv_row( "hp_max", std::to_string( mt.hp ) );
            kv_row( "morale_default", std::to_string( mt.morale ) );
            kv_row( "agro_default", std::to_string( mt.agro ) );
            kv_row( "vision_day/night",
                    string_format( "%d / %d", mt.vision_day, mt.vision_night ) );
        } );
    }

    if( ImGui::CollapsingHeader( "Monster inventory##cr" ) ) {
        if( ImGui::SmallButton( "Show in Items tab##mon" ) ) {
            host.show_items_for_monster( sel_mon.type->id.str(),
                                         sel_mon.pos_bub( here ) );
        }
        if( ImGui::IsItemHovered() ) {
            ImGui::SetTooltip( "%s", "Show this monster.s inventory in Items tab" );
        }
        if( sel_mon.inv.empty() ) {
            ImGui::TextDisabled( "%s", "(empty)" );
        } else {
            for( const item &it : sel_mon.inv ) {
                ImGui::Bullet();
                cataimgui::draw_colored_text( it.tname(), c_white );
            }
        }
    }
}

void draw_npc_inventory_section( debug_console &host, npc &sel_npc )
{
    if( !ImGui::CollapsingHeader( "NPC inventory##cr" ) ) {
        return;
    }
    if( ImGui::SmallButton( "Show in Items tab##npc" ) ) {
        host.show_items_for_npc( sel_npc.getID() );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Show this NPC.s inventory in Items tab" );
    }
    const item_location wielded = sel_npc.get_wielded_item();
    if( wielded ) {
        ImGui::TextDisabled( "%s", "wielded:" );
        ImGui::SameLine();
        cataimgui::draw_colored_text( wielded->tname(), c_white );
    } else {
        ImGui::TextDisabled( "%s", "(empty hands)" );
    }
    const std::vector<item_location> all = sel_npc.all_items_loc();
    ImGui::TextDisabled( "%d carried", static_cast<int>( all.size() ) );
    for( const item_location &loc : all ) {
        if( loc ) {
            ImGui::Bullet();
            cataimgui::draw_colored_text( loc->tname(), c_white );
        }
    }
}

} // namespace

const char *tab_creatures_view::label() const
{
    return "Creatures";
}

void tab_creatures_view::load_state( const JsonObject &nested )
{
    nested.read( "filter", creature_filter );
    nested.read( "selected_id", creature_selected_id );
    nested.read( "filter_within_bubble", filter_within_bubble );
}

void tab_creatures_view::save_state( JsonOut &jo ) const
{
    jo.member( "filter", creature_filter );
    jo.member( "selected_id", creature_selected_id );
    jo.member( "filter_within_bubble", filter_within_bubble );
}

void tab_creatures_view::draw_body( debug_console &host )
{
    ImGui::SetNextItemWidth( 240 );
    ImGui::InputText( "Filter##creatures", &creature_filter );
    ImGui::SameLine();
    ImGui::Checkbox( "Bubble only", &filter_within_bubble );

    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms apos = you.pos_bub( here );

    const std::vector<creature_row_data> rows = collect_creature_rows(
            you, here, apos, creature_filter, filter_within_bubble );
    ImGui::Text( "%d creatures", static_cast<int>( rows.size() ) );
    export_creature_rows( host, rows );
    draw_creature_table( rows, creature_filter, filter_within_bubble, creature_selected_id );

    ImGui::SeparatorText( creature_selected_id.empty()
                          ? "Select a creature to inspect"
                          : creature_selected_id.c_str() );
    if( creature_selected_id.empty() ) {
        return;
    }

    const resolved_creature rc = resolve_selected_creature(
                                     creature_selected_id, you, here );
    if( !rc.sel ) {
        ImGui::TextDisabled( "%s", "(no longer present)" );
        return;
    }

    draw_creature_summary_panel( rc, here );
    draw_creature_action_buttons( host, rc, here, apos );

    if( ImGui::CollapsingHeader( "Description##cr" ) ) {
        const std::vector<std::string> desc = rc.sel->extended_description();
        for( const std::string &line : desc ) {
            cataimgui::draw_colored_text( line, c_white );
        }
    }

    draw_creature_effects_section( *rc.sel );
    if( rc.sel_mon ) {
        draw_monster_detail_sections( host, *rc.sel_mon, here );
    }
    // Avatar and NPCs share the editable Character sections; monsters are not
    // Character and keep only their monster-specific panels.
    if( rc.sel_char ) {
        render_char_stats( *rc.sel_char );
        render_char_vitals( *rc.sel_char );
        render_char_metabolism( *rc.sel_char );
        render_char_skills( *rc.sel_char, char_edit );
        render_char_proficiencies( *rc.sel_char, char_edit );
    }
    if( rc.sel_npc ) {
        draw_npc_inventory_section( host, *rc.sel_npc );
    }
}

} // namespace debug_menu
