-- DDA dialogue_backgrounds
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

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
    return (H.char_cash(H.u(ctx)) >= (100000))
end)

ccb.runtime.handler("dlg_cond_boss_brigitte_lacroix_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (H.char_has_trait(H.npc(ctx), "BOSS_Brigitte_LaCroix_01") == 1) and (not ("Brigitte_LaCroix" == (H.var_str("actor", H.u(ctx), ctx, "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_lapin_01_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (H.char_has_trait(H.npc(ctx), "BOSS_Lapin_01") == 1) and (not ("lapin" == (H.var_str("actor", H.u(ctx), ctx, "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_nc_farmer_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (H.char_has_trait(H.npc(ctx), "BOSS_NC_FARMER_01") == 1) and (not ("farmer" == (H.var_str("actor", H.u(ctx), ctx, "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_boss_nc_survivor_chef_story1_npc_randomize_dialogue_direction", function(ctx)
    return ((H.global_var_num("npc_randomize_dialogue_direction") == 1) and (H.char_has_trait(H.npc(ctx), "BOSS_NC_SURVIVOR_CHEF_01") == 1) and (not ("chef" == (H.var_str("actor", H.u(ctx), ctx, "BOSS_mission_directions", "")))))
end)

ccb.runtime.handler("dlg_cond_comp_find_refugee_center", function(ctx)
    return (H.global_var_num("find_refugee_center") ~= 1)
end)

ccb.runtime.handler("dlg_cond_comp_find_refugee_center_2", function(ctx)
    return (H.global_var_num("find_refugee_center") == 1)
end)

ccb.runtime.handler("dlg_act_lixa_experiment_backup_data", function(ctx)
    H.consume_item(H.u(ctx), "usb_drive_nano", 1, 0)
    H.receive_item(H.u(ctx), "lixa_data", 1, nil)
end)

ccb.runtime.handler("dlg_act_marloss_voice_offer_berry", function(ctx)
    H.receive_item(H.u(ctx), "marloss_berry", 1, nil)
end)

ccb.runtime.handler("dlg_act_bgss_prepper_2_maps_bgss_prepper_2_sold", function(ctx)
    local _n34, _u35 = H.npc(ctx), H.u(ctx)
    if _n34 and _u35 then services.trade.pay(_n34, _u35, 100000) end
end)

ccb.runtime.handler("dlg_act_bgss_prepper_2_sold", function(ctx)
    H.receive_item(H.u(ctx), "survivormap", 1, nil)
end)

ccb.runtime.handler("dlg_act_comp_find_refugee_center", function(ctx)
    H.set_var("global", nil, ctx, "find_refugee_center", 1)
end)

ccb.runtime.handler("dlg_act_msu14_docs_success_msu14_main", function(ctx)
    H.receive_item(H.u(ctx), "schematics_secubot", 1, nil)
end)

ccb.runtime.handler("dlg_act_mission_science_rep_2_computer_download", function(ctx)
    H.consume_item(H.u(ctx), "usb_drive_nano", 1, 0)
    H.receive_group(H.u(ctx), "mission_science_rep_2_secure_usb_download", 1)
end)

ccb.runtime.handler("dlg_act_mission_science_rep_3_computer_download", function(ctx)
    H.consume_item(H.u(ctx), "usb_drive_nano", 1, 0)
    H.receive_group(H.u(ctx), "mission_science_rep_3_secure_usb_download", 1)
end)

ccb.runtime.handler("dlg_act_mission_science_rep_4_computer_download", function(ctx)
    H.consume_item(H.u(ctx), "usb_drive_nano", 1, 0)
    H.receive_group(H.u(ctx), "mission_science_rep_4_secure_usb_download", 1)
end)

ccb.runtime.handler("dlg_act_comp_train_data_download", function(ctx)
    H.consume_item(H.u(ctx), "usb_drive_nano", 1, 0)
    H.receive_group(H.u(ctx), "mission_science_rep_5_secure_usb_download", 1)
end)

ccb.runtime.handler("dlg_cond_cabin_tunnel_shadow_sleep_1_limb_score_reaction_2", function(ctx)
    return (((function() local g = H.safe_id('limb_score', "reaction"); if not H.u(ctx) or not g then return 0 end; local r = services.characters.limb_score(H.u(ctx), g, "head"); return (r.ok and r.value) or 0 end)()) < 0.3)
end)

ccb.runtime.handler("dlg_cond_cabin_tunnel_shadow_sleep_1_limb_score_reaction", function(ctx)
    return (((function() local g = H.safe_id('limb_score', "reaction"); if not H.u(ctx) or not g then return 0 end; local r = services.characters.limb_score(H.u(ctx), g, "head"); return (r.ok and r.value) or 0 end)()) >= 0.3)
end)

ccb.runtime.handler("dlg_cond_bgss_hospital_2_story4", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_BGSS_hospital_2_started_quest", "")))) and (not (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_BGSS_hospital_2_asked_about_quest", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_timers_hospital_2_asked_about_quest"), 1) < 28800))))
end)

ccb.runtime.handler("dlg_cond_bgss_prepper_1_lmoe", function(ctx)
    return ((not (H.char_has_mission(H.u(ctx), "directions_prepper_1_SHELTER"))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_BGSS_prepper_1_found_computer", "")))) and (not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_BGSS_prepper_1_finished_quest", "")))) and (not (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_BGSS_prepper_1_asked_about_quest", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_timers_prepper_1_asked_about_quest"), 1) < 28800))))
