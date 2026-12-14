local ccb = require("ccb")
local content = ccb.content

local mutation_categories = {
    {
        id = "TYRANT",
        name = ccb.content.text("Tyrant"),
        mutagen_message = ccb.content.text("You feel additional teeth working their way into your mouth."),
        threshold_mutation = "THRESH_TYRANT",
        memorial_message = "Struck by a rogue asteroid.",
        vitamin = "mutagen_tyrant",
    },
    {
        id = "STEGO",
        name = ccb.content.text("Stego"),
        mutagen_message = ccb.content.text("You feel your skin toughen.  You are the armor."),
        threshold_mutation = "THRESH_STEGO",
        memorial_message = "The end of an era.",
        vitamin = "mutagen_stego",
    },
    {
        id = "HORNS",
        name = ccb.content.text("Horns"),
        mutagen_message = ccb.content.text("You feel your face, scalp, and neck stretch and change into something greater."),
        threshold_mutation = "THRESH_HORNS",
        memorial_message = "Got the horns.",
        vitamin = "mutagen_horns",
    },
}

for _, spec in ipairs(mutation_categories) do
    content.add(content.MutationCategory(spec))
end
