--- Pure table utility helpers shared across Lua modules.
local M = {}

--- Returns a shallow copy of `tbl`, or an empty table when `tbl` is nil/non-table.
function M.shallow_copy(tbl)
    local out = {}
    if type(tbl) ~= "table" then
        return out
    end
    for k, v in pairs(tbl) do
        out[k] = v
    end
    return out
end

--- Copies keys from `src` into `dst` only when `dst[k] == nil`.
function M.merge_missing(dst, src)
    if type(src) == "table" then
        for k, v in pairs(src) do
            if dst[k] == nil then
                dst[k] = v
            end
        end
    end
    return dst
end

--- Copies all keys from `src` into `dst`, overwriting existing values.
function M.merge_into(dst, src)
    if type(src) == "table" then
        for k, v in pairs(src) do
            dst[k] = v
        end
    end
    return dst
end

--- Appends array elements from `list` onto `dst`.
function M.extend(dst, list)
    if type(list) == "table" then
        for i = 1, #list do
            dst[#dst + 1] = list[i]
        end
    end
    return dst
end

--- Returns true when `target` appears in array `list`.
function M.contains(list, target)
    if type(list) ~= "table" then
        return false
    end
    for i = 1, #list do
        if list[i] == target then
            return true
        end
    end
    return false
end

--- Returns true when `tbl` has zero key/value pairs.
function M.is_empty(tbl)
    return type(tbl) ~= "table" or next(tbl) == nil
end

return M
