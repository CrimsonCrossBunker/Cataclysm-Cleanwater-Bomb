local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if ok then
        return gid
    end
    return nil
end

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function has_trait(actor, trait_id)
    if not actor then
        return false
    end
    local r = services.mutations.has_id_text(actor, trait_id)
    return r.ok and r.value == true
end

local function skill_level(actor, skill_id)
    if not actor then
        return 0
    end
    local r = services.skills.level(actor, skill_id)
    return (r.ok and r.value) or 0
end

local function ctx_actor(ctx)
    return (ctx and ctx.speaker and ctx:speaker()) or services.characters.avatar()
end

local function set_spawnpoint_and_teleport(actor, terrain_id)
    if not actor then
        return
    end
    local snap_r = services.characters.snapshot(actor)
    local pos = snap_r.ok and snap_r.value and snap_r.value.creature and snap_r.value.creature.position or nil
    if not pos then
        return
    end
    local target_omt = services.overmap.find_target(pos:project_to("omt"), { terrain = terrain_id }, { z = 0 })
    if not target_omt then
        return
    end
    local dest = target_omt:project_to("ms")
    services.variables.set_global("your_spawnpoint", dest)
    services.relocation.teleport_character(actor, dest)
end

-- Predicate and action handler names in menu_screen.data.lua follow legacy _2 suffix splits.
local FLAG_TOGGLES = {
    {
        var = "regular_zombies_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_regular_zombies_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_regular_zombies_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_regular_zombies_allowed_2",
    },
    {
        var = "special_zombies_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_special_zombies_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_special_zombies_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_special_zombies_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_special_zombies_allowed_2",
    },
    {
        var = "spiders_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_spiders_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_spiders_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_spiders_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_spiders_allowed_2",
    },
    {
        var = "triffids_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_triffids_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_triffids_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_triffids_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_triffids_allowed",
    },
    {
        var = "robots_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_robots_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_robots_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_robots_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_robots_allowed_2",
    },
    {
        var = "subspace_allowed",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_subspace_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_subspace_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_subspace_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_subspace_allowed",
    },
    {
        var = "dinos_allowed",
        mod_id = "DinoMod",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_dinomod_dinos_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_dinos_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_dinos_allowed_2",
    },
    {
        var = "lizardfolk_allowed",
        mod_id = "magiclysm",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_magiclysm_lizardfolk_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_lizardfolk_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_lizardfolk_allowed",
    },
    {
        var = "golems_allowed",
        mod_id = "magiclysm",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_magiclysm_golems_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_golems_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_golems_allowed",
    },
    {
        var = "goblins_allowed",
        mod_id = "magiclysm",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_magiclysm_goblins_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_goblins_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_goblins_allowed_2",
    },
    {
        var = "orcs_allowed",
        mod_id = "magiclysm",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_magiclysm_orcs_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_orcs_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_orcs_allowed",
    },
    {
        var = "megafauna_allowed",
        mod_id = "megafauna",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_megafauna_megafauna_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_megafauna_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_megafauna_allowed",
    },
    {
        var = "mindovermatter_allowed",
        mod_id = "mindovermatter",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_mindovermatter_mindovermatter",
        act_one = "dlg_act_defense_mode_enemy_selection_mindovermatter_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_mindovermatter_allowed_2",
    },
    {
        var = "candymonsters_allowed",
        mod_id = "my_sweet_cataclysm",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_my_sweet_cataclysm_candymonsters",
        act_one = "dlg_act_defense_mode_enemy_selection_candymonsters_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_candymonsters_allowed",
    },
    {
        var = "mythos_allowed",
        mod_id = "Mythos-Creatures",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_mythos_creatures_mythos_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_mythos_allowed_2",
        act_zero = "dlg_act_defense_mode_enemy_selection_mythos_allowed",
    },
    {
        var = "exodii_allowed",
        mod_id = "xedra_evolved",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed_2",
        cond_one = "dlg_cond_defense_mode_enemy_selection_xedra_evolved_exodii_allowed",
        act_one = "dlg_act_defense_mode_enemy_selection_exodii_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_exodii_allowed_2",
    },
    {
        var = "xedra_allowed",
        mod_id = "xedra_evolved",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_xedra_evolved_xedra_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_xedra_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_xedra_allowed_2",
    },
    {
        var = "aftershock_allowed",
        mod_id = "aftershock",
        cond_zero = "dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed",
        cond_one = "dlg_cond_defense_mode_enemy_selection_aftershock_aftershock_allowed_2",
        act_one = "dlg_act_defense_mode_enemy_selection_aftershock_allowed",
        act_zero = "dlg_act_defense_mode_enemy_selection_aftershock_allowed_2",
    },
    {
        var = "trading_allowed",
        cond_zero = "dlg_cond_defense_mode_advanced_game_options_trading_allowed",
        cond_one = "dlg_cond_defense_mode_advanced_game_options_trading_allowed_2",
        act_one = "dlg_act_defense_mode_advanced_game_options_trading_allowed",
        act_zero = "dlg_act_defense_mode_advanced_game_options_trading_allowed_2",
    },
    {
        var = "special_waves_allowed",
        cond_zero = "dlg_cond_defense_mode_advanced_game_options_special_waves_allowed_2",
        cond_one = "dlg_cond_defense_mode_advanced_game_options_special_waves_allowed",
        act_one = "dlg_act_defense_mode_advanced_game_options_special_waves_allowed_2",
        act_zero = "dlg_act_defense_mode_advanced_game_options_special_waves_allowed",
    },
    {
        var = "portal_storms_allowed",
        cond_zero = "dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed_2",
        cond_one = "dlg_cond_defense_mode_advanced_game_options_portal_storms_allowed",
        act_one = "dlg_act_defense_mode_advanced_game_options_portal_storms_allowed",
        act_zero = "dlg_act_defense_mode_advanced_game_options_portal_storms_allowed_2",
    },
    {
        var = "random_events_allowed",
        cond_zero = "dlg_cond_defense_mode_advanced_game_options_random_events_allowed",
        cond_one = "dlg_cond_defense_mode_advanced_game_options_random_events_allowed_2",
        act_one = "dlg_act_defense_mode_advanced_game_options_random_events_allowed_2",
        act_zero = "dlg_act_defense_mode_advanced_game_options_random_events_allowed",
    },
}

