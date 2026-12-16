local ccb = require("ccb")
local content = ccb.content

local function add_blacklists(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Blacklist(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_blacklists {
    {
        kind = "profession",
        whitelist = false,
        calls = {
            { "entry", "helminth" },
            { "entry", "resistant" },
            { "entry", "homeless" },
            { "entry", "computer_literate" },
            { "entry", "social_skills" },
            { "entry", "heroin_addict" },
            { "entry", "smoker" },
            { "entry", "crackhead" },
            { "entry", "benzos_addict" },
            { "entry", "tweaker" },
            { "entry", "pillhead" },
            { "entry", "alcoholic" },
            { "entry", "sleepingpillhead" },
            { "entry", "caffiend" },
            { "entry", "caffeine_junkie" },
            { "entry", "loves_books" },
            { "entry", "chem_cooking" },
            { "entry", "swimming_beginner" },
            { "entry", "swimming" },
            { "entry", "swimming_expert" },
            { "entry", "wrestling_beginner" },
            { "entry", "wrestling" },
            { "entry", "wrestling_expert" },
            { "entry", "vid_games" },
            { "entry", "amateur_electronics" },
        },
    },
}
