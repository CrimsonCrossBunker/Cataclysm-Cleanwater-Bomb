local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    { id = "EUZHVIL", description = ccb.content.text("a nightmare materialized beyond our dimension") },
}) do
    content.add(content.Species(spec))
end
