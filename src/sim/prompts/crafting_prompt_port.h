#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_CRAFTING_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_CRAFTING_PROMPT_PORT_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/character_fwd.h"
#include "sim/prompts/prompt_types.h"

class recipe;
class temp_crafting_inventory;

namespace ccb::sim::prompts
{

class ICraftingPromptPort
{
    public:
        virtual ~ICraftingPromptPort() = default;

        virtual bool confirm_crafting_yn( const char *source, const std::string &msg ) = 0;
        virtual void notify_crafting_popup(
            const char *source, const std::string &msg, bool pf_none ) = 0;
        virtual int choose_crafting_menu(
            const char *source, const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options ) = 0;
        virtual std::optional<std::string> prompt_crafting_text(
            const char *source, const PromptTextInputConfig &config ) = 0;
        virtual const recipe *select_camp_crafting_recipe(
            int &batch_size_out, Character *crafter,
            temp_crafting_inventory *inventory_override ) = 0;
        virtual std::pair<Character *, const recipe *> select_crafting_recipe_by_id(
            int &batch_size_out, const std::string &goto_recipe_id,
            Character *crafter, const std::string &filterstring ) = 0;
};

bool confirm_crafting_yn( const char *source, const std::string &msg );
void notify_crafting_popup( const char *source, const std::string &msg, bool pf_none = false );

int choose_crafting_menu( const char *source, const PromptMenuConfig &config,
                          const std::vector<PromptMenuOption> &options );

std::optional<std::string> prompt_crafting_text(
    const char *source, const PromptTextInputConfig &config );
std::optional<std::string> prompt_crafting_text(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {} );

const recipe *select_camp_crafting_recipe(
    int &batch_size_out, Character *crafter,
    temp_crafting_inventory *inventory_override );

std::pair<Character *, const recipe *> select_crafting_recipe_by_id(
    int &batch_size_out, const std::string &goto_recipe_id,
    Character *crafter, const std::string &filterstring = {} );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_CRAFTING_PROMPT_PORT_H
