import os
import wave
import numpy as np

SR = 44100
REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SFX_DIR = os.path.join(REPO_ROOT, "assets", "meowburg", "sfx")


def write_wav(filename, samples_float, peak_db=-3.5):
    os.makedirs(SFX_DIR, exist_ok=True)
    arr = np.asarray(samples_float, dtype=np.float32)
    peak = float(np.max(np.abs(arr))) if arr.size else 1.0
    if peak > 1e-6:
        target = 10.0 ** (peak_db / 20.0)
        arr = arr * (target / peak)
    pcm = np.clip(arr * 32767.0, -32767.0, 32767.0).astype(np.int16)
    out_path = os.path.join(SFX_DIR, filename)
    with wave.open(out_path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())
    print(f"Saved {out_path} ({len(pcm) / SR:.2f}s, {os.path.getsize(out_path)} bytes)")


def tone_chirp(dur, f0, f1, harm=0.25, vibrato_hz=0.0, vibrato_amt=0.0):
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False, dtype=np.float32)
    freq = np.linspace(f0, f1, len(t), dtype=np.float32)
    if vibrato_hz > 0.0:
        freq = freq * (1.0 + vibrato_amt * np.sin(2.0 * np.pi * vibrato_hz * t))
    phase = 2.0 * np.pi * np.cumsum(freq) / SR
    sig = np.sin(phase) + harm * np.sin(phase * 2.0) + (harm * 0.35) * np.sin(phase * 3.0)
    env = np.minimum(1.0, t / 0.015) * np.exp(-3.8 * (t / dur)) * np.minimum(1.0, (dur - t) / 0.025)
    return sig * env


def main():
    # 1. meow_purr.wav: warm rising-falling plush cat chirp + subtle purr
    t1 = np.linspace(0.0, 0.26, int(SR * 0.26), endpoint=False, dtype=np.float32)
    f_meow = 520.0 + 360.0 * np.sin(np.pi * (t1 / 0.26) ** 0.75)
    ph1 = 2.0 * np.pi * np.cumsum(f_meow) / SR
    meow = (np.sin(ph1) + 0.32 * np.sin(2.0 * ph1) + 0.10 * np.sin(3.0 * ph1))
    purr = 0.18 * np.sin(2.0 * np.pi * 28.0 * t1)
    env1 = np.minimum(1.0, t1 / 0.022) * np.minimum(1.0, (0.26 - t1) / 0.045) * (0.75 + purr)
    write_wav("meow_purr.wav", meow * env1, peak_db=-4.0)

    # 2. dog_yip.wav: playful Shiba/Fox plush double-yip
    y1 = tone_chirp(0.10, 420.0, 760.0, harm=0.28)
    gap = np.zeros(int(SR * 0.025), dtype=np.float32)
    y2 = tone_chirp(0.11, 480.0, 860.0, harm=0.26) * 0.88
    write_wav("dog_yip.wav", np.concatenate([y1, gap, y2]), peak_db=-4.0)

    # 3. mallet_bonk.wav: soft hollow toy wooden mallet thud + warm knock
    t3 = np.linspace(0.0, 0.16, int(SR * 0.16), endpoint=False, dtype=np.float32)
    f_bonk = 210.0 + 180.0 * np.exp(-t3 * 45.0)
    ph3 = 2.0 * np.pi * np.cumsum(f_bonk) / SR
    bonk = (np.sin(ph3) + 0.35 * np.sin(2.3 * ph3)) * np.exp(-t3 * 22.0) * np.minimum(1.0, t3 / 0.004)
    write_wav("mallet_bonk.wav", bonk, peak_db=-3.5)

    # 4. coin_ding.wav: cozy marimba/chime double-ding
    d1 = tone_chirp(0.12, 987.77, 987.77, harm=0.14)
    d2 = tone_chirp(0.24, 1318.51, 1318.51, harm=0.12)
    buf4 = np.zeros(int(SR * 0.34), dtype=np.float32)
    buf4[:len(d1)] += d1 * 0.85
    buf4[int(SR * 0.08):int(SR * 0.08) + len(d2)] += d2
    write_wav("coin_ding.wav", buf4, peak_db=-3.5)

    # 5. build_pop.wav: joyful 3-note ascending wooden xylophone pop
    notes = [(0.00, 523.25, 0.15), (0.09, 659.25, 0.16), (0.18, 783.99, 0.24)]
    buf5 = np.zeros(int(SR * 0.44), dtype=np.float32)
    for st, freq, dur in notes:
        s = tone_chirp(dur, freq, freq * 1.01, harm=0.16)
        idx = int(SR * st)
        buf5[idx:idx + len(s)] += s
    write_wav("build_pop.wav", buf5, peak_db=-3.0)

    # 6. ui_pop.wav: soft rounded bubble pop
    write_wav("ui_pop.wav", tone_chirp(0.09, 540.0, 920.0, harm=0.10), peak_db=-5.0)


if __name__ == "__main__":
    main()
