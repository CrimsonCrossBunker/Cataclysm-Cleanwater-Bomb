local ccb = require("ccb")
local content = ccb.content

local migrations = {
    { kind = "oter", from = "ravine_edge_ground_north", to = "ravine_straight_ground_north" },
    { kind = "oter", from = "ravine_edge_ground_west", to = "ravine_straight_ground_west" },
    { kind = "oter", from = "ravine_edge_ground_east", to = "ravine_straight_ground_east" },
    { kind = "oter", from = "ravine_edge_ground_south", to = "ravine_straight_ground_south" },
    { kind = "oter", from = "ravine_edge_north", to = "ravine_straight_north" },
    { kind = "oter", from = "ravine_edge_west", to = "ravine_straight_west" },
    { kind = "oter", from = "ravine_edge_east", to = "ravine_straight_east" },
    { kind = "oter", from = "ravine_edge_south", to = "ravine_straight_south" },
    { kind = "oter", from = "ravine_edge_bottom_north", to = "ravine_straight_bottom_north" },
    { kind = "oter", from = "ravine_edge_bottom_west", to = "ravine_straight_bottom_west" },
    { kind = "oter", from = "ravine_edge_bottom_east", to = "ravine_straight_bottom_east" },
    { kind = "oter", from = "ravine_edge_bottom_south", to = "ravine_straight_bottom_south" },
}

for _, spec in ipairs(migrations) do
    content.add(content.Migration(spec))
end
