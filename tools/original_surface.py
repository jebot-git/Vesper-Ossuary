"""Apply donor art to canonical GLBs while retaining their original material selectors."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from tempfile import NamedTemporaryFile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
BASE = "_VESPER_BASE_COLOR"
DTYPES = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
LANES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def load_glb(path):
    data = Path(path).read_bytes()
    magic, version, size, json_size, kind = struct.unpack_from("<4sIII4s", data)
    if (magic, version, size, kind) != (b"glTF", 2, len(data), b"JSON"):
        raise ValueError(f"{path}: expected glTF 2 binary")
    doc = json.loads(data[20:20+json_size])
    size, tag = struct.unpack_from("<I4s", data, 20+json_size)
    blob = data[28+json_size:]
    if tag != b"BIN\0" or size != len(blob):
        raise ValueError(f"{path}: invalid binary chunk")
    return doc, blob


def read_array(doc, blob, index):
    """Return the stored accessor components, respecting interleaving and accessor offset."""
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dtype = np.dtype(DTYPES[a["componentType"]])
    lanes = LANES[a["type"]]
    return np.ndarray((a["count"], lanes), dtype=dtype, buffer=blob,
                      offset=view.get("byteOffset", 0)+a.get("byteOffset", 0),
                      strides=(view.get("byteStride", lanes*dtype.itemsize), dtype.itemsize))


def layout_hash(doc, blob, primitive):
    digest = hashlib.sha256(b"VESPER-GEOMETRY-v1\0")
    attrs = primitive["attributes"]
    for tag, index, dtype in [("POSITION", attrs["POSITION"], "<f4"),
                              ("TEXCOORD_0", attrs["TEXCOORD_0"], "<f4"),
                              ("INDICES", primitive["indices"], "<u4")]:
        array = np.asarray(read_array(doc, blob, index), dtype=dtype)
        if tag == "INDICES":
            array = array.ravel()
        digest.update(tag.encode("ascii")+b"\0")
        digest.update(struct.pack("<I", array.ndim))
        digest.update(struct.pack("<"+"Q"*array.ndim, *array.shape))
        digest.update(array.tobytes(order="C"))
    return digest.hexdigest()


def apply_surface(record):
    path = ROOT / record["target"]
    payload_path = ROOT / record["rgb"]
    if hashlib.sha256(payload_path.read_bytes()).hexdigest() != record["rgb_sha256"]:
        raise ValueError(f"{payload_path}: projection hash differs from manifest")
    rgb = np.load(payload_path, allow_pickle=False)
    doc, blob = load_glb(path)
    mesh, = doc["meshes"]
    primitive, = mesh["primitives"]
    if layout_hash(doc, blob, primitive) != record["layout_sha256"]:
        raise ValueError(f"{path}: original geometry changed; regenerate its donor projection")
    attrs = primitive["attributes"]
    n = doc["accessors"][attrs["POSITION"]]["count"]
    if rgb.shape != (n, 3) or rgb.dtype != np.uint8:
        raise ValueError(f"{path}: expected {n} linear RGB byte triples")
    base_index = attrs.get(BASE, attrs["COLOR_0"])
    original = read_array(doc, blob, base_index)
    rgba = np.full((n, 4), 255, dtype=np.uint8)
    rgba[:, :3] = rgb
    if original.shape[1] == 4:
        a = original[:, 3]
        if original.dtype.kind != "f":
            a = a / np.iinfo(original.dtype).max
        rgba[:, 3] = np.rint(a.clip(0, 1)*255).astype(np.uint8)
    payload = rgba.tobytes()
    data = bytearray(blob)
    if BASE in attrs:
        accessor = doc["accessors"][attrs["COLOR_0"]]
        view = doc["bufferViews"][accessor["bufferView"]]
        if accessor["componentType"] != 5121 or accessor["type"] != "VEC4" or view["byteLength"] != len(payload):
            raise ValueError(f"{path}: unexpected previously projected color layout")
        offset = view["byteOffset"]
        if data[offset:offset+len(payload)] == payload:
            return
        data[offset:offset+len(payload)] = payload
    else:
        data.extend(b"\0" * (-len(data) % 4))
        attrs[BASE] = base_index
        attrs["COLOR_0"] = len(doc["accessors"])
        doc["accessors"].append({"bufferView": len(doc["bufferViews"]), "componentType": 5121,
                                 "normalized": True, "count": n, "type": "VEC4"})
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": len(payload),
                                   "target": 34962})
        data.extend(payload)
    write_glb(path, doc, data)


def write_glb(path, doc, data):
    doc["buffers"][0]["byteLength"] = len(data)
    info = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode()
    info += b" " * (-len(info) % 4)
    chunks = struct.pack("<I4s", len(info), b"JSON")+info+struct.pack("<I4s", len(data), b"BIN\0")+data
    with NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(struct.pack("<4sII", b"glTF", 2, 12+len(chunks))+chunks)
        filename = Path(tmp.name)
    filename.chmod(path.stat().st_mode & 0o777)
    filename.replace(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("groups", nargs="*", default=["denizens", "equipment"])
    args = parser.parse_args()
    for group in args.groups:
        manifest = ROOT / "art-upgrades" / group / "manifest.json"
        records = json.loads(manifest.read_text())["models"]
        armour_targets = set()
        for record in records.values():
            apply_surface(record)
            if record["target"].startswith("armour/assets/"):
                armour_targets.add(record["target"])
        if armour_targets:
            catalog = ROOT / "armour/catalog.json"
            data = json.loads(catalog.read_text())
            for suit in data["sets"].values():
                for piece in suit["pieces"].values():
                    if piece["asset"] in armour_targets:
                        path = ROOT / piece["asset"]
                        doc, _ = load_glb(path)
                        primitive, = doc["meshes"][0]["primitives"]
                        piece["triangles"] = doc["accessors"][primitive["indices"]]["count"] // 3
                        piece["sha256"] = hashlib.sha256(path.read_bytes()).hexdigest()
            catalog.write_text(json.dumps(data, indent=2) + "\n")
        print(f"Applied {len(records)} original {group} surfaces")


if __name__ == "__main__":
    main()
