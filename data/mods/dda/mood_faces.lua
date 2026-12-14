local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        if type(spec) == "string" then
            content.add(content.MoodFace { id = spec })
        else
            local opts = {}
            for k, v in pairs(spec) do
                if k ~= "calls" then
                    opts[k] = v
                end
            end
            local entry = content.MoodFace(opts)
            if spec.calls then
                for _, call in ipairs(spec.calls) do
                    entry[call[1]](entry, table.unpack(call, 2))
                end
            end
            content.add(entry)
        end
    end
end

register_entries {
    -- Native mood-face tables
    {
        id = "DEFAULT",
        calls = {
            { "value", 100, "<color_green>8D</color>" },
            { "value", 50, "<color_green>:D</color>" },
            { "value", 10, "<color_green>:)</color>" },
            { "value", -10, "<color_white>:|</color>" },
            { "value", -50, "<color_red>):</color>" },
            { "value", -100, "<color_red>D:</color>" },
            { "value", -200, "<color_red>D8</color>" },
        },
    },
    {
        id = "DEFAULT_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>@U@</color>" },
            { "value", 100, "<color_green>OuO</color>" },
            { "value", 50, "<color_green>^u^</color>" },
            { "value", 10, "<color_green>n_n</color>" },
            { "value", -10, "<color_white>-_-</color>" },
            { "value", -50, "<color_red>-n-</color>" },
            { "value", -100, "<color_red>TnT</color>" },
            { "value", -200, "<color_red>XnX</color>" },
        },
    },
    {
        id = "THRESH_BIRD",
        calls = {
            { "value", 100, "<color_green>8D</color>" },
            { "value", 50, "<color_green>:D</color>" },
            { "value", 10, "<color_green>:></color>" },
            { "value", -10, "<color_white>:|</color>" },
            { "value", -50, "<color_red>):</color>" },
            { "value", -100, "<color_red>D:</color>" },
            { "value", -200, "<color_red>D8</color>" },
        },
    },
    {
        id = "THRESH_BIRD_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>@v@</color>" },
            { "value", 100, "<color_green>OvO</color>" },
            { "value", 50, "<color_green>ovo</color>" },
            { "value", 10, "<color_green>^v^</color>" },
            { "value", -10, "<color_white>-v-</color>" },
            { "value", -50, "<color_red>.v.</color>" },
            { "value", -100, "<color_red>TvT</color>" },
            { "value", -200, "<color_red>XvX</color>" },
        },
    },
    {
        id = "THRESH_FELINE",
        calls = {
            { "value", 100, "<color_green>8D</color>" },
            { "value", 50, "<color_green>:D</color>" },
            { "value", 10, "<color_green>:3</color>" },
            { "value", -10, "<color_white>:|</color>" },
            { "value", -50, "<color_red>):</color>" },
            { "value", -100, "<color_red>D:</color>" },
            { "value", -200, "<color_red>D8</color>" },
        },
    },
    {
        id = "THRESH_FELINE_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>@W@</color>" },
            { "value", 100, "<color_green>OWO</color>" },
            { "value", 50, "<color_green>owo</color>" },
            { "value", 10, "<color_green>^w^</color>" },
            { "value", -10, "<color_white>-w-</color>" },
            { "value", -50, "<color_red>-m-</color>" },
            { "value", -100, "<color_red>TmT</color>" },
            { "value", -200, "<color_red>XmX</color>" },
        },
    },
    {
        id = "THRESH_URSINE",
        calls = {
            { "value", 200, "<color_green>8(80D)</color>" },
            { "value", 100, "<color_green>8(:0D)</color>" },
            { "value", 50, "<color_green>8(:0))</color>" },
            { "value", 10, "<color_green>8(:0P)</color>" },
            { "value", -10, "<color_white>8(:0|)</color>" },
            { "value", -50, "<color_red>8(:0/)</color>" },
            { "value", -100, "<color_red>8(:0()</color>" },
            { "value", -200, "<color_red>8(>:0()</color>" },
        },
    },
    {
        id = "THRESH_URSINE_HORIZONTAL",
        calls = {
            { "value", 200, "<color_green>@W@</color>" },
            { "value", 100, "<color_green>OWO</color>" },
            { "value", 50, "<color_green>owo</color>" },
            { "value", 10, "<color_green>^w^</color>" },
            { "value", -10, "<color_white>-w-</color>" },
            { "value", -50, "<color_red>-m-</color>" },
            { "value", -100, "<color_red>TmT</color>" },
            { "value", -200, "<color_red>XmX</color>" },
        },
    },
}
