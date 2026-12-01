"""Generate metre-scale anatomical maquettes for the first four field collections."""
import json
import math
from pathlib import Path


class Body:
    def __init__(self):
        self.parts = []

    def part(self, kind, point, size, material, tilt=0):
        self.parts.append([kind, *point, *size, material, tilt])

    def joint(self, point, size, material=0, tilt=0):
        self.part("egg", point, size, material, tilt)

    def link(self, a, b, radius, material=1):
        # Overlapping joint capsules can follow a compound bend in all three axes.
        length = math.dist(a, b)
        count = max(1, math.ceil(abs(a[2] - b[2]) / radius))
        for i in range(count):
            u = (i + .5) / count
            mid = tuple(x + (y - x) * u for x, y in zip(a, b))
            tilt = -math.degrees(math.atan2(b[0]-a[0], b[1]-a[1]))
            self.joint(mid, (radius, length / (2 * count) + radius * .55, radius), material, tilt)

    def foot(self, x, y, z, s=1):
        self.joint((x, y+.059*s, z+.052*s), (.079*s,.061*s,.142*s), 3)
        for k in (-1, 0, 1):
            self.joint((x+k*.041*s, y+.033*s, z+(.16-.02*abs(k))*s), (.021*s,.027*s,.07*s), 1)


# The landmark is first in each floor group. Shapes carry their own attachment point.
GAITS = {
 'p': ('a narrow upright pelvis hung between recurved legs', 'It leads with the long heel. The shorter heel catches up under its belly, then both ankles lock.'),
 'c': ('a low, broad sternum on six folded wrists', 'Three alternate wrists plant at a time. The sternum hangs nearly motionless while the feet trade places.'),
 's': ('a tapered train of soft vertebral lobes', 'The tail anchors first. A contraction travels forward one lobe at a time and draws the face over the tile.'),
 'w': ('a flattened thorax between unequal skin vanes', 'The long vane folds first on each downstroke. It banks toward the short side, then hangs level to aim.'),
 'q': ('a long withered trunk slung under four knuckled legs', 'The rear knees fold under the belly in a pair. It bounds onto its knuckles and skids the last handspan.'),
 'h': ('a compact sac behind two bent jumping shanks', 'It settles on both haunches, cocks one knee outward, then hops sideways across the aisle.'),
 't': ('a suspended organ cradled by three bowed struts', 'It pivots about two planted struts, swings the third through, and lets the organ settle before the next step.'),
 'd': ('a thick disc of tissue balanced on its rim', 'Its rim takes its weight in successive dents. It balances for a moment on the same scar at each revolution.'),
 'v': ('a soft upright trunk riding on two broad palm pads', 'One palm sticks to the floor as the other slaps down ahead. The trunk sways through the gap.'),
 'l': ('a trunk folded across one tall stilt and one elbow', 'The stilt pole-vaults its weight into the elbow. A brief three-point rest steadies the torso.'),
 'u': ('a back bent into an open arch over four pads', 'The front pair of pads hitch backward until the arch steepens. Its hind pads then slide forward beneath it.'),
 'f': ('a hovering bladder trailed by three weighted cords', 'Air passes between two sides of the bladder. It sidles in a wide arc with the cords lagging behind.'),
}

def frame(b, gait):
    if gait == 'p':
        b.joint((0,.94,0),(.175,.38,.16),0,-8)
        for s in (-1,1):
            b.link((s*.115,.79,0),(s*.23,.49,.055),.073,0)
            b.link((s*.23,.49,.055),(s*.19,.095,-.08*s),.05)
            b.foot(s*.19,0,-.08*s)
        return (.035,1.22,.04)
    if gait == 'c':
        b.joint((0,.33,0),(.32,.155,.31))
        for s in (-1,1):
            for i in (-1,0,1):
                knee=(s*(.47-.04*abs(i)),.31,i*.23+.035)
                hand=(s*(.48+.045*i),.065,i*.24-.065)
                b.link((s*.17,.32,i*.16),knee,.054)
                b.link(knee,hand,.038,0)
                b.foot(hand[0],0,hand[2],.72)
        return (0,.39,.17)
    if gait == 's':
        for i in range(7):
            r=.22-.022*i
            b.joint((.10*math.sin(i*.65),r*.78,.21-i*.14),(r,r*.83,.18-.014*i),i%3 and 0 or 1)
        return (0,.28,.21)
    if gait == 'w':
        b.joint((0,1.06,0),(.14,.20,.27))
        for s in (-1,1):
            span=.59 if s>0 else .44
            b.joint((s*span*.70,1.1,-.04),(span*.77,.054,.21),0,s*21)
            for i in range(3):
                b.link((s*.07,1.11,.07),(s*span*(.96-i*.15),1.25,-.11-i*.09),.023)
        b.joint((0,.90,-.18),(.072,.18,.19),3)
        return (0,1.11,.22)
    if gait == 'q':
        b.joint((0,.62,0),(.22,.235,.45))
        for s in (-1,1):
            for j in (-1,1):
                knee=(s*.28,.37,j*.34-.095)
                b.link((s*.15,.62,j*.24),knee,.080,0)
                b.link(knee,(s*.28,.085,j*.34+.04),.048)
                b.foot(s*.28,0,j*.34+.04)
        return (0,.73,.32)
    if gait == 'h':
        b.joint((0,.40,0),(.17,.18,.23),0,-12)
        for s in (-1,1):
            b.joint((s*.20,.29,-.10),(.11,.24,.14),0,s*31)
            b.link((s*.27,.17,-.18),(s*.19,.07,.18),.046)
            b.foot(s*.18,0,.17,.85)
        return (.015,.49,.125)
    if gait == 't':
        b.joint((0,.78,0),(.245,.275,.205))
        for x,z in ((-.38,.20),(.35,.17),(.07,-.38)):
            elbow=(x*1.17,.76,z*.74)
            b.link((x*.28,.94,z*.16),elbow,.067)
            b.link(elbow,(x,.085,z),.051,0)
            b.foot(x,0,z)
        return (0,.96,.08)
    if gait == 'd':
        b.part('ring',(0,.39,0),(.395,.39,.13),0)
        for i in range(10):
            a=i*math.tau/10
            b.joint((.345*math.sin(a),.39+.34*math.cos(a),-.065),(.066,.065,.10),1)
        b.link((-.31,.29,0),(.29,.50,0),.052)
        return (.10,.49,.12)
    if gait == 'v':
        b.joint((0,.55,-.03),(.225,.52,.18),0,-7)
        for s in (-1,1):
            b.joint((s*.14,.12,s*.10),(.15,.10,.19))
            b.foot(s*.14,0,s*.10,1.25)
        return (.045,.91,.025)
    if gait == 'l':
        b.joint((-.07,.77,0),(.15,.36,.19),0,59)
        b.link((.12,.87,0),(.28,.11,-.06),.058)
        b.link((-.25,.68,.02),(-.39,.23,.15),.075,0)
        b.link((-.39,.23,.15),(-.24,.08,.28),.05)
        for x,z in ((.28,-.06),(-.24,.28),(-.09,-.20)):
            if z<-.1:b.link((0,.64,-.06),(x,.08,z),.049)
            b.foot(x,0,z)
        return (.15,.9,.09)
    if gait == 'u':
        for i in range(9):
            a=math.pi*i/8
            b.joint((0,.21+.52*math.sin(a),.40*math.cos(a)),(.135,.15,.13),0)
        for s in (-1,1):
            for j in (-1,1):
                b.link((0,.25,j*.36),(s*.13,.09,j*.40),.06)
                b.foot(s*.13,0,j*.40,.80)
        return (0,.38,.37)
    b.joint((0,1.04,-.04),(.30,.22,.29))
    for k in range(3):
        x=(k-1)*.16
        b.link((x,1.0,-.10),(.8*x,.48,-.22+.07*k),.032,0)
        b.joint((.8*x,.43,-.22+.07*k),(.048,.09,.045),3)
    return (0,1.15,.12)


