"""Generate metre-scale anatomical maquettes for the first four field collections."""
import json
import math
from pathlib import Path

from humanoid import figure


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
Limpet Pilot|c|coil
Draught Eel|s|comb
Keel Sister|l|oar
Carrack Widow|u|sail
Netting Jack|p|basket
Trawl Kite|w|hook
Skein Whelk|d|coil
Haul Mother|t|crown
Chalk Fry|h|comb
Bathyscope|v|bell
Scald Skate|w|sail
Kiln Whale|q|basket
Margin Sole|s|oar
Sounding Nail|p|hook
Bearing Pup|q|coil
Latitude Head|f|bell
Gate Brood|c|basket
Tar Snail|d|crown
Plug Brother|t|hook
Ballast Choir|v|oar
Spat Runner|h|crown
Nacre Sleeve|u|comb
Graft Diver|l|bell
The Unstrung Pearl|f|coil
Spindrift Foal|q|sail
Fluke Keeper|p|oar
Tide Flea|h|hook
Weather Ear|w|crown
Dredge Child|c|bell
Lead Line|s|basket
Widow's Anchor|d|hook
The Keel Below|u|coil
Knuckle Buoy|h|bell
Dead Reckoner|t|sail
The Wet Reflection|p|crown
""",
 props=['Pilot’s tackle chest','Net-mending hamper','Lime sample jar','Chart drawer','Bilge plug locker','Pearl assay case','Storm-lamp carrier','Lead-line drum']),
 dict(slug='02_vestment_house',title='Vestment House',
      thesis='These mourners once wore their dead inside their sleeves. Now the cloth grows its own joints, and the buried arms still know the duties of the procession.',
      floors=['Lint Stair','Carding Hall','Blue Dyewell','Pattern Table','The Fitting Cage','Pleat Chapel','Mending Dormitory','Last Procession'],
      palette=['#af676b','#efd7ae','#ac9be5','#38303d'],mimic='The Bottom Hem',
      cast="""
Lint Button|d|bell
Half Stocking|s|hook
Selvedge Runner|h|coil
The Long Petticoat|v|sail
Nap Child|c|comb
Carding Mistress|p|oar
Flock Moth|w|crown
Whole Fleece|u|basket
Woad Diver|q|bell
Tint Fugitive|l|hook
Vat Bubble|f|coil
The Running Colour|s|sail
Allowance|t|comb
Dart Pigeon|w|oar
Bias Wheel|d|basket
Dressmaker's Double|p|crown
Stay Kitten|q|basket
Try-on Hand|v|hook
Basting Flea|h|comb
The Fitting Witness|l|bell
Organ Pleat|u|sail
Cassock Fly|w|bell
Prayer Spool|d|coil
Fourfold Cantor|t|oar
Rucked Sheet|s|crown
Sleepless Thimble|c|basket
Ladder Stitch|p|comb
The Seam Allowance|f|hook
Funeral Bow|u|bell
Widow's Selvage|v|oar
Bridesmaid Knot|q|coil
The Hand Within|l|sail
Buttonhole Scout|h|hook
Processional Singer|t|bell
The Wrong Fitting|p|basket
""",
 props=['Button tin','Carding basket','Dye-salt crock','Pattern folio','Stay case','Hymnal box','Cot-linen hamper','Glove drawer']),
 dict(slug='03_the_listening_works',title='The Listening Works',
      thesis='Noise settles in the workers as bone. One shift grows an ear, another a hammer, until an entire foundry listens through the bodies of its staff.',
      floors=['Ear Check','Whistle Shop','Copper Mill','Dead Room','Resonance Stair','Hammer Deck','The Quiet Shift','Bell Foundation'],
      palette=['#9d7163','#e2c99e','#67bec4','#273844'],mimic='The Sound Drawer',
      cast="""
