#include "ProfileMgr.h"
#include "sexy/SexyTypes.h"
#include <SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
    mShakeEnabled = true;
    // QA hook: a headless run with WBQA_PROFILE=<path> reads that file instead of the player
    // save, so old-version migration is checked against real bytes. Save() is already a no-op
    // when headless, so a QA file is never written back; windowed behaviour is unchanged.
    const char* qaFile = headless ? std::getenv("WBQA_PROFILE") : nullptr;
    const bool qa = (qaFile != nullptr && *qaFile != '\0');
    std::string path;
    if (qa) {
        path = qaFile;
    } else if (headless) {
        return;
    } else {
        char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
        if (!pref) return;
        path = std::string(pref) + "profile.dat";
        SDL_free(pref);
    }

    // Parse into temporaries and commit only a complete record: a truncated or unknown-version
    // file falls back to the defaults instead of leaving a half-applied profile behind.
    int32_t ver = 0;
    bool ok = false;
    FILE* f = std::fopen(path.c_str(), "rb");
    const bool existed = (f != nullptr);
    if (f) {
        int32_t lv[TOTAL_LEVELS] = {};
        uint8_t flags[5] = {1, 1, 1, 1, 1};
        uint32_t nameLen = 0;
        std::string utf8;
        ok = std::fread(&ver, sizeof(ver), 1, f) == 1 && ver >= 1 && ver <= 3 &&
             std::fread(lv, sizeof(int32_t), TOTAL_LEVELS, f) == (size_t)TOTAL_LEVELS;
        if (ok && ver >= 2) {
            ok = std::fread(flags, (ver >= 3) ? 5u : 4u, 1, f) == 1 &&
                 std::fread(&nameLen, sizeof(nameLen), 1, f) == 1 && nameLen <= 128;
            if (ok && nameLen > 0) {
                utf8.resize(nameLen);
                ok = std::fread(&utf8[0], 1, nameLen, f) == nameLen;
            }
        }
        std::fclose(f);
        if (ok) {
            std::memcpy(mLevelStatus, lv, sizeof(lv));
            if (ver >= 2) {
                mMeowburgTheme = (flags[0] != 0);
                mMusicEnabled = (flags[1] != 0);
                mSfxEnabled = (flags[2] != 0);
                mGameSpeedMul = std::clamp((int)flags[3], 1, 3);
                // v2 has no shake byte: such a save must migrate to the shake default (on).
                if (ver >= 3) mShakeEnabled = (flags[4] != 0);
                if (nameLen > 0) {
                    std::u16string u16 = Sexy::Utf8ToU16(utf8);
                    if (!u16.empty()) mPlayerName = std::move(u16);
                }
            }
        }
    }
    if (!existed) std::printf("PROFILE: cannot open '%s', using defaults\n", path.c_str());
    else if (!ok) std::printf("PROFILE: '%s' ver=%d corrupt or truncated, using defaults\n",
                              path.c_str(), ver);
    if (qa) {
        int cleared = 0;
        for (int i = 0; i < TOTAL_LEVELS; ++i) if (mLevelStatus[i] > 0) ++cleared;
        const int active = GetCurrentActiveLevel();
        std::printf("PROFILE_QA file=%s ver=%d ok=%d theme=%d music=%d sfx=%d speed=%d shake=%d "
                    "cleared=%d active=%d chapter=%d bonus=%d name=%s\n",
                    path.c_str(), ver, ok ? 1 : 0, mMeowburgTheme ? 1 : 0, mMusicEnabled ? 1 : 0,
                    mSfxEnabled ? 1 : 0, mGameSpeedMul, mShakeEnabled ? 1 : 0, cleared, active,
                    GetChapterForLevel(active), GetUnlockedBonusCount(),
                    Sexy::U16ToUtf8(mPlayerName).c_str());
    }
}

void ProfileMgr::Save(bool headless) {
    if (headless || mHeadless) return;
    char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
    if (!pref) return;
    std::string path = std::string(pref) + "profile.dat";
    SDL_free(pref);

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    int32_t ver = 3;
    std::fwrite(&ver, sizeof(ver), 1, f);
    std::fwrite(mLevelStatus, sizeof(int32_t), TOTAL_LEVELS, f);
    uint8_t flags[5] = {
        mMeowburgTheme ? (uint8_t)1 : (uint8_t)0,
        mMusicEnabled ? (uint8_t)1 : (uint8_t)0,
        mSfxEnabled ? (uint8_t)1 : (uint8_t)0,
        (uint8_t)std::clamp(mGameSpeedMul, 1, 3),
        mShakeEnabled ? (uint8_t)1 : (uint8_t)0
    };
    std::fwrite(flags, sizeof(flags), 1, f);
    std::string utf8 = Sexy::U16ToUtf8(mPlayerName);
    uint32_t nameLen = (uint32_t)std::min<size_t>(utf8.size(), 128);
    std::fwrite(&nameLen, sizeof(nameLen), 1, f);
    if (nameLen > 0) std::fwrite(utf8.data(), 1, nameLen, f);
    std::fclose(f);
}

} // namespace Game
