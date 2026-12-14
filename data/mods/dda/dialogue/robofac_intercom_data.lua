local ccb = require("ccb")
local dlg = require("dialogue.shared_helpers")

local INTERCOM_DATA_GROUP_1 = {
    { "dlg_cond_robofac_intercom_sell_portal_storm_data_portal_storm_medium_2", "medium_printout_portal_storm_data", "portal_storm_medium_data_sold", 15 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_portal_data_sold", "HEW_printout_data_portal", "HEW_portal_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_portal_storm_data_sold", "HEW_printout_data_portal_storm", "HEW_portal_storm_data_sold", 15 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_vitrified_data_sold", "HEW_printout_data_vitrified", "HEW_vitrified_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_exodii_data_sold", "HEW_printout_data_exodii", "HEW_exodii_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_temple_data_sold", "HEW_printout_data_strange_temple", "HEW_temple_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_lixa_data_sold", "HEW_printout_data_lixa", "HEW_lixa_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_highlands_data_sold", "HEW_printout_data_highlands", "HEW_highlands_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_labyrinth_data_sold", "HEW_printout_data_labyrinth", "HEW_labyrinth_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_physics_lab_data_sold", "HEW_printout_data_physics_lab", "HEW_physics_lab_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_amigara_data_sold", "HEW_printout_data_amigara", "HEW_amigara_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_radiosphere_data_sold", "HEW_printout_data_radiosphere", "HEW_radiosphere_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_monster_corpse_data_sold", "HEW_printout_data_monster_corpse", "HEW_monster_corpse_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_cabin_reverb_data_sold", "HEW_printout_data_cabin_reverb", "HEW_cabin_reverb_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_cabin_reverb_dimension_data", "HEW_printout_data_cabin_reverb_dimension", "HEW_cabin_reverb_dimension_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_barricaded_church_data_sold", "HEW_printout_data_barricaded_church", "HEW_barricaded_church_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_morgantown_data_sold", "HEW_printout_data_morgantown", "HEW_morgantown_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_string_dimension_data_sold", "HEW_printout_data_string_dimension", "HEW_string_dimension_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_spiral_mine_data_sold", "HEW_printout_data_spiral_mine", "HEW_spiral_mine_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_void_spider_lair_data_sold", "HEW_printout_data_void_spider_lair", "HEW_void_spider_lair_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_portal_storm_dungeon_data", "HEW_printout_data_portal_storm_dungeon", "HEW_portal_storm_dungeon_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_alpha_data_sold", "HEW_printout_data_inner_cabins_open_field", "HEW_inner_cabins_alpha_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_beta_data_sold", "HEW_printout_data_inner_cabins_warped_cabin", "HEW_inner_cabins_beta_data_sold", 1 },
    { "dlg_cond_robofac_intercom_sell_hew_data_hew_inner_cabins_gamma_data_sold", "HEW_printout_data_inner_cabins_home_cabin", "HEW_inner_cabins_gamma_data_sold", 1 },
}
for _, entry in ipairs(INTERCOM_DATA_GROUP_1) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.has_items(dlg.u(ctx), entry[2], 1, 0) and (dlg.global_num(entry[3]) < entry[4]))
    end)
end

ccb.runtime.handler("dlg_cond_robofac_intercom_sell_portal_storm_data_portal_storm_medium", function(ctx)
    return (dlg.has_items(dlg.u(ctx), "small_printout_portal_storm_data", 1, 0) and (dlg.global_num("portal_storm_medium_data_sold") < 15) and (dlg.global_num("portal_storm_small_data_sold") < 3))
end)

local INTERCOM_DATA_GROUP_2 = {
    { "dlg_cond_robofac_intercom_sell_portal_storm_data_small_line_portal", "portal_storm_small_data_sold", 3 },
    { "dlg_cond_robofac_intercom_sell_portal_storm_data_medium_line_portal", "portal_storm_medium_data_sold", 15 },
    { "dlg_cond_robofac_intercom_sell_hew_data_storm_line_hew_portal_storm", "HEW_portal_storm_data_sold", 15 },
    { "dlg_cond_robofac_intercom_sell_hew_data_line_hew_inner_cabins_data_sold", "HEW_inner_cabins_data_sold", 2 },
    { "dlg_cond_robofac_intercom_sell_hew_data_inner_cabins_no_hew_cabin", "HEW_cabin_reverb_dimension_data_sold", 1 },
}
for _, entry in ipairs(INTERCOM_DATA_GROUP_2) do
    ccb.runtime.handler(entry[1], function(ctx)
        return (dlg.global_num(entry[2]) >= entry[3])
    end)
end

ccb.runtime.handler("dlg_act_exodii_merchant_talkjob", function(ctx)
    dlg.consume_item(dlg.u(ctx), "exodii_chop_shop_head", 1, 0)
end)

ccb.runtime.handler("dlg_act_robofac_exodii_info_reward_robofac_intercom_intro_4_2", function(ctx)
    dlg.receive_item(dlg.u(ctx), "armor_riot", 1, nil)
end)

