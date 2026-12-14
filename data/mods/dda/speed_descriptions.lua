local ccb = require("ccb")
local content = ccb.content

-- Native speed descriptions
local SPEED_VALUES = {
    { 1.4, { "<color_red>It is much faster than you.</color>" } },
    { 1.15, { "<color_light_red>It is faster than you.</color>" } },
    { 1.05, { "<color_yellow>It is a bit faster than you.</color>" } },
    { 0.9, { "<color_white>It is about as fast as you.</color>" } },
    { 0.8, { "<color_light_cyan>It is a bit slower than you.</color>" } },
    { 0.6, { "<color_cyan>It is slower than you.</color>" } },
    { 0.3, { "<color_light_green>It is much slower than you.</color>" } },
    { 0.01, { "<color_green>It is practically immobile.</color>" } },
    { 0.0, { "<color_green>It is immobile.</color>" } },
}

local entry = content.SpeedDescription {
    id = "DEFAULT",
}
for _, spec in ipairs(SPEED_VALUES) do
    entry:value(table.unpack(spec))
end
content.add(entry)