Canal Mite|c|bell
Threshold Meter|l|comb
Pocket Listener|h|crown
Chief Examiner|v|basket
Steam Otter|q|hook
Whistle Blister|f|bell
Reed Loper|p|sail
The Stopped Flute|s|comb
Copper Pinna|d|crown
Sheet Beater|l|oar
Lobed Riveter|c|coil
Mill Foreman|t|hook
Blank Disc|d|bell
Dead-Air Bat|w|basket
Baffle Girl|u|sail
The Listening Test|f|crown
Flight Counter|p|coil
Riser Cat|q|comb
Echo Toad|h|oar
Missing Octave|v|bell
Felt Hammer|l|crown
Anvil Skate|w|oar
Ringing Worm|s|hook
The Great Stapes|t|basket
Shift Whistler|p|bell
Blanket Moth|w|sail
Wristwatch|c|comb
Tinnitus Queen|u|coil
Bell Foetus|h|basket
Clapper Calf|q|oar
Bronze Cochlea|d|coil
First Impact|t|crown
Wax Breadcrumb|s|hook
Walking Receiver|p|sail
Feedback Portrait|v|bell
""",
 props=['Earplug tin','Whistle drawer','Rivet hopper','Meter case','Tuning-fork case','Felt pad bin','Lunch pail','Bell pattern chest']),
 dict(slug='04_grafts_without_stock',title='Grafts Without Stock',
      thesis='The orchard has lost the rootstock from which its trees were cut. The grafts keep growing on passing animals and gardeners, each carrying a different memory of the missing tree.',
      floors=['Root Collar','Scion Shelf','Gum Orchard','Pollen Loft','Fruit Hospital','Cider Sump','Seed Exchange','Winter Stock'],
      palette=['#9b615c','#dfd1a2','#98ad4d','#34362e'],mimic='The Nursery Bed',
      cast="""
Collar Slug|s|comb
Heel Shoot|p|hook
Root Hare|h|basket
The Unburied Graft|u|coil
Scion Wasp|w|hook
Cutting Child|v|crown
Grafting Knife|l|oar
The Blind Union|t|bell
Gum Button|d|bell
Amber Ox|q|basket
Slit Tongue|s|coil
The Weeping Row|f|sail
Pollen Thief|h|comb
Anther Kite|w|crown
Dust Collector|c|basket
The Sixth Stamen|p|oar
Canker Porter|q|hook
Cot Nurse|v|bell
Bandage Creeper|u|comb
Isolation Fruit|f|coil
Press Gosling|h|sail
Pomace Rind|d|crown
Sump Boy|l|hook
The Counterweight|t|oar
Germ Carrier|c|bell
Chaff Doe|q|sail
Broker's Pip|p|basket
The Open Packet|u|crown
Dormant Bud|v|coil
Winter Spinner|d|comb
Rime Gull|w|bell
The Root That Remembers|t|hook
Gleaner Midge|h|crown
Pollen Courier|f|bell
The Second Cutting|p|sail
""",
 props=['Rooting pot','Scion sleeve','Gum crock','Pollen sieve','Fruit carrying tray','Pomace bin','Seed strongbox','Cold-frame basket'])
]

def graft(b, family, organ, point, hand, variant, effort=0):
    """Build the cranial graft at its socket. Effort articulates the attacking organ."""
    cx,cy,cz=point
    span=.70+.11*(variant%4)
    def p(x,y,z):
        return (cx+hand*x*span,cy+y*span,cz+z*span)
    def piece(kind,x,y,z,rx,ry,rz,mat,tilt=0):
        b.part(kind,p(x,y,z),(rx*span,ry*span,rz*span),mat,tilt*hand)
    def bone(a,c,r,mat):
        b.link(p(*a),p(*c),r*span,mat)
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

MIMIC_TELLS = [
    'The handle leans into the approaching hand.',
    'One side of the rim presses down as though holding its breath.',
    'A bead wells up at the front clasp and rolls uphill.',
    'The lower edge creeps a finger-width out from beneath the upper one.',
    'The rear corner lifts and taps the floor twice.',
    'The front eye follows the visitor while both fingertips brace.',
    'The two sides spread slightly when a footfall lands.',
    'The shell rocks slowly and stops with one corner aloft.',
]

# Postures are keyed per individual in the cast table. The degrees of flexion
# deliberately vary within the shared biped, even for two people with the same graft.
FRAMES = {
 'p': ('stride',1.80,.83,'a long-legged walker with one high hip','Each step crosses the other foot’s track. The long heel stops before the short one.'),
 'c': ('kneel',1.55,1.08,'a low, kneeling figure carrying its weight on one thigh','It shuffles a knee forward, puts its weight on that shin and lifts the opposite heel.'),
 's': ('stoop',1.66,.77,'a lean figure bent from the waist','It takes a short flat-footed step and lets its hanging arms swing through a beat late.'),
 'w': ('stalk',1.75,.72,'a narrow, long-armed figure standing on its toes','Its toes touch first. The rear leg straightens and the heel rises before it takes its weight.'),
 'q': ('brace',1.76,1.18,'a broad-backed worker with a low centre of gravity','It sidesteps with its knees apart, sliding the near foot before the far foot can follow.'),
 'h': ('stalk',1.48,.78,'a slight runner with high, loose elbows','It skips across the lane on one foot, taps the other toe and briefly comes square.'),
 't': ('brace',1.94,.97,'a tall warder with the stance of someone hauling a rope','It drives off the inside edge of one heel and resets both boots wide apart.'),
 'd': ('sway',1.59,1.10,'a round-shouldered figure leaning off one hip','It turns its pelvis first and swings the outside leg around the planted boot.'),
 'v': ('sway',1.81,.88,'a narrow upright torso above two flexed legs','The pelvis glides over the planted foot. The chest stays level until the other knee lifts.'),
 'l': ('stride',1.89,.76,'a tall, lightly built figure with long forearms','It reaches an elbow ahead while the opposite long leg folds into the next step.'),
 'u': ('stoop',1.78,1.03,'a broad person bowed as if under an invisible load','It bows through the waist, takes two scuffing steps and briefly straightens enough to turn.'),
 'f': ('sway',1.72,.80,'a fine-boned walker with a pronounced backward lean','It rocks back on one heel, opens the opposite knee and crosses the free foot in front.')
}
REFERENCE={
 'stride':'Dungeon Master, Mummy. Its deliberate upright advance becomes a lopsided walking rhythm that gives away the striking side.',
 'stoop':'Bloodborne, Brick Troll. The heavy forward carriage becomes a fold through the waist, opening a sightline to the dorsal graft.',
 'brace':'Dungeon Master, Stone Golem. Its planted weight becomes a two-foot brace that the player can read before the upper body commits.',
 'kneel':'Bloodborne, Snatcher. Its low, gathering posture becomes an asymmetrical kneeling shuffle with a visibly loaded rear foot.',
 'stalk':'Dungeon Master, Skeleton. Its spare, quick outline becomes a narrow biped whose weight transfers visibly from ankle to ankle.',
 'sway':'Bloodborne, Church Servant. Its unhurried upright approach becomes a pendulum-like lateral weight shift before the graft acts.'
}
NOTES = [
 """At a painted draught mark one hand goes to the coiled gill.
