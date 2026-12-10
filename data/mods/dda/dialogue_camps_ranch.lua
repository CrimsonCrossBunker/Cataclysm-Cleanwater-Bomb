-- DDA dialogue_camps_ranch
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_shared", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "FACTION_CAMP_START")
end)

ccb.runtime.handler("dlg_cond_camp_general_camp_sites", function(ctx)
    return (not (H.char_at_om_location(H.npc(ctx), "FACTION_CAMP_START")))
end)

ccb.runtime.handler("dlg_cond_shared_3", function(ctx)
    return H.char_at_om_location(H.npc(ctx), "FACTION_CAMP_ANY")
end)

ccb.runtime.handler("dlg_cond_test_npc_allies_count_allies", function(ctx)
    return (services.npcs.count_allies(false) >= (1))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_family_coming", function(ctx)
    return (H.global_var_num("isherwood_family_coming") == 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_id_isherwood_family_coming", function(ctx)
    return (H.global_var_num("isherwood_family_coming") ~= 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_escaping_isherwood_family_coming_isherwood", function(ctx)
    return ((H.global_var_num("isherwood_family_coming") ~= 1) and H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1"))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_skywalker", function(ctx)
    return (("unclear" == (H.var_str("actor", H.u(ctx), ctx, "too_short_to_be_a_stormtrooper", ""))) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_tower_no", function(ctx)
    return ((H.var_num(H.u(ctx), "timer_barry_rescue") < 432000) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_tower_fresh1", function(ctx)
    return ((H.var_num(H.u(ctx), "timer_barry_rescue") > 432000) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_return_to_farm", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_knowledge_u_dont_know_about_farm", ""))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"))) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_isherwood_barry_return_to_farm_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_knowledge_u_thinking_about_farm", ""))) and (not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_BARRY_RETURN_TO_FARM"))) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_barry_ptsd_freakouts", function(ctx)
    return ((H.global_var_num("barry_PTSD_freakouts") >= 1) and ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry", function(ctx)
    return ((not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3))) and (not (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3))))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_2", function(ctx)
    return (H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3) or H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3) or H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3) or H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3))
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_line", function(ctx)
    return H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_1", 3)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_no_3", function(ctx)
    return H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_2", 3)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_no_2", function(ctx)
    return H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_3", 3)
end)

ccb.runtime.handler("dlg_cond_isherwood_barry_no", function(ctx)
    return H.char_near_om_location(H.npc(ctx), "barry_mi-go_scout_tower_4", 3)
end)