# One graft dictionary per collection. The object at each action socket is
# described anatomically as well as geometrically; the tell names the same part.
ORGANS=[
[
 ('crown','a crown of clam valves grown through the brow','The valves click shut from left to right. The last one sweeps across the chest lane, then peels back to expose the crown bed.'),
 ('hook','one clavicle curved into a recurved anchor','The clavicle rises until its point clears the cheek. It rakes across the indicated side and sticks briefly in the floor.'),
 ('bell','a hollow bronze-coloured throat lined with pearl teeth','A pulse travels around the lip. The throat sends a hollow pearl ring between two solid beads and stays open for the returned shot.'),
 ('sail','a triangular dorsal membrane stretched over rib battens','Three battens stand in succession. The taut sail heels into a lateral shove and collapses around its exposed root.'),
 ('basket','a cheek grown into a slotted lobster pot','The cheek slats flex outward before two crossed splinters and an open loop leave the mouth. The emptied cheek sags into reach.'),
 ('oar','an oversize scapula ending in a grooved oar blade','The shoulder rows backward with its blade edge-on. Its broad face swings forward and drops low after contact.'),
 ('coil','a cable of vertebrae coiled outside one gill','The outer coil lifts and shows its pale underside. It unspools straight ahead, then recoils slowly into the gill socket.'),
 ('comb','a rake of uneven baleen fingers on the upper lip','The short fingers rise before the long ones. The rake drops through a diagonal lane and opens an oval beneath the lip.')
],[
 ('crown','a fan of stocking-shaped earlobes pinned at the nape','The lobes pleat together with a dry click. Their tips sweep across one side and peel apart at the nape.'),
 ('hook','a hook-shaped finger grown through an unfinished cuff','The cuff rolls back and the hook turns outward. It draws a diagonal seam across the lane, then snags in its own cuff.'),
 ('bell','a circular embroidered eyelet in place of a throat','The stitches whiten around the rim. It spits a hollow stitch between crossed pins and holds the eyelet open for the return.'),
 ('sail','a triangular train of skin hanging from spinal stays','The low corner lifts first. The train flares sideways, then drags across the tile while its stays bend back.'),
 ('basket','a cage of corset stays enclosing a soft cheek','The lowest stay unlaces. A hook-shaped stitch and two closed knots spring from the gap before the cheek protrudes.'),
 ('oar','a flattened hand pleated into a broad shuttle','The wrist winds until the shuttle points away. It sweeps back across the lane and comes to rest with its woven palm exposed.'),
 ('coil','a tendon wound like bobbin thread around an exposed temple','The outer turn lifts off the temple and glows. It unwinds into a straight flick and takes a full beat to wind back.'),
 ('comb','a reed of long bone needles combing its upper lip','The lip draws up over the needles and the comb rises. Its downward stroke lodges the longest needle until the lip relaxes.')
],[
 ('crown','a fan of external ear folds fixed to a naked occiput','The smallest ear flattens first. A ripple travels outward and the rim swings across the lane, leaving its base open.'),
 ('hook','an enormous curled ear spur fused to one side of the jaw','Its lower jaw levers the spur above shoulder level. The spur swings inward and pauses while the jaws disengage.'),
 ('bell','a dished eardrum recessed in a round ossicular collar','The pale collar retracts, then the drum sends a hollow pulse between two closed nodes. The drum stays taut for the return.'),
 ('sail','a single triangular listening membrane on three spinal struts','The membrane flattens and turns edge-on. It slaps into the open lane, then folds over the spine.'),
 ('basket','a cage of inner-ear bones cupping a trembling tympanum','The tiny bones stand apart as the drum fills the cage. Two solid nodes bracket a hollow pulse, and the drum slumps forward.'),
 ('oar','a flat soundboard grown over a displaced shoulder blade','The face of the board tilts away. Its full width comes back across the player’s lane and the shoulder drops after the blow.'),
 ('coil','a swollen cochlea standing clear of the right temple','The coils turn pale from inside out. The outer spiral springs forward, then retracts over the still-open canal.'),
 ('comb','a set of unequal tuning prongs emerging from the palate','The longest tine vibrates and the others follow. It dips through the marked lane, then rests with the palate unshielded.')
],[
 ('crown','a whorl of fleshy sepals grafted to a bald skull','Sepals clasp the crown in sequence. The last petal swats sideways and exposes the soft calyx as the crown opens.'),
 ('hook','a recurved thorn splitting the right cheek at the graft','The cheek puckers and the thorn lifts. It cuts across the lane and hangs at the end of the graft before drawing back.'),
 ('bell','a round blossom throat lined with dark seed pearls','The corolla darkens from the rim inward. It sheds a hollow husk between two solid pits and the pale ovary opens for a return.'),
 ('sail','a triangular leaf of capillary tissue trained over dorsal ribs','Its veins flush from tip to base. The leaf sweeps broadside and twists limp around the ribs.'),
 ('basket','a lattice of root fingers restraining a soft fruit cheek','The top root lets go. A hollow seedcase travels between two solid pits and the cheek bulges through the empty lattice.'),
 ('oar','an enlarged cotyledon fused to one wrist as a fleshy paddle','The leaf rolls until only its edge shows. A broadside slap follows and the rolled wrist takes a beat to uncurl.'),
 ('coil','a green cambium spiral emerging from a graft in the temple','A sap bead travels along the outer turn. The spiral flicks straight across the indicated lane and recoils around the graft.'),
 ('comb','an uneven row of teeth sprouting rootlets from the upper gum','Each root tip straightens. The descending gum rakes a diagonal and the longest root catches in the floor.')
]]

