local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates

ccb.content.define_dialogue_topic {
    id = "TALK_EXODI_INTERCOM_AUTODOC_B",
    line = {
        when = predicates.handler("dlg_cond_exodi_intercom_autodoc_b_line"),
        yes = ccb.content.text("&The intercom clicks off and there is a long moment of silence, before it clicks back on again with a new person on the other end.  \"Yes, hello.  Right.  Yes.  Indeed, we have been able to reconstruct the automatic medical device.  Thanks to your efforts, and those of other contractors and Hub scientists, we now understand how the Exodii use neural interfaces to control their mechanical bodies.  We have drawn on that work to develop a new interface for our existing CBM technology.  You can find a new, public medical suite across the street, in the old basement of the weather station - you should be able to find the stairs just inside the entrance.  Please feel free to make use of its services.  As previously discussed, we would like to invite you to join our new program, where select mercenaries will be allowed to field test new cybernetic enhancements.  Doctor Stevens at the facility will give you more information.  In fact, as a reward for your service, we are prepared to install this new interface and its supporting equipment at no charge.\""),
        no = {
            when = predicates.handler("dlg_cond_exodi_intercom_autodoc_b_no_2"),
            yes = ccb.content.text("Our newest project will be ready for field testing within days.  We suggest checking back regularly."),
            no = {
                when = predicates.handler("dlg_cond_exodi_intercom_autodoc_b_no"),
                yes = ccb.content.text("We expect the surgical suite to be ready in approximately one week."),
                no = ccb.content.text("The project is ongoing, and we expect it will take weeks or months until it is ready for testing.  We suggest you check back in next week."),
            },
        },
    },
}
