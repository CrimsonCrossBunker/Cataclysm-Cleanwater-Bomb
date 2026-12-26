local ccb = require("ccb")

do
    local category = ccb.content.SnippetCategory { id = "<afs_city>" }
    category:text(ccb.content.text_without_extraction("<afs_rare_city_name>"))
    category:text(ccb.content.text("Outpost <A#><A#><A#><A#>"))
    category:text(ccb.content.text("Plantation <A#><A#><A#><A#>"))
    category:text(ccb.content.text("landing point <A#><A#><A#><A#>"))
    category:text(ccb.content.text("city ruins"))
    category:text(ccb.content.text("city ruins"))
    category:text(ccb.content.text("city ruins"))
    category:text(ccb.content.text("city ruins"))
    category:text(ccb.content.text("city ruins"))
    category:text(ccb.content.text("ruined starport"))
    category:text(ccb.content.text("ruined starport"))
    category:text(ccb.content.text("laboratory ruins"))
    category:text(ccb.content.text("derelict suburb"))
    category:text(ccb.content.text("ice covered ruins"))
    category:text(ccb.content.text("ice covered ruins"))
    category:text(ccb.content.text("ominous ruins"))
    category:text(ccb.content.text("glimmering ruins"))
    category:text(ccb.content.text("towering ruins"))
    category:text(ccb.content.text("old ruins"))
    category:text(ccb.content.text("some other ruins"))
    category:text(ccb.content.text("some other ruins"))
    category:text(ccb.content.text("abandoned settlement"))
    category:text(ccb.content.text("some ruins"))
    category:text(ccb.content.text("some ruins"))
    category:text(ccb.content.text("some ruins"))
    category:text(ccb.content.text("some ruins"))
    category:text(ccb.content.text("some ruins"))
    category:text(ccb.content.text("ruined outpost"))
    category:text(ccb.content.text("some forgotten outpost"))
    category:text(ccb.content.text("designation <A#><A#><A#><A#>"))
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "<afs_rare_city_name>" }
    category:text(ccb.content.text("Errol's Landing"))
    category:text(ccb.content.text("Reunard's Landing"))
    category:text(ccb.content.text("Old Landing"))
    category:text(ccb.content.text("Good Landing"))
    category:text(ccb.content.text("Salus Newport"))
    category:text(ccb.content.text("Icefield"))
    category:text(ccb.content.text("Clearpoint"))
    category:text(ccb.content.text("Port Sinclair"))
    category:text(ccb.content.text("New Yukon"))
    category:text(ccb.content.text("Trinity Bay"))
    category:text(ccb.content.text("Snow"))
    category:text(ccb.content.text("Synn"))
    category:text(ccb.content.text("Tycho"))
    category:text(ccb.content.text("Grand Lodge"))
    category:text(ccb.content.text("Reefside"))
    category:text(ccb.content.text("Two Rifts"))
    category:text(ccb.content.text("Tycho Point"))
    category:text(ccb.content.text("Stingray Point"))
    category:text(ccb.content.text("Tigris Point"))
    category:text(ccb.content.text("Hudson Point"))
    category:text(ccb.content.text("Gold Point"))
    category:text(ccb.content.text("Iomi Point"))
    category:text(ccb.content.text("[Data Restricted]"))
    category:text(ccb.content.text("Barrow"))
    category:text(ccb.content.text("Northwatch"))
    category:text(ccb.content.text("Blizzard Watch"))
    category:text(ccb.content.text("Silverpeaks"))
    category:text(ccb.content.text("Northreach"))
    category:text(ccb.content.text("Borealis"))
    category:text(ccb.content.text("Crystal Bay"))
    category:text(ccb.content.text("Sylvan Lake"))
    category:text(ccb.content.text("Paea"))
    category:text(ccb.content.text("Windshear"))
    category:text(ccb.content.text("Steel Yard"))
    category:text(ccb.content.text("York Station"))
    category:text(ccb.content.text("Ptolemy Station"))
    category:text(ccb.content.text("Pinnacle Station"))
    category:text(ccb.content.text("Etna Station"))
    category:text(ccb.content.text("Erebus Station"))
    category:text(ccb.content.text("Tantalus Station"))
    category:text(ccb.content.text("Tartarus Station"))
    category:text(ccb.content.text("Decaulion Station"))
    category:text(ccb.content.text("Ophan Station"))
    category:text(ccb.content.text("Arktos Station"))
    category:text(ccb.content.text("Helios Station"))
    category:text(ccb.content.text("Tadeus Station"))
    category:text(ccb.content.text("Lithium Ridge"))
    category:text(ccb.content.text("Chancellor Mercedes"))
    category:text(ccb.content.text("Salus Metroplex: <A#><A#><A#>"))
    category:text(ccb.content.text("Tranquility Base"))
    category:text(ccb.content.text("New Seattle"))
    category:text(ccb.content.text("Lake Hope"))
    category:text(ccb.content.text("Secretary Brunelli"))
    category:text(ccb.content.text("Coral flats"))
    category:text(ccb.content.text("Tranquility"))
    category:text(ccb.content.text("Tusk"))
    category:text(ccb.content.text("Coral"))
    category:text(ccb.content.text("Ice Reef"))
    category:text(ccb.content.text("Reef"))
    category:text(ccb.content.text("Silver Cone"))
    category:text(ccb.content.text("Springside"))
    category:text(ccb.content.text("Lichen"))
    category:text(ccb.content.text("Queen Yvonne"))
    category:text(ccb.content.text("Queen Maud"))
    category:text(ccb.content.text("Queen Astrid"))
    category:text(ccb.content.text("Siluria"))
    category:text(ccb.content.text("Hart's Location"))
    category:text(ccb.content.text("Snowdrift"))
    category:text(ccb.content.text("Silver Bay"))
    category:text(ccb.content.text("Hopes Advance"))
    category:text(ccb.content.text("Whiteout"))
    category:text(ccb.content.text("Pierceville"))
    category:text(ccb.content.text("Inuvik"))
    category:text(ccb.content.text("Rossville"))
    category:text(ccb.content.text("Hadea"))
    category:text(ccb.content.text("New Ayers"))
    category:text(ccb.content.text("New Thule"))
    category:text(ccb.content.text("New Greenland"))
    category:text(ccb.content.text("New Everest"))
    category:text(ccb.content.text("New Anchorage"))
    category:text(ccb.content.text("New Snow"))
    category:text(ccb.content.text("Enclosure"))
    category:text(ccb.content.text("Convention"))
    category:text(ccb.content.text("McHalland reach"))
    category:text(ccb.content.text("Oluvai"))
    category:text(ccb.content.text("Star perch"))
    category:text(ccb.content.text("San Sebastian"))
    category:text(ccb.content.text("Septentrion"))
    category:text(ccb.content.text("Issedon"))
    category:text(ccb.content.text("Thalassa"))
    category:text(ccb.content.text("Thule"))
    category:text(ccb.content.text("Havenport"))
    category:text(ccb.content.text("Elysium"))
    category:text(ccb.content.text("Nova Prime"))
    category:text(ccb.content.text("Celestia"))
    category:text(ccb.content.text("Aurora City"))
    category:text(ccb.content.text("Windshore"))
    category:text(ccb.content.text("Luminara"))
    category:text(ccb.content.text("Solstice"))
    category:text(ccb.content.text("Astralis"))
    category:text(ccb.content.text("Korolev"))
    category:text(ccb.content.text("Pyramden"))
    category:text(ccb.content.text("Cosmopolis"))
    category:text(ccb.content.text("Orbiton"))
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "<A#>" }
    category:text(ccb.content.text("A", "letter"))
    category:text(ccb.content.text("B", "letter"))
    category:text(ccb.content.text("C", "letter"))
    category:text(ccb.content.text("D", "letter"))
    category:text(ccb.content.text("E", "letter"))
    category:text(ccb.content.text("F", "letter"))
    category:text(ccb.content.text("0"))
    category:text(ccb.content.text("1"))
    category:text(ccb.content.text("2"))
    category:text(ccb.content.text("3"))
    category:text(ccb.content.text("4"))
    category:text(ccb.content.text("5"))
    category:text(ccb.content.text("6"))
    category:text(ccb.content.text("7"))
    category:text(ccb.content.text("8"))
    category:text(ccb.content.text("9"))
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "AFS_NIGHT_MESSAGES_1" }
    category:text(ccb.content.text("A mountainside in the distance is littered with erratic flashes of light that suggest extended combat.  It's too far to tell any other details."))
    category:text(ccb.content.text("You hear a sudden CRACK of ice breaking and then the low roar of what must be an avalanche just outside your line of sight."))
    category:text(ccb.content.text("Winged shadows cross the ground, but when you look into the sky you can't seem to see any movement or shapes at all."))
    category:text(ccb.content.text("Catch a falling star and put it in your pocket, watch it blaze on through the night sky.  It's a peaceful sign despite all the chaos here below."))
    category:text(ccb.content.text("Some craft swiftly hovers across the night sky, searchlights flaring out from its belly in figure-eight patterns.  It circles in an ever larger pattern until it pauses and weapons fire lashes from it to the ground like lightning.  A full five seconds of broadsides to the ground, then only the searchlights pointed where the shots seemed to land, then those lights cut off and it might as well be invisible to you."))
    category:text(ccb.content.text("From where you stand, you can see at the edge of the horizon something rocketing from planetside into orbit."))
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "afs_personal_card" }
    category:entry {
        id = "afs_card_1",
        text = ccb.content.text("There is a picture of a shuttle taking off with happy people waving from the viewports.  \"Salus is cold.\n\n Our love is true\n\n I hope to see you\n\n On Croatan 2\n\n My dearest, please join me.  I don't believe there are many shuttles left before people will be stuck here forever.\""),
    }
    category:entry {
        id = "afs_card_2",
        text = ccb.content.text("A person wrapped up in bandages in a hospital bed is pictured on the front of this card.  \"Get well soon!!!\n\n Torrance, I'm sorry you feel ill but many new colonists forget to process any foodstuffs from Salus IV to remove the macronutrient.\""),
    }
    category:entry {
        id = "afs_card_3",
        text = ccb.content.text("A picture of a bloody steak.  This card appears particularly old.  \"Gauchos Steaks.  Deliveries made monthly from Brazil to Salus IV.  Sign up today!\""),
    }
    category:entry {
        id = "afs_card_4",
        text = ccb.content.text("A glossy image of flowers and funeral statuary.  \"I'm sorry for your loss.  Ebby was an excellent grandparent and we hate for you that he was infected with the Moxphoria and wandered into the wastes.\""),
    }
    category:entry {
        id = "afs_card_5",
        text = ccb.content.text("An orbital view of Salus IV.  \"Happy Colonization Day!\n\n Leonid,\n\n This place is cold as Hell but we've made a life out here in the last ten years.\""),
    }
    category:entry {
        id = "afs_card_6",
        text = ccb.content.text("An old style movie theater.  \"Showing the vintage film Aelita!\n\n Tovarishch,\n\n Come with me to the movies.  My grandfather says that this movie is one of the classics.\""),
    }
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "alien_organ" }
    category:entry {
        id = "organ_1",
        text = ccb.content.text("A strange lumpy pink organ, it pulsates in your hand."),
    }
    category:entry {
        id = "organ_2",
        text = ccb.content.text("A trio of bean-shaped organs connected by webbing."),
    }
    category:entry {
        id = "organ_3",
        text = ccb.content.text("A spiral covered in spines, it unfolds in your hand."),
    }
    category:entry {
        id = "organ_4",
        text = ccb.content.text("A hollow organ filled with awful-smelling mucus."),
    }
    category:entry {
        id = "organ_5",
        text = ccb.content.text("A worm-like object."),
    }
    ccb.content.add(category)
