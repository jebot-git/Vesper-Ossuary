"""Model recipes for the four late collections. Local X is right and +Z is the face."""
from math import atan2, cos, degrees, hypot, pi, sin
from pathlib import Path
import json
from humanoid import figure


class Anatomy:
    def __init__(self):
        self.parts = []

    def solid(self, kind, x, y, z, width, height, depth, material, tilt=0):
        self.parts.append([kind, *[round(v, 4) for v in (x, y, z, width, height, depth)], material, round(tilt, 2)])

    def lobe(self, x, y, z, w, h, d, material=0, tilt=0):
        self.solid("egg", x, y, z, w, h, d, material, tilt)

    def beam(self, x, y, z, endx, endy, radius, material=1, deep=None):
        dx, dy = endx - x, endy - y
        self.lobe((x+endx)/2, (y+endy)/2, z, radius, hypot(dx, dy)/2+radius*.42,
                  deep or radius, material, -degrees(atan2(dx, dy)))

    def hoop(self, x, y, z, w, h, depth, material=1, tilt=0):
        self.solid("ring", x, y, z, w, h, depth, material, tilt)

    def plate(self, x, y, z, w, h, d, material=1, tilt=0):
        self.solid("box", x, y, z, w, h, d, material, tilt)

    def point(self, x, y, z, w, h, d, material=1, tilt=0):
        self.solid("cone", x, y, z, w, h, d, material, tilt)

    def finish(self, sx, sy, sz, flip):
        result = []
        for kind, x, y, z, rx, ry, rz, m, turn in self.parts:
            result.append([kind, round(x*sx*flip, 4), round(y*sy, 4), round(z*sz, 4),
                           round(rx*sx, 4), round(ry*sy, 4), round(rz*sz, 4), m, turn*flip])
        return result


def appendage(a, family, index, x, y, z):
    """Build the organ about its socket, in a small local coordinate system."""
    o=Anatomy()
    if family == 'optic':
        if index == 0: # Iris shutter
            o.hoop(0,.03,.06,.29,.26,.115,1)
            for i in range(7):
                t=i*2*pi/7
                o.lobe(.21*cos(t),.03+.19*sin(t),.12,.052,.105,.05,0,60+degrees(t))
            o.lobe(0,.03,.095,.105,.125,.095,2);o.lobe(.025,.04,.18,.055,.084,.025,3)
        elif index == 1: # Ocellar fork
            for s in (-1,1):
                o.beam(s*.03,-.07,.01,s*.21,.28+.075*s,.065)
                o.lobe(s*.21,.28+.075*s,.075,.109,.13,.10,2)
                o.lobe(s*.21,.28+.075*s,.16,.051,.081,.045,3)
        elif index == 2: # shutter tongue
            o.plate(-.07,.03,.025,.21,.14,.19,1,-7)
            o.lobe(.12,.02,.22,.10,.075,.26,0,-13)
            for j in range(4):o.plate(.11,.085,.19+.095*j,.07,.017,.024,2,6)
        elif index == 3: # veil
            for j in range(5):
                o.lobe((j-2)*.112,.045-abs(j-2)*.048,.025+.018*j,.087,.30-.03*abs(j-2),.048,0,12*(j-2))
                o.lobe((j-2)*.12,.025-abs(j-2)*.06,.08+.018*j,.04,.075,.024,2)
        elif index == 4: # prism
            o.point(.075,.12,.07,.235,.32,.20,1,-19)
            o.lobe(-.115,.12,.22,.15,.075,.07,0,16);o.lobe(-.12,.13,.274,.087,.029,.027,2,16)
        elif index == 5: # telescoping optic
            for j in range(4):
                o.hoop(.016*j,.09+.025*j,.045+.114*j,.193-.025*j,.19-.022*j,.088,1 if j%2==0 else 0)
            o.lobe(.05,.16,.45,.075,.088,.035,2)
        elif index == 6: # pinhole crescent
            for j in range(8):
                t=(.30+j*.20)*pi
                o.lobe(.215*cos(t),.11+.23*sin(t),.045,.082,.078,.095,1)
            o.lobe(.08,.14,.16,.104,.15,.08,3);o.lobe(.10,.18,.231,.047,.048,.024,2)
        else: # split loupe
            for s in (-1,1):
                o.hoop(s*.16,.10+.05*s,.08+.065*s,.158,.24,.048,1,22*s)
                o.lobe(s*.19,.105+.06*s,.10+.065*s,.066,.081,.036,2)
            o.beam(-.13,-.09,0,.13,-.075,.057,0)
    elif family == 'vat':
        if index == 0:
            o.lobe(0,.11,.07,.27,.30,.21)
            for i in range(5):
                phi=i*2*pi/5
                o.lobe(.14*cos(phi),.12+.15*sin(phi),.24,.088,.082,.075,2)
            o.hoop(.015,.13,.275,.093,.092,.03,1)
        elif index == 1:
            for j in range(5):
                o.lobe(-.14+j*.07,.10+j*.018,.12,.06,.19,.16,1,8)
            o.lobe(.03,-.015,.15,.23,.09,.14,0)
        elif index == 2:
            o.hoop(-.05,.05,.06,.26,.22,.13,1)
            for i in range(5):
                o.point(-.20+.075*i,.14,.17,.041,.09,.05,1,165+i*4)
            o.lobe(.13,-.06,.22,.13,.095,.16,2)
        elif index == 3:
            for s in (-1,1):
                o.beam(s*.04,-.05,.05,s*.27,.165,.065,0)
                o.lobe(s*.27,.19,.13,.105,.15,.125,2,s*27)
            o.lobe(.03,.03,.17,.13,.085,.18,1)
        elif index == 4:
            for j in range(4):
                o.lobe(.035*j,.05+.09*j,.09-.028*j,.21-.024*j,.12,.18,0,(-1)**j*16)
            o.point(.18,.36,.10,.084,.13,.09,1,-21)
        elif index == 5:
            o.lobe(0,.06,.09,.28,.18,.21,1)
            for j in range(3):
                o.hoop(-.14+.14*j,.08+.032*(j%2),.235,.065,.079,.047,0)
                o.lobe(-.14+.14*j,.08,.26,.033,.040,.026,2)
        elif index == 6:
            o.lobe(.02,.16,.04,.20,.32,.16,0,19)
            for j in range(4):o.hoop(.09-j*.042,.02+j*.092,.15,.094,.047,.03,1,17)
            o.lobe(.15,-.025,.19,.085,.13,.11,2)
        else:
            for s in (-1,1):
                o.lobe(s*.13,.11,.13,.13,.28,.135,1,s*26)
                o.lobe(s*.09,.11,.24,.065,.15,.045,0,s*26)
            o.hoop(0,-.045,.10,.11,.10,.07,2)
    elif family == 'radio':
        if index == 0:
            o.hoop(.03,.16,.04,.27,.27,.06,1)
            for j in range(4):
                phi=j*pi/2
                o.beam(.03,.16,.01,.03+.18*cos(phi),.16+.18*sin(phi),.027,3)
            o.lobe(.03,.16,.11,.061,.061,.083,2)
        elif index == 1:
            for s in (-1,1):
                o.beam(s*.05,-.08,.04,s*.20,.09,.05)
                o.beam(s*.20,.09,.04,s*.20,.40+.055*s,.045)
            o.lobe(.03,.025,.15,.10,.075,.11,2)
        elif index == 2:
            for j in range(7):
                t=j*.66
                o.lobe(.018*j*cos(t),.11+.026*j*sin(t),.08+.025*j,.063+.01*j,.058+.007*j,.055,1)
            o.lobe(0,.10,.30,.09,.085,.043,2)
        elif index == 3:
            for j in range(5):
                o.beam((j-2)*.048,-.02,.04,(j-2)*.13,.185+.095*(1-abs(j-2)/2),.037)
                o.lobe((j-2)*.13,.19+.095*(1-abs(j-2)/2),.04,.063,.095,.04,0,20*(j-2))
        elif index == 4:
            o.plate(0,.10,.05,.23,.15,.10,1,8)
            for j in range(4):
                o.plate(-.125+.085*j,.11,.157,.025,.11,.017,3,8)
                o.lobe(-.125+.085*j,.052,.177,.024,.032,.019,2)
        elif index == 5:
            o.beam(-.045,-.02,.045,.02,.26,.06,0)
            for j in range(3):
                o.hoop(-.01+j*.024,.16+.105*j,.04,.18-.03*j,.071,.067,1,14)
            o.point(.05,.43,.04,.052,.09,.05,2,6)
        elif index == 6:
            for j in range(4):
                o.hoop(.055*j,.085+.055*j,.04+.06*j,.135+.02*j,.11+.025*j,.06,1,-13)
            o.lobe(.18,.25,.29,.12,.11,.041,0)
        else:
            o.lobe(0,.11,.085,.15,.23,.16,0)
            for j in range(5):
                o.beam(-.09+j*.043,.15,.12,-.29+j*.14,.25+(.11 if j%2 else 0),.026,1)
                o.lobe(-.29+j*.14,.25+(.11 if j%2 else 0),.12,.043,.043,.035,2)
    else:
        if index == 0:
            o.hoop(.01,.13,.04,.25,.30,.075,1,-15)
            o.lobe(.10,.075,.09,.13,.12,.105,0)
            o.lobe(-.07,.21,.09,.075,.086,.084,2)
        elif index == 1:
            for s in (-1,1):
                o.lobe(s*.145,.10+.07*s,.08,.175,.21,.14,0,s*23)
                o.hoop(s*.15,.10+.07*s,.19,.093,.095,.03,1)
            o.lobe(.03,.07,.19,.066,.065,.04,2)
        elif index == 2:
            o.lobe(-.04,.13,.045,.23,.28,.15,0,-10)
            o.hoop(-.04,.13,.178,.166,.208,.04,1,-10)
            for i in range(4):
                t=i*.85;o.lobe(-.01+.075*cos(t),.15+.09*sin(t),.21,.052,.057,.032,2)
        elif index == 3:
            for s in (-1,1):
                o.beam(s*.16,-.03,.02,s*.235,.27,.043,1)
                o.point(s*.235,.35,.04,.074,.13,.06,1,s*15)
            o.lobe(.06,.12,.08,.13,.11,.105,2)
        elif index == 4:
            o.hoop(.025,.13,.05,.30,.20,.063,1,-24)
            o.lobe(.03,.12,.06,.13,.12,.12,3)
            o.lobe(.26,.26,.09,.07,.073,.06,2)
        elif index == 5:
            for j in range(6):
                t=j*pi/3
                o.point(.19*cos(t),.12+.19*sin(t),.05,.064,.13,.075,1,degrees(t)-90)
            o.lobe(0,.12,.11,.155,.14,.14,0)
            o.lobe(.03,.12,.24,.057,.08,.03,2)
        elif index == 6:
            o.lobe(.02,.12,.08,.25,.22,.18,0,12)
            for j in range(3):
                o.plate(-.12+.12*j,.14,.23,.041,.17-.03*j,.022,1,12)
            o.lobe(.03,.08,.27,.062,.07,.029,2)
        else:
            for j in range(5):
                t=j*.8
                o.lobe(.12*cos(t),.08+j*.06,.07+.08*sin(t),.08,.095,.08,1)
            o.lobe(-.07,.32,.12,.108,.103,.08,2)
    for k, xx, yy, zz, rx, ry, rz, mat, tilt in o.parts:
        a.solid(k,x+xx,y+yy,z+zz,rx,ry,rz,mat,tilt)

