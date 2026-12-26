local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

hooks.define {
    id = "classic_zombies:items.ddotd_calculator_watch",
    kind = "action",
    params = {
        actor = "creature?",
        target = "item|creature?",
    },
    run = function()
        services.messages.add(services.snippets.native_random("<ddotd_calculator_watch_use>") or "", "neutral")
        return true
    end,
}

ccb.runtime.handler("item_use_ddotd_calculator_watch", function(payload)
    hooks.call("classic_zombies:items.ddotd_calculator_watch", {
        actor = payload and payload.character or nil,
        target = payload and payload.item or nil,
    })
    return 0
end)

do
    local item = ccb.content.Item { id = "calculator_watch", copy_from = "calculator_watch" }
    item:on_use("item_use_ddotd_calculator_watch", ccb.content.text("Use the calculator"))
    ccb.content.replace(item)
end
