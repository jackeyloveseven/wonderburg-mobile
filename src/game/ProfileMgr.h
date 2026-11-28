#pragma once
#include <string>

namespace Game {

class ProfileMgr {
public:
    std::u16string mPlayerName = u"玩家";
    int mUnlockedLevels = 1;
    bool mHasPlayedBefore = true;

    static ProfileMgr& Inst();
    void Load();
    void Save();
};

} // namespace Game
