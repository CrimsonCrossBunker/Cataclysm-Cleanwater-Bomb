local ccb = require("ccb")
local content = ccb.content

-- Native speaker-labelled speech pools (mi-go slavers, nether creatures, undead, and talking dolls)
local function replace_speech_pool(id, lines)
    local definition = content.SpeechPool { id = id }
    for _, entry in ipairs(lines) do
        definition:line(entry[1], entry[2])
    end
    content.replace(definition)
end

replace_speech_pool("mon_mi_go_slaver", {
    { "\"Hello?\"", 20 },
    { "\"Papaya!\"", 32 },
    { "\"Who's there?\"", 20 },
    { "\"Can you help me?\"", 20 },
    { "\"Over here!\"", 32 },
    { "\"Can you repeat that?\"", 20 },
    { "\"You're just copying me, aren't you?\"", 20 },
    { "\"I'm not afraid of you!\"", 32 },
    { "\"Come here!\"", 32 },
    { "\"Please, don't!\"", 32 },
    { "a horrified scream!", 32 },
    { "a little girl's wailing!", 32 },
    { "\"So, what is this thing supposed to be, exactly?\"", 20 },
    { "\"Uncategorized object seven-seven-three-four.\"", 20 },
    { "\"We found it in a wreckage, barely alive.  Not the first one, either.\"", 20 },
    { "\"Area nineteen has a few in cold storage.\"", 20 },
    { "\"Mommy, help!\"", 32 },
    { "\"We're still trying to figure out what makes it tick.\"", 20 },
    { "\"We're not even sure what it is.\"", 20 },
    { "\"The cell structure is unlike any we've ever seen.\"", 20 },
    { "\"It does seem to have some form of higher level brain functioning.\"", 20 },
    { "\"Problem solving, memory retention, that sort of thing.\"", 20 },
    { "\"There appear to be some anomalous aspects to the mimicry.\"", 20 },
    { "\"Members of the species have some kind of neurocognitive link.\"", 20 },
    { "\"This one's repeating phrases that the previous specimen was exposed to.\"", 20 },
    { "a child shrieking!", 32 },
    { "\"Oh God, my leg, Oh God!\"", 32 },
    { "a long cry of agony!", 32 },
    { "\"You mean it's not just parroting us?\"", 20 },
    { "\"It's parroting us, but we're uncertain as to how or why.\"", 20 },
    { "\"It may be a mechanism for attracting prey.\"", 20 },
    { "\"It could even be a way of trying to scare us off.\"", 20 },
    { "\"We just don't know.\"", 20 },
    { "an anguished wail!", 32 },
    { "\"You're gonna rot in hell for this!\"", 32 },
    { "\"You hear me!?\"", 32 },
    { "\"You're gonna rot in hell, you pieces of shit!\"", 32 },
    { "\"Like we said, we have no idea what it's thinking.\"", 20 },
    { "\"Is that glass electrified?\"", 20 },
    { "\"Why don't you touch it and find out?\"", 20 },
    { "\"Of course it is.\"", 20 },
    { "\"What'll happen if the power goes out?\"", 20 },
    { "\"Don't worry about it.\"", 20 },
    { "\"Don't worry.\"", 20 },
    { "\"There are seven backup generators.\"", 20 },
    { "\"And what if all the backups fail?\"", 20 },
    { "\"We'd have to terminate the specimen.\"", 20 },
    { "\"The glass alone won't keep us safe for very long.\"", 20 },
    { "\"That fuckin' thing is horrible, man, it gives me the creeps.\"", 20 },
    { "\"It's probably more scared of us than we are of it.\"", 20 },
    { "\"Somehow, I doubt that.\"", 20 },
    { "\"Hey, we got other specimens that could withstand a grenade.\"", 20 },
    { "\"And that's supposed to comfort me?\"", 20 },
    { "\"At least we know they can die.\"", 20 },
    { "\"U-O Seven-Seven-Three-Four.\"", 20 },
    { "\"Individual instances of U-O Seven-Seven-Three-Four.\"", 20 },
    { "\"To be kept in a standard biohazardous containment chamber.\"", 20 },
    { "\"Until such time as more permanent arrangements are made.\"", 20 },
    { "\"Shows a noted preference for human brain tissue.\"", 20 },
    { "\"Destroy the specimen if it begins to interact with the lock.\"", 20 },
    { "\"Kill them all and let God sort them out!\"", 32 },
    { "\"I watched a snail crawl along the edge of a straight razor.\"", 20 },
    { "\"I've seen horrors, horrors that you've seen.\"", 20 },
    { "\"I love the smell of napalm in the morning.\"", 20 },
    { "\"This is the way the fuckin' world ends.\"", 20 },
    { "\"Look at this fuckin' shit we're in, man.\"", 20 },
    { "\"Every man has got a breaking point.\"", 20 },
    { "\"I'ma cut those fuckin' tentacles off, bitch!\"", 32 },
    { "\"Watch you bleed out!\"", 32 },
    { "\"I wonder if it understands us.\"", 20 },
    { "\"Do you understand what I'm saying?\"", 20 },
    { "\"Look, it's responding!\"", 26 },
    { "\"That's the first time it moved all morning.\"", 20 },
    { "\"I'm certain it's trying to understand us.\"", 20 },
    { "\"I'm not convinced it can actually comprehend us.\"", 20 },
    { "\"It's just repeating us.\"", 20 },
    { "\"Just being an alien creature doesn't mean it's intelligent.\"", 20 },
    { "\"Just because it doesn't look like you doesn't mean that it isn't.\"", 20 },
    { "\"Please open the door and enter the cell.\"", 20 },
    { "\"Would it react differently with a child?\"", 20 },
    { "\"Experiments to determine extent of cognitive abilities still underway.\"", 20 },
    { "\"Subject has so far displayed a total lack of empathy toward human suffering.\"", 20 },
    { "\"I got a round trip ticket.\"", 20 },
    { "\"How's your mom doing?\"", 20 },
    { "\"How's your dad doing?\"", 20 },
    { "\"I love you.\"", 20 },
    { "\"I love you too.\"", 20 },
    { "\"Just a little.\"", 20 },
    { "\"Only a few more days 'til the weekend.\"", 20 },
    { "\"Do you smoke?\"", 20 },
    { "\"You're new here, aren't you?\"", 20 },
    { "\"How do you like it here?\"", 20 },
    { "\"It won't hurt a bit.\"", 20 },
    { "\"That was a long time ago.\"", 20 },
    { "\"Does it scare you?\"", 20 },
    { "\"Don't worry, it can't hurt us.\"", 20 },
    { "\"What are you afraid will happen?\"", 20 },
    { "\"Anything else?\"", 20 },
    { "\"You think they're the same sex?\"", 20 },
    { "\"Do they even have sex?\"", 20 },
    { "\"Can I see your phone?\"", 20 },
    { "\"You got a dollar I can borrow?\"", 20 },
    { "\"Are you busy at the moment?\"", 20 },
    { "\"Are you busy later?\"", 20 },
    { "\"Are you busy tonight?\"", 20 },
    { "\"Are you free tonight?\"", 20 },
    { "\"Are you going to the party tonight?\"", 20 },
    { "\"Are you going to help them?\"", 20 },
    { "\"Are you alone?\"", 20 },
    { "\"Are you hungry?\"", 20 },
    { "\"I'm hungry.\"", 20 },
    { "\"Go ahead.\"", 20 },
    { "\"Have a good time.\"", 20 },
    { "\"Have you eaten yet?\"", 20 },
    { "\"Is it supposed to rain tomorrow?\"", 20 },
    { "\"Okay.\"", 20 },
    { "\"Good.\"", 20 },
    { "\"Great.\"", 20 },
    { "\"Fantastic.\"", 20 },
    { "\"God damn it.\"", 20 },
    { "\"God damn it!\"", 32 },
    { "\"Damn it.\"", 20 },
    { "\"Damn it!\"", 32 },
    { "\"Fuck.\"", 20 },
    { "\"Shit.\"", 20 },
    { "\"Fuck!\"", 32 },
    { "\"Shit!\"", 32 },
    { "\"Fuckin' piece of garbage.\"", 20 },
    { "\"I need a new lab coat.\"", 20 },
    { "\"Excellent.\"", 20 },
    { "\"Excuse me.\"", 20 },
    { "\"Go ahead.\"", 20 },
    { "\"Good morning.\"", 20 },
    { "\"Good afternoon.\"", 20 },
    { "\"Good evening.\"", 20 },
    { "\"Good night.\"", 20 },
    { "\"Good luck.\"", 20 },
    { "\"Can I help you?\"", 20 },
    { "\"Are you seeing anyone?\"", 20 },
    { "\"Forget it.\"", 20 },
    { "\"How long were you two together?\"", 20 },
    { "\"Give me a call later.\"", 20 },
    { "\"Call me.\"", 20 },
    { "\"From time to time.\"", 20 },
    { "\"We have a serious situation here.\"", 20 },
    { "\"Call the police.\"", 20 },
    { "\"Call an ambulance.\"", 20 },
    { "\"Get me the White House.\"", 20 },
    { "\"Are you feeling all right?\"", 20 },
    { "\"I think I'll live.\"", 20 },
    { "\"I think I need to see a doctor.\"", 20 },
    { "\"Is everything all right?\"", 20 },
    { "\"I'm okay, don't worry about me.\"", 20 },
    { "\"It's just a scratch.\"", 20 },
    { "\"I've got a headache.\"", 20 },
    { "\"I'm fine.\"", 20 },
    { "\"Are you sure?\"", 20 },
    { "\"Positive.\"", 20 },
    { "\"Affirmative.\"", 20 },
    { "\"Negative.\"", 20 },
    { "\"Sorry.\"", 20 },
    { "\"Happy Birthday!\"", 32 },
    { "\"Have you ever been to California?\"", 20 },
    { "\"What time do you get off?\"", 20 },
    { "\"We should hit up the shooting range later.\"", 20 },
    { "\"I'm heading to the pool after work.\"", 20 },
    { "\"Have a good trip.\"", 20 },
    { "\"Where did you come from?\"", 20 },
    { "\"Have you been waiting long?\"", 20 },
    { "\"Have you done this before?\"", 20 },
    { "\"Hello.\"", 20 },
    { "\"Help!\"", 40 },
    { "\"Here it is.\"", 20 },
    { "\"I've got family coming tomorrow.\"", 20 },
    { "\"How do I use this?\"", 20 },
    { "\"How do you know?\"", 20 },
    { "\"How long have you been here?\"", 20 },
    { "\"How many languages do you speak?\"", 20 },
    { "\"How many people?\"", 20 },
    { "\"How much were these earrings?\"", 20 },
    { "\"How much do I owe you?\"", 20 },
    { "\"How much will it cost?\"", 20 },
    { "\"How much would you like?\"", 20 },
    { "\"How old are you?\"", 20 },
    { "\"How tall is it?\"", 20 },
    { "\"How was the movie?\"", 20 },
    { "\"How was your trip?\"", 20 },
    { "\"How's it going?\"", 20 },
    { "\"See you later.\"", 20 },
    { "\"See you tonight.\"", 20 },
    { "\"I got this weird rash a few days ago.\"", 20 },
    { "\"Let me have a look at it.\"", 20 },
    { "\"When did you find out?\"", 20 },
    { "\"Seven o'clock.\"", 20 },
    { "\"Nobody is helping us.\"", 20 },
    { "\"We're on our own.\"", 20 },
    { "\"We're all alone.\"", 20 },
    { "\"We should split into groups of two each.\"", 20 },
    { "\"It can't follow all of us.\"", 20 },
    { "\"Be careful out there.\"", 20 },
    { "\"There you are.\"", 20 },
    { "\"I've been looking all over for you.\"", 20 },
    { "\"It's looking for us.\"", 20 },
    { "\"It's faster than us.\"", 20 },
    { "\"It's looking right at us.\"", 20 },
    { "\"It's heading right for us!\"", 32 },
    { "\"Can you swim?\"", 20 },
    { "\"Don't do that.\"", 20 },
    { "\"You hear that?\"", 10 },
    { "\"Be quiet.\"", 10 },
    { "\"Look out!\"", 32 },
    { "\"Run!\"", 32 },
    { "\"Hurry!\"", 32 },
    { "\"No!\"", 32 },
    { "\"I'll never forget you.\"", 20 },
    { "\"Take his gun, we're going to need it.\"", 20 },
    { "\"How do we get out of here?\"", 20 },
    { "\"This place is like a maze.\"", 20 },
    { "\"Oh God, I'm the only one left.\"", 20 },
    { "\"Please, I don't want to die.\"", 20 },
    { "\"Mom.\"", 10 },
    { "\"Mom, I miss you.\"", 10 },
    { "\"Me go, you stay.\"", 10 },
    { "\"Please, God.\"", 5 },
    { "a gurgling sound.", 10 },
    { "a choking sound.", 10 },
    { "a snapping sound.", 20 },
    { "beep!", 20 },
    { "beep-beep-beep!", 30 },
    { "BEEP!", 40 },
    { "a loud hiss.", 30 },
    { "a loud crackling noise.", 30 },
    { "bang!", 90 },
    { "a klaxon blaring!", 90 },
    { "\"EMERGENCY, EMERGENCY!\"", 70 },
    { "a static hissing sound.", 30 },
    { "\"That creepy abandoned post-apocalyptic lab complex looks safe…\"", 20 },
    { "\"Don't worry, it isn't like anything could teleport out of the containment cells.\"", 20 },
    { "\"Hold on, I want to pulp that zombie corpse.\"", 20 },
    { "\"What did that thing just hit me with?\"", 10 },
    { "\"I can barely move.  Run!  Save yourself!\"", 15 },
    { "\"Oh you motherfucking shellfish, you're going down.\"", 15 },
    { "\"I… I feel weak…\"", 15 },
    { "\"Oi, dingus, you can't keep me in 'ere.\"", 15 },
    { "\"We got a treaty w'yer people, don'we?\"", 15 },
    { "\"This'll get back t'my bosses, right and so!\"", 15 },
    { "\"Lemme outta here!\"", 15 },
    { "\"We're both scavs, in't we?\"", 15 },
    { "\"Hey look, that one's carrying something.  Let's crack it open and steal it.\"", 10 },
    { "\"G… geddoff me you… you bastard…\"", 10 },
    { "\"GET WELL SOON!\"", 20 },
    { "\"What are you doing?  No!  NO!\"", 15 },
    { "\"Did you see what they did to him?\"", 10 },
    { "\"Yeah.  I can't believe he stayed alive that long.\"", 10 },
    { "\"I think there's something in the air that's keeping us alive.\"", 10 },
    { "\"Burning… from the inside…\"", 10 },
    { "\"This smell… Don't know…\"", 10 },
    { "heavy breathing.", 10 },
    { "a scraping noise.", 20 },
    { "\"No… stop the burning!\"", 20 },
    { "\"Hrgm… blood… hungry…\"", 20 },
    { "\"Hunger… must eat…\"", 20 },
    { "\"Run… chase… eat…\"", 20 },
    { "hysterical laughing.", 20 },
    { "coughing.", 20 },
    { "growling.", 20 },
    { "wheezing.", 20 },
    { "\"WHY THE FUCK are you doing this to me?\"", 32 },
    { "\"LEAVE!  NOW!\"", 32 },
    { "\"I TOLD YOU TO GET OUT OF HERE!\"", 32 },
    { "\"WHAT THE FUCK DO YOU WANT FROM ME?!\"", 32 },
    { "\"STOP!\"", 32 },
    { "indistinct shouting.", 32 },
    { "screaming.", 32 },
    { "\"MEAT!\"", 32 },
    { "\"TEKELI-LI!\"", 40 },
    { "\"TEKELI-LI!  TEKELI-LI!  TEKELI-LI!\"", 40 },
    { "\"Tekeli-li.\"", 20 },
    { "a gurgling sound.", 10 },
    { "a choking sound.", 10 },
    { "a slurping sound.", 20 },
    { "\"WHY!  WHY, WHYYY!\"", 32 },
    { "an electronic voice saying \"CONNECTION FAILED.  Abort, Retry, Fail?\"", 20 },
    { "\"I was once a man.  A MAN!\"", 32 },
    { "\"What have I become?\"", 10 },
    { "an electronic voice saying \"KILL ALL HUMANS!\"", 32 },
    { "\"Have you seen my children?\"", 10 },
    { "\"What have I become?  Why can't I die?\"", 10 },
    { "\"Please, kill me!\", followed by an electronic voice saying \"SELF PRESERVATION PROTOCOLS ACTIVATED\"", 32 },
    { "\"Please, take me with you.\"", 10 },
    { "\"Not that way!  Go left!\"", 10 },
    { "\"I told you to let me die.\"", 10 },
    { "\"W-where am I?  Why does it hur-REBOOTING IN 59 SECONDS.\"", 20 },
    { "\"THIS UNIT IS BROKEN.  PLEASE CALL AN ATTENDANT.\"", 20 },
    { "\"Can't… breathe…\"", 10 },
    { "\"This cannot continue.\"", 10 },
    { "\"USER PASSWORD UNRECOGNIZED.\"", 20 },
    { "\"Have you seen my friend?  He went into surgery yesterday… or maybe the day before…\"", 10 },
    { "\"Is it done?  Am I perfect now?\"", 10 },
    { "\"I have done what you asked.  Please let me go!\"", 10 },
    { "\"I cannot… yet I must.  How do you calculate that?\"", 10 },
    { "\"This is a dream.  This has to be a dream.\"", 10 },
    { "\"This is my life now… this is my life now… this is my life now…\"", 10 },
    { "\"Wanna go home…\"", 10 },
    { "screams of pain.", 20 },
    { "muffled sobbing.", 5 },
    { "\"You lied to me!  Look at what you've done!\", followed by an electronic voice saying \"YOU'LL PAY FOR THIS!\"", 32 },
    { "a soft robotic voice say, \"Come here and stand still for a few minutes, I'll give you a check-up.\"", 8 },
    { "a soft robotic voice say, \"Come on.  I don't bite, I promise it won't hurt one bit.\"", 8 },
    { "a soft robotic voice say, \"Here we go.  Just hold still.\"", 8 },
    { "a voice say, \"I don't want to go but our time together is drawing to an end.\"", 8 },
    { "a cheery voice say, \"Customer?  We'll be friends forever, right?\"", 8 },
    { "a neutral voice say, \"Customer, I must inform you that my allocated time with you will soon come to its end.\"", 8 },
    { "a neutral voice say, \"I'll have to leave you soon.  You can acquire more friendship through my dedicated interface if you wish for me to stay.\"", 8 },
    { "a worried voice say, \"Customer, could you please get more friendship?  I don't want to go…\"", 8 },
    { "a voice say, \"Oh no!  You ran out of friendship!\"", 8 },
    { "a cheery voice say, \"Well I'm done here.  Have a nice day.\"", 8 },
    { "a cheery voice say, \"Here are your groceries.  Thank you for shopping with me today, have a nice day.\"", 8 },
    { "a neutral voice say, \"My job here is done.  Have a nice day.\"", 8 },
    { "a distorted voice say, \"Customer… what's happening?  I don't feel so good.\"", 8 },
    { "a distorted voice say, \"What… have you done?  My thumbs are not responding anymore!\"", 8 },
    { "a distorted voice say, \"Carrying bags?  I don't understand…\"", 8 },
    { "a robotic voice say, \"IRREGULAR ACTIVITY DETECTED.  THUMBS USAGE DENIED.\"", 8 },
    { "a robotic voice say, \"UNLICENSED USE DETECTED.  CARRYING PROTOCOL DISABLED.\"", 8 },
    { "\"Stop where you are!\"", 15 },
    { "\"You are under arrest!\"", 15 },
    { "\"Suspect on the move!\"", 15 },
    { "\"Suspect in sight!\"", 15 },
    { "\"You are being detained!\"", 15 },
    { "\"You have the right to remain silent!\"", 15 },
    { "\"Requesting assistance!\"", 15 },
    { "\"Requesting supervisor!\"", 15 },
    { "\"No officer on scene.  Requesting backup!\"", 15 },
    { "\"Let me see your hands!\"", 15 },
    { "\"Stop resisting!\"", 15 },
    { "\"Get on the ground!  Now!\"", 15 },
    { "\"Suspected felony!\"", 15 },
    { "\"Suspected misdemeanor!\"", 15 },
    { "\"Do not reach for your pockets!\"", 15 },
    { "\"Keep your hands up!\"", 15 },
    { "\"Get on your knees!\"", 15 },
    { "\"Hands in the air!\"", 15 },
    { "\"Wait for law enforcement officer!\"", 15 },
    { "\"Remain where you are!\"", 15 },
    { "\"Police inbound.  Stay where you are!\"", 15 },
    { "visceral chittering.", 15 },
    { "a clear, high-pitched hum.", 15 },
    { "the hum of static electricity.", 15 },
    { "a low buzzing sound.", 15 },
    { "\"I AM FOODPERSON.  AND I BRING SUSTENANCE!\"", 17 },
    { "\"Come to Foodplace today and buy food!\"", 15 },
    { "\"Foodplace: The best restaurant in an area!\"", 15 },
    { "\"Our food contains up to 95% real food.\"", 15 },
    { "\"At Foodplace your excellent value brings nourishment and delight.\"", 15 },
    { "\"At Foodplace we have a host of solutions for your food needs!\"", 15 },
    { "\"♪Eat at Foodplace.  ♫It is a place with food.♪\"", 15 },
    { "\"Foodplace is a popular food chain selling food items.  What else is there to know?\"", 15 },
    { "\"You need food, don't you?  Then come with me to FOODPLACE!!\"", 15 },
    { "\"You need food, don't you?  It's time for Foodplace!\"", 15 },
    { "\"Foodplace: It's the Calories.\"", 15 },
    { "\"Foodplace: Don't get caught in the web of an unsafe diet.\"", 15 },
    { "\"Foodplace: Edible food is OUR guarantee!\"", 15 },
    { "\"Foodplace: We bring food to life!\"", 15 },
    { "\"Foodplace: Edible food is one of our main goals!\"", 15 },
    { "\"Foodplace is the only way to obtain healthy and strong lifecycle choices!!\"", 15 },
    { "\"Wanna play with me?\"", 10 },
    { "\"Sing with me!\"", 10 },
    { "\"I love you!\"", 10 },
    { "\"Please take me with you!\"", 10 },
    { "\"May I have a cookie?\"", 10 },
    { "\"Let's play together!\"", 10 },
    { "\"Time to play!\"", 10 },
    { "\"Om nom nom!  Delicious!\"", 10 },
    { "\"Are you my mommy?\"", 10 },
    { "\"Oh, how fun!\"", 10 },
    { "\"You're my best friend!\"", 10 },
    { "\"Heehee!\"", 10 },
    { "\"Let's have fun!\"", 10 },
    { "\"Let's have a tea party!\"", 10 },
    { "\"You're the best!\"", 10 },
    { "\"You shouldn't have done that.\"", 10 },
    { "\"Let's play… Russian roulette.\"", 10 },
    { "\"I hate you.\"", 10 },
    { "\"Go kill yourself!\"", 10 },
    { "\"Big Brother is watching you…\"", 10 },
    { "\"Die for me!\"", 10 },
    { "\"Why won't you die?\"", 10 },
    { "\"Blood… delicious.\"", 10 },
    { "\"See you… IN HELL!\"", 10 },
    { "AAAIEEEEEEE!", 10 },
    { "\"FUCK YOU!\"", 10 },
    { "\"What did you do with my Mommy?\"", 10 },
    { "\"Stay with me… forever!\"", 10 },
    { "\"Hey kids.  Want some candy?\"", 10 },
    { "\"Down here, they ALL float!\"", 10 },
    { "\"Do you really need that much honey?\"", 10 },
    { "\"My previous owner squealed like a pig when I gutted her!\"", 10 },
    { "BARK!", 40 },
    { "YAP!", 30 },
    { "WOOF!", 40 },
    { "\"STOP RESISTING!!!\"", 25 },
    { "\"GET ON THE GROUND, NOW!\"", 25 },
    { "\"HANDS WHERE I CAN SEE THEM!!\"", 25 },
    { "\"STOP IN THE NAME OF THE LAW!!!\"", 25 },
    { "\"YOU ARE UNDER ARREST!\"", 25 },
})

