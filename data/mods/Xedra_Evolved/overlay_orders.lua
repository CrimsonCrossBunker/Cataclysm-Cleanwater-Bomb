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
            { "mutation", "SYLPH_EYES", 250 },
            { "mutation", "UNDINE_EYES", 250 },
            { "mutation", "IERDE_SKIN_1", 1500 },
            { "mutation", "IERDE_SKIN_2", 1500 },
            { "mutation", "IERDE_SKIN_3", 1500 },
            { "mutation", "ARVORE_SKIN_1", 1500 },
            { "mutation", "ARVORE_SKIN_2", 1500 },
            { "mutation", "ARVORE_SKIN_3", 1500 },
            { "mutation", "HOMULLUS_SKIN_1", 1500 },
            { "mutation", "HOMULLUS_SKIN_2", 1500 },
            { "mutation", "HOMULLUS_SKIN_3", 1500 },
            { "mutation", "UNDINE_SKIN_1", 1500 },
            { "mutation", "UNDINE_SKIN_2", 1500 },
            { "mutation", "UNDINE_SKIN_3", 1500 },
            { "mutation", "SALAMANDER_SKIN_1", 1500 },
            { "mutation", "SALAMANDER_SKIN_2", 1500 },
            { "mutation", "SALAMANDER_SKIN_3", 1500 },
            { "mutation", "SYLPH_SKIN_1", 1500 },
            { "mutation", "SYLPH_SKIN_2", 1500 },
            { "mutation", "SYLPH_SKIN_3", 1500 },
            { "mutation", "SHADE_SKIN", 1500 },
            { "mutation", "STRIX_SKIN", 1500 },
            { "mutation", "VAMPIRE2", 7500 },
        },
    },
}
