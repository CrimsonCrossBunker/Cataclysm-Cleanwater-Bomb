local ccb = require("ccb")

return function(add_group)
    add_group({
        id = "nested_lc_brigandine_vest",
        name = ccb.content.text("mild steel brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_lc_brigandine", "armor_lc_brigandine_xs", "xl_armor_lc_brigandine",
    })
    add_group({
        id = "nested_mc_brigandine_vest",
        name = ccb.content.text("medium steel brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_mc_brigandine", "armor_mc_brigandine_xs", "xl_armor_mc_brigandine",
    })
    add_group({
        id = "nested_hc_brigandine_vest",
        name = ccb.content.text("high steel brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_hc_brigandine", "armor_hc_brigandine_xs", "xl_armor_hc_brigandine",
    })
    add_group({
        id = "nested_ch_brigandine_vest",
        name = ccb.content.text("hardened steel brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_ch_brigandine", "armor_ch_brigandine_xs", "xl_armor_ch_brigandine",
    })
    add_group({
        id = "nested_qt_brigandine_vest",
        name = ccb.content.text("tempered steel brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_qt_brigandine", "armor_qt_brigandine_xs", "xl_armor_qt_brigandine",
    })
    add_group({
        id = "nested_all_brigandine_vest",
        name = ccb.content.text("brigandines"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_vest", "nested_mc_brigandine_vest", "nested_hc_brigandine_vest",
        "nested_ch_brigandine_vest", "nested_qt_brigandine_vest",
    })
    add_group({
        id = "nested_lc_brigandine_coat",
        name = ccb.content.text("mild steel brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_lc_coat_brigandine", "armor_lc_coat_brigandine_xs",
        "xl_armor_lc_coat_brigandine",
    })
    add_group({
        id = "nested_mc_brigandine_coat",
        name = ccb.content.text("medium steel brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_mc_coat_brigandine", "armor_mc_coat_brigandine_xs",
        "xl_armor_mc_coat_brigandine",
    })
    add_group({
        id = "nested_hc_brigandine_coat",
        name = ccb.content.text("high steel brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_hc_coat_brigandine", "armor_hc_coat_brigandine_xs",
        "xl_armor_hc_coat_brigandine",
    })
    add_group({
        id = "nested_ch_brigandine_coat",
        name = ccb.content.text("hardened steel brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_ch_coat_brigandine", "armor_ch_coat_brigandine_xs",
        "xl_armor_ch_coat_brigandine",
    })
    add_group({
        id = "nested_qt_brigandine_coat",
        name = ccb.content.text("tempered steel brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_qt_coat_brigandine", "armor_qt_coat_brigandine_xs",
        "xl_armor_qt_coat_brigandine",
    })
    add_group({
        id = "nested_all_brigandine_coat",
        name = ccb.content.text("brigandine coats"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_coat", "nested_mc_brigandine_coat", "nested_hc_brigandine_coat",
        "nested_ch_brigandine_coat", "nested_qt_brigandine_coat",
    })
    add_group({
        id = "nested_lc_brigandine_shoulders",
        name = ccb.content.text("mild steel brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_lc_brigandine_shoulders", "armor_lc_brigandine_shoulders_xs",
        "xl_armor_lc_brigandine_shoulders",
    })
    add_group({
        id = "nested_mc_brigandine_shoulders",
        name = ccb.content.text("medium steel brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_mc_brigandine_shoulders", "armor_mc_brigandine_shoulders_xs",
        "xl_armor_mc_brigandine_shoulders",
    })
    add_group({
        id = "nested_hc_brigandine_shoulders",
        name = ccb.content.text("high steel brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_hc_brigandine_shoulders", "armor_hc_brigandine_shoulders_xs",
        "xl_armor_hc_brigandine_shoulders",
    })
    add_group({
        id = "nested_ch_brigandine_shoulders",
        name = ccb.content.text("hardened steel brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_ch_brigandine_shoulders", "armor_ch_brigandine_shoulders_xs",
        "xl_armor_ch_brigandine_shoulders",
    })
    add_group({
        id = "nested_qt_brigandine_shoulders",
        name = ccb.content.text("tempered steel brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_qt_brigandine_shoulders", "armor_qt_brigandine_shoulders_xs",
        "xl_armor_qt_brigandine_shoulders",
    })
    add_group({
        id = "nested_all_brigandin_shoulders",
        name = ccb.content.text("brigandines with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandines with shoulder guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_shoulders", "nested_mc_brigandine_shoulders",
        "nested_hc_brigandine_shoulders", "nested_ch_brigandine_shoulders",
        "nested_qt_brigandine_shoulders",
    })
    add_group({
        id = "nested_lc_brigandine_coat_shoulders",
        name = ccb.content.text("mild steel brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_lc_coat_brigandine_shoulders", "armor_lc_coat_brigandine_shoulders_xs",
        "xl_armor_lc_coat_brigandine_shoulders",
    })
    add_group({
        id = "nested_mc_brigandine_coat_shoulders",
        name = ccb.content.text("medium steel brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_mc_coat_brigandine_shoulders", "armor_mc_coat_brigandine_shoulders_xs",
        "xl_armor_mc_coat_brigandine_shoulders",
    })
    add_group({
        id = "nested_hc_brigandine_coat_shoulders",
        name = ccb.content.text("high steel brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_hc_coat_brigandine_shoulders", "armor_hc_coat_brigandine_shoulders_xs",
        "xl_armor_hc_coat_brigandine_shoulders",
    })
    add_group({
        id = "nested_ch_brigandine_coat_shoulders",
        name = ccb.content.text("hardened steel brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_ch_coat_brigandine_shoulders", "armor_ch_coat_brigandine_shoulders_xs",
        "xl_armor_ch_coat_brigandine_shoulders",
    })
    add_group({
        id = "nested_qt_brigandine_coat_shoulders",
        name = ccb.content.text("tempered steel brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "armor_qt_coat_brigandine_shoulders", "armor_qt_coat_brigandine_shoulders_xs",
        "xl_armor_qt_coat_brigandine_shoulders",
    })
    add_group({
        id = "nested_all_brigandin_coat_shoulders",
        name = ccb.content.text("brigandine coats with shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine coats with shoulder guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_coat_shoulders", "nested_mc_brigandine_coat_shoulders",
        "nested_hc_brigandine_coat_shoulders", "nested_ch_brigandine_coat_shoulders",
        "nested_qt_brigandine_coat_shoulders",
    })
    add_group({
        id = "nested_lc_brigandine_shoulderguards",
        name = ccb.content.text("mild steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_shoulder_guards", "lc_shoulder_guards_xs", "xl_lc_shoulder_guards" })
    add_group({
        id = "nested_mc_brigandine_shoulderguards",
        name = ccb.content.text("medium steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_shoulder_guards", "mc_shoulder_guards_xs", "xl_mc_shoulder_guards" })
    add_group({
        id = "nested_hc_brigandine_shoulderguards",
        name = ccb.content.text("high steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_shoulder_guards", "hc_shoulder_guards_xs", "xl_hc_shoulder_guards" })
    add_group({
        id = "nested_ch_brigandine_shoulderguards",
        name = ccb.content.text("hardened steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_shoulder_guards", "ch_shoulder_guards_xs", "xl_ch_shoulder_guards" })
    add_group({
        id = "nested_qt_brigandine_shoulderguards",
        name = ccb.content.text("tempered steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_shoulder_guards", "qt_shoulder_guards_xs", "xl_qt_shoulder_guards" })
    add_group({
        id = "nested_all_brigandin_shoulderguards",
        name = ccb.content.text("steel shoulder guards"),
        description = ccb.content.text("Recipes related to constructing various sizes of shoulder guards."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_shoulderguards", "nested_mc_brigandine_shoulderguards",
        "nested_hc_brigandine_shoulderguards", "nested_ch_brigandine_shoulderguards",
        "nested_qt_brigandine_shoulderguards",
    })
    add_group({
        id = "nested_all_brigandin_hands",
        name = ccb.content.text("steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HANDS",
        activity_level = 2,
    }, {
        "nested_lc_brigandine_hands", "nested_mc_brigandine_hands",
        "nested_hc_brigandine_hands", "nested_ch_brigandine_hands", "nested_qt_brigandine_hands",
    })
    add_group({
        id = "nested_lc_brigandine_hands",
        name = ccb.content.text("mild steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_brigandine_hands", "lc_brigandine_hands_xs", "xl_lc_brigandine_hands",
    })
    add_group({
        id = "nested_mc_brigandine_hands",
        name = ccb.content.text("medium steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "mc_brigandine_hands", "mc_brigandine_hands_xs", "xl_mc_brigandine_hands",
    })
    add_group({
        id = "nested_hc_brigandine_hands",
        name = ccb.content.text("high steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hc_brigandine_hands", "hc_brigandine_hands_xs", "xl_hc_brigandine_hands",
    })
    add_group({
        id = "nested_ch_brigandine_hands",
        name = ccb.content.text("hardened steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "ch_brigandine_hands", "ch_brigandine_hands_xs", "xl_ch_brigandine_hands",
    })
    add_group({
        id = "nested_qt_brigandine_hands",
        name = ccb.content.text("tempered steel brigandine gloves"),
        description = ccb.content.text("Recipes related to constructing various sizes of brigandine gloves."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "qt_brigandine_hands", "qt_brigandine_hands_xs", "xl_qt_brigandine_hands",
    })
    add_group({
        id = "nested_lc_chainmail_face",
        name = ccb.content.text("mild steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_chainmail_face", "xl_lc_chainmail_face", "xs_lc_chainmail_face" })
    add_group({
        id = "nested_mc_chainmail_face",
        name = ccb.content.text("medium steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_chainmail_face", "xl_mc_chainmail_face", "xs_mc_chainmail_face" })
    add_group({
        id = "nested_hc_chainmail_face",
        name = ccb.content.text("high steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_chainmail_face", "xl_hc_chainmail_face", "xs_hc_chainmail_face" })
    add_group({
        id = "nested_ch_chainmail_face",
        name = ccb.content.text("hardened steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_chainmail_face", "xl_ch_chainmail_face", "xs_ch_chainmail_face" })
    add_group({
        id = "nested_qt_chainmail_face",
        name = ccb.content.text("tempered steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_chainmail_face", "xl_qt_chainmail_face", "xs_qt_chainmail_face" })
    add_group({
        id = "nested_all_chainmail_face",
        name = ccb.content.text("steel chain partial aventails"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of chainmail partial aventails designed to attach to a metal cap and provide extra face and neck protection."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_face", "nested_mc_chainmail_face", "nested_hc_chainmail_face",
        "nested_ch_chainmail_face", "nested_qt_chainmail_face",
    })
    add_group({
        id = "nested_lc_chainmail_aventail",
        name = ccb.content.text("mild steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "lc_chainmail_aventail", "xl_lc_chainmail_aventail", "xs_lc_chainmail_aventail",
    })
    add_group({
        id = "nested_mc_chainmail_aventail",
        name = ccb.content.text("medium steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "mc_chainmail_aventail", "xl_mc_chainmail_aventail", "xs_mc_chainmail_aventail",
    })
    add_group({
        id = "nested_hc_chainmail_aventail",
        name = ccb.content.text("high steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "hc_chainmail_aventail", "xl_hc_chainmail_aventail", "xs_hc_chainmail_aventail",
    })
    add_group({
        id = "nested_ch_chainmail_aventail",
        name = ccb.content.text("hardened steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "ch_chainmail_aventail", "xl_ch_chainmail_aventail", "xs_ch_chainmail_aventail",
    })
    add_group({
        id = "nested_qt_chainmail_aventail",
        name = ccb.content.text("tempered steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "qt_chainmail_aventail", "xl_qt_chainmail_aventail", "xs_qt_chainmail_aventail",
    })
    add_group({
        id = "nested_all_chainmail_aventail",
        name = ccb.content.text("steel chain aventails"),
        description = ccb.content.text("Recipes related to constructing various types and sizes of chainmail aventails designed to attach to a metal cap and provide extra face, neck and shoulder protection."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_chainmail_aventail", "nested_mc_chainmail_aventail",
        "nested_hc_chainmail_aventail", "nested_ch_chainmail_aventail",
        "nested_qt_chainmail_aventail",
    })
    add_group({
        id = "nested_lc_helmet_nasal",
        name = ccb.content.text("mild steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets out of mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_helmet_nasal", "xl_lc_helmet_nasal", "xs_lc_helmet_nasal" })
    add_group({
        id = "nested_mc_helmet_nasal",
        name = ccb.content.text("medium steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets out of medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_helmet_nasal", "xl_mc_helmet_nasal", "xs_mc_helmet_nasal" })
    add_group({
        id = "nested_hc_helmet_nasal",
        name = ccb.content.text("high steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets out of high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_helmet_nasal", "xl_hc_helmet_nasal", "xs_hc_helmet_nasal" })
    add_group({
        id = "nested_ch_helmet_nasal",
        name = ccb.content.text("hardened steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets out of hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_helmet_nasal", "xl_ch_helmet_nasal", "xs_ch_helmet_nasal" })
    add_group({
        id = "nested_qt_helmet_nasal",
        name = ccb.content.text("tempered steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets out of tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_helmet_nasal", "xl_qt_helmet_nasal", "xs_qt_helmet_nasal" })
    add_group({
        id = "nested_all_helmet_nasal",
        name = ccb.content.text("steel nasal helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Viking style nasal helmets."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_helmet_nasal", "nested_mc_helmet_nasal", "nested_hc_helmet_nasal",
        "nested_ch_helmet_nasal", "nested_qt_helmet_nasal",
    })
    add_group({
        id = "nested_lc_helmet_turban",
        name = ccb.content.text("mild steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets out of mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_helmet_turban", "xl_lc_helmet_turban", "xs_lc_helmet_turban" })
    add_group({
        id = "nested_mc_helmet_turban",
        name = ccb.content.text("medium steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets out of medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_helmet_turban", "xl_mc_helmet_turban", "xs_mc_helmet_turban" })
    add_group({
        id = "nested_hc_helmet_turban",
        name = ccb.content.text("high steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets out of high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_helmet_turban", "xl_hc_helmet_turban", "xs_hc_helmet_turban" })
    add_group({
        id = "nested_ch_helmet_turban",
        name = ccb.content.text("hardened steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets out of hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_helmet_turban", "xl_ch_helmet_turban", "xs_ch_helmet_turban" })
    add_group({
        id = "nested_qt_helmet_turban",
        name = ccb.content.text("tempered steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets out of tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_helmet_turban", "xl_qt_helmet_turban", "xs_qt_helmet_turban" })
    add_group({
        id = "nested_all_helmet_turban",
        name = ccb.content.text("steel turban helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style turban helmets."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_helmet_turban", "nested_mc_helmet_turban", "nested_hc_helmet_turban",
        "nested_ch_helmet_turban", "nested_qt_helmet_turban",
    })
    add_group({
        id = "nested_lc_steel_facemask",
        name = ccb.content.text("mild steel face masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks out of mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_steel_facemask", "xl_lc_steel_facemask", "xs_lc_steel_facemask" })
    add_group({
        id = "nested_mc_steel_facemask",
        name = ccb.content.text("medium steel face masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks out of medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_steel_facemask", "xl_mc_steel_facemask", "xs_mc_steel_facemask" })
    add_group({
        id = "nested_hc_steel_facemask",
        name = ccb.content.text("high steel face masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks out of high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_steel_facemask", "xl_hc_steel_facemask", "xs_hc_steel_facemask" })
    add_group({
        id = "nested_ch_steel_facemask",
        name = ccb.content.text("hardened steel face masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks out of hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_steel_facemask", "xl_ch_steel_facemask", "xs_ch_steel_facemask" })
    add_group({
        id = "nested_qt_steel_facemask",
        name = ccb.content.text("tempered steel face masks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks out of tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_steel_facemask", "xl_qt_steel_facemask", "xs_qt_steel_facemask" })
    add_group({
        id = "nested_all_steel_facemask",
        name = ccb.content.text("steel facemasks"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style steel facemasks."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, {
        "nested_lc_steel_facemask", "nested_mc_steel_facemask", "nested_hc_steel_facemask",
        "nested_ch_steel_facemask", "nested_qt_steel_facemask",
    })
    add_group({
        id = "nested_lc_mirror_armor",
        name = ccb.content.text("mild steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor out of mild steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "lc_mirror_armor", "xl_lc_mirror_armor", "xs_lc_mirror_armor" })
    add_group({
        id = "nested_mc_mirror_armor",
        name = ccb.content.text("medium steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor out of medium steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "mc_mirror_armor", "xl_mc_mirror_armor", "xs_mc_mirror_armor" })
    add_group({
        id = "nested_hc_mirror_armor",
        name = ccb.content.text("high steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor out of high steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "hc_mirror_armor", "xl_hc_mirror_armor", "xs_hc_mirror_armor" })
    add_group({
        id = "nested_ch_mirror_armor",
        name = ccb.content.text("hardened steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor out of hardened steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "ch_mirror_armor", "xl_ch_mirror_armor", "xs_ch_mirror_armor" })
    add_group({
        id = "nested_qt_mirror_armor",
        name = ccb.content.text("tempered steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor out of tempered steel."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "qt_mirror_armor", "xl_qt_mirror_armor", "xs_qt_mirror_armor" })
    add_group({
        id = "nested_all_mirror_armor",
        name = ccb.content.text("steel mirror armor"),
        description = ccb.content.text("Recipes related to constructing various sizes of Arabic style mirror armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 2,
    }, {
        "nested_lc_mirror_armor", "nested_mc_mirror_armor", "nested_hc_mirror_armor",
        "nested_ch_mirror_armor", "nested_qt_mirror_armor",
    })
    add_group({
        id = "nested_legguard_bronze",
        name = ccb.content.text("bronze greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of greaves made out of bronze."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, { "legguard_bronze", "xl_legguard_bronze", "xs_legguard_bronze" })
    add_group({
        id = "nested_armguard_bronze",
        name = ccb.content.text("bronze vambraces"),
        description = ccb.content.text("Recipes related to constructing various sizes of vambraces made out of bronze."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_ARMS",
        activity_level = 2,
    }, { "armguard_bronze", "xl_armguard_bronze", "xs_armguard_bronze" })
    add_group({
        id = "nested_helmet_bronze",
        name = ccb.content.text("bronze helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes of single piece helmets made out of bronze."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "helmet_bronze", "xl_helmet_bronze", "xs_helmet_bronze" })
    add_group({
        id = "nested_helmet_corinthian",
        name = ccb.content.text("Corinthian helms"),
        description = ccb.content.text("Recipes related to constructing various sizes of helmets made out of bronze in the Ancient Greek Corinthian style."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "helmet_corinthian", "xl_helmet_corinthian", "helmet_corinthian_xs" })
    add_group({
        id = "nested_all_helmet_bronze",
        name = ccb.content.text("bronze helmets"),
        description = ccb.content.text("Recipes related to constructing various sizes and styles of helmets made out of bronze."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "nested_helmet_bronze", "nested_helmet_corinthian" })
    add_group({
        id = "nested_legguard_metal",
        name = ccb.content.text("iron greaves"),
        description = ccb.content.text("Recipes related to constructing various sizes of greaves made out of iron."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, { "legguard_metal", "xl_legguard_metal", "xs_legguard_metal" })
    add_group({
        id = "nested_loincloth",
        name = ccb.content.text("loincloths"),
        description = ccb.content.text("Recipes related to making loincloths out of varied materials."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_LEGS",
        activity_level = 2,
    }, { "loincloth", "loincloth_fur", "loincloth_leather", "loincloth_wool" })
    add_group({
        id = "nested_throat_guard",
        name = ccb.content.text("throat guards"),
        description = ccb.content.text("Recipes related to making throat guards out of varied materials."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 2,
    }, { "throat_guard_nylon", "throat_guard_canvas", "throat_guard_mercenary" })
    add_group({
        id = "nested_pouch",
        name = ccb.content.text("pouches"),
        description = ccb.content.text("Recipes related to making pouches for a variety of roles and purposes."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_STORAGE",
        activity_level = 2,
    }, {
        "legrig", "dump_pouch", "sustainment_pouch", "legpouch", "legpouch_large", "armrig",
        "chestpouch", "chestpouch_leather", "grenade_pouch", "grenadebandolier",
        "tactical_grenade_pouch", "stone_pouch", "leather_stone_pouch", "flintlock_pouch",
        "tactical_shotshell_pouch", "tool_pouch", "triple_stacker_pouch", "ammo_pouch",
        "ankle_wallet_pouch", "ragpouch", "leather_pouch",
    })
    add_group({
        id = "nested_cloak",
        name = ccb.content.text("cloaks"),
        description = ccb.content.text("Recipes related to making cloaks out of varied materials."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 2,
    }, {
        "cloak", "cloak_denim", "cloak_fur", "cloak_leather", "cloak_wool", "grass_cloak",
    })
    add_group({
        id = "nested_mutagen_primers",
        name = ccb.content.text("mutagen primers"),
        description = ccb.content.text("Recipes related to synthesizing substances to aid in directing mutagenic change."),
        category = "CC_CHEM",
        subcategory = "CSC_CHEM_MUTAGEN",
        activity_level = 2,
    }, {
        "iv_purifier", "iv_mutagen", "iv_mutagen_rat", "iv_mutagen_chiropteran",
        "iv_mutagen_fish", "iv_mutagen_bird", "iv_mutagen_mouse", "iv_mutagen_elfa",
        "iv_mutagen_alpha", "iv_mutagen_beast", "iv_mutagen_slime", "iv_mutagen_plant",
        "iv_mutagen_snail", "iv_mutagen_feline", "iv_mutagen_ursine", "iv_mutagen_rabbit",
        "iv_mutagen_spider", "iv_mutagen_raptor", "iv_mutagen_cattle", "iv_mutagen_lupine",
        "iv_mutagen_insect", "iv_mutagen_lizard", "iv_mutagen_chimera", "iv_mutagen_medical",
        "iv_mutagen_crustacean", "iv_mutagen_troglobite", "iv_mutagen_batrachian",
        "iv_mutagen_cephalopod",
    })
    add_group({
        id = "nested_mutagen",
        name = ccb.content.text("mutagens"),
        description = ccb.content.text("Recipes related to synthesizing mutagenic substances."),
        category = "CC_CHEM",
        subcategory = "CSC_CHEM_MUTAGEN",
        activity_level = 2,
    }, {
        "purifier", "mutagen", "mutagen_rat", "mutagen_chiropteran", "mutagen_fish",
        "mutagen_bird", "mutagen_mouse", "mutagen_elfa", "mutagen_alpha",
        "mutagen_alpha_from_sample", "mutagen_beast", "mutagen_slime", "mutagen_plant",
        "mutagen_snail", "mutagen_feline", "mutagen_ursine", "mutagen_rabbit", "mutagen_spider",
        "mutagen_raptor", "mutagen_cattle", "mutagen_lupine", "mutagen_insect", "mutagen_lizard",
        "mutagen_chimera", "mutagen_medical", "mutagen_crustacean", "mutagen_troglobite",
        "mutagen_batrachian", "mutagen_cephalopod",
    })
    add_group({
        id = "nested_acid",
        name = ccb.content.text("acids"),
        description = ccb.content.text("Recipes related to synthesizing various acidic substances."),
        category = "CC_CHEM",
        subcategory = "CSC_CHEM_CHEMICALS",
        activity_level = 2,
    }, {
        "formic_acid", "formic_acid_from_oxalic_acid", "formic_acid_with_blood",
        "formic_acid_with_blood_distill", "chem_acetic_acid", "chem_acetic_acid_with_blood",
        "chem_acetic_acid_with_blood_distill", "chem_muriatic_acid",
        "chem_muriatic_acid_by_electrolysis", "chem_muriatic_acid_with_blood",
        "chem_muriatic_acid_with_blood_distill", "chem_citric_acid",
        "chem_nitric_acid_from ammonia", "chem_nitric_acid_from_muriatic",
        "chem_nitric_acid_from_sulphuric", "chem_sulphuric_acid",
        "chem_sulphuric_acid_with platinum", "chem_sulphuric_acid_with_blood",
        "acetic_anhydride", "chem_hydrogen_peroxide", "chem_hydrogen_peroxide_conc",
    })
    add_group({
        id = "nested_link_sheet",
        name = ccb.content.text("chainmail sheets"),
        description = ccb.content.text("Recipes related to making sheets of chainmail of different steel qualities."),
        category = "CC_OTHER",
        subcategory = "CSC_OTHER_MATERIALS",
        activity_level = 2,
    }, {
        "lc_link_sheet", "mc_link_sheet", "hc_link_sheet", "ch_link_sheet", "qt_link_sheet",
    })
    add_group({
        id = "nested_spears",
        name = ccb.content.text("spears"),
        description = ccb.content.text("Recipes related to making spears from various materials."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_PIERCING",
        activity_level = 2,
    }, {
        "pointy_stick", "pointy_stick_long", "simple_spear_pipe", "spear_bronze",
        "spear_copper", "spear_knife", "spear_knife_proper", "spear_knife_superior",
        "spear_knife_superior_from simple version", "spear_pipe", "spear_rebar",
        "spear_shaft_sharpened", "spear_spike", "nested_steel_spears", "spear_steel_crude",
        "spear_stone", "spear_stone_simple", "spear_wood", "spear_wood_simple", "nested_pikes",
        "crude_goedendag",
    })
    add_group({
        id = "nested_steel_spears",
        name = ccb.content.text("steel spears"),
        description = ccb.content.text("Recipes related to constructing steel spears from various materials."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "spear_steel", "lc_spear_steel", "hc_spear_steel", "ch_spear_steel", "qt_spear_steel",
    })
    add_group({
        id = "nested_pikes",
        name = ccb.content.text("pikes"),
        description = ccb.content.text("Recipes related to constructing pikes from various materials."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "nested_steel_pikes", "pike_bronze", "pike_copper", "pike_wood", "simple_pike_pipe",
        "pike_pipe",
    })
    add_group({
        id = "nested_steel_pikes",
        name = ccb.content.text("steel pikes"),
        description = ccb.content.text("Recipes related to constructing steel pikes from various materials."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, { "pike", "lc_pike", "hc_pike", "ch_pike", "qt_pike" })
    add_group({
        id = "nested_throwing_weapons",
        name = ccb.content.text("throwing weapons"),
        description = ccb.content.text("Recipes related to making all kind of weapons designed to be thrown at the enemy."),
        category = "CC_WEAPON",
        subcategory = "CSC_WEAPON_RANGED",
        activity_level = 2,
    }, {
        "lawn_dart", "weighted_dart", "throwing_knife", "throwing_axe", "throwing_stick",
        "nested_javelins",
    })
    add_group({
        id = "nested_javelins",
        name = ccb.content.text("javelins"),
        description = ccb.content.text("Recipes related to constructing all kinds of javelins in their various forms."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 2,
    }, {
        "javelin_fletched", "javelin_fletched_bronze", "javelin", "javelin_iron",
    })
    add_group({
        id = "nested_ballistic_plates",
        name = ccb.content.text("makeshift ballistic plates"),
        description = ccb.content.text("Recipes related to constructing makeshift ESAPI and ESBI plates."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 6,
    }, {
        "scrap_esapi_plate", "lc_esapi_plate", "mc_esapi_plate", "hc_esapi_plate",
        "ch_esapi_plate", "qt_esapi_plate", "scrap_esbi_plate", "lc_esbi_plate", "mc_esbi_plate",
        "hc_esbi_plate", "ch_esbi_plate", "qt_esbi_plate",
    })
    add_group({
        id = "nested_cardboard_armor",
        name = ccb.content.text("cardboard armor"),
        description = ccb.content.text("Recipes related to the construction of cardboard 'armor'."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 2,
    }, {
        "helmet_cardboard", "armor_cardboard", "armor_cardboard_cuirass", "cardboard_crown",
    }, { "cardboard_shield" })
    add_group({
        id = "nested_bullet_necklaces",
        name = ccb.content.text("casing necklaces"),
        description = ccb.content.text("Recipes dealing with the manufacture of necklaces made with bullet casings, including ones made through simple techniques or more refined workmanship."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "simple_pistol_cartridge_necklace", "simple_rifle_cartridge_necklace",
        "simple_ordnance_cartridge_necklace", "fancy_pistol_cartridge_necklace",
        "fancy_rifle_cartridge_necklace", "fancy_ordinance_cartridge_necklace",
    })
    add_group({
        id = "nested_combat_exoskeleton_armor_reinforcement",
        name = ccb.content.text("exoskeleton armors reinforcements"),
        description = ccb.content.text("Recipes related to the reinforcement of standard exoskeleton armors."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "combat_exoskeleton_armor_head_heavy_reinforced",
        "combat_exoskeleton_armor_torso_heavy_reinforced",
        "combat_exoskeleton_armor_arm_heavy_reinforced",
        "combat_exoskeleton_armor_leg_heavy_reinforced",
        "combat_exoskeleton_armor_head_medium_reinforced",
        "combat_exoskeleton_armor_torso_medium_reinforced",
        "combat_exoskeleton_armor_arm_medium_reinforced",
        "combat_exoskeleton_armor_leg_medium_reinforced",
        "combat_exoskeleton_armor_head_light_reinforced",
        "combat_exoskeleton_armor_torso_light_reinforced",
        "combat_exoskeleton_armor_arm_light_reinforced",
        "combat_exoskeleton_armor_leg_light_reinforced",
    })
    add_group({
        id = "nested_combat_exoskeleton_armor",
        name = ccb.content.text("exoskeleton armors"),
        description = ccb.content.text("Recipes related to the production of custom exoskeleton armors."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, { "nested_combat_exoskeleton_armor_reinforcement" })
    add_group({
        id = "nested_hoodies",
        name = ccb.content.text("hoodies"),
        description = ccb.content.text("Recipes related to the production of hoodies."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 1,
    }, {
        "hoodie", "hoodie_cropped", "hoodie_cropped_cutting", "nested_hoodies_animal",
        "nested_hoodies_cropped_animal",
    })
    add_group({
        id = "nested_hoodies_animal",
        name = ccb.content.text("animal hoodies"),
        description = ccb.content.text("Recipes related to the production of animal hoodies."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "hoodie_shark", "hoodie_bear", "hoodie_cat", "hoodie_bunny", "hoodie_wolf",
        "hoodie_lizard", "hoodie_dog", "hoodie_panda", "hoodie_frog",
    })
    add_group({
        id = "nested_hoodies_cropped_animal",
        name = ccb.content.text("cropped animal hoodies"),
        description = ccb.content.text("Recipes related to the production of cropped animal hoodies."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "hoodie_cropped_shark", "hoodie_cropped_bear", "hoodie_cropped_cat",
        "hoodie_cropped_bunny", "hoodie_cropped_wolf", "hoodie_cropped_lizard",
        "hoodie_cropped_dog", "hoodie_cropped_panda", "hoodie_cropped_frog",
    })
    add_group({
        id = "nested_scrapsuit",
        name = ccb.content.text("scrap armors"),
        description = ccb.content.text("Recipes related to the production of suits of scrap armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, {
        "armor_scrapsuit", "armor_scrapsuit_assembly", "armor_xl_scrapsuit",
        "armor_xl_scrapsuit_assembly", "armor_xs_scrapsuit", "armor_xs_scrapsuit_assembly",
    })
    add_group({
        id = "nested_aprons",
        name = ccb.content.text("aprons"),
        description = ccb.content.text("Recipes related to the production of aprons."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_TORSO",
        activity_level = 1,
    }, {
        "nested_aprons_cotton", "nested_aprons_leather", "nested_aprons_synthetic",
    })
    add_group({
        id = "nested_aprons_cotton",
        name = ccb.content.text("cotton aprons"),
        description = ccb.content.text("Recipes related to the production of cotton aprons."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "apron_cotton", "apron_cotton_xl", "apron_cotton_xs", "apron_cotton_maid_apron",
        "apron_cotton_xl_maid_apron_xl", "apron_cotton_xs_maid_apron_xs",
        "nested_aprons_cotton_waist",
    })
    add_group({
        id = "nested_aprons_cotton_waist",
        name = ccb.content.text("waist cotton aprons"),
        description = ccb.content.text("Recipes related to the production of cotton waist aprons."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "waist_apron_short", "waist_apron_short_xl", "waist_apron_short_xs",
        "waist_apron_short_maid_apron", "waist_apron_short_xl_maid_apron_xl",
        "waist_apron_short_xs_maid_apron_xs", "waist_apron_long", "waist_apron_long_xl",
        "waist_apron_long_xs", "waist_apron_long_maid_apron",
        "waist_apron_long_xl_maid_apron_xl", "waist_apron_long_xs_maid_apron_xs",
    })
    add_group({
        id = "nested_aprons_leather",
        name = ccb.content.text("leather aprons"),
        description = ccb.content.text("Recipes related to the production of leather aprons."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "apron_leather" })
    add_group({
        id = "nested_aprons_synthetic",
        name = ccb.content.text("synthetic fabric aprons"),
        description = ccb.content.text("Recipes related to the production of synthetic fabric aprons."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "apron_plastic", "apron_cut_resistant" })
    add_group({
        id = "nested_farmors",
        name = ccb.content.text("fur armors"),
        description = ccb.content.text("Recipes related to the production of suits of fur armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, {
        "armor_farmor", "armor_farmor_xs", "xl_armor_farmor", "armor_faux_farmor",
        "armor_faux_farmor_xs", "xl_armor_faux_farmor",
    })
    add_group({
        id = "nested_larmors",
        name = ccb.content.text("leather armors"),
        description = ccb.content.text("Recipes related to the production of suits of leather armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, { "armor_larmor", "armor_larmor_xs", "xl_armor_larmor" })
    add_group({
        id = "nested_sheetmetalarmors",
        name = ccb.content.text("sheet metal armors"),
        description = ccb.content.text("Recipes related to the production of suits of metal sheet armor."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, {
        "armor_ch_metal_sheets", "armor_ch_metal_sheets_assembly",
        "armor_ch_metal_sheets_heavy", "armor_ch_metal_sheets_heavy_assembly",
        "armor_ch_metal_sheets_chain", "armor_ch_metal_sheets_chain_assembly",
        "armor_ch_metal_sheets_chain_heavy", "armor_ch_metal_sheets_chain_heavy_assembly",
        "armor_metal_sheets_assembly", "armor_metal_sheets_chain_assembly",
        "armor_metal_sheets_heavy_assembly", "armor_metal_sheets_chain_heavy_assembly",
    })
    add_group({
        id = "nested_wetsuits",
        name = ccb.content.text("wetsuits"),
        description = ccb.content.text("Recipes related to the production of wetsuits."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, {
        "wetsuit", "xs_wetsuit", "xl_wetsuit", "wetsuit_thick", "xs_wetsuit_thick",
        "xl_wetsuit_thick", "wetsuit_spring",
    }, { "nested_wetsuits_reinforced" })
    add_group({
        id = "nested_jumpsuits",
        name = ccb.content.text("jumpsuits"),
        description = ccb.content.text("Recipes related to the production of jumpsuits."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_SUIT",
        activity_level = 1,
    }, {
        "nested_all_survivor_jumpsuits", "jumpsuit", "jumpsuit_xs", "jumpsuit_xl",
        "jumpsuit_xl_from_jumpsuit",
    })
    add_group({
        id = "nested_nomadjumpsuits",
        name = ccb.content.text("nomad jumpsuits"),
        description = ccb.content.text("Recipes related to the production of nomad jumpsuits."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "armor_nomad", "armor_nomad_upgrade light jumpsuit", "armor_nomad_light",
        "armor_nomad_advanced",
    })
    add_group({
        id = "nested_pothelms",
        name = ccb.content.text("pot helms"),
        description = ccb.content.text("Recipes related to the production of helmets made out of pots."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 1,
    }, { "pot_helmet", "pot_helmet_xs", "pot_xlhelmet", "stockpot_helmet" })
    add_group({
        id = "nested_scraphelmets",
        name = ccb.content.text("scrap helmets"),
        description = ccb.content.text("Recipes related to the production of helmets made out of scraps."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 1,
    }, { "helmet_scrap", "helmet_scrap_xs", "xl_helmet_scrap" })
    add_group({
        id = "nested_kabutos",
        name = ccb.content.text("kabutos"),
        description = ccb.content.text("Recipes related to the production of kabuto helmets."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_HEAD",
        activity_level = 1,
    }, { "helmet_kabuto", "helmet_kabuto_xs", "xl_helmet_kabuto" })
    add_group({
        id = "nested_jewelry",
        name = ccb.content.text("jewelry"),
        description = ccb.content.text("Recipes related to the production of jewelry."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "nested_bracelets", "nested_necklaces", "nested_rings" })
    add_group({
        id = "nested_bracelets",
        name = ccb.content.text("bracelets"),
        description = ccb.content.text("Recipes related to the production of bracelets."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "gold_bracelet", "copper_bracelet", "silver_bracelet", "bead_bracelet" })
    add_group({
        id = "nested_necklaces",
        name = ccb.content.text("necklaces"),
        description = ccb.content.text("Recipes related to the production of necklaces."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, {
        "nested_bullet_necklaces", "nested_necklace_teeth", "gold_necklace", "copper_necklace",
        "silver_necklace", "bead_necklace",
    })
    add_group({
        id = "nested_necklace_teeth",
        name = ccb.content.text("teeth necklaces"),
        description = ccb.content.text("Recipes related to the production of necklaces made from teeth."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "necklace_teeth_necklace_teeth_monster" })
    add_group({
        id = "nested_rings",
        name = ccb.content.text("rings"),
        description = ccb.content.text("Recipes related to the production of rings."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "gold_ring" })
    add_group({
        id = "nested_blankets",
        name = ccb.content.text("blankets"),
        description = ccb.content.text("Recipes related to the production of blankets."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, {
        "grass_blanket", "grass_blanket_from_sheet", "blanket_blanket_makeshift",
        "electric_blanket", "down_blanket", "fur_blanket", "nested_quilts",
    })
    add_group({
        id = "nested_quilts",
        name = ccb.content.text("quilts"),
        description = ccb.content.text("Recipes related to the production of quilts."),
        category = "CC_*",
        subcategory = "CSC_*_NESTED",
        activity_level = 1,
    }, { "quilt", "quilt_patchwork" })
    add_group({
        id = "nested_sleepingbags",
        name = ccb.content.text("sleeping bags"),
        description = ccb.content.text("Recipes related to the production of sleeping bags."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "sleeping_bag_roll", "sleeping_bag_fur_roll", "sleeping_bag_improvised" })
    add_group({
        id = "nested_tails",
        name = ccb.content.text("tails"),
        description = ccb.content.text("Recipes related to the production of fake tails."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "fur_cat_tail", "faux_fur_cat_tail", "leather_cat_tail" })
    add_group({
        id = "nested_ears",
        name = ccb.content.text("ears"),
        description = ccb.content.text("Recipes related to the production of fake ears."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "fur_cat_ears", "faux_fur_cat_ears", "leather_cat_ears" })
    add_group({
        id = "nested_collars",
        name = ccb.content.text("collars"),
        description = ccb.content.text("Recipes related to the production of collars."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "fur_collar", "faux_fur_collar", "leather_collar" })
    add_group({
        id = "nested_beltloops",
        name = ccb.content.text("belt loops"),
        description = ccb.content.text("Recipes related to the production of belt loops."),
        category = "CC_ARMOR",
        subcategory = "CSC_ARMOR_OTHER",
        activity_level = 1,
    }, { "belt_loop_small", "belt_loop_medium", "belt_loop_large" })
end
