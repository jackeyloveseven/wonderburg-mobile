#pragma once
#include <SDL.h>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Sexy {

struct SoundBuffer {
    std::string id;
    std::vector<int16_t> samples; // stereo 44100Hz
    float defaultVol = 1.0f;      // reserved: the mixer never reads this field
};

struct ActiveVoice {
    int bufferIdx = -1;
    double cursor = 0.0;
    float volume = 1.0f;
    bool loop = false;
    float pitch = 1.0f;
    // Music bus ramps (per-sample linear, 0.25s): gain changes never step, and a
    // retiring voice keeps playing while it fades out instead of being cut mid-wave.
    int musicSlot = -1;
    bool isMusic = false;
    bool retiring = false;
    float gain = 1.0f;
    float gainTarget = 1.0f;
    float rampLeftSec = 0.0f;
};

class SoundManager {
public:
    SDL_AudioDeviceID mDevice = 0;
    bool mInitialized = false;
    bool mHeadless = false;
    float mSfxVolume = 1.0f;
    float mMusicVolume = 0.8f;

    std::mutex mMutex;
    std::vector<SoundBuffer> mBuffers;
    std::vector<ActiveVoice> mVoices;
    std::string mCurrentMusicPath;

    // Diagnostics only: switched by the WB_AUDIO_PROBE env var, never on in normal runs.
    bool mProbe = false;
    bool mProbeScenario = false;

    // Music fade length used by PlayMusic crossfade, StopMusic and SetMusicVolume.
    static constexpr float kMusicFadeSec = 0.25f;
    // Output safety net: soft-knee peak limiter ceiling, -1 dBFS (29200 / 32768).
    static constexpr float kPeakKnee = 23200.0f;    // -3 dBFS: limiter starts bending here
    static constexpr float kPeakCeiling = 29200.0f; // -1 dBFS: sum is never allowed past this

    // ── SFX bus budget (skill: audio-design, entries "headroom per bus" / "ducking" /
    // "Unbounded one-shot players leak and stack: use max_polyphony") ────────────────
    // The master limiter above is unchanged and stays a SAFETY NET. The SFX bus gets its
    // own headroom budget so the net stops being the mixer:
    //   Cap: at most kSfxVoiceCap SFX sound at once. Past it the OLDEST SFX voice is
    //        evicted (FIFO by enqueue order, not by loudness): the hit the player just
    //        triggered must be heard, and the oldest one already had its time.
    //   Compensation: the reference voice (the 1st live non-music voice, which in practice
    //        is the level's entry cue / standing bed) plays at 1.0; every voice stacked on
    //        top of it carries 1/sqrt(k), k = how many extra voices it makes. A lone hit
    //        is therefore exactly 1.0, while N simultaneous hits stop summing as N.
    //   Ducking: the same law is re-applied to the voices already sounding, so the whole
    //        SFX bus trades level for polyphony instead of leaving it to the limiter.
    static constexpr int kSfxVoiceCap = 8;
    // Duck exponent. 0.5 is the skill's 1/sqrt(n); measured on the 8-wide burst it still
    // left a coherent onset 1.90 dB over (prePeak 33601 / outPeak 27005, 1 of 3 runs), so
    // the duck is sampled at 0.65: a hit stack is a coherent onset, not an incoherent bed.
    static constexpr float kSfxDuckExponent = 0.65f;
    // Release ramp: drops land on the new onset and are applied at once, the recovery is
    // slewed so a dying stack does not breathe or click.
    static constexpr float kSfxDuckReleaseSec = 0.05f;

    ~SoundManager();

    bool Init(bool headless = false);
    void Shutdown();

    int LoadSound(const std::string& id, const std::string& logicalPath);
    void PlaySound(int soundId, float volume = 1.0f, float pitch = 1.0f);
    void PlaySoundJitter(int soundId, float volume = 1.0f, float jitter = 0.08f);
    void PlayMusic(const std::string& logicalPath, bool loop = true);
    void StopMusic();

    void SetSfxVolume(float v) { mSfxVolume = v; }
    void SetMusicVolume(float v);

private:
    struct MusicSlot {
        std::vector<int16_t> samples;
        bool inUse = false;
    };

    static constexpr int kMixRate = 44100;

    static void AudioCallback(void* userdata, Uint8* stream, int len);
    void MixAudio(int16_t* out, int frameCount);
    bool DecodeOggToStereo44100(const std::string& logicalPath, std::vector<int16_t>& outSamples);

    // Pure enqueue (caller holds mMutex). The device/headless policy lives in
    // PlaySound/PlayMusic, so the probe can drive the mixer headlessly.
    void QueueVoice(const ActiveVoice& voice);

    // SFX budget bookkeeping (caller holds mMutex). CountSfxLocked counts every live
    // non-music voice; EjectOldestSfxLocked drops the enqueue-oldest one to hold the cap;
    // SfxDuckLocked is the k^-kSfxDuckExponent polyphony gain all SFX voices share.
    int CountSfxLocked() const;
    void EjectOldestSfxLocked();
    float SfxDuckLocked(int sfxCount) const;
    void ApplySfxDuckLocked(float target);

    // Music slot pool: a fading-out track keeps its decoded PCM until its voice is
    // erased, so a crossfade needs two live slots at a time.
    int AllocMusicSlotLocked();
    void FreeMusicSlotLocked(int slot);
    float MusicBusTarget() const;
    void SetMusicGainLocked(float target, bool retire);

    void ProbeInit();
    void ProbePump(int blocks);
    void ProbeRunScenario();
    void ProbeShutdownDrain();
    void ProbeSummary();
    void ProbeLogBlock(int voiceCount, int musicCount, float gain0, float gain1,
                       int prePeak, int outPeak, long long clips, unsigned long long hash);

    std::vector<MusicSlot> mMusicSlots;
    std::vector<int32_t> mMixAcc; // reusable mix accumulator: no per-callback heap allocation
    std::vector<int16_t> mProbeSink;
    long long mProbeBlockIndex = 0;
    long long mProbeClipEvents = 0;
    int mProbeMaxPrePeak = 0;
    int mProbeMaxOutPeak = 0;
};

} // namespace Sexy
