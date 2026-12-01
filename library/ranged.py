"""First-person reliquary armory. Art coordinates are X right, Y forward, Z up."""
import json
from math import cos, pi, sin
from pathlib import Path
from .equipment_selection import RIFLES as PLAYABLE_RIFLES
from .rifle_furniture import SECTIONS as FORE_ENDS, carved_fore_end


PROFILES = json.loads(Path(__file__).with_name("ranged_profiles.json").read_text())


def side_panel(b, points, width, material, x=0):
    """Extrude a side elevation. Rotate the kit's UV-mapped plate onto YZ."""
    start = len(b.kit.verts)
    b.plate(points, material, -width / 2, width)
    b.kit.verts[start:] = [(x-depth, station, height)
                           for station, depth, height in b.kit.verts[start:]]


def chain(b, path, radii, material):
    for a, end, first, last in zip(path, path[1:], radii, radii[1:]):
        b.rod(a, end, first, material, last, 6)


def sleeve(b, start, end, back, front, material, z=.088):
    b.rod((0,start,z),(0,end,z),back,material,front,8)


def crystal(b, x,y,z, rx,ry,rz, material):
    b.kit.ell((x,y,z),(rx,ry,rz),material,sides=7,rings=3)


# Handle rake, palm heel length, body thickness, foundation, appliqué.
PISTOLS = {
    "eclipse_monocle": (.041,.105,.036,"iron","brass"),
    "trinity_flame": (.027,.131,.04,"brass","wax"),
    "vesper_bellows": (.054,.103,.061,"wood","hide"),
    "tide_conch": (.03,.115,.062,"bone","ceramic"),
    "baroness_glass": (.068,.132,.025,"steel","glass"),
    "sigil_fingers": (.02,.097,.052,"bone","blood"),
    "rite_chalice": (.047,.124,.037,"brass","velvet"),
    "borrowed_minute": (.059,.105,.042,"wood","brass"),
    "pilgrims_compass": (.053,.093,.032,"wood","iron"),
    "condemned_visage": (.029,.127,.057,"iron","ceramic"),
}


# Each moving assembly belongs to an original reliquary working. The fixed
# grip, stock, capture opening and return sight remain in controller space.
PISTOL_WORKS = {
    "eclipse_monocle": ("EclipseLens",(-.05,.071,.099),(0,0,0),(0,-.019,.006)),
    "trinity_flame": ("TaperCluster",(0,.062,.078),(0,5,0),(0,-.012,0)),
    "vesper_bellows": ("BellowsFolds",(0,.085,.085),(0,0,0),(0,-.024,0)),
    "tide_conch": ("ShellWhorl",(0,.05,.088),(0,13,0),(0,-.01,0)),
    "baroness_glass": ("GlassReed",(0,.06,.088),(0,0,0),(0,-.021,0)),
    "sigil_fingers": ("SigilFingers",(0,.057,.083),(5,0,0),(0,0,0)),
    "rite_chalice": ("ChaliceCup",(0,.065,.088),(0,0,0),(0,-.025,0)),
    "borrowed_minute": ("ClockHands",(0,.054,.078),(36,0,0),(0,0,0)),
    "pilgrims_compass": ("CompassFork",(0,.065,.082),(0,12,0),(0,-.012,0)),
    "condemned_visage": ("PorcelainMask",(0,.093,.105),(0,0,7),(0,-.014,0)),
}


def death_mask_cameos(b):
    """Paired chipped porcelain portraits in dark settings beneath the top strap."""
    contour=[(.062,.096),(.067,.104),(.084,.109),(.112,.109),(.128,.103),
             (.133,.095),(.126,.087),(.124,.076),(.111,.064),(.098,.057),
             (.086,.062),(.081,.074),(.068,.084)]
    for sign in (-1,1):
        side_panel(b,contour,.009,'brass',sign*.0285)
        side_panel(b,[(.099+(y-.099)*.90,.084+(z-.084)*.89) for y,z in contour],
                   .005,'ceramic',sign*.034)
        x=sign*.037
        # Sunk-looking almond sockets beneath angular brows, split nose and scored teeth.
        for y in (.079,.112):
            side_panel(b,[(y-.007,.091),(y,.094),(y+.008,.090),(y+.002,.085),
                          (y-.005,.086)],.002,'iron',x)
            chain(b,[(x,y-.008,.094),(x,y,.097),(x,y+.008,.094)],
                  [.0013,.0021,.0011],'bone')
        side_panel(b,[(.095,.090),(.098,.093),(.103,.078),(.094,.077)],
                   .004,'bone',x)
        for y in (.092,.097,.102,.107):
            side_panel(b,[(y-.0016,.072),(y+.0013,.072),(y+.0009,.066),
                          (y-.0013,.067)],.002,'bone',x)
        chain(b,[(x,.123,.100),(x,.119,.097),(x,.122,.095),(x,.119,.092)],
              [.0008,.0007,.0008,.0004],'iron')