ccb.runtime.handler("dlg_cond_isherwood_carlos_topics_timer_carlos_has_anvil", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "carlos_has_anvil", ""))) and (H.time_since(H.global_var_num_opt("timer_carlos_has_anvil"), 1) <= 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_carlos_topics_timer_carlos_has_anvil_2", function(ctx)
    return (("yes" == (H.var_str("actor", H.npc(ctx), ctx, "carlos_has_anvil", ""))) and (H.time_since(H.global_var_num_opt("timer_carlos_has_anvil"), 1) > 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_3", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.global_var_num("isherwood_barry_rescued") ~= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_2", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.global_var_num("isherwood_barry_rescued") ~= 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_heard_about_chris_ideas", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.global_var_num("isherwood_barry_rescued") == 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_barry_rescued_4", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.global_var_num("isherwood_barry_rescued") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_heard_about_chris_ideas", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_npc_timer_thinking_about_plan_isherwood_barry", function(ctx)
    return ((H.global_var_num("npc_timer_thinking_about_plan") >= 3600) and (H.global_var_num("isherwood_barry_rescued") == 0))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_isherwood_family_coming_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("isherwood_family_coming") == 0) and (H.global_var_num("isherwood_barry_rescued") ~= 1) and (H.global_var_num("npc_isherwood_barry_rescue_attempts") >= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_isherwood_family_coming", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("isherwood_family_coming") == 1) and (H.global_var_num("isherwood_barry_rescued") ~= 1) and (H.global_var_num("npc_isherwood_barry_rescue_attempts") >= 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and (H.char_has_item(H.u(ctx), "armor_riot") or H.char_has_item(H.u(ctx), "helmet_riot") or H.char_has_item(H.u(ctx), "armor_riot_arm") or H.char_has_item(H.u(ctx), "armor_riot_leg")) and (H.global_var_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and ((H.global_var_num("isherwood_gear_retrival_armor_body_count") == 5) and (H.global_var_num("isherwood_gear_retrival_helmet_count") == 5) and (H.global_var_num("isherwood_gear_retrival_armor_arm_count") == 5) and (H.global_var_num("isherwood_gear_retrival_armor_leg_count") == 5)) and (H.global_var_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_gear_isherwood_gear_3", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_GEAR") and ((not (H.global_var_num("isherwood_gear_retrival_armor_body_count") >= 1)) and (not (H.global_var_num("isherwood_gear_retrival_helmet_count") >= 1)) and (not (H.global_var_num("isherwood_gear_retrival_armor_arm_count") >= 1)) and (not (H.global_var_num("isherwood_gear_retrival_armor_leg_count") >= 1))) and (H.global_var_num("isherwood_gear_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_isherwood_chris_1_get_wall_bags_isherwood_wall", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS") and H.char_has_items(H.u(ctx), "bag_canvas", 20, 0) and (H.global_var_num("isherwood_wall_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_migo_base_isherwood_barry_rescued_isherwood", function(ctx)
    return ((H.global_var_num("isherwood_barry_rescued") ~= 1) and (not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1"))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_count_allies", function(ctx)
    return (not (services.npcs.count_allies(false) >= (1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_isherwood_gear_status", function(ctx)
    return (H.global_var_num("isherwood_gear_status") < 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_isherwood_chris_1_get_wall", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS"))) and (H.global_var_num("isherwood_wall_status") < 1))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_4", function(ctx)
    return (H.char_has_item(H.u(ctx), "armor_riot") and (H.global_var_num("isherwood_gear_retrival_armor_body_count") < 5))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_3", function(ctx)
    return (H.char_has_item(H.u(ctx), "helmet_riot") and (H.global_var_num("isherwood_gear_retrival_helmet_count") < 5))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_2", function(ctx)
    return (H.char_has_item(H.u(ctx), "armor_riot_arm") and (H.global_var_num("isherwood_gear_retrival_armor_arm_count") < 5))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood", function(ctx)
    return (H.char_has_item(H.u(ctx), "armor_riot_leg") and (H.global_var_num("isherwood_gear_retrival_armor_leg_count") < 5))
end)

ccb.runtime.handler("dlg_cond_isherwood_eddie_sawmarshal_isherwood_eddie_marshaloff_convince", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.char_skill(H.u(ctx), "speech") >= 3))
end)

ccb.runtime.handler("dlg_cond_isherwood_eddie_sawmarshal_isherwood_eddie_marshaloff_goaway", function(ctx)
    return ((not (H.char_is_wearing(H.u(ctx), "badge_marshal"))) and (H.char_skill(H.u(ctx), "speech") < 3))
end)

ccb.runtime.handler("dlg_cond_isherwood_lisa_isherwood_chris_1_timer_chris_talked_to_lisa_2", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("timer_chris_talked_to_lisa") >= 3600))
end)

ccb.runtime.handler("dlg_cond_isherwood_lisa_isherwood_chris_1_timer_chris_talked_to_lisa", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and (H.global_var_num("timer_chris_talked_to_lisa") < 3600))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_chris_1_luke_retrieve_truck_isherwood", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "chris_planned_for_bomb", ""))) and ((not (H.char_has_mission(H.u(ctx), "MISSION_LUKE_RETRIEVE_TRUCK"))) and (H.global_var_num("isherwood_luke_truck_status") < 1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_chris_1_luke_retrieve_truck", function(ctx)
    return (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1") and ((not (H.char_has_mission(H.u(ctx), "MISSION_LUKE_RETRIEVE_TRUCK_EXPLOSIVES"))) and (H.global_var_num("isherwood_luke_truck_coming") < 1) and (H.global_var_num("isherwood_luke_truck_status") == 1)))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_luke_books2", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_did_luke_missions", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_saved_barry_isherwood", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_luke_isherwood_books"), 1) <= 604800) and (H.var_num(H.u(ctx), "timer_barry_rescue") <= 432000))
end)

ccb.runtime.handler("dlg_cond_isherwood_luke_isherwood_luke_books3", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_did_luke_missions", ""))) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "u_saved_barry_isherwood", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_luke_isherwood_books"), 1) > 604800) and (H.var_num(H.u(ctx), "timer_barry_rescue") > 432000))
end)

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements_line", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_blacksmith_wait") == 3)
end)

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements_no", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_blacksmith_wait") == 4)
end)

ccb.runtime.handler("dlg_cond_blacksmith_fabricate_measurements", function(ctx)
    return H.char_has_items(H.u(ctx), "FMCNote", math.floor(H.var_num(H.u(ctx), "number_artisans_blacksmith_armor_cost")), 0)
end)

ccb.runtime.handler("dlg_cond_blacksmith_armor_ready_line_blacksmith_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_armor"), 86400) >= (H.var_num(H.u(ctx), "number_artisans_blacksmith_wait") * 7))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_4", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) < 604800) and ("obrez" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_obrez_complete", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) > 604800) and ("obrez" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) < 604800) and ("pressin" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_pressin_complete", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) > 604800) and ("pressin" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_2", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) < 1209600) and ("LOUVERTURE" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_louverture_complete", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) > 1209600) and ("LOUVERTURE" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_prototype_ongoing_3", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) < 1209600) and ("DISORDER" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_prototype_blacksmith_disorder_complete", function(ctx)
    return ((H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_prototype"), 1) > 1209600) and ("DISORDER" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_u_current_project", ""))))
end)

