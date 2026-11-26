"""Thirty-two individually composed relics for close-range encounters."""
from math import cos, sin, radians


def transverse(b, half, material="bone", sliding_cuff=False):
    """Across-palm grip. The rings at both ends are visible from either hand."""
    b.rod((-half,0,0),(half,0,0),.019,material,sides=8)
    b.rod((-.055,0,0),(.055,0,0),.022,"hide",sides=8)
    for x in (-half,half):
        if sliding_cuff and x<0:
            b.moving("WristCuff",(x,0,0),travel=(.010,0,0))
        b.rod((x-.006,0,0),(x+.006,0,0),.025,"brass",sides=8)
        b.fixed()

def pole(b, bottom, top, offhand, material="wood"):
    b.grip(top,bottom,material,.023)
    b.rod((0,0,offhand-.083),(0,0,offhand+.083),.027,"hide",sides=8)
    b.rod((0,0,offhand+.077),(0,0,offhand+.091),.029,"brass",sides=8)


def vestry_shard(b):
    b.grip(.066,-.09,"bone",.018)
    b.rail([(-.075,.045),(-.045,.067),(.058,.067)],.010,"brass")
    b.plate([(-.030,.06),(.024,.06),(.065,.195),(.031,.273),(-.015,.139)],"glass")
    b.moving('SilverLeaf',(.02,-.021,.067),turn=(2.6,0,0))
    b.plate([(.018,.067),(.065,.195),(.031,.273),(.043,.179)],"steel",-.021,.008)
    return 55


def sextons_knocker(b):
    transverse(b,.079,"iron")
    b.rail([(-.079,0),(-.105,.059),(-.09,.106),(.077,.106),(.103,.066),(.079,0)],.014,"brass")
    b.plate([(-.076,.107),(-.045,.156),(.021,.179),(.073,.144),(.088,.106)],"stone",-.039,.078)
    b.moving('KnuckleEye',(.011,-.041,.139),turn=(0,26,0))
    b.eye(.011,.139,.024,.013,"iron",-.041)
    return 67


def twilight_shear(b):
    b.grip(.078,-.104,"iron")
    b.ring(-.057,.034,.042,.009,"brass")
    b.rail([(-.04,.088),(.059,.088),(.096,.018)],.011,"brass")
    b.plate([(-.019,.073),(.015,.081),(.125,.452),(.057,.367)],"steel")
    b.moving('CounterBlade',(0,0,.087),turn=(0,-16,0))
    b.plate([(-.019,.073),(.024,.095),(-.142,.312),(-.111,.201)],"iron")
    b.fixed()
    b.gem(0,.093,.020,"blood")
    return 43


def archivists_feather(b):
    # A reversed quill emerges underneath the little finger.
    b.grip(.110,-.094,"bone",.019)
    b.rail([(-.091,-.094),(.043,-.094)],.009,"brass")
    b.rail([(0,-.092),(.025,-.183),(-.048,-.364)],.015,"brass",tip=.002)
    b.moving('QuillBarbs',(0,0,-.12),turn=(2.8,1.5,0))
    for x,z,width in [(.015,-.141,.049),(.018,-.184,.056),(.005,-.226,.047),(-.014,-.269,.033)]:
        b.plate([(x,z),(x+width,z-.008),(x+.020,z-.059),(x-.010,z-.074)],"steel")
        b.plate([(x,z),(x-width*.75,z-.006),(x-.014,z-.057)],"parchment")
    return -30


def requiem_crook(b):
    pole(b,-.39,.91,.33)
    b.rail([(0,.90),(-.07,1.04),(-.18,1.10),(-.287,1.04),(-.31,.925),(-.25,.873)],.027,"bone",tip=.008)
    b.moving('CrookReed',(0,0,.794),turn=(4,0,0))
    b.rail([(-.002,.794),(-.121,.939),(-.255,.98)],.012,"brass")
    return 48


