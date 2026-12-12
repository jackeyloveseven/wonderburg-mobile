#!/usr/bin/env python
# -*- coding: utf-8 -*-
r"""v2.0.0 Mission 3 —— 程序化环境音床（6 种天气，严格无缝循环）

为什么是这些规格（第 1 步只读确认的惯例，详见报告）：
  * 采样率 44100 Hz：src/sexy/SoundManager.h kMixRate = 44100；SoundManager::DecodeOggToStereo44100
    对 44100 的源 ratio=1.0（不做线性重采样），所以写成 44100 最稳。
  * 位深 16-bit PCM：混音器全程 int16（SoundBuffer.samples 是 vector<int16_t>）。
  * 容器 Ogg Vorbis：assets/Music/*.ogg 与 assets/Sounds/*.ogg 都是 ogg，解码走
    stb_vorbis_decode_memory（SoundManager.cpp:244）。assets/meowburg/sfx 虽然是 wav
    （走 SDL_LoadWAV 分支），但 tools/gen_asset_index.py 只索引 .ogg/.png/.jpg/.txt/.xml/.met/.cfg，
    wav 只能靠"原始路径回退"命中；长音频走 ogg 才有条目、体积也小。
    本脚本用 libsndfile(soundfile) 编 ogg；没有 soundfile 时自动回退写 16-bit WAV（项目同样能解码）。
  * 声道：立体声，M/S 同相（side 层相对 mid -20 dB → 解析相关 ≈0.976，留够 ≥0.9 的余量，不飘）。
    旧音乐是 44100 / stereo / ~160 kbps（Episode01.ogg、Menu.ogg 的 vorbis ident 头实测）。
  * 时长：24–32 s（逐床见 BEDS）；RMS 目标 -26.0 dBFS（验收区间 -28..-22；实测项目 BGM
    Episode01/04 = -23.66/-23.99、Menu = -19.67 dBFS，-26 相对最响的 Menu 低 6.3 dB）；
    峰值上限 -6.0 dBFS（内部压到 -7.5 dBFS，给 vorbis 瞬态过冲留余量）。
    种子固定 20261211（每床再叠加偏移），可复跑。
  * 复跑确定性：合成波形逐样本一致（scratch 中间 wav 的 sha256 每次相同，解码 PCM 也逐字节相同）；
    但 ogg 文件本身的 sha256 每次不同——libsndfile 写 Ogg 时页序号(serial)是随机的，
    只有容器头的 serial 变化，音频数据一致。验收以解码后的 PCM 为准。

无缝原理（不是靠淡入淡出，而是构造上严格周期）：
  1) 连续噪声层：白噪 rfft → 乘解析幅度谱 → irfft，得到长度恰为 n 的循环平稳信号；
     n 就是循环长度，末样本与首样本本来就是同一随机过程的相邻点。
  2) 缓慢起伏（风阵/雨势/呼吸）：LFO 取整数个周期/循环（k 为整数），严格周期。
  3) 稀疏事件（鸟鸣/水滴/铃/叶片/冰晶/虫鸣）：circ_add() 循环叠加，跨尾的事件绕回开头。
  4) 混响：循环卷积（rfft/irfft 长度 n），天然周期。
  5) 最后只做逐点运算（RMS 归一化、软膝限幅、去直流），逐点运算保持周期性。
  6) 循环起点搜索：对周期信号做循环平移仍是同一周期信号，pick_loop_start() 用前缀和
     扫一遍所有候选起点，把拼接点放到 20ms 前后能量最对称的空档上。

用法：
  D:\software\miniconda\python.exe tools\meow3d\build_ambience_beds.py            # 合成 + 写 assets + 自检
  ... build_ambience_beds.py --stage-only                                        # 只写 scratch 中间 wav
  ... build_ambience_beds.py --verify                                            # 解码已发布的 ogg 并复验 A/B/C
  ... build_ambience_beds.py --force-wav                                         # 强制 WAV 容器（无 soundfile 等价）
"""

import argparse
import hashlib
import os
import threading
import wave

import numpy as np

# ── 参数（文件头即参数表）──────────────────────────────────────────────────────
SR = 44100               # 采样率 Hz
CHANNELS = 2             # 立体声（M/S 同相）
BIT_DEPTH = 16           # 16-bit PCM
RMS_TARGET_DB = -26.0    # 每床 RMS 目标 dBFS（验收 -28..-22；实测 project BGM RMS -19.7..-24.0，
                        # -26 相对最响的 Menu.ogg 低 6.3 dB，再靠 ambience 总线增益做最终垫底）
PEAK_CAP_DB = -7.5       # 峰值上限 dBFS（验收要求 -6；留 1.5 dB 余量吸收 vorbis 瞬态过冲）
SIDE_DB = -20.0          # side 层相对 mid 电平（解析左右相关 ≈0.976；vorbis 通道耦合会再掉一点）
SEED = 20261211          # 全局种子（每床 seed = SEED + 偏移）
OGG_FORMAT = "OGG"
OGG_SUBTYPE = "VORBIS"

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT_DIR = os.path.join(REPO_ROOT, "assets", "meowburg", "ambience")
STAGE_DIR = os.path.join(REPO_ROOT, "scratch", "wb104_ambience", "stage")


