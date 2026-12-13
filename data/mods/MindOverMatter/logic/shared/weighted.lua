-- Weighted random dispatcher for MindOverMatter action hooks.
-- Always invoke strictly inside action `run` handlers, never inside queries or `when`.

local ccb = require("ccb")
local services = ccb.services

local M = {}

local function resolve_weight(entry, actor, p)
    local raw = entry.weight
    if type(raw) == "function" then
        raw = raw(actor, p)
    end
    local w = tonumber(raw) or 0
    if w < 0 or w ~= w then
        return 0
    end
    return w
end

--- Picks one entry from `entries` using `services.random.weighted_index` and runs it.
--- Each entry may provide `{ weight = number|fn, when = fn|nil, run = fn|string, args = table|nil }`.
function M.pick_and_run(entries, actor, p, hooks)
    if type(entries) ~= "table" or #entries == 0 then
        return false
    end
    local eligible = {}
    local weights = {}
    local total = 0
    for i = 1, #entries do
        local entry = entries[i]
        if entry.when == nil or entry.when(actor, p) then
            local w = resolve_weight(entry, actor, p)
            if w > 0 then
                eligible[#eligible + 1] = entry
                weights[#weights + 1] = w
                total = total + w
            end
        end
    end
    if #eligible == 0 or total <= 0 then
        return false
    end
    local idx = services.random.weighted_index(weights)
    local chosen = idx and eligible[idx] or nil
    if not chosen then
        return false
    end
    if type(chosen.run) == "function" then
        return chosen.run(actor, p)
    elseif type(chosen.run) == "string" and hooks then
        local args = chosen.args
        if type(args) == "function" then
            args = args(actor, p)
        elseif type(args) ~= "table" then
            args = { actor = actor }
        end
        return hooks.call(chosen.run, args)
    end
    return true
end

--- Picks and returns a value entry without running a handler.
function M.pick_value(entries, actor, p)
    if type(entries) ~= "table" or #entries == 0 then
        return nil
    end
    local eligible = {}
    local weights = {}
    local total = 0
    for i = 1, #entries do
        local entry = entries[i]
        if entry.when == nil or entry.when(actor, p) then
            local w = resolve_weight(entry, actor, p)
            if w > 0 then
                eligible[#eligible + 1] = entry
                weights[#weights + 1] = w
                total = total + w
            end
        end
    end
    if #eligible == 0 or total <= 0 then
        return nil
    end
    local idx = services.random.weighted_index(weights)
    return idx and eligible[idx] or nil
end

return M
