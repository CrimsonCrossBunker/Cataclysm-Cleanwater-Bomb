local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.define {
    id = "catalegacy_future:bionics.railgun_can_install",
    kind = "action",
    params = { actor = "character?", bionic = "string?" },
    run = function(p)
        if not p or p.bionic ~= "fcl_bio_railgun" then
            return nil
        end

        local summary = ccb.services.bionics.summary(p.actor)
        if not summary.ok then
            ccb.services.message(ccb.services.translate(
                "Unable to detect bionic energy. Railgun CBM installation cannot proceed."
            ))
            return false
        end

        if summary.value.power:value("kilojoule") < 200 then
            ccb.services.message(ccb.services.translate(
                "Installing the Railgun CBM requires at least 200 kJ of current bionic energy."
            ))
            return false
        end

        return true
    end,
}

ccb.runtime.handler("fcl_bio_railgun_install", function(event)
    return hooks.call("catalegacy_future:bionics.railgun_can_install", {
        actor = event.actors and event.actors.character or nil,
        bionic = event.data and event.data.bionic or nil,
    })
end, 1)
ccb.runtime.on("game:befor_installs_cbm", "fcl_bio_railgun_install")

