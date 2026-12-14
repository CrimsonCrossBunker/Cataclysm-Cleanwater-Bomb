local ccb = require("ccb")
local content = ccb.content

local function add_mood_faces(entries)
    for _, spec in ipairs(entries) do
        local fields = {}
        for key, value in pairs(spec) do
            if key ~= "calls" then
                fields[key] = value
            end
        end
        local entry = content.MoodFace(fields)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

add_mood_faces {
    {
        id = "THRESH_YUGGOTH_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>*~*</color>" },
            { "value", 100, "<color_green>O~O</color>" },
            { "value", 50, "<color_green>o~o</color>" },
            { "value", 10, "<color_green>^~^</color>" },
            { "value", -10, "<color_white>-~-</color>" },
            { "value", -50, "<color_red>.~.</color>" },
            { "value", -100, "<color_red>T~T</color>" },
            { "value", -200, "<color_red>X~X</color>" },
        },
    },
    {
        id = "THRESH_MASTODON_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>*J*</color>" },
            { "value", 100, "<color_green>OJO</color>" },
            { "value", 50, "<color_green>oJo</color>" },
            { "value", 10, "<color_green>^J^</color>" },
            { "value", -10, "<color_white>-J-</color>" },
            { "value", -50, "<color_red>.J.</color>" },
            { "value", -100, "<color_red>TJT</color>" },
            { "value", -200, "<color_red>XJX</color>" },
        },
    },
}