# ── 基础工具 ──────────────────────────────────────────────────────────────────
def db2lin(db):
    return float(10.0 ** (db / 20.0))


def lin2db(x):
    x = float(x)
    return 20.0 * np.log10(x) if x > 1e-20 else -200.0


def rms_of(x):
    return float(np.sqrt(np.mean(np.square(x, dtype=np.float64)))) if x.size else 0.0


def normalize_rms(x, db):
    r = rms_of(x)
    if r < 1e-12:
        return x
    return x * (db2lin(db) / r)


def soft_knee(x, knee):
    """逐点软膝（<=knee 原样，>knee 渐近到 1.0）。逐点运算保持循环周期性。"""
    a = np.abs(x)
    over = knee + (1.0 - knee) * np.tanh((a - knee) / (1.0 - knee))
    return np.sign(x) * np.where(a <= knee, a, over)


def scale_rms_pair(L, R, db):
    p = 0.5 * (np.mean(np.square(L)) + np.mean(np.square(R)))
    if p < 1e-24:
        return L, R
    s = db2lin(db) / np.sqrt(p)
    return L * s, R * s


def fit_levels(L, R, rms_db=RMS_TARGET_DB, cap_db=PEAK_CAP_DB):
    """先把整体 RMS 钉到 rms_db，再用软膝把峰值压到 cap_db 以内（逐点，不改周期性）。"""
    cap = db2lin(cap_db)
    knee = cap
    iters = 0
    clipped = False
    for it in range(80):
        iters = it
        L, R = scale_rms_pair(L, R, rms_db)
        pk = max(float(np.max(np.abs(L))), float(np.max(np.abs(R))))
        if pk <= cap * 0.9999:
            return L, R, pk, iters, clipped
        if knee < 1e-4:
            break
        L = soft_knee(L, knee)
        R = soft_knee(R, knee)
        knee *= 0.9
    L, R = scale_rms_pair(L, R, rms_db)
    pk = max(float(np.max(np.abs(L))), float(np.max(np.abs(R))))
    s = cap / max(pk, 1e-12)
    clipped = True
    return L * s, R * s, cap, iters, clipped


# ── 循环信号构件（全部严格以 n 为周期）────────────────────────────────────────
def shaped_noise(n, design, rng):
    """白噪 → rfft 乘解析幅度谱 → irfft。结果恰为 n 长度、循环平稳、零直流。"""
    w = rng.standard_normal(n)
    W = np.fft.rfft(w)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    mag = np.asarray(design(f), dtype=np.float64)
    mag = np.maximum(mag, 0.0)
    mag[0] = 0.0  # 去直流：拼接处不会有 DC 跳变
    y = np.fft.irfft(W * mag, n)
    return y


def onepole_low(f, fc, order=2):
    return 1.0 / np.sqrt(1.0 + (f / max(fc, 1e-6)) ** (2.0 * order))


def onepole_high(f, fc, order=2):
    return 1.0 / np.sqrt(1.0 + (max(fc, 1e-6) / np.maximum(f, 1e-6)) ** (2.0 * order))


def loggauss(f, fc, bw_oct):
    lg = np.log2(np.maximum(f, 1e-6) / fc)
    return np.exp(-0.5 * (lg / bw_oct) ** 2)


def gust(n, rng, cycles=(1, 2, 3, 5, 8), depth=0.35):
    """整数周期 LFO 叠加 → 严格周期的慢起伏，均值 1。"""
    t = np.arange(n, dtype=np.float64) / n
    env = np.zeros(n)
    for k in cycles:
        env += np.sin(2.0 * np.pi * k * t + rng.uniform(0.0, 2.0 * np.pi)) / (1.0 + 0.35 * k)
    m = np.max(np.abs(env))
    if m > 0:
        env /= m
    return 1.0 + depth * env


def circ_add(buf, start, seg, gain=1.0):
    """循环叠加：start 越过末尾时把 seg 尾部绕回开头（保证周期闭合）。"""
    n = buf.size
    m = seg.size
    if m == 0:
        return
    if m >= n:
        raise ValueError("event longer than loop")
    start = int(start) % n
    end = start + m
    if end <= n:
        buf[start:end] += gain * seg
    else:
        k = n - start
        buf[start:] += gain * seg[:k]
        buf[:end - n] += gain * seg[k:]


def window_env(t, attack=0.005, release=0.02, dur=None):
    if dur is None:
        dur = t[-1] + (t[1] - t[0]) if t.size > 1 else 0.0
    a = np.minimum(1.0, t / max(attack, 1e-6))
    r = np.minimum(1.0, np.maximum(dur - t, 0.0) / max(release, 1e-6))
    return a * r


