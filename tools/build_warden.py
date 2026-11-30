"""Bake the Vesper infirmary warden. Run with blender -b -P tools/build_warden.py."""

import json
from math import cos, pi, radians, sin
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from library.finish import legacy_uv, bind_atlas
from library.combat_motion import bake_combat

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 30
TAU = 2 * pi
palette = {
    "coat": (0.086, 0.059, 0.086),
    "lining": (0.19, 0.025, 0.042),
    "leather": (0.065, 0.034, 0.028),
    "parchment": (0.56, 0.39, 0.24),
    "gold": (0.64, 0.32, 0.087),
    "bronze": (0.29, 0.14, 0.061),
    "patina": (0.092, 0.22, 0.19),
    "ash": (0.49, 0.43, 0.34),
    "iron": (0.072, 0.078, 0.09),
    "scarlet": (0.55, 0.046, 0.033),
    "shadow": (0.022, 0.018, 0.025),
    "larynx": (0.34, 0.050, 0.068),
    "sinew": (0.36, 0.19, 0.15),
}
verts, faces, colors, weights = [], [], [], []


def face(indices, hue, tint=1):
    faces.append(tuple(indices))
    colors.append(tuple(min(1.0, v * tint) for v in palette[hue]) + (1.0,))


def rings(joint, sections, sides, hues, *, pleat=0, tatter=0):
    """Closed fitted profiles. Progress bottom to top, twisting alternate hem points."""
    start = len(verts)
    for level, (x, y, z, rx, ry) in enumerate(sections):
        for i in range(sides):
            a = TAU * i / sides
            r = 1 - (i % 2) * pleat
            dz = tatter * ((i * 7) % 5) / 4 if level == 0 else 0
            verts.append((x + rx * cos(a) * r, y + ry * sin(a) * r, z + dz))
            weights.append(joint)
    face(range(start + sides - 1, start - 1, -1), hues[0])
    for j in range(len(sections) - 1):
        for i in range(sides):
            base = start + j * sides
            k = (i + 1) % sides
            face(
                [base + i, base + k, base + k + sides, base + i + sides],
                hues[min(j, len(hues) - 1)],
                1 - 0.095 * ((i * 7 + j) % 3),
            )
    last = start + (len(sections) - 1) * sides
    face(range(last, last + sides), hues[-1])


def rod(joint, a, b, r1, r2, hue, sides=6):
    a, b = Vector(a), Vector(b)
    axis = (b - a).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    start = len(verts)
    for point, radius in [(a, r1), (b, r2)]:
        for i in range(sides):
            angle = TAU * i / sides
            verts.append(tuple(point + radius * (u * cos(angle) + v * sin(angle))))
            weights.append(joint)
    face(range(start + sides - 1, start - 1, -1), hue)
    for i in range(sides):
        k = (i + 1) % sides
        face([start + i, start + k, start + k + sides, start + i + sides], hue, 1 - 0.07 * (i % 3))
    face(range(start + sides, start + 2 * sides), hue)


def ribbon(joint, sections, hue, trim=False):
    """Double-faced hanging strip with a shallow center ridge and a stitched edge."""
    start = len(verts)
    for x, y, z, half in sections:
        for dx, dy in [
            (-half, 0),
            (-half * 0.82, -0.002),
            (0, -0.016),
            (half * 0.82, -0.002),
            (half, 0),
        ]:
            verts.append((x + dx, y + dy, z))
            weights.append(joint)
    for j in range(len(sections) - 1):
        for i in range(4):
            n = start + 5 * j + i
            face(
                [n + 5, n + 6, n + 1, n],
                "gold" if trim and i in (0, 3) else hue,
                0.85 if i < 2 else 1,
            )


