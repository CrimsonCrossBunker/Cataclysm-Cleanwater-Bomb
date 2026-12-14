local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_bgss", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) < 90)
end)

ccb.runtime.handler("dlg_cond_bgss_prepper_1_found_lmoe2_be_choices", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 14)
end)

ccb.runtime.handler("dlg_cond_bgss_prepper_1_found_lmoe_choices", function(ctx)
    return ((services.time.calendar().now.turns_since_cataclysm / 86400) >= 21)
end)

ccb.runtime.handler("dlg_cond_bgss_prepper_2_maps_char_cash", function(ctx)
    return (dlg.char_cash(dlg.u(ctx)) >= (100000))
end)

ccb.runtime.handler("dlg_cond_boss_brigitte_lacroix_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 1) and (dlg.has_trait(dlg.npc(ctx), "BOSS_Brigitte_LaCroix_01") == 1) and (not ("Brigitte_LaCroix" == (dlg.var_str(dlg.u(ctx), "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_lapin_01_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 1) and (dlg.has_trait(dlg.npc(ctx), "BOSS_Lapin_01") == 1) and (not ("lapin" == (dlg.var_str(dlg.u(ctx), "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_nc_farmer_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 1) and (dlg.has_trait(dlg.npc(ctx), "BOSS_NC_FARMER_01") == 1) and (not ("farmer" == (dlg.var_str(dlg.u(ctx), "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_nc_survivor_chef_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((dlg.global_num("npc_randomize_dialogue_direction") == 1) and (dlg.has_trait(dlg.npc(ctx), "BOSS_NC_SURVIVOR_CHEF_01") == 1) and (not ("chef" == (dlg.var_str(dlg.u(ctx), "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_comp_find_refugee_center", function(ctx)
    return (dlg.global_num("find_refugee_center") ~= 1)
end)

ccb.runtime.handler("dlg_cond_comp_find_refugee_center_2", function(ctx)
    return (dlg.global_num("find_refugee_center") == 1)
end)

ccb.runtime.handler("dlg_act_lixa_experiment_backup_data", function(ctx)
    dlg.consume_item(dlg.u(ctx), "usb_drive_nano", 1, 0)
    dlg.receive_item(dlg.u(ctx), "lixa_data", 1, nil)
end)

ccb.runtime.handler("dlg_act_marloss_voice_offer_berry", function(ctx)
    dlg.receive_item(dlg.u(ctx), "marloss_berry", 1, nil)
end)

ccb.runtime.handler("dlg_act_bgss_prepper_2_maps_bgss_prepper_2_sold", function(ctx)
    local _n34, _u35 = dlg.npc(ctx), dlg.u(ctx)
    if _n34 and _u35 then services.trade.pay(_n34, _u35, 100000) end
end)

ccb.runtime.handler("dlg_act_bgss_prepper_2_sold", function(ctx)
    dlg.receive_item(dlg.u(ctx), "survivormap", 1, nil)
end)

ccb.runtime.handler("dlg_act_comp_find_refugee_center", function(ctx)
    dlg.set_global("find_refugee_center", 1)
end)

ccb.runtime.handler("dlg_act_msu14_docs_success_msu14_main", function(ctx)
    dlg.receive_item(dlg.u(ctx), "schematics_secubot", 1, nil)
end)

local BG_GROUP_1 = {
    { "dlg_act_mission_science_rep_2_computer_download", "mission_science_rep_2_secure_usb_download" },
    { "dlg_act_mission_science_rep_3_computer_download", "mission_science_rep_3_secure_usb_download" },
    { "dlg_act_mission_science_rep_4_computer_download", "mission_science_rep_4_secure_usb_download" },
    { "dlg_act_comp_train_data_download", "mission_science_rep_5_secure_usb_download" },
}
for _, entry in ipairs(BG_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), "usb_drive_nano", 1, 0)
        dlg.receive_group(dlg.u(ctx), entry[2], 1)
    end)
end

ccb.runtime.handler("dlg_cond_cabin_tunnel_shadow_sleep_1_limb_score_reaction_2", function(ctx)
    return (((function() local g = dlg.safe_id('limb_score', "reaction"); if not dlg.u(ctx) or not g then return 0 end; local r = services.characters.limb_score(dlg.u(ctx), g, "head"); return (r.ok and r.value) or 0 end)()) < 0.3)
end)

ccb.runtime.handler("dlg_cond_cabin_tunnel_shadow_sleep_1_limb_score_reaction", function(ctx)
    return (((function() local g = dlg.safe_id('limb_score', "reaction"); if not dlg.u(ctx) or not g then return 0 end; local r = services.characters.limb_score(dlg.u(ctx), g, "head"); return (r.ok and r.value) or 0 end)()) >= 0.3)
end)

ccb.runtime.handler("dlg_cond_bgss_hospital_2_story4", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_BGSS_hospital_2_started_quest", "")))) and (not (("yes" == (dlg.var_str(dlg.u(ctx), "general_BGSS_hospital_2_asked_about_quest", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_timers_hospital_2_asked_about_quest"), 1) < 28800))))
end)

