"""Animation: pose channels, keyframe clips with staggered timing, gait generator, shared clip library, key reduction.

Units. Hands: (forward, outward, up) from the shoulder in arm lengths, in chest space (Rs/Ls blends to
root space). Rd/Ru: direction and up of whatever the hand holds, same axes. Feet: (forward, outward, up) in
leg lengths from the rest position plus (pitch, yaw) degrees, positive pitch lifts the heel about the ball.
Hips: (forward, left, up) in leg lengths. hr/sp/hd: (yaw, pitch, roll) degrees, sp relative to the hips,
hd in root space on top of hf * chest.
"""
import math
import numpy as np
from .mesh import A

CH = dict(hips=3, hr=3, sp=3, hd=3, hf=1, R=3, Rd=3, Ru=3, Rs=1, Rp=3, L=3, Ld=3, Lu=3, Ls=1, Lp=3, Lw=1, fr=5, fl=5, cr=1, cl=1, a1=1, a2=1)
DEF = dict(hips=(0, 0, -.05), hr=(0, 0, 0), sp=(0, 6, 0), hd=(0, 0, 0), hf=.25, R=(.15, .25, -.8), Rd=(.95, 0, .2), Ru=(.2, 0, -.95), Rs=0, Rp=(-.8, .5, -.4),
           L=(.15, .25, -.8), Ld=(.95, 0, .2), Lu=(.2, 0, -.95), Ls=0, Lp=(-.8, .5, -.4), Lw=0, fr=(0, .05, 0, 0, 12), fl=(0, .05, 0, 0, 12), cr=0, cl=0, a1=0, a2=0)
OFF, _o = {}, 0
for _k, _n in CH.items():
    OFF[_k] = (_o, _o + _n)
    _o += _n
NCH = _o
# overlap: hips lead, the spine follows, hands and head trail (seconds, scaled by clip lag)
LAG = dict(hips=-1, hr=-1, sp=-.2, hd=.3, R=.5, L=.5, Rd=1, Ru=1, Ld=1, Lu=1)

CLIPS = 'idle run jump fall dash basic_a basic_b basic_c cast_1 cast_2 cast_3 ult hit stun death victory'.split()


def pack(p):
    v = np.zeros(NCH)
    for k, (a, b) in OFF.items():
        v[a:b] = p[k]
    return v


def unpack(v):
    return {k: v[a:b] for k, (a, b) in OFF.items()}


def pose(base, **kw):
    q = dict(DEF if base is None else base)
    for k in kw:
        if k not in CH:
            raise KeyError(k)
    q.update(kw)
    return q


def pchip(ts, X, t, loop=False):
    """Monotone cubic through rows X at times ts. Keys that are extremes ease in and out."""
    ts = A(ts, float)
    n = len(ts)
    if n == 1:
        return np.repeat(X, len(t), 0)
    h = np.diff(ts)[:, None]
    d = np.diff(X, axis=0) / h
    M = np.zeros_like(X)

    def mid(d0, d1, h0, h1):
        w0, w1 = 2 * h1 + h0, h1 + 2 * h0
        with np.errstate(divide='ignore', invalid='ignore'):
            m = (w0 + w1) / (w0 / d0 + w1 / d1)
        return np.where((d0 * d1) > 0, m, 0)
    if n > 2:
        M[1:-1] = mid(d[:-1], d[1:], h[:-1], h[1:])
    if loop:
        M[0] = M[-1] = mid(d[-1], d[0], h[-1], h[0])
    i = np.clip(np.searchsorted(ts, t, side='right') - 1, 0, n - 2)
    hh = h[i]
    f = ((t - ts[i])[:, None] / hh)
    f = np.clip(f, 0, 1)
    return (X[i] * (1 + 2 * f) * (1 - f) ** 2 + M[i] * hh * f * (1 - f) ** 2 + X[i + 1] * f * f * (3 - 2 * f) + M[i + 1] * hh * f * f * (f - 1))


