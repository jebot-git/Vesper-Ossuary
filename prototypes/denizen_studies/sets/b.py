"""Generate the quarry, circus, polar and residential anatomical studies."""
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent


class Body:
    def __init__(self):
        self.parts = []

    def part(self, kind, x, y, z, rx, ry, rz, mat, tilt=0):
        self.parts.append([kind, *[round(v, 4) for v in (x, y, z, rx, ry, rz)], mat, tilt])

    def tendon(self, x1, y1, x2, y2, z, radius, mat=0):
        length = math.hypot(x2-x1, y2-y1)
        tilt = -math.degrees(math.atan2(x2-x1, y2-y1))
        self.part("egg", (x1+x2)/2, (y1+y2)/2, z, radius, length/2+radius*.4,
                  radius*.88, mat, round(tilt, 1))

    def scaled(self, width, height, depth):
        return [[kind, round(x*width,4), round(y*height,4), round(z*depth,4),
                 round(a*width,4), round(b*height,4), round(c*depth,4), mat, tilt]
                for kind,x,y,z,a,b,c,mat,tilt in self.parts]


# Body plans determine support and gait. The returned point is the organ root.
def carrier(body, plan):
    p, t = body.part, body.tendon
    if plan == 'tripod':
        p('egg',0,.86,0,.26,.31,.33,0,12)
        for x,z in [(-.39,.14),(.49,.16),(-.12,-.36)]:
            t(0,.82,x,.12,z,.086,1)
            p('egg',x,.085,z+.03,.135,.083,.15,0,-12)
        return (.10,1.05,.16)
    if plan == 'crawler':
        p('egg',0,.31,-.06,.27,.25,.53,0)
        for i,z in enumerate([-.39,-.08,.24]):
            for side in (-1,1):
                reach=(.46+.045*i)*side
                t(side*.17,.32,reach,.22,z,.07,1)
                t(reach,.22,reach+.05*side,.065,z,.056)
        return (.04,.43,.27)
    if plan == 'kite':
        for s in (-1,1):
            p('egg',s*.34,1.20,0,.43,.09,.38,0,s*21)
            t(s*.05,1.20,s*.68,1.42,.09,.036,1)
        p('egg',-.02,1.09,-.03,.16,.25,.40,0,-12)
        p('cone',-.08,.79,-.28,.09,.28,.10,1,168)
        return (0,1.25,.25)
    if plan == 'coil':
        for i in range(13):
            a=i*.47
            taper=.10+.008*i
            p('egg',math.cos(a)*(.41-.012*i),.14+.047*i,math.sin(a)*.37,
              taper,.135,taper*1.35,0,round(16*math.cos(a)))
        return (.17,.79,-.12)
    if plan == 'stilt':
        p('egg',-.08,1.13,-.04,.23,.38,.20,0,11)
        for s,y,z in [(-1,.50,-.09),(1,.58,.12)]:
            t(s*.10,1.04,s*.28,y,z,.082,1)
            t(s*.28,y,s*.20,.09,z-.05,.057,0)
            p('egg',s*.20,.065,z+.065,.10,.060,.18,1)
        return (-.03,1.39,.09)
    if plan == 'palm':
        p('egg',.01,.35,.01,.40,.25,.29,0,-6)
        for i in range(5):
            x=(i-2)*.145
            t(x,.29,x*1.55,.09,.18-abs(x)*.20,.072,0)
            p('egg',x*1.55,.076,.24-abs(x)*.19,.069,.060,.18,1)
        p('egg',-.14,.30,-.31,.16,.15,.25,0)
        return (.09,.51,-.015)
    if plan == 'bow':
        for s in (-1,1):
            t(s*.42,.10,s*.32,.81,-.03,.115,1)
            t(s*.32,.81,-.04,1.04,0,.15)
            p('egg',s*.42,.09,.05,.15,.085,.20,0)
        p('egg',0,1.00,-.05,.19,.19,.27,0)
        return (.04,1.07,.15)
    if plan == 'sledge':
        for s in (-1,1):
            p('egg',s*.23,.115,-.04,.108,.11,.63,1)
            t(s*.23,.18,s*.13,.47,.02,.09)
        p('egg',0,.46,0,.34,.27,.48,0,-8)
        return (-.03,.66,.26)
    if plan == 'wheel':
        p('ring',.01,.44,-.06,.42,.43,.16,1)
        p('egg',-.07,.60,-.16,.19,.25,.23,0,23)
        p('egg',.27,.20,.10,.105,.17,.12,0,-28)
        return (-.09,.77,.13)
    if plan == 'knuckle':
        p('egg',-.05,.73,-.03,.32,.32,.31,0,14)
        for s,r,z in [(-1,.58,.09),(1,.39,-.06)]:
            t(s*.15,.78,s*r,.48,z,.12)
            t(s*r,.48,s*(r-.04),.13,z,.096,1)
            p('egg',s*(r-.04),.115,z+.09,.15,.108,.16,0)
        p('egg',.03,.28,-.35,.17,.17,.32,0,-20)
        return (.015,.96,.16)
    raise ValueError(plan)


PLAN_SHAPES = {
    'tripod':'Three separated socket-feet surround a hanging pelvis.',
    'crawler':'Three pairs of elbow-hooks support a low, longitudinal belly.',
    'kite':'Thin flank membranes span two raised spars above a trailing coccyx.',
    'coil':'A graduated coil of muscular vertebrae winds up from the floor.',
    'stilt':'Offset leg bones carry a narrow upright trunk above hooked feet.',
    'palm':'A broad palm walks on five splayed digits with the wrist trailing behind.',
    'bow':'Two curved load-bearing limbs leave daylight below the upper body.',
    'sledge':'Parallel calcified runners carry the belly clear of the ground.',
    'wheel':'A looping pelvic bone bears the rump on its rim.',
    'knuckle':'Unequal knuckle-arms and a trailing hip form a leaning tripod.',
}
REFS = {
    'tripod':'Dungeon Master, Giggler. Its darting changes of bearing become a three-point pivot.',
    'crawler':'Bloodborne, Carrion Crow. The low drag becomes a sequence of separate contact points.',
    'kite':'Dungeon Master, Giant Wasp. The readable hovering silhouette becomes a suspended torso.',
    'coil':'Dungeon Master, Couatl. The long body becomes a coil that visibly stores its next movement.',
    'stilt':'Bloodborne, Church Giant. Its slow weight transfer becomes an exposed two-stage leg action.',
    'palm':'Dungeon Master, Giant Scorpion. Its low splay becomes a hand that walks on separated digits.',
    'bow':'Bloodborne, Cleric Beast. The high shoulder arc becomes a bridge with open space underneath.',
    'sledge':'Dungeon Master, Rockpile. A squat mass skims on narrow parallel supports.',
    'wheel':'Bloodborne, Wheelchair Mob. The profile of a wheel becomes a load-bearing pelvic loop.',
    'knuckle':'Bloodborne, Cleric Beast. Unequal arm mass produces a visible change of load before contact.',
}


