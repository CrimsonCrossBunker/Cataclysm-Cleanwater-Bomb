local ccb = require("ccb")
local content = ccb.content

local migrations = {
    { kind = "vehicle_part", from = "atomic_lamp", to = "fcl_atomic_lamp" },
    { kind = "vehicle_part", from = "atomic_light", to = "fcl_atomic_light" },
}

for _, spec in ipairs(migrations) do
    content.add(content.Migration(spec))
end
