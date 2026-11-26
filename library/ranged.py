"""Spell-projecting instruments. Each relic has a grip and a visible focus."""
from math import cos, radians, sin, pi


def eclipse_monocle(b):
    b.grip(.205,material="iron")
    b.ring(.071,.283,.114,.021,"brass")
    b.kit.ell((.071,0,.283),(.094,.028,.094),"glass",sides=10,rings=4)
    b.crescent(.071,.283,.091,"iron",rotation=181)
    b.rail([(0,.16),(-.06,.226),(-.029,.292)],.012,"brass")
    return 39


def dolmen_oracle(b):
    b.grip(.20,material="hide")
    for x in (-.077,.077):
        b.kit.box((x,0,.281),(.068,.109,.208),"stone")
    b.kit.box((0,0,.395),(.241,.129,.064),"stone")
    b.rail([(-.078,.24),(0,.199),(.078,.24)],.012,"brass")
    b.gem(0,.306,.034,"blood",0)
    return 46


def trinity_flame(b):
    b.grip(.252,material="brass")
    for x,h in [(-.098,.353),(0,.469),(.098,.392)]:
        if x:
            b.rail([(0,.16),(x*.77,.193),(x,.241)],.018,"brass")
        b.rod((x,0,.234),(x,0,h),.026,"wax",.021)
        b.gem(x,h+.025,.021,"blood",0)
    return 35


def mortuary_orrery(b):
    b.grip(.248,material="bone")
    b.ring(0,.384,.142,.011,"brass")
    path=[]
    for i in range(13):
        a=i*2*pi/12
        path.append((.18*cos(a),.084*sin(a),.383+.047*sin(a)))
    for u,v in zip(path,path[1:]):
        b.rod(u,v,.010,"iron",sides=5)
    b.kit.ell((0,0,.384),(.056,.056,.056),"glass",sides=10,rings=4)
    b.gem(.168,.386,.031,"bone",.024)
    b.gem(-.082,.503,.024,"blood",0)
    return 36


def vesper_bellows(b):
    b.grip(.160)
    for y in (-.066,.066):
        b.plate([(-.082,.19),(0,.133),(.094,.198),(.084,.361),(-.046,.399),(-.112,.329)],
                "wood",y,.017)
    for i in range(4):
        y=-.044+i*.03
        b.plate([(-.083,.195),(0,.15),(.085,.2),(.079,.35),(-.049,.39),(-.104,.319)],
                "hide",y,.021)
    b.rod((-.037,0,.37),(-.084,.049,.489),.039,"brass",.023)
    b.ring(.0,.268,.044,.009,"brass",-.073)
    return 45


def votive_moth(b):
    b.grip(.208,material="wood")
    for s in (-1,1):
        b.plate([(s*.012,.234),(s*.109,.382),(s*.208,.407),(s*.19,.299),
                 (s*.101,.228)],"cloth")
        b.plate([(s*.013,.222),(s*.111,.233),(s*.158,.176),(s*.08,.141)],"scale")
        b.rail([(s*.017,.235),(s*.09,.31),(s*.181,.37)],.009,"brass",-.023,.004)
        b.gem(s*.118,.306,.029,"glass")
    b.rod((0,0,.167),(0,0,.337),.025,"bone",.012)
    return 30


def tide_conch(b):
    b.grip(.17,material="hide")
    path=[]
    for i in range(19):
        a=i*.54
        radius=.012+i*.006
        path.append((radius*cos(a),-.0015*i,.29+radius*sin(a)))
    for i,(u,v) in enumerate(zip(path,path[1:])):
        b.rod(u,v,.012+i*.003,"bone",.015+i*.003,sides=6)
    x,y,z=path[-1]
    b.rod((x,y,z),(x-.108,y+.043,z-.02),.059,"scale",.089,sides=7)
    b.gem(x-.113,z-.016,.046,"glass",y+.044)
    return 43


def circuit_censer(b):
    b.grip(.175,material="iron")
    b.rail([(0,.16),(.056,.221),(.14,.196),(.16,.141)],.016,"brass")
    for x in (.08,.23):
        b.rail([(.16,.145),(x,-.005)],.006,"iron")
    b.kit.ell((.156,0,-.033),(.096,.076,.064),"brass",sides=8,rings=4)
    b.rod((.156,0,.008),(.156,0,.063),.065,"iron",.018)
    b.gem(.156,-.043,.035,"blood",-.068)
    return 12


def baroness_glass(b):
    b.grip(.133,material="bone")
    b.kit.ell((0,0,.284),(.125,.029,.164),"brass",sides=10,rings=5)
    b.kit.ell((0,-.024,.282),(.105,.016,.14),"glass",sides=10,rings=5)
    for s in (-1,1):
        b.rail([(s*.039,.14),(s*.097,.16),(s*.132,.215)],.011,"bone")
    b.ray(0,.427,0,.052,.022,"brass")
    return 32