local ALL_ENEMY_FLAGS = {
    "regular_zombies_allowed",
    "special_zombies_allowed",
    "spiders_allowed",
    "triffids_allowed",
    "robots_allowed",
    "subspace_allowed",
    "dinos_allowed",
    "lizardfolk_allowed",
    "goblins_allowed",
    "golems_allowed",
    "orcs_allowed",
    "megafauna_allowed",
    "mindovermatter_allowed",
    "candymonsters_allowed",
    "mythos_allowed",
    "exodii_allowed",
    "xedra_allowed",
    "aftershock_allowed",
}

local DIFFICULTY_PRESETS = {
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_6", modifier = 1, revivication = 1 },
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_4", modifier = 1 },
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_2", modifier = 1.5 },
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_5", modifier = 2 },
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier",   modifier = 3 },
    { id = "dlg_act_defense_mode_difficulty_selection_menu_diffulty_modifier_3", modifier = 5 },
}

local DIFFICULTY_DELTAS = {
    { id = "dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier",   delta = 1 },
    { id = "dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_4", delta = 5 },
    { id = "dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_3", delta = -1 },
    { id = "dlg_act_defense_mode_custom_difficulty_menu_diffulty_modifier_2", delta = -5 },
}

local PRESET_BASE_FLAGS = {
    "regular_zombies_allowed",
    "special_zombies_allowed",
    "spiders_allowed",
    "triffids_allowed",
    "robots_allowed",
    "subspace_allowed",
}

local GAME_PRESETS = {
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_3",
        enable = "regular_zombies_allowed",
        terrain = "bar",
        start_game = false,
    },
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_2",
        enable = "regular_zombies_allowed",
        start_game = true,
    },
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_7",
        enable = "spiders_allowed",
        start_game = true,
    },
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_6",
        enable = "triffids_allowed",
        terrain = "dm_mansion_e2",
        start_game = true,
    },
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_5",
        enable = "robots_allowed",
        start_game = true,
    },
    {
        id = "dlg_act_defense_mode_preset_game_menu_regular_zombies_allowed_special_4",
        enable = "subspace_allowed",
        start_game = true,
    },
}

