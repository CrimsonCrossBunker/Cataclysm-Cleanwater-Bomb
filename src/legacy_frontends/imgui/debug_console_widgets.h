#pragma once
#ifndef CATA_SRC_DEBUG_CONSOLE_WIDGETS_H
#define CATA_SRC_DEBUG_CONSOLE_WIDGETS_H

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui/imgui.h>

#include "domains/systems/debug_menu_types.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/imgui/debug_console.h"

class JsonObject;
class JsonOut;
class input_context;

namespace debug_menu
{

struct debug_action_entry;

// Dimmed-label + plain-value row inside an already-open 2-column table.
// Caller is responsible for ImGui::BeginTable / EndTable around batches of
// calls; this routine only advances the row and writes the two cells.
void kv_row( const char *k, const std::string &v );

// Opens a 2-column key/value panel: a 160-px-wide dimmed label column and
// a stretching value column. Body runs only when BeginTable succeeded;
// EndTable is paired automatically.
void kv_panel( const char *id, const std::function<void()> &body );

// Per-column sizing policy for the managed (clipped) tables. Widths are
// measured by us, not by ImGui, so a row clipper can never starve the
// measurement and column widths stay stable frame to frame.
enum class colw { fit, widget, stretch };

template<typename Row>
struct colspec {
    const char *header;
    colw policy = colw::fit;
    // fit: produces the display string measured per row.
    std::function<std::string( const Row & )> text = {};
    float px = 0.0f;          // widget: width; fit: minimum floor
    float weight = 1.0f;      // stretch: weight
    float max_frac = 0.0f;    // fit: cap as fraction of table width (0 = none)
    ImGuiTableColumnFlags flags = 0;
};

struct colw_cache {
    uint64_t key = 0;
    bool valid = false;
    std::vector<float> widths;   // natural (uncapped, unfloored) measured widths
};

colw_cache &get_colw_cache( const char *cache_id );
colw_cache *find_colw_cache( const char *cache_id );

// Natural width of one fit column over rows [first,last): header (plus a sort
// arrow allowance for sortable, non-NoSort columns) and the widest cell, padded.
template<typename Row>
float measure_fit( const colspec<Row> &s, const std::vector<Row> &rows,
                   size_t first, size_t last, bool sortable )
{
    float w = ImGui::CalcTextSize( s.header ).x;
    if( sortable && !( s.flags & ImGuiTableColumnFlags_NoSort ) ) {
        w += ImGui::GetFontSize();
    }
    if( s.text ) {
        for( size_t r = first; r < last; r++ ) {
            w = std::max( w, ImGui::CalcTextSize( s.text( rows[r] ).c_str() ).x );
        }
    }
    return w + ImGui::GetStyle().CellPadding.x * 2.0f + 6.0f;
}

// Emit TableSetupColumn for every column with an explicit width. fit columns
// cache a natural width measured against `key` (recomputed only when the
// row-set key changes, so widths do not drift or jitter on scroll), then
// grow_columns sticky-grows it for visible values. The px floor and max_frac
// cap are applied here each frame so a window resize re-caps without a rebuild.
// All managed columns are NoResize so the width passed each frame is honored
// (ImGui treats init width as init-only for resizable columns). Call right
// after BeginTable, before headers and rows.
template<typename Row>
void setup_columns( const char *cache_id, uint64_t key,
                    const std::vector<colspec<Row>> &specs,
                    const std::vector<Row> &rows, bool sortable = false )
{
    colw_cache &c = get_colw_cache( cache_id );
    if( !c.valid || c.key != key ) {
        c.widths.assign( specs.size(), 0.0f );
        // Bounded initial measure; rows past the cap are picked up by
        // grow_columns once scrolled into view.
        const size_t n = std::min<size_t>( rows.size(), 4096 );
        for( size_t i = 0; i < specs.size(); i++ ) {
            if( specs[i].policy == colw::fit ) {
                c.widths[i] = measure_fit( specs[i], rows, 0, n, sortable );
            }
        }
        c.key = key;
        c.valid = true;
    }
    const float avail = ImGui::GetContentRegionAvail().x;
    for( size_t i = 0; i < specs.size(); i++ ) {
        const colspec<Row> &s = specs[i];
        const ImGuiTableColumnFlags extra = ImGuiTableColumnFlags_NoResize | s.flags;
        if( s.policy == colw::stretch ) {
            ImGui::TableSetupColumn( s.header,
                                     ImGuiTableColumnFlags_WidthStretch | extra, s.weight );
            continue;
        }
        float w = s.policy == colw::widget ? s.px : std::max( c.widths[i], s.px );
        if( s.policy == colw::fit && s.max_frac > 0.0f && avail > 0.0f ) {
            w = std::min( w, s.max_frac * avail );
        }
        ImGui::TableSetupColumn( s.header, ImGuiTableColumnFlags_WidthFixed | extra, w );
    }
}

// Sticky-grow visible fit columns. Call inside the clipper loop with the
// visible [first,last) range; cached widths only grow and apply next frame.
template<typename Row>
void grow_columns( const char *cache_id, const std::vector<colspec<Row>> &specs,
                   const std::vector<Row> &rows, int first, int last, bool sortable = false )
{
    colw_cache *c = find_colw_cache( cache_id );
    if( c == nullptr || !c->valid ) {
        return;
    }
    const size_t lo = static_cast<size_t>( std::max( 0, first ) );
    const size_t hi = std::min<size_t>( static_cast<size_t>( std::max( 0, last ) ), rows.size() );
    for( size_t i = 0; i < specs.size() && i < c->widths.size(); i++ ) {
        if( specs[i].policy == colw::fit && specs[i].text ) {
            c->widths[i] = std::max( c->widths[i], measure_fit( specs[i], rows, lo, hi, sortable ) );
        }
    }
}

// Cheap combiner for building a table layout key from row-set identity.
uint64_t lk_mix( uint64_t h, uint64_t v );
uint64_t lk_str( uint64_t h, const std::string &s );

// Show `full` as a hover tooltip when it is too wide for `cell_w` (the column
// content width, captured right after TableNextColumn). Call immediately after
// submitting the cell's text widget so IsItemHovered refers to it.
void clip_tooltip( const std::string &full, float cell_w );

// Column spec for export_rows. `header` is the markdown column heading;
// `json_key` is the matching JSON property name (kept independent so the
// JSON schema stays stable when display headers are tweaked). Each row
// produces one markdown cell and one already-encoded JSON value (callers
// supply quoted strings and bare numbers themselves).
template<typename Row>
struct export_column {
    const char *header;
    const char *json_key;
    std::function<std::string( const Row & )> md_cell;
    std::function<std::string( const Row & )> json_value;
};

// Drives an export_bar with a uniform markdown table + json array built
// from `rows` and `cols`. `name` is the export_bar label; `md_title` is
// the H2 line in the markdown body (pass the same string when no extra
// caption is needed). Builders run only on Copy click.
template<typename Row>
void export_rows( debug_console &host, const char *name,
                  const std::string &md_title,
                  const std::vector<Row> &rows,
                  const std::vector<export_column<Row>> &cols )
{
    host.export_bar( name,
                     [&rows, &cols, &md_title]() {
        std::string md = string_format( "## %s (%d)\n\n", md_title.c_str(),
                                        static_cast<int>( rows.size() ) );
        md += "|";
        for( const export_column<Row> &c : cols ) {
            md += " ";
            md += c.header;
            md += " |";
        }
        md += "\n|";
        for( std::size_t i = 0; i < cols.size(); i++ ) {
            md += "---|";
        }
        md += "\n";
        for( const Row &r : rows ) {
            md += "|";
            for( const export_column<Row> &c : cols ) {
                md += " ";
                md += c.md_cell( r );
                md += " |";
            }
            md += "\n";
        }
        return md;
    },
                     [&rows, &cols]() {
        std::string s = "[";
        bool first_row = true;
        for( const Row &r : rows ) {
            if( !first_row ) {
                s += ",";
            }
            first_row = false;
            s += "{";
            bool first_col = true;
            for( const export_column<Row> &c : cols ) {
                if( !first_col ) {
                    s += ",";
                }
                first_col = false;
                s += "\"";
                s += c.json_key;
                s += "\":";
                s += c.json_value( r );
            }
            s += "}";
        }
        s += "]";
        return s;
    } );
}

// Typed selection keys for the creatures + items tabs. Encoded as
// "npc:<id>" or "mon:<type>[@<pos>]"; to_string() and parse() round-trip
// the on-disk format byte-for-byte. For monsters, an absent "@pos"
// matches the first monster of the given type.
struct creature_ref {
    enum class kind { npc, monster };