def abbey_positive(b):
    b.grip(.157,material="wood")
    b.kit.box((0,0,.174),(.238,.117,.071),"wood")
    for i,h in enumerate([.34,.413,.46,.374,.302]):
        x=(i-2)*.044
        b.rod((x,0,.20),(x,0,h),.021,"brass",sides=6)
        b.plate([(x-.014,h-.059),(x+.012,h-.055),(x+.012,h-.032)],"iron",-.024,.006)
    for i in range(5):
        b.kit.box(((i-2)*.032,-.074,.183),(.027,.055,.015),"bone")
    return 35


def chimes_of_ice(b):
    b.grip(.36,material="bone")
    b.rail([(-.171,.367),(0,.403),(.167,.367)],.015,"bone")
    for x,l in [(-.131,.10),(-.078,.16),(-.027,.121),(.026,.19),(.079,.14),(.131,.09)]:
        b.rail([(x,.369),(x,.34)],.005,"iron")
        b.rod((x,0,.343),(x,0,.343-l),.012,"glass",.007,sides=5)
    return 39


def rose_window(b):
    # Two rose-tracery planes face along the controller's forward axis.
    # Six stained slips encircle an empty sight picture at the catch plane.
    b.grip(.150, -.115, "wood", .024)
    zc=.290
    catch_y=.036
    b.ring(0,zc,.137,.014,"stone",catch_y)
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
    b.ring(0,zc,.036,.005,"bone",.170)
    for side in (-1,1):
        foot=(side*.109,catch_y,zc-.077)
        shoulder=(side*.081,.097,zc-.053)
        b.rod(foot,shoulder,.011,"iron",.009,6)
        b.rod(shoulder,(side*.030,.170,zc-.020),.009,"brass",.005,6)
        b.rod((0,0,.126),(side*.046,catch_y,.160),.014,"brass",.010,6)
    b.gem(0,.148,.017,"wax",-.010)
    return 0


def rag_herald(b):
    b.grip(.132,material="wood")
    b.plate([(-.039,.17),(.036,.176),(.072,.326),(-.063,.33)],"cloth",-.042,.084)
    b.gem(.008,.393,.054,"wax",0)
    for s in (-1,1):
        b.rail([(s*.046,.303),(s*.116,.264),(s*.15,.31)],.012,"wood")
        b.rod((s*.032,0,.183),(s*.06,0,.137),.014,"bone")
    b.rail([(-.036,.411),(.028,.379)],.006,"cloth",-.052)
    b.ring(0,.46,.034,.009,"brass")
    return 29


def comet_brood(b):
    b.grip(.18,material="iron")
    for x,y,h,r in [(-.096,0,.43,.036),(.01,.032,.52,.047),(.09,-.01,.37,.035)]:
        b.rod((0,0,.16),(x,y,.25),.018,"iron",.013)
        b.rod((x,y,.23),(x+.017,y,h-.064),r*.55,"glass",r,sides=5)
        b.rod((x+.017,y,h-.064),(x+.051,y,h),r,"blood",.002,sides=5)
    return 49


def star_almanac(b):
    b.grip(.144,material="hide")
    for s in (-1,1):
        b.plate([(0,.15),(s*.164,.195),(s*.154,.394),(0,.345)],"hide",-.006,.047)
        b.plate([(s*.011,.164),(s*.148,.204),(s*.14,.375),(s*.01,.333)],"bone",-.019,.014)
        b.rail([(s*.03,.228),(s*.061,.266),(s*.087,.244),(s*.12,.312)],
               .004,"brass",-.023)
    b.rail([(0,.143),(0,.355)],.013,"brass")
    return 24


def sigil_fingers(b):
    b.grip(.206,material="cloth")
    b.kit.ell((0,0,.236),(.079,.035,.091),"bone",sides=7,rings=4)
    for x,h,lean in [(-.065,.304,-.065),(-.042,.404,-.034),(-.008,.431,.002),
                      (.031,.375,.021),(.063,.329,.035)]:
        b.rail([(x,.266),(x+lean*.7,h-.053),(x+lean,h)],.014,"bone",tip=.007)
    b.gem(0,.242,.041,"blood",-.043)
    return 43


def witness_spindle(b):
    b.grip(.284,material="wood")
    for sign in (-1,1):
        b.rail([(0,.209),(sign*.086,.297),(sign*.111,.389),
                (sign*.051,.476),(0,.517)],.012,"iron")
    b.eye(0,.364,.102,.059)
    b.kit.ell((0,0,.364),(.067,.041,.045),"bone",sides=9,rings=4)
    b.gem(0,.362,.024,"glass",-.044)
    return 35


