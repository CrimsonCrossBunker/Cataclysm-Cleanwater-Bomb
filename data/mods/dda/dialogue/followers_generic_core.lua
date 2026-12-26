local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_ally_tutorial_trial", function(ctx)
    return ((dlg.char_need(dlg.npc(ctx), "thirst") > (80)) or (dlg.char_need(dlg.npc(ctx), "hunger") > (160)) or (dlg.char_need(dlg.npc(ctx), "sleepiness") > (191)) or dlg.has_effect(dlg.npc(ctx), "asked_to_hint", nil, nil) or (((dlg.char_snap(dlg.u(ctx)) or {}).movement or {}).driving == true) or (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_friend_2", function(ctx)
    return ((dlg.npc_snap(dlg.npc(ctx)) or {}).has_assigned_camp == true)
end)

ccb.runtime.handler("dlg_cond_ally_social_friend_conversation", function(ctx)
    return ((((dlg.char_snap(dlg.u(ctx)) or {}).environment or {}).safe_space == true) and (dlg.has_flag(dlg.npc(ctx), "BG_SURVIVAL_STORY") or dlg.has_flag(dlg.npc(ctx), "BG_OTHER_SURVIVORS_STORY") or (dlg.has_trait(dlg.npc(ctx), "NPC_STATIC_NPC") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_friend_conversation_2", function(ctx)
    return (((dlg.char_snap(dlg.u(ctx)) or {}).environment or {}).safe_space == true)
end)

ccb.runtime.handler("dlg_cond_ally_social_conversation_danger", function(ctx)
    return (not (((dlg.char_snap(dlg.u(ctx)) or {}).environment or {}).safe_space == true))
end)

ccb.runtime.handler("dlg_cond_goto_location_line", function(ctx)
    return (((dlg.char_snap(dlg.npc(ctx)) or {}).travel or {}).has_path == true)
end)

local FOLLOWER_GROUP_1 = {
    { "dlg_cond_wake_up_yes", "sleepiness", 575 },
    { "dlg_cond_shared_no_4", "sleepiness", 191 },
    { "dlg_cond_shared_no_3", "thirst", 80 },
    { "dlg_cond_shared_no_2", "hunger", 160 },
}
for _, entry in ipairs(FOLLOWER_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.char_need(dlg.npc(ctx), entry[2]) > (entry[3]))
    end)
end

ccb.runtime.handler("dlg_cond_stranger_scared_stranger_neutral", function(ctx)
    return ((services.inventory.weapon_state(dlg.u(ctx)).value or {}).armed == true and (services.inventory.weapon_state(dlg.u(ctx)).value or {}).can_stow == true)
end)

ccb.runtime.handler("dlg_cond_shared_2", function(ctx)
    return ((services.inventory.weapon_state(dlg.u(ctx)).value or {}).armed == true and (services.inventory.weapon_state(dlg.u(ctx)).value or {}).can_drop == true)
end)

ccb.runtime.handler("dlg_cond_mission_inquire", function(ctx)
    return ((services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "incomplete").value == true) and ((services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_ASSASSINATE").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_KILL_MONSTER").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_KILL_MONSTER_SPEC").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_KILL_MONSTER_TYPE").value == true)))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_6", function(ctx)
    return ((services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true) and ((services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_ITEM").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_ANY_ITEM").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_ITEM_GROUP").value == true)))
end)

local FOLLOWER_GROUP_2 = {
    { "dlg_cond_mission_inquire_mission_success_4", "MGOAL_GO_TO_TYPE" },
    { "dlg_cond_mission_inquire_mission_success_7", "MGOAL_TALK_TO_NPC" },
    { "dlg_cond_mission_inquire_mission_success_9", "MGOAL_FIND_MONSTER" },
    { "dlg_cond_mission_inquire_mission_success_8", "MGOAL_ASSASSINATE" },
    { "dlg_cond_mission_inquire_mission_success_3", "MGOAL_KILL_MONSTER" },
    { "dlg_cond_mission_inquire_mission_success_10", "MGOAL_COMPUTER_TOGGLE" },
}
for _, entry in ipairs(FOLLOWER_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(dlg.npc(ctx), entry[2]).value == true))
    end)
