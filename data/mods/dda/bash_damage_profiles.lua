local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.BashDamageProfile { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.BashDamageProfile(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native bash-damage profiles
    { id = "default", calls = { { "factor", "bash", 1 } } },
    { id = "wooden_door", calls = { { "factor", "bash", 0.94999999999999996 }, { "factor", "cut", 1.2 } } },
}
