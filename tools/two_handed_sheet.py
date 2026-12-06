"""Arrange the twelve current two-hand inventory renders for the equipment guide."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from library.armory import ROSTER
from library.equipment_selection import RIFLES, POLEARMS

def build():
    font=ImageFont.load_default_imagefont()
    sheet=Image.new('RGB',(960,700),'#201e24')
    pen=ImageDraw.Draw(sheet)
    def label(x,y,text,scale=1):
        ink=Image.new('RGBA',(int(font.getlength(text))+2,15))
        ImageDraw.Draw(ink).text((0,0),text,font=font,fill='#efe2cc')
        ink=ink.resize((ink.width*scale,ink.height*scale),Image.Resampling.NEAREST)
        sheet.paste(ink,(x,y),ink)
    for row,(title,group) in enumerate([('Lever rifles',RIFLES),('Polearms',POLEARMS)]):
        y=row*350
        label(14,y+8,title,2)
        for i,key in enumerate(sorted(group)):
            x=(i%3)*320
            y0=y+43+(i//3)*146
            pen.rectangle((x+4,y0,x+316,y0+138),fill='#302d32')
            art=Image.open(ROOT/'icons/weapons'/f'{key}.png').convert('RGBA')
            art=art.crop(art.getchannel('A').getbbox())
            art.thumbnail((282,111),Image.Resampling.LANCZOS)
            sheet.paste(art,(x+(320-art.width)//2,y0+(114-art.height)//2),art)
            label(x+12,y0+117,ROSTER[key].replace('’',"'"))
    sheet.save(ROOT/'review/two-handed-weapons.jpg',quality=93)

if __name__=='__main__':
    build()
