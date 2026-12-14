return {
    -- Prevents having to open condoms before crafts
    {
        id = "any_condom",
        calls = {
            { "component_any", {
                { id = "condom", count = 1 },
                { id = "condom_sealed", count = 1 },
            } },
        },
    },
    -- All steel wires
    {
        id = "any_wire",
        calls = {
            { "component_any", {
                { id = "lc_wire", count = 1 },
                { id = "mc_wire", count = 1 },
                { id = "hc_wire", count = 1 },
                { id = "ch_wire", count = 1 },
                { id = "qt_wire", count = 1 },
            } },
        },
    },
    -- when it doesn't matter if it's a steel, plastic, aluminum pipe or whatever
    {
        id = "any_pipe",
        calls = {
            { "component_any", {
                { id = "pipe", count = 1 },
                { id = "pipe_cpvc", count = 1 },
                { id = "cu_pipe", count = 1 },
            } },
        },
    },
    -- requirements/melee.json
    -- Any objects you could use as improvised melee weapons.
    {
        id = "improvised_melee_weapons",
        calls = {
            { "tool_any", {
                { id = "stick", count = 1 },
                { id = "stick_long", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
                { id = "bamboo_stalk", count = 1 },
                { id = "2x4", count = 1 },
                { id = "pipe", count = 1 },
            } },
        },
    },
    -- Any basic shivs not explicitly designed for combat, or low-quality things.
    {
        id = "basic_shivs",
        calls = {
            { "tool_any", {
                { id = "glass_shiv", count = 1 },
                { id = "sharp_toothbrush", count = 1 },
                { id = "bone_knife", count = 1 },
                { id = "knuckle_katar", count = 1 },
                { id = "knife_small", count = 1 },
                { id = "knife_large", count = 1 },
                { id = "screwdriver", count = 1 },
                { id = "scissors_child", count = 1 },
                { id = "scissors_medical", count = 1 },
                { id = "scissors", count = 1 },
            } },
        },
    },
    -- Any real, small weapons that can be concealed and stab someone at close range, like pocket knives.
    {
        id = "real_shivs",
        calls = {
            { "tool_any", {
                { id = "switchblade", count = 1 },
                { id = "knife_swissarmy", count = 1 },
                { id = "punch_dagger", count = 1 },
                { id = "knuckle_katar", count = 1 },
            } },
        },
    },
    -- Any claw-like weapons that are real and good quality.  Excludes makeshift stuff.
    {
        id = "real_claws",
        calls = {
            { "tool_any", {
                { id = "bagh_nakha", count = 1 },
                { id = "bio_claws_weapon", count = 1 },
            } },
        },
    },
    -- Any basic thing that you can use to hook stuff in a fight.
    {
        id = "basic_hooks",
        calls = {
            { "tool_any", {
                { id = "makeshift_scythe_war", count = 1 },
                { id = "makeshift_halberd", count = 1 },
                { id = "makeshift_glaive", count = 1 },
                { id = "makeshift_scythe_war", count = 1 },
                { id = "battleaxe_fake", count = 1 },
                { id = "battleaxe_inferior", count = 1 },
                { id = "ax_sheets_welded", count = 1 },
                { id = "ax_sheets_bolted", count = 1 },
                { id = "hockey_stick", count = 1 },
                { id = "lucern_hammerfake", count = 1 },
                { id = "homemade_polehammer", count = 1 },
                { id = "homemade_polehammer_makeshift", count = 1 },
            } },
        },
    },
    -- Any quality weapon designed to hook your opponents and their gear in a fight.  Reserved for the good stuff.
    {
        id = "real_hooks",
        calls = {
            { "tool_any", {
                { id = "scythe_war", count = 1 },
                { id = "poleaxe", count = 1 },
                { id = "ji", count = 1 },
                { id = "halberd", count = 1 },
                { id = "glaive", count = 1 },
                { id = "battleaxe", count = 1 },
                { id = "lucern_hammer", count = 1 },
                { id = "warhammer", count = 1 },
                { id = "lc_warhammer", count = 1 },
                { id = "hc_warhammer", count = 1 },
                { id = "ch_warhammer", count = 1 },
                { id = "qt_warhammer", count = 1 },
                { id = "lc_battleaxe", count = 1 },
                { id = "mc_battleaxe", count = 1 },
                { id = "hc_battleaxe", count = 1 },
                { id = "ch_battleaxe", count = 1 },
                { id = "qt_battleaxe", count = 1 },
            } },
        },
    },
    -- Any small close-range stabbing weapons.  Not explicitly designed for combat.
    {
        id = "basic_knives",
        calls = {
            { "tool_any", {
                { id = "knife_hunting", count = 1 },
                { id = "makeshift_knife", count = 1 },
                { id = "bone_knife", count = 1 },
                { id = "primitive_knife", count = 1 },
                { id = "kris_fake", count = 1 },
                { id = "tanto_fake", count = 1 },
                { id = "tanto_inferior", count = 1 },
                { id = "kirpan_cheap", count = 1 },
                { id = "enfield_bayonet", count = 1 },
                { id = "knife_huge", count = 1 },
                { id = "knife_large", count = 1 },
                { id = "knife_cleaver", count = 1 },
            } },
        },
    },
    -- Any real, small weapons meant to stab someone at close range; larger shivs basically.
    {
        id = "real_knives",
        calls = {
            { "tool_any", {
                { id = "knife_combat_marine", count = 1 },
                { id = "knife_combat_army", count = 1 },
                { id = "knife_combat", count = 1 },
                { id = "knife_KABAR", count = 1 },
                { id = "knife_rambo", count = 1 },
                { id = "lc_knife_rambo", count = 1 },
                { id = "knife_rambo", count = 1 },
                { id = "hc_knife_rambo", count = 1 },
                { id = "ch_knife_rambo", count = 1 },
                { id = "qt_knife_rambo", count = 1 },
                { id = "knife_rm42", count = 1 },
                { id = "knife_folding", count = 1 },
                { id = "knife_trench", count = 1 },
                { id = "lc_knife_trench", count = 1 },
                { id = "knife_trench", count = 1 },
                { id = "hc_knife_trench", count = 1 },
                { id = "ch_knife_trench", count = 1 },
                { id = "qt_knife_trench", count = 1 },
                { id = "knife_baselard", count = 1 },
                { id = "kris", count = 1 },
                { id = "kukri", count = 1 },
                { id = "lc_kukri", count = 1 },
                { id = "ch_kukri", count = 1 },
                { id = "hc_kukri", count = 1 },
                { id = "qt_kukri", count = 1 },
                { id = "tanto", count = 1 },
                { id = "karambit", count = 1 },
                { id = "kirpan", count = 1 },
                { id = "butterfly_swords", count = 1 },
            } },
        },
    },
    -- Any weapon that you could thrust with and stab someone.
    {
        id = "basic_thrusting_swords",
        calls = {
            { "tool_any", {
                { id = "sword_metal_fencing", count = 1 },
                { id = "estoc_fake", count = 1 },
                { id = "estoc_inferior", count = 1 },
                { id = "fencing_foil", count = 1 },
                { id = "fencing_foil_sharpened", count = 1 },
                { id = "shock_foil", count = 1 },
                { id = "fencing_epee", count = 1 },
                { id = "fencing_epee_sharpened", count = 1 },
                { id = "shock_epee", count = 1 },
                { id = "fencing_sabre", count = 1 },
                { id = "fencing_sabre_sharpened", count = 1 },
                { id = "shock_sabre", count = 1 },
                { id = "rapier_fake", count = 1 },
                { id = "broadsword_fake", count = 1 },
                { id = "broadsword_inferior", count = 1 },
                { id = "sharpened_pipe", count = 1 },
            } },
        },
    },
    -- Any real, quality weapon designed to be used in a thrusting fashion.  Needs to be a sword, not a spear.  This includes fencing weaponry.
    {
        id = "real_thrusting_swords",
        calls = {
            { "tool_any", {
                { id = "estoc", count = 1 },
                { id = "lc_estoc", count = 1 },
                { id = "mc_estoc", count = 1 },
                { id = "ch_estoc", count = 1 },
                { id = "hc_estoc", count = 1 },
                { id = "qt_estoc", count = 1 },
                { id = "sword_cane", count = 1 },
                { id = "rapier", count = 1 },
                { id = "lc_rapier", count = 1 },
                { id = "hc_rapier", count = 1 },
                { id = "ch_rapier", count = 1 },
                { id = "qt_rapier", count = 1 },
                { id = "lc_talwar", count = 1 },
                { id = "mc_talwar", count = 1 },
                { id = "hc_talwar", count = 1 },
                { id = "ch_talwar", count = 1 },
                { id = "qt_talwar", count = 1 },
                { id = "cavalry_sabre", count = 1 },
                { id = "lc_cavalry_sabre", count = 1 },
                { id = "mc_cavalry_sabre", count = 1 },
                { id = "hc_cavalry_sabre", count = 1 },
                { id = "ch_cavalry_sabre", count = 1 },
                { id = "qt_cavalry_sabre", count = 1 },
                { id = "jian", count = 1 },
                { id = "lc_jian", count = 1 },
                { id = "mc_jian", count = 1 },
                { id = "hc_jian", count = 1 },
                { id = "ch_jian", count = 1 },
                { id = "qt_jian", count = 1 },
                { id = "broadsword", count = 1 },
                { id = "lc_broadsword", count = 1 },
                { id = "ch_broadsword", count = 1 },
                { id = "hc_broadsword", count = 1 },
                { id = "qt_broadsword", count = 1 },
            } },
        },
    },
    -- Any basic thing you could use as a short sword, excludes high-quality things.
    {
        id = "basic_short_swords",
        calls = {
            { "tool_any", {
                { id = "makeshift_machete", count = 1 },
                { id = "machete_gimmick", count = 1 },
                { id = "machete", count = 1 },
            } },
        },
    },
    -- Any real, edged short swords you could practice with, like broadswords.  I reckon that anything with a straight, sharp point to it that primarily swings side-to-side can qualify.
    {
        id = "real_short_swords",
        calls = {
            { "tool_any", {
                { id = "khopesh", count = 1 },
                { id = "sword_xiphos", count = 1 },
                { id = "sword_bronze", count = 1 },
                { id = "sword_bayonet", count = 1 },
                { id = "butterfly_swords", count = 1 },
                { id = "arisaka_bayonet", count = 1 },
                { id = "survivor_machete_qt", count = 1 },
            } },
        },
    },
    -- Any basic thing that can be used like a medium sword.
    {
        id = "basic_medium_swords",
        calls = {
            { "tool_any", {
                { id = "cavalry_sabre_fake", count = 1 },
                { id = "jian_fake", count = 1 },
                { id = "jian_inferior", count = 1 },
                { id = "scimitar_fake", count = 1 },
                { id = "scimitar_inferior", count = 1 },
                { id = "arming_sword_fake", count = 1 },
                { id = "arming_sword_inferior", count = 1 },
                { id = "wakizashi_inferior", count = 1 },
                { id = "wakizashi_fake", count = 1 },
                { id = "broadsword_inferior", count = 1 },
                { id = "broadsword_fake", count = 1 },
                { id = "cutlass_fake", count = 1 },
                { id = "cutlass_inferior", count = 1 },
                { id = "sword_wood", count = 1 },
                { id = "sword_nail", count = 1 },
                { id = "sword_crude", count = 1 },
                { id = "sword_sheets_welded", count = 1 },
                { id = "sword_metal", count = 1 },
            } },
        },
    },
    -- Any real, edged medium swords you could practice with, like cavalry sabres.  This is any sword that is bigger than a short sword, but shorter than a long sword.
    {
        id = "real_medium_swords",
        calls = {
            { "tool_any", {
                { id = "broadsword", count = 1 },
                { id = "lc_broadsword", count = 1 },
                { id = "ch_broadsword", count = 1 },
                { id = "hc_broadsword", count = 1 },
                { id = "qt_broadsword", count = 1 },
                { id = "cavalry_sabre", count = 1 },
                { id = "lc_cavalry_sabre", count = 1 },
                { id = "mc_cavalry_sabre", count = 1 },
                { id = "hc_cavalry_sabre", count = 1 },
                { id = "ch_cavalry_sabre", count = 1 },
                { id = "qt_cavalry_sabre", count = 1 },
                { id = "jian", count = 1 },
                { id = "lc_jian", count = 1 },
                { id = "mc_jian", count = 1 },
                { id = "hc_jian", count = 1 },
                { id = "ch_jian", count = 1 },
                { id = "qt_jian", count = 1 },
                { id = "scimitar", count = 1 },
                { id = "lc_scimitar", count = 1 },
                { id = "mc_scimitar", count = 1 },
                { id = "hc_scimitar", count = 1 },
                { id = "ch_scimitar", count = 1 },
                { id = "qt_scimitar", count = 1 },
                { id = "arming_sword", count = 1 },
                { id = "lc_arming_sword", count = 1 },
                { id = "mc_arming_sword", count = 1 },
                { id = "hc_arming_sword", count = 1 },
                { id = "ch_arming_sword", count = 1 },
                { id = "qt_arming_sword", count = 1 },
                { id = "dao", count = 1 },
                { id = "wakizashi", count = 1 },
                { id = "lc_wakizashi", count = 1 },
                { id = "mc_wakizashi", count = 1 },
                { id = "hc_wakizashi", count = 1 },
                { id = "ch_wakizashi", count = 1 },
                { id = "qt_wakizashi", count = 1 },
                { id = "sword_cane", count = 1 },
                { id = "cutlass", count = 1 },
                { id = "lc_cutlass", count = 1 },
                { id = "mc_cutlass", count = 1 },
                { id = "hc_cutlass", count = 1 },
                { id = "ch_cutlass", count = 1 },
                { id = "qt_cutlass", count = 1 },
                { id = "falx", count = 1 },
                { id = "lc_falx", count = 1 },
                { id = "mc_falx", count = 1 },
                { id = "hc_falx", count = 1 },
                { id = "ch_falx", count = 1 },
                { id = "qt_falx", count = 1 },
                { id = "lc_talwar", count = 1 },
                { id = "mc_talwar", count = 1 },
                { id = "hc_talwar", count = 1 },
                { id = "ch_talwar", count = 1 },
                { id = "qt_talwar", count = 1 },
                { id = "lc_kilij", count = 1 },
                { id = "mc_kilij", count = 1 },
                { id = "hc_kilij", count = 1 },
                { id = "ch_kilij", count = 1 },
                { id = "qt_kilij", count = 1 },
            } },
        },
    },
    -- Basic things you could use as a long sword.  Excludes real stuff, this is makeshift and low-grade bits.
    {
        id = "basic_long_swords",
        calls = {
            { "tool_any", {
                { id = "sword_wood", count = 1 },
                { id = "bokken", count = 1 },
                { id = "bokken_fake", count = 1 },
                { id = "bokken_inferior", count = 1 },
                { id = "sword_nail", count = 1 },
                { id = "sword_crude", count = 1 },
                { id = "sword_sheets_welded", count = 1 },
                { id = "sword_metal", count = 1 },
                { id = "longsword_inferior", count = 1 },
                { id = "longsword_fake", count = 1 },
                { id = "katana_inferior", count = 1 },
                { id = "katana_fake", count = 1 },
            } },
        },
    },
    -- Any real, edged long swords you could practice with, like katanas, longswords, etc.  I reckon that anything with a straight, sharp point to it that primarily swings side-to-side can qualify.
    {
        id = "real_long_swords",
        calls = {
            { "tool_any", {
                { id = "katana", count = 1 },
                { id = "lc_katana", count = 1 },
                { id = "mc_katana", count = 1 },
                { id = "hc_katana", count = 1 },
                { id = "ch_katana", count = 1 },
                { id = "qt_katana", count = 1 },
                { id = "longsword", count = 1 },
                { id = "lc_longsword", count = 1 },
                { id = "mc_longsword", count = 1 },
                { id = "hc_longsword", count = 1 },
                { id = "ch_longsword", count = 1 },
                { id = "qt_longsword", count = 1 },
                { id = "nodachi", count = 1 },
                { id = "jade_nagamaki", count = 1 },
            } },
        },
    },
    -- Basic or makeshift weapons that can be used like a greatsword.  Excludes real or good things.
    {
        id = "basic_great_swords",
        calls = {
            { "tool_any", {
                { id = "sword_wood_large", count = 1 },
                { id = "sword_crude_large", count = 1 },
                { id = "sword_sheets_welded_large", count = 1 },
                { id = "sword_metal_large", count = 1 },
                { id = "zweihander_inferior", count = 1 },
                { id = "zweihander_fake", count = 1 },
                { id = "nodachi_inferior", count = 1 },
                { id = "nodachi_fake", count = 1 },
            } },
        },
    },
    -- Any real, edged, big swords you could practice with, like zweihanders, greatswords, or the Dragonslayer, etc.  I reckon that anything with a straight, sharp point to it that primarily swings side-to-side, and is large enough to require a normal human to use two hands can qualify.
    {
        id = "real_great_swords",
        calls = {
            { "tool_any", {
                { id = "zweihander", count = 1 },
                { id = "lc_zweihander", count = 1 },
                { id = "mc_zweihander", count = 1 },
                { id = "hc_zweihander", count = 1 },
                { id = "ch_zweihander", count = 1 },
                { id = "qt_zweihander", count = 1 },
                { id = "nodachi", count = 1 },
                { id = "lc_nodachi", count = 1 },
                { id = "mc_nodachi", count = 1 },
                { id = "hc_nodachi", count = 1 },
                { id = "ch_nodachi", count = 1 },
                { id = "qt_nodachi", count = 1 },
                { id = "kriegsmesser", count = 1 },
                { id = "lc_kriegsmesser", count = 1 },
                { id = "mc_kriegsmesser", count = 1 },
                { id = "hc_kriegsmesser", count = 1 },
                { id = "ch_kriegsmesser", count = 1 },
                { id = "qt_kriegsmesser", count = 1 },
            } },
        },
    },
    -- Any given thing you can use like an axe, basic stuff.
    {
        id = "basic_axes",
        calls = {
            { "tool_any", {
                { id = "ax_sheets_welded", count = 1 },
                { id = "ax_sheets_bolted", count = 1 },
                { id = "primitive_axe", count = 1 },
            } },
        },
    },
    -- Any real, cutting weapons that can be used like an axe; large, heavy head with two sharp sides on a pole.
    {
        id = "real_axes",
        calls = {
            { "tool_any", {
                { id = "hatchet", count = 1 },
                { id = "copper_ax", count = 1 },
                { id = "iceaxe", count = 1 },
                { id = "crash_axe", count = 1 },
                { id = "brush_axe", count = 1 },
                { id = "bronze_brush_axe", count = 1 },
            } },
        },
    },
    -- A one-handed weapon with an axe head.
    {
        id = "handaxes_axes",
        calls = {
            { "tool_any", {
                { id = "copper_ax", count = 1 },
                { id = "throwing_axe", count = 1 },
                { id = "iceaxe", count = 1 },
                { id = "hatchet", count = 1 },
                { id = "crash_axe", count = 1 },
                { id = "primitive_axe", count = 1 },
            } },
        },
    },
    -- Any real, cutting weapons that can be used like an axe; large, heavy head with two sharp sides on a pole.
    {
        id = "real_great_axes",
        calls = {
            { "tool_any", {
                { id = "fire_ax", count = 1 },
                { id = "battleaxe", count = 1 },
                { id = "lc_battleaxe", count = 1 },
                { id = "mc_battleaxe", count = 1 },
                { id = "hc_battleaxe", count = 1 },
                { id = "ch_battleaxe", count = 1 },
                { id = "qt_battleaxe", count = 1 },
                { id = "ax", count = 1 },
            } },
        },
    },
    -- Any basic, easy-to-use bashing weapons.  Like police batons, sticks, or baseball bats.
    {
        id = "basic_batons",
        calls = {
            { "tool_any", {
                { id = "cudgel", count = 1 },
                { id = "bat", count = 1 },
                { id = "bat_metal", count = 1 },
                { id = "bat_nerf", count = 1 },
                { id = "baton-extended", count = 1 },
                { id = "PR24-extended", count = 1 },
                { id = "bowling_pin", count = 1 },
                { id = "cane", count = 1 },
                { id = "hollow_cane", count = 1 },
                { id = "makeshift_cane", count = 1 },
                { id = "club_wooden", count = 1 },
                { id = "glass_macuahuitl", count = 1 },
                { id = "club_wooden", count = 1 },
                { id = "makeshift_sap", count = 1 },
                { id = "shillelagh_fake", count = 1 },
                { id = "pipe", count = 1 },
                { id = "stick", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
                { id = "bamboo_stalk", count = 1 },
            } },
        },
    },
    -- Any one-handed weapon designed primarily to bash or smash things.  Reserved for quality items.
    {
        id = "real_batons",
        calls = {
            { "tool_any", {
                { id = "blackjack", count = 1 },
                { id = "bwirebat", count = 1 },
                { id = "shillelagh", count = 1 },
                { id = "shillelagh_weighted", count = 1 },
                { id = "shocktonfa_off", count = 1 },
                { id = "tonfa", count = 1 },
                { id = "tonfa_wood", count = 1 },
            } },
        },
    },
    -- Any basic thing that can be used as a flail.
    { id = "basic_flails", calls = { { "tool", "2h_flail_wood", 1 } } },
    -- Any real heavy-ended bashing weapons that feature a long pole with an independently-swinging baton.
    { id = "real_flails", calls = { { "tool", "2h_flail_steel", 1 } } },
    -- Any basic thing that works like a great hammer; unga bunga.
    {
        id = "basic_great_hammers",
        calls = {
            { "tool_any", {
                { id = "club_wooden_large", count = 1 },
                { id = "glass_macuahuitl", count = 1 },
                { id = "aztec_sword_stone", count = 1 },
                { id = "aztec_sword_scrap", count = 1 },
                { id = "hammer_sledge", count = 1 },
                { id = "hammer_sledge_short", count = 1 },
                { id = "hammer_sledge_heavy", count = 1 },
                { id = "hammer_sledge_engineer", count = 1 },
                { id = "lucern_hammerfake", count = 1 },
                { id = "mace_pipe_large", count = 1 },
            } },
        },
    },
    -- Any real great hammers.  It's got to have a big blunt end on a long pole, directly attached to it.
    {
        id = "real_great_hammers",
        calls = {
            { "tool_any", {
                { id = "warhammer", count = 1 },
                { id = "lc_warhammer", count = 1 },
                { id = "hc_warhammer", count = 1 },
                { id = "ch_warhammer", count = 1 },
                { id = "qt_warhammer", count = 1 },
                { id = "lucern_hammer", count = 1 },
                { id = "2h_club_kanabo_studded", count = 1 },
                { id = "2h_club_kanabo_spiked", count = 1 },
                { id = "lc_aztec_sword", count = 1 },
                { id = "mc_aztec_sword", count = 1 },
                { id = "hc_aztec_sword", count = 1 },
                { id = "ch_aztec_sword", count = 1 },
                { id = "qt_aztec_sword", count = 1 },
            } },
        },
    },
    -- Any basic thing you can use as a mace.
    {
        id = "basic_maces",
        calls = {
            { "tool_any", {
                { id = "mace_inferior", count = 1 },
                { id = "mace_fake", count = 1 },
                { id = "mace_trench", count = 1 },
                { id = "mace_pipe", count = 1 },
                { id = "mace_simple", count = 1 },
                { id = "morningstar_fake", count = 1 },
                { id = "morningstar_inferior", count = 1 },
                { id = "club_wooden", count = 1 },
                { id = "nailbat", count = 1 },
                { id = "nailboard", count = 1 },
                { id = "bwirebat", count = 1 },
                { id = "nutboltbat", count = 1 },
                { id = "bat", count = 1 },
                { id = "bat_metal", count = 1 },
                { id = "bat_nerf", count = 1 },
            } },
        },
    },
    -- Any real, top-heavy bashing weapons with a pointy ball at the end that doesn't independently swing (those are flails).
    {
        id = "real_maces",
        calls = {
            { "tool_any", {
                { id = "mace", count = 1 },
                { id = "lc_mace", count = 1 },
                { id = "mace", count = 1 },
                { id = "hc_mace", count = 1 },
                { id = "ch_mace", count = 1 },
                { id = "qt_mace", count = 1 },
                { id = "mace_bronze", count = 1 },
                { id = "morningstar", count = 1 },
            } },
        },
    },
    -- Any basic thing you can use like a quarterstaff.
    {
        id = "basic_quarterstaves",
        calls = {
            { "tool_any", {
                { id = "staff_pipe", count = 1 },
                { id = "pool_cue", count = 1 },
                { id = "mop", count = 1 },
            } },
        },
    },
    -- Any real, pole-like weapons designed for bashing and smashing.  Reserved for quality items.
    {
        id = "real_quarterstaves",
        calls = {
            { "tool_any", {
                { id = "i_staff", count = 1 },
                { id = "lc_steel_staff", count = 1 },
                { id = "mc_steel_staff", count = 1 },
                { id = "hc_steel_staff", count = 1 },
                { id = "ch_steel_staff", count = 1 },
                { id = "qt_steel_staff", count = 1 },
                { id = "q_staff", count = 1 },
                { id = "bo", count = 1 },
                { id = "shock_staff", count = 1 },
            } },
        },
    },
    -- Any basic weapon you can use as a cutting polearm.
    {
        id = "basic_polearms",
        calls = {
            { "tool_any", {
                { id = "aztec_spear_scrap", count = 1 },
                { id = "aztec_spear_glass", count = 1 },
                { id = "aztec_spear_stone", count = 1 },
                { id = "makeshift_halberd", count = 1 },
                { id = "halberd_fake", count = 1 },
                { id = "makeshift_glaive", count = 1 },
                { id = "naginata_fake", count = 1 },
                { id = "naginata_inferior", count = 1 },
                { id = "makeshift_scythe_war", count = 1 },
                { id = "hockey_stick", count = 1 },
                { id = "lucern_hammerfake", count = 1 },
                { id = "homemade_polehammer", count = 1 },
                { id = "homemade_polehammer_makeshift", count = 1 },
            } },
        },
    },
    -- Any real, top-heavy cutting weapons with a long pole and a blade on the end, designed to swing side-to-side.  Think like a sword with a really long handle.
    {
        id = "real_polearms",
        calls = {
            { "tool_any", {
                { id = "lc_aztec_spear", count = 1 },
                { id = "mc_aztec_spear", count = 1 },
                { id = "hc_aztec_spear", count = 1 },
                { id = "ch_aztec_spear", count = 1 },
                { id = "qt_aztec_spear", count = 1 },
                { id = "glaive", count = 1 },
                { id = "halberd", count = 1 },
                { id = "lajatang", count = 1 },
                { id = "naginata", count = 1 },
                { id = "scythe_war", count = 1 },
                { id = "poleaxe", count = 1 },
                { id = "lucern_hammer", count = 1 },
                { id = "ji", count = 1 },
            } },
        },
    },
    -- Any given item that can be used as a spear.  Reserved for crappier things.
    {
        id = "basic_spears",
        calls = {
            { "tool_any", {
                { id = "pitchfork", count = 1 },
                { id = "pointy_stick_long", count = 1 },
                { id = "spear_wood", count = 1 },
                { id = "spear_wood_simple", count = 1 },
                { id = "spear_shaft_sharpened", count = 1 },
                { id = "spear_spike", count = 1 },
                { id = "spear_knife", count = 1 },
                { id = "spear_knife_superior", count = 1 },
                { id = "spear_homemade_halfpike", count = 1 },
                { id = "spear_steel_crude", count = 1 },
                { id = "simple_spear_pipe", count = 1 },
                { id = "spear_rebar", count = 1 },
                { id = "pike_wood", count = 1 },
                { id = "pike_fake", count = 1 },
                { id = "pike_inferior", count = 1 },
                { id = "spear_stone", count = 1 },
                { id = "spear_stone_simple", count = 1 },
            } },
        },
    },
    -- Any weapon that features a long pole with a pointed tip at the end.  Reserved for quality weapons.
    {
        id = "real_spears",
        calls = {
            { "tool_any", {
                { id = "spear_knife_proper", count = 1 },
                { id = "spear_steel", count = 1 },
                { id = "spear_copper", count = 1 },
                { id = "spear_pipe", count = 1 },
                { id = "qiang", count = 1 },
                { id = "javelin", count = 1 },
                { id = "javelin_iron", count = 1 },
                { id = "pike_copper", count = 1 },
                { id = "pike", count = 1 },
                { id = "spear_dory", count = 1 },
                { id = "spear_bronze", count = 1 },
                { id = "ji", count = 1 },
            } },
        },
    },
    -- Any weapon that features a handle and flexible lash.
    {
        id = "whips",
        calls = {
            { "tool_any", {
                { id = "dressage_whip", count = 1 },
                { id = "bullwhip", count = 1 },
                { id = "bullwhip_razor", count = 1 },
            } },
        },
    },
    -- requirements/multi_activity.json
    { id = "multi_butcher", calls = { { "quality", "BUTCHER", 1, 1 } } },
    {
        id = "multi_butcher_big",
        calls = { { "quality", "BUTCHER", 1, 1 }, { "quality", "SAW_W", 1, 1 }, { "quality", "SAW_M", 1, 1 } },
    },
    { id = "multi_farm_tilling", calls = { { "quality", "DIG", 1, 1 } } },
    { id = "multi_farm_cut_harvesting", calls = { { "quality", "GRASS_CUT", 1, 1 } } },
    { id = "multi_chopping_trees", calls = { { "quality", "AXE", 1, 1 } } },
    { id = "multi_chopping_planks", calls = { { "quality", "AXE", 1, 1 } } },
    { id = "multi_fishing", calls = { { "quality", "FISHING_ROD", 1, 1 } } },
    -- requirements/ranged.json
    -- Any crossbow for use in practice.
    {
        id = "crossbows",
        calls = {
            { "tool_any", {
                { id = "bullet_crossbow", count = 1 },
                { id = "crossbow", count = 1 },
                { id = "compositecrossbow", count = 1 },
                { id = "compcrossbow", count = 1 },
                { id = "huge_crossbow", count = 1 },
            } },
        },
    },
    -- requirements/skyfarer.json
    -- For items that can be repaired with nails, glue, or tape.
    {
        id = "nail_any_adhesive",
        calls = {
            { "component_any", {
                { id = "nail", count = 1 },
                { id = "adhesive", count = 1, requirement = true },
            } },
        },
    },
    -- Materials for use when forging atypically small items from steel
    {
        id = "steel_tiny",
        calls = {
            { "component_any", {
                { id = "steel_chunk", count = 1 },
                { id = "scrap", count = 5 },
            } },
        },
    },
    -- Planks or sticks used in recipes, roughly 1:1 basis by weight.
    {
        id = "wood_structural_small",
        calls = {
            { "component_any", {
                { id = "2x4", count = 1 },
                { id = "stick", count = 1 },
            } },
        },
    },
    -- Materials used for repairing small wooden vehicleparts, that don't warrant use of wood_structural_small
    { id = "vehicle_repair_small_wood", calls = { { "component", "splinter", 1 } } },
    -- Planks, sticks, and long sticks used in recipes, roughly 1:1 by weight.
    {
        id = "wood_structural",
        calls = {
            { "component_any", {
                { id = "stick_long", count = 1 },
                { id = "bamboo_stalk_dry", count = 1 },
                { id = "wood_structural_small", count = 2, requirement = true },
            } },
        },
    },
    -- Materials used for joining (typically non-metallic) parts, excluding tape.
    {
        id = "adhesive_proper",
        calls = {
            { "component_any", {
                { id = "glue_strong", count = 1 },
                { id = "glue_weak", count = 15 },
            } },
        },
    },
    -- Materials that connect part together tightly, nails and glue.
    {
        id = "nail_glue",
        calls = {
            { "component_any", {
                { id = "nail", count = 1 },
                { id = "adhesive_proper", count = 1, requirement = true },
            } },
        },
    },
    -- For where proper leather or fur are used.
    {
        id = "fabric_hides_proper",
        calls = {
            { "component_any", {
                { id = "leather", count = 1 },
                { id = "fur", count = 1 },
            } },
        },
    },
    -- Forging resources and tools needed for mid-level blacksmithing.
    {
        id = "blacksmithing_intermediate",
        calls = {
            { "tool_any", {
                { id = "forge", charges = 20 },
                { id = "oxy_torch", charges = 20 },
            } },
            { "quality", "ANVIL", 2, 1 },
            { "quality", "HAMMER", 3, 1 },
            { "quality", "CHISEL", 3, 1 },
        },
    },
    -- requirements/tailoring.json
    -- Shaping and attaching a biosillicified chitin plate to something, per 112 g of biosillicified chitin.  Time needed is 10 minutes per unit.  In the future when we have some bases, we should also add the requirement for a weak base to neutralize the chitin before crafting with it.
    {
        id = "armor_acidchitin",
        calls = {
            { "component", "acidchitin_piece", 1 },
            { "component", "filament", 1, true },
            { "quality", "CUT", 2, 1 },
            { "quality", "SEW", 1, 1 },
            { "quality", "LEATHER_AWL", 1, 1 },
        },
    },
    -- Assembling chainmail rings into finished products, and riveting rings closed, per 1025 g of steel.  It is assumed that each ring used comes with a prepared rivet.  Time needed is 1 hour per unit (most of the time goes into making rings and then chainmail sheets first)
    {
        id = "armor_lc_chainmail_assembling",
        calls = {
            { "component", "lc_link_sheet", 1 },
            { "component", "lc_chain_link", 25 },
            { "tool_any", {
                { id = "boltcutters", count = 1 },
                { id = "toolset", count = 1 },
            } },
            { "quality", "WRENCH", 1, 1 },
        },
    },
    -- Assembling chainmail rings into finished products, and riveting rings closed, per 1025 g of steel.  It is assumed that each ring used comes with a prepared rivet.  Time needed is 1 hour per unit (most of the time goes into making rings and then chainmail sheets first)
    {
        id = "armor_mc_chainmail_assembling",
        calls = {
            { "component", "mc_link_sheet", 1 },
            { "component", "mc_chain_link", 25 },
            { "tool_any", {
                { id = "boltcutters", count = 1 },
                { id = "toolset", count = 1 },
            } },
            { "quality", "WRENCH", 1, 1 },
        },
    },
    -- Assembling chainmail rings into finished products, and riveting rings closed, per 1025 g of steel.  It is assumed that each ring used comes with a prepared rivet.  Time needed is 1 hour per unit (most of the time goes into making rings and then chainmail sheets first)
    {
        id = "armor_hc_chainmail_assembling",
        calls = {
            { "component", "hc_link_sheet", 1 },
            { "component", "hc_chain_link", 25 },
            { "tool_any", {
                { id = "boltcutters", count = 1 },
                { id = "toolset", count = 1 },
            } },
            { "quality", "WRENCH", 1, 1 },
        },
    },
    -- Assembling chainmail rings into finished products, and riveting rings closed, per 1025 g of steel.  It is assumed that each ring used comes with a prepared rivet.  Time needed is 1 hour per unit (most of the time goes into making rings and then chainmail sheets first)
    {
        id = "armor_ch_chainmail_assembling",
        calls = {
            { "component", "ch_link_sheet", 1 },
            { "component", "ch_chain_link", 25 },
            { "tool_any", {
                { id = "boltcutters", count = 1 },
                { id = "toolset", count = 1 },
            } },
            { "quality", "WRENCH", 1, 1 },
        },
    },
}