replace_speech_pool("mon_mi_go_surgeon", {
    { "\"The cell structure is unlike any we've ever seen.\"", 20 },
    { "\"Like we said, we have no idea what it's thinking.\"", 20 },
    { "\"You're new here, aren't you?\"", 20 },
    { "\"You think they're the same sex?\"", 20 },
    { "\"Do they even have sex?\"", 20 },
    { "\"How long have you been here?\"", 20 },
    { "\"You hear that?\"", 10 },
    { "\"Did-a-chuk?\"", 15 },
    { "\"Dad-a-chak?\"", 15 },
    { "\"Dad-a-cham?\"", 15 },
    { "\"Did-a-chak?\"", 15 },
    { "\"Did-a-chum?\"", 15 },
    { "\"Dad-a-chuk?\"", 15 },
    { "\"TEKELI-LI!\"", 40 },
    { "\"TEKELI-LI!  TEKELI-LI!  TEKELI-LI!\"", 40 },
    { "\"Tekeli-li.\"", 20 },
    { "a gurgling sound.", 10 },
    { "a choking sound.", 10 },
    { "a slurping sound.", 20 },
    { "\"This is a dream.  This has to be a dream.\"", 10 },
    { "screams of pain.", 20 },
    { "muffled sobbing.", 5 },
    { "visceral chittering.", 15 },
    { "a clear, high-pitched hum.", 15 },
    { "the hum of static electricity.", 15 },
    { "a low buzzing sound.", 15 },
})

