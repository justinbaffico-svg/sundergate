#!/usr/bin/env python3
"""Cuts, cleans and packs the recorded source material into web/audio/*.m4a plus web/audio/packs.json.

  python3 -I tools/audio_pack.py RAW_DIR [--sheet out.png]

RAW_DIR holds the untouched downloads listed in assets/audio/CREDITS.md, in any sub-folders (they are not in the repo).
Every pack starts with a one-sample click at 50 ms: the player finds it after decoding, so AAC encoder delay can never shift a cut.
Cut: name: (source stem, start s, length s, options). Options: hp, lp (Hz), a (keep this much before the onset), raw (no onset search), loop.
"""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, sosfiltfilt

SR = 32000
GRAVEL, STORM, BEAR, BONES, GUNS = 'Assorted_gravel_rock_and_stones', 'Storm_thunderbolts', 'YELLGrizzlyBearVocalizations20160520Android1', 'Bones_breaking_wood_fire_ice_crackling', 'Metal_legs_guns_and_gizmos'
CABINET, BISON, FIRE = 'Metal_cabinet_door_jarring', 'YELLMM8K2005914Bison', 'YELLMapleFire20160814T04ms3'
PACKS = {
  'impact': (96, {
    # struck iron vessels with real low end: the core of most heavy hits
    'boom1': ('metal_hit7', 0, 1.5, {}), 'boom2': ('metal_hit6', 0, 1.3, {}), 'boom3': ('metal_hit10', 0, 1.0, {}), 'boom4': ('metal_hit13', 0, 1.1, {}),
    'clang1': ('metal_hit1', 0, 1.1, {}), 'clang2': ('metal_hit3', 0, 1.1, {}), 'clang3': ('metal_hit5', 0, .9, {}),
    'brake1': ('BrakeDrum1_Hammer_v3_rr1_Mid', 0, .6, {}), 'brake2': ('BrakeDrum2_Hammer3_v3_rr1_Mid', 0, .55, {}),
    'drum1': ('bdrum3_fff_1', 0, 2.0, {}), 'drum2': ('bdrum_muted_fff_1', 0, .9, {}), 'drum3': ('EthnicLargeMallet_hit_ff_1', 0, .8, {}), 'drum4': ('HDrumL_HitMuted_v3_rr2_Sum', 0, .5, {}), 'drum5': ('EthnicLargeSticks_hit_fff_1', 0, .7, {}),
    'side': ('bdrum_special_sidehit', 0, .7, {}), 'cajon': ('Cajon_hit1_fff_rr1', 0, .3, {}), 'log': ('LogDrumLo_MedM_v3_rr1_Sum', 0, .5, {}), 'slap': ('slapstick_rr3', 0, .22, {}),
    'crack1': (STORM, 6.1, 2.9, {}), 'crack2': (STORM, 67.8, 2.6, {}), 'crack3': (STORM, 88.3, 2.2, {}), 'crack4': (STORM, 91.8, 2.2, {}), 'roll': (STORM, 35.1, 4.2, {'raw': 1}),
    'canyon': ('Explosions-LS100150', 3.5, 1.65, {}),
    'rub1': (GRAVEL, 16.6, 1.7, {'hp': 90}), 'rub2': (GRAVEL, 25.4, 2.0, {'hp': 90}), 'rub3': (GRAVEL, 42.2, 1.3, {'hp': 90}), 'rub4': (GRAVEL, 8.4, 1.0, {'hp': 90}), 'rub5': (GRAVEL, 43.9, 1.2, {'hp': 90}), 'rub6': (GRAVEL, 31.2, 1.0, {'hp': 90}),
    'stone2': (GRAVEL, 48.3, .4, {'hp': 80}), 'stone3': (GRAVEL, 14.3, .5, {'hp': 80}),
    'grind': ('Stone_age_mill', 3.0, 1.8, {'hp': 90, 'raw': 1}),
    'crunch1': (BONES, 24.3, .4, {'hp': 120}), 'crunch2': (BONES, 10.15, .25, {'hp': 120}), 'crunch3': (BONES, 43.1, 1.3, {'hp': 120}), 'twigs': (BONES, 38.0, 1.6, {'hp': 160, 'raw': 1}), 'splinter': ('Splinter_of_wood_falls_on_ground', .38, .45, {'hp': 200}),
    'glass1': ('glass_break5', 0, .55, {'hp': 150}), 'glass2': ('glass_break8', 0, .6, {'hp': 150}),
    'gate': (CABINET, 3.0, 1.2, {}), 'gate2': (CABINET, 11.4, 1.0, {}), 'latch': ('Rusty_metal_door_clasp', 14.5, .6, {'hp': 60}), 'lock1': ('Springlocked_cellar_door', 4.15, .45, {'hp': 60}), 'lock2': ('Springlocked_cellar_door', 6.55, .45, {'hp': 60}), 'thunk': ('Metal_drop_thump', .35, .55, {}), 'tool': ('Dropping_tool_from_desk', 1.25, .55, {'hp': 60}),
    'giz1': (GUNS, 1.05, .85, {'hp': 150}), 'giz2': (GUNS, 14.5, .5, {'hp': 150}), 'giz3': (GUNS, 33.65, .55, {'hp': 150}), 'giz4': (GUNS, 4.45, .5, {'hp': 150}), 'ratchet1': ('Ratchet1_Crank_rr1_Mid', 0, .22, {'hp': 200}), 'ratchet2': ('Ratchet2_Crank_v1_rr2_Mid', 0, .28, {'hp': 200}),
    'chain1': ('chain_grind', .08, .6, {'hp': 120}), 'chain2': ('chain_loop', .25, 1.5, {'hp': 100, 'raw': 1}),
  }),
  'texture': (84, {
    'fire': (FIRE, 21.0, 3.4, {'raw': 1}), 'embers': (FIRE, 40.0, 1.8, {'raw': 1, 'hp': 300}), 'sizzle': ('Water_vaporizing_on_hot_stones', .3, 1.6, {'raw': 1, 'hp': 250}), 'pfire': ('Pressurized_fire', .05, 1.7, {'raw': 1}),
    'steam': ('NorrisPorcelainBasinFumerole', 10, 2.6, {'raw': 1, 'hp': 60}), 'vent': ('NorrisBlackGrowler', 8, 2.8, {'raw': 1, 'hp': 30}), 'breath1': ('DragonsMouth', 53.2, 1.8, {'raw': 1, 'hp': 25}), 'breath2': ('DragonsMouth', 44.0, 1.5, {'raw': 1, 'hp': 25}),
    'mud1': ('FountainPaintPot', 12.2, 1.0, {'raw': 1, 'hp': 60}), 'mud2': ('FountainPaintPot', 16.1, .55, {'raw': 1, 'hp': 60}), 'mud3': ('FountainPaintPot', 23.3, .8, {'raw': 1, 'hp': 60}),
    'roar1': (BEAR, 66.4, 3.2, {'raw': 1, 'hp': 45}), 'roar2': (BEAR, 55.0, 2.2, {'raw': 1, 'hp': 60}), 'growl': (BEAR, 16.4, 3.2, {'raw': 1, 'hp': 35}), 'bison1': (BISON, 1.6, 1.3, {'raw': 1, 'hp': 60}),
    'buzz': ('Aggressive_electric_buzzing', 1.0, 1.2, {'raw': 1, 'hp': 40}),
    'scrape': ('gong_scrape_2', 0, 1.8, {}), 'tam': ('gong_hit_fff', 0, 3.4, {}), 'swell': ('susCymb1_cresc_2s', 0, 2.6, {'raw': 1}), 'cymscr': ('susCymb1_scrape_1', 0, 1.0, {}), 'bowed': ('BrakeDrum2_Bowed_rr1_Mid', .3, 2.0, {'raw': 1}),
    'didge': ('Didgeridoo1_Sus3_Main', 1.0, 2.8, {'raw': 1}), 'bark': ('Didgeridoo1_BarkDown2_Main', 0, 1.6, {}),
    'moan1': ('bassdrum_rub7', .2, 2.5, {'raw': 1}), 'moan2': ('bassdrum_rub10', .1, 2.9, {'raw': 1}), 'sand': ('OceanDrum_Sus_2_Mid', 1.8, 2.2, {'raw': 1}), 'ice': ('YellowstoneLakeSings', 1.0, 2.0, {'raw': 1, 'hp': 80}),
  }),
  'music': (80, {
    'cbE1': ('BKCtbss_SusNV_E0_v1_rr1', .1, 4.4, {'raw': 1}), 'cbAs1': ('BKCtbss_SusNV_As0_v1_rr1', .1, 4.2, {'raw': 1}), 'cbD2': ('BKCtbss_SusNV_D1_v1_rr1', .1, 4.4, {'raw': 1}),
    'vcG2': ('susvib_G1_v1_1', .1, 4.6, {'raw': 1}), 'vcD3': ('susvib_D2_v1_1', .1, 4.6, {'raw': 1}), 'vcA3': ('susvib_A2_v1_1', .1, 4.4, {'raw': 1}),
    'trE1': ('BKCtbss_Trem_E0_v2_rr1', .05, 3.4, {'raw': 1}), 'trC2': ('BKCtbss_Trem_C1_v2_rr1', .05, 3.4, {'raw': 1}),
    'spC2': ('spic_C1_v2_RR1', 0, .8, {}), 'spG2': ('spic_G1_v2_RR1', 0, .7, {}),
    'tuAs1': ('Tuba3_sus_As0_v3_rr1_Mid', .0, 2.6, {'raw': 1}), 'tuDs2': ('Tuba3_sus_Ds1_v3_rr1_Mid', .0, 2.4, {'raw': 1}), 'tbAs2': ('tenortbn_sus_As1_v3_1', 0, 2.6, {'raw': 1}), 'tbF3': ('tenortbn_sus_F2_v3_1', 0, 2.6, {'raw': 1}), 'hnD3': ('MOHorn_sus_D2_v3_1', 0, 2.6, {'raw': 1}),
    'timp': ('Timpani2_Roll_v5_rr1_Sum', .5, 3.2, {'raw': 1}),
  }),
}