class Clip:
    """keys: [(t, dict or 'S')]; each key overrides the previous one, 'S' (or '_':'S' in the dict) returns to stance."""
    def __init__(self, dur, keys=None, fn=None, loop=False, fps=60, lag=.016, wind=None, mod=None, extra=None, settle=False, clamp=True, muzzle=None):
        self.__dict__.update(locals())

    def frames(self, stance):
        n = max(2, int(round(self.dur * self.fps)))
        t = np.linspace(0, self.dur, n + 1)
        if self.fn:
            V = np.stack([pack(self.fn(x / self.dur)) for x in t])
        else:
            cur, K, ts = dict(stance), [], []
            for tk, d in self.keys:
                if d == 'S':
                    cur = dict(stance)
                else:
                    d = dict(d)
                    if d.pop('_', None) == 'S':
                        cur = dict(stance)
                    cur = pose(cur, **d)
                ts.append(tk)
                K.append(pack(cur))
            if ts[0] > 0:
                ts.insert(0, 0.)
                K.insert(0, pack(stance))
            if self.loop:
                ts.append(self.dur)
                K.append(K[0])
            elif ts[-1] < self.dur:
                ts.append(self.dur)
                K.append(K[-1])
            K = np.stack(K)
            V = np.zeros((len(t), NCH))
            for k, (a, b) in OFF.items():
                tt = t - LAG.get(k, 0) * self.lag
                tt = np.mod(tt, self.dur) if self.loop else np.clip(tt, 0, self.dur)
                V[:, a:b] = pchip(ts, K[:, a:b], tt, self.loop)
        if self.mod:
            for i, x in enumerate(t):
                for k, dv in self.mod(x / self.dur).items():
                    a, b = OFF[k]
                    V[i, a:b] += dv
        if self.loop:
            V[-1] = V[0]
        return t, [unpack(v) for v in V]


# ---------------------------------------------------------------- gait
def gait(rig, stance, T=None, reach=1.25, duty=.3, lean=14, bounce=.05, sway=.03, twist=9, chest=16, crouch=.1, lift=.32, width=0., kick=62,
         arms=None, roll=4, head=0, ahead=.44, speed=6.5, toe=8, hop=0.):
    """Planted feet at `speed`: stance sweep is exactly speed * duty * T."""
    leg = rig.leg
    T = T or reach * leg / (speed * duty)
    S = speed * duty * T / leg

    def foot(p):
        p %= 1
        if p < duty:
            q = p / duty
            x = S * (ahead - q)
            pit = -10 * (1 - q / .25) if q < .25 else 0 if q < .5 else 44 * ((q - .5) / .5) ** 1.6
            return x, 0., pit
        q = (p - duty) / (1 - duty)
        v = -S / duty * (1 - duty) * .55
        x0, x1 = S * (ahead - 1), S * ahead
        x = x0 * (1 + 2 * q) * (1 - q) ** 2 + v * q * (1 - q) ** 2 + x1 * q * q * (3 - 2 * q) + v * q * q * (q - 1)
        z = lift * math.sin(math.pi * q ** .82) ** 1.25
        pit = np.interp(q, [0, .28, .62, .88, 1], [44, kick, 22, -12, -10])
        return x, z, pit

    def fn(u):
        c, s = math.cos(2 * math.pi * u), math.sin(2 * math.pi * u)
        m = 2 * math.pi * (u - duty / 2)
        b = -math.cos(2 * m)
        xr, zr, pr = foot(u)
        xl, zl, pl = foot(u + .5)
        p = pose(stance,
                 hips=(stance['hips'][0] * 0 + .02, -sway * -math.cos(m) * -1, -crouch + bounce * b + hop * max(0, b)),
                 hr=(twist * c, lean * .55 + 2 * b, -roll * math.cos(m)), sp=(-chest * c, lean * .6 + stance['sp'][1] * .4, roll * 1.5 * math.cos(m)),
                 hd=(0, head - 1.5 * b, 0), hf=.15,
                 fr=(xr, .02 + width, zr, pr, toe), fl=(xl, .02 + width, zl, pl, toe), cr=3 * b, cl=3 * b)
        if arms:
            p = pose(p, **arms(u, c, s, b))
        else:
            for K, sg in (('R', 1), ('L', -1)):
                f = -c * sg      # right arm comes forward with the left foot
                p[K] = (.12 + .5 * f, .22 - .1 * max(f, 0), -.55 + .16 * abs(f))
                p[K + 'u'] = (.75 + .25 * f, -.25, .15 + .75 * f)
                p[K + 'd'] = (-.3 - .6 * f, -.1, .8)
                p[K + 'p'] = (-1, .5, -.6)
        return p
    return Clip(T, fn=fn, loop=True, wind=lambda t: (-speed, 0, .4), clamp=False)


