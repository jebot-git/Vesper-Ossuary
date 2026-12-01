"""Append fitted rigid detail to a canonical primitive without re-exporting original animation."""
import hashlib
import sys
from pathlib import Path

import numpy as np
from original_surface import DTYPES, ROOT, load_glb, read_array, write_glb

sys.path.insert(0,str(ROOT))
from library import donor_ornaments
from library.materials import atlas_uv, surface_tint


def fit_file(path, stamp, build_kit, triangle_cap=5000):
    path=Path(path)
    slug=path.stem
    doc, blob=load_glb(path)
    mesh,=doc["meshes"]
    surface,=mesh["primitives"]
    extras=mesh.setdefault("extras",{})
    state=extras.get("vesperFittedOrnament")
    if state and state["recipe"] == stamp:
        return
    if state is None:
        state={"base_attributes":dict(surface["attributes"]), "base_indices":surface["indices"]}
    attrs=state["base_attributes"]
    skin,=doc["skins"]
    names=[doc["nodes"][i]["name"] for i in skin["joints"]]
    bind=read_array(doc,blob,skin["inverseBindMatrices"]).reshape(-1,4,4).transpose(0,2,1)
    # Inverse bind gives the actual joint origin in the mesh's unposed space.
    pivots={}
    for name, matrix in zip(names,bind,strict=True):
        x,y,z=np.linalg.inv(matrix)[:3,3]
        pivots[name]=(x,-z,y)
    kit=build_kit(pivots)
    pos=np.array([(x,z,-y) for x,y,z in kit.verts])
    added={key:[] for key in attrs}
    for face,material,uv in zip(kit.faces,kit.materials,kit.uv,strict=True):
        tint=bytes.fromhex(surface_tint(material))
        c=np.array(list(tint))/255
        color=np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
        for j in range(1,len(face)-1):
            corners=(0,j,j+1)
            a,b,c=pos[[face[i] for i in corners]]
            normal=np.cross(b-a,c-a)
            length=np.linalg.norm(normal)
            if length<1e-10:
                continue
            for i in corners:
                vertex=face[i]
                u,v=atlas_uv(material,uv[i])
                added["POSITION"].append(pos[vertex])
                added["NORMAL"].append(normal/length)
                added["TEXCOORD_0"].append((u,1-v))
                for key in ("COLOR_0","_VESPER_BASE_COLOR"):
                    if key not in added:continue
                    accessor=doc['accessors'][attrs[key]]
                    components=4 if accessor['type']=='VEC4' else 3
                    rgba=np.r_[color,1.] if components==4 else color
                    if accessor['componentType']!=5126:
                        rgba=np.rint(rgba*np.iinfo(DTYPES[accessor['componentType']]).max)
                    added[key].append(rgba)
                added["JOINTS_0"].append((names.index(kit.weights[vertex]),0,0,0))
                added["WEIGHTS_0"].append((1,0,0,0))
    bin_data=bytearray(blob)
    def append(template, data, target):
        base=doc["accessors"][template]
        packed=np.asarray(data,dtype=DTYPES[base["componentType"]])
        bin_data.extend(b"\0" * (-len(bin_data)%4))
        view={"buffer":0,"byteOffset":len(bin_data),"byteLength":packed.nbytes,"target":target}
        bin_data.extend(packed.tobytes())
        new={k:v for k,v in base.items() if k not in ("byteOffset","sparse","min","max")}
        new.update(bufferView=len(doc["bufferViews"]),count=len(packed))
        if "min" in base:
            new["min"]=packed.min(axis=0).reshape(-1).tolist()
            new["max"]=packed.max(axis=0).reshape(-1).tolist()
        doc["bufferViews"].append(view)
        doc["accessors"].append(new)
        return len(doc["accessors"])-1
    surface["attributes"]={}
    for key, accessor in attrs.items():
        original=read_array(doc,blob,accessor)
        additional=np.asarray(added[key])
        if additional.shape[1]!=original.shape[1]:
            raise ValueError(f"{slug}: unsupported {key} layout")
        surface["attributes"][key]=append(accessor,np.vstack((original,additional)),34962)
    indices=read_array(doc,blob,state["base_indices"]).ravel()
    offset=doc["accessors"][attrs["POSITION"]]["count"]
    count=len(added["POSITION"])
    if len(indices)+count>triangle_cap*3 or offset+count>np.iinfo(indices.dtype).max:
        raise ValueError(f"{slug}: ornament exceeds canonical mesh budget")
    surface["indices"]=append(state["base_indices"],np.r_[indices,np.arange(offset,offset+count)],34963)
    state.update(recipe=stamp,added_triangles=count//3)
    extras["vesperFittedOrnament"]=state
    bin_data.extend(b"\0" * (-len(bin_data)%4))
    write_glb(path,doc,bin_data)
    print(slug,count//3,"added triangles")


def fit(slug,stamp):
    fit_file(ROOT/"assets/enemies"/(slug+".glb"),stamp,
             lambda pivots:donor_ornaments.build(slug,pivots))


if __name__=="__main__":
    stamp=hashlib.sha256(Path(donor_ornaments.__file__).read_bytes()).hexdigest()
    for slug in donor_ornaments.RECIPES:
        fit(slug,stamp)