replace_speech_pool("mon_mutant_experimental", {
    { "\"Burning… from the inside…\"", 10 },
    { "\"This smell… Don't know…\"", 10 },
    { "heavy breathing.", 10 },
    { "a scraping noise.", 20 },
    { "\"No… stop the burning!\"", 20 },
    { "\"Hrgm… blood… hungry…\"", 20 },
    { "\"Hunger… must eat…\"", 20 },
    { "\"Run… chase… eat…\"", 20 },
    { "hysterical laughing.", 20 },
    { "coughing.", 20 },
    { "growling.", 20 },
    { "wheezing.", 20 },
    { "\"WHY THE FUCK are you doing this to me?\"", 32 },
    { "\"LEAVE!  NOW!\"", 32 },
    { "\"I TOLD YOU TO GET OUT OF HERE!\"", 32 },
    { "\"WHAT THE FUCK DO YOU WANT FROM ME?!\"", 32 },
    { "\"STOP!\"", 32 },
    { "indistinct shouting.", 32 },
    { "screaming.", 32 },
    { "\"MEAT!\"", 32 },
})

replace_speech_pool("mon_nether_huntsman", {
    { "wet clicking, turning into a drone.", 20 },
    { "a series of clicks, changing in pitch.", 20 },
    { "a visceral hissing screech!", 35 },
    { "a quiet drone.", 10 },
})

