"""Generate the quarry, circus, polar and residential anatomical studies."""
import json
import math
from humanoid import figure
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
Chalk Taster|kneel|lens@hand|She tests each stone with the glazed palm before bringing one knee past the other.|The pupil in her palm contracts. Catch the middle chalk ring and send it back into her open hand.
Wedge Apprentice|stalk|fault@shoulder|Advances sideways, lifting the heavy plated shoulder last.|The shoulder plates stand apart. Guard the sloping shoulder blow and cut the soft joint before the plates settle.
Seam Biter|stoop|seam@jaw|Walks with his chin close to the floor, listening for a change in the scrape of his teeth.|The teeth stop clicking as he sets his heel. Step aside from his short forward bite and answer at his jaw hinge.
The Prospecting Mother|brace|geode@hand|The forewoman lets her crystal hand hang below her knee. She plants a boot, brings the weight over it and lifts the wrist to sound the rock.|She turns her palm until the five crystals catch light around its hollow. Three chalk rings fan out. Catch the middle one and return it through her palm before she closes her fingers.
Spoil Raker|stride|fan@hip|Turns the broad hip out to avoid shaving the wall, then crosses the trailing foot behind it.|The blades flatten along her thigh. Duck the lateral turn and strike the bare joint at the hip.
The Left Hewer|brace|pick@hand|Walks the long pick hand along the wall and keeps the opposite shoulder tight against the ribs.|His wrist draws a half-moon above his brow. Guard the falling hook and return at the palm while the point hangs low.
Tar Anointer|kneel|seam@chest|Scoots on bent knees with a hand against the chest to keep its pale lips shut.|The palm releases the chest and both lips spread. Leave the line of the bite, then answer between the ribs.
Survey Chainman|sway|plumb@hand|Counts steps aloud and turns around the bob at his wrist without letting it touch his leg.|The bob holds still in front of his coat. Dodge its forward swing and touch the exposed wrist before it reels in.
Slate Midwife|stoop|fault@chest|Cradles the slabbed breast with one forearm, advancing one foot only when the slabs stop sliding.|She spreads the plates with her elbow. Meet the descending edge and return against the red tissue beneath.
Bore Minder|stilt|column@shoulder|Walks heel to heel, neck tilted away from the rising shaft at her shoulder.|The five vertebral blocks telescope above her ear. Dodge the shoulder ram and strike between the separating blocks.
Grade Reader|stride|lens@jaw|Turns his head so the glass cheek reads each passing lamp; his feet follow half a beat later.|A bright slit slides into the middle of his cheek. Catch the level ring and send it into the slit.
The Seam Notary|brace|seam@hand|Stands sideways and opens her hollow writing hand a finger-width with each measured step.|She sets her elbow behind the palm. Guard the cross-body jaw snap and strike the dark hinge beside her thumb.
Stone Appraiser|kneel|geode@chest|Covers his chest cavity with his coat elbow while he kneels to inspect a stone.|His elbow draws back and the chest crystals brighten. Catch the outer hollow ring and return through the toothless gap.
Core Hooker|stoop|pick@shoulder|Moves under a bent shoulder spike like a worker carrying a long case through a doorway.|A scrape above the shoulder marks the start of the sweep. Guard high and counter against the neck as the spike passes.
Pit Archivist|stalk|column@hand|Taps her free fingertips down the joints of her other hand, then takes one narrow step.|The fingertip count reaches five. Sidestep the extending wrist and strike its pink collar as the column collapses.
The Lapidary|sway|fan@hand|Turns an open fan of polished metacarpals edge-first while walking around its reflection.|The blades gather into one line over his wrist. Block the downward cut and return against the joint as the fan opens.
Flint Dentist|stoop|pick@jaw|Leans forward to brace the jaw against his palm and probes the ground a pace ahead.|The jawbone clicks once against his index finger. Evade the short jab and touch the point where it enters his cheek.
Level Keeper|brace|lens@shoulder|Stops at each seam, squaring the feet before rotating the eye on her shoulder.|The pupil tracks up through the shoulder socket. Catch the high hollow ring and put it back through the eye.
Bob Carrier|stalk|plumb@hip|Lets the plumb bob strike his knee once to mark each footfall.|The bob goes silent when he lifts the hip. Guard the rising diagonal and strike the cord as the weight falls away.
The Core Librarian|kneel|column@chest|Holds the stone sternum upright with both hands while the knees crawl along a shelf.|She takes both hands away at once. Step outside the extending sternum and counter between the bottom two blocks.
Surveyor in Debt|sway|plumb@shoulder|Steps around the weight swinging from his collar, his head inclining with each turn.|The lead weight climbs behind his head. Duck the return across his chest and strike beneath the raised collar.
Lime Mourner|stalk|geode@shoulder|Walks with one shoulder high under a coating of lime; the geode scrapes the wall on each turn.|The crust opens around the shoulder socket. Catch the bright middle ring and send it back through the opening.
Shingle Porter|stride|fault@back|Carries a stack of growing shoulder blades, leaning forward until they settle like shingles.|She twists to show their thin edges. Guard the reverse rake and answer at the lowest blade.
The Fault Foreman|brace|fan@shoulder|Takes three stamping steps and pauses to let the fan behind his collar spread.|The fan shuts with a clap. Brace against the broad shoulder swing, then strike its exposed orange socket.
Rind Chanter|sway|seam@shoulder|Walks with one ear lowered toward the pair of lips that sings inside the collar.|The second mouth falls silent. Leave the line of its forward snap and touch the hinge before the song returns.
Pocket Driller|kneel|column@hip|Advances one knee at a time with the column braced under the arm like a crutch.|The hip stack folds down and her heel lifts. Step outside the sideways drive and cut the unweighted hip.
Counterweight Boy|stoop|plumb@chest|Uses both wrists to stop the chest weight swinging whenever he changes direction.|He lets the weight drop between his wrists. Duck the upswing and answer at the collar while it hangs beyond him.
The Lift Engineer|stride|pick@back|Carries the hooked spine horizontally by folding deep at the waist, then straightens to turn.|Her spine hook rises over the right shoulder. Block its inward descent and hit its soft base as she bends.
Lode Assayer|stalk|geode@jaw|Reads glints in the hollow cheek with a small turn of the head at every threshold.|Its teeth flash in sequence. Catch the last ring of the volley and return it through the unlit cheek.
Nodule Nurse|kneel|lens@chest|Parts the lapels over her chest eye and turns it toward each fresh footprint before rising.|The eye fogs and then clears. Intercept the low ring and aim straight into the clear lens.
Spawl Packer|brace|fault@hand|Carries his sliding finger plates cupped in the other hand when he takes a long step.|All five plates flatten against his palm. Guard the broad slap and thrust beneath the folded fingers.
The Last Measurement|stilt|column@back|Straightens her long back against its measuring stack, growing a block taller before each step.|Four blocks lift. Dodge when the fifth leans over her head; the bottom block hangs loose during the bow.
Tailings Scout|kneel|fault@jaw|Runs in a low squat, one hand steadying the little rattling plates along the jaw.|The plates click twice before the head rises. Step away from the low rake and touch the soft cheek.
Fault Cantor|stilt|geode@chest|Walks the upper galleries upright, tipping a hollow ribcage toward the shafts to hear its echo.|Five teeth in the chest chime in order. Catch the centre ring and return it between the ribs before the echo fades.
Assay Double|stalk|lens@hand|At a mirror he measures your reach with his open lens hand and copies your stance one beat late.|He raises the heel you just lowered and aims the palm at your old guard. Feint, then return his ring through the stranded pupil.
"""

CIRCUS = """
Ticket Taker|kneel|mask@hand|Walks in a deep crouch with the palm-mask at the height of a customer's coin.|The mask turns away from you. Guard the returning slap and strike the pink seam beside its ear.
Tent Dresser|stoop|tent@shoulder|Carries a little canopy of her own skin over one shoulder and ducks it under every lintel.|The tasselled hem lifts clear of her elbow. Duck the sleeve sweep and answer under the raised canopy.
Flying Pin Boy|stalk|pins@chest|Lets his heels rise off the boards when the clubs growing from his chest come level.|The central bulb touches both neighbours. Catch the middle shot and return it to the vacant mount.
The Gate Hoop|stride|hoop@hand|Walks through the gate with the hoop fused to her hand. She points the long foot, passes her weight over the toe and lifts the hoop clear of her ankle.|She frames your chest in the ring at her wrist. Step outside the rim as she drives her arm forward, then answer against the red attachment as she bows.
Streamer Tailor|sway|ribbon@hand|Unwinds the streamer from his knuckles one finger at a time as he circles.|The tip hangs motionless while the wrist folds back. Guard the reverse flick and cut the slack root.
Ring Porter|brace|hoop@hip|Turns sideways to bring the loop of pelvic bone through the narrow prop gate.|His hip and shoulder briefly align behind the hoop. Leave its line before he drives sideways and hit its raw-coloured bursa.
Pointe Mistress|stilt|stilts@hand|Marks each toe placement with a tap of the three finger pegs.|The tallest peg points up beside her face. Dodge the falling hand-fence and strike her planted ankle.
The Laugh Collector|stoop|mask@jaw|Wipes the fixed mask at his cheek on his shoulder between each two dragging steps.|The painted eye shuts while the real one follows you. Guard the rising headbutt and touch the exposed ear.
Porcelain Usher|stalk|mask@shoulder|Escorts an invisible patron with the painted shoulder-face held politely level.|The hollow eye turns inward. Step aside from the shoulder charge and return to the seam as the head tips back.
Cheek Clapper|sway|drum@jaw|Steps on the rebound of the little beater fused beside her cheek.|The beater stops above the membrane. Catch the first pulse and aim it into the loose hide.
Cord Handler|kneel|rope@hand|Gathering the trailing wrist cord with his other hand, he crosses the boards on bent knees.|The cord tightens in a loop around his knuckles. Block the low lash and cut the knot as it slips.
The Vanishing Bedmaker|brace|tent@back|Carries a folded skin canopy on his back and turns by leaning one elbow into its frame.|A little bone flag leans over his hat. Move off the line before he unfolds the canopy in a straight rush.
Wing Understudy|stalk|ribbon@shoulder|Lets one shoulder fall behind, flashing a thin ribbon on each half-turn.|The outside shoulder rolls and the ribbon points at your collar. Guard across that line and touch its base.
Sawhorse Usher|brace|stilts@hip|Travels sideways, letting three ivory rungs at the hip clear the scenery one by one.|The shortest peg drops first. Evade toward that side before the longer pegs scythe across.
Foul Juggler|sway|pins@hand|Throws one open hand high as the three pin-like fingers on the other hand tilt in reply.|Two bulbs dip and one stays erect. Catch the shot from the upright finger and return it to the empty socket.
The Drum Major|stride|drum@chest|Marches with knees high enough to nudge the drum grown from his sternum.|The side beater traces a circle and pauses. Intercept the central sound ring and return through the vibrating hide.
Hat Liner|kneel|tent@head|Hitches a fringe of skin above her eyes while sliding one knee along the boards.|The flag at the crown bows sideways. Guard the brim-swipe and return under the raised fringe.
Counterbalance|stilt|pins@shoulder|Holds her opposite arm out as a bar while three shoulder knobs lean outward.|The two outer pins rock away from the centre. Catch the still centre shot and return it to her neck socket.
Loop Swallower|stoop|hoop@jaw|Carries his jaw loop on one hand while the other arm balances its forward pull.|The hand drops away and the loop turns edge-on. Sidestep the narrow lunge and counter below the chin.
The Ladder Artist|brace|rope@chest|Lets the cord of vertebrae over his breast take the weight of his swinging arms.|Its hooked tip taps the breast twice. Duck the lateral lash and answer as the cord droops over his belt.
Crinoline Valet|stalk|ribbon@hip|Crosses her feet between the trailing folds and catches the ribbons on her hip with a thumb.|The last ribbon tightens into a bud. Guard the unfurling hip cut and counter at the lifted hem.
Paint Keeper|sway|mask@chest|Sweeps both hands around the plaster face in her bodice whenever its eye turns.|The mask stops moving but her shoulders turn. Brace for the body-check and return to the loosened seam.
The Passing Hat|stride|tent@hip|Walks with the canopy of one hip raised like a tipping hat, the other hand saluting.|The flag points at the floor. Step outside its shadow before the skirt drops and strike the upper seam.
The Peg Choir|brace|pins@back|Swings the arms loosely as if conducting the three notes played by his back.|The middle note rings long. Catch its forward bulb as he turns and return into the empty middle mount.
Ribbon Fitter|kneel|ribbon@chest|Pins one end of the chest ribbon to the boards with a knee before pulling herself forward.|A taut diagonal runs from her chest to the floor. Step over the line before she draws it sharply back.
Suture Walker|stilt|stilts@back|Balances the rack of spines up her back while walking heel to toe on the seam of a plank.|The three pegs overlap in profile. Dodge the backward rake and counter at the uncovered nape.
Snare Sweeper|stoop|drum@hand|Knocks his wrist drum against each knee and advances between knocks.|The rim shivers while the centre stays quiet. Catch the middle pulse and return it to the palm.
The Catcher's Mouth|brace|hoop@shoulder|Slips the opposite wrist through his shoulder loop each time he changes lead foot.|The wrist disappears behind the ring. Guard the emerging uppercut and answer against the red bursa.
Aerial Rigger|sway|rope@shoulder|Throws the shoulder cord ahead to balance each long stride under the rafters.|A taut section points at your far shoulder. Block the downward hook and counter when the rope slackens.
Left Shoe Alone|stoop|stilts@jaw|Peers sideways past the cheek pegs and rubs one shoe on the boards as if marking a landing.|The lowest jaw peg scrapes the ground. Dodge its rising rake and counter the exposed chin.
Parade Marshal|stride|mask@hip|Keeps a porcelain hip-face turned toward an empty grandstand while walking a figure eight.|Both painted eyeholes level. Guard the side-step bash and hit the mask seam as the body turns away.
The Closing Act|stilt|hoop@chest|Puts each hand in turn through the loop at his chest in a final silent flourish.|Two palms disappear within the ring. Dodge the straight double shove and answer between the crossed wrists.
Call Sheet|kneel|pins@jaw|Crouches under the ropes to count the light with the three bone pins beneath his chin.|Two bulbs dip while the mute one stays upright. Catch its ring and return it before the head lowers.
Announcer of Falls|stilt|drum@shoulder|Carries his shoulder drum level with a listener's ear as he marches between floors.|The side beater rises slowly. Intercept the central sound ring and return it to the skin while it hangs loose.
Curtain Double|sway|mask@hand|At the dressing mirror she mimics your bow while holding the painted palm exactly where your face should be.|Your guard reappears reversed on her free arm. Change hands and answer through the seam as she lowers the palm-face.
"""

POLAR = """
Brine Sifter|kneel|baleen@hand|Kneels and drags the bone teeth on the working hand through the loose crust, following the furrow on one boot.|The little teeth close from the thumb outward. Step across their final line and counter at the upper row of knuckles.
Ice Watchman|stalk|hood@shoulder|Turns the hollow shoulder toward each blind corner before he dares to advance.|The bright eye drops within its hood. Intercept the low ring and send it back through the hollow.
Float Tender|sway|bladder@hip|Walks with one hand holding down the three buoyant sacs at her hip.|The middle sac turns glassy when she raises her hand. Catch its ring between the two outer beads and return it through the soft valve.
The Tuning Fork|stoop|antler@jaw|The listener walks with her forked cheek just above the ice. She plants a boot, passes a hand over the boot print and lifts her face to catch the echo.|A single prong at her cheek vibrates and the free arm draws back. Guard the sideways rake as she swings through; the glowing cheek root stays exposed while she straightens.
Snow Reader|kneel|whisk@hand|Walks the fingertips of one hand across her wrist feelers before setting down her next foot.|All seven tips lean toward a shoulder. Lean past the probing rake and strike the exposed stalk.
Cairn Builder|stilt|berg@back|Carries a row of vertebral ice points upright, using one arm as a balancing pole.|The tallest spine dips on the near side. Leave the path of the backward lunge and counter at his neck when he bends.
Wake Dancer|stride|fluke@shoulder|Raises one shoulder fin to help her turn on a slick heel, then draws both arms in.|The broad fin rolls toward you. Duck the horizontal pass and answer at its bright joint.
The Socket Diver|brace|hood@hand|Takes wide sidesteps with the breathing hood growing from his palm pressed against his cheek.|The palm uncovers his face and the green iris centres. Catch the blue ring and return through the open hood.
Drift Surveyor|stalk|tusk@hand|Leans into the forward tusk of his hand to test the crust before each ankle crosses.|His tusk describes a crescent on the ice. Step across it before he drives forward and answer at the wrist.
Pelt Bailer|stoop|baleen@jaw|Brushes powder aside with the fringe beneath her jaw and turns her eyes sideways to read the floor.|The fringe opens in the middle as her knee bends. Guard the rising jaw scrape and counter at the upper gum.
Stove Doctor|sway|bladder@chest|Lets warm air rise in the chest sacs before rolling his shoulders into another step.|One sac pales between two dark valves. Catch its hollow bead and return it to the sagging centre of the breast.
The Pressure Gardener|brace|berg@shoulder|Carries an ice garden at one shoulder and props his wrist underneath it when the floor shifts.|The crown lifts in staggered points. Dodge the shoulder surge and hit the warm graft while his wrist finds it again.
Melt Listener|kneel|hood@jaw|Kneels with the hooded cheek against the floor and watches one finger tremble on the ice.|The iris rolls up from the rim. Catch its ring and return it before the head settles back down.
Fluke Dresser|stilt|fluke@hand|Folds two long flukes around her opposite wrist to keep the fins clear of the snow.|The broad lobe folds inward. Guard the free lobe's whip and answer at the joined wrist.
Spindle Keeper|sway|whisk@hip|Turns on one heel, listening to the ice through the feelers growing from her pelvis.|One tip stays motionless. Cross to its far side before the hip sweeps and counter at the bundled roots.
The Pack Bellows|stoop|bladder@back|Holds the sides of his neck as warm pulses travel up a stack of sacs behind his shoulders.|One pulse stays trapped in the centre sac. Intercept the first loose bead and send it back while he twists to breathe.
Current Pilot|brace|fluke@hip|Sculls her split hip fin against the air and lets her boots slide backward in its wake.|One lobe taps her thigh twice. Duck the cut from the quiet lobe and counter at the pelvic root.
Core Cutter|stride|tusk@shoulder|Hooks a curving shoulder tusk against the ice while his legs slide into place.|He pulls his neck free with a squeal. Block the upward scoop and touch the exposed bulb after the sweep.
Lichen Counter|kneel|antler@hand|Counts branch buds on his palm before stretching over his front knee to advance.|The outside prong reddens. Step inside the wide fork's path and counter at the base of his thumb.
The Filter Sister|stalk|baleen@chest|Walks into the wind with the collar spread over her rib comb and one hand holding each lapel.|A shiver passes down the fringe. Lean clear as she turns the comb across the aisle, then hit the upper rib.
Calving Steward|stoop|berg@hip|Shifts his mantle of ice outcrops over one hip while walking with a rolling sailor's gait.|A loose point tilts above his belt. Evade the plunging hip and answer at the bright patch under the ridge.
Hooded Guide|stride|hood@chest|Uses both arms to shade the dark eye in her breast, leaving the feet to feel ahead.|The chest hood tips back. Catch the ring beneath its iris and return it before the arms close.
Flurry Rigger|stilt|bladder@shoulder|Lets one shoulder sac lift his elbow and swing his feet into the next narrow track.|A taut sac tilts beneath the raised elbow. Catch the hollow outer bead and return it into that sagging sac.
The Hearing Sledge|brace|whisk@jaw|Descends the slope on spread heels while the glowing whiskers of her chin read the air.|The jaw points all seven ends along a line. Sidestep the probing thrust and touch the underside of the chin.
Lance Warden|stalk|tusk@jaw|Traces a spiral beside her boot with a low bend of her tusked cheek.|The tip stops leaving a track and her shoulders square. Leave the straight jab and hit the warm root during recoil.
Cutwater Roper|sway|baleen@shoulder|Presents his combed shoulder to the draft while both hands hold an imaginary rope.|The comb snaps upward and casts a narrow shadow. Guard the falling shoulder rake and counter at its red gum.
Snowblind Rooter|kneel|antler@shoulder|Drives the bent shoulder against packed snow and shuffles his knees after the loosened crust.|The leading branch levels. Evade toward the short side of the fork and answer behind its root.
The Open Lead|brace|hood@hip|Moves around the dark patches with one palm over the watching eye at his belt.|The pupil slides to the near rim. Catch the centre ring of the three-ring spread and turn it through the opening.
Brash Gleaner|stalk|whisk@shoulder|Slips below shoulder height and first threads the feelers of her collar through every gap.|The central tip bends backward. Dodge the probing pass and strike her uncovered shoulder blade.
Rime Broker|sway|berg@hand|Weighs a shifting crown of ice on one palm, walking around it without lowering the elbow.|Three points shake and one stays still. Leave that line before his palm lunges and respond at the warm wrist.
The Flipper Crutch|kneel|fluke@back|Rolls the fins emerging at his waist against the wall to lift one knee off the ground.|Both lobes crease at once. Guard the backward clap and counter at the spine between the fins.
The Last Breather|stilt|hood@back|Steps high with her head bowed, breathing through an upward-looking hood between her shoulder blades.|She turns her back until the hood faces you. Catch the first ring and return it through the pupil while she inhales.
Sleet Scout|kneel|whisk@hip|Kneels under the door lintel and lets the hip feelers test each threshold before crossing.|One feeler goes rigid. Move aside from the low dash and counter before its knee finds the floor again.
Aurora Caller|stilt|bladder@jaw|Walks the upper galleries with luminous sacs beneath the chin rocking against the collar.|The high sac pulses twice. Catch the following centre ring and return into that sac while it fades.
Warm Shadow|sway|fluke@hand|Replays your stance against the frost-glass and fans its wrist flukes to mimic the shape of your open hand.|The flukes repeat your last reach a beat late. Switch the guard and counter against the exposed wrist fold.
"""

HOUSE = """
Threshold Porter|kneel|lintel@hand|Kneels to slide a bony little doorframe on his hand around each boot before taking a step.|The top beam dips to the right. Guard the dropping wrist-corner and counter the fleshy hinge.
Drain Slipper|stoop|gutter@jaw|Walks with his bent jaw pipe scraping the wall; his other hand catches the drips.|The pipe lips widen. Catch the hollow centre drop and send it back before the jaw settles.
Porch Watcher|stalk|rafters@back|Slides along the baseboard sideways so the trusses above her shoulders keep inside the eaves.|The rear pair of rafters touch. Duck her reverse shoulder turn and answer at the knot inside the framing.
The Tenant Below|brace|stairs@shoulder|A narrow stair climbs out of his left shoulder. His knees buckle slightly under each imagined footfall; he plants his heel, takes the weight on his hip, then dares the next step.|The top tread sinks and he raises his empty hand to balance. Leave the line of his shoulder shove and strike the soft gum beneath the lowest tread as he stoops.
Vent Cleaner|kneel|duct@hand|Turns on one heel to listen down the hollow duct at his wrist before lowering his other knee.|All the rings line up with your shoulder. Catch the rising middle ring and send it back down the vent.
Mullion Setter|stilt|lintel@shoulder|Keeps one shin straight as a jamb and turns his shoulder frame like a hinged door.|One corner of the beam lifts. Guard its sideways slam and touch the soft hinge while the free arm steadies it.
Keyhole Surveyor|sway|arch@hip|Leans to preserve the daylight through his hip arch as he sidles through a door.|His hand covers the little opening. Dodge the hip check and counter at the green lock when his hand slips.
The Shutter Widow|stoop|shutter@chest|Stays bent over the slats in her breast and keeps their cord looped around one thumb.|The lowest slat opens first. Block the rising elbow and cut the green cord while her fingers are spread.
Tile Witness|stalk|tile@hand|Walks with her tiled palm flush to the wall, peeling it away only to cross the doorway.|One wrist tile lifts. Duck the horizontal slice and answer behind the loosened edge.
Stair Rod Keeper|sway|stairs@hip|Pushes the uppermost hip tread down with her thumb to lever the leg into its next step.|Pink joints ripple upward. Sidestep the extending hip and hit the loose first tread during the turn.
Cistern Hand|kneel|duct@jaw|Palms the drops from his cheek duct one by one while he shuffles around the cistern.|The drops stop. Intercept the middle bubble and return it through the rings before the cheek contracts.
The Load-Bearing Son|brace|lintel@chest|Lifts his elbows to support the little frame across his sternum before the chest takes his weight.|His elbows fall and the lintel inclines toward your shoulder. Guard the descending corner, then answer beside the pale post.
Shutter Fitter|stalk|shutter@jaw|Speaks through slats moving on his jaw as he walks the draft under the sill.|The slats all turn edge-on. Sidestep the face-first rush and strike their loosening cord as he turns.
Cornice Steward|stilt|gutter@hand|Catches the eaves with his hooked pipe wrist to swing himself around each post.|The pipe lip turns straight out. Catch the centre drop and return it before the palm reattaches.
Soft Landing|kneel|stairs@hand|Taps successive treads of the palm against the floor while drawing one knee forward.|The steps lift in reverse order. Guard the falling stair edge and answer at the pink underside.
The Rafter Dogman|brace|rafters@chest|Rounds his shoulders to bow the trusses growing from his sternum, then opens the chest for each stride.|The front truss pops upright. Evade the body-check and aim between the crossed ribs as he exhales.
Grout Reader|sway|tile@jaw|Taps the tiles on her cheek with one nail and follows the one that rings hollow.|The shiny plates turn dull as they tilt. Duck her sideways head cut and strike behind the lowest tile.
Lint Sweeper|stoop|gutter@shoulder|Skims her pipe shoulder along the baseboard with the near knee folded sharply.|The pipe turns from floor to chest. Catch the hollow centre drop and return it against the exposed lip.
Hatch Attendant|kneel|arch@hand|Pushes a boot through his own wrist arch as if escaping a low hatch and pulls himself after it.|The wrist opening twists to the left. Guard the returning swing and thrust through the aperture.
The Empty Cupboard|brace|shutter@back|Takes two sideways steps to each breath from the louvres along his back.|The rear slats stop halfway open. Brace for the broadside shove and answer at the jammed cord as he turns.
Flue Nurse|stilt|duct@shoulder|Balances a hand beneath the open shoulder vent on every sharp intake of air.|The far ring pales. Catch the central pulse and return through all five rings while her head leans aside.
Ridge Hand|kneel|rafters@hand|Puts the roofed knuckles flat against the wall and climbs her body under them to reach the next stone.|The pink knot moves toward one rafter. Guard on that side and answer inside the tilted truss.
Skirting Cutter|stoop|tile@hip|Walks with the tiled hip against the baseboard and one arm stretched sideways for balance.|The last plate lifts away. Sidestep his forward rake and strike between the hip and dropping arm.
The Door That Kneels|kneel|arch@chest|Folds one knee to bring the arch grown from her ribs to the height of every passing head.|The portal buckles at one spring. Dodge the downward ram and expose the pale keystone joint.
Chimney Porter|stride|duct@hip|Carries warm air in the vent at her belt and tests the draft with her free hand before turning.|The duct opens wider than her palm. Intercept the middle ring of the rising volley and return it downwind.
Closet Clerk|kneel|shutter@hand|Counts his fingertips through the sliding slats on his palm before setting one foot ahead.|The top slat knocks three times. Block its downward clap and counter behind the wrist.
Gable Tenant|stoop|rafters@shoulder|Turns each shoulder through the roof frame of the other before slipping between two posts.|One truss twists against the grain. Move clear of the rising roof edge and strike the cord within.
The Gutter Singer|sway|gutter@chest|Walks a measured diagonal with fluid running between the drainbone on his breast and his throat.|A dry gasp precedes three drops. Catch the middle hollow drop and return through the raised drain lip.
The Laid Table|brace|tile@shoulder|Carries six shoulder tiles level as a serving tray until his free arm drops for a turn.|The tray leans toward your shoulder. Guard the falling edge and return at the green support underneath.
False Riser|stalk|stairs@back|Climbs an invisible staircase, lifting one heel for each click of the vertebral treads.|The top tread slips loose. Leave the line of his backward surge and answer between the last two risers.
Mortar Inspector|stride|lintel@hip|Keeps his small pelvic doorframe vertical while the shoulders weave around the missing doorway.|The beam rises like a latch. Duck his sideways turn and answer at the hinge during the next step.
The House at Rest|stilt|arch@shoulder|Advances slowly enough for the shoulder arch to settle after each lift of the opposite foot.|The arch leans left until the keystone glows. Dodge its fall and strike the inside spring.
Joist Scout|kneel|rafters@hip|Ducks beneath the low threshold, feeling for gaps with the little roof built into his pelvis.|The rear frame pops upright. Step across the low rush and answer at the uncovered knot.
Hallway Voice|stilt|duct@chest|Sends a breath ahead through his sternum and follows its returning echo between floors.|Five rings close in sequence. Intercept the first hollow pulse and return into the open windpipe.
The Other Private Door|sway|lintel@hand|Mirrors your stance from an empty doorway, raising a frame in her palm to the exact height of your shoulders.|She copies your last guard through the opposite jamb. Shift aim and strike the soft hinge while the frame is level.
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



