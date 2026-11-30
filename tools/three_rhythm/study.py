"""Build two experimental GLBs, cook their native bank, and compare three native replays."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
from build_attacks import Skin
import cook_dungeon_motion
from render_rhythm_preview import write_soundtrack


def author(source, destination, actor, record):
    raw = source.read_bytes()
    size, = struct.unpack_from('<I', raw, 12)
    doc = json.loads(raw[20:20+size])
    binary = bytearray(raw[28+size:])
    skin = Skin(source)
    attack = record['attack']
    name = attack['clip']
    anim = next(a for a in doc['animations'] if a['name'] == name)
    tracks = {}
    samplers = {}
    for channel in anim['channels']:
        target = channel['target']
        if target['path'] != 'rotation':
            continue
        bone = doc['nodes'][target['node']]['name']
        sampler = anim['samplers'][channel['sampler']]
        tracks[bone] = dict(times=skin.array(sampler['input']).ravel().tolist(),
                            values=skin.array(sampler['output']).tolist())
        samplers[bone] = sampler
    payload = dict(actor=actor, tracks=tracks, activeFrames=attack['activeFrames'],
                   endFrame=attack['recoveryFrames'][1])
    run = subprocess.run(['node', HERE/'phrase.mjs'], input=json.dumps(payload),
                         text=True, capture_output=True)
    if run.returncode:
        raise RuntimeError(run.stderr)
    for bone, values in json.loads(run.stdout).items():
        sampler = samplers[bone]
        data = np.asarray(values, dtype='<f4')
        if data.shape != (len(tracks[bone]['times']), 4) or not np.allclose(np.linalg.norm(data, axis=1), 1):
            raise ValueError(f'Invalid quaternion track for {bone}')
        # Append a private output accessor. Blender may have shared the source
        # accessor with another clip. All original geometry bytes stay in place.
        chunk = data.tobytes()
        doc['bufferViews'].append(dict(buffer=0, byteOffset=len(binary), byteLength=len(chunk)))
        doc['accessors'].append(dict(bufferView=len(doc['bufferViews'])-1, componentType=5126,
                                     count=len(data), type='VEC4'))
        sampler['output'] = len(doc['accessors'])-1
        binary.extend(chunk)
    doc['buffers'][0]['byteLength'] = len(binary)
    header = json.dumps(doc, separators=(',', ':')).encode()
    header += b' ' * (-len(header) % 4)
    destination.write_bytes(struct.pack('<4sIIII', b'glTF', 2, 28+len(header)+len(binary), len(header), 0x4e4f534a)
                            + header + struct.pack('<II', len(binary), 0x004e4942) + binary)

    modified = Skin(destination)
    socket = record['sockets']['weapon']
    error = [np.linalg.norm(modified.pose_point(name, i, socket)-skin.pose_point(name, i, socket))
             for i in range(payload['endFrame']+1)]
    start, stop = payload['activeFrames']
    if max(error[start:stop+1]) > 1e-6 or max(error[:start]) < .01:
        raise ValueError(f'{actor}: expected a changed tell and identical impact position')
    print(f'{actor}: peak weapon socket displacement during tell {max(error[:start])*100:.1f} cm, '
          f'active window {max(error[start:stop+1])*1000:.3f} mm, recovery {max(error[stop+1:])*100:.1f} cm',
          flush=True)


CAST = ('bridle_hound', 'ink_surgeon')
MESHES = Path('assets/enemies')


def author_pair(folder):
    actors = json.loads((ROOT/'combat/attacks.json').read_text())['actors']
    for actor in CAST:
        rel = MESHES/(actor+'.glb')
        author(ROOT/rel, folder/rel, actor, actors[actor])


def staged_pack(folder):
    # Only the two authored files and offline bank are writable in this overlay.
    folder.mkdir()
    for directory in ('assets', 'assets/enemies', 'dungeon'):
        (folder/directory).mkdir()
    paths = [MESHES/(actor+'.glb') for actor in CAST]
    private = set(paths + [Path('dungeon/denizen-motion.bin')])
    for parent in (Path('.'), Path('assets'), Path('assets/enemies'), Path('dungeon')):
        for entry in (ROOT/parent).iterdir():
            rel = parent/entry.name
            if parent == Path('.') and (not entry.is_dir() or entry.name.startswith('.') or entry.name in ('build', 'tools')):
                continue
            dest = folder/rel
            if rel not in private and not dest.exists():
                dest.symlink_to(entry)
    author_pair(folder)
    cook_dungeon_motion.ROOT = folder
    try:
        cook_dungeon_motion.main()
    finally:
        cook_dungeon_motion.ROOT = ROOT


def export_models(pack, export):
    # A fresh directory prevents overwriting a published mesh.
    export.mkdir(parents=True, exist_ok=False)
    (export/MESHES).mkdir(parents=True)
    for actor in CAST:
        rel = MESHES/(actor+'.glb')
        shutil.copyfile(pack/rel, export/rel)
    (export/'textures').mkdir()
    for atlas in ('ward_detail.png', 'ward_orm.png'):
        shutil.copyfile(ROOT/'textures'/atlas, export/'textures'/atlas)


def compare(host, output, folder, export):
    pack = folder/'pack'
    staged_pack(pack)
    if export:
        export_models(pack, export)
    reference = None
    streams = []
    for mode, root, caption in [('rhythm', ROOT, 'Current'), ('rhythm-recovery', ROOT, 'Recovery + gait'),
                                ('rhythm-recovery', pack, 'Recovery + Three.js poses')]:
        frames = folder/f'take-{len(streams)}'
        subprocess.run([host, '--root', root, '--asset-mode', 'standard', '--preview-combat', mode,
                        '--preview', frames], check=True, env={**os.environ, 'SDL_VIDEODRIVER': 'offscreen'})
        trace = [(frames/file).read_bytes() for file in ('camera.tsv', 'transport.tsv')]
        if reference is not None and reference != trace:
            raise ValueError('The camera or soundtrack diverged across takes')
        reference = trace
        for i in range(160):
            (frames/f'frame-{i:03}.png').symlink_to(f'{3*i}.png')
        streams.append((frames, caption))
    rows = [line.split('\t') for line in reference[1].decode().splitlines()]
    audio = folder/'music.wav'
    write_soundtrack(rows, audio)
    args = ['ffmpeg', '-y', '-loglevel', 'error', '-filter_complex_threads', '1']
    filters = []
    for i,(frames, caption) in enumerate(streams):
        args += ['-framerate', '20', '-i', str(frames/'frame-%03d.png')]
        banner = folder/f'caption-{i}.png'
        image = Image.new('RGB', (480, 34), '#17181a')
        ImageDraw.Draw(image).text((12, 5), caption, fill='white', font=ImageFont.load_default(size=18))
        image.save(banner)
        filters.append(f"[{i}:v]scale=480:360[scaled{i}];[{i+4}:v][scaled{i}]vstack[v{i}]")
    args += ['-i', str(audio)]
    for i in range(len(streams)):
        args += ['-i', str(folder/f'caption-{i}.png')]
    subprocess.run(args + ['-filter_complex', ';'.join(filters+['[v0][v1][v2]hstack=3[v]']),
                           '-map','[v]','-map','3:a','-c:v','libx264','-crf','18','-pix_fmt','yuv420p',
                           '-c:a','aac','-movflags','+faststart',output],check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', type=Path, default=ROOT/'build/dungeon_xr')
    parser.add_argument('--output', type=Path, default=ROOT/'review/three-rhythm-comparison.mp4')
    parser.add_argument('--export-glbs', type=Path, help='also retain the authored GLBs and their atlases in a new directory')
    parser.add_argument('--assets-only', action='store_true', help='prepare the GLBs for the browser without rendering the replay')
    args = parser.parse_args()
    with TemporaryDirectory() as temp:
        if args.assets_only:
            pack = Path(temp)/'pack'
            (pack/MESHES).mkdir(parents=True)
            author_pair(pack)
            export_models(pack, args.export_glbs or ROOT/'build/three-rhythm')
            sys.exit(0)
        compare(args.host.resolve(), args.output.resolve(), Path(temp), args.export_glbs)
