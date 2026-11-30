// Author local rotations on the original rig. Keep the rest skeleton and
// the complete contact window intact so the existing strike sockets still fit.
import { QuaternionKeyframeTrack, Quaternion, Vector3, MathUtils } from 'three';
import { readFileSync } from 'node:fs';

const profiles = {
  bridle_hound: {
    // Pitch the head and open the jaw late, then recoil together.
    tell: 0.76,
    bones: { head: ['x', 26], mandible: ['x', -24] }
  },
  ink_surgeon: {
    // Show the sweep earlier through the chest and the striking arm.
    tell: 0.53,
    bones: { Chest: ['y', -22], 'Arm.R': ['z', 32], 'Forearm.R': ['x', -20] }
  }
};

// A smooth rise and fall with an independently placed peak.
function accent(t, peak) {
  const u = t < peak ? t / peak : (1 - t) / (1 - peak);
  return MathUtils.smoothstep(u, 0, 1);
}

const input = JSON.parse(readFileSync(0, 'utf8'));
const profile = profiles[input.actor];
const result = {};
for (const [bone, [axis, degrees]] of Object.entries(profile.bones)) {
  const { times, values } = input.tracks[bone];
  const track = new QuaternionKeyframeTrack(bone + '.quaternion', times, values.flat());
  const source = track.createInterpolant();
  const direction = new Vector3();
  direction[axis] = 1;
  const take = [];
  for (let i = 0; i < times.length; ++i) {
    const frame = Math.round(times[i] * 30);
    const [first, last] = input.activeFrames;
    const end = input.endFrame;
    if (frame === 0 || frame === end || (frame >= first && frame <= last)) {
      take.push(values[i]);
      continue;
    }
    const pose = new Quaternion().fromArray(source.evaluate(times[i]));
    const envelope = frame < first ? accent(frame / first, profile.tell)
      : -0.45 * accent((frame - last) / (end - last), 0.38);
    const delta = new Quaternion().setFromAxisAngle(direction, MathUtils.degToRad(degrees) * envelope);
    take.push(pose.multiply(delta).normalize().toArray());
  }
  result[bone] = take;
}
process.stdout.write(JSON.stringify(result));
