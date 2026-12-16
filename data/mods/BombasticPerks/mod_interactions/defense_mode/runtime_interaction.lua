--- Cross-mod runtime interaction with Defense Mode when defense_mode is active.
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")

hooks.override("bombastic_perks:perk_combat.troubleseek_on", {
    run = function(p)
        local handled = hooks.call("defense_mode:defense_waves.troubleseek_on", { actor = p.actor }, { optional = true })
        if handled ~= nil then
            return handled
        end
        helpers.msg("You start seeking trouble.", "neutral", helpers.resolve_actor(p.actor))
        return true
    end,
})

hooks.override("bombastic_perks:perk_combat.troubleseek_off", {
    run = function(p)
        local handled = hooks.call("defense_mode:defense_waves.troubleseek_off", { actor = p.actor }, { optional = true })
        if handled ~= nil then
            return handled
        end
        helpers.msg("You stop seeking trouble for now.", "neutral", helpers.resolve_actor(p.actor))
        return true
    end,
})
