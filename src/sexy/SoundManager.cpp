#include "SoundManager.h"
#include "FileIO.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate, short** output);
}

namespace Sexy {

namespace {
constexpr int kMixBlockFrames = 1024; // SDL_AUDIO spec samples; also the probe pump block
}

SoundManager::~SoundManager() {
    Shutdown();
}

// ── WB_AUDIO_PROBE plumbing (diagnostic only) ───────────────────────────────
void SoundManager::ProbeInit() {
    mProbe = false;
    mProbeScenario = false;
    const char* env = std::getenv("WB_AUDIO_PROBE");
    if (env == nullptr || env[0] == '\0' || std::strcmp(env, "0") == 0) return;
    mProbe = true;
    mProbeScenario = (std::strcmp(env, "scenario") == 0 || std::strcmp(env, "2") == 0);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("[WB_AUDIO] probe on mode=%s headless=%d\n",
                mProbeScenario ? "scenario" : "live", mHeadless ? 1 : 0);
    std::fflush(stdout);
}

void SoundManager::ProbeLogBlock(int voiceCount, int musicCount, float gain0, float gain1, float musicDuck,
                                 int prePeak, int outPeak, long long clips, unsigned long long hash) {
    ++mProbeBlockIndex;
    if (prePeak > mProbeMaxPrePeak) mProbeMaxPrePeak = prePeak;
    if (outPeak > mProbeMaxOutPeak) mProbeMaxOutPeak = outPeak;
    mProbeClipEvents += clips;
    std::printf("[WB_AUDIO] blk=%04lld voices=%d musicN=%d gain=%.4f/%.4f prePeak=%d outPeak=%d clips=%lld hash=%016llx musicDuck=%.4f\n",
                mProbeBlockIndex, voiceCount, musicCount, gain0, gain1, prePeak, outPeak, clips, hash, musicDuck);
}

void SoundManager::ProbeSummary() {
    std::printf("[WB_AUDIO] summary blocks=%lld maxPrePeak=%d maxOutPeak=%d clipEvents=%lld\n",
                mProbeBlockIndex, mProbeMaxPrePeak, mProbeMaxOutPeak, mProbeClipEvents);
    std::fflush(stdout);
}

void SoundManager::ProbePump(int blocks) {
    mProbeSink.resize(static_cast<size_t>(kMixBlockFrames) * 2);
    for (int b = 0; b < blocks; ++b) MixAudio(mProbeSink.data(), kMixBlockFrames);
}

void SoundManager::QueueVoice(const ActiveVoice& voice) {
    mVoices.push_back(voice);
}

int SoundManager::CountSfxLocked() const {
    int n = 0;
    for (const auto& v : mVoices) {
        if (!v.isMusic) ++n;
    }
    return n;
}

void SoundManager::EjectOldestSfxLocked() {
    for (size_t i = 0; i < mVoices.size(); ++i) {
        if (mVoices[i].isMusic) continue;
        // FIFO: mVoices keeps enqueue order, so the first SFX found is the oldest hit.
        mVoices.erase(mVoices.begin() + static_cast<long>(i));
        return;
    }
}

float SoundManager::SfxDuckLocked(int sfxCount) const {
    // k = voices stacked ON TOP of the reference one. One live voice (a lone hit, or the
    // level's entry cue before anything else) keeps 1.0; two voices keep 1.0 as well so a
    // hit fired next to a standing cue is not quieted; three and up go 1/sqrt(2), 1/sqrt(3)...
    const int k = sfxCount - 1;
    if (k <= 1) return 1.0f;
    return std::pow(static_cast<float>(k), -kSfxDuckExponent);
}

void SoundManager::ApplySfxDuckLocked(float target, float settleMul) {
    for (auto& v : mVoices) {
        if (v.isMusic) continue;
        // The settlement cue is the only voice the settlement duck leaves alone: it is the
        // hero of the level-end moment. Every other voice (the reward coin ding included)
        // takes the same settlement multiplier the music bus takes, because the cue + coin
        // floor measured 22787 (-3.16 dBFS) and the limiter knee is 23200.
        const float voiceTarget = v.isSettle ? target : target * settleMul;
        if (voiceTarget < v.gain) {
            // Drops land on the new onset, so apply at once: a burst must not peak before
            // the duck has ramped down. Starting the new voice at the budget level is what
            // makes the very block a burst arrives in already affordable.
            v.gain = voiceTarget;
            v.gainTarget = voiceTarget;
            v.rampLeftSec = 0.0f;
        } else if (voiceTarget > v.gainTarget) {
            // Recovery is slewed with the same per-sample ramp the music fades use, so a
            // dying stack fades back up instead of breathing or clicking.
            v.gainTarget = voiceTarget;
            v.rampLeftSec = kSfxDuckReleaseSec;
        }
    }
}

// ── Settlement duck (music bus multiplier, see SoundManager.h kSettleDuckGain) ──
bool SoundManager::IsSettlementSoundLocked(int soundId) const {
    if (soundId < 0 || soundId >= static_cast<int>(mBuffers.size())) return false;
    const std::string& id = mBuffers[soundId].id;
    // Level-end / level-fail stingers: one-off, long tail (GoalExecution is 3.12 s), the
    // only cues that deliberately land on top of the music bed at level end.
    return id == "SOUND_GAME_GOAL_EXECUTION" || id == "SOUND_UI_LEVEL_COMPLETED" ||
           id == "SOUND_UI_LEVEL_FAILED";
}

bool SoundManager::SettleLiveLocked() const {
    for (const auto& v : mVoices) {
        if (!v.isMusic && v.isSettle) return true;
    }
    return false;
}

void SoundManager::UpdateMusicDuckTargetLocked() {
    const bool settleLive = SettleLiveLocked();
    const float want = settleLive ? kSettleDuckGain : 1.0f;
    if (want == mMusicDuckTarget) return;
    mMusicDuckTarget = want;
    // Attack is short (<= 50 ms) so the sting's onset never lands on a full-level bed;
    // release is long enough (300-500 ms) that the music does not pump back up.
    mMusicDuckRampLeftFrames = static_cast<double>(want < mMusicDuck ? kSettleDuckAttackSec
                                                                   : kSettleDuckReleaseSec) * kMixRate;
}

void SoundManager::AdvanceMusicDuckLocked(int frameCount) {
    if (mMusicDuckRampLeftFrames <= 0.5) {
        mMusicDuck = mMusicDuckTarget;
        return;
    }
    const double step = (static_cast<double>(mMusicDuckTarget) - static_cast<double>(mMusicDuck)) /
                        mMusicDuckRampLeftFrames;
    mMusicDuck = static_cast<float>(static_cast<double>(mMusicDuck) + step * frameCount);
    mMusicDuckRampLeftFrames -= frameCount;
    if (mMusicDuckRampLeftFrames <= 0.5) {
        mMusicDuck = mMusicDuckTarget;
        mMusicDuckRampLeftFrames = 0.0;
    }
}

void SoundManager::ProbeShutdownDrain() {
    if (!mProbe || mProbeScenario || mDevice != 0 || !mInitialized) return;
    if (mVoices.empty()) {
        std::printf("[WB_AUDIO] EVT live_drain skipped (no voices)\n");
        return;
    }
    std::printf("[WB_AUDIO] EVT live_drain_begin voices=%zu\n", mVoices.size());
    ProbePump(32);
    ProbeSummary();
}
// ────────────────────────────────────────────────────────────────────────────

bool SoundManager::Init(bool headless) {
    mHeadless = headless;
    ProbeInit();
    if (headless) {
        mInitialized = true;
        if (mProbeScenario) ProbeRunScenario();
        return true;
    }
    SDL_AudioSpec want{}, have{};
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = AudioCallback;
    want.userdata = this;

    mDevice = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (mDevice != 0) {
        SDL_PauseAudioDevice(mDevice, 0);
    } else {
        // Silent until now: a failed device left the game mute with no clue why.
        SDL_Log("SoundManager: SDL_OpenAudioDevice failed (%s), running silent", SDL_GetError());
    }
    mInitialized = true;
    return true;
}

void SoundManager::Shutdown() {
    ProbeShutdownDrain();
    if (mDevice != 0) {
        SDL_CloseAudioDevice(mDevice);
        mDevice = 0;
    }
    mInitialized = false;
}

bool SoundManager::DecodeOggToStereo44100(const std::string& logicalPath, std::vector<int16_t>& outSamples) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes) || bytes.empty()) return false;

    if (bytes.size() >= 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0) {
        SDL_RWops* rw = SDL_RWFromConstMem(bytes.data(), static_cast<int>(bytes.size()));
        if (!rw) return false;
        SDL_AudioSpec spec{};
        Uint8* wavBuf = nullptr;
        Uint32 wavLen = 0;
        if (!SDL_LoadWAV_RW(rw, 1, &spec, &wavBuf, &wavLen) || !wavBuf || wavLen == 0) {
            if (wavBuf) SDL_FreeWAV(wavBuf);
            return false;
        }
        SDL_AudioCVT cvt{};
        if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, 2, 44100) < 0) {
            SDL_FreeWAV(wavBuf);
            return false;
        }
        if (cvt.needed) {
            cvt.len = static_cast<int>(wavLen);
            std::vector<uint8_t> tmp(static_cast<size_t>(wavLen) * static_cast<size_t>(std::max(1, cvt.len_mult)));
            std::memcpy(tmp.data(), wavBuf, wavLen);
            cvt.buf = tmp.data();
            SDL_FreeWAV(wavBuf);
            if (SDL_ConvertAudio(&cvt) < 0) return false;
            size_t cnt = static_cast<size_t>(cvt.len_cvt) / sizeof(int16_t);
            outSamples.resize(cnt);
            std::memcpy(outSamples.data(), tmp.data(), cnt * sizeof(int16_t));
        } else {
            size_t cnt = static_cast<size_t>(wavLen) / sizeof(int16_t);
            outSamples.resize(cnt);
            std::memcpy(outSamples.data(), wavBuf, cnt * sizeof(int16_t));
            SDL_FreeWAV(wavBuf);
        }
        return !outSamples.empty();
    }

    int channels = 0;
    int rate = 0;
    short* decoded = nullptr;
    int frames = stb_vorbis_decode_memory(bytes.data(), static_cast<int>(bytes.size()), &channels, &rate, &decoded);
    if (frames <= 0 || !decoded) {
        return false;
    }

    // Resample linearly to 44100Hz stereo
    double ratio = static_cast<double>(rate) / 44100.0;
    int outFrames = static_cast<int>(frames / ratio);
    if (outFrames <= 0) outFrames = 1;
    outSamples.resize(static_cast<size_t>(outFrames) * 2);

    for (int i = 0; i < outFrames; ++i) {
        double srcPos = i * ratio;
        int idx = static_cast<int>(srcPos);
        if (idx >= frames) idx = frames - 1;
        int16_t l = decoded[idx * channels];
        int16_t r = (channels >= 2) ? decoded[idx * channels + 1] : l;
        outSamples[i * 2] = l;
        outSamples[i * 2 + 1] = r;
    }
    free(decoded);
    return true;
}