The long gum teeth nearly touch the drain when the sailor stoops.
It holds its larger shoulder clear of the keel blocks at every turn.
The widow’s left fist pulls her dorsal sail taut like a sheet.
The pot-cheek tilts up as if it could feel a net snag overhead.
It sways between the pegs and raises its jaw hook above each one.
One hand turns over at every step like a winding reel.
The valve crown draws tight when her boots interrupt the net shadow.
Both elbows flare for a jump between two crescents of chalk.
It cups a hand to the pearl-lined collar to hear its own footfall.
One hand balances the folded dorsal fin just above the lime.
The heavy cheek sways across the sternum as the diver squares up.
It holds the paddle shoulder flat to slide along the chart cabinet.
The surveyor misses one step each time its tall jaw hook brushes a door.
The coil taps a knuckle held up beside the temple.
Three careful heel taps follow a pause to take the depth.
It hooks two fingertips into the gate seam to push itself up.
A hand tests each valve before the body rolls onto the next foot.
The jaw hook points into the valve-wheel opening before it sidesteps.
The boatman’s free hand traces a counterweight line down one thigh.
It holds the valve crown still with a palm on the topmost step.
The carrier bows until its rake clears the lintel above the pearl stair.
It holds two fingers to the throat while counting the steps down.
The pearl diver trails a wet fingertip over its outermost temple coil.
The dorsal sail swings around to brake a sideways step.
The mate carries a lowered shoulder as though bearing an invisible oarlock.
The cheek hook taps each timber one square ahead of its feet.
The weather clerk raises an elbow and turns the crown toward the swell.
The pearl throat stays level even while the scavenger kneels in silt.
One finger hooks inside the cheek basket to lift it clear of the dust.
It sets its free hand on the opposite knee before turning on its heel.
The bent sounding-master peers along the coil as though sighting a horizon.
At every threshold this travelling scout measures the width with two hands.
The roaming caller raises one forearm along its sail to hail the next deck.
Its mirror-copy of the viewer smooths the shell crown an instant too late.""",
 """It stumbles when the eyelet catches the stair rail.
