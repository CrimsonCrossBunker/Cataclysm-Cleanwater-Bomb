local ccb = require("ccb")
local content = ccb.content

for _, spec in ipairs({
    {
        id = "SUGAR",
        name = ccb.content.text("Sugar Kin"),
        mutagen_message = ccb.content.text("How sweet!"),
        threshold_mutation = "SUGAR",
        memorial_message = "Crystallized.",
    },
}) do
    content.add(content.MutationCategory(spec))
end
