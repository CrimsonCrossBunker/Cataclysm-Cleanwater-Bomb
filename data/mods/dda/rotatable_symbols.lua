local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        content.add(content.RotatableSymbol(spec))
    end
end

register_entries {
    -- Native rotatable-symbol groups
    { symbols = { "<", "^", ">", "v" }, },
    { symbols = { "┘", "└", "┌", "┐" }, },
    { symbols = { "│", "─" }, },
    { symbols = { "├", "┬", "┤", "┴" }, },
    { symbols = { "╝", "╚", "╔", "╗" }, },
    { symbols = { "║", "═" }, },
    { symbols = { "╠", "╦", "╣", "╩" }, },
    { symbols = { "╛", "╘", "╒", "╕" }, },
    { symbols = { "╫", "╪" }, },
    { symbols = { "╞", "╤", "╡", "╧" }, },
    { symbols = { "╜", "╙", "╓", "╖" }, },
    { symbols = { "╟", "╥", "╢", "╨" }, },
    { symbols = { "┃", "━" }, },
    { symbols = { "┆", "┄" }, },
    { symbols = { "┇", "┅" }, },
    { symbols = { "┊", "┈" }, },
    { symbols = { "┋", "┉" }, },
    { symbols = { "╎", "╌" }, },
    { symbols = { "╏", "╍" }, },
    { symbols = { "╯", "╰", "╭", "╮" }, },
    { symbols = { "▟", "▙", "▛", "▜" }, },
    { symbols = { "▚", "▞" }, },
    { symbols = { "▘", "▝", "▗", "▖" }, },
    { symbols = { "▁", "▏", "▔", "▕" }, },
}