The bobbin-hand reaches down to lift the cuff before each threshold.
The runner presses one palm to its temple before the first hop.
The mourner gathers a trailing corner in a fist as she mounts the stairs.
It brushes the nap in the direction its teeth lean.
The old carder steps as though the shuttle were passing underfoot.
It pulls the skin at its neck to flatten the stocking-shaped ears.
The basket cheek bulges when it leans through a hanging fleece.
The dyer stoops to sample the water with its eyelet throat.
It raises its off wrist and lets a single blue drop fall at each turn.
The loose temple thread wags against the wrist as it sways.
Its free hand checks the train for snags each time it bends.
The kneeling tailor runs two fingers along an invisible chalk line.
The cloth cutter follows the shuttle shoulder through a small, tight turn.
The fitter cups its cheek in one hand before turning the other hip.
The clerk presses two earlobes flat before copying a customer's shoulders.
A hand stays behind the cheek cage as it edges between fitting screens.
It smooths the cloth dead flat ahead of each creeping step.
It pauses with one heel raised to free a caught lip needle.
The fitter holds both elbows wide so the eyelet can see the room.
It raises one stay to pass beneath the rail and slackens it again.
The attendant inclines its whole head to point the eyelet at a pew.
The spinner turns its upper body around a deliberately planted heel.
The conductor holds the quiet hand up until the shuttle has settled.
The back folds down as though slipping beneath a hanging sheet.
One hand sorts the cheek stays while the patient shuffles on one knee.
It raises each knee over an invisible cord stretched across the aisle.
The orderly sways between beds with its hooked hand at mattress height.
The bowed figure ducks until the open throat faces the floor.
The shuttle barely brushes the ground on the outer edge of each step.
Its thumb lifts the loose end of the coil every time the knee flexes.
The long elbow leads each step as the train drags across the aisle.
The travelling scout raises its hooked cuff to feel the door's latch.
The roaming cantor rests a hand on the eyelet until a door answers.
The mirror copy imitates the visitor's shrug while the cheek stays gape.""",
 """The cleaner presses two fingers beneath the hearing collar as it kneels.
It counts each raised threshold with a small movement of the palate.
The ears close flat overhead before both feet leave the floor.
The examiner steadies the cheek cage with one hand while the other listens through the wall.
The jaw spur skims the pipes while the engineer side-steps a valve.
It rocks at the whistle's pitch with the collar lifted off the sternum.
A bony thumb follows the edge of the listening membrane through a turn.
The worker bows until the palate prongs sound against a pipe.
It brushes metal dust from the ear crown as the outside leg swings round.
The sheet beater reaches ahead with the narrow side of the soundboard.
The kneeling riveter taps its temple coil against a low anvil.
The foreman checks a fastener with the tip of its chin hook.
The drum inspector holds its breath while the rear boot catches up.
It draws its cage close to one shoulder to clear a baffle.
The muffler bends low to slide the listening sail under the felt.
The attendant spreads both hands and waits for every ear to settle.
One heel counts off a tread while the free hand winds the coil.
The fitter’s prongs ring once when both knees come square.
One hand steadies the soundboard to keep it clear of the stair post.
The inspector cups a hand behind the drum each time a note returns.
It brings the long forearm level with the ear crown on every pivot.
The soundboard twists edge-on when the worker squeezes between anvils.
It crouches far enough to touch the jaw spur against a floor rivet.
The great operator widens its stance as the cheek drum fills the cage.
The late worker turns its throat collar square to each empty bench.
It gathers the listening sail against its ribs when the shift bell stops.
The kneeling inspector marks six beats against the inside of its wrist.
The listener presses its coil to a door before leaning over the latch.
The little bell tender holds both elbows around its caged cheek.
The broad worker turns the soundboard aside to clear the clapper.
Its outer heel scratches a circle as the cochlea slews round.
It waits for the smallest ear to lie still before taking another step.
This roaming scout puts the jaw hook to a threshold to hear the room beyond.
This roaming caller opens a listening sail toward the next occupied doorway.
At each mirror the operator repeats the visitor's shoulder tilt a beat late.""",
 """The picker bows low enough to comb dry soil with its teeth.
One forearm brushes away a thorn's shadow before the long heel comes down.
It cups its fruit cheek and balances a moment between two hops.
The bowed gardener pulls its forward hand back when the temple spiral catches light.
It turns its chin for each tag dangling from the scion shelf.
The pruner spreads the sepals with a thumb to read a label.
It turns the paddle wrist edge-on between the stacked scions.
The keeper plants its feet around a stump and inclines its open blossom.
It rocks on its heel as a bead of gum stretches beneath the blossom.
The porter holds a palm under the caged fruit on every lateral step.
The worker turns its temple slowly to free a sap thread from the cheek.
A planted hand presses the dorsal leaf against its ribs in a headwind.
The scout's toes make a comma in the fallen pollen after a skip.
The gardener fans its head of sepals until the floor dust moves.
The kneeling picker looks through the broken squares of the cheek lattice.
The pollen tester carries its paddle wrist above the stamens.
The bearer lifts its chin away from the heavy hooked graft at the turn.
It holds one finger inside the blossom while passing a sickbed.
The orderly bends far enough to draw the gum roots across a cot rail.
Its swaying shoulders leave the temple coil almost still in the air.
It folds the skin leaf into one elbow before stepping over the press.
The outside heel drags and the pollen crown dusts the press apron.
The forearm sticks to the wall briefly as the chin hook pulls free.
The keeper opens both knees under the load of the paddle wrist.
The sampler tests the floor with a flat palm before it rises from one knee.
It leans sideways to fold the leaf under the seed exchange counter.
The cheek nods against an open palm when it bows to a buyer.
The keeper raises its whorl of sepals from a deep bow over the seed drawers.
The winter worker's thumb plucks a fleck of frost from the spiral.
It circles on its heel while the long root teeth scratch the frost.
The pruner tips the blossom away from the wind as it takes a short step.
The bent-fingered gardener plants both boots before the hooked chin lifts.
At doorways the roaming gatherer checks its petal cap for fallen seeds.
The roaming courier cups its bloom between both palms to call into a stairwell.
A gardener at the mirror copies the visitor until the leaf unfolds on the wrong side."""
]

