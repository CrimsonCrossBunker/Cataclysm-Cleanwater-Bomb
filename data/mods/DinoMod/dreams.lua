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
        category = "TYRANT",
        strength = 1,
        calls = {
            { "message", "You dream of a strange jungle with giant ferns." },
            { "message", "Dreams of being the king are all you can remember." },
        },
    },
    {
        category = "TYRANT",
        strength = 2,
        calls = {
            { "message", "You brush through tree sized ferns as you hunt for your prey.  The rain falls slick upon your skin." },
            { "message", "Thunderous footsteps shake the earth, are they yours?" },
        },
    },
    {
        category = "TYRANT",
        strength = 3,
        calls = {
            { "message", "Your teeth, how do you have so many teeth?  Am I growing extra teeth?" },
            { "message", "The hairless apes around you smell like food.  Are they?" },
        },
    },
    {
        category = "TYRANT",
        strength = 4,
        calls = {
            { "message", "So close, you can taste the rebirth of a glorious past." },
            { "message", "King, nay not a king.  A god among beasts." },
        },
    },
    {
        category = "STEGO",
        strength = 1,
        calls = {
            { "message", "The warm sun upon your skin.  A heavier air, golden dreams." },
            { "message", "You dream of eating the largest fern you've ever seen." },
        },
    },
    {
        category = "STEGO",
        strength = 2,
        calls = {
            { "message", "Large, you are becoming larger every day.  Armored skin, to protect you from the world.  These are the gifts you are receiving." },
            { "message", "You dream of before the Cataclysm, but you are different somehow.  The other humans all seem so soft to you." },
        },
    },
    {
        category = "STEGO",
        strength = 3,
        calls = {
            { "message", "Slower, trudging through the universe, you cease to notice those that try to stop you as you walk through them." },
            { "message", "Why is this world so cold compared to the one in your dreams?" },
        },
    },
    {
        category = "STEGO",
        strength = 4,
        calls = {
            { "message", "Is this how superman feels?  Bulletproof?  But superman is much faster than you." },
            { "message", "Nothing less than an asteroid can kill you." },
        },
    },
    {
        category = "HORNS",
        strength = 1,
        calls = {
            { "message", "The warm sun upon your skin after escaping from a hard shell." },
            { "message", "You dream of eating the largest fern you've ever seen." },
        },
    },
    {
        category = "HORNS",
        strength = 2,
        calls = {
            { "message", "Large, you are becoming larger every day.  Majestic horns, to protect you from the world and show your power.  These are the gifts you are receiving." },
            { "message", "You dream of before the Cataclysm, but you are different somehow.  The other humans all seem so flat and weak to you." },
        },
    },
    {
        category = "HORNS",
        strength = 3,
        calls = {
            { "message", "Wandering peacefully through the woods with your family, easily knocking down anything in your path, fearing nothing." },
            { "message", "Why is this world so cold compared to the one in your dreams?" },
        },
    },
    {
        category = "HORNS",
        strength = 4,
        calls = {
            { "message", "Giant teeth come down on you, finding horns.  The screaming and blood is not yours." },
            { "message", "While you are not the most feared, your majestic horns and powerful herd command respect." },
        },
    },
}
