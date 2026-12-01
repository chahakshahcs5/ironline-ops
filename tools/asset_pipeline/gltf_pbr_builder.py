"""Shared procedural & scanned PBR glTF/GLB mesh builder and simplifier."""
import io
import json
import math
import os
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def normalize_rows(v):
    n = np.linalg.norm(v, axis=1, keepdims=True)
    return v / np.maximum(n, 1e-8)


class MeshBuilder:
    """Builds multi-material glTF meshes with clean UVs and smooth or crisp normals."""

    def __init__(self):
        self.primitives = []  # list of dicts: pos, nrm, uv, idx, mat

    def add_mesh(self, pos, nrm, uv, idx, mat=0):
        pos = np.asarray(pos, dtype=np.float32)
        nrm = normalize_rows(np.asarray(nrm, dtype=np.float32))
        uv = np.asarray(uv, dtype=np.float32)
        idx = np.asarray(idx, dtype=np.uint32)
        self.primitives.append({
            "pos": pos, "nrm": nrm, "uv": uv, "idx": idx, "mat": int(mat)
        })

    def add_box(self, center, size, mat=0, uv_scale=1.0, rot_xyz=(0.0, 0.0, 0.0), bevel=0.0):
        cx, cy, cz = center
        sx, sy, sz = size
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        if bevel > 0.0:
            b = min(bevel, hx * 0.35, hy * 0.35, hz * 0.35)
            # 3-tier chamfered box via extruded rounded rect profiles
            return self.add_chamfer_box(center, size, b, mat=mat, uv_scale=uv_scale, rot_xyz=rot_xyz)

        # 6 faces, 4 verts each = 24 verts
        faces = [
            # normal, tangentU, tangentV, uLen, vLen
            ((1, 0, 0), (0, 0, -1), (0, 1, 0), sz, sy, hx),
            ((-1, 0, 0), (0, 0, 1), (0, 1, 0), sz, sy, hx),
            ((0, 1, 0), (1, 0, 0), (0, 0, -1), sx, sz, hy),
            ((0, -1, 0), (1, 0, 0), (0, 0, 1), sx, sz, hy),
            ((0, 0, 1), (1, 0, 0), (0, 1, 0), sx, sy, hz),
            ((0, 0, -1), (-1, 0, 0), (0, 1, 0), sx, sy, hz),
        ]
        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        R = euler_matrix(*rot_xyz)
        for vi, (n, tu, tv, lu, lv, dist) in enumerate(faces):
            nv = np.array(n, dtype=np.float32)
            tuv = np.array(tu, dtype=np.float32)
            tvv = np.array(tv, dtype=np.float32)
            pts = [
                nv * dist - tuv * (lu * 0.5) - tvv * (lv * 0.5),
                nv * dist + tuv * (lu * 0.5) - tvv * (lv * 0.5),
                nv * dist + tuv * (lu * 0.5) + tvv * (lv * 0.5),
                nv * dist - tuv * (lu * 0.5) + tvv * (lv * 0.5),
            ]
            base = len(pos_list)
            for p, uvc in zip(pts, [(0, 0), (lu * uv_scale, 0), (lu * uv_scale, lv * uv_scale), (0, lv * uv_scale)]):
                pr = R @ p + np.array([cx, cy, cz], dtype=np.float32)
                nr = R @ nv
                pos_list.append(pr)
                nrm_list.append(nr)
                uv_list.append(uvc)
            idx_list.extend([base, base + 1, base + 2, base, base + 2, base + 3])
        self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_chamfer_box(self, center, size, bevel=0.004, mat=0, uv_scale=1.0, rot_xyz=(0.0, 0.0, 0.0)):
        """Builds an 8-beveled smooth-edged machined block aligned in local X/Y/Z."""
        sx, sy, sz = size
        hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
        b = min(bevel, hx * 0.42, hy * 0.42, hz * 0.42)
        if b <= 1e-5:
            return self.add_box(center, size, mat=mat, uv_scale=uv_scale, rot_xyz=rot_xyz, bevel=0.0)
        # Octagonal YZ profile extruded along X with front/back bevel caps
        yc, zc = hy - b, hz - b
        # loop CCW in YZ (looking down +X? let's build right-handed: +Y up, +Z right -> normal outward)
        prof_yz = [
            (yc + b, -zc), (yc + b, zc),
            (yc, zc + b), (-yc, zc + b),
            (-(yc + b), zc), (-(yc + b), -zc),
            (-yc, -(zc + b)), (yc, -(zc + b)),
        ]
        #Wait: (y,z) order -> flip to make CCW outward when extruding from x0 to x1
        xs = [-hx, -hx + b, hx - b, hx]
        # rings shrink at ends for X bevel
        shrinks = [b, 0.0, 0.0, b]
        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        rings = []
        peri = 2.0 * (sy + sz)
        for xi, (x, sh) in enumerate(zip(xs, shrinks)):
            y0, z0 = max(0.0, hy - b - sh), max(0.0, hz - b - sh)
            bb = b if sh == 0.0 else b * 0.2
            pts_yz = [
                (y0 + bb, -z0), (y0 + bb, z0),
                (y0, z0 + bb), (-y0, z0 + bb),
                (-(y0 + bb), z0), (-(y0 + bb), -z0),
                (-y0, -(z0 + bb)), (y0, -(z0 + bb)),
            ]
            ring = []
            acc_d = 0.0
            for k, (py, pz) in enumerate(pts_yz):
                if k > 0:
                    py0, pz0 = pts_yz[k - 1]
                    acc_d += math.hypot(py - py0, pz - pz0)
                ring.append((np.array([x, py, pz], dtype=np.float32), acc_d))
            rings.append(ring)

        R = euler_matrix(*rot_xyz)
        cvec = np.array(center, dtype=np.float32)
        base = 0
        # side strips between rings
        for ri in range(len(rings) - 1):
            r0, r1 = rings[ri], rings[ri + 1]
            npts = len(r0)
            for k in range(npts):
                kn = (k + 1) % npts
                p00, d00 = r0[k]
                p01, d01 = r0[kn]
                p10, d10 = r1[k]
                p11, d11 = r1[kn]
                if kn == 0:
                    d01 = d00 + np.linalg.norm(p01 - p00)
                    d11 = d10 + np.linalg.norm(p11 - p10)
                # outward normal: edge_x x edge_ring? check sign:
                e_x = p10 - p00
                e_r = p01 - p00
                n = np.cross(e_x, e_r)
                nl = np.linalg.norm(n)
                if nl < 1e-7:
                    continue
                n = n / nl
                mid = (p00 + p01 + p10 + p11) * 0.25
                if np.dot(n, mid) < 0:
                    n = -n
                # Pick quad winding whose CCW triangle normal points along outward normal n!
                tri_n = np.cross(p01 - p00, p11 - p00)
                if np.dot(tri_n, n) >= 0:
                    quad = [p00, p01, p11, p10]
                    q_uv = [(p00[0] * uv_scale, d00 * uv_scale),
                            (p01[0] * uv_scale, d01 * uv_scale),
                            (p11[0] * uv_scale, d11 * uv_scale),
                            (p10[0] * uv_scale, d10 * uv_scale)]
                else:
                    quad = [p00, p10, p11, p01]
                    q_uv = [(p00[0] * uv_scale, d00 * uv_scale),
                            (p10[0] * uv_scale, d10 * uv_scale),
                            (p11[0] * uv_scale, d11 * uv_scale),
                            (p01[0] * uv_scale, d01 * uv_scale)]
                bidx = len(pos_list)
                for pt, uvc in zip(quad, q_uv):
                    pos_list.append(R @ pt + cvec)
                    nrm_list.append(R @ n)
                    uv_list.append(uvc)
                idx_list.extend([bidx, bidx + 1, bidx + 2, bidx, bidx + 2, bidx + 3])

        # end caps
        for ri, sign in ((0, -1.0), (len(rings) - 1, 1.0)):
            r = rings[ri]
            n = np.array([sign, 0.0, 0.0], dtype=np.float32)
            nr = R @ n
            cx_cap = r[0][0][0]
            c_idx = len(pos_list)
            pos_list.append(R @ np.array([cx_cap, 0.0, 0.0], dtype=np.float32) + cvec)
            nrm_list.append(nr)
            uv_list.append((0.5 * sz * uv_scale, 0.5 * sy * uv_scale))
            ring_start = len(pos_list)
            for pt, _ in r:
                pos_list.append(R @ pt + cvec)
                nrm_list.append(nr)
                uv_list.append(((pt[2] + hz) * uv_scale, (pt[1] + hy) * uv_scale))
            npts = len(r)
            for k in range(npts):
                kn = (k + 1) % npts
                p1 = r[k][0]
                p2 = r[kn][0]
                tri_n = np.cross(p1 - np.array([cx_cap, 0, 0]), p2 - np.array([cx_cap, 0, 0]))
                if np.dot(tri_n, n) >= 0:
                    idx_list.extend([c_idx, ring_start + k, ring_start + kn])
                else:
                    idx_list.extend([c_idx, ring_start + kn, ring_start + k])
        if pos_list:
            self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_cylinder(self, p0, p1, r0, r1=None, segs=18, mat=0, cap0=True, cap1=True, uv_scale=1.0):
        """Smooth cylinder/cone/frustum from p0 to p1."""
        if r1 is None:
            r1 = r0
        p0 = np.asarray(p0, dtype=np.float32)
        p1 = np.asarray(p1, dtype=np.float32)
        axis = p1 - p0
        length = float(np.linalg.norm(axis))
        if length < 1e-6:
            return
        d = axis / length
        up = np.array([0.0, 1.0, 0.0], dtype=np.float32) if abs(d[1]) < 0.92 else np.array([1.0, 0.0, 0.0], dtype=np.float32)
        u = np.cross(up, d)
        u /= np.linalg.norm(u)
        v = np.cross(d, u)
        dr = (r0 - r1) / length

        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        ring0, ring1 = [], []
        for i in range(segs + 1):
            ang = (2.0 * math.pi * i) / segs
            ca, sa = math.cos(ang), math.sin(ang)
            rad_dir = u * ca + v * sa
            snrm = rad_dir + d * dr
            snrm /= max(np.linalg.norm(snrm), 1e-6)
            u_coord = (i / segs) * max(r0, r1) * 2.0 * math.pi * uv_scale
            idx0 = len(pos_list)
            pos_list.append(p0 + rad_dir * r0)
            nrm_list.append(snrm)
            uv_list.append((u_coord, 0.0))
            ring0.append(idx0)

            idx1 = len(pos_list)
            pos_list.append(p1 + rad_dir * r1)
            nrm_list.append(snrm)
            uv_list.append((u_coord, length * uv_scale))
            ring1.append(idx1)

        for i in range(segs):
            a0, b0 = ring0[i], ring0[i + 1]
            a1, b1 = ring1[i], ring1[i + 1]
            # check winding with outward normal
            e1 = pos_list[b0] - pos_list[a0]
            e2 = pos_list[a1] - pos_list[a0]
            fn = np.cross(e1, e2)
            out = (pos_list[a0] - p0)
            if np.dot(fn, out) >= 0:
                idx_list.extend([a0, b0, b1, a0, b1, a1])
            else:
                idx_list.extend([a0, b1, b0, a0, a1, b1])

        for do_cap, pt, rad, n_sign in ((cap0, p0, r0, -d), (cap1, p1, r1, d)):
            if not do_cap or rad <= 1e-6:
                continue
            ci = len(pos_list)
            pos_list.append(pt)
            nrm_list.append(n_sign)
            uv_list.append((0.5 * rad * uv_scale, 0.5 * rad * uv_scale))
            cring = []
            for i in range(segs + 1):
                ang = (2.0 * math.pi * i) / segs
                rad_dir = u * math.cos(ang) + v * math.sin(ang)
                cring.append(len(pos_list))
                pos_list.append(pt + rad_dir * rad)
                nrm_list.append(n_sign)
                uv_list.append(((0.5 + 0.5 * math.cos(ang)) * rad * uv_scale, (0.5 + 0.5 * math.sin(ang)) * rad * uv_scale))
            for i in range(segs):
                fn = np.cross(pos_list[cring[i]] - pt, pos_list[cring[i + 1]] - pt)
                if np.dot(fn, n_sign) >= 0:
                    idx_list.extend([ci, cring[i], cring[i + 1]])
                else:
                    idx_list.extend([ci, cring[i + 1], cring[i]])

        self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_lathe(self, profile_rz, axis_p0, axis_p1, segs=24, mat=0, uv_scale=1.0):
        """Revolves [(t_along_axis_0..1, radius)] around segment axis_p0->axis_p1."""
        p0 = np.asarray(axis_p0, dtype=np.float32)
        p1 = np.asarray(axis_p1, dtype=np.float32)
        axis = p1 - p0
        length = float(np.linalg.norm(axis))
        d = axis / max(length, 1e-6)
        up = np.array([0.0, 1.0, 0.0], dtype=np.float32) if abs(d[1]) < 0.92 else np.array([1.0, 0.0, 0.0], dtype=np.float32)
        u = np.cross(up, d)
        u /= np.linalg.norm(u)
        v = np.cross(d, u)

        nprof = len(profile_rz)
        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        grid = []
        for pi, (t, r) in enumerate(profile_rz):
            # slope dr/ds for normal
            t_prev, r_prev = profile_rz[max(0, pi - 1)]
            t_next, r_next = profile_rz[min(nprof - 1, pi + 1)]
            ds = (t_next - t_prev) * length
            dr = (r_next - r_prev)
            row = []
            for si in range(segs + 1):
                ang = (2.0 * math.pi * si) / segs
                rad_dir = u * math.cos(ang) + v * math.sin(ang)
                if r < 1e-5:
                    n = -d if pi == 0 else d
                else:
                    n = rad_dir * ds - d * dr
                    nl = np.linalg.norm(n)
                    n = (n / nl) if nl > 1e-7 else rad_dir
                row.append(len(pos_list))
                pos_list.append(p0 + d * (t * length) + rad_dir * r)
                nrm_list.append(n)
                uv_list.append(((si / segs) * max(0.05, r) * 6.28 * uv_scale, t * length * uv_scale))
            grid.append(row)

        for pi in range(nprof - 1):
            for si in range(segs):
                a, b = grid[pi][si], grid[pi][si + 1]
                c, dd = grid[pi + 1][si], grid[pi + 1][si + 1]
                mid_n = nrm_list[a] + nrm_list[b] + nrm_list[c] + nrm_list[dd]
                # pick outward triangles
                n1 = np.cross(pos_list[b] - pos_list[a], pos_list[dd] - pos_list[a])
                if np.dot(n1, mid_n) >= 0:
                    idx_list.extend([a, b, dd, a, dd, c])
                else:
                    idx_list.extend([a, dd, b, a, c, dd])
        self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_curved_tube(self, spine_pts, radii, segs=12, mat=0, cap0=True, cap1=True, uv_scale=1.0):
        """Sweeps circular cross-sections along a 3D polyline."""
        pts = [np.asarray(p, dtype=np.float32) for p in spine_pts]
        if isinstance(radii, (int, float)):
            rads = [float(radii)] * len(pts)
        else:
            rads = [float(r) for r in radii]
        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        rings = []
        acc_s = 0.0
        prev_u = None
        for k, (pt, rad) in enumerate(zip(pts, rads)):
            if k == 0:
                tang = pts[1] - pts[0]
            elif k == len(pts) - 1:
                tang = pts[-1] - pts[-2]
            else:
                tang = pts[k + 1] - pts[k - 1]
                acc_s += float(np.linalg.norm(pts[k] - pts[k - 1]))
            if k == len(pts) - 1 and k > 0:
                acc_s += float(np.linalg.norm(pts[k] - pts[k - 1]))
            tang /= max(float(np.linalg.norm(tang)), 1e-6)
            if prev_u is None:
                ref = np.array([0.0, 0.0, 1.0], dtype=np.float32) if abs(tang[2]) < 0.9 else np.array([0.0, 1.0, 0.0], dtype=np.float32)
                u = np.cross(ref, tang)
            else:
                u = prev_u - tang * np.dot(prev_u, tang)
                if np.linalg.norm(u) < 1e-5:
                    u = np.cross(np.array([1.0, 0.0, 0.0], dtype=np.float32), tang)
            u /= np.linalg.norm(u)
            v = np.cross(tang, u)
            prev_u = u
            ring = []
            for s in range(segs + 1):
                ang = (2.0 * math.pi * s) / segs
                n = u * math.cos(ang) + v * math.sin(ang)
                ring.append(len(pos_list))
                pos_list.append(pt + n * rad)
                nrm_list.append(n)
                uv_list.append(((s / segs) * max(0.02, rad) * 6.28 * uv_scale, acc_s * uv_scale))
            rings.append(ring)

        for k in range(len(rings) - 1):
            for s in range(segs):
                a, b = rings[k][s], rings[k][s + 1]
                c, d = rings[k + 1][s], rings[k + 1][s + 1]
                mid_n = nrm_list[a] + nrm_list[d]
                fn = np.cross(pos_list[b] - pos_list[a], pos_list[d] - pos_list[a])
                if np.dot(fn, mid_n) >= 0:
                    idx_list.extend([a, b, d, a, d, c])
                else:
                    idx_list.extend([a, d, b, a, c, d])
        # end caps
        for do_cap, pt, ring, tang in (
            (cap0, pts[0], rings[0], -(pts[1] - pts[0])),
            (cap1, pts[-1], rings[-1], (pts[-1] - pts[-2])),
        ):
            if not do_cap:
                continue
            tang = tang / max(float(np.linalg.norm(tang)), 1e-6)
            ci = len(pos_list)
            pos_list.append(pt)
            nrm_list.append(tang)
            uv_list.append((0.5, 0.5))
            for s in range(segs):
                pA, pB = pos_list[ring[s]], pos_list[ring[s + 1]]
                ia = len(pos_list)
                pos_list.append(pA); nrm_list.append(tang); uv_list.append((0.0, 0.0))
                ib = len(pos_list)
                pos_list.append(pB); nrm_list.append(tang); uv_list.append((1.0, 0.0))
                fn = np.cross(pA - pt, pB - pt)
                if np.dot(fn, tang) >= 0:
                    idx_list.extend([ci, ia, ib])
                else:
                    idx_list.extend([ci, ib, ia])
        self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_curved_mag_loft(self, spine_xy, width_x=0.056, thick_z=0.022, mat=0, uv_scale=8.0):
        """Sweeps a smooth beveled rectangular magazine cross-section continuously along 2D XY spine points (with zero gaps)."""
        pts = [np.array([p[0], p[1], 0.0], dtype=np.float32) for p in spine_xy]
        hx = width_x * 0.5
        hz = thick_z * 0.5
        b = min(hx, hz) * 0.22
        local_ring = [
            (hx - b, -hz), (hx, -hz + b), (hx, hz - b), (hx - b, hz),
            (-hx + b, hz), (-hx, hz - b), (-hx, -hz + b), (-hx + b, -hz),
        ]
        rings = []
        centers = []
        for k, pt in enumerate(pts):
            if k == 0:
                t = pts[1] - pts[0]
            elif k == len(pts) - 1:
                t = pts[-1] - pts[-2]
            else:
                t = pts[k + 1] - pts[k - 1]
            tx, ty = float(t[0]), float(t[1])
            tl = max(math.hypot(tx, ty), 1e-6)
            tx /= tl; ty /= tl
            # In XY plane, forward perpendicular is (+ty, -tx) -> tangent orthogonal frame
            nx, ny = -ty, tx
            ring = []
            for rx, rz in local_ring:
                ring.append(pt + np.array([nx * rx, ny * rx, rz], dtype=np.float32))
            rings.append(ring)
            centers.append(pt)
        pos_list, nrm_list, uv_list, idx_list = [], [], [], []
        npts = len(local_ring)
        for ri in range(len(rings) - 1):
            r0, r1 = rings[ri], rings[ri + 1]
            c_mid = 0.5 * (centers[ri] + centers[ri + 1])
            for k in range(npts):
                kn = (k + 1) % npts
                p00, p01 = r0[k], r0[kn]
                p10, p11 = r1[k], r1[kn]
                out = 0.25 * (p00 + p01 + p10 + p11) - c_mid
                n = np.cross(p01 - p00, p11 - p00)
                if np.dot(n, out) < 0:
                    quad = [p00, p10, p11, p01]
                    n = np.cross(p10 - p00, p11 - p00)
                else:
                    quad = [p00, p01, p11, p10]
                nl = np.linalg.norm(n)
                if nl < 1e-7:
                    continue
                n = n / nl
                bidx = len(pos_list)
                for pt in quad:
                    pos_list.append(pt)
                    nrm_list.append(n)
                    uv_list.append((pt[0] * uv_scale, pt[1] * uv_scale))
                idx_list.extend([bidx, bidx + 1, bidx + 2, bidx, bidx + 2, bidx + 3])
        # Bottom floorplate cap
        bot = rings[-1]
        c_bot = centers[-1]
        dn = pts[-1] - pts[-2]
        dn = dn / max(float(np.linalg.norm(dn)), 1e-6)
        ci = len(pos_list)
        pos_list.append(c_bot); nrm_list.append(dn); uv_list.append((0.5, 0.5))
        rs = len(pos_list)
        for pt in bot:
            pos_list.append(pt); nrm_list.append(dn); uv_list.append((pt[0] * uv_scale, pt[2] * uv_scale))
        for k in range(npts):
            kn = (k + 1) % npts
            if np.dot(np.cross(bot[k] - c_bot, bot[kn] - c_bot), dn) >= 0:
                idx_list.extend([ci, rs + k, rs + kn])
            else:
                idx_list.extend([ci, rs + kn, rs + k])
        self.add_mesh(pos_list, nrm_list, uv_list, idx_list, mat=mat)

    def add_stair_flight(self, x0, y0, x1, y1, z_center, width, step_count=10, mat=0, uv_scale=0.5):
        """Builds solid walkable staircase flight with closed stringers cleanly."""
        dx = (x1 - x0) / step_count
        dy = (y1 - y0) / step_count
        for i in range(step_count):
            sx = x0 + dx * (i + 0.5)
            h = (i + 1) * dy
            sy = y0 + h * 0.5
            self.add_box((sx, sy, z_center), (abs(dx) * 1.05, max(0.08, h), width), mat=mat, uv_scale=uv_scale)

    def add_picatinny_rail(self, x0, x1, y_base, z_center=0.0, width=0.022, height=0.008, pitch=0.014, mat=0):
        """Adds crisp machined 1913 Picatinny rail spine + cross-slots along X."""
        length = x1 - x0
        xc = 0.5 * (x0 + x1)
        self.add_chamfer_box((xc, y_base + height * 0.35, z_center), (length, height * 0.7, width * 0.82), bevel=0.0012, mat=mat, uv_scale=8.0)
        count = max(2, int(length / pitch))
        tooth_w = pitch * 0.56
        for i in range(count):
            tx = x0 + (i + 0.5) * (length / count)
            self.add_chamfer_box((tx, y_base + height * 0.82, z_center), (tooth_w, height * 0.36, width), bevel=0.0008, mat=mat, uv_scale=12.0)

    def export_glb(self, out_path, materials, name="Asset"):
        """Packs all primitives + PIL textures cleanly into a compact binary GLB."""
        # Merge primitives sharing same material for fewer draw calls!
        merged = {}
        for p in self.primitives:
            m = p["mat"]
            if m not in merged:
                merged[m] = {"pos": [], "nrm": [], "uv": [], "idx": [], "voff": 0}
            dst = merged[m]
            voff = dst["voff"]
            dst["pos"].append(p["pos"])
            dst["nrm"].append(p["nrm"])
            dst["uv"].append(p["uv"])
            dst["idx"].append(p["idx"] + voff)
            dst["voff"] += len(p["pos"])

        bin_buf = bytearray()
        buffer_views = []
        accessors = []
        images = []
        textures = []
        gltf_mats = []

        def align4():
            while len(bin_buf) % 4 != 0:
                bin_buf.append(0)

        def push_bv(data_bytes, target=None):
            align4()
            off = len(bin_buf)
            bin_buf.extend(data_bytes)
            bv = {"buffer": 0, "byteOffset": off, "byteLength": len(data_bytes)}
            if target is not None:
                bv["target"] = target
            idx = len(buffer_views)
            buffer_views.append(bv)
            return idx

        def push_img(pil_img, fmt="JPEG", quality=88):
            buf = io.BytesIO()
            if fmt.upper() == "PNG":
                pil_img.save(buf, format="PNG", optimize=True)
                mime = "image/png"
            else:
                pil_img.convert("RGB").save(buf, format="JPEG", quality=quality, optimize=True)
                mime = "image/jpeg"
            bv_idx = push_bv(buf.getvalue())
            im_idx = len(images)
            images.append({"bufferView": bv_idx, "mimeType": mime})
            tex_idx = len(textures)
            textures.append({"source": im_idx})
            return tex_idx

        for mat_spec in materials:
            gm = {
                "name": mat_spec.get("name", f"mat_{len(gltf_mats)}"),
                "pbrMetallicRoughness": {
                    "baseColorFactor": [float(x) for x in mat_spec.get("baseColorFactor", [1, 1, 1, 1])],
                    "metallicFactor": float(mat_spec.get("metallicFactor", 1.0)),
                    "roughnessFactor": float(mat_spec.get("roughnessFactor", 1.0)),
                },
                "doubleSided": bool(mat_spec.get("doubleSided", False)),
            }
            if mat_spec.get("baseColorTex") is not None:
                gm["pbrMetallicRoughness"]["baseColorTexture"] = {
                    "index": push_img(mat_spec["baseColorTex"], fmt=mat_spec.get("bcFmt", "JPEG"))
                }
            if mat_spec.get("armTex") is not None:
                ti = push_img(mat_spec["armTex"], fmt=mat_spec.get("armFmt", "JPEG"))
                gm["pbrMetallicRoughness"]["metallicRoughnessTexture"] = {"index": ti}
                gm["occlusionTexture"] = {"index": ti}
            if mat_spec.get("normalTex") is not None:
                gm["normalTexture"] = {"index": push_img(mat_spec["normalTex"], fmt="PNG")}
            if mat_spec.get("emissiveTex") is not None:
                gm["emissiveTexture"] = {"index": push_img(mat_spec["emissiveTex"], fmt="PNG")}
            if "emissiveFactor" in mat_spec:
                gm["emissiveFactor"] = [float(x) for x in mat_spec["emissiveFactor"]]
            if mat_spec.get("alphaMode"):
                gm["alphaMode"] = mat_spec["alphaMode"]
            gltf_mats.append(gm)

        prims_json = []
        for mat_idx in sorted(merged.keys()):
            d = merged[mat_idx]
            pos = np.vstack(d["pos"]).astype(np.float32)
            nrm = normalize_rows(np.vstack(d["nrm"]).astype(np.float32))
            uv = np.vstack(d["uv"]).astype(np.float32)
            idx = np.concatenate(d["idx"]).astype(np.uint32)

            pmin = [float(x) for x in pos.min(axis=0)]
            pmax = [float(x) for x in pos.max(axis=0)]

            bv_pos = push_bv(pos.tobytes(), 34962)
            bv_nrm = push_bv(nrm.tobytes(), 34962)
            bv_uv = push_bv(uv.tobytes(), 34962)
            use_u16 = len(pos) < 65535
            idx_arr = idx.astype(np.uint16) if use_u16 else idx
            bv_idx = push_bv(idx_arr.tobytes(), 34963)

            acc_pos = len(accessors)
            accessors.append({"bufferView": bv_pos, "componentType": 5126, "count": len(pos), "type": "VEC3", "min": pmin, "max": pmax})
            acc_nrm = len(accessors)
            accessors.append({"bufferView": bv_nrm, "componentType": 5126, "count": len(nrm), "type": "VEC3"})
            acc_uv = len(accessors)
            accessors.append({"bufferView": bv_uv, "componentType": 5126, "count": len(uv), "type": "VEC2"})
            acc_idx = len(accessors)
            accessors.append({"bufferView": bv_idx, "componentType": 5123 if use_u16 else 5125, "count": len(idx_arr), "type": "SCALAR"})

            prims_json.append({
                "attributes": {"POSITION": acc_pos, "NORMAL": acc_nrm, "TEXCOORD_0": acc_uv},
                "indices": acc_idx,
                "material": mat_idx,
            })

        gltf = {
            "asset": {"version": "2.0", "generator": "IronlineAAAPipeline"},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"name": name, "mesh": 0}],
            "meshes": [{"name": name, "primitives": prims_json}],
            "materials": gltf_mats,
            "textures": textures,
            "images": images,
            "accessors": accessors,
            "bufferViews": buffer_views,
            "buffers": [{"byteLength": len(bin_buf)}],
        }
        jbytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
        while len(jbytes) % 4 != 0:
            jbytes += b" "
        align4()
        total_len = 12 + 8 + len(jbytes) + 8 + len(bin_buf)
        os.makedirs(os.path.dirname(out_path), exist_ok=True)
        with open(out_path, "wb") as f:
            f.write(struct.pack("<3I", 0x46546C67, 2, total_len))
            f.write(struct.pack("<2I", len(jbytes), 0x4E4F534A))
            f.write(jbytes)
            f.write(struct.pack("<2I", len(bin_buf), 0x004E4942))
            f.write(bin_buf)
        tot_tris = sum(len(d["idx"]) for d in merged.values())
        # calculate exact tris
        tri_c = sum(sum(len(x) for x in d["idx"]) // 3 for d in merged.values())
        return tri_c


def euler_matrix(rx, ry, rz):
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float32)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float32)
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float32)
    return Rz @ Ry @ Rx