SITES=[
 dict(crown='head',hook='shoulder',bell='jaw',sail='back',basket='jaw',oar='shoulder',coil='head',comb='jaw'),
 dict(crown='head',hook='hand',bell='jaw',sail='back',basket='jaw',oar='hand',coil='head',comb='jaw'),
 dict(crown='head',hook='jaw',bell='chest',sail='back',basket='jaw',oar='shoulder',coil='head',comb='jaw'),
 dict(crown='head',hook='jaw',bell='jaw',sail='back',basket='jaw',oar='hand',coil='head',comb='jaw')
]
DRESS=[
 ['a sloping collar of rib-grown shell plates','a ballast sash of sealed pearl bladders','a stern apron of overlapping keel scales','a split oilskin mantle grown across the shoulders','a heavy sleeve of barnacle cups','a ribbed diving corslet','a hip-borne net of ossified cord','a row of sounding weights hanging from the spine'],
 ['a ruff of folded flesh petals','an asymmetric overgown of long tapering strips','a tight row of whalebone stays growing out of the sternum','a split funeral train hung from the sacrum','a cap of knotted loops across the nape','a scalloped pelerine of living cloth','a pelvic bustle of pleated muscle','a shoulder stole stitched into an arm'],
 ['a harness of tuning bars across the chest','a chain of drum collars laid down the spine','a pair of oversized membrane pauldrons','a leather-like apron pressed into the waist','three resonant ribs bowed outside one flank','a crimped listening hood over the back of the head','a line of exciter hammers at the hip','an instrument harness slung across the back'],
 ['a collar of buds along the shoulderline','an asymmetric grafting apron of bark scales','a split pith skirt with exposed pale fibres','a trellis of red roots trained across the back','a short poncho of lobed cotyledons','a belt of dormant seedpods','a bark sleeve with new root tips growing from the elbow','a high crown of branched graft twigs']
]

def along(p,q,u):
    return tuple(a+(b-a)*u for a,b in zip(p,q))