int SoundManager::LoadSound(const std::string& id, const std::string& logicalPath) {
    // Verify file exists even in headless mode; decode it only when the mixer can hear it
    // (probe mode included, so headless runs can be measured instead of guessed at).
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes)) return -1;

    std::vector<int16_t> pcm;
    if (!mHeadless || mProbe) {
        DecodeOggToStereo44100(logicalPath, pcm);
    }
    std::lock_guard<std::mutex> lock(mMutex);
    int idx = static_cast<int>(mBuffers.size());
    mBuffers.push_back({id, std::move(pcm), 1.0f});
    return idx;
}

void SoundManager::PlaySound(int soundId, float volume, float pitch) {
    if ((mHeadless || mDevice == 0) && !mProbe) return;
    std::lock_guard<std::mutex> lock(mMutex);
    if (soundId < 0 || soundId >= static_cast<int>(mBuffers.size())) return;
    if (mBuffers[soundId].samples.empty()) return;
    float p = std::clamp(pitch, 0.5f, 2.0f);
    // SFX budget, part 1 — hold the cap. Evict before queueing so the SFX pool is never
    // wider than kSfxVoiceCap, even for a burst that arrives inside a single frame.
    int sfxN = CountSfxLocked();
    if (sfxN >= kSfxVoiceCap) {
        EjectOldestSfxLocked();
        sfxN = CountSfxLocked();
    }
    // SFX budget, part 2 — voice-count compensation, the 1/sqrt(n + 1) law from the audio
    // design skill. n = SFX voices already sounding: n = 0 keeps a lone hit at exactly 1.0.
    // The 1st voice of the bus (in practice the level entry cue) counts as the reference and
    // is not charged, so the 2nd voice also stays 1.0 and only the stack above pays 1/sqrt(k).
    const float poly = (sfxN <= 1) ? 1.0f : 1.0f / std::sqrt(static_cast<float>(sfxN));
    // Same budget applied to the voice that is about to start, so the block a burst arrives
    // in is already at the duck level instead of peaking first and ducking afterwards.
    const float duck = SfxDuckLocked(sfxN + 1);
    const bool settle = IsSettlementSoundLocked(soundId);
    if (mProbe) {
        std::printf("[WB_AUDIO] EVT sfx_play id=%s sfxN=%d poly=%.4f duck=%.4f vol=%.4f frames=%zu settle=%d\n",
                    mBuffers[soundId].id.c_str(), sfxN, poly, duck,
                    volume * mSfxVolume, mBuffers[soundId].samples.size() / 2, settle ? 1 : 0);
    }
    ActiveVoice v;
    v.bufferIdx = soundId;
    v.cursor = 0.0;
    v.volume = volume * mSfxVolume * poly;
    v.loop = false;
    v.pitch = p;
    v.gain = duck;
    v.gainTarget = duck;
    v.isSettle = settle;
    QueueVoice(v);
}