# Per-pistol sculpted cylinder specs: (capacity, outer_radius, chamber_radius, drum_mat, trim_mat).
# Non-playable legacy pistols fall back to a 6-chamber service drum.
PISTOL_CYLINDERS = {
    "condemned_visage": (4, .0255, .0145, "iron", "brass"),
    "pilgrims_compass": (5, .0235, .0140, "iron", "brass"),
    "baroness_glass": (6, .0255, .0160, "glass", "steel"),
    "sigil_fingers": (8, .0280, .0185, "iron", "blood"),
    "borrowed_minute": (10, .0305, .0210, "brass", "iron"),
    "vesper_bellows": (12, .0320, .0225, "brass", "iron"),
}


def build_pistol_cylinder(b, key, base, accent):
    """Sculpt a faceted, chamber-count-legible cylinder with rear ratchet and crane arm."""
    cap, r_outer, r_ch, drum_mat, trim_mat = PISTOL_CYLINDERS.get(
        key, (6, .0265, .0170, "iron", base)
    )
    y0, y1 = -.002, .034  # 36 mm cylinder length; rear face at Y = -0.002 m (glTF Z = +0.002 m)
    b.kit.part("Cylinder", (0, .015, .088), "Grip")

    # Under-frame crane/yoke hub & thin yoke arm (swings cleanly with the cylinder).
    crane_z = .088 - r_outer - .0015
    b.rod((0, .004, crane_z), (0, .028, crane_z), .0045, trim_mat, sides=6)
    b.rod((0, .016, crane_z), (0, .016, .088), .004, trim_mat, sides=5)

    if cap == 1:
        # Condemned Visage: heavy octagonal single-breech cannon drum with central bore.
        b.rod((0, y0, .088), (0, y1, .088), r_outer, drum_mat, sides=8)
        for st in (y0 + .002, y1 - .005):
            b.rod((0, st, .088), (0, st + .003, .088), r_outer + .001, trim_mat, sides=8)
        # Central recessed dark bore collar on rear & front faces.
        b.rod((0, y0 - .0008, .088), (0, y0 + .002, .088), .0105, "iron", sides=8)
        b.rod((0, y0 - .0012, .088), (0, y0 + .0005, .088), .0075, trim_mat, sides=8)
    else:
        # Multi-chamber fluted drum: central core + N exterior chamber lobes forming crisp flutes.
        r_core = max(.0085, r_ch - .0032)
        b.rod((0, y0, .088), (0, y1, .088), r_core, drum_mat, sides=max(8, cap))
        # Central rear ratchet star hub.
        b.rod((0, y0 - .0012, .088), (0, y0 + .0015, .088), min(.008, r_core * .85), trim_mat, sides=max(6, cap))
        # Exterior chamber lobes & recessed rear bore rings on exact r_ch pitch circle.
        lobe_r = min(.0092, max(.0058, r_outer - r_ch))
        bore_r = lobe_r * .62
        lobe_sides = 5 if cap >= 8 else 6
        for i in range(cap):
            ang = 2 * pi * i / cap
            cx = r_ch * sin(ang)
            cz = .088 + r_ch * cos(ang)
            b.rod((cx, y0, cz), (cx, y1, cz), lobe_r, drum_mat, sides=lobe_sides)
            b.rod((cx, y0 - .0006, cz), (cx, y0 + .0016, cz), bore_r, trim_mat, sides=lobe_sides)
        # Front & rear chamfered retention bands that preserve the fluted silhouette.
        band_r = r_ch + lobe_r * .78
        for st in (y0 + .002, y1 - .005):
            b.rod((0, st, .088), (0, st + .003, .088), band_r, trim_mat, sides=max(8, cap))
    b.fixed()


