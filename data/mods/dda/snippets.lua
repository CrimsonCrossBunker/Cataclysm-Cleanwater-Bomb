local ccb = require("ccb")

ccb.runtime.handler("note_artisan_sketches_examined", function(payload)
    local services = ccb.services
    local key = "dialogue_artisans_seen_blacksmith_sketches"
    services.random.native_int(0, 0)
    local write = services.variables.set(payload.character, key, "yes", { include_before = false })
    if not write.ok then
        error(write.error.message)
    end
    services.native_events.emit("u_var_changed", { key, "yes" })
end)

local function to_snippet_text(value)
    if type(value) == "string" then
        if value == "" then
            return ""
        end
        return ccb.content.text(value)
    end
    return value
end

local function add_snippets(id, entries)
    local category = ccb.content.SnippetCategory { id = id }
    for _, item in ipairs(entries) do
        if type(item) ~= "table" or item.id == nil then
            if type(item) == "table" and item[1] ~= nil then
                category:text(to_snippet_text(item[1]), item[2])
            else
                category:text(to_snippet_text(item))
            end
        else
            local spec = {
                id = item.id,
                text = to_snippet_text(item.text),
            }
            if item.name ~= nil then
                spec.name = to_snippet_text(item.name)
            end
            if item.weight ~= nil then
                spec.weight = item.weight
            end
            if item.on_examine ~= nil then
                spec.on_examine = item.on_examine
            end
            category:entry(spec)
        end
    end
    ccb.content.add(category)
end

require("snippets_hints_logs_storms")(add_snippets)
require("snippets_shelters_labs_media")(add_snippets)
require("snippets_harvest_news_radio")(add_snippets)
require("snippets_delusions_items_notes")(add_snippets)
require("snippets_tarot_butchery_farewells")(add_snippets)
require("snippets_dialogue_combat_warnings")(add_snippets)
require("snippets_follower_needs_rules")(add_snippets)
require("snippets_hallucinations_art_relics")(add_snippets)
