"""Baked recoil, catch, impact and release of grip-local decorative mechanisms."""
from math import cos, radians, sin


# Signed amplitudes at authored frames. Impacts overshoot and settle. Catch
# holds an open working until the return can take over or the charge expires.
MELEE_KEYS = {
    'strike': ((0,0),(3,-.16),(6,1),(10,-.35),(14,.13),(18,0)),
    'guard_impact': ((0,0),(2,-.75),(5,.41),(8,-.13),(12,0)),
    'counter': ((0,0),(4,-.40),(7,1.26),(12,-.47),(16,.2),(21,0)),
}
RANGED_KEYS = {
    'fire': ((0,0),(2,-.12),(3,1),(6,.64),(10,-.13),(15,0)),
    'intercept': ((0,0),(2,-.8),(6,-.55),(12,-.55),(15,-.32),(18,0)),
    'riposte': ((0,0),(2,-.55),(4,1.25),(8,.7),(12,-.19),(18,0)),
    'rearm': ((0,0),(6,-.41),(13,-.79),(17,-.45),(18,.23),(22,-.05),(24,0)),
}


# A latched opening, drawn in grip space for the right hand. The game scrubs
# this take with the free hand; its last pose holds indefinitely during loading.
BREECH_FRAMES = 20


def bake_breech(rig):
    import bpy
    from mathutils import Vector
    bone = rig.pose.bones['Cylinder']
    basis = bone.bone.matrix_local.to_quaternion().inverted()
    action = bpy.data.actions.new('breech_open')
    rig.animation_data.action = action
    for frame in range(BREECH_FRAMES + 1):
        t = frame / BREECH_FRAMES
        swing = max(0., (t - .12) / .88)
        angle = 1.22 * swing * swing * (3 - 2 * swing)
        latch = min(1., t / .12)
        offset = Vector((-.082 * sin(angle), -.005 * latch,
                         .082 * (cos(angle) - 1)))
        bone.location = basis @ offset
        bone.keyframe_insert('location', frame=frame, group=bone.name)
    track = rig.animation_data.nla_tracks.new()
    track.name = action.name
    track.strips.new(action.name, 0, action)
    track.mute = True
    rig.animation_data.action = None
    bone.location = (0, 0, 0)


def bake_weapon(rig,k):
    import bpy
    from mathutils import Quaternion, Vector
    keys=RANGED_KEYS if k.ranged else MELEE_KEYS
    if not k.weapon_motion:
        raise ValueError(f'{rig.name}: missing weapon workings')
    for clip,beats in keys.items():
        action=bpy.data.actions.new(clip)
        rig.animation_data_create().action=action
        for name,(turn,travel) in k.weapon_motion.items():
            if name=='Lever':
                if clip!='rearm':
                    continue
                # Hand-guided cycle: closed, out, hold, back, latch.
                part_beats=((0,0.),(3,.04),(10,.90),(13,1.),(15,1.),(20,.20),(24,0.))
            else:
                part_beats=beats
            bone=rig.pose.bones[name]
            basis=bone.bone.matrix_local.to_quaternion().inverted()
            axis=basis@Vector(turn)
            shift=basis@Vector(travel)
            bone.rotation_mode='QUATERNION'
            for (first,a),(last,b) in zip(part_beats,part_beats[1:]):
                for frame in range(first,last+1):
                    t=(frame-first)/(last-first)
                    # Soft fittings drag at impact and swing through on release.
                    # Springs and pivots snap forward and damp on the return.
                    # Shared wing/string timings keep the drawn string attached.
                    if name.startswith(("Wing","StringNotch","Pleat","BellowsLip")):
                        response=-.30
                    elif any(part in name for part in ("Clapper","Censer","Chime","Reed","Glass","Pod",
                                                       "Cloth","Rag","Lantern","Feather","Tassel","Leaf")):
                        response=.72
                    else:
                        response=-.47
                    if abs(b)<abs(a):
                        response*=-.7
                    phase=t-response*t*(1-t)
                    amount=a+(b-a)*phase*phase*(3-2*phase)
                    if axis.length:
                        bone.rotation_quaternion=Quaternion(axis.normalized(),radians(axis.length*amount))
                        bone.keyframe_insert('rotation_quaternion',frame=frame,group=name)
                    if shift.length:
                        bone.location=shift*amount
                        bone.keyframe_insert('location',frame=frame,group=name)
        track=rig.animation_data.nla_tracks.new()
        track.name=clip
        track.strips.new(clip,0,action)
        track.mute=True
        rig.animation_data.action=None
    if 'Cylinder' in rig.pose.bones:
        bake_breech(rig)
    for bone in rig.pose.bones:
        bone.location=(0,0,0)
        bone.rotation_quaternion=(1,0,0,0)
    bpy.context.scene.frame_set(0)