# ── 事件音色 ─────────────────────────────────────────────────────────────────
def bird_chirp(dur, f0, f1, rng, peak=1.0):
    t = np.arange(int(dur * SR), dtype=np.float64) / SR
    f = f0 + (f1 - f0) * (t / dur) ** 0.85
    ph = 2.0 * np.pi * np.cumsum(f) / SR
    y = np.sin(ph) + 0.30 * np.sin(2.0 * ph) + 0.10 * np.sin(3.0 * ph)
    y *= 1.0 + 0.18 * np.sin(2.0 * np.pi * 21.0 * t)
    y *= window_env(t, 0.006, min(0.045, dur * 0.4), dur)
    m = np.max(np.abs(y))
    return peak * y / (m if m > 1e-9 else 1.0)


def bell(f0, dur, decay, rng, peak=1.0):
    """非谐波金属铃：部分音比 1 / 2.0 / 2.76 / 4.1 / 5.43 / 8.9（管钟/八音盒家族）。"""
    t = np.arange(int(dur * SR), dtype=np.float64) / SR
    parts = ((1.0, 1.0, 1.0), (2.0, 0.42, 1.30), (2.76, 0.30, 1.70),
             (4.10, 0.18, 2.20), (5.43, 0.10, 2.90), (8.90, 0.05, 3.60))
    y = np.zeros_like(t)
    for ratio, amp, dk in parts:
        f = f0 * ratio
        if f > 0.45 * SR:
            continue
        y += amp * np.sin(2.0 * np.pi * f * t + rng.uniform(0.0, 2.0 * np.pi)) * np.exp(-decay * dk * t)
    y *= window_env(t, 0.004, min(0.03, dur * 0.2), dur)
    m = np.max(np.abs(y))
    return peak * y / (m if m > 1e-9 else 1.0)


def ice_ding(f0, dur, rng, peak=1.0):
    t = np.arange(int(dur * SR), dtype=np.float64) / SR
    y = np.sin(2.0 * np.pi * f0 * t) * np.exp(-t * 6.5)
    y += 0.30 * np.sin(2.0 * np.pi * f0 * 2.71 * t) * np.exp(-t * 13.0)
    y += 0.10 * np.sin(2.0 * np.pi * f0 * 4.95 * t) * np.exp(-t * 22.0)
    y *= window_env(t, 0.003, min(0.02, dur * 0.2), dur)
    m = np.max(np.abs(y))
    return peak * y / (m if m > 1e-9 else 1.0)


def droplet(dur, rng, peak=1.0):
    n = int(dur * SR)
    y = shaped_noise(n, lambda f: onepole_high(f, 1500.0, 2) * loggauss(f, 3300.0, 0.9), rng)
    y = normalize_rms(y, -6.0)
    t = np.arange(n, dtype=np.float64) / SR
    y += 0.45 * np.sin(2.0 * np.pi * rng.uniform(2300.0, 5200.0) * t) * np.exp(-t / max(dur * 0.22, 1e-4))
    y *= np.exp(-t / max(dur * 0.34, 1e-4)) * np.minimum(1.0, t / 0.0007)
    y *= np.minimum(1.0, np.maximum(dur - t, 0.0) / 0.0015)
    m = np.max(np.abs(y))
    return peak * y / (m if m > 1e-9 else 1.0)


def leaf_grain(dur, rng, peak=1.0, bright=1.0):
    n = int(dur * SR)
    y = shaped_noise(n, lambda f: onepole_high(f, 800.0, 1) * onepole_low(f, 7800.0 * bright, 1)
                     * loggauss(f, 3100.0, 1.1), rng)
    t = np.arange(n, dtype=np.float64) / SR
    attack = 0.0045 * rng.uniform(0.6, 1.4)
    y *= np.minimum(1.0, t / attack) * np.exp(-t / max(dur * 0.30, 1e-4))
    y *= np.minimum(1.0, np.maximum(dur - t, 0.0) / 0.002)
    m = np.max(np.abs(y))
    return peak * y / (m if m > 1e-9 else 1.0)


def cricket_chirp(f0, sub, pulse_dur, gap, rng, peak=1.0):
    total = sub * (pulse_dur + gap)
    n = int(total * SR)
    buf = np.zeros(n)
    for i in range(sub):
        s = int(i * (pulse_dur + gap) * SR)
        t = np.arange(int(pulse_dur * SR), dtype=np.float64) / SR
        p = np.sin(2.0 * np.pi * f0 * t) * np.sin(2.0 * np.pi * 90.0 * t) ** 2
        p *= window_env(t, 0.0015, 0.002, pulse_dur)
        if s + p.size <= n:
            buf[s:s + p.size] += p * (1.0 - 0.25 * i / max(sub - 1, 1))
    m = np.max(np.abs(buf))
    return peak * buf / (m if m > 1e-9 else 1.0)


def make_ir(dur, rng, decay_tau, design):
    n = int(dur * SR)
    ir = shaped_noise(n, design, rng)
    t = np.arange(n, dtype=np.float64) / SR
    ir *= np.exp(-t / decay_tau)
    ir[:int(0.002 * SR)] *= np.linspace(0.0, 1.0, int(0.002 * SR))
    e = np.sqrt(np.sum(np.square(ir)))
    return ir / (e if e > 1e-12 else 1.0)


def circ_convolve(x, ir):
    n = x.size
    return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)


