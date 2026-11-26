"""An architectural Wizard Eye. Mount origin at the housing's bottom centre."""
from math import sin,cos,pi
from pathlib import Path
from .kit import Kit

ROSTER={'widows_oculus':'Widow’s Oculus'}
DESCRIPTIONS={'widows_oculus':'A wall reliquary raises two hinged eyelids before returning its gaze through the central lens.'}
ROOT=Path(__file__).resolve().parents[1]

def presentation(clip,phase,name):
    """Bone-local Euler degrees and offset. Masonry stays anchored for every clip."""
    wave=sin(2*pi*phase)
    if clip=='omen':
        lead=min(1.,phase/.375)
        release=min(1.,(1.-phase)/.25)
        opened=max(0.,min(lead,release))
    else:
        opened=(.07 if clip=='idle' else .25)*(1-cos(2*pi*phase))*.5
    angles=(0,0,0)
    if name=='UpperLid': angles=(-90*opened,0,0)
    elif name=='LowerLid': angles=(90*opened,0,0)
    elif name=='Lens': angles=(0,8*wave,0)
    return angles,(0,0,0)

def shell(k):
    import bpy
    path=ROOT/'reference/tripo-out/widows-oculus-6e086ab2/model.fbx'
    bpy.ops.wm.fbx_import(filepath=str(path))
    mesh_obj,=[o for o in bpy.context.selected_objects if o.type=='MESH']
    mesh=mesh_obj.data
    coords=[mesh_obj.matrix_world@v.co for v in mesh.vertices]
    lo=[min(p[i] for p in coords) for i in range(3)]
    hi=[max(p[i] for p in coords) for i in range(3)]
    width,depth=sorted((0,1),key=lambda i:hi[i]-lo[i],reverse=True)
    scale=1.46/(hi[2]-lo[2])
    verts=[((p[width]-(hi[width]+lo[width])/2)*scale,(p[depth]-lo[depth])*scale,(p.z-lo[2])*scale) for p in coords]
    faces=[list(f.vertices) for f in mesh.polygons]
    if width==1:
        for face in faces: face.reverse()
    k.add(verts,faces,'stone')
    for i,face in enumerate(faces):
        # Project neighboring facets of the stone surround into the same tile space.
        drop=max(range(3),key=lambda a:abs(mesh.polygons[i].normal[a]))
        axes=[a for a in range(3) if a!=drop]
        k.uv[i]=[tuple((coords[j][a]-lo[a])/(hi[a]-lo[a]) for a in axes) for j in face]
        x,y,z=[sum(verts[idx][j] for idx in face)/len(face) for j in range(3)]
        if (.32<abs(x)<.39 and .62<z<.77) or (abs(x)<.058 and .29<z<.38):
            k.materials[i]='brass'
    bpy.data.objects.remove(mesh_obj,do_unlink=True)

def build(slug):
    k=Kit()
    k.part('Masonry',(0,.1,0))
    shell(k)
    z=.68
    r=.285
    # The shutter rods project forward from the stone lip; the lens is seated
    # on a shallow backing cup anchored to the inside of the aperture.
    k.limb((0,.12,z),(0,.07,z),.32,.29,'iron',16)
    for sign in (-1,1):
        h=z+sign*r
        for x in (-.078,.078):
            k.limb((x,.13,h+sign*.034),(x,-.157,h),.023,.018,'iron',7)
        k.limb((-.1,-.157,h),(.1,-.157,h),.02,.02,'brass',8)
    k.part('Lens',(0,.01,z),'Masonry')
    k.ell((0,-.024,z),(.24,.103,.24),'ceramic',16,8)
    k.ell((0,-.119,z),(.12,.036,.12),'glass',16,6)
    k.ell((0,-.150,z),(.036,.014,.079),'blood',10,5)
    for side,name in ((1,'UpperLid'),(-1,'LowerLid')):
        k.part(name,(0,-.157,z+side*r),'Masonry')
        outline=[(r*cos(i*pi/12),z+side*r*sin(i*pi/12)) for i in range(13)]
        k.plate(outline,-.169,.021,'brass')
        inset=[(.91*x,z+side*.010+.84*(h-z)) for x,h in outline]
        k.plate(inset,-.172,.006,'velvet')
        k.box((0,-.175,z+side*r*.47),(.035,.008,r*.73),'brass')
    for sign in (-1,1):
        k.part('Emitter.L' if sign<0 else 'Emitter.R',(sign*.41,-.012,z),'Masonry')
        k.limb((sign*.41,.09,z),(sign*.41,-.09,z),.087,.07,'brass',8)
        k.ell((sign*.41,-.092,z),(.046,.014,.046),'glass',8,4)
    k.pose=presentation
    return k