void SoundManager::PlaySoundJitter(int soundId, float volume, float jitter) {
    float r = (static_cast<float>(std::rand() % 2001) / 1000.0f) - 1.0f;
    float p = 1.0f + r * std::clamp(jitter, 0.0f, 0.4f);
    PlaySound(soundId, volume, p);
}

float SoundManager::MusicBusTarget() const {
    return std::clamp(mMusicVolume, 0.0f, 1.0f);
}

void SoundManager::SetMusicGainLocked(float target, bool retire) {
    for (auto& voice : mVoices) {
        if (!voice.isMusic || voice.retiring) continue;
        voice.gainTarget = target;
        voice.rampLeftSec = kMusicFadeSec;
        voice.retiring = retire;
    }
}

int SoundManager::AllocMusicSlotLocked() {
    for (size_t i = 0; i < mMusicSlots.size(); ++i) {
        if (!mMusicSlots[i].inUse) return static_cast<int>(i);
    }
    mMusicSlots.emplace_back();
    return static_cast<int>(mMusicSlots.size()) - 1;
}

void SoundManager::FreeMusicSlotLocked(int slot) {
    if (slot < 0 || slot >= static_cast<int>(mMusicSlots.size())) return;
    MusicSlot& s = mMusicSlots[slot];
    if (!s.inUse) return;
    for (const auto& v : mVoices) {
        if (v.isMusic && v.musicSlot == slot) return; // still referenced by a live voice
    }
    // Drop the samples but keep the allocation: no deallocation on the audio thread.
    // The slot is reused by the next PlayMusic, whose move-assign frees the old block
    // on the (non-realtime) caller thread instead.
    s.samples.clear();
    s.inUse = false;
}

