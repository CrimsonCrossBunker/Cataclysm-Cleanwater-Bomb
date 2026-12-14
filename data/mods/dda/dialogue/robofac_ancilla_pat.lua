local ccb = require("ccb")
local hooks = require("ccb_hooks")
local dlg = require("dialogue.shared_helpers")
local services = ccb.services

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_waiting_on_pat", function(ctx)
    return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_gave_gear", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_started_earpiece", "")))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_waiting_on_pat", ""))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 172800) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_chatting_on_radio", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_bio_radio", function(ctx)
    return ((dlg.has_trait(dlg.u(ctx), "Hub01_CBM_Interface") == 1) and dlg.has_items(dlg.u(ctx), "integrated_ar", 1, 0) and dlg.char_has_bionic(dlg.u(ctx), "bio_radio") and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_gave_gear", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_said_use_the_earpiece", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_knows_u_cyborg", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_knows_u_hub01_cyborg", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_gave_transponder_CBM", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_waiting_on_pat_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_started_earpiece", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_finished_earpiece", "")))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_chatting_on_radio", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_pat_recon", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_partners", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_talked_about_recon", ""))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_pat_recon"), 1) < 259200))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_timer_pat_recon_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_partners", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_mws_4", ""))) and ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_talked_about_recon", ""))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_pat_recon"), 1) >= 259200))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_robofac_pat_lost_signal_highlands_robofac_pat", function(ctx)
    return ((dlg.global_num("robofac_pat_lost_signal_highlands") == 1) or (dlg.global_num("robofac_pat_lost_signal_string_dimension") == 1) or (dlg.global_num("robofac_pat_lost_signal_radiosphere") == 1) or (dlg.global_num("robofac_pat_lost_signal_spider_dimension") == 1) or (dlg.global_num("robofac_pat_lost_signal_cabin_reverb") == 1) or (dlg.global_num("robofac_pat_lost_signal_labyrinth") == 1) or (dlg.global_num("robofac_pat_lost_signal_portal_storm_dungeon") == 1))
end)

local ANCILLA_PAT_GROUP_1 = {
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_highlands", "robofac_pat_lost_signal_highlands" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_portal", "robofac_pat_lost_signal_portal_storm_dungeon" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_spider", "robofac_pat_lost_signal_spider_dimension" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_cabin", "robofac_pat_lost_signal_cabin_reverb" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal", "robofac_pat_lost_signal_radiosphere" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_labyrinth", "robofac_pat_lost_signal_labyrinth" },
    { "dlg_cond_robofac_merc_pat_lost_signal_robofac_pat_lost_signal_string", "robofac_pat_lost_signal_string_dimension" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) == 1)
    end)
end

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_2", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_gave_gear", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_started_earpiece", "")))) and (not (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 1209600)) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_talked_about_gear_improvement", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_4", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_gave_gear", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_started_earpiece", "")))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 1209600) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_talked_about_gear_improvement", "")))))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_3", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_remaking_glasses", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_chatting_on_radio", "")))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat", function(ctx)
    return (("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_remaking_earpiece", ""))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_chatting_on_radio", "")))) and (dlg.time_since(dlg.global_num_opt("robofac_timer_waiting_on_pat"), 1) >= 86400))
end)

local ANCILLA_PAT_GROUP_2 = {
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_radio", "bio_radio" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_fingerhack", "bio_fingerhack" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_tattoo_led", "bio_tattoo_led" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_lockpick", "bio_lockpick" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_shotgun", "bio_shotgun" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_alarm", "bio_alarm" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_claws", "bio_claws" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_uncanny_dodge", "bio_uncanny_dodge" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_emp_armgun", "bio_emp_armgun" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_lighter", "bio_lighter" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_ankles", "bio_ankles" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_taser", "bio_taser" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_meteorologist", "bio_meteorologist" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_cloak", "bio_cloak" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_chain_lightning", "bio_chain_lightning" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_razors", "bio_razors" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_armor_eyes", "bio_armor_eyes" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_face_mask", "bio_face_mask" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_probability_travel", "bio_probability_travel" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_blade", "bio_blade" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_cable", "bio_cable" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_laser", "bio_laser" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_syringe", "bio_syringe" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_multimeter", "bio_multimeter" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_night", "bio_night" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_electrokit", "bio_electrokit" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_surgical_razor", "bio_surgical_razor" },
    { "dlg_cond_robofac_merc_pat_tell_u_cyborg_bio_tools", "bio_tools" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_chatting_on_radio", "")))) and dlg.char_has_bionic(dlg.u(ctx), entry[2]))
    end)
end

ccb.runtime.handler("dlg_cond_robofac_merc_pat_advice_robofac_pat_exodii_warehouse_robofac", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_EXODII_WAREHOUSE") and (dlg.time_since(dlg.global_num_opt("robofac_timer_pat_warehouse"), 1) < 604800))
end)

ccb.runtime.handler("dlg_cond_robofac_merc_pat_advice_robofac_pat_exodii_warehouse_robofac_2", function(ctx)
    return (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_EXODII_WAREHOUSE") and (dlg.time_since(dlg.global_num_opt("robofac_timer_pat_warehouse"), 1) >= 604800))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_5", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 1) and (dlg.global_num("HEW_vitrified_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_1"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_vitrified", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_lixa", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 2) and (dlg.global_num("HEW_lixa_data_sold") < 1) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_lixa", "")))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_INTERCOM_LIXA_SM_1"))) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_2"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "dialogue_intercom_completed_robofac_intercom_lixa_sm_1", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_4", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 3) and (dlg.global_num("HEW_temple_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_3"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_strange_temple", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 4) and (dlg.global_num("HEW_amigara_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_4"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_amigara", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_2", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 5) and (dlg.global_num("HEW_exodii_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_5"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_exodii", "")))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "general_meeting_u_met_Rubik", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_6", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 6) and (dlg.global_num("HEW_physics_lab_data_sold") < 1) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_physics_lab", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_3", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 7) and (dlg.global_num("HEW_monster_corpse_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_7"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_monster_corpse", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_8", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 8) and (dlg.global_num("HEW_barricaded_church_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_8"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_rural_church", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_7", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 9) and (dlg.global_num("HEW_morgantown_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_9"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_morgantown", "")))))
