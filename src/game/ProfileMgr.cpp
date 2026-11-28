#include "ProfileMgr.h"
#include <SDL.h>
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
    std::memset(mLevelStatus, 0, sizeof(mLevelStatus));
    if (headless) return;
    char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
    if (!pref) return;
    std::string path = std::string(pref) + "profile.dat";
    SDL_free(pref);

    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    int32_t ver = 0;
    if (std::fread(&ver, sizeof(ver), 1, f) == 1 && ver == 1) {
        std::fread(mLevelStatus, sizeof(int32_t), TOTAL_LEVELS, f);
    }
    std::fclose(f);
}

void ProfileMgr::Save(bool headless) {
    if (headless) return;
    char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
    if (!pref) return;
    std::string path = std::string(pref) + "profile.dat";
    SDL_free(pref);

    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    int32_t ver = 1;
    std::fwrite(&ver, sizeof(ver), 1, f);
    std::fwrite(mLevelStatus, sizeof(int32_t), TOTAL_LEVELS, f);
    std::fclose(f);
}

} // namespace Game