void SoundManager::PlayMusic(const std::string& logicalPath, bool loop) {
    if (mCurrentMusicPath == logicalPath) return;
    if ((mHeadless || mDevice == 0) && !mProbe) {
        mCurrentMusicPath = logicalPath;
        return;
    }

    std::vector<int16_t> pcm;
    if (!DecodeOggToStereo44100(logicalPath, pcm) || pcm.empty()) return;
    // Only commit the new track once it decoded: a failed decode used to leave
    // mCurrentMusicPath pointing at a song that was never actually queued, so the
    // next PlayMusic(same path) short-circuited and the music stayed silent forever.
    mCurrentMusicPath = logicalPath;

    std::lock_guard<std::mutex> lock(mMutex);
    // Crossfade instead of a cut: the outgoing voice keeps its own PCM slot and
    // fades out for kMusicFadeSec; the incoming voice fades in from 0 alongside it.
    // (The old code erased the outgoing voice here, which clicked mid-waveform.)
    const int slot = AllocMusicSlotLocked();
    mMusicSlots[slot].samples = std::move(pcm);
    mMusicSlots[slot].inUse = true;

    for (auto& v : mVoices) {
        if (!v.isMusic || v.retiring) continue;
        v.retiring = true;
        v.gainTarget = 0.0f;
        v.rampLeftSec = kMusicFadeSec;
    }

    ActiveVoice v;
    v.musicSlot = slot;
    v.isMusic = true;
    v.volume = 1.0f;
    v.loop = loop;
    v.pitch = 1.0f;
    v.gain = 0.0f;
    v.gainTarget = MusicBusTarget();
    v.rampLeftSec = kMusicFadeSec;
    QueueVoice(v);
}

