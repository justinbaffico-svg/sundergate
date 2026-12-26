"""Reusable costume and anatomy pieces built on the mesh kit."""
from .mesh import *
from .sdf import Sculpt


def hand_frame(rig, s, fwd=(1, 0, 0)):
    """Bind frame of a hand: columns are fingers, thumb, back of the hand (left-handed for the left)."""
    f = norm(rig.J['fingers_' + s] - rig.J['hand_' + s])
    t = norm(A(fwd, float) - (A(fwd, float) @ f) * f)
    b = np.cross(f, t) * (1 if s == 'r' else -1)
    return np.stack([f, t, b], 1)


def put_hand(rig, s, scale=1., pose='grip', fat=1., claw=0., fseg=5):
    """Hand mesh in bind position on bone hand_s."""
    h = hand('r', scale, pose, fat, claw, fseg)
    h.xf(hand_frame(rig, s), rig.J['hand_' + s])
    return h.bone('hand_' + s)


def grip_point(rig, s, scale=1.):
    return rig.J['hand_' + s] + hand_frame(rig, s) @ (A([.075, 0, -.032]) * scale)


def held(rig, s, parts, scale=1., gun=False):
    """Move weapon parts from weapon space into the bind-pose hand and set the pose axes.
    Weapon space: grip at the origin, X along the thumb (blade), Z along the knuckles.
    gun=True: X is the barrel (along the knuckles), Z is up (thumb side)."""
    H = hand_frame(rig, s)
    d, u = (H[:, 0], H[:, 1]) if gun else (H[:, 1], H[:, 0])
    rig.grip[s] = (d, u)
    R, g = frame(d, u), grip_point(rig, s, scale)
    for p in parts:
        p.xf(R, g)
        if p.W is None:
            p.bone('hand_' + s)
    return lambda q: g + R @ A(q, float)


def second_grip(rig, p, fingers, thumb, scale=1., gun=False):
    """Left hand hold: p is the grip point in weapon space; fingers/thumb directions in weapon space."""
    H = hand_frame(rig, 'r')
    d, u = (H[:, 0], H[:, 1]) if gun else (H[:, 1], H[:, 0])
    R, g = frame(d, u), grip_point(rig, 'r', scale)
    f = norm(R @ A(fingers, float))
    t = R @ A(thumb, float)
    t = norm(t - (t @ f) * f)
    T = np.stack([f, t, -np.cross(f, t)], 1)
    rig.grip2_rot = T @ hand_frame(rig, 'l').T
    rig.grip2 = g + R @ A(p, float) - T @ (A([.075, 0, -.032]) * scale)


def body(rig, s, m=0, limb=1., torso=1., waist=.8, bust=0., hips=1., shoulder=1., bone_neck=True, arms=True, legs=True, foot=True, m_arm=None, m_leg=None):
    """Lay anatomical masses along the skeleton of an adult: s is a Sculpt, m the material index."""
    J, H = rig.J, rig.H
    ma = m if m_arm is None else m_arm
    ml = m if m_leg is None else m_leg
    t = torso * H
    s.ell(J['hips'] + [0, 0, -.01 * H], (.062 * t, .088 * t * hips, .062 * t), 'hips', m, .05)
    s.cone(J['hips'] + [0, 0, .02 * H], J['spine'] + [0, 0, .03 * H], .058 * t * (hips + waist) / 2, .056 * t * waist, 'spine', m, .05, flat=((1, 0, 0), .82))
    c = J['chest']
    s.ell(c + [.004 * H, 0, .035 * H], (.066 * t, .094 * t * shoulder, .092 * t), 'chest', m, .05)
    s.both('ell', c + [.034 * H, .04 * H, .052 * H], (.036 * t, .046 * t, .040 * t), bone='chest', mat=m, k=.03)
    if bust:
        s.both('ell', c + [.052 * H, .038 * H, .035 * H], A([.036, .036, .036]) * H * bust, bone='chest', mat=m, k=.025)
    s.both('ell', c + [-.034 * H, .05 * H, .05 * H], (.03 * t, .045 * t, .06 * t), bone='chest', mat=m, k=.03)
    s.cone(J['neck'] + [0, 0, -.02 * H], J['head'] + [.005 * H, 0, .02 * H], .034 * H * limb, .031 * H * limb, 'neck', m, .03)
    s.both('cone', c + [-.01 * H, .03 * H, .115 * H], J['upperarm_l'] + [0, -.01 * H, .005 * H], .026 * t, .034 * t, bone='clav_l', mat=m, k=.04)
    if arms:
        for sd in 'lr':
            a, b, w = J['upperarm_' + sd], J['forearm_' + sd], J['hand_' + sd]
            s.ell(a + (b - a) * .12, A([.040, .040, .046]) * H * limb, 'upperarm_' + sd, ma, .03)
            s.path([a, a + (b - a) * .45, b], A([.036, .034, .025]) * H * limb, 'upperarm_' + sd, ma, .03)
            s.path([b, b + (w - b) * .3, w], A([.025, .030, .019]) * H * limb, 'forearm_' + sd, ma, .02)
    if legs:
        for sd in 'lr':
            a, b, w = J['thigh_' + sd], J['shin_' + sd], J['foot_' + sd]
            s.path([a + [0, 0, -.005 * H], a + (b - a) * .4 + [.008 * H, 0, 0], b + [.004 * H, 0, 0]], A([.056 * hips ** .5, .050, .034]) * H * limb, 'thigh_' + sd, ml, .035)
            s.path([b, b + (w - b) * .3 + [-.012 * H, 0, 0], w], A([.033, .036, .022]) * H * limb, 'shin_' + sd, ml, .025)
            if foot:
                q = J['toe_' + sd]
                s.cone(w + [-.02 * H, 0, -.018 * H], q + [-.01 * H, 0, .014 * H], .026 * H * limb, .024 * H * limb, 'foot_' + sd, ml, .025)
                s.cone(q + [-.02 * H, 0, .012 * H], J['tiptoe_' + sd] + [0, 0, .008 * H], .025 * H * limb, .016 * H * limb, 'toe_' + sd, ml, .02)
    return s