# ── 6 个音床 ─────────────────────────────────────────────────────────────────
def build_clear_wind(n, rng):
    """晴风：低频风噪 + 缓慢风阵 + 4 声偶发鸟鸣。"""
    wind = shaped_noise(n, lambda f: onepole_high(f, 24.0, 2) * onepole_low(f, 250.0, 2)
                        * (1.0 + 0.75 * loggauss(f, 120.0, 0.9)), rng)
    wind = normalize_rms(wind, 0.0) * gust(n, rng, (1, 2, 3, 5, 8), 0.55)
    air = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 600.0, 1) * loggauss(f, 1500.0, 1.4), rng), -19.0)
    leaf = normalize_rms(shaped_noise(n, lambda f: loggauss(f, 4300.0, 1.1), rng), -27.0)
    bed = wind + air * gust(n, rng, (2, 3, 6), 0.4) + leaf * gust(n, rng, (2, 5, 9), 0.5)
    bed = normalize_rms(bed, RMS_TARGET_DB)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 30.0, 2) * onepole_low(f, 320.0, 2), rng), 0.0)

    birds = sorted(rng.uniform(0.04, 0.96, 4) * n)
    for t0 in birds:
        for j in range(2 if rng.random() < 0.5 else 3):
            dur = float(rng.uniform(0.085, 0.155))
            f0 = float(rng.uniform(2050.0, 2650.0))
            seg = bird_chirp(dur, f0, f0 * float(rng.uniform(1.22, 1.65)), rng)
            circ_add(bed, int(t0 + j * (dur + 0.045) * SR), seg,
                     db2lin(float(rng.uniform(-17.0, -9.5))))
    return bed, side_src, "wind(root-mean 1/f) + gust LFO + 4 bird calls"


def build_flower_bells(n, rng):
    """花铃：高频铃串 + 柔和空气层。"""
    air = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 700.0, 1) * loggauss(f, 2400.0, 1.2) * onepole_low(f, 12000.0, 1),
        rng), -23.0) * gust(n, rng, (1, 2, 4), 0.4)
    low = normalize_rms(shaped_noise(n, lambda f: onepole_low(f, 120.0, 2), rng), -38.0)
    shimmer = normalize_rms(shaped_noise(n, lambda f: loggauss(f, 6000.0, 1.0), rng), -29.0)
    bed = normalize_rms(air + low + shimmer * gust(n, rng, (3, 7), 0.45), RMS_TARGET_DB)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: loggauss(f, 2400.0, 1.6), rng), 0.0)

    notes = (1567.98, 1760.0, 2093.0, 2349.32, 2637.02, 3135.96, 3520.0)
    times = sorted(rng.uniform(0.02, 0.98, 9) * n)
    order = list(range(len(notes)))
    for t0 in times:
        rng.shuffle(order)
        f0 = notes[order[0]]
        dur = float(rng.uniform(0.9, 2.4))
        seg = bell(f0, dur, float(rng.uniform(1.1, 2.6)), rng)
        circ_add(bed, int(t0), seg, db2lin(float(rng.uniform(-19.0, -11.5))))
    return bed, side_src, "9 inharmonic bell strikes (C6-G7) + bright air layer"


def build_rain(n, rng):
    """细雨：白噪高通 + 水滴 + 微弱湿地体。"""
    hiss = shaped_noise(n, lambda f: onepole_high(f, 600.0, 2) * onepole_low(f, 13000.0, 1)
                        * (1.0 + 0.25 * loggauss(f, 2600.0, 0.9)), rng)
    hiss = normalize_rms(hiss, 0.0) * gust(n, rng, (1, 2, 3, 6), 0.16)
    body = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 80.0, 2) * onepole_low(f, 260.0, 2), rng), -16.0)
    bed = normalize_rms(hiss + body * gust(n, rng, (2, 4), 0.3), RMS_TARGET_DB)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 900.0, 2) * onepole_low(f, 11000.0, 1), rng), 0.0)

    for _ in range(int(rng.integers(34, 44))):
        dur = float(rng.uniform(0.018, 0.05))
        circ_add(bed, int(rng.uniform(0.0, 1.0) * n), droplet(dur, rng),
                 db2lin(float(rng.uniform(-27.0, -15.0))))
    return bed, side_src, "HP white hiss + 34-44 droplet ticks"


def build_autumn_leaves(n, rng):
    """秋叶：叶片沙沙颗粒 + 中频风。"""
    wind = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 110.0, 2) * loggauss(f, 420.0, 1.7), rng), -16.0)
    wind = wind * gust(n, rng, (1, 2, 3, 4, 7), 0.6)
    lowbed = normalize_rms(shaped_noise(n, lambda f: onepole_low(f, 140.0, 2), rng), -25.0)
    granular = shaped_noise(n, lambda f: onepole_low(f, 7.0, 2), rng)
    granular = 0.35 + 0.65 * (granular - granular.min()) / max(float(np.ptp(granular)), 1e-9)
    rustle = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 900.0, 1) * loggauss(f, 2900.0, 1.5) * onepole_low(f, 9000.0, 1),
        rng), -21.0)
    bed = normalize_rms(wind + lowbed + rustle * granular, RMS_TARGET_DB)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 200.0, 1) * loggauss(f, 900.0, 2.0), rng), 0.0)

    for i in range(int(rng.integers(48, 60))):
        dur = float(rng.uniform(0.03, 0.13))
        bright = float(rng.uniform(0.8, 1.25))
        circ_add(bed, int(rng.uniform(0.0, 1.0) * n), leaf_grain(dur, rng, bright=bright),
                 db2lin(float(rng.uniform(-31.0, -14.0))))
    return bed, side_src, "mid wind + granular rustle bed + 48-60 leaf grains"


