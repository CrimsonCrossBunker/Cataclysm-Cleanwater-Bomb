#include "domains/systems/widget.h"

#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/widget_internal.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "avatar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

namespace ccb::internal::widget_split
{

namespace
{
thread_local int hud_layout_render_depth = 0;
} // namespace

scoped_hud_layout_render::scoped_hud_layout_render()
{
    ++hud_layout_render_depth;
}

scoped_hud_layout_render::~scoped_hud_layout_render()
{
    --hud_layout_render_depth;
}

std::string hud_node_segment( const widget_id &id, const int occurrence )
{
    return id.str() + "@" + std::to_string( occurrence );
}

std::string hud_child_path( const std::string &parent, const widget_id &id, const int occurrence )
{
    const std::string segment = hud_node_segment( id, occurrence );
    return parent.empty() ? segment : parent + "/" + segment;
}

std::string clip_hud_column_line( const std::string_view line, const int columns )
{
    if( columns <= 0 ) {
        return {};
    }
    std::string clipped;
    int remaining = columns;
    int open_colors = 0;
    for( std::string segment : split_by_color( line ) ) {
        if( segment.empty() ) {
            continue;
        }
        if( segment.front() == '<' ) {
            const color_tag_parse_result tag =
                get_color_from_tag( segment, report_color_error::no );
            if( tag.type != color_tag_parse_result::non_color_tag ) {
                const std::size_t tag_end = segment.find( '>' );
                clipped.append( segment, 0, tag_end + 1 );
                segment.erase( 0, tag_end + 1 );
                if( tag.type == color_tag_parse_result::open_color_tag ) {
                    ++open_colors;
                } else if( open_colors > 0 ) {
                    --open_colors;
                }
            }
        }
        const int segment_width = utf8_width( segment );
        if( segment_width <= remaining ) {
            clipped += segment;
            remaining -= segment_width;
            continue;
        }
        if( remaining > 0 ) {
            clipped += utf8_wrapper( segment ).substr_display( 0, remaining ).str();
        }
        for( int i = 0; i < open_colors; ++i ) {
            clipped += "</color>";
        }
        return clipped;
    }
    return clipped;
}

std::string fit_hud_column_line( std::string line, const int columns )
{
    if( columns <= 0 ) {
        return {};
    }
    int width = utf8_width( line, true );
    if( width > columns ) {
        line = clip_hud_column_line( line, columns );
        width = utf8_width( line, true );
    }
    if( width < columns ) {
        line.append( columns - width, ' ' );
    }
    return line;
}

std::string trim_hud_trailing_spaces( const std::string_view line )
{
    std::string plain = remove_color_tags( line );
    while( !plain.empty() && plain.back() == ' ' ) {
        plain.pop_back();
    }
    return clip_hud_column_line( line, utf8_width( plain ) );
}

void set_height_for_widget( const widget_id &id, int height )
{
    if( hud_layout_render_depth > 0 ) {
        return;
    }
    const std::vector<widget> &wlist = widget::get_all();
    auto iter = std::find_if( wlist.begin(), wlist.end(), [&id]( const widget & w ) {
        return w.getId() == id;
    } );
    if( iter != wlist.end() ) {
        const_cast<widget *>( &*iter )->_height = height;
    }
}

} // namespace ccb::internal::widget_split

using ccb::internal::widget_split::fit_hud_column_line;
using ccb::internal::widget_split::hud_child_path;
using ccb::internal::widget_split::hud_node_segment;
using ccb::internal::widget_split::json_flag_W_DISABLED_WHEN_EMPTY;
using ccb::internal::widget_split::json_flag_W_DYNAMIC_HEIGHT;
using ccb::internal::widget_split::json_flag_W_LABEL_NONE;
using ccb::internal::widget_split::json_flag_W_NO_PADDING;
using ccb::internal::widget_split::scoped_hud_layout_render;
using ccb::internal::widget_split::set_height_for_widget;
using ccb::internal::widget_split::trim_hud_trailing_spaces;