# Organ families are local to each alternative world. The carrier supplies the
# gait; each organ grows out of that carrier at a different named attachment.
def organ(body, design, root, side):
    x,y,z=root
    def add(k,dx,dy,dz,a,b,c,m,r=0):
        body.part(k,x+dx*side,y+dy,z+dz,a,b,c,m,r*side)
    def cord(xa,ya,xb,yb,dz,r,m=0):
        body.tendon(x+xa*side,y+ya,x+xb*side,y+yb,z+dz,r,m)
    if design=='geode':
        add('ring',0,.13,.07,.28,.29,.145,1,12)
        for i in range(5):
            angle=i*math.pi/2.5
            add('cone',math.sin(angle)*.19,.14+math.cos(angle)*.17,.16,.055,.095,.07,2,round(-math.degrees(angle)+180))
        add('egg',.17,.12,-.12,.13,.22,.20,0)
    elif design=='fault':
        for i in range(5):
            add('box',-.20+i*.095,.035+i*.036,.045,.080,.24-.018*i,.16,1,-17+i*3)
            add('egg',-.20+i*.095,-.11+i*.036,.12,.059,.095,.085,2)
    elif design=='pick':
        cord(0,0,.12,.35,0,.11)
        cord(.12,.35,.38,.44,0,.078,1)
        add('cone',.49,.42,.02,.075,.19,.068,1,-101)
        add('egg',-.11,.13,.07,.12,.18,.15,2)
    elif design=='lens':
        add('ring',0,.14,.08,.23,.19,.16,1)
        add('egg',0,.14,.21,.17,.115,.051,2)
        add('egg',.05,.14,.26,.03,.085,.018,3)
        for i in range(3): add('box',-.16+i*.14,.16,-.16,.045,.12,.18,1,-12)
    elif design=='column':
        for i in range(5):
            add('box',.027*i,.02+i*.105,0,.145+.014*(i%2),.062,.17,1,-5+i*2)
            add('egg',.16+.027*i,.03+i*.105,.05,.056,.065,.09,2)
    elif design=='fan':
        for i in range(7):
            a=(i-2.5)*.24
            add('box',math.sin(a)*.24,.15+math.cos(a)*.15,.016*i,.046,.255,.088,1,round(-math.degrees(a)))
        add('egg',0,.06,.105,.16,.095,.11,2)
    elif design=='plumb':
        cord(-.04,-.04,-.07,.39,0,.063,1)
        cord(-.07,.39,.27,.34,0,.056,1)
        cord(.27,.34,.30,.13,0,.036)
        add('cone',.30,.075,.03,.13,.17,.12,2,180)
    elif design=='seam':
        for s in (-1,1):
            add('egg',s*.14,.14,.05,.10,.24,.14,1,s*-24)
            for i in range(3): add('cone',s*(.045+i*.021),.034+i*.088,.13,.031,.064,.043,2,s*83)
    elif design=='hoop':
        add('ring',.06,.27,0,.35,.39,.056,1,-17)
        add('egg',-.12,.13,.04,.12,.20,.105,2,24)
        cord(0,0,.19,.07,0,.045)
    elif design=='ribbon':
        for i in range(9):
            add('egg',.048*i,.14+.102*math.sin(i*.75),-.025*i,.103,.071,.036,2,round(33*math.cos(i*.75)))
        add('egg',-.03,.15,.065,.135,.16,.11,0)
    elif design=='pins':
        for i in range(3):
            add('egg',(i-1)*.172,.22-.04*i,0,.07,.245,.075,1,(i-1)*-20)
            add('egg',(i-1)*.22,.44-.04*i,.015,.085,.09,.08,2)
        add('egg',0,.04,0,.20,.10,.14,0)
    elif design=='mask':
        add('egg',.07,.17,.06,.22,.25,.10,1,-14)
        add('egg',.02,.21,.147,.05,.041,.018,3)
        add('egg',.17,.24,.14,.027,.067,.018,3)
        add('egg',.24,.16,-.05,.096,.17,.12,2,-32)
    elif design=='tent':
        for s in (-1,1): add('cone',s*.15,.14,0,.29,.25,.21,0,s*18)
        for i in range(4): add('egg',-.26+i*.17,.010,.14,.065,.137,.052,2,(-1)**i*12)
        add('cone',.04,.48,-.02,.044,.16,.04,1,-9)
    elif design=='drum':
        add('egg',0,.12,.09,.28,.25,.19,2)
        add('ring',0,.12,.205,.29,.265,.06,1)
        cord(-.23,-.04,-.34,.29,.025,.048,1)
        add('egg',-.35,.34,.025,.077,.081,.074,0)
    elif design=='stilts':
        for i in range(3):
            add('box',-.16+.16*i,.26+.068*i,-.02*i,.038,.29+.053*i,.059,1,-16+13*i)
            add('egg',-.17+.16*i,.09,.06,.067,.092,.057,0)
    elif design=='rope':
        for i in range(10):
            a=i*math.pi/7
            add('egg',.10+.26*math.sin(a),.21-.21*math.cos(a),.025*i,.067,.085,.075,1,-i*14)
        add('cone',-.10,.38,.26,.08,.15,.082,2,160)
    elif design=='baleen':
        for i in range(7):
            add('cone',-.20+.066*i,.12-.034*abs(3-i),.09,.033,.20-i*.012,.082,1,164+i*4)
        add('egg',0,.27,0,.28,.10,.19,0,-8)
    elif design=='bladder':
        for i in range(3):
            add('egg',-.22+i*.18,.12+(.12 if i==1 else 0),-.04*i,.14,.22,.18,2,18-i*15)
            add('egg',-.20+i*.18,.31+(.12 if i==1 else 0),-.04*i,.045,.055,.052,3)
    elif design=='antler':
        cord(-.03,0,.22,.35,0,.084,1)
        for i in range(3): add('cone',.03+i*.10,.21+.084*i,.015,.053,.169-.022*i,.07,1,-16-i*10)
        add('egg',.02,.06,.10,.12,.105,.11,2)
    elif design=='hood':
        add('ring',-.02,.13,.06,.285,.28,.17,1,-11)
        add('egg',-.02,.12,-.02,.215,.22,.12,3)
        add('egg',.08,.12,.10,.067,.069,.04,2)
        add('egg',-.15,.23,-.19,.13,.18,.17,0)
    elif design=='fluke':
        for s in (-1,1):
            add('egg',s*.22,.20,-.02,.145,.32,.095,0,-s*58)
            add('egg',s*.36,.28,.005,.060,.18,.048,2,-s*62)
        add('egg',0,.055,0,.11,.16,.15,1)
    elif design=='tusk':
        for i in range(5):
            add('cone',.07*i,.075*i+.03,.025*i,.105-i*.017,.115,.092-i*.014,1,-8-i*12)
        add('egg',0,.08,-.05,.16,.17,.17,2)
    elif design=='berg':
        for i in range(4):
            add('cone',-.19+.13*i,.16+.08*(i%2),-.09+.07*i,.12,.23+.06*(i%2),.15,1,17-10*i)
        add('egg',.20,.08,.11,.095,.11,.10,2)
    elif design=='whisk':
        for i in range(7):
            a=(i-3)*.35
            cord(.01,0,math.sin(a)*.45,.09+math.cos(a)*.37,.03*i,.023,1)
            add('egg',math.sin(a)*.45,.09+math.cos(a)*.37,.03*i,.039,.037,.04,2)
    elif design=='lintel':
        for s in (-1,1): add('box',s*.20,.15,0,.059,.20,.14,1)
        add('box',0,.38,0,.295,.073,.15,1,3)
        add('egg',.13,.34,.135,.082,.069,.067,2)
    elif design=='stairs':
        for i in range(5):
            add('box',.10*i-.16,.055+i*.07,-.04*i,.12,.055,.15,1)
            add('egg',.095*i-.16,.004+i*.07,.09-.042*i,.072,.054,.084,0)
    elif design=='shutter':
        for i in range(5): add('box',0,.05+i*.078,.02*i,.22-i*.017,.039,.075,1,-8+i*3)
        add('egg',-.18,.20,0,.089,.215,.12,2)
    elif design=='arch':
        add('ring',0,.22,.05,.26,.32,.14,1)
        add('egg',-.19,-.01,-.02,.10,.14,.10,0)
        add('egg',.17,.07,.18,.062,.105,.05,2)
    elif design=='gutter':
        cord(-.10,-.04,-.12,.32,0,.091,1)
        cord(-.12,.32,.23,.32,0,.088,1)
        add('ring',.25,.30,.05,.12,.113,.095,2)
        add('egg',-.08,.12,-.09,.15,.19,.13,0)
    elif design=='rafters':
        for zoff in (-.12,.05,.22):
            cord(-.23,.02,0,.37,zoff,.045,1)
            cord(0,.37,.31,.035,zoff,.048,1)
        add('egg',.07,.18,.0,.13,.135,.25,2)
    elif design=='duct':
        for i in range(5): add('ring',.02*i,.16+.024*i,.06*i,.20-.016*i,.17-.012*i,.065,1,-6*i)
        add('egg',-.13,.12,-.12,.17,.20,.14,0)
        add('egg',.10,.23,.31,.055,.065,.04,2)
    elif design=='tile':
        for i in range(6):
            add('box',-.19+.18*(i%3),.06+.16*(i//3),.035*i,.11,.106,.049,1,-8+i*3)
        add('egg',-.13,.08,.26,.056,.075,.043,2)
    else:
        raise ValueError(design)

# Name | carrier | striking organ | gait | attack, response and recovery
QUARRY = """
Chalk Taster|palm|lens|Reads the ground with its wrist, raising each fingertip in turn.|The pupil narrows. A chalk ring rolls down the lane; send it back into the open lens.
Wedge Foal|stilt|fault|Sticks one heel and prises the other loose with a twist.|The cheek plates spread like cards. Guard the high cross-cut, then strike between the plates.
Byssus Lump|coil|seam|Anchors the front loop and reels the remaining vertebrae past it.|The lips show a line of pink teeth. Step back from the snap and touch the exposed hinge.
The Prospecting Mother|knuckle|geode|Feels for hollow stone with the heavy wrist before hauling the hip after it.|Five crystal teeth point outward. Catch the middle ring of the three-ring fan and return it through the cavity.
Spoil Lark|kite|fan|Drops on folded vanes and reopens them just above the spoil.|Split feathers tilt left together. Duck the horizontal pass and answer at their fleshy root.
Hewer's Thumb|palm|pick|Its leading thumb feels each ridge before the shorter fingers pull it over.|The pick lifts across its face. Parry the downward hook and cut the swollen palm.
Bitumen Kisser|sledge|seam|Leans into the left runner to make a narrowing spiral.|The jaws stop weeping and draw level. Sidestep the forward kiss to expose the soft seam.
The Survey Chain|bow|plumb|Swings its head below the arch until the bob signals a stable foothold.|The hanging weight steadies on your chest. Move outside its forward arc; the cord stays taut for a beat.
Slate Hen|crawler|fault|Kicks chips behind each planted elbow, vanishing into the new dust.|The outer cheek stands on edge. Block the descending plate; the inner gum stays bare.
Pith Miner|stilt|column|Sinks its stilt tips into soft strata and lifts itself straight up.|The column telescopes one block at a time. Dodge its upright ram, then cut the uncompressed spaces.
Fissure Runner|wheel|lens|Pivots the rim across the bedding planes and looks through one shoulder.|A bright slit skates to the lens centre. Intercept the low ring and aim the return through that slit.
The Seam That Walks|bow|seam|Travels sideways like an advancing crack, planting the farther buttress first.|One tooth catches the light before the bow closes sideways. Guard the indicated flank and strike the hinge.
Dust Pearl|wheel|geode|Rolls along the grain with its crystal cavity turned toward the wall.|The cavity tips toward the aisle. Bat the outermost ring back when the last crystal folds.
Chert Ladle|knuckle|pick|Walks its elbows around a planted point, drifting sideways each half-turn.|The lip hooks behind the left wrist. Meet its outward pull and counter the exposed forearm.
Blind Lode|coil|column|Raises the last vertebra and listens to the floor through the first.|Its top block dips twice. Leave the line of the third dip; the stacked throat settles slowly.
The Folding Face|tripod|fan|Sets two feet in the same footprint and fans the third around them.|The narrow edge turns full-face. Brace for the broad sweep and hit the bright fan socket.
Flint Gosling|crawler|pick|Pecks the floor for purchase and scuttles after its nose.|A double peck marks its aim. Evade the third jab; the beak remains lodged in the floor.
Lot's Eyelid|kite|lens|Hangs lens-down until another shadow crosses below.|The pupil sweeps across the lens. Catch the centre token of its sloping volley and return it to the eye.
Droop Counter|stilt|plumb|Takes a small step on each click of its cheek weight.|The pendulum climbs on your right. Block the returning diagonal and punish the trailing cord.
The Core Library|sledge|column|Coasts along two ridges while the spinal blocks shuffle up and down.|All five spinal blocks align. Lean out of the shove and strike the lower joint as they separate.
Surveyor's Comma|coil|plumb|Swings its weight outside the coil to draw itself round a corner.|The weight pauses at the high point. Dodge the falling sweep and strike while the coil rewinds.
Lime Widow|bow|geode|Passes its feet through its own shadow without lifting the hollow chest.|The cavity widens into a pale disc. Intercept its central ring and return through the toothless gap.
Shingle Calf|tripod|fault|Steps in a three-note ripple beginning at the rear foot.|One plate lifts above the others. Duck the forward rake and answer at its pink attachment.
The Fan Fault|knuckle|fan|Presses the large wrist flat as its shoulder turns through the air.|The blades fold into a single line. Block that edge on its way down and cut the revealed root.
Rind Chime|kite|seam|Its membrane closes on every other glide, letting it fall one tile lower.|The lip tips flash alternately. Sidestep the closing bite and hit the slack lower lip.
Bore Finger|palm|column|Threads its long digit between stones and pulls its whole wrist through.|The stack retracts with a clack. Guard its straight extension and cut the last joint.
Pillwheel|wheel|plumb|Throws the counterweight past its axle to roll uphill.|The weight swings over the rim. Duck the overhead drop and meet the exposed axle.
The Lift Engineer|stilt|pick|Sets its pointed head against the ceiling while the legs exchange positions.|The pick drops from the ceiling and curls back. Guard the inward hook and answer at the cheek.
Lode Bat|kite|geode|Tilts its empty shell into warm updrafts, then traverses at eye height.|The crystals blink from rim to centre. Catch the central ring of the spread and turn it into the shell.
Nodule Nurse|tripod|lens|Pauses on its single rear foot to examine each footprint.|The lens fogs then clears. Intercept the low ring and return it before the lens fogs again.
Spawl Dog|sledge|fault|Grinds along its runners until the vibrating plates briefly carry its weight.|The cheek claps shut. Step aside from the straight sled rush and strike its open flank.
The Last Measurement|bow|column|Plants both buttresses, extends its column, then pulls the feet underneath.|Count the extending vertebrae. The fifth signals a vertical blow; move aside and return at the folded throat.
Tailings Mouse|palm|fault|Hides behind its own lifted thumb and runs two digits at a time.|The little plates turn toward your shoe. Step over the rake and counter its soft wrist.
Fault Cantor|stilt|geode|Carries its hollow chest high, sounding one foot through every floor.|The teeth ring in sequence. Intercept the long final note and return it to the resonating cavity.
Assay Double|stilt|lens|At the mirror it copies your stride a beat late, the bright pupil following the wrong hand.|Your guard reappears reversed in its lens. Feint to one side, then strike the lens when its copied guard commits.
"""

CIRCUS = """
Ticket Taker|palm|mask|Thumb and forefinger pinch the edge of a shadow and pull the palm forward.|The porcelain face turns away. The thumb snaps across the aisle; guard it and answer at the pink ear.
Pleat Dog|crawler|tent|Shuffles under its skirt of skin while the hems mark each elbow.|The left hem lifts. Duck its sideways swat and strike beneath the collapsed awning.
Spangle Finch|kite|pins|Tilts its membranes and balances on the arc of a fall.|Three bulbs touch in the air. Catch the middle jewel of the descending trio and return it to the bare crown.
The Gate Hoop|bow|hoop|Plants its crooked arches on either side of the entrance and advances one arch at a time.|The hoop lowers around the sightline. Evade its forward shove; the low attachment stays stretched.
String Rat|coil|ribbon|Draws its coil through loops of the ribbon as if threading itself.|The ribbon rises from tip to root. Guard the reverse flick and cut the slack root.
Ring Tick|wheel|hoop|Rolls backward, head hoop making the shape of an eight with its pelvis.|The upper circle lines up with the lower. Sidestep its straight rush and hit between the rings.
Pointe Widow|stilt|stilts|Sets bone pegs down heel-first and lifts one shoulder at a time.|The longest peg points straight up. Step aside as it stamps; the uncovered ankle remains planted.
The Laugh Collector|knuckle|mask|Its long arm carries the face low enough to scrape the boards.|One eye shuts while the open eye tracks you. Guard the rising slap and return to the bare ear.
Painted Spoon|sledge|mask|Tacks between runner edges with its cheek close to the floor.|The face scrapes a line on the boards. Leave that line before the rush; the mask tips up afterward.
Cheek Clapper|tripod|drum|Vibrates on its rear toe, moving forward by small skips.|The beater stops a finger above the drum. Catch the first ring of the pulse and return through the slack skin.
Cord Mite|palm|rope|Hangs its tail over the leading digit and steps along the shadow.|The pale cord makes a loose loop. Guard the low lash and strike the knot as it tightens.
The Vanishing Bed|sledge|tent|Its ribbed awning drags two deep runner tracks across the ring.|The awning shuts over the head. Step aside from the charge; the front hem blows open on braking.
Wing Understudy|kite|ribbon|Slips sideways by paying out the ribbon against the air.|The ribbon straightens toward a shoulder. Guard the crossing whip and hit where it joins the cheek.
Sawbuck Doe|bow|stilts|Walks sideways under its own rack, leaving an arch wide enough for a foot.|Three pegs click down in succession. Dodge to the short side before the rack falls flat.
Foul Juggler|knuckle|pins|Uses the longer knuckle as a pivot and circles with its hip in the air.|One bulb reddens before two dull ones. Catch the bright shot between decoys and return it to the vacant mount.
The Narrow Drum|wheel|drum|Rides its pelvic rim around the footlights, dragging the beater behind.|The beater traces a full circle. Intercept the wide ring and return it into the vibrating belly.
Fivepenny Nest|palm|tent|Tucks loose folds under its fingertips and creeps into a shadow.|The little flag leans hard left. Guard the sweep from that side and strike under the lifted valance.
Balance Lamb|tripod|pins|Takes a single toe off the floor whenever two bulbs align.|The tops sway in opposite directions. Catch the still centre shot and return it to the leaning throat.
Loop Leech|coil|hoop|Slides its tail through its cheek hoop and ratchets the whole loop along.|The hoop twists edge-on. Dodge the standing lunge and counter before the tail threads back through.
The Bone Ladder|stilt|rope|Climbs its own curved neck by walking the feet together below it.|The cord tip taps its cheek twice. Duck the long lateral lash; the pale hook hangs beside its knee.
Crinoline Pup|crawler|ribbon|Weaves between stools with its ribbon counterbalancing the six elbows.|The tip curls into a tight bud. Guard the unfurling diagonal and answer at the root.
Cymbal Flea|wheel|mask|Leans its pelvis against a wall to roll past on a steep angle.|The mask nods on every revolution, then holds still. Brace for the sudden sideways headbutt.
The Passing Hat|kite|tent|Closes its skirts around its wings and descends like a falling prop.|The flag goes rigid. Move off the shadow before it drops; counter beneath the lifted skirt.
The Peg Choir|bow|pins|Swings beneath the three pins as if listening to them talk.|Three notes climb in pitch. Catch the central descending bulb and return it through the vacant middle socket.
Ribbon Fitter|palm|ribbon|Walks backward while measuring the boards with a trailing streamer.|The streamer marks a diagonal on the floor. Step across it before the ribbon pulls taut.
Suture Walker|stilt|stilts|Plants one needle-stilt and winds the rest of the body around it.|The pegs suddenly line up. Evade the narrow fence as it tilts forward and strike the exposed toes.
Drum Louse|crawler|drum|Passes tremors from its drumhead into the leading pair of elbows.|The rim shivers while the centre goes still. Catch the middle pulse and return it to the centre.
The Catcher's Mouth|knuckle|hoop|Carries its long wrist through its own hoop on every second stride.|The wrist vanishes inside the hoop. Guard the emerging uppercut and hit the red attachment.
Catenary|coil|rope|Throws the end of its coil ahead like a loose aerial safety line.|A single taut section points at the far shoulder. Block the descending hook and cut the slack loop.
Left Shoe Alone|sledge|stilts|Skates in a shallow arc, balancing the pegs above a missing partner.|The tallest peg drops below the others. Dodge the sideways rake and hit the tilted runner.
Parade Moth|kite|mask|Draws a figure eight facing the audience with the same painted cheek.|The dark eye turns level with the bright one. Duck the cutting pass and answer as the wing folds.
The Closing Act|tripod|hoop|Makes each step through its own rising hoop before drawing the rear foot after.|The hoop frames your chest, then tips. Move outside the frame before the third leg drives it forward.
Call Sheet|palm|pins|Patters under the ropes on five digits, bulbs rattling softly behind it.|The mute bulb remains upright while two others dip. Catch its ring and return it to the pale gap.
Announcer of Falls|stilt|drum|Holds the drum at the height of a standing listener and marches across districts.|The striking hand rises slowly. Intercept the central sound ring and return it while the skin stays loose.
Curtain Double|bow|mask|Copies your bow at each mirror but bows from the legs, leaving the porcelain face upright.|It offers a perfect imitation of your guard. Change hands as the painted face slips, then counter at the exposed ear.
"""

POLAR = """
Brine Sifter|crawler|baleen|Rakes crystals through its mouth while the elbows lag behind.|The comb closes from right to left. Step clear of the last tooth and counter at the upper gum.
Frost Lentil|wheel|hood|Its pale face remains vertical while the bone wheel rocks down a drift.|The bright eye drops inside the hood. Catch the blue ring from the opening and return it through the eye.
Gasket Seal|sledge|bladder|Alternately inflates its cheek sacs to roll from runner to runner.|The middle sac goes glassy. Catch the central bead in its three-way release and return it to the sagging sac.
The Tuning Fork|bow|antler|Straddles thin ice and listens for a crack through its divided brow.|One prong shudders a beat ahead of the others. Guard its sideways brow rake and answer at the fleshy root.
Snow Finger|palm|whisk|Drums the ice with its digits while the feelers trail overhead.|The tips all swing to one side. Lean to the other side of the probing rake and strike the exposed stalk.
Cairn Tibia|stilt|berg|Takes short straight steps, keeping its spiny weight directly above the front knee.|The tallest spine tips forward. Dodge the dropping crown and punish the unprotected knee.
Wake Bat|kite|fluke|Banks with its flukes crossed and opens them to hover in a draft.|The outer fluke turns broadside. Duck the lateral pass and cut the tendon while it stalls.
The White Socket|knuckle|hood|Balances its hood on the heavy fist and walks around it in a circle.|The red eye fills the socket. Intercept the low ring and send it back into the dark hood.
Drift Calf|tripod|tusk|Raises the smallest rear foot and ploughs a furrow with the warm tusk.|Its tusk traces a crescent on the ice. Step across the crescent and answer while its tip is lodged.
Pelt Bailer|sledge|baleen|Brushes powder backward beneath its sled runners to drag itself up slopes.|The fringes split down the middle. Guard the sideways scrape and strike the gum as the two halves meet.
Stove Eel|coil|bladder|Heats the lowest loop with swollen sacs to slip through the thaw.|One sac turns pale and the other two sag. Catch its ring between the outer hazards and return into the pale membrane.
The Pressure Garden|bow|berg|Settles the arch slowly until its teeth touch the underside of an ice shelf.|The crown lifts in staggered points. Dodge the forward surge and hit the ridge when the arch springs back.
Melt Ear|palm|hood|Presses the hollow side of the hood to the floor before testing it with one digit.|The eye rolls to the hood's centre. Catch its lone ring and return while the eye is uncovered.
Split Toe|stilt|fluke|Alternates heels as the fluke clicks shut behind the shoulders.|The broad left lobe folds inward. Guard the whip to the right and hit the hinge before it unfolds.
Flurry Spindle|wheel|whisk|Its sparkling feelers brush the inner curve of every turning circle.|A single whisker stays still. Sidestep the sweep on its side and strike the bundled roots.
The Pack Bellows|knuckle|bladder|Knocks the two fists down in sequence, sending a visible pulse up the sacs.|The pulse lodges in the middle sac. Catch the first round bead and return it before the other two refill.
Countercurrent|coil|fluke|Sculls its lobes above the head and lets the low coil slide backward.|A lobe slaps twice. Duck the crosscut from the quiet lobe, then counter at the joined tail.
Blue Knuckle|knuckle|tusk|Hooks the tusk on the ice and pulls both hands through the arch it makes.|The tusk comes out with a squeal. Block its rising scoop and return at the soft root.
Lichen Cradle|tripod|antler|Pins its shadow beneath the three feet before extending its branching brow.|The last branch reddens. Step inside the wide sweep and touch the cold central root.
The Filter Kite|kite|baleen|Keeps its mouth comb open against the draft, drifting sideways when the comb closes.|A ripple moves along the fringe. Lean clear of the mowing pass and hit the gum as it banks.
Calving Palm|palm|berg|Shoves its ice mantle forward with a rolling wave down the fingers.|The loose shard over its wrist tips. Evade the plunging wrist and return to the exposed warm pad.
False Auk|stilt|hood|Holds its long legs together to slide, then takes a single abrupt step.|The dark hood tips back. Catch the ring beneath its chin and return it to the eye as the hood closes.
Thaw Pigeon|kite|bladder|Inflates a sac to climb, then lets the forward lobe leak to turn.|One wing dips beneath a taut sac. Catch the outer hollow bead of its arc and return it to the empty lobe.
The Hearing Sled|sledge|whisk|Follows vibrations along the ice with four feeler tips touching in turn.|The glowing ends move onto one line. Sidestep the feeler thrust and return between the trailing runners.
Lance Lentil|wheel|tusk|Rolls with its tusk tracing a spiral in powder beside the rim.|The tip stops leaving a track. Leave the line of the jab and hit the exposed hub as it recoils.
Cutwater|bow|baleen|Walks sideways under its mouth comb, drawing a straight groove in the ice.|The comb snaps upward and casts a narrow shadow. Guard the downward rake and cut the red gums.
Snowblind Root|crawler|antler|Sifts the floor with the crown while the hindmost elbows push.|The leading branch levels. Evade on the short side of the fork and counter the exposed root.
The Open Lead|coil|hood|Unwinds around dark patches of ice until its hood is centred above one.|The pupil moves to the near rim. Catch the central ring of the three-ring spread and turn it through the rim.
Brash Gnat|kite|whisk|Sails at knee height and hangs its whiskers ahead of the leading edge.|The central tip bends backward. Dodge the probing pass and strike the exposed wing spar.
Rime Broker|tripod|berg|Steps around its shifting crown, dragging the light rear foot in a crescent.|Three spines shake and the fourth stays still. Leave its line before it drives the crown forward.
Flipper Crutch|knuckle|fluke|Rocks from the short arm onto the broad lobes to squeeze past pressure ridges.|Both lobes crease at once. Guard the double-sided clap and answer under the soft throat.
The Last Breathing Hole|sledge|hood|Rolls the hood across its runners while the one bright eye stays aimed upward.|The hood drops to face the corridor. Catch the first hollow ring and return straight through the pupil.
Sleet Louse|crawler|whisk|Tests each threshold with its front feelers and scurries across low on six elbows.|One feeler goes rigid. Step aside from its short dash and counter before the elbows spread again.
Aurora Caller|stilt|bladder|Carries three illuminated sacs above the parapets, rocking them as it crosses floors.|The high sac pulses twice. Catch the following centre ring and return through that sac while it fades.
Warm Shadow|stilt|fluke|Replays the player's stance against the frost-glass, fanning its shoulder flukes to imitate the hands.|The flukes repeat your last reach a beat late. Switch the guard and counter its unprotected lobe.
"""

HOUSE = """
Threshold Mouse|palm|lintel|Steps the rear wrist through the little doorway made by the two front digits.|The upper beam dips on the right. Guard the dropping corner and counter the living hinge.
Drain Slipper|sledge|gutter|Drops saliva on the floor and skims both runners across it.|The pipe lips widen. Catch the hollow centre drop and send it back through the drain.
Porch Midge|kite|rafters|Folds two wing spars like shutters before slipping along a draught.|The rear pair of rafters touch. Duck its cutting pass and answer at the suspended pink knot.
The Tenant Below|bow|stairs|Takes the weight of each step through its arch before shifting the feet.|The top stair sinks and the lip turns toward you. Step out of the shunt and strike beneath the raised tread.
Knob Louse|crawler|duct|Walks its elbows around a fixed aperture, dragging the belly in a circle.|All the rings line up. Catch the rising central ring and return it through the narrowed vent.
Mullion Doe|stilt|lintel|Plants one stiff leg as a doorpost and revolves around it.|The upper beam lifts on one side. Guard the sideways slam and touch the soft hinge.
Keyhole Spool|wheel|arch|Rolls carefully enough to keep the smaller arch upright.|Daylight disappears from the smaller opening. Dodge the rim charge and strike its pink lock when it tips.
The Shutter Widow|knuckle|shutter|Holds up a sagging shoulder with the long knuckle while the slats breathe.|The lowest slat opens first. Block the rising slap and cut the red cord before the slats close.
Grout Bee|kite|tile|Hovers against wall tiles with its own offset tiles lying in the same plane.|One tile lifts away from the others. Duck the sideways slice and return at the lifted edge.
Stair Rod|coil|stairs|Pushes the uppermost tread down to lever its coil forward.|A ripple of pink gums passes uphill. Move aside as the stack extends; the first tread hangs loose.
Cistern Hand|palm|duct|Walks on four wet fingertips and holds the fifth beneath a dripping aperture.|The drops stop. Intercept the central bubble in its short spread and send it home through the rings.
The Load-Bearing Son|tripod|lintel|Tilts its beam between three planted feet until the floor gives a little.|The beam swings almost level with your shoulder. Guard the descending corner, then answer at the white post.
Batting Sled|sledge|shutter|Alternates runner edges as the slats tilt to catch the draft.|Every slat turns edge-on. Sidestep the narrow rush and strike its loosening cord.
Cornice Bat|kite|gutter|Hangs from the eaves by its pipe lip and swings free on a draft.|The lip turns straight out. Catch the central drop and return it through the mouth before it reattaches.
Soft Landing|stilt|stairs|Walks downstairs in place while the articulated tread-back carries it forward.|The steps lift in reverse order. Guard the falling stair edge and answer at its soft underside.
The Rafter Dog|knuckle|rafters|Presses each fist down until the trusses above the shoulder bow.|The first truss pops upright. Evade the shoulder butt and strike the knot inside the open frame.
Drywall Flea|wheel|tile|Kicks its pelvis around in a short ricochet from the nearest wall.|The glazed plates turn dull as they tilt. Duck its rim-high slice and strike behind the lowest tile.
Lint Brush|crawler|gutter|Scrapes the front elbows along the baseboard with the pipe turned down.|The pipe rotates from floor to chest. Catch the hollow centre drop and return it against the exposed metal lip.
Hatch Grub|coil|arch|Contracts its coil until the portal at the top points down the lane.|The opening contracts on the left. Guard the sideways swing, then thrust through the aperture.
The Empty Cupboard|bow|shutter|Moves in two long sideways steps, its louvres opening between each.|The slats stop halfway open. Brace for the broadside shove and cut the cord while they remain jammed.
Flue Nursery|tripod|duct|Balances on the back foot whenever a breath comes up from the duct.|The far ring pales. Catch the central pulse and return through all five rings.
Ridge Hand|palm|rafters|Climbs the base of a wall by pressing one roof-truss against it.|The pink knot shifts toward one rafter. Guard on that side and answer inside the tilted truss.
Skirting Sickle|sledge|tile|Follows a wall on its inner runner with loose tiles brushing the plaster.|The last plate lifts away. Sidestep the straight sweep and return between the runners.
The Door That Kneels|stilt|arch|Folds the shorter knee to lower the arch to the height of each passing head.|The portal buckles at one spring. Dodge the downward ram and expose the pale keystone joint.
Chimney Kip|kite|duct|Suspends its vent in a column of warm air and paddles the wing tips.|The aperture opens wider than the belly. Intercept the middle ring of the ascending volley and send it home.
Closet Toe|palm|shutter|Counts its fingers through the slats before sliding to its next foothold.|The upper slat rattles three times. Block its downward clap and counter behind the upper lip.
Gable Worm|coil|rafters|Sleeves each new vertebra through the open roof at the front of the coil.|One truss twists against the grain. Move clear of the rising roof edge and strike the twisting muscle.
The Gutter Choir|bow|gutter|Shifts water audibly from one buttress to the other before each step.|A dry gasp precedes three drops. Catch the middle hollow drop and return it through the gutter's raised end.
Laid Table|knuckle|tile|Carries its tiles level until it needs to turn, then lowers the heavy knuckle.|The whole table leans toward your shoulder. Guard the falling edge and return at its exposed pink support.
False Riser|wheel|stairs|Rocks its bone loop over one imaginary stair at a time.|The highest tread slips loose. Leave its line as the wheel surges and counter the unweighted joint.
Mortar Finch|kite|lintel|Floats with its little doorframe vertical while the wing spars row beside it.|The beam rises like a latch. Duck the level pass and answer at the hinge during its turn.
The House at Rest|tripod|arch|Walks on three post-feet slowly enough for its arch to settle after each step.|The arch leans left until the keystone glows. Dodge its fall and strike the exposed inside spring.
Joist Beetle|crawler|rafters|Scrapes its roof bones on low thresholds and scurries along their echo.|The rear frame pops upright. Step over the low dash and counter at its uncovered dorsal knot.
Hallway Voice|stilt|duct|Sends a breath ahead through its chest vent and follows the returning echo upstairs.|The five rings close in sequence. Intercept the hollow first pulse and return it to the open windpipe.
The Other Private Door|bow|lintel|Mirrors the player's stance in an empty doorway, raising the beam to match their shoulders.|It copies the last guard using the opposite post. Shift the aim and strike the soft hinge while the beam is level.
"""

CONFIG = [
    dict(slug='05_stone_that_remembers',title='The Stone That Remembers',
         thesis='Survey crews become living rock samples. As the seam deepens, faces split along the bedding planes and the coloured flesh between them takes the weight.',
         palette=['#ac6874','#c7b698','#ef9160','#343544'],
         floors=['Trial Pit','The Spoil Stair','Slate Nursery','Core Shed','The Lime Bath','Crosscut Survey','Shale Lift','The Witness Seam'],
         data=QUARRY,mimic='Hollow Inclusion',organ='geode',
         disguises=['Sample drawer','Sieve hamper','Slate tablet case','Core tube rack','Lime hod','Survey level case','Lift wage box','Geode reliquary']),
    dict(slug='06_the_last_matinee',title='The Last Matinée',
         thesis='The circus blames every accident on a missing prop. Its performers grow the replacements out of their own joints until the act can carry on without an audience.',
         palette=['#e59b9c','#ead2a4','#d62d59','#392839'],
         floors=['Ticket Arcade','Rope Walk','Prop Hospital','Sawhorse Ring','Aerial Ward','Dress Cages','Marching Tunnel','The Empty Ring'],
         data=CIRCUS,mimic='Mislaid Property',organ='mask',
         disguises=['Ticket drawer','Rope coffer','Paint pot','Peg chest','Hat basket','Mask cabinet','Drum case','Collecting box']),
    dict(slug='07_below_the_pack',title='Below the Pack',
         thesis='A colony wintered inside the ice until each person became a pocket of warm water held open by ribs. The last visible organs work like fishing floats, pressure valves and hearing lines.',
         palette=['#aa6981','#c4dbe0','#51d3ce','#32394f'],
         floors=['Brine Beach','Pelagic Stove','Pressure Field','Green Ice','The Fog Stack','Heated Shelf','Calving Steps','The Open Lead'],
         data=POLAR,mimic='Winter Stomach',organ='bladder',
         disguises=['Ration drawer','Stove scuttle','Bait pail','Auger case','Oil hopper','Medicine safe','Winch housing','Specimen urn']),
    dict(slug='08_tenant_lung',title='The Tenant Lung',
         thesis='The estate can repair only with the tissue of its inhabitants. A resident becomes the defect they last reported. Daylight through their ribs marks the rooms where people once lived.',
         palette=['#ba7170','#d3c7ac','#83bc98','#414047'],
         floors=['Front Steps','Key Gallery','Tile Kitchens','Sloping Attic','The Cupboard Row','Cistern Landing','Chimney Heart','Vacant Hall'],
         data=HOUSE,mimic='Rent Receiver',organ='duct',
         disguises=['Parcel drawer','Key coffer','Tile jar','Tool case','Linen hamper','Stopcock cabinet','Ash pan','Rent box']),
]

ORGAN_NAMES = {
    'geode':'A mineral-lined cheek opens into a five-toothed geode.',
    'fault':'Staggered slabs of cheekbone rise from a strip of bright gum.',
    'pick':'A bent bone pick grows from one side of the jaw beside its thick tendon.',
    'lens':'The forward cheek carries a glassy pupil in a mineral socket.',
    'column':'A column of five mobile vertebral blocks rises above the skin.',
    'fan':'Seven blade-like bone plates fan from one brightly coloured socket.',
    'plumb':'A flesh cord runs from a bent cheekbone to a hanging plumb bob.',
    'seam':'Two flared mineral lips frame an oblique line of living teeth.',
    'hoop':'One collarbone loops back into its cheek to form an open hoop.',
    'ribbon':'A flat strand of muscle escapes from the cheek in a sinuous curl.',
    'pins':'Three lacquer-tipped club bones rise in a staggered row from the throat.',
    'mask':'A smooth mask has unequal sockets and a pink ear growing around its edge.',
    'tent':'Two skin skirts meet under a single bony flagstaff.',
    'drum':'A round hide membrane faces forward with a beater growing from its side.',
    'stilts':'Three squared pegs pierce the skin, tallest at one shoulder.',
    'rope':'A rope of vertebrae bends over the cheek and terminates in a tapered hook.',
    'baleen':'Seven descending bone teeth form a comb beneath a thick lip.',
    'bladder':'Three thin-walled breathing sacs bulge above the shoulders, each with a dark valve.',
    'antler':'A fork of sweating bone pushes through a coloured bulb at the brow.',
    'hood':'A pale hood encloses a single off-centre eye in a dark hollow.',
    'fluke':'Two fleshy lobes fan from one vertebral root with bright tissue along their edges.',
    'tusk':'A curved segmented tusk grows from an unarmoured cheek.',
    'berg':'Four pointed bone outcrops pierce the skin beside one exposed nodule.',
    'whisk':'Seven bright-tipped sensory hairs splay outward from the brow.',
    'lintel':'A squared bone doorway grows from the collar, one hinge still fleshy.',
    'stairs':'Five bony treads climb from the front shoulder, each lined with gum underneath.',
    'shutter':'Overlapping cheek slats hang from a single fleshy cord.',
    'arch':'One rib grows through the roof of the mouth into an open arch.',
    'gutter':'A bent drainbone opens into a circular lip over one shoulder.',
    'rafters':'Three successive bone trusses roof over a hanging muscle.',
    'duct':'A short telescoping windpipe protrudes through a stack of bony rings.',
    'tile':'Six overlapping cheek tiles shield a patch of exposed grout-like skin.',
}


def dorsal(body, family, root, idx, side):
    """The back carries the scars and anchors left by the working organ."""
    x,y,z=root
    for i in range(3+idx%3):
        q=i*.097
        if family==0:
            body.part('box',x-side*(.065+.030*i),y-.07-q*.40,z-.17-q,.13,.048,.095,1,14*side)
            body.part('egg',x-side*(.15+.030*i),y-.10-q*.40,z-.20-q,.060,.047,.09,2)
        elif family==1:
            body.part('ring',x+side*(.04+q*.4),y-.04-q*.35,z-.13-q,.09,.11,.031,1,side*(15+6*i))
            body.part('egg',x+side*(.07+q*.4),y-.135-q*.35,z-.14-q,.039,.08,.037,2,side*-19)
        elif family==2:
            body.part('egg',x-side*(.08+q*.5),y-.09+.02*(i%2),z-.19-q,.075,.105,.08,2,side*16)
            body.part('cone',x-side*(.08+q*.5),y+.025,z-.19-q,.032,.052,.04,1,side*21)
        else:
            body.part('box',x+side*.08,y-.04-.035*i,z-.13-q,.19-.017*i,.055,.093,1,side*(6+i*2))
            body.part('egg',x+side*.20,y-.10-.035*i,z-.13-q,.044,.065,.09,0,side*17)


# Distinct containers support the same soft-bodied imposter through a whole set.
def shell(body, form):
    p=body.part
    if form==0:  # pull-out drawer and handle
        p('box',0,.30,-.04,.43,.20,.31,1)
        p('box',0,.24,.23,.365,.13,.27,3)
        p('box',0,.25,.48,.39,.15,.04,1)
        p('ring',0,.28,.53,.105,.065,.032,2)
    elif form==1:  # ribbed coffer and open lid
        p('box',0,.30,0,.42,.18,.27,0)
        p('box',0,.50,-.21,.43,.18,.053,1)
        for x in [-.33,-.12,.12,.33]: p('box',x,.30,.245,.031,.18,.045,1)
    elif form==2:  # thick-lipped cylindrical vessel
        p('egg',0,.32,0,.26,.27,.25,1)
        p('ring',0,.49,.11,.25,.14,.08,3,7)
        p('egg',.25,.40,-.06,.07,.155,.095,2,20)
    elif form==3:  # long carry case with arched grip
        p('box',0,.24,0,.55,.13,.22,1)
        p('ring',0,.43,0,.18,.14,.045,3)
        for x in (-.38,.38): p('box',x,.24,0,.043,.15,.235,2)
    elif form==4:  # open tapered basket with sloping sides
        p('box',0,.15,0,.25,.06,.24,1)
        for s in (-1,1):
            p('box',s*.29,.32,0,.044,.23,.27,1,s*-14)
        p('box',0,.36,-.245,.32,.20,.036,0)
    elif form==5:  # tall cabinet with visible hinge
        p('box',0,.40,0,.30,.35,.21,1)
        p('box',-.38,.40,.19,.102,.32,.037,0,-13)
        p('ring',.14,.42,.215,.067,.067,.028,2)
    elif form==6:  # squat mechanical or drum housing
        p('egg',0,.28,0,.42,.20,.26,1)
        for x in (-.27,.27): p('ring',x,.26,.14,.16,.17,.082,3)
        p('box',0,.117,0,.40,.062,.28,0)
    else:  # upright deposit box with slot
        p('box',0,.36,0,.33,.31,.25,1)
        p('box',0,.50,.251,.19,.028,.018,3)
        p('box',0,.68,0,.38,.045,.30,1)
    return (0,.43 if form!=5 else .64,.195 if form!=0 else .30)


def mimic_row(config, family, floor):
    body=Body()
    root=shell(body,floor)
    # The projecting skin, the teeth at the seam and the spine behind the shell
    # are invariant clues across the eight locally adapted disguises.
    for s in (-1,1):
        for j in range(3):
            x=s*(.12+.09*j)
            body.tendon(x,.20,x+s*.06,.055,.03*j,.047)
            body.part('egg',x+s*.06,.051,.035*j+.06,.059,.046,.09,0)
    organ(body,config['organ'],root,(-1)**floor)
    dorsal(body,family,root,floor,1)
    prop=config['disguises'][floor]
    tells=[
        'The handle pulls itself outward. Step off its line as the drawer shoots forward, then counter through the open slot.',
        'Two ribs lift before the lid opens. Guard the sideways lid-slap and strike the exposed seam.',
        'Its rim tips toward the aisle. Sidestep the forward bite and hit the soft join while the vessel rolls back.',
        'The carrying loop pulls tight. Dodge the long end as it swings out; the throat hangs under the loop.',
        'The sloping walls draw together. Leave the gap before the trap snaps and cut the lining on release.',
        'The hinge lifts away from the floor. Block the door sweep and answer inside the open frame.',
        'One side of the casing swells. Step over the low lunge and counter between the two exposed lips.',
        'The deposit slot blinks. Dodge the rising front panel and answer at its soft hinge before the slot closes.',
    ]
    moves=['Pulls itself a palm-width along the floor using the open drawer as a foot.',
           'Walks on six short digits while the raised lid balances each turn.',
           'Rocks from the belly onto the rim and rotates a few degrees between rocks.',
           'Pushes diagonally with one set of digits, presenting its long side first.',
           'Leans the whole basket into a turn before the short feet patter after it.',
           'Pivots around the bottom hinge and shuffles to keep the front facing you.',
           'Sculls beneath the squat body, raising a lip only to change direction.',
           'Swallows its feet into the upright shell and sets them down one tile closer.']
    return dict(name=config['mimic']+' · '+prop,
                shape=f'The {prop.lower()} rests on six folded digits at the {config["floors"][floor]}. '+ORGAN_NAMES[config['organ']],
                move=moves[floor],attack=tells[floor],reference='Dungeon Master, Giggler. The bait-and-retreat encounter becomes a container that steals distance while watched.',
                parts=body.parts)


def make_form(config, family, idx, line):
    name,plan,design,gait,attack=line.split('|')
    body=Body()
    root=carrier(body,plan)
    root_index=len(body.parts)
    side=1 if (idx//2+idx//4)%2==0 else -1
    organ(body,design,root,side)
    organ_end=len(body.parts)
    dorsal(body,family,root,idx,side)
    # Roamers must read consistently as a low scout and tall caller.
    h=(.69,.89,1.02,1.15)[idx%4]*(.96+.025*(idx//4))
    if idx==32: h=.64
    if idx==33: h=1.17
    if idx==34: h=1.08
    width=h*(.89+.065*((idx+family)%5)); depth=h*(.92+.050*((idx//2+family)%5))
    form=dict(name=name,shape=PLAN_SHAPES[plan]+' '+ORGAN_NAMES[design],move=gait,attack=attack,
              reference=REFS[plan],parts=body.scaled(width,h,depth))
    pivot=[root[0]*width,root[1]*h,root[2]*depth]
    return form,(root_index,organ_end,pivot)


def articulate(parts, start, end, pivot, degrees=0, turn=0, swell=1, drop=0, stride=0, pitch=0):
    """Bend in the coronal plane, pitch in profile and open the working organ."""
    out=[]
    for i,part in enumerate(parts):
        k,x,y,z,a,b,c,m,r=part
        if start<=i<end:
            dx=x-pivot[0];dy=y-pivot[1];dz=z-pivot[2]
            theta=math.radians(degrees)
            rx=math.cos(theta)*dx-math.sin(theta)*dy
            ry=math.sin(theta)*dx+math.cos(theta)*dy
            alpha=math.radians(pitch)
            y=pivot[1]+ry*math.cos(alpha)-dz*math.sin(alpha)
            z=pivot[2]+ry*math.sin(alpha)+dz*math.cos(alpha)
            x=pivot[0]+swell*rx
            r+=degrees
            a*=swell
            c*=1+abs(turn)*.14
            z+=turn*.09
        # The hand/foot nearest the leading edge swings while other contacts
        # carry weight. Dorsal anchors stay connected to the lifted trunk.
        if stride and i<start and y<.7:
            weight=max(0,1-y/.7)
            x+=stride*weight*(1 if x>0 else -.45)
            z+=stride*weight*(1 if x>0 else -.50)
            y+=max(0,stride*(1 if x>0 else -1))*.6*weight
            r+=stride*30*(1 if x>0 else -1)
        y+=drop*max(0,min(1,(y-.1)/.75))
        out.append([k,*[round(v,4) for v in (x,y,z,a,b,c)],m,round(r,1)])
    return out


KEYS=[
    ([('Heavy wrist plants',-.11,-.035),('Hip passes wrist',.10,.055),('Short wrist lands',.01,0)],
     [('Crystal jaw cocks',-25,-18,.86),('Teeth flare for volley',8,20,1.30),('Empty shell lists',26,34,1.03)]),
    ([('Near arch plants',-.10,-.04),('Other leg threads',.15,.06),('Hoop clears the step',.01,0)],
     [('Hoop sights the chest',-13,-15,.93),('Front rim shoves',19,50,1.05),('Low attachment stretches',41,30,.93)]),
    ([('Rear fork steadies',-.16,-.04),('Arch changes bearing',.11,.07),('Outer foot lands',.01,0)],
     [('Brow coils inward',34,-14,.92),('Prongs rake across',-49,19,1.06),('Fork hangs low',-29,46,.98)]),
    ([('Far buttress braces',-.12,-.03),('Arch takes the load',.13,.065),('Near foot settles',.01,0)],
     [('Top tread compresses',-12,-26,.84),('Stair drives forward',24,52,1.09),('Lower tread sags',35,32,.95)]),
]


def generate():
    for family,config in enumerate(CONFIG):
        rows=config['data'].strip().splitlines()
        assert len(rows)==35
        forms=[]; articulation=None
        for idx,line in enumerate(rows):
            form,bones=make_form(config,family,idx,line)
            forms.append(form)
            if idx==3: articulation=bones
        parts=forms[3]['parts']
        start,end,pivot=articulation
        gait_keys,attack_keys=KEYS[family]
        gait=[dict(label=label,parts=articulate(parts,start,end,pivot,
                    degrees=stride*55,drop=drop,stride=stride,pitch=stride*60))
              for label,stride,drop in gait_keys]
        attack=[dict(label=label,parts=articulate(parts,start,end,pivot,
                     degrees=degrees,pitch=pitch,swell=spread,turn=pitch/35,
                     drop=-.05 if j==1 else 0))
                for j,(label,degrees,pitch,spread) in enumerate(attack_keys)]
        forms.extend(mimic_row(config,family,floor) for floor in range(8))
        data={key:config[key] for key in ('title','thesis','palette','floors','mimic')}
        data.update(forms=forms,motion_study=dict(form=3,gait=gait,attack=attack))
        (HERE/(config['slug']+'.json')).write_text(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n')


if __name__=='__main__':
    generate()