def find(raw):
    files = {}
    for d, _, fs in os.walk(raw):
        for f in fs:
            stem = os.path.splitext(f)[0]
            if f.lower().endswith(('.wav', '.ogg', '.mp3', '.flac')): files.setdefault(stem, os.path.join(d, f))
    return files

def load(path, tmp):
    out = os.path.join(tmp, 'x.wav')
    subprocess.run(['ffmpeg', '-v', 'error', '-nostdin', '-y', '-protocol_whitelist', 'file', '-i', path, '-ac', '1', '-ar', str(SR), '-c:a', 'pcm_f32le', out], check=True)
    return wavfile.read(out)[1].astype(np.float64)

def cut(x, start, length, o):
    pad = int(.4 * SR); i = int(start * SR); a = max(0, i - pad); y = x[a:i + int((length + .5) * SR) + pad].copy(); off = i - a
    y -= y.mean()
    for key, kind in (('hp', 'highpass'), ('lp', 'lowpass')):
        if o.get(key): y = sosfiltfilt(butter(2, o[key], kind, fs=SR, output='sos'), y)
    y = y[off:]
    if not o.get('raw'):                                   # begin 2 ms before the real transient
        e = np.abs(y[:int(.45 * SR)]); on = int(np.argmax(e > e.max() * .16)); y = y[max(0, on - 64):]
    y = y[:int(length * SR)]; n = len(y); fi = 320 if o.get('raw') else 24; fo = min(int(.25 * SR), n // 3)
    y[:fi] *= np.linspace(0, 1, fi); y[-fo:] *= np.cos(np.linspace(0, np.pi / 2, fo)) ** 2
    return y / np.abs(y).max() * .89

def main():
    raw = sys.argv[1]; files = find(raw); root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); index = {}; cuts = {}; total = 0
    with tempfile.TemporaryDirectory() as tmp:
        cache = {}
        for pack, (kbps, table) in PACKS.items():
            head = np.zeros(int(.12 * SR)); head[int(.05 * SR)] = .95; parts = [head]; at = len(head); items = {}
            for name, (src, start, length, o) in table.items():
                if src not in cache: cache[src] = load(files[src], tmp)
                y = cut(cache[src], start, length, o); cuts[name] = y; items[name] = [round(at / SR, 5), round(len(y) / SR, 5)]; parts += [y, np.zeros(int(.04 * SR))]; at += len(y) + int(.04 * SR)
            parts.append(np.zeros(int(.1 * SR))); wav = os.path.join(tmp, pack + '.wav'); wavfile.write(wav, SR, np.concatenate(parts).astype(np.float32))
            dst = os.path.join(root, 'web/audio', pack + '.m4a')
            subprocess.run(['ffmpeg', '-v', 'error', '-nostdin', '-y', '-i', wav, '-c:a', 'aac', '-b:a', f'{kbps}k', '-map_metadata', '-1', '-movflags', '+faststart', dst], check=True)
            size = os.path.getsize(dst); total += size; index[pack] = {'file': pack + '.m4a', 'sync': .05, 'cuts': items}; print(f'{pack}: {len(items)} cuts, {at / SR:.1f} s, {size / 1000:.0f} KB')
    json.dump(index, open(os.path.join(root, 'web/audio/packs.json'), 'w'), separators=(',', ':')); print(f'total {total / 1e6:.2f} MB')
    if '--sheet' in sys.argv:
        import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt; from scipy.signal import spectrogram
        fig, ax = plt.subplots(-(-len(cuts) // 10), 10, figsize=(24, -(-len(cuts) // 10) * 1.9)); [a.axis('off') for a in ax.flat]
        for a, (n, x) in zip(ax.flat, cuts.items()):
            f, t, s = spectrogram(x, SR, nperseg=512, noverlap=384); a.pcolormesh(t, np.maximum(f, 20), 10 * np.log10(s + 1e-12), vmin=-95, vmax=-25, cmap='magma', shading='nearest'); a.set_yscale('log'); a.set_ylim(40, 16000); a.set_title(f'{n} {len(x) / SR:.2f}s', fontsize=8)
        plt.tight_layout(pad=.2); plt.savefig(sys.argv[sys.argv.index('--sheet') + 1], dpi=80)
main()
