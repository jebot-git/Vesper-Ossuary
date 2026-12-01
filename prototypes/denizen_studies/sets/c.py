"""Model recipes for the four late collections. Local X is right and +Z is the face."""
from math import atan2, cos, degrees, hypot, pi, sin
from pathlib import Path
import json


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


# Each support returns the organ socket and leaves a distinct ventral opening or underside.
def trunk(a, gait):
    if gait == 'tongs':
        for s in (-1, 1):
            a.beam(s*.29,.08,.04,s*.48,.57,.07)
            a.beam(s*.48,.57,.04,s*.18,.94,.085,0)
            a.lobe(s*.29,.065,.17,.12,.065,.22,3)
        a.lobe(0,.96,-.08,.33,.23,.31)
        return 0,1.14,.11
    if gait == 'coil':
        for i in range(13):
            t=i/12
            a.lobe(.44*(1-t*.58)*cos(t*pi*2.7),.12+t*.51,
                   -.12+.34*(1-t*.50)*sin(t*pi*2.7),.13+t*.075,.12+t*.04,.17,0)
        return -.18,.82,.16
    if gait == 'float':
        a.lobe(0,.98,-.1,.38,.27,.39)
        for i in range(4):
            x=(i-1.5)*.13
            a.beam(x,.92,-.22,x+.09,.38+(i%3)*.10,.038,0)
            a.lobe(x+.09,.38+(i%3)*.10,-.22,.052,.082,.054,2)
        return .04,1.21,.13
    if gait == 'sled':
        for s in (-1,1):
            a.lobe(s*.25,.12,-.07,.15,.13,.51,1)
            a.lobe(s*.25,.16,.34,.11,.14,.18,0)
        a.lobe(0,.37,-.10,.34,.22,.52)
        return .02,.55,.18
    if gait == 'crab':
        a.lobe(0,.43,-.07,.43,.23,.37)
        for s in (-1,1):
            for i,z in enumerate((-.34,-.03,.27)):
                a.beam(s*.26,.4,z,s*(.53+.07*(i%2)),.49,z*.02+.054,0)
                a.beam(s*(.53+.07*(i%2)),.49,z,s*(.68+.03*i),.08,.047,1)
        return .10,.60,.21
    if gait == 'wheel':
        a.hoop(-.15,.42,-.01,.42,.42,.14,1)
        for i in range(5):
            phi=i*pi*2/5
            a.beam(-.15,.42,-.01,-.15+.36*cos(phi),.42+.36*sin(phi),.03,0)
        a.lobe(.16,.62,.03,.27,.18,.27)
        a.lobe(.34,.17,-.27,.09,.16,.16,3,18)
        return .14,.75,.19
    if gait == 'stilts':
        for x,z,k in ((-.4,-.14,-.12),(.28,.22,.16),(.05,-.38,.22)):
            a.beam(x,.06,z,x+k,.59,.049,1)
            a.beam(x+k,.59,z,x*.41,1.05,.065,0)
        a.lobe(0,1.09,-.09,.27,.19,.32)
        return .03,1.23,.14
    if gait == 'mantle':
        a.lobe(0,.82,-.05,.30,.15,.46)
        for s in (-1,1):
            a.lobe(s*.37,.78,-.03,.36,.078,.28,0,s*13)
            a.beam(s*.19,.82,.14,s*.68,.68,.038,1)
        a.lobe(.03,.63,-.50,.075,.09,.34,1)
        return 0,.91,.26
    if gait == 'knuckles':
        a.lobe(0,.65,-.10,.28,.31,.34,0,9)
        for s in (-1,1):
            a.beam(s*.17,.73,.11,s*.46,.42,.085,0)
            a.beam(s*.46,.42,.11,s*.36,.12,.065,1)
            a.lobe(s*.36,.085,.20,.12,.09,.19,1)
            a.lobe(s*.15,.22,-.32,.1,.23,.14,0,s*15)
        return -.04,.84,.21
    if gait == 'pearls':
        for i in range(7):
            t=i/6
            a.lobe(.17*sin(t*5.4),.16+t*.31,-.68+t*1.03,
                   .075+t*.19,.09+t*.13,.20,0)
        return -.10,.56,.34
    raise ValueError(gait)


GAITS = {
    'tongs': ('A pair of bowed shins leaves a lozenge of daylight beneath the belly.', 'It pinches the floor between its feet and releases one knee at a time.'),
    'coil': ('A tightening spiral of muscle lifts the forebody clear of its own tail.', 'The lowest loop adheres while the upper coil winds ahead, then hauls the tail around.'),
    'float': ('Four dependent cords hang at uneven lengths under a buoyant reservoir.', 'The cords touch down in order to brake each low drift; the shortest taps last.'),
    'sled': ('Twin cartilage runners cradle an elongated belly just off the floor.', 'The runner tips curl under and release together, sending it skating through a square.'),
    'crab': ('Six elbowed legs form an open cage around the low thorax.', 'The middle elbows carry the weight while the other four test the next square sideways.'),
    'wheel': ('A spoked bone wheel carries one hip while the other trails a blunt spur.', 'It rolls in a shallow arc and plants the dragging spur to turn.'),
    'stilts': ('Three slender shanks converge beneath a short breastbone.', 'It keeps two stilts set while the third folds almost to the breastbone.'),
    'mantle': ('A broad skin mantle spreads between two leading spars, above a tapering tail.', 'The mantle cups air near the ground, then tilts its long tail toward the turn.'),
    'knuckles': ('Oversized front knuckles outspan a pair of vestigial rear feet.', 'It walks over the knuckles in pairs, scooping both little hind feet forward.'),
    'pearls': ('Seven overlapping muscle bulbs enlarge down the body toward the head.', 'A contraction moves from the last bulb to the first, pushing the head over the threshold.'),
}

