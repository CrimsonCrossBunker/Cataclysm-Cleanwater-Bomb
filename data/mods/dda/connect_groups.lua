local ccb = require("ccb")
local content = ccb.content

-- Native terrain and furniture connection groups
local CONNECT_GROUPS = {
    "WALL",
    "CHAINFENCE",
    "WOODFENCE",
    "RAILING",
    "POOLWATER",
    "WATER",
    "PAVEMENT",
    "PAVEMENT_MARKING",
    "PAVEMENT_ZEBRA",
    "RAIL",
    "COUNTER",
    "LIXATUBE",
    "CANVAS_WALL",
    "SAND",
    "SANDMOUND",
    "SANDPILE",
    "SANDGLASS",
    "GRAVELPILE",
    "PIT_DEEP",
    "LINOLEUM",
    "CARPET",
    "CONCRETE",
    "BRICKFLOOR",
    "MARBLEFLOOR",
    "CLAY",
    "CLAYMOUND",
    "DIRT",
    "DIRTMOUND",
    "MUD",
    "PLANTER",
    "ROCKFLOOR",
    "MULCHFLOOR",
    "METALFLOOR",
    "WOODFLOOR",
    "INDOORFLOOR",
    "BEACH_FORMATIONS",
    "ICE",
    "ALIENMEADOW",
    "GREENHOUSE",
    "STRING",
}

for _, id in ipairs(CONNECT_GROUPS) do
    content.add(content.ConnectGroup { id = id })
end