def pistol(b, key, length):
    rake, heel, width, base, accent = PISTOLS[key]
    cap, r_outer, r_ch, _, _ = PISTOL_CYLINDERS.get(key, (6, .0265, .0170, "iron", base))
    bore_z = .088 + r_ch
    top_z = max(.119, .088 + r_outer + .0038)
    bot_z = min(.056, .088 - r_outer - .0035)
    # Recessed viewing window width on wide frames; flared bolster on slim frames.
    win_w = min(width, max(.038, r_outer * 1.50)) if key in ("condemned_visage", "vesper_bellows") else width
    bolster_w = max(width, .038) if key in ("baroness_glass", "pilgrims_compass") else width

    b.wrap((0,-rake,-heel),(0,0,0),.021,"leather",base)
    b.rod((0,0,0),(0,-.016,.045),.019,base,.025)
    crystal(b,0,-rake,-heel,.032,.036,.018,accent)
    # Paired cameo rivets are visible on the butt from either hand.
    for hand in (-1,1):
        crystal(b,hand*.028,-rake,-heel,.005,.012,.010,base)
    # Leave a generous side-to-side window (Y = -0.011..0.039) for the sculpted cylinder.
    # Rear shield sits 8 mm behind cylinder rear face (Y = -0.002) so breech_open never clips.
    side_panel(b,[(-.055,.073),(-.039,top_z-.004),(-.011,top_z),
                  (-.011,bot_z),(-.025,.036)],bolster_w,base)
    side_panel(b,[(.039,bot_z),(.039,top_z),(.085,max(.114,bore_z+.014)),
                  (length*.78,bore_z+.008),(length*.79,max(.064,bot_z+.008))],bolster_w,base)
    # Top strap clears cylinder outer radius by >= 3.8 mm.
    side_panel(b,[(-.011,top_z),(.039,top_z),(.039,top_z+.008),(-.011,top_z+.008)],
               min(win_w*.78, r_outer*1.35),base)
    # Lower frame rail scalloped on the left (shifted +4 mm X, narrow) for clean swing-out clearance.
    side_panel(b,[(-.025,bot_z-.019),(.055,bot_z-.010),(.039,bot_z),(-.011,bot_z)],
               min(win_w*.66, .026),base,x=.004)
    # Rear shield breech plate at Y = -0.015..-0.010 m (8 mm clearance to cylinder Y = -0.002).
    b.rod((0,-.015,.088),(0,-.010,.088),r_outer+.001,base,sides=12)
    # Stepped forcing cone aligning the top chamber (bore_z) directly into the barrel.
    b.rod((0,.036,bore_z),(0,.043,bore_z),min(.0145, r_outer*.55),base,sides=8)

    # Per-pistol receiver framing accents (bone knuckle cradle, Roman dial cheeks, recessed windows).
    if key == "sigil_fingers":
        for dy in (.002, .018, .032):
            chain(b, [(.018, dy, bot_z), (r_outer + .005, dy, .076), (r_outer + .004, dy, .098)],
                  [.004, .0035, .0025], "bone")
    elif key == "borrowed_minute":
        # Roman-dial cheek bezels flank the rear/front bridges (outside cylinder swing clearance).
        for sign in (-1, 1):
            side_panel(b, [(-.014, bot_z), (-.008, bot_z + .004), (-.008, top_z - .004), (-.014, top_z)],
                       .006, accent, x=sign * (r_outer + .003))
            side_panel(b, [(.038, bot_z + .004), (.046, bot_z), (.046, top_z), (.038, top_z - .004)],
                       .006, accent, x=sign * (r_outer + .003))

    build_pistol_cylinder(b, key, base, accent)
    name,pivot,turn,travel=PISTOL_WORKS[key]
    if key!="vesper_bellows":
        b.moving(name,pivot,turn,travel)
    if key == "eclipse_monocle":
        # The side monocle sits off-axis like an eclipsed second moon.
        b.ring(-.05,.099,.051,.008,"brass",.071)
        crystal(b,-.05,.066,.099,.033,.011,.033,"glass")
        b.fixed()
        sleeve(b,.108,length,.028,.016,"steel",z=bore_z)
    elif key == "trinity_flame":
        for x,reach in [(-.034,.72),(0,.99),(.034,.81)]:
            chain(b,[(x*.3,.062,.078),(x,.13,.094),(x,length*reach,.097)],
                  [.025,.019,.012], "wax")
            crystal(b,x,length*reach,.098,.014,.031,.019,"blood")
    elif key == "vesper_bellows":
        for i in range(5):
            station=.072+i*.022
            b.moving("Pleat"+str(i),(0,station,.085),travel=(0,-.006*(i+1),0))
            side_panel(b,[(station,.055),(station+.006,.122),(station+.015,.118),
                          (station+.018,.06)],width*(1.7-.12*i),accent)
        b.moving("BellowsLip",(0,length*.78,bore_z),travel=(0,-.036,0))
        sleeve(b,length*.78,length,.029,.024,"brass",z=bore_z)
    elif key == "tide_conch":
        for i in range(4):
            crystal(b,-.009*i,.098+i*.030,.088,.064-.009*i,
                    .061-.007*i,.069-.009*i,accent if i%2 else "bone")
        sleeve(b,.141,length,.016,.049,"bone",z=bore_z)
    elif key == "baroness_glass":
        sleeve(b,.063,length,.018,.011,"glass",z=bore_z)
        for x in (-.023,.023):
            chain(b,[(x,.065,.075),(x*.7,.145,.082),(x*.3,length,bore_z+.002)],
                  [.011,.007,.003], "brass")
        b.fixed()
        chain(b,[(0,-.034,-.08),(0,.07,-.029),(0,.079,.053)],
              [.012,.009,.007], "steel")
    elif key == "sigil_fingers":
        for i in range(4):
            x=(i-1.5)*.023
            chain(b,[(x*.5,.057,.083),(x,.135,.113),(x,length-.017*abs(i-1),.098)],
                  [.021,.017,.005],"bone")
            crystal(b,x,.143,.112,.011,.016,.013,accent)
        b.fixed()
        sleeve(b,.044,length*.94,.014,.011,"iron",z=bore_z)
    elif key == "rite_chalice":
        sleeve(b,.065,.128,.025,.024,"brass",z=bore_z)
        sleeve(b,.128,length,.023,.074,"brass",z=bore_z)
        crystal(b,0,.158,.044,.042,.033,.036,accent)
    elif key == "borrowed_minute":
        b.fixed()
        # Shift clock drum forward +8 mm (Y = 0.112 m, R = 0.054 m) to clear the 8-chamber drum cleanly.
        b.rod((-.036,.112,.078),(.036,.112,.078),.054,"brass",sides=12)
        for x in (-.039,.039):
            crystal(b,x,.112,.078,.008,.047,.047,"ceramic")
            b.moving(name,pivot,turn,travel)
            b.rod((x*1.12,.112,.078),(x*1.12,.134,.098),.005,"iron",sides=4)
            b.fixed()
        sleeve(b,.122,length,.028,.019,"iron",z=bore_z)
    elif key == "pilgrims_compass":
        for side in (-1,1):
            x=side*.042
            chain(b,[(0,.065,.082),(x,.147,.094),(x*.28,length,bore_z)],
                  [.022,.014,.007], "brass")
        crystal(b,0,.095,.103,.034,.042,.014,"glass")
        b.fixed()
        sleeve(b,.044,length*.96,.013,.010,"iron",z=bore_z)
    else:  # Condemned Visage, porcelain death mask seen in profile.
        death_mask_cameos(b)
        b.fixed()
        sleeve(b,.13,length,.028,.025,"iron",z=bore_z)