# Each tissue family occupies the dorsal surface and is visible in rear and side elevations.
def dorsal(a, family, y, width, rung):
    if family == 'optic':
        for i in range(3+rung%3):
            t=i/(3+rung%3)
            a.lobe(-width*.45+width*t,y+.09*t,-.28-.06*sin(t*pi),.11,.19,.075,1,25-50*t)
            a.lobe(-width*.45+width*t,y+.09*t,-.35-.06*sin(t*pi),.052,.085,.03,3)
    elif family == 'vat':
        for i in range(5):
            t=i/4
            a.lobe(width*(t-.5),y+.08*sin(t*pi),-.28-.08*sin(t*pi),
                   .095,.10+.035*((rung+i)%3),.12,2 if i==rung%5 else 0)
    elif family == 'radio':
        for i in range(4):
            x=width*(i/3-.5)
            a.beam(x,y-.07,-.24,x+.055,y+.18+.06*((i+rung)%4),.034,1)
            a.lobe(x+.055,y+.18+.06*((i+rung)%4),-.24,.052,.050,.042,2)
        a.hoop(0,y,-.33,.16,.12,.034,3)
    else:
        for i in range(5):
            t=i/4
            a.lobe(.08*sin(4*t),y-.2+t*.37,-.29-.12*sin(pi*t),.048,.071,.056,1)
        a.lobe(0,y,-.41,.10,.13,.075,2)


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