# These grafts occupy the named socket of an otherwise legible human figure.
ORGAN_DETAIL = {
    'geode':'a hollow mineral cuff with five ochre teeth',
    'fault':'five cheekbone slabs separated by shallow seams of living gum',
    'pick':'a crooked, chalk-edged bone pick and its swollen flexor',
    'lens':'an exposed pupil mounted in a cloudy oval of quartz',
    'column':'a leaning stack of vertebral blocks with soft orange joints',
    'fan':'seven thin plates radiating from a single coloured tendon',
    'plumb':'a pendulum of hot stone on a cord of skin',
    'seam':'two mineral lips lined with small, inward-facing teeth',
    'hoop':'a continuous collarbone ring and a wine-red bursa',
    'ribbon':'a long flat streamer of rosy muscle with lacquered edges',
    'pins':'three slender club bones with swollen red tips',
    'mask':'a smooth ivory face with unequal eye holes and a fleshy ear',
    'tent':'a small skirted skin canopy ending in one ivory flagstaff',
    'drum':'a taut drum of skin with a beater sprouting beside it',
    'stilts':'three peg bones which climb in uneven steps',
    'rope':'a rope of tiny vertebrae ending in a flexible red hook',
    'baleen':'seven tapering ivory teeth suspended from one soft blue lip',
    'bladder':'three luminous blue-green bladders with dark pressure valves',
    'antler':'a narrow fork of ivory bone rooted in a warm turquoise bulb',
    'hood':'a pale hood enclosing a single off-centre eye',
    'fluke':'a pair of fleshy flukes with cold blue edges',
    'tusk':'a long recurved tooth layered like frozen seawater',
    'berg':'four ice-like outcrops and one warm bead of exposed cartilage',
    'whisk':'a fan of seven thin tactile hairs with luminous tips',
    'lintel':'a miniature bone doorway with one living hinge',
    'stairs':'five squared bone stairs on separate pads of pink gum',
    'shutter':'overlapping ivory slats drawn together by a green cord',
    'arch':'an open rib arch with a yielding keystone',
    'gutter':'a bent drainbone with a moist circular lip',
    'rafters':'three trusses stretched over a knot of muscle',
    'duct':'a telescoping windpipe enclosed by five concentric bone rings',
    'tile':'six overlapping slabs of cheekbone held together by soft grout',
}
SITES={'chest':'sternum','jaw':'cheek and jaw','shoulder':'outer shoulder','hip':'iliac crest',
       'head':'cranial vault','hand':'working wrist and hand','back':'upper spine'}
