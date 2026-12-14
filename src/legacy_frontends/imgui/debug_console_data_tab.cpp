#include "legacy_frontends/imgui/debug_console.h"
#include "legacy_frontends/imgui/debug_console_widgets.h"

#include <algorithm>
#include <cstring>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_stdlib.h>

#include "domains/character/character_id.h"
#include "domains/creatures/creature.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_wakeup.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug_console_snap.h"
#include "domains/systems/debug_menu_types.h"
#include "domains/systems/json.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace debug_menu
{

namespace
{

using faction_pair = std::pair<faction_id, const faction *>;

// Colored relation int -> green/red/dim grey.
ImVec4 relation_color( int v )
{
    if( v > 0 ) {
        return ImVec4( 0.4f, 0.9f, 0.4f, 1.0f );
    }
    if( v < 0 ) {
        return ImVec4( 0.95f, 0.45f, 0.45f, 1.0f );
    }
    return ImVec4( 0.7f, 0.7f, 0.7f, 1.0f );
}

const char *timed_event_type_name( timed_event_type t )
{
    switch( t ) {
        case timed_event_type::NONE:
            return "none";
        case timed_event_type::HELP:
            return "help";
        case timed_event_type::WANTED:
            return "wanted";
        case timed_event_type::ROBOT_ATTACK:
            return "robot_attack";
        case timed_event_type::SPAWN_WYRMS:
            return "spawn_wyrms";
        case timed_event_type::AMIGARA:
            return "amigara";
        case timed_event_type::AMIGARA_WHISPERS:
            return "amigara_whispers";
        case timed_event_type::ROOTS_DIE:
            return "roots_die";
        case timed_event_type::TEMPLE_OPEN:
            return "temple_open";
        case timed_event_type::TEMPLE_FLOOD:
            return "temple_flood";
        case timed_event_type::TEMPLE_SPAWN:
            return "temple_spawn";
        case timed_event_type::DIM:
            return "dim";
        case timed_event_type::ARTIFACT_LIGHT:
            return "artifact_light";
        case timed_event_type::DSA_ALRP_SUMMON:
            return "dsa_alrp_summon";
        case timed_event_type::CUSTOM_LIGHT_LEVEL:
            return "custom_light";
        case timed_event_type::TRANSFORM_RADIUS:
            return "transform_radius";
        case timed_event_type::UPDATE_MAPGEN:
            return "update_mapgen";
        case timed_event_type::REVERT_SUBMAP:
            return "revert_submap";
        case timed_event_type::OVERRIDE_PLACE:
            return "override_place";
        case timed_event_type::EXPLOSION:
            return "explosion";
        case timed_event_type::NUM_TIMED_EVENT_TYPES:
            break;
    }
    return "?";
}

int compare_timed_events( const timed_event *a, const timed_event *b, int col_idx )
{
    switch( col_idx ) {
        case 0:
            return a->when < b->when ? -1 : ( b->when < a->when ? 1 : 0 );
        case 1:
            return std::strcmp( timed_event_type_name( a->type ),
                                timed_event_type_name( b->type ) );
        case 2:
            return a->key.compare( b->key );
        case 3:
            return a->strength - b->strength;
        case 4:
            return a->faction_id - b->faction_id;
        default:
            return 0;
    }
}

void sort_timed_event_rows( std::vector<const timed_event *> &rows )
{
    ImGuiTableSortSpecs *sort_specs = ImGui::TableGetSortSpecs();
    if( sort_specs == nullptr || sort_specs->SpecsCount <= 0 ) {
        return;
    }
    std::sort( rows.begin(), rows.end(),
               [&]( const timed_event * a, const timed_event * b ) {
        for( int i = 0; i < sort_specs->SpecsCount; i++ ) {
            const ImGuiTableColumnSortSpecs &s = sort_specs->Specs[i];
            const int cmp = compare_timed_events( a, b, s.ColumnIndex );
            if( cmp != 0 ) {
                return s.SortDirection == ImGuiSortDirection_Ascending ? cmp < 0 : cmp > 0;
            }
        }
        return false;
    } );
}

void draw_timed_event_row( int row_id, const timed_event &te )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID( row_id );
    const std::string when_text = to_string( te.when );
    if( ImGui::Selectable( when_text.c_str(), false,
                           ImGuiSelectableFlags_SpanAllColumns |
                           ImGuiSelectableFlags_AllowOverlap ) ) {
        ImGui::SetClipboardText( te.key.c_str() );
    }
    if( ImGui::BeginPopupContextItem( "te_ctx" ) ) {
        if( ImGui::MenuItem( "Copy key" ) ) {
            ImGui::SetClipboardText( te.key.c_str() );
        }
        if( ImGui::MenuItem( "Copy summary" ) ) {
            ImGui::SetClipboardText( string_format(
                                         "when=%s type=%s key=%s strength=%d faction=%d",
                                         to_string( te.when ),
                                         timed_event_type_name( te.type ),
                                         te.key, te.strength, te.faction_id ).c_str() );
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( timed_event_type_name( te.type ) );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( te.key.c_str() );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", te.strength );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", te.faction_id );
}

const char *wakeup_kind_name( item_wakeup_kind k )
{
    switch( k ) {
        case item_wakeup_kind::alarm:
            return "alarm";
        case item_wakeup_kind::env_check:
            return "env_check";
        case item_wakeup_kind::ready_check:
            return "ready_check";
        case item_wakeup_kind::fail_check:
            return "fail_check";
        case item_wakeup_kind::last:
            break;
    }
    return "?";
}

std::string wakeup_hint_text( const item_locator_hint &h )
{
    switch( h.where ) {
        case item_locator_hint::place::map:
            if( const auto *p = std::get_if<tripoint_abs_ms>( &h.location ) ) {
                return string_format( "map@%s", p->to_string() );
            }
            return "map@?";
        case item_locator_hint::place::vehicle:
            if( const auto *v = std::get_if<vehicle_hint>( &h.location ) ) {
                return string_format( "veh@%s p%d", v->cargo_square.to_string(),
                                      v->part_index );
            }
            return "veh@?";
        case item_locator_hint::place::character:
            if( const auto *c = std::get_if<character_id>( &h.location ) ) {
                return string_format( "char#%d", c->get_value() );
            }
            return "char#?";
        case item_locator_hint::place::unknown:
            break;
    }
    return "?";
}

void draw_item_wakeup_toolbar( std::string &filter, int &kind_filter )
{
    ImGui::SetNextItemWidth( 110.0f );
    static const char *const kind_choices[] = {
        "all", "alarm", "env_check", "ready_check", "fail_check"
    };
    const char *cur_kind = kind_filter < 0 ? "all" : kind_choices[kind_filter + 1];
    if( ImGui::BeginCombo( "Kind##iw", cur_kind ) ) {
        if( ImGui::Selectable( "all", kind_filter < 0 ) ) {
            kind_filter = -1;
        }
        for( int i = 0; i < static_cast<int>( item_wakeup_kind::last ); i++ ) {
            if( ImGui::Selectable( kind_choices[i + 1], kind_filter == i ) ) {
                kind_filter = i;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth( 200.0f );
    ImGui::InputTextWithHint( "##iw_filter", "Filter (uid or hint)", &filter );
    ImGui::SameLine();
    add_monitor_button( "iw_count_mon", "world:item_wakeup_count",
                        snap::world_item_wakeup_count() );
}

void draw_item_wakeup_row( int row_idx, const scheduled_wakeup_info &w )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID( row_idx );
    const std::string when_text = to_string( w.when );
    if( ImGui::Selectable( when_text.c_str(), false,
                           ImGuiSelectableFlags_SpanAllColumns |
                           ImGuiSelectableFlags_AllowOverlap ) ) {
        ImGui::SetClipboardText( std::to_string( w.uid ).c_str() );
    }
    if( ImGui::BeginPopupContextItem( "iw_ctx" ) ) {
        if( ImGui::MenuItem( "Copy UID" ) ) {
            ImGui::SetClipboardText( std::to_string( w.uid ).c_str() );
        }
        if( ImGui::MenuItem( "Copy where" ) ) {
            ImGui::SetClipboardText( wakeup_hint_text( w.hint ).c_str() );
        }
        ImGui::Separator();
        if( ImGui::MenuItem( "Cancel wakeup" ) ) {
            get_item_wakeups().cancel( w.uid, w.kind );
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( to_string( w.when - calendar::turn ).c_str() );
    ImGui::TableNextColumn();
    ImGui::Text( "%lld", static_cast<long long>( w.uid ) );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( wakeup_kind_name( w.kind ) );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( wakeup_hint_text( w.hint ).c_str() );
}

int compare_faction_rows( const faction_pair &a, const faction_pair &b, int col_idx )
{
    switch( col_idx ) {
        case 0:
            return a.first.str().compare( b.first.str() );
        case 1:
            return a.second->get_name().compare( b.second->get_name() );
        case 2:
            return a.second->likes_u - b.second->likes_u;
        case 3:
            return a.second->respects_u - b.second->respects_u;
        case 4:
            return a.second->trusts_u - b.second->trusts_u;
        case 5:
            return a.second->size - b.second->size;
        default:
            return 0;
    }
}

void sort_faction_rows( std::vector<faction_pair> &rows )
{
    ImGuiTableSortSpecs *sort_specs = ImGui::TableGetSortSpecs();
    if( sort_specs == nullptr || sort_specs->SpecsCount <= 0 ) {
        return;
    }
    std::sort( rows.begin(), rows.end(),
               [&]( const faction_pair & a, const faction_pair & b ) {
        for( int i = 0; i < sort_specs->SpecsCount; i++ ) {
            const ImGuiTableColumnSortSpecs &s = sort_specs->Specs[i];
            const int cmp = compare_faction_rows( a, b, s.ColumnIndex );
            if( cmp != 0 ) {
                return s.SortDirection == ImGuiSortDirection_Ascending ? cmp < 0 : cmp > 0;
            }
        }
        return a.first.str().compare( b.first.str() ) < 0;
    } );
}

void draw_faction_row( int row_id, const faction_id &fid, const faction &fac,
                       faction_id &edit_fid, int &edit_likes,
                       int &edit_respects, int &edit_trusts )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID( row_id );
    if( ImGui::Selectable( fid.str().c_str(), false,
                           ImGuiSelectableFlags_SpanAllColumns |
                           ImGuiSelectableFlags_AllowOverlap ) ) {
        ImGui::SetClipboardText( fid.str().c_str() );
    }
    if( ImGui::BeginPopupContextItem( "fac_ctx" ) ) {
        if( ImGui::MenuItem( "Copy id" ) ) {
            ImGui::SetClipboardText( fid.str().c_str() );
        }
        if( ImGui::MenuItem( "Copy name" ) ) {
            ImGui::SetClipboardText( fac.get_name().c_str() );
        }
        ImGui::Separator();
        if( ImGui::MenuItem( "Edit relations" ) ) {
            edit_fid = fid;
            edit_likes = fac.likes_u;
            edit_respects = fac.respects_u;
            edit_trusts = fac.trusts_u;
            ImGui::OpenPopup( "fac_edit_popup" );
        }
        if( ImGui::MenuItem( "Reset relations to 0" ) ) {
            if( faction *f = g->sim_world().faction_manager_ptr->get( fid, false ) ) {
                f->likes_u = 0;
                f->respects_u = 0;
                f->trusts_u = 0;
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( fac.get_name(), c_white );
    ImGui::TableNextColumn();
    ImGui::TextColored( relation_color( fac.likes_u ), "%d", fac.likes_u );
    ImGui::TableNextColumn();
    ImGui::TextColored( relation_color( fac.respects_u ), "%d", fac.respects_u );
    ImGui::TableNextColumn();
    ImGui::TextColored( relation_color( fac.trusts_u ), "%d", fac.trusts_u );
    ImGui::TableNextColumn();
    ImGui::Text( "%d", fac.size );
    ImGui::TableNextColumn();
    ImGui::TextUnformatted( fac.food_supply_text().c_str() );
    ImGui::TableNextColumn();
    add_monitor_button(
        ( "fac_mon_" + fid.str() ).c_str(),
        "faction:" + fid.str(),
        snap::faction_stats( fid ) );
}

void draw_faction_edit_popup( faction_id &edit_fid, int &edit_likes,
                              int &edit_respects, int &edit_trusts )
{
    if( edit_fid.is_empty() ) {
        return;
    }
    ImGui::SetNextWindowSize( ImVec2( 320.0f, 0.0f ) );
    if( !ImGui::BeginPopupModal( "fac_edit_popup", nullptr,
                                 ImGuiWindowFlags_AlwaysAutoResize ) ) {
        return;
    }
    ImGui::TextDisabled( "%s", edit_fid.str().c_str() );
    ImGui::SetNextItemWidth( 220.0f );
    ImGui::InputInt( "Likes##fac_edit", &edit_likes );
    ImGui::SetNextItemWidth( 220.0f );
    ImGui::InputInt( "Respect##fac_edit", &edit_respects );
    ImGui::SetNextItemWidth( 220.0f );
    ImGui::InputInt( "Trust##fac_edit", &edit_trusts );
    if( ImGui::Button( "Save##fac_edit" ) ) {
        if( faction *f = g->sim_world().faction_manager_ptr->get( edit_fid, false ) ) {
            f->likes_u = edit_likes;
            f->respects_u = edit_respects;
            f->trusts_u = edit_trusts;
        }
        edit_fid = faction_id::NULL_ID();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if( ImGui::Button( "Cancel##fac_edit" ) ) {
        edit_fid = faction_id::NULL_ID();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace

const char *tab_data_view::label() const
{
    return "Data";
}

void tab_data_view::load_state( const JsonObject &nested )
{
    nested.read( "var_filter", var_browser.filter );
}

void tab_data_view::save_state( JsonOut &jo ) const
{
    jo.member( "var_filter", var_browser.filter );
}

void tab_data_view::draw_body( debug_console &host )
{
    framed_section( "data_edit", "Edit & inspect", [&]() {
        host.debug_button( debug_menu_index::EDIT_GLOBAL_VARS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::ACTIVATE_EOC );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::EDIT_FACTION );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TALK_TOPIC );
        ImGui::SameLine();
        host.debug_button_with_label( "Mut categories", debug_menu_index::SHOW_MUT_CAT );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::PRINT_NPC_MAGIC );
    } );

    framed_section( "data_tests", "Tests & benchmarks", [&]() {
        host.debug_button( debug_menu_index::TEST_IT_GROUP );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TRAIT_GROUP );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TEST_MAP_EXTRA_DISTRIBUTION );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::BENCHMARK );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::TEST_WEATHER );
    } );

    framed_section( "data_export", "Export & print", [&]() {
        host.debug_button( debug_menu_index::WRITE_GLOBAL_EOCS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::WRITE_GLOBAL_VARS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::WRITE_TIMED_EVENTS );
        ImGui::SameLine();
        host.debug_button( debug_menu_index::WRITE_CITY_LIST );
        ImGui::SameLine();
        host.debug_button_with_label( "Effect list", debug_menu_index::GENERATE_EFFECT_LIST );
        ImGui::SameLine();
        host.debug_button_with_label( "Faction info", debug_menu_index::PRINT_FACTION_INFO );
    } );

    draw_game_state_panel();
    draw_var_browser( host );
    draw_faction_browser();
    draw_timed_events_table();
    draw_item_wakeups_table();
}

void tab_data_view::draw_game_state_panel()
{
    if( !ImGui::CollapsingHeader( "Game state", ImGuiTreeNodeFlags_DefaultOpen ) ) {
        return;
    }

    const avatar &player_character = get_avatar();
    const map &here = get_map();

    label_value( "Turn", "%d",
                 to_turns<int>( calendar::turn - calendar::turn_zero ) );
    ImGui::SameLine( 0, 20.0f );
    label_value( "Position", "%s",
                 player_character.pos_bub( here ).to_string().c_str() );
    ImGui::SameLine( 0, 20.0f );
    label_value( "Submap", "%s",
                 here.get_abs_sub().to_string().c_str() );
    ImGui::SameLine();
    add_monitor_button( "gs_pos_mon", "avatar:pos", snap::avatar_pos() );

    {
        std::unordered_map<std::string, int> creature_counts;
        for( const Creature &critter : g->all_creatures() ) {
            creature_counts[critter.get_name()]++;
        }
        std::vector<std::pair<std::string, int>> sorted_creatures( creature_counts.begin(),
                creature_counts.end() );
        std::sort( sorted_creatures.begin(), sorted_creatures.end(),
                   []( const std::pair<std::string, int> &a, const std::pair<std::string, int> &b ) {
            return a.second > b.second;
        } );
        ImGui::Text( "%s", string_format( "Creatures: %d total",
                                          g->num_creatures() ).c_str() );
        ImGui::SameLine();
        add_monitor_button( "gs_creatures_mon", "world:creature_count",
                            snap::world_creature_count() );
        if( !sorted_creatures.empty() && ImGui::TreeNode( "Breakdown" ) ) {
            for( const auto &[name, count] : sorted_creatures ) {
                ImGui::Text( "  %d x %s", count, name.c_str() );
            }
            ImGui::TreePop();
        }
    }

    {
        int npc_count = 0;
        std::vector<std::pair<std::string, std::string>> npc_info;
        for( const npc &guy : g->all_npcs() ) {
            npc_info.emplace_back( guy.get_name(),
                                   guy.pos_bub( here ).to_string() );
            npc_count++;
        }
        ImGui::Text( "%s", string_format( "NPCs: %d", npc_count ).c_str() );
        ImGui::SameLine();
        add_monitor_button( "gs_npcs_mon", "world:npc_count",
                            snap::world_npc_count() );
        if( npc_count > 0 && ImGui::TreeNode(
                string_format( "Roster##npcs_tree" ).c_str() ) ) {
            for( const auto &[name, pos] : npc_info ) {
                ImGui::Text( "  %s @ %s", name.c_str(), pos.c_str() );
            }
            ImGui::TreePop();
        }
    }
}

void tab_data_view::draw_timed_events_table()
{
    const std::list<timed_event> &events = get_timed_events().get_all();
    const std::string header = string_format( "Timed Events (%d)##timed_events_header",
        static_cast<int>( events.size() ) );
    if( !ImGui::CollapsingHeader( header.c_str() ) ) {
        return;
    }

    ImGui::SetNextItemWidth( 200.0f );
    ImGui::InputTextWithHint( "##te_filter", "Filter (key or type)",
                              &timed_events.filter );
    ImGui::SameLine();
    add_monitor_button( "te_count_mon", "world:timed_event_count",
                        snap::world_timed_event_count() );

    if( events.empty() ) {
        ImGui::TextUnformatted( "No timed events." );
        return;
    }

    std::vector<const timed_event *> rows;
    rows.reserve( events.size() );
    for( const timed_event &te : events ) {
        if( !timed_events.filter.empty() ) {
            const std::string tn = timed_event_type_name( te.type );
            if( te.key.find( timed_events.filter ) == std::string::npos &&
                tn.find( timed_events.filter ) == std::string::npos ) {
                continue;
            }
        }
        rows.push_back( &te );
    }

    if( ImGui::BeginTable( "timed_events", 5,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                           ImGuiTableFlags_NoSavedSettings |
                           ImGuiTableFlags_Sortable,
                           ImVec2( 0.0f, fit_table_height(
                                       static_cast<int>( rows.size() ), 240.0f ) ) ) ) {
        const uint64_t key = lk_str( lk_mix( 0u, rows.size() ), timed_events.filter );
        const std::vector<colspec<const timed_event *>> specs = {
            { "When", colw::fit, []( const timed_event *const & te ) { return to_string( te->when ); }, 0.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_DefaultSort },
            { "Type", colw::fit, []( const timed_event *const & te ) { return std::string( timed_event_type_name( te->type ) ); } },
            { "Key", colw::stretch },
            { "Strength", colw::fit, []( const timed_event *const & te ) { return std::to_string( te->strength ); } },
            { "Faction", colw::fit, []( const timed_event *const & te ) { return std::to_string( te->faction_id ); } },
        };
        setup_columns<const timed_event *>( "timed_events", key, specs, rows, true );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        sort_timed_event_rows( rows );
        grow_columns<const timed_event *>( "timed_events", specs, rows, 0,
                                           static_cast<int>( rows.size() ), true );
        int row_id = 0;
        for( const timed_event *te : rows ) {
            draw_timed_event_row( row_id++, *te );
        }
        ImGui::EndTable();
    }
}

void tab_data_view::draw_item_wakeups_table()
{
    const std::vector<scheduled_wakeup_info> rows = get_item_wakeups().dump();
    const std::string header = string_format(
                                   "Item wakeups (%d)##item_wakeups_header",
                                   static_cast<int>( rows.size() ) );
    if( !ImGui::CollapsingHeader( header.c_str() ) ) {
        return;
    }

    draw_item_wakeup_toolbar( item_wakeups.filter, item_wakeups.kind_filter );

    if( rows.empty() ) {
        ImGui::TextUnformatted( "No scheduled item wakeups." );
        const item_wakeup_manager::stats s0 = get_item_wakeups().wakeup_stats();
        ImGui::TextDisabled( "pending=%d  stale=%d  dup=%d  dropped=%d",
                             s0.total_pending, s0.stale_resolution,
                             s0.duplicate_event, s0.dropped_on_load );
        return;
    }

    std::vector<const scheduled_wakeup_info *> filtered;
    filtered.reserve( rows.size() );
    for( const scheduled_wakeup_info &w : rows ) {
        if( item_wakeups.kind_filter >= 0
            && static_cast<int>( w.kind ) != item_wakeups.kind_filter ) {
            continue;
        }
        if( !item_wakeups.filter.empty() ) {
            const std::string uid_str = std::to_string( w.uid );
            const std::string where = wakeup_hint_text( w.hint );
            if( uid_str.find( item_wakeups.filter ) == std::string::npos &&
                where.find( item_wakeups.filter ) == std::string::npos ) {
                continue;
            }
        }
        filtered.push_back( &w );
    }

    if( ImGui::BeginTable( "item_wakeups", 5,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                           ImGuiTableFlags_NoSavedSettings,
                           ImVec2( 0.0f, fit_table_height(
                                       static_cast<int>( filtered.size() ), 240.0f ) ) ) ) {
        const uint64_t key = lk_mix( lk_str( lk_mix( 0u, filtered.size() ),
                                             item_wakeups.filter ),
                                     static_cast<uint64_t>( item_wakeups.kind_filter ) );
        const std::vector<colspec<const scheduled_wakeup_info *>> specs = {
            { "When", colw::fit, []( const scheduled_wakeup_info *const & w ) { return to_string( w->when ); } },
            { "In", colw::fit, []( const scheduled_wakeup_info *const & w ) { return to_string( w->when - calendar::turn ); } },
            { "UID", colw::fit, []( const scheduled_wakeup_info *const & w ) { return std::to_string( w->uid ); } },
            { "Kind", colw::fit, []( const scheduled_wakeup_info *const & w ) { return std::string( wakeup_kind_name( w->kind ) ); } },
            { "Where", colw::stretch },
        };
        setup_columns<const scheduled_wakeup_info *>( "item_wakeups", key, specs, filtered );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin( static_cast<int>( filtered.size() ) );
        while( clipper.Step() ) {
            grow_columns<const scheduled_wakeup_info *>( "item_wakeups", specs, filtered,
                    clipper.DisplayStart, clipper.DisplayEnd );
            for( int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++ ) {
                draw_item_wakeup_row( i, *filtered[i] );
            }
        }
        ImGui::EndTable();
    }

    const item_wakeup_manager::stats s = get_item_wakeups().wakeup_stats();
    ImGui::TextDisabled( "pending=%d  stale=%d  dup=%d  dropped=%d",
                         s.total_pending, s.stale_resolution,
                         s.duplicate_event, s.dropped_on_load );
}

void tab_data_view::draw_faction_browser()
{
    const auto &factions = g->sim_world().faction_manager_ptr->all();
    const std::string header = string_format( "Factions (%d##factions_header)",
        static_cast<int>( factions.size() ) );
    if( !ImGui::CollapsingHeader( header.c_str() ) ) {
        return;
    }

    ImGui::SetNextItemWidth( 200.0f );
    ImGui::InputTextWithHint( "##fac_filter", "Filter (id or name)",
                              &faction_browser.filter );
    ImGui::SameLine();
    ImGui::TextDisabled( "%s", "Right-click row to copy or edit relations" );

    std::vector<faction_pair> rows;
    rows.reserve( factions.size() );
    for( const auto &[fid, fac] : factions ) {
        if( !faction_browser.filter.empty() ) {
            const std::string nm = fac.get_name();
            if( fid.str().find( faction_browser.filter ) == std::string::npos &&
                nm.find( faction_browser.filter ) == std::string::npos ) {
                continue;
            }
        }
        rows.emplace_back( fid, &fac );
    }

    if( ImGui::BeginTable( "factions", 8,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit |
                           ImGuiTableFlags_NoSavedSettings |
                           ImGuiTableFlags_Sortable,
                           ImVec2( 0.0f, fit_table_height(
                                       static_cast<int>( rows.size() ), 240.0f ) ) ) ) {
        const uint64_t key = lk_str( lk_mix( 0u, rows.size() ), faction_browser.filter );
        const std::vector<colspec<faction_pair>> specs = {
            { "ID", colw::fit, []( const faction_pair & r ) { return r.first.str(); }, 0.0f, 1.0f, 0.25f, ImGuiTableColumnFlags_DefaultSort },
            { "Name", colw::stretch },
            { "Likes", colw::fit, []( const faction_pair & r ) { return std::to_string( r.second->likes_u ); } },
            { "Respect", colw::fit, []( const faction_pair & r ) { return std::to_string( r.second->respects_u ); } },
            { "Trust", colw::fit, []( const faction_pair & r ) { return std::to_string( r.second->trusts_u ); } },
            { "Size", colw::fit, []( const faction_pair & r ) { return std::to_string( r.second->size ); } },
            { "Food", colw::fit, []( const faction_pair & r ) { return r.second->food_supply_text(); }, 0.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_NoSort },
            { "+M", colw::widget, {}, 40.0f, 1.0f, 0.0f, ImGuiTableColumnFlags_NoSort },
        };
        setup_columns<faction_pair>( "factions", key, specs, rows, true );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();
        sort_faction_rows( rows );
        grow_columns<faction_pair>( "factions", specs, rows, 0,
                                    static_cast<int>( rows.size() ), true );
        int row_id = 0;
        for( const auto &[fid, fac_ptr] : rows ) {
            draw_faction_row( row_id++, fid, *fac_ptr,
                              faction_browser.edit_fid, faction_browser.edit_likes,
                              faction_browser.edit_respects, faction_browser.edit_trusts );
        }
        ImGui::EndTable();
    }

    draw_faction_edit_popup( faction_browser.edit_fid, faction_browser.edit_likes,
                             faction_browser.edit_respects, faction_browser.edit_trusts );
}

} // namespace debug_menu
