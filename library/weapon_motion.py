"""Baked recoil, catch, impact and release of grip-local decorative mechanisms."""
from math import radians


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
            bone=rig.pose.bones[name]
            basis=bone.bone.matrix_local.to_quaternion().inverted()
            axis=basis@Vector(turn)
            shift=basis@Vector(travel)
            bone.rotation_mode='QUATERNION'
            for (first,a),(last,b) in zip(beats,beats[1:]):
                for frame in range(first,last+1):
                    t=(frame-first)/(last-first)
                    amount=a+(b-a)*t*t*(3-2*t)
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
    for bone in rig.pose.bones:
        bone.location=(0,0,0)
        bone.rotation_quaternion=(1,0,0,0)
    bpy.context.scene.frame_set(0)
