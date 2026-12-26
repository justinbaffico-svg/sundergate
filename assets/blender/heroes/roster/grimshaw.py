"""GRIMSHAW, Admiral of the Drowned. Primary shape: a broad coat under a tricorne with a ship's wheel on the back
and an anchor out to one side. Secondary: tattered tails burning into ghostfire. Tertiary: skull, soul lantern in open ribs, barnacles."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

NAVY = Mat('#1d2f47', .82, 0, wear=.35, wearcol='#5d7f94', var=.2, vfreq=8)
NAVY2 = Mat('#142031', .85, 0, wear=.3, wearcol='#41596b', var=.15)
GOLD = Mat('#a5833a', .42, .85, wear=.7, wearcol='#ffe39a', var=.2, cav=.8)
BONE = Mat('#a9b49a', .6, 0, wear=.5, wearcol='#e9f3d4', var=.14, cav=.9)
IRON = Mat('#4a5457', .55, .8, wear=.8, wearcol='#a9bdb8', var=.22, vfreq=10, cav=.7)
RUST = Mat('#7a4a2c', .8, .3, wear=.4, wearcol='#c58a55', var=.25)
WOOD = Mat('#5b402b', .7, 0, wear=.6, wearcol='#b08a5c', var=.2, vfreq=10)
GHOST = Mat('#2dffa0', .4, 0, emis=.26, wear=0, cav=0, var=0)
CORE = Mat('#a8ffd8', .4, 0, emis=.5, wear=0, cav=0, var=0)
BARN = Mat('#6d7564', .8, 0, wear=.6, wearcol='#cdd3b4', var=.3, cav=.9)
LEATHER = Mat('#2b211b', .6, 0, wear=.6, wearcol='#80654d', var=.12)
TEAM = Mat('#31506e', .8, 0, team=.95, wear=.35, var=.14)
KELP = Mat('#2f5a3a', .7, 0, wear=.4, wearcol='#7fb07a', var=.2)


def rig():
    J = dict(hips=(0, 0, 1.12), spine=(-.01, 0, 1.24), chest=(-.01, 0, 1.44), neck=(.05, 0, 1.84), head=(.09, 0, 1.90), top=(.09, 0, 2.2),
             clav=(0, .07, 1.76), upperarm=(-.01, .33, 1.75), forearm=(-.05, .56, 1.38), hand=(.04, .70, 1.04), fingers=(.07, .74, .92),
             thigh=(0, .14, 1.08), shin=(.03, .17, .58), foot=(-.03, .18, .12), toe=(.14, .19, .035), tiptoe=(.25, .195, .025))
    r = Rig(2.3, J)
    r.pauldrons(.45)
    for n, y, x, ph in (('tl', .15, -.16, 0), ('tr', -.15, -.16, 1.7), ('fl', .22, .06, .8), ('fr', -.22, .06, 2.6)):
        r.chain(n, 'hips', [(x, y, 1.10), (x * 1.35 - .02, y * 1.3, .74), (x * 1.7 - .05, y * 1.55, .32)], stiff=.05, damp=.10, wind=.8, radius=.05, sway=3, phase=ph)
    r.chain('kelp', 'head', [(.16, 0, 1.88), (.20, 0, 1.70), (.18, 0, 1.50)], stiff=.10, damp=.10, wind=.4, sway=6, cols=False)
    r.caps = [('thigh_l', 'shin_l', .12), ('thigh_r', 'shin_r', .12), ('shin_l', 'foot_l', .09), ('hips', 'chest', .2)]
    return r


def barnacles(points, normals, sizes, bone=None):
    out = []
    for i, (p, n, s) in enumerate(zip(points, normals, sizes)):
        q = lathe([(.040, -.012), (.032, .010), (.015, .034), (.009, .032), (.006, .022)], 7, sharp=45).scale(s)
        q.rough_up(.003 * s, 40, i)
        q.mat(BARN).tint('#3f5a48', lambda V, u: (np.hypot(V[:, 0], V[:, 1]) < .0075 * s) * .5)
        out.append(q.place(p, _p(n), n))
    q = join(out)
    return q.bone(bone) if bone else q


def _p(n):
    n = norm(n)
    return np.cross(n, [0, 0, 1]) if abs(n[2]) < .9 else np.cross(n, [1, 0, 0])


def anchor():
    """Grip at the origin on the shank; crown and flukes at +X, ring at -X. Arms spread along Z."""
    P = [tube([(-.15, 0, 0), (-.05, 0, 0), (.5, 0, 0), (1.08, 0, 0)], [(.034, .034), (.030, .030), (.040, .040), (.062, .060)], 6, 8, sect=3, caps='fr', sharp=50).mat(IRON)]
    # arms: a heavy crescent with palms
    a = np.radians(np.linspace(-74, 74, 15))
    R = .52
    path = np.stack([1.13 - R + np.cos(a) * R, 0 * a, np.sin(a) * R * 1.02], 1)
    w = np.linspace(-1, 1, 15)
    P.append(tube(path, np.stack([.048 * (1 - .45 * w ** 2), .080 * (1 - .60 * np.abs(w) ** 1.5)], 1), 6, 15, up=(1, 0, 0), sect=3, caps='pp', sharp=50).mat(IRON))
    for sg in (1, -1):
        t = math.radians(70)
        c = A([1.13 - R + math.cos(t) * R, 0, sg * math.sin(t) * R])
        d = norm([-.86, 0, sg * .34])
        o = [(-.18, -.018), (-.09, -.030), (.17, 0), (-.09, .030), (-.18, .018)]
        q = hull([(-.15, .115, -.015), (-.15, -.115, -.015), (-.12, .125, .02), (-.12, -.125, .02), (.19, 0, .012), (.17, 0, -.012), (-.02, .085, -.022), (-.02, -.085, -.022), (0, 0, .045), (-.15, 0, .04)], .010)
        P.append(q.place(c, d, (sg * -.0 - .34, 0, -sg * .86)).mat(IRON).mottle('#7a4a2c', 9, .1, .5, .6, rough=.8))
    P.append(tube([(1.14, 0, 0), (1.27, 0, 0)], [(.07, .05), (.004, .004)], 6, 2, sect=3, caps='op', sharp=40).mat(IRON))
    # stock: wooden cross-beam near the ring, bound in iron
    P.append(tube([(.25, -.34, 0), (.25, 0, 0), (.25, .34, 0)], [(.030, .034), (.046, .050), (.030, .034)], 6, 5, sect=4, caps='ff', sharp=50).mat(WOOD))
    for y in (-.25, -.09, .09, .25):
        P.append(ring(.050 - abs(y) * .045, .010, 8, 4, axis='y').move(.25, y, 0).mat(GOLD))
    P.append(ring(.085, .016, 12, 5, axis='y').move(-.22, 0, 0).mat(IRON))
    # soul fire bleeding out of cracks in the crown
    P.append(tube([(.62, .036, .02), (.74, .046, -.02), (.86, .046, .02), (.99, .055, -.01)], .010, 4, 6, caps='pp').mat(GHOST))
    P.append(tube([(.62, -.036, .02), (.74, -.046, -.02), (.86, -.046, .02), (.99, -.055, -.01)], .010, 4, 6, caps='pp').mat(GHOST))
    rs = np.random.RandomState(2)
    pts = [(1.02, .05, .05), (1.08, .052, .10), (1.12, -.045, -.12), (1.0, -.05, -.05), (.95, .045, -.06), (1.13, .045, .20), (1.10, -.045, .16)]
    P.append(barnacles(pts, [(0, np.sign(p[1]), .15) for p in pts], rs.uniform(.7, 1.3, len(pts))))
    for x in (-.10, .0, .10):
        P.append(ring(.036, .010, 8, 4, axis='x').move(x, 0, 0).mat(LEATHER))
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    # skeleton under the coat: pelvis, spine, neck, legs
    s = Sculpt(.03)
    s.cone((-.03, 0, 1.12), (-.05, 0, 1.45), .10, .075, 'spine', 0)
    s.ell((0, 0, 1.10), (.15, .19, .11), 'hips', 1)
    s.cone((-.02, 0, 1.70), H + [-.03, 0, .02], .075, .055, 'neck', 0)
    for sd, sg in (('l', 1), ('r', -1)):
        t, k, f = J['thigh_' + sd], J['shin_' + sd], J['foot_' + sd]
        s.path([t, t + (k - t) * .4, k], [.115, .115, .080], 'thigh_' + sd, 1)
        if sd == 'l':
            s.path([k, k + (f - k) * .35 + [-.02, 0, 0], f], [.082, .092, .066], 'shin_l', 2)
            s.cone(f + [-.03, 0, -.04], J['toe_l'] + [.0, 0, .035], .070, .064, 'foot_l', 2)
            s.cone(J['toe_l'] + [-.02, 0, .035], J['tiptoe_l'] + [0, 0, .025], .064, .045, 'toe_l', 2)
        else:
            s.cone(k, k + (f - k) * .30, .080, .062, 'shin_r', 1)
    b = s.mesh([BONE, NAVY2, LEATHER], 1500, .017)
    m.add(b, tag='body')
    k, f = J['shin_r'], J['foot_r']      # turned peg leg
    d = norm(f - k)
    L = np.linalg.norm(f - k)
    m.add(lathe([(.070, .10), (.078, .13), (.062, .17), (.050, .20), (.058, .24), (.040, .30), (.034, L + .06), (.044, L + .075), (.040, L + .115), (0, L + .115)], 9).place(k, (1, 0, 0), d).mat(WOOD).tint('#4a5457', lambda V, u: ((V - k) @ d > L + .055) * 1., metal=.7).bone('shin_r'), tag='legs')
    m.add(band(k + d * .15, (.078, .078), .045, .010, 10).mat(GOLD).bone('shin_r'), tag='legs')
    # boot cuff
    k, f = J['shin_l'], J['foot_l']
    m.add(lathe([(.085, .0), (.115, .01), (.132, .13), (.118, .14), (.095, .07)], 12).place(k + (f - k) * .16, (1, 0, 0), (0, 0, 1)).mat(LEATHER).tint('#a5833a', lambda V, u: smooth(.09, .12, V[:, 2] - (k + (f - k) * .16)[2]), metal=.6).bone('shin_l'), tag='legs')
    m.add(box(.03, .10, .07, .008).move(*(J['foot_l'] + [.105, 0, .015])).rot(pitch=-30, at=J['foot_l'] + [.105, 0, .015]).mat(GOLD).bone('foot_l'), tag='legs')
    # ribcage standing open over the soul lantern
    for i, (z, ry, rx) in enumerate(((1.72, .155, .125), (1.64, .185, .155), (1.56, .195, .168), (1.48, .185, .165), (1.40, .160, .150))):
        for sg in (1, -1):
            a = np.radians(np.linspace(168, 26 + i * 3, 7))
            p = np.stack([-.03 + np.cos(a) * rx * -1 * -1, sg * np.sin(a) * ry, z - .055 * (1 + np.cos(a)) / 2], 1)
            m.add(tube(p, [.016, .017, .016, .012], 5, 8, caps='or').mat(BONE).bone('chest'), tag='ribs')
    m.add(tube([(.105, 0, 1.75), (.125, 0, 1.68), (.122, 0, 1.60)], [(.030, .014), (.024, .012), (.010, .008)], 6, 4, up=(1, 0, 0)).mat(BONE).bone('chest'), tag='ribs')
    m.add(lathe([(0, -.135), (.055, -.13), (.060, -.105), (.048, -.10), (0, -.10)], 8).move(.02, 0, 1.55).mat(GOLD).bone('chest'), tag='ribs')
    m.add(lathe([(0, .115), (.050, .10), (.058, .08), (.030, .115), (.012, .14), (0, .15)], 8).move(.02, 0, 1.55).mat(GOLD).bone('chest'), tag='ribs')
    m.add(tube([(.02, 0, 1.45), (.02, 0, 1.49), (.025, .005, 1.56), (.018, 0, 1.64)], [.030, .062, .050, .006], 8, 8, caps='rp').mat(CORE).grad('#2dffa0', (0, 0, 1.52), (0, 0, 1.64), .9, emis=.3).bone('chest'), tag='ribs')
    for i in range(4):
        t = i * TAU / 4 + .78
        m.add(tube([(.02 + math.cos(t) * .054, math.sin(t) * .054, 1.45), (.02 + math.cos(t) * .080, math.sin(t) * .080, 1.55), (.02 + math.cos(t) * .054, math.sin(t) * .054, 1.64)], .007, 4, 4, caps='oo').mat(GOLD).bone('chest'), tag='ribs')
    # skull
    s = Sculpt(.018)
    s.ell(H + [-.005, 0, .165], (.120, .096, .110), 'head', 0)
    s.both('cone', H + [.075, .055, .125], H + [.020, .078, .120], .024, .018, bone='head', mat=0, k=.02)
    s.cone(H + [.075, 0, .100], H + [.095, 0, .070], .052, .040, 'head', 0, .03)
    s.both('cone', H + [.098, .018, .178], H + [.080, .068, .172], .016, .012, bone='head', mat=0, k=.012)
    s.both('ell', H + [.110, .040, .142], (.035, .028, .025), bone='head', mat=0, k=.010, op='-')
    s.ell(H + [.125, 0, .108], (.022, .013, .020), 'head', 0, .008, op='-')
    s.box(H + [.115, 0, .055], (.04, .040, .003), .002, 'head', 0, .006, op='-')
    for i in range(5):
        s.box(H + [.137, (i - 2) * .017, .055], (.018, .0016, .020), .001, 'head', 0, .004, op='-')
    s.both('cone', H + [-.0, .074, .085], H + [.030, .066, .022], .018, .018, bone='head', mat=0, k=.012)
    s.both('cone', H + [.030, .066, .022], H + [.108, .020, -.004], .018, .021, bone='head', mat=0, k=.012)
    sk = s.mesh([BONE], 1500, .0085, sharp=60)
    sk.tint('#3a4a3c', lambda V, u: smooth(.25, .6, noise(V, 22, 4, 2)) * .5)
    m.add(sk, tag='skull')
    m.add(ball(.020, 7, 5).move(*(H + [.082, .040, .142])).mat(CORE).bone('head'), both=True, tag='skull')
    # ghost-kelp beard
    kc = [c for c in r.chains if c['names'][0] == 'kelp0'][0]['names']
    for i, (y, L_) in enumerate(((0, .33), (.034, .26), (-.036, .29), (.064, .20), (-.066, .18))):
        x = .100 - abs(y) * .9
        q = ribbon([H + [x, y, .015], H + [x + .045, y * 1.25, .015 - L_ * .45], H + [x + .02, y * 1.5, .015 - L_]], [.020, .026, .003], nu=3, nv=8, thick=.012, wave=.03, waves=1.5, seed=i, tatter=.3).mat(KELP)
        q.tint('#2dffa0', lambda V, u: smooth(.35, 1., u[:, 1]), emis=.20)
        m.add(q.chain(kc, lambda V, u: u[:, 1]).mixw('head', lambda V, u: smooth(.25, 0, u[:, 1])), tag='skull')
    # tricorne
    n = 30
    a = np.arange(n) * TAU / n
    tri = np.cos(3 * a)                    # corners at the front and rear quarters
    c = H + [-.015, 0, .222]
    rows = []
    for g in (0, .45, 1.):
        R = .115 + g * (.105 + .085 * tri)
        z = g * (.115 - .105 * tri) + .012 * g
        rows.append(np.stack([c[0] + R * np.cos(a) * 1.08, R * np.sin(a) * 1.12, c[2] + z], 1))
    hat = sheet(rows, n, 6, .016, closed=True, sharp=60, rim='pinch').mat(NAVY2)
    m.add(hat.bone('head'), tag='hat')
    e = np.array(rows[-1])
    m.add(tube(np.vstack([e, e[:2]]), .011, 5, caps='oo').mat(GOLD).bone('head'), tag='hat')
    m.add(lathe([(.120, -.015), (.122, .03), (.112, .09), (.070, .122), (0, .130)], 14).scale(1.08, 1, 1).move(*c).mat(NAVY2).bone('head'), tag='hat')
    m.add(band(c + [0, 0, .012], (.131, .122), .032, .007, 16).mat(TEAM).bone('head'), tag='hat')
    m.add(lathe([(.034, 0), (.036, .008), (.020, .014), (0, .014)], 9, axis='x').rot(yaw=62).move(*(c + [.105, .155, .115])).mat(GOLD).bone('head'), tag='hat')
    pl = [c + [.06, .155, .10], c + [-.06, .175, .21], c + [-.20, .165, .24], c + [-.32, .13, .17]]
    m.add(ribbon(pl, [.022, .048, .046, .004], side=(.1, .3, 1), nu=4, nv=8, thick=.010, tatter=.45, seed=3).mat(KELP).tint('#2dffa0', lambda V, u: smooth(.2, 1., u[:, 1]), emis=.20).bone('head'), tag='hat')
    m.add(barnacles([c + [-.10, -.10, .055], c + [-.125, -.06, .045], c + [-.105, -.075, .085], c + [-.13, -.02, .06]], [(-.7, -.6, .3), (-.9, -.4, .2), (-.6, -.5, .5), (-1, -.1, .2)], [1., .75, .65, .6], 'head'), tag='hat')
    # coat body: open front, sculpted shoulders
    s = Sculpt(.05)
    s.ell((-.075, 0, 1.58), (.175, .275, .235), 'chest', 0)
    s.ell((-.085, 0, 1.36), (.145, .225, .18), 'spine', 0)
    s.ell((-.10, 0, 1.72), (.15, .235, .11), 'chest', 0)
    s.both('cone', (-.03, .16, 1.73), J['upperarm_l'], .115, .105, bone='clav_l', mat=0)
    for sd in 'lr':
        u, e_, h = J['upperarm_' + sd], J['forearm_' + sd], J['hand_' + sd]
        s.path([u, u + (e_ - u) * .5, e_], [.115, .098, .080], 'upperarm_' + sd, 0)
        s.path([e_, e_ + (h - e_) * .4, e_ + (h - e_) * .62], [.080, .085, .080], 'forearm_' + sd, 0)
    s.ell((.13, 0, 1.55), (.17, .125, .30), 'chest', 0, .03, op='-')
    ct = s.mesh([NAVY], 2300, .0175)
    ct.tint('#0b1a17', lambda V, u: smooth(1.12, .98, np.linalg.norm((V - [.13, 0, 1.55]) / [.17, .125, .30], axis=1)) * .9)
    ct.tint('#1f6b52', lambda V, u: smooth(1.12, .98, np.linalg.norm((V - [.10, 0, 1.52]) / [.17, .13, .22], axis=1)) * .5, emis=.03)
    m.add(ct, tag='coat')
    for sg in (1, -1):           # gold-frogged lapels
        q = ribbon([(.02, sg * .100, 1.86), (.095, sg * .165, 1.72), (.115, sg * .165, 1.52), (.095, sg * .125, 1.28)], [.030, .052, .046, .026], side=(-.55 * sg, 1, 0), nu=4, nv=8, thick=.016, trim=(.14, 0)).mat(NAVY2).border('#a5833a', .14, 0, metal=.6, rough=.45)
        m.add(q.skin(r, ['chest', 'spine']), tag='coat')
        for i in range(4):
            m.add(ball((.012, .019, .019), 6, 4).move(*(A([.128 - .012 * abs(i - 1), sg * (.168 - .010 * max(0, i - 1)), 1.70 - i * .115]))).mat(GOLD).skin(r, ['chest', 'spine']), tag='coat')
    m.add(skirt([(1.945, -.06, .120, .135), (1.87, -.045, .115, .125), (1.79, -.03, .150, .175)], 18, 5, gap=100, folds=0, thick=.018, trim=(0, (.16, 0))).mat(NAVY).border('#a5833a', 0, (.16, 0), metal=.6, rough=.45).bone('chest'), tag='coat')
    # tails: long, torn, hems dissolving into ghostfire
    ch = [n_ for c_ in r.chains if c_['names'][0][:2] in ('tl', 'tr', 'fl', 'fr') for n_ in c_['names']]
    rs = np.random.RandomState(8)
    rag = np.interp(np.linspace(0, 1, 34), np.linspace(0, 1, 15), rs.uniform(-.20, .08, 15))
    tl = skirt([(1.27, -.06, .165, .215), (1.12, -.05, .195, .245), (.85, -.09, .245, .295), (.55, -.13, .29, .345), (.26, -.17, .33, .39)], 34, 11, gap=78, folds=7, fold=.030, thick=.016, phase=.4, power=1.1,
               hem=lambda a: np.interp(a, np.linspace(0, 1, 34), rag), trim=(.03, 0), drop=lambda u, v: v > (.70 + .17 * ((int(u * 33) * 7) % 3) / 2) and int(u * 33) % 4 == 2).mat(NAVY)
    tl.border('#a5833a', .03, 0, metal=.6, rough=.45)
    tl.tint('#0c1522', lambda V, u: smooth(.2, -1., np.sin(7 * TAU * u[:, 0] + .4)) * smooth(.05, .5, u[:, 1]) * .7)
    tl.tint('#14614a', lambda V, u: smooth(.55, .9, u[:, 1]) * .9).tint('#2dffa0', lambda V, u: smooth(.80, 1., u[:, 1]), emis=.20)
    tl.skin(r, ch + ['hips'], 3).mixw('hips', lambda V, u: smooth(.15, 0, u[:, 1]))
    m.add(tl, tag='tails')
    # sash and belt
    m.add(band((-.045, 0, 1.235), (.170, .215), .085, .018, 20).mat(TEAM).bone('spine'), tag='belt')
    m.add(band((-.045, 0, 1.17), (.180, .225), .045, .018, 20).mat(LEATHER).bone('hips'), tag='belt')
    m.add(prism([(-.06, -.05), (.06, -.05), (.06, .05), (-.06, .05)], .03, .010).rot(yaw=90).move(.155, 0, 1.17).mat(GOLD).bone('hips'), tag='belt')
    m.add(ribbon([(-.02, .235, 1.24), (.0, .275, 1.05), (-.01, .30, .82), (-.03, .31, .62)], [.045, .060, .058, .040], side=(1, .1, 0), nu=4, nv=8, thick=.012, tatter=.3, wave=.015, seed=4).mat(TEAM).chain(['fl0', 'fl1'], lambda V, u: u[:, 1] * .8).mixw('hips', lambda V, u: smooth(.3, 0, u[:, 1])), tag='belt')
    # chain bandolier
    p = resample([(-.14, -.20, 1.80), (.05, -.20, 1.79), (.150, -.10, 1.50), (.150, .08, 1.33), (.03, .20, 1.24), (-.16, .18, 1.28), (-.27, .02, 1.50), (-.21, -.14, 1.72)], 40)
    m.add(links(p, .036, .0125, 22).mat(IRON).mottle('#7a4a2c', 9, .1, .5, .6).skin(r, ['chest', 'spine']), tag='chain')
    # ship's wheel on the back
    W = [ring(.315, (.026, .024), 24, 4, axis='x', sect=5).mat(WOOD), ring(.315, (.031, .010), 24, 4, axis='x', sect=6).mat(GOLD), lathe([(0, -.05), (.060, -.05), (.080, -.03), (.080, .03), (0, .03)], 10, axis='x').mat(WOOD), lathe([(.046, -.065), (.048, -.045), (.040, -.045)], 10, axis='x').mat(GOLD)]
    W.append(ball((.022, .036, .036), 8, 5).move(-.055, 0, 0).mat(GHOST))
    for i in range(8):
        if i == 6:
            continue                     # one spoke lost at sea
        t = i * 45.
        sp = tube([(0, 0, .06), (0, 0, .15), (0, 0, .22), (0, 0, .30), (0, 0, .36), (0, 0, .42), (0, 0, .475)], [.017, .024, .015, .020, .015, .026, .014], 6, 7, caps='or').mat(WOOD)
        W.append(sp.rot(roll=t))
    W.append(barnacles([(-.03, .22, .23), (-.035, .26, .18), (-.03, .18, .27), (-.03, -.05, -.32), (-.03, .0, -.33)], [(-1, .1, .1)] * 5, [1., .8, .7, .9, .7]))
    for q in W:
        m.add(q.rot(roll=12, pitch=-9).move(-.335, 0, 1.56).bone('chest'), tag='wheel')
    for sg in (1, -1):
        m.add(tube([(-.20, sg * .10, 1.72), (-.33, sg * .17, 1.70)], .020, 5, 2).mat(IRON).bone('chest'), tag='wheel')
    # banner knotted to the wheel
    m.add(ribbon([(-.375, 0, 1.24), (-.40, .0, 1.12), (-.43, 0, .92), (-.47, 0, .66)], [.105, .120, .115, .085], nu=6, nv=8, thick=.012, tatter=.18, folds=(2, .010), seed=6, trim=(.09, 0)).mat(TEAM).border('#a5833a', .09, 0, team=0, metal=.5).skin(r, ['tl0', 'tr0', 'tl1', 'tr1', 'hips'], 3).mixw('chest', lambda V, u: smooth(.35, 0, u[:, 1])), tag='wheel')
    # epaulettes, barnacled left shoulder
    for sd, sg in (('l', 1), ('r', -1)):
        U = J['upperarm_' + sd]
        T = lambda q: q.rot(roll=-sg * 20).move(*(U + [-.01, sg * .015, .085])).bone('pauld_' + sd)
        m.add(T(lathe([(.150, -.018), (.156, 0), (.120, .030), (.055, .046), (0, .050)], 14).scale(1, 1.05, 1).mat(GOLD)), tag='epaulettes')
        for i in range(11):
            t = math.radians(-100 + i * 20) if sg > 0 else math.radians(80 + i * 20)
            x, y = math.cos(t) * .145, math.sin(t) * .152
            m.add(T(tube([(x, y, -.005), (x * 1.10, y * 1.10, -.05), (x * 1.08, y * 1.08, -.115)], [.014, .016, .012], 5, 4, caps='or').mat(GOLD).grad('#5a4a26', (0, 0, -.02), (0, 0, -.12), .5)), tag='epaulettes')
    U = J['upperarm_l']
    pts = [(.05, .03, .135), (-.03, .07, .13), (.0, -.03, .14), (-.08, .01, .125), (.02, .10, .10), (.085, .055, .10), (-.06, -.06, .125)]
    m.add(barnacles([U + p_ for p_ in pts], [norm([p_[0], p_[1], .12]) for p_ in pts], [1.5, 1.1, 1.2, .9, .9, .8, .8], 'pauld_l'), tag='epaulettes')
    # cuffs and skeletal hands
    for sd in 'lr':
        e_, h = J['forearm_' + sd], J['hand_' + sd]
        d = norm(h - e_)
        L = np.linalg.norm(h - e_)
        m.add(lathe([(.078, L * .45), (.108, L * .50), (.122, L * .80), (.110, L * .82), (.082, L * .66)], 12).place(e_, (1, 0, 0), d).mat(NAVY2).tint('#a5833a', lambda V, u: ((V - e_) @ d > L * .74) * 1., metal=.6, rough=.45).bone('forearm_' + sd), tag='arms')
        m.add(tube([e_ + d * L * .55 + [.018, 0, 0], h + [.012, 0, 0]], [.022, .026], 6, 3).mat(BONE).bone('forearm_' + sd), tag='arms')
        m.add(tube([e_ + d * L * .55 - [.018, 0, 0], h - [.012, 0, 0]], [.018, .022], 6, 3).mat(BONE).bone('forearm_' + sd), tag='arms')
        m.add(put_hand(r, sd, 1.42, 'grip' if sd == 'r' else 'claw', fat=.88, claw=.03).mat(BONE), tag='arms')
    P = anchor()
    at = held(r, 'r', P, 1.42)
    for q in P:
        m.add(q, tag='anchor')
    rg = at((-.29, 0, 0))
    ax = norm(at((-1, 0, 0)) - at((0, 0, 0)))
    r.chain('achain', 'hand_r', [rg, rg + ax * .24, rg + ax * .48, rg + ax * .72], stiff=.0, damp=.04, wind=.2, radius=.03, cols=False)
    ac = r.chains[-1]
    m.add(links(ac['pts'], .034, .0125, 9).mat(IRON).mottle('#7a4a2c', 9, .1, .5, .6).chain(ac['names'], lambda V, u: ((V - rg) @ ax) / .72), tag='anchor')
    r.add('muzzle', 'hand_r', at((1.15, 0, 0)))
    r.noclamp = ('hand_r',)
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(0, 0, -.05), hr=(-10, 0, 0), sp=(4, 4, 0), hd=(0, 0, 0), hf=.15, R=(.30, .42, -.62), Rd=(.42, .55, -.72), Ru=(.5, .35, .75), Rp=(-.8, 1, -.1),
                L=(.34, .28, -.52), Ld=(.3, -.8, .5), Lu=(.85, -.1, .1), Lp=(-.7, 1, -.2), fr=(-.16, .06, 0, 0, 22), fl=(.16, .04, 0, 0, 10), cr=2, cl=2)


def clips(r):
    S = stance()
    r.knee_out = .25
    L = library(r, S, idle_T=3.0, breathe=1.2, idle=lambda u, s, c: dict(L=(.02 * s, 0, .04 * c), hips=(0, .02 * c, 0), Rd=(.02 * c, 0, .02 * s)))
    carry = dict(Rd=(-.72, .12, .68), Ru=(-.55, -.1, -.8), Rp=(-.4, .8, -.8))

    def arms(u, c, s, b):
        # anchor hauled over the shoulder, off hand pumping
        return dict(R=(.42 - .05 * c, .02, -.06 + .05 * b), **carry, L=(.16 + .48 * c, .28, -.60 + .15 * max(c, 0)), Lu=(.6 + .3 * c, 0, -.5 + .7 * c), Ld=(.3, -.8, .4), Lp=(-.8, .8, -.2))
    L['run'] = gait(r, S, duty=.28, reach=1.16, lean=16, bounce=.05, sway=.06, twist=11, chest=11, crouch=.12, lift=.27, arms=arms, roll=6, kick=48, head=2)
    # heavy level sweeps: hips throw, the iron follows late
    L['basic_a'] = Clip(.6, [(0, 'S'), (.09, dict(hips=(-.06, -.03, -.10), hr=(-34, 0, 0), sp=(-38, 4, 4), R=(-.10, .75, -.05), Rd=(-.75, .75, .05), Ru=(.1, .1, 1), L=(.55, .1, -.3))),
                             (.18, dict(hips=(.10, .02, -.18), hr=(14, 6, 0), sp=(26, 12, -4), R=(.80, .05, -.24), Rd=(.95, .10, -.12), Ru=(0, 0, 1), L=(-.15, .65, -.35), fr=(.10, .08, 0, 0, 10))),
                             (.25, dict(hr=(20, 6, 0), sp=(46, 12, -6), R=(.60, -.40, -.22), Rd=(.35, -.95, -.10))), (.36, dict(sp=(38, 10, -4), R=(.50, -.30, -.35), Rd=(.30, -.8, -.5))), (.6, 'S')], lag=.018)
    L['basic_b'] = Clip(.6, [(0, dict(hr=(10, 2, 0), sp=(32, 8, 0), R=(.45, -.3, -.3), Rd=(.2, -.9, -.2), Ru=(0, 0, 1))), (.09, dict(hr=(18, 0, 0), sp=(48, 6, -4), hips=(-.05, .03, -.12), R=(.38, -.55, -.05), Rd=(-.35, -.95, .15))),
                             (.18, dict(hips=(.10, -.03, -.18), hr=(-14, 6, 0), sp=(-20, 12, 4), R=(.85, .20, -.18), Rd=(.95, .25, -.05), L=(-.2, .7, -.3))), (.25, dict(sp=(-46, 10, 6), R=(.50, .82, -.12), Rd=(.1, 1, -.05))), (.36, dict(sp=(-34, 8, 4), R=(.4, .7, -.35), Rd=(.2, .8, -.4))), (.6, 'S')], lag=.018)
    L['basic_c'] = Clip(.6, [(0, 'S'), (.11, dict(hips=(-.06, 0, .02), hr=(-8, -8, 0), sp=(-14, -22, 0), hd=(0, -8, 0), R=(-.05, .25, .82), Rd=(-.75, 0, .65), Ru=(-.65, 0, -.75), Rp=(-.2, 1, .2), L=(.25, .15, .62), Lu=(-.3, -.3, .9), cr=18, cl=10)),
                             (.20, dict(hips=(.14, 0, -.32), hr=(4, 24, 0), sp=(6, 34, 0), hd=(0, 8, 0), R=(.78, .05, -.28), Rd=(.85, -.05, -.55), Ru=(.5, 0, .85), L=(.1, .6, -.6), fr=(.18, .08, 0, 0, 12), fl=(-.16, .08, 0, 24, 20), cr=0, cl=0)), (.27, dict(hips=(.14, 0, -.35))), (.40, {}), (.6, 'S')], lag=.016)
    # keelhaul: hurls the anchor out, then hauls the chain in with the whole back
    L['cast_1'] = Clip(.8, [(0, 'S'), (.12, dict(hips=(-.08, 0, -.12), hr=(-30, 0, 0), sp=(-34, -4, 0), R=(-.45, .55, .10), Rd=(-.6, .5, .6), Ru=(.5, 0, .8))), (.22, dict(hips=(.14, 0, -.16), hr=(12, 10, 0), sp=(28, 14, 0), R=(.98, -.02, .02), Rd=(1, 0, .02), Ru=(0, 0, 1), L=(.45, .2, -.3), fr=(.20, .06, 0, 0, 10))),
                            (.36, dict(R=(.97, 0, 0), L=(.80, -.30, -.05))), (.54, dict(hips=(-.14, 0, -.22), hr=(-24, -10, 0), sp=(-30, -14, 0), R=(-.05, .50, -.30), Rd=(.9, .1, .1), L=(.30, .05, -.25), fl=(.30, .06, 0, -12, 8))), (.8, 'S')], lag=.016)
    # broadside: the off hand orders the volley
    L['cast_2'] = Clip(.7, [(0, 'S'), (.16, dict(sp=(26, -8, 0), L=(-.05, .35, .88), Lu=(0, .2, 1), Ld=(-.2, -1, 0), Lp=(-.2, 1, 0), hips=(-.04, 0, -.02), hd=(0, -8, 0), cl=16)), (.28, dict(hips=(.09, 0, -.16), sp=(-28, 12, 0), hr=(-16, 6, 0), L=(.98, .02, .05), Lu=(1, 0, 0), Ld=(0, -1, .1), hd=(0, 4, 0), cl=2)), (.36, dict(sp=(-20, -2, 0), hips=(.03, 0, -.14), L=(.92, .06, .12))), (.7, 'S')])
    # dead man's rum: a long pull from the off hand
    L['cast_3'] = Clip(.8,
                       [(0, 'S'), (.16, dict(L=(.42, -.25, -.10), Lu=(.0, -.6, .8), Ld=(-.6, .3, .5), sp=(-6, 8, 0), hd=(0, 6, 0))), (.32, dict(L=(.36, -.30, .32), Lu=(-.45, -.65, .6), Ld=(-.55, .0, .8), sp=(-6, -20, 0), hd=(4, -30, 0), hips=(-.05, 0, -.02))), (.52, dict(sp=(-6, -23, 0), hd=(4, -33, 0))), (.64, dict(L=(.35, .60, -.20), Lu=(.5, .8, -.2), sp=(6, 10, 0), hd=(0, 6, 0))), (.8, 'S')])
    # the last voyage: anchor raised, then brought down as the helm swings
    L['ult'] = Clip(1.4, [(0, 'S'), (.22, dict(hips=(-.04, 0, -.24), sp=(-22, 18, 0), R=(-.2, .5, -.5), Rd=(-.4, .5, -.7), L=(.4, 0, -.5))), (.50, dict(hips=(0, 0, .02), hr=(-6, 0, 0), sp=(-6, -22, 0), hd=(0, -24, 0), R=(.10, .25, .92), Rd=(.05, .05, 1), Ru=(-1, 0, 0), Rp=(-.2, 1, 0), L=(.0, .80, .40), Lu=(-.1, .8, .5), Ld=(-.3, -.5, .8), cr=20, cl=14)),
                          (.74, dict(R=(.10, .25, .96), sp=(-8, -25, 0))), (.88, dict(hips=(.14, 0, -.20), hr=(0, 12, 0), sp=(4, 22, 0), hd=(0, 0, 0), R=(.92, .04, .02), Rd=(1, 0, .02), Ru=(0, 0, 1), L=(-.35, .75, -.10), Lu=(-.5, .8, 0), cr=4, cl=0, fr=(.26, .08, 0, 0, 10), fl=(-.22, .08, 0, 24, 20))), (1.02, dict(hips=(.15, 0, -.22), R=(.94, .06, -.02))), (1.4, 'S')], wind=lambda t: (0, 0, 7) if .3 < t < .8 else (-3, 0, 0))
    L['victory'] = Clip(1.9, [(0, 'S'), (.3, dict(hips=(0, 0, -.12), sp=(0, 16, 0), R=(.3, .4, -.4), Rd=(.2, .1, -1), Ru=(1, 0, .1))), (.55, dict(hips=(0, 0, .0), sp=(-4, -10, 0), hd=(6, -12, 0), hr=(-6, 0, 0), R=(.42, .30, -.30), Rd=(.12, .10, -1), Ru=(1, 0, .1), L=(-.05, .62, -.52), Lu=(-.3, -.7, -.4), Ld=(.8, -.3, 0), Lp=(-.2, 1, .1))), (1.0, dict(sp=(-4, -16, 0), hd=(6, -26, 0))), (1.2, dict(sp=(-4, -13, 0))), (1.4, dict(sp=(-4, -17, 0))), (1.9, {})])
    return L