namespace
{

std::string append_line( const std::string &line, bool first_row, int max_width,
                         const translation &label, int label_width, const std::string &_separator,
                         widget_alignment text_align, widget_alignment label_align, bool skip_pad,
                         const int separator_width_override = -1 )
{
    const int newline_fix = !line.empty() && line.back() == '\n' ? 1 : 0;

    int lbl_w = 0;
    std::string lbl;
    const int separator_width = separator_width_override >= 0 ?
                                separator_width_override :
                                static_cast<int>( _separator.length() );
    const int rendered_separator_width = separator_width_override >= 0 ?
                                         utf8_width( _separator, true ) :
                                         static_cast<int>( _separator.length() );
    if( first_row && !label.empty() ) {
        lbl = label.translated();
        lbl_w = utf8_width( lbl, true );
        lbl.append( _separator );
    }
    if( !skip_pad && ( label_width > 0 || !label.empty() ) ) {
        lbl_w += rendered_separator_width;
        label_width += separator_width;
        if( label.empty() ) {
            lbl.append( label_width, ' ' );
            lbl_w = label_width;
        }
    }

    int txt_w = 0;
    std::string txt;
    if( !line.empty() ) {
        txt = line;
        txt_w = utf8_width( txt, true ) + newline_fix;
        if( line.back() == '\n' ) {
            txt.pop_back();
        }
    }

    if( !skip_pad && label_width > lbl_w ) {
        const int lpad = label_width - lbl_w;
        int padding = 0;
        if( label_align != widget_alignment::LEFT ) {
            padding = label_align == widget_alignment::RIGHT ? lpad : ( lpad / 2 ) + lpad % 2;
        }
        lbl.insert( 0, padding, ' ' );
        lbl_w += padding;
        padding = 0;
        if( label_align != widget_alignment::RIGHT ) {
            padding = label_align == widget_alignment::LEFT ? lpad : lpad / 2;
        }
        lbl.append( padding, ' ' );
        lbl_w += padding;
    }

    if( txt_w + lbl_w > max_width ) {
        std::u32string tmplbl = utf8_to_utf32( lbl );
        for( int i = tmplbl.size() - 1; txt_w + lbl_w > max_width && i > 0 && tmplbl[i] == ' ' &&
             tmplbl[i - 1] != ':'; i-- ) {
            tmplbl.pop_back();
            lbl_w--;
        }
        lbl = utf32_to_utf8( tmplbl );
    }

    if( !skip_pad && max_width - lbl_w > txt_w ) {
        const int tpad = ( max_width - lbl_w ) - txt_w;
        int padding = 0;
        if( text_align != widget_alignment::LEFT &&
            ( text_align == widget_alignment::CENTER || label_align != widget_alignment::RIGHT ) ) {
            padding = text_align == widget_alignment::RIGHT ? tpad : ( tpad / 2 ) + tpad % 2;
        }
        txt.insert( 0, padding, ' ' );
        txt_w += padding;
        padding = 0;
        if( text_align != widget_alignment::RIGHT ) {
            padding = text_align == widget_alignment::LEFT ? tpad : tpad / 2;
        }
        txt.append( padding, ' ' );
        txt_w += padding;
    }

    std::string ret = lbl + txt;
    if( !skip_pad && text_align == widget_alignment::RIGHT ) {
        const int leftover = max_width - ( lbl_w + txt_w );
        if( leftover > 0 ) {
            ret.insert( 0, leftover, ' ' );
        }
    }

    if( newline_fix == 1 ) {
        ret.append( 1, '\n' );
    }

    return ret;
}

std::string assemble_loose_column_rows( const std::vector<std::vector<std::string>> &cols,
                                        const std::size_t row_count, int &h_max )
{
    std::string ret;
    std::string row_separator;
    h_max = 0;
    for( std::size_t row = 0; row < row_count; ++row ) {
        std::string line;
        bool any_value = false;
        for( const std::vector<std::string> &column : cols ) {
            if( row >= column.size() || column[row].empty() ) {
                continue;
            }
            const std::string cell = trim_hud_trailing_spaces( column[row] );
            if( string_empty_or_whitespace( remove_color_tags( cell ) ) ) {
                continue;
            }
            if( any_value ) {
                line.push_back( ' ' );
            }
            line += cell;
            any_value = true;
        }
        if( any_value ) {
            ret += row_separator + line;
            row_separator = "\n";
            ++h_max;
        }
    }
    return ret;
}

std::string assemble_fixed_column_rows( const std::vector<std::vector<std::string>> &cols,
                                        const std::vector<int> &widths,
                                        const std::vector<bool> &fit_widths,
                                        const std::vector<bool> &pad_missing_widths,
                                        const bool skip_pad, const int col_padding, int &h_max )
{
    std::string ret;
    std::string sep;
    h_max = 0;
    for( size_t r = 0; ; r++ ) {
        bool any_val = false;
        std::string line;
        for( size_t c = 0; c < cols.size(); c++ ) {
            if( r < cols[c].size() ) {
                any_val = true;
                line += fit_widths[c] ? fit_hud_column_line( cols[c][r], widths[c] ) : cols[c][r];
            } else if( pad_missing_widths[c] ) {
                line += std::string( widths[c], ' ' );
            }
            if( !skip_pad && c + 1 < cols.size() ) {
                line += std::string( col_padding, ' ' );
            }
        }
        if( !any_val ) {
            break;
        }
        ret += sep + line;
        sep = "\n";
        h_max++;
    }
    return ret;
}

std::optional<int> configured_child_width_for( const bool custom,
        const widget_hud_layout *hud_layout,
        const std::string &child_path )
{
    if( !custom || hud_layout == nullptr ) {
        return std::nullopt;
    }
    const auto configured = hud_layout->node_overrides.find( child_path );
    if( configured == hud_layout->node_overrides.end() ||
        !configured->second.width_columns.has_value() ) {
        return std::nullopt;
    }
    return std::clamp( *configured->second.width_columns, 1, 80 );
}

int leaf_line_label_width( const widget &w, const int row_num, const int label_width,
                           const bool apply_label_override, const int override_label_width,
                           const bool contextual, const widget_hud_node_override *node_override )
{
    if( row_num != 0 || !w._pad_labels ) {
        return 0;
    }
    if( apply_label_override ) {
        return override_label_width;
    }
    if( contextual && !w.has_flag( json_flag_W_LABEL_NONE ) ) {
        if( node_override != nullptr && node_override->label_columns.has_value() ) {
            return std::clamp( *node_override->label_columns, 0, 40 );
        }
    }
    return label_width;
}

std::string render_leaf_widget_lines( widget &w, std::string shown, const unsigned int max_width,
                                    const int label_width, const bool skip_pad,
                                    const bool force_label_width, const int override_label_width,
                                    const int override_separator_width, const bool contextual,
                                    const widget_hud_node_override *node_override,
                                    const std::string &effective_separator )
{
    std::string ret;
    size_t strpos = 0;
    int row_num = 0;
    const bool no_label = w.has_flag( json_flag_W_LABEL_NONE );
    const translation label = no_label ? translation() : w._label;

    while( ( strpos = shown.find( '\n' ) ) != std::string::npos && row_num < w._height ) {
        const bool apply_override = force_label_width && row_num == 0 && w._pad_labels && !no_label;
        const int cur_label_width = leaf_line_label_width( w, row_num, label_width, apply_override,
                                    override_label_width, contextual, node_override );
        const int row_label_width = apply_override ? override_label_width :
                                    ( contextual && row_num == 0 && w._pad_labels && !no_label ?
                                      cur_label_width : 0 );
        ret += append_line( shown.substr( 0, strpos + 1 ), row_num == 0, max_width,
                            label, row_label_width, effective_separator, w._text_align,
                            w._label_align, skip_pad,
                            apply_override ? override_separator_width : -1 );
        shown.erase( 0, strpos + 1 );
        row_num++;
    }
    if( row_num < w._height ) {
        const bool apply_override = force_label_width && row_num == 0 && w._pad_labels && !no_label;
        const int cur_label_width = leaf_line_label_width( w, row_num, label_width, apply_override,
                                    override_label_width, contextual, node_override );
        ret += append_line( shown, row_num == 0, max_width, label, cur_label_width,
                            effective_separator, w._text_align, w._label_align, skip_pad,
                            apply_override ? override_separator_width : -1 );
    }
    if( !ret.empty() && ret.back() == '\n' ) {
        ret.pop_back();
    }
    return ret;
}

std::string finalize_layout_return( std::string ret, const unsigned int max_width )
{
    return ret.find( '\n' ) != std::string::npos || max_width == 0 ?
           ret : trim_by_length( ret, max_width );
}

std::string layout_rows_branch( widget &w, const avatar &ava, const unsigned int max_width,
                                const int layout_label_width, const bool skip_pad,
                                const widget::label_layout_override &label_override,
                                const std::vector<string_id<widget>> &wgts,
                                const std::vector<std::string> &child_paths,
                                const std::string &effective_separator,
                                const int effective_padding )
{
    std::string ret;
    std::string sep;
    int h = 0;
    for( std::size_t i = 0; i < wgts.size(); ++i ) {
        const widget_id &wid = wgts[i];
        widget cur_child = wid.obj();
        const std::string child_text = cur_child.layout_internal(
                                           ava, max_width, layout_label_width,
                                           skip_pad || wid->has_flag( json_flag_W_NO_PADDING ),
                                           label_override, child_paths[i],
                                           effective_separator, effective_padding );
        if( wid->has_flag( json_flag_W_DISABLED_WHEN_EMPTY ) && child_text.empty() ) {
            continue;
        }
        ret += sep + child_text;
        sep = "\n";
        h += wid->_height < 0 ? 0 : wid->_height;
    }
    set_height_for_widget( w.getId(), h );
    return finalize_layout_return( std::move( ret ), max_width );
}

std::string layout_loose_columns_branch( const widget_id &id, const avatar &ava,
        const int layout_label_width, const widget::label_layout_override &label_override,
        const std::vector<string_id<widget>> &wgts,
        const std::vector<std::string> &child_paths,
        const std::string &effective_separator, const int effective_padding )
{
    std::vector<std::vector<std::string>> cols;
    std::size_t row_count = 0;
    for( std::size_t i = 0; i < wgts.size(); ++i ) {
        widget cur_child = wgts[i].obj();
        const std::string txt = cur_child.layout_internal(
                                    ava, 0, layout_label_width, true, label_override,
                                    child_paths[i], effective_separator, effective_padding );
        cols.emplace_back( string_split( txt, '\n' ) );
        row_count = std::max( row_count, cols.back().size() );
    }
    int h_max = 0;
    std::string ret = assemble_loose_column_rows( cols, row_count, h_max );
    set_height_for_widget( id, h_max );
    return ret;
}

std::string layout_fixed_columns_branch( const widget &w, const avatar &ava,
        const unsigned int max_width, const int layout_label_width, const bool skip_pad,
        const bool contextual, const bool custom, const widget_hud_layout *hud_layout,
        const widget::label_layout_override &label_override,
        const std::vector<string_id<widget>> &wgts,
        const std::vector<std::string> &child_paths,
        const std::string &effective_separator, const int effective_padding )
{
    const int num_widgets = wgts.size();
    const int avail_width = std::max<int>( 0, static_cast<int>( max_width ) -
                                           effective_padding * ( num_widgets - 1 ) );
    const int child_width = avail_width / num_widgets;
    int total_widget_width = 0;
    for( std::size_t i = 0; i < wgts.size(); ++i ) {
        const widget &cur_child = wgts[i].obj();
        const std::optional<int> configured =
            configured_child_width_for( custom, hud_layout, child_paths[i] );
        const bool fixed = configured.has_value() ||
                           ( cur_child._style == "layout" && cur_child._width > 0 );
        total_widget_width += fixed ? configured.value_or( cur_child._width ) : child_width;
    }
    int remainder = max_width - ( total_widget_width + effective_padding * ( num_widgets - 1 ) );

    std::vector<std::vector<std::string>> cols;
    std::vector<int> widths;
    std::vector<bool> fit_widths;
    std::vector<bool> pad_missing_widths;
    unsigned int total_width = 0;
    std::string debug_widths;
    for( size_t i = 0; i < wgts.size(); i++ ) {
        const widget_id &wid = wgts[i];
        widget cur_child = wid.obj();
        int cur_width = child_width;
        const std::optional<int> configured =
            configured_child_width_for( custom, hud_layout, child_paths[i] );
        if( w._arrange == "minimum_columns" ) {
            if( configured.has_value() || cur_child._width > 0 ) {
                cur_width = configured.value_or( cur_child._width );
            }
            if( i == wgts.size() - 1 && !configured.has_value() ) {
                cur_width = std::max<int>( 0, avail_width - total_width );
            }
        } else {
            if( configured.has_value() ||
                ( cur_child._style == "layout" && cur_child._width > 0 ) ) {
                cur_width = configured.value_or( cur_child._width );
            }
            if( remainder > 0 ) {
                cur_width += 1;
                remainder -= 1;
            }
        }
        debug_widths.append( string_format( "%s: %d,", wid.str(), cur_width ) );
        if( cur_width > 0 ) {
            total_width += cur_width;
        }
        if( total_width > max_width ) {
            debugmsg( string_format( "widget layout is wider (%d) than sidebar allows (%d) for %s.",
                                     total_width, max_width, debug_widths ) );
        }
        const bool skip_pad_this = skip_pad || wid->has_flag( json_flag_W_NO_PADDING );
        const std::string txt = cur_child.layout_internal(
                                    ava, skip_pad_this ? 0 : cur_width, layout_label_width,
                                    skip_pad_this, label_override, child_paths[i],
                                    effective_separator, effective_padding );
        cols.emplace_back( string_split( txt, '\n' ) );
        widths.emplace_back( cur_width );
        fit_widths.emplace_back( contextual && !skip_pad_this );
        pad_missing_widths.emplace_back( !skip_pad_this );
    }
    int h_max = 0;
    std::string ret = assemble_fixed_column_rows( cols, widths, fit_widths, pad_missing_widths,
                      skip_pad, effective_padding, h_max );
    set_height_for_widget( w.getId(), h_max );
    return finalize_layout_return( std::move( ret ), max_width );
}

} // namespace