# These organs determine what physically changes between the tell, contact and recovery poses.
ORGANS = {
    'optic': [
        ("A seven-leaf shutter grows around a single wet pupil.", "The leaves pinch down to a slit. It spits a hollow flash straight down the slit axis; catch it and return it through the reopened pupil."),
        ("Two eyes of unequal height grow from a fork of optic nerve.", "The high eye inclines first. It sends a crossed glint high, then the lower eye releases a hollow glint below it. Catch the low one and return it to the fork while the high eye blinks."),
        ("A striped retinal tongue projects from a short box of sclera.", "The stripes vanish into the housing one by one. It lashes out along that axis; step outside the tongue and strike the bare root as it reels in."),
        ("Five overlapping scraps of eyelid hang like a fringed blind.", "The outermost lid lifts first, giving the direction of a fan sweep. Guard across the rising edge; a crease between the middle lids stays open on recovery."),
        ("A milk-white prism grows through the projecting rim of a bruised eyelid.", "The lid shuts over the dim flank. Two crossed flashes diverge from the prism around a hollow centre flash. Send the centre one back at the reappearing lid."),
        ("Nested scleral collars house a lens on an extensible barrel.", "The collars telescope apart until the last ring stops. Slip outside the long straight thrust and hit the lens as the collars return in order."),
        ("An interrupted ring of bone frames a dark spot underneath an exposed pinhole.", "The crescent tips into the plane of a hooked sweep. Match that guard angle; on rebound the pinhole rolls into the break in the bone."),
        ("Two slanted magnifiers overlap so the inner rims draw a narrow vesica.", "The nearer lens closes on the farther one. A hollow bolt appears in the shared aperture between crossed side sparks; return it down that opening as the lenses part."),
    ],
    'vat': [
        ("Five gas blisters ring a puckered hole in a distended crop.", "The blisters plump from left to right. A hollow bubble rolls through two crossed droplets; catch it and aim at the slack pore before the crop fills."),
        ("Closely spaced curd teeth lean to one side on a strip of red gum.", "The soft gum flattens as the comb rises. Guard the sideways rake or step behind it; the outer gum holds still for one beat after the teeth pass."),
        ("A toothed barrel mouth opens above a single swollen lip.", "The lip puckers through the barrel, then the ring snaps forward to bite. Slip sideways and cut the swollen lip as it sags through the ring."),
        ("Two paddle-shaped cheek lobes open on branching tendons.", "The leading paddle tips its face toward the player and sweeps across one side. Guard across its broad face; the joint it peeled away from stays open."),
        ("A rind folds over itself in four thick layers beneath a bony plug.", "Four creases straighten toward the plug before it scythes sideways. After the cut the layers concertina shut, briefly trapping the plug against the top fold."),
        ("A porcelain palate has three flared taste pores, each with a colored bead.", "The centre pore swells a beat before the outer pair. Two crossed curds flank a hollow centre curd; catch the centre and return it through the still-open pore."),
        ("A long pouch carries four pale bands above a heavy drop of culture.", "The bands squeeze down the pouch in sequence. Lean out of the hanging drop's straight downswing; the final band loosens and exposes a thumb-wide seam."),
        ("Opposed tasting valves meet above a soft ring at their hinge.", "The valves shiver apart and swing together across the lane. Retreat from their meeting line; the hinge stays stretched and open as they separate."),
    ],
    'radio': [
        ("A stone tuning wheel with four marrow spokes surrounds a glistening bead.", "The wheel stops with two spokes level. It sends a hollow pulse between two crossed side pulses; return the hollow pulse to the stationary bead before the wheel spins up."),
        ("Two uneven tuning tines spring from a common tendon with a fleshy striker.", "The striker jumps against the short tine before both swing together. Guard across the fork, then stroke the striker while the longer tine rings."),
        ("A thick coil of fossil whorls cups a living ear at its centre.", "A pulse climbs the whorls to the ear. A pair of crossed rings goes wide around a small hollow ring; catch the hollow ring and aim through the ear while it listens."),
        ("A fan of five fossil leaves holds a thin stretched tympanum between the roots.", "One edge leaf straightens. The remaining leaves follow in a low slicing fan; guard the edge that lifted and reply into the folded membrane at its root."),
        ("Four dark grille slots cut through a slab of bone. A bead hangs in each slot.", "The outer beads retract, framing a central hollow signal between two crossed signals. Intercept the central one and return it into a dark slot during the hiss."),
        ("Three squeezed cartilage rings carry a bright needle at their apex.", "The rings stack upright beneath the needle. Step outside the descending jab and strike the lowest ring while its joints compress against the ground."),
        ("An offset horn curls forward from a succession of hollow bone sleeves.", "The last sleeve flares and sounds two crossed notes around a hollow one. Return the hollow note to the tympanum visible at the mouth as the sleeves recoil."),
        ("Five marble-tipped aerials emerge from a single closed throat.", "The outer tips shake and the throat draws in. Two crossed sparks break wide of a central hollow spark. Send it back between the aerials as the throat opens."),
    ],
    'astral': [
        ("Two unequal soft bodies hang inside a tilted oval of ivory.", "The small bead rises to oppose the larger body. A hollow moon squeezes between two crossed fragments; catch it and send it back into the large body's exposed underside."),
        ("Two canted sacs carry nested rings and share one exposed knot.", "The low sac fills until both rings are level. The pair sweeps across the chest in that plane; meet its edge and strike the knot hanging between the empty sacs."),
        ("An ivory rim retains a curled train of beads inside a clear caul.", "The curl straightens against the caul and drives the entire sac forward. Sidestep the rim. It takes a beat for the last bead to curl back under cover."),
        ("A pair of outward-hooked bone calipers encloses a soft star-shaped mass.", "The soft centre falls and both hooks splay. Lean out of the clamping stroke or catch it on a diagonal guard; the centre hangs below the hooks until they reset."),
        ("One small moon rides the outside of an oval pelvic ring about a dark central mass.", "The moon climbs the tilted ring and pauses high. The central mass sheds two crossed fragments and a hollow one. Aim the return at the moon as it rolls downhill."),
        ("Six ivory rays erupt from the ruddy envelope around a bright navel.", "One ray swings into line with the navel. A fan of crossed rays leaves a hollow centre comet; return it into the exposed navel before the rays close."),
        ("Three pale caul plates almost meet across an oval sac, framing an exposed bead.", "The middle plate slides upward first. The upright edge chops down the indicated line; catch it on an angled guard and answer through the split over the bead."),
        ("A string of curling vertebrae winds toward a single glowing terminal bead.", "The bead draws the vertebrae into a tight helix. The coil unwinds in a wide whip; guard across the last arc and strike the bright end while it hangs low."),
    ],
}
# Name, graft, socket, stance, and an individual piece of locomotion and contact direction.
OPTIC = """
Blink Sentry | 0 | chest | brace | Counts three heel taps at each door with the chin tucked against the sternum. | It stops tapping as the shutter pinches; the chest tilts to line up the shot.
The Wick Reader | 5 | hand | stoop | Shuffles forward with the sighting arm resting on its raised knee. | Straightening that knee pushes the last collar past the free palm.
Milky Veil | 3 | shoulder | sway | Sways sideways at the edge of every pool of lamplight, hands held behind its back. | Its low shoulder drops first, drawing the eyelid fringe across the abdomen.
Keeper of the Last Lamp | 1 | head | stride | Sets the rear heel, carries the pelvis over the foot, then plants the toe while both eyes stay trained on the next threshold. | The taller eye rises as the keeper straightens, then the short eye dips below the brow for the lower shot.
The Bedside Sitter | 6 | hip | kneel | Moves from bedside to bedside on one knee, dragging the other boot in a crescent. | The boot turns the hip and brings its hooked graft sweeping up off the floor.
Nod Carpenter | 2 | jaw | stoop | Measures each floorboard with one stooped stride and a small toothless nod. | The chin drops at the join between boards before the striped tongue leaves the jaw.
Vellum Porter | 7 | hand | brace | Sidles between the curtains with one arm extended to keep both lenses clear of the folds. | Its empty palm draws the curtain aside and the nearer lens points into the gap.
The Guest Still Watching | 0 | chest | stalk | Treads between the beds on tiptoe, the elbows folded up around the breast. | Both elbows descend in sequence to reveal the shutter firing down the aisle.
Hourglass Squinter | 4 | shoulder | sway | Traces a slow figure eight above the planted heel with the prominent prism shoulder. | The prism turns broadside at the lowest part of that figure.
Watch Relief | 1 | offhand | kneel | Changes knees under the clock, the shorter eye always peeking over the forearm. | Raising the forearm bares the short eye before its bolt slips under the high one.
Wick-Lid Usher | 0 | head | stalk | Stalks parallel to the dial with one hand cupped under the throat. | The hand drops past the rib cage while the iris contracts.
Nine-Minute Witness | 5 | chest | brace | Takes a short step at each mark on the clock floor and locks both knees between marks. | The last collar extends over the lead knee. Look for its shadow separating from the knee.
Dayblind Tenant | 6 | shoulder | stoop | Finds the edge of the shuttered wall by rubbing its high shoulder against the plaster. | It peels away from the plaster and turns the hook in toward the sternum.
Spare Retina | 3 | jaw | sway | Walks backward along the dark line with both hands checking the floor behind. | It lifts the chin until all five hanging lids clear the clavicle.
The Looking Tenant | 5 | hand | kneel | Crawls on one knee and one bare palm, keeping the telescope hand off the floor. | The crawl pauses at full reach before the upper body drives the telescope forward.
The Noon Error | 7 | head | stride | Plants one foot precisely on the engraved meridian and pivots the rest of the body around it. | The two lenses overlap as the far shoulder passes across the meridian.
Yawning Mason | 2 | jaw | brace | Takes heavy, divided steps beneath the arch, measuring its clearance with the tip of its chin. | The chin lifts to clear the rounded sill, then the tongue comes straight down it.
Milkglass Shiver | 4 | hand | stalk | Holds the wrist perfectly still as the knees sidestep through alternating light. | The free thumb points along the unlit side of the prism just before it splits the beam.
Dormer Guest | 3 | back | stoop | Enters each sleeping alcove backward so the folded eyelids face the bed first. | It turns one shoulder toward the visitor, bringing the outer lid around from the back.
The Leftward Dream | 7 | shoulder | sway | Slides the left boot sidewise and draws the right until the lens-bearing shoulder begins to dip. | The lower lens rides that dip until its inner edge crosses the upper glass.
Second Shutter | 3 | chest | kneel | Props an elbow on a chart drawer and advances the knees in alternating small jerks. | It leaves the elbow planted as the breast turns its fringe across the open drawer.
Blackspot Clerk | 6 | hand | stalk | Paces along the map cabinet with the crescent graft hanging edgewise by its calf. | It swings from calf to opposite shoulder and the pinhole rolls around the exposed wrist.
Parallax Surveyor | 1 | shoulder | stride | Steps across ruled lines on the floor, twisting at the waist to keep both sights on the same line. | A short forward step sets the high eye on the line while the low eye turns inward.
The Unexposed Plate | 4 | chest | brace | Aligns its shoulders to the easel before advancing one precise half step. | Both hands press the edge of the rib cage, raising the prism squarely toward the aisle.
Dawn Ragpicker | 2 | offhand | stoop | Drags the long arm over the rail, walking by sliding the outside edge of each boot. | The wrist lifts and the tongue flicks through the deliberately opened fingers.
Marginal Eye | 6 | jaw | stalk | Stalks the inner edge of the parapet with the chin turned almost sideways. | The head sweeps back across the shoulder line and the pinhole faces front at its stop.
Ciliary Bellringer | 0 | hand | sway | Marks the interval between rail posts with a hanging fist and a rocking gait. | It raises the fist to bell height and waits until all seven leaves meet.
Godmother of Glare | 7 | chest | brace | Sidesteps the high window until the band of light catches both sights. | One knee lifts, tilting the breast just enough to cross both reflections.
Last Lid | 3 | hip | kneel | Shuffles along the bed frames with a curtained hip skimming the blanket hems. | Rolling onto the other knee lifts one side of the lid fringe above the bed rail.
Cataract Purl | 0 | shoulder | sway | Winds around the dais in short cross-steps with one shoulder trailing. | The last cross-step brings the trailing shutter around the front of the chest.
Needle at Sunrise | 2 | hand | brace | Steps forward behind its palm, hiding the striped tongue along the forearm. | Its elbow straightens and the first stripe clears the thumb at the instant of release.
The Eye That Woke Alone | 5 | head | stride | Walks the length of the empty bed, bowing the heavy barrel over the pillow. | The external collar grazes the bedside as the head lifts into the thrust.
Mote Under Glass | 4 | offhand | kneel | The scout ducks low at every sill and slides one palm along the return wall. | The free knee rises into the doorway, exposing the glancing surface of the prism.
The Long Eyewitness | 1 | head | stride | The caller passes a lintel slowly and drums its tall brow on the underside twice. | The first pulse comes from beside the lintel; its low eye tips forward for the reply.
"""
VAT = """
Pickle Porter | 2 | shoulder | stoop | Walks with the weight of the tasting barrel drawn over one shoulder, feet skidding on salt. | The shoulder drops until the jaw points along the rim of the trough.
Peel Scraper | 4 | hand | kneel | Squats over the drain and advances in short shuffles, keeping the rind off the damp boards. | It twists its wrist until the last fold catches on the drain lip.
Vinegar Cantor | 5 | jaw | stride | Steps heel first down the aisle while the three palate pores take turns humming. | The chin draws up and the middle pore darkens between the two side notes.
The Brining Knee | 6 | hip | brace | Urges the hanging culture forward with a broad two-footed gait, dipping one hip as the opposite boot plants. | Four bands squeeze down its hip pouch before the heavy drop swings into the gap between the bent knees.
Proof Reader | 0 | chest | sway | Leans over the flour bench and measures a pace with each rise of the crop. | Both forearms lift the chest clear of the bench as the final bladder swells.
Wooden Spoon Aide | 3 | shoulder | stalk | Tests the trough with its lowered shoulder before sidling down the stave line. | Only the forward cheek clears the trough, fixing the side of the initial strike.
Gluten Weaver | 4 | offhand | stoop | Walks sidewise along the proofing rails with the rind hand held between them. | The empty hand loosens its hold on the rail as the plug approaches full extension.
The Dough That Remembers | 7 | jaw | brace | Plants both boots in the flour and raises the palate valves a fraction with each breath. | A slow change of weight lifts the front valve off its twin before the clamp.
Whey Beggar | 5 | hip | kneel | Moves from gutter to gutter on the outside of its knees, keeping the hip vents level. | It tips the upper thigh toward the channels so the middle shot follows the central runnel.
False Curd | 1 | head | stalk | Walks with its knees drawn close until the pale comb rises above the vat rim. | The head inclines to hold the comb edge on a low diagonal.
Pastry Draper | 4 | shoulder | sway | Brushes its shoulder against the hanging sheets, making their hems lift in order. | The plug clears the last sheet just as the shoulder rolls forward.
Rennet Widow | 7 | chest | stride | Descends the drain stair one foot at a time with the chest held rigid between bent elbows. | The elbows part and the lower valve swings through their gap first.
Brass Belcher | 0 | back | stoop | Backs slowly through the fermenters, touching a palm to each one for balance. | A twisting step turns its swollen back into the open aisle before it exhales.
Pellicle Dogman | 1 | hand | brace | Tests every cask stave with a knuckle before transferring its weight to the next heel. | The comb draws clear of the creaking stave on the backswing.
Little Tapkeeper | 5 | offhand | kneel | Crabs sideways on one knee with the vented wrist resting on the tap. | Its wrist comes off the tap and the three pores point together into the lane.
The Overflow | 6 | chest | sway | Leans over the barrel on stiff legs until the lowest drop begins to sway. | It draws the ribs together above the drop and the final band pulses yellow.
Press Ratchet | 2 | hand | brace | Climbs the short press stair with its barrel mouth lodged against successive notches. | The jaw sticks in the high notch for a count before it snaps toward the aisle.
Pulp Bearer | 3 | chest | stoop | Parts the mash with its belly as the toes slide forward beneath the surface. | It straightens the breast and the first lobe to emerge sweeps across the rim.
Must Colander | 0 | head | kneel | Walks the knees up to the sieve, then tips the heavy crop toward the drain. | The hole turns away from the sieve and the opposite blisters tighten first.
The Pipsmith | 1 | jaw | brace | Steps with one palm on the bench, arranging the pale comb directly above the pip tray. | The outer teeth scrape the tray just before the chin sweeps across the front edge.
Hanging Steward | 7 | shoulder | sway | Turns sideways so the open lip can brush the hanging hooks as it paces. | The rear valve catches under a hook and the free valve closes across the visitor's line.
Saumure Butcher | 6 | hand | stoop | Supports the dripping wrist beneath the smoking shelf, pushing one boot ahead in the brine. | The wrist tips out from under the shelf and the lower band empties toward the floor.
Rind Sailer | 4 | back | stride | Walks in the draft with folded rind swelling between the shoulder blades. | It whirls about the lead toe, carrying the plug in a broad arc from behind the ribs.
The Long Cure | 3 | jaw | stalk | Taps each hanging joint with a cheek lobe, head turning ahead of its measured steps. | The lobe nearest the aisle releases the final joint in a sideways stroke.
Candling Factor | 0 | hip | kneel | Crawls down the cellar rack with the glowing gas crop tucked against one thigh. | The knee plants beside the candle and holds the ring of blisters level.
Yeast Rector | 5 | chest | brace | Takes a wide stance across the floor cracks, both palms bracing the rib vents. | Its breast tips forward to line the middle pore with the deepest crack.
The Unripe Warden | 6 | shoulder | sway | Counts the drops on its shoulder through a slow rocking step at each wheel of cheese. | The far heel lifts and tips the heavy drop across the shelf in front of it.
Mother in the Rind | 1 | hip | stoop | Circles one wheel of cheese at a time with the projecting comb at rind height. | She pivots the planted foot around the wheel, drawing the comb across it.
Feast Steward | 7 | chest | stride | Takes long narrow steps to keep the spread valves clear of the place settings. | A fold of tablecloth holds the lower valve for a beat before it breaks free.
Course of Fingers | 3 | hand | stalk | Walks the sideboard, touching each empty plate with the grafted wrist. | It leaves one paddle on the plate and raises the other across the aisle.
Heel of the Loaf | 2 | jaw | kneel | Lumbers forward on its knees along the bread board, chin skimming the carved edge. | Its lower lip catches on the end carving, shortening the withdrawing bite.
The Table Swallows Last | 4 | chest | brace | Steps heavily beneath the table end with the belly folds opening in the order of the courses. | The final crease faces the visitor as its two hands spread the lower rind.
Crumb Listener | 1 | offhand | kneel | The scout crouches to feel under doorways with the edge of its comb. | It rakes the opening once at knee height before its reaching hand turns palm up.
Cellar Whistle | 5 | jaw | stride | The caller stops above each drain to sound three measured notes inside the shaft. | Its jaw turns out of the shaft and directs the middle pore down the adjoining landing.
"""
RADIO = """
Dial Surveyor | 0 | hand | kneel | Crawls from seam to seam, carrying a stone receiver on the back of one hand. | It plants the opposite palm to keep the tuning wheel still when the spokes line up.
Bandworm Receiver | 6 | hip | stoop | Shuffles beneath the cable trays with a horn pressed against the upper thigh. | One knee lifts until the horn mouths clear the tray.
Static Vane | 3 | shoulder | sway | Advances edgewise, allowing the last leaf on the shoulder fan to lag behind every turn. | It throws the trailing shoulder forward so the thin outer leaf cuts first.
Antenna of the Pit | 7 | head | stride | Reaches a toe out onto the sounding stone, transfers its weight and draws the rear foot under the mast of its neck. | The brow separates five bead-tipped aerials, then the throat retracts before the signal passes between them.
Dead Air Listener | 2 | offhand | kneel | Presses its shell hand to the floor to find the return from a passage. | It raises the listening hand out of contact to send the delayed central pulse.
Waveband Walker | 4 | chest | brace | Resets one shoulder against the copper conduit after each square-heeled step. | The conduit stops vibrating when the far heel falls and the grille fills with sparks.
Mouth of the Station | 6 | jaw | stoop | Moves backward from the ceiling cradle to unhook its projecting horn. | Its lips flare as the elbows come forward to balance the weight under the chin.
The First Broadcast | 1 | hand | stride | Sets one tine on the lectern to quiet the sound between deliberate steps. | The wrist lifts the short tine clear of the wood, letting the long one ring free.
Flint Singer | 5 | shoulder | stalk | Pads around the tuning bench bowing the layered shoulder toward each broad stone. | It straightens the foreleg and the three rings line up above the lead toe.
Tuning Bailiff | 1 | offhand | brace | Subdues the fork against the ledge and scrapes one heel backward until it balances. | Both tines leave the ledge and the projecting one cuts across the body.
Silt Spooler | 2 | hip | stoop | Leaves a whorl in the powder every time the fitted hip brushes the desk. | The hip pivots into the aisle and covers the previous whorl before sounding.
The Chord in the Wall | 3 | back | sway | Feels its way between pillars with both arms ahead and the dorsal fan held flat. | It pivots on the toe nearest the wall, swinging the five leaves down the open side.
Marrow Cassettist | 4 | hand | kneel | Climbs the short tape racks on one knee while the grille hand slides between spools. | The wrist catches the last knob, lining up the four bars with the aisle.
Headless Lector | 0 | jaw | brace | Angles its shortened neck toward the empty seats before stepping forward to speak. | Both shoulders settle level as the wheel under the chin stops scanning.
Needle Bailor | 5 | hand | stalk | Holds the wrist perfectly vertical to trace the grooves of an old wax cylinder. | The free forefinger lifts off the last groove before the needle drives down.
The Voice in Reverse | 6 | chest | stride | Cross-steps through the microphone arch while its chest faces the starting square. | Only on the final uncrossing step does the horn point at the visitor.
Buried Piper | 3 | offhand | stoop | Carries the leaf fan over a cable trench, testing each rung with their toes. | The far hand dips below the fan to give the leading leaf room to swing.
Petrified Hiss | 4 | jaw | kneel | Runs two fingers along the conduit and follows them with its cheek grille. | The cheek presses into the empty hand before the innermost bar flashes.
Kilohertz Bailiff | 1 | shoulder | brace | Squeezes between brackets with the tines folded toward the forward collarbone. | The outer shoulder opens until the longer tine clears the last bracket.
The Receiver's Jaw | 2 | chest | sway | Rocks against the cutbank, supporting the live spiral with cupped palms as it listens. | The palms slide down the bank, releasing the ear to face the return.
Quarter-Tone Herald | 7 | hand | stride | Crosses the bridge with the fingers holding the aerial roots spread in the wind. | The front foot checks its advance as the two middle tips cross.
Salt Crank | 0 | hip | stalk | Follows a copper line heel to toe, the wheel welded to its belt turning at half speed. | The outside foot wedges into a crack to halt the wheel before it fires.
Backscatter Sexton | 6 | shoulder | sway | Leans against the parapet and swivels beneath the horn toward the opposite pier. | The horn remains on the pier's bearing after the nearer shoulder pulls away.
The Mast Below | 5 | head | stoop | Climbs beneath the iron crosspiece, bowing the crown to pass the lowest bar. | It drops the chin over the stair edge while the bottom ring is still compressing.
Basalt Ear | 2 | jaw | brace | Backs up to a seam and listens with its cheek, keeping its shoes parallel. | The jaw rolls away from the seam with the live ear still open.
Valve Asleep | 4 | shoulder | stalk | Paces in three silent steps and a fourth that scrapes the arm on the bench. | The grille comes off the bench and turns forward as the fourth step lands.
Spark Groom | 7 | offhand | kneel | Crouches under the copper comb and drags the outside fingers between its teeth. | The tallest bead slips free of the comb and comes upright at the wrist.
Dead Father's Channel | 3 | chest | sway | Dances one stiff step around the empty chair, its fan always turned toward the seat. | The lower leaf brushes the chair before the rest of the ribs swing out.
Drop Needle | 5 | hand | kneel | Supports its recording wrist against the thigh, inching from groove to groove. | The three rings settle together over the lead knee before the downward jab.
Side B | 4 | back | stride | Walks a tight circuit of the sleeve with its grille turned toward the centre. | Its hips stop at the torn seam and the upper body twists the grille clear.
The Shell in the Wire | 1 | jaw | stoop | Catches the guide wire between its tines and steps the forefoot around each post. | The fingers release the post before the tines release the singing wire.
Silence at the Carrier | 0 | chest | brace | Advances to the red studio lamp, keeping both hands cupped around its hub. | It takes one hand off the hub as the reflected lamp settles into the centre bead.
Contact Runner | 2 | hand | kneel | The scout listens at a threshold screw, then moves sideways along the baseboard on bent knees. | It turns its sound cup upward beside its face to send the pulse into the next space.
Interval Signal | 6 | jaw | stride | The caller plants its rear heel on a landing and raises its bone horn up the stairs. | It lowers its chin into the approaching line to direct the returning note.
"""
ASTRAL = """
Umbilical Surveyor | 4 | shoulder | brace | Measures a crater's rim in paces, keeping the ring level while its heavy shoulder rolls. | The nearer foot wedges into the rim before the little moon climbs the collar.
Pale Meniscus | 2 | hip | sway | Lets the caul hip dip over each gauge mark in a smooth sideways step. | Both feet turn inward at the last mark and project the curled sac forward.
Flood Twin | 1 | chest | stalk | Feels the launch rail with both hands while the unequal sacs sway beneath the sternum. | It presses the heel against the rail to bring both sacs briefly level.
The Waxing Child | 0 | chest | stride | Lifts the near knee as if stepping over a cradle rail, carries the oval above the ball of the foot and sets the heel down beneath it. | The satellite rises, the torso tilts back and the red moon sags below the ring on the release.
Wax Sentinel | 6 | offhand | kneel | Exchanges knees at each calibration mark while the sealed palm rests against the wall. | The wrist leaves the wall, revealing the rising seam above the planted knee.
Solar Midwife | 3 | hand | stoop | Paces the basin with calipers held in her low hand, thumb of the other measuring the rim. | The near toe touches the lip before both terminal hooks swing inward.
Rill Nurse | 1 | shoulder | stalk | Pads around the shallow pools holding the lower sac in the crook of the opposite arm. | The supporting elbow opens, allowing the low yolk to bring the shoulder across.
The Second Contour | 4 | head | sway | Advances by swaying across a painted contour, the pelvic ring cradling a dark brow. | Its neck comes upright when the moon reaches the oval's farthest point.
Pod Walker | 2 | chest | brace | Follows the trench edging with both broad hands sheltering the curl at its breast. | Its hands part just wide enough for the stiffened rim to lead the thrust.
Tidal Wick | 7 | shoulder | stoop | Keeps the highest vertebra level with the drainage rail as its bent knees descend. | One boot lodges against the drain while the coil sends its bead outward.
Eyeless Eclipse | 4 | jaw | kneel | Moves along the dial on its knees, one cheek carrying the little dark orbit. | The cheek tilts upward until the sphere occludes the face of the other cheek.
First Heart Under Glass | 0 | hand | stride | Carries its oval in front like a lantern without changing the length of its steps. | It plants the forward boot as the little satellite crosses the wrist.
Dust Cocooner | 6 | chest | brace | Advances one small step every time the caul sutures lose their dusty sheen. | The first seam spreads across both collarbones and the hands brace beneath the sac.
Apogee Attendant | 5 | shoulder | sway | Holds the ray crown at one shoulder, leaning the other beneath the suspension lines. | The top ray clears the line and casts a shadow across the adjacent crown.
Mother's Hitch | 7 | offhand | kneel | Shuffles toward the suspended sling carrying the small coiled bones in an open palm. | Its fingers close from little to index, speeding the bright bead down the exposed curl.
The Egg at Standstill | 2 | head | stalk | Moves the feet precisely beneath the sling while the translucent curl keeps its place above the eyes. | The neck leans out of the sling so the ivory rim shows clear around the curl.
Umbra Page | 3 | hip | stoop | Crosses the dial stair with both hands holding skirts clear of the hooked hip. | Turning sideways at the last riser brings the open calipers across it.
Retrograde Twin | 1 | shoulder | stride | Leads with the shoulder bearing the lower yolk, feet pulling in the opposite direction. | A short back step brings both yolks into line and releases the long sweep.
Apse Comet | 7 | back | sway | Pivots at the apse rail until the uppermost vertebra passes above the shoulder. | The head ducks to leave the terminal bead a clear arc over the bowed neck.
The Long Conjunction | 0 | hip | brace | Anchors one boot on the chalk dial and marks the passing bead by turning at the waist. | The palm comes down to the belt just before the two bodies align.
Low Tide Sieve | 6 | jaw | kneel | Follows the sluice from below on bent knees, closed jaw plates just above the waterline. | The chin drops across the current so its middle plate cuts down through the surface.
Cradle Drift | 1 | offhand | stoop | Brushes the water with the loaded hand and advances when the ripples meet. | The graft lifts out of the water with its lower yolk still dripping.
Pinhole Planet | 4 | chest | stalk | Circles the white surveying stone one foot in front of the other while the ring tilts above it. | It steps squarely behind the stone, lining the opening up over the central mass.
Mother of Small Orbits | 5 | head | stride | Walks near the gutter lip keeping the six pale rays clear of the low bridge. | When the middle ray crosses the stair lamp the chin tips forward into the fan.
Caul Bearer | 2 | shoulder | sway | Moves sideways in the bridge wind, the heavy sac resting inside the high shoulder. | A final step across the wind presents the rigid rim ahead of both feet.
Late Arrival | 3 | jaw | stoop | Climbs the ramp in short quick steps with the caliper horns projected beyond the chin. | The head briefly lifts at the ramp edge before the two hooks shut beneath it.
Comet Factor | 7 | hand | kneel | Marks the dust with its clenched fingertips and advances on a knee behind each mark. | The terminal bead whips out from the back of the hand to erase the last mark.
The Moon is Breech | 0 | back | brace | Walks backward beneath the crossing arch with both hands supporting the heavy lower spine. | The hips turn first, carrying the red mass past the torso before its pale satellite rises.
White Crater | 5 | offhand | stalk | Follows the shaft rail with the high points at its wrist brushing the handhold. | The hand rises from the rail and turns the exposed navel frontward.
First Foot | 2 | jaw | kneel | Sets a boot on the stair below and peers after it with its swollen jaw. | It lifts the heel, rests its weight on the trailing knee and jabs with the caul.
Night Pessary | 4 | hand | sway | Tilts the handheld orbit over successive steps like a plumb line, taking a pace at each transit. | The other hand drops when the moon reaches the bottom of the ring.
The Unborn Meridian | 6 | chest | stride | Advances down the meridian seam with the three caul plates held against the sternum. | The boot catches the last seam, throwing the centre plate into the upper guard line.
Transit Waif | 0 | offhand | kneel | The low scout follows floor grooves with its free fingertips and keeps the two moons tucked behind its knee. | It opens that knee on the sill to let the orbital pulse cross the threshold.
Perigee Crier | 3 | shoulder | stride | The caller draws a separate note from each rail by turning the forked shoulder as it climbs. | The second rail rings clear when the shoulder leaves it to bring both points inward.
"""
SETS = [
    dict(number='09', slug='house_of_the_last_blink', family='optic', title='House of the Last Blink',
         thesis='The ward lost the ability to close its eyes. Shutters, recording plates and looking holes have grown eyelids, and their optic nerves have learned to walk. Sightlines are organs here.',
         palette=['#95586c','#e5d7c6','#a2e8d6','#27243d'],
         floors=['The Lamp Queue','Dormitory of Thin Curtains','Clock Attic','The Shuttered Meridian','Yawning Arcade','Glass Chart Room','Dawn Parapet','The Last Bed'],
         rows=OPTIC, mimic='Blink Case', double='The Delayed Pupil',
         doubleSkin='During emergence its pupil stays fixed on the former mirror square while the face follows the player.',
         props=['Lamp-trimming box','Bedside spectacles case','Watch oil drum','Survey transit case','Curtain-weight hamper','Chart-slide drawer','Signal mirror locker','Bed-foot blanket chest']),
    dict(number='10', slug='the_cellar_with_teeth', family='vat', title='The Cellar with Teeth',
         thesis='Food in the abandoned curing house learned to taste the people who made it. Its tools now have palates. Each resident carries an organ at a different stage of ripening.',
         palette=['#a66364','#f1d89d','#bad45d','#3a2a3e'],
         floors=['Brining Room','Warm Proofing Gallery','Whey Steps','The Open Fermenter','Apple Press Hall','Hanging Cure','Candle Cellar','Table for One'],
         rows=VAT, mimic='Palate Crock', double='The Aftertaste',
         doubleSkin='A seam of rind under the chin keeps chewing after the jaw in the reflection has gone still.',
         props=['Salt keeper','Proofing cloche','Whey churn','Cooper’s sample cask','Pip drawer','Hanging spice hamper','Tallow crock','Lidded tureen']),
    dict(number='11', slug='the_marrows_on_air', family='radio', title='The Marrows on Air',
         thesis='A buried relay has found carrier waves inside fossil marrow. Bones transmit their final sounds until a body grows around each signal. Tuning organs remain exposed like ears turned inside out.',
         palette=['#997f82','#d2c7af','#f9ab54','#39364b'],
         floors=['Contact Pit','Relay Ossuary','Chord Quarry','Tape Sluice','Cable Trench','Mast Walk','Copper Bellows','The Silent Studio'],
         rows=RADIO, mimic='Listening Cabinet', double='The Returned Voice',
         doubleSkin='The reflected throat pulses just before the player speaks; a tiny ivory grille shows through the soft palate when it opens.',
         props=['Contact survey box','Valve carrier','Crystal drum','Tape transit case','Cable splice canister','Signal lamp locker','Bellows cabinet','Master disc drawer']),
    dict(number='12', slug='the_unborn_observatory', family='astral', title='The Unborn Observatory',
         thesis='Gestation follows the transit tables. Small moons grow in place of organs; their cauls drag across the astronomical instruments that will deliver them. Each floor waits for a different conjunction.',
         palette=['#b77597','#e9d8bd','#91d6f1','#25283e'],
         floors=['Waxing Sill','The Flood Gauge','Transit Nursery','Apogee Sling','Retrograde Stair','Low Tide Gutter','Breech Bridge','The Unlit Meridian'],
         rows=ASTRAL, mimic='Cradle Instrument', double='The Next Phase',
         doubleSkin='Its navel carries a second heartbeat, visible a fraction before the reflection inhales.',
         props=['Ephemeris box','Tide gauge case','Transit drum','Counterweight basket','Dial transit chest','Water clock jar','Caul litter','Birth register drawer']),
]