# Name, locomotor frame, striking organ, and a field observation for that individual.
# In each group of four the final individual occupies the floor's landmark.
SETS=[
 dict(slug='01_the_sounding_line', title='The Sounding Line',
      thesis='A salvage crew came ashore with all its equipment under its skin. At low tide each body takes a sounding of the space in front of it. The oldest have forgotten there is a surface.',
      floors=['Keel Scrape','Net Loft','Lime Pool','Chart Room','Bilge Lock','Pearl Steps','Breaker Walk','The Last Sounding'],
      palette=['#8b5a56','#ead6a1','#48b6ab','#302f3c'], mimic='The Dry Berth',
      cast="""
Limpet Pilot|c|coil|The smallest wrist stays glued to the tile until the other five have found purchase.
Draught Eel|s|comb|It noses along the line where standing water meets the wall.
Keel Sister|l|oar|The left elbow taps twice to sound the boards beneath its stilt.
Carrack Widow|u|sail|Daylight appears under its back when the skin sail catches an imaginary gust.
Netting Jack|p|basket|The long heel drags threads of discarded net through the loft.
Trawl Kite|w|hook|It banks around overhead pegs with its point turned inward.
Skein Whelk|d|coil|A loose vertebra rattles against the floor once per turn.
Haul Mother|t|crown|Each planted strut draws the loose valves a little closer together.
Chalk Fry|h|comb|Its launch leaves paired chalk crescents on dry tile.
Bathyscope|v|bell|The left palm folds over the lip when it crosses a puddle.
Scald Skate|w|sail|Its lower vane skims the lime and leaves a floating wake.
Kiln Whale|q|basket|A pocket of chalk rolls visibly between the front knuckles before it sets them down.
Margin Sole|s|oar|It flattens the striking shoulder to squeeze under the chart table.
Sounding Nail|p|hook|The spur hangs beside the knees until its heel touches a survey mark.
Bearing Pup|q|coil|Its short right foreleg makes it trace arcs around the map case.
Latitude Head|f|bell|Three dangling plumbs swing apart over every compass rose.
Gate Brood|c|basket|The outer wrists hook the gate threshold before the middle pair crosses.
Tar Snail|d|crown|Dark valve marks print a broken circle on the floor.
Plug Brother|t|hook|One strut twists in place as though trying to unseat a drain.
Ballast Choir|v|oar|The trunk bows low and balances its whole weight on the trailing palm.
Spat Runner|h|crown|It keeps to the riser shadows until both knees are folded.
Nacre Sleeve|u|comb|A line of trapped water rises through its arch as the rear feet catch up.
Graft Diver|l|bell|It uses the elbow as a brake when descending the steps.
The Unstrung Pearl|f|coil|A pearl-coloured pulse passes down each cord before it changes direction.
Spindrift Foal|q|sail|It tucks the membrane flat on the bound and fans it on landing.
Fluke Keeper|p|oar|The blade balances it through a long sideways crossing.
Tide Flea|h|hook|It tests its point against a piling before leaping clear.
Weather Ear|w|crown|The valves open into the wind while its short vane stays folded.
Dredge Child|c|bell|It raises just the front two wrists to peer over a ridge of silt.
Lead Line|s|basket|The cage stays above the silt even when the tail is completely buried.
Widow's Anchor|d|hook|It falls against its cheek point at every slow turn.
The Keel Below|u|coil|The arch settles over the last survey peg and the long spine draws tight.
Knuckle Buoy|h|bell|This wandering scout sounds one hollow note before it clears a threshold.
Dead Reckoner|t|sail|This roaming caller turns its membrane toward an occupied room and taps one strut.
The Wet Reflection|p|crown|At the mirror the copied player lifts a heel and the reflected heel follows late.
""",
 props=['Pilot’s tackle chest','Net-mending hamper','Lime sample jar','Chart drawer','Bilge plug locker','Pearl assay case','Storm-lamp carrier','Lead-line drum']),
 dict(slug='02_vestment_house',title='Vestment House',
      thesis='These mourners once wore their dead inside their sleeves. Now the cloth grows its own joints, and the buried arms still know the duties of the procession.',
      floors=['Lint Stair','Carding Hall','Blue Dyewell','Pattern Table','The Fitting Cage','Pleat Chapel','Mending Dormitory','Last Procession'],
      palette=['#af676b','#efd7ae','#ac9be5','#38303d'],mimic='The Bottom Hem',
      cast="""
Lint Button|d|bell|It turns sideways to pass under the rail and leaves a thread running uphill.
Half Stocking|s|hook|The unfinished cuff keeps snagging in the stair carpet.
Selvedge Runner|h|coil|It measures the gap with a bobbing temple before each skip.
The Long Petticoat|v|sail|A pleat stays behind each time it plants the forward palm.
Nap Child|c|comb|Its six wrists crawl in the direction of the nap.
Carding Mistress|p|oar|The long heel steps down where the shuttle's shadow was.
Flock Moth|w|crown|At rest it drapes itself across a carding rack by one vane.
Whole Fleece|u|basket|A trapped cheek presses against a different stay as its spine contracts.
Woad Diver|q|bell|It dips the throat in the dye before bounding onto the rim.
Tint Fugitive|l|hook|The elbow stamps wet dye onto the same side as the hook.
Vat Bubble|f|coil|Each hanging cord takes a different stain from the dyewell.
The Running Colour|s|sail|The dorsal triangle wrinkles in long waves as the body crosses tile.
Allowance|t|comb|The three struts step carefully around the chalk outline of a missing body.
Dart Pigeon|w|oar|Its shuttle beats once between every two beats of the vanes.
Bias Wheel|d|basket|It rolls crooked and steers itself by shifting weight in the cheek.
Dressmaker's Double|p|crown|Two adjacent earlobes turn together like a second head following the first.
Stay Kitten|q|basket|Its cage catches on a knee whenever it crouches.
Try-on Hand|v|hook|One palm smooths the cloth under itself before taking weight.
Basting Flea|h|comb|It lands with every needle pointing down and has to tug them free.
The Fitting Witness|l|bell|The single stilt steps exactly into the print left by the elbow.
Organ Pleat|u|sail|The skin panel catches air beneath the arch on the forward hitch.
Cassock Fly|w|bell|The throat points down at the congregation while the vanes hold level.
Prayer Spool|d|coil|It sheds one turn of tendon crossing the chapel sill.
Fourfold Cantor|t|oar|The trailing strut beats time while the broad hand conducts.
Rucked Sheet|s|crown|The uppermost fold slips along the floor just ahead of its tail.
Sleepless Thimble|c|basket|Its rear hands keep walking even while the forehands pick at a torn seam.
Ladder Stitch|p|comb|Its knees rise comically high over a line of invisible hem.
The Seam Allowance|f|hook|Its cords gather close when it floats between two cots.
Funeral Bow|u|bell|It dips its open arch for each footfall of an absent procession.
Widow's Selvage|v|oar|It lays the whole shuttle flat to steady itself on the flagstones.
Bridesmaid Knot|q|coil|It tilts its temple until the tail of the coil swings in time with its knuckles.
The Hand Within|l|sail|It bows on one elbow until the skin train touches the aisle.
Buttonhole Scout|h|hook|The roaming scout turns its small cuff outward when it passes a door.
Processional Singer|t|bell|Its three struts set a cadence audible on either side of a threshold.
The Wrong Fitting|p|basket|It copies the player's shoulder line, then a different face presses through the stays.
""",
 props=['Button tin','Carding basket','Dye-salt crock','Pattern folio','Stay case','Hymnal box','Cot-linen hamper','Glove drawer']),
 dict(slug='03_the_listening_works',title='The Listening Works',
      thesis='Noise settles in the workers as bone. One shift grows an ear, another a hammer, until an entire foundry listens through the bodies of its staff.',
      floors=['Ear Check','Whistle Shop','Copper Mill','Dead Room','Resonance Stair','Hammer Deck','The Quiet Shift','Bell Foundation'],
      palette=['#9d7163','#e2c99e','#67bec4','#273844'],mimic='The Sound Drawer',
      cast="""
Canal Mite|c|bell|Its rear wrists pluck loose grit out of the ear canal as it walks.
Threshold Meter|l|comb|The single stilt probes each threshold before it sets its ear over it.
Pocket Listener|h|crown|The head fan folds against one haunch during a leap.
Chief Examiner|v|basket|It sets one palm against the wall and listens to the sound through the floor.
Steam Otter|q|hook|Its wet jaw lifts clear of the leading knuckles on every bound.
Whistle Blister|f|bell|The dangling weights swing as its throat takes on a new pitch.
Reed Loper|p|sail|The membrane tilts toward leaking pipes as its heels pass.
The Stopped Flute|s|comb|The tines tap against each other as the last tail lobe catches up.
Copper Pinna|d|crown|It rolls on the thickened edge of an old injury.
Sheet Beater|l|oar|The elbow strikes the ground a half-step ahead of the soundboard.
Lobed Riveter|c|coil|The coil knocks the nearest planted wrist in tight turns.
Mill Foreman|t|hook|It checks the floor with the tip of its jaw before moving the last strut.
Blank Disc|d|bell|It balances so long on the silent rim that the drum trembles.
Dead-Air Bat|w|basket|The short wing collapses into the hollow under its cheek.
Baffle Girl|u|sail|It makes a steep arch each time the membrane brushes felt.
The Listening Test|f|crown|It holds all three weights absolutely still while its ears rotate.
Flight Counter|p|coil|Its long heel touches every other tread.
Riser Cat|q|comb|It clears exactly one tread before landing on the front knuckles.
Echo Toad|h|oar|Its little paddle slaps the riser a moment after the feet land.
Missing Octave|v|bell|It cups the left palm behind the throat when a note returns.
Felt Hammer|l|crown|Its elbow pad absorbs the weight with barely a sound.
Anvil Skate|w|oar|The soundboard pulls it into a broad downward bank over each anvil.
Ringing Worm|s|hook|The spur taps each tail lobe as it twists on the grate.
The Great Stapes|t|basket|Its near strut takes the load while the cage lowers against the deck.
Shift Whistler|p|bell|It checks each empty bench by turning its detached throat toward it.
Blanket Moth|w|sail|It pitches both membranes flat when the room falls quiet.
Wristwatch|c|comb|One wrist pauses at the end of every sixth scuttle.
Tinnitus Queen|u|coil|The standing coil can be seen through the arch when she bends.
Bell Foetus|h|basket|It rolls the cheek into its haunches before an abrupt spring.
Clapper Calf|q|oar|The board swings in the gap between fore and hind legs.
Bronze Cochlea|d|coil|Its coil makes the body lean outward during a turn.
First Impact|t|crown|All three feet remain planted until the smallest ear stops trembling.
Wax Breadcrumb|s|hook|This wandering scout tests the door crack with its spur before following a sound.
Walking Receiver|p|sail|The roaming caller raises its listening skin above door height to hail the next room.
Feedback Portrait|v|bell|Its palms repeat the mirror visitor's hand poses while its throat repeats the echoes.
""",
 props=['Earplug tin','Whistle drawer','Rivet hopper','Meter case','Tuning-fork case','Felt pad bin','Lunch pail','Bell pattern chest']),
 dict(slug='04_grafts_without_stock',title='Grafts Without Stock',
      thesis='The orchard has lost the rootstock from which its trees were cut. The grafts keep growing on passing animals and gardeners, each carrying a different memory of the missing tree.',
      floors=['Root Collar','Scion Shelf','Gum Orchard','Pollen Loft','Fruit Hospital','Cider Sump','Seed Exchange','Winter Stock'],
      palette=['#9b615c','#dfd1a2','#98ad4d','#34362e'],mimic='The Nursery Bed',
      cast="""
Collar Slug|s|comb|Its gums part around each root collar on the flagstones.
Heel Shoot|p|hook|It halts with both heels planted and lets the thorn's shadow settle.
Root Hare|h|basket|The cheek fruit bounces once after the animal has landed.
The Unburied Graft|u|coil|A ring of disturbed earth forms under the arch whenever it moves.
Scion Wasp|w|hook|The thorn catches on shelf labels and pulls the small vane out of line.
Cutting Child|v|crown|The crown dips to the height of each discarded cutting.
Grafting Knife|l|oar|The narrow stilt pivots while the paddle scrapes a line in the shelf dust.
The Blind Union|t|bell|Its feet circle the missing trunk while its blossom faces the empty centre.
Gum Button|d|bell|It pulls a tacky strand from the same spot on every turn.
Amber Ox|q|basket|The heavy cheek pulls one knuckle forward on landing.
Slit Tongue|s|coil|A line of amber gum shines on the body just behind the moving graft.
The Weeping Row|f|sail|Its cords draw three parallel lines through the fallen gum.
Pollen Thief|h|comb|A little cloud lifts before each leap and settles after the landing.
Anther Kite|w|crown|Its open sepals catch enough air to hold it still for a beat.
Dust Collector|c|basket|Each wrist wipes a clear spot in a floor thick with pollen.
The Sixth Stamen|p|oar|It carries the paddle high and walks in silence through the pollen.
Canker Porter|q|hook|It raises the damaged cheek whenever a foreleg takes its weight.
Cot Nurse|v|bell|The left palm wraps around the base of each cot in turn.
Bandage Creeper|u|comb|It moves one pad at a time around the legs of a bed.
Isolation Fruit|f|coil|The temple stays perfectly still while the bladder tries to drift away.
Press Gosling|h|sail|The short dorsal leaf folds into the haunches as it crouches.
Pomace Rind|d|crown|It rolls the wet sepals in the lees and opens them again.
Sump Boy|l|hook|Its elbow sinks into the pulp, then comes free with a distinct pop.
The Counterweight|t|oar|Sap runs from the raised paddle down the one unloaded strut.
Germ Carrier|c|bell|It cups the floor with two wrists to feel for a hollow seed.
Chaff Doe|q|sail|The leaf flares during the landing like a little fan against the dust.
Broker's Pip|p|basket|Its cheek knocks against its knee whenever it bows to a buyer.
The Open Packet|u|crown|The skull fan opens slowly as the rear pads shuffle into place.
Dormant Bud|v|coil|Its palms root briefly into the frosted tile and tear free in turn.
Winter Spinner|d|comb|The long teeth skim the frost and draw two concentric tracks.
Rime Gull|w|bell|It lets the smaller vane fold under its throat when it glides.
The Root That Remembers|t|hook|The oldest strut creaks before the jaw lifts from its resting point.
Gleaner Midge|h|crown|This wandering scout lands in dropped fruit and follows the sound of the next basket.
Pollen Courier|f|bell|This roaming caller trails its three cords through doorways while its bloom rings ahead.
The Second Cutting|p|sail|The reflected shoulders track the visitor until the leaf unfolds on the wrong side.
""",
 props=['Rooting pot','Scion sleeve','Gum crock','Pollen sieve','Fruit carrying tray','Pomace bin','Seed strongbox','Cold-frame basket'])
]

