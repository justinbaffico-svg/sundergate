#!/usr/bin/env python3
"""Check every hero GLB against docs/CONTRACTS.md. Plain Python plus numpy: python3 validate.py [ids...]
Exits non-zero on any error. Size over the 700 KB target is a warning."""
import json
import os
import struct
import sys

import numpy as np

RT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../runtime'))
HEIGHT = dict(brakka=2.6, nyx=1.8, cinder9=2.4, odessa=1.75, thorne=2.2, volta=1.7, grimshaw=2.3, kitsura=1.75, pip=1.3, seraph=2.0)
CLIPS = 'idle run jump fall dash basic_a basic_b basic_c cast_1 cast_2 cast_3 ult hit stun death victory'.split()
RANGE = dict(basic_a=(.4, .6), basic_b=(.4, .6), basic_c=(.4, .6), cast_1=(.5, .8), cast_2=(.5, .8), cast_3=(.5, .8), ult=(.9, 1.4), death=(1.2, 1.2), run=(.2, 1.))
CT = {5120: 'i1', 5121: 'u1', 5122: 'i2', 5123: 'u2', 5125: 'u4', 5126: 'f4'}
NC = dict(SCALAR=1, VEC2=2, VEC3=3, VEC4=4, MAT4=16)
WANT = dict(POSITION=('VEC3', 5126), NORMAL=('VEC3', 5126), COLOR_0=('VEC4', None), TEXCOORD_0=('VEC2', None), TEXCOORD_1=('VEC2', None), JOINTS_0=('VEC4', 5123), WEIGHTS_0=('VEC4', None))