def cloister_mill(b):
    # The mill wraps the palm like a wheel, with the axle behind its hub.
    transverse(b,.105,"iron")
    for x in (-.105,.105):
        b.rod((x,0,0),(x,-.085,.035),.015,"iron")
    b.ring(0,.035,.163,.018,"iron",-.086)
    for a in range(0,360,60):
        t=radians(a)
        x,z=.161*sin(t),.035+.161*cos(t)
        b.moving('SpokeDial',(0,-.086,.035),turn=(0,18,0))
        b.rail([(0,.035),(x,z)],.012,"brass",-.086)
        b.fixed()
        b.ray(x,z,a+50,.08,.030,"steel",-.099)
    b.rail([(-.156,.035),(.156,.035)],.012,"bone",-.085)
    b.gem(0,.035,.04,"blood",-.095)
    return 17


def hearse_lantern(b):
    b.grip(.29,bottom=-.17)
    b.rail([(0,.28),(.093,.336),(.17,.275),(.153,.175)],.018,"iron")
    b.ring(.153,.153,.026,.008,"brass")
    b.moving('LanternGlass',(.153,0,.133),turn=(7,8,0))
    b.kit.ell((.153,0,.039),(.077,.066,.096),"glass",sides=6,rings=3)
    b.fixed()
    for x in (.095,.211):
        b.rail([(x,.096),(x,.018),(.153,-.07)],.011,"iron")
    b.rail([(.09,.10),(.153,.137),(.216,.10)],.013,"brass")
    return 26


def cistern_talon(b):
    transverse(b,.082)
    b.rail([(-.082,0),(-.095,.077),(.095,.077),(.082,0)],.014,"scale")
    for x, length in [(-.084,.172),(-.019,.229),(.063,.134)]:
        if x>0: b.moving('OuterClaw',(x,0,.077),turn=(0,-12,0))
        b.plate([(x-.016,.071),(x+.016,.072),(x+.046,length),(x+.018,length+.057),
                 (x+.012,length+.004)],"bone")
    return 72


def pallid_moon(b):
    pole(b,-.32,.82,.34,"iron")
    b.rail([(0,.78),(-.042,.955),(-.141,1.014)],.031,"wood")
    b.plate([(.043,.793),(-.061,.965),(-.189,1.035),(-.338,1.007),(-.463,.878),
             (-.302,.933),(-.196,.910),(-.115,.849),(-.041,.777)],"bone",-.023,.046)
    b.moving('MoonInlay',(-.071,-.028,.925),turn=(3,0,0))
    b.rail([(-.298,.975),(-.179,.988),(-.071,.925)],.010,"brass",-.028)
    return 50


def court_seal(b):
    # The seal's two bronze wings form a single horizontal catch. A split
    # escutcheon above each end leaves daylight beside the oxblood die.
    b.grip(.26, -.13, "iron", .025)
    b.rod((0,0,.13),(0,0,.257),.038,"brass",.041,8)
    b.kit.box((0,0,.196),(.346,.036,.029),"steel")
    for side in (-1,1):
        def cheek(points,material,y,depth):
            b.plate([(side*x,z) for x,z in points],material,y,depth)
        b.moving('Escutcheon'+('L' if side<0 else 'R'),(side*.041,0,.208),turn=(0,side*14,0))
        cheek([(.026,.207),(.158,.207),(.199,.232),(.19,.267),
               (.154,.251),(.132,.225),(.044,.226)],"brass",-.025,.050)
        cheek([(.033,.164),(.16,.192),(.183,.185),(.151,.153),
               (.100,.134),(.069,.147)],"brass",-.021,.042)
        b.fixed()
        b.rail([(side*.045,.237),(side*.105,.290),(side*.093,.354),
                (side*.056,.383)],.011,"iron")
        b.gem(side*.180,.219,.014,"glass",-.020)
    b.rod((0,0,.252),(0,0,.366),.036,"ceramic",.057,8)
    b.rod((0,0,.354),(0,0,.405),.063,"iron",.090,8)
    b.rod((0,0,.405),(0,0,.450),.090,"brass",.103,8)
    b.rod((0,0,.450),(0,0,.467),.096,"blood",.093,8)
    # A pale inlaid eye on the terminal seal face marks the impact point.
    b.rod((0,0,.467),(0,0,.470),.044,"bone",.044,4)
    b.rod((0,0,.470),(0,0,.472),.020,"iron",.020,4)
    return 36