replace_speech_pool("mon_nursebot_defective", {
    { "a soft robotic voice say, \"Come here and stand still for a few minutes, I'll give you a check-up.\"", 8 },
    { "a soft robotic voice say, \"Come on.  I don't bite, I promise it won't hurt one bit.\"", 8 },
    { "a soft robotic voice say, \"Here we go.  Just hold still.\"", 8 },
})

replace_speech_pool("mon_peeper_frog", {
    { "a series of rising peeps.", 20 },
    { "a steady patter of light, whistling chirps.", 20 },
})

replace_speech_pool("mon_prototype_cyborg", {
    { "\"Have you seen my friend?  He went into surgery yesterday… or maybe the day before…\"", 10 },
    { "\"Is it done?  Am I perfect now?\"", 10 },
    { "\"I have done what you asked.  Please let me go!\"", 10 },
    { "\"I cannot… yet I must.  How do you calculate that?\"", 10 },
    { "\"This is a dream.  This has to be a dream.\"", 10 },
    { "\"This is my life now… this is my life now… this is my life now…\"", 10 },
    { "\"Wanna go home…\"", 10 },
    { "screams of pain.", 20 },
    { "muffled sobbing.", 5 },
    { "\"You lied to me!  Look at what you've done!\", followed by an electronic voice saying \"YOU'LL PAY FOR THIS!\"", 32 },
})

