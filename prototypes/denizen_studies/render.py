"""Render an authored set to a batch of transparent orthographic plates in background Blender."""
import argparse
import json
from functools import lru_cache
from math import cos, radians, sin, tau
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Matrix

PIXELS = 384
COLUMNS = 5
BATCH = 6
# One quarter view for the index, then front, subject +X, rear, subject -X.
ANGLES = (-28, 0, -90, 180, 90)


def linear(rgb):
    return np.where(rgb <= .04045, rgb / 12.92, ((rgb + .055) / 1.055) ** 2.4)


def signed_power(value, exponent):
    return np.sign(value) * abs(value) ** exponent


@lru_cache(maxsize=None)
def topology(kind, n=None, m=None):
    # Recipes use Y up, with an anterior surface at +Z. Torus apertures
    # run through Z. All templates occupy the unit half-extent envelope.
    if n is None:
        n, m = (16,10) if kind in ('finger','shank','muscle') else (24,16)
    a, b = np.meshgrid(np.arange(n)*tau/n, np.linspace(0, 1, m+1))
    phi = (b-.5)*np.pi
    x, y, z = np.cos(a)*np.cos(phi), np.sin(phi), np.sin(a)*np.cos(phi)
    if kind == 'box':
        x,y,z = [signed_power(t,.17) for t in (x,y,z)]
    elif kind == 'ring':
        band = .77 + .23*np.cos(tau*b)
        x,y,z = band*np.cos(a), band*np.sin(a), np.sin(tau*b)
    elif kind == 'cone':
        base = np.maximum(0,(1-b)*1.05)
        base[0] = 0
        y = np.maximum(-1,(b-.05)*2/.95-1)
        x,z = base*np.cos(a),base*np.sin(a)
    elif kind in ('thorax','basin','jaw','skull','foot','palm','muscle','shank','finger'):
        # Longitudinal profiles put bone and muscle bulk in different places.
        levels=(-1,-.65,-.2,.25,.7,1)
        profiles={
            'thorax':(.67,.80,.99,1.04,.98,.78),
            'basin':(.43,.64,.96,1.03,1.05,.82),
            'skull':(.58,.69,.88,1.04,1.03,.96),
            'jaw':(.58,.77,.94,1.04,1.03,.82),
            'palm':(.75,.95,1.04,1.02,.74,.58),
            'muscle':(.47,.67,1.00,1.05,.89,.73),
            'shank':(.46,.51,.73,1.03,1.07,.75),
            'finger':(.74,.80,.90,.97,1.02,.87),
            'foot':(.87,1.02,1.03,.95,.75,.70)}
        section=np.interp(y,levels,profiles[kind])
        x=x*section
        z=z*section
        if kind in ('palm','jaw','thorax','basin'):
            x=signed_power(x,.82)
        if kind=='foot':
            x*=1+.28*z
            y=np.maximum(y,-.62)
        if kind=='skull':
            z-=.15*np.maximum(y,0)
        if kind=='shank':
            z-=.16*np.exp(-10*(y-.3)**2)
    elif kind != 'egg':
        raise ValueError(f'Unknown anatomical piece {kind}')
    vertices = np.stack([x,y,z],axis=-1).reshape(-1,3)
    faces = []
    for row in range(m):
        for col in range(n):
            left=row*n+col
            right=row*n+(col+1)%n
            face=(left,left+n,right+n,right)
            faces.append(face if kind != 'ring' else face[::-1])
    return vertices, np.array(faces, dtype=np.int32)


def pose_part(part, xyz, i):
    kind, x, y, z, rx, ry, rz, material, tilt, *pitch = part
    u,v,w = xyz.T
    # Small anatomical surface variation: skin folds, tendon bands and
    # sparse mottling. Use local coordinates so details turn with the part.
    fold = np.sin(15*v + 2.8*w + np.sin(4*u + i))
    marbling = np.sin(8*u + 3*np.sin(3*v) + 2*w + i)
    organic = kind in ('egg','ring') and material != 1
    radius = 1 + (.018*fold + .013*marbling) * (1-v*v) if organic else 1
    p = xyz * np.array([rx,ry,rz]) * np.asarray(radius).reshape(-1,1)
    c,s = cos(radians(tilt)),sin(radians(tilt))
    if pitch:
        angle=radians(pitch[0])
        p[:,1],p[:,2] = p[:,1]*cos(angle)-p[:,2]*sin(angle), p[:,1]*sin(angle)+p[:,2]*cos(angle)
    xx = x + p[:,0]*c - p[:,1]*s
    yy = y + p[:,0]*s + p[:,1]*c
    zz = z + p[:,2]
    return np.column_stack([xx,yy,zz]), fold, marbling, organic


def create_mesh(form, palette):
    verts, faces, colours = [], [], []
    offset = 0
    for i, part in enumerate(form['parts']):
        kind, x, y, z, rx, ry, rz, material, tilt, *pitch = part
        xyz, quads = topology(kind)
        posed,fold,marbling,organic = pose_part(part,xyz,i)
        verts.append(np.column_stack([posed[:,0],-posed[:,2],posed[:,1]]))
        tone = .96 + .045*fold + .045*marbling
        if organic:
            tone -= .15*np.exp(-18*marbling**2)
        rgb = np.clip(palette[material][None,:]*tone[:,None],0,1)
        colours.append(np.column_stack([linear(rgb),np.ones(len(p))]))
        faces.append(quads+offset)
        offset += len(p)
    points=np.concatenate(verts)
    mesh=bpy.data.meshes.new(form['name'])
    quads=np.concatenate(faces)
    mesh.vertices.add(len(points))
    mesh.vertices.foreach_set('co',points.astype(np.float32).ravel())
    mesh.loops.add(quads.size)
    mesh.loops.foreach_set('vertex_index',quads.ravel())
    mesh.polygons.add(len(quads))
    mesh.polygons.foreach_set('loop_start',np.arange(0,quads.size,4,dtype=np.int32))
    mesh.polygons.foreach_set('use_smooth', np.ones(len(mesh.polygons),dtype=bool))
    attr=mesh.color_attributes.new(name='Surface',type='FLOAT_COLOR',domain='POINT')
    attr.data.foreach_set('color',np.concatenate(colours).astype(np.float32).ravel())
    mesh.update(calc_edges=True)
    return mesh,points