def cadaver_loom(b):
    # A long off-axis frame with the hand inside its lower opening.
    transverse(b,.099)
    for side in (-1,1):
        b.rail([(side*.099,0),(side*.122,-.128),(side*.134,.309),(side*.087,.391)],.017,"wood")
    b.rail([(-.134,.294),(.134,.294)],.014,"iron")
    b.plate([(-.091,.381),(-.026,.443),(.094,.382),(.112,.358),(-.095,.351)],"bone")
    b.moving('LoomReeds',(0,0,.292),turn=(12,0,0))
    for x in (-.082,-.038,.005,.052,.089):
        b.rail([(x,.29),(x,.375)],.005,"steel")
    return 15


def sainted_sabre(b):
    b.grip()
    b.rail([(-.032,-.104),(-.102,-.075),(-.129,.067),(-.107,.154),(.075,.132)],.013,"brass")
    b.plate([(-.017,.132),(.034,.126),(.021,.39),(-.040,.595),(-.148,.714),
             (-.093,.565),(-.042,.36)],"steel")
    b.moving('GarnetStud',(0,-.029,.135),travel=(0,-.010,0))
    b.gem(0,.135,.023,"blood")
    return 44


def monastic_fan(b):
    transverse(b,.075,"iron")
    b.rail([(-.075,0),(-.118,.080),(.115,.080),(.075,0)],.012,"brass")
    for a in (-78,-53,-28,-3,22,47,72):
        t=radians(a)
        x,z=.273*sin(t),.064+.273*cos(t)
        if abs(a)<75: b.moving('FanLeaf'+str(a+78),(0,0,.070),turn=(0,-a*.17+2,0))
        else: b.fixed()
        b.plate([(0,.070),(x-.054*cos(t),z+.054*sin(t)),(x+.054*cos(t),z-.054*sin(t))],"velvet")
        b.rail([(0,.073),(x,z)],.009,"bone",-.021)
    b.fixed()
    b.gem(0,.071,.029,"wax")
    return 22


def iron_psalter(b):
    # Rear grip floats behind the book's covers. Two trunnions attach it.
    b.grip(.099,-.099,"iron",.020)
    for z in (-.092,.092):
        b.rod((0,0,z),(0,-.092,z),.018,"brass")
    b.kit.box((0,-.103,.011),(.284,.063,.359),"parchment")
    for y in (-.145,-.069):
        b.kit.box((0,y,.011),(.301,.018,.377),"hide")
    b.kit.box((-.152,-.108,.011),(.019,.094,.378),"brass")
    b.kit.box((0,-.157,.153),(.292,.014,.021),"steel")
    b.moving('PsalterSeal',(0,-.158,.006),turn=(0,15,0))
    b.eye(0,.006,.086,.104,"brass",-.158)
    b.gem(0,.006,.040,"wax",-.164)
    return 13


def tithe_chisel(b):
    # An extended slab that can be steadied high on the handle.
    pole(b,-.22,.476,.24)
    b.plate([(-.061,.437),(.046,.437),(.133,.891),(.085,1.03),(-.154,.954)],"iron",-.031,.062)
    b.moving('SlabFillet',(.085,0,1.03),turn=(2,0,0))
    b.plate([(-.154,.954),(.085,1.03),(.119,.936),(-.139,.883)],"steel",-.036,.072)
    b.fixed()
    b.rail([(-.110,.448),(.096,.448)],.018,"brass")
    return 54


