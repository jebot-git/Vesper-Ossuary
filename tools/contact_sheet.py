"""Assemble the individual game mesh renders using Pillow."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parents[1]
cards = [
    ('warden','Infirmary warden'), ('vesper_tollfork','Vesper tollfork'), ('offering_font','Offering font'),
    ('mercy_phial','Mercy phial'), ('lancet_key','Lancet key'), ('wake_register','Wake register'),
    ('vigil_arch','Vigil arch'), ('ward_sconce','Ward sconce'), ('gallery_bay','Gallery bay'),
]
sheet = Image.new('RGB',(930,936),'#18171B')
draw = ImageDraw.Draw(sheet)
font = ImageFont.load_default_imagefont()
for i,(name,label) in enumerate(cards):
    path = root/'icons'/f'{name}.png'
    if not path.exists():
        path=root/'review'/'cutouts'/f'{name}.png'
    art = Image.open(path).convert('RGBA')
    art.thumbnail((244,244),Image.Resampling.LANCZOS)
    x,y = (i%3)*310,(i//3)*312
    draw.rectangle((x+6,y+6,x+303,y+304),fill='#26242A')
    sheet.paste(art,(x+155-art.width//2,y+15),art)
    caption = Image.new('RGBA',(150,14))
    pen = ImageDraw.Draw(caption)
    pen.text(((150-pen.textlength(label,font=font))/2,0), label,font=font,fill='#EFE1CA')
    caption = caption.resize((300,28),Image.Resampling.NEAREST)
    sheet.paste(caption,(x+5,y+265),caption)
sheet.save(root/'review'/'asset-sheet.jpg',quality=92)
