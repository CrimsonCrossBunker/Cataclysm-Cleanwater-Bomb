local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content
local services = ccb.services
local id = services.types.id

local function checked(result)
    if not result.ok then
        error(result.error.message)
    end
    return result.value
end

hooks.define {
    id = "magiclysm:scenarios.lost_faith_due",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        local actor = p.actor
        checked(services.inventory.receive_item(actor, id("item", "priest_beginner"), 1))
        checked(services.inventory.receive_item(actor, id("item", "priest_advanced"), 1))
    end,
}

ccb.runtime.handler("magiclysm_lost_faith_due", function(payload)
    hooks.call("magiclysm:scenarios.lost_faith_due", { actor = payload.character })
end)

hooks.define {
    id = "magiclysm:scenarios.lost_faith_start",
    kind = "action",
    params = { actor = "character" },
    run = function(p)
        hooks.schedule(1, "magiclysm:scenarios.lost_faith_due", {}, {
            scope = "character",
            actor = p.actor,
        })
    end,
}

ccb.runtime.handler("magiclysm_lost_faith_start", function(payload)
    hooks.call("magiclysm:scenarios.lost_faith_start", { actor = payload.character })
end)

content.replace(content.Scenario {
    id = "lost_faith",
    inherits = "lost_faith",
    on_start = "magiclysm_lost_faith_start",
})
