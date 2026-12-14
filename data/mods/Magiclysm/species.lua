local ccb = require("ccb")
local content = ccb.content

local function add_species(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.Species(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_species {
    { id = "MAGICAL_BEAST", description = ccb.content.text("a magical beast") },
    { id = "SUMMONED_CREATURE", description = ccb.content.text("a creature summoned by magic") },
    {
        id = "DRAGON",
        description = ccb.content.text("a dragon"),
        calls = {
            { "anger", "HURT" },
            { "anger", "PLAYER_CLOSE" },
            { "anger", "PLAYER_WEAK" },
            { "anger", "STALK" },
        },
    },
    {
        id = "DEMON_SPIDER",
        description = ccb.content.text("a huge spider"),
        calls = {
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "FRIEND_DIED" },
            { "anger", "HURT" },
            { "anger", "STALK" },
            { "anger", "PLAYER_WEAK" },
            { "anger", "PLAYER_CLOSE" },
        },
    },
    {
        id = "LIZARDFOLK",
        description = ccb.content.text("a lizard-like humanoid"),
        calls = {
            { "anger", "FRIEND_ATTACKED" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "GOBLIN",
        description = ccb.content.text("a short and cruel humanoid"),
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "PLAYER_WEAK" },
        },
    },
    {
        id = "FORGE_LORD",
        description = ccb.content.text("an entrepreneurial being"),
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
        },
    },
    {
        id = "GOBLIN_FORGE",
        description = ccb.content.text("a short and entrepreneurial humanoid"),
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
        },
    },
    {
        id = "WARG",
        description = ccb.content.text("a gigantic lupine beast"),
        bleeds = "fd_blood",
        calls = {
            { "fear", "HURT" },
            { "fear", "FIRE" },
            { "fear", "FRIEND_DIED" },
        },
    },
    {
        id = "ORC",
        description = ccb.content.text("a stocky, green-skinned humanoid"),
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "PLAYER_WEAK" },
        },
    },
    {
        id = "GOLEM",
        description = ccb.content.text("an automaton, animated by magical forces"),
        calls = {
            { "anger", "HURT" },
            { "anger", "PLAYER_CLOSE" },
        },
    },
    {
        id = "IRON_GOLEM",
        description = ccb.content.text("an iron golem, hated by rust monsters"),
        calls = {
            { "anger", "HURT" },
            { "anger", "PLAYER_CLOSE" },
        },
    },
    {
        id = "OGRE",
        description = ccb.content.text("a monstrous, powerful humanoid"),
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
            { "anger", "PLAYER_WEAK" },
        },
    },
    {
        id = "RAVENFOLK",
        description = ccb.content.text("a corvid-like humanoid"),
        calls = {
            { "anger", "FRIEND_ATTACKED" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "DWARF",
        description = ccb.content.text("a short and stocky humanoid"),
        calls = {
            { "anger", "FRIEND_ATTACKED" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "ELF",
        description = ccb.content.text("a tall and slender humanoid"),
        calls = {
            { "anger", "FRIEND_ATTACKED" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "FEY",
        description = ccb.content.text("a small, magical humanoid"),
        calls = { { "fear", "FIRE" } },
    },
    {
        id = "AIR_SPIRIT",
        description = ccb.content.text("a magical being of wind and rain"),
        bleeds = "fd_cold_air1",
        calls = {
            { "anger", "HURT" },
            { "anger", "FRIEND_ATTACKED" },
        },
    },
    {
        id = "FOREST_SPIRIT",
        description = ccb.content.text("a magical being of the forest"),
        bleeds = "fd_blood_veggy",
        calls = {
            { "flag", "NEVER_WANDER" },
            { "flag", "PATH_AVOID_FIRE" },
            { "fear", "FIRE" },
        },
    },
    {
        id = "EARTH_SPIRIT",
        description = ccb.content.text("a magical being of rock and stone"),
        calls = {
            { "flag", "NEVER_WANDER" },
            { "flag", "NO_FUNG_DMG" },
            { "anger", "FRIEND_ATTACKED" },
        },
    },
    {
        id = "WIND_SPIRIT",
        description = ccb.content.text("a magical being of wind and gale"),
        calls = {
            { "flag", "NEVER_WANDER" },
            { "flag", "NO_FUNG_DMG" },
            { "anger", "FRIEND_ATTACKED" },
        },
    },
}