SILHOUETTES = {
    'optic': ('a fan of bone shutters over one shoulder', 'a hanging optical stole crossed with blind eyelets',
              'a pair of stiff retinal panels folded behind the neck', 'a collar of small eyes and a slit skirt of dark slide film'),
    'vat': ('a split butcher apron and swollen culture pockets', 'a wide whey bib and an asymmetric row of rind weights',
            'a peaked peel hood and a divided hide apron', 'a harness of pale pressing straps and a flour-dark apron'),
    'radio': ('a shoulder rack of fossil antennae and a narrow ground strap', 'a frequency comb above one scapula and a grille at the waist',
              'a resonant ear plate on the back of a belted tunic', 'a collar of amber-tipped receivers and a pair of broken sleeve cuffs'),
    'astral': ('a blue-beaded transit sash across the breast', 'a pelvic arc and layered caul panels at the waist',
               'a starched orbital cape split over the spine', 'an ivory meridian collar and a forked astronomer’s robe'),
}
REFERENCE = {
    'stride': 'Bloodborne, Church Servant. Its processional advance becomes measured footfalls supporting an asymmetrical organ.',
    'brace': 'Bloodborne, Church Giant. A readable transfer of weight precedes commitment; grafts load against planted feet.',
    'kneel': 'Bloodborne, Labyrinth Watcher. A low waiting silhouette delays the reveal of the working arm above the knee.',
    'stoop': 'Bloodborne, Huntsman. The hunched patrol shape shifts its weight to carry a displaced organ in place of a tool.',
    'stalk': 'Bloodborne, Snatcher. Deliberate foot placements carry an asymmetrical silhouette whose striking side is legible.',
    'sway': 'Bloodborne, Church Servant. A deliberate upright walk becomes an off-centre sway around a sensory organ.',
}
SITE = {'head':'the cranial vault','jaw':'the jawline','hand':'the leading wrist','offhand':'the trailing wrist',
        'chest':'the breastbone','back':'the shoulder blades','hip':'the outer pelvis','shoulder':'the raised shoulder'}