# Shoulder-to-palm extent and cheek height define the butt profile.
RIFLES = {
    "dolmen_oracle": (.32,.096,"stone","wood"),
    "abbey_positive": (.34,.064,"brass","wood"),
    "chimes_of_ice": (.27,.083,"glass","bone"),
    "comet_brood": (.29,.092,"blood","hide"),
    "witness_spindle": (.39,.085,"steel","wood"),
    "triune_obelisk": (.345,.095,"stone","iron"),
    "rook_of_frost": (.22,.076,"ceramic","wood"),
    "ossicle_hive": (.302,.07,"bone","hide"),
    "fog_horn": (.315,.102,"brass","wood"),
}


RIFLE_WORKS = {
    "dolmen_oracle": ("OracleTablets",(0,.18,.088),(0,0,0),(0,-.034,0)),
    "abbey_positive": ("OrganRank",(0,.15,.082),(0,0,0),(0,-.045,0)),
    "chimes_of_ice": ("CrystalChimes",(0,.22,.09),(0,14,0),(0,-.018,0)),
    "comet_brood": ("CometPods",(0,.135,.09),(0,13,0),(0,-.021,0)),
    "witness_spindle": ("WitnessCage",(0,.127,.09),(0,22,0),(0,-.019,0)),
    "triune_obelisk": ("StoneSlides",(0,.12,.086),(0,0,0),(0,-.028,0)),
    "rook_of_frost": ("RookTurret",(0,.14,.088),(0,8,0),(0,-.015,0)),
    "ossicle_hive": ("OssicleRibs",(0,.12,.09),(0,-14,0),(0,-.021,0)),
    "fog_horn": ("Resonator",(0,.099,.088),(0,0,0),(0,-.043,0)),
}


def vesper_lever_fittings(b, key, accent):
    """Grip-local fantasy furniture for the animated hand and luminous rune strip."""
    # A recessed, open-sided reliquary shrine. The game presents a glowing
    # token against the dark inlay and spells out the remaining shots above it.
    for sign in (-1,1):
        x=sign*.047
        side_panel(b,[(.059,.031),(.161,.031),(.153,.038),(.067,.038)],.012,"brass",x)
        side_panel(b,[(.068,.074),(.155,.074),(.161,.081),(.060,.081)],.012,"brass",x)
        for y0,y1 in ((.057,.069),(.153,.166)):
            side_panel(b,[(y0,.033),(y1,.033),(y1,.08),(y0,.08)],.014,"iron",x)
        side_panel(b,[(.050,.08),(.171,.08),(.162,.103),(.060,.103)],.008,"iron",x)
        side_panel(b,[(.065,.039),(.153,.039),(.153,.073),(.065,.073)],.005,"velvet",x*.54)
        for y in (.057,.163):
            crystal(b,x*1.13,y,.090,.004,.006,.006,accent)
    # The knell loop carries the hand through the rearm pose. Its pivot and
    # travel are for the virtual grip and have no internal mechanism behind it.
    b.moving("Lever",(0,.054,.03),turn=(55,0,0))
    path=[(0,.054,.03),(0,.092,-.021),(0,.074,-.090),
          (0,.020,-.115),(0,-.039,-.097),(0,-.043,-.073)]
    chain(b,path,[.013,.012,.012,.014,.013,.009],"brass")
    b.fixed()


