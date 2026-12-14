local ccb = require("ccb")
local content = ccb.content

local function replace_post_process_generators(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.PostProcessGenerator(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_post_process_generators {
    {
        id = "riot_damage",
        calls = {
            { "stage", "bash_damage", { attempts = 250, chance = 10, min_intensity = 6, max_intensity = 60 } },
            { "stage", "move_items", { attempts = 250, chance = 10, max_intensity = 3 } },
        },
    },
}
