"""Downloads and caches 1K CC0 PBR textures and props from Poly Haven, and optimizes existing heavy GLTFs."""
import concurrent.futures
import io
import json
import math
import os
import struct
import urllib.request
import numpy as np
from PIL import Image
from gltf_pbr_builder import simplify_pos_nrm_uv, normalize_rows

CACHE_DIR = os.path.join(os.path.dirname(__file__), ".cache")
TEX_PBR_DIR = os.path.join("assets", "textures", "pbr")

POLYHAVEN_TEXTURES = [
    "concrete_floor_worn_001",
    "concrete_floor_02",
    "asphalt_02",
    "red_brick",
    "metal_plate",
    "corrugated_iron",
    "rust_coarse_01",
    "painted_metal_shutter",
    "sandstone_blocks_05",
    "coast_sand_rocks_02",
    "plywood",
    "dark_wood",
    "green_metal_rust",
]

POLYHAVEN_PROPS = [
    ("Barrel_01", "assets/models/props/barrel_ph.glb", 2600),
    ("power_box_01", "assets/models/props/power_box.glb", 2800),
    ("steel_frame_shelves_01", "assets/models/props/steel_shelves.glb", 2800),
    ("boulder_01", "assets/models/props/boulder_desert.glb", 2200),
]


def fetch_bytes(url):
    req = urllib.request.Request(url, headers={"User-Agent": "IronlineAAAPipeline/1.0"})
    with urllib.request.urlopen(req, timeout=20) as r:
        return r.read()


def _download_one_tex_pack(name):
    tdir = os.path.join(TEX_PBR_DIR, name)
    os.makedirs(tdir, exist_ok=True)
    bc_p = os.path.join(tdir, "diff_512.jpg")
    nrm_p = os.path.join(tdir, "nor_gl_512.png")
    arm_p = os.path.join(tdir, "arm_512.jpg")
    if os.path.exists(bc_p) and os.path.exists(nrm_p) and os.path.exists(arm_p):
        return f"{name}: cached"
    files = json.loads(fetch_bytes(f"https://api.polyhaven.com/files/{name}").decode("utf-8"))
    for key, out_path, is_png in (("Diffuse", bc_p, False), ("nor_gl", nrm_p, True), ("arm", arm_p, False)):
        url = files[key]["1k"]["jpg"]["url"] if "jpg" in files[key]["1k"] else files[key]["1k"]["png"]["url"]
        raw = fetch_bytes(url)
        im = Image.open(io.BytesIO(raw)).convert("RGB")
        if im.size[0] > 512:
            im = im.resize((512, 512), Image.Resampling.LANCZOS)
        if is_png:
            im.save(out_path, format="PNG", optimize=True)
        else:
            im.save(out_path, format="JPEG", quality=88, optimize=True)
    return f"{name}: ok"


def ensure_polyhaven_textures():
    os.makedirs(TEX_PBR_DIR, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
        for msg in ex.map(_download_one_tex_pack, POLYHAVEN_TEXTURES):
            print("[PolyHaven Tex]", msg)


def _acc_to_np(gltf, bin_buf, acc_idx):
    acc = gltf["accessors"][acc_idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    count = acc["count"]
    ctype = acc["componentType"]
    dtype_map = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    comp_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
    dt = np.dtype(dtype_map[ctype])
    nc = comp_map[acc["type"]]
    stride = bv.get("byteStride", dt.itemsize * nc)
    if stride == dt.itemsize * nc:
        arr = np.frombuffer(bin_buf, dtype=dt, count=count * nc, offset=off).reshape(count, nc).copy()
    else:
        arr = np.zeros((count, nc), dtype=dt)
        for i in range(count):
            s = off + i * stride
            arr[i] = np.frombuffer(bin_buf, dtype=dt, count=nc, offset=s)
    return arr if nc > 1 else arr.reshape(-1)


def _euler_deg_mat3(rot_deg):
    rx, ry, rz = [math.radians(a) for a in rot_deg]
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float32)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float32)
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float32)
    return Rz @ Ry @ Rx