def wardrobe(parts, sockets, family, cut, height, bulk, side, index):
    a=Anatomy()
    size=height/1.75
    p=sockets['pelvis']; c=sockets['chest']; b=sockets['back']; h=sockets['head']; sh=sockets['shoulder']
    def place(kind,anchor,dx,dy,dz,w,H,d,material,angle=0):
        a.solid(kind,anchor[0]+dx*size*side,anchor[1]+dy*size,anchor[2]+dz*size,
                w*size,H*size,d*size,material,angle*side)
    # A garment changes bulk across the torso while the working hands and feet stay readable.
    for q in parts:
        if q[0]=='foot':q[7]=3
        if q[0]=='shank' and cut in (1,3):q[7]=3
    place('egg',p,0,.055,0,.18*bulk,.115,.132*bulk,3,side*4)
    if family=='optic':
        for j in range(3+cut):
            t=(j-(2+cut)/2)/max(1,2+cut)
            if cut==0:place('egg',sh,.05+t*.22,.08+abs(t)*.12,-.055,.046,.16,.027,1,t*48)
            elif cut==1:
                place('egg',c,-.08+t*.042,-j*.07,.042,.065,.09,.028,3,12)
                place('ring',c,-.08+t*.042,-j*.07,.067,.028,.031,.009,1,13)
            elif cut==2:place('box',b,t*.38,.10+abs(t)*.2,-.067,.073,.19,.026,3,t*64)
            else:
                place('egg',b,t*.38,.10+abs(t)*.09,-.03,.055,.073,.034,1,t*27)
                place('egg',b,t*.38,.10+abs(t)*.09,-.059,.024,.037,.014,2)
        for s in (-1,1):
            place('box',p,s*.086,(-.13 if cut!=3 else -.18),.08,.070,.18+cut*.014,.024,3,-s*12)
        place('egg',c,0,-.055,.025,.048,.065,.027,2,-18)
    elif family=='vat':
        for s in (-1,1):
            place('egg',p,s*.077,-.16,.11,.105,.23,.033,3,s*-10)
            place('egg',c,s*.105,.00,-.01,.028,.19,.026,1,-s*18)
        if cut==0:
            for j in range(4):place('egg',p,.17-j*.012,-j*.064,.077,.063,.069,.056,2 if j==3 else 0)
        elif cut==1:
            place('egg',c,0,-.075,.012,.17,.19,.038,1,4)
            for j in range(3):place('ring',p,-.17,-j*.084,.054,.047,.061,.021,1,6)
        elif cut==2:
            place('cone',h,0,.105,-.050,.144,.205,.135,3,-13)
            place('egg',b,0,.023,-.01,.17,.19,.057,0)
        else:
            for j in range(3):place('box',c,0,-.06*j,.042,.14-j*.012,.014,.025,1,8)
            place('egg',sh,.02,-.015,.026,.097,.097,.072,0)
        for j in range(3+index%4):
            t=j/(2+index%4)-.5
            place('egg',b,t*.32,.055-abs(t)*.10,-.04,.054,.075,.05,2 if j==index%3 else 0)
    elif family=='radio':
        place('box',c,-.06,-.06,.023,.032,.24,.021,3,23)
        if cut in (0,1,3):
            loc=b if cut!=3 else sh
            for j in range(3+cut):
                t=j/(2+cut)-.5
                place('cone',loc,t*.31,.11+abs(t)*.115,-.04,.022,.13+abs(t)*.05,.022,1,t*38)
                place('egg',loc,t*.38,.25+abs(t)*.09,-.04,.028,.03,.027,2)
        if cut==2:place('ring',b,0,-.015,-.026,.155,.20,.045,1,15)
        if cut in (1,2):
            for j in range(5):place('box',p,(j-2)*.049,.030,.139,.014,.050,.014,1,13)
        if cut==3:
            for wrist in ('hand','offhand'):place('ring',sockets[wrist],0,.06,.012,.062,.047,.022,1)
        for s in (-1,1):place('egg',p,s*.083,-.12,-.072,.09,.21,.048,3,s*-8)
    else:
        for s in (-1,1):
            place('egg',p,s*.10,-.19,-.08,.084,.25,.055,3,s*13)
            if cut==3:place('ring',sh if s>0 else sockets['offshoulder'],0,.055,-.02,.083,.061,.032,1,s*23)
        if cut==0:
            place('box',c,-.015,-.02,.042,.035,.23,.015,3,25)
            for j in range(5):place('egg',c,.06-j*.034,.14-j*.07,.06,.023,.025,.015,2)
        elif cut==1:
            place('ring',p,0,0,.095,.16,.12,.028,1,21)
            for j in range(4):place('egg',p,(j-1.5)*.084,-.15,.095,.063,.18,.029,0,(j-1.5)*11)
        elif cut==2:
            for s in (-1,1):place('egg',b,s*.102,-.05,-.08,.105,.24,.037,3,s*23)
        else:place('ring',c,0,.145,-.038,.169,.069,.028,1,4)
        for j in range(3+index%3):place('egg',b,0,.09-j*.064,-.037,.031,.041,.035,2 if j==2 else 1)
    parts.extend(a.parts)