std::string widget::layout( const avatar &ava, unsigned int max_width, int label_width,
                            bool skip_pad )
{
    return layout_internal( ava, max_width, label_width, skip_pad, {} );
}

int widget::maximum_separator_width( std::set<widget_id> &visited,
                                     const label_layout_override &label_override ) const
{
    if( !visited.insert( id ).second ) {
        return 0;
    }
    if( _style != "layout" ) {
        const std::string &separator = label_override.has_inherited_context() &&
                                       !explicit_separator ?
                                       label_override.inherited_separator : _separator;
        return _pad_labels && !has_flag( json_flag_W_LABEL_NONE ) ?
               utf8_width( separator, true ) : 0;
    }

    int result = 0;
    const auto include_child = [&result, &visited, &label_override]( const widget_id & child_id ) {
        if( child_id.is_valid() && !child_id->has_flag( json_flag_W_NO_PADDING ) ) {
            result = std::max( result, child_id->maximum_separator_width( visited, label_override ) );
        }
    };
    for( const widget_id &child_id : _widgets ) {
        include_child( child_id );
    }
    for( const widget_clause &clause : _clauses ) {
        for( const widget_id &child_id : clause.widgets ) {
            include_child( child_id );
        }
    }
    return result;
}

int widget::natural_label_width( std::set<widget_id> &visited ) const
{
    if( !visited.insert( id ).second ) {
        return 0;
    }
    if( _style != "layout" ) {
        return _label.empty() || !_pad_labels || has_flag( json_flag_W_LABEL_NONE ) ?
               0 : utf8_width( _label.translated(), true );
    }

    int result = 0;
    const auto include_child = [&result, &visited]( const widget_id & child_id ) {
        if( child_id.is_valid() && !child_id->has_flag( json_flag_W_NO_PADDING ) ) {
            result = std::max( result, child_id->natural_label_width( visited ) );
        }
    };
    for( const widget_id &child_id : _widgets ) {
        include_child( child_id );
    }
    for( const widget_clause &clause : _clauses ) {
        for( const widget_id &child_id : clause.widgets ) {
            include_child( child_id );
        }
    }
    return result;
}

