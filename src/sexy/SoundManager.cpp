#include "SoundManager.h"
#include "FileIO.h"
#include <algorithm>
#include <cstdlib>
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

void SoundManager::PlaySound(int soundId, float volume, float pitch) {
    if (mHeadless || mDevice == 0) return;
    std::lock_guard<std::mutex> lock(mMutex);
    if (soundId < 0 || soundId >= static_cast<int>(mBuffers.size())) return;
    if (mBuffers[soundId].samples.empty()) return;
    float p = std::clamp(pitch, 0.5f, 2.0f);
    mVoices.push_back({soundId, 0.0, volume * mSfxVolume, false, p});
}

void SoundManager::PlaySoundJitter(int soundId, float volume, float jitter) {
    float r = (static_cast<float>(std::rand() % 2001) / 1000.0f) - 1.0f;
    float p = 1.0f + r * std::clamp(jitter, 0.0f, 0.4f);
    PlaySound(soundId, volume, p);
}

void SoundManager::PlayMusic(const std::string& logicalPath, bool loop) {
    if (mCurrentMusicPath == logicalPath) return;
    if (mHeadless || mDevice == 0) {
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
    // Remove existing music voices
    mVoices.erase(std::remove_if(mVoices.begin(), mVoices.end(),
        [this](const ActiveVoice& v) { return mMusicBufferIdx >= 0 && v.bufferIdx == mMusicBufferIdx; }),
        mVoices.end());
    if (mMusicBufferIdx < 0) {
        mMusicBufferIdx = static_cast<int>(mBuffers.size());
        mBuffers.push_back({"__BGM__", std::move(pcm), 1.0f});
    } else {
        mBuffers[mMusicBufferIdx].samples = std::move(pcm);
    }
    mVoices.push_back({mMusicBufferIdx, 0.0, mMusicVolume, loop, 1.0f});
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
        double step = std::clamp(static_cast<double>(v.pitch), 0.5, 2.0);
        double dTotal = static_cast<double>(totalFrames);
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
            acc[f * 2] += static_cast<int32_t>(l * v.volume);
            acc[f * 2 + 1] += static_cast<int32_t>(r * v.volume);
            v.cursor += step;
        }
        if (v.cursor >= dTotal && !v.loop) {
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
