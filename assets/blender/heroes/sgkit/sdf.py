"""Signed-distance sculpting: blend primitives, mesh with OpenVDB, carry colour and weights across."""
import numpy as np
import openvdb
from .mesh import A, Part, norm, frame, noise, rgb


class Sculpt:
    def __init__(self, k=.03):
        self.k, self.ops = k, []

    def _add(self, fn, lo, hi, bone, mat, k, op):
        self.ops.append((fn, A(lo), A(hi), bone, mat, self.k if k is None else k, op))
        return self

    def cone(self, a, b, ra, rb, bone=None, mat=0, k=None, op='+', flat=None):
        """Round cone from a to b. flat=(axis vector, factor) squashes the section."""
        a, b = A(a, float), A(b, float)

        def fn(P):
            d = b - a
            h = np.clip((P - a) @ d / max(d @ d, 1e-9), 0, 1)
            q = P - a - h[:, None] * d
            if flat is not None:
                ax = norm(flat[0])
                s = q @ ax
                q = q + (s / flat[1] - s)[:, None] * ax
                return (np.linalg.norm(q, axis=1) - (ra + (rb - ra) * h)) * min(1, flat[1] ** .5)
            return np.linalg.norm(q, axis=1) - (ra + (rb - ra) * h)
        r = max(ra, rb) * 1.3
        return self._add(fn, np.minimum(a, b) - r, np.maximum(a, b) + r, bone, mat, k, op)

    def path(self, pts, radii, bone=None, mat=0, k=None, op='+'):
        for i in range(len(pts) - 1):
            b = bone[i] if isinstance(bone, (list, tuple)) else bone
            self.cone(pts[i], pts[i + 1], radii[i], radii[i + 1], b, mat, k, op)
        return self

    def ell(self, c, r, bone=None, mat=0, k=None, op='+', R=None):
        c, r = A(c, float), A(r, float) * np.ones(3)

        def fn(P):
            q = P - c
            if R is not None:
                q = q @ R
            k0 = np.linalg.norm(q / r, axis=1)
            k1 = np.linalg.norm(q / (r * r), axis=1)
            return np.where(k1 < 1e-6, -r.min(), k0 * (k0 - 1) / np.maximum(k1, 1e-6))
        m = r.max() * 1.05
        return self._add(fn, c - m, c + m, bone, mat, k, op)

    def box(self, c, half, rad=.01, bone=None, mat=0, k=None, op='+', R=None):
        c, half = A(c, float), A(half, float)

        def fn(P):
            q = P - c
            if R is not None:
                q = q @ R
            q = np.abs(q) - half + rad
            return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0) - rad
        m = np.linalg.norm(half)
        return self._add(fn, c - m, c + m, bone, mat, k, op)

    def both(self, name, *a, **kw):
        """Add a primitive and its mirror in Y. Point arguments must be named via the method's order."""
        from .mesh import swap_side
        getattr(self, name)(*a, **kw)
        f = np.array([1, -1, 1.])
        a = list(a)
        n = {'cone': 2, 'ell': 1, 'box': 1}.get(name, 0)
        for i in range(n):
            a[i] = A(a[i], float) * f
        if name == 'path':
            a[0] = [A(p, float) * f for p in a[0]]
        kw = dict(kw)
        if kw.get('R') is not None:
            S = np.diag(f)
            kw['R'] = S @ kw['R'] @ S
        if kw.get('flat') is not None:
            kw['flat'] = (A(kw['flat'][0], float) * f, kw['flat'][1])
        if 'bone' in kw and kw['bone'] is not None:
            b = kw['bone']
            kw['bone'] = [swap_side(x) for x in b] if isinstance(b, (list, tuple)) else swap_side(b)
        getattr(self, name)(*a, **kw)
        return self

    def eval(self, P):
        d = np.full(len(P), 1e3)
        for fn, lo, hi, bone, mat, k, op in self.ops:
            e = fn(P)
            if op == '+':
                h = np.clip(.5 + .5 * (d - e) / k, 0, 1)
                d = d + (e - d) * h - k * h * (1 - h)
            elif op == '-':
                h = np.clip(.5 - .5 * (d + e) / k, 0, 1)
                d = d + (-e - d) * h + k * h * (1 - h)
        return d

    def mesh(self, mats, tris=3000, voxel=.014, disp=None, wsoft=.022, csoft=.006, sharp=70):
        """mats: list of Mat indexed by each primitive's mat. disp(P) -> extra distance (positive carves in)."""
        add = [o for o in self.ops if o[6] == '+']
        lo = np.min([o[1] for o in add], 0) - voxel * 4
        hi = np.max([o[2] for o in add], 0) + voxel * 4
        n = np.ceil((hi - lo) / voxel).astype(int) + 1
        ax = [lo[i] + voxel * np.arange(n[i]) for i in range(3)]
        G = np.stack(np.meshgrid(*ax, indexing='ij'), -1).reshape(-1, 3)
        D = np.concatenate([self.eval(q) for q in np.array_split(G, max(1, len(G) // 200000))])
        if disp is not None:
            near = np.abs(D) < voxel * 6
            D[near] += disp(G[near])
        D = np.clip(D, -voxel * 4, voxel * 4).reshape(n)
        g = openvdb.FloatGrid(voxel * 4)
        g.copyFromArray(D.astype(np.float32))
        V, T, Q = g.convertToPolygons(0., 0.)
        V = V.astype(float) * voxel + lo
        F = [tuple(int(i) for i in f) for f in T] + [tuple(int(i) for i in f) for f in Q]
        p = Part(V, F, sharp=sharp)
        # OpenVDB winds inward for our sign convention: make sure normals follow the gradient
        from .mesh import vnormals
        vn = vnormals(p.V, p.F)
        i = np.linspace(0, len(V) - 1, 60).astype(int)
        s = self.eval(V[i] + vn[i] * voxel) - self.eval(V[i] - vn[i] * voxel)
        if s.mean() < 0:
            p.flip()
        p = p.decimate(tris)
        # relax onto the true surface and take colour and weights from the nearest primitives
        E = np.stack([o[0](p.V) for o in add], 1)
        m = E - E.min(1, keepdims=True)
        wc = np.exp(-m / csoft)
        wc /= wc.sum(1, keepdims=True)
        for a in ('C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol'):
            getattr(p, a)[...] = 0
        for i, mt in enumerate(mats):
            w = wc[:, [j for j, o in enumerate(add) if o[4] == i]].sum(1)
            if w.max() <= 0:
                continue
            t = Part(p.V, [])
            t.mat(mt)
            for a in ('C', 'R', 'K', 'E', 'T', 'wear', 'cav', 'wearcol'):
                v = getattr(t, a)
                getattr(p, a)[...] += v * (w[:, None] if v.ndim > 1 else w)
        ww = np.exp(-m / wsoft)
        bones = sorted({o[3] for o in add if o[3]})
        W = np.stack([ww[:, [j for j, o in enumerate(add) if o[3] == b]].sum(1) for b in bones], 1)
        p.bones, p.W = bones, W / W.sum(1, keepdims=True)
        return p
