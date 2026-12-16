local ccb = require("ccb")
local content = ccb.content

local function register_fault_groups(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "op" and key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.FaultGroup(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content[spec.op or "add"](entry)
    end
end

register_fault_groups {
    {
        id = "carbide_armor",
        calls = {
            { "fault", "fault_armor_carbide", 100 },
            { "fault", "fault_armor_carbide_bad", 5 },
        },
    },
    {
        id = "afs_steel_armor",
        calls = {
            { "fault", "afs_fault_armor_steel", 100 },
            { "fault", "afs_fault_armor_steel_bad", 5 },
        },
    },
    {
        op = "replace",
        id = "electronic_general",
        calls = { { "fault", "fault_emp_reboot", 100 } },
    },
}