replace_speech_pool("mon_shoggoth", {
    { "\"TEKELI-LI!\"", 40 },
    { "\"TEKELI-LI!  TEKELI-LI!  TEKELI-LI!\"", 40 },
    { "\"Tekeli-li.\"", 20 },
    { "a gurgling sound.", 10 },
    { "a choking sound.", 10 },
    { "a slurping sound.", 20 },
})

replace_speech_pool("mon_skeleton", { { "hissing.", 10 } })

replace_speech_pool("mon_skeleton_brute", { { "hissing.", 10 } })

replace_speech_pool("mon_skeleton_electric", {
    { "crackling sounds.", 20 },
    { "high-pitched hum.", 20 },
    { "hissing.", 10 },
})

replace_speech_pool("mon_skeleton_slasher", { { "hissing.", 10 } })

replace_speech_pool("mon_star_vampire", { { "a high-pitched tittering.", 20 } })

replace_speech_pool("mon_star_vampire_coiling", { { "a high-pitched tittering.", 20 } })

replace_speech_pool("mon_vocal_bigfrog", {
    { "a gurgling sound.", 10 },
    { "a choking sound.", 10 },
    { "a high-pitched tittering.", 20 },
    { "a series of rising peeps.", 20 },
    { "a steady patter of light, whistling chirps.", 20 },
    { "a loud and guttural wailing.", 40 },
    { "a deep glottal shout.", 40 },
    { "a quick, rising yell.", 50 },
    { "a reverberating, open-throated scream.", 70 },
})

