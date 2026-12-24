local ccb = require("ccb")

return function(add_snippets)
    add_snippets("<AMBIENT_SEWER>", {
        ccb.content.text("You think you just saw a small, worm-like creature vanish into the filthy water."),
        ccb.content.text("Some of the sewage bubbles ominously for a second, but nothing happens."),
        ccb.content.text("The foul sewer odor vanishes for a moment, only to return even stronger."),
        ccb.content.text("The foul sewer odor gets stronger, but only for a moment."),
        ccb.content.text("The foul sewer odor lets up, maybe a manhole is nearby?"),
        ccb.content.text("Something audibly scurries through one of the smaller pipes.  Maybe just a rat."),
        ccb.content.text("A pale, bloated and hairless rat cadaver floats in the sewage.  Yuck."),
        ccb.content.text("Inexplicable scratches cover the pipes.  You don't know which species they are from."),
    })
    add_snippets("<SEWER_MORALE_DEBUFF>", {
        ccb.content.text("The vile sewer smell makes you sick."),
        ccb.content.text("You gag at the sight of various unpleasantries bobbing in the sewage."),
        ccb.content.text("The claustrophobic pipes and vile stench make you reconsider your choice of coming down here."),
        ccb.content.text("You would really love some fresh air right now."),
    })
    add_snippets("<AMBIENT_SUBWAY>", {
        ccb.content.text("The trains have long grown still, and your echoing footsteps are the only thing breaking the silence.  For now."),
        ccb.content.text("The rails are slick here with a gray, quivering ooze welling up from below."),
        ccb.content.text("There is a low, droning hum emanating from the rail, making your teeth ache."),
        ccb.content.text("The layer of dust is broken by a thick trail of stinking slime leading off into the darkness."),
        ccb.content.text("The air stings like chlorine in some spots, around black splashes etched into the concrete."),
        ccb.content.text("Here and there roots already break up the ceiling.  How long will these tunnels last?"),
        ccb.content.text("The rails are warped into strange patterns, doubling back onto themselves periodically."),
        ccb.content.text("You can't shake the feeling something's watching you from the dark, just out of sight."),
        ccb.content.text("The ceiling is hidden by a bundle of ragged cables, swaying in a draft you can't seem to feel yourself."),
        ccb.content.text("A few pieces of concrete fall from the ceiling, and you hear the sound of something huge moving above you."),
    })
    add_snippets("<XEDRA_OFFICER>", {
        ccb.content.text("an almost human voice saying \"Contact, clean this up.\""),
        ccb.content.text("an almost human voice saying \"This is what we've trained for.\""),
        ccb.content.text("an almost human voice saying \"I WON'T LET YOU KILL ME!\""),
        ccb.content.text("an almost human voice saying \"Flank him, quick.\""),
        ccb.content.text("an almost human voice saying \"Get eyes on them.\""),
        ccb.content.text("an almost human voice saying \"I'm not going back.\""),
        ccb.content.text("an almost human voice saying \"The breach must be contained.\""),
    })
    add_snippets("AMBIENT_LAB_SUBWAY", {
        ccb.content.text_without_extraction("<AMBIENT_SUBWAY>"),
        ccb.content.text("These tunnels look even more utilitarian than those of the normal line, with barely any emergency lights - not that they'd help you without power, of course."),
        ccb.content.text("Do you still know where you're going?  Did you ever?"),
        ccb.content.text("You could swear you already saw this spot already.  Did you get turned around, or did the tunnels shift with you?"),
        ccb.content.text("Bullet marks pock the walls, interspersed with finger-deep scratches and dried blood."),
        ccb.content.text("A bobbing light in the distance, a flurry of movement, and a drawn-out scream.  You're alone with the darkness, again."),
        ccb.content.text("Behind you."),
        ccb.content.text("It is peaceful down here, away from the harsh sun and the noises of the new world.  You could lose yourself in the dark, still embrace of the tunnels.  Maybe you want to."),
        ccb.content.text("The tunnel's wall is covered in a thin membrane of shuddering flesh, growing (flowing?  crawling?) from a broken pipe.  You keep your distance."),
        ccb.content.text("You notice a single line of three-fingered footprints, starting on the floor but continuing without pause on the walls before disappearing in a hole on the ceiling that's dripping sticky, bluish ichor."),
        ccb.content.text("There is a shimmering spot above the rails.  Looking through, you can see the night sky and hear something howl with hatred and hunger.  You're certain it could not pass through an opening so small.  You're also certain the gateway will grow."),
        ccb.content.text("The wall is carpeted by green-gray mushrooms, their caps turning towards you with anticipation."),
        ccb.content.text("The wall's concrete is warped into a spiral relief, drawing your eye inexorably to its center.  You force yourself to look away, and feel something shift behind the wall."),
    })
    add_snippets("play_piano", {
        ccb.content.text("You play a short, light-hearted ditty."),
        ccb.content.text("You play a deep, sonorous symphony."),
        ccb.content.text("You play a short requiem."),
        ccb.content.text("You play a few notes, but nothing comes to you."),
        ccb.content.text("You want to be Mozart, but the best you can do is Schubert."),
    })
    add_snippets("epilogue_factions", {
        { id = "epilogue_faction_default", text = ccb.content.text("    You and everyone who followed you are forgotten among the billions lost in the Cataclysm…") },
        { id = "epilogue_faction_your_followers_0", text = ccb.content.text("    You and everyone who followed you are forgotten among the billions lost in the Cataclysm…") },
        { id = "epilogue_faction_your_followers_150", text = ccb.content.text("    Your followers will not forget you.  Through years of struggle, they survive the terrors of the Cataclysm.  For this, the legacy of your deeds will live on in the generations your efforts gave a fighting chance…") },
        { id = "epilogue_faction_your_followers_FM", text = ccb.content.text("    The Free Merchants will not forget you.  For your support in their time of need, they contribute greatly to the development of the community established by you and your followers…") },
        { id = "epilogue_faction_your_followers_revolt", text = ccb.content.text("    The people of Tacoma will not forget you.  As you helped them develop the facilities needed to survive the apocalypse, they too help your followers harness the means of production…") },
        { id = "epilogue_faction_your_followers_OG", text = ccb.content.text("    The soldiers of the Old Guard will not forget you.  In bringing together the survivors of the Cataclysm, you have sown the seeds for a new birth of Freedom.  For this, your legend will survive as long as the Old Guard does…") },
        { id = "epilogue_faction_balthazar_0", text = ccb.content.text("    Struggling for resources, Balthazar sacrificed a lot to get into a position where they could expand.  Ultimately the sacrifices were too great for them to achieve their goals and their bunker was eventually overrun…") },
        { id = "epilogue_faction_balthazar_150", text = ccb.content.text("    Having amassed a big corporation's worth of industry, Balthazar succeeded in some of their goals and started wiping out their enemies.  Sadly they couldn't keep up with the ever-changing enemies and eventually ran out of resources through attrition…") },
        { id = "epilogue_faction_balthazar_500", text = ccb.content.text("    Controlling enough industry to jumpstart a new country, Balthazar kept working on building more industry, and more machines.  Eventually they started a serious effort at wiping out all causes of zombies around their area.  Even after many years you can see the robots fight an endless war…") },
        { id = "epilogue_faction_old_guard_0", text = ccb.content.text("    Locked in an endless battle, the Old Guard was forced to consolidate their resources in a handful of fortified bases along the coast.  Without the men or material to rebuild, the soldiers that remained lost all hope…") },
        { id = "epilogue_faction_old_guard_150", text = ccb.content.text("    The steadfastness of individual survivors after the Cataclysm impressed the tattered remains of the once glorious union.  Spurred on by small successes, a number of operations to re-secure facilities met with limited success.  Forced to eventually consolidate to large bases, the Old Guard left these facilities in the hands of the few survivors that remained.  As the years passed, little materialized from the hopes of rebuilding civilization…") },
        { id = "epilogue_faction_old_guard_thrive", text = ccb.content.text("    The steadfastness of individual survivors after the Cataclysm impressed the tattered remains of the once glorious union.  Spurred on by numerous strategic successes, a number of operations to re-secure facilities succeeded thanks to the support of various surviving communities.  While some remained cautious of submitting themselves to the Old Guard's authority, nostalgia for the old world and the promise of security from the new rallied many more to their flag…") },
        { id = "epilogue_faction_free_merchants_0", text = ccb.content.text("    Life in the refugee shelter deteriorated as food shortages and disease destroyed any hope of maintaining a civilized enclave.  The merchants and craftsmen dispersed to found new colonies but most became victims of marauding bandits.  Those who survived never found a place to call home…") },
        { id = "epilogue_faction_free_merchants_150", text = ccb.content.text("    The Free Merchants struggled for years to keep themselves fed but their once profitable trade routes were plundered by bandits and thugs.  In squalor and filth the first generations born after the Cataclysm are told stories of the old days when food was abundant and the children were allowed to play in the sun…") },
        { id = "epilogue_faction_free_merchants_thrive", text = ccb.content.text("    With the success of Tacoma and the return of the Old Guard, the Free Merchants were able to expand their reach throughout the region.  In every settlement they had a partner, and in every venture they had a stake.  In the safety of their gilded compounds, food was abundant, and the first children born after the Cataclysm were free to play in the sun…") },
        { id = "epilogue_faction_tacoma_commune_0", text = ccb.content.text("    The fledgling outpost was abandoned a few months later.  The external threats combined with low crop yields caused the Free Merchants to withdraw their support.  When the exhausted migrants returned to the refugee center they were turned away to face the world on their own.") },
        { id = "epilogue_faction_tacoma_commune_150", text = ccb.content.text("    The commune continued to grow rapidly through the years despite constant external threat.  While maintaining a reputation as a haven for all law-abiding citizens, the commune's leadership remained loyal to the interests of the Free Merchants.  Hard labor for little reward remained the price to be paid for those who sought the safety of the community.") },
        { id = "epilogue_faction_tacoma_commune_revolt", text = ccb.content.text("    Through the years, the commune would continue to rapidly grow despite constant external threats.  In a surprising twist then, the greatest threat would turn out to be an internal one.  The collapse of the Free Merchant traders plunged the Commune's leadership into a period of significant infighting, and seeing an opportunity, the survivors of the Commune quickly moved to oust them.  Afterwards, the settlement was re-organized under a democratically elected council and the resources of Tacoma were distributed by need and popular vote.  The Commune would soon earn a reputation as a place where the struggles of the wasteland were shared, and where the horrors of the world were faced together.") },
        { id = "epilogue_faction_tacoma_commune_150_OG", text = ccb.content.text("    When the Old Guard came for their support, the Commune's leadership was happy to accept, though not without conditions.  Lucrative contracts and the exclusive rights to inter-settlement trade routes made the Free Merchants virtual merchant royalty overnight.  While many survivors would grumble, none could deny that wherever the Old Guard went, the Free Merchants would bring their prosperity with them, for a price of course.") },
        { id = "epilogue_faction_tacoma_commune_revolt_OG", text = ccb.content.text("    When the Old Guard came for their support, the citizens of the Commune were extremely resistant to surrendering their autonomy to this 'new' power.  However, the Old Guard, desperate to find footholds in the region, proved more amicable to their demands than they expected.  In exchange for representation in the Provisional Congress on Nantucket island, and the Old Guard's support in organizing other settlements like Tacoma in their territory, the Tacoma Commune would surprise many by voting to join the new union.  When asked for a comment on the vote, the First Speaker of the Tacoma Council simply said, 'out of many, one.'") },
        { id = "epilogue_faction_isolated_road_0", text = ccb.content.text("    The artisans continued to work for a time.  However a lack of trade and connection left them doomed from the beginning.  At some point the properties became abandoned with no signs of the former inhabitants.") },
        { id = "epilogue_faction_isolated_road_150", text = ccb.content.text("    The artisans became a corner stone of the survivor community and economy.  Cody's infectious desire for sharing helped bridge gaps with other groups and Jay's 'banking' service became crucial to maintaining security.") },
        { id = "epilogue_faction_wasteland_scavengers_0", text = ccb.content.text("    The lone bands of survivors who wandered the now alien world dwindled in number through the years.  Unable to compete with the growing number of monstrosities that had adapted to live in their world, those who did survive lived in dejected poverty and hopelessness…") },
        { id = "epilogue_faction_wasteland_scavengers_150", text = ccb.content.text("    The scavengers who flourished in the opening days of the Cataclysm found an ever increasing challenge in finding and maintaining equipment from the old world.  Enormous hordes made cities impossible to enter while new eldritch horrors appeared mysteriously near old research labs.  But on the fringes of where civilization once ended, bands of hunter-gatherers began to adopt agrarian lifestyles in fortified enclaves…") },
        { id = "epilogue_faction_hells_raiders_0", text = ccb.content.text("    The raiders grew more powerful than any other faction as attrition destroyed the Old Guard.  The ruthless men and women who banded together to rob refugees and pillage settlements soon found themselves without enough victims to survive.  The Hell's Raiders were eventually destroyed when infighting erupted into civil war but there were few survivors left to celebrate their destruction.") },
        { id = "epilogue_faction_hells_raiders_150", text = ccb.content.text("    Fueled by drugs and rage, the Hell's Raiders fought tooth and nail to overthrow the last strongholds of the Old Guard.  The costly victories brought the warlords abundant territory and slaves but little in the way of stability.  Within weeks, infighting led to civil war as tribes vied for leadership of the faction.  When only one warlord finally secured control, there was nothing left to fight for… just endless cities full of the dead.") },
        { id = "epilogue_faction_hells_raiders_stalemate", text = ccb.content.text("    Unable to overcome the forces of the Old Guard, the Hell's Raiders found themselves trapped in a grueling war of attrition…") },
        { id = "epilogue_faction_hells_raiders_collapse", text = ccb.content.text("    …though in the end, they simply couldn't keep up. With the survivors of the wasteland becoming more organized by the day, the Hell's Raiders found it more and more difficult to find easy prey to loot and pillage.  Before long, the once feared raiders found themselves on the defensive as the resurgent Old Guard began to assault their outposts and dismantle their hierarchy of command.  Those that weren't killed were forced to flee into the untamed west, the memory of their terror slowly fading like a bad dream.") },
        { id = "epilogue_faction_robofac_0", text = ccb.content.text("    Despite Melchior's enlightened leadership, shortages and crises plagued Hub 01 from the first day of the Cataclysm.  The researchers and administrators among the surviving staff lacked the practical skills to survive in the savage new world.  As Hub 01's systems collapsed from a lack of maintenance, the few survivors fled the building to be killed by the zombies and bandits.") },
        { id = "epilogue_faction_robofac_150", text = ccb.content.text("    Melchior's enlightened leadership, combined with practical skills provided by mercenary survivors, allowed Hub 01 to flourish briefly.  It became a mecca for advanced technology, selling off devices and equipment that could no longer be reproduced.  Despite this, Hub 01 was never able to expand sufficiently to renew its own population, nor was it able to unite with any other prosperous community, nor could enough trustworthy mercenaries (or staff) be recruited to replace those who died in its defense.  Hub 01 fell into disrepair and ruin.  After the air processing facility was overtaken by mold, the remaining staff of Hub 01 fled the building and were killed by zombies and bandits.  Melchior's drones - possibly by design - were incapable of maintaining themselves without human hands, and stopped working a few months later.  Without regular maintenance, Melchior's own systems also fell to ruin, and less than a decade after the Cataclysm, humanity's first AI powered down and was forgotten.") },
        { id = "epilogue_faction_robofac_thrive", text = ccb.content.text("    Melchior's enlightened leadership, backed-up with the muscle of numerous mercenary survivors, allowed Hub 01 to flourish on its' own for a time.  However, while the staff of Hub 01 preferred to ignore the people of the region, the looming shortages of advanced resources and personnel forced them to expand their search for resources.  By prying the secrets of CBMs from the Exodii, Hub 01 was able to recruit and retain an enhanced mercenary force which proved capable of protecting them for years after the Cataclysm.") },
        { id = "epilogue_faction_robofac_thrive_OG", text = ccb.content.text("    While still technically being employees (or property, in Melchior's case) of the federal government, the staff of Hub 01 were initially very reluctant to have anything to do with the Old Guard.  However, the connections and resources of the Old Guard gave them significant leverage in negotiations between the two factions.  After much debate, Hub 01 would eventually vote to rejoin the government in exchange for its' support of the Hub's research.") },
        { id = "epilogue_faction_isherwoods_0", text = ccb.content.text("    Life on the farm grew tense as new horrors sprung from the world.  The Isherwoods were plagued by undead hordes and the encroachment of triffids.  When an otherworldly mold took over the fields, the family was forced to move.  The farm was later found abandoned, the fields black with ash…") },
        { id = "epilogue_faction_isherwoods_150", text = ccb.content.text("    The generational land of the Isherwoods came to flourish following <the_cataclysm>, helping to feed nearby settlements.  Survivors flocked to learn botany, animal handling, and backwoods remedies, eventually forming a small community…") },
        { id = "epilogue_faction_isherwoods_OG_FM", text = ccb.content.text("    After they shot an Old Guard envoy to the farm, a bounty was placed on the Isherwood family.  With the Isherwoods forced from their home, the farm was quickly purchased by the Free Merchants and converted into a very profitable plantation…") },
        { id = "epilogue_faction_isherwoods_OG", text = ccb.content.text("    After they shot an Old Guard envoy to the farm, a bounty was placed on the Isherwood family.  When the father pleaded guilty to killing the man, the remaining Isherwoods were allowed to return to their farm, albeit with planners from Tacoma…") },
        { id = "epilogue_faction_lapin_0", text = ccb.content.text("    Mr. Lapin continued his remote life in the wilderness, teaching whoever would visit.  The survivors who came slowly dwindled, until they stopped entirely.  Mr. Lapin was found dead several years later following a heart attack.  His body had decomposed to skeletal remains…") },
        { id = "epilogue_faction_lapin_150", text = ccb.content.text("    The knowledge Mr. Lapin taught attracted a slew of individuals, who constructed makeshift housing to study with him.  As more people came, they formed a small community…") },
        { id = "epilogue_faction_prisoners_0", text = ccb.content.text("    The former prisoners may have gained their freedom during <the_cataclysm>, but remained trapped on the island, surrounded by carnivorous terrors.  Infighting and near-starvation destroyed the group when one of them found a boat and attempted to steal it.  Those who remained took the craft and sailed away, never to be seen again…") },
        { id = "epilogue_faction_prisoners_150", text = ccb.content.text("    The prisoners succeeded in their escape and sailed to the mainland.  They found <the_cataclysm> unforgiving and harsh, struggling to survive.  When two of them died in a shootout with a Hell's Raiders caravan, they packed all their possessions and sailed back to the prison, which they transformed into a fortress away from the world…") },
        { id = "epilogue_faction_exodii_0", text = ccb.content.text("    Despite their extensive knowledge of the undead, the Exodii had great difficulty in their scavenging efforts.  A war with the Hell's Raiders proved to be successful, but heavily taxed their machinery and supplies.  Several years after their arrival, a group of mercenaries employed by them returned to the fortress, only to find it has mysteriously disappeared, with a slew of broken machinery scattered about…") },
        { id = "epilogue_faction_exodii_150", text = ccb.content.text("    The extensive knowledge and industrial might of the Exodii proved to be their saving grace in <the_cataclysm>.  They developed extensive connections to other groups of survivors, selling advanced machinery and educating numerous individuals on electronics, welding, and engineering.  Over the years, a town formed around the castle, becoming a thriving bastion among the dead…") },
        { id = "epilogue_faction_gods_community_0", text = ccb.content.text("    The Church Community struggled following the Cataclysm, constantly low on food and basic supplies.  The relative worthlessness of icons to outsiders and their general unfriendliness stifled commerce with remaining survivor groups.  They became more fanatical as time went on, becoming estranged, destitute, and forgotten by the outside world…") },
        { id = "epilogue_faction_gods_community_150", text = ccb.content.text("    The Church Community grew into a flourishing refuge in the years following the Cataclysm.  A change in leadership to moderate and inclusive stances vastly improved outside relations, helping to reinforce the value of the icon and spreading Christianity across the wasteland…") },
        { id = "epilogue_faction_the_great_library_0", text = ccb.content.text("    The struggling survivors at the community college campus ran out of food and abandoned the area.  Some found a place with other survivor groups but most failed to find another safe place and were lost.") },
        { id = "epilogue_faction_the_great_library_150", text = ccb.content.text("    The library continued to grow through the years despite constant survival challenges and internal battles over the direction of the campus.  While maintaining a reputation as a haven for learning and adaptation to this new world, the library's leadership developed and spread some pragmatic understanding of how to stay alive.  The collection grew and became famous among survivors as a resource for vital survival skills as well as a distraction from the terrors of the world.") },
    })
    add_snippets("epilogue_npc_male", {
        { id = "epilogue_npc_male_1", text = ccb.content.text("     Died several years later at the hands of a Hell's Raiders band.  Till the end, he held out hope that his daughter was still alive in the wasteland.") },
        { id = "epilogue_npc_male_2", text = ccb.content.text("     Was making his way to Michigan to search for family when he broke his leg in the woods.  Died of hypothermia a week later.  A note found with his body read, 'I wish I could have saved her.'") },
        { id = "epilogue_npc_male_3", text = ccb.content.text("     Survived for a number of years and made a name for himself among other survivors.  Eventually he began augmenting himself with bionics… when a failed surgery left him permanently blind he committed suicide without leaving a note.") },
        { id = "epilogue_npc_male_4", text = ccb.content.text("     Met with some success as a craftsman working in a small survivor outpost.  Eventually he married a young refugee and had two children.  Died during a typhoid outbreak a few years later.  Survived by only his three year old son.") },
        { id = "epilogue_npc_male_5", text = ccb.content.text("     Became a skilled mechanic and assisted a number of refugees searching for settlements.  He left one day on a routine trading run and failed to return.  His wrecked truck was located by a scavenger band but he was never seen again.") },
        { id = "epilogue_npc_male_6", text = ccb.content.text("     Became a game hunter and trapper.  Eventually he left on a hunting trip never to be seen again.  Attempts to locate him were called off when one of the searchers disappeared without a trace.") },
        { id = "epilogue_npc_male_7", text = ccb.content.text("     Went on to enlist in the Old Guard.  Was killed in action a year later fighting the Hell's Raiders in Vermont.  In his will he requested that all entitlements and property be transferred to a young lady he had met while guarding a FEMA camp.  Was survived by the young lady and a newborn son.") },
        { id = "epilogue_npc_male_9", text = ccb.content.text("     Became a laborer for hire in any outpost that needed assistance.  Was hanged for stealing from an employer; weeks later it was revealed the employer never had the resources nor intention to pay him.") },
        { id = "epilogue_npc_male_10", text = ccb.content.text("     Never spent much time around settlements after your death.  Was last seen near the Adirondacks in New York.") },
        { id = "epilogue_npc_male_11", text = ccb.content.text("     Died of an infected bite a few weeks later.  Before he passed he told those present, 'Now I've lost everything in this world… but you haven't.  Keep searching, the world is big enough that there has to be a place out there that hasn't been overrun.'") },
        { id = "epilogue_npc_male_12", text = ccb.content.text("     Managed to contract some form of fungal infection a few months after your passing.  Unable to find treatment, he asked to be put down while listening to someone read from his favorite novel, Don Quixote.") },
        { id = "epilogue_npc_male_13", text = ccb.content.text("     Became a self-taught chemist and medic.  His work eventually led him to a life of alcohol abuse and morphine addiction.  Overdosed one night when left unattended.  The community he helped said, 'He was probably the best thing to happen to us in years… there just isn't any turning back when you lose all hope.'") },
        { id = "epilogue_npc_male_14", text = ccb.content.text("     Went on to become a notable scout and urban explorer.  Was tragically killed when cornered in an abandoned store when scavenging with a group of unskilled survivors.") },
        { id = "epilogue_npc_male_15", text = ccb.content.text("     After your death he became a reclusive but friendly guy.  His continued supply runs helped keep many survivor colonies alive through the years.  Unfortunately, he bled to death over the course of several days after having stepped on a landmine intended to target local raiders.") },
        { id = "epilogue_npc_male_16", text = ccb.content.text("     Lost his way long before he met you.  The Cataclysm offered him the chance to denounce the former vices that had led to his incarceration… an offer that went unanswered.  After you were killed, he returned to hunting those he saw as weak.  The number of people he murdered is unknown but prior to his execution he claimed that, 'butchering the dead was never as fun as the living.'") },
        { id = "epilogue_npc_male_17", text = ccb.content.text("     Found new meaning in life after your death.  Although he never informed you, his felonies in the departed world had prevented him from ever having a real place in society.  With the destruction of existing criminal records he took it upon himself to prove his worth to his fellow man.  Died from a heart attack while alone on a trip many years after the Cataclysm.") },
        { id = "epilogue_npc_male_18", text = ccb.content.text("     Spent his entire life secretly addicted to one substance or another.  After your death he briefly worked as a laborer in a survivor camp before losing his grip on reality due to various side effects associated with his drugs of choice.  He died from complications due to a seizure.  In his last moments he saw Porkey the pig exclaim, 'That's all folks!' before an animated audience.") },
        { id = "epilogue_npc_male_19", text = ccb.content.text("     Was never known as a particularly brave individual nor an emotionally stable one.  His regret for not helping people during the opening days of the Cataclysm led him to attempt suicide multiple times in the years that followed.  Life improved briefly when he married a fellow survivor but was shattered when his spouse was killed by members of a mysterious apocalypse cult.  He was killed when he attempted to sneak into the cult's compound to enact revenge himself.") },
        { id = "epilogue_npc_male_20", text = ccb.content.text("     Spent the remainder of his life assisting one adventurer party or another.  Eventually his luck ran out when he became ill after eating something rotten.  Was abandoned by his party in an infested neighborhood, never to be seen again.") },
        { id = "epilogue_npc_male_21", text = ccb.content.text("     Died from sepsis a few weeks after you.  The cut on his leg that ultimately killed him would have been easily treatable in nearly any other situation.  His final wish was that he be allowed to drink himself into his grave.  Upon consideration, the party that he was with opted to shoot him in the head and divide his belongings rather than waste the alcohol.") },
        { id = "epilogue_npc_male_22", text = ccb.content.text("     Worked hard following your death to organize his own band of survivors.  Went on to marry and have two children that were raised and taught every survival skill they would ever need.  His past eventually caught up to him when he ran afoul with an Old Guard colonel.  Since he fled his post as a National Guard soldier during the Cataclysm he was hanged for desertion despite the protests of a huge number of survivors that had benefited from his service over the years.") },
        { id = "epilogue_npc_male_23", text = ccb.content.text("     Went on to the coast and salvaged a small sailboat.  Despite the protests of those that knew him, his decision to sail in search of some uninhabited tropical paradise in the north Atlantic was final.  His disappearance after starting the journey was described by his fellow survivors as 'a waste of a perfectly good boat.'") },
        { id = "epilogue_npc_male_24", text = ccb.content.text("     Within a few weeks of your death he was robbed by a pair of bandits.  For attempting to resist their demands they broke both of his arms in multiple places.  Alone and wounded it took nearly a month before he found refuge and primitive medical assistance with other survivors.  Having lost his ability to grasp or lift, he spent the last few years of his life begging for food and relying on charity from his fellow survivors.") },
        { id = "epilogue_npc_male_25", text = ccb.content.text("     Trained under your guidance, he became a renowned abomination hunter.  With what weapons he could salvage he led parties to reclaim town after town from the undead and other horrors that wandered the wasteland.  His success was temporal as monsters migrated into the cleared territories as quickly as he could clear them.  His life ended when antibiotic resistant infection spread between his countless minor wounds.") },
        { id = "epilogue_npc_male_26", text = ccb.content.text("     Renounced the adventurous lifestyle after your death and chose to establish a self sufficient camp away from the horrors found in the old cities.  His attempts at solitude were in vain as otherworldly visitors began to prey upon the weak and isolated.  The last moments of his life were spent in bewilderment and horror as he was awoken one night to an alien insect the size of a man opening his cabin's door and screaming in a dozen perfectly human voices as it flew straight at him.") },
        { id = "epilogue_npc_male_27", text = ccb.content.text("     Was detained and handcuffed by a police robot on multiple counts of looting and vandalism that were tracked and recorded by the few remaining security systems.  While being held on the ground awaiting additional police response units he was torn to pieces by the undead that were attracted by the commotion.") },
        { id = "epilogue_npc_male_28", text = ccb.content.text("     Became a hunter after your death, living alone in the woods.  Traced back to his cabin, he was murdered and devoured in his sleep by an actual cannibal.") },
        { id = "epilogue_npc_male_29", text = ccb.content.text("     Survived for many years, and became a renowned scavenger, eventually setting up a small shop in a Free Merchant outpost.  Survived by two sons, he died after a rare artifact poisoned his blood with acid.") },
        { id = "epilogue_npc_male_30", text = ccb.content.text("     He wandered and scavenged the land for years after your death, eventually becoming a skilled mechanic.  Employed by the Free Merchants, he lived a comfortable, if rather uneventful life, dying of cancer, a rare luxury these days.") },
        { id = "epilogue_npc_male_31", text = ccb.content.text("     Became truly depressed after your death and hid in the woods.  If rumors are to be believed, he spent years living as a deranged hermit in a distant cave, worshiping stones and sacrificing dogs.") },
        { id = "epilogue_npc_male_32", text = ccb.content.text("     After your death, he became obsessed with preserving old knowledge and eventually became known as 'the lorekeeper'.  Hired by the Old Guard as a librarian, he spent his life among dusty old books, trying to convince others of their value.  He even changed his name to Frederic Bastiat, in honor of an old French philosopher.") },
        { id = "epilogue_npc_male_33", text = ccb.content.text("     He found faith after your death, eventually joining an Anglican community and becoming a Vicar.  The crucifix provided him with a sense of meaning, before dying horribly at the hands of raiders.  He was still praying when they roasted him alive.") },
        { id = "epilogue_npc_male_34", text = ccb.content.text("     Lost and damned, he joined a bloody cult after your death, kidnapping and sacrificing young women.  His entire group was killed after being discovered by the Old Guard.  His head was put on a spike as a reminder that cultists will not be tolerated.") },
        { id = "epilogue_npc_male_35", text = ccb.content.text("     He did not survive for long after your death.  Electrocuted in an old cellar, he kept screaming your name.  His body was never found.") },
        { id = "epilogue_npc_male_36", text = ccb.content.text("     Survived you by just a few days, he drowned trying to escape from a horde.") },
        { id = "epilogue_npc_male_37", text = ccb.content.text("     He wandered alone for days, before finding a Free Merchant outpost.  He spent a few years as a caravan guard, often drinking himself half blind and enjoying any woman he could find.  Booze made his grip unsteady and he was eventually fired.  He died of alcohol poisoning the same day.") },
        { id = "epilogue_npc_male_38", text = ccb.content.text("     Obsessed with the idea of settling down, he eventually found love and retired to a farm in the middle of nowhere.  Relatively safe from the monsters, he thrived for years.  Survived by seven sons and two daughters.") },
        { id = "epilogue_npc_male_39", text = ccb.content.text("     Became famous in the wastes after finding an old brewery and copying their recipe.  His chilled beer, a known delicacy, is traded far and wide by the Free Merchants.") },
        { id = "epilogue_npc_male_40", text = ccb.content.text("     Found a whole cellar of single malt whisky.  Drank himself to death.") },
        { id = "epilogue_npc_male_41", text = ccb.content.text("     Depressed after your death, he would hang himself after just a few days.") },
        { id = "epilogue_npc_male_42", text = ccb.content.text("     Wandered for months, before finding a small community that would accept him.  Became a farmer and spent the rest of his uneventful life tending to crops, glad that he was no longer alone.") },
        { id = "epilogue_npc_male_43", text = ccb.content.text("     Obsessed with finding 'the Cure', he died a few weeks later in an old lab, torn to shreds by a security turret.") },
        { id = "epilogue_npc_male_44", text = ccb.content.text("     Became a runner for the Refugee Center and died after a few months.") },
        { id = "epilogue_npc_male_45", text = ccb.content.text("     Joined a raider gang and died in a firefight a few weeks later, trying to rob a Free Merchant caravan.") },
        { id = "epilogue_npc_male_46", text = ccb.content.text("     Traveled north, he eventually found an intact baseball field and built a prosperous farming community there.") },
        { id = "epilogue_npc_male_47", text = ccb.content.text("     He spent the rest of his short life looking for a new fix.  Died of an overdose in an abandoned basement.") },
        { id = "epilogue_npc_male_48", text = ccb.content.text("     Traveled south and joined a small fishing village.  Died a few years later in a raider attack, alongside his young son.") },
        { id = "epilogue_npc_male_49", text = ccb.content.text("     Thoroughly terrified by your death, he retired to an old LMOE shelter, vowing never to leave.  He died of starvation inside.") },
        { id = "epilogue_npc_male_50", text = ccb.content.text("     He became a very prosperous game hunter, trading meat and furs, and providing many settlements with food in exchange for booze and male company.  He died years later of an STD.") },
        { id = "epilogue_npc_male_51", text = ccb.content.text("     Retired to the woods, he spent the rest of his life fishing and hunting in a desolate cabin, rarely interacting with anyone else.") },
        { id = "epilogue_npc_male_52", text = ccb.content.text("     Died en route to California, deliriously dreaming of a better life as he was slowly devoured by spiders.") },
        { id = "epilogue_npc_male_53", text = ccb.content.text("     He tried to cope with loneliness after your death, but failed.  He was blind drunk when a group of zombies found his hideout and didn't stand a chance.") },
        { id = "epilogue_npc_male_54", text = ccb.content.text("     He didn't survive for long, waking up to a horde of zombies.  They smashed through his fortified windows in a pinch and only the last bullet prevented him from being devoured alive.") },
        { id = "epilogue_npc_male_55", text = ccb.content.text("     He got sick soon after your death, and died without any medical help.  His last words were 'Why did I live long enough to suffer like that?'") },
        { id = "epilogue_npc_male_56", text = ccb.content.text("     Went mad soon after learning of your death, leading him to believe he was the predestined savior who would bring sinners into paradise.  Ended up perishing in a siege against the Hell's Raiders that lasted for a grueling, protracted month.") },
        { id = "epilogue_npc_male_57", text = ccb.content.text("     He had a dream he told no other about.  It was a grand ideal, a fantasy out of a long-dead era.  He aspired to become a leader who would shield humanity from the tribulations of the new world.  He gathered survivors and built a settlement with the fledging numbers he had.  They held out for as long as they could, but the dream of civilization could not flourish.  He died a heartbroken man.") },
        { id = "epilogue_npc_male_58", text = ccb.content.text("     He had a dream he told no other about.  It was a grand ideal, a fantasy out of a long-dead era.  He aspired to become a leader who would shield humanity from the tribulations of the new world.  He gathered survivors and built a settlement with the fledging numbers he had.  With his unshakeable spirit and exceptional talent, he managed to lift up his people into a brighter dawn.  Before long, his realm encompassed vast swaths of land.  He honored you as one of the founders of his kingdom.") },
        { id = "epilogue_npc_male_59", text = ccb.content.text("     Lived a troubled life after your passing.  Trusting no one but himself, he struggled viciously at the end of the world.  Through great effort, he formed a minor village that would end up becoming a safe haven for mutants.  In their humble hovel, he would later be acclaimed as a saint.") },
        { id = "epilogue_npc_male_60", text = ccb.content.text("     He increasingly grew fanatical as the whole world decayed around him.  In due time, he saw himself as something more than human.  Arriving at an abandoned cathedral, he climbed to the top of its spire before ringing the bells again and again.  He belched out holy harangues at the heathens below and laughed maniacally as the undead eventually tore through his body.") },
        { id = "epilogue_npc_male_61", text = ccb.content.text("     Started fervently devouring the Gospel and soon had absolute conviction that he was the Godson.  In his anguished throes of madness, he ended up seeing the vision of a land without sin over the horizon as he stepped off the edge of a skyscraper.  Upon cold lips, his last breath was uttered.  'Eden.'") },
        { id = "epilogue_npc_male_62", text = ccb.content.text("     He lost his mind as he witnessed the death of all around him.  He began to accept the notion that he brought about all this chaos.  With bloody tears streaming down his cheeks, he sacrificed himself to save the world.") },
        { id = "epilogue_npc_male_63", text = ccb.content.text("     He lived desperately in the Cataclysm for a few years before meeting a female survivor while digging through a dumpster.  Both were wary of one another and were soon at each other's throats.  Neither side secured a victory.  Wounded and scarred, they each went to their respective hideouts.  Not long after, they met again.  The woman initiated a conversation with him, asking for his help.  It was foolish to fight when they could work together instead.  He acquiesced.  In this cruel and forlorn world, they soon fell in love.  If they had each other, everything would be all right.  Decades passed and they grew old holding hands.  One day, the wife fell ill, and with her dying breath, she said she was happy all these years with him.  Stay strong without me.  The husband wept and laid down beside his wife.  Without you, nothing else matters.  He swallowed a bitter poison and departed this world to find his wife who was waiting for him.") },
    })
    add_snippets("epilogue_npc_female", {
        { id = "epilogue_npc_female_1", text = ccb.content.text("     Committed suicide rather than fall into the hands of the Hell's Raiders.  Till the end, she held out hope that her son was still alive in the wasteland.") },
        { id = "epilogue_npc_female_2", text = ccb.content.text("     Was making her way to Ohio to search for family when she consumed a number of poisonous roots.  Over the course of three or four days she passed.  A note found with her body read, 'I wish I could have saved him.'") },
        { id = "epilogue_npc_female_3", text = ccb.content.text("     Survived for a number of years and made a name for herself among other survivors.  Eventually she began experimenting with mutagen… when a mutation left her permanently disfigured and in pain she committed suicide without leaving a note.") },
        { id = "epilogue_npc_female_4", text = ccb.content.text("     Met with some success as a craftswoman working in a small survivor outpost.  Eventually she married a refugee and had one child.  Died during childbirth a few years later.  Survived by her husband and two year old daughter.") },
        { id = "epilogue_npc_female_5", text = ccb.content.text("     Became a skilled mechanic and assisted a number of refugees searching for settlements.  She left one day driving a number of migrants to another settlement when she disappeared.  No trace of her or the vehicle was ever found.") },
        { id = "epilogue_npc_female_6", text = ccb.content.text("     Became a game hunter and trapper.  Eventually she left on a hunting trip never to be seen again.  Attempts to locate her were called off when a shredded jacket was found.") },
        { id = "epilogue_npc_female_7", text = ccb.content.text("     Went on to enlist in the Old Guard.  Was captured a year later fighting the Hell's Raiders in the disastrous Vermont campaign.  The hasty rescue mission that followed was one of the major defeats that forced the Old Guard to abandon the area.  It is unknown if she survived.") },
        { id = "epilogue_npc_female_8", text = ccb.content.text("     Became a laborer for hire in any outposts that needed assistance.  Was wrongly shot by her employer during a wage dispute.") },
        { id = "epilogue_npc_female_9", text = ccb.content.text("     Never spent much time around settlements after your death.  Was last seen near the old Canadian border.") },
        { id = "epilogue_npc_female_10", text = ccb.content.text("     Died of an infected bite a few weeks later.  Before she passed she told those present, 'I've outlived everyone that I have ever loved.  If anything death is a few months late'.") },
        { id = "epilogue_npc_female_11", text = ccb.content.text("     Managed to contract some form of infection a few months after your passing.  Unable to find treatment she asked to be put down while listening to someone read from her favorite novel, A Tale of Two Cities.") },
        { id = "epilogue_npc_female_12", text = ccb.content.text("     Became a self-taught chemist and medic.  Her work eventually led her to a life of alcohol abuse and morphine addiction.  Overdosed one night when left unattended.  The community she helped said, 'I've never known a nicer woman nor one who had fought off depression for so long.'") },
        { id = "epilogue_npc_female_13", text = ccb.content.text("     Went on to become a notable scout and urban explorer.  Was tragically killed by one of her students when leading a group of unskilled survivors on a night supply raid.") },
        { id = "epilogue_npc_female_14", text = ccb.content.text("     After your death she became a reclusive and eccentric individual.  Her skills were invaluable to the outposts that she chose to assist.  Unfortunately, competition for resources and salvage rights led a group of survivors to coax a mob of undead to surround her when she was on a lone raid.  Without witnesses, no connection between her death and the other survivors could be proven.") },
        { id = "epilogue_npc_female_15", text = ccb.content.text("     Lost her way long before she met you.  The Cataclysm offered her the chance to denounce the former vices that had led to her incarceration… an offer that went unanswered.  After you were killed, she returned to preying upon those she saw as weak.  It is rumored that she robbed dozens of survivors for everything they had before leaving them to die among the horrors that roamed the land.  Her eventual fate is unknown.") },
        { id = "epilogue_npc_female_16", text = ccb.content.text("     Found new meaning in life after your death.  Although she never informed you, her felonies in the departed world had prevented her from ever having a real place in society.  With the destruction of the criminal record system, she took it upon herself to make amends for her crimes.  Died on a dangerous rescue mission when witnesses saw an helicopter crash-land in a nearby town.") },
        { id = "epilogue_npc_female_17", text = ccb.content.text("     Spent her entire life secretly addicted to one substance or another.  After your death she briefly worked in a survivor camp before finding a place in the lucrative drug trade.  She died, predictably, from an overdose.  Drugs allowed her to relive the memories of friends, family, and loved ones… she died happier than could have ever been expected.") },
        { id = "epilogue_npc_female_18", text = ccb.content.text("     Was never known as a particularly brave individual nor an emotionally stable one.  Her inability to emotionally conform to life after the Cataclysm led her to attempt suicide multiple times in the years that followed.  Attracted by promises of renewal and the prospect of belonging to a new family, she became involved with a charismatic cult.  She was an innocent casualty when Old Guard soldiers stormed the compound on suspicion of crimes against humanity.") },
        { id = "epilogue_npc_female_19", text = ccb.content.text("     Spent the remainder of her life assisting one adventurer party or another.  Eventually her luck ran out when she became ill after starvation led her to eat whatever she could forage from the woods.  The party she was with deemed her a lost cause and put a bullet in her head instead of letting her turn.  She had suffered from a treatable form of marasmus.") },
        { id = "epilogue_npc_female_20", text = ccb.content.text("     Was stabbed in the arm by an ill tempered survivor a few weeks after you passed.  The cut quickly became infected and she died from sepsis a short time later.  Her murderer was the first person to discover her corpse… and all the gear she had been saving.") },
        { id = "epilogue_npc_female_21", text = ccb.content.text("     Worked hard following your death to build her own band of survivors.  Thanks to the skills she had acquired, she was able to turn a hefty profit looting abandoned towns.  After a series of heated contract disputes with her followers she found herself locked in her own car as a pair of Molotovs were thrown through the windows.  Her last desire was that she could have taken the bastards out with her.") },
        { id = "epilogue_npc_female_22", text = ccb.content.text("     Sought the coast in the hopes of finding an abandoned ship after your death.  Her journey ended when she discovered an Old Guard controlled dock in an abandoned fishing town.  Promised a new life if she agreed to serve as a contractor, she spent the next few years toiling to keep the camp supplied but never saw her reward.  A stray bullet struck her down when the Hell's Raiders launched a raid in an attempt to gain access to the sea.") },
        { id = "epilogue_npc_female_23", text = ccb.content.text("     Within a few months of your death she was robbed by a group of bandits.  When she shot the first dead in his tracks, one of his companions unleashed a blast from his flamethrower at close range.  Her ashes and a few odd pieces of jewelry were all that could be recovered.") },
        { id = "epilogue_npc_female_24", text = ccb.content.text("     Trained under your guidance, she became a renowned monster hunter.  Leading a band of warriors armed with primitive weapons she tracked down and killed numerous otherworldly horrors that wandered the wilderness.  Her quest to end the threat led her party to a shimmering gate that appeared to spew forth abominations and alien material.  With no means of closing the gate, her party was last seen venturing into the unknown to meet the threat at its source.") },
        { id = "epilogue_npc_female_25", text = ccb.content.text("     Renounced the adventurous lifestyle after your death and chose to start a family with a fellow survivor in an abandoned hunting cabin.  Survival was grim but the family grew through the years until she had three sons and a daughter.  Her end came when the horrors finally located her homestead… she and her husband were able to distract the monster as her children escaped.") },
        { id = "epilogue_npc_female_26", text = ccb.content.text("     Was detained and incarcerated by a police robot on multiple counts of looting and vandalism that were tracked and recorded by the few remaining security systems.  Trapped in a cell awaiting police review, she spent weeks crying out for help and slowly consuming what supplies she carried.  Two weeks after being dragged to her cell she died from dehydration.") },
        { id = "epilogue_npc_female_27", text = ccb.content.text("     Shot by the Old Guard a few weeks later, hunted down after she robbed an important caravan.") },
        { id = "epilogue_npc_female_28", text = ccb.content.text("     Traveled north, she eventually found a quiet community there and spent the rest of her life farming.  She's survived by four daughters.") },
        { id = "epilogue_npc_female_29", text = ccb.content.text("     She became a runner for the Old Guard and was eventually permitted to join.  She spent the rest of her life hunting raiders.  She died in a skirmish after a few years, sacrificing her life to let her unit retreat.  Her name is venerated in songs and inscriptions.") },
        { id = "epilogue_npc_female_30", text = ccb.content.text("     Shortly after your death she joined the Free Merchants, becoming a caravan guard and after a few months became the new liaison in the Refugee Center.  She died a few years later of a mysterious illness.") },
        { id = "epilogue_npc_female_31", text = ccb.content.text("     She was found half-dead by the Old Guard who took her in.  She became a famous scavenger, known for finding an intact stash of experimental antibiotics.") },
        { id = "epilogue_npc_female_32", text = ccb.content.text("     She retired to the forest, where she built her own cabin and spending the rest of her life fishing.") },
        { id = "epilogue_npc_female_33", text = ccb.content.text("     Captured by raiders, she spent the rest of her miserable life as a slave.  Hopeless, she slit her wrists with a rusty knife.") },
        { id = "epilogue_npc_female_34", text = ccb.content.text("     Depressed, she joined a protestant community and became a paragon of virtue.  Devoting her life to bible study, she spent the rest of her life in relative peace.") },
        { id = "epilogue_npc_female_35", text = ccb.content.text("     Killed and devoured by a cannibal just a few days after your death, hardly anyone remembers her name.") },
        { id = "epilogue_npc_female_36", text = ccb.content.text("     Became a renowned merchant after your death, she built her own outpost in the west.  An avid book collector, she established a great library to keep the flame of knowledge burning.") },
        { id = "epilogue_npc_female_37", text = ccb.content.text("     Traveled around for months before finding an old farm.  She spent a few years tending to her crops and living the life of a hermit before being killed by raiders for fun.") },
        { id = "epilogue_npc_female_38", text = ccb.content.text("     Traveled south and joined a settlement there.  She became a renowned engineer, building the largest steam engine in New England.") },
        { id = "epilogue_npc_female_39", text = ccb.content.text("     Joined a gang after your death, she spent months preying on the innocent, before dying in a dispute with a fellow brute.") },
        { id = "epilogue_npc_female_40", text = ccb.content.text("     Devoured alive by a group of zombies, she kept thinking of you as she died.") },
        { id = "epilogue_npc_female_41", text = ccb.content.text("     She found an abandoned APC and spent years traveling around and collecting personal stories.  She wrote one of the few post-apocalyptic books, detailing life after the end.") },
        { id = "epilogue_npc_female_42", text = ccb.content.text("     Kept wandering for years.  Her life was cut short when a group of raiders used her as a target practice.") },
        { id = "epilogue_npc_female_43", text = ccb.content.text("     She became a skilled game hunter and one of the best shots in the wasteland.  Years later she joined the Old Guard and was given the position of Marshal.") },
        { id = "epilogue_npc_female_44", text = ccb.content.text("     Desperate to save humanity from extinction, she organized her own group of survivors, whose job was to hunt bandits and decorate roads with their mutilated bodies.  She died in a skirmish a few months later.") },
        { id = "epilogue_npc_female_45", text = ccb.content.text("     She became an arsonist, and was incinerated a few weeks later in a fire she set.") },
        { id = "epilogue_npc_female_46", text = ccb.content.text("     She kept wandering for a few weeks but eventually died after drinking untreated water.") },
        { id = "epilogue_npc_female_47", text = ccb.content.text("     She wandered north and joined a local community there.  She became known for her trapping skills and ensured that the locals always had fresh meat on their tables.") },
        { id = "epilogue_npc_female_48", text = ccb.content.text("     She joined the Free Merchants and led their first caravan to Canada.  She died a few years later of dysentery.") },
        { id = "epilogue_npc_female_49", text = ccb.content.text("     She built a boat and sailed east towards Europe, hoping that it was not affected by the apocalypse.  She was never heard from again.") },
        { id = "epilogue_npc_female_50", text = ccb.content.text("     She led a doomsday cult for a few years, she was sacrificed to their gods after a particularly terrible harvest.") },
        { id = "epilogue_npc_female_51", text = ccb.content.text("     Became obsessed with chems, and died of an overdose a few months after your death.") },
        { id = "epilogue_npc_female_52", text = ccb.content.text("     Started fervently devouring the Gospel and soon had absolute conviction that she was the Virgin Mother.  In her anguished throes of madness, she ended up seeing the vision of the good shepherd over the horizon as she stepped off the edge of a skyscraper.") },
        { id = "epilogue_npc_female_53", text = ccb.content.text("     She lost her mind as she witnessed the death of all around her.  She began to accept the notion that she brought about all this chaos.  With bloody tears streaming down her cheeks, she sacrificed herself to save the world.") },
        { id = "epilogue_npc_female_54", text = ccb.content.text("     She lived desperately in the Cataclysm for a few years before meeting a male survivor while digging through a dumpster.  Both were wary of one another and were soon at each other's throats.  Neither side secured a victory.  Wounded and scarred, they each went to their respective hideouts.  Not long after, they met again.  The man initiated a conversation with her, asking for her help.  It was foolish to fight when they could work together instead.  She acquiesced.  In this cruel and forlorn world, they soon fell in love.  If they had each other, everything would be all right.  Decades passed and they grew old holding hands.  One day, the husband fell ill, and with his dying breath, he said he was happy all these years with her.  Stay strong without me.  The wife wept and laid down beside her husband.  Without you, nothing else matters.  She swallowed a bitter poison and departed this world to find her husband who was waiting for her.") },
        { id = "epilogue_npc_female_55", text = ccb.content.text("     Went mad soon after learning of your death, leading her to believe she was the predestined savior who would bring sinners into paradise.  Ended up perishing in a siege against the Hell's Raiders that lasted for a grueling, protracted month.") },
        { id = "epilogue_npc_female_56", text = ccb.content.text("     She had a dream she told no other about.  It was a grand ideal, a fantasy out of a long-dead era.  She aspired to become a leader who would shield humanity from the tribulations of the new world.  She gathered survivors and built a settlement with the fledging numbers she had.  They held out for as long as they could, but the dream of civilization could not flourish.  She died a heartbroken woman.") },
        { id = "epilogue_npc_female_57", text = ccb.content.text("     She had a dream she told no other about.  It was a grand ideal, a fantasy out of a long-dead era.  She aspired to become a leader who would shield humanity from the tribulations of the new world.  She gathered survivors and built a settlement with the fledging numbers she had.  With her infinite grace and unyielding devotion, she managed to lift up her people into a brighter dawn.  Before long, her realm encompassed vast swaths of land.  She honored you as one of the founders of her kingdom.") },
        { id = "epilogue_npc_female_58", text = ccb.content.text("     Lived a troubled life after your passing.  Trusting no one but herself, she struggled viciously at the end of the world.  Through great effort, she formed a minor village that would end up becoming a safe haven for mutants.  In their humble hovel, she would later be acclaimed as a saintess.") },
        { id = "epilogue_npc_female_59", text = ccb.content.text("     She increasingly grew fanatical as the whole world decayed around her.  In due time, she saw herself as something more than human.  Arriving at an abandoned cathedral, she climbed to the top of its spire before ringing the bells again and again.  She belched out holy harangues at the heathens below and laughed maniacally as the undead eventually tore through her body.") },
    })
    add_snippets("flier", {
        { id = "flier_1", text = ccb.content.text("This is an advertisement for Aunt Janice's Pickled Meat.  \"When times get tough, the tough get pickling.  Aunt Janice's Pickled Meat: more than 30% real beef!\"") },
        { id = "flier_2", text = ccb.content.text("This is an advertisement for a personal injury lawyer.  \"Had an accident while working?  Botched surgery gone wrong?  Relatives missing after the government investigated them?  There's only one solution to all of this; SUE!\"") },
        { id = "flier_4", text = ccb.content.text("This is a somewhat weather-worn advertisement for the 'new' FEMA evacuation shelters.  Beneath the colorful photo it reads, \"Familiarize yourself with your nearest emergency shelter.  It could save your life.\"") },
        { id = "flier_5", text = ccb.content.text("This is an advertisement for a FEMA evacuation shelter.  Beneath a picture of a shelter it reads, \"Contact your local FEMA office to arrange a tour of your nearest evacuation shelter.  Be prepared!\"") },
        { id = "flier_6", text = ccb.content.text("This is an advertisement for a pre-manufactured emergency supply kit.  It is made of a very flashy tactical fabric and looks very impractical based on your experience.  \"Be ready for anything with the Tactica Supreme GO-30 kit.\"") },
        { id = "flier_7", text = ccb.content.text("This is an ad for a complicated survival knife with an enormous serrated back edge and far too many tools included in the handle.  \"Come down to the Knife Shack at Cumberton Mall!  We've got it all.\"") },
        { id = "flier_8", text = ccb.content.text("This is an advertisement for a local church.  The picture looks surprisingly mundane, but the text is not: \"Revelations services offered round the clock.  The end times are here, make your peace.\"") },
        { id = "flier_9", text = ccb.content.text("This is an advertisement for a local church.  It looks like it was put together at the last minute.  \"Visit St. Mary's on the River while it's not too late.  Repent while you still can!\"") },
        { id = "flier_10", text = ccb.content.text("This is a hand-drawn flier that has been photocopied for wide distribution.  It reads, in what looks like Sharpie-bolded letters, \"THEY DON'T WANT YOU TO KNOW.  This is all THEIR fault.  They are watching everything.  They brought this on us.\"  There used to be tear-away phone numbers at the bottom, but they're all gone now.") },
        { id = "flier_11", text = ccb.content.text("This is a government-issued, air-dropped alert.  \"STAY IN YOUR HOMES.  Universal curfew in effect.  Police and military forces are authorized to use lethal force against looters and rioters.\""), name = ccb.content.text("Curfew alert") },
        { id = "flier_12", text = ccb.content.text("This is a government-issued, air-dropped alert.  \"STAY IN YOUR HOMES.  Police and military forces have been dispatched to your area and will help escort you to safety.  DO NOT APPROACH ROADBLOCKS WITHOUT AUTHORIZED PERSONNEL.\""), name = ccb.content.text("Curfew alert") },
        { id = "flier_13", text = ccb.content.text("This is a government-issued, air-dropped alert.  \"EVACUATION ALERT.  Please make your way to the nearest FEMA evacuation shelter.  Avoid crowds.  Looters and rioters may turn violent against unarmed civilians.  Seek protection from police and military forces if traveling in groups.\""), name = ccb.content.text("Evacuation alert") },
        { id = "flier_14", text = ccb.content.text("This is a government-issued, air-dropped alert.  \"EVACUATION ALERT.  Please make your way to the nearest FEMA evacuation shelter.  Travel in groups and avoid crowds.  This is believed to be a biological agent that causes violent behavior: do not attempt to engage looters or rioters.\""), name = ccb.content.text("Evacuation alert") },
        { id = "flier_15", text = ccb.content.text("This is a glossy, high-quality flier.  \"What they don't want you to know!  Reading this may save your life.\"  Inside is a series of warnings recommending people avoid the evacuation shelters, and worse, the FEMA evacuation camps, along with some high-quality telephoto shots showing bodies being shoveled into huge pits by excavation machines."), name = ccb.content.text("What they don't want you to know!") },
        { id = "flier_16", text = ccb.content.text("This is a grocery store coupon flier.  The front page looks like normal meat advertising, but inside the pictures become increasingly more gruesome images of severed human body parts and organs.  It is dated two days after the evacuation orders were sounded.") },
        { id = "flier_17", text = ccb.content.text("This is a grocery store coupon flier, dated three days before the evacuation orders went out.  \"At Marigold Market, we still have canned food and bottled water!  Come on in and stock up!\"  The front image shows a grocery store, the entrance flanked by a pair of smiling guards armed with assault rifles.") },
        { id = "flier_18", text = ccb.content.text("This is an advertisement for a local electronics store, dated a few weeks before the evacuation order.  \"Sale on Universal Power Supplies and refurbished laptops at DigiMart, three days only!\"") },
        { id = "flier_19", text = ccb.content.text("This is an advertisement for Rivtech brand handguns.  It shows a picture of a well-armed couple in business suits with matching handguns facing down a legion of villainous-looking characters.  The caption reads:  \"Protect yourself with the Rivtech caseless automagnum!\"") },
        { id = "flier_20", text = ccb.content.text("This is an advertisement for Rivtech brand rifles.  It shows a picture of a smiling soldier with a futuristic-looking rifle on her shoulder saluting the viewer.  The caption reads:  \"Rivtech caseless firearms proudly supports our Military.\"") },
        { id = "flier_21", text = ccb.content.text("This is an advertisement for Rivtech brand firearms.  It shows a picture of a trio of well-armed hunters.  The three are each armed with different futuristic-looking weapons and are shooting at a hostile crowd of approaching wildlife.  The caption reads:  \"Rivtech caseless firearms.  Superior stopping power.\"") },
        { id = "flier_22", text = ccb.content.text("This is an advertisement for a local funk-polka band, the \"Chilly Winters\".  Apparently they were playing in the Wonky Donkey Pub.") },
        { id = "flier_23", text = ccb.content.text("This is a flier with the tour appearance dates of a small, niche-successful drum-and-bass/yodeling fusion band, the \"Ol' Yellers\".  The dates continue well past the end of the world; most likely, the tour was cut short.") },
        { id = "flier_24", text = ccb.content.text("This is an advertisement for a death metal band, \"Roxanne and the Soul-Crushing Ennui\", known for mixing their ear-blasting riffs with chipper interludes of classic fifties doo-wop.  The art depicts a zombified version of a Betty Crocker-esque housewife, slamming on a spike-encrusted electric guitar.") },
        { id = "flier_25", text = ccb.content.text("This is an advertisement for a local gun shop.  In huge red letters, it reads: \"This is it.  Arm yourselves and protect your freedom.  Come on down while supplies last.\"") },
        { id = "flier_26", text = ccb.content.text("This is an advertisement for Rivtech brand ammunition.  It shows a picture of an armored steel plate with a gaping hole blasted through the middle.  Sitting beside the plate is a block of brightly colored caseless ammunition.  The caption reads:  \"Rivtech 8x40mm caseless.  Nothing else comes close.\"") },
        { id = "flier_27", text = ccb.content.text("This is an advertisement for SUDS Laundromat.  It shows words surrounded by bubbles that appear to be floating upward.  It reads: \"Tergitol Tuesdays!  50% off on all washers and dryers!\"") },
        { id = "flier_28", text = ccb.content.text("This is a propaganda poster showing the Northrop Dispatch's military variant.  It depicts the iconic dark green, arachnoid Dispatch, standing before a fence and facing away from the camera as blurring machines rush forward from its back towards black silhouettes menacing on the horizon.  It reads: \"WE ARE HERE TO PROTECT YOU.\"") },
        { id = "flier_29", text = ccb.content.text("This is an advertisement for Iron Gym.  It shows pictures of people performing various exercises such as running, yoga, and weight lifting.  It reads: \"I lift things up and put them down!\"") },
        { id = "flier_30", text = ccb.content.text("This is an advertisement for Space Time Inc.  It has pictures of astronauts floating around a spaceship with the Moon in the background.  It reads: \"Own your own piece of the Moon!  For only $29.99 a month, you can have prime real estate among the stars!\"") },
        { id = "flier_31", text = ccb.content.text("This is a public notice from the Centers for Disease Control.  Its message, repeated in several languages, reads: \"BOIL WATER ADVISORY.  An unidentified agent has contaminated local groundwater.  It is highly infectious and can cause erratic and violent behavior.  Boil all water, and isolate any loved ones showing concerning symptoms.  Visit www.cdc.gov/cdda-advisory for more information.\""), name = ccb.content.text("CDC: Contaminated groundwater") },
        { id = "flier_32", text = ccb.content.text("This is a public alert from the Centers for Disease Control.  Its message, repeated in several languages, reads: PUBLIC HEALTH ALERT: Due to recent events, the CDC is issuing a warning to avoid public areas and spaces.  An unknown biological contaminant is suspected to be affecting citizens.  The CDC would like to remind the public to cover your nose and mouth when sneezing, wash your hands frequently, and receive an up-to-date flu shot if possible.  Boiling water is recommended until further notice."), name = ccb.content.text("CDC: Biological contaminant is affecting citizens") },
        { id = "flier_33", text = ccb.content.text("This is a public alert from the Federal Emergency Management Agency.  Its message, repeated in several languages, reads: STAY IN YOUR HOMES!  All residents of the New England Disaster Area are advised to shelter in place wherever possible.  The United States Armed Forces are working to contain the area.  If there is a nearby evacuation shelter you can get to safely, you are recommended to do so.  Otherwise, stay in your homes until authorized personnel evacuate you to a secured facility.  Thank you for your compliance."), name = ccb.content.text("CDC: Stay in your homes") },
        { id = "flier_34", text = ccb.content.text("This is a public alert from the Federal Emergency Management Agency.  Its message, repeated in several languages, consists of a list of towns serving as major evacuation points from the New England Disaster Area.  Someone has scribbled off most of the town names, and scrawled \"OVERRUN\" next to each one, with the exception of the Tacoma evacuation point."), name = ccb.content.text("FEMA: Evacuation points") },
        { id = "flier_35", text = ccb.content.text("This is a public warning from an unnamed source.  Its rambling message, poorly-photocopied onto both sides of the page, reads: Don't believe the lies!  The Army is rounding up people in death camps and executing them at mass graves.  They cannot stop this.  Do not believe what the mainstream news media is reporting.  All official evacuation points are deathtraps.  Secure supplies and escape the cities while there is still time."), name = ccb.content.text("All official evacuation points are deathtraps") },
        { id = "flier_36", text = ccb.content.text("This is a public message from an unnamed source.  Its message, photocopied from a scrawled handwritten copy, reads: REPENT YOUR SINS O BABYLON FOR THE TIME OF HIS JUDGEMENT IS NIGH!  LOOK UPON YOUR DESTRUCTION AND KNOW THAT IT IS JUST!  YOU WILL BE DIVIDED FATHER AGAINST SON AND MOTHER AGAINST CHILD UNTO THE VERY LAST SINNER!") },
        { id = "flier_37", text = ccb.content.text("This is a public warning from the Federal Government.  Its brief message, repeated in several languages, reads:  The President of the United States has declared unilateral martial law to be in effect for the 48 contiguous states in response to the ongoing national crisis.  Continue to shelter in place until evacuated to an appropriate emergency management camp by authorized military personnel.  A 24-hour curfew has been established.  This curfew will remain in effect until further notice.  Stay indoors.  Violators will be shot on sight."), name = ccb.content.text("The President has declared martial law") },
        { id = "flier_38", text = ccb.content.text("This is an advertisement for Rivtech's 'ATOMIC POWER THIRST' energy drink.  While intended to advertise a new flavor called Isotope RU-238 'FRUIT', most of the text is dedicated to a long list of possible side effects: anxiety, insomnia, severe insomnia, dizziness, tremors, nausea, headache, vomiting, delusions, hallucinations, rhabdomyolysis, internal burns, thyroid cancer, extensive internal bleeding, upper gastrointestinal bleeding, diarrhea, cardiac dysrhythmia, cardiovascular collapse, suicidal ideation, seizures, ataxia, amnesia, mania, stroke, neurodegeneration, malignalitaloptereosis, necrotizing fasciitis, recurrent flu, and pinkeye.") },
        { id = "flier_39", text = ccb.content.text("This is a soda advertisement.  On the front is a picture of a happy couple on a beach watching the sunset.  Between them are bottles of soda.  The poster reads, \"Cascade Cola, for those special moments\" in bold white letters.") },
        { id = "flier_40", text = ccb.content.text("This is a flier for a fast food chain.  In it, a man is placing an order with an attractive woman wearing a bright green shirt in the window, with two happy children sitting in the back seat.  The flier reads \"Burgers, fries, and a Smile.\" Down in one corner is a company logo.") },
        { id = "flier_41", text = ccb.content.text("This is an advertisement for soda.  It shows a dark brown can of soda on a black background.  The label reads \"Spin\".") },
        { id = "flier_42", text = ccb.content.text("This is a flier for a local pizza chain.  On it is a picture of a cartoon Italian holding a pizza, with the words \"It's a goooood pizza\" written above his head.") },
        { id = "flier_43", text = ccb.content.text("This is a poster advertising contact lenses.  On it is a picture of a bloodshot eye with a rather long block of information beneath it making some fairly exaggerated claims about the product.") },
        { id = "flier_44", text = ccb.content.text("This is a flier advertising a local radio station.  It has a lot of bright colors and patterns, but no definite message other than \"104.4 all the best, all the time!\" in big yellow letters.") },
        { id = "flier_45", text = ccb.content.text("This is a large movie poster for \"Action Packstone 6, Revenge of the Dog Men\".  It shows a fit man in a leather jacket with a revolver and a claymore walking towards the viewer.  At his side is his trusty cyberdog companion and in the background is an explosion.") },
        { id = "flier_46", text = ccb.content.text("This is an illustrated poster for a brand of solar car.  The vehicle is driving through a lush countryside as small animals look on.  The slogan \"Improving the world, one tank at a time.\" is written across the top in small letters.") },
        { id = "flier_47", text = ccb.content.text("This is a soda advertisement.  On the front is a picture of a happy couple on a beach watching the sun set.  Between them are bottles of soda.  The poster reads, \"Cascade Cola, for those special moments\" in bold white letters.  Someone has colored in the sun with a black marker.  The words \"oh Discordia\" are scrawled across the top.") },
        { id = "flier_48", text = ccb.content.text("This is a flier for a fast food chain.  In it, a man is placing an order with an attractive woman wearing a bright green shirt in the window, with two happy children in the back seat.  The flier reads \"Burgers, fries, and a Smile.\" down in one corner is a company logo.  Someone has gone to town on this one with a permanent marker.  It is now covered in rude images and racial epithets.") },
        { id = "flier_49", text = ccb.content.text("This is a flier for a local pizza chain.  On it is a picture of a cartoon Italian holding a pizza, with the words \"It's a goooood pizza\" written above his head.  Someone has drawn an exaggerated mustache on the cartoon Italian, along with a pair of crude, oversized breasts.") },
        { id = "flier_50", text = ccb.content.text("This is a poster advertising contact lenses.  On it is a picture of a bloodshot eye.  Someone has defaced this one.  The informational part has been torn off, and written in jagged letters across the top in red crayon are the words \"ALL HAIL THE CRIMSON KING!\"") },
        { id = "flier_51", text = ccb.content.text("This is an illustrated poster for a brand of solar car.  The vehicle is driving through a lush countryside as small animals look on.  The slogan \"Improving the world, one tank at a time.\" is written across the top.  Someone used a blue pen to write \"who gives a shit\" across the slogan and put X's over the eyes of all the animals.") },
        { id = "flier_52", text = ccb.content.text("This is high quality flier, mass produced with photocopying.  \"IF YOU ARE STUCK IN THE CITY, DO NOT LEAVE UNTIL NIGHTFALL, *THEY* WILL SEE YOU!\" The flier further discusses how to barricade your apartment and duct tape sheets to your windows."), name = ccb.content.text("Do not leave until nightfall") },
        { id = "flier_53", text = ccb.content.text("This is a flier for Red Ryder BB Guns.  On it a child is pulling a shining red wagon containing a cooked pheasant, a wooden rifle held over one shoulder.  The child has a dog trailing beside him and a satisfied look on his face.  The caption reads \"When you chose Red Ryder, you invested in the American Dream.  You invested in our Independence.\"") },
        { id = "flier_54", text = ccb.content.text("This is a flier for some kind of reality TV show that takes place in New Jersey.  The flier claims that the finale will \"blow your mind\", and was to air the day the evacuation order was given.") },
        { id = "flier_55", text = ccb.content.text("\"Joe's Diner; 1/2 pound of meat, 3 toppings, 'your choice', all with a side of freedom fries and a BIG Gulp size pop.\"") },
        { id = "flier_56", text = ccb.content.text("This is an advertisement for the popular fast food chain, Foodplace.  On an unadorned blue-and-magenta background it shows clear, unmistakable depictions of their products and plainly stated prices.  The Foodburger looks particularly nice.") },
        { id = "flier_57", text = ccb.content.text("This is a public alert from the Center of Disease Control.  Its message, repeated in several languages reads: \"ADVISORY.  Do not attempt to bring infected loved ones or friends to any hospitals, they are being currently overwhelmed due to the volume of incoming patients.  Restrain those believed to be infected, and wait for further information at www.cdc.gov.\""), name = ccb.content.text("CDC: Overwhelmed hospitals") },
        { id = "flier_59", text = ccb.content.text("This advertisement reads \"NEVER BE LEFT IN THE DARK!  Powered by the inexhaustible might of betavoltaics, our new atomic lamp will glow as long as you need.  Let there be light!\"") },
        { id = "flier_60", text = ccb.content.text("This advertisement reads \"The Future… powered by COFFEE!  CuppaTech brings you the greatest revolution since espresso with our new Curie-G.  Why wait for milk to boil?  Have your coffee ready instantly with THE POWER OF THE ATOM!\"") },
        { id = "flier_61", text = ccb.content.text("This advertisement reads \"Sick of FUEL PRICES?  Bus stop too far?  Get your driving fix from THE SUN!  Solar powered electric cars by Edison: Silent, Cheap, Powerful.\"") },
        { id = "flier_62", text = ccb.content.text("This advertisement reads \"Coffee of The Future… RIGHT NOW!  No one really has the time to make great coffee, but now you don't have to!  CuppaTech gives you inexhaustible ATOMIC power!  To make boiling hot coffee the MINUTE you want it!  The Curie-G Atomic One-Cup Coffeemaker.\"") },
        { id = "flier_63", text = ccb.content.text("PICKLED MEAT IN A JAR!  Just like your grandma used to make!  It will last for months or longer, and when you've eaten it, you can refill and seal the jar!  Stock your emergency supply TODAY!") },
        { id = "flier_64", text = ccb.content.text("BAGS, BAGS, BAGS!  They're very useful things!  If we didn't have BAGS, what-would-we-use… to PUT a lot of things in!?  (Ad by the \"Play SchoolClothing Co.\")") },
        { id = "flier_65", text = ccb.content.text("GLAMOPOLITAN!  We've got ALL the latest tips!  Whether you want to know what the elite are eating, wearing, or discussing, Glamopolitan is YOUR magazine!  So, pick up a copy today and \"Sizzle Like A Star\"!") },
        { id = "flier_66", text = ccb.content.text("POPULAR MECHANICS: People say mechanics is boring?  We say prove them wrong!  We've got all the articles that make it interesting to talk about, so you can \"Make Mechanics Popular\"!") },
        { id = "flier_67", text = ccb.content.text("BIRDHOUSE MONTHLY….  Which wood would a woodpecker prefer?  This month we discuss hardwood versus soft woods, whether to lacquer, oil, or paint, and which type of nails you should use!") },
        { id = "flier_68", text = ccb.content.text("FEELING BLUE?  Try Greens for Magazines!  Your local Supermarket!  Nothing cheers you up like a good magazine… unless it's JUNK FOOD!  Or why not buy an MP3 PLAYER or a GAME CONSOLE?  Chase those Blues away at GREENS Supermarket.") },
        { id = "flier_69", text = ccb.content.text("…What do you know about surviving in the Wilderness?  If you can't make a snare you don't know TRAP!  Hunt down a copy of TRAPPERS' LIFE and learn about wildlife!  And how to kill it.  Our classic BEAR TRAP schematic returns in this issue!") },
        { id = "flier_70", text = ccb.content.text("HUNTING GOODS!  Food prices getting you down?  Why not get a crossbow or compound bow and Hunt Your Own!?  Our arrows and bolts are completely reusable, so why not hunt animals like Mother Nature intended?") },
        { id = "flier_71", text = ccb.content.text("This letter appears to have been lost before it could be delivered:\n\nDear Brother,\n\nI hope you get this letter before it is too late.  And I hope you understand I am sending this letter out of respect and love and, I'm not ashamed to admit it, fear.  Fear for you and fear for myself.  There is a reason why people are stocking up on guns and flour.\n\nPeople are saying the rioters are merely insane, or under the influence of that new drug, or fever dream sleep walking.  I don't know what's true and I don't care.  They say almost the exact same thing about the eye-witnesses; maybe we're all fever dreaming now.\n\nThis isn't going to be delayed, let alone solved, by rifles or protein rations or whatever.  The writing is on the wall.  I'm not saying that my way is good or holy, and I love and respect you no matter what, but I hope and I pray that you'll join me.\n\nThere isn't much time to decide.  Soon we might be the last folks on earth.  You know where to go.\n\n- Your Devoted Sister") },
        { id = "flier_72", text = ccb.content.text("…What do you know about surviving in the Wilderness?  If you can't make a snare you don't know TRAP!  Hunt down a copy of TRAPPERS' LIFE and learn about wildlife!  And how to kill it.  This week, a CROSSBOW TRAP!") },
        { id = "flier_73", text = ccb.content.text("BIRDHOUSE MONTHLY….  This month we look at some Dutch innovations in birdhouse design, and compare with the often confused Scandinavian Birdhouse design.  Our article on sheet metal birdhouses will have you riveted!") },
        { id = "flier_74", text = ccb.content.text("CRAFTY CRAFTERS QUARTERLY: Macaroni isn't just for eating anymore!  Learn how to make jewelry and art from it as well!  We also discuss the correct way to use superglue without gluing your hands together!") },
        { id = "flier_75", text = ccb.content.text("THE RIPLEY-9k!  Pilot your own cargo exoskeleton now!  Our exoskeletons allow the power of a forklift guided by the strength of your own muscles.  Carry heavy loads over rough terrain, even up stairs!") },
        { id = "flier_76", text = ccb.content.text("This is a poster advertising a brand of a hybrid gas-electric vehicle.  It claims this hybrid car is the \"best of both worlds\" with the acceleration capabilities of a sport car and fuel consumption of a compact car.  Something called the \"Smart Controller®\" is mentioned several times, which, if you are to believe the poster, is some kind of military technology adapted for civilian market, and it works like magic.  At the bottom there is a slogan: \"Enjoy your optimal ride with the Smart Engine Controller!\"") },
        { id = "flier_77", text = ccb.content.text("This scrap of paper features a faded ad for Cascade Cola.  \"All the sweet you can stand.  Don't just drink it; let it cascade into you.\"") },
        { id = "flier_78", text = ccb.content.text("This scrap of paper appears to be an advertisement for a music venue, dated a few days before the evacuation order. It's printed on bright neon green paper, with pictures of people dancing manically. It's main headliner features a famous local DJ.") },
        { id = "flier_79", text = ccb.content.text("JOIN THE CONCERNED CONSUMERS OF FOODPEOPLE!  Join the fight to⋯\n - Stop the neutralization of cultural icons.\n - Endow Foodperson with vitals befitting heroics superb.\n - Protect RU-238 and other FRUIT flavors from the threat of prohibition.\n - Inspire future consumers of the superhero genre.") },
        { id = "flier_80", text = ccb.content.text("This promotional palm card is emblazoned \"DigiMart has E-Ink\" in a garish neon purple typeface.  \"E-Ink Tablets come packed with octo-core CPU, veripixel lenses camera, neoTouch screen, DRM locket, InnerVision ready near field, a free datavault storage plan, wi-fi, and more!\"") },
        { id = "flier_81", text = ccb.content.text("This is an old coupon insert for Marigold Market:\n\n - BOGO!  Cascade Cola six-packs!\n - ATOMIC POWER THIRST!  Now with 20% more FRUIT RU-238!\n - $2 MEAT! Aunt Janice's Pickled Meat now just $2.49!\n - 75% OFF! DaiZoom bars by SoyPelusa.") },
        { id = "flier_82", text = ccb.content.text("Foodplace is advertising the \"Big Deal™\" on this flier.  Plainly worded sentences on the distinct blue-and-magenta colored background try to convince the reader to buy their \"Delicious Food™\" in bulk to save money.  There is a picture showing a sample order at the bottom.") },
        { id = "flier_83", text = ccb.content.text("This flier has been hastily photocopied on cheap cartridge paper. It appears to be advertising an event 7 days after the evacuation order was sent out. 'Great Antler Bar & Grill is closing down forever. Come and celebrate the memmeries. fFood will be free. come quick fresh and tender.' There are several grainy photos of an empty restaurant with the windows boarded up, rotting food haphazardly served on the tables at different stages of decomposition. The bottom of the flier is a blurry photo of a woman, her eyes bloodshot and mouth disturbingly wide. You can't quite determine whether she is laughing or crying.") },
    })
    add_snippets("<mixed_chips_flavor>", {
        { id = "barbecue", text = ccb.content.text("Barbecue-flavored <shaped_chips>, spicy, sweet and tangy, taste of paprika and garlic.") },
        { id = "onion", text = ccb.content.text("Sour cream and onion-flavored <shaped_chips>, sour and tangy, the onion flavor is subtle.") },
        { id = "cheddar", text = ccb.content.text("Sour cream and cheddar-flavored <shaped_chips>, sour and tangy, the cheddar comes through surprisingly well.") },
        { id = "vinegar", text = ccb.content.text("Salt and vinegar-flavored <shaped_chips>, the vinegar brings a surprisingly nice, acidic taste.") },
        { id = "paprika", text = ccb.content.text("Paprika-flavored <shaped_chips>, a classic snack to pair with a bottle of 'Spezi'.") },
        { id = "alldressed", text = ccb.content.text("'All-dressed' <shaped_chips>, a uniquely Canadian combination of ketchup, BBQ, sour cream & onion, and salt & vinegar flavors.  Better than it sounds.") },
        { id = "salsa", text = ccb.content.text("Salsa-flavored <shaped_chips>, mildly spicy, with a blend of tomatoes, peppers and onions.") },
        { id = "ketchup", text = ccb.content.text("Ketchup-flavored <shaped_chips>, tangy with a salty punch.  A Canadian classic.") },
        { id = "prawn", text = ccb.content.text("Neither prawn nor cocktail, these tangy tomato, mayo and condiment flavored <shaped_chips> taste like nothing you'd eat in food form.") },
        { id = "jalapeño", text = ccb.content.text("Jalapeño-flavored <shaped_chips>, spicy and slightly pickle-y.") },
        { id = "sriracha", text = ccb.content.text("Sriracha-flavored <shaped_chips>, tangy and sweet, with a lingering heat.") },
        { id = "herbs", text = ccb.content.text("Yoghurt and herbs-flavored <shaped_chips> with a creamy taste and fresh notes of dill and parsley.") },
        { id = "aspic", text = ccb.content.text("Aspic and horseradish-flavored <shaped_chips>, meaty with a pungent horseradish taste.") },
        { id = "dickle", text = ccb.content.text("Dill and pickle-flavored <shaped_chips>, sour with a crisp vinegar bite, very divisive.") },
        { id = "chili", text = ccb.content.text("Chili-flavored <shaped_chips>, spicy, sweet and smoky, tasting of pepper and cumin.") },
    })
    add_snippets("<shaped_chips>", {
        ccb.content.text("wavy chips"),
        ccb.content.text("chips"),
    })
    add_snippets("<fungaloid_harvest>", {
        ccb.content.text("While cutting through the skin of the creature you notice a resemblance to both mushroom skin and animal skin.  Odd."),
        ccb.content.text("Cutting the creature open makes its smell more noticeable.  The smell is strange, but not unpleasant, and has a hint of mushroom."),
        ccb.content.text("What passes for blood in this creature is a clear fluid, but there isn't a lot of it outside of sacs distributed around the body."),
        ccb.content.text("What you think are muscles aren't too dissimilar from that of animals, if you're looking at it from a very general perspective and disregard the pale color and rubbery texture."),
        ccb.content.text("The fibers you find inside the creature are more akin to plant fibers than anything found in animals or terrestrial fungi."),
        ccb.content.text("You narrowly dodge a puff of spores when you accidentally cut into the spore sac."),
        ccb.content.text("The fungaloid has a number of rather primitive looking eyes, but they're distributed all over the body."),
        ccb.content.text_without_extraction("<fungaloid_harvest>"),
        ccb.content.text_without_extraction("<fungaloid_harvest_deeper>"),
        ccb.content.text("<fungaloid_harvest>  <fungaloid_harvest_deeper>"),
    })
    add_snippets("<fungaloid_harvest_deeper>", {
        ccb.content.text("You cannot find anything resembling a vascular system, but instead the whole structure is slightly spongy and rubbery."),
        ccb.content.text("The creature seems to have regions of slightly different tissue, but you cannot find any regular organs to speak of."),
        ccb.content.text("The gills of the fungaloid seems to be used to release spores only, with no discernible connection to anything resembling blood vessels and with the connected sac used to expel spores being smooth with no hint of having a respiratory function."),
        ccb.content.text("You find that the tendrils at the base of the creature seem to serve a dual role of providing mobility as well as to connect to a mycelium, with a capillary network within them possibly serving to transfer nutrients, but the network ends a short distance into the base."),
        ccb.content.text("A further look at some of the creature's eyes indicates they may are lensless membranes over cavities probably operating according to the camera obscura principle.  However, you cannot distinguish the tissue where a retina ought to be from the general structure of the creature."),
        ccb.content.text("Despite searching, you're unable to find anything resembling a brain, or even anything resembling nerves.  You can't find any clue to how the creature is able to think or coordinate movements."),
    })
    add_snippets("general_graffiti_snippets", {
        { id = "general_graffiti_1", text = ccb.content.text("<full_name> is the biggest slut in <city>, and I'm damn proud of it!") },
        { id = "general_graffiti_2", text = ccb.content.text("There is a beautifully drawn graffiti tag on the wall here.") },
        { id = "general_graffiti_3", text = ccb.content.text("<given_name> is a heteronormative bully!") },
        { id = "general_graffiti_4", text = ccb.content.text("<given_name> + <given_name>") },
        { id = "general_graffiti_5", text = ccb.content.text("Hell in <city>") },
        { id = "general_graffiti_6", text = ccb.content.text("were all gonna die") },
        { id = "general_graffiti_7", text = ccb.content.text("MOM") },
        { id = "general_graffiti_8", text = ccb.content.text("FUCK YOU") },
        { id = "general_graffiti_9", text = ccb.content.text("This is a cartoon rendition of a zombie.") },
        { id = "general_graffiti_10", text = ccb.content.text("This is a crudely spraypainted tag adorned with skulls.") },
        { id = "general_graffiti_11", text = ccb.content.text("I have a secure and loving relationship with your mom and you're going to need to come to terms with that.\n\nDo you want to talk about it?  You know where to find me.  Love you sweety.") },
        { id = "general_graffiti_12", text = ccb.content.text("<given_name> you fuckin gave me ADES you SHIT.") },
        { id = "general_graffiti_13", text = ccb.content.text("I <lt>3 <full_name>.") },
        { id = "general_graffiti_14", text = ccb.content.text("<given_name> fucked <full_name>.") },
        { id = "general_graffiti_15", text = ccb.content.text("This is a spraypainted drawing of an angel with wings made of vines.") },
        { id = "general_graffiti_16", text = ccb.content.text("Mr. <family_name> is a vampire!") },
        { id = "general_graffiti_17", text = ccb.content.text("Their hiding the truth") },
        { id = "general_graffiti_18", text = ccb.content.text("FOLLOW THE CHEMTRAILS") },
        { id = "general_graffiti_19", text = ccb.content.text("This is a curious drawing of a roll of toilet paper dissolving into a rainbow.") },
        { id = "general_graffiti_20", text = ccb.content.text("All we wanna do is eat yer brains") },
        { id = "general_graffiti_21", text = ccb.content.text_without_extraction("<given_name>") },
        { id = "general_graffiti_22", text = ccb.content.text("don't drink the water") },
        { id = "general_graffiti_23", text = ccb.content.text("And they walked upon His Earth, and there was a RECKONING, and only the worthy survived") },
        { id = "general_graffiti_24", text = ccb.content.text("This is a drawing of a zombie with a bullet hole in its head.") },
        { id = "general_graffiti_25", text = ccb.content.text("This is a surprisingly artistic drawing of a penis.") },
        { id = "general_graffiti_26", text = ccb.content.text("This is a simple spraypainted graphic of a forest made of bones.") },
        { id = "general_graffiti_27", text = ccb.content.text("This is a spraypainted mural of a giant mushroom with people praying at its base.") },
        { id = "general_graffiti_28", text = ccb.content.text("we can never go back") },
        { id = "general_graffiti_29", text = ccb.content.text("dont by meth from <given_name>") },
        { id = "general_graffiti_30", text = ccb.content.text("<full_name> you owe me fifty bucks") },
        { id = "general_graffiti_31", text = ccb.content.text("Im gonna kill u <given_name>") },
        { id = "general_graffiti_32", text = ccb.content.text("its in the water") },
        { id = "general_graffiti_33", text = ccb.content.text("This is a spraypainting of an anatomically unlikely woman wearing very little.") },
    })
    add_snippets("shelter_graffiti_snippets", {
        { id = "shelter_graffiti_1", text = ccb.content.text("BIGGEST WASTE OF TAX MONEY FUCK YOU GOVERMINT") },
        { id = "shelter_graffiti_2", text = ccb.content.text("Dont eat the proten bars") },
        { id = "shelter_graffiti_3", text = ccb.content.text("FEMA: FUCKIN EAT MY ASSHOLE") },
        { id = "shelter_graffiti_4", text = ccb.content.text("This is a simple drawing of a skinny figure wearing an emergency evac jacket and a gas mask.  Scrawled beneath, it says \"thanks for the outfit\".") },
        { id = "shelter_graffiti_5", text = ccb.content.text("Abandon hope, all ye who enter here.") },
        { id = "shelter_graffiti_6", text = ccb.content.text("NO ONE IS COMING FOR US") },
        { id = "shelter_graffiti_7", text = ccb.content.text("THERE'S NO RESCUE BUS") },
        { id = "shelter_graffiti_8", text = ccb.content.text("THEY LET US DOWN") },
        { id = "shelter_graffiti_9", text = ccb.content.text("Don't dead open inside") },
        { id = "shelter_graffiti_10", text = ccb.content.text("SANCTUARY") },
        { id = "shelter_graffiti_11", text = ccb.content.text("<given_name>'s cosplay supply all welcome") },
        { id = "shelter_graffiti_12", text = ccb.content.text("Cataclysm Bus Stop") },
        { id = "shelter_graffiti_13", text = ccb.content.text("They aren't coming to help, they're coming to clean up") },
        { id = "shelter_graffiti_14", text = ccb.content.text("This is a far-too-detailed drawing of an enormous mind-bending monster, the sort that attacked during the Cataclysm.") },
        { id = "shelter_graffiti_15", text = ccb.content.text("This is a quick rendition in permanent marker of a swirling gateway, with zombies spilling out of it.  Underneath, it reads \"What did they do?\"") },
        { id = "shelter_graffiti_16", text = ccb.content.text("RIP humanity") },
        { id = "shelter_graffiti_17", text = ccb.content.text("Everyone's dead Dave") },
        { id = "shelter_graffiti_18", text = ccb.content.text("WE'RE ALL FINE HERE HOW R U") },
        { id = "shelter_graffiti_19", text = ccb.content.text("<given_name> I couldn't wait any longer, went to camp 36.  Meet me there.  Love <given_name>.") },
        { id = "shelter_graffiti_20", text = ccb.content.text("<given_name> I am still looking for you.") },
        { id = "shelter_graffiti_21", text = ccb.content.text("<full_name> was here and still alive") },
        { id = "shelter_graffiti_22", text = ccb.content.text("Blue 52") },
        { id = "shelter_graffiti_23", text = ccb.content.text("<given_name> I no I said Id wait for u but I gotta run, find me") },
        { id = "shelter_graffiti_24", text = ccb.content.text("In memoriam:\n<full_name>\n<full_name>\n<full_name>\n<full_name>\n<full_name>\nI would not be alive without all of you.  I will not forget.") },
        { id = "shelter_graffiti_25", text = ccb.content.text("This is a drawing of a cartoon character smashing a zombie corpse with a sledgehammer.  Beneath it is a scrawled message: \"Gotta pulp em all\"") },
        { id = "shelter_graffiti_26", text = ccb.content.text("They get back up.  Headshots don't work.") },
        { id = "shelter_graffiti_27", text = ccb.content.text("stay out of <city>") },
        { id = "shelter_graffiti_28", text = ccb.content.text("<city> has fallen") },
        { id = "shelter_graffiti_29", text = ccb.content.text("NO ONE LEFT HERE MOVE ON") },
        { id = "shelter_graffiti_30", text = ccb.content.text("deth trap") },
        { id = "shelter_graffiti_31", text = ccb.content.text("no ones coming") },
        { id = "shelter_graffiti_32", text = ccb.content.text("GOVERMENT DID THIS TO US") },
        { id = "shelter_graffiti_33", text = ccb.content.text("FUCK CHINA") },
        { id = "shelter_graffiti_34", text = ccb.content.text("FUCK THE COMMUNISTS") },
        { id = "shelter_graffiti_35", text = ccb.content.text("Remember <given_name>") },
    })
    add_snippets("grave_label", {
        ccb.content.text("Here lies our beloved friend"),
        ccb.content.text("Here lies my best friend"),
        ccb.content.text("Rest in peace"),
        ccb.content.text("RIP"),
        ccb.content.text("Sorry we couldn't save you"),
        ccb.content.text("Sorry I couldn't save you"),
        ccb.content.text("Sorry we failed you"),
        ccb.content.text("Sorry I failed you"),
        ccb.content.text("<lt>illegible text<gt>"),
        ccb.content.text("I will always remember you"),
        ccb.content.text("We will always remember you"),
        ccb.content.text("This was all my fault"),
        ccb.content.text("This was all our fault"),
        ccb.content.text("I hope you feel better up there"),
        ccb.content.text("You won't suffer no more"),
        ccb.content.text("You were the best of us"),
        ccb.content.text("And when the earth shall claim your limbs, then shall you truly dance"),
        ccb.content.text("The song is ended but the melody lingers on"),
        ccb.content.text("Step softly, a dream lies buried here"),
        ccb.content.text("Miss you Mom"),
        ccb.content.text("Miss you Dad"),
        ccb.content.text("May you never walk again, may I not kill you again"),
        ccb.content.text("Vita mutatur non tollitur"),
        ccb.content.text("Let your hunger calm down"),
        ccb.content.text("The child is the father of the man"),
        ccb.content.text("Now we learned that death is a gift"),
        ccb.content.text("I held you your whole life"),
        ccb.content.text("So small, so sweet, so soon"),
        ccb.content.text("Ours for a little while"),
        ccb.content.text("You died for us, we'll live for you"),
        ccb.content.text("Sorry, you had it coming"),
        ccb.content.text("<lt>nothing is written here<gt>"),
        ccb.content.text("Didn't have to end like this"),
        ccb.content.text("Should've left your corpse where it lay, but I'm afraid it'd rise again and I'd have to put you down again"),
        ccb.content.text("I wish you could've seen reason"),
        ccb.content.text("A lesser man would've let you turn"),
    })
    add_snippets("harvest_drop_default_field_dress_failed", {
        ccb.content.text("You unskillfully hack up the corpse and chop off some excess body parts.  You're left wondering how you did so poorly."),
        ccb.content.text("Your unskilled hands slip and damage the corpse.  You still hope it's not a total waste though."),
        ccb.content.text("You did something wrong and hacked the corpse badly.  Maybe it's still recoverable."),
    })
    add_snippets("harvest_drop_default_field_dress_success", {
        ccb.content.text("You field dress the corpse."),
        ccb.content.text("You slice the corpse's belly and remove intestines and organs, until you're confident that it will not rot from inside."),
        ccb.content.text("You remove guts and excess parts, preparing the corpse for later use."),
    })
    add_snippets("harvest_drop_default_dissect_success", {
        ccb.content.text("You finish dissecting the corpse."),
    })
    add_snippets("harvest_drop_default_dissect_failed", {
        ccb.content.text("You hack up the corpse so unskillfully, that there is nothing left to salvage from this bloody mess."),
        ccb.content.text("You wanted to cut the corpse, but instead you hacked the meat, spilled the guts all over it, and made a bloody mess."),
        ccb.content.text("You made so many mistakes during the process that you doubt even vultures will be interested in what's left of it."),
    })
    add_snippets("harvest_drop_default_skinning", {
        ccb.content.text("You skin the corpse."),
        ccb.content.text("You carefully remove the hide from the corpse."),
        ccb.content.text("The corpse is challenging to skin, but you get a good hide from it."),
        ccb.content.text("With a few deft slices you take the skin from the corpse."),
    })
    add_snippets("harvest_drop_default_dismember", {
        ccb.content.text("You hack the corpse apart."),
        ccb.content.text("You lop the limbs off the corpse."),
        ccb.content.text("You cleave the corpse into pieces."),
    })
    add_snippets("harvest_drop_default_quick_butcher", {
        ccb.content.text("You apply few quick cuts to the corpse and leave what's left of it for scavengers."),
    })
    add_snippets("harvest_drop_default_full_butcher", {
        ccb.content.text("You finish butchering the corpse."),
    })
    add_snippets("harvest_drop_default_bleed", {
        ccb.content.text("You bleed the corpse."),
    })
    add_snippets("harvest_drop_mutagen_field_dress", {
        ccb.content.text("You notice some strange organs, perhaps harvestable via careful dissection."),
    })
    add_snippets("harvest_drop_bionic_field_dress", {
        ccb.content.text("You suspect there might be bionics implanted in this corpse, that careful dissection might reveal."),
    })
    add_snippets("harvest_drop_mutagen_butcher", {
        ccb.content.text("Your butchering tool destroys a strange organ.  Perhaps a more surgical approach would allow harvesting it."),
    })
    add_snippets("harvest_drop_bionic_butcher", {
        ccb.content.text("Your butchering tool encounters something implanted in this corpse, but your rough cuts destroy it."),
        ccb.content.text("You find traces of implants in the body, but you care only for the flesh."),
        ccb.content.text("You found some bionics in the body, but harvesting them would require more surgical approach."),
    })
    add_snippets("harvest_drop_mutagen_dissect_failed", {
        ccb.content.text("You discover only damaged organs."),
    })
    add_snippets("harvest_drop_tissue_dissect_failed", {
        ccb.content.text("You don't find much besides damaged tissue."),
    })
    add_snippets("harvest_drop_bone_dissect_failed", {
        ccb.content.text("You discover some shattered bones."),
    })
    add_snippets("sr1_mess", {
        ccb.content.text("\nSubj: Security Reminder\nTo: all SRCF staff\nFrom: Constantine Dvorak, Undersecretary of Nuclear Security\n\n  I want to remind everyone on staff: do not open or examine containers above your security-clearance.  If you have some question about safety protocols or shipping procedures, please contact your SRCF administrator or on-site military officer.  When in doubt, assume all containers are Class-A Biohazards and highly toxic.  Take full precautions!"),
    })
    add_snippets("sr2_mess", {
        ccb.content.text("\nSubj: Security Reminder\nTo: all SRCF staff\nFrom: Constantine Dvorak, Undersecretary of Nuclear Security\n\n  From today onward medical wastes are not to be stored anywhere near radioactive materials.  All containers are to be re-arranged according to these new regulations.  If your facility currently has these containers stored in close proximity, you are to work with armed guards on duty at all times.  Report any unusual activity to your SRCF administrator at once."),
    })
    add_snippets("sr3_mess", {
        ccb.content.text("\nSubj: Security Reminder\nTo: all SRCF staff\nFrom: Constantine Dvorak, Undersecretary of Nuclear Security\n\n  Worker health and safety is our number one concern!  As such, we are instituting weekly health examinations for all SRCF employees.  Report any unusual symptoms or physical changes to your SRCF administrator at once."),
    })
    add_snippets("sr4_mess", {
        ccb.content.text("\nSubj: Security Reminder\nTo: all SRCF staff\nFrom: Constantine Dvorak, Undersecretary of Nuclear Security\n\n  All compromised facilities will remain under lock down until further notice.  Anyone who has seen or come in direct contact with the creatures is to report to the home office for a full medical evaluation and security debriefing."),
    })
    add_snippets("scrf_1_mess", {
        ccb.content.text("Subj: EPA: Report All Potential Containment Breaches 3873643\nTo: all SRCF staff\nFrom: Robert Shane, Director of the EPA\n\n  All hazardous waste dumps and sarcophagi must submit three samples from each operational leache system to the following addresses:\n\nCDC Bioterrorism Lab\nBuilding 10\nCorporate Square Boulevard\nAtlanta, GA 30329\n\nEPA Region 8 Laboratory\n16194 W. 45th Drive\nGolden, CO 80403\n\n  These samples must be accurate and any attempts to cover incompetencies will result in charges of Federal Corruption and potentially Treason.\n\nDirector of the EPA,\n  Robert Shane"),
    })
    add_snippets("scrf_2_1_mess", {
        ccb.content.text("Subj: SRCF: Internal Memo, EPA [2918024]\nTo: all SRCF admin staff\nFrom: Constantine Dvorak, Undersecretary of Nuclear Security\n\n  Director Grimes has released a new series of accusations that will soon be investigated by a Congressional committee.  Below is the message that he sent me.\n--------------------------------------------------------------\nSubj: Congressional Investigations\nTo: Constantine Dvorak, Undersecretary of Nuclear Safety\nFrom: Robert Shane, director of the EPA\n\n  The EPA has opposed the Security-Restricted Containment Facility (SRCF) project from its inception.  We were horrified that these facilities would be constructed so close to populated areas, and only agreed to sign-off on the project if we were allowed to freely examine and monitor the sarcophagi.  But that has not happened.  Since then, the DOE has employed any and all means to keep EPA agents from visiting the SRCFs, using military secrecy, emergency powers, and inter-departmental gag orders to surround the project with an impenetrable thicket of red tape."),
    })
    add_snippets("scrf_2_2_mess", {
        ccb.content.text("Although our agents have not been allowed inside, our atmospheric testers in nearby communities have detected high levels of toxins and radiation, and we've found dozens of potentially dangerous unidentified compounds in the ground water.  We now have conclusive evidence that the SRCFs are a threat to the public safety.  We are taking these data to state representatives and petitioning for a full Congressional inquiry.  They should be able to force open your secret vaults, and the world will see what you've been hiding.\n\nIf you had any hand in this outbreak I hope you will rot in hell.\n\nDirector of the EPA,\n  Robert Shane"),
    })
    add_snippets("scrf_3_mess", {
        ccb.content.text("Subj: CDC: Internal Memo, Standby [2918115]\nTo: all SRCF staff\nFrom: Ellen Grimes, Director of the CDC\n\n  Your site along with many others has been found to be contaminated with what we will now refer to as [redacted]. It is vital that you standby for further orders.  We are currently awaiting the President to decide our course of action in this national crisis.  You will proceed with fail-safe procedures and rig the sarcophagus with C-4 as outlined in Publication 4423.  We will send you orders to either detonate and seal the sarcophagus or remove the charges.  It is of the utmost importance that the facility be sealed immediately when the orders are given.  We have been alerted by Homeland Security that there are potential terrorist suspects that are being detained in connection with the recent national crisis.\n\nDirector of the CDC,\n  Ellen Grimes"),
    })
    add_snippets("scrf_seal_order", {
        ccb.content.text("Subj: USARMY: SEAL SRCF [987167]\nTo: all SRCF staff\nFrom: Major General Cornelius, U.S. Army\n\n  As a general warning to all civilian staff: the 10th Mountain Division has been assigned to oversee the sealing of the SRCF facilities.  By direct order, all non-essential staff must vacate at the earliest possible opportunity to prevent potential contamination.  Low yield tactical nuclear demolition charges will be deployed in the lower tunnels to ensure that recovery of hazardous material is impossible.  The Army Corps of Engineers will then dump concrete over the rubble so that we can redeploy the 10th Mountain into the greater Boston area.\n\nCornelius,\nMajor General, U.S. Army\nCommander of the 10th Mountain Division"),
    })
    add_snippets("health_great", {
        ccb.content.text("You feel great!  It doesn't seem like wounds could even slow you down for more than a day."),
        ccb.content.text("Within moments you're ready and up.  You don't feel like anything could stop you today!"),
        ccb.content.text("Your eyes open and your entire body feels like it is just bursting with energy to burn!"),
        ccb.content.text("You feel like a rubber ball; whatever hits you, you'll just bounce back!"),
        ccb.content.text("You're up and you feel fantastic.  No sickness is going to keep you down today!"),
        ccb.content.text("You wake up feeling invincible, ready to take on any challenge that comes your way."),
        ccb.content.text("Your body feels as light as a feather, every movement effortless and smooth."),
        ccb.content.text("You wake up with a smile, knowing today is going to be a great day."),
        ccb.content.text("Strength and vitality surge through you, making you feel unstoppable."),
        ccb.content.text("You feel a powerful sense of well-being, as if every cell in your body is thriving."),
    })
    add_snippets("health_very_good", {
        ccb.content.text("You're up and going rather quickly, and all the little aches from yesterday are gone."),
        ccb.content.text("You get up feeling pretty good, as if all your little aches were fading faster."),
        ccb.content.text("Getting up comes easy to you, your muscles revitalized after your rest."),
        ccb.content.text("You're up and your little pains from before seem to have faded away rather quickly."),
        ccb.content.text("Awareness comes fast, your body coming quickly to attention after your rest."),
        ccb.content.text("You feel refreshed and ready to start the day with enthusiasm."),
        ccb.content.text("Your body feels rejuvenated, as if you've been given a new lease on life."),
        ccb.content.text("You wake up feeling revitalized, your energy levels high and stable."),
        ccb.content.text("Any lingering fatigue from yesterday has vanished, leaving you feeling strong and capable."),
        ccb.content.text("You stretch and feel a wonderful sense of vitality coursing through your body."),
    })
    add_snippets("health_good", {
        ccb.content.text("You feel good.  Healthy living does seem to have some rewards."),
        ccb.content.text("Getting out of bed doesn't seem too hard today.  You could get used to this!"),
        ccb.content.text("Alertness comes somewhat fast, and your muscles stretch easier than before you went to bed."),
        ccb.content.text("You feel extra alert, and your body feels ready to go."),
        ccb.content.text("Your body stretches with ease, and you feel ready to take on the world."),
        ccb.content.text("You wake up feeling clear-headed and ready to tackle the day ahead."),
        ccb.content.text("Your body feels responsive and agile, making movement a pleasure."),
        ccb.content.text("You stretch and feel a pleasant sense of readiness in your muscles."),
        ccb.content.text("You feel energized and alert, ready to face whatever the day throws at you."),
        ccb.content.text("You wake up with a sense of purpose, feeling good about the day ahead."),
    })
    add_snippets("health_bad", {
        ccb.content.text("You feel cruddy.  Maybe you should consider eating a bit healthier."),
        ccb.content.text("You get up with a bit of a scratch in your throat."),
        ccb.content.text("You stretch, but your muscles don't seem to be doing so good today."),
        ccb.content.text("Your stomach gurgles.  It's probably nothing, but maybe you should look into eating something healthy."),
        ccb.content.text("You struggle to awareness.  Being awake seems somewhat harder to reach today."),
        ccb.content.text("You wake up feeling a bit off, as if something is not quite right."),
        ccb.content.text("Your body feels sluggish, making every movement an effort."),
        ccb.content.text("You get up feeling like you didn't get enough rest, even if you slept for hours."),
        ccb.content.text("There's a nagging discomfort in your body, making it hard to focus on anything else."),
        ccb.content.text("You feel a general sense of malaise, as if something is draining your energy."),
    })
    add_snippets("health_very_bad", {
        ccb.content.text("Getting out of bed only comes with great difficulty, and your muscles resist the movement."),
        ccb.content.text("Getting up seems like it should be easy, but all you want to do is go back to bed."),
        ccb.content.text("Tired hands rub at your eyes, the little aches of yesterday protesting your stretches."),
        ccb.content.text("Alertness seems flighty today, and your body argues when you move towards it."),
        ccb.content.text("You're up, but your body seems like it would rather stay in bed."),
        ccb.content.text("You wake up feeling drained, as if you haven't slept at all."),
        ccb.content.text("Every movement feels like a chore, your muscles aching with every step."),
        ccb.content.text("You feel a pervasive sense of exhaustion, making it hard to even think clearly."),
        ccb.content.text("Your body feels heavy and uncooperative, resisting every effort to get up."),
        ccb.content.text("You wake up with a sense of dread, knowing today will be a struggle."),
    })
    add_snippets("health_horrible", {
        ccb.content.text("You get up feeling horrible, as if something was messing with your body."),
        ccb.content.text("You feel awful, and every ache from yesterday is still there."),
        ccb.content.text("Your eyes struggle to open, and your muscles ache like you didn't sleep at all."),
        ccb.content.text("Bleary-eyed and half-asleep, you consider why you are doing this to yourself."),
        ccb.content.text("Awareness seems to only come with a battle… and your body seems to be on its side."),
        ccb.content.text("You wake up feeling like you've been hit by a truck, every part of your body protesting."),
        ccb.content.text("A deep, bone-weary exhaustion fills you, making it hard to even lift your head."),
        ccb.content.text("You feel a persistent ache in your body, as if you were fighting off a severe illness."),
        ccb.content.text("Every joint and muscle screams in protest as you try to get up."),
        ccb.content.text("You wake up feeling completely depleted, with no energy to face the day."),
    })
    add_snippets("empty_starving", {
        ccb.content.text("You're too weak to be hungry anymore.  Is this what starving to death feels like?"),
        ccb.content.text("Your body feels like it's eating itself from the inside out."),
        ccb.content.text("Every movement feels like a monumental effort, your limbs trembling from weakness."),
        ccb.content.text("You can't remember the last time you had a proper meal, and it's starting to take its toll."),
        ccb.content.text("You feel a deep, gnawing emptiness in your stomach that never goes away."),
    })
    add_snippets("starving", {
        ccb.content.text("Even though you've eaten not too long ago you still feel drained of energy.  It will take more than that to get you back up."),
        ccb.content.text("You feel like a bottomless pit, no amount of food seems to satisfy your hunger."),
        ccb.content.text("Your body is crying out for nourishment, every cell feeling the lack of sustenance."),
        ccb.content.text("You feel dizzy and lightheaded from the constant hunger."),
        ccb.content.text("Your hands tremble as you try to find something, anything, to eat."),
    })
    add_snippets("empty_emaciated", {
        ccb.content.text("Your empty stomach gnaws at you.  You really need something to eat."),
        ccb.content.text("You feel like a shadow of your former self, your body wasting away."),
        ccb.content.text("Every rib is visible, your skin stretched thin over your bones."),
        ccb.content.text("You feel a deep, bone-deep weariness, as if your body is giving up."),
        ccb.content.text("Your muscles are wasting away, leaving you feeling weak and frail."),
    })
    add_snippets("emaciated", {
        ccb.content.text("You are EMACIATED!"),
        ccb.content.text("Your body is little more than skin and bones."),
        ccb.content.text("You feel a constant, gnawing hunger that never seems to go away."),
        ccb.content.text("Every movement is an effort, your body weak and frail."),
        ccb.content.text("You feel like you're wasting away, your body slowly consuming itself."),
    })
    add_snippets("empty_malnutrition", {
        ccb.content.text("You feel weak due to malnutrition."),
        ccb.content.text("Your body feels starved of essential nutrients, leaving you feeling weak and sick."),
        ccb.content.text("You feel a persistent ache in your bones, a sign of severe malnutrition."),
        ccb.content.text("Your skin is pale and sallow, a sign of your body's desperate need for nutrients."),
        ccb.content.text("You feel a constant sense of fatigue, your body struggling to function."),
    })
    add_snippets("malnutrition", {
        ccb.content.text("Despite having something in your stomach, you still feel like you haven't eaten in days…"),
        ccb.content.text("You feel a persistent sense of hunger, even after eating."),
        ccb.content.text("Your body feels weak and frail, a sign of severe malnutrition."),
        ccb.content.text("You feel a constant sense of fatigue, your body struggling to function."),
        ccb.content.text("You feel a persistent ache in your bones, a sign of severe malnutrition."),
    })
    add_snippets("empty_low_cal", {
        ccb.content.text("You've lost quite a bit of weight recently.  You might want to eat more food."),
        ccb.content.text("Your clothes hang loosely on your frame, a sign of your recent weight loss."),
        ccb.content.text("You feel a persistent sense of fatigue, your body struggling to function."),
        ccb.content.text("Your body feels weak and frail, a sign of your recent weight loss."),
        ccb.content.text("You feel a constant sense of hunger, your body desperate for calories."),
    })
    add_snippets("low_cal", {
        ccb.content.text("You feel that you need to consume more calories."),
        ccb.content.text("Your body feels weak and frail, a sign of your recent weight loss."),
        ccb.content.text("You feel a persistent sense of fatigue, your body struggling to function."),
        ccb.content.text("Your clothes hang loosely on your frame, a sign of your recent weight loss."),
        ccb.content.text("You feel a constant sense of hunger, your body desperate for calories."),
    })
    add_snippets("<home_pictures>", {
        { id = "home_picture_1", text = ccb.content.text("A brightly lit photo depicting several large pine trees.  A beautiful brunette-haired woman is standing next to a small gray owl on a wooden perch.  She seems nervous standing next to the scowling owl.") },
        { id = "home_picture_2", text = ccb.content.text("A man in a polo shirt and sunglasses stands in front of a fence, holding a leafy branch.  The man grins ear to ear as a giraffe reaches down and messily chews the leaves off of the branch.") },
        { id = "home_picture_3", text = ccb.content.text("This is a worn family photo.  A group of people stand in front of a pier next to a shimmering lake.  In the rear center of the crowd stands a tall, well-built man in his 60s.  He is flanked by six children of various ages, all smiling awkwardly for the camera.") },
        { id = "home_picture_4", text = ccb.content.text("This blurry photo appears to have been taken at some sort of party.  A group of three people strike goofy poses as a bride and groom laugh heartily in the background.") },
        { id = "home_picture_5", text = ccb.content.text("A family photo of a snowy morning.  Two young girls, bundled up in heavy winter clothing, stand in front of a mountain far in the background — which mountain it was, you couldn't say.  The girls are cheerfully smiling.") },
        { id = "home_picture_6", text = ccb.content.text("A photo of a group of young people in costumes.  They are all dressed in various anime character costumes and are striking poses for the camera.  In the background, the entrance of a convention center has, written large on its entrance, 'Animaine'.") },
        { id = "home_picture_7", text = ccb.content.text("A looming storm dominates the space of this photo; dark clouds are scattered, promising miserable rain.  Towards the bottom right of the photo stands a bearded man in a raincoat, carrying a fishing rod in one hand and a hooked fish in the other.  He is brightly lit by the camera's flash, which reveals his broad grin.  Written in permanent marker on the picture frame is the phrase, 'In and out just in time!'") },
        { id = "home_picture_8", text = ccb.content.text("Two adult men stand front and center in this picture, comically covered all over in small splashes of paint and wearing paintball masks.  Two boys and a girl surround them with masks still on, cheerfully holding their paintball guns in the air in celebration of victory.") },
        { id = "home_picture_9", text = ccb.content.text("A smiling young woman wearing a band t-shirt is in the driver seat of a car, with an older man sitting in the passenger seat next to her, sweating profusely.  Written in colorful Sharpie at the bottom of the frame is, 'Dad teaching me how to drive a manual for my drivers license'.") },
        { id = "home_picture_10", text = ccb.content.text("Two dogs are perched on a couch.  One appears to be a rottweiler; the other is a black corgi mix.  Both are staring hungrily at the chip the photographer is holding just below the camera.") },
        { id = "home_picture_11", text = ccb.content.text("A photograph of an open field of verdant grass.  A golden retriever is joyfully chasing a young boy through the field.  The boy is smiling and trailing a small piece of rope as he runs, and the dog seems intent on catching it.  Written in black marker is 'James at grandpa's ranch.'") },
        { id = "home_picture_12", text = ccb.content.text("A framed clipping of a local newspaper article.  Displayed in bold font, the headline reads, 'Local Firefighter Saves Family of 7 from House Fire!'  A picture of a burning house surrounded by firetrucks and scrambling firefighters is displayed in full color.") },
        { id = "home_picture_13", text = ccb.content.text("A framed clipping of a newspaper article.  It's a picture of an opening ceremony for a pristine park, with a group of people standing behind the ribbon spanning the entrance, just as it is being cut.") },
        { id = "home_picture_14", text = ccb.content.text("A framed clipping of a newspaper article.  'Annual Chili Cook-off Winner'.  Enclosed is a small article about the winner and the secret recipe.") },
        { id = "home_picture_15", text = ccb.content.text("An old black-and-white photo from many years ago.  It features a group of people at a long table dressed for a fancy dinner party.  Inscribed across it is 'Grey Moose Lodge Christmas Party 1973.'") },
        { id = "home_picture_16", text = ccb.content.text("A picture of a group of several people at a painting class.  They each display their attempt at painting a sunset over waves.  The people are smiling and laughing at the varied quality of each painting, with wine glasses perched in one hand and their pictures in the other.") },
        { id = "home_picture_17", text = ccb.content.text("A picture of a house under construction.  Several men are evidently in the midst of working on the building; however, they have all stopped to face the camera and smile for the picture.") },
        { id = "home_picture_18", text = ccb.content.text("A picture of a Renaissance Fair.  A petite woman in ornate medieval clothing is holding a gigantic turkey leg and dramatically biting into it with exaggerated force.") },
        { id = "home_picture_19", text = ccb.content.text("An older black man with a greying beard sits proudly on a chopper motorcycle, his beaming smile directed towards the camera.  To his side are several other men on their own motorcycles, smiling in the same manner.  Scribbled on the photo's edge is 'Told you we could fix it up!'") },
        { id = "home_picture_20", text = ccb.content.text("This appears to be a photo of a woman a distance away from a city.  She's taking a selfie and trying to get as much of the city in frame as possible as the clouds hover over the town, with the sun beaming between them gloriously.") },
        { id = "home_picture_21", text = ccb.content.text("A photo of a large crowd enjoying an air show.  Several jets streak overhead high in the distant sky.") },
        { id = "home_picture_22", text = ccb.content.text("A photo of eight people celebrating some manner of victory.  They are in the lobby of an escape room and have 'Secret of the Tomb' 'completed in 57 minutes and 12 seconds' displayed behind them.") },
        { id = "home_picture_23", text = ccb.content.text("A worn painting.  It depicts a brown deer running through trees and is signed, 'A. Whitmer'.") },
        { id = "home_picture_24", text = ccb.content.text("A framed family photo.  The family stands together among autumn leaves.  They stand in front of a large house with pillars near the front door.") },
        { id = "home_picture_25", text = ccb.content.text("A framed photo of a beautiful woman gazing sadly out of view.  She is looking downward, and her profile is partly obscured by her hair.") },
        { id = "home_picture_26", text = ccb.content.text("A framed sketch of a young couple.  They are seated on a bench and are embracing each other lovingly.") },
        { id = "home_picture_27", text = ccb.content.text("This is a jigsaw puzzle that has been glued and framed.  It depicts a chestnut brown horse trotting towards the foreground and a cloudy blue sky above.  You can't help but wonder how long it took to finish it.") },
        { id = "home_picture_28", text = ccb.content.text("This is an ink impression of a pair of baby feet.  'Congratulations, grandpa!' is written in exuberant cursive.") },
        { id = "home_picture_29", text = ccb.content.text("A photo of a laughing mother hugging her mud-covered son.  He's covered from head to toe and is squinting from behind his mud-caked face.") },
        { id = "home_picture_30", text = ccb.content.text("A photo of a young girl playing a cello almost as large as she is.  Her sister stands behind her, smiling for the camera.") },
        { id = "home_picture_31", text = ccb.content.text("A framed photo of a dog—it's a slightly bug-eyed mutt with a goofy expression.  Printed on the wooden frame is 'Missing you every day.'") },
        { id = "home_picture_32", text = ccb.content.text("A photo of a man standing atop a large rock on a beach's shore, waving to the camera.  You can see a small city and piers in the distance behind him.") },
        { id = "home_picture_33", text = ccb.content.text("A framed newspaper article.  'New Restaurant Opened by Famous Chef'.  A middle-aged woman stands proudly in front of the restaurant's doors, gesturing as if to welcome the viewer within.") },
        { id = "home_picture_34", text = ccb.content.text("This is an amateur still-life painting depicting a table of fruit and a bottle of wine.  It is signed 'V.A.' in the bottom right.") },
        { id = "home_picture_35", text = ccb.content.text("A gloomy painting of a man in a boat during a storm.  The man is rowing towards a lighthouse in the distance.") },
    })
    add_snippets("<hp_nested>", {
        { id = "hp_nested_01", text = ccb.content.text("A scaled-down image of a famous movie poster!  <movie_poster>") },
        { id = "hp_nested_02", text = ccb.content.text("A framed photo from a graduation ceremony.  It features <grad_base>, wearing a <color> gown.  <grad_details>") },
        { id = "hp_nested_03", text = ccb.content.text("Someone took the time to frame this small puzzle.  It depicts <puzzle_desc>") },
    })
    add_snippets("<movie_poster>", {
        { id = "movie_poster_01", text = ccb.content.text("An imposing figure stands in an old-fashioned diving suit, the mask radiating faint, electric blue light!  The poster is signed by a few members of the cast.") },
        { id = "movie_poster_02", text = ccb.content.text("It shows an overlap of two faces: on the left is a small boy, and on the right, a dead-eyed killer!") },
        { id = "movie_poster_03", text = ccb.content.text("It features a horrifically mutated but vaguely humanoid reptile, cowering in a dark corner.  Across the bottom, oozing text reads \"Prehistoric Pandemonium, February 14, 2021.\"") },
        { id = "movie_poster_04", text = ccb.content.text("Harsh light spills across a woman's face.  In the shadows behind her, a masked figure lurks with a sickle in hand!") },
        { id = "movie_poster_05", text = ccb.content.text("A man is dressed in horrible green makeup, arms outstretched, broken teeth bared in an attempt to scare the viewer.  It looks like a cheesy zombie movie from the '80s.") },
        { id = "movie_poster_06", text = ccb.content.text("It features two attractive people, arms crossed.  All these movie posters look the same…") },
        { id = "movie_poster_07", text = ccb.content.text("Two men are in a diner, one a waiter and the other a customer.  Both are smiling coyly, their eyes locked, fingertips barely touching beside a mug of coffee.") },
        { id = "movie_poster_08", text = ccb.content.text("Two women stand on opposite sides of the poster, one with a little girl and one with a little boy.  Both of the children are pouting, but the women smile placidly.  Across the middle is text that reads \"Your Mom Can't Date My Mom!\"") },
        { id = "movie_poster_09", text = ccb.content.text("A short, petite woman with frizzy blonde hair is pointing her finger angrily at the face of the man next to her.  By comparison, he's tall, with dark, tanned skin and a huge beard, his muscles bulging beneath a flannel shirt.  The title across the poster reads \"Coed vs Lumberjack\" with text that promises hijinks.") },
        { id = "movie_poster_10", text = ccb.content.text("A nerdy, dark-skinned teenager peers down from the balcony of his college dorm.  On the ground, a strikingly beautiful young woman is tending to the flowers in her garden.  The title reads \"The Goddess Next Door.\"") },
        { id = "movie_poster_11", text = ccb.content.text("It features a bald, angry man holding a gun in one hand and a cellphone in the other.  Text across the poster reads \"Hope Dies… THIS SUMMER.\"") },
        { id = "movie_poster_12", text = ccb.content.text("A black woman stands in an action pose, a katana held in a two-handed grip.  Around her are men in suits holding a variety of weapons.  The title simply reads \"Grace.\"") },
        { id = "movie_poster_13", text = ccb.content.text("There's horror movie lettering in green and red that reads \"The Christmas Ghoul.\"  The main imagery is a rotten, decaying cartoon monstrosity wearing a Santa hat.") },
        { id = "movie_poster_14", text = ccb.content.text("It features a young man with a chiseled jaw, dressed in a World War II-era uniform.  He's struggling to raise a tattered American flag.") },
    })
    add_snippets("<grad_base>", {
        { id = "grad_base_01", text = ccb.content.text("a grinning, excited <character_gender_adjective>") },
        { id = "grad_base_02", text = ccb.content.text("a serious-looking <character_gender_adjective>") },
        { id = "grad_base_03", text = ccb.content.text("a gently smiling but still reserved <character_gender_adjective>") },
        { id = "grad_base_04", text = ccb.content.text("a nervous <character_gender_adjective>") },
        { id = "grad_base_05", text = ccb.content.text("a vaguely sleepy-looking <character_gender_adjective>") },
        { id = "grad_base_06", text = ccb.content.text("a bespectacled <character_gender_adjective>") },
        { id = "grad_base_07", text = ccb.content.text("a smugly grinning <character_gender_adjective>") },
        { id = "grad_base_08", text = ccb.content.text("a startled and blinking <character_gender_adjective>") },
    })
    add_snippets("<grad_details>", {
        { id = "grad_details_01", text = ccb.content.text("Nearby friends are waving at the camera.") },
        { id = "grad_details_02", text = ccb.content.text("An older woman stands with a hand on the new graduate, smiling.") },
        { id = "grad_details_03", text = ccb.content.text("A young woman stands beside the graduate, love and adoration etched on her face.") },
        { id = "grad_details_04", text = ccb.content.text("A proud father stands with a hand on the shoulder of the recent graduate.") },
        { id = "grad_details_05", text = ccb.content.text("Someone in the background holds a sign that reads \"No More Teachers' Dirty Looks!\"") },
        { id = "grad_details_06", text = ccb.content.text("A cap and tassel lie discarded in the grass.") },
        { id = "grad_details_07", text = ccb.content.text("The recent graduate isn't alone; a much younger sibling stands with their face buried in the folds of the gown.") },
    })
    add_snippets("<puzzle_desc>", {
        { id = "puzzle_desc_01", text = ccb.content.text("a serene park scene with a family having a picnic.") },
        { id = "puzzle_desc_02", text = ccb.content.text("two little <dog_breed> puppies.  They look adorable, as expected.") },
        { id = "puzzle_desc_03", text = ccb.content.text("the sky at sunset, ablaze with subtle differences in color, not a cloud in sight.  It must have been difficult to put together.") },
        { id = "puzzle_desc_04", text = ccb.content.text("a beautiful bouquet of flowers, mostly <flowers>, in a glass vase.") },
        { id = "puzzle_desc_05", text = ccb.content.text("a detailed and ornate railyard, showing a multitude of trains.  The pieces are very small, truly a difficult puzzle.") },
    })
    add_snippets("<dog_breed>", {
        { id = "dog_breed_01", text = ccb.content.text("beagle") },
        { id = "dog_breed_02", text = ccb.content.text("bulldog") },
        { id = "dog_breed_03", text = ccb.content.text("chihuahua") },
        { id = "dog_breed_04", text = ccb.content.text("corgi") },
        { id = "dog_breed_05", text = ccb.content.text("Labrador") },
        { id = "dog_breed_06", text = ccb.content.text("pitbull") },
        { id = "dog_breed_07", text = ccb.content.text("Border Collie") },
        { id = "dog_breed_08", text = ccb.content.text("boxer mastiff") },
        { id = "dog_breed_09", text = ccb.content.text("dachshund") },
        { id = "dog_breed_11", text = ccb.content.text("German shepherd") },
        { id = "dog_breed_12", text = ccb.content.text("Great Pyrenees") },
        { id = "dog_breed_13", text = ccb.content.text("rottweiler") },
        { id = "dog_breed_14", text = ccb.content.text("cattle dog") },
        { id = "dog_breed_15", text = ccb.content.text("Samoyed") },
        { id = "dog_breed_16", text = ccb.content.text("Flat-coated Retriever") },
    })
    add_snippets("mutant_kid_boss", {
        { id = "mutant_kid_boss_1", text = ccb.content.text("A faded crayon drawing on the backside of a random observational log.  Half a dozen badly-proportioned black and white figures stand around what's probably supposed to be a child lying on a table under an overhead light.  The faces of the large figures are blank, but the child's eyes are wide open.") },
        { id = "mutant_kid_boss_2", text = ccb.content.text("A faded crayon drawing on a page torn out from a notebook.  In it a small figure is surrounded by three colorful monsters, each labeled with a name in horrible handwriting.") },
        { id = "mutant_kid_boss_3", text = ccb.content.text("Two black-and-white crayon drawings on a piece of cardboard.  The first shows an adult figure leading a small animal away from a child.  On the second, the child is sitting next to a larger, meaner-looking creature.") },
        { id = "mutant_kid_boss_4", text = ccb.content.text("A faded crayon drawing on the back of a bureaucratic form.  It shows a small child sitting on a chair surrounded by many adults.  Most of them are only indistinct blobs of white and black, but a single figure stands out by being lovingly colored - and labeled with a large \"T\".") },
        { id = "mutant_kid_boss_5", text = ccb.content.text("A faded pencil drawing on a scrap of paper.  It shows a small child playing with building blocks under the gaze of a security camera.  In the background the fuzzy outlines of an adult are seen through a large window.") },
    })
    add_snippets("lab_postit_bio", {
        { id = "lab_postit_bio_1", text = ccb.content.text("Subject amortization too high.  Lower dosage?") },
        { id = "lab_postit_bio_2", text = ccb.content.text("Enrichment makes for better data.  Coloring book?") },
        { id = "lab_postit_bio_3", text = ccb.content.text("Reduce caloric intake.  Stress potentiates the process.") },
        { id = "lab_postit_bio_4", text = ccb.content.text("WHEN IN DOUBT, INCINERATE") },
        { id = "lab_postit_bio_5", text = ccb.content.text("Requisition more subjects when half have been processed.") },
        { id = "lab_postit_bio_6", text = ccb.content.text("Droppings caustic, handle with care") },
        { id = "lab_postit_bio_7", text = ccb.content.text("DON'T remove from cage between 10-12 PM (it knows)") },
        { id = "lab_postit_bio_8", text = ccb.content.text("Can walk on ceiling") },
        { id = "lab_postit_bio_9", text = ccb.content.text("More eggs, keeps eating them") },
        { id = "lab_postit_bio_10", text = ccb.content.text("DON'T LICK") },
    })
    add_snippets("lab_postit_blob", {
        { id = "lab_postit_blob_1", text = ccb.content.text("Dismember within 15 minutes") },
        { id = "lab_postit_blob_2", text = ccb.content.text("No weight difference - superpositional?") },
        { id = "lab_postit_blob_3", text = ccb.content.text("TODO: terminate subject within a week") },
        { id = "lab_postit_blob_4", text = ccb.content.text("Need more bodies - Mass General?") },
        { id = "lab_postit_blob_5", text = ccb.content.text("Reinforce doors") },
        { id = "lab_postit_blob_6", text = ccb.content.text("Where does the energy come from?") },
        { id = "lab_postit_blob_7", text = ccb.content.text("Anaerobic conditions without change in activity <-> temperature?!") },
        { id = "lab_postit_blob_8", text = ccb.content.text("Ashes still contaminated") },
        { id = "lab_postit_blob_9", text = ccb.content.text("Removed parts fuse preferentially to original host") },
        { id = "lab_postit_blob_10", text = ccb.content.text("Never dead") },
    })
    add_snippets("lab_postit_migo", {
        { id = "lab_postit_migo_1", text = ccb.content.text("Don't listen") },
        { id = "lab_postit_migo_2", text = ccb.content.text("Damage -> Resin\nArmor?\nBlood?\nBribe?") },
        { id = "lab_postit_migo_3", text = ccb.content.text("Stay quiet.  They can hear you.") },
        { id = "lab_postit_migo_4", text = ccb.content.text("Resin return: 0.45 on vegetable matter, 0.51 on meat, 0.66 on nonsedated live meal (vertebrate preference)") },
        { id = "lab_postit_migo_5", text = ccb.content.text("How can they see me up here?") },
        { id = "lab_postit_migo_6", text = ccb.content.text("Only post-mortems on the big ones from now on -- equipment's expensive") },
        { id = "lab_postit_migo_7", text = ccb.content.text("Dim lights before feeding for lightshow") },
        { id = "lab_postit_migo_8", text = ccb.content.text("Prefers prey capable of vocalization -- implanted speakers work but no repeats") },
        { id = "lab_postit_migo_9", text = ccb.content.text("Blast with white noise as a deterrent?") },
        { id = "lab_postit_migo_10", text = ccb.content.text("Likes it warm, not bothered by cold") },
    })
    add_snippets("lab_postit_portal", {
        { id = "lab_postit_portal_1", text = ccb.content.text("Increase frequencies in odd steps - local discontinuity!") },
        { id = "lab_postit_portal_2", text = ccb.content.text("Limit time spent in-phase to 29.1 minutes") },
        { id = "lab_postit_portal_3", text = ccb.content.text("Sub-plane 117RA likes prime-numbered calibration pings") },
        { id = "lab_postit_portal_4", text = ccb.content.text("First the candle, then the blood, NOT THE OTHER WAY AROUND") },
        { id = "lab_postit_portal_5", text = ccb.content.text("Remember Jake?  Me neither.") },
        { id = "lab_postit_portal_6", text = ccb.content.text("Keep line of sight minimal") },
        { id = "lab_postit_portal_7", text = ccb.content.text("Calibrate on 013TQ for manned transfers") },
        { id = "lab_postit_portal_8", text = ccb.content.text("No touching returning probes, even if they beg you to") },
        { id = "lab_postit_portal_9", text = ccb.content.text("Remember to forget.  Forget to remember.") },
        { id = "lab_postit_portal_10", text = ccb.content.text("Scream at Maintenance for a replacement again") },
    })
    add_snippets("lab_postit_tech", {
        { id = "lab_postit_tech_1", text = ccb.content.text("Don't release switch before discharge") },
        { id = "lab_postit_tech_2", text = ccb.content.text("Shielding corrodes too fast\n\nMount on drone?") },
        { id = "lab_postit_tech_3", text = ccb.content.text("Meltdown after 3 shots") },
        { id = "lab_postit_tech_4", text = ccb.content.text("Need more power") },
        { id = "lab_postit_tech_5", text = ccb.content.text("Ho lasers stabilize the compound long enough") },
    })
    add_snippets("lab_file_bio", {
        { id = "lab_file_mutagen", text = ccb.content.text("All test subjects regardless of exact test objective or body weight require a priming dose of 50 mL PE012 delivered orally (sweetener or other flavoring may increase ease of application, depending on subject species), followed by an incubation period of 24 hours.  Testing any mutagen-class agent without this priming procedure requires dosages that are inactionable at XEDRA-07's current production rates and the difficulty inherent in PE012 transports.") },
        { id = "lab_file_mutagen_rev1", text = ccb.content.text("All test subjects regardless of exact test objective or body weight require a priming dose of 50 mL PE012 delivered orally, followed by a one-hour quarantine observation.  Should the subject show macrophenotypic changes in observation (and the planned test isn't to evaluate PE012's effects), the subject is to be terminated and processed, with all reports sent to Administration for archival.  If the subject remained unchanged the testing can proceed after 24 hours of incubation, as per the previous protocol.") },
        { id = "lab_file_mutagen_rev2", text = ccb.content.text("Recent developments in mutagen production have rendered the previous priming protocol unnecessary.  As of today testing can begin with the test compound directly, in the previous post-priming dosage.  Should this dose produce no discernible effect, the subject's origin and any data pertaining their location in the last year is to be submitted for archival.  Tests can resume after a 24 hour incubation period, provided sufficient compound is still on hand.") },
        { id = "lab_file_mutagen_psa1", text = ccb.content.text("All mutagen testing (including priming, observation, main test, dissection, and analysis) is to be conducted in a strictly hands-off manner, using remote-controlled disposable equipment.  All samples, remains, equipment and excretions are to be disposed of observing Level 7 biohazard protocols.  In case of accidental personnel contact with test subjects after the priming sequence, all exposed personnel are to be isolated, processed by security, and relocated to XEDRA-10 in accordance with biohazard transfer guidelines.") },
        { id = "lab_file_mutagen_psa2", text = ccb.content.text("In light of the facility-wide quarantine and recent developments, mutagen tests may from now on be conducted with direct personnel-subject contact if disposable equipment is not available.  All personnel directly involved in such tests are to keep a detailed self-checkup diary including basic biometric data (height, weight, color of eyes, skin pigmentation), report any observed phenotypical changes, and to submit to biweekly medical evaluations.  Remains of test subjects and affected personnel are to be processed on-site and stored in tamper-proof biohazard containers until further notice.") },
        { id = "lab_file_mutagen_psa3", text = ccb.content.text("To speed up the rate of mutagen research, XEDRA facilities of Level II and above with experience in mutagen handling will receive the information and equipment necessary for on-site mutagen production within the week.  All facilities involved will be placed under quarantine until further notice, barring automated supply shipments.  Automated security is to be activated and control handed over to the local Melchior uplink.  This restriction is to be lifted at the discretion of Administration, or the next-in-line following the established contingency protocols.") },
    })
    add_snippets("log_mutagen_animal", {
        { id = "test_1", text = ccb.content.text("Subject: Canis familiaris, 35 kg\n\nPE012 priming: Yes\n\nCompound: PE012\n\nObjective: Establish PE012's phenotypic range for subject species\n\nProtocol:  50 mL oral dose, 3 hour observation before dissection\n\nLive observation: Dosage without incident, after 7.3 minutes sudden distress with subject scratching their flank furiously, scratching ceases after successfully removing fur from the reachable body surface.  Subject keeps vocalizing distress, voice range audibly shifting as the facial structure rearranges itself to make room for 2 large, curved fangs.  After a brief period of trashing subject falls prone rolled into a ball and stops vocalizing.  IR observation reveals falling core temperatures, equalizing to the ambient temperature 2.1 hours after initial dosing.  Presuming subject expiration automatic retrieval drone enters the observation enclosure and approaches the subject's body.  IR observation detects a sudden increase in core temperature coinciding with the enclosure's opening, after consulting the Chief Investigator retrieval attempt proceeds.  On approach of the retrieval drone subject's body shifts slightly, and at ~1.2 m distance the subject grabs the drone with  its elongated tail and proceeds to attack it, successfully piercing its armor plating in multiple spots.  Drone is rendered inoperable after a series  of targeted strikes against its wheel joints and successfully flipping the drone on its back.  Subject termination using standard HCN insufflation, second retrieval attempt uneventful.\n\nDissection findings: Cutis easily removed, subcutis replaced by brittle, sharp scales of keratin.  Neurocranium and brain without macroscopic deviation, major restructuring of the snout, the accessory fangs are revealed to be bone spikes growing from the os zygomaticus, connected to swollen salivary glands pocked by local necrotic lesions - samples taken for toxicology.  Lungs and heart without macroscopic deviation, liver loaded with 3-5 mm large cysts, intestines and pancreas with greenish discoloration.  Superfluous kidneys of variable size (3-18 cm) scattered across the mesenterium secreting a mucous liquid without obvious function.") },
        { id = "test_2", text = ccb.content.text("Subject: Rattus norvegicus domestica, 450 g\n\nPE012 priming: Yes\n\nCompound: PE027\n\nObjective: Establish PE027's phenotypic range for subject species, evaluate cost/benefit of subjects trained for voluntary self-dosage\n\nProtocol: Enclosure with a water pool, voluntary dosage from food dispenser\n\nLive observation: Trained subject, first dosage after 5 minutes.  After an initial calm period subject rubs off their fur on the enclosure's wall, revealing metallic scales.  Three dosages in short succession, after which subject falls over.  Subject is placed in the water by robotic arm, where it began swimming.\n\nDissection findings: phenotypic changes consistent with PE027's usual profile - in this case the gills replaced the upper lobes of the subject's lungs, opening to the outside over the scapula.  Digestive track shortened considerably, liver atrophic, teeth replaced by needles reminiscent of an anglerfish.  Blue fluorescent organ between the hemispheres.") },
        { id = "test_3", text = ccb.content.text("Subject: Ergonomic-stage nest of Dolichovespula maculata, queenright\n\nPE012 priming: No, long-term study\n\nCompound: PE031\n\nObjective: Observe the effects of a phenotypically-similar mutagen on eusocial insects\n\nProtocol: Nest outfitted with multiple fiberoptic cameras for safe observation, transplanted to a large enclosure, and provided with PE031-laced nutrient paste\n\nLive observation: Considerable worker loss in the first week, remaining workforce refrains from recycling the corpses.  Dissection of recovered worker remains show no phenotypical changes.  Queen grows in size and sprouts an ancillary pair of wings on its abdomen, shows increased aggression towards workers and larvae hatched prior to PE031 exposure.\n Rapid increase in both nutrient paste and nesting material consumption coinciding with the emergence of the first post-exposure workers.  Nest is expanded in all directions, partly leaving cells exposed during the restructuring.\n First sighting of potentially emergent queens on day 51 as three examples make a concerted effort to remove the last uncovered fiberoptic camera from the nest.  After consulting Administration test proceeds without direct in-nest observation up to day 100, worker phenotypes and behavior show a wide range of variation during this time (including body length, wing morphology and number, stinger size, leg number and placement, mandible configuration etc.).\n On day 100 attempted termination of the nest using HCN, this causes obvious disruption but shows no lethality even at 5,0% v/v.  To prevent an explosion hazard, the emergency alternative of flushing the enclosure with CO is chosen, leading to cessation of external activity after 20 minutes.  Uneventful retrieval of nest and specimens for dissection after an additional safety margin of 2 hours.\n\nDissection findings: The nest's superstructure resembles those of the wild-type nests, aside from notably larger cells (up to 33 cm depth) and the addition of four connected sub-nests budding off the main body.  Caste identification proves to be a challenge given the highly variable morphology, after thorough dissection 6 queens (including the foundress), 814 workers, and 27 drones are found - despite the experiment's duration the nest hasn't made the switch to drone/queen production.  The founding queen mutated considerably since the last observation, sporting a bifurcated abdomen with two ancillary pairs of wings and three asymmetrically-placed stingers each…") },
        { id = "test_4", text = ccb.content.text("Subject: Danio rerio\n\nCompound: PE065\n\nObjective: Establish PE065's phenotypic range using a well-understood and nonthreatening subject\n\nProtocol: Full-sized aquatic enclosure with reinforced glass observation ports and a small terrestrial area, 3 dosages of nutrient pellets containing test compound.  Given the experiences gathered in previous tests involving PE065 a large surplus of nutrient pellets is kept in a fast-release container above the water to provide a distraction should premature termination become necessary.\n\nLive observation: First dosage reluctantly consumed by subject after 6 hours of fasting, no change observed until 25 minutes post-dosage when activity levels suddenly increased and subject shows food-seeking behavior.  Second and third dosages are provided along with 15 kg of untampered nutrient pellets, subject consumes the entire amount within 15 minutes while growing in size considerably.  Subject stops feeding and enters a low-activity state floating vertically, and begins exuding a faint violet light.\n Appearance of the first major phenotypic deviation at 78 minutes after first dosage as two asymmetric tentacles emerge from the gills and begin growing towards the water surface, followed shortly by two pairs of articulated legs penetrating the scales proximal from the tail.\n 92 minutes after first dosage the tentacles breach the water surface and their tips open up to reveal a matrix of exposed blood vessels held up by a cartilaginous matrix.  After the tentacles cease their adjustments subject begins moving towards the terrestrial area of the enclosure…") },
    })
    add_snippets("lab_file_portal", {
        { id = "lab_file_portal_1", text = ccb.content.text("Science and security personnel are required, other onsite staff are advised to keep a notebook on their person at all times and to take part in the weekly shorthand course.  In case of any occurrences subjectively considered out of the ordinary detailed notes are to be taken -as long as this appears safe- and submitted to Security provided the incident does not involve Security itself.  Should personnel find notes in their notebook they have no recollection of writing they are to submit it for review without further investigation.") },
        { id = "lab_file_portal_2", text = ccb.content.text("Initial immersion testing upon establishing a stable destination candidate is to be carried out utilizing a standardized series of six unmanned drones (specifications detailed separately) without any form of wireless capability, connected by an immersion-stable umbilical line to an isolated control terminal primeside operated by a mechanical arm by authorized science staff.  Upon retrieval the first three drones are to be incinerated without sampling, the fourth and fifth disassembled prior to incineration and the sixth (equipped with sampling capabilities) taken to analysis.") },
        { id = "lab_file_portal_3", text = ccb.content.text("Designating potential destinations for manned immersion attempts is at the sole discretion of Administration.  This designation may be revoked at any point, up to and including during an in-progress immersion.  Appeals are to be formally filed with the facility's Human Resources liaison, but are neither guaranteed a review nor an answer.  Noncompliance with this protocol is grounds for immediate quarantine of the involved facility and a thorough in-person review of all onsite staff by Security.") },
    })
    add_snippets("lab_file_psych", {
        { id = "lab_file_psych_1", text = ccb.content.text("The Lampetia Method of compliance training has been a resounding success, with science staffs of the participating facilities consistently scoring lower on the Berms Risk-Aversion Scale as well as the Carlson Empathy test sequence.  Interestingly, the most significant difference was shown in the facilities working on cadaver studies (according to our Security liaison, this being a triple-blinded study).  Prior score had little correlation to the scores recorded after intervention, however in three examined facilities there were instances of a particularly well-responding individual exponentially enhancing the Method's effect on close acquaintances.  Recruitment of these individuals into furthering the training's development is pending Administration approval.") },
        { id = "lab_file_psych_2", text = ccb.content.text("The Leonardo Project has shown to be a success at dramatically reducing staff stress stemming from vivisection studies.  Outsourcing the act of dissection itself to off-site, unaffiliated professionals and post-facto review of the captured feeds showed a marked increase in the affected staff's wellbeing.  Additional counseling opportunities are to be offered to the technician staff monitoring the feed directly, but it must be noted that they are easier to replace than scientific personnel.") },
        { id = "lab_file_psych_3", text = ccb.content.text("Effective immediately, the Counseling staff of all XEDRA locations is to begin rotating between sites on a bimonthly basis.  Affected personnel will be read into the exact rotational instructions by the facilities' Security Department at their discretion.  All session documentation, notes, audio logs, and personal effects are to be submitted for review on each transfer.  Personnel are reminded that all information gathered during their professional as well as private time in any one facility is to be considered confidential per the XEDRA information siloing protocols in effect.") },
    })
    add_snippets("log_psych", {
        { id = "dream_1", text = ccb.content.text("\"It's always a different dream, but always kind of the same.  I stand in a hallway and knock on a door for a joke, but I can't turn and run when the doorknob starts turning.  I stand up mockingly in class while the teacher's back is turned, but can't seem to sit back down as they turn back to look at me.   I dive into the beautiful, clear ocean, but freeze in place just below the surface as something rises from below to meet me.\"\n\n\"Do you feel any guilt about the work you do here, Jason?\"\n\n\"You know I'm not allowed to talk about any specifics.\"\n\n\"Of course, but I haven't asked what you're doing, I asked how you feel about it.\"\n\n\"I don't feel like we're doing anything wrong here.  On the contrary, I think leaving the work undone would be a thing to feel guilty about.  The untapped potential, the understanding we're building… it will change how we think of the world.  That has to be a good thing, right?\"\n\n\"And yet, in your dreams you feel like a kid caught with their hands in the cookie jar.\"\n\n\"I'd rather we drop this line of discussion, Doctor.\"\n\n\"Naturally, Jason.  Or would \"Chief Investigator\" make you feel more in control?\"") },
        { id = "dream_2", text = ccb.content.text("\"We are seen.  It's not long until we will be touched.\"\n\n\"Touched by what, exactly?\"\n\n\"Touched.  Chewed.  Tasted.  Digested.  Processed.  Excreted.\"\n\n\"Ramin, focus, please.  What is doing all that?  Or rather, what do you feel will be doing those things?\"\n\n\"It's big.  Bigger than the Sun.  Smaller than an atom.\"\n\n\"And what does this large small thing want, beyond touching us?\"\n\n\"It just is.  It needs no reason.  It needs only to exist.  It needs only to expand.\"\n\n\"Do you want to talk about Immersion 132R?\"\n\n\"There's nothing to talk about.  I wasn't there.  It didn't touch me.  I didn't look.  It didn't look back.  It didn't smile with a million rotten worlds in its mouth.\"\n\n\"Have you been taking your medication?\"\n\n\"Like they would help.  I tried, Doc, I really did.  But the truth is, I like having these thoughts.  They give me a certainty, and I am thankful for knowing how it will all end.  That we all belong to something, and nothing can take us from it now.\"") },
        { id = "dream_3", text = ccb.content.text("I keep dreaming the same dream ever since Dr. Yin's final session.  The same one she described with that vivid enthusiasm, like she could see it in the waking world as well.  I didn't understand the beauty of it back then, so I just took my notes as usual when one of them vents about the horrible things we encourage them to feel good about -- it is what I'm getting paid for, after all.  Looking at the transcript now, its dryness feels blasphemous: \"connected branches of gray vines\" he writes, unable to imagine the transcendence of the Whole stretching across infinity, connecting large and small, familiar and unknowable; \"moldy fuzz in a positive connotation - rural childhood?\" like an armchair psychotherapist grasping at straws, as if the eternal fractal was anything less than divine.  I am grateful for her allowing me to dream the same dream on for her, I only wish it came to me before I hastily reported the session to the bloodhounds at Security.  I remember being terrified of something, but the feeling melted in the radiance of my first night's sleep.  I will need to seek out others of a similar mind, to connect with them, to show them what we can become with time, but I need to be more careful than she was.") },
    })
    add_snippets("lab_file_security", {
        { id = "lab_file_security_1", text = ccb.content.text("Automated materiel transfers leaving XEDRA-07 are to be accompanied by at least 4 armed guards in Level 5 biohazard equipment stationed on the outer walkway of the transfer vehicle keeping constant visual contact with each other.  The cargo compartment is off-limits to all personnel while in transit, and any attempted entry into the compartment is grounds for immediate liquidation.  Remains of offending personnel are to be placed into a suitable biohazard container (provided in each automated transfer vehicle) and stored discreetly onboard until returning to XEDRA-07.") },
        { id = "lab_file_security_2", text = ccb.content.text("In light of recent incidents the rules of on-site communication have been updated.  Effective immediately, all current security shift teams are considered final, with rotation between teams requiring explicit approval of the facility's Head of Security and notifying Administration.  Shifts are adjusted to provide an ample buffer for each team to leave their habitation area without contact to the other shifts.  All shift change briefs are to be restricted to writing, with such documentation being submitted for archival.  Verbal contact between teams is to be kept at a minimum, requiring notification of the facility's Head of Security, and any involved parties are to document their exchange independently for archival.") },
        { id = "lab_file_security_3", text = ccb.content.text("Security personnel are reminded to route all concerns regarding behavior observed among Science personnel through the appropriate channels:  their local Head of Security, Human Resources liaison, or in case of assumed compromise of those reporting directly to Administration.  Direct confrontation is to be avoided, and interfering with in-progress studies is grounds for demotion followed by a thorough in-person review by off-site Security overseers.") },
    })
    add_snippets("log_sec", {
        { id = "interview_1", text = ccb.content.text("\"Please state your name and ID for the record.\"\n\n\"Dr. Maria Catarina Gonzales, S-7531.\"\n\n\"Thank you, Doctor.  You know why we're here, don't you?  Please tell us about your previous project supervisor.\"\n\n\"Ruslan was…\"\n\n\"Ruslan?\"\n\n\"I'm sorry, Dr. Lavochkin was extremely enthusiastic about our research when I arrived in the facility.  That enthusiasm had a way of dragging people with him, you know?  We wanted to see our subjects as he did, full of wonder and untapped potential.\"\n\n\"Did he ever tell you what it was that you were working on?\"\n\n\"Not really, no.  We were to \"characterize the effects of need-to-knowium on a wide range of living subjects\" was his little joke, back when he made jokes.\"\n\n\"When did that change?\"\n\n\"He became a lot more distant when we began testing PE050 and PE150, the intravenous formulation.  He sent us back to the pods way before he left the lab, and he started muttering about \"preparing the world\" for something under his breath.  That coincided with him requisitioning more… exotic test subjects.\"\n\n\"How did he rationalize those?\"\n\n\"He could be very convincing, and we were happy to see that spark again.  You want to hear about the centipedes, right?  L.coeculus are parthenogenetic and completely lack social behavior, making them a reasonable long-term subjects for PE050's \"societal predisposition\" effects, as we liked to call it.\"\n\n\"Do you still consider that decision \"reasonable\"?\"\n\n\"Not in the light of what happened, I suppose.  But your people kicking in the observation room's door and starting shooting wasn't the most reasonable course of action either, if we're being honest.\"\n\n\"We're not here to review the actions of Security on that day.  Did he ever mention anywhere he could be hiding?\"\n\n\"We weren't close, so no he didn't share the location of his secret treehouse.  With those things in tow he shouldn't be too hard to find though -- just follow the song of the centipedes.\"\n\n\"Thank you for the advice, Doctor.  I am to inform you that you are restricted to your residential pod until the review of your involvement in the incident is concluded.  You are expected to finish any remaining reports in the meantime, but your workstation will be isolated from the facility network otherwise.\"") },
        { id = "interview_2", text = ccb.content.text("\"Please state your name for the record.\"\n\n\"Fuck off.\"\n\n\"You are in possession of a fake driver's license issued to one Jonathan Smith, which is the alias you applied for employment with in our facility.  We will find out your real name in time, but I'll refer to you as Mr. Smith for this interview.  Is that acceptable, Mr. Smith?\"\n\n\"Fuck off.  I want to talk to my lawyer.\"\n\n\"You don't have a lawyer.\"\n\n\"I know my rights, shithead.  You won't get a word out of me before I talk to my lawyer.\"\n\n\"You seem to be confused about your situation, Mr. Smith.  As far as the world is concerned you stopped existing the moment you entered this facility, and as far as we are concerned you stopped having rights as soon as you tried to access areas above your provisional clearance.  Let me present your options going forward:  You continue withholding information from us and you will suffer a meticulously-documented accident leaving no doubt to your demise even though no body will ever be found.  Or you cooperate fully and without hesitation, in which case you will get to see the sky again and act like nothing has happened.  Am I understood?\"\n\n\"…yes.\"\n\n\"Please state your name for the record.\"\n\n\"M-my name is Thomas Wright.  I'm a, uh, a freelance journalist.\"\n\n\"What were you trying to accomplish in this facility, Mr. Wright?\"\n\n\"There was th-this guy offering good money for some pictures from the inside of this place.\"\n\n\"I don't suppose this man told you his name?\"\n\n\"No, no… He just handed me the application forms and the license, paid quarter up front, and said to bring the pictures to the same spot in a week's time.\"\n\n\"What did he say to expect here?\"\n\n\"This place is… look, you can't expect people not to talk about it, right?  You can't just put up a warehouse of a shipping company nobody's heard of practically overnight and act like it was always here.  He said you guys were a, uh, top secret prison for political prisoners.\"\n\n\"That explains your attempts to clumsily pick the first closed door you came across.  How did your employer contact you?\"\n\n\"A friend of a friend gave him my number, at least according to him.  If you haven't noticed in here times are tough, so I couldn't really afford to be picky about work even before he started throwing cash around.\"\n\n\"Very well.  While we verify that account my colleagues here will take you through a tour of our facility:  You will take photographs with your \"hidden\" camera when and where they instruct you to.  You will submit these pictures for review and remain in our custody until we can be certain of your compliance.  You will be released and at the appointed time you will hand over the pictures to your employer.  You will not mention this conversation to them, or to anybody outside of this room.  You will enjoy your well-earned payment, far away from this facility.  Am I understood?\"\n\n\"Yes, sir, I can do that.\"\n\n\"Excellent, Mr. Wright.  I look forward to never seeing you again.\"") },
        { id = "surveillance_1", text = ccb.content.text("<color_green>BACKTRACE OF INCIDENT X12/ES081, CIVILIAN VIDEO FOOTAGE EXTRACTED, ENHANCED AND VISUALLY TRANSCRIBED BY MELCHIOR\nTARGET SEATED ON THE TERRACE OF JONES WHARF SEAFOOD, BATH, ME</color>\nS-1010:\"Why would you think meeting aboveground is a good idea?\"\"\n\nM-3825:\"Come on, seeing the sky is nice.  I also can't shake the feeling that they are running the water recirculation system already, so I wanted to drink coffee that I'm pretty sure isn't made of my own piss.\"\n\nS-1010:\"You said you wanted to discuss something important?\"\n\nM-3825:\"What are your guys working on?\"\n\nS-1010:\"You can't be this stupid, Adrian.  I'm leaving.\"\n\nM-3285:\"Dad, I know you consider my profession a \"bunch of feelgood bullshit\", but the impact the work has on your people makes me worry about… well, everything.  The dreams, the new phobias, the occasional honest sentence they blurt out by mistake, it's all decidedly apocalyptic.\"\n\nS-1010:\"You always had an overactive imagination.  I thought bringing you onboard would help keep you out of trouble, but I was obviously mistaken.  If you'll excuse me, I need to go organize the expedited reassignment of an unreliable Psych consultant.\"\n\nM-3285:\"Charming as always, but I already requested the termination of my employment from Admin.  I'll have my hands full soon, and I don't feel like being stuck in that hole with a baby when whatever makes your people dream of eating their mother alive happens.\"\n\nS-1010:\"…what?\"\n\nM-3285:\"You heard me just fine, Dad.  I'm leaving our employer to be a better father than the one I grew up with, but I need to know if I should make any preparations for the future.  So I ask again, for the last time: should I be worried about the world?\"\n\nS-1010:\"No, Adrian, you should be worried about providing for your family.  Leave worrying about the world to the people who can actually do something about it.\"") },
        { id = "surveillance_2", text = ccb.content.text("<color_green>STANDARD IN-FACILITY AUDIO RECORDING, CUSTODIAN STORAGE SPACE ROOM ID X61/-4/037</color>\"\n\n\"What the fu…\"\n\n\"Shut up for a second<color_green>[EXTRAPLANAR INTERFERENCE DETECTED.  CALIBRATION PLANE 091RQ CI 0.98 TIME SPENT 15784 MS ACCEPTABLE]</color>alk for a bit.\"\n\n\"Jesus, Anna, is tha<color_green>[INTERFERENCE SOURCE SHIFTING ALONG EPSILON.  CALIBRATION PLANE 091BR CI 0.65 TIME ELAPSED 8144 MS ACCEPTABLE]</color>a night's sleep?\"\n\n\"I can sleep after I figure out what we got ourselves into.\"\n\n\"What we go… Is this about Marie?  Look, she always was too sensitive for her own good and the work got to her.  We don't exactly deal with sanity-friendly things, it was bound to send one of us breaking down sooner or later.\"\n\n\"The work didn't get to her.  Security did.\"\n\n\"Anna, she hun<color_green>[INTERFERENCE SOURCE SHIFTING ALONG THETA.  CALIBRATION PLANE 177GG CI 0.81 TIME ELAPSED 2157 MS.  DERANDOMIZATION ACHIEVED VIA TRANSPLANAR REGRESSION ANALYSIS ACCEPTABLE]</color>ft a note.\"\n\n\"It wasn't what she would have written.  Don't act like that crap convinced you.\"\n\n\"You look half dead and hold a piece of a portal generator taped to a slightly smoking circuit board.  You look less like somebody I should listen to and more like someone in need of help, Anne… is that thing supposed to blink like that?\"\n\n\"Shit, battery's nearly dead.  I need your help finding out why they killed her.  If you get your head out of your ass ask to borrow my headphones and I can figure out a way to talk again.\"") },
    })
    add_snippets("melchior_science_doc", {
        { id = "ruthenium_alloy", text = ccb.content.text("Results for a so called  \"predictive material science experiment\".  Numerous graphs detail the deformation testing of a complex ruthenium alloy.") },
    })
    add_snippets("<mutation_testing>", {
        { id = "mutation_testing_1", text = ccb.content.text("Prepare subject with 800 U mutagen\nApply 500 U primer compound\nObserve for 6 hours\nResults: Subject rapidly grew feathers across whole body, including hands, arms, armpits, back and neck.  Some grew in unexpected places, including a few around subject's eyes, but were safely removed by the subject\nLong term results: subject found themselves able to split their vision.") },
        { id = "mutation_testing_2", text = ccb.content.text("Prepare subject with 300 U mutagen\nApply 300 U primer compound\nObserve for 6 hours\nResults: No observable changes.  Subject asked for more food.\nLong term results: the size of subject's stomach was increased by 50%.") },
        { id = "mutation_testing_3", text = ccb.content.text("Prepare subject with 2000 U mutagen\nApply 500 U primer compound\nObserve for 6 hours\nResults: The subject felt a painful headache\nLong-term results: the subject developed a heavy form of psychosis, including heavy hallucinations, delirium, and schizophrenia.  The subject was neutralized during an attempt to pull a sidearm from a security guard's holster.") },
        { id = "mutation_testing_4", text = ccb.content.text("Prepare subject with 500 U mutagen\nApply 2500 U primer compound\nObserve for 6 hours\nResults: Subject died shortly after injection\nLong term results: N/A.") },
        { id = "mutation_testing_5", text = ccb.content.text("Prepare subject with 2500 U mutagen\nApply 500 U primer compound\nObserve for 6 hours\nResults: Subject died after long period of pain\nLong term results: N/A.") },
        { id = "mutation_testing_6", text = ccb.content.text("Prepare subject with 1500 U mutagen\nOmit primer compound\nObserve for 6 hours\nResults: Subject showed no visual changes whatsoever.  Subject reported a nausea and chest pain\nLong term results: No long-term changes.") },
        { id = "mutation_testing_7", text = ccb.content.text("Prepare subject with 1500 U primer compound\nOmit mutagen\nObserve for 6 hours\nResults: Subject reported notable increase in strength.  Physical test revealed increase in subject's physical strength for about 25%.  No other changes\nLong term results: No long-term changes.") },
    })
    add_snippets("<serum_testing_regen>", {
        { id = "serum_testing_regen_1", text = ccb.content.text("Inject subject with 10 ml of 48x-\"Locutus\" compound\nObserve for 6 hours\nNote: subject has left arm amputated and bald.\nResults: Subject suffered from heavy vomiting, physical weakness, sleepiness, and sudden spiked of pain.  Subject arm was regenerated, with no functional loss, which was confirmed in future tests.  Subject hair grow showed an exceptional rate, with approximately 1 cm in 6 hours.\nLong term results: approximately 24 hours after the injection the regeneration speed returned to normal rate.  In two weeks, most of negative effects had ceased.  Full body inspection revealed mostly positive changes, healing of previously damaged internal organs, notably liver, thyroid gland and spine.  Subject's cataract were not cured; investigation is ongoing.") },
    })
    add_snippets("<serum_testing_super_soldier>", {
        { id = "serum_testing_super_soldier_1", text = ccb.content.text("Inject subject with 10 ml of 29x-\"Noonien\" compound\nPhysical activity regimen: standard US Armed Forces Army Fitness Test\nResults: Subject, previously in the 60% percentile for AFT results, placed in the 99% percentile on three consecutive days of taking the test.  On the fourth day, subject complained of muscle soreness and was placed under observation and ordered to perform only light activity the following day.  On the fifth day, subject expressed eagerness to try again and once again scored in the 99% percentile.  However, a physical examination following the testing period revealed a sprained ankle; the subject repeatedly expressed a wish to continue trying and that there was no need for medical treatment.  Subject was placed on light activity for the remainder of the observation period.\nLong term effects: on the first day the subject did not eat at all.  Following a continued disinterest in eating they were placed on a standard diet on following days, modified to a high-calorie diet when they continually left meals unfinished.  Recipients of 29x-\"Noonien\" will require strict dietary instructions in order to obtain proper nutrition.  Seven days after initial application of 29x-\"Noonien\", subject complained of serious ankle pain and requested painkillers, which were provided.") },
    })
    add_snippets("<serum_testing_resilience>", {
        { id = "serum_testing_resilience_1", text = ccb.content.text("Inject subject with 10 ml of 16x-\"Armus\" compound\n") },
    })
    add_snippets("<serum_testing_learning>", {
        { id = "serum_testing_learning_1", text = ccb.content.text("Inject subject with 10 ml of 7x-\"Lore\" compound\nSubject was provided with a set of reference textbooks and the latest version of the ACT test (sans writing section) and instructed to complete it as quickly as possible while freely referencing the provided textbooks.  Despite having to occasionally reference the textbooks, subject completed each section in full before the allotted time expired (English in 27 minutes, 12 seconds; math in 40 minutes, 4 seconds; reading in 33 minutes, 56 seconds; and science in 32 minutes, 1 second).  The final score was 27, in the 88th percentile (admittedly, of high school students).\nDuring the testing period, researchers carefully observed the subject's behavior, particularly for any evidence of fidgeting or loss of concentration.  Fidgeting was observed within normal parameters (e.g. drumming fingers on table while thinking), but the subject did not lose concentration or cease working on the test for longer than ten seconds during any testing section.\nFollowing the ACT test administration, the subject was immediately given a series of logic puzzles to complete, and did so without taking a break or losing concentration.\nFollowing expiration of compound, subject reported to infirmary two hours after experiment ended, complaining of severe eye pain following a walk outside.  Further research necessary to counteract photosensitive effects.") },
    })
    add_snippets("<serum_testing_speed>", {
        { id = "serum_testing_speed_1", text = ccb.content.text("Inject subject with 10 ml of 51x-\"Landru\" compound\nSubject was first asked to run distances of 100m, 400m, and 1 km; times were compared to previously-set reference times taken the previous day.  While the subject measureably improved their performance, finishing an average of 7% faster, the difference was still within normative athletic performance for subject's age and sex.\nFollowing period of rest, subject was asked to perform a target-shooting demonstration using a standard-issue sidearm at 50m and completed it less than ten seconds.  Observers at the time stated the that the subject barely appeared to aim at all; playback of recorded video shows subject making extremely-rapid small adjustments to aim at a greatly-increased speed.\nFollowing demonstration, subject was leaving the room when they accidentally struck the table with their knee.  They collapsed on the ground, grabbing their knee, but a subsequent examination showed no serious or lasting injury.  Subject would only say that it, \"hurt like absolute hell\" and refused further treatment.\nOver the course of the observation period, subject ate approximately 25% more food than normal without an appreciable gain in body mass (measured at the beginning and end of the week-long period).  Recipients of 51x-\"Landru\" should be sure to follow proper dietary protocols.") },
    })
    add_snippets("<serum_testing_night_ops>", {
        { id = "serum_testing_night_ops_1", text = ccb.content.text("Inject subject with 10 ml of 09x-\"Anaximander\" compound\nSubject was provided with a standard glowstick and ordered to navigate a three-dimensional maze.  Subject found the exit in three minutes and ten seconds, compared to control who found the exit in ten minutes and forty-five seconds (lacking effective amnestics, we cannot test the subject both with and without Anaximander in the same maze).\nSubject was released into the forest nearby and given a ten minute headstart before a team of five trained search-and-rescue personnel were dispatched to locate them.  Subject remained undetected for the full fifteen minutes of the trial and was only found when they returned to base.  When asked how they had evaded the searchers, the subject was unable to answer.  Further testing indicated that the subject had completely lost their voice.\nSubject was asked to walk a mile through the woods to a predetermined point, reaching it in twenty-five minutes.  When asked to write down the reason for the slower time, the subject indicated that they had stopped to take frequent rest breaks due to fatigue.\nWhen the serum wore off after approximately nine hours, the subject reported great sensitivity to light, as well as that they had \"sweated like a pig in heat.\"  They underwent a full medical examination the next day, which showed no lasting ill effects.") },
    })
    add_snippets("lab_access_signage", {
        ccb.content.text("***LAB***\nAuthorized Personnel Only"),
        ccb.content.text("Restricted\nAccess\nArea"),
        ccb.content.text("Be Prepared to present ID"),
        ccb.content.text("No visitors beyond this point"),
    })
    add_snippets("lab_maintenance_signage", {
        ccb.content.text("Restricted\nAccess\nArea"),
        ccb.content.text("Be Prepared to present ID"),
        ccb.content.text("Keep hands free from machinery"),
        ccb.content.text("STOP\nFor Your\nSafety"),
        ccb.content.text("NOTICE\nSafety Glasses Required"),
        ccb.content.text("DANGER\nKeep Hands Clear\nWhen Equipment\nIs Running"),
    })
    add_snippets("lab_security_signage", {
        ccb.content.text("Restricted\nAccess\nArea"),
        ccb.content.text("Be Prepared to present ID"),
        ccb.content.text("Keep guns holstered or locked up"),
        ccb.content.text("Tasers Save Lives"),
        ccb.content.text("STOP\nWhere's your gun?"),
        ccb.content.text("NOTICE\nCheck in with your squad on the hour."),
    })
    add_snippets("lab_safety_snippet", {
        ccb.content.text("Keep Equipment Clean and Hygienic"),
        ccb.content.text("PPE Required"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("Do not look into laser with remaining eye"),
        ccb.content.text("There have been\n[4]\ndays without a life-threatening workplace accident"),
        ccb.content.text("Be Alert, Don't get Hurt!"),
        ccb.content.text("Safety First\nWork Safely"),
        ccb.content.text("<color_white_red>THINK!</color>\n<color_white_red>DON'T CONTAMINATE!</color>\n<color_white>Don't store food in sample refrigerators!</color>"),
        ccb.content.text("Report ALL Accidents"),
        ccb.content.text("Think!\nDo it the safe way.\nDo it the right way.\nDo it everyday."),
        ccb.content.text("3 causes of accidents are\nI didn't think\nI didn't see\nI didn't know"),
        ccb.content.text("Think Safety First!"),
        ccb.content.text("Not to be operated by fuckwits"),
        ccb.content.text("Stokey the Chemist says:\n'Only YOU can prevent lab fires.  Because you're the asshole who started the last three.'"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
    })
    add_snippets("lab_safety_alpha_snippet", {
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("PE150 is no longer to be administered to the following specimens <lt>scratched out text<gt>"),
        ccb.content.text("There have been\n[21]\ndays without a breach incident"),
        ccb.content.text("Do not name the rodents!"),
        ccb.content.text("PE050 is to be administered twice a day to the remaining subjects"),
        ccb.content.text("Safety First\nWork Safely"),
        ccb.content.text("Report ALL incidents of coworkers speaking to the subjects"),
        ccb.content.text("Computer lessons will continue for Mr Jingles, Abelard, and Ratty"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
        ccb.content.text("<color_yellow_red>Biohazard</color>"),
    })
    add_snippets("lab_volunteer_snippet", {
        ccb.content.text("<color_red>For Country</color>\n<color_white>    For</color>\n    <color_cyan>Mom</color>"),
        ccb.content.text("<color_white_red>Report any unusual or new symptoms</color>"),
        ccb.content.text("<color_white_red>Report any unusual or new manifestations</color>"),
        ccb.content.text("  Thank You\n    For\nYour Service"),
        ccb.content.text(" <color_white_cyan> Remember:\nYou're our\n best hope</color>"),
        ccb.content.text("<color_white>Go Boldly Into Your Future!</color>"),
        ccb.content.text("<color_white_green>Metamorphosis Checks at 6:00, 12:00, 18:00</color>"),
        ccb.content.text("<color_white>Bob palmed his midday dose.\nBob's in the infirmary now\nDon't be Bob: Take doses as advised.</color>"),
        ccb.content.text("<color_light_blue>Dream Journals\n   Save\n    Lives</color>"),
        ccb.content.text("<color_light_green>Who is your spirit animal?</color>"),
        ccb.content.text("<color_yellow>Embrace the Wonder\nEmbrace the Unknown</color>"),
        ccb.content.text("<color_red>Your best self is yearning to break free!</color>"),
        ccb.content.text("<color_white>Humans only have 5 senses</color>"),
        ccb.content.text("<color_yellow_red>Find your spirit animal guide!</color>\n      Group meditation\n      Wednesdays 13:00"),
        ccb.content.text("<color_white>  Do Not\n   Share\n<color_white_red>Medications</color>"),
    })
    add_snippets("lab_safety_maintenance_snippets", {
        ccb.content.text("There have been\n[4]\ndays without a life-threatening workplace accident"),
        ccb.content.text("Be Alert, Don't get Hurt!"),
        ccb.content.text("Safety First\nWork Safely"),
        ccb.content.text("Report ALL Accidents"),
        ccb.content.text("Think!\nDo it the safe way.\nDo it the right way.\nDo it everyday."),
        ccb.content.text("Think Safety First!"),
        ccb.content.text("<color_white_red>Always Keep ID visible</color>"),
    })
    add_snippets("<mi-go_harvest>", {
        ccb.content.text("As you starts to cut through the thick outer crust of the mi-go, you note that it's even tougher than you would have expected."),
        ccb.content.text("The smell emanating from the mi-go as you cut it open is pungent, like a chemical factory gone horribly wrong.  You're forced to take short breaks to recover from nausea."),
        ccb.content.text("You note that the ichorous blood of this creature is unlike any similar stuff you've ever encountered or even heard of.  It's not only the odd color - pink like pepto bismol - but also its texture.  Somehow it is both oily and sticky, and the viscosity seems to change as you work with it."),
        ccb.content.text("Nothing seems right with this creature.  The texture of the muscles is off.  Are these even muscles, or are they long stringy organs of some kind?"),
        ccb.content.text("You note that what pass for bones in this body have alien shapes and are joined up in ways unlike anything from Earth.  A few times you see intricate interlocking patterns that hold a strange beauty, though it's somewhat lessened by the incredibly terrible smell."),
        ccb.content.text("What should go for tendons in this creature aren't joined to the bones in any way you've seen before.  Instead of a single tendon connecting two end points, there are instead a range of smaller connections between slightly different locations.  On further study you wonder if these are indeed tendons, or perhaps some kind of nerve or signalling structure.  Later, you find similar things wrapped around what you think might be a sensory organ."),
        ccb.content.text_without_extraction("<mi-go_harvest>"),
        ccb.content.text_without_extraction("<mi-go_harvest_deeper>"),
        ccb.content.text("<mi-go_harvest>  <mi-go_harvest_deeper>"),
    })
    add_snippets("<mi-go_harvest_deeper>", {
        ccb.content.text("You cannot find a single heart in the mi-go.  Instead, there seem to be multiple copies of something that presumably acts as a heart spread out all over the body.  At least you think it acts as a heart, given how it is connected to what should be blood vessels."),
        ccb.content.text("Something that looks like it fills a role similar to blood vessels, assuming the pink ichor is in fact blood, form a central plexus that doesn't make much sense to you.  It's impossibly complex, a tiny road map of shockingly tough tubules in a pattern that almost looks like it spells a word in some unknowable language."),
        ccb.content.text("The creature contains a lot of tissue that probably are organs of one kind of another, but there is no guessing what function they are meant to perform."),
        ccb.content.text("You think you've found something like a lung: a lot of small orifices all over the body connecting short sections of tubing to organs of spongy tissue, so it might take in air (or water?) through one orifice, extract oxygen from the medium, and \"exhale\" it through the tubing at the other side of the organ.  Just as you feel a sense of understanding something at last, you realize that these organs aren't connected to the ichor system at all, and in fact seem to be drier and more leathery than the rest of the creature."),
        ccb.content.text("You think you have found the creature's voice box, but you cannot be sure, given its design which leaves you unable to figure out how it would actually work.  It reminds you a bit of an old-fashioned bellows, if a bellows were sky-blue, spongy, and smelled like rotten ammonia."),
        ccb.content.text("There are tough networks of fibers that could be nerves in this thing, but if so, you can't confirm that they lead to any centralized brain.  On the other hand, they could be structural, or muscular.  It's very hard to tell."),
        ccb.content.text("You thought you found its brain, at least until you found another one, and then yet another one, of a different size and shape.  Needless to say, the structure of these organs means nothing to you.  Also, the one in the head is one of the smaller ones."),
        ccb.content.text("It does not seem to have anything resembling eyes, at least not any lens-based design, unless the structure would be too tiny for you to see with the naked eye while everything is covered with blood."),
        ccb.content.text("The mi-go's antennae seem to be of different types, but you can't determine what the purpose of any of them is."),
    })
    add_snippets("<microscope_water_murky>", {
        ccb.content.text_without_extraction("<protozoa>"),
        ccb.content.text_without_extraction("<diatom>"),
        ccb.content.text_without_extraction("<algae>"),
        ccb.content.text_without_extraction("<rotifer>"),
        ccb.content.text_without_extraction("<cyanobacteria>"),
        ccb.content.text_without_extraction("<larvae>"),
        ccb.content.text_without_extraction("<crustacean>"),
    })
    add_snippets("<microscope_soil>", {
        ccb.content.text_without_extraction("<protozoa>"),
        ccb.content.text_without_extraction("<nematode>"),
        ccb.content.text_without_extraction("<mite>"),
        ccb.content.text_without_extraction("<fungi>"),
    })
    add_snippets("<rotifer>", {
        ccb.content.text("a barrel-shaped animal, with a pulsating organ at its end, fringed by spinning appendage.  Its jaws closing upon a drifting speck of algae, swallowing it whole."),
        ccb.content.text("a colony of barrel-shaped animals attached to some debris, from time to time one of them contracts and expands its body towards a passing cloud of small colorful shapes."),
    })
    add_snippets("<diatom>", {
        ccb.content.text("a golden spindle with a hard, transparent shell, floating silently."),
        ccb.content.text("a golden sphere with a hard, transparent shell, floating silently."),
        ccb.content.text("a golden cube with a hard, transparent shell, floating silently."),
    })
    add_snippets("<nematode>", {
        ccb.content.text("a thin white worm, aggressively wiggling in the center of your field of view."),
        ccb.content.text("a thin white worm with a pulsating red growth near one of its ends, laying motionless."),
    })
    add_snippets("<algae>", {
        ccb.content.text("a big green blob floating away, it's full of round shapes of different sizes."),
        ccb.content.text("some kind of green structure made of multiple compartments sticking together, each of them full of round shapes of different sizes."),
    })
    add_snippets("<mite>", {
        ccb.content.text("a small orange orb with four pairs of legs, clumsily traversing the small pieces of soil."),
        ccb.content.text("an eight legged animal with an orange hue, it's body pulsing with each awkward step."),
    })
    add_snippets("<crustacean>", {
        ccb.content.text("a dark blur among the detritus, which upon stopping turns out to be a small oval crustacean with appendages at its rear"),
        ccb.content.text("a dark blur among the detritus, which at one point begins to shake in place before splitting into two halves of a small oval crustacean.  You can see tiny tendrils beginning to extend from the split halves."),
    })
    add_snippets("<protozoa>", {
        ccb.content.text("a chunky translucent blob, with various lengths of limbs protruding outwards."),
        ccb.content.text("some kind of soft blob, its jelly-like form shifting with each stretch, it seems to be hunting smaller organisms."),
    })
    add_snippets("<larvae>", {
        ccb.content.text("a handful of small, translucent forms with six legs each, waddling through the water."),
        ccb.content.text("a handful of small, translucent forms with six legs each, waddling through the water.  One of them appears to have several glowing dots inside."),
    })
    add_snippets("<cyanobacteria>", {
        ccb.content.text("a big, straight, green shape, so long it seems to go on forever, there's some kind of repeating zigzag structure inside."),
        ccb.content.text("big, impossibly long green shapes bunched together, they seem to be gliding along each other."),
    })
    add_snippets("<fungi>", {
        ccb.content.text("a huge structure made out of small transparent strands."),
        ccb.content.text("a huge structure made out of small transparent strands, looking closer, it appears to be full of tiny, round, colorful shapes."),
    })
    add_snippets("missing_adult", {
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_1", text = ccb.content.text("MISSING\nHAVE YOU SEEN THIS PERSON?\n\n[Photograph: professional headshot of a middle-aged man wearing glasses and a formal white shirt.]\n\nFULL NAME: Theodore Dean Garrity\nDOB: January 23, 1979\nAGE: 43\nSEX: Male\nHEIGHT: 6'1\"\nWEIGHT: 171 lbs\nRACE: Caucasian\nHAIR: Brown\nEYES: Hazel\nLAST SEEN: April 15th, around 5PM, near Derry gas station\nIDENTIFYING MARKS: heart tattoo on left forearm above wrists\nWEARING: light blue windbreaker, gray jeans, 'I <3 MASSACHUSETTS' cap, leather boots\n\nIF YOU HAVE ANY INFORMATION ABOUT THEODORE'S WHEREABOUTS, CONTACT LOCAL LAW ENFORCEMENT OR CALL (617)555-7979.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_2", text = ccb.content.text("NORWOOD POLICE DEPARTMENT\nMISSING PERSON\n\nMARK WALLACE\n\n[Photograph: two muscular adult men posing for a selfie in a fitness gym.  The one on the right is blurred out.]\n\nMISSING FROM: Norwood MA\nDATE MISSING: April 23\nAGE: 33\nHEIGHT: 6'0\"\nWEIGHT: 196 Lbs\nHAIR: brown ponytail with goatee\n\nMark was last seen on April 23 at 7:23 PM., leaving BWZ Fitness Center on Allen Road.  He was seen wearing a gray polo shirt, khaki pants and white running shoes carrying a blue duffel bag.  His 2005 Opel Agila was found abandoned in a nearby parking lot.  Mr. Wallace does not have a history of going missing and his family is concerned about his well-being.\n\nCAN YOU HELP?\nPLEASE CALL NORWOOD POLICE DEPARTMENT\n781-555-2394\n\nCallers may remain anonymous and information will be treated confidentially.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_3", text = ccb.content.text("WORCESTER COUNTY SHERIFF'S DEPARTMENT\nSPECIAL BULLETIN\nMISSING PERSON\nCRITICAL MISSING\n\nWILLIAMS, SAMUEL ERIC\n\n[Photograph: an overweight adult man with an unkept beard wearing a gray shirt.  He looks slightly unwell.]\n\nMale, Hispanic, 32 years old\n5'7\", 330 lbs, green eyes, receding brown hair, full beard\n\nPOSSIBLY SUICIDAL\n\nDetectives from Worcester County Sheriff's Department are seeking assistance in locating the above missing person.\n\nMissing person, Eric Williams, was last seen on CCTV leaving his apartment on 1529 Lynn Street, Holden at 7 A.M.  Williams is possibly suicidal.  His family members are very concerned.\n\nAny information, please contact the Sheriff's Homicide Bureau, Missing Persons Detail.\n(617)555-4882") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_4", text = ccb.content.text("MISSING\nCan you help?\n\nClarence Richards\n\n[Photograph: a middle-aged man in orange fishing overalls holding a large bass with both hands.]\n\nDate of Birth: April 21, 1978\nAge: 44 years old\nSex: male\nRace: black\nEyes: brown\nHair: short, black\nHeight: 5'8\"\nWeight: 166 lbs\nWearing: black long sleeve shirt, winter camo pants, red bucket hat, white running shoes\nIdentifying Characteristics: scar on forehead\n\nLAST SEEN:\nMissing person, Clarence Richards, was last seen on May 7 around 12 am on Leverton Road, Springfield.  Mr. Richards was last seen driving a gray 2017 Honda Civic with a Massachusetts License Plate number of 218 B31.\n\nIF YOU HAVE ANY INFORMATION ABOUT CLARENCE PLEASE CONTACT:\n781-555-0799") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_5", text = ccb.content.text("AT-RISK MISSING PERSON\n\n[Photograph: a wise-looking old man with receding gray hair and a long white beard.]\n\nDAVIS, JOHN CHRISTOPHER\n\nMale, White, 67 years old\n5'11\", 155 lbs, blue eyes, bald, full white beard\n\nMISSING PERSON SUFFERS FROM DIABETES AND HIGH BLOOD PRESSURE\n\nMissing person, John Christopher Davis, a resident of Charlestown, MA, was last seen on February 27, at 3:30 p.m. leaving a grocery store on 3678 Rockford Road.  He was wearing a black winter coat, brown jeans, sunglasses and holding two plastic bags.  Mr. Davis' family is concerned for his well-being.\n\nIF YOU HAVE ANY INFORMATION OR HAVE SEEN MR. DAVIS\nPLEASE CONTACT 978-555-5874 IMMEDIATELY\n\nHELP US PLEASE") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_6", text = ccb.content.text("MISSING/RUNAWAY PERSON\n\nIF YOU HAVE ANY INFORMATION ON JONAH BROWN'S WHEREABOUTS PLEASE CALL ESSEX COUNTY SHERIFF'S DEPARTMENT AT 978-555-6174 OR BY DIALING 911.\n\n[Photograph: a college athlete posing with a basketball for a professional photo.]\n\nJONAH BROWN\n\nMissing From: 2337 Huntz Lane, Lynn, MA\nDate Missing: March 7\nAge: 20\nSex: Male\nHeight: 6'3\"\nEyes: Brown\nHair: Black, Short\nRace: African-American\n\nLast Seen Wearing:\n ● orange & gray puffer coat\n ● red long beanie\n ● black jeans\n ● white running shoes\n ● silver necklace\n\nFor additional information, please see www.where-is-jonah.org.\n\nDON'T HESITATE\nANYONE HAVING INFORMATION SHOULD CONTACT 911 or 1-800-TIPS") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "male_7", text = ccb.content.text("SPECIAL BULLETIN\nMISSING PERSON SUSPICIOUS CIRCUMSTANCES\nCALL: FRAMINGHAM POLICE DEPT. AT (508)555-4957\n\nLee M. Younce\n\n[Photograph: employee identification photo of a stern-looking man in his early fifties wearing a formal office shirt.]\nHave you seen me?\n\nMale, Asian, 50 years old\n5'7\", 150-155 lbs, hazel eyes, black hair (buzzcut), goatee\n\nMISSING PERSON SUFFERS FROM SCHIZOPHRENIA AND HAS NOT BEEN TAKING HIS PRESCRIPTION MEDICATION\n\nMr. Younce was last seen leaving his residence on 760 Christie Way, Groton, on April 14, at approximately 7 am.  He was wearing a formal gray shirt, black jeans, dress shoes and was seen carrying a blue briefcase.  His 2018 Chevrolet Bolt was discovered in Groton Town Forest with his wallet and cellphone inside.  Mr. Younce is believed to be in the Hickory Hills Lake area.\n\nFOR CURRENT INFORMATION & HOW TO HELP\n\nCALL FRAMINGHAM POLICE DEPT. AT (508)555-4957") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_1", text = ccb.content.text("Bring her home.  Your help is needed.\n\nMISSING PERSON\n$50,000 REWARD\n\n[Photograph: a middle-aged woman with shoulder-length black hair in a cropped group photo.]\n\nA $50,000 reward is being offered for anyone willing to come forward with new information that leads to finding Shayla Kaplan.\n\nOn March 12 Shayla Kaplan was last seen leaving her residence on 445 Huntz Lane, Franklin, MA.  She has not been heard from since.\n\nShe was 43 years old at the time of her disappearance.  She was described as a Native American female with shoulder-length black hair and brown eyes.  She was 5'5\" tall and weighed 153 lbs.\n\nIf you have any information about what may have happened to her, please contact the number below.\n  > Call: (508)555-5918\n  > Or text information to: (508)555-1711") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_2", text = ccb.content.text("Bedford Police Department\n2 Mudge Way\nBedford, MA 01730\nPHONE: 781-555-2788\n\n[Photograph: police mugshot of a distraught young woman with long blonde hair.]\n\nBedford Police Department Missing Persons Unit Investigators are asking for the public's help locating Sophia Breece.  She lives on 4307 Lyon Avenue, Worcester, and was last seen on April 30 at approximately 6 p.m.\n\nMrs. Breece is a female Caucasian 30 years old, 5'3\" tall, 100-105 pounds, blonde curled hair, with blue eyes.\n\nMP has a history of substance abuse.  Her loved ones are very worried and asking for your help locating her.\n\nAnyone with information is asked to call Bedford Police Department Missing Persons Unit at 781-555-2788") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_3", text = ccb.content.text("MISSING\n\n[Photograph: a female hiker with a large backpack and trekking sticks hiking in the mountains.]\n\nVivian Sanchez\nMissing since March 17th\n\nSex: Female\nRace: Hispanic\nAge at missing: 28\nMissing from: Foxborough, MA\nHeight: 5'7\"\nWeight: 125-130 lbs\nEyes: Green\nHair: Brown\n\nMissing person (MP), Vivian Sanchez, day hiked on the Simons Trail from Simons Outhouse to Simons Springwater on Saturday, March 17th.  She was last seen on trail cam on Surry Trail, west of Simons Clearwater at 11:47 am, taking a shortcut to Simons Outhouse.  She was last seen wearing leather hiking boots, pink leg warmers, blue nylon shorts, a reflective windbreaker and a multicolored knit hat with a fuzzy ball on top.\n\nIf you have seen this missing person, please contact the law enforcement agency listed below:\nFoxborough Police Department - 781-555-7514") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_4", text = ccb.content.text("CITY OF\nBOSTON\nPOLICE DEPARTMENT\n\nMissing/Runaway Person\n\nThe Boston Police Department's Special Victims Unit is seeking information on the location of Cassandra Rose.\n\n[Photograph: a middle-aged woman in heavy makeup posing for a selfie inside a truck.]\n\nCassandra Rose\n43-year-old White Female; 5'9\"; 138 lbs.\nLong Black Hair; Tattoos on neck, right forearm and upper back\n\nCassandra Rose was last seen on 4/6, wearing a camouflage hoodie and gray sweatpants, near Eternal Harvest Baptist Church.  There is concern for Cassandra's welfare.\n\nAnyone with information is asked to call the Boston Police Department Special Victims Unit at (508) 555-4200.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_5", text = ccb.content.text("Missing Person - Pittsfield, MA\n\n[Photograph: a young woman with long dyed hair taking a selfie with a branded styrofoam coffee cup.]\n\nNAME: Kelly Cline\nRACE: White/Asian\nAge: 23 (at the time of disappearance)\nHeight: 5'7\"\nWeight: 130-135 lbs\nHair color: blue (natural brown)\nEye color: brown\nIdentifying marks: beauty mark on chin\n\nMP was last contacted via cell phone on March 17 and was never seen or heard from again.  She was due to fly out of Boston Logan International Airport on March 18 but did not make her flight.\n\nIF YOU HAVE ANY INFORMATION, PLEASE CONTACT PITTSFIELD POLICE DEPARTMENT 781-555-9059") },
        { id = "female_6", text = ccb.content.text("SPECIAL BULLETIN\nMISSING PERSON\nAT-RISK POTENTIALLY DANGEROUS\n\n[Photograph: blurry CCTV snapshot of a woman in a hospital gown.]\n\nNAME: Aubrey D. Williams\nAGE: 33\nRACE: White\nSEX: Female\nHAIR COLOR: Brown\nEYE COLOR: Green\nHEIGHT: 5'11\"\nWEIGHT: 185 pounds\n\nAubrey D. Williams was last seen on May 14 at about 1950 hours.  The missing person was on psychiatric hold when she walked out of Saint Vincent Hospital, 3927 Hilltop Street, Springfield.  She was wearing a blue hospital gown and handcuffs.\n\nIF YOU SEE THIS PERSON OR THINK YOU HAVE SEEN HER PLEASE CALL 911 IMMEDIATELY\nVisit www.cdc.gov/cdda-advisory for more information.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_7", text = ccb.content.text("AT RISK MISSING PERSON\n\n[Photograph: an elderly woman with short curly hair wearing a pearl necklace and a floral dress.]\nBetty Rue Webber, 74\n\nMrs. Webber is a female Caucasian 74-year-old, 5'1\" tall, 160 pounds, short gray curly hair, wears reading glasses, last seen wearing a purple waistcoat, blue jeans and black crocs.\n\nThe family reports Mrs. Webber has dementia.  The missing person left her residence on 2354 Kennedy Court, Mansfield, MA, at approximately 11 to 13 am.  Her loved ones are very worried and asking for your help locating her.\n\nANY INFORMATION PLEASE CONTACT LOCAL LAW ENFORCEMENT OR CALL 774-555-3710") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "female_8", text = ccb.content.text("This poster seems to be several years old.  Even heavily faded, there's still some prominent details left.\n\nCITY OF\nBOSTON\nPOLICE DEPARTMENT\n\nMISSING\n\nThe Boston Police Department's Missing Persons Unit is seeking information on the location of Amy Takatoshi.\n\n[Photograph: A stern looking woman in a lab coat can be seen sitting for a professional photo.]\n\nAmy Takatoshi\n51-year-old Asian Female; 5'5\"; 126 lbs.\nShort Black Hair; No tattoos, beauty mark on right cheek\n\nAmy Takatoshi was last seen on 7/12, wearing a pencil skirt, white button down shirt, tie, and pumps, leaving the Massachusetts Institute of Technology building around at 7 AM.\n\nIf you have any information, please call the Missing Persons Unit at (202) 555-0114.") },
    })
    add_snippets("missing_child", {
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_1", text = ccb.content.text("MISSING BOY\n\n[Photograph: a toddler wearing sunglasses and a bucket cap harnessed in a booster car seat.]\n\nHave you seen me?\n\nLucas Beery\n4 years old\nHazel eyes, curly brown hair\n\nMissing from Tenmile Beach, Hinkle Lake, Massachusetts\nLast seen building a sandcastle near his family at 2 pm on 3rd May.\nLucas was wearing the same sunglasses as the photo above and blue swimming shorts.\n\nANYONE WITH INFORMATION ABOUT THIS MISSING CHILD SHOULD CALL 617-555-7017\n\n#FindingLucas") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_2", text = ccb.content.text("MISSING\nCan You Help?\n\n[Photograph: Picture Day photo of an adolescent male.]\n\nJacob Hutchinson\n\nJacob Hutchinson, 17, left Marlborough High School located at 4116 Romano Street, Marlborough, at about 4 pm, 19 March.  He was later seen on Reservoir Street at about 4:30 pm.  Jacob is known to frequent the Ft. Meadow Lake Area.\n\nJacob Hutchinson is a Caucasian male, approximately 6 feet 2 inches tall and weighs about 175 lbs.  He has short brown hair, brown eyes, pierced left ear.\n\nJacob was last seen wearing dark gray camo pants, a white hoodie, a green baseball cap and black leather shoes.\n\nAnyone Having Information Are Required To Call\n781-555-2294") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_3", text = ccb.content.text("MISSING CHILD\nHELP BRING ME HOME\n\n[Photograph: a child in pajamas holding an oversize firefighter helmet over his head.]\n\nMichael M. Vanwyk\n\nMissing Since January 21st.  Last seen at 7 a.m., at 2340 Pearlman Avenue, Boston.\n\nDESCRIPTION\n\nMale, White, 8 y/o.\nHeight 50 inches ; Weight: 56 lbs.\nLight Brown Hair, Brown Eyes\nWearing Red & Blue Striped Puffercoat, Red Knit Beanie, Brown Insulated Pants, Blue Schoolbag\nCarrying: Paper Lunchbag\n\nANYONE HAVING INFORMATION SHOULD CONTACT:\nBoston Police Department Special Victims Unit - 508-555-4200") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_4", text = ccb.content.text("HAVE YOU SEEN MY SON?\n\n[Photograph: a prepubescent boy with short brown hair wearing glasses.]\n\nTyler Gibson\n\nAge:\n 13\nMissing Since:\n 16 April\nLast Seen:\n Townsend, Massachusetts\n\nTyler Gibson is 5'3\", 113 pounds, has short brown hair, hazel eyes and wears blue-rimmed eyeglasses.  He was last seen wearing a green hoodie with a text reading 'Anxiety is my super power', black jeans, glasses, and red running shoes.\n\nIf you see Gibson please call Middlesex County Sheriff's Department at 978-555-6376") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_5", text = ccb.content.text("AMBER ALERT\n\nJayden Perry Norton\n\n[Photograph: a child in a baby blue short sleeve onesie playing with a toy car.]\n\nHAVE YOU SEEN THIS BOY?\n\nSex: Male ; Age: 6\nHair: Brown; Eyes: Brown\nHeight: 3'7\" ; Weight: 40 pounds\n\nIT IS BELIEVED HE WAS ABDUCTED BY A CAUCASIAN MALE FROM HIS SOUTH BOSTON HOME ON THE NIGHT OF 3 MAY.\n\n[Illustration: poorly drawn police sketch of a man in a black hoodie.]\nUNIDENTIFIED SUSPECT\n\nThe abductor drives a black sedan with a Canadian license plate.\nAuthorities say the abductor may have been headed to Canada or Maine.\n\nIF YOU HAVE ANY INFORMATION THAT CAN HELP THE INVESTIGATION, PLEASE CONTACT LOCAL LAW ENFORCEMENT IMMEDIATELY OR CALL TIPS TO 508-555-6311") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boy_6", text = ccb.content.text("FIND DANIEL\n\n[Photograph: a teenaged boy in a flannel shirt sitting on a couch.]\nDaniel Dunn\n\n13 years old, white, 5'3\", blond, blue eyes.  Daniel left home at 2:00 pm telling his mother he was going to visit a friend's house on Union Street.  Daniel lives on Poplar Drive.  His family reported him missing at 8:00 pm.\nDavid was wearing a red flannel shirt, light brown jeans and green sneakers.  David is left-handed and misses an upper incisor.\n\nLAST SEEN: April 18\nBurlington, Massachusetts\n\nIf you have seen this boy or know his whereabouts, please contact us.\nAny information whatsoever, please call Brockton Police Department on this number: (508) 555-7848\n\nTHANK YOU") },
        { id = "girl_1", text = ccb.content.text("HELP US FIND LELA!\nIF YOU'VE SEEN HER PLEASE CALL 911\n\n[Photograph: a teenaged girl in a knitted hoodie taking a selfie with a flower.]\n\nPLEASE SPREAD THE WORD: \"Find Lela Otten\" on Facebook!\n\nLela Otten is 15 and went missing on 16 March at around 16:30.  She was last seen at the park on Lincoln Street, Easton.  She was wearing a dark green shirt with striped jeans.  Lela suffers from epilepsy and we are very worried about her.  Please come home soon, Lela.  We all miss you and want you home safe.\n\nMAKE A DIFFERENCE TO FAMILIES THAT NEED YOUR HELP - VISIT\nwww.together-again.org") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "girl_2", text = ccb.content.text("SEARCH FOR SOPHIE\nPLEASE HELP OUR DAUGHTER FIND HER WAY HOME\n\n[Photograph: a child with a curly ponytail wearing a yellow sundress, smiling at the camera.]\n\nSophie Grace Knapp is African-American, 9 years old, 4'4\" tall, 60 pounds with curly black hair and brown eyes.\nSophie was last seen at Adele Addison Elementary School located at 2666 Burke Street, Springfield at approximately 4 p.m. on April 20.\nSophie was last seen wearing a purple sweater, a dark blue knee-length skirt and a 'My Little Pony' backpack.\n\nIF YOU HAVE ANY INFORMATION ON SOPHIE'S WHEREABOUTS,\nPLEASE CALL 911 OR WALTHAM POLICE DEPARTMENT AT (508) 555-7028.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "girl_3", text = ccb.content.text("AMBER ALERT\n\nChild Find Case #01943\n\n[Photograph: a child with curly ginger hair celebrating her sixth birthday.]\n\nOlivia Clymer\n\nAge At Missing: 6\nHair: Ginger, Curly, Neck-Length\nEyes: Green\n\nOlivia was last seen playing in her backyard on 176 Farland Street under parental supervision.  When her mother was momentarily distracted, Olivia disappeared.  A police search is currently being conducted to find Olivia.  She was wearing a dark blue sweater, an ankle-length floral skirt, red cotton gloves and a knitted wool cap on the day of her disappearance.  Olivia has burn marks on her left arm.\n\nLast Seen: 1:30 pm, October 22\nConcord, MA\n\nIf you have any information regarding Olivia, please call\nConcord Police Department: 617-555-7622\n\nPLEASE HELP US") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "girl_4", text = ccb.content.text("BOLTON POLICE DEPARTMENT\nSPECIAL VICTIMS BUREAU\n\n***PUBLIC INFORMATION***\n\nMISSING PERSON\n***JUVENILE***\n\n[Photograph: a teenage girl wearing glasses and a silver necklace holding a plastic red cup.]\n\nANNA LEE\nAsian, Female\nDOB: July 28, 2005 (16 years old)\n5'4\" 107 lbs\nEYES: Hazel\nHAIR: Light Brown\nLAST SEEN WEARING:\n - black hoodie with a teddy bear insignia on the back\n - blue skinny jeans\n - beaded armbands on both hands\n - leather sandals\n\nMISSING FROM: Needham, MA\nLAST SEEN: March 7\n\nMissing person was allegedly last seen in the company of an adult male outside the corner store on Kinney Street.  The man was described as 5'7\", Hispanic, approximately 40 years old wearing a gray hoodie and black pants.\nAnyone with information about this missing person should contact Detective Barlow or any detective of the Bolton Police Department, Special Victims Bureau at 978-555-0388.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "girl_5", text = ccb.content.text("MISSING TEEN\n\n[Photograph: three teenaged girls in winter attire sitting on a bench in a park.  Two of them are blurred out.]\nEvelyn Phelps, aged 17\nMissing from Walpole, MA\nWent missing on 23 February\n\nLong black hair, green eyes, 5'6\", scars on right wrist\n\nEvelyn, we can safely work this out.  We can listen, talk you through what help you need, and help you be safe.  Please call Child Find at 1-800-I AM-LOST, or the National Runaway Safeline at 1-800-RUNAWAY\n\nIt's free, 24h and confidential\n\nIf you have any information about Evelyn's whereabouts, please call 911 or Walpole PD at (774) 555-5419") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "girl_6", text = ccb.content.text("MISSING\n\nNevaeh Alexandra Breedlove\n\n[Photograph: an adolescent girl with blonde hair attempting to smile for a Picture Day photo.]\n\nAge At Missing: 14\nHair Color: Blonde\nEye Color: Blue\nHeight: 5'2\"\nWeight: 100-105 lbs\n\nAlexandra was last seen leaving a party on Kennedy Court, Falmouth at approximately 11 PM, April 5th.  She was later seen walking to a bus stop at Kovar Street and taking the A-21 Bus.  It is unclear what happened to her after that.\nAlexandra was last seen wearing a denim jacket, dark gray pants, and red sneakers.\n\nPlease SHARE so we can find her.  1 share makes a difference.\n\nIF YOU KNOW WHERE NEVAEH IS OR HAVE ANY INFORMATION THAT CAN HELP THE INVESTIGATION, PLEASE CONTACT 978-555-7686") },
    })
    add_snippets("missing_dog", {
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "beagle", text = ccb.content.text("HAVE YOU SEEN MY DOG?\n\n[Photograph: an adorable beagle smiling at the camera, wagging its tail.]\n\nWINSTON\n4 YEARS OLD\nMALE\nLOST SINCE APRIL 2\nLAST SEEN IN MADISONVILLE, NEAR DOG PARK\nWEARS RED & BLUE COLLAR WITH NAME TAG\n\nCALL (857)555-9645") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "border_collie", text = ccb.content.text("MISSING!!!\n\nBrodie the Border Collie\n\n - Female, black & white coat color\n - 2.5 years old\n - Last seen in Greenfield, near Maple Ave.\n - Lost since Feb. 21\n\nCALL (413)555-291\n\n[Photograph: a border collie with light blue eyes lying on the grass, chewing on a rubber chicken.]\n\nA handsome reward is promised!") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "boxer_mastiff", text = ccb.content.text("LOST DOG\n\n[Photograph: a selfie of a boxer mastiff and its owner.  The dog has a goofy grin.]\n\nNAME: BOOMER THE BOXER\nSEX: MALE, NEUTERED\nBREED: BOXER MASTIFF MIX\nCOLOR: BROWN BODY, WHITE STOMACH, BLACK SNOUT\nPERSONALITY: LOVES OTHER DOGS, AFRAID OF LOUD NOISES, KNOWS SIT, STAY, PLAY, ETC.\n\nLast seen on Dalton Avenue near Brown Street in Pittsfield, wearing a yellow reflective collar on Oct 11.\n\nIF YOU SAW HIM, PLEASE DON'T HESITATE TO CALL 617-555-1745.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "bulldog", text = ccb.content.text("LOST PET:\nBruno the Bulldog\n\n[Photograph: an English bulldog in spiked collars and a camo vest.]\n\nDO NOT APPROACH OR TRY TO CAPTURE, BRUNO CAN BE AGGRESSIVE TO STRANGERS AND UNFAMILIAR DOGS\n\nIF YOU SEE HIM, CALL 413-555-8476 AT ANY TIME\nLAST SEEN IN NELSON ST, WARREN ON MAY 4\n\n$$$ SUBSTANTIAL REWARD $$$") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "cattle dog", text = ccb.content.text("!MISSING DOG!\nMale, 5 years old, fine and dense blue mottled fur, stands 19 inches, sharp ears.\nAnswers to the name \"Caesar\".\nHe is an Australian Cattle Dog.\nHe's NOT FRIENDLY and is irate at times.  But he's a good boy.  We miss him dearly.\n\nLast seen on Liberty Street, Canton.  Missing since May 13.\nIf found please contact 978-555-6865.\n\n$100 REWARD IF FOUND!") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "chihuahua", text = ccb.content.text("LOST DOG\nHAVE YOU SEEN ME?\n\n[Photograph: a tired-looking Chihuahua lying on a dog bed made for larger breeds.]\n\n <3 Female 11 y/o Chihuahua mix with long legs.\n <3 Wears a pink collar with rhinestone letters reading \"TAMMY\".\n <3 Very shy around strangers and other dogs.\n <3 Last seen on Franklin Street (near PizzaLand) in Carthage on May 2.\n\nANY HELP IS APPRECIATED\n\n978-555-6010 or 978-555-0497") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "dachshund", text = ccb.content.text("LOST DACHSHUND: DANNY\n\n[Photograph: a brown, long-haired dachshund with very fluffy ears.]\n\nSHY!  Do not chase!\n\nCall or text 413-555-9095 or visit danny-doggo.com if you have any information.\nLast seen: April 29th, near Playtime Dogpark, wearing a red collar with a bone-shaped dog tag.\n\n$200 REWARD") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "german_shepherd", text = ccb.content.text("LOST POLICE DOG\nBISCUIT\n\n[Photograph: a German Shepherd posing for an official K-9 badge photo in uniform, behind it is the American flag.]\n\nDo not attempt to pet or capture him, he has PTSD and may be agitated!\n\nGerman Shepherd\nLast seen in the park next to Littleton Church on 9th April\n\nIf you've seen him or know where he is please phone me\n774-555-7217") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "great_pyrenese", text = ccb.content.text("MISSING DOG\nA CRY FOR HELP FOR OUR FURRY FRIEND.\n\nMARSHMALLOW\n\n[Photograph: a large-sized Great Pyrenees with a beautiful, thick white coat.  It looks like a polar bear at a glance.]\n\nBREED: Pyrenean Mountain Dog\nFUR: white without patches, thick double coat\nAGE: 6 years old\nCOLLAR: bright yellow\n\nMarshmallow has been missing since 17 April and was last seen in Century Park in Weston.\n\nPLEASE CONTACT AT:\n339-555-6206 or 339-555-7877") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "labrador", text = ccb.content.text("HELP US FIND OUR MISSING DOG\n<3 MR. RUFFLES <3\n\n[Photograph: a white Labrador retriever holding a tennis ball in its paws, smiling at the camera.]\n\nBREED: Labrador Retriever\nAGE: 4 Years old\nCOLOR: White\nWEIGHT: 43 Lbs.\nHEIGHT: 25 Inches\nMANNERISMS: Friendly, loves playing fetch, will come when called\n\nAny information you could provide would be helpful!\nWe love Mr. Ruffles so much and miss him dearly!\n\nCALL OR TEXT: 781-555-3980") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "pit_bull", text = ccb.content.text("LOST PET ALERT\nHELP US FIND PRINCESS!\nREWARD: $150\n\n[Photograph: a short-coated white pitbull wearing an American flag bandana.]\n\nDESCRIPTION:\nNAME: Princess — SEX: Female — AGE: 6\nBREED: American Pit Bull Terrier\nPERSONALITY: Loves chewing toys and kids — KNOWS: Sit, stay, roll\n\nIF YOU SEE HIM, PLEASE CALL 508-555-7266\nLast seen near Doyle Park wearing his US flag bandana.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "rottweiler", text = ccb.content.text("[Photograph: close-up of a cute Rottweiler puppy.]\n\nI'M LOST!\n\nMy name is Toto, I'm a 0.5 y/o male rottweiler, and I was last seen in Milford near the public pond wearing a red & white collar.  Please help me return home, my owners miss me very much!\n\nIF YOU HAVE FOUND THIS DOG OR THINK YOU HAVE SEEN IT, PLEASE CONTACT US: 617-555-7788") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "samoyed", text = ccb.content.text("MISSING!\n\n[Photograph: an adorable Samoyed puppy with a carefully groomed coif.  It wears a pink tie to avoid being mistaken for a fluffy puffball.]\n\nPLEASE HELP ME FIND MY DOG!\n\nIF YOU SEE HER, CALL 781-555-0045\n\n ● My dog's name is Luna.\n ● She's a 1 y/o female Samoyed breed.\n ● She wears a pink tie and a pink collar with \"Luna\" written on it.\n\nMissing from Connor Street, Gardner, MA.\nPlease call with any sightings.  She is very loved and very missed!") },
        { id = "Laika", text = ccb.content.text("HELP LAIKA COME HOME!\n\n[Illustration: a mixed-breed dog wearing a fishbowl helmet, floating in space.]\n\nLast seen on 3 November 1957 orbiting Earth in a spaceship.  If found, please return to Baikonur Cosmodrome, Kazakhstan.") },
    })
    add_snippets("missing_cat", {
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "shorthair", text = ccb.content.text("MISSING\nPLEASE CHECK PICTURE/SHEDS/GARAGES\n\n[Photograph: a black-and-white shorthair cat sleeping in a sunbeam.]\n\nSchmeeda is a black female short-haired cat with a large white spot on her back.  She wears a deep blue collar with a small bell attached to it.  She went missing on 19th March at around midnight.  She is microchipped.\n\n$500 REWARD OFFERED\n\nIF YOU HAVE ANY INFORMATION:\nCALL 857-555-3146") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "longhair", text = ccb.content.text("LOST PET!\nPlease help me find my cat!\n\n[Photograph: a ginger longhair cat rolled over on his back, playing with dangling feathers.]\n\n ● His name is Charlie\n ● He has greenish-yellow eyes\n ● Ginger in color, long-haired\n ● Likes playing, especially with laser pointers\n ● Last seen on Flint Street, Charlton\n\nIf sighted, please call Martha at:\n978-555-5467") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "maine_coon", text = ccb.content.text("LOST CAT\n\n - ADULT BLACK & BROWN MALE MAINE COON CAT\n - WHITE ON NECK AND MUZZLE\n - WEARS REFLECTIVE GREEN COLLAR\n\n[Photograph: a large cat with a dense coat of fur sleeping in a plastic lawn chair.  He looks uncomfortable.]\n\nLoki from Shutesbury, MA.\n\nTAKE A PIC IF YOU CAN + PLEASE DON'T CHASE\n617-555-9958") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "siamese", text = ccb.content.text("MISSING CAT ALERT\n\n781-555-2647\n\n[Photograph: a slender white cat with a grayish face peeking out a small cardboard box.]\n\nThis adorable Siamese cat is called COCOA.\nHe is new to the area and escaped out of the door.  He is microchipped and has a name tag on his collar.  He is very nervous around strangers and may flee if he thinks you are going to catch him.\n\nIf you see him or think you have seen a purrson like him, please call me ASAP.  We love him and miss him dearly.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "persian", text = ccb.content.text("!! HELP ME !!\nMy name is Pippa and I am lost!\n\n[Photograph: a long-haired cat with a round face and short muzzle sitting on a floral carpet.]\n\nI'm getting on with age, so I don't remember how to get home.  I am a (traditional) Persian longhair with silky white fur and brownish eyes.  I was wearing a red collar with my name tag on it.\n\nPLEASE CALL (413)555-1688 IF YOU SEE ME\n(AND TAKE A PICTURE IF YOU CAN)") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "bengal", text = ccb.content.text("MISSING CAT\n\n[Photograph: a shorthair cat with rosette markings training its claws on a scratching post.]\n\nCheddar is a male 3.5 y/o brown Bengal cat who went missing on April 8.  She was last seen wearing a striped collar.\n\nIF YOU SEE HIM, CONTACT US IMMEDIATELY: 978-555-3760\n\nYOU CAN HELP!\nPlease photograph this poster and share it on social media.") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "devon_rex", text = ccb.content.text("DEXTER IS LOST!\nAGAIN!!!  He was scared off by the neighbor's dogs on 6th May & doesn't know how to get home…\n…he's not very clever at finding his way back!\nHe's a 3 y/o male Devon Rex cat with soft gray fur and big blue eyes.\nHe's chipped and should be wearing a yellow collar with a tag that has his name & my phone number on it.\n\n[Photograph: a short-haired gray cat sitting next to four similar-looking felines.  Dexter is circled in and has a bright red arrow pointing at him.]\n\nIF YOU SEE MY DEXTER, PLEASE DIAL 978-555-8152!\n\n!!!REWARD OFFERED!!!") },
        { id = "sphynx", text = ccb.content.text("ATTENTION\nMISSING CAT\n\n[Photograph: a hairless, wrinkled cat with lemon-shaped eyes wearing a striped T-shirt.]\n\nRAMSES went missing from the car park at Companion Care Vets in Oakland on 30th March.\nHe is a Canadian Sphynx with a gray spot covering its stomach.\nShe is wearing a striped T-shirt and a pink collar.\n\nIf found, please contact me at: ifoundramsesthecat@gmail.com") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "tabby", text = ccb.content.text("HAVE YOU SEEN MARBLES?\n\n[Photograph: a gray cat with gently curving stripes covering its body.  It stares at the camera as if it's hypnotized by it.]\n\nMARBLES IS VERY FRIENDLY AND ENERGETIC.  MISSING SINCE THE EVENING OF MARCH 21.  IF SPOTTED OR FOUND, PLEASE CALL ME AT 774-555-9361.\n\nTHANK YOU!!!") },
        -- TRANSLATORS: Please replace the fictitious phone number with one of your local equivalent when translating
        { id = "calico", text = ccb.content.text("PLEASE PLEASE HELP ME!\n\n[Photograph: a longhaired tri-color cat with heterochromia lying on top of a cat tree.]\n\nMy name is Buttons and I'm a calico cat with large orange and black patches.  My left eye is blue and the other is green.  I went missing on the evening of April 15th and I haven't been seen since.  I love people and will come if called.\n\nIF YOU HAVE SEEN BUTTONS, PLEASE DON'T HESITATE TO CONTACT ME: 508-555-1050") },
    })
    add_snippets("<music_description>", {
        ccb.content.text("some <musicgenre>."),
        ccb.content.text("some <musicgenre>.  The <musicdesc_part> is <musicdesc_evaluation>."),
    })
    add_snippets("<musicgenre>", {
        ccb.content.text("<musicgenre_adj> <musicgenre_prefix><musicgenre_noun>"),
        ccb.content.text("<musicgenre_prefix><musicgenre_noun>"),
        ccb.content.text("<musicgenre_adj> <musicgenre_noun><musicgenre_postfix>"),
        ccb.content.text("<musicgenre_noun><musicgenre_postfix>"),
        ccb.content.text("<musicgenre_adj> <musicgenre_noun>"),
    })
    add_snippets("<musicdesc_evaluation>", {
        ccb.content.text("amazing"),
        ccb.content.text("funky"),
        ccb.content.text("okay", "<musicdesc_evaluation>"),
        ccb.content.text("pretty good"),
        ccb.content.text("sweet"),
        ccb.content.text("sick"),
        ccb.content.text("totally danceable"),
        ccb.content.text("bangin'"),
        ccb.content.text("grating"),
        ccb.content.text("ear-splitting"),
        ccb.content.text("too slow for your taste"),
        ccb.content.text("frenetic"),
        ccb.content.text("gnarly"),
        ccb.content.text("chaotic"),
        ccb.content.text("not bad"),
        ccb.content.text("not bad, not bad at all"),
        ccb.content.text("honestly kinda mediocre"),
    })
    add_snippets("<musicdesc_part>", {
        ccb.content.text("bassline"),
        ccb.content.text("melody"),
        ccb.content.text("chorus"),
        ccb.content.text("guitar part"),
        ccb.content.text("drum part"),
        ccb.content.text("violin part"),
        ccb.content.text("horn section"),
        ccb.content.text("intro"),
    })
    add_snippets("<musicgenre_adj>", {
        ccb.content.text("popular"),
        ccb.content.text("top-forty"),
        ccb.content.text("corporate"),
        ccb.content.text("commercial"),
        ccb.content.text("alternative"),
        ccb.content.text("college"),
        ccb.content.text("arthouse"),
        ccb.content.text("underground", "music genre"),
        ccb.content.text("experimental"),
        ccb.content.text("traditional"),
        ccb.content.text("historical"),
        ccb.content.text("classic"),
        ccb.content.text("modern"),
        ccb.content.text("adult"),
        ccb.content.text("contemporary"),
        ccb.content.text("Christian"),
        ccb.content.text("Pagan"),
        ccb.content.text("British"),
        ccb.content.text("Continental"),
        ccb.content.text("tropical"),
        ccb.content.text("island", "music genre"),
        ccb.content.text("New York"),
        ccb.content.text("Hollywood"),
        ccb.content.text("Trans-Pacific"),
        ccb.content.text("Latin"),
        ccb.content.text("instrumental"),
        ccb.content.text("fusion"),
        ccb.content.text("visual"),
        ccb.content.text("liquid"),
        ccb.content.text("digital"),
        ccb.content.text("procedurally generated"),
        ccb.content.text("melodic"),
        ccb.content.text("harmonious"),
        ccb.content.text("discordant"),
        ccb.content.text("contextual"),
        ccb.content.text("conceptual"),
        ccb.content.text("collaborative"),
        ccb.content.text("forgotten"),
        ccb.content.text("rhythmic"),
    })
    add_snippets("<musicgenre_prefix>", {
        ccb.content.text("neo"),
        ccb.content.text("retro"),
        ccb.content.text("post"),
        ccb.content.text("anti"),
        ccb.content.text("hard "),
        ccb.content.text("soft "),
        ccb.content.text("speed "),
        ccb.content.text("slow "),
        ccb.content.text("hi-fi "),
        ccb.content.text("lo-fi "),
        ccb.content.text("mid-fi "),
        ccb.content.text("ambient "),
        ccb.content.text("dance "),
        ccb.content.text("chill "),
        ccb.content.text("psycho"),
        ccb.content.text("turbo"),
        ccb.content.text("prog "),
        ccb.content.text("glam "),
        ccb.content.text("outsider "),
        ccb.content.text("indie "),
        ccb.content.text("dark "),
        ccb.content.text("death "),
        ccb.content.text("electro"),
        ccb.content.text("acid "),
        ccb.content.text("space "),
        ccb.content.text("ghetto "),
        ccb.content.text("street "),
        ccb.content.text("urban "),
        ccb.content.text("world "),
        ccb.content.text("Euro"),
        ccb.content.text("Afro"),
        ccb.content.text("grunge "),
        ccb.content.text("brass "),
        ccb.content.text("splatter "),
        ccb.content.text("swamp "),
        ccb.content.text("ghost "),
        ccb.content.text("shadow "),
        ccb.content.text("neuro "),
        ccb.content.text("hyper"),
        ccb.content.text("carnival"),
        ccb.content.text("meta"),
        ccb.content.text("techno"),
        ccb.content.text("synth"),
        ccb.content.text("robo"),
        ccb.content.text("skate "),
        ccb.content.text("freak "),
        ccb.content.text("surf "),
        ccb.content.text("mutant "),
        ccb.content.text("Jurassic "),
        ccb.content.text("free "),
        ccb.content.text("garage "),
        ccb.content.text("garbage "),
        ccb.content.text("break "),
        ccb.content.text("laser "),
        ccb.content.text("porno "),
        ccb.content.text("hypno"),
        ccb.content.text("lunar "),
        ccb.content.text("thunder "),
        ccb.content.text("clown "),
        ccb.content.text("murder "),
        ccb.content.text("narco "),
        ccb.content.text("gangster "),
        ccb.content.text("nu-"),
        ccb.content.text("post-apocalyptic"),
        ccb.content.text("k-"),
        ccb.content.text("mumble"),
        ccb.content.text("chiptune"),
    })
    add_snippets("<musicgenre_noun>", {
        ccb.content.text("folk"),
        ccb.content.text("country"),
        ccb.content.text("jazz"),
        ccb.content.text("blues"),
        ccb.content.text("soul"),
        ccb.content.text("R&B"),
        ccb.content.text("hip-hop"),
        ccb.content.text("swing"),
        ccb.content.text("rock"),
        ccb.content.text("funk"),
        ccb.content.text("disco"),
        ccb.content.text("polka"),
        ccb.content.text("tango"),
        ccb.content.text("salsa"),
        ccb.content.text("mambo"),
        ccb.content.text("electronic"),
        ccb.content.text("house", "music genre"),
        ccb.content.text("metal"),
        ccb.content.text("reggae"),
        ccb.content.text("ska"),
        ccb.content.text("punk"),
        ccb.content.text("thrash"),
        ccb.content.text("goth"),
        ccb.content.text("industrial"),
        ccb.content.text("psychedelic"),
        ccb.content.text("noise"),
        ccb.content.text("sound"),
        ccb.content.text("revival"),
        ccb.content.text("gospel"),
        ccb.content.text("opera"),
        ccb.content.text("shanties"),
        ccb.content.text("filk"),
        ccb.content.text("bard"),
        ccb.content.text("witch"),
        ccb.content.text("dub"),
        ccb.content.text("emo"),
        ccb.content.text("bachata"),
        ccb.content.text("musique concrète"),
        ccb.content.text("vapor"),
        ccb.content.text("glitch"),
        ccb.content.text("rap"),
    })
    add_snippets("<musicgenre_postfix>", {
        ccb.content.text("-tune"),
        ccb.content.text("-core"),
        ccb.content.text("-wave"),
        ccb.content.text("-beat"),
        ccb.content.text("-step"),
        ccb.content.text("-pop"),
        ccb.content.text("-hop"),
        ccb.content.text("-drums"),
        ccb.content.text("-style"),
        ccb.content.text("-chant"),
        ccb.content.text("-house"),
        ccb.content.text("-step"),
    })
end
