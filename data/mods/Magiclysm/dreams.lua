local ccb = require("ccb")
local content = ccb.content

local function add_dreams(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Dream(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_dreams {
    {
        category = "DRAGON_BLACK",
        strength = 1,
        calls = {
            { "message", "You have a strange dream about dragons." },
            { "message", "Your dreams give you a strange scaly feeling." },
        },
    },
    {
        category = "DRAGON_BLACK",
        strength = 2,
        calls = {
            { "message", "You have a disturbing dream of rampaging in a village." },
            { "message", "While dreaming, you see a distinctively dragon-like reflection of yourself." },
        },
    },
    {
        category = "DRAGON_BLACK",
        strength = 3,
        calls = {
            { "message", "You blissfully dream of soaring over a human village.  The thought of destroying it and abducting the chiefs daughter is somewhat disturbing." },
            { "message", "You have a disturbingly lifelike dream of living as a dragon." },
        },
    },
    {
        category = "DRAGON_BLACK",
        strength = 4,
        calls = {
            { "message", "In your dream you are the nightmare of a human." },
            { "message", "You have a disturbingly satisfying dream of ravaging a human village." },
            { "message", "You dream of raiding a castle and abducting the princess." },
        },
    },
}
