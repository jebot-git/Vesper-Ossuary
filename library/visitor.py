"""The Last Visitor: a rocking reliquary carried between articulated hanging limbs."""
from math import sin,cos,tau
from pathlib import Path
from .kit import Kit
ROSTER={'last_visitor':'The Last Visitor'}
DESCRIPTIONS={'last_visitor':'A hovering lantern idol opens its ring of brass arms before swinging its thurible.'}
def build(slug):
    import bpy
    k=Kit()
    k.part('Body',(0,0,1.38))
    path=Path(__file__).resolve().parents[1]/'reference/tripo-out/visitor-reliquary-9be304a3/model.fbx'
    bpy.ops.wm.fbx_import(filepath=str(path))
    obj,=[o for o in bpy.context.selected_objects if o.type=='MESH']
    coords=[obj.matrix_world@v.co for v in obj.data.vertices]
    lo=[min(v[i] for v in coords) for i in range(3)]
    hi=[max(v[i] for v in coords) for i in range(3)]
    scale=1.32/(hi[2]-lo[2])
    verts=[((v.x-(lo[0]+hi[0])/2)*scale,(v.y-(lo[1]+hi[1])/2)*scale,.79+(v.z-lo[2])*scale) for v in coords]
    # Preserve FBX topology and share vertices. Project the complete shell by
    # normal direction, retaining continuity across adjacent porcelain panels.
    k.verts.extend(verts)
    k.weights.extend(['Body']*len(verts))
    for face in obj.data.polygons:
        idx=list(face.vertices)
        p=[verts[i] for i in idx]
        h=sum(v[2] for v in p)/len(p)
        mat='brass' if h<1.05 or h>1.86 else 'ceramic'
        k.faces.append(idx)
        k.materials.append(mat)
        axis=max(range(3),key=lambda i:abs(face.normal[i]))
        axes=[i for i in range(3) if i!=axis]
        k.uv.append([tuple((coords[i][a]-lo[a])/(hi[a]-lo[a]) for a in axes) for i in idx])
    bpy.data.objects.remove(obj,do_unlink=True)
    for i in range(6):
        t=tau*i/6
        a=(.16*cos(t),.16*sin(t),1.49)
        b=(.52*cos(t),.52*sin(t),1.76)
        c=(.70*cos(t),.70*sin(t),1.19)
        d=(.61*cos(t),.61*sin(t),.89)
        k.part(f'Arm{i}',a,'Body')
        k.limb(a,b,.052,.033,'brass')
        k.limb(b,c,.042,.022,'bone')
        k.limb(c,d,.029,.002,'steel')
        k.ell(b,(.058,.058,.058),'blood',7,3)
        # A retracted web pulls from the reliquary up the inside of each elbow.
        # Leave a fenestra in the web so the six lifted arms read separately.
        lean=.034 if i%2 else -.034
        web=[(.19,1.43),(.32,1.52),(.49,1.72),(.44,1.52),(.36,1.38),(.24,1.37)]
        hole=[(.26,1.44),(.32,1.485),(.405,1.57),(.387,1.49),(.345,1.445),(.29,1.428)]
        sections=[(ring,depth) for ring,depth in ((web,lean),(hole,lean*2),(web,-lean))]
        vertices=[(r*cos(t)-depth*sin(t),r*sin(t)+depth*cos(t),h)
                  for ring,depth in sections for r,h in ring]
        faces=[]
        coords=[]
        for a0,b0 in ((0,6),(6,12),(12,0)):
            for j in range(6):
                n=(j+1)%6
                faces.append((a0+j,a0+n,b0+n,b0+j))
                coords.append([(j/6,0),((j+1)/6,0),((j+1)/6,1),(j/6,1)])
        k.add(vertices,faces,'blood',coords)
        k.materials[-6:]=['hide']*6
        # Three arms retain the dark retractor that pulls the hooked phalanx
        # shut. Their alternating bare counterparts expose the bone levers.
        if i in (0,2,4):
            def point(radius, height, offset):
                return (radius*cos(t)-offset*sin(t),radius*sin(t)+offset*cos(t),height)
            joint=point(.61,1.49,.052)
            heel=point(.67,1.29,.057)
            k.limb(b,joint,.032,.063,'hide',7)
            k.limb(joint,heel,.063,.038,'choir_flesh',7)
            k.limb(heel,c,.038,.014,'shell_inner',6)
        k.motion[f'Arm{i}']=(14*sin(t),14*cos(t),8)
    k.part('Pendulum',(0,0,1.01),'Body')
    k.limb((0,0,.99),(0,0,.37),.012,.014,'brass')
    k.ell((0,0,.32),(.115,.115,.14),'glass')
    # The glass weight pushes between two unequal lobes of its living sling.
    for side in (-1,1):
        k.ell((side*.085,.018,.37+side*.025),(.064,.075,.12),'blood',9,5)
        k.limb((side*.016,0,.63),(side*.082,-.038,.39),.013,.023,'hide',6)
    k.motion['Pendulum']=(28,12,0)
    return k