int widget::contextual_label_width( std::set<std::string> &visited,
                                    const label_layout_override &label_override,
                                    const std::string &node_path ) const
{
    if( !visited.insert( node_path ).second ) {
        return 0;
    }
    const widget_hud_layout *hud_layout = label_override.hud_layout;
    if( hud_layout != nullptr && hud_layout->mode == widget_hud_layout_mode::custom ) {
        const auto configured = hud_layout->node_overrides.find( node_path );
        if( configured != hud_layout->node_overrides.end() &&
            configured->second.label_columns.has_value() ) {
            return std::clamp( *configured->second.label_columns, 0, 40 );
        }
    }
    if( _style != "layout" ) {
        return _label.empty() || !_pad_labels || has_flag( json_flag_W_LABEL_NONE ) ?
               0 : utf8_width( _label.translated(), true );
    }

    int result = 0;
    std::unordered_map<std::string, int> occurrences;
    for( const widget_id &child_id : all_layout_children() ) {
        if( !child_id.is_valid() || child_id->has_flag( json_flag_W_NO_PADDING ) ) {
            continue;
        }
        const int occurrence = occurrences[child_id.str()]++;
        const std::string child_path = hud_child_path( node_path, child_id, occurrence );
        result = std::max( result, child_id->contextual_label_width(
                               visited, label_override, child_path ) );
    }
    return result;
}