def setup(rows, columns=COLUMNS):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    scene.render.engine='BLENDER_WORKBENCH'
    shading=scene.display.shading
    shading.light='STUDIO'
    shading.studio_light='paint.sl'
    shading.color_type='VERTEX'
    shading.show_shadows=True
    shading.shadow_intensity=.32
    shading.show_specular_highlight=True
    shading.show_cavity=True
    shading.cavity_type='WORLD'
    shading.cavity_ridge_factor=1.0
    shading.cavity_valley_factor=1.35
    scene.display.matcap_ssao_distance=.17
    scene.display.render_aa='8'
    scene.view_settings.view_transform='Standard'
    scene.render.film_transparent=True
    scene.render.image_settings.color_mode='RGBA'
    scene.render.image_settings.compression=12
    scene.render.resolution_x=columns*PIXELS
    scene.render.resolution_y=rows*PIXELS
    scene.render.resolution_percentage=100
    cam=bpy.data.cameras.new('Plate camera')
    obj=bpy.data.objects.new('Plate camera',cam)
    scene.collection.objects.link(obj)
    obj.location=(0,-20,0)
    obj.rotation_euler=(radians(90),0,0)
    cam.type='ORTHO'
    cam.ortho_scale=max(rows,columns)
    scene.camera=obj
    return scene


def render_action(study, dest):
    strip=study['motion_study']
    poses=strip['gait']+strip['attack']
    scene=setup(2,3)
    palette=colours_for(study)
    rotation=Matrix.Rotation(radians(-8),4,'X') @ Matrix.Rotation(radians(-32),4,'Z')
    instances=[]
    for pose in poses:
        mesh,points=create_mesh(dict(name=pose['label'],parts=pose['parts']),palette)
        instances.append((mesh,points @ np.array(rotation.to_3x3()).T))
    all_points=np.concatenate([points for _,points in instances])
    # A shared camera and floor line preserve actual displacement across each motion strip.
    low=all_points.min(axis=0)
    high=all_points.max(axis=0)
    scale=.91/max(high[0]-low[0],high[2]-low[2])
    mid=(high+low)*.5
    for i,(mesh,_) in enumerate(instances):
        obj=bpy.data.objects.new(poses[i]['label'],mesh)
        scene.collection.objects.link(obj)
        position=(i%3-1-mid[0]*scale,0,.5-i//3-mid[2]*scale)
        obj.matrix_world=Matrix.Translation(position) @ rotation @ Matrix.Scale(scale,4)
    scene.render.filepath=str(dest)
    bpy.ops.render.render(write_still=True)


def colours_for(study):
    return [np.array(list(bytes.fromhex(c.lstrip('#'))))/255 for c in study['palette']]


def render(source, dest):
    study=json.loads(source.read_text())
    palette=colours_for(study)
    dest.mkdir(parents=True,exist_ok=True)
    measures=[]
    for start in range(0,len(study['forms']),BATCH):
        forms=study['forms'][start:start+BATCH]
        scene=setup(len(forms))
        for row,form in enumerate(forms):
            mesh,points=create_mesh(form,palette)
            matrices=[Matrix.Rotation(radians(a),4,'Z') for a in ANGLES]
            matrices[0]=Matrix.Rotation(radians(-10),4,'X') @ matrices[0]
            projections=[points @ np.array(m.to_3x3()).T for m in matrices]
            # Fit the widest view once, preserving one scale across all five.
            size=max(max(np.ptp(p[:,0]),np.ptp(p[:,2])) for p in projections)
            scale=.91/max(.01,size)
            measures.append({'height':float(np.ptp(points[:,2])), 'pixels_per_metre':PIXELS*scale})
            for col,(m,p) in enumerate(zip(matrices,projections)):
                obj=bpy.data.objects.new(form['name'],mesh)
                scene.collection.objects.link(obj)
                mid=(p.min(axis=0)+p.max(axis=0))*.5
                location=(col-(COLUMNS-1)/2-mid[0]*scale,0,(len(forms)-1)/2-row-mid[2]*scale)
                obj.matrix_world=Matrix.Translation(location) @ m @ Matrix.Scale(scale,4)
        scene.render.filepath=str(dest/f'{source.stem}-{start:02}.png')
        bpy.ops.render.render(write_still=True)
    (dest/f'{source.stem}-scale.json').write_text(json.dumps(measures))
    if 'motion_study' in study:
        render_action(study,dest/f'{source.stem}-motion.png')


if __name__=='__main__':
    args=argparse.ArgumentParser()
    args.add_argument('source',type=Path,nargs='+')
    args.add_argument('--dest',required=True,type=Path)
    opt=args.parse_args(sys.argv[sys.argv.index('--')+1:])
    for source in opt.source:
        render(source,opt.dest)
