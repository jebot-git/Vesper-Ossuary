"""Thirty-two individually composed relics for close-range encounters."""
from math import cos, sin, radians


def vestry_shard(b):
    b.grip()
    b.rail([(-.12,.13),(-.08,.105),(0,.13),(.07,.16),(.115,.15)],.014,"brass")
    b.plate([(-.029,.13),(.032,.13),(.095,.51),(.046,.65),(.023,.48)],"glass")
    b.plate([(.032,.13),(.095,.51),(.046,.65),(.067,.48)],"steel",-.018,.013)
    b.gem(0,-.127,.027)
    return 32


def sextons_knocker(b):
    b.grip(.37,material="iron")
    b.ring(0,.385,.053,.012,"brass")
    b.ring(0,.482,.072,.020,"iron")
    b.kit.box((.093,0,.493),(.126,.125,.119),"stone")
    b.gem(.13,.49,.033,"wax",-.064)
    return 30


def twilight_shear(b):
    b.grip(.24)
    b.ring(-.045,.145,.046,.009,"brass")
    b.plate([(-.024,.23),(.016,.218),(.15,.59),(.103,.56)],"steel")
    b.plate([(-.02,.22),(.022,.24),(-.10,.59),(-.116,.61)],"iron")
    b.gem(0,.243,.026,"brass")
    return 40


def archivists_feather(b):
    b.grip(.22,material="bone")
    b.rail([(0,.16),(-.015,.38),(.06,.68)],.013,"brass",tip=.004)
    for i in range(7):
        z=.25+i*.05
        x=.005+max(0,i-2)*.012
        width=.072*(1-abs(i-3)*.13)
        for s in (-1,1):
            b.plate([(x,z),(x+s*width,z+.074),(x+s*width*.39,z+.08),(x,z+.05)],"steel")
    return 38


def requiem_crook(b):
    b.grip(.63,-.22,"wood")
    b.rail([(0,.60),(-.034,.72),(-.112,.775),(-.195,.724),(-.202,.637),
            (-.161,.595),(-.112,.63)],.024,"bone",tip=.006)
    b.rod((-.161,0,.596),(-.161,0,.49),.006,"brass")
    b.gem(-.161,.475,.031,"glass",0)
    return 26


def cloister_mill(b):
    b.grip(.39)
    for a in range(0,360,45):
        t=radians(a)
        x,z=.128*sin(t),.47+.128*cos(t)
        b.rail([(0,.47),(x,z)],.010,"brass")
        b.ray(x,z,a+57,.069,.027,"steel")
    b.ring(0,.47,.128,.014,"iron")
    b.gem(0,.47,.043,"blood")
    return 33


def hearse_lantern(b):
    b.grip(.29,bottom=-.17)
    b.rail([(0,.28),(.093,.336),(.17,.275),(.153,.175)],.018,"iron")
    b.ring(.153,.153,.026,.008,"brass")
    b.kit.ell((.153,0,.039),(.077,.066,.096),"glass",sides=6,rings=3)
    for x in (.095,.211):
        b.rail([(x,.096),(x,.018),(.153,-.07)],.011,"iron")
    b.rail([(.09,.10),(.153,.137),(.216,.10)],.013,"brass")
    return 26


def cistern_talon(b):
    b.grip(.17,material="bone")
    for i in range(3):
        x=(i-1)*.053
        y=(1-i)*.020
        b.rail([(0,.139),(x,.20),(x-.025,.32),(x+.035,.40),
                (x+.082,.395)],.018,"bone",y,tip=.003)
    b.gem(0,.157,.031,"scale")
    return 44


def pallid_moon(b):
    b.grip(.46,-.19,"wood")
    b.crescent(-.09,.51,.20,"bone",rotation=70)
    b.rail([(0,.38),(-.03,.53),(-.10,.65)],.026,"iron")
    b.gem(-.045,.544,.027,"blood")
    return 28


def court_seal(b):
    # The seal's two bronze wings form a single horizontal catch. A split
    # escutcheon above each end leaves daylight beside the oxblood die.
    b.grip(.26, -.13, "iron", .025)
    b.rod((0,0,.13),(0,0,.257),.038,"brass",.041,8)
    b.kit.box((0,0,.196),(.346,.036,.029),"steel")
    for side in (-1,1):
        def cheek(points,material,y,depth):
            b.plate([(side*x,z) for x,z in points],material,y,depth)
        cheek([(.026,.207),(.158,.207),(.199,.232),(.19,.267),
               (.154,.251),(.132,.225),(.044,.226)],"brass",-.025,.050)
        cheek([(.033,.164),(.16,.192),(.183,.185),(.151,.153),
               (.100,.134),(.069,.147)],"brass",-.021,.042)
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
    b.grip(.305)
    b.rail([(-.121,.27),(-.12,.60),(0,.675),(.12,.60),(.12,.27),(-.121,.27)],.019,"wood")
    for i in range(5):
        x=(i-2)*.042
        b.rail([(x,.282),(x,.601+.042*(1-abs(i-2)/2))],.006,"steel")
    b.plate([(-.13,.38),(.085,.459),(.122,.49),(-.089,.424)],"bone",-.029,.018)
    return 31


