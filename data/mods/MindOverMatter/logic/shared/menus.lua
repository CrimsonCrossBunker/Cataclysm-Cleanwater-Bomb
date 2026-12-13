-- Declarative interactive menu helpers for MindOverMatter.
-- Wraps `services.interaction.choose` and `services.interaction.input_text` with
-- localized/expanded titles, declarative choice filtering, and clean dispatch.

local ccb = require("ccb")
local hooks = require("ccb_hooks")
local helpers = require("logic.shared.helpers")
local services = ccb.services

local M = {}

--- Presents a declarative ChoiceSpec menu to the player and executes the chosen branch.
--- `spec` fields:
---   title        (string)     Menu header (localized & expanded).
---   allow_cancel (boolean?)   Defaults to false unless true.
---   speaker      (userdata?)  Speaker character handle for text expansion.
---   interlocutor (userdata?)  Optional NPC handle for text expansion.
---   vars         (table?)     Optional variables for `<u_val:...>` expansion.
---   choices      (table)      Array of choice definitions:
---     {
---       id          = string?,          -- Optional explicit id; defaults to tostring(index)
---       label       = string,           -- Display label (localized & expanded)
---       description = string?,          -- Optional choice description
---       hotkey      = string?,          -- Optional hotkey
---       show_disabled = boolean?,       -- Include disabled entry when enabled() == false
---       when        = function(actor, p)->boolean?,   -- Visibility gate (omitted when hidden)
---       enabled     = function(actor, p)->boolean?,   -- Enabled predicate (defaults true)
---       run         = function(actor, p)|string?,     -- Function or hook ID to invoke
---       args        = table|function(actor, p)?,      -- Optional hook args table
---     }
function M.choose(actor, spec, p)
    local speaker = spec.speaker or actor
    local interlocutor = spec.interlocutor
    local vars = spec.vars
    local items = {}
    local by_id = {}

    for i = 1, #(spec.choices or {}) do
        local c = spec.choices[i]
        local visible = (c.when == nil or c.when(actor, p) == true)
        if visible then
            local is_enabled = (c.enabled == nil or c.enabled(actor, p) == true)
            if is_enabled or c.show_disabled then
                local cid = c.id or tostring(i)
                items[#items + 1] = {
                    id = cid,
                    label = helpers.expand_text(c.label, speaker, interlocutor, vars),
                    description = c.description and helpers.expand_text(c.description, speaker, interlocutor, vars) or nil,
                    enabled = is_enabled,
                    hotkey = c.hotkey,
                }
                by_id[cid] = c
            end
        end
    end

    if #items == 0 then
        return false
    end

    local res = services.interaction.choose(items, {
        title = helpers.expand_text(spec.title or "Select an option", speaker, interlocutor, vars),
        allow_cancel = spec.allow_cancel == true,
    })
    if not res or not res.accepted or not res.id then
        return false
    end

    local chosen = by_id[res.id]
    if not chosen then
        return false
    end

    if type(chosen.run) == "function" then
        chosen.run(actor, p)
        return true
    elseif type(chosen.run) == "string" then
        local args = chosen.args
        if type(args) == "function" then
            args = args(actor, p)
        elseif type(args) ~= "table" then
            args = { actor = actor }
        end
        hooks.call(chosen.run, args)
        return true
    end
    return true
end

--- Prompts the user for text input cleanly. Returns string on accept or nil on cancel.
function M.input_text(prompt, default_text, speaker, interlocutor)
    local res = services.interaction.input_text(
        helpers.expand_text(prompt, speaker, interlocutor),
        { default = default_text and helpers.expand_text(default_text, speaker, interlocutor) or "" }
    )
    if res and res.accepted then
        return res.value
    end
    return nil
end

return M
