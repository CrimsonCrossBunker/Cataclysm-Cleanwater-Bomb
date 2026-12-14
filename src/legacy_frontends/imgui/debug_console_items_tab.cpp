#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/items/item_category.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/material.h"
#include "domains/items/visitable.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/json.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

struct item_source_opt {
    std::string key;
    std::string label;
};

struct item_row {
    std::string name;        // colored tname
    std::string plain;       // tname without color tags (for filter)
    std::string type_id;
    std::string category;
    std::string material;
    std::string location;    // "tile" or pocket / parent context
    int count;
    int charges;             // -1 if not a charged item
    int damage;
    int weight_g;
    int volume_ml;
    // Ordinal among rows sharing the same (type_id, location). Drives
    // stable selection identity across filter changes.
    int instance_rank = 0;
    std::vector<std::string> flags;
};

std::vector<item_source_opt> build_item_sources( map &here, const tripoint_bub_ms &apos )
{
    std::vector<item_source_opt> sources;
    item_source_ref avatar_ref;
    avatar_ref.k = item_source_ref::kind::avatar;
    sources.push_back( { avatar_ref.to_string(), "Avatar (carried)" } );

    item_source_ref tile_ref;
    tile_ref.k = item_source_ref::kind::tile_current;
    sources.push_back( {
        tile_ref.to_string(),
        string_format( "Tile (current @ %s)", apos.to_string() )
    } );

    for( npc &n : g->all_npcs() ) {
        if( here.inbounds( n.pos_bub( here ) ) ) {
            item_source_ref npc_ref;
            npc_ref.k = item_source_ref::kind::npc;
            npc_ref.npc_id = n.getID().get_value();
            sources.push_back( {
                npc_ref.to_string(),
                string_format( "NPC: %s", n.get_name() )
            } );
        }
    }
    for( monster &m : g->all_monsters() ) {
        if( here.inbounds( m.pos_bub( here ) ) ) {
            item_source_ref mon_ref;
            mon_ref.k = item_source_ref::kind::monster;
            mon_ref.mon_type = m.type->id.str();
            mon_ref.mon_pos_str = m.pos_bub( here ).to_string();
            sources.push_back( {
                mon_ref.to_string(),
                string_format( "Mon: %s @ %s", m.get_name(),
                               m.pos_bub( here ).to_string() )
            } );
        }
    }
    return sources;
}

int resolve_item_source_index( const std::vector<item_source_opt> &sources,
                               std::string &items_source,
                               bool &cleared_selection,
                               std::optional<std::string> &reverted_from_source )
{
    for( int i = 0; i < static_cast<int>( sources.size() ); i++ ) {
        if( sources[i].key == items_source ) {
            return i;
        }
    }
    // Persisted source is gone (NPC moved out of bubble, monster died,
    // etc.). Snap to Avatar and remember the old key for the sticky
    // warning until the user picks a fresh source.
    reverted_from_source = items_source;
    items_source = sources[0].key;
    cleared_selection = true;
    return 0;
}

