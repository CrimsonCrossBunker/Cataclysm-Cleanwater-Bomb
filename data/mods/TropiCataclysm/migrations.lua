local ccb = require("ccb")
local content = ccb.content

local migrations = {
    { kind = "oter", from = "termites_fungus", to = "termites_food" },
    { kind = "terrain", from = "t_fungus_termite", to = "t_dirt_underground" },
    { kind = "terrain", from = "t_fungus_underground", to = "t_dirt_underground" },
    { kind = "terrain", from = "t_fungus_underground_harvested", to = "t_dirt_underground" },
}

for _, spec in ipairs(migrations) do
    content.add(content.Migration(spec))
end
