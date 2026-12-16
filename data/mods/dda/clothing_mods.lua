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
        local entry = content.ClothingMod(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native clothing modifications
    {
        id = "leather_padded",
        flag = "leather_padded",
        material_item = "leather",
        apply_prompt = "Pad with leather",
        remove_prompt = "Destroy leather padding",
        restricted = false,
        calls = {
            { "modifier", {
                stat = "bash",
                amount = 1,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "cut",
                amount = 1,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "bullet",
                amount = 1,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "encumbrance",
                amount = 2,
                scale = { "thickness", "coverage" },
                round_up = true,
            } },
            { "modifier", {
                stat = "warmth",
                amount = 1,
                scale = { "thickness", "coverage" },
                round_up = false,
            } },
        },
    },
    {
        id = "steel_padded",
        flag = "steel_padded",
        material_item = "steel_armor",
        apply_prompt = "Pad with steel",
        remove_prompt = "Destroy steel padding",
        restricted = true,
        calls = {
            { "modifier", {
                stat = "bash",
                amount = 3,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "cut",
                amount = 3,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "bullet",
                amount = 1.5,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "encumbrance",
                amount = 5,
                scale = { "thickness", "coverage" },
                round_up = true,
            } },
            { "modifier", {
                stat = "warmth",
                amount = 1,
                scale = { "thickness", "coverage" },
                round_up = false,
            } },
        },
    },
    {
        id = "kevlar_padded",
        flag = "kevlar_padded",
        material_item = "sheet_kevlar_layered",
        apply_prompt = "Pad with Kevlar",
        remove_prompt = "Destroy Kevlar padding",
        restricted = false,
        calls = {
            { "modifier", {
                stat = "bash",
                amount = 1,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "cut",
                amount = 1.5,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "bullet",
                amount = 2.5,
                scale = { "thickness" },
                round_up = false,
            } },
            { "modifier", {
                stat = "encumbrance",
                amount = 2,
                scale = { "thickness", "coverage" },
                round_up = true,
            } },
            { "modifier", {
                stat = "warmth",
                amount = 1,
                scale = { "thickness", "coverage" },
                round_up = false,
            } },
        },
    },
    {
        id = "furred",
        flag = "furred",
        material_item = "fur",
        apply_prompt = "Line it with fur",
        remove_prompt = "Destroy fur lining",
        restricted = false,
        calls = {
            { "modifier", {
                stat = "encumbrance",
                amount = 1,
                scale = {  },
                round_up = false,
            } },
            { "modifier", {
                stat = "encumbrance",
                amount = 4,
                scale = { "coverage" },
                round_up = false,
            } },
            { "modifier", {
                stat = "warmth",
                amount = 35,
                scale = { "coverage" },
                round_up = false,
            } },
        },
    },
    {
        id = "wooled",
        flag = "wooled",
        material_item = "felt_patch",
        apply_prompt = "Line it with wool",
        remove_prompt = "Destroy wool lining",
        restricted = false,
        calls = {
            { "modifier", {
                stat = "encumbrance",
                amount = 1,
                scale = {  },
                round_up = false,
            } },
            { "modifier", {
                stat = "encumbrance",
                amount = 3,
                scale = { "coverage" },
                round_up = false,
            } },
            { "modifier", {
                stat = "warmth",
                amount = 20,
                scale = { "coverage" },
                round_up = false,
            } },
        },
    },
}
