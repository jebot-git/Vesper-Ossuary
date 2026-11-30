"""Generate Vesper Ossuary's six palette-mesh props in an isolated Blender process.

Run `blender -b --factory-startup -P tools/build_props.py` from the repository.
Coordinates are metres. Profile parts are drawn in X/Z with their front at -Y.
"""
from math import cos, sin, tau
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from library.finish import legacy_uv, bind_atlas

import bpy
import bmesh
from mathutils import Vector


OUT = Path(__file__).resolve().parents[1] / "assets"
INK = '302938'
IRON = '555666'
STEEL = 'a5afb1'
PALE = 'e0d2ae'
GOLD = 'b08752'
BRONZE = '785a45'
CORD = '562f39'
BLOOD = 'a63f4b'
GLASS = '47837e'
GLOW = 'ffc87e'
STONE = '6d626c'
LIMESTONE = 'aea199'


class Shape:
    def __init__(self):
        self.verts = []
        self.faces = []
        self.colors = []

    def add(self, vertices, faces, colors):
        offset = len(self.verts)
        self.verts.extend(vertices)
        self.faces.extend(tuple(v + offset for v in face) for face in faces)
        self.colors.extend(colors)

    def profile(self, contour, y, depth, color, edge=None):
        """Extrude a closed X/Z silhouette toward +Y."""
        count = len(contour)
        vertices = [(x, plane, z) for plane in (y, y + depth) for x, z in contour]
        faces = [tuple(range(count)), tuple(reversed(range(count, 2 * count)))]
        for i in range(count):
            j = (i + 1) % count
            faces.append((i, j, j + count, i + count))
        self.add(vertices, faces, [color, color] + [edge or color] * count)

    def lathe(self, rings, colors, sides=8, xy=(0, 0), aspect=1):
        """Turn a stack of (height, radius) rings. Each band has its own color."""
        vertices = [(xy[0] + radius * cos(tau*i/sides),
                     xy[1] + radius * sin(tau*i/sides) * aspect, z)
                    for z, radius in rings for i in range(sides)]
        faces = [tuple(reversed(range(sides)))]
        bands = [colors[0]]
        for k, color in enumerate(colors):
            for i in range(sides):
                j = (i + 1) % sides
                faces.append((k*sides+i, k*sides+j, (k+1)*sides+j, (k+1)*sides+i))
                bands.append(color)
        faces.append(tuple(range(len(vertices) - sides, len(vertices))))
        bands.append(colors[-1])
        self.add(vertices, faces, bands)

    def pipe(self, path, radius, color, sides=6):
        """Stroke an open or closed planar X/Z path with a faceted tube."""
        points = [Vector(p) for p in path]
        closed = (points[0] - points[-1]).length < 1e-7
        if closed:
            points.pop()
        verts = []
        for i, p in enumerate(points):
            prev = points[i-1] if i or closed else p
            nxt = points[(i+1) % len(points)] if i+1 < len(points) or closed else p
            tangent = ((p-prev).normalized() + (nxt-p).normalized()).normalized()
            right = tangent.cross(Vector((0, 1, 0))).normalized()
            axis = right.cross(tangent).normalized()
            for j in range(sides):
                a = tau*j/sides
                verts.append(tuple(p + radius * (right*cos(a) + axis*sin(a))))
        faces = []
        for i in range(len(points) if closed else len(points)-1):
            nxt = (i+1) % len(points)
            for j in range(sides):
                k = (j+1) % sides
                faces.append((i*sides+j, i*sides+k, nxt*sides+k, nxt*sides+j))
        if not closed:
            faces.extend((tuple(reversed(range(sides))), tuple(range(len(verts)-sides, len(verts)))))
        self.add(verts, faces, [color] * len(faces))

    def export(self, name, cap, forward=False):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh = bpy.data.meshes.new(name)
        coords = self.verts
        if forward:
            # Tilt the upright fork toward Blender +Y (glTF -Z) around its grip.
            coords = [(x, 0.6*y+0.8*z, -0.8*y+0.6*z) for x, y, z in coords]
        mesh.from_pydata(coords, [], self.faces)
        mesh.update()
        colors = mesh.color_attributes.new(name='Palette', type='BYTE_COLOR', domain='CORNER')
        for poly, swatch in zip(mesh.polygons, self.colors, strict=True):
            rgba = [int(swatch[i:i+2], 16)/255 for i in (0, 2, 4)] + [1.0]
            for i in poly.loop_indices:
                colors.data[i].color_srgb = rgba
        bm = bmesh.new()
        bm.from_mesh(mesh)
        bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
        bm.to_mesh(mesh)
        bm.free()
        mesh.calc_loop_triangles()
        count = len(mesh.loop_triangles)
        assert count <= cap, (name, count, cap)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        material = bpy.data.materials.new('Vesper palette')
        material.use_nodes = True
        shader = next(n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        color = material.node_tree.nodes.new('ShaderNodeVertexColor')
        color.layer_name = 'Palette'
        material.node_tree.links.new(color.outputs['Color'], shader.inputs['Base Color'])
        shader.inputs['Roughness'].default_value = 0.79
        mesh.materials.append(material)
        legacy_uv(mesh, name)
        if name=='vesper_tollfork':
            from library.bake import animate
            from library.kit import Kit
            kit=Kit()
            kit.part('Grip',(0,0,0))
            kit.part('IvoryClapper',(0,.8*.19,.6*.19),'Grip')
            kit.weapon_motion={'IvoryClapper':((0,9.6,-12.8),(0,0,0))}
            kit.ranged=False
            kit.weights=['IvoryClapper' if self.clapper_start<=i<self.clapper_end else 'Grip'
                         for i in range(len(mesh.vertices))]
            animate(obj,kit,name)
        bpy.ops.export_scene.gltf(filepath=str(OUT / f'{name}.glb'), export_format='GLB',
                                  export_texcoords=True, export_tangents=False,
                                  export_animations=name=='vesper_tollfork', export_animation_mode='ACTIONS',
                                  export_frame_range=False, export_cameras=False, export_lights=False)
        bind_atlas(OUT / f'{name}.glb')
        print(f'{name}: {count}/{cap} triangles')


def tollfork():
    s = Shape()
    # A bifurcated tuning iron, with a hanging ivory clapper trapped in the fork.
    s.lathe([(-.155,.017),(-.142,.036),(-.119,.027),(-.1,.018),(.09,.019),(.11,.034),(.134,.027)],
            [BRONZE,GOLD,IRON,CORD,GOLD,BRONZE])
    for z, swell in [(-.073,.020),(-.039,.022),(-.005,.023),(.029,.022),(.063,.021)]:
        s.lathe([(z,.019),(z+.009,swell),(z+.018,swell*.96),(z+.021,.019)],
                [CORD,BRONZE,CORD],sides=10,aspect=.94)
    s.profile([(-.025,.12),(-.088,.20),(-.103,.34),(-.079,.57),(-.044,.64),(-.043,.53),(-.057,.36),(-.049,.245),(0,.192),(.049,.245),(.057,.36),(.043,.50),(.046,.574),(.081,.523),(.102,.34),(.088,.20),(.025,.12)],
              -.013,.026,IRON,INK)
    for side, tip in [(-1,.626),(1,.565)]:
        s.profile([(side*.075,.235),(side*.091,.337),(side*.075,(tip+.50)/2),
                   (side*.046,tip),(side*.06,.505),(side*.074,.338)],-.014,.0012,STEEL)
        # Copper score marks seat in the broad root of each tuning tine.
        for i in range(3):
            h=.247+i*.019
            x=.073+i*.002
            s.profile([(side*(x-.011),h),(side*(x+.008),h+.008),
                       (side*(x+.008),h+.012),(side*(x-.011),h+.004)],
                      -.015,.003,GOLD,BRONZE)
    s.clapper_start=len(s.verts)
    s.pipe([(0,0,.19),(0,0,.32)],.007,GOLD)
    s.lathe([(.30,.009),(.314,.012),(.336,.023),(.342,.025),(.359,.016),(.382,.008)],
            [BRONZE,PALE,GOLD,PALE,BRONZE], sides=8)
    s.clapper_end=len(s.verts)
    s.profile([(-.054,.105),(-.081,.111),(-.093,.134),(-.06,.126),(0,.146),(.06,.126),(.093,.134),(.081,.111),(.054,.105),(0,.115)],-.019,.038,GOLD,BRONZE)
    s.export('vesper_tollfork',1000,forward=True)


def phial():
    s = Shape()
    # Pear-shaped opalescent bottle with a wide fluted stopper and enamel tear.
    s.lathe([(0,.026),(.018,.045),(.058,.055),(.095,.048),(.12,.021),(.137,.017),(.145,.023),(.154,.022)],
            [BRONZE,GLASS,GLASS,GLASS,GLASS,GOLD,GOLD], sides=8, aspect=.74)
    s.lathe([(.146,.014),(.16,.018),(.17,.028),(.189,.019)], [CORD,BRONZE,GOLD], sides=8, aspect=.75)
    s.profile([(0,.09),(.014,.067),(.012,.051),(0,.043),(-.012,.051),(-.014,.067)],-.042,.009,GOLD)
    s.profile([(0,.079),(.007,.061),(0,.052),(-.007,.061)],-.043,.002,BLOOD)
    for z,r in ((.028,.047),(.047,.052),(.067,.053),(.086,.050)):
        s.pipe([(.020,-.74*(r*r-.020**2)**.5,z),
                (.028,-.74*(r*r-.028**2)**.5,z)],.0016,PALE,4)
    s.lathe([(.135,.018),(.139,.020),(.141,.018)], [BRONZE,GOLD], sides=8, aspect=.74)
    s.export('mercy_phial',500)


def key():
    s = Shape()
    # The bow is a real pierced lancet. Two asymmetric ward teeth read in profile.
    s.pipe([(-.026,0,.108),(-.035,0,.137),(-.027,0,.151),(0,0,.176),(.027,0,.151),(.035,0,.137),(.026,0,.108),(0,0,.091),(-.026,0,.108)],.006,GOLD)
    s.lathe([(0,.007),(.012,.009),(.014,.006),(.081,.006),(.084,.011),(.091,.011),(.097,.007)],
            [BRONZE,GOLD,BRONZE,GOLD,GOLD,BRONZE], sides=6)
    s.profile([(.001,.009),(.028,.009),(.028,.017),(.021,.017),(.021,.024),(.033,.024),(.033,.033),(.001,.033)],-.004,.008,GOLD,BRONZE)
    s.profile([(0,.108),(.009,.13),(0,.142),(-.009,.13)],-.003,.006,GLASS)
    s.pipe([(0,0,.136),(0,0,.169)],.0027,BRONZE,4)
    s.export('lancet_key',500)


def ledger():
    s = Shape()
    # A thick pocket register with worn corner shoes and an external wax closure.
    def board(w,h,y,d,c):
        c1=.008
        s.profile([(-w+c1,0),(w-c1,0),(w,c1),(w,h-c1),(w-c1,h),(-w+c1,h),(-w,h-c1),(-w,c1)],y,d,c)
    board(.065,.169,.014,.006,CORD)
    board(.062,.165,-.014,.028,PALE)
    board(.065,.169,-.020,.006,CORD)
    for x,z,dx,dz in [(-.061,.004,1,1),(.061,.004,-1,1),(-.061,.165,1,-1),(.061,.165,-1,-1)]:
        s.profile([(x,z),(x+dx*.025,z),(x+dx*.009,z+dz*.011),(x,z+dz*.026)],-.022,.003,GOLD)
    s.profile([(-.059,.002),(-.049,.002),(-.049,.167),(-.059,.167)],-.021,.042,BRONZE)
    s.profile([(-.012,.092),(0,.128),(.012,.092),(.005,.068),(0,.060),(-.005,.068)],-.022,.004,PALE)
    s.profile([(.016,.075),(.063,.075),(.063,.09),(.016,.09)],-.023,.044,BRONZE)
    s.profile([(.014,.068),(.026,.07),(.032,.08),(.027,.093),(.014,.096),(.006,.089),(.005,.077)],-.026,.005,BLOOD)
    s.export('wake_register',500)


def arch():
    s = Shape()
    for sign in (-1,1):
        cx = .844*sign
        s.lathe([(0,.156),(.09,.156),(.12,.135),(.16,.117),(.21,.117),(.24,.093),(1.45,.093),(1.49,.125),(1.55,.125),(1.59,.155)],
                [STONE,LIMESTONE,STONE,LIMESTONE,STONE,STONE,LIMESTONE,STONE,LIMESTONE],sides=8,xy=(cx,0))
        for xoff in [-.042,.042]:
            s.pipe([(cx+xoff,-.067,.21),(cx+xoff,-.067,1.47)],.029,LIMESTONE)
        outside=[(.996,1.56),(.96,1.86),(.80,2.13),(.52,2.39),(.22,2.58),(0,2.76)]
        inside=[(.705,1.56),(.687,1.71),(.56,1.96),(.35,2.17),(.13,2.33),(0,2.48)]
        for i in range(len(outside)-1):
            corners=[outside[i],outside[i+1],inside[i+1],inside[i]]
            s.profile([(x*sign,z) for x,z in corners],-.11,.22, [STONE,LIMESTONE,STONE,LIMESTONE,STONE][i],STONE)
        s.pipe([(x*sign,-.12,z) for x,z in inside],.027,GOLD,5)
        # Pierced tracery in each spandrel.
        s.pipe([(sign*.79,-.018,1.65),(sign*.89,-.018,1.81),(sign*.78,-.018,2.03)],.014,IRON,5)
    s.profile([(-.10,2.54),(0,2.39),(.10,2.54),(.075,2.69),(0,2.77),(-.075,2.69)],-.135,.269,BRONZE)
    s.profile([(0,2.48),(.036,2.57),(0,2.70),(-.036,2.57)],-.137,.003,GOLD)
    s.export('vigil_arch',800)


def sconce():
    s=Shape()
    s.profile([(0,-.28),(-.12,-.08),(-.106,.15),(0,.32),(.106,.15),(.12,-.08)],-.038,.038,IRON,INK)
    s.profile([(0,-.225),(-.087,-.065),(-.075,.13),(0,.246),(.075,.13),(.087,-.065)],-.043,.005,BRONZE)
    for side,height in [(-1,.115),(1,.19)]:
        # Two splayed cast arms framed against a dark backplate.
        s.pipe([(0,-.046,-.16),(side*.069,-.119,-.14),(side*.143,-.163,-.042),
                (side*.143,-.168,.01)],.019,IRON)
        xy=(side*.143,-.168)
        s.lathe([(-.014,.017),(.012,.044),(.023,.045),(.019+.014,.018)], [BRONZE,GOLD,BRONZE], xy=xy)
        s.lathe([(.025,.017),(height,.018),(height+.008,.013)], [PALE,PALE],xy=xy)
        s.lathe([(height+.005,.005),(height+.024,.012),(height+.052,.001)], [GLOW,GLOW],sides=5,xy=xy)
    s.profile([(0,-.088),(-.022,.004),(0,.105),(.022,.004)],-.049,.007,GLASS)
    s.export('ward_sconce',800)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    for build in (tollfork, phial, key, ledger, arch, sconce):
        build()
