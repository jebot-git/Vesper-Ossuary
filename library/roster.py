"""Canonical role registry for the shipping asset pack."""
from . import armory,beasts,denizens,visitor,oculus,wards
from pathlib import Path
START={
    'warden':('Infirmary Warden','denizen',3000),
    'vesper_tollfork':('Vesper Tollfork','melee',1000),
    'mercy_phial':('Mercy Phial','inventory',500),'lancet_key':('Lancet Key','inventory',500),
    'wake_register':('Wake Register','inventory',500),'vigil_arch':('Vigil Arch','dungeon',800),
    'ward_sconce':('Ward Sconce','dungeon',800),'gallery_bay':('Gallery Bay','dungeon',800),
    'offering_font':('Offering Font','dungeon',1800)}
def all_assets():
    rows={}
    def add(slug,title,category,dir,cap,description=''):
        if slug in rows: raise ValueError('Duplicate ID '+slug)
        rows[slug]={'name':title,'role':category,'file':(Path('assets')/dir/(slug+'.glb')).as_posix(),
                    'triangle_cap':cap}
        if description: rows[slug]['description']=description
    for slug,(title,role,cap) in START.items(): add(slug,title,role,'',cap)
    for module,role in [(beasts,'beast'),(denizens,'denizen'),(visitor,'apparition'),(oculus,'apparition')]:
        for slug,title in module.ROSTER.items():
            add(slug,title,role,'enemies',5000,getattr(module,'DESCRIPTIONS',{}).get(slug,''))
    for role,group in [('melee',armory.MELEE),('ranged',armory.RANGED)]:
        for slug,title in group.items(): add(slug,title,role,'weapons',2800)
    for slug,title in wards.ROSTER.items():
        item=slug in wards.PICKUPS
        add(slug,title,'inventory' if item else 'dungeon','items' if item else 'dungeon',1200)
    return rows
