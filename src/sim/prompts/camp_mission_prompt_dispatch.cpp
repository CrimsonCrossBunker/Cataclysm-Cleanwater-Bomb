#include "sim/prompts/prompt_port_registry.h"

#include <cstddef>

namespace ccb::sim::prompts
{

std::string select_camp_option_by_id(
    const std::vector<std::pair<std::string, std::string>> &id_and_labels,
    const std::string &option )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        std::vector<PromptMenuOption> opts;
        opts.reserve( id_and_labels.size() );
        for( std::size_t idx = 0; idx < id_and_labels.size(); ++idx ) {
            opts.emplace_back(
                static_cast<int>( idx ), id_and_labels[idx].first, id_and_labels[idx].second, true );
        }
        PromptMenuConfig cfg;
        cfg.title = option;
        cfg.allow_cancel = true;
        const int chosen =
            detail::try_scripted_choose_menu( "base_camps::select_camp_option", cfg, opts )
            .value_or( PROMPT_CANCEL );
        if( chosen >= 0 && static_cast<std::size_t>( chosen ) < id_and_labels.size() ) {
            return id_and_labels[static_cast<std::size_t>( chosen )].first;
        }
        return std::string();
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->select_camp_option_by_id( id_and_labels, option );
        } );
    }
    return std::string();
}

int choose_camp_crafter(
    const std::vector<const npc *> &assigned_npcs,
    const recipe &making )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        std::vector<PromptMenuOption> opts;
        opts.reserve( assigned_npcs.size() );
        for( std::size_t idx = 0; idx < assigned_npcs.size(); ++idx ) {
            opts.emplace_back(
                static_cast<int>( idx ), std::to_string( idx ), std::to_string( idx ),
                assigned_npcs[idx] != nullptr );
        }
        PromptMenuConfig cfg;
        cfg.title = "Choose a companion to craft";
        cfg.allow_cancel = true;
        return detail::try_scripted_choose_menu( "basecamp::start_crafting", cfg, opts )
               .value_or( PROMPT_CANCEL );
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->choose_camp_crafter( assigned_npcs, making );
        } );
    }
    return PROMPT_CANCEL;
}

bool negotiate_camp_recruit_offer(
    const basecamp &camp,
    const npc &recruit,
    int &appeal,
    int &food_desire )
{
    if( const std::optional<bool> ans =
            detail::try_scripted_confirm_yn( "basecamp::recruit_evaluation", "Recruit?" ) ) {
        return *ans;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->negotiate_camp_recruit_offer( camp, recruit, appeal, food_desire );
        } );
    }
    return false;
}

void select_basecamp_equipment_into(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->select_basecamp_equipment_into(
                camp, filter, title, column_title, msg_empty, emit_selected );
        } );
    }
}

void select_give_basecamp_equipment_into(
    basecamp &camp,
    Character *const pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->select_give_basecamp_equipment_into(
                camp, pc, filter, msg, title, total_volume_ml, total_mass_gram, emit_selected );
        } );
    }
}

void select_get_basecamp_equipment_into(
    basecamp &camp,
    tinymap *const target_bay,
    const ccb::protocol::world_coord &target_omt_ms,
    Character *const pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    const std::function<void( const item_location &, int )> &emit_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->select_get_basecamp_equipment_into(
                camp, target_bay, target_omt_ms, pc, filter, msg, title,
                total_volume_ml, total_mass_gram, emit_selected );
        } );
    }
}

void run_basecamp_player_eats_meal( basecamp &camp )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_basecamp_player_eats_meal( camp );
        } );
    }
}

void run_basecamp_worker_assignment_ui( basecamp &camp )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_basecamp_worker_assignment_ui( camp );
        } );
    }
}

void run_basecamp_job_assignment_ui( basecamp &camp )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        detail::ui_call( [&]() {
            port->run_basecamp_job_assignment_ui( camp );
        } );
    }
}

bool display_and_choose_mission_opts(
    mission_data &mission_key,
    const ccb::protocol::world_coord &omt_pos,
    const std::string &role_id,
    const std::string &title )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->display_and_choose_mission_opts( mission_key, omt_pos, role_id, title );
        } );
    }
    return false;
}

std::optional<int> companion_choose_by_skills(
    const std::vector<std::pair<std::string, int>> &required_skill_ids,
    const bool silent_failure )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( ICampMissionPromptPort *const port = camp_mission_prompt_port() ) {
        return detail::ui_call( [&]() {
            return port->companion_choose_by_skills( required_skill_ids, silent_failure );
        } );
    }
    return std::nullopt;
}

} // namespace ccb::sim::prompts
