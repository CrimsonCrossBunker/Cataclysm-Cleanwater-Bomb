-- Defense_Mode dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed", function(ctx)
    return (H.global_var_num("regular_zombies_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed_2", function(ctx)
    return (H.global_var_num("regular_zombies_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_special_zombies_allowed_2", function(ctx)
    return (H.global_var_num("special_zombies_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_special_zombies_allowed", function(ctx)
    return (H.global_var_num("special_zombies_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_spiders_allowed_2", function(ctx)
    return (H.global_var_num("spiders_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_spiders_allowed", function(ctx)
    return (H.global_var_num("spiders_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_triffids_allowed", function(ctx)
    return (H.global_var_num("triffids_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_triffids_allowed_2", function(ctx)
    return (H.global_var_num("triffids_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_robots_allowed", function(ctx)
    return (H.global_var_num("robots_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_robots_allowed_2", function(ctx)
    return (H.global_var_num("robots_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_subspace_allowed_2", function(ctx)
    return (H.global_var_num("subspace_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_subspace_allowed", function(ctx)
    return (H.global_var_num("subspace_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("DinoMod") and (H.global_var_num("dinos_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("DinoMod") and (H.global_var_num("dinos_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("lizardfolk_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("lizardfolk_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("golems_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("golems_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("goblins_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("goblins_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("orcs_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("magiclysm") and (H.global_var_num("orcs_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("megafauna") and (H.global_var_num("megafauna_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("megafauna") and (H.global_var_num("megafauna_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter_2", function(ctx)
    return (services.gameplay.mods.is_loaded("mindovermatter") and (H.global_var_num("mindovermatter_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter", function(ctx)
    return (services.gameplay.mods.is_loaded("mindovermatter") and (H.global_var_num("mindovermatter_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters_2", function(ctx)
    return (services.gameplay.mods.is_loaded("my_sweet_cataclysm") and (H.global_var_num("candymonsters_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters", function(ctx)
    return (services.gameplay.mods.is_loaded("my_sweet_cataclysm") and (H.global_var_num("candymonsters_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("Mythos-Creatures") and (H.global_var_num("mythos_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("Mythos-Creatures") and (H.global_var_num("mythos_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("xedra_evolved") and (H.global_var_num("exodii_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("xedra_evolved") and (H.global_var_num("exodii_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("xedra_evolved") and (H.global_var_num("xedra_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("xedra_evolved") and (H.global_var_num("xedra_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed", function(ctx)
    return (services.gameplay.mods.is_loaded("aftershock") and (H.global_var_num("aftershock_allowed") == 0))
end)

ccb.runtime.handler("dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed_2", function(ctx)
    return (services.gameplay.mods.is_loaded("aftershock") and (H.global_var_num("aftershock_allowed") == 1))
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_trading_allowed", function(ctx)
    return (H.global_var_num("trading_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_trading_allowed_2", function(ctx)
    return (H.global_var_num("trading_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_special_waves_allowed_2", function(ctx)
    return (H.global_var_num("special_waves_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_special_waves_allowed", function(ctx)
    return (H.global_var_num("special_waves_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed_2", function(ctx)
    return (H.global_var_num("portal_storms_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed", function(ctx)
    return (H.global_var_num("portal_storms_allowed") == 1)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_random_events_allowed", function(ctx)
    return (H.global_var_num("random_events_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_advanced_game_options_random_events_allowed_2", function(ctx)
    return (H.global_var_num("random_events_allowed") == 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_regular_zombies_allowed", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_regular_zombies_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_special_zombies_allowed", function(ctx)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_special_zombies_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_spiders_allowed", function(ctx)
    H.set_var("global", nil, ctx, "spiders_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_spiders_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_triffids_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "triffids_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_triffids_allowed", function(ctx)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_robots_allowed", function(ctx)
    H.set_var("global", nil, ctx, "robots_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_robots_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_subspace_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "subspace_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_subspace_allowed", function(ctx)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_dinos_allowed", function(ctx)
    H.set_var("global", nil, ctx, "dinos_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_dinos_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "dinos_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_lizardfolk_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "lizardfolk_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_lizardfolk_allowed", function(ctx)
    H.set_var("global", nil, ctx, "lizardfolk_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_golems_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "golems_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_golems_allowed", function(ctx)
    H.set_var("global", nil, ctx, "golems_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_goblins_allowed", function(ctx)
    H.set_var("global", nil, ctx, "goblins_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_goblins_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "goblins_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_orcs_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "orcs_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_orcs_allowed", function(ctx)
    H.set_var("global", nil, ctx, "orcs_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_megafauna_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "megafauna_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_megafauna_allowed", function(ctx)
    H.set_var("global", nil, ctx, "megafauna_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_mindovermatter_allowed", function(ctx)
    H.set_var("global", nil, ctx, "mindovermatter_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_mindovermatter_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "mindovermatter_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_candymonsters_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "candymonsters_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_candymonsters_allowed", function(ctx)
    H.set_var("global", nil, ctx, "candymonsters_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_mythos_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "mythos_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_mythos_allowed", function(ctx)
    H.set_var("global", nil, ctx, "mythos_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_exodii_allowed", function(ctx)
    H.set_var("global", nil, ctx, "exodii_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_exodii_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "exodii_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_xedra_allowed", function(ctx)
    H.set_var("global", nil, ctx, "xedra_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_xedra_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "xedra_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_aftershock_allowed", function(ctx)
    H.set_var("global", nil, ctx, "aftershock_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_enemy_selection_aftershock_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "aftershock_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_trading_allowed", function(ctx)
    H.set_var("global", nil, ctx, "trading_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_trading_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "trading_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_special_waves_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "special_waves_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_special_waves_allowed", function(ctx)
    H.set_var("global", nil, ctx, "special_waves_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_portal_storms_allowed", function(ctx)
    H.set_var("global", nil, ctx, "portal_storms_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_portal_storms_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "portal_storms_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_random_events_allowed_2", function(ctx)
    H.set_var("global", nil, ctx, "random_events_allowed", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_advanced_game_options_random_events_allowed", function(ctx)
    H.set_var("global", nil, ctx, "random_events_allowed", 0)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_6", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 1)
    H.set_var("global", nil, ctx, "revivication_counter", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_4", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_2", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 1.5)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_5", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 2)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 3)
end)

ccb.runtime.handler("dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_3", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", 5)
end)

ccb.runtime.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", (H.global_var_num("diffulty_modifier")) + 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_4", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", (H.global_var_num("diffulty_modifier")) + (5))
end)

ccb.runtime.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_3", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", (H.global_var_num("diffulty_modifier")) - 1)
end)

ccb.runtime.handler("dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_2", function(ctx)
    H.set_var("global", nil, ctx, "diffulty_modifier", (H.global_var_num("diffulty_modifier")) - (5))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_wave_number", function(ctx)
    ctx:set_conditional("perk_condition", (H.global_var_num("wave_number") >= 1))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_63", function(ctx)
    ctx:set_conditional("perk_condition", (0 == 0))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_65", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_has_trait(H.u(ctx), "perk_slice&dice") == 1) and (H.char_has_trait(H.u(ctx), "perk_bash&mash") == 1) and (H.char_has_trait(H.u(ctx), "perk_knifey") == 1)))
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_64", function(ctx)
    ctx:set_conditional("perk_condition", ((H.char_skill(H.u(ctx), "swimming") >= 5) and (H.char_has_trait(H.u(ctx), "perk_gymrat") == 1)))
end)

ccb.runtime.handler("dlg_cond_dm_merchant_trading_allowed", function(ctx)
    return (H.global_var_num("trading_allowed") == 0)
end)

ccb.runtime.handler("dlg_cond_defense_mode_main_menu_regular_zombies_allowed_special_zombies", function(ctx)
    return ((H.global_var_num("regular_zombies_allowed") == 1) or (H.global_var_num("special_zombies_allowed") == 1) or (H.global_var_num("spiders_allowed") == 1) or (H.global_var_num("triffids_allowed") == 1) or (H.global_var_num("robots_allowed") == 1) or (H.global_var_num("subspace_allowed") == 1) or (H.global_var_num("dinos_allowed") == 1) or (H.global_var_num("lizardfolk_allowed") == 1) or (H.global_var_num("goblins_allowed") == 1) or (H.global_var_num("golems_allowed") == 1) or (H.global_var_num("orcs_allowed") == 1) or (H.global_var_num("megafauna_allowed") == 1) or (H.global_var_num("mindovermatter_allowed") == 1) or (H.global_var_num("candymonsters_allowed") == 1) or (H.global_var_num("mythos_allowed") == 1) or (H.global_var_num("exodii_allowed") == 1) or (H.global_var_num("xedra_allowed") == 1) or (H.global_var_num("aftershock_allowed") == 1))
end)

ccb.runtime.handler("dlg_act_dm_merchant_defense_mode_money_add_npc", function(ctx)
    H.run_eoc("defense_mode_money_add_npc", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_dm_merchant_mercenary_contract_defense_mode_money_add_npc", function(ctx)
    local _n1, _u2 = H.npc(ctx), H.u(ctx)
    if _n1 and _u2 then
        local _pay3 = services.trade.pay(_n1, _u2, 50000)
        if _pay3.ok and _pay3.value == true then
            H.receive_item(_u2, "mercenary_contract", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
    H.run_eoc("defense_mode_money_add_npc", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_dm_merchant_hire_cost_mercenary_contract_defense_mode_money_add", function(ctx)
    local _n4, _u5 = H.npc(ctx), H.u(ctx)
    if _n4 and _u5 then
        local _pay6 = services.trade.pay(_n4, _u5, 50000)
        if _pay6.ok and _pay6.value == true then
            H.receive_item(_u5, "mercenary_contract", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
    H.run_eoc("defense_mode_money_add_npc", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_dm_merchant_2_mercenary_contract_defense_mode_money_add_npc", function(ctx)
    local _n7, _u8 = H.npc(ctx), H.u(ctx)
    if _n7 and _u8 then
        local _pay9 = services.trade.pay(_n7, _u8, 50000)
        if _pay9.ok and _pay9.value == true then
            H.receive_item(_u8, "mercenary_contract", 1, nil)
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
    H.run_eoc("defense_mode_money_add_npc", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_3", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 1)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "your_spawnpoint", { terrain = "bar" }, { z = 0 }, nil, nil, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "your_spawnpoint")
end)

ccb.runtime.handler("dlg_act_defense_mode_defense_mode_game_start_final_setup", function(ctx)
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_2", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 1)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_7", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 1)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_6", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 1)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.eoc_loc_var(H.u(ctx), ctx, "global", "your_spawnpoint", { terrain = "dm_mansion_e2" }, { z = 0 }, nil, nil, nil, false, true, {  }, {  })
    H.teleport_to_var(ctx, "global", nil, "your_spawnpoint")
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_5", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 1)
    H.set_var("global", nil, ctx, "subspace_allowed", 0)
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)

ccb.runtime.handler("dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_4", function(ctx)
    H.set_var("global", nil, ctx, "regular_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "special_zombies_allowed", 0)
    H.set_var("global", nil, ctx, "spiders_allowed", 0)
    H.set_var("global", nil, ctx, "triffids_allowed", 0)
    H.set_var("global", nil, ctx, "robots_allowed", 0)
    H.set_var("global", nil, ctx, "subspace_allowed", 1)
    H.run_eoc("defense_mode_game_start_final_setup", ctx, nil, nil, nil)
end)
