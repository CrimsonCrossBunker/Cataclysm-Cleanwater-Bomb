local ccb = require("ccb")
local content = ccb.content

local post_process_generators = {
    { id = "riot_damage" },
    { id = "riot_damage_road" },
}

for _, spec in ipairs(post_process_generators) do
    content.replace(content.PostProcessGenerator(spec))
end