end)

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_hew_9", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 10) and (dlg.global_num("HEW_cabin_reverb_data_sold") < 1) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_10"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_cabin_reverb", "")))))
end)

local ANCILLA_PAT_GROUP_3 = {
    { "dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac", 11, "MISSION_ROBOFAC_PAT_RECON_11", "robofac_pat_saw_radio_tower_reverberation_mp3" },
    { "dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac_3", 12, "MISSION_ROBOFAC_PAT_RECON_12", "robofac_pat_saw_spiral_mine" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        return ((dlg.global_num("robofac_pat_recon_random_loc") == entry[2]) and (not (dlg.has_mission(dlg.u(ctx), entry[3]))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), entry[4], "")))))
    end)
end

ccb.runtime.handler("dlg_cond_pat_recon_directions_yes_robofac_pat_recon_random_loc_robofac_2", function(ctx)
    return ((dlg.global_num("robofac_pat_recon_random_loc") == 13) and (not (dlg.has_mission(dlg.u(ctx), "MISSION_ROBOFAC_PAT_RECON_13"))) and (not ("yes" == (dlg.var_str(dlg.u(ctx), "robofac_pat_saw_scarlet_storm", "")))) and (dlg.global_num("player_saw_scarlet_storm") ~= 1))
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_1_nc_robofac_scientist", function(ctx)
    dlg.receive_item(dlg.u(ctx), "exodii_chop_shop_head", 1, nil)
    dlg.consume_item(dlg.npc(ctx), "exodii_chop_shop_head", 1, 0)
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_1", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n173 = dlg.npc(ctx)
    if _n173 then services.npcs.add_faction_rep(_n173, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_exodii_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n174 = dlg.npc(ctx)
    if _n174 then services.npcs.add_faction_rep(_n174, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_kill_orders_1", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n175 = dlg.npc(ctx)
    if _n175 then services.npcs.add_faction_rep(_n175, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_kill_orders_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    local _n176 = dlg.npc(ctx)
    if _n176 then services.npcs.add_faction_rep(_n176, -100) end
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_smokes_yes", function(ctx)
    dlg.consume_item(dlg.u(ctx), "cig", 2, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_complete", function(ctx)
    dlg.consume_item(dlg.u(ctx), "eink_tablet_pc", 2, 0)
    dlg.consume_item(dlg.u(ctx), "ar_glasses_advanced", 1, 0)
    dlg.consume_item(dlg.u(ctx), "two_way_radio", 2, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_mvas_hvah_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "eink_tablet_pc", 1, 0)
    dlg.consume_item(dlg.u(ctx), "military_vis_aug_system", 1, 0)
    dlg.consume_item(dlg.u(ctx), "two_way_radio", 1, 0)
end)

local ANCILLA_PAT_GROUP_4 = {
    { "dlg_act_robofac_merc_pat_robofac_timer_waiting_on_pat", "robofac_timer_waiting_on_pat" },
    { "dlg_act_pat_recon_directions_intro_robofac_timer_pat_recon", "robofac_timer_pat_recon" },
    { "dlg_act_robofac_merc_pat_advice_exodii_mission_warehouse_robofac_timer", "robofac_timer_pat_warehouse" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_4) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], services.turn())
    end)
end

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_mission_friend_1_mvas_hvah", function(ctx)
    dlg.consume_item(dlg.u(ctx), "eink_tablet_pc", 1, 0)
    dlg.consume_item(dlg.u(ctx), "robofac_head_rig_ar", 1, 0)
    dlg.consume_item(dlg.u(ctx), "two_way_radio", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_timer_waiting_on_pat_2", function(ctx)
    dlg.set_global("robofac_timer_waiting_on_pat", services.turn())
    dlg.receive_item(dlg.u(ctx), "ar_glasses_advanced_pat", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_merc_pat_give_earpiece", function(ctx)
    if "military_vis_aug_system" == (dlg.var_str(dlg.u(ctx), "robofac_pat_is_holding", "")) then
        dlg.receive_item(dlg.u(ctx), "military_vis_aug_system", 1, nil)
        dlg.receive_item(dlg.u(ctx), "pat_earpiece", 1, nil)
        dlg.set_var(dlg.u(ctx), "robofac_pat_gave_gear", "yes")
    else
        dlg.receive_item(dlg.u(ctx), "robofac_head_rig_ar", 1, nil)
        dlg.receive_item(dlg.u(ctx), "pat_earpiece", 1, nil)
        dlg.set_var(dlg.u(ctx), "robofac_pat_gave_gear", "yes")
    end
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_robofac_pat_recon_random_loc_robofac_timer_pat", function(ctx)
    dlg.set_global("robofac_pat_recon_random_loc", services.random.native_int(0, dlg.round_half_away(13)))
    dlg.set_global("robofac_timer_pat_recon", services.turn())
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_3", function(ctx)
    dlg.consume_item(dlg.u(ctx), "eink_tablet_pc", 2, 0)
    dlg.consume_item(dlg.u(ctx), "ar_glasses_advanced", 1, 0)
    dlg.consume_item(dlg.u(ctx), "two_way_radio", 2, 0)
    dlg.set_global("robofac_timer_waiting_on_pat", services.turn())
end)

local ANCILLA_PAT_GROUP_5 = {
    { "dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat", "RobofacCoin", 10 },
    { "dlg_act_robofac_merc_pat_make_earpiece_mvas_robofac_timer_waiting_on_pat", "military_vis_aug_system", 1 },
    { "dlg_act_robofac_merc_pat_make_earpiece_hvah_robofac_timer_waiting_on_pat", "robofac_head_rig_ar", 1 },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_5) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.consume_item(dlg.u(ctx), entry[2], entry[3], 0)
        dlg.set_global("robofac_timer_waiting_on_pat", services.turn())
    end)
end

ccb.runtime.handler("dlg_act_robofac_merc_pat_gear_menu_robofac_timer_waiting_on_pat_2", function(ctx)
    dlg.receive_item(dlg.u(ctx), "ar_glasses_advanced_pat", 1, nil)
    dlg.set_global("robofac_timer_waiting_on_pat", services.turn())
end)

local ANCILLA_PAT_GROUP_6 = {
    { "dlg_act_robofac_merc_pat_robofac_merc_pat_remake_earpiece_done", "pat_earpiece" },
    { "dlg_act_robofac_merc_pat_advice_mission_old_guard_rep_1", "grenade" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_6) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.receive_item(dlg.u(ctx), entry[2], 1, nil)
    end)
end

ccb.runtime.handler("dlg_act_robofac_merc_pat_tell_u_cyborg_hub01_ar_infolink_yes_bio_radio", function(ctx)
    dlg.lose_bionic(dlg.u(ctx), "bio_radio")
    dlg.add_bionic(dlg.u(ctx), "bio_radio_pat")
end)

ccb.runtime.handler("dlg_act_robofac_merc_pat_lens_on_enter", function(ctx)
    dlg.consume_item(dlg.u(ctx), "robofac_lens_helmet", 1, 0)
    dlg.receive_item(dlg.u(ctx), "robofac_lens_helmet_pat", 1, nil)
end)

local ANCILLA_PAT_GROUP_7 = {
    { "dlg_act_robofac_merc_pat_poi_lost_signal_string_dimension_robofac_pat", "robofac_pat_lost_signal_string_dimension" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_labyrinth_robofac_pat_lost", "robofac_pat_lost_signal_labyrinth" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_radiosphere_robofac_pat_lost", "robofac_pat_lost_signal_radiosphere" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_cabin_reverb_robofac_pat_lost", "robofac_pat_lost_signal_cabin_reverb" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_spider_dimension_robofac_pat", "robofac_pat_lost_signal_spider_dimension" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_portal_storm_dungeon_robofac", "robofac_pat_lost_signal_portal_storm_dungeon" },
    { "dlg_act_robofac_merc_pat_poi_lost_signal_highlands_robofac_pat_lost", "robofac_pat_lost_signal_highlands" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_7) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.set_global(entry[2], 0)
    end)
end

ccb.runtime.handler("dlg_act_pat_advice_mission_robofac_intercom_robot_sm_1_robofac_merc_pat", function(ctx)
    dlg.receive_item(dlg.u(ctx), "manual_electronics", 1, nil)
    dlg.receive_item(dlg.u(ctx), "mag_electronics", 1, nil)
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_timer_robofac_chop_shop_hates_you", function(ctx)
    dlg.schedule_for_actor(dlg.rand_int(60, 120), "dda:exodii_robofac.robofac_chop_shop_hates_you", dlg.u(ctx))
    dlg.set_global("robofac_chop_shop_mercs_spotted", 1)
    if (dlg.global_num("robofac_chop_shop_scientist_1_is_dead") == 1) and (not (dlg.global_num("robofac_chop_shop_scientist_1_kill_orders") == 1)) then
        dlg.adjust_faction_standing("robofac", (-100), "=")
        hooks.call("dda:exodii_robofac.robofac_lock_intercom", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_robofac_chop_shop_scientist_1_is_dead", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n96 = dlg.npc(ctx)
    if _n96 then services.npcs.add_faction_rep(_n96, -100) end
    if (dlg.global_num("robofac_chop_shop_scientist_1_is_dead") == 1) and (not (dlg.global_num("robofac_chop_shop_scientist_1_kill_orders") == 1)) then
        dlg.adjust_faction_standing("robofac", (-100), "=")
        hooks.call("dda:exodii_robofac.robofac_lock_intercom", { actor = dlg.u(ctx), target = dlg.npc(ctx) })
    end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_5", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n97 = dlg.npc(ctx)
    if _n97 then services.npcs.add_faction_rep(_n97, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n98 = dlg.npc(ctx)
    if _n98 then services.npcs.add_faction_rep(_n98, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_6", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n99 = dlg.npc(ctx)
    if _n99 then services.npcs.add_faction_rep(_n99, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_4", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n100 = dlg.npc(ctx)
    if _n100 then services.npcs.add_faction_rep(_n100, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n101 = dlg.npc(ctx)
    if _n101 then services.npcs.add_faction_rep(_n101, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_success_timer_robofac_chop_shop", function(ctx)
    ccb.presentation.notice(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Fuck this, this hellhole isn't worth it.  Let's get out of here.\"  The group unceremoniously packs up and leaves.")))
    dlg.schedule_for_actor(5, "dda:exodii_robofac.robofac_chop_shop_clean_up_mercs", dlg.u(ctx))
    dlg.assign_activity(dlg.u(ctx), "ACT_GENERIC_EOC", 10)
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_failure_2", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n102 = dlg.npc(ctx)
    if _n102 then services.npcs.add_faction_rep(_n102, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_failure", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n103 = dlg.npc(ctx)
    if _n103 then services.npcs.add_faction_rep(_n103, -100) end
end)

ccb.runtime.handler("dlg_act_nc_ancilla_boss_chop_shop_2_3", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The mercenary makes a quick hand motion and shouts \"Kill'em!\"")), "neutral")
    local _n104 = dlg.npc(ctx)
    if _n104 then services.npcs.add_faction_rep(_n104, -100) end
end)

local ANCILLA_PAT_GROUP_8 = {
    { "dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop_reported", 120, 240, "dda:exodii_robofac.robofac_chop_shop_reported_you_to_hub" },
    { "dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop_hates_you", 60, 120, "dda:exodii_robofac.robofac_chop_shop_hates_you" },
}
for _, entry in ipairs(ANCILLA_PAT_GROUP_8) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.schedule_for_actor(dlg.rand_int(entry[2], entry[3]), entry[4], dlg.u(ctx))
    end)
end

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_timer_robofac_chop_shop", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    dlg.schedule_for_actor(dlg.rand_int(120, 240), "dda:exodii_robofac.robofac_chop_shop_scientist_1_reported_you_to_hub", dlg.u(ctx))
    local _n105 = dlg.npc(ctx)
    if _n105 then services.npcs.add_faction_rep(_n105, -100) end
end)

ccb.runtime.handler("dlg_act_nc_robofac_scientist_chop_shop_questions_timer_robofac_chop", function(ctx)
    services.messages.add(ctx:expand_text(services.translate("The scientist covers their face with their arms \"No, please!\"")), "neutral")
    dlg.schedule_for_actor(dlg.rand_int(120, 240), "dda:exodii_robofac.robofac_chop_shop_scientist_1_reported_you_to_hub", dlg.u(ctx))
    local _n106 = dlg.npc(ctx)
    if _n106 then services.npcs.add_faction_rep(_n106, -100) end
end)