std::string widget::layout_with_label_width( const avatar &ava,
        const unsigned int max_width, const int label_width, const bool skip_pad )
{
    label_layout_override label_override;
    label_override.label_width = std::max( 0, label_width );
    std::set<widget_id> visited;
    label_override.separator_width = maximum_separator_width( visited, label_override );
    return layout_internal( ava, max_width, 0, skip_pad, label_override );
}

std::string widget::layout_for_hud( const avatar &ava, const unsigned int max_width,
                                    const int label_width, const std::string &label_separator,
                                    const int column_padding, const bool skip_pad )
{
    label_layout_override label_override;
    label_override.inherited_separator = label_separator;
    label_override.inherited_padding = std::max( 0, column_padding );
    if( label_width >= 0 ) {
        label_override.label_width = label_width;
    } else {
        std::set<widget_id> labels_visited;
        label_override.label_width = natural_label_width( labels_visited );
    }
    std::set<widget_id> separators_visited;
    label_override.separator_width = maximum_separator_width( separators_visited, label_override );
    return layout_internal( ava, max_width, 0, skip_pad, label_override );
}

std::string widget::layout_for_hud( const avatar &ava, const widget_hud_layout &layout )
{
    scoped_hud_layout_render immutable_render;
    label_layout_override label_override;
    label_override.inherited_separator = layout.inherited_separator;
    label_override.inherited_padding = std::max( 0, layout.inherited_padding );
    label_override.hud_layout = &layout;
    const bool loose = layout.mode == widget_hud_layout_mode::loose;
    const unsigned int columns = loose ? 0 : layout.columns;
    return layout_internal( ava, columns, 0, loose, label_override,
                            hud_node_segment( id, 0 ),
                            layout.inherited_separator,
                            std::max( 0, layout.inherited_padding ) );
}

