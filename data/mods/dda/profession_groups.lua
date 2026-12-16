local ccb = require("ccb")
local content = ccb.content

-- Native profession groups
local PROFESSIONS = {
    "driving_license",
    "simple_home_cooking",
    "computer_literate",
    "social_skills",
    "high_school_graduate",
    "mundane_survival",
}

local entry = content.ProfessionGroup {
    id = "adult_basic_background",
}
for _, spec in ipairs(PROFESSIONS) do
    entry:profession(spec)
end
content.add(entry)