def rose_of_thorns(b):
    transverse(b,.071)
    b.rail([(-.071,0),(-.093,.069),(.087,.069),(.071,0)],.014,"wood")
    for i in range(5):
        t=radians(i*72)
        x,y=.050*cos(t),.050*sin(t)
        b.moving('FlowerLobe'+str(i),(x*.3,y*.3,.107),turn=(12*sin(t),-12*cos(t),0))
        b.kit.ell((x,y,.112),(.051,.045,.052),"blood",sides=6,rings=3)
        b.rod((x,y,.128),(1.67*x,1.67*y,.202),.016,"bone",.003)
    b.fixed()
    b.gem(0,.158,.044,"wax",0)
    return 78


def hourhand_rapier(b):
    b.grip(.138,material="bone")
    b.ring(0,.16,.087,.012,"brass")
    for x in (-.072,.072):
        b.rail([(0,.10),(x,.164),(0,.208)],.008,"iron")
    b.ray(0,.165,0,.66,.021,"steel")
    b.moving('MinuteHand',(0,-.026,.165),turn=(0,26,0))
    b.ray(0,.165,-52,.155,.017,"brass",-.026)
    return 47


def empty_bier(b):
    # The coffin is carried as an arm-board with a grip behind its lid.
    b.grip(.10,-.10,"wood")
    for z in (-.087,.087):
        b.rod((0,0,z),(0,-.084,z),.018,"brass")
    outline=[(-.117,-.242),(-.197,.13),(-.12,.269),(.104,.269),(.190,.13),(.109,-.242)]
    b.plate(outline,"wood",-.129,.068)
    b.rail(outline+[outline[0]],.014,"iron",-.129)
    b.moving('LidLining',(0,-.139,.17),turn=(3,0,0))
    b.plate([(-.078,-.18),(-.141,.119),(-.085,.208),(.071,.208),(.131,.119),(.07,-.18)],"cloth",-.139,.016)
    b.fixed()
    b.rail([(-.14,.118),(.131,.118)],.013,"bone",-.155)
    return 9


def bone_ladder(b):
    pole(b,-.27,.645,.285,"bone")
    for s in (-1,1):
        b.rail([(0,.585),(s*.098,.695),(s*.080,1.08),(s*.103,1.245)],.019,"bone",tip=.004)
    for i in range(4):
        z=.76+i*.081
        if i==1: b.moving('LooseRung',(0,0,z),turn=(0,5,0))
        else: b.fixed()
        b.rail([(-.088,z),(.088,z+.018)],.012,"iron")
    return 49


def oubliette_key(b):
    transverse(b,.096,"iron")
    b.rail([(-.096,0),(-.131,.08),(.131,.08),(.096,0)],.016,"brass")
    b.rail([(.109,.076),(.109,.458)],.021,"iron")
    for z,length in [(.342,.08),(.408,.106),(.455,.052)]:
        if z==.342: b.moving('SlidingWard',(.109,0,z),travel=(0,0,.021))
        else: b.fixed()
        b.kit.box((.109-length*.47,0,z),(length,.047,.036),"iron")
    b.gem(.111,.108,.024,"blood")
    return 51


def choir_rattle(b):
    b.grip(.256,material="bone")
    for s in (-1,1):
        b.rail([(0,.226),(s*.114,.29),(s*.111,.405),(0,.493)],.022,"brass")
    b.rail([(0,.245),(0,.468)],.010,"iron")
    b.moving('RattleBeads',(0,0,.32),travel=(0,0,.025))
    for z,r in [(.32,.053),(.396,.035)]:
        b.gem(0,z,r,"bone",0)
    return 36


def auricle_hook(b):
    # The spine sits beside the wrist and curves back below the grip.
    transverse(b,.086,"wood",sliding_cuff=True)
    b.rail([(-.086,0),(-.107,.075),(.114,.075),(.104,-.21)],.017,"brass")
    b.plate([(.082,-.177),(.119,-.172),(.153,-.312),(.121,-.432),(.023,-.485),
             (-.082,-.419),(-.093,-.331),(-.031,-.390),(.025,-.398),(.077,-.333)],"steel")
    return -36