def wardrobe(family,pattern,k,side):
    """Grow a recognisable work garment out of one anatomical region."""
    b=Body()
    c,p,s,back,sk=k['chest'],k['pelvis'],k['shoulder'],k['back'],k['head']
    w=abs(s[0]-c[0])
    def at(pos,x,y,z):return (pos[0]+x,pos[1]+y,pos[2]+z)
    def bead(pos,r,m=0,tilt=0):b.joint(pos,r,m,tilt)
    def row(pos,number,span,drop,kind='egg',mat=1):
        for i in range(number):
            t=2*i/(number-1)-1
            q=at(pos,t*span,-t*t*drop,.025*(1-t*t))
            b.part(kind,q,(.038 if number>7 else .055,.074,.035),mat if i%3 else 2,-t*28)
    if family==0:
        if pattern in (0,2,3,5):
            n={0:2,2:4,3:3,5:4}[pattern]
            for j in range(n):
                y={0:c[1],2:p[1]-.02,3:s[1],5:c[1]-.04}[pattern]
                root=(c[0],y-.050*j,c[2]-.01 if pattern!=2 else p[2]+.115)
                for i in (-2,-1,0,1,2):
                    bead(at(root,i*(w*.42),.016*i*side,-abs(i)*.021),
                         (.059,.085 if pattern!=2 else .13,.046),1 if (i+j)%3 else 0,i*12)
            if pattern==3:
                for sign in (-1,1):
                    bead(at(back,sign*w*.62,-.13,-.04),(.13,.25,.057),0,sign*-15)
        elif pattern==1:
            for j in range(8):
                t=j/7;root=along(s,k['offhip'],t)
                bead(at(root,0,.03,.085),(.05,.074,.046),1 if j%3 else 2,-side*21)
        elif pattern==4:
            for j in range(6):
                root=along(s,k['elbow'],j/5)
                for sign in (-1,1):
                    b.part('ring',at(root,sign*.044,.014,.025),(.041,.045,.02),1,sign*15)
        elif pattern==6:
            for n in range(5):
                x=(n-2)*.064
                b.link(at(p,x,.03,.12),at(p,x+.06,-.27,.10),.011,1)
                b.link(at(p,x+.06,.03,.12),at(p,x,-.27,.10),.011,1)
        else:
            for j in range(4):
                t=j/3
                root=along(back,p,t)
                b.link(at(root,0,.03,-.12),at(root,.068*side,-.16,-.16),.017,0)
                bead(at(root,.07*side,-.18,-.16),(.055,.078,.050),1)
    if family==1:
        if pattern in (0,5):
            row(at(c,0,.125,-.028),9,w*1.35,.075,mat=0)
            for i in range(-3,4):
                bead(at(back,i*.067,-abs(i)*.016,-.016),(.049,.18 if pattern==5 else .076,.036),2,i*10)
        elif pattern in (1,3,6):
            pos=back if pattern==1 else p
            for i in range(7):
                t=(i-3)/3
                length=(.275 if pattern==1 else .185)*(1+.28*t*side)
                if pattern==3:length*=1.33
                bead(at(pos,t*w*.89,-length*.80,-.09),(.062 if pattern!=6 else .08,length,.087 if pattern==6 else .043),0,i*3-11)
                bead(at(pos,t*w*.92,-length*1.12,-.122),(.018,length*.73,.022),2,i*3-11)
        elif pattern==2:
            for i in range(-3,4):
                b.link(at(c,i*.049,.084,-.014),at(p,i*.038,.02,.095),.018,1)
        elif pattern==4:
            for i in range(-2,3):
                b.part('ring',at(sk,i*.047,.06,-.07),(.045,.07,.029),2,-i*12)
        else:
            for j in range(7):
                root=along(s,k['elbow'],j/6)
                bead(at(root,-side*.018,0,-.045),(.088,.063,.050),0,-side*38)
                b.link(at(root,-side*.075,-.01,.018),at(root,-side*.047,.031,.034),.011,1)
    if family==2:
        if pattern in (0,6):
            pos=c if pattern==0 else p
            for i in range(-3,4):
                x=i*w*.25
                head=at(pos,x,.087 if pattern==0 else -.066,.025 if pattern==0 else .13)
                end=at(head,.027*side,-.19-.018*(i+3),0)
                b.link(head,end,.017,1)
                bead(end,(.028,.051,.030),2)
        elif pattern==1:
            for i in range(5):
                pos=along(back,p,i*.19)
                b.part('ring',at(pos,0,0,-.10),(.093-i*.008,.060,.036),2)
        elif pattern==2:
            for pos in (s,k['offshoulder']):
                bead(at(pos,0,.034,0),(.137,.069,.14),2)
                b.part('ring',at(pos,0,.041,.070),(.115,.065,.028),1)
        elif pattern==3:
            bead(at(p,0,-.12,.10),(.165,.23,.043),3,side*5)
            row(at(p,0,.038,.12),7,.15,.035,mat=2)
        elif pattern==4:
            for j in range(3):
                high=at(c,side*.11,-.045*j,0)
                edge=at(c,side*(w+.085),-.03-.046*j,-.05)
                low=at(back,side*.06,-.08-.04*j,-.035)
                b.link(high,edge,.025,1);b.link(edge,low,.024,2)
        elif pattern==5:
            for i in range(5):
                bead(at(sk,(i-2)*.042,.029,-.067),(.035,.104,.044),3 if i%2 else 2,i*8-16)
        else:
            for j in range(4):
                b.link(at(back,side*(w*.56),.04-j*.08,-.08),at(back,-side*w,-.19-j*.06,-.085),.027,1)
    if family==3:
        if pattern in (0,4):
            for i in range(9):
                t=(i-4)/4
                root=at(c,t*w,.088-abs(t)*.04,-.026)
                bead(root,(.048,.074 if pattern==0 else .132,.041),2 if i%3 else 0,-t*40)
                bead(at(root,0,.047,-.045),(.03,.046,.026),1)
        elif pattern in (1,2):
            for i in (-2,-1,0,1,2):
                for j in range(3):
                    a=at(p,i*w*.30,-.025-.085*j,.109-(i*i)*.011)
                    bead(a,(.053,.11,.029),0 if j%2 else 1,i*5)
                    b.link(at(a,-.008,-.020,.025),at(a,.017,-.115,.015),.013,2)
        elif pattern==3:
            for j in range(5):
                x=(j-2)*.065
                b.link(at(back,x,.13,-.025),at(p,-x,-.03,-.105),.019,1 if j%2 else 0)
                bead(at(back,x,.135,-.045),(.025,.073,.03),2,j*12-18)
        elif pattern==5:
            for i in range(8):
                a=i*math.tau/8
                bead(at(p,math.cos(a)*w,-.036,math.sin(a)*.12),(.047,.100,.042),2 if i%2 else 1,29*math.cos(a))
        elif pattern==6:
            for j in range(7):
                loc=along(s,k['hand'],j/8)
                bead(at(loc,side*.035,0,.002),(.047,.080,.047),1 if j%3 else 2,-side*12)
            for j in range(3):
                root=at(k['elbow'],side*.05,0,-.03)
                b.link(root,at(root,side*(.04+j*.028),-.10+j*.03,-.05),.013,2)
        else:
            for i in (-1,0,1):
                root=at(sk,i*.04,.07,-.04)
                a=at(root,i*.093,.13,-.03)
                b.link(root,a,.022,1)
                for j in (-1,1):b.link(a,at(a,j*.047,.075,-.015),.013,2)
    return b.parts