# Name, support, organ, and a particular performance beat for that resident.
OPTIC = """
Blink Sentry | tongs | 0 | It blinks once at each threshold before turning its chest down the aisle.
Waking Thread | pearls | 5 | The last bulb flashes while the lens is still pointing away.
Milky Kite | mantle | 3 | It travels edge-on across the lit doorway, presenting its veil only at the turn.
Keeper of the Last Lamp | stilts | 1 | At the first landing the shorter eye watches the lamp and the taller one tracks the visitor.
Sleep Crumb | crab | 6 | It hides under the cot until the crescent breaks the outline of its leg cage.
Nod Carpenter | knuckles | 2 | Each bowed step brings the striped tongue within a finger of the floor.
Vellum Floater | float | 7 | Its lower lens peers beneath the curtain before the upper one clears the hem.
The Bed With One Eye Open | sled | 0 | Both runner tips lift like bedposts as the eye turns toward the pillow.
Hourglass Squinter | wheel | 4 | Its prism traces a tilted figure eight as the hip rolls.
Watchman's Coil | coil | 1 | The shorter eye rests on the highest loop until the body draws tight.
Wick-Lid Beetle | crab | 0 | The outer eyelid settles onto the front elbow at each pause.
Nine-Minute Witness | tongs | 5 | Against the clock face, its extended lens marks the minute and its bent knee marks the hour.
Dayblind Calf | knuckles | 6 | It presses the crescent against the wall to find where the shutter opens.
Spare Retina | float | 3 | Its cords leave the floor only when all five eyelids close.
The Looking Worm | pearls | 5 | The telescope projects from a bulb exactly as wide as the spyhole.
The Noon Error | wheel | 7 | Its two sights agree only as the spur catches on the meridian mark.
Yawn Funnel | coil | 2 | It sweeps its tongue across the low arch before the rest of the body follows.
Milkglass Shiver | mantle | 4 | A breath beneath the wing tips tips the prism into a band of moonlight.
Dormer Guest | stilts | 3 | Two legs remain outside the sleeping alcove while the veil feels along its ceiling.
The Leftward Dream | sled | 7 | The two lenses cross slowly as the whole body drifts sideways into the landmark.
Second Shutter | tongs | 3 | The pointed knee opens a gap through which a second spectator can read the trailing eyelid.
Blackspot Borer | pearls | 6 | Coming through the chart cabinet, the dark notch appears before the eye itself.
Parallax Crab | crab | 1 | Its fork stays upright while its knees carry it between two sightlines.
The Unexposed Plate | knuckles | 4 | Its shoulders pivot about a single planted knuckle so the prism never leaves the easel.
Dawn Rag | mantle | 2 | Its tongue hangs between the spars like a torn pennant in the first light.
Marginal Eye | wheel | 6 | A single roll carries the notch along the ledge until the spur clicks.
Ciliary Bell | float | 0 | It taps the rear cord on the rail and faces inward over the stair.
Godmother of Glare | stilts | 7 | Both lenses catch the high window while a lifted stilt separates the two reflections.
Last Lid | sled | 3 | It pushes a curtain of eyelids through the door at ankle height.
Cataract Purl | coil | 0 | Its lowest loop remains in shadow after the white shutter reaches the dais.
Needle at Sunrise | tongs | 2 | It keeps the tongue hidden behind its tall knee until both feet plant.
The Eye That Woke Alone | float | 5 | Four dangling cords brush the foot of the altar while the telescope inspects the empty bed.
Mote Under Glass | pearls | 4 | The low scout leaves the cell nose first and pulls its last bulb through before turning.
The Long Eyewitness | stilts | 1 | The roaming caller taps the taller eye on a lintel; its partner answers with two softer taps.
"""
VAT = """
Pickle Prawn | crab | 2 | It sets all six elbows on the lip of a trough before levering up the jaw.
Peel Mouse | pearls | 4 | Each bulb squeezes through the drain behind the last fold of rind.
Vinegar Cantor | stilts | 5 | The three pores sing at different heights as the stilts lift.
The Brining Knee | tongs | 6 | Its folded shins straddle the salt channel so the drip falls exactly between them.
Proofling | float | 0 | The last gas nodule stays flat until the hanging cords touch the flour.
Wooden Spoon Calf | knuckles | 3 | One spoon lobe knocks the trough while its opposite knuckle drags.
Gluten Shuttle | sled | 4 | Its fold stretches between the proofing rails then wrinkles on the return.
The Dough That Remembers | coil | 7 | A moving seam travels round the lowest coil a moment before the two valves open.
Whey Louse | crab | 5 | Each pore samples a different trickle as it straddles the separating gutters.
False Curd | wheel | 1 | It rolls flat on the wheel until the pale comb rises above the vat rim.
Pastry Skate | mantle | 4 | Its leading spar skims the hanging sheets and the rind folds in their wake.
Rennet Widow | stilts | 7 | Her two valves open in sequence as the third leg tests the sloping drain.
Brass Belcher | knuckles | 0 | It polishes a spot on the fermenter with its knuckles before backing away.
Pellicle Dog | tongs | 1 | A tremor climbs the membrane teeth when a foot first presses the cask stave.
Little Tapworm | pearls | 5 | Its last two bulbs hang in the tap while the pores try the room air.
The Overflow | float | 6 | The shoulders bob under the roof while the lowest lobe drips straight into the barrel.
Press Ratchet | wheel | 2 | Its jaw catches successively higher notches as the wheel climbs the press.
Pulp Canoe | sled | 3 | The spoon lobes part the mash ahead of its runners.
Must Colander | crab | 0 | One elbow leans against the sieve while the nodules fill from the other side.
The Pipsmith | knuckles | 1 | Its whole weight rests on one knuckle as it fits the last seed between the teeth.
Hanging Crud | float | 7 | The lower edge of the valve brushes the hook while its cords unwind.
Saumure Eel | coil | 6 | It turns one exposed band toward the smoking shelf at each bend.
Rind Sailer | mantle | 4 | The entire fold catches the draft; the broad tail swings the other way.
The Long Cure | stilts | 3 | Both spoon lobes strike the hanging joints as it measures each gap with a stilt.
Candling Grub | pearls | 0 | Its belly bulbs cloud the cellar light one after another.
Yeast Rib | tongs | 5 | It takes a wide stance across the cracks before the three pores begin to hiss.
The Unripe Wheel | wheel | 6 | A clear droplet remains at the lowest band for a full turn.
Mother in the Rind | coil | 1 | The lowest coil circles a single cheese while its teeth gently test the upper crust.
Feast Skimmer | mantle | 7 | Its spread valves cast a double shadow along the tablecloth.
Course of Fingers | crab | 3 | The spoon lobes tap the empty plates as the side legs retreat.
Heel of the Loaf | sled | 2 | It drags the lower jaw along the board until the runners reach the carved edge.
The Table Swallows Last | knuckles | 4 | Every fold of rind opens toward the head of the table as the rear feet catch up.
Crumb Rat | sled | 1 | The roaming scout uses its comb as a feeler at low sills, then folds flat and skates underneath.
Cellar Whistle | stilts | 5 | The roaming caller plants three legs over a drain and calls down it through the middle pore.
"""
RADIO = """
Dial Trilobite | crab | 0 | Its forelegs remain still while the wheel turns toward the warmest stone.
Bandworm Receiver | pearls | 6 | The broad horn snags on a seam; each bulb feeds itself through behind it.
Static Vane | mantle | 3 | Its stone vanes flutter a moment after each wing changes direction.
Antenna of the Pit | stilts | 7 | The tips rise above the pit rim first; the skin between them remains below sight.
Dead Air Snail | coil | 2 | It keeps the spiral against the rock and follows the echo from its own shell.
Waveband Walker | tongs | 4 | The nearest bar goes dark whenever a heel touches the copper line.
Mouth of the Station | float | 6 | It tests the ceiling cradle with a cord before easing the horn out of its socket.
The First Broadcast | knuckles | 1 | Its lower tine touches the lectern until the last knuckle comes off the floor.
Flint Singer | wheel | 5 | The crown turns against its rolling hip like a tuning peg.
Tuning Cray | crab | 1 | It pinches both tips against a stone lip to silence them between steps.
Silt Spool | sled | 2 | Its soft spiral brushes lines in the powder behind the broadcast desk.
The Chord in the Wall | float | 3 | Four cords hang motionless before a vibration reaches the five leaf tips.
Marrow Cassette | sled | 4 | It runs its grille along the spool rack until a tooth catches.
Headless Lector | knuckles | 0 | One shoulder rises as its wheel begins scanning the empty seats.
Needlefish | mantle | 5 | The wings rise high enough for the pin to skim a wax cylinder.
The Voice in Reverse | coil | 6 | The horn sounds while the crest of its spiral travels toward the rear.
Buried Piper | stilts | 3 | One leg tests the cable trench while the leaf fan clears the edge.
Petrified Hiss | pearls | 4 | The last bulb is still in the conduit when the front grille crackles.
Kilohertz Hog | tongs | 1 | The tines are level with the wall brackets when its knees are shut.
The Receiver's Jaw | crab | 2 | Three legs on one side hold the cutbank while the ear meets the bare seam.
Quarter-Tone Kite | mantle | 7 | The outer antennae rock in the bridge wind a half beat after the inner ones.
Salt Crank | wheel | 0 | The two circles appear concentric just before the spur drops.
Backscatter Polyp | float | 6 | Its trailing cords kiss the rail and the horn twists toward the opposite pier.
The Mast Below | stilts | 5 | Its crown clears the iron crosspiece before its feet find the narrow sill.
Basalt Ear | coil | 2 | A ridge slips quietly around the base of the ear on each ascent.
Valve Asleep | knuckles | 4 | Three silent steps precede a single scrape of grille against the bench.
Spark Caddis | crab | 7 | The dry tips tap together as the legs cross the copper comb.
Dead Father's Channel | tongs | 3 | The leaf fan opens toward the empty chair while its bowed legs close.
Drop Needle | float | 5 | The crown tips toward the lacquer and its cords shorten above the groove.
Side B | wheel | 4 | One circuit of the copper disc carries the grille past the gap in the sleeve.
The Shell in the Wire | pearls | 1 | Its tines seize the guide wire and the bulbs travel along behind.
Silence at the Carrier | sled | 0 | The runners slow at the studio light while the central bead turns toward the empty booth.
Contact Flea | crab | 2 | A low roaming scout trails the spiral across threshold screws to locate the next vibration.
Interval Signal | stilts | 6 | The caller plants its rear stilt first, then swings the horn toward each occupied landing.
"""
ASTRAL = """
Umbilical Surveyor | stilts | 4 | The little moon steadies in the ring as the longest leg finds the next crater.
Pale Meniscus | mantle | 2 | It dips one wing over the horizon mark, exposing the curl within the sac.
Little Flood | pearls | 1 | Two yolks rock out of phase while the tail still clings to the launch rail.
The Waxing Child | coil | 0 | Its upper coil rises just far enough for both bodies in the oval to catch the light.
Wax Sentinel | tongs | 6 | The three sutures line up between the inward knees before the feet part.
Solar Midwife | knuckles | 3 | Its knuckles knead opposite sides of the basin before the calipers spread.
Rill Nurse | sled | 1 | The runner tips trace twin curves around a shallow lunar pool.
The Second Contour | float | 4 | Its dangling cord bisects the chart as the moon passes the near side of the ring.
Pod Walker | crab | 2 | Its middle pair of knees frames the transparent sac against the dark trench.
Tidal Wick | coil | 7 | A contraction folds up the spine while the lowest loop drains.
Eyeless Eclipse | wheel | 4 | The sphere crosses the ring just as the dragging spur reaches the dial.
First Heart Under Glass | stilts | 0 | All three legs freeze while the smaller of the two bodies makes a complete orbit.
Dust Cocoon | float | 6 | The cords draw together and the outermost suture turns chalk pale.
Little Apogee | mantle | 5 | The pointed crown cuts a second shadow across the trailing wing.
Mother's Hitch | knuckles | 7 | Each knuckle bears the burden until the bright bead reaches the top of the helix.
The Egg at Standstill | sled | 2 | Its runners slide through the sling while the suspended curl holds the same horizon.
Umbra Pup | pearls | 3 | The calipers reach around the far side of the sill before a bulb follows.
Retrograde Twin | tongs | 1 | The lower yolk sways against the direction of every step.
Apse Comet | mantle | 7 | The final bead stays bright for a full beat after the wings fold.
The Long Conjunction | wheel | 0 | The bodies align with one spoke while the spur carves a crescent in chalk.
Low Tide Sieve | crab | 6 | The forward elbows settle into the sluices until only the three pale bars move.
Cradle Drift | float | 1 | Two hanging cords touch the water while the lower yolk rises.
Pinhole Planet | coil | 4 | It winds around a white stone and stares down through the tilted orbit.
Mother of Small Orbits | stilts | 5 | The crown eclipses the stair lamp between two successive footfalls.
Caul Kite | mantle | 2 | Each spar flexes away from the heavy sac in the dry wind above the bridge.
Late Arrival | sled | 3 | The two horns rock forward as both runners crest the last lip of the ramp.
Comet Kidney | pearls | 7 | Each bulb draws a short line through the dust and the helix wipes it away.
The Moon is Breech | knuckles | 0 | The larger body in the oval sags toward the floor as the knuckles seek purchase.
White Crater | wheel | 5 | Its crown meets its hip wheel for one instant above the open shaft.
First Foot | tongs | 2 | One knee touches the wall while the sac lowers into the shaft.
Night Pessary | float | 4 | The orbit pitches over the stairwell and the tiny moon sinks to its rim.
The Unborn Meridian | coil | 6 | A ripple reaches the summit and all three plates part in the light of the dying lamp.
Transit Seed | sled | 0 | The low scout follows floor grooves until the small bead clears the next sill.
Perigee Crier | stilts | 3 | The caller sounds the forks against separate rails; the second note carries up the stairs.
"""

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
REFERENCES = {
    'tongs': 'Bloodborne, Church Giant. Its weight settles before a committed blow; the bent shins turn that pause into a visible load spring.',
    'coil': 'Dungeon Master, Couatl. The suspended serpentine line becomes a tight muscle spring with a fixed base.',
    'float': 'Dungeon Master, Beholder. The suspended threat reads above the corridor floor; the dependent cords visibly sample the landing.',
    'sled': 'Dungeon Master, Giant Rat. The low approach hides beneath the reach of a standing guard; the runner tips telegraph its stop.',
    'crab': 'Dungeon Master, Giant Scorpion. Its low, broad footprint becomes a cage of walking elbows beneath one raised organ.',
    'wheel': 'Bloodborne, Wheelchair Mob. Offset rolling weight determines its turn; the dragging spur and bone wheel form part of the hip.',
    'stilts': 'Bloodborne, Celestial Emissary. The small body on elongated limbs becomes a three-point measuring gait.',
    'mantle': 'Dungeon Master, Flying Snake (Couatl). A broad suspended outline clears the floor; membrane spars articulate its banking turn.',
    'knuckles': 'Bloodborne, Scourge Beast. The forelimbs carry the initial rush; its enlarged knuckles let the player read the transfer of weight.',
    'pearls': 'Dungeon Master, Giant Worm. Peristalsis becomes a visible wave of separate tissue bulbs.',
}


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

