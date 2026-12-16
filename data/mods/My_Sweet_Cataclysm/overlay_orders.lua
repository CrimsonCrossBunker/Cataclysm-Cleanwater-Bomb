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
        calls = { { "mutation", "SUGAR", 1500 } },
    },
}