# Pleated gorget below the suspended bell and an asymmetric epaulet.
rings(
    "Chest",
    [(0, 0, 1.657, 0.114, 0.099), (0, 0, 1.731, 0.091, 0.086), (0, -0.022, 1.807, 0.072, 0.073)],
    10,
    ["bronze", "shadow"],
)
rings(
    "Arm.L",
    [
        (0.286, -0.004, 1.438, 0.136, 0.136),
        (0.284, -0.002, 1.462, 0.147, 0.143),
        (0.271, 0.009, 1.529, 0.139, 0.13),
        (0.253, 0.017, 1.581, 0.098, 0.098),
        (0.244, 0.021, 1.597, 0.059, 0.056),
    ],
    10,
    ["gold", "patina", "patina", "bronze"],
    pleat=0.06,
)
# Bell cage and its suspended mask. The recessed face remains visible between ribs.
rings(
    "Head",
    [(0, -0.04, 1.74, 0.106, 0.10), (0, -0.05, 1.86, 0.135, 0.11), (0, -0.035, 2.04, 0.101, 0.105)],
    10,
    ["shadow"],
)
rings(
    "Head",
    [
        (0, -0.138, 1.77, 0.023, 0.031),
        (0, -0.15, 1.84, 0.075, 0.035),
        (0, -0.14, 1.93, 0.073, 0.034),
        (0, -0.12, 1.99, 0.041, 0.03),
    ],
    8,
    ["gold", "parchment", "bronze"],
)
rings(
    "Head",
    [
        (0, -0.037, 1.88, 0.239, 0.221),
        (0, -0.037, 1.907, 0.255, 0.23),
        (0, -0.028, 1.945, 0.232, 0.214),
        (0, -0.007, 2.008, 0.169, 0.158),
        (0, 0.016, 2.146, 0.115, 0.118),
        (0, 0.025, 2.192, 0.074, 0.079),
        (0, 0.025, 2.206, 0.045, 0.05),
    ],
    16,
    ["gold", "bronze", "gold", "bronze", "patina", "gold"],
)
for i in range(8):
    a = TAU * i / 8
    x, y = cos(a), sin(a)
    rod(
        "Head",
        (0.202 * x, -0.036 + 0.18 * y, 1.94),
        (0.096 * x, 0.018 + 0.10 * y, 2.161),
        0.01,
        0.013,
        "gold",
        5,
    )
    if y > -0.9:
        rod(
            "Head",
            (0.218 * x, -0.035 + 0.198 * y, 1.89),
            (0.155 * x, -0.045 + 0.144 * y, 1.755),
            0.009,
            0.006,
            "bronze",
            5,
        )
# The brass mask forks into two vocal folds below the lip of the bell. One
# side has grown down past the collar. Both hang in front of the mantle,
# with a dark slit between them.
for side, drop in ((-1, 0.0), (1, 0.18)):
    rings("Head", [
        (side * .030, -.188, 1.748, .011, .014),
        (side * .044, -.236, 1.680 - drop * .20, .024, .031),
        (side * .036, -.268, 1.575 - drop * .55, .030, .038),
        (side * .050, -.252, 1.490 - drop * .62, .018, .022),
        (side * .058, -.220, 1.430 - drop * .48, .008, .010),
    ], 7, ["sinew", "larynx", "larynx", "sinew"])
# Three muscle ties leave the open collar and cross in front of the right
# shoulder, clear of the mantle's front surface.
for i in range(3):
    x = -.112 - .024 * i
    ribbon("Chest", [
        (x, -.240, 1.708 - .010 * i, .010),
        (x - .036, -.292, 1.648 - .014 * i, .018),
        (x - .078, -.274, 1.582 - .012 * i, .022),
        (x - .132, -.188, 1.528 - .008 * i, .011),
    ], "larynx" if i != 1 else "sinew")
# Broken crown suspension hoop, perched on top of the sounding chamber.
for i in range(8):
    a, b = TAU * i / 8, TAU * (i + 1) / 8
    rod(
        "Head",
        (0.055 * cos(a), 0.023, 2.246 + 0.056 * sin(a)),
        (0.055 * cos(b), 0.023, 2.246 + 0.056 * sin(b)),
        0.012,
        0.012,
        "gold",
        5,
    )