# An individual phrasing decision for each performer on its floor, in roster order.
ACCENTS = {
'optic': """
The sentry waits until both feet have crossed the lintel before it commits.
The rear bulb dims twice; the second dimming cues the collar release.
Its leading spar stays up until the leftmost fringe begins the sweep.
Both eyes watch separate heights for two counts. The first shot passes at lamp height and the reply comes from the visitor's chest height.
Only the near three legs leave the shadow of the cot before the hook turns.
The first two tongue stripes creep out slowly; the third starts the snap.
Its lowest cord anchors at the curtain hem so the firing lane stays put.
The two toe tips level with the pillow before its shutter closes.
The spur acts as a pivot, carrying the prism through one shallow firing arc.
Only the upper loop uncoils. The two forks shoot along the tangent from the anchored loop.
Three elbows hold the ground and the opposite three raise the shutter to knee height.
A long pause between the second and final collar invites an early step. Read the last ring.
Its inner knuckle stays pressed against the sill, limiting the hook to one side.
The lowest dangling cord touches the slate just before the first lid clears the others.
The last bulb stays in the spyhole, which holds the thrust level throughout the exchange.
It pins its spur on the meridian and fires while the two sights align with the floor marks.
The first lash travels low beneath the arch; its tongue snags the sill at full reach.
It holds the high spar on the moonlit side until the side flashes have passed.
The planted stilts flank the sleeping alcove, hemming the sweep between them.
Lens overlap lasts for the length of one runner slide across the landing.
Its tall bent knee hides the middle eyelid until the opening widens at contact.
The hook emerges from the chart slot edge-on; its dark spot turns broadside at recovery.
Two middle feet settle across the seam before the low eye pivots to fire.
The planted knuckle marks the centre of its pivot and fixes the return lane.
A tremor runs down the pennant-like tongue as the spars close on the bridge.
The hooked arc stops abruptly against the ledge, leaving the pinhole in profile.
The cord that touched the rail slackens just before the shutter spits its flash.
One lifted stilt stays silhouetted against the high window until the crossed sparks clear it.
The eyelid fringe parts at ankle height and trails above the sliders on the return.
Closing a loop around the dais tilts the opening sharply upward before release.
The tongue comes out from behind the forward knee; its rear stripes remain visible at maximum reach.
At the altar the outermost collar grazes the bedside as it opens. The thrust follows that fixed bearing.
The scout makes its shortest flash from just inside the next sill, its tail still in the last room.
Its high eye sounds against the lintel before its low eye takes the incoming lane.
""",
'vat': """
The trough holds one flank steady as the barrel mouth pivots up toward the visitor.
The longest fold catches on the drain lip, delaying the plug's return by one count.
The palate hums first at each side and finally at its centre before it releases the curds.
The single heavy drop swings down between the knees. Both knees lock for the refill.
Its last nodule comes level with the flour line before the first bubble breaks away.
Only the lobe above the planted knuckle swings; the other knocks the trough again in recovery.
The leading runner remains against a rail while the rind unwinds across its path.
The back of the enclosing coil stays anchored under the trough throughout the clamp.
The middle pore faces the dividing gutter, placing the hollow curd exactly over its seam.
The wheel rolls forward under the comb, extending the rake toward its lower side.
It folds the trailing spar first, swinging the plug across the gap the spar leaves.
The low valve closes first; the open high valve frames the stretched hinge.
Its planted knuckles lean on the fermenter until the crop thrusts clear to release.
The creaking stave gives before the knee extends; the comb cuts above the bowed leg.
Two tail bulbs hold the tap, pointing all three pores along a single line.
The short cord tenses above the barrel before the drop swings across its mouth.
The wheel sticks against a notch at the apex of the bite, lengthening recovery.
Both paddles enter the mash; the one that emerges first carries the broadside.
It anchors the outside three elbows against the sieve to fire over the inner set.
Only the toothed edge above the planted knuckle moves as the seed slips loose.
The two lowest cords hold one rack hook until both valves finish the clap.
A pulse works its way down the bands while the lower coil stays wrapped around the shelf.
Broadside to the draft, its open wing gives the returning plug a second of drag.
The tallest stilt keeps the lashing paddle level with the nearest hanging joint.
Two bulbs dim before the crop swells, throwing a round shadow onto the opposite wall.
The centre pore lines up with the deepest floor crack while the outside pores lean away.
The spur catches beneath the shelf, arresting the slide at the exact end of the downswing.
The coil leaves a clear opening beneath the grazing comb as it reloads its bite.
The tablecloth holds the lower valve still for one count, offsetting the closing clap.
It sweeps one paddle between place settings while its rear elbows hold the other line.
Its jaw passes over the carved edge, then hangs below it for a count before release.
It opens the folds in the order of the four place settings, the last crease facing the visitor.
Its comb makes one short rake across the opening; the uncoiled body remains under the sill.
The hollow curd travels above the centre of the drain it used for its call.
""",
'radio': """
It pins the outer legs and turns the wheel toward the nearest seam before release.
The cable snags the backmost bulb, fixing the horn's bearing until the note has left.
The light end of the membrane flutters twice while the trailing wing stays flat.
All five marble tips gather around the throat, fan open at the pulse, then droop outward while the backward echo dies.
The spiral stays against the wall until the returning small ring is visible inside it.
The planted heel earths the grille for one beat; the retracted beads reappear as it lifts.
The shortest cord catches the cradle, stopping the horn directly across the corridor.
The lectern silences the short tine until the body lifts off the last knuckle.
The spur falls into a crack and the complete hip wheel stops before the needle drops.
Both tips decouple from the ledge together, making the approaching pair easy to spot.
The runners settle in their grooves and the live ear swivels above them as it listens.
The middle leaf passes between the suspended cords before the fan closes.
The grille follows the rack straight ahead. A snag sends its final pulse back along the rack.
The row of seats fixes its line as the planted knuckle swings the wheel into view.
The needle passes alongside the cylinder and hangs there for a count after contact.
It speaks on the unwind, when the upper coil and horn rotate in opposite directions.
The higher edge of the fan clears the cable trench first, telegraphing the falling side.
The conduit confines the hind bulbs; the grille rests at the aperture until its hiss ends.
Both bowed knees lock against the bracket and the longer tine follows the shorter across it.
The near three legs unweight together, tilting the shell opening toward the cutbank.
The tail gives a final downstroke just as the two middle tips cross.
The outer hip and inner tuning eye line up before the marked pulse leaves the hub.
The lowest cord touches the parapet and the flared horn stops above the far pier.
The stilt at the edge fixes the angle at which the compression needle drops.
The ear opens when the final ridge touches the base, almost a beat after the local echo.
The third knuckle scrape overtakes the grille hiss just before the beads retract.
The copper comb unweights the longest stem so the farthest bead shakes first.
The forward knee closes beneath the chair before the leaf fan sweeps over its seat.
The three lowest cords go slack as the crown points into the lacquer groove.
The grille fires across the gap in the sleeve and returns behind the hip wheel.
The holding wire hums between the tines before the fork leaves it to strike.
The red studio light is reflected in the centre bead only while the wheel is stationary.
Its echo comes from under the threshold screw before the exposed ear swivels to listen.
It pins the rear foot and calls up one landing, giving the flared horn a single clear bearing.
""",
'astral': """
Its middle stilt takes the load while the small moon rises toward the highest mark.
One spar holds the horizon and the caul extends in the plane of the opposite spar.
The yolks fall into step for one count while the tail still touches the launch rail.
The pale satellite lifts, the red body drops opposite it, then the red body sags below the rim for the returning shot.
The knee forks draw close underneath the open caul, bracing the descending plate.
The fork spreads around the basin rim before the near knuckle carries it toward the player.
The runners hold the lower yolk steady as the higher sac sweeps over the water.
Its longest cord hangs straight down the chart's transit line as the small moon crosses it.
The two middle elbows form a gate for the sac; the hind pair hold it there during recoil.
One loop remains in the outlet, stopping the terminal bead at the edge of the stair.
Its trailing spur catches in a dial notch at maximum eclipse before the central mass sheds.
The planted feet stay still until the lower of the two bodies settles below the rim.
Its cords draw the sac flat above the hook before its central plate descends.
The outermost ray drops toward the shadow of the left spar, fixing the return line.
It leans into the final knuckle plant. Only the free shoulder lets the vertebrae unwind.
The short runner catches against the sling before the curled train unfolds.
The horns appear on opposite sides of the sill; the leading bulb turns only after both hooks close.
Its forward knee bears the weight while the lower yolk swings back across its path.
The folded wings keep the final bead visible after the helix snaps across the landing.
The spur scores the chalk twice before the two bodies lock in conjunction.
It braces both front elbows on the gutter walls to drive the middle plate down into the channel.
The two long cords touch the water on opposite sides of the path of the low yolk.
The base loop steadies the white stone in the aperture while both fragments go wide.
The centre ray crosses the stair lamp; the shadow of the hollow comet precedes its arrival.
The broad tail quarters into the wind as the cupped sac jabs toward the parapet.
The front runner rises off the ramp edge before the two hooks meet above it.
The rear bulb erases the helix mark in the dust as the bright bead finishes its sweep.
The low mass slumps against the rim until the far knuckle lifts at release.
The spur hooks the shaft edge, leaving the navel staring straight down the bridge.
Its knee rests against masonry as the caul pushes past; the far foot marks the reach limit.
The longest cord hangs into the stairwell throughout the moon's descent, marking the plumb line.
A ripple reaches the summit before the front plate drops. The back loop never leaves the dais.
The low scout keeps the large body in shadow behind the sill until the satellite starts to climb.
Its call sounds on two rails. The second rail rings clear when the forks leap toward one another.
""",
}


