#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_IEXAMINE_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_IEXAMINE_PROMPTS_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "item_location.h"
#include "type_id.h"

class Character;

namespace ccb::legacy_frontends::menus
{

constexpr int IEXAMINE_PROMPT_CANCEL = -1027;

struct iexamine_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;
    bool use_empty_input_event = false;

    iexamine_menu_option() = default;
    iexamine_menu_option( int retval_, std::string id_, std::string label_,
                          bool enabled_ = true, int hotkey_ = -1,
                          std::string desc_ = {}, std::string col2_ = {},
                          bool use_empty_input_event_ = false ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ),
        use_empty_input_event( use_empty_input_event_ ) {}
};

struct iexamine_menu_config {
    std::string title;
    std::string text;
    bool allow_cancel = true;
    bool desc_enabled = false;
    int initial_selected = 0;
    std::vector<tripoint_bub_ms> points;
};

bool is_iexamine_prompt_headless();

bool confirm_iexamine_yn( const char *source, const std::string &msg );
void notify_iexamine_popup( const char *source, const std::string &msg,
                            bool pf_none = false, bool warning = false );

int choose_iexamine_menu( const char *source, const iexamine_menu_config &config,
                          const std::vector<iexamine_menu_option> &options,
                          int *out_selected = nullptr );
int choose_iexamine_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids = {} );
std::optional<int> try_choose_headless_iexamine_menu(
    const char *source, const std::string &prompt,
    const std::vector<iexamine_menu_option> &options,
    bool allow_cancel = true );

std::optional<int> prompt_iexamine_query_int(
    const char *source, const std::string &prompt, int default_val, bool force = true );

std::optional<std::string> prompt_iexamine_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &identifier = {} );

item_location pick_mortar_projectile(
    Character &you, int pickup_range, const std::vector<ammotype> &ammo_types );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_IEXAMINE_PROMPTS_H