ccb.runtime.handler("dlg_cond_blacksmith_weaponsmith_payment", function(ctx)
    return H.char_has_items(H.u(ctx), "FMCNote", math.floor(H.var_num(H.u(ctx), "number_artisans_blacksmith_weapon_cost")), 0)
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_confirm", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= H.var_num(H.u(ctx), "number_artisans_gunsmith_sum0"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_confirm_3", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= H.var_num(H.u(ctx), "number_artisans_gunsmith_sum1"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_confirm_2", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= H.var_num(H.u(ctx), "number_artisans_gunsmith_sum3"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_confirm_4", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= H.var_num(H.u(ctx), "number_artisans_gunsmith_sum5"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_services_gunsmith_bullet_pickup", function(ctx)
    return H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_gunsmith_services_gunsmith_convert_to_type", function(ctx)
    return (("yes" == (H.var_str("actor", H.u(ctx), ctx, "dialogue_artisans_gunsmith_knows_about_conversion", ""))) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_line_npc_lumbermill_merchant_intro", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "dialogue_first_meeting_talked_to_merchant") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_npc_lumbermill_merchant_intro", function(ctx)
    return (not H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "dialogue_first_meeting_talked_to_merchant") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_intro_lumbermill_fabricate", function(ctx)
    return (not H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "timer_fabricate_waiting") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_merchant_intro_lumbermill_fabricate_finished", function(ctx)
    return H.truthy((H.var_exists("actor", H.npc(ctx), ctx, "timer_fabricate_waiting") and 1 or 0))
end)

ccb.runtime.handler("dlg_cond_ranch_doctor_bionics_line_ranch_doctor_bionics_dunno", function(ctx)
    return H.char_has_bionic(H.u(ctx), "ANY")
end)

ccb.runtime.handler("dlg_cond_ranch_doctor_bionics_ranch_doctor_bionics_dunno", function(ctx)
    return (not (H.char_has_bionic(H.u(ctx), "ANY")))
end)

ccb.runtime.handler("dlg_cond_tacoma_pablo_2_tacoma_pablo_bakery_rootcellar1", function(ctx)
    return ((H.char_skill(H.u(ctx), "survival") >= 4) and (H.char_skill(H.u(ctx), "fabrication") >= 4) and ("known" == (H.var_str("actor", H.u(ctx), ctx, "rootcellar_tacoma_bakery", ""))) and (not ("helped" == (H.var_str("actor", H.npc(ctx), ctx, "rootcellar_tacoma_bakery", "")))))
end)

ccb.runtime.handler("dlg_act_isherwood_barry", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_barry_rescue", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_barry_tower_fresh2_on_enter_barry_ptsd_freakouts", function(ctx)
    H.set_var("global", nil, ctx, "barry_PTSD_freakouts", (H.global_var_num("barry_PTSD_freakouts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_the_isherwoods_on_enter_npc_timer", function(ctx)
    H.set_var("global", nil, ctx, "npc_timer_thinking_about_plan", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_isherwood_family_coming", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 1)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_isherwood_family_coming_2", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 0)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_3", function(ctx)
    H.consume_item(H.u(ctx), "armor_riot", 1, 0)
    H.set_var("global", nil, ctx, "isherwood_gear_retrival_armor_body_count", (H.global_var_num("isherwood_gear_retrival_armor_body_count")) + 1)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_gear", function(ctx)
    H.consume_item(H.u(ctx), "helmet_riot", 1, 0)
    H.set_var("global", nil, ctx, "isherwood_gear_retrival_helmet_count", (H.global_var_num("isherwood_gear_retrival_helmet_count")) + 1)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_2", function(ctx)
    H.consume_item(H.u(ctx), "armor_riot_arm", 1, 0)
    H.set_var("global", nil, ctx, "isherwood_gear_retrival_armor_arm_count", (H.global_var_num("isherwood_gear_retrival_armor_arm_count")) + 1)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan_gear_turn_over_isherwood_4", function(ctx)
    H.consume_item(H.u(ctx), "armor_riot_leg", 1, 0)
    H.set_var("global", nil, ctx, "isherwood_gear_retrival_armor_leg_count", (H.global_var_num("isherwood_gear_retrival_armor_leg_count")) + 1)
end)

ccb.runtime.handler("dlg_act_isherwood_lisa_join_rescue_isherwood_lisa_coming", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_lisa_coming", 1)
end)

ccb.runtime.handler("dlg_act_blacksmith_coop_about_blacksmith_bought_coop", function(ctx)
    H.receive_item(H.u(ctx), "id_artisan_member", 1, nil)
    local _u126, _n127 = H.u(ctx), H.npc(ctx)
    if _u126 and _n127 then services.characters.set_faction_relationship(_u126, _n127, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_blacksmith_services_blacksmith_bought_coop", function(ctx)
    H.receive_item(H.u(ctx), "id_artisan_member", 1, nil)
    local _u128, _n129 = H.u(ctx), H.npc(ctx)
    if _u128 and _n129 then services.characters.set_faction_relationship(_u128, _n129, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_4", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_thickness", 1.2)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_armor_cost", 350)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_thickness", 2)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_armor_cost", 400)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_blacksmith_fabricate_type_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_thickness", 4)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_armor_cost", 500)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_blacksmith_fabricate_type", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_thickness", 6)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_armor_cost", 600)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_wait", 3)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_wait", 4)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_type_blacksmith_fabricate_measurements", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_wait", 5)
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_measurements_2", function(ctx)
    H.transfer_item(H.u(ctx), H.npc(ctx), "FMCNote", H.var_num(H.u(ctx), "number_artisans_blacksmith_armor_cost"))
end)

ccb.runtime.handler("dlg_act_blacksmith_fabricate_measurements", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_armor", services.turn())
    H.assign_activity(H.u(ctx), "ACT_MEASURE", 600)
end)

ccb.runtime.handler("dlg_act_blacksmith_armor_ready_blacksmith_services", function(ctx)
    local switch_val = H.var_num(H.u(ctx), "number_artisans_blacksmith_wait")
    if switch_val == 3 then
        local switch_val_2 = H.var_num(H.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            H.receive_item(H.u(ctx), "hc_chainmail_suit", 1, nil)
        elseif switch_val_2 == 2 then
            H.receive_item(H.u(ctx), "armor_hc_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            H.receive_item(H.u(ctx), "armor_hc_plate", 1, nil)
        elseif switch_val_2 == 6 then
            H.receive_item(H.u(ctx), "armor_hc_heavyplate", 1, nil)
        end
    elseif switch_val == 4 then
        local switch_val_2 = H.var_num(H.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            H.receive_item(H.u(ctx), "qt_chainmail_suit", 1, nil)
        elseif switch_val_2 == 2 then
            H.receive_item(H.u(ctx), "armor_qt_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            H.receive_item(H.u(ctx), "armor_qt_plate", 1, nil)
        elseif switch_val_2 == 6 then
            H.receive_item(H.u(ctx), "armor_qt_heavyplate", 1, nil)
        end
    elseif switch_val == 5 then
        local switch_val_2 = H.var_num(H.u(ctx), "number_artisans_blacksmith_thickness")
        if switch_val_2 == 1.2 then
            H.receive_item(H.u(ctx), "armor_nomad_chainmail", 1, nil)
        elseif switch_val_2 == 2 then
            H.receive_item(H.u(ctx), "armor_nomad_lightplate", 1, nil)
        elseif switch_val_2 == 4 then
            H.receive_item(H.u(ctx), "armor_nomad_plate", 1, nil)
        elseif switch_val_2 == 6 then
            H.receive_item(H.u(ctx), "armor_nomad_heavyplate", 1, nil)
        end
    end
end)

ccb.runtime.handler("dlg_act_blacksmith_prototype_exodii_blacksmith_prototype_exodii_items", function(ctx)
    H.consume_item(H.u(ctx), "exodii_ac_kit", 1, 0)
    H.consume_item(H.u(ctx), "exodii_wire_kit", 1, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_obrez_blacksmith_services", function(ctx)
    H.consume_item(H.u(ctx), "mosin44", 1, 0)
    H.consume_item(H.u(ctx), "FMCNote", 50, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_blacksmith_services", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_prototype", services.turn())
end)

ccb.runtime.handler("dlg_act_blacksmith_obrez_blacksmith_services_2", function(ctx)
    H.consume_item(H.u(ctx), "mosin91_30", 1, 0)
    H.consume_item(H.u(ctx), "FMCNote", 50, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_obrez_complete_blacksmith_services", function(ctx)
    H.receive_item(H.u(ctx), "obrez", 1, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_pressin_blacksmith_services_2", function(ctx)
    H.consume_item(H.u(ctx), "walther_ppk", 1, 0)
    H.consume_item(H.u(ctx), "switchblade", 1, 0)
    H.consume_item(H.u(ctx), "FMCNote", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_pressin_blacksmith_services", function(ctx)
    H.consume_item(H.u(ctx), "lws32", 1, 0)
    H.consume_item(H.u(ctx), "switchblade", 1, 0)
    H.consume_item(H.u(ctx), "FMCNote", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_pressin_complete_blacksmith_services", function(ctx)
    H.receive_item(H.u(ctx), "pressin", 1, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_louverture_blacksmith_services", function(ctx)
    H.consume_item(H.u(ctx), "flamethrower", 1, 0)
    H.consume_item(H.u(ctx), "mace", 1, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_louverture_complete_blacksmith_services", function(ctx)
    H.receive_item(H.u(ctx), "louverture", 1, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_disorder_blacksmith_services", function(ctx)
    H.consume_item(H.u(ctx), "hammer_sledge", 1, 0)
    H.consume_item(H.u(ctx), "FMCNote", 80, 0)
    H.consume_item(H.u(ctx), "22_lr", 20, 0)
end)

ccb.runtime.handler("dlg_act_blacksmith_disorder_complete_blacksmith_services", function(ctx)
    H.receive_item(H.u(ctx), "pulverizer", 1, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_steel_blacksmith_weaponsmith_payment", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_cost", (H.var_num(H.u(ctx), "number_artisans_blacksmith_weapon_cost")) + (50))
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_blacksmith_weapon_wait", (H.var_num(H.u(ctx), "number_artisans_blacksmith_weapon_wait")) + (2))
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_payment", function(ctx)
    H.transfer_item(H.u(ctx), H.npc(ctx), "FMCNote", H.var_num(H.u(ctx), "number_artisans_blacksmith_weapon_cost"))
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_payment_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_weapon", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_4", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) - (H.var_num(H.u(ctx), "number_artisans_gunsmith_sum0")))
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", 6)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) - (H.var_num(H.u(ctx), "number_artisans_gunsmith_sum1")))
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", 24)
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) - (H.var_num(H.u(ctx), "number_artisans_gunsmith_sum3")))
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", (3 * 24))
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_confirm_3", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_credit", (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit")) - (H.var_num(H.u(ctx), "number_artisans_gunsmith_sum5")))
    H.set_var("actor", H.u(ctx), ctx, "number_artisans_gunsmith_wait", (5 * 24))
    H.set_var("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds", services.turn())
end)

ccb.runtime.handler("dlg_act_npc_lumbermill_merchant_npc_lumbermill_merchant_intro", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "dialogue_first_meeting_talked_to_merchant", H.global_var_num("yes"))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_2", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 10, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 5, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_3", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 4, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_4", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 3, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_6", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 2, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glasses back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_none_5", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 1, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("Thanks for bringing the glass back.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_5", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> sets a glass of water on the counter.")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_beer_bottle_glass", function(ctx)
    local _n183, _u184 = H.npc(ctx), H.u(ctx)
    if _n183 and _u184 then
        local _pay185 = services.trade.pay(_n183, _u184, 800)
        if _pay185.ok and _pay185.value == true then
            H.receive_item(_u184, "beer", 2, "bottle_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap", function(ctx)
    local _n186, _u187 = H.npc(ctx), H.u(ctx)
    if _n186 and _u187 then services.trade.pay(_n186, _u187, 1200) end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_3", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> sets a shot and a token on the counter…")))
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_2", function(ctx)
    local _n188, _u189 = H.npc(ctx), H.u(ctx)
    if _n188 and _u189 then services.trade.pay(_n188, _u189, 1200) end
end)

ccb.runtime.handler("dlg_act_ranch_barkeep_tap_4", function(ctx)
    local _n190, _u191 = H.npc(ctx), H.u(ctx)
    if _n190 and _u191 then services.trade.pay(_n190, _u191, 1500) end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer", function(ctx)
    local _n192 = H.npc(ctx)
    if _n192 then services.npcs.open_companion_missions(_n192, "COMMUNE CROPS") end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_purchase_field", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> jots your name down on a ledger and yells out to nearby laborers to begin plowing your new field.")))
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_upgrade_fence", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("After counting your money, <npc_name> directs a nearby laborer to begin constructing a fence around your plot…")))
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_ask_convert_field_none", function(ctx)
    H.lose_trait(H.npc(ctx), "NPC_CONSTRUCTION_LEV_1")
    H.lose_trait(H.npc(ctx), "NPC_CONSTRUCTION_LEV_2")
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_ask_convert_field_none_2", function(ctx)
    H.lose_trait(H.npc(ctx), "NPC_CONSTRUCTION_LEV_1")
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_plant_seeds", function(ctx)
    local _n193 = H.npc(ctx)
    if _n193 then services.npcs.open_companion_missions(_n193, "PLANT FIELD") end
end)

ccb.runtime.handler("dlg_act_ranch_crop_overseer_field_harvest_plants", function(ctx)
    local _n194 = H.npc(ctx)
    if _n194 then services.npcs.open_companion_missions(_n194, "HARVEST FIELD") end
end)

ccb.runtime.handler("dlg_act_ranch_doctor", function(ctx)
    H.consume_item(H.u(ctx), "makeshift_crutches", 1, 0)
    ccb.presentation.notice(ctx:expand_text(services.translate("These will have to do…")))
end)

ccb.runtime.handler("dlg_act_ranch_doctor_aid_ranch_doctor_aid_done_2", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 80, 0)
end)

ccb.runtime.handler("dlg_act_ranch_doctor_aid_ranch_doctor_aid_done", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 200, 0)
end)

ccb.runtime.handler("dlg_act_ranch_foreman", function(ctx)
    local _n195 = H.npc(ctx)
    if _n195 then services.npcs.open_companion_missions(_n195, "FOREMAN") end
end)

ccb.runtime.handler("dlg_act_ranch_foreman_ranch_foreman_nunez", function(ctx)
    H.find_and_store_loc(H.u(ctx), ctx, "actor", "tacoma_nunez_trailer_arrive", nil, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_ranch_foreman_prospectus", function(ctx)
    H.receive_item(H.u(ctx), "commune_prospectus", 1, nil)
end)

ccb.runtime.handler("dlg_act_ranch_foreman_bartender_done_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 75, nil)
end)

ccb.runtime.handler("dlg_act_ranch_foreman_doctor_done_on_enter", function(ctx)
    H.receive_item(H.u(ctx), "FMCNote", 25, nil)
end)

ccb.runtime.handler("dlg_act_ranch_nurse_aid_ranch_nurse_aid_done_2", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 40, 0)
end)

ccb.runtime.handler("dlg_act_ranch_nurse_aid_ranch_nurse_aid_done", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 100, 0)
end)

ccb.runtime.handler("dlg_act_ranch_scavenger_1_hire", function(ctx)
    local _n196 = H.npc(ctx)
    if _n196 then services.npcs.open_companion_missions(_n196, "SCAVENGER") end
end)

ccb.runtime.handler("dlg_act_ranch_scavenger_anesthetic_for_doctor_ranch_scavenger_1", function(ctx)
    local _n197 = H.npc(ctx)
    if _n197 then services.npcs.open_companion_missions(_n197, "SCAVENGER") end
end)

ccb.runtime.handler("dlg_act_ranch_woodcutter_hire_3", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 800, 0)
end)

