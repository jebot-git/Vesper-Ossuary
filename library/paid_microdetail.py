"""Neutral high-frequency detail distilled from local paid albedo swatches.

Only small, checked-in swatches are needed at rebuild time. Existing texture
motifs stay authoritative; atlas borders taper to zero before gutters are made.
"""
from pathlib import Path
from functools import lru_cache
import numpy as np
from PIL import Image,ImageFilter
ROOT=Path(__file__).resolve().parents[1]
MAP={'leather':'leather','cloth':'cloth','velvet':'cloth',
     'iron':'metal','brass':'metal','steel':'metal'}
@lru_cache(maxsize=None)
def detail(kind,size):
    source=Image.open(ROOT/'textures/paid-equipment-swatches'/f'{kind}.png').convert('L')
    source=source.resize((size,size),Image.Resampling.BICUBIC)
    signal=np.asarray(source,dtype=np.float32)-np.asarray(source.filter(ImageFilter.GaussianBlur(3)),dtype=np.float32)
    sigma=float(signal.std())
    if sigma>1e-6:signal=signal/sigma
    signal=np.clip(signal,-1.8,1.8)
    # Softly taper the patch, keeping existing atlas gutters and edge tiling.
    axis=np.sqrt(np.maximum(0,np.sin(np.linspace(0,np.pi,size,dtype=np.float32))))
    return signal*axis[:,None]*axis[None,:]
def apply(name,tile):
    kind=MAP.get(name)
    if not kind:return tile
    data=np.asarray(tile,dtype=np.float32)
    # Preserve dark embroidery, linework, and high highlights; fine texture
    # modulates only the middle field rather than painting over its symbols.
    mask=np.clip((data-185)/30,0,1)*np.clip((252-data)/20,0,1)
    return np.clip(data+detail(kind,data.shape[0])*mask*4.,0,255).astype(np.uint8)