ccb.runtime.handler("dlg_cond_bgss_prepper_1_lmoe", function(ctx)
    return ((not (dlg.has_mission(dlg.u(ctx), "directions_prepper_1_SHELTER"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_BGSS_prepper_1_found_computer", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_BGSS_prepper_1_finished_quest", "")))) and (not (("yes" == (dlg.var_str(dlg.u(ctx), "general_BGSS_prepper_1_asked_about_quest", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_timers_prepper_1_asked_about_quest"), 1) < 28800))))
end)

ccb.runtime.handler("dlg_cond_bgss_rural_1_story3", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "mission_BGSS_rural_1_started_quest", "")))) and (not (("yes" == (dlg.var_str(dlg.u(ctx), "general_BGSS_rural_1_asked_about_quest", ""))) and (dlg.time_since(dlg.var_num_opt(dlg.u(ctx), "timer_timers_rural_1_asked_about_quest"), 1) < 28800))))
end)

local BG_GROUP_2 = {
    { "dlg_act_cabin_tunnel_shadow_sleep_portal_inner_cabins", "dda:portal_storm.portal_inner_cabins" },
    { "dlg_act_vitrified_bookcase_talk_main_swap_glass_book_for_eyes", "dda:random_encounters.swap_glass_book_for_eyes" },
    { "dlg_act_vitrified_pool_talk_main_swap_glass_boat_for_legs", "dda:random_encounters.swap_glass_boat_for_legs" },
    { "dlg_act_vitrified_soil_talk_main_swap_glass_apple_for_arms", "dda:random_encounters.swap_glass_apple_for_arms" },
    { "dlg_act_vitrified_doll_talk_main_repair_imperfect_doll", "dda:random_encounters.repair_imperfect_doll" },
}
for _, entry in ipairs(BG_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        hooks.call(entry[2], { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    end)
end

ccb.runtime.handler("dlg_act_bgss_hospital_2_story4_success_hospital_2_make_mission", function(ctx)
    hooks.call("dda:refugee_factions.hospital_2_make_mission", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the cabin on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_hospital_2_story4_failure_bgss_hospital_2_cabinfailure", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_timers_hospital_2_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bgss_prepper_1_lmoe_success_prepper_1_make_mission", function(ctx)
    hooks.call("dda:refugee_factions.prepper_1_make_mission", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the LMOE shelter on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_prepper_1_lmoe_failure_bgss_prepper_1_shelterfailure", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_timers_prepper_1_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bgss_rural_1_story3_success_rural_1_make_mission", function(ctx)
    hooks.call("dda:refugee_factions.rural_1_make_mission", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the farm on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_rural_1_story3_failure_bgss_rural_1_farmfailure", function(ctx)
    dlg.set_var(dlg.u(ctx), "timer_timers_rural_1_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bio_adjust_your_hair_reset_all_artificial_hair_types", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_artificial_hair_types", { actor = dlg.u(ctx) })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_15", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_buzzcut" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_12", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_crewcut" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_14", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_short" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_3", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_short_no_fringe" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_5", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_short_over_eye" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_8", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_modern" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_4", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_detective" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_10", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_medium" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_18", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_puff" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_13", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_mohawk" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_23", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_beaded" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_19", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_curls" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_9", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_super_princess" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_17", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_long_mohawk" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_6", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_long" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_24", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_long_over_eye" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_16", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_mullet" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_22", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_bun" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_25", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_messy" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_punk_long" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_7", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_very_long" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_21", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_twintails" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_2", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_braid" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_11", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_extremely_long" })
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_20", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_hair_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_haircut", 3, 5, 1800, 1800)
    hooks.call("dda:bionics_mutations.reset_natural_hair_color", { actor = dlg.u(ctx), trait_id = "hair_body_length" })
end)

ccb.runtime.handler("dlg_act_cut_your_beard_reset_all_beard_types_morale_morale_shave", function(ctx)
    hooks.call("dda:bionics_mutations.reset_all_beard_types", { actor = dlg.u(ctx) })
    dlg.add_morale(dlg.u(ctx), "morale_shave", 3, 5, 1800, 1800)
end)

ccb.runtime.handler("dlg_act_xedra_merc_haunting_timer_haunting_spawn", function(ctx)
    dlg.schedule_for_actor(dlg.rand_int(20, 30), "dda:random_encounters.haunting", dlg.u(ctx))
    hooks.call("dda:random_encounters.haunting_spawn", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.transform_pos_radius(dlg.creature_pos(dlg.u(ctx)), 5, "merc_spike_transform")
end)

ccb.runtime.handler("dlg_act_msu14_unit_access_capture_generic_nre_anomaly", function(ctx)
    hooks.call("dda:portal_storm.capture_generic_nre_anomaly", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    dlg.spawn_item(dlg.u(ctx), "melchior_science_doc", 1, false, false, nil)
    dlg.set_var(dlg.u(ctx), "counter_robofac_knowledge_dimensional_heuristics", (dlg.var_num(dlg.u(ctx), "counter_robofac_knowledge_dimensional_heuristics")) + (1))
end)