def merchant_scales(b):
    b.grip(.14,-.18,"iron")
    b.rail([(-.312,.141),(.274,.141)],.017,"brass")
    for x,h in [(-.305,.179),(.267,.110)]:
        if x>0: b.moving('BalancePan',(x,0,.14),turn=(13,8,0))
        for s in (-1,1):
            b.rail([(x,.14),(x+s*.051,.14-h)],.007,"iron")
        b.rod((x,0,.105-h),(x,0,.14-h),.015,"stone",.060)
    b.fixed()
    b.eye(0,.145,.051,.043,"iron")
    return 38


def last_processional(b):
    pole(b,-.52,1.025,.36)
    for side, rise in [(-1,1.26),(1,1.19)]:
        b.rail([(0,.924),(side*.120,1.009),(side*.127,rise)],.020,"iron")
        b.moving('Taper'+('L' if side<0 else 'R'),(side*.127,0,rise),turn=(10,side*12,0))
        b.rod((side*.127,0,rise-.012),(side*.127,0,rise+.038),.027,"wax",.012)
        b.fixed()
    b.rail([(-.124,1.04),(.124,1.04)],.015,"brass")
    b.rod((0,0,1.005),(0,0,1.296),.030,"wax",.022)
    b.gem(0,1.322,.027,"blood",0)
    return 52


def salt_wedge(b):
    b.grip(.225,-.141,"bone",.030)
    b.plate([(-.232,.225),(-.163,.171),(.103,.208),(.109,.334),(-.182,.378),(-.245,.319)],"stone",-.067,.134)
    b.plate([(-.232,.225),(-.245,.319),(-.182,.378),(-.164,.335),(-.183,.235)],"glass",-.071,.142)
    b.moving('MaulBinding',(.032,0,.274),travel=(.012,0,0))
    b.kit.box((.032,0,.274),(.044,.151,.141),"hide")
    b.fixed()
    b.rail([(-.163,.346),(-.037,.329)],.010,"brass",-.072)
    return 48


def fever_spur(b):
    transverse(b,.067,"iron")
    b.rail([(-.067,0),(-.093,.056),(.089,.056),(.067,0)],.010,"brass")
    b.ring(.095,.094,.061,.012,"iron")
    for i in range(7):
        a=i*360/7
        t=radians(a)
        b.ray(.095+.061*sin(t),.094+.061*cos(t),a+28,.060,.018,"brass")
    b.rail([(.080,.052),(.095,.094)],.009,"steel")
    b.moving('AxleCap',(.095,-.029,.094),travel=(0,-.014,0))
    b.gem(.095,.094,.021,"blood")
    return 60


def widow_braid(b):
    b.grip(.185)
    path=[(0,.17),(-.038,.285),(.061,.391),(.128,.485),(.098,.592),(.035,.628)]
    for i,(a,c) in enumerate(zip(path,path[1:])):
        b.rail([a,c],.021-i*.0025,"hide")
        b.moving('BraidBead'+str(i),(c[0],0,c[1]),travel=(0,-.011,0))
        b.gem(*c,.023-i*.002,"brass",0)
        b.fixed()
    b.ray(.035,.626,-77,.105,.023,"bone")
    return 39


def mourning_oar(b):
    pole(b,-.54,.75,.30)
    b.plate([(-.024,.70),(-.135,.868),(-.109,1.170),(.018,1.310),
             (.114,1.114),(.080,.867),(.022,.705)],"wood",-.025,.05)
    b.rail([(0,.69),(-.024,.932),(.017,1.25)],.017,"iron",-.029,.006)
    for s in (-1,1):
        b.moving('OarReed'+('L' if s<0 else 'R'),(s*.046,-.030,.87),turn=(4,0,0))
        b.rail([(s*.046,.87),(s*.077,1.065)],.011,"brass",-.030)
    return 54


