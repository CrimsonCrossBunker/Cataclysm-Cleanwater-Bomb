local ccb = require("ccb")
local content = ccb.content

local function replace_profession_groups(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.ProfessionGroup(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.replace(entry)
    end
end

replace_profession_groups {
    {
        id = "adult_basic_background",
        calls = {
            { "profession", "mundane_survival" },
            { "profession", "bionic_interface" },
        },
    },
}
