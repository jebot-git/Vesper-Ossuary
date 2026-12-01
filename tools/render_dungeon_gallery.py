"""Capture all eight districts through the native renderer, with tracked poses on the playable route."""
import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT=Path(__file__).resolve().parents[1]
# Chamber, fraction along physical traversal, relative yaw and pitch in degrees.
VIEWS=[
    ('I   Quarantine Close',1,.035,-24,-11),
    ('II   Anatomical Theatre',4,.02,-28,-9),
    ('III   Cinder Pumpworks',6,.04,-18,-7),
    ('IV   Winter Conservatory',10,.04,-18,-4),
    ('V   Flooded Chancel',14,.10,-15,-6),
    ('VI   Astral Scriptorium',15,.05,19,3),
    ('VII   Mourning Viaduct',20,.15,-22,-6),
    ('VIII   Inverted Reliquary',23,.10,-15,-4),
]


TRAVERSALS=[
    ('Roller bridge  /  Backward steps',31,.035,180,-49),
    ('Cable ferry  /  Sideways steps',34,.025,44,-48),
    ('Duck under the gate',36,.08,0,-2),
    ('Jump the brass sill',49,.04,-40,-60),
    ('Grip and pull on the rungs',33,.45,-35,-17),
]

def capture_walks(executable, output):
    """Pair physical HMD paths from the native planner with views from the same seed."""
    canvas=Image.new('RGB',(1040,666),'#201f20')
    draw=ImageDraw.Draw(canvas)
    font=ImageFont.load_default_imagefont()
    def caption(text,position,color):
        plate=Image.new('RGB',(247,13),'#201f20')
        ImageDraw.Draw(plate).text((0,1),text,font=font,fill=color)
        canvas.paste(plate.resize((494,26),Image.Resampling.NEAREST),position)
    colors=('#e6b779','#82c9c4','#d89093','#aba4da')
    with tempfile.TemporaryDirectory() as tmp:
        for column,(width,depth,count) in enumerate([(2,1.5,4),(2.4,2.4,2)]):
            x=14+518*column
            wing=0
            passages=json.loads(subprocess.check_output([
                str(executable.with_name('check_corridor_art')),'--wing-paths','137',
                str(width),str(depth),str(wing)]))
            sections=passages[1:1+count]
            caption(f'{width:g} × {depth:g} m tracked floor',(x,12),'#efe5d5')
            scale=min(440/width,174/depth)
            def point(p):
                return (x+247+p[0]*scale,145+p[1]*scale)
            draw.rectangle([point((-width/2,-depth/2)),point((width/2,depth/2))],
                           fill='#15181a',outline='#9d9c97',width=2)
            distance=0
            for i,section in enumerate(sections):
                path=section['path']
                draw.line([point(p) for p in path],fill=colors[i],width=4)
                px,py=point(path[0])
                draw.ellipse((px-4,py-4,px+4,py+4),fill=colors[i])
                distance+=sum(math.dist(a,b) for a,b in zip(path,path[1:]))
            caption(f'{len(sections)} passages  ·  {distance:.2f} m of centreline',(x,248),'#e1d4bf')
            yaw,pitch,fraction=0,21,.03
            if count==2:
                # Look through the outer arcade of the first half lap.
                path=sections[0]['path']
                a,b,c=path[0],path[len(path)//2],path[-1]
                bend=(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])
                yaw,pitch,fraction=math.copysign(54,bend),0,.23
            frame=Path(tmp)/f'wing-{column}.png'
            subprocess.run([str(executable),'--seed','137','--root',str(ROOT),'--playspace',
                            str(width),str(depth),'--chamber',str(sections[0]['chamber']),
                            '--view-fraction',str(fraction),'--look-yaw',str(yaw),'--look-pitch',str(pitch),'--lamp','beam',
                            '--preview',str(frame)],env={**os.environ,'SDL_VIDEODRIVER':'offscreen'},check=True)
            with Image.open(frame) as image:
                canvas.paste(ImageOps.fit(image.convert('RGB'),(494,368),method=Image.Resampling.LANCZOS),(x,282))
    canvas.save(output,quality=93,subsampling=0)


