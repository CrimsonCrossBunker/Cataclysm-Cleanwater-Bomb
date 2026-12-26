local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_shared", function(ctx)
    return dlg.at_om_location(dlg.npc(ctx), "FACTION_CAMP_START")
end)

ccb.runtime.handler("dlg_cond_camp_general_camp_sites", function(ctx)
    return (not (dlg.at_om_location(dlg.npc(ctx), "FACTION_CAMP_START")))
end)

ccb.runtime.handler("dlg_cond_shared_3", function(ctx)
    return dlg.at_om_location(dlg.npc(ctx), "FACTION_CAMP_ANY")
end)

ccb.runtime.handler("dlg_cond_test_npc_allies_count_allies", function(ctx)
    return (services.npcs.count_allies(false) >= (1))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_family_coming", function(ctx)
    return (dlg.global_num("isherwood_family_coming") == 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_id_isherwood_family_coming", function(ctx)
    return (dlg.global_num("isherwood_family_coming") ~= 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_escaping_isherwood_family_coming_isherwood", function(ctx)
    return ((dlg.global_num("isherwood_family_coming") ~= 1) and dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1"))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_skywalker", function(ctx)
    return (("unclear" == (dlg.var_str(dlg.u(ctx), "too_short_to_be_a_stormtrooper", ""))) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_tower_no", function(ctx)
    return ((dlg.var_num(dlg.u(ctx), "timer_barry_rescue") < 432000) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_tower_fresh1", function(ctx)
    return ((dlg.var_num(dlg.u(ctx), "timer_barry_rescue") > 432000) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_return_to_farm", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "general_knowledge_u_dont_know_about_farm", ""))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"))) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_return_to_farm_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "general_knowledge_u_thinking_about_farm", ""))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"))) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_barry_ptsd_freakouts", function(ctx)
    return ((dlg.global_num("barry_PTSD_freakouts") >= 1) and ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry", function(ctx)
    return ((not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_2", function(ctx)
    return (dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_1", 3) or dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_2", 3) or dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_3", 3) or dlg.near_om_location(dlg.npc(ctx), "barry_mi-go_scout_tower_4", 3))
end)

local CAMP_GROUP_1 = {
    { "dlg_cond_isherwood_barry_line", "barry_mi-go_scout_tower_1" },
    { "dlg_cond_isherwood_barry_no_3", "barry_mi-go_scout_tower_2" },
    { "dlg_cond_isherwood_barry_no_2", "barry_mi-go_scout_tower_3" },
    { "dlg_cond_isherwood_barry_no", "barry_mi-go_scout_tower_4" },
}
for _, entry in ipairs(CAMP_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return dlg.near_om_location(dlg.npc(ctx), entry[2], 3)
    end)
end

ccb.runtime.handler("dlg_cond_isherwood_carlos_topics_timer_carlos_has_anvil", function(ctx)
    return (("yes" == (dlg.var_str(dlg.npc(ctx), "carlos_has_anvil", ""))) and (dlg.time_since(dlg.global_num_opt("timer_carlos_has_anvil"), 1) <= 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_carlos_topics_timer_carlos_has_anvil_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.npc(ctx), "carlos_has_anvil", ""))) and (dlg.time_since(dlg.global_num_opt("timer_carlos_has_anvil"), 1) > 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_3", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.global_num("isherwood_barry_rescued") ~= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_2", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.global_num("isherwood_barry_rescued") ~= 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_heard_about_chris_ideas", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.global_num("isherwood_barry_rescued") == 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_4", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.global_num("isherwood_barry_rescued") == 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_heard_about_chris_ideas", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_npc_timer_thinking_about_plan_isherwood_barry", function(ctx)
    return ((dlg.global_num("npc_timer_thinking_about_plan") >= 3600) and (dlg.global_num("isherwood_barry_rescued") == 0))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_isherwood_family_coming_2", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (dlg.global_num("isherwood_family_coming") == 0) and (dlg.global_num("isherwood_barry_rescued") ~= 1) and (dlg.global_num("npc_isherwood_barry_rescue_attempts") >= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_isherwood_family_coming", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (dlg.global_num("isherwood_family_coming") == 1) and (dlg.global_num("isherwood_barry_rescued") ~= 1) and (dlg.global_num("npc_isherwood_barry_rescue_attempts") >= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (dlg.has_item(dlg.u(ctx), "armor_riot") or dlg.has_item(dlg.u(ctx), "helmet_riot") or dlg.has_item(dlg.u(ctx), "armor_riot_arm") or dlg.has_item(dlg.u(ctx), "armor_riot_leg")) and (dlg.global_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear_2", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and ((dlg.global_num("isherwood_gear_retrival_armor_body_count") == 5) and (dlg.global_num("isherwood_gear_retrival_helmet_count") == 5) and (dlg.global_num("isherwood_gear_retrival_armor_arm_count") == 5) and (dlg.global_num("isherwood_gear_retrival_armor_leg_count") == 5)) and (dlg.global_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear_3", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and ((not (dlg.global_num("isherwood_gear_retrival_armor_body_count") >= 1)) and (not (dlg.global_num("isherwood_gear_retrival_helmet_count") >= 1)) and (not (dlg.global_num("isherwood_gear_retrival_armor_arm_count") >= 1)) and (not (dlg.global_num("isherwood_gear_retrival_armor_leg_count") >= 1))) and (dlg.global_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_wall_bags_isherwood_wall", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS") and dlg.has_items(dlg.u(ctx), "bag_canvas", 20, 0) and (dlg.global_num("isherwood_wall_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_migo_base_isherwood_barry_rescued_isherwood", function(ctx)
    return ((dlg.global_num("isherwood_barry_rescued") ~= 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1"))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_count_allies", function(ctx)
    return (not (services.npcs.count_allies(false) >= (1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_isherwood_gear_status", function(ctx)
    return (dlg.global_num("isherwood_gear_status") < 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_isherwood_chris_1_get_wall", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS"))) and (dlg.global_num("isherwood_wall_status") < 1))
end)

local CAMP_GROUP_2 = {
    { "dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_4", "armor_riot", "isherwood_gear_retrival_armor_body_count" },
    { "dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_3", "helmet_riot", "isherwood_gear_retrival_helmet_count" },
    { "dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_2", "armor_riot_arm", "isherwood_gear_retrival_armor_arm_count" },
    { "dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood", "armor_riot_leg", "isherwood_gear_retrival_armor_leg_count" },
}
for _, entry in ipairs(CAMP_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_item(dlg.u(ctx), entry[2]) and (dlg.global_num(entry[3]) < 5))
    end)
end

ccb.runtime.handler("dlg_cond_isherwood_eddie_sawmarshal_isherwood_eddie_marshaloff_convince", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.char_skill(dlg.u(ctx), "speech") >= 3))
end)

ccb.runtime.handler("dlg_cond_isherwood_eddie_sawmarshal_isherwood_eddie_marshaloff_goaway", function(ctx)
    return ((not (dlg.is_wearing(dlg.u(ctx), "badge_marshal"))) and (dlg.char_skill(dlg.u(ctx), "speech") < 3))
end)

ccb.runtime.handler("dlg_cond_isherwood_lisa_isherwood_chris_1_timer_chris_talked_to_lisa_2", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (dlg.global_num("timer_chris_talked_to_lisa") >= 3600))
end)

ccb.runtime.handler("dlg_cond_isherwood_lisa_isherwood_chris_1_timer_chris_talked_to_lisa", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (dlg.global_num("timer_chris_talked_to_lisa") < 3600))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_chris_1_luke_retrieve_truck_isherwood", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and ("yes" == (dlg.var_str(dlg.u(ctx), "chris_planned_for_bomb", ""))) and ((not (dlg.has_mission(dlg.u(ctx), "MISSION_LUKE_RETRIEVE_TRUCK"))) and (dlg.global_num("isherwood_luke_truck_status") < 1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_chris_1_luke_retrieve_truck", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and ((not (dlg.has_mission(dlg.u(ctx), "MISSION_LUKE_RETRIEVE_TRUCK_EXPLOSIVES"))) and (dlg.global_num("isherwood_luke_truck_coming") < 1) and (dlg.global_num("isherwood_luke_truck_status") == 1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_luke_books2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "u_did_luke_missions", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_saved_barry_isherwood", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_luke_isherwood_books"), 1) <= 604800) and (dlg.var_num(dlg.u(ctx), "timer_barry_rescue") <= 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_luke_books3", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "u_did_luke_missions", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "u_saved_barry_isherwood", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_luke_isherwood_books"), 1) > 604800) and (dlg.var_num(dlg.u(ctx), "timer_barry_rescue") > 432000))
end)

ccb.runtime.handler("dlg_cond_tacoma_pablo_2_tacoma_pablo_bakery_rootcellar1", function(ctx)
    return ((dlg.char_skill(dlg.u(ctx), "survival") >= 4) and (dlg.char_skill(dlg.u(ctx), "fabrication") >= 4) and ("known" == (dlg.var_str(dlg.u(ctx), "rootcellar_tacoma_bakery", ""))) and (not ("helped" == (dlg.var_str(dlg.npc(ctx), "rootcellar_tacoma_bakery", "")))))
end)

ccb.runtime.handler("dlg_act_isherwood_barry", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_barry_rescue", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_barry_tower_fresh2_on_enter_barry_ptsd_freakouts", function(ctx)
    dlg.set_global("barry_PTSD_freakouts", (dlg.global_num("barry_PTSD_freakouts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_the_isherwoods_on_enter_npc_timer", function(ctx)
    dlg.set_global("npc_timer_thinking_about_plan", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_isherwood_family_coming", function(ctx)
    dlg.set_global("isherwood_family_coming", 1)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_isherwood_family_coming_2", function(ctx)
    dlg.set_global("isherwood_family_coming", 0)
end)

local CAMP_GROUP_3 = {
    { "dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_3", "armor_riot", "isherwood_gear_retrival_armor_body_count" },
    { "dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_gear", "helmet_riot", "isherwood_gear_retrival_helmet_count" },
    { "dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_2", "armor_riot_arm", "isherwood_gear_retrival_armor_arm_count" },
    { "dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_4", "armor_riot_leg", "isherwood_gear_retrival_armor_leg_count" },
}
for _, entry in ipairs(CAMP_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.turn_in_item(ctx, entry[2], entry[3])
    end)
end

ccb.runtime.handler("dlg_act_isherwood_lisa_join_rescue_isherwood_lisa_coming", function(ctx)
    dlg.set_global("isherwood_lisa_coming", 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_family_duplicates_line", function(ctx)
    return dlg.follower_present(dlg.npc(ctx), "NC_ISHERWOOD_BARRY")
end)

ccb.runtime.handler("dlg_cond_isherwood_family_duplicates_isherwood_family_coming", function(ctx)
    return ((dlg.global_num("isherwood_family_coming") == 1) and ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_barry_following", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan2_isherwood_gear_status", function(ctx)
    return (dlg.global_num("isherwood_gear_status") < 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan2_isherwood_chris_1_get_wall", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS"))) and (dlg.global_num("isherwood_wall_status") < 1))
end)

ccb.runtime.handler("dlg_act_isherwood_family_duplicates_barry_travelling_home_barry", function(ctx)
    local r = services.npcs.find_unique("BARRY_MISSION")
    local handle = r and r.ok and r.value and r.value.handle or nil
    if handle then
        hooks.call("dda:exodii_robofac.barry_teleport_home", { actor = handle, target = dlg.u(ctx) })
    end
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_isherwood_family_coming_isherwood", function(ctx)
    dlg.set_global("isherwood_family_coming", 0)
    hooks.call("dda:refugee_factions.isherwood_mission_initialization_eoc", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.set_global("npc_isherwood_barry_rescue_attempts", (dlg.global_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_on_enter_timer_chris", function(ctx)
    dlg.set_global("timer_chris_talked_to_lisa", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_isherwood_family_2", function(ctx)
    dlg.set_global("isherwood_family_coming", 0)
    dlg.schedule_for_actor(3600, "dda:refugee_factions.isherwood_mission_lisa_coming", dlg.u(ctx))
    hooks.call("dda:refugee_factions.isherwood_mission_initialization_eoc", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.set_global("npc_isherwood_barry_rescue_attempts", (dlg.global_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_isherwood_family_coming", function(ctx)
    dlg.set_global("isherwood_family_coming", 0)
    dlg.schedule_for_actor(3600, "dda:refugee_factions.isherwood_mission_lisa_coming", dlg.u(ctx))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan2_isherwood_family_coming", function(ctx)
    dlg.set_global("isherwood_family_coming", 1)
    hooks.call("dda:refugee_factions.isherwood_mission_initialization_eoc", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.set_global("npc_isherwood_barry_rescue_attempts", (dlg.global_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_chris_try_again_isherwood_mission", function(ctx)
    hooks.call("dda:refugee_factions.isherwood_mission_initialization_eoc", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.set_global("npc_isherwood_barry_rescue_attempts", (dlg.global_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)