void SoundManager::StopMusic() {
    mCurrentMusicPath.clear();
    std::lock_guard<std::mutex> lock(mMutex);
    // The old code erased the voice immediately, cutting the waveform at full gain.
    // Retire instead: MixAudio fades it to 0 over kMusicFadeSec, then erases it.
    for (auto& v : mVoices) {
        if (!v.isMusic || v.retiring) continue;
        v.retiring = true;
        v.gainTarget = 0.0f;
        v.rampLeftSec = kMusicFadeSec;
    }
}

void SoundManager::SetMusicVolume(float v) {
    mMusicVolume = v;
    std::lock_guard<std::mutex> lock(mMutex);
    // Slewed over kMusicFadeSec instead of a step on the playing voice.
    SetMusicGainLocked(MusicBusTarget(), false);
}

void SoundManager::AudioCallback(void* userdata, Uint8* stream, int len) {
    auto* mgr = static_cast<SoundManager*>(userdata);
    int frameCount = len / (sizeof(int16_t) * 2);
    mgr->MixAudio(reinterpret_cast<int16_t*>(stream), frameCount);
}

void SoundManager::MixAudio(int16_t* out, int frameCount) {
    std::memset(out, 0, static_cast<size_t>(frameCount) * 2 * sizeof(int16_t));
    std::lock_guard<std::mutex> lock(mMutex);
    // Settlement duck is advanced even on an empty block: the ramp has to reach its
    // target before the next music voice starts, or a stale duck would ride the new track.
    UpdateMusicDuckTargetLocked();
    const double duckStart = static_cast<double>(mMusicDuck);
    // How many frames of THIS block the ramp still covers. The step is only valid for those
    // frames: applying it past them (the block is 1024 frames, the attack ramp 441) used to
    // run the duck straight past its target -- with a deep target it went below zero and
    // inverted the music for the rest of the block.
    const double duckRampLeft = (mMusicDuckRampLeftFrames > 0.5) ? mMusicDuckRampLeftFrames : 0.0;
    const double duckStep = (duckRampLeft > 0.0)
        ? (static_cast<double>(mMusicDuckTarget) - duckStart) / duckRampLeft : 0.0;
    if (mVoices.empty()) {
        AdvanceMusicDuckLocked(frameCount);
        if (mProbe) ProbeLogBlock(0, 0, 0.0f, 0.0f, static_cast<float>(duckStart), 0, 0, 0, 0ULL);
        return;
    }

    const int voiceCount = static_cast<int>(mVoices.size());
    float musicGain0 = 0.0f, musicGain1 = 0.0f;
    int musicVoices = 0;

    // SFX bus budget, part 3 — duck the voices that are already sounding down to the same
    // 1/sqrt(k) the incoming hit will carry. The budget is spent while the stack is loud
    // instead of afterwards by the master limiter; music and ambient are untouched.
    // Part 4 — a live settlement cue owns the moment: it keeps the SFX budget level while
    // the rest of the mix (music bus above, every other SFX here) takes the settlement duck.
    ApplySfxDuckLocked(SfxDuckLocked(CountSfxLocked()),
                       SettleLiveLocked() ? kSettleDuckGain : 1.0f);

    // Member accumulator instead of a fresh std::vector per callback: same zeroed
    // int32 buffer, same arithmetic, but the audio thread stops churning the heap.
    const size_t accCount = static_cast<size_t>(frameCount) * 2;
    if (mMixAcc.size() < accCount) mMixAcc.resize(accCount);
    std::memset(mMixAcc.data(), 0, accCount * sizeof(int32_t));
    int32_t* const acc = mMixAcc.data();
    for (size_t vi = 0; vi < mVoices.size();) {
        ActiveVoice& v = mVoices[vi];
        const std::vector<int16_t>* samples = nullptr;
        if (v.isMusic) {
            if (v.musicSlot < 0 || v.musicSlot >= static_cast<int>(mMusicSlots.size())) {
                mVoices.erase(mVoices.begin() + vi);
                continue;
            }
            samples = &mMusicSlots[v.musicSlot].samples;
        } else {
            if (v.bufferIdx < 0 || v.bufferIdx >= static_cast<int>(mBuffers.size())) {
                mVoices.erase(mVoices.begin() + vi);
                continue;
            }
            samples = &mBuffers[v.bufferIdx].samples;
        }
        size_t totalFrames = samples->size() / 2;
        if (totalFrames == 0) {
            mVoices.erase(mVoices.begin() + vi);
            continue;
        }
        const auto& buf = *samples;
        double step = std::clamp(static_cast<double>(v.pitch), 0.5, 2.0);
        double dTotal = static_cast<double>(totalFrames);

        // Per-sample linear ramp; when rampLeftSec hits 0 the voice is exactly at gainTarget.
        double gain = static_cast<double>(v.gain);
        const double gainTarget = static_cast<double>(v.gainTarget);
        double rampFrames = static_cast<double>(v.rampLeftSec) * kMixRate;
        double gainDelta = 0.0;
        if (rampFrames > 0.5) {
            gainDelta = (gainTarget - gain) / rampFrames;
        } else {
            gain = gainTarget;
        }

        for (int f = 0; f < frameCount; ++f) {
            if (v.cursor >= dTotal) {
                if (v.loop) v.cursor -= dTotal;
                else break;
            }
            size_t i0 = static_cast<size_t>(v.cursor);
            if (i0 >= totalFrames) i0 = totalFrames - 1;
            size_t i1 = std::min(i0 + 1, totalFrames - 1);
            float frac = static_cast<float>(v.cursor - static_cast<double>(i0));
            float l = static_cast<float>(buf[i0 * 2]) + (static_cast<float>(buf[i1 * 2]) - static_cast<float>(buf[i0 * 2])) * frac;
            float r = static_cast<float>(buf[i0 * 2 + 1]) + (static_cast<float>(buf[i1 * 2 + 1]) - static_cast<float>(buf[i0 * 2 + 1])) * frac;
            // The music bus carries the settlement duck on top of its own fade gain; SFX
            // is untouched. The segment is shared by every voice (same frame index), so a
            // crossfading pair stays coherent and nothing steps block to block.
            const double busDuck = v.isMusic
                ? (duckStart + duckStep * std::min(static_cast<double>(f), duckRampLeft)) : 1.0;
            const float eg = static_cast<float>(gain * static_cast<double>(v.volume) * busDuck);
            acc[f * 2] += static_cast<int32_t>(l * eg);
            acc[f * 2 + 1] += static_cast<int32_t>(r * eg);
            gain += gainDelta;
            rampFrames -= 1.0;
            v.cursor += step;
        }
        if (rampFrames <= 0.5) {
            v.gain = v.gainTarget;
            v.rampLeftSec = 0.0f;
        } else {
            v.gain = static_cast<float>(gain);
            v.rampLeftSec = static_cast<float>(rampFrames / kMixRate);
        }

        if (v.isMusic) {
            if (musicVoices == 0) musicGain0 = v.gain;
            else if (musicVoices == 1) musicGain1 = v.gain;
            ++musicVoices;
        }

        const int deadSlot = v.isMusic ? v.musicSlot : -1;
        if (v.retiring && v.rampLeftSec <= 0.0f) {
            mVoices.erase(mVoices.begin() + vi);
            if (deadSlot >= 0) FreeMusicSlotLocked(deadSlot);
        } else if (v.cursor >= dTotal && !v.loop) {
            mVoices.erase(mVoices.begin() + vi);
            if (deadSlot >= 0) FreeMusicSlotLocked(deadSlot);
        } else {
            ++vi;
        }
    }

    // Close the block: walk the settlement duck by exactly the frames just mixed.
    AdvanceMusicDuckLocked(frameCount);

    int32_t prePeak = 0;
    int32_t outPeak = 0;
    long long clipEvents = 0;
    for (int i = 0; i < frameCount * 2; ++i) {
        const int32_t s = acc[i];
        int32_t a = s < 0 ? -s : s;
        if (a > prePeak) prePeak = a;
        int32_t sample = s;
        if (a > static_cast<int32_t>(kPeakKnee)) {
            // Soft-knee peak limiter (-1 dBFS ceiling) instead of the old hard clamp at
            // 32767: the sum is compressed asymptotically to kPeakCeiling, so stacked
            // SFX no longer hard-clip the master bus.
            const float t = (static_cast<float>(a) - kPeakKnee) / (kPeakCeiling - kPeakKnee);
            const float lim = kPeakKnee + (kPeakCeiling - kPeakKnee) * (t / (1.0f + t));
            sample = static_cast<int32_t>(lim);
            if (s < 0) sample = -sample;
            ++clipEvents;
        }
        const int32_t oa = sample < 0 ? -sample : sample;
        if (oa > outPeak) outPeak = oa;
        out[i] = static_cast<int16_t>(sample);
    }
    // Sample-exact fingerprint of this block: lets the allocator refactor be proven
    // output-identical by comparing hashes instead of just peak levels.
    unsigned long long hash = 1469598103934665603ULL;
    for (int i = 0; i < frameCount * 2; ++i) {
        hash ^= static_cast<unsigned short>(out[i]);
        hash *= 1099511628211ULL;
    }
    if (mProbe) ProbeLogBlock(voiceCount, musicVoices, musicGain0, musicGain1, static_cast<float>(duckStart), prePeak, outPeak, clipEvents, hash);
}