ccb.runtime.handler("dlg_act_robofac_exodii_info_reward_robofac_intercom_intro_4", function(ctx)
    dlg.receive_item(dlg.u(ctx), "usp_9mm", 1, nil)
    dlg.receive_item(dlg.u(ctx), "usp9mag", 2, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_robofac_intercom_sell", function(ctx)
    dlg.consume_item(dlg.u(ctx), "nre_anomaly_printout_data", 1, 0)
    dlg.set_var(dlg.u(ctx), "portal_storm_recordings_sold", (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 10, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_robofac_intercom_sell_2", function(ctx)
    dlg.consume_item(dlg.u(ctx), "large_printout_portal_storm_data", 1, 0)
    dlg.set_var(dlg.u(ctx), "portal_storm_recordings_sold", (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 18, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_portal_storm_medium", function(ctx)
    dlg.turn_in_item(ctx, "medium_printout_portal_storm_data", "portal_storm_medium_data_sold")
    dlg.set_var(dlg.u(ctx), "portal_storm_recordings_sold", (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_portal_storm_data_portal_storm_small_data", function(ctx)
    dlg.turn_in_item(ctx, "small_printout_portal_storm_data", "portal_storm_small_data_sold")
    dlg.set_var(dlg.u(ctx), "portal_storm_recordings_sold", (dlg.var_num(dlg.u(ctx), "portal_storm_recordings_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 1, nil)
end)

local INTERCOM_DATA_GROUP_3 = {
    { "dlg_act_robofac_intercom_sell_hew_data_hew_portal_data_sold", "HEW_printout_data_portal", "HEW_portal_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_portal_storm_data_sold", "HEW_printout_data_portal_storm", "HEW_portal_storm_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_vitrified_data_sold", "HEW_printout_data_vitrified", "HEW_vitrified_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_temple_data_sold", "HEW_printout_data_strange_temple", "HEW_temple_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_lixa_data_sold", "HEW_printout_data_lixa", "HEW_lixa_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_highlands_data_sold", "HEW_printout_data_highlands", "HEW_highlands_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_labyrinth_data_sold", "HEW_printout_data_labyrinth", "HEW_labyrinth_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_amigara_data_sold", "HEW_printout_data_amigara", "HEW_amigara_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_radiosphere_data_sold", "HEW_printout_data_radiosphere", "HEW_radiosphere_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_monster_corpse_data_sold", "HEW_printout_data_monster_corpse", "HEW_monster_corpse_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_cabin_reverb_data_sold", "HEW_printout_data_cabin_reverb", "HEW_cabin_reverb_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_cabin_reverb_dimension_data", "HEW_printout_data_cabin_reverb_dimension", "HEW_cabin_reverb_dimension_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_barricaded_church_data_sold", "HEW_printout_data_barricaded_church", "HEW_barricaded_church_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_morgantown_data_sold", "HEW_printout_data_morgantown", "HEW_morgantown_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_string_dimension_data_sold", "HEW_printout_data_string_dimension", "HEW_string_dimension_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_spiral_mine_data_sold", "HEW_printout_data_spiral_mine", "HEW_spiral_mine_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_void_spider_lair_data_sold", "HEW_printout_data_void_spider_lair", "HEW_void_spider_lair_data_sold" },
    { "dlg_act_robofac_intercom_sell_hew_data_hew_portal_storm_dungeon_data", "HEW_printout_data_portal_storm_dungeon", "HEW_portal_storm_dungeon_data_sold" },
}
for _, entry in ipairs(INTERCOM_DATA_GROUP_3) do
    ccb.runtime.handler(entry[1], function(ctx)
        dlg.turn_in_item(ctx, entry[2], entry[3])
        dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
    end)
end

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_exodii_data_sold_robofac", function(ctx)
    dlg.turn_in_item(ctx, "HEW_printout_data_exodii", "HEW_exodii_data_sold")
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_physics_lab_data_sold", function(ctx)
    dlg.turn_in_item(ctx, "HEW_printout_data_physics_lab", "HEW_physics_lab_data_sold")
    dlg.set_global("robofac_exodii_cbm_knowledge", (dlg.global_num("robofac_exodii_cbm_knowledge")) + (1))
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_alpha_data_sold", function(ctx)
    dlg.turn_in_item(ctx, "HEW_printout_data_inner_cabins_open_field", "HEW_inner_cabins_alpha_data_sold")
    dlg.set_global("HEW_inner_cabins_data_sold", (dlg.global_num("HEW_inner_cabins_data_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_beta_data_sold", function(ctx)
    dlg.turn_in_item(ctx, "HEW_printout_data_inner_cabins_warped_cabin", "HEW_inner_cabins_beta_data_sold")
    dlg.set_global("HEW_inner_cabins_data_sold", (dlg.global_num("HEW_inner_cabins_data_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)

ccb.runtime.handler("dlg_act_robofac_intercom_sell_hew_data_hew_inner_cabins_gamma_data_sold", function(ctx)
    dlg.turn_in_item(ctx, "HEW_printout_data_inner_cabins_home_cabin", "HEW_inner_cabins_gamma_data_sold")
    dlg.set_global("HEW_inner_cabins_data_sold", (dlg.global_num("HEW_inner_cabins_data_sold")) + 1)
    dlg.receive_item(dlg.u(ctx), "RobofacCoin", 5, nil)
end)