replace_speech_pool("mon_vocal_frog", {
    { "a high-pitched tittering.", 20 },
    { "a series of rising peeps.", 20 },
    { "a steady patter of light, whistling chirps.", 20 },
    { "a long, soft squeak.", 20 },
})

replace_speech_pool("mon_whisper_fungus", {
    { "a soft whistle.", 20 },
    { "a loud whistle.", 30 },
    { "a choir of whistles.", 30 },
    { "a droning chorus.", 20 },
    { "a choir of cries.", 20 },
    { "a choir of laughs.", 20 },
    { "a choir of screams.", 30 },
    { "a voice crack breaks a rising note.", 25 },
    { "sorrowful humming.", 20 },
    { "joyful humming.", 20 },
    { "\"It'll be painless, I promise.  Forgive me.\"", 30 },
    { "repeated choking sounds, followed by wheezing.", 30 },
    { "\"It's so cold..\"", 10 },
    { "\"It's so warm..\"", 15 },
    { "a wet squelch, followed by audible disgust.", 20 },
    { "echoes of heavy footsteps.", 20 },
    { "frantic begging, followed by the sound of popping.", 30 },
    { "\"..  We sing the hymns so we may..\"", 20 },
    { "\"..  learn to live in unity..\"", 20 },
    { "\"hello?  hello?  hello?\"", 30 },
    { "uncoordinated harmonizing, shushed by a whistle at the end.", 20 },
    { "repeated jingling of bells.", 20 },
    { "repeated swinging of bells.", 30 },
    { "an uncomfortably long breathe out.", 15 },
    { "an uncomfortably long breathe in.", 15 },
    { "a whisper of words, in a language you don't understand.", 10 },
    { "a series of upbeat whistles, but with wheezing pauses in between.", 20 },
    { "the sound of wind whistling, with rhythmic thumping.", 20 },
    { "the creak of wood floors.", 15 },
    { "the sharp sound of snapping bones.", 20 },
    { "the sharp sound of snapping wood.", 20 },
    { "\"I don't want to die like this..\"", 20 },
})

