#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_ITEM_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_ITEM_PROMPT_PORT_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/character_fwd.h"
#include "core/item_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class item_location;

namespace ccb::sim::prompts
{

class IScopedBannerHandle
{
    public:
        virtual ~IScopedBannerHandle() = default;
        virtual void set_message( const std::string &msg ) = 0;
};

class ScopedItemBanner
{
    public:
        explicit ScopedItemBanner( const std::string &initial_msg );
        ~ScopedItemBanner();
        ScopedItemBanner( const ScopedItemBanner & ) = delete;
        ScopedItemBanner &operator=( const ScopedItemBanner & ) = delete;

        void set_message( const std::string &msg );

    private:
        std::unique_ptr<IScopedBannerHandle> handle_;
};

class IItemPromptPort
{
    public:
        virtual ~IItemPromptPort() = default;

        virtual bool confirm_item_yn( const char *source, const std::string &msg ) = 0;
        virtual bool confirm_actor_item_yn(
            const Character &actor, const char *source, const std::string &msg ) = 0;
        virtual bool confirm_actor_yn_or_decline(
            const Character &actor, const char *source, const std::string &msg ) = 0;
        virtual bool notify_item_popup(
            const char *source, const std::string &msg, bool get_key ) = 0;

        virtual int choose_item_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options ) = 0;
        virtual int choose_item_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, bool allow_cancel ) = 0;
        virtual int choose_item_at_points(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<ccb::protocol::world_coord> &locations ) = 0;
        virtual int choose_spellbook_spell(
            const char *source, const std::string &title,
            const std::vector<std::string> &spell_ids,
            const std::vector<PromptMenuOption> &options ) = 0;
        virtual void browse_item_descriptions(
            const char *menu_source, const char *desc_source,
            const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &descriptions ) = 0;

        virtual std::optional<int> prompt_item_int(
            const char *source, const std::string &title,
            int width, int default_val, const std::string &desc ) = 0;
        virtual std::optional<int> prompt_item_query_int(
            const char *source, const std::string &title, bool force ) = 0;
        virtual std::optional<std::string> prompt_item_string(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual std::optional<std::string> prompt_item_text(
            const char *source, const PromptTextInputConfig &config ) = 0;

        virtual std::string prompt_yes_no_always_never(
            const char *source, const std::string &msg, bool force_capital_yn ) = 0;
        virtual std::string prompt_friends_me_cancel(
            const char *source, const std::string &msg ) = 0;

        virtual std::unique_ptr<IScopedBannerHandle> make_item_banner(
            const std::string &initial_msg ) = 0;
        virtual std::string format_item_stat_ratio(
            int cur_value, int max_value,
            const std::function<std::string( int )> &disp_func ) = 0;
        virtual bool is_inventory_key_bound_for_avatar( char ch ) = 0;
        virtual int run_exosuit_interact_ui( item *it ) = 0;

        virtual void prompt_item_pick_nearby_into(
            Character &who,
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            int radius,
            item_location &out_selected ) = 0;
        virtual void prompt_item_multiselect_nearby_into(
            Character &who,
            const std::function<bool( const item_location & )> &filter,
            const std::function<std::vector<std::pair<std::string, std::string>>(
                const std::vector<SelectedItemLocationRef> & )> &make_stats,
            const std::string &column_title,
            const std::string &title,
            const std::string &hint,
            const char *empty_hook_source,
            const std::string &empty_msg,
            int radius,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void prompt_haul_items_into(
            Character &who,
            const ccb::protocol::world_coord &pos,
            std::vector<item_location> &current_selection,
            const std::string &title,
            const std::string &hint,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
};

bool confirm_item_yn( const char *source, const std::string &msg );
bool confirm_actor_item_yn( const Character &actor, const char *source, const std::string &msg );
bool confirm_actor_yn_or_decline( const Character &actor, const char *source,
                                  const std::string &msg );
bool notify_item_popup( const char *source, const std::string &msg, bool get_key = false );

int choose_item_menu( const char *source, const std::string &title,
                      const std::vector<PromptMenuOption> &options,
                      bool allow_cancel = true );
int choose_item_menu( const char *source, const PromptMenuConfig &config,
                      const std::vector<PromptMenuOption> &options );
int choose_item_label( const char *source, const std::string &title,
                       const std::vector<std::string> &labels,
                       bool allow_cancel = true );
int choose_item_at_points( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<ccb::protocol::world_coord> &locations );
int choose_spellbook_spell( const char *source, const std::string &title,
                            const std::vector<std::string> &spell_ids,
                            const std::vector<PromptMenuOption> &options );
void browse_item_descriptions( const char *menu_source, const char *desc_source,
                               const std::string &title,
                               const std::vector<std::string> &labels,
                               const std::vector<std::string> &descriptions );

std::optional<int> prompt_item_int( const char *source, const std::string &title,
                                    int width, int default_val, const std::string &desc = {} );
std::optional<int> prompt_item_query_int( const char *source, const std::string &title,
        bool force = false );
std::optional<std::string> prompt_item_string(
    const char *source, const std::string &title,
    const std::string &default_val = {}, int max_length = 0,
    const std::string &desc = {}, const std::string &identifier = {},
    bool only_digits = false );
std::optional<std::string> prompt_item_text(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {} );

std::string prompt_yes_no_always_never( const char *source, const std::string &msg,
                                        bool force_capital_yn );
std::string prompt_friends_me_cancel( const char *source, const std::string &msg );

std::string format_item_stat_ratio( int cur_value, int max_value,
                                    const std::function<std::string( int )> &disp_func );
bool is_inventory_key_bound_for_avatar( char ch );
int run_exosuit_interact_ui( item *it );

void prompt_item_pick_nearby_into(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    int radius,
    item_location &out_selected );
void prompt_item_multiselect_nearby_into(
    Character &who,
    const std::function<bool( const item_location & )> &filter,
    const std::function<std::vector<std::pair<std::string, std::string>>(
        const std::vector<SelectedItemLocationRef> & )> &make_stats,
    const std::string &column_title,
    const std::string &title,
    const std::string &hint,
    const char *empty_hook_source,
    const std::string &empty_msg,
    int radius,
    const std::function<void( const item_location &, int )> &emit_selected );
void prompt_haul_items_into(
    Character &who,
    const ccb::protocol::world_coord &pos,
    std::vector<item_location> &current_selection,
    const std::string &title,
    const std::string &hint,
    const std::function<void( const item_location &, int )> &emit_selected );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_ITEM_PROMPT_PORT_H
