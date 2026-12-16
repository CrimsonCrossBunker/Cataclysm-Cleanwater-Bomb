local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

local function global_num(key)
    local r = services.variables.get_global_number(key)
    if r.ok and r.value and r.value.exists and r.value.value ~= nil then
        return r.value.value
    end
    return 0
end

local function ctx_actor(ctx)
    return (ctx and ctx.speaker and ctx:speaker()) or services.characters.avatar()
end

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_line_iso_balthazar_aid_value", function(_)
    return global_num("iso_balthazar_aid_value") > 11
end)

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_iso_balthazar_aid_value_2", function(_)
    return global_num("iso_balthazar_aid_value") > 19
end)

ccb.runtime.handler("dlg_cond_iso_balthazar_combat_assistance_iso_balthazar_aid_value", function(_)
    return global_num("iso_balthazar_aid_value") > 24
end)

ccb.runtime.handler("dlg_act_iso_balthazar", function(ctx)
    local actor = ctx_actor(ctx)
    if actor then
        services.variables.set(actor, "iso_balthazar_ally", 1)
    end
    ccb.presentation.notice(services.translate(
        "You instantly collapse in pain as the machine worms its way into your mind, thankfully you lose consciousness before the agony becomes unbearable."))
end)

ccb.runtime.handler("dlg_act_iso_balthazar_timer_talk_balthazar_finish_integration", function(ctx)
    local actor = ctx_actor(ctx)
    hooks.schedule(602, "isolation_protocol:balthazar.talk_balthazar_finish_integration", { actor = actor }, actor and {
        scope = "character",
        actor = actor,
    } or nil)
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_bcontrol", function(ctx)
    hooks.call("isolation_protocol:balthazar.start_bcontrol", { actor = ctx_actor(ctx) })
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_shield", function(ctx)
    hooks.call("isolation_protocol:balthazar.start_shield", { actor = ctx_actor(ctx) })
end)

ccb.runtime.handler("dlg_act_iso_balthazar_combat_assistance_start_blackfire", function(ctx)
    hooks.call("isolation_protocol:balthazar.start_blackfire", { actor = ctx_actor(ctx) })
end)