void SoundManager::ProbeRunScenario() {
    std::printf("[WB_AUDIO] EVT scenario_begin\n");
    const int sfxBonk = LoadSound("__PROBE_MALLET__", "meowburg/sfx/mallet_bonk.wav");
    const int sfxClick = LoadSound("__PROBE_UICLICK__", "Sounds/UIClick.ogg");
    std::printf("[WB_AUDIO] EVT scenario_assets bonk=%d click=%d\n", sfxBonk, sfxClick);
    SetSfxVolume(1.0f);
    SetMusicVolume(0.8f);

    std::printf("[WB_AUDIO] EVT play_music_A\n");
    PlayMusic("Music/Episode01.ogg", true);
    ProbePump(14);

    std::printf("[WB_AUDIO] EVT set_music_off\n");
    SetMusicVolume(0.0f);
    ProbePump(14);

    std::printf("[WB_AUDIO] EVT set_music_on\n");
    SetMusicVolume(0.8f);
    ProbePump(14);

    std::printf("[WB_AUDIO] EVT crossfade_to_B\n");
    PlayMusic("Music/Episode02.ogg", true);
    ProbePump(14);

    std::printf("[WB_AUDIO] EVT sfx_one_over_music\n");
    PlaySound(sfxBonk, 0.85f, 1.0f);
    ProbePump(6);

    std::printf("[WB_AUDIO] EVT sfx_burst_over_music\n");
    PlaySound(sfxClick, 0.85f, 1.0f);
    PlaySound(sfxBonk, 0.85f, 1.0f);
    PlaySound(sfxClick, 0.85f, 1.0f);
    ProbePump(10);

    std::printf("[WB_AUDIO] EVT stop_music\n");
    StopMusic();
    ProbePump(14);

    ProbeSummary();

    // Leave the manager clean so the real headless run that follows sees no probe voices.
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mVoices.clear();
        mMusicSlots.clear();
    }
    mBuffers.clear();
    mCurrentMusicPath.clear();
    mProbeBlockIndex = 0;
    mProbeClipEvents = 0;
    mProbeMaxPrePeak = 0;
    mProbeMaxOutPeak = 0;
    std::printf("[WB_AUDIO] EVT scenario_end\n");
    std::fflush(stdout);
}

} // namespace Sexy
