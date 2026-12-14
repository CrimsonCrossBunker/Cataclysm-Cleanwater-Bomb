local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    { kind = "terrain", from = "t_statue_fae_ozymandius", to = "t_railroad_rubble" },
}) do
    content.add(content.Migration(spec))
end
