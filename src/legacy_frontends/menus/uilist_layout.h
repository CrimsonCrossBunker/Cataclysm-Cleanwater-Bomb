#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_UILIST_LAYOUT_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_UILIST_LAYOUT_H

#include "imgui/imgui.h"

class uilist;

float uilist_entry_height();
ImVec2 uilist_description_size( const uilist &menu, float max_width );

#endif