def look(family, gait, organ, i, pose='idle'):
    stance,height,bulk,_,_ = FRAMES[gait]
    height*= (.90,.98,1.01,1.10)[i%4] if i<32 else (.88,1.09,1.)[i-32]
    bulk*=.94+.031*((i//4+family)%5)
    side=-1 if (i//2+family)%2 else 1
    parts,k=figure(height=height,bulk=bulk,stance=stance,pose=pose,side=side,seed=family*43+i)
    parts+=wardrobe(family,dress_code(family,i),k,side)
    attach=SITES[family][organ]
    socket=k[attach]
    if attach=='jaw':socket=(socket[0],socket[1]-.005,socket[2]+.03)
    b=Body()
    effort={'tell':-.65,'strike':1.4,'recover':-.13}.get(pose,0)
    graft(b,family,organ,socket,side,i,effort)
    if i==34:
        # A soft second profile is fixed half a palm behind the real face.
        h=k['head']
        b.part('skull',(h[0]+side*.07,h[1]+.016,h[2]-.06),(.081,.096,.068),1,-side*9)
        b.joint((h[0]+side*.10,h[1]+.025,h[2]-.008),(.023,.011,.014),3)
    return parts+finish(b,1)


def dress_code(family,i):
    # The first floor's signature costumes carry the long mantles/cages pictured in the paintings.
    if i==3:return (3,3,2,3)[family]
    return (3*(i%4)+i//4+family)%8


def mimic(family,i):
    shell=disguise(family,i)
    # Reveal pose: shrink the shell around the kneeling hips. Its upper half
    # swings forward as one piece, making room for the shoulders and hands.
    side=-1 if i%2 else 1
    body,k=figure(height=.95+(family*.025),bulk=.94,stance='kneel',pose='tell',side=side,seed=family*8+i)
    for part in shell:
        part[3]+=.035
        if part[2]>.29:
            part[3]+=(part[2]-.29)*.65
        part[3]+=.055
    b=Body()
    for key in ('hip','offhip'):
        x,y,z=k[key]
        b.link((x,y,z),(x*1.9,.13,z-.13),.04,0)
    body+=wardrobe(family,(i+family)%8,k,side)
    return shell+body+finish(b,1)


MOTION=[
 (['Heel plants','Hip clears keel','Trailing boot lifts'],['Draw the sheet','Batten broadside','Reef the sail']),
 (['Heel anchors','Hem passes knee','Back foot lifts'],['Train gathers','Broadside flare','Pleats close']),
 (['Near heel down','Torso sways','Far knee clears'],['Cheek draws in','Tympanum strikes','Cage releases']),
 (['Gardener plants','Pelvis passes','Rear heel rises'],['Sap gathers','Spiral strikes','Coil recoils'])
]

def build(family,study):
    cast=[line.split('|') for line in study['cast'].strip().splitlines()]
    observations=NOTES[family].splitlines()
    assert len(cast)==len(observations)==35
    forms=[]
    organs={key:(shape,attack) for key,shape,attack in ORGANS[family]}
    for i,((name,gait,organ),observation) in enumerate(zip(cast,observations)):
        stance,_,_,body,gait_text=FRAMES[gait]
        shape,attack=organs[organ]
        costume=DRESS[family][dress_code(family,i)]
        shape=f'{body.capitalize()} wears {costume}. The body has grown {shape}.'
        lead={'stride':'Watch the leading elbow.','sway':'The hip rolls over the planted boot.',
              'kneel':'The rear knee presses into the ground.','brace':'The far heel sets hard against the tile.',
              'stoop':'The bent spine straightens a little.','stalk':'The forward heel rises.'}[stance]
        if i==34:
            shape+=' A second pale profile sits half a palm behind the face.'
            lead='At the mirror the copy answers the visitor’s last gesture one beat late.'
        elif i==33:
            lead='Its held call announces the room it will enter before it can join an exchange.'
        elif i==32:
            lead='The scout crosses the threshold alone to test the near lane.'
        # Each performer uses its own footwork to deliver the shared family graft.
        direction={'p':'The leading heel fixes the reach.','c':'The player can move around the grounded knee.',
         's':'The spine folds forward on the last beat.','w':'Both toes stay planted through the follow-through.',
         'q':'The sideways footwork leaves a lane on the trailing side.','h':'The runner releases on landing.',
         't':'The wide boots stay fixed once the hands rise.','d':'Its outside leg swings wide on the finish.',
         'v':'Attack range follows the swaying hip.','l':'The long front elbow leads the working side.',
         'u':'The player can read the attack across the sloping shoulders.','f':'It shifts from heel to toe at release.'}[gait]
        forms.append(dict(name=name,shape=shape,move=f'{gait_text} {observation}',attack=lead+' '+attack+' '+direction,
                          reference=REFERENCE[stance],parts=look(family,gait,organ,i)))
    for i,prop in enumerate(study['props']):
        tell=MIMIC_TELLS[i]
        if i==0 and SHELLS[family][i] not in ('basket','cage','case','pail'):
            tell='The front catch leans toward the approaching hand.'
        thing=SHELL_DESCRIPTIONS[SHELLS[family][i]]
        dress=DRESS[family][(i+family)%8]
        openings=[
          'The shoulders rise under the closure and both arms scoop forward. Its chest stays exposed while the hands find the rim again.',
          'The tucked elbow rocks the rim, then the figure rises and sweeps a forearm sideways. Its opposite cheek turns into reach.',
          'A bead of fluid draws back into the clasp. The knees straighten and the open palm lunges forward. Aim at the soft hip hinge on recovery.',
          'The lower lip slides out on one knee. The figure lunges after it and folds over its own leading hand.',
          'The rear corner lifts twice as the heel braces. Block the crossing arm and answer at the chest while the shell settles.',
          'The figure peers over the edge with one eye, sinks, then comes up with a shoulder bash. It has to free the shoulder before retreating.',
          'Both thumbs spread the rim and the open hands thrust past it. Its bowed head is framed between the retreating forearms.',
          'One corner hangs in the air as the body rolls onto its front knee. The following lateral hook leaves its hip hinge facing the aisle.'
        ]
        forms.append(dict(name=f"{study['mimic']} — {prop}",shape=f'{prop} disguises the mimic as {thing}. A folded humanoid wearing {dress} emerges at the seam. Two tendons tie its hips to the shell.',
           move='Before reveal the clasp inches forward and the far corner follows. On opening, the rear knee supports the shell while both human shoulders rise clear of the rim. '+tell,
           attack=openings[i],reference='Dungeon Master, Stone Golem. An apparently inert object turns and shows its weight. This figure unfolds at the hips and reveals the hands working the container.',
           parts=mimic(family,i)))
    _,gait,organ=cast[3]
    motion=dict(form=3,
                gait=[dict(label=label,parts=look(family,gait,organ,3,pose))
                      for label,pose in zip(MOTION[family][0],('plant','pass','lift'))],
                attack=[dict(label=label,parts=look(family,gait,organ,3,pose))
                        for label,pose in zip(MOTION[family][1],('tell','strike','recover'))])
    return dict(title=study['title'],thesis=study['thesis'],palette=study['palette'],floors=study['floors'],
                mimic=study['mimic'],forms=forms,motion_study=motion)

if __name__=='__main__':
    for number,study in enumerate(SETS):
        data=build(number,study)
        path=Path(__file__).with_name(study['slug']+'.json')
        path.write_text(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n')
        print(path.name,len(data['forms']))
