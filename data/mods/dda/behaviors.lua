local ccb = require("ccb")
local content = ccb.content

local function register_entries(entries)
    for _, spec in ipairs(entries) do
        local opts = {}
        for k, v in pairs(spec) do
            if k ~= "calls" then
                opts[k] = v
            end
        end
        local entry = content.Behavior(opts)
        if spec.calls then
            for _, call in ipairs(spec.calls) do
                entry[call[1]](entry, table.unpack(call, 2))
            end
        end
        content.add(entry)
    end
end

register_entries {
    -- Native behavior trees and named Lua policies
    {
        id = "SPLIT",
        strategy = "sequential",
        goal = "SPLIT",
        calls = {
            { "when_native", "monster_not_hallucination", "", false },
            { "when_native", "monster_split_possible", "", false },
            { "when_native", "monster_special_available", "SPLIT", false },
        },
    },
    {
        id = "ABSORB_ITEMS",
        strategy = "sequential",
        goal = "ABSORB_ITEMS",
        calls = {
            { "when_native", "monster_not_hallucination", "", false },
            { "when_native", "monster_split_possible", "", true },
            { "when_native", "monster_special_available", "!SPLIT", false },
            { "when_native", "monster_special_available", "ABSORB_ITEMS", false },
            { "when_native", "monster_items_available", "", false },
        },
    },
    {
        id = "EAT_CROP",
        strategy = "sequential",
        goal = "EAT_CROP",
        calls = {
            { "when_native", "monster_not_hallucination", "", false },
            { "when_native", "monster_special_available", "EAT_CROP", false },
            { "when_native", "monster_adjacent_plants", "", false },
        },
    },
    {
        id = "npc_decision",
        strategy = "fallback",
        calls = { { "child", "npc_combat" }, { "child", "npc_investigate" }, { "child", "npc_priorities" } },
    },
    {
        id = "npc_combat",
        strategy = "fallback",
        calls = { { "child", "npc_flee" }, { "child", "npc_fight" }, { "when_native", "npc_in_danger", "", false } },
    },
    {
        id = "npc_flee",
        goal = "flee",
        calls = { { "when_native", "npc_should_flee", "", false } },
    },
    {
        id = "npc_fight",
        goal = "fight",
        calls = { { "when_native", "npc_has_target", "", false } },
    },
    {
        id = "npc_investigate",
        goal = "investigate_sound",
        calls = { { "when_native", "npc_has_sound_alerts", "", false } },
    },
    {
        id = "npc_priorities",
        strategy = "utility",
        calls = {
            { "child", "npc_needs" },
            { "child", "npc_duty" },
            { "child", "npc_follow_embarked" },
            { "child", "npc_follow" },
            { "child", "npc_player_order" },
            { "child", "npc_camp_work" },
            { "child", "npc_return_to_camp" },
            { "child", "npc_free_time" },
        },
    },
    {
        id = "npc_duty",
        strategy = "fallback",
        calls = {
            { "child", "npc_return_to_post" },
            { "child", "npc_hold_post" },
            { "score_native", "npc_duty_urgency", "" },
        },
    },
    {
        id = "npc_return_to_post",
        goal = "return_to_guard_pos",
        calls = {
            { "when_native", "npc_on_shift", "", false },
            { "when_native", "npc_displaced_from_post", "", false },
        },
    },
    {
        id = "npc_hold_post",
        goal = "hold_position",
        calls = { { "when_native", "npc_on_shift", "", false } },
    },
    {
        id = "npc_follow_embarked",
        goal = "follow_embarked",
        calls = { { "when_native", "npc_should_embark", "", false }, { "score_native", "npc_embark_urgency", "" } },
    },
    {
        id = "npc_follow",
        goal = "follow_player",
        calls = { { "when_native", "npc_is_following", "", false }, { "score_native", "npc_following_urgency", "" } },
    },
    {
        id = "npc_player_order",
        goal = "goto_ordered_position",
        calls = {
            { "when_native", "npc_has_goto_order", "", false },
            { "score_native", "npc_goto_order_urgency", "" },
        },
    },
    {
        id = "npc_needs",
        strategy = "utility",
        calls = {
            { "child", "npc_homeostasis" },
            { "child", "npc_thirst" },
            { "child", "npc_hunger" },
            { "child", "npc_sleepiness" },
        },
    },
    {
        id = "npc_homeostasis",
        strategy = "fallback",
        calls = {
            { "child", "npc_obtain_warmth" },
            { "child", "npc_make_fire" },
            { "when_native", "npc_needs_warmth_badly", "", false },
            { "score_native", "npc_warmth_urgency", "" },
        },
    },
    {
        id = "npc_obtain_warmth",
        goal = "seek_warmth",
        calls = { { "when_native", "npc_can_obtain_warmth", "", false } },
    },
    {
        id = "npc_make_fire",
        goal = "seek_warmth",
        calls = { { "when_native", "npc_can_make_fire", "", false } },
    },
    {
        id = "npc_thirst",
        strategy = "sequential",
        calls = {
            { "child", "npc_obtain_water" },
            { "when_native", "npc_needs_water_badly", "", false },
            { "score_native", "npc_thirst_urgency", "" },
        },
    },
    {
        id = "npc_obtain_water",
        strategy = "fallback",
        calls = { { "child", "npc_drink_water" }, { "child", "npc_seek_water" } },
    },
    {
        id = "npc_drink_water",
        goal = "drink_water",
        calls = { { "when_native", "npc_has_water", "", false } },
    },
    {
        id = "npc_seek_water",
        goal = "drink_water",
        calls = { { "when_native", "npc_can_obtain_water", "", false } },
    },
    {
        id = "npc_hunger",
        strategy = "sequential",
        calls = {
            { "child", "npc_obtain_food" },
            { "when_native", "npc_needs_food_badly", "", false },
            { "score_native", "npc_hunger_urgency", "" },
        },
    },
    {
        id = "npc_obtain_food",
        strategy = "fallback",
        calls = { { "child", "npc_eat_food" }, { "child", "npc_forage_food" } },
    },
    {
        id = "npc_eat_food",
        goal = "eat_food",
        calls = { { "when_native", "npc_has_food", "", false } },
    },
    {
        id = "npc_forage_food",
        goal = "eat_food",
        calls = { { "when_native", "npc_can_obtain_food", "", false } },
    },
    {
        id = "npc_sleepiness",
        strategy = "sequential",
        calls = {
            { "child", "npc_go_to_sleep" },
            { "when_native", "npc_needs_sleep_badly", "", false },
            { "score_native", "npc_sleepiness_urgency", "" },
        },
    },
    {
        id = "npc_go_to_sleep",
        goal = "go_to_sleep",
        calls = { { "when_native", "npc_can_sleep", "", false } },
    },
    {
        id = "npc_camp_work",
        goal = "camp_work",
        calls = { { "when_native", "npc_has_camp_job", "", false }, { "score_native", "npc_camp_work_urgency", "" } },
    },
    {
        id = "npc_return_to_camp",
        goal = "return_to_camp",
        calls = {
            { "when_native", "npc_is_away_from_camp", "", false },
            { "score_native", "npc_return_to_camp_urgency", "" },
        },
    },
    {
        id = "npc_free_time",
        goal = "free_time",
        calls = { { "when_native", "npc_is_camp_idle", "", false }, { "score_native", "npc_free_time_urgency", "" } },
    },
}