end

do
    local category = ccb.content.SnippetCategory { id = "note" }
    category:entry {
        id = "exosuit_guide_introduction",
        text = ccb.content.text("\"Welcome to your Exosuit Piloting and Maintenance Manual.  This manual will walk you through the basic operations of an exosuit.  Before proceeding, please ensure you have completed the UICA Exosuit Piloting course.  Any operation without a valid UICA Exosuit Pilot License is considered a violation of safety standards.  <this is followed by twenty pages of disclaimers>\""),
    }
    category:entry {
        id = "exosuit_guide_underlayer",
        text = ccb.content.text("\"Part One: The Underlayer.  Underlayer are specialized clothing meant to interface with the exosuit frame.  While not essential, they do minimize the risk of clothing getting caught on the frame.  Some underlayers offer additional protection to the pilot, ranging from ballistic armor to fully sealed suits designed for operating underwater or outside a breathable atmosphere.\""),
    }
    category:entry {
        id = "exosuit_guide_frame",
        text = ccb.content.text("\"Part Two: The Frame.  The exosuit frame meets UICA Interoperability Standard AV-98, allowing it to interface with UICA and legacy TSKBEM modules.  Third-party modules should not be used unless also UISAV-98 compliant.  Designed to be worn over an underlayer or conventional clothes, the frame is adjustable to fit a range of pilots, and will adjust automatically when powered on.\""),
    }
    category:entry {
        id = "exosuit_guide_management",
        text = ccb.content.text("\"Part Three: Activation and Management.  On activation, the pilot will be asked to choose between 'Manage Exosuit Modules' or 'Turn On'. Selecting, 'Enter', the option to Manage Exosuit Modules will display a list of the exosuit frame's module slots, which are a combination of compartments for mounting protective plating and hardpoints.  Selecting an item, 'Enter', will show options based on the slot selected.  An empty slot will prompt the pilot to select an available appropriate module to load into that slot.  Selecting an occupied module will prompt the pilot to unload the slot, unload/reload the module (when appropriate), or swap the module with another.  Modules can be manually activated through this menu as well.\""),
    }
    ccb.content.add(category)
end