def organ_at(parts,sockets,family,organ,socket,h,bulk,side,pose):
    a=Anatomy()
    appendage(a,family,organ,0,0,0)
    anchor=sockets[socket]
    radius=h/1.75*({'jaw':.51,'head':.67,'chest':.82,'hip':.75,'back':.71,'shoulder':.73}.get(socket,.60))
    dx,dy,dz={
        'head':(.012,.065,.025),'jaw':(.043,-.021,.067),'chest':(0,-.056,.027),
        'hip':(.055,.014,.068),'shoulder':(.037,.045,.02),'hand':(.019,-.042,.018),
        'offhand':(-.019,-.042,.018),'back':(0,.01,-.06),
    }[socket]
    orientation=-1 if socket=='back' else 1
    for j,q in enumerate(a.parts):
        kind,x,y,z,rx,ry,rz,m,tilt=q
        if pose in ('tell','strike','recover'):
            phase=('tell','strike','recover').index(pose)
            if family=='optic' and organ==1:
                branch=-1 if j<3 else 1
                x+=branch*(.025,-.072,.04)[phase]; y+=branch*(.070,-.015,-.045)[phase]
                tilt+=branch*(10,-17,7)[phase] if j%3==0 else 0
            elif family=='vat' and organ==6:
                y*= (.77,1.18,1.01)[phase]; z+=(0,.16 if j==5 else .052,.035)[phase]
                tilt+=(9,-21,5)[phase]
            elif family=='radio' and organ==7 and j>0:
                spread=((j-1)//2-2)/2
                x+=spread*(-.07,.12,.035)[phase];y+=abs(spread)*(.06,-.015,-.07)[phase]
            elif family=='astral' and organ==0 and j:
                y+=((.04,-.035,-.11) if j==1 else (.093,.02,-.037))[phase]
                x+=((.03,-.05,.04) if j==1 else (-.04,.05,.09))[phase]
        parts.append([kind,round(anchor[0]+dx*side*h/1.75+x*side*radius,4),
            round(anchor[1]+dy*h/1.75+y*radius,4),round(anchor[2]+orientation*(dz+z*radius) if socket!='back'
            else anchor[2]+dz-z*radius,4),round(rx*radius,4),round(ry*radius,4),round(rz*radius,4),m,round(tilt*side,2)])


def resident(data,n,row,pose='idle'):
    name,id_text,site,stance,move,cue=[v.strip() for v in row.split('|')]
    organ=int(id_text)
    floor=n//4 if n<32 else 0
    cut=(n%4+floor)%4
    side=1 if (n+n//4)%4 in (0,3) else -1
    family=data['family']
    family_index=('optic','vat','radio','astral').index(family)
    seed=13*n+family_index*19
    height=(1.61,1.78,1.84,1.98,1.71,1.65,1.89,1.95)[(n+floor*2)%8]
    bulk=(.94,1.20,.86,1.05,1.13,1.24)[(n+2*floor+family_index)%6]
    if n==32:height,bulk=1.38,.83
    if n==33:height,bulk=2.04,.91
    parts,sockets=figure(height=height,bulk=bulk,stance=stance,pose=pose,side=side,seed=seed)
    wardrobe(parts,sockets,family,cut,height,bulk,side,n)
    organ_at(parts,sockets,family,organ,site,height,bulk,side,pose)
    anatomy,action=ORGANS[family][organ]
    outline=SILHOUETTES[family][cut]
    shape=f'The figure wears {outline}. Its working organ emerges from {SITE[site]}. {anatomy}'
    return dict(name=name,shape=shape,move=move,attack=cue+' '+action,reference=REFERENCE[stance],parts=parts)


def mirror(data):
    parts,sockets=figure(1.71,1.02,'stride','idle',-1,int(data['number']))
    a=Anatomy();family=data['family']
    x,y,z=sockets['head']
    if family=='optic':
        a.hoop(x-.039,y+.008,z+.093,.027,.025,.010,3)
        a.lobe(x-.039,y+.008,z+.105,.015,.013,.008,2)
    elif family=='vat':
        for j in range(5):a.lobe(x+(j-2)*.018,y-.064,z+.090,.013,.011,.009,2)
    elif family=='radio':
        for j in range(4):a.plate(x+(j-1.5)*.014,y-.064,z+.096,.004,.015,.006,3)
    else:
        x,y,z=sockets['pelvis']
        a.hoop(x,y+.13,z+.112,.038,.032,.014,1);a.lobe(x+.005,y+.13,z+.126,.020,.020,.011,2)
    parts+=a.parts
    return dict(name=data['double'],shape='An unequipped human mirror figure shows the material study. At the mirror it takes the visitor’s proportions, handedness and worn equipment. '+data['doubleSkin'],
        move='It retraces the visitor’s last step in reverse. The rear heel comes down one beat before its reflection at the sill.',
        attack='Its reflected guard lingers as the real shoulder drops. It repeats the last visible hand arc one beat late; guard that arc, then counter while the matching hand remains extended.',
        reference='Bloodborne, Hunter of Hunters. Reading a peer’s equipment and stance becomes a reflection with a displaced contact beat.',parts=parts)


def coffer(data,floor):
    family=data['family']
    prop=data['props'][floor]
    side=(-1,1)[floor%2]
    posture=('kneel','stoop','brace','kneel','sway','stoop','stalk','kneel')[floor]
    height=1.15+.04*(floor%3)
    parts,sockets=figure(height=height,bulk=.91,stance=posture,pose='tell',side=side,seed=41+floor*5)
    wardrobe(parts,sockets,family,floor%4,height,.91,side,floor)
    organ_at(parts,sockets,family,floor,('chest','hand','head','jaw','shoulder','chest','hand','hip')[floor],height,.91,side,'idle')
    # Hollow coffer pieces split forward from a crouching figure. Front skirt is
    # already folded down; the near knee and the lower arms break the upper rim.
    a=Anatomy(); w=(.29,.34,.245,.35,.37,.31,.27,.39)[floor]; depth=.225
    H=(.26,.21,.32,.26,.18,.29,.26,.18)[floor];cz=-.015; bottom=.11
    round_case = (family,floor) in {
        ('vat',1),('vat',2),('vat',3),('vat',6),('vat',7),('radio',2),('radio',4),
        ('astral',2),('astral',5),('optic',2)}
    kind='egg' if round_case else 'box'
    a.plate(0,bottom,cz,w,.022,depth,3)
    a.solid(kind,0,bottom+H,cz-depth,w,H,.034,3)
    for s in (-1,1):
        a.solid(kind,s*w,bottom+H,cz,.035,H,depth,1)
        a.solid(kind,s*(w-.027),bottom+.045,cz,.042,.065,depth+.005,3)
        a.lobe(s*w*.82,.067,cz+.10,.062,.066,.094,1)
    a.plate(0,bottom+H*.29,cz+depth,w,.045+H*.10,.043,3,-4)
    # Hinged lid rises behind the shoulders, connecting the person's outline with the vessel.
    x,y,z=sockets['back']
    a.solid(kind,x,y-.02,z-.14,w*.92,.17,.043,1,side*7)
    a.plate(x,y-.07,z-.18,.032,.21,.024,3,side*7)
    desc,tell=[
        ('a folded bail','The folded bail pitches up behind the emerging head'),
        ('two lifting ears','The left lifting ear crumples as an elbow rolls over it'),
        ('a graduated dial','The dial rotates backward as the figure tips the lifted lid'),
        ('a stiff transverse strap','The strap draws tight across the opening forearm'),
        ('two slotted finger pulls','The nearer pull lifts off the front rim, revealing actual fingers underneath'),
        ('a stepped vent','The vent flexes three times in time with the breathing shoulder'),
        ('a row of raised studs','The outer studs sink as the weight transfers to one foot'),
        ('a shallow nameplate','The figure’s brow pushes the nameplate out from inside'),
    ][floor]
    if floor==0:a.hoop(x,y+.085,z-.18,.087,.067,.021,1)
    elif floor==1:
        for s in (-1,1):a.hoop(s*(w+.014),bottom+H*1.6,.02,.074,.071,.025,1,s*21)
    elif floor==2:
        a.hoop(0,bottom+.10,cz+depth+.055,.079,.063,.021,1)
        a.beam(0,bottom+.10,cz+depth+.075,.036,bottom+.14,.01,2)
    elif floor==3:a.plate(0,bottom+.095,cz+depth+.04,w,.022,.024,1,-6)
    elif floor==4:
        for s in (-1,1):a.hoop(s*.18,bottom+.11,cz+depth+.031,.066,.034,.02,1)
    elif floor==5:
        for j in range(3):a.plate(x+.017*j,y+.06+j*.028,z-.18,.077-j*.009,.019,.036,1)
    elif floor==6:
        for j in range(5):a.lobe((j-2)*.078,bottom+.11,cz+depth+.04,.019,.021,.029,2)
    else:a.plate(0,bottom+.112,cz+depth+.049,w*.62,.033,.015,1,-4)
    parts+=a.parts
    return dict(name=data['mimic']+' — '+prop,shape='A '+prop.lower()+' with '+desc+' unfolds at the front. Behind the rim is a compact human figure with articulated hands and feet, carrying the hinged lid between its shoulder blades.',
        move='In the '+data['floors'][floor]+' its closed shell stands still. At emergence it lifts the lid on its back, plants a hand on the rim and shifts onto the foot nearest the opening.',
        attack=tell+'. The reaching hand seizes the rim and tips the shell forward. Sidestep the leading corner and counter at the exposed collar as it braces its knees to right the shell.',
        reference='Dungeon Master, Rockpile. A low lump of familiar material waits before extending living appendages; the portable vessel betrays itself along its breathing seam.',parts=parts)


def generate(data):
    rows=data['rows'].strip().splitlines();assert len(rows)==34
    forms=[resident(data,i,row) for i,row in enumerate(rows)]
    forms.append(mirror(data))
    forms.extend(coffer(data,i) for i in range(8))
    captions={
        'optic':(('Press rear heel','Carry pelvis past ankle','Plant toe under sights'),
                 ('Lift the high eye','Discharge at two heights','Blink low at the fork')),
        'vat':(('Load the near knee','Sway under the crop','Plant the opposite heel'),
               ('Compress the four bands','Swing the heavy drop','Hold the open seam')),
        'radio':(('Touch stone with forefoot','Transfer onto the stone','Bring rear foot under throat'),
                 ('Gather the aerial tips','Splay on the carrier pulse','Let the amber tips droop')),
        'astral':(('Lift knee over cradle','Carry the oval forward','Settle beneath its rim'),
                  ('Lift the pale satellite','Oppose the red body','Expose the sagging moon')),
    }
    motion={'form':3}
    for group,poses,names in zip(('gait','attack'),(('lift','pass','plant'),('tell','strike','recover')),captions[data['family']]):
        motion[group]=[dict(label=name,parts=resident(data,3,rows[3],pose)['parts']) for pose,name in zip(poses,names)]
    assert len(forms)==43 and len({f['name'] for f in forms})==43
    for form in forms:
        assert all(min(p[4:7])>0 and p[7] in range(4) for p in form['parts'])
    return {k:data[k] for k in ('title','thesis','palette','floors','mimic')} | dict(forms=forms,motion_study=motion)


if __name__=='__main__':
    for record in SETS:
        path=Path(__file__).with_name(record['number']+'_'+record['slug']+'.json')
        path.write_text(json.dumps(generate(record),ensure_ascii=False,separators=(',',':'))+'\n',encoding='utf-8')
