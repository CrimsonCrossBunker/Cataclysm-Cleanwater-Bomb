-- DDA dialogue_followers_generic
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_ally_tutorial_trial", function(ctx)
    return ((H.char_need(H.npc(ctx), "thirst") > (80)) or (H.char_need(H.npc(ctx), "hunger") > (160)) or (H.char_need(H.npc(ctx), "sleepiness") > (191)) or H.creature_has_effect(H.npc(ctx), "asked_to_hint", nil, nil) or (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true) or (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true))
end)

ccb.runtime.handler("dlg_cond_test_show_when", function(ctx)
    return (0 > 1)
end)

ccb.runtime.handler("dlg_cond_test_text_when_char_cash", function(ctx)
    return (H.char_cash(H.u(ctx)) >= (500))
end)

ccb.runtime.handler("dlg_cond_test_service_char_cash", function(ctx)
    return ((not H.creature_has_effect(H.npc(ctx), "currently_busy")) and (H.char_cash(H.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_location_2", function(ctx)
    return H.char_at_om_location(H.u(ctx), "field")
end)

ccb.runtime.handler("dlg_cond_test_location", function(ctx)
    return H.char_at_om_location(H.u(ctx), "FACTION_CAMP_ANY")
end)

ccb.runtime.handler("dlg_cond_test_location_3", function(ctx)
    return H.char_at_om_location(H.u(ctx), "evac_center_7")
end)

ccb.runtime.handler("dlg_cond_test_npc_role", function(ctx)
    return H.npc_role_nearby(H.u(ctx), "TEST_ROLE")
end)

ccb.runtime.handler("dlg_cond_test_npc_class", function(ctx)
    return H.npc_has_class(H.npc(ctx), "NC_TEST_CLASS")
end)

ccb.runtime.handler("dlg_cond_test_npc_allies_count_allies_2", function(ctx)
    return (services.npcs.count_allies(false) >= (2))
end)

ccb.runtime.handler("dlg_cond_test_npc_rules_3", function(ctx)
    return H.npc_has_rule(H.npc(ctx), "engagement", "ENGAGE_ALL")
end)

ccb.runtime.handler("dlg_cond_test_npc_rules", function(ctx)
    return H.npc_has_rule(H.npc(ctx), "aim", "AIM_SPRAY")
end)

ccb.runtime.handler("dlg_cond_test_npc_rules_2", function(ctx)
    return H.npc_has_rule(H.npc(ctx), "ally", "avoid_doors")
end)

ccb.runtime.handler("dlg_cond_test_npc_needs", function(ctx)
    return (H.char_need(H.npc(ctx), "thirst") > (75))
end)

ccb.runtime.handler("dlg_cond_test_npc_needs_2", function(ctx)
    return (H.char_need(H.npc(ctx), "hunger") > (75))
end)

ccb.runtime.handler("dlg_cond_test_npc_needs_no", function(ctx)
    return (H.char_need(H.npc(ctx), "sleepiness") > (383))
end)

ccb.runtime.handler("dlg_cond_test_mission_goal_text_when", function(ctx)
    return (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_ASSASSINATE").value == true)
end)

ccb.runtime.handler("dlg_cond_test_season_5", function(ctx)
    return (services.time_snapshot().season_id == string.lower("spring"))
end)

ccb.runtime.handler("dlg_cond_test_season_choices_2", function(ctx)
    return (services.time_snapshot().season_id == string.lower("summer"))
end)

ccb.runtime.handler("dlg_cond_test_season_2", function(ctx)
    return (services.time.calendar().now.turns_since_cataclysm >= 10368000)
end)

ccb.runtime.handler("dlg_cond_test_season_4", function(ctx)
    return (services.time_snapshot().season_id == string.lower("autumn"))
end)

ccb.runtime.handler("dlg_cond_test_season", function(ctx)
    return (services.time.calendar().now.turns_since_cataclysm >= 18144000)
end)

ccb.runtime.handler("dlg_cond_test_season_choices", function(ctx)
    return (services.time_snapshot().season_id == string.lower("winter"))
end)

ccb.runtime.handler("dlg_cond_test_season_3", function(ctx)
    return (services.time.calendar().now.turns_since_cataclysm >= 25920000)
end)

ccb.runtime.handler("dlg_cond_test_switch_char_cash_2", function(ctx)
    return (H.char_cash(H.u(ctx)) >= (50))
end)

ccb.runtime.handler("dlg_cond_test_switch_char_cash", function(ctx)
    return (H.char_cash(H.u(ctx)) >= (5))
end)

ccb.runtime.handler("dlg_cond_test_or_char_cash", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }) or (not H.creature_has_effect(H.npc(ctx), "currently_busy")) or (H.char_cash(H.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_and_char_cash", function(ctx)
    return (H.char_has_any_trait(H.u(ctx), { "CANINE_EARS", "LUPINE_EARS", "FELINE_EARS", "URSINE_EARS", "ELFA_EARS" }) and (not H.creature_has_effect(H.npc(ctx), "currently_busy")) and (H.char_cash(H.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_nested_char_cash", function(ctx)
    return ((not ((H.char_stat(H.u(ctx), "strength") >= (10)) or (H.char_stat(H.u(ctx), "dexterity") >= (10)))) and ((not (not H.creature_has_effect(H.npc(ctx), "currently_busy"))) or (H.char_stat(H.u(ctx), "intelligence") >= (10))) and (H.char_cash(H.u(ctx)) >= (500)))
end)

ccb.runtime.handler("dlg_cond_test_has_item_3", function(ctx)
    return H.char_has_item_cat(H.u(ctx), "manuals", (1))
end)

ccb.runtime.handler("dlg_cond_test_has_item", function(ctx)
    return H.char_has_item_cat(H.u(ctx), "manuals", (2))
end)

ccb.runtime.handler("dlg_cond_test_has_item_2", function(ctx)
    return H.char_has_item_cat(H.u(ctx), "manuals", (3))
end)

ccb.runtime.handler("dlg_cond_test_item_wielded", function(ctx)
    return H.char_has_wielded_cat(H.u(ctx), "LONG_SWORDS")
end)

ccb.runtime.handler("dlg_cond_test_item_wielded_2", function(ctx)
    return H.char_has_wielded_cat(H.u(ctx), "KNIVES")
end)

ccb.runtime.handler("dlg_cond_test_vars_time_2", function(ctx)
    return (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "test_var_time_test_test") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_test_vars_time", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "test_var_time_test_test"), 1) > 259200)
end)

ccb.runtime.handler("dlg_cond_test_bionics_bio_ads_2", function(ctx)
    return H.char_has_bionic(H.u(ctx), "bio_ads")
end)

ccb.runtime.handler("dlg_cond_test_bionics_bio_ads", function(ctx)
    return H.char_has_bionic(H.npc(ctx), "bio_ads")
end)

ccb.runtime.handler("dlg_cond_test_bionics", function(ctx)
    return H.char_has_bionic(H.npc(ctx), "ANY")
end)

ccb.runtime.handler("dlg_cond_test_speaker_effect_simple_conditional_on_enter_char_cash", function(ctx)
    return (H.char_cash(H.u(ctx)) >= (750))
end)

ccb.runtime.handler("dlg_cond_test_speaker_effect_on_enter", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (750))
end)

ccb.runtime.handler("dlg_cond_test_speaker_effect_compound_conditional_on_enter", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") >= (1500))
end)

ccb.runtime.handler("dlg_cond_test_simple_skills", function(ctx)
    return (H.char_skill(H.u(ctx), "driving") >= 7)
end)

ccb.runtime.handler("dlg_cond_test_negated_skills", function(ctx)
    return (H.char_skill(H.u(ctx), "driving") < 7)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_13", function(ctx)
    return (2 == 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_10", function(ctx)
    return (2 ~= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_11", function(ctx)
    return (2 <= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_3", function(ctx)
    return (2 >= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_17", function(ctx)
    return (2 < 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_7", function(ctx)
    return (2 > 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_2", function(ctx)
    return (5 == 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_8", function(ctx)
    return (5 ~= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_5", function(ctx)
    return (5 <= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_6", function(ctx)
    return (5 >= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_18", function(ctx)
    return (5 < 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op", function(ctx)
    return (5 > 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_4", function(ctx)
    return (5 == 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_14", function(ctx)
    return (5 ~= 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_9", function(ctx)
    return (5 <= 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_12", function(ctx)
    return (5 >= 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_15", function(ctx)
    return (5 < 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_op_16", function(ctx)
    return (5 > 2)
end)

ccb.runtime.handler("dlg_cond_test_show_show_when", function(ctx)
    return (1 > 0)
end)

ccb.runtime.handler("dlg_cond_test_random", function(ctx)
    return (services.random.native_int(0, H.round_half_away(10)) > 5)
end)

ccb.runtime.handler("dlg_cond_friend_2", function(ctx)
    return ((H.npc_snap(H.npc(ctx)) or {}).has_assigned_camp == true)
end)

ccb.runtime.handler("dlg_cond_ally_social_friend_conversation", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true) and (H.char_has_flag(H.npc(ctx), "BG_SURVIVAL_STORY") or H.char_has_flag(H.npc(ctx), "BG_OTHER_SURVIVORS_STORY") or (H.char_has_trait(H.npc(ctx), "NPC_STATIC_NPC") == 1)))
end)

ccb.runtime.handler("dlg_cond_shared_friend_conversation_2", function(ctx)
    return (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true)
end)

ccb.runtime.handler("dlg_cond_ally_social_conversation_danger", function(ctx)
    return (not (((H.char_snap(H.u(ctx)) or {}).environment or {}).safe_space == true))
end)

ccb.runtime.handler("dlg_cond_goto_location_line", function(ctx)
    return (((H.char_snap(H.npc(ctx)) or {}).travel or {}).has_path == true)
end)

ccb.runtime.handler("dlg_cond_wake_up_yes", function(ctx)
    return (H.char_need(H.npc(ctx), "sleepiness") > (575))
end)

ccb.runtime.handler("dlg_cond_shared_no_4", function(ctx)
    return (H.char_need(H.npc(ctx), "sleepiness") > (191))
end)

ccb.runtime.handler("dlg_cond_stranger_scared_stranger_neutral", function(ctx)
    return ((services.inventory.weapon_state(H.u(ctx)).value or {}).armed == true and (services.inventory.weapon_state(H.u(ctx)).value or {}).can_stow == true)
end)

ccb.runtime.handler("dlg_cond_shared_2", function(ctx)
    return ((services.inventory.weapon_state(H.u(ctx)).value or {}).armed == true and (services.inventory.weapon_state(H.u(ctx)).value or {}).can_drop == true)
end)

ccb.runtime.handler("dlg_cond_mission_inquire", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "incomplete").value == true) and ((services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_ASSASSINATE").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER_SPEC").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER_TYPE").value == true)))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_6", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and ((services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_ITEM").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_ANY_ITEM").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_ITEM_GROUP").value == true)))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_4", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_GO_TO_TYPE").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_5", function(ctx)
    return (((services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_GO_TO").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_NPC").value == true)) and (services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_7", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_TALK_TO_NPC").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_9", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_MONSTER").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_8", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_ASSASSINATE").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_3", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success", function(ctx)
    return (((services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER_SPEC").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_KILL_MONSTER_TYPE").value == true)) and (services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_2", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_RECRUIT_NPC").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_RECRUIT_NPC_CLASS").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_mission_success_10", function(ctx)
    return ((services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true) and (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_COMPUTER_TOGGLE").value == true))
end)

ccb.runtime.handler("dlg_cond_mission_inquire_none", function(ctx)
    return (((services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_ITEM").value == true) or (services.npcs.missions.selected_has_goal(H.npc(ctx), "MGOAL_FIND_ANY_ITEM").value == true)) and (services.npcs.missions.selected_condition(H.npc(ctx), H.u(ctx), "complete").value == true))
end)

ccb.runtime.handler("dlg_cond_shared_line_3", function(ctx)
    return (((H.char_snap(H.u(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_shared_no", function(ctx)
    return (((H.char_snap(H.npc(ctx)) or {}).movement or {}).driving == true)
end)

ccb.runtime.handler("dlg_cond_shared_no_3", function(ctx)
    return (H.char_need(H.npc(ctx), "thirst") > (80))
end)

ccb.runtime.handler("dlg_cond_shared_no_2", function(ctx)
    return (H.char_need(H.npc(ctx), "hunger") > (160))
end)

ccb.runtime.handler("dlg_cond_leader_how_much_further", function(ctx)
    return (((H.char_snap(H.npc(ctx)) or {}).travel or {}).has_path == true)
end)

ccb.runtime.handler("dlg_cond_stole_item", function(ctx)
    return (services.inventory.has_stolen_from(H.u(ctx), H.npc(ctx)).value == true)
end)

ccb.runtime.handler("dlg_cond_stole_item_2", function(ctx)
    return (not (services.inventory.has_stolen_from(H.u(ctx), H.npc(ctx)).value == true))
end)

ccb.runtime.handler("dlg_cond_friend_chat_choices", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 100)
end)

ccb.runtime.handler("dlg_cond_meteorologist_1_trial", function(ctx)
    return (H.time_since(H.var_num_opt(H.npc(ctx), "time_mission_meteorologist_wait"), 1) >= 172800)
end)

ccb.runtime.handler("dlg_cond_meteorologist_safety_lead_meteorologist_safety_done", function(ctx)
    return (H.char_at_om_location(H.npc(ctx), "FACTION_CAMP_ANY") or H.char_at_om_location(H.npc(ctx), "evac_center_18") or H.char_at_om_location(H.npc(ctx), "robofachq_surface_entrance"))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize_3", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (not ("isherwood" == (H.var_str("actor", H.npc(ctx), ctx, "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize_2", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 2) and (not ("chem_chabin" == (H.var_str("actor", H.npc(ctx), ctx, "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_interesting_things_npc_randomize", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 3) and (not ("cowboy" == (H.var_str("actor", H.npc(ctx), ctx, "camper_van_traveler_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_rc_john_bailey_teach_line_npc_john_bailey_taught", function(ctx)
    return (H.global_var_num("npc_John_Bailey_taught") <= 3)
end)

ccb.runtime.handler("dlg_cond_caravan_refugee_b_text_when", function(ctx)
    return true
end)

ccb.runtime.handler("dlg_cond_liam_opinions_line", function(ctx)
    return (H.var_num(H.u(ctx), "hub01_completed_missions") >= 1)
end)

ccb.runtime.handler("dlg_cond_liam_opinions_mission_robofac_intercom_robot_sm_1_liam", function(ctx)
    return ((H.char_skill(H.npc(ctx), "mechanics") >= 5) or (H.char_skill(H.npc(ctx), "electronics") >= 5))
end)

ccb.runtime.handler("dlg_cond_liam_opinions_mission_robofac_intercom_robot_sm_1_liam_2", function(ctx)
    return (not ((H.char_skill(H.npc(ctx), "mechanics") >= 5) or (H.char_skill(H.npc(ctx), "electronics") >= 5)))
end)

ccb.runtime.handler("dlg_act_test_effects_6", function(ctx)
    H.lose_trait(H.u(ctx), "PROF_FED")
end)

ccb.runtime.handler("dlg_act_test_effects_3", function(ctx)
    H.lose_trait(H.npc(ctx), "PROF_FED")
end)

ccb.runtime.handler("dlg_act_test_effects_beer_bottle_glass", function(ctx)
    local _n1, _u2 = H.npc(ctx), H.u(ctx)
    if _n1 and _u2 then
        local _pay3 = services.trade.pay(_n1, _u2, 500)
        if _pay3.ok and _pay3.value == true then
            H.receive_item(_u2, "beer", 2, "bottle_glass")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_test_effects_8", function(ctx)
    H.receive_item(H.u(ctx), "bottle_plastic", 1, nil)
end)

ccb.runtime.handler("dlg_act_test_effects", function(ctx)
    local _n4, _u5 = H.npc(ctx), H.u(ctx)
    if _n4 and _u5 then services.trade.pay(_n4, _u5, 500) end
end)

ccb.runtime.handler("dlg_act_test_effects_4", function(ctx)
    local _n6, _u7 = H.npc(ctx), H.u(ctx)
    if _n6 and _u7 then services.trade.pay(_n6, _u7, 1000) end
    H.receive_item(H.u(ctx), "manual_speech", 1, nil)
    H.receive_item(H.u(ctx), "dnd_handbook", 1, nil)
end)

ccb.runtime.handler("dlg_act_test_effects_5", function(ctx)
    H.consume_item(H.npc(ctx), "beer", 1, 0)
end)

ccb.runtime.handler("dlg_act_test_effects_2", function(ctx)
    H.receive_item(H.u(ctx), "beer", 1, "bottle_glass")
end)

ccb.runtime.handler("dlg_act_test_effects_7", function(ctx)
    H.consume_item(H.u(ctx), "beer", 1, 0)
end)

ccb.runtime.handler("dlg_act_test_effects_npc_class_nc_none", function(ctx)
    local _n8 = H.npc(ctx)
    local _cls9 = H.safe_id("npc_class", "NC_NONE")
    if _n8 and _cls9 then services.npcs.set_class(_n8, _cls9) end
end)

ccb.runtime.handler("dlg_act_test_vars_time", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_vars_time_2", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_simple_on_enter", function(ctx)
    local _n10, _u11 = H.npc(ctx), H.u(ctx)
    if _n10 and _u11 then services.trade.pay(_n10, _u11, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_simple_conditional_on_enter", function(ctx)
    local _n12, _u13 = H.npc(ctx), H.u(ctx)
    if _n12 and _u13 then services.trade.pay(_n12, _u13, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_sentinel_on_enter", function(ctx)
    local _n14, _u15 = H.npc(ctx), H.u(ctx)
    if _n14 and _u15 then services.trade.pay(_n14, _u15, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_sentinel_conditional_on_enter", function(ctx)
    local _n16, _u17 = H.npc(ctx), H.u(ctx)
    if _n16 and _u17 then services.trade.pay(_n16, _u17, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_on_enter", function(ctx)
    local _n18, _u19 = H.npc(ctx), H.u(ctx)
    if _n18 and _u19 then services.trade.pay(_n18, _u19, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_on_enter_2", function(ctx)
    local _n20, _u21 = H.npc(ctx), H.u(ctx)
    if _n20 and _u21 then services.trade.pay(_n20, _u21, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter", function(ctx)
    local _n22, _u23 = H.npc(ctx), H.u(ctx)
    if _n22 and _u23 then services.trade.pay(_n22, _u23, 1000) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_conditional_on_enter_2", function(ctx)
    local _n24, _u25 = H.npc(ctx), H.u(ctx)
    if _n24 and _u25 then services.trade.pay(_n24, _u25, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter_2", function(ctx)
    local _n26, _u27 = H.npc(ctx), H.u(ctx)
    if _n26 and _u27 then services.trade.pay(_n26, _u27, 250) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_on_enter", function(ctx)
    local _n28, _u29 = H.npc(ctx), H.u(ctx)
    if _n28 and _u29 then services.trade.pay(_n28, _u29, 500) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter", function(ctx)
    local _n30, _u31 = H.npc(ctx), H.u(ctx)
    if _n30 and _u31 then services.trade.pay(_n30, _u31, 250) end
end)

ccb.runtime.handler("dlg_act_test_speaker_effect_compound_sentinel_conditional_on_enter_2", function(ctx)
    local _n32, _u33 = H.npc(ctx), H.u(ctx)
    if _n32 and _u33 then services.trade.pay(_n32, _u33, 500) end
end)

ccb.runtime.handler("dlg_act_test_mapgen", function(ctx)
    H.mapgen_update(H.npc(ctx), "faction_wall_level_N_0", nil, true, 0, 0, 0)
end)

ccb.runtime.handler("dlg_act_test_mapgen_3", function(ctx)
    H.mapgen_update(H.npc(ctx), "faction_wall_level_E_0", nil, true, 0, 1, 0)
    H.mapgen_update(H.npc(ctx), "faction_wall_level_W_0", nil, true, 1, 0, 0)
end)

ccb.runtime.handler("dlg_act_test_mapgen_2", function(ctx)
    H.mapgen_update_list(H.npc(ctx), { "faction_wall_level_S_1", "faction_wall_level_N_1" }, nil, true, 0, -1, 0)
end)

ccb.runtime.handler("dlg_act_test_topic_item_mutator_2_key1", function(ctx)
    H.set_var("global", nil, ctx, "key1", (ctx:topic_item() or ""))
end)

ccb.runtime.handler("dlg_act_stole_item_success_keeping_item", function(ctx)
    local _n36 = H.npc(ctx)
    if _n36 then services.npcs.add_faction_rep(_n36, -2) end
end)

ccb.runtime.handler("dlg_act_stole_item_failure", function(ctx)
    local _n37 = H.npc(ctx)
    if _n37 then services.npcs.add_faction_rep(_n37, -75) end
end)

ccb.runtime.handler("dlg_act_stole_item_success_allow_keep_item", function(ctx)
    local _n38 = H.npc(ctx)
    if _n38 then services.npcs.add_faction_rep(_n38, -1) end
end)

ccb.runtime.handler("dlg_act_stole_item_failure_disallow_keep_item", function(ctx)
    local _n39 = H.npc(ctx)
    if _n39 then services.npcs.add_faction_rep(_n39, -15) end
end)

ccb.runtime.handler("dlg_act_stole_item", function(ctx)
    local _n40 = H.npc(ctx)
    if _n40 then services.npcs.add_faction_rep(_n40, -5) end
end)

ccb.runtime.handler("dlg_act_pizzaiolo_following_pizzaiolo_celebrate", function(ctx)
    H.consume_item(H.u(ctx), "cake2", 1, 0)
end)

ccb.runtime.handler("dlg_act_npc_prepper_survivor_stay_npc_prepper_survivor_intro", function(ctx)
    local _u134, _n135 = H.u(ctx), H.npc(ctx)
    if _u134 and _n135 then services.characters.set_faction_relationship(_u134, _n135, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_meteorologist_safety_done", function(ctx)
    H.receive_item(H.u(ctx), "adv_chemistry", 1, nil)
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_stay_none", function(ctx)
    local _u136, _n137 = H.u(ctx), H.npc(ctx)
    if _u136 and _n137 then services.characters.set_faction_relationship(_u136, _n137, "share public goods", true) end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked_3", function(ctx)
    local _n138, _u139 = H.npc(ctx), H.u(ctx)
    if _n138 and _u139 then
        local _pay140 = services.trade.pay(_n138, _u139, 2000)
        if _pay140.ok and _pay140.value == true then
            H.receive_item(_u139, "meat_smoked", 10, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked_2", function(ctx)
    local _n141, _u142 = H.npc(ctx), H.u(ctx)
    if _n141 and _u142 then
        local _pay143 = services.trade.pay(_n141, _u142, 4000)
        if _pay143.ok and _pay143.value == true then
            H.receive_item(_u142, "meat_smoked", 20, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_homeless_broker_smokerack_meat_smoked", function(ctx)
    local _n144, _u145 = H.npc(ctx), H.u(ctx)
    if _n144 and _u145 then
        local _pay146 = services.trade.pay(_n144, _u145, 10000)
        if _pay146.ok and _pay146.value == true then
            H.receive_item(_u145, "meat_smoked", 50, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_rc_john_bailey_1_on_enter", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "zkc_john", (2 * (services.time.calendar().now.turns_since_cataclysm / 86400)))
    H.set_var("actor", H.npc(ctx), ctx, "zkc_john", (H.var_num(H.npc(ctx), "zkc_john")) + (services.random.native_int(0, H.round_half_away(10))))
end)

ccb.runtime.handler("dlg_act_rc_john_bailey_teach_npc_john_bailey_taught", function(ctx)
    H.set_var("global", nil, ctx, "npc_John_Bailey_taught", (H.global_var_num("npc_John_Bailey_taught")) + 1)
end)

ccb.runtime.handler("dlg_act_liam_opinions_mission_refugee_boris_cleanup_on_enter", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "mission_cleanup_promises_Boris_mission_1", (H.var_num(H.u(ctx), "mission_cleanup_promises_Boris_mission_1")) + (1))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_2", function(ctx)
    return (not H.truthy((H.var_exists("actor", H.u(ctx), ctx, "test_var_time_test_test") and 1 or 0)))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_44", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).stats or {}).strength or 0) == 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_18", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).stats or {}).dexterity or 0) == 6)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_11", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).stats or {}).intelligence or 0) == 7)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_34", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).stats or {}).perception or 0) == 8)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_37", function(ctx)
    return ((((H.char_snap(H.npc(ctx)) or {}).stats or {}).strength or 0) == 9)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_8", function(ctx)
    return ((((H.char_snap(H.npc(ctx)) or {}).stats or {}).dexterity or 0) == 10)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_42", function(ctx)
    return ((((H.char_snap(H.npc(ctx)) or {}).stats or {}).intelligence or 0) == 11)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_3", function(ctx)
    return ((((H.char_snap(H.npc(ctx)) or {}).stats or {}).perception or 0) == 12)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_23", function(ctx)
    return (H.var_num(H.u(ctx), "test_var_compare_test_test") == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_32", function(ctx)
    return (H.var_num(H.npc(ctx), "test_var_compare_test_test") == 2)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_19", function(ctx)
    return (H.var_num(H.u(ctx), "test_var_time_test_test") > 259200)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_36", function(ctx)
    return (services.time.calendar().now.turns_since_cataclysm > 259200)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_31", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) > 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_41", function(ctx)
    return (H.time_since(H.var_num_opt(H.u(ctx), "test_var_time_test_test"), 86400) > 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_count_allies", function(ctx)
    return ((services.npcs.count_allies(false) or 0) == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_char_cash", function(ctx)
    return (H.char_cash(H.u(ctx)) == 13)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_6", function(ctx)
    return (H.npc_opinion(H.npc(ctx), "owed") == 14)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_39", function(ctx)
    return (H.char_skill(H.u(ctx), "driving") >= 5)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_4", function(ctx)
    local tf = (((H.weather_val("temperature")) - 273.15) * 9 / 5 + 32)
    return (math.abs(tf - 21) < 1e-4)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_28", function(ctx)
    return (H.weather_val("windpower") == 15)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_15", function(ctx)
    return (H.weather_val("humidity") == 16)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_46", function(ctx)
    return (H.weather_val("pressure") == 17)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_30", function(ctx)
    return (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.x or 0 end)()) == (-1))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_5", function(ctx)
    return (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.y or 0 end)()) == (-2))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_29", function(ctx)
    return (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.z or 0 end)()) == (-3))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_33", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).creature or {}).pain or 0) == 21)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_35", function(ctx)
    return (H.char_bionic_power(H.u(ctx), "power") == 22)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_25", function(ctx)
    return (H.char_bionic_power(H.u(ctx), "power_max") == 44)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_45", function(ctx)
    return (H.char_bionic_power(H.u(ctx), "power_percentage") == 50)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_16", function(ctx)
    return (H.char_val_extra(H.u(ctx), "morale") == 23)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_10", function(ctx)
    return (H.char_val_extra(H.u(ctx), "focus") == 24)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_9", function(ctx)
    return (H.char_mana(H.u(ctx), "current") == 25)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_20", function(ctx)
    return (H.char_mana(H.u(ctx), "maximum") == 900)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_13", function(ctx)
    return (H.round_half_away(((function() local m, mx = H.char_mana(H.u(ctx), 'current'), H.char_mana(H.u(ctx), 'maximum'); if mx == 0 then return 0 end; return m * 100.0 / mx end)())) == 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_21", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).needs or {}).hunger or 0) == 26)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_38", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).needs or {}).thirst or 0) == 27)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_12", function(ctx)
    return ((((H.char_snap(H.u(ctx)) or {}).needs or {}).stored_kcal or 0) == 118169)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_item_bottle_glass", function(ctx)
    return (((function() local g = H.safe_id('item', "bottle_glass"); if not g or not H.u(ctx) then return 0 end; local r = services.inventory.resources(H.u(ctx), g, 0); return (r.ok and r.value and r.value.amount) or 0 end)()) == 3)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_22", function(ctx)
    return (H.char_val_extra(H.u(ctx), "exp") >= 35)
end)

ccb.runtime.handler("dlg_cond_test_compare_int", function(ctx)
    return (H.char_school_level(H.u(ctx), "test_trait") == 1)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_26", function(ctx)
    return (H.char_spell_level(H.u(ctx), "test_spell_pew") == 4)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_43", function(ctx)
    return (H.char_spell_level(H.u(ctx), "null") == 12)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_7", function(ctx)
    return (H.char_spell_exp(H.u(ctx), "test_spell_pew") == (-1))
end)

ccb.runtime.handler("dlg_cond_test_compare_int_47", function(ctx)
    return (H.char_spell_exp(H.u(ctx), "test_spell_pew") == 11006)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_14", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_test", "percent") == 50)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_27", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_test", "time_spent") == 43200)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_17", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_test", "permille") == 500)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_24", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_test", "total_time_required") == 86400)
end)

ccb.runtime.handler("dlg_cond_test_compare_int_40", function(ctx)
    return (H.char_proficiency(H.u(ctx), "prof_test", "time_left") == 43200)
end)

ccb.runtime.handler("dlg_cond_test_faction_trust_npc_faction_trust", function(ctx)
    return (H.npc_faction_trust(H.npc(ctx)) >= (20))
end)

ccb.runtime.handler("dlg_cond_test_meta_test_data", function(ctx)
    return services.gameplay.mods.is_loaded("test_data")
end)

ccb.runtime.handler("dlg_cond_test_meta_innawood", function(ctx)
    return services.gameplay.mods.is_loaded("innawood")
end)

ccb.runtime.handler("dlg_cond_npc_camper_van_traveler_friend_conversation", function(ctx)
    return ((H.npc_mood_read(H.u(ctx), "trust") >= 2) and ("yes" == (H.var_str("actor", H.npc(ctx), ctx, "dialogue_first_meeting_knows_u", ""))))
end)

ccb.runtime.handler("dlg_act_test_compare_int_2", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "test_var_compare_test_test", (H.var_num(H.u(ctx), "test_var_compare_test_test")) + (1))
end)

ccb.runtime.handler("dlg_act_test_compare_int_3", function(ctx)
    H.set_var("actor", H.npc(ctx), ctx, "test_var_compare_test_test", (H.var_num(H.npc(ctx), "test_var_compare_test_test")) + (2))
end)

ccb.runtime.handler("dlg_act_test_compare_int", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "test_var_time_test_test", services.turn())
end)

ccb.runtime.handler("dlg_act_test_arithmetic_17", function(ctx)
    do local _cur = services.turn(); local _nxt = (services.time.calendar().start_of_cataclysm.turn + 1); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.time.set_now(services.time.point(math.floor(_val + 0.5))) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic", function(ctx)
    do local _cur = H.weather_val('temperature'); local _nxt = ((((2) - 32) * 5 / 9) + 273.15); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_current_temperature(services.units.new('temperature', _val, 'kelvin')) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_12", function(ctx)
    do local _cur = H.weather_val('windpower'); local _nxt = 3; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_windpower(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_5", function(ctx)
    do local _cur = H.weather_val('humidity'); local _nxt = 4; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_humidity(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_9", function(ctx)
    do local _cur = H.weather_val('pressure'); local _nxt = 5; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.weather.set_pressure(_val) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_strength_base", function(ctx)
    do local _a = H.u(ctx); if _a then local _cur = H.char_stat(_a, "strength_base"); local _nxt = 6; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.characters.set_attributes(_a, { strength_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_dexterity_base", function(ctx)
    do local _a = H.u(ctx); if _a then local _cur = H.char_stat(_a, "dexterity_base"); local _nxt = 7; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.characters.set_attributes(_a, { dexterity_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_intelligence_base", function(ctx)
    do local _a = H.u(ctx); if _a then local _cur = H.char_stat(_a, "intelligence_base"); local _nxt = 8; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.characters.set_attributes(_a, { intelligence_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_perception_base", function(ctx)
    do local _a = H.u(ctx); if _a then local _cur = H.char_stat(_a, "perception_base"); local _nxt = 9; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.characters.set_attributes(_a, { perception_base = math.modf(_val) }) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_16", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "test_var_time_test_test", 10)
end)

ccb.runtime.handler("dlg_act_test_arithmetic_owed", function(ctx)
    do local _a = H.npc(ctx); if _a then local _cur = H.npc_opinion(_a, 'owed'); local _nxt = 12; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.npcs.add_debt(_a, math.modf(_val) - math.modf(_cur)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_skill_driving", function(ctx)
    local _a1 = H.u(ctx)
    local _skg2 = H.safe_id("skill", "driving")
    if _a1 and _skg2 then
        local _lv3 = math.max(0, math.min(10, 10))
        local _sr4 = services.skills.get(_a1, _skg2)
        local _kv5 = (_sr4.ok and _sr4.value and _sr4.value.knowledge) or 0
        services.skills.set(_a1, _skg2, { practical = _lv3, knowledge = math.max(_kv5, _lv3) })
    end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_20", function(ctx)
    do local _a = H.u(ctx); local _cs = H.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.x; local _nxt = (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.x or 0 end)()) - 1); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_iv, _p.y, _p.z)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_15", function(ctx)
    do local _a = H.u(ctx); local _cs = H.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.y; local _nxt = (((function() local cs = H.creature_snap(H.u(ctx)); return cs and cs.position and cs.position.y or 0 end)()) + 2); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_p.x, _iv, _p.z)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_3", function(ctx)
    do local _a = H.u(ctx); local _cs = H.creature_snap(_a); local _p = _cs and _cs.position; if _a and _p then local _cur = _p.z; local _nxt = (-3); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); local _iv = math.modf(_val); services.relocation.set_position(_a, services.coords.tripoint_abs_ms(_p.x, _p.y, _iv)) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_19", function(ctx)
    local _a6 = H.u(ctx)
    if _a6 then services.characters.adjust(_a6, { pain = math.floor((17) - (H.char_pain(_a6))) }) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_10", function(ctx)
    H.set_bionic_power(H.u(ctx), 18, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_18", function(ctx)
    do local _a = H.u(ctx); if _a then local _cur = H.char_bionic_power(_a, 'power_percentage'); local _nxt = 20; local _pct = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); local _tv = math.modf((H.char_bionic_power(_a, 'power_max') * _pct) / 100); H.set_bionic_power(_a, _tv, '=') end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_4", function(ctx)
    H.set_char_val_extra(H.u(ctx), "focus", 19, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_8", function(ctx)
    local _a7 = H.u(ctx)
    if _a7 then services.spells.set_mana_raw(_a7, 21) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_14", function(ctx)
    do local _a = H.u(ctx); if _a then local _mx = H.char_mana(_a, 'maximum'); local _cur = (_mx == 0) and 0 or (H.char_mana(_a, 'current') * 100.0 / _mx); local _nxt = 25; local _pct = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); local _tv = math.modf((_mx * _pct) / 100); services.spells.set_mana_raw(_a, _tv) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_11", function(ctx)
    H.set_char_val_extra(H.u(ctx), "thirst", 22, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_13", function(ctx)
    do local _a = H.u(ctx); if _a then if "=" == '=' then services.needs.set_calories(_a, math.floor(23 + 0.5)) else local _cur = (((H.char_snap(_a) or {}).needs or {}).stored_kcal or 0); local _nxt = 23; local _d = ("=" == '+=') and _nxt or (("=" == '-=') and -_nxt or (("=" == '*=') and (_cur * _nxt - _cur) or (_cur / _nxt - _cur))); services.needs.modify_calories(_a, math.floor(_d + 0.5), false) end end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_4", function(ctx)
    local _a8 = H.u(ctx)
    local _sn9 = "test_spell_pew"
    local _sg10 = (_sn9 ~= "") and H.safe_id("spell", _sn9) or nil
    if _a8 and _sg10 then services.spells.set_level(_a8, _sg10, -1) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_2", function(ctx)
    local _a11 = H.u(ctx)
    local _sn12 = "test_spell_pew"
    local _sg13 = (_sn12 ~= "") and H.safe_id("spell", _sn12) or nil
    if _a11 and _sg13 then services.spells.set_level(_a11, _sg13, 4) end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell", function(ctx)
    do local _a, _sp = H.u(ctx), "test_spell_pew"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = (-1); local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_spell_3", function(ctx)
    do local _a, _sp = H.u(ctx), "test_spell_pew"; local _g = H.safe_id('spell', _sp); if _a and _g then local _cur = H.char_spell_exp(_a, _sp); local _nxt = 11006; local _val = ("=" == '=') and _nxt or (("=" == '+=') and (_cur + _nxt) or (("=" == '-=') and (_cur - _nxt) or (("=" == '*=') and (_cur * _nxt) or (_cur / _nxt)))); services.spells.set_experience(_a, _g, math.floor(_val + 0.5), true) end end
end)

ccb.runtime.handler("dlg_act_test_arithmetic_6", function(ctx)
    H.add_proficiency_progress(H.u(ctx), "prof_test", 43200, "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_21", function(ctx)
    H.add_proficiency_progress(H.u(ctx), "prof_test", (-1), "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_7", function(ctx)
    H.add_proficiency_progress(H.u(ctx), "prof_test", 86400, "time_spent", true, "=")
end)

ccb.runtime.handler("dlg_act_test_arithmetic_2", function(ctx)
    H.add_proficiency_progress(H.u(ctx), "prof_test", 3600, "time_spent", false, "+=")
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_bandages_bag_plastic", function(ctx)
    local _n14, _u15 = H.npc(ctx), H.u(ctx)
    if _n14 and _u15 then
        local _pay16 = services.trade.pay(_n14, _u15, 1000)
        if _pay16.ok and _pay16.value == true then
            H.receive_item(_u15, "bandages", 20, "bag_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_aspirin_bottle_plastic_pill_prescription", function(ctx)
    local _n17, _u18 = H.npc(ctx), H.u(ctx)
    if _n17 and _u18 then
        local _pay19 = services.trade.pay(_n17, _u18, 4000)
        if _pay19.ok and _pay19.value == true then
            H.receive_item(_u18, "aspirin", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_gas_fungicidal_jug_plastic", function(ctx)
    local _n20, _u21 = H.npc(ctx), H.u(ctx)
    if _n20 and _u21 then
        local _pay22 = services.trade.pay(_n20, _u21, 5000)
        if _pay22.ok and _pay22.value == true then
            H.receive_item(_u21, "gas_fungicidal", 1500, "jug_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_fungicide_bottle_twoliter", function(ctx)
    local _n23, _u24 = H.npc(ctx), H.u(ctx)
    if _n23 and _u24 then
        local _pay25 = services.trade.pay(_n23, _u24, 5000)
        if _pay25.ok and _pay25.value == true then
            H.receive_item(_u24, "fungicide", 1500, "bottle_twoliter")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_disinfectant_bottle_plastic", function(ctx)
    local _n26, _u27 = H.npc(ctx), H.u(ctx)
    if _n26 and _u27 then
        local _pay28 = services.trade.pay(_n26, _u27, 5000)
        if _pay28.ok and _pay28.value == true then
            H.receive_item(_u27, "disinfectant", 20, "bottle_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_antibiotics_bottle_plastic_pill", function(ctx)
    local _n29, _u30 = H.npc(ctx), H.u(ctx)
    if _n29 and _u30 then
        local _pay31 = services.trade.pay(_n29, _u30, 12000)
        if _pay31.ok and _pay31.value == true then
            H.receive_item(_u30, "antibiotics", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_antifungal_bottle_plastic_pill", function(ctx)
    local _n32, _u33 = H.npc(ctx), H.u(ctx)
    if _n32 and _u33 then
        local _pay34 = services.trade.pay(_n32, _u33, 14000)
        if _pay34.ok and _pay34.value == true then
            H.receive_item(_u33, "antifungal", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_chem_black_powder_jar_3l_glass_sealed", function(ctx)
    local _n35, _u36 = H.npc(ctx), H.u(ctx)
    if _n35 and _u36 then
        local _pay37 = services.trade.pay(_n35, _u36, 20000)
        if _pay37.ok and _pay37.value == true then
            H.receive_item(_u36, "chem_black_powder", 10000, "jar_3l_glass_sealed")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_napalm_jerrycan", function(ctx)
    local _n38, _u39 = H.npc(ctx), H.u(ctx)
    if _n38 and _u39 then
        local _pay40 = services.trade.pay(_n38, _u39, 30000)
        if _pay40.ok and _pay40.value == true then
            H.receive_item(_u39, "napalm", 10000, "jerrycan")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_bandages_bag_plastic", function(ctx)
    local _n41, _u42 = H.npc(ctx), H.u(ctx)
    if _n41 and _u42 then
        local _pay43 = services.trade.pay(_n41, _u42, 1000)
        if _pay43.ok and _pay43.value == true then
            H.receive_item(_u42, "bandages", 20, "bag_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_aspirin_bottle_plastic_pill", function(ctx)
    local _n44, _u45 = H.npc(ctx), H.u(ctx)
    if _n44 and _u45 then
        local _pay46 = services.trade.pay(_n44, _u45, 4000)
        if _pay46.ok and _pay46.value == true then
            H.receive_item(_u45, "aspirin", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_gas_fungicidal_jug_plastic", function(ctx)
    local _n47, _u48 = H.npc(ctx), H.u(ctx)
    if _n47 and _u48 then
        local _pay49 = services.trade.pay(_n47, _u48, 5000)
        if _pay49.ok and _pay49.value == true then
            H.receive_item(_u48, "gas_fungicidal", 1500, "jug_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_fungicide_bottle_twoliter", function(ctx)
    local _n50, _u51 = H.npc(ctx), H.u(ctx)
    if _n50 and _u51 then
        local _pay52 = services.trade.pay(_n50, _u51, 5000)
        if _pay52.ok and _pay52.value == true then
            H.receive_item(_u51, "fungicide", 1500, "bottle_twoliter")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_disinfectant_bottle_plastic", function(ctx)
    local _n53, _u54 = H.npc(ctx), H.u(ctx)
    if _n53 and _u54 then
        local _pay55 = services.trade.pay(_n53, _u54, 5000)
        if _pay55.ok and _pay55.value == true then
            H.receive_item(_u54, "disinfectant", 20, "bottle_plastic")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_antibiotics_bottle_plastic_pill", function(ctx)
    local _n56, _u57 = H.npc(ctx), H.u(ctx)
    if _n56 and _u57 then
        local _pay58 = services.trade.pay(_n56, _u57, 12000)
        if _pay58.ok and _pay58.value == true then
            H.receive_item(_u57, "antibiotics", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_antifungal_bottle_plastic_pill", function(ctx)
    local _n59, _u60 = H.npc(ctx), H.u(ctx)
    if _n59 and _u60 then
        local _pay61 = services.trade.pay(_n59, _u60, 14000)
        if _pay61.ok and _pay61.value == true then
            H.receive_item(_u60, "antifungal", 20, "bottle_plastic_pill_prescription")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_chem_black_powder_jar_3l_glass", function(ctx)
    local _n62, _u63 = H.npc(ctx), H.u(ctx)
    if _n62 and _u63 then
        local _pay64 = services.trade.pay(_n62, _u63, 20000)
        if _pay64.ok and _pay64.value == true then
            H.receive_item(_u63, "chem_black_powder", 10000, "jar_3l_glass_sealed")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_cabin_chemist_bulk_sell_end_napalm_jerrycan", function(ctx)
    local _n65, _u66 = H.npc(ctx), H.u(ctx)
    if _n65 and _u66 then
        local _pay67 = services.trade.pay(_n65, _u66, 30000)
        if _pay67.ok and _pay67.value == true then
            H.receive_item(_u66, "napalm", 10000, "jerrycan")
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
end)

ccb.runtime.handler("dlg_act_npc_camper_van_traveler_npc_randomize_dialogue_direction", function(ctx)
    H.set_var("global", nil, ctx, "npc_randomize_dialogue_direction", services.random.native_int(0, H.round_half_away(3)))
end)

ccb.runtime.handler("dlg_act_npc_camper_van_traveler_on_enter_traveler_random_destination", function(ctx)
    do for _, _uid in ipairs({ "TRAVELER" }) do local r = services.npcs.find_unique(_uid); if r.ok and r.value then for _, _eid in ipairs({ "EOC_traveler_random_destination_direction" }) do H.run_eoc(_eid, ctx, nil, r.value, ctx.u) end end end end
end)
