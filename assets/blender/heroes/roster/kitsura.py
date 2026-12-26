"""KITSURA, Nine-Tail Ronin. Primary shape: a fan of nine tails behind a narrow figure crossed by a very long blade.
Secondary: fox ears, wide sleeves, hakama. Tertiary: painted mask, braided sode, foxfire burning at every tail tip."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

CRIMSON = Mat('#a3161f', .75, 0, wear=.3, wearcol='#ec6a55', var=.09)
DARKRED = Mat('#5c0c16', .8, 0, wear=.3, wearcol='#a83a3a', var=.09)
WHITE = Mat('#ece4d6', .75, 0, wear=.15, var=.04, cav=.6)
MASK = Mat('#f4efe6', .28, 0, wear=.1, var=.02, cav=.6)
GOLD = Mat('#cf9f45', .32, .9, wear=.6, wearcol='#fff0ba', var=.08, cav=.7)
BLACK = Mat('#17151a', .5, .1, wear=.5, wearcol='#5c5866', var=.1)
HAIR = Mat('#e9e3dc', .5, 0, wear=.2, var=.07, cav=.6)
FUR = Mat('#f1e9dd', .85, 0, wear=.2, var=.05, cav=.5)
STEEL = Mat('#c7d0dc', .16, .95, wear=.4, var=.03)
FOX = Mat('#3f9dff', .4, 0, emis=.26, wear=0, cav=0, var=0)
SKIN = Mat('#d9a582', .55, 0, wear=0, cav=.3, var=.02)
TEAM = Mat('#7a1f2a', .7, 0, team=.95, wear=.3)


def rig():
    J = dict(hips=(0, 0, .945), spine=(0, 0, 1.045), chest=(0, 0, 1.18), neck=(0, 0, 1.415), head=(.01, 0, 1.48), top=(.01, 0, 1.725),
             clav=(0, .04, 1.365), upperarm=(-.005, .172, 1.365), forearm=(-.025, .345, 1.155), hand=(.02, .475, .96), fingers=(.035, .515, .88),
             thigh=(0, .09, .92), shin=(.018, .10, .50), foot=(-.014, .105, .088), toe=(.10, .112, .022), tiptoe=(.17, .115, .016))
    r = Rig(1.75, J)
    r.pauldrons(.42)
    r.tails = []
    for i in range(9):
        t = (i - 4) / 4.                    # -1..1 across the fan
        a = math.radians(90 - t * 74)       # angle in the YZ fan plane
        R = .90 - .10 * abs(t) + (.07 if i % 2 else 0)
        d = A([0, math.cos(a), math.sin(a)])
        o = A([-.13, t * -.045 * -1, .97])
        pts = [o, o + A([-.24, 0, -.05]) + d * .16 * R, o + A([-.45, 0, .02]) + d * .52 * R, o + A([-.36, .10 * t, .02]) + d * .98 * R + A([0, .09 * (1 if t >= 0 else -1), -.05 * abs(t)])]
        names = r.chain('t%d' % i, 'hips', pts, stiff=.10, damp=.10, grav=.12, wind=.40, sway=9, phase=i * .8, cols=False)
        r.tails.append((names, A(pts), t))
    r.chain('hair', 'head', [(-.10, 0, 1.66), (-.20, 0, 1.52), (-.24, 0, 1.24)], stiff=.05, damp=.08, radius=.04, wind=.7)
    r.chain('obi', 'hips', [(-.02, .15, 1.02), (-.02, .19, .60)], stiff=.05, damp=.08, radius=.05)
    r.caps = [('thigh_l', 'shin_l', .09), ('thigh_r', 'shin_r', .09), ('hips', 'chest', .15)]
    return r


def odachi():
    """Grip at the origin between the hands' upper position; blade +X, edge +Z."""
    n = 15
    x = np.linspace(.17, 1.42, n)
    k = (x - .17) / 1.25
    path = np.stack([x, 0 * x, -.085 * k ** 2 + .0], 1)         # curved away from the edge
    w = .052 * (1 - .22 * k)
    w[-1] = .004
    w[-2] *= .72
    B = blade(path, w, .012 * (1 - .3 * k), up=(0, 0, 1), edge='single', caps='fp', sharp=22).mat(STEEL)
    B.tint('#3f9dff', lambda V, u: smooth(.25, .5, np.array([(v[2] - np.interp(v[0], path[:, 0], path[:, 2])) / max(np.interp(v[0], x, w), .004) for v in V])) * .75, emis=.10)
    P = [B]
    P.append(tube([(.14, 0, 0), (.20, 0, 0)], [(.013, .032), (.010, .028)], 6, 2, sect=3, caps='ff', up=(0, 0, 1)).mat(GOLD))
    P.append(lathe([(0, -.006), (.054, -.007), (.058, 0), (.054, .007), (0, .006)], 14, axis='x').move(.135, 0, 0).mat(BLACK).tint('#cf9f45', lambda V, u: (np.hypot(V[:, 1], V[:, 2]) > .056) * 1., metal=.9))
    h = tube([(-.32, 0, .004), (-.1, 0, 0), (.13, 0, 0)], [(.0145, .020), (.0135, .0175), (.0145, .020)], 8, 15, caps='rr', up=(0, 0, 1)).mat(TEAM)
    P.append(h.tint('#17151a', lambda V, u: (np.sin((V[:, 0] * 95) + np.sign(V[:, 1]) * 1.5) > .15) * .9, team=0))
    P.append(tube([(-.35, 0, .005), (-.31, 0, .004)], [(.017, .023), (.017, .023)], 8, 2, caps='rf', up=(0, 0, 1)).mat(GOLD))
    # tassel
    P.append(tube([(-.35, 0, .005), (-.40, 0, -.02), (-.43, 0, -.08)], [.004, .010, .014], 5, 5, caps='of').mat(CRIMSON))
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    s = Sculpt(.03)
    body(r, s, 0, limb=.90, torso=.93, waist=.82, bust=.50, hips=1.0, shoulder=1.0, foot=False, m_arm=0, m_leg=1)
    for sd in 'lr':       # tabi socks
        w, q = J['foot_' + sd], J['toe_' + sd]
        s.cone(w + [-.03, 0, -.03], q + [-.01, 0, .025], .042, .040, 'foot_' + sd, 1, .03)
        s.cone(q + [-.02, 0, .022], J['tiptoe_' + sd] + [0, 0, .014], .040, .027, 'toe_' + sd, 1, .03)
    b = s.mesh([WHITE, WHITE], 1900, .0135)
    b.tint('#17151a', lambda V, u: smooth(.36, .40, np.abs(V[:, 1])) * (V[:, 2] > .8))
    b.tint('#d9a582', lambda V, u: smooth(1.375, 1.39, V[:, 2]) * (np.abs(V[:, 1]) < .08))
    m.add(b, tag='body')
    # head under the mask, then the mask itself
    s = Sculpt(.02)
    s.ell(H + [-.004, 0, .135], (.100, .080, .104), 'head', 0)
    s.cone(H + [.02, 0, .07], H + [.06, 0, .035], .052, .030, 'head', 0, .04)
    s.cone(J['neck'] + [0, 0, -.03], H + [-.005, 0, .05], .046, .043, 'neck', 0)
    m.add(s.mesh([SKIN], 420, .013), tag='head')
    s = Sculpt(.018)
    s.ell(H + [.045, 0, .135], (.078, .082, .098), 'head', 0)
    s.path([H + [.09, 0, .118], H + [.140, 0, .088], H + [.190, 0, .072]], [.050, .033, .016], 'head', 0, .035)
    s.both('cone', H + [.098, .024, .172], H + [.075, .070, .192], .014, .008, bone='head', mat=0, k=.02)
    s.both('cone', H + [.10, .040, .098], H + [.05, .070, .085], .022, .012, bone='head', mat=0, k=.02)
    s.both('ell', H + [.118, .040, .140], (.020, .025, .0085), bone='head', mat=0, k=.006, op='-', R=eul(0, 0, 24))
    s.ell(H + [-.02, 0, .13], (.090, .10, .12), 'head', 0, .01, op='-')
    mk = s.mesh([MASK], 1700, .0072, sharp=60)
    mk.tint('#a3161f', lambda V, u: smooth(.010, .004, np.abs(np.abs(V[:, 1]) - .052 - .35 * (V[:, 2] - H[2] - .10) * .3)) * (V[:, 2] < H[2] + .118) * (V[:, 2] > H[2] + .050) * (V[:, 0] > H[0] + .05))
    mk.tint('#a3161f', lambda V, u: smooth(.016, .009, np.abs(V[:, 1])) * (V[:, 2] > H[2] + .175))
    mk.tint('#17151a', lambda V, u: smooth(.176, .186, V[:, 0] - H[0]))
    mk.tint('#a3161f', lambda V, u: smooth(.034, .024, np.linalg.norm((np.abs(V) - np.abs(H + [.115, .044, .141])) * [1, 1, 1.4], axis=1)) * .95)
    m.add(mk, tag='head')
    m.add(ball((.010, .019, .0065), 8, 5).rot(roll=24).move(*(H + [.104, .040, .139])).mat(FOX).tint(None, 1., emis=.6).bone('head'), both=True, tag='head')
    for sg in (1, -1):         # ears: cupped shells with red lining
        p0 = H + A([.015, sg * .052, .205])
        q = hull([(-.032, -.040, 0), (.030, -.042, 0), (.034, .042, 0), (-.030, .044, 0), (-.012, .004, .175), (.0, .004, .180), (-.044, 0, .06)], .008).mat(MASK)
        q.tint('#a3161f', lambda V, u: smooth(.0, .012, V[:, 0]) * smooth(.040, .018, np.abs(V[:, 1]) + .2 * V[:, 2]) * (V[:, 2] < .15)).tint('#17151a', lambda V, u: smooth(.125, .165, V[:, 2]))
        m.add(q.rot(roll=-sg * 20, pitch=-6, yaw=-sg * -12).move(*p0).bone('head'), tag='head')
    # mask cord
    m.add(ring(1., (.05, .06), 16, 4).scale(.100, .090, .12).rot(pitch=-14).move(*(H + [-.004, 0, .150])).mat(CRIMSON).bone('head'), tag='head')
    # hair: top knot into a long white tail, side locks
    s = Sculpt(.02)
    s.ell(H + [-.022, 0, .145], (.100, .088, .100), 'head', 0)
    s.ell(H + [-.095, 0, .190], (.045, .040, .040), 'head', 0)
    s.ell(H + [.100, 0, .10], (.085, .10, .12), 'head', 0, .012, op='-')
    m.add(s.mesh([HAIR], 440, .012), tag='hair')
    m.add(band(H + [-.118, 0, .192], (.032, .032), .028, .008, 9).rot(pitch=-60, at=H + [-.118, 0, .192]).mat(GOLD).bone('head'), tag='hair')
    hc = [c for c in r.chains if c['names'][0] == 'hair0'][0]
    for i, (dy, L, w) in enumerate(((0, 1.08, .050), (.035, .92, .036), (-.035, .95, .036), (.0, .78, .040))):
        c = hc['pts'][0] + (hc['pts'] - hc['pts'][0]) * L
        p = np.vstack([H + [-.10, 0, .195], c + np.linspace(0, 1, 3)[:, None] * [(-.03 if i == 3 else 0), dy * 1.8, 0] + [-.02, dy * .4, 0]])
        m.add(tube(p, [(w * .5, w * .5), (w, w * .62), (w * .85, w * .5), (.003, .003)], 6, 10, up=(1, 0, 0), sect=2.6, caps='op').mat(HAIR).grad('#8f8790', p[1], p[-1], .5).chain(['head'] + hc['names'], lambda V, u: .2 + u[:, 1] * .8), tag='hair')
    for sg in (1, -1):
        m.add(ribbon([H + [.05, sg * .080, .165], H + [.055, sg * .098, .07], H + [.045, sg * .098, -.05]], [.018, .020, .003], side=(1, 0, 0), nu=3, nv=6, thick=.014).mat(HAIR).bone('head'), tag='hair')
    # kimono: white under-layer, crimson over-layer crossed at the front
    m.add(skirt([(1.445, -.030, .066, .070), (1.40, -.015, .078, .090), (1.33, .0, .112, .150), (1.20, .005, .122, .142), (1.06, 0, .100, .128)], 20, 8, gap=0, folds=0, thick=.012).mat(WHITE).skin(r, ['chest', 'spine', 'clav_l', 'clav_r'], 3), tag='kimono')
    for sg, top in ((1, 1), (-1, 0)):
        off = .006 * top
        q = ribbon([(-.055, sg * .060, 1.452), (.040, sg * .078, 1.405), (.118 + off, sg * .040, 1.27), (.118 + off, -sg * .040, 1.10)], [.022, .032, .036, .034], side=(-.3 * sg, 1, .35 * sg), nu=3, nv=8, thick=.014, trim=(.16, 0)).mat(CRIMSON).border('#cf9f45', .16, 0, metal=.6, rough=.4)
        m.add(q.skin(r, ['chest', 'spine'], 3), tag='kimono')
    # sleeveless haori on the back with a painted flame wheel
    hb = sheet([[(.055, .155, 1.415), (-.06, .11, 1.455), (-.095, 0, 1.46), (-.06, -.11, 1.455), (.055, -.155, 1.415)], [(.075, .185, 1.30), (-.10, .145, 1.30), (-.132, 0, 1.30), (-.10, -.145, 1.30), (.075, -.185, 1.30)],
                [(.095, .150, 1.10), (-.085, .125, 1.09), (-.118, 0, 1.09), (-.085, -.125, 1.09), (.095, -.150, 1.10)]], 13, 7, .014, rim='pinch', trim=(.07, 0)).mat(CRIMSON).border('#ece4d6', .07, 0)
    m.add(hb.skin(r, ['chest', 'spine', 'clav_l', 'clav_r'], 3), tag='kimono')
    for i in range(9):      # nine magatama round the shoulder blades
        t = math.radians(i * 40)
        y, z = math.sin(t) * .078, 1.285 + math.cos(t) * .078
        p = on_surface(hb, [(0, y, z)], lift=.004)[0]
        q = tube([(0, 0, .018), (0, .006, .004), (0, .002, -.012), (0, -.012, -.020)], [.010, .010, .007, .002], 5, 6, caps='rp').rot(roll=-i * 40 + 180).move(*p)
        m.add(q.mat(GOLD if i % 3 else FOX).inherit(hb), tag='kimono')
    m.add(ring(.047, .005, 16, 4, axis='x').move(*(on_surface(hb, [(0, 0, 1.285)], lift=.003)[0])).mat(GOLD).inherit(hb), tag='kimono')
    # obi with a big flat knot, side tail in team colour
    m.add(band((0, 0, 1.045), (.110, .138), .125, .014, 20).mat(TEAM).skin(r, ['spine', 'hips'], 3), tag='obi')
    m.add(band((0, 0, 1.045), (.118, .146), .024, .012, 20).mat(GOLD).skin(r, ['spine', 'hips'], 3), tag='obi')
    for sg in (1, -1):
        m.add(ribbon([(-.135, 0, 1.055), (-.175, sg * .060, 1.085), (-.165, sg * .135, 1.075), (-.150, sg * .165, 1.02)], [.022, .046, .052, .040], side=(0, 0, 1), nu=3, nv=6, thick=.022).mat(TEAM).bone('spine'), tag='obi')
    m.add(box(.045, .05, .07, .012).move(-.158, 0, 1.055).mat(GOLD).bone('spine'), tag='obi')
    ob = [c for c in r.chains if c['names'][0] == 'obi0'][0]
    m.add(ribbon([(-.0, .150, 1.03), (.0, .182, .88), (-.01, .20, .70), (-.02, .205, .55)], [.036, .046, .048, .044], side=(1, .1, 0), nu=4, nv=7, thick=.010, folds=(1, .006), trim=(0, .09)).mat(TEAM).border('#cf9f45', 0, .09, team=0, metal=.5).chain(['hips', 'obi0'], lambda V, u: .3 + u[:, 1] * .7), tag='obi')
    # hakama: two pleated legs under a short split skirt
    for sg, sd in ((1, 'l'), (-1, 'r')):
        rows = []
        n = 18
        a = np.arange(n) * TAU / n
        for z, cx, cy, rx, ry, f in ((1.0, 0, .050, .098, .082, 0), (.86, .005, .085, .122, .098, .006), (.66, .010, .112, .150, .125, .014), (.44, .0, .125, .180, .150, .022), (.245, -.012, .132, .198, .165, .028)):
            rr = 1 + f / .15 * np.sin(a * 6 + .5)
            rows.append(np.stack([cx + rx * np.cos(a) * rr, sg * cy + ry * np.sin(a) * rr, np.full(n, z) - (.03 * np.cos(a) if z < .3 else 0)], 1))
        q = sheet(rows, n, 9, .013, closed=True, rim='pinch', trim=(0, .07)).mat(CRIMSON)
        q.tint('#5c0c16', lambda V, u: smooth(.3, -1., np.sin(u[:, 0] * TAU * 6 + .5)) * smooth(.1, .6, u[:, 1]) * .85).border('#ece4d6', 0, .07)
        q.skin(r, ['thigh_' + sd, 'shin_' + sd], 3).mixw('hips', lambda V, u: smooth(.30, .02, u[:, 1]))
        # cloth lags the shin rather than wrapping it
        q.W[:, q.bones.index('shin_' + sd)] *= 1.
        m.add(q, tag='hakama')
    m.add(skirt([(1.0, 0, .114, .142), (.90, -.004, .160, .205), (.77, -.010, .205, .262)], 22, 5, gap=70, folds=8, fold=.007, thick=.011, hem=lambda t: -.07 * smooth(.30, 0, np.minimum(t, 1 - t)), trim=(.05, .13)).mat(WHITE).border('#a3161f', .05, .13).skin(r, ['hips', 'thigh_l', 'thigh_r'], 2.5).mixw('hips', lambda V, u: smooth(.6, 0, u[:, 1])), tag='hakama')
    # zori sandals
    w, q = J['foot_l'], J['toe_l']
    m.add(prism([(-.075, -.012), (.10, -.012), (.195, -.004), (.195, .006), (.10, .004), (-.075, .004)], .085, .006).move(w[0] + .0, w[1] + .006, .012).mat(BLACK).blend('foot_l', 'toe_l', lambda V, u: smooth(q[0] - .03, q[0] + .03, V[:, 0])), both=True, tag='feet')
    m.add(tube([q + [.030, 0, .040], q + [-.01, .030, .048], w + [.02, .042, -.02]], .007, 5, 5).mat(CRIMSON).bone('foot_l'), both=True, tag='feet')
    m.add(tube([q + [.030, 0, .040], q + [-.01, -.030, .048], w + [.02, -.034, -.02]], .007, 5, 5).mat(CRIMSON).bone('foot_l'), both=True, tag='feet')
    # sleeves: wide, falling, cut square
    for sd, sg in (('l', 1), ('r', -1)):
        u, e, h = J['upperarm_' + sd], J['forearm_' + sd], J['hand_' + sd]
        d = norm(h - u)
        rows = []
        n = 14
        a = -np.arange(n) * TAU / n
        R = frame(d, (0, 0, 1))
        for k, rad, drop in ((-.04, .066, .0), (.10, .078, .012), (.24, .090, .040), (.36, .112, .085), (.44, .120, .110)):
            c = u + d * k
            loc = np.stack([0 * a, np.cos(a) * rad * .80, np.sin(a) * rad - drop * (np.sin(a) < 0) * np.abs(np.sin(a)) ** .5 * 1.4], 1)
            rows.append(c + loc @ R.T)
        sl = sheet(rows, n, 8, .012, closed=True, rim='pinch', trim=(0, .12))
        sl.mat(WHITE).border('#a3161f', 0, .12)
        m.add(sl.skin(r, ['upperarm_' + sd, 'forearm_' + sd], 4).mixw('pauld_' + sd, lambda V, uv: smooth(.25, 0, uv[:, 1])), tag='sleeves')
        # sode: laced lamellar shoulder guard
        U = u + [0, sg * .02, .02]
        for i in range(5):
            y0, z0 = .055 + i * .020, .055 - i * .050
            q = limb_plate((U[0], U[1], U[2] + z0 + .030), (U[0], U[1] + sg * .012, U[2] + z0 - .032), y0 + .030, y0 + .040, 116, (0, sg, 0), thick=.010, nu=6, nv=3, bulge=.03)
            q.mat(CRIMSON if i % 2 == 0 else DARKRED).tint('#cf9f45', lambda V, uv: smooth(.75, .95, uv[:, 1]) * .9, metal=.7, rough=.35)
            m.add(q.bone('pauld_' + sd), tag='sode')
        for yy in (-.045, .0, .045):
            m.add(tube([U + [yy, sg * .090, .075], U + [yy * 1.15, sg * .150, -.02], U + [yy * 1.25, sg * .185, -.160]], (.004, .006), 4, 5, up=(1, 0, 0)).mat(TEAM).bone('pauld_' + sd), tag='sode')
        m.add(put_hand(r, sd, .88, 'grip').mat(BLACK), tag='hands')
        d2 = norm(h - e)
        m.add(limb_plate(e + d2 * .06, h, .038, .034, 200, (0, sg, .5), thick=.010, nu=5, nv=4).mat(DARKRED).tint('#cf9f45', lambda V, uv: smooth(.85, .98, uv[:, 1]), metal=.7).bone('forearm_' + sd), tag='hands')
    # tails
    for i, (names, pts, t) in enumerate(r.tails):
        n = 13
        p = resample(pts, n)
        v = np.linspace(0, 1, n)
        rad = .012 + .082 * np.sin(np.pi * np.clip(v * .92 + .04, 0, 1) ** 1.35) ** .9
        rad[-1] = .002
        rad *= 1 - .12 * abs(t)
        o = [(math.cos(a) * (1.0 if k % 2 == 0 else .82), math.sin(a) * (1.0 if k % 2 == 0 else .82)) for k, a in enumerate(np.arange(10) * TAU / 10)]
        q = tube(p, np.stack([rad, rad * .82], 1), n=n, sect=o, up=(1, 0, 0), caps='op', twist=35 * (1 if i % 2 else -1), sharp=80).mat(FUR)
        q.tint('#c43a35', lambda V, u: smooth(.48, .66, u[:, 1]) * .92).tint('#3f9dff', lambda V, u: smooth(.70, .84, u[:, 1]), emis=.17).tint('#a5dcff', lambda V, u: smooth(.90, 1., u[:, 1]) * .8, emis=.32)
        q.tint('#b8a48c', lambda V, u: smooth(.25, 0, u[:, 1]) * .7)
        q.chain(names, lambda V, u: u[:, 1])
        m.add(q, tag='tails')
        T = norm(np.gradient(p, axis=0))
        for j, (k, a) in enumerate(((6, 40), (7, 165), (7, 285), (8, 100), (8, 230), (9, 350))):     # tufts where the fur catches light
            ax = norm(np.cross(T[k], [1, 0, 0]))
            rd = math.cos(math.radians(a)) * ax + math.sin(math.radians(a)) * np.cross(T[k], ax)
            L = rad[k] * 2.1
            f = tube([p[k] + rd * rad[k] * .55, p[k] + rd * rad[k] * 1.02 + T[k] * L * .5, p[k] + rd * rad[k] * 1.25 + T[k] * L * 1.15], [(rad[k] * .42, rad[k] * .22), (rad[k] * .30, rad[k] * .14), (.001, .001)], 4, 4, up=rd, caps='op', sharp=80).mat(FUR)
            v_ = k / 12.
            f.tint('#c43a35', lambda V, u: smooth(.42, .60, v_ + .10 * u[:, 1]) * .92).tint('#3f9dff', lambda V, u: smooth(.62, .82, v_ + .10 * u[:, 1]), emis=.17)
            m.add(f.chain(names, np.full(len(f.V), v_)), tag='tails')
    for q_ in [odachi()]:
        at = held(r, 'r', q_, .88)
        for p in q_:
            m.add(p, tag='odachi')
    second_grip(r, (-.20, 0, 0), fingers=(-.15, -.35, 1), thumb=(1, 0, 0), scale=.88)
    r.add('muzzle', 'hand_r', at((1.30, 0, -.06)))
    return m, clips(r), stance()