BODIES = [
    ('slight, narrow-shouldered', 1.49,.78), ('heavyset',1.64,1.30),
    ('long-limbed',1.91,.86), ('broad-shouldered',1.85,1.18),
    ('short-waisted',1.57,1.06), ('gaunt',1.78,.74),
    ('stocky',1.59,1.32), ('towering',2.03,1.06),
]
QUOTES = {
    'kneel':'Dungeon Master, Giggler. Its low surprise rush becomes a human figure dropping below the line of sight.',
    'stilt':'Bloodborne, Church Giant. Its high centre of mass becomes a tall worker placing each heel deliberately.',
    'brace':'Bloodborne, Brick Troll. A blunt, readable shoulder load sets up the committed attack.',
    'stride':'Bloodborne, Huntsman. The familiar forward walk gives the approaching graft a measurable rhythm.',
    'sway':'Bloodborne, Witch of Hemwick. A recognisable older human gesture becomes an unsteady change of bearing.',
    'stalk':'Dungeon Master, Giggler. The scout’s evasive change of direction is transferred to a human knee and hip.',
    'stoop':'Bloodborne, Kidnapper. The silhouette of a burden carried close to the back becomes an organic load.',
}
MIMIC_ROLES=[
    ['weigh clerk','sieve tender','seal keeper','core bearer','lime porter','level reader','wage steward','reliquary custodian'],
    ['ticket girl','rope dresser','paint mixer','peg sorter','hat passer','mask keeper','snare porter','collector'],
    ['ration keeper','stove nurse','bait packer','auger custodian','oil tender','medicine carrier','winch operator','specimen keeper'],
    ['parcel clerk','key keeper','tile glazer','tool steward','linen maid','valve tender','ash porter','rent collector'],
]

