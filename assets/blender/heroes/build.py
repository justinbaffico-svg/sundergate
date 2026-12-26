"""Build hero GLBs: blender -b --factory-startup -P build.py -- <id> [...] | all   (or ./build_all.sh)"""
import importlib
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import numpy as np  # noqa: E402
from sgkit import anim, glb  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, '../../runtime'))
IDS = 'brakka nyx cinder9 odessa thorne volta grimshaw kitsura pip seraph'.split()


def skin_z(mesh, R, P, bind, sel):
    ji, jw, V = mesh['ji'][sel], mesh['jw'][sel], mesh['pos'][sel]
    Rz = np.array([r[2] for r in R])
    tz = np.array([p[2] for p in P]) - np.einsum('ij,ij->i', Rz, bind)
    return (jw * (np.einsum('nkj,nj->nk', Rz[ji], V) + tz[ji])).sum(1).min()


def bake(rig, mesh, clip, stance):
    t, poses = clip.frames(stance)
    ex = clip.extra or getattr(rig, 'extra', None)
    fr = [rig.solve(p, ex(clip, x, x / clip.dur, p) if ex else None) for x, p in zip(t, poses)]
    bind = np.array(rig.pos)
    if clip.clamp:
        cb = [i for i, n in enumerate(rig.names) if any(n in c['names'] for c in rig.chains) or n in getattr(rig, 'noclamp', ()) or n[:-2] == 'hand']       # blades and staffs may bite the ground
        if clip.settle:      # limp arms may sink a little instead of propping the body up
            cb += [i for i, n in enumerate(rig.names) if n[:-2] in ('forearm', 'hand')]
        w = (mesh['jw'] * ~np.isin(mesh['ji'], cb)).sum(1)
        sel = np.where(w > .6)[0]
        sel = sel[::3]
        lo = np.array([skin_z(mesh, R, P, bind, sel) for R, P in fr])
        up = np.maximum(-lo - .012, 0)
        if clip.settle:
            up = up + np.where(lo > 0, -lo, 0) * np.clip((t / clip.dur - .35) / .25, 0, 1) ** 2
        if len(up) > 6:
            k = np.array([1, 2, 1]) / 4
            up = np.maximum(up, np.convolve(np.pad(up, 1, 'edge'), k, 'valid'))
        for (R, P), u in zip(fr, up):
            for i in range(1, len(P)):
                P[i] = P[i] + [0, 0, u]
    wind = clip.wind or (lambda t: (0, 0, 0))
    if rig.chains:
        if clip.loop:
            rig.simulate(fr[:-1], clip.fps, True, wind)
            fr[-1] = ([r for r in fr[0][0]], [p for p in fr[0][1]])
        else:
            rig.simulate(fr, clip.fps, False, wind)
    C = glb.C
    n = len(rig.names)
    chained = {rig.idx(m) for c in rig.chains for m in c['names']}
    tracks = []
    Rl = np.empty((len(fr), n, 4))
    Pl = np.empty((len(fr), n, 3))
    for f, (R, P) in enumerate(fr):
        for i in range(n):
            j = rig.parent[i]
            r = R[i] if j < 0 else R[j].T @ R[i]
            p = P[i] if j < 0 else R[j].T @ (P[i] - P[j])
            Rl[f, i] = anim.quat(C @ r @ C.T)
            Pl[f, i] = C @ p
    rest = np.array([(C @ (rig.pos[i] - (rig.pos[rig.parent[i]] if rig.parent[i] >= 0 else 0))) for i in range(n)])
    ends = [0, len(t) - 1]
    for i in range(n):
        q = Rl[:, i]
        for f in range(1, len(q)):
            if q[f] @ q[f - 1] < 0:
                q[f] = -q[f]
        if np.abs(np.abs(q[:, 3]) - 1).max() > 1e-6 or i == 1:
            k = anim.reduce_keys(t, q, .05 if i in chained else .008 if rig.names[i].startswith(('hips', 'thigh', 'shin', 'foot')) else .02, True)
            k = ends if len(k) == 2 else k
            tracks.append((i, 'rotation', t[k], q[k]))
        p = Pl[:, i]
        if np.abs(p - rest[i]).max() > 8e-4:
            k = anim.reduce_keys(t, p, .004, False)
            tracks.append((i, 'translation', t[k], p[k]))
    return tracks, float(t[-1])


def build(hid):
    t0 = time.time()
    mod = importlib.import_module('roster.' + hid)
    model, clips, stance = mod.build()
    rig = model.rig
    if 'muzzle' not in rig.names:
        raise SystemExit(hid + ': no muzzle bone')
    fast = '--fast' in sys.argv
    mesh = model.finish(ao_rays=16 if fast else 56, **getattr(mod, 'FINISH', {}))
    only = [a[7:].split(',') for a in sys.argv if a.startswith('--only=')]
    out = {}
    for cn in anim.CLIPS:
        if only and cn not in only[0]:
            continue
        out[cn] = bake(rig, mesh, clips[cn], clips[cn].__dict__.get('stance') or stance)
    size, parts = glb.write(os.path.join(OUT, 'hero_%s.glb' % hid), hid, rig, mesh, out)
    print('BUILT %-9s %6d tris %6d verts %2d bones %4d KB (mesh %d, anim %d, json %d) h=%.2f  %.0fs' % (
        hid, len(mesh['idx']), len(mesh['pos']), len(rig.names), size // 1024, parts['mesh'] // 1024, parts['anim'] // 1024, parts['json'] // 1024, mesh['pos'][:, 2].max(), time.time() - t0))
    print('  ', model.report())
    if '--notes' in sys.argv:
        print('\n'.join('    ' + n for n in model.notes))


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    ids = [a for a in sys.argv[sys.argv.index('--') + 1:] if not a.startswith('--')]
    for h in (IDS if ids == ['all'] else ids):
        build(h)
