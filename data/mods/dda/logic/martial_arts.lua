-- DDA martial arts hooks and native combat handler entrypoints.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local H = require("logic.shared.char_bio_helpers")
local services = ccb.services

hooks.define({
    id = "dda:martial_arts.ma_debug_gethit",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = H.resolve_actor(p)
        H.msg("The wound triggers your rare disease, Bleedalotitis - fortunately you have a lot of blood.", "mixed", actor)
        local pos = H.creature_pos(actor)
        if pos then
            H.add_field_area(pos, "fd_blood", { radius = 10, intensity = 1 })
        end
        return true
    end,
})

ccb.runtime.handler("ma_kill_debug_biolum3_activated", function(payload)
    hooks.call("dda:bionics_mutations.biolum3_activated", {
        actor = payload and payload.character or nil,
    })
end)

ccb.runtime.handler("ma_gethit_debug_ma_debug_gethit", function(payload)
    hooks.call("dda:martial_arts.ma_debug_gethit", {
        actor = payload and payload.character or nil,
    })
end)