def graft(body, design, socket, site, side, scale, pose):
    root=list(socket)
    if site in ('hip','shoulder','hand','jaw'):
        root[0]+=side*(.064 if site=='jaw' else .035)*scale
    if site in ('jaw','head','chest','hand'): root[2]+=.047*scale
    amount={'hand':.78,'shoulder':.79,'jaw':.50,'hip':.69,'chest':.67,
            'back':.85,'head':.55}[site]*scale
    inclination={'hand':-57,'shoulder':-25,'hip':-47,'jaw':-49,
                 'chest':-7,'back':-9,'head':-8}[site]
    if pose=='tell': inclination+=17
    if pose=='strike': inclination-=15
    r=math.radians(inclination*side)
    temp=Body()
    organ(temp,design,(0,0,0),side)
    for k,x,y,z,a,b,c,m,tilt in temp.parts:
        u=(x*math.cos(r)-y*math.sin(r))*amount
        v=(x*math.sin(r)+y*math.cos(r))*amount
        body.part(k,root[0]+u,root[1]+v,root[2]+z*amount,
                  a*amount,b*amount,c*amount,m,round(tilt+inclination*side,2))


def livery(body, points, family, idx, scale, bulk, side):
    # Fused workwear makes even a rear elevation readable. Secondary markings
    # alternate by trade, while the central body and hands stay exposed.
    mode=(idx%4+idx//4)%4
    def add(site,kind,dx,dy,dz,a,b,c,mat,tilt=0):
        x,y,z=points[site]
        body.part(kind,x+dx*scale,y+dy*scale,z+dz*scale,a*scale,b*scale,c*scale,mat,tilt)
    belt=(.158*bulk,.049,.12*bulk)
    if family==0:
        add('pelvis','egg',0,.018,.005,*belt,3)
        # Mineral apron laces are calcified into the breast and shoulder.
        for s in (-1,1):
            add('chest','egg',s*.095,.018,-.015,.020,.183,.024,3,-s*16)
        add('hip','box',side*.066,-.15,.048,.083,.15,.058,3,-side*9)
        for i in range(2+idx%3):
            add('back','box',-side*(.055+i*.018),-.027-i*.039,-.026,.092,.032,.039,1,side*9)
        if mode==0:
            add('head','egg',0,.083,-.008,.109,.046,.117,3)
            add('head','box',.024,.076,.084,.067,.027,.048,1,4)
        elif mode==1:
            add('offshoulder','egg',-side*.016,-.025,0,.108,.095,.104,3,-side*13)
            for i in range(3): add('offshoulder','box',-side*.031,-.018-i*.052,.064,.071,.028,.034,1,side*10)
        elif mode==2:
            add('back','box',0,-.077,-.064,.122,.163,.078,3)
            for i in range(3): add('back','box',-.071+.071*i,-.063,-.137,.023,.121,.023,1,8-i*8)
        else:
            add('pelvis','box',0,-.123,.096,.137*bulk,.185,.029,3,side*-4)
            for i in range(3): add('pelvis','box',-.08+i*.078,-.196,.128,.021,.065,.016,1,-7+i*6)
        return ['A short-billed mineral cap shadows the brow.','A plated ore pad covers the other shoulder.',
                'Three sample rods ride a pack grown into the back.','An assayer’s dark apron hangs from a calcified belt.'][mode]
    if family==1:
        add('pelvis','egg',0,.052,.006,*belt,2)
        for i in range(4):
            add('back','ring',side*(.043+.025*i),-.02-i*.048,-.014,.039,.045,.018,1,side*13)
            add('back','egg',side*(.050+.025*i),-.084-i*.048,-.014,.027,.056,.022,2,side*-11)
        add('knee','egg',0,0,.034,.064,.057,.032,2)
        if mode==0:
            for i in range(5): add('chest','cone',-.119+.06*i,.065+.019*abs(2-i),.012,.045,.076,.035,1,161+i*7)
        elif mode==1:
            for i in range(5): add('pelvis','egg',side*(.10+.014*i),-.07-.036*i,(-.08+i*.044),.046,.137,.039,2,-side*(12+i*4))
        elif mode==2:
            add('head','cone',side*.045,.192,-.02,.079,.123,.064,1,-side*14)
            add('head','egg',side*.072,.312,-.02,.031,.034,.03,2)
        else:
            add('shoulder','egg',side*.020,-.025,.007,.117,.072,.088,2,side*-12)
            for i in range(4): add('shoulder','egg',side*(.006+i*.026),-.086-.009*i,.049,.020,.065,.022,1,side*12)
        return ['An ivory ruff folds into the skin at the collar.','A half-skirt of crimson tendon hangs from one side of the belt.',
                'A small pointed cap and its pompon have taken root in the scalp.','A bright epaulette grows ivory fringe over the working arm.'][mode]
    if family==2:
        for i in range(4):
            add('back','egg',side*(.06+i*.018),-.015-i*.052,-.026,.044,.061,.045,2,-side*12)
            add('back','cone',side*(.06+i*.018),.055-i*.052,-.026,.028,.048,.028,1,-side*11)
        for site in ('foot','offfoot'):
            add(site,'egg',0,.003,0,.072*bulk,.090,.084,3)
            add(site,'egg',0,-.034,.067,.076*bulk,.053,.141,3)
        if mode==0:
            add('head','ring',0,-.018,-.029,.132,.148,.086,1,side*3)
        elif mode==1:
            add('chest','egg',0,.007,-.001,.151*bulk,.15,.039,3)
            for s in (-1,1): add('chest','egg',s*.107,.075,.023,.036,.091,.022,1,-s*21)
        elif mode==2:
            for s in (-1,1):
                add('back','egg',s*.115,-.05,-.042,.056,.197,.036,0,-s*16)
                add('back','cone',s*.151,-.227,-.044,.05,.077,.034,1,s*157)
        else:
            for s in (-1,1): add('head','egg',s*.092,-.008,0,.043,.073,.071,3)
            add('head','egg',0,.076,-.023,.095,.042,.076,1)
        return ['A pelt hood frames the human brow.','A dark dive bib stiffens over the ribs.',
                'Paired fins hang from the shoulder blades like coat tails.','A bony band joins the thick ear coverings over the crown.'][mode]
    add('pelvis','egg',0,.044,.005,*belt,3)
    for i in range(4):
        add('back','box',side*.024,.022-.073*i,-.02,.106-.01*i,.041,.045,1,side*(3+i))
    if mode==0:
        for s in (-1,1): add('chest','box',s*.072,.082,0,.054,.072,.027,3,-s*23)
    elif mode==1:
        add('chest','box',0,-.062,.015,.122*bulk,.172,.030,3,side*-4)
        for i in range(3): add('chest','box',-.068+i*.064,-.139,.049,.024,.044,.014,2)
    elif mode==2:
        add('offshoulder','box',-side*.021,.003,-.006,.095,.082,.107,1,-side*9)
        add('offshoulder','box',-side*.035,-.07,0,.083,.051,.097,3,-side*9)
    else:
        add('back','box',-.066,-.063,-.045,.060,.155,.040,3,-9)
        add('back','box',.066,-.063,-.045,.060,.155,.040,3,9)
        add('back','box',0,.069,-.064,.138,.047,.046,1)
    return ['Dark lapels harden where they touch the collarbones.','A bib apron has three squares of green muscle stitched into the pocket.',
            'The unburdened shoulder wears a stepped plaster pauldron.','Two shutter-like coat tails descend from a moulding across the back.'][mode]


def character(family, idx, pose='idle', mimic=False):
    cfg=CONFIG[family]
    if mimic:
        floor=idx-35
        design,site=cfg['organ'],('hand','jaw','shoulder','chest')[floor%4]
        stance=('kneel','stoop','kneel','stalk','kneel','brace','kneel','stoop')[floor]
        name=cfg['mimic']+' · '+cfg['disguises'][floor]
    else:
        name,stance,growth,gait,attack=cfg['data'].strip().splitlines()[idx].split('|')
        design,site=growth.split('@')
    bodytype=(idx+2*(idx//4)+family)%len(BODIES)
    build,height,bulk=BODIES[bodytype]
    if idx==32: build,height,bulk='compact',1.37,.89
    if idx==33: build,height,bulk='towering',2.02,.98
    if idx==34: build,height,bulk='narrow-shouldered',1.76,.94
    if mimic: height=.99+.055*(floor%3); bulk=.93+.04*(floor%4)
    if stance=='stilt': height=max(height,1.87)
    actual_stance='stride' if stance=='stilt' else stance
    if family==3 and idx==3: side=-1
    else: side=1 if (idx//2+idx//4+family)%2==0 else -1
    base,sockets=figure(height=height,bulk=bulk,stance=actual_stance,pose=pose,side=side,seed=family*43+idx)
    body=Body()
    body.parts=base
    scale=height/1.75
    detail=livery(body,sockets,family,idx,scale,bulk,side)
    graft(body,design,sockets[site],site,side,scale,pose)
    if mimic:
        case=Body()
        shell(case,floor)
        # The folding figure stoops behind the front panel, with hips and
        # knees clearing the sides. The skull and both arms remain legible.
        sx=.70 if floor!=7 else .78
        for k,x,y,z,a,b,c,m,r in case.scaled(sx,.67,.67):
            body.part(k,x,y,z+.13,a,b,c,m,r)
        role=MIMIC_ROLES[family][floor]
        prop=cfg['disguises'][floor].lower()
        shape=f'A knee-high {role} unfolds from the {prop}, a human brow and two elbows emerging above the shell. Its {SITES[site]} carries {ORGAN_DETAIL[design]}. {detail}'
        gait=[
            ['Uses the drawer as a counterweight, pulling both knees up before one foot slides free.',
             'Sets the sieve on its edge and rolls it a handspan while shuffling behind its ribs.',
             'Grips the slate case with both arms and peeps sideways above the lip on each turn.',
             'Threads one knee under the rack handle and lets the core samples rattle as the other foot steps.',
             'Carries the hod under one arm, with its geode pressed against the clay to muffle the loose teeth.',
             'Leans the level case against one hip and pivots the body around the outward-opening door.',
             'Drags the little wage box a foot at a time, tapping the casing with a mineral knuckle.',
             'Opens one eye above the reliquary, checks the floor, then carries it forward on bent knees.'],
            ['Bows from inside the ticket drawer and takes a bowlegged step as it slides shut.',
             'Puts a forearm through the rope coffer and walks in a small circle around the trailing end.',
             'Lifts the paint pot onto one thigh and rolls its weight toward the opposite ankle.',
             'Pats the peg chest closed over its shins, then takes a sideways step without rattling the pegs.',
             'Passes the hat basket between a shoulder and hip while one foot crosses in front of the other.',
             'Watches from inside the mask cabinet and pushes it around with one foot like a dressing screen.',
             'Slings the drum case under one arm and marks time with its knees as it moves down the aisle.',
             'Shuffles forward under the collecting box, raising a palm above the slot as if asking for a coin.'],
            ['Drags the ration drawer along its shins and takes two quick steps whenever the ice groans.',
             'Hunches around the stove scuttle to protect a little pocket of warm air at the breast.',
             'Cradles the bait pail over one knee and tests the ice with the other heel before advancing.',
             'Walks one boot directly in front of the other, balancing the auger case along the forearm.',
             'Raises one side of the oil hopper on a swollen sac and slips a foot into the gap.',
             'Shelters behind the medicine safe, moving it around in tiny steps without breaking the seal.',
             'Runs a thumb around the winch housing while kneeling and advances whenever the line goes slack.',
             'Balances the specimen vessel against its belly and walks with both elbows tucked into its sides.'],
            ['Looks above the parcel drawer before raising the hips to move it down the step.',
             'Holds the key coffer tight to muffle the latch and advances while the corridor echoes.',
             'Braces the tile jar between its knees before lifting one foot over the next grout seam.',
             'Tucks a wrist through the tool case handle and pads forward in tiny deliberate cross-steps.',
             'Walks folded over the linen hamper, resting both elbows on its sloping sides at each turn.',
             'Puts one boot outside the stopcock cabinet and uses the door as a lever to change bearing.',
             'Crouches behind the ash pan with bare fingertips pressed to the floor to feel the nearby footsteps.',
             'Rises slowly from inside the rent box to take one full heel step, then folds back below its slot.'],
        ][family][floor]
        tell=['The drawer handle rises like a wrist','The lid tilts exactly as far as its chin',
              'Both elbows climb above the rim','The carrying handle tightens around its arm',
              'The side flares where its knee presses','Its cheek shows beside the hinge',
              'The casing rocks on one raised heel','A pair of knuckles covers the deposit slot'][floor]
        response=['The hand-geode fires three chalk rings. Return the hollow middle ring through its warm centre.',
                  'A painted mask swings out with the upper body. Block its lateral slap and answer behind the ear.',
                  'The sacs tense and release a fan of bubbles. Catch the middle one and send it back into the pale valve.',
                  'A telescoping duct releases a row of rings. Intercept the first and return through the open windpipe.'][family]
        if family==0: response=response.replace('hand-geode','geode')
        attack=tell+'. '+response
        ref='Dungeon Master, Giggler. The furtive retreat becomes a human body folded inside an enticing portable fixture.'
    else:
        shape=f'The {build} figure has {ORGAN_DETAIL[design]} growing from its {SITES[site]}. {detail}'
        ref=QUOTES[stance]
    return dict(name=name,shape=shape,move=gait,attack=attack,reference=ref,parts=body.parts)


KEYS = [
    (['Boot plants','Load passes to hip','Wrist lifts clear'],['Crystal palm sights','Wrist fires rings','Heavy palm sinks']),
    (['Toe points','Weight passes over toe','Hoop clears ankle'],['Ring frames chest','Wrist shoves rim','Bursa stretches']),
    (['Boot plants','Hand feels print','Listener lifts chin'],['Cheek fork quivers','Shoulder drives rake','Bright root exposed']),
    (['Heel plants','Hip takes weight','Trailing foot rises'],['Highest tread sinks','Shoulder drives','Lowest gum opens']),
]


def generate():
    for family,config in enumerate(CONFIG):
        assert len(config['data'].strip().splitlines())==35
        forms=[character(family,i,mimic=i>=35) for i in range(43)]
        gait_labels,attack_labels=KEYS[family]
        def frames(labels,phases):
            return [dict(label=label,parts=character(family,3,pose)['parts']) for label,pose in zip(labels,phases)]
        data={key:config[key] for key in ('title','thesis','palette','floors','mimic')}
        data.update(forms=forms,motion_study=dict(form=3,
                    gait=frames(gait_labels,('plant','pass','lift')),
                    attack=frames(attack_labels,('tell','strike','recover'))))
        (HERE/(config['slug']+'.json')).write_text(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n')


if __name__=='__main__':
    generate()
