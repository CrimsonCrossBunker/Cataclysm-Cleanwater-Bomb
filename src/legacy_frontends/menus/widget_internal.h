#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_INTERNAL_H

#include <string>
#include <string_view>

#include "domains/systems/type_id.h"
#include "domains/systems/widget.h"

namespace ccb::internal::widget_split
{

inline const flag_id json_flag_W_DISABLED_BY_DEFAULT( "W_DISABLED_BY_DEFAULT" );
inline const flag_id json_flag_W_DISABLED_WHEN_EMPTY( "W_DISABLED_WHEN_EMPTY" );
inline const flag_id json_flag_W_DYNAMIC_HEIGHT( "W_DYNAMIC_HEIGHT" );
inline const flag_id json_flag_W_LABEL_NONE( "W_LABEL_NONE" );
inline const flag_id json_flag_W_NO_PADDING( "W_NO_PADDING" );
inline const std::string default_separator = ": ";

class scoped_hud_layout_render
{
    public:
        scoped_hud_layout_render();
        ~scoped_hud_layout_render();
        scoped_hud_layout_render( const scoped_hud_layout_render & ) = delete;
        scoped_hud_layout_render &operator=( const scoped_hud_layout_render & ) = delete;
};

std::string hud_node_segment( const widget_id &id, int occurrence );
std::string hud_child_path( const std::string &parent, const widget_id &id, int occurrence );
std::string clip_hud_column_line( std::string_view line, int columns );
std::string fit_hud_column_line( std::string line, int columns );
std::string trim_hud_trailing_spaces( std::string_view line );
void set_height_for_widget( const widget_id &id, int height );

} // namespace ccb::internal::widget_split

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_INTERNAL_H
