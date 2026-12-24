local ccb = require("ccb")

return function(add_snippets)
    add_snippets("target_practice_common", {
        ccb.content.text("You control your breath to keep your aim steady."),
        ccb.content.text("You pull the trigger slowly, feeling the different stages of the trigger."),
        ccb.content.text("Your focus sharpens, and you can feel the hammer fall before you feel the recoil of the round."),
        ccb.content.text("You try a different grip for a bit, before deciding it's uncomfortable."),
        ccb.content.text("You picture a zombie as you fire."),
        ccb.content.text("You grip the firearm a bit tighter this time."),
    })
    add_snippets("target_practice_novice", {
        ccb.content.text("You hesitate as you pull the trigger, moving your aim off-target."),
        ccb.content.text("The sound startles you, and you almost drop your gun."),
        ccb.content.text("You hear a click.  You forgot the safety."),
    })
    add_snippets("target_practice_spinner", {
        ccb.content.text("You track the spinning target, gauging the best moment to shoot."),
        ccb.content.text("The target spins chaotically, making it harder to strike.  This is harder than it seems."),
        ccb.content.text("You attempt to land several hits on the same side of the spinner targets in one go."),
    })
    add_snippets("target_practice_coaching_beginner", {
        ccb.content.text("%s explains to you how to properly use the sights."),
        ccb.content.text("%s demonstrates to you how to handle a weapon without hurting yourself."),
        ccb.content.text("%s shows you how to grip the weapon."),
        ccb.content.text("%s shows you how to position your body properly."),
        ccb.content.text("%s points out that you're flinching before the shot, pushing the gun downwards in anticipation."),
        ccb.content.text("%s points out that you tense up too much before taking a shot, and explains how confidence affects accuracy."),
        ccb.content.text("%s explains how to aim with both eyes open."),
        ccb.content.text("%s describes situations wherein single-eye shooting is the preferable option."),
        ccb.content.text("%s demonstrates how to quickly draw your gun."),
    })
    add_snippets("target_practice_coaching_advanced", {
        ccb.content.text("%s points out slight inconsistencies in your stance."),
        ccb.content.text("%s suggest improvements for using the sights."),
        ccb.content.text("%s applauds your recoil management."),
        ccb.content.text("%s commends the speed at which you ready your weapon, while noting subtle redundancies in your moves."),
    })
    add_snippets("<card_tarot_any>", {
        { ccb.content.text_without_extraction("<card_major_arcana>"), 22 },
        { ccb.content.text_without_extraction("<card_minor_arcana>"), 56 },
    })
    add_snippets("<card_major_arcana>", {
        ccb.content.text("The Fool"),
        ccb.content.text("The Magician"),
        ccb.content.text("The High Priestess"),
        ccb.content.text("The Empress"),
        ccb.content.text("The Emperor"),
        ccb.content.text("The Hierophant"),
        ccb.content.text("The Lovers"),
        ccb.content.text("The Chariot"),
        ccb.content.text("Strength"),
        ccb.content.text("The Hermit"),
        ccb.content.text("Wheel of Fortune"),
        ccb.content.text("Justice"),
        ccb.content.text("The Hanged Man"),
        ccb.content.text("Death"),
        ccb.content.text("Temperance"),
        ccb.content.text("The Devil"),
        ccb.content.text("The Tower"),
        ccb.content.text("The Star"),
        ccb.content.text("The Moon"),
        ccb.content.text("The Sun"),
        ccb.content.text("Judgement"),
        ccb.content.text("The World"),
    })
    add_snippets("<card_minor_arcana>", {
        ccb.content.text("The <card_rank> of <card_suit_tarot>"),
    })
    add_snippets("<card_suit_tarot>", {
        ccb.content.text("Wands"),
        ccb.content.text("Cups"),
        ccb.content.text("Swords"),
        ccb.content.text("Pentacles"),
    })
    add_snippets("<card_rank>", {
        ccb.content.text("Ace"),
        ccb.content.text("Two"),
        ccb.content.text("Three"),
        ccb.content.text("Four"),
        ccb.content.text("Five"),
        ccb.content.text("Six"),
        ccb.content.text("Seven"),
        ccb.content.text("Eight"),
        ccb.content.text("Nine"),
        ccb.content.text("Ten"),
        ccb.content.text("Page"),
        ccb.content.text("Knight"),
        ccb.content.text("Queen"),
        ccb.content.text("King"),
    })
    add_snippets("<triffid_harvest>", {
        ccb.content.text("The bark of this \"plant\" has a bark like texture, but is more leathery in consistency."),
        ccb.content.text("The smell emanating from the creature when you dissect it reminds you of vegetables."),
        ccb.content.text("The monster's sap is sticky and somewhat greenish."),
        ccb.content.text("While outwardly plant like, the creature's muscles look surprisingly similar to those of normal animals."),
        ccb.content.text("Thick fibers are found throughout the body of the creature.  Perhaps they serve a scaffolding purpose similar to that of (very flexible) bones."),
        ccb.content.text("The creature's whip like sting drips from poison.  You take extra care not to accidentally scratch yourself on it."),
        ccb.content.text_without_extraction("<triffid_harvest>"),
        ccb.content.text_without_extraction("<triffid_harvest_deeper>"),
        ccb.content.text("<triffid_harvest>  <triffid_harvest_deeper>"),
    })
    add_snippets("<triffid_harvest_deeper>", {
        ccb.content.text("The creature appears to have a vascular system vaguely similar to those of animals, with a branching network of vein, although the organization is unfamiliar."),
        ccb.content.text("You find what you think is a heart, although it doesn't look like any configuration you know of from Earth.  In fact, you find four hearts, each seemingly supporting a lateral quarter of the body."),
        ccb.content.text("A sac connected to the sting is filled with some fluid.  Might it perhaps have some useful properties?"),
        ccb.content.text("While the roots of the plant creature contain muscles and veins, they also contain finer networks indicating a use for nutrient uptake when the roots are lodged into the soil."),
        ccb.content.text("At the top of the creature you find what you assume is a brain, although it seems to employ quadrilateral symmetry and thus is shaped and organized completely differently from that of terrestrial versions."),
    })
    add_snippets("valentine", {
        { id = "valentine_1", text = ccb.content.text("There is a picture of a kitten pouncing; blood faintly drips from its claws.  \"I'd kill!  For you to be my valentine.\"") },
        { id = "valentine_2", text = ccb.content.text("A police robot stalks between office cubicles while an indistinct person hides under a desk.  \"Don't hide from love!\"") },
        { id = "valentine_3", text = ccb.content.text("A picture of a bloody steak.  \"My love can feed you.\"") },
        { id = "valentine_4", text = ccb.content.text("A rustic campground at night lit by a campfire.  \"We should go away together.  Where no one can find us.\"") },
        { id = "valentine_5", text = ccb.content.text("A girl with a giant spoon stirs a cauldron with a boy inside and a fire below.  \"You suit my taste just right, Valentine\"") },
        { id = "valentine_6", text = ccb.content.text("A person stepping out from the forest.  \"Don't be afraid, it's me, your valentine!\"") },
        { id = "valentine_7", text = ccb.content.text("A building that says 'Crematorium' on it.  \"Ashes to ashes, dust to dust, show me a Valentine, that I can trust\"") },
        { id = "valentine_8", text = ccb.content.text("A popular RPG character.  \"We should adventure together.\"  In the background, a village in flames.") },
        { id = "valentine_9", text = ccb.content.text("A picture of a room that looks like your bedroom.  \"I can't wait to see you again, Valentine.  Sweet dreams.\"") },
        { id = "valentine_10", text = ccb.content.text("A girl smiles into the camera.  Behind her a house is on fire.  \"I'm burning, I'm burning, I'm burning for you, my valentine!\"") },
    })
    add_snippets("Vitrifaction_Threshold", {
        ccb.content.text("You arrive at the farmhouse, after what feels like an eternity.  It's not quite what you were expecting, but it's very peaceful."),
    })
    add_snippets("Vitrifaction_Blocked", {
        ccb.content.text("There's nothing that way but a plane of featureless black."),
    })
    add_snippets("Vitrifaction_Ambient_1", {
        ccb.content.text("With all this glass, you expected it to be brighter here.  It's not.  That's okay, it would have hurt your eyes otherwise."),
        ccb.content.text("A gust of wind blows across the farm.  Glass chimes in the breeze."),
        ccb.content.text("You are suddenly very aware of your heartbeat, but only for a moment."),
        ccb.content.text("The glass around you isn't sparkling; it doesn't reflect.  The glimmers that cross it in the corner of your eye are your imagination."),
        ccb.content.text("It's very cold here."),
        ccb.content.text("You didn't realize there had been an ache at the base of your neck all day until just now, when you notice it's gone."),
        ccb.content.text("There's nothing here, really.  How long has it been since you've felt truly safe?"),
        ccb.content.text("You find yourself wondering what the glass tastes like.  You're ashamed of the thought."),
        ccb.content.text("The glass is solid under your feet.  It supports you completely, but the feeling of it under your feet is dull, somehow."),
        ccb.content.text("You can't see it's light, but you know the sun is there.  It's the same perfect black as the rest of the sky."),
        ccb.content.text("You are seized with a brief desire to smash something, anything.  You don't know why you'd think such an unseemly thing.  It doesn't feel at all like you."),
    })
    add_snippets("Vitrifaction_Ambient_2", {
        ccb.content.text("The edges of the glass are very sharp.  But that is the nature of glass.  Isn't it?"),
        ccb.content.text("You think, for a moment, that you might start flying.  You don't, but it doesn't trouble you much."),
        ccb.content.text("Somewhere, inside a ribcage, something is beating very fast.  Something about that strikes you as very funny."),
        ccb.content.text("How long has it been since you blinked?  It probably doesn't matter."),
        ccb.content.text("You spend a moment looking at your reflection in the glass.  What a nice smile you have!"),
        ccb.content.text("How very smooth it all is.  Even the sharp parts; especially the sharp parts.  Pristine, and perfect."),
        ccb.content.text("You're so glad you decided to visit."),
        ccb.content.text("You were shivering, a little bit ago.  It's stopped now.  You must have warmed up."),
        ccb.content.text("Everything seems so much more real than usual.  It's all right there.  Reach out; touch it."),
        ccb.content.text("The place you left behind was much worse than this.  All noise and uneven edges."),
        ccb.content.text("Perhaps you should rest?  The furniture here is all hard glass, but you're sure it won't trouble you.  You can't imagine anything hurting, here."),
    })
    add_snippets("Vitrifaction_Ambient_3", {
        ccb.content.text("The people here are so kind.  Their smiles are so bright."),
        ccb.content.text("Everything here is in its proper place.  Except you.  But there's still time."),
        ccb.content.text("Some of the dust is blown up into a thick cloud.  You take a deep lungful; it's like incense, but cleaner."),
        ccb.content.text("Your teeth are the best part of you, really."),
        ccb.content.text("Before you decided to visit, you might have thought you were feeling pain.  How silly you were!"),
        ccb.content.text("It feels like your ribs are finally able to tuck inwards, where they belong, now that all that mess and noise is settling down."),
        ccb.content.text("What a wonderful place.  What a wonderful place!"),
        ccb.content.text("You catch a glimpse of your hands.  They're all wrong.  They won't do at all.  Not all askew like this."),
        ccb.content.text("The glass is singing.  Or is that you?  No, it's both.  Your voices are beautiful together."),
        ccb.content.text("When you turn your head, you can hear the wet click of tendons in your neck.  How dreadful.  It won't be a problem, soon."),
        ccb.content.text("It would be a very good idea to lie down and close your eyes.  You could listen to the glass sing you to sleep."),
        ccb.content.text("Your head feels heavy on your neck, your arms heavy on your shoulders.  What an awful demand, to expect you to hold them up with a few strips of muscle.  You poor thing."),
        ccb.content.text("What a blessing it is, to be in a place without distractions like this.  What a joy, to think clearly for the first time in your life."),
    })
    add_snippets("Vitrifaction_Ambient_4", {
        ccb.content.text("You were thinking about leaving, before.  You don't remember why; the thought has been trimmed so neatly."),
        ccb.content.text("Stand straighter.  Straighter.  Not like that.  How will you ever fit in like that?"),
        ccb.content.text("The wind stirs the glass, and interrupts its melody with ugly noise.  You think you might like to kill the wind."),
        ccb.content.text("You remember thinking they were reflections.  You laugh, high and bright and perfect."),
        ccb.content.text("Your nerves are alight.  Not crackling like they were before; instead, perfect snaps, one two three one two three four."),
        ccb.content.text("You'd really like to sit down.  No, no, not that; and let your heavy head bow your spine?  Lying would be much better.  Lying flat."),
        ccb.content.text("There are so many parts of you that are wrong.  But that's not their fault.  Once they're clipped away and laid out, they'll all fit."),
        ccb.content.text("Every move you make, your bones crackle and pop.  They're getting closer.  How wonderful!"),
        ccb.content.text("Something somewhere is screaming.  Forcing air out of the nasty sacks in its chest.  You're so glad that's not you."),
        ccb.content.text("For the first time in your life, you are free of the ugly sound of your pulse in your ears.  How did you ever function, beaten down by that hideous rhythm?"),
        ccb.content.text("It's been quite a while since you had a thought.  Noticing that, itself, screeches unpleasantly in your cold, clear mind."),
    })
    add_snippets("Vitrifaction_Ambient_5", {
        ccb.content.text("You try to walk in time, one two three one two three four, but your legs aren't right.  They need to be fixed."),
        ccb.content.text("Something is pushing out from under your skin.  Taking the ugly mess away, to iron it flat."),
        ccb.content.text("You don't have enough edges.  You could fix that.  Right now.  Look; the glass is so sharp."),
        ccb.content.text("Don't let go of this.  Cling tighter.  No, tighter.  If it breaks, the pieces will be prettier anyway."),
        ccb.content.text("Look how well it all fits together.  Nice, neat lines.  The curves are the best; a million little lines and a million again."),
        ccb.content.text("Stop moving.  You're ruining it."),
        ccb.content.text("You can't cut well enough yet, but you're so close.  Smaller and sharper and cleaner, all of it."),
        ccb.content.text("Every motion shaves you down, finer and finer and finer and finer and finer and finer."),
        ccb.content.text("It's so selfish of you to keep yourself this ugly whole, when you could be so many perfect pieces."),
        ccb.content.text("You have brought pain to this place of peace; the pain of being incorrect.  It is awful of you.  But you are forgiven."),
        ccb.content.text("Such a rare and beautiful blessing, you have been given.  You are so grateful that you might cry, if you still needed that ugly function."),
        ccb.content.text("You've done so well!  You've been so patient, while you are being fixed.  This is why you were chosen for it.  You deserve it."),
        ccb.content.text("Sleep now.  It will be dreamless, and empty, as it always should have been."),
    })
    add_snippets("Vitrifaction_Ambient_6", {
        ccb.content.text("Thoughts are slow now.  Simple.  Clean."),
        ccb.content.text("Sharper.  Sharper.  Sharper."),
        ccb.content.text("You're almost complete."),
        ccb.content.text("You should rest.  You've never rested before now."),
        ccb.content.text("You're glittering.  Finally, you're glittering."),
        ccb.content.text("This is it.  Your flourishing.  Your apotheosis."),
        ccb.content.text("The parts of you you don't need are howling.  They don't understand yet."),
        ccb.content.text("All your facets are here.  Every one smooth, perfect."),
        ccb.content.text("Cold.  So cold.  Perfect.  Perfect."),
        ccb.content.text("The song.  The silence.  The song.  The silence.  The song.  The silence."),
        ccb.content.text("Smooth.  Clean.  The best of you, finally."),
        ccb.content.text("Almost nothing left now.  It's all been shaved away."),
        ccb.content.text("Look how you catch the light, now.  Never look away."),
        ccb.content.text("Be still, now.  There is nothing left to do."),
        ccb.content.text("Edges.  Lines.  Points.  Happy.  Happy."),
        ccb.content.text("Let go, now.  Let what you are clutching become perfect too."),
    })
    add_snippets("Vitrifaction_Final", {
        ccb.content.text("You don't think about what has happened to you.  You don't think, ever again.  There's no need.  Every part of you is finally as it should be."),
    })
    add_snippets("Vitrifaction_Bleed_1", {
        ccb.content.text("Blood drips from your cuts.  It doesn't reach the ground."),
        ccb.content.text("Your cuts don't hurt anymore.  Or do they?  It's different, somehow."),
        ccb.content.text("Blood falls from your wounds in ugly little drops.  It's disgusting."),
        ccb.content.text("You feel a little better, with some of your blood gone.  Cleaner."),
    })
    add_snippets("Vitrifaction_Bleed_2", {
        ccb.content.text("It's horrible, the stuff dripping from you.  How kind it is of the glass to let you be free of it."),
        ccb.content.text("You are not open enough.  How will you be clean and dry, with only these few little cuts?"),
        ccb.content.text("Your blood isn't quite liquid anymore.  Slurry, like crushed ice.  It's not good enough yet."),
        ccb.content.text("Out it comes, the nasty fluid sloshing through your tubes.  Out it comes to be fixed."),
    })
    add_snippets("Vitrifaction_Bleed_3", {
        ccb.content.text("More.  Bleed more.  You're almost clean."),
        ccb.content.text("Your fluids are so ugly.  You're so close to being free."),
        ccb.content.text("Look.  You're bleeding snowflakes.  A thousand little parts of you are finding themselves."),
        ccb.content.text("If you broke your skin just a little more, it would be that much easier to lift it away."),
    })
    add_snippets("weed_Freakazoid_1", {
        ccb.content.text("The scariest thing in the world would be… if all the air in the world turned to WOOD!"),
    })
    add_snippets("weed_Freakazoid_2", {
        ccb.content.text("Okay, like, the scariest thing in the world would be… if like you went to grab something and it wasn't there!"),
    })
    add_snippets("weed_Simpsons_1", {
        ccb.content.text("Could Jesus microwave a burrito so hot, that he himself couldn't eat it?"),
    })
    add_snippets("weed_Simpsons_2", {
        ccb.content.text("They call them fingers, but I never see them fing."),
    })
    add_snippets("weed_Simpsons_3", {
        ccb.content.text("…oh, there they go."),
    })
    add_snippets("weed_Timothy_Leary", {
        ccb.content.text("Science is all metaphor."),
    })
    add_snippets("weed_IASIF", {
        ccb.content.text("Science is a liar sometimes."),
    })
    add_snippets("weed_Durr", {
        ccb.content.text("Science is… wait, what was I talking about again?"),
    })
    add_snippets("weed_Dazed_and_Confused_1", {
        ccb.content.text("Behind every good man there is a woman, and that woman was Martha Washington, man."),
    })
    add_snippets("weed_Dazed_and_Confused_2", {
        ccb.content.text("Every day, George would come home, and she would have a big fat bowl waiting for him when he came in the door, man."),
    })
    add_snippets("weed_Dazed_and_Confused_3", {
        ccb.content.text("She was a hip, hip, hip lady, man."),
    })
    add_snippets("weed_Dazed_and_Confused_4", {
        ccb.content.text("Walkin' down the hall, by myself, smokin' a j with fifty elves."),
    })
    add_snippets("weed_Half_Baked_1", {
        ccb.content.text("You ever see the back of a twenty dollar bill… on weed?"),
    })
    add_snippets("weed_Half_Baked_2", {
        ccb.content.text("Oh, there's some crazy shit, man.  There's a dude in the bushes.  Has he got a gun?  I dunno!"),
    })
    add_snippets("weed_Half_Baked_3", {
        ccb.content.text("RED TEAM GO, RED TEAM GO!"),
    })
    add_snippets("weed_Half_Baked_4", {
        ccb.content.text("That weed was the shiz-nittlebam snip-snap-sack."),
    })
    add_snippets("weed_Bible", {
        ccb.content.text("You have a sudden urge to flip your bible open to Genesis 1:29…"),
    })
    add_snippets("weed_Big_Lebowski", {
        ccb.content.text("That rug really tied the room together…"),
    })
    add_snippets("weed_Mitch_Hedberg", {
        ccb.content.text("I used to do drugs… I still do, but I used to, too."),
    })
    add_snippets("weed_Bob_Marley", {
        ccb.content.text("The herb reveals you to yourself."),
    })
    add_snippets("weed_Bill_Hicks", {
        ccb.content.text("You suddenly realize that all matter is merely energy condensed to a slow vibration, and we are all one consciousness experiencing itself subjectively."),
    })
    add_snippets("weed_Steve_Martin_1", {
        ccb.content.text("I usually only smoke in the late evening."),
    })
    add_snippets("weed_Steve_Martin_2", {
        ccb.content.text("Oh, occasionally the early evening, but usually the late evening, or the mid-evening."),
    })
    add_snippets("weed_Steve_Martin_3", {
        ccb.content.text("Just the early evening, mid-evening and late evening."),
    })
    add_snippets("weed_Steve_Martin_4", {
        ccb.content.text("Occasionally, early afternoon, early mid-afternoon, or perhaps the late mid-afternoon."),
    })
    add_snippets("weed_Steve_Martin_5", {
        ccb.content.text("Oh, sometimes the early-mid-late-early-morning."),
    })
    add_snippets("weed_Steve_Martin_6", {
        ccb.content.text("…But never at dusk."),
    })
    add_snippets("weed_Cheech_and_Chong", {
        ccb.content.text("Dave's not here, man."),
    })
    add_snippets("weed_Real_Life_1", {
        ccb.content.text("Man, a cheeseburger sounds SO awesome right now."),
    })
    add_snippets("weed_Real_Life_2", {
        ccb.content.text("Eh… maybe not."),
    })
    add_snippets("weed_Real_Life_3", {
        ccb.content.text("I guess, maybe, without the cheese… yeah."),
    })
    add_snippets("tainted_innards_desc", {
        { id = "tainted_innards_1", text = ccb.content.text("An unidentifiable selection of rotted innards that barely hold their form.  It is revolting and certainly no longer healthy to eat.") },
        { id = "tainted_innards_2", text = ccb.content.text("This looks like a stomach and length of intestine, if they were made of lung tissue.  Every now and then you notice it expanding or contracting slightly.  It looks dangerous to eat, maybe even to handle.") },
        { id = "tainted_innards_3", text = ccb.content.text("A clump of rotten entrails.  The sallow membranes that link these lobes of flesh together are lined with blackened veins and capillaries.  A caul of slime coats them all in a greasy sheen.  You should not put this anywhere near your mouth.") },
        { id = "tainted_innards_4", text = ccb.content.text("Zombie guts.  Your appetite may have been spoiled by one look at the twisted, compacted tubes and sacs that form this clump of foul entrails.  Why then does it make you think of frozen spaghetti and meatballs?") },
        { id = "tainted_innards_5", text = ccb.content.text("The inner contents of the walking dead.  It's hard to tell exactly what kind of tissue this may have once been.  Several structures appear to have molded together.") },
    })
    add_snippets("skull_human_tainted_desc", {
        { id = "skull_human_tainted_1", text = ccb.content.text("The stained skull of what was once a human being.  It is rotted and noticeably warped from its living form.") },
        { id = "skull_human_tainted_2", text = ccb.content.text("The stained skull of a former human.  Whatever turned their flesh to walking in death, it left its mark on their bones.") },
        { id = "skull_human_tainted_3", text = ccb.content.text("A rotted skull from a human zombie.  It feels more flexible than it should, like stiff leather, no longer natural bone.") },
        { id = "skull_human_tainted_4", text = ccb.content.text("The brain has ossified inside this tainted skull.  It doesn't feel noticeably heavier and you surmise that the brain-turned-bone must be deeply porous or hollow itself.") },
        { id = "skull_human_tainted_5", text = ccb.content.text("This pitted human skull is filled with teeth, few of them where they should be.  You can see them growing in the hollows that have developed, their roots grown long and winding, more like those of a tree.") },
        { id = "skull_human_tainted_6", text = ccb.content.text("The teeth of this lopsided human skull have melded together like hot wax and joined with the maxilla.  The eye sockets are drooping and canted to the side as if shaped while soft.  Most of the suture joints of the cranium are fused over with thick lines of growth as if soldered together with bone.") },
    })
    add_snippets("arm_zed_desc", {
        { id = "arm_zed_1", text = ccb.content.text("A rotted and then shredded arm.  Not much use unless you want to scrape the rancid meat from the bones.") },
        { id = "arm_zed_2", text = ccb.content.text("Little tainted meat remains on whatever limb bones these were.  It still bends at the joint but doesn't look to be moving on its own anymore.") },
        { id = "arm_zed_3", text = ccb.content.text("This jaundiced zombie's arm still bears a full sleeve tattoo.  Quality work from what you can tell through all the rot.") },
    })
    add_snippets("leg_zed_desc", {
        { id = "leg_zed_1", text = ccb.content.text("What's left of some zombie's limb.  Most likely a leg based on the proportions.  Though it's rotted, there is quite a bit of meat still on it.") },
        { id = "leg_zed_2", text = ccb.content.text("You think this decaying severed limb ends in a foot.  It's actually hard to tell after the hell it's been through.") },
        { id = "leg_zed_3", text = ccb.content.text("A fat zombie haunch.  It doesn't look tasty but the shape is undeniably close to a large fried chicken leg.  The skin is even the right texture, though for the wrong reasons.") },
    })
    add_snippets("<zombie_humanoid_harvest_general>", {
        ccb.content.text("As you make your first cut into its skin, a pressurized jet of decaying blood almost hits your face."),
        ccb.content.text("The overbearing sweet smell of decay emanating from the carcass forces you to take short breaks during your work to not puke."),
        ccb.content.text("As you cut through the muscle, it tenses up in reaction."),
        ccb.content.text("You spot a few flies and maggots in the corpse, their chosen carcass not seeming to be very good for them, as most seem moribund."),
        ccb.content.text("Random cavities in its body make you think it was at least partially feeding on its own tissues to keep functioning."),
        ccb.content.text("The corpse twitches as you begin.  It didn't feel like rigor mortis."),
        ccb.content.text("The body stirs as you open it up, suggesting it's still trying to attack, and reminding you to be cautious."),
        ccb.content.text("You begin your dissection - though, vivisection would be more appropriate, as you find the corpse not as still as you once thought."),
    })
    add_snippets("<zombie_animal_harvest_general>", {
        ccb.content.text("As you make your first cut into its skin, a pressurized jet of decaying blood almost hits your face."),
        ccb.content.text("The overbearing sweet smell of decay emanating from the carcass forces you to take short breaks during your work to not puke."),
        ccb.content.text("As you cut through the muscle, it tenses up in reaction."),
        ccb.content.text("You spot a few flies and maggots in the corpse, their chosen carcass not seeming to be very good for them, as most seem moribund."),
        ccb.content.text("Random cavities in its body make you think it was at least partially feeding on its own tissues to keep functioning."),
        ccb.content.text("The corpse twitches as you begin.  It didn't feel like rigor mortis."),
        ccb.content.text("The body stirs as you open it up, suggesting it's still trying to attack, and reminding you to be cautious."),
        ccb.content.text("You begin your dissection - though, vivisection would be more appropriate, as you find the corpse not as still as you once thought."),
    })
    add_snippets("<zombie_humanoid_harvest_general_deeper>", {
        ccb.content.text("The majority of the digestive tract seems to have reshaped into a singular stomach."),
        ccb.content.text("Some organs have atrophied or outright dissolved entirely."),
        ccb.content.text("The heart is overtaken by a mass of fistulas and other growths."),
        ccb.content.text("The thing's innards resemble one giant tumor more than the body of a human being."),
        ccb.content.text("The thing's feet are entirely calloused and the smaller toes are completely vestigial, simply a bump with a dead nail on them."),
        ccb.content.text("This person had a tattoo on their arm - said tattoo has reappeared in multiple spots along the inner tissues and the walls of organs."),
        ccb.content.text("The front part of the brain is completely missing, with spongy, half-formed bone in its place."),
        ccb.content.text("While its individual fingers appear to be losing their dexterity, the zombie's flexor muscles are tense and swollen."),
        ccb.content.text("This person had an artificial hip, but it's completely overgrown with bone now."),
        ccb.content.text("Organs in the lower abdomen, mainly the kidneys and the reproductive organs, are absent."),
        ccb.content.text("The heart makes an odd, swallowing sound on occasion as you work around it."),
        ccb.content.text("You try pulling out some teeth to better analyze them, only to find they've fused with the jawbone."),
        ccb.content.text("Inside the chest is some unfamiliar organ, a Frankenstein of nearby tissues and black veins."),
        ccb.content.text("Inside the chest is some unfamiliar organ, fatty and wrinkled like brain tissue."),
        ccb.content.text("Your search nets you no explanation as to how the creature's black blood still circulates through it, and you come to the disturbing conclusion it moves on its own."),
        ccb.content.text("The vestibular organs seem to be nonfunctional, but your question of how the creature balances itself is answered by an odd mass in the center of the brain, that you liken to a gyroscope."),
        ccb.content.text("While some parts of the blackened brain have lost their wrinkles, in others the wrinkles are surprisingly uniform."),
        ccb.content.text("You find a clump of malformed tissue leading deeper inwards, at the center of which is a bullet."),
        ccb.content.text("Its tissue has significant trouble separating from the bone in some spots."),
        ccb.content.text("The skin is loose on the muscle in some places and melded with it in others."),
        ccb.content.text("The thing's innards churn slightly even as you dig through them."),
        ccb.content.text("As you finish up, you notice your earliest cuts seem to be the tiniest bit smaller."),
        ccb.content.text("To your \"delight,\" you find a tapeworm in its gut, turgid but seemingly dead."),
        ccb.content.text("As you cut into its stomach, the insane fragmentary remains of some creature it devoured, which appears to have melded with its own tissues, attempt to claw at your hand before you bludgeon them until they cease moving."),
    })
    add_snippets("<zombie_humanoid_harvest_headless_deeper>", {
        ccb.content.text("The majority of the digestive tract seems to have reshaped into a singular stomach."),
        ccb.content.text("Some organs have atrophied or outright dissolved entirely."),
        ccb.content.text("The heart is overtaken by a mass of fistulas and other growths."),
        ccb.content.text("The thing's innards resemble one giant tumor more than the body of a human being."),
        ccb.content.text("The thing's feet are entirely calloused and the smaller toes are completely vestigial, simply a bump with a dead nail on them."),
        ccb.content.text("This person had a tattoo on their arm - said tattoo has reappeared in multiple spots along the inner tissues and the walls of organs."),
        ccb.content.text("While its individual fingers appear to be losing their dexterity, the zombie's flexor muscles are tense and swollen."),
        ccb.content.text("This person had an artificial hip, but it's completely overgrown with bone now."),
        ccb.content.text("Organs in the lower abdomen, mainly the kidneys and the reproductive organs, are absent."),
        ccb.content.text("The heart makes an odd, swallowing sound on occasion as you work around it."),
        ccb.content.text("Inside the chest is some unfamiliar organ, a Frankenstein of nearby tissues and black veins."),
        ccb.content.text("Inside the chest is some unfamiliar organ, fatty and wrinkled like brain tissue."),
        ccb.content.text("Your search nets you no explanation as to how the creature's black blood still circulates through it, and you come to the disturbing conclusion it moves on its own."),
        ccb.content.text("You find a clump of malformed tissue leading deeper inwards, at the center of which is a bullet."),
        ccb.content.text("Its tissue has significant trouble separating from the bone in some spots."),
        ccb.content.text("The skin is loose on the muscle in some places and melded with it in others."),
        ccb.content.text("The thing's innards churn slightly even as you dig through them."),
        ccb.content.text("As you finish up, you notice your earliest cuts seem to be the tiniest bit smaller."),
        ccb.content.text("To your \"delight,\" you find a tapeworm in its gut, turgid but seemingly dead."),
        ccb.content.text("As you cut into its stomach, the insane fragmentary remains of some creature it devoured, which appears to have melded with its own tissues, attempt to claw at your hand before you bludgeon them until they cease moving."),
    })
    add_snippets("<zombie_animal_harvest_general_deeper>", {
        ccb.content.text("The majority of the digestive tract seems to have reshaped into a singular stomach."),
        ccb.content.text("Some organs have atrophied or outright dissolved entirely."),
        ccb.content.text("The heart is overtaken by a mass of fistulas and other growths."),
        ccb.content.text("The thing's innards resemble one giant tumor more than the body of a living being."),
        ccb.content.text("The thing has extra teeth leading all the way down into the stomach."),
        ccb.content.text("Organs in the lower abdomen, mainly the kidneys and the reproductive organs, are absent."),
        ccb.content.text("The heart makes an odd, swallowing sound on occasion as you work around it."),
        ccb.content.text("You try pulling out some teeth to better analyze them, only to find they've fused with the jawbone."),
        ccb.content.text("Inside the chest is some unfamiliar organ, a Frankenstein of nearby tissues and black veins."),
        ccb.content.text("Inside the chest is some unfamiliar organ, fatty and wrinkled like brain tissue."),
        ccb.content.text("Your search nets you no explanation as to how the creature's black blood still circulates through it, and you come to the disturbing conclusion it moves on its own."),
        ccb.content.text("The vestibular organs seem to be nonfunctional, but your question of how the creature balances itself is answered by an odd mass in the center of the brain, that you liken to a gyroscope."),
        ccb.content.text("While some parts of the blackened brain have lost their wrinkles, in others the wrinkles are surprisingly uniform."),
        ccb.content.text("You find a clump of malformed tissue leading deeper inwards, at the center of which is a bullet."),
        ccb.content.text("Its tissue has significant trouble separating from the bone in some spots."),
        ccb.content.text("The skin is loose on the muscle in some places and melded with it in others."),
        ccb.content.text("The thing's innards churn slightly even as you dig through them."),
        ccb.content.text("As you finish up, you notice your earliest cuts seem to be the tiniest bit smaller."),
        ccb.content.text("To your \"delight,\" you find a tapeworm in its gut, turgid but seemingly dead."),
        ccb.content.text("As you cut into its stomach, the insane fragmentary remains of some creature it devoured, which appears to have melded with its own tissues, attempt to claw at your hand before you bludgeon them until they cease moving."),
    })
    add_snippets("<zombie_harvest_screamer_general>", {
        ccb.content.text("The lungs of this creature are cavernous, seemingly having been repurposed from their respiratory function to house an impressive volume of air."),
        ccb.content.text("Its massive diaphragm seems to have been the only correctly sustained muscle of this starved corpse."),
        ccb.content.text("A careless move dislodges some remaining air causing the throat of the undead monster to emit one more choked scream."),
        ccb.content.text("The slack jaws and starved body of this creature make you think that it would have struggled to seriously harm anything on its own."),
        ccb.content.text("Its distended lungs seem to be partially lined with a black and sticky mucus membrane."),
    })
    add_snippets("<zombie_humanoid_harvest_bone_general>", {
        ccb.content.text("Removing its bone plates proves more arduous than you would have thought, requiring you to almost put your entire weight on your tool to pry them off."),
        ccb.content.text("Black liquid bubbles in the places where you managed to remove its skeletal growths."),
        ccb.content.text("This one's armor falls off surprisingly easily, almost as if whatever puppets it wishes for it to lose the extra weight."),
        ccb.content.text("The layout and segmentation of its bony carapace disturbingly resembles what you want to call plate mail, but it's closer to the armor of an arthropod."),
        ccb.content.text("These plates are almost impossible to remove until you realize they are linked to the internal skeleton with calcified pillars you must break before removing its armor."),
    })
    add_snippets("<zombie_animal_harvest_bone_general>", {
        ccb.content.text("Removing its bone plates proves more arduous than you would have thought, requiring you to almost put your entire weight on your tool to pry them off."),
        ccb.content.text("Black liquid bubbles in the places where you managed to remove its skeletal growths."),
        ccb.content.text("This one's armor falls off surprisingly easily, almost as if whatever puppets it wishes for it to lose the extra weight."),
        ccb.content.text("The layout and segmentation of its bony carapace disturbingly resembles what you want to call plate mail, but it's closer to the armor of an arthropod."),
        ccb.content.text("These plates are almost impossible to remove until you realize they are linked to the internal skeleton with calcified pillars you must break before removing its armor."),
    })
    add_snippets("<zombie_humanoid_harvest_acid_general>", {
        ccb.content.text("The sheer pungent acrid odor of the carcass makes you temporarily recoil and reconsider the safety of delving into its entrails."),
        ccb.content.text("The sputters of acid on your gear you earned by digging into this corpse could maybe warrant the use of some water to douse."),
        ccb.content.text("Pressed against the liver is a swollen gland the size of a golfball, still somewhat functioning, pumping out acrid fluids."),
        ccb.content.text("Most cavities in its anatomy seem to have been filled with an acidic solution mixed with a foul black liquid and pieces of its slowly melting tissues."),
        ccb.content.text("You are almost certain that its flesh should not be able to contain such a virulently aggressive liquid, yet, it does."),
        ccb.content.text("You have to step back as a gland you inadvertently cut into seems to perform a neutralization reaction between its contents and the rest of its fluids."),
    })
    add_snippets("<zombie_animal_harvest_acid_general>", {
        ccb.content.text("The sheer pungent acrid odor of the carcass makes you temporarily recoil and reconsider the safety of delving into its entrails."),
        ccb.content.text("The sputters of acid on your gear you earned by digging into this corpse could maybe warrant the use of some water to douse."),
        ccb.content.text("Most cavities in its anatomy seem to have been filled with an acidic solution mixed with a foul black liquid and pieces of its slowly melting tissues."),
        ccb.content.text("You are almost certain that its flesh should not be able to contain such a virulently aggressive liquid, yet, it does."),
        ccb.content.text("Pressed against the liver is a swollen gland the size of a golfball, still somewhat functioning, pumping out acrid fluids."),
        ccb.content.text("You have to step back as a gland you inadvertently cut into seems to perform a neutralization reaction between its contents and the rest of its fluids."),
    })
    add_snippets("<zombie_humanoid_harvest_shadow_general>", {
        ccb.content.text("This corpse seems completely ordinary now, and dissection brings you no further to asserting what gave the creature its peculiar properties."),
        ccb.content.text("The lingering shadows surrounding it make your work quite a lot harder as they seem to deliberately grow more opaque around your tool as if they wished to hide the monster's secrets."),
        ccb.content.text("You spot a few pores still weakly sputtering thin puffs of black smoke, investigating them further reveals glands full of fuming black liquid linked to the pores with long tubes."),
        ccb.content.text("You make one incision and the resulting cloud of black smoke forces you to take a short break as it becomes impossible to see anything."),
        ccb.content.text("Despite it not being very evident from the outside, it seems the entire digestive tract of the abomination was bloated with its obscuring smoke."),
    })
    add_snippets("<zombie_animal_harvest_shadow_general>", {
        ccb.content.text("This corpse seems completely ordinary now, and dissection brings you no further to asserting what gave the creature its peculiar properties."),
        ccb.content.text("The black camouflage evaporates off the body where you put your tool through, completely odorless."),
        ccb.content.text("The lingering shadows surrounding it make your work quite a lot harder as they seem to deliberately grow more opaque around your tool as if they wished to hide the monster's secrets."),
        ccb.content.text("You spot a few pores still weakly sputtering thin puffs of black smoke, investigating them further reveals glands full of fuming black liquid linked to the pores with long tubes."),
        ccb.content.text("You make one incision and the resulting cloud of black smoke forces you to take a short break as it becomes impossible to see anything."),
        ccb.content.text("Despite it not being very evident from the outside, it seems the entire digestive tract of the abomination was bloated with its obscuring smoke."),
    })
    add_snippets("<zombie_harvest_kevlar_general>", {
        ccb.content.text("The inner tissues are a mosaic of somewhat normal flesh and flesh interlaced with fibers of the armor."),
        ccb.content.text("Separating what is flesh and what is synthetic is difficult, as some parts appear to be between the two."),
        ccb.content.text("Fibers of Kevlar-like material spread through the body like a cobweb, originating from a tiny entry wound in the abdomen."),
        ccb.content.text("You cut off some scraps of the uniform that were still adhered to the body, finding tendrils of flesh anchored into them."),
        ccb.content.text("Upon closer examination, some of the Kevlar isn't Kevlar - its off color and composition suggest it's the creature's flesh reformed to imitate it."),
        ccb.content.text("Some strands of the bulletproof material snake deep into the body like roots of an invading organism."),
        ccb.content.text("Strong fibers run alongside the muscles in a way that you want to compare to marbling."),
        ccb.content.text("Under the skin, crushing against the ribcage, you find a thick growth of flesh and Kevlar formed from a mutated diaphragm."),
    })
    add_snippets("<zombie_harvest_hulk_general>", {
        ccb.content.text("The sheer scale of the carcass leaves you only with a luxury of choice on where to start your work."),
        ccb.content.text("Its legs seem to have been reinforced with a strange lattice of skeletal bracing and muscle fibers to support its immense bulk."),
        ccb.content.text("Along joints in the limbs and torso you find strange new muscly organs filled with fluid, suggesting this behemoth moved with some form of organic hydraulics."),
        ccb.content.text("Portions of the spine and surrounding bones have grown and fused into a single piece, presumably to hold up the creature's bulk - but even then, it still shows signs of strain."),
        ccb.content.text("The ropey muscles are still unbelievably tense along the corpse's back, your own back aches just looking at them."),
        ccb.content.text("You find that shoulder and upper arm bones are supported by smaller, similar bone growths."),
        ccb.content.text("The more delicate joints in the body such as the wrists and neck have fused with surrounding tissue."),
        ccb.content.text("Your search for the source of the creature's size has you discover a cluster of glandular organs deep in the body, most of which you are unable to identify."),
        ccb.content.text("It seems most of the creature was grown as some sort of suit looking as if it was piloted by the still normal sized human corpse found in a fetal position in its torso."),
        ccb.content.text("The overall anatomy of this enormous monstrosity leaves you only to wonder how it possibly could achieve the range of motion you witnessed while it was still standing."),
        ccb.content.text("You cut into its abdomen, and discover its utter lack of internal organs, the expected cavity replaced by nothing but more flesh and muscle."),
    })
    add_snippets("<zombie_harvest_grabber_general>", {
        ccb.content.text("The sheer remaining tension in each of the muscles of its arms and shoulders makes them unwind with a sonorous thwang each time you cut one off the supporting bones."),
        ccb.content.text("The tremendous growth of its upper body's muscle mass must have rendered the creature almost incapable of efficiently surveying its surroundings."),
        ccb.content.text("You realize the muscles of the zombie's arms are hollow, their marrow replaced by a thick oily black liquid.  You wonder if the ridiculous muscle mass surrounding them is the other half of a strange hydraulic system."),
        ccb.content.text("You cut into the arms of the creature and realize that instead of what you would expect from what you know of normal human anatomy, its muscles wind around the bones in what looks like a tight spring."),
        ccb.content.text("While you are cutting into it, the creature suddenly moves and grabs one of your limbs.  Despite considerable effort, you are unable to pry open the creature's iron grip and resign yourself to chop off the hand instead."),
    })
    add_snippets("<zombie_harvest_dog_general>", {
        ccb.content.text("Opening its jaw wide, you notice the presence of multiple additional tongues deeper it in its throat."),
        ccb.content.text("You notice cysts in its fur, you cut into them and alternatively find acrid fluids, flakes of bone or twitching strands of muscle."),
        ccb.content.text("The rear of this greying zombified dog shows strange reinforcements, as if a previous pathology was being remediated."),
        ccb.content.text("Inside its muzzle you notice strange glands and fibrous growths, almost as if the creature's sense of smell was in the process of being overhauled."),
        ccb.content.text("Lodged into the neck area of the creature and grown over you find a corroded tag reading the following \"Max my best friend forever\"."),
    })
    add_snippets("<zombie_harvest_electric_general>", {
        ccb.content.text("You find strange tubular glands across the creature contained alternating layers of two alien tissue types soaked in a black liquid, its smell putrid but saltier than usual for a zombie."),
        ccb.content.text("Uncomfortable static forces you to ground yourself multiple times during your work."),
        ccb.content.text("A roaming insect attracted by the carcass gets fried after landing on an organ glowing a faint blue, making you decide to avoid it with the utmost care."),
        ccb.content.text("The creature's heart seems to still be beating, but rather than pumping blood, it strangely reminds you of some sort of biological dynamo."),
        ccb.content.text("There are bundles of nerves snaking all throughout the tissues, still channeling small amounts of electricity."),
        ccb.content.text("The blackened veins of the creature seem strangely rigid, and you see faint crackles of electricity course across them."),
    })
    add_snippets("<zombie_humanoid_harvest_mushroom_general>", {
        ccb.content.text("Despite the carcass lying still, you still notice churning while investigating its entrails, as if whatever was originally animating this corpse is wrestling with the mycelium fibers to retake control."),
        ccb.content.text("Under the stomach you notice a wrinkled fruit that you can't help but think somewhat appetizing despite where you found it."),
        ccb.content.text("The skin feels absolutely turgid, oozing water mixed in with traces of a black liquid where you make your incisions."),
        ccb.content.text("Fungal stalks still sway gently despite the lack of movement of the formerly shambling corpse."),
        ccb.content.text("The putrefied blood that leaks from your incisions is visibly saturated with spores."),
    })
    add_snippets("<zombie_animal_harvest_mushroom_general>", {
        ccb.content.text("Despite the carcass lying still, you still notice churning while investigating its entrails, as if whatever was originally animating this corpse is wrestling with the mycelium fibers to retake control."),
        ccb.content.text("Under the stomach you notice a wrinkled fruit that you can't help but think somewhat appetizing despite where you found it."),
        ccb.content.text("The skin feels absolutely turgid, oozing water mixed in with traces of a black liquid where you make your incisions."),
        ccb.content.text("Fungal stalks still sway gently despite the lack of movement of the formerly shambling corpse."),
        ccb.content.text("The putrefied blood that leaks from your incisions is visibly saturated with spores."),
    })
    add_snippets("<zombie_harvest_pupating_general>", {
        ccb.content.text("The cavities of this creature are filled with lethargic winged creatures hanging off tubes oozing a grayish milky substance."),
        ccb.content.text("The corpse is inundated with smaller forms, increasing in complexity and size as you near its central cavity where they wait for their release in neat clusters."),
        ccb.content.text("The inside of this carcass resembles more an industrial production line than anything vaguely natural."),
        ccb.content.text("You find several unfinished creatures inside the main cavity, you have a vague feeling something greater discarded them, founding them wanting."),
        ccb.content.text("You are almost certain this zombie was pregnant before its undeath, the fetus within the womb having been twisted into the abomination it was carrying."),
    })
    add_snippets("<zombie_humanoid_generic_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_headless_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_headless_deeper>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_headless_deeper>"),
    })
    add_snippets("<zombie_animal_generic_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_screamer_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_harvest_screamer_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text("<zombie_harvest_screamer_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_bone_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_bone_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text("<zombie_humanoid_harvest_bone_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_animal_bone_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_animal_harvest_bone_general>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_bone_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_acid_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_acid_general>"),
        ccb.content.text("<zombie_humanoid_harvest_acid_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_animal_acid_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_acid_general>"),
        ccb.content.text("<zombie_animal_harvest_acid_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_shadow_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_shadow_general>"),
        ccb.content.text("<zombie_humanoid_harvest_shadow_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_animal_shadow_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text_without_extraction("<zombie_animal_harvest_shadow_general>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_shadow_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_hulk_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_hulk_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_bone_hulk_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_hulk_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_humanoid_harvest_bone_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_bone_general>"),
        ccb.content.text("<zombie_humanoid_harvest_bone_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_kevlar_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_kevlar_general>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general_deeper> <zombie_harvest_kevlar_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_harvest_kevlar_general>"),
    })
    add_snippets("<zombie_kevlar_hulk_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_hulk_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_harvest_kevlar_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_harvest_kevlar_general>"),
        ccb.content.text("<zombie_harvest_kevlar_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_grabber_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_grabber_general>"),
        ccb.content.text("<zombie_harvest_grabber_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_dog_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_harvest_dog_general>"),
        ccb.content.text("<zombie_harvest_dog_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_bone_dog_harvest>", {
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_harvest_dog_general>"),
        ccb.content.text("<zombie_harvest_dog_general>  <zombie_animal_harvest_bone_general>"),
        ccb.content.text("<zombie_harvest_dog_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_acid_dog_harvest>", {
        ccb.content.text("<zombie_animal_harvest_acid_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_harvest_dog_general>"),
        ccb.content.text("<zombie_harvest_dog_general>  <zombie_animal_harvest_acid_general>"),
        ccb.content.text("<zombie_harvest_dog_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_electric_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_electric_general>"),
        ccb.content.text("<zombie_harvest_electric_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_animal_electric_harvest>", {
        ccb.content.text_without_extraction("<zombie_animal_harvest_general>"),
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_harvest_electric_general>"),
        ccb.content.text("<zombie_harvest_electric_general>  <zombie_animal_harvest_general_deeper>"),
    })
    add_snippets("<zombie_humanoid_mushroom_harvest>", {
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_mushroom_general>"),
        ccb.content.text("<zombie_humanoid_harvest_mushroom_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_animal_mushroom_harvest>", {
        ccb.content.text("<zombie_animal_harvest_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_animal_harvest_mushroom_general>"),
        ccb.content.text("<zombie_animal_harvest_mushroom_general>  <zombie_animal_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
    })
    add_snippets("<zombie_humanoid_moldy_bone_harvest>", {
        ccb.content.text("<zombie_humanoid_harvest_bone_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text("<zombie_humanoid_harvest_bone_general>  <zombie_humanoid_harvest_mushroom_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_bone_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_pupating_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_pupating_general>"),
        ccb.content.text("<zombie_harvest_pupating_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_pupating_shadow_harvest>", {
        ccb.content.text("<zombie_harvest_pupating_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text("<zombie_harvest_pupating_general>  <zombie_humanoid_harvest_shadow_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_harvest_pupating_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<zombie_pupating_hulk_harvest>", {
        ccb.content.text_without_extraction("<zombie_harvest_hulk_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_harvest_pupating_general>"),
        ccb.content.text("<zombie_harvest_hulk_general>  <zombie_humanoid_harvest_general_deeper>"),
        ccb.content.text_without_extraction("<zombie_harvest_pupating_general>"),
        ccb.content.text_without_extraction("<zombie_humanoid_harvest_general>"),
        ccb.content.text("<zombie_humanoid_harvest_general>  <zombie_humanoid_harvest_general_deeper>"),
    })
    add_snippets("<CHANGING_FAILED>", {
        ccb.content.text("You feel a shift in your body, but it quickly reverts."),
        ccb.content.text("Your flesh has taken on an impatient wriggling sensation."),
        ccb.content.text("Your skin feels like wax.  Or wet clay."),
        ccb.content.text("You feel as though you're on the cusp of something, if you just give it a bit more time…"),
        ccb.content.text("Your vision swims.  You feel dizzy."),
        ccb.content.text("It won't be long now.  Your innards flex and twist in anticipatory contortions."),
    })
    add_snippets("<CHANGING_SUCCESS>", {
        ccb.content.text("You begin to feel a sickeningly beautiful ache, the feeling of your cells tearing apart and recombining in strange new patterns."),
        ccb.content.text("Your body is slowly reshaping itself!"),
        ccb.content.text("Every muscle you have begins to minutely spasm and cramp as your body starts morphing, slowly, in unearthly new ways."),
        ccb.content.text("You feel your chest wriggle and begin to palpitate.  Here we go."),
        ccb.content.text("Tiny ripples begin appearing in your skin and radiating outward like waves.  It is indescribably uncomfortable."),
    })
    add_snippets("<CHANGING_ENDS>", {
        ccb.content.text("You can palpably feel the churning sensation within fade, your mutation cut short by a lack of nutrients."),
        ccb.content.text("The strain of mutation fades, leaving a throbbing sensation like a bad headache.  Or an afterglow."),
        ccb.content.text("You're pulled back to reality as your body stops warping, leaving you in your current state for the time being."),
        ccb.content.text("Your mutation abruptly ends from a lack of nutrients.  Back to Earth for now."),
    })
    add_snippets("<radiation_category>", {
        -- TRANSLATORS: NO_I18N
        ccb.content.text("URSINE"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("CHIROPTERAN"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("LUPINE"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("RAT"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("MOUSE"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("HUMAN"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("RABBIT"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("FELINE"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("CATTLE"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("TROGLOBITE"),
    })
    add_snippets("<end_talking_bye_portal_person>", {
        ccb.content.text("Pfum."),
    })
    add_snippets("<punc>", {
        ccb.content.text(".", "punctuation"),
        ccb.content.text("!", "punctuation"),
        ccb.content.text("…", "punctuation"),
    })
    add_snippets("<punc.!>", {
        ccb.content.text(".", "punctuation"),
        ccb.content.text("!", "punctuation"),
    })
    add_snippets("<punc…!>", {
        ccb.content.text("…", "punctuation"),
        ccb.content.text("!", "punctuation"),
    })
    add_snippets("<punc.…>", {
        ccb.content.text(".", "punctuation"),
        ccb.content.text("…", "punctuation"),
    })
    add_snippets("<danger_close_distance>", {
        ccb.content.text("right on top of us!"),
        ccb.content.text("right there!"),
        ccb.content.text("danger close!"),
        ccb.content.text("almost in melee range!"),
        ccb.content.text("too close for comfort!"),
    })
    add_snippets("<close_distance>", {
        ccb.content.text("within shooting range."),
        ccb.content.text("only a couple of seconds' away."),
        ccb.content.text("just a bit away."),
        ccb.content.text("closer than I'd like."),
    })
    add_snippets("<medium_distance>", {
        ccb.content.text("near enough to see us."),
        ccb.content.text("quite a bit away."),
        ccb.content.text("maybe within shooting range."),
        ccb.content.text("at a good distance."),
    })
    add_snippets("<far_distance>", {
        ccb.content.text("far enough away that we could make sneak away."),
        ccb.content.text("out on the horizon, so don't worry much."),
        ccb.content.text("at a long distance."),
        ccb.content.text("it's a million miles away!"),
    })
    add_snippets("<name_b>", {
        ccb.content.text("airhead"),
        ccb.content.text("arse"),
        ccb.content.text("ass"),
        ccb.content.text("assclown"),
        ccb.content.text("assface"),
        ccb.content.text("asshat"),
        ccb.content.text("asshole"),
        ccb.content.text("asstown"),
        ccb.content.text("asswagon"),
        ccb.content.text("asswipe"),
        ccb.content.text("bag of shit"),
        ccb.content.text("bastard"),
        ccb.content.text("bellend"),
        ccb.content.text("bitch"),
        ccb.content.text("blockhead"),
        ccb.content.text("bootlicker"),
        ccb.content.text("bugger"),
        ccb.content.text("butthead"),
        ccb.content.text("butt-licker"),
        ccb.content.text("butchery refuse", "<name_b>"),
        ccb.content.text("chode"),
        ccb.content.text("chucklefuck"),
        ccb.content.text("chump"),
        ccb.content.text("clown"),
        ccb.content.text("coward"),
        ccb.content.text("cretin"),
        ccb.content.text("cuck"),
        ccb.content.text("cunt"),
        ccb.content.text("damned <name_b>"),
        ccb.content.text("damn <name_b>"),
        ccb.content.text("degenerate"),
        ccb.content.text("dog", "<name_b>"),
        ccb.content.text("dick"),
        ccb.content.text("dickhead"),
        ccb.content.text("dildo"),
        ccb.content.text("dimwit"),
        ccb.content.text("dipshit"),
        ccb.content.text("douchebag"),
        ccb.content.text("dumbass"),
        ccb.content.text("dumb <name_b>"),
        ccb.content.text("dumbshit"),
        ccb.content.text("dumpster", "<name_b>"),
        ccb.content.text("dumpster fire"),
        ccb.content.text("dunderfuck"),
        ccb.content.text("effing <name_b>"),
        ccb.content.text("emergency ration"),
        ccb.content.text("empty headed <name_b>"),
        ccb.content.text("expendable <name_b>"),
        ccb.content.text("fart"),
        ccb.content.text("fat-ass"),
        ccb.content.text("fool"),
        ccb.content.text("frail-ass <name_b>"),
        ccb.content.text("freak"),
        ccb.content.text("frigger"),
        ccb.content.text("fucker"),
        ccb.content.text("fuck-trumpet"),
        ccb.content.text("fuckwad"),
        ccb.content.text("fungus eater"),
        ccb.content.text("goddamn <name_b>"),
        ccb.content.text("good for nothing"),
        ccb.content.text("goon"),
        ccb.content.text("half-eaten <name_b>"),
        ccb.content.text("idiot"),
        ccb.content.text("imbecile"),
        ccb.content.text("inbred"),
        ccb.content.text("jackass"),
        ccb.content.text("jerk"),
        ccb.content.text("lazy"),
        ccb.content.text("lazy ass"),
        ccb.content.text("limp-dick"),
        ccb.content.text("loser"),
        ccb.content.text("low-life"),
        ccb.content.text("meat face"),
        ccb.content.text("mi-go hugger"),
        ccb.content.text("milk drinker"),
        ccb.content.text("moron"),
        ccb.content.text("motherfucker"),
        ccb.content.text("mushy pizza"),
        ccb.content.text("<name_b>-looking <name_b>"),
        ccb.content.text("nitwit"),
        ccb.content.text("oxygen-wasting <name_b>"),
        ccb.content.text("piece of an ass"),
        ccb.content.text("piece of shit"),
        ccb.content.text("pillock"),
        ccb.content.text("pissbrain"),
        ccb.content.text("pool noodle"),
        ccb.content.text("prick"),
        ccb.content.text("punk"),
        ccb.content.text("pussy"),
        ccb.content.text("scumbag"),
        ccb.content.text("shitass"),
        ccb.content.text("shitbag"),
        ccb.content.text("shit-brained <name_b>"),
        ccb.content.text("shit-eater"),
        ccb.content.text("shitface"),
        ccb.content.text("shithead"),
        ccb.content.text("shitweasel"),
        ccb.content.text("slime hugger"),
        ccb.content.text("smooth brain"),
        ccb.content.text("snowflake"),
        ccb.content.text("son of a <name_b>"),
        ccb.content.text("stinky <name_b>"),
        ccb.content.text("stupidass"),
        ccb.content.text("stupid <name_b>"),
        ccb.content.text("sucker"),
        ccb.content.text("<freaking> <name_b>"),
        ccb.content.text("swine"),
        ccb.content.text("toilet licker"),
        ccb.content.text("tool"),
        ccb.content.text("trash"),
        ccb.content.text("turd"),
        ccb.content.text("twat"),
        ccb.content.text("twerp"),
        ccb.content.text("useless"),
        ccb.content.text("wanker"),
        ccb.content.text("waste"),
        ccb.content.text("waste of ammo"),
        ccb.content.text("weapon holder"),
        ccb.content.text("weiner"),
        ccb.content.text("weird <name_b>"),
        ccb.content.text("wet sandwich"),
        ccb.content.text("wet sock"),
        ccb.content.text("z fodder"),
        ccb.content.text("zombie food"),
    })
    add_snippets("<name_g>", {
        ccb.content.text("accomplice"),
        ccb.content.text("adventurer"),
        ccb.content.text("amigo"),
        ccb.content.text("bruv"),
        ccb.content.text("bud"),
        ccb.content.text("buddy"),
        ccb.content.text("chum"),
        ccb.content.text("comrade"),
        ccb.content.text("dawg"),
        ccb.content.text("fella"),
        ccb.content.text("fellow survivor"),
        ccb.content.text("fellow traveler"),
        ccb.content.text("friend"),
        ccb.content.text("homie"),
        ccb.content.text("lad"),
        ccb.content.text("loyal friend"),
        ccb.content.text("mate"),
        ccb.content.text("my brother-in-arms"),
        ccb.content.text("my dude"),
        ccb.content.text("my fellow nomad"),
        ccb.content.text("my fellow wanderer"),
        ccb.content.text("my good fellow"),
        ccb.content.text("pal"),
        ccb.content.text("partner"),
        ccb.content.text("trusty companion"),
    })
    add_snippets("<freaking>", {
        ccb.content.text("cursed"),
        ccb.content.text("shitty"),
        ccb.content.text("crappy"),
        ccb.content.text("darn"),
        ccb.content.text("moronic"),
        ccb.content.text("miserable"),
        ccb.content.text("lame"),
        ccb.content.text("fucked-up"),
        ccb.content.text("dumb"),
        ccb.content.text("damn"),
        ccb.content.text("freaking"),
        ccb.content.text("fricking"),
        ccb.content.text("fuckin'"),
        ccb.content.text("fucking"),
        ccb.content.text("god damn"),
        ccb.content.text("goddamn"),
        ccb.content.text("god-forsaken"),
        ccb.content.text("mafuckin'"),
        ccb.content.text("motherfucking"),
        ccb.content.text("wicked"),
    })
    add_snippets("<zombie>", {
        ccb.content.text("living corpse"),
        ccb.content.text("goo-puker"),
        ccb.content.text("shambler"),
        ccb.content.text("undead"),
        ccb.content.text("walker"),
        ccb.content.text("walking corpse"),
        ccb.content.text("Z", "<zombie>"),
        ccb.content.text("zed"),
        ccb.content.text("zombie"),
    })
    add_snippets("<zombies>", {
        ccb.content.text("goo-pukers"),
        ccb.content.text("living dead"),
        ccb.content.text("shamblers"),
        ccb.content.text("undead"),
        ccb.content.text("walkers"),
        ccb.content.text("zeds"),
        ccb.content.text("zombies"),
        ccb.content.text("Z's"),
    })
    add_snippets("<the_cataclysm>", {
        ccb.content.text("Ragnarok"),
        ccb.content.text("the annihilation"),
        ccb.content.text("the apocalypse"),
        ccb.content.text("the Armageddon"),
        ccb.content.text("the calamity"),
        ccb.content.text("the Cataclysm"),
        ccb.content.text("the cataclysmic event"),
        ccb.content.text("the collapse"),
        ccb.content.text("the devastation"),
        ccb.content.text("the doomsday"),
        ccb.content.text("the downfall"),
        ccb.content.text("the end"),
        ccb.content.text("the endgame"),
        ccb.content.text("the end of days"),
        ccb.content.text("the end of the world"),
        ccb.content.text("the extinction event"),
        ccb.content.text("the final hour"),
        ccb.content.text("the grand catastrophe"),
        ccb.content.text("the great disaster"),
        ccb.content.text("the great upheaval"),
        ccb.content.text("the reckoning"),
        ccb.content.text("the ruin"),
        ccb.content.text("the terminal event"),
        ccb.content.text("the twilight"),
        ccb.content.text("the upheaval"),
        ccb.content.text("the world's demise"),
        ccb.content.text("the world's end"),
        ccb.content.text("the world's ruin"),
    })
    add_snippets("<granny_name_g>", {
        ccb.content.text("child", "<granny_name_g>"),
        ccb.content.text("my child"),
        ccb.content.text("dear"),
        ccb.content.text("my dear"),
        ccb.content.text("friend"),
        ccb.content.text("survivor"),
    })
    add_snippets("<pat_robo_nickname>", {
        ccb.content.text("Tin Tony"),
        ccb.content.text("Wi-Fi"),
        ccb.content.text("Bluetooth"),
        ccb.content.text("Robocawp"),
        ccb.content.text("Beep-Boop"),
        ccb.content.text("Toastah"),
        ccb.content.text("Clankah"),
        ccb.content.text("Skinjob"),
        ccb.content.text("HAL"),
        ccb.content.text("WALL-E"),
        ccb.content.text("3PO"),
        ccb.content.text("Sparky"),
        ccb.content.text("Transformah"),
        ccb.content.text("Terminatah"),
        ccb.content.text("Circuit Breakah"),
        ccb.content.text("Tinfoil"),
        ccb.content.text("Nuts'n'bolts"),
        ccb.content.text("Neo"),
    })
    add_snippets("<lets_go>", {
        ccb.content.text("Alright, let's get going."),
        ccb.content.text("Alright, let's go<punc>"),
        ccb.content.text("Come on<punc>  We got stuff to do<punc>"),
        ccb.content.text("It's time to hit the road."),
        ccb.content.text("It's time to move on."),
        ccb.content.text("It's time to move."),
        ccb.content.text("Let's continue our journey."),
        ccb.content.text("Let's get a move on."),
        ccb.content.text("Let's get back to business."),
        ccb.content.text("Let's go<punc>"),
        ccb.content.text("Let's head out."),
        ccb.content.text("Let's hit the road."),
        ccb.content.text("Let's just get moving."),
        ccb.content.text("Let's roll out."),
        ccb.content.text("Okay, let's go<punc>"),
        ccb.content.text("Time to get going<punc>"),
        ccb.content.text("Time to move forward."),
        ccb.content.text("We have to keep moving."),
        ccb.content.text("We need to get back to our duties."),
        ccb.content.text("We need to get going."),
        ccb.content.text("We should be on our way."),
        ccb.content.text("We should probably get going."),
        ccb.content.text("We'd better get moving."),
        ccb.content.text("Well, let's get going."),
    })
    add_snippets("<done_conversation_section>", {
        ccb.content.text("Actually, I wanted to ask…"),
        ccb.content.text("Actually, I was wondering…"),
        ccb.content.text("Anyway…"),
        ccb.content.text("Can I ask you something else?"),
        ccb.content.text("Can we discuss something else?"),
        ccb.content.text("Can we move on to another subject?"),
        ccb.content.text("Can we talk about something different?"),
        ccb.content.text("Can we talk about something else?"),
        ccb.content.text("How about we change subjects?"),
        ccb.content.text("How about we change the conversation?"),
        ccb.content.text("How about we discuss another matter?"),
        ccb.content.text("How about we discuss something else?"),
        ccb.content.text("I'd like to ask you about something different<punc.…>"),
        ccb.content.text("I'd like to ask you about something else<punc.…>"),
        ccb.content.text("I'd like to hear your thoughts on something else<punc.…>"),
        ccb.content.text("I'd like to shift the topic<punc.…>"),
        ccb.content.text("I'd like to talk about something else<punc.…>"),
        ccb.content.text("I have a different question<punc.…>"),
        ccb.content.text("I have another question in mind<punc.…>"),
        ccb.content.text("I have another topic in mind<punc.…>"),
        ccb.content.text("I have another topic to discuss<punc.…>"),
        ccb.content.text("I'm curious about another topic<punc.…>"),
        ccb.content.text("I think it's time for a new subject<punc.…>"),
        ccb.content.text("I think it's time to change topics<punc.…>"),
        ccb.content.text("I've got another thing in mind<punc.…>"),
        ccb.content.text("I wanted to ask about something else<punc.…>"),
        ccb.content.text("I want to ask you something<punc.…>"),
        ccb.content.text("I want to change the subject<punc.…>"),
        ccb.content.text("I want to switch the conversation to something new<punc.…>"),
        ccb.content.text("Let's address a different issue<punc.…>"),
        ccb.content.text("Let's address another subject<punc.…>"),
        ccb.content.text("Let's adjust the topic<punc.…>"),
        ccb.content.text("Let's change the subject<punc.…>"),
        ccb.content.text("Let's discuss a new topic<punc.…>"),
        ccb.content.text("Let's discuss another point<punc.…>"),
        ccb.content.text("Let's dive into something different<punc.…>"),
        ccb.content.text("Let's explore a different question<punc.…>"),
        ccb.content.text("Let's pivot to another subject<punc.…>"),
        ccb.content.text("Let's talk about another issue<punc.…>"),
        ccb.content.text("Let's talk about something else<punc.…>"),
        ccb.content.text("Let's venture into another topic<punc.…>"),
        ccb.content.text("Maybe we should talk about something else<punc.…>"),
        ccb.content.text("On a different note…"),
        ccb.content.text("Shall we change the topic?"),
        ccb.content.text("So, you were saying?"),
        ccb.content.text("What about changing the topic?"),
        ccb.content.text("What if we moved on to something else?"),
        ccb.content.text("What if we talked about something else?"),
        ccb.content.text("What were you saying before?"),
    })
    add_snippets("<end_talking_bye>", {
        ccb.content.text("Bye bye<punc.!>"),
        ccb.content.text("Bye<punc.!>"),
        ccb.content.text("Farewell<punc>"),
        ccb.content.text("Goodbye<punc.!>"),
        ccb.content.text("I'll see you around."),
        ccb.content.text("I'll see you later."),
        ccb.content.text("See ya later<punc.!>"),
        ccb.content.text("See ya<punc.!>"),
        ccb.content.text("See you around<punc.!>"),
        ccb.content.text("See you later<punc.!>"),
        ccb.content.text("Take care."),
        ccb.content.text("Take it easy."),
        ccb.content.text("Well, bye."),
    })
    add_snippets("<end_talking_later>", {
        ccb.content.text("Another time, perhaps<punc.…>"),
        ccb.content.text("I'll get back to you on that."),
        ccb.content.text("Let's continue this conversation later<punc.…>"),
        ccb.content.text("Let's continue this later<punc.…>"),
        ccb.content.text("Let's do this another time<punc.…>"),
        ccb.content.text("Let's get back to it."),
        ccb.content.text("Let's link in later<punc.…>"),
        ccb.content.text("Let's pick this up later."),
        ccb.content.text("Let's resume this chat later."),
        ccb.content.text("Talk to you later."),
        ccb.content.text("Time and a place, later."),
        ccb.content.text("We can continue this another time."),
        ccb.content.text("We can pick it up later."),
        ccb.content.text("We'll chat again soon."),
        ccb.content.text("We'll discuss this later<punc.…>"),
        ccb.content.text("We'll have a chat later."),
        ccb.content.text("We'll pick this up another time."),
        ccb.content.text("We'll reconnect later."),
        ccb.content.text("We'll return to this later."),
        ccb.content.text("We'll talk more later."),
    })
    add_snippets("<end_talking_leave>", {
        ccb.content.text("Actually, I'm just heading out<punc.…>"),
        ccb.content.text("Actually, I need to head out<punc.…>"),
        ccb.content.text("Anyway, I need to move along<punc.…>"),
        ccb.content.text("I better head out<punc.…>"),
        ccb.content.text("I can't stay to talk right now<punc.…>"),
        ccb.content.text("I'd better get going<punc.…>"),
        ccb.content.text("I don't have time for this<punc.…>"),
        ccb.content.text("I gotta go though<punc.…>"),
        ccb.content.text("I gotta go<punc.…>"),
        ccb.content.text("I gotta run<punc.…>"),
        ccb.content.text("I'm afraid I can't talk right now<punc.…>"),
        ccb.content.text("I'm sorry, I gotta go<punc.…>"),
        ccb.content.text("I think I have to get going<punc.…>"),
        ccb.content.text("It's been nice talking to you, but I need to head out<punc.…>"),
        ccb.content.text("I've got to go<punc.…>"),
        ccb.content.text("Nice talking to you, but I gotta go<punc.…>"),
        ccb.content.text("Well, I'd better be going<punc.…>"),
        ccb.content.text("Well, I gotta go<punc.…>"),
    })
    add_snippets("<end_talking_nevermind>", {
        ccb.content.text("Actually, forget it."),
        ccb.content.text("Actually, never mind."),
        ccb.content.text("Eh, never mind."),
        ccb.content.text("Forget it."),
        ccb.content.text("Never mind."),
        ccb.content.text("Nothing, nothing<punc.…>"),
        ccb.content.text("On second thought, never mind."),
        ccb.content.text("You know what?  Never mind."),
    })
    add_snippets("<end_talking_later_follower>", {
        -- TRANSLATORS: NO_I18N
        ccb.content.text("<end_talking_later>  <lets_go>"),
    })
    add_snippets("<end_talking>", {
        -- TRANSLATORS: NO_I18N
        ccb.content.text_without_extraction("<end_talking_bye>"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text_without_extraction("<end_talking_leave>"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("<end_talking_leave>  <end_talking_bye>"),
        -- TRANSLATORS: NO_I18N
        ccb.content.text("<end_talking_later>  <end_talking_bye>"),
    })
end
