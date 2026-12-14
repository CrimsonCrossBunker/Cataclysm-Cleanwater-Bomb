local ccb = require("ccb")
local content = ccb.content

local function register_field_types(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" and key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.FieldType(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content[spec.op or "add"](entry)
    end
end

register_field_types {
    {
        id = "fd_pyrokinetic_summon_heat_1",
        outdoor_age_speedup_turns = 2400,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 1200,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 2, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 3, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 6, } },
        },
    },
    {
        id = "fd_pyrokinetic_summon_heat_2",
        outdoor_age_speedup_turns = 2400,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 1200,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 4, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 8, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 16, } },
        },
    },
    {
        id = "fd_pyrokinetic_summon_heat_3",
        outdoor_age_speedup_turns = 2400,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 1200,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 10, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 20, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 40, } },
        },
    },
    {
        id = "fd_pyrokinetic_summon_heat_4",
        outdoor_age_speedup_turns = 2400,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 1200,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 16, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 38, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 75, } },
        },
    },
    {
        id = "fd_pyrokinetic_heat",
        outdoor_age_speedup_turns = 2400,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 1200,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("overheated air"), symbol = "&", convection_temperature_modifier = 12, } },
            { "intensity", { name = ccb.content.text("overheated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 22, } },
            { "intensity", { name = ccb.content.text("overheated air"), symbol = "&", color = "red", convection_temperature_modifier = 45, } },
        },
    },
    {
        id = "fd_pyrokinetic_warmth",
        outdoor_age_speedup_turns = 120,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 60,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", convection_temperature_modifier = 7, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "yellow", convection_temperature_modifier = 13, } },
            { "intensity", { name = ccb.content.text("heated air"), symbol = "&", color = "red", convection_temperature_modifier = 26, } },
        },
    },
    {
        id = "fd_cold_air_nether_deep",
        outdoor_age_speedup_turns = 6000,
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 3000,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", convection_temperature_modifier = - 12, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "blue", convection_temperature_modifier = - 28, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "cyan", convection_temperature_modifier = - 40, } },
        },
    },
    {
        id = "fd_cold_air_nether_chill",
        decay_amount_factor = 5,
        percent_spread = 10,
        priority = -1,
        half_life_turns = 3000,
        phase = "gas",
        calls = {
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", convection_temperature_modifier = - 12, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "blue", convection_temperature_modifier = - 28, } },
            { "intensity", { name = ccb.content.text("chill air"), symbol = "&", color = "cyan", convection_temperature_modifier = - 40, } },
        },
    },
    {
        op = "replace",
        id = "fd_darkness",
        percent_spread = 50,
        half_life_turns = 300,
        calls = { { "intensity", { name = ccb.content.text("darkness"), local_light_override = 0.0, } } },
    },
    {
        id = "fd_photokin_light_1",
        priority = 4,
        half_life_turns = 300,
        phase = "plasma",
        description_affix = "illuminated_by",
        display_field = true,
        calls = {
            { "intensity", { name = ccb.content.text("glimmer"), symbol = "*", color = "yellow", light_emitted = 30.0, } },
            { "intensity", { name = ccb.content.text("glow"), symbol = "*", color = "yellow", light_emitted = 60.0, } },
            { "intensity", { name = ccb.content.text("shine"), symbol = "*", color = "yellow", light_emitted = 90.0, } },
        },
    },
    {
        id = "fd_photokin_light_2",
        priority = 4,
        half_life_turns = 900,
        phase = "plasma",
        description_affix = "illuminated_by",
        display_field = true,
        calls = {
            { "intensity", { name = ccb.content.text("glimmer"), symbol = "*", color = "yellow", light_emitted = 50.0, } },
            { "intensity", { name = ccb.content.text("glow"), symbol = "*", color = "yellow", light_emitted = 100.0, } },
            { "intensity", { name = ccb.content.text("shine"), symbol = "*", color = "yellow", light_emitted = 150.0, } },
        },
    },
    {
        id = "fd_photokin_light_3",
        priority = 4,
        half_life_turns = 1800,
        phase = "plasma",
        description_affix = "illuminated_by",
        display_field = true,
        calls = {
            { "intensity", { name = ccb.content.text("glimmer"), symbol = "*", color = "yellow", light_emitted = 80.0, } },
            { "intensity", { name = ccb.content.text("glow"), symbol = "*", color = "yellow", light_emitted = 160.0, } },
            { "intensity", { name = ccb.content.text("shine"), symbol = "*", color = "yellow", light_emitted = 240.0, } },
        },
    },
}
