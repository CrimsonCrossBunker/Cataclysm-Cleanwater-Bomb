#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_DRAW_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_DRAW_H

#include <string>

namespace catacurses
{
class window;
} // namespace catacurses

int widget_custom_draw_multiline( const std::string &widget_string, const catacurses::window &w,
                                  int margin, int width, int row_num );

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_WIDGET_DRAW_H
