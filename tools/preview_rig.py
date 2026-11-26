"""Independently scrub two imported GLB rigs on one review-scene frame."""
import bpy


class ClipPlayer:
    def __init__(self, mount):
        self.rig = next(obj for obj in mount.children_recursive if obj.type == 'ARMATURE')
        data = self.rig.animation_data
        data.action = None
        self.tracks = {track.name: track for track in data.nla_tracks}
        for track in self.tracks.values():
            track.mute = True
        self.active = None

    def sample(self, name, frame):
        track = self.tracks[name]
        if self.active != track:
            if self.active is not None:
                self.active.mute = True
            track.mute = False
            self.active = track
        strip = track.strips[0]
        strip.use_animated_time = True
        strip.strip_time = max(strip.action_frame_start, min(frame, strip.action_frame_end))
        # Imported NLA strips start at scene frame 1. Their local clocks are independent.
        bpy.context.scene.frame_set(1)