def sainted_sabre(b):
    b.grip()
    b.rail([(-.032,-.104),(-.102,-.075),(-.129,.067),(-.107,.154),(.075,.132)],.013,"brass")
    b.plate([(-.017,.132),(.034,.126),(.021,.39),(-.040,.595),(-.148,.714),
             (-.093,.565),(-.042,.36)],"steel")
    b.gem(0,.135,.023,"blood")
    return 44


def monastic_fan(b):
    b.grip(.16,material="iron")
    for a in (-58,-38,-18,2,22,42,62):
        t=radians(a)
        x,z=.29*sin(t),.15+.29*cos(t)
        b.plate([(0,.14),(x-.029*cos(t),z+.029*sin(t)),(x+.029*cos(t),z-.029*sin(t))],"cloth")
        b.rail([(0,.144),(x,z),(x+.032*sin(t),z+.032*cos(t))],.009,"brass",-.023,.004)
    b.gem(0,.143,.035,"bone")
    return 25


def iron_psalter(b):
    b.grip(.184,material="iron")
    b.kit.box((0,0,.298),(.193,.127,.242),"bone")
    for y in (-.069,.069):
        b.kit.box((0,y,.299),(.208,.017,.255),"hide")
    b.kit.box((-.103,0,.299),(.019,.15,.252),"iron")
    b.ring(0,.30,.054,.009,"brass",-.081)
    b.gem(0,.30,.027,"wax",-.087)
    return 40


def tithe_chisel(b):
    b.grip(.31,-.13,"wood",.029)
    b.rod((0,0,.289),(0,0,.357),.041,"iron",sides=6)
    b.plate([(-.034,.338),(.033,.338),(.056,.557),(-.092,.514)],"steel",-.027,.054)
    b.plate([(-.093,.514),(.056,.557),(.048,.525),(-.074,.49)],"bone",-.030,.013)
    return 44


def rose_of_thorns(b):
    b.grip(.255,material="wood")
    for i in range(6):
        t=radians(i*60)
        x,y=.077*cos(t),.077*sin(t)
        b.kit.ell((x,y,.314),(.076,.064,.067),"blood",sides=6,rings=3)
        b.rod((x,y,.313),(1.85*x,1.85*y,.40),.019,"bone",.002)
    b.gem(0,.397,.054,"wax",0)
    return 34


def hourhand_rapier(b):
    b.grip(.138,material="bone")
    b.ring(0,.16,.087,.012,"brass")
    for x in (-.072,.072):
        b.rail([(0,.10),(x,.164),(0,.208)],.008,"iron")
    b.ray(0,.165,0,.66,.021,"steel")
    b.ray(0,.165,-52,.155,.017,"brass",-.026)
    return 47


def empty_bier(b):
    b.grip(.49,-.21,"wood")
    b.plate([(-.091,.47),(-.152,.66),(-.088,.76),(.074,.76),(.145,.664),
             (.092,.47)],"cloth",-.038,.075)
    b.rail([(-.087,.468),(-.152,.659),(-.088,.764),(.074,.764),(.145,.664),(.092,.468),
            (-.087,.468)],.014,"iron",-.037)
    b.rail([(-.06,.536),(.075,.697)],.011,"brass",-.052)
    return 30


def bone_ladder(b):
    b.grip(.27,material="bone")
    for s in (-1,1):
        b.rail([(0,.215),(s*.068,.29),(s*.048,.55),(s*.076,.72)],.019,"bone",tip=.004)
    for i in range(4):
        z=.31+i*.066
        b.rail([(-.06,z),(.06,z+.018)],.012,"iron")
    return 35


def oubliette_key(b):
    b.grip(.45,material="iron",width=.026)
    b.ring(0,-.19,.069,.016,"brass")
    for z,length in [(.40,.112),(.475,.082),(.543,.13)]:
        b.kit.box((length*.48,0,z),(length,.047,.041),"iron")
    b.rod((0,0,.41),(0,0,.576),.027,"iron")
    b.gem(0,.32,.025,"blood")
    return 39


def choir_rattle(b):
    b.grip(.256,material="bone")
    for s in (-1,1):
        b.rail([(0,.226),(s*.114,.29),(s*.111,.405),(0,.493)],.022,"brass")
    b.rail([(0,.245),(0,.468)],.010,"iron")
    for z,r in [(.32,.053),(.396,.035)]:
        b.gem(0,z,r,"bone",0)
    return 36