def ribbon(path, widths, side=(0, 1, 0), nu=4, nv=10, thick=.01, curl=0., wave=0., waves=2., tatter=0., seed=0, sides=None, sharp=60, folds=None, trim=None):
    """Cloth strip along a path. widths taper it (0 = point). curl bows it across; tatter eats the edges."""
    P = resample(path, nv)
    W = resample(widths, nv)
    S = np.repeat(norm(side)[None], nv, 0) if sides is None else norm(resample(sides, nv))
    T = norm(np.gradient(P, axis=0))
    N = norm(np.cross(S, T))
    rs = np.random.RandomState(abs(int(seed * 7919)) % 99991)
    rows = []
    for j in range(nv):
        v = j / (nv - 1)
        u = np.linspace(-1, 1, nu)
        jl = 1 - tatter * rs.uniform(0, 1, nu) * v if tatter else 1
        off = curl * (1 - u * u) * W[j] + wave * v * np.sin(waves * math.pi * v * 2 + u * 1.6 + seed)
        if folds:
            off = off + folds[1] * (.25 + .75 * v) * np.sin(folds[0] * math.pi * (u + 1) + seed)
        rows.append(P[j] - np.outer(u * W[j] * jl, S[j]) + np.outer(off, N[j]))
    return sheet(rows, nu, nv, thick, linear_v=True, sharp=sharp, trim=trim, rim='pinch')


def skirt(rows, nu=24, nv=8, gap=0., folds=9, fold=.02, thick=.012, power=1.4, phase=0., drop=None, hem=None, sharp=60, trim=None):
    """Lofted garment. rows: (z, cx, rx, ry[, cy]) from top to bottom. gap: opening at the front in degrees.
    folds deepen towards the hem. hem(angle 0..1) -> extra drop of the bottom edge."""
    out = []
    n = max(nu, 24)
    a = np.radians(gap / 2 + (360 - gap) * np.linspace(0, 1, n, endpoint=gap > 0))
    k = len(rows)
    for j, r in enumerate(rows):
        z, cx, rx, ry = r[:4]
        cy = r[4] if len(r) > 4 else 0
        P = np.stack([cx + rx * np.cos(a), cy + ry * np.sin(a), np.full(n, z, float)], 1)
        if hem is not None and j:
            P[:, 2] += hem(np.linspace(0, 1, n)) * (j / (k - 1)) ** 2
        out.append(P)
    f = lambda u, v: fold * v ** power * np.sin(folds * 2 * np.pi * u + phase) if folds else 0
    return sheet(out, nu, nv, thick, closed=gap == 0, fold=f, drop=drop, sharp=sharp, trim=trim, rim='pinch')


def band(c, r, h=.04, thick=.02, seg=18):
    """Belt or cuff: ellipse centre c, radii r=(rx, ry)."""
    rx, ry = r
    a = np.arange(seg) * TAU / seg
    rows = []
    for dr, dz in ((0, -.5), (thick, -.36), (thick, .36), (0, .5)):
        rows.append(np.stack([(rx + dr) * np.cos(a), (ry + dr) * np.sin(a), np.full(seg, dz * h)], 1))
    return grid(np.stack(rows), closed_u=True, sharp=50).move(*c)


