--- Item activation handlers and content overrides for BombasticPerks.
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")

ccb.runtime.handler("item_use_perk_absit_invidia_salt", function(payload)
    hooks.call("bombastic_perks:perk_combat.absit_invidia_salt", {
        actor = helpers.resolve_actor(payload and payload.character or nil),
    })
    return 0
end)

do
    local item = ccb.content.Item { id = "salt", copy_from = "salt" }
    item:on_use("item_use_perk_absit_invidia_salt", ccb.content.text("Activate"), ccb.content.text("Throw some salt over your shoulder."))
    ccb.content.replace(item)
end