# Frock, mantle, cincture and embroidered bifurcated stole.
rings(
    "Hips",
    [
        (0, 0.025, 0.49, 0.335, 0.24),
        (0, 0.026, 0.73, 0.285, 0.207),
        (0, 0.018, 1.01, 0.219, 0.168),
        (0, 0, 1.22, 0.168, 0.129),
    ],
    16,
    ["coat", "coat", "lining"],
    pleat=0.13,
    tatter=0.14,
)
rings(
    "Chest",
    [
        (0, 0, 1.12, 0.187, 0.141),
        (0, 0, 1.30, 0.209, 0.152),
        (0, 0.012, 1.53, 0.285, 0.153),
        (0, 0.02, 1.65, 0.134, 0.097),
    ],
    12,
    ["lining", "coat", "lining"],
)
rings(
    "Hips",
    [(0, 0, 1.125, 0.199, 0.149), (0, 0, 1.155, 0.207, 0.156), (0, 0, 1.19, 0.199, 0.148)],
    12,
    ["leather", "bronze"],
)
rings(
    "Chest",
    [
        (0, 0.026, 1.43, 0.349, 0.225),
        (0, 0.024, 1.455, 0.36, 0.229),
        (0, 0.037, 1.55, 0.332, 0.217),
        (0, 0.049, 1.63, 0.235, 0.15),
        (0, 0.024, 1.718, 0.126, 0.104),
    ],
    16,
    ["gold", "lining", "lining", "coat"],
    pleat=0.06,
    tatter=0.035,
)
for s in (-1, 1):
    ribbon(
        "Chest",
        [
            (s * 0.086, -0.203, 1.45, 0.045),
            (s * 0.065, -0.168, 1.32, 0.043),
            (s * 0.038, -0.157, 1.18, 0.039),
        ],
        "parchment",
        True,
    )
    ribbon(
        "Hips",
        [
            (s * 0.040, -0.161, 1.185, 0.041),
            (s * 0.079, -0.196, 0.98, 0.051),
            (s * 0.112, -0.210, 0.75, 0.063),
            (s * 0.144, -0.212, 0.60 + (s + 1) * 0.04, 0.013),
        ],
        "parchment",
        True,
    )
    # Ash marks on the ward slips: a vertical stave crossed by two tally strokes.
    for i in range(2):
        x = s * (0.073 + i * 0.012)
        rod(
            "Hips",
            (x - 0.017, -0.22, 0.94 - i * 0.065),
            (x + 0.015, -0.22, 0.955 - i * 0.065),
            0.005,
            0.005,
            "scarlet",
            4,
        )
    # Leg and buckled shoe.
    suffix = ".L" if s == 1 else ".R"
    thigh, shin = "Thigh" + suffix, "Shin" + suffix
    x = s * 0.122
    rod(thigh, (x, 0, 0.96), (x, -0.008, 0.527), 0.098, 0.077, "coat", 8)
    rings(
        shin,
        [
            (x, -0.039, 0.073, 0.070, 0.081),
            (x, 0.002, 0.21, 0.065, 0.074),
            (x, -0.006, 0.39, 0.081, 0.084),
            (x, -0.006, 0.52, 0.075, 0.078),
        ],
        8,
        ["leather", "leather", "bronze"],
    )
    rings(
        shin,
        [
            (x, -0.062, 0, 0.084, 0.139),
            (x, -0.087, 0.032, 0.092, 0.154),
            (x, -0.067, 0.102, 0.081, 0.13),
            (x, -0.001, 0.151, 0.063, 0.071),
        ],
        8,
        ["iron", "leather", "leather"],
    )
    # Asymmetric sleeve cuffs reveal long articulated pale hands.
    arm, elbow = "Arm" + suffix, "Elbow" + suffix
    p = (s * 0.256, 0.006, 1.55)
    e = (s * (0.403 if s == 1 else 0.354), -0.014, 1.251)
    h = (s * (0.475 if s == 1 else 0.402), -0.118, 1.02 if s == 1 else 0.952)
    rod(arm, p, e, 0.119, 0.086, "coat", 9)
    rod(elbow, e, h, 0.078, 0.091, "lining", 9)
    hand = Vector(h)
    end = hand + Vector((s * 0.013, -0.006, -0.035))
    rod(elbow, hand, end, 0.094, 0.096, "gold", 9)
    wrist = end + Vector((0, -0.006, -0.038))
    rod(elbow, end, wrist, 0.061, 0.042, "ash", 7)
    palm = wrist + Vector((s * 0.019, -0.013, -0.071))
    rod(elbow, wrist, palm, 0.039, 0.048, "ash", 7)
    for j in range(4):
        spread = (j - 1.5) * 0.019
        a = palm + Vector((spread, 0, 0.003))
        b = a + Vector((spread * 0.55, -0.012, -0.062 + abs(spread) * 0.42))
        rod(elbow, a, b, 0.01, 0.008, "parchment", 5)
        rod(elbow, b, b + Vector((-spread * 0.24, -0.028, -0.029)), 0.008, 0.003, "ash", 5)
    rod(
        elbow,
        wrist + Vector((-s * 0.029, -0.01, -0.034)),
        palm + Vector((-s * 0.064, -0.026, -0.031)),
        0.016,
        0.005,
        "parchment",
        5,
    )

