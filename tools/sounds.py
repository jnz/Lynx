#!/usr/bin/env python3
"""
Creates game/baselynx/sound from free recordings (CC0 or own ones).
Where they come from is written in game/baselynx/sound/sources.txt.

  python3 tools/sounds.py <directory with the unpacked downloads> game/baselynx/sound [name ...]

Needs numpy and ffmpeg.
"""
import os
import subprocess
import sys
import numpy as np

SR = 44100
MOSIN = 'gunshots/sounds/mosin.wav'
RIFLE_RELOAD = 'assaultriflereload1_0.wav'
RELOAD = 'gunreload1.wav'
PUMP = 'shotguncock_0.wav'
GLOCK = 'glock17.wav' # own recording of a replica
GUN = 'guns/%s.ogg'
AIR = 'fs_393901.mp3'
ZOMBIE = 'zombies/zombies/zombie-%i.wav'
SPLAT = 'squish8/impsplat/impactsplat0%i.mp3.flac'
HIT = 'impact/qubodupImpact/qubodupImpact%s.flac'
STEP = 'steps/Fantozzi-footsteps/flac/Fantozzi-Stone%s.flac'
GLASS = 'iface/Audio/glass_00%i.ogg'
UI = 'iface/Audio/%s.ogg'
GRUNT = 'grunts.wav'

source = ''
cache = {}


def load(name):
    if name not in cache:
        raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', os.path.join(source, name), '-f', 'f32le',
                              '-ac', '1', '-ar', str(SR), '-'], check=True, capture_output=True).stdout
        cache[name] = np.frombuffer(raw, np.float32).astype(float)
    return cache[name]


def cut(name, start=0.0, end=None, pitch=1.0, low=0, high=0, gain=1.0, at=0.0, fade=0.3, attack=0.002):
    """Part of a recording [s] with a peak of gain, that starts at the time at.
    low/high: only the frequencies between them. fade: part of the length."""
    x = load(name)
    x = x[int(start*SR):int(end*SR) if end else len(x)]
    if pitch != 1.0:
        x = np.interp(np.arange(0, len(x) - 1, pitch), np.arange(len(x)), x)
    if low or high:
        f = np.fft.rfftfreq(2*len(x), 1/SR)
        g = np.ones(len(f))
        if low:
            g *= 1/np.sqrt(1 + (low/np.maximum(f, 1.0))**4)
        if high:
            g *= 1/np.sqrt(1 + (f/high)**4)
        x = np.fft.irfft(np.fft.rfft(x, 2*len(x))*g)[:len(x)]
    x = x*gain/np.abs(x).max()
    n = max(int(attack*SR), 1)
    x[:n] *= np.linspace(0, 1, n)
    n = max(int(fade*len(x)), 1)
    x[-n:] *= np.linspace(1, 0, n)**2
    return np.concatenate([np.zeros(int(at*SR)), x])


def mix(*parts):
    out = np.zeros(max(len(p) for p in parts))
    for p in parts:
        out[:len(p)] += p
    return out


def fire(length):
    """A burning floor, made without a recording: low noise and crackling"""
    rnd = np.random.default_rng(3)
    n = int(length*SR)
    f = np.fft.rfftfreq(n, 1/SR)
    def noise(low, high):
        x = np.fft.irfft(np.fft.rfft(rnd.normal(size=n))/np.sqrt(1 + (f/high)**4)/np.sqrt(1 + (low/np.maximum(f, 1.0))**4), n)
        return x/np.abs(x).max()
    t = np.arange(n)/SR
    slow = np.interp(t, np.arange(0, length + 0.2, 0.12), rnd.uniform(0.5, 1.0, len(np.arange(0, length + 0.2, 0.12))))
    x = 0.8*noise(60, 260)*slow + 0.12*noise(700, 2500)*slow
    for start in rnd.uniform(0, length - 0.05, int(24*length)): # crackling
        m = int(rnd.uniform(0.002, 0.012)*SR)
        pop = rnd.normal(size=m)*np.exp(-np.linspace(0, 6, m))*rnd.uniform(0.05, 1.0)**2*0.5
        x[int(start*SR):int(start*SR) + m] += pop
    return x*np.minimum(1, t/0.15)*np.minimum(1, (length - t)/1.5)