REFERENCES = {
 'p': 'Dungeon Master, Mummy. The deliberate upright approach is carried by two visibly mismatched heels.',
 'c': 'Dungeon Master, Giant Scorpion. Its low side-on stance becomes a walking breastbone on human wrists.',
 's': 'Dungeon Master, Giant Worm. The low segmented advance becomes a contraction through exposed vertebral cushions.',
 'w': 'Dungeon Master, Giant Wasp. The hanging attack posture becomes an off-balance bank on two skin vanes.',
 'q': 'Dungeon Master, Hell Hound. Its bounding pursuit becomes a heavy foreknuckle landing that betrays the striking side.',
 'h': 'Dungeon Master, Giant Rat. The low, animal-sized rush becomes a compact sideways spring on folding shanks.',
 't': 'Bloodborne, Cleric Beast. The long-limbed, top-heavy approach becomes a three-point pivot that frees one side to strike.',
 'd': 'Dungeon Master, Ruster. Its broad low silhouette is turned on edge and made to advance on a dented rim.',
 'v': 'Dungeon Master, Screamer. The upright trunk learns to travel on a pair of enlarged palm pads.',
 'l': 'Bloodborne, Cleric Beast. Uneven upper limbs take over the gait, with one stilt and one weight-bearing elbow.',
 'u': 'Dungeon Master, Giant Worm. A segmented body folds into an open bridge whose pads advance in two pairs.',
 'f': 'Dungeon Master, Materializer. The hovering presence becomes an air-laden membrane pulled level by hanging weights.',
}

