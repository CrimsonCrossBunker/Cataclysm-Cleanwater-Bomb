local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates

ccb.content.define_dialogue_topic {
    id = "BGSS_Sadie_STORY1",
    line = {
        joined = {
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_4"),
            yes = ccb.content.text("This feels like a good place to relax.  Want to play doctor with real scalpels?"),
            no = ccb.content.text("This might not be a very private place."),
        },
            ccb.content.text("  "),
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_6"),
            yes = ccb.content.text("This place is so boring.  We should take people and kill some drugs."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_2"),
            yes = ccb.content.text("Water water everywhere.  Let's go skinny dipping.  I bet you'll attract some leeches.  I need them for something I want to do to you.  It'll be so weird."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_3"),
            yes = ccb.content.text("I like it down here.  This reminds me of that time I was down in a place like this and someone creeped up behind me and hit me in the back of the head with a shovel.  *shiver*  It still gives me goosebumps."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_8"),
            yes = ccb.content.text("I love nature.  It smells so good out here, like living things growing and multiplying and dying and returning from the dead with horrifying new powers and trying to slowly rip us apart and eat us.  It brings back really happy memories for me."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_7"),
            yes = ccb.content.text("I love swampy places like this.  The smell of the pussy willows, the sound of the crickets, the giant mutant mosquitoes hungry for our blood.  It's like we're in a sexy vampire romance novel."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined"),
            yes = ccb.content.text("What a beautiful facility.  I bet they have all kinds of lovely toys to play with.  We should kill everyone here and do some creative self-experimentation."),
            no = "",
        },
            {
            when = predicates.handler("dlg_cond_bgss_sadie_story1_joined_5"),
            yes = ccb.content.text("Ooh, it's like a murder mystery here.  Are we the murderers, the murdered, or the mystery?"),
            no = "",
        },
        },
    },
    replies = {
        {
            text = ccb.content.text_without_extraction("<done_conversation_section>"),
            next_topic = "TALK_FRIEND",
        },
        {
            text = ccb.content.text_without_extraction("<end_talking>"),
            next_topic = "TALK_DONE",
        },
    },
}
