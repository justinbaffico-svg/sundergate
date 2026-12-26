"""Sculptural mesh kit. Everything is authored in Blender space: X forward, Y hero's left, Z up, metres.

A Part is a small mesh whose vertices carry colour, roughness, metalness, emission, team mask and bone
weights. Builders return Parts; Part methods chain. Model.finish() bakes wear, cavity and AO.
"""
import math
import numpy as np
import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

A = np.asarray
TAU = 2 * math.pi


# ---------------------------------------------------------------- colour and noise
def rgb(h):
    """'#rrggbb' (sRGB) or a linear triple -> linear rgb."""
    if not isinstance(h, str):
        return np.array(h, float)
    c = np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)]) / 255.0
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def _hash(ix, iy, iz, seed):
    n = (ix * 374761393 + iy * 668265263 + iz * 2147483647 + seed * 144665) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    n = ((n ^ (n >> 16)) * 2246822519) & 0xFFFFFFFF
    return (n & 0xFFFF) / 65535.0


def noise(P, freq=1.0, seed=0, octaves=1):
    """Value noise in -1..1."""
    P = np.atleast_2d(A(P, float))
    out = np.zeros(len(P))
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        q = P * freq * (2 ** o) + 31.7 * (o + 1)
        i = np.floor(q).astype(np.int64)
        f = q - i
        f = f * f * (3 - 2 * f)
        r = 0
        for dx in (0, 1):
            for dy in (0, 1):
                for dz in (0, 1):
                    w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                    r = r + w * _hash(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed + o)
        out += amp * (r * 2 - 1)
        tot += amp
        amp *= .5
    return out / tot


