local ccb = require("ccb")

ccb.content.define_vehicle_part {
    id = "windshield_5",
    copy_from = "windshield",
    name = ccb.content.text("narrow windshield"),
    looks_like = "windshield",
    sub_size = { 2, 5 },
    requirements = {
        repair = {
            skills = { { "mechanics", 1 } },
            duration = "15 m",
            using_requirements = { { "glue_strong", 8 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "windshield_7",
    copy_from = "windshield_5",
    name = ccb.content.text("wide windshield"),
    looks_like = "windshield",
    sub_size = { 2, 7 },
}

ccb.content.define_vehicle_part {
    id = "reinforced_windshield_5",
    copy_from = "reinforced_windshield",
    name = ccb.content.text("narrow reinforced windshield"),
    looks_like = "reinforced_windshield",
    sub_size = { 2, 5 },
    requirements = {
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "20 m",
            using_requirements = { { "glue_strong", 8 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "reinforced_windshield_7",
    copy_from = "reinforced_windshield_5",
    name = ccb.content.text("wide reinforced windshield"),
    looks_like = "reinforced_windshield",
    sub_size = { 2, 7 },
}

ccb.content.define_vehicle_part {
    id = "door_trunk_5",
    copy_from = "door_trunk",
    name = ccb.content.text("narrow trunk door"),
    looks_like = "door_trunk",
    sub_size = { 3, 5 },
}

ccb.content.define_vehicle_part {
    id = "door_trunk_7",
    copy_from = "door_trunk",
    name = ccb.content.text("wide trunk door"),
    looks_like = "door_trunk",
    sub_size = { 3, 7 },
}

ccb.content.define_vehicle_part {
    id = "hddoor_trunk_5",
    copy_from = "hddoor_trunk",
    name = ccb.content.text("narrow heavy-duty trunk door"),
    looks_like = "hddoor_trunk",
    sub_size = { 3, 5 },
}

ccb.content.define_vehicle_part {
    id = "hddoor_trunk_7",
    copy_from = "hddoor_trunk",
    name = ccb.content.text("wide heavy-duty trunk door"),
    looks_like = "hddoor_trunk",
    sub_size = { 3, 7 },
}

ccb.content.define_vehicle_part {
    id = "hatchback_trunk_5",
    copy_from = "hatchback_trunk",
    name = ccb.content.text("narrow hatchback trunk"),
    looks_like = "hatchback_trunk",
    sub_size = { 4, 5 },
    requirements = {
        repair = {
            skills = { { "mechanics", 2 } },
            duration = "20 m",
            using_requirements = { { "repair_welding_lc_steel", 1 }, { "glue_strong", 8 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "hatchback_trunk_7",
    copy_from = "hatchback_trunk_5",
    name = ccb.content.text("wide hatchback trunk"),
    looks_like = "hatchback_trunk",
    sub_size = { 4, 7 },
}

ccb.content.define_vehicle_part {
    id = "door_shutter_5",
    copy_from = "door_shutter",
    name = ccb.content.text("narrow shutter door"),
    looks_like = "door_shutter",
    sub_size = { 2, 5 },
}

ccb.content.define_vehicle_part {
    id = "door_shutter_7",
    copy_from = "door_shutter",
    name = ccb.content.text("wide shutter door"),
    looks_like = "door_shutter",
    sub_size = { 2, 7 },
}

ccb.content.define_vehicle_part {
    id = "door_trunk_glass_5",
    copy_from = "door_trunk_glass",
    name = ccb.content.text("narrow glazed tailgate"),
    looks_like = "door_trunk_glass",
    sub_size = { 3, 5 },
    requirements = {
        repair = {
            skills = { { "mechanics", 3 } },
            duration = "20 m",
            using_requirements = { { "repair_welding_lc_steel", 2 }, { "glue_strong", 8 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "door_trunk_glass_7",
    copy_from = "door_trunk_glass_5",
    name = ccb.content.text("wide glazed tailgate"),
    looks_like = "door_trunk_glass",
    sub_size = { 3, 7 },
}

ccb.content.define_vehicle_part {
    id = "hddoor_trunk_glass_5",
    copy_from = "hddoor_trunk_glass",
    name = ccb.content.text("narrow heavy-duty glazed tailgate"),
    looks_like = "hddoor_trunk_glass",
    sub_size = { 3, 5 },
    requirements = {
        repair = {
            skills = { { "mechanics", 3 } },
            duration = "20 m",
            using_requirements = { { "repair_welding_lc_steel", 4 }, { "glue_strong", 8 } },
        },
    },
}

ccb.content.define_vehicle_part {
    id = "hddoor_trunk_glass_7",
    copy_from = "hddoor_trunk_glass_5",
    name = ccb.content.text("wide heavy-duty glazed tailgate"),
    looks_like = "hddoor_trunk_glass",
    sub_size = { 3, 7 },
}