def rain(length):
    """Rain on a street, made without a recording. The end fits to the start, it is played in a loop"""
    rnd = np.random.default_rng(11)
    n = int(length*SR)
    f = np.fft.rfftfreq(n, 1/SR)
    def noise(low, high):
        x = np.fft.irfft(np.fft.rfft(rnd.normal(size=n))/np.sqrt(1 + (f/high)**4)/np.sqrt(1 + (low/np.maximum(f, 1.0))**4), n)
        return x/x.std()
    t = np.arange(n)/n
    slow = 1 + 0.10*np.sin(2*np.pi*(2*t + 0.3)) + 0.07*np.sin(2*np.pi*(5*t + 0.7))
    x = (0.55*noise(1200, 6500) + 0.40*noise(350, 1500) + 0.12*noise(90, 300))*slow
    # Single drops next to us: a short tick, and sometimes the sound of a bubble in a puddle
    for start in rnd.integers(0, n, int(150*length)):
        m = int(rnd.uniform(0.001, 0.004)*SR)
        drop = rnd.normal(size=m)*np.exp(-np.linspace(0, 6, m))*rnd.uniform(0.2, 1.0)**3*4.0
        x[(start + np.arange(m)) % n] += drop
    for start in rnd.integers(0, n, int(14*length)):
        m = int(rnd.uniform(0.010, 0.030)*SR)
        s = np.arange(m)/SR
        pitch = rnd.uniform(900, 2600)
        drop = np.sin(2*np.pi*(pitch*s + 6000*s*s))*np.exp(-np.linspace(0, 6, m))*np.minimum(1, s/0.001)*rnd.uniform(0.1, 1.0)**2*1.5
        x[(start + np.arange(m)) % n] += drop
    return x


def thunder(length):
    """Thunder some streets away, made without a recording. A lightning is some kilometers long and
    crooked, so the noise of its parts arrives one after another. The far ones are dull"""
    rnd = np.random.default_rng(21)
    n = int(length*SR)
    f = np.fft.rfftfreq(n, 1/SR)
    white = np.fft.rfft(rnd.normal(size=n))
    def noise(low, high):
        x = np.fft.irfft(white/np.sqrt(1 + (f/high)**4)/np.sqrt(1 + (low/np.maximum(f, 1.0))**4), n)
        return x/x.std()
    t = np.arange(n)/SR
    def claps(count, spread, short, long):
        x = np.zeros(n)
        for i in range(count):
            start = 0.05 + rnd.exponential(spread)
            s = np.maximum(t - start, 0.0)
            size = rnd.uniform(0.4, 1.0)*np.exp(-0.45*start)
            x += size*np.minimum(1.0, s/0.03)*np.exp(-s/rnd.uniform(short, long))
        return x
    x = 1.0*noise(28, 110)*claps(16, 1.7, 0.35, 1.0) + 0.42*noise(90, 420)*claps(14, 0.9, 0.12, 0.45) + \
        0.10*noise(400, 1800)*claps(7, 0.25, 0.05, 0.16)
    return x*np.minimum(1, t/0.02)*np.minimum(1, (length - t)/2.5)


def firerain():
    """The rain puts the fire out: it is shorter and hisses"""
    x = fire(4.3)
    rnd = np.random.default_rng(13)
    n = len(x)
    f = np.fft.rfftfreq(n, 1/SR)
    hiss = np.fft.irfft(np.fft.rfft(rnd.normal(size=n))/np.sqrt(1 + (2500/np.maximum(f, 1.0))**4)/np.sqrt(1 + (f/9000)**4), n)
    t = np.arange(n)/SR
    level = 0.25*np.minimum(1, t/0.3) + np.exp(-((t - 3.2)/0.55)**2)
    level *= np.interp(t, np.arange(0, 4.6, 0.09), rnd.uniform(0.5, 1.0, len(np.arange(0, 4.6, 0.09))))
    return x + 0.10*hiss/hiss.std()*level*np.minimum(1, (4.3 - t)/0.5)