def height_to_normal_pil(height01, strength=3.0):
    """Converts [0..1] 2D float heightfield to seamless tangent-space RGB normal PIL image."""
    h = np.asarray(height01, dtype=np.float32)
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
    nx = -dx
    ny = -dy
    nz = np.ones_like(h)
    inv = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([(nx * inv * 0.5 + 0.5) * 255.0, (ny * inv * 0.5 + 0.5) * 255.0, (nz * inv * 0.5 + 0.5) * 255.0], axis=-1)
    return Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")


def tileable_fbm(size, seed=1, octaves=4, base_freq=8):
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 0.5
    tot = 0.0
    for o in range(octaves):
        freq = base_freq * (2 ** o)
        grid = rng.random((freq, freq), dtype=np.float32)
        im = Image.fromarray((grid * 255.0).astype(np.uint8)).resize((size, size), Image.Resampling.BICUBIC)
        acc += (np.asarray(im, dtype=np.float32) / 255.0) * amp
        tot += amp
        amp *= 0.5
    return np.clip(acc / max(tot, 1e-5), 0.0, 1.0)


def make_weapon_pbr_set(style="parkerized", size=512, seed=11):
    """Generates rich seamless PBR textures for military hardware: gunmetal, anodized, polymer, tan, brass, chrome, wood, optic_glass, tritium."""
    fbm = tileable_fbm(size, seed=seed, octaves=5, base_freq=6)
    micro = tileable_fbm(size, seed=seed + 97, octaves=3, base_freq=32)
    # Brushed directional streaks along U
    rng = np.random.default_rng(seed + 31)
    rows = rng.normal(0.0, 1.0, (size, 1)).astype(np.float32)
    brushed = np.clip(0.5 + 0.22 * rows + 0.28 * (micro - 0.5), 0.0, 1.0)

    if style == "parkerized":
        col = np.array([58, 62, 68], dtype=np.float32) + (fbm[..., None] - 0.5) * 18 + (brushed[..., None] - 0.5) * 14
        rough = np.clip(0.32 + 0.18 * fbm + 0.08 * (1.0 - brushed), 0.22, 0.56)
        metal = np.full((size, size), 0.88, dtype=np.float32)
        hgt = 0.45 * micro + 0.25 * brushed
        n_str = 2.2
    elif style == "blued_steel":
        col = np.array([34, 40, 50], dtype=np.float32) + (brushed[..., None] - 0.5) * 20
        rough = np.clip(0.20 + 0.12 * fbm, 0.14, 0.38)
        metal = np.full((size, size), 0.94, dtype=np.float32)
        hgt = 0.35 * brushed + 0.15 * micro
        n_str = 1.6
    elif style == "chrome_bolt":
        col = np.array([185, 190, 198], dtype=np.float32) + (brushed[..., None] - 0.5) * 26
        rough = np.clip(0.14 + 0.10 * fbm, 0.08, 0.28)
        metal = np.full((size, size), 0.98, dtype=np.float32)
        hgt = 0.25 * brushed
        n_str = 1.1
    elif style == "fde_tan":
        col = np.array([154, 134, 98], dtype=np.float32) + (fbm[..., None] - 0.5) * 22
        rough = np.clip(0.42 + 0.16 * micro, 0.34, 0.62)
        metal = np.full((size, size), 0.55, dtype=np.float32)
        hgt = 0.5 * micro + 0.2 * fbm
        n_str = 2.4
    elif style == "polymer":
        # tactical stippled polymer (diamond/pebble grain)
        y, x = np.mgrid[0:size, 0:size]
        stipple = 0.5 + 0.28 * np.sin((x + y) * 0.55) * np.sin((x - y) * 0.55)
        col = np.array([36, 38, 42], dtype=np.float32) + (stipple[..., None] - 0.5) * 14 + (fbm[..., None] - 0.5) * 10
        rough = np.clip(0.68 + 0.14 * (1.0 - stipple), 0.52, 0.88)
        metal = np.full((size, size), 0.04, dtype=np.float32)
        hgt = 0.6 * stipple + 0.25 * micro
        n_str = 4.0
    elif style == "od_green":
        col = np.array([72, 84, 58], dtype=np.float32) + (fbm[..., None] - 0.5) * 18 + (micro[..., None] - 0.5) * 10
        rough = np.clip(0.62 + 0.18 * micro, 0.45, 0.84)
        metal = np.full((size, size), 0.12, dtype=np.float32)
        hgt = 0.45 * micro + 0.3 * fbm
        n_str = 2.6
    elif style == "walnut":
        y, x = np.mgrid[0:size, 0:size]
        grain = 0.5 + 0.5 * np.sin(y * 0.14 + fbm * 10.0)
        col = np.array([96, 54, 30], dtype=np.float32) * (0.72 + 0.42 * grain[..., None])
        rough = np.clip(0.46 + 0.22 * (1.0 - grain), 0.34, 0.72)
        metal = np.zeros((size, size), dtype=np.float32)
        hgt = 0.5 * grain + 0.2 * micro
        n_str = 2.5
    elif style == "brass":
        col = np.array([204, 168, 76], dtype=np.float32) + (brushed[..., None] - 0.5) * 24
        rough = np.clip(0.22 + 0.12 * fbm, 0.14, 0.38)
        metal = np.full((size, size), 0.96, dtype=np.float32)
        hgt = 0.3 * brushed
        n_str = 1.4
    elif style == "optic_glass":
        y, x = np.mgrid[0:size, 0:size]
        dx = (x - size * 0.5) / (size * 0.5)
        dy = (y - size * 0.5) / (size * 0.5)
        r = np.sqrt(dx * dx + dy * dy)
        col = np.zeros((size, size, 3), dtype=np.float32)
        col[..., 0] = np.clip(20 + 28 * r, 0, 255)
        col[..., 1] = np.clip(45 + 65 * (1.0 - r * 0.6), 0, 255)
        col[..., 2] = np.clip(95 + 115 * (1.0 - r * 0.4), 0, 255)
        rough = np.full((size, size), 0.06, dtype=np.float32)
        metal = np.full((size, size), 0.45, dtype=np.float32)
        hgt = np.zeros((size, size), dtype=np.float32)
        n_str = 0.2
    elif style == "carbon_glove":
        y, x = np.mgrid[0:size, 0:size]
        weave = ((x // 6 + y // 6) % 2).astype(np.float32) * 0.35 + 0.35
        col = np.array([42, 46, 50], dtype=np.float32) * (0.72 + 0.48 * weave[..., None]) + (micro[..., None] - 0.5) * 12
        rough = np.clip(0.68 + 0.16 * (1.0 - weave), 0.50, 0.88)
        metal = np.full((size, size), 0.08, dtype=np.float32)
        hgt = 0.65 * weave + 0.2 * micro
        n_str = 3.6
    elif style == "sleeve_camo":
        # Muted Charcoal-Olive Crye tactical combat shirt ripstop fabric (subtle micro-weave, zero loud stripes)
        c1 = tileable_fbm(size, seed=seed + 3, octaves=4, base_freq=4)
        y, x = np.mgrid[0:size, 0:size]
        ripstop = 0.92 + 0.08 * (((x % 5 == 0) | (y % 5 == 0)).astype(np.float32))
        col = np.zeros((size, size, 3), dtype=np.float32)
        col[...] = np.array([52, 58, 48], dtype=np.float32)
        col[c1 > 0.54] = np.array([38, 42, 38], dtype=np.float32)
        col[c1 < 0.36] = np.array([68, 70, 58], dtype=np.float32)
        col *= ripstop[..., None]
        rough = np.clip(0.84 + 0.10 * micro, 0.72, 0.96)
        metal = np.full((size, size), 0.02, dtype=np.float32)
        hgt = 0.40 * ripstop + 0.35 * micro
        n_str = 2.2
    elif style == "skin_tactical":
        col = np.array([154, 118, 96], dtype=np.float32) + (fbm[..., None] - 0.5) * 16
        rough = np.full((size, size), 0.66, dtype=np.float32)
        metal = np.zeros((size, size), dtype=np.float32)
        hgt = 0.3 * micro
        n_str = 1.6
    else:
        col = np.array([95, 100, 108], dtype=np.float32) + (fbm[..., None] - 0.5) * 20
        rough = np.full((size, size), 0.45, dtype=np.float32)
        metal = np.full((size, size), 0.8, dtype=np.float32)
        hgt = 0.3 * micro
        n_str = 1.8

    ao = np.clip(0.76 + 0.24 * hgt, 0.55, 1.0)
    bc_img = Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), "RGB")
    arm_arr = np.stack([ao * 255.0, rough * 255.0, metal * 255.0], axis=-1)
    arm_img = Image.fromarray(np.clip(arm_arr, 0, 255).astype(np.uint8), "RGB")
    nrm_img = height_to_normal_pil(hgt, strength=n_str)
    return bc_img, arm_img, nrm_img


