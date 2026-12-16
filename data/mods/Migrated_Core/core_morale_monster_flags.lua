local ccb = require("ccb")
local content = ccb.content

-- Native scenario definitions
for _, spec in ipairs({
    {
        id = "defense_mode_fortified",
        name = "Fortified",
        description = "",
        start_name = "",
        points = 0,
        blacklist = false,
        extra_professions = false,
        reveal_locale = true,
        distance_initial_visibility = 15,
        locations = { "sloc_bar" },
    },
}) do
    local locations = spec.locations
    spec.locations = nil
    local scenario = content.Scenario(spec)
    for _, loc_id in ipairs(locations or {}) do
        scenario:location(loc_id)
    end
    content.replace(scenario)
end

-- Native morale types
local function replace_morale_types(entries)
    for _, spec in ipairs(entries) do
        content.replace(content.MoraleType {
            id = spec[1],
            text = spec[2],
            permanent = spec[3],
        })
    end
end

replace_morale_types {
    { "morale_food_good", "Enjoyed %s", false },
    { "morale_food_hot", "Enjoyed a hot meal", false },
    { "morale_chat", "Enjoyed a conversation", false },
    { "morale_chat_uncaring", "Had to suffer through an inane conversation", false },
    { "morale_ate_with_table", "Ate with a table and chair", false },
    { "morale_ate_without_table", "Ate like an animal", false },
    { "morale_music", "Music", false },
    { "morale_honey", "Enjoyed honey", false },
    { "morale_game", "Played a game", false },
    { "morale_marloss", "Marloss bliss", false },
    { "morale_mutagen", "Mutagenic anticipation", false },
    { "morale_feeling_good", "Feeling good", false },
    { "morale_support", "Supported", false },
    { "morale_photos", "Looked at photos", false },
    { "morale_craving_nicotine", "Craving nicotine", false },
    { "morale_craving_caffeine", "Craving caffeine", false },
    { "morale_craving_alcohol", "Craving alcohol", false },
    { "morale_craving_opiate", "Craving opiates", false },
    { "morale_craving_speed", "Craving speed", false },
    { "morale_craving_cocaine", "Craving cocaine", false },
    { "morale_craving_crack", "Craving crack cocaine", false },
    { "morale_craving_mutagen", "Craving mutagen", false },
    { "morale_craving_diazepam", "Craving prescription sedatives", false },
    { "morale_craving_marloss", "Craving Marloss", false },
    { "morale_food_bad", "Disliked %s", false },
    { "morale_cannibal", "Ate human flesh", false },
    { "morale_demicannibal", "Ate demihuman flesh", false },
    { "morale_vegetarian", "Ate vegetables", false },
    { "morale_antiveggy", "Ate vegetables", false },
    { "morale_meatarian", "Ate meat", false },
    { "morale_antimeat", "Ate meat", false },
    { "morale_antifruit", "Ate fruit", false },
    { "morale_lactose", "Lactose intolerance", false },
    { "morale_antijunk", "Ate junk food", false },
    { "morale_antiwheat", "Grain intolerance", false },
    { "morale_sweettooth", "Enjoyed something sugary", false },
    { "morale_no_digest", "Ate indigestible food", false },
    { "morale_wet", "Wet", false },
    { "morale_dried_off", "Dried off", false },
    { "morale_cold", "Cold", false },
    { "morale_hot", "Hot", false },
    { "morale_feeling_bad", "Feeling bad", false },
    { "morale_bad_protein_bar", "Demoralizing food", false },
    { "morale_killed_innocent", "Killed an innocent person", false },
    { "morale_killed_friend", "Killed a friend", false },
    { "morale_killed_monster", "Guilty about killing", false },
    { "morale_mutilate_corpse", "Guilty about mutilating a corpse", false },
    { "morale_mutagen_elf", "Fey mutation", false },
    { "morale_mutagen_chimera", "Chimerical mutation", false },
    { "morale_mutagen_mutation", "Mutation", false },
    { "morale_moodswing", "Mood swing", false },
    { "morale_book", "Read %s", false },
    { "morale_comfy", "Got comfy", false },
    { "morale_scream", "Heard a disturbing scream", false },
    { "morale_perm_masochist", "Masochism", false },
    { "morale_perm_radiophile", "Tingly feeling", false },
    { "morale_perm_noface", "You have no face!", false },
    { "morale_perm_fpmode_on", "You feel pumped!", false },
    { "morale_perm_hoarder", "Hoarder", false },
    { "morale_perm_optimist", "Optimist", false },
    { "morale_perm_badtemper", "Bad Tempered", false },
    { "morale_perm_numb", "Numb", false },
    { "morale_perm_emotionalvolatility", "Emotional Volatility", false },
    { "morale_perm_emotionalflatness", "Emotional Flatness", false },
    { "morale_perm_constrained", "Uncomfortable gear", false },
    { "morale_perm_nomad", "Nomadic restlessness", false },
    { "morale_game_found_kitten", "Found kitten <3", false },
    { "morale_haircut", "Got a haircut", false },
    { "morale_shave", "Freshly shaven", false },
    { "morale_vomited", "Threw up", false },
    { "morale_play_with_pet", "Spent time playing with a pet", false },
    { "morale_pyromania_startfire", "Lit a fire", false },
    { "morale_pyromania_nearfire", "Spent time close to fire", false },
    { "morale_pyromania_nofire", "Craving fire", false },
    { "morale_killer_has_killed", "Killed recently", false },
    { "morale_killer_need_to_kill", "Longing to kill", false },
    { "morale_perm_filthy", "Filthy gear", false },
    { "morale_butcher", "Anguished by memories of butchering a person's corpse", false },
    { "morale_gravedigger", "Dug out a grave", false },
    { "morale_funeral", "Conducted a funeral", false },
    { "morale_tree_communion", "Communed with the trees", false },
    { "morale_accomplishment", "Accomplishment", false },
    { "morale_failure", "Failure", false },
    { "morale_fun_craft", "Got to enjoy crafting", false },
    { "morale_shitty_craft", "Forced themself to work on crafting", false },
    { "morale_perm_debug", "Debug morale", false },
    { "morale_nightmare", "Had a vivid nightmare", false },
    { "morale_migo_bio_tech", "Used mi-go biotech", false },
    { "morale_impossible_shape", "Saw something that hurts to remember", false },
    { "morale_afs_drugs", "Chemical enhancement moodswing", false },
    { "morale_social", "Spent time around allies", false },
    { "morale_asocial", "Spent time alone", false },
    { "morale_bile", "Covered in bile", false },
    { "morale_sunrise", "Saw the sun rise", false },
    { "morale_sunset", "Saw the sun set", false },
    { "morale_applied_makeup", "Applied makeup", false },
}

