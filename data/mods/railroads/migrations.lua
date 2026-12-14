local ccb = require("ccb")
local content = ccb.content

local migrations = {
    { kind = "overmap_special", from = "railroad_city", to = "railroad_station_city" },
    { kind = "overmap_special", from = "Railroad Station", to = "Railway Station" },
}

for _, spec in ipairs(migrations) do
    content.add(content.Migration(spec))
end
