"""Build the Vesper deep-ward trail sack and its two 512px texture maps."""
from math import cos, pi, sin
from pathlib import Path
import sys

ROOT=Path(__file__).resolve().parents[1]
TILES={'lining':(0,0,256,320),'canvas':(256,0,512,192),'leather':(256,192,384,320),
       'webbing':(384,192,512,320),'vellum':(0,320,256,448),'brass':(256,320,384,448),
       'patch':(384,320,512,448),'folio_edge':(0,448,64,512),'cuff':(64,448,256,512),'back_pad':(256,448,512,512)}
PALETTE={'lining':(118,101,74),'canvas':(119,123,82),'leather':(113,69,43),'webbing':(79,67,46),
         'vellum':(212,181,125),'brass':(192,145,77),'patch':(152,127,83),
         'folio_edge':(143,110,87),'cuff':(153,146,107),'back_pad':(105,108,72)}
PAD=7


def maps():
    import numpy as np
    from PIL import Image, ImageDraw
    rng=np.random.default_rng(34706)
    colour=Image.new('RGB',(512,512))
    orm=Image.new('RGB',(512,512),(255,217,0))
    for name,(x0,y0,x1,y1) in TILES.items():
        w,h=x1-x0-2*PAD,y1-y0-2*PAD
        y,x=np.mgrid[:h,:w]
        coarse=Image.fromarray(rng.integers(0,255,(6,8),dtype=np.uint8)).resize((w,h),Image.Resampling.BICUBIC)
        variation=(np.asarray(coarse)/255.-.5)*28+rng.normal(0,3,(h,w))
        if name=='vellum':
            dist=np.minimum(np.minimum(x,w-1-x),np.minimum(y,h-1-y))
            variation-=24*np.exp(-dist/6)+9*np.exp(-abs(x-.47*w)/1.8)
        elif name in ('leather','brass'):
            variation+=3.3*np.sin(x*.32+.7*np.sin(y*.33))+2*np.sin(.66*y+x*.6)
        else:
            variation+=5*((x//2%2)*2-1)+4*((y//2%2)*2-1)+2.4*np.cos((x-y)*1.52)
        rgb=np.clip(np.array(PALETTE[name])+variation[:,:,None],0,255).astype(np.uint8)
        tile=Image.fromarray(rgb)
        d=ImageDraw.Draw(tile)
        def stitch_line(a,b,n,ink):
            for i in range(n):
                def point(t):return tuple(round(a[k]+(b[k]-a[k])*t/n) for k in (0,1))
                d.line([point(i+.10),point(i+.66)],fill=ink,width=1)
        if name=='lining':
            # Real textile structure: selvage, handsewn repair and crossed bar tacks.
            for margin in (3,8):
                d.rounded_rectangle((margin,margin,w-1-margin,h-1-margin),radius=13,
                                    outline=(83,70,50) if margin==3 else (151,126,87),width=1)
            for xx in (14,w-15):
                stitch_line((xx,12),(xx,h-13),44,(174,144,94))
            patch=[(19,h-79),(73,h-85),(86,h-44),(28,h-35)]
            d.polygon(patch,fill=(136,108,71))
            for i,p in enumerate(patch):
                stitch_line(p,patch[(i+1)%4],9,(197,162,105))
            for i in range(5):
                xh=33+5*i
                d.line((xh,h-63,xh+5,h-54),fill=(76,59,44),width=2)
            # Crescent abrasion above the bottom fold and slanted woven stripes.
            for row in (31,33,h-21):
                d.line((17,row,w-19,row+1),fill=(103,88,65))
        elif name=='back_pad':
            for start in range(-h*2,w+h*2,38):
                for sign in (-1,1):
                    d.line((start,0,start+sign*h*2,h),fill=(84,85,55))
                    stitch_line((start+1,0),(start+sign*h*2+1,h),14,(150,141,94))
        elif name=='cuff':
            # Radial pinches in a turned canvas rim, strongest near the drawcord.
            warp=x/w+.075*np.sin(y*.17)+.022*np.cos(y*.43)
            shade=10*np.cos(warp*13)-17*np.exp(-((warp-.26)/.065)**2)-12*np.exp(-((warp-.79)/.055)**2)
            tile=Image.fromarray(np.clip(rgb.astype(float)+shade[:,:,None],0,255).astype(np.uint8))
            d=ImageDraw.Draw(tile)
            stitch_line((w-8,0),(w-9,h),11,(207,190,139))
        elif name=='canvas':
            for off in (10,13,w-15):
                stitch_line((off,3),(off,h-4),20,(185,167,117))
            for _ in range(23):
                a,b=int(rng.integers(w)),int(rng.integers(h))
                d.line((a,b,a+4,b+1),fill=(151,149,103))
        elif name in ('leather','webbing'):
            for xx in (2,w-3):
                d.line((xx,0,xx,h),fill=(74,51,34))
            for xx in (5,w-6):
                stitch_line((xx,1),(xx,h-2),max(4,h//6),(196,152,93))
            if name!='webbing':
                for _ in range(21):
                    a,b=int(rng.integers(w)),int(rng.integers(h))
                    d.line((a,b,a+3,b-2),fill=(149,97,57))
        elif name=='patch':
            pts=[(w*.5,h*.08),(w*.85,h*.24),(w*.78,h*.65),(w*.5,h*.90),(w*.22,h*.65),(w*.15,h*.24)]
            d.polygon(pts,fill=(85,66,43),outline=(211,177,117),width=3)
            # A ward lantern sewn in brass thread.
            d.line([(w*.49,h*.19),(w*.38,h*.32),(w*.61,h*.32),(w*.49,h*.19)],fill=(218,179,109),width=3)
            d.polygon([(w*.34,h*.37),(w*.66,h*.37),(w*.61,h*.64),(w*.49,h*.75),(w*.39,h*.64)],
                      outline=(232,195,119),width=4)
            d.line((w*.50,h*.40,w*.50,h*.63),fill=(230,162,81),width=4)
        colour.paste(Image.fromarray(np.pad(np.asarray(tile),((PAD,PAD),(PAD,PAD),(0,0)),mode='edge')),(x0,y0))
        rough,metal=(119,190) if name=='brass' else ((181,0) if name in ('leather',) else (229,0))
        orm.paste((255,rough,metal),(x0,y0,x1,y1))
    for suffix,texture in [('detail',colour),('orm',orm)]:
        texture.save(ROOT/'textures'/f'trail_sack_{suffix}.png')


def build_mesh():
    import bpy,json,struct
    from mathutils import Vector
    bpy.ops.wm.read_factory_settings(use_empty=True)
    vertices=[]; faces=[]; materials=[]; coords=[]
    quad_uv=[(0,0),(1,0),(1,1),(0,1)]
    def polygon(points,swatch,uv=None):
        off=len(vertices)
        vertices.extend((x,-z,y) for x,y,z in points)
        faces.append(tuple(range(off,off+len(points))))
        materials.append(swatch)
        coords.append(uv if uv is not None else quad_uv)
    def perimeter(cx,cy,z,w,h,r):
        # A broad rounded bottom and taller, tapering conservatory-arch shoulders.
        outline=[(-w+r,-h),(w-r,-h),(w,-h+r),(w,h-r*1.6),
                 (w-r*.4,h-r*.6),(w-r*1.6,h),(-w+r*1.6,h),(-w+r*.4,h-r*.6),(-w,h-r*1.6),(-w,-h+r)]
        return [(cx+x,cy+y,z) for x,y in outline]
    def cap(ring,swatch):
        minx=min(p[0] for p in ring);maxx=max(p[0] for p in ring)
        miny=min(p[1] for p in ring);maxy=max(p[1] for p in ring)
        polygon(ring,swatch,[((x-minx)/(maxx-minx),(y-miny)/(maxy-miny)) for x,y,z in ring])
    def join(a,b,swatch):
        for i in range(len(a)):
            j=(i+1)%len(a)
            polygon([a[j],a[i],b[i],b[j]],swatch,[(0,1),(0,0),(1,0),(1,1)])
    def slouch(ring):
        out=[]
        for i,a in enumerate(ring):
            b=ring[(i+1)%len(ring)]
            out.append(a)
            if i in (0,2,5,8):
                dx,dy={0:(.003,-.008),2:(.008,.014),5:(.003,-.006),8:(-.005,.010)}[i]
                out.append(((a[0]+b[0])*.5+dx,(a[1]+b[1])*.5+dy,a[2]))
        return out
    def crease(ring,amount):
        # Distinct pinch points gather the cloth around the exterior tie-downs.
        offsets=[(-.007,.001,.005),(.005,-.005,.001),(.006,.004,-.008),
                 (.002,-.002,-.004),(.009,.008,.009),(-.004,.011,-.007),
                 (.005,-.003,.008),(-.002,-.009,-.006),(.001,.002,.013),
                 (-.006,.008,-.006),(-.007,-.002,.009),(.004,.005,-.003),
                 (-.009,-.012,.010),(.002,.006,-.007)]
        return [tuple(p[i]+o[i]*amount for i in range(3)) for p,o in zip(ring,offsets,strict=True)]
    def body(specs,mats,soft=False):
        rings=[perimeter(*spec) for spec in specs]
        if soft:
            # The packed roll bows the side seams out; the rim sags under its handle.
            # Keep these breakpoints through the throat so the gussets remain sewn shut.
            rings=[slouch(r) for r in rings]
            # The taut harness keeps the rear stable while the open mouth gathers.
            for layer,ring in enumerate(rings[:3]):
                rings[layer]=crease(ring,[1.,.8,.32][layer])
        for a,b,mat in zip(rings,rings[1:],mats):join(a,b,mat)
        cap(rings[-1][::-1],'back_pad' if soft else 'canvas')
        return rings[0]
    def sweep(path,width,depth,mat):
        # Bent strips and tube bars have a rectangular section and continuous UVs.
        pts=[Vector(v) for v in path];w=Vector(width);d=Vector(depth)
        rings=[[tuple(p+sw*w+sd*d) for sw,sd in ((-1,-1),(1,-1),(1,1),(-1,1))] for p in pts]
        for seg,(a,b) in enumerate(zip(rings,rings[1:])):
            for i in range(4):
                j=(i+1)%4
                polygon([a[i],a[j],b[j],b[i]],mat,[(0,seg/(len(rings)-1)),(1,seg/(len(rings)-1)),
                        (1,(seg+1)/(len(rings)-1)),(0,(seg+1)/(len(rings)-1))])
        polygon(rings[0][::-1],mat);polygon(rings[-1],mat)
    def buckle(cx,cy,z,w=.012,h=.010):
        frame=perimeter(cx,cy,z,w,h,.003)
        hole=perimeter(cx,cy,z,w-.0027,h-.0027,.0015)
        frame=[p for i,p in enumerate(frame) if i not in (4,7)]
        hole=[p for i,p in enumerate(hole) if i not in (4,7)]
        join(hole,frame,'brass')
        back=[(x,y,z-.003) for x,y,z in frame]
        join(frame,back,'brass')
        polygon([(cx-.0014,cy-h+.001,z+.001),(cx+.0014,cy-h+.001,z+.001),
                 (cx+.002,cy+.004,z+.002),(cx,cy+.003,z+.002)],'brass')
    def map_leaf():
        # A level writing field on the front; a dog-ear and folded returns
        # break the outline outside the dynamically inked map area.
        outline=[(-.158,.192),(-.121,.190),(-.072,.194),(-.066,.190),
                 (.042,.193),(.102,.190),(.151,.196),(.158,.221),(.156,.313),
                 (.143,.330),(.044,.332),(.021,.328),(-.093,.333),(-.155,.328)]
        front=[(x,y,.012) for x,y in outline]
        rear=[(x,y-.002,.006) for x,y in outline]
        uv=lambda p:((p[0]+.16)/.32,(p[1]-.188)/.148)
        centre=(0,.260,.012)
        for i,a in enumerate(front):
            j=(i+1)%len(front)
            polygon([centre,a,front[j]],'vellum',[uv(centre),uv(a),uv(front[j])])
            polygon([a,rear[i],rear[j],front[j]],'folio_edge')
            polygon([(0,.258,.006),rear[j],rear[i]],'vellum',[uv(centre),uv(front[j]),uv(a)])
        polygon([(.156,.313,.012),(.143,.330,.012),(.140,.314,.017)],'vellum',[(1,0),(0,1),(0,0)])
        for sign in (-1,1):
            x=sign*.138
            sweep([(x,.153,-.018),(x,.188,0),(x,.204,.015)],
                  (.006,0,0),(0,0,.002),'leather')
            buckle(x,.204,.020,.008,.005)

    cy=-.047
    front=body([(0,cy,.030,.153,.214,.022),(0,cy,.020,.166,.220,.034),
                (0,cy-.003,-.030,.176,.229,.044),(.004,cy-.012,-.094,.168,.224,.050),
                (.004,cy-.009,-.132,.144,.193,.047),(.003,cy-.006,-.146,.110,.154,.061)],
                ['cuff','canvas','canvas','canvas','canvas'],True)
    throat=slouch(perimeter(0,cy,.025,.140,.199,.016))
    lip=slouch(perimeter(0,cy,.015,.136,.194,.017))
    lining=slouch(perimeter(0,cy,-.004,.134,.188,.017))
    throat=crease(throat,.62)
    lip=crease(lip,.30)
    join(throat,front,'cuff');join(lip,throat,'canvas');join(lining,lip,'cuff');cap(lining,'lining')
    # An opened drawcord collar flops outward over the mouth. The broad shade
    # breaks across its peaks are modeled into the cloth at hand scale.
    def folded_strip(top,fold,edge):
        for upper,lower,material in ((top,fold,'canvas'),(fold,edge,'cuff')):
            for i in range(len(top)-1):
                p=[upper[i],lower[i],lower[i+1],upper[i+1]]
                polygon(p,material,[(0,0),(1,0),(1,1),(0,1)])
    xs=[-.151,-.113,-.072,-.035,.010,.057,.098,.147]
    folded_strip([(x,y,z) for x,y,z in zip(xs,[.146,.151,.165,.160,.161,.154,.150,.147],
                                              [.020,.028,.024,.020,.022,.025,.026,.013])],
                 [(x,y,z) for x,y,z in zip(xs,[.135,.151,.148,.144,.151,.147,.145,.135],
                                              [.039,.052,.041,.051,.035,.049,.034,.036])],
                 [(x,y,z) for x,y,z in zip(xs,[.123,.142,.138,.131,.145,.134,.137,.126],
                                              [.029,.048,.038,.042,.033,.044,.031,.028])])
    for sign in (-1,1):
        ys=[.136,.095,.046,-.011,-.061,-.100]
        folded_strip([(sign*.158,y,.023) for y in ys],
                     [(sign*x,y,z) for x,y,z in zip([.162,.176,.163,.170,.164,.160],ys,
                                                    [.035,.047,.037,.039,.043,.028])],
                     [(sign*x,y-.009,z) for x,y,z in zip([.151,.153,.140,.145,.155,.158],ys,
                                                        [.049,.044,.035,.042,.033,.024])])
    # Lower weather boot follows the rounded belly and wraps both side gussets.
    shell=[(-.160,-.200,.026),(-.152,-.237,.028),(-.125,-.258,.028),(0,-.264,.027),
           (.125,-.258,.028),(.152,-.237,.028),(.160,-.200,.026)]
    for i,(a,b) in enumerate(zip(shell,shell[1:])):
        bottom=max(-.277,min(a[1],b[1])-.012)
        polygon([a,b,(b[0]*1.035,bottom,-.046),(a[0]*1.035,bottom,-.046)],'leather')
        polygon([(a[0]*1.035,bottom,-.046),(b[0]*1.035,bottom,-.046),
                 (b[0]*.88,bottom+.014,-.124),(a[0]*.88,bottom+.014,-.124)],'leather')
    # Shoulder harness arcs away from the back with a real gap behind each strap.
    for sign in (-1,1):
        sweep([(sign*.085,.145,-.117),(sign*.097,.135,-.170),(sign*.119,.075,-.207),
               (sign*.107,-.031,-.221),(sign*.120,-.125,-.202),(sign*.137,-.190,-.117)],
              (.018,0,0),(0,0,.0048),'webbing')
        sweep([(sign*.087,.131,-.120),(sign*.096,.174,-.077),(sign*.137,.177,-.044),
               (sign*.142,.156,.006),(sign*.148,.103,.018)],
              (.010,0,0),(0,0,.003),'leather')
        buckle(sign*.148,.118,.025)
    # Gusseted side pockets: inner panels meet the sack side and the top is
    # intentionally open along +Y (up in this authoring frame). The front
    # lining and all 24 inventory cells remain inside |X| < .12.
    for sign in (-1,1):
        inner,outer=sign*.157,sign*.207
        bottom,top=-.198,-.045
        back,face=-.105,.008
        polygon([(inner,bottom,back),(outer,bottom,back),(outer,top,back),(inner,top,back)],'canvas')
        polygon([(inner,bottom,face),(inner,top,face),(outer,top,face),(outer,bottom,face)],'leather')
        polygon([(outer,bottom,back),(outer,bottom,face),(outer,top,face),(outer,top,back)],'canvas')
        polygon([(inner,bottom,back),(inner,bottom,face),(outer,bottom,face),(outer,bottom,back)],'leather')
        # A narrow folded rim exposes a real opening, rather than a lid plane.
        inset=sign*.006
        polygon([(inner,top,face),(outer,top,face),(outer-inset,top-.004,face-.006),(inner+inset,top-.004,face-.006)],'leather')
        polygon([(outer,top,face),(outer,top,back),(outer-inset,top-.004,back+.006),(outer-inset,top-.004,face-.006)],'leather')
        polygon([(outer,top,back),(inner,top,back),(inner+inset,top-.004,back+.006),(outer-inset,top-.004,back+.006)],'leather')
        # Thin seam welts visibly attach the pocket edges to the side gusset.
        for y in (bottom+.009,top-.012):
            polygon([(inner,y,face+.001),(outer,y,face+.001),(outer,y+.003,face+.001),(inner,y+.003,face+.001)],'webbing')
        polygon([(inner,bottom,face+.002),(inner,top,face+.002),(inner+sign*.004,top,face+.002),(inner+sign*.004,bottom,face+.002)],'webbing')
    # Leather bottom slings and their loose, pierced tongues continue below the boots.
    for x in (-.085,.087):
        sweep([(x,-.235,.033),(x,-.257,.031),(x,-.276,-.009),(x,-.279,-.048),
               (x,-.263,-.101),(x,-.222,-.138),(x,-.168,-.149)],
              (.0075,0,0),(0,.0017,.002),'leather')
        buckle(x,-.246,.038,.011,.008)
        back_patch=perimeter(x,-.155,-.148,.022,.017,.007)
        cap(back_patch[::-1],'leather')
    map_leaf()
    # Knotted carry loop arches toward the hand target at (0,.177,0).
    sweep([(-.065,.143,-.007),(-.058,.169,-.002),(-.036,.182,.005),
           (.034,.182,.005),(.056,.170,-.002),(.065,.143,-.007)],
           (0,0,.007),(0,.005,0),'leather')
    # Stitched maker's badge on the exposed lower gusset.
    patch=perimeter(.052,-.240,.031,.026,.012,.003)
    cap(patch,'patch')
    mesh=bpy.data.meshes.new('Trail sack')
    mesh.from_pydata(vertices,[],faces);mesh.update()
    obj=bpy.data.objects.new('Deep-ward trail sack',mesh);bpy.context.collection.objects.link(obj)
    uv_layer=mesh.uv_layers.new(name='Trail sack atlas')
    tint=mesh.color_attributes.new(name='Baked daylight',type='BYTE_COLOR',domain='CORNER')
    light=Vector((-.38,-.69,.62)).normalized()
    for face,mat,uvs in zip(mesh.polygons,materials,coords,strict=True):
        x0,y0,x1,y1=TILES[mat]
        shade=.79+.21*max(-.7,face.normal.dot(light)) if mat!='lining' else 1.
        for i,(u,v) in zip(face.loop_indices,uvs,strict=True):
            x=x0+PAD+.5+u*(x1-x0-2*PAD-1)
            y=y0+PAD+.5+(1-v)*(y1-y0-2*PAD-1)
            uv_layer.data[i].uv=(x/512,1-y/512)
            tint.data[i].color=(shade,shade,shade,1.)
    m=bpy.data.materials.new('Trail sack woven atlas');m.use_nodes=True
    vc=m.node_tree.nodes.new('ShaderNodeVertexColor');vc.layer_name=tint.name
    m.node_tree.links.new(vc.outputs['Color'],m.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
    mesh.materials.append(m)
    path=ROOT/'player/trail-sack.glb'
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',export_animations=False)
    raw=path.read_bytes();length,=struct.unpack_from('<I',raw,12);doc=json.loads(raw[20:20+length])
    pbr=doc['materials'][0]
    pbr['doubleSided']=True
    pbr['pbrMetallicRoughness']={'baseColorTexture':{'index':0},'metallicRoughnessTexture':{'index':1},'metallicFactor':1.,'roughnessFactor':1.}
    doc['images']=[{'uri':f'../textures/trail_sack_{k}.png'} for k in ('detail','orm')]
    doc['textures']=[{'source':i,'sampler':0} for i in (0,1)]
    doc['samplers']=[{'magFilter':9729,'minFilter':9987,'wrapS':33071,'wrapT':33071}]
    blob=json.dumps(doc,separators=(',',':')).encode();blob+=b' '*(-len(blob)%4)
    chunks=struct.pack('<I4s',len(blob),b'JSON')+blob+raw[20+length:]
    path.write_bytes(struct.pack('<4sII',b'glTF',2,len(chunks)+12)+chunks)
    mesh.calc_loop_triangles()
    # Cast along -Z in glTF: measure nearest actual surface at all 24 slot centres.
    from mathutils.bvhtree import BVHTree
    bvh=BVHTree.FromPolygons(vertices,faces)
    visible=[]
    for row in range(6):
        for col in range(4):
            # A four-centimetre square around each centre also stays clear.
            for dx in (-.020,0.,.020):
                for dy in (-.020,0.,.020):
                    p,_,face,_=bvh.ray_cast(((col-1.5)*.066+dx,-1,.105-row*.061+dy),(0,1,0),2.)
                    assert p is not None and materials[face]=='lining', (row,col,dx,dy)
                    visible.append(-p.y)
    assert max(visible)<.008 and len(mesh.loop_triangles)<=1500
    print(f'{path.name}: {len(mesh.loop_triangles)} triangles, 24 exposed lining cells, nearest depth {max(visible):.3f} m')


if __name__=='__main__':
    if 'bpy' in sys.modules:
        build_mesh()
    else:
        import subprocess
        maps()
        subprocess.run(['blender','-b','--factory-startup','--python-exit-code','1','-P',str(Path(__file__).resolve())],check=True)