SCALES = [
    (.94,.92,1.08), (1.12,.80,1.22), (.87,1.10,.99), (1.18,1.28,1.18),
    (.83,1.07,1.14), (1.08,.88,.92), (1.16,.94,1.06), (1.11,1.22,1.14),
]


def regular(data, n, row):
    name,gait,organ,beat=[v.strip() for v in row.split('|')]
    organ=int(organ)
    family=data['family']
    body=Anatomy()
    x,y,z=trunk(body,gait)
    dorsal(body,family,y-.14,.54,n//4)
    organ_start=len(body.parts)
    appendage(body,family,organ,x,y,z)
    floor=n//4
    # Deliberately move the organ relative to the spine down the descent.
    # A short neck of joined glands fills the moving junction.
    reach=(floor%4)*.042
    lean=(floor//2%2)*.08
    for part in body.parts[organ_start:]:
        part[1]+=lean;part[3]+=reach
    body.lobe(x+lean*.5,y-.018,z+reach*.4,.115,.14,.13+reach*.5,0)
    sx,sy,sz=SCALES[(n+(n//4)*2)%len(SCALES)]
    if n==32:sx,sy,sz=.71,.65,.82
    if n==33:sx,sy,sz=.90,1.42,.96
    flip=-1 if (n//4+n)%3==1 else 1
    parts=body.finish(sx,sy,sz,flip)
    anatomy,action=ORGANS[family][organ]
    species={
        'optic':'A chain of blind eye sockets runs along the rear seam.',
        'vat':'Colour breaks through the blisters along its fermenting back.',
        'radio':'A row of marrow antennae rises above the rear sound port.',
        'astral':'Pale vertebrae arch over the knot of a severed cord at the back.',
    }
    form=dict(name=name,shape=' '.join((GAITS[gait][0],anatomy,species[family])),
              move=GAITS[gait][1]+' '+beat,attack=action+' '+ACCENTS[family].strip().splitlines()[n],
              parts=parts,reference=REFERENCES[gait])
    return form,organ_start


def mirror(data):
    a=Anatomy()
    for s in (-1,1):
        a.beam(s*.13,.09,-.01,s*.15,.54,.08,0)
        a.beam(s*.15,.54,-.01,s*.11,.91,.095,0)
        a.lobe(s*.14,.072,.07,.092,.075,.16,3)
        a.beam(s*.22,1.34,.005,s*.31,1.04,.068,0)
        a.beam(s*.31,1.04,.005,s*.34,.84,.057,0)
        a.lobe(s*.34,.80,.025,.060,.094,.06,0)
    a.lobe(0,.92,0,.235,.19,.15,3)
    a.lobe(0,1.22,0,.25,.30,.15,0)
    a.lobe(0,1.48,0,.081,.099,.085,0)
    a.lobe(0,1.64,.01,.134,.185,.126,1)
    family=data['family']
    if family=='optic':
        a.hoop(.055,1.66,.124,.049,.048,.012,3)
        a.lobe(.06,1.665,.14,.025,.022,.013,2)
    elif family=='vat':
        for j in range(5):a.lobe((j-2)*.034,1.535,.09,.024,.016,.027,2)
    elif family=='radio':
        for j in range(4):a.plate((j-1.5)*.021,1.575,.127,.006,.029,.009,3)
        a.lobe(0,1.48,.085,.043,.045,.02,2)
    else:
        a.hoop(0,1.05,.13,.048,.038,.019,1)
        a.lobe(.01,1.05,.145,.025,.024,.012,2)
    return dict(name=data['double'],shape='An unequipped mirror mannequin shows the material study. At the mirror it takes the visitor’s proportions, hand preference and equipment. '+data['doubleSkin'],
        move='It retraces the visitor’s last step in reverse. At the sill the rear foot comes down one beat before its reflection.',
        attack='Its reflected guard lingers as the real shoulder drops. It repeats the last visible hand arc one beat late; guard that arc, then counter while the matching hand remains extended.',
        reference='Bloodborne, Hunter of Hunters. Reading a peer’s equipment and stance becomes a reflection with a displaced contact beat.',
        parts=a.finish(1,1,1,1))


def coffer(data, floor):
    # The same small bivalve flexor and hooked feet operate each local shell.
    a=Anatomy()
    family=data['family']
    prop=data['props'][floor]
    widths=(.30,.35,.27,.39,.39,.34,.30,.44)
    h=(.26,.19,.34,.24,.18,.33,.31,.16)[floor]
    w=widths[floor]
    depth=(.23,.23,.27,.24,.25,.22,.21,.23)[floor]
    round_case = (family,floor) in {
        ('vat',1),('vat',2),('vat',3),('vat',6),('vat',7),('radio',2),('radio',4),
        ('astral',2),('astral',5),('optic',2)}
    for side in (-1,1):
        a.beam(side*.16,.21,.035,side*(w+.07),.13,.052,0)
        a.lobe(side*(w+.07),.072,.09,.075,.075,.15,1)
        a.lobe(side*.20,.09,-.18,.065,.09,.10,1)
    a.lobe(0,.24,.02,w*.82,.16,depth*.9,0)
    shell_y=.22+h
    if round_case:
        a.lobe(0,shell_y,-.02,w,h,depth,3)
        for side in (-1,1):a.lobe(side*w*.91,shell_y,.01,.041,h*.92,.077,1)
        a.lobe(0,shell_y+h*.85,-.045,w*.99,.074,depth*.97,1)
    else:
        a.plate(0,shell_y,-.025,w,h,depth,3)
        for side in (-1,1):
            a.plate(side*w*.83,shell_y,.005,.024,h+.014,depth+.025,1)
        a.plate(0,shell_y+h+.024,-.042,w+.02,.045,depth,1)
    # Visible emergence pose: mouth on the front plane of the disguised vessel.
    jaw_y=shell_y+h*.33
    a.hoop(0,jaw_y,depth,.16,.087,.036,0,-6)
    for i in range(5):
        a.point(-.11+i*.055,jaw_y+.057,depth+.032,.022,.035,.021,1,180)
    a.lobe(.035,jaw_y-.04,depth+.035,.083,.045,.063,2)
    ornaments=[
        ('a folded bail','The bail trembles and twists',0),
        ('a pair of hand-sized lifting ears','The left lifting ear crumples, then the right',1),
        ('a graduated dial','The dial rotates backward across a full division',2),
        ('a heavy transverse strap','The strap tightens from one edge to the other',3),
        ('two slotted finger pulls','One pull shuts over its slot as the other opens',4),
        ('a stepped vent','The vent coughs three short puffs of incense',5),
        ('a constellation of raised studs','The outer studs sink into the casing',6),
        ('a long shallow nameplate','The nameplate bends until its ends point inward',7),
    ]
    desc,tell,detail=ornaments[floor]
    top=shell_y+h+.095
    if detail==0:a.hoop(0,top+.035,-.03,.12,.10,.032,1)
    if detail==1:
        for s in (-1,1):a.hoop(s*(w+.02),shell_y+.08,-.02,.08,.105,.04,1,s*25)
    if detail==2:
        a.hoop(0,top,.025,.098,.096,.033,1);a.beam(0,top,.062,.047,top+.05,.012,2)
    if detail==3:
        a.plate(0,top-.036,0,w,.034,.052,0)
        a.plate(-.07,top-.004,0,.065,.027,.059,2)
    if detail==4:
        for s in (-1,1):a.hoop(.20*s,shell_y-.025,depth,.078,.043,.025,1)
    if detail==5:
        for j in range(3):a.plate(.04*j,top+j*.035,-.04,.11-j*.017,.024,.084-j*.011,1)
    if detail==6:
        for j in range(5):a.lobe((j-2)*.074,top-.036,-.02+j%2*.08,.042,.049,.045,2)
    if detail==7:a.plate(0,shell_y-.048,depth+.018,w*.65,.042,.018,1,-3)
    dorsal(a,family,shell_y,w*1.35,floor)
    return dict(name=data['mimic']+' — '+prop,shape='At rest it passes as a '+prop.lower()+' with '+desc+'. In the emerged study its hooked feet support the vessel and a toothed flexor shows at the front seam.',
                move='It stays sealed at the '+data['floors'][floor]+'. When exposed, the rear feet catch the lip of its resting place and the two front hooks draw the shell away.',
                attack=tell+'. The front seam yawns before the shell pitches forward to bite. Step aside and strike the flexor while its hooks prise the jaw loose.',
                reference='Dungeon Master, Rockpile. A low lump of familiar material waits before extending living appendages; the portable vessel betrays itself along its breathing seam.',
                parts=a.finish(1,1,1,1))


def storyboard(family, neutral, socket):
    """Pose the three support phases and organ action of the first landmark of each set."""
    names={
        'optic':(('Brace the two rear stilts','Lift the forward knee','Plant before the lens turns'),
                 ('Raise the high sight','Fold the fork to release','Let the lower sight rebound')),
        'vat':(('Unweight the near runner-leg','Draw its knee inside','Set the toe and open the other knee'),
               ('Compress the four bands','Cast the heavy drop forward','Hang slack on the last band')),
        'radio':(('Carry weight on the outer pair','Swing one stilt past the hip','Set it below the aerials'),
                 ('Gather the aerial tips','Splay them on the carrier pulse','Let the stems droop outward')),
        'astral':(('Grip the trailing loop','Draw in the middle coil','Extend the upper loop forward'),
                  ('Lift the small orbiting body','Oppose the two bodies','Drop the larger body through the rim')),
    }
    gait_names, attack_names=names[family]
    result=dict(form=3,gait=[],attack=[])
    for phase in range(3):
        stance=[p.copy() for p in neutral]
        motion=[p.copy() for p in neutral]
        if family in ('optic','radio'):
            # Each stilt consists of shin+thigh. Reconstruct the swing limb about its hip.
            for j in range(6):
                leg=j//2
                swing=(leg==1)
                stride=(-.09,.07,.19)[phase] if swing else (.05,.005,-.05)[phase]
                stance[j][3]+=stride*(.9 if j%2==0 else .44)
                if swing and phase==1:
                    stance[j][2]+=.10 if j%2==0 else .045
                    stance[j][8]+=18 if j%2==0 else -12
        elif family=='vat':
            for j in range(3):
                stance[j][1]+=(0,.10,.18)[phase]
                stance[j][2]+=(0,.072,0)[phase]
                stance[j][3]+=(-.06,.02,.10)[phase]
            stance[0][8]+=(0,-18,8)[phase]
            stance[1][8]+=(0,12,-7)[phase]
            stance[3][8]+=(6,0,-8)[phase]
        else:
            for j in range(13):
                t=j/12
                shift=(.15*sin(t*pi),-.12*sin(t*pi),.11*t)[phase]
                stance[j][3]+=shift
                stance[j][1]+=(.07*t,-.12*sin(t*pi),.06*t)[phase]
                stance[j][2]+=max(0,sin(t*pi))*(0,.09,.02)[phase]
        organ=motion[socket:-1]
        if family=='optic':
            for j,p in enumerate(organ):
                side=-1 if j<3 else 1
                p[1]+=side*(.04,-.085,.06)[phase]
                p[2]+=side*(.055,0,-.045)[phase]
                if j%3==0:p[8]+=side*(12,-19,8)[phase]
        elif family=='vat':
            for j,p in enumerate(organ):
                p[2]+=(.075,-.12,.015)[phase]*(1 if j<5 else 1.6)
                p[3]+=(-.065,.205,.055)[phase]*(.35 if j==0 else 1)
                p[5]*=(.78,1.22,1.04)[phase]
                p[8]+=(12,-17,5)[phase]
        elif family=='radio':
            for j,p in enumerate(organ[1:]):
                s=(j//2-2)/2
                p[1]+=s*(-.09,.135,.075)[phase]
                p[2]+=(.065,-.015,-.09)[phase]*abs(s)
                if j%2==0:p[8]+=s*(15,-20,-12)[phase]
        else:
            # Rim, large body, satellite. Both bodies are supported by the rim's membrane.
            organ[0][8]+=(5,-9,-3)[phase]
            organ[1][2]+=(.04,0,-.16)[phase]
            organ[1][3]+=(-.01,.035,.075)[phase]
            organ[2][1]+=(.065,-.03,.13)[phase]
            organ[2][2]+=(.09,.045,-.06)[phase]
        for group,caption,parts in [('gait',gait_names[phase],stance),('attack',attack_names[phase],motion)]:
            for p in parts:
                for j in (1,2,3,4,5,6,8):p[j]=round(p[j],4)
            result[group].append(dict(label=caption,parts=parts))
    return result


def generate(data):
    rows=data['rows'].strip().splitlines()
    assert len(rows)==34
    forms=[]
    motion_study=None
    for i,row in enumerate(rows):
        form,organ_start=regular(data,i,row)
        forms.append(form)
        if i==3:motion_study=storyboard(data['family'],form['parts'],organ_start)
    forms.append(mirror(data))
    forms.extend(coffer(data,i) for i in range(8))
    assert len(forms)==43 and len({f['name'] for f in forms})==43
    for f in forms:
        for kind,x,y,z,rx,ry,rz,mat,tilt in f['parts']:
            assert kind in ('egg','ring','box','cone') and min(rx,ry,rz)>0 and mat in range(4)
    return {k:data[k] for k in ('title','thesis','palette','floors','mimic')} | dict(forms=forms,motion_study=motion_study)


if __name__=='__main__':
    for record in SETS:
        path=Path(__file__).with_name(record['number']+'_'+record['slug']+'.json')
        path.write_text(json.dumps(generate(record),ensure_ascii=False,separators=(',',':'))+'\n',encoding='utf-8')
