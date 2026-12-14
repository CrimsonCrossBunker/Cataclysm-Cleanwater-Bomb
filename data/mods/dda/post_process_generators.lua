local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.PostProcessGenerator { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.PostProcessGenerator(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native post-process generators
    {
        id = "riot_damage",
        calls = {
            { "stage", "bash_damage", { attempts = 250, chance = 10, min_intensity = 6, max_intensity = 60 } },
            { "stage", "move_items", { attempts = 250, chance = 10, max_intensity = 3 } },
            { "stage", "pre_burn", { attempts = 1, min_intensity = 3, max_intensity = 14, scaling_days_start = 3, scaling_days_end = 14, scope = "overmap_special" } },
            { "stage", "place_blood", { attempts = 576, chance = 15 } },
        },
    },
    {
        id = "riot_damage_road",
        calls = {
            { "stage", "bash_damage", { attempts = 250, chance = 10, min_intensity = 6, max_intensity = 60 } },
            { "stage", "move_items", { attempts = 250, chance = 10, max_intensity = 3 } },
            { "stage", "place_blood", { attempts = 576, chance = 15 } },
        },
    },
    { id = "aftershock_ruin", calls = { { "stage", "aftershock_ruin" } } },
}