def simplify_pos_nrm_uv(pos, nrm, uv, idx, target_tris):
    """Spatial-grid vertex clustering decimator preserving sharp bounds and UVs cleanly."""
    cur_tris = len(idx) // 3
    if cur_tris <= target_tris:
        return pos, nrm, uv, idx
    pmin = pos.min(axis=0)
    pmax = pos.max(axis=0)
    extent = np.maximum(pmax - pmin, 1e-4)
    best = None
    best_diff = 10 ** 9
    lo, hi = 2.0, 520.0
    for use_nrm_hash in (True, False):
        lo_t, hi_t = lo, hi
        for _ in range(12):
            res = 0.5 * (lo_t + hi_t)
            cell = np.max(extent) / res
            q = np.floor((pos - pmin) / max(cell, 1e-6)).astype(np.int64)
            if use_nrm_hash:
                nq = np.sign(nrm + 0.1).astype(np.int64)
                keys = q[:, 0] * 73856093 ^ q[:, 1] * 19349663 ^ q[:, 2] * 83492791 ^ (nq[:, 0] * 17 + nq[:, 1] * 31 + nq[:, 2] * 53)
            else:
                keys = q[:, 0] * 73856093 ^ q[:, 1] * 19349663 ^ q[:, 2] * 83492791
            _, inv, counts = np.unique(keys, return_inverse=True, return_counts=True)
            tri_idx = inv[idx.reshape(-1, 3)]
            valid = (tri_idx[:, 0] != tri_idx[:, 1]) & (tri_idx[:, 1] != tri_idx[:, 2]) & (tri_idx[:, 0] != tri_idx[:, 2])
            ntri = int(valid.sum())
            diff = abs(ntri - target_tris)
            if diff < best_diff and ntri > 40:
                best_diff = diff
                best = (inv, counts, tri_idx[valid])
            if ntri > target_tris:
                hi_t = res
            else:
                lo_t = res
        if best is not None and int(len(best[2])) <= int(target_tris * 1.45):
            break
    if best is not None:
        inv, counts, valid_tris = best
        n_verts = len(counts)
        npos = np.zeros((n_verts, 3), dtype=np.float32)
        nnrm = np.zeros((n_verts, 3), dtype=np.float32)
        nuv = np.zeros((n_verts, 2), dtype=np.float32)
        np.add.at(npos, inv, pos)
        np.add.at(nnrm, inv, nrm)
        np.add.at(nuv, inv, uv)
        c = counts[:, None].astype(np.float32)
        npos /= c
        nuv /= c
        nnrm = normalize_rows(nnrm)
        return npos, nnrm, nuv, valid_tris.reshape(-1).astype(np.uint32)
    return pos, nrm, uv, idx
