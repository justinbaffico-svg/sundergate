"""PIP SPROCKET, Demolitions Laureate. Primary shape: a big-eared head on a tiny body under a mountain of rockets.
Secondary: launcher as long as he is tall, lab-coat tails. Tertiary: goggles, grin, pencil, robot arm with a spanner."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

MINT = Mat('#6fd3a0', .5, 0, wear=.1, var=.08, cav=.55)
PINK = Mat('#e08a8a', .5, 0, wear=0, var=.03, cav=.3)
LIPC = Mat('#4a9a72', .45, 0, wear=0, var=0)
COAT = Mat('#d9d2bc', .85, 0, wear=.2, var=.12, cav=.6)
SOOT = Mat('#26231f', .9, 0, wear=.3, wearcol='#5e574c', var=.15)
YELL = Mat('#f7b90f', .42, .1, wear=.35, wearcol='#ffe48a', var=.08, cav=.6)
STEEL = Mat('#565a60', .4, .85, wear=.7, wearcol='#c9ced4', var=.12)
DARK = Mat('#26282c', .5, .6, wear=.7, wearcol='#8a8d92', var=.1)
LEATHER = Mat('#5b3a22', .6, 0, wear=.6, wearcol='#b28258', var=.15)
GLASS = Mat('#ffa51e', .12, 0, emis=.07, wear=0, cav=0, var=0)
RED = Mat('#c93a22', .45, .1, wear=.7, wearcol='#f4c9a0', var=.06)
WHT = Mat('#efe9da', .5, .1, wear=.4, var=.05)
FIRE = Mat('#ff9a2a', .5, 0, emis=.35, wear=0, cav=0, var=0)
TEAM = Mat('#b8862a', .55, .1, team=.95, wear=.6, wearcol='#e8e0d0', var=.06)
TEETH = Mat('#f3efd8', .35, 0, wear=0, var=.03)


def rig():
    J = dict(hips=(-.01, 0, .40), spine=(-.015, 0, .455), chest=(-.01, 0, .54), neck=(.015, 0, .715), head=(.03, 0, .745), top=(.03, 0, 1.22),
             clav=(0, .03, .675), upperarm=(-.005, .125, .67), forearm=(-.03, .235, .55), hand=(.015, .325, .43), fingers=(.03, .355, .375),
             fingers_r=(.075, -.325, .43),
             thigh=(0, .07, .385), shin=(.02, .08, .225), foot=(-.01, .085, .065), toe=(.075, .095, .025), tiptoe=(.135, .10, .02))
    r = Rig(1.3, J)
    r.chain('earl', 'head', [(.0, .175, 1.01), (-.05, .32, 1.075), (-.11, .47, 1.06)], stiff=.22, damp=.10, grav=.4, wind=.35, cols=False)
    r.chain('earr', 'head', [(.0, -.175, 1.01), (-.05, -.32, 1.075), (-.11, -.47, 1.06)], stiff=.22, damp=.10, grav=.4, wind=.35, cols=False, phase=.6)
    for n, y, ph in (('ctl', .09, 0), ('ctr', -.09, 1.6)):
        r.chain(n, 'hips', [(-.10, y, .47), (-.15, y * 1.4, .33), (-.18, y * 1.7, .17)], stiff=.06, damp=.1, radius=.03, wind=.8, phase=ph)
    r.add('pack', 'chest', (-.20, 0, .66), (-.24, 0, 1.1))
    r.add('arm0', 'pack', (-.27, .17, .93), (-.30, .36, 1.12))
    r.add('arm1', 'arm0', (-.30, .36, 1.12), (-.06, .44, 1.32))
    r.add('arm2', 'arm1', (-.06, .44, 1.32), (.06, .44, 1.32))
    r.add('barrel', 'hand_r', (0, 0, 0))
    r.caps = [('thigh_l', 'shin_l', .06), ('thigh_r', 'shin_r', .06), ('hips', 'chest', .10)]
    return r


def rocket(L=.34, R=.045, body=YELL, nose=RED):
    """Along +Z from the tail."""
    P = [lathe([(0, 0), (R * .62, 0), (R * .78, .03), (R, .06), (R, L * .66)], 8, sharp=60).mat(body), lathe([(R * 1.08, L * .64), (R * 1.08, L * .69), (R * .98, L * .70), (R * .78, L * .85), (R * .38, L * .96), (0, L)], 8, sharp=55).mat(nose), band((0, 0, L * .42), (R, R), .030, .003, 8).mat(WHT)]
    for i in range(3):
        P.append(prism([(R * .6, .0), (R * 1.95, -.02), (R * 1.95, .035), (R * .8, .11)], .008, .002).rot(yaw=i * 120 + 30).mat(nose))
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    s = Sculpt(.03)
    s.ell((.005, 0, .47), (.110, .115, .105), 'hips', 1)
    s.ell((.0, 0, .575), (.092, .108, .105), 'chest', 1)
    s.cone((.0, 0, .66), H + [-.01, 0, .03], .052, .050, 'neck', 0)
    for sd in 'lr':
        u, e, h = (J[k + sd] for k in ('upperarm_', 'forearm_', 'hand_'))
        s.cone(J['clav_' + sd], u, .045, .042, 'clav_' + sd, 1)
        s.path([u, e], [.042, .032], 'upperarm_' + sd, 1)
        s.cone(e, h, .031, .026, 'forearm_' + sd, 0)
        t, k, f = (J[x + sd] for x in ('thigh_', 'shin_', 'foot_'))
        s.path([t, k], [.062, .045], 'thigh_' + sd, 2)
        s.path([k, f], [.043, .036], 'shin_' + sd, 2)
    m.add(s.mesh([MINT, COAT, SOOT], 1500, .0115), tag='body')
    # head: wide, low-browed, all grin
    s = Sculpt(.035)
    s.ell(H + [.0, 0, .245], (.205, .215, .195), 'head', 0)
    s.ell(H + [.045, 0, .125], (.170, .185, .115), 'head', 0, .05)
    s.both('ell', H + [.120, .105, .130], (.070, .065, .055), bone='head', mat=0, k=.03)
    s.path([H + [.19, 0, .175], H + [.265, 0, .150], H + [.300, 0, .125]], [.036, .036, .028], 'head', 0, .02)
    s.both('ell', H + [.262, .024, .128], (.022, .018, .016), bone='head', mat=0, k=.012)
    s.ell(H + [.155, 0, .040], (.060, .080, .035), 'head', 0, .03)
    s.ell(H + [.215, 0, .075], (.085, .118, .026), 'head', 2, .012, op='-')
    hd = s.mesh([MINT, PINK, LIPC], 1900, .0115)
    hd.tint('#7a2b33', lambda V, u: smooth(.034, .022, np.abs(V[:, 2] - H[2] - .075)) * smooth(.132, .118, np.abs(V[:, 1])) * (V[:, 0] > H[0] + .10) * (np.linalg.norm((V - H - [.215, 0, .075]) / [.085, .118, .026], axis=1) < 1.12))
    hd.tint('#e0a08a', lambda V, u: smooth(.075, .02, np.linalg.norm(V - H - [.295, 0, .135], axis=1)) * .55 + smooth(.07, .02, np.linalg.norm(np.abs(V - H) - [.150, .125, .135], axis=1)) * .35)
    hd.mottle('#4ba87a', 17, .25, .55, .5)
    hd.tint('#2d2a24', lambda V, u: smooth(.1, .5, noise(V, 9, 21, 2)) * smooth(H[2] + .27, H[2] + .42, V[:, 2]) * .7)
    m.add(hd, tag='head')
    for i in range(9):          # uneven teeth, one gold
        t = math.radians(-46 + i * 11.5)
        c = H + [.105 + .098 * math.cos(t), .128 * math.sin(t), 0]
        for z, sg in ((.093, -1), (.056, 1)):
            if (i, sg) in ((2, 1), (6, -1)):
                continue
            q = box(.014, .022, .024 + .004 * ((i * 7) % 3), .004, taper=(.8, .8)).rot(roll=180 if sg < 0 else 0).rot(yaw=math.degrees(t) * .9).move(c[0], c[1], H[2] + z)
            m.add(q.mat(TEETH if (i, sg) != (5, -1) else Mat('#e0aa3a', .25, .9)).bone('head'), tag='head')
    # ears: huge, notched, pink inside
    for sg, nm in ((1, 'earl'), (-1, 'earr')):
        rows = []
        for v, (x, y, z, w, cup) in enumerate(((.015, .165, .255, .055, .010), (-.01, .235, .290, .098, .030), (-.05, .320, .320, .098, .034), (-.085, .400, .325, .062, .022), (-.125, .490, .305, .004, 0))):
            c = H + A([x, sg * y, z])
            rows.append([c + [cup * .4, 0, w], c + [-cup, 0, w * .45], c + [-cup * 1.3, 0, 0], c + [-cup, 0, -w * .5], c + [cup * .5, 0, -w * .85]])
        q = sheet(rows, 7, 9, .020, rim='pinch')
        fwd = vnormals(q.V, q.F)[:, 0] > 0
        q.mat(MINT).tint('#e08a8a', lambda V, u: fwd * smooth(.5, .22, np.abs(u[:, 0] - .5)) * smooth(1., .7, u[:, 1]) * .9).tint('#4ba87a', lambda V, u: smooth(.75, 1, u[:, 1]) * .7)
        m.add(q.chain(['head', nm + '0', nm + '1'], lambda V, u: .12 + u[:, 1] * .88), tag='head')
        m.add(ring(.022, .0055, 9, 4, axis='y').move(*(H + A([-.06, sg * .335, .225]))).mat(Mat('#e0aa3a', .25, .9, wear=.4)).bone(nm + '0'), tag='head')
    # goggles
    for sg in (1, -1):
        d = norm(A([1, sg * .34, .05]))
        c = H + A([.150, sg * .092, .262])
        G = [lathe([(.070, -.03), (.092, -.02), (.094, .030), (.084, .048), (.070, .050), (.070, .034)], 16, sharp=45).mat(STEEL), lathe([(.071, .034), (.052, .048), (.026, .056), (0, .058)], 14).mat(GLASS)]
        for k in range(6):
            t = k * TAU / 6
            G.append(lathe([(.010, 0), (.009, .006), (0, .008)], 5).move(math.cos(t) * .087, math.sin(t) * .087, .040).mat(YELL))
        G.append(ball((.018, .012, .004), 7, 4).move(-.026, .026, .050).mat(Mat('#fff6d0', .1, 0, emis=.3, wear=0, var=0)))
        for q in G:
            m.add(q.place(c, (0, sg, .1), d).bone('head'), tag='goggles')
    m.add(tube([H + [.210, .035, .262], H + [.222, 0, .268], H + [.210, -.035, .262]], .016, 6, 4).mat(LEATHER).bone('head'), tag='goggles')
    st = band((0, 0, 0), (.214, .224), .062, .012, 22).move(*(H + [-.005, 0, .262])).mat(LEATHER)
    m.add(st.bone('head'), tag='goggles')
    m.add(box(.024, .07, .078, .008).move(*(H + [-.232, 0, .262])).mat(TEAM).bone('head'), tag='goggles')
    # tuft of singed hair and the pencil behind the ear
    rs = np.random.RandomState(5)
    for i in range(9):
        t = i / 8 * 2 - 1
        p0 = H + [-.02 - .05 * abs(t), t * .085, .415 - .05 * t * t]
        d = norm([-.45 - .3 * rs.rand(), t * .8, 1.])
        m.add(tube([p0, p0 + d * .09, p0 + d * .15 + [-.05, t * .02, .01]], [.030, .021, .002], 5, 5, caps='op').mat(SOOT).tint('#d9722a', lambda V, u: smooth(.6, 1, u[:, 1]) * .7).bone('head'), tag='head')
    m.add(tube([H + [.10, -.205, .33], H + [-.10, -.228, .365]], .010, 6, 2, caps='pf').mat(YELL).bone('head'), tag='head')
    # lab coat: scorched, stiff collar, two tails
    ch = ['ctl0', 'ctl1', 'ctr0', 'ctr1']
    m.add(skirt([(.755, -.02, .072, .085), (.715, -.012, .078, .095), (.665, -.005, .105, .130)], 16, 4, gap=70, folds=0, thick=.013).mat(COAT).bone('chest'), tag='coat')
    ct = skirt([(.665, -.005, .108, .130), (.55, 0, .118, .134), (.45, 0, .128, .140), (.31, -.02, .165, .182), (.155, -.045, .200, .225)], 26, 9, gap=62, folds=5, fold=.016, thick=.012, power=1.6, phase=.4, hem=lambda a: .05 * smooth(.25, 0, np.minimum(a, 1 - a)) + .03 * np.sin(a * 41) * (np.abs(a - .5) < .4), trim=(.04, 0), drop=lambda u, v: v > .86 and int(u * 25) in (6, 11, 12, 18)).mat(COAT)
    ct.tint('#3a2f26', lambda V, u: np.clip(smooth(.62, 1., u[:, 1] + .22 * noise(V, 13, 6, 2)) + smooth(.35, .7, noise(V, 9, 31, 2)) * .6, 0, 1) * .9)
    m.add(ct.skin(r, ch + ['hips', 'spine', 'chest'], 3), tag='coat')
    for sd in 'lr':          # rolled sleeves
        e, u = J['forearm_' + sd], J['upperarm_' + sd]
        d = norm(e - u)
        m.add(lathe([(.044, -.07), (.056, -.05), (.060, -.01), (.052, .008), (.036, .0)], 10).place(e, (1, 0, 0), d).mat(COAT).mottle('#3a2f26', 18, .1, .4, .7).bone('upperarm_' + sd), tag='coat')
        m.add(put_hand(r, sd, .82, 'grip', fat=1.35).mat(DARK), tag='hands')
        h = J['hand_' + sd]
        d = norm(h - e)
        m.add(lathe([(.030, -.045), (.046, -.055), (.050, -.02), (.034, .002)], 9).place(h, (1, 0, 0), d).mat(LEATHER).bone('forearm_' + sd), tag='hands')
    # belt of grenades, bow tie, pocket tools
    m.add(band((0, 0, .455), (.128, .142), .045, .012, 18).mat(LEATHER).bone('hips'), tag='belt')
    for a in (58, 88, -58, -88):
        t = math.radians(a)
        c = A([math.cos(t) * .150, math.sin(t) * .164, .425])
        m.add(ball((.030, .030, .036), 8, 6).move(*c).mat(RED if abs(a) < 70 else TEAM).bone('hips'), tag='belt')
        m.add(lathe([(.012, .030), (.014, .045), (0, .048)], 6).move(*c).mat(STEEL).bone('hips'), tag='belt')
    for sg in (1, -1):
        m.add(hull([(0, 0, 0), (.012, sg * .06, .032), (.012, sg * .06, -.032), (-.012, sg * .055, .028), (-.012, sg * .055, -.028), (.014, 0, .010), (.014, 0, -.010)], .004).move(.092, 0, .690).mat(TEAM).bone('chest'), tag='belt')
    m.add(ball(.015, 6, 4).move(.100, 0, .690).mat(YELL).bone('chest'), tag='belt')
    # boots: far too big
    for sd in ('l',):
        f, q = J['foot_l'], J['toe_l']
        m.add(lathe([(.040, .02), (.062, .03), (.066, .085), (.050, .095)], 10).move(f[0], f[1], .035).mat(LEATHER).bone('shin_l'), both=True, tag='boots')
        b = Sculpt(.02)
        b.cone(f + [-.02, 0, -.018], q + [-.01, .003, .020], .050, .052, 'foot_l', 0)
        b.ell(q + [.035, .003, .022], (.070, .062, .046), 'toe_l', 0)
        bt = b.mesh([LEATHER], 260, .013)
        bt.V[:, 2] = np.maximum(bt.V[:, 2], .014)
        m.add(bt, both=True, tag='boots')
        m.add(ball((.056, .054, .038), 9, 6).move(*(q + [.058, .003, .022])).mat(STEEL).bone('toe_l'), both=True, tag='boots')
        m.add(prism([(-.075, 0), (.10, 0), (.20, .004), (.205, .018), (-.078, .018)], .118, .005).move(f[0], f[1] + .006, 0).mat(SOOT).blend('foot_l', 'toe_l', lambda V, u: smooth(q[0] - .03, q[0] + .03, V[:, 0])), both=True, tag='boots')
    # backpack: crate frame, tank, rockets in a fan
    B = [box(.17, .30, .34, .022).move(-.215, 0, .70).mat(LEATHER), box(.185, .055, .36, .010).move(-.215, .085, .70).mat(STEEL), box(.185, .055, .36, .010).move(-.215, -.085, .70).mat(STEEL),
         box(.20, .33, .045, .012).move(-.215, 0, .875).mat(YELL), box(.20, .33, .04, .012).move(-.215, 0, .53).mat(YELL)]
    B.append(box(.030, .12, .13, .008).move(-.312, 0, .70).mat(TEAM))
    # bomb badge
    B.append(lathe([(.034, 0), (.034, .010), (0, .012)], 12).rot(pitch=-90).move(-.326, 0, .69).mat(SOOT))
    B.append(tube([(-.330, .010, .722), (-.332, .024, .742), (-.332, .040, .742)], .005, 4, 4).mat(SOOT))
    B.append(ball(.009, 6, 4).move(-.332, .044, .742).mat(FIRE))
    for x, y, tx, ty, L, R, c1, c2 in ((-.19, 0, -.10, 0, .56, .062, YELL, RED), (-.21, .105, -.16, .30, .47, .050, WHT, RED), (-.21, -.105, -.16, -.30, .47, .050, WHT, RED), (-.27, .055, -.34, .12, .42, .046, RED, WHT), (-.27, -.060, -.34, -.14, .40, .046, TEAM, WHT), (-.15, -.145, .02, -.52, .36, .040, RED, YELL), (-.14, .06, .02, .16, .42, .044, TEAM, YELL)):
        d = norm([tx, ty, 1])
        for q in rocket(L, R, c1, c2):
            B.append(q.place(A([x, y, .80]) , _px(d), d))
    B.append(lathe([(0, -.13), (.045, -.13), (.055, -.11), (.055, .11), (.045, .13), (0, .13)], 9, axis='y').move(-.215, 0, .485).mat(STEEL))
    for q in B:
        m.add(q.bone('pack'), tag='pack')
    for sg in (1, -1):
        m.add(tube([(-.13, sg * .085, .75), (-.02, sg * .100, .755), (.085, sg * .088, .67), (.085, sg * .100, .55), (-.10, sg * .125, .50)], (.007, .018), 4, 9, sect=5, up=(0, sg, .3)).mat(LEATHER).skin(r, ['chest', 'spine'], 3), tag='pack')
    # robot arm
    a0, a1, a2 = (r.pos[r.idx('arm%d' % i)] for i in range(3))
    m.add(ball(.036, 9, 6).move(*a0).mat(STEEL).bone('arm0'), tag='robot')
    m.add(tube([a0, a1], [(.018, .018), (.014, .014)], 7, 2).mat(YELL).bone('arm0'), tag='robot')
    m.add(tube([a0 + [.02, .02, .0], (a0 + a1) / 2 + [.035, .01, -.02], a1 + [.01, 0, -.02]], .006, 4, 5).mat(SOOT).bone('arm0'), tag='robot')
    m.add(ball(.029, 8, 6).move(*a1).mat(STEEL).bone('arm1'), tag='robot')
    m.add(tube([a1, a2], [(.015, .015), (.012, .012)], 7, 2).mat(YELL).bone('arm1'), tag='robot')
    m.add(ball(.025, 8, 5).move(*a2).mat(STEEL).bone('arm2'), tag='robot')
    for sg in (1, -1):       # spanner jaws
        m.add(tube([a2 + [.01, 0, 0], a2 + [.045, sg * .034, 0], a2 + [.090, sg * .034, 0], a2 + [.115, sg * .012, 0]], [(.012, .010), (.014, .012), (.012, .010), (.005, .005)], 5, 7, sect=4).mat(STEEL).bone('arm2'), tag='robot')
    # the Boomtube: gun space, grip at origin
    P = [lathe([(.078, -.42), (.104, -.42), (.112, -.40), (.108, -.34), (.090, -.28), (.090, .34), (.100, .36), (.100, .44), (.132, .56), (.138, .60), (.122, .61), (.092, .46), (.080, .44)], 14, axis='x', sharp=48).mat(YELL)]
    P[0].tint('#26231f', lambda V, u: (V[:, 0] > .30) * (V[:, 0] < .435) * (((np.arctan2(V[:, 2], V[:, 1]) / TAU * 7) % 1) < .5) * 1.)
    P[0].tint('#1b1917', lambda V, u: smooth(.48, .60, V[:, 0]) * .8 + (V[:, 0] < -.33) * .8)
    P.append(lathe([(0, .40), (.082, .40)], 12, axis='x').facing((1, 0, 0)).mat(SOOT))
    P.append(ball((.05, .055, .055), 8, 5).move(.44, 0, 0).mat(RED))           # a rocket nose peeking out
    P.append(lathe([(.0, -.38), (.080, -.38)], 12, axis='x').facing((-1, 0, 0)).mat(FIRE).tint('#c93a12', .5))
    for x, c in ((-.20, STEEL), (.02, TEAM), (.24, STEEL)):
        P.append(lathe([(.089, x - .035), (.102, x - .028), (.102, x + .028), (.089, x + .035)], 14, axis='x').mat(c))
    P.append(box(.17, .035, .035, .006).move(.02, 0, .115).mat(DARK))
    P.append(lathe([(0, -.075), (.024, -.075), (.028, -.05), (.024, .05), (.032, .075), (0, .070)], 9, axis='x').move(.03, .0, .150).mat(STEEL).tint('#ffd23c', lambda V, u: V[:, 0] > .10, emis=.2))
    P.append(tube([(-.05, -.088, .03), (.05, -.125, .05), (.15, -.088, .03)], .010, 5, 6).mat(LEATHER))
    P.append(box(.14, .10, .10, .016).move(-.10, .0, -.105).mat(DARK))
    P = [p.move(.06, 0, .125) for p in P]
    P.append(tube([(.0, 0, .05), (.0, 0, -.045)], [(.020, .024), (.018, .022)], 7, 2, up=(1, 0, 0)).mat(LEATHER))
    P.append(tube([(.30, 0, .04), (.31, 0, -.045)], [(.018, .022), (.018, .020)], 7, 2, up=(1, 0, 0)).mat(LEATHER))
    for p in P:
        p.bone('barrel')
    r.J = J
    at = held(r, 'r', P, .82, gun=True)
    i = r.idx('barrel')
    r.pos[i] = at((0, 0, 0))
    r.tip['barrel'] = at((.6, 0, .125))
    r.gd = norm(at((1, 0, 0)) - at((0, 0, 0)))
    for p in P:
        m.add(p, tag='launcher')
    second_grip(r, (.305, 0, -.005), fingers=(.95, .3, 0), thumb=(0, 0, 1), scale=.82, gun=True)
    r.add('muzzle', 'barrel', at((.68, 0, .125)))
    r.noclamp = ('barrel',)
    return m, clips(r), stance()


def _px(d):
    q = np.cross(d, [0, 1, 0])
    return norm(q)


FINISH = dict(shade=(.75, 1.08))


def stance():
    return pose(None, hips=(0, 0, -.10), hr=(-14, 0, 0), sp=(0, 10, 0), hd=(6, 0, 0), hf=.1, R=(.35, .28, -.42), Rd=(.92, .0, .38), Ru=(-.38, 0, .92), Rs=.8, Rp=(-.5, 1, -.4), Lw=1, L=(.5, 0, -.3), Lp=(-.2, 1, -.7),
                fr=(-.24, .10, 0, 0, 30), fl=(.22, .08, 0, 0, 12))


def clips(r):
    S = stance()
    r.knee_out = .45

    def ex(clip, t, u, p):
        """Launcher recoil (a1), pack bounce (a2) and a robot arm that never stops fidgeting."""
        a1, a2 = float(p['a1'][0]), float(p['a2'][0])
        k = max(1, round(clip.dur / 1.3)) if clip.loop else clip.dur / 1.3
        w = 2 * math.pi * u * k
        return {'barrel': (-r.gd * .16 * a1, np.eye(3)), 'pack': ((0, 0, .02 * a2), eul(0, -4 * a2, 0)), 'arm0': ((0, 0, 0), eul(10 * math.sin(w), 6 * math.cos(w) - 16 * a2, 8 * math.sin(w + .8))),
                'arm1': ((0, 0, 0), eul(16 * math.sin(w + 1.1), 22 * math.sin(2 * w), 0)), 'arm2': ((0, 0, 0), eul(0, 25 * math.sin(2 * w + .7), 45 * math.sin(w)))}
    r.extra = ex
    L = library(r, S, idle_T=1.8, breathe=1.4, idle=lambda u, s, c: dict(hips=(0, .02 * c, -.02 * abs(s)), hd=(5 * s, 0, 5 * math.sin(12.566 * u)), a2=.15 * math.sin(12.566 * u)))

    def arms(u, c, s, b):
        # both hands hug the launcher, whole body scissoring underneath
        return dict(R=(.30, .26, -.40 + .06 * b), Rd=(.90, -.10 + .10 * c, .42), Ru=(-.42, 0, .90), Rs=.7, Rp=(-.5, 1, -.4), Lw=1, Lp=(-.2, 1, -.7), a2=.4 * b)
    L['run'] = gait(r, S, duty=.26, reach=1.42, lean=20, bounce=.085, sway=.05, twist=17, chest=16, crouch=.12, lift=.50, width=.02, arms=arms, kick=70, roll=7, toe=16, head=-2)
    aim = dict(Rs=1., R=(.38, .20, -.12), Rd=(.97, 0, .22), Ru=(-.22, 0, .97))

    def boom(sp, tw):
        return [(0, 'S'), (.08, dict(hips=(.02, 0, -.16), sp=(tw, 14, 0), hd=(4, 4, 0), **aim)), (.12, {}), (.155, dict(a1=1., a2=1., hips=(-.16, 0, -.14), sp=(tw - 6, -18, sp), R=(.18, .24, .02), Rd=(.80, 0, .60), Ru=(-.6, 0, .8), hd=(4, -12, 0), fr=(-.40, .12, 0, 0, 30), fl=(.16, .08, .10, -22, 12))),
                (.26, dict(a1=.35, a2=-.4, sp=(tw, 4, 0), R=(.28, .22, -.10), Rd=(.90, 0, .42), fl=(.18, .08, 0, 0, 12))), (.36, dict(a1=0., a2=.2))]
    L['basic_a'] = Clip(.55, boom(4, 0) + [(.55, 'S')], lag=.006)
    L['basic_b'] = Clip(.55, boom(-6, 6) + [(.55, 'S')], lag=.006)
    # C: the recoil spins him right round
    L['basic_c'] = Clip(.6, [(0, 'S'), (.08, dict(hips=(.02, 0, -.18), sp=(0, 14, 0), **aim)), (.12, {}), (.155, dict(a1=1., a2=1., hips=(-.10, 0, -.02), hr=(-60, -8, 0), sp=(-8, -10, 0), R=(.24, .24, -.02), Rd=(.85, 0, .5), Rs=0., hf=1., hd=(0, 0, 0), fr=(-.20, .10, .22, 20, 20), fl=(.10, .08, .28, 10, 12))),
                             (.30, dict(hr=(-260, 0, 0), a1=.3, a2=-.3, hips=(-.12, 0, .02))), (.42, dict(hr=(-374, 4, 0), hips=(-.05, 0, -.22), sp=(0, 16, 0), a1=0., fr=S['fr'], fl=S['fl'], hf=.1, hd=S['hd'])), (.60, dict(_='S', hr=(-374, 0, 0)))], lag=.006)
    # clusterfun: overarm lob with a hop
    L['cast_1'] = Clip(.6,
                       [(0, 'S'), (.14, dict(Lw=0, hr=(24, -4, 0), sp=(30, -14, 0), hips=(-.06, 0, -.18), L=(-.50, .45, .55), Lu=(-.5, .2, .9), Ld=(-.6, -.6, -.3), Lp=(-.2, 1, 0), R=(.25, .45, -.45))), (.26, dict(hr=(-30, 8, 0), sp=(-26, 26, 0), hips=(.12, 0, .10), L=(.85, -.05, .20), Lu=(.9, 0, -.4), fr=(-.30, .1, .20, 50, 20), fl=(.12, .08, .16, 20, 10))), (.38, dict(hips=(.08, 0, -.20), L=(.60, -.15, -.35), fr=S['fr'], fl=S['fl'])), (.6, 'S')])
    # rocket jump: points it at his boots and goes
    L['cast_2'] = Clip(.6, [(0, 'S'), (.11, dict(hips=(0, 0, -.34), sp=(0, 28, 0), hd=(0, 20, 0), R=(.42, .22, -.32), Rd=(.18, 0, -.98), Ru=(.98, 0, .18), Rs=1.)), (.17, dict(a1=1., a2=1., hips=(.05, 0, .35), sp=(0, -20, 0), hd=(0, -20, 0), R=(.30, .25, -.35), fr=(-.35, .15, .55, 50, 20), fl=(.15, .15, .65, 40, 20))),
                            (.38, dict(a1=.1, a2=-.6, hr=(-14, 10, 0), sp=(0, 6, 0), hd=(0, 8, 0), fr=(.12, .2, .62, 20, 25), fl=(-.12, .2, .55, 30, 25), Rd=(.45, 0, -.88), Ru=(.88, 0, .45))), (.6, dict(a2=0, fr=(-.1, .14, .3, 30, 25), fl=(.15, .12, .3, 20, 15), Rd=(.8, 0, .1), Ru=(-.1, 0, .9)))], wind=lambda t: (-3, 0, -9) if .13 < t < .4 else (0, 0, 2), clamp=False)
    # sentry: slaps it down with both hands and steps back proud
    L['cast_3'] = Clip(.65, [(0, 'S'), (.12, dict(Lw=0, hips=(0, 0, .02), sp=(0, -10, 0), L=(.35, .20, .70), Lu=(.2, -.2, 1), Ld=(-1, 0, 0), R=(.1, .55, -.4), a2=.6)), (.25, dict(hips=(.14, 0, -.40), hr=(-6, 26, 0), sp=(0, 34, 0), hd=(0, -6, 0), L=(.80, .02, -.55), Lu=(.8, 0, -.6), Ld=(0, 0, 1), a2=-.5)), (.38, dict(hips=(.12, 0, -.38))), (.65, 'S')])
    # the big one: hauls something enormous overhead with both hands and heaves
    L['ult'] = Clip(1.3, [(0, 'S'), (.20, dict(Lw=0, hips=(-.02, 0, -.40), sp=(0, 36, 0), hd=(0, 12, 0), R=(.30, .48, -.62), Rd=(.3, .8, -.4), Ru=(.5, 0, .8), L=(.60, .10, -.70), Lu=(.6, 0, -.8), Ld=(0, -.5, .8), a2=-.5)),
                          (.48, dict(hips=(0, 0, .06), sp=(0, -18, 0), hd=(0, -22, 0), L=(.05, .15, .96), Lu=(-.2, -.2, 1), Ld=(-1, 0, 0), Lp=(-.2, 1, 0), R=(-.05, .55, .45), Rd=(-.2, .7, .7), Ru=(-.7, -.2, .6), Rs=0., a2=.8, fr=(-.14, .12, 0, 26, 30), fl=(.12, .10, 0, 26, 12))),
                          (.62, dict(hips=(-.10, 0, .02), sp=(0, -28, 0))), (.76, dict(hips=(.20, 0, -.18), hr=(-10, 24, 0), sp=(-8, 30, 0), hd=(0, -6, 0), L=(.92, .0, .0), Lu=(.9, 0, -.4), R=(.40, .50, -.30), Rd=(.7, .5, .1), Ru=(0, 0, 1), a2=-.6, fr=(-.50, .10, .05, 55, 20), fl=(.30, .10, 0, 0, 10))),
                          (.95, dict(hips=(.05, 0, -.30), hr=(0, 0, 0), sp=(0, 30, 0), hd=(0, 16, 0), L=(.28, -.05, .30), Lu=(-.4, -.6, .7), Ld=(-.6, .4, .5), R=(.28, .12, .25), Rd=(.2, .2, 1), Ru=(-1, 0, .2), fr=(-.12, .06, 0, 0, 10), fl=(.10, .06, 0, 0, 10), a2=.3)), (1.12, {}), (1.3, 'S')], lag=.012)
    L['victory'] = Clip(1.6, [(0, 'S'), (.14, dict(hips=(0, 0, -.30), sp=(0, 20, 0))), (.34, dict(Lw=0, hips=(0, 0, .40), sp=(0, -14, 0), hd=(0, -16, 0), R=(.05, .45, .85), Rd=(.1, .4, .9), Ru=(-.9, 0, .1), Rs=0., L=(.05, .50, .85), Lu=(0, .4, 1), Ld=(1, 0, 0), fr=(-.1, .3, .5, 40, 30), fl=(.1, .3, .5, 40, 30), a2=1.)), (.56, dict(hips=(0, 0, -.28), sp=(0, 14, 0), fr=S['fr'], fl=S['fl'], a2=-.6)),
                              (.76, dict(hips=(0, 0, .30), hr=(20, 0, 0), sp=(0, -14, 0), fr=(.1, .3, .4, 40, 30), fl=(-.1, .3, .4, 40, 30), a2=1.)), (.98, dict(hips=(0, 0, -.22), sp=(0, 8, 0), fr=S['fr'], fl=S['fl'], a2=-.4)), (1.2, dict(hips=(0, 0, -.10), sp=(0, -10, 0), a2=.1)), (1.6, {})], clamp=False)
    return L