def crack():
    """A dry crack, made without a recording: a few very short snaps"""
    rnd = np.random.default_rng(5)
    x = np.zeros(int(0.09*SR))
    for start, gain, length in ((0.0, 1.0, 0.007), (0.009, 0.7, 0.005), (0.016, 0.45, 0.010), (0.034, 0.2, 0.006)):
        t = np.arange(int(length*SR))/SR
        snap = (rnd.normal(size=len(t))*0.4 + np.sin(2*np.pi*1900*t))*np.exp(-t*5/length)
        x[int(start*SR):int(start*SR) + len(t)] += gain*snap
    return x/np.abs(x).max()


def flare(length):
    """Burning magnesium, made without a recording: hiss, crackle, and it goes out at the end"""
    rnd = np.random.default_rng(11); n = int(length*SR); t = np.arange(n)/SR
    f = np.fft.rfftfreq(n, 1/SR)
    hiss = np.fft.irfft(np.fft.rfft(rnd.normal(size=n))*np.exp(-(np.log(np.maximum(f, 1)/3800)/.75)**2), n)
    low = np.fft.irfft(np.fft.rfft(rnd.normal(size=n))*np.exp(-(np.log(np.maximum(f, 1)/420)/.5)**2), n)
    slow = np.interp(t, np.arange(0, length + .1, .05), rnd.uniform(.75, 1.0, int(length/.05) + 3)[:len(np.arange(0, length + .1, .05))])
    x = (hiss/hiss.std() + .5*low/low.std())*slow*.2
    for p in rnd.integers(0, n - 2000, int(length*9)): # sparks
        k = rnd.integers(200, 900); x[p:p+k] += rnd.normal(size=k)*np.exp(-np.arange(k)*6/k)*rnd.uniform(.2, .7)
    return x*np.minimum(1, t/.05)*np.minimum(1, (length - t)/1.6)**1.3


def defib(length=1.45):
    """The capacitor is charged: a tone that gets higher"""
    t = np.arange(int(length*SR))/SR; p = np.minimum(t/1.15, 1)
    phase = 2*np.pi*np.cumsum(520 + 1500*p**1.6)/SR
    x = (np.sin(phase) + .3*np.sin(2*phase) + .12*np.sin(3*phase))*(.25 + .5*p)
    beep = (t > 1.18)*(np.sin(2*np.pi*2350*t)*(np.sin(2*np.pi*11*t) > 0))
    return (x*(t < 1.18) + .5*beep)*np.minimum(1, t/.04)*np.minimum(1, (length - t)/.03)


def shock():
    """The discharge: a deep thump and a short electric buzz"""
    rnd = np.random.default_rng(3); t = np.arange(int(.55*SR))/SR
    thump = np.sin(2*np.pi*(62*t + 3.2*(1 - np.exp(-t*30))))*np.exp(-t*11)
    buzz = np.sign(np.sin(2*np.pi*100*t))*rnd.normal(size=len(t))*np.exp(-t*24)
    snap = rnd.normal(size=len(t))*np.exp(-t*350)
    return thump + .22*buzz + .5*snap


def sample():
    """The box of a virus sample: two quiet beeps of a cheap buzzer"""
    t = np.arange(int(0.55*SR))/SR
    x = np.zeros(len(t))
    for start, pitch in ((0.0, 1720.0), (0.16, 2060.0)):
        s = t - start
        envelope = np.clip(s/0.004, 0, 1)*np.clip((0.085 - s)/0.012, 0, 1) + 0.10*np.exp(-np.maximum(s, 0)*22)*(s > 0)
        x += envelope*(np.sin(2*np.pi*pitch*s) + 0.22*np.sin(2*np.pi*3*pitch*s + 0.4))
    return x/np.abs(x).max()


def pills():
    """A plastic bottle: the pills rattle two times, then the cap"""
    rng = np.random.default_rng(12)
    t = np.arange(int(0.75*SR))/SR
    x = np.zeros(len(t))
    for start, count in ((0.0, 16), (0.17, 20)):
        for at in start + 0.11*rng.beta(1.6, 2.2, count):
            s = np.maximum(t - at, 0)
            f = rng.uniform(1900, 4300)
            x += rng.uniform(0.3, 1.0)*(t >= at)*(np.sin(2*np.pi*f*s)*np.exp(-s*330) + 0.5*np.sin(2*np.pi*rng.uniform(750, 1000)*s)*np.exp(-s*130))
    s = np.maximum(t - 0.42, 0)
    x += 2.2*(t >= 0.42)*(np.sin(2*np.pi*1250*s) + 0.6*np.sin(2*np.pi*2900*s))*np.exp(-s*190)
    return x/np.abs(x).max()


