local ccb = require("ccb")
local content = ccb.content

local function register_statistics(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" and k ~= "ctor" then
                opts[k] = v
            end
        end
        local entry = content[spec.ctor or "EventStatistic"](opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_statistics(require("statistics.avatar_and_movement"))
register_statistics(require("statistics.combat_and_bionics"))
register_statistics(require("statistics.skills_and_progression"))