end

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_5", function(ctx)
    return (((services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_GO_TO").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_NPC").value == true)) and (services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success", function(ctx)
    return (((services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_KILL_MONSTER_SPEC").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_KILL_MONSTER_TYPE").value == true)) and (services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_2", function(ctx)
    return ((services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_RECRUIT_NPC").value == true) and (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_RECRUIT_NPC_CLASS").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_none", function(ctx)
    return (((services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_ITEM").value == true) or (services.npcs.missions.selected_has_goal(dlg.npc(ctx), "MGOAL_FIND_ANY_ITEM").value == true)) and (services.npcs.missions.selected_condition(dlg.npc(ctx), dlg.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_shared_line_3", function(ctx)
    return (((dlg.char_snap(dlg.u(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_shared_no", function(ctx)
    return (((dlg.char_snap(dlg.npc(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_leader_how_much_further", function(ctx)
    return (((dlg.char_snap(dlg.npc(ctx)) or {}).travel or {}).has_path == true)
end)

ccb.runtime.handler("dlg_cond_stole_item", function(ctx)
    return (services.inventory.has_stolen_from(dlg.u(ctx), dlg.npc(ctx)).value == true)
end)

ccb.runtime.handler("dlg_cond_stole_item_2", function(ctx)
    return (not (services.inventory.has_stolen_from(dlg.u(ctx), dlg.npc(ctx)).value == true))
end)

ccb.runtime.handler("dlg_cond_friend_chat_choices", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 100)
end)

ccb.runtime.handler("dlg_cond_meteorologist_1_trial", function(ctx)
    return (dlg.time_since(dlg.var_num_opt(dlg.npc(ctx), "time_mission_meteorologist_wait"), 1) >= 172800)
end)

ccb.runtime.handler("dlg_cond_meteorologist_safety_lead_meteorologist_safety_done", function(ctx)
    return (dlg.at_om_location(dlg.npc(ctx), "FACTION_CAMP_ANY") or dlg.at_om_location(dlg.npc(ctx), "evac_center_18") or dlg.at_om_location(dlg.npc(ctx), "robofachq_surface_entrance"))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize_3", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 1) and (not ("isherwood" == (dlg.var_str(dlg.npc(ctx), "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize_2", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 2) and (not ("chem_chabin" == (dlg.var_str(dlg.npc(ctx), "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 3) and (not ("cowboy" == (dlg.var_str(dlg.npc(ctx), "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_rc_john_bailey_teach_line_npc_john_bailey_taught", function(ctx)
    return (dlg.global_num("npc_John_Bailey_taught") <= 3)
end)

ccb.runtime.handler("dlg_cond_caravan_refugee_b_text_when", function(ctx)
    return true
end)

ccb.runtime.handler("dlg_cond_liam_opinions_line", function(ctx)
    return (dlg.var_num(dlg.u(ctx), "hub01_completed_missions") >= 1)
end)

ccb.runtime.handler("dlg_cond_liam_opinions_mission_robofac_intercom_robot_sm_1_liam", function(ctx)
    return ((dlg.char_skill(dlg.npc(ctx), "mechanics") >= 5) or (dlg.char_skill(dlg.npc(ctx), "electronics") >= 5))
end)

ccb.runtime.handler("dlg_cond_liam_opinions_mission_robofac_intercom_robot_sm_1_liam_2", function(ctx)
    return (not ((dlg.char_skill(dlg.npc(ctx), "mechanics") >= 5) or (dlg.char_skill(dlg.npc(ctx), "electronics") >= 5)))
end)

ccb.runtime.handler("dlg_act_stole_item_success_keeping_item", function(ctx)
    local _n36 = dlg.npc(ctx)
    if _n36 then services.npcs.add_faction_rep(_n36, -2) end
end)

ccb.runtime.handler("dlg_act_stole_item_failure", function(ctx)
    local _n37 = dlg.npc(ctx)
    if _n37 then services.npcs.add_faction_rep(_n37, -75) end
end)

ccb.runtime.handler("dlg_act_stole_item_success_allow_keep_item", function(ctx)
    local _n38 = dlg.npc(ctx)
    if _n38 then services.npcs.add_faction_rep(_n38, -1) end
end)

ccb.runtime.handler("dlg_act_stole_item_failure_disallow_keep_item", function(ctx)
    local _n39 = dlg.npc(ctx)
    if _n39 then services.npcs.add_faction_rep(_n39, -15) end
end)

ccb.runtime.handler("dlg_act_stole_item", function(ctx)
    local _n40 = dlg.npc(ctx)
    if _n40 then services.npcs.add_faction_rep(_n40, -5) end
end)

ccb.runtime.handler("dlg_act_pizzaiolo_following_pizzaiolo_celebrate", function(ctx)
    dlg.consume_item(dlg.u(ctx), "cake2", 1, 0)
end)

ccb.runtime.handler("dlg_act_npc_prepper_survivor_stay_npc_prepper_survivor_intro", function(ctx)
    local _u134, _n135 = dlg.u(ctx), dlg.npc(ctx)
    if _u134 and _n135 then services.characters.set_faction_relationship(_u134, _n135, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_meteorologist_safety_done", function(ctx)
    dlg.receive_item(dlg.u(ctx), "adv_chemistry", 1, nil)
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_stay_none", function(ctx)
    local _u136, _n137 = dlg.u(ctx), dlg.npc(ctx)
    if _u136 and _n137 then services.characters.set_faction_relationship(_u136, _n137, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked_3", function(ctx)
    local _n138, _u139 = dlg.npc(ctx), dlg.u(ctx)
    if _n138 and _u139 then
        local _pay140 = services.trade.pay(_n138, _u139, 2000)
        if _pay140.ok and _pay140.value == true then
            dlg.receive_item(_u139, "meat_smoked", 10, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked_2", function(ctx)
    local _n141, _u142 = dlg.npc(ctx), dlg.u(ctx)
    if _n141 and _u142 then
        local _pay143 = services.trade.pay(_n141, _u142, 4000)
        if _pay143.ok and _pay143.value == true then
            dlg.receive_item(_u142, "meat_smoked", 20, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked", function(ctx)
    local _n144, _u145 = dlg.npc(ctx), dlg.u(ctx)
    if _n144 and _u145 then
        local _pay146 = services.trade.pay(_n144, _u145, 10000)
        if _pay146.ok and _pay146.value == true then
            dlg.receive_item(_u145, "meat_smoked", 50, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_rc_john_bailey_1_on_enter", function(ctx)
    dlg.set_var(dlg.npc(ctx), "zkc_john", (2 * (services.time.calendar().now.turns_since_cataclysm / 86400)))
    dlg.set_var(dlg.npc(ctx), "zkc_john", (dlg.var_num(dlg.npc(ctx), "zkc_john")) + (services.random.native_int(0, dlg.round_half_away(10))))
end)

ccb.runtime.handler("dlg_act_rc_john_bailey_teach_npc_john_bailey_taught", function(ctx)
    dlg.set_global("npc_John_Bailey_taught", (dlg.global_num("npc_John_Bailey_taught")) + 1)
end)

ccb.runtime.handler("dlg_act_liam_opinions_mission_refugee_boris_cleanup_on_enter", function(ctx)
    dlg.set_var(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1", (dlg.var_num(dlg.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (1))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_friend_conversation", function(ctx)
    return ((dlg.npc_mood_read(dlg.u(ctx), "trust") >= 2) and ("yes" == (dlg.var_str(dlg.npc(ctx), "dialogue_first_meeting_knows_u", ""))))
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_bandages_bag_plastic", function(ctx)
    local _n14, _u15 = dlg.npc(ctx), dlg.u(ctx)
    if _n14 and _u15 then
        local _pay16 = services.trade.pay(_n14, _u15, 1000)
        if _pay16.ok and _pay16.value == true then
            dlg.receive_item(_u15, "bandages", 20, "bag_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_aspirin_bottle_plastic_pill_prescription", function(ctx)
    local _n17, _u18 = dlg.npc(ctx), dlg.u(ctx)
    if _n17 and _u18 then
        local _pay19 = services.trade.pay(_n17, _u18, 4000)
        if _pay19.ok and _pay19.value == true then
            dlg.receive_item(_u18, "aspirin", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_gas_fungicidal_jug_plastic", function(ctx)
    local _n20, _u21 = dlg.npc(ctx), dlg.u(ctx)
    if _n20 and _u21 then
        local _pay22 = services.trade.pay(_n20, _u21, 5000)
        if _pay22.ok and _pay22.value == true then
            dlg.receive_item(_u21, "gas_fungicidal", 1500, "jug_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_fungicide_bottle_twoliter", function(ctx)
    local _n23, _u24 = dlg.npc(ctx), dlg.u(ctx)
    if _n23 and _u24 then
        local _pay25 = services.trade.pay(_n23, _u24, 5000)
        if _pay25.ok and _pay25.value == true then
            dlg.receive_item(_u24, "fungicide", 1500, "bottle_twoliter")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_disinfectant_bottle_plastic", function(ctx)
    local _n26, _u27 = dlg.npc(ctx), dlg.u(ctx)
    if _n26 and _u27 then
        local _pay28 = services.trade.pay(_n26, _u27, 5000)
        if _pay28.ok and _pay28.value == true then
            dlg.receive_item(_u27, "disinfectant", 20, "bottle_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_antibiotics_bottle_plastic_pill", function(ctx)
    local _n29, _u30 = dlg.npc(ctx), dlg.u(ctx)
    if _n29 and _u30 then
        local _pay31 = services.trade.pay(_n29, _u30, 12000)
        if _pay31.ok and _pay31.value == true then
            dlg.receive_item(_u30, "antibiotics", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_antifungal_bottle_plastic_pill", function(ctx)
    local _n32, _u33 = dlg.npc(ctx), dlg.u(ctx)
    if _n32 and _u33 then
        local _pay34 = services.trade.pay(_n32, _u33, 14000)
        if _pay34.ok and _pay34.value == true then
            dlg.receive_item(_u33, "antifungal", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_chem_black_powder_jar_3l_glass_sealed", function(ctx)
    local _n35, _u36 = dlg.npc(ctx), dlg.u(ctx)
    if _n35 and _u36 then
        local _pay37 = services.trade.pay(_n35, _u36, 20000)
        if _pay37.ok and _pay37.value == true then
            dlg.receive_item(_u36, "chem_black_powder", 10000, "jar_3l_glass_sealed")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_napalm_jerrycan", function(ctx)
    local _n38, _u39 = dlg.npc(ctx), dlg.u(ctx)
    if _n38 and _u39 then
        local _pay40 = services.trade.pay(_n38, _u39, 30000)
        if _pay40.ok and _pay40.value == true then
            dlg.receive_item(_u39, "napalm", 10000, "jerrycan")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_bandages_bag_plastic", function(ctx)
    local _n41, _u42 = dlg.npc(ctx), dlg.u(ctx)
    if _n41 and _u42 then
        local _pay43 = services.trade.pay(_n41, _u42, 1000)
        if _pay43.ok and _pay43.value == true then
            dlg.receive_item(_u42, "bandages", 20, "bag_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_aspirin_bottle_plastic_pill", function(ctx)
    local _n44, _u45 = dlg.npc(ctx), dlg.u(ctx)
    if _n44 and _u45 then
        local _pay46 = services.trade.pay(_n44, _u45, 4000)
        if _pay46.ok and _pay46.value == true then
            dlg.receive_item(_u45, "aspirin", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_gas_fungicidal_jug_plastic", function(ctx)
    local _n47, _u48 = dlg.npc(ctx), dlg.u(ctx)
    if _n47 and _u48 then
        local _pay49 = services.trade.pay(_n47, _u48, 5000)
        if _pay49.ok and _pay49.value == true then
            dlg.receive_item(_u48, "gas_fungicidal", 1500, "jug_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_fungicide_bottle_twoliter", function(ctx)
    local _n50, _u51 = dlg.npc(ctx), dlg.u(ctx)
    if _n50 and _u51 then
        local _pay52 = services.trade.pay(_n50, _u51, 5000)
        if _pay52.ok and _pay52.value == true then
            dlg.receive_item(_u51, "fungicide", 1500, "bottle_twoliter")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_disinfectant_bottle_plastic", function(ctx)
    local _n53, _u54 = dlg.npc(ctx), dlg.u(ctx)
    if _n53 and _u54 then
        local _pay55 = services.trade.pay(_n53, _u54, 5000)
        if _pay55.ok and _pay55.value == true then
            dlg.receive_item(_u54, "disinfectant", 20, "bottle_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_antibiotics_bottle_plastic_pill", function(ctx)
    local _n56, _u57 = dlg.npc(ctx), dlg.u(ctx)
    if _n56 and _u57 then
        local _pay58 = services.trade.pay(_n56, _u57, 12000)
        if _pay58.ok and _pay58.value == true then
            dlg.receive_item(_u57, "antibiotics", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_antifungal_bottle_plastic_pill", function(ctx)
    local _n59, _u60 = dlg.npc(ctx), dlg.u(ctx)
    if _n59 and _u60 then
        local _pay61 = services.trade.pay(_n59, _u60, 14000)
        if _pay61.ok and _pay61.value == true then
            dlg.receive_item(_u60, "antifungal", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_chem_black_powder_jar_3l_glass", function(ctx)
    local _n62, _u63 = dlg.npc(ctx), dlg.u(ctx)
    if _n62 and _u63 then
        local _pay64 = services.trade.pay(_n62, _u63, 20000)
        if _pay64.ok and _pay64.value == true then
            dlg.receive_item(_u63, "chem_black_powder", 10000, "jar_3l_glass_sealed")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_napalm_jerrycan", function(ctx)
    local _n65, _u66 = dlg.npc(ctx), dlg.u(ctx)
    if _n65 and _u66 then
        local _pay67 = services.trade.pay(_n65, _u66, 30000)
        if _pay67.ok and _pay67.value == true then
            dlg.receive_item(_u66, "napalm", 10000, "jerrycan")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_camper_van_traveler_npc_randomize_dialogue_direction", function(ctx)
    dlg.set_global("npc_randomize_dialogue_direction", services.random.native_int(0, dlg.round_half_away(3)))
end)

ccb.runtime.handler("dlg_act_npc_camper_van_traveler_on_enter_traveler_random_destination", function(ctx)
    local r = services.npcs.find_unique("TRAVELER")
    local handle = r and r.ok and r.value and r.value.handle or nil
    if handle then
        hooks.call("dda:random_encounters.traveler_random_destination_direction", { actor = handle, target = dlg.u(ctx) })
    end
end)