    kind k = kind::npc;
    int npc_id = 0;                          // when k == npc
    std::string mon_type;                    // when k == monster
    std::optional<std::string> mon_pos_str;  // when k == monster; nullopt = wildcard

    std::string to_string() const;
    static std::optional<creature_ref> parse( std::string_view s );
};

struct item_source_ref {
    enum class kind { avatar, tile_current, npc, monster };

    kind k = kind::avatar;
    int npc_id = 0;
    std::string mon_type;
    std::optional<std::string> mon_pos_str;

    std::string to_string() const;
    static std::optional<item_source_ref> parse( std::string_view s );
};

// Returns the stable tab id string owning `cat` from tab_registry().
std::string_view tab_id_for_category( const char *cat );

// Step / play / fast-forward state machine. Owns the footer UI and the
// per-frame turn-drain logic; host calls tick() once per outer-loop frame
// and draw_footer() once per ImGui frame.
class step_controller
{
    public:
        enum class outcome { idle, busy, quit };

        outcome tick( input_context &ctxt );
        void request_step();
        void draw_footer();
        void load( const JsonObject &jo );
        void save( JsonOut &jo ) const;

    private:
        int pending_steps = 0;
        bool playing = false;
        int speed_idx = 2;
        std::chrono::steady_clock::time_point last_step_at;
        bool ff_stop_on_dbg_msg = false;
        bool ff_stop_on_dmg = true;
        int ff_hp_baseline = 0;
};

// Fuzzy-search omnibox state. Owns the input/cache plus the post-select
// highlight pulse fed back to debug_button / highlight_checkbox.
class omnibox_state
{
    public:
        void draw( debug_console &host );
        void request_focus();
        bool is_highlight( debug_menu_index action ) const;
        bool take_focus( debug_menu_index action );
        void load( const JsonObject &jo );
        void save( JsonOut &jo ) const;

    private:
        void select_hit( debug_console &host, const debug_action_entry &e );

        std::string query;
        // '/' poll sets; draw consumes via SetKeyboardFocusHere.
        bool focus_request = false;

        // Query-result cache.
        std::string cached_query;
        std::vector<std::pair<int, const debug_action_entry *>> cached_hits;
        bool activate_on_select = true;
        debug_menu_index highlight_action = debug_menu_index::last;
        int highlight_until_frame = 0;
        debug_menu_index focus_action = debug_menu_index::last;
        std::string jump_only_label;
};

} // namespace debug_menu

#endif // CATA_SRC_DEBUG_CONSOLE_WIDGETS_H