def capture_services(executable, output):
    views = [(6402, .54, 94.57, -8.70, 'Smithy'), (6404, .50, 90, -11.31, 'Sewing room'),
             (6403, .50, 90, -11.31, 'Refectory')]
    width, height, gap = 454, 360, 8
    sheet = Image.new('RGB', ((width+gap)*len(views)+gap, height+44), '#181616')
    font = ImageFont.load_default_imagefont()
    with tempfile.TemporaryDirectory() as temp:
        for i, (room, fraction, yaw, pitch, title) in enumerate(views):
            png = Path(temp)/f'{room}.png'
            subprocess.run([str(executable), '--root', str(ROOT), '--seed', '137', '--playspace', '2', '1.5',
                            '--chamber', str(room), '--view-fraction', str(fraction), '--look-yaw', str(yaw),
                            '--look-pitch', str(pitch), '--lamp', 'beam', '--time', '3', '--preview', str(png)],
                           env={**os.environ, 'SDL_VIDEODRIVER': 'offscreen'}, check=True)
            x = gap+(width+gap)*i
            with Image.open(png) as frame:
                w,h = frame.size
                sheet.paste(frame.crop(((w-width)//2,(h-height)//2,(w+width)//2,(h+height)//2)), (x,gap))
            label = Image.new('RGB',(width//2,16),'#181616')
            ImageDraw.Draw(label).text((3,2),title,font=font,fill='#dfd3b4')
            sheet.paste(label.resize((width,32),Image.Resampling.NEAREST),(x,height+gap))
    sheet.save(output,quality=93,subsampling=0)


def capture(executable, output, traversal=False):
    font=ImageFont.load_default_imagefont()
    width,height=600,450
    margin,gap,caption=14,12,42
    size=(1220,820) if traversal else (width*2+gap+margin*2,(height+caption)*4+gap*3+margin*2)
    canvas=Image.new('RGB',size,'#1a191b')
    env={**os.environ,'SDL_VIDEODRIVER':'offscreen'}
    with tempfile.TemporaryDirectory() as tmp:
        for i,(name,chamber,fraction,yaw,pitch) in enumerate(TRAVERSALS if traversal else VIEWS):
            image=Path(tmp)/f'{chamber:02d}.png'
            # The viaduct photograph catches the seeded weather strike at 13.914 s.
            seconds=2.2 if traversal else 13.914 if chamber==20 else 0
            bounds=('2','1.5') if traversal else ('4','4')
            subprocess.run([str(executable),'--root',str(ROOT),'--dungeon','--seed','137',
                            '--playspace',*bounds,'--lamp','off' if traversal and chamber==49 else 'beam','--chamber',str(chamber),'--time',str(seconds),
                            '--view-fraction',str(fraction),'--look-yaw',str(yaw),'--look-pitch',str(pitch),
                            '--preview',str(image)],env=env,check=True)
            if traversal:
                width,height=(594,363) if i<2 else (392,310)
                x=(12,614,12,414,816)[i]
                y=12 if i<2 else 435
            else:
                x=margin+(i%2)*(width+gap);y=margin+(i//2)*(height+caption+gap)
            with Image.open(image) as frame:
                canvas.paste(ImageOps.fit(frame.convert('RGB'),(width,height),method=Image.Resampling.LANCZOS),(x,y))
            label=Image.new('RGB',(width//2,caption//2),'#302c2c')
            ImageDraw.Draw(label).text((7,5),name,font=font,fill='#e8dbb7')
            canvas.paste(label.resize((width,caption),Image.Resampling.NEAREST),(x,y+height))
    canvas.save(output,quality=93,subsampling=0)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable',type=Path,default=ROOT/'build/dungeon_xr')
    parser.add_argument('--output',type=Path)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--traversal',action='store_true',help='Capture movement challenges in a 2 × 1.5 m tracked room')
    mode.add_argument('--services',action='store_true',help='Capture the smithy, sewing room and refectory')
    mode.add_argument('--walks',action='store_true',help='Capture compact gallery routes and their tracked paths')
    args=parser.parse_args()
    filename='service-rooms.jpg' if args.services else 'gallery-walks.jpg' if args.walks else 'dungeon-traversal.jpg' if args.traversal else 'dungeon-districts.jpg'
    output=args.output or ROOT/'review'/filename
    if args.services:
        capture_services(args.executable.resolve(),output)
    elif args.walks:
        capture_walks(args.executable.resolve(),output)
    else:
        capture(args.executable.resolve(),output,args.traversal)
