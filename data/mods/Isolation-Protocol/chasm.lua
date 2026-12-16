local ccb = require("ccb")
local hooks = require("ccb_hooks")
local services = ccb.services

hooks.define {
    id = "isolation_protocol:chasm.fall_into_chasm",
    kind = "action",
    params = { actor = "creature?" },
    run = function(p)
        local actor = p and p.actor or nil
        if not actor then return true end
        -- The inherited vortex fires before the chasm's fall.
        hooks.call("dda:portal_storm.enter_swirling_vortex", { actor = actor })
        if actor.subtype == "avatar" then
            local message = ccb.services.translate("You fell forever into the dark chasm…")
            ccb.presentation.notice(message)
            services.activities.offer_interruption("")
            services.messages.add(message)
        end
        local result
        if actor.subtype == "monster" then result = services.monsters.die(actor)
        else result = services.characters.die(actor) end
        if not result.ok then error(result.error.message) end
        return false
    end,
}

ccb.runtime.handler("fall_into_chasm", function(hit)
    return hooks.call("isolation_protocol:chasm.fall_into_chasm", { actor = hit and hit.creature or nil })
end)
