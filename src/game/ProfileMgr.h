#pragma once
#include <string>

namespace Game {

class ProfileMgr {
public:
    static constexpr int TOTAL_LEVELS = 39; // 0..31 story, 32..38 bonus
    std::u16string mPlayerName = u"玩家";
    int mLevelStatus[TOTAL_LEVELS] = {}; // 0=unplayed/locked, 1=completed normal, 2=completed expert
    int mJustCompletedLevel = -1;
    bool mHasPlayedBefore = true;

    static ProfileMgr& Inst();
    void Load(bool headless = false);
    void Save(bool headless = false);

    int GetCurrentActiveLevel() const;
    int GetUnlockedBonusCount() const;
    int GetChapterForLevel(int levelIdx) const;
    void SetChapterProgress(int chapter); // 0..7
};

} // namespace Game
