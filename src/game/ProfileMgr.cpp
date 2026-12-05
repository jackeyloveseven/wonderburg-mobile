#include "ProfileMgr.h"
#include "sexy/SexyTypes.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Game {

static constexpr int CHAPTER_THRESHOLDS[7] = {2, 6, 11, 16, 21, 26, 32};

ProfileMgr& ProfileMgr::Inst() {
    static ProfileMgr inst;
    return inst;
}

int ProfileMgr::GetCurrentActiveLevel() const {
    for (int i = 0; i < 32; ++i) {
        if (mLevelStatus[i] < 1) return i;
    }
    return 32; // All 32 story levels completed
}

int ProfileMgr::GetUnlockedBonusCount() const {
    int active = GetCurrentActiveLevel();
    int cnt = 0;
    for (int i = 0; i < 7; ++i) {
        if (active >= CHAPTER_THRESHOLDS[i]) ++cnt;
    }
    return cnt;
}

int ProfileMgr::GetChapterForLevel(int levelIdx) const {
    if (levelIdx >= 32) return levelIdx - 32;
    for (int ch = 0; ch < 7; ++ch) {
        if (levelIdx < CHAPTER_THRESHOLDS[ch]) return ch;
    }
    return 6;
}

void ProfileMgr::SetChapterProgress(int chapter) {
    if (chapter <= 0) {
        std::memset(mLevelStatus, 0, sizeof(mLevelStatus));
        return;
    }
    int upTo = (chapter >= 7) ? 32 : CHAPTER_THRESHOLDS[chapter - 1];
    for (int i = 0; i < 32; ++i) {
        mLevelStatus[i] = (i < upTo) ? 2 : 0;
    }
    int bonuses = (chapter >= 7) ? 7 : chapter;
    for (int i = 0; i < 7; ++i) {
        mLevelStatus[32 + i] = (i < bonuses) ? 1 : 0;
    }
}

void ProfileMgr::Load(bool headless) {
    mHeadless = headless;
    std::memset(mLevelStatus, 0, sizeof(mLevelStatus));
    mPlayerName = u"喵镇长";
    mMeowburgTheme = true;
    mMusicEnabled = true;
    mSfxEnabled = true;
    mGameSpeedMul = 1;
    if (headless) return;
    char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
    if (!pref) return;
    std::string path = std::string(pref) + "profile.dat";
    SDL_free(pref);

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    int32_t ver = 0;
    if (std::fread(&ver, sizeof(ver), 1, f) == 1 && (ver == 1 || ver == 2)) {
        std::fread(mLevelStatus, sizeof(int32_t), TOTAL_LEVELS, f);
        if (ver == 2) {
            uint8_t flags[4] = {1, 1, 1, 1};
            if (std::fread(flags, sizeof(flags), 1, f) == 1) {
                mMeowburgTheme = (flags[0] != 0);
                mMusicEnabled = (flags[1] != 0);
                mSfxEnabled = (flags[2] != 0);
                mGameSpeedMul = std::clamp((int)flags[3], 1, 3);
            }
            uint32_t nameLen = 0;
            if (std::fread(&nameLen, sizeof(nameLen), 1, f) == 1 && nameLen > 0 && nameLen <= 128) {
                std::string utf8(nameLen, '\0');
                if (std::fread(&utf8[0], 1, nameLen, f) == nameLen) {
                    std::u16string u16 = Sexy::Utf8ToU16(utf8);
                    if (!u16.empty()) mPlayerName = std::move(u16);
                }
            }
        }
    }
    std::fclose(f);
}

void ProfileMgr::Save(bool headless) {
    if (headless || mHeadless) return;
    char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
    if (!pref) return;
    std::string path = std::string(pref) + "profile.dat";
    SDL_free(pref);

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    int32_t ver = 2;
    std::fwrite(&ver, sizeof(ver), 1, f);
    std::fwrite(mLevelStatus, sizeof(int32_t), TOTAL_LEVELS, f);
    uint8_t flags[4] = {
        mMeowburgTheme ? (uint8_t)1 : (uint8_t)0,
        mMusicEnabled ? (uint8_t)1 : (uint8_t)0,
        mSfxEnabled ? (uint8_t)1 : (uint8_t)0,
        (uint8_t)std::clamp(mGameSpeedMul, 1, 3)
    };
    std::fwrite(flags, sizeof(flags), 1, f);
    std::string utf8 = Sexy::U16ToUtf8(mPlayerName);
    uint32_t nameLen = (uint32_t)std::min<size_t>(utf8.size(), 128);
    std::fwrite(&nameLen, sizeof(nameLen), 1, f);
    if (nameLen > 0) std::fwrite(utf8.data(), 1, nameLen, f);
    std::fclose(f);
}

} // namespace Game
