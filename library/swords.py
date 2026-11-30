"""Six relic swords in the same hand frame, with individually forged silhouettes."""
from math import cos, pi, sin


def blade(b, stations, material, bevel, y=0):
    """A lenticular cross section. Each station is left edge, ridge, right edge, height, depth."""
    verts=[]
    faces=[]
    for left, ridge, right, height, depth in stations:
        verts.extend(((left,y,height),(ridge,y-depth,height),(right,y,height),(ridge,y+depth,height)))
    faces.append((3,2,1,0))
    for i in range(len(stations)-1):
        for j in range(4):
            a=i*4+j
            c=i*4+(j+1)%4
            faces.append((a,c,c+4,a+4))
    faces.append(tuple(range(len(verts)-4,len(verts))))
    offset=len(b.kit.faces)
    b.kit.add(verts,faces,material)
    for i in range(len(stations)-1):
        for facet in (0,3):
            b.kit.materials[offset+1+i*4+facet]=bevel


def haft(b, material, trim, pommel, width=.020):
    b.grip(.149,-.112,material,width)
    b.rod((0,0,.081),(0,0,.122),width,trim,width*1.28,8)
    b.rod((0,0,.119),(0,0,.150),width*1.28,trim,width,8)
    b.kit.ell((0,0,-.110),pommel,trim,sides=8,rings=4)


def seal(b, mat, scale=.016):
    b.rod((0,0,.135),(0,-.032,.135),scale*1.24,'brass',scale,8)
    b.moving('SwordRelic',(0,-.029,.135),travel=(0,-.006,0))
    b.gem(0,.135,scale,mat)


def sainted_sabre(b):
    from .tripo_fittings import add_fitting
    haft(b,'wood','brass',(.032,.024,.037))
    add_fitting(b.kit,"sabre-guard",(-.028,.005,.017),(.202,.082,.254),"iron",
                rotation=(90,0,0),triangle_limit=400)
    b.rail([(-.107,.154),(-.028,.144),(.075,.132)],.013,'brass')
    b.rail([(-.046,-.105),(0,-.116)],.010,'brass')
    # Long swelling belly and swept clipped point above the pierced basket.
    blade(b,[(-.023,-.004,.031,.131,.012),(-.024,.006,.040,.30,.013),
             (-.044,-.010,.024,.463,.012),(-.094,-.050,-.006,.579,.011),
             (-.133,-.082,-.050,.645,.009),(-.149,-.148,-.147,.714,.001)],'iron','steel')
    b.moving('GarnetStud',(0,-.022,.135),travel=(0,-.005,0))
    b.gem(0,.135,.020,'blood',-.022)


def hourhand_rapier(b):
    haft(b,'bone','brass',(.021,.021,.046),.017)
    # Open astrolabe around the heel and a slim diamond-section needle.
    b.ring(0,.147,.072,.007,'brass')
    b.rail([(-.107,.130),(-.069,.153),(0,.172),(.063,.148),(.099,.113)],.008,'steel')
    for i in range(8):
        a=i*pi/4
        b.rod((.066*cos(a),0,.147+.066*sin(a)),(.075*cos(a),0,.147+.075*sin(a)),.004,'bone')
    blade(b,[(-.021,0,.021,.136,.009),(-.018,0,.018,.219,.010),
             (-.010,0,.010,.544,.006),(-.001,0,.001,.825,.001)],'steel','brass')
    b.moving('MinuteHand',(0,-.012,.147),turn=(0,21,0))
    b.ray(0,.147,-58,.057,.007,'brass',-.012)


def vestry_shard(b):
    haft(b,'bone','iron',(.024,.020,.027),.017)
    # Broken lancet window; lead cames converge on the surviving longest pane.
    for s in (-1,1):
        b.rail([(0,.127),(s*.056,.142),(s*.082,.192),(s*.060,.177)],.009,'iron')
    blade(b,[(-.024,-.006,.027,.133,.012),(-.070,-.024,.050,.222,.019),
             (-.062,-.018,.038,.325,.016),(-.033,.003,.058,.390,.014),
             (.019,.036,.046,.438,.007),(.034,.035,.036,.554,.001)],'glass','steel')
    b.rail([(-.025,.156),(-.021,.249),(.006,.331),(.034,.428)],.004,'brass',-.012)
    seal(b,'glass')


def twilight_shear(b):
    haft(b,'iron','iron',(.029,.020,.027))
    # A black hooked counter-leaf frames daylight beside a long shearing edge.
    b.rail([(-.091,.132),(-.067,.106),(-.030,.119),(0,.137),(.088,.157)],.011,'iron')
    for side,rad in ((-1,.042),(1,.034)):
        b.ring(side*(rad+.004),.062,rad,.008,'iron')
        b.rail([(side*.012,.103),(side*(rad+.004),.062+rad)],.008,'iron')
    blade(b,[(-.021,-.006,.025,.134,.013),(-.013,.005,.047,.235,.014),
             (.024,.041,.068,.400,.013),(.052,.070,.097,.583,.012),
             (.101,.102,.103,.701,.001)],'iron','steel')
    blade(b,[(-.029,-.011,.014,.147,.009),(-.085,-.063,-.033,.288,.011),
             (-.097,-.077,-.057,.389,.008),(-.052,-.051,-.050,.465,.001)],'steel','iron',.009)
    seal(b,'brass',.019)


def pallid_moon(b):
    haft(b,'bone','bone',(.032,.023,.041))
    # The inward-facing crescent flares abruptly after a narrow horn heel.
    b.rail([(-.098,.175),(-.083,.142),(-.035,.118),(0,.130),(.066,.143),(.091,.170)],.012,'bone')
    b.ring(.057,.047,.039,.007,'brass')
    b.rail([(.010,.088),(.034,.077)],.008,'brass')
    b.rail([(.083,.075),(.080,.108),(.067,.142)],.008,'brass')
    blade(b,[(-.023,0,.026,.131,.012),(-.010,.026,.052,.246,.015),
             (-.011,.044,.084,.351,.019),(-.054,.025,.090,.463,.019),
             (-.118,-.028,.027,.558,.015),(-.166,-.100,-.061,.607,.011),
             (-.218,-.217,-.216,.647,.001)],'bone','steel')
    seal(b,'bone')


def last_processional(b):
    haft(b,'wood','brass',(.031,.023,.045),.022)
    # A straight funeral standard; two tall pierced arches flank a clipped slab tip.
    b.rail([(-.122,.131),(-.068,.144),(0,.134),(.068,.144),(.122,.131)],.014,'brass')
    for side in (-1,1):
        b.rail([(side*.117,.132),(side*.111,.181),(side*.085,.206),
                (side*.058,.180),(side*.049,.150)],.008,'brass')
    blade(b,[(-.032,0,.032,.131,.015),(-.033,0,.033,.230,.017),
             (-.057,0,.057,.266,.017),(-.051,0,.051,.610,.016),
             (-.063,0,.063,.684,.015),(-.043,0,.043,.739,.013),
             (-.029,0,.029,.754,.010)],'iron','steel')
    for side in (-1,1):
        b.rail([(side*.025,.268),(side*.024,.647),(side*.013,.707)],.0035,'brass',-.011)
    seal(b,'wax',.021)
