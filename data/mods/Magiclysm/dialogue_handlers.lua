-- Magiclysm dialogue handlers
local ccb = require("ccb")
local services = ccb.services
local E = require("eoc_runtime")
local H = E.H

ccb.runtime.handler("dlg_cond_perk_menu_caster_level_up_perk_menu_main", function(ctx)
    return (H.var_num(H.u(ctx), "num_perks") > 0)
end)

ccb.runtime.handler("dlg_cond_forge_diviner_find_what_innawood_2", function(ctx)
    return (not (services.gameplay.mods.is_loaded("innawood")))
end)

ccb.runtime.handler("dlg_cond_forge_diviner_find_what_innawood", function(ctx)
    return services.gameplay.mods.is_loaded("innawood")
end)

ccb.runtime.handler("dlg_cond_forge_lord_diviner_cave_innawood", function(ctx)
    return (H.char_has_item(H.u(ctx), "denarius") and (not (services.gameplay.mods.is_loaded("innawood"))))
end)

ccb.runtime.handler("dlg_cond_forge_lord_diviner_cave_innawood_2", function(ctx)
    return (H.char_has_item(H.u(ctx), "denarius") and services.gameplay.mods.is_loaded("innawood"))
end)

ccb.runtime.handler("dlg_act_perk_menu_caster_level_up_perk_menu_main", function(ctx)
    H.set_var("actor", H.u(ctx), ctx, "num_perks", (H.var_num(H.u(ctx), "num_perks")) - 1)
end)

ccb.runtime.handler("dlg_act_perk_menu_playstyle_stormwrought_perk_menu_select_playstyle_2", function(ctx)
    ctx:set_conditional("perk_condition", (0 == 0))
end)

ccb.runtime.handler("dlg_act_forge_lord_diviner", function(ctx)
    H.consume_item(H.u(ctx), "denarius", 1, 0)
end)

ccb.runtime.handler("dlg_act_forge_lord_diviner_tower_mission_forge_diviner_tower1_forge", function(ctx)
    if services.random.native_probability(1, (2)) then
        local _n1, _u2 = H.npc(ctx), H.u(ctx)
        local _mg3 = H.safe_id("mission", "MISSION_FORGE_DIVINER_TOWER1")
        if _n1 and _u2 and _mg3 then services.npcs.missions.assign(_n1, _u2, _mg3) end
    else
        local _n4, _u5 = H.npc(ctx), H.u(ctx)
        local _mg6 = H.safe_id("mission", "MISSION_FORGE_DIVINER_TOWER2")
        if _n4 and _u5 and _mg6 then services.npcs.missions.assign(_n4, _u5, _mg6) end
    end
    H.consume_item(H.u(ctx), "denarius", 1, 0)
end)
