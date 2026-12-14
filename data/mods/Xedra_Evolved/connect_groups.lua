local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    { id = "OBSIDIANFLOOR" },
}) do
    content.add(content.ConnectGroup(spec))
end