end)

ccb.runtime.handler("dlg_cond_bgss_rural_1_story3", function(ctx)
    return ((not ("yes" == (H.var_str("actor", H.u(ctx), ctx, "mission_BGSS_rural_1_started_quest", "")))) and (not (("yes" == (H.var_str("actor", H.u(ctx), ctx, "general_BGSS_rural_1_asked_about_quest", ""))) and (H.time_since(H.var_num_opt(H.u(ctx), "timer_timers_rural_1_asked_about_quest"), 1) < 28800))))
end)

ccb.runtime.handler("dlg_act_cabin_tunnel_shadow_sleep_portal_inner_cabins", function(ctx)
    H.run_eoc("EOC_PORTAL_INNER_CABINS", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_bgss_hospital_2_story4_success_hospital_2_make_mission", function(ctx)
    H.run_eoc("EOC_HOSPITAL_2_MAKE_MISSION", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the cabin on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_hospital_2_story4_failure_bgss_hospital_2_cabinfailure", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_timers_hospital_2_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bgss_prepper_1_lmoe_success_prepper_1_make_mission", function(ctx)
    H.run_eoc("EOC_PREPPER_1_MAKE_MISSION", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the LMOE shelter on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_prepper_1_lmoe_failure_bgss_prepper_1_shelterfailure", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_timers_prepper_1_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bgss_rural_1_story3_success_rural_1_make_mission", function(ctx)
    H.run_eoc("EOC_RURAL_1_MAKE_MISSION", ctx, nil, nil, nil)
    ccb.presentation.notice(ctx:expand_text(services.translate("<npc_name> marks the location of the farm on your map.")))
end)

ccb.runtime.handler("dlg_act_bgss_rural_1_story3_failure_bgss_rural_1_farmfailure", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "timer_timers_rural_1_asked_about_quest", services.turn())
end)

ccb.runtime.handler("dlg_act_bio_adjust_your_hair_reset_all_artificial_hair_types", function(ctx)
    H.run_eoc("reset_all_artificial_hair_types", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_15", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_buzzcut" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_12", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_crewcut" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_14", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_short" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_3", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_short_no_fringe" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_5", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_short_over_eye" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_8", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_modern" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_4", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_detective" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_10", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_medium" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_18", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_puff" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_13", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_mohawk" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_23", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_beaded" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_19", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_curls" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_9", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_super_princess" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_17", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_long_mohawk" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_6", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_long" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_24", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_long_over_eye" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_16", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_mullet" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_22", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_bun" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_25", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_messy" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_punk_long" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_7", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_very_long" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_21", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_twintails" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_2", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_braid" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_11", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_extremely_long" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_hair_reset_all_hair_types_morale_morale_haircut_20", function(ctx)
    H.run_eoc("reset_all_hair_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_haircut"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
    H.run_eoc("reset_natural_hair_color", ctx, { ["trait_id"] = "hair_body_length" }, nil, nil)
end)

ccb.runtime.handler("dlg_act_cut_your_beard_reset_all_beard_types_morale_morale_shave", function(ctx)
    H.run_eoc("reset_all_beard_types", ctx, nil, nil, nil)
    do local _g = H.safe_id('morale', "morale_shave"); if H.u(ctx) and _g then services.morale.add(H.u(ctx), _g, 3, 5, { duration = services.time.duration_from_turns(1800), decay_start = services.time.duration_from_turns(1800) }) end end
end)

ccb.runtime.handler("dlg_act_vitrified_bookcase_talk_main_swap_glass_book_for_eyes", function(ctx)
    H.run_eoc("EOC_swap_glass_book_for_eyes", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_vitrified_pool_talk_main_swap_glass_boat_for_legs", function(ctx)
    H.run_eoc("EOC_swap_glass_boat_for_legs", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_vitrified_soil_talk_main_swap_glass_apple_for_arms", function(ctx)
    H.run_eoc("EOC_swap_glass_apple_for_arms", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_vitrified_doll_talk_main_repair_imperfect_doll", function(ctx)
    H.run_eoc("EOC_repair_imperfect_doll", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_xedra_merc_haunting_timer_haunting_spawn", function(ctx)
    do local _t = math.max(1, H.rand_int(20, 30)); if services.characters then ccb.tasks.after(_t, "eoc:EOC_HAUNTING", nil) end end
    H.run_eoc("EOC_HAUNTING_SPAWN", ctx, nil, nil, nil)
    do local _p, _g = (H.creature_snap(H.u(ctx)) or {}).position, H.safe_id('terrain_furniture_transform', "merc_spike_transform"); if _p and _g then services.world.transform_radius(_p, 5, _g, nil) end end
end)

ccb.runtime.handler("dlg_act_msu14_unit_access_capture_generic_nre_anomaly", function(ctx)
    H.run_eoc("capture_generic_nre_anomaly", ctx, nil, nil, nil)
    H.eoc_spawn_item(H.u(ctx), "melchior_science_doc", 1, false, false, nil)
    H.set_var("actor", H.u(ctx), ctx, "counter_robofac_knowledge_dimensional_heuristics", (H.var_num(H.u(ctx), "counter_robofac_knowledge_dimensional_heuristics")) + (1))
end)