-- Native monster flags
local function replace_monster_flags(ids)
    for _, id in ipairs(ids) do
        content.replace(content.MonsterFlag { id = id })
    end
end

replace_monster_flags {
    "SEES", "HEARS", "GOODHEARING", "SMELLS",
    "KEENNOSE", "STUMBLES", "CLUMSY_ATTACKS", "WARM",
    "NEMESIS", "HAS_MIND", "NOHEAD", "HARDTOSHOOT",
    "GRABS", "BASHES", "DESTROYS", "BORES",
    "POISON", "VENOM", "BADVENOM", "PARALYZEVENOM",
    "WEBWALK", "DIGS", "CAN_DIG", "FLIES",
    "AQUATIC", "SWIMS", "ATTACKMON", "ANIMAL",
    "PLASTIC", "SUNDEATH", "PHOTOPHOBIC", "TRUESIGHT",
    "PLANT_BLOOD", "PERMANENT_INVISIBILITY", "ELECTRIC", "ACIDPROOF",
    "ACIDTRAIL", "SHORTACIDTRAIL", "FIREPROOF", "IRONWROUGHT",
    "SLUDGEPROOF", "FAE_CREATURE", "SLUDGETRAIL", "SMALLSLUDGETRAIL",
    "BULLETPROOF", "COLDPROOF", "BIOLOGICALPROOF", "COMBAT_MOUNT",
    "FIREY", "FLASHBANGPROOF", "QUEEN", "ELECTRONIC",
    "CONSOLE_DESPAWN", "IMMOBILE", "ID_CARD_DESPAWN", "RIDEABLE_MECH",
    "MILITARY_MECH", "MECH_RECON_VISION", "MECH_DEFENSIVE", "HIT_AND_RUN",
    "PAY_BOT", "HUMAN", "NO_BREATHE", "FLAMMABLE",
    "REVIVES", "DORMANT", "GEN_DORMANT", "QUIETDEATH",
    "NOGIB", "ARTHROPOD_BLOOD", "ACID_BLOOD", "BILE_BLOOD",
    "FILTHY", "FISHABLE", "GROUP_BASH", "SWARMS",
    "GROUP_MORALE", "INTERIOR_AMMO", "CLIMBS", "PACIFIST",
    "KEEP_DISTANCE", "PUSH_MON", "PUSH_VEH", "UNBREAKABLE_MORALE",
    "NIGHT_INVISIBILITY", "REVIVES_HEALTHY", "NO_NECRO", "PATH_AVOID_DANGER",
    "PATH_AVOID_FIRE", "PATH_AVOID_FALL", "PRIORITIZE_TARGETS", "NOT_HALLUCINATION",
    "CANPLAY", "CAN_BE_CULLED", "PET_MOUNTABLE", "PET_HARNESSABLE",
    "DOGFOOD", "MILKABLE", "SHEARABLE", "NO_BREED",
    "NO_FUNG_DMG", "PET_WONT_FOLLOW", "DRIPS_NAPALM", "DRIPS_GASOLINE",
    "ELECTRIC_FIELD", "LOUDMOVES", "QUIETMOVES", "SILENTMOVES",
    "CAN_OPEN_DOORS", "STUN_IMMUNE", "DROPS_AMMO", "WIELDED_WEAPON",
    "INSECTICIDEPROOF", "RANGED_ATTACKER", "CAMOUFLAGE", "WATER_CAMOUFLAGE",
    "ATTACK_UPPER", "ATTACK_LOWER", "DEADLY_VIRUS", "VAMP_VIRUS",
    "COPY_SUMMONER_LOOK", "COPY_AVATAR_LOOK", "ALWAYS_VISIBLE", "APPEARS_NEUTRAL",
    "ALWAYS_SEES_YOU", "LOCKS_ON", "ALL_SEEING", "MIND_SEEING",
    "INFRARED_VISION", "NEVER_WANDER", "CONVERSATION", "SILENT_DISAPPEAR",
    "EATS", "CORNERED_FIGHTER", "SMALL_HIDER", "GUILT_ANIMAL",
    "GUILT_CHILD", "GUILT_HUMAN", "GUILT_OTHERS", "DRACULIN_IMMUNE",
    "TEEP_IMMUNE", "PULP_PRYING", "ONE_DIMENSIONAL_X", "ONE_DIMENSIONAL_Y",
    "ONE_DIMENSIONAL_Z",
}