# Its striking hand has grown around a suspended bronze clapper. The handle
# lies between the thumb and folded fingers and follows the striking elbow.
knuckle=(.507,-.160,.860)
rod("Elbow.L", (.466,-.172,.857),(.562,-.156,.875), .018,.019,"leather",7)
rod("Elbow.L", knuckle,(.548,-.162,.750),.015,.022,"sinew",7)
rings("Elbow.L",[(.557,-.162,.661,.021,.020),(.557,-.162,.683,.055,.050),
                 (.550,-.162,.726,.064,.058),(.548,-.162,.760,.029,.027)],
      8,["bronze","patina","gold"])

# Red ward seal on a short sash; directional accent visible at tile distance.
rings(
    "Chest",
    [
        (0.019, -0.207, 1.40, 0.023, 0.013),
        (0.019, -0.207, 1.426, 0.039, 0.018),
        (0.019, -0.207, 1.452, 0.027, 0.013),
    ],
    8,
    ["scarlet"],
)
mesh = bpy.data.meshes.new("Warden tailoring")
mesh.from_pydata(verts, [], faces)
mesh.update()
model = bpy.data.objects.new("Infirmary Warden", mesh)
scene.collection.objects.link(model)
color = mesh.color_attributes.new(name="Ward dyes", type="BYTE_COLOR", domain="CORNER")
for poly, rgba in zip(mesh.polygons, colors):
    for index in poly.loop_indices:
        color.data[index].color = rgba
mat = bpy.data.materials.new("Woven ash and bronze")
mat.use_nodes = True
mat.use_backface_culling = False
nodes = mat.node_tree.nodes
shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
shader.inputs["Roughness"].default_value = 0.8
attr = nodes.new("ShaderNodeVertexColor")
attr.layer_name = color.name
mat.node_tree.links.new(attr.outputs["Color"], shader.inputs["Base Color"])
mesh.materials.append(mat)

pivots = {
    "Hips": (None, (0, 0, 0.98)),
    "Chest": ("Hips", (0, 0, 1.16)),
    "Head": ("Chest", (0, 0, 1.67)),
}
for s, side in [(1, ".L"), (-1, ".R")]:
    pivots["Arm" + side] = ("Chest", (s * 0.256, 0.006, 1.55))
    pivots["Elbow" + side] = ("Arm" + side, (s * (0.403 if s == 1 else 0.354), -0.014, 1.251))
    pivots["Thigh" + side] = ("Hips", (s * 0.122, 0, 0.96))
    pivots["Shin" + side] = ("Thigh" + side, (s * 0.122, -0.008, 0.527))
armature = bpy.data.armatures.new("Bell order")
rig = bpy.data.objects.new("Warden bones", armature)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
rig.select_set(True)
bpy.ops.object.mode_set(mode="EDIT")
for name, (parent, position) in pivots.items():
    b = armature.edit_bones.new(name)
    b.head = position
    b.tail = Vector(position) + Vector((0, 0, 0.1))
    if parent:
        b.parent = armature.edit_bones[parent]
bpy.ops.object.mode_set(mode="OBJECT")
for name in pivots:
    group = model.vertex_groups.new(name=name)
    group.add([i for i, w in enumerate(weights) if w == name], 1.0, "REPLACE")
model.parent = rig
skin = model.modifiers.new("Warden skin", "ARMATURE")
skin.object = rig
motion = ROOT / "motion"
sway = json.loads((motion / "kimodo-sway.json").read_text())["lateral"]
brace = json.loads((motion / "brace.json").read_text())


def sample(curve, progress):
    t = min(1.0, max(0.0, progress)) * (len(curve) - 1)
    i = int(t)
    return curve[i] + (curve[min(i + 1, len(curve) - 1)] - curve[i]) * (t - i)


