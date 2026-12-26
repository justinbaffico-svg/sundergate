"""Skeleton, IK pose solver and spring-chain secondary motion.

All bones have identity rest rotation, so a bone's global matrix is directly the character-space rotation
of its geometry. Rotations here are 3x3 numpy matrices in Blender space.
"""
import math
import numpy as np
from .mesh import A, norm, eul, frame

I3 = np.eye(3)


def mslerp(Ra, Rb, t):
    """Rotate from Ra towards Rb by t."""
    D = Rb @ Ra.T
    c = np.clip((np.trace(D) - 1) / 2, -1, 1)
    a = math.acos(c)
    if a < 1e-5:
        return Ra
    if a > math.pi - 1e-3:
        w, v = np.linalg.eigh((D + D.T) / 2)
        ax = v[:, 2]
    else:
        ax = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]]) / (2 * math.sin(a))
    return axis_rot(ax, a * t) @ Ra


def axis_rot(ax, a):
    ax = norm(ax)
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return I3 + math.sin(a) * K + (1 - math.cos(a)) * K @ K


def align(a, b):
    """Shortest rotation taking direction a to b."""
    a, b = norm(a), norm(b)
    c = np.cross(a, b)
    s, d = np.linalg.norm(c), a @ b
    if s < 1e-7:
        return I3 if d > 0 else axis_rot(np.cross(a, [0, 0, 1]) if abs(a[2]) < .9 else np.cross(a, [1, 0, 0]), math.pi)
    return axis_rot(c / s, math.atan2(s, d))


