local ccb = require("ccb")
local content = ccb.content

local function register_flags(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.JsonFlag { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.JsonFlag(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_flags(require("flags.equipment_and_apparel"))
register_flags(require("flags.items_and_combat"))
register_flags(require("flags.world_and_ui"))

-- CTLG #26, fairyarmadillo (worm-girl), CC-BY-SA-3.0.
content.add(content.JsonFlag { id = "NO_GRAB" })
