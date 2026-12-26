"""SERAPH NULL, the Fallen Constant. Primary shape: a tapering exclamation mark framed by six detached blades.
Secondary: broken halo, split black trailing cloth. Tertiary: porcelain mask with the left half cracked open, a captive black hole."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

PORC = Mat('#ece4da', .22, 0, wear=.1, var=.02, cav=.55)
GOLD = Mat('#d7a545', .24, .95, wear=.5, wearcol='#fff3c0', var=.05, cav=.7)
BLACK = Mat('#121015', .35, .3, wear=.5, wearcol='#5a5264', var=.05)
CLOTH = Mat('#17131c', .75, 0, wear=.3, wearcol='#4d4258', var=.08)
MAG = Mat('#ff2fb8', .4, 0, emis=.26, wear=0, cav=0, var=0)
HOT = Mat('#ff6ad2', .4, 0, emis=.36, wear=0, cav=0, var=0)
VOID = Mat('#000000', 1., 0, wear=0, cav=0, var=0)
TEAM = Mat('#8f7a96', .4, .2, team=.95, wear=.3)

WING = [((.0, .34, 1.72), 34, .92, .150), ((-.02, .42, 1.42), 78, .80, .135), ((-.02, .34, 1.14), 122, .66, .115)]   # root, angle from up, length, width


def rig():
    J = dict(hips=(0, 0, 1.07), spine=(.0, 0, 1.17), chest=(-.005, 0, 1.34), neck=(-.005, 0, 1.615), head=(.005, 0, 1.69), top=(.0, 0, 1.97),
             clav=(0, .04, 1.56), upperarm=(-.005, .185, 1.555), forearm=(-.025, .355, 1.30), hand=(.02, .50, 1.07), fingers=(.035, .54, .98),
             thigh=(0, .085, 1.04), shin=(.025, .090, .58), foot=(-.02, .075, .17), toe=(.01, .070, .055), tiptoe=(.02, .068, .0))
    r = Rig(2.0, J)
    r.pauldrons(.4)
    r.follow = 'lr'
    r.wing = {}
    for sd, sg in (('l', 1), ('r', -1)):
        for i, (o, ang, L, w) in enumerate(WING):
            t = math.radians(ang)
            d = A([-.18, sg * math.sin(t), math.cos(t)])
            p = A(o) * [1, sg, 1] + [-.20 - .03 * i, 0, 0]
            n = 'wing%d_%s' % (i, sd)
            r.add(n, 'chest', p, p + d * L)
            r.wing[n] = (norm(d), sg, i)
    r.add('halo', 'head', (-.10, 0, 1.90))
    r.add('shard', 'halo', (-.10, .17, 2.12))
    r.add('hole', 'chest', (.03, 0, 1.40))
    for n, y, x, ph in (('cl', .10, -.10, 0), ('cr', -.10, -.10, 1.4)):
        r.chain(n, 'hips', [(x, y, 1.04), (x * 1.5, y * 1.2, .74), (x * 2.1, y * 1.45, .42), (x * 2.6, y * 1.6, .10)], stiff=.035, damp=.09, grav=.55, wind=.7, radius=.02, sway=7, phase=ph)
    r.chain('front', 'hips', [(.10, 0, 1.02), (.13, 0, .74), (.13, 0, .44)], stiff=.05, damp=.09, grav=.6, wind=.7, radius=.02, sway=5, phase=.7)
    r.caps = [('thigh_l', 'shin_l', .075), ('thigh_r', 'shin_r', .075), ('shin_l', 'foot_l', .05), ('shin_r', 'foot_r', .05)]
    return r


def wingblade(L, w, i):
    """Local: X along the blade, Z across it, Y thickness. Kite of porcelain with gold spine, black core slot and glowing root."""
    P = []
    out = [(0, 0), (L * .16, w * .62), (L * .40, w * .50), (L, 0), (L * .62, -w * .30), (L * .20, -w * .52)]
    P.append(prism(out, .020, .006, dome=.012, sharp=60).mat(PORC).tint('#cfc2ba', lambda V, u: smooth(.5, 1., V[:, 0] / L) * .5))
    P.append(tube([(L * .03, 0, 0), (L * .35, 0, w * .02), (L * .985, 0, 0)], [(.022, .010), (.024, .012), (.004, .004)], 4, 6, up=(0, 0, 1), caps='pp').mat(GOLD))
    P.append(prism([(L * .17, w * .14), (L * .23, w * .40), (L * .40, w * .34), (L * .62, w * .10)], .052, .004).mat(TEAM))
    P.append(prism([(L * .20, -w * .12), (L * .24, -w * .36), (L * .46, -w * .26), (L * .56, -w * .10)], .050, .004).mat(BLACK))
    P.append(tube([(L * .23, 0, -w * .20), (L * .50, 0, -w * .14)], [(.029, .008), (.027, .003)], 4, 2, caps='pp').mat(MAG))
    P.append(hull([(-.075, 0, 0), (.02, .024, .035), (.02, -.024, .035), (.02, .024, -.035), (.02, -.024, -.035), (.05, 0, 0)], .005).mat(GOLD))
    P.append(ball(.018, 7, 5).move(-.105, 0, 0).mat(HOT))
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    s = Sculpt(.024)
    body(r, s, 0, limb=.80, torso=.86, waist=.62, bust=.34, hips=.96, shoulder=1.04, foot=False)
    for sd in 'lr':       # legs run out into needles
        k, f, t = J['shin_' + sd], J['foot_' + sd], J['tiptoe_' + sd]
        s.cone(f + [0, 0, .02], t + [0, 0, .012], .038, .006, 'foot_' + sd, 0, .03)
    cav = A([.055, 0, 1.40])
    s.ell(cav + [.02, 0, 0], (.115, .078, .098), 'chest', 0, .012, op='-')
    b = s.mesh([PORC], 2700, .0125, sharp=60)
    d = np.linalg.norm((b.V - cav - [.02, 0, 0]) / [.115, .078, .098], axis=1)
    b.tint('#0c0610', (d < 1.10) * (b.V[:, 0] < .10) * 1., rough=.6).tint('#ff2fb8', smooth(.92, 1.06, d) * (d < 1.10) * .7, emis=.10)
    # painted joints and gold seams that follow the anatomy
    seam = lambda c, w: smooth(w, w * .5, np.abs(c))
    b.tint('#121015', lambda V, u: np.maximum.reduce([seam(np.linalg.norm(V - J[k + sd], axis=1), .040) * .95 for k in ('forearm_', 'shin_') for sd in 'lr']), rough=.35)
    b.tint('#121015', lambda V, u: smooth(1.215, 1.20, V[:, 2]) * smooth(1.095, 1.11, V[:, 2]) * (np.abs(V[:, 1]) < .12))
    b.tint('#d7a545', lambda V, u: smooth(.30, .08, V[:, 2]), metal=.95, rough=.25)
    m.add(b, tag='body')
    # waist: exposed vertebral column, gold ribs
    for i in range(5):
        z = 1.110 + i * .026
        m.add(ring(1., (.10, .0085), 16, 4).scale(.056 + .004 * abs(i - 2), .074 + .006 * abs(i - 2), 1).move(0, 0, z).mat(GOLD if i % 2 == 0 else BLACK).bone('spine'), tag='waist')
    # cavity rim and black hole
    a = np.radians(np.arange(25) * 15.)
    rim = [cav + [.047 - .020 * abs(math.sin(t)) ** 2, math.sin(t) * .080, math.cos(t) * .100] for t in a]
    m.add(tube(rim, .0085, 5, caps='oo').mat(GOLD).bone('chest'), tag='hole')
    for t in (35, 90, 145, 215, 270, 325):
        q = cav + [.040, math.sin(math.radians(t)) * .080, math.cos(math.radians(t)) * .100]
        dv = norm(q - cav - [.05, 0, 0])
        m.add(tube([q - dv * .004, q + dv * .040 + [-.004, 0, 0]], [.011, .001], 4, 2, caps='op').mat(GOLD).bone('chest'), tag='hole')
    hc = r.pos[r.idx('hole')] + [.022, 0, 0]
    m.add(ball(.037, 12, 8).move(*hc).mat(VOID).bone('hole'), tag='hole')
    q = ring(.058, (.018, .0022), 22, 4).mat(MAG).tint('#ff9be4', lambda V, u: smooth(.060, .044, np.hypot(V[:, 0], V[:, 1])), emis=.5)
    m.add(q.rot(pitch=22, roll=18).move(*hc).bone('hole'), tag='hole')
    m.add(ring(.0405, .0032, 18, 4, axis='x').move(*(hc + [.006, 0, 0])).mat(HOT).bone('hole'), tag='hole')
    # head: smooth porcelain, serene right half, shattered left
    s = Sculpt(.018)
    s.ell(H + [-.006, 0, .160], (.106, .083, .115), 'head', 0)
    s.cone(H + [.022, 0, .085], H + [.066, 0, .034], .053, .022, 'head', 0, .04)
    s.both('cone', H + [.050, .040, .110], H + [.036, .050, .090], .024, .020, bone='head', mat=0, k=.03)
    s.cone(H + [.086, 0, .150], H + [.1045, 0, .108], .006, .0095, 'head', 0, .012)
    s.both('cone', H + [.088, .013, .172], H + [.072, .052, .176], .006, .004, bone='head', mat=0, k=.012)
    s.both('ell', H + [.098, .033, .146], (.022, .023, .012), bone='head', mat=0, k=.010, op='-')
    s.ell(H + [.083, 0, .078], (.0100, .017, .0045), 'head', 0, .005)
    s.ell(H + [.0815, 0, .068], (.0105, .014, .005), 'head', 0, .005)
    s.cone(J['neck'] + [0, 0, -.03], H + [-.012, 0, .06], .036, .034, 'neck', 0, .02)
    s.ell(H + [.085, .060, .185], (.060, .042, .060), 'head', 0, .006, op='-')     # the missing piece
    hd = s.mesh([PORC], 1700, .0074, sharp=55)
    dm = np.linalg.norm((hd.V - H - [.085, .060, .185]) / [.060, .042, .060], axis=1)
    hd.tint('#0c0610', (dm < 1.06) * 1., rough=.6)
    hd.tint('#d7a545', lambda V, u: smooth(.010, .006, np.linalg.norm((V - H - [.083, 0, .073]) * [1, .45, 1], axis=1)) * .9, metal=.7)
    hd.tint('#ff2fb8', lambda V, u: smooth(1.22, 1.06, dm) * (dm >= 1.04) * .55, emis=.10)
    hd.tint('#121015', lambda V, u: smooth(H[2] + .035, H[2] + .015, V[:, 2]) * (np.abs(V[:, 1]) < .06) * (V[:, 2] > 1.60))
    m.add(hd, tag='head')
    m.add(ball(.027, 9, 6).move(*(H + [.052, .042, .172])).mat(HOT).tint('#ff2fb8', .4).bone('head'), tag='head')
    e = ball((.007, .0165, .0052), 8, 4).move(*(H + [.0795, -.033, .144])).mat(GOLD).tint('#ffd27a', 1., emis=.30)
    m.add(e.bone('head'), tag='head')
    # cracks: thin glowing veins projected onto the face, plus floating flakes
    for path in (((.058, .118), (.048, .100), (.052, .082), (.040, .062)), ((.020, .190), (.006, .200), (-.012, .192), (-.030, .204)), ((.040, .135), (.022, .124), (.018, .105)), ((.030, .222), (.012, .236), (.004, .252))):
        pp = on_surface(hd, [(0, y, H[2] + z) for y, z in path], d=(-1, 0, 0), lift=.0008)
        m.add(tube(pp, [.0030] * (len(pp) - 1) + [.0008], 3, len(pp) * 2 - 1, caps='oo').mat(MAG).bone('head'), tag='head')
    rs = np.random.RandomState(3)
    for i in range(6):
        c = H + [.105 + rs.uniform(0, .05), .070 + rs.uniform(-.02, .06), .195 + rs.uniform(-.04, .07)]
        m.add(hull(rs.normal(size=(6, 3)) * [.004, .011, .011] * rs.uniform(.6, 1.2), .0015).move(*c).mat(PORC if i % 3 else GOLD).bone('shard'), tag='head')
    # crown lines and swept cranial fins
    for sg in (1, -1):
        m.add(tube([H + [.086, sg * .010, .205], H + [.055, sg * .034, .258], H + [-.02, sg * .044, .283], H + [-.105, sg * .035, .235]], (.0045, .0065), 4, 9).mat(GOLD).bone('head'), tag='crown')
        m.add(ribbon([H + [.0, sg * .082, .150], H + [-.07, sg * .100, .190], H + [-.17, sg * .105, .250], H + [-.27, sg * .095, .330]], [.030, .036, .026, .002], side=(.45, 0, .9), nu=4, nv=7, thick=.012).mat(PORC).tint('#d7a545', lambda V, u: smooth(.6, 1, u[:, 1]), metal=.9, rough=.25).bone('head'), tag='crown')
    m.add(tube([H + [.100, 0, .195], H + [.085, 0, .262], H + [-.01, 0, .300], H + [-.11, 0, .262], H + [-.13, 0, .160]], [(.010, .004), (.014, .008), (.014, .010), (.012, .008), (.006, .004)], 5, 12, up=(0, 1, 0)).mat(GOLD).bone('head'), tag='crown')
    # broken halo behind the head
    hp = r.pos[r.idx('halo')]
    R = .245
    G = [ring(R, (.014, .009), 22, 4, arc=(58, 322), sect=5, axis='x').mat(GOLD), ring(R - .030, .0045, 20, 3, arc=(66, 312), axis='x').mat(MAG)]
    for i in range(11):
        t = 74 + i * 23.5
        L = .085 if i % 2 == 0 else .045
        q = hull([(0, -.012, 0), (0, .012, 0), (.007, 0, .004), (-.007, 0, .004), (0, 0, L)], .0015).move(0, 0, R + .010)
        G.append(q.rot(roll=t - 90).mat(GOLD if i % 2 == 0 else PORC))
    for q in G:
        m.add(q.rot(pitch=-10).move(*hp).bone('halo'), tag='halo')
    sp = r.pos[r.idx('shard')]
    for a0, a1, off in ((-28, 14, .030), (24, 46, .055)):
        q = ring(R, (.014, .009), 6, 4, arc=(a0, a1), sect=5, axis='x').rot(pitch=-10).move(*hp)
        dv = A([0, math.cos(math.radians((a0 + a1) / 2)), math.sin(math.radians((a0 + a1) / 2))])
        m.add(q.move(*(dv * off)).rot(yaw=0, roll=6, at=hp).mat(GOLD).bone('shard'), tag='halo')
    # collar, shoulder plates, arm plates
    m.add(skirt([(1.665, -.018, .058, .064), (1.625, -.008, .056, .062), (1.59, .0, .085, .105)], 18, 4, gap=70, folds=0, thick=.010).mat(GOLD).bone('chest'), tag='armour')
    for sg, sd in ((1, 'l'),):
        U = J['upperarm_l']
        for i in range(3):
            q = limb_plate(U + [0, -.010 + i * .020, .060 - i * .012], U + [0, .075 + i * .012, -.045 - i * .040], .062 + .006 * i, .070 + .005 * i, 185, (0, .5, 1), thick=.010, nu=7, nv=4, point=.045, ridge=.12)
            m.add(q.mat(PORC if i % 2 == 0 else GOLD).tint('#d7a545', lambda V, u: smooth(.82, .96, u[:, 1]), metal=.9, rough=.25).bone('pauld_l'), both=True, tag='armour')
        e_, w = J['forearm_l'], J['hand_l']
        m.add(limb_plate(e_ + (w - e_) * .12, w - (w - e_) * .02, .046, .032, 210, (0, 1, .3), thick=.010, nu=6, nv=5, point=.03, ridge=.14).mat(PORC).grad('#d7a545', e_ + (w - e_) * .75, w, 1., metal=.9, rough=.25).bone('forearm_l'), both=True, tag='armour')
        m.add(tube([e_ + [-.028, .012, .02], e_ + [-.075, .020, .06], e_ + [-.13, .024, .13]], [(.018, .010), (.016, .008), (.001, .001)], 5, 6, caps='op').mat(GOLD).bone('forearm_l'), both=True, tag='armour')
        k, f = J['shin_l'], J['foot_l']
        m.add(limb_plate(k + [0, 0, .075], k + (f - k) * .55, .058, .046, 170, (1, .1, 0), thick=.010, nu=7, nv=5, point=.07, ridge=.16).mat(PORC).tint('#d7a545', lambda V, u: np.maximum(smooth(.88, .98, u[:, 1]), smooth(.05, .02, np.abs(u[:, 0] - .5))), metal=.9, rough=.25).bone('shin_l'), both=True, tag='armour')
        m.add(limb_plate(J['thigh_l'] + [0, .02, .02], J['thigh_l'] + [.01, .015, -.22], .082, .072, 140, (.35, 1, 0), thick=.010, nu=6, nv=5, point=.06).mat(PORC).tint('#d7a545', lambda V, u: smooth(.88, .98, u[:, 1]), metal=.9, rough=.25).bone('thigh_l'), both=True, tag='armour')
        m.add(put_hand(r, 'l', .98, 'claw', fat=.72, claw=.030).mat(BLACK).tint('#d7a545', lambda V, u: smooth(.10, .15, np.linalg.norm(V - w, axis=1)), metal=.9), both=True, tag='armour')
        m.add(ball((.020, .020, .010), 7, 5).move(*(w + norm(J['fingers_l'] - w) * .055 + [.012, -.022, -.010])).mat(MAG).bone('hand_l'), both=True, tag='armour')
    # back: gold vertebrae and a team-coloured key plate, since this is what the player sees
    for i in range(6):
        z = 1.555 - i * .062
        m.add(hull([(0, -.022, .012), (0, .022, .012), (0, 0, -.034), (-.030, 0, .012), (-.012, 0, .030)], .003).move(-.092 + .024 * abs(i - 1.5) / 3 + (.030 if i > 3 else 0), 0, z).mat(GOLD).bone('chest' if i < 4 else 'spine'), tag='back')
    for sg in (1, -1):
        m.add(prism([(0, .0), (.075, .055), (.105, .150), (.060, .115), (.015, .060)], .012, .003).rot(yaw=90 * 1).scale(1, sg, 1).move(-.108, sg * .0, 1.400).mat(TEAM).bone('chest'), tag='back')
    for sg in (1, -1):      # scapula plates with gold edges, and a lit seam down the back
        rows = [[(-.060, sg * .040, 1.560), (-.075, sg * .100, 1.565), (-.035, sg * .150, 1.560)], [(-.108, sg * .036, 1.480), (-.112, sg * .090, 1.480), (-.060, sg * .150, 1.475)], [(-.112, sg * .030, 1.390), (-.106, sg * .066, 1.385), (-.080, sg * .105, 1.400)], [(-.098, sg * .026, 1.300), (-.094, sg * .038, 1.290), (-.086, sg * .052, 1.300)]]
        pl = sheet([q_[::-sg] for q_ in rows], 6, 7, .012, rim='pinch', trim=(.12, 0))
        pl.V[:, 0] -= .010
        m.add(pl.mat(PORC).border('#d7a545', .12, 0, metal=.9, rough=.25).bone('chest'), tag='back')
    m.add(tube([(-.098, 0, 1.585), (-.118, 0, 1.48), (-.112, 0, 1.36), (-.070, 0, 1.22)], [(.005, .004), (.008, .005), (.008, .005), (.004, .003)], 5, 9, caps='pp').mat(MAG).skin(r, ['chest', 'spine']), tag='back')
    # hips: gold girdle, long split cloth
    m.add(skirt([(1.085, 0, .080, .108), (1.045, 0, .096, .124), (1.005, 0, .098, .128)], 20, 4, gap=0, folds=0, thick=.012, hem=lambda t: -.05 * np.abs(np.cos(t * math.pi * 2)) ** 3).mat(GOLD).bone('hips'), tag='cloth')
    m.add(hull([(.0, 0, .035), (0, .026, 0), (0, -.026, 0), (0, 0, -.045), (.016, 0, 0)], .003).move(.108, 0, 1.03).mat(MAG).bone('hips'), tag='cloth')
    for n, sg in (('cl', 1), ('cr', -1)):
        c = [c for c in r.chains if c['names'][0] == n + '0'][0]
        for j, (dy, L_, wd) in enumerate(((0, 1., .105), (sg * .085, .82, .075))):
            p = c['pts'][0] + (c['pts'] - c['pts'][0]) * L_ + np.linspace(.4, 1, 4)[:, None] * [.02 * j + .05 * j, dy, 0]
            q = ribbon(p, [wd * .55, wd * .95, wd, .004], side=(-.45 * sg - .5 * j * sg, 1, 0), nu=6, nv=11, thick=.009, folds=(1.5, .012), seed=j + sg, trim=(.07, 0)).mat(CLOTH)
            q.border('#d7a545', .07, 0, metal=.85, rough=.3).tint('#ff2fb8', lambda V, u: smooth(.70, 1., u[:, 1]) * .85, emis=.10)
            if j == 0:
                q.tint('#8f7a96', lambda V, u: (np.abs(u[:, 0] - .5) < .13) * (u[:, 1] < .74) * (u[:, 1] > .10) * 1., team=.95)
            m.add(q.chain(c['names'], lambda V, u: u[:, 1] * (.95 if j == 0 else .8)), tag='cloth')
    q = ribbon([(.100, 0, 1.03), (.125, 0, .82), (.13, 0, .62), (.13, 0, .40)], [.050, .062, .058, .003], nu=5, nv=9, thick=.009, trim=(.09, 0)).mat(CLOTH).border('#d7a545', .09, 0, metal=.85, rough=.3)
    q.tint('#8f7a96', lambda V, u: (np.abs(u[:, 0] - .5) < .2) * (u[:, 1] < .75) * 1., team=.95)
    m.add(q.chain(['front0', 'front1'], lambda V, u: u[:, 1]), tag='cloth')
    # wings
    for n, (d, sg, i) in r.wing.items():
        p = r.pos[r.idx(n)]
        # width axis: perpendicular to the blade in the YZ plane, leading edge up
        wd = norm(np.cross(d, [1, 0, 0])) * sg
        wd = wd if wd[2] > 0 or i == 2 else -wd
        for q in wingblade(WING[i][2], WING[i][3], i):
            m.add(q.xf(np.stack([d, np.cross(wd, d), wd], 1), p).bone(n), tag='wings')
    r.add('muzzle', 'hand_r', J['hand_r'] + norm(J['fingers_r'] - J['hand_r']) * .20)
    return m, clips(r), stance()


FINISH = dict(shade=(.72, 1.05))


def stance():
    return pose(None, hips=(0, 0, .0), hr=(-8, 2, 0), sp=(4, -4, 0), hd=(2, 4, -3), hf=.15, R=(.12, .42, -.66), Rp=(-.7, .6, -.1), L=(.34, .34, -.34), Lp=(-.6, .8, -.6),
                fr=(-.10, -.01, .10, 14, 0), fl=(.02, -.015, .0, 6, 0), cr=0, cl=0)


def clips(r):
    S = stance()
    r.knee_out = .05

    def ex(clip, t, u, p):
        """Wings are detached: a1 spreads (+) or folds (-) them, a2 sweeps them back, everything drifts."""
        a1, a2 = float(p['a1'][0]), float(p['a2'][0])
        k = 1 if clip.loop else clip.dur / 2.6
        out = {}
        for n, (d, sg, i) in r.wing.items():
            w = 2 * math.pi * u * k + i * 1.1
            out[n] = ((.012 * math.sin(w + 1) - .06 * a2, sg * (.012 * math.cos(w) + .10 * max(a1, 0) - .05 * max(-a1, 0)), .018 * math.sin(w) + (.10, 0, -.10)[i] * max(a1, 0)),
                      axisr(d, sg, 3.0 * math.sin(w + .5) + a1 * (-16, 2, 20)[i] * -1, a2 * 48))
        out['halo'] = ((0, 0, .008 * math.sin(2 * math.pi * u * k)), eul(0, 0, 5 * math.sin(2 * math.pi * u * k)) @ eul(0, 0, 60 * max(a1, 0)))
        out['shard'] = ((.0, .010 * math.sin(2 * math.pi * u * k + 1), .012 * math.cos(2 * math.pi * u * k)), eul(0, 6 * math.sin(2 * math.pi * u * k), 0))
        out['hole'] = ((.015 * max(a1, 0), 0, 0), eul(360 * u * (2 if clip.loop else 1), 0, 0) if clip.loop else eul(360 * t, 0, 0))
        return out

    def axisr(d, sg, spread, sweep):
        return eul(sg * sweep, 0, 0) @ eul(0, 0, sg * spread)
    r.extra = ex
    L = library(r, S, idle_T=3.2, breathe=.5, idle=lambda u, s, c: dict(hips=(0, .008 * c, .030 * s), R=(0, .02 * s, .03 * c), L=(.02 * c, 0, .04 * s), fr=(.02 * s, 0, .02 * c + .030 * s, 4 * s, 0), fl=(-.02 * s, 0, .02 * s + .030 * s, 4 * c, 0), a1=.10 * s))
    for k in ('idle', 'stun'):
        L[k].clamp = False

    # travel: no footfalls, a forward glide with legs trailing and wings swept
    def glide(u):
        a = 2 * math.pi * u
        s, c = math.sin(a), math.cos(a)
        return pose(S, hips=(0, .012 * c, .03 + .022 * s), hr=(-6 + 2 * c, 27 + 2 * s, 2.5 * c), sp=(4 - 2 * c, -9 - 2 * s, -2 * c), hd=(0, -3, 0), hf=0., R=(-.36 + .04 * s, .46, -.58 + .03 * c), L=(-.30 - .04 * s, .48, -.60 - .03 * c), Rp=(-.4, .8, .2), Lp=(-.4, .8, .2),
                    fr=(-.56 + .05 * s, -.01, .22 + .05 * c, 34 + 5 * s, 0), fl=(-.40 - .05 * s, -.01, .10 - .05 * c, 28 - 5 * s, 0), a1=-.10 + .16 * s, a2=.62 + .10 * c)
    L['run'] = Clip(.9, fn=glide, loop=True, wind=lambda t: (-6.5, 0, .3), clamp=False)
    hover = dict(fr=(-.14, 0, .12, 20, 0), fl=(-.02, 0, .02, 10, 0))
    L['basic_a'] = Clip(.5, [(0, 'S'), (.07, dict(sp=(-22, -4, 0), R=(-.25, .55, .10), Rp=(-.3, 1, -.2), a2=.3)), (.15, dict(hips=(.05, 0, .01), hr=(8, 6, 0), sp=(22, 4, 0), R=(1., -.02, .06), a1=.5, a2=-.35, L=(.1, .5, -.5), **hover)), (.22, dict(R=(.96, .02, .10))), (.5, 'S')], clamp=False)
    L['basic_b'] = Clip(.5, [(0, 'S'), (.07, dict(sp=(24, -4, 0), L=(-.25, .55, .10), Lp=(-.3, 1, -.2), a2=.3)), (.15, dict(hips=(.05, 0, .01), hr=(-22, 6, 0), sp=(-22, 4, 0), L=(1., -.02, .06), a1=.5, a2=-.35, R=(.0, .5, -.55), **hover)), (.22, dict(L=(.96, .02, .10))), (.5, 'S')], clamp=False)
    L['basic_c'] = Clip(.58, [(0, 'S'), (.10, dict(hips=(-.04, 0, .02), sp=(0, -14, 0), R=(.15, .55, .45), L=(.15, .55, .45), a1=1.1, a2=.2, hd=(0, -6, 0))), (.18, dict(hips=(.07, 0, 0), hr=(0, 10, 0), sp=(0, 8, 0), R=(.92, -.12, .02), L=(.92, -.12, .02), a1=-.3, a2=-.9, hd=(0, 2, 0), **hover)), (.27, dict(R=(.88, -.06, .06), L=(.88, -.06, .06))), (.58, 'S')], clamp=False)
    # graviton orb: cradled at the chest cavity, sent on its way with one finger
    L['cast_1'] = Clip(.65, [(0, 'S'), (.17, dict(R=(.42, -.30, -.22), L=(.42, -.30, -.42), sp=(0, 10, 0), hd=(0, 14, 0), a1=-.6, a2=.2, hips=(-.03, 0, -.02))), (.30, dict(R=(.96, .0, .10), L=(.10, .62, -.40), sp=(16, 0, 0), hd=(0, 2, 0), a1=.5, a2=-.3, hips=(.06, 0, .02), **hover)), (.42, dict(R=(.94, .04, .16))), (.65, 'S')], clamp=False)
    # repulse: folds shut, then every blade slams outward
    L['cast_2'] = Clip(.6, [(0, 'S'), (.14, dict(hips=(0, 0, -.05), sp=(0, 26, 0), hd=(0, 18, 0), R=(.35, -.45, .0), L=(.35, -.45, -.12), a1=-1.4, a2=.4, fr=(-.14, -.02, .30, 30, 0), fl=(-.02, -.02, .20, 24, 0))), (.23, dict(hips=(0, 0, .08), sp=(0, -20, 0), hd=(0, -14, 0), R=(.05, .98, .10), L=(.05, .98, .10), a1=2., a2=-.2, fr=(-.10, .04, .06, 30, 0), fl=(.04, .04, .0, 30, 0))), (.36, dict(a1=1.6, R=(.0, .95, .18), L=(.0, .95, .18))), (.6, 'S')], clamp=False)
    # inversion: palm turns up and lifts the world
    L['cast_3'] = Clip(.65, [(0, 'S'), (.15, dict(L=(.72, .15, -.62), sp=(-10, 12, 0), hd=(0, 8, 0), a1=-.3, a2=.2)), (.30, dict(L=(.62, .22, .62), sp=(6, -10, 0), hd=(0, -14, 0), a1=1., hips=(0, 0, .06), R=(-.05, .60, -.50))), (.44, dict(L=(.60, .24, .68), a1=1.2)), (.65, 'S')], clamp=False)
    # singularity: arms open crucifix, blades ring the body, then collapse forward
    L['ult'] = Clip(1.35, [(0, 'S'), (.18, dict(hips=(0, 0, -.06), sp=(0, 24, 0), hd=(0, 18, 0), R=(.35, -.35, -.2), L=(.35, -.35, -.3), a1=-1.2)), (.46, dict(hips=(0, 0, .22), hr=(-8, -6, 0), sp=(0, -26, 0), hd=(0, -24, 0), R=(-.10, .92, .36), L=(-.10, .92, .36), Rp=(-.6, 0, -1), Lp=(-.6, 0, -1), a1=1.9, a2=.1, fr=(-.06, -.02, .22, 40, 0), fl=(-.02, -.02, .20, 40, 0))),
                           (.72, dict(hips=(0, 0, .25), a1=2.1)), (.84, dict(hips=(.08, 0, .10), hr=(0, 12, 0), sp=(0, 16, 0), hd=(0, 4, 0), R=(.88, -.16, .0), L=(.88, -.16, -.06), Rp=(-.4, 1, -.4), Lp=(-.4, 1, -.4), a1=-.8, a2=-1.1, **hover)), (1.05, dict(R=(.84, -.10, .04), L=(.84, -.10, -.02), a1=-.5)), (1.35, 'S')], clamp=False)
    L['jump'].clamp = L['fall'].clamp = False
    L['dash'] = Clip(.4, [(0, dict(a2=.3)), (.09, dict(hips=(.10, 0, .0), hr=(0, 52, 0), sp=(0, -12, 0), hd=(0, -6, 0), hf=0., R=(-.75, .30, -.40), L=(-.75, .30, -.40), a1=-.8, a2=1.25, fr=(-.85, 0, .30, 60, 0), fl=(-.78, 0, .22, 55, 0))), (.27, dict(hr=(0, 44, 0))), (.4, dict(_='S', a2=.3))], wind=lambda t: (-16, 0, .5) if t > .02 else (0, 0, 0), clamp=False)
    # death: the constant fails; blades drop, body folds and settles
    L['death'] = Clip(1.2, [(0, 'S'), (.12, dict(hips=(-.04, 0, .06), sp=(0, -26, 4), hd=(0, -30, 0), R=(-.10, .75, .20), L=(-.10, .75, .25), a1=1.6)), (.45, dict(hips=(-.10, 0, -.40), hr=(8, -14, 6), sp=(6, 10, 6), hd=(4, 10, 8), a1=-.4, a2=.8, R=(.1, .6, -.6), L=(.2, .6, -.5), fr=(-.25, .06, .06, 50, 10), fl=(.20, .08, .0, 10, 10))),
                            (.72, dict(hips=(-.35, .02, -.88), hr=(14, -70, 8), sp=(6, 0, 4), hd=(18, -58, 12), R=(-.05, .9, .0), L=(.1, .85, .1), a1=-.2, a2=.1, fr=(.05, .08, .04, 20, 14), fl=(.28, .12, .02, 0, 20))), (.82, dict(hips=(-.35, .02, -.85))), (.94, dict(hips=(-.36, .02, -.88), hr=(14, -84, 8), hd=(26, -72, 18))), (1.2, {})], settle=True)
    L['victory'] = Clip(1.8, [(0, 'S'), (.35, dict(sp=(0, 12, 0), hd=(0, 16, 0), R=(.35, -.30, -.40), L=(.35, -.30, -.52), a1=-1., hips=(0, 0, .0))), (.85, dict(hips=(0, 0, .16), sp=(0, -14, 0), hd=(0, -16, 0), R=(.05, .72, .20), L=(.05, .72, .20), a1=1.4, fr=(-.10, -.01, .16, 34, 0), fl=(-.02, -.01, .10, 30, 0))), (1.3, dict(hips=(0, 0, .13), a1=1.2)), (1.8, dict(hips=(0, 0, .15)))], clamp=False)
    L['hit'].clamp = False
    return L
