#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_ITEM_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_ITEM_PROMPTS_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "item_location.h"

class Character;
class item;

namespace ccb::legacy_frontends::menus
{

constexpr int ITEM_PROMPT_CANCEL = -1027;

struct item_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string ctxt;
    std::string col2;

    item_menu_option() = default;
    item_menu_option( int retval_, std::string id_, std::string label_,
                      bool enabled_ = true, int hotkey_ = -1,
                      std::string desc_ = {}, std::string ctxt_ = {},
                      std::string col2_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        ctxt( std::move( ctxt_ ) ),
        col2( std::move( col2_ ) ) {}
};

struct item_menu_config {
    std::string title;
    std::string desc;
    bool allow_cancel = true;
    bool desc_enabled = false;
    bool allow_disabled = false;
    bool hilight_disabled = false;
    int initial_selected = 0;
};

bool confirm_item_yn( const char *source, const std::string &msg );
bool confirm_actor_item_yn( const Character &actor, const char *source, const std::string &msg );
bool confirm_actor_yn_or_decline( const Character &actor, const char *source,
                                  const std::string &msg );
bool notify_item_popup_or_headless( const char *source, const std::string &msg,
                                    bool get_key = false );
void notify_item_popup( const char *source, const std::string &msg, bool get_key = false );

int choose_item_menu( const char *source, const std::string &title,
                      const std::vector<item_menu_option> &options,
                      bool allow_cancel = true );
int choose_item_menu( const char *source, const item_menu_config &config,
                      const std::vector<item_menu_option> &options );
int choose_item_label( const char *source, const std::string &title,
                       const std::vector<std::string> &labels,
                       bool allow_cancel = true );
int choose_item_at_points( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<tripoint_bub_ms> &locations );
int choose_spellbook_spell( const char *source, const std::string &title,
                            const std::vector<std::string> &spell_ids,
                            const std::vector<item_menu_option> &options );
void browse_item_descriptions( const char *menu_source, const char *desc_source,
                               const std::string &title,
                               const std::vector<std::string> &labels,
                               const std::vector<std::string> &descriptions );

std::optional<int> prompt_item_int( const char *source, const std::string &title,
                                    int width, int default_val, const std::string &desc = {} );
std::optional<int> prompt_item_query_int( const char *source, const std::string &title,
        bool force = false );
std::optional<std::string> prompt_item_string( const char *source, const std::string &title,
        const std::string &default_val = {}, int max_length = 0,
        const std::string &desc = {}, const std::string &identifier = {},
        bool only_digits = false );
std::optional<std::string> prompt_item_text_imgui( const char *source, int width,
        const std::string &default_val, const std::string &label,
        const std::string &desc, const std::string &identifier = {} );

std::string prompt_yes_no_always_never( const char *source, const std::string &msg,
                                        bool force_capital_yn );
std::string prompt_friends_me_cancel( const char *source, const std::string &msg );

class scoped_item_banner
{
    public:
        explicit scoped_item_banner( const std::string &initial_msg );
        ~scoped_item_banner();
        scoped_item_banner( const scoped_item_banner & ) = delete;
        scoped_item_banner &operator=( const scoped_item_banner & ) = delete;
        void set_message( const std::string &msg );
    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

item_location prompt_item_pick_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    int radius );

drop_locations prompt_item_multiselect_nearby(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<std::pair<item_location, int>> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *empty_hook_source,
    const std::string &empty_msg,
    int radius );

std::string format_item_stat_ratio( int cur_value, int max_value,
                                    const std::function<std::string( int )> &disp_func );
drop_locations prompt_haul_items(
    Character &who,
    const tripoint_bub_ms &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint );

bool is_inventory_key_bound_for_avatar( char ch );
int run_exosuit_interact_ui( item *it );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_ITEM_PROMPTS_H
