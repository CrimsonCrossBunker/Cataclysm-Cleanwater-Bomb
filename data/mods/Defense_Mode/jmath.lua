local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    { id = "wave_spawn_number", arguments = 0, expression = "max( 1, wave_number * diffulty_modifier )" },
}) do
    content.add(content.MathFunction(spec))
end