def rifle(b,key,length,support):
    butt,cheek,accent,base=RIFLES[key]
    b.wrap((0,-.041,-.097),(0,0,0),.022,"leather",base)
    b.rod((0,0,0),(0,.023,.068),.020,base,.026)
    open_stock=key in ("witness_spindle","chimes_of_ice","ossicle_hive")
    if open_stock:
        for z in (-.039,cheek):
            chain(b,[(0,-butt,z),(0,-butt*.65,z*.94),(0,.012,.068)],
                  [.024,.018,.025],base)
        b.rod((0,-butt,-.047),(0,-butt,cheek),.027,"hide")
    else:
        side_panel(b,[(-butt,-.051),(-butt-.016,cheek*.67),(-butt*.8,cheek),
                      (-butt*.39,cheek*.92),(.056,.095),(.087,.055),
                      (-butt*.29,.039),(-butt*.69,-.018)],.055,base)
    sleeve(b,-.02,length,.031,.021,"iron")
    b.wrap((0,support-.066,.045),(0,support+.073,.045),.026,"leather",base)
    for hand in (-1,1):
        # Lacquered cheek pins follow the stock surface on both open and solid butts.
        for t in (.81,.91):
            crystal(b,hand*(.019 if open_stock else .027),-butt*t,cheek*(.97 if open_stock else .72),
                    .006,.008,.008,accent)
    if key in PLAYABLE_RIFLES:
        vesper_lever_fittings(b,key,accent)
    name,pivot,turn,travel=RIFLE_WORKS[key]
    if key in FORE_ENDS:
        # The woodwork and gems stay seated while a narrow muzzle ferrule
        # responds to the old decorative channel's animated impulse.
        b.fixed()
        carved_fore_end(b,key,length)
        b.moving(name,(0,length*.93,.088),travel=(0,-.009,0))
        sleeve(b,length*.91,length*.96,.026,.024,"steel" if key=="chimes_of_ice" else "brass")
        return
    if key!="fog_horn":
        b.moving(name,pivot,turn,travel)
    if key == "abbey_positive":
        for i in range(5):
            x=(i-2)*.024
            b.rod((x,.15,.082),(x,length-.083*abs(i-2),.094),
                  .018,accent,.015)
    elif key == "witness_spindle":
        for sign in (-1,1):
            chain(b,[(sign*.026,.127,.094),(sign*.052,length*.49,.076),
                     (sign*.013,length*.91,.088)],[.012,.011,.005],"brass")
        sleeve(b,length*.82,length,.023,.013,accent)
    elif key == "rook_of_frost":
        sleeve(b,.143,length,.059,.047,accent)
        for x in (-.035,.035):
            for y in (.18,.27,.36,.45):
                b.kit.box((x,y,.128),(.025,.048,.039),accent)
    elif key == "ossicle_hive":
        for i in range(6):
            station=.118+.072*i
            for side in (-1,1):
                chain(b,[(0,station,.109),(side*.052,station+.024,.084),
                         (side*.018,station+.052,.052)],
                      [.014,.012,.006],accent)
        sleeve(b,length*.74,length,.047,.031,"bone")
    else:
        sleeve(b,.099,length*.51,.03,.024,accent)
        b.moving("HornSlide",(0,length*.51,.088),travel=(0,-.026,0))
        sleeve(b,length*.51,length*.8,.025,.05,accent)
        b.moving("HornBell",(0,length*.8,.088),travel=(0,-.056,0))
        sleeve(b,length*.8,length,.05,.088,accent)


# Individual limb stations (lateral span, fore/aft sweep, lift, chord).
# A moth's veined fan, a diadem's upturned peaks and a pilgrim's low scallop
# produce different contours even when the atlas is replaced with flat grey.
BOWS = {
    "votive_moth": ("bone","wax",[(.04,0,0,.057),(.13,.031,.023,.116),(.226,-.024,.035,.129),(.289,-.14,.017,.012)]),
    "rag_herald": ("wood","cloth",[(.034,0,0,.057),(.17,.008,.007,.049),(.298,-.063,.056,.085),(.365,-.104,.095,.013)]),
    "star_almanac": ("brass","parchment",[(.036,0,0,.037),(.132,-.054,.017,.076),(.222,-.106,.035,.055),(.272,-.184,.008,.01)]),
    "writ_of_storms": ("steel","glass",[(.027,0,0,.043),(.136,.061,.019,.061),(.225,-.035,-.008,.034),(.321,-.011,.026,.052),(.39,-.103,.036,.009)]),
    "choir_diadem": ("brass","blood",[(.026,0,0,.043),(.09,-.022,.064,.062),(.15,-.072,.023,.043),(.235,-.13,.109,.012)]),
    "hypnotists_plumb": ("iron","brass",[(.029,0,0,.04),(.103,.012,-.018,.048),(.219,-.058,-.061,.036),(.303,-.139,-.089,.013)]),
    "pilgrims_shell": ("bone","ceramic",[(.03,0,0,.069),(.12,-.024,.019,.155),(.19,-.085,.033,.134),(.228,-.155,.006,.025)]),
    "heart_of_rain": ("wood","glass",[(.034,0,0,.039),(.12,.05,.021,.043),(.213,.045,.042,.028),(.331,-.07,.026,.015),(.402,-.165,.013,.006)]),
    "shrouded_wheel": ("iron","cloth",[(.03,0,0,.052),(.094,-.011,.015,.06),(.18,-.076,.022,.052),(.262,-.101,.001,.033)]),
    "signal_vesper": ("steel","velvet",[(.032,0,0,.054),(.115,-.032,.003,.086),(.211,.016,.041,.091),(.359,-.077,.066,.013)]),
}