def graft(b, family, organ, point, hand, variant, effort=0):
    """Build the cranial graft at its socket. Effort articulates the attacking organ."""
    cx,cy,cz=point
    span=.83+.11*(variant%4)
    def p(x,y,z):
        return (cx+hand*x*span,cy+y*span,cz+z*span)
    def piece(kind,x,y,z,rx,ry,rz,mat,tilt=0):
        b.part(kind,p(x,y,z),(rx*span,ry*span,rz*span),mat,tilt*hand)
    def bone(a,c,r,mat):
        b.link(p(*a),p(*c),r*span,mat)
    piece('egg',0,0,0,.15,.13,.14,0,-8)
    piece('egg',-.061,.028,.118,.053,.043,.041,1)
    piece('egg',-.069,.029,.149,.019,.024,.016,3)
    piece('egg',.095,-.055,.035,.086,.080,.098,2)
    if organ=='crown':
        for k in range(7):
            deg=(k-3)*(16+effort*6)
            a=math.radians(deg)
            piece('egg',.20*math.sin(a),.068+.18*math.cos(a),-.074+.013*k,.044,.135+.012*(k%3),.038,1 if k%3 else 2,-deg)
            piece('egg',.24*math.sin(a),.07+.22*math.cos(a),-.034+.013*k,.022,.087,.019,0,-deg)
    elif organ=='hook':
        prev=(.07,-.04,.02)
        for k in range(1,10):
            a=math.radians(-60+k*24+effort*10)
            here=(.225+.13*math.cos(a),.16+.175*math.sin(a)+effort*.05,.03*k)
            bone(prev,here,.066-.0045*k,1)
            prev=here
    elif organ=='bell':
        depth=.12+effort*.10
        piece('ring',.037,.001,depth,.176,.156,.095,1)
        piece('egg',.037,.001,depth-.08,.132,.124,.045,3)
        piece('egg',.035,.001,depth-.041,.049+effort*.012,.061,.049,2)
        for k in range(12):
            a=k*math.tau/12
            piece('egg',.037+.145*math.cos(a),.125*math.sin(a),depth+.072,.019,.025,.02,2)
    elif organ=='sail':
        base=(.035,-.035,-.1)
        pole=(.27+effort*.13,.47-effort*.19,-.22)
        heel=(-.15,-.13,-.45)
        for i in range(10):
            u=i/9
            edge=tuple(pole[j]*(1-u)+heel[j]*u for j in range(3))
            bone(base,edge,.035 if i%3 else .042,0 if i%3 else 1)
        bone(pole,heel,.026,2)
    elif organ=='basket':
        width=.23+effort*.055
        for sign in (-1,1):
            piece('egg',.16+sign*.084,.02,.07,.07,.14,.12,0)
        for i in range(5):
            x=(i-2)*.059
            bone((.18+x,-.13,.08),(.20+x+.025,.02,.21),.024,1)
            bone((.20+x+.025,.02,.21),(.18+x,.15+effort*.04,.11),.022,1)
        for sign in (-1,1):
            piece('egg',.17,sign*.134,.085,width,.031,.093,2)
    elif organ=='oar':
        shoulder=(.055,-.095,-.02)
        elbow=(.319,-.02+effort*.09,-.105)
        wrist=(.41+effort*.07,.17+.16*effort,.005+.11*effort)
        bone(shoulder,elbow,.059,0)
        bone(elbow,wrist,.042,1)
        x,y,z=wrist
        piece('egg',x+.046,y+.11,z,.108,.179,.046,2,-25-24*effort)
        for i in (-1,0,1):
            piece('egg',x+.049+i*.038,y+.11,z+.035,.011,.133,.012,1,-25-24*effort)
    elif organ=='coil':
        prev=(.09,.025,-.03)
        for k in range(1,21):
            a=k*.52
            radius=.035+k*.0052
            point=(.20+math.sin(a)*radius,.10+math.cos(a)*radius,.025+.003*k+effort*k*.009)
            bone(prev,point,.035-.0006*k,1 if k%5 else 2)
            prev=point
    else:
        piece('egg',.027,-.03,.12,.19,.075,.094,0,10)
        for i in range(7):
            h=.061+i*.019
            piece('cone',-.10+i*.045,.026+h*.52,.16+.012*(i%2),.020,h,.023,1,-12+i*4+12*effort)

    # Tissue transitions, distinct in side and rear elevation.
    if family==0:
        for i in range(4):
            piece('egg',-.074+i*.043,-.043,-.12-i*.011,.039,.096,.033,1,-26+i*7)
    if family==1:
        for i in range(6):
            x=-.13+.042*i
            bone((x,-.045,-.092),(x+.037,.026,-.14),.013,1)
            piece('egg',x,-.089,-.088,.026,.072,.020,2,-15+i*4)
    if family==2:
        for i in range(3):
            piece('ring',-.095+.085*i,.036,-.119-i*.012,.064,.071,.032,2)
            piece('egg',-.095+.085*i,.036,-.14-i*.012,.037,.039,.016,3)
    if family==3:
        for i in range(4):
            piece('egg',-.113+i*.064,.019,-.113,.047,.079,.04,2,-32+i*16)
            bone((-.112+i*.061,-.018,-.13),(-.132+i*.077,-.16,-.16-.017*(i%2)),.014,1)


