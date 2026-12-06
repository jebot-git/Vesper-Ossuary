#!/usr/bin/env python3
"""Render a schematic, music-synchronised view of an exported rhythm chart."""
import argparse
import json
import subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
W, H, FPS = 960, 540, 24
F = {n: n for n in (14, 17, 20, 21, 24, 30)}
BITMAP = ImageFont.load_default_imagefont()
IVORY = '#e2d5b6'; DIM = '#ab9d87'; GOLD = '#c0a172'; RED = '#ad6063'


def choose_window(notes, duration, track_duration):
    starts = [n['time_s'] for n in notes if 0 <= n['time_s'] <= track_duration-duration]
    def score(start):
        rows = [n['mixed'] for n in notes if start <= n['time_s'] < start+duration]
        actions = [row['action'] for row in rows if row['action'] != 'rest']
        pairs = sum((a,b) in [('block','counter'),('intercept','riposte')] for a,b in zip(actions,actions[1:]))
        flanks = {row.get('flank') for row in rows}
        return ('left' in flanks and 'right' in flanks and pairs>0, pairs, len(set(actions)))
    if not starts:raise ValueError('No excerpt fits inside this track')
    result=max(starts, key=score)
    if not score(result)[0]:
        raise ValueError('No fitting excerpt has both flank handoffs and a defence/reply pair; use --start for a specific excerpt')
    return result


class BitmapDraw:
    def __init__(self, image):
        self.image=image
        self.draw=ImageDraw.Draw(image)
    def __getattr__(self, name):
        return getattr(self.draw, name)
    def text(self, position, text, font, fill, anchor=None):
        text=text.replace('·','-').replace('•','-')
        bbox=BITMAP.getbbox(text)
        strip=Image.new('RGBA',(bbox[2]-bbox[0]+2,bbox[3]-bbox[1]+2))
        ImageDraw.Draw(strip).text((1-bbox[0],1-bbox[1]),text,font=BITMAP,fill=fill)
        scale=2 if font<24 else 3
        strip=strip.resize((strip.width*scale,strip.height*scale),Image.Resampling.NEAREST)
        x,y=position
        if anchor=='mm':x-=strip.width/2;y-=strip.height/2
        self.image.paste(strip,(int(x),int(y)),strip)


def centred(draw, position, text, font, fill):
    draw.text(position, text, font=font, fill=fill, anchor='mm')


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--chart', type=Path, default=ROOT/'audio/rhythm/beatmaps/0dd0740b-ba10-4643-ba2f-7690cb9d5c0d.json')
    ap.add_argument('--start', type=float)
    ap.add_argument('--duration', type=float, default=18)
    ap.add_argument('--output', type=Path, default=ROOT/'review/rhythm-choreography.mp4')
    args=ap.parse_args()
    chart=json.loads(args.chart.read_text()); notes=chart['notes']
    manifest=json.loads((ROOT/'audio/rhythm/playlist.json').read_text())
    track=None
    for row in manifest['tracks']:
        if row['audio']==chart['audio']:
            track=row;break
    if track is None:raise ValueError('Chart audio missing in playlist')
    start=args.start if args.start is not None else choose_window(notes,args.duration,track['duration'])
    if start<0 or start+args.duration>track['duration']:raise ValueError('Excerpt outside track')
    audio=ROOT/chart['audio'];args.output.parent.mkdir(parents=True,exist_ok=True)
    ff=subprocess.Popen(['ffmpeg','-nostdin','-v','error','-y','-f','rawvideo','-pix_fmt','rgb24',
        '-s',f'{W}x{H}','-r',str(FPS),'-i','-','-ss',str(start),'-i',str(audio),'-t',str(args.duration),
        '-c:v','libx264','-preset','veryfast','-crf','19','-pix_fmt','yuv420p','-c:a','aac','-b:a','160k',
        '-movflags','+faststart',str(args.output)],stdin=subprocess.PIPE)
    try:
        for frame in range(round(args.duration*FPS)):
            t=start+frame/FPS
            image=Image.new('RGB',(W,H),'#17171a');d=BitmapDraw(image)
            d.text((35,20),'VESPER  /  RHYTHM STUDY',font=F[30],fill=IVORY)
            d.text((36,64),f"{chart['title']}   •   mixed kit   •   chart seed {chart['seed']}",font=F[17],fill=DIM)
            d.text((36,89),'Same phrase - group strikes replace the solo action',font=F[14],fill=DIM)
            for bounds in [(36,120,465,350),(495,120,924,350)]:
                d.rounded_rectangle(bounds,radius=12,fill='#252329',outline='#6e5b49',width=2)
            centred(d,(250,145),'SOLO',F[21],IVORY)
            centred(d,(710,145),'GROUP',F[21],IVORY)
            for x in (250,590,710,830):
                d.ellipse((x-24,210,x+24,258),outline=GOLD,width=3)
                d.line((x,258,x,303),fill=GOLD,width=3)
            upcoming=next((n for n in notes if n['time_s']>=t-.13),None)
            if upcoming:
                action=upcoming['mixed'];delta=upcoming['time_s']-t
                actionText=action['action'].upper();details='  '.join(v.upper().replace('_',' ') for k,v in action.items() if k in ('target','direction'))
                tint=IVORY if abs(delta)<.14 else GOLD
                flank=upcoming['mixed'].get('flank') if upcoming else None
                centred(d,(250,185),actionText,F[21],tint)
                if details:centred(d,(250,328),details,F[17],DIM)
                if flank:
                    centred(d,(710,177),flank.upper()+' STRIKE',F[21],RED)
                    centred(d,(710,198),'LEAN OR GUARD',F[17],IVORY)
                    x=590 if flank=='left' else 830
                    d.ellipse((x-30,204,x+30,264),outline=RED,width=4)
                else:
                    centred(d,(710,185),actionText,F[21],tint)
                    if details:centred(d,(710,328),details,F[17],DIM)
            centred(d,(590,287),'LEFT',F[14],DIM)
            centred(d,(830,287),'RIGHT',F[14],DIM)
            d.text((36,375),'MUSIC TIME / SOLO NOTES',font=F[14],fill=DIM)
            d.text((36,395),f'{int(t//60):02d}:{t%60:05.2f}',font=F[24],fill=IVORY)
            d.line((180,417,920,417),fill='#75695c',width=2)
            visible=0
            for n in notes:
                x=480+(n['time_s']-t)*145
                if 190<=x<=910:
                    active=abs(n['time_s']-t)<.12
                    d.ellipse((x-5,412,x+5,422),fill=IVORY if active else GOLD)
                    if n['mixed']['action']!='rest':
                        centred(d,(x,448+22*(visible%2)),n['mixed']['action'].upper(),F[14],IVORY if active else DIM)
                        visible+=1
            d.line((480,397,480,437),fill=IVORY,width=2)
            d.text((36,500),'Real audio and exported notes · schematic, not gameplay footage',font=F[14],fill=DIM)
            ff.stdin.write(image.tobytes())
    finally:
        ff.stdin.close()
    if ff.wait()!=0:raise RuntimeError('ffmpeg failed')
    print(f'{args.output}  start={start:.3f}s duration={args.duration:.3f}s')


if __name__=='__main__':main()
