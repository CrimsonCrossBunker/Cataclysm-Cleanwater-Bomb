local ccb = require("ccb")
local content = ccb.content

local function register_materials(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.Material(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_materials(require("materials.polymers_and_composites"))
register_materials(require("materials.metals_and_alloys"))
register_materials(require("materials.organics_and_textiles"))
register_materials(require("materials.minerals_and_stone"))
register_materials(require("materials.misc_and_exotic"))
