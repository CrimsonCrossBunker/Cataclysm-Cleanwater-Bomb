local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.HarvestDropType(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native harvest-drop types
    {
        id = "flesh",
        dissect_failure = "harvest_drop_tissue_dissect_failed",
        item_group = false,
        dissect_only = false,
    },
    {
        id = "bone",
        dissect_failure = "harvest_drop_bone_dissect_failed",
        item_group = false,
        dissect_only = false,
    },
    {
        id = "skin",
        dissect_failure = "harvest_drop_tissue_dissect_failed",
        item_group = false,
        dissect_only = false,
    },
    {
        id = "blood",
        item_group = false,
        dissect_only = false,
    },
    {
        id = "offal",
        dissect_failure = "harvest_drop_tissue_dissect_failed",
        item_group = false,
        dissect_only = false,
    },
    {
        id = "mutagen",
        field_dress_failure = "harvest_drop_mutagen_field_dress",
        butcher_failure = "harvest_drop_mutagen_butcher",
        dissect_failure = "harvest_drop_mutagen_dissect_failed",
        item_group = false,
        dissect_only = true,
        calls = { { "skill", "chemistry" }, { "skill", "firstaid" } },
    },
    {
        id = "mutagen_group",
        field_dress_failure = "harvest_drop_mutagen_field_dress",
        butcher_failure = "harvest_drop_mutagen_butcher",
        dissect_failure = "harvest_drop_mutagen_dissect_failed",
        item_group = true,
        dissect_only = true,
        calls = { { "skill", "chemistry" }, { "skill", "firstaid" } },
    },
    {
        id = "bionic",
        field_dress_failure = "harvest_drop_bionic_field_dress",
        butcher_failure = "harvest_drop_bionic_butcher",
        item_group = false,
        dissect_only = true,
        calls = { { "skill", "electronics" }, { "skill", "firstaid" } },
    },
    {
        id = "bionic_group",
        field_dress_failure = "harvest_drop_bionic_field_dress",
        butcher_failure = "harvest_drop_bionic_butcher",
        item_group = true,
        dissect_only = true,
        calls = { { "skill", "electronics" }, { "skill", "firstaid" } },
    },
}