def finish(b, scale, breadth=1):
    return [[kind,round(x*scale*breadth,4),round(y*scale,4),round(z*scale,4),
             round(rx*scale*breadth,4),round(ry*scale,4),round(rz*scale,4),m,round(t,1)]
            for kind,x,y,z,rx,ry,rz,m,t in b.parts]


def maquette(family,gait,organ,idx,phase=0,effort=0):
    b=Body()
    socket=frame(b,gait)
    if phase:
        deformed=[]
        for kind,x,y,z,rx,ry,rz,m,t in b.parts:
            # Alternating contact groups travel opposite in the study side view.
            side=1 if (x>.03 or abs(x)<.03 and z>0) else -1
            floor_weight=max(0,1-y/(socket[1]+.01))
            if gait=='u':
                side=1 if z>0 else -1
                y+=phase*.09*math.sin(math.pi*max(0,min(1,y/socket[1])))
            elif gait=='v':
                y+=max(0,phase*side)*.053*floor_weight
            elif gait=='d':
                a=phase*.18
                x,y=x*math.cos(a)-(y-.39)*math.sin(a),.39+x*math.sin(a)+(y-.39)*math.cos(a)
                t+=math.degrees(a)
            else:
                y+=max(0,phase*side)*.10*floor_weight
            z+=phase*side*floor_weight*.15
            deformed.append([kind,x,y,z,rx,ry,rz,m,t])
        b.parts=deformed
    organ_info={key:(shape,attack) for key,shape,attack in ORGANS[family]}
    hand=-1 if (idx//2+family)%2 else 1
    graft(b,family,organ,socket,hand,idx,effort)
    # A neck nodule and a vascular tether locate the graft in profile and rear view.
    x,y,z=socket
    start=(x-hand*.05,y-.06,z-.055)
    end=(x-hand*(.11+.018*(idx%4)),y-.13,z-.13-.029*(idx%5))
    b.link(start,end,.035,0)
    b.joint(end,(.046+.011*(idx%3),.068,.046),2)
    scale=(.82,.91,1.05,1.19)[idx%4] if idx<32 else (.79,1.04,1.13)[idx-32]
    return finish(b,scale,.90+.06*((idx//4+family)%5))


# Coffer, pot, drum, folio, open tray, and pannier bodies share the hidden
# curling jaw muscle but have physically different outlines and closures.
SHELLS=[
 ['case','basket','pot','drawer','case','folio','cage','drum'],
 ['tin','basket','pot','folio','case','drawer','basket','drawer'],
 ['tin','drawer','hopper','case','folio','basket','pail','case'],
 ['pot','case','pot','sieve','tray','hopper','drawer','cage']
]
SHELL_DESCRIPTIONS={
 'case':'a footed hard case with corner blocks and a strap handle',
 'basket':'an oval slatted hamper with a tall arched handle',
 'pot':'a swollen crock with a narrow neck and a lipped cap',
 'drawer':'a broad shallow drawer with a single projecting pull',
 'folio':'two flat boards enclosing a puckered sheaf of leaves',
 'cage':'a four-post carrier with daylight between its uprights',
 'drum':'a squat reel with two thick rims and a wound central body',
 'tin':'a low metal tin with a rolled lid and an inset thumb catch',
 'hopper':'a broad square bin that narrows into a raised outlet',
 'pail':'a narrow pail suspended from a high loop handle',
 'sieve':'a round sieve with a mesh bed and a shallow raised edge',
 'tray':'a shallow carrying tray with two squared handles'
}
def disguise(family,i):
    b=Body()
    kind=SHELLS[family][i]
    w=.26+.028*(i%4); d=.19+.024*((i+family)%3)
    h=.22+.025*(i%3)
    def box(x,y,z,rx,ry,rz,m):
        b.part('box',(x,y,z),(rx,ry,rz),m)
    def rim(y,wx,hy,dz,m=1):
        for sign in (-1,1):
            box(sign*wx,y,0,.021,hy,dz,m)
            box(0,y,sign*dz,wx,hy,.018,m)
    def handle(y,wide,tall,z=0):
        b.part('ring',(0,y,z),(wide,tall,.036),1)
    if kind in ('case','drawer','folio','tin'):
        if kind in ('folio','tin','drawer'): h*=.58
        box(0,h,0,w,h*.66,d,0)
        box(0,h*.36,0,w*1.04,.024,d*1.06,3)
        box(0,h*1.7,-.015,w*1.03,.033,d,1)
        if kind=='case':
            handle(h*1.94,.11,.08)
            for x in (-w,w):
                for z in (-d,d): box(x,h,z,.027,h*.77,.035,2)
        elif kind=='drawer':
            handle(h,.087,.047,d+.01)
        elif kind=='folio':
            box(-w,h,0,.034,h*.83,d*1.03,2)
            for n in range(3): box(0,h*(.66+.23*n),d,w*.95,.007,.015,1)
        else:
            b.joint((0,h*1.74,d),(.074,.024,.029),2)
    elif kind in ('pot','drum','pail'):
        b.joint((0,h,0),(w,h*.87,d),0)
        for j in (-1,1):
            b.joint((0,h*(1+j*.63),0),(w*(.76 if kind=='pot' else 1.03),h*.20,d),1)
        if kind=='pot':
            b.joint((0,h*1.9,0),(w*.47,.055,d*.57),2)
        elif kind=='pail': handle(h*2.15,w*.79,h*.76)
        else:
            for n in range(5): b.joint((0,h*(.58+n*.20),0),(w*.995,.036,d*.99),3 if n%2 else 2)
    else:
        shallow=kind in ('tray','sieve')
        if shallow:h*=.54
        box(0,.085,0,w*(.59 if kind=='hopper' else 1),.049,d,1)
        rim(2*h,w,.025,d)
        for side in (-1,1):
            for j in (-1,1) if kind in ('tray','cage') else range(-3,4):
                z=j*d if kind in ('tray','cage') else j*d/3
                b.link((side*w*(.55 if kind=='hopper' else .94),.085,z*.91),
                       (side*w,2*h,z),.023,1 if (j%2) else 0)
        if kind in ('basket','cage'):handle(h*2.6,w*.79,h*.80)
        elif kind=='tray':
            for j in (-1,1): b.part('ring',(j*w,.24,0),(.066,.065,.037),1)
        elif kind=='sieve':
            for k in range(-2,3): box(k*w*.33,.146,0,.011,.01,d,2)
        elif kind=='hopper':box(0,.058,0,w*.45,.055,d*.62,3)
    # Everyone has the same tucked hinge muscle, a little eye in the front
    # catch and two folded fingertips peeking from underneath the object.
    b.joint((0,.091,-d*.76),(.16,.063,.071),0)
    b.joint((w*.20,h*1.24,d*.99),(.05,.037,.032),2)
    b.joint((w*.20,h*1.24,d+ .019),(.017,.021,.013),3)
    for s in (-1,1):
        b.link((s*w*.49,.079,d*.4),(s*w*.82,.045,d*.76),.027,0)
        b.joint((s*w*.82,.044,d*.78),(.037,.034,.064),1)
    return finish(b,1)

MIMIC_BEATS=[
 ('The handle leans into the approaching hand.', 'The handle yanks the front corners up into a jaw. Side-step the bite and answer at the stretched strap.'),
 ('One side of the rim presses down as though holding its breath.', 'The low side skates outward and the rim scissors shut. Its little front eye is exposed as the jaws part.'),
 ('A bead wells up at the front clasp and rolls uphill.', 'The shell tips forward on two fingertips and clamps around empty air. It needs one beat to lever itself upright.'),
 ('The lower edge creeps a finger-width out from beneath the upper one.', 'The lower jaw slides forward beneath the top edge, then the two close. Its hinge faces the aisle while it resets.'),
 ('The rear corner lifts and taps the floor twice.', 'It pivots about the opposite corner and snaps sideways. The unweighted rear hinge is left open.'),
 ('The front eye follows the visitor while both fingertips brace.', 'Its upper shell lifts as a lure. The second lift carries the bite and a missed snap leaves the lining exposed.'),
 ('The two sides spread slightly when a footfall lands.', 'The sidewalls press inward on the centre lane. Strike the exposed front catch as the sides loosen.'),
 ('The shell rocks slowly and stops with one corner aloft.', 'It rolls over that corner and bites once on landing. The soft underside is visible while it rights itself.')
]
MOTION=[
 (['Front pads reach','Back rises','Hind pads gather'],['First batten lifts','Sail heels over','Membrane folds']),
 (['Heel palm holds','Front palm releases','Body draws forward'],['Gather the train','Broadside flare','Fabric settles']),
 (['Near palm sticks','Torso sways','Far palm follows'],['Stay loosens','Drum fills cage','Cheek slumps']),
 (['Arch opens','Hind pads hitch','Arch eases'],['Sap rises','Spiral strikes','Coil recoils'])
]

# How a limb carrying the graft changes the opponent's timing and opening.
DELIVERY = {
 'p': 'The long heel plants two beats ahead of contact, fixing its range.',
 'c': 'The three inner wrists brace first, leaving a clear lane outside the planted side.',
 's': 'A pale contraction travels the length of the tail before the head can commit.',
 'w': 'Its long vane loses height on the commitment. The short side is open after the bank.',
 'q': 'Once both front knuckles land it has picked its line and cannot turn until the rear knees rise.',
 'h': 'Both shanks fold for two beats. The actual release comes on landing.',
 't': 'The far strut lifts and points along the line of commitment before the organ winds up.',
 'd': 'The rim rolls back one notch before committing. A sidestep leaves it balancing on the damaged edge.',
 'v': 'The planted palm sets the direction. The body overbalances toward that hand on recovery.',
 'l': 'The elbow lifts clear of the floor to signal the committed side, then must take its weight again.',
 'u': 'The arch stretches to full span before the strike. Aim through the gap as the pads draw back together.',
 'f': 'The three weights gather beneath the bladder before release and spread as the body drifts backward.'
}

def build(family,study):
    cast=[line.split('|') for line in study['cast'].strip().splitlines()]
    assert len(cast)==35
    forms=[]
    organs={key:(shape,attack) for key,shape,attack in ORGANS[family]}
    for i,(name,gait,organ,observed) in enumerate(cast):
        anatomy,move=GAITS[gait]
        shape,attack=organs[organ]
        role_note=' Its reflected proportions lag one step behind the visitor.' if i==34 else ''
        attack=DELIVERY[gait]+' '+attack
        if i==34:
            attack='At the mirror it answers the player’s last gesture one beat late. Its graft gives away which side will commit. '+attack
        elif i==33:
            attack='A held call announces the room it will enter before it can join an exchange. '+attack
        elif i==32:
            attack='The scout crosses the threshold alone and tests the near lane once. '+attack
        forms.append(dict(name=name,shape=f'{anatomy[0].upper()+anatomy[1:]} carries {shape}.'+role_note,
                          move=f'{move} {observed}',attack=attack,
                          reference=REFERENCES[gait],parts=maquette(family,gait,organ,i)))
    for i,prop in enumerate(study['props']):
        tell,attack=MIMIC_BEATS[i]
        if i==0 and SHELLS[family][i] not in ('basket','cage','case','pail'):
            tell='The front catch leans toward the approaching hand.'
            attack='The catch pulls upward, lifting the lid into a jaw. Side-step the bite and answer at the stretched hinge.'
        disguise_name=SHELL_DESCRIPTIONS[SHELLS[family][i]]
        forms.append(dict(name=f"{study['mimic']} — {prop}",shape=f'{prop} disguises the floor mimic as {disguise_name}. The front catch is a little eye, and two pale fingertips fold under the base.',
                          move=f'The two fingertips pull the shell along the tile in tiny increments. {tell}', attack=attack,
                          reference='Dungeon Master, Stone Golem. A piece of still scenery has weight and agency. The little coffer takes that idea down to the height of a knee and gives its hinge a tell.',
                          parts=disguise(family,i)))
    _,gait,organ,_=cast[3]
    motion=dict(form=3,
                gait=[dict(label=label,parts=maquette(family,gait,organ,3,phase=phase))
                      for label,phase in zip(MOTION[family][0],(-1,.22,1))],
                attack=[dict(label=label,parts=maquette(family,gait,organ,3,effort=amount))
                        for label,amount in zip(MOTION[family][1],(-.6,1.5,-.05))])
    return dict(title=study['title'],thesis=study['thesis'],palette=study['palette'],floors=study['floors'],
                mimic=study['mimic'],forms=forms,motion_study=motion)

if __name__=='__main__':
    for number,study in enumerate(SETS):
        data=build(number,study)
        path=Path(__file__).with_name(study['slug']+'.json')
        path.write_text(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n')
        print(path.name,len(data['forms']))