def quat_mat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def check(hid):
    err, warn = [], []
    E = lambda c, m: None if c else err.append(m)
    raw = open(os.path.join(RT, 'hero_%s.glb' % hid), 'rb').read()
    magic, ver, total = struct.unpack_from('<III', raw)
    E(magic == 0x46546C67 and ver == 2 and total == len(raw), 'bad GLB header')
    jl, jt = struct.unpack_from('<II', raw, 12)
    g = json.loads(raw[20:20 + jl])
    bl, bt = struct.unpack_from('<II', raw, 20 + jl)
    E(jt == 0x4E4F534A and bt == 0x4E4942 and jl % 4 == 0 and bl % 4 == 0, 'bad chunks')
    blob = raw[28 + jl:28 + jl + bl]

    def acc(i):
        a = g['accessors'][i]
        v = g['bufferViews'][a['bufferView']]
        o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        n = NC[a['type']]
        d = np.dtype(CT[a['componentType']])
        E(o % d.itemsize == 0 and a.get('byteOffset', 0) + a['count'] * n * d.itemsize <= v['byteLength'], 'accessor %d out of range or misaligned' % i)
        x = np.frombuffer(blob, d, a['count'] * n, o).reshape(-1, n)
        if a.get('normalized'):
            return x / np.iinfo(d).max
        return x
    E(not g.get('textures') and not g.get('images'), 'has textures')
    E(not g.get('extensionsRequired'), 'requires extensions')
    E(len(g.get('skins', [])) == 1, 'needs exactly one skin')
    joints = g['skins'][0]['joints']
    nodes = g['nodes']
    names = [nodes[j]['name'] for j in joints]
    E(len(joints) <= 64, '%d bones' % len(joints))
    E('muzzle' in names, 'no muzzle bone')
    E(len(set(names)) == len(names), 'duplicate bone names')
    tris = verts = 0
    lo, hi = np.full(3, 9e9), np.full(3, -9e9)
    parts = []
    for p in [p for m in g['meshes'] for p in m['primitives']]:
        for k, (ty, ct) in WANT.items():
            if k not in p['attributes']:
                err.append('missing ' + k)
                continue
            a = g['accessors'][p['attributes'][k]]
            E(a['type'] == ty and (ct is None or a['componentType'] == ct), k + ' has the wrong type')
            E(a['componentType'] == 5126 or a.get('normalized') or k == 'JOINTS_0', k + ' integer but not normalized')
        A = {k: acc(p['attributes'][k]) for k in WANT}
        ix = acc(p['indices']).ravel()
        n = len(A['POSITION'])
        E(all(len(v) == n for v in A.values()) and ix.max() < n and len(ix) % 3 == 0, 'inconsistent counts')
        E(all(np.isfinite(v).all() for v in A.values()), 'non-finite vertex data')
        E(np.abs(np.linalg.norm(A['NORMAL'], axis=1) - 1).max() < 1e-3, 'normals not unit length')
        E(np.abs(A['WEIGHTS_0'].sum(1) - 1).max() < 5e-3, 'weights do not sum to 1')
        E(A['JOINTS_0'].max() < len(joints), 'joint index out of range')
        E(all(A[k].min() >= 0 and A[k].max() <= 1 for k in ('COLOR_0', 'TEXCOORD_0', 'TEXCOORD_1')), 'material data outside 0..1')
        E(A['TEXCOORD_1'][:, 1].max() > .5, 'no team-tint area')
        E(A['TEXCOORD_1'][:, 0].max() > .05, 'no emissive area')
        ao = A['COLOR_0'][:, 3]
        E(ao.std() > .05, 'ambient occlusion looks unbaked')
        tris += len(ix) // 3
        verts += n
        lo, hi = np.minimum(lo, A['POSITION'].min(0)), np.maximum(hi, A['POSITION'].max(0))
        parts.append(A)
    E(tris <= 18000, '%d triangles' % tris)
    H = HEIGHT[hid]
    E(-.03 < lo[1] < .03, 'feet at y=%.3f' % lo[1])
    E(.95 * H < hi[1] < 1.32 * H, 'height %.2f against design %.2f' % (hi[1], H))
    # facing +X: toes lead the ankles, and the hero's left hand is at -Z
    P = {}
    par = {c: i for i, nd in enumerate(nodes) for c in nd.get('children', [])}

    def world(i):
        t = np.array(nodes[i].get('translation', (0, 0, 0)), float)
        return t + (world(par[i]) if i in par else 0)
    for j, nm in zip(joints, names):
        P[nm] = world(j)
        E('rotation' not in nodes[j] and 'scale' not in nodes[j], 'bone %s has a rest rotation or scale' % nm)
    E(P['toe_l'][0] > P['foot_l'][0] and P['toe_l'][2] < 0 < P['toe_r'][2], 'not facing +X')
    ibm = acc(g['skins'][0]['inverseBindMatrices']).reshape(-1, 4, 4)
    E(np.abs(ibm[:, 3, :3] + np.array([P[n] for n in names])).max() < 1e-4, 'inverse bind matrices disagree with the rest pose')
    cl = {a['name']: a for a in g['animations']}
    E(sorted(cl) == sorted(CLIPS), 'clips: ' + ', '.join(sorted(set(CLIPS) ^ set(cl))))
    dur, keys, slip = {}, 0, None
    for nm, a in cl.items():
        T = 0
        tr = {}
        for ch in a['channels']:
            s = a['samplers'][ch['sampler']]
            t, v = acc(s['input']).ravel(), acc(s['output'])
            E(s.get('interpolation', 'LINEAR') == 'LINEAR', nm + ': not LINEAR')
            E(len(t) == len(v) and t[0] == 0 and (np.diff(t) > 0).all(), nm + ': bad key times')
            ia = g['accessors'][s['input']]
            E(np.float32(ia['max'][0]) == t[-1] and np.float32(ia['min'][0]) == t[0], nm + ': time min/max wrong')
            T = max(T, float(t[-1]))
            keys += len(t)
            path, node = ch['target']['path'], ch['target']['node']
            E(path in ('rotation', 'translation'), nm + ': unexpected ' + path)
            if path == 'rotation':
                E(np.abs(np.linalg.norm(v, axis=1) - 1).max() < 1e-3, nm + ': quaternion not unit')
                E((np.einsum('ij,ij->i', v[1:], v[:-1]) > 0).all(), nm + ': quaternion flips sign')
                if nm in ('idle', 'run', 'stun', 'fall'):
                    E(abs(abs(float(v[0] @ v[-1])) - 1) < 2e-3, '%s: %s does not loop' % (nm, nodes[node]['name']))
            tr[(node, path)] = (t, v)
        dur[nm] = T
        a, b = RANGE.get(nm, (.2, 4))
        E(a - .012 <= T <= b + .012, '%s lasts %.2f s' % (nm, T))
        if hid != 'seraph' and nm == 'run':       # planted feet must travel at -6.5 m/s
            def fk(i, x):
                t = np.array(nodes[i].get('translation', (0, 0, 0)), float)
                R = np.eye(3)
                if (i, 'translation') in tr:
                    tt, v = tr[(i, 'translation')]
                    t = np.array([np.interp(x, tt, v[:, k]) for k in range(3)])
                if (i, 'rotation') in tr:
                    tt, v = tr[(i, 'rotation')]
                    q = np.array([np.interp(x, tt, v[:, k]) for k in range(4)])
                    R = quat_mat(q / np.linalg.norm(q))
                if i in par:
                    R0, t0 = fk(par[i], x)
                    return R0 @ R, t0 + R0 @ t
                return R, t
            toe = joints[names.index('toe_r')]
            xs = np.linspace(0, T, 121)[:-1]
            q = np.array([fk(toe, x)[1] for x in xs])
            v = np.gradient(q[:, 0], xs)
            down = q[:, 1] < q[:, 1].min() + .018
            mid = down & np.roll(down, 3) & np.roll(down, -3)
            slip = float(np.median(v[mid])) if mid.any() else 0
            E(abs(slip + 6.5) < .7, 'run: planted foot moves at %.2f m/s, wanted -6.5' % slip)
    if len(raw) > 700 * 1024:
        warn.append('%d KB is over the 700 KB target' % (len(raw) // 1024))
    print('%-9s %5d KB %6d tris %6d verts %2d bones  h %.2f (design %.2f)  z %.2f..%.2f  run %.2f s%s  ult %.2f s  %d keys  %s' % (
        hid, len(raw) // 1024, tris, verts, len(joints), hi[1], H, lo[2], hi[2], dur.get('run', 0), '' if slip is None else ' foot %.1f m/s' % slip, dur.get('ult', 0), keys, 'OK' if not err else 'FAIL'))
    for m in sorted(set(err)):
        print('    ERROR', m)
    return bool(err), warn, len(raw)


if __name__ == '__main__':
    ids = sys.argv[1:] or list(HEIGHT)
    r = [check(h) for h in ids]
    w = [h for h, x in zip(ids, r) if x[1]]
    print('total %.2f MB' % (sum(x[2] for x in r) / 1048576), '| over 700 KB target:', ', '.join(w) or 'none')
    sys.exit(any(x[0] for x in r))