# ---------------------------------------------------------------- shared library
def library(rig, S, idle=None, idle_T=2.6, breathe=1., death='back', lay=((0, .75, .65), (1, 0, .1))):
    """Sensible clips built from a hero's stance S. Heroes override most of them.
    lay: (direction, up) of held weapons once the hero is flat on their back, in chest space (up = the sky is +X)."""
    L = {}

    def breath(u):
        s, c = math.sin(2 * math.pi * u), math.cos(2 * math.pi * u)
        s2 = math.sin(2 * math.pi * u - .9)
        d = dict(hips=(0, .012 * c, -.012 * breathe * (1 + s)), sp=(1.2 * c, 1.8 * breathe * s, 0), hd=(2.0 * math.sin(2 * math.pi * u + 1), -1.4 * breathe * s2, 0),
                 R=(0, .01 * s2, .018 * breathe * s2), L=(0, .01 * s2, .018 * breathe * s2), cr=2.2 * breathe * s, cl=2.2 * breathe * s, hr=(0, 0, .8 * c))
        if idle:
            for k, v in idle(u, s, c).items():
                d[k] = A(d.get(k, 0)) + A(v)
        return d
    L['idle'] = Clip(idle_T, [(0, 'S')], loop=True, mod=breath, fps=30)
    f0, f1 = S['fr'], S['fl']
    L['jump'] = Clip(.5, [(0, dict(hips=(0, 0, -.22), sp=(0, 22, 0), fr=f0, fl=f1)),
                          (.12, dict(hips=(.03, 0, .06), hr=(0, 4, 0), sp=(0, -8, 0), fr=(-.12, .05, .06, 50, 8), fl=(-.05, .05, .03, 55, 8), hd=(0, -8, 0), cr=8, cl=8)),
                          (.32, dict(hips=(0, 0, .02), hr=(0, 6, 0), sp=(0, 8, 0), fr=(.2, .06, .42, 30, 8), fl=(-.25, .06, .18, 50, 8), hd=(0, 0, 0))),
                          (.5, dict(fr=(.16, .06, .34, 26, 8), fl=(-.2, .06, .16, 46, 8)))], wind=lambda t: (-3, 0, -5 + 10 * max(t, 0)), clamp=False)
    L['fall'] = Clip(.6, fn=None, keys=[(0, dict(hips=(0, 0, .02), hr=(0, 4, 0), sp=(0, 6, 0), fr=(.12, .1, .24, 22, 8), fl=(-.16, .1, .1, 40, 8), cr=12, cl=12))], loop=True,
                     mod=lambda u: dict(fr=(.02 * math.sin(6.283 * u), 0, .03 * math.cos(6.283 * u), 0, 0), fl=(-.02 * math.sin(6.283 * u), 0, .03 * math.sin(6.283 * u), 0, 0),
                                        sp=(0, 0, 2 * math.sin(6.283 * u))), wind=lambda t: (-2, 0, 9), clamp=False, fps=30)
    L['dash'] = Clip(.4, [(0, dict(hips=(-.05, 0, -.2), sp=(0, 20, 0))),
                          (.09, dict(hips=(.12, 0, -.22), hr=(0, 34, 0), sp=(0, 16, 0), hd=(0, -6, 0), fr=(.55, .03, .12, 0, 5), fl=(-.75, .05, .16, 60, 5))),
                          (.27, dict(hr=(0, 30, 0), fr=(.48, .03, .1, 4, 5), fl=(-.68, .05, .2, 62, 5))),
                          (.4, dict(_='S', hips=(0, 0, -.16), sp=(0, 14, 0)))], wind=lambda t: (-16, 0, .5) if t > .02 else (0, 0, 0), clamp=False)
    L['hit'] = Clip(.35, [(0, 'S'), (.06, dict(hips=(-.07, .02, -.1), hr=(8, -10, 3), sp=(14, -16, 6), hd=(-14, -16, 8), cr=14, cl=16, fl=tuple(A(f1) + [-.12, 0, 0, 12, 0]))),
                          (.17, dict(hips=(-.03, 0, -.1), sp=(-4, 12, -2), hd=(5, 8, -3), cr=0, cl=0)), (.35, 'S')], lag=.01)

    def wob(u):
        a = 2 * math.pi * u
        return dict(hips=(.035 * math.cos(a), .05 * math.sin(a), .015 * math.sin(2 * a)), sp=(7 * math.sin(a), 5 * math.cos(a), 8 * math.sin(a)), hd=(14 * math.cos(a), 6 * math.sin(2 * a), 16 * math.sin(a)),
                    R=(.04 * math.sin(a), .02 * math.cos(a), 0), L=(-.04 * math.sin(a), .02 * math.cos(a), 0))
    limp = dict(hips=(0, 0, -.17), sp=(0, 24, 0), hd=(0, 26, 0), R=(.12, .16, -.93), L=(.12, .16, -.93), Rd=S['Rd'], cr=-9, cl=-9)
    L['stun'] = Clip(1.5, [(0, limp)], loop=True, mod=wob, fps=30)
    arms_out = dict(R=(-.1, .75, .25), L=(-.1, .8, .3), Lw=0)
    if death == 'back':
        L['death'] = Clip(1.2, [(0, 'S'), (.1, dict(hips=(-.08, 0, -.12), hr=(6, -12, 4), sp=(10, -20, 6), hd=(0, -26, 0), cr=14, cl=14, **arms_out)),
                                (.34, dict(Rd=lay[0], Ru=lay[1], Ld=lay[0], Lu=lay[1], hips=(-.35, .02, -.42), hr=(10, -42, 4), sp=(6, -8, 4), hd=(0, -20, 0), fr=(.12, .1, 0, -8, 14), fl=(.05, .1, 0, 0, 14))),
                                (.62, dict(hips=(-.62, .03, -.86), hr=(12, -84, 2), sp=(4, 4, 2), hd=(8, -64, 10), fr=(.3, .16, .02, -30, 25), fl=(-.02, .16, .0, 0, 30), R=(.0, .8, .05), L=(.1, .85, .1))),
                                (.74, dict(hips=(-.62, .03, -.82), hd=(8, -78, 14), fl=(-.02, .2, .02, 0, 30), R=(0, .8, .16), L=(.1, .85, .2))),
                                (.92, dict(hips=(-.63, .03, -.86), hd=(14, -72, 18), R=(-.1, .85, -.02), L=(0, .9, 0))), (1.2, {})], settle=True, wind=None)
    else:
        L['death'] = Clip(1.2, [(0, 'S'), (.1, dict(hips=(-.06, 0, -.1), hr=(0, -8, 3), sp=(8, -14, 4), hd=(0, -18, 0), cr=12, cl=12, Lw=0)),
                                (.38, dict(hips=(.02, 0, -.52), hr=(6, 12, 5), sp=(8, 26, 6), hd=(6, 26, 6), R=(.3, .3, -.75), L=(.25, .35, -.8), fr=(-.42, .08, .02, 58, 10), fl=(-.46, .12, .02, 58, 10), cr=0, cl=0)),
                                (.52, dict(hips=(.04, 0, -.5), sp=(8, 18, 6))),
                                (.82, dict(hips=(.32, .02, -.86), hr=(12, 76, 8), sp=(8, 6, 6), hd=(40, 70, 10), R=(.6, .5, .1), L=(.1, .6, -.1), fr=(-.62, .14, .06, 75, 14), fl=(-.55, .16, .06, 75, 24))),
                                (.93, dict(hips=(.32, .02, -.83))), (1.03, dict(hips=(.32, .02, -.87))), (1.2, {})], settle=True)
    up = dict(hips=(0, 0, .0), sp=(0, -10, 0), hd=(0, -14, 0))
    L['victory'] = Clip(1.6, [(0, 'S'), (.22, dict(hips=(0, 0, -.16), sp=(0, 18, 0), hd=(0, 10, 0))), (.5, dict(R=(.15, .35, .95), Rd=(0, .1, 1), Ru=(1, 0, 0), cr=18, **up)),
                              (.66, dict(R=(.12, .32, .9))), (1.1, dict(R=(.14, .34, .93))), (1.6, {})])
    for k in ('basic_a', 'basic_b', 'basic_c', 'cast_1', 'cast_2', 'cast_3', 'ult'):
        L[k] = Clip(.6 if k != 'ult' else 1., [(0, 'S')])
    return L