def build_snow_night(n, rng):
    """雪夜：极低频毯 + 稀疏冰晶叮。"""
    sub = shaped_noise(n, lambda f: onepole_high(f, 18.0, 2) * onepole_low(f, 95.0, 2)
                       * (1.0 + 0.6 * loggauss(f, 46.0, 0.85)), rng)
    sub = normalize_rms(sub, 0.0) * gust(n, rng, (1, 2), 0.22)
    air = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 500.0, 1) * loggauss(f, 1300.0, 1.3), rng), -29.0)
    hush = normalize_rms(shaped_noise(n, lambda f: onepole_high(f, 6000.0, 1), rng), -37.0)
    bed = normalize_rms(sub + air + hush * gust(n, rng, (3, 5), 0.4), RMS_TARGET_DB)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 20.0, 2) * onepole_low(f, 120.0, 2), rng), 0.0)

    for _ in range(int(rng.integers(4, 7))):
        dur = float(rng.uniform(0.55, 1.25))
        seg = ice_ding(float(rng.uniform(4200.0, 8800.0)), dur, rng)
        circ_add(bed, int(rng.uniform(0.0, 1.0) * n), seg, db2lin(float(rng.uniform(-31.0, -23.0))))
    return bed, side_src, "sub blanket (20-110Hz) + 4-6 ice crystal dings"


def build_star_insects(n, rng):
    """星虫：虫鸣脉冲 + 微混响尾巴 + 极轻夜底。"""
    night = normalize_rms(shaped_noise(
        n, lambda f: onepole_high(f, 25.0, 2) * onepole_low(f, 150.0, 2), rng), -25.0)
    night = night * gust(n, rng, (1, 2), 0.25)
    midair = normalize_rms(shaped_noise(
        n, lambda f: loggauss(f, 800.0, 1.6) * onepole_low(f, 12000.0, 1), rng), -28.0)
    air = normalize_rms(shaped_noise(
        n, lambda f: loggauss(f, 2400.0, 1.4) * onepole_low(f, 12000.0, 1), rng), -31.0)
    hiss = normalize_rms(shaped_noise(n, lambda f: onepole_high(f, 6500.0, 1), rng), -38.0)
    bed = normalize_rms(night + midair + air + hiss, RMS_TARGET_DB - 4.0)

    side_src = normalize_rms(shaped_noise(
        n, lambda f: loggauss(f, 900.0, 2.0), rng), 0.0)

    # 三个"虫声"各自用整数个周期/循环，任何循环平移都保持严格周期。
    ir = make_ir(1.6, rng, 0.42, lambda f: onepole_low(f, 6000.0, 1))
    voices = ((47, 4700.0, 4, 0.0105, 0.021, -13.5),
              (40, 5220.0, 3, 0.0105, 0.019, -16.5),
              (33, 4280.0, 5, 0.0085, 0.017, -19.0))
    best = None
    for _attempt in range(8):
        chirps = np.zeros(n)
        for cyc, f0, sub, pdur, gap, lvl in voices:
            phase = int(rng.uniform(0.0, 1.0) * n / cyc)   # 循环平移：仍是同一周期信号
            for i in range(cyc):
                start = int(round(i * n / cyc)) + phase
                seg = cricket_chirp(f0, sub, pdur, gap, rng)
                circ_add(chirps, start, seg, db2lin(lvl + float(rng.uniform(-2.0, 2.0))))
        tail = circ_convolve(chirps, ir)
        tail = normalize_rms(tail, lin2db(rms_of(chirps)) - 11.0)
        cand = bed + chirps + tail
        # 让循环点落在虫声族之间的空档里（20ms 窗口能量对称），不是靠淡变糊过去
        cost = abs(lin2db(rms_of(cand[-int(0.02 * SR):])) - lin2db(rms_of(cand[:int(0.02 * SR)])))
        if best is None or cost < best[0]:
            best = (cost, cand)
        if cost < 0.35:
            break
    return best[1], side_src, "3 cricket chirp trains (47/40/33 cycles) + 1.6s circular reverb"


