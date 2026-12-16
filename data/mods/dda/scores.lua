local ccb = require("ccb")
local content = ccb.content

-- Native score definitions ({ id, statistic })
local SCORES = {
    { "score_kills", "num_avatar_monster_kills" },
    { "score_moves", "num_moves" },
    { "score_distance_walked", "num_moves_walked" },
    { "score_distance_mounted", "num_moves_mounted" },
    { "score_distance_ran", "num_moves_ran" },
    { "score_distance_crouched", "num_moves_crouched" },
    { "score_distance_swam", "num_moves_swam" },
    { "score_distance_swam_underwater", "num_moves_swam_underwater" },
    { "score_min_move_z", "min_move_z" },
    { "score_max_move_z", "max_move_z" },
    { "score_distance_veh_onboard", "num_moves_veh_onboard" },
    { "score_distance_gndv_onboard", "num_moves_gndv_onboard" },
    { "score_distance_rail_onboard", "num_moves_rail_onboard" },
    { "score_distance_boat_onboard", "num_moves_boat_onboard" },
    { "score_distance_acft_onboard", "num_moves_acft_onboard" },
    { "score_distance_veh_ctrl_remote", "num_moves_veh_ctrl_remote" },
    { "score_max_velocity_gndv", "max_velocity_gndv" },
    { "score_max_velocity_rail", "max_velocity_rail" },
    { "score_max_velocity_boat", "max_velocity_boat" },
    { "score_max_velocity_acft", "max_velocity_acft" },
    { "score_min_veh_z", "min_move_veh_onboard_z" },
    { "score_max_veh_z", "max_move_veh_onboard_z" },
    { "score_max_gndv_z", "max_move_gndv_ctrl_direct_z" },
    { "score_max_acft_z", "max_move_acft_ctrl_direct_z" },
    { "score_damage_taken", "avatar_damage_taken" },
    { "score_damage_healed", "avatar_damage_healed" },
    { "score_headshots", "avatar_num_headshots" },
    { "score_cut_trees", "num_cuts_tree" },
    { "score_buried_corpses", "num_buried_corpses" },
    { "score_exhumed_graves", "num_exhumed_graves" },
    { "score_installs_cbm", "num_installs_cbm" },
    { "score_installs_faulty_cbm", "num_installs_faulty_cbm" },
    { "score_gains_mutation", "num_gains_mutation" },
    { "score_crosses_mutation_threshold", "num_crosses_mutation_threshold" },
    { "score_broken_bones", "num_broken_bone" },
    { "score_broken_right_leg", "num_broken_right_leg" },
    { "score_broken_left_leg", "num_broken_left_leg" },
    { "score_broken_right_arm", "num_broken_right_arm" },
    { "score_broken_left_arm", "num_broken_left_arm" },
    { "score_skill_levels_gained", "num_gains_skill_level" },
}

for _, spec in ipairs(SCORES) do
    content.add(content.Score {
        id = spec[1],
        statistic = spec[2],
    })
end