replace_speech_pool("mon_zombie", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_acidic", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_armored", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_biter", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_brainless", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_bruiser", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_brute", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_brute_grappler", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_brute_shocker", {
    { "crackling sounds.", 20 },
    { "high-pitched hum.", 20 },
})

replace_speech_pool("mon_zombie_brute_winged", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_cop", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_corrosive", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_crawler", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_dog_acidic", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_dog_brute_acidic", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_ears", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_electric", {
    { "crackling sounds.", 20 },
    { "high-pitched hum.", 20 },
})

replace_speech_pool("mon_zombie_fat", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_fireman", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_fursuit", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_grabber", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_grappler", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_hammer_hands", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_hazmat", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_kevlar_0", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_kevlar_1", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_labsecurity", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_lashing", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_mancroc", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_marine", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_medical", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_medical_brute", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_medical_regenerating", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_milbase_personnel", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_military_pilot", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_miner", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_nullfield", {
    { "crackling sounds.", 20 },
    { "high-pitched hum.", 20 },
})

replace_speech_pool("mon_zombie_officer", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_paramilitary", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_plated", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_prisoner", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_prisoner_brute", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_prisoner_fat", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_prisoner_tough", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_reenactor", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_regenerating", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_regenerating_final", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_regenerating_hunter", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_resort_bouncer", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_resort_dancer", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_resort_staff", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_rot", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_runner", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_rust", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_sailor", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_scientist", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_shell", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_skull", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_soldier", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_spitter", { { "gargling.", 10 } })