BEDS = (
    dict(key="amb_clear_wind", label="晴风 SUNNY", seconds=28.0, seed=0,
         builder=build_clear_wind, spectral="<200Hz 主导 + 鸟鸣 2-4kHz"),
    dict(key="amb_flower_bells", label="花铃 PETAL_BREEZE", seconds=26.0, seed=11,
         builder=build_flower_bells, spectral=">2kHz 主导（铃串 1.5-9kHz）"),
    dict(key="amb_rain", label="细雨 DRIZZLE", seconds=24.0, seed=22,
         builder=build_rain, spectral="200-2k / >2k 各半（高通白噪）"),
    dict(key="amb_autumn_leaves", label="秋叶 MAPLE_WIND", seconds=30.0, seed=33,
         builder=build_autumn_leaves, spectral="200-2k 主导（颗粒沙沙）"),
    dict(key="amb_snow_night", label="雪夜 SNOWFALL", seconds=32.0, seed=44,
         builder=build_snow_night, spectral="<200Hz 极主导（极低频毯）"),
    dict(key="amb_star_insects", label="星虫 STARLIGHT", seconds=29.0, seed=55,
         builder=build_star_insects, spectral=">2kHz 主导（虫鸣 4-5kHz）"),
)


# ── 度量（A/B/C）─────────────────────────────────────────────────────────────
def pick_loop_start(*signals, win=0.02, step_sec=0.002):
    """循环平移 = 同一周期信号的另一个起点；挑 20ms 前后能量最对称（各声道同时）的那个。

    必须在最终左/右声道上算：side 层与 mid 层在某个 20ms 窗口里可能局部抵消，
    只看 mid 选出来的点会让 L 的窗口能量差出一截。
    """
    n = signals[0].size
    w = int(win * SR)
    idx = np.arange(0, n, max(1, int(step_sec * SR)))
    pres, posts = [], []
    for x in signals:
        x2 = np.square(x, dtype=np.float64)
        pref = np.concatenate(([0.0], np.cumsum(np.tile(x2, 3))))  # 3 圈前缀和，任意窗口不越界
        base = idx + n
        pres.append(pref[base] - pref[base - w])
        posts.append(pref[base + w] - pref[base])
    P = np.asarray(pres)
    Q = np.asarray(posts)
    good = np.all((P > 1e-18) & (Q > 1e-18), axis=0)
    if not np.any(good):
        return 0
    delta = np.max(np.abs(10.0 * np.log10(Q[:, good] / P[:, good])), axis=0)
    cand = idx[good]
    # 先要对称，对称者里再挑整体最安静的点（空档最稳）
    near = np.abs(delta - float(delta.min())) <= 0.05
    energy = np.sum(P[:, good] + Q[:, good], axis=0)
    return int(cand[near][int(np.argmin(energy[near]))])


def spectral_flatness(x):
    X = np.abs(np.fft.rfft(x)) ** 2
    X = X[1:]
    X = np.maximum(X, 1e-30)
    return float(np.exp(np.mean(np.log(X))) / np.mean(X))


def crest_db(x):
    return lin2db(float(np.max(np.abs(x)))) - lin2db(rms_of(x))


def band_ratios_pct(x):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(x.size, 1.0 / SR)
    p = np.abs(X) ** 2
    p[0] = 0.0
    tot = float(p.sum())
    out = []
    for lo, hi in ((0.0, 200.0), (200.0, 2000.0), (2000.0, SR / 2.0)):
        m = (f >= lo) & (f < hi)
        out.append(100.0 * float(p[m].sum()) / tot if tot > 0 else 0.0)
    return out


def seam_metrics(L, R):
    """接缝一阶差分 vs 素材自身 |diff| 的 p99.9（两声道取大者），并给 20ms 能量差。"""
    out = {}
    for name, x in (("L", L), ("R", R)):
        d = np.abs(np.diff(x))
        seam = float(abs(x[0] - x[-1]))
        p999 = float(np.percentile(d, 99.9))
        out[name] = dict(seam=seam, p999=p999, ratio=seam / max(p999, 1e-12))
    w = int(0.02 * SR)
    out["energy"] = dict(
        L_pre=lin2db(rms_of(L[-w:])), L_post=lin2db(rms_of(L[:w])),
        R_pre=lin2db(rms_of(R[-w:])), R_post=lin2db(rms_of(R[:w])))
    out["energy"]["L_delta"] = out["energy"]["L_post"] - out["energy"]["L_pre"]
    out["energy"]["R_delta"] = out["energy"]["R_post"] - out["energy"]["R_pre"]
    mid = 0.5 * (L + R)
    out["corr"] = float(np.corrcoef(L, R)[0, 1])
    out["dc"] = (lin2db(abs(float(np.mean(L)))), lin2db(abs(float(np.mean(R)))))
    return out, mid


def loop_energy_delta(x, loops=3):
    """把素材循环拼 3 遍，检查每个拼接点前后 20ms 能量差（dB）与单点跳变（满幅）。"""
    w = int(0.02 * SR)
    cat = np.tile(x, loops)
    seams = [k * x.size for k in range(1, loops)]
    deltas = []
    jumps = []
    for s in seams:
        pre = rms_of(cat[s - w:s])
        post = rms_of(cat[s:s + w])
        deltas.append(lin2db(post) - lin2db(pre))
        jumps.append(float(abs(cat[s] - cat[s - 1])))
    return deltas, jumps, float(np.max(np.abs(np.diff(cat))))


