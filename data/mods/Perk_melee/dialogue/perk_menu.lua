local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function safe_id(kind, name)
    local ok, gid = pcall(services.types.id, kind, name)
    if not ok or not gid or not gid:is_valid() then
        return nil
    end
    return gid
end

local function actor_number(actor, key)
    if not actor then
        return 0
    end
    local res = services.variables.get_number(actor, key)
    if not res.ok or not res.value or not res.value.exists or res.value.value == nil then
        return 0
    end
    return res.value.value
end

hooks.define {
    id = "perk_melee:dialogue.can_select_perk",
    kind = "query",
    params = {
        actor = "character?",
        perk_condition_met = "boolean",
    },
    run = function(p)
        return p.perk_condition_met == true and actor_number(p.actor, "num_ma_perks") > 0
    end,
}

hooks.define {
    id = "perk_melee:dialogue.check_perk_prerequisites",
    kind = "query",
    params = {
        actor = "character?",
        required_traits = "table",
    },
    run = function(p)
        if #p.required_traits == 0 then
            return true
        end
        if not p.actor then
            return false
        end
        for _, trait_id in ipairs(p.required_traits) do
            local res = services.mutations.has_id_text(p.actor, trait_id)
            if not res.ok or not res.value then
                return false
            end
        end
        return true
    end,
}

hooks.define {
    id = "perk_melee:dialogue.grant_selected_perk",
    kind = "action",
    params = {
        actor = "character?",
        trait_id = "string",
    },
    run = function(p)
        if not p.actor then
            return false
        end
        if p.trait_id ~= "" then
            local trait_gid = safe_id("mutation", p.trait_id)
            if trait_gid then
                services.mutations.mutate_towards(p.actor, trait_gid, nil, false)
            end
        end
        services.variables.set(p.actor, "num_ma_perks", actor_number(p.actor, "num_ma_perks") - 1)
        return true
    end,
}

local PREREQ_HANDLERS = {
    dlg_act_ma_perk_menu_ma_perk_menu_select = {},
    dlg_act_ma_perk_menu_tempo_ma_perk_menu_select_2 = { "MELEE_PERK_COMBAT_TEMPO" },
    dlg_act_ma_perk_menu_tempo_ma_perk_menu_select = { "MELEE_PERK_COMBAT_TEMPO", "MELEE_PERK_COMBAT_TEMPO_2" },
    dlg_act_ma_perk_menu_momentum_ma_perk_menu_select = { "MELEE_PERK_MOMENTUM" },
    dlg_act_ma_perk_menu_momentum_ma_perk_menu_select_2 = { "MELEE_PERK_MOMENTUM", "MELEE_PERK_DODGE" },
    dlg_act_ma_perk_menu_insight_ma_perk_menu_select_2 = { "MELEE_PERK_INSIGHT" },
    dlg_act_ma_perk_menu_insight_ma_perk_menu_select_3 = { "MELEE_PERK_MYSTIC_SHOT" },
    dlg_act_ma_perk_menu_insight_ma_perk_menu_select = { "MELEE_PERK_SIXTH_SENSE" },
    dlg_act_ma_perk_menu_poise_ma_perk_menu_select = { "MELEE_PERK_POISE" },
    dlg_act_ma_perk_menu_standalone_ma_perk_menu_select = { "MELEE_PERK_EXECUTION" },
}

ccb.runtime.handler("dlg_cond_ma_perk_menu_select_ma_perk_menu_main", function(ctx)
    return hooks.query("perk_melee:dialogue.can_select_perk", {
        actor = ctx and ctx:speaker() or nil,
        perk_condition_met = ctx ~= nil and ctx:evaluate_conditional("perk_condition") == true,
    })
end)

for handler_id, required_traits in pairs(PREREQ_HANDLERS) do
    ccb.runtime.handler(handler_id, function(ctx)
        if not ctx then
            return
        end
        local met = hooks.query("perk_melee:dialogue.check_perk_prerequisites", {
            actor = ctx:speaker(),
            required_traits = required_traits,
        })
        ctx:set_conditional("perk_condition", met == true)
    end)
end

ccb.runtime.handler("dlg_act_ma_perk_menu_select_trait_id", function(ctx)
    local trait_id = (ctx and ctx:get_string("trait_id")) or ""
    hooks.call("perk_melee:dialogue.grant_selected_perk", {
        actor = ctx and ctx:speaker() or nil,
        trait_id = trait_id,
    })
end)
