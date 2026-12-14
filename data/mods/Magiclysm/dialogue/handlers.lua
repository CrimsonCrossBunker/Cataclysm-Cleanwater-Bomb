-- Magiclysm dialogue condition and effect runtime handlers.
local ccb = require("ccb")
local MH = require("logic.shared.magic_helpers")

local services = ccb.services

local function ctx_speaker(ctx)
    return (ctx and ctx.speaker and ctx:speaker()) or services.characters.avatar()
end

local function ctx_interlocutor(ctx)
    return ctx and ctx.interlocutor and ctx:interlocutor() or nil
end

ccb.runtime.handler("dlg_cond_perk_menu_caster_level_up_perk_menu_main", function(ctx)
    return MH.var_num(ctx_speaker(ctx), "num_perks") > 0
end)

ccb.runtime.handler("dlg_cond_forge_diviner_find_what_innawood_2", function(_)
    return not services.gameplay.mods.is_loaded("innawood")
end)

ccb.runtime.handler("dlg_cond_forge_diviner_find_what_innawood", function(_)
    return services.gameplay.mods.is_loaded("innawood") == true
end)

ccb.runtime.handler("dlg_cond_forge_lord_diviner_cave_innawood", function(ctx)
    return MH.has_item(ctx_speaker(ctx), "denarius") and not services.gameplay.mods.is_loaded("innawood")
end)

ccb.runtime.handler("dlg_cond_forge_lord_diviner_cave_innawood_2", function(ctx)
    return MH.has_item(ctx_speaker(ctx), "denarius") and services.gameplay.mods.is_loaded("innawood") == true
end)

ccb.runtime.handler("dlg_act_perk_menu_caster_level_up_perk_menu_main", function(ctx)
    local u = ctx_speaker(ctx)
    MH.set_var(u, "num_perks", MH.var_num(u, "num_perks") - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_stormwrought_perk_menu_select_playstyle_2", function(ctx)
    ctx:set_conditional("perk_condition", true)
end)

ccb.runtime.handler("dlg_act_forge_lord_diviner", function(ctx)
    MH.consume_item(ctx_speaker(ctx), "denarius", 1, 0)
end)

ccb.runtime.handler("dlg_act_forge_lord_diviner_tower_mission_forge_diviner_tower1_forge", function(ctx)
    local npc = ctx_interlocutor(ctx)
    local u = ctx_speaker(ctx)
    local mission_name = services.random.native_probability(1, 2)
        and "MISSION_FORGE_DIVINER_TOWER1"
        or "MISSION_FORGE_DIVINER_TOWER2"
    local mgid = MH.safe_id("mission", mission_name)
    if npc and u and mgid then
        services.npcs.missions.add_assigned(npc, u, mgid)
    end
    MH.consume_item(u, "denarius", 1, 0)
end)
