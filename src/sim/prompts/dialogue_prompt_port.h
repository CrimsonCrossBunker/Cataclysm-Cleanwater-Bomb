#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_DIALOGUE_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_DIALOGUE_PROMPT_PORT_H

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/character_fwd.h"
#include "core/npc_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class item_location;

namespace ccb::sim::prompts
{

struct MpDialoguePromptOption {
    std::string text;
    std::string color;
    bool selectable = true;
    bool quit_candidate = false;
};

struct MpDialoguePromptResult {
    bool cancelled = false;
    std::size_t selected_index = 0;
    std::string special_action;
};

class IDialoguePromptPort
{
    public:
        virtual ~IDialoguePromptPort() = default;

        virtual bool confirm_dialogue_yn( const char *source, const std::string &msg ) = 0;
        virtual void notify_dialogue_popup(
            const char *source, const std::string &msg, int flags ) = 0;
        virtual int choose_dialogue_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options,
            int *out_selected, int *out_fselected ) = 0;
        virtual std::optional<std::string> prompt_dialogue_text(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual void show_dialogue_static_popup(
            const std::string &message, bool on_top ) = 0;
        virtual std::optional<ccb::protocol::world_coord> prompt_dialogue_look_around(
            bool center_on_player, const ccb::protocol::world_coord &center, bool allow_z ) = 0;
        virtual std::optional<ccb::protocol::world_coord> prompt_dialogue_target_los(
            const ccb::protocol::world_coord &origin_abs, int range ) = 0;
        virtual std::optional<ccb::protocol::world_coord> prompt_dialogue_omt_point(
            const std::string &message,
            const ccb::protocol::world_coord &target_pos, int distance ) = 0;
        virtual void show_dialogue_npc_om_path( npc &p ) = 0;

        virtual bool confirm_mp_yn( const char *source, const std::string &msg ) = 0;
        virtual void notify_mp_popup( const char *source, const std::string &msg ) = 0;
        virtual int choose_mp_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options, int *out_selected ) = 0;
        virtual std::optional<std::string> prompt_mp_text(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual MpDialoguePromptResult prompt_mp_dialogue_choice(
            bool is_computer,
            bool is_not_conversation,
            const std::string &remote_name,
            const std::string &speaker_name,
            const std::vector<MpDialoguePromptOption> &options,
            const std::function<bool()> &is_actor_dead,
            const std::function<bool( std::size_t )> &confirm_option_risk ) = 0;
        virtual void pick_dialogue_map_item_into(
            Character &guy,
            const std::string &title,
            const ccb::protocol::world_coord &center,
            int min_radius,
            int max_radius,
            bool accessible,
            const std::function<bool( const item_location & )> &filter,
            item_location &out_selected ) = 0;
        virtual void multipick_dialogue_map_items_into(
            Character &guy,
            const std::string &title,
            const ccb::protocol::world_coord &center,
            int min_radius,
            int max_radius,
            bool accessible,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
};

bool confirm_dialogue_yn( const char *source, const std::string &msg );
void notify_dialogue_popup( const char *source, const std::string &msg, int flags = 0 );

int choose_dialogue_menu( const char *source, const PromptMenuConfig &config,
                          const std::vector<PromptMenuOption> &options,
                          int *out_selected = nullptr,
                          int *out_fselected = nullptr );

std::optional<std::string> prompt_dialogue_text(
    const char *source, const PromptTextInputConfig &config );
std::optional<std::string> prompt_dialogue_text(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, bool draw_border = true );

void show_dialogue_static_popup( const std::string &message, bool on_top = true );

std::optional<ccb::protocol::world_coord> prompt_dialogue_look_around(
    bool center_on_player, const ccb::protocol::world_coord &center, bool allow_z );
std::optional<ccb::protocol::world_coord> prompt_dialogue_target_los(
    const ccb::protocol::world_coord &origin_abs, int range );
std::optional<ccb::protocol::world_coord> prompt_dialogue_omt_point(
    const std::string &message, const ccb::protocol::world_coord &target_pos, int distance );

void show_dialogue_npc_om_path( npc &p );

bool confirm_mp_yn( const char *source, const std::string &msg );
void notify_mp_popup( const char *source, const std::string &msg );
int choose_mp_menu( const char *source, const PromptMenuConfig &config,
                    const std::vector<PromptMenuOption> &options,
                    int *out_selected = nullptr );
std::optional<std::string> prompt_mp_text(
    const char *source, const PromptTextInputConfig &config );
std::optional<std::string> prompt_mp_text(
    const char *source, int width, const std::string &title,
    const std::string &default_val = {}, const std::string &desc = {} );

MpDialoguePromptResult prompt_mp_dialogue_choice(
    bool is_computer,
    bool is_not_conversation,
    const std::string &remote_name,
    const std::string &speaker_name,
    const std::vector<MpDialoguePromptOption> &options,
    const std::function<bool()> &is_actor_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk );
void pick_dialogue_map_item_into(
    Character &guy,
    const std::string &title,
    const ccb::protocol::world_coord &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter,
    item_location &out_selected );
void multipick_dialogue_map_items_into(
    Character &guy,
    const std::string &title,
    const ccb::protocol::world_coord &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_DIALOGUE_PROMPT_PORT_H