def optimize_gltf_to_glb(src_path, dst_glb, target_tris=3500, max_tex=512, scale_mul=1.0, rot_deg=None, center_origin=False):
    """Loads any .gltf or .glb, simplifies oversized geometry cleanly, downsizes textures, and packs crisp .glb."""
    ext = os.path.splitext(src_path)[1].lower()
    src_dir = os.path.dirname(src_path)
    if ext == ".glb":
        with open(src_path, "rb") as f:
            f.read(12)
            clen, _ = struct.unpack("<2I", f.read(8))
            gltf = json.loads(f.read(clen).decode("utf-8"))
            blen, _ = struct.unpack("<2I", f.read(8))
            bin_buf = f.read(blen)
    else:
        with open(src_path, "r", encoding="utf-8") as f:
            gltf = json.load(f)
        uri = gltf["buffers"][0]["uri"]
        with open(os.path.join(src_dir, uri), "rb") as f:
            bin_buf = f.read()

    # Load and optimize textures
    images_out = []
    out_bin = bytearray()
    bvs_out = []

    def align4():
        while len(out_bin) % 4 != 0:
            out_bin.append(0)

    def push_bv(data, target=None):
        align4()
        off = len(out_bin)
        out_bin.extend(data)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target is not None:
            bv["target"] = target
        idx = len(bvs_out)
        bvs_out.append(bv)
        return idx

    bvs_src = gltf.get("bufferViews", [])
    img_remap = {}
    for orig_idx, im in enumerate(gltf.get("images", [])):
        pil = None
        if "uri" in im and not im["uri"].startswith("data:"):
            p = os.path.join(src_dir, im["uri"])
            pil = Image.open(p)
        elif "uri" in im and im["uri"].startswith("data:") and "," in im["uri"]:
            import base64
            pil = Image.open(io.BytesIO(base64.b64decode(im["uri"].split(",", 1)[1])))
        elif "bufferView" in im:
            bv = bvs_src[im["bufferView"]]
            raw = bin_buf[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
            pil = Image.open(io.BytesIO(raw))
        if pil is not None:
            if max(pil.size) > max_tex:
                sc = max_tex / float(max(pil.size))
                pil = pil.resize((max(4, int(pil.width * sc)), max(4, int(pil.height * sc))), Image.Resampling.LANCZOS)
            is_png = "nor" in (im.get("name", "") + im.get("uri", "")).lower() or pil.mode == "RGBA"
            buf = io.BytesIO()
            if is_png:
                pil.convert("RGBA" if pil.mode == "RGBA" else "RGB").save(buf, format="PNG", optimize=True)
                mime = "image/png"
            else:
                pil.convert("RGB").save(buf, format="JPEG", quality=86, optimize=True)
                mime = "image/jpeg"
            bv_i = push_bv(buf.getvalue())
            img_remap[orig_idx] = len(images_out)
            images_out.append({"bufferView": bv_i, "mimeType": mime})

    texs_out = []
    for t in gltf.get("textures", []):
        nt = {}
        if "source" in t and t["source"] in img_remap:
            nt["source"] = img_remap[t["source"]]
        elif len(images_out) > 0:
            nt["source"] = 0
        texs_out.append(nt)

    # Compute world transforms per mesh node? Usually simple transform or root
    nodes = gltf.get("nodes", [])
    parent = {}
    for ni, n in enumerate(nodes):
        for ch in n.get("children", []):
            parent[ch] = ni

    def node_mat(ni):
        M = np.eye(4, dtype=np.float32)
        chain = []
        cur = ni
        while cur is not None:
            chain.append(cur)
            cur = parent.get(cur)
        for k in reversed(chain):
            nd = nodes[k]
            if "matrix" in nd:
                L = np.array(nd["matrix"], dtype=np.float32).reshape(4, 4).T
            else:
                L = np.eye(4, dtype=np.float32)
                t = nd.get("translation", [0, 0, 0])
                s = nd.get("scale", [1, 1, 1])
                q = nd.get("rotation", [0, 0, 0, 1])
                x, y, z, w = q
                R = np.array([
                    [1 - 2*(y*y + z*z), 2*(x*y - z*w), 2*(x*z + y*w)],
                    [2*(x*y + z*w), 1 - 2*(x*x + z*z), 2*(y*z - x*w)],
                    [2*(x*z - y*w), 2*(y*z + x*w), 1 - 2*(x*x + y*y)],
                ], dtype=np.float32)
                L[:3, :3] = R * np.array(s, dtype=np.float32)[None, :]
                L[:3, 3] = np.array(t, dtype=np.float32)
            M = M @ L
        return M

    # Collect & merge primitives per material after applying node transforms
    total_src_tris = sum(
        gltf["accessors"][p["indices"]]["count"] // 3
        for m in gltf.get("meshes", []) for p in m.get("primitives", []) if "indices" in p
    )
    ratio = min(1.0, float(target_tris) / max(1, total_src_tris))

    acc_out = []
    prims_out = []
    # Also ensure every Poly Haven material with metallicRoughnessTexture has occlusionTexture mapped identically if ARM
    mats_out = json.loads(json.dumps(gltf.get("materials", [])))
    for gm in mats_out:
        pbr = gm.get("pbrMetallicRoughness", {})
        if "metallicRoughnessTexture" in pbr and "occlusionTexture" not in gm:
            gm["occlusionTexture"] = {"index": pbr["metallicRoughnessTexture"]["index"]}

    tot_out_tris = 0
    extra_R = _euler_deg_mat3(rot_deg) if rot_deg is not None else np.eye(3, dtype=np.float32)
    all_positions = []
    for ni, n in enumerate(nodes):
        if "mesh" not in n:
            continue
        M = node_mat(ni)
        R3 = M[:3, :3]
        R_n = np.linalg.inv(R3).T
        mesh = gltf["meshes"][n["mesh"]]
        for p in mesh["primitives"]:
            attrs = p["attributes"]
            pos = _acc_to_np(gltf, bin_buf, attrs["POSITION"]).astype(np.float32)
            pos = ((pos @ R3.T + M[:3, 3]) * scale_mul) @ extra_R.T
            nrm = _acc_to_np(gltf, bin_buf, attrs["NORMAL"]).astype(np.float32) if "NORMAL" in attrs else np.tile([0, 1, 0], (len(pos), 1)).astype(np.float32)
            nrm = normalize_rows((nrm @ R_n.T) @ extra_R.T)
            uv = _acc_to_np(gltf, bin_buf, attrs["TEXCOORD_0"]).astype(np.float32) if "TEXCOORD_0" in attrs else np.zeros((len(pos), 2), dtype=np.float32)
            if "indices" in p:
                idx = _acc_to_np(gltf, bin_buf, p["indices"]).astype(np.uint32)
            else:
                idx = np.arange(len(pos), dtype=np.uint32)
            prim_tris = len(idx) // 3
            ptarg = max(120, int(prim_tris * ratio))
            pos, nrm, uv, idx = simplify_pos_nrm_uv(pos, nrm, uv, idx, ptarg)
            tot_out_tris += len(idx) // 3
            all_positions.append(pos)

            pmin = [float(x) for x in pos.min(axis=0)]
            pmax = [float(x) for x in pos.max(axis=0)]
            bv_p = push_bv(pos.tobytes(), 34962)
            bv_n = push_bv(nrm.tobytes(), 34962)
            bv_u = push_bv(uv.tobytes(), 34962)
            use16 = len(pos) < 65535
            ia = idx.astype(np.uint16) if use16 else idx
            bv_i = push_bv(ia.tobytes(), 34963)
            ap = len(acc_out); acc_out.append({"bufferView": bv_p, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": pmin, "max": pmax})
            an = len(acc_out); acc_out.append({"bufferView": bv_n, "componentType": 5126, "count": len(nrm), "type": "VEC3"})
            au = len(acc_out); acc_out.append({"bufferView": bv_u, "componentType": 5126, "count": len(uv), "type": "VEC2"})
            ai = len(acc_out); acc_out.append({"bufferView": bv_i, "componentType": 5123 if use16 else 5125, "count": len(ia), "type": "SCALAR"})
            prims_out.append({"attributes": {"POSITION": ap, "NORMAL": an, "TEXCOORD_0": au}, "indices": ai, "material": p.get("material", 0)})

    root_trans = [0.0, 0.0, 0.0]
    if center_origin and all_positions:
        merged = np.vstack(all_positions)
        center = (merged.min(axis=0) + merged.max(axis=0)) * 0.5
        root_trans = [float(-center[0]), float(-center[1]), float(-center[2])]

    out_gltf = {
        "asset": {"version": "2.0", "generator": "IronlineMeshOptimizer"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": os.path.splitext(os.path.basename(dst_glb))[0], "mesh": 0, **({"translation": root_trans} if center_origin else {})}],
        "meshes": [{"primitives": prims_out}],
        "materials": mats_out,
        "textures": texs_out,
        "images": images_out,
        "accessors": acc_out,
        "bufferViews": bvs_out,
        "buffers": [{"byteLength": len(out_bin)}],
    }
    jbytes = json.dumps(out_gltf, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "
    align4()
    total = 12 + 8 + len(jbytes) + 8 + len(out_bin)
    os.makedirs(os.path.dirname(dst_glb), exist_ok=True)
    with open(dst_glb, "wb") as f:
        f.write(struct.pack("<3I", 0x46546C67, 2, total))
        f.write(struct.pack("<2I", len(jbytes), 0x4E4F534A))
        f.write(jbytes)
        f.write(struct.pack("<2I", len(out_bin), 0x004E4942))
        f.write(out_bin)
    print(f"[Opt] {os.path.basename(src_path)} -> {dst_glb}: {total_src_tris} -> {tot_out_tris} tris ({os.path.getsize(dst_glb)//1024} KB)")


def download_and_optimize_polyhaven_props(force=False):
    os.makedirs(CACHE_DIR, exist_ok=True)
    for asset_id, out_glb, targ_tris in POLYHAVEN_PROPS:
        if os.path.exists(out_glb) and not force:
            continue
        pdir = os.path.join(CACHE_DIR, asset_id)
        os.makedirs(pdir, exist_ok=True)
        files = json.loads(fetch_bytes(f"https://api.polyhaven.com/files/{asset_id}").decode("utf-8"))
        ginfo = files["gltf"]["1k"]["gltf"]
        gpath = os.path.join(pdir, f"{asset_id}_1k.gltf")
        with open(gpath, "wb") as f:
            f.write(fetch_bytes(ginfo["url"]))
        for rel, finfo in ginfo.get("include", {}).items():
            dst = os.path.join(pdir, rel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as f:
                f.write(fetch_bytes(finfo["url"]))
        optimize_gltf_to_glb(gpath, out_glb, target_tris=targ_tris, max_tex=512)


if __name__ == "__main__":
    ensure_polyhaven_textures()
    download_and_optimize_polyhaven_props()
    # Optimize bloated existing Poly Haven GLTFs in-place (preserving original external gltf references, wait - updating asset paths OR optimizing in place!)
    for gltf_p, targ in [
        ("assets/models/props/concrete_road_barrier/concrete_road_barrier.gltf", 2400),
        ("assets/models/props/concrete_road_barrier_02/concrete_road_barrier_02.gltf", 2200),
        ("assets/models/props/old_military_crate/old_military_crate.gltf", 2800),
        ("assets/models/props/industrial_storage_cart/industrial_storage_cart.gltf", 3000),
        ("assets/models/props/covered_car/covered_car.gltf", 4200),
        ("assets/models/weapons/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf", 6500),
        ("assets/models/weapons/service_pistol/service_pistol.gltf", 6500),
    ]:
        if os.path.exists(gltf_p):
            out_glb = gltf_p.replace(".gltf", ".glb")
            if not os.path.exists(out_glb):
                optimize_gltf_to_glb(gltf_p, out_glb, target_tris=targ, max_tex=512)