class Rig:
    """Humanoid with per-hero proportions. J overrides joint positions; '_r' entries override one side only
    (their y is negative). Lengths are fractions handled by the hero script, all values in metres."""
    def __init__(self, H, J=None, **opt):
        d = dict(hips=(0, 0, .53), spine=(0, 0, .60), chest=(0, 0, .70), neck=(-.005, 0, .835), head=(0, 0, .875), top=(.0, 0, 1.0),
                 clav=(0, .03, .805), upperarm=(-.005, .112, .80), forearm=(-.02, .215, .675), hand=(.01, .30, .575), fingers=(.02, .335, .53),
                 thigh=(0, .055, .515), shin=(.012, .062, .285), foot=(-.012, .066, .05), toe=(.075, .072, .014), tiptoe=(.115, .074, .012))
        d = {k: A(v, float) * H for k, v in d.items()}
        J = J or {}
        self.H = H
        S = {}
        for k, v in d.items():
            if k in ('hips', 'spine', 'chest', 'neck', 'head', 'top'):
                S[k] = A(J.get(k, v), float)
            else:
                l = A(J.get(k + '_l', J.get(k, v)), float)
                r = A(J.get(k + '_r', l * [1, -1, 1]), float)
                S[k + '_l'], S[k + '_r'] = l, r
        self.J = S
        self.names, self.parent, self.pos, self.tip = [], [], [], {}
        self.add('root', None, (0, 0, 0))
        for n, p in (('hips', 'root'), ('spine', 'hips'), ('chest', 'spine'), ('neck', 'chest'), ('head', 'neck')):
            self.add(n, p, S[n])
        self.tip['head'] = S['top']
        for s in 'lr':
            self.add('clav_' + s, 'chest', S['clav_' + s])
            self.add('upperarm_' + s, 'clav_' + s, S['upperarm_' + s])
            self.add('forearm_' + s, 'upperarm_' + s, S['forearm_' + s])
            self.add('hand_' + s, 'forearm_' + s, S['hand_' + s], S['fingers_' + s])
            self.add('thigh_' + s, 'hips', S['thigh_' + s])
            self.add('shin_' + s, 'thigh_' + s, S['shin_' + s])
            self.add('foot_' + s, 'shin_' + s, S['foot_' + s])
            self.add('toe_' + s, 'foot_' + s, S['toe_' + s], S['tiptoe_' + s])
        for a, b in (('hips', 'spine'), ('spine', 'chest'), ('chest', 'neck'), ('neck', 'head')):
            self.tip[a] = S[b]
        for s in 'lr':
            for a, b in (('clav', 'upperarm'), ('upperarm', 'forearm'), ('forearm', 'hand'), ('thigh', 'shin'), ('shin', 'foot'), ('foot', 'toe')):
                self.tip[a + '_' + s] = S[b + '_' + s]
        self.leg = float(np.linalg.norm(S['thigh_l'] - S['shin_l']) + np.linalg.norm(S['shin_l'] - S['foot_l']))
        self.arm = {s: float(np.linalg.norm(S['upperarm_' + s] - S['forearm_' + s]) + np.linalg.norm(S['forearm_' + s] - S['hand_' + s])) for s in 'lr'}
        self.driven, self.chains, self.caps = [], [], []
        # bind-space (direction, up) that pose Rd/Ru map onto. Default: thumb and fingers; see gear.held.
        self.grip = {}
        for s in 'lr':
            f = norm(S['fingers_' + s] - S['hand_' + s])
            self.grip[s] = (norm(A([1., 0, 0]) - f[0] * f), f)
        self.grip2 = None       # bind-space point the left hand holds on the right hand's weapon
        self.grip2_rot = I3     # extra bind-space rotation of the left hand when it holds that point
        self.muzzle = None
        self.__dict__.update(opt)

    def idx(self, n):
        return self.names.index(n)

    def add(self, name, parent, pos, tip=None):
        self.names.append(name)
        self.parent.append(-1 if parent is None else self.names.index(parent))
        self.pos.append(A(pos, float))
        if tip is not None:
            self.tip[name] = A(tip, float)
        return name

    def segment(self, n):
        p = self.pos[self.idx(n)]
        return p, self.tip.get(n, p + [0, 0, .01])

    def pauldrons(self, t=.5):
        for s in 'lr':
            n = 'pauld_' + s
            self.add(n, 'clav_' + s, self.J['upperarm_' + s])
            self.driven.append((n, 'clav_' + s, 'upperarm_' + s, t))

    def chain(self, base, parent, pts, stiff=.25, damp=.12, grav=1., wind=1., sway=0., phase=0., radius=.03, cols=True, taper=1.):
        """Spring chain: pts are joint positions plus the end tip. stiff 0..1 pull to the rest pose per 1/60 s."""
        names = [base + str(i) for i in range(len(pts) - 1)]
        par = parent
        for i, n in enumerate(names):
            self.add(n, par, pts[i], pts[i + 1])
            par = n
        self.chains.append(dict(names=names, parent=parent, pts=A(pts, float), stiff=stiff, damp=damp, grav=grav, wind=wind,
                                sway=sway, phase=phase, radius=radius, cols=cols, taper=taper))
        return names

    # ------------------------------------------------------------ pose solve
    def solve(self, p, extra=None):
        """p: dict of pose channels -> (R, P) lists of global rotations and positions. Chains hold their rest pose."""
        n = len(self.names)
        R, P = [I3] * n, [np.zeros(3)] * n
        ix = self.idx
        pos = self.pos
        off = lambda c, a: pos[ix(c)] - pos[ix(a)]
        done = set(['root'])

        def put(name, rot, par=None):
            i = ix(name)
            j = self.parent[i]
            R[i] = rot
            P[i] = P[j] + R[j] @ (pos[i] - pos[j])
            done.add(name)
        L = self.leg
        i = ix('hips')
        R[i], P[i] = eul(*p['hr']), pos[i] + A(p['hips']) * L
        done.add('hips')
        s = A(p['sp'])
        put('spine', R[i] @ eul(*(s * .45)))
        put('chest', R[ix('spine')] @ eul(*(s * .55)))
        Rc = R[ix('chest')]
        Rh = mslerp(I3, Rc, float(p['hf'][0])) @ eul(*p['hd'])
        put('neck', mslerp(Rc, Rh, .5))
        put('head', Rh)
        for side, sg in (('r', -1), ('l', 1)):
            K = 'R' if side == 'r' else 'L'
            t = A(p[K]) * [1, sg, 1]
            raise_ = float(p['c' + side][0]) + 26 * max(0, t[2])
            fwd = 14 * np.clip(t[0], -.5, 1)
            put('clav_' + side, Rc @ eul(-sg * fwd, 0, sg * raise_))   # reach forward and shrug up
            j = ix('clav_' + side)
            S0 = P[j] + R[j] @ off('upperarm_' + side, 'clav_' + side)
            F = mslerp(Rc, I3, float(np.clip(p[K + 's'][0], 0, 1)))
            T = S0 + F @ (t * self.arm[side])
            d, u = F @ (norm(p[K + 'd']) * [1, sg, 1]), F @ (norm(p[K + 'u']) * [1, sg, 1])
            g = self.grip[side]
            Rhand = frame(d, u) @ frame(*g).T
            if side == 'l' and self.grip2 is not None:
                w = float(np.clip(p['Lw'][0], 0, 1))
                if w > .01:
                    h = ix('hand_r')
                    T2 = P[h] + R[h] @ (self.grip2 - pos[h])
                    T = T * (1 - w) + T2 * w
                    Rhand = mslerp(Rhand, R[h] @ self.grip2_rot, w)
            pole = F @ (A(p[K + 'p']) * [1, sg, 1])
            self._limb(R, P, 'upperarm_' + side, 'forearm_' + side, 'hand_' + side, S0, T, pole, A([-.5, sg * .35, -.6]))
            h = ix('hand_' + side)
            f = ix('forearm_' + side)
            if side in getattr(self, 'follow', ''):
                R[h] = R[f]
                Rhand = R[f]
            R[h] = Rhand
            # share wrist twist with the forearm
            ax = norm(P[h] - P[f])
            D = Rhand @ R[f].T
            v = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]])
            tw = 2 * math.atan2(v @ ax, 1 + np.trace(D))
            tw = (tw + math.pi) % (2 * math.pi) - math.pi
            R[f] = axis_rot(ax, np.clip(tw, -2.2, 2.2) * .5) @ R[f]
            done.update(('upperarm_' + side, 'forearm_' + side, 'hand_' + side))
            # legs: ball / heel roll pivots
            q = A(p['f' + side], float)
            fi, ti = ix('foot_' + side), ix('toe_' + side)
            Rf = eul(sg * q[4], q[3])
            tgt = pos[fi] + A([q[0], sg * q[1], q[2]]) * L
            piv = pos[ti] - pos[fi] if q[3] > 0 else A([-.03 * self.H, 0, -pos[fi][2]])
            tgt = tgt + piv - Rf @ piv
            hj = ix('hips')
            S1 = P[hj] + R[hj] @ off('thigh_' + side, 'hips')
            knee = eul(sg * q[4] * .6 + p['hr'][0] * .35) @ A([1, sg * self.__dict__.get('knee_out', .12), 0.05])
            self._limb(R, P, 'thigh_' + side, 'shin_' + side, 'foot_' + side, S1, tgt, knee, A([1, sg * .05, 0]))
            R[fi] = Rf
            P[ti] = P[fi] + Rf @ (pos[ti] - pos[fi])
            R[ti] = Rf @ eul(0, -min(max(q[3], 0), 50) * float(np.clip(1 - q[2] * 4, .25, 1)))
            done.update(('thigh_' + side, 'shin_' + side, 'foot_' + side, 'toe_' + side))
        dr = {d[0]: d for d in self.driven}
        for i, nme in enumerate(self.names):
            if nme in done:
                continue
            j = self.parent[i]
            if nme in dr:
                _, a, b, t = dr[nme]
                R[i], P[i] = mslerp(R[ix(a)], R[ix(b)], t), P[ix(b)].copy()
                continue
            R[i], P[i] = R[j], P[j] + R[j] @ (pos[i] - pos[j])
            if extra and nme in extra:
                e = extra[nme]
                P[i] = P[i] + R[j] @ A(e[0], float)
                r = e[1]
                R[i] = R[j] @ (r if np.ndim(r) == 2 else eul(*r))
        return R, P

    def _limb(self, R, P, a, b, c, S, T, pole, pole0):
        ia, ib, ic = self.idx(a), self.idx(b), self.idx(c)
        A0, B0, C0 = self.pos[ia], self.pos[ib], self.pos[ic]
        l1, l2 = np.linalg.norm(B0 - A0), np.linalg.norm(C0 - B0)
        d = T - S
        D = np.linalg.norm(d)
        D2 = np.clip(D, abs(l1 - l2) * 1.02 + 1e-3, (l1 + l2) * .999)
        d = d / max(D, 1e-6)
        T = S + d * D2
        pl = pole - (pole @ d) * d
        pl = norm(pl) if np.linalg.norm(pl) > 1e-4 else norm(np.cross(d, [0, 1, 0]))
        x = (l1 * l1 - l2 * l2 + D2 * D2) / (2 * D2)
        h = math.sqrt(max(l1 * l1 - x * x, 0))
        B = S + d * x + pl * h
        # bind bend direction
        d0 = norm(C0 - A0)
        bend0 = (B0 - A0) - ((B0 - A0) @ d0) * d0
        bend0 = bend0 if np.linalg.norm(bend0) > .02 * l1 else pole0 - (pole0 @ d0) * d0
        n0, n1 = norm(np.cross(d0, bend0)), norm(np.cross(d, pl))
        R[ia] = frame(B - S, n1) @ frame(B0 - A0, n0).T
        R[ib] = frame(T - B, n1) @ frame(C0 - B0, n0).T
        P[ia], P[ib], P[ic] = S, B, T

    # ------------------------------------------------------------ secondary motion
    def simulate(self, frames, fps, loop, wind, sub=4):
        """frames: list of (R, P). Runs every chain and writes its bones in place. wind(t) -> air velocity."""
        n = len(frames)
        seq = list(range(n)) if not loop else list(range(n)) * 4
        pre = 0 if loop else int(fps * .8)
        seq = [0] * pre + seq
        dt = 1 / fps / sub
        for ch in self.chains:
            ids = [self.idx(m) for m in ch['names']]
            pi = self.idx(ch['parent'])
            rest = ch['pts'] - self.pos[pi]
            k = len(rest)
            X = V = None
            seg = np.linalg.norm(np.diff(ch['pts'], axis=0), axis=1)
            per = self.pos[pi]
            Rp0 = Pp0 = None
            for s, fi in enumerate(seq):
                R, P = frames[fi]
                Rp, Pp = R[pi], P[pi]
                if X is None:
                    X = (Rp @ rest.T).T + Pp
                    V = np.zeros_like(X)
                    Rp0, Pp0 = Rp, Pp
                t = (fi if s >= pre else 0) / fps
                w = A(wind(t if s >= pre else -1.), float) * ch['wind']
                for q in range(sub):
                    a = (q + 1) / sub
                    Ra = mslerp(Rp0, Rp, a)
                    Pa = Pp0 + (Pp - Pp0) * a
                    acc = np.zeros_like(X)
                    acc[:, 2] -= 9.8 * ch['grav']
                    acc += (w - V) * 1.6
                    V = V * (1 - ch['damp']) + acc * dt
                    Xn = X + V * dt
                    Xn[0] = Pa + Ra @ rest[0]
                    Rk = Ra
                    ph = (s / fps * 2 * math.pi * ch.get('swayhz', .55)) + ch['phase']
                    if loop:
                        cyc = max(1, round(n / fps * ch.get('swayhz', .55)))
                        ph = 2 * math.pi * cyc * ((s - pre) + a) / n + ch['phase']
                    for i in range(1, k):
                        d0 = rest[i] - rest[i - 1]
                        g = Rk @ d0
                        if ch['sway']:
                            am = ch['sway'] * (i / k)
                            g = eul(am * math.sin(ph - i * .8), am * .6 * math.cos(ph * 1 - i * .8 + .7), 0) @ g
                        goal = Xn[i - 1] + g
                        st = 1 - (1 - min(.98, ch['stiff'] * ch['taper'] ** (i - 1))) ** (60 / fps / sub)
                        Xn[i] = Xn[i] + (goal - Xn[i]) * st
                        if ch['cols']:
                            for (ba, bb, rad) in self.caps:
                                pa = P[self.idx(ba)]
                                pb = P[self.idx(bb)]
                                dd = pb - pa
                                h = np.clip((Xn[i] - pa) @ dd / max(dd @ dd, 1e-9), 0, 1)
                                v = Xn[i] - pa - h * dd
                                L = np.linalg.norm(v)
                                if L < rad + ch['radius']:
                                    Xn[i] = pa + h * dd + v / max(L, 1e-6) * (rad + ch['radius'])
                        if Xn[i][2] < ch['radius']:
                            Xn[i][2] = ch['radius']
                        dv = Xn[i] - Xn[i - 1]
                        Xn[i] = Xn[i - 1] + dv / max(np.linalg.norm(dv), 1e-6) * seg[i - 1]
                        Rk = align(g, Xn[i] - Xn[i - 1]) @ Rk
                    V = (Xn - X) / dt
                    sp = np.linalg.norm(V, axis=1, keepdims=True)
                    V *= np.minimum(1, 14 / np.maximum(sp, 1e-6))
                    X = Xn
                Rp0, Pp0 = Rp, Pp
                if s >= len(seq) - n:
                    Rk = Rp
                    for i, b in enumerate(ids):
                        Rk = align(Rk @ (rest[i + 1] - rest[i]), X[i + 1] - X[i]) @ Rk
                        R[b], P[b] = Rk, X[i].copy()
        # bones parented to chain bones (tips, beads)
        cb = {m for c in self.chains for m in c['names']}
        for i, nme in enumerate(self.names):
            j = self.parent[i]
            if j >= 0 and self.names[j] in cb and nme not in cb:
                for R, P in frames:
                    R[i], P[i] = R[j], P[j] + R[j] @ (self.pos[i] - self.pos[j])
