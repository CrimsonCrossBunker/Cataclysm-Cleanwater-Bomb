local ccb = require("ccb")
local content = ccb.content

local function add_overlay_orders(entries)
    for _, spec in ipairs(entries) do
        local entry = content.OverlayOrder()
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_overlay_orders {
    {
        calls = {
            { "mutation", "DRAGON_WINGS_BLACK", 500 },
            { "mutation", "DRAGON_SCALES_BLACK", 1500 },
            { "mutation", "DEMON_SKIN", 1500 },
            { "mutation", "SKIN_BLUE", 1500 },
            { "mutation", "SKIN_GREEN", 1500 },
            { "mutation", "SKIN_GRAY", 1500 },
            { "mutation", "SKIN_MIDNIGHT", 1500 },
            { "mutation", "SKIN_OPAL", 1500 },
            { "mutation", "SKIN_RED", 1500 },
            { "mutation", "DRAGON_TAIL_STUB", 400 },
            { "mutation", "DRAGON_TAIL_SCALED", 400 },
            { "mutation", "DRAGON_TAIL", 400 },
            { "mutation", "HORNS_DRAGON", 6000 },
            { "mutation", "MUZZLE_DRAGON", 7000 },
            { "mutation", "DRAGON_MAW_BLACK", 7000 },
            { "mutation", "DRAGON_BREATH_BLACK", 8500 },
        },
    },
}