ccb.runtime.handler("dlg_act_ranch_woodcutter_hire", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> drops the logs off in the garage…")))
end)

ccb.runtime.handler("dlg_act_ranch_woodcutter_hire_2", function(ctx)
    H.consume_item(H.u(ctx), "FMCNote", 4800, 0)
end)

ccb.runtime.handler("dlg_cond_isherwood_family_duplicates_line", function(ctx)
    return H.follower_present(H.npc(ctx), "NC_ISHERWOOD_BARRY")
end)

ccb.runtime.handler("dlg_cond_isherwood_family_duplicates_isherwood_family_coming", function(ctx)
    return ((H.global_var_num("isherwood_family_coming") == 1) and ("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_meeting_barry_following", ""))))
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan2_isherwood_gear_status", function(ctx)
    return (H.global_var_num("isherwood_gear_status") < 1)
end)

ccb.runtime.handler("dlg_cond_isherwood_chris_rescue_barry_plan2_isherwood_chris_1_get_wall", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "MISSION_ISHERWOOD_CHRIS_1_GET_WALL_BAGS"))) and (H.global_var_num("isherwood_wall_status") < 1))
end)

ccb.runtime.handler("dlg_cond_blacksmith_weapon_ready_line_blacksmith_services", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_weapon"), 86400) >= H.var_num(H.u(ctx), "number_artisans_blacksmith_weapon_wait"))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_from_type_joined", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") ~= 0)
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_from_type_gunsmith_convert_to_type", function(ctx)
    return ((H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") > 0) and (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "timer_artisans_u_waiting_on_rounds") and 1 or 0))))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_line", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") == 0)
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_11", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (55 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_9", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (77 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_2", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (33 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_10", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (22 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (25 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_13", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (28 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_5", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (12 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_16", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (38 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_12", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (30 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_17", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (14 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_3", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (16 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_14", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (27 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_4", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (24 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_6", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (26 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_7", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (52 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_8", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (58 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_15", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (154 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_convert_to_type_gunsmith_convert_confirm_18", function(ctx)
    return (H.var_num(H.u(ctx), "number_artisans_gunsmith_credit") >= (231 / 2))
end)

ccb.runtime.handler("dlg_cond_gunsmith_bullet_pickup_line", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "timer_artisans_u_waiting_on_rounds"), 3600) >= H.var_num(H.u(ctx), "number_artisans_gunsmith_wait"))
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_8", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_price") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_6", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_2x4") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_plank_short") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_4", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_plank_long") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_5", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wooden_post") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_9", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wooden_post_short") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_10", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wooden_post_long") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_7", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wood_panel") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_2", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wood_sheet") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_11", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_wood_beam") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_joined_3", function(ctx)
    return (H.var_num(H.npc(ctx), "number_fabricate_log") ~= 0)
end)

ccb.runtime.handler("dlg_cond_lumbermill_fabricate_finished_line", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "timer_fabricate_waiting"), 86400) >= H.var_num(H.npc(ctx), "number_fabricate_wait"))
end)

ccb.runtime.handler("dlg_cond_npc_lumbermill_logger_intro_friend_conversation", function(ctx)
    return ((H.npc_mood_read(H.u(ctx), "trust") >= 2) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_first_meeting_talked_to_logger", ""))))
end)

ccb.runtime.handler("dlg_act_isherwood_family_duplicates_barry_travelling_home_barry", function(ctx)
    H.set_var("global", nil, ctx, "barry_travelling_home", 1)
    do for _, _uid in ipairs({ "BARRY_MISSION" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_BARRY_TELEPORT_HOME" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
    H.eoc_loc_var(H.u(ctx), ctx, "global", "isherwood_mission_success_return_map", { terrain = "horse_farm_isherwood_13" }, { z = 0 }, { kind = "furniture", id = H.safe_id("furniture", "f_chair") }, { min_radius = 0, max_radius = 0, target_max_radius = 30 }, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "isherwood_mission_success_return_map", { force = true })
    H.eoc_spawn_item(H.u(ctx), "hsurvivor_jumpsuit", 1, false, false, nil)
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_isherwood_family_coming_isherwood", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 0)
    H.run_eoc("isherwood_mission_initialization_eoc", ctx, nil, nil, nil)
    H.set_var("global", nil, ctx, "npc_isherwood_barry_rescue_attempts", (H.global_var_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_on_enter_timer_chris", function(ctx)
    H.set_var("global", nil, ctx, "timer_chris_talked_to_lisa", services.turn())
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_isherwood_family_2", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 0)
    do local _t = math.max(1, 3600); if services.characters then ccb.tasks.after(_t, "eoc:isherwood_mission_lisa_coming", nil) end end
    H.run_eoc("isherwood_mission_initialization_eoc", ctx, nil, nil, nil)
    H.set_var("global", nil, ctx, "npc_isherwood_barry_rescue_attempts", (H.global_var_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_take_lisa2_isherwood_family_coming", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 0)
    do local _t = math.max(1, 3600); if services.characters then ccb.tasks.after(_t, "eoc:isherwood_mission_lisa_coming", nil) end end
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_plan2_isherwood_family_coming", function(ctx)
    H.set_var("global", nil, ctx, "isherwood_family_coming", 1)
    H.run_eoc("isherwood_mission_initialization_eoc", ctx, nil, nil, nil)
    H.set_var("global", nil, ctx, "npc_isherwood_barry_rescue_attempts", (H.global_var_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_isherwood_chris_rescue_barry_chris_try_again_isherwood_mission", function(ctx)
    H.run_eoc("isherwood_mission_initialization_eoc", ctx, nil, nil, nil)
    H.set_var("global", nil, ctx, "npc_isherwood_barry_rescue_attempts", (H.global_var_num("npc_isherwood_barry_rescue_attempts")) + (1))
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_9", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "mace", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_8", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "warhammer", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_5", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "steel_staff", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_2", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "battleaxe", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_15", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "longsword", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_10", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "nodachi", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_7", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "zweihander", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_14", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "arming_sword", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_13", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "broadsword", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_11", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "cavalry_sabre", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_3", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "cutlass", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_16", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "katana", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_4", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "wakizashi", ["cost"] = 170, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_17", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "kukri", ["cost"] = 150, ["wait"] = 2 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_12", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "estoc", ["cost"] = 250, ["wait"] = 4 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "rapier", ["cost"] = 200, ["wait"] = 3 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weaponsmith_blacksmith_weapon_choose_type_name_6", function(ctx)
    H.run_eoc("EOC_blacksmith_weapon_choose_type", ctx, { ["name"] = "knife_trench", ["cost"] = 70, ["wait"] = 2 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_blacksmith_weapon_ready_blacksmith_weapon_cleanup", function(ctx)
    H.eoc_spawn_item(H.u(ctx), H.var_str("actor", H.u(ctx), ctx, "general_artisans_blacksmith_weapon", ""), 1, false, false, nil)
    H.run_eoc("EOC_blacksmith_weapon_cleanup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_65", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "223", ["coeff"] = 48 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_32", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_28", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556_incendiary", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_22", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556_mk262", ["coeff"] = 52 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_5", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556_mk318", ["coeff"] = 52 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_13", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556_m855a1", ["coeff"] = 56 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_50", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "556_m995", ["coeff"] = 70 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_23", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "308", ["coeff"] = 65 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_36", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "762_51", ["coeff"] = 70 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_62", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "762_51_incendiary", ["coeff"] = 70 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_14", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "762_51_m993", ["coeff"] = 90 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_60", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "300blk_ss", ["coeff"] = 30 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "300blk", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_49", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "9mm", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_26", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "9mmfmj", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_52", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "9mmP", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_31", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "9mmP2", ["coeff"] = 26 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_43", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "22_lr", ["coeff"] = 10 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_29", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "22_fmj", ["coeff"] = 11 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_59", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "545", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_30", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "545_ap", ["coeff"] = 70 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_20", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "762_jhp", ["coeff"] = 80 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_54", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "762_m87", ["coeff"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_48", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "shot_bird", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_42", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "shot_00", ["coeff"] = 35 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_53", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "shot_slug", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_33", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "40sw", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_61", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "40fmj", ["coeff"] = 26 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_47", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "44magnum", ["coeff"] = 30 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_57", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "44fmj", ["coeff"] = 35 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_6", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "45_jhp", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_35", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "45_acp", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_12", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "45_super", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_11", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "380_JHP", ["coeff"] = 13 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_58", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "380_FMJ", ["coeff"] = 13 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_55", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "380_p", ["coeff"] = 15 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_15", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "57mm_ss", ["coeff"] = 15 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_56", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "57mm_lf", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_24", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "57mm", ["coeff"] = 30 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_66", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "10mm_jhp", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_19", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "10mm_fmj", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_63", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "10mmP", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_10", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "38_special", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_4", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "38_fmj", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_67", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "38_special_p", ["coeff"] = 24 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_7", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "357sig_jhp", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_64", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "357sig_fmj", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_40", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "357mag_jhp", ["coeff"] = 23 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_18", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "357mag_fmj", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_51", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "460sw", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_17", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "500_Magnum", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_34", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "270win_jsp", ["coeff"] = 48 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_25", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "300_winmag", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_45", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "458wm", ["coeff"] = 80 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_8", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "454_Casull", ["coeff"] = 48 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_9", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "3006_jsp", ["coeff"] = 48 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_3", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "3006", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_44", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "3006_incendiary", ["coeff"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_46", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "3006fmj", ["coeff"] = 53 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_27", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "410shot_bird", ["coeff"] = 15 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_21", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "410shot_000", ["coeff"] = 20 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_39", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "410shot_slug", ["coeff"] = 30 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_38", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "50bmg", ["coeff"] = 140 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_41", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "50_incendiary", ["coeff"] = 140 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_16", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "50match", ["coeff"] = 140 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_2", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "50ss", ["coeff"] = 210 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_from_type_gunsmith_source_item_37", function(ctx)
    H.run_eoc("EOC_gunsmith_source", ctx, { ["item"] = "50_mk211", ["coeff"] = 210 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_21", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_556", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_20", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_762_51", ["coeff"] = 77 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_8", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_300blk", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_26", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_300blk_ss", ["coeff"] = 33 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_16", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_9mm", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_25", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_9mmfmj", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_17", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_9mmP2", ["coeff"] = 28 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "22_fmj", ["coeff"] = 12 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_3", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_545", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_10", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_545_ap", ["coeff"] = 77 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_28", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_shot_bird", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_34", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_shot_00", ["coeff"] = 38 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_6", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_shot_slug", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_36", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_shot_dragon", ["coeff"] = 30 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_18", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_40sw", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_7", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_40fmj", ["coeff"] = 28 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_29", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_44magnum", ["coeff"] = 33 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_5", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_44fmj", ["coeff"] = 38 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_35", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_45_jhp", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_14", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_45_acp", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_38", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_45_super", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_4", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_380_JHP", ["coeff"] = 14 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_12", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_380_FMJ", ["coeff"] = 14 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_37", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_380_p", ["coeff"] = 16 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_22", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_57mm", ["coeff"] = 33 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_30", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_10mm_jhp", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_15", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_10mm_fmj", ["coeff"] = 25 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_27", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_10mmP", ["coeff"] = 27 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_11", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_38_special", ["coeff"] = 22 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_19", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_38_fmj", ["coeff"] = 24 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_32", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_38_special_p", ["coeff"] = 26 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_33", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_270win_jsp", ["coeff"] = 52 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_13", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_270win_fmj", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_24", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_300_winmag", ["coeff"] = 55 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_31", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_3006_jsp", ["coeff"] = 52 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_2", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_3006fmj", ["coeff"] = 58 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_23", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_50bmg", ["coeff"] = 154 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_convert_to_type_gunsmith_target_item_9", function(ctx)
    H.run_eoc("EOC_gunsmith_target", ctx, { ["item"] = "reloaded_50ss", ["coeff"] = 231 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_gunsmith_bullet_pickup_gunsmith_cleanup", function(ctx)
    H.eoc_spawn_item(H.u(ctx), H.var_str("actor", H.u(ctx), ctx, "general_artisans_gunsmith_ammo", ""), math.ceil((H.var_num(H.u(ctx), "number_artisans_gunsmith_wait") * 8.333)), false, false, nil)
    H.run_eoc("EOC_gunsmith_cleanup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_6", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "2x4", ["max"] = 200 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_4", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "plank_short", ["max"] = 200 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_3", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "plank_long", ["max"] = 200 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_10", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wooden_post", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wooden_post_short", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_9", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wooden_post_long", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_2", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wood_panel", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_8", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wood_sheet", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_5", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "wood_beam", ["max"] = 50 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_order_name_7", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_order", ctx, { ["name"] = "log", ["max"] = 100 }, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_lumbermill_fabricate_cleanup", function(ctx)
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_cleanup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_file", function(ctx)
    local _n93, _u94 = H.npc(ctx), H.u(ctx)
    if _n93 and _u94 then
        local _pay95 = services.trade.pay(_n93, _u94, math.floor((H.var_num(H.npc(ctx), "number_fabricate_price") * 100)))
        if _pay95.ok and _pay95.value == true then
            H.receive_item(_u94, "file", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_lumbermill_fabricate_finished_name_item_v_item", function(ctx)
    do
        local _arr = { "2x4", "plank_short", "plank_long", "wooden_post", "wooden_post_short", "wooden_post_long", "wood_panel", "wood_sheet", "wood_beam", "log" }
        for _, _v in ipairs(_arr) do
            H.set_var("context", nil, ctx, "name", _v)
            H.set_var("context", nil, ctx, "item", ctx:expand_text("n_number_fabricate_<context_val:name>"))
            if H.global_var_num("v_item") ~= 0 then
                H.eoc_spawn_item(H.u(ctx), H.var_str("context", nil, ctx, "name", ""), (tonumber(H.resolve_var_get(ctx, (H.resolve_var_get(ctx, "item", false) or (ctx and ctx:get("item"))), false)) or 0), false, false, nil)
            end
        end
    end
    H.run_eoc("EOC_LUMBERMILL_FABRICATE_cleanup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_ranch_barber_ranch_barber_cut", function(ctx)
    H.transfer_item(H.u(ctx), H.npc(ctx), "FMCNote", 3)
end)

ccb.runtime.handler("dlg_act_ranch_barber_ranch_barber_cut_2", function(ctx)
    H.transfer_item(H.u(ctx), H.npc(ctx), "FMCNote", 6)
end)