def limb_plate(a, b, r0, r1, arc=170, facing=(1, 0, 0), flare=.0, thick=.014, nu=7, nv=5, bulge=.12, point=0., ridge=0.):
    """Curved armour plate wrapped round a limb from a to b, facing a direction. point extends the lower middle edge."""
    a, b = A(a, float), A(b, float)
    d = norm(b - a)
    f = norm(A(facing, float) - (A(facing, float) @ d) * d)
    s = np.cross(d, f)
    L = np.linalg.norm(b - a)
    rows = []
    t = np.radians(np.linspace(-arc / 2, arc / 2, 9))
    for v in np.linspace(0, 1, 5):
        r = r0 + (r1 - r0) * v + bulge * r0 * math.sin(math.pi * v) + flare * max(0, v - .7) / .3
        w = np.cos(t / (arc / 180) * 1.0).clip(0) ** 2
        rr = r * (1 + ridge * np.exp(-(t / .22) ** 2))
        z = L * v + point * w * (max(0, v - .5) * 2) ** 1.5
        rows.append(a + np.outer(np.cos(t) * rr, f) - np.outer(np.sin(t) * rr, s) + np.outer(z, d))
    return orient_out(sheet(rows, nu, nv, thick, sharp=50), a, b)


def orient_out(p, a, b):
    """Flip a wrapped plate if it faces the limb axis (uses the outer half of the shell)."""
    d = norm(A(b, float) - A(a, float))
    c = np.array([p.V[list(f)].mean(0) for f in p.F])
    n = fnormals(p.V, p.F)
    q = c - a - np.outer((c - a) @ d, d)
    k = len(p.F) // 2
    far = np.linalg.norm(q, axis=1)
    out = far > np.median(far)
    return p.flip() if np.einsum('ij,ij->', n[out], q[out]) < 0 else p


def eyes(centre, y, size, m, bone='head', tilt=18, seg=6):
    """Pair of glowing almond eyes on +X facing side."""
    p = ball(size, seg * 2, 5).rot(roll=-tilt).move(centre[0], y, centre[2]).mat(m).bone(bone)
    return [p, p.mirror()]


def face(rig, skin, lip, brow, iris, tris=1500, jaw=1., nose=1., scale=1., brows=True, tilt=0., voxel=.0075, lashes=None):
    """Human head sculpt on the head bone. Returns [head, eyes...]. Sizes assume a 0.235 m head times scale."""
    J = rig.J['head']
    q = lambda x, y, z: J + A([x, y, z]) * scale
    s = Sculpt(.018 * scale)
    k = scale
    s.ell(q(.002, 0, .138), A([.098, .077, .102]) * k, 'head', 0)
    s.cone(q(.030, 0, .078), q(.072, 0, .034), .058 * k * jaw, .029 * k * jaw, 'head', 0, .05 * k)
    s.both('cone', q(.055, .040, .100), q(.040, .055, .085), .027 * k, .026 * k, bone='head', mat=0, k=.04 * k)
    s.cone(q(.092, 0, .128), q(.1115, 0, .094), .0075 * k * nose, .0115 * k * nose, 'head', 0, .012 * k)
    s.both('cone', q(.0935, .015, .1495), q(.080, .052, .1495 + tilt), .0072 * k, .0042 * k, bone='head', mat=2 if brows else 0, k=.008 * k)
    s.both('ell', q(.104, .032, .126), A([.022, .021, .0125]) * k, bone='head', mat=0, k=.010 * k, op='-')
    s.ell(q(.088, 0, .0665), A([.0105, .021, .0050]) * k, 'head', 1, .006 * k)
    s.ell(q(.0865, 0, .0575), A([.012, .018, .006]) * k, 'head', 1, .006 * k)
    s.both('ell', q(-.005, .078, .115), A([.017, .009, .026]) * k, bone='head', mat=0, k=.008 * k)
    s.cone(rig.J['neck'] + [0, 0, -.03], q(-.005, 0, .055), .050 * k, .046 * k, 'neck', 0, .03 * k)
    out = [s.mesh([skin, lip, brow], tris, voxel, csoft=.003)]
    white = Mat('#e9e4dc', .25, 0, wear=0, cav=0, var=0)
    for sg in (1, -1):
        c = q(.0765, sg * .0315, .1255)
        e = ball(.0195 * k, 10, 8).rot(pitch=90).move(*c).mat(white)
        d = norm(e.V - c) @ norm([1, sg * .10, 0])
        e.tint(iris, (d > .82) * 1.).tint('#050507', (d > .955) * 1.)
        out.append(e.bone('head'))
        lid = lashes or brow
        out.append(tube([q(.094, sg * .012, .1295), q(.0965, sg * .03, .1375), q(.083, sg * .053, .131)], [.002 * k, .0042 * k, .002 * k], 4, 5, caps='pp').mat(lid).bone('head'))
    return out


def on_surface(part, points, d=(1, 0, 0), start=2., lift=.004):
    """Project points along d onto a part (first hit), lifted back off the surface."""
    bv = BVHTree.FromPolygons([tuple(v) for v in part.V], part.F)
    d = norm(d)
    out = []
    for p in points:
        o = A(p, float) - d * start
        h = bv.ray_cast(Vector(o), Vector(d))[0]
        out.append((A(h) if h is not None else A(p, float)) - d * lift)
    return out
