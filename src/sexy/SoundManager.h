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
    float defaultVol = 1.0f;
};

struct ActiveVoice {
    int bufferIdx = -1;
    double cursor = 0.0;
    float volume = 1.0f;
    bool loop = false;
    float pitch = 1.0f;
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
    int mMusicBufferIdx = -1;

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
    static void AudioCallback(void* userdata, Uint8* stream, int len);
    void MixAudio(int16_t* out, int frameCount);
    bool DecodeOggToStereo44100(const std::string& logicalPath, std::vector<int16_t>& outSamples);
};

} // namespace Sexy
