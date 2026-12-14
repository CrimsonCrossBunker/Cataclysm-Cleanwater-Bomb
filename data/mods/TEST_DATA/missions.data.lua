local ccb = require("ccb")

ccb.content.define_mission {
    id = "TEST_MISSION_GOAL_CONDITION1",
    name = ccb.content.text_without_extraction("Test mission goal condition"),
    description = ccb.content.text_without_extraction("Checks to see if the player has a specific item."),
    goal = "MGOAL_CONDITION",
    complete_when = "test_mission_goal_condition1_complete",
    difficulty = 2,
    value = 0,
    finish = {
        actions = {
            { handler = "test_mission_goal_condition1_finish" },
        },
    },
    origins = { "ORIGIN_GAME_START" },
}

ccb.content.define_mission {
    id = "TEST_MISSION_GOAL_CONDITION2",
    copy_from = "TEST_MISSION_GOAL_CONDITION1",
    goal = "MGOAL_CONDITION",
    origins = {},
}

ccb.content.define_mission {
    id = "TEST_MISSION_GENERIC_REWARD",
    copy_from = "TEST_MISSION_GOAL_CONDITION1",
    value = 125,
    generic_rewards = true,
}

ccb.content.define_mission {
    id = "TEST_MISSION_NO_GENERIC_REWARD",
    copy_from = "TEST_MISSION_GENERIC_REWARD",
    generic_rewards = false,
}

ccb.content.define_mission {
    id = "TEST_MISSION_FIND_ITEM_GIVER",
    name = ccb.content.text_without_extraction("Test mission item giver"),
    description = ccb.content.text_without_extraction("Checks Lua completion against the mission's reserved giver."),
    goal = "MGOAL_FIND_ITEM",
    difficulty = 1,
    value = 0,
    item = "test_rock",
    item_count = 1,
    origins = { "ORIGIN_GAME_START" },
}

ccb.content.define_mission {
    id = "TEST_MISSION_FIND_ITEM",
    name = ccb.content.text_without_extraction("Test find item mission"),
    description = ccb.content.text_without_extraction("Find a test rock."),
    goal = "MGOAL_FIND_ITEM",
    item = "test_rock",
    item_count = 1,
    difficulty = 0,
    value = 0,
    origins = { "ORIGIN_GAME_START" },
}
