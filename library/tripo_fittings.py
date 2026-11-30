"""Fit reduced, archived P2 sculpts to articulated Kit geometry in Blender metres."""
from hashlib import sha256
import json
from math import cos, radians, sin
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from .kit import cross

ROOT = Path(__file__).resolve().parents[1]
SOURCES = {'hound-mask':'hound-mask-6253fa4c','sabre-guard':'sabre-guard-171eeb38',
           'lantern-reservoir':'lantern-reservoir-e7c2ecdb'}


def add_fitting(k, slug, center, size, material, *, rotation=(0,0,0), triangle_limit=400):
    source = ROOT/'reference/tripo-out'/SOURCES[slug]/'model.fbx'
    recipe = ROOT/'tools/prepare_tripo_fitting.py'
    digest = sha256(source.read_bytes()+recipe.read_bytes()).hexdigest()[:16]
    folder = ROOT/'build/tripo-fittings'
    folder.mkdir(parents=True, exist_ok=True)
    cached = folder/f'{slug}-{triangle_limit}-{digest}.json'
    if not cached.exists():
        with TemporaryDirectory(dir=folder) as tmp:
            snapshot = Path(tmp)/'mesh.json'
            subprocess.run(['blender','-b','--factory-startup','-t','2','--python-exit-code','1',
                            '-P',str(recipe),'--',str(source),str(snapshot),str(triangle_limit)],check=True)
            snapshot.replace(cached)
    verts, faces = json.loads(cached.read_text())
    angles = tuple(map(radians,rotation))
    rotated = []
    for x,y,z in verts:
        for axis,a in enumerate(angles):
            c,s=cos(a),sin(a)
            if axis==0: y,z=c*y-s*z,s*y+c*z
            elif axis==1: x,z=c*x+s*z,-s*x+c*z
            else: x,y=c*x-s*y,s*x+c*y
        rotated.append((x,y,z))
    lo = tuple(map(min,zip(*rotated)))
    hi = tuple(map(max,zip(*rotated)))
    uvw = [tuple((p[i]-lo[i])/(hi[i]-lo[i]) for i in range(3)) for p in rotated]
    fitted = [tuple(center[i]+(p[i]-.5)*size[i] for i in range(3)) for p in uvw]
    # Project in fitting space across adjacent triangles. Each chart stays inside one atlas tile.
    uvs = []
    for face in faces:
        a,b,c = (uvw[i] for i in face)
        normal = cross(tuple(q-p for p,q in zip(a,b)),tuple(q-p for p,q in zip(a,c)))
        axis = max(range(3), key=lambda i: abs(normal[i]))
        uvs.append([tuple(p[i] for i in range(3) if i!=axis) for p in (a,b,c)])
    k.add(fitted,faces,material,uvs)
