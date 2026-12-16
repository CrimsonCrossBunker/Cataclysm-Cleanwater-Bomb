local ccb = require("ccb")
local content = ccb.content

local scores = {
    { id = "score_spells_learned", statistic = "num_spells_learned" },
    { id = "score_spells_forgotten", statistic = "num_spells_forgotten" },
}

for _, spec in ipairs(scores) do
    content.add(content.Score(spec))
end