def pose(name, frame, angle=(0, 0, 0), shift=(0, 0, 0)):
    p = rig.pose.bones[name]
    p.rotation_mode = "XYZ"
    p.rotation_euler = tuple(radians(v) for v in angle)
    p.location = shift
    p.keyframe_insert("rotation_euler", frame=frame, group=name)
    if name == "Hips":
        p.keyframe_insert("location", frame=frame, group=name)


for clip, duration in [("vigil", 90), ("procession", 44), ("knell", 52)]:
    action = bpy.data.actions.new(clip)
    rig.animation_data_create().action = action
    for frame in range(duration + 1):
        p = frame / duration
        phase = TAU * p
        if clip == "vigil":
            pose("Hips", frame, shift=(0.003 * sin(phase), 0.004 * (1 - cos(phase)), 0))
            pose("Chest", frame, (2 * sin(phase), 0, 0))
            pose("Head", frame, (-2 * sin(phase), 3 * sin(phase), 0))
            for s, side in [(1, ".L"), (-1, ".R")]:
                pose("Arm" + side, frame, (s * 2 * sin(phase), 0, 0))
                pose("Elbow" + side, frame, (2 * (1 - cos(phase)), 0, 0))
                pose("Thigh" + side, frame)
                pose("Shin" + side, frame)
        elif clip == "procession":
            weight = sample(sway, p)
            pose("Hips", frame, (0, 0, 1.5 * weight), (0.022 * weight, 0.014 * sin(phase) ** 2, 0))
            pose("Chest", frame, (-3, 3 * cos(phase), -2 * weight))
            pose("Head", frame, (3, -2 * cos(phase), 2 * weight))
            for s, side in [(1, ".L"), (-1, ".R")]:
                swing = s * sin(phase)
                pose("Arm" + side, frame, (9 * swing, 0, 0))
                pose("Elbow" + side, frame, (-6 + 3 * swing, 0, 0))
                pose("Thigh" + side, frame, (-17 * swing, 0, 0))
                pose("Shin" + side, frame, (23 * max(0, -s * cos(phase)), 0, 0))
        else:
            # 0–26 brace, 26–32 abrupt bell toll, 32–52 settle.
            if frame <= 26:
                dip = sample(brace["depth"], frame / 26)
                lift = sample(brace["shoulder"], frame / 26)
                strike = 0
            elif frame <= 32:
                strike = (frame - 26) / 6
                dip = 1 - strike
                lift = 1 - strike
            else:
                strike = (1 - (frame - 32) / 20) ** 2
                dip = lift = 0
            pose("Hips", frame, shift=(0, -0.065 * dip, 0))
            pose("Chest", frame, (10 * dip + 12 * strike, -8 * dip + 10 * strike, 0))
            pose("Head", frame, (-16 * dip + 14 * strike, 0, -5 * dip))
            for s, side in [(1, ".L"), (-1, ".R")]:
                pose(
                    "Arm" + side, frame, (-44 * lift - 67 * strike, 0, s * (29 * lift + 7 * strike))
                )
                pose("Elbow" + side, frame, (-43 * lift, 0, 0))
                pose("Thigh" + side, frame, (-13 * dip, 0, 0))
                pose("Shin" + side, frame, (24 * dip, 0, 0))
    track = rig.animation_data.nla_tracks.new()
    track.name = clip
    track.strips.new(clip, 0, action)
    track.mute = True
    rig.animation_data.action = None

bake_combat(rig,model,'warden',{'Arm.L':(-29,15,0), 'Arm.R':(-18,-12,0),
                               'Elbow.L':(-23,0,0), 'Chest':(8,-5,0), 'Head':(-15,0,0)})

# Reset the rest transform so static previews show a consistent pose.
for p in rig.pose.bones:
    p.location = (0, 0, 0)
    p.rotation_euler = (0, 0, 0)
scene.frame_set(0)
mesh.calc_loop_triangles()
assert len(mesh.loop_triangles) <= 3000
legacy_uv(mesh, 'warden')
bpy.ops.export_scene.gltf(
    filepath=str(ROOT / "assets" / "warden.glb"),
    export_format="GLB",
    export_animation_mode="ACTIONS",
    export_optimize_animation_size=True,
    export_frame_range=False,
    export_yup=True,
)
print(f"Warden export: {len(mesh.loop_triangles)} triangles, {len(pivots)} bones")

bind_atlas(Path(__file__).resolve().parents[1] / "assets" / ('warden' + ".glb"))
