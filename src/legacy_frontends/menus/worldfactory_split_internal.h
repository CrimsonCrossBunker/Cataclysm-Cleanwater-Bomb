#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_INTERNAL_H

#include <functional>
#include <optional>
#include <string>

class mod_ui;
class worldfactory;
struct WORLD;

namespace ccb::legacy_frontends::menus::worldfactory_detail
{

inline constexpr int max_worldname_len = 32;

mod_ui make_mod_ui( worldfactory &wf );

std::optional<std::string> prompt_world_name( const std::string &title,
        const std::string &cur_worldname );

std::string get_opt_slider( int width, int current, int max, bool no_color,
                            bool no_selector = false );

#if defined(__ANDROID__)
int run_android_worldgen_basic(
    WORLD *world,
    const std::function<std::string()> &pick_random_name,
    const std::function<bool( const std::string & )> &valid_worldname,
    const std::function<void()> &open_mods );
#endif

} // namespace ccb::legacy_frontends::menus::worldfactory_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_WORLDFACTORY_SPLIT_INTERNAL_H