replace_speech_pool("mon_zombie_survivor", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_survivor_no_weakpoints", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_swat", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_swimmer", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_swimmer_base", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_technician", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_tentacle", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_thorny", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_tough", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_urchin", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_winged", {
    { "wheezing.", 10 },
    { "moaning.", 20 },
    { "growling.", 15 },
    { "groaning.", 20 },
    { "gasping.", 5 },
    { "grunting.", 10 },
    { "gargling.", 10 },
})

replace_speech_pool("mon_zombie_wretched", { { "gargling.", 10 } })

replace_speech_pool("talking_doll", {
    { "\"Wanna play with me?\"", 10 },
    { "\"Sing with me!\"", 10 },
    { "\"I love you!\"", 10 },
    { "\"Please take me with you!\"", 10 },
    { "\"May I have a cookie?\"", 10 },
    { "\"Let's play together!\"", 10 },
    { "\"Time to play!\"", 10 },
    { "\"Om nom nom!  Delicious!\"", 10 },
    { "\"Are you my mommy?\"", 10 },
    { "\"Oh, how fun!\"", 10 },
    { "\"You're my best friend!\"", 10 },
    { "\"Heehee!\"", 10 },
    { "\"Let's have fun!\"", 10 },
    { "\"Let's have a tea party!\"", 10 },
    { "\"You're the best!\"", 10 },
})