# ---------------------------------------------------------------- key reduction
def quat(R):
    """3x3 -> xyzw"""
    t = np.trace(R)
    q = np.empty(4)
    if t > 0:
        s = math.sqrt(t + 1) * 2
        q[:] = ((R[2, 1] - R[1, 2]) / s, (R[0, 2] - R[2, 0]) / s, (R[1, 0] - R[0, 1]) / s, s / 4)
    else:
        i = int(np.argmax(np.diag(R)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(max(1 + R[i, i] - R[j, j] - R[k, k], 1e-12)) * 2
        q[i], q[j], q[k], q[3] = s / 4, (R[j, i] + R[i, j]) / s, (R[k, i] + R[i, k]) / s, (R[k, j] - R[j, k]) / s
    return q / np.linalg.norm(q)


def reduce_keys(t, X, tol, rot):
    """Indices to keep so linear interpolation stays inside tol (radians or metres)."""
    keep = {0, len(t) - 1}
    st = [(0, len(t) - 1)]
    while st:
        a, b = st.pop()
        if b - a < 2:
            continue
        f = ((t[a + 1:b] - t[a]) / (t[b] - t[a]))[:, None]
        Y = X[a] * (1 - f) + X[b] * f
        if rot:
            Y /= np.maximum(np.linalg.norm(Y, axis=1, keepdims=True), 1e-9)
            e = 2 * np.arccos(np.clip(np.abs(np.einsum('ij,ij->i', Y, X[a + 1:b])), 0, 1))
        else:
            e = np.linalg.norm(Y - X[a + 1:b], axis=1)
        i = int(np.argmax(e))
        if e[i] > tol:
            m = a + 1 + i
            keep.add(m)
            st += [(a, m), (m, b)]
    return sorted(keep)