def loudness(x):
    """The loudest 50 ms"""
    n = SR//20
    return max(np.sqrt((x[i:i+n]**2).mean()) for i in range(0, max(len(x) - n, 1), n//4))


def sounds():
    """name: (samples, loudness)"""
    out = {}
    w = 'weapon/'
    # Shots
    pump = cut(PUMP, 0.03, 0.45, at=0.38, gain=0.22)
    out[w+'pistol'] = cut(GUN % 'glock17', attack=0.0005), 0.30
    out[w+'mp5'] = cut(GUN % 'mp5_einzelschuss_450', attack=0.0005), 0.27
    out[w+'shotgun'] = mix(cut(GUN % 'shotgun', attack=0.0005), pump), 0.38
    out[w+'double'] = cut(GUN % 'double_shotgun', attack=0.0005), 0.34
    # The bolt fits to the animation: open 0.52 s, back 0.76 s, closed 1.02 s
    out[w+'sniper'] = mix(cut(GUN % 'sniper', attack=0.0005), cut(GUN % 'sniper_nachladen_2', at=0.23, gain=0.30)), 0.36
    # Open 0.56 s, back 0.82 s, closed 1.14 s. The clip is on the rifle at 1.54 s, empty at 2.04 s
    out[w+'k98'] = mix(cut(GUN % 'k98_schuss_544', attack=0.0005), cut(GUN % 'k98_durchladen', at=0.50, gain=0.30)), 0.36
    out[w+'rocket'] = mix(cut('bangs/cannon_04.ogg', pitch=0.8, high=2500, gain=0.8),
                          cut(AIR, 0.08, 0.95, pitch=0.55, high=2600, gain=0.7, fade=0.8)), 0.30
    out[w+'grenade'] = mix(cut('bangs/cannon_02.ogg', pitch=1.15, high=1500, gain=0.9), cut(AIR, 0.08, 0.60, pitch=0.75, high=1800, gain=0.45, fade=0.8)), 0.30
    # Reload: old magazine out, new magazine in
    # The magazine touches the grip, slides in and locks 0.25 s later
    out[w+'pistol_out'] = cut(GLOCK, 32.575, 33.15, low=150), 0.10
    out[w+'pistol_in'] = cut(GLOCK, 66.05, 66.62, low=120), 0.15
    out[w+'pistol_slide'] = cut(GLOCK, 55.175, 55.50, low=120), 0.17
    # The old magazine comes out, the new one locks at 0.68 s; the handle hits at 0.02 s
    out[w+'mp5_out'] = cut(GUN % 'mp5_magazin', 0.06, 0.40), 0.10
    out[w+'mp5_in'] = cut(GUN % 'mp5_magazin', 0.665), 0.15
    out[w+'mp5_cock'] = cut(MOSIN, 2.50, 2.90, pitch=1.2, low=300), 0.10
    out[w+'mp5_slap'] = cut(GUN % 'mp5_verschluss', attack=0.0005), 0.17
    out[w+'shotgun_in'] = cut(GUN % 'shotgun_reload_single'), 0.12
    out[w+'double_out'] = cut(RELOAD, 0.66, 1.1, pitch=0.7), 0.10
    out[w+'double_in'] = cut(RELOAD, 1.24, 1.57, pitch=0.75), 0.14
    out[w+'sniper_out'] = cut(GUN % 'sniper_nachladen_1', 0.0, 0.60), 0.10
    out[w+'sniper_in'] = cut(GUN % 'sniper_nachladen_1', 0.75, 1.32), 0.12
    out[w+'k98_out'] = cut(GUN % 'k98_durchladen', 0.0, 0.52), 0.10
    out[w+'k98_clip'] = mix(cut(GUN % 'k98_clip_mit_ansetzen', 0.23, 0.34, gain=0.5), cut(GUN % 'k98_clip_mit_ansetzen', 0.84, at=0.18)), 0.11
    out[w+'k98_in'] = cut(GUN % 'k98_durchladen', 0.55), 0.12
    out[w+'rocket_out'] = cut(HIT % 'Metal', pitch=0.7, high=3000), 0.09
    out[w+'rocket_in'] = mix(cut(HIT % 'Wood', pitch=0.6), cut(RELOAD, 1.24, 1.57, pitch=0.6, at=0.18, gain=0.8)), 0.13
    out[w+'grenade_out'] = mix(cut(RELOAD, 0.66, 1.1, pitch=0.62), cut(GLASS % 1, pitch=0.45, high=2500, gain=0.25, at=0.22)), 0.11
    out[w+'grenade_in'] = mix(cut(HIT % 'Wood', pitch=0.75), cut(RELOAD, 0.05, 0.3, pitch=0.6, at=0.05, gain=0.8)), 0.11
    out[w+'grenade_close'] = mix(cut(RELOAD, 1.24, 1.57, pitch=0.62), cut(HIT % 'Metal', pitch=0.8, high=3000, gain=0.4)), 0.15
    # Impacts
    for i, pitch in enumerate((1.0, 1.25, 1.5, 0.85)):
        out['impact%i' % (i+1)] = mix(cut(HIT % 'Stone', pitch=pitch, fade=0.8),
                                      cut(HIT % 'Metal', pitch=pitch*0.9, gain=0.12, fade=0.9)), 0.13
    out['explosion1'] = mix(cut('chunky.mp3', 0, 3.2, fade=0.7), cut('bangs/cannon_02.ogg', pitch=0.6, high=1800, gain=0.6)), 0.40
    out['explosion2'] = mix(cut('chunky.mp3', 0, 3.2, pitch=1.15, fade=0.7), cut('bangs/bang_10.ogg', pitch=0.6, high=1800, gain=0.7)), 0.40
    # Grenade and Molotov cocktail
    out['throw'] = cut(AIR, 0.08, 0.55, pitch=0.8, low=300, high=1800, fade=0.7, attack=0.08), 0.08
    for i, pitch in enumerate((1.5, 1.8)):
        out['bounce%i' % (i+1)] = mix(cut(HIT % 'Metal', pitch=pitch, low=500, gain=0.6, fade=0.9),
                                      cut(HIT % 'Stone', pitch=pitch, gain=0.7, fade=0.8)), 0.10
    out['molotov'] = mix(cut(GLASS % 1, pitch=0.8), cut(GLASS % 3, pitch=1.1, at=0.02), cut(GLASS % 5, pitch=0.9, at=0.07, gain=0.8),
                         cut(HIT % 'Stone', pitch=1.3, gain=0.5), cut(AIR, 0.08, 0.95, pitch=0.5, high=900, gain=0.9, at=0.08, fade=0.8, attack=0.10)), 0.24
    out['fire'] = fire(7.4), 0.12
    out['flare'] = flare(7.6), 0.09
    out['defib'] = defib(), 0.06
    out['shock'] = shock(), 0.26
    out['sample'] = sample(), 0.06
    out['pills'] = pills(), 0.10
    out['firerain'] = firerain(), 0.12
    out['rain'] = rain(9.0), 0.06
    out['thunder'] = thunder(8.5), 0.16
    for i, (a, b) in enumerate(((1, 5), (6, 3), (2, 4))):
        out['gib%i' % (i+1)] = mix(cut(SPLAT % a), cut(SPLAT % b, 0, 0.9, pitch=0.85, gain=0.7)), 0.26
    out['flesh1'] = mix(cut(HIT % 'Meat01'), cut('squish1.mp3', gain=0.4)), 0.14
    out['flesh2'] = mix(cut(HIT % 'Meat02'), cut('squish2.mp3', gain=0.4)), 0.14
    out['flesh3'] = mix(cut(HIT % 'Meat02', pitch=1.2), cut('squish3.mp3', gain=0.4)), 0.14
    # Zombies
    for name, level, numbers in (('hit', 0.17, (5, 11, 13, 24, 6)), ('attack', 0.22, (12, 19, 9, 4)),
                                 ('die', 0.21, (16, 17, 18, 21)), ('startle', 0.20, (1, 8, 20, 23))):
        for i, n in enumerate(numbers):
            out['zombie%s%i' % (name, i+1)] = cut(ZOMBIE % n, fade=0.15), level
    idle = [cut(ZOMBIE % n, pitch=0.85, fade=0.2) for n in (2, 10, 14, 15)]
    idle += [cut('moans.ogg', a, b, fade=0.15, attack=0.02) for a, b in ((0.2, 2.8), (3.6, 6.2), (6.6, 8.9), (9.3, 11.25))]
    for i, x in enumerate(idle):
        out['zombieidle%i' % (i+1)] = x, 0.15
    # Players
    for i, foot in enumerate(('L1', 'R1', 'L2', 'R2', 'L3', 'R3')):
        out['step%i' % (i+1)] = cut(STEP % foot), 0.12
    out['land'] = mix(cut(STEP % 'L1', pitch=0.75), cut(STEP % 'R1', pitch=0.7, at=0.03),
                      cut(HIT % 'Stone', pitch=0.6, high=500, gain=0.7)), 0.2
    for i, (a, b) in enumerate(((6.93, 7.36), (29.84, 30.30), (8.35, 9.1), (38.8, 39.45))):
        out['pain%i' % (i+1)] = cut(GRUNT, a, b, fade=0.2, low=90), 0.18
    out['death'] = cut(GRUNT, 35.95, 37.25, fade=0.2, low=90), 0.22
    out['ammo'] = mix(cut(RIFLE_RELOAD, 1.02, 1.5, pitch=0.8), cut(RELOAD, 0.05, 0.3, pitch=0.9, at=0.10, gain=0.7)), 0.13
    out['medkit'] = mix(cut(PUMP, 0.03, 0.22, pitch=1.5, low=500, gain=0.5), cut(AIR, 0.08, 0.95, pitch=1.3, low=700, gain=0.8, at=0.10, fade=0.8, attack=0.05)), 0.10
    out['draw'] = cut(RIFLE_RELOAD, 0.12, 0.45, pitch=1.15), 0.09
    # HUD
    out['zoom'] = cut(UI % 'switch_002'), 0.07
    out['hit'] = cut(UI % 'tick_002'), 0.10
    out['headshot'] = mix(crack(), cut(HIT % 'Wood', pitch=1.7, low=300, gain=0.7, fade=0.8), cut(HIT % 'Meat01', pitch=1.3, gain=0.3)), 0.18
    out['wave'] = mix(cut(UI % 'bong_001', pitch=0.35), cut(ZOMBIE % 17, pitch=0.55, gain=0.7, at=0.15)), 0.22
    out['survived'] = cut(UI % 'confirmation_002', pitch=0.75), 0.14
    out['gameover'] = mix(cut(UI % 'bong_001', pitch=0.22), cut('moans.ogg', 0.2, 2.8, pitch=0.6, gain=0.8, at=0.3)), 0.22
    # Menu
    for name, src in (('move', 'tick_001'), ('select', 'select_001'), ('back', 'back_001'), ('change', 'click_001')):
        out['menu/' + name] = cut(UI % src), 0.09
    return out


def main():
    global source
    source, dest = sys.argv[1:3]
    for name, (x, level) in sounds().items():
        if sys.argv[3:] and name not in sys.argv[3:]:
            continue
        x = x*level/loudness(x)
        x = np.where(np.abs(x) > 0.6, np.sign(x)*(0.6 + 0.35*np.tanh((np.abs(x) - 0.6)/0.35)), x) # soft limiter
        path = os.path.join(dest, name + '.ogg')
        os.makedirs(os.path.dirname(path), exist_ok=True)
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-i', '-',
                        '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact',
                        '-c:a', 'libvorbis', '-q:a', '5', path], input=x.astype(np.float32).tobytes(), check=True)
        print('%-20s %5.2f s  peak %.2f  loudness %.2f' % (name, len(x)/SR, np.abs(x).max(), loudness(x)))


if __name__ == '__main__':
    main()
