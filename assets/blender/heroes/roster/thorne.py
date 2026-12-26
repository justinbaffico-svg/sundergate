"""THORNE, the Verdant Oath. Primary shape: antlers over a long stooping body, a staff taller than both.
Secondary: shingled leaf mantle, root legs. Tertiary: deer-skull mask of pale wood, sap heart, hanging lantern."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

BARK = Mat('#4c3826', .85, 0, wear=.6, wearcol='#a08158', var=.22, vfreq=9, cav=.75)
BARK2 = Mat('#33261b', .88, 0, wear=.55, wearcol='#7d6343', var=.2, vfreq=9, cav=.75)
PALE = Mat('#c9b68c', .6, 0, wear=.5, wearcol='#fff2c8', var=.1, cav=.8)
MOSS = Mat('#4d6b26', .95, 0, wear=.4, wearcol='#a3c04a', var=.25, vfreq=14)
LEAF = Mat('#3f6a2a', .7, 0, wear=.4, wearcol='#9ec653', var=.16)
SAP = Mat('#d2f24a', .4, 0, emis=.42, wear=0, cav=0, var=0)
FLAME = Mat('#6dff52', .4, 0, emis=.5, wear=0, cav=0, var=0)
IRON = Mat('#3b3a30', .5, .8, wear=.8, wearcol='#c7a65a', var=.1)
CLOTH = Mat('#5f7a3a', .85, 0, team=.95, wear=.3)
ROPE = Mat('#a88b57', .9, 0, wear=.3)


def rig():
    J = dict(hips=(-.02, 0, 1.06), spine=(-.05, 0, 1.18), chest=(-.03, 0, 1.38), neck=(.10, 0, 1.76), head=(.17, 0, 1.82), top=(.20, 0, 2.08),
             clav=(0, .06, 1.67), upperarm=(-.01, .27, 1.67), forearm=(-.05, .48, 1.27), hand=(.05, .62, .92), fingers=(.08, .66, .80),
             thigh=(-.01, .115, 1.03), shin=(.05, .15, .57), foot=(-.06, .16, .13), toe=(.12, .17, .035), tiptoe=(.24, .175, .025))
    r = Rig(2.2, J)
    r.pauldrons(.45)
    r.chain('mant', 'chest', [(-.24, 0, 1.60), (-.33, 0, 1.30), (-.37, 0, 1.00), (-.40, 0, .70)], stiff=.10, damp=.12, wind=.6, radius=.05)
    r.chain('ribl', 'hips', [(.10, .10, 1.02), (.13, .12, .78), (.13, .13, .52)], stiff=.05, radius=.04, phase=1)
    r.chain('beard', 'head', [(.27, 0, 1.76), (.27, 0, 1.62), (.25, 0, 1.46)], stiff=.14, damp=.12, wind=.5, cols=False)
    r.caps = [('thigh_l', 'shin_l', .10), ('thigh_r', 'shin_r', .10), ('hips', 'chest', .17)]
    return r


def branch(pts, r0, r1, seg=6, n=9, m=BARK, wob=.012, seed=0, caps='rp', knots=.12):
    p = resample(A(pts), n)
    rs = np.random.RandomState(seed)
    p[1:-1] += rs.uniform(-wob, wob, (n - 2, 3))
    rad = np.linspace(r0, r1, n) * (1 + knots * rs.uniform(-1, 1, n))
    return tube(p, rad, seg, caps=caps).mat(m)


def staff():
    """Grip at origin, X up the staff, Z towards the knuckles."""
    P = []
    P.append(branch([(-1.02, 0, .02), (-.5, 0, -.015), (0, 0, 0), (.45, 0, .02), (.86, 0, -.03), (1.08, 0, -.06)], .020, .030, 7, 16, BARK2, .008, 3, 'pr'))
    # a second root winds up the shaft
    t = np.linspace(-.9, .95, 30)
    P.append(tube(np.stack([t, .028 * np.cos(t * 9), .028 * np.sin(t * 9) - .01 * t], 1), .0105, 5).mat(BARK).tint('#d2f24a', lambda V, u: (np.abs(((u[:, 1] * 7) % 1) - .5) < .12) * .7, emis=.12))
    # crook: hooks forward, with thorn tines behind
    P.append(branch([(1.02, 0, -.05), (1.22, 0, -.07), (1.37, 0, .02), (1.42, 0, .16), (1.35, 0, .28), (1.24, 0, .31)], .034, .012, 7, 14, BARK2, .004, 5))
    for a, b, c in (((1.12, 0, -.06), (1.26, .06, -.16), (1.44, .08, -.20)), ((1.25, 0, -.05), (1.42, -.04, -.10), (1.62, -.05, -.10)), ((1.38, 0, .06), (1.54, .02, .06), (1.70, .02, .12))):
        P.append(branch([a, b, c], .020, .004, 5, 6, BARK2, .004, 7))
    for i in range(7):
        x = [1.45, 1.62, 1.58, 1.43, 1.16, 1.40, 1.70][i]
        y = [.08, -.05, -.05, .07, -.03, 0, .02][i]
        z = [-.19, -.10, -.11, .10, -.09, .19, .12][i]
        P.append(leaf(.10, .034, .02, .005, 3, 4).place((x, y, z), norm(np.random.RandomState(i).normal(size=3) + [.4, 0, .3]), (0, 0, 1)).mat(LEAF).grad('#c8d94a', (x, y, z), (x + .1, y, z), .7))
    # lashings and a team ribbon under the crook
    for x in (.70, .74, .78):
        P.append(ring(.036, .010, 9, 4, axis='x').move(x, 0, -.02).mat(ROPE))
    P.append(ribbon([(.76, .0, .02), (.62, .02, .08), (.44, .01, .10), (.26, .0, .13)], [.022, .034, .034, .004], side=(0, 1, 0), nu=3, nv=8, thick=.007, wave=.02).mat(CLOTH))
    # iron ferrule
    P.append(tube([(-1.10, 0, .02), (-1.0, 0, .02), (-.88, 0, .012)], [.004, .028, .026], 7, 3, caps='po').mat(IRON))
    return P


def lantern(c):
    """Hanging cage about c (world bind space, weights on 'lantern')."""
    P = [lathe([(.0, .13), (.02, .13), (.032, .10), (.085, .075), (.092, .06), (.075, .055), (0, .06)], 8).mat(IRON), lathe([(0, -.115), (.05, -.115), (.07, -.10), (.085, -.075), (.075, -.065), (0, -.07)], 8).mat(IRON)]
    for i in range(4):
        t = i * TAU / 4 + .4
        d = A([math.cos(t), math.sin(t), 0])
        P.append(tube([d * .072 + [0, 0, .06], d * .094, d * .072 + [0, 0, -.07]], .008, 4, 4, caps='oo').mat(IRON))
    P.append(ring(.022, .006, 8, 4, axis='x').move(0, 0, .148).mat(IRON))
    f = tube([(0, 0, -.062), (.0, 0, -.03), (.006, .004, .015), (-.006, 0, .06)], [.022, .048, .034, .003], 8, 8, caps='rp').mat(FLAME)
    P.append(f.tint('#f4ffb0', lambda V, u: smooth(.02, -.04, V[:, 2]), emis=.75))
    return [p.move(*c) for p in P]


def build():
    r = rig()
    m = Model(r)
    J = r.J
    # trunk and limbs as one gnarled sculpt; radii stay lean so the joints read as knots
    s = Sculpt(.04)
    s.path([J['hips'] + [0, 0, -.04], (-.05, 0, 1.24), (-.04, 0, 1.46)], [.125, .105, .165], ['hips', 'spine'], 0)
    s.ell((-.05, 0, 1.55), (.17, .235, .20), 'chest', 0)
    s.ell((-.12, 0, 1.70), (.14, .20, .12), 'chest', 0)
    s.cone((.0, 0, 1.70), J['head'] + [-.02, 0, .02], .10, .07, 'neck', 0)
    for sd in 'lr':
        u, e, h = (J[k + sd] for k in ('upperarm_', 'forearm_', 'hand_'))
        s.cone(J['clav_' + sd], u, .10, .10, 'clav_' + sd, 0)
        s.path([u, u + (e - u) * .5, e], [.095, .062, .058], 'upperarm_' + sd, 0)
        s.path([e, e + (h - e) * .45, h], [.062, .072, .042], 'forearm_' + sd, 0)
        t, k, f, o = (J[x + sd] for x in ('thigh_', 'shin_', 'foot_', 'toe_'))
        s.path([t, t + (k - t) * .45, k], [.115, .098, .066], 'thigh_' + sd, 0)
        s.path([k, k + (f - k) * .35 + [-.02, 0, 0], f], [.070, .074, .055], 'shin_' + sd, 0)
        s.cone(f + [-.02, 0, -.03], o + [0, 0, .025], .07, .055, 'foot_' + sd, 0)
    # hollow for the sap heart
    s.ell((.12, 0, 1.50), (.11, .072, .125), 'chest', 0, .02, op='-')
    axis = lambda P: noise(P * [1, 1, .16], 26, 11, 2)      # vertical grain
    b = s.mesh([BARK], 3200, .017, disp=lambda P: .010 * axis(P) + .004 * noise(P, 20, 3))
    g = noise(b.V * [1, 1, .16], 26, 11, 2)
    b.tint('#22180f', smooth(.05, .5, g) * .75).tint('#8c6f49', smooth(.1, .55, -g) * .45)
    b.tint('#4d6b26', lambda V, u: np.clip(smooth(.1, .8, vnormals(V, b.F)[:, 2]) * smooth(1.3, 1.75, V[:, 2]) + smooth(.2, .6, noise(V, 5, 8)) * .7 * (V[:, 2] < .8), 0, .85), rough=.95)
    # sap lit from within
    d = np.linalg.norm((b.V - [.10, 0, 1.50]) / [.13, .085, .145], axis=1)
    b.tint('#d2f24a', smooth(1.06, .80, d) * (b.V[:, 0] > .0), emis=.30, wear=0)
    m.add(b, tag='body')
    m.add(hull(norm(np.random.RandomState(4).normal(size=(16, 3))) * [.05, .048, .075], .006).move(.045, 0, 1.50).mat(SAP).bone('chest'), tag='heart')
    for sg in (1, -1):      # ribs of root closing over the hollow
        for z, k in ((1.585, .8), (1.51, 1.), (1.43, .9)):
            m.add(branch([(.055, sg * .125 * k, z + .035), (.125, sg * .085 * k, z + .01), (.142, sg * .022, z - .025)], .017, .007, 5, 6, BARK2, .003, int(z * 100)).bone('chest'), tag='heart')
    # hands: long twig fingers
    for sd in 'lr':
        m.add(put_hand(r, sd, 1.28, 'grip' if sd == 'r' else 'claw', fat=.95, claw=.045).mat(BARK2), tag='hands')
    # root feet
    for sd, sg in (('l', 1), ('r', -1)):
        f = J['foot_' + sd]
        for i, (a, L) in enumerate(((-32, .20), (-4, .27), (26, .21), (165, .15), (100, .12))):
            dr = A([math.cos(math.radians(a)), sg * math.sin(math.radians(a)), 0])
            q = branch([f + [0, 0, -.02], f + dr * L * .45 + [0, 0, -.055], f + dr * L * .8 + [0, 0, -.098], f + dr * L * 1.15 + [0, 0, -.108]], .046, .010, 6, 6, BARK, .006, i, 'or')
            q.V[:, 2] = np.maximum(q.V[:, 2], .0)
            m.add(q.bone(('toe_' if i < 3 else 'foot_') + sd) if i >= 3 else q.blend('foot_' + sd, 'toe_' + sd, lambda V, u, f=f: smooth(.08, .16, V[:, 0] - f[0])), tag='feet')
        k = J['shin_' + sd]
        m.add(limb_plate(k + [.0, 0, .10], k + [-.03, 0, -.16], .085, .080, 150, (1, 0, 0), thick=.018, nu=5, nv=5, point=.05, ridge=.12).rough_up(.006, 20).mat(BARK2).mottle('#4d6b26', 9, .1, .4, .7).bone('shin_' + sd), tag='feet')
    # mask: long deer skull of pale wood
    H = J['head']
    s = Sculpt(.025)
    s.ell(H + [.015, 0, .115], (.115, .092, .105), 'head', 0)
    s.path([H + [.06, 0, .10], H + [.17, 0, .035], H + [.265, 0, -.035]], [.082, .054, .034], 'head', 0, .04)
    s.both('cone', H + [.055, .070, .135], H + [.125, .058, .095], .028, .018, bone='head', mat=0, k=.02)
    s.both('ell', H + [.105, .073, .095], (.034, .026, .021), bone='head', mat=0, k=.010, op='-', R=eul(-20, 25, 0))
    s.both('ell', H + [.275, .020, -.022], (.022, .009, .012), bone='head', mat=0, k=.008, op='-')
    s.cone(H + [.10, 0, .16], H + [.23, 0, .035], .006, .004, 'head', 0, .02)
    s.both('cone', H + [.16, .034, -.028], H + [.26, .018, -.066], .016, .010, bone='head', mat=0, k=.012)
    mask = s.mesh([PALE], 1100, .0095)
    mask.tint('#4c3826', lambda V, u: np.clip(smooth(.02, -.07, V[:, 0] - H[0]) + .6 * smooth(-.02, -.07, V[:, 2] - H[2] - .3 * (.3 - V[:, 0] + H[0]) + .06), 0, 1))
    mask.tint('#5c4a2c', lambda V, u: smooth(.2, .6, noise(V * [.25, 1, 1], 38, 2)) * .5)
    # painted sigil down the brow
    mask.tint('#7ea23a', lambda V, u: (np.abs(V[:, 1]) < .017) * (V[:, 0] - H[0] > .05) * (V[:, 0] - H[0] < .19) * (V[:, 2] > H[2] + .06) * .75)
    m.add(mask, tag='mask')
    e = ball((.013, .017, .015), 8, 5).move(*(H + [.098, .064, .094])).mat(SAP).tint(None, 1., emis=.7).bone('head')
    m.add(e, both=True, tag='mask')
    # leaf ears
    m.add(leaf(.17, .050, .03, .009, 5, 6).place(H + [-.02, .085, .11], (-.35, .9, .15), (.5, .2, 1)).mat(LEAF).grad('#a9c654', H + [0, .1, .1], H + [-.05, .26, .13], .7).bone('head'), both=True, tag='mask')
    # antlers: broad, sweeping, with tines, buds and new leaves
    def antler(sg):
        o = H + A([-.005, sg * .055, .195])
        main = [o, o + A([-.07, sg * .13, .10]), o + A([-.05, sg * .30, .22]), o + A([.04, sg * .38, .42]), o + A([.10, sg * .34, .58])]
        P = [branch(main, .032, .006, 7, 13, PALE, .005, 11, 'op', .08)]
        c = resample(A(main), 13)
        for i, d, L in ((2, (.75, .05, .75), .19), (5, (.30, .35, 1.), .23), (7, (.6, .25, .8), .22), (9, (-.3, .75, .8), .20), (10, (.8, -.3, .8), .15), (4, (-.6, .5, .7), .14)):
            dd = norm(A(d) * [1, sg, 1])
            P.append(branch([c[i], c[i] + dd * L * .55 + [0, 0, .01], c[i] + dd * L + [.02, 0, .045]], .018, .004, 5, 6, PALE, .003, i, 'op'))
        P = [p.grad('#6a5233', o + [0, 0, .16], o - [0, 0, .03], .85) for p in P]
        for i, q in ((12, c[-1]), (7, c[7] + norm(A([.6, .25 * sg, .8])) * .22)):
            P.append(ball(.017, 6, 5).move(*q).mat(SAP))
        rs = np.random.RandomState(6)
        for i in (3, 5, 6, 8, 9, 10, 11):
            d = norm(rs.normal(size=3) * [.6, .6, .3] + [-.2, sg * .5, -.15])
            P.append(leaf(.095, .032, .02, .005, 3, 4).place(c[i], d, (0, 0, 1)).mat(LEAF).grad('#cfdc58', c[i], c[i] + d * .1, .6))
        return P
    for sg in (1, -1):
        for p in antler(sg):
            m.add(p.bone('head'), tag='antlers')
    # hanging moss beard
    for i, (y, L) in enumerate(((0, .34), (.035, .27), (-.035, .28), (.065, .19), (-.065, .20))):
        x = .22 - abs(y) * 1.4
        m.add(ribbon([H + [x, y, -.05], H + [x + .015, y * 1.15, -.05 - L * .5], H + [x - .02, y * 1.0, -.05 - L]], [.022, .028, .003], nu=3, nv=7, thick=.014, seed=i, tatter=.4, wave=.01).mat(MOSS).grad('#8da63c', H + [.2, 0, -.05], H + [.2, 0, -.36], .7).chain(['beard0', 'beard1'], lambda V, u: u[:, 1] * .9).mixw('head', lambda V, u: smooth(.3, 0, u[:, 1])), tag='beard')
    # mantle: a hide of moss under rows of big leaves, weighted to a chain
    mc = [c for c in r.chains if c['names'][0] == 'mant0'][0]['names']
    under = sheet([[(-.02, .25, 1.74), (-.20, .14, 1.79), (-.25, 0, 1.80), (-.20, -.14, 1.79), (-.02, -.25, 1.74)], [(-.13, .30, 1.52), (-.27, .17, 1.52), (-.31, 0, 1.52), (-.27, -.17, 1.52), (-.13, -.30, 1.52)],
                   [(-.18, .24, 1.22), (-.31, .14, 1.20), (-.345, 0, 1.19), (-.31, -.14, 1.20), (-.18, -.24, 1.22)], [(-.24, .13, 1.0), (-.33, .08, .95), (-.35, 0, .92), (-.33, -.08, .95), (-.24, -.13, 1.0)]], 9, 7, .02, rim='pinch')
    under.mat(MOSS).tint('#2c3d18', lambda V, u: (V[:, 0] * 0 + 1) * under.inner * .8)
    under.chain(mc, lambda V, u: (1.60 - V[:, 2]) / .85).mixw('chest', lambda V, u: smooth(1.45, 1.62, V[:, 2]))
    m.add(under, tag='mantle')
    rs = np.random.RandomState(12)
    rows = [(.90, 4, .15, .30), (1.06, 5, .22, .31), (1.22, 6, .28, .31), (1.37, 6, .315, .30), (1.52, 7, .335, .29), (1.66, 6, .32, .27), (1.78, 5, .24, .22)]
    for j, (z, n, w, L) in enumerate(rows):
        for i in range(n):
            t = (i + .5 * (j % 2)) / (n - 1 + .5 * (j % 2)) * 2 - 1
            y = t * w * .92
            x = -.385 + .22 * t * t + max(0, z - 1.50) * .50 - .012 * (j % 2)
            tone = rs.uniform(0, 1)
            q = leaf(L * rs.uniform(.9, 1.2), .082, .012, .008, 5, 5)
            q.place((x, y, z + .05), norm([-.34 - .14 * rs.rand(), t * .55 + rs.uniform(-.1, .1), -1]), norm([-1, t * .75, .3])).mat(LEAF)
            q.tint('#c08f2a' if tone > .78 else '#7fa63a', lambda V, u: (.2 + .75 * u[:, 1]) * (1 if tone > .78 else .35 + tone * .6))
            q.tint('#1d2f0d', lambda V, u: smooth(.45, 0, u[:, 1]) * .85).tint('#dfe88a', lambda V, u: (np.abs(u[:, 0] - .5) < .05) * .45)
            if (j == 1 and i in (0, 2, 4)) or (j == 3 and i in (1, 4)) or (j == 5 and i in (0, 2, 4)):
                q.tint('#5f7a3a', lambda V, u: smooth(.1, .5, u[:, 1]), team=.9)
            q.chain(mc, np.full(len(q.V), np.clip((1.60 - z + .06) / .85, 0, 1)))
            q.mixw('chest', float(smooth(1.40, 1.58, z)))
            m.add(q, tag='mantle')
    for i, y in enumerate((-.15, -.05, .06, .16)):      # trailing vines break up the hem
        L = (.46, .62, .54, .40)[i]
        v = [(-.36, y, .96), (-.40, y * 1.2, .96 - L * .5), (-.41, y * 1.3, .96 - L)]
        m.add(tube(v, [.010, .008, .004], 4, 6).mat(BARK2).chain(mc[1:], lambda V, u: .35 + .65 * u[:, 1]), tag='mantle')
        for k in range(5):
            p = resample(A(v), 6)[k + 1]
            m.add(leaf(.095, .032, .01, .005, 3, 4).place(p, norm([-.5, (-1) ** k * .9, -.6]), (-1, 0, .4)).mat(LEAF).grad('#a9c64a', p, p + [-.05, 0, -.06], .7).chain(mc[1:], np.full(24, .4 + .12 * k)), tag='mantle')
    # shoulders: moss mounds, mushrooms, big collar leaves
    for sd, sg in (('l', 1), ('r', -1)):
        U = J['upperarm_' + sd]
        s = Sculpt(.03)
        s.ell(U + [-.01, sg * .005, .05], (.125, .125, .085), 'pauld_' + sd, 0)
        s.ell(U + [-.03, sg * -.09, .085], (.10, .09, .06), 'pauld_' + sd, 0)
        m.add(s.mesh([MOSS], 420, .016, disp=lambda P: .014 * noise(P, 24, 5, 2)), tag='shoulders')
        for i, (dx, dy, sz) in enumerate(((.05, .05, 1.), (-.02, .085, .75), (.085, .0, .6))):
            q = lathe([(.010, 0), (.009, .045), (.040, .046), (.028, .070), (0, .078)], 7).scale(sz * 1.25)
            m.add(q.rot(roll=-sg * 22, pitch=12).move(*(U + [dx, sg * dy, .108])).mat(PALE).tint('#d2f24a', lambda V, u, U=U, sz=sz: smooth(.045, .06, (V[:, 2] - U[2] - .108) / sz) * .85, emis=.10).bone('pauld_' + sd), tag='shoulders')
        for i in range(4):
            a = math.radians(-65 + i * 43)
            m.add(leaf(.23, .066, .06, .008, 5, 5).place(U + [math.sin(a) * .07, sg * .04, .055], norm([math.sin(a) * .9, sg * 1., -.25]), (0, sg * .3, 1)).mat(LEAF).grad('#c9b23a' if i % 2 else '#8fb43f', U, U + [math.sin(a) * .2, sg * .26, 0], .65).bone('pauld_' + sd), tag='shoulders')
    # belt of rope, bark tassets and prayer ribbon
    for z in (1.09, 1.115):
        m.add(ring(1., (.10, .013), 18, 5).scale(.142, .152, 1).move(-.03, 0, z).mat(ROPE).bone('hips'), tag='belt')
    m.add(ribbon([(.125, .07, 1.10), (.15, .10, .88), (.155, .115, .68), (.14, .12, .46)], [.050, .062, .062, .050], nu=4, nv=8, thick=.010, wave=.012, seed=2, trim=(0, .07)).mat(CLOTH).border('#d9c27a', 0, .07, team=0).chain(['ribl0', 'ribl1'], lambda V, u: u[:, 1]), tag='belt')
    for i, a in enumerate((58, 100, 150, 210, 260, 302)):
        t = math.radians(a)
        d = A([math.cos(t), math.sin(t), 0])
        q = leaf(.30, .075, .03, .012, 5, 5).place(A([-.03, 0, 1.10]) + d * .135, norm(d * .30 + [0, 0, -1]), d).mat(BARK2 if i % 2 else LEAF).mottle('#4d6b26', 12, 0, .4, .6)
        m.add(q.blend('hips', 'thigh_l' if math.sin(t) > 0 else 'thigh_r', lambda V, u: u[:, 1] * .6), tag='belt')
    # staff and lantern
    W = staff()
    at = held(r, 'r', W, 1.28)
    for p in W:
        m.add(p, tag='staff')
    hook = at((1.225, 0, .31))
    r.chain('lantern', 'hand_r', [hook, hook + [0, 0, -.13], hook + [0, 0, -.38]], stiff=.0, damp=.03, wind=.25, radius=.0, cols=False)
    ln = r.chains[-1]['names']
    m.add(links([hook, hook + [0, 0, -.10]], .018, .0055, 3).mat(IRON).bone(ln[0]), tag='lantern')
    for p in lantern(hook + [0, 0, -.27]):
        m.add(p.bone(ln[1]), tag='lantern')
    r.add('muzzle', ln[1], hook + [0, 0, -.27])
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(0, 0, -.05), hr=(8, 0, 0), sp=(-4, 10, 0), hd=(0, 2, 0), hf=.15, R=(.50, .34, -.36), Rd=(.05, .10, 1), Ru=(1, .2, 0), Rp=(-.7, 1, -.3), Rs=.7,
                L=(.30, .30, -.74), Ld=(.7, -.6, .3), Lu=(.55, .1, -.8), Lp=(-.7, 1, -.1), fr=(.10, .04, 0, 0, 16), fl=(-.14, .06, 0, 0, 26))


def clips(r):
    S = stance()
    r.knee_out = .25
    L = library(r, S, idle_T=3.2, breathe=1.2, death='front', idle=lambda u, s, c: dict(L=(.03 * s, 0, .03 * c), Lu=(.08 * s, 0, .08 * c), Rd=(.02 * c, 0, 0)))

    def arms(u, c, s, b):
        return dict(R=(.42 - .16 * c, .34, -.42 + .05 * b), Rd=(.55, .05, .85), Ru=(.85, .2, -.5), Rp=(-.7, 1, -.3), Rs=.6, L=(.16 + .46 * c, .28, -.68 + .16 * max(c, 0)), Lu=(.6 + .3 * c, .1, -.6 + .6 * c), Ld=(.3, -.7, .6), Lp=(-.8, .8, -.2))
    L['run'] = gait(r, S, duty=.27, reach=1.18, lean=17, bounce=.06, sway=.035, twist=10, chest=12, crouch=.10, lift=.30, arms=arms, kick=58, head=4)
    # spirit seed: flick the lantern forward on the crook
    L['basic_a'] = Clip(.55, [(0, 'S'), (.08, dict(sp=(-16, 2, 0), R=(.12, .45, -.12), Rd=(-.45, .15, .9), Ru=(.9, .1, .45), hips=(-.05, 0, -.06))), (.17, dict(hips=(.09, 0, -.12), hr=(16, 6, 0), sp=(16, 20, 0), R=(.80, .10, -.10), Rd=(.72, -.05, .70), Ru=(.7, 0, -.72), L=(-.05, .5, -.6))),
                              (.24, dict(R=(.82, .06, -.18), Rd=(.80, -.08, .6))), (.55, 'S')])
    # backhand: sweeps the staff across
    L['basic_b'] = Clip(.55, [(0, 'S'), (.08, dict(sp=(24, 6, 0), R=(.42, -.25, -.1), Rd=(-.1, -.6, .8), Ru=(.8, -.5, 0), hips=(-.03, .02, -.07))), (.17, dict(hips=(.08, -.02, -.10), hr=(-10, 4, 0), sp=(-22, 14, 0), R=(.72, .45, -.06), Rd=(.68, .30, .68), Ru=(.65, .5, -.6))), (.25, dict(sp=(-28, 12, 0), R=(.60, .62, -.08))), (.55, 'S')])
    # off-hand cast with twig fingers
    L['basic_c'] = Clip(.58, [(0, 'S'), (.09, dict(sp=(26, 4, 0), L=(-.20, .45, -.10), Lu=(-.3, .3, .9), Ld=(0, -1, .2))), (.18, dict(hips=(.09, 0, -.11), hr=(-10, 6, 0), sp=(-24, 16, 0), L=(.95, .0, .02), Lu=(1, 0, .15), Ld=(0, -.95, .3), R=(.2, .5, -.3))), (.27, dict(L=(.92, .05, .10), Lu=(.85, 0, .5))), (.58, 'S')])
    # briar line: butt of the staff driven into the ground
    L['cast_1'] = Clip(.7, [(0, 'S'), (.16, dict(hips=(-.02, 0, .0), sp=(-8, -12, 0), R=(.40, .15, .42), Rd=(-.05, .05, 1), L=(.45, -.1, .38), Lu=(.6, -.4, .7), cr=14, hd=(0, -8, 0))),
                            (.27, dict(hips=(.09, 0, -.30), hr=(6, 14, 0), sp=(4, 34, 0), R=(.62, .08, -.55), Rd=(.20, .0, .98), L=(.75, .30, -.50), Lu=(.7, .2, -.7), fr=(.24, .06, 0, 0, 12), fl=(-.28, .08, 0, 30, 24), hd=(0, 4, 0), cr=0)), (.42, dict(hips=(.09, 0, -.32))), (.7, 'S')], clamp=True)
    # bloom: gathers low, opens upwards
    L['cast_2'] = Clip(.75, [(0, 'S'), (.18, dict(hips=(0, 0, -.24), sp=(0, 30, 0), L=(.55, -.05, -.62), Lu=(.6, -.4, -.7), Ld=(0, -1, 0), hd=(0, 14, 0))), (.34, dict(hips=(0, 0, .02), sp=(0, -14, 0), hd=(0, -18, 0), L=(.45, .60, .62), Lu=(.2, .5, .85), Ld=(-.3, -.8, .4), R=(.42, .40, .10), Rd=(0, .15, 1), cl=16, cr=8)),
                             (.5, dict(L=(.40, .66, .62), sp=(0, -17, 0))), (.75, 'S')], wind=lambda t: (0, 0, 6 if .2 < t < .5 else 0))
    # livingwall: hauls the ground up with the off hand
    L['cast_3'] = Clip(.7, [(0, 'S'), (.16, dict(hips=(.05, 0, -.28), sp=(-20, 34, 0), L=(.60, .20, -.72), Lu=(.6, .2, -.8), Ld=(0, -1, .1))), (.32, dict(hips=(-.04, 0, -.02), sp=(14, -10, 0), hr=(14, 0, 0), L=(.62, .30, .55), Lu=(.45, .1, .9), Ld=(-.5, -.8, .3), hd=(0, -6, 0), cl=16)), (.45, dict(L=(.60, .32, .6))), (.7, 'S')])
    # overgrowth: staff lifted in both hands, planted, everything rises
    L['ult'] = Clip(1.35, [(0, 'S'), (.18, dict(hips=(0, 0, -.18), sp=(0, 22, 0))), (.42, dict(hips=(0, 0, .02), sp=(0, -20, 0), hd=(0, -20, 0), R=(.40, .10, .72), Rd=(0, 0, 1), L=(.42, -.02, .60), Lu=(.6, -.4, .7), Ld=(0, .1, 1), cr=20, cl=20, Rs=.9)),
                           (.60, dict(hips=(.06, 0, -.40), hr=(0, 14, 0), sp=(0, 36, 0), hd=(0, 10, 0), R=(.62, .02, -.45), Rd=(.12, 0, 1), L=(.70, -.04, -.25), cr=0, cl=0, fr=(.22, .10, 0, 0, 14), fl=(-.34, .10, 0, 36, 24))), (.72, dict(hips=(.06, 0, -.43))),
                           (.98, dict(hips=(0, 0, .0), hr=(0, 0, 0), sp=(0, -20, 0), hd=(0, -24, 0), L=(.2, .85, .55), Lu=(.0, .7, .7), Ld=(0, -.6, .8), R=(.45, .5, .05), Rd=(0, .1, 1), fr=S['fr'], fl=S['fl'], cl=14)), (1.12, dict(L=(.18, .88, .58))), (1.35, 'S')], wind=lambda t: (0, 0, 8 if .62 < t < 1. else 0))
    L['victory'] = Clip(1.8, [(0, 'S'), (.35, dict(hips=(0, 0, -.10), sp=(0, 18, 0), hd=(0, 18, 0), L=(.35, -.25, -.2), Lu=(-.2, -.8, .3), Ld=(-.2, .2, 1))), (.8, dict(hips=(0, 0, .0), sp=(0, -12, 0), hd=(0, -20, 0), R=(.35, .40, .30), Rd=(0, .1, 1), L=(.25, .75, .30), Lu=(.1, .7, .7), Ld=(-.2, -.7, .6), cr=10, cl=10)), (1.1, dict(R=(.35, .4, .36))), (1.8, {})])
    return L