def bow(b,key,length,support):
    frame,accent,stations=BOWS[key]
    base=length*.81
    side_panel(b,[(-.155,.004),(-.16,.072),(-.082,.093),(length*.8,.108),
                  (length,.084),(length*.72,.055),(.059,.055),(-.04,.036)],.048,frame)
    b.wrap((0,-.031,-.10),(0,0,0),.020,"leather",frame)
    b.rod((0,0,0),(0,.018,.07),.018,frame,.025)
    b.wrap((0,support-.052,.045),(0,support+.052,.045),.024,"hide",frame)
    b.moving('StringNotch',(0,.027,.085),travel=(0,min(.10,length*.20),0))
    for sign in (-1,1):
        wing='Wing.L' if sign<0 else 'Wing.R'
        b.moving(wing,(sign*stations[0][0],base,.084),turn=(0,0,sign*7))
        # Closed, tapered section loft along each swept limb; rectangular
        # sections give each limb a broad face for the atlas grain.
        verts=[]
        for x,y,z,chord in stations:
            for edge,dz in [(-.5,-.009),(.5,-.009),(.5,.009),(-.5,.009)]:
                verts.append((sign*x,base+y+chord*edge,.084+z+dz))
        faces=[(3,2,1,0)]
        for i in range(len(stations)-1):
            j=4*i
            for v in range(4):
                w=(v+1)%4
                faces.append((j+v,j+w,j+w+4,j+v+4))
        j=len(verts)-4
        faces.append((j,j+1,j+2,j+3))
        if sign<0:
            faces=[face[::-1] for face in faces]
        b.kit.add(verts,faces,frame)
        # A chased leaf on the root of each moving wing follows its taper.
        x1,y1,z1,c1=stations[0]
        x2,y2,z2,c2=stations[1]
        leaf=[(sign*x1,base+y1,.094+z1),
              (sign*(x1+x2)*.5,base+(y1+y2)*.5+c1*.17,.095+(z1+z2)*.5),
              (sign*x2,base+y2,.094+z2),
              (sign*(x1+x2)*.5,base+(y1+y2)*.5-c2*.13,.095+(z1+z2)*.5),
              (sign*(x1+x2)*.5,base+(y1+y2)*.5,.100+(z1+z2)*.5)]
        petals=[(i,(i+1)%4,4) for i in range(4)]
        b.kit.add(leaf,petals if sign<0 else [p[::-1] for p in petals],accent)
        b.rod((0,base,.083),(sign*stations[0][0],base,.084),.032,frame)
        x,y,z,chord=stations[-1]
        tip=(sign*x,base+y,.084+z)
        b.rod(tip,(0,.027,.085),.003,"wax",sides=4)
        # A string is a two-ring strip. Its outer ring follows the wing;
        # its four inner vertices follow the single rest point at the spine.
        b.kit.weights[-4:]=['StringNotch']*4
        if key in ("votive_moth","pilgrims_shell","star_almanac"):
            for sx,sy,sz,sc in stations[1:-1]:
                b.rod((sign*.047,base,.099),(sign*sx,base+sy-sc*.43,.099+sz),
                      .008,accent,.004,5)
        elif key in ("rag_herald","signal_vesper"):
            sx,sy,sz,sc=stations[-2]
            x=sign*sx
            b.plate([(x-sign*.042,.087+sz),(x+sign*.043,.087+sz),
                     (x+sign*.024,-.006+sz),(x-sign*.005,.003+sz),
                     (x-sign*.035,-.029+sz)],accent,base+sy,.011)
        elif key=="shrouded_wheel":
            b.ring(tip[0],tip[2],.055,.015,"cloth",tip[1])
            b.rail([(tip[0]-.046,tip[2]),(tip[0]+.046,tip[2])],.008,"bone",tip[1])
        elif key=="hypnotists_plumb":
            b.rod(tip,(tip[0],tip[1],tip[2]-.045),.005,"iron")
            crystal(b,tip[0],tip[1],tip[2]-.057,.018,.018,.03,accent)
        elif key=="choir_diadem":
            for sx,sy,sz,sc in stations[1:]:
                crystal(b,sign*sx,base+sy,.1+sz,.009,.015,.032,accent)
        elif key=="heart_of_rain":
            crystal(b,sign*.125,base+.021,.099,.03,.08,.033,accent)
        else:
            chain(b,[(sign*.05,base,.108),(sign*.13,base+.056,.121),
                     (sign*.23,base-.034,.094)], [.013,.008,.003],accent)


