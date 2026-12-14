local ccb = require("ccb")

return {
    {
        id = "SCIENCE_CARD_SECURITY_BLACK",
        info = ccb.content.text("You could probably use this to get into a secured law enforcement area."),
    },
    {
        id = "SCIENCE_CARD_MUTAGEN_GREEN",
        info = ccb.content.text("You could probably use this to access a secure zone of a facility."),
    },
    {
        id = "SCIENCE_CARD_MUTAGEN_PINK",
        info = ccb.content.text("You could probably use this to access a secure zone of a facility."),
    },
    {
        id = "SCIENCE_CARD_MUTAGEN_CYAN",
        info = ccb.content.text("You could probably use this to access a secure zone of a facility."),
    },
    {
        id = "SCIENCE_CARD_MEDICAL_RED",
        info = ccb.content.text("You could probably use this to access a secure zone of a facility."),
    },
    {
        id = "SCIENCE_CARD_MU_UNIVERSAL",
        info = ccb.content.text("You could probably use this to access a secure zone of a facility."),
    },
    {
        id = "BATTERY_ULTRA_LIGHT",
        info = ccb.content.text("This item fits in items that use ultra-light batteries."),
        name = ccb.content.text("ultra-light battery"),
    },
    {
        id = "BATTERY_LIGHT",
        info = ccb.content.text("This item fits in items that use light batteries."),
        name = ccb.content.text("light battery"),
    },
    {
        id = "BATTERY_MEDIUM",
        info = ccb.content.text("This item fits in items that use medium batteries."),
        name = ccb.content.text("medium battery"),
    },
    {
        id = "BATTERY_HEAVY",
        info = ccb.content.text("This item fits in items that use tool batteries."),
        name = ccb.content.text("tool battery"),
    },
    {
        id = "METHANOL_TANK",
        info = ccb.content.text("This item fits in items that use methanol fuel cells."),
        name = ccb.content.text("methanol fuel cell"),
    },
    {
        id = "COMBAT_TOGGLEABLE",
        info = ccb.content.text("This item is meant to be toggled during combat."),
    },
    "CHOKE",
    {
        id = "GAS_TANK",
        info = ccb.content.text("Airtight tanks for propane, natural gas, etc."),
        name = ccb.content.text("gas tank"),
    },
    {
        id = "LASER_SIGHT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("Laser sights are invalid when the target position is <bad>too far</bad> or <bad>too bright</bad>."),
        name = ccb.content.text("laser sight"),
    },
    {
        id = "JETPACK",
        info = ccb.content.text("This item is a jetpack."),
    },
    {
        id = "LEVITATION",
        info = ccb.content.text("Allows movement in open air."),
    },
    {
        id = "SNOWWALKING",
        info = ccb.content.text("Your movement is not slowed regardless of snow depth."),
    },
    {
        id = "NO_BODY_HEAT",
        info = ccb.content.text("The character produces no body heat and is not visible on infrared (for characters only, for monsters use the WARM flag to enable infrared visibility)."),
    },
    {
        id = "ALL_TERRAIN_NAVIGATION",
        info = ccb.content.text("Allows movement over rough and sharp terrain without penalty."),
    },
    {
        id = "EXO_SMALL",
        info = ccb.content.text("This is meant for a small exosuit hardpoint."),
        inherit = false,
    },
    {
        id = "EXO_LARGE",
        info = ccb.content.text("This is meant for a large exosuit hardpoint."),
        inherit = false,
    },
    {
        id = "EXO_PSU",
        info = ccb.content.text("This is meant for an exosuit PSU hardpoint."),
        inherit = false,
    },
    {
        id = "EXO_SMALL_GADGET",
        info = ccb.content.text("This is meant for small exosuit gadgets, 1 L or less."),
        inherit = false,
    },
    {
        id = "EXO_HELMET_GADGET",
        info = ccb.content.text("This is meant for helmet-specific gadgets."),
        inherit = false,
    },
    {
        id = "EXO_MEDIUM_GADGET",
        info = ccb.content.text("This is meant for medium exosuit gadgets, between 1 L and 5 L."),
        inherit = false,
    },
    {
        id = "EXO_LARGE_GADGET",
        info = ccb.content.text("This is meant for large exosuit gadgets, larger than 5 L."),
        inherit = false,
    },
    {
        id = "EXO_UNDERLAYER",
        info = ccb.content.text("This is meant for exosuit underlayers."),
        inherit = false,
    },
    {
        id = "EXO_HELMET_PLATE",
        info = ccb.content.text("This is meant for exoskeleton helmet plating."),
        inherit = false,
    },
    {
        id = "EXO_TORSO_PLATE",
        info = ccb.content.text("This is meant for exoskeleton torso plating."),
        inherit = false,
    },
    {
        id = "EXO_ARM_PLATE",
        info = ccb.content.text("This is meant for exoskeleton arm plating."),
        inherit = false,
    },
    {
        id = "EXO_GLOVE_PLATE",
        info = ccb.content.text("This is meant for exoskeleton arm plating."),
        inherit = false,
    },
    {
        id = "EXO_LEG_PLATE",
        info = ccb.content.text("This is meant for exoskeleton leg plating."),
        inherit = false,
    },
    {
        id = "EXO_BOOT_PLATE",
        info = ccb.content.text("This is meant for exoskeleton foot plating."),
        inherit = false,
    },
    {
        id = "ENERGY_SHIELD",
        info = ccb.content.text("This piece of armor is an energy barrier and will break after absorbing a certain amount of damage."),
    },
    {
        id = "ROBOFAC_ROBOT_MEDIUM",
        info = ccb.content.text("A medium drone sold by Hub 01."),
    },
    {
        id = "ROBOFAC_ROBOT_SMALL",
        info = ccb.content.text("A small drone sold by Hub 01."),
    },
    {
        id = "VOLTMETER",
        info = ccb.content.text("This tool can test for voltage."),
    },
    {
        id = "SUNBURN_SUPERNATURAL",
        info = ccb.content.text("You burn in the sunlight like a vampire.  Probably because you're a vampire."),
    },
    {
        id = "SUNBURN_SUPERNATURAL_REDUCTION",
        info = ccb.content.text("You burn in the sunlight like a vampire, but not quite as badly."),
    },
    {
        id = "DISTRIBUTED_DAMAGE",
        info = ccb.content.text("Damage you take is split evenly between your limbs"),
    },
    {
        id = "SHREDDED",
        info = ccb.content.text("This is a small fragment."),
    },
    "FROM_FROZEN_LIQUID",
    {
        id = "SINGLE_USE",
        info = ccb.content.text("This item is removed after use."),
    },
    {
        id = "BIONIC_FUEL_SOURCE",
        info = ccb.content.text("Contents of this item are used for fueling bionics."),
    },
    -- This bionic weapon is meant to be used in melee.
    "BIONIC_WEAPON_MELEE",
    "ELECTRONIC",
    -- Any item that can handle electronic files
    "E_FILE_DEVICE",
    -- Any item that can be an electronic file
    "E_STORABLE",
    -- Any item that can ONLY be an electronic file
    "E_STORABLE_EXCLUSIVE",
    -- Any item that can be electronically copied and scanned
    "E_COPIABLE",
    -- Any item that represents a collection of electronic files; this is to avoid making a file system for electronic devices
    "E_FILE_COLLECTION",
    -- Any item that can handle electronic files but hasn't been read yet
    "E_FILE_DEVICE_UNREAD",
    -- Any item that can display a list of contained recipes
    "VIEW_RECIPES",
    -- Any item that can display a list of contained photos
    "VIEW_PHOTOS",
    {
        id = "AFS_CS_LOCKER_CARD",
        info = ccb.content.text("ID card granting access to the crashing ship's locker room."),
    },
    {
        id = "AFS_CS_ARMORY_CARD",
        info = ccb.content.text("ID card granting access to the crashing ship's armory."),
    },
    {
        id = "AFS_CS_EXOBAY_CARD",
        info = ccb.content.text("ID card granting access to the crashing ship's exobay."),
    },
    {
        id = "PAPER_SHAPED",
        restriction = ccb.content.text("Item must be shaped like paper"),
    },
    {
        id = "CREDIT_CARD_SHAPED",
        restriction = ccb.content.text("Item must be shaped like a credit card"),
    },
    {
        id = "BANK_NOTE_SHAPED",
        restriction = ccb.content.text("Item must be shaped like a bank note"),
    },
    {
        id = "COIN_SHAPED",
        restriction = ccb.content.text("Item must be shaped like a coin"),
    },
    {
        id = "BANK_NOTE_STRAP_SHAPED",
        restriction = ccb.content.text("Item must be shaped like a bank note strap"),
    },
    -- This item is fresh-cut grain, and can be dried in a stook.
    "FRESH_GRAIN",
    -- This seed will grow into a plant which needs a grass-cutting tool such as a sickle to harvest.
    "CUT_HARVEST",
    {
        id = "GASFILTER_SM",
        info = ccb.content.text("A small-sized gas mask filter."),
        name = ccb.content.text("filter mask cartridge"),
    },
    {
        id = "GASFILTER_MED",
        info = ccb.content.text("A medium-sized gas mask filter."),
        name = ccb.content.text("CBRN filter canister"),
    },
    {
        id = "PANORAMIC_OUTSERT",
        info = ccb.content.text("This item is meant to be externally attached to the eyepiece of a single-lens gas mask."),
        restriction = ccb.content.text("Item must be designed to clip onto the external Lenz brackets of a panoramic-view gas mask."),
    },
    {
        id = "PANORAMIC_INSERT",
        info = ccb.content.text("This item is intended to be inserted behind the visor of a single-lens gas mask."),
        restriction = ccb.content.text("Item must be able to clip into place within a gas mask that has a single, panoramic eyepiece."),
    },
    {
        id = "PAPR_MASK",
        info = ccb.content.text("This item functions as a powered air purifying respirator."),
    },
    {
        id = "PAPR_BLOWER",
        info = ccb.content.text("This item functions as a powered air purifying respirator blower."),
    },
    {
        id = "REBREATHER_CART",
        info = ccb.content.text("A filter for a rebreather."),
        name = ccb.content.text("rebreather cartridge"),
    },
    {
        id = "OLD_GUN",
        info = ccb.content.text("An old gun, WWII or earlier."),
    },
    {
        id = "USE_POWER_WHEN_HIT",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This armor <info>expends energy when hit</info>."),
    },
    "RAT",
    "MOUSE",
    "RABBIT",
    {
        id = "ETHEREAL",
        info = ccb.content.text("You feel like you would keep all your items if you somehow became incorporeal."),
    },
    {
        id = "CLIMB_FLYING",
        info = ccb.content.text("You can ascend straight up even with no physical surface to climb on."),
    },
    {
        id = "HERITAGE",
        info = ccb.content.text("You have nonhuman ancestry or are not human"),
    },
    {
        id = "BLOCK_HUGE_ATTACKS",
        info = ccb.content.text("You are capable of blocking attacks from targets of any size"),
    },
    {
        id = "SUFFOCATION_IMMUNE",
        info = ccb.content.text("You are immune to being crowd-crushed"),
    },
    {
        id = "INHALED_TOXIN_IMMUNE",
        info = ccb.content.text("You are immune to gaseous toxins"),
    },
    {
        id = "INFECTION_RECOVERY",
        info = ccb.content.text("You have greater odds to recover from infections (equivalent to taking antibiotics)"),
    },
    {
        id = "TREE_COMMUNION_PLUS",
        info = ccb.content.text("You gain greatly enhanced effects from the Mycorrhizal Communion mutation"),
    },
    {
        id = "ROOTS2",
        info = ccb.content.text("The character has roots, which helps with the TREE_COMMUNION mutation."),
    },
    {
        id = "ROOTS3",
        info = ccb.content.text("The character has extensive roots, which helps with the TREE_COMMUNION mutation."),
    },
    {
        id = "VINE_RAPPEL",
        info = ccb.content.text("The character can use vines to safely rappel down sheer drops."),
    },
    {
        id = "ANIMALDISCORD",
        info = ccb.content.text("The character is disliked by natural animals."),
    },
    {
        id = "ANIMALDISCORD2",
        info = ccb.content.text("The character is intensely disliked by natural animals."),
    },
    {
        id = "ANIMALEMPATH",
        info = ccb.content.text("The character is liked by natural animals."),
    },
    {
        id = "TRUE_SEEING",
        info = ccb.content.text("The character can see through CAMOUFLAGE, NIGHT_INVISIBILITY, or the invisibility effect."),
    },
    {
        id = "SUPPRESS_INVISIBILITY",
        info = ccb.content.text("If you're invisible, now you're not"),
    },
    {
        id = "PAUSE_INFECTIONS",
        info = ccb.content.text("Infections cannot progress to a fatal stage while you have this flag."),
    },
    {
        id = "PAUSE_BODYPART_INFECTION",
        info = ccb.content.text("Prevents infection on a bodypart with this flag from progressing to death, though does not relieve symptoms"),
    },
    {
        id = "ANIMALEMPATH2",
        info = ccb.content.text("The character is intensely liked by natural animals."),
    },
    -- This corpse is from a monster with the CRITTER_UNDERFED flag.
    "UNDERFED",
    -- Ignores 'restricts' in mutation jsons.  Only for baggy, draped, adjustable, strapped etc items.
    {
        id = "UNRESTRICTED",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This clothing is able to <info>accommodate even mutated anatomy</info>."),
    },
    -- Removes some penalties for melee attacks made while prone or crouching.
    "PSEUDOPOD_GRASP",
    -- You eat blood to survive.
    "HEMOVORE",
    -- You really like blood, and get less enjoyment out of other foods.
    "BLOODFEEDER",
    -- This item contains blood and satisfies a hemovore's requirements.
    "HEMOVORE_FUN",
    -- This character goes down on all fours when they crouch, if their hands are free.  Used for paw mutations.
    "QUADRUPED_CROUCH",
    -- Wether your threshold mutation enables quadrupedal movement.
    "THRESH_ALLOWS_QUADRUPEDAL_MOVEMENT",
    -- This character can run or crouch on all fours if they have QUADRUPED_CROUCH, and gains the natural_stance effect.  Used for paw mutations.
    "QUADRUPED_RUN",
    -- This character treats received sounds as half as loud for the purposes of determing hearing damage.
    "HEARING_PROTECTION",
    {
        id = "LIXA_SCIENCE_CARD",
        info = ccb.content.text("This grants access to the LIXA facility."),
    },
    {
        id = "LIXA_SCIENCE_CARD_2",
        info = ccb.content.text("This grants access to the experiment chamber of the LIXA facility."),
    },
    {
        id = "LIXA_SCIENCE_CARD_3",
        info = ccb.content.text("This grants access to the experiment chamber and PPE lockup for the LIXA facility."),
    },
    {
        id = "LIXA_MILITARY_CARD",
        info = ccb.content.text("This grants access to locked-down areas of the LIXA facility."),
    },
    "DRACULIN_VENOM",
    {
        id = "PREFIX_XL",
        item_suffix = ccb.content.text(" XL"),
    },
    {
        id = "PREFIX_XS",
        item_suffix = ccb.content.text(" XS"),
    },
    {
        id = "DECAYS_IN_AIR",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This will eventually <bad>go bad</bad> if left in the open air too long."),
    },
    {
        id = "IRRITANT_IMMUNE",
        -- TRANSLATORS: Leave the tags in angle brackets unchanged.
        info = ccb.content.text("This gear <good>completely protects</good> you from <info>skin irritants</info>."),
    },
    {
        id = "ITEM_WATERPROOFING",
        info = ccb.content.text("Something is preventing your worn and carried items from being effected by water."),
    },
    {
        id = "WATERWALKING",
        info = ccb.content.text("You can walk across the surface of water."),
    },
    {
        id = "CRAFT_IN_DARKNESS",
        info = ccb.content.text("You can craft at 100% speed in any level of light."),
    },
    -- Creatures and players with this flag cannot attack (includes any spellcasting).
    "CANNOT_ATTACK",
    -- Creatures and players with this flag cannot naturally move.
    "CANNOT_MOVE",
    "CANNOT_TAKE_DAMAGE",
    "CANNOT_CHANGE_TEMPERATURE",
    -- Creatures with this flag will not have their effects change in duration except for the effects that contain this flag.
    "FREEZE_EFFECTS",
    -- Creatures with this flag will not gain any new effects or gain extra time on their current ones.
    "CANNOT_GAIN_EFFECTS",
    "NUMB",
    "PSYCHOPATH",
    "INSENSITIVITY",
    -- Vending machines with this flag will allow purchasing items with your bank balance.
    "BANK_NETWORKED",
    -- Wall tiles with this flag occur naturally underground and are not manmade.
    "NATURAL_UNDERGROUND",
    -- Having this flag makes the player bleed corpses in 1 second each.  Used for a XE vampire power.
    "INSTANT_BLEED",
    -- When the character falls, the height is reduced by 1 Z level before calculating damage.
    "ONE_STORY_FALL",
    -- A flag for the large grenade bandolier to limit the type of grenades it will accept.
    "CYLINDER_GRENADE",
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_DOOR_DAMAGED",
        name = ccb.content.text("Damaged Barricadable Door"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_DOOR_REINFORCED_DAMAGED",
        name = ccb.content.text("Damaged Barricadable Reinforced Door"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_DOOR_REINFORCED",
        name = ccb.content.text("Barricadable Reinforced Door"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_DOOR",
        name = ccb.content.text("Barricadable Door"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_WINDOW_CURTAINS",
        name = ccb.content.text("Barricadable Window with Curtains"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "BARRICADABLE_WINDOW",
        name = ccb.content.text("Barricadable Window"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "CHIP",
        name = ccb.content.text("Chip"),
        info = ccb.content.text("A paint chipper can be used to remove paint from this."),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "DIGGABLE",
        name = ccb.content.text("Diggable"),
        info = ccb.content.text("A hole can be dug here."),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "EASY_DECONSTRUCT",
        name = ccb.content.text("Simple"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "FLAT",
        name = ccb.content.text("Flat"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "PIT_FILLABLE",
        name = ccb.content.text("Fillable pit"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "PLOWABLE",
        name = ccb.content.text("Plowable"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "RUBBLE",
        name = ccb.content.text("Rubble"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "SUPPORTS_ROOF",
        name = ccb.content.text("Supports roof"),
        info = ccb.content.text("A roof can be built above this without other support."),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "TREE",
        name = ccb.content.text("Tree"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "WALL",
        name = ccb.content.text("Wall"),
    },
    -- Terrain / Furniture flag used in Construction pre_flags field
    {
        id = "WIRED_WALL",
        name = ccb.content.text("Wired Wall"),
    },
    {
        id = "MWS_PORTAL_STORM_DATA",
        name = ccb.content.text("Odd recordings"),
        info = ccb.content.text("This ongoing report has a series of odd recordings, as if the instruments malfunctioned."),
    },
    -- Terrain / Furniture flag
    -- This terrain will phase back to its original terrain when no longer modified.
    "PHASE_BACK",
    {
        id = "ROBOFAC_ARM",
        info = ccb.content.text("This item is a Hub 01 ARM exoskeleton.  It requires an implanted XM-ARM interface to function."),
    },
    {
        id = "ROBOFAC_LEG",
        info = ccb.content.text("This item is a Hub 01 LEG exoskeleton.  It requires an implanted XM-LEG interface to function."),
    },
    {
        id = "ROBOFAC_BACK",
        info = ccb.content.text("This item is a Hub 01 BACK exoskeleton.  It requires an implanted XM-LEG interface and it must be worn with ARM and LEG exoskeletons to function."),
    },
    {
        id = "ROBOFAC_LENS_ACCESSORY",
        info = ccb.content.text("This item is an accessory for a Hub 01 LENS helmet, and can only be worn with that helmet."),
    },
    {
        id = "ROBOFAC_LENS_HELMET",
        info = ccb.content.text("This item allows you to wear Hub 01 LENS accessories."),
    },
    {
        id = "CANNOT_GAIN_WEARINESS",
        info = ccb.content.text("You have a seemingly inexhaustible supply of energy."),
    },
    -- Allows characters to change their gender by bypassing the PLAYER_ARBITRARY_CHANGE_GENDER option.
    "GENDER_FLUIDITY",
    -- Preventing a character from changing their gender will override GENDER_FLUIDITY.
    "GENDER_INVARIANCE",
    -- Furniture with this flag prevents plants growing on it from becoming overgrown.
    {
        id = "NO_CROP_OVERGROWTH",
        info = ccb.content.text("This planting facility can prevent crops from over-ripening and wilting."),
    },
    "MARLOSS",
    "SONAR_DETECTABLE",
    "CONVECTS_TEMPERATURE",
    "UNDODGEABLE",
    "CONSUME_ON_TRIGGER",
    -- Omit the widget's label from being rendered in the sidebar
    "W_LABEL_NONE",
    -- Prevents the widget from being rendered in the sidebar if the widget's text is empty
    "W_DISABLED_WHEN_EMPTY",
    -- Makes the panel disabled in the panel manager if there's no panel_options.json
    "W_DISABLED_BY_DEFAULT",
    -- Allow multi-line widgets to dynamically adjust their height
    "W_DYNAMIC_HEIGHT",
    -- Removes alignment padding from widgets and sub-widgets
    "W_NO_PADDING",
}
