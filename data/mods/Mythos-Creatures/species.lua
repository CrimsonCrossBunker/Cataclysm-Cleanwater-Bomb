local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    { id = "MYTHOS", description = ccb.content.text("a mythos creature") },
}) do
    content.add(content.Species(spec))
end
