local ccb = require("ccb")
local content = ccb.content

local function add_species(entries)
    for _, spec in ipairs(entries) do
        if not spec.unless_mod or not content.is_mod_active(spec.unless_mod) then
            local fields = {}
            for key, value in pairs(spec) do
                if key ~= "calls" and key ~= "unless_mod" then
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
end

add_species {
    {
        id = "ELDRITCH_BEING",
        description = ccb.content.text("a creature bizarre and inexplicable."),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    { id = "LIZARDFOLK", description = ccb.content.text("a lizard-like humanoid") },
    { id = "GIANT", description = ccb.content.text("a gigantic humanoid") },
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
        id = "UNDEAD",
        description = ccb.content.text("a creature animated by necromancy"),
        calls = { { "flag", "DRACULIN_IMMUNE" } },
    },
    { unless_mod = "DinoMod", id = "DINOSAUR", description = ccb.content.text("a warm-blooded lizard") },
}
