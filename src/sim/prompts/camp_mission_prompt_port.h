#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_CAMP_MISSION_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_CAMP_MISSION_PROMPT_PORT_H

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/character_fwd.h"
#include "core/npc_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class basecamp;
class item_location;
class mission_data;
class recipe;
class tinymap;

namespace ccb::sim::prompts
{

class ICampMissionPromptPort
{
    public:
        virtual ~ICampMissionPromptPort() = default;

        virtual std::string select_camp_option_by_id(
            const std::vector<std::pair<std::string, std::string>> &id_and_labels,
            const std::string &option ) = 0;
        virtual int choose_camp_crafter(
            const std::vector<const npc *> &assigned_npcs,
            const recipe &making ) = 0;
        virtual bool negotiate_camp_recruit_offer(
            const basecamp &camp,
            const npc &recruit,
            int &appeal,
            int &food_desire ) = 0;

        virtual void select_basecamp_equipment_into(
            const basecamp &camp,
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            const std::string &column_title,
            const std::string &msg_empty,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void select_give_basecamp_equipment_into(
            basecamp &camp,
            Character *pc,
            const std::function<bool( const item_location & )> &filter,
            const std::string &msg,
            const std::string &title,
            std::int64_t &total_volume_ml,
            std::int64_t &total_mass_gram,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void select_get_basecamp_equipment_into(
            basecamp &camp,
            tinymap *target_bay,
            const ccb::protocol::world_coord &target_omt_ms,
            Character *pc,
            const std::function<bool( const item_location & )> &filter,
            const std::string &msg,
            const std::string &title,
            std::int64_t &total_volume_ml,
            std::int64_t &total_mass_gram,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;

        virtual void run_basecamp_player_eats_meal( basecamp &camp ) = 0;
        virtual void run_basecamp_worker_assignment_ui( basecamp &camp ) = 0;
        virtual void run_basecamp_job_assignment_ui( basecamp &camp ) = 0;

        virtual bool display_and_choose_mission_opts(
            mission_data &mission_key,
            const ccb::protocol::world_coord &omt_pos,
            const std::string &role_id,
            const std::string &title ) = 0;
        virtual std::optional<int> companion_choose_by_skills(
            const std::vector<std::pair<std::string, int>> &required_skill_ids,
            bool silent_failure ) = 0;
};

std::string select_camp_option_by_id(
    const std::vector<std::pair<std::string, std::string>> &id_and_labels,
    const std::string &option );
int choose_camp_crafter(
    const std::vector<const npc *> &assigned_npcs,
    const recipe &making );
bool negotiate_camp_recruit_offer(
    const basecamp &camp,
    const npc &recruit,
    int &appeal,
    int &food_desire );

void select_basecamp_equipment_into(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty,
    const std::function<void( const item_location &, int )> &emit_selected );
void select_give_basecamp_equipment_into(
    basecamp &camp,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    const std::function<void( const item_location &, int )> &emit_selected );
void select_get_basecamp_equipment_into(
    basecamp &camp,
    tinymap *target_bay,
    const ccb::protocol::world_coord &target_omt_ms,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    const std::function<void( const item_location &, int )> &emit_selected );

void run_basecamp_player_eats_meal( basecamp &camp );
void run_basecamp_worker_assignment_ui( basecamp &camp );
void run_basecamp_job_assignment_ui( basecamp &camp );

bool display_and_choose_mission_opts(
    mission_data &mission_key,
    const ccb::protocol::world_coord &omt_pos,
    const std::string &role_id,
    const std::string &title );
std::optional<int> companion_choose_by_skills(
    const std::vector<std::pair<std::string, int>> &required_skill_ids = {},
    bool silent_failure = false );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_CAMP_MISSION_PROMPT_PORT_H