def aperture(b, y, z, inside, count, material, tube):
    """A faceted bezel sized by its inner apothem for the gameplay disk."""
    b.kit.torus((0,y,z),inside/cos(pi/count)+tube,tube,material,sides=count,rings=4)


def aim_furniture(b,profile,count,trim):
    _,z,back=profile["interceptDisk"]["center"]
    radius=profile["interceptDisk"]["radius"]
    front=-profile["returnSocket"]["center"][2]
    back=-back
    aperture(b,back,z,radius,count,trim,.006)
    aperture(b,front,z,.014,count,"bone",.004)
    if profile["family"] == "relic":
        return  # The orrery and censer suspend both rims on their own ribs.
    z_stalk = .112 if profile["family"] == "pistol" else .093
    for y,r in ((back,radius),(front,.014)):
        top_stalk = z-r-.006
        if top_stalk > z_stalk + .003:
            b.rod((0,y,z_stalk),(0,y,top_stalk),.009,trim,sides=5)


def relic(b,key,profile):
    b.grip(.157,-.11,"bone" if key=="mortuary_orrery" else "wood")
    _,z,back=profile["interceptDisk"]["center"]
    y=-back
    r=profile["interceptDisk"]["radius"]
    for sign in (-1,1):
        chain(b,[(0,0,.12),(sign*r*.65,y,.15),(sign*r,y,z)],
              [.018,.014,.01],"brass")
    if key=="mortuary_orrery":
        b.moving("PlanetaryOrbit",(0,y,z),turn=(0,23,0))
        orbit=[(.167*cos(i*pi/6),y+.093*sin(i*pi/6),z+.054*sin(i*pi/6)) for i in range(13)]
        for a,end in zip(orbit,orbit[1:]):
            b.rod(a,end,.007,"brass",sides=5)
        for i in (0,4,8):
            x,oy,oz=orbit[i]
            crystal(b,x,oy,oz,.028,.024,.027,"glass" if i else "blood")
    else:
        for sign in (-1,1):
            x=sign*.097
            b.moving("Censer"+("L" if sign<0 else "R"),(0,0,.14),turn=(8,sign*7,0))
            chain(b,[(0,0,.14),(x,y,.19),(x*.88,y,z+.04)],
                  [.012,.007,.009],"iron")
            crystal(b,x,y,.187,.03,.041,.049,"brass")
    b.fixed()
    front=-profile["returnSocket"]["center"][2]
    for sign in (-1,1):
        chain(b,[(sign*r,y,z),(sign*r*.56,front*.66,z-.035),
                 (sign*.019,front,z)],[.009,.007,.005],"brass")


def make_ranged(b,key):
    profile=PROFILES[key]
    length=-profile["returnSocket"]["center"][2]
    family=profile["family"]
    support=profile["supportGrip"]
    if family=="pistol":
        pistol(b,key,length)
        trim=PISTOLS[key][3]
        count=8
    elif family=="rifle":
        rifle(b,key,length,-support[2])
        trim=RIFLES[key][2]
        count=6
    elif family=="crossbow":
        bow(b,key,length,-support[2])
        trim=BOWS[key][0]
        count=4
    else:
        relic(b,key,profile)
        trim="brass"
        count=12
    b.fixed()
    aim_furniture(b,profile,count,trim)
    return 0


def rose_window(b):
    # Two rose-tracery planes face along the controller's forward axis.
    # Six stained slips encircle an empty sight picture at the catch plane.
    b.grip(.150, -.115, "wood", .024)
    zc=.290
    catch_y=.036
    b.ring(0,zc,.137,.014,"stone",catch_y)
    b.moving("RoseTracery",(0,catch_y,zc),turn=(0,22,0))
    b.ring(0,zc,.052,.006,"brass",catch_y)
    for i in range(6):
        a=i*pi/3
        def petal(x,z):
            return (x*cos(a)+z*sin(a),zc+z*cos(a)-x*sin(a))
        b.plate([petal(0,.063),petal(.026,.093),petal(.021,.118),
                 petal(0,.130),petal(-.021,.118),petal(-.026,.093)],
                "glass" if i%2==0 else "blood",catch_y-.005,.010)
        b.rail([petal(0,.053),petal(.032,.090),petal(.025,.118),
                petal(0,.137)],.005,"brass",catch_y-.003)
        b.rail([petal(0,.053),petal(-.032,.090),petal(-.025,.118),
                petal(0,.137)],.005,"brass",catch_y-.003)
    # A second ring on vaulted ivory ribs supplies parallax when aiming.
    b.fixed()
    b.ring(0,zc,.036,.005,"bone",.170)
    for side in (-1,1):
        foot=(side*.109,catch_y,zc-.077)
        shoulder=(side*.081,.097,zc-.053)
        b.rod(foot,shoulder,.011,"iron",.009,6)
        b.rod(shoulder,(side*.030,.170,zc-.020),.009,"brass",.005,6)
        b.rod((0,0,.126),(side*.046,catch_y,.160),.014,"brass",.010,6)
    b.gem(0,.148,.017,"wax",-.010)
    return 0



