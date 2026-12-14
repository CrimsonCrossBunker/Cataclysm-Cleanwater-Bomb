local ccb = require("ccb")
local content = ccb.content

local function register_math_functions(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" then
                fields[key] = value
            end
        end
        local entry = content.MathFunction(fields)
        content[spec.op or "add"](entry)
    end
end

register_math_functions {
    { op = "replace", id = "scaling_factor", arguments = 1, expression = "min( ( ( _0 + 10) / 20 ), 1.25)" },
    { id = "int_to_level", arguments = 1, expression = "min( ( (u_val('intelligence') * 1.5) * (_0) ), 20)" },
}