def to_int16(L, R):
    Lc = np.clip(np.round(L * 32767.0), -32767.0, 32767.0).astype(np.int16)
    Rc = np.clip(np.round(R * 32767.0), -32767.0, 32767.0).astype(np.int16)
    inter = np.empty(Lc.size * 2, dtype=np.int16)
    inter[0::2] = Lc
    inter[1::2] = Rc
    return inter


def write_wav_stereo(path, inter):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(CHANNELS)
        wf.setsampwidth(BIT_DEPTH // 8)
        wf.setframerate(SR)
        wf.writeframes(inter.tobytes())


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run_big_stack(fn, stack_mb=64):
    """libsndfile 的 vorbis 编码器吃大栈，主线程 1MB 栈会 STATUS_STACK_OVERFLOW(0xC00000FD)。
    放一个 64MB 栈的线程里跑，结果/异常原样带回。"""
    box = {}

    def wrap():
        try:
            box["value"] = fn()
        except BaseException as exc:  # noqa: BLE001 - 原样回传
            box["error"] = exc

    old = threading.stack_size(stack_mb * 1024 * 1024)
    th = threading.Thread(target=wrap)
    th.start()
    th.join()
    threading.stack_size(old)
    if "error" in box:
        raise box["error"]
    return box.get("value")


def encode_ogg(inter, out_path):
    """libsndfile 编 Ogg Vorbis（项目用 stb_vorbis 解）。无 soundfile 返回 False。"""
    try:
        import soundfile as sf
    except Exception:
        return False
    x = inter.astype(np.float32).reshape(-1, 2) / 32768.0
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    run_big_stack(lambda: sf.write(out_path, x, SR, format=OGG_FORMAT, subtype=OGG_SUBTYPE))
    return True


def decode_ogg(path):
    import soundfile as sf

    def dec():
        return sf.read(path, dtype="float64", always_2d=True)

    x, sr = run_big_stack(dec)
    assert sr == SR, f"{path}: 采样率 {sr} != {SR}"
    return x[:, 0].copy(), x[:, 1].copy()


# ── 主流程 ───────────────────────────────────────────────────────────────────
def synth_bed(spec, force_wav=False, stage_only=False, verbose=True):
    n = int(round(spec["seconds"] * SR))
    rng = np.random.default_rng(SEED + spec["seed"])
    mid, side_src, note = spec["builder"](n, rng)

    side = normalize_rms(side_src, 0.0) * (rms_of(mid) * db2lin(SIDE_DB))
    L = mid + side
    R = mid - side
    off = pick_loop_start(L, R)     # 循环起点：在最终 L/R 上选，滚动同一偏移保持 M/S 关系
    L = np.roll(L, -off)
    R = np.roll(R, -off)
    L = L - float(np.mean(L))       # 去直流（逐点，保持周期）
    R = R - float(np.mean(R))
    L, R, peak, iters, saturated = fit_levels(L, R)

    inter = to_int16(L, R)
    # 量化后的实测（int16 域才是最后写进文件的样本）
    Lq = inter[0::2].astype(np.float64) / 32768.0
    Rq = inter[1::2].astype(np.float64) / 32768.0
    stats, midq = seam_metrics(Lq, Rq)
    bands = band_ratios_pct(midq)
    dl, jumps, maxdiff = loop_energy_delta(Lq)

    wav_path = os.path.join(STAGE_DIR, spec["key"] + ".wav")
    write_wav_stereo(wav_path, inter)

    out_path = ""
    container = "wav"
    if not stage_only:
        os.makedirs(OUT_DIR, exist_ok=True)
        ogg_path = os.path.join(OUT_DIR, spec["key"] + ".ogg")
        if not force_wav and encode_ogg(inter, ogg_path):
            out_path = ogg_path
            container = "ogg"
        else:
            wav_out = os.path.join(OUT_DIR, spec["key"] + ".wav")
            write_wav_stereo(wav_out, inter)
            out_path = wav_out
            container = "wav"

    row = dict(
        key=spec["key"], label=spec["label"], seconds=n / SR, samples=n,
        rms_db=lin2db(rms_of(midq)),
        peak_db=lin2db(max(float(np.max(np.abs(Lq))), float(np.max(np.abs(Rq))))),
        peak_float_db=lin2db(peak),
        seam_L=stats["L"]["seam"], p999_L=stats["L"]["p999"], ratio_L=stats["L"]["ratio"],
        seam_R=stats["R"]["seam"], p999_R=stats["R"]["p999"], ratio_R=stats["R"]["ratio"],
        corr=stats["corr"], dc_db=max(stats["dc"]),
        bands=bands, loop_delta=max(abs(x) for x in dl), loop_jumps=max(jumps),
        max_diff=maxdiff, limiter_iters=iters, saturated=saturated,
        flat=spectral_flatness(midq), crest=crest_db(midq), loop_start=off,
        note=note, spectral=spec["spectral"],
        wav_stage=wav_path, out_path=out_path, container=container,
    )
    if out_path:
        row["bytes"] = os.path.getsize(out_path)
        row["sha256"] = sha256(out_path)
    if verbose:
        print(f"[{spec['key']}] {n / SR:.1f}s  RMS {row['rms_db']:.2f} dBFS  peak {row['peak_db']:.2f} dBFS  "
              f"seam/p99.9 {row['ratio_L']:.3f}/{row['ratio_R']:.3f}  corr {row['corr']:.4f}  "
              f"bands {bands[0]:.1f}/{bands[1]:.1f}/{bands[2]:.1f}  limiter {iters} it"
              f"{' SATURATED' if saturated else ''}")
    return row


def print_table(rows):
    print()
    print("A. 逐床数值（量化后 int16 域实测；ogg 容器为 post-encode 前的源等价音频）")
    print("| 音床 | 时长 s | RMS dBFS | 峰值 dBFS | 接缝Δ | p99.9 | Δ/p99.9 | L/R corr | DC dBFS | flatness | crest dB |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for r in rows:
        flat = r.get("flat", float("nan"))
        crest = r.get("crest", float("nan"))
        print(f"| {r['key']} | {r['seconds']:.2f} | {r['rms_db']:.2f} | {r['peak_db']:.2f} | "
              f"{max(r['seam_L'], r['seam_R']):.5f} | {max(r['p999_L'], r['p999_R']):.5f} | "
              f"{max(r['ratio_L'], r['ratio_R']):.3f} | {r['corr']:.4f} | {r['dc_db']:.1f} | "
              f"{flat:.3f} | {crest:.1f} |")
    print()
    print("B. 三遍循环拼接口（20ms 能量差 dB / 单点跳变 满幅 / 全片最大单点差分）")
    for r in rows:
        print(f"| {r['key']} | {abs(r['loop_delta']):.2f} | {r['loop_jumps']:.4f} | {r['max_diff']:.4f} |")
    print()
    print("C. 频段能量占比 <% ( <200Hz / 200-2k / >2k )")
    for r in rows:
        b = r["bands"]
        print(f"| {r['key']} | {b[0]:.1f} | {b[1]:.1f} | {b[2]:.1f} |")
    print()
    ok = True
    for r in rows:
        checks = [
            ("dur", 20.0 <= r["seconds"] <= 40.0),
            ("rms", -28.0 <= r["rms_db"] <= -22.0),
            ("peak", r["peak_db"] <= -6.0),
            ("seam", max(r["ratio_L"], r["ratio_R"]) <= 1.0),
            ("corr", r["corr"] >= 0.9),
            ("loopE", abs(r["loop_delta"]) <= 1.5),
            ("jump", r["loop_jumps"] <= 0.1),
        ]
        bad = [name for name, v in checks if not v]
        if bad:
            ok = False
            print(f"FAIL {r['key']}: {bad}")
    print("验收:", "ALL PASS" if ok else "有 FAIL")


def verify_shipped():
    """解码已发布的文件（soundfile 解 ogg），复验 A/B/C 并对照 -6/-28..-22 区间。"""
    rows = []
    for spec in BEDS:
        path = os.path.join(OUT_DIR, spec["key"] + ".ogg")
        if not os.path.exists(path):
            print("missing", path)
            continue
        L, R = decode_ogg(path)
        stats, mid = seam_metrics(L, R)
        bands = band_ratios_pct(mid)
        dl, jumps, maxdiff = loop_energy_delta(L)
        rms_db = lin2db(rms_of(mid))
        pk = lin2db(max(float(np.max(np.abs(L))), float(np.max(np.abs(R)))))
        n = L.size
        rows.append(dict(key=spec["key"], seconds=n / SR, rms_db=rms_db, peak_db=pk,
                         flat=spectral_flatness(mid), crest=crest_db(mid),
                         seam_L=stats["L"]["seam"], seam_R=stats["R"]["seam"],
                         p999_L=stats["L"]["p999"], p999_R=stats["R"]["p999"],
                         ratio_L=stats["L"]["ratio"], ratio_R=stats["R"]["ratio"],
                         corr=stats["corr"], dc_db=max(stats["dc"]), bands=bands,
                         loop_delta=max(abs(x) for x in dl), loop_jumps=max(jumps),
                         max_diff=maxdiff, bytes=os.path.getsize(path),
                         sha256=sha256(path), out_path=path))
    print_table(rows)
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage-only", action="store_true", help="只写 scratch 中间 wav")
    ap.add_argument("--force-wav", action="store_true", help="强制写 wav 容器")
    ap.add_argument("--verify", action="store_true", help="解码已发布文件复验")
    ap.add_argument("--only", default="", help="只跑某个 key")
    args = ap.parse_args()

    if args.verify:
        verify_shipped()
        return
    rows = []
    for spec in BEDS:
        if args.only and args.only != spec["key"]:
            continue
        rows.append(synth_bed(spec, force_wav=args.force_wav, stage_only=args.stage_only))
    print_table(rows)
    print()
    for r in rows:
        if r.get("out_path"):
            print(f"{r['container']}: {os.path.relpath(r['out_path'], REPO_ROOT)}  "
                  f"{r.get('bytes', 0)} B  sha256={r.get('sha256', '')[:16]}...  seq={r['note']}")


if __name__ == "__main__":
    main()