std::string widget::layout_internal( const avatar &ava, const unsigned int max_width,
                                     const int label_width, const bool skip_pad,
                                     const label_layout_override &label_override,
                                     const std::string &node_path,
                                     const std::string &inherited_separator,
                                     const int inherited_padding )
{
    const bool force_label_width = label_override.enabled();
    const bool contextual = label_override.has_hud_layout();
    const widget_hud_layout *hud_layout = label_override.hud_layout;
    const bool custom = contextual && hud_layout->mode == widget_hud_layout_mode::custom;
    const bool loose = contextual && hud_layout->mode == widget_hud_layout_mode::loose;
    const widget_hud_node_override *node_override = nullptr;
    if( custom ) {
        const auto configured = hud_layout->node_overrides.find( node_path );
        if( configured != hud_layout->node_overrides.end() ) {
            node_override = &configured->second;
        }
    }

    std::string effective_separator = _separator;
    if( node_override != nullptr && node_override->separator.has_value() ) {
        effective_separator = *node_override->separator;
    } else if( !explicit_separator && contextual ) {
        effective_separator = inherited_separator;
    } else if( !explicit_separator && label_override.has_inherited_context() ) {
        effective_separator = label_override.inherited_separator;
    }

    int effective_padding = _padding;
    if( loose ) {
        effective_padding = 1;
    } else if( node_override != nullptr && node_override->gap_columns.has_value() ) {
        effective_padding = std::clamp( *node_override->gap_columns, 0, 8 );
    } else if( !explicit_padding && contextual ) {
        effective_padding = std::max( 0, inherited_padding );
    } else if( !explicit_padding && label_override.has_inherited_context() ) {
        effective_padding = std::max( 0, label_override.inherited_padding );
    }

    if( _style != "layout" ) {
        std::string shown = show( ava, max_width );
        if( shown.empty() && has_flag( json_flag_W_DYNAMIC_HEIGHT ) ) {
            _height = 0;
        }
        if( has_flag( json_flag_W_DISABLED_WHEN_EMPTY ) &&
            string_empty_or_whitespace( remove_color_tags( shown ) ) ) {
            return "";
        }
        const std::string leaf = render_leaf_widget_lines( *this, std::move( shown ), max_width,
                                 label_width, skip_pad, force_label_width,
                                 label_override.label_width, label_override.separator_width,
                                 contextual, node_override, effective_separator );
        return leaf.find( '\n' ) != std::string::npos || max_width == 0 ?
               leaf : trim_by_length( leaf, max_width );
    }

    std::vector<string_id<widget>> wgts = widgets( !_clauses.empty() );
    int layout_label_width = ( label_width == 0 || !_pad_labels ) ? _label_width : label_width;
    if( force_label_width ) {
        layout_label_width = label_override.label_width;
    } else if( contextual && node_override != nullptr &&
               node_override->label_columns.has_value() ) {
        layout_label_width = std::clamp( *node_override->label_columns, 0, 40 );
    } else if( contextual && _pad_labels ) {
        std::set<std::string> labels_visited;
        layout_label_width = contextual_label_width( labels_visited, label_override, node_path );
    } else if( contextual ) {
        layout_label_width = label_width;
    }

    std::vector<std::string> child_paths;
    child_paths.reserve( wgts.size() );
    std::unordered_map<std::string, int> occurrences;
    for( const widget_id &wid : wgts ) {
        child_paths.emplace_back( hud_child_path( node_path, wid, occurrences[wid.str()]++ ) );
    }

    if( _arrange == "rows" ) {
        return layout_rows_branch( *this, ava, max_width, layout_label_width, skip_pad,
                                   label_override, wgts, child_paths,
                                   effective_separator, effective_padding );
    }

    if( wgts.empty() ) {
        debugmsg( "widget layout has no widgets" );
        return "";
    }
    if( loose ) {
        return layout_loose_columns_branch( id, ava, layout_label_width, label_override, wgts,
                                            child_paths, effective_separator, effective_padding );
    }
    return layout_fixed_columns_branch( *this, ava, max_width, layout_label_width, skip_pad,
                                        contextual, custom, hud_layout, label_override, wgts,
                                        child_paths, effective_separator, effective_padding );
}