def smooth(a, b, x):
    t = np.clip((A(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def norm(v):
    v = A(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def eul(yaw=0, pitch=0, roll=0):
    """Degrees. yaw + turns left, pitch + leans forward, roll + leans to the hero's right."""
    y, p, r = (math.radians(a) for a in (yaw, pitch, roll))
    cy, sy, cp, sp, cr, sr = math.cos(y), math.sin(y), math.cos(p), math.sin(p), math.cos(r), math.sin(r)
    Rz = np.array([[cy, -sy, 0], [sy, cy, 0], [0, 0, 1]])
    Ry = np.array([[cp, 0, sp], [0, 1, 0], [-sp, 0, cp]])
    Rx = np.array([[1, 0, 0], [0, cr, -sr], [0, sr, cr]])
    return Rz @ Ry @ Rx


def frame(d, u):
    """Rotation whose X axis is d and whose Z axis is as close to u as possible."""
    x = norm(d)
    z = A(u, float) - np.dot(u, x) * x
    if np.linalg.norm(z) < 1e-5:
        alt = np.array([0, 0, 1.0]) if abs(x[2]) < .9 else np.array([1.0, 0, 0])
        z = alt - np.dot(alt, x) * x
    z = norm(z)
    return np.stack([x, np.cross(z, x), z], axis=1)


def resample(pts, n, closed=False, linear=False):
    """Catmull-Rom through control rows (k, d) at n evenly spaced parameters."""
    pts = A(pts, float)
    if pts.ndim == 1:
        return resample(pts[:, None], n, closed, linear)[:, 0]
    k = len(pts)
    if k == 1:
        return np.repeat(pts, n, 0)
    if closed:
        t = np.arange(n) * k / n
        i = np.floor(t).astype(int)
        p0, p1, p2, p3 = pts[(i - 1) % k], pts[i % k], pts[(i + 1) % k], pts[(i + 2) % k]
    else:
        t = np.linspace(0, k - 1, n)
        i = np.minimum(np.floor(t).astype(int), k - 2)
        e = np.vstack([2 * pts[0] - pts[1], pts, 2 * pts[-1] - pts[-2]])
        p0, p1, p2, p3 = e[i], e[i + 1], e[i + 2], e[i + 3]
    f = (t - i)[:, None]
    if linear:
        return p1 * (1 - f) + p2 * f
    return .5 * (2 * p1 + (p2 - p0) * f + (2 * p0 - 5 * p1 + 4 * p2 - p3) * f ** 2 + (3 * p1 - p0 - 3 * p2 + p3) * f ** 3)


class Mat(dict):
    """col, rough, metal, emis, team, wear (edge lightening), wearcol, cav (crevice darkening), var (mottle)."""
    def __init__(self, col, rough=.6, metal=0., emis=0., team=0., wear=.3, wearcol=None, cav=.45, var=.07, vfreq=7.):
        super().__init__(col=rgb(col), rough=rough, metal=metal, emis=emis, team=team, wear=wear,
                         wearcol=None if wearcol is None else rgb(wearcol), cav=cav, var=var, vfreq=vfreq)


def swap_side(n):
    return n[:-2] + '_l' if n.endswith('_r') else n[:-2] + '_r' if n.endswith('_l') else n


# ---------------------------------------------------------------- Part
class Part:
    def __init__(self, V, F, UV=None, sharp=42):
        self.V = A(V, float).reshape(-1, 3)
        self.F = [tuple(int(i) for i in f) for f in F]
        n = len(self.V)
        self.UV = np.zeros((n, 2)) if UV is None else A(UV, float)
        self.sharp = sharp
        self.C = np.full((n, 3), .5)
        self.R, self.K, self.E, self.T = np.full(n, .6), np.zeros(n), np.zeros(n), np.zeros(n)
        self.wear, self.cav, self.wearcol = np.zeros(n), np.zeros(n), np.zeros((n, 3))
        self.bones, self.W = [], None
        self.tag = ''

    # -- attributes
    def mat(self, m, where=None):
        n = len(self.V)
        s = np.ones(n, bool) if where is None else A(where)
        col = np.repeat(m['col'][None], n, 0)
        if m['var']:
            v = noise(self.V, m['vfreq'], 5, 2)
            col = col * (1 + m['var'] * 2.2 * v)[:, None]
        wc = m['wearcol'] if m['wearcol'] is not None else np.minimum(m['col'] * 2.2 + .03, 1)
        self.C[s] = col[s]
        self.R[s], self.K[s], self.E[s], self.T[s] = m['rough'], m['metal'], m['emis'], m['team']
        self.wear[s], self.cav[s], self.wearcol[s] = m['wear'], m['cav'], wc
        return self

    def tint(self, col, t, **kw):
        """Blend towards a colour by t (array 0..1 or callable on (V, UV)); kw sets rough/metal/emis/team too."""
        t = np.clip(A(t(self.V, self.UV) if callable(t) else t, float), 0, 1) * np.ones(len(self.V))
        if col is not None:
            self.C += (rgb(col) - self.C) * t[:, None]
        for k, a in (('rough', 'R'), ('metal', 'K'), ('emis', 'E'), ('team', 'T'), ('wear', 'wear')):
            if k in kw:
                arr = getattr(self, a)
                arr += (kw[k] - arr) * t
        return self

    def grad(self, col, p0, p1, amt=1., power=1., **kw):
        """Blend towards col along the axis p0 -> p1."""
        p0, p1 = A(p0, float), A(p1, float)
        d = p1 - p0
        t = np.clip((self.V - p0) @ d / (d @ d), 0, 1) ** power
        return self.tint(col, t * amt, **kw)

    def mottle(self, col, freq=6, lo=0., hi=.5, amt=.7, seed=3, **kw):
        return self.tint(col, smooth(lo, hi, noise(self.V, freq, seed, 2)) * amt, **kw)

    # -- weights
    def bone(self, name):
        self.bones, self.W = [name], np.ones((len(self.V), 1))
        return self

    def skin(self, rig, names, power=4., axis=None):
        """Weights by inverse distance to bone segments. axis=0/1/2 measures along that coordinate only."""
        D = np.stack([seg_dist(self.V, *rig.segment(n)) for n in names], 1)
        w = 1 / np.maximum(D, .004) ** power
        self.bones, self.W = list(names), w / w.sum(1, keepdims=True)
        return self

    def blend(self, a, b, t):
        """Mix two bone names by t (array or callable)."""
        t = np.clip(A(t(self.V, self.UV) if callable(t) else t, float) * np.ones(len(self.V)), 0, 1)
        self.bones, self.W = [a, b], np.stack([1 - t, t], 1)
        return self

    def mixw(self, bone, t):
        """Pull existing weights towards one bone by t."""
        t = np.clip(A(t(self.V, self.UV) if callable(t) else t, float) * np.ones(len(self.V)), 0, 1)
        self.W = self.W * (1 - t)[:, None]
        if bone not in self.bones:
            self.bones = self.bones + [bone]
            self.W = np.hstack([self.W, np.zeros((len(self.V), 1))])
        self.W[:, self.bones.index(bone)] += t
        return self

    def chain(self, names, t, soft=1.):
        """Distribute along a bone chain; t 0..1 over the chain length."""
        t = np.clip(A(t(self.V, self.UV) if callable(t) else t, float), 0, 1) * len(names) - .5
        W = np.zeros((len(self.V), len(names)))
        i = np.clip(np.floor(t).astype(int), 0, len(names) - 1)
        j = np.minimum(i + 1, len(names) - 1)
        f = np.clip(t - i, 0, 1)
        r = np.arange(len(self.V))
        W[r, i] += 1 - f
        W[r, j] += f
        self.bones, self.W = list(names), W
        return self

    # -- transforms
    def move(self, x=0, y=0, z=0):
        self.V = self.V + (A(x, float) if np.ndim(x) else np.array([x, y, z], float))
        return self

    def xf(self, R, p=(0, 0, 0)):
        self.V = self.V @ A(R).T + A(p, float)
        if np.linalg.det(R) < 0:
            self.F = [f[::-1] for f in self.F]
        return self

    def rot(self, yaw=0, pitch=0, roll=0, at=(0, 0, 0)):
        at = A(at, float)
        self.V = (self.V - at) @ eul(yaw, pitch, roll).T + at
        return self

    def scale(self, x, y=None, z=None, at=(0, 0, 0)):
        y = x if y is None else y
        z = x if z is None else z
        return self.move(*(-A(at, float))).xf(np.diag([x, y, z])).move(*at)

    def place(self, p, d, u=(0, 0, 1)):
        """Local X -> d, local Z -> u, origin -> p."""
        return self.xf(frame(d, u), p)

    def deform(self, fn):
        self.V = fn(self.V.copy(), self.UV)
        return self

    def rough_up(self, amp, freq, seed=1, octaves=2, mask=None):
        """Displace along normals with noise."""
        n = vnormals(self.V, self.F)
        d = amp * noise(self.V, freq, seed, octaves)
        if mask is not None:
            d = d * (mask(self.V, self.UV) if callable(mask) else mask)
        self.V = self.V + n * d[:, None]
        return self

    def copy(self):
        q = Part(self.V.copy(), self.F, self.UV.copy(), self.sharp)
        for k in ('C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol'):
            setattr(q, k, getattr(self, k).copy())
        q.bones, q.W, q.tag = list(self.bones), None if self.W is None else self.W.copy(), self.tag
        return q

    def inherit(self, src):
        """Take bone weights from the nearest vertices of an already skinned part (decals, trim)."""
        i = np.array([int(np.argmin(((src.V - v) ** 2).sum(1))) for v in self.V])
        self.bones, self.W = list(src.bones), src.W[i].copy()
        return self

    def border(self, col, fu=0., fv=0., **kw):
        """Paint the trim band made by sheet(trim=(fu, fv))."""
        u, v = self.UV[:, 0], self.UV[:, 1]
        ft, fb = fv if np.ndim(fv) else (0, fv)
        t = (fu > 0) & ((u < fu) | (u > 1 - fu)) | (v < ft) | (v > 1 - fb)
        return self.tint(col, t * 1., **kw)

    def mirror(self):
        q = self.copy()
        q.V[:, 1] *= -1
        q.F = [f[::-1] for f in q.F]
        q.bones = [swap_side(b) for b in q.bones]
        return q

    def facing(self, d):
        """Orient a flat, open piece towards d."""
        return self.flip() if fnormals(self.V, self.F).sum(0) @ A(d, float) < 0 else self

    def flip(self):
        self.F = [f[::-1] for f in self.F]
        return self

    def keep_faces(self, mask):
        """Drop faces (hidden backs, tatters) and any vertices they leave behind."""
        self.F = [f for f, k in zip(self.F, mask) if k]
        used = sorted({i for f in self.F for i in f})
        mp = {o: k for k, o in enumerate(used)}
        self.F = [tuple(mp[i] for i in f) for f in self.F]
        for k in ('V', 'UV', 'C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol'):
            setattr(self, k, getattr(self, k)[used])
        if self.W is not None:
            self.W = self.W[used]
        return self

    def cull(self, fn):
        """Drop faces whose centre satisfies fn(centres, normals)."""
        c = np.array([self.V[list(f)].mean(0) for f in self.F])
        return self.keep_faces(~fn(c, norm(fnormals(self.V, self.F))))

    def subdiv(self, levels=1):
        """Catmull-Clark, keeping UVs. Call before painting and skinning."""
        me = self._bpy()
        ob = bpy.data.objects.new('s', me)
        bpy.context.scene.collection.objects.link(ob)
        m = ob.modifiers.new('s', 'SUBSURF')
        m.levels = levels
        m.boundary_smooth = 'PRESERVE_CORNERS'
        out = _eval(ob)
        return out._as(self)

    def decimate(self, tris):
        """Quadric collapse to about this many triangles. Keeps attributes by nearest source vertex."""
        cur = sum(len(f) - 2 for f in self.F)
        if cur <= tris:
            return self
        ob = bpy.data.objects.new('s', self._bpy())
        bpy.context.scene.collection.objects.link(ob)
        m = ob.modifiers.new('d', 'DECIMATE')
        m.ratio = tris / cur
        q = _eval(ob)
        from mathutils.kdtree import KDTree
        kd = KDTree(len(self.V))
        for i, v in enumerate(self.V):
            kd.insert(v, i)
        kd.balance()
        ix = np.array([kd.find(v)[1] for v in q.V])
        for k in ('C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol', 'UV'):
            setattr(q, k, getattr(self, k)[ix].copy())
        if self.W is not None:
            q.bones, q.W = list(self.bones), self.W[ix].copy()
        q.sharp, q.tag = self.sharp, self.tag
        return q

    def _bpy(self):
        me = bpy.data.meshes.new('p')
        me.from_pydata([tuple(v) for v in self.V], [], self.F)
        for k in (0, 1):
            at = me.attributes.new('uv%d' % k, 'FLOAT', 'POINT')
            at.data.foreach_set('value', self.UV[:, k].astype(np.float32))
        return me

    def _as(self, src):
        self.sharp, self.tag = src.sharp, src.tag
        return self

    @property
    def tris(self):
        return sum(len(f) - 2 for f in self.F)


def _eval(ob):
    dg = bpy.context.evaluated_depsgraph_get()
    me = ob.evaluated_get(dg).to_mesh()
    V = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get('co', V)
    F = [tuple(p.vertices) for p in me.polygons]
    UV = np.zeros((len(me.vertices), 2), np.float32)
    for k in (0, 1):
        at = me.attributes.get('uv%d' % k)
        if at:
            b = np.empty(len(me.vertices), np.float32)
            at.data.foreach_get('value', b)
            UV[:, k] = b
    src = ob.data
    ob.evaluated_get(dg).to_mesh_clear()
    bpy.data.objects.remove(ob)
    bpy.data.meshes.remove(src)
    return Part(V.reshape(-1, 3), F, UV)


def seg_dist(P, a, b):
    a, b = A(a, float), A(b, float)
    d = b - a
    t = np.clip((P - a) @ d / max(d @ d, 1e-9), 0, 1)
    return np.linalg.norm(P - a - t[:, None] * d, axis=1)


def fnormals(V, F):
    """Area-weighted face normals (Newell)."""
    N = np.zeros((len(F), 3))
    for k in set(len(f) for f in F):
        ix = [i for i, f in enumerate(F) if len(f) == k]
        P = V[A([F[i] for i in ix])]
        N[ix] = np.cross(P, np.roll(P, -1, 1)).sum(1) * .5
    return N


def vnormals(V, F):
    fn = fnormals(V, F)
    N = np.zeros_like(V)
    for k in set(len(f) for f in F):
        ix = [i for i, f in enumerate(F) if len(f) == k]
        fa = A([F[i] for i in ix])
        for j in range(k):
            np.add.at(N, fa[:, j], fn[ix])
    return norm(N)


def join(parts):
    """Merge Parts into one (keeps attributes)."""
    parts = [p for p in parts if p is not None]
    q = Part(np.vstack([p.V for p in parts]), [], np.vstack([p.UV for p in parts]), max(p.sharp for p in parts))
    o, F = 0, []
    for p in parts:
        F += [tuple(i + o for i in f) for f in p.F]
        o += len(p.V)
    q.F = F
    for k in ('C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol'):
        setattr(q, k, np.concatenate([getattr(p, k) for p in parts]))
    if all(p.W is not None for p in parts):
        q.bones = sorted({b for p in parts for b in p.bones})
        q.W = np.zeros((o, len(q.bones)))
        o = 0
        for p in parts:
            for j, b in enumerate(p.bones):
                q.W[o:o + len(p.V), q.bones.index(b)] += p.W[:, j]
            o += len(p.V)
    return q


# ---------------------------------------------------------------- builders
def grid(P, closed_u=False, closed_v=False, UV=None, sharp=42):
    """P is (nv, nu, 3). Faces wind so that u x v points outward for a counter-clockwise ring rising in v."""
    P = A(P, float)
    nv, nu = P.shape[:2]
    F = []
    for j in range(nv if closed_v else nv - 1):
        for i in range(nu if closed_u else nu - 1):
            a, b = j * nu + i, j * nu + (i + 1) % nu
            c, d = ((j + 1) % nv) * nu + (i + 1) % nu, ((j + 1) % nv) * nu + i
            F.append((a, b, c, d))
    if UV is None:
        uu, vv = np.meshgrid(np.arange(nu) / (nu if closed_u else max(nu - 1, 1)), np.arange(nv) / max(nv - 1, 1))
        UV = np.stack([uu, vv], -1)
    return Part(P.reshape(-1, 3), F, UV.reshape(-1, 2), sharp)


def _frames(path, up):
    T = np.gradient(path, axis=0)
    T = norm(T)
    u = A(up, float) if up is not None else (np.array([0, 0, 1.0]) if abs(T[0][2]) < .9 else np.array([1.0, 0, 0]))
    U, R = [], []
    for t in T:
        u = u - (u @ t) * t
        if np.linalg.norm(u) < 1e-6:
            u = np.cross(t, [1, 0, 0]) if abs(t[0]) < .9 else np.cross(t, [0, 1, 0])
        u = norm(u)
        U.append(u)
        R.append(np.cross(t, u))
    return T, A(U), A(R)


def tube(path, r, seg=10, n=None, up=None, caps='rr', sect=None, twist=0., sharp=None, linear=False):
    """Skin a tube along a path. r: scalar, list of radii, or list of (across, along-up) radii.
    caps: two chars for start/end: r round, f flat, p point, o open. sect: superellipse power or [(x, y)...] outline."""
    path = A(path, float)
    n = n or len(path)
    P = resample(path, n, linear=linear)
    r = A(r, float)
    if r.ndim == 0:
        r = np.array([[r, r]] * 2)
    elif r.ndim == 1:
        r = np.stack([r, r], 1)
    r = np.maximum(resample(r, n, linear=linear), 1e-4)
    T, U, S = _frames(P, up)
    if sect is None or np.isscalar(sect):
        a = np.arange(seg) * TAU / seg
        e = 2 / (sect or 2)
        c, s = np.cos(a), np.sin(a)
        O = np.stack([np.sign(c) * np.abs(c) ** e, np.sign(s) * np.abs(s) ** e], 1)
        sharp = sharp or max(66, 360 / seg + 14)
    else:
        O = A(sect, float)
        sharp = sharp or 62
        seg = len(O)
    rows, vv = [], np.linspace(0, 1, n)
    for k in range(n):
        w = math.radians(twist) * vv[k]
        ox, oy = O[:, 0] * r[k, 0], O[:, 1] * r[k, 1]
        x, y = ox * math.cos(w) - oy * math.sin(w), ox * math.sin(w) + oy * math.cos(w)
        rows.append(P[k] + x[:, None] * S[k] + y[:, None] * U[k])
    # S x U = -T so ring order must be reversed to wind outward
    rows = [q[::-1] for q in rows]
    rows, vv = list(rows), list(vv)
    def cap(end):
        kind = caps[1 if end else 0]
        k = n - 1 if end else 0
        t = T[k] if end else -T[k]
        ring, rr = rows[-1] if end else rows[0], r[k].min()
        if kind == 'r':
            extra = [P[k] + (ring - P[k]) * .72 + t * rr * .62]
            tip = P[k] + t * rr * .88
        elif kind == 'p':
            extra, tip = [], P[k] + t * rr * 2
        else:
            extra, tip = [], P[k]
        return extra, tip
    base = grid(np.stack(rows), closed_u=True, sharp=sharp)
    V, F, UV = list(base.V), list(base.F), list(base.UV)
    for end in (0, 1):
        if caps[end] == 'o':
            continue
        extra, tip = cap(end)
        ring = [(n - 1) * seg + i if end else i for i in range(seg)]
        for ex in extra:
            o = len(V)
            V += list(ex)
            UV += [UV[i] for i in ring]
            new = list(range(o, o + seg))
            for i in range(seg):
                q = (ring[i], ring[(i + 1) % seg], new[(i + 1) % seg], new[i])
                F.append(q if end else q[::-1])
            ring = new
        V.append(tip)
        UV.append((0, float(end)))
        for i in range(seg):
            q = (ring[i], ring[(i + 1) % seg], len(V) - 1)
            F.append(q if end else q[::-1])
    return Part(V, F, UV, sharp)


def lathe(profile, seg=20, n=None, axis='z', arc=(0, 360), sq=2., linear=True, sharp=72):
    """Revolve [(radius, height)...] about an axis. sq > 2 squares the ring off."""
    pr = A(profile, float)
    if n:
        pr = resample(pr, n, linear=linear)
    full = abs(arc[1] - arc[0]) >= 360
    a = np.radians(arc[0] + (arc[1] - arc[0]) * np.arange(seg) / (seg if full else seg - 1))
    c, s = np.cos(a), np.sin(a)
    if sq != 2:
        k = (np.abs(c) ** sq + np.abs(s) ** sq) ** (-1 / sq)
        c, s = c * k, s * k
    P = np.stack([np.stack([c * r, s * r, np.full(seg, h)], 1) for r, h in pr])
    p = grid(P, closed_u=full, sharp=sharp)
    p = weld(p)
    if axis == 'x':
        p.xf(A([[0, 0, 1], [1, 0, 0], [0, 1, 0]]))
    elif axis == 'y':
        p.xf(A([[0, 1, 0], [0, 0, 1], [1, 0, 0]]))
    return p


def weld(p, eps=1e-5):
    """Merge coincident vertices and drop degenerate faces."""
    key = np.round(p.V / eps).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.ravel()
    F = []
    for f in p.F:
        g = []
        for i in f:
            j = int(inv[i])
            if not g or g[-1] != j:
                g.append(j)
        if len(g) > 1 and g[0] == g[-1]:
            g.pop()
        if len(set(g)) >= 3:
            F.append(tuple(g))
    return Part(p.V[first], F, p.UV[first], p.sharp)


def ball(r=1., seg=12, rings=8, arc=(0, 180)):
    """Ellipsoid; r scalar or triple. arc trims in polar angle from the top."""
    r = np.ones(3) * A(r, float)
    a = np.radians(np.linspace(arc[0], arc[1], rings))
    return lathe([(math.sin(t), -math.cos(t)) for t in (math.pi - a)][::-1], seg, sharp=60).scale(*r)


def ring(R, r, seg=24, rseg=8, arc=(0, 360), sect=None, axis='z'):
    """Torus or arc of one. r scalar or (radial, axial)."""
    rr, rz = (r, r) if np.isscalar(r) else r
    full = abs(arc[1] - arc[0]) >= 360
    a = np.radians(np.linspace(arc[0], arc[1], seg, endpoint=not full))
    b = np.arange(rseg) * TAU / rseg + (math.pi / rseg if rseg <= 6 else 0)
    e = 2 / (sect or 2)
    cb, sb = np.cos(b), np.sin(b)
    cb, sb = np.sign(cb) * np.abs(cb) ** e, np.sign(sb) * np.abs(sb) ** e
    P = np.stack([np.stack([np.cos(t) * (R + rr * cb), np.sin(t) * (R + rr * cb), rz * sb], 1) for t in a])
    p = grid(P, closed_u=True, closed_v=full, sharp=max(42, 360 / rseg + 12) if rseg != 4 else 100).flip()
    if not full:
        p.F.append(tuple(range(rseg)))
        p.F.append(tuple((seg - 1) * rseg + i for i in range(rseg))[::-1])
    if axis == 'x':
        p.xf(A([[0, 0, 1], [1, 0, 0], [0, 1, 0]]))
    elif axis == 'y':
        p.xf(A([[0, 1, 0], [0, 0, 1], [1, 0, 0]]))
    return p


def _bevelled(bm, amt, seg, sharp, angle=30):
    if amt > 0:
        ed = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(angle)]
        bmesh.ops.bevel(bm, geom=ed, offset=amt, segments=seg, profile=.6, affect='EDGES', clamp_overlap=True)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.verts.index_update()
    p = Part([v.co[:] for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces], sharp=sharp)
    bm.free()
    return p


def box(x, y, z, bevel=.01, seg=1, taper=(1, 1), sharp=78):
    """Bevelled box centred on the origin; taper scales the top face."""
    bm = bmesh.new()
    vs = []
    for sz in (-1, 1):
        t = taper if sz > 0 else (1, 1)
        for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            vs.append(bm.verts.new((sx * x / 2 * t[0], sy * y / 2 * t[1], sz * z / 2)))
    for f in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        bm.faces.new([vs[i] for i in f])
    return _bevelled(bm, bevel, seg, sharp)


def hull(points, bevel=.01, seg=1, sharp=78):
    """Bevelled convex hull: rocks, chunky plates, gems."""
    bm = bmesh.new()
    for p in points:
        bm.verts.new(tuple(p))
    r = bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.delete(bm, geom=list({e for e in r['geom_interior'] + r['geom_unused'] if isinstance(e, bmesh.types.BMVert)}), context='VERTS')
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(9), verts=bm.verts, edges=bm.edges)
    return _bevelled(bm, bevel, seg, sharp, 12)


def rock(size, seed=0, n=14, bevel=.015, squash=.75, sharp=78):
    """Hewn boulder; size triple of full extents."""
    rs = np.random.RandomState(seed)
    d = norm(rs.normal(size=(n, 3)))
    s = np.max(np.abs(d), 1, keepdims=True)
    p = d / (s ** squash) * rs.uniform(.86, 1.05, (n, 1))
    return hull(p * A(size, float) / 2, bevel, sharp=sharp)


def prism(outline, depth, bevel=.006, seg=1, dome=0., sharp=78):
    """Extrude a 2D outline (local X, Z) along Y, bevelled. dome pushes the middle out for a cushioned plate."""
    o = A(outline, float)
    area = np.sum(o[:, 0] * np.roll(o[:, 1], -1) - np.roll(o[:, 0], -1) * o[:, 1])
    if area < 0:
        o = o[::-1]
    bm = bmesh.new()
    a = [bm.verts.new((x, -depth / 2, z)) for x, z in o]
    b = [bm.verts.new((x, depth / 2, z)) for x, z in o]
    k = len(o)
    bm.faces.new(a)
    bm.faces.new(b[::-1])
    for i in range(k):
        bm.faces.new((a[i], b[i], b[(i + 1) % k], a[(i + 1) % k]))
    p = _bevelled(bm, bevel, seg, sharp)
    if dome:
        c = o.mean(0)
        rad = np.linalg.norm(o - c, axis=1).max()
        d = np.linalg.norm(p.V[:, [0, 2]] - c, axis=1) / rad
        p.V[:, 1] += np.sign(p.V[:, 1]) * dome * (1 - np.clip(d, 0, 1) ** 2)
    return triangulate_ngons(p)


def triangulate_ngons(p):
    if all(len(f) <= 4 for f in p.F):
        return p
    bm = bmesh.new()
    vs = [bm.verts.new(v) for v in p.V]
    for f in p.F:
        try:
            bm.faces.new([vs[i] for i in f])
        except ValueError:
            pass
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4], ngon_method='EAR_CLIP')
    bm.verts.index_update()
    p.F = [tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return p


def sheet(rows, nu, nv, thick=.012, linear_v=False, rim=True, closed=False, fold=None, sharp=78, drop=None, trim=None):
    """Loft control curves (each (k, 3), left to right as seen from outside, bottom rows last) into a
    thick panel. fold(u, v) -> offset along the normal. drop(u, v) True removes a face (tatters)."""
    cur = np.stack([resample(A(r, float), nu, closed=closed) for r in rows])
    P = np.stack([resample(cur[:, i], nv, linear=linear_v) for i in range(nu)], 1)
    us, vs = np.arange(nu) / (nu if closed else nu - 1), np.arange(nv) / (nv - 1)
    if trim:        # doubled lines so painted borders have a crisp edge
        fu, fv = trim
        ft, fb = fv if np.ndim(fv) else (0, fv)

        def refine(x, cuts, P, ax):
            keep = [i for i, a in enumerate(x) if a in (0, 1) or min([abs(a - c) for c in cuts] + [9]) > .25 / len(x)]
            y = np.array(sorted([x[i] for i in keep] + [c + d for c in cuts for d in (-.0015, .0015)]))
            Q = np.moveaxis(P, ax, 0)
            t = y * (len(x) - 1)
            i = np.minimum(t.astype(int), len(x) - 2)
            f = (t - i)[:, None, None]
            return y, np.moveaxis(Q[i] * (1 - f) + Q[i + 1] * f, 0, ax)
        if fu and not closed:
            us, P = refine(us, [fu, 1 - fu], P, 1)
        c = [v for v in ((ft,) if ft else ()) + ((1 - fb,) if fb else ())]
        if c:
            vs, P = refine(vs, c, P, 0)
    uu, vv = np.meshgrid(us, vs)
    g = grid(P, closed_u=closed, UV=np.stack([uu, vv], -1)).flip()
    N = vnormals(g.V, g.F)
    if fold is not None:
        g.V = g.V + N * np.ravel(fold(uu, vv) * np.ones_like(uu))[:, None]
        N = vnormals(g.V, g.F)
    F = g.F
    if drop is not None:
        F = [f for f in F if not drop(*np.mean([g.UV[i] for i in f], 0))]
    if not thick:
        return Part(g.V, F, g.UV, sharp)
    th = np.ravel(thick(uu, vv) if callable(thick) else np.full(uu.shape, thick))[:, None]
    n = len(g.V)
    if rim == 'pinch':      # cloth: both faces meet at the edge, so no rim strip is needed
        seen = {(f[i], f[(i + 1) % len(f)]) for f in F for i in range(len(f))}
        for a, b in seen:
            if (b, a) not in seen:
                th[a] = th[b] = .0016
    V = np.vstack([g.V + N * th / 2, g.V - N * th / 2])
    F2 = list(F) + [tuple(i + n for i in f[::-1]) for f in F]
    if rim is True:
        cnt = {}
        for f in F:
            for i in range(len(f)):
                e = (f[i], f[(i + 1) % len(f)])
                cnt[e] = 1
        for a, b in cnt:
            if (b, a) not in cnt:
                F2.append((b, a, a + n, b + n))
    q = Part(V, F2, np.vstack([g.UV, g.UV]), sharp)
    q.inner = np.arange(2 * n) >= n
    # drop unused verts
    used = sorted({i for f in q.F for i in f})
    mp = {o: k for k, o in enumerate(used)}
    inner = q.inner[used]
    q = Part(q.V[used], [tuple(mp[i] for i in f) for f in q.F], q.UV[used], sharp)
    q.inner = inner
    return q


def blade(path, width, thick, n=None, up=(0, 0, 1), edge='both', caps='fp', sharp=25):
    """Sword-like section. width/thick lists along the path. up is the direction of the cutting edge."""
    if edge == 'both':
        o = [(0, 1), (.8, .28), (.8, -.28), (0, -1), (-.8, -.28), (-.8, .28)]
    else:
        o = [(0, 1), (1, .1), (.9, -.8), (.45, -1), (-.45, -1), (-.9, -.8), (-1, .1)]
    n = n or len(path)
    r = np.stack([resample(A(thick, float) * np.ones(2) if np.isscalar(thick) else thick, n) / 2,
                  resample(A(width, float) * np.ones(2) if np.isscalar(width) else width, n) / 2], 1)
    return tube(path, r, n=n, up=up, sect=o, caps=caps, sharp=sharp)


def links(path, size=.04, wire=.011, count=None, seg=6, rseg=3, long=1.55):
    """Chain along a path: alternating links."""
    path = A(path, float)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    count = count or max(2, int(d[-1] / (size * long * 1.28)))
    t = np.linspace(0, d[-1], count)
    P = np.stack([np.interp(t, d, path[:, k]) for k in range(3)], 1)
    T, U, S = _frames(P, None)
    out = []
    for i in range(count):
        l = ring(size, wire, seg, rseg)
        l.sharp = 181
        l.V[:, 0] = l.V[:, 0] * .6 + np.sign(l.V[:, 0]) * size * (long - 1) * .9
        l.V[:, 1] *= .72
        out.append(l.place(P[i], T[i], U[i] if i % 2 else S[i]))
        out[-1].UV[:, 1] = i / max(count - 1, 1)
    return join(out)


def rivets(points, normals, r=.012, seg=6):
    out = []
    for p, n in zip(points, normals):
        q = lathe([(r, -r * .3), (r * .92, r * .25), (r * .55, r * .6), (0, r * .7)], seg, sharp=70)
        out.append(q.place(p, _perp(n), n))
    return join(out)


def _perp(n):
    n = norm(n)
    return np.cross(n, [0, 0, 1]) if abs(n[2]) < .9 else np.cross(n, [1, 0, 0])


def leaf(L=.12, w=.05, curl=.02, thick=.004, nu=5, nv=5, point=1.):
    """Pointed leaf or feather along +X, face up +Z."""
    vs = np.linspace(0, 1, nv)
    prof = np.sin(np.pi * vs ** .8) ** .8 * (1 - vs ** 4 * point) + .02
    rows = [[(v * L, -w * p, -curl * v * v * 2 + abs(1) * w * .35 * p), (v * L, 0, -curl * v * v * 2), (v * L, w * p, -curl * v * v * 2 + w * .35 * p)] for v, p in zip(vs, prof)]
    return sheet(rows, nu, nv, thick, linear_v=True, rim='pinch')


def hand(side='r', s=1., pose='grip', fat=1., claw=0., fseg=6):
    """Hand at the origin: fingers along +X, palm facing down (-Z), thumb inward. grip closes round the Y axis
    at (0.075, y, -0.03) * s. Mirrored for the left. Right hand: thumb towards +Y (inward)."""
    parts = []
    palm = tube([(-.012, 0, 0), (.03, 0, .003), (.085, 0, 0)], [(.028, .02), (.042, .021), (.044, .017)], 8, 4, up=(0, 0, 1), sect=2.6)
    parts.append(palm)
    curl = {'grip': (62, 78, 60), 'open': (6, 10, 8), 'relax': (24, 34, 26), 'claw': (4, 52, 40), 'fist': (75, 88, 70)}[pose]
    for i in range(4):
        y = (-.034 + i * .0225)
        l = [.036, .042, .045, .04][i]
        p = np.array([.083, y, .001])
        a = 0
        pts = [p - [.02, 0, 0]]
        pts.append(p)
        fan = (i - 1.5) * (.10 if pose in ('open', 'claw') else .02)
        for k, c in enumerate(curl):
            a += math.radians(c)
            d = np.array([math.cos(a) * math.cos(fan), math.sin(fan), -math.sin(a)])
            p = p + d * l * (1, .68, .58)[k]
            pts.append(p)
        r = [.0115, .0125, .0115, .0105, .0085 if not claw else .008]
        parts.append(tube(pts, A(r) * fat, fseg, caps='or'))
        if claw:
            parts.append(tube([pts[-1], pts[-1] + d * claw * .6, pts[-1] + d * claw + [0, 0, -claw * .25]], [.0075, .005, .001], 5, caps='op'))
    c = 1 if pose in ('grip', 'fist') else 0
    tp = [(.012, .03, -.004), (.035, .052, -.018), (.062, .05 - .012 * c, -.036 - .014 * c), (.082, .04 - .03 * c, -.046 - .018 * c)]
    parts.append(tube(tp, A([.015, .0145, .012, .009]) * fat, fseg, caps='or'))
    h = join(parts).scale(s)
    if side == 'l':
        h.V[:, 1] *= -1
        h.F = [f[::-1] for f in h.F]
    return h


# ---------------------------------------------------------------- Model
class Model:
    def __init__(self, rig):
        self.rig, self.parts = rig, []

    def add(self, *ps, both=False, tag=None):
        for p in ps:
            for q in (p, p.mirror()) if both else (p,):
                if tag:
                    q.tag = tag
                if q.W is None:
                    raise ValueError('unskinned part ' + (q.tag or '?'))
                self.parts.append(q)
        return ps[0]

    def report(self):
        t = {}
        for p in self.parts:
            a = t.setdefault(p.tag or '-', [0, 0])
            a[0] += getattr(p, 'ntri', p.tris)
            a[1] += getattr(p, 'nout', 0)
        return ', '.join('%s %d/%d' % (k, *v) for k, v in sorted(t.items(), key=lambda k: -k[1][1]))

    def finish(self, ao_rays=56, ao_dist=None, ground=True, shade=(.62, 1.1)):
        """Bake wear, cavity, AO and the painted value gradient; return flat export arrays."""
        H = max(p.V[:, 2].max() for p in self.parts)
        ao_dist = ao_dist or H * .28
        names = self.rig.names
        allV = np.vstack([p.V for p in self.parts])
        F, o = [], 0
        for p in self.parts:
            F += [tuple(i + o for i in f) for f in p.F]
            o += len(p.V)
        bvh = BVHTree.FromPolygons([tuple(v) for v in allV], F)
        rs = np.random.RandomState(7)
        u = (np.arange(ao_rays) + .5) / ao_rays
        ph = np.arange(ao_rays) * 2.399963
        hemi = np.stack([np.sqrt(u) * np.cos(ph), np.sqrt(u) * np.sin(ph), np.sqrt(1 - u)], 1)
        self.notes = []
        out = dict(pos=[], nrm=[], col=[], ao=[], rm=[], et=[], ji=[], jw=[], idx=[])
        off = 0
        for p in self.parts:
            tris = []
            for f in p.F:
                if len(f) == 3:
                    tris.append(f)
                elif len(f) == 4:
                    a, b, c, d = p.V[list(f)]
                    if ((a - c) @ (a - c)) <= ((b - d) @ (b - d)):
                        tris += [(f[0], f[1], f[2]), (f[0], f[2], f[3])]
                    else:
                        tris += [(f[0], f[1], f[3]), (f[1], f[2], f[3])]
                else:
                    tris += [(f[0], f[i], f[i + 1]) for i in range(1, len(f) - 1)]
            tris = A(tris)
            fn_poly = fnormals(p.V, p.F)
            T = p.V[tris]
            fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
            keep = np.linalg.norm(fn, axis=1) > 1e-10
            tris, fn = tris[keep], fn[keep]
            cv = tris.ravel()
            cf = np.repeat(np.arange(len(tris)), 3)
            order = np.argsort(cv, kind='stable')
            cv, cf = cv[order], cf[order]
            st = np.searchsorted(cv, np.arange(len(p.V)))
            cnt = np.bincount(cv, minlength=len(p.V))
            rep = cnt[cv]
            ia = np.repeat(np.arange(len(cv)), rep)
            jb = np.concatenate([np.arange(st[v], st[v] + cnt[v]) for v in cv]) if len(cv) else np.zeros(0, int)
            un = norm(fn)
            ok = np.einsum('ij,ij->i', un[cf[ia]], un[cf[jb]]) > (math.cos(math.radians(p.sharp)) if p.sharp < 180 else -2)
            cn = np.zeros((len(cv), 3))
            np.add.at(cn, ia[ok], fn[cf[jb[ok]]])
            bad = np.linalg.norm(cn, axis=1) < 1e-9
            cn[bad] = un[cf[bad]]
            cn = norm(cn)
            back = np.empty(len(order), int)
            back[order] = np.arange(len(order))
            cn = cn[back]
            cvo = tris.ravel()
            key = np.hstack([cvo[:, None], np.round(cn * 9).astype(int)])
            _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            inv = inv.ravel()
            vi, N = cvo[first], cn[first]
            # curvature on the smooth surface
            sn = vnormals(p.V, p.F)
            cur, cc = np.zeros(len(p.V)), np.zeros(len(p.V))
            E = np.unique(np.sort(np.vstack([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]), 1), axis=0)
            d = p.V[E[:, 0]] - p.V[E[:, 1]]
            L = np.maximum(np.linalg.norm(d, axis=1), 1e-6)
            for a, sg in ((0, 1), (1, -1)):
                np.add.at(cur, E[:, a], sg * np.einsum('ij,ij->i', sn[E[:, a]], d) / L)
                np.add.at(cc, E[:, a], 1)
            cur /= np.maximum(cc, 1)
            nz = .75 + .5 * noise(p.V, 14, 9, 2)
            wearv = np.clip(smooth(.12, .55, cur) * p.wear * nz, 0, 1)
            C = p.C + (p.wearcol - p.C) * wearv[:, None]
            C = C * (1 - p.cav * smooth(.04, .4, -cur))[:, None]
            # ambient occlusion
            P, ao = p.V[vi], np.zeros(len(vi))
            buried = np.zeros(len(vi), bool)
            jit = rs.uniform(0, TAU, len(vi))
            for i in range(len(vi)):
                n = N[i]
                x = norm(np.cross(n, [0, 0, 1.0] if abs(n[2]) < .9 else [1.0, 0, 0]))
                y = np.cross(n, x)
                c, s = math.cos(jit[i]), math.sin(jit[i])
                x, y = x * c + y * s, y * c - x * s
                D = hemi[:, :1] * x + hemi[:, 1:2] * y + hemi[:, 2:] * n
                org = Vector(P[i] + n * .004)
                h, far = 0., 0.
                for r in D:
                    hit = bvh.ray_cast(org, Vector(r), ao_dist)[3]
                    if hit is not None:
                        h += (1 - hit / ao_dist) ** .5
                        far = max(far, hit)
                    else:
                        far = 9.
                buried[i] = far < .034 * H
                ao[i] = 1 - h / ao_rays
            ao = np.clip(ao, 0, 1) ** 1.15
            # drop triangles sealed inside other geometry: nothing ever sees them
            tri = inv.reshape(-1, 3)
            edge = np.max([np.linalg.norm(P[tri[:, k]] - P[tri[:, k - 1]], axis=1) for k in range(3)], 0)
            tri = tri[~(buried[tri].all(1) & (edge < .055 * H))]
            used = np.unique(tri)
            remap = np.full(len(vi), -1)
            remap[used] = np.arange(len(used))
            inv, vi, N, P, ao = remap[tri].ravel(), vi[used], N[used], P[used], ao[used]
            p.ntri = len(tri)
            vol = np.einsum('ij,ij->', fnormals(p.V, p.F), np.array([p.V[list(f)].mean(0) for f in p.F]) - p.V.mean(0))
            if vol < 0 or p.ntri < .55 * p.tris:
                self.notes.append('%s%s: %d of %d tris buried%s' % (p.tag, p.bones[:2], p.tris - p.ntri, p.tris, ', INSIDE OUT?' if vol < 0 else ''))
            e = p.E[vi]
            C = C[vi]
            C = C * (1 - (.42 * (1 - ao) * (e < .05)))[:, None]
            # painted light: brighter up high and on top faces, so the eye goes to the head and shoulders
            g = shade[0] + (shade[1] - shade[0]) * smooth(-.05, .75, P[:, 2] / H)
            C = np.where(e[:, None] > .05, C, C * (g * (1 + .16 * N[:, 2]))[:, None])
            # weights: top four
            W = np.zeros((len(p.V), len(names)))
            for j, b in enumerate(p.bones):
                W[:, names.index(b)] += p.W[:, j]
            top = np.argsort(-W, 1)[:, :4]
            tw = np.take_along_axis(W, top, 1)
            tw[tw < .02] = 0
            tw /= tw.sum(1, keepdims=True)
            top[tw == 0] = 0
            out['pos'].append(P)
            out['nrm'].append(N)
            out['col'].append(np.clip(C, 0, 1))
            out['ao'].append(ao)
            # keep some diffuse in metals so they hold up without image-based reflections
            out['rm'].append(np.stack([p.R, p.K * .72], 1)[vi])
            out['et'].append(np.stack([p.E, p.T], 1)[vi])
            out['ji'].append(top[vi])
            out['jw'].append(tw[vi])
            out['idx'].append(inv.reshape(-1, 3) + off)
            off += len(vi)
            p.nout = len(vi)
        return {k: np.concatenate(v) for k, v in out.items()}


def orient(p):
    """Make faces point away from the part's own centre."""
    c = (p.V.max(0) + p.V.min(0)) / 2
    n = fnormals(p.V, p.F)
    m = np.array([p.V[list(f)].mean(0) for f in p.F]) - c
    return p.flip() if np.einsum('ij,ij->', n, m) < 0 else p


def _auto(fn):
    def g(*a, **k):
        return orient(fn(*a, **k))
    g.__doc__, g.__name__ = fn.__doc__, fn.__name__
    return g


tube, lathe, ring = _auto(tube), _auto(lathe), _auto(ring)


def crack_plates(src, n, thick=.06, gap=.1, bevel=.014, seed=1, density=None, maxpts=11, keep=None, top=.8, jitter=.35):
    """Split a skinned surface into n convex slabs with gaps between them: cracked basalt, bark, scales.
    Each slab follows its dominant bone. density(V) weights where cells get smaller."""
    rs = np.random.RandomState(seed)
    N = vnormals(src.V, src.F)
    V = src.V
    ok = np.ones(len(V), bool) if keep is None else keep(V)
    ids = np.where(ok)[0]
    w = np.ones(len(V)) if density is None else density(V)
    d = np.full(len(ids), 1e9)
    seeds = [ids[rs.randint(len(ids))]]
    for _ in range(n - 1):
        q = V[ids] - V[seeds[-1]]
        d = np.minimum(d, (np.linalg.norm(q, axis=1) + .12 * (1 - N[ids] @ N[seeds[-1]])) * w[ids])
        seeds.append(ids[int(np.argmax(d * rs.uniform(.8, 1, len(d))))])
    D = np.stack([(np.linalg.norm(V[ids] - V[s], axis=1) + .12 * (1 - N[ids] @ N[s])) * w[ids] for s in seeds], 1)
    lab = np.argmin(D, 1)
    out = []
    for k in range(n):
        c = ids[lab == k]
        if len(c) < 5:
            continue
        ctr, nn = V[c].mean(0), norm(N[c].mean(0))
        t = thick * rs.uniform(1 - jitter, 1 + jitter)
        rel = V[c] - ctr
        # rim points only: farthest in evenly spaced directions around the normal
        x = norm(_perp(nn))
        y = np.cross(nn, x)
        a = np.arctan2(rel @ y, rel @ x)
        rim = []
        for b in np.linspace(-math.pi, math.pi, maxpts, endpoint=False) + rs.uniform(0, .5):
            m = np.cos(a - b) * np.hypot(rel @ x, rel @ y)
            rim.append(int(np.argmax(m)))
        rim = sorted(set(rim))
        inner = ctr + rel[rim] * (1 - gap) - nn * t * .5
        outer = ctr + rel[rim] * top * rs.uniform(.86, 1.04, (len(rim), 1)) + nn * t * rs.uniform(.75, 1.15, (len(rim), 1))
        try:
            p = hull(np.vstack([inner, outer, [ctr + nn * t * 1.25]]), bevel, sharp=78)
        except Exception:
            continue
        fnn = norm(fnormals(p.V, p.F)) @ nn
        p.keep_faces([a > -.25 for a in fnn])
        if src.W is not None:
            p.bone(src.bones[int(np.argmax(src.W[c].sum(0)))])
        p.center, p.normal = ctr, nn
        out.append(p)
    return out