def writ_of_storms(b):
    # An opened writ wraps the forearm, with its gilded rollers toward the fingers.
    b.rod((-.067,0,0),(.067,0,0),.018,"hide",sides=8)
    for z,r in [(-.123,.079),(.066,.069)]:
        hoop=[(r*cos(i*pi/5),r*sin(i*pi/5),z) for i in range(11)]
        for u,v in zip(hoop,hoop[1:]):
            b.rod(u,v,.012,"brass",sides=5)
    for x in (-.067,.067):
        b.rod((x,-.028,-.15),(x*.9,-.041,.17),.015,"hide")
        b.rod((x,-.06,-.15),(x,-.084,.185),.021,"bone")
    b.plate([(-.071,-.14),(.068,-.118),(.068,.159),(-.071,.178)],
            "cloth",-.078,.023)
    b.rail([(-.039,-.09),(.026,-.027),(-.016,.007),(.033,.073)],
           .007,"glass",-.084)
    b.gem(0,.179,.026,"glass",-.073)
    return 73


def rite_chalice(b):
    b.grip(.158,material="brass")
    b.rod((0,0,.138),(0,0,.247),.025,"brass",.109,sides=9)
    b.rod((0,0,.243),(0,0,.338),.107,"brass",.121,sides=9)
    b.rod((0,0,.339),(0,0,.344),.102,"blood",sides=9)
    for s in (-1,1):
        b.rail([(s*.099,.316),(s*.16,.304),(s*.152,.242),(s*.08,.207)],.012,"bone")
    b.gem(0,.28,.038,"glass",-.105)
    return 38


def triune_obelisk(b):
    # Three broken choir-stones orbit a luminous axis over the knuckles.
    b.grip(.119,-.10,material="stone")
    b.rail([(-.036,.064),(-.106,.03),(-.12,-.087),(-.056,-.132),(0,-.097)],.018,"iron")
    b.kit.box((0,.026,.133),(.131,.107,.077),"stone")
    for i in range(3):
        a=i*2*pi/3
        x,y=.083*cos(a),.083*sin(a)
        b.rod((x*.45,y*.45,.13),(x,y,.203),.024,"stone",.034,sides=4)
        b.rod((x,y,.203),(x*1.18,y*1.18,.49-i*.047),.034,"stone",.014,sides=4)
        b.rod((x*1.18,y*1.18,.49-i*.047),(x*1.22,y*1.22,.526-i*.047),
              .014,"glass",.002,sides=4)
    b.rod((0,0,.17),(0,0,.28),.031,"glass",.046,sides=3)
    b.rod((0,0,.28),(0,0,.40),.046,"blood",.002,sides=3)
    return 70


def choir_diadem(b):
    # A choir's crown opens sideways around the hovering malediction.
    b.grip(.159,-.08,material="bone")
    b.gem(0,.167,.043,"blood")
    for side in (-1,1):
        b.rail([(0,.151),(.064*side,.116),(.166*side,.156),(.255*side,.254),
                (.324*side,.267)],.019,"brass",tip=.006)
        for x,z,h in [(.09,.129,.071),(.158,.154,.10),(.216,.215,.091)]:
            b.ray(side*x,z,side*27,h,.019,"bone")
        b.rail([(.32*side,.264),(.185*side,.271),(.104*side,.262)],
               .004,"glass",-.032)
    b.gem(0,.26,.03,"glass",-.032)
    return 53


def borrowed_minute(b):
    b.grip(.181,material="iron")
    for z in (.181,.418):
        b.kit.box((0,0,z),(.19,.117,.028),"wood")
    for x in (-.084,.084):
        b.rail([(x,.18),(x,.42)],.011,"brass")
    b.rod((0,0,.196),(0,0,.299),.069,"glass",.013,sides=8)
    b.rod((0,0,.299),(0,0,.405),.013,"glass",.069,sides=8)
    b.rod((0,-.053,.205),(0,-.026,.248),.043,"wax",.007,sides=6)
    return 34


def rook_of_frost(b):
    b.grip(.19,material="wood")
    b.plate([(-.071,.156),(.061,.167),(.093,.24),(.16,.271),(.055,.30),
             (.021,.365),(-.061,.343),(-.094,.243)],"scale",-.049,.098)
    b.plate([(.054,.298),(.168,.27),(.087,.254)],"bone",-.041,.081)
    b.gem(.033,.312,.022,"glass",-.052)
    b.rail([(-.064,.212),(-.131,.157),(-.17,.142)],.017,"iron",tip=.005)
    return 43


