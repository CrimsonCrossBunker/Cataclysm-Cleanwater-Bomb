local ccb = require("ccb")
local hooks = require("ccb_hooks")
local content = ccb.content

hooks.define {
    id = "mom:chaos_stone.use",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        if p.actor then
            hooks.call("dda:portal_storm.start", { actor = p.actor }, { optional = true })
        end
        return 1
    end,
}

ccb.runtime.handler("mom_chaos_stone_use", function(payload)
    return hooks.call("mom:chaos_stone.use", { actor = payload.character })
end)

local stone = content.Item {
    id = "chaos_stone", name = content.plural_text("compressed chaos", "compressed chaos"),
    description = content.text("This defies easy description, it feels solid but the surface is yielding.  Looking at it you are reminded of the electric tingle in the air before a portal storm."),
    color = "magenta", symbol = "@", mass_grams = 10, volume_ml = 250,
}
stone:tool()
stone:flag("SINGLE_USE")
stone:on_use("mom_chaos_stone_use", content.text("Activate"), content.text("Seems like chaos in solid form."))
content.add(stone)