def stance():
    # hasso-like guard: hilt at the right shoulder, blade standing up and back
    return pose(None, hips=(0, 0, -.11), hr=(-26, 2, 0), sp=(2, 4, 0), hd=(0, 4, 0), hf=.1, R=(.42, -.10, -.40), Rd=(.62, .20, .72), Ru=(.72, 0, -.65), Rp=(-.6, 1, -.4), Lw=1, L=(.4, 0, -.4), Lp=(-.4, 1, -.5),
                fr=(-.27, .06, 0, 0, 34), fl=(.24, .03, 0, 0, 2), cr=2, cl=2)


def clips(r):
    S = stance()
    r.knee_out = .25
    L = library(r, S, idle_T=2.6, breathe=1., idle=lambda u, s, c: dict(Rd=(.02 * s, .015 * c, 0), hips=(.006 * s, .008 * c, 0)))

    def arms(u, c, s, b):
        # blade trailing low behind the right hip
        return dict(R=(-.12 - .06 * c, .22, -.66 + .04 * b), Rd=(-.92, .25, -.12), Ru=(-.1, .35, -.9), Rp=(-.8, 1, -.1), Lw=0, L=(.10 + .42 * c, .26, -.60 + .16 * max(c, 0)), Lu=(.6 + .4 * c, 0, -.6 + .7 * c), Ld=(.4, -.6, .5), Lp=(-.8, .7, -.3))
    L['run'] = gait(r, S, duty=.26, reach=1.26, lean=27, bounce=.04, sway=.015, twist=11, chest=13, crouch=.14, lift=.32, arms=arms, kick=68, head=-4)
    # 1: right-to-left diagonal. 2: returning left-to-right. 3: overhead to the floor, releasing the wave
    L['basic_a'] = Clip(.46, [(0, 'S'), (.06, dict(hips=(-.03, 0, -.12), sp=(-24, -2, 0), R=(.12, .28, .12), Rd=(-.45, .45, .78), Ru=(.65, .4, .5))),
                              (.14, dict(hips=(.12, .02, -.19), hr=(-4, 8, 0), sp=(22, 18, -4), R=(.72, -.18, -.30), Rd=(.88, -.18, -.12), Ru=(.0, -.75, -.65), fr=(-.20, .08, 0, 26, 24))),
                              (.19, dict(sp=(36, 20, -5), R=(.52, -.48, -.46), Rd=(.25, -.90, -.38), Ru=(-.3, -.35, -.9))), (.28, dict(sp=(30, 16, -4))), (.46, 'S')], lag=.010)
    L['basic_b'] = Clip(.46, [(0, dict(hr=(-6, 4, 0), sp=(26, 14, 0), R=(.45, -.42, -.42), Rd=(.2, -.85, -.35), Ru=(-.1, .3, -.95))), (.06, dict(sp=(38, 10, 0), R=(.32, -.55, -.25), Rd=(-.25, -.95, .05), Ru=(.3, .1, -.95), hips=(-.02, .02, -.15))),
                              (.14, dict(hips=(.12, -.02, -.17), hr=(-24, 6, 0), sp=(-14, 12, 4), R=(.78, .05, -.12), Rd=(.95, .28, .10), Ru=(.25, .95, 0))), (.19, dict(sp=(-32, 8, 5), R=(.45, .55, .02), Rd=(.05, .92, .38), Ru=(-.3, .3, .9))), (.28, dict(sp=(-26, 6, 4))), (.46, 'S')], lag=.010)
    L['basic_c'] = Clip(.56, [(0, 'S'), (.09, dict(hips=(-.03, 0, .0), hr=(-12, -6, 0), sp=(0, -20, 0), hd=(0, -4, 0), R=(.20, -.25, .80), Rd=(-.72, 0, .70), Ru=(.70, 0, .72), Rp=(-.2, 1, .1), cr=14, cl=12)),
                              (.17, dict(hips=(.17, 0, -.30), hr=(-8, 18, 0), sp=(2, 30, 0), hd=(0, 4, 0), R=(.74, -.22, -.30), Rd=(.97, 0, -.22), Ru=(-.22, 0, -.97), fl=(.40, .04, 0, 0, 2), fr=(-.40, .08, 0, 40, 26), cr=0, cl=0)), (.23, dict(hips=(.18, 0, -.33), Rd=(.93, 0, -.38), Ru=(-.38, 0, -.93))), (.36, {}), (.56, 'S')], lag=.010)
    L['cast_1'] = Clip(.5, [(0, 'S'), (.07, dict(hips=(-.06, 0, -.26), hr=(-50, 10, 0), sp=(-20, 12, 0), R=(-.05, .20, -.52), Rd=(-.75, .60, -.05), Ru=(.3, .5, -.8))),
                            (.16, dict(hips=(.22, 0, -.28), hr=(10, 30, 0), sp=(40, 10, 0), hd=(0, -4, 0), R=(.70, -.12, .10), Rd=(.55, -.82, .15), Ru=(.7, .5, .3), fl=(.62, .03, 0, 0, 2), fr=(-.72, .06, .04, 55, 14))), (.24, dict(sp=(60, 8, 0), R=(.30, -.50, .20), Rd=(-.45, -.85, .30), Ru=(.6, -.5, .6))),
                            (.36, dict(hips=(.20, 0, -.26))), (.5, dict(_='S', hips=(0, 0, -.16)))], wind=lambda t: (-14, 0, .5) if .06 < t < .3 else (0, 0, 0))
    # mirror guard: blade flat across the body, off hand braced behind it
    L['cast_2'] = Clip(.7, [(0, 'S'), (.12, dict(hips=(-.03, 0, -.20), hr=(-10, 0, 0), sp=(0, 6, 0), R=(.46, .22, .06), Rd=(.12, -.96, .25), Ru=(1, .1, 0), Lw=0, L=(.60, -.05, .12), Lu=(-.1, .1, 1), Ld=(.1, -.9, 0), hd=(0, 2, 0))), (.18, dict(R=(.54, .20, .06), L=(.68, -.05, .12), hips=(.0, 0, -.22))), (.50, dict(R=(.52, .20, .05), L=(.66, -.05, .11))), (.7, 'S')])
    # foxfire: fingers to the mask, then flung wide; the tails flare
    L['cast_3'] = Clip(.6, [(0, 'S'), (.14, dict(Lw=0, L=(.36, -.32, .16), Lu=(.1, -.2, 1), Ld=(-.9, .3, 0), R=(.10, .32, -.60), Rd=(.3, .5, -.8), Ru=(.8, .2, .5), hd=(0, 10, 0), hips=(0, 0, -.18), sp=(10, 10, 0))), (.27, dict(L=(.70, .62, .20), Lu=(.75, .6, .2), Ld=(-.2, -.2, 1), sp=(-22, -8, 0), hd=(0, -6, 0), hips=(.05, 0, -.10))), (.38, dict(L=(.62, .72, .24))), (.6, 'S')], wind=lambda t: (3, 0, 5) if .14 < t < .34 else (0, 0, 0))
    # ninefold severance: iai coil, a blur of crossing cuts, then a held finish with the blade out behind
    cuts = [(0, 'S'), (.24, dict(hips=(-.06, 0, -.34), hr=(-54, 14, 0), sp=(-22, 16, 0), hd=(0, -4, 0), R=(-.02, .06, -.50), Rd=(-.85, .45, -.10), Ru=(.2, .4, -.85), fl=(.34, .04, 0, 0, 2), fr=(-.36, .08, 0, 38, 26)))]
    t = .33
    for i in range(7):
        sg = 1 if i % 2 == 0 else -1
        zz = (.05, -.35, .30, -.10, -.45, .35, -.05)[i]
        cuts.append((t, dict(hips=(.10 + .02 * i, .03 * sg, -.22), hr=(-20 + 26 * sg, 10, 0), sp=(30 * sg, 12, -5 * sg), R=(.62, -.20 - .30 * sg if sg > 0 else .30, zz * .5), Rd=(.45, -.85 * sg, zz), Ru=(.2, -.3 * sg, -.9 if zz > 0 else .9))))
        t += .085
    cuts += [(1.0, dict(hips=(.20, 0, -.36), hr=(20, 16, 0), sp=(30, 14, 0), hd=(0, 0, 0), R=(.25, .92, -.10), Rd=(-.45, .85, -.15), Ru=(-.6, -.2, -.7), Lw=0, L=(.35, .10, -.35), Lu=(.6, -.6, .3), Ld=(0, .2, 1), fl=(.42, .05, 0, 0, 2), fr=(-.48, .10, 0, 44, 24))), (1.18, {}), (1.35, 'S')]
    L['ult'] = Clip(1.35, cuts, lag=.006, wind=lambda t: (-5, 0, 2) if .3 < t < 1. else (0, 0, 0))
    L['victory'] = Clip(1.9, [(0, 'S'), (.28, dict(Lw=0, hips=(0, 0, -.04), hr=(-12, 0, 0), sp=(0, 0, 0), R=(.35, .75, .10), Rd=(.55, .80, .25), Ru=(-.3, .5, -.8), L=(.25, .10, -.55))), (.50, dict(R=(.30, .60, -.55), Rd=(.55, .55, -.62), Ru=(.7, 0, .7))), (.95, dict(R=(-.10, .30, -.68), Rd=(-.72, .30, -.60), Ru=(-.3, .4, .85), L=(.32, -.25, -.40), Lu=(.3, -.8, .2), Ld=(.2, .2, 1), fr=(-.03, .04, 0, 0, 20), fl=(.05, .04, 0, 0, 14), hips=(0, 0, -.01), sp=(6, -4, 0))), (1.3, dict(L=(.34, -.30, .20), Lu=(-.1, -.3, 1), Ld=(-.8, .5, 0), hd=(-6, 8, 0))), (1.9, {})])
    return L
