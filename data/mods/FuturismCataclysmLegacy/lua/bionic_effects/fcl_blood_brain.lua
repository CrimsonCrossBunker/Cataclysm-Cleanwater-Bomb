local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.define {
    id = "catalegacy_future:bionics.blood_brain_avatar_fatal",
    kind = "action",
    params = { actor = "character?" },
    run = function(p)
        local character = p and p.actor or nil
        if character == nil then
            return true
        end
        local has_blood_brain = ccb.services.bionics.has(
            character, ccb.services.types.id("bionic", "fcl_bio_blood_brain"))
        if has_blood_brain.ok and has_blood_brain.value then
            ccb.services.characters.set_hp(
                character, ccb.services.types.id("body_part", "head"), 1)
            return true
        end
        return true
    end,
}

ccb.runtime.handler("fcl_blood_brain_avatar_fatal", function(payload)
    return hooks.call("catalegacy_future:bionics.blood_brain_avatar_fatal", {
        actor = payload and payload.character or nil,
    })
end, 1)
ccb.runtime.hook("on_avatar_fatal", "fcl_blood_brain_avatar_fatal")