def hypnotists_plumb(b):
    b.grip(.325,material="iron")
    b.rail([(0,.30),(-.083,.368),(-.174,.322)],.013,"brass")
    b.rail([(-.171,.322),(-.172,.132)],.005,"iron")
    b.rod((-.172,0,.025),(-.172,0,.104),.003,"glass",.051,sides=6)
    b.rod((-.172,0,.104),(-.172,0,.147),.051,"glass",.010,sides=6)
    b.gem(0,.205,.031,"wax")
    return 22


def pilgrims_shell(b):
    b.grip(.16,material="bone")
    for i in range(-4,5):
        a=radians(14*i)
        x,z=.204*sin(a),.152+.204*cos(a)
        b.plate([(0,.146),(x-.019*cos(a),z+.019*sin(a)),
                 (x,z+.019),(x+.019*cos(a),z-.019*sin(a))],"bone")
        b.rail([(0,.157),(x*.92,z-.016)],.007,"glass",-.024)
    b.gem(0,.158,.035,"brass")
    return 31


def condemned_visage(b):
    b.grip(.165,material="iron")
    for s in (-1,1):
        b.plate([(0,.17),(s*.081,.212),(s*.121,.302),(s*.088,.366),(s*.008,.39)],"wax",-.023,.061)
        b.eye(s*.055,.294,.043,.013,"iron",y=-.031)
        b.rail([(s*.087,.331),(s*.139,.381),(s*.151,.412)],.011,"brass",tip=.004)
    b.rod((0,-.031,.318),(0,-.082,.23),.020,"bone",.008)
    return 24


def pilgrims_compass(b):
    b.grip(.156)
    b.rail([(-.12,.277),(0,.421),(.12,.277),(0,.144),(-.12,.277)],.018,"brass")
    b.rod((0,-.012,.277),(-.075,-.012,.373),.023,"glass",.004)
    b.rod((0,-.012,.277),(.075,-.012,.188),.023,"iron",.004)
    b.gem(0,.277,.026,"wax")
    return 45


def ossicle_hive(b):
    b.grip(.167,material="bone")
    for x,z in [(0,.313),(.084,.26),(-.084,.26),(0,.207)]:
        points=[(x+.057*cos(i*pi/3),z+.057*sin(i*pi/3)) for i in range(6)]
        b.rail(points+points[:1],.011,"bone")
        b.gem(x,z,.027,"blood",.026)
    return 45


def heart_of_rain(b):
    b.grip(.20,material="iron")
    for s in (-1,1):
        b.rail([(0,.164),(s*.102,.276),(s*.104,.343),(s*.058,.369),(0,.324)],.016,"brass")
    b.kit.ell((0,0,.269),(.057,.04,.068),"blood",sides=8,rings=4)
    b.rail([(-.015,.317),(-.048,.381),(-.033,.421)],.012,"glass",tip=.007)
    b.rail([(.018,.32),(.039,.385),(.069,.401)],.012,"glass",tip=.007)
    return 32


def fog_horn(b):
    b.grip(.187,material="bone")
    path=[(0,0,.17),(-.067,0,.226),(-.088,0,.32),(-.031,.016,.389),
          (.078,.068,.398),(.178,.128,.353)]
    radii=[.024,.033,.043,.054,.073,.11]
    for i,(u,v) in enumerate(zip(path,path[1:])):
        b.rod(u,v,radii[i],"brass" if i in (0,4) else "bone",radii[i+1],8)
    b.rod((.178,.128,.353),(.182,.13,.352),.087,"iron",sides=8)
    return 27


def shrouded_wheel(b):
    b.grip(.225,material="wood")
    b.rod((-.132,0,.309),(.132,0,.309),.082,"cloth",sides=10)
    for x in (-.131,.131):
        b.rod((x-.009,0,.309),(x+.009,0,.309),.09,"brass",sides=10)
        b.rail([(0,.184),(x,.217),(x,.308)],.015,"iron")
    b.rail([(-.07,.31),(-.041,.343),(.0,.31),(.046,.337),(.074,.314)],.007,"bone",-.078)
    return 36


def signal_vesper(b):
    # Resonance banners cant out like the wings of a stone gargoyle.
    b.grip(.156,-.111,material="iron")
    b.rail([(0,-.083),(-.075,-.085),(-.109,.057),(-.028,.121)],.013,"brass")
    b.rod((0,0,.12),(0,0,.467),.038,"iron",.024,sides=6)
    for side,z in [(-1,.204),(1,.308)]:
        b.rail([(0,z),(side*.129,z-.046),(side*.19,z+.069)],.013,"brass")
        b.plate([(side*.034,z+.008),(side*.161,z+.094),(side*.19,z+.065),
                 (side*.123,z-.038)],"cloth",-.022,.032)
        b.gem(side*.114,z+.019,.016,"wax",-.025)
    b.rail([(-.074,.418),(0,.465),(.074,.418)],.013,"iron")
    b.gem(0,.499,.036,"glass",0)
    return 76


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
