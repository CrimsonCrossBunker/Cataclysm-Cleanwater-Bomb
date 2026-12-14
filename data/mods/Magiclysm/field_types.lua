local ccb = require("ccb")
local content = ccb.content

local function add_field_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.FieldType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_field_types {
    {
        id = "fd_kelvinist_warmth",
        outdoor_age_speedup_turns = 900,
        decay_amount_factor = 5,
        percent_spread = 50,
        priority = 7,
        half_life_turns = 1800,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 7, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 15, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 30, } },
        },
    },
    {
        id = "fd_kelvinist_cold",
        outdoor_age_speedup_turns = 900,
        decay_amount_factor = 5,
        percent_spread = 50,
        priority = 7,
        half_life_turns = 1800,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", convection_temperature_modifier = - 7, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "blue", convection_temperature_modifier = - 15, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "cyan", convection_temperature_modifier = - 30, } },
        },
    },
}
