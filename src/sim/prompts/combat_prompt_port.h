#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_COMBAT_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_COMBAT_PROMPT_PORT_H

#include <string>
#include <vector>

#include "sim/prompts/prompt_types.h"

namespace ccb::sim::prompts
{

class ICombatPromptPort
{
    public:
        virtual ~ICombatPromptPort() = default;

        virtual bool confirm_combat_yn( const char *source, const std::string &msg ) = 0;
        virtual void notify_combat_popup( const char *source, const std::string &msg ) = 0;
        virtual int choose_combat_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options ) = 0;
        virtual int choose_combat_label(
            const char *source, const std::string &title,
            const std::vector<std::string> &labels, bool allow_cancel ) = 0;
        virtual std::string prompt_combat_filter_text(
            const char *source, int width, const std::string &default_val,
            const std::string &label, const std::string &identifier ) = 0;
        virtual std::string prompt_slow_weapon_warning(
            const char *source, const std::string &msg ) = 0;
        virtual void open_debug_mode_menu() = 0;
        virtual void redraw_combat_ui() = 0;
};

bool confirm_combat_yn( const char *source, const std::string &msg );
void notify_combat_popup( const char *source, const std::string &msg );

int choose_combat_menu( const char *source, const PromptMenuConfig &config,
                        const std::vector<PromptMenuOption> &options );
int choose_combat_label( const char *source, const std::string &title,
                         const std::vector<std::string> &labels,
                         bool allow_cancel = true );

std::string prompt_combat_filter_text( const char *source, int width,
                                       const std::string &default_val,
                                       const std::string &label,
                                       const std::string &identifier = {} );
std::string prompt_slow_weapon_warning( const char *source, const std::string &msg );

void open_debug_mode_menu();
void redraw_combat_ui();

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_COMBAT_PROMPT_PORT_H