void draw_item_source_section( const std::vector<item_source_opt> &sources,
                               int cur_src_idx,
                               std::string &items_source,
                               std::string &item_filter,
                               bool &cleared_selection,
                               std::optional<std::string> &reverted_from_source )
{
    framed_section( "items_src", "Source", [&]() {
        if( reverted_from_source.has_value() ) {
            ImGui::TextColored( ImVec4( 0.95f, 0.7f, 0.4f, 1.0f ), "%s",
                                string_format(
                                    "Previous source \"%s\" no longer present; reverted to Avatar.",
                                    *reverted_from_source ).c_str() );
        }
        ImGui::SetNextItemWidth( 360.0f );
        if( ImGui::BeginCombo( "##items_src_combo",
                               sources[cur_src_idx].label.c_str() ) ) {
            for( int i = 0; i < static_cast<int>( sources.size() ); i++ ) {
                const bool sel = i == cur_src_idx;
                // Same-named sources (e.g. two NPCs) would collide; scope by index.
                ImGui::PushID( i );
                if( ImGui::Selectable( sources[i].label.c_str(), sel ) ) {
                    items_source = sources[i].key;
                    cleared_selection = true;
                    reverted_from_source.reset();
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth( -1.0f );
        ImGui::InputTextWithHint( "Filter##items",
                                  "name / type id / category", &item_filter );
    } );
}

item_row build_item_row( const item &it, const std::string &location )
{
    item_row r;
    r.name = it.tname();
    r.plain = remove_color_tags( r.name );
    r.type_id = it.typeId().str();
    r.category = ccb::domains::items::get_category_shallow( it ).id.str();
    r.material = ccb::domains::items::get_base_material( it ).id.str();
    r.location = location;
    r.count = it.count();
    r.charges = it.count_by_charges() ? it.charges : -1;
    r.damage = it.damage();
    r.weight_g = static_cast<int>( units::to_gram( it.weight() ) );
    r.volume_ml = static_cast<int>( units::to_milliliter( it.volume() ) );
    for( const flag_id &f : it.get_flags() ) {
        r.flags.push_back( f.str() );
    }
    return r;
}

bool item_row_matches_filter( const item_row &r, const std::string &filter )
{
    if( filter.empty() ) {
        return true;
    }
    return r.plain.find( filter ) != std::string::npos ||
           r.type_id.find( filter ) != std::string::npos ||
           r.category.find( filter ) != std::string::npos;
}

void collect_monster_items( map &here, const item_source_ref &src_ref,
                            const std::function<void( const item &, const std::string & )> &add )
{
    for( monster &m : g->all_monsters() ) {
        if( m.type->id.str() != src_ref.mon_type ) {
            continue;
        }
        if( src_ref.mon_pos_str.has_value() &&
            m.pos_bub( here ).to_string() != *src_ref.mon_pos_str ) {
            continue;
        }
        for( const item &it : m.inv ) {
            add( it, "mon_inv" );
        }
        break;
    }
}

std::vector<item_row> collect_item_rows( avatar &you, map &here,
        const tripoint_bub_ms &apos,
        const std::string &items_source,
        const std::string &item_filter )
{
    std::vector<item_row> rows;
    // Rank is assigned over the unfiltered visit order so duplicates keep
    // a stable identity regardless of which filter terms are active.
    std::unordered_map<std::string, int> rank_counter;
    auto add = [&]( const item & it, const std::string & where ) {
        item_row r = build_item_row( it, where );
        const std::string key = r.type_id + '|' + r.location;
        r.instance_rank = rank_counter[key]++;
        if( item_row_matches_filter( r, item_filter ) ) {
            rows.push_back( std::move( r ) );
        }
    };
    const item_source_ref src_ref =
        item_source_ref::parse( items_source ).value_or( item_source_ref{} );
    switch( src_ref.k ) {
        case item_source_ref::kind::tile_current:
            for( const item &it : here.i_at( apos ) ) {
                add( it, "tile" );
            }
            break;
        case item_source_ref::kind::npc:
            for( npc &n : g->all_npcs() ) {
                if( n.getID().get_value() == src_ref.npc_id ) {
                    n.visit_items( [&]( const item * it, item * parent ) {
                        const std::string loc = parent ? parent->tname( 1, false )
                                                : std::string( "self" );
                        add( *it, remove_color_tags( loc ) );
                        return VisitResponse::NEXT;
                    } );
                    break;
                }
            }
            break;
        case item_source_ref::kind::monster:
            collect_monster_items( here, src_ref, add );
            break;
        case item_source_ref::kind::avatar:
            you.visit_items( [&]( const item * it, item * parent ) {
                const std::string loc = parent ? parent->tname( 1, false )
                                        : std::string( "self" );
                add( *it, remove_color_tags( loc ) );
                return VisitResponse::NEXT;
            } );
            break;
    }
    return rows;
}

void export_item_rows( debug_console &host, const std::string &source_label,
                       const std::vector<item_row> &rows )
{
    const std::vector<export_column<item_row>> cols = {
        {
            "Name", "name", []( const item_row & r ) { return r.plain; },
            []( const item_row & r )
            {
                return "\"" + capture_json_escape( r.plain ) + "\"";
            }
        },
        {
            "Type", "type", []( const item_row & r ) { return "`" + r.type_id + "`"; },
            []( const item_row & r )
            {
                return "\"" + capture_json_escape( r.type_id ) + "\"";
            }
        },
        {
            "Cat", "cat", []( const item_row & r ) { return r.category; },
            []( const item_row & r )
            {
                return "\"" + capture_json_escape( r.category ) + "\"";
            }
        },
        {
            "Where", "where", []( const item_row & r ) { return r.location; },
            []( const item_row & r )
            {
                return "\"" + capture_json_escape( r.location ) + "\"";
            }
        },
        {
            "n", "n", []( const item_row & r ) { return std::to_string( r.count ); },
            []( const item_row & r )
            {
                return std::to_string( r.count );
            }
        },
        {
            "Chg", "charges",
            []( const item_row & r ) { return r.charges >= 0 ? std::to_string( r.charges ) : std::string( "-" ); },
            []( const item_row & r )
            {
                return std::to_string( r.charges );
            }
        },
        {
            "Dmg", "damage", []( const item_row & r ) { return std::to_string( r.damage ); },
            []( const item_row & r )
            {
                return std::to_string( r.damage );
            }
        },
        {
            "Wt(g)", "weight_g", []( const item_row & r ) { return std::to_string( r.weight_g ); },
            []( const item_row & r )
            {
                return std::to_string( r.weight_g );
            }
        },
        {
            "Vol(mL)", "volume_ml", []( const item_row & r ) { return std::to_string( r.volume_ml ); },
            []( const item_row & r )
            {
                return std::to_string( r.volume_ml );
            }
        },
        {
            "Material", "material", []( const item_row & r ) { return r.material; },
            []( const item_row & r )
            {
                return "\"" + capture_json_escape( r.material ) + "\"";
            }
        },
    };
    export_rows( host, "items", source_label, rows, cols );
}

bool draw_item_table_row( const item_row &r, int row_idx, int selected_row_idx )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID( row_idx );
    const bool sel = selected_row_idx == row_idx;
    const bool clicked = ImGui::Selectable( "##sel", sel,
                                            ImGuiSelectableFlags_SpanAllColumns |
                                            ImGuiSelectableFlags_AllowOverlap );
    if( ImGui::BeginPopupContextItem( "item_ctx" ) ) {
        if( ImGui::MenuItem( "Copy type id" ) ) {
            ImGui::SetClipboardText( r.type_id.c_str() );
        }
        if( ImGui::MenuItem( "Copy full name" ) ) {
            ImGui::SetClipboardText( r.plain.c_str() );
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    cataimgui::draw_colored_text( r.name, c_white );
    ImGui::PopID();
    ImGui::TableNextColumn();
    ImGui::TextDisabled( "%s", r.type_id.c_str() );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( r.category.c_str() );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( r.location.c_str() );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", r.count );
    ImGui::TableNextColumn();
    if( r.charges >= 0 ) {
        ImGui::Text( "%d", r.charges );
    } else {
        ImGui::TextDisabled( "-" );
    }
    ImGui::TableNextColumn();
    if( r.damage > 0 ) {
        ImGui::TextColored( ImVec4( 0.95f, 0.6f, 0.4f, 1.0f ), "%d", r.damage );
    } else {
        ImGui::TextDisabled( "0" );
    }
    ImGui::TableNextColumn();
    ImGui::Text( "%d", r.weight_g );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", r.volume_ml );
    ImGui::TableNextColumn();
    const bool by_charges = r.charges >= 0;
    const itype_id iid( r.type_id );
    add_monitor_button(
        ( "it_mon_" + r.type_id + "_" + std::to_string( row_idx ) ).c_str(),
        ( by_charges ? "item_chg:" : "item_cnt:" ) + r.type_id,
        by_charges ? snap::item_charges( iid ) : snap::item_count( iid ) );
    return clicked;
}

std::optional<int> draw_items_table( const std::vector<item_row> &rows,
                                     const std::string &items_source,
                                     const std::string &item_filter,
                                     int &selected_row_idx )
{
    const float details_h = ImGui::GetFrameHeightWithSpacing() * 8.0f;
    const float avail_y = ImGui::GetContentRegionAvail().y;
    const float table_h = avail_y - details_h - ImGui::GetStyle().ItemSpacing.y;

    if( !ImGui::BeginTable( "items_table", 10,
                            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                            ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                            ImGuiTableFlags_NoSavedSettings,
                            ImVec2( 0.0f, fit_table_height(
                                        static_cast<int>( rows.size() ),
                                        std::max( table_h, 120.0f ) ) ) ) ) {
        return std::nullopt;
    }
    const uint64_t key = lk_str( lk_str( lk_mix( 0u, rows.size() ),
                                         items_source ), item_filter );
    const std::vector<colspec<item_row>> specs = {
        {  "Name", colw::stretch },
        {  "Type", colw::fit, []( const item_row & r ) { return r.type_id; }, 0.0f, 1.0f, 0.25f },
        { "Cat", colw::fit, []( const item_row & r ) { return r.category; } },
        {  "Where", colw::fit, []( const item_row & r ) { return r.location; }, 0.0f, 1.0f, 0.25f },
        { "n", colw::fit, []( const item_row & r ) { return std::to_string( r.count ); } },
        {
            "Chg", colw::fit, []( const item_row & r )
            {
                return r.charges >= 0 ? std::to_string( r.charges ) : std::string( "-" );
            }
        },
        {
            "Dmg", colw::fit, []( const item_row & r )
            {
                return r.damage > 0 ? std::to_string( r.damage ) : std::string( "0" );
            }
        },
        { "Wt(g)", colw::fit, []( const item_row & r ) { return std::to_string( r.weight_g ); } },
        { "Vol(mL)", colw::fit, []( const item_row & r ) { return std::to_string( r.volume_ml ); } },
        {  "+M", colw::widget, {}, 40.0f },
    };
    setup_columns<item_row>( "items_table", key, specs, rows );
    ImGui::TableSetupScrollFreeze( 0, 1 );
    ImGui::TableHeadersRow();
    std::optional<int> picked_idx;
    ImGuiListClipper clipper;
    clipper.Begin( static_cast<int>( rows.size() ) );
    while( clipper.Step() ) {
        grow_columns<item_row>( "items_table", specs, rows, clipper.DisplayStart, clipper.DisplayEnd );
        for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
            if( draw_item_table_row( rows[i], i, selected_row_idx ) ) {
                selected_row_idx = i;
                picked_idx = i;
            }
        }
    }
    ImGui::EndTable();
    return picked_idx;
}

void draw_item_details_panel( const item_row &r )
{
    if( ImGui::BeginTable( "item_details", 2, ImGuiTableFlags_SizingStretchProp ) ) {
        ImGui::TableSetupColumn( "k", ImGuiTableColumnFlags_WidthFixed, 140.0f );
        ImGui::TableSetupColumn( "v" );
        kv_row( "name", r.plain );
        kv_row( "type", r.type_id );
        kv_row( "category", r.category );
        kv_row( "material", r.material );
        kv_row( "where", r.location );
        kv_row( "count", std::to_string( r.count ) );
        if( r.charges >= 0 ) {
            kv_row( "charges", std::to_string( r.charges ) );
        }
        kv_row( "damage", std::to_string( r.damage ) );
        kv_row( "weight (g)", std::to_string( r.weight_g ) );
        kv_row( "volume (mL)", std::to_string( r.volume_ml ) );
        if( !r.flags.empty() ) {
            std::string fl;
            for( size_t i = 0; i < r.flags.size(); i++ ) {
                if( i ) {
                    fl += ", ";
                }
                fl += r.flags[i];
            }
            kv_row( "flags", fl );
        }
        ImGui::EndTable();
    }
    if( ImGui::Button( "Copy type id##it" ) ) {
        ImGui::SetClipboardText( r.type_id.c_str() );
    }
    if( ImGui::IsItemHovered() ) {
        ImGui::SetTooltip( "%s", "Copy this item's itype_id to the clipboard" );
    }
}

} // namespace

const char *tab_items_view::label() const
{
    return "Items";
}

void tab_items_view::load_state( const JsonObject &nested )
{
    nested.read( "filter", item_filter );
    nested.read( "source", items_source );

    selected.reset();

    std::string sel_source;
    std::string sel_type;
    std::string sel_location;
    int sel_rank = 0;
    bool have_new = nested.read( "selected_source", sel_source );
    have_new = nested.read( "selected_type", sel_type ) || have_new;
    have_new = nested.read( "selected_location", sel_location ) || have_new;
    have_new = nested.read( "selected_rank", sel_rank ) || have_new;
    if( have_new && !sel_type.empty() ) {
        selected = item_pick{ sel_source, sel_type, sel_location, sel_rank };
    }
}

void tab_items_view::save_state( JsonOut &jo ) const
{
    jo.member( "filter", item_filter );
    jo.member( "source", items_source );
    if( selected.has_value() ) {
        jo.member( "selected_source", selected->source_key );
        jo.member( "selected_type", selected->type_id );
        jo.member( "selected_location", selected->location );
        jo.member( "selected_rank", selected->instance_rank );
    }
}

void tab_items_view::set_source( const std::string &source_key )
{
    items_source = source_key;
    selected.reset();
    reverted_from_source.reset();
}

void tab_items_view::draw_body( debug_console &host )
{
    avatar &you = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms apos = you.pos_bub( here );

    const std::vector<item_source_opt> sources = build_item_sources( here, apos );
    bool cleared_selection = false;
    const int cur_src_idx = resolve_item_source_index(
                                sources, items_source, cleared_selection, reverted_from_source );
    if( cleared_selection ) {
        selected.reset();
    }

    framed_section( "items_spawn", "Spawn", [&]() {
        host.debug_button( debug_menu_index::WISH );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::SPAWN_ITEM_GROUP );
    } );

    cleared_selection = false;
    draw_item_source_section( sources, cur_src_idx, items_source, item_filter,
                              cleared_selection, reverted_from_source );
    if( cleared_selection ) {
        selected.reset();
    }

    const std::vector<item_row> rows = collect_item_rows(
                                           you, here, apos, items_source, item_filter );
    export_item_rows( host, sources[cur_src_idx].label, rows );
    label_value( "Items", "%d", static_cast<int>( rows.size() ) );

    // Resolve the typed selection to a row index for this frame. Stays -1
    // when the pick exists but no matching row is currently visible (filtered
    // out or source switched); we keep `selected` so unfiltering recovers it.
    int selected_row_idx = -1;
    if( selected.has_value() && selected->source_key == items_source ) {
        for( int i = 0; i < static_cast<int>( rows.size() ); i++ ) {
            const item_row &r = rows[i];
            if( r.type_id == selected->type_id && r.location == selected->location
                && r.instance_rank == selected->instance_rank ) {
                selected_row_idx = i;
                break;
            }
        }
    }

    if( const std::optional<int> picked = draw_items_table(
            rows, items_source, item_filter, selected_row_idx );
        picked.has_value() ) {
        const item_row &pr = rows[*picked];
        selected = item_pick{ items_source, pr.type_id, pr.location, pr.instance_rank };
    }

    ImGui::SeparatorText( selected_row_idx < 0
                          ? _( "Select an item to inspect" )
                          : rows[selected_row_idx].plain.c_str() );
    if( selected_row_idx >= 0 ) {
        draw_item_details_panel( rows[selected_row_idx] );
    }
}

} // namespace debug_menu
