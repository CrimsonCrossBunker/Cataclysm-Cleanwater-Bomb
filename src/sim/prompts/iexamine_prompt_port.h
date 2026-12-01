#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_IEXAMINE_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_IEXAMINE_PROMPT_PORT_H

#include <optional>
#include <string>
#include <vector>

#include "core/character_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class item_location;

namespace ccb::sim::prompts
{

class IIexaminePromptPort
{
    public:
        virtual ~IIexaminePromptPort() = default;

        virtual bool confirm_iexamine_yn( const char *source, const std::string &msg ) = 0;
        virtual void notify_iexamine_popup(
            const char *source, const std::string &msg, bool pf_none, bool warning ) = 0;
        virtual int choose_iexamine_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options, int *out_selected ) = 0;
        virtual int choose_iexamine_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels,
            const std::vector<std::string> &ids ) = 0;
        virtual std::optional<int> prompt_iexamine_query_int(
            const char *source, const std::string &prompt, int default_val, bool force ) = 0;
        virtual std::optional<std::string> prompt_iexamine_text(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual void pick_mortar_projectile_into(
            Character &you, int pickup_range,
            const std::vector<std::string> &ammo_type_ids,
            item_location &out_selected ) = 0;
        virtual void run_vending_ui(
            Character &you, const ccb::protocol::world_coord &examp_bub ) = 0;
};

bool confirm_iexamine_yn( const char *source, const std::string &msg );
void notify_iexamine_popup( const char *source, const std::string &msg,
                            bool pf_none = false, bool warning = false );

int choose_iexamine_menu( const char *source, const PromptMenuConfig &config,
                          const std::vector<PromptMenuOption> &options,
                          int *out_selected = nullptr );
int choose_iexamine_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids = {} );

std::optional<int> prompt_iexamine_query_int(
    const char *source, const std::string &prompt, int default_val, bool force = true );
std::optional<std::string> prompt_iexamine_text(
    const char *source, const PromptTextInputConfig &config );
std::optional<std::string> prompt_iexamine_text(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &identifier = {} );
void pick_mortar_projectile_into(
    Character &you, int pickup_range,
    const std::vector<std::string> &ammo_type_ids,
    item_location &out_selected );
void run_vending_ui( Character &you, const ccb::protocol::world_coord &examp_bub );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_IEXAMINE_PROMPT_PORT_H