def shrine_crown(b):
    transverse(b,.091)
    b.rail([(-.091,0),(-.112,.085),(.112,.085),(.091,0)],.014,"brass")
    b.rod((0,0,.084),(0,0,.129),.075,"brass",.112,8)
    for i in range(7):
        x,y=.094*cos(i*6.283/7),.094*sin(i*6.283/7)
        b.rod((x,y,.117),(x*1.23,y*1.23,.236+(i%2)*.025),.019,"steel",.004)
    b.moving('VelvetHeart',(0,0,.135),travel=(0,0,-.020))
    b.kit.ell((0,0,.135),(.066,.066,.079),"velvet",sides=8,rings=4)
    return 69


def matins_clapper(b):
    b.grip(.265)
    b.ring(0,.295,.042,.011,"iron")
    b.moving('SwingLink',(.044,0,.327),turn=(0,16,0))
    b.ring(.052,.362,.045,.011,"brass")
    b.fixed()
    b.rail([(.075,.397),(.13,.452)],.018,"iron")
    b.kit.ell((.167,0,.492),(.087,.084,.094),"brass",sides=8,rings=4)
    b.kit.box((.174,0,.491),(.189,.073,.029),"iron")
    return 29


def embalmer_comb(b):
    # A palm-length side rail carries an asymmetric bone rake.
    b.grip(.069,-.089,"bone",.018)
    b.rail([(0,-.077),(.075,-.094),(.102,.15)],.013,"brass")
    b.plate([(.071,-.105),(.103,-.104),(.132,.160),(.101,.217),(.088,.112)],"bone")
    for i in range(5):
        z=-.061+i*.048
        x=.095+i*.005
        b.moving('RakeTooth'+str(i),(x,0,z),turn=(0,-7-i*1.4,0))
        b.ray(x,z,75,.073-i*.005,.011,"steel")
    b.fixed()
    b.gem(.091,-.05,.019,"wax")
    return 26


def sunken_abbot(b):
    pole(b,-.68,.63,.27,"iron")
    b.moving('Counterweight',(0,0,-.57),turn=(5,5,0))
    b.plate([(-.064,-.657),(0,-.807),(.064,-.657),(0,-.567)],"bone")
    b.fixed()
    b.rail([(-.194,.863),(-.145,.712),(0,.612),(.145,.712),(.194,.863)],.025,"iron")
    b.rail([(-.153,.747),(.153,.747)],.013,"brass")
    for s in (-1,1):
        b.ray(s*.19,.85,s*19,.137,.034,"steel")
    b.plate([(-.046,.673),(0,.808),(.046,.673),(0,.60)],"brass")
    return 46


RECIPES = [
    ("Vestry Shard",vestry_shard), ("Sexton's Knocker",sextons_knocker),
    ("Twilight Shear",twilight_shear), ("Archivist's Feather",archivists_feather),
    ("Requiem Crook",requiem_crook), ("Cloister Mill",cloister_mill),
    ("Hearse Lantern",hearse_lantern), ("Cistern Talon",cistern_talon),
    ("Pallid Moon",pallid_moon), ("Court Seal",court_seal),
    ("Cadaver Loom",cadaver_loom), ("Sainted Sabre",sainted_sabre),
    ("Monastic Fan",monastic_fan), ("Iron Psalter",iron_psalter),
    ("Tithe Chisel",tithe_chisel), ("Rose of Thorns",rose_of_thorns),
    ("Hourhand Rapier",hourhand_rapier), ("Empty Bier",empty_bier),
    ("Bone Ladder",bone_ladder), ("Oubliette Key",oubliette_key),
    ("Choir Rattle",choir_rattle), ("Auricle Hook",auricle_hook),
    ("Merchant's Scales",merchant_scales), ("Last Processional",last_processional),
    ("Salt Wedge",salt_wedge), ("Fever Spur",fever_spur),
    ("Widow Braid",widow_braid), ("Mourning Oar",mourning_oar),
    ("Shrine Crown",shrine_crown), ("Matins Clapper",matins_clapper),
    ("Embalmer's Comb",embalmer_comb), ("Sunken Abbot",sunken_abbot),
]
