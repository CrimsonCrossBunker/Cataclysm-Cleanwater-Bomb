local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        content.add(content.DiseaseType(spec))
    end
end

register_entries {
    -- Native disease types
    {
        id = "bad_food",
        symptoms = "foodpoison",
        minimum_duration_turns = 360,
        maximum_duration_turns = 3600,
        minimum_intensity = 1,
        maximum_intensity = 1,
        health_threshold = 100,
    },
    {
        id = "highly_contaminated_food",
        symptoms = "foodpoison",
        minimum_duration_turns = 21600,
        maximum_duration_turns = 86400,
        minimum_intensity = 1,
        maximum_intensity = 5,
        health_threshold = 210,
    },
}