def eclipse_monocle(b):
    return make_ranged(b,"eclipse_monocle")


def dolmen_oracle(b):
    return make_ranged(b,"dolmen_oracle")


def trinity_flame(b):
    return make_ranged(b,"trinity_flame")


def mortuary_orrery(b):
    return make_ranged(b,"mortuary_orrery")


def vesper_bellows(b):
    return make_ranged(b,"vesper_bellows")


def votive_moth(b):
    return make_ranged(b,"votive_moth")


def tide_conch(b):
    return make_ranged(b,"tide_conch")


def circuit_censer(b):
    return make_ranged(b,"circuit_censer")


def baroness_glass(b):
    return make_ranged(b,"baroness_glass")


def abbey_positive(b):
    return make_ranged(b,"abbey_positive")


def chimes_of_ice(b):
    return make_ranged(b,"chimes_of_ice")


def rag_herald(b):
    return make_ranged(b,"rag_herald")


def comet_brood(b):
    return make_ranged(b,"comet_brood")


def star_almanac(b):
    return make_ranged(b,"star_almanac")


def sigil_fingers(b):
    return make_ranged(b,"sigil_fingers")


def witness_spindle(b):
    return make_ranged(b,"witness_spindle")


def writ_of_storms(b):
    return make_ranged(b,"writ_of_storms")


def rite_chalice(b):
    return make_ranged(b,"rite_chalice")


def triune_obelisk(b):
    return make_ranged(b,"triune_obelisk")


def choir_diadem(b):
    return make_ranged(b,"choir_diadem")


def borrowed_minute(b):
    return make_ranged(b,"borrowed_minute")


def rook_of_frost(b):
    return make_ranged(b,"rook_of_frost")


def hypnotists_plumb(b):
    return make_ranged(b,"hypnotists_plumb")


def pilgrims_shell(b):
    return make_ranged(b,"pilgrims_shell")


def condemned_visage(b):
    return make_ranged(b,"condemned_visage")


def pilgrims_compass(b):
    return make_ranged(b,"pilgrims_compass")


def ossicle_hive(b):
    return make_ranged(b,"ossicle_hive")


def heart_of_rain(b):
    return make_ranged(b,"heart_of_rain")


def fog_horn(b):
    return make_ranged(b,"fog_horn")


def shrouded_wheel(b):
    return make_ranged(b,"shrouded_wheel")


def signal_vesper(b):
    return make_ranged(b,"signal_vesper")


RECIPES = [
    ("Eclipse Monocle",eclipse_monocle), ("Dolmen Oracle",dolmen_oracle),
    ("Trinity Flame",trinity_flame), ("Mortuary Orrery",mortuary_orrery),
    ("Vesper Bellows",vesper_bellows), ("Votive Moth",votive_moth),
    ("Tide Conch",tide_conch), ("Circuit Censer",circuit_censer),
    ("Baroness Glass",baroness_glass), ("Abbey Positive",abbey_positive),
    ("Chimes of Ice",chimes_of_ice), ("Rose Window",rose_window),
    ("Rag Herald",rag_herald), ("Comet Brood",comet_brood),
    ("Star Almanac",star_almanac), ("Sigil Fingers",sigil_fingers),
    ("Witness Spindle",witness_spindle), ("Writ of Storms",writ_of_storms),
    ("Rite Chalice",rite_chalice), ("Triune Projector",triune_obelisk),
    ("Diadem Harpbow",choir_diadem), ("Borrowed Minute",borrowed_minute),
    ("Rook of Frost",rook_of_frost), ("Hypnotist's Plumb",hypnotists_plumb),
    ("Pilgrim's Shell",pilgrims_shell), ("Condemned Visage",condemned_visage),
    ("Pilgrim's Compass",pilgrims_compass), ("Ossicle Hive",ossicle_hive),
    ("Heart of Rain",heart_of_rain), ("Fog Horn",fog_horn),
    ("Shrouded Wheel",shrouded_wheel), ("Vesper Arc Caster",signal_vesper),
]
