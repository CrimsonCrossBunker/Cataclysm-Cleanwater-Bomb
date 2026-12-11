local ccb = require("ccb")
local predicates = ccb.content.dialogue_predicates

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_intro",
    line = {
        when = predicates.handler("dlg_cond_exodii_merchant_mission_2_intro_line_2"),
        yes = {
            joined = {
                ccb.content.text("Well an surely, fruit gum!  How'd ye be twigged by a pop-an-squeak?  Or as y'r tassed, a treasure hunt?  'Tis a store-cabin, mayhap the likes you've seen.  This'n be older'n most, clade o' iron and crete-stone.  Abreast the ceil, high atop, there be a steely jut, piercin' the heavens.  In times ordinary, Great Grey could call out and screed the jut, kennit, and send aloft an escolt to razz 'er.  Oft times, the jut is wibbled on the wobble, an' it be coals'n coke.  Ol' Rubik can give you'n a dandy to pop 'er back aloft, and that's a fig and a fiddle."),
                ccb.content.text("\"\n\n[TRANSLATE:] \""),
                ccb.content.text("We are unable to locate one of our warehouses since the last jump.  We would need you to go find it and reactivate its locator"),
            },
        },
        no = {
            when = predicates.handler("dlg_cond_exodii_merchant_mission_2_intro_no_talked_to_hub_2"),
            yes = {
                joined = {
                    ccb.content.text("Well an surely, fruit gum!  How'd ye be twigged by a pop-an-squeak?  Or as y'r tassed, a treasure hunt?  Mayhap this be a chance to show y'self a true, for Rubik's got sommat to ask yet again.  The way o' the Exode is t'shimmy an' wobble, an' on thislike wobble, a few bits wobbled off, kennit?  'Tis rightful common, alack.  One such is hidden for our escolts an' our screeds.  Mayhap as y'know the lands, ye'd have a see of it?  Aye, ye kennit well.  'Tis a store-cabin, mayhap the likes you've seen.  This'n be older'n most, clade o' iron and crete-stone.  Abreast the ceil, high atop, there be a steely jut, piercin' the heavens.  In times ordinary, Great Grey could call out and screed the jut, kennit, and send aloft an escolt to razz 'er.  Oft times, the jut is wibbled on the wobble, an' it be coals'n coke.  Ol' Rubik can give you'n a dandy to pop 'er back aloft, and that's a fig and a fiddle."),
                    ccb.content.text("\"\n\n[TRANSLATE:] \""),
                    ccb.content.text("We are unable to locate one of our warehouses since the last jump.  We would need you to go find it and reactivate its locator"),
                },
            },
            no = {
                when = predicates.handler("dlg_cond_exodii_merchant_mission_2_intro_no_exodii_knows_hub01_2"),
                yes = {
                    joined = {
                        ccb.content.text("Well an surely, fruit gum!  For an' such as ye've done us a good.  How'd ye be twigged by a pop-an-squeak?  Or as y'r tassed, a treasure hunt?  'Tis a store-cabin, mayhap the likes you've seen.  This'n be older'n most, clade o' iron and crete-stone.  Abreast the ceil, high atop, there be a steely jut, piercin' the heavens.  In times ordinary, Great Grey could call out and screed the jut, kennit, and send aloft an escolt to razz 'er.  Oft times, the jut is wibbled on the wobble, an' it be coals'n coke.  Ol' Rubik can give you'n a dandy to pop 'er back aloft, and that's a fig and a fiddle."),
                        ccb.content.text("\"\n\n[TRANSLATE:] \""),
                        ccb.content.text("We are unable to locate one of our warehouses since the last jump.  We would need you to go find it and reactivate its locator"),
                    },
                },
                no = {
                    joined = {
                        ccb.content.text("Well an surely, fruit gum!  How'd ye be twigged by a pop-an-squeak?  Or as y'r tassed, a treasure hunt?  'Tis a store-cabin, mayhap the likes you've seen.  This'n be older'n most, clade o' iron and crete-stone.  Abreast the ceil, high atop, there be a steely jut, piercin' the heavens.  In times ordinary, Great Grey could call out and screed the jut, kennit, and send aloft an escolt to razz 'er.  Oft times, the jut is wibbled on the wobble, an' it be coals'n coke.  Ol' Rubik can give you'n a dandy to pop 'er back aloft, and that's a fig and a fiddle."),
                        ccb.content.text("\"\n\n[TRANSLATE:] \""),
                        ccb.content.text("We are unable to locate one of our warehouses since the last jump.  We would need you to go find it and reactivate its locator"),
                    },
                },
            },
        },
    },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_intro",
    line = { joined = {
        ccb.content.text("Them as offer as can, an it be so.  How'd ye be twigged by a quick an' round, a nice escoltin' out to a place sommat of curiosity?  Aye, there's summat the old Scythy been larkin' up Rubik's tailpipe.  B'ain't tass right for a clanker like this'n, but a pop-an-work like you'n, maybe well and suited."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Just because you asked, I think we can work something out.  Yes, the Scythean has been bugging me about something.  It's not something a cyborg like me can do, but a mercenary would probably fit the bill."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_explain",
    line = { joined = {
        ccb.content.text("Hat ye kennt our great clanks an' stompers?  There be many a thing we can do right good, but for the supple an' smooth, we b'ain't.  Wish'n we to make a meet-cute, must we first lay out the hempen mats."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Have you seen our big stompy quads?  There's a lot of things we're good at, but sneaky and subtle we aren't.  If we want a meet cute, first we've got to lay out the hempen mats."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_intro1",
    line = { joined = {
        ccb.content.text("It be a right coddle to yark, but ol' Rubik'll do as can.  Them as we send a'far, what I'd assert as 'escolts'… explorers?  They's escolted a place with a mite o' promise, an I'm ken.  A wall o' crete-stone, abreast a rattlin' clunker… a 'bunker'.  Not so odd in a deadlands alas, but this'n gots the comin's and goin's.  Sommat's still in there, an' ol' Rubik wonders who.  Be they friend or foe?  What say ye t'helpin' with a mite o' escoltin' y'self?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("It's a bit hard to explain, but I'll do my best.  The forces we send far out, what I'd call 'escolts'… explorers?  They've scouted a place with a bit of promise, as far as I can tell.  A wall of concrete around a bunker.  That's not so odd in a place like this, but this one has people coming and going.  There's something still in there, and I wonder who.  Are they friendly or not?  What would you think about doing some scouting yourself?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_intro2",
    line = { joined = {
        ccb.content.text("No, me fruit gum, no!  Make no contact, y'ken?  This be covert.  If ye kennit be safe, traipse along an' for a kennabout, but upon the chimes, speak none and tarry little."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("No, my friend, no!  Don't make contact, understand?  This is a covert op.  If you see that it's safe you can go in closer and look around, but for goodness' sake, don't talk to anyone and don't linger."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_intro3",
    line = { joined = {
        ccb.content.text("Them as we've escolted seems a fair kin, an' we've eyed a scav or two wanderin' the premise unscathed.  If'n the scavs o' the dust can make it in an' out, so should ye be."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Our scouts have seen people who look like you wandering in the area safely.  If the scavengers can make it in and out, you should be fine."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_pay_skeptic",
    line = { joined = {
        ccb.content.text("Rightly a trig barter, an I'm ken.  By ol' Rubik's word, on your saintly march home, for you'll have the pick of the bright and steelies roun' ol' Rubik's shop, choice o' your own finely.  What say?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("I didn't know you'd be such a hard bargain!  Tell ya what, when you come back, I'll let you in on some of these fancy knick-knacks."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_pay_nice",
    line = { joined = {
        ccb.content.text("Ah, 'tis a fine spark.  F'r a switch an' clock, ol' Rubik can share y'like o' these bright and steelies roun' the shop, choice o' your finely.  What say?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("That's quite the spirit!  For an exchange, I'll give you some of these shiny tools, whatever you want.  How's that sound?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_met_hub",
    line = { joined = {
        ccb.content.text("Ah, would ye be willin' ta yark with me about it?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Ah, would you be willing to tell me about it?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_1_complete",
    line = { joined = {
        ccb.content.text("'Tis a fine an' dandy!  What can ol' Rubik stand ye for, then?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("That's great!  What would you like as payment?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_clarify",
    line = { joined = {
        ccb.content.text("A jut be a long, thin post, kennit.  The store-cabin be made o' con-crete an' rusty iron, and atop it be a glintin' post.  The post be broken, I'd razz.  Turnt off.  Rubik's got a tool for you to pop, make it turnt on."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("A jut is a long, thin pole.  The warehouse is made of concrete and rusty iron, and atop it there's a glistening pole.  The pole is broken, turned off.  I got a tool for you to turn it back on."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_intro1",
    line = { joined = {
        ccb.content.text("Just so.  'Tis like yarkin' fit f'r me beloved jaryi, y'kennit so fine.  What say you?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Exactly.  This is some talking fit for my beloved jaryi.  What do you think?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_jaryi",
    line = { joined = {
        ccb.content.text("Ha, not callin' y'me jaryi.  Jaryi be the mother-twice.  'Tis but a King's Landing assert f'r a grandmother, Rubik's makin' a chestnut at ye."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("No, I'm not calling you jaryi.  Jaryi is my mother's mother.  It's a King's Landing word for a grandmother, I'm making a little joke at you."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_jaryi2",
    line = { joined = {
        ccb.content.text("Right so, a fine notice.  Rubik's mother-twice, she were a woman o'th'old kind.  And were her mate, and Rubik's father-twice.  Rubik's father-mother, she were a gran, a fitty bit of ol' London-Town, right so, but Rubik had a jaryi and a taita and a tamoi.\" Rubik's voice goes distant for a moment.  \"An' they was all there, right to the end.  Standin' by, we were, one and all.\" They pause, then seem to snap back.  \"No time for stories, kennit?  Back to the here an' now."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("That's right, I did.  My mother's mother was a woman of the old kind, and so was my father's father.  My father's mother, she was a grandma, a little piece of old London-Town, but I had a jaryi and a taita and a tamoi (these are words for grandparents in a guarani dialect).  They were all there, right to the end.  Standing by, we were, one and all.  No time for stories, though.  Back to the here and now."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_explain",
    line = { joined = {
        ccb.content.text("'Tis a gull's errand, with narry a sign.  Our stompers cannot cover each squarrel, and they've many a dropsy to search.  This'n be a right easy spot for keen eyes, so mayhap your sameworlds can be of a snap."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Without any indication of its location, there's too much ground to cover, and we have many other things to look for.  This one is pretty easy to see, so maybe some of the locals can help find it."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_find",
    line = { joined = {
        ccb.content.text("That's be for your assert, an I'm ken.  If ol' Rubik could find 'er, us'n'd send out the stompers.  For a yark an' a lark, though, couldst ask another of your sameworld?  Mercants or traveler-such?  It be a fine slick to a local guide."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("that's up to you, I think.  If I could find it myself, I'd send quads out there.  Maybe it would be worth asking around to other survivors?  Seems like a good job for a local guide."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_complete",
    line = { joined = {
        ccb.content.text("Aye?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Aye?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_complete_double_crossed_truth",
    line = { joined = {
        ccb.content.text("*looks you up and down, sizing you up fully before speaking in a matter-of-fact tone.  \"Alas and alack.  A pop-an-work you'n be, a pop-an-work you'n do.  Now, ye remember this… the Exodii remembers, aye?\""),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Alas.  You're a mercenary, so you'll act like a mercenary.  But you better remember that the Exodii also remember."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_ExodiiFrame_no",
    line = { joined = {
        ccb.content.text("No.  Too mighty an ask, and we can't spare the steelies.  I'll give ye a lump'a'ice.  Keep up the work, n' mayhaps somethin' changes one'a these days."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("No.  That's too much to ask, and we can't spare the materials.  I'll give you some advice.  Keep up the good work, and maybe I'll change my mind one day."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_2_ExodiiFrame_yes",
    line = { joined = {
        ccb.content.text("Hm.  A mighty ask on a mighty ask.  Ye certainly got the disposition, but you sure you wanna be cut inta' this crowded space?\"  Rubik taps their metal torso.  \"You sure ya' lump is screwed on tight?  This isn't like the bright'n'steelies on offer.  No goin' back.  And ye best be happy with the amount'a power you can generate.  This'ere needs contant power.  Without power, yer good as dead.  The power storage units?  Fer a case this'n kind, one'a the power storage units buys you a little-less'an an hour of walkin'.  Less for scrappin' and scramblin'.  Nothin's easy about it.\""),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Hm.  That's a really big ask.  You seem to be the sort of person who would ask for this kind of thing, but are you certain you want to be permanently attached to this suitcase?  You sure you're thinking clearly?  This isn't like the CBMs I sell.  There's no going back.  And you better be able to produce enough power.  These need constant power.  Without it, you're as good as dead.  For a Cyberframe like mine, one power storage unit will last less than an hour of walking.  Less if you're fighting or running.  It's not an easy life."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_intro",
    line = { joined = {
        ccb.content.text("Ye mind that bunker ye ferreted fer us'n?  Turns they be no kindly folk.  Us'n learned one o'their scavs keep'n a second hall, an' we reckon an escolt we lost be held fast inside.  One kin t'me - Exodii - much metal, deep red shell, hard t'miss.  Torture'n the like - bad if tassed this'n.  If ye can fetch 'em back pop-n-work-like, us'll pay ye right handsome."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Do you remember that bunker you found for us?  Well, turns out they're not so friendly.  We found out one of their people is running some sort of workshop, and we think that an explorer we lost is being held inside.  They're Exodii like me - lots of metal, not easy to miss.  I think they're being tortured, at the least.  If you, a mercenary, can recover them, we'd pay handsomely."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_explain",
    line = { joined = {
        ccb.content.text("Ol' Rubik don't want'n 'em kennin' us'n be involved.  Folk o' this kind we've spied in otherlands, an' we ken it be perilous t'let 'em learn o'er much about us'n."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("I don't want them to know we are involved.  We've seen people like this in other otherlands, and we know it's dangerous to let them know too much about us."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_advice_dead",
    line = { joined = {
        ccb.content.text("If that be the case, fetch back the proof ya' can.  Any piece'o'their frame will do, but I'd prefer all of it.  Deep red color.  Hard t'miss."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("If that's the case, just bring back proof.  We know them well, so any part of their frame will do.  It's a deep red color.  Hard to miss."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_complete",
    line = { joined = {
        ccb.content.text("&Rubik sighs, takes the head, stares at it for a moment, then sets it gently down on the counter.  They then reach below the counter and take out three clear plastic bags, each containing a different cybernetic module.  \"Ye've done us'n a true service, so as us'n promised, take one o' these dandies as true reward.  Which'll it be?  As y'like."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("You've done us a real service.  As promised, you can take one of these bionics as reward.  What would you like?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_ExodiiFrame_no",
    line = { joined = {
        ccb.content.text("No.  As ye' can see, us'n can't spare the steelies.  Too much to danger."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("No.  As you can probably see, we can't spare the parts.  Too much risk these days."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_3_ExodiiFrame_yes",
    line = { joined = {
        ccb.content.text("Hm.  A mighty ask on a mighty ask.  Ye certainly got the disposition, but you sure you wanna be cut inta' this crowded space?\"  Rubik taps their metal torso.  \"You sure ya' lump is screwed on tight?  This isn't like the bright'n'steelies on offer.  No goin' back.  And ye best be happy with the amount'a power you can generate.  This'ere needs contant power.  Without power, yer good as dead.  The power storage units?  Fer a case this'n kind, one'a the power storage units buys you a little-less'an an hour of walkin'.  Less for scrappin' and scramblin'.  Nothin's easy about it.\""),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Hm.  That's a really big ask.  You seem to be the sort of person who would ask for this kind of thing, but are you certain you want to be permanently attached to this suitcase?  You sure you're thinking clearly?  This isn't like the CBMs I sell.  There's no going back.  And you better be able to produce enough power.  These need constant power.  Without it, you're as good as dead.  For a Cyberframe like mine, one power storage unit will last less than an hour of walking.  Less if you're fighting or running.  It's not an easy life."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_intro",
    line = { joined = {
        ccb.content.text("&Rubik lets out a rather comfortable chuckle from their speakers, and slaps their robotic belly.  \"Well, well, things are goin' swell.  Us'n've started right an' proper jelly, and not wi' just you neither.  By the by we've come ken of some monicks themselves the \"Free Merchants,\" as it were.  Lots'o'scrap.  Stuff we like and need.  Need us a person'o'this'land t'parlay with'em, see if mayhap we can set up finer trade betwixt, for the good hours in the sun we've left here, 'least.  Us'nlll stand ye a mighty tidy reward for introductions.  What say, fruit gum?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Well, as it were, things are going well.  In fact, we've started doing some good deals, and not just with you.  And we've become aware of a group that calls themselves the Free Merchants.  We need a human from this earth to talk to them, so that maybe we can set up some more organized trade, with the time we have left on this rock.  We're willing to pay you to make introductions.  Interested?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_who",
    line = { joined = {
        ccb.content.text("Mongers holed up in some great clunk of a buildin'.  Proper traders, far as ol' Rubik can tell.  To run a caravan so soon past the dyin'o'the'world, that speaks a mite to their grit an' know-how, but mayhaps it'd be wise to keep one eye sharp, too.  Keen as a tack, but maybe slippery ta'boot.  Either way, they be ain't secret.  Not hidin' behind crete n' iron like the bunker-folk.  So that's a fair mercy."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Merchants held up in some sort of large building.  They're proper traders as far as I can tell.  To have caravans so soon after the end times speaks something to their ingenuity, but maybe should also inspire caution.  They're smart, but maybe conniving.  Either way, they're not secretive like that bunker, so that's good"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_explain",
    line = { joined = {
        ccb.content.text("Well an' surely, some folk'll take a mightly long squint at the bright'n'steelies on me an' feel a MITE uneasy, aye?  And rightly so, an I'm ken.  Might even reckon us kin'o'the Enemy.  But you?  By their reckonin', yer ordinary.  Normal.  Regular clap.  Gives us a finer chance, I'd razz."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Well, I think it's obvious that someone people might be intimidated by our cybernetic enhancements. Rightfully so.  Might even think we're part of the Enemy.  You, though?  Normal, by their standards.  I think we stand a better chance."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_explain_cyborg",
    line = { joined = {
        ccb.content.text("Well an' surely, these days ye an' ol' Rubik look near alike, what with the whole cyborgin' an' all.  But ye parley THEIR, or rather YOUR Anglic, not mine.  Less chance they wrongly ken us for mates o' the Enemy or summit."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Well, correct, these days we look a lot alike, being cyborgs and all.  But you speak normal English for this Earth, not Anglic like me.  Lower chance they mistake us for the Enemy, or something like that."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted",
    line = { joined = {
        ccb.content.text("Aye, alright.  Good.  I'll give ye a chitchat - a talk-rad talk-vid.  Take it t'them, make the introductions, and mayhaps lend a mite o' translating, now ye've hopefully started kennin' ol' Rubik's yark."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Excellent.  I'll give you a radio.  Take it to them, make introductions, and help me with translating, now that you've hopefully starting to understand me."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted_0-2",
    line = { joined = {
        ccb.content.text("Keep keen.  We chose ye' cause ye' speak their Anglic.  But ol' Rubik knows yer' no parley barley.  Beyond that, well… let's call this an experiment in optimism.  Go easy, aye?  Five minutes'o polite conversation an ye'll exceed expectation.  Try not t'cause any real problems, aye?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Remember, we picked you because you speak this Earth's English.  But I know you're no negotiator.  Beyond that, well, our expectations are low.  No offense.  Take it slow.  Five minutes of polite conversation will exceed my expectations.  Try not to cause any sort of real problems, please?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted_3-4",
    line = { joined = {
        ccb.content.text("Remember yer a trader not a threater.  If folk back away, try smilin'.  If they don't like that, stop.  Ye' got a pinch of sense.  Follow it.  Try not t'cause any incidents, aye?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Remember, you're introducting traders, not making threats.  If they start backing away while taking, try smiling.  If that makes it work, stop smiling.  You've clearly got some sense.  Follow it.  Try not to cause any incidents."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted_5-6",
    line = { joined = {
        ccb.content.text("Ye've decent enough people-sense.  Better'an most scavvers.  Keep the yark friendly, don't menton the Enemy, an' try not t'promise anything too expensive, aye?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("You're good enough with people.  Better than most surivivors.  Keep it friendly, don't mention the Enemy, and don't make expensive promises, please."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted_7-8",
    line = { joined = {
        ccb.content.text("Got more faith'in'ye than Ol' Rubik mayhaps should.  If these Free Merchants leave thinkin' us'n are respectable traders instead'a vagabonds, ol' Rubik'll owe ye a favor.  And I don't say that lightly, aye?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("I can tell you're good at this, and I trust you more than I should.  If you get us a good deal, I'll owe you."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_4_accepted_9-10",
    line = { joined = {
        ccb.content.text("&\"Tell ye' true, I often forget ye're a scavver and not some sorta' treat-an'-sweety.  Do try not t'negotiate a bettter deal than ol' Rubik woul've got 'imself, aye?\"  Rubik chuckles."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("I know you're good at this.  Sometimes I forget you're just a survivor, and not some sort of diplomat.  Try not to do better than I would do, yeah?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_String_Dimension_Exodii_Mission_Offer1",
    line = { joined = {
        ccb.content.text("All dead, eh?  A sorry shame.  Ahh, but, might I tempt ye with a pop-n-work's bond t'fetch us'n more ken?"),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("All dead.  That's a shame.  Could I interest you in a mercenary contract to get me some more information on this place?"),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_String_Dimension_Exodii_Mission_Offer2",
    line = { joined = {
        ccb.content.text("If ye wend back that way, escolt fer some manner o' terminal, computer, the like.  Ye mayhap upon one wi' a jack fer this contraption.\"  Rubik pulls out a small, scrap metal device that looks like an otherworldly USB drive.  \"If ye set it in, an' it takes, an' the node strayed not o'er far from us'n, it should draw down a trove o' vital reckonin' we can make use of.  Do this fer me, an' us'll pay ye right handsome."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("If you can find your way back to that place, look all over for some sort of terminal or computer.  You may or may not find one with a plug for this contraption.  If you plug it in, and it works, and the Exodii there aren't too diverged from us, it should download lots of important data we can use.  Do this for me, and I'll reward you handsomely."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_String_Dimension_Exodii_Mission_Accepted",
    line = { joined = {
        ccb.content.text("&Rubik hands you the device and nods.  \"Good fortune.\""),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("&Rubik hands you the device and nods.  \"Good luck.\""),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_mission_string_dimension_ExodiiFrame_yes",
    line = { joined = {
        ccb.content.text("Hm.  A mighty ask on a mighty ask.  Ye certainly got the disposition, but you sure you wanna be cut inta' this crowded space?\"  Rubik taps their metal torso.  \"You sure ya' lump is screwed on tight?  This isn't like the bright'n'steelies on offer.  No goin' back.  And ye best be happy with the amount'a power you can generate.  This'ere needs contant power.  Without power, yer good as dead.  The power storage units?  Fer a case this'n kind, one'a the power storage units buys you a little-less'an an hour of walkin'.  Less for scrappin' and scramblin'.  Nothin's easy about it.\""),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Hm.  That's a really big ask.  You seem to be the sort of person who would ask for this kind of thing, but are you certain you want to be permanently attached to this suitcase?  You sure you're thinking clearly?  This isn't like the CBMs I sell.  There's no going back.  And you better be able to produce enough power.  These need constant power.  Without it, you're as good as dead.  For a Cyberframe like mine, one power storage unit will last less than an hour of walking.  Less if you're fighting or running.  It's not an easy life."),
    } },
}

ccb.content.define_dialogue_topic {
    id = "TALK_EXODII_MERCHANT_ANUS_FETICK_ALT",
    line = { joined = {
        ccb.content.text("Mayhap ye bringin' us a nip o' good tea.  Not 'tea', o'course.  I'm yarkin dockside Anglic here.  Us means the stuff what puts y'to sleep f'r a chirurgery.  The Great Grey says y'r assert for it is 'anus fetick'.  You bring us a thousand unit of 'anus fetick', us'll fix'n ye up with a wire an' a tiff."),
        ccb.content.text("\"\n\n[TRANSLATE:] \""),
        ccb.content.text("Maybe you could bring us a bit of good tea.  Not literally 'tea' of course.  That's my Anglic street slang.  I mean the stuff that puts you to sleep for surgery.  The Great Grey says your word for it is 'anesthetic'.  You bring us a thousand units of anesthetic, we'll fix you up with a wire and everything."),
    } },
}