def auricle_hook(b):
    b.grip(.35,material="wood")
    b.plate([(-.024,.33),(.04,.33),(.069,.472),(.041,.615),(-.064,.692),
             (-.163,.643),(-.17,.53),(-.126,.596),(-.065,.611),(-.014,.552)],"steel")
    b.rail([(.025,.352),(.035,.51),(-.036,.60)],.013,"brass",-.018)
    return 32


def merchant_scales(b):
    b.grip(.39,material="iron")
    b.rail([(-.202,.383),(-.122,.419),(0,.39),(.146,.455),(.226,.447)],.018,"brass")
    for x,z,h in [(-.202,.383,.14),(.226,.447,.09)]:
        for s in (-1,1):
            b.rail([(x,z),(x+s*.046,z-h)],.005,"iron")
        b.rod((x,0,z-h-.041),(x,0,z-h),.012,"stone",.060)
    return 28


def last_processional(b):
    b.grip(.51,-.21,"wood")
    b.rail([(-.072,.453),(-.096,.631),(-.142,.68)],.014,"iron")
    b.rail([(.072,.453),(.096,.631),(.142,.68)],.014,"iron")
    b.rail([(-.092,.52),(.092,.52)],.018,"iron")
    b.rod((0,0,.50),(0,0,.718),.035,"wax",.027)
    b.gem(0,.75,.028,"blood",0)
    return 24


def salt_wedge(b):
    b.grip(.35,-.16,"bone")
    b.plate([(-.117,.34),(.101,.318),(.148,.414),(.072,.532),(-.137,.484)],"stone",-.064,.128)
    b.plate([(-.137,.484),(-.117,.34),(-.094,.36),(-.084,.452)],"glass",-.066,.012)
    for x in (-.047,.035):
        b.kit.box((x,0,.41),(.025,.141,.167),"hide")
    return 35


def fever_spur(b):
    b.grip(.105,material="iron")
    b.ring(0,.175,.067,.015,"iron")
    for i in range(9):
        a=i*40
        t=radians(a)
        b.ray(.066*sin(t),.175+.066*cos(t),a+18,.076,.017,"brass")
    b.gem(0,.175,.026,"blood")
    return 54


def widow_braid(b):
    b.grip(.185)
    path=[(0,.17),(-.038,.285),(.061,.391),(.128,.485),(.098,.592),(.035,.628)]
    for i,(a,c) in enumerate(zip(path,path[1:])):
        b.rail([a,c],.021-i*.0025,"hide")
        b.gem(*c,.023-i*.002,"brass",0)
    b.ray(.035,.626,-77,.105,.023,"bone")
    return 39


def mourning_oar(b):
    b.grip(.49,-.24)
    b.plate([(-.023,.43),(-.112,.553),(-.086,.783),(.02,.913),
             (.091,.745),(.069,.548),(.02,.429)],"wood",-.025,.05)
    b.rail([(0,.417),(-.014,.661),(.017,.86)],.017,"iron",-.03,.006)
    for s in (-1,1):
        b.rail([(s*.047,.55),(s*.064,.64)],.009,"brass",-.028)
    return 30


def shrine_crown(b):
    b.grip(.273,material="bone")
    b.rod((0,0,.26),(0,0,.347),.04,"brass",.106,8)
    for i in range(7):
        x,y=.087*cos(i*6.283/7),.087*sin(i*6.283/7)
        b.rod((x,y,.33),(x*1.25,y*1.25,.471+(i%2)*.022),.024,"steel",.004)
    b.kit.ell((0,0,.359),(.061,.061,.08),"cloth",sides=8,rings=4)
    return 42


def matins_clapper(b):
    b.grip(.265)
    b.ring(0,.295,.042,.011,"iron")
    b.ring(.052,.362,.045,.011,"brass")
    b.rail([(.075,.397),(.13,.452)],.018,"iron")
    b.kit.ell((.167,0,.492),(.087,.084,.094),"brass",sides=8,rings=4)
    b.kit.box((.174,0,.491),(.189,.073,.029),"iron")
    return 29


def embalmer_comb(b):
    b.grip(.181,material="bone")
    b.plate([(-.044,.177),(.057,.166),(.105,.467),(.075,.571),(.022,.439)],"bone")
    for i in range(7):
        z=.215+i*.043
        x=-.033+i*.01
        b.ray(x,z,-64,.086-i*.003,.011,"steel")
    b.gem(.009,.199,.024,"wax")
    return 41


def sunken_abbot(b):
    b.grip(.48,-.21,material="iron")
    b.rail([(-.165,.59),(-.123,.486),(0,.437),(.123,.486),(.165,.59)],.023,"iron")
    for s in (-1,1):
        b.ray(s*.16,.57,s*20,.116,.032,"steel")
    b.plate([(-.044,.475),(0,.588),(.044,.475),(0,.41)],"brass",-.031,.062)
    b.ring(0,.327,.054,.012,"bone")
    return 29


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
