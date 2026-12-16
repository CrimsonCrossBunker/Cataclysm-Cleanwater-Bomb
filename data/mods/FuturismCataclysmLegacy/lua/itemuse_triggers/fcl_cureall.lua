local ccb = require("ccb")
local hooks = require("ccb_hooks")

local vitamin_rules = {
    { id = "calcium", minimum = 0, delta = 0 },
    { id = "iron", minimum = 0, delta = 0 },
    { id = "vitC", minimum = 0, delta = 0 },
    { id = "redcells", minimum = -5000, delta = 1000 },
    { id = "blood", minimum = -2500, delta = 1000 },
}

hooks.define {
    id = "catalegacy_future:itemuse.cureall_apply",
    kind = "action",
    params = { actor = "character?", effect = "string?" },
    run = function(p)
        if not p or p.effect ~= "fcl_cureall" then
            return false
        end
        local character = p.actor
        if character == nil then
            return false
        end
        for _, rule in ipairs(vitamin_rules) do
            local vitamin = ccb.services.types.id("vitamin", rule.id)
            local current = ccb.services.vitamins.get(character, vitamin)
            if current.ok then
                local amount = math.max(rule.minimum, current.value.amount + rule.delta)
                ccb.services.vitamins.set(character, vitamin, amount)
            end
        end
        return true
    end,
}

ccb.runtime.handler("fcl_cureall_apply", function(event)
    return hooks.call("catalegacy_future:itemuse.cureall_apply", {
        actor = event.actors and event.actors.character or nil,
        effect = event.data and event.data.effect or nil,
    })
end, 1)
ccb.runtime.on("game:character_gains_effect", "fcl_cureall_apply")
