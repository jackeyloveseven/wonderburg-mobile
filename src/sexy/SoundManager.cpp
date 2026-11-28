#include "SoundManager.h"
#include "FileIO.h"
#include <algorithm>
#include <cstring>

extern "C" {
int stb_vorbis_decode_memory(const unsigned char* mem, int len, int* channels, int* sample_rate, short** output);
}

namespace Sexy {

SoundManager::~SoundManager() {
    Shutdown();
}

bool SoundManager::Init(bool headless) {
    mHeadless = headless;
    if (headless) {
        mInitialized = true;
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
    }
    mInitialized = true;
    return true;
}

void SoundManager::Shutdown() {
    if (mDevice != 0) {
        SDL_CloseAudioDevice(mDevice);
        mDevice = 0;
    }
    mInitialized = false;
}

bool SoundManager::DecodeOggToStereo44100(const std::string& logicalPath, std::vector<int16_t>& outSamples) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes) || bytes.empty()) return false;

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
    // Verify file exists even in headless mode; decode lazily or eagerly
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes)) return -1;

    std::vector<int16_t> pcm;
    if (!mHeadless) {
        DecodeOggToStereo44100(logicalPath, pcm);
    }
    std::lock_guard<std::mutex> lock(mMutex);
    int idx = static_cast<int>(mBuffers.size());
    mBuffers.push_back({id, std::move(pcm), 1.0f});
    return idx;
}

void SoundManager::PlaySound(int soundId, float volume) {
    if (mHeadless || mDevice == 0) return;
    std::lock_guard<std::mutex> lock(mMutex);
    if (soundId < 0 || soundId >= static_cast<int>(mBuffers.size())) return;
    if (mBuffers[soundId].samples.empty()) return;
    mVoices.push_back({soundId, 0, volume * mSfxVolume, false});
}

void SoundManager::PlayMusic(const std::string& logicalPath, bool loop) {
    if (mCurrentMusicPath == logicalPath) return;
    mCurrentMusicPath = logicalPath;
    if (mHeadless || mDevice == 0) return;

    std::vector<int16_t> pcm;
    if (!DecodeOggToStereo44100(logicalPath, pcm)) return;

    std::lock_guard<std::mutex> lock(mMutex);
    // Remove existing music voices
    mVoices.erase(std::remove_if(mVoices.begin(), mVoices.end(),
        [this](const ActiveVoice& v) { return v.bufferIdx == mMusicBufferIdx && mMusicBufferIdx >= 0; }),
        mVoices.end());
    if (mMusicBufferIdx < 0) {
        mMusicBufferIdx = static_cast<int>(mBuffers.size());
        mBuffers.push_back({"__BGM__", std::move(pcm), 1.0f});
    } else {
        mBuffers[mMusicBufferIdx].samples = std::move(pcm);
    }
    mVoices.push_back({mMusicBufferIdx, 0, mMusicVolume, loop});
}

void SoundManager::StopMusic() {
    mCurrentMusicPath.clear();
    std::lock_guard<std::mutex> lock(mMutex);
    if (mMusicBufferIdx >= 0) {
        mVoices.erase(std::remove_if(mVoices.begin(), mVoices.end(),
            [this](const ActiveVoice& v) { return v.bufferIdx == mMusicBufferIdx; }),
            mVoices.end());
    }
}

void SoundManager::SetMusicVolume(float v) {
    mMusicVolume = v;
    std::lock_guard<std::mutex> lock(mMutex);
    for (auto& voice : mVoices) {
        if (voice.bufferIdx == mMusicBufferIdx && mMusicBufferIdx >= 0) {
            voice.volume = mMusicVolume;
        }
    }
}

void SoundManager::AudioCallback(void* userdata, Uint8* stream, int len) {
    auto* mgr = static_cast<SoundManager*>(userdata);
    int frameCount = len / (sizeof(int16_t) * 2);
    mgr->MixAudio(reinterpret_cast<int16_t*>(stream), frameCount);
}

void SoundManager::MixAudio(int16_t* out, int frameCount) {
    std::memset(out, 0, static_cast<size_t>(frameCount) * 2 * sizeof(int16_t));
    std::lock_guard<std::mutex> lock(mMutex);
    if (mVoices.empty()) return;

    std::vector<int32_t> acc(static_cast<size_t>(frameCount) * 2, 0);
    for (size_t vi = 0; vi < mVoices.size();) {
        ActiveVoice& v = mVoices[vi];
        if (v.bufferIdx < 0 || v.bufferIdx >= static_cast<int>(mBuffers.size())) {
            mVoices.erase(mVoices.begin() + vi);
            continue;
        }
        const auto& buf = mBuffers[v.bufferIdx].samples;
        size_t totalFrames = buf.size() / 2;
        if (totalFrames == 0) {
            mVoices.erase(mVoices.begin() + vi);
            continue;
        }
        for (int f = 0; f < frameCount; ++f) {
            if (v.cursor >= totalFrames) {
                if (v.loop) v.cursor = 0;
                else break;
            }
            acc[f * 2] += static_cast<int32_t>(buf[v.cursor * 2] * v.volume);
            acc[f * 2 + 1] += static_cast<int32_t>(buf[v.cursor * 2 + 1] * v.volume);
            ++v.cursor;
        }
        if (v.cursor >= totalFrames && !v.loop) {
            mVoices.erase(mVoices.begin() + vi);
        } else {
            ++vi;
        }
    }

    for (int i = 0; i < frameCount * 2; ++i) {
        int32_t s = acc[i];
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        out[i] = static_cast<int16_t>(s);
    }
}

} // namespace Sexy