for _, spec in ipairs(FLAG_TOGGLES) do
    local function matches_toggle(expected)
        if spec.mod_id and not services.gameplay.mods.is_loaded(spec.mod_id) then
            return false
        end
        return global_num(spec.var) == expected
    end

    ccb.runtime.handler(spec.cond_zero, function(_)
        return matches_toggle(0)
    end)
    ccb.runtime.handler(spec.cond_one, function(_)
        return matches_toggle(1)
    end)
    ccb.runtime.handler(spec.act_one, function(_)
        services.variables.set_global(spec.var, 1)
    end)
    ccb.runtime.handler(spec.act_zero, function(_)
        services.variables.set_global(spec.var, 0)
    end)
end

for _, preset in ipairs(DIFFICULTY_PRESETS) do
    ccb.runtime.handler(preset.id, function(_)
        services.variables.set_global("diffulty_modifier", preset.modifier)
        if preset.revivication ~= nil then
            services.variables.set_global("revivication_counter", preset.revivication)
        end
    end)
end

for _, adj in ipairs(DIFFICULTY_DELTAS) do
    ccb.runtime.handler(adj.id, function(_)
        services.variables.set_global("diffulty_modifier", global_num("diffulty_modifier") + adj.delta)
    end)
end

ccb.runtime.handler("dlg_act_perk_menu_main_wave_number", function(ctx)
    ctx:set_conditional("perk_condition", global_num("wave_number") >= 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_63", function(ctx)
    ctx:set_conditional("perk_condition", true)
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_65", function(ctx)
    local actor = ctx:speaker()
    local ok = has_trait(actor, "perk_slice&dice")
        and has_trait(actor, "perk_bash&mash")
        and has_trait(actor, "perk_knifey")
    ctx:set_conditional("perk_condition", ok)
end)

ccb.runtime.handler("dlg_act_perk_menu_main_perk_menu_select_64", function(ctx)
    local actor = ctx:speaker()
    local ok = skill_level(actor, "swimming") >= 5 and has_trait(actor, "perk_gymrat")
    ctx:set_conditional("perk_condition", ok)
end)

ccb.runtime.handler("dlg_cond_dm_merchant_trading_allowed", function(_)
    return global_num("trading_allowed") == 0
end)

ccb.runtime.handler("dlg_cond_defense_mode_main_menu_regular_zombies_allowed_special_zombies", function(_)
    for _, key in ipairs(ALL_ENEMY_FLAGS) do
        if global_num(key) == 1 then
            return true
        end
    end
    return false
end)

ccb.runtime.handler("dlg_act_dm_merchant_defense_mode_money_add_npc", function(ctx)
    hooks.call("defense_mode:defense_waves.money_add_npc", {
        actor = ctx_actor(ctx),
        npc = ctx and ctx:interlocutor() or nil,
    })
end)

local function buy_mercenary_contract(ctx)
    local npc = ctx and ctx:interlocutor() or nil
    local actor = ctx and ctx:speaker() or nil
    if npc and actor then
        local pay = services.trade.pay(npc, actor, 50000)
        if pay.ok and pay.value == true then
            local gid = safe_id("item", "mercenary_contract")
            if gid then
                services.inventory.receive_item(actor, gid, 1)
            end
        else
            ccb.presentation.notice(services.translate("You can't afford it!"))
        end
    end
    hooks.call("defense_mode:defense_waves.money_add_npc", {
        actor = actor or services.characters.avatar(),
        npc = npc,
    })
end

for _, handler_id in ipairs({
    "dlg_act_dm_merchant_mercenary_contract_defense_mode_money_add_npc",
    "dlg_act_dm_merchant_hire_cost_mercenary_contract_defense_mode_money_add",
    "dlg_act_dm_merchant_2_mercenary_contract_defense_mode_money_add_npc",
}) do
    ccb.runtime.handler(handler_id, buy_mercenary_contract)
end

ccb.runtime.handler("dlg_act_defense_mode_defense_mode_game_start_final_setup", function(ctx)
    hooks.call("defense_mode:defense_waves.game_start_final_setup", { actor = ctx_actor(ctx) })
end)

for _, preset in ipairs(GAME_PRESETS) do
    ccb.runtime.handler(preset.id, function(ctx)
        for _, key in ipairs(PRESET_BASE_FLAGS) do
            services.variables.set_global(key, key == preset.enable and 1 or 0)
        end
        local actor = ctx_actor(ctx)
        if preset.terrain then
            set_spawnpoint_and_teleport(actor, preset.terrain)
        end
        if preset.start_game then
            hooks.call("defense_mode:defense_waves.game_start_final_setup", { actor = actor })
        end
    end)
end
